#pragma once
typedef struct { _Alignas(16) unsigned long long part[2]; } _JBTYPE;
typedef _JBTYPE jmp_buf[16];
/* Without a frame to unwind to, longjmp only restores the registers: nothing in these libraries needs unwinding, and
   the exe's unwinder doesn't know the DLL's functions. */
int __intrinsic_setjmp(jmp_buf buffer, void *frame) __attribute__((returns_twice));
__declspec(noreturn) void longjmp(jmp_buf buffer, int value);
#define setjmp(buffer) __intrinsic_setjmp(buffer, (void *)0)
