"""P0004 with the local Demonware service: UDP sockets are its in-process datagram sockets, names are its answers.

winhttp.dll and its T7LocalResolve / T7LocalDatagram* exports are faked (GetModuleHandleA, GetProcAddress); each
export is a fake at a stand-in address that records its arguments and returns a chosen result. Checked:
- create opens a service socket (IPv4 only; IPv6 fails as without the service); bind, sendTo, receiveFrom and close
  pass the handle, address (as stored), port, buffer and size through and return the service's result;
- receiveFrom writes the sender's address and port only when a datagram arrived; the statistics count only datagrams
  that moved;
- getHostByName gives the service's address (one) or nothing, never writing past the first entry;
- Winsock and the Demonware log are never reached; handle -1 never reaches the service.
The service itself (the loopback network and the discovery servers) is tests/direct/demonware_datagram.py.
"""
import struct

from test_bdHTTPWorkerWinHTTP import arg
from test_bdPlatformSocket_offline import WS2, forbid
import test_bdPlatformSocket as udp

MODULE = "kernel32.dll!GetModuleHandleA"
PROC = "kernel32.dll!GetProcAddress"
WINHTTP = 0x7FFA_0000_0000
EXPORTS = ["T7LocalResolve", "T7LocalDatagramOpen", "T7LocalDatagramBind", "T7LocalDatagramSendTo",
           "T7LocalDatagramReceiveFrom", "T7LocalDatagramClose"]
# Stand-in addresses for the exports: original functions nothing here calls, hooked by the fakes.
STAND_INS = [0x142D0C0C0, 0x142D0C1A0, 0x142D0CCA0, 0x142D0D900, 0x142D0DA30, 0x142D0DA40]
COUNTS = [1, 0, 3, 5, 5, 1]
HANDLE = 0x7D200003


def service(results, seen, present=True, receive=None):
    def get_module(mu):
        name = bytes(mu.mem_read(arg(mu, 0), 16)).split(b"\0")[0]
        return WINHTTP if present and name.lower() == b"winhttp.dll" else 0

    def get_proc(mu):
        name = bytes(mu.mem_read(arg(mu, 1), 32)).split(b"\0")[0].decode()
        return STAND_INS[EXPORTS.index(name)] if arg(mu, 0) == WINHTTP and name in EXPORTS else 0

    def export(name, count):
        def fn(mu):
            args = [arg(mu, i) for i in range(count)]
            if name == "T7LocalResolve":
                args = [bytes(mu.mem_read(args[0], 64)).split(b"\0")[0]]
            if name == "T7LocalDatagramReceiveFrom" and receive:
                address, port, data = receive
                mu.mem_write(args[1], struct.pack("<I", address))
                mu.mem_write(args[2], struct.pack("<H", port))
                mu.mem_write(args[3], data)
            seen.append((name, *[a if isinstance(a, bytes) else a & 0xFFFFFFFF for a in args]))
            return results.get(name, 0) & 0xFFFFFFFFFFFFFFFF
        return fn

    fakes = {MODULE: get_module, PROC: get_proc, udp.LOG: forbid, **{name: forbid for name in WS2}}
    fakes.update({va: export(name, n) for va, name, n in zip(STAND_INS, EXPORTS, COUNTS)})
    return fakes


def cache(env):
    """The enhanced code's remembered exports (Network()'s static, six pointers): written whenever it is found."""
    try:
        env.data("?network@?1??Network@")  # loads the link map (not found by that name)
    except StopIteration:
        pass
    va = next(v for sym, v in env._map.items() if sym.startswith("?network@?1??Network@"))
    return range(va, va + 6 * 8)


def call(env, symbol, args, results=None, present=True, ret="int", receive=None):
    seen = []
    value, buffers, writes, _ = env.call(symbol, args, ret=ret, fakes=service(results or {}, seen, present, receive))
    remembered = cache(env)
    return value, buffers, {va: b for va, b in writes.items() if va not in remembered}, seen


def addr(ip, family=2):
    return struct.pack("<I", ip) + bytes(0x80 - 4) + struct.pack("<H", family) + bytes(2)


def test_names_are_the_services(env):
    for name, present, answer, want in ((b"stun.us.demonware.net", True, 0x0200007F, 1),
                                        (b"lsg.2705.dev.demonware.net", True, 0x0100007F, 1),
                                        (b"example.com", True, 0, 0), (b"stun.us.demonware.net", False, 0x0200007F, 0)):
        out = b"\xcc" * (0x84 * 2)
        value, buffers, writes, seen = call(env, udp.HOST, [name + b"\0", out, 2, -1],
                                            {"T7LocalResolve": answer}, present)
        assert value == want and not writes, (name, value, writes)
        assert seen == ([("T7LocalResolve", name)] if present else []), seen
        resolved = struct.unpack_from("<I", buffers[1])[0]
        assert buffers[1] == (struct.pack("<I", answer) + out[4:] if want else out), (name, buffers[1][:8])
    value, _, _, seen = call(env, udp.HOST, [b"stun.us.demonware.net\0", b"\xcc" * 0x84, 0, -1], {"T7LocalResolve": 1})
    assert value == 0 and not seen


def test_sockets_are_the_services(env):
    value, _, _, seen = call(env, udp.CREATE3, [2, 0, 1], {"T7LocalDatagramOpen": HANDLE})
    assert value == HANDLE and seen == [("T7LocalDatagramOpen",)], (value, seen)
    value, _, _, seen = call(env, udp.CREATE2, [0, 0], {"T7LocalDatagramOpen": HANDLE})
    assert value == HANDLE and seen == [("T7LocalDatagramOpen",)], (value, seen)
    value, _, _, seen = call(env, udp.CREATE3, [23, 0, 0], {"T7LocalDatagramOpen": HANDLE})
    assert value == -1 and not seen
    h = struct.pack("<i", HANDLE)
    value, _, _, seen = call(env, udp.BIND, [h, addr(0), 3074], {"T7LocalDatagramBind": 1})
    assert value == 1 and seen == [("T7LocalDatagramBind", HANDLE, 0, 3074)], (value, seen)
    value, _, _, seen = call(env, udp.BIND, [h, addr(0, 23), 3074], {"T7LocalDatagramBind": 1})
    assert value == -1 and not seen
    value, _, writes, seen = call(env, udp.SEND, [HANDLE, addr(0x0200007F), 3478, b"\x1e\x02\x00", 3],
                                  {"T7LocalDatagramSendTo": 3})
    assert value == 3 and seen[0][:4] == ("T7LocalDatagramSendTo", HANDLE, 0x0200007F, 3478) and seen[0][5] == 3
    assert writes, "the statistics count a sent datagram"
    value, _, writes, seen = call(env, udp.SEND, [HANDLE, addr(1), 1, b"x", 1], {"T7LocalDatagramSendTo": -6})
    assert value == -6 and not writes, (value, writes)


def test_receive(env):
    value, buffers, writes, seen = call(env, udp.RECV, [HANDLE, addr(0x55555555), b"\xcc\xcc", b"\xcc" * 16, 16],
                                        {"T7LocalDatagramReceiveFrom": -2})
    assert value == -2 and not writes and buffers[0] == addr(0x55555555) and buffers[1] == b"\xcc\xcc"
    assert seen[0][0] == "T7LocalDatagramReceiveFrom" and seen[0][1] == HANDLE and seen[0][5] == 16, seen
    value, buffers, writes, seen = call(env, udp.RECV, [HANDLE, addr(0x55555555), b"\xcc\xcc", b"\xcc" * 16, 16],
                                        {"T7LocalDatagramReceiveFrom": 4}, receive=(0x0300007F, 3479, b"\x15\x02\x00\x7f"))
    assert value == 4 and writes, (value, writes)
    assert struct.unpack_from("<I", buffers[0])[0] == 0x0300007F and buffers[0][4:] == addr(0x55555555)[4:]
    assert buffers[1] == struct.pack("<H", 3479) and buffers[2][:4] == b"\x15\x02\x00\x7f"


def test_close_and_invalid_handle(env):
    value, buffers, _, seen = call(env, udp.CLOSE, [struct.pack("<i", HANDLE)], {"T7LocalDatagramClose": 1}, ret="char")
    assert value == 1 and buffers[0] == b"\xff\xff\xff\xff" and seen == [("T7LocalDatagramClose", HANDLE)]
    value, buffers, _, seen = call(env, udp.CLOSE, [struct.pack("<i", -1)], ret="char")
    assert value == 1 and not seen
    for symbol, args in ((udp.SEND, [-1, addr(1), 1, b"x", 1]), (udp.RECV, [-1, addr(1), bytes(2), bytes(1), 1]),
                         (udp.BIND, [struct.pack("<i", -1), addr(0), 1])):
        value, _, writes, seen = call(env, symbol, args)
        assert value == -10 and not seen and not writes, (symbol, value, seen)
