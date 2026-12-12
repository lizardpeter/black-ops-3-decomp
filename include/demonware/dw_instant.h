// demonware/dw_instant.h: Demonware instant messages (dwInstant*), as the Store build has them.
//
// A message is '1', a type byte, then the body. dwInstantDispatchMessage (1414F6710) switches on the type with the
// PS4's dwInstantHandle* handlers inlined: 'e' remote command (executes the body as a console command when the
// sender is 0), 'f' join message, 'h' lobby message, 'm' message-relay setup, 't' test.
#pragma once

#include <stdint.h>

enum
{
	DW_INSTANT_MESSAGE_MARK = '1',
	DW_INSTANT_REMOTE_COMMAND = 'e',
	DW_INSTANT_JOIN = 'f',
};

// 1414F6710: the dispatcher, left to the original through the hybrid link
bool dwInstantDispatchMessage(uint64_t senderId, unsigned int controller, void *message, unsigned int size);

// dwLobbyEventHandler: Demonware's lobby event callbacks for one controller; only what is used here
struct dwLobbyEventHandler
{
	void *vtable;            // 0x00
	unsigned int controller; // 0x08: ControllerIndex_t
	void onGlobalInstantMessage(uint64_t senderId, char *senderName, void *message, unsigned int size);
};
