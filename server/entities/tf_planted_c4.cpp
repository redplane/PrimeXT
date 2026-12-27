/*
tf_planted_c4.cpp - Tactical Force P15e: the planted bomb (see tf_planted_c4.h)
Values: [RGD] ReGameDLL_CS 1f16a7f2 ggrenade.cpp:1266-1332 (the toss, the box, the yaw), :1403-1596 (C4Think), :1023-1263 (defuse), :99-200 (Explode2).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_planted_c4.h"
#include "weapons.h"
#include "gamerules.h"
#include "gamerules/tf_mode.h"
#include "user_messages.h"
#include "tf_bomb.h"
#include "tf_kill_mark_server.h"
#include "tf_bomb_vis.h"
#include "tf_teams.h"
#include "weapons/c4.h"
#include "weapons/tf_ground_weapon.h"
#include "soundent.h"
#include "tf_hostage_server.h"
#include <math.h>

using namespace tf_bomb_rules;

LINK_ENTITY_TO_CLASS( tf_planted_c4, CPlantedC4 );

BEGIN_DATADESC( CPlantedC4 )
	DEFINE_FIELD( m_state, FIELD_INTEGER ),
	DEFINE_FIELD( m_iTimer, FIELD_INTEGER ),
	DEFINE_FIELD( m_flPlantTime, FIELD_TIME ),
	DEFINE_FIELD( m_flC4Blow, FIELD_TIME ),
	DEFINE_FIELD( m_flNextBeep, FIELD_TIME ),
	DEFINE_FIELD( m_flNextBlink, FIELD_TIME ),
	DEFINE_FIELD( m_flRemoveAt, FIELD_TIME ),
	DEFINE_FIELD( m_flBombDamage, FIELD_FLOAT ),
	DEFINE_FIELD( m_vecPlantOrigin, FIELD_POSITION_VECTOR ),
	DEFINE_FIELD( m_hPlanter, FIELD_EHANDLE ),
	DEFINE_FIELD( m_hSite, FIELD_EHANDLE ),
	DEFINE_FUNCTION( C4Think ),
END_DATADESC()

namespace
{
const char *kGlowSprite = "sprites/weapons/c4/glow_c4.spr";
const char *kExplodeSound = "weapons/c4/explode_c4.wav";
int g_sGlowSprite = 0;
}

CPlantedC4 *CPlantedC4::Plant( CBasePlayer *planter, CBaseEntity *site, const Vector &origin, float planterYaw )
{
	CBaseEntity *e = CBaseEntity::Create( "tf_planted_c4", origin, Vector( 0, planterYaw - 90.0f, 0 ), planter ? planter->edict() : nullptr );	// [RGD] yaw = planter yaw - 90
	if( !e )
		return nullptr;
	CPlantedC4 *bomb = static_cast<CPlantedC4 *>( e );
	bomb->m_hPlanter = planter;
	bomb->m_hSite = site;
	bomb->m_vecPlantOrigin = origin;

	char at[64];
	sprintf_s( at, sizeof( at ), "%.0f %.0f %.0f", origin.x, origin.y, origin.z );
	ALERT( at_console, "TFBOMB planted player=%d site=%d timer=%d at=%s\n", planter ? planter->entindex() : 0, site ? site->entindex() : 0, bomb->m_iTimer, at );
	tf_bomb::SendSound( tf_bomb::Plant, origin + Vector( 0, 0, 4 ), 1.0f, 1.0f, true );
	if( g_pGameRules )
		g_pGameRules->Mode()->OnBombPlanted( planter, site );
	tf_kill_mark_server::OnBombPlanted( planter );	// P15ca.6
	return bomb;
}

void CPlantedC4::Precache( void )
{
	PRECACHE_MODEL( C4_PLANTED_MODEL );
	g_sGlowSprite = PRECACHE_MODEL( kGlowSprite );
	PRECACHE_SOUND( kExplodeSound );
	PRECACHE_SOUND( "weapons/c4/plant_c4.wav" );
	PRECACHE_SOUND( "weapons/c4/disarm_c4.wav" );
	PRECACHE_SOUND( "weapons/c4/disarmed_c4.wav" );
	for( int w = 1; w <= kWaveCount; w++ )
		PRECACHE_SOUND( (char *)BeepWaveAt( WaveStart( w, 40 ), 40 ).sound );
}

void CPlantedC4::Spawn( void )
{
	Precache();
	SET_MODEL( ENT( pev ), C4_PLANTED_MODEL );
	UTIL_SetSize( pev, Vector( -3, -6, 0 ), Vector( 3, 6, 8 ));	// [RGD] ggrenade.cpp:1301
	pev->movetype = MOVETYPE_TOSS;
	pev->solid = SOLID_BBOX;
	pev->takedamage = DAMAGE_NO;
	pev->gravity = 1.0f;
	pev->iuser2 = tf_ground_weapon::MakeTag( WEAPON_C4 );	// P13p: the client lays the p_ model on the floor with the C4 ground row (design B1)

	m_state = Armed;
	m_iTimer = tf_bomb::C4Timer();
	m_flBombDamage = (float)tf_bomb::BombRadius();
	m_flPlantTime = gpGlobals->time;
	m_flC4Blow = m_flPlantTime + (float)m_iTimer;
	m_flNextBeep = m_flPlantTime + FirstBeepAt();
	m_flNextBlink = m_flPlantTime + kBlinkEvery;
	m_flRemoveAt = 0.0f;
	m_defuse = tf_bomb_rules::DefuseState();

	tf_bomb::SetPlanted( this );
	SetThink( &CPlantedC4::C4Think );
	pev->nextthink = gpGlobals->time + 0.1f;
}

float CPlantedC4::SecondsLeft( void ) const
{
	const float left = m_flC4Blow - gpGlobals->time;
	return left > 0.0f ? left : 0.0f;
}

CBasePlayer *CPlantedC4::Defuser( void )
{
	if( !m_defuse.active )
		return nullptr;
	CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( m_defuse.defuser );
	return ( p && p->IsPlayer()) ? p : nullptr;
}

void CPlantedC4::Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value )
{
	if( !pActivator || !pActivator->IsPlayer())
		return;
	CBasePlayer *p = (CBasePlayer *)pActivator;
	const float now = gpGlobals->time;
	const DefuseAction act = DefuseOnUse( m_defuse, p->entindex(), p->m_tfTeam == tf_teams::Team::SpecialForce, FBitSet( p->pev->flags, FL_ONGROUND ) != 0, IsArmed(), now );
	static float s_nextUseLog = 0.0f;
	if( act != DefuseAction::Extend && now >= s_nextUseLog )
	{
		s_nextUseLog = now + 1.0f;
		ALERT( at_aiconsole, "TFBOMB use player=%d team=%d act=%s\n", p->entindex(), (int)p->m_tfTeam, DefuseActionName( act ));
	}
	switch( act )
	{
	case DefuseAction::Start:
		tf_bomb::SendBar( p, (int)DefuseDuration());
		ClientPrint( p->pev, HUD_PRINTCENTER, "Defusing the bomb" );
		p->SetAnimation( PLAYER_ATTACK1 );
		tf_bomb::SendSound( tf_bomb::Disarm, pev->origin + Vector( 0, 0, 4 ), 1.0f, 1.0f, true );
		ALERT( at_console, "TFBOMB defuse start player=%d left=%.1f\n", p->entindex(), SecondsLeft());
		break;
	case DefuseAction::RefuseGround:
	{
		static float s_next = 0.0f;
		if( now >= s_next )
		{
			s_next = now + 1.0f;
			ClientPrint( p->pev, HUD_PRINTCENTER, "You must be on the ground to defuse the bomb" );
			ALERT( at_aiconsole, "TFBOMB defuse refused why=airborne player=%d\n", p->entindex());
		}
		break;
	}
	default:
		break;	// Extend, IgnoreOther, RefuseTeam (a Rebel), RefuseNotArmed: nothing
	}
}

void CPlantedC4::ReleaseDefuser( const char *why )
{
	CBasePlayer *d = (CBasePlayer *)UTIL_PlayerByIndex( m_defuse.defuser );	// the tick has already made the state inactive: look the index up directly
	if( d && d->IsPlayer())
		tf_bomb::SendBar( d, 0 );
	ALERT( at_console, "TFBOMB defuse cancel why=%s player=%d\n", why, m_defuse.defuser );
	m_defuse.active = false;
}

void CPlantedC4::FinishDefuse( void )
{
	CBasePlayer *d = (CBasePlayer *)UTIL_PlayerByIndex( m_defuse.defuser );
	m_state = Defused;
	m_flRemoveAt = gpGlobals->time + 30.0f;	// until the round cleanup of P15f; 30 s when it is absent
	if( d && d->IsPlayer())
	{
		tf_bomb::SendBar( d, 0 );
		d->AddPoints( kFrags, TRUE );	// [RGD] give_c4_frags style: +3 for the defuser
	}
	ALERT( at_console, "TFBOMB defused player=%d left=%.1f\n", m_defuse.defuser, SecondsLeft());
	tf_bomb::SendSound( tf_bomb::Disarmed, pev->origin + Vector( 0, 0, 4 ), 1.0f, 1.0f, true );
	if( g_pGameRules )
		g_pGameRules->Mode()->OnBombDefused( d );
	tf_kill_mark_server::OnBombDefused( d );	// P15ca.6
}

void CPlantedC4::Blink( void )
{
	// TE_GLOWSPRITE to the clients that may know the position (3.9) and were sent the entity (P13q): none of the others gets the point (design B4)
	const Vector at = pev->origin + Vector( 0, 0, 5 );
	int sentTo = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || !tf_bomb_vis::AllowsClient( p, tf_bomb_vis::Kind::Planted ) || !tf_bomb_vis::WasSent( i, gpGlobals->time ))
			continue;
		MESSAGE_BEGIN( MSG_ONE, SVC_TEMPENTITY, NULL, p->edict());
			WRITE_BYTE( TE_GLOWSPRITE );
			WRITE_COORD( at.x );
			WRITE_COORD( at.y );
			WRITE_COORD( at.z );
			WRITE_SHORT( g_sGlowSprite );
			WRITE_BYTE( 1 );	// life 0.1 s
			WRITE_BYTE( 3 );	// scale 0.3
			WRITE_BYTE( 255 );	// brightness
		MESSAGE_END();
		sentTo |= 1 << i;
	}
	ALERT( at_aiconsole, "TFBOMB blink sentToMask=0x%x\n", sentTo );
}

void CPlantedC4::ForceDetonateNow( void )
{
	m_flC4Blow = gpGlobals->time;
}

void CPlantedC4::C4Think( void )
{
	const float now = gpGlobals->time;
	pev->nextthink = now + 0.1f;

	if( m_state != Armed )
	{
		if( m_flRemoveAt > 0.0f && now >= m_flRemoveAt )
			UTIL_Remove( this );
		return;
	}

	// B7: a bomb that leaves the world is put back where it was planted and dropped to the floor (never removed)
	if( pev->origin.x < -8192 || pev->origin.x > 8192 || pev->origin.y < -8192 || pev->origin.y > 8192 || pev->origin.z < -8192 || pev->origin.z > 8192 || UTIL_PointContents( pev->origin ) == CONTENTS_SKY )
	{
		ALERT( at_console, "TFBOMB planted bomb left the world, put back at its plant origin\n" );
		UTIL_SetOrigin( this, m_vecPlantOrigin );
		pev->velocity = g_vecZero;
	}

	// defusing: the periodic check (died, airborne, Use released, the defuse that completes first wins)
	if( m_defuse.active )
	{
		CBasePlayer *d = Defuser();
		const DefuseAction act = DefuseTick( m_defuse, d && d->IsAlive(), d && FBitSet( d->pev->flags, FL_ONGROUND ), now, m_flC4Blow );
		switch( act )
		{
		case DefuseAction::Success:
			FinishDefuse();
			return;
		case DefuseAction::CancelReleased:
		case DefuseAction::CancelAirborne:
		case DefuseAction::CancelDied:
		case DefuseAction::CancelTime:
			ReleaseDefuser( DefuseActionName( act ));
			break;
		default:
			break;
		}
	}

	if( now >= m_flC4Blow )
	{
		Explode();
		return;
	}

	// B3: the beeps, a wave faster every interval; the sound goes only to the clients that may know the position (3.9)
	if( now >= m_flNextBeep )
	{
		const BeepWave b = BeepWaveAt( now - m_flPlantTime, m_iTimer );
		m_flNextBeep = now + kBeepEvery;
		tf_bomb::SendSound( b.wave - 1, pev->origin + Vector( 0, 0, 4 ), 1.0f, b.attenuation, false );
	}
	// B4: the blink
	if( now >= m_flNextBlink )
	{
		m_flNextBlink = now + kBlinkEvery;
		Blink();
	}
}

// [RGD] basemonster.cpp:553-559: every entity that takes damage within damage x 3.5 u and that the blast can "see" takes BlastDamageAt( distance ), linear falloff,
// straight through TakeDamage (no hit group multiplier: a blast is not a bullet), friendly fire ignored by the blast flag
void CPlantedC4::BlastDamage( const Vector &center, entvars_t *pevAttacker )
{
	const float radius = m_flBombDamage * kRadiusPerDamage;
	Vector src = center;
	const bool inWater = UTIL_PointContents( src ) == CONTENTS_WATER;
	src.z += 1.0f;	// in case the bomb lies on the ground
	CBaseEntity *e = nullptr;
	while(( e = UTIL_FindEntityInSphere( e, src, radius )) != nullptr )
	{
		if( e->pev->takedamage == DAMAGE_NO )
			continue;
		if( inWater && e->pev->waterlevel == 0 )	// a blast does not travel into or out of water (as every HL explosion)
			continue;
		if( !inWater && e->pev->waterlevel == 3 )
			continue;
		TraceResult tr;
		UTIL_TraceLine( src, e->BodyTarget( src ), dont_ignore_monsters, ENT( pev ), &tr );
		if( tr.flFraction != 1.0f && tr.pHit != e->edict())
			continue;	// a wall (or another body) is in between
		if( tr.fStartSolid )
		{
			tr.vecEndPos = src;
			tr.flFraction = 0.0f;
		}
		e->TakeDamage( pev, pevAttacker, BlastDamageAt(( src - tr.vecEndPos ).Length(), m_flBombDamage ), DMG_BLAST );
	}
}

void CPlantedC4::Explode( void )
{
	if( m_defuse.active )
		ReleaseDefuser( "time" );

	m_state = Exploded;
	m_flRemoveAt = gpGlobals->time + 3.0f;
	const Vector at = pev->origin + Vector( 0, 0, 8 );

	pev->solid = SOLID_NOT;
	pev->movetype = MOVETYPE_NONE;
	SetBits( pev->effects, EF_NODRAW );
	pev->takedamage = DAMAGE_NO;

	// the explosion is the stated exception of 3.9: every client sees and hears it
	MESSAGE_BEGIN( MSG_BROADCAST, SVC_TEMPENTITY );
		WRITE_BYTE( TE_EXPLOSION );
		WRITE_COORD( at.x );
		WRITE_COORD( at.y );
		WRITE_COORD( at.z );
		WRITE_SHORT( g_sModelIndexFireball );
		WRITE_BYTE( 100 );	// scale x 10
		WRITE_BYTE( 15 );	// frame rate
		WRITE_BYTE( TE_EXPLFLAG_NONE );
	MESSAGE_END();
	MESSAGE_BEGIN( MSG_BROADCAST, SVC_TEMPENTITY );
		WRITE_BYTE( TE_SMOKE );
		WRITE_COORD( at.x );
		WRITE_COORD( at.y );
		WRITE_COORD( at.z + 20.0f );
		WRITE_SHORT( g_sModelIndexSmoke );
		WRITE_BYTE( 100 );
		WRITE_BYTE( 6 );
	MESSAGE_END();
	EMIT_AMBIENT_SOUND( ENT( pev ), at, kExplodeSound, 1.0f, ATTN_NONE, 0, PITCH_NORM );	// MSG_ALL: heard everywhere
	UTIL_ScreenShake( at, 25.0f, 150.0f, 1.0f, 3000.0f, true );
	CSoundEnt::InsertSound( bits_SOUND_COMBAT, at, NORMAL_EXPLOSION_VOLUME, 3.0f );

	tf_hostage_server::NoteExplosion( at );	// P15cm.3 (H21)
	TraceResult tr;
	UTIL_TraceLine( pev->origin, pev->origin - Vector( 0, 0, 32 ), ignore_monsters, ENT( pev ), &tr );
	if( tr.flFraction != 1.0f )
		UTIL_TraceCustomDecal( &tr, "scorch", RANDOM_FLOAT( 0.0f, 360.0f ));

	// [RGD] RadiusDamage( damage = bombradius, radius = damage x 3.5 ), hits everyone: friendly fire is not applied (the blast flag)
	int before[33];
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		before[i] = ( p && p->IsPlayer() && p->IsAlive()) ? (int)p->pev->health : -1;
	}
	CBaseEntity *planter = m_hPlanter;
	entvars_t *pevAttacker = planter ? planter->pev : pev;
	pev->owner = nullptr;	// the owner cannot be hit by a trace of its own bomb
	tf_bomb::SetBlastInProgress( true );
	BlastDamage( at, pevAttacker );
	tf_bomb::SetBlastInProgress( false );
	int hurt = 0, killed = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || before[i] < 0 )
			continue;
		if( !p->IsAlive())
			killed++;
		else if( (int)p->pev->health < before[i] )
			hurt++;
		ALERT( at_console, "TFBOMB blast victim=%d team=%d dist=%.0f health=%d->%d%s\n", i, (int)p->m_tfTeam, ( p->pev->origin - at ).Length(), before[i], p->IsAlive() ? (int)p->pev->health : 0, p->IsAlive() ? "" : " dead" );
	}
	ALERT( at_console, "TFBOMB exploded damage=%.0f radius=%.0f hurt=%d killed=%d\n", m_flBombDamage, m_flBombDamage * kRadiusPerDamage, hurt, killed );

	if( CBaseEntity *site = m_hSite )
		site->Use( this, this, USE_TOGGLE, 0.0f );	// the site's target fires
	if( planter && planter->IsPlayer())
		( (CBasePlayer *)planter )->AddPoints( kFrags, TRUE );	// [RGD] give_c4_frags
	if( g_pGameRules )
		g_pGameRules->Mode()->OnBombExploded();
}
