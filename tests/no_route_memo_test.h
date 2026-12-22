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

#include "cppunit/cpptest.h"
#include "zone/headless/no_route_memo.h"

// the headless mover's memory of a walk with no route (zone/headless/no_route_memo.h): the same walk asked again at once is answered
// at once, for longer each time it is planned and fails again; anything else is planned (eq1's Halls of Honor, 22 Dec: 1,700 "no way
// round" a minute for four hours from one walk asked six times a second)
class NoRouteMemoTest : public Test::Suite {
public:
	NoRouteMemoTest()
	{
		TEST_ADD(NoRouteMemoTest::HeldThenPlannedAgain);
		TEST_ADD(NoRouteMemoTest::HoldDoublesToTheCap);
		TEST_ADD(NoRouteMemoTest::OtherWalksPlanned);
		TEST_ADD(NoRouteMemoTest::ClearedByAWalk);
	}

private:
	const glm::vec3 from{-316.0f, 1656.0f, 2.0f};
	const glm::vec3 to{-299.0f, 1667.1f, 1.4f};

	void HeldThenPlannedAgain()
	{
		NoRouteMemo m;
		TEST_ASSERT(!m.Held(from, to, false, 0, 1000));      // nothing failed yet: planned
		m.Failed(from, to, false, 0, 1000);
		TEST_ASSERT(m.HoldMs() == NoRouteMemo::FIRST_MS);
		TEST_ASSERT(m.Held(from, to, false, 0, 1150));       // asked again 150 ms later: answered at once
		TEST_ASSERT(m.Held(from + glm::vec3(2.0f, 1.0f, 0.0f), to + glm::vec3(0.0f, 3.0f, 0.0f), false, 0, 2000)); // the same walk, a step off
		TEST_ASSERT(m.Held() == 2);
		TEST_ASSERT(!m.Held(from, to, false, 0, 3000));      // the hold over: planned again
	}

	void HoldDoublesToTheCap()
	{
		NoRouteMemo m;
		uint64_t now = 0;
		for (int i = 0; i < 12; ++i) {
			TEST_ASSERT(!m.Held(from, to, false, 0, now));
			m.Failed(from, to, false, 0, now);
			TEST_ASSERT(m.Failures() == static_cast<uint32_t>(i + 1));
			TEST_ASSERT(m.Held(from, to, false, 0, now + m.HoldMs() - 1));
			now += m.HoldMs();
		}
		TEST_ASSERT(m.HoldMs() == NoRouteMemo::MAX_MS);      // 2, 4, ... 64 s capped at 60: at most one plan a minute
		TEST_ASSERT(m.HeldBefore() == 1);                    // the asks answered at once in the hold before the last plan
	}

	void OtherWalksPlanned()
	{
		NoRouteMemo m;
		m.Failed(from, to, false, 0, 0);
		TEST_ASSERT(!m.Held(from + glm::vec3(20.0f, 0.0f, 0.0f), to, false, 0, 100));  // moved (summoned, walked elsewhere)
		TEST_ASSERT(!m.Held(from, to + glm::vec3(0.0f, 0.0f, 30.0f), false, 0, 100));  // somewhere else
		TEST_ASSERT(!m.Held(from, to, true, 0, 100));                                  // into a zone line, where it wasn't
		TEST_ASSERT(!m.Held(from, to, false, 1, 100));                                 // the navmesh files read again
		m.Failed(from + glm::vec3(50.0f, 0.0f, 0.0f), to, false, 0, 100);              // a different walk failing starts over
		TEST_ASSERT(m.Failures() == 1 && m.HoldMs() == NoRouteMemo::FIRST_MS);
	}

	void ClearedByAWalk()
	{
		NoRouteMemo m;
		m.Failed(from, to, false, 0, 0);
		m.Clear();
		TEST_ASSERT(!m.Set());
		TEST_ASSERT(!m.Held(from, to, false, 0, 100));
	}
};
