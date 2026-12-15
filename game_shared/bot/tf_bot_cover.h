/*
tf_bot_cover.h - Tactical Force P15bb.7: a teammate bot follows a shield holder and uses his shield as cover (engine-free; compiled into both DLLs)
Design D1-D9 (plans/.../p15bb7-bot-shield-cover/architecture-design.md): who follows, when following is on, where the follower stands, when it ends.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_types.h"

namespace tf_bot
{
constexpr float kRecruitRadius = 800.0f, kRecruitPathMax = 1200.0f, kReleaseRadius = 1200.0f;
constexpr float kFollowBack = 56.0f, kFollowSide = 48.0f, kFollowLoose = 96.0f, kFollowDirect = 128.0f, kFollowStand = 16.0f, kFollowFightTol = 24.0f;
constexpr float kFollowDesire = 65.0f, kSideFlipHold = 0.3f, kSideFlipGap = 1.0f, kRepickWait = 3.0f;
constexpr float kFollowFightSeen = 3.0f;		// D3: an enemy Seen this recently is a fight
constexpr float kFollowKnownNear = 1500.0f;		// D3: an enemy known this near the holder

struct FollowCand
{
	int ent;
	Difficulty d;
	bool alive, teammate, isHolder, isVip, onBombTask, carriesC4, following;
	float pathLen;			// path length to the holder (u); NaN or above kRecruitPathMax: never
	float sinceReleased;		// seconds since this bot last stopped following (a large number when never)
};
// D2: the candidate that follows: hard or expert only; the shortest path wins, ties the lower entity index; -1 none
int PickFollower( const FollowCand *c, int n );

struct FollowActiveIn { bool holderAlive, holderHasShield, fightNear, knownNear, holderAdvancing; };
// D3: following is on while the holder carries a shield and a fight is on near him, an enemy is known near him, or he advances
bool FollowActive( const FollowActiveIn &in );

// D4: the follower's slot: `back` u behind the holder along the cover direction (yaw in degrees), `sideOff` u to the side (side +1 right of the direction, -1 left, 0 none);
// the z of the holder. A NaN yaw gives the holder's own position (no direction to stand behind).
Vec3 FollowSlot( const Vec3 &holderPos, float coverYaw, int side, float back, float sideOff );

enum class FollowEnd : unsigned char { None = 0, Dead, NoShield, Far, Inactive, Mission, HolderLeft };
// D7, first match: holder dead, no shield, farther than kReleaseRadius or unreachable, the follower took a mission task, following not active
FollowEnd FollowCheck( bool holderAlive, bool holderHasShield, float dist, bool reachable, bool active, bool missionTask );
const char *FollowEndName( FollowEnd e );		// "none" "dead" "no-shield" "far" "inactive" "mission" "holder-left"

// D6: the follower held fire for `heldFor` s because a teammate stood in the line, and its last side flip was `sinceFlip` s ago
bool ShouldFlipSide( float heldFor, float sinceFlip );
}
