/* For the check build: the exe's compiler doesn't define __x86_64__, by which libtommath takes 60-bit digits and
 * libtomcrypt its LTC_FAST and rotate code for gcc. Without it they are what the exe has: 28-bit digits. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <limits.h>
#include <time.h>
#include <assert.h>
#include <windows.h>
#undef __x86_64__
