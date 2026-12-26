// Store script string table. The record stride differs from the PS4 beta.
#pragma once

struct scrMemTreePub_t
{
    char *mt_buffer;
};

extern scrMemTreePub_t gScrMemTreePub;

inline const char *ScrStringValue(unsigned int name)
{
    return name ? gScrMemTreePub.mt_buffer + name * 0x1Cu + 4 : nullptr;
}
