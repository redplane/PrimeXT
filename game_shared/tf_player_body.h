/*
tf_player_body.h - Tactical Force P15ci.7: which player models the client may force a body on
The stock Half-Life client hack sets body 1 (the helmet) on a player model it draws. A Tactical Force player model (terror, sas, vip, zombie) uses its body for the server's
state (body 1 is the C4 pack, set by CBasePlayer::TF_UpdateCarrierBody and 0 otherwise), so the client must draw the body it was sent. Only the stock Half-Life player model
(models/player.mdl, whose body 1 is the helmet) keeps the hack. A zombie drawn with it wore a bomb backpack (body 1 of zombie.mdl) in the Zombie game play.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include <string.h>

namespace tf_player_body
{
inline bool ForcesHelmet( const char *modelName )
{
	return modelName && !strcmp( modelName, "models/player.mdl" );
}
}
