/*
tf_bomb.h - Tactical Force P15e: planting the C4, the bomb settings and the messages of the bomb (design 3.2, 3.6)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

class CBasePlayer;
class CBasePlayerWeapon;
class CBaseEntity;
class CPlantedC4;
class Vector;

namespace tf_bomb
{
// TFBombSnd sample ids (client table in client/hud_msg.cpp)
enum Snd { Beep1 = 0, Beep2, Beep3, Beep4, Beep5, Plant, Disarm, Disarmed, SndCount };
// TFBomb states
enum BombState { StateNone = 0, StatePlanted = 1, StateDefused = 2, StateExploded = 3 };

void RegisterCvars( void );		// mp_c4timer (+ the test commands)
int C4Timer( void );			// mp_c4timer clamped to 10..90 (default 45)
int BombRadius( void );			// the map's info_map_parameters bombradius (default 500)
void SetBombRadius( int key );
void ResetMap( void );			// the mode is created: radius back to the default, no planted bomb, no blast
CPlantedC4 *Planted( void );		// the planted bomb of this map, or null
void SetPlanted( CPlantedC4 *bomb );
bool BlastInProgress( void );		// the explosion is hurting players: friendly fire does not apply
void SetBlastInProgress( bool on );

// the plant (CS wpn_c4.cpp:106-320): called by the C4 on the click (the start) and every frame while arming
void PlantStep( CBasePlayer *pl, CBasePlayerWeapon *c4 );
void PlantAbort( CBasePlayer *pl, const char *why );	// no-op when not arming (holster, death, disconnect)
void PostThink( CBasePlayer *pl );			// validates the arming (dead, C4 not in hand)
bool InZone( CBasePlayer *pl, CBaseEntity **site );	// inside a func_bomb_target (touched in the last 0.25 s) or within 256 u of an info_bomb_target
bool IsFrozen( CBasePlayer *pl );			// arming or defusing: the top speed is 1 u/s

// messages
void SendBar( CBasePlayer *to, int seconds );				// TFBarTime
void SendState( CBasePlayer *to, int state );				// TFBomb to one client, or to everybody when `to` is null
void SendSound( int snd, const Vector &origin, float volume, float attenuation, bool reliable );	// TFBombSnd, only to the clients allowed by 3.9

#ifdef TF_DEV_TESTS
bool DevPlant( CBasePlayer *pl, const char *arg );	// tf_dev_bomb_plant [a|b|here]: an owner-less bomb at a site's centre or at the caller's feet; refused outside bomb defuse
#endif
}
