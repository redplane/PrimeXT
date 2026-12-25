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
#include "bot/tf_bot_zombie.h"
#include "bot/tf_bot_learn.h"
#include "nav/tf_nav_search.h"

class CBasePlayer;

namespace tf_bot_zombie_server
{
constexpr int kMaxGroups = 16;
struct Group
{
	int id = -1, n = 0, members[4] = { 0, 0, 0, 0 }, node = -1;
	Vector spot = Vector( 0, 0, 0 );
	float score = 0.0f, pathU = 0.0f, lookYaw = 0.0f;
	int fallbackNode = -1;		// P15ci.5d (C2): the high spot this group held before it moved up (-1 none)
	float upgradeAt = 0.0f;		// the next time the group looks at an upgrade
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
void NoteBadSpot( int node );		// P15ci.5b: a member could not plan to this node: not offered as a spot again on this map
float MemberCostU( int entIndex );	// P15ci.5b: the route of this bot to its place in the build (units; 0 none)
int MemberNode( int entIndex );		// the node this bot holds in the group's spot (-1 none)
int LivingMates( int group, int exceptEnt );	// living human members of the group other than exceptEnt
int GroupSize( int group );		// members at the build
// ---- P15ci.5c: high ground first, the quiet clock of a group ----
struct HighSpot { int node; float dropU, waysIn, score; };
int HighSpots( const HighSpot *&out );		// D1: the map's list of high-ground nodes (built on the first Build of a map, cleared by LevelStart; the best score first)
bool HighInfo( int node, float &dropU, float &waysIn );	// the drop and ways in of a listed node
void NoteZombieContact( int group, float time );	// D6: a member saw, heard or was hit by a zombie at `time` (group -1: ignored, the bot keeps its own clock)
float GroupQuietS( int group, float now );	// D6: now - the group's last contact (the countdown's end is the first); -1 for no such group
float CountdownEndedAt( void );		// D4: the time the countdown of this round ended (-1 before)
void OnInfected( CBasePlayer *victim );	// tf_zombie_server::Infect: the victim bot (if it is one) counts one infected round
void Note( CBasePlayer *pl );		// test build: nothing; kept so the manager has one call
// ---- P15ci.5d: learned trips, nearest first, the upgrade and the give-up ----
tf_bot_learn::TripEstimate EstimatePath( const tf_nav::Path &p, float runSpeed, tf_bot_learn::Phase ph, const tf_bot_learn::TripKey &key );		// B3: the route's tight links and the trip's own record
float TripAvailS( bool live, float sinceCountdownEndS );		// C1, C2: countdown left + the late walk; after the countdown the rest of the late walk
bool SlotTrip( int entIndex, tf_bot_learn::TripKey &key, float &t80, float &p );		// the trip this bot sets out on at the build (false: none)
int MemberRev( int entIndex );		// P15ci.5d: raised when the group moved up (the member takes the new place)
bool BadSpot( int node );		// a spot dropped for the map (P15ci.5b; P15ci.5d: only when no route leads to it)
int GroupFallback( int group );		// C2: the group's previous high spot (-1 none)
bool SpotFree( int node, int exceptGroup );		// C2: no other group holds this high spot or is within the spot separation of it
void NoteTripEnd( int entIndex, tf_bot_learn::TripResult r );		// B5: the bot's trip ends (OnInfected)
void UpgradeFrame( float now );		// C2: twice a second, the groups that hold a lower high spot look at the best free one

// ---- P15ci.6: the team of the zombie bots (tf_bot_zombie_team.cpp): the phase, the swarm's target group and gather point ----
struct Swarm
{
	bool active = false;		// a target group is chosen
	bool go = false;		// the rush is on (3 at the gather point, or 10 s since the first arrived, or no gather point)
	bool haveGather = false, tallied = false;
	int cycle = 0, nTarget = 0, target[4] = { 0, 0, 0, 0 }, gatherNode = -1, atGather = 0;
	Vector centre = Vector( 0, 0, 0 ), gatherPos = Vector( 0, 0, 0 );
	float goAt = 0.0f, firstArrivedAt = -1.0f;
	const char *goWhy = "none";
};
void TeamFrame( void );		// the bot manager, every server frame (before the bots run): the counts, the phase, the swarm
void TeamLevelStart( void );
tf_bot::ZombiePhase TeamPhase( void );		// recomputed twice a second (D6.1: the hysteresis of ZombiePhaseFor)
int ZombiesAlive( void );
int LivingPlayers( void );
const Swarm &SwarmNow( void );
bool ComponentReaches( int fromComp, int toComp );		// a path leads from the first strongly connected part to the second (a drop out of a spawn leads one way); an unknown part (-1) reaches everything
bool HumanApproachable( int entIndex, int fromComp );		// P15cj: a zombie in part fromComp can walk to a node near the human (his own part, or the part of a node within 22 m): the zombies climb or wait below him, they never leave him
int ComponentOf( int entIndex );		// the strongly connected part of the graph a living human stands in (-1 unknown): a zombie never chases a human it has no path to
bool SeenByHumans( int node );		// the node's floor (at chest height) is in a living human's view within 60 m (a 1.5 s cache per node): the stalk and the gather avoid it
#ifdef TF_DEV_TESTS
void TestSetPhase( int forced );		// -1 the rules, 0 surprise, 1 swarm (the live scenes)
#endif
}
