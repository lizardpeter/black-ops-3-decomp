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
directly. It resolves the LSG host (`lsg.2705.dev.demonware.net`, selector 149F941D0) with
`bdPlatformSocket::getHostByName` (1429C4620), which P0004 makes find nothing, so the log-on retries from there. That
is where the next step starts: the LSG connection.

## Still to map

- The login queue's HTTP exchange, if a reply ever needs it (`bdLoginQueue`: PUT/GET/DELETE
  `https://{t7,ops3}-pc-qbl.*.demonware.net:<port>/v1.0/title/<title>/queue/<queue>/member/<user>`, DW-Server-Ticket and
  DW-Client-Ticket headers). The service accepts the hosts but doesn't answer the queue yet (503).
- The LSG connection: `bdLobbyService::connect` (142986A20), `bdLobbyConnection`, the hello / protocol version check
  ("doesn't support this client's protocol"), the ticket frame, and the task frames' encryption (the library has
  `bdCypher3Des`, `bdCypherAES`, `bdHMacSHA1`, `bdHMacSHA256`, `bdHashTiger192`).
- Which lobby tasks the front end needs before the main menu: storage (the profile's files), stats, publisher files
  (`Live_LocalClient_StorageAndStats_Ready` 141F000B0), as BO2's service answers.

## The plan

As BO2: redirect the leaves (host lookup to loopback for the auth, queue and LSG hosts only; the stream socket to the
service's own loopback port; the HTTP worker answered in process), and serve auth, queue and lobby from a service in
the enhanced DLL, with the profile's files in the game's folder. Nothing else reaches a network.
