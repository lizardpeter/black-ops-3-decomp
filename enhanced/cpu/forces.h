#pragma once

// Only the accessed ranges of the Store objects are described.
struct ForceBody {
    unsigned char pre[0x60];
    float position[3];
    unsigned char gap[0xd0 - 0x6c];
    float linear[3];
    unsigned char pad[4];
    float angular[3];
};
struct ForceHandle {
    void *unused;
    ForceBody *body;
};
struct ForceEntry {
    ForceHandle *handle;
    float point[3];
    float force[3];
};
static_assert(__builtin_offsetof(ForceBody, linear) == 0xd0);
static_assert(__builtin_offsetof(ForceBody, angular) == 0xe0);
static_assert(__builtin_offsetof(ForceHandle, body) == 8);
static_assert(sizeof(ForceEntry) == 32);

extern "C" {
extern int data_149380304;
extern ForceEntry data_1493C0630[];
void sub_1424AC650();
}
