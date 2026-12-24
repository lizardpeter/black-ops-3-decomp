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
    # also: other libraries this one calls, compiled with it
    # huffman_tables: where a decompressor has its tables, whose unused values are not compared (runner.c)
    # seconds: at most this long in one function's comparisons (8)
    # inputs: a module here that makes the workload's files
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
    "libtomcrypt": {"replace": LIBTOM_ALLOCATOR, "big_numbers": True, "also": ["libtommath"],
                    "edits": {"src/headers/tomcrypt_custom.h": [("#define LTC_TEST", ""), ("#define CHC_HASH", ""), ("#define YARROW_AES 0", "#define YARROW_AES 2")]},
                    "shared": {"ltc_mp": ("15A407840", 0x168), "hash_descriptor": ("1435A8820", 0x1000), "cipher_descriptor": ("1435A7520", 0x1300), "prng_descriptor": ("1435A9820", 0xA00),
                               "sha256_desc": ("142DE82E0", 0x80), "rijndael_desc": ("142DE8490", 0x98)}},
    "libtommath": {"replace": LIBTOM_ALLOCATOR, "big_numbers": True},
    "libjpeg": {"flags": ["-DNO_GETENV"], "huffman_tables": 0xE8,
                "args": {"jpeg_add_quant_table": {4: 1}, "jpeg_suppress_tables": {1: 0}, "jpeg_read_header": {1: 1}, "jpeg_CreateDecompress": {1: 62, 2: 0x268}, "jpeg_read_scanlines": {2: 1}, "median_cut": {2: 1}, "jinit_c_prep_controller": {1: 0}, "jinit_d_main_controller": {1: 0}},
                "edits": {"jpeglib.h": [("  int global_state\t\t", "  int global_state; void *own[2]\t\t"),
                                        ("  int last_addon_message;	/* code for last string in addon table */\n", "  int last_addon_message;\n  void (*exit_program)(void);\n  void (*print)(const char *);\n"),
                                        ("  long max_alloc_chunk;\n", "  long max_alloc_chunk;\n  void *(*get)(size_t);\n  void (*release)(void *);\n")],
                          "jmorecfg.h": [("#define RGB_RED\t\t0", "#define RGB_RED\t\t2"), ("#define RGB_BLUE\t2", "#define RGB_BLUE\t0")],
                          "jerror.c": [("  exit(EXIT_FAILURE);", "  (*cinfo->err->exit_program)();"), ('  fprintf(stderr, "%s\\n", buffer);', "  (*cinfo->err->print)(buffer);")],
                          "jmemnobs.c": [("return (void *) malloc(", "return JPEG_GET("), ("return (void FAR *) malloc(", "return JPEG_GET("), ("free(object);", "JPEG_RELEASE(object);"),
                                         ("GLOBAL(void *)\njpeg_get_small", "void *(*jpeg_get)(size_t);\nvoid (*jpeg_release)(void *);\n"
                                          "#define JPEG_GET(n) (cinfo->mem && cinfo->mem->get ? (*cinfo->mem->get)(n) : jpeg_get ? (*jpeg_get)(n) : 0)\n"
                                          "#define JPEG_RELEASE(o) (cinfo->mem && cinfo->mem->release ? (*cinfo->mem->release)(o) : jpeg_release ? (*jpeg_release)(o) : (void)0)\nGLOBAL(void *)\njpeg_get_small")],
                          "jdapimin.c": [("  jinit_memory_mgr((j_common_ptr) cinfo);", "  { extern void *(*jpeg_get)(size_t); extern void (*jpeg_release)(void *);\n  jinit_memory_mgr((j_common_ptr) cinfo);\n  cinfo->mem->get = jpeg_get, cinfo->mem->release = jpeg_release; }")]},
                "shared": {"jpeg_get": ("148CE40E0", 8), "jpeg_release": ("148CE40E8", 8)}},
    "freetype": {"inputs": "fonts", "seconds": 1,
                 "edits": {"include/freetype/config/ftconfig.h": [("#ifdef FT_LONG64\n  typedef FT_INT64", "#undef FT_LONG64\n#ifdef FT_LONG64\n  typedef FT_INT64")],
                           # compared with the class an object has, which is the exe's
                           "src/cff/cffdrivr.c": [("&CFF_CMAP_ENCODING_CLASS_REC_GET", "(FT_CMap_Class)0x142DBB230"), ("&CFF_CMAP_UNICODE_CLASS_REC_GET", "(FT_CMap_Class)0x142DBB280")],
                           "src/raster/ftrend1.c": [("clazz == &ft_raster1_renderer_class", "clazz == (void *)0x142DCD960"), ("clazz == &ft_raster5_renderer_class", "clazz == (void *)0x142DCD9D0")],
                           "include/freetype/config/ftoption.h": [("#define CFF_CONFIG_OPTION_OLD_ENGINE", "")]}},
    "xxhash": {"functions": {"1400BE9A0": ("XXH32", "xxhash.c"), "1400BEAF0": ("XXH64", "xxhash.c")}},
}
