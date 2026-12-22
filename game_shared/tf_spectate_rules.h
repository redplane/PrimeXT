/*
tf_spectate_rules.h - Tactical Force P15ca.15: the pure rules of the spectator mode (who may be watched, in which order, which view, when it starts)
Compiled into the server and the client DLL; no engine calls, so the client self-test (tf_spectate_selftest) checks every branch.

Setting (server cvar tf_spectate_mode): team = a dead player watches the living players of his own team (the default, also for any unknown value),
all = living players of any team (inter-team locked), free = like all, plus a free camera.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_game_mode.h"

namespace tf_spectate_rules
{
enum class Setting : unsigned char { TeamLocked = 0, InterTeamLocked, FreeLook };
Setting FromCvar( const char *value );	// "team" | "all" | "free", case-insensitive; null, empty or anything else: TeamLocked
const char *CvarValue( Setting s );	// "team" | "all" | "free"

enum class View : unsigned char { InEye = 0, Chase, Roam, DeathView };
int ObsMode( View v );	// OBS_IN_EYE (4), OBS_CHASE_FREE (2), OBS_ROAMING (3), OBS_NONE (0)
View FromObsMode( int obs );	// the inverse; anything unknown is DeathView
View NextView( Setting s, View v );	// InEye -> Chase -> (Roam if FreeLook) -> InEye; DeathView -> InEye

constexpr float kStartDelay = 3.0f;	// seconds after the death
constexpr float kDeadTargetHold = 2.0f;	// seconds the view stays on a target that died

bool Applies( tf_game_mode::Mode m );	// the team-round modes: BombDefuse, Elimination, VipAssassination
bool StartDue( float now, float diedAt, float holdUntil );	// now >= max( diedAt + kStartDelay, holdUntil ); holdUntil is the killcam end (0 = none)

struct Candidate
{
	int index;	// player index 1..32
	int team;	// 0 = no team
	bool alive;
	bool bot;
	float distToBody;	// distance from the spectator's body
	bool isKiller;
};

bool MayWatch( Setting s, int spectatorTeam, const Candidate &c );	// alive and ( the same team, or the setting is not TeamLocked, or either team is 0 )
int FirstTarget( Setting s, int spectatorTeam, const Candidate *c, int n );	// the killer if allowed, else the nearest allowed; 0 when none
// dir +1 next, -1 previous, in scoreboard order (team, then index), wrapping; current may be 0 or not in the list. 0 when no allowed candidate
int NextTarget( Setting s, int spectatorTeam, const Candidate *c, int n, int current, int dir );
bool HideWatchedBody( bool watchesInEye, bool killcamActive );	// P15ce.3: watchesInEye && !killcamActive: the first-person spectator hides the body he looks through only in the live game
bool SwitchAfterDeath( float now, float targetDiedAt );	// now >= targetDiedAt + kDeadTargetHold
}
