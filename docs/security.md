# Security

Security findings in the original, with what the enhanced build should do about them. Each has a row in
`records/bugs.tsv`; this file holds the longer write-up. Public CVEs and the fixes community clients apply go here
too, once confirmed against the reconstruction.

## Status at a glance

Every fix below is in the enhanced build only; the original exe is never changed. Each one was made the same way:
the original function reconstructed and verified against the exe first (`tests/differential/`), then the enhanced
version tested against it (`tests/enhanced/`), with the original's behaviour kept in the test as the attack, so a
test fails if the attack stops reproducing. All of it is verified in the emulator; none of it has been run in a live
match yet (the game reaches the online main menu; no map has loaded, docs/content.md).

| Patch | Bug | What it stops | Who could do it |
|---|---|---|---|
| P0008 | B0004 | the Havok debugger listening on TCP 25001 | anyone who can reach the port |
| P0035–P0040 | B0077–B0084 | lobby messages writing past their tables (join party, lists, heartbeat, info response, lobby state, votes) | anyone in the lobby |
| P0041 | B0085 | instant messages running console commands | anyone who can send an instant message |
| P0042, P0043 | B0086, B0087 | non-host players ending the match; out-of-range menu numbers crashing the host | any connected player |
| P0044 | B0088 | join messages pulling a player into a session of the sender's choosing | anyone who can send an instant message |
| P0045 | B0091 | someone else answering a player's lobby info probe | anyone who can send an instant message |
| P0046 | B0092 | long lobby instant messages being parsed past their copy | anyone who can send an instant message |
| P0047 | B0093 | a host's mod name loading files from outside `mods/` | a lobby host |
| P0048 | B0095 | a burst of UDP packets overrunning a stack buffer (crash) | anyone who can reach the game's port |
| P0049 | B0089 | spoofed stats commands dropping a player and taking over part of their connection | anyone who can reach the client's port |
| P0050 | B0096 | an empty message size crashing the receiver | a host (its clients) or a client (its host) |
| P0066 | B0097 | a server message's compressed length reading past the message buffer (up to 32 KB) | a server (its clients) |
| P0067 | B0090 | a completed stats transfer decompressing past its 0x25800-byte copy | a connected client sending `stats` |
| P0068 | B0098 | a game-state item list writing past its 32-entry per-client table and entries | a host (its clients) |
| P0072, P0075 | B0094 | unsolicited LAN server-list replies accepted outside a refresh, and one sender filling the list (window and per-sender bound, no wire nonce) | a LAN peer |
| P0078 | B0136 | a "BO3-UGC " model file whose counts and sizes don't match its length read past its end; both renderers check it | a file someone hands the player |
| P0079 | B0137 | a wider JPEG written past an image slot used before for a smaller one; both renderers decode into memory of its own size | whoever makes the thumbnail |

Also in the enhanced build: official-server traffic cut (P0004, P0005), bounded string handling in reconstructed
code (P0024, P0026), no-key socket binds kept on localhost (P0027), authenticated peer replay state kept (P0028).

**Open** (recorded in `records/bugs.tsv`, planned):

| Bug | What | Priority |
|---|---|---|

**Audited, no finding (no enhanced change needed):** `callvote`/`vote`, the one client command that builds an engine
command string, validates and bounds its input (T7-S07). The reliable server-command channel a host uses to send
commands to a client is bounded on receive and, on dispatch, routes to a fixed set of typed cgame handlers with no
`Cbuf_AddText`, so a host cannot run an arbitrary console command on a client (T7-S16/T7-S11 command path). See
`docs/t7-security-audit.md`.

**Not yet audited:** the non-string client commands the host accepts (rest of T7-S07, numeric/no-argument, lower
risk); the typed cgame server-command handlers' own bounds (`DDL_Lookup_MoveToName`, `dwConsumePlayerInventoryItems`,
`LiveStats_*`, `Com_DecodeYEnc`) and the snapshot/configstring parser `CL_ParseSnapshot` (rest of T7-S16); host-sent
script and Lua state (rest of T7-S11); defensive string/index handling (T7-S12); and peer identity (T7-S13: options written up in
`docs/peer-identity.md`, decision deferred). `docs/t7-security-audit.md` has the item-by-item table.

## B0004: Havok Visual Debugger server on TCP 25001 (fixed in the enhanced build: P0008)

The Store build runs Havok's Visual Debugger (VDB) server in retail. While a level's navigation volumes load
(141EBE450, the `%s_navvolume` loader), 141EBC350 creates Havok AI's debug object and the visual debugger (142AE2510,
"VDB Server instance has been created") and calls `hkVisualDebugger::serve(25001)` (142AE2740). serve gets a socket
from `hkSocket::s_create` (hkBsdSocket, `System\Io\Platform\Bsd\hkBsdSocket.cpp`), whose `listen` (142A43730) binds
**INADDR_ANY** on port 25001 and listens with a backlog of 2; the debugger then polls for and accepts clients every
frame (142A438F0 accept). So for the rest of the session the game client listens on every interface for Havok's VDB
protocol, a debug stream format never designed for untrusted peers. Whether anything reaches it depends on the
machine's firewall.

This has not been observed in a running game yet (the offline run has not reached a level), but nothing on the path
checks a dvar or build flag: 141EBE450 calls 141EBC350 unconditionally, and 141EBC350 only checks that it has not run
before.

The enhanced build's `serve` does nothing (P0008), so no socket is ever created; the visual debugger object is still
made, and its per-frame step finds no server. `serve`'s faithful version matches the original
(tests/differential/test_hkVisualDebugger.py).

## T7 Patch reference audit and enhanced-build implementation status (2026-11-12)

**References:** [T7Patch-src by Scroptss](https://github.com/Scroptss/T7Patch-src)
(`Protection.cpp` and `Hooks.cpp`), and T7 Patch release notes. These
protections target its *Steam* client. Our target is the Store build; upstream
Steam function addresses are not interchangeable with Store addresses.

| T7 Patch or local issue | What is supported by the reference | BO3 enhanced status |
|---|---|---|
| Crafted Steam P2P instant messages | `ReadP2PPacket` rejects selected message kinds, including join and cbuf classes | **Unresolved in game engine.** No Steam P2P API in the Store-targeted direct path; full native lobby/instant-message dispatcher still needs matching and an effective hook. |
| Join-party count overflow | `MSG_JoinParty_Package_Inspect` checks for more than 18 members and inconsistent list length | **Fixed in enhanced P0035 (B0077):** the Store `Msg_JoinParty::Package` (141FDCD50) is reconstructed and verified; the enhanced copy rejects a count outside 0..18 before any member is stored, and the loader redirects the exe's function to it. See below. |
| Lobby-state and heartbeat list overflow | `MSG_LobbyState_Package_Inspect` validates client lists (18 bound); `MSG_HostHeartbeat_Inspect` validates nominee list length (18 bound) | **Heartbeat fixed in enhanced P0037 (B0079)**; lobby state still to do. |
| Malformed lobby info responses | `MSG_InfoResponseSafe` bounds nested lobby arrays and fields | **Unresolved**, require bounded parsing of all nested data. |
| Unauthorized invites, info probes and remote command-buffer traffic | T7 Patch exposes friends-only, network-password, and packet-type guards | **Partial.** Experimental BO3 direct UDP is localhost-only without a key, and now supports independently authenticated v3 framing. Original game's peer message handlers are **not** verified safe. |
| Malicious network packets on custom UDP | T7 Patch restricts hostile P2P traffic | **New enhanced direct module protection:** `enhanced/direct/transport.cpp` limits payloads to 1262 bytes and 64 datagrams per polling pass; requires magic/version/exact length, selected-peer checks, and per-peer 64-sequence replay windows for 128-bit shared-key SipHash v3 with role-separated tags. No key = loopback-only v1. Tested in `tests/direct/transport.py`. |
| Unnecessary external listeners | Store retail Havok VDB listens on TCP 25001 | **Fixed in enhanced P0008:** `hkVisualDebugger::serve` opens no socket. |
| Vendor network and crash-report egress | Demonware, Xbox HTTP/WebSocket, analytics and uploaders | **Already partly guarded:** P0001/P0003–P0007. Additional offline import mapping now blocks `recv`, `recvfrom`, `WSARecv*`, socket binding, accepting, listening, polling, and related operations; guards reverse DNS and indirect OS loader names. Regression: `tests/security/offline_boundary.py`. |

### Explicit security boundaries

1. The **faithful** `src/` reconstruction is unchanged.
2. `enhanced/direct/transport.cpp` is a **custom, experimental** direct
   transport. It is not yet wired into every original engine networking path.
3. The **offline package** (`tools/offline/package.py`) denies both inbound
   and outbound socket operations at import boundaries. It is a contained
   diagnostic configuration, not proof that every enhanced native game path is
   completely isolated. `--enhanced` source reconstruction and the standalone
   offline DLL currently have different integration/packaging paths.
4. Shared-key v3 authentication is **not encryption**, individual peer
   authentication, a fresh session handshake, or remote-content validation;
   all keyholders can impersonate one another. Replay state is per socket
   lifetime. Key exposure via process command lines should be avoided.
5. T7 Patch RCE mitigation completeness cannot be inferred from its public
   version/release notes. None of the unreconstructed native Store lobby
   decoders is labelled 'fixed' until directly tested with malformed packets.

### Next security implementation gates

Identify and annotate the Store equivalents of `LobbyMsgRW_Package*`,
`MSG_JoinParty`, `MSG_LobbyState`, `MSG_HostHeartbeat`, and
`MSG_InfoResponse`; retain original secure content/fastfile checks;
reconstruct the parser/dispatch entrypoints in `src/` before adding
bounded, fail-closed `enhanced/` replacements. Add negative corpus tests
for out-of-range counts, truncated nested arrays, oversized strings and
untrusted remote command-buffer message types. Finish native process ingress
and egress verification separately from static tests.

## Community T7 protection inventory (reviewed 2026-11-12)

Sources: [T7Patch](https://github.com/shiversoftdev/t7patch),
[Scroptss T7Patch-src](https://github.com/Scroptss/T7Patch-src) (the
September 2026 compatibility fork), and
[BO3Enhanced security.cpp](https://github.com/shiversoftdev/BO3Enhanced/blob/master/security.cpp).
These projects target **different executable revisions and transport paths**.
Steam offsets and Steam P2P message layouts MUST NOT be copied into the
Microsoft Store build without independent matching. Their patches are
evidence of bug classes, not proof that a Store-build function is vulnerable.
This is a defensive audit ledger; no exploit payloads belong in this repo.

| Area | Publicly documented mitigation | Store enhanced status | Acceptance gate |
|---|---|---|---|
| Incoming Steam P2P instant messages | Reject unsafe join and remote command-buffer message types (101, 102, 109) before dispatch; control info requests | **Not mapped**: Store uses its own game/SDK transports, not Steam's vtable | Find Store-equivalent ingress, prove per-type parser boundary and fail-closed tests |
| Lobby messages and relay | Verify message type, source, lengths, nesting, and sender/session membership; T7Patch includes CL_HandleRelayPacket crash report | **Not mapped** | Reconstruct and fuzz Store lobby/relay parser with malformed and truncated messages |
| Peer admission | T7Patch optional network password and friends-only restrictions | **Not implemented for live Store engine UDP** | Adopt a cryptographic session MAC + replay protection; do not mistake checksum-XOR for authentication |
| Unsolicited OOB commands | Restrict info, join, chat and command-buffer-like messages by source/state; never accept arbitrary remote command text | **Not mapped** | Authenticated source, strict message allow-list, safe command tests |
| Identity and name spoofing | Check claimed XUID against actual admitted sender; bounded names | **Not mapped** | Verify per-session binding and bounded string handling |
| Lobby packet parsing | Field count/string/array/size/offset checks against declared message capacity | **Mapped:** the seven Package functions with packet-driven lists are listed under "Lobby message parsers" below; JoinParty fixed (P0035) | Negative/malformed/oversize corpus plus sanitizers |
| Loading scripts and mods | Restrict native DLL loading and unsafe script APIs for untrusted content | **Partially bounded by the isolated offline package**, not a complete VM sandbox | Verify Lua/HKS loader paths, signed content policy and hostile-script tests |
| Background debugger server | Never expose Havok Visual Debugger TCP listener | **Fixed in reconstructed enhanced function P0008** | Existing enhanced tests verify serve() does not listen |
| Demonware and Xbox egress | Disable unintended socket/DNS/HTTP/telemetry endpoints | **Reconstructed enhanced boundaries P0003–P0008; separate offline package redirects original IAT** | Existing offline tests and package manifest audits |
| Engine UDP ingress | Receive/parsing of local/peer game packets | **Still original and not secured by the above Demonware guards** | Establish an integrated pre-parser ingress gate before any live networking |

### Security release policy

- The **faithful** build remains an analysis artifact, never a safe multiplayer client.
- The **enhanced reconstruction DLL** and the **network-disabled offline package**
  are distinct: compiling an override does **not** redirect the retail EXE to it.
  The offline package denies network traffic, including LAN; this is strong
  containment but cannot be treated as an implemented multiplayer security patch.
- **Do not call the enhanced BO3 build safe for untrusted live multiplayer** until
  a specific Store-build inbound entrypoint is mapped, integrated into the native
  package, and tested with the full hostile-input corpus. The first priority is
  source-bound connection admission, then bounded lobby/relay parsing.
- Reuse the **design intent**, not the GPL project's code or offsets, unless the
  licensing and target-binary implications are explicitly reviewed.
- A 16-bit password-dependent checksum (as used in some community patch paths)
  is not a substitute for message authentication. Do not port it as an
  authenticated peer protocol.

### Sources and limitations

T7Patch's own README reports that it addresses RCE vulnerabilities and warns that
unpatched multiplayer remains dangerous. BO3Enhanced's README states that
some remote crashes remain even where easy RCEs are mitigated. Individual
underlying bugs are not all assigned public CVEs, and not all implementation
details can be transferred between Steam and Store binaries. A version-specific
patch without a verified Store ingress integration is **planned**, not fixed.

## T7 Patch parity audit

The Steam BO3 T7 Patch protection classes are inventoried item by item in
[docs/t7-security-audit.md](t7-security-audit.md), with each one's state on the Store build. The remote-packet
classes the T7 Patch covers are fixed in the enhanced build where they exist on the Store build (the table at the top
of this doc): the lobby message parsers (T7-S02 to T7-S05), remote commands and menu responses (T7-S01, T7-S07's
menu part), info probes (T7-S08), mod names (T7-S11's mod part) and the packet burst (T7-S16's receive path). T7-S09
and T7-S10 don't apply to the Store build.

Still open: the rest of T7-S07 (the other client commands a host accepts), host-sent script and Lua state (rest of
T7-S11), defensive string and index handling (T7-S12), peer identity (T7-S13, a design decision) and the remaining
parsers of received data (rest of T7-S16). Every fix is verified in the emulator only. Until the open items are done
and the fixes have run in a live match, don't play with untrusted peers.

**2026-11-12 direct-wire hardening:** v3 authenticates the sender role in
addition to packet bytes, so a captured client datagram cannot be replayed as
a server datagram (or vice versa). Keyed v2 is rejected outright; v1 remains
loopback-only and no-key. Tests verify reflection, tampering, replay, and
downgrade refusal. This is not a per-session handshake or a claim that native
Store lobby parsers have been hardened.

## B0001: bounded string concatenation in reconstructed enhanced code (P0024)

The original Store utility at 1423B4B30 scans the entire destination without
checking the caller-provided capacity, then subtracts the (possibly larger)
length from `size_t destsize`. An unterminated or overlong destination can
therefore turn a short copy into an out-of-bounds write. The enhanced
`I_strcat` override in `enhanced/universal/q_shared.cpp` now scans only
within the declared capacity, restores a terminator at its last byte when
necessary, and limits any append to the remaining space. The original
`src/universal/q_shared.cpp` remains faithful.

`tests/security/strcat_bounds.py` compiles the actual enhanced replacement
with ASan/UBSan and checks 22,750 capacity/source-length permutations, plus
null and zero-capacity cases, including guard bytes around the destination.
It runs in CI without requiring copyrighted game assets.

**Integration boundary:** This protects calls made through the rebuilt
enhanced DLL. The canonical BO3 package deliberately includes a
byte-identical Store executable and has no verified detour from the native
`I_strcat` at 1423B4B30 to the enhanced override. Thus native Store
callsites remain vulnerable if their inputs can trigger B0001; no RCE
mitigation claim follows from P0024 alone. Complete a matched Store-native
redirect and hostile-input integration tests before marking it native-fixed.

## B0002: bounded wildcard comparisons (P0026)

The faithful Store `I_stricmpwild` at 1423B4960 recursively retries each
`*` from every remaining text position, allowing pathological wildcard
patterns to consume exponential CPU time and stack. The reconstructed
enhanced override replaces this with an iterative matcher. Inputs are limited
to 4095 bytes and each match to 262144 iterations; exhausting a limit returns
non-match. It also refuses null inputs and never lets `?` consume past the
terminator. It preserves normal wildcard match/nonmatch outcomes, not the
original's signed ordering of nonmatches.

The same sanitizer CI corpus used for B0001 runs 6000 independent oracle
comparisons and a pathological repeated-star example. As for P0024, the
canonical native Store executable is unmodified and **does not dispatch its
existing calls to the enhanced DLL's override**; this is not yet a native
security patch or a claim of T7 Patch parity.

## P0027: no-key socket binds constrained to localhost

The experimental direct UDP module previously dropped non-loopback datagrams
in its receive parser but could still bind `INADDR_ANY` without a network
key. P0027 constrains the actual socket: `0.0.0.0` silently binds
`127.0.0.1` for unkeyed v1, and explicit non-loopback bind addresses
fail closed. Only authenticated-key v3 may bind a public interface. The
portable transport regression sends valid local-only v1 traffic to both
`127.0.0.1` and `127.0.0.2` and ensures only the first is delivered.

**Scope:** this is protection for the enhanced local GDK/direct transport;
the original Store executable's other networking entrypoints are not yet
routed through it. It must not be presented as protection against the
unmapped native T7 lobby and instant-message RCE vulnerabilities.

## P0028: preserve authenticated peer replay state on re-selection

`T7DirectSelectPeer` used to reset `clientReplay` unconditionally after
every successful peer choice. This permitted a captured, valid v3 datagram
to pass replay admission twice if the user selected the same endpoint
between deliveries. The enhanced custom transport now retains a separate
replay-associated endpoint so repeat selections and invalid-then-repeat
selections do not clear its replay bitmap. Selecting a genuinely different
endpoint resets the window.

`tests/direct/reselect_replay.py` constructs and signs actual directional
v3 packets and sends them over local UDP to check positive delivery,
duplicate rejection and peer selection transitions. The test runs in the
portable direct suite. It does **not** establish native T7 engine
packet-hook coverage, or defend key reuse across socket close/reopen;
a per-session handshake is still required.

## Lobby message parsers

Every lobby message is read by its own `Package` function, which both writes and reads it through the
`LobbyMsgRW_Package*` field helpers (include/lobby/lobby_msg.h has the wire format). The fields are fixed-size, so
the danger is in lists: a list is read element by element for as long as the packet says another element follows
(`LobbyMsgRW_PackageElement`, 141FF9C20), into a fixed array in the message. Seven Store functions read lists
(every caller of 141FF9C20). Since P0036 a broken list ends in every one of them (B0078, below):

| Function | List | Bound in the original | Status |
|---|---|---|---|
| `Msg_JoinParty::Package` 141FDCD50 | members[18] | the packet's own member count | **Fixed: P0035 (B0077)** |
| `Msg_LobbyHostHeartbeat::Package` 141FCE740 | nominee XUIDs[18] | 18 when writing; none when reading | **Fixed: P0037 (B0079)** |
| `Msg_LobbyState::Package` 141FCD6C0 | clients[18], nominees[18] | clients: the packet's own count; nominees: none when reading | **Fixed: P0039 (B0080, B0081)** |
| `Msg_LobbyStateGame::Package` 141FCDC80 | votes[216], clients[18] x3; settings blob | clients: 18; votes: none when reading; settings: the packet's own size | **Fixed: P0040 (B0082, B0083)** |
| `InfoResponseLobby::Package` 141FD3AE0 | lobbies[2] | hard-bounded to 2; all fields fixed-size | safe (reconstructed, matches) |
| `Msg_InfoResponseLobbyServer::Package` 141FD3CF0 | lobbies[2], client[18] | lobbies: 2; clients: the packet's own count | **Fixed: P0038 (B0084)** |
| `Msg_InfoResponse::Package` 141FDCC50 | lobbies[2] | hard-bounded to 2 | safe (not reconstructed; loop bound is a constant 2) |

### B0077: join-party member count (fixed in the enhanced build: P0035)

A party asks a host to let it join with `Msg_JoinParty` (MSG_JOIN_PARTY). The message carries `membercount`, then the
member list; the reader stores one 0x20-byte member per list element for as long as the element index is below that
count. members[] holds 18 (the struct ends at 0x2B8: splitscreen, the playlist and version fields, the network mode,
checksum, nonce, starter-pack flag, password and chunk bytes follow the array). Nothing bounds the count, so:

- a count of 19 or 20 overwrites the fields after the list with member data;
- 21 or more stores attacker-chosen XUIDs, lobby ids, floats and probation words past the message, as far as the packet
  reaches (about 30 bytes per member), into whatever the host keeps after it.

Any peer that can get a lobby message to the host can send this. It is the bug T7 Patch's
`MSG_JoinParty_Package_Inspect` guards on Steam (more than 18 members); here it is confirmed on the Store build's
own code: the differential test (tests/differential/test_lobby_hostmsg.py, 351 cases, original and reconstruction
identical) has the original store past the message on 60 inputs.

The enhanced `Msg_JoinParty::Package` checks the count as soon as it is read, before the list: outside 0..18 the
message fails like any malformed one (the LobbyMsg is marked overflowed and Package returns false), no member is
stored, and a write stops before the list instead of copying memory after members[] into the packet. The loop also
stops at 18 by itself. tests/enhanced/test_join_party.py runs every differential input (identical to the original
for counts 0..18) and keeps attack cases of 19 to 1000 members that the original must still fail on, so the test
can't silently stop testing the attack. The loader (P0031) redirects the exe's 141FDCD50 to the replacement.

### B0078: a broken list never ends (fixed in the enhanced build: P0036)

`LobbyMsgRW_PackageElement` (141FF9C20) reads the marker before each list element: 0x0D, another element; 0x0E, the
end. Any other byte, and reading past the end of the packet (which gives 0), marks the LobbyMsg overflowed but
returns **true**, as if another element followed. The field reads then fail, so nothing more is stored, but the
loop goes on. A list with no count of its own, such as the host heartbeat's nominees, never ends: a heartbeat cut
short anywhere from the list on, or with its end marker changed, freezes the client in the parser. A list bounded by a
count from the packet runs up to that count (the join party's: up to 2^31 passes).

The differential test shows it on the original: every heartbeat cut inside its list (51 inputs) runs out of the
harness's 2,000,000 instructions. The enhanced marker ends the list on anything but 0x0D, with the LobbyMsg
overflowed as the original already marks it and false returned. A well-formed list (0x0D ... 0x0E) and all writing are
unchanged. Every lobby list goes through this function, including those of the five parsers not reconstructed
yet, which the exe still runs: the loader redirects 141FF9C20 itself, so they all stop on a broken list.

### B0079: host heartbeat nominees (fixed in the enhanced build: P0037)

The host sends its clients `Msg_LobbyHostHeartbeat` with the XUIDs it would hand the lobby to. Writing, the list
stops at 18 (`migrateNominees[18]`); reading, nothing stops it but the packet: each element is stored as the next
nominee. The handler (141FD0970) clears a 0xA0-byte copy on its own stack (`sub rsp,0xd0`, message at RSP+0x20) and
reads into it, so:

- the 19th nominee overwrites the stack cookie at RSP+0xC0;
- the 20th onwards overwrite the saved registers, the return address and the frames above, with 8-byte values the
  sender chooses.

The cookie check turns the handler's return into a fast-fail crash, but by then the overflow has happened, and
anything that runs before the return sees the corrupted frames. Whoever is the lobby host, or can pass as it, can
send this to every client. T7 Patch's `MSG_HostHeartbeat_Inspect` bounds the same list on Steam.

The differential test (tests/differential/test_lobby_clientmsg.py) has the original store past the message on 31
inputs (19 to 70 nominees). The enhanced copy fails the message before storing a 19th nominee, and fails any read
that ends overflowed: the original returns only whether the three fields before the list were read, so once a
broken list ends (P0036) such a heartbeat would otherwise be accepted. tests/enhanced/test_lobby_lists.py keeps
attack cases of 19 to 200 nominees that the original must still overflow on, and heartbeats cut at every byte of the
list that the original must still hang on.

### B0084: server info-response client list (fixed in the enhanced build: P0038)

A LAN/server-list info response (`Msg_InfoResponseLobbyServer`, 141FD3CF0) ends with a `clientlist` whose length is
the packet's own `clientCount` (+0x1BC). The reader stores one `LANClientInfo` (an XUID and a 32-byte gamertag,
0x28 bytes) per list element up to that count, into `client[18]` at +0x1C0. Nothing bounds the count, so a response
claiming 19 or more clients writes attacker-chosen XUIDs and gamertags past the array. Its handler
(`LobbyServerList_Insert`, 141FDF980) reads the message into a global server-list entry, so the overflow runs off the
end of that entry into whatever follows it.

The two parsers it needs are reconstructed and verified first: `InfoResponseLobby::Package` (141FD3AE0), which reads
one lobby and whose own lists are hard-bounded to two and whose fields are all fixed-size (safe), and
`Msg_InfoResponseLobbyServer::Package` itself. The differential test (tests/differential/test_lobby_host.py) has the
original store past `client[18]` on responses of 19 to 40 clients, matched byte for byte by the reconstruction. The
enhanced `Msg_InfoResponseLobbyServer::Package` rejects a count outside 0..18 as soon as it is read, before any
client is stored, and the loop also stops at 18; counts 0..18 behave exactly as the original. The loader (P0031)
redirects the exe's 141FD3CF0 to the replacement. `Msg_InfoResponse::Package` (141FDCC50), the datagram that carries
these, bounds its own lobby list to a constant two and needs no change.

### B0080 / B0081: lobby-state client and nominee lists (fixed in the enhanced build: P0039)

The host sends each client the full lobby state (`Msg_LobbyState`, 141FCD6C0). It carries `clientCount` (+0x60) and
then the client list: one `MsgClientLobbyInfo` (0x490 bytes) per list element, into `client[18]` at 0x68. Nothing
bounds the count (B0080), so a state claiming 19+ clients writes attacker-chosen client records — xuid, gamertag,
address, and the whole mutable block — past the array. The message also ends with a migrate-nominee list at 0x5290
(18 XUIDs) that, like the host heartbeat (B0079), stores every element the packet gives when reading (B0081). Each
client keeps this structure, filled from whatever the host sends, so a host or anyone posing as one can overflow it.

The faithful `Msg_LobbyState::Package` is reconstructed and verified, with the per-client `MsgMutableClientInfo`
block (141FCCFF0) left to the original through the hybrid link (its own `ddlbuff` is already clamped to 0x200). Its
packets are generated by round-tripping filled structures through the original writer, so the mutable-block wire is
exact; the differential test has the original store past `client[18]` (0x5288) on 19–27-client states, matched by the
reconstruction. The enhanced copy rejects a client count outside 0..18 before any client is stored and stops both the
client and nominee loops at 18; 0..18 behave exactly as the original. Because `Msg_LobbyStateGame::Package`
(141FCDC80) calls this function for its core, the game-lobby state is covered by the same bound. The loader (P0031)
redirects the exe's 141FCD6C0 to the replacement.

### B0082 / B0083: game-lobby vote list and settings blob (fixed in the enhanced build: P0040)

`Msg_LobbyStateGame::Package` (141FCDC80) is the lobby state for a game lobby: it parses the core `Msg_LobbyState`
(so its client and nominee lists are already bounded by P0039), then game data that depends on the lobby mode. In
modes 1 and 3 it reads a vote list bounded only by the packet's `votecount` (+0x5454); the array `votes[216]` begins
at 0x5458 (0x20 bytes each), so a count above 216 writes attacker-chosen vote records past it (B0082). In mode 1 it
then reads the game-settings blob with the packet's own `settingssize` (+0x72D8) into the 0x5C00-byte buffer at
0x72DC, the struct's last field, so an oversized size writes past the end of the structure (B0083). Each client keeps
this structure, filled from the host, so a host or an impostor can overflow it.

The faithful `Msg_LobbyStateGame::Package` is reconstructed and verified across all four modes, with the core left to
the reconstructed `Msg_LobbyState::Package` and the field helpers to the original. Its packets are generated by
round-tripping filled structures through the original writer; the differential test has the original write vote
records past the structure (votecount 1000) and settings past it (0x6000), matched by the reconstruction. The
enhanced copy rejects a votecount above 216 and a settingssize above 0x5C00 before the write, and the vote loop also
stops at 216; in-range values behave exactly as the original. The loader (P0031) redirects 141FCDC80 to the
replacement. With this, every list-bearing lobby parser in docs' table is bounded.

### B0085: instant messages run console commands (fixed in the enhanced build: P0041)

Demonware delivers instant messages to `dwLobbyEventHandler::onGlobalInstantMessage` (1414F7230, a slot of the
handler's vtable at 0x142F0C1B0), which passes them unchecked to `dwInstantDispatchMessage` (1414F6710; earlier
recorded as `LiveMessageRelay_HandleInstantMessage`, which is only inlined into it). A message is `'1'`, a type byte
and a body; the dispatcher has the PS4's `dwInstantHandle*` handlers inlined as cases:

| Type | Handler | Notes |
|---|---|---|
| `'e'` | remote command | reads a string and runs it with `Cmd_ExecuteSingleCommandInternal` when the sender id is 0 |
| `'f'` | `LiveInvites_JoinMessageAction` (141F449F0) | join message: exactly 100 bytes; B0088 below |
| `'h'` | lobby message (`LobbyMsg_HandleIM`, 141FF8870) | at most 0x800 bytes copied, but the whole length handed on (B0092) |
| `'m'` | message-relay setup | exactly 0x74 bytes |
| `'t'` | test | nothing |

The remote-command case is a console-command channel whose only check is the sender id, and nothing in the game sends
it (the game's own senders use `'f'`, `'h'` and `'t'`). The enhanced `onGlobalInstantMessage` drops any `'1' 'e'`
message before the dispatcher, whatever its sender, and passes everything else on unchanged; the dispatcher has no
other network caller (its other caller is the local send path). Demonware is already cut in the enhanced build
(P0004/P0005), so this is defence in depth that holds for any future server or relay. tests/enhanced/test_dw_instant.py
fakes the dispatcher and keeps the attack: the original still passes remote commands on.

### B0088: join messages make this machine join any session (fixed in the enhanced build: P0044)

A join message (`'1' 'f'`, a fixed 100-byte struct, so no overflow) has three types in `LiveInvites_JoinMessageAction`
(141F449F0). Type 0 is a request: the game answers (141F44F00) with its own session. Type 2 is an invite from a
friend or for a joinable session: the game shows it. Type 1 is the answer to a request: when the struct's nonce equals
a counter (0x154912B38) and the session is joinable, the game calls `LiveInvites_AcceptInvite` (141F437A0) with the
session the message describes. That counter starts at 0 and only moves when a join attempt fails or finishes, and the
handler doesn't check that a request was ever sent, or to whom.

In this build nothing sends a request or an invite: the instant-message sender (1414F69D0) has five callers, and the
only one sending `'f'` is the answer to a received request (no pointer to the sender or the handler exists either). So
every join message arrives from someone else, and a type-1 message with a guessed counter pulls the player into a
session the sender chooses, where the lobby attacks above are the host's to make. Answering requests also hands this
machine's session to anyone who asks. T7 Patch drops the same type on Steam (instant message 102).

The enhanced `onGlobalInstantMessage` drops `'1' 'f'` the same way it drops `'1' 'e'` (P0041). Joining through the
platform (Xbox invites and join-in-progress) doesn't use these messages. tests/enhanced/test_dw_instant.py keeps the
attack: the original still passes join messages on.

### B0086 / B0087: menu responses end the match, or crash the host (fixed in the enhanced build: P0042, P0043)

A client answers a script menu with `mr <server id> <menu> <response>`; `ClientCommand` (141A52DA0) hands it to
`Cmd_MenuResponse_f` (141A49130; earlier recorded as `GScr_BanPlayer`, which only shares its `banClient %i` string) or
to `Cmd_MenuResponse_Precached_f` (141A4B200), where the menu and response are indexes into the server's name caches.
The response goes to the level script's menuresponse callback, which ends the round or the game, kills the server, or
restarts a Zombies level on `endround`, `endgame`, `killserverpc` and `restart_level_zm`.

- **B0086.** The PS4 beta checks nothing. The Store build adds one check to the plain form: those first three words go
  through only when this machine hosts the game lobby, and the sender is banned otherwise. That asks about the
  machine, not the sender, so on a player-hosted game every client passes. `restart_level_zm` is not checked, and the
  precached form, which the game's own quit path uses, checks nothing. Any connected client can end the match.
- **B0087.** The precached form puts any int (negative included) through `cache + index * 0x408` and reads the result
  as a string. The PS4's lookups assert 0..0x40 for menus and 0..0x100 for event strings. In the differential harness
  the original hands `Scr_AddString` pointers like 0x195579ED88; on a host that read crashes the server.

Both handlers are reconstructed and verified (152 and 87 cases; the server argument stack, caches and lobby state set
up per case, the script calls and `Cbuf_AddText` faked and observed, `atoi` modelled). One part is reconstructed
differently: the ban message numbers the client by its offset in `g_entities`, reached through an encoded pointer
and an obfuscated decoder; the reconstruction uses the entity's own number, which is the same for every gentity.

The enhanced pair accepts the four words only from the host's own players, tested the way the PS4's
`SV_IsLocalClient` does it: the client's address in `svs.clients` (148F8CD98, stride 0xE5170, type at +0x34) is
loopback or a bot. In a campaign, `endgame` and `endround` stay open to every player, because co-op level transitions
send them (T7 Patch keeps this exception too). Rejected responses are dropped; no ban is added. The plain form keeps
the original's machine-wide check and ban. The precached form doesn't get that check, because the quit path sends
`endround` that way and an offline game may lack the lobby state. Precached indexes outside the caches drop the
command; the last entry of each cache still works. tests/enhanced/test_menu_response.py keeps the attack (the original
runs a remote player's `endround`) and checks the host, its ban, campaign transitions and ordinary responses still
behave as before.

### T7-S06: connectionless packets (mapped; B0089 fixed by P0049, B0090 fixed by P0067)

**Server** (`SV_ConnectionlessPacket`, 1423249E0). The command line is read into a 1024-byte buffer with a bound and
tokenized. `getstatus` goes to `SVC_Status`, `cfl` to `SV_ConnectFromLobby` (142317600), `connect` to
`SV_DirectConnect`, `stats` to `SV_ReceiveTransferData` (1423155E0), `loadoutChanged` to
`SV_ReceiveModifiedLoadouts` (1423153D0), and `mrate`, `mack`, `mhack` and `mtoack` (table at 142EE14D0) to migration
handlers. Everything else, `rcon` and `steamauth` included, falls through to the deferred-packet path (1422466E0):
there is no remote console. `stats`, `loadoutChanged` and the migration commands first look the client up by address
and qport (142324340) and do nothing for an unknown sender. `stats` takes block indexes 0..0x7E and clips each block
to the 0x25800-byte buffer; the deserializer can still read 0x240 bytes past its copy at the maximum block count
(**B0090**, fixed by P0067 below). `loadoutChanged` reads at most 0x25800 bytes.

**Client** (`CL_DispatchConnectionlessPacket`, 1413F7750, called only from 1413F8DD0, the PS4's
`CL_ConnectionlessPacket`). `error`, `disconnect`, `loadingnewmap` and `fastrestart` compare the sender with
`clientConnections[lc].serverAddress` (disconnect also accepts the stats-transfer address) before acting, as on the
PS4. `print` copies at most 255 characters. `echo` sends its argument back, no larger than the request. `keyAuthorize`
does nothing. **B0089:** `requeststats` and `statresponse` compare nothing: the first puts any connected or in-game
client back into `CA_SENDINGDATA`, the second then sets that client's stats netchan to the sender. Nothing in this
build sends `requeststats`; the server sends `statresponse` from its own address.

Fixed in the enhanced build (P0049): `CL_ConnectionlessPacket` (1413F8DD0), the dispatcher's only caller, is
reconstructed and verified (tests/differential/test_cl_connectionless.py, 38 cases: the line reading, the
tokenizer's argument stack and what the dispatcher is handed). The enhanced version hands `requeststats` and
`statresponse` (any case) to the dispatcher only when the sender is exactly the client's server
(`clientConnections[lc] + 0x10`: type, net id, and for IP the address and port, since `statresponse` makes the
sender the netchan's peer); from anyone else they are dropped. tests/enhanced/test_cl_connectionless.py keeps the
attack. Still to check: `connectResponse`, `statusResponse`, `loadoutResponse`, `mstart` and the `LM`/`RA` paths.

### B0091: anyone can answer a lobby info probe (fixed in the enhanced build: P0045)

Before joining a player, the game probes their lobby: `Lua_CoD_LuaCall_LobbyInfoProbe` (142024A80) fills `s_infoProbe`
(0x14BFD5D10; the PS4's `InfoProbe`: active, nonce, probedXuid, actionId, startTime, result), adds one to the nonce
and sends the player an info request. The answer is an instant message (`'1' 'h'`) that dwInstantDispatchMessage
hands to `LobbyMsg_HandleIM` (141FF8870), with `LobbyJoinSource_IMInfoResponse` inlined. It completes the probe when
the probe is active and the nonce matches: the last valid lobby in the response (host xuid and name, security id and
key, serialized address) becomes the result that 141FE65C0 hands to the join. The sender's xuid is passed in and
logged, never compared with `probedXuid`, and the nonce is a counter from 0. So while a probe waits, anyone who can
send the player an instant message can make the join use a lobby of their choosing. The PS4 is the same.

`LobbyMsg_HandleIM` is reconstructed and verified (tests/differential/test_lobby_msg.py, 121 cases: requests,
responses with the probe active or not, right and wrong nonces, either lobby valid, truncated and corrupted
packets, other types). The enhanced version also requires the sender to be `probedXuid`; another sender's response
is ignored the way one with the wrong nonce is, and the probe stays open for the real answer.
tests/enhanced/test_lobby_msg_im.py keeps the attack: the original completes the probe from another xuid.

Also found here (**B0092**, fixed by P0046 below): the dispatcher's `'h'` case copies at most 0x800 bytes but passes
the full size on, so a longer lobby message makes the parsers read past the copy.

### T7-S09 and T7-S10 on the Store build: mapped, nothing to fix

**Chat (S09).** T7 Patch filters Steam lobby chat (`GetLobbyChatEntry`: the sender must be in the BO3 lobby, `^` and
`%` replaced). The Store build has no Steam lobby chat; the `bdLobbyService` chat handlers are Demonware's, which the
enhanced build cuts (P0004/P0005). In-game text chat is a client command to the host's `G_Chat` (141A50E50): it
parses the mode and text with a parse session, copies at most 128 bytes, removes `^` colour codes and `$(`/`[{` UI
codes until none are left, keeps only printable ASCII, does the same to the sender's name (64 bytes), and logs both
as `%s` arguments. `G_ChatTo` (141A4F280) sends each recipient `va("%c \"%Iu %d %d %s\"", 'v', ...)` as a server
command; `CG_ServerCommand` (14103B810) hands case `'v'` to 141ED3380, which parses it for the primary local client
only. The sender is the player's own connection on the way in and the server on the way out, and the text is never a
format string. A host can still claim any sender, which is the general identity problem (S13).

**Workshop (S10).** There is no Steam UGC API in this build. `Lua_CoD_LuaCall_IsSteamWorkshopEnabled` (1420F9FA0)
and `Mods_InstalledUGC` (142104C70) return false, and `Mods_SubscribeUGC` (142104BF0) reads its argument and
subscribes to nothing (it returns an uninitialised byte, harmless). Nothing a remote player sends can install a mod.

### B0092: lobby instant messages are read past their copy (fixed in the enhanced build: P0046)

`dwInstantDispatchMessage` (1414F6710) is now reconstructed and verified (tests/differential/test_dw_dispatch.py, 110
cases: every type byte, with and without the mark, sizes 0..3, every controller, remote commands from sender 0 and
others, lobby messages up to 0xC00 bytes, relay setups of 0x73..0x75 bytes; the relay's Demonware objects are faked
and what they are given is recorded). Its `'h'` case copies at most 0x800 bytes of the rest of the message into a
stack buffer and calls `LobbyMsg_HandleIM` with that buffer and the *whole* rest, so a lobby message longer than
0x800 bytes makes the parsers read the dispatcher's frame and whatever lies beyond it. The enhanced dispatcher hands
on the number of bytes it copied; a longer message reaches the parsers cut at 0x800, which they reject or read as
far as it goes. tests/enhanced/test_dw_dispatch.py keeps the attack (the original hands on the whole length).

### T7-S11 and B0093: mod names reach paths unchecked (fixed in the enhanced build: P0047)

There is no remote mod install on this build (S10), so a host can only make clients use mods and usermaps already on
their disk. The mod is chosen by name. `Lua_CoD_LuaCall_Mods_SetMod` (142104A20; the lobby scripts call it with the
host's `ugcName`) sets `fs_game` to the name when it differs from the loaded mod (`byte_158A58664`). `Com_Frame` then
calls `UGC_LoadModByPublisherId` (1421F00B0), which copies the installed entry of that name into the loaded mod's
state or, when there is none, builds one from the name as it is. Every mod path builder (1421EFDB0,
`DB_TryLoadXFileInternal` 1414DF010, the script debugger 14136D330) looks the name up among the installed mods and
falls back to `<base>/mods/<name>/...` when it isn't there, so a name with `..`, a separator or a drive letter loads
fast files from any folder. The `fs_game` change callback (1421F0000) copies the new value into a local and does
nothing with it. No server command sets a dvar by name (CG_ServerCommand sets one float dvar), so `Mods_SetMod` is
the remote way in. The usermap name is safe: `UGC_SetMapLoadingImage` (1421F0D10) is only given entries from the
installed usermap pool.

`Mods_SetMod` is reconstructed and verified (tests/differential/test_lua_mods.py, 38 cases). The enhanced version
refuses a name that isn't empty or one folder name (printable ASCII, none of `/ \ : * ? " < > |`, no leading or
trailing dot or space) and keeps the loaded mod. tests/enhanced/test_lua_mods.py keeps the attack: the original sets
`fs_game` to `../../x`. Still open under S11: what host-sent script and Lua state a client acts on.

### B0095: a burst of packets overruns a stack buffer (fixed in the enhanced build: P0048)

`Sys_GetPacket` (1423F2450) reads one packet into `net_message->data`: from the UDP socket with `recvfrom`, or
from another source (1414F9E80) when there is no socket or it fails. It drops a packet that fills the buffer
(taken as cut off), reads the target and source net ids from the first byte (four bits each, at most 4), moves the
data pointer past that byte, and checks the 16-bit checksum in the last two (compared through `_LittleShort`, the
identity on PC). It moves `data` but not `maxsize`. `Netchan_Thread` sets both again before every call. 1414916E0
doesn't: it reads every waiting packet through one `msg_t` over an 0x800-byte stack buffer, so after *n* accepted
packets `recvfrom` gets `buffer + n` with room for 0x800, and a full-size packet writes *n* bytes past the buffer,
into the stack check value and the frame beyond. A burst of packets from anyone who can reach the port stops the
game at the stack check.

`Sys_GetPacket` is reconstructed and verified (tests/differential/test_win_net.py, 46 cases with Winsock modelled:
datagrams of every size around the limits, IPv4 and not, every header nibble, right and wrong checksums, the other
source's results). The enhanced version lowers `maxsize` with every move of `data`, so `data + maxsize` stays the
end of the buffer. tests/enhanced/test_win_net.py keeps the attack: a burst through one reused `msg_t` runs past the
buffer in the original and stays inside it in the enhanced build.

### B0096: an empty message size crashes the receiver (fixed in the enhanced build: P0050)

`MSG_ReadBitsCompress` (142223C90) expands a received message: a mode byte, then size - 1 bytes copied (0),
Huffman-decoded (1, through `msgHuff_decompressorTree`) or inflated (2), at most 0x10000 bytes out. It never checks
`size`. In copy mode a size of 0 or less gets past `size - 1 <= 0x10000` and goes to `memcpy` as (size_t)-1 or more.
`CL_ParseServerMessage` (141415E70) passes the signed 16-bit length in every server message, so a host can crash
its clients; `SV_ExecuteClientMessage` (14231D7D0) passes what is left of a client's message, so a client can crash
its host with a message that ends after its header.

It is reconstructed and verified (tests/differential/test_msg_compress.py, 33 cases: every mode at the size limits,
Huffman streams through a test tree that run past the output limit, off the tree, across byte boundaries and stop
mid-code; the harness's instruction limit is now settable per case for these). The enhanced version returns -1 for
a size below 1, which both callers already treat as a bad message. tests/enhanced/test_msg_compress.py keeps the
attack.

Also found (**B0097**, fixed by P0066 below): `CL_ParseServerMessage` never checks that the compressed length fits in
the rest of the message, so a server can make the client read up to 32 KB past it.

### B0097: a server message's compressed length is not checked against the message (fixed in the enhanced build: P0066)

`CL_ParseServerMessage` (141415E70) reads a signed 16-bit compressed length, errors only when *more* than 0x10000
bytes remain, and then calls `MSG_ReadBitsCompress` with that length on the bytes at the current read position. A
short message can therefore make the client decompress up to 32 KB from past the end of its message buffer (a read;
the output is bounded to 0x10000 bytes). The faithful function is reconstructed in `src/client/cl_parse.cpp` and
verified against the Store build (tests/differential/test_cl_parse.py, 188 cases: end-only, gamestate, snapshot and
configstring commands, zero runs, 1024/1025-character configstrings, indices around the 0x7f mask, 15/16 trailing
bytes, the over-0x10000 error, message sizes and read positions; the helpers it calls are faked and observed).

The enhanced copy in `enhanced/client/cl_parse.cpp` requires the length to be at least 1 and no more than the bytes
left in the message; otherwise it calls the same `Com_Error_` ("Compressed msg overflow in
CL_ParseServerMessage") and marks the message overflowed (`cursize = readcount`, `splitSize = 0`) without calling
`MSG_ReadBitsCompress` or writing `cl_serverMessageBuffer`. Legal lengths are handled exactly as the original.
tests/enhanced/test_cl_parse.py runs every differential input (identical except the refused lengths), keeps an
attack case where the original copies 0xFF heap bytes into the decompressed buffer and advances readcount to 0x102,
and checks zero/negative lengths are refused cleanly.

### B0090: a completed stats transfer decompresses past its 0x25800-byte copy (fixed in the enhanced build: P0067)

`SV_ReceiveTransferData` (1423155E0) handles a connected client's connectionless `stats` packet: after the qport it
reads a block index and a block count, looks the client up by address and qport, and copies each block into the
client's 0x25800-byte transfer buffer at index * 0x4C0 (clipped to what fits). Index 0..0x7E is accepted. When every
bit below the count is set, `sub_14234F850` (14234F850) copies the 0x25800 bytes and inflates
`count * 0x4C0` bytes of the copy. A count of 127 is reachable (indexes 0..126 set bits 0..126) and asks for
0x25B40 bytes from the 0x25800-byte copy, 0x340 bytes past it (a read; the destination is bounded). The faithful
function is reconstructed in `src/server/sv_client.cpp` and verified (tests/differential/test_sv_client.py, 397
cases: packet lengths 0..8, block-index boundaries, counts up to 0xFF, all-bits-set early return, partial masks and
statresponse numbers on both sides of 0x40, complete transfers accepted/failed/continued, object and no-object
paths, session-mode fields).

The enhanced copy in `enhanced/server/sv_client.cpp` only calls `sub_14234F850` when
`blockCount * 0x4C0 <= 0x25800` (count at most 126). A larger completed count skips the unpacker and takes the
original's failed-unpack path (`EXE_BAD_STATS` drop, then reset and statresponse). Counts 1..126 are unchanged.
tests/enhanced/test_sv_client.py runs every differential input (identical except the refused count), checks the
original still calls the unpacker with 127 while the enhanced build does not, and that 126 still calls it.

### B0098: a game-state item list writes past its table and entries (fixed in the enhanced build: P0068)

`CL_ParseGamestate` (1414153C0) parses the gamestate command 1 of a server message. After the header checks and
the 0x0E end marker it reads a 0x3FF-terminated list of entries: a 16-bit id, a count byte, then count 16-bit
values. Entry `index` of local client `lc` is stored at `(lc * 0x20 + index) * 0x84` from `149375CF0`, with the
index taken from the client's list count (`14933D0B0`), which the packet can push past 0x20: the 33rd entry of
client 0 lands at `149376D70`, client 1's table (and further entries land further). Each entry's count is a raw
packet byte (0..255) stored into `entry->values`, which holds 64 unsigned shorts in the entry's 0x80-byte payload:
65 values write the first value of the next entry, and larger counts write attacker-chosen 16-bit values over the
entries after it. A host or anyone posing as one can send this to every client.

The faithful function is reconstructed in `src/client/cl_parse.cpp` and verified against the Store build
(tests/differential/test_cl_parse_gamestate.py, 330 cases: early-return guard combinations, BSP/bitfield/config/
Lua checksum outcomes, commands 0x02/0x03/0x04 and unknown commands, truncation at many offsets, list counts
0..255 and 1..48 entries beyond 32, entity-state loops, the default-weapon/clientUIActive branch, configstring
registration and faction colours, both local clients). The helpers it calls are faked and observed.

The enhanced copy in `enhanced/client/cl_parse.cpp` requires the entry index to be below 32 for the local
client and the value count at most 64; otherwise it marks the message overflowed (`cursize = readcount`,
`splitSize = 0`) and returns before writing the entry or running the later setup. In-range lists behave exactly as
the original. tests/enhanced/test_cl_parse_gamestate.py runs every differential input, checks the count-65 attack
still writes past the original's entry while the enhanced build does not touch the table, checks the 33rd-entry
attack still writes `table + 0x1080` in the original while the enhanced build stops at 32 entries, and checks 32
entries with 64 values still match the original exactly.


### B0094: LAN server-list replies accepted outside a refresh (partially mitigated in the enhanced build: P0072)

`LobbyServerList_Insert` (141FDF980) is the network lobby handler for an InfoResponseLobbyServer, called from the
lobby message dispatcher 141FF9E00 as `(controller, sender, arg3, LobbyMsg*)`. The original ignores the sender and
accepts a well-formed response at any time: when the refresh deadline (`14C5CD468`) is -1 it sets it to 0 (ending
the refresh at the next check), and otherwise inserts the entry up to the 128 slots. A LAN peer can therefore fill
or poison the browser, or end a refresh early, without being asked.

The faithful handler is reconstructed in `src/lobby/lobby_serverlist.cpp` and verified against the Store build
(tests/differential/test_lobby_serverlist.py, 110 cases). The enhanced copy in `enhanced/lobby/lobby_serverlist.cpp`
accepts a response only while a local refresh is active: the deadline must be set (not -1) and
`Sys_Milliseconds()` must not be past it; otherwise the response is dropped before parsing. During an active
refresh the original logic (platform, main-mode filter, duplicate xuid, 128-entry limit, deadline handling) is
unchanged. tests/enhanced/test_lobby_serverlist.py checks the differential inputs, that unsolicited and expired
responses no longer insert or set the deadline while the original still does, and that active-window responses are
identical.

P0075 adds one-response-per-sender within the refresh: the enhanced handler stores the sender address of each
inserted entry (static `cl_serverListSources[128]`) and drops a second response from an address already in the
current list before parsing. A refresh resets the count, so stale slots are ignored and overwritten.

**Residual limitation:** the message carries no request nonce, so this is a window and per-sender bound rather than
a cryptographic binding to the request; adding a nonce needs a matching change to the LAN broadcast/response
protocol and is still tracked here rather than claimed complete.
