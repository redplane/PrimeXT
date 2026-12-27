/*
tf_npc_move.h - Tactical Force P15cm.3b: the link-style execution shared by every NPC type that takes non-walk links (server)
Moved out of CBaseNpcPlayer (P14r, P15cb.6) without a change of behaviour so that the hostage (CNpcHostage) and the zombie NPC run the same code: the stance (a duck for a crouch link,
standing again once the standing hull fits), the jump and the drop (the launch velocity, the takeoff wait at the ledge, the airborne steering, the landing and the route refill, the
three-launches stuck report, the hop onto a step of 18 to 46 u), the swim of the NPC types that swim, and the wall and body sliding walk (0, 25, 50 and 80 degrees to either side).
The functions work on a small Agent: what the movement needs of an NPC type (its speeds, its duck flags and the state fields it keeps). CNpcBase befriends the entry points (the follower,
the route refill and the stuck handler are protected there).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "extdll.h"
#include "nav/tf_nav_follow.h"

class CNpcBase;

namespace tf_npc_move
{
struct Agent
{
	CNpcBase *npc = nullptr;
	float runSpeed = 0.0f, walkSpeed = 0.0f;		// the type's speeds: the launch and the airborne steering
	float swimSpeed = 0.0f;					// > 0: the NPC swims in water at this speed; 0: it does not swim (ExecuteStyle then leaves the water to the stock walk)
	float stanceSpeed = 0.0f;				// the walking speed of the current stance (run, walk or crouch; the playback rate already divided out)
	const int *ducked = nullptr, *forceDuck = nullptr, *autoDuck = nullptr;	// the type's duck flags (null = false)
	bool ( *setDucked )( CNpcBase *npc, bool duck ) = nullptr;			// the type's duck: true = done
	int *air = nullptr, *launchNode = nullptr, *launches = nullptr;		// the type's state: airborne, the node of the last launch, the launches at it
	float *lastLaunch = nullptr;
	bool walkToLedge = false;				// P15cm.7c (H50): a drop link walks (straight) to the ledge first and steps off there; false (the zombie, the black ops): the launch is at the node, as before
	void ( *onLaunch )( CNpcBase *npc, const tf_nav::Steer &s, bool hop ) = nullptr;	// optional: called once per launch (a jump or a drop), for the type's own log line
};

// CBaseNpcPlayer::ExecuteStyle: true = the NPC was moved here (BaseClass::Move is skipped)
bool ExecuteStyle( Agent &a, const tf_nav::Steer &s, float interval );
// CBaseNpcPlayer::WalkToward: one think of walking toward a point, sliding along a wall or a body; true when it moved at least 1 u
bool WalkToward( Agent &a, const Vector &target, float interval );
void AirSteer( Agent &a, const Vector &target );
void Launch( Agent &a, const tf_nav::Steer &s );
}
