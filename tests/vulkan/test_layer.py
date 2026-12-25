#!/usr/bin/env python3
"""Build and run tests/vulkan/test_layer.cpp: the Vulkan versions of the renderer's device-layer functions against the
reconstruction of the originals, and scenes drawn through them. No game files needed.

    python3 tests/vulkan/test_layer.py [state|create|present|start|draw] [--seeds 1,2,3]

The engine files are compiled for this machine from src/ and enhanced/gfx_d3d; the Windows headers they include are the
build's own (tools/recon/include) with Windows' 32-bit `long` written as int and its 16-bit wchar_t as char16_t.
"""
import re
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
import test_convert as asm  # noqa: E402
from test_convert import OUT, declare, graphics, imm, ins, r, reg  # noqa: E402

# the enhanced versions first: as in the game's build, the first definition of a function is the one used
ENGINE = ["enhanced/gfx_d3d/r_shade.cpp", "enhanced/gfx_d3d/rb_shade.cpp", "enhanced/gfx_d3d/r_state_utils.cpp",
          "enhanced/gfx_d3d/rb_lighting.cpp", "enhanced/gfx_d3d/rb_postfx.cpp", "enhanced/effectscore/fx_compute_render.cpp",
          "src/gfx_d3d/r_state.cpp", "src/gfx_d3d/r_state_utils.cpp", "src/gfx_d3d/r_constantbuffers.cpp",
          "src/gfx_d3d/r_meshdata.cpp", "src/gfx_d3d/r_image.cpp", "src/gfx_d3d/r_buffers.cpp",
          "src/gfx_d3d/r_rendertarget_pc.cpp", "src/gfx_d3d/r_init.cpp", "src/gfx_d3d/r_cmdbuf.cpp", "src/gfx_d3d/r_fence.cpp",
          "src/gfx_d3d/r_startup.cpp", "src/gfx_d3d/rb_shade.cpp", "src/gfx_d3d/rb_backend.cpp", "src/gfx_d3d/r_fontcache.cpp",
          "src/gfx_d3d/rb_query.cpp", "src/gfx_d3d/rb_draw3d.cpp", "src/effectscore/fx_lens_flares_manager.cpp", "src/gfx_d3d/rb_postfx.cpp", "src/gfx_d3d/rb_lighting.cpp",
          "src/gfx_d3d/rb_sunshadow.cpp", "src/gfx_d3d/rb_antialias.cpp", "src/effectscore/fx_compute_render.cpp", "src/gfx_d3d/r_oit.cpp", "src/gfx_d3d/r_code_image.cpp", "src/database/db_load.cpp", "src/cinematic/cinematic_mp4.cpp",
          "src/gfx_d3d/r_videomode.cpp", "src/win32/win_wndproc.cpp",
          "src/gfx_d3d/r_capture.cpp", "src/gfx_d3d/r_settings.cpp", "src/glass/glass_renderer.cpp"]


def shaders():
    """The scenes' shaders, in the game's bytecode."""
    v, o = (lambda n, **k: reg("input", n, **k)), (lambda n, **k: reg("output", n, **k))
    cb = lambda slot, row, **k: reg("constant_buffer", slot, row, **k)  # noqa: E731
    dcl_cb = lambda slot, rows: [asm.OP["dcl_constantbuffer"] | 4 << 24, *reg("constant_buffer", slot, rows)]  # noqa: E731
    out = {}
    # b1[0]: the target's size and its inverse. Pixels to clip space, y down.
    out["layer_vs"] = graphics("vs", [("POSITION", 0, 3, 0, 15), ("COLOR", 0, 3, 1, 15), ("TEXCOORD", 0, 3, 2, 3)],
        [("SV_Position", 1, 3, 0, 15), ("COLOR", 0, 3, 1, 15), ("TEXCOORD", 0, 3, 2, 3)],
        [dcl_cb(1, 1), declare("dcl_input", v(0, mask="xyzw")), declare("dcl_input", v(1, mask="xyzw")),
         declare("dcl_input", v(2, mask="xy")), declare("dcl_output_siv", o(0, mask="xyzw"), 1),
         declare("dcl_output", o(1, mask="xyzw")), declare("dcl_output", o(2, mask="xy"))],
        [ins("mul", r(0, mask="xy"), v(0), cb(1, 0, swizzle="zwzw")),
         ins("mad", o(0, mask="xy"), r(0), imm(2.0, -2.0, 0.0, 0.0), imm(-1.0, 1.0, 0.0, 0.0)),
         ins("mov", o(0, mask="zw"), v(0)), ins("mov", o(1, mask="xyzw"), v(1)), ins("mov", o(2, mask="xy"), v(2))])
    inputs = [("SV_Position", 1, 3, 0, 15), ("COLOR", 0, 3, 1, 15), ("TEXCOORD", 0, 3, 2, 3)]
    ps = [declare("dcl_input_ps", v(1, mask="xyzw"), mode=2), declare("dcl_input_ps", v(2, mask="xy"), mode=2),
          declare("dcl_output", o(0, mask="xyzw"))]
    texture = [[asm.OP["dcl_resource"] | 3 << 11 | 4 << 24, *reg("resource", 0, mask="xyzw"), 0x5555],
               [asm.OP["dcl_sampler"] | 3 << 24, 0x00106000, 0]]
    # t0 * vertex colour * b3[1] + the material's b4[0]
    out["layer_ps"] = graphics("ps", inputs, [("SV_Target", 0, 3, 0, 15)], [dcl_cb(3, 2), dcl_cb(4, 1), *texture, *ps],
        [ins("sample", r(0, mask="xyzw"), v(2), reg("resource", 0), [0x00106000, 0]),
         ins("mul", r(0, mask="xyzw"), r(0), v(1)), ins("mad", o(0, mask="xyzw"), r(0), cb(3, 1), cb(4, 0))])
    out["layer_buffer_ps"] = graphics("ps", inputs, [("SV_Target", 0, 3, 0, 15)],
        [[asm.OP["dcl_resource_raw"] | 3 << 24, *reg("resource", 1, mask="xyzw")], *ps],
        [ins("ld_raw", o(0, mask="xyzw"), imm(0), reg("resource", 1))])
    # u0 = u0 * b3[1].z + b3[1].x
    body = [asm.ins("ld_raw", r(0, mask="xyzw"), imm(0), reg("uav", 0)),
            ins("mad", r(0, mask="xyzw"), r(0), cb(3, 1, swizzle="zzzz"), cb(3, 1, swizzle="xxxx")),
            ins("store_raw", reg("uav", 0, mask="xyzw"), imm(0), r(0))]
    words = [w for i in [dcl_cb(3, 2), [asm.OP["dcl_uav_raw"] | 3 << 24, *reg("uav", 0, mask="xyzw")],
                         [asm.OP["dcl_temps"] | 2 << 24, 1], [asm.OP["dcl_thread_group"] | 4 << 24, 1, 1, 1], *body, ins("ret")] for w in i]
    import struct
    empty = struct.pack("<II", 0, 8)
    out["layer_cs"] = asm.dxbc.container([("ISGN", empty), ("OSGN", empty),
                                          ("SHEX", struct.pack(f"<{len(words) + 2}I", 0x50050, len(words) + 2, *words))])
    # u0[pixel] = t0[pixel].yzxw, over groups of 8 by 8; and the other way round
    names = __import__("dxbc").OPERANDS
    thread = names[32]
    compute = lambda words: asm.dxbc.container([("ISGN", empty), ("OSGN", empty),  # noqa: E731
                                                ("SHEX", struct.pack(f"<{len(words) + 2}I", 0x50050, len(words) + 2, *words))])
    for name, order in (("layer_blur_cs", "yzxw"), ("layer_blur_back_cs", "zxyw")):
        out[name] = compute([w for i in [[asm.OP["dcl_resource"] | 3 << 11 | 4 << 24, *reg("resource", 0, mask="xyzw"), 0x5555],
                         [asm.OP["dcl_uav_typed"] | 3 << 11 | 4 << 24, *reg("uav", 0, mask="xyzw"), 0x5555],
                         [asm.OP["dcl_input"] | 2 << 24, reg(thread, mask="xy")[0]], [asm.OP["dcl_temps"] | 2 << 24, 2],
                         [asm.OP["dcl_thread_group"] | 4 << 24, 8, 8, 1],
                         ins("mov", r(0, mask="xy"), reg(thread, swizzle="xyyy")), ins("mov", r(0, mask="zw"), imm(0, 0, 0, 0)),
                         ins("ld", r(1, mask="xyzw"), r(0), reg("resource", 0)),
                         ins("store_uav_typed", reg("uav", 0, mask="xyzw"), reg(thread, swizzle="xyyy"), r(1, swizzle=order)), ins("ret")] for w in i])
    # one more in the counter of u0 and of u1 for each group
    queues = [[asm.OP["dcl_uav_structured"] | 1 << 23 | 4 << 24, *reg("uav", n, mask="xyzw"), 4] for n in (0, 1)]
    one = [asm.OP["dcl_thread_group"] | 4 << 24, 1, 1, 1]
    out["layer_count_cs"] = compute([w for i in [*queues, [asm.OP["dcl_temps"] | 2 << 24, 1], one,
                         ins("imm_atomic_alloc", r(0, mask="x"), reg("uav", 0, mask="xyzw")),
                         ins("imm_atomic_alloc", r(0, mask="x"), reg("uav", 1, mask="xyzw")), ins("ret")] for w in i])
    # u2: an eighth of the first counter by 1, and a sixteenth of the second by 2
    put = lambda at, value: ins("store_uav_typed", reg("uav", 2, mask="xyzw"), imm(at, 0, 0, 0), value)  # noqa: E731
    out["layer_arguments_cs"] = compute([w for i in [*queues, [asm.OP["dcl_uav_typed"] | 1 << 11 | 4 << 24, *reg("uav", 2, mask="xyzw"), 0x4444],
                         [asm.OP["dcl_temps"] | 2 << 24, 1], one,
                         ins("imm_atomic_alloc", r(0, mask="x"), reg("uav", 0, mask="xyzw")), ins("ushr", r(0, mask="xyzw"), r(0, swizzle="x"), imm(3, 3, 3, 3)),
                         put(0, r(0)), put(1, imm(1, 1, 1, 1)), put(2, imm(1, 1, 1, 1)),
                         ins("imm_atomic_alloc", r(0, mask="x"), reg("uav", 1, mask="xyzw")), ins("ushr", r(0, mask="xyzw"), r(0, swizzle="x"), imm(4, 4, 4, 4)),
                         put(3, r(0)), put(4, imm(2, 2, 2, 2)), put(5, imm(1, 1, 1, 1)), ins("ret")] for w in i])
    # for the lighting and the colour table (layer_lighting.h): each writes where it runs
    def make(name, *body):
        words = [w for i in [*body, ins("ret")] for w in i]
        out[name] = asm.dxbc.container([("ISGN", empty), ("OSGN", empty), ("SHEX", struct.pack(f"<{len(words) + 2}I", 0x50050, len(words) + 2, *words))])
    typed = lambda dimension: [asm.OP["dcl_uav_typed"] | dimension << 11 | 4 << 24, *reg("uav", 0, mask="xyzw"), 0x5555]  # noqa: E731
    temps, groups = (lambda n: [asm.OP["dcl_temps"] | 2 << 24, n]), (lambda *n: [asm.OP["dcl_thread_group"] | 4 << 24, *n])
    # u5: counts of groups for DispatchIndirect: 1 1 1 as the fourth, 2 1 1 as the sixth
    make("layer_args_cs", [asm.OP["dcl_uav_raw"] | 3 << 24, *reg("uav", 5, mask="xyzw")], groups(1, 1, 1),
            ins("store_raw", reg("uav", 5, mask="xyz"), imm(36), imm(1, 1, 1, 0)), ins("store_raw", reg("uav", 5, mask="xyz"), imm(60), imm(2, 1, 1, 0)))
    # u0[pixel + 32] = green
    make("layer_tile_cs", typed(3), [asm.OP["dcl_input"] | 2 << 24, reg(thread, mask="xy")[0]], temps(1), groups(8, 8, 1),
            ins("iadd", r(0, mask="xy"), reg(thread, swizzle="xyyy"), imm(32, 32, 0, 0)),
            ins("store_uav_typed", reg("uav", 0, mask="xyzw"), r(0, swizzle="xyyy"), imm(0.0, 1.0, 0.0, 1.0)))
    # u0[texel] = its place / 31, in a texture with depth
    make("layer_lut_cs", typed(5), [asm.OP["dcl_input"] | 2 << 24, reg(thread, mask="xyz")[0]], temps(1), groups(8, 8, 8),
            ins("utof", r(0, mask="xyz"), reg(thread, swizzle="xyzz")), ins("mul", r(0, mask="xyz"), r(0), imm(1 / 31, 1 / 31, 1 / 31, 0.0)),
            ins("mov", r(0, mask="w"), imm(1.0)), ins("store_uav_typed", reg("uav", 0, mask="xyzw"), reg(thread, swizzle="xyzz"), r(0)))
    for name, data in out.items():
        (OUT / f"{name}.dxbc").write_bytes(data)


def build():
    OUT.mkdir(parents=True, exist_ok=True)
    headers, objects = OUT / "windows", OUT / "layer"
    headers.mkdir(exist_ok=True)
    objects.mkdir(exist_ok=True)
    for name in ("windows.h", "winuser.h", "dxgi.h"):
        text = (ROOT / "tools" / "recon" / "include" / name).read_text()
        text = re.sub(r"(?<!long )\blong\b(?! long)", "int", text).replace("wchar_t", "char16_t")
        (headers / name).write_text(text)
    flags = ["clang++", "-std=c++17", "-g", "-Wall", "-Werror", "-Wno-unused", "-fno-exceptions", "-ffunction-sections", "-D__asm__(...)=", "-D__declspec(x)=",
             f"-I{headers}", "-idirafter", ROOT / "tools" / "recon" / "include", f"-I{ROOT / 'include'}",
             f"-I{ROOT / 'enhanced' / 'gfx_vk'}"]
    # The engine's files stay as written, call for call: the test replaces functions in place, as the loader does.
    sources = [(ROOT / s, "-O0") for s in ENGINE]
    sources += [(p, "-O1") for p in sorted((ROOT / "enhanced" / "gfx_vk").glob("*.cpp")) if p.name != "vk_platform_win32.cpp"]
    sources += [(HERE / "platform_host.cpp", "-O1"), (HERE / "test_layer.cpp", "-O0")]
    made = []
    for source, level in sources:
        made.append(objects / ("_".join(source.relative_to(ROOT).with_suffix("").parts) + ".o"))
        subprocess.run([*flags, level, "-c", source, "-o", made[-1]], check=True)
    exe = OUT / "test_layer"
    subprocess.run(["clang++", "-Wl,-z,muldefs", "-Wl,--gc-sections", *made, "-ldl", "-pthread", "-o", exe], check=True)
    return exe


# Vulkan versions the test calls by their own name instead of through the original's: the loaders and the device's start
CALLED_DIRECTLY = {"Load_BuildVertexDecl", "sub_1414A6F20", "sub_1414A6FF0", "sub_1414A70C0", "sub_1414A7190", "sub_1414A7260", "sub_1414A7330",
                   "sub_1414A7400", "sub_141D46220", "sub_141DAA790", "sub_141DAB1C0", "sub_141DAB250", "sub_141DAD0C0"}


def check_ported():
    """What layer.h names must be what test_layer.cpp redirects: a function left out would quietly run the original's code."""
    header = (ROOT / "enhanced" / "gfx_vk" / "layer.h").read_text().split("\nnamespace gfxvk", 1)[1].split("// ---- shared by these files")[0]
    named = set(re.findall(r"(?m)^\w[\w\*& ]*?[ \*](\w+)\(", header))
    test = (HERE / "test_layer.cpp").read_text().split("#define PORTED(X)")[1].split("#define X(name)")[0]
    missing = named - set(re.findall(r"X\((\w+)\)", test)) - CALLED_DIRECTLY
    if missing:
        sys.exit(f"test_layer.cpp's PORTED lacks {', '.join(sorted(missing))}")


def main():
    check_ported()
    exe = build()
    shaders()
    seeds = sys.argv[sys.argv.index("--seeds") + 1].split(",") if "--seeds" in sys.argv else ["1", "2", "3"]
    runs = [("state", s) for s in seeds] + [("create", s) for s in seeds] + [("present", seeds[0]), ("latch", "0")] + [("start", n) for n in "012"] + [("draw", str(OUT))] * 2
    failed = False
    shutil.rmtree(OUT / "cache", ignore_errors=True)
    drawn = []
    for mode, argument in runs:
        if any(a in ("state", "create", "present", "start", "draw", "latch") for a in sys.argv[1:]) and mode not in sys.argv[1:]:
            continue
        result = subprocess.run([exe, mode, argument], capture_output=True, text=True, timeout=600,
                                env={**asm.SYNC, "VK_INSTANCE_LAYERS": "VK_LAYER_KHRONOS_validation"} if mode == "start" else asm.SYNC)
        lines = (result.stdout + result.stderr).splitlines()
        messages = [line for line in lines if "VUID" in line or "SYNC-HAZARD" in line or "Validation Error" in line or "Validation Warning" in line]
        ok = result.returncode == 0 and not messages
        if mode == "draw":  # first with converted shaders, then with the same ones from the disk
            drawn += [tuple(map(int, m.groups())) for line in lines if (m := re.match(r"cache: (\d+) loaded, (\d+) written, (\d+) dropped", line))]
            if drawn and drawn[-1] != ((0, drawn[0][1], 0) if len(drawn) == 1 else (drawn[0][1], 0, 0)) or not drawn or not drawn[0][1]:
                ok = False
                lines = [f"the shaders from the disk: {drawn}"]
        failed |= not ok
        print(f"{'ok  ' if ok else 'FAIL'} {mode} {argument if mode != 'draw' else ''}")
        if not ok:
            print(f"exit {result.returncode}\n" + "\n".join(line[:400] for line in lines[:12] + lines[-4:]))
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
