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
- **Tested against the exe** (`tests/external/run.py`, docs/verification.md): the exe's functions and the ones compiled from
  this source do the same in every call of a workload. In `records/functions.tsv` these are `matches`, with `external/` as
  their source, or `compiles` where the workload reaches less than 75% of the exe's code. Not reached: FreeType's PFR driver,
  resource forks in separate files, and system randomness (sprng).

  | Library | Functions tested | matches | agree, with less of the code reached |
  |---|---|---|---|
  | freetype-2.5.0 | 1,104 | 911 | 193 |
  | libjpeg-6b | 201 | 181 | 20 |
  | libtomcrypt-1.10 | 168 | 164 | 4 |
  | libtommath-0.39 | 88 | 86 | 2 |
  | flac-1.2.1 | 56 | 43 | 13 |
  | zlib-1.2.8 | 38 | 38 | 0 |
  | jansson-2.4 | 34 | 34 | 0 |
  | lzma-15.06 | 6 | 6 | 0 |
  | lz4-r131 | 4 | 4 | 0 |
  | xxhash-r40 | 2 | 2 | 0 |
  | **All** | 1,701 | 1,469 | 232 |
- **libHttpClient and xbox-live-api are source only.** They need the GDK's headers, and xbox-live-api also needs XAL.
  The enhanced build blocks these services.

### What the game changed

The tests need these changes to upstream's source (`tests/external/cases.py`); with them everything agrees:

- **FreeType:** built without a 64-bit integer (`FT_LONG64`) and without CFF's old engine (`CFF_CONFIG_OPTION_OLD_ENGINE`).
- **libjpeg:** two more pointers in the fields that compressor and decompressor share; allocation through two pointers of the
  game's (148CE40E0, 148CE40E8), copied into each memory manager; two pointers at the error handler's end, which end the program
  and print; pictures are BGR (`RGB_RED` 2, `RGB_BLUE` 0); no `JPEGMEM` variable.
- **FLAC:** a seek table's number of points and a point's number of samples are 16 bits.
- **LibTomCrypt:** its own tests, `CHC_HASH` and `/dev/random` are left out, and Yarrow uses `rijndael_desc` (`YARROW_AES` 2). Both
  libraries allocate through DemonWare.
- **jansson:** JSON_Parse, JSON_Print, JSON_Unpack and JSON_SetString are the game's own, on upstream's unchanged functions.
- **zlib, LZ4, LZMA, LibTomMath, xxHash:** none.

## Current releases in the enhanced build

The faithful build keeps the versions above. The enhanced build replaces them, one library at a time, with the current
release (`ENHANCED` in `tools/external/libraries.py`), compiled into the enhanced DLL by `tools/build_recon.py`:

| Library | Original | Enhanced | Patch |
|---|---|---|---|
| [zlib](../external/zlib-1.4) | 1.2.8 | 1.4 | P0093 |
| [LZ4](../external/lz4-1.11.1) | r131 | 1.11.1 | P0094 |
| [FLAC](../external/flac-1.5.0) | 1.2.1 | 1.5.0 | P0095 |
| [LZMA](../external/lzma-26.06) | 15.06 | 26.06 | P0096 |
| [xxHash](../external/xxhash-0.8.4) | r40 | 0.8.4 | P0097 |
| [libjpeg-turbo](../external/libjpeg-turbo-3.2.2) | libjpeg 6b | 3.2.2 | P0098 |
| [LibTomCrypt](../external/libtomcrypt-1.18.2) | 1.10 | 1.18.2 | P0099 |
| [LibTomMath](../external/libtommath-1.3.0) | 0.39 | 1.3.0 | P0099 |
| [jansson](../external/jansson-2.15.1) | 2.4 | 2.15.1 | P0100 |

Upstream's files are unmodified. Options, this repo's own C and the C library's headers they compile against are in
`external/config/`. Each has a test (`tests/enhanced/`) with the exe's own callers around both versions.

**zlib (P0093).** The game calls six functions and never looks into a stream's state, so all six are replaced and the state
is entirely zlib 1.4's (`enhanced/zlib/zlib.cpp`).

**LZ4 (P0094).** The game calls two functions (`enhanced/lz4/lz4.cpp`); `external/config/lz4-1.11.1/options.h` has the options.

**FLAC (P0095).** Four functions of five; the fifth reads the decoder's state, which is still its first field
(`enhanced/sound/flac_decoder.cpp`). After a lost frame 1.5.0 writes silence in its place, up to 50 frames in one call; the stream
buffers have room for one, so the decoder is made to forget the last frame, and a lost one is left out as in 1.2.1.

**LZMA (P0096).** The fastfile reader has LzmaDec_Init and the freeing inlined, and reads and sets the dictionary's position.
15.06's structure stays for it, and the current one lives in front of the probabilities (`external/config/lzma-26.06/lzma_t7.c`).

**libjpeg-turbo (P0098).** Four functions of the game with the library inlined are replaced whole
(`enhanced/gfx_d3d/jpeg.cpp`). Written pictures are the same byte for byte.

**LibTomCrypt and LibTomMath (P0099).** 25 functions replaced together, because they share keys and states
(`enhanced/crypto/libtom.cpp`). The exe keeps the tables of ciphers and hashes; an index is translated by the name in
them. The exe's own LibTomMath still counts the bits of an RSA key made by the new one (142D0C800), so both must have
28-bit digits. **1.18.2 has an error of its own on Windows:** der_decode_integer and der_decode_sequence_ex add a length
of up to 4 bytes to a position in 32 bits, so a key with a length near 4 GB passes the check and is read to the end of
memory. 1.10 refuses such keys. `external/config/libtomcrypt-1.18.2/der_lengths.c` checks the length first.

**jansson (P0100).** The game makes numbers, walks arrays and objects and changes values itself, so the layouts matter: the
members of two of the hash table's structures are put in another order (`external/config/jansson-2.15.1/game_hashtable.h`),
where 2.4's inlined iteration finds them. The exe keeps json_array_size and json_array_grow.

### Possible later: FreeType

FreeType stays at 2.5.0. Going to 2.15.0 is possible and left for the future: the game calls about 12 functions, whose
public structures have not changed. Hinting has, so the game's text would look a little different; whether that is wanted
should be decided with both on screen.

libHttpClient, xbox-live-api and rapidjson only serve Xbox Live, which the enhanced build blocks.

## How much of the exe is theirs

`tools/external/extent.py` finds the functions that belong to these libraries and lists them in `records/library.tsv`, each
with the reason (`how`): `item`, it uses a string or table only that library has, or is named as one of its functions;
`between`, it lies between two of those, close together; `callee`, only that library's functions refer to it.

`tools/external/identify.py` names them one by one, in `records/names.tsv`:

| Library | Functions | Named |
|---|---:|---:|
| FreeType | 1,242 | 1,208 |
| xbox-live-api | 682 | 44 |
| libHttpClient | 575 | 58 |
| libjpeg | 203 | 201 |
| LibTomCrypt | 172 | 172 |
| LibTomMath | 88 | 88 |
| FLAC | 56 | 56 |
| zlib | 50 | 38 |
| jansson | 36 | 34 |
| LZMA | 6 | 6 |
| LZ4 | 4 | 4 |
| **All** | **3,114** | **1,909** |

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
