"""P0004 and P0005 with the local Demonware service: the lobby goes to it in process, nothing else changes.

winhttp.dll and its T7LocalLobby* exports are faked (GetModuleHandleA, GetProcAddress); each export is a fake at a
stand-in address that records its arguments. Checked:
- getHostByName resolves exactly the two LSG host names to 127.0.0.1 (one address), only with the service; every
  other name, and every name without the service, finds nothing; Winsock is never called;
- bdPlatformStreamSocket: create opens a service stream (IPv4 only); connect hands it the address and port as given;
  send and receive pass the handle, buffer and size through and return the service's result; isWritable and checkSocketException follow the service's state; close
  releases the handle there and never calls closesocket; handle -1 never reaches the service.
"""
import struct

from test_bdHTTPWorkerWinHTTP import arg
from test_bdPlatformSocket_offline import WS2, forbid
import test_bdPlatformSocket as udp
import test_bdPlatformStreamSocket as tcp

MODULE = "kernel32.dll!GetModuleHandleA"
PROC = "kernel32.dll!GetProcAddress"
WINHTTP = 0x7FFA_0000_0000
EXPORTS = ["T7LocalLobbyOpen", "T7LocalLobbyConnect", "T7LocalLobbySend", "T7LocalLobbyReceive", "T7LocalLobbyState",
           "T7LocalLobbyClose"]
# Stand-in addresses for the exports: original functions nothing here calls, hooked by the fakes.
STAND_INS = [0x142D0C0C0, 0x142D0C1A0, 0x142D0CCA0, 0x142D0D900, 0x142D0DA30, 0x142D0DA40]
WS2_ALL = WS2 + ["ws2_32.dll!" + n for n in ("connect", "send", "recv", "select", "__WSAFDIsSet")]


def service(results, seen, present=True):
    def get_module(mu):
        name = bytes(mu.mem_read(arg(mu, 0), 16)).split(b"\0")[0]
        return WINHTTP if present and name.lower() == b"winhttp.dll" else 0

    def get_proc(mu):
        name = bytes(mu.mem_read(arg(mu, 1), 32)).split(b"\0")[0].decode()
        return STAND_INS[EXPORTS.index(name)] if arg(mu, 0) == WINHTTP and name in EXPORTS else 0

    def export(name, count):
        def fn(mu):
            seen.append((name, *[arg(mu, i) & 0xFFFFFFFF for i in range(count)]))
            return results.get(name, 0) & 0xFFFFFFFFFFFFFFFF
        return fn

    counts = [0, 3, 3, 3, 1, 1]
    fakes = {MODULE: get_module, PROC: get_proc, **{name: forbid for name in WS2_ALL}}
    fakes.update({va: export(name, n) for va, name, n in zip(STAND_INS, EXPORTS, counts)})
    return fakes


def call(env, symbol, args, results=None, present=True, ret="int"):
    seen = []
    value, buffers, writes, _ = env.call(symbol, args, ret=ret, fakes=service(results or {}, seen, present))
    return value, buffers, writes, seen


def addr(ip):
    return struct.pack("<I", ip) + bytes(0x80 - 4) + struct.pack("<H", 2) + bytes(6)


def test_lobby_hosts_resolve_to_the_service(env):
    for name, present, want in ((b"lsg.2705.dev.demonware.net", True, 1), (b"lsg.2710.prod.demonware.net", True, 1),
                                (b"lsg.2705.dev.demonware.net", False, 0), (b"auth3.dev.demonware.net", True, 0),
                                (b"lsg.2705.dev.demonware.net.evil", True, 0), (b"example.com", True, 0)):
        out = bytes(0x88 * 2)
        value, buffers, writes, _ = call(env, udp.HOST, [name + b"\0", out, 2, -1], present=present)
        assert value == want and not writes, (name, value, writes)
        resolved = struct.unpack_from("<I", buffers[1])[0]
        assert resolved == (0x0100007F if want else 0) and buffers[1][4:] == out[4:], (name, buffers[1][:8])


def test_streams_go_to_the_service(env):
    handle = 0x7D100005
    value, _, _, seen = call(env, tcp.CREATE1, [1], {"T7LocalLobbyOpen": handle})
    assert value == handle and seen == [("T7LocalLobbyOpen",)], (value, seen)
    value, _, _, seen = call(env, tcp.CREATE2, [23, 0], {"T7LocalLobbyOpen": handle})
    assert value == -1 and seen == [], (value, seen)  # IPv6: no stream
    value, _, _, seen = call(env, tcp.CONNECT, [handle, addr(0x0100007F), 3074], {"T7LocalLobbyConnect": 1})
    assert value == 1 and seen == [("T7LocalLobbyConnect", handle, 0x0100007F, 3074)], (value, seen)
    value, _, _, seen = call(env, tcp.SEND, [handle, b"hello", 5], {"T7LocalLobbySend": 5})
    assert value == 5 and seen[0][0] == "T7LocalLobbySend" and seen[0][1] == handle and seen[0][3] == 5, seen
    value, _, _, seen = call(env, tcp.RECEIVE, [handle, bytes(16), 16], {"T7LocalLobbyReceive": -2})
    assert value == -2 and seen[0][0] == "T7LocalLobbyReceive", (value, seen)
    for state, writable, exception, status in ((1, 1, 0, 1), (0, 0, 0, -11), (-1, 0, 1, -5)):
        assert call(env, tcp.WRITABLE1, [handle], {"T7LocalLobbyState": state}, ret="char")[0] == writable
        value, buffers, _, _ = call(env, tcp.WRITABLE2, [handle, bytes(4)], {"T7LocalLobbyState": state}, ret="char")
        assert value == writable and struct.unpack("<i", buffers[0])[0] == status, (state, value, buffers)
        assert call(env, tcp.CHECK, [handle], {"T7LocalLobbyState": state}, ret="char")[0] == exception
    value, _, _, seen = call(env, tcp.CLOSE, [handle], ret="char")
    assert value == 1 and seen == [("T7LocalLobbyClose", handle)], (value, seen)


def test_invalid_handle_never_reaches_the_service(env):
    for symbol, args in ((tcp.SEND, [-1, b"x", 1]), (tcp.RECEIVE, [-1, bytes(1), 1])):
        value, _, writes, seen = call(env, symbol, args)
        assert value == -10 and not seen and not writes, (symbol, value, seen)
    assert call(env, tcp.CLOSE, [-1], ret="char")[3] == []
    assert call(env, tcp.CONNECT, [-1, addr(0x0100007F), 3074])[0] == -1
