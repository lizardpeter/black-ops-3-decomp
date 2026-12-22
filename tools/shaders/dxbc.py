"""Reading Direct3D shader bytecode (DXBC containers with SM4/SM5 tokens): the container's chunks and a decoder of the
token stream, for the tools here. The converter that ships is C++ (enhanced/gfx_vk/dxbc_convert.cpp); this one is for inventories
and for looking at a shader.
"""
import math
import struct
from collections import namedtuple

STAGES = ("ps", "vs", "gs", "hs", "ds", "cs")
OPS = """add and break breakc call callc case continue continuec cut default deriv_rtx deriv_rty discard div dp2 dp3 dp4
else emit emitthencut endif endloop endswitch eq exp frc ftoi ftou ge iadd if ieq ige ilt imad imax imin imul ine ineg
ishl ishr itof label ld ld_ms log loop lt mad min max customdata mov movc mul ne nop not or resinfo ret retc round_ne
round_ni round_pi round_z rsq sample sample_c sample_c_lz sample_l sample_d sample_b sqrt switch sincos udiv ult uge
umul umad umax umin ushr utof xor dcl_resource dcl_constantbuffer dcl_sampler dcl_index_range dcl_outputtopology
dcl_inputprimitive dcl_maxout dcl_input dcl_input_sgv dcl_input_siv dcl_input_ps dcl_input_ps_sgv dcl_input_ps_siv
dcl_output dcl_output_sgv dcl_output_siv dcl_temps dcl_indexabletemp dcl_globalflags reserved_10 lod gather4 sample_pos
sample_info reserved_10_1 hs_decls hs_control_point_phase hs_fork_phase hs_join_phase emit_stream cut_stream
emitthencut_stream interface_call bufinfo deriv_rtx_coarse deriv_rtx_fine deriv_rty_coarse deriv_rty_fine gather4_c
gather4_po gather4_po_c rcp f32tof16 f16tof32 uaddc usubb countbits firstbit_hi firstbit_lo firstbit_shi ubfe ibfe bfi
bfrev swapc dcl_stream dcl_function_body dcl_function_table dcl_interface dcl_input_control_point_count
dcl_output_control_point_count dcl_tess_domain dcl_tess_partitioning dcl_tess_output_primitive dcl_hs_max_tessfactor
dcl_hs_fork_phase_instance_count dcl_hs_join_phase_instance_count dcl_thread_group dcl_uav_typed dcl_uav_raw
dcl_uav_structured dcl_tgsm_raw dcl_tgsm_structured dcl_resource_raw dcl_resource_structured ld_uav_typed
store_uav_typed ld_raw store_raw ld_structured store_structured atomic_and atomic_or atomic_xor atomic_cmp_store
atomic_iadd atomic_imax atomic_imin atomic_umax atomic_umin imm_atomic_alloc imm_atomic_consume imm_atomic_iadd
imm_atomic_and imm_atomic_or imm_atomic_xor imm_atomic_exch imm_atomic_cmp_exch imm_atomic_imax imm_atomic_imin
imm_atomic_umax imm_atomic_umin sync dadd dmax dmin dmul deq dge dlt dne dmov dmovc dtof ftod eval_snapped
eval_sample_index eval_centroid dcl_gs_instance_count""".split()
OPERANDS = """temp input output indexable_temp imm32 imm64 sampler resource constant_buffer immediate_constant_buffer label
input_primitive_id output_depth null rasterizer output_coverage_mask stream function_body function_table interface
function_input function_output output_control_point_id input_fork_instance_id input_join_instance_id input_control_point
output_control_point input_patch_constant input_domain_point this_pointer uav tgsm input_thread_id input_thread_group_id
input_thread_id_in_group input_coverage_mask input_thread_id_in_group_flattened input_gs_instance_id
output_depth_ge output_depth_le cycle_counter""".split()
DIMENSIONS = """unknown buffer texture1d texture2d texture2dms texture3d texturecube texture1darray texture2darray
texture2dmsarray texturecubearray raw_buffer structured_buffer""".split()
CUSTOMDATA = 53

Operand = namedtuple("Operand", "type components mode swizzle indexes modifier values")
Instruction = namedtuple("Instruction", "op name token operands tail offset")


def chunks(data):
    if data[:4] != b"DXBC":
        raise ValueError("not a DXBC container")
    count, = struct.unpack_from("<I", data, 28)
    out = []
    for at in struct.unpack_from(f"<{count}I", data, 32):
        tag, size = data[at:at + 4].decode("latin1"), struct.unpack_from("<I", data, at + 4)[0]
        out.append((tag, data[at + 8:at + 8 + size]))
    return out


def _md5_block(state, block):
    a, b, c, d = state
    x = struct.unpack("<16I", block)
    for i in range(64):
        if i < 16:
            f, g = b & c | ~b & d, i
        elif i < 32:
            f, g = d & b | ~d & c, (5 * i + 1) % 16
        elif i < 48:
            f, g = b ^ c ^ d, (3 * i + 5) % 16
        else:
            f, g = c ^ (b | ~d & 0xFFFFFFFF), 7 * i % 16
        f = f + a + _SINES[i] + x[g] & 0xFFFFFFFF
        shift = _SHIFTS[i // 16][i % 4]
        a, d, c, b = d, c, b, b + (f << shift | f >> 32 - shift) & 0xFFFFFFFF
    return [p + q & 0xFFFFFFFF for p, q in zip(state, (a, b, c, d))]


_SINES = [int(abs(math.sin(i + 1)) * 2**32) & 0xFFFFFFFF for i in range(64)]
_SHIFTS = ((7, 12, 17, 22), (5, 9, 14, 20), (4, 11, 16, 23), (6, 10, 15, 21))


def checksum(data):
    """The hash a container carries at byte 4: MD5 of what follows it, except for how the end is padded."""
    body = data[20:]
    bits, whole = len(body) * 8, len(body) // 64 * 64
    state = [0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476]
    for at in range(0, whole, 64):
        state = _md5_block(state, body[at:at + 64])
    rest = body[whole:] + b"\x80"
    first, last = struct.pack("<I", bits & 0xFFFFFFFF), struct.pack("<I", bits >> 2 & 0xFFFFFFFF | 1)
    if len(rest) > 56:
        state = _md5_block(state, rest.ljust(64, b"\0"))
        state = _md5_block(state, first + bytes(56) + last)
    else:
        state = _md5_block(state, first + rest.ljust(56, b"\0") + last)
    return struct.pack("<4I", *state)


def container(parts):
    """A container of (tag, body) chunks."""
    at, offsets, body = 32 + 4 * len(parts), [], b""
    for tag, data in parts:
        offsets.append(at + len(body))
        body += tag.encode("latin1") + struct.pack("<I", len(data)) + data
    whole = b"DXBC" + bytes(16) + struct.pack(f"<3I{len(parts)}I", 1, at + len(body), len(parts), *offsets) + body
    return whole[:4] + checksum(whole) + whole[20:]


def program(data):
    """(stage, 'major.minor', tokens after the length token)"""
    for tag, body in chunks(data):
        if tag in ("SHDR", "SHEX"):
            words = struct.unpack(f"<{len(body) // 4}I", body)
            return STAGES[words[0] >> 16], f"{words[0] >> 4 & 0xF}.{words[0] & 0xF}", words[2:words[1]]
    raise ValueError("no program")


def signature(data, tag):
    """[(semantic, index, system value, component type, register, mask, read/never-written mask)]"""
    for name, body in chunks(data):
        if name == tag:
            count, _ = struct.unpack_from("<II", body)
            out = []
            for i in range(count):
                at, index, sv, kind, reg, mask, rw = struct.unpack_from("<IIIIIBB", body, 8 + i * 24)
                out.append((body[at:body.index(b"\0", at)].decode(), index, sv, kind, reg, mask, rw))
            return out
    return []


def operand(words, i):
    token = words[i]
    i += 1
    modifier = 0
    extended = token >> 31
    while extended:
        if words[i] & 0x3F == 1:
            modifier = words[i] >> 6 & 0xFF
        extended = words[i] >> 31
        i += 1
    count = {0: 0, 1: 1, 2: 4}.get(token & 3, 0)
    kind = OPERANDS[token >> 12 & 0xFF]
    mode, swizzle = None, None
    if count == 4:
        mode = ("mask", "swizzle", "select1")[token >> 2 & 3]
        swizzle = token >> 4 & 0xF if mode == "mask" else token >> 4 & (0xFF if mode == "swizzle" else 3)
    indexes, values = [], None
    if kind == "imm32":
        values = words[i:i + count]
        i += count
    elif kind == "imm64":
        values = words[i:i + 2 * count]
        i += 2 * count
    for d in range(token >> 20 & 3):
        rep = token >> 22 + 3 * d & 7
        offset, relative = 0, None
        if rep in (0, 3):
            offset = words[i]
            i += 1
        elif rep in (1, 4):
            i += 2
        if rep in (2, 3, 4):
            relative, i = operand(words, i)
        indexes.append((offset, relative))
    return Operand(kind, count, mode, swizzle, indexes, modifier, values), i


# Declarations whose operands are followed by plain words, and the ones that have none
WORDS_ONLY = {"dcl_temps", "dcl_indexabletemp", "dcl_globalflags", "dcl_maxout", "dcl_outputtopology",
              "dcl_inputprimitive", "dcl_input_control_point_count", "dcl_output_control_point_count", "dcl_tess_domain",
              "dcl_tess_partitioning", "dcl_tess_output_primitive", "dcl_hs_max_tessfactor",
              "dcl_hs_fork_phase_instance_count", "dcl_hs_join_phase_instance_count", "dcl_thread_group",
              "dcl_gs_instance_count", "dcl_function_body", "dcl_function_table", "dcl_interface"}
ONE_OPERAND = {"dcl_resource", "dcl_constantbuffer", "dcl_sampler", "dcl_index_range", "dcl_uav_typed", "dcl_uav_raw",
               "dcl_uav_structured", "dcl_tgsm_raw", "dcl_tgsm_structured", "dcl_resource_raw", "dcl_resource_structured",
               "dcl_input", "dcl_input_sgv", "dcl_input_siv", "dcl_input_ps", "dcl_input_ps_sgv", "dcl_input_ps_siv",
               "dcl_output", "dcl_output_sgv", "dcl_output_siv", "dcl_stream"}


def instructions(words):
    i = 0
    while i < len(words):
        token, start = words[i], i
        op = token & 0x7FF
        if op == CUSTOMDATA:
            length = words[i + 1]
            yield Instruction(op, "customdata", token, [], words[i + 2:i + length], start)
            i += length
            continue
        name, end = OPS[op], i + (token >> 24 & 0x7F)
        i += 1
        extended, extra = token >> 31, []
        while extended:
            extra.append(words[i])
            extended = words[i] >> 31
            i += 1
        operands, tail = [], ()
        if name in WORDS_ONLY:
            tail = words[i:end]
        elif name in ONE_OPERAND:
            o, i = operand(words, i)
            operands, tail = [o], words[i:end]
        else:
            while i < end:
                o, i = operand(words, i)
                operands.append(o)
            tail = tuple(extra)
        if i > end:
            raise ValueError(f"{name} at {start} runs past its end")
        yield Instruction(op, name, token, operands, tail, start)
        i = end
