// demonware/dw_instant.cpp, enhanced: instant messages from the network can no longer run console commands.
#include "demonware/dw_instant.h"

// 1414F7230  demonware/dw_instant.cpp
// P0041 (B0085): a remote-command message ('1' then 'e') is dropped here, at the only place network messages enter
// the dispatcher, so no instant message from outside reaches Cmd_ExecuteSingleCommandInternal. The original runs the
// body of any such message whose sender id is 0 as a console command; the game itself never sends this type (its
// senders use 'f', 'h' and 't'), and the enhanced build has no official server to push commands. Every other message
// is passed on exactly as the original does.
void dwLobbyEventHandler::onGlobalInstantMessage(uint64_t senderId, char *senderName, void *message, unsigned int size)
{
	(void)senderName;
	const unsigned char *bytes = (const unsigned char *)message;
	if ((int)size >= 2 && bytes[0] == DW_INSTANT_MESSAGE_MARK && bytes[1] == DW_INSTANT_REMOTE_COMMAND)
		return;
	dwInstantDispatchMessage(senderId, controller, message, size);
}
