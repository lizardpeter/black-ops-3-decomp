The C library's headers for the libraries built into the enhanced DLL (tools/build_recon.py, `external_objects`): only what
they use. The functions are the exe's own imports, through the hybrid link; one the exe doesn't import becomes a trap, and
the build stops if a trap can be reached.
