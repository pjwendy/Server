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

#include "glm/vec3.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

// The mover's memory of its last walk that had no route (HeadlessMover::Start ended NoPath): the same walk asked again from the same
// place within a while is answered NoPath at once, with no planning and no log. Each time the same walk is planned again and fails
// again, the while doubles, up to MAX_MS. A walk from or to anywhere else, through zone lines or not where the failed one wasn't, after
// the zone's navmesh files changed (the generation), or after any walk got going (Clear) is planned as always.
// eq1's Halls of Honor, 22 Dec 13:20-17:23: Korrin stood on a cut-off strip of navmesh under the west colonnade and the raid asked for
// the same walk six times a second for four hours; every ask planned it again (a way round the mobs, past them, fifty spots round him
// to step onto the navmesh) and logged 53 lines, 1,700 "no way round" a minute, and the zone's log grew to 958 MB
class NoRouteMemo {
public:
	static constexpr float    NEAR     = 5.0f;     // the same walk: from and to each within this of the failed one's (3D)
	static constexpr uint64_t FIRST_MS = 2000;     // a walk that failed is held this long, then
	static constexpr uint64_t MAX_MS   = 60000;    // ... twice as long each time it fails again, up to this

	// the walk from `from` to `to` is the failed one, still held: answered NoPath without planning (counted)
	bool Held(const glm::vec3 &from, const glm::vec3 &to, bool through, uint32_t generation, uint64_t now)
	{
		if (!Same(from, to, through, generation) || now >= m_until) {
			return false;
		}
		++m_held;
		return true;
	}

	// a planned walk ended NoPath at `now`: held from now on (longer if it's the same walk that failed before)
	void Failed(const glm::vec3 &from, const glm::vec3 &to, bool through, uint32_t generation, uint64_t now)
	{
		const bool again = Same(from, to, through, generation);
		m_hold       = again ? std::min(m_hold * 2, MAX_MS) : FIRST_MS;
		m_held_said  = again ? m_held : 0;
		m_held       = 0;
		m_failures   = again ? m_failures + 1 : 1;
		m_from       = from;
		m_to         = to;
		m_through    = through;
		m_generation = generation;
		m_until      = now + m_hold;
		m_set        = true;
	}

	// a walk got going: nothing held
	void Clear() { m_set = false; m_held = 0; m_held_said = 0; m_failures = 0; m_hold = 0; }

	bool     Set() const { return m_set; }
	uint64_t HoldMs() const { return m_hold; }         // how long the last failure is held
	uint32_t Failures() const { return m_failures; }   // planned and failed in a row, this walk
	uint32_t HeldBefore() const { return m_held_said; } // the asks answered at once in the hold before the last failure
	uint32_t Held() const { return m_held; }            // ... and in this one so far

private:
	bool Same(const glm::vec3 &from, const glm::vec3 &to, bool through, uint32_t generation) const
	{
		return m_set && through == m_through && generation == m_generation && Dist(from, m_from) <= NEAR && Dist(to, m_to) <= NEAR;
	}
	static float Dist(const glm::vec3 &a, const glm::vec3 &b)
	{
		return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
	}

	bool      m_set        = false;
	glm::vec3 m_from{0.0f};
	glm::vec3 m_to{0.0f};
	bool      m_through    = false;
	uint32_t  m_generation = 0;
	uint64_t  m_until      = 0;
	uint64_t  m_hold       = 0;
	uint32_t  m_held       = 0;
	uint32_t  m_held_said  = 0;
	uint32_t  m_failures   = 0;
};
