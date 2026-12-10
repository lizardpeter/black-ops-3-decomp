// database/db_registry.h (reconstructed: only what reconstructed code uses so far)
#pragma once

// The PS4 XZoneInfo is name, allocFlags, freeFlags, allocSlot, freeSlot (0x18 bytes); the PC one is 0x28 bytes
// (sub_1414E1AB0 copies them in 0x28-byte steps). What the last 0x10 bytes hold is not known yet.
struct XZoneInfo
{
	const char *name;
	int allocFlags;
	int freeFlags;
	int allocSlot;
	int freeSlot;
	char unknown018[0x10];
};
static_assert(sizeof(XZoneInfo) == 0x28, "XZoneInfo");

void DB_LoadXAssets(XZoneInfo *zoneInfo, unsigned int zoneCount, bool sync);  // the PS4 one also has suppressSync
// 1414E1AB0: copies up to maxCount entries of a static XZoneInfo table whose allocFlags match (allocFlags & 0x17FFFFFF)
// to zoneInfo and returns how many match
int sub_1414E1AB0(int allocFlags, XZoneInfo *zoneInfo, unsigned long long maxCount);
// 1414A0B40: what the PS4 Com_LoadCommonFastFile does first, inline: the next g_loadProgressIndex (wrapping at
// g_loadingZoneCount, clearing g_totalSize[1..3] at 0), its g_totalSize and g_loadedSize zeroed, then
// g_trackLoadProgress = trackLoadProgress. The IW engines call that DB_ResetZoneSize.
void DB_ResetZoneSize(int trackLoadProgress);
// 1414E0120: what the PS4 Com_LoadCommonFastFile does next, inline: with no host migration, Sys_SyncDatabase and
// clear the in-use byte of every asset entry
void sub_1414E0120();
