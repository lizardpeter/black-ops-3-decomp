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

// 1414F6710  demonware/dw_instant.cpp
// P0046 (B0092): a lobby message ('h') is copied into a 0x800-byte buffer, and LobbyMsg_HandleIM is now given the
// number of bytes copied. The original gives it the whole rest of the message, so the lobby parsers read a longer
// message past the copy, into this frame and beyond. A message over 0x800 bytes reaches the parsers cut at 0x800,
// which they reject or read as far as it goes, as with any short message. Everything else is the original's.
bool dwInstantDispatchMessage(uint64_t senderId, unsigned int controller, void *message, unsigned int size)
{
	if (controller > DW_INSTANT_MAX_CONTROLLERS - 1)
		return false;
	if (msgInit == 0)
		MSG_Init();
	msg_t msg;
	msg.readOnly = 1;
	msg.data = (unsigned char *)message;
	msg.maxsize = (int)size;
	msg.cursize = (int)size;
	msg.splitData = nullptr;
	msg.splitSize = 0;
	msg.readcount = 0;
	msg.overflowed = 0;
	msg.bit = 0;
	char type = 0;
	if ((int)size <= 0) {
		msg.overflowed = 1;
	} else {
		unsigned char mark = msg.data[0];
		msg.readcount = 1;
		if (mark == DW_INSTANT_MESSAGE_MARK) {
			if ((int)size <= 1) {
				msg.overflowed = 1;
			} else {
				type = (char)msg.data[1];
				msg.readcount = 2;
			}
		}
	}

	switch (type) {
	case DW_INSTANT_REMOTE_COMMAND: {
		if (senderId != 0)
			return false;
		dw_remoteCommandRunning = true;
		const char *text = MSG_ReadString(&msg);
		int localClientNum = -1;
		for (int i = 0; i < 2; ++i) {
			if (clientGameStates[i].controller == (int)controller) {
				localClientNum = clientGameStates[i].localClientNum;
				break;
			}
		}
		Cmd_ExecuteSingleCommandInternal(localClientNum, (int)controller, text, 0, false);
		dw_remoteCommandRunning = false;
		return true;
	}
	case DW_INSTANT_JOIN:
		return LiveInvites_JoinMessageAction(senderId, controller, &msg);
	case DW_INSTANT_LOBBY_MESSAGE: {
		int rest = (int)size - msg.readcount;
		unsigned char buffer[DW_INSTANT_LOBBY_MESSAGE_MAX];
		MSG_ReadData(&msg, buffer, rest < DW_INSTANT_LOBBY_MESSAGE_MAX ? rest : DW_INSTANT_LOBBY_MESSAGE_MAX);
		int copied = rest < DW_INSTANT_LOBBY_MESSAGE_MAX ? rest : DW_INSTANT_LOBBY_MESSAGE_MAX;
		if (msg.overflowed == 0)
			LobbyMsg_HandleIM((int)controller, senderId, buffer, copied);
		return true;
	}
	case DW_INSTANT_RELAY_SETUP: {
		int rest = (int)size - msg.readcount;
		if (rest != DW_INSTANT_RELAY_SETUP_SIZE)
			return true;
		unsigned char data[DW_INSTANT_RELAY_SETUP_SIZE];
		MSG_ReadData(&msg, data, rest);
		bdDataReader reader(data, (unsigned int)rest);
		bdString unused;
		bdMessageRelayPeer peer = sub_1414F6630()->parsePeerAddr(data, (unsigned int)rest);
		dwMessageRelaySendTo(peer, "We're connected!", sizeof("We're connected!"));
		return true;
	}
	case DW_INSTANT_TEST:
		return true;
	default:
		return false;
	}
}
