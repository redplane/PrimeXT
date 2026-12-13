/*
tf_vip_server.h - Tactical Force P15ba.2 / P15ba.3: the server side of the VIP: his model (task 2), his fixed kit and the pickup guard (task 3)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

class CBasePlayer;

namespace tf_vip_server
{
constexpr const char *kModelKey = "vip";
constexpr const char *kModelPath = "models/player/vip/vip.mdl";

void NoteModel( bool installed );	// ClientPrecache: models/player/vip/vip.mdl was found and precached (resets the once-per-map missing log)
bool ModelInstalled( void );
void LogModelMissingOnce( void );	// "TFVIP model missing path=..." once per map when the model is not installed

// P15ba.3 (D2): strip everything, give the five kit items (grant scope), the Deagle's full reserve, 200 armour, the Deagle in hand; logs "TFVIP kit"
void EquipKit( CBasePlayer *pl, const char *why );

// P15ba.3 (D5): the VIP picks nothing up. True = refuse (the mode says no and no grant scope is open); logs "TFVIP pickup refused" once a second.
bool RefusesPickup( CBasePlayer *pl, const char *what );
// P15ba.3 (D6): the VIP drops nothing. True = refuse; logs "TFVIP drop refused" once a second.
bool RefusesDrop( CBasePlayer *pl, const char *what );
bool GrantActive( void );
// the server's own give (the kit) opens a grant scope: pickups of the VIP rule and the bot-shield rule let it through. Nested scopes allowed.
class GrantScope
{
public:
	GrantScope();
	~GrantScope();
};
}
