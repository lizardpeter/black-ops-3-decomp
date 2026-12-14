// P0004: Demonware's UDP sockets never reach the network; with the local Demonware service they use its in-process
// datagram network.
//
// Every Demonware datagram (bdNet: IP and NAT type discovery, lobby peers, NAT traversal, QoS probes, TURN relays)
// and every Demonware DNS lookup goes through bdPlatformSocket. In the enhanced build no Winsock socket is ever
// created and no name is ever looked up, so nothing leaves the machine.
//
// When the package's winhttp.dll is the local Demonware service (docs/demonware.md), a socket is one of that
// service's in-process datagram sockets (T7LocalDatagram*, enhanced/offline/demonware_datagram.cpp): datagrams to
// 127.0.0.1 reach this process's socket on that port, the discovery servers answer theirs, everything else is
// dropped. Names resolve only as the service says (T7LocalResolve: the lobby hosts to 127.0.0.1, for the enhanced
// bdPlatformStreamSocket (P0005); the STUN hosts to its discovery server). This lets bdNet start online, as the
// online check requires, without a network. Only IPv4 sockets are made.
//
// Without the service each method reports what the faithful one reports for a network that is not there, without
// calling Winsock or logging: create fails, no name has an address, nothing arrives. Handles are always the
// service's, never Winsock's, so close() releases them there.

#include <windows.h>

#include "libs/DemonWareGDK/bdPlatform/bdPlatformSocket/bdPlatformSocket.h"

namespace
{
struct LocalDatagram
{
	unsigned int (*resolve)(const char *);
	int (*open)();
	int (*bind)(int, unsigned int, unsigned short);
	int (*sendTo)(int, unsigned int, unsigned short, const void *, unsigned int);
	int (*receiveFrom)(int, unsigned int *, unsigned short *, void *, unsigned int);
	int (*close)(int);
};

// The local service's datagram network, or nullptr: all six exports or none. Remembered once found; looked up
// again otherwise (nothing is written while there is no service).
const LocalDatagram *Network()
{
	static LocalDatagram network;
	if (network.close)
		return &network;
	HMODULE winhttp = GetModuleHandleA("winhttp.dll");
	if (!winhttp)
		return nullptr;
	static const char *const names[6] = {"T7LocalResolve",         "T7LocalDatagramOpen",
	                                     "T7LocalDatagramBind",    "T7LocalDatagramSendTo",
	                                     "T7LocalDatagramReceiveFrom", "T7LocalDatagramClose"};
	FARPROC f[6];
	for (int i = 0; i < 6; ++i)
		if (!(f[i] = GetProcAddress(winhttp, names[i])))
			return nullptr;
	network.resolve = (unsigned int (*)(const char *))f[0];
	network.open = (int (*)())f[1];
	network.bind = (int (*)(int, unsigned int, unsigned short))f[2];
	network.sendTo = (int (*)(int, unsigned int, unsigned short, const void *, unsigned int))f[3];
	network.receiveFrom = (int (*)(int, unsigned int *, unsigned short *, void *, unsigned int))f[4];
	network.close = (int (*)(int))f[5];
	return &network;
}
} // namespace

// socket creation fails, as when socket() returns INVALID_SOCKET, unless it is the local service's (IPv4 only)
int bdPlatformSocket::create(const unsigned int family, const bool blocking, const bool broadcast)
{
	const LocalDatagram *network = Network();
	return network && family == 2 ? network->open() : -1;
}

int bdPlatformSocket::create(const bool blocking, const bool broadcast)
{
	return create(2, blocking, broadcast);
}

bdSocketStatusCode bdPlatformSocket::bind(int &handle, const bdSockAddr addr, const unsigned short port)
{
	if (handle == -1)
		return BD_NET_INVALID_HANDLE;
	const LocalDatagram *network = Network();
	if (!network || addr.m_family != 2)
		return BD_NET_ERROR;
	return (bdSocketStatusCode)network->bind(handle, addr.inUn.m_iaddr, port);
}

bool bdPlatformSocket::close(int &handle)
{
	if (handle == -1)
		return true;
	const LocalDatagram *network = Network();
	bool closed = network && network->close(handle);
	handle = -1;
	return closed;
}

// no address is found, but for the names the local service answers
unsigned int bdPlatformSocket::getHostByName(const char *const hostName, bdSockAddr *addrs, unsigned int maxAddrs,
                                             const int handle)
{
	if (!hostName || !addrs || !maxAddrs)
		return 0;
	const LocalDatagram *network = Network();
	unsigned int address = network ? network->resolve(hostName) : 0;
	if (!address)
		return 0;
	addrs->inUn.m_iaddr = address; // as getaddrinfo writes it
	return 1;
}

int bdPlatformSocket::receiveFrom(const int handle, bdSockAddr &addr, unsigned short &port, void *data,
                                  const unsigned int size)
{
	if (handle == -1)
		return BD_NET_INVALID_HANDLE;
	const LocalDatagram *network = Network();
	if (!network)
		return BD_NET_WOULD_BLOCK;
	unsigned int from = 0;
	unsigned short fromPort = 0;
	int received = network->receiveFrom(handle, &from, &fromPort, data, size);
	if (received >= 0)
	{
		addr.inUn.m_iaddr = from;
		port = fromPort;
		m_totalBytesRecvd += (unsigned int)(received + 28);
		m_totalPacketsRecvd++;
	}
	return received;
}

int bdPlatformSocket::sendTo(const int handle, const bdSockAddr addr, const unsigned short port, const void *data,
                             const unsigned int length)
{
	if (handle == -1)
		return BD_NET_INVALID_HANDLE;
	const LocalDatagram *network = Network();
	if (!network || addr.m_family != 2)
		return BD_NET_ERROR;
	int sent = network->sendTo(handle, addr.inUn.m_iaddr, port, data, length);
	if (sent >= 0)
	{
		m_totalBytesSent += (long long)(int)((unsigned int)sent + 28u);
		m_totalPacketsSent++;
	}
	return sent;
}
