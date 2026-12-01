/*
tf_npc_spawner.h - Tactical Force P14c: where and when NPCs appear (server)
For testing, NPCs spawn on the player spawn class the rules do not use (a replaceable INpcSpawnSource: a dedicated NPC spawn entity
can replace it later without touching the NPC). They spawn once, 1 s after the level is activated, only on maps that have waypoints.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "extdll.h"
#include "util.h"
#include "cbase.h"

class CNpcHuman;
class CNpcBase;

class INpcSpawnSource
{
public:
	virtual ~INpcSpawnSource() {}
	virtual int Collect( CBaseEntity **out, int max ) = 0;	// the spots (entities whose origin and angles mark a spawn), at most max
	virtual const char *Name( void ) const = 0;
};

namespace tf_npc_spawner
{
void RegisterCvars( void );		// GameDLLInit: tf_npc, tf_npc_test_count, tf_npc_test_respawn (both builds); test build adds tf_npc_debug and the commands
void LevelInit( void );			// ServerActivate: creates the spawner think entity (once per level)
void LevelShutdown( void );
bool Enabled( void );			// the tf_npc server setting
int DebugLevel( void );			// tf_npc_debug (0 outside the test build)
bool AttackEnabled( void );		// P14d: tf_npc_attack (test build; 0 = NPCs only patrol). Always true in the real game
int ForcedHead( void );			// P14j: tf_dev_npc_head (test build only): -1 random, 0.. forces the head
bool PatrolRun( void );			// P14d: tf_npc_patrol_run (test build only): patrol and investigate at the run speed, to watch the run animation
// P14f: mission settings (both builds)
unsigned int TestMission( void );	// tf_npc_test_mission: the mission bit mask of the NPCs the spawner creates (a number or names such as idle or hunt|patrol; 0 .. 7 and Idle 32, unknown bits dropped)
float CorpseTime( void );		// P14h: tf_npc_corpse_time, clamped 0 .. 3600 (0 = corpses stay): seconds from the end of the death animation to the removal
float DefendRadius( void );		// tf_npc_defend_radius, clamped 128 .. 4096: the default defend radius
float HuntAfter( void );		// tf_npc_hunt_after, clamped 0 .. 600: seconds without contact before a Patrol|Hunt NPC starts hunting
float SniperSight( void );		// tf_npc_sniper_sight, clamped 500 .. 8192: the sight range of a sniper weapon NPC
float RunRateMin( float rowValue );			// P14n: the type row value (a test build may override it with tf_npc_run_rate_min)
bool ForcedPitch( float &out );				// P14n test build: tf_npc_force_pitch set -> true and the pitch
bool CorpseGroundEnabled( void );			// P14o: always true in the real game; a test build may switch it off with tf_npc_corpse_ground 0
int ForcedDeathActivity( void );			// P14o test build: tf_npc_force_death (an ACT_ id) or 0
void NoteCorpse( const Vector &o );			// P14o: the last settled corpse origin, for tf_npc_camcorpse (test build)
bool ModelPresent( const char *model );		// P14r: the file exists in the game's file system (the P14c spawner check, shared with the player-model NPCs)
const char *FireLegsName( const char *rowValue );	// P14n: the type row value (a test build may override it with tf_npc_fire_legs; none -> nullptr)
// P14g: obstacle breaking (both builds)
bool BreakEnabled( void );		// tf_npc_break (default 1)
float BreakChance( void );		// tf_npc_break_chance, 0 .. 100 (default 30): the chance to shoot through a shortcut
float BreakMaxHealth( void );		// tf_npc_break_max_health, 1 .. 100000 (default 300)
float BreakGiveUp( void );		// tf_npc_break_giveup, 5 .. 120 s (default 15)
bool ShowMission( void );		// tf_npc_show_mission (test build only): draw defend areas and hunt lines
float ReactionScale( void );		// P14d: tf_npc_reaction, clamped to 0.25 .. 4 (both builds)
#ifdef TF_DEV_TESTS
void TrialFrame( void );		// P14g test build: advances tf_npc_break_trial (called every frame by tf_nav_world::StartFrame)
#endif
// create one NPC of the type at the spot (origin and angles); weaponCode forces the weapon (nullptr or "" = random). nullptr when refused.
// the same at a position (the feet). P14d overrides (before Spawn): team (-2 = the type row default, -1 = no team), accuracy range in percent (< 0 = default), reserve (-2 = default, -1 = unlimited)
CNpcHuman *SpawnAt( const char *typeCode, const Vector &feet, const Vector &angles, const char *weaponCode, int team = -2, float minAcc = -1.0f, float maxAcc = -1.0f, int reserve = -2, int mission = -1 );
// P14r: a player-model NPC ("zombie", or "devplayer" in the test build): the origin is the hull centre (feet + 36). weaponCode only for a type that holds a weapon (else refused). team -2 = the row default;
// mission -1 = the row default (the zombie hunts; tf_npc_test_mission stays the Black Ops setting). nullptr when refused (unknown code, tf_npc 0, a missing model).
CNpcBase *SpawnPlayerNpcAt( const char *code, const Vector &feet, const Vector &angles, const char *weaponCode, int team = -2, int mission = -1 );
// mission: -1 = tf_npc_test_mission, else the bit mask
CNpcHuman *SpawnOne( const char *typeCode, CBaseEntity *spot, const char *weaponCode );
}
