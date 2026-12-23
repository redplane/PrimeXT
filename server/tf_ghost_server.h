/*
tf_ghost_server.h - Tactical Force P15cf.2: the server side of the Ghost game play
Ghost is an overlay on the Default missions (bomb defuse, VIP, elimination): the Rebels are the ghosts. See TACTICAL_FORCE.md "Ghost game play (P15cf)".
*/
#pragma once

#include "tf_game_mode.h"

class CBasePlayer;

namespace tf_ghost_server
{
void BeginMap( const tf_game_mode::Resolution &res );	// InstallGameRules, once per map: remembers the resolution and logs TFGHOST
bool MatchOn( void );	// a Ghost match is running (multiplayer, tf_mode ghost, a de_ / cs_ / as_ map): the one question every Ghost rule asks
bool IsGhostTeam( const CBasePlayer *pl );	// MatchOn and the player is a Rebel
bool IsGhost( const CBasePlayer *pl );	// IsGhostTeam, alive and not an observer
const char *GameDescription( void );	// "Tactical Force - Ghost"
}

#ifdef TF_DEV_TESTS
void TF_Ghost_RegisterTest( void );	// server/tf_ghost_server.cpp: tf_test_ghostmatch
#endif
