# Enhanced Store CPU math

P0061 and P0062 replace three Store PC math routines through the existing enhanced symbol table. No graphics API code is required. The names are address placeholders. The layouts are inferred from the PC instructions, not PS4 symbols. No faithful reconstruction status is claimed.

## Animation

The recursive caller at 142405350 selects 142406ED0 or 142407170 at 142405A92 and 142405AA6. Both consume 32-byte records, a signed count and a weight in XMM2. Only the first reads the MSB-first ignore mask at context + 0x18030. An ignored record is never written.

The dispatch checks CPUID and OS YMM state once per process, allowing concurrent first probes. Only pose_avx2.cpp gets AVX2 flags. Dense groups transpose eight records for packed quaternion normalization, hemisphere correction and weighted translation accumulation. The original 0x5f3759df seed, single refinement and arithmetic order are retained. Groups with five to seven active records use zero-filled inactive lanes and store only the active results. Sparser groups use a scalar loop over the active records. Scalar code handles short inputs, tails, partial overlap and CPUs without AVX2. The baseline and AVX2 code both disable FP contraction.

## Visibility

141D81490 tests a single box against 20-byte plane records. For counts with a remainder, scalar tests handle the remainder first for fast rejection. SSE2 then tests four planes at a time. Distance zero rejects. A batch of eight boxes would need a different caller contract. No such caller is assumed.

## Verification

Run from the repository root on x86-64 Linux.

- `python3 tests/cpu/run.py --bench` compiles the actual enhanced units with GCC, checks 6,000 pose cases and 16,000 plane sets with dispatch and again with scalar animation forced, and times the dispatched build. Set CXX=clang++ to use Clang.
- `python3 tests/cpu/run.py --sanitize` runs both builds under ASan and UBSan.
- With the pinned Store executable, the faithful DLL and the enhanced DLL built, `T7_ORIGINALS=.work/originals python3 tests/enhanced/run.py -k cpu_` compares the original and replacement at the Win64 ABI. The short pose cases avoid emulator AVX support. On Linux x86-64 the wide-pose test also builds a temporary native library and compares complete batches directly against the emulated original.

The benchmark uses finite synthetic inputs, hot data, a repeated skip mask per setting and median time across 11 samples. Timings include dispatch and packing. Skip probabilities are not exact population counts. They are CPU kernel comparisons, not game frame measurements. Signaling NaNs, FP exception flags, live caller frequencies and gameplay frame times remain unverified.

For an in-game comparison, sample the three entry points and worker threads during the same camera route and enemy count. Record the pose counts, active mask density and plane counts. Compare CPU critical-path time and p50/p99 frame time against the parent build on the same machine.
