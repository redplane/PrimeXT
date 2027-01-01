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
enum class Why : unsigned char { None = 0, TargetBombed, BombDefused, SfEliminated, RebelsEliminated, AllDead, TargetSaved, TimeUp,
	VipEscaped, VipAssassinated, VipNotEscaped, HumansInfected, ZombiesEliminated,
	HostagesRescued, HostagesNotRescued, LastHostageKilled, HostagesDead,
	SurvivorsKilled, HumansKilled, HostagesKilled };	// P15az.7: TimeUp (a team-round draw by the clock); P15ba.2: the three VIP reasons (appended); P15ci.1: HumansInfected, ZombiesEliminated (appended); P15cm.1: the four hostage reasons (appended); P15cr.4: SurvivorsKilled; P15cs.1: HumansKilled; P15cv.3: HostagesKilled (appended last; LastHostageKilled and HostagesDead stay for the numbering but are never produced again)
enum class VipState : unsigned char { None = 0, Alive, Escaped, Dead };	// P15ba.2: None = no VIP this round

// the players who take part in the round (a player who joined late and waits for the next round is not counted)
struct Counts { int rebels, rebelsAlive, rebelsDead, sf, sfAlive, sfDead; };
struct BombState { bool planted, exploded, defused; };
struct Decision { Winner winner; Why why; };

// The CS order ([RGD] CheckWinConditions): 1 (one-team rule off) a team with no player: no decision; 2 exploded: Rebel; 3 defused: Special Force;
// 4 all Special Force dead, a Rebel alive or no Rebel at all: Rebel (also with the bomb planted); 5 all Rebels dead, a Special Force alive or no Special Force at all, no bomb planted: Special Force;
// 6 both teams have players, everybody dead, no bomb planted: draw; 7 the round clock expired, no bomb planted: Special Force (target saved).
// P15az.1: a wiped-out team loses also when the other team has nobody (rows 4 and 5); the draw needs both teams. With nobody on a team there is no round and no decision.
// A planted bomb stops the clock and leaves rows 5 and 6 to the bomb.
// P15cl.1b / P15cl.1c (human 2026-12-25, every bomb round): with the bomb planted and every Special Force dead the Rebels win at once (sf-eliminated), also when every Rebel is dead too.
Decision Decide( const Counts &c, const BombState &b, bool clockExpired, bool roundsWithOneTeam );
// P15az.1: the elimination rows (4, 5, 6) of every team round, one function: Decide calls it, and the fy_ / aim_ / cs_ team rounds (P15az.7) call it with bombPlanted false.
// Winner::None when no row applies.
Decision Eliminated( const Counts &c, bool bombPlanted );
// P15az.7: the round decision of a team round with no mission (fy_ / aim_ / cs_): nobody on a team -> none; the one-team rule off (roundsWithOneTeam false) and a team with no player -> none;
// the elimination rows (Eliminated( c, false )); else the round clock expired -> Draw / TimeUp (CS gives the Terrorists a map with no objective; with no hostages a draw is the fair default).
Decision DecideElimination( const Counts &c, bool clockExpired, bool roundsWithOneTeam );

// P15ba.2: the round decision of a VIP round: nobody on a team -> none; VIP escaped -> Special Force / VipEscaped; VIP dead (killed, gone, changed team) -> Rebel / VipAssassinated;
// the elimination rows (Eliminated( c, false ): every Rebel dead -> Special Force even when the VIP has not escaped); the clock expired: VIP alive -> Rebel / VipNotEscaped, no VIP -> Draw / TimeUp.
// The VIP being the last Special Force alive decides nothing.
Decision DecideVip( const Counts &c, VipState v, bool clockExpired );

// P15cv.3 (C2, H124): the round decision of a hostage rescue round is by counts only. `alive` = living and not rescued; total = alive + rescued + dead; target = ceil( N / 2 ) with N the hostages at round start.
// `first` latches the first target reached this round (a kill count at the target = Killed, a rescue count at the target = Rescued); it never changes back, so two events of one frame keep their order.
enum class HostageFirst : unsigned char { None = 0, Killed, Rescued };
// P15cx.10 (H184, human 2027-01-01): ONE rescue wins for Special Force (target = 1); the Rebels win only when EVERY hostage is dead (killTarget = N); `target` is the rescue target.
struct HostageCounts { int total, alive, rescued, dead; int target = 0; HostageFirst first = HostageFirst::None; int killTarget = 0; };
int HostageRescueTarget( int startCount );	// 1 for n > 0, else 0: the rescues that win the round for Special Force (H184)
int HostageKillTarget( int startCount );	// n for n > 0, else 0: the hostage deaths that win it for the Rebels (every hostage)
// First match wins: nobody on a team -> none; the one-team rule off and a team with no player -> none; total == 0 or target == 0 -> DecideElimination (a map with no hostage, H1);
// first == Killed -> Rebel / HostagesKilled; first == Rescued -> Special Force / HostagesRescued; every Rebel dead -> Special Force / RebelsEliminated; every Special Force dead -> Rebel / SfEliminated
// (both dead in one frame: the elimination tie rule, a draw); the clock out -> Rebel / HostagesNotRescued. Every hostage death counts toward killed (H124): a player, a grenade, a fall, the world.
Decision DecideHostage( const Counts &c, const HostageCounts &h, bool clockExpired, bool roundsWithOneTeam );
const char *VipStateName( VipState v );	// "none", "alive", "escaped", "dead"; "" out of range

constexpr float kDefaultRoundTimeMin = 2.5f, kDefaultFreeze = 0.0f, kDefaultRestartDelay = 5.0f;
constexpr int kDefaultMaxRounds = 9;
constexpr float kLateSpawnWindow = 20.0f;	// [RGD] ROUND_RESPAWN_TIME

bool CanLateSpawn( float secondsIntoLive );	// < 20 s (negative: a clock jump: still true)
// P15cv.4 (Q14, H134, human 2026-12-31: "Spectator cannot join the round once the round starts"): in a hostage round a player who was a team-less spectator at any time after the round went
// Live does not spawn until the next round, whatever the clock says (so he cannot peek at the hostages as a spectator and rejoin); everybody else keeps CanLateSpawn.
bool MaySpawnLate( bool spectatedSinceLive, bool modeAllowsLateSpawn );	// !spectatedSinceLive && modeAllowsLateSpawn (the mode's own window: JoinsLateRound, by default CanLateSpawn)
// P15ce.1 (human, 2026-12-22): a human who joins a Live round after the late-spawn window, while at most one human takes part in it, calls the round off instead of waiting for the clock
// (the host alone with the clock running: the second human would wait up to 2:30). A bot never does. The void round is not counted, has no winner and restarts after kVoidRestartDelay.
struct JoinFacts { bool human; float secondsIntoLive; bool live; int humansInRound; };	// humansInRound: humans with m_inRound true, the joiner excluded
bool RestartForJoiner( const JoinFacts &f );	// human && live && !CanLateSpawn( secondsIntoLive ) && humansInRound <= 1
constexpr float kVoidRestartDelay = 3.0f;	// seconds between the void and the new round (CS: "Game will restart in 3 seconds")

int PickC4Carrier( int rebelCount, unsigned seed );	// an index 0..rebelCount-1, -1 when there is no Rebel

// P15cm.7 (H45): mp_roundtime 0 = "no explicit host value": the mode's own default (tf_game_mode::DefaultRoundMinutes, passed in); any other value is the host's, clamped
constexpr float kRoundTimeAuto = 0.0f;
float RoundMinutes( float cvarMinutes, float modeDefaultMinutes );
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
const char *WhyName( Why w );	// "target-bombed", "bomb-defused", "sf-eliminated", "rebels-eliminated", "all-dead", "target-saved", "time-up", "vip-escaped", "vip-assassinated", "vip-not-escaped", "humans-infected", "zombies-eliminated", "hostages-rescued", "hostages-not-rescued", "last-hostage-killed", "hostages-dead", "survivors-killed"; "" otherwise
const char *WinnerName( Winner w );	// "rebel", "sf", "draw", "player"; "none" otherwise

// P15ax.3: the bomb-defuse match is a best of N rounds (N = 5, 7, 9, 11 or 13, default 9)
constexpr int kDefaultRoundTarget = 9;
int RoundTarget( const char *value, bool &valid );	// 5/7/9/11/13 (also "9.0") -> that, valid; anything else (nullptr, "", 8, abc) -> 9, valid = false
int WinsNeeded( int target );	// target / 2 + 1
enum class MatchWhy : unsigned char { None = 0, Majority, Rounds };
struct MatchEnd { bool over; Winner winner; MatchWhy why; };	// winner Rebel / SpecialForce / Draw when over
// a team with the majority of the target ends the match at once; else when `target` rounds were played (a drawn round counts as played) the team with more wins takes it, equal wins is a draw
MatchEnd CheckMatch( int rebelWins, int sfWins, int roundsPlayed, int target );
const char *MatchWhyName( MatchWhy w );	// "majority", "rounds"; "" otherwise
}
