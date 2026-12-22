/*
tf_killcam_server.h - Tactical Force P15ca.14: the killcam (server side)
Every player is recorded at 30 Hz (6 s). When another player kills a human, the server builds the window (4.5 s before the kill, 0.5 s after) seen from the killer's
eyes, filtered to the players the killer could see (the P13q line test), streams it to the victim (TFKillcam message) and the client plays it. The kill that ends a round or
a match is replayed to every human (the final killcam) and the round restart and the end-of-match vote wait for it.
Design: plans/2026-12-14_2026-12-18/p15ca14-killcam/architecture-design.md. Pure rules: game_shared/tf_killcam.*.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_killcam.h"

class CBaseEntity;

class CBasePlayer;
class Vector;
struct entvars_s;
struct edict_s;

namespace tf_killcam_server
{
void RegisterCvars( void );				// tf_killcam (FCVAR_SERVER, "1")
void Reset( void );					// ServerActivate: a new level
void Frame( void );					// StartFrame: record every player, advance builds and streams
void OnSpawn( CBasePlayer *pl );			// clears the ring; ends a killcam of this player
void OnDisconnect( CBasePlayer *pl );
void OnShot( CBasePlayer *pl, int weaponId );		// a gun shot or a knife slash
void OnWeaponAnim( CBasePlayer *pl, int anim );		// the view model animation started now
void OnKilled( CBasePlayer *victim, entvars_s *pevAttacker, entvars_s *pevInflictor );
bool Holds( const CBasePlayer *pl );			// a killcam of this player is streaming or playing: PlayerDeathThink waits
bool InKillcam( const edict_s *host );			// AddToFullPack: no live player, item or bomb is sent to this client (P15cc.2: from the replay's play start, not from the death)
enum class PlayerNote : unsigned char { Sent, ShadowOnly, Culled };
void NotePlayer( const edict_s *host, const edict_s *ent, PlayerNote what );	// P15cc.2: AddToFullPack's decision for a player while this client waits for his replay (hold log, hold test)
bool Watching( const edict_s *host );			// P15ca.18.3: the replay is playing for this client (not streaming, not skipped)
int WatcherEdicts( edict_s **out, int cap );		// P15ca.18.3: the clients a replay is playing for; returns how many
void ClientOver( CBasePlayer *pl );			// P15ca.18.4: client command tf_killcam_over: the replay really ended on the client, the live game may return
void OnGrenadeThrown( CBaseEntity *grenade, int weaponId );	// P15cc.1: CPlayerGrenade::Throw: a new record, its first sample at the release point
void OnGrenadeEvent( CBaseEntity *grenade, tf_killcam::GrenadeEventKind kind );	// P15cc.1: a bounce sound played, or the blast (before the blast handler, so a kill finds it)
void OnBrushSound( const edict_s *ent, int chan, const char *sample, float vol, float attn, int flags );	// P15ca.18.4: a brush entity made a sound (EMIT_SOUND): kept for the replay
bool CameraOrigin( const edict_s *host, Vector &out );	// the replay eye at the server's playback time
void OnButtons( CBasePlayer *pl );			// skip on IN_JUMP pressed
void ClientReady( CBasePlayer *pl );			// client command tf_killcam_ready
void Stop( CBasePlayer *pl, const char *why );
float EndTime( const CBasePlayer *pl );			// 0 when none; the common end for a final-killcam viewer
void OnRoundEnd( int roundEndWhy, float now );		// CTeamRoundModeBase::EndRound, before the restart time is set
float FinalHoldUntil( void );				// round restart and vote hold; 0 = none
bool FreezesPlayers( void );				// alive players are frozen while a final killcam plays
bool IsFinalViewer( const CBasePlayer *pl );
#ifdef TF_DEV_TESTS
void RegisterDevCommands( void );			// tf_test_killcam, tf_dev_killcam_dump
#endif
}
