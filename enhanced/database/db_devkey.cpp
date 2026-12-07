// P0032: the development fastfile key server is never asked.
//
// When a zone's key is not in the built-in table (154AD2750, 384 entries) or the table is not ready yet, fastfile
// loading (DB_GetZoneKey, 14149EAC0) asks a key server on Treyarch's internal network: DB_PollDevKeyServer
// (14149E870) runs WSAStartup, opens a UDP socket, sends the zone's hash (magic 0xDEADFAC4) to 10.150.4.43:10019
// and then 10.150.97.133:10019, and polls for a 40-byte reply, giving up after two 5-second tries. On a retail PC
// nothing answers, so the original only costs a socket and up to ten seconds; offline it must not send at all.
//
// Here the request fails at once, without Winsock: the state goes straight to 3, which is what the original reaches
// when the servers don't answer. DB_GetZoneKey then does what it always does on a failed request: wait (up to ten
// seconds) for the built-in table and look the zone up there. records/bugs.tsv B0005.

#include "database/db_devkey.h"

void DB_PollDevKeyServer()
{
	s_devKeyState = 3;
}
