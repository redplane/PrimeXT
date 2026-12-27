/*
tf_nav_noprogress.h - Tactical Force P15cg.1: which different bots failed to make progress on a link (engine-free)
A link that two different bots could not get along is closed for every bot for the rest of the map. One bot failing the same link again and again counts once,
so a single clumsy bot never closes a good link for everyone.
P15cm.6b: a failure is counted per (bot, round): the same bot failing the same link in two different rounds counts twice. A pit that one bot walks into round after round (the ladder of
cs_office node 334 was only ever entered by the same bot) was never closed for the map; a bot that was merely clumsy in one round still counts once.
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
	// reporter: a player index 1..64; epoch: the round the failure happened in (0 for none: the earlier behaviour, one count per bot).
	// Returns the number of distinct (reporter, epoch) failures of that link now (0 for a bad argument).
	int Report( int from, int to, int reporter, int epoch = 0 );
	// the player indexes that reported the link (up to maxOut); returns how many there are
	int Reporters( int from, int to, int *out, int maxOut ) const;
	// P15cm.6b: how many different links leaving `from` this reporter failed in this epoch (their `to` nodes into out, up to maxOut; out may be null)
	int LinksFailedFrom( int from, int reporter, int epoch, int *out, int maxOut ) const;
	void Clear( void ) { m_e.clear(); }
	int Count( void ) const { return (int)m_e.size(); }
private:
	struct Entry { int from, to; uint64_t mask; std::vector<uint64_t> keys; };	// keys: reporter | epoch << 8, one per distinct failure
	std::vector<Entry> m_e;
};
}
