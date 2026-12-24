/*
tf_bot_zombie_server.h - Tactical Force P15ci.5: the server side of the human bots of a Zombie match: the groups and camp spots of the countdown (D5.4)
Built once per round, at the start of the countdown, from the living human bots; the per-bot state and the steps are CTfBot members (tf_bot_zombie_run.cpp, the pure rules
game_shared/bot/tf_bot_zombie.h). See TACTICAL_FORCE.md "Bots in a Zombie match (P15ci.5)".

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"

class CBasePlayer;

namespace tf_bot_zombie_server
{
constexpr int kMaxGroups = 16;
struct Group
{
	int id = -1, n = 0, members[4] = { 0, 0, 0, 0 }, node = -1;
	Vector spot = Vector( 0, 0, 0 );
	float score = 0.0f, pathU = 0.0f, lookYaw = 0.0f;
	const char *source = "none";	// "waypoint" (a zombie-mode camp node), "waypoint-camp" (a camp or sniper waypoint), "mesh" (a mesh cover or sniper spot), "none"
};
void LevelStart( void );		// a new map: nothing is kept
void Frame( void );		// every server frame (the bot manager, before the bots run): the round detection and the groups
int RoundSerial( void );		// +1 at the start of every countdown (0 before the first)
bool InCountdown( void );
bool CountdownOver( void );		// the countdown of this round has ended (the roles are rolled from now on)
int GroupCount( void );
const Group *GroupById( int id );
int GroupOf( int entIndex );		// -1 = none (no spot, or a bot that joined late)
int MemberSlot( int entIndex );		// 0..3 within its group, -1 none
Vector MemberPos( int entIndex );		// where this bot holds (the spot node floor, or a place abreast of it)
int MemberNode( int entIndex );		// the node this bot holds in the group's spot (-1 none)
int LivingMates( int group, int exceptEnt );	// living human members of the group other than exceptEnt
int GroupSize( int group );		// members at the build
void OnInfected( CBasePlayer *victim );	// tf_zombie_server::Infect: the victim bot (if it is one) counts one infected round
void Note( CBasePlayer *pl );		// test build: nothing; kept so the manager has one call
}
