// gfx_d3d/rb_postfx_filters.h: callbacks in the post-effect table.
#pragma once

bool RB_UsingElectrifiedFX(const char *viewInfo);
bool RB_UsingTransportedFX(const char *viewInfo);
unsigned char RB_UsingCatsEyeFX(const char *viewInfo);
bool RB_UsingEVScanlinesFX(const char *viewInfo);
unsigned char RB_UsingRadialPulseFX(const char *viewInfo);
bool sub_141D669C0(const char *viewInfo);
unsigned char sub_141D66A00(const char *viewInfo);
unsigned char sub_141D66A80(const char *viewInfo);
unsigned char sub_141D66A90(const char *viewInfo);
unsigned char RB_UsingSpeedBlurFX(const char *viewInfo);
unsigned char RB_UsingCleanseFX(const char *viewInfo);
unsigned char RB_UsingCleansePulseFX(const char *viewInfo);
bool RB_UsingEACPathFX(const char *viewInfo);
unsigned char RB_UsingRandomFadeFX(const char *viewInfo);
