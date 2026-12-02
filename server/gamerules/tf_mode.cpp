/*
tf_mode.cpp - Tactical Force P15b: game mode strategies (see tf_mode.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "user_messages.h"
#include "tf_mode.h"

cvar_t tf_mode_cvar = { "tf_mode", "", FCVAR_SERVER };	// "" = by map prefix; classic | de (see TACTICAL_FORCE.md "Game modes (P15b)")

void ITfGameMode::InitHUD( CBasePlayer *pl )
{
	// the client reads this to filter the radar bomb sites (and, from P15c, the scoreboard)
	MESSAGE_BEGIN( MSG_ONE, gmsgTFMode, NULL, pl->edict() );
		WRITE_BYTE( (int)Kind() );
	MESSAGE_END();
}

class CClassicMode : public ITfGameMode
{
public:
	tf_game_mode::Mode Kind() const override { return tf_game_mode::Mode::Classic; }
	const char *GetGameDescription() const override { return "Tactical Force"; }
};

// skeleton: P15c to P15f fill the hooks
class CBombDefuseMode : public ITfGameMode
{
public:
	tf_game_mode::Mode Kind() const override { return tf_game_mode::Mode::BombDefuse; }
	const char *GetGameDescription() const override { return "Tactical Force - Bomb Defuse"; }
	bool KeepsBombSites() const override { return true; }
};

namespace tf_mode
{
ITfGameMode *Create( tf_game_mode::Mode m )
{
	if( m == tf_game_mode::Mode::BombDefuse )
		return new CBombDefuseMode;
	return new CClassicMode;
}

void RegisterCvars( void )
{
	CVAR_REGISTER( &tf_mode_cvar );
}

const char *Setting( void )
{
	return tf_mode_cvar.string ? tf_mode_cvar.string : "";
}
}
