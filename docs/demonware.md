# Demonware log-on in the Store build, and the local service it needs

After the title screen ("Press ENTER to Start"), the front end waits for the player to be logged on to Demonware
before it opens the main menu; with Demonware cut (P0004, P0005, P0006, P0023), it shows the loading spinner for
good. BO2 and MW3 got past the same point with a Demonware service inside the enhanced DLL (BO2:
`enhanced/demonware/`, docs/enhanced-build.md "Local Demonware service"; MW3: `enhanced/DW/local_demonware.cpp`,
docs/online.md). This is the map of BO3's log-on for its own version. BO3's Demonware library is newer than either
(`code\libs\DemonWareGDK`, built for Xbox One): auth is JSON over HTTPS, there is a login queue, and the lobby (LSG) is
reached with tickets from the auth reply.

## The log-on state machine

`141ED50D0`, per controller, on the netchan-owner / Live user struct (`PTR_DAT_1433614d0[controller]`, state at
+0x34, retry count +0x144, retry time +0x148):

| state | what |
|---|---|
| 0 | failure: drops the auth object, counts a retry, waits 3 s, then 10 s, then 60 s (state 7) |
| 1 | waits; for controller 0 goes to 2 once the signed-in user is ready |
| 2 | creates the `bdAuthXboxOne` object (`1429A3920`, host selector 149F935D0 = `auth3.prod.demonware.net`, port 443) and calls `authorizeXBoxOne` (`1429A39E0`) for the GDK user handle (1548F76C0) |
| 3 | `141ED4CA0`: polls the auth object; on HTTP 200 and auth status 700 (`BD_NO_ERROR`) hands the tickets to the login queue (`141506F40` object, vtable +0x10) and goes to 4 |
| 4 | `141ED4AE0`: the login queue (`bdLoginQueue`, `1429A1310` joinQueue): status 0x22C4 then 1 = waiting (polls at the interval it gives), 2 = admitted, the LSG ticket to `141ED4750` |
| 5 | `141ED4F10`: creates the `bdLobbyService` (`142984C70`), connects (`142986A20` connect); status 2 = connected → state 6 and the lobby's tasks start (`142390DF0`) |
| 6 | connected: pumps the lobby (`LiveConnect_LobbyPump` 141ED4250) |
| 7 | waiting to retry; past the retry limit (a dvar) → 8, failed |

## Auth (state 2 and 3)

`authorizeXBoxOne` sets task 0x2C and creates an Xbox token request for the user (`1429BBD10`: the GDK
`XUserGetTokenAndSignatureAsync`, slot 23 of XUser, for the auth URL). The offline runtime refuses that slot, so the
log-on fails at state 2 and retries. The request is an HTTPS POST to `auth3.prod.demonware.net` (`/auth/?client=%s`),
through `bdHTTP` (WinHTTP worker, cut by P0006).

The reply (`bdAuth` reply parser `14299FB60`, task 0x2D) is JSON and must have:

- HTTP 200;
- `auth_task` (matching the request), `code` 700;
- an `X-Signature` header: an RSA signature over the body, checked against a public key built into the exe
  (142DD7790, 0x126 bytes). A local service can't produce Activision's signature, so **the enhanced build must replace
  this check** for its own service's replies (the reply parser, or the verify step `142D0C9B0`), never for anything
  else;
- `iv_seed`, `client_ticket` (base64, decoded to the size the task gives, 0x80 here) and `server_ticket` (base64,
  0x80 bytes);
- for Xbox One (`processPlatformData` `1429A3D30`): `extra_data`, a JSON string with two short fields
  (142DD8B50, 142DD8B54) and `extended_data`; optionally `identity`.

The client ticket's first word is its magic, 0xEFBDADDE: a ticket that already starts with it is used as it is,
otherwise it is decrypted with the `iv_seed` (vtable +0x30). Its fields then fill the auth object (title, user, the
session key, ...): "Cross Authentication completed".

## The local service, so far

Auth works in process. With the enhanced package the log-on goes:

1. `XUserGetTokenAndSignatureAsync` (XUser slot 23) for the auth URL: the offline runtime returns a placeholder token
   and signature (`gdk_local_user.cpp`), only for `https://auth3.{prod,dev}.demonware.net`. They are not credentials
   for anything; the local service doesn't read them.
2. The HTTP worker (P0006) opens its session only on the package's `winhttp.dll`, the local service
   (`enhanced/offline/winhttp_stub.cpp`, P0023): it checks for that DLL's `T7LocalDemonwareService` export first.
3. Before each request the worker asks `XNetworkingQuerySecurityInformationForUrlUtf16Async` (XNetworking slots
   0x58/0x60/0x68) for the URL's certificate pins. The offline runtime answers for the local service's hosts only: TLS
   1.2, no pins (no certificate is ever presented in process). Any other URL is refused as before.
4. `POST https://auth3.dev.demonware.net:443/auth/` (the build picks the Development environment). The body is JSON
   with every number as a string: `{"auth_task": "44", "iv_seed": "...", "title_id": "2705", "identity": "...",
   "extra_data": "{\"version\": \"0\", \"token\": ..., \"extended_data\": true}"}`.
5. The service replies 200 with `auth_task` 45 (the request's + 1: the parser's only caller passes 0x2D), `code` 700,
   `iv_seed`, a plain `client_ticket` and `server_ticket` (0x80 bytes each, magic 0xEFBDADDE, so no decryption: title,
   issue and expiry times, the local player's id and name, and a session key made once per process), and `extra_data`
   `{"dpi": <40 hex digits>, "sbx": "RETAIL", "extended_data": "{}"}`. The `X-Signature` header is a fresh random
   256-byte token; the enhanced `bdRSAKey::verifySignatureSHA256` (P0054) accepts it only through the service's
   `T7LocalDemonwareVerifyReply`, which matches token and body against the replies it made in this process.
6. Demonware logs "Auth traffic verified" and "Cross Authentication completed".

State 3 then skips the login queue: the auth object's vtable +0x18 returns false for this reply, so `141ED4750` runs
directly: it resolves the LSG host (`lsg.2705.dev.demonware.net`, selector 149F941D0) and connects.

7. `bdPlatformSocket::getHostByName` (P0004) resolves the two LSG host names, and only those, to 127.0.0.1 when the
   local service is there; nothing is looked up.
8. `bdPlatformStreamSocket` (P0005) is the service's in-process lobby (`enhanced/offline/demonware_lobby.cpp`,
   `T7LocalLobby*`): connect to 127.0.0.1 port 3074 succeeds, bytes move in process, no socket is made.
9. Protocol 210, as MW3's local Demonware: hello (BO3 asks for frames up to 0x1FFFE bytes), challenge, the client's
   auth frame for title 2705 with the server ticket the auth reply issued and a proof from its session key; "Completed
   authentication procedure. Connected to MatchMaking.", "Received LSG connection ID".
10. Lobby tasks. Answered so far: `bdAntiCheat::reportExtendedAuthInfo` (service 0x26 task 6; the log-on disconnects
    after a few failures of it) and `bdTitleUtilities::getServerTime` (0x0C task 6). The rest get
    BD_SERVICE_NOT_AVAILABLE and are logged as `lobby: service <hex> task <n>`.

With the connection up, the front end loads `core_frontend` (the main menu's zone). The tasks it asks for (names
from the PS4 beta's symbols, or the Store build's log strings):

| service/task | what | the service |
|---|---|---|
| 0x26/6 | `bdAntiCheat::reportExtendedAuthInfo` | success, no results |
| 0x0C/6 | `bdTitleUtilities::getServerTime` | the time |
| 0x32/3 | `bdContentStreaming::listAllPublisherFiles` | none |
| 0x5F/1 | `bdPublisherVariables::retrievePublisherVariables` (title 2705) | none ("Couldn't access majorVersion in namespace[client]") |
| 0x44/1 | `bdRichPresenceService::setInfo` | success |
| 0x43/6 | `bdEventLog::initializeFiltering` | none |
| 0x0A/21 | `bdStorage::getPublisherFile`: `keys.txt`, `en_core_ffotd_tu32_593.ff`, `playlists_tu32.gz`, `motd-english_tu32.gz`, `featured_cards-english_tu32.gz` | `publisher\<name>` next to the exe, else the local playlists (P0055) or BD_NO_FILE (1000) |
| 0x0A/12, 0x0A/10 | `bdStorage::getFile`, `uploadFile`: the player's files | `players\demonware\<sha1 of the name>` |
| 0x60/1 | `bdDDL::verifyDDLFiles` (MD5s of `gamedata/storage/storage_validation.csv`'s definitions) | success: its results (`bdDDLDefinitionChecksum`) have no deserializer, so success says they're current |
| 0x1B/3 | `bdDML::getUserHierarchicalData` | one `bdDMLHierarchicalInfo` (deserializer 1429BC820 and its caller): "Local", nowhere, UTC |
| 0x04/3 | `bdStats::readStatsByEntityID` | no rows (no stats kept yet) |

With all of these answered the front end settles into a steady loop: rich presence (0x44/1), event-log filtering
(0x43/6), stats (0x04/3) and `playlists_tu32.gz` again about every 30 s, with the player's file (0x0A/12) asked once.

**Playlists.** `playlists_tu32.gz` is signed: the publisher-file table (1433611D0, 0xC0 per entry: playlists, motd,
featured_cards, experiments) hands it, inflated (zlib or gzip; content larger than its packed form must end with a
trailer, magic 0x11292012), to `LiveStorage_VerifyPublisherFile` (141FBA790), which reads the first line as 6
characters and a base64 RSA signature over the Tiger hash of the rest, then gives the text to
`Playlist_ParsePlaylists` (14236C870), which marks the playlists fetched (143361278, tested by matchmaking and the
playlist UI). When `publisher\` has none the service makes one: a random-token first line, then `version 1` (no
gametypes or playlists yet; the grammar is the PS4 beta's `ui/ui_playlists.cpp`: `version`, `gametype`, `playlist`,
`script`, `rule`, `name`, `category`, ...), zlib-stored so it needs no trailer. P0055 accepts exactly that content.
The front end stops asking for it.

After "Press ENTER to Start" the game trades its lobby ticket for an Umbrella (single identity) access token:
`bdUmbrella::authenticate` (14299DD60), `POST https://dev.umbrella.demonware.net/v1.0/tokens/lsg/?client=treyarch-cod-ops3-wingdk`
with `{"ticket", "initialVectorSeed", "titleID"}`. The service answers it (`bdUmbrellaAccessInfo`, deserializer
1429BC9F0: `accessToken` string, `expires`, `umbrellaID`) with a local random token and the local player's id; the
offline runtime's certificate-pin answer covers the Umbrella hosts too. Before, it failed and retried every ~26 s.

Still open after Enter: the dialog (readable with the patched wined3d, docs/enhanced-build.md) is "NOTICE: Cannot
connect to Call of Duty: Black Ops III online services. ... Error Code: A.B.C.-.-.F.-.H.I.-.K.-.-.N.-.-.-.-.-.-.U.-.W.X.
-.-.-.-.-." with Play Offline and Retry. The code is the online-readiness bitmask of 141F00270 (the PS4 beta's
`Live_GetConnectivityInformation`, live/live.cpp): one letter per bit that is set (`A` + bit, `a`.. from bit 26), and
the front end goes online only when every bit of its required mask (0x1FF123DE, less bit 2 for a signed-in sponsor,
less bits 25/26/27 under dvar conditions) is set. Set: not a guest (A), signed in (B), signed in to Demonware (C),
the fast file of the day (H), playlists (I), time synced (K), geolocation (N), publisher variables (U), W, X. Missing,
with the beta's names where it has them:

| bit | letter | what it tests (Store build) | beta name |
|---|---|---|---|
| 3 | D | 141FADF30(controller, 2) | `LiveStats_Core_Ready` |
| 4 | E | an entry of the table at 143361094 (6 entries of 0x30) not marked | `LiveStats_Loadouts_Ready` |
| 6 | G | the Demonware net status 1430F7E7C == 8 | `g_dwNetStatus == DW_NET_STARTED_ONLINE`: bdNet, Demonware's UDP layer. Now served: see "bdNet" below |
| 9 | J | 1548F776E | `LiveStorage_ValidateFFOTD`: set (141FBB4E0) only when the fast file of the day has loaded as a zone (flag 0x2000, state 3 or 4). See "The fast file of the day" below |
| 16 | Q | 1549196EC >= 4 | `Live_Qos_Finished`: QoS starts (141FB3DA0, after fetching the publisher file `qosconfig4.csv`) only after J and 154A8C744, so it waits on the fast file of the day |
| 21 | V | 14234EBC0(controller, 3 and 5, and 2 and 4 unless 158A58664) | (newer than the beta) |
| 24 | Y | 14B61DD10 == 4 and 14B60A47C == 3 | (newer) |
| 25, 26 | Z, a | 1548F744F; 1548F776C[controller] (masked off by dvars 148D06938, 148D06928) | (newer) |
| 27 | b | dvar 148DE3D58 off, or the controller's flags at 14C7132C3/C4 | (newer) |
| 28 | c | Demonware ready, the fast file of the day, its validation, playlists, and dvar 148D06920 off | (newer) |

## bdNet

bdNet (`bdNetImpl`, started by 1414F7F00 with the four `stun.{us,eu,au,jp}.demonware.net` hosts) is Demonware's UDP
layer: a socket, UPnP, then IP discovery and NAT type discovery against the STUN hosts; it reports itself started
(status 2, so `g_dwNetStatus` 7 -> 8 in 1414F8F50) once both finish. Its socket is the local service's
(`enhanced/offline/demonware_datagram.cpp`, through P0004), and the STUN hosts resolve to that service's discovery
servers (127.0.0.2, and 127.0.0.3 as the second server). Their protocol is Demonware's own, read from the PS4 beta's
DWARF-named `bdIPDiscoveryClient`, `bdNATTypeDiscoveryClient` and their `bdPacket` classes (the header of that file
has the layouts). One difference in the Store build: its test 2 request is 3 (`sendForTest2` calls 1429E3D40 with 3),
the beta's 1. The servers answer as an open NAT does. In the game: `Public IP discovered: 127.0.0.1:27017` (bdNet
binds 27017), UPnP times out (no device, as at home without one), NAT discovery finishes. The online check's error code
then reads `A.B.C.-.-.F.G.H.I.-.K.-.-.N.-.-.-.-.-.-.U.-.W.X.-.-.-.-.-.`: G is set; D, E, J, Q, V, Y, Z, a, b, c remain.
Play Offline reaches the main menu (Campaign, Bonus; Multiplayer and Zombies greyed out: their content isn't installed). Datagrams to any other
address are dropped; between sockets of the process, 127.0.0.1 is a loopback.

## The fast file of the day

The publisher file `en_core_ffotd_tu32_593.ff` (asked for after the playlists) is a fast file, loaded from memory as a
zone (flag 0x2000). 141FBB4E0 decides by the enum dvar 0x2FE97835 (`disabled`, `fallback` (default), `enabled`):
downloaded, or with `fallback`/`enabled` a local `<zone>_tu32_593.ff` in the zone list; with neither it returns and J
(and so Q, which starts in 141FB3DA0 only after J, and c) never set. J is set once a zone with flag 0x2000 has loaded.

The service makes one (`enhanced/offline/demonware_fastfile.cpp`, served by getPublisherFile): an empty zone (an
XAssetList with no strings and no assets, 0x30 bytes) in the shipped files' format: the 0x248-byte XFile header
(the beta's `XFile`: version 0x251, PC, zlib, the shipped archive checksum and changelist), zlib blocks each with a
16-byte header (compressed, decompressed, aligned size, file offset), an end block and zero padding.

Every zone is signed. The loader's check (1414A1280, the beta's `DB_AuthLoad_End`) verifies an RSA-PSS signature
(SHA-256, salt 8, the key built by 14149E3D0) through `rsa_verify_hash` (1429F6160) over a 16000-byte checksum buffer:
the file name's characters, each four times, cycled, with the SHA-1 of every compressed block XORed in at
`((stream + 4 * n) % 800) * 20` (stream = block index % 4, n counting that stream's blocks from 1). This model verifies
the shipped `.ff` files with the exe's key. A failed check isn't reported: it adds 0x4000 to 147C79C0C. The service
can't sign with Activision's key, so it puts a random token in the signature and keeps the checksum buffer it
computed; the enhanced `rsa_verify_hash` (P0056) accepts exactly that token over exactly that buffer
(`T7LocalSignatureIssued`) and checks everything else as before. Tested: `tests/direct/demonware_fastfile.py` reads the
file back as the loader does and computes the buffer independently.

In the game: `Loading fastfile 'en_core_ffotd_tu32_593'`, the service's signature accepted, `Setting
en_core_ffotd_tu32_593 to XZONE_LOADED`; QoS then starts (`qosconfig4.csv`: none, so it finishes at once). The error
code reads `A.B.C.-.-.F.G.H.I.J.K.-.-.N.-.-.Q.-.-.-.U.-.W.X.-.-.-.b.c.`: J, Q, b and c set; D, E, V, Y, Z, a remain.
Lobby tasks still unanswered then: 0x50/132 and 0x50/204 (`ops3_wingdk`), 0x0F/2, 0x08/1, 0x68/1 (`en`), 0x04/1,
getFile `metplayers`, 0x0A/16 (`stats_fr`, `cp_savegame_online`, `craft_paintjobs_8`, `custom_games_7`), and the
publisher files `motd-english_tu32.gz`, `featured_cards-english_tu32.gz`, `keys.txt`, `pubupdate.dat`.

## The player's files, and the online menu

The online check's D (all ten stats files: `stats_mp`, `stats_cp`, `stats_cp_nightmare`, `stats_zm`, `stats_fr` and
their `_offline` copies; ids into the storage file table at 143384B70, which lists every storage file by name), E (the
six loadouts files, table 143361090) and V (the campaign save games, ids 2 to 5) wait on the storage files
(14234EBC0: an entry's state 1). The online ones come from Demonware: `bdStorage::getFiles` (0x0A/16: context, owners
(u64 id and account type), file names; one `bdFileQueryResult` each: owner, account type, name, u32 error, blob) and,
for a new player, back with `bdStorage::uploadFiles` (0x0A/18: context, owner, then per file name, blob, u32, bool).
The service answers getFiles from `players\demonware\<sha1 of the name>` (BD_NO_FILE for a file never uploaded) and
writes uploadFiles there. On first run the game asks for each file, finds none, makes fresh stats, loadouts, save
games and craft files, and uploads them.

Also answered: `bdStats::writeStats` (0x04/1), `bdKeyArchive::read` (0x0F/2: no keys), `bdMarketingComms` 0x68/1 (no
messages), `bdMarketplace` 0x50/0x84 and 0x50/0xCC (142981DD0, 142981F30; newer than the beta: nothing in the
inventory). With these the online check passes: Enter on the title goes to the online main menu (party leader, party
privacy open, NAT type Open, Play Offline offered instead of Play Online). Unanswered still: 0x8B/4 (`ops3_wingdk`) and
0x08/1; and the lobby connection once timed out and reconnected during the first run (bdLobbyConnection::pump).

## Still to map

- The login queue's HTTP exchange, if a reply ever needs it (`bdLoginQueue`: PUT/GET/DELETE
  `https://{t7,ops3}-pc-qbl.*.demonware.net:<port>/v1.0/title/<title>/queue/<queue>/member/<user>`, DW-Server-Ticket and
  DW-Client-Ticket headers). The service accepts the hosts but doesn't answer the queue yet (503).
- What each of the tasks above is and what the front end needs from it: storage (the profile's files), stats, publisher files
  (`Live_LocalClient_StorageAndStats_Ready` 141F000B0), as BO2's service answers.

## The plan

As BO2 and MW3, with one difference: no socket at all. The leaves are redirected (the HTTP worker to the package's
`winhttp.dll`, the LSG host lookup to 127.0.0.1, the stream socket to that DLL's in-process lobby, the datagram socket
to its in-process datagram network), and auth, queue, lobby and bdNet's discovery are served by that DLL, with the profile's files in the game's folder. Nothing reaches a network, and the
launcher's socket block can stay on.
