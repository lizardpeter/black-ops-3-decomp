// Host-side check of the local service's datagram network and discovery servers
// (enhanced/offline/demonware_datagram.cpp), built with the host compiler by tests/direct/demonware_datagram.py.
// The replies are read back the way the PS4 beta's bdIPDiscoveryPacketReply and bdNATTypeDiscoveryPacketReply
// deserialize them, and the NAT result is decided as bdNATTypeDiscoveryClient::handleResponse decides it.
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include "../../enhanced/offline/demonware_local.h"

namespace LocalDemonware
{
void Log(const char *, const char *, const char *) {}
void LogNumber(const char *, u64) {}
void Copy(void *d, const void *s, u32 n) { memcpy(d, s, n); }
} // namespace LocalDemonware

extern "C" {
unsigned int T7LocalResolve(const char *);
int T7LocalDatagramOpen();
int T7LocalDatagramBind(int, unsigned int, unsigned short);
int T7LocalDatagramSendTo(int, unsigned int, unsigned short, const void *, unsigned int);
int T7LocalDatagramReceiveFrom(int, unsigned int *, unsigned short *, void *, unsigned int);
int T7LocalDatagramClose(int);
}

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

static unsigned short U16(const unsigned char *p) { return (unsigned short)(p[0] | p[1] << 8); }
static unsigned int U32(const unsigned char *p) { unsigned int v; memcpy(&v, p, 4); return v; }

int main()
{
	const unsigned int lo = 0x0100007F, stun = T7LocalResolve("stun.us.demonware.net");
	CHECK(T7LocalResolve("lsg.2705.dev.demonware.net") == lo);
	CHECK(T7LocalResolve("lsg.2710.prod.demonware.net") == lo);
	CHECK(stun == 0x0200007F);
	for (const char *n : {"stun.eu.demonware.net", "stun.au.demonware.net", "stun.jp.demonware.net"})
		CHECK(T7LocalResolve(n) == stun);
	for (const char *n : {"auth3.dev.demonware.net", "stun.us.demonware.net.evil", "example.com", ""})
		CHECK(T7LocalResolve(n) == 0);
	CHECK(T7LocalResolve(nullptr) == 0);

	int a = T7LocalDatagramOpen(), b = T7LocalDatagramOpen();
	CHECK(a != -1 && b != -1 && a != b);
	CHECK(T7LocalDatagramBind(a, 0, 3074) == 1);
	CHECK(T7LocalDatagramBind(b, 0, 3074) == -4);        // in use
	CHECK(T7LocalDatagramBind(b, 0x0101A8C0, 0) == -1);   // not an address of this network
	CHECK(T7LocalDatagramBind(-1, 0, 1) == -10);
	unsigned char buf[1600];
	unsigned int from;
	unsigned short port;
	CHECK(T7LocalDatagramReceiveFrom(a, &from, &port, buf, sizeof buf) == -2);

	// loopback: b (bound on first send) to a
	CHECK(T7LocalDatagramSendTo(b, lo, 3074, "hello", 5) == 5);
	CHECK(T7LocalDatagramReceiveFrom(a, &from, &port, buf, sizeof buf) == 5 && !memcmp(buf, "hello", 5));
	CHECK(from == lo && port >= 49152);
	const unsigned short bPort = port;
	// anywhere else: accepted and dropped
	CHECK(T7LocalDatagramSendTo(a, 0x08080808, 53, "x", 1) == 1);
	CHECK(T7LocalDatagramSendTo(a, lo, 9, "x", 1) == 1);
	CHECK(T7LocalDatagramReceiveFrom(a, &from, &port, buf, sizeof buf) == -2);
	CHECK(T7LocalDatagramReceiveFrom(b, &from, &port, buf, sizeof buf) == -2);
	// too large, and a receive buffer too small (the datagram is discarded)
	CHECK(T7LocalDatagramSendTo(a, lo, bPort, buf, 1501) == -6);
	CHECK(T7LocalDatagramSendTo(a, lo, bPort, "abcdef", 6) == 6);
	CHECK(T7LocalDatagramReceiveFrom(b, &from, &port, buf, 3) == -6);
	CHECK(T7LocalDatagramReceiveFrom(b, &from, &port, buf, sizeof buf) == -2);

	// IP discovery, versions 2 and 3 (bdIPDiscoveryPacket: 0x1E, u16 version)
	for (unsigned short version : {2, 3}) {
		unsigned char req[3] = {0x1E, (unsigned char)version, 0};
		CHECK(T7LocalDatagramSendTo(a, stun, 3478, req, 3) == 3);
		int n = T7LocalDatagramReceiveFrom(a, &from, &port, buf, sizeof buf);
		CHECK(from == stun && port == 3478); // from the server it was sent to (the client checks)
		CHECK(n == (version == 3 ? 15 : 9));
		CHECK(buf[0] == 0x1F && U16(buf + 1) == version && U32(buf + 3) == lo && U16(buf + 7) == 3074);
		if (version == 3) CHECK((U32(buf + 9) ^ 0x2112A442u) == lo && (U16(buf + 13) ^ 0x2112) == 3074);
	}
	// version 1 layout: 0x1E, 0, u16 1
	{
		unsigned char req[4] = {0x1E, 0, 1, 0};
		CHECK(T7LocalDatagramSendTo(a, stun, 3478, req, 4) == 4);
		int n = T7LocalDatagramReceiveFrom(a, &from, &port, buf, sizeof buf);
		CHECK(n == 12 && buf[0] == 0x1F && buf[1] == 0 && U16(buf + 2) == 1 && U32(buf + 4) == lo);
	}

	// NAT type discovery (bdNATTypeDiscoveryPacket: 0x14, u16 2, s8 test), as handleResponse reads the replies
	unsigned char t1[4] = {0x14, 2, 0, 0};
	CHECK(T7LocalDatagramSendTo(a, stun, 3478, t1, 4) == 4);
	int n = T7LocalDatagramReceiveFrom(a, &from, &port, buf, sizeof buf);
	CHECK(n == 15 && buf[0] == 0x15 && U16(buf + 1) == 2 && U32(buf + 3) == lo && U16(buf + 7) == 3074);
	const unsigned int secondary = U32(buf + 9);
	const unsigned short secondaryPort = U16(buf + 13);
	CHECK(secondary != stun && secondary != 0);
	for (unsigned char test2 : {3, 1}) { // the Store build's request for test 2, and the beta's
		unsigned char t2[4] = {0x14, 2, 0, test2};
		CHECK(T7LocalDatagramSendTo(a, stun, 3478, t2, 4) == 4);
		n = T7LocalDatagramReceiveFrom(a, &from, &port, buf, sizeof buf);
		CHECK(n == 15 && buf[0] == 0x15);
		CHECK(from == secondary && port != secondaryPort); // "Reply for test 2. Open NAT (or no NAT)."
	}
	unsigned char bad[4] = {0x14, 2, 0, 7};
	CHECK(T7LocalDatagramSendTo(a, stun, 3478, bad, 4) == 4);
	CHECK(T7LocalDatagramReceiveFrom(a, &from, &port, buf, sizeof buf) == -2);
	unsigned char other[3] = {0x42, 2, 0};
	CHECK(T7LocalDatagramSendTo(a, stun, 3478, other, 3) == 3);
	CHECK(T7LocalDatagramReceiveFrom(a, &from, &port, buf, sizeof buf) == -2);

	CHECK(T7LocalDatagramClose(a) == 1 && T7LocalDatagramClose(a) == 0);
	CHECK(T7LocalDatagramReceiveFrom(a, &from, &port, buf, sizeof buf) == -10);
	int c = T7LocalDatagramOpen();
	CHECK(T7LocalDatagramBind(c, lo, 3074) == 1); // the port is free again
	printf(failures ? "FAILED\n" : "PASS: local datagram network and discovery servers\n");
	return failures != 0;
}
