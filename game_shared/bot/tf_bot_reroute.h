/*
tf_bot_reroute.h - Tactical Force P15cg.1: a bot that makes no progress on a walk finds another way (pure, engine-free)
The rule: while a bot means to walk to a goal, the remaining route must shrink by 1 m within 8 s of counted time. On a failure the bot avoids the failed
links for the round and plans the same goal again (Reroute), else takes another target of the same mission (OtherTarget), else retries the original
route once, ignoring the map-wide blocks (Retry), else waits 5 s and starts over (Wait). It never gives up the mission.
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_bot_reroute
{
constexpr float kNoProgressSeconds = 8.0f;		// counted seconds without progress
constexpr float kNoProgressDistance = 39.37f;	// u: 1 m the remaining route must shrink by
constexpr float kRetryWaitSeconds = 5.0f;
constexpr float kWatchTick = 0.1f;				// the watch is fed at most this often
constexpr int kMaxFailedLinks = 2;
constexpr int kMaxLadderLinks = 4;

enum class WalkKind : unsigned char { Roam = 0, Site, Bomb, VipZone, VipFollow, Guard, Hunt, Cover, Pickup, Flee, Escape, Retreat, FollowShield, Count };
const char *WalkKindName( WalkKind k );

struct LinkRef { int from = -1, to = -1; };

struct Watch
{
	int goal = -1;
	float best = 0.0f, counted = 0.0f;
	bool started = false;
	bool stale = false;			// a no-progress was just reported: the next note re-bases the link of the best (the failed links are read once, never again)
	LinkRef atBest, now;		// the link when the best was set, the link now
};

// remaining: the route length left (NaN: no change). counts: the bot means to move and nothing excuses it. dt: the time since the last note.
// Returns true on "no progress"; the watch then restarts its clock (best = remaining, counted = 0) and keeps the two links for FailedStretch.
bool Note( Watch &w, int goal, float remaining, LinkRef link, bool counts, float dt );
void Rebase( Watch &w, float remaining );		// a re-plan to the same goal: the best length is the new route's, the counted time stays
void Reset( Watch &w );
// the links of the failed stretch: the link at the best and the link now, no start-less link, no duplicate. Returns 0..2.
int FailedStretch( const Watch &w, LinkRef out[kMaxFailedLinks] );

enum class Step : unsigned char { None = 0, Reroute, OtherTarget, Retry, Wait };
const char *StepName( Step s );
struct Facts { bool searchBusy, routeAvoiding, otherTarget; };
struct Ladder
{
	int goal = -1;
	bool retried = false;
	float waitUntil = 0.0f;
	LinkRef links[kMaxLadderLinks];
	int nLinks = 0;
};
// the next step for a goal that made no progress (a goal change resets the ladder first); None while a search is busy (the decision waits for the next frame)
Step Next( Ladder &l, int goal, const Facts &f, float now );
bool Waiting( const Ladder &l, float now );
void AddLinks( Ladder &l, const LinkRef *links, int n );	// remembered for the Retry clean-up; at most kMaxLadderLinks, the oldest dropped
}
