/*
tf_eye_server.h - Tactical Force P15z: the per-model eye heights on the server (computed once when a player model is precached; setting a model only looks them up)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "tf_eye_model.h"

class CBasePlayer;

namespace tf_eye_server
{
void ResetForMap( void );				// ClientPrecache start: model indices change per map
int PrecachePlayerModel( const char *path );		// PRECACHE_MODEL + Evaluate once per path per map + logs; returns the model index
const tf_eye_model::ModelResult *Lookup( int modelIndex );	// nullptr = not precached through PrecachePlayerModel
void ApplyToPlayer( CBasePlayer *pl, const char *why, bool setViewOfs );		// by pl->pev->modelindex
void ApplyForModelIndex( CBasePlayer *pl, int modelIndex, const char *why, bool setViewOfs );	// the body of ApplyToPlayer (the test uses a bad index)
#ifdef TF_DEV_TESTS
int ComputeCount( const char *path );			// Evaluate calls for this path on this map
int EntryCount( void );
const char *EntryPath( int i );
int EntryIndex( int i );
const tf_eye_model::ModelResult *EntryResult( int i );
void DevFrame( CBasePlayer *pl );			// tf_dev_eye_marker / tf_dev_eye_log, from CBasePlayer::PostThink
void RegisterDev( void );				// GameDLLInit: the tf_dev_eye_* cvars
float DevLogLevel( void );				// tf_dev_eye_log
#endif
}
