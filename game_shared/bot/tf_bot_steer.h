/*
tf_bot_steer.h - Tactical Force P15o: turn the view, turn a wanted direction into the move command, buttons from the navigation style (engine-free)
Portions ported from SyPB (CCNHsK-Dev), Project SyPB/SyPB_BOT/source/navigate.cpp (FacePosition, SetStrafeSpeed) and basecode.cpp (RunPlayerMovement) @4c364fb.
SyPB is GPL-3.0 (repository) with MIT notices (files): see licenses/NOTICE.txt.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_bot
{
// the user command button bits (the same numbers as in_buttons.h; the server checks them with static_assert)
enum : unsigned short { kBtnAttack = 1u << 0, kBtnJump = 1u << 1, kBtnDuck = 1u << 2, kBtnUse = 1u << 5, kBtnAttack2 = 1u << 11 };

float NormalizeAngle( float a );										// -180..180
float TurnToward( float current, float wanted, float rate, float dt );	// degrees, the shortest way, never overshoots, rate in deg/s
void MoveFromDirection( float viewYaw, float moveYaw, float speed, float &forward, float &side );	// HL: forward +, side + = right
// navStyle = tf_nav::MoveStyle value (0 Walk 1 Run 2 Crouch 3 Jump 4 Ladder 5 Swim 6 Drop 7 CrouchJump)
unsigned short ButtonsFor( int navStyle, bool onGround, bool attack, bool attack2, bool use, bool duck );
// P15cb.4: what the bots see of the navigation graph: Ready (loaded), Building (a mesh is being built), None
enum class NavStatus : unsigned char { Ready, Building, None };
NavStatus NavStatusFor( bool graphLoaded, bool building );
const char *NavStatusName( NavStatus s );									// "ready", "building", "none"; "" out of range
unsigned char Msec( float frametime );									// frametime in seconds -> 1..100
}
