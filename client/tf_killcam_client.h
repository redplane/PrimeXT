/*
tf_killcam_client.h - Tactical Force P15ca.14: the killcam (client side)
The server streams a recorded window (TFKillcam message, game_shared/tf_killcam.h); this module keeps it, plays it through the killer's eyes (view, view model, puppets of
the players the killer saw, shot sounds and flashes) and draws the banner. It is active between the server's Play and Stop messages.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

struct ref_params_s;
struct cl_entity_s;
struct tempent_s;

namespace tf_killcam_client
{
void Init( void );					// HOOK the TFKillcam message
void Reset( void );					// a new level / connection
void InvalidateModelHandles( void );	// P15cg.8: Mod_PrepareModelInstances: the replay entities (brush, grenade) forget their renderer instance handles
bool Active( void );					// playing now
bool HidesHud( void );
struct ReplayZoom { bool active; int fov; int weaponId; float speed2D; bool ducking, onGround; int attach; };	// P15cc.4
bool CurrentZoom( ReplayZoom &out );			// false when no replay plays; else the killer's recorded zoom at the replay time					// the normal HUD is replaced by the banner
bool KillerViewAmt( float t, int &amt );		// P15cg.3: the killer's view model amount at replay time t (0 not drawn .. 255 opaque); false = no killer sample
bool KillerViewAmtNow( int &amt );
bool KillerAttach( int &item );				// P15db.4: while a replay plays, the Scope item of the killer's gun now (tf_weapon_attach::ItemId as an int)			// P15cg.3: while a replay plays, the killer's view model amount now
void CalcRefdef( struct ref_params_s *pparams );	// the eye and the view model of the killer
void CreateEntities( void );				// HUD_CreateEntities: puppets and shot effects
bool SuppressEntity( int type, const struct cl_entity_s *ent );	// HUD_AddEntity: true = do not draw (the live players)
void DrawBanner( void );
void DrawNpcBars( void );				// P15cu.2 (H119): the HP bar over a replayed hostage the watcher's team led, drawn right before the banner
void MarkReplayTempEntity( struct tempent_s *pTemp );	// P15ca.18.3: a temp entity the replay itself made (its muzzle flash) stays drawn while the live ones are hidden
bool DropLiveEvent( void );				// P15ca.18.3: a live gunfire / impact event while a replay plays: true = drop it (counted)
bool MuteTempSound( void );				// P15ca.18.3: a live temp entity wants to play a sound (a shell bounce): true = mute it (counted)
bool MuteLive( void );					// P15ca.18.3: a replay is playing: no live temp entity sound, beam, particle, tracer or engine light
				// instead of the HUD
#ifdef TF_DEV_TESTS
void NotePuppetPassed( int type, const struct cl_entity_s *ent );	// test build, P15ce.3: HUD_AddEntity let this entity through; counts it when it is a replay puppet
bool DebugSmooth( void );	// test build: tf_dev_killcam_smooth 1 brings the old stair smoothing back
float DebugSampleZ( int slot );	// P15ca.18.1: the recorded origin z the puppet of this slot was given this frame
#endif
}
