"""P0060: a pipeline without a geometry shader unsets one the state last bound (B0060).

R_SetShaderPipeline is run, original and enhanced, on every eighth differential input
(tests/differential/test_r_device_layer.py pipeline_inputs, 50 cases spread across the seeds). For type 1 and 2 pipelines the enhanced build adds
one GSSetShader(nullptr) call when the state's geometry-shader slot is non-null, clearing it; everything else
(the calls, their arguments, writes and results) is the original's. The attack case binds a geometry shader in
the state and calls a type 1 pipeline: the original forgets it without a device call, the enhanced build unbinds it.
"""
import struct

import test_r_device_layer as D
from harness import _MACHINES, SCRATCH
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9

SYM = "?R_SetShaderPipeline@@YAXPEADPEBD@Z"
GS = 0xB8


def run(env, inp, original):
    return env.call(SYM, inp["args"], "void", inp["setup"], None, None, original=original)


def is_gs_clear(call):
    return call[0] == "com" and call[2] == GS and call[4] == 0 and call[5] == 0 and call[6] == 0


def test_differential_inputs(env):
    same = extra = 0
    for inp in D.pipeline_inputs()[::8]:
        want, got = run(env, inp, True), run(env, inp, False)
        if isinstance(want[0], str) and want[0].startswith("fault"):
            continue
        if (got[0], got[1], got[2], got[3]) == (want[0], want[1], want[2], want[3]):
            same += 1
            continue
        assert got[0] is None and got[1] == want[1] and got[2] == want[2], "unexpected change besides the call"
        wo, go = list(want[3]), list(got[3])
        added = [c for c in go if is_gs_clear(c)]
        if added:
            for c in added:
                assert c in go
                go.remove(c)
        # the only added calls are geometry-shader unbinds, and removing them leaves the original's list
        assert go == wo, (len(go), len(wo))
        assert len(added) >= 1, "the enhanced build added no geometry unbind"
        # pipeline type 1 or 2 (the ones with no geometry shader stage) and the geometry slot was bound
        kind = struct.unpack_from("<i", inp["args"][1], 0)[0]
        assert kind in (1, 2), kind
        extra += 1
    assert extra >= 5 and same >= 10, (extra, same)


def attack_input():
    pipeline = bytearray(0x50)
    struct.pack_into("<i", pipeline, 0, 1)       # type 1: vertex + pixel only
    struct.pack_into("<I", pipeline, 0x10, 4)
    gs_shader = SCRATCH + 0xB0000
    fields = {0x1D60: 0, 0x1D78: 0, 0x1D98: 0, 0x1DA0: 0, 0x1DA8: 0, 0x1DB0: gs_shader, 0x1DB8: 0, 0x1DC0: 0,
              0x1DC8: 0, 0x1DD8: struct.pack("<i", 4), 0x1DDC: bytes(6)}

    def setup(w):
        D.model(objects=12, kind="ID3D11Shader")(w)

    return {"args": [D.state_bytes(fields), bytes(pipeline)], "setup": setup}


def test_type_1_pipeline_unbinds_a_bound_geometry_shader(env):
    inp = attack_input()
    want, got = run(env, inp, True), run(env, inp, False)
    wg = [c for c in want[3] if is_gs_clear(c)]
    gg = [c for c in got[3] if is_gs_clear(c)]
    assert wg == [], "the original no longer leaves the geometry shader bound"
    assert len(gg) == 1, gg
    # both clear the state's geometry slot; the enhanced build's extra call is the unbind
    assert want[1][0][0x1DB0:0x1DB8] == b"\x00" * 8 and got[1][0][0x1DB0:0x1DB8] == b"\x00" * 8
    rem = [c for c in got[3] if not is_gs_clear(c)]
    assert rem == want[3]
