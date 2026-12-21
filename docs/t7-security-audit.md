# BO3 enhanced security parity audit: T7 Patch and related community fixes

Audited 2026-11-12. **This document is a threat inventory, not an implemented-fix claim.**
BO3's original Steam x64 binary, the Microsoft Store T7 binary reconstructed here,
and the reference dedicated-server builds are different binaries. Steam offsets,
Steam API interception and Arxan-specific hooks must **not** be treated as verified
addresses, types or working mitigations in `BlackOps3_MSStore`.

## Upstream evidence

- [T7 Patch release history](https://github.com/shiversoftdev/t7patch/releases)
  documents new protection against a major RCE (1.11) and further RCE protection
  (2.04); the releases alone do not identify all vulnerable engine callsites.
- [T7 Patch source continuation](https://github.com/Scroptss/T7Patch-src):
  `Hooks.cpp` and `Protection.cpp` show parser guards, instant-message
  filtering, lobby membership checks, menu-response authorization, and opt-out
  of automatic Workshop subscriptions. This implementation was designed for
  Steam BO3. Review the code and port *semantics*, not its rebased offsets.
- [Ghosts IW6 audit](https://github.com/lizardpeter/ghosts-decomp/blob/main/docs/community-patches.md)
  documents related vulnerability classes, not proof that T7 has identical bugs.

## Surface-by-surface implementation checklist

| ID | Publicly documented mitigation family | Enhanced Store status | Required implementation and evidence |
|---|---|---|---|
| T7-S01 | Drop unsolicited peer-to-peer instant messages carrying command-buffer actions | **Fixed in enhanced P0041** (1414F7230 drops remote-command IMs before dwInstantDispatchMessage 1414F6710, B0085) and P0044 (join messages 'f' dropped there too, B0088: unsolicited in this build, and an answer joins the sender's chosen session) | Locate Store instant-message/transport dispatcher, verify message framing, reject untrusted command messages before any script or command buffer, test malformed/truncated variants |
| T7-S02 | Strict join-party message parsing and bounded membership count | **Fixed in enhanced P0035** (141FDCD50, B0077; docs/security.md) | Map Store lobby join parser, bound all counts to destination capacity (Steam patch uses 18), reject impossible element counts and lengths with no partial state mutation |
| T7-S03 | Validate lobby-state client lists and nominee arrays | **Fixed in enhanced P0039** (141FCD6C0, B0080, B0081) | Apply per-array count, element, and destination bounds; test zero/negative, overlong and inconsistent counts |
| T7-S04 | Validate lobby-state-game vote records | **Fixed in enhanced P0040** (141FCDC80, B0082 votes <= 216 verified on Store; B0083 settings size) | Check actual Store allocation and type widths; original Steam patch includes a 216-vote guard but that limit must be reverified on Store |
| T7-S05 | Validate host-heartbeat nominee lists | **Fixed in enhanced P0037** (141FCE740, B0079), and every list ends on a broken marker: P0036 (141FF9C20, B0078) | Bound list count and end-of-array markers; reject invalid frames without touching client/session state |
| T7-S06 | Connectionless packet / relay validation | **Mapped; B0089 fixed in enhanced P0049** (client 'requeststats'/'statresponse' only from the server); **B0090 fixed in enhanced P0067** (completed stats transfer count bounded to what the 0x25800 buffer holds before the unpacker); B0097 fixed in P0066 (server-message compressed length must fit). Other client and server commands checked (docs/security.md) | Require a valid sender, exact packet size/type and source/session association before dispatch; constrain unconnected traffic |
| T7-S07 | Deny unauthorized remote console commands and menu-response control | **Menu responses fixed in enhanced P0042/P0043** (141A49130, 141A4B200; B0086, B0087). Remote command execution through instant messages: P0041. Other client commands (callvote etc.) not audited | Host-authorize match-ending and server control operations; reject remote command-buffer execution; test non-host clients |
| T7-S08 | Bind info responses to an outstanding request | **Instant-message probe responses fixed in enhanced P0045** (141FF8870 LobbyMsg_HandleIM, B0091: sender must be the probed xuid; nonce and active were already checked). LAN/server-list info responses (Msg_InfoResponseLobbyServer) aren't bound to a request (B0094, low: needs a nonce on the broadcast side) | Validate response type, sender and outstanding nonce/request; reject unsolicited or replayed responses |
| T7-S09 | Validate lobby chat sender and untrusted formatting | **Mapped: no finding on the Store build** (no Steam lobby chat; in-game chat goes through the host's G_Chat 141A50E50, which strips colour/UI codes and non-printables and sends the text only as a %s argument; clients take it only from their server; docs/security.md) | Require the sender be a member of the current lobby; bound text and block control/format injection |
| T7-S10 | Prevent remote-triggered automatic Workshop/mod installation | **Mapped: not reachable on the Store build** (no Steam UGC API; IsSteamWorkshopEnabled 1420F9FA0 and Mods_InstalledUGC 142104C70 return false, Mods_SubscribeUGC 142104BF0 subscribes to nothing) | Default to explicit local consent; never accept a peer's install request as authorization |
| T7-S11 | Script runtime and mod trust boundary | **Mod names fixed in enhanced P0047** (142104A20 Mods_SetMod, B0093: a host's ugcName can't leave mods/; no remote install; usermap names only come from installed entries). Host-sent script/Lua state still to review | Prevent untrusted UI/mod scripts from accessing native library loading, OS commands and unrestricted file I/O; preserve signed asset verification |
| T7-S12 | Defensive string replacement, malformed lengths, invalid character and UI indices | **Unmapped / not fixed** | Reconstruct callsite and destination sizes; use checked writes; deterministic negative/oversize tests |
| T7-S13 | Secure peer identity and session authentication | **Not implemented; options in docs/peer-identity.md** (keyed transport exists, not wired; decision needed) | Replace vendor identity with an authenticated local identity, independent replay protection and host authorization; do not equate a checksum or XUID with identity |
| T7-S14 | Exposed Havok Visual Debugger on TCP 25001 | **Fixed in enhanced source (P0008)** | `enhanced/_external/havok/Common/Visualize/hkVisualDebugger.cpp` does not open the debug server; existing differential/enhanced tests |
| T7-S15 | Demonware UDP/TCP/DNS/HTTP, Xbox HTTP and crash telemetry egress | **Enhanced source guards exist (P0003-P0007)** | `docs/network.md` maps entrypoints and tests. This is isolation, not proof all engine peer packets are safe or that a native enhanced executable uses every replacement |
| T7-S16 | Game-engine UDP packet size/parse safety | **Sys_GetPacket verified; burst overrun fixed in enhanced P0048** (1423F2450, B0095). Lobby IM sizes: P0046. Other parsers of received packets still to sweep | Native `Sys_GetPacket` 1423F2450 and `NET_SendPacket` 1423F2600 are retained; audit inbound sizes, message reader arithmetic, reliability counters, rate limits and target buffers before online exposure |

## Security release gate

1. Confirm a Store-build function address and calling convention from its actual disassembly, reference PDB or controlled differential test.
2. Reconstruct the faithful function in `src/`; keep the original unchanged.
3. Add an enhanced replacement with explicit bounds, sender authentication,
   authorization and fail-closed behavior in `enhanced/`.
4. Add adversarial tests for malformed/empty/oversized packets and for a
   legitimate packet; ensure no state change when input is rejected.
5. **Verify the native Store executable actually reaches the replacement**.
   A compiled source-linked symbol is insufficient. Audit patched entries or
   installed hooks and test the packaged artifact.
6. Run targeted fuzzing with ASan/UBSan on an isolated parser harness, then a
   network-isolated Windows smoke test before exposing a host.
7. Record verified patch ID, Store VA, tests and runtime gate in
   `records/patches.tsv` and `docs/security.md`. Do not mark completed until
   native dispatch and tests both pass.

Current conclusion: **T7 Patch parity is not achieved.** Its Steam security
hooks cannot be copied directly into this Store decomp. The known existing
BO3 protections are mainly vendor-network isolation and disabling the Havok
debug listener. Until the native multiplayer message parsers are secured,
do not expose the enhanced game to untrusted Internet peers.


## Audit progress notes (continuing gate items)

- **T7-S06 / B0094:** the LAN server-list response handler `LobbyServerList_Insert` (141FDF980) now (P0072/P0075)
  accepts responses only inside an active `cl_serverListDeadline` refresh window and at most one per sender
  address. The field remains open to the wire-nonce design: the message has no nonce field, and the LAN responder
  writer still needs a matching protocol change so a response can be cryptographically tied to a request.
- **T7-S07 / client commands:** the Store `ClientCommand` (141A52DA0) command table includes `god`, `demigod`,
  `give`, `take`, `kill`, `ufo`, `vote`, `say`, `chat`, `sl`, `scn`, `setcca`, `ai`, `mr`, `mrp` alongside the
  already reviewed menu-response pair. `mr`/`mrp` are fixed by P0042/P0043 and `say`/`chat` were reviewed under
  T7-S09. The cheat-style commands (`give` 141A154D0, `take` 141A15ED0, `god` 141A18410, `demigod` 141A19F00, `ufo`
  141A1B9F0 and the inline `kill`/`ai`/`sl`/`scn`/`setcca` handlers) call the common gate FUN_141A11C60, which
  checks a bool dvar (GAME_CHEATSNOTENABLED reply when off) before acting; with sv_cheats off they refuse. Their
  in-gate string/item parsing still needs a full Store differential audit before being called fixed. The `vote`
  handler (141A3E7C0) starts by refusing when no vote is active (`GAME_NOVOTEINPROGRESS`); its arguments are
  fetched with the same bounded 1024-byte copies as the other command handlers (e.g. 141A4B490), and no unbounded
  write was found in the checked paths, but the full vote-state machine is still unaudited; no remote
  command-execution finding is claimed yet.
- **T7-S07 / callvote (2026-12-20):** `callvote` (141A28160) is the one client command that builds an engine
  command string from client input, so it was audited fully. It copies its three arguments into 0x100-byte
  buffers with the bounded copy (141A11C30 fetches each already-tokenized `Cmd_Argv`, 1423B46F0 copies it with the
  0x100 cap), then **rejects any argument containing `;`** (`strchr(arg, 0x3b)`) and requires the first token to be
  one of a fixed allowlist: `map`, `map_restart`, `map_rotate`, `typemap`, `g_gametype`, `clientkick`,
  `tempBanUser`, `tempBanClient` (otherwise `GAME_INVALIDVOTESTRING`). The executed string and its display copy are
  each built in a 0x400-byte global (147F1F2C0, 147F1F6C0) and every write uses the 0x400-bounded formatter
  1423B4C10; when the vote passes, `CheckVote` (141ABEBA0) runs the command string through `Cbuf_AddText`
  (142204960). Because arguments are whitespace-tokenized (no embedded newline) and `;` is rejected, a substituted
  `%s` value can only extend the single allowlisted command's argument list, not chain a second command; the
  `clientkick`/`tempBan*` client number is validated by 14220B020 (`-1` → `GAME_CLIENTNOTONSERVER`) and formatted
  with `%d`. **No overflow or remote-command-execution finding in `callvote`/`vote`.** This is a read-only audit
  conclusion, not an enhanced change; nothing is claimed fixed because nothing needed fixing. Still unreviewed under
  T7-S07: the non-string client commands a host accepts (`follownext`, `setviewpos`, `printentities`,
  `install_chunks`, the spawn-debug handler and the rest), which take numeric or no arguments and so are lower risk.
- **T7-S16 / T7-S11 — reliable server commands, host to client (2026-12-20):** the channel a host uses to send
  commands to a client (the mirror of the client-command path above) was traced end to end.
  - *Receive and store (memory safety).* `CL_ParseServerMessage` (141415E70) reads each reliable server command
    with `MSG_ReadString` (142224AA0) into a 0x400 stack buffer — the size (`0x400` in `R8D` at 14141606C) bounds
    the write and the terminator is placed at `size - 1`. It is stored in a 128-entry ring of 0x400 buffers at
    `+0x454c`, indexed by `sequence & 0x7f`, copied with a 0x400 bound and a null at `0x3ff`, and kept only when the
    sequence advances. No overflow; the `& 0x7f` keeps the index in range whatever sequence a host sends.
  - *Dispatch (command execution).* The client fetches each command with `CL_CGameNeedsServerCommand` (1413C8810,
    which rejects one that has cycled out of the ring) and the obfuscated dispatcher 141041880 hands it to exactly
    one worker, `CG_DeployServerCommand` (14103B810). That handler's 73 callees **do not include `Cbuf_AddText`
    (142204960)**: it matches the command name with `I_strnicmp` (1423B4750) and routes to a fixed set of typed
    cgame handlers (`CG_BoldGameMessageCenter`, `CG_ParseLUINotify`, `DDL_Lookup_MoveToName`,
    `dwConsumePlayerInventoryItems`, `LiveStats_*`, `UI_CloseInGameMenu`, `Com_DecodeYEnc`, …). So **a host cannot
    make a client run an arbitrary console command through the reliable server-command channel** — the
    arbitrary-command-execution class is closed by the engine's own design, not by an enhanced change.
  - *Spot check.* `CG_ParseLUINotify` (141039D70), the host-to-client string handler most likely to copy into a
    fixed buffer, instead guards the argument count, matches the notify name against a fixed 0x408-stride table and
    passes the arguments to the Lua UI event as pointers (no fixed-buffer copy). No finding.
  - *Typed handlers spot-checked clean (2026-12-20).* `Com_DecodeYEnc` (1423844C0) returns early (`return 0`) once
    its output index reaches the caller-supplied destination size, before each write, so it can't overrun its
    buffer. `DDL_Lookup_MoveToName` (1414E34D0) uses the host-sent name only as a string-compare key and returns
    pointers into the pre-validated DDL schema (the table index comes from the schema, not the host); no copy or
    host-indexed array.
  - *`dwConsumePlayerInventoryItems` (141EFE4C0) checked (2026-12-20): not a wire parser.* Despite its place in the
    dispatch table it reads no bytes from the server command. `param_1` is the local controller index (0-3), used to
    index a fixed per-controller table at `1548F79A8 + param_1*0xC0`; the body sets up a Demonware async request and
    refcounts the task object. No host-controlled length or index drives memory access. Several dispatch-table
    entries are like this — local operations a server command triggers, not parsers of its bytes.
  - *`LiveStats` stats path checked (2026-12-20).* The server-command cases that feed player stats
    (`LiveStats_SetStatChanged` 141F9A7A0 and the stats-hash handler 141FAAAB0) both reach one delta-decode worker,
    141F9A3F0, which copies each element into a 64-byte stack buffer using a message-supplied length byte with no
    intrinsic `<= 64` guard. Not reachable as an overflow today — `LiveStats_SetStatChanged` caps the input with
    `Com_DecodeYEnc`'s `0x40`, and 141FAAAB0 bounds the element count to `< 0x32` into a 52-byte buffer first — but
    the missing intrinsic bound is recorded as **B0110** (robustness, low, enhanced `planned`: a defensive clamp once
    the worker is reconstructed).
  - *`CG_BoldGameMessageCenter` (140963750) checked (2026-12-20): clean.* The host-controlled message text is passed
    as the `%s` *argument* to the logger (`"[msg]%s\n"`, not as the format string, so no format-string bug) and
    stored into a heap-managed LUI model value (`LUI_SetTableString`-style), not copied into a fixed buffer.
  - *Handler sweep complete.* Every typed handler reachable from `CG_DeployServerCommand` has now been checked:
    `CG_ParseLUINotify`, `Com_DecodeYEnc`, `DDL_Lookup_MoveToName`, `dwConsumePlayerInventoryItems`, the `LiveStats`
    pair and `CG_BoldGameMessageCenter` — all clean except the recorded robustness item **B0110**, which is not
    reachable as an overflow today. The dispatch itself has no `Cbuf_AddText`, so no arbitrary command execution.
  - *Still open (recorded, not claimed clean).* The DDL *value* readers reached from a server command still need a
    bounds review. The main remaining host→client surface is the snapshot path (`CL_ParseSnapshot`, above).

- **Snapshot / configstring / delta-entity receive path (T7-S16, open — needs reconstruction):** `CL_ParseSnapshot`
  (1414168F0) is the host-to-client delta parser and is **0x58a08 bytes** — its entity-bitfield, delta-entity and
  configstring readers are all inlined into it under the build's control-flow obfuscation. It is too large to
  spot-read and is the defined next reconstruction target, not a single-pass review. One positive signal recorded
  now: the shipped binary still contains the stock bound-check string `configstring > MAX_CONFIGSTRINGS` (142F01111)
  and `Client: Registering configstring index %d with data %s` (142EF0F78), so the configstring index guard is
  present in the binary; reconstruction is needed to confirm it is reached on every path and that the entity-number
  and delta-field counts are bounded the same way. Until then the delta-entity part of this path is **not** claimed
  clean.

  **Configstring sub-path cleared (2026-12-20).** The configstring handling is *not* inlined into `CL_ParseSnapshot`;
  it is a separate pair reached from the client parse path (caller 1414153C0, next to the snapshot function):
  `BG_Cache_RegisterSupportedConfigStringAtIndex` (140138E80) → `BG_Cache_RegisterNameInternal` (14013D1C0). The
  host-sent configstring index is **unsigned range-checked** — `index - 0x2A9 < 0x800`, `index - 0xAA9 < 0x200`,
  `index - 0x1AF < 0xFA`, or `== 0xCA9`; anything else falls through to "Invalid configstring %d handle" and writes
  nothing. The normalized index and its max count are passed together to the setter, which also guards `index ==
  count`. The value copy into the per-entry 0x408-byte slot is capped at 0x400 bytes and null-terminated at 0x3FF.
  So **both the configstring index and value are bounded — no out-of-bounds, the classic BO3 snapshot configstring
  vector is clean on the Store build.** Still open in the snapshot path: the delta-entity and baseline readers. These
  *are* inlined in `CL_ParseSnapshot` and obfuscated — the `nobaseline` string (142F04BF8) resolves inside it at
  ~14142CC9C, surrounded by control-flow flattening (`CMP EDX` against random 32-bit constants). The baseline bound
  string `Baseline number out of range: %i` (142F04A19) and `Bad entity type: %i` (142EF5C81) are present in the
  binary, so the guards exist, but verifying the entity number and per-field counts are bounded needs a deobfuscation
  pass over that region — the genuine multi-session reconstruction, not a spot-read.
- **DDL value readers (2026-12-20): inlined, not spot-auditable.** The DDL read/navigate primitives recorded from the
  BOIII (Steam) legacy-client symbols — `DDL_GetUInt` (142521F30), `DDL_MoveToIndex` (142522450) and neighbours — do
  not exist as separate functions on the Store build: both addresses fall inside one 0x30E3-byte function (1425200B0)
  under the same control-flow flattening as the snapshot path. Verifying the host-sent array index and bit offsets
  are bounded needs the same deobfuscation pass, so the DDL value path joins the delta-entity reader as reconstruction
  work rather than a spot-read.

- **Audit status (2026-12-20).** The surfaces that can be cleared by reading them have been: `callvote`/`vote`, the
  reliable server-command receive path, every typed server-command handler (clean except the non-reachable B0110), and
  the snapshot *configstring* path. What remains — the snapshot *delta-entity/baseline* reader and the DDL *value*
  readers — is inlined into obfuscated functions (`CL_ParseSnapshot` and 1425200B0) and is a dedicated deobfuscation/
  reconstruction effort, not further spot-reading. Host-sent script/Lua state (T7-S11) and T7-S12 remain open; peer
  identity (T7-S13) is deferred by decision.

- **T7-S11 (script/Lua state), T7-S12, T7-S13:** still open as listed above; not claimed fixed by this pass.
