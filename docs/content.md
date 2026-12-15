# Content packages: what makes a mode available

The Store build ships its modes as Store content packages. The base package (R2 `bo3/DUMP/`) has the front end and
core zones only; Multiplayer, Zombies and Campaign each need their package. The front end greys a mode out until its
package is owned and installed.

## How the game decides

Three add-on products (store ids at 142ED77A8), each with an owned flag (1548A852A + i) and an installed flag
(1548A852D + i):

| i | store id | front-end checks (Lua functions in core_frontend; their C bindings) | mode |
|---|---|---|---|
| 0 | 9N7LLT9RG1V8 | `IsMpInitialStillDownloading` (1420E6090) | Multiplayer |
| 1 | 9P0MP154GX38 | `IsZmInitialStillDownloading` (1420E60D0), `IsCpStillDownloading` (1420E6110) | Zombies, Campaign |
| 2 | 9PKC2P3ZX5K5 | none found | |

`GetCurrentModeDownloadProgress` (1420D67F0) reads the same flags per session mode.

- **Owned**: `XStoreQueryEntitledProductsAsync(context, durables, 25)` (141EED210 -> 141EED1D0 -> 141EED110), whose
  `XStoreEnumerateProductsQuery` callback (141EED000) sets the flag for each listed product; or a valid package license.
- **Installed**: `XPackageEnumeratePackages(Content)` (142920B70, at startup in 142222B50 and again from the thread
  14291F9C0 while any product isn't installed) calls 141EED310 for each package; for one of the three store ids it
  acquires the package's license (`XStoreAcquireLicenseForPackageAsync`, 141EED2C0 sets owned from
  `XStoreIsLicenseValid`), and if owned mounts it (`XPackageMountWithUiAsync`; 141EED5E0 keeps the mount path at
  142ED6DD8 + i) and sets installed. 141EED4E0 looks a file up in the installed packages' mount paths (the zone loader
  uses it, 1414A2FF0).

Slot orders: xodus-gaming/xgameruntime-docs (`COM/XPackageImpl`, `COM/XStoreImpl`). The game asks for XPackageImpl
with IXPackageImpl3 (e2a4734b-2f4a-456d-aa8f-d065e04fb209) and XStoreImpl with IXStoreImpl5 (5c48dedf-...).

## The offline runtime's answer

`enhanced/offline/gdk_store.cpp` (in the package's `xgameruntime.dll`, with `T7_ENHANCED_LOCAL_PACKAGE=1`): a package
is installed when its files are in the game folder (`zone\mp_common.ff` for Multiplayer; `zone\zm_common.ff` or
`zone\cp_common.ff` for Zombies and Campaign) and mounts at the game folder, and its license is valid. Both mode
products are entitled whether installed or not: they are the full game's. The game calls a player who owns the
multiplayer product without the other a Multiplayer Starter Pack owner (`IsStarterPack`, 142222BF0: owned[0] and not
owned[1]), capped at level 55 with "Purchase a Full Upgrade". Nothing is bought, downloaded or checked with a service; every other Store call (prices, purchases,
consumables, UI) answers E_NOTIMPL. Tested by `tests/direct/gdk_package.py`.

The package object used to answer E_NOINTERFACE: its IXPackageImpl3 constant had wrong bytes (and its test the same).

## The multiplayer files

Not in the Store dump. R2 has a Steam install's:

- `bo3/dedicated_server/UnrankedServer/zone/`: `mp_common.ff`, `mp_nuketown_x.ff`, `mp_patch.ff` and their `en_`
  zones (the server's `copydedicated.bat` copies them from a game install's `zone\`), plus `.fd` files the Store build
  doesn't use (no zone header names external data);
- `bo3/t7_full_game/zone/`: their `.xpak` image packs and `snd/` sound banks.

Their headers are the Store format (version 0x251, PC, zlib) and their signatures verify with the exe's key. The exe
accepts 13 archive checksums (1414A2CA0): `mp_common`/`mp_nuketown_x`'s (7ec26b82...) is one; Steam's newest
patch zones (`mp_patch`, `core_*`: 3a5725b4..., changelist 0x2B4CF6) are not.

## In the game

With `mp_common`, `mp_nuketown_x` and their `en_` zones in `zone\`: Multiplayer is selectable on the online main
menu, without the Starter Pack banner. Selecting it starts loading the multiplayer zones and stops with
"ERROR: Could not find zone 'en_mp_patch'": the mode needs `mp_patch` and `en_mp_patch`, and the Steam ones in R2 are
from a patch (archive checksum 3a5725b4..., changelist 0x2B4CF6) whose checksum this exe doesn't accept. The Store
build's own `mp_patch.ff` and `en_mp_patch.ff` come with its Multiplayer package.

The local completions keep their status after their result is taken (XAsyncGetStatus answers it, as the GDK's does):
the entitled-products callback (141EED1D0) checks it before listing the products, and without it the game saw no
products and called the player a Starter Pack owner.
