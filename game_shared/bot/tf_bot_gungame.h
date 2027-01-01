/*
tf_bot_gungame.h - Tactical Force P15cz.4 (G18, D-GG6): bots in a Gun game match (engine-free)
The knife-stage rush: the target pick (the nearest reachable enemy by route) and the side strafe that closes in. The attack itself is task 85's tf_bot_melee.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_bot
{
constexpr float kRushRetargetS = 0.5f;		// s: the rush refreshes its target and hunt position this often
constexpr float kRushStrafeFarU = 300.0f;	// u: the strafe starts inside this distance
constexpr float kRushStrafeNearU = 60.0f;	// u: and stops inside this one (the swing range)
constexpr float kRushStrafePeriodS = 0.45f;	// s: the side alternates this often
constexpr float kRushRouteCap = 99999.0f;	// a route at or beyond this is unreachable

struct RushCand { int ent; float routeU; float straightU; bool reachable; };

// the nearest reachable enemy by route; none reachable: the nearest by straight line; ties by the lower ent; -1 for n == 0 or no candidate
// (a NaN route or distance is unreachable / never the nearest)
int PickRushTarget( const RushCand *c, int n );

// -1 / +1 inside ( kRushStrafeNearU, kRushStrafeFarU ], alternating every kRushStrafePeriodS with a per-bot phase (seed); 0 outside the band or for a NaN distance or time
float RushStrafe( float distU, float now, int seed );
}
