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

#include "common/event/timer.h"
#include "common/types.h"
#include "zone/headless/no_route_memo.h"

#include "glm/vec3.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

class Client;
class Doors;
class NullStream;

// The client's half of walking somewhere. A real client simulates its own movement and
// reports positions; the server's Handle_OP_ClientUpdate then runs anti-cheat speed checks,
// aggro, proximity and broadcasts to other players. The mover does the client's part: it
// follows a navmesh route at the character's run speed, keeps to the floor, and injects the
// same OP_ClientUpdate packets a real client sends. It opens doors on the way (when it has the
// key), and rides lifts when that's much shorter than walking round: click the call button, wait
// for the platform, step on, ride it up or down, step off. In water it swims, as the client does: in any
// direction, up and down too; a route that takes a swim link (the navmesh's way through water its
// polygons don't cover, from puppeteer's tools/navsweep.py) follows the way through the water written
// beside the zone's navmesh (maps/nav/<zone>.swims.json).
class HeadlessMover {
public:
	enum class Result { Arrived, Stopped, Stuck, NoPath, ZoneLine, Locked };

	using DoneCallback = std::function<void(Result, const glm::vec3 &where)>;

	HeadlessMover(NullStream *stream, DoneCallback on_done);
	~HeadlessMover();

	// plans a route and starts walking; returns "" or why it can't. A walk stops at a zone line
	// (Result::ZoneLine) without stepping in, unless through_zone_lines: then it walks into it.
	// through_zone_lines: into a zone line at the end (ZoneTo); avoid: round the mobs that would aggro us
	// where there's a way (a journey always does: ZoneTo)
	std::string Start(const glm::vec3 &destination, bool through_zone_lines = false, bool avoid = false);
	// the zone's boats: an invisible NPC by a dock that moves whoever walks into its box to another zone (a quest script's proximity and
	// movepc: Oasis of Marr's to Timorous Deep). A route keeps round every box but the one to the zone of this walk (AllowBoatTo; 0: none), so a
	// walk across the zone doesn't board one. From puppeteer's tools/build_boats.py, maps/nav/boats.json (every zone's, read once)
	struct Boat {
		float     x1 = 0, x2 = 0, y1 = 0, y2 = 0, z = 0; // the box, and the height of the NPC that makes it
		uint32    to = 0;                                // the zone it moves you to
		glm::vec3 land{0.0f};
		bool      ride = true;                           // false: kept round, never taken (boats.json "ride": its landing strands you, or no floor reaches its box)
	};
	static const std::vector<Boat> &Boats();
	void AllowBoatTo(uint32 zone_id) { m_boat_to = zone_id; }
	void Stop(Result why);
	// plan a route without walking (a walk under way carries on): its length, or -1 if there's
	// no way there
	float Check(const glm::vec3 &destination);
	// how much of the route the last Check planned is a swim (on the surface)
	float CheckedSwim() const { return m_checked_swim; }
	const std::vector<glm::vec3> &CheckedPath() const { return m_checked_path; }
	// under water: swim straight up to the surface (a client's player does when short of air); "" or why not
	std::string Surface();
	// turn on the spot to face a point, as the client's /face; returns "" or why it can't
	std::string Face(const glm::vec3 &point);
	// accept a server-side move within the zone (#goto, summon), as the client does
	void Place(const glm::vec3 &pos, float heading);
	void Face(float heading); // turn where we stand (not while moving): a player faces what it fights
	// keyboard movement (DriveCommand): forward, strafe and turn each -1..1; held for DRIVE_HOLD_MS unless renewed; all zero stops
	// up -1..1 (in water, levitating or flying), jump (one, from the floor), heading (>= 0: turn to it, the mouse look; < 0: keep)
	std::string Drive(float forward, float strafe, float turn, bool walk, float up = 0.0f, bool jump = false, float heading = -1.0f);
	// a drive walked into a zone line: the manager asks to zone through it, as the client does (where: inside the line)
	void OnDriveZoneLine(std::function<void(const glm::vec3 &)> cb) { m_on_drive_zone_line = std::move(cb); }
	// where the water map has no zone line, a zone point's own spot is one (the manager knows them: ZonePointSpot)
	void AtZonePoint(std::function<bool(const glm::vec3 &)> at) { m_at_zone_point = std::move(at); }
	bool Driving() const { return m_driving; }
	bool Moving() const { return m_moving; }
	// where the last walk found the navmesh wanting: why it failed, or a gap it went round (for
	// fixing the zone's navmesh: MoveEvent.nav). kind: "no_mesh_here", "no_mesh_there",
	// "not_connected" (closest: where the navmesh gets closest), "stuck", "off_mesh",
	// "straight_walk"; and doors: "locked" (to: the door; this character can't open it), "door_wont_open"
	struct NavNote {
		std::string kind;
		glm::vec3   at{0.0f};
		glm::vec3   to{0.0f};
		glm::vec3   closest{0.0f};
	};
	const std::vector<NavNote> &Notes() const { return m_notes; }
	// how fast a walk goes for this character now, in units per second (0 when rooted, stunned or mezzed)
	static float RunSpeed(const Mob *me);
	static float AirSpeed(const Mob *me); // the speed a stretch under water is planned at (no buff that can wear off on the way)
	// breath, as the client keeps it (RoF2's eqgame.exe, read with Ghidra: the breath routine runs once a
	// second): air goes down a second at a time while the head is under water, unless something lets the
	// character breathe there (spell effect 14), and is back to full the moment it can breathe; at none
	// left, drowning takes an eighth of the character's hit points a second, reported to the server as
	// the client does (OP_EnvDamage, drowning). Air in seconds, now and at most
	int Air(); // (not counted yet, just in: full)
	// what last hurt us that was not a mob (drowning, lava), if it was within the last few seconds: a death
	// with no killer names it
	std::string RecentEnvironmentDamage(uint64 within_ms = 3000) const;
	static int MaxAir(Client *me);
	static bool CanBreathe(Client *me);
	// lava, as the client works it out (RoF2's eqgame.exe, read with Ghidra: FUN_00459860, run once a second right after the breath
	// routine): standing in lava takes the zone's lava_damage less a third of the character's fire resist (a fifth in the Caverns of
	// Exile; the Crypt of Decay's takes disease resist, as damage type 244), never less than the zone's min_lava_damage; it doesn't
	// scale with level. Reported to the server as the client does (OP_EnvDamage), so GM status, invulnerability and death are the server's.
	// Per second, at this character's resists now; 0 when lava doesn't hurt (the rule off, no zone)
	static int LavaDamage(Client *me);
	// the feet or the body in a lava region of the zone's water map
	static bool InLava(Client *me, const glm::vec3 &pos);
	// falling, as the client works it out (RoF2's eqgame.exe, read with Ghidra: FUN_0045ac60, called on landing by FUN_00506e20 out of
	// water when the fall's speed is 2.5 a client tick or more): f = (speed - 2.5) + weight in stones / 100 - 1.5; f of 9 or more kills
	// (200,000), else 10 f^2 hit points, less heroic agility's share (h / (h + 1000)), less Safe Fall (the skill, and the skill times spell
	// effect 228 / 100), none at all for under 200 while levitating. The speed is the client's at the drop's depth: its gravity measured at
	// 0.55 a tick (TASKS.md, the jump), sqrt(2 x 0.55 x drop). The hit points the client would report for a fall of `drop` units onto a
	// floor (0: none, the rule off); safe_fall: whether Safe Fall took some off (the client then sends OP_SafeFallSuccess, a skill-up try)
	static int FallDamage(Client *me, float drop, bool *safe_fall = nullptr);

	// the zone's side files (swims, jumps, ladders, teleports) read again on their next use: Zone::ReloadNavmeshes
	static void ForgetZoneFiles() { ++s_files_generation; }
	// the step from a to b of an NPC's route (a bot's or a pet's, on the headless navmesh) takes one of the zone's teleport links
	// (teleports.json): its ends within a few units across and TELEPORT_MATCH_DZ up or down of the link's (the NPC route's heights are
	// the floor's plus the mob's offset; TeleportLink). The mob movement manager then puts the mob at b at once, as the pad or the clicked teleporter
	// puts a player, instead of walking the link's straight line through the walls (the Plane of Mischief's castle, 18 Dec)
	static bool TeleportStep(const glm::vec3 &a, const glm::vec3 &b);
	// the zone's teleport link (its index in Teleports(), or -1) whose ends the step from a to b is near: within a few units across and
	// TELEPORT_MATCH_DZ up or down (the navmesh's ends are on the floor, teleports.json's at the door's height); the nearest of several
	static int TeleportLink(const glm::vec3 &a, const glm::vec3 &b);
	// p is that near a teleport link's end
	static bool NearTeleportEnd(const glm::vec3 &p, const glm::vec3 &end);

private:
	inline static uint32_t s_files_generation = 0;
	void Tick();
	void Breathe(); // once a second
	// once a second, after Breathe: in lava, the client's lava damage; and standing still in it (no walk), step out to the nearest floor
	// that isn't lava, as a player does (a walk of the mover's own: no MoveEvent for it, the runner's next order replaces it)
	void Burn();
	bool LeaveLava(Client *me, const glm::vec3 &pos);
	// m_path (planned from start) crosses more lava than this character can take (LAVA_SHARE of its maximum hit points at the lava
	// damage per second, at the speed it's sure to keep): sets m_too_hot. The stretch it stands in already doesn't count
	bool TooHot(const glm::vec3 &start);
	// the fall a player takes onto m_path[i] from `from` (the step before it): a jump link's from its top, a navmesh step down more than
	// FALL_MIN_DROP and steeper than a walkable slope (a drop link, a ledge stepped off); 0 for a ladder (and a portal link climbed as one),
	// a teleport pad, a landing in water
	float DropOnto(size_t i, const glm::vec3 &from) const;
	// m_path (planned from start) has a drop this character won't survive, or that takes more than FALL_SHARE of its maximum hit points:
	// sets m_too_high (GM status: never)
	bool TooHigh(const glm::vec3 &start);
	// landed from a fall of `drop` units: the client's fall damage, reported as the client does (OP_EnvDamage, falling; OP_SafeFallSuccess)
	void Land(Client *me, float drop, const glm::vec3 &at);
	void Go(Client *me, const glm::vec3 &start); // m_path planned: stand up and start walking it
	// fills m_path (and the lift plan) for a walk from start; false if there's no way there
	bool PlanRoute(const glm::vec3 &start, const glm::vec3 &destination, bool through_zone_lines);
	// the mobs near the way from `from` to `to` that would aggro us (hostile, not grey to us, able to see
	// us): (x, y, z, their aggro radius and a margin), for the route to keep out of
	std::vector<glm::vec4> Threats(const glm::vec3 &from, const glm::vec3 &to) const;
	void SendUpdate(const glm::vec3 &pos, float heading, uint32 animation);
	// a real client clicks closed doors it walks into; returns true while we wait for one to open
	bool HandleDoors(uint64 now);
	// what the server's click handler would let this character open (key, keyring, guild, GM)
	static bool CanOpen(Client *me, Doors *door);

	// a lift: a platform door (open type 59) that moves `door_param` units up from where it
	// rests, called by buttons at the bottom and the top
	struct Lift {
		uint8     bottom_button = 0;
		uint8     top_button    = 0;
		glm::vec3 bottom{0.0f};  // standing on the platform, down
		glm::vec3 top{0.0f};     // ... and up
		glm::vec3 bottom_landing{0.0f}; // the call buttons, on each floor
		glm::vec3 top_landing{0.0f};
	};
	static std::vector<Lift> FindLifts();
	// the zone's swims: a navmesh link through water, and the way through the water between its ends
	struct Swim {
		glm::vec3              from{0.0f};
		glm::vec3              to{0.0f};
		std::vector<glm::vec3> points; // from and to included
	};
	static const std::vector<Swim> &Swims();
	// m_path (planned from start) takes a swim link: its ends become the way through the water
	void FollowSwims(const glm::vec3 &start);
	// m_path (planned from start) swims on the surface, as a player does: its steps under water lifted till
	// the head's out (not under a ceiling, nor through a bridge from the step before), down only at the end
	// to a destination under water
	void SwimOnSurface(const glm::vec3 &start);
	// how far above p the water ends (false: not in water, or no surface within SURFACE_UP)
	bool WaterTop(const glm::vec3 &p, float &top) const;
	// the zone's jumps: a navmesh link up a ledge higher than a stair, or across a gap, that a player
	// jumps (puppeteer's sweep adds them where nothing walks: maps/nav/<zone>.jumps.json)
	struct Jump {
		glm::vec3 from{0.0f};
		glm::vec3 to{0.0f};
		uint32    door = 0;  // (a drawbridge's: the door clicked to lower it before the crossing)
	};
	static const std::vector<Jump> &Jumps();
	// the zone's ladders: a link a player climbs straight up, or drops down (maps/nav/<zone>.ladders.json,
	// from puppeteer's navpatch: Cabilis East's guild hall, a ladder a floor)
	static const std::vector<Jump> &Ladders();
	// jumps or ladders ("jumps", "ladders"): the zone's maps/nav/<zone>.<kind>.json, read once per zone
	static const std::vector<Jump> &Links(const std::string &kind);
	// the step to m_path[i] climbs (or drops down) a ladder: up and down as well as across, off the floor
	bool OnLadder(size_t i) const;
	// the route's portal links (the zone navmesh's own ladders and drops, flagged as teleports), climbed as ladders
	std::vector<Jump> m_climbs;
	// the zone's drawbridges (maps/nav/<zone>.drawbridges.json, from puppeteer's navpatch: a one-way link over a door that lies
	// across a gap when open, Nagafen's Lair's DRAWBRIDGE1 over the lava): its door clicked (a player clicks the bridge itself) and
	// waited for, then crossed at the link's height (the door isn't in the collision map: under it is the lava)
	static const std::vector<Jump> &Drawbridges();
	// the step to m_path[i] crosses a drawbridge (its index in Drawbridges(), or -1)
	int OnDrawbridge(size_t i) const;
	// the step to m_path[i] is one of these links (its index, or -1)
	int OnLink(const std::vector<Jump> &links, size_t i) const;
	// the zone's drifts (maps/nav/<zone>.drifts.json, from puppeteer's navpatch: a link over a gap a player crosses only levitating)
	static const std::vector<Jump> &Drifts();
	// levitating or flying (the mode, or the spell effect)
	static bool Afloat(Client *me);
	// m_path (planned from start) takes a drift link and this character isn't levitating: sets m_too_high (GM status: never)
	bool NeedsLevitation(const glm::vec3 &start);
	// at a drawbridge's near end with its door closed: click it and wait (true while waiting)
	bool HandleDrawbridge(uint64 now);
	// the zone's teleport pads (maps/nav/<zone>.teleports.json: a zone point into the zone itself, Erudin's
	// between the upper city and the harbour): a link from beside the pad to where it puts you
	static const std::vector<Jump> &Teleports();
	// the step to m_path[i] is a teleport pad's (TeleportLink): taken at once, as the pad moves a player
	bool OnTeleport(size_t i) const;
	// marks the steps of m_path (planned from start) that take a jump link (m_jump_at); false, and
	// m_cant_jump, when it takes one this character can't jump now (jumping off, or too tired)
	bool MarkJumps(const glm::vec3 &start);
	// what a jump costs in endurance, as the server takes it for a client's (Handle_OP_Jump)
	static int JumpCost(Client *me);
	// m_path (planned from start) keeps the head under water longer at a stretch than this character's
	// air allows (UNDER_SHARE of it), with no water breathing: sets m_too_deep
	bool TooLongUnder(const glm::vec3 &start);
	// replaces m_path with a route through a lift when that's much shorter; true if it did
	bool PlanWithLift(const glm::vec3 &start, const glm::vec3 &destination, float direct_length);
	// the lift part of a walk; returns true while the lift has us (calling it, riding it)
	bool HandleLift(uint64 now);
	// the zone's map shows a way straight there: floor all along, no step higher than a stair, and
	// nothing in the way at body height
	// refused: counted there instead of logged (StepOntoNavmesh's rings: fifty a try)
	static bool StraightWalkable(const glm::vec3 &from, const glm::vec3 &to, int *refused = nullptr);
	// standing in a hole in the navmesh (a rock, a corner it left out): step straight to the nearest
	// spot a route starts from; true if m_path now goes there and on
	bool StepOntoNavmesh(const glm::vec3 &pos, const glm::vec3 &destination);
	void Note(const char *kind, const glm::vec3 &at, const glm::vec3 &to, const glm::vec3 &closest = glm::vec3(0.0f));
	// no route from `from` to `to`: notes which of no_mesh_here, no_mesh_there, not_connected
	void NoteNoRoute(const glm::vec3 &from, const glm::vec3 &to);
	// a navmesh route, or {} with *length = -1 if there isn't one
	static std::vector<glm::vec3> Route(const glm::vec3 &from, const glm::vec3 &to, float *length);

	NullStream                 *m_stream;
	DoneCallback               m_on_done;
	std::unique_ptr<EQ::Timer> m_timer;

	std::vector<glm::vec3> m_path;
	glm::vec3              m_pos{0.0f};       // our simulated position, like a real client's
	size_t                 m_next        = 0;
	bool                   m_moving      = false;
	bool                   m_stop_at_end = false; // the route ends at a zone line / teleport
	bool                   m_through     = false; // walk into zone lines (ZoneTo)
	uint16                 m_sequence    = 0;
	std::vector<NavNote>   m_notes;
	NoRouteMemo            m_no_route;          // the last walk Start found no route for: asked again at once, answered at once
	std::vector<NavNote>   m_no_route_notes;    // ... with its notes
	std::unique_ptr<EQ::Timer> m_breath_timer;
	int                    m_air = -1; // seconds of air left (-1: not counted yet, so full)
	bool                   m_too_deep = false; // the last plan was refused for keeping the head under too long
	bool                   m_cant_jump = false; // ... or for a jump this character can't make
	bool                   m_too_hot = false;   // ... or for more lava than this character can take (TooHot)
	bool                   m_too_high = false;  // ... or for a drop this character can't take (TooHigh)
	bool                   m_landed = false;    // a fall landed in this zone already: the client's first landing after zoning does no harm
	glm::vec3              m_walk_from{0.0f};   // where the walk of m_path started (the step before m_path[0])
	bool                   m_quiet = false;     // this walk is the mover's own (out of lava): no done callback for it
	// driving (Drive): the keys held, until when, and the heading we turn
	bool                   m_driving       = false;
	float                  m_drive_forward = 0.0f, m_drive_strafe = 0.0f, m_drive_turn = 0.0f;
	bool                   m_drive_walk    = false;
	uint64                 m_drive_until   = 0;
	float                  m_drive_heading = 0.0f;
	float                  m_drive_up      = 0.0f;  // up or down, in water, levitating or flying
	bool                   m_drive_jump    = false; // a jump asked for, taken at the next tick on the floor
	bool                   m_airborne      = false; // off the floor and not floating: a jump or a fall, under gravity
	float                  m_vz            = 0.0f;  // ... its speed up (units a second)
	float                  m_fall_top      = 0.0f;  // ... the highest it got: a landing's drop is from here
	std::function<void(const glm::vec3 &)> m_on_drive_zone_line;
	std::function<bool(const glm::vec3 &)> m_at_zone_point;
	void                   DriveTick();
	bool                   Floating(Client *me, const glm::vec3 &at) const; // in water, levitating or flying: no gravity, up and down
	void                   EndDrive();
	uint64                 m_lava_out_at = 0;   // when LeaveLava last looked for a way out and found none
	std::vector<bool>      m_jump_at;           // m_jump_at[i]: the step to m_path[i] is a jump
	size_t                 m_jumping = SIZE_MAX; // the step being jumped (m_path index), and from where
	glm::vec3              m_jump_from{0.0f};
	uint64                 m_env_damage_at = 0; // when something not a mob last hurt us (RecentEnvironmentDamage)
	std::string            m_env_damage;        // ... what it was

	// stuck detection
	glm::vec3 m_progress_pos{0.0f};
	uint64    m_progress_ms = 0;

	// the time the move covers: since the last tick, not TICK_MS, so a zone running its timers late doesn't slow us (Tick)
	uint64 m_last_tick_ms  = 0;
	uint64 m_late_since_ms = 0;  // the window the late ticks are counted in, and logged once a minute
	uint32 m_late_ticks    = 0;
	uint32 m_ticks         = 0;
	uint64 m_late_worst_ms = 0;

	// the door we clicked and are waiting on
	uint32 m_door_entity  = 0;
	uint64 m_door_wait_ms = 0;

	// a lift on the route: m_path[m_board] is the platform where we get on, m_path[m_board + 1]
	// the same platform at the other floor, m_path[m_board - 1] the call button's landing
	// a partial route being walked in legs towards m_final
	glm::vec3 m_final{0.0f};
	bool      m_partial = false;
	bool      m_avoid = false;            // this walk keeps round the mobs that would aggro us (Threats)
	uint32    m_boat_to = 0;              // the zone whose boat this walk is for: its box isn't kept round (Boats)
	float     m_swim = 0.0f;          // how much of m_path SwimOnSurface made a swim
	std::vector<glm::vec3> m_checked_path;  // the points of the route the last Check planned, all its legs
	float     m_checked_swim = 0.0f;  // ... of the route the last Check planned, all its legs
	int       m_legs    = 0;

	enum class LiftPhase { None, ToButton, Calling, Boarding, Riding, Off };
	LiftPhase m_lift_phase  = LiftPhase::None;
	size_t    m_board       = 0;
	uint8     m_lift_button = 0;
	uint64    m_lift_ms     = 0;   // calling: when the platform should be here; riding: when we got on
};
