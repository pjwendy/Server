# Headless characters

Headless characters are EverQuest characters with no game client. Each one is an ordinary `Client`
inside the zone process, so the game treats it as a player in every way: it has a place in the
world, fights, casts, loots, groups, zones and saves as a player does. What drives it is a program,
connected to `world` over TCP, instead of someone at a keyboard.

This lets a server run characters controlled by scripts or AI: helpers, test characters,
companions, or a whole guild of them. It is **opt-in for the server operator**. Nothing works until
the operator builds the module, turns it on and issues tokens. A server that hasn't done all three
can't be scripted this way.

Programs talk to the server through a small protobuf protocol (`common/proto/headless.proto`, every
message in [headless-protocol.md](headless-protocol.md)). A Python SDK,
[eqmq](https://github.com/pjwendy/eqmq), wraps it in MacroQuest-style names (`bot.Me.PctHPs`,
`bot.Spawn("npc radius 50")`, `/target`, `#event`).

- [Quick start](#quick-start)
- [How it works](#how-it-works)
- [Building](#building)
- [Turning it on](#turning-it-on)
- [Tokens and characters](#tokens-and-characters)
- [Rules](#rules)
- [What a headless character can do](#what-a-headless-character-can-do)
- [What a headless character sees](#what-a-headless-character-sees)
- [Sessions: logging out, dropping and coming back](#sessions-logging-out-dropping-and-coming-back)
- [Moving about: navmeshes, jumps, water and boats](#moving-about-navmeshes-jumps-water-and-boats)
- [Bots](#bots)
- [Corpses and resurrection](#corpses-and-resurrection)
- [The protocol](#the-protocol)
- [Safety and fair play](#safety-and-fair-play)
- [Troubleshooting](#troubleshooting)
- [Using it from Python](#using-it-from-python)

Other changes this fork makes to the server, outside the module, are in [fork-changes.md](fork-changes.md).

## Quick start

From nothing to a character walking, on a server you run (akk-stack or a plain build):

1. **Build the `headless` branch** of this fork (the module is on by default):
   ```sh
   git clone -b headless https://github.com/pjwendy/Server.git
   ```
   In akk-stack, point it at this source and `make build` in the server container. See [Building](#building).
2. **Turn on the listener** in `eqemu_config.json` (`server.world.headless`, see [Turning it on](#turning-it-on)),
   on loopback or a private address.
3. **Turn on the rules**: `HeadlessClients:AllowHeadlessClients` true and `HeadlessClients:MaxTotal` above 0.
   Restart world.
4. **Make an account for it** in the usual way (status 0), and **issue a token** for that account:
   ```sh
   ./bin/world headless:token-create myaccount --label=first-bot
   ```
   It prints `hc_...` once. Keep it.
5. **Make a character** on that account, in the game or with
   `./bin/world headless:character-create myaccount Bifar 8 2 kaladima` (a dwarf cleric in Kaladim).
6. **Drive it** from Python:
   ```sh
   pip install git+https://github.com/pjwendy/eqmq
   ```
   ```python
   import asyncio, eqmq

   async def main():
       bot = await eqmq.connect("127.0.0.1", 9100, token="hc_...", character="Bifar")
       print(bot.Me.Name, bot.Me.Level, bot.Zone.ShortName)
       await bot.DoCommand("/say Hello, I'm a scripted character.")
       await bot.close()

   asyncio.run(main())
   ```

The character appears in the zone with `AI` after its name. If the connection is refused, the
[Troubleshooting](#troubleshooting) table says why.

## How it works

```
 your program ── TCP 9100 ──> world: HeadlessGateway ── ServerTalk ──> zone: HeadlessClientManager
 (eqmq, or any            handshake, tokens, limits,              a Client on a NullStream,
  protobuf client)        routing, zoning                         state out, commands in
```

- **world** listens for connections (the `HeadlessGateway`). It checks each one's token and
  character, applies the limits, asks the character's zone to spawn it, and relays frames between
  the program and the zone. When the character zones, world performs the handoff as it does for a
  real client. The program's connection stays open throughout and it sees a zone change.
  When the server moves the character on (a summon, a port, a zone's entry script), the character answers
  a moment later, and only the newest move: the server keeps one zone change pending, the latest, so two
  in a row (the guild hall's script) are one zone change, not two that cancel each other.
- **zone** creates the character as a `Client` whose network stream is a stub (`NullStream`). The
  stub replays the client's half of the zone-in handshake in memory, so the character enters
  through the server's own code. From then on it is in `entity_list` like any player.
- **Commands are the packets a real client would send.** `target`, `attack`, `cast`, `loot`, `buy`
  and the rest are injected into the stub as the client's packets (`OP_TargetCommand`,
  `OP_CastSpell`, ...), so the server's normal handlers run them with all their usual checks: range,
  line of sight, mana, refresh timers, faction, money. The module adds no new game rules and
  nothing that would have to be kept in step with them.
- **Movement** is the client's job in EverQuest, so the module does it for the character: it follows
  the zone's navmesh at the character's run speed (buffs, snares and GM speed included), keeps to
  the floor, opens doors it has keys for, rides lifts, jumps, swims, walks through zone lines, and
  reports positions the way the client does, so the server's own anti-cheat checks still apply.
- **State goes out** four times a second: the character (HP, mana, endurance, position, target,
  buffs, gems, coin, weight, experience, run speed, known disciplines, resists, water and mount), the zone and its
  exits, every spawn in the zone, the spell book, inventory and bank, the group or raid, and the
  character's EQEmu bots with their gear and buffs. The first frame is a full snapshot; after that
  only what changed. The inventory, bank, spell book and weight are looked at again only when they may
  have changed (an item or coin packet the server sent the character, a command that moves items, or
  every 2 seconds; of the bot commands only those that give, take or use items count); the bots' gear and buffs at least every
  second. What every character compares of a spawn (position, health, target, casting, status) is worked out once per eighth of a
  second for the whole zone and shared. Chat, game messages, deaths, skill-ups, merchant windows, loot and moves arrive
  as events.

## Building

The module is on the `headless` branch of this fork. It needs protobuf, which vcpkg already builds
for this tree (`vcpkg.json`), and is controlled by one CMake option:

| Option | Default | |
|---|---|---|
| `EQEMU_BUILD_HEADLESS` | `ON` | Builds the gateway into `world` and the manager into `zone`. `OFF` builds exactly what upstream builds. |

Build as usual. In akk-stack: `make build` in the server container, then restart the server.

Building the module turns nothing on: the rule below is off by default.

## Turning it on

Two switches, both needed.

**1. The listener** (`eqemu_config.json`, next to telnet):

```json
"server": {
  "world": {
    "headless": { "enabled": "true", "ip": "127.0.0.1", "port": "9100" }
  }
}
```

The defaults are `enabled: false` and `127.0.0.1:9100`. Keep it on loopback, or on a private
address your scripts can reach. **Never expose it to the internet**: the tokens are the only
protection on it. In akk-stack, world listens on `0.0.0.0` inside the container and compose publishes
it on `${HEADLESS_IP:-127.0.0.1}:${HEADLESS_PORT:-9100}`.

**2. The rules**, at least these two (the defaults let nothing in):

```sql
INSERT INTO rule_values (ruleset_id, rule_name, rule_value, notes) VALUES
 (1, 'HeadlessClients:AllowHeadlessClients', 'true', ''),
 (1, 'HeadlessClients:MaxTotal', '10', '')
ON DUPLICATE KEY UPDATE rule_value = VALUES(rule_value);
```

Restart world (or `#rules reload`) for rule changes to take effect.

## Tokens and characters

A program logs a character in with a **token**. A token belongs to one account and works only for
that account's characters. Tokens are `hc_` followed by 64 hex characters (32 random bytes). The
server stores only their SHA-256 (in the table `headless_client_tokens`, which world creates when it
first starts with the module) and shows each token once, when it's made. Revoke one and any
session using it can't log in again.

Everything is done with `world` CLI commands (run in the server directory, e.g. `./bin/world ...`):

| Command | What it does |
|---|---|
| `headless:token-create {account} [--label=text]` | Issues a token for an account and prints it (once). |
| `headless:token-list` | Lists tokens: id, account, label, created, last used, revoked. |
| `headless:token-revoke {token_id}` | Revokes a token. |
| `headless:character-create {account} {name} {race_id} {class_id} {start_zone} [--gender=0\|1] [--deity=id]` | Creates a character as the client's character creation does: start zone, skills, languages, starting items. |
| `headless:guild-create {guild} {leader} [--members=Name,Name,...]` | Creates a guild with the server's default ranks and adds members (restart world and zones to see it). |
| `headless:character-delete {Name,Name,...} [--guild=name]` | Deletes characters for good: their bots, items, corpses and the rest, ignoring `Character:SoftDeletes`. Optionally deletes a guild too. |

Any character on the token's account can be driven, including one made in the game. Give
headless characters accounts of their own, at status 0 unless they genuinely need GM commands.
`HeadlessClients:MaxPerAccount` (default 1) limits how many of an account's characters can be online
at once, the same as one player with one client.

A character can't be online through a real client and a headless session at the same time.

## Rules

Set any of these with `INSERT INTO rule_values (ruleset_id, rule_name, rule_value) VALUES (1, 'Category:Name', 'value') ON DUPLICATE KEY UPDATE rule_value = VALUES(rule_value)`
and `#rules reload` (or a restart).

Category `HeadlessClients`:

| Rule | Default | Meaning |
|---|---|---|
| `AllowHeadlessClients` | `false` | The master switch. While false, every connection is refused. |
| `MaxTotal` | `0` | Headless characters online at once, server-wide. 0 allows none, so it must be raised on purpose. |
| `MaxPerAccount` | `1` | Headless characters online at once per account. |
| `AllowedZones` | `""` | Comma-separated zone short names they may enter. Empty allows every zone. |
| `BlockedZones` | `""` | Comma-separated zone short names they may never enter (checked at login and when zoning). |
| `AllowBots` | `true` | They may spawn and command EQEmu bots (`^` commands). Also needs `Bots:Enabled`. |
| `AllowMercenaries` | `true` | Reserved: there are no mercenary commands yet. |
| `AllowGroupWithPlayers` | `true` | They may invite real players to their groups. |
| `AllowTradeWithPlayers` | `false` | Reserved: there are no trade commands with players yet. |
| `AllowTellsFromPlayers` | `true` | Reserved: not enforced yet. |
| `DisplayTag` | `AI` | The suffix shown on headless characters (in their name plate and `/who`). |
| `ShowDisplayTag` | `true` | Show `DisplayTag`. When false it's left off, and removed from characters that already carry it. They stay flagged as headless in the database either way. |
| `CommandRateLimit` | `20` | Commands per second per character. More are refused. |
| `HoldSeconds` | `300` | How long a character whose program disconnected is held, frozen with its fights, for the program to log in again and take it back. `0`: logged out at once. See [Sessions](#sessions-logging-out-dropping-and-coming-back). |
| `RecoverCorpses` | `false` | A headless character may have the server recover its corpses (`recover_corpses`): moved to a zone and spot, then every corpse of its brought to its feet and given a 100% resurrection, as a GM would. See [Corpses](#corpses-and-resurrection). |
| `ConsentGuildCorpses` | `true` | A headless character's corpse is consented to its guild, as `/consent guild`. See [Corpses](#corpses-and-resurrection). |
| `Drowning` | `true` | Headless characters run out of air under water and drown, as the client works it out (the client reports drowning itself, with `OP_EnvDamage`, and the server trusts it). |
| `JumpHeight` | `4.5` | How high a headless character's jump goes, in units above where it jumps from (the RoF2 client's physics, measured: a 4.8 peak). `0`: they don't jump. |
| `JumpDistance` | `45.0` | How far across a running jump goes, in units, landing level (the RoF2 client's, measured: 55 at run speed). `0`: they don't jump. |
| `FallDamage` | `true` | Headless characters take falling damage on landing as the client works it out (see Falling under movement), reported with `OP_EnvDamage`; a route with a drop taking more than half their hit points (or all they have) is refused (`too_high`). Off: falls do them no harm. |
| `LavaDamage` | `true` | Headless characters standing in lava take its damage as the client works it out: the zone's `lava_damage` less a third of their fire resist, at least `min_lava_damage`, once a second, reported with `OP_EnvDamage` (so GM status, invulnerability and death are the server's own handler's). A character standing still in lava steps out of it, and a route through more lava than half its hit points can take is refused (`too_hot`). Off: lava does them no harm. |
| `LavaCost` | `100.0` | What a unit of lava costs a headless character's route (and a bot's or pet's on the headless navmesh) against 1 for a unit of floor, scaled by the zone's lava damage over 50. Lava is crossed only where there is no other way. |

Category `Bots` (the fork's own rules):

| Rule | Default | Meaning |
|---|---|---|
| `StrategicCombat` | `false` | Bots fight as a coordinated group does. Off, the stock bot AI. On, a bot doesn't cast a spell that would break a mob the group has **parked** (mezzed, or rooted): no damage at all on a mezzed mob, no direct spell on a rooted one (a DoT's ticks don't break a root on the server), and no area spell that would hit one, while anything else is on the hate list; the last mob left is fought as any is. A bot's commanded casts (`^cast`) are its owner's call and are not held back. |
| `UseHeadlessNavmesh` | `true` | Bots, and players' and bots' pets, find their way on the zone's headless navmesh where it has one, so they follow their owner wherever the owner can walk (see [Moving about](#moving-about-navmeshes-jumps-water-and-boats)). NPCs keep the zone's own. False: the zone's own for all. |
| `CatchUpDistance` | `75` | An engaged caster bot (cleric, druid, shaman, necromancer, wizard, magician, enchanter) farther than this from its owner starts no new spell and runs back to it first, casting again within half of it; a spell already being cast is finished. Without it a bot that always had something to cast never moved, since a bot stands still to cast. `0`: off. |
| `UseOwnerReagents` | `false` | A bot's spells need their components, as a player's do, and take them from its owner's inventory (a bot has none of its own). The bot doesn't choose a spell whose components its owner lacks, and an item its spell summons goes to its owner's cursor. Pets follow `Character:PetsUseReagents`. |
| `AIReagentMaxPrice` | `0` | A bot's AI never picks a spell whose expended component is worth more than this (in copper, the item's price), so a buff that eats a gem (a cleric's Death Pact and its Pearl, a wizard's Manaskin and its Peridot) is cast only when commanded. `0`: no limit. |

Category `Zone` (the fork's own rules, for every character, not only headless ones):

| Rule | Default | Meaning |
|---|---|---|
| `RespawnMultiplier` | `1.0` | Multiplies every spawn point's respawn time (`0.5`: half the wait), with a floor of 10 seconds. |
| `CoinDropMultiplier` | `1.0` | Multiplies the coin an NPC's loot table rolls for it (capped at 2,000,000,000 copper). |

Upstream rules the module follows: `Character:DismountWater` (a headless character's mount is left at
the water's edge, as a client's position update would), `World:FVNoDropFlag` (which no-drop items a
give or a parcel may carry), `Parcel:*`, `Bots:Enabled`.

## What a headless character can do

Each command is one field of `Command`; its fields are in [headless-protocol.md](headless-protocol.md#command).
eqmq gives each one a method, and most a MacroQuest slash command too.

| Command | |
|---|---|
| `target`, `face`, `attack` | Target by spawn id (with the client's range and line-of-sight checks), face, auto-attack on or off. |
| `chat` | Say, tell, group, guild, raid, shout, OOC, auction. A say starting with `#` is a GM command (if the account's status allows it). One starting with `^` is an EQEmu bot command (if `AllowBots`). `language` picks the language spoken (0 Common Tongue, 12 Elder Elvish, 14 Goblin ... 27), as a player's `/language` does: the server takes the character's own skill in it, so an NPC that answers only in a language (`e.language`, `$langid`) hears it, and group chat in it trains the listeners' skill, the speaker's own too (`Skills:SelfLanguageLearning`, in a raid's group too). |
| `sit` | Sit or stand. |
| `move_to`, `stop` | Walk to a point on the navmesh, or only plan the walk (`plan_only`: the route's length and its points, up to about 120, or no route). A walk by a sitting character is refused until it has stood up (send `sit` first). |
| `drive` | Move as the client does from its keyboard: `forward`, `strafe` and `turn` each -1..1 (backing up at half speed), `walk` instead of run. It holds for 1.5 s unless sent again (send it on each change and about twice a second while a key is down; a controller that goes quiet stops); all zero stops. The character keeps to the floor, steps up at most a stair (no climbing walls), falls off ledges under gravity, and walking into a zone line zones it as the client's does (the nearest zone point's zone, checked by the server; where the water map has no zone line, within 10 units of a zone point's spot, as a `move_to` through it). `up` -1..1 swims up or down in water, or rises and sinks while levitating or flying; `jump` jumps once from the floor, as high as the client (`HeadlessClients:JumpHeight`, its endurance taken); `set_heading` and `heading` turn to a heading at once (a mouse look). A `move_to` or `stop` ends it. |
| `zone_to` | Walk to the zone line for a neighbouring zone and through it; or, where no zone line has a walk, to a **boat** to that zone (see [Boats](#boats)). |
| `surface` | Under water: swim straight up to the surface, for air (a `MoveEvent` when there). |
| `cast`, `stop_cast`, `memorize`, `scribe` | Cast from a gem, interrupt, memorise a spell, scribe a scroll into the book. |
| `consider` | `/consider` a spawn: its con colour and faction standing. |
| `loot` | Loot a corpse (everything the character may take; `peek`: take nothing, see what's on it in `left`; `only`: just these item names). Items come off one at a time: worn items first, then bags, then the rest, and last whatever the server would refuse for lore (an item the character already has, or one holding a lore augment it has), since that refusal ends the loot. An `only` list stays a filter once it is used up. |
| `merchant`, `buy`, `sell` | Open a merchant's window, buy, sell. |
| `give` | Hand items (a stack's quantity, or all of it) to an NPC beside the character, as the trade window does: the NPC's script takes them (a quest's hand-in of one item or several, up to eight), and coin with them (platinum, gold, silver, copper, each as the script asks it: 15 gold is not 1 platinum 5 gold; a coin the character is short of is made from a bigger one, as the client's coin change does; with not enough, nothing is given). The `npc_id` may also be a **guildmate** that is a headless session in the same zone, beside the character and neither of them fighting: the module plays both sides of the trade window, and the server's own trade code checks the items (no-drop as `World:FVNoDropFlag` allows, attuned items never, lore). Coin goes to NPCs only. |
| `coin` | Move coin between what the character carries and its bank, beside a banker, as the bank window does. |
| `move_item` | Move items between slots, bags and the bank: equip, unequip, or put something on the cursor to hand to one of the character's bots (`^inventorygive`, or `^pack give`). |
| `ability` | A combat ability as the client's buttons send it: kick, bash, backstab, the monk strikes, frenzy, intimidation and taunt on the target; sneak, hide and feign death on yourself; **pick pockets** (48) on the target, as the client's button (`OP_PickPocket`: the server's reuse, range, pet, body type and level checks and its roll). Its answer is a `PickPocketEvent`: an item (in the first free bag slot, where the server puts it), coin (in the purse) or nothing, and `caught` when the victim noticed and has the character on its hate list. A character without the skill is told so (the server's handler says nothing). |
| `train_skill` | Train a skill at the character's class guildmaster, within reach, as the training window does: `OP_GMTraining`, the skill `times` times (`OP_GMTrainSkill`, a practice point and some coin each), `OP_GMEndTraining`. A skill never had starts at its first value (a rogue's Pick Pockets). The server's checks apply (the trainer's class, the points, the caps); the new value is a `SkillEvent`. |
| `pet` | Command your pet, as `/pet`: attack your target, back off, follow, guard, taunt, sit, hold and the rest. |
| `discipline` | Use a discipline the character knows (they're in its state), as the combat abilities window. |
| `use_item` | Right-click an item: its click effect, a potion or food, or a tome (which teaches its discipline). |
| `parcel_send`, `parcel_retrieve` | Parcels, as a parcel merchant's parcel tab (open the window first, within reach). Send an item to a character by name, with a note; not attuned items, nor no-drop ones unless `World:FVNoDropFlag` lets players trade them; one parcel per `Parcel:ParcelDeliveryDelay`. With `slot` -1 the parcel is **money**: `quantity` platinum, staged from the character's purse as the client's coin move into the parcel window does. Opening a parcel merchant lists the parcels waiting for the character (`MerchantEvent.parcels`); retrieve takes one into the bags. Needs `Parcel:EnableParcelMerchants`. |
| `corpse_drag` | `/corpse drag` a corpse (yours, or one you're consented to) by spawn id: it follows you as you move, within the server's drag distance; or drop it (`drop`, all with no id). |
| `augment` | An augment into a socket of an item, out again, swapped or destroyed, as the client's augment window does (`OP_AugmentItem`: the augment is on the cursor first, put there with `move_item`). `item_slot` is a worn or carried item, not a banked one; `aug_index` the socket 0-5; `action` 0 insert, 1 safe remove (the augment's own distiller, `Item.aug_distiller`, in `solvent_slot` unless that is 0), 2 swap, 3 destroy. The server's rules apply (socket type against `Item.aug_type`, worn slots, lore); the answer is chat and the item's new `Item.augs` in the next inventory frame. |
| `aa_exp`, `buy_aa` | The share of experience going to AA, as the client's slider (0 turns it off, 100 stops levelling); and one rank of an alternate advancement ability bought with a point (`rank_id` is `aa_ranks.id`, the next rank of the ability: the server checks the level, the price and the prerequisites and answers why when it can't be bought). AA experience only accrues from level 51, as in the game. |
| `alt_activate` | Use an activated (click) alternate advancement ability the character owns, as the client's AA hotkey: by `aa_id` (`aa_ability.id`; the rank owned is used) or a `rank_id` of it, on `target_id` (0: the current target, or yourself). The server checks what the client's own path checks and answers why it won't, the reason's word first: `no such ability:`, `not owned:`, `passive:`, `can't use:` (class, level, expansion), `charges:`, `recast: ... ready in <n> s`, `casting:`, `target:`, or `refused:` when the cast didn't start (its chat says why: range, line of sight). Mass Group Buff (AA 35) makes the next group spell cast reach everyone within the spell's area, at twice its mana. |
| `spawn_query` | Which NPCs of given names are alive in a zone right now (instance 0), any zone, not only the character's: each one's spawn id, npc type, name, position, HP% and whether it is engaged, or that the zone isn't up. Read-only. World passes it to that zone, which answers; a zone that isn't up is answered by world. A respawn timer in the database says only that a boss may be up; the zone knows whether he is (a placeholder, a stalled event, a roaming boss's place). |
| `click_door` | Click a door in this zone by its door id (0-255), as the client does: a teleporter or a Plane of Knowledge book zones you where it goes. The server checks the distance, keys and locks. |
| `click_object`, `close_object`, `combine` | Tradeskills: open a world container (oven, forge, loom, brew barrel, kiln, pottery wheel...) by its object table id, as a click does (the server checks the distance); the items go in with `move_item` to its slots (4000 on); `combine` is the Combine button, for the world container (slot 1000) or an inventory bag's slot. The server does the recipe and the skill roll. |
| `invite`, `disband` | Invite to the group (the character's own bots, or real players if allowed), leave it. |
| `buff_remove` | Click a beneficial buff off the character or one of its bots by its slot, as the buff window (`OP_BuffRemoveRequest`, which the server allows for a client's own buffs and its bots'). Every `Buff` carries its `slot`, and each `BotGear` its bot's `buffs`. |
| `raid_invite`, `raid_remove`, `raid_move` | Raids, as the client's raid window (`OP_RaidInvite`, which the server hands to `Handle_OP_RaidCommand`). `raid_invite` a player who is ungrouped or leads a group (the whole group comes in) or one of the character's bots (or a bot whose owner is already in the raid), making a raid with the character and its group if it has none; a bot goes straight in (`Bot::ProcessRaidInvite`), a player is asked. `raid_remove` takes a member out (the raid leader's right; an empty name leaves the raid). `raid_move` puts a member in raid group 0-11, or in none (12 and up). |
| `recover_corpses` | With `HeadlessClients:RecoverCorpses` on: every corpse of this character, from wherever it lies (buried ones too), brought to its feet and raised with a 100% resurrection (`Client::SummonAndRezzAllCorpses`, the server's own). With a zone and spot: in another zone it only moves the character there (send it again once in); in this zone it moves it to the spot first. Off: refused with why. |
| `duck` | Crouch (the client's duck key, `Animation::Crouching` through `OP_SpawnAppearance`) or stand back up; `Self.ducking` says which. The Muramite Proving Grounds' Foresight trial tells a client to duck and checks its appearance. |
| `dz_quit` | Leave the expedition (dynamic zone) the character is in, as `/dzquit` (`OP_DzQuit`): out of it at once; in its zone the server moves the character to the expedition's safe return (else its bind) after `DynamicZone:ClientRemovalDelayMS`. `Self.expedition` is the expedition the character is a member of (its zone and instance id, leader, members, time left, whether it is locked) and `Self.lockouts` its lockouts not yet run out. A request (a quest's `CreateExpedition`) takes the requester's group or raid in, clients only (bots are no members and don't count toward its players); an invite (`/dzadd`, `OP_DzExpeditionInvite`) from a guildmate or a GM is accepted by itself, anyone else's declined. Members enter by the way the zone's script gives (a door, a zone line, an NPC's proximity: `MovePCDynamicZone`); the zone change carries the instance id, and the character's bots come with it. |
| `task_accept`, `task_quit` | The task window. An NPC's task selector (a quest's `eq.task_selector`, `OP_TaskSelectWindow`) lists its offers in `Self.task_offers` (each with its title, type, players and levels, and the offering NPC); `task_accept` takes one as the window's Accept (`OP_AcceptNewTask`): refused when the task isn't offered; the server then checks the offering NPC (gone, or over 60 away: nothing happens) and, for a shared task, the group or raid. `Self.tasks` are the tasks the character holds (the solo task, the shared task and the quests: a quest's `AssignTask` puts one there without an offer), each step with its type, state (hidden, active, done), count and goal, the NPCs and items that count, its zones and an explore step's box; steps are done by doing them. `task_quit` drops one, as the window's Quit (`OP_CancelTask`; a shared task's through world). |
| `sacrifice_accept` | Consent ahead of time to one Sacrifice by a bot of the character's own (by name), within some seconds (at most 600; 0 disarms): the offer (`OP_Sacrifice`) is accepted once; every other Sacrifice offer is declined. Refused when no bot of the character's by that name is in the zone. |
| `heal_hold` | No heals on this character for some seconds (0 lifts it). For a raid's puller: a heal on someone a mob hates puts the healer on that mob's hate list too, so nobody should heal the puller until the main tank has the mob. Bots skip it as a heal target. |

`CommandResult.ok` means the server accepted the command. What happens next (the spell lands, the
mob dies, the walk arrives) comes back as state and events, just as a player sees it on screen.

A headless character answers some requests by itself, as a player at the keyboard would:

- **a raid invite:** accepted from a guildmate or a GM, left unanswered from anyone else;
- **a resurrection:** accepted when the corpse is by the character and the rezzer is one of its own bots, someone in its group, or a guildmate's bot; and from a GM wherever the GM is (see [Corpses](#corpses-and-resurrection)).
- **a Sacrifice** (a necromancer's spell 1768: the target dies, loses experience, and the caster, or a bot caster's owner, gets an Essence Emerald): declined, unless `sacrifice_accept` armed it: then accepted once from that bot of the character's own, on the character, within the seconds given.

A headless player that is auto-attacking and standing still turns to face its target (more than
about 11 degrees off; not while feared, stunned or mezzed), as a player does: a tank hit from behind
can't parry, block, riposte or dodge.

## What a headless character sees

Everything is in the state frames and events; every field is in [headless-protocol.md](headless-protocol.md#state).
Some of what the module adds to what a client would get:

- **Combat text**, made for it as a client makes its own from the combat packets: `X hits Y for N points
  of damage.` (the verb by the kind of hit) and `X tries to hit Y, but misses!`, for what the
  character, its group, its bots and its pets do and take. Spell damage arrives as the server's own
  messages.
- **What a mob would do about it.** An NPC spawn carries `aggro_range`, `assist_range` and `aggro`:
  the radius it notices the character in, the radius in which it calls others to help, and bits for
  hostile on sight (its faction toward the character scowls), may aggro (threatening: a quarter
  chance), and aggros even a mob it cons grey to. They are worked out by the server's own aggro rules
  (`Mob::CheckWillAggro`) when the spawn is sent; whether the character is seen (invisible), line of
  sight and the chance are left to the character, so a route can keep out of the radii of what is
  hostile and a pull can count what it would wake.
- **What is on a mob.** An NPC that is fighting, or has the character on its hate list, carries the
  spells on it (`Spawn.buffs`: slows, roots, mezzes and damage over time, with the ticks left), sent
  again when the set changes, so a fight can be watched and replayed. `Spawn.status` says what holds
  it (1 mezzed, 2 rooted, 4 stunned, 8 feared or fleeing, 16 charmed), so a program knows a mob is
  parked and that a root has broken; `casting_spell_id` what it is casting, so it can be interrupted.
- **Water and mounts.** `Spawn.status` bit 32 and `Self.in_water` say who is in water (the zone's
  water map at its position: swimming), and `Self.mounted` whether the character is on a horse or
  drogmor (the server moves it at the mount's speed).
- **Whose corpse it is to loot.** An NPC's corpse carries `Spawn.loot`: 1 the character may loot it,
  2 it is another group's kill (the server would refuse: "you can't loot it right now"), 0 can't tell.
- **Why a bot didn't cast.** Each of the character's own bots carries `bot_skip` and
  `bot_skip_spell_type` (see [Bots](#bots)).
- **What it looks like.** A spawn carries its gender and the materials of what it holds in its
  primary and secondary hands, so a program can draw it.
- **The group and the raid.** A group member carries its buffs (`GroupMember.buffs`). In a raid,
  `Self.raid` lists everyone in it, the character too (`RaidMember`: name, spawn id or 0 when in
  another zone, raid group 0-11 or `0xFFFFFFFF` for none, group and raid leader, bot, class, level);
  `Self.group` is then empty, as the raid's groups take the place of groups.
- **Resists.** `Self.resists` and each `BotGear.resists` are the character's and its bots' resists
  now (magic, cold, fire, poison, disease: base, gear, buffs and AAs, as the inventory window shows
  them). `Self.gear_resists` and `BotGear.gear_resists` are the same without buffs, for working out
  readiness for a fight with the buffs it will have rather than the ones that happen to be on.

## Sessions: logging out, dropping and coming back

Ending a session (a `Goodbye` frame: eqmq's `close()` sends one) logs the character out at once: it's
saved and removed, with no linkdead time.

A program that goes away without ending it (its connection drops, it crashes or it restarts) is
different: the character is **held** for `HoldSeconds`. The character, its pet, its bots and their
pets, and every NPC in a fight with them are frozen (stunned and invulnerable, bots' AI paused). When
the program logs the same character in again, it takes the held session over: `Welcome.resumed` is
set, everything is unfrozen as it was, and a Snapshot follows. If nobody comes back in time, the
character is moved to its zone's safe point and logged out.

So a program can be restarted mid-fight, to deploy a new version, without losing the fight.

## Moving about: navmeshes, jumps, water and boats

### Navmeshes

Headless characters walk on the zone's navmesh, `maps/nav/<zone>.nav`, the same file NPCs use.

A zone may also have a **headless navmesh** of its own, `maps/nav/headless/<zone>.nav`: the zone's
navmesh with the fixes for how a player really gets about (doors, drops, bridges, jumps) that the
zone's own lacks. Where one exists, headless characters use it; so do bots and players' and bots'
pets (`Bots:UseHeadlessNavmesh`), so they follow their owner wherever the owner can walk, whether the
owner is a headless character or a real client. NPCs keep the zone's own navmesh. Navmesh links
that only headless characters may take are marked `PathingHeadless`, so an NPC never uses them.
A link longer than Detour joins (its far end more than one tile from its start: a teleport pad across
a city) is a chain of hops through relay stones, tiny polygons marked `PathingRelay` that only a
headless route's search takes; the route drops their points, so the mover sees the one link.

Side files next to a navmesh add what a navmesh can't express:

| File | What it adds |
|---|---|
| `<zone>.swims.json` | Swims: ways through water the navmesh doesn't cover, each a line of points (`{"swims": [{"from": [x,y,z], "to": [x,y,z], "points": [[x,y,z], ...]}]}`). |
| `<zone>.jumps.json` | Jumps: ledges and gaps a running jump crosses, within `JumpHeight` and `JumpDistance` (`{"jumps": [{"from": [x,y,z], "to": [x,y,z]}]}`, one way; a jump both ways is listed both ways). |
| `<zone>.ladders.json` | Ladders, in the same form as jumps. |
| `<zone>.teleports.json` | Spots in the zone that move whoever steps on them to another spot in it, in the same form. |
| `<zone>.zonelines.json` | Where to walk to use a zone line, by its number, where that isn't the zone point's own place (a zone point a little off the navmesh). |
| `<zone>.drawbridges.json` | Drawbridges: a link a character crosses only once it has clicked the bridge's door down, in the same form plus the door's id (`{"drawbridges": [{"from": [x,y,z], "to": [x,y,z], "door": id}]}`, one way). The mover clicks the door from the link's start, waits for it to open and crosses at the link's height (a drawbridge isn't in the collision map, so its floor there is what's under it). |
| `<zone>.drifts.json` | Links over a gap a player crosses only levitating, in the form of the jumps (`{"drifts": [{"from": [x,y,z], "to": [x,y,z]}]}`). A levitating character crosses at the link's height; a route over one is refused (`too_high`) to a character that isn't levitating or flying (one with GM status excepted). |
| `boats.json` | The boats (see below). |

All of them are optional: without them a zone uses its own navmesh. Zones reload their navmeshes and
side files by themselves when the files change: a zone looks every 10 seconds and reloads once a
change has stayed the same for one look. Installing a navmesh needs no zone restart.

A route keeps round mobs on the way that would aggro the character, and searches up to 65,535
navmesh nodes, so long routes across big zones are found. When the way round them is more than 1.5
times the way past them plus 300 units, it goes past them instead (the Grey's crater: round 120-150
mobs was 4,000-7,500 units against 2,500).

**Lava** costs a headless route `LavaCost` a unit (100, scaled by the zone's lava damage) against 1
for floor, so lava is crossed only where there is no other way; a random spot to go to is never in
lava. With `LavaDamage` on, lava burns a headless character as it would a client (see [Rules](#rules)),
one standing still in it steps out to the nearest floor that isn't lava, and a route through more lava
than half its hit points can take is refused with a `too_hot` note.

**Falling.** With `FallDamage` on, a headless character that falls takes the damage the RoF2 client
works out on landing (its `eqgame.exe`, read with Ghidra: `FUN_0045ac60`, called by `FUN_00506e20`
when a landing out of water comes at 2.5 units a client tick or faster). The landing speed is the
client's at the fall's depth, `v = sqrt(2 x 0.55 x drop)` (its gravity, 0.55 a tick, measured with
the jump); then `f = (v - 2.5) + weight / 100 - 1.5` (weight in stones). `f` of 9 or more kills
(200,000, a drop of about 150 units); otherwise `10 f^2`, less heroic agility's share
(`h / (h + 1000)`), less Safe Fall (`skill + skill x effect 228 / 100`, and `OP_SafeFallSuccess` for
its skill-up), none for the first landing after zoning in. Levitating or flying, none at all: the character drifts down
rather than falls (as a `drive`, where levitation catches a fall), so a drop a player makes only levitating (the Sleeper's Tomb's
wells, "need lev") is walked, and refused `too_high` only without it. It is
reported with `OP_EnvDamage` (type 252), so the server's handler applies its own rules: no damage in
water, `ReduceFallDamage`, GM status, invulnerability, death. Falls are a drive's off ledges and its
jumps (from the jump's top), and a walk's drops: a jump link landing lower than it started, and a
navmesh step down more than 14 units and steeper than 3 to 1 (a drop link, a ledge stepped off;
ladders and the map makers' portal links, climbed as ladders, are not). A route with a drop that would
take what the character has left, or more than half its maximum hit points, is refused with a
`too_high` note. Examples (no weight, no Safe Fall): 15 units none, 30 about 30, 60 about 170, 100
about 420, 140 about 710, 154 or more dead.

**Doors.** A walk clicks the doors on its way (a door another headless character clicked a moment ago
is waited for, not clicked again), pulls the lever of a door another door triggers, and clicks a
double door's leaf itself (the server opens its partner with it: see [fork-changes.md](fork-changes.md)).
Animated objects (door open type 100 and up) aren't doors in the way.

**Mounts.** A mounted character walks at its mount's speed; the mover leaves the mount at the
water's edge, as a client's position update would (`Character:DismountWater`).

The mover moves each character by the time since its last tick, so a busy zone whose timers run late
doesn't slow everyone in it down.

### Jumps, water and air

A headless character jumps as the client does, by the `JumpHeight` and `JumpDistance` rules (the
RoF2 client's physics). It swims; afloat far from shore, it swims to the nearest point of the navmesh.
Under water it runs out of air and drowns as a client would (`Drowning`), so a program has to bring
it up for air (`surface`) or give it a way to breathe under water.

### Boats

Some crossings are no zone line: an invisible NPC by a dock has a quest script (`quest::set_proximity`
and `quest::movepc` in `EVENT_ENTER`) that moves whoever walks into its box to another zone (Oasis of
Marr's to Timorous Deep; Timorous's to Firiona Vie, Oasis and Overthere; Iceclad and Northern Ro's;
Erudin's to Erud's Crossing). Neither `zone_points` nor the water maps know them, so a walk planned
straight through one would board it without meaning to.

`maps/nav/boats.json` lists them: the zone, the box, the zone it moves you to and where. The mover
keeps round every box except the one a `zone_to` is for; a `zone_to` to a zone with no zone line
walks to the middle of the box of the nearest boat to it, and the script does the rest. A walk of
your own (`move_to`) never enters one when there is a way round. A boat marked `"ride": false` (its
landing strands you, or no floor reaches its box) is kept round but never taken, and a zone point at
(0, 0, 0) beside a boat is the boat's hook in the database, not a zone line to walk to.

## Bots

A headless character can own and command EQEmu bots with `^` commands sent as says (if
`HeadlessClients:AllowBots` and `Bots:Enabled`). The fork changes bots, for headless characters' and
players' bots alike:

**New bot commands**

| Command | |
|---|---|
| `^pack give \| list \| take <slot> \| room` | A bot carries things for its owner in its pack: its ten general slots and the bags in them. Nothing in it is worn, so it changes none of the bot's stats. `give` takes what's on the owner's cursor. |
| `^bank put <pack slot> \| take <bank slot> \| list \| room` | A bot has a bank of its own, 24 slots and their bags; things go in from its pack and come back to it, beside a banker. |
| `^feign [actionable]` | Bots lie down feigning death (a monk by skill, a necromancer or shadowknight by spell) and stand when nothing near is after them. |
| `^corpsedrag [stop \| id <corpse spawn id>] [actionable]` | A bot goes for its owner's targeted corpse (or one the owner is consented to, or one by spawn id when it's too far off to target), drags it back and leaves it at the owner's feet. A rogue goes hidden and sneaking; a monk, necromancer or shadowknight feigns when something comes for it. It gives up only when it has got no nearer for three minutes. |

**How bots behave**

- A bot stands still to cast (no casting while it walks, and no walking while it casts), as a player
  must; bards sing on the move.
- A bot sent to pull says `Pulling X.`, and `Incoming X!` once the mob has come for the group.
- Routine casts (buffs, pet buffs, heals, nukes) aren't announced; mez, charm, cures, rez and
  escapes still are. When no bot could cast a commanded spell, it says why.
- An idle bot doesn't start buffing while its owner is on the move.
- A monk or necromancer bot under 35% health with its target on it feigns by itself, a shadowknight
  under 18%; a bot's pet under a quarter of its health is called off until it has mended.
- With `Bots:StrategicCombat`, bots spare what the group has mezzed or rooted.
- With `Bots:UseOwnerReagents`, their spells take components from the owner, as a player's do.
- An engaged caster bot that has fallen more than `Bots:CatchUpDistance` behind its owner runs back to it before it casts again: a healer stays in reach of its group.
- A bot following its owner out of a fight runs at its owner's speed when that is faster than its own (a mounted or sped-up owner).
- With `Bots:AIReagentMaxPrice`, a spell whose component is dear is cast only when commanded; `^depart` counts as commanded, so a port with a dear component (Alter Plane: Sky) is among its choices.
- A bot's beneficial buff is checked for room in the buff window it goes into (long buffs, songs), not every buff against the long window's size: a target with one song on and a long slot free took no long buffs before.
- A character's `heal_hold` (see [What a headless character can do](#what-a-headless-character-can-do)) is honoured: bots skip it as a heal target.
- Why a bot didn't cast: its AI notes each refusal (out of range, no mana, no line of sight, recast, reagents, would pull aggro, incapacitated, held, catching up; a heal's refusal outranks any other's for 3 s), and the headless module sends the last one in the past 3 s with the bot to its owner (`Spawn.bot_skip`, `bot_skip_spell_type`). A raid's post-mortem counts them: "this cleric skipped its heals, out of range".

## Corpses and resurrection

- With `HeadlessClients:RecoverCorpses` on, a character can have the server recover its corpses (`recover_corpses`): the server moves
  it to the zone and spot it names, then brings every corpse of its there, from any zone and buried or not, and raises them all (100%).
  It is a GM's recovery without a GM character, for a guild whose operator treats every death outside a raid as a GM rez.
- A headless character's corpse is consented to its guild (`HeadlessClients:ConsentGuildCorpses`, as
  `/consent guild`): a guildmate may drag it, and so may the guildmate's bots (`^corpsedrag`), to
  where they are camped, to resurrect it there.
- A headless character accepts a resurrection from its own bots, its group, or a guildmate's bot when the corpse is by it (summoned or dragged there), and from a **GM** (a
  rezzer whose account status is 100 or more) from wherever the GM is: a GM can raise a corpse of one
  of these characters with `#castspell` on it, and the character is put at the corpse as for a
  cleric's rez.

## The protocol

One TCP connection per character. Each frame is a 4-byte big-endian length followed by a protobuf
message. Frames are capped at 64 KB. The schema is `common/proto/headless.proto`; every message and
field is in [headless-protocol.md](headless-protocol.md).

1. The program sends `ClientFrame{hello}`: the token, the character's name, `protocol_version`
   (`PROTOCOL_VERSION_CURRENT`) and free-text `sdk_version`. It has 10 seconds to do so.
2. world answers `ServerFrame{refused}` with a reason and closes, or `ServerFrame{welcome}` with a
   session id and the character's spawn id.
3. From then on the program sends `ClientFrame{command}` (each with an `id`). The server sends
   `result` (per command id), `snapshot` (on entering a zone), `delta` (four times a second, only
   what changed) and `event`.
4. The program ends the session with `ClientFrame{goodbye}`.

The checks run in this order: the rule (a disabled server reveals nothing else), the protocol
version, the token, the character, the limits, the zone.

Any language with protobuf can be a client: generate the bindings from the `.proto`. eqmq is the
reference one.

## Safety and fair play

- **Off by default, twice over**: the listener (config) and the rule both have to be turned on, and
  `MaxTotal` starts at 0.
- **Tokens are per account** and are stored hashed. Keep the gateway on loopback or a private
  network.
- **No new powers.** Commands go through the same handlers as a real client's packets, movement
  through the server's own anti-cheat checks, and GM commands need the account's GM status as they
  always do.
- **Visible**: `DisplayTag` marks headless characters for everyone, and the database flags them
  even when the tag is hidden.
- **Limits**: characters per server and per account, commands per second, allowed and blocked
  zones, and switches for bots, grouping with players and trading with them.
- **Logs**: the `HeadlessClient` log category records sessions, spawns and every walk (its route,
  length and speed).

Running scripted characters is the operator's decision. If you use the module or the SDK, please
only point them at servers whose operators have chosen to allow it.

## Troubleshooting

| Refused | Means |
|---|---|
| `DISABLED` | `HeadlessClients:AllowHeadlessClients` is false (or rules weren't reloaded). |
| `BAD_REQUEST` | A malformed or oversized frame, or the first frame wasn't a `Hello`. |
| `BAD_TOKEN` | Unknown or revoked token: `headless:token-list`. |
| `UNKNOWN_CHARACTER` | No such character on the token's account. |
| `LIMIT` | `MaxTotal` or `MaxPerAccount` reached. |
| `ALREADY_ONLINE` | The character is logged in already (a client, or another session). A zone-in that failed doesn't leave it so: world lets the character's record go at once. |
| `ZONE_BLOCKED` | The character is in a zone `AllowedZones` / `BlockedZones` keeps it out of. |
| `ZONE_UNAVAILABLE` | Its zone couldn't be started (no free dynamic zone, or the zone won't boot). |
| `SPAWN_FAILED` | The zone couldn't load the character. Its zone log says why. |
| `TIMEOUT` | No `Hello` within 10 seconds. |
| `PROTOCOL_VERSION` | The program speaks a different protocol version: update it. |

Connection refused outright (no `Refused` frame): the listener isn't on. Check
`server.world.headless` and the port mapping.

Walks that end `NO_PATH` or `STUCK` usually point at the zone's navmesh. The `HeadlessClient` log
shows each route as it was planned. The `MoveEvent`'s `nav` notes say what the walk found, and where:

| `kind` | Meaning |
|---|---|
| `no_mesh_here` | There is no navmesh where the character stood. |
| `no_mesh_there` | There is no navmesh at the destination. |
| `not_connected` | Both ends are on the navmesh, but it has no way between them. `closest` is where it gets nearest. |
| `stuck` | The character walked into something the navmesh says isn't there. |
| `off_mesh` | The walk succeeded by stepping from a hole onto the navmesh. |
| `straight_walk` | The walk succeeded by walking straight to a zone line the navmesh doesn't reach. |
| `locked` | A door on the way that this character can't open (no key, another guild's, a lock to pick). `to` is the door. |
| `door_wont_open` | A door on the way didn't open when clicked (it needs a quest, a trigger or a lever). |
| `too_deep` | The route holds the head under water longer than this character's air lasts (its own limit, not the navmesh's fault). |
| `too_hot` | The route wades through more lava than half this character's hit points can take (`LavaDamage`). |
| `too_high` | The route has a drop whose fall damage this character wouldn't survive, or that takes more than half its hit points (`FallDamage`). |

`off_mesh` and `straight_walk` are workarounds for gaps the navmesh should cover: each one reported
is a place to patch it. A zone line refused with `couldn't reach the zone line` names the failure in
brackets.

## Using it from Python

[eqmq](https://github.com/pjwendy/eqmq) is an asyncio SDK with MacroQuest's vocabulary: TLOs such as
`Me`, `Target`, `Spawn`, `Group` and `Zone`, slash commands through `DoCommand`, `#event` patterns,
and plugins. It also includes a live web map of the character's zone. Its README and docs cover the
details. A taste:

```python
import asyncio
import eqmq

async def main():
    bot = await eqmq.connect("127.0.0.1", 9100, token="hc_...", character="Bifar")
    print(bot.Me.Name, bot.Me.Level, bot.Zone.ShortName)

    @bot.event("#1# tells you, '#2#'")
    async def tell(sender, text):
        await bot.tell(sender, "Hello! I'm a scripted character.")

    rat = bot.Spawn("npc radius 200 rat")
    if rat:
        await bot.moveto(rat.X, rat.Y, rat.Z, wait=True, timeout=bot.walk_time(rat.Distance))
        await bot.target(rat)
        await bot.face(rat)
        await bot.attack(True)
    await bot.wait_closed()

asyncio.run(main())
```
