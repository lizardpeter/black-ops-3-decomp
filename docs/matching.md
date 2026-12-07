# Matching the Store build to its reference builds

`tools/match/match.py BlackOps3_Steam BlackOps3_MSStore` gives Store functions the identity of Steam functions,
with method, confidence and evidence per pair, in `analysis/BlackOps3_MSStore/match/functions.tsv`. Content only,
never position: the two builds use different compilers (VS2012 vs VS2019 with LTCG) and different layouts. The
matcher and its stages come from ghosts-decomp (its docs/matching.md has the method and its ground-truth
validation); the Steam build is the reference here because it has names (records/names.tsv, from the BOIII
client), not because it has symbols.

Run with the unpacked Steam image in `.work/originals/` (docs/arxan.md).

## Fix for BO3

The Steam exe has two `.text` sections (the game's and Arxan's). The matcher picked sections by name and so
disassembled Arxan's: no string or constant match on the Steam side. It now reads function bytes from the mapped
image and scans every `.rdata`/`.data` section.

## Result

After both builds were re-analysed with tools/ghidra/CreateTableFunctions.java: **12,835 of the Store build's
41,932 non-thunk functions matched** (30.6%), each to a different Steam function.

| method | pairs | first run (before table functions) |
|---|---:|---:|
| string | 2,920 | 2,911 |
| constant | 204 | 201 |
| named (registrations, data tables) | 2,394 | 1,804 |
| callee propagation | 3,478 | 3,466 |
| caller propagation | 3,839 | 3,842 |
| total | 12,835 | 12,224 |

The percentage fell because the Store build gained 5,000 functions; most of the new ones are reached only through
tables, and the named stage pairs 590 more of them.

## How good it is

There is no ground truth for this pair (neither build has symbols), so precision is unmeasured. Two checks:

- **Call-graph consistency.** For a matched pair, a matched callee on the Store side should map to a callee of
  the Steam function. It does for 77.2% of 39,732 such edges (caller 87.6%, callee 83.5%, constant 74.7%,
  string 67.9%, named 61.6%). This is a lower bound on agreement, not an error rate: LTCG inlines many callees in
  the Store build, so a correct pair can still have edges that don't line up.
- **Spot checks** of named pairs read right: Lua functions match on their registered names, `DB_LoadXFile` on its
  "Error loading fastfile" string, `ClientCommand` on its command strings.

On Ghosts, the same matcher was validated on two symbol builds (docs/matching.md there). Before relying on a
match here, check its evidence.

## Names carried to the Store build

`tools/match/carry_names.py BlackOps3_MSStore --write` turns the pairs whose Steam function has a name in
records/names.tsv into names.tsv rows for the Store build: 1,956 functions (1,623 before the table functions), each with method
`boiii-free symbols+match:<method>`, the lower of the two confidences, and evidence naming the Steam function and
the match. A Store function named by any other method keeps that name. Re-run it after re-matching or after new
Steam names.

## The PS4 symbol builds as references

The PS4 prototype ELFs (docs/builds.md) have their own symbols, so a pair with one of them names the Store function
with Treyarch's name. Both analysed configurations are references:

    python3 tools/match/match.py PS4_Beta_Ship BlackOps3_MSStore
    python3 tools/match/match.py PS4_Beta_Release BlackOps3_MSStore

with the ELFs in `.work/originals/` as `<build>.exe` (the matcher reads PE and ELF alike). Each run replaces only
its own reference's rows in `analysis/BlackOps3_MSStore/match/functions.tsv`.

| reference | pairs | string | constant | named | callee | caller |
|---|---:|---:|---:|---:|---:|---:|
| BlackOps3_Steam | 12,846 | 2,920 | 204 | 2,439 | 3,482 | 3,801 |
| PS4_Beta_Ship | 4,427 | 1,911 | 78 | 1,297 | 610 | 531 |
| PS4_Beta_Release | 4,038 | 2,457 | 40 | 403 | 594 | 544 |

The three references together cover 13,700+ Store functions; the PS4 builds add about 880 the Steam reference
does not reach.

### What changed in the matcher for them

- **Registrations** (`named`): clang initializes `{name, function}` statics in a static constructor that loads the
  next entry's string before storing this entry's function, so pairing a string with the nearest loaded function
  was off by one entry (ProfileFloat named ProfileString's function). Pairs now come from what is passed to one
  call, or from neighbouring stores of a string and a function (to statics, or to a stack array built for one
  call), with each register's lea'd value tracked across branches until something overwrites it. Precision of
  `named` against the Store's existing names: 983 of 984.
- **Propagation across compiler families.** Clang and MSVC inline different helpers, so after the strong matches
  the leftover callee of a pair is often a different function (`I_stricmp`, inlined everywhere on the PS4,
  paired with whatever the PS4 function left over). From a reference of the other family, a propagated pair must
  be within 2x in size, have a similar number of callers, and share a constant when both use distinctive ones.
  That took callee/caller precision on the checkable pairs from about 60% to 15 of 18.
- **Constants on a base-0 image.** The PS4 ELFs load at 0, so "an immediate inside the image is an address"
  dropped every constant below 264 MB; there, only an immediate naming a string or function counts as an address.

### How good it is

The two kinds of reference check each other: where both name a Store function, the Steam reference's BOIII
name and the PS4 symbol agree for 1,088 of 1,120 (97%, ignoring case and `hks::` qualifiers). Most of the rest
are inlining differences: the unique string lives in a caller on one build and in the callee on the other (Ship
inlines `CG_AddPlayerWeapon_ViewModel` into `CG_AddPlayerWeapon`; Release does not). Ship and Release agree on
3,057 of 3,128 shared targets.

### Names carried

`carry_names.py` carries a symbol reference's names as `<ref> symbols+match:<method>`. An original symbol wins over
a BOIII name carried from the Steam build for the same function; between two symbol references, the higher
confidence, then the function closest in size (the same function, not the one that inlined it). Authored rows
always win. Result: **6,110 carried names; 6,311 named Store functions**, 4,570 of them with Treyarch's own name.

Three identifications the reconstruction calls through (`hks_obj_tonumber`, `R_StoreWindowSettings`,
`Live_GetConnectivityInformation`) were carried names that the stricter matcher no longer reproduces; their
differential tests fix them at those addresses, so they are now authored rows (method `behaviour`). The
reconstruction now resolves every symbol it uses (no traps).

Many BOIII names differ from Treyarch's: `DB_RegisterDevKeyServerDvars` is `DB_KeyFetch_Frame` in the PS4
symbols, `Dvar_RegisterBool` is `Dvar_RegisterBool_f`, Lua method names are lower camel case
(`UI_LuaCall_UIElement_setBlur`). Renaming the reconstructed functions to the original names is follow-up work.
