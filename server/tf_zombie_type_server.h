/*
tf_zombie_type_server.h - Tactical Force P15cr.4: the type of the Zombie match on the server (cvars tf_zombie_type, tf_zombie_type_vote)
The host's setting `tf_zombie_type` (classic default, survivor, mix) and the end-of-match vote's one-shot `tf_zombie_type_vote` (written by the vote's ChangeLevel, P15cr.5, read and
cleared at the next map load). Every round of the match has a kind (NextRoundKind). See TACTICAL_FORCE.md "Survivor round (P15cr.4)".

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "tf_zombie_type.h"

namespace tf_zombie_type_server
{
constexpr const char *kHostCvar = "tf_zombie_type", *kVoteCvar = "tf_zombie_type_vote";
void RegisterCvars( void );	// server/game.cpp
// InstallGameRules, once per map load (after tf_zombie_server::BeginMap, before tf_handshake_server::Publish): the vote's value when valid (why=voted), else the host's (why=host, a bad
// text is Classic: why=bad-host); always clears tf_zombie_type_vote. Logs "TFZOMBIE type=<word> why=<host|voted|bad-host> match=<on|off>".
void BeginMap( bool zombieMatch );
tf_zombie_type::ZombieType MatchType( void );	// the type of this map; Classic outside a Zombie match
// the kind of the round that starts now: Classic / Survivor fixed, Mix rolls 50 / 50 every round; logs "TFZOMBIE round-kind round=<n> kind=<classic|survivor> type=<word>"
tf_zombie_type::RoundKind NextRoundKind( int round );
}
