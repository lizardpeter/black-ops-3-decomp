// universal/dvar.h (reconstructed: only what reconstructed code uses so far)
#pragma once

struct dvar_t;

// Dvar flags seen so far (meanings from use, not from symbols).
enum
{
	DVAR_CONSOLE = 0x1,         // on the list of what the console may set and complete (sub_1413E6130)
	DVAR_LATCH = 0x10,          // a change waits for a restart (Dvar_SetVariant: "will be changed upon restarting")
	DVAR_NOT_LISTED = 0x8000,   // left out of the console's completion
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
	DVAR_SOURCE_KEYBOARD = 2,  // Alt+Enter
};

void Dvar_SetInt(const dvar_t *dvar, int value, DvarSetSource source);
void Dvar_SetFloat(const dvar_t *dvar, float value, DvarSetSource source);  // 1423AA7A0
void Dvar_SetBool(const dvar_t *dvar, bool value, DvarSetSource source);  // 1423A9A60

bool Dvar_GetBool(const dvar_t *dvar);
int Dvar_GetInt(const dvar_t *dvar);
float Dvar_GetFloat(const dvar_t *dvar);

// 1423AAC80: set a string dvar; the last argument is the source (0 from the Lua mod calls)
void Dvar_SetStringFromSource(const dvar_t *dvar, const char *value, int source);

// ---- The dvar itself -----------------------------------------------------------------------------------------------
// The layout is PS4_Beta_Release's (its debug types: dvar_t, DvarValue, DvarLimits, dvarType_t) with the PC build's
// sizes: every value is 32 bytes here (current at 0x28, latched 0x48, reset 0x68, as Dvar_SetVariant and the hardware
// profile code read them) and the domain 16 (0x88, Dvar_DomainToString_Internal's argument). Code reconstructed before
// this definition reads the same fields by offset.
enum dvarType_t
{
	DVAR_TYPE_INVALID = 0,
	DVAR_TYPE_BOOL = 1,
	DVAR_TYPE_FLOAT = 2,
	DVAR_TYPE_FLOAT_2 = 3,
	DVAR_TYPE_FLOAT_3 = 4,
	DVAR_TYPE_FLOAT_4 = 5,
	DVAR_TYPE_INT = 6,
	DVAR_TYPE_ENUM = 7,
	DVAR_TYPE_STRING = 8,
	DVAR_TYPE_COLOR = 9,
	DVAR_TYPE_INT64 = 10,
	DVAR_TYPE_UINT64 = 11,
	DVAR_TYPE_LINEAR_COLOR_RGB = 12,
	DVAR_TYPE_COLOR_XYZ = 13,
	DVAR_TYPE_COLOR_LAB = 14,
	DVAR_TYPE_SESSIONMODE_BASE_DVAR = 15,  // one dvar per session mode: Dvar_GetSessionModeSpecificDvarInternal
	DVAR_TYPE_COUNT = 16,
};

union DvarValue
{
	bool enabled;
	int integer;
	unsigned int unsignedInt;
	long long integer64;
	unsigned long long unsignedInt64;
	float value;
	float vector[4];
	const char *string;
	unsigned char color[4];
	const dvar_t *indirect[3];
	unsigned char raw[32];
};
static_assert(sizeof(DvarValue) == 32, "DvarValue (PC)");

union DvarLimits
{
	struct
	{
		int stringCount;
		const char **strings;
	} enumeration;
	struct
	{
		int min;
		int max;
	} integer;
	struct
	{
		float min;
		float max;
	} value;
	unsigned char raw[16];
};
static_assert(sizeof(DvarLimits) == 16, "DvarLimits");

struct dvar_t
{
	unsigned int name;  // Dvar_GenerateHash of the name
	const char *debugName;
	const char *description;
	unsigned int flags;
	dvarType_t type;
	bool modified;
	DvarValue current;
	DvarValue latched;
	DvarValue reset;
	DvarLimits domain;
	dvar_t *hashNext;
};
static_assert(__builtin_offsetof(dvar_t, type) == 0x1C && __builtin_offsetof(dvar_t, current) == 0x28 &&
                  __builtin_offsetof(dvar_t, latched) == 0x48 && __builtin_offsetof(dvar_t, reset) == 0x68 &&
                  __builtin_offsetof(dvar_t, domain) == 0x88,
              "dvar_t (PC)");

const dvar_t *Dvar_GetSessionModeSpecificDvarInternal(const dvar_t *dvar, int sessionMode);
extern unsigned int com_sessionModeState;  // 158AE65C4, low 4 bits sign-extended: the session mode

// The dvar for the current session mode (inlined before reads of a dvar's own fields)
inline const dvar_t *OfSessionMode(const dvar_t *dvar)
{
	if (dvar && dvar->type == DVAR_TYPE_SESSIONMODE_BASE_DVAR)
		return Dvar_GetSessionModeSpecificDvarInternal(dvar, (int)(com_sessionModeState << 28) >> 28);
	return dvar;
}

extern dvar_t s_dvarPool[];  // 159A00D30
extern int s_dvarCount;      // 149106664
extern char dvar_hashName[]; // 15A3F7490: the text of a hash, for a dvar without a name

// Calls `callback` for every dvar on the console's list, with its name, or its hash as text where it has none
void Dvar_ForEachName(int localClientNum, void (*callback)(int localClientNum, const char *name));

dvar_t *Dvar_FindVar(unsigned int hash);
void Dvar_SetVariant(const dvar_t *dvar, DvarValue value, DvarSetSource source);
void Dvar_SetFromStringFromSource(const dvar_t *dvar, const char *string, DvarSetSource source);
void Dvar_Reset(const dvar_t *dvar, DvarSetSource source);
const char *Dvar_ValueToString(const dvar_t *dvar, DvarValue value);
bool Dvar_ValuesEqual(dvarType_t type, DvarValue a, DvarValue b);
const char *Dvar_DomainToString_Internal(dvarType_t type, DvarLimits domain, char *outBuffer);
