/*	EQEmu: EQEmulator

	Copyright (C) 2001-2026 EQEmu Development Team

	This program is free software; you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation; either version 3 of the License, or
	(at your option) any later version.

	This program is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
	GNU General Public License for more details.

	You should have received a copy of the GNU General Public License
	along with this program. If not, see <http://www.gnu.org/licenses/>.
*/
#pragma once

#include "common/eq_packet_structs.h"
#include "common/event/timer.h"
#include "common/types.h"
#include "zone/headless/headless_mover.h"

#include <array>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class Client;
namespace EQ { struct ItemData; class ItemInstance; }
class EQApplicationPacket;
class Mob;
class NullStream;
class ServerPacket;

namespace eqheadless {
	class Command;
	class Item;
	class ServerFrame;
	class SpawnQueryCommand;
	class Spawn;
}

// Zone-side lifecycle of headless characters. World authorises the character with the normal
// ServerOP_ZoneIncClient, then asks for it with ServerOP_HeadlessSpawn; the character is an
// ordinary Client whose stream is a NullStream. Once it's in the zone, its state is published
// back through world to the SDK (a Snapshot, then StateDelta messages).
class HeadlessClientManager {
public:
	static HeadlessClientManager *Instance()
	{
		// intentionally never destroyed: Clients (and their streams) can be torn down during
		// process shutdown after function-local statics are gone
		static auto *instance = new HeadlessClientManager();
		return instance;
	}

	void HandleSpawn(ServerPacket *pack);   // ServerOP_HeadlessSpawn
	void HandleDespawn(ServerPacket *pack); // ServerOP_HeadlessDespawn
	void HandleCommand(ServerPacket *pack); // ServerOP_HeadlessCommand
	void HandleHold(ServerPacket *pack);    // ServerOP_HeadlessHold: the SDK went away; freeze the character and its fights
	void HandleResume(ServerPacket *pack);  // ServerOP_HeadlessResume: the SDK is back; unfreeze, send a Snapshot

	// called by NullStream
	void ReportSpawned(const std::string &session_id, uint32 spawn_id);
	void OnStreamDestroyed(const std::string &session_id, bool was_spawned);
	void OnOutgoing(const std::string &session_id, const EQApplicationPacket *app);

	static bool IsHeadless(Mob *mob);

private:
	// what the SDK last saw of a spawn, to send only changes
	struct SeenSpawn {
		float  x, y, z, heading;
		uint32 hp_pct;
		uint32 level;
		std::string name;
		uint32 target_id;
		uint32 mana_pct;
		uint32 casting_spell_id = 0;
		uint32 status = 0;
		uint64 buff_sig = 0; // which spells are on it (and about when they end)
		uint32 bot_skip = 0; // our bot's Bot::RecentSkip (reason | spell type << 8)
		uint32 loot = 0;     // an NPC corpse: 1 ours to loot, 2 another's kill (LootOf)
		uint32 gen = 0;      // the publish that last saw it in the zone (Session.publish_gen): one not seen in this one is gone
		int32  aggro = -1;   // AggroOf, kept for AGGRO_EVERY_MS (the faction lookup is the dearest part of a spawn)
		uint64 aggro_ms = 0;
	};

	// what Publish compares of a spawn, the same for every session: worked out once per FACTS_MS for the whole zone (FactsOf) and shared,
	// not once per character (ten leaders in one zone walked every mob ten times a publish)
	struct SpawnFacts {
		const Mob *mob = nullptr; // (only compared, never followed: an entity id given again to a new mob is looked at afresh)
		uint32 epoch = 0;
		float  x = 0, y = 0, z = 0, heading = 0;
		uint32 hp_pct = 0, level = 0, mana_pct = 0, casting = 0, status = 0, target_id = 0;
	};
	std::unordered_map<uint32, SpawnFacts> m_facts;
	uint32                                 m_facts_epoch = 0;
	uint64                                 m_facts_ms    = 0;
	uint64                                 m_facts_swept_ms = 0;
	const SpawnFacts &FactsOf(uint32 id, Mob *mob, uint64 now);

	struct Session {
		NullStream                              *stream = nullptr; // owned by its Client
		std::unique_ptr<EQ::Timer>               publish_timer;
		std::unique_ptr<EQ::Timer>               history_timer; // OP_FloatListThing, as real clients send
		std::unique_ptr<HeadlessMover>           mover;
		std::unordered_map<uint32, SeenSpawn>    seen;
		std::string                              last_self; // serialized Self last sent
		bool                                     zoning      = false; // the server let us go to zone_to
		uint32                                   zone_to     = 0;
		uint32                                   instance_to = 0;
		uint32                                   zone_line_to = 0; // ZoneTo: the zone whose line we're walking to
		bool                                     zone_line_boat = false; // ... and it's a boat's box (HeadlessMover::Boats), not a zone line
		// casting and memorising, as the client tracks them
		std::array<uint64, 12>                   gem_ready_ms{};   // per gem: refreshing until
		uint64                                   mem_until_ms = 0; // memorising until
		std::unique_ptr<EQ::Timer>               mem_timer;
		// looting: the corpse we asked to loot, and the coin it had
		uint32                                   loot_corpse = 0;
		uint32                                   loot_coin[4] = {};
		// the corpse's items still to loot, one at a time: a corpse refuses a loot within 10ms of
		// the last (m_loot_cooldown_timer), so a real client's Loot All spaces them out too
		std::deque<std::pair<int16, std::string>> loot_queue; // (loot slot, item name)
		std::vector<std::string>                 loot_names;  // what we looted, for the event
		std::vector<std::string>                 loot_only;   // take only these (a name each): LootCommand.only; empty for all
		bool                                     loot_filtered = false; // this loot had an only list: what's not in it stays, even once the list is used up
		bool                                     loot_peek = false; // take nothing: LootCommand.peek (what's on it comes back as left)
		std::unique_ptr<EQ::Timer>               loot_timer;
		// a zone change the server asked for (OP_RequestClientZoneChange) while we were still
		// entering the zone: the server takes OP_ZoneChange only once we're in, so it waits
		std::unique_ptr<EQ::Timer>               zone_request_timer;
		RequestClientZoneChange_Struct           zone_request{};        // the server's last such request
		bool                                     zone_request_pending = false;
		int                                      zone_request_tries   = 0;  // retries after ZoneNotReady
		std::string                              last_book;      // serialized SpellBook last sent
		std::string                              last_inventory; // serialized Inventory last sent
		std::string                              last_bots;      // serialized OwnedBots last sent
		// the inventory, spellbook, weight and bots' gear are rebuilt only when they may have changed: an item or coin packet the server
		// sent us, a command that can move items (for ITEMS_HOT_MS), or ITEMS_EVERY_MS / BOTS_EVERY_MS since the last time. Rebuilt every
		// publish they were a third of a busy zone's time (eq2 Feerrott, 6 Dec: 9861 of 16491 samples in Publish)
		bool                                     items_dirty = true;
		uint64                                   items_hot_until_ms = 0;
		uint64                                   items_next_ms = 0;
		uint64                                   bots_next_ms  = 0;
		int32                                    weight = 0;     // CalcCurrentWeight / 10, as of the last rebuild
		uint32                                   publish_gen = 0;
		std::unordered_map<std::string, uint16>  raid_bot_ids;  // a raid's bots by name (their entity id), for GetBotByBotName's walk
		// held (HeadlessClients:HoldSeconds): the SDK is gone for now; the character, its bots and pets and every NPC in a
		// fight with them are frozen (Freeze), looked at again every HOLD_TICK_MS for anything that joins
		bool                                     held = false;
		std::unique_ptr<EQ::Timer>               hold_timer;
		std::unordered_set<uint16>               frozen;         // entity ids this session froze
		std::unique_ptr<EQ::Timer>               trade_timer;    // GiveToPlayer's next step (ours, or as the one given to)
		// a Sacrifice to consent to (SacrificeAcceptCommand): only from this bot of ours, until then, once; every other offer is declined
		std::string                              sacrifice_from;
		uint64                                   sacrifice_until_ms = 0;
	};

	// a mob frozen by a hold: how many held sessions froze it, and what to give back when the last lets go
	struct Frozen {
		int  holds      = 0;
		bool was_invul  = false;
		bool was_paused = false; // a bot's AI
	};

	void FreezeAround(Session &session, Client *me); // freeze me, mine and what fights us (again: newcomers)
	void Freeze(Session &session, Mob *mob);
	void Unfreeze(Session &session);                  // give back what this session froze
	std::unordered_map<uint16, Frozen> m_frozen;

	// returns "" when accepted, otherwise why not
	std::string Execute(const std::string &session_id, Session &session, Client *me, const eqheadless::Command &cmd);
	std::string GiveToPlayer(const std::string &session_id, Session &session, Client *me, Client *to, int16 slot, uint32 quantity);
	static constexpr uint32 GIVE_STEP_MS = 700; // between a player trade's steps (each side's packets in its own Process)
	void SendMovementHistory(Session &session);
	void SendSpawnQuery(const std::string &session_id, uint32 command_id, const eqheadless::SpawnQueryCommand &q); // any zone's live NPCs by name (read-only)
	void SendResult(const std::string &session_id, uint32 command_id, const std::string &error);

	void Publish(const std::string &session_id, bool snapshot);
	// status (SpawnStatusOf) and aggro (AggroOf: -1 for none) as Publish worked them out, cached
	void FillSpawn(eqheadless::Spawn *out, Mob *mob, Client *me, uint32 status, int32 aggro);
	// a raid's bot by name: by its entity id once found (EntityList::GetBotByBotName walks every bot in the zone)
	Mob *RaidBot(Session &session, const char *name);
	void SendFrame(const std::string &session_id, const eqheadless::ServerFrame &frame);
	void SendSpawned(const std::string &session_id, uint32 spawn_id, const std::string &error);
	void SendZoneEvent(const std::string &session_id, int status, uint32 zone_id, const std::string &detail);
	void RequestZoneLine(const std::string &session_id, Session &session, const glm::vec3 &where);
	bool AnswerZoneRequest(const std::string &session_id); // false: not in the zone yet
	void AnswerZoneRequestSoon(const std::string &session_id, uint32 every_ms, int max_tries);
	static void FillItem(eqheadless::Item *out, const EQ::ItemData *item, Mob *holder);
	static void FillItem(eqheadless::Item *out, const EQ::ItemInstance *inst, Mob *holder); // + its sockets and what is in them

	std::map<std::string, Session> m_sessions; // session id -> session
};
