/*
tf_nav_noprogress.h - Tactical Force P15cg.1: which different bots failed to make progress on a link (engine-free)
A link that two different bots could not get along is closed for every bot for the rest of the map. One bot failing the same link again and again counts once,
so a single clumsy bot never closes a good link for everyone.
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include <stdint.h>
#include <vector>

namespace tf_nav
{
class NoProgressLedger
{
public:
	static constexpr int kBlockReporters = 2;
	// reporter: a player index 1..64. Returns the number of distinct reporters of that link now (0 for a bad argument).
	int Report( int from, int to, int reporter );
	// the player indexes that reported the link (up to maxOut); returns how many there are
	int Reporters( int from, int to, int *out, int maxOut ) const;
	void Clear( void ) { m_e.clear(); }
	int Count( void ) const { return (int)m_e.size(); }
private:
	struct Entry { int from, to; uint64_t mask; };
	std::vector<Entry> m_e;
};
}
