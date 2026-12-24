/*
tf_bot_unstuck.h - Tactical Force (bot-stuck-crouch-jump): what a stuck bot tries before it gives the link up (engine-free)
The path follower reports a bot that moved less than 8 u in 1 s on a link. Before this task it jumped once and strafed, then avoided the link. A player who is stuck at a
corner tries the same moves in turn: a jump, a crouch-jump (jump, duck in the air: the feet rise 18 u more), a crouched walk (a low ceiling or a narrow gap).
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_bot
{
constexpr int kUnstuckSteps = 3;			// nudges tried on one stuck link before it is avoided and the route re-planned
constexpr float kUnstuckForget = 4.0f;		// s: a stuck this long after the last nudge is a new stuck (the ladder starts again)

struct UnstuckNudge
{
	bool jump;			// press jump once on the ground
	bool airDuck;		// hold duck while airborne (the crouch-jump)
	bool duck;			// hold duck for the whole nudge (the crouched walk)
	float strafe;		// +1 / -1 / 0: the side step during the nudge
	float seconds;		// how long the nudge lasts
};

// step 0..kUnstuckSteps-1; firstStrafe is the side (+1 or -1) of step 0. False past the last step: the link is given up.
bool UnstuckNudgeFor( int step, float firstStrafe, UnstuckNudge &out );
#ifdef TF_DEV_TESTS
void SetLegacyUnstuck( bool on );
bool LegacyUnstuck( void );			// evidence only (tf_test_botreroute legacy 1): one jump and strafe, then the link is given up, as before bot-stuck-crouch-jump
#endif
// the ladder position after a stuck report at time now, the previous nudge being at lastAt (step is the number of nudges already tried)
int UnstuckStepAfter( int step, float lastAt, float now );
}
