/*
tf_armour_test.cpp - tf_test_armour_hit <client#> <stage> [bot] (Tactical Force P15bv.3)
Test build only. Each stage gives the victim (the client, or with "bot" the first bot) health 1000, armour and a kind, applies a known hit through the real
TraceAttack / ApplyMultiDamage / TakeDamage path and compares the health and armour lost with tf_armour::Absorb. Prints
  TFARMOUR stage=<s> victim=<human|bot> rules=<single-player|multiplayer> pass=<0|1> <details>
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
#include "tf_armour.h"
#include "tf_damage_bits.h"
#include "tf_player_grenade.h"
#include "weapons/tf_grenade.h"
#include "weapons/m61.h"
#include "weapons/flashbang.h"
#include "tf_loadout_server.h"
#include "tf_vip_server.h"
#include "weapons/tf_ballistics.h"
#include "weapons/tf_armour_penetration.h"
#include "weapons/tf_weapon_registry.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_loadout.h"
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <stdarg.h>

namespace
{
using tf_loadout_choice::ArmorKind;
using tf_loadout_choice::ArmorKindName;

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
	ALERT( at_console, "TFARMOUR stage=%s victim=%s rules=%s pass=%d %s\n", stage, IsBot( v ) ? "bot" : "human", Rules(), ok ? 1 : 0, buf );
}

CBaseEntity *World( void ) { return CBaseEntity::Instance( INDEXENT( 0 )); }

enum class Mode { Trace, Direct };

struct Hit
{
	Mode mode = Mode::Trace;
	int group = 0;			// the trace's hit group (Trace) 
	float base = 30.0f;		// the damage handed in (Trace: before the hit-group multiplier)
	int bits = DMG_BULLET;
	int group2 = -1;		// a second pellet of the same shot (Trace), -1 = none
	float base2 = 10.0f;
};

// applies the hit to v (health 1000, the given armour and kind) and compares with the model; fills the numbers
bool Apply( CBasePlayer *v, const Hit &h, float armour, ArmorKind kind, float &hpLost, float &arLeft, float &expHp, float &expAr, ArmorKind &kindLeft, ArmorKind &expKind )
{
	v->pev->health = 1000;
	v->pev->armorvalue = armour;
	v->m_iTfArmorKind = (int)kind;
	v->m_iTfDamageHitgroup = 0;
	CBaseEntity *w = World();
	float dmg = h.base;
	int effGroup = tf_ballistics::kHitGeneric;
	const bool blast = ( h.bits & DMG_BLAST ) != 0;
	if( h.mode == Mode::Trace )
	{
		TraceResult tr;
		memset( &tr, 0, sizeof( tr ));
		tr.flFraction = 0.5f;
		tr.iHitgroup = h.group;
		tr.pHit = v->edict();
		tr.vecEndPos = v->pev->origin;
		ClearMultiDamage();
		v->TraceAttack( w->pev, h.base, Vector( 1, 0, 0 ), &tr, h.bits );
		effGroup = tf_ballistics::EffectiveHitgroup( h.group, blast );
		dmg = h.base * tf_ballistics::PlayerHitgroupMultiplier( effGroup );
		if( h.group2 >= 0 )
		{
			TraceResult t2 = tr;
			t2.iHitgroup = h.group2;
			v->TraceAttack( w->pev, h.base2, Vector( 1, 0, 0 ), &t2, h.bits );
			effGroup = tf_ballistics::EffectiveHitgroup( h.group2, blast );
			dmg += h.base2 * tf_ballistics::PlayerHitgroupMultiplier( effGroup );
		}
		ApplyMultiDamage( w->pev, w->pev );
	}
	else
		v->TakeDamage( w->pev, w->pev, h.base, h.bits );
	hpLost = 1000.0f - v->pev->health;
	arLeft = v->pev->armorvalue;
	kindLeft = (ArmorKind)v->m_iTfArmorKind;
	const bool noArm = ( h.bits & ( DMG_FALL | DMG_DROWN )) != 0;
	const tf_armour::Result r = tf_armour::Absorb( dmg, armour, effGroup, ( armour > 0 && kind == ArmorKind::None ) ? ArmorKind::Kevlar : kind, noArm, tf_armour::PenetrationFor( 0 ), tf_damage_kind::FromBits( h.bits, TF_DamageMasks()));
	expHp = (float)(int)r.healthDamage;
	expAr = r.armourLeft;
	expKind = ( armour > 0 && r.armourLeft <= 0.0f ) ? ArmorKind::None : ( armour <= 0 ? kind : ( kind == ArmorKind::None ? ArmorKind::None : r.kindLeft ));
	return fabsf( hpLost - expHp ) <= 1.0f && fabsf( arLeft - expAr ) <= 0.6f && kindLeft == expKind;
}

void Stage( const char *name, CBasePlayer *v, const Hit &h, float armour, ArmorKind kind, const char *expectNote, bool expectReduced )
{
	float hp, ar, eh, ea;
	ArmorKind kl, ek;
	const bool ok = Apply( v, h, armour, kind, hp, ar, eh, ea, kl, ek );
	// the expectation of the stage itself (not only the formula): reduced or not
	const float full = ( h.mode == Mode::Trace ? h.base * tf_ballistics::PlayerHitgroupMultiplier( tf_ballistics::EffectiveHitgroup( h.group, ( h.bits & DMG_BLAST ) != 0 )) : h.base ) + ( h.mode == Mode::Trace && h.group2 >= 0 ? h.base2 : 0.0f );
	const bool reduced = hp < full - 1.0f;
	const bool noteOk = h.group2 >= 0 || ( reduced == expectReduced );
	Line( name, v, ok && noteOk, "armour %.0f kind %s -> health lost %.0f (model %.0f of %.0f, %s) armour left %.1f (model %.1f) kind %s (model %s)", armour, ArmorKindName( kind ), hp, eh, full, expectNote, ar, ea, ArmorKindName( kl ), ArmorKindName( ek ));
	v->pev->health = 1000;
}

// P15cd.2: a real grenade of the type explodes 1 m from the victim (the victim is its owner); the health lost with armour and without
float GrenadeLoss( CBasePlayer *v, int weaponId, float armour, ArmorKind kind )
{
	const tf_grenade::Def *def = tf_grenade::DefFor( weaponId );
	if( !def )
		return -1.0f;
	v->pev->health = 1000;
	v->pev->armorvalue = armour;
	v->m_iTfArmorKind = (int)kind;
	v->m_iTfDamageHitgroup = 0;
	v->SetAbsVelocity( g_vecZero );
	UTIL_MakeVectors( Vector( 0, v->pev->angles.y, 0 ));
	const Vector at = v->pev->origin + gpGlobals->v_forward * 39.37f + Vector( 0, 0, 20 );
	CPlayerGrenade *g = CPlayerGrenade::Throw( v, *def, at, g_vecZero, 60.0f, "armourtest" );
	if( !g )
		return -1.0f;
	g->pev->movetype = MOVETYPE_NONE;
	TraceResult tr;
	memset( &tr, 0, sizeof( tr ));
	tr.flFraction = 1.0f;
	tr.vecEndPos = at;
	// the other players near the victim (bots, a second human) must not die of the test blast: god mode for the moment of the explosion
	int godBits[33] = {};
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBaseEntity *o = UTIL_PlayerByIndex( i );
		if( o && o->pev && o != v )
		{
			godBits[i] = FBitSet( o->pev->flags, FL_GODMODE ) ? 1 : 0;
			SetBits( o->pev->flags, FL_GODMODE );
		}
	}
	g->Explode( &tr, DMG_BLAST );
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBaseEntity *o = UTIL_PlayerByIndex( i );
		if( o && o->pev && o != v && !godBits[i] )
			ClearBits( o->pev->flags, FL_GODMODE );
	}
	return 1000.0f - v->pev->health;
}

void GrenadeStages( CBasePlayer *v, bool frag, bool flash )
{
	const float hp0 = v->pev->health, ar0 = v->pev->armorvalue;
	const int k0 = v->m_iTfArmorKind;
	for( int pass = 0; pass < 2; pass++ )
	{
		const bool isFrag = pass == 0;
		if(( isFrag && !frag ) || ( !isFrag && !flash ))
			continue;
		const int id = isFrag ? WEAPON_M61 : WEAPON_FLASHBANG;
		const float bare = GrenadeLoss( v, id, 0, ArmorKind::None );
		const float kev = GrenadeLoss( v, id, 100, ArmorKind::Kevlar );
		const float hel = GrenadeLoss( v, id, 100, ArmorKind::KevlarHelmet );
		const float arAfter = v->pev->armorvalue;
		// frag: the armoured loss is at least 97 % of the bare loss; flash: equal, and the armour is untouched
		bool ok = bare > 0.0f && kev >= bare * 0.97f - 1.0f && hel >= bare * 0.97f - 1.0f;
		if( !isFrag )
			ok = ok && fabsf( kev - bare ) < 1.0f && fabsf( hel - bare ) < 1.0f && arAfter >= 99.9f;
		Line( isFrag ? "grenade-frag" : "grenade-flash", v, ok, "%s 1 m away: health lost bare %.0f, Kevlar %.0f, Kevlar + Helmet %.0f (armour after %.1f)", isFrag ? "M61" : "flashbang", bare, kev, hel, arAfter );
	}
	v->pev->health = hp0 > 0 ? hp0 : 100;
	v->pev->armorvalue = ar0;
	v->m_iTfArmorKind = k0;
}

void RunStage( const char *stage, CBasePlayer *v )
{
	Hit head, chest, stomach, arm, leg, blast, fall, drown, generic, explosion, concussion, slash, stab;
	head.group = 1;
	chest.group = 2;
	stomach.group = 3;
	arm.group = 4;
	leg.group = 7;
	blast.group = 1;	// the engine trace met a head: a blast is generic anyway (P15az.13)
	blast.base = 100.0f;
	blast.bits = DMG_BLAST;
	fall.mode = Mode::Direct; fall.base = 50.0f; fall.bits = DMG_FALL;
	drown.mode = Mode::Direct; drown.base = 20.0f; drown.bits = DMG_DROWN;
	generic.mode = Mode::Direct; generic.base = 40.0f; generic.bits = DMG_GENERIC;
	explosion.mode = Mode::Direct; explosion.base = 100.0f; explosion.bits = DMG_BLAST;
	concussion.mode = Mode::Direct; concussion.base = 15.0f; concussion.bits = DMG_CONCUSSION;
	slash.mode = Mode::Direct; slash.base = 35.0f; slash.bits = DMG_SLASH | DMG_NEVERGIB;	// P15ce.6: the knife slash
	stab.mode = Mode::Direct; stab.base = 80.0f; stab.bits = DMG_SLASH | DMG_NEVERGIB;	// the knife stab at full extension
	const bool all = !strcmp( stage, "all" );
	auto is = [&]( const char *s ) { return all || !strcmp( stage, s ); };
	if( is( "head-kevlar" ))	Stage( "head-kevlar", v, head, 100, ArmorKind::Kevlar, "head not protected", false );
	if( is( "head-helmet" ))	Stage( "head-helmet", v, head, 100, ArmorKind::KevlarHelmet, "head protected", true );
	if( is( "chest" ))		Stage( "chest", v, chest, 100, ArmorKind::Kevlar, "protected", true );
	if( is( "stomach" ))		Stage( "stomach", v, stomach, 100, ArmorKind::KevlarHelmet, "protected", true );
	if( is( "arm" ))		Stage( "arm", v, arm, 100, ArmorKind::Kevlar, "protected", true );
	if( is( "leg" ))		Stage( "leg", v, leg, 100, ArmorKind::KevlarHelmet, "legs not protected", false );
	if( is( "blast" ))		Stage( "blast", v, blast, 100, ArmorKind::Kevlar, "explosion: armour absorbs 2 %", true );
	if( is( "explosion-kevlar" ))	Stage( "explosion-kevlar", v, explosion, 100, ArmorKind::Kevlar, "explosion: health 98", true );
	if( is( "explosion-helmet" ))	Stage( "explosion-helmet", v, explosion, 100, ArmorKind::KevlarHelmet, "explosion: health 98, helmet kept", true );
	if( is( "concussion-kevlar" ))	Stage( "concussion-kevlar", v, concussion, 100, ArmorKind::Kevlar, "concussion: not absorbed, no wear", false );
	if( is( "concussion-helmet" ))	Stage( "concussion-helmet", v, concussion, 100, ArmorKind::KevlarHelmet, "concussion: not absorbed, no wear", false );
	if( is( "melee" ))
	{
		Stage( "melee-slash-kevlar", v, slash, 100, ArmorKind::Kevlar, "melee: armour absorbs 10 %", true );
		Stage( "melee-slash-helmet", v, slash, 100, ArmorKind::KevlarHelmet, "melee: armour absorbs 10 %, helmet kept", true );
		Stage( "melee-stab-kevlar", v, stab, 100, ArmorKind::Kevlar, "melee: armour absorbs 10 %", true );
		Stage( "melee-stab-helmet", v, stab, 100, ArmorKind::KevlarHelmet, "melee: armour absorbs 10 %, helmet kept", true );
	}
	if( is( "grenade-frag" ) || is( "grenade-flash" ))
		GrenadeStages( v, is( "grenade-frag" ), is( "grenade-flash" ));
	if( is( "fall" ))		Stage( "fall", v, fall, 100, ArmorKind::KevlarHelmet, "fall never reduced", false );
	if( is( "drown" ))		Stage( "drown", v, drown, 100, ArmorKind::KevlarHelmet, "drowning never reduced", false );
	if( is( "generic" ))		Stage( "generic", v, generic, 100, ArmorKind::Kevlar, "no TraceAttack: generic, protected", true );
	if( is( "no-kind" ))
	{
		Stage( "no-kind-body", v, chest, 30, ArmorKind::None, "battery armour protects the body", true );
		Stage( "no-kind-head", v, head, 30, ArmorKind::None, "battery armour does not protect the head", false );
	}
	if( is( "run-out" ))
	{
		Hit big = chest;
		big.base = 100.0f;
		Stage( "run-out-body", v, big, 5, ArmorKind::KevlarHelmet, "armour 5 runs out", true );
		float hp, ar, eh, ea;
		ArmorKind kl, ek;
		// the helmet is gone with the armour: the player at armour 0 takes the head hit in full, and a fresh armour value without a kind is body only
		const bool ok = Apply( v, head, 0, ArmorKind::None, hp, ar, eh, ea, kl, ek );
		Line( "run-out-head", v, ok && hp >= 119.0f, "armour 0, head hit 30 x4 -> health lost %.0f (want 120)", hp );
		v->pev->health = 1000;
	}
	if( is( "multipellet" ))
	{
		Hit m = head;
		m.group = 1;
		m.group2 = 2;	// the last pellet (chest) decides
		float hp, ar, eh, ea;
		ArmorKind kl, ek;
		const bool ok = Apply( v, m, 100, ArmorKind::Kevlar, hp, ar, eh, ea, kl, ek );
		Line( "multipellet", v, ok && hp < 129.0f, "head 120 + chest 10 in one ApplyMultiDamage with Kevlar: the last pellet's group (chest) decides -> health lost %.0f (model %.0f)", hp, eh );
		v->pev->health = 1000;
	}
	if( is( "penetration" ))
	{
		// the table hook (the live gun hits are GunStages: the attacker must hold the gun)
		const tf_weapon_registry::WeaponEntry *ak = tf_weapon_registry::FindByClassname( "weapon_ak47" );
		const float p = ak ? tf_armour::PenetrationFor( ak->weaponId ) : 0.0f;
		Line( "penetration-hook", v, p == 1.55f && tf_armour::PenetrationFor( 0 ) == 1.0f, "PenetrationFor( AK-47 ) = %.2f (P15ct.2: the CS table), no weapon 1.00", p );
	}
}

// P15ct.2: the attacker holds a real gun and hits the victim in the chest (or the head) through the real TraceAttack / TakeDamage path until 100 health are gone
// (the victim has 1000, so he never dies); the hits must equal tf_armour::HitsToKill of the same damage
bool GunHits( CBasePlayer *att, CBasePlayer *v, const tf_armour_penetration::Row &row, bool helmet, bool headShot, int &hitsOut, int &dmgOut, int &beforeOut )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( row.weaponId );
	hitsOut = dmgOut = beforeOut = 0;
	if( !e )
		return false;
	att->RemoveAllItems( FALSE );	// the carry limits of a loadout would refuse a second gun of the slot
	// the item is attached directly (a touch pick-up is refused or delayed by the multiplayer rules; this test is about the armour, not the carry rules)
	bool given = false;
	if( CBaseEntity *ent = CreateEntityByName( e->classname ))
	{
		ent->SetAbsOrigin( att->GetAbsOrigin());
		ent->pev->spawnflags |= SF_NORESPAWN;
		if( DispatchSpawn( ent->edict()) >= 0 )
		{
			CBasePlayerItem *it = (CBasePlayerItem *)ent;
			if( att->AddPlayerItem( it ))
			{
				it->AttachToPlayer( att );
				given = true;
			}
		}
	}
	att->SelectItem( e->classname, tf_weapon_switch::How::Instant );
	if( !att->m_pActiveItem || att->m_pActiveItem->iWeaponID() != row.weaponId )
	{
		ALERT( at_console, "TFARMOUR gun-fail %s given=%d active=%s \n", e->classname, given ? 1 : 0, att->m_pActiveItem ? STRING( att->m_pActiveItem->pev->classname ) : "none" );
		return false;
	}
	int bt = 0, pellets = 0;
	const tf_ballistics::BulletDef *def = tf_ballistics::BulletForWeapon( row.weaponId, bt, pellets ) ? tf_ballistics::GetBulletDef( bt ) : nullptr;
	if( !def )
		return false;
	const int group = headShot ? 1 : 2;
	const float base = (float)tf_ballistics::DamageAtDistance( *def, 20.0f * 39.37f );
	const ArmorKind kind = helmet ? ArmorKind::KevlarHelmet : ArmorKind::Kevlar;
	dmgOut = (int)( base * tf_ballistics::PlayerHitgroupMultiplier( group ));
	const float dmg = base * tf_ballistics::PlayerHitgroupMultiplier( group );
	v->pev->health = 1000;
	v->pev->armorvalue = 100;
	v->m_iTfArmorKind = (int)kind;
	int hits = 0;
	while( hits < 100 && 1000.0f - v->pev->health < 100.0f )
	{
		TraceResult tr;
		memset( &tr, 0, sizeof( tr ));
		tr.flFraction = 0.5f;
		tr.iHitgroup = group;
		tr.pHit = v->edict();
		tr.vecEndPos = v->pev->origin;
		ClearMultiDamage();
		v->TraceAttack( att->pev, base, Vector( 1, 0, 0 ), &tr, DMG_BULLET );
		ApplyMultiDamage( att->pev, att->pev );
		hits++;
	}
	hitsOut = hits;
	beforeOut = tf_armour::HitsToKill( dmg, 100.0f, 100.0f, kind, group, 1.0f, tf_damage_kind::Kind::Bullet );
	return hits == tf_armour::HitsToKill( dmg, 100.0f, 100.0f, kind, group, tf_armour::PenetrationFor( row.weaponId ), tf_damage_kind::Kind::Bullet );
}

void GunStages( CBasePlayer *att, CBasePlayer *v, const char *stage )
{
	const bool all = !strcmp( stage, "all" );
	const bool pen = all || !strcmp( stage, "penetration" );
	const bool one = !strncmp( stage, "hitstokill:", 11 );
	const bool every = !strcmp( stage, "hitstokill-all" ) || !strcmp( stage, "hitstokill" );
	if( !pen && !one && !every )
		return;
	const float hp0 = v->pev->health, ar0 = v->pev->armorvalue;
	const int k0 = v->m_iTfArmorKind;
	bool helmet = false, headShot = false;
	char want[64] = "";
	if( one )
	{
		const char *o = stage + 11;
		const char *extra = strchr( o, ':' );
		helmet = extra && strstr( extra, "helmet" );
		headShot = extra && strstr( extra, "headshot" );
		const int len = extra ? (int)( extra - o ) : (int)strlen( o );
		snprintf( want, sizeof( want ), "%.*s", len, o );
	}
	for( int i = 0; i < tf_armour_penetration::Count(); i++ )
	{
		const tf_armour_penetration::Row &row = tf_armour_penetration::At( i );
		const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( row.weaponId );
		if( !e )
			continue;
		if( pen && !one && !every && strcmp( e->classname, "weapon_ak47" ) && strcmp( e->classname, "weapon_hkusp" ))
			continue;
		if( one && strcmp( want, e->classname ) && strcmp( want, e->code ))
			continue;
		int hits, dmg, before;
		const bool ok = GunHits( att, v, row, helmet, headShot, hits, dmg, before );
		const int expect = tf_armour::HitsToKill( (float)dmg, 100.0f, 100.0f, helmet ? ArmorKind::KevlarHelmet : ArmorKind::Kevlar, headShot ? 1 : 2, tf_armour::PenetrationFor( row.weaponId ), tf_damage_kind::Kind::Bullet );
		Line( pen && !one && !every ? "penetration" : "hitstokill", v, ok, "%s class=%s twin=%s cs=%s ratio=%.2f share=%.3f damage=%d hits=%d model=%d before(1.0)=%d%s%s",
			e->classname, tf_weapon_registry::WeaponClassName( e->weaponClass ), row.source == tf_armour_penetration::Source::CsTwin ? "yes" : "no", row.csWeapon,
			row.ratio, 0.5f * row.ratio, dmg, hits, expect, before, helmet ? " helmet" : "", headShot ? " head" : "" );
	}
	v->pev->health = hp0 > 0 ? hp0 : 100;
	v->pev->armorvalue = ar0;
	v->m_iTfArmorKind = k0;
}

void BotKind( CBasePlayer *bot, bool helmet )
{
	// the real bot path (P15bv.2): RollBotArmor with a forced kind roll, then ApplyArmour
	const ArmorKind k = tf_bot::RollBotArmor( tf_bot::Difficulty::Hard, 0.0f, helmet ? 0.9f : 0.1f );
	tf_loadout_server::ApplyArmour( bot, k );
}

void Cmd_f( void )
{
	if( CMD_ARGC() < 3 )
	{
		ALERT( at_console, "usage: tf_test_armour_hit <client#> <all|head-kevlar|head-helmet|chest|stomach|arm|leg|blast|explosion-kevlar|explosion-helmet|concussion-kevlar|concussion-helmet|melee|grenade-frag|grenade-flash|fall|drown|generic|no-kind|run-out|multipellet|penetration|hitstokill-all|hitstokill:<class>[:helmet|:headshot]|bot-kevlar|bot-helmet|bot-spawn|vip-helmet> [bot]\n" );
		return;
	}
	edict_t *pent = INDEXENT( atoi( CMD_ARGV( 1 )));
	if( FNullEnt( pent ) || !( pent->v.flags & FL_CLIENT ))
	{
		ALERT( at_console, "not a client: %s\n", CMD_ARGV( 1 ));
		return;
	}
	CBasePlayer *pl = (CBasePlayer *)CBaseEntity::Instance( pent );
	const char *stage = CMD_ARGV( 2 );
	const bool onBot = CMD_ARGC() > 3 && !strcmp( CMD_ARGV( 3 ), "bot" );
	const bool keep = CMD_ARGC() > 4 && !strcmp( CMD_ARGV( 4 ), "keep" );	// "keep": leave the victim's health and armour as the hit left them (for a screenshot of the HUD)
	CBasePlayer *victim = pl;
	if( onBot )
	{
		victim = FirstBot();
		if( !victim )
		{
			ALERT( at_console, "TFARMOUR stage=%s victim=bot rules=%s pass=0 no bot in the game (single-player has none: bots are multiplayer only)\n", stage, Rules());
			return;
		}
	}
	g_fails = g_stages = 0;
	float hp0 = victim->pev->health, ar0 = victim->pev->armorvalue;
	int kind0 = victim->m_iTfArmorKind;
	if( !strncmp( stage, "bot-", 4 ) && strcmp( stage, "bot-spawn" ))
	{
		victim = FirstBot();
		if( !victim )
		{
			ALERT( at_console, "TFARMOUR stage=%s victim=bot rules=%s pass=0 no bot in the game (bots are multiplayer only)\n", stage, Rules());
			return;
		}
		hp0 = victim->pev->health; ar0 = victim->pev->armorvalue; kind0 = victim->m_iTfArmorKind;
		const bool helmet = !strcmp( stage, "bot-helmet" );
		BotKind( victim, helmet );
		const ArmorKind got = (ArmorKind)victim->m_iTfArmorKind;
		Line( stage, victim, got == ( helmet ? ArmorKind::KevlarHelmet : ArmorKind::Kevlar ) && (int)victim->pev->armorvalue == 100, "RollBotArmor + ApplyArmour gave kind %s armour %.0f", ArmorKindName( got ), victim->pev->armorvalue );
		Hit head, chest;
		head.group = 1;
		chest.group = 2;
		const float a = victim->pev->armorvalue;
		Stage( helmet ? "bot-helmet-head" : "bot-kevlar-head", victim, head, a, got, helmet ? "head protected" : "head not protected", helmet );
		Stage( helmet ? "bot-helmet-body" : "bot-kevlar-body", victim, chest, a, got, "protected", true );
	}
	else if( !strcmp( stage, "bot-spawn" ))
	{
		int bots = 0, protectedHead = 0, bareHead = 0;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *b = (CBasePlayer *)UTIL_PlayerByIndex( i );
			CTfBot *tb = b && b->IsPlayer() && IsBot( b ) ? tf_bot_manager::Find( i ) : nullptr;
			if( !tb )
				continue;
			const tf_bot::Difficulty d = tb->Difficulty();
			if( d != tf_bot::Difficulty::Hard && d != tf_bot::Difficulty::Expert )
				continue;
			b->Spawn();
			tf_bot_manager::OnRoundStart();	// the kit of a team-round game (classic gave it at the spawn)
			const ArmorKind k = (ArmorKind)b->m_iTfArmorKind;
			const float a = b->pev->armorvalue;
			bots++;
			Hit head, chest;
			head.group = 1;
			chest.group = 2;
			const bool wears = k == ArmorKind::Kevlar || k == ArmorKind::KevlarHelmet;
			Line( "bot-spawn-armour", b, wears && (int)a == 100, "hard / expert bot #%d spawned with %s, armour %.0f", i, ArmorKindName( k ), a );
			Stage( "bot-spawn-head", b, head, a, k, k == ArmorKind::KevlarHelmet ? "head protected" : "head not protected", k == ArmorKind::KevlarHelmet );
			Stage( "bot-spawn-body", b, chest, a, k, "protected", true );
			protectedHead += k == ArmorKind::KevlarHelmet ? 1 : 0;
			bareHead += k == ArmorKind::Kevlar ? 1 : 0;
		}
		Line( "bot-spawn", victim, bots > 0, "%d hard / expert bots checked (helmet %d, kevlar %d)", bots, protectedHead, bareHead );
	}
	else if( !strcmp( stage, "vip-helmet" ))
	{
		tf_vip_server::EquipKit( victim, "test" );
		const bool kit = (int)victim->pev->armorvalue == 200 && victim->m_iTfArmorKind == (int)ArmorKind::KevlarHelmet;
		Line( "vip-kit", victim, kit, "the VIP kit gave armour %.0f kind %s (want 200, kevlar-helmet)", victim->pev->armorvalue, ArmorKindName( (ArmorKind)victim->m_iTfArmorKind ));
		Hit head;
		head.group = 1;
		Stage( "vip-helmet-head", victim, head, 200, ArmorKind::KevlarHelmet, "the VIP head is protected", true );
		victim->pev->health = 100;
		victim->pev->deadflag = DEAD_NO;
		victim->Spawn();	// back to a normal life (the kit and the armour cap of a non-VIP)
	}
	else
	{
		RunStage( stage, victim );
		GunStages( pl, victim, stage );
	}
	if( !strcmp( stage, "all" ))
		ALERT( at_console, "TFARMOUR all victim=%s rules=%s stages=%d failed=%d\n", IsBot( victim ) ? "bot" : "human", Rules(), g_stages, g_fails );
	if( !keep && strcmp( stage, "vip-helmet" ) && strcmp( stage, "bot-spawn" ))
	{
		victim->pev->health = hp0 > 0 ? hp0 : 100;
		victim->pev->armorvalue = ar0;
		victim->m_iTfArmorKind = kind0;
	}
}
}

void TF_Armour_RegisterTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_armour_hit", Cmd_f );
}

#endif // TF_DEV_TESTS
