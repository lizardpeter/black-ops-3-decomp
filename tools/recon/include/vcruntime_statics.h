// The MSVC runtime's thread-safe local statics ("magic statics"), as the original binary links them.
//
// Build environment, not game source. A function-local static with a constructor or destructor compiles, in the
// original, to a check of its guard against the thread's _Init_thread_epoch, then _Init_thread_header /
// _Init_thread_footer around its construction and an atexit registration of its destructor. The reconstruction is
// built without thread-safe statics (tools/build_recon.py), so code that has one writes that sequence out with these
// declarations; in the hybrid build each resolves to the original's copy (records/names.tsv).
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

extern __declspec(thread) int _Init_thread_epoch;
void _Init_thread_header(int *guard);
void _Init_thread_footer(int *guard);
int atexit(void (*function)(void));

#ifdef __cplusplus
}
#endif
