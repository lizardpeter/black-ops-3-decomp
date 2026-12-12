// lobby/client/lobby_stategame.cpp, enhanced: the faithful file plus bounds on the vote list and settings size.
// build's (include/lobby/lobby_msg.h). The core is parsed by Msg_LobbyState::Package; both are called through the
// hybrid link where not reconstructed. Control flow mirrors the original exactly (141FCDC80).
#include "lobby/lobby_msg.h"

// 141FCD6C0, reconstructed in lobby_state.cpp
extern bool Msg_LobbyState_Package(Msg_LobbyState *m, LobbyMsg *lobbyMsg) __asm__("?Package@Msg_LobbyState@@QEAA_NPEAULobbyMsg@@@Z");

// 141FCDC80  lobby/client/lobby_stategame.cpp (enhanced)
// P0040 (B0082, B0083): the vote list (modes 1, 3) is bounded to votes[216], and the settings size to the 0x5C00
// of 0x20 bytes at 0x5458 (records/bugs.tsv B0082). The game settings blob is read with the packet's own
// settingssize (+0x72D8) into the 0x5C00-byte buffer at 0x72DC (B0083). The pregame client lists are bounded to 18.
bool Msg_LobbyStateGame::Package(LobbyMsg *lobbyMsg)
{
	unsigned char *p = bytes;
	bool cv = Msg_LobbyState_Package((Msg_LobbyState *)p, lobbyMsg);
	cv = cv && LobbyMsgRW_PackageInt(lobbyMsg, "serverstatus", (int *)(p + 0x53C8))
	     && LobbyMsgRW_PackageInt(lobbyMsg, "launchnonce", (int *)(p + 0x53CC))
	     && LobbyMsgRW_PackageUInt64(lobbyMsg, "matchhashlow", (uint64_t *)(p + 0x53D0))
	     && LobbyMsgRW_PackageUInt64(lobbyMsg, "matchhashhigh", (uint64_t *)(p + 0x53D8))
	     && LobbyMsgRW_PackageInt(lobbyMsg, "status", (int *)(p + 0x5448))
	     && LobbyMsgRW_PackageInt(lobbyMsg, "statusvalue", (int *)(p + 0x544C))
	     && LobbyMsgRW_PackageInt(lobbyMsg, "gamemode", (int *)(p + 0x53E0))
	     && LobbyMsgRW_PackageString(lobbyMsg, "gametype", (char *)(p + 0x53E4), 0x20)
	     && LobbyMsgRW_PackageString(lobbyMsg, "map", (char *)(p + 0x5404), 0x20)
	     && LobbyMsgRW_PackageString(lobbyMsg, "ugcName", (char *)(p + 0x5424), 0x20)
	     && LobbyMsgRW_PackageUInt(lobbyMsg, "ugcVersion", (unsigned int *)(p + 0x5444));
	if (*(int *)(p + 8) == 0)
		cv = cv && LobbyMsgRW_PackageString(lobbyMsg, "cpqueuedlevel", (char *)(p + 0x71F4), 0x20)
		     && LobbyMsgRW_PackageBool(lobbyMsg, "movieskipped", (bool *)(p + 0x7214));
	int mode = *(int *)(p + 0x14);
	if (mode == 0)
	{
		LobbyMsgRW_PackageArrayStart(lobbyMsg, "clientlist");
		int i = 0;
		for (bool e = LobbyMsgRW_PackageElement(lobbyMsg, true); e && i < LOBBYGAME_MAX_PREGAME;
		     ++i, e = LobbyMsgRW_PackageElement(lobbyMsg, i < LOBBYGAME_MAX_PREGAME))
		{
			unsigned char *c = p + (size_t)i * 0x24;
			cv = cv && LobbyMsgRW_PackageInt(lobbyMsg, "team", (int *)(c + 0x6F6C))
			     && LobbyMsgRW_PackageInt(lobbyMsg, "mapvote", (int *)(c + 0x6F70))
			     && LobbyMsgRW_PackageBool(lobbyMsg, "readyup", (bool *)(c + 0x6F74));
		}
		if (!cv) return false;
		if (!LobbyMsgRW_PackageInt(lobbyMsg, "plistid", (int *)(p + 0x6F58))) return false;
		if (!LobbyMsgRW_PackageInt(lobbyMsg, "plistcurr", (int *)(p + 0x6F5C))) return false;
		if (!LobbyMsgRW_PackageGlob(lobbyMsg, "plistentries", p + 0x6F60, 8)) return false;
		if (!LobbyMsgRW_PackageUChar(lobbyMsg, "plistnext", p + 0x6F68)) return false;
		if (!LobbyMsgRW_PackageUChar(lobbyMsg, "plistprev", p + 0x6F69)) return false;
		cv = LobbyMsgRW_PackageUChar(lobbyMsg, "plistprevcount", p + 0x6F6A);
	}
	else if (mode == 1)
	{
		bool b = cv && LobbyMsgRW_PackageInt(lobbyMsg, "votecount", (int *)(p + 0x5454));
		if (lobbyMsg->packageType != PACKAGE_TYPE_NONE && *(unsigned *)(p + 0x5454) > LOBBYGAME_MAX_VOTES)
		{
			lobbyMsg->msg.overflowed = 1;
			return false;
		}
		LobbyMsgRW_PackageArrayStart(lobbyMsg, "votes");
		int i = 0;
		for (bool e = LobbyMsgRW_PackageElement(lobbyMsg, *(int *)(p + 0x5454) != 0); e;
		     e = LobbyMsgRW_PackageElement(lobbyMsg, (unsigned)(i) < *(unsigned *)(p + 0x5454)) && i < LOBBYGAME_MAX_VOTES)
		{
			unsigned char *v = p + 0x5458 + (size_t)i * 0x20;
			b = b && LobbyMsgRW_PackageShort(lobbyMsg, "itemtype", (short *)(v + 8))
			    && LobbyMsgRW_PackageUInt(lobbyMsg, "item", (unsigned int *)(v + 0xC))
			    && LobbyMsgRW_PackageShort(lobbyMsg, "itemgroup", (short *)(v + 0x10))
			    && LobbyMsgRW_PackageShort(lobbyMsg, "attachment", (short *)(v + 0x14))
			    && LobbyMsgRW_PackageShort(lobbyMsg, "votetype", (short *)(v + 0x18))
			    && LobbyMsgRW_PackageXuid(lobbyMsg, "votexuid", (XUID *)v);
			++i;
		}
		LobbyMsgRW_PackageArrayStart(lobbyMsg, "clientlist");
		int j = 0;
		for (bool e = LobbyMsgRW_PackageElement(lobbyMsg, true); e && j < LOBBYGAME_MAX_PREGAME;
		     ++j, e = LobbyMsgRW_PackageElement(lobbyMsg, j < LOBBYGAME_MAX_PREGAME))
		{
			unsigned char *c = p + 0x6F6C + (size_t)j * 0x24;
			b = b && LobbyMsgRW_PackageInt(lobbyMsg, "team", (int *)(c + 0))
			    && LobbyMsgRW_PackageInt(lobbyMsg, "pregamepos", (int *)(c + 0x10))
			    && LobbyMsgRW_PackageInt(lobbyMsg, "pregamestate", (int *)(c + 0xC))
			    && LobbyMsgRW_PackageUInt(lobbyMsg, "clvotecount", (unsigned int *)(c + 0x18))
			    && LobbyMsgRW_PackageUInt(lobbyMsg, "character", (unsigned int *)(c + 0x1C))
			    && LobbyMsgRW_PackageUInt(lobbyMsg, "loadout", (unsigned int *)(c + 0x20));
		}
		if (!b) return false;
		if (!LobbyMsgRW_PackageInt(lobbyMsg, "settingssize", (int *)(p + 0x72D8))) return false;
		if (lobbyMsg->packageType != PACKAGE_TYPE_NONE
		    && (unsigned)*(int *)(p + 0x72D8) > LOBBYGAME_SETTINGS_MAX)
		{
			lobbyMsg->msg.overflowed = 1;
			return false;
		}
		if (*(int *)(p + 0x72D8) > 0 && !LobbyMsgRW_PackageGlob(lobbyMsg, "settings", p + 0x72DC, *(int *)(p + 0x72D8)))
			return false;
		if (!LobbyMsgRW_PackageInt(lobbyMsg, "compstate", (int *)(p + 0x5450))) return false;
		if (!LobbyMsgRW_PackageString(lobbyMsg, "customname", (char *)(p + 0x7294), 0x40)) return false;
		if (!LobbyMsgRW_PackageBool(lobbyMsg, "customofficial", (bool *)(p + 0x72D4))) return false;
		if (!LobbyMsgRW_PackageInt(lobbyMsg, "plistid", (int *)(p + 0x6F58))) return false;
		if (!LobbyMsgRW_PackageInt(lobbyMsg, "plistcurr", (int *)(p + 0x6F5C))) return false;
		cv = LobbyMsgRW_PackageGlob(lobbyMsg, "plistentries", p + 0x6F60, 8);
	}
	else if (mode == 2)
	{
		if (!cv) return false;
		if (!LobbyMsgRW_PackageString(lobbyMsg, "demoname", (char *)(p + 0x7215), 0x20)) return false;
		if (!LobbyMsgRW_PackageUInt64(lobbyMsg, "fileid", (uint64_t *)(p + 0x7238))) return false;
		if (!LobbyMsgRW_PackageInt(lobbyMsg, "filesize", (int *)(p + 0x7240))) return false;
		if (!LobbyMsgRW_PackageBool(lobbyMsg, "isuserfile", (bool *)(p + 0x7244))) return false;
		if (!LobbyMsgRW_PackageBool(lobbyMsg, "islivestream", (bool *)(p + 0x7245))) return false;
		if (!LobbyMsgRW_PackageInt(lobbyMsg, "mainmode", (int *)(p + 0x7250))) return false;
		if (!LobbyMsgRW_PackageString(lobbyMsg, "demomode", (char *)(p + 0x7254), 0x20)) return false;
		if (!LobbyMsgRW_PackageString(lobbyMsg, "filecategory", (char *)(p + 0x7274), 0x20)) return false;
		cv = LobbyMsgRW_PackageXuid(lobbyMsg, "authorxuid", (XUID *)(p + 0x7248));
	}
	else
	{
		if (mode != 3) return cv;
		bool b = cv && LobbyMsgRW_PackageInt(lobbyMsg, "compstate", (int *)(p + 0x5450))
		         && LobbyMsgRW_PackageInt(lobbyMsg, "votecount", (int *)(p + 0x5454));
		if (lobbyMsg->packageType != PACKAGE_TYPE_NONE && *(unsigned *)(p + 0x5454) > LOBBYGAME_MAX_VOTES)
		{
			lobbyMsg->msg.overflowed = 1;
			return false;
		}
		LobbyMsgRW_PackageArrayStart(lobbyMsg, "votes");
		int i = 0;
		for (bool e = LobbyMsgRW_PackageElement(lobbyMsg, *(int *)(p + 0x5454) != 0); e;
		     e = LobbyMsgRW_PackageElement(lobbyMsg, (unsigned)(i) < *(unsigned *)(p + 0x5454)) && i < LOBBYGAME_MAX_VOTES)
		{
			unsigned char *v = p + 0x5458 + (size_t)i * 0x20;
			b = b && LobbyMsgRW_PackageShort(lobbyMsg, "itemtype", (short *)(v + 8))
			    && LobbyMsgRW_PackageUInt(lobbyMsg, "item", (unsigned int *)(v + 0xC))
			    && LobbyMsgRW_PackageShort(lobbyMsg, "itemgroup", (short *)(v + 0x10))
			    && LobbyMsgRW_PackageShort(lobbyMsg, "attachment", (short *)(v + 0x14))
			    && LobbyMsgRW_PackageShort(lobbyMsg, "votetype", (short *)(v + 0x18))
			    && LobbyMsgRW_PackageXuid(lobbyMsg, "votexuid", (XUID *)v);
			++i;
		}
		LobbyMsgRW_PackageArrayStart(lobbyMsg, "clientlist");
		int j = 0;
		for (bool e = LobbyMsgRW_PackageElement(lobbyMsg, true); e && j < LOBBYGAME_MAX_PREGAME;
		     ++j, e = LobbyMsgRW_PackageElement(lobbyMsg, j < LOBBYGAME_MAX_PREGAME))
		{
			unsigned char *c = p + 0x6F6C + (size_t)j * 0x24;
			b = b && LobbyMsgRW_PackageInt(lobbyMsg, "team", (int *)(c + 0))
			    && LobbyMsgRW_PackageInt(lobbyMsg, "mapvote", (int *)(c + 4))
			    && LobbyMsgRW_PackageInt(lobbyMsg, "pregamepos", (int *)(c + 0x10))
			    && LobbyMsgRW_PackageInt(lobbyMsg, "pregamestate", (int *)(c + 0xC))
			    && LobbyMsgRW_PackageUInt(lobbyMsg, "clvotecount", (unsigned int *)(c + 0x18))
			    && LobbyMsgRW_PackageUInt(lobbyMsg, "character", (unsigned int *)(c + 0x1C))
			    && LobbyMsgRW_PackageUInt(lobbyMsg, "loadout", (unsigned int *)(c + 0x20));
		}
		if (!b) return false;
		if (!LobbyMsgRW_PackageInt(lobbyMsg, "plistid", (int *)(p + 0x6F58))) return false;
		if (!LobbyMsgRW_PackageInt(lobbyMsg, "plistcurr", (int *)(p + 0x6F5C))) return false;
		cv = LobbyMsgRW_PackageGlob(lobbyMsg, "plistentries", p + 0x6F60, 8);
	}
	return cv;
}
