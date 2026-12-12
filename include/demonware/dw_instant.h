// demonware/dw_instant.h: Demonware instant messages (dwInstant*), as the Store build has them.
//
// A message is '1', a type byte, then the body. dwInstantDispatchMessage (1414F6710) switches on the type with the
// PS4's dwInstantHandle* handlers inlined: 'e' remote command (executes the body as a console command when the
// sender is 0), 'f' join message, 'h' lobby message, 'm' message-relay setup, 't' test.
#pragma once

#include <stdint.h>

#include "lobby/lobby_msg.h"

enum
{
	DW_INSTANT_MESSAGE_MARK = '1',
	DW_INSTANT_REMOTE_COMMAND = 'e',
	DW_INSTANT_JOIN = 'f',
	DW_INSTANT_LOBBY_MESSAGE = 'h',
	DW_INSTANT_RELAY_SETUP = 'm',
	DW_INSTANT_TEST = 't',
	DW_INSTANT_LOBBY_MESSAGE_MAX = 0x800,  // the 'h' case's copy buffer
	DW_INSTANT_RELAY_SETUP_SIZE = 0x74,
	DW_INSTANT_MAX_CONTROLLERS = 3,       // controllers 0..2 are dispatched
};

// 1414F6710  demonware/dw_instant.cpp
bool dwInstantDispatchMessage(uint64_t senderId, unsigned int controller, void *message, unsigned int size);

// The Demonware objects the 'm' case uses, opaque; their methods are the original's (records/names.tsv).
class bdString
{
	unsigned char bytes[0x10];
public:
	bdString();                                           // 14297BB30
	~bdString();                                          // 14297BB50
};
class bdDataReader
{
	unsigned char bytes[0x18];
public:
	bdDataReader(const void *data, unsigned int size);    // 1429C96E0 (no destructor is called)
};
class bdInetAddr
{
	unsigned char bytes[0x88];
public:
	~bdInetAddr();                                        // 14297AF70
};
class bdAddr
{
	bdInetAddr inet;                                      // destroyed through it, as the original does
public:
	bdAddr(const bdAddr &other);                          // 142978470
};
// What bdMessageRelayImpl::parsePeerAddr returns, 0xA8 bytes: copied member by member, destroyed by its bdAddr.
struct bdMessageRelayPeer
{
	uint64_t id;                                          // 0x00
	bdAddr addr;                                          // 0x08
	uint64_t field_90;                                    // 0x90
	unsigned char field_98[0x10];                         // 0x98
};
static_assert(sizeof(bdMessageRelayPeer) == 0xA8, "bdMessageRelayPeer");
class bdMessageRelayImpl
{
public:
	bdMessageRelayPeer parsePeerAddr(const void *data, unsigned int size);  // 1429C7F50
};
bdMessageRelayImpl *sub_1414F6630();                      // the message relay
void dwMessageRelaySendTo(bdMessageRelayPeer peer, const char *data, int size);  // 1414F63A0; destroys `peer`

// What the cases call
bool LiveInvites_JoinMessageAction(uint64_t senderId, unsigned int controller, msg_t *msg);
const char *MSG_ReadString(msg_t *msg);                   // 142224B50
void MSG_ReadData(msg_t *msg, void *data, int len);       // 142224E60
void Cmd_ExecuteSingleCommandInternal(int localClientNum, int controller, const char *text, int arg4, bool arg5);

// clientGameStates (0x148DEE250): two entries, 0x24 bytes each; only the client/controller pair is used here
struct ClientGameState
{
	int flags;                                            // 0x00
	int localClientNum;                                   // 0x04
	int controller;                                       // 0x08
	unsigned char rest[0x18];
};
static_assert(sizeof(ClientGameState) == 0x24, "ClientGameState");
extern ClientGameState clientGameStates[2];
extern bool dw_remoteCommandRunning;                      // 0x158835223: set while a remote command runs

// dwLobbyEventHandler: Demonware's lobby event callbacks for one controller; only what is used here
struct dwLobbyEventHandler
{
	void *vtable;            // 0x00
	unsigned int controller; // 0x08: ControllerIndex_t
	void onGlobalInstantMessage(uint64_t senderId, char *senderName, void *message, unsigned int size);
};
