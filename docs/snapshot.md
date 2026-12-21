# The client snapshot parser (CL_ParseSnapshot) — reconstruction plan

The host→client snapshot parser is the last large unreconstructed receive surface and the remaining open item in the
security audit (docs/t7-security-audit.md). This doc is the plan for reconstructing it and records what the PS4
reference already tells us about its safety.

## Why it is different from the rest of cl_parse

`src/client/cl_parse.cpp` already has `CL_ParseServerMessage` (141415E70) and `CL_ParseGamestate` (1414153C0),
each reconstructed and differential-tested against the **Store** target directly, because they are ordinary
non-inlined functions there. `CL_ParseSnapshot` is not like that:

- On `BlackOps3_MSStore` it is **0x58a08 bytes** at 1414168F0 — the entity-bitfield, delta-entity, baseline and
  configstring readers are all inlined into it and wrapped in the build's control-flow flattening (the `nobaseline`
  string resolves inside it at ~14142CC9C amid `CMP EDX, <random const>` dispatch). There is no separate leaf
  function in the retail target to differential-test against.
- `test_cl_parse.py` therefore **fakes** `CL_ParseSnapshot` (and `CL_ParseGamestate`'s snapshot calls) rather than
  entering it.

So the snapshot path cannot follow the usual "reconstruct the leaf, differential-test it against the Store build"
pattern. It must be done **reference-first** against a clean build.

## The reference: PS4_Beta_Release

The PS4 beta builds are not obfuscated and ship full symbols (analysis/PS4_Beta_Release/pdb/, 68k functions with
names, source files and line numbers). On PS4 the snapshot path is a clean set of separate functions, with the
original source file/line:

| PS4 addr | function | size | source |
|---|---|---|---|
| 00033FF50 | `CL_ParseSnapshot` | 5362 | client_mp/cl_parse_mp.cpp |
| (within above) | `CL_ParsePacketEntities` | — | cl_parse_mp.cpp |
| 000341500 | `CL_DeltaEntity` | 320 | client_mp/cl_parse_mp.cpp:58 |
| 000A579E0 | `MSG_ReadEntityIndex` | — | qcommon/msg.cpp:1871 |
| 000A5B1D0 | `MSG_ReadDeltaEntity` | 43 | qcommon/msg.cpp |
| 000A5F430 | `MSG_ReadDeltaEntityStruct` | 2200 | qcommon/msg.cpp |

(5 KB vs 362 KB: the Store monster is these plus everything they call, inlined.)

PS4 is x86-64, the same architecture family as the retail x64 target, so the logic maps directly.

## What the reference already shows about safety

Read from the PS4 reference (not yet reconstructed, so recorded here as audit findings, not as `matches`):

- **Entity number is a 10-bit-ish field.** `CL_ParsePacketEntities` reads each entity number with
  `MSG_ReadEntityIndex(msg, 10)` (cl_parse_mp.cpp:427). That function (msg.cpp:1871) has three encodings: an
  absolute 10-bit read (0..1023), an increment (`lastEntityRef + 1`), and a 4-bit delta (`lastEntityRef + 0..15`).
  `0x3ff` (1023) is the end-of-entities sentinel (cl_parse_mp.cpp:443).
- **Storage uses masked ring indices, not the entity number.** Parsed entities are written to
  `parseEntitiesBuf[(parseEntitiesIndex + i) % size]` (cl_parse_mp.cpp:~483) — a modulo-masked ring — and old
  entities are read under `i < frame->numEntities`. The entity number (`newnum`) becomes the `entityState.number`
  **data** field; it is never used as a raw array index in the parser. So even the relative encodings, which add to
  `lastEntityRef` without re-masking, cannot drive an out-of-bounds access in the snapshot parser itself. The loop
  also asserts strict ordering (`oldnum < newnum`).
- **Baseline number has its own bound.** The binary keeps the stock strings `Baseline number out of range: %i`
  (142F04A19) and `Bad entity type: %i` (142EF5C81); the baseline index guard is where a `newnum`-indexed baseline
  lookup would be checked. Confirming it on the Store build is part of the reconstruction.

Net: the delta-entity **storage** path is structurally safe in the reference. The remaining questions — the baseline
index bound, and that the Store build's inlined copy preserves these masks — are what reconstruction will settle.

## Plan (leaf-first, reference-first)

1. **Infrastructure first (the real first task):** wire `PS4_Beta_Release` as a differential-testable reference.
   Its symbols exist in analysis/ but `target.toml` registers no `map`/`pdb` for it, so `reference_build()` falls
   back to the Store target. Register the PS4 symbol source and confirm the Unicorn harness loads the PS4 ELF and
   runs an x86-64 function from it (start with a trivial leaf to prove the setup).
2. **Reconstruct leaf-first against the PS4 reference, each with a differential test:**
   `MSG_ReadEntityIndex` → `MSG_ReadDeltaEntityStruct` → `MSG_ReadDeltaEntity` → `CL_DeltaEntity` →
   `CL_ParsePacketEntities` → `CL_ParseSnapshot`.
3. **Verify the Store target matches by behaviour** at the `CL_ParseSnapshot` boundary (the only callable unit in
   retail), feeding crafted snapshots, since the leaves are inlined there.
4. **Record** the entity-number, baseline and field-count bounds as audit results in docs/t7-security-audit.md, and
   file any missing bound as a bug for the enhanced build.

Until this is done, the delta-entity/baseline part of the snapshot path stays **not claimed clean** (the
configstring sub-path is already cleared — see the audit doc).
