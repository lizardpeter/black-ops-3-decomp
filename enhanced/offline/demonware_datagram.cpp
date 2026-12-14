// The local Demonware datagram network, in process: the UDP half of the local Demonware service in the package's
// winhttp.dll (docs/demonware.md). bdNet, Demonware's UDP layer, needs a socket and its two discovery servers before
// it reports itself started online (g_dwNetStatus 8, the online check's 'G'). There are no Winsock sockets: the
// enhanced bdPlatformSocket (P0004) hands every datagram to T7LocalDatagram* below.
//
// - Sockets are the service's handles. A datagram sent to 127.0.0.1 reaches the socket of this process bound to that
//   port (loopback). A datagram sent to the discovery servers' addresses is answered by them. Anything else is
//   accepted and dropped, as a network that loses it: nothing ever leaves the process.
// - Names: T7LocalResolve answers the lobby hosts (127.0.0.1, for the in-process lobby, P0005) and the STUN hosts
//   (the discovery server's address). Every other name has no address.
// - The discovery servers, Demonware's own protocol (not RFC 5389), as the PS4 beta's bdIPDiscoveryClient,
//   bdNATTypeDiscoveryClient and their bdPacket classes read it (analysis/PS4_Beta_Release, DWARF names). The
//   bdBytePacker writes little-endian; a bdAddr is the 4 address bytes as stored (network order) then the port, u16:
//   - IP discovery: request 0x1E, u16 version (1 is the old layout: an extra 0 byte before the version). Reply 0x1F,
//     u16 version, the address the request came from; version 3 adds the same address again, "protected": its u32
//     (as stored) XOR 0x2112A442 and its port XOR 0x2112. Version 1 has a 0 byte before the version and two after.
//   - NAT type discovery: request 0x14, u16 version, s8 test (0 same address: test 1; different port and address:
//     test 2, 3 in the Store build (its bdNATTypeDiscoveryClient::sendForTest2, 1429E3D40 called with 3) and 1 in the
//     beta; 2 different address: test 3). Reply 0x15, u16 version, the mapped address, the secondary server
//     address. The client calls the NAT open when test 2's reply comes from the secondary server's address on a port
//     other than the one test 1 named; so the servers answer test 2 that way, as an open NAT does: there is no NAT
//     between the game and this service.
// Two server addresses, so test 2 can come from a different one: 127.0.0.2 (the STUN hosts) and 127.0.0.3.
#include "demonware_local.h"

#define T7_EXPORT extern "C" __declspec(dllexport)
using namespace LocalDemonware;

namespace
{
constexpr u32 loopback = 0x0100007F;       // 127.0.0.1, as stored (network order)
constexpr u32 primaryServer = 0x0200007F;  // 127.0.0.2: stun.{us,eu,au,jp}.demonware.net
constexpr u32 secondaryServer = 0x0300007F; // 127.0.0.3: named only in test 1's reply
constexpr u32 handleBase = 0x7D200000;     // datagram handles; never a Winsock socket, never a lobby stream's
constexpr u32 datagramMax = 1500;
constexpr u32 queueSlots = 32;

struct Datagram
{
	u32 from;
	unsigned short fromPort;
	u32 size;
	u8 data[datagramMax];
};

struct Socket
{
	bool used;
	u32 handle;
	u32 address; // bound address, as stored; 0 is any
	unsigned short port; // 0: not bound yet
	u32 head, count;
	Datagram queue[queueSlots];
};

Socket sockets[8];
u32 nextHandle;
unsigned short nextEphemeral = 49152;

u32 gate;
void Lock() { while (__atomic_exchange_n(&gate, 1u, __ATOMIC_ACQUIRE)) {} }
void Unlock() { __atomic_store_n(&gate, 0u, __ATOMIC_RELEASE); }

Socket *Find(int handle)
{
	for (auto &s : sockets)
		if (s.used && (int)s.handle == handle) return &s;
	return nullptr;
}

Socket *Bound(unsigned short port)
{
	for (auto &s : sockets)
		if (s.used && s.port == port) return &s;
	return nullptr;
}

bool PortFree(unsigned short port) { return port && !Bound(port); }

// Winsock gives an unbound socket an ephemeral port on its first send.
bool BindEphemeral(Socket &s)
{
	for (u32 tries = 0; tries < 16384; ++tries) {
		unsigned short port = nextEphemeral;
		nextEphemeral = nextEphemeral == 65535 ? 49152 : (unsigned short)(nextEphemeral + 1);
		if (PortFree(port)) { s.port = port; return true; }
	}
	return false;
}

void Deliver(Socket &to, u32 from, unsigned short fromPort, const u8 *data, u32 size)
{
	if (to.count == queueSlots || size > datagramMax) return; // a full receive buffer drops, as UDP does
	Datagram &d = to.queue[(to.head + to.count++) % queueSlots];
	d.from = from;
	d.fromPort = fromPort;
	d.size = size;
	Copy(d.data, data, size);
}

struct Writer
{
	u8 *p;
	u32 n;
	void U8(u8 v) { p[n++] = v; }
	void U16(unsigned short v) { U8((u8)v); U8((u8)(v >> 8)); }
	void Addr(u32 address, unsigned short port) { Copy(p + n, &address, 4); n += 4; U16(port); }
};

// The version and the offset after it, accepting the old layout (version 1: a zero byte before the version).
bool Version(const u8 *data, u32 size, unsigned short &version, u32 &offset)
{
	if (size < 3) return false;
	version = (unsigned short)(data[1] | data[2] << 8);
	offset = 3;
	if (version == 2 || version == 3) return true;
	if (size < 4) return false;
	version = (unsigned short)(data[2] | data[3] << 8);
	offset = 4;
	return version == 1;
}

// A datagram to one of the discovery servers: answer it (to the sender's socket).
void Serve(Socket &from, u32 server, unsigned short serverPort, const u8 *data, u32 size)
{
	unsigned short version;
	u32 offset;
	if (!size || !Version(data, size, version, offset)) return;
	u8 reply[32];
	Writer w{reply, 0};
	const u32 mapped = loopback; // the address the sender is seen from: there is no NAT in between
	const unsigned short mappedPort = from.port;
	u32 replyFrom = server;
	unsigned short replyPort = serverPort;
	if (data[0] == 0x1E) { // IP discovery
		if (version == 3 && server != primaryServer) return;
		w.U8(0x1F);
		if (version == 1) w.U8(0);
		w.U16(version);
		w.Addr(mapped, mappedPort);
		if (version == 3) w.Addr(mapped ^ 0x2112A442u, (unsigned short)(mappedPort ^ 0x2112));
		if (version == 1) { w.U8(0); w.U8(0); }
		Log("datagram: IP discovery answered");
	} else if (data[0] == 0x14) { // NAT type discovery
		if (version == 2 && size < 4) return;
		if (version == 1 && size < 8) return;
		const signed char test = (signed char)data[offset];
		if (test == 3 || test == 1) { // different port and address: as an open NAT lets through
			replyFrom = secondaryServer;
			replyPort = (unsigned short)(serverPort + 1);
		} else if (test == 2) {
			replyFrom = secondaryServer;
		} else if (test != 0) {
			return;
		}
		w.U8(0x15);
		if (version == 1) w.U8(0);
		w.U16(version);
		w.Addr(mapped, mappedPort);
		if (version == 1) { w.U8(0); w.U8(0); }
		w.Addr(secondaryServer, serverPort);
		if (version == 1) { w.U8(0); w.U8(0); }
		LogNumber("datagram: NAT type discovery answered, request ", (u64)test);
	} else {
		return;
	}
	Deliver(from, replyFrom, replyPort, reply, w.n);
}

bool SameName(const char *a, const char *b)
{
	while (*a && *a == *b) ++a, ++b;
	return *a == *b;
}
} // namespace

// ---- names, for the enhanced bdPlatformSocket::getHostByName (P0004) ----
// The address, as stored (network order), or 0: no address.
T7_EXPORT unsigned int T7LocalResolve(const char *name)
{
	if (!name) return 0;
	if (SameName(name, "lsg.2705.dev.demonware.net") || SameName(name, "lsg.2710.prod.demonware.net"))
		return loopback; // the in-process lobby (P0005)
	static const char *const stun[4] = {"stun.us.demonware.net", "stun.eu.demonware.net", "stun.au.demonware.net",
	                                    "stun.jp.demonware.net"};
	for (const char *s : stun)
		if (SameName(name, s)) return primaryServer;
	return 0;
}

// ---- the datagram socket the enhanced bdPlatformSocket (P0004) uses ----
// Results are bdSocketStatusCode where they're not sizes: 1 success, -1 error, -2 would block, -4 address in use,
// -6 message too large, -10 invalid handle.

T7_EXPORT int T7LocalDatagramOpen()
{
	Lock();
	int handle = -1;
	for (auto &s : sockets) {
		if (s.used) continue;
		s.used = true;
		s.handle = handleBase + (nextHandle++ & 0xFFFF);
		s.address = 0;
		s.port = 0;
		s.head = s.count = 0;
		handle = (int)s.handle;
		break;
	}
	Unlock();
	if (handle == -1) Log("datagram: no free socket");
	return handle;
}

// Binds to any address or 127.0.0.1; port 0 picks an ephemeral one.
T7_EXPORT int T7LocalDatagramBind(int handle, unsigned int address, unsigned short port)
{
	Lock();
	Socket *s = Find(handle);
	int status = -10;
	if (s) {
		if (s->port || (address != 0 && address != loopback)) status = -1;
		else if (port && !PortFree(port)) status = -4;
		else if (!port && !BindEphemeral(*s)) status = -4;
		else {
			if (port) s->port = port;
			s->address = address;
			status = 1;
		}
	}
	Unlock();
	if (status == 1) LogNumber("datagram: bound port ", s->port);
	return status;
}

T7_EXPORT int T7LocalDatagramSendTo(int handle, unsigned int address, unsigned short port, const void *data,
                                    unsigned int size)
{
	Lock();
	Socket *s = Find(handle);
	int result = -10;
	if (s) {
		if (size > datagramMax) result = -6;
		else if (!s->port && !BindEphemeral(*s)) result = -1;
		else {
			result = (int)size;
			if (address == primaryServer || address == secondaryServer) {
				Serve(*s, address, port, (const u8 *)data, size);
			} else if (address == loopback) {
				Socket *to = Bound(port);
				if (to) Deliver(*to, loopback, s->port, (const u8 *)data, size);
			}
			// any other address: accepted and dropped; nothing leaves the process
		}
	}
	Unlock();
	return result;
}

T7_EXPORT int T7LocalDatagramReceiveFrom(int handle, unsigned int *address, unsigned short *port, void *data,
                                         unsigned int size)
{
	Lock();
	Socket *s = Find(handle);
	int result = -10;
	if (s) {
		if (!s->count) {
			result = -2;
		} else {
			Datagram &d = s->queue[s->head];
			if (d.size > size) {
				result = -6; // the datagram is discarded, as WSAEMSGSIZE leaves it
			} else {
				Copy(data, d.data, d.size);
				result = (int)d.size;
			}
			if (address) *address = d.from;
			if (port) *port = d.fromPort;
			s->head = (s->head + 1) % queueSlots;
			--s->count;
		}
	}
	Unlock();
	return result;
}

T7_EXPORT int T7LocalDatagramClose(int handle)
{
	Lock();
	Socket *s = Find(handle);
	if (s) s->used = false;
	Unlock();
	return s != nullptr;
}
