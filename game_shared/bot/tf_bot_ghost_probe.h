/*
tf_bot_ghost_probe.h - Tactical Force P15cl.3: Special Force bots fire probing shots to find ghosts, guess where a ghost is, and focus only on a running ghost they see
(engine-free pure rules, both DLLs). The server side is server/bot/tf_bot_ghost_probe.cpp and tf_bot_ghost_run.cpp. See TACTICAL_FORCE.md "Special Force bots in a Ghost match".

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_ghost.h"

namespace tf_bot
{
// ---- D1: the focus rule. A running ghost in sight (or within 3 m, his steps are heard) or one that hit the bot is focused; a walking one is only a glimpse (a guess) ----
enum class GhostFocus : unsigned char { None = 0, Glimpse, Focus };
GhostFocus FocusFor( NoticeWhy why, bool running );
const char *GhostFocusName( GhostFocus f );		// "none" "glimpse" "focus"

// ---- D2: the probe ----
constexpr float kProbeGapMin = 4.0f, kProbeGapSpan = 4.0f, kProbeEvidenceFactor = 0.5f, kProbeEasyFactor = 1.5f, kEvidenceFresh = 20.0f, kEvidenceNearM = 15.0f;
constexpr float kProbeMinM = 3.0f, kProbeMaxM = 15.0f, kProbeTeammateM = 2.0f, kProbeTeammateLineDeg = 15.0f, kProbeRepeatM = 2.5f, kProbeRepeatS = 10.0f;
constexpr float kProbeBehindDeg = 60.0f, kProbeEvidencePointM = 6.0f, kProbeChargeNearM = 5.0f, kProbeChargeFarM = 10.0f, kTeamCueM = 20.0f;
// the seconds until the next probe: 4 + 4 x roll, x0.5 with ghost evidence near, x1.5 for an Easy bot. A NaN roll counts as 0, a roll is clamped to 0..1.
float ProbeGap( Difficulty d, bool evidenceNear, float roll );
struct ProbePointIn { float distU; bool clearLine, nearTeammate, inTeammateLine, probedRecently, behind, nearEvidence, narrow; };
// -1 = not a candidate (distance outside 3..15 m or NaN, no clear line, near a teammate, in a teammate's line, probed recently); else 1 + 1.5 behind + 2 nearEvidence + 0.5 narrow + 0.5 in 5..10 m
float ScoreProbePoint( const ProbePointIn &in );
// a weighted draw among the (at most) 3 best scores above 0; the index into score[], -1 none. roll NaN counts as 0.
int PickProbePoint( const float *score, int n, float roll );
int ProbeShots( WeaponKind k, float roll );		// a shotgun 1; else 1 (roll < 0.5) or 2
bool ProbeAllowed( int clip, int magazine );		// the clip holds at least a third of the magazine (rounded up) and at least 1 round

// ---- D4: the guess fire in the Attack ----
constexpr float kGuessBaseU = 16.0f, kGuessMaxU = 120.0f, kGuessGap = 0.25f;
float GuessRadius( float ageSeconds );			// min( 120, 16 + walk speed x age ); a negative age counts as 0, NaN -> 120
Vec3 GuessPoint( const Vec3 &lastKnown, float ageSeconds, float rollA, float rollB );	// uniform in the horizontal disc of GuessRadius around lastKnown (rolls clamped to 0..1)
int GuessBurst( WeaponKind k, float roll );		// rifle / SMG 2 or 3 rounds, pistol 1 or 2, shotgun / sniper / marksman / other 1
}
