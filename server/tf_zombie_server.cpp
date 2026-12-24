/*
tf_zombie_server.cpp - Tactical Force P15ci.1: the server side of the Zombie game play (see tf_zombie_server.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules.h"
#include "tf_zombie_server.h"
#include "tf_zombie_rules.h"
#include "tf_zombie_mode.h"
#include "tf_ghost_server.h"
#include "tf_ghost_rules.h"
#include "tf_vip_server.h"
#include "tf_eye_server.h"
#include "tf_loadout_server.h"
#include "tf_mode.h"
#include "weapons/tf_speed.h"
#include "weapons/tf_weapon_registry.h"
#include "user_messages.h"
#include <string.h>
#include <stdio.h>
#include <math.h>

namespace tf_zombie_server
{
namespace
{
bool g_matchOn = false;
bool g_modelOk = false, g_handOk = false, g_handSoundsOk = false, g_hurtSoundsOk = false, g_regainOk = false;
constexpr int kMaxP = 33;
tf_zombie_rules::HealClock g_heal[kMaxP];
tf_ghost_rules::StillTrack g_still[kMaxP];
int g_prevHealth[kMaxP];
float g_lastHurt[kMaxP];
int g_sentHealth[kMaxP];
float g_sentAt[kMaxP];
char g_modelPath[96] = "";
#ifdef TF_DEV_TESTS
int g_healCount[kMaxP];
float g_firstHealAt[kMaxP];
#endif

bool FileExists( const char *path )
{
	return g_engfuncs.pfnGetFileSize( (char *)path ) > 0;
}

// the horizontal speed relative to the ground he stands on (a lift under his feet is not his movement)
float RelSpeed2D( const CBasePlayer *pl )
{
	Vector v = pl->pev->velocity;
	const edict_t *g = pl->pev->groundentity;
	if(( pl->pev->flags & FL_ONGROUND ) && g && !g->free && g != INDEXENT( 0 ))
		v = v - g->v.velocity;
	return sqrtf( v.x * v.x + v.y * v.y );
}

CBasePlayer *PlayerAt( int i )
{
	CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
	return ( p && p->IsPlayer()) ? p : nullptr;
}

bool Living( const CBasePlayer *pl )
{
	CBasePlayer *p = const_cast<CBasePlayer *>( pl );
	return p->IsAlive() && !( p->m_afPhysicsFlags & PFLAG_OBSERVER );
}
}

void BeginMap( const tf_game_mode::Resolution &res )
{
	g_matchOn = res.mode == tf_game_mode::Mode::Zombie;
	g_modelOk = g_handOk = g_handSoundsOk = g_hurtSoundsOk = g_regainOk = false;
	for( int i = 0; i < kMaxP; i++ )
	{
		g_heal[i] = tf_zombie_rules::HealClock();
		g_still[i] = tf_ghost_rules::StillTrack();
#ifdef TF_DEV_TESTS
		g_healCount[i] = 0;
		g_firstHealAt[i] = -1.0f;
#endif
		g_prevHealth[i] = 0;
		g_lastHurt[i] = -1.0f;
		g_sentHealth[i] = -2;
		g_sentAt[i] = -1.0f;
	}
	const char *map = STRING( gpGlobals->mapname );
	ALERT( at_console, "TFZOMBIE match=%s map=%s\n", g_matchOn ? "on" : "off", map );
}

bool MatchOn( void )
{
	return g_matchOn;
}

bool IsHuman( const CBasePlayer *pl )
{
	return g_matchOn && pl && (int)pl->m_tfTeam == tf_zombie_rules::kHumanTeam;
}

bool IsZombie( const CBasePlayer *pl )
{
	return g_matchOn && pl && (int)pl->m_tfTeam == tf_zombie_rules::kZombieTeam;
}

tf_teams::Team LookTeam( const CBasePlayer *pl )
{
	return ( g_matchOn && pl ) ? pl->m_tfLookTeam : tf_teams::Team::Unassigned;
}

const char *GameDescription( void )
{
	return "Tactical Force - Zombie";
}

bool ApplyLoadout( CBasePlayer *pl, tf_loadout_choice::Loadout &l )
{
	if( !pl || !g_matchOn )
		return false;
	if( IsZombie( pl ))	// P15ci.2 (D2.8): a zombie's loadout is his hand only
	{
		int cleared = 0;
		for( int s = 0; s < tf_loadout_choice::kSlotCount; s++ )
			if( s != (int)tf_loadout_choice::Slot::Melee && l.slot[s] )
			{
				l.slot[s] = nullptr;
				cleared++;
			}
		return cleared > 0;
	}
	const tf_loadout_choice::Choice *shield = l.slot[(int)tf_loadout_choice::Slot::Primary];
	if( tf_zombie_rules::FilterHumanLoadout( l ) == 0 )
		return false;
	ALERT( at_console, "TFZOMBIE equip player=%d removed=%s\n", pl->entindex(), shield ? shield->classname : "" );
	return true;
}

// ---- P15ci.2 ----
const tf_zombie_class::Def *ClassOf( const CBasePlayer *pl )
{
	if( !IsZombie( pl ))
		return nullptr;
	const tf_zombie_class::Def *d = tf_zombie_class::Find( (tf_zombie_class::ClassId)pl->m_tfZombieClass );
	return d ? d : tf_zombie_class::Find( tf_zombie_class::ClassId::Classic );	// a zombie with no class row yet is a Classic
}

bool PlayerModelInstalled( void )
{
	return g_modelOk;
}

const char *PlayerModelPath( void )
{
	const tf_zombie_class::Def *d = tf_zombie_class::Find( tf_zombie_class::ClassId::Classic );
	snprintf( g_modelPath, sizeof( g_modelPath ), "models/player/%s/%s.mdl", d->modelKey, d->modelKey );
	return g_modelPath;
}

void Precache( void )
{
	if( !g_matchOn )
		return;
	int n = 0;
	const tf_zombie_class::Def *table = tf_zombie_class::Table( n );
	const char *modelPath = PlayerModelPath();
	if( FileExists( modelPath ))
	{
		tf_eye_server::PrecachePlayerModel( modelPath );
		g_modelOk = true;
	}
	else
		ALERT( at_console, "TFZOMBIE warning: player model %s is missing (the zombie keeps the look model)\n", modelPath );
	g_handOk = g_handSoundsOk = g_hurtSoundsOk = g_regainOk = true;
	for( int i = 0; i < n; i++ )
	{
		const tf_zombie_class::Def &d = table[i];
		if( FileExists( d.handModel ))
			PRECACHE_MODEL( (char *)d.handModel );
		else
		{
			g_handOk = false;
			ALERT( at_console, "TFZOMBIE warning: hand model %s is missing (the zombie hand is the knife's own v_ model)\n", d.handModel );
		}
		char path[128];
		bool hand = true, hurt = true, regain = true;
		const char *handSounds[] = { d.handSlash[0], d.handSlash[1], d.handHit[0], d.handHit[1], d.handHit[2], d.handHit[3], d.handWall, d.handStab, d.handDeploy };
		for( const char *snd : handSounds )
		{
			snprintf( path, sizeof( path ), "sound/%s", snd );
			if( FileExists( path )) PRECACHE_SOUND( (char *)snd ); else hand = false;
		}
		for( int k = 0; k < 5; k++ )
		{
			snprintf( path, sizeof( path ), "sound/%s", d.pain[k] );
			if( FileExists( path )) PRECACHE_SOUND( (char *)d.pain[k] ); else hurt = false;
			snprintf( path, sizeof( path ), "sound/%s", d.death[k] );
			if( FileExists( path )) PRECACHE_SOUND( (char *)d.death[k] ); else hurt = false;
		}
		snprintf( path, sizeof( path ), "sound/%s", d.regainSound );
		if( FileExists( path )) PRECACHE_SOUND( (char *)d.regainSound ); else regain = false;
		g_handSoundsOk = g_handSoundsOk && hand;
		g_hurtSoundsOk = g_hurtSoundsOk && hurt;
		g_regainOk = g_regainOk && regain;
		if( !hand || !hurt || !regain )
			ALERT( at_console, "TFZOMBIE warning: class %s sounds missing (hand=%d pain-death=%d regain=%d): the stock sounds play\n", d.code, hand ? 1 : 0, hurt ? 1 : 0, regain ? 1 : 0 );
	}
	ALERT( at_console, "TFZOMBIE precache model=%d hand=%d handsounds=%d painsounds=%d regain=%d\n", g_modelOk ? 1 : 0, g_handOk ? 1 : 0, g_handSoundsOk ? 1 : 0, g_hurtSoundsOk ? 1 : 0, g_regainOk ? 1 : 0 );
}

void SyncPhysKey( CBasePlayer *pl )
{
	if( !pl || !pl->edict())
		return;
	const tf_zombie_class::Def *d = ClassOf( pl );
	const char *want = ( d && Living( pl )) ? d->physKey : "0";
	char *info = (char *)g_engfuncs.pfnGetPhysicsInfoString( pl->edict());
	const char *have = info ? g_engfuncs.pfnInfoKeyValue( info, tf_speed::kZombiePhysKey ) : "";
	if( have && !strcmp( have, want ))
		return;
	if( want[0] == '0' && ( !have || !have[0] ))	// never set: reads as "0" already
		return;
	g_engfuncs.pfnSetPhysicsKeyValue( pl->edict(), tf_speed::kZombiePhysKey, want );
	if( g_matchOn )
		ALERT( at_console, "TFZOMBIE speedkey player=%d value=%s\n", pl->entindex(), want );
}

float SpeedFactor( const CBasePlayer *pl )
{
	const tf_zombie_class::Def *d = ClassOf( pl );
	if( !d || !Living( pl ))
		return 1.0f;
	return d->runSpeed / tf_speed::kBaseMaxSpeed;
}

namespace
{
void SetLookModel( CBasePlayer *pl )
{
	SET_MODEL( ENT( pl->pev ), TF_PlayerModelPath( pl ));
	pl->m_iTfModelIndex = pl->pev->modelindex;
	TF_ForcePlayerModelKey( pl );
	if( FBitSet( pl->pev->flags, FL_DUCKING ))	// a model change may reset the box: keep the stance's hull
		UTIL_SetSize( pl->pev, VEC_DUCK_HULL_MIN, VEC_DUCK_HULL_MAX );
	else
		UTIL_SetSize( pl->pev, VEC_HULL_MIN, VEC_HULL_MAX );
}
}

bool Zombify( CBasePlayer *pl, tf_zombie_class::ClassId c, int startHealth, const char *why )
{
	const tf_zombie_class::Def *d = tf_zombie_class::Find( c );
	if( !g_matchOn || !pl || !d || !Living( pl ) || pl->m_tfTeam == tf_teams::Team::Unassigned )
		return false;
	// nothing in hand any more: the reload, the zoom and a pulled pin end with the weapon (RemoveAllItems holsters it first); no weaponbox is dropped (Z15)
	pl->RemoveAllItems( FALSE );
	if( pl->pev->fov != 0.0f || pl->m_iFOV != 0 )
	{
		pl->pev->fov = pl->m_iFOV = pl->m_iClientFOV = 0;
		MESSAGE_BEGIN( MSG_ONE, gmsgSetFOV, NULL, pl->pev );
			WRITE_BYTE( 0 );
		MESSAGE_END();
	}
	tf_loadout_server::ApplyArmour( pl, tf_loadout_choice::ArmorKind::None );
	pl->pev->armorvalue = 0;
	if( !tf_zombie_mode::MoveToSide( pl, tf_zombie_rules::kZombieTeam, why ))
		return false;
	pl->m_tfZombieClass = (int)c;
	SyncPhysKey( pl );	// the hand model and the speed read the key: it is set before the knife is drawn
	SetLookModel( pl );
	const int hp = tf_zombie_rules::ClampHealth( startHealth );
	pl->pev->max_health = pl->pev->health = (float)hp;
	{
		tf_vip_server::GrantScope grant;	// the knife is the zombie's hand: given by the mode, not by a pick-up
		pl->GiveNamedItem( "weapon_knife" );
	}
	pl->SelectItem( "weapon_knife", tf_weapon_switch::How::Instant );
	const int i = pl->entindex();
	if( i > 0 && i < kMaxP )
	{
		g_heal[i] = tf_zombie_rules::HealClock();
		g_still[i] = tf_ghost_rules::StillTrack();
		g_prevHealth[i] = hp;
		g_lastHurt[i] = -1.0f;
	}
	ALERT( at_console, "TFZOMBIE zombify player=%d class=%s health=%d why=%s\n", pl->entindex(), d->code, hp, why ? why : "" );
	SendState( pl, true );
	return true;
}

void Humanize( CBasePlayer *pl, const char *why )
{
	if( !g_matchOn || !pl )
		return;
	const bool wasZombie = IsZombie( pl );
	pl->m_tfZombieClass = -1;
	if( (int)pl->m_tfTeam != tf_zombie_rules::kHumanTeam )
		tf_zombie_mode::MoveToSide( pl, tf_zombie_rules::kHumanTeam, why );
	SyncPhysKey( pl );
	if( wasZombie )
	{
		if( Living( pl ))
			SetLookModel( pl );	// a living zombie turned back in place; a dead one gets the model at the respawn
		ALERT( at_console, "TFZOMBIE humanize player=%d reason=%s\n", pl->entindex(), why ? why : "" );
	}
	SendState( pl, true );
}

tf_melee::Def HandDef( const CBasePlayer *pl, const tf_melee::Def &d )
{
	const tf_zombie_class::Def *z = g_handSoundsOk ? ClassOf( pl ) : nullptr;
	if( !z )
		return d;
	tf_melee::Def o = d;
	o.slashSound[0] = z->handSlash[0];
	o.slashSound[1] = z->handSlash[1];
	for( int i = 0; i < 4; i++ )
		o.hitSound[i] = z->handHit[i];
	o.wallSound = z->handWall;
	o.stabSound = z->handStab;
	o.deploySound = z->handDeploy;
	return o;
}

bool PainSound( CBasePlayer *pl )
{
	const tf_zombie_class::Def *z = g_hurtSoundsOk ? ClassOf( pl ) : nullptr;
	if( !z )
		return false;
	EMIT_SOUND( ENT( pl->pev ), CHAN_VOICE, z->pain[RANDOM_LONG( 0, 4 )], 1.0f, ATTN_NORM );
	return true;
}

bool DeathSound( CBasePlayer *pl )
{
	const tf_zombie_class::Def *z = g_hurtSoundsOk ? ClassOf( pl ) : nullptr;
	if( !z )
		return false;
	EMIT_SOUND( ENT( pl->pev ), CHAN_VOICE, z->death[RANDOM_LONG( 0, 4 )], 1.0f, ATTN_NORM );
	return true;
}

bool RefusesPickup( const CBasePlayer *pl, const char *what )
{
	if( !IsZombie( pl ))
		return false;
#ifdef TF_DEV_TESTS
	if( tf_ghost_server::DevGrantActive())
		return false;
#endif
	static float s_next = 0.0f;
	if( gpGlobals->time >= s_next || gpGlobals->time < s_next - 5.0f )
	{
		s_next = gpGlobals->time + 1.0f;
		ALERT( at_console, "TFZOMBIE pickup refused player=%d what=%s\n", const_cast<CBasePlayer *>( pl )->entindex(), what ? what : "" );
	}
	return true;
}

bool WeaponBanned( const CBasePlayer *pl, int weaponId )
{
	if( !IsZombie( pl ))
		return false;
#ifdef TF_DEV_TESTS
	if( tf_ghost_server::DevGrantActive())
		return false;
#endif
	const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindById( weaponId );
	return we && we->weaponClass != tf_weapon_registry::WeaponClass::Melee;
}

void SendState( CBasePlayer *pl, bool force )
{
	if( !pl || !pl->edict() || ( pl->pev->flags & FL_FAKECLIENT ))
		return;
	const int i = pl->entindex();
	if( i <= 0 || i >= kMaxP )
		return;
	const int health = ( IsZombie( pl ) && Living( pl )) ? (int)pl->pev->health : -1;
	const bool fresh = g_sentAt[i] >= 0.0f && gpGlobals->time >= g_sentAt[i];
	const bool stale = !fresh || gpGlobals->time - g_sentAt[i] > 3.0f;	// a client that joined later gets the state again within 3 s
	if( !force && !stale && ( health == g_sentHealth[i] || gpGlobals->time - g_sentAt[i] < 0.1f ))
		return;
	g_sentHealth[i] = health;
	g_sentAt[i] = gpGlobals->time;
	MESSAGE_BEGIN( MSG_ONE, gmsgTFZombie, NULL, pl->pev );
		WRITE_BYTE( 0 );	// kind: state
		WRITE_BYTE( 0 );	// phase (P15ci.3)
		WRITE_BYTE( 0 );	// countdown (P15ci.3)
		WRITE_SHORT( health );
		WRITE_BYTE( 0 );	// skill state (P15ci.4)
		WRITE_BYTE( 0 );	// skill tenths (P15ci.4)
	MESSAGE_END();
}

void Frame( void )
{
	if( !g_matchOn )
		return;
	// the server's sv_maxspeed would hold a 250 / 275 u/s zombie down (PM_CheckParamters takes the lower): raise it, once a second, only in a match
	static float s_nextCapCheck = 0.0f;
	if( gpGlobals->time >= s_nextCapCheck )
	{
		s_nextCapCheck = gpGlobals->time + 1.0f;
		const float cur = CVAR_GET_FLOAT( "sv_maxspeed" );
		const float raise = tf_zombie_rules::MaxSpeedCvarRaise( true, cur );
		if( raise > 0.0f )
		{
			CVAR_SET_FLOAT( "sv_maxspeed", raise );
			ALERT( at_console, "TFZOMBIE maxspeed raised from=%g to=%g\n", cur, raise );
		}
	}
	for( int i = 1; i < kMaxP && i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *pl = PlayerAt( i );
		if( !pl )
			continue;
		const tf_zombie_class::Def *d = ClassOf( pl );
		if( !d || !Living( pl ))
		{
			g_still[i] = tf_ghost_rules::StillTrack();
			g_heal[i] = tf_zombie_rules::HealClock();
			SendState( pl, false );
			continue;
		}
		const int hp = (int)pl->pev->health;
		if( hp < g_prevHealth[i] )
			g_lastHurt[i] = gpGlobals->time;	// hurt: the healing starts again
		const bool still = tf_ghost_rules::UpdateStill( g_still[i], RelSpeed2D( pl ), ( pl->pev->flags & FL_ONGROUND ) != 0, gpGlobals->time, -1.0f );
		const int add = tf_zombie_rules::HealStep( g_heal[i], gpGlobals->time, g_lastHurt[i], still, hp, (int)pl->pev->max_health, d->heal );
		if( add > 0 )
		{
			pl->pev->health = (float)tf_zombie_rules::ClampHealth( hp + add );
			if( g_regainOk )
				EMIT_SOUND( ENT( pl->pev ), CHAN_ITEM, d->regainSound, 1.0f, ATTN_NORM );
#ifdef TF_DEV_TESTS
			if( g_healCount[i]++ == 0 )
				g_firstHealAt[i] = gpGlobals->time;
#endif
			ALERT( at_console, "TFZOMBIE heal player=%d +%d health=%d\n", i, add, (int)pl->pev->health );
		}
		g_prevHealth[i] = (int)pl->pev->health;
		SendState( pl, false );
	}
}

#ifdef TF_DEV_TESTS
int DevHealCount( const CBasePlayer *pl )
{
	const int i = pl ? const_cast<CBasePlayer *>( pl )->entindex() : 0;
	return ( i > 0 && i < kMaxP ) ? g_healCount[i] : 0;
}

float DevFirstHealAt( const CBasePlayer *pl )
{
	const int i = pl ? const_cast<CBasePlayer *>( pl )->entindex() : 0;
	return ( i > 0 && i < kMaxP ) ? g_firstHealAt[i] : -1.0f;
}

void DevResetHeal( CBasePlayer *pl )
{
	const int i = pl ? pl->entindex() : 0;
	if( i <= 0 || i >= kMaxP )
		return;
	g_heal[i] = tf_zombie_rules::HealClock();
	g_still[i] = tf_ghost_rules::StillTrack();
	g_healCount[i] = 0;
	g_firstHealAt[i] = -1.0f;
	g_lastHurt[i] = -1.0f;
	g_prevHealth[i] = (int)pl->pev->health;
}
#endif
}
