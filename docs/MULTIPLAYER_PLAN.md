# Up to 4 players: plan and status

Goal: stable online co-op for **up to 4 players** (host + 3 joins), built on the
KenshiCoop 2-player foundation. Order of work:

1. **2 players solid.** The default session size stays 2, and a 2-player session
   sends exactly the same traffic it always did.
2. **Player list instead of "the other player"** (protocol 56, done in this
   change). The host keeps a table of joins by player id, tells every join who
   is present, and relays each join's own state to the other joins.
3. **3-4 players verified in game.** Opt-in with `maxPlayers` until the items
   under "Still to fix / verify" below are done and tested.

## What protocol 56 changes

| Area | Before | Now |
|---|---|---|
| Player ids | `nextId++`, ids grow on every reconnect | Lowest free id in `1..maxPlayers-1`, so a reconnecting player gets their slot (and squad tab) back |
| Session size | Logged "3+ players unsupported" and carried on | `maxPlayers` (default **2**, max 4). Extra joins are refused with a "session full" reason |
| Who knows who | A join only ever saw the host | Host sends `PKT_ROSTER` on every admit/leave; joins get connect/leave edges for each other |
| Join state | Reached the host only | Host relays it to the other joins (see the table in `Wire.h`, `relayToOtherJoins`) |
| Spoofing | n/a | Host only relays a packet whose author id matches the join that sent it |
| Steam P2P | One tunnel peer | Host has one tunnel slot per friend (fake address `1.0.0.N`); later lobby members join the running session without a restart |
| Steam lobby | 2 members | `maxPlayers` members |
| Squad ownership | Join owns tab `{1}` | Player N owns tab `{N}` (re-resolved once the WELCOME gives the id) |
| Connect-push save | `LOAD_GO` to every join | Only to the player(s) who just joined, so others are not pulled through a reload |
| Shared wallet | One ack sequence (only works with one join) | Per-player ack (`MoneyPacket.ackSeqBy[]`) |
| Present flag | Any leave = "nobody here" (join re-enabled local saves) | Set of present ids; save suppression lifts only when nobody is left |
| Clock mapping | Never reset (ids were never reused) | Reset with the session, since ids are now reused |

Relayed (join-authored world state): entity batches, events, inventory and
world items, drops/pickups/claims, transfers and their acks, medical,
treatment, stats, factions, doors, buildings, deeds, fixtures, camera hints,
cell claims.

Not relayed: the handshake and clock probes, requests addressed to the host
(save/load/speed/spawn requests, save acks, load nacks, combat hits, money
deltas, join clock reports) and host-authoritative types.

## How to try 3-4 players (experimental)

* Every player needs the same build (protocol 56).
* The **host** sets the session size: `"maxPlayers": 4` in `coop_config.json`
  (or `KENSHICOOP_MAX_PLAYERS=4`). Joins don't need it.
* The host's save needs **one squad tab per player** (tab 0 host, tab 1 the
  2nd player, tab 2 the 3rd, tab 3 the 4th).
* Steam: use the F2 panel's friend picker to invite friends one by one. The
  first friend to accept starts the session; the others are added to it. The
  manual "paste Steam ID" path still connects only one friend.

## Still to fix / verify for 3-4 players

Found while reading the code. None of these affect 2-player sessions.

1. **Leave = full re-mint.** Any player leaving clears every proxy (there is no
   per-owner clear yet), and the remaining players' streams re-mint them. Works,
   but is a visible hitch. Add a per-owner clear.
2. **Game speed** keeps one `speedPeerReq_` and one `speedSeqSeen_` on the
   host, so with 2+ joins the latest request wins instead of the minimum, and
   one join's requests can be dropped as stale. Make both per player.
3. **Time sync** (`timeSeqSeen_`) has the same single-sequence pattern for the
   joins' clock reports.
4. **NPC streaming interest** follows one `peerCam_` on the host, so NPCs are
   streamed around whichever join sent the last camera hint. Track one per join.
5. **Save transfers** (`SAVE_BEGIN/FILE/DONE`) are broadcast to every join and
   `savexfer::noteAck` was written for one ACK. Check the ACK accounting with 2+
   joins.
6. **Cell claims / presence authority** were designed for host vs one join.
   Verify two joins standing in the same cell.
7. **Cross-owner transfers between two joins** (`INV_XFER` where neither side
   is the host). Verify the container hands resolve on the third machine.
8. **Regression harness** (`scripts/`) drives two clients. Extend it to 3-4.

## Tests

* `tools/netlink_loopback/run.sh`: runs the real `NetLink` as host + 3 joins
  over UDP on localhost (Linux, no game). Checks ids, roster edges, relay,
  no-relay of host-addressed requests, spoofing, leave, slot reuse, session
  full, and the 2-player default.
* `src/prototest`: wire sizes, the relay table, author-id offsets, per-player
  squad tabs, the per-player wallet ack.
