// P0005: Demonware's TCP sockets never reach the network; the lobby connection goes to the local Demonware service.
//
// Demonware's lobby and auth connections (bdLobbyConnection, bdUnicastConnection) go through bdPlatformStreamSocket.
// In the enhanced build no TCP socket is ever created, so no connection is ever made. When the package's winhttp.dll
// is the local Demonware service, a stream is that service's in-process lobby instead (T7LocalLobby*,
// enhanced/offline/demonware_lobby.cpp, docs/demonware.md): it connects only to 127.0.0.1, the address the enhanced
// getHostByName (P0004) gives the lobby hosts, and sends and receives bytes in process, as a non-blocking socket.
// Without the service each method reports what the faithful one reports when there is no connection, without
// calling Winsock or logging. Handles are the service's, never Winsock's, so close() releases them there.

#include <windows.h>

#include "libs/DemonWareGDK/bdPlatform/bdPlatformSocket/bdPlatformStreamSocket.h"

namespace
{
struct LocalLobby
{
	int (*open)();
	int (*connect)(int, unsigned int, unsigned short);
	int (*send)(int, const void *, unsigned int);
	int (*receive)(int, void *, unsigned int);
	int (*state)(int);
	int (*close)(int);
};

// The local service's lobby, or nullptr: all six exports or none. Remembered once found; looked up again otherwise
// (nothing is written while there is no service).
const LocalLobby *Lobby()
{
	static LocalLobby lobby;
	if (lobby.close)
		return &lobby;
	HMODULE winhttp = GetModuleHandleA("winhttp.dll");
	if (!winhttp)
		return nullptr;
	static const char *const names[6] = {"T7LocalLobbyOpen",    "T7LocalLobbyConnect", "T7LocalLobbySend",
	                                     "T7LocalLobbyReceive", "T7LocalLobbyState",   "T7LocalLobbyClose"};
	FARPROC f[6];
	for (int i = 0; i < 6; ++i)
		if (!(f[i] = GetProcAddress(winhttp, names[i])))
			return nullptr;
	lobby.open = (int (*)())f[0];
	lobby.connect = (int (*)(int, unsigned int, unsigned short))f[1];
	lobby.send = (int (*)(int, const void *, unsigned int))f[2];
	lobby.receive = (int (*)(int, void *, unsigned int))f[3];
	lobby.state = (int (*)(int))f[4];
	lobby.close = (int (*)(int))f[5];
	return &lobby;
}
} // namespace

// a socket with nothing behind it always has an exception pending
bool bdPlatformStreamSocket::checkSocketException(const int handle)
{
	const LocalLobby *lobby = Lobby();
	return !lobby || handle == -1 || lobby->state(handle) < 0;
}

bool bdPlatformStreamSocket::close(const int handle)
{
	const LocalLobby *lobby = Lobby();
	if (lobby && handle != -1)
		lobby->close(handle);
	return true;
}

bdSocketStatusCode bdPlatformStreamSocket::connect(const int handle, const bdSockAddr addr, const unsigned short port)
{
	const LocalLobby *lobby = Lobby();
	if (!lobby || handle == -1)
		return BD_NET_ERROR;
	return (bdSocketStatusCode)lobby->connect(handle, addr.inUn.m_iaddr, port);
}

// socket creation fails, as when socket() returns INVALID_SOCKET, unless it is the local lobby (IPv4 only)
int bdPlatformStreamSocket::create(const unsigned int family, const bool blocking)
{
	const LocalLobby *lobby = Lobby();
	return lobby && family == 2 ? lobby->open() : -1;
}

int bdPlatformStreamSocket::create(const bool blocking)
{
	return create(2, blocking);
}

bool bdPlatformStreamSocket::isWritable(const int handle)
{
	const LocalLobby *lobby = Lobby();
	return lobby && handle != -1 && lobby->state(handle) > 0;
}

bool bdPlatformStreamSocket::isWritable(const int handle, bdSocketStatusCode &status)
{
	const LocalLobby *lobby = Lobby();
	int state = lobby && handle != -1 ? lobby->state(handle) : 0;
	status = state > 0 ? BD_NET_SUCCESS : state < 0 ? BD_NET_CONNECTION_RESET : BD_NET_NOT_CONNECTED;
	return state > 0;
}

int bdPlatformStreamSocket::receive(const int handle, void *const data, const unsigned int size)
{
	if (handle == -1)
		return BD_NET_INVALID_HANDLE;
	const LocalLobby *lobby = Lobby();
	if (!lobby)
		return BD_NET_NOT_CONNECTED;
	int received = lobby->receive(handle, data, size);
	if (received > 0)
		m_totalBytesRecvd += received;
	return received;
}

int bdPlatformStreamSocket::send(const int handle, const void *const data, const unsigned int length)
{
	if (handle == -1)
		return BD_NET_INVALID_HANDLE;
	const LocalLobby *lobby = Lobby();
	if (!lobby)
		return BD_NET_NOT_CONNECTED;
	int sent = lobby->send(handle, data, length);
	if (sent > 0)
		m_totalBytesSent += sent;
	return sent;
}
