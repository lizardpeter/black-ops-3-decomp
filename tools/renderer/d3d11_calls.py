#!/usr/bin/env python3
"""Maps the renderer's Direct3D 11 / DXGI boundary in a build without symbols.

Reads the Ghidra pseudocode (analysis/<build>/pseudocode), finds every COM-shaped virtual call
`(**(code **)(*obj + slot))(obj, ...)`, and works out which interface `obj` is:

  1. seeds: the device, immediate context and swap chain globals (records/names.tsv, by name), and the context a
     backend state draws with (state + STATE_CONTEXT_OFFSET, the render thread's global state's included);
  2. a local assigned from a typed expression is typed;
  3. a parameter is typed when a caller passes a typed expression in that position (repeated to a fixed point);
  4. an out-parameter of a creation method (CreateBuffer, CreateDeferredContext, ...) types what it is stored to,
     within the function;
  5. inside the renderer's address range, an object called at a slot past ID3D11Device's last (42) and never past
     the context's last (114), with the methods' argument counts, is a device context: no other interface the
     renderer holds has that many methods. Recorded as typed by `slots`. (The deferred contexts are found this way.)

Everything else in the renderer's range is kept as interface `unknown` with its slot, so nothing is silently dropped:
most are IUnknown::Release on a resource or view. Some are other libraries' objects or std::function: those shown to be are listed, with
the evidence, in records/not_direct3d.tsv and left out of --progress.

Writes (GENERATED) analysis/<build>/renderer/:
  d3d11_calls.tsv      one row per call (argc empty when the decompiler dropped the arguments): function, offset in its pseudocode, interface, slot, method, argc, how the
                       object was typed, whether argc is the method's (contexts), the global for an unknown object
  d3d11_functions.tsv  one row per function: calls, interfaces, methods
  d3d11_methods.tsv    one row per interface method: calls, functions

Usage: tools/renderer/d3d11_calls.py --build BlackOps3_MSStore
       tools/renderer/d3d11_calls.py --build BlackOps3_MSStore --progress   # how much of the boundary is rebuilt
"""
import argparse
import collections
import csv
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

DEVICE = """QueryInterface AddRef Release CreateBuffer CreateTexture1D CreateTexture2D CreateTexture3D
CreateShaderResourceView CreateUnorderedAccessView CreateRenderTargetView CreateDepthStencilView CreateInputLayout
CreateVertexShader CreateGeometryShader CreateGeometryShaderWithStreamOutput CreatePixelShader CreateHullShader
CreateDomainShader CreateComputeShader CreateClassLinkage CreateBlendState CreateDepthStencilState
CreateRasterizerState CreateSamplerState CreateQuery CreatePredicate CreateCounter CreateDeferredContext
OpenSharedResource CheckFormatSupport CheckMultisampleQualityLevels CheckCounterInfo CheckCounter CheckFeatureSupport
GetPrivateData SetPrivateData SetPrivateDataInterface GetFeatureLevel GetCreationFlags GetDeviceRemovedReason
GetImmediateContext SetExceptionMode GetExceptionMode""".split()

CONTEXT = """QueryInterface AddRef Release GetDevice GetPrivateData SetPrivateData SetPrivateDataInterface
VSSetConstantBuffers PSSetShaderResources PSSetShader PSSetSamplers VSSetShader DrawIndexed Draw Map Unmap
PSSetConstantBuffers IASetInputLayout IASetVertexBuffers IASetIndexBuffer DrawIndexedInstanced DrawInstanced
GSSetConstantBuffers GSSetShader IASetPrimitiveTopology VSSetShaderResources VSSetSamplers Begin End GetData
SetPredication GSSetShaderResources GSSetSamplers OMSetRenderTargets OMSetRenderTargetsAndUnorderedAccessViews
OMSetBlendState OMSetDepthStencilState SOSetTargets DrawAuto DrawIndexedInstancedIndirect DrawInstancedIndirect
Dispatch DispatchIndirect RSSetState RSSetViewports RSSetScissorRects CopySubresourceRegion CopyResource
UpdateSubresource CopyStructureCount ClearRenderTargetView ClearUnorderedAccessViewUint ClearUnorderedAccessViewFloat
ClearDepthStencilView GenerateMips SetResourceMinLOD GetResourceMinLOD ResolveSubresource ExecuteCommandList
HSSetShaderResources HSSetShader HSSetSamplers HSSetConstantBuffers DSSetShaderResources DSSetShader DSSetSamplers
DSSetConstantBuffers CSSetShaderResources CSSetUnorderedAccessViews CSSetShader CSSetSamplers CSSetConstantBuffers
VSGetConstantBuffers PSGetShaderResources PSGetShader PSGetSamplers VSGetShader PSGetConstantBuffers IAGetInputLayout
IAGetVertexBuffers IAGetIndexBuffer GSGetConstantBuffers GSGetShader IAGetPrimitiveTopology VSGetShaderResources
VSGetSamplers GetPredication GSGetShaderResources GSGetSamplers OMGetRenderTargets
OMGetRenderTargetsAndUnorderedAccessViews OMGetBlendState OMGetDepthStencilState SOGetTargets RSGetState
RSGetViewports RSGetScissorRects HSGetShaderResources HSGetShader HSGetSamplers HSGetConstantBuffers
DSGetShaderResources DSGetShader DSGetSamplers DSGetConstantBuffers CSGetShaderResources CSGetUnorderedAccessViews
CSGetShader CSGetSamplers CSGetConstantBuffers ClearState Flush GetType GetContextFlags FinishCommandList""".split()

SWAPCHAIN = """QueryInterface AddRef Release SetPrivateData SetPrivateDataInterface GetPrivateData GetParent GetDevice
Present GetBuffer SetFullscreenState GetFullscreenState GetDesc ResizeBuffers ResizeTarget GetContainingOutput
GetFrameStatistics GetLastPresentCount""".split()

INTERFACES = {"device": DEVICE, "context": CONTEXT, "swapchain": SWAPCHAIN}

# Argument counts (without `this`) of the context's methods, in slot order from slot 7; used to check that an object
# typed by its slots alone (rule 5) is called the way a context is.
CONTEXT_ARITY = dict(zip(CONTEXT[7:], [
    3, 3, 3, 3, 3, 3, 2, 5, 2, 3, 1, 5, 3, 5, 4, 3, 3, 1, 3, 3, 1, 1, 4, 2, 3, 3, 3, 7, 3, 2, 3, 0, 2, 2, 3, 2, 1, 2,
    2, 8, 2, 6, 3, 2, 2, 2, 4, 1, 2, 1, 5, 2, 3, 3, 3, 3, 3, 3, 3, 3, 3, 4, 3, 3, 3, 3, 3, 3, 3, 3, 3, 1, 5, 3, 3, 3,
    1, 3, 3, 2, 3, 3, 3, 6, 3, 2, 2, 1, 2, 2, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 0, 0, 0, 0, 2]))
assert len(CONTEXT_ARITY) == len(CONTEXT) - 7

# Creation methods whose last argument receives an interface: (interface, method) -> interface made.
MAKES = {("device", "CreateDeferredContext"): "context", ("device", "GetImmediateContext"): "context",
         ("context", "GetDevice"): "device"}

# The renderer's code in the Store build (docs/vulkan.md). Outside it only typed objects are reported.
RENDERER_RANGE = {"BlackOps3_MSStore": (0x141D40000, 0x141E20000)}
# Where a backend state keeps the context it draws with (docs/vulkan.md).
STATE_CONTEXT_OFFSET = {"BlackOps3_MSStore": 0x40B8}
# Globals by the name records/names.tsv gives them.
SEED_NAMES = {"dx_device": "device", "dx_context": "context", "dx_swapChain": "swapchain"}
# A backend state that is a global itself: its context is a global too, at STATE_CONTEXT_OFFSET into it.
SEED_STATE = "gfxCmdBufSourceState"

HEADER = re.compile(r"^// ([0-9A-F]{9})  (\S+)", re.M)
VCALL = re.compile(r"\(\*\*\(code \*\*\)")
IDENT = re.compile(r"^[A-Za-z_]\w*$")


def split_args(text, start):
    """Arguments of the call whose '(' is at text[start]; returns (args, index after ')')."""
    depth = 0
    args, cur = [], []
    i = start
    while i < len(text):
        c = text[i]
        if c in "([":
            depth += 1
            if depth > 1:
                cur.append(c)
        elif c in ")]":
            depth -= 1
            if depth == 0:
                arg = "".join(cur).strip()
                if arg or args:
                    args.append(arg)
                return args, i + 1
            cur.append(c)
        elif c == "," and depth == 1:
            args.append("".join(cur).strip())
            cur = []
        else:
            cur.append(c)
        i += 1
    return args, i


def strip_casts(e):
    e = e.strip()
    while True:
        m = re.match(r"^\((?:[A-Za-z_][\w ]*\**)\)\s*(.+)$", e)
        if m and not e.startswith("(*"):
            e = m.group(1).strip()
            continue
        if e.startswith("(") and e.endswith(")"):
            depth = 0
            for i, c in enumerate(e):
                depth += c == "("
                depth -= c == ")"
                if depth == 0 and i < len(e) - 1:
                    break
            else:
                e = e[1:-1].strip()
                continue
        return e


def balanced(text, start):
    """Index after the group that opens at text[start] ('(')."""
    depth = 0
    for i in range(start, len(text)):
        depth += text[i] in "(["
        depth -= text[i] in ")]"
        if depth == 0:
            return i + 1
    return len(text)


def norm(e):
    return re.sub(r"\s+", "", strip_casts(e))


def virtual_calls(body):
    """Every `(**(code **)(<vtable> + off))(args)` in a function: (position, object, vtable temp, off, args).

    The decompiler writes the vtable as `*obj`, or as a temporary loaded earlier (`lVar = *obj;`); it sometimes drops
    the arguments altogether (`(...)()`), so an empty list is kept and the object comes from the vtable expression."""
    out = []
    for m in VCALL.finditer(body):
        i = m.end()
        if body[i] == "(":
            end = balanced(body, i)
            inner = body[i + 1:end - 1]
        else:  # `(**(code **)*obj)(...)`: slot 0
            end = i
            while end < len(body) and body[end] != ")":
                end += 1
            inner = body[i:end]
        depth, cut = 0, -1
        for k, c in enumerate(inner):
            depth += c in "(["
            depth -= c in ")]"
            if depth == 0 and inner.startswith(" + ", k):
                cut = k
        off = 0
        expr = inner
        if cut >= 0:
            tail = inner[cut + 3:].strip()
            if re.fullmatch(r"0x[0-9a-f]+|\d+", tail):
                off, expr = int(tail, 0), inner[:cut]
        expr = re.sub(r"\s+", " ", expr.strip())
        k = end
        if k >= len(body) or body[k] != ")":
            continue
        k += 1
        while k < len(body) and body[k].isspace():
            k += 1
        if k >= len(body) or body[k] != "(":
            continue
        cargs, _ = split_args(body, k)
        if expr.startswith("*"):
            out.append((m.start(), expr[1:].strip(), None, off, cargs))
        elif IDENT.match(expr):
            out.append((m.start(), None, expr, off, cargs))
    return out


class Function:
    __slots__ = ("va", "name", "body", "params", "line0", "types", "calls")

    def __init__(self, va, name, body, line0):
        self.va, self.name, self.body, self.line0 = va, name, body, line0
        sig = body.split("{", 1)[0]
        m = re.search(r"\(([^()]*)\)\s*$", sig.strip(), re.S)
        self.params = []
        if m and m.group(1).strip() not in ("", "void"):
            for p in m.group(1).split(","):
                w = re.findall(r"[A-Za-z_]\w*", p)
                self.params.append(w[-1] if w else "")
        self.types = {}   # identifier -> (interface, how)
        self.calls = []


def load_functions(build):
    functions = {}
    for path in sorted(glob.glob(os.path.join(ROOT, "analysis", build, "pseudocode", "**", "*.c"), recursive=True)):
        text = open(path, errors="replace").read()
        heads = list(HEADER.finditer(text))
        for i, h in enumerate(heads):
            end = heads[i + 1].start() if i + 1 < len(heads) else len(text)
            functions[int(h.group(1), 16)] = Function(int(h.group(1), 16), h.group(2), text[h.end():end],
                                                      text.count("\n", 0, h.start()) + 1)
    return functions


def seeds(build):
    out = {}
    path = os.path.join(ROOT, "records", "names.tsv")
    for row in csv.DictReader(open(path), delimiter="\t"):
        if row.get("build") == build and row.get("name") in SEED_NAMES:
            out["DAT_%x" % int(row["va"], 16)] = SEED_NAMES[row["name"]]
        elif row.get("build") == build and row.get("name") == SEED_STATE:
            out["DAT_%x" % (int(row["va"], 16) + STATE_CONTEXT_OFFSET[build])] = "context"
    return out


def progress(build):
    """Prints how much of the boundary records/functions.tsv has at `matches` or better (nothing is written)."""
    out = os.path.join(ROOT, "analysis", build, "renderer", "d3d11_functions.tsv")
    other = {r["va"] for r in csv.DictReader(open(os.path.join(ROOT, "records", "not_direct3d.tsv")), delimiter="\t") if r["build"] == build}
    rows = [r for r in csv.DictReader(open(out), delimiter="\t") if r["function"] not in other]
    size = {r["va"]: int(r["size"]) for r in csv.DictReader(
        open(os.path.join(ROOT, "analysis", build, "functions.tsv")), delimiter="\t")}
    done = {r["va"] for r in csv.DictReader(open(os.path.join(ROOT, "records", "functions.tsv")), delimiter="\t")
            if r["build"] == build and r["status"] in ("matches", "integrated")}
    total = sum(size[r["function"]] for r in rows)
    rebuilt = [r for r in rows if r["function"] in done]
    calls = sum(int(r["calls"]) for r in rows)
    print("%s: %d functions on the Direct3D boundary, %d bytes of code, %d calls" % (build, len(rows), total, calls))
    print("rebuilt and verified: %d functions (%.1f%%), %d bytes (%.1f%%), %d calls (%.1f%%)" % (
        len(rebuilt), 100.0 * len(rebuilt) / len(rows), sum(size[r["function"]] for r in rebuilt),
        100.0 * sum(size[r["function"]] for r in rebuilt) / total, sum(int(r["calls"]) for r in rebuilt),
        100.0 * sum(int(r["calls"]) for r in rebuilt) / calls))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", default="BlackOps3_MSStore")
    ap.add_argument("--progress", action="store_true")
    args = ap.parse_args()
    build = args.build
    if args.progress:
        return progress(build)
    lo, hi = RENDERER_RANGE[build]
    ctx_off = STATE_CONTEXT_OFFSET[build]
    globals_ = seeds(build)
    missing = set(SEED_NAMES) - {n for n in SEED_NAMES if any(v == SEED_NAMES[n] for v in globals_.values())}
    if missing:
        sys.exit("records/names.tsv has no %s for %s" % (", ".join(sorted(missing)), build))
    functions = load_functions(build)
    state_ctx = re.compile(r"\+ 0x%x\)$" % ctx_off)

    def expr_type(fn, e):
        e = strip_casts(e)
        if e in globals_:
            return globals_[e], "global"
        if e in fn.types:
            return fn.types[e]
        if e.startswith("*") and state_ctx.search(e) and e.count("(") <= 3:
            return "context", "state+0x%X" % ctx_off
        return None

    assign = re.compile(r"^\s*([A-Za-z_]\w*) = ([^;]+);", re.M)
    direct = re.compile(r"\b(FUN_[0-9a-f]{9})\s*\(")
    param_types = collections.defaultdict(dict)  # va -> {index: (interface, how)}

    def analyse(fn):
        """Types locals, records calls; returns the typed arguments it passes to other functions."""
        fn.types = {fn.params[i]: t for i, t in param_types[fn.va].items() if i < len(fn.params)}
        fn.calls = []
        body = fn.body
        for _ in range(3):  # locals copied from locals
            changed = False
            for m in assign.finditer(body):
                t = expr_type(fn, m.group(2))
                if t and m.group(1) not in fn.types:
                    fn.types[m.group(1)] = (t[0], "local<-" + t[1])
                    changed = True
            if not changed:
                break
        found = []
        for pos, obj, temp, off, cargs in virtual_calls(body):
            if obj is None:  # vtable in a temporary: the object is the first argument, if the temporary is `*arg0`
                if not cargs:
                    continue
                first = norm(cargs[0])
                loads = re.findall(r"\b%s = ([^;]+);" % re.escape(temp), body)
                if not any(norm(l) == "*" + first or norm(l).endswith(")" + first) and norm(l).startswith("*")
                           for l in loads):
                    continue
                obj = strip_casts(cargs[0])
            elif cargs and norm(cargs[0]) != norm(obj):
                continue  # not `obj->vtbl->f(obj, ...)`
            found.append((pos, strip_casts(obj), off, cargs, not cargs))
        found.sort()
        # Rule 5: an object called past the device's last slot is a context, when every call on it is a context
        # method (slot <= FinishCommandList) and most have that method's argument count. Renderer range only.
        if lo <= fn.va < hi:
            by_obj = collections.defaultdict(list)
            for _, obj, off, cargs, dropped in found:
                by_obj[obj].append((off // 8, None if dropped else len(cargs) - 1))
            for obj, uses in by_obj.items():
                if obj in fn.types or obj in globals_:
                    continue
                if not any(slot > 42 for slot, _ in uses) or any(slot >= len(CONTEXT) for slot, _ in uses):
                    continue
                known = [(slot, argc) for slot, argc in uses if argc is not None]
                fits = sum(1 for slot, argc in known if slot >= 7 and CONTEXT_ARITY[CONTEXT[slot]] == argc)
                if known and fits * 4 >= len(known) * 3:
                    fn.types[obj] = ("context", "slots")
        for pos, obj, off, cargs, dropped in found:
            t = expr_type(fn, obj)
            argc = "" if dropped else len(cargs) - 1
            slot = off // 8
            if t:
                names = INTERFACES[t[0]]
                method = names[slot] if slot < len(names) else "slot%d" % slot
                made = MAKES.get((t[0], method))
                if made and cargs:
                    target = strip_casts(cargs[-1]).lstrip("&")
                    if IDENT.match(target) and target not in fn.types:
                        fn.types[target] = fn.types[target + "[0]"] = (made, "out<-" + method)
                arity = CONTEXT_ARITY.get(method) if t[0] == "context" else None
                fn.calls.append((pos, t[0], slot, method, argc, t[1],
                                 "" if arity is None or dropped else "yes" if arity == argc else "no", ""))
            elif lo <= fn.va < hi:
                g = strip_casts(obj)
                fn.calls.append((pos, "unknown", slot, "Release" if slot == 2 else "AddRef" if slot == 1 else
                                 "QueryInterface" if slot == 0 else "slot%d" % slot, argc, "", "",
                                 g if g.startswith("DAT_") else ""))
        passed = []
        for m in direct.finditer(body):
            callee = int(m.group(1)[4:], 16)
            if callee == fn.va or callee not in functions:
                continue
            cargs, _ = split_args(body, m.end() - 1)
            for i, a in enumerate(cargs):
                t = expr_type(fn, a)
                if t:
                    passed.append((callee, i, t[0], "arg<-%09X" % fn.va))
        return passed

    work = set(functions)
    rounds = 0
    while work:
        rounds += 1
        nxt = set()
        for va in sorted(work):
            for callee, i, iface, how in analyse(functions[va]):
                if i not in param_types[callee]:
                    param_types[callee][i] = (iface, how)
                    nxt.add(callee)
        work = nxt
        if rounds > 40:
            sys.exit("type propagation did not settle")

    out = os.path.join(ROOT, "analysis", build, "renderer")
    os.makedirs(out, exist_ok=True)
    per_fn = collections.OrderedDict()
    per_method = collections.defaultdict(lambda: [0, set()])
    with open(os.path.join(out, "d3d11_calls.tsv"), "w", newline="") as f:
        w = csv.writer(f, delimiter="\t", lineterminator="\n")
        w.writerow(["function", "name", "offset", "interface", "slot", "method", "argc", "typed_by", "arity_fits",
                    "object"])
        for va in sorted(functions):
            fn = functions[va]
            for pos, iface, slot, method, argc, how, fits, obj in fn.calls:
                w.writerow(["%09X" % va, fn.name, pos, iface, slot, method, argc, how, fits, obj])
                per_fn.setdefault(va, []).append((iface, method))
                per_method[(iface, slot, method)][0] += 1
                per_method[(iface, slot, method)][1].add(va)
    with open(os.path.join(out, "d3d11_functions.tsv"), "w", newline="") as f:
        w = csv.writer(f, delimiter="\t", lineterminator="\n")
        w.writerow(["function", "name", "calls", "typed_calls", "interfaces", "methods"])
        for va, calls in per_fn.items():
            typed = [c for c in calls if c[0] != "unknown"]
            counts = collections.Counter("%s.%s" % c for c in calls)
            w.writerow(["%09X" % va, functions[va].name, len(calls), len(typed),
                        ",".join(sorted({c[0] for c in calls})),
                        " ".join("%s:%d" % kv for kv in sorted(counts.items()))])
    with open(os.path.join(out, "d3d11_methods.tsv"), "w", newline="") as f:
        w = csv.writer(f, delimiter="\t", lineterminator="\n")
        w.writerow(["interface", "slot", "method", "calls", "functions"])
        for (iface, slot, method), (n, fns) in sorted(per_method.items()):
            w.writerow([iface, slot, method, n, len(fns)])
    typed_fns = sum(1 for c in per_fn.values() if any(x[0] != "unknown" for x in c))
    total = sum(len(c) for c in per_fn.values())
    typed = sum(1 for c in per_fn.values() for x in c if x[0] != "unknown")
    print("%s: %d calls in %d functions (%d typed in %d functions), %d rounds" %
          (build, total, len(per_fn), typed, typed_fns, rounds))


if __name__ == "__main__":
    main()
