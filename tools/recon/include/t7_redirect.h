// Redirecting the game to a src/ reconstruction. Build environment, not game source.
//
// In the game, an exe function runs from the enhanced DLL only when enhanced/ defines a replacement for it
// (tools/runtime_link.py); every other function src/ reconstructs runs the exe's own copy. When enhanced/ replaces
// only a part the reconstruction split off (a helper the exe doesn't have as a function of its own), the function
// around it must run from the DLL too, as reconstructed. An enhanced/ file says so for it:
//
//     #include <t7_redirect.h>
//     T7_REDIRECT("?Com_Frame@@YAXXZ");   // the reconstruction's decorated name
//
// tools/build_recon.py then redirects the exe's function to src/'s definition, with the same checks as any other.
#pragma once

#define T7_REDIRECT_STR(x) #x
#define T7_REDIRECT(decorated)                                                                                      \
	__asm__(".section .rdata,\"dr\"\n.globl \"t7r@" decorated "\"\n\"t7r@" decorated "\":\n.byte 0\n.text")
