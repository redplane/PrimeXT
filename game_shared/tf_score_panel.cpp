/*
tf_score_panel.cpp - Tactical Force P15az.2: the top-centre score display rule (see tf_score_panel.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_score_panel.h"

namespace tf_score_panel
{
namespace
{
// tf_game_mode::Mode and tf_round_rules::Phase wire values, repeated so this file needs neither header
const int kClassic = 0, kBombDefuse = 1, kTeamDeathmatch = 2, kFreeForAll = 3, kElimination = 4, kVipAssassination = 5, kZombie = 6, kHostageRescue = 7;
const int kFreeze = 1, kLive = 2, kEnded = 3;
}

Panel PanelFor( int mode, int phase, bool multiplayer, bool intermission )
{
	( void )intermission;	// no intermission-hidden form is left: the team frames stay on the end screen (Ended)
	if( !multiplayer )
		return Panel::None;
	switch( mode )
	{
	case kClassic:
		return Panel::None;
	case kBombDefuse:
	case kVipAssassination:	// P15ba.1: the VIP rounds of as_ maps show the same frames
	case kHostageRescue:	// P15cm.1: the hostage rescue rounds of cs_ maps show the same frames
	case kElimination:	// P15az.7: the team rounds of fy_ / aim_ / cs_ show the same frames
	case kZombie:	// P15ci.1: the Zombie rounds show the same frames (Human / Zombie)
		return ( phase == kFreeze || phase == kLive || phase == kEnded ) ? Panel::Teams : Panel::None;
	case kTeamDeathmatch:
		return ( phase == kLive || phase == kEnded ) ? Panel::Teams : Panel::None;
	case kFreeForAll:
		return ( phase == kLive || phase == kEnded ) ? Panel::FreeForAll : Panel::None;
	default:
		return Panel::None;
	}
}

int MiddleNumber( int mode, int limitByte )
{
	if( mode != kBombDefuse && mode != kTeamDeathmatch && mode != kElimination && mode != kVipAssassination && mode != kZombie && mode != kHostageRescue )
		return 0;
	return limitByte > 0 ? limitByte : 0;
}
}
