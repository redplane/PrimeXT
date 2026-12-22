/*
tf_knockback_test.cpp - tf_test_knockback <client#> <all|bullet|melee|explosion|concussion|other|death> [bot] (Tactical Force P15cd.3)
Test build only. Each stage zeroes the victim's velocity, puts a probe entity 2 m in front of him and applies a known hit through the real
TakeDamage path (a bullet through TraceAttack + ApplyMultiDamage, as a gun does), then compares the velocity change with tf_knockback::PushSpeed and its
direction (away from the probe). Prints
  TFKNOCKTEST stage=<s> victim=<human|bot> rules=<single-player|multiplayer> pass=<0|1> <details>
The same stages run in single-player and multiplayer (no bots exist in single-player: the bot stages say so).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#ifdef TF_DEV_TESTS

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "gamerules.h"
#include "tf_knockback.h"
#include "tf_damage_bits.h"
#include "weapons/tf_ballistics.h"
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <stdarg.h>

namespace
{
const char *Rules( void ) { return g_pGameRules && g_pGameRules->IsMultiplayer() ? "multiplayer" : "single-player"; }
bool IsBot( CBasePlayer *p ) { return p && FBitSet( p->pev->flags, FL_FAKECLIENT ); }

CBasePlayer *FirstBot( void )
{
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && IsBot( p ))
			return p;
	}
	return nullptr;
}

int g_fails = 0, g_stages = 0;

void Line( const char *stage, CBasePlayer *v, bool ok, const char *fmt, ... )
{
	char buf[400];
	va_list a;
	va_start( a, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, a );
	va_end( a );
	g_stages++;
	if( !ok )
		g_fails++;
	ALERT( at_console, "TFKNOCKTEST stage=%s victim=%s rules=%s pass=%d %s\n", stage, IsBot( v ) ? "bot" : "human", Rules(), ok ? 1 : 0, buf );
}

CBaseEntity *World( void ) { return CBaseEntity::Instance( INDEXENT( 0 )); }

CBaseEntity *MakeProbe( const Vector &pos )
{
	CBaseEntity *p = CBaseEntity::Create( "info_target", pos, g_vecZero, nullptr );
	if( p )
	{
		p->pev->takedamage = DAMAGE_NO;
		p->pev->solid = SOLID_NOT;
		p->pev->movetype = MOVETYPE_NONE;
		p->pev->view_ofs = g_vecZero;
	}
	return p;
}

struct Result { Vector delta; float damage; bool died; };

// the hit: bullet through TraceAttack + ApplyMultiDamage (chest, group 2), everything else direct through TakeDamage; inflictor = the probe 2 m in front
Result Hit( CBasePlayer *v, int bits, float base, bool trace, float armour = 0.0f )
{
	Result r{};
	UTIL_MakeVectors( Vector( 0, v->pev->angles.y, 0 ));
	const Vector pos = v->pev->origin + gpGlobals->v_forward * ( 2.0f * tf_knockback::kInchesPerMeter );
	CBaseEntity *probe = MakeProbe( pos );
	if( !probe )
		return r;
	v->pev->health = 1000;
	v->pev->armorvalue = armour;
	v->SetAbsVelocity( g_vecZero );
	CBaseEntity *w = World();
	r.damage = base;
	if( trace )
	{
		TraceResult tr;
		memset( &tr, 0, sizeof( tr ));
		tr.flFraction = 0.5f;
		tr.iHitgroup = 2;
		tr.pHit = v->edict();
		tr.vecEndPos = v->pev->origin;
		ClearMultiDamage();
		v->TraceAttack( w->pev, base, Vector( 1, 0, 0 ), &tr, bits );
		r.damage = base * tf_ballistics::PlayerHitgroupMultiplier( tf_ballistics::EffectiveHitgroup( 2, false ));
		ApplyMultiDamage( probe->pev, w->pev );
	}
	else
		v->TakeDamage( probe->pev, w->pev, base, bits );
	r.delta = v->GetAbsVelocity();
	r.died = v->pev->deadflag != DEAD_NO;
	r.damage = 1000.0f - v->pev->health;	// what reached the player's health (after the armour and the hit group): the push follows it
	v->pev->health = 1000;
	UTIL_Remove( probe );
	return r;
}

Vector AwayFor( CBasePlayer *v )
{
	// the probe stands 2 m ahead of the victim's yaw; the push is away from it (and a little upward: the probe is lowered by 10 u)
	UTIL_MakeVectors( Vector( 0, v->pev->angles.y, 0 ));
	const Vector probe = v->pev->origin + gpGlobals->v_forward * ( 2.0f * tf_knockback::kInchesPerMeter );
	return ( v->Center() - ( probe - Vector( 0, 0, 10 ))).Normalize();
}

void KindStage( const char *name, CBasePlayer *v, tf_damage_kind::Kind kind, int bits, float base, bool trace, float armour = 0.0f )
{
	// the legacy force the game would have used (Half-Life DamageForce: 5 u/s per point for a player, cap 1000)
	const float hp0 = v->pev->health, ar0 = v->pev->armorvalue;
	Result r = Hit( v, bits, base, trace, armour );
	const float legacy = r.damage * 5.0f > 1000.0f ? 1000.0f : r.damage * 5.0f;
	const float want = tf_knockback::PushSpeed( kind, r.damage, legacy );
	const float got = r.delta.Length();
	const Vector away = AwayFor( v );
	const float dot = got > 0.01f ? DotProduct( r.delta * ( 1.0f / got ), away ) : 1.0f;
	const bool dirOk = want <= 0.01f || dot > 0.99f;
	const bool took = r.damage > 0.0f;	// a victim that takes no damage (dead, spectating, god mode, spawn protection) proves nothing
	const bool ok = took && fabsf( got - want ) <= 0.5f && dirOk;
	Line( name, v, ok, "kind %s damage %.0f -> push %.2f u/s (%.3f m/s), want %.2f, direction dot %.3f, legacy %.0f u/s", tf_damage_kind::Name( kind ), r.damage, got, got / tf_knockback::kInchesPerMeter, want, dot, legacy );
	v->pev->health = hp0 > 0 ? hp0 : 100;
	v->pev->armorvalue = ar0;
	v->SetAbsVelocity( g_vecZero );
}

void DeathStage( CBasePlayer *v )
{
	UTIL_MakeVectors( Vector( 0, v->pev->angles.y, 0 ));
	const Vector pos = v->pev->origin + gpGlobals->v_forward * ( 2.0f * tf_knockback::kInchesPerMeter );
	CBaseEntity *probe = MakeProbe( pos );
	if( !probe )
	{
		Line( "death", v, false, "no probe" );
		return;
	}
	v->pev->armorvalue = 0;
	v->pev->health = 5;
	v->SetAbsVelocity( g_vecZero );
	CBaseEntity *w = World();
	v->TakeDamage( probe->pev, w->pev, 30.0f, DMG_BULLET | DMG_NEVERGIB );
	const float vz = v->GetAbsVelocity().z;
	const float speed = v->GetAbsVelocity().Length();
	const float want = tf_knockback::PushSpeed( tf_damage_kind::Kind::Bullet, 30.0f, 150.0f );
	const bool dead = v->pev->deadflag != DEAD_NO;
	Line( "death", v, dead && !tf_knockback::kDeathToss && vz <= want + 0.5f && speed <= want + 0.5f, "killed by a 30 damage bullet: dead %d, body speed %.2f u/s (push %.2f), vertical %.2f u/s (the stock toss added 0 to 300 upward)", dead ? 1 : 0, speed, want, vz );
	UTIL_Remove( probe );
	v->pev->deadflag = DEAD_NO;
	v->pev->health = 100;
	v->Spawn();
}

void RunStage( const char *stage, CBasePlayer *v )
{
	using tf_damage_kind::Kind;
	const bool all = !strcmp( stage, "all" );
	auto is = [&]( const char *s ) { return all || !strcmp( stage, s ); };
	if( is( "bullet" ))
	{
		KindStage( "bullet-30", v, Kind::Bullet, DMG_BULLET, 30.0f, true );
		KindStage( "bullet-100", v, Kind::Bullet, DMG_BULLET, 100.0f, true );
		KindStage( "bullet-460", v, Kind::Bullet, DMG_BULLET, 460.0f, false );
		KindStage( "bullet-armoured", v, Kind::Bullet, DMG_BULLET, 40.0f, true, 100.0f );
	}
	if( is( "melee" ))
	{
		KindStage( "melee-slash", v, Kind::Melee, DMG_SLASH, 40.0f, false );
		KindStage( "melee-club", v, Kind::Melee, DMG_CLUB, 60.0f, false );
	}
	if( is( "explosion" ))
	{
		KindStage( "explosion-15", v, Kind::Explosion, DMG_BLAST, 15.0f, false );
		KindStage( "explosion-112", v, Kind::Explosion, DMG_BLAST | DMG_NEVERGIB, 112.0f, false );
		KindStage( "explosion-150", v, Kind::Explosion, DMG_BLAST, 150.0f, false );
	}
	if( is( "concussion" ))
		KindStage( "concussion-15", v, Kind::Concussion, DMG_CONCUSSION, 15.0f, false );
	if( is( "other" ))
		KindStage( "other-acid", v, Kind::Other, DMG_ACID, 10.0f, false );
	if( !strcmp( stage, "death" ))
		DeathStage( v );	// not part of "all": it kills the victim and respawns him
}

void Cmd_f( void )
{
	if( CMD_ARGC() < 3 )
	{
		ALERT( at_console, "usage: tf_test_knockback <client#> <all|bullet|melee|explosion|concussion|other|death> [bot]\n" );
		return;
	}
	edict_t *pent = INDEXENT( atoi( CMD_ARGV( 1 )));
	if( FNullEnt( pent ) || !( pent->v.flags & FL_CLIENT ))
	{
		ALERT( at_console, "not a client: %s\n", CMD_ARGV( 1 ));
		return;
	}
	CBasePlayer *victim = (CBasePlayer *)CBaseEntity::Instance( pent );
	const char *stage = CMD_ARGV( 2 );
	if( CMD_ARGC() > 3 && !strcmp( CMD_ARGV( 3 ), "bot" ))
	{
		victim = FirstBot();
		if( !victim )
		{
			ALERT( at_console, "TFKNOCKTEST stage=%s victim=bot rules=%s pass=0 no bot in the game (single-player has none: bots are multiplayer only)\n", stage, Rules());
			return;
		}
	}
	g_fails = g_stages = 0;
	const float hp0 = victim->pev->health, ar0 = victim->pev->armorvalue;
	RunStage( stage, victim );
	if( strcmp( stage, "death" ) && strcmp( stage, "all" ))
	{
		victim->pev->health = hp0 > 0 ? hp0 : 100;
		victim->pev->armorvalue = ar0;
	}
	if( !strcmp( stage, "all" ))
	{
		victim->pev->health = hp0 > 0 ? hp0 : 100;
		victim->pev->armorvalue = ar0;
	}
	ALERT( at_console, "TFKNOCKTEST %s victim=%s rules=%s stages=%d failed=%d\n", stage, IsBot( victim ) ? "bot" : "human", Rules(), g_stages, g_fails );
}
}

void TF_Knockback_RegisterTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_knockback", Cmd_f );
}

#endif // TF_DEV_TESTS
