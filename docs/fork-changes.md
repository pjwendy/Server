# What this fork changes

This fork is [EQEmu](https://github.com/EQEmu/Server) with one addition, the **headless character
module** ([headless.md](headless.md)), on the `headless` branch. `master` follows upstream.

Building with `EQEMU_BUILD_HEADLESS=OFF` leaves the module out. A few changes outside it are in every
build: fixes to upstream bugs found while running the module (each its own commit, so it can be
offered upstream), and changes to bots, pathing and rules. They're listed here. Every rule they add
defaults to upstream's behaviour unless noted.

`headless` is upstream's `master` with these commits on top; upstream is merged in from time to time
(last: [04b079b](https://github.com/pjwendy/Server/commit/04b079ba6), upstream as of 14 Dec 2026).
The module itself (`world/headless/`, `zone/headless/`, `common/proto/headless.proto`) is described in
[headless.md](headless.md), its protocol in [headless-protocol.md](headless-protocol.md); its one
database table, `headless_client_tokens`, is created by world when it starts.

## Bug fixes to upstream code

| Commit | Fix |
|---|---|
| [47c8dbe59](https://github.com/pjwendy/Server/commit/47c8dbe59) | Bots: a bolt spell (a magician's Bolt line) never landed: `Mob::ProjectileAttack` runs in `Mob::AI_Process` and `Client::Process`, and `Bot` has its own `AI_Process` without it. Called in `Bot::Process`. |
| [4476d22](https://github.com/pjwendy/Server/commit/4476d22f6), [0c1bbe9](https://github.com/pjwendy/Server/commit/0c1bbe95d) | `Client::Sacrifice` gave the Essence Emerald to a client or NPC caster only: a bot's Sacrifice (a bot is neither) killed the victim and the Emerald was lost. It goes to the bot's owner, as a bot's summoned items do, before the corpse is made (a sacrificed owner gets it back with its corpse). |
| [7abb0cd](https://github.com/pjwendy/Server/commit/7abb0cdbf) | `PathfinderNavmesh::FindPath` asked `findStraightPath` for up to 2048 points into arrays of 256 (every polygon crossing a point): a long path could write past them. |
| [9ca12252f](https://github.com/pjwendy/Server/commit/9ca12252f) | `NPC::Death` refused a death in the 10 s after a zone resumes from its saved state and left the NPC at 0 HP; an NPC's melee never damages a mob at 0 (`NPC::Attack`'s `!other->HasDied()`), so it stayed up for good and kept whatever hated it engaged (a quest NPC refused every hand-in "they're fighting"). Now it is left at 1 HP and dies to the next hit after the window. |
| [f5cad90b2](https://github.com/pjwendy/Server/commit/f5cad90b2) | `EntityList::RezzAllCorpsesByCharID` (summon-and-rez all corpses) now marks each corpse resurrected in the database (`MarkCorpseAsResurrected`), as the client's rez does: they read as unraised before. |
| [3697f71](https://github.com/pjwendy/Server/commit/3697f7187) | A zone crashed when a raid-grouped bot with no stored raid finished a group spell. |
| [4e30240](https://github.com/pjwendy/Server/commit/4e302400a) | A zone crashed on a character with an empty mail key. |
| [8a7a5d4](https://github.com/pjwendy/Server/commit/8a7a5d404) | Bots: an instant spell was refused by the buff stack check (a shaman's Cannibalize under Clarity or a regen buff). |
| [701171f](https://github.com/pjwendy/Server/commit/701171fc5) | `Group::IsLeader(name)` checked membership, not leadership. |
| [ec5a8d7](https://github.com/pjwendy/Server/commit/ec5a8d7f9) | A zone change was sent to a pending summon's coordinates in another zone. |
| [c9851fc](https://github.com/pjwendy/Server/commit/c9851fc18) | A character is kept where it was when the zone it's going to isn't ready. |
| [72414c9](https://github.com/pjwendy/Server/commit/72414c97c) | A client's cached clean name is reset when zone entry sets its name. |
| [1f759db](https://github.com/pjwendy/Server/commit/1f759dba0) | Deleting a character deleted corpses and guilds that only shared its id. |
| [68170d9](https://github.com/pjwendy/Server/commit/68170d929) | Pathing: a route's ends snapped to a floor far above or below the point, not the one at its own level. |
| [1335e04](https://github.com/pjwendy/Server/commit/1335e04f3) | Pathing: the same level snap in `FindRoute`, and when the narrow search box finds nothing. |
| [a27eeb5](https://github.com/pjwendy/Server/commit/a27eeb5c9) | `command.h` includes `<map>` for the `std::map` it declares. |
| [91fd942](https://github.com/pjwendy/Server/commit/91fd942a3) | Database credentials were written to the log. |
| [1c53841](https://github.com/pjwendy/Server/commit/1c5384179) | Doors: a double door's two leaves (doors that trigger each other) passed each click on as a toggle, so a leaf clicked open while its partner stood open shut the partner, and the pair fell out of step. The partner is now opened (or its close timer restarted), never toggled; one-way triggers (levers, portcullises, lifts) keep the toggle. |
| [909ff9c](https://github.com/pjwendy/Server/commit/909ff9cd1) | With `Zone:StateSavingOnShutdown`, a restored spawn point took its respawn time and variance from the saved copy, which is re-saved at every shutdown, so a changed `spawn2.respawntime` never took effect. They come from `spawn2` now, as the location already did. |
| [a221fb9](https://github.com/pjwendy/Server/commit/a221fb90b) | Bots: a beneficial buff was refused when the target's buffs in every window (long, songs, disc) reached the long window's size: one song on and a long slot free refused every long buff ("Ability failed to cast"). The room is now looked for in the spell's own window, and a refresh needs none. |
| [2da78a3](https://github.com/pjwendy/Server/commit/2da78a3a3) | Bots: settings for the commanded spell types. |
| [c1f7287](https://github.com/pjwendy/Server/commit/c1f728799) | Targeting: an invisible client couldn't target itself (`IsInvisible(this)` is true for its own invisibility), so a buff that needs the caster's owner as its target failed under Camouflage. Self is always targetable now; other targets keep the invisibility, range and body type checks. |
| [f69983a](https://github.com/pjwendy/Server/commit/f69983af2) | Bots: `Bot::IsValidTarget` dropped a target the bot couldn't see unless it was already attacking, so a bot sent to pull a mob out of sight of the camp gave up before walking to it. The pulling flag exempts it as attacking does; `TargetValidation` still ends a pull that can't go on. |
| [d461ae3](https://github.com/pjwendy/Server/commit/d461ae309) | Doors: with any item on the cursor `HandleClick` took it for a lockpick and never reached the keyring check, so a door or teleport pad whose key was only on the keyring refused (the Plane of Sky's island pads). |
| [ab7fd7c](https://github.com/pjwendy/Server/commit/ab7fd7cfc) | Languages: with `Skills:SelfLanguageLearning` a group's chat trains the speaker's own language skill (`Group::GroupMessage` hands it back to the sender), but a raid group's chat goes through world to the others only, so in a raid nobody trained a language by speaking it. `Raid::RaidGroupSay` gives the speaker the same chance. |
| [66a8006](https://github.com/pjwendy/Server/commit/66a80061a) | Doors: `HandleClick` counted a door as open only when it had no destination zone, though only open types 57 and 58 teleport, so 263 doors in ProjectEQ's data that carry one (Veeshan's Peak's drawbridges) moved for clients but stayed shut on the server: their close timer never ran and nothing waiting for them to open saw it. |
| [ae52296](https://github.com/pjwendy/Server/commit/ae522961d) | A global `#reload` of something no zone needs booted (rules, logs, quests, ...) no longer dereferences the null zone of an idle zone process (`WorldServer::ProcessReload`). |
| [4980f84](https://github.com/pjwendy/Server/commit/4980f8457) | Tasks: accepting an offer whose NPC had since died or depopped dereferenced a null entity (`ClientTaskState::CanAcceptNewTask`: `entity_list.GetID(...)->CastToNPC()`, unchecked); the accept is now refused, as the check after it meant. |
| [bda5da0](https://github.com/pjwendy/Server/commit/bda5da0f0) | Bots: `^attack` and `^pull` checked the commander's target but only set a flag, and the bot's next think (`Bot::SetOwnerTarget`, `Bot::BotPullerProcess`) read the owner's target again: a commander that had targeted something else by then (back to its own fight, a heal's target) sent the bot at that, or at nothing. The command now records the spawn on each bot it flags (`Bot::SetOrderTargetID`) and the think acts on it. |
| [98dfbd5](https://github.com/pjwendy/Server/commit/98dfbd5e3) | `Client::GetFactionLevel` took every pet's owner for a client: a pet owned by a bot was cast as one, which can crash the zone, and an owner just gone was a null dereference. |
| [ac91837](https://github.com/pjwendy/Server/commit/ac91837a2) | `Client::OPGMTrainSkill` gave the skill point to a character that couldn't pay: the money is now taken first. |
| [a26892c](https://github.com/pjwendy/Server/commit/a26892c16) | A group or raid invite of a bot whose owner had left the zone crashed it (`Bot::ProcessBotGroupInvite`, `Bot::ProcessRaidInvite`). |

## Fixes taken early from upstream's `develop`

Cherry-picked (`-x`) on 4 Dec 2026, ahead of upstream's next merge into `master`; each keeps its upstream author and drops out
at the next merge:

| Upstream | Fix |
|---|---|
| #5138 | Parcels: only the coin actually taken from the purse is staged for a parcel. |
| #5137 | Merchants: a sale never pays more than the merchant charges for the item. |
| #5141 | Barter: the welcome message is bounded and not used as a format string. |
| #5140 | Barter: a buy line's search text is escaped. |
| #5142 | Guild tribute: the platinum is taken before the favor is granted for a donation. |
| #5136 | Quest API (Perl): a group's `GetMember` returns only clients. |
| [8d10238](https://github.com/pjwendy/Server/commit/8d10238db) | Merchants: a purchase refused for no room gives the price back (the coin was taken before the room check and the item destroyed). |
| [fca20f5](https://github.com/pjwendy/Server/commit/fca20f55c) | Inventory: a bag holding items can't be moved into another bag's slot (its contents lived only in the zone's memory and were lost at the next zone, login or death); the cursor queue's items no longer overwrite, in the database, what a bag on the cursor holds. |
| [f9186cd](https://github.com/pjwendy/Server/commit/f9186cd) | Mobs: a knockback against a ceiling no longer pushes the mob to an invalid (NaN) position; the push is dropped instead. |
| [5c1a342](https://github.com/pjwendy/Server/commit/5c1a3427c) | Parcels: a lore duplicate that `Parcel:DeleteOnDuplicate` deletes is no longer handed over as well. |

## Bots

For every player's bots, not only headless characters'. The commands and behaviour are described in
[headless.md, Bots](headless.md#bots).

| Commit | Change |
|---|---|
| [7044d09](https://github.com/pjwendy/Server/commit/7044d09cf), [bc828f1](https://github.com/pjwendy/Server/commit/bc828f12b) | `^pack`: a bot carries things for its owner. |
| [9675ad4](https://github.com/pjwendy/Server/commit/9675ad461) | `^bank`: a bot has a bank, at a banker. |
| [c2458c4](https://github.com/pjwendy/Server/commit/c2458c408), [a9ca94c](https://github.com/pjwendy/Server/commit/a9ca94c48), [1371432](https://github.com/pjwendy/Server/commit/13714327c), [9b13e15](https://github.com/pjwendy/Server/commit/9b13e1550) | `^corpsedrag`: a bot fetches its owner's corpse, feigning or sneaking, with no fixed time limit. |
| [d31933e](https://github.com/pjwendy/Server/commit/d31933ee3), [dc6b82f](https://github.com/pjwendy/Server/commit/dc6b82f18) | `^feign`, and feigning by itself at low health; a dying pet is called off. |
| [ed089c6](https://github.com/pjwendy/Server/commit/ed089c679) | `Bots:StrategicCombat` (default off): bots spare mobs the group has mezzed or rooted. |
| [caf232a](https://github.com/pjwendy/Server/commit/caf232a80), [54d2626](https://github.com/pjwendy/Server/commit/54d26262b), [f3caaa3](https://github.com/pjwendy/Server/commit/f3caaa388), [be33abd](https://github.com/pjwendy/Server/commit/be33abdc5) | `Bots:UseOwnerReagents` (default off): a bot's spells use their components, from its owner; a summoned item goes to the owner. |
| [5fdbeb6](https://github.com/pjwendy/Server/commit/5fdbeb6c8), [7e78385](https://github.com/pjwendy/Server/commit/7e7838516), [f7578b9](https://github.com/pjwendy/Server/commit/f7578b909) | A bot stands still to cast, as a player must (bards sing on the move). |
| [1ea6e83](https://github.com/pjwendy/Server/commit/1ea6e831c) | A puller says what it's pulling, and that it's coming back with it. |
| [12a917e](https://github.com/pjwendy/Server/commit/12a917efa), [f583c09](https://github.com/pjwendy/Server/commit/f583c095b) | Routine casts aren't announced; a commanded spell no bot could cast says why. |
| [1bf4269](https://github.com/pjwendy/Server/commit/1bf426985) | `Bots:CatchUpDistance` (default 75): an engaged caster bot too far from its owner runs back to it before casting again. |
| [1818ddb](https://github.com/pjwendy/Server/commit/1818ddb32) | `Bot::NoteSkip`: why a bot's AI last didn't cast (out of range, no mana, ...), sent to its owner's headless session as `Spawn.bot_skip`. No behaviour changes. |
| [1b5baf5](https://github.com/pjwendy/Server/commit/1b5baf57e) | `Bots:UseHeadlessNavmesh` (default on): bots and pets route on the zone's headless navmesh, where there is one. |
| [00e606c](https://github.com/pjwendy/Server/commit/00e606c9e) | `Bots:AIReagentMaxPrice` (default 0, no limit): a bot's AI never picks a spell whose expended component is worth more than this (copper), so a gem buff is cast only when commanded. A forced cast (`^cast spellid`, an AA) counts as commanded: until 30 Dec 2026 it was refused too (a necromancer bot's Sacrifice, its 130 pp Emerald; an ordered Death Pact). |
| [c263725](https://github.com/pjwendy/Server/commit/c263725d0) | `^depart` marks its cast commanded before choosing the spell, so a port with a dear component (Alter Plane: Sky) is among its choices. |
| [fc62a25](https://github.com/pjwendy/Server/commit/fc62a251d) | A bot following its owner out of a fight runs at its owner's speed when that is faster (`Bot::FollowRunspeed`). |
| [7679343](https://github.com/pjwendy/Server/commit/7679343bc) | An idle bot starts no buff while its owner is on the move. |
| [d67efc4](https://github.com/pjwendy/Server/commit/d67efc410) | Bots skip a character under a headless `heal_hold` as a heal target (an entity variable the module sets; nothing else sets it). |
| [f620f49](https://github.com/pjwendy/Server/commit/f620f49ed) | `Bots:BeneficialOutsideGroupOrRaid` (default off): a bot's commanded beneficial cast takes any player, bot or their pet, not only those in its owner's group or raid. |
| [ff69975](https://github.com/pjwendy/Server/commit/ff69975c4) | `Bots:CommandExplicitTarget` (default off): `^cast ... targetid <entity id>` casts on that spawn instead of the commander's target, checked as the commander's /target would be (`Client::CanTargetMob`, factored out of `Handle_OP_TargetCommand`); the commander keeps its own target. |
| [e67dc2c](https://github.com/pjwendy/Server/commit/e67dc2ca3) | `Bots:CommandExplicitTargetAll` (default true): with `Bots:CommandExplicitTarget` on, every bot command takes `targetid <entity id>`, parsed once in `bot_command_real_dispatch`: the spawn checked (`Client::CanTargetMob`), swapped in as the commander's target for that one command with none of a target change's effects (`Mob::SwapTargetQuietly`), and the commander's own put back after. False: `^cast` only, as ff69975. |
| [bfa4fb8](https://github.com/pjwendy/Server/commit/bfa4fb864) | `^cast spellid` takes any spell of the bot's class at its level, not only those in its AI's list (Complete Heal leaves the clerics' list at 70). |
| [e1370a9](https://github.com/pjwendy/Server/commit/e1370a9da) | A forced cast (`^cast spellid`, an AA) may use a component dearer than `Bots:AIReagentMaxPrice`. |
| [aa76956](https://github.com/pjwendy/Server/commit/aa76956e7) | A bot or pet on the headless navmesh takes a teleport link as a teleport, not a straight walk through the walls. |

## Pathing and navmeshes

| Commit | Change |
|---|---|
| [2305ddd](https://github.com/pjwendy/Server/commit/2305ddd19) | `PathingHeadless`: navmesh links only headless characters take. |
| [1e41c1d](https://github.com/pjwendy/Server/commit/1e41c1d08), [af28a57](https://github.com/pjwendy/Server/commit/af28a5758) | A navmesh of their own for headless characters (`maps/nav/headless/`), loaded on first use and only with the module on. |
| [f9e8487](https://github.com/pjwendy/Server/commit/f9e848701) | A headless character's route searches up to 65,535 nodes. |
| [608a8c2](https://github.com/pjwendy/Server/commit/608a8c2e2), [8e9d69e](https://github.com/pjwendy/Server/commit/8e9d69e12) | `PathingRelay`: relay stones (and f1ea6a779 reverted: from 6 Nov to 27 Dec the server joined long links itself through Detour's private `connectExtOffMeshLinks`, which upstream refused). Detour joins an off-mesh link's far end only in its own or a neighbouring tile, so the headless navmeshes' longer links (teleport pads across a city, long swims and drops) are chains of hops through tiny polygons flagged `PathingRelay` (puppeteer's navbuild makes them). Only a headless route's search (`FindRoute`, `FindPath`) takes a stone, and the route drops the stones' points, so the mover gets the one link; `PathingNotDisabled` leaves them out of every other query. A headless `FindPath` takes up to 1024 polygons (NPCs 256). |
| [c01f21d](https://github.com/pjwendy/Server/commit/c01f21d6d) | A headless walk asked to end a little under the ground stands on the ground, not on the next floor down (a sea bed, a cellar). |
| [4f09140](https://github.com/pjwendy/Server/commit/4f0914003) | Drift links (`maps/nav/<zone>.drifts.json`): crossed at the link's height by a levitating headless character, refused to one that isn't. |
| [2663008](https://github.com/pjwendy/Server/commit/2663008b0), [4482f9c](https://github.com/pjwendy/Server/commit/4482f9c1b), [d402473](https://github.com/pjwendy/Server/commit/d40247311) | Pathfinder calls the module uses: a route that keeps round given spots (mobs that would aggro), the navmesh's nearest point to a swimmer, a floor the navmesh has where the zone's map has none. |
| [f88dad5](https://github.com/pjwendy/Server/commit/f88dad535), [e85a000](https://github.com/pjwendy/Server/commit/e85a00275), [637622d](https://github.com/pjwendy/Server/commit/637622d1a) | A zone reloads its navmeshes and the module's side files (swims, jumps, ladders, teleports, drawbridges) by itself when they change, checked every 10 seconds; an empty headless navmesh file counts as none. |
| [2bae915](https://github.com/pjwendy/Server/commit/2bae9140b), [637622d](https://github.com/pjwendy/Server/commit/637622d1a), [338194b](https://github.com/pjwendy/Server/commit/338194b2e), [6750c40](https://github.com/pjwendy/Server/commit/6750c40c8) | Lava on a headless route (and a bot's or pet's on the headless navmesh): first costed 50, then left out, now `HeadlessClients:LavaCost` (100) a unit against 1 for floor, scaled by the zone's lava damage, so it is crossed only where there is no other way. NPCs' routes are unchanged. |
| [1200252](https://github.com/pjwendy/Server/commit/1200252ff) | The mover works out fall damage as the RoF2 client does, and routes refuse deadly drops. |
| [4545356](https://github.com/pjwendy/Server/commit/454535615) | A walk with no route, asked again at once, is answered at once and not planned again. |

## Rules

| Commit | Change |
|---|---|
| [284de39ce](https://github.com/pjwendy/Server/commit/284de39ce) | `HeadlessClients:RecoverCorpses` (default false): the headless `recover_corpses` command, a GM's corpse recovery (moved to a spot, every corpse summoned there and raised 100%) without a GM character. |
| [da5f211](https://github.com/pjwendy/Server/commit/da5f21179) | `Zone:RespawnMultiplier` (default 1.0): every spawn point's respawn time multiplied, with a 10-second floor. |
| [64753c6](https://github.com/pjwendy/Server/commit/64753c60d) | `Zone:CoinDropMultiplier` (default 1.0): the coin an NPC's loot table rolls, multiplied. |
| [d82a575](https://github.com/pjwendy/Server/commit/d82a5753e) | `Zone:StateSaveDynamicNPCs` (default true): false leaves NPCs with no spawn point (quest and event spawns) out of a zone's saved state and its restore (NPC corpses are still saved). The state is restored inside `Zone::Init`, before the zone counts as loaded, so a zone script's `event_spawn_zone` never sees a restored NPC, and a script that spawns its NPCs again at every boot piles them up beside the restored copies (an event reached 6,776 saved NPCs; restoring them outlasted a login's wait). |
| [338194b](https://github.com/pjwendy/Server/commit/338194b2e), [6750c40](https://github.com/pjwendy/Server/commit/6750c40c8) | `HeadlessClients:LavaCost` (100) and `HeadlessClients:LavaDamage` (default true): see [headless.md, Rules](headless.md#rules). The other `HeadlessClients` rules are the module's own and are listed there too. |

## Other changes outside the module

| Commit | Change |
|---|---|
| [53a4f5c](https://github.com/pjwendy/Server/commit/53a4f5cb7) | `Client::StageParcelPlatinum`: platinum moved from the purse into the parcel window, as the client's coin move does, for a headless character's money parcel. |
| [3abdb60](https://github.com/pjwendy/Server/commit/3abdb601f) | A headless character's corpse is consented to its guild when it is made (`HeadlessClients:ConsentGuildCorpses`). |
| [3240ec2](https://github.com/pjwendy/Server/commit/3240ec293) | `Object::IsGroundSpawnUp`, for the module's pick-up of a ground spawn by item id (`ClickObjectCommand.item_id`). |
| [a726a47](https://github.com/pjwendy/Server/commit/a726a473f) | The module's pick pockets (`AbilityCommand` 48, `PickPocketEvent`) and guildmaster training (`TrainSkillCommand`), for the rogues' epic parchments: they inject the client's own packets (`OP_PickPocket`, `OP_GMTraining`/`OP_GMTrainSkill`/`OP_GMEndTraining`), so upstream's handlers and rules (`Character:UseStackablePickPocketing`, the skill caps) decide; nothing outside `zone/headless/` and the `.proto` changed. |
| [a38bafd](https://github.com/pjwendy/Server/commit/a38bafdb4) | `ClientTaskState::GetLastOffers` and `GetActiveTaskSlot`, read-only, for the module's task window (`Self.task_offers`, `Self.tasks`; `TaskAcceptCommand` and `TaskQuitCommand` inject the client's `OP_AcceptNewTask` and `OP_CancelTask`, so upstream's checks decide). |
| [8fc33d0](https://github.com/pjwendy/Server/commit/8fc33d020) | A headless character accepts a resurrection from a guildmate's own character (a clicked epic), as it does from a guildmate's bot. |
| [0833544](https://github.com/pjwendy/Server/commit/083354455) | A crashing zone always leaves a word in its log, and the launcher says how a child process died. |
| [3107f84](https://github.com/pjwendy/Server/commit/3107f8401) | `spawn2.animation` 5: the NPC stands frozen, for statues. |

## Build

| Commit | Change |
|---|---|
| [989df15](https://github.com/pjwendy/Server/commit/989df152a) | protobuf, and the `EQEMU_BUILD_HEADLESS` option. |
| [60bcf53](https://github.com/pjwendy/Server/commit/60bcf5329), [dd8721a](https://github.com/pjwendy/Server/commit/dd8721ad4) | The `win-msvc` preset targets Visual Studio 2026; compile fixes in the UF patch and the zone client. |
| [ac933bb](https://github.com/pjwendy/Server/commit/ac933bb34), [3d2dbc4](https://github.com/pjwendy/Server/commit/3d2dbc4c0) | Extra debug logging carried over from earlier work on this fork. |
| [1bf2678](https://github.com/pjwendy/Server/commit/1bf267849) | CI builds the `headless` branch on every push. |
