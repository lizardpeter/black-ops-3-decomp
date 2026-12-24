"""What each library's test needs besides tools/external/libraries.py (tests/external/run.py)."""

LIBTOM_ALLOCATOR = {"142975C30": "malloc", "142975C20": "free", "142975BA0": "calloc", "142975C70": "realloc"}  # DemonWare's

CASES = {
    # flags, includes, skip: instead of, or besides, the library's own
    # functions: {address: (name, unit)} of functions records/names.tsv has under another source
    # fast: units compiled optimised: the workload needs them and none of their functions is compared
    # at: {name: address} of other functions of the exe the workload calls
    # replace: {address: function of runner.c} for the game's own functions, such as its allocator
    # args: {function: {argument: value}} that the exe's compiler fixed, so that callers don't pass it
    # edits: {unit: [(text, its replacement)]}: what the game changed, or an inline function that is one of its own in the exe
    # big_numbers: digits after a number's last aren't compared: they keep what was on the stack
    # shared: {global: (address in the exe, size)}, copied from the exe's before the compiled function runs
    "zlib": {"flags": ["-DASMV", "-DASMINF", "-D__int64=long long"]},
    "lz4": {"edits": {"lib/lz4.c": [("FORCE_INLINE int LZ4_compress_generic", "static int LZ4_compress_generic")]},
            "args": {"LZ4_compress_generic": {7: 0, 8: 0, 9: 1}, "LZ4_compress_fast_extState": {5: 1}}},
    "lzma": {},
    "flac": {"edits": {"include/FLAC/format.h": [("unsigned frame_samples;", "FLAC__uint16 frame_samples;"), ("unsigned num_points;", "FLAC__uint16 num_points;")],
                       "src/libFLAC/stream_decoder.c": [("} FLAC__StreamDecoderPrivate;", "} FLAC__StreamDecoderPrivate;\n"
                 "void RespondToAll(FLAC__StreamDecoder *d) { int i; for (i = 0; i < 127; i++) d->private_->metadata_filter[i] = true; }")]},
             "fast": [f"src/libFLAC/{n}.c" for n in ("stream_encoder", "stream_encoder_framing", "bitwriter", "window", "metadata_object", "float")]},
    "jansson": {"at": {n: v for n, v in (("JSON_Parse", "141EA5150"), ("JSON_Print", "141EA4FE0"), ("JSON_Unpack", "141EA4EA0"), ("JSON_SetString", "141EA4B70"))},
                "args": {"utf8_check_string": {1: -1}, "json_vunpack_ex": {2: 0}, "json_array_grow": {1: 1, 2: 1},
                         "dump_string": {1: 0x140096EF0}, "do_dump": {3: 0x140096EF0}},
                "replace": {"14220EF80": "free_second"}},
    "libtommath": {"replace": LIBTOM_ALLOCATOR, "big_numbers": True,
                   "functions": {"142D18E60": ("mp_montgomery_reduce", "bn_mp_montgomery_reduce.c"), "142D1DB90": ("mp_dr_reduce", "bn_mp_dr_reduce.c"),
                                 "142D1E060": ("mp_reduce_2k_l", "bn_mp_reduce_2k_l.c"), "142D1DCA0": ("mp_reduce_2k_setup", "bn_mp_reduce_2k_setup.c"),
                                 "142D1CA30": ("mp_dr_is_modulus", "bn_mp_dr_is_modulus.c"), "142D1E1C0": ("s_mp_mul_high_digs", "bn_s_mp_mul_high_digs.c"),
                                 "142D1E340": ("fast_s_mp_mul_high_digs", "bn_fast_s_mp_mul_high_digs.c"), "142D19A80": ("fast_s_mp_mul_digs", "bn_fast_s_mp_mul_digs.c"),
                                 "142D1A8F0": ("fast_s_mp_sqr", "bn_fast_s_mp_sqr.c"), "142D1C600": ("fast_mp_montgomery_reduce", "bn_fast_mp_montgomery_reduce.c")}},
    "xxhash": {"functions": {"1400BE9A0": ("XXH32", "xxhash.c"), "1400BEAF0": ("XXH64", "xxhash.c")}},
}
