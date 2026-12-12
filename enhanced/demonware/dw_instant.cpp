// demonware/dw_instant.cpp, enhanced: instant messages from the network can no longer run console commands or
// make this machine join a session.
#include "demonware/dw_instant.h"

// 1414F7230  demonware/dw_instant.cpp
// P0041 (B0085): a remote-command message ('1' then 'e') is dropped here, at the only place network messages enter
// the dispatcher, so no instant message from outside reaches Cmd_ExecuteSingleCommandInternal. The original runs the
// body of any such message whose sender id is 0 as a console command; the game itself never sends this type (its
// senders use 'f', 'h' and 't'), and the enhanced build has no official server to push commands. Every other message
// is passed on exactly as the original does.
//
// P0044 (B0088): join messages ('1' then 'f') are dropped too. LiveInvites_JoinMessageAction (141F449F0) answers a
// request (type 0) with this machine's session, accepts an answer (type 1) by joining the session it names when its
// nonce equals a counter that starts at 0 and only moves when a join fails, and shows an invite (type 2). In this
// build the only sender of 'f' is the answer to a received request (141F44F00): nothing sends a request or an
// invite, so every join message comes from someone else, and an answer joins whatever session the sender picks.
void dwLobbyEventHandler::onGlobalInstantMessage(uint64_t senderId, char *senderName, void *message, unsigned int size)
{
	(void)senderName;
	const unsigned char *bytes = (const unsigned char *)message;
	if ((int)size >= 2 && bytes[0] == DW_INSTANT_MESSAGE_MARK &&
	    (bytes[1] == DW_INSTANT_REMOTE_COMMAND || bytes[1] == DW_INSTANT_JOIN))
		return;
	dwInstantDispatchMessage(senderId, controller, message, size);
}
