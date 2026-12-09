/*
tf_melee.h - Tactical Force P15as: melee weapons, the pure rules (no engine calls)
One row per melee weapon (Def), the slash rules, the state machine (the stab states are declared now and used by P15as.2), the switch lock and the auto-select weight.
Compiled into both DLLs: the server weapon, the predicting client weapon and the self-tests call the same functions.
A new melee weapon adds a header (<W>_SLASH_DAMAGE, <W>_SLASH_REACH, <W>_SLASH_HIT_CYCLE, <W>_SLASH_MISS_CYCLE, its sounds) and one row in tf_melee.cpp.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_melee
{
constexpr float kInchesPerMeter = 39.37f;
constexpr int kAutoSelectWeight = 4;		// O2 (assumption, human to confirm): the HL iWeight of every melee weapon: secondaries 5-7, the C4 3, grenades 2
enum class SwitchLock : unsigned char { WholeAnimation = 0, SlashCycle };
constexpr SwitchLock kSlashSwitchLock = SwitchLock::WholeAnimation;	// O1 (assumption, human to confirm): the slash queues a switch for its whole animation (1.2 s in the model)
constexpr float kBotVsHumanMultiplier = 1.4f;	// P15as.4: a bot's knife against a real player (human 2026-12-09)

struct Def
{
	int weaponId;
	const char *code;			// "knife"
	float slashDamage;			// 35
	float slashReach;			// u, 48 (1.2 m)
	float slashHitCycle;			// s, 0.4 (anything touched, a wall included)
	float slashMissCycle;			// s, 0.35
	// the stab (P15as.2): 80 at full extension within 48 u; the blade's reach grows from stabMinReach to stabReach and the damage progress from stabMinProgress to 1
	// between thrustStartFrame and fullExtensionFrame of stab_release; the hit window ends at thrustEndFrame
	float stabMaxDamage, stabReach, stabMinReach, stabMinProgress;
	int thrustStartFrame, fullExtensionFrame, thrustEndFrame;
	float stabFps;				// the frames per second of stab_start and stab_release when the model cannot be read
	const char *slashSound[2];		// a miss (whoosh), picked at random
	const char *hitSound[4];		// flesh, picked at random
	const char *wallSound;
	const char *stabSound;			// a stab that hits flesh (P15as.2)
	const char *deploySound;
};
int Count();
const Def &At( int i );
const Def *DefFor( int weaponId );		// nullptr = not a melee weapon (the dev row exists only in the test build)
bool IsValid( const Def &d );			// damage >= 1, reach > 0, cycles > 0, every sound path non-empty and under 64 characters (the engine's limit)

enum class State : unsigned char { Idle = 0, Windup, Hold, Reverse, Thrust, Count };
enum class Action : unsigned char { None = 0, Slash, StartWindup, EnterHold, StartReverse, StartThrust, BackToIdle };
enum class SlashResult : unsigned char { Miss = 0, Wall, Flesh };

struct StepIn
{
	State state;
	float phaseLeft;		// s left in the running stab stage (Windup, Reverse, Thrust); <= 0 = the stage is due (the codebase's countdown convention)
	bool attack, attack2;		// IN_ATTACK / IN_ATTACK2 down this command
	bool attack2Latched;		// attack2 must be released before a new stab (set by a cancel)
	bool cycleReady;		// the slash / stab cycle is over (m_flNextPrimaryAttack due)
	bool switchDeferred;		// a switch waits for this weapon: no new attack starts
};
struct StepOut { State state; Action action; bool attack2Latched; };
// Idle: nothing while a switch waits; attack2 (not latched, cycle over) -> StartWindup; else attack + cycle over -> Slash. Windup: attack ignored; attack2 held -> wait, then
// EnterHold once the wind-up is over; released on or after its last frame -> StartThrust (a full wind-up); released earlier -> StartReverse (the cancel, latch set).
// Hold: attack2 held -> wait for ever; released -> StartThrust. Reverse and Thrust: BackToIdle when over, every input ignored. A state out of range reads as Idle.
StepOut Step( const StepIn &in );

float SlashCycle( const Def &d, SlashResult r );	// Miss -> slashMissCycle, Wall / Flesh -> slashHitCycle; an out-of-range result counts as a miss
int SlashDamage( const Def &d );			// whole points, >= 1
int BotBonusDamage( int damage, bool attackerIsBot, bool victimIsHumanPlayer );	// P15as.4: a bot against a real player -> round( damage * kBotVsHumanMultiplier ) (35 -> 49), never below the base; else damage

// the stab (P15as.2), all in seconds / frames of stab_release unless said otherwise
float FrameTime( int frame, float fps );					// frame / fps; fps <= 0 -> 0
float ReverseLength( float windupLen, float phaseLeftAtRelease );		// the wind-up played backwards takes as long as it had played forward: clamp( windupLen - phaseLeft, 0, windupLen )
float ReverseFrame( float phaseLeft, float fps, int numFrames );		// the frame of stab_start to show while the reverse has phaseLeft to go: clamp( phaseLeft * fps, 0, numFrames - 1 )
bool InThrustWindow( const Def &d, float elapsed, float fps );		// FrameTime( thrustStartFrame ) <= elapsed <= FrameTime( thrustEndFrame )
float StabReachAt( const Def &d, float elapsed, float fps );		// stabMinReach before the thrust, linear to stabReach at full extension, stabReach after
float StabProgressAt( const Def &d, float elapsed, float fps );		// stabMinProgress at the thrust start, linear to 1 at full extension, 1 after
float BladeTimeFor( const Def &d, float dist, float fps );			// the elapsed time at which StabReachAt reaches dist (dist <= stabMinReach: the thrust start; dist >= stabReach: full extension)
int StabDamage( const Def &d, float dist, float progress );			// dist beyond stabReach (or NaN) -> 0; else max( 1, round( stabMaxDamage * clamp( progress, 0, 1 )))
// The seconds a switch must wait (0 = switch now): Idle -> the slash lock (kSlashSwitchLock: slashAnimLeft or slashCycleLeft), Hold -> 0,
// Windup / Reverse / Thrust -> phaseLeft (P15as.2). Negative inputs count as 0.
float BusyLeft( State s, float phaseLeft, float slashAnimLeft, float slashCycleLeft, SwitchLock lock );
int PackNet( State s, bool deferred, bool attack2Latched );	// iuser3: bits 0-2 state, bit 3 deferred, bit 4 latch
State NetState( int raw );					// an out-of-range state reads as Idle
bool NetDeferred( int raw );
bool NetLatched( int raw );
const char *StateName( State s );			// "idle" "windup" "hold" "reverse" "thrust"; "" out of range
const char *ActionName( Action a );			// "none" "slash" "start-windup" "enter-hold" "start-reverse" "start-thrust" "back-to-idle"; "" out of range
const char *SlashResultName( SlashResult r );		// "miss" "wall" "flesh"; "" out of range
}
