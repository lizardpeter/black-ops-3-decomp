"""P0032: the development fastfile key server is never asked.

DB_PollDevKeyServer (14149E870) is called in every state DB_GetZoneKey can leave it in (0 before a request, 1 while
waiting, 2 and 3 after). The enhanced copy must end in "failed" (3), write nothing else, and never reach Winsock or the clock it times its retries with.
"""
WS2 = ["ws2_32.dll!" + n for n in ("WSAStartup", "socket", "ioctlsocket", "sendto", "recvfrom", "WSAGetLastError",
                                   "htons", "inet_addr", "closesocket", "WSACleanup")]
REACHABLE = WS2 + ["kernel32.dll!GetTickCount", "kernel32.dll!Sleep"]
POLL = "?DB_PollDevKeyServer@@YAXXZ"
STATE = 0x14F3AE4B8


def forbid(mu):
    raise AssertionError("the offline key request reached Winsock or its retry clock")


def test_request_fails_without_network(env):
    assert env.original("s_devKeyState") == STATE
    # every import the original request uses
    used = WS2[:8] + ["kernel32.dll!GetTickCount"]
    assert all(env.machine.import_stub(n) for n in used), [n for n in used if not env.machine.import_stub(n)]
    reachable = [n for n in REACHABLE if env.machine.import_stub(n)]
    for before in (0, 1, 2, 3):
        value, _, writes, observed = env.call(POLL, [], setup=lambda w, v=before: w.u32(STATE, v),
                                              fakes={n: forbid for n in reachable},
                                              observe={n: "" for n in reachable})
        assert not isinstance(value, str), value
        assert not observed, observed
        after = bytes(writes.get(STATE + i, bytes([[before, 0, 0, 0][i]]))[0] for i in range(4))
        assert int.from_bytes(after, "little") == 3, (before, after)
        assert set(writes) <= set(range(STATE & ~7, (STATE & ~7) + 8)), sorted(writes)
