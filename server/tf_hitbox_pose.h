/*
tf_hitbox_pose.h - Tactical Force P15ct.9: the player hit boxes follow the drawn pose.
The engine poses a player's hit boxes with its own bone code (no gait layer, the Half-Life 4-way blend, no torso twist, "now" instead of the time the shooter's client drew him, a hull cache that ignores
all of that). Server_GetBlendingInterface installs this blending function instead (no engine edit): for a living player it poses the model with the client's own rule (game_shared/tf_drawn_pose) from
the state the shooter's client had received (game_shared/tf_drawn_view) at the time it drew him; bots, NPC shots and single-player use the current state. The hook also writes the engine's bone
arrays, so every engine hull / bone / attachment request of a player is answered with that pose. See TACTICAL_FORCE.md "Hit boxes follow the drawn pose (P15ct.9)".

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

struct sv_blending_interface_s;
struct entity_state_s;
struct usercmd_s;
class CBasePlayer;
class CBaseEntity;
class matrix3x4;

namespace tf_hitbox_pose
{
// the engine calls Server_GetBlendingInterface once: save its function, install ours (both builds)
void Install( struct sv_blending_interface_s **pinterface, float ( *transform )[3][4], float ( *bones )[128][3][4] );
void MapStart( void );					// ServerActivate: forget the histories, r_studiocache 0, the TFHITBOX setup / model lines
void Frame( void );					// the top of StartFrame: the frame stamp the histories use
void ClientConnected( int slot );			// forget a slot's history
void NoteSent( int viewerSlot, int targetSlot, const struct entity_state_s &state );	// AddToFullPack: a player target was packed for a viewer
void BeginCommand( CBasePlayer *shooter, const struct usercmd_s *cmd );			// CmdStart
void EndCommand( CBasePlayer *shooter );						// CmdEnd

// the bone matrices (matrix3x4, `max` of them) of `pl` in the active context (what the hit test uses now), the bones written; 0 when the model cannot be posed
int PoseFor( CBasePlayer *pl, matrix3x4 *world, int max );
int PoseNow( CBasePlayer *pl, matrix3x4 *world, int max );	// always the current state
unsigned long long Key( CBasePlayer *pl );			// changes when the pose PoseFor would give changes (a cache key)

// the CS shield box (hit group 8) is the model's last hit box: 1 (the engine drops the last box when pev->gamestate is 1), else 0
int SkipLastBoxFor( CBasePlayer *pl );

// the box a shot scope widened for `pl` (origin +- his farthest drawn reach); false when none
bool Expanded( const CBasePlayer *pl, float absMin[3], float absMax[3] );

// around the pellet loop of a human's shot (and the knife line): the players whose drawn parts a segment can touch are widened, the others get a far pose
class ShotScope
{
public:
	ShotScope( CBaseEntity *shooter, const Vector *starts, const Vector *ends, int count, float margin = 0.0f );	// margin: extra radius (a hull trace is wider than a line)
	~ShotScope();
};

#ifdef TF_DEV_TESTS
void ForceEngine( bool on );	// the hook passes every request through to the stock engine function (the overlay's "old pose")
bool EngineMode( void );		// tf_dev_hitbox_pose engine
void Register( void );			// the cvars and tf_test_hitbox
struct Stats { int buildsNow, buildsRewind, memoHits, farPoses, scoped; double usTotal, usMax, hookMs; };
const Stats &GetStats( void );
void ResetStats( void );
bool ContextRewinds( int &shooter, double &clientReal, double &rootReal );	// the active context (tests)
int ContextId( void );
bool Installed( void );
double ContextClientGame( double *ageOut, double *snapGame );	// the client clock the rewind context rebuilds for (game time axis), -1 when no rewind
double TestRealNow( void );
void TestSetContext( int shooter, double clientReal, double rootReal );	// tf_test_hitbox: a synthetic rewind context
void TestClearContext( void );
int TestHistory( int shooter, int target, double clientReal, double *newestGame, int *sequence, float *frame );
#endif
}

#ifdef TF_DEV_TESTS
namespace tf_hitbox_debug { void ShotLog( CBasePlayer *shooter, const struct usercmd_s *cmd, unsigned int seed ); }	// server/tf_hitbox_debug.cpp
#endif
