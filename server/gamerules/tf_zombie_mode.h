/*
tf_zombie_mode.h - Tactical Force P15ci.1: the Zombie round mode (see tf_zombie_mode.cpp)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

class ITfGameMode;
class CBasePlayer;

namespace tf_zombie_mode
{
ITfGameMode *Create( void );
// P15ci.2: moves a player to a side (team 1 Zombie, 2 Human) in place: TeamInfo, ScoreInfo and the log line "TFTEAM change". False when no Zombie mode is active.
bool MoveToSide( CBasePlayer *pl, int team, const char *why );
// P15ci.3: decides the Live round now (an infection of the last human ends it in its own frame). False when no Zombie mode is active.
bool CheckRound( void );
bool LivePhase( void );	// P15ci.3: the mode is in its Live phase (not frozen, ended, voided or idle); false when no Zombie mode is active
}
