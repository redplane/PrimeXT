/*
tf_nav_takeoff.h - Tactical Force P15cb.6: when an agent on a jump link leaves the ground (engine-free)
A mesh node is an area centre, up to 384 u from the ledge a jump link climbs. Jumping at once would hop across the whole room, so an agent walks on
until it stands at the ledge: the standing hull is blocked 20 u ahead at step height and clear 20 u ahead at the height of the target, or it is
within 40 u of the target.
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_nav
{
constexpr float kTakeoffNear = 40.0f;		// u (horizontal): this close to the target an agent jumps whatever the probes say
constexpr float kTakeoffProbe = 20.0f;		// u ahead of the feet that the two hull probes look
// horizDist: horizontal distance from the feet to the link's target; wallAhead: the standing hull is blocked kTakeoffProbe ahead at step height (a ledge face);
// clearAbove: it is clear kTakeoffProbe ahead at the target's height (the top of the ledge is there to land on)
bool TakeoffNow( float horizDist, bool wallAhead, bool clearAbove );
// How far ahead of the feet the ledge face is looked for: the hull front (16 u) reaches the face after the run-up that the jump needs to be high enough
// (rise; a crouch-jump needs 18 u less from the legs: the duck lifts the feet). Real units at sv_gravity 800: 51 u for a 41 u ledge, 38 u for 48 u crouch-jumped.
float TakeoffProbeDistance( float rise, bool crouchJump, float gravity, float runSpeed );

// P15cg.1: the ledge a mesh or waypoint node lies behind is not always as high as the node's floor says (de_dust2_cz node 396: a mid-air waypoint over a 32 u lip).
// A bot looks for the real top of the ledge: the heights (hull bottom above the feet) at which the clear probe is repeated, nodeRise + 2 upward in kLedgeStep up to the jump reach.
constexpr float kJumpReachStand = 44.0f, kJumpReachCrouch = 62.0f, kLedgeStep = 4.0f, kLedgeLookMax = 72.0f;
// bot-stuck-crouch-jump: a waypoint (.pwf) jump link carries no crouch-jump flag (only the mesh generator sets one), but a ledge above what a standing jump clears
// (the apex is 45 u; kStandJumpMax keeps the 4 u margin of the mesh generator) needs the duck in the air (reach 62 u). de_dust2_cz has eight such links (44 to 51 u).
// rise: the target floor minus the start floor of the link.
constexpr float kStandJumpMax = 41.0f;
bool LinkNeedsCrouchJump( float rise );
#ifdef TF_DEV_TESTS
void SetLegacyJumpStyle( bool on );		// evidence only (tf_test_botreroute legacy 1): a waypoint jump link is a plain jump again, as before bot-stuck-crouch-jump
#endif
int LedgeHeights( float nodeRise, bool crouchJump, float *out, int maxOut );
// gap: the hull front to the ledge face (u); trueRise: the real ledge height. True when the agent should leave the ground now; a ledge above the reach is never jumped.
bool TakeoffAtLedge( float gap, float trueRise, bool crouchJump, float gravity, float runSpeed );
}
