/*
tf_bot_hostage.h - Tactical Force P15cm.6: the bots in a hostage rescue round (engine-free, pure; compiled into both DLLs)
What a Special Force bot does about the hostages (go to a group, call it, lead it to a rescue zone, go back for a refused or fled hostage), how the Rebel bots'
hostage groups are formed, when a bot walks instead of runs while it leads, and when a shot is held because a hostage stands in the line of fire (H37, H38, H44).
A bot uses the same Use rule and the same rolls as a human: nothing here knows a hostage's characteristic or its roll (the server fills a view only with what a
player could see: where it is, whether it follows somebody, whether it cowers, and what the bot itself learned from a failed close call).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_types.h"

namespace tf_bot
{
constexpr float kHostageUnitsPerMeter = 39.37f;
constexpr float kHostageGroupRadius = 6.0f * kHostageUnitsPerMeter;	// hostages within 6 m of each other form one group (single link)
constexpr float kLeadLag = 6.0f * kHostageUnitsPerMeter;		// the leader walks when his farthest follower lags more than this
constexpr float kTargetHoldS = 4.0f;					// the first seconds after a walk target is chosen it is kept while it stays a candidate (a re-plan on every change made the bots turn on the spot)
constexpr float kClaimedPenalty = 1.6f;					// a hostage a teammate works on counts this much farther when the walk target is picked
constexpr float kStartSpreadS = 4.0f;					// every Special Force bot leaves the spawn within this many seconds of the round going live (a ragged line, not five bots in one doorway)
constexpr float kKeepTargetFactor = 1.3f;				// the hostage the bot walks to is kept unless another one is more than 23 % nearer (1 / 1.3)
constexpr float kLeadLagHysteresis = 2.5f * kHostageUnitsPerMeter;	// a walking leader runs again only when the lag is below kLeadLag minus this
constexpr float kLeadWaitLag = 14.0f * kHostageUnitsPerMeter;		// a follower this far behind: the leader goes back to it instead of on to the zone
constexpr float kCallStand = 1.6f * kHostageUnitsPerMeter;		// a bot calls from within this (inside the 2 m close range: every characteristic follows, H17)
constexpr int kMaxLeadFollowers = 4;						// a leader collects up to this many: every hostage of a normal map in one trip (P15cm.6b: 2 before; the follow tie-break, tf_hostage_rules::YieldsTo, ended the doorway deadlock that cap worked around)
constexpr float kCollectRange = 8.0f * kHostageUnitsPerMeter;		// a leader first calls the other callable hostages of the group within this, up to kMaxLeadFollowers followers (a player collects the group too)
constexpr float kCallAimTime = 0.25f;					// seconds on target before the Use press
constexpr float kCallRepeat = 0.6f;					// at most one Use press per this
constexpr float kCallJudge = 0.5f;					// seconds after a close press the bot looks whether the hostage follows; none: the hostage refuses it
constexpr float kHostageBodyRadius = 16.0f;				// u, the line-of-fire capsule radius
constexpr float kHostageBeyondTarget = 100.0f;				// u: the line of fire of a bot goes this far past the target (a miss flies on)
constexpr float kHostageAimMargin = 0.02f, kHostageAimMarginMax = 24.0f;	// the shot is not on the line exactly (weapon cone, sustained-fire spread, the bot's aim error: about 3 degrees): the capsule radius grows by this share of the distance to the target, at most this many u
constexpr float kEarlyFetchWindow = 45.0f;				// P15cm.7b (H46): the first seconds of a round the Special Force bots go straight for the hostages (no start spread, no plan, a far enemy is run past) unless the Rebels already hold a room
constexpr float kRoomHeldRadius = 12.0f * kHostageUnitsPerMeter;	// P15cm.7b: a Rebel seen within this of a hostage group means the Rebels hold that room
constexpr int kMaxHostageGroups = 4;						// the target tables hold kMaxSites (4) targets
constexpr float kHostageGuardShare = 0.7f;				// the share of the Rebel bots that guard the hostage groups (the rest hunt as before)
constexpr float kGuardRadius = 10.0f * kHostageUnitsPerMeter;	// a Rebel guard holds a camp or cover spot within 10 m of its group

struct HostageView
{
	int ent;			// entity index
	float pos[3];			// the feet (the floor point under it)
	float height;			// feet to head, u
	bool alive;			// living and not dying
	bool rescued;
	bool following;			// it follows somebody
	int leader;			// the player index it follows, 0 none
	bool refusesMe;			// this bot learned (a close call that did not make it follow) that it refuses him: another bot takes it
	bool lockedForMe;		// the 5 s lock of a failed far call is running for this bot (informational: a call inside the 2 m close range ignores the lock, H17, and a bot only calls from inside it)
	bool cowering;			// it hides after a gunfight (visible)
	bool wasMine;			// it followed this bot earlier this round (it fled, or was left behind)
	bool unreachable;		// the bot found no path to it
	bool claimed;			// a teammate bot is going to, calling or going back for it (the team spreads over the hostages instead of crowding one door)
	float pathToMe;			// the path length from the bot, < 0 = unknown (the straight distance is used)
};

// single-link clustering: two hostages are in one group when a chain of hostages at most kHostageGroupRadius apart joins them. groupOf[i] is the group of hostage i (0 .. count - 1,
// numbered by the lowest hostage index of the group); centres[g] the mean position. More groups than maxGroups: the extra ones are merged into the last group. Returns the group count.
int GroupHostages( const HostageView *h, int n, int *groupOf, float ( *centres )[3], int maxGroups );

enum class HostageTask : unsigned char { None = 0, GoTo, Call, LeadOut, Return, Hunt };
const char *HostageTaskName( HostageTask t );		// "none" "goto" "call" "lead" "return" "hunt"
struct HostageSelfIn { bool sf; int me; float pos[3]; int keepEnt = 0; bool strongKeep = false; };	// the bot: team Special Force, its player index, its feet, the hostage it walks to now (kept unless another is clearly nearer; strongKeep: kept while it is still a candidate, the first seconds after the choice)
struct HostageOut { HostageTask task; int targetEnt; int followers; };
// Special Force: followers (living, not rescued, following me) > 0 -> LeadOut, but a callable hostage within kCollectRange is called first (Call when inside the call range, else GoTo: the group is led out together);
// else a callable hostage (alive, not rescued, not following anybody, not refusing me, not locked for me)
// within callRange of the bot -> Call (the nearest; a hostage that was mine and fled counts first); else the nearest hostage by path (the straight distance when the path is unknown) that is
// alive, not rescued, not following, not refusing me and not unreachable -> Return when it was mine, else GoTo; none left -> Hunt. A Rebel: None.
HostageOut DecideHostageTask( const HostageSelfIn &s, const HostageView *h, int n, float callRange );
// P15cm.7b (H46): the early fetch. Open while the round is younger than kEarlyFetchWindow (liveAge, seconds since it went live; < 0 = not live) and no Special Force bot has seen a Rebel in a hostage room.
bool EarlyFetchOpen( float liveAge, bool roomHeld );
// the seconds a bot waits before it sets off: 0 while the early fetch is open (straight away), else up to kStartSpreadS (the ragged line of P15cm.6)
float FetchStartDelayMax( bool earlyOpen );
// the walk of a bot in the early fetch keeps going past an enemy it sees: open, the nearest seen enemy farther than fightFirstDist (1e9 = none seen) and not hit in the last second (sinceHit)
bool EarlyRunPast( bool earlyOpen, float nearestSeenDist, float sinceHit, float fightFirstDist );
// a Rebel at `rebel` is in a hostage room: within kRoomHeldRadius (straight, flat) of one of the group centres
bool RebelHoldsRoom( const float rebel[3], const float ( *groupCentres )[3], int groups );
inline bool IsHostageRole( Role r ) { return r == Role::Rescue || r == Role::LeadOut || r == Role::GuardHostages; }
int HostageGuardCount( int rebelBots );		// the Rebel bots dealt to the hostage groups: 0 for none, else at least 1 and round( kHostageGuardShare x n )
bool LeaderShouldWalk( float farthestFollowerLag );	// > kLeadLag
bool LeaderWalking( float farthestFollowerLag, bool wasWalking );	// the same with the hysteresis (a walking leader keeps walking until the lag is below kLeadLag - kLeadLagHysteresis)
// the line of fire: a hostage whose body capsule (radius kHostageBodyRadius + extraRadius, from its feet to its head) comes within the shot's line from the muzzle to the target (the target's own end
// included: a Rebel standing beside a hostage is not shot at) -> true: hold the shot. Returns the index of the first such hostage via `which` (-1 none).
bool HostageInLineOfFire( const float muzzle[3], const float target[3], const float ( *hostageFeet )[3], const float *hostageHeights, int n, int *which = nullptr, float extraRadius = 0.0f );
// P15cm.6b (H37, changed by the human 2026-12-27): only a Special Force bot holds a shot or a frag for a hostage (protecting them is its job); a Rebel bot keeps fighting
// (it still never aims at a hostage on purpose, and still respects its real teammates in the line)
inline bool HoldsFireForHostage( bool shooterIsRebel ) { return !shooterIsRebel; }
float AimMargin( float distToTarget );		// the extra capsule radius for a shot of that length: kHostageAimMargin x distance, at most kHostageAimMarginMax
// grenades: a hostage within `radius` of the landing point
bool HostageNearBlast( const float landing[3], const float ( *hostageFeet )[3], int n, float radius );
}
