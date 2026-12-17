/*
tf_tdm_rules.h - Tactical Force P15s: the pure rules of the team deathmatch (settings, scoring, win decision, respawn and protection timing, colours)
No engine calls: compiled into both DLLs and the server so the client self-test (tf_mode_selftest) can check every branch.
Values: the human's request 2026-12-04 (10..30 min, 50..150 kills, default 10 min and 100 kills, 7 s respawn) and his TFM plugin
GamePlay_TeamDeathMatch.sma (3 s protection, glow shell with amount 16).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_teams.h"
#include "tf_round_rules.h"

namespace tf_tdm_rules
{
using tf_teams::Team;
using tf_round_rules::Winner;

constexpr float kDefaultTimeLimitMin = 10.0f, kMinTimeLimitMin = 10.0f, kMaxTimeLimitMin = 30.0f;
constexpr int kDefaultKillLimit = 100, kMinKillLimit = 50, kMaxKillLimit = 150;
constexpr float kRespawnDelay = 7.0f, kProtectSeconds = 3.0f, kEndSeconds = 5.0f;	// kEndSeconds == tf_mission_result::kHoldSeconds
constexpr float kWeaponStaySeconds = 15.0f;	// P15s2: a dropped weapon (weaponbox) stays on the ground 15 s in team deathmatch
constexpr float kCorpseStaySeconds = 5.0f;	// P15bm.1: a dead body is hidden 5 s after the death in team deathmatch and free-for-all (before the 7 s respawn)
constexpr int kGlowAmount = 16;	// TFM fm_set_rendering amount

float ClampTimeLimit( float minutes );	// 10..30 (fractions kept); NaN -> 10
int ClampKillLimit( float value );	// 50..150, fractions cut; NaN -> 100

// the team a death scores for: the killer's team when killer and victim are on opposite teams; none (Unassigned) for a suicide / world death (selfOrWorld),
// a team kill, or when either side is on no team
Team ScoreFor( Team killer, Team victim, bool selfOrWorld );

struct MatchScore { int rebel, sf; Team firstKill; };
void AddKill( MatchScore &s, Team scorer );	// +1; firstKill set once; Unassigned: no change

enum class Why : unsigned char { None = 0, KillLimit, TimeScore, TimeFirstKill, TimeDraw };
struct Decision { Winner winner; Why why; };
// the order: a team at or over the kill limit (both: the higher score, equal: the first kill, none: draw); else, with the clock expired, the higher score,
// equal and above 0 the team of the first kill, otherwise a draw; else nobody yet (Winner::None)
Decision Decide( const MatchScore &s, int killLimit, bool clockExpired );
const char *WhyName( Why w );	// "kill-limit", "time-score", "time-first-kill", "time-draw"; "" otherwise

bool RespawnDue( float secondsDead );	// >= 7 s; NaN and negative: false
int RespawnCountdown( float secondsDead );	// ceil( 7 - s ) clamped 0..7 (NaN / negative: 7)
bool Protected( float secondsSinceSpawn, float protectSeconds );	// 0 <= s < protect; NaN and negative: false

enum class Block : unsigned char { None = 0, VictimProtected, MatchEnded };
// damage whose attacker is a player is refused to a protected victim, and to everybody once the match ended; world damage is never refused here
Block DamageBlock( bool attackerIsPlayer, bool victimProtected, bool matchEnded );
const char *BlockName( Block b );	// "victim-protected", "match-ended"; "" for None

struct Rgb { unsigned char r, g, b; };
bool GlowColour( Team t, Rgb &out );	// Special Force 0 70 255 (blue), Rebel 220 20 20 (red); false otherwise
bool HudColourForTeamName( const char *teamName, Rgb &out );	// P15ca.4: "Rebel" / "Special Force" (any case) -> HudColour; else false
bool HudColour( Team t, Rgb &out );	// Special Force 110 165 255, Rebel 255 110 90; false otherwise
}
