/*
tf_hostage_hp_server.h - Tactical Force P15cu.1 (H115 to H118): the server side of the hostage health bar (the TFHostHP message)
While a living player leads a hostage (control Led by a Rebel / Led by Special Force and the hostage follows), the health of that hostage is sent to the leader's team
(and to a human on no team: a pure spectator) and to nobody else; bots get nothing. Rules: game_shared/tf_hostage_hp.h. Multiplayer hostage rounds only.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_hostage_hp.h"

namespace tf_hostage_hp_server
{
void Reset( void );			// ServerActivate: every receiver cache invalid
void OnPutInServer( int index );	// a forced full send to this receiver
void OnDisconnect( int index );
void Frame( void );			// StartFrame: build, compare, send TFHostHP; logs TFHOSTHP
// the list a viewer on `team` (tf_teams::Team as int; 0 = no team = every led hostage) is owed now; returns n. Used by Frame, the kill cam (task 49) and the test stage
int BuildForTeam( int team, tf_hostage_hp::List &out );
int BuildFor( int receiver, tf_hostage_hp::List &out );	// the list this client is owed now (0 entries for a bot, single-player or a mode without teams)
#ifdef TF_DEV_TESTS
bool DevSent( int receiver, tf_hostage_hp::List &out, float *sentAt = nullptr );	// the last list sent to him (false: none yet)
int DevSends( int receiver );		// how many TFHostHP messages he got this map
#endif
}
