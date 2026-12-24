# External libraries

The Store exe statically links a set of open-source libraries. Their published source is in `external/`, at the versions
the exe contains, so nobody has to decompile them. The method and tools come from black-ops-2-decomp.

| Library | Version | Used for | Licence | How the version is known |
|---|---|---|---|---|
| [FreeType](../external/freetype-2.5.0) | 2.5.0 | the UI's fonts | FTL | FT_New_Library (142924D60) stores 2, 5, 0; 321 of 342 tables and strings found |
| [zlib](../external/zlib-1.2.8) | 1.2.8 | messages, stats, fastfiles | Zlib | `inflate 1.2.8 Copyright`, and its x64 assembly (`contrib/masmx64`) |
| [libjpeg](../external/libjpeg-6b) | 6b | screenshots, pictures | IJG | `6b  27-Mar-1998`; all 123 messages |
| [FLAC](../external/flac-1.2.1) | 1.2.1 | streamed sounds | BSD-3-Clause; `share/alloc.h` LGPL-2.1+ | `reference libFLAC 1.2.1 20070917` |
| [LibTomCrypt](../external/libtomcrypt-1.10) | 1.10 | DemonWare, fastfile signatures | public domain | `ltm_desc` (142DE8150) has 1.10's 43 functions: 1.11 added one. 171 of 188 PS4 line numbers fit 1.10 and 1.11 only |
| [LibTomMath](../external/libtommath-0.39) | 0.39 | under it | public domain | the PS4 line numbers fit 0.35 to 0.40, which differ in a few lines; 0.39 is the choice among them |
| [jansson](../external/jansson-2.4) | 2.4 | JSON | MIT | strings of 2.3 to 2.6; the PS4 line numbers fit 2.4. Lightly edited by the game |
| [LZ4](../external/lz4-r131) | r131 | fastfile blocks, in-memory files | BSD-2-Clause | the PS4 line numbers fit r129 to r131, which have the same code |
| [LZMA SDK](../external/lzma-15.06) | 15.06 | fastfiles | public domain | LzmaDec_Allocate rounds the dictionary as 15.05 to 17.01 do; their decoders are the same. 15.06 is the last before the game |
| [xxHash](../external/xxhash-r40) | r40 | hashes | BSD-2-Clause | the PS4 line numbers fit only this revision of the file |
| [libHttpClient](../external/libHttpClient) | e169f59 (2024-03-05) | Xbox Live | MIT | the revision found for BO2's Store exe, from the same kit; 171 of its strings are here. Not compared with its neighbours |
| [xbox-live-api](../external/xbox-live-api) | 8744d20 (GDK 2406) | Xbox Live | MIT | **Nearest public revision, not exact.** The exe has build `2024.03.20240404.1`, never published |
| [rapidjson](../external/rapidjson) | bc90fbc (2023-08-02) | xbox-live-api | MIT | xbox-live-api's submodule at that revision; not checked against the exe |

FreeType has a second, older zlib (1.1.4) of its own in `src/gzip`, for compressed fonts: the exe has two functions named
`inflate`.

The PS4 beta also links libpng and the Store exe does not. Not here because they have no public source: Havok and Havok
Script, Umbra, DemonWare, NVAPI, XAL, GameChat2.

## Status

- **Not linked into the reconstruction.** The faithful build's library functions still resolve to the exe.
- **Not behaviour-tested against the exe.** What is below says whose function each one is. It doesn't show that the
  exe's copy is upstream's unchanged: that takes a differential test. jansson is known to be edited.
- **libHttpClient and xbox-live-api are source only.** They need the GDK's headers, and xbox-live-api also needs XAL.
  The enhanced build blocks these services.

## Current releases in the enhanced build

The faithful build keeps the versions above. The enhanced build replaces them, one library at a time, with the current
release (`ENHANCED` in `tools/external/libraries.py`), compiled into the enhanced DLL by `tools/build_recon.py`:

| Library | Original | Enhanced | Patch |
|---|---|---|---|
| [zlib](../external/zlib-1.4) | 1.2.8 | 1.4 | P0092 |
| [LZ4](../external/lz4-1.11.1) | r131 | 1.11.1 | P0093 |

**zlib (P0092).** The game calls six functions and never looks into a stream's state, so all six are replaced and the state
is entirely zlib 1.4's (`enhanced/zlib/zlib.cpp`).

**LZ4 (P0093).** The game calls two functions (`enhanced/lz4/lz4.cpp`); `external/config/lz4-1.11.1/options.h` has the options.

### Not replaced yet

| Library | What it takes |
|---|---|
| FLAC 1.2.1 → 1.5.0 | the game's stream code (14233A3C0, 14233A730) calls five functions, as in BO2, whose P0104 is the model |
| LZMA 15.06 → 26.x | two functions, but the fastfile reader reads and sets the decoder's fields itself, and their layout changed in 18.x |
| libjpeg 6b → libjpeg-turbo | 141DADCB0, 141DAE450 and 141DAE720 have parts of the library inlined, so those three are replaced, not the library's functions |
| FreeType 2.5.0 → 2.15.0 | about 12 functions, whose public structures have not changed; hinting has, so text will look a little different |
| jansson 2.4 → 2.15 | some 20 functions; json_decref and others are inlined in the game and use the objects' layout |
| LibTomCrypt 1.10, LibTomMath 0.39 → 1.18.2, 1.3.0 | the uses differ (AES of fastfiles, RSA signatures, DemonWare's key exchange) and need a test each |

libHttpClient, xbox-live-api and rapidjson only serve Xbox Live, which the enhanced build blocks.

## How much of the exe is theirs

`tools/external/extent.py` finds the functions that belong to these libraries and lists them in `records/library.tsv`, each
with the reason (`how`): `item`, it uses a string or table only that library has, or is named as one of its functions;
`between`, it lies between two of those, close together; `callee`, only that library's functions refer to it.

`tools/external/identify.py` names them one by one, in `records/names.tsv`:

| Library | Functions | Named |
|---|---:|---:|
| FreeType | 1,241 | 1,046 |
| xbox-live-api | 682 | 38 |
| libHttpClient | 575 | 53 |
| libjpeg | 203 | 193 |
| LibTomCrypt | 178 | 136 |
| LibTomMath | 90 | 64 |
| FLAC | 58 | 36 |
| zlib | 50 | 38 |
| jansson | 36 | 30 |
| LZMA | 6 | 6 |
| LZ4 | 4 | 4 |
| **All** | **3,123** | **1,644** |

`STATUS.md` gives the total beside the reconstructed functions, never as part of them.

### How functions are named

Every library is compiled five ways (gcc and clang, with and without inlining), since none inlines what the exe's compiler
did. Then:

| method | how |
|---|---|
| `library table` | a structure of function pointers of the library (a FreeType module class, a LibTomCrypt descriptor) is found in the exe by all of it that isn't a pointer, and by its strings. Its pointers name the functions. |
| `library code` | what a compiler can't change much is compared: structure offsets, constants, strings and tables (by their address in the exe), system functions called, and calls from and to functions already named. Each counts by how rare it is in the whole exe. A pair is kept when each is clearly the other's best. |
| `library order` | libjpeg and jansson are in the exe file by file and in the order of the source. What is left between two named functions is lined up with the source between them. |
| `library file` | for the others: once a file's place in the exe is known, what is left there is compared with that file's functions only, with a lower bar. |
| `library string` | libHttpClient and xbox-live-api can't be compiled here: a function that is the only one to use a string, in the source and in the exe. |

Checked with `--validate`:

- With the tables hidden, `code` gives the name the tables give in 101 of 101 cases for FreeType and 28 of 28 for LibTomCrypt.
  It decides about half of them without the tables' help.
- With every second name of libjpeg hidden, `order` gives the name `code` gives in 47 of 48 cases.
- Calls between named functions that the source has too: FreeType 1,847 of 1,849, LibTomCrypt and LibTomMath 388 of 388,
  libjpeg 236 of 239, zlib 48 of 48, FLAC 42 of 42, jansson 49 of 53. (Calls also help to choose names, so this shows consistency
  more than correctness.)
- The game calls the functions one would expect: FontCache_Init calls FT_New_Library, DB_DecompressIOStream inflate and
  LZ4_decompress_safe, DB_LoadXFile LzmaDec_Allocate.

`library order` and `library file` are the weakest and have no check against hidden tables; `library string` has none at all.
The confidence column says so.

Eight names the matcher had carried from the PS4 build were wrong and are replaced: a string leads to the function a helper is
inlined into on one build and to the helper on the other (142938C60 is `tt_check_trickyness_family`; `tt_face_init` is
14292FE80, as TrueType's module class says).

**These names are never link targets.** The libraries have names like `Free` and `inflate` (FreeType's own zlib) that the
engine and each other have too. `tools/symbols.py` leaves the `library ...` rows out, so what the reconstruction calls or
replaces in a library needs a row of its own with another method. The build refuses two replacements of the same bytes.

## Tools

- `tools/external/libraries.py`: each library's upstream commit, the files copied and the compile flags; the original
  versions (`LIBRARIES`) and the enhanced build's (`ENHANCED`).
- `tools/external/vendor.py`: copies them. `--check` compares every file with upstream's git blob id
  (`external/manifest.tsv`). Never edit these files; build configuration goes in `external/config/`.
- `tools/external/check.py`: builds the libraries with mingw-w64 and looks for their constant tables and strings in the exe.
  The result is `records/external.tsv`, and CI fails if it changes.
- `tools/external/extent.py`, `tools/external/identify.py`: above. After a change to either, run extent, identify, extent.
