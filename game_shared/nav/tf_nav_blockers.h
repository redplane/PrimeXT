/*
tf_nav_blockers.h - Tactical Force P14g: waypoint links blocked only by something that can be destroyed (engine-free)
A link is Open (not listed), Breakable (listed here: one entity stands in the way) or, as before, learned-blocked (tf_nav_world). The
table is agent-agnostic: an NPC or a bot decides with its own ILinkCost whether it breaks the entity or goes around.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include <vector>

namespace tf_nav
{
struct Blocker { int entIndex; int serial; };

class LinkBlockers
{
public:
	void Clear( void );
	// false when the link already has a different blocker (it is then plain blocked: the caller leaves it to the learned block); true when set or equal
	bool Set( int from, int slot, Blocker b );
	bool Get( int from, int slot, Blocker &out ) const;
	int ClearEntity( int entIndex, int serial );		// links opened; a different serial (a reused entity slot) clears nothing
	int Count( void ) const { return (int)m_e.size(); }
	bool At( int index, int &from, int &slot, Blocker &out ) const;	// index 0 .. Count() - 1

private:
	struct Entry { int from, slot; Blocker b; };
	std::vector<Entry> m_e;
};

// Per-agent view of the links: which may be used and what they cost on top of their length (search.h FindPath overload)
class ILinkCost
{
public:
	virtual ~ILinkCost() {}
	virtual bool Allowed( int from, int slot ) const = 0;
	virtual float ExtraCost( int from, int slot ) const = 0;
};
}
