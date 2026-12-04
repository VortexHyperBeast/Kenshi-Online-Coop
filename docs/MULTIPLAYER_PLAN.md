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

## 3-4 player follow-ups (second commit on PR #1)

| Gap found | Fix | 2-player effect |
|---|---|---|
| Game speed kept one request + one seq guard on the host | `SpeedVotes` + `PeerSeqGuard` (`core/PerPlayer.h`): min over every join, combat cap if anyone fights | none (one join = same values) |
| Time sync compared one seq and braked for one join | Per-player reports; the host brakes for the slowest join with a fresh report | none |
| NPC streaming followed 2 tab leaders + the last camera hint | One interest sphere per player's tab leader (`setInterestTabCap`), every player's camera (`setPeerCamHints`) | none (cap 2, one camera) |
| Presence authority (cell claims) and the attention/dormancy gate were designed for host vs one join | In a 3-4 player session both fall back to their documented OFF modes: the host authors every world NPC, every body counts as observed. The join learns the session size from the WELCOME (`maxPlayers`, protocol 56). Env overrides still win | none |
| Symmetric rows (factions, doors, deeds, fixtures, building doors) compared seqs across senders and dropped real rows | `gateSeqAcceptFrom`: per-sender guard | identical (proven in prototest) |
| Join-to-join item transfers: every client answered, the first answer settled | Bystander joins still move their copy but only the host and the owner of an end answer | none |
| Save-transfer ACKs | Diagnostics only (nothing waits on them); the log now says which player ACKed | none |

## Full co-op audit (third commit on PR #1)

See [COOP_COVERAGE.md](COOP_COVERAGE.md) for the system-by-system matrix,
the known gaps (weather), and measured network load. Summary of the fixes:

| Gap found | Fix | 2-player effect |
|---|---|---|
| Any leave destroyed every proxy and drive target, so the others watched the world re-spawn | `clearOwnerReplicationState`: clears only the leaver's proxies, targets, guards and votes when others remain | none (full clear as before) |
| A join's own research unlock never reached the host | The join reports unlocks made after its baseline; the host applies and re-broadcasts | a join's research now reaches the host too |
| Host uploaded every world NPC to every join | Per-join NPC filter (1200 u around that join's characters or camera; own squad always sent) | none (only when maxPlayers > 2) |
| No way to see bandwidth in game | `[net] traffic` log line once a minute | log line only |
| A player without a squad tab silently controlled nobody | `[squad] WARN` line at session start | log line only |

## Still to verify in game

1. **Leaving a 3-4 player game** should no longer hitch the others (the
   per-owner clear). Watch for `[leave] owner=N cleared ...` in the log.
2. **Performance**: the host's `[net] traffic` line. Expect about 2 Mbit/s of
   upload with 4 players in one place (see COOP_COVERAGE.md).
3. **Host-authoritative world NPCs** (presence authority off) were the default
   before v0.47; joins far from the host may see NPCs around them driven from
   the host's copy. That is the trade made for a safe 3-4 player mode.
4. **Research from a join**, and **NPCs near a join after splitting up and
   regrouping** (the NPC filter).
5. **Regression harness** (`scripts/`) drives two clients; extend it to 3-4.

## Tests

* `tools/netlink_loopback/run.sh`: runs the real `NetLink` as host + 3 joins
  over UDP on localhost (Linux, no game). Checks ids, roster edges, relay,
  no-relay of host-addressed requests, spoofing, leave, slot reuse, session
  full, the 2-player default, and network load (2 vs 4 players, together vs
  split up, with the per-join NPC filter).
* `src/prototest`: wire sizes, the relay table, author-id offsets, per-player
  squad tabs, the per-player wallet ack, speed votes, clock brake, camera
  hints, per-sender row guard, seq guard reset on rejoin, NPC filter anchors.
* `tools/prototest_native/run.sh`: runs the pure prototest sections with gcc
  (no Windows needed).
