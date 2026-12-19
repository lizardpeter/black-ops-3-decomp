"""P0073: R_FlushConstantBuffers / sub_141DF1D00 check Map's result (B0053).

Successful flushes (differential inputs sample) are identical to the original. When Map fails (negative HRESULT),
the original copies into the (uninitialised) mapped pointer, unmaps the buffer and clears the dirty byte anyway;
the enhanced build copies nothing, does not unmap and keeps the dirty byte set so the upload is retried.
"""
import struct

import test_r_device_layer as D
import syms
from com import ComModel
from harness import _MACHINES, SCRATCH

FLUSH = "?R_FlushConstantBuffers@@YAXPEAD@Z"
TWIN = "?sub_141DF1D00@@YAXPEAD@Z"
SAMPLER = "?sub_141D4A500@@YAXG@Z"


def run(env, symbol, inp, original):
    return env.call(symbol, inp["args"], "void", inp["setup"], None, None, original=original)


def test_successful_flush_is_unchanged(env):
    for symbol, seed in ((FLUSH, 0x141DF1E00), (TWIN, 0x141DF1D00)):
        for inp in D.flush_inputs(seed)[::8]:
            want, got = run(env, symbol, inp, True), run(env, symbol, inp, False)
            assert (got[0], got[1], got[2], got[3]) == (want[0], want[1], want[2], want[3]), symbol


def failing_flush_input():
    dirty = bytes([1] * 12)
    fields = {0x5660: dirty}
    for i in range(12):
        fields[0x5600 + i * 8] = SCRATCH + 0x40000 + i * 0x10000

    def setup(w):
        holds = {}

        def on_map(call):
            va = call.model.alloc(b"\xEE" * 0x10000)
            holds[call.arg(0)] = va
            call.write(call.arg(4), struct.pack("<QII", va, 0, 0))
            return -1  # E_OUTOFMEMORY / device removed

        def on_unmap(call):
            buf = call.arg(0)
            _MACHINES[id(call.mu)].observed.append(("mapped", bytes(call.mu.mem_read(holds[buf], 0x10000))))
            return 0

        D.model(results={(D.CTX, D.MAP): on_map, (D.CTX, D.UNMAP): on_unmap}, objects=12,
                kind="ID3D11Resource")(w)
        for i in range(12):
            w.u64(syms.va("dx_constantBuffers") + i * 8, D.OBJ(1 + i))
            w.write(SCRATCH + 0x40000 + i * 0x10000, bytes((i + j) & 0xFF for j in range(256)) * 16)
        w.write(syms.static("gfx_d3d/r_init.cpp", "s_constantBufferSize"), struct.pack("<12I", *D.SIZES))

    return {"args": [D.state_bytes(fields)], "setup": setup}


def test_failed_map_copies_nothing_and_keeps_dirty(env):
    for symbol in (FLUSH, TWIN):
        inp = failing_flush_input()
        want, got = run(env, symbol, inp, True), run(env, symbol, inp, False)
        # original copies into the mapping and unmaps it (12 times) and clears the dirty bytes
        assert len([c for c in want[3] if c[0] == "mapped"]) == 12
        assert want[1][0][0x5660:0x566C] == bytes(12)
        # enhanced copies nothing, never unmaps, and keeps the dirty bytes so the next flush retries
        assert [c for c in got[3] if c[0] == "mapped"] == []
        assert got[2] == {} or not any(k in got[2] for k in range(0x5660, 0x566C))
        assert got[1][0][0x5660:0x566C] == bytes([1] * 12)


def test_sampler_state_quality_is_clamped(env):
    # normal qualities 0..2 are unchanged
    for inp in D.sampler_state_inputs()[::16]:
        want = env.call(SAMPLER, inp["args"], "void", inp["setup"], inp["fakes"], None, original=True)
        got = env.call(SAMPLER, inp["args"], "void", inp["setup"], inp["fakes"], None, original=False)
        assert (got[0], got[1], got[2], got[3]) == (want[0], want[1], want[2], want[3])

    def make(value, quality):
        def setup(w):
            def create(call):
                _MACHINES[id(call.mu)].observed.append(("CreateSamplerState", bytes(call.mu.mem_read(call.arg(0), 0x34))))
                call.write(call.arg(1), struct.pack("<Q", 0x5C700000 + value))
                return 0
            mdl = ComModel(D.SIGS, {(D.DEVICE_KIND, D.CREATE_SAMPLER): create})
            mdl.install(w.m)
            w.u64(syms.va("dx_device"), mdl.new(D.DEVICE_KIND))
            w.u64(syms.va("dx_samplerStates") + value * 8, 0)
        return {"args": [value], "setup": setup, "fakes": D.int_dvar(quality)}

    def desc(quality, value=0x3):
        r = env.call(SAMPLER, make(value, quality)["args"], "void", make(value, quality)["setup"], D.int_dvar(quality),
                     None, original=False)
        return next(c[1] for c in r[3] if c[0] == "CreateSamplerState")

    assert desc(3) == desc(2, 0x3) and desc(100) == desc(2, 0x3)
    assert desc(-1) == desc(0, 0x3) and desc(-100) == desc(0, 0x3)
