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
