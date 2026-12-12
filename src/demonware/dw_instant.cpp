// demonware/dw_instant.cpp (reconstructed): Demonware instant-message delivery. Names from the PS4 symbol builds
// (records/names.tsv).
#include "demonware/dw_instant.h"

// 1414F7230  demonware/dw_instant.cpp
// Demonware calls this for every instant message the lobby service delivers; it hands the message, unchecked, to the
// dispatcher for this handler's controller. The dispatcher's remote-command case runs the body as a console command
// (records/bugs.tsv B0085).
void dwLobbyEventHandler::onGlobalInstantMessage(uint64_t senderId, char *senderName, void *message, unsigned int size)
{
	(void)senderName;
	dwInstantDispatchMessage(senderId, controller, message, size);
}

// 1414F6710  demonware/dw_instant.cpp (PS4 dwInstantDispatchMessage, with the dwInstantHandle* cases inlined)
// A message is '1', a type byte and a body, read with a msg_t over the message. 'e' runs the body as a console
// command when the sender id is 0 (B0085), 'f' is a join message, 'h' a lobby message (copied into a 0x800-byte
// buffer; the size handed on is the whole rest of the message: B0092), 'm' sets up the message relay (exactly 0x74
// bytes), 't' is a test. Anything else, a controller past 2, or a message that doesn't start with '1': false.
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
		if (msg.overflowed == 0)
			LobbyMsg_HandleIM((int)controller, senderId, buffer, rest);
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
