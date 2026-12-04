# Co-op coverage: what is synchronized, for 2 to 4 players

This is the audit done before the first in-game build of the 4-player work
(protocol 56). It lists every gameplay system, how it is kept in step between
players, what changes with 3-4 players, and what can only be confirmed by
playing. Every channel has an env switch (`KENSHICOOP_<NAME>_SYNC=0` turns it
off), and all of them are on by default.

## Who decides what

- **Each player owns their own squad.** Player N plays squad tab N: the host
  plays tab 0, the first friend tab 1, and so on. That player's PC runs the AI,
  combat, health, inventory and skills for those characters. Everyone else sees
  a copy that follows the owner's stream.
- **The host owns the world.** World NPCs, the clock, money, research, machines,
  storage and saves are decided on the host. With 3-4 players the host decides
  every world NPC. The "presence authority" handover is a 2-player feature and
  is switched off there.
- **The host relays.** A friend's state reaches the other friends through the
  host. The host only relays a packet that the sender signed with its own id,
  so nobody can speak for another player.

## Coverage matrix

| System | How it syncs | Switch | 3-4 players |
|---|---|---|---|
| Movement, animation, tasks (sit, work, sleep) | Owner streams each character at 20 Hz, others interpolate | always on | Relayed. The host now sends world NPCs to each friend only near that friend (see Network load). |
| Combat | Owner's machine simulates. A friend's hits on world NPCs are reported to the host, which applies them | always on | World NPCs are host-run, so every friend's hits go to the same place |
| Knockout, death, revive, limb loss, crush | Reliable events from the owner | always on | Relayed |
| Health, blood, wounds, bandaging | Owner streams vitals. First aid on someone else's character is sent to its owner | MED | Relayed. Only the owner applies treatment |
| Stats and skills | Owner streams CharStats | STATS | Relayed |
| Hunger | Owner streams | HUNGER | Relayed |
| Inventory and equipment | Owner streams container snapshots (change-gated) | INV | Relayed. Each player reconciles only containers it does not own |
| Moving items between players / into storage | Transfer intent plus a verdict | XFER | Relayed. A bystander moves its copy but does not answer |
| Items on the ground | The dropper streams them, with pickup and claim intents | WORLD | Relayed. Proxies are tracked per author |
| Carrying bodies, beds, cages, shackles, prone | Owner events and state bits | CARRY, FURN, CHAIN, PRONE | Relayed |
| Stealth detection | Host to owner | STEALTH | Host-run |
| Runtime spawns (raids, wanderers) | Census plus spawn request and reply | SPAWN | Friends ask the host, which runs every NPC |
| Recruiting, squad moves, dismissals | Reliable events re-key the body into the new owner's tab | RECRUIT, SQUAD | Relayed. New tabs are owned by whoever made them |
| Money (shared wallet), bounties paid | Host pool, friends send deltas | MONEY | Per-player acks |
| Faction relations | Rows from either side | FACTION | Per-sender guard |
| Game clock and speed | Host clock. Anyone can pause or slow down, everyone must agree to speed up | TIME, SPEED | Per-player votes. The clock waits for the slowest friend |
| Doors and gates | Rows from either side | DOOR | Per-sender guard |
| Building placement, construction, removal, doors | Placer-owned rows | BUILD, BDOOR | Relayed |
| Production machines, farms, generators | Host rows | PROD, FIXTURE | Host-run |
| Storage chests | Host streams their contents (interest census) | STORE | One census sphere per player |
| Research | Host rows. **New:** a friend's own unlock is reported to the host, which re-broadcasts it | RESEARCH | Same for every friend |
| Property deeds | Rows | DEED | Per-sender guard |
| Saving | Host save is the real one. A friend's save button asks the host | SAVE | All friends suppressed |
| Joining mid-game, loading | Host streams its save to the newcomer, then a targeted load | LOAD, LATEJOIN | Only the newcomer reloads |
| Leaving | **New:** with 3-4 players only the leaver's copies are cleared. Everyone else keeps playing without a re-spawn wave | always on | See below |

## Not synchronized (known gaps)

- **Weather.** Each PC rolls its own weather. It is mostly visual, but acid
  rain and gas damage are applied by each character's owner, so one player can
  take rain damage while another sees clear sky. Health stays consistent,
  because the owner is the authority. KenshiLib exposes `WeatherSystem` and
  `WeatherInstance`, so host-driven weather is possible. It is not in this build
  because the game layer cannot be compiled outside Windows, and a blind engine
  hook is the kind of change that stops a build. It is the first item after the
  first in-game test.
- **Dialogue lines and quest text** are not mirrored. What dialogue changes in
  the world is mirrored: recruits, faction relations, money, bounties and
  hostility (through combat).
- **AI job lists** of another player's characters are not copied. They don't
  need to be, because the owner's PC runs those characters and everyone sees
  the result.
- **Squad tabs per player.** The host's save needs one squad tab per player
  before they join. The friend with id 2 plays the 3rd tab. Tabs are ranked
  by the save's own squad order, which is not always the order of the buttons
  on screen, so check which characters each friend got on the first run. If
  the tab is missing, that player controls nobody. The log now says so:
  `[squad] WARN this save has N squad tab(s) but this player plays tab M`.

## Changes in this pass

1. **The leave hitch is fixed.** Before, any leave destroyed every proxy NPC
   and every drive target, so the remaining players watched the world vanish
   and re-spawn. Now, when one friend leaves a 3-4 player game and others
   remain, `clearOwnerReplicationState` clears only what that friend authored:
   - proxies minted from their replies, and their ground-item proxies;
   - their drive targets;
   - their seq guards, speed vote, clock report, camera, and wallet ack, so a
     rejoin under the same id works.

   Shared world rows stay applied. A 2-player leave, or the host leaving,
   still runs the full clear as before.
2. **Research from friends.** Before, a friend who finished research at their
   own bench kept it to themselves. Now it is reported to the host, which
   unlocks it and tells everyone.
3. **Per-player NPC filter (host, 3-4 players only).** The host sends each
   friend the world NPCs within 1200 u of that friend's characters or camera.
   Its own squad always goes to everyone. A friend the host hasn't heard from
   in 3 seconds gets everything.
4. **Traffic log.** Once a minute every PC logs
   `[net] traffic up=… down=… relayed=… npcRowsFiltered=…`.
5. **Missing squad tab warning** (above).

## Network load (measured in `tools/netlink_loopback`)

This is the movement stream only, at 20 Hz, with 10-character squads and 40
host NPCs, over loopback UDP including ENet headers. Reliable channels are
change-gated and small by comparison.

| Session | Host upload | Each friend download |
|---|---|---|
| 2 players | ~60-75 KB/s | ~70 KB/s |
| 4 players together | ~195-250 KB/s | ~65-85 KB/s |
| 4 players split up | ~100-135 KB/s | ~30-45 KB/s |
| 4 players together, 20-char squads, 80 NPCs | ~470 KB/s | ~160-180 KB/s |

A 4-player host needs about 2 Mbit/s of upload when everyone is in one place,
and about 4 Mbit/s with big squads in a busy town. In game, the mid-distance
NPC tier is only sent at about 2 Hz, so real numbers should come in lower. Check
the `[net] traffic` line on the host.

## Still to verify in game

- The leave path: one friend quits in a 3-4 player game while the others are
  fighting. Nobody should hitch, and the leaver's characters stand still on
  the other screens.
- Research: a friend finishes research at their own bench. It should appear
  for the host and the other friends within a few seconds.
- The per-player NPC filter: split up across the map, then walk back together.
  NPCs should never vanish near a friend, and `npcRowsFiltered` should be
  above 0 only while the group is split.
- Everything in `MULTIPLAYER_PLAN.md` "Still to verify in game".
