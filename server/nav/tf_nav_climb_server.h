/*
tf_nav_climb_server.h - Tactical Force P15ci.5d: the server side of the climb plans, the climb queue and the climb / trip learning of a map
The plans of the tight jump links of the graph (computed one lateral offset per frame by tf_nav::PlanBuilder against the hull traces of the world), one climber at a time
per link (the claims), and the learning store of the map (maps/<map>.tfclimb, multiplayer only: single-player never reads or writes it).
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"
#include "nav/tf_nav_climb.h"
#include "bot/tf_bot_learn.h"
#include "nav/tf_nav_search.h"

namespace tf_nav_climb
{
enum class PlanState : unsigned char { NotTight = 0, Pending, Valid, Invalid };
void RegisterCvars( void );			// GameDLLInit: test build only
void LevelInit( const char *map );		// loads maps/<map>.tfclimb in multiplayer (a damaged or foreign file is discarded), clears the plans and claims
void LevelShutdown( void );			// saves (multiplayer, when there is news)
void StartFrame( void );			// the play clock, the autosave, one planning step
bool Active( void );				// the learning is on (multiplayer; the test build's tf_dev_climblearn is not 0)
bool Decide( void );				// the decisions use the store (tf_dev_climblearn 1; the real game: always); 2 = record only
bool PlanOn( void );				// the planned take-off is on (the real game: always; the test build's tf_dev_bot_climb_plan)

bool TightLinkOf( int from, int to, float &rise );	// a jump link (of the graph) rising more than 30 u
PlanState State( int from, int to );
const tf_nav::ClimbPlan *Plan( int from, int to );		// null unless Valid
// the queue: true when this ent holds the link now (renewed every call); a false answer puts the ent in the queue
bool Claim( int from, int to, int ent, float now );
void Release( int from, int to, int ent, float now, float gapS = 0.5f );		// gapS: the link stays shut for the next climber this long (after a landing the climber must clear the far floor)
int Holder( int from, int to, float now );
int Waiting( int from, int to );
int Rank( int from, int to, int ent );		// the place of this ent in the queue of the link (0 = next; the holder and an ent not asking: 0)

tf_bot_learn::Store &Learn( void );
tf_bot_learn::LinkKey KeyOf( int from, int to );
tf_bot_learn::Key3 NodeKey( int node );
// the extra path cost of a tight link for a careful climber (B3): expected retries; the closed cost when the link is closed
float LinkCost( int from, int slot, float runSpeed );
bool Closed( int from, int to );
bool Save( void );
#ifdef TF_DEV_TESTS
void Reset( void );				// tf_dev_climblearn_reset: forget everything (and the file's content at the next save)
void Reload( void );				// re-read the file now
int PlansDone( void );
void Print( void );				// tf_dev_climblearn_info
void CommandPlan( int from, int to );		// tf_test_climb plan
bool KeyValid( void );
#endif
}
