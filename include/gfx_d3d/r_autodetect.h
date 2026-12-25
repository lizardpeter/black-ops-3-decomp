// gfx_d3d/r_autodetect.h (reconstructed: only what reconstructed code uses so far)
#pragma once

#include "universal/dvar.h"

void sub_141DA93E0(int width, int height, int source);  // sets r_mode to "%ix%i"
void sub_141DAC2B0(int quality, int source);             // the volumetric lighting's five settings, 0 the lowest to 2
// The classes are 141DA9940's: from the card's name, 0 the slowest. halfScale is an Intel chip it knows to be slow.
void sub_141DA9620(int megabytes, int processorClass, int cardClass, bool halfScale, int source);
