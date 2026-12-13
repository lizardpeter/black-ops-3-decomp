// universal/dvar.h (reconstructed: only what reconstructed code uses so far)
#pragma once

struct dvar_t;

// Dvar flags seen so far (meanings from use, not from symbols).
enum
{
	DVAR_LATCH = 0x10,  // a change waits for a restart (Dvar_SetVariant: "will be changed upon restarting")
};

// Registration. Names are hashed (Dvar_GenerateHash, 1413DF170): the Store build passes the hash and an empty
// name and description. The last parameter is 0 at every call reconstructed so far; when set,
// Dvar_RegisterVariant (1423A6AE0) takes its session-mode path (type-15 base dvars), hence the name.
const dvar_t *Dvar_RegisterBool(unsigned int hash, const char *dvarName, bool value, unsigned int flags,
                                const char *description, bool sessionModeBased);
const dvar_t *Dvar_RegisterFloat(unsigned int hash, const char *dvarName, float value, float min, float max,
                                 unsigned int flags, const char *description, bool sessionModeBased);
const dvar_t *Dvar_RegisterInt(unsigned int hash, const char *dvarName, int value, int min, int max,
                               unsigned int flags, const char *description, bool sessionModeBased);
const dvar_t *Dvar_RegisterString(unsigned int hash, const char *dvarName, const char *value, unsigned int flags,
                                  const char *description, bool sessionModeBased);
const dvar_t *Dvar_RegisterVec3(unsigned int hash, const char *dvarName, float x, float y, float z, float min,
                                float max, unsigned int flags, const char *description, bool sessionModeBased);
const dvar_t *Dvar_RegisterColor(unsigned int hash, const char *dvarName, float r, float g, float b, float a,
                                 unsigned int flags, const char *description, bool sessionModeBased);
const dvar_t *Dvar_RegisterLinearColorRGB(unsigned int hash, const char *dvarName, float r, float g, float b, float min,
                                          float max, unsigned int flags, const char *description,
                                          bool sessionModeBased);
const dvar_t *Dvar_RegisterColorXYZ(unsigned int hash, const char *dvarName, float x, float y, float z, float min,
                                    float max, unsigned int flags, const char *description, bool sessionModeBased);
const dvar_t *Dvar_RegisterColorLAB(unsigned int hash, const char *dvarName, float l, float a, float b, float min,
                                    float max, unsigned int flags, const char *description, bool sessionModeBased);
const dvar_t *Dvar_RegisterEnum(unsigned int hash, const char *dvarName, const char **valueList, int defaultIndex,
                                unsigned int flags, const char *description, bool sessionModeBased);

unsigned int Dvar_GenerateHash(const char *name);

void Dvar_Init();
void Dvar_AddCommands();
extern unsigned char byte_158835226;  // set to 1 first thing in Dvar_Init
extern int dword_1599E7624;           // set to 0 first thing in Dvar_Init

extern const dvar_t *r_cmdbuf_worker;
extern const dvar_t *snd_losOcclusion;
extern const dvar_t *cg_fov_default;             // the player's FOV: horizontal at 16:9, degrees (docs/fov.md)
extern const dvar_t *cg_fov_default_thirdperson;
// Enhanced build only (P0051): the FOV user scale, BO2's cg_fovScale (the game's own cg_fovScale is a mode preset
// nothing reads, so this is a separate dvar)
extern const dvar_t *cg_fovUserScale;
float CG_GetFovUserScale();
// Enhanced build only (P0052): draw the menus' version number (the game's ui_drawBuildNumber is read by nothing and
// reset to true by the error cleanup, so this is a separate dvar)
extern const dvar_t *ui_showBuildNumber;
extern const dvar_t *cg_chatHeight;
extern const dvar_t *sv_cheats;

// Who set a value (Dvar_SetVariant's last argument)
enum DvarSetSource
{
	DVAR_SOURCE_INTERNAL = 0,
	DVAR_SOURCE_EXTERNAL = 1,
};

void Dvar_SetInt(const dvar_t *dvar, int value, DvarSetSource source);

bool Dvar_GetBool(const dvar_t *dvar);
int Dvar_GetInt(const dvar_t *dvar);
float Dvar_GetFloat(const dvar_t *dvar);

// 1423AAC80: set a string dvar; the last argument is the source (0 from the Lua mod calls)
void Dvar_SetStringFromSource(const dvar_t *dvar, const char *value, int source);
