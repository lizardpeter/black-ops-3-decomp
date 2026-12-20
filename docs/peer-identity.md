# Peer identity (T7-S13)

**Status: deferred (2026-12-20).** Peter has read the options below and parked the decision to come back to later.
Nothing here is wired into the engine yet, so until it is decided and built, a player in a match can claim another
player's id, and anyone who can send the game a packet reaches its parsers. Don't play with untrusted peers until
then. When this is picked up, start from the three questions at the end; the recommendation stands (A first, then
C, with Monocypher).

The question: when a packet or message arrives, how does the enhanced build know which player sent it? The original
can't tell. Every lobby and instant message carries the sender's XUID as a claim, and the only checks are counters
and checksums anyone can reproduce. Several fixes already made work around this one message at a time (B0091: an
info response must come from the xuid that was asked; B0089: stats commands must come from the server's address).
This note is about fixing it once, below all of them. It needs a decision; nothing here is built yet beyond what
already exists.

## What exists

- **A local identity** (`enhanced/direct/profile.cpp`): a 64-bit id and a name, from the game folder's
  `players\profile.json` (made on the first start with a random id and "Unknown Soldier") or from `+direct_player
  <16hex> "<name>"`. Self-asserted: anyone can type anyone's id.
- **A keyed transport** (`enhanced/direct/transport.cpp`, `wire_auth.h`, wire v3): IPv4 UDP with one shared
  128-bit key (`T7DirectSetKey`). Every packet carries a SipHash-2-4 tag over its header, a sequence number and
  its data, bound to the sender's direction (client or server) so a packet can't be reflected back. A replay window
  drops repeated sequence numbers. It is tested (`tests/direct/run.py`) but **not wired** into the engine's packet
  path (`docs/local-runtime.md`, step 3).

With one shared key, a packet proves the sender knows the key, not which player it is. Anyone in the match can
still claim to be anyone else in it.

## Options

**A. One shared key per match (what exists).** The host picks a key and gives it to the players out of band (a
launch argument, a chat message). Packets from outside the group are dropped at the transport, before any parser
sees them. That alone would have stopped most of the bugs found so far for strangers, since nearly all of them
needed only the ability to send the game a packet. It doesn't stop a player in the match from impersonating
another, and anyone given the key can give it on.

**B. A key pair per player.** Each player generates a signing key (Ed25519) once; their id is derived from the
public key, so it can't be typed in by someone else. Joining, a player proves the key is theirs by signing a
challenge from the host; the host remembers public keys it has seen (trust on first use, or a friends list you keep).
Identity is per player and can't be forged, but a key alone doesn't protect the packets that follow.

**C. B plus per-player session keys.** During the B handshake, the host and each player agree on a session key
(X25519) and use it as the transport's key for that peer. Every packet then proves which player sent it, and the
host can tie each engine-level sender (the XUID or client number in a message) to the peer it arrived from and drop
anything that claims otherwise. This is the full answer to S13.

B and C need a small, auditable crypto library. Monocypher (single file, BSD-2-Clause or CC0, Ed25519 and X25519)
fits the repo's rules: it would go in `enhanced/` only, never the faithful build.

## Recommendation

Wire **A** into the engine first. It already exists and is tested, it's the step that has to happen anyway (the
transport isn't connected to the game yet), and it removes the whole "any stranger who can send a packet" class at
once. Then build **C** on it, which replaces the shared key with per-player keys from a B handshake, and finally bind
the engine's sender claims to the authenticated peer.

What to decide:

1. A first, then C (recommended), or go straight to C?
2. How players get the match key for A, or trust each other's keys for C: typed or pasted, a friends list file, or
   trust on first use?
3. Whether Monocypher is acceptable for B/C, or another library.
