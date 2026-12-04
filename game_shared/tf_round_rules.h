/*
tf_round_rules.h - Tactical Force P15f: the pure rules of the bomb-defuse rounds (win decision, phases, settings)
No engine calls: compiled into both DLLs and the server so the client self-test (tf_bomb_selftest) can check every branch.
Values: [RGD] ReGameDLL_CS 1f16a7f2 (multiplay_gamerules.cpp CheckWinConditions, CheckRoundTimeExpired, gamerules.h ROUND_RESPAWN_TIME);
[human] 2026-12-03 for the numbers (the TFM config: round 2.5 min, freeze 0 s, 9 rounds) and for the one-team default.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_round_rules
{
enum class Phase : unsigned char { Idle = 0, Freeze, Live, Ended };
enum class Winner : unsigned char { None = 0, Rebel, SpecialForce, Draw, Player };	// Player: P15y free-for-all, the winner's slot is in TFRound byte 6
enum class Why : unsigned char { None = 0, TargetBombed, BombDefused, SfEliminated, RebelsEliminated, AllDead, TargetSaved };

// the players who take part in the round (a player who joined late and waits for the next round is not counted)
struct Counts { int rebels, rebelsAlive, rebelsDead, sf, sfAlive, sfDead; };
struct BombState { bool planted, exploded, defused; };
struct Decision { Winner winner; Why why; };

// The CS order ([RGD] CheckWinConditions): 1 (one-team rule off) a team with no player: no decision; 2 exploded: Rebel; 3 defused: Special Force;
// 4 all Special Force dead, a Rebel alive: Rebel (also with the bomb planted); 5 all Rebels dead, a Special Force alive, no bomb planted: Special Force;
// 6 everybody dead, no bomb planted: draw; 7 the round clock expired, no bomb planted: Special Force (target saved).
// Rows 4 to 6 need a player in both teams. With nobody on a team there is no round and no decision. A planted bomb stops the clock and leaves rows 5 and 6 to the bomb.
Decision Decide( const Counts &c, const BombState &b, bool clockExpired, bool roundsWithOneTeam );

constexpr float kDefaultRoundTimeMin = 2.5f, kDefaultFreeze = 0.0f, kDefaultRestartDelay = 5.0f;
constexpr int kDefaultMaxRounds = 9;
constexpr float kLateSpawnWindow = 20.0f;	// [RGD] ROUND_RESPAWN_TIME

bool CanLateSpawn( float secondsIntoLive );	// < 20 s (negative: a clock jump: still true)
int PickC4Carrier( int rebelCount, unsigned seed );	// an index 0..rebelCount-1, -1 when there is no Rebel

float ClampRoundTime( float minutes );	// 1..9; NaN -> 2.5
float ClampFreeze( float seconds );	// 0..60; NaN -> 0
int ClampMaxRounds( float value );	// 0 (no limit) .. 250; NaN -> 9; fractions are cut
float ClampRestartDelay( float seconds );	// 1..15; NaN -> 5

bool MatchOver( int roundsPlayed, int maxRounds );	// maxRounds > 0 and roundsPlayed >= maxRounds
int FormatClock( float seconds, char *out, int size );	// "m:ss" of the seconds rounded up (negative / NaN -> 0:00); returns the length, 0 when `size` < 7
// P15j: the clock frame shows "mm:ss" (always two minute digits: 0:05 -> "00:05", 150 s -> "02:30", 600 s -> "10:00"; capped 99:59; NaN / negative -> "00:00"); returns 5, 0 when `size` < 6
int FormatClockPadded( float seconds, char *out, int size );
// P15j (human 2026-12-03): the number of seconds the frame shows. A planted bomb shows its own remaining time (display only, the bomb timer decides the round); otherwise the phase time.
float ClockSeconds( float phaseLeft, bool bombPlanted, float bombRemaining );
enum class ClockKind : unsigned char { Hidden = 0, Round, Freeze, Bomb };
// what the frame shows: a planted bomb (TFBomb state 1) wins over the phase; defused (2), exploded (3) and none (0) fall back to the phase rules: Live -> Round, Freeze -> Freeze, Idle / Ended -> Hidden
ClockKind ClockFor( int phase, int bombState );
float BombRemaining( float timer, float elapsed );	// timer - elapsed clamped to 0..timer; NaN / timer <= 0 -> 0
const char *WhyName( Why w );	// "target-bombed", "bomb-defused", "sf-eliminated", "rebels-eliminated", "all-dead", "target-saved"; "" otherwise
const char *WinnerName( Winner w );	// "rebel", "sf", "draw", "player"; "none" otherwise
}
