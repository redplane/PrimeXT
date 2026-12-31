/*
tf_nemesis_test.cpp - Tactical Force P15cs.1: tf_test_nemesis (test build only)
  tf_test_nemesis type:     the cvar word nemesis is the match type; NextRoundKind gives Nemesis every round
  tf_test_nemesis pick:     right after the pick of a Nemesis round: the nemeses on the Zombie side (the count of the rule) with 10000 HP, max 10000, no armour, tfzm "2"; every other living player a human with his weapons
  tf_test_nemesis heal setup <health> [nemesis]: sets the nemesis's health, freezes him (still) and restarts the heal clock; tf_test_nemesis heal check <expected> reads the result and unfreezes him
  tf_test_nemesis hit [nemesis [human]]: a slash on a 100 HP human with Kevlar + Helmet does the doubled knife damage (70, 63 health), a full stab kills; never an infection
  tf_test_nemesis shove bullet|blast [nemesis [human]]: a human's bullet of 30 / explosion of 100 shoves the nemesis at 80 % strength (212.6 / 283.5 u/s with a rifle in hand; the gun kind scales a bullet), no stagger key
  tf_test_nemesis death [nemesis [human]]: a killed human and a killed nemesis stay dead on their side (no infection, no zombify)
  tf_test_nemesis stand [a [b]]: nemesis b stands frozen in front of nemesis a (the tag screenshot)
  tf_test_nemesis late <player>: a player who joined after the pick is not alive in the round
  tf_test_nemesis wire:     sends the TFZombie state to every nemesis (the client logs the kind and the max health it read)
  tf_test_nemesis god:      every living human takes no damage (FL_GODMODE), for the clock evidence
  tf_test_nemesis kill humans|nemeses: kills every living human / nemesis and decides the round at once (the TFZOMBIE round-end line is the proof)
  tf_test_nemesis leave:    every living nemesis bot is kicked (a disconnect counts as dead)
  tf_test_nemesis classic | survivor: with those types the round kind is as before and nobody is a nemesis
  tf_test_nemesis gravity <jump|classic|air|death|round> [sv_gravity]: P15cs.2, the jump height with and without the sprint, a switch in mid-air, the end of the sprint by death / round end
  tf_test_nemesis radar | radar-human | radar-dead | radar-classic | radar-guard | radar-gun [nemesis]: P15cs.3, what the last TFRadar message of every human client holds (the nemesis: every living human live; a human, a dead or spectating player, a Classic round: nothing of a nemesis, no live enemy entry); the guard probe; a nemesis that fires a gun
  tf_dev_nemesis_pick <player> (cvar): this player is the first nemesis of the next Nemesis round (0 = random)
  tf_dev_nemesis_cmd <text> (cvar): a console text that runs at the pick of a Nemesis round
Prints "TFNEMESISTEST ok|FAIL <what>" lines and a summary.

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
#include "tf_mode.h"
#include "tf_zombie_server.h"
#include "tf_zombie_type_server.h"
#include "tf_nemesis_rules.h"
#include "tf_zombie_rules.h"
#include "tf_zombie_mode.h"
#include "tf_teams.h"
#include "tf_player_melee.h"
#include "tf_knockback.h"
#include "weapons/tf_melee.h"
#include "weapons/tf_speed.h"
#include "weapons/knife.h"
#include "tf_loadout_server.h"
#include "bot/tf_bot_manager.h"
#include "tf_radar.h"
#include "tf_ghost_server.h"
#include <string.h>
#include <stdlib.h>
#include <math.h>

namespace
{
int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; ALERT( at_console, "TFNEMESISTEST ok %s\n", name ); }
	else { g_failed++; ALERT( at_console, "TFNEMESISTEST FAIL %s\n", name ); }
}

bool NearF( float a, float b ) { return fabsf( a - b ) < 0.5f; }

CBasePlayer *PlayerAt( int i )
{
	CBasePlayer *p = i > 0 ? (CBasePlayer *)UTIL_PlayerByIndex( i ) : nullptr;
	return ( p && p->IsPlayer()) ? p : nullptr;
}

bool Observing( const CBasePlayer *p )
{
	return ( p->m_afPhysicsFlags & PFLAG_OBSERVER ) != 0;
}

const char *KeyOf( CBasePlayer *p, const char *key )
{
	char *info = (char *)g_engfuncs.pfnGetPhysicsInfoString( p->edict());
	return info ? g_engfuncs.pfnInfoKeyValue( info, key ) : "";
}

CBasePlayer *Pick( bool nemesis, CBasePlayer *not1 )
{
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( p && p != not1 && p->IsAlive() && !Observing( p ) && ( nemesis ? tf_zombie_server::IsNemesis( p ) : tf_zombie_server::IsHuman( p )))
			return p;
	}
	return nullptr;
}

CBasePlayer *ArgOr( int argIndex, bool nemesis, CBasePlayer *not1 )
{
	if( CMD_ARGC() > argIndex )
		if( CBasePlayer *p = PlayerAt( atoi( CMD_ARGV( argIndex ))))
			return p;
	return Pick( nemesis, not1 );
}

bool LiveNemesisRound( const char *what )
{
	if( !tf_zombie_server::MatchOn() || tf_zombie_server::RoundKind() != tf_zombie_type::RoundKind::Nemesis || !tf_zombie_server::RoundLive() || tf_zombie_server::Phase() != tf_zombie_rules::ZPhase::Live )
	{
		Check( false, what );
		return false;
	}
	return true;
}

// the victim stands 40 u in front of the attacker, both level, facing each other; every other living player steps away (the swing is clear)
void Face( CBasePlayer *a, CBasePlayer *v )
{
	const float yaw = a->pev->v_angle.y;
	UTIL_MakeVectors( Vector( 0, yaw, 0 ));
	UTIL_SetOrigin( v, a->pev->origin + gpGlobals->v_forward * 40.0f );
	v->pev->velocity = g_vecZero;
	v->pev->angles = Vector( 0, yaw + 180.0f, 0 );
	v->pev->v_angle = v->pev->angles;
	v->pev->fixangle = 1;
	a->pev->v_angle.x = 0.0f;
	a->pev->angles = a->pev->v_angle;
	a->pev->fixangle = 1;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *o = PlayerAt( i );
		if( o && o != a && o != v && o->IsAlive())
		{
			UTIL_SetOrigin( o, a->pev->origin - gpGlobals->v_forward * 500.0f + Vector( 0, 0, 2.0f * (float)i ));
			o->pev->velocity = g_vecZero;
		}
	}
}

void TestType( void )
{
	namespace tzs = tf_zombie_type_server;
	namespace tzt = tf_zombie_type;
	const char *hostWas = CVAR_GET_STRING( tzs::kHostCvar );
	char saved[32];
	snprintf( saved, sizeof( saved ), "%s", hostWas ? hostWas : "classic" );
	CVAR_SET_STRING( tzs::kHostCvar, "nemesis" );
	tzs::BeginMap( true );
	Check( tzs::MatchType() == tzt::ZombieType::Nemesis, "type: the host's nemesis is the match type (TFZOMBIE type=nemesis why=host)" );
	int n = 0;
	for( int i = 0; i < 10; i++ )
		n += tzs::NextRoundKind( 2000 + i ) == tzt::RoundKind::Nemesis ? 1 : 0;
	Check( n == 10, "type: every round of a Nemesis match is a Nemesis round" );
	CVAR_SET_STRING( tzs::kHostCvar, "Nemesis" );
	tzs::BeginMap( true );
	Check( tzs::MatchType() == tzt::ZombieType::Nemesis, "type: 'Nemesis' (letter case ignored)" );
	CVAR_SET_STRING( tzs::kHostCvar, "classic" );
	CVAR_SET_STRING( tzs::kVoteCvar, "nemesis" );
	tzs::BeginMap( true );
	Check( tzs::MatchType() == tzt::ZombieType::Nemesis, "type: the vote's nemesis wins over the host's classic" );
	tzs::BeginMap( false );
	CVAR_SET_STRING( tzs::kHostCvar, "nemesis" );
	tzs::BeginMap( false );
	Check( tzs::MatchType() == tzt::ZombieType::Classic, "type: outside a Zombie match the type is Classic" );
	CVAR_SET_STRING( tzs::kHostCvar, saved );
	tzs::BeginMap( tf_zombie_server::MatchOn());	// the real map's type again
}

void TestPick( void )
{
	if( !LiveNemesisRound( "pick: needs a Live Nemesis round after the pick" ))
		return;
	int humans = 0, nemeses = 0, living = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( !p || !p->IsAlive() || Observing( p ) || p->m_tfTeam == tf_teams::Team::Unassigned )
			continue;
		living++;
		if( tf_zombie_server::IsNemesis( p ))
		{
			nemeses++;
			ALERT( at_console, "TFNEMESISTEST pick nemesis=%d health=%.0f max=%.0f armour=%.0f key=%s team=%d\n", i, p->pev->health, p->pev->max_health, p->pev->armorvalue, KeyOf( p, tf_speed::kZombiePhysKey ), (int)p->m_tfTeam );
			Check( p->pev->health <= 10000.0f && p->pev->max_health == 10000.0f && p->pev->health >= 9000.0f, "pick: a nemesis starts with 10000 HP whatever the player count" );
			Check( p->pev->armorvalue == 0.0f, "pick: a nemesis has no armour" );
			const char *nk = KeyOf( p, tf_speed::kZombiePhysKey );	// P15cs.4: a nemesis bot sprints at once, so the key may already be "2s" (sprint running)
			Check( !strcmp( nk, "2" ) || !strcmp( nk, "2s" ), "pick: a nemesis has the physics key tfzm 2 (2s while his sprint runs)" );
			Check( (int)p->m_tfTeam == tf_zombie_rules::kZombieTeam, "pick: a nemesis is on the Zombie side" );
		}
		else if( tf_zombie_server::IsHuman( p ))
		{
			humans++;
			int items = 0;
			for( int s = 0; s < MAX_ITEM_TYPES; s++ )
				for( CBasePlayerItem *it = p->m_rgpPlayerItems[s]; it; it = it->m_pNext )
					items++;
			ALERT( at_console, "TFNEMESISTEST pick human=%d health=%.0f armour=%.0f items=%d key=%s\n", i, p->pev->health, p->pev->armorvalue, items, KeyOf( p, tf_speed::kZombiePhysKey ));
			Check( items >= 1 && p->pev->health >= 1.0f && p->pev->health <= 100.0f, "pick: a human keeps his weapons and 100 HP or less" );
			Check( strcmp( KeyOf( p, tf_speed::kZombiePhysKey ), "2" ) != 0 && strcmp( KeyOf( p, "tfsv" ), "1" ) != 0, "pick: a human has no tfzm 2 and no unlimited reserve (tfsv)" );
		}
	}
	// P15cs.4: the rule is checked against the living count the pick saw (a bot that died or left in the 0.2 s since made `living` differ: the 30-player flake of P15cs.3)
	int made = 0;
	const int pickLiving = tf_zombie_server::DevLastNemesisPick( made );
	const int want = tf_nemesis_rules::NemesisCount( pickLiving > 0 ? pickLiving : living );
	ALERT( at_console, "TFNEMESISTEST pick living=%d pick-living=%d nemeses=%d made=%d humans=%d want-nemeses=%d\n", living, pickLiving, nemeses, made, humans, want );
	Check( pickLiving > 0 ? made == want : nemeses == want, "pick: the nemesis count is the rule's (1 for 2-8, 2 for 9-15, 3 for 16-29, 4 from 30) for the living count at pick time" );
	Check( nemeses <= want, "pick: no more nemeses than the rule's count" );
	Check( nemeses + humans == living, "pick: every living player is a nemesis or a human (no ordinary zombie)" );
}

void TestHeal( void )
{
	const char *sub = CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "";
	if( !strcmp( sub, "setup" ))
	{
		CBasePlayer *z = ArgOr( 4, true, nullptr );
		const float hp = CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : 7300.0f;
		if( !z || !tf_zombie_server::IsNemesis( z ))
		{
			Check( false, "heal setup: needs a living nemesis" );
			return;
		}
		z->pev->health = hp;
		z->pev->flags |= FL_FROZEN | FL_GODMODE;	// still, and the humans' shots do not count as hurt
		z->pev->velocity = g_vecZero;
		tf_zombie_server::DevResetHeal( z );
		ALERT( at_console, "TFNEMESISTEST heal setup nemesis=%d health=%.0f max=%.0f\n", z->entindex(), z->pev->health, z->pev->max_health );
		Check( true, "heal setup: the nemesis is hurt, frozen (still) and his heal clock restarted" );
	}
	else if( !strcmp( sub, "check" ))
	{
		CBasePlayer *z = ArgOr( 4, true, nullptr );
		const float want = CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : 7500.0f;
		if( !z )
		{
			Check( false, "heal check: needs a living nemesis" );
			return;
		}
		z->pev->flags &= ~( FL_FROZEN | FL_GODMODE );
		ALERT( at_console, "TFNEMESISTEST heal check nemesis=%d health=%.0f heals=%d first-at=%.2f expected=%.0f\n", z->entindex(), z->pev->health, tf_zombie_server::DevHealCount( z ), tf_zombie_server::DevFirstHealAt( z ), want );
		if( want >= 0.0f )
			Check( z->pev->health == want, "heal check: the health is the expected value (never above 7500 by healing)" );
	}
	else
		ALERT( at_console, "usage: tf_test_nemesis heal setup <health> [player] | heal check <expected> [player]\n" );
}

void TestHit( void )
{
	if( !LiveNemesisRound( "hit: needs a Live Nemesis round after the pick" ))
		return;
	CBasePlayer *z = ArgOr( 2, true, nullptr );
	CBasePlayer *v = ArgOr( 3, false, z );
	if( !z || !v || !tf_zombie_server::IsNemesis( z ) || !tf_zombie_server::IsHuman( v ))
	{
		Check( false, "hit: needs a living nemesis and a living human" );
		return;
	}
	const tf_melee::Def *d = tf_melee::DefFor( WEAPON_KNIFE );
	Check( d && z->m_pActiveItem && z->m_pActiveItem->iWeaponID() == WEAPON_KNIFE, "hit: the nemesis holds the knife (his hand)" );
	const tf_melee::Def hand = tf_zombie_server::HandDef( z, *d );
	ALERT( at_console, "TFNEMESISTEST hit hand slash=%.0f stab-max=%.0f (knife %.0f / %.0f)\n", hand.slashDamage, hand.stabMaxDamage, d->slashDamage, d->stabMaxDamage );
	Check( NearF( hand.slashDamage, 70.0f ) && NearF( hand.stabMaxDamage, 160.0f ), "hit: the hand's slash is 70 and its stab up to 160 (double the knife)" );
	tf_loadout_server::ApplyArmour( v, tf_loadout_choice::ArmorKind::KevlarHelmet );
	v->pev->flags &= ~FL_GODMODE;
	v->pev->health = 100.0f;
	const float armourBefore = v->pev->armorvalue;
	Face( z, v );
	tf_player_melee::Slash( z, *d, "knife" );
	const float lost = 100.0f - v->pev->health, armourLost = armourBefore - v->pev->armorvalue;
	ALERT( at_console, "TFNEMESISTEST hit nemesis=%d human=%d health-lost=%.1f armour-lost=%.1f infected=%d alive=%d\n", z->entindex(), v->entindex(), lost, armourLost, tf_zombie_server::IsZombie( v ) ? 1 : 0, v->IsAlive() ? 1 : 0 );
	Check( tf_zombie_server::IsHuman( v ) && !tf_zombie_server::IsZombie( v ), "hit: the human is still a human (never infected)" );
	Check( lost >= 60.0f && lost <= 66.0f, "hit: a slash does 70 damage, armour takes 10 % of melee: about 63 health lost" );
	Check( armourLost > 0.0f, "hit: the armour absorbed part of it" );
	// a full stab kills a 100 HP human even with Kevlar + Helmet (160 x 0.9 = 144)
	tf_loadout_server::ApplyArmour( v, tf_loadout_choice::ArmorKind::KevlarHelmet );
	v->pev->health = 100.0f;
	Face( z, v );
	const float fps = 30.0f;
	const bool hit = tf_player_melee::Stab( z, *d, 1.5f, 1.4f, fps, "knife" );
	ALERT( at_console, "TFNEMESISTEST hit stab hit=%d health=%.1f alive=%d\n", hit ? 1 : 0, v->pev->health, v->IsAlive() ? 1 : 0 );
	Check( hit && !v->IsAlive(), "hit: a full stab kills the human (Kevlar + Helmet)" );
	Check( !tf_zombie_server::IsZombie( v ), "hit: the killed human is no zombie and no nemesis" );
}

void TestShove( void )
{
	if( !LiveNemesisRound( "shove: needs a Live Nemesis round after the pick" ))
		return;
	const bool blast = CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "blast" );
	CBasePlayer *z = ArgOr( 3, true, nullptr );
	CBasePlayer *h = ArgOr( 4, false, z );
	if( !z || !h || !tf_zombie_server::IsNemesis( z ) || !tf_zombie_server::IsHuman( h ))
	{
		Check( false, "shove: needs a living nemesis and a living human" );
		return;
	}
	Face( h, z );
	z->pev->flags |= FL_ONGROUND;
	const bool done = tf_zombie_server::Shove( z, h->pev, h->pev, blast ? tf_damage_kind::Kind::Explosion : tf_damage_kind::Kind::Bullet, blast ? 100.0f : 30.0f );
	const Vector v = z->GetAbsVelocity();
	const float speed = sqrtf( v.x * v.x + v.y * v.y );
	ALERT( at_console, "TFNEMESISTEST shove %s nemesis=%d shoved=%d speed=%.1f stagger-key=%s staggered=%d\n", blast ? "blast" : "bullet", z->entindex(), done ? 1 : 0, speed, KeyOf( z, tf_speed::kZombieStaggerPhysKey ), tf_zombie_server::Staggered( z ) ? 1 : 0 );
	Check( done, "shove: the human's hit shoves the nemesis" );
	// P15cw.1: a bullet shove takes the gun kind of the human's weapon (0.8 x the zombie shove for the nemesis)
	tf_magazines::Kind gk = tf_magazines::Kind::None;
	if( h->m_pActiveItem )
		if( const tf_magazines::Row *row = tf_magazines::Find( STRING( h->m_pActiveItem->pev->classname )))
			gk = row->kind;
	const float want = blast ? 283.5f : tf_knockback::ZombieShoveSpeed( tf_damage_kind::Kind::Bullet, 30.0f, gk ) * 0.8f;
	Check( fabsf( speed - want ) < 0.5f, blast ? "shove: an explosion of 100 pushes 283.5 u/s (80 % of 354.3)" : "shove: a bullet of 30 pushes 80 % of the zombie shove of the human's gun kind (212.6 u/s for a rifle)" );
	Check( !tf_zombie_server::Staggered( z ) && strcmp( KeyOf( z, tf_speed::kZombieStaggerPhysKey ), "1" ) != 0, "shove: a nemesis is never staggered (tfzk is not 1)" );
	z->pev->velocity = g_vecZero;
}

void TestDeath( void )
{
	if( !LiveNemesisRound( "death: needs a Live Nemesis round after the pick" ))
		return;
	CBasePlayer *z = ArgOr( 2, true, nullptr );
	CBasePlayer *h = ArgOr( 3, false, z );
	if( !z || !h )
	{
		Check( false, "death: needs a living nemesis and a living human" );
		return;
	}
	const int hid = h->entindex(), zid = z->entindex();
	Check( tf_zombie_server::KillIconFor( z ) && !strcmp( tf_zombie_server::KillIconFor( z ), "zombie_infect" ), "death: a nemesis's kill icon is the zombie hand" );
	h->pev->flags &= ~FL_GODMODE;
	h->TakeDamage( z->pev, z->pev, 100000.0f, DMG_SLASH );
	Check( !h->IsAlive(), "death: the killed human is dead" );
	Check( !tf_zombie_server::IsZombie( h ) && (int)h->m_tfTeam == tf_zombie_rules::kHumanTeam, "death: he stays on the Human side (never a zombie or a nemesis)" );
	ALERT( at_console, "TFNEMESISTEST death human=%d alive=%d zombie=%d team=%d\n", hid, h->IsAlive() ? 1 : 0, tf_zombie_server::IsZombie( h ) ? 1 : 0, (int)h->m_tfTeam );
	if( CMD_ARGC() > 4 )	// optional third player: a human who kills a nemesis
	{
		CBasePlayer *k = PlayerAt( atoi( CMD_ARGV( 4 )));
		if( k && k->IsAlive() )
		{
			const float fragsBefore = k->pev->frags;
			z->pev->flags &= ~FL_GODMODE;
			z->TakeDamage( k->pev, k->pev, 100000.0f, DMG_BULLET );
			Check( !z->IsAlive() && k->pev->frags == fragsBefore + 1.0f, "death: a human who kills a nemesis gets +1 frag" );
			ALERT( at_console, "TFNEMESISTEST death nemesis=%d alive=%d frags %.0f->%.0f\n", zid, z->IsAlive() ? 1 : 0, fragsBefore, k->pev->frags );
		}
	}
}

// tf_test_nemesis stand [a [b]]: nemesis b stands frozen 160 u in front of nemesis a, facing him (the overhead tag "Nemesis <name>" screenshot)
void TestStand( void )
{
	CBasePlayer *a = ArgOr( 2, true, nullptr );
	CBasePlayer *b = ArgOr( 3, true, a );
	if( !a || !b )
	{
		Check( false, "stand: needs two living nemeses" );
		return;
	}
	const float yaw = a->pev->v_angle.y;
	UTIL_MakeVectors( Vector( 0, yaw, 0 ));
	UTIL_SetOrigin( b, a->pev->origin + gpGlobals->v_forward * 160.0f );
	b->pev->velocity = g_vecZero;
	b->pev->angles = Vector( 0, yaw + 180.0f, 0 );
	b->pev->v_angle = b->pev->angles;
	b->pev->fixangle = 1;
	b->pev->flags |= FL_FROZEN;
	ALERT( at_console, "TFNEMESISTEST stand a=%d b=%d\n", a->entindex(), b->entindex());
	Check( true, "stand: the second nemesis stands in front of the first" );
}

void TestLate( void )
{
	CBasePlayer *p = CMD_ARGC() > 2 ? PlayerAt( atoi( CMD_ARGV( 2 ))) : nullptr;
	if( !p )
	{
		Check( false, "late: needs the index of the player who joined after the pick" );
		return;
	}
	ALERT( at_console, "TFNEMESISTEST late player=%d alive=%d observer=%d nemesis=%d\n", p->entindex(), p->IsAlive() ? 1 : 0, Observing( p ) ? 1 : 0, tf_zombie_server::IsNemesis( p ) ? 1 : 0 );
	Check( !p->IsAlive() || Observing( p ), "late: a player who joined after the pick is not alive in the round (he spectates)" );
	Check( !tf_zombie_server::IsNemesis( p ), "late: he is no nemesis" );
}

void TestWire( void )
{
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
		if( CBasePlayer *p = PlayerAt( i ))
			if( tf_zombie_server::IsNemesis( p ))
			{
				ALERT( at_console, "TFNEMESISTEST wire nemesis=%d health=%.0f max=%.0f kind=%s\n", i, p->pev->health, p->pev->max_health, tf_zombie_type::RoundKindWord( tf_zombie_server::RoundKind()));
				tf_zombie_server::SendState( p, true );
				n++;
			}
	Check( n > 0, "wire: the TFZombie state went to every living nemesis (read the client's TFZOMBIE msg line)" );
}

void TestGod( void )
{
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
		if( CBasePlayer *p = PlayerAt( i ))
			if( tf_zombie_server::IsHuman( p ) && p->IsAlive())
			{
				p->pev->flags |= FL_GODMODE;
				n++;
			}
	Check( n > 0, "god: at least one human made unhurtable" );
}

void TestKill( void )
{
	const bool nemeses = CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "nemeses" );
	if( !LiveNemesisRound( "kill: needs a Live Nemesis round after the pick" ))
		return;
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( !p || !p->IsAlive() || !( nemeses ? tf_zombie_server::IsNemesis( p ) : tf_zombie_server::IsHuman( p )))
			continue;
		p->pev->flags &= ~FL_GODMODE;
		p->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 100000.0f, DMG_GENERIC );
		n++;
	}
	tf_zombie_mode::CheckRound();
	Check( n > 0, "kill: somebody was killed" );
	ALERT( at_console, "TFNEMESISTEST kill %s killed=%d\n", nemeses ? "nemeses" : "humans", n );
}

// every living nemesis bot leaves the server at once (a disconnect counts as dead: the round is decided in the same frame)
void TestLeave( void )
{
	if( !LiveNemesisRound( "leave: needs a Live Nemesis round after the pick" ))
		return;
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( !p || !p->IsAlive() || !tf_zombie_server::IsNemesis( p ) || !( p->pev->flags & FL_FAKECLIENT ))
			continue;
		ALERT( at_console, "TFNEMESISTEST leave nemesis=%d name=%s\n", i, STRING( p->pev->netname ));
		n += tf_bot_manager::Kick( STRING( p->pev->netname ), "test" );	// the bot disconnects now (a console kick would queue behind the commands that are waiting)
	}
	Check( n > 0, "leave: a nemesis bot was kicked" );
	if( CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "quit" ))
		SERVER_COMMAND( "wait 300\nquit\n" );	// queued behind the kick, so the kick is not stuck behind a pending quit
}

void TestKind( tf_zombie_type::RoundKind want, const char *name )
{
	int nemeses = 0, keys = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
		if( CBasePlayer *p = PlayerAt( i ))
		{
			nemeses += tf_zombie_server::IsNemesis( p ) ? 1 : 0;
			keys += !strcmp( KeyOf( p, tf_speed::kZombiePhysKey ), "2" ) ? 1 : 0;
		}
	ALERT( at_console, "TFNEMESISTEST %s kind=%s nemeses=%d keys2=%d\n", name, tf_zombie_type::RoundKindWord( tf_zombie_server::RoundKind()), nemeses, keys );
	Check( tf_zombie_server::RoundKind() == want, "kind: the round kind is the match type's" );
	Check( nemeses == 0 && keys == 0, "kind: nobody is a nemesis and nobody has tfzm 2" );
}

// ---- P15cs.2: tf_test_nemesis gravity <jump|classic|air|death|round> [sv_gravity] ----
// A per-frame state machine (TF_Nemesis_TestFrame, called by tf_zombie_server::Frame). The players stand still (xy speed zeroed every frame), god mode on; a "launch" sets the vertical speed of a
// standing jump (268.3 u/s, the jump speed of PM_Jump) and measures the apex above the take-off from pev->origin every frame.
//   jump:    nemesis + human jump without the sprint, then the nemesis sprints and both jump again: apex(sprint) / apex(normal) = 1 / 0.8 = 1.25 for the nemesis, 1.00 for the human
//   classic: the same with a Classic zombie (made from the human, sprinting): factor 1, ratio 1.00
//   air:     the nemesis jumps; the sprint starts at 0.25 s and ends at 0.60 s (both in mid-air): the vertical speed never steps by more than one frame of gravity
//   death:   the nemesis sprints and is killed: key back to "0", log why=death
//   round:   the nemesis sprints and the round is decided (every human killed): key "2", skill over, log why=round-end
struct GravityRun
{
	bool on = false;
	int mode = 0;	// 1 jump, 2 classic, 3 air, 4 death, 5 round
	int phase = 0;
	float t = 0.0f, t0 = 0.0f;
	int z = 0, h = 0;
	float hostG = 0.0f, savedG = 0.0f;
	float z0[2] = { 0, 0 }, max[2] = { 0, 0 }, apex[2][2] = { { 0, 0 }, { 0, 0 } };	// apex[who][0 normal, 1 sprint]
	float prevVz = 0.0f, prevT = 0.0f, maxStep = 0.0f, maxStepRatio = 0.0f;
	bool prevOk = false;
};
GravityRun g_grav;

void GravityFinish( void )
{
	if( g_grav.savedG > 0.0f )
		CVAR_SET_FLOAT( "sv_gravity", g_grav.savedG );
	tf_zombie_server::EndNemesisSprints( "test" );
	g_grav.on = false;
}

void Launch( CBasePlayer *p, int who )
{
	p->pev->velocity = Vector( 0, 0, 268.3f );
	p->pev->flags &= ~FL_ONGROUND;
	g_grav.z0[who] = g_grav.max[who] = p->pev->origin.z;
}

bool Hold( CBasePlayer *p )	// stand still horizontally, unhurtable; true once he is on the floor
{
	p->pev->flags |= FL_GODMODE;
	p->pev->velocity.x = p->pev->velocity.y = 0.0f;
	return ( p->pev->flags & FL_ONGROUND ) != 0;
}
}

namespace { void RadarGunFrame( void ); }

void TF_Nemesis_TestFrame( void )
{
	RadarGunFrame();
	GravityRun &g = g_grav;
	if( !g.on )
		return;
	CBasePlayer *z = PlayerAt( g.z ), *h = PlayerAt( g.h );
	if( !z || ( !z->IsAlive() && g.mode != 4 ))
	{
		Check( false, "gravity: the tested player is gone" );
		GravityFinish();
		return;
	}
	const float now = gpGlobals->time;
	const float el = now - g.t0;
	const float grav = CVAR_GET_FLOAT( "sv_gravity" );
	CBasePlayer *who[2] = { z, h };
	if( g.mode == 1 || g.mode == 2 )
	{
		const bool zOn = Hold( z ), hOn = h ? Hold( h ) : true;
		if( g.phase == 0 || g.phase == 2 )	// wait on the floor 0.4 s, then launch both
		{
			if( el > 0.4f && zOn && hOn )
			{
				for( int i = 0; i < 2; i++ )
					if( who[i] ) Launch( who[i], i );
				g.phase++;
				g.t0 = now;
			}
		}
		else	// 1 and 3: in the air
		{
			const int s = g.phase == 3 ? 1 : 0;
			for( int i = 0; i < 2; i++ )
				if( who[i] && who[i]->pev->origin.z > g.max[i] )
					g.max[i] = who[i]->pev->origin.z;
			if(( el > 0.3f && zOn && hOn ) || el > 3.0f )
			{
				for( int i = 0; i < 2; i++ )
					g.apex[i][s] = g.max[i] - g.z0[i];
				ALERT( at_console, "TFNEMESISTEST gravity %s apex zombie=%.1f human=%.1f air=%.2fs sv_gravity=%.0f\n", s ? "sprint" : "normal", g.apex[0][s], g.apex[1][s], el, grav );
				g.t0 = now;
				if( g.phase == 1 )
				{
					g.phase = 2;
					const tf_zombie_class::SkillResult r = tf_zombie_server::TryUseSkill( z );
					Check( r == tf_zombie_class::SkillResult::Started && tf_zombie_server::SkillActive( z ), "gravity: the sprint started" );
				}
				else
				{
					const float zr = g.apex[0][0] > 1.0f ? g.apex[0][1] / g.apex[0][0] : 0.0f, hr = g.apex[1][0] > 1.0f ? g.apex[1][1] / g.apex[1][0] : 0.0f;
					const float want = g.mode == 1 ? 1.25f : 1.0f;
					ALERT( at_console, "TFNEMESISTEST gravity ratio zombie=%.3f human=%.3f want=%.2f key=%s\n", zr, hr, want, KeyOf( z, tf_speed::kZombiePhysKey ));
					Check( fabsf( zr - want ) < 0.04f, g.mode == 1 ? "gravity: the nemesis's jump during the sprint is 1.25 x as high" : "gravity: a sprinting Classic zombie jumps as high as without it" );
					Check( !h || fabsf( hr - 1.0f ) < 0.04f, "gravity: the human's jump is unchanged while a zombie sprints beside him" );
					Check( !h || fabsf( g.apex[0][0] - g.apex[1][0] ) < 0.04f * g.apex[1][0], "gravity: without the sprint the nemesis and the human jump equally high" );
					GravityFinish();
				}
			}
		}
		return;
	}
	if( g.mode == 3 )
	{
		const bool on = Hold( z );
		if( g.phase == 0 && el > 0.4f && on )
		{
			Launch( z, 0 );
			g.phase = 1;
			g.t0 = now;
			g.prevOk = false;
			return;
		}
		if( g.phase == 0 )
			return;
		const float vz = z->pev->velocity.z;
		if( on )	// the landing (the speed drops to 0) is no switch: only the frames in the air count
			g.prevOk = false;
		if( g.prevOk )
		{
			const float dt = now - g.prevT, step = fabsf( vz - g.prevVz ), allowed = grav * dt * 1.5f + 3.0f;
			if( step > g.maxStep ) g.maxStep = step;
			if( dt > 0.0f && step / ( grav * dt ) > g.maxStepRatio ) g.maxStepRatio = step / ( grav * dt );
			if( step > allowed )
				ALERT( at_console, "TFNEMESISTEST gravity air JOLT t=%.3f dvz=%.1f allowed=%.1f\n", el, vz - g.prevVz, allowed );
		}
		g.prevVz = vz;
		g.prevT = now;
		g.prevOk = !on;
		if( g.phase == 1 && el >= 0.25f )
		{
			const bool ok = tf_zombie_server::TryUseSkill( z ) == tf_zombie_class::SkillResult::Started;
			Check( ok && !( z->pev->flags & FL_ONGROUND ), "gravity-air: the sprint starts in mid-air" );
			ALERT( at_console, "TFNEMESISTEST gravity air start t=%.3f vz=%.1f z=%.1f\n", el, vz, z->pev->origin.z - g.z0[0] );
			g.phase = 2;
		}
		else if( g.phase == 2 && el >= 0.60f )
		{
			tf_zombie_server::EndNemesisSprints( "test" );
			ALERT( at_console, "TFNEMESISTEST gravity air end t=%.3f vz=%.1f z=%.1f\n", el, vz, z->pev->origin.z - g.z0[0] );
			g.phase = 3;
		}
		else if( g.phase == 3 && (( on && el > 1.0f ) || el > 3.0f ))
		{
			ALERT( at_console, "TFNEMESISTEST gravity air maxstep=%.1f (%.2f frames of gravity)\n", g.maxStep, g.maxStepRatio );
			Check( g.maxStepRatio < 1.6f, "gravity-air: the vertical speed is continuous at both switches (no jolt, no hop)" );
			GravityFinish();
		}
		return;
	}
	// 4 death, 5 round
	if( g.phase == 0 )
	{
		if( el > 0.2f )
		{
			const bool ok = tf_zombie_server::TryUseSkill( z ) == tf_zombie_class::SkillResult::Started;
			Check( ok, "gravity-end: the sprint started" );
			g.phase = 1;
			g.t0 = now;
		}
	}
	else if( g.phase == 1 && el > 0.3f )
	{
		Check( !strcmp( KeyOf( z, tf_speed::kZombiePhysKey ), "2s" ), "gravity-end: during the sprint the key is 2s" );
		if( g.mode == 4 )
		{
			z->pev->flags &= ~FL_GODMODE;
			z->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 100000.0f, DMG_GENERIC );
		}
		else
		{
			for( int i = 1; i <= gpGlobals->maxClients; i++ )
				if( CBasePlayer *p = PlayerAt( i ))
					if( p->IsAlive() && tf_zombie_server::IsHuman( p ))
					{
						p->pev->flags &= ~FL_GODMODE;
						p->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 100000.0f, DMG_GENERIC );
					}
			tf_zombie_mode::CheckRound();
		}
		g.phase = 2;
		g.t0 = now;
	}
	else if( g.phase == 2 && el > 0.2f )
	{
		const char *k = KeyOf( z, tf_speed::kZombiePhysKey );
		ALERT( at_console, "TFNEMESISTEST gravity-end %s key=%s alive=%d skill=%d\n", g.mode == 4 ? "death" : "round", k, z->IsAlive() ? 1 : 0, tf_zombie_server::SkillActive( z ) ? 1 : 0 );
		if( g.mode == 4 )
			Check( !z->IsAlive() && !strcmp( k, "0" ), "gravity-end: a nemesis killed during the sprint has key 0 (normal gravity for his body)" );
		else
			Check( z->IsAlive() && !strcmp( k, "2" ) && !tf_zombie_server::SkillActive( z ), "gravity-end: the round end stopped the sprint, key 2 (normal gravity)" );
		GravityFinish();
	}
}

namespace
{
void TestGravity( void )
{
	const char *mode = CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "jump";
	if( !LiveNemesisRound( "gravity: needs a Live Nemesis round after the pick" ))
		return;
	CBasePlayer *z = Pick( true, nullptr );
	CBasePlayer *h = Pick( false, nullptr );
	if( !z || !h )
	{
		Check( false, "gravity: needs a living nemesis and a living human" );
		return;
	}
	GravityRun &g = g_grav;
	g = GravityRun();
	g.mode = !strcmp( mode, "jump" ) ? 1 : !strcmp( mode, "classic" ) ? 2 : !strcmp( mode, "air" ) ? 3 : !strcmp( mode, "death" ) ? 4 : !strcmp( mode, "round" ) ? 5 : 0;
	if( !g.mode )
	{
		Check( false, "gravity: usage tf_test_nemesis gravity <jump|classic|air|death|round> [sv_gravity]" );
		return;
	}
	if( g.mode == 2 )	// the sprinting Classic zombie is the human
	{
		z = h;
		h = Pick( false, z );
		if( !tf_zombie_server::Zombify( z, tf_zombie_class::ClassId::Classic, 2500, "test" ))
		{
			Check( false, "gravity: could not make a Classic zombie" );
			return;
		}
	}
	if( CMD_ARGC() > 3 && atof( CMD_ARGV( 3 )) > 0.0 )
	{
		g.savedG = CVAR_GET_FLOAT( "sv_gravity" );
		CVAR_SET_FLOAT( "sv_gravity", (float)atof( CMD_ARGV( 3 )));
	}
	g.on = true;
	g.z = z->entindex();
	g.h = h ? h->entindex() : 0;
	g.t0 = gpGlobals->time;
	ALERT( at_console, "TFNEMESISTEST gravity %s zombie=%d human=%d sv_gravity=%.0f\n", mode, g.z, g.h, CVAR_GET_FLOAT( "sv_gravity" ));
	Check( true, "gravity: the run started (read the TFNEMESISTEST lines that follow)" );
}


// ---- P15cs.3: tf_test_nemesis radar / radar-human / radar-dead / radar-classic / radar-guard / radar-gun ----
// Each stage reads the last TFRadar message the server wrote to every human client (tf_radar.cpp g_lastSent) and checks it against the rules.
const float kRadarMaxAge = 0.6f;	// the last think (5 Hz) must be this recent

bool HumanClient( const CBasePlayer *p ) { return p && !( p->pev->flags & FL_FAKECLIENT ); }

// the entries of the last message to this client; false when none or stale
bool LastSent( CBasePlayer *c, TFRadarDevEntry *out, int &n, float &age )
{
	float at = 0.0f;
	n = TFRadar_DevLastSent( c->entindex(), out, TFRADAR_MAX_ENTRIES, &at );
	age = gpGlobals->time - at;
	return at > 0.0f && age < kRadarMaxAge;
}

bool TrackedFlags( int flags ) { return flags == TFRADAR_FLAG_SPOTTED; }	// SPOTTED only: never LASTKNOWN, TEAMMATE, MONSTER, BOMB, HOSTAGE

// stage radar: every living nemesis who is a human client holds one live entry for each living human, at his real position, and nothing else of a human
void TestRadar( void )
{
	if( !LiveNemesisRound( "radar: needs a Live Nemesis round after the pick" ))
		return;
	int receivers = 0;
	for( int r = 1; r <= gpGlobals->maxClients; r++ )
	{
		CBasePlayer *c = PlayerAt( r );
		if( !HumanClient( c ) || !c->IsAlive() || !tf_zombie_server::IsNemesis( c ))
			continue;
		receivers++;
		TFRadarDevEntry e[TFRADAR_MAX_ENTRIES];
		int n = 0;
		float age = 0.0f;
		const bool fresh = LastSent( c, e, n, age );
		Check( fresh, "radar: the nemesis got a TFRadar message within the last 0.6 s" );
		int living = 0, tracked = 0, wrong = 0, missing = 0, blocked = 0, otherSide = 0;
		float maxDist = 0.0f, maxErr = 0.0f;
		char ids[160] = "";
		for( int h = 1; h <= gpGlobals->maxClients; h++ )
		{
			CBasePlayer *p = PlayerAt( h );
			if( !p || p == c || !p->IsAlive() || !tf_zombie_server::IsHuman( p ))
				continue;
			living++;
			int found = 0;
			for( int i = 0; i < n; i++ )
				if( e[i].ent == h )
				{
					found++;
					const float dx = e[i].org[0] - p->pev->origin.x, dy = e[i].org[1] - p->pev->origin.y, dz = e[i].org[2] - p->pev->origin.z;
					const float err = sqrtf( dx * dx + dy * dy + dz * dz );
					if( err > maxErr ) maxErr = err;
					// the entry is the position at the think, the human has moved since: allow his speed times the age plus 1 u
					if( !TrackedFlags( e[i].flags ) || err > 1.0f + p->pev->velocity.Length() * ( age + 0.05f ) + 1.0f )
						wrong++;
				}
			if( found != 1 )
				missing++;
			else
				tracked++;
			TraceResult tr;
			UTIL_TraceLine( c->EyePosition(), p->EyePosition(), ignore_monsters, dont_ignore_glass, c->edict(), &tr );
			const float dist = ( p->pev->origin - c->pev->origin ).Length() / 39.37f;
			if( tr.flFraction < 1.0f && tr.pHit != p->edict()) blocked++;
			if( dist > maxDist ) maxDist = dist;
			snprintf( ids + strlen( ids ), sizeof( ids ) - strlen( ids ), "%s%d(%.0fm%s)", *ids ? "," : "", h, dist, ( tr.flFraction < 1.0f && tr.pHit != p->edict()) ? " wall" : "" );
		}
		for( int i = 0; i < n; i++ )
		{
			CBasePlayer *t = PlayerAt( e[i].ent );
			if( t && !tf_zombie_server::IsHuman( t ) && TrackedFlags( e[i].flags ))
				otherSide++;	// a live enemy entry that is not a human
		}
		ALERT( at_console, "TFNEMESISTEST radar receiver=%d humans=%d tracked=%d entries=%d age=%.2f blocked-by-wall=%d farthest=%.1fm max-position-error=%.1fu humans=[%s]\n", r, living, tracked, n, age, blocked, maxDist, maxErr, ids );
		Check( living > 0 && missing == 0 && tracked == living, "radar: one live entry for every living human" );
		Check( wrong == 0, "radar: every live entry is SPOTTED only (no LASTKNOWN, no TEAMMATE) at the human's real position" );
		Check( otherSide == 0, "radar: no live entry of anybody who is not a living human" );
		Check( TFRadar_DevLeakCount() == 0, "radar: the guard dropped nothing (no leak)" );
	}
	if( !receivers )
		Check( false, "radar: needs the host (a human client) to be a living nemesis (tf_dev_nemesis_pick <host index>)" );
}

// stage radar-human: every human client who is not a living nemesis: no living nemesis anywhere in his message, no live enemy entry of a human, no leak; teammates as before
void TestRadarHuman( void )
{
	if( !tf_zombie_server::MatchOn())
	{
		Check( false, "radar-human: needs a Zombie match" );
		return;
	}
	int receivers = 0;
	for( int r = 1; r <= gpGlobals->maxClients; r++ )
	{
		CBasePlayer *c = PlayerAt( r );
		if( !HumanClient( c ) || ( c->IsAlive() && tf_zombie_server::IsNemesis( c )))
			continue;
		receivers++;
		TFRadarDevEntry e[TFRADAR_MAX_ENTRIES];
		int n = 0;
		float age = 0.0f;
		Check( LastSent( c, e, n, age ), "radar-human: the human got a TFRadar message within the last 0.6 s" );
		int nemesisEntries = 0, liveEnemy = 0, teammates = 0, heard = 0, nemesesNear = 0;
		float nearest = 1e9f;
		for( int i = 0; i < n; i++ )
		{
			CBasePlayer *t = PlayerAt( e[i].ent );
			if( t && t->IsAlive() && tf_zombie_server::IsNemesis( t )) nemesisEntries++;
			if( TrackedFlags( e[i].flags )) liveEnemy++;
			if( e[i].flags & TFRADAR_FLAG_TEAMMATE ) teammates++;
			if( e[i].flags & TFRADAR_FLAG_LASTKNOWN ) heard++;
		}
		for( int h = 1; h <= gpGlobals->maxClients; h++ )
		{
			CBasePlayer *t = PlayerAt( h );
			if( t && t->IsAlive() && tf_zombie_server::IsNemesis( t ))
			{
				nemesesNear++;
				const float d = ( t->pev->origin - c->pev->origin ).Length() / 39.37f;
				if( d < nearest ) nearest = d;
			}
		}
		ALERT( at_console, "TFNEMESISTEST radar-human receiver=%d alive=%d entries=%d teammates=%d heard=%d live-enemy=%d nemesis-entries=%d living-nemeses=%d nearest-nemesis=%.1fm\n", r, c->IsAlive() ? 1 : 0, n, teammates, heard, liveEnemy, nemesisEntries, nemesesNear, nemesesNear ? nearest : 0.0f );
		Check( nemesisEntries == 0, "radar-human: no entry holds a living nemesis" );
		Check( liveEnemy == 0, "radar-human: no live enemy entry (SPOTTED without LASTKNOWN)" );
		Check( TFRadar_DevLeakCount() == 0, "radar-human: the guard dropped nothing (no leak)" );
	}
	if( !receivers )
		Check( false, "radar-human: needs a human client who is not a nemesis (tf_dev_nemesis_pick on a bot)" );
}

// stage radar-dead: a human client who is dead or spectating (not alive): no player entry at all, no tracked entry, no nemesis
void TestRadarDead( void )
{
	int receivers = 0;
	for( int r = 1; r <= gpGlobals->maxClients; r++ )
	{
		CBasePlayer *c = PlayerAt( r );
		if( !HumanClient( c ) || c->IsAlive())
			continue;
		receivers++;
		TFRadarDevEntry e[TFRADAR_MAX_ENTRIES];
		int n = 0;
		float age = 0.0f;
		Check( LastSent( c, e, n, age ), "radar-dead: the dead player got a TFRadar message within the last 0.6 s" );
		int players = 0, tracked = 0;
		for( int i = 0; i < n; i++ )
		{
			if( e[i].ent >= 1 && e[i].ent <= gpGlobals->maxClients ) players++;
			if( TrackedFlags( e[i].flags )) tracked++;
		}
		ALERT( at_console, "TFNEMESISTEST radar-dead receiver=%d observer=%d entries=%d player-entries=%d tracked=%d\n", r, Observing( c ) ? 1 : 0, n, players, tracked );
		Check( players == 0 && tracked == 0, "radar-dead: a dead or spectating player's message holds no player entry and no tracked entry" );
		Check( TFRadar_DevLeakCount() == 0, "radar-dead: the guard dropped nothing (no leak)" );
	}
	if( !receivers )
		Check( false, "radar-dead: needs a dead or spectating human client (kill him first: tf_test_kill <n>)" );
}

// stage radar-classic: no client, whatever his state, holds a live tracked entry (a Classic or Survivor round, or no Nemesis round)
void TestRadarNone( const char *what )
{
	int receivers = 0, tracked = 0;
	for( int r = 1; r <= gpGlobals->maxClients; r++ )
	{
		CBasePlayer *c = PlayerAt( r );
		if( !HumanClient( c ))
			continue;
		receivers++;
		TFRadarDevEntry e[TFRADAR_MAX_ENTRIES];
		int n = 0;
		float age = 0.0f;
		LastSent( c, e, n, age );
		for( int i = 0; i < n; i++ )
			if( TrackedFlags( e[i].flags )) tracked++;
	}
	ALERT( at_console, "TFNEMESISTEST %s receivers=%d kind=%s tracked-entries=%d\n", what, receivers, tf_zombie_type::RoundKindWord( tf_zombie_server::RoundKind()), tracked );
	Check( receivers > 0 && tracked == 0, "radar-classic: no live tracked entry in any message of a round that is not a Nemesis round" );
	Check( TFRadar_DevLeakCount() == 0, "radar-classic: the guard dropped nothing (no leak)" );
}

// stage radar-guard: the guard itself. Every human client that is not a living nemesis is handed a message whose teammate, spotted, heard and tracked lists all hold a living nemesis:
// not one entry of him is written (3 probe-leak lines), the real leak counter stays 0
void TestRadarGuard( void )
{
	CBasePlayer *nem = Pick( true, nullptr );
	if( !nem )
	{
		Check( false, "radar-guard: needs a living nemesis" );
		return;
	}
	int probed = 0;
	for( int r = 1; r <= gpGlobals->maxClients; r++ )
	{
		CBasePlayer *c = PlayerAt( r );
		if( !c || ( c->IsAlive() && tf_zombie_server::IsNemesis( c )))	// humans and bots alike: the guard does not look at who the receiver is
			continue;
		probed++;
		const int before = TFRadar_DevProbeLeaks();
		const int held = g_TFRadar.DevProbe( c, nem );
		const int dropped = TFRadar_DevProbeLeaks() - before;
		ALERT( at_console, "TFNEMESISTEST radar-guard receiver=%d alive=%d nemesis=%d entries-holding-him=%d dropped=%d\n", r, c->IsAlive() ? 1 : 0, nem->entindex(), held, dropped );
		Check( held == 0, "radar-guard: no entry of the nemesis is written for a client who is not a living nemesis" );
		// the spotted list never carries a player but the bomb carrier (a pre-existing filter), so a nemesis in it is dropped before the guard: three entries reach the guard
		Check( dropped == 3, "radar-guard: the teammate, heard and tracked entries were each dropped by the guard and logged" );
	}
	Check( probed > 0, "radar-guard: needs a client who is not a living nemesis" );
	Check( TFRadar_DevLeakCount() == 0, "radar-guard: the real leak counter stays 0" );
	CBasePlayer *host = nullptr;
	for( int r = 1; r <= gpGlobals->maxClients && !host; r++ )
		if( HumanClient( PlayerAt( r )) && PlayerAt( r )->IsAlive() && tf_zombie_server::IsNemesis( PlayerAt( r )))
			host = PlayerAt( r );
	if( host && host != nem )
	{
		const int held = g_TFRadar.DevProbe( host, nem );
		ALERT( at_console, "TFNEMESISTEST radar-guard receiver=%d is a living nemesis: entries-holding-the-other-nemesis=%d\n", host->entindex(), held );
		Check( held > 0, "radar-guard: a living nemesis may hold another living nemesis" );
	}
}

// stage radar-gun [nemesis#]: a living nemesis is given a gun (tf_test_give does the same) and fires it for 4 s (his buttons and the real weapon frame, so FireBullets runs and calls the
// radar's shot rule): no human hearer gets a heard-shooter record of him, no human client's message holds him, no leak
struct GunRun { bool on = false; int nem = 0; float t0 = 0.0f; int shotsBefore = 0; } g_gun;

void TestRadarGun( void )
{
	CBasePlayer *nem = ArgOr( 2, true, nullptr );
	if( !nem || !nem->IsAlive() || !tf_zombie_server::IsNemesis( nem ))
	{
		Check( false, "radar-gun: needs a living nemesis" );
		return;
	}
	{
		tf_ghost_server::DevGrantScope devGrant;	// the same scope tf_test_give opens: the Zombie weapon ban stands down
		nem->GiveNamedItem( "weapon_hkusp" );
	}
	nem->SelectItem( "weapon_hkusp", tf_weapon_switch::How::Instant );
	g_gun.on = true;
	g_gun.nem = nem->entindex();
	g_gun.t0 = gpGlobals->time;
	g_gun.shotsBefore = TFRadar_DevNemesisShots();
	ALERT( at_console, "TFNEMESISTEST radar-gun nemesis=%d fires weapon_hkusp for 4 s\n", g_gun.nem );
	Check( true, "radar-gun: the run started (read the TFNEMESISTEST lines that follow)" );
}

void RadarGunFrame( void )
{
	if( !g_gun.on )
		return;
	CBasePlayer *nem = PlayerAt( g_gun.nem );
	if( !nem || !nem->IsAlive())
	{
		g_gun.on = false;
		Check( false, "radar-gun: the nemesis is gone" );
		return;
	}
	const float el = gpGlobals->time - g_gun.t0;
	if( el < 4.0f )
	{
		if( el > 1.6f )	// the gun is drawn
		{
			nem->pev->button |= IN_ATTACK;
			nem->ItemPostFrame();
		}
		return;
	}
	g_gun.on = false;
	nem->pev->button &= ~IN_ATTACK;
	const int shots = TFRadar_DevNemesisShots() - g_gun.shotsBefore;
	int records = 0, humanEntries = 0;
	const float now = gpGlobals->time;
	for( int r = 1; r <= gpGlobals->maxClients; r++ )
	{
		CBasePlayer *c = PlayerAt( r );
		if( !c || c == nem || ( c->IsAlive() && tf_zombie_server::IsNemesis( c )))
			continue;
		float p[3];
		if( g_TFRadar.Book().Classify( r, nem->entindex(), now, 3.0f, p ) == tf_radar_rules::EnemyState::Heard )
			records++;
		if( HumanClient( c ))
		{
			TFRadarDevEntry e[TFRADAR_MAX_ENTRIES];
			int n = 0;
			float age = 0.0f;
			LastSent( c, e, n, age );
			for( int i = 0; i < n; i++ )
				if( e[i].ent == nem->entindex()) humanEntries++;
		}
	}
	CBasePlayerWeapon *w = nem->m_pActiveItem ? dynamic_cast<CBasePlayerWeapon *>( nem->m_pActiveItem->GetWeaponPtr()) : nullptr;
	ALERT( at_console, "TFNEMESISTEST radar-gun nemesis=%d weapon=%s radar-shots=%d heard-records-of-non-nemeses=%d entries-holding-him-in-human-messages=%d\n", g_gun.nem, w ? w->m_pWeaponContext->WeaponLogName() : "none", shots, records, humanEntries );
	Check( shots > 0, "radar-gun: the nemesis really fired (the radar shot rule ran)" );
	Check( records == 0, "radar-gun: no non-nemesis has a heard-shooter record of the firing nemesis" );
	Check( humanEntries == 0, "radar-gun: no human client's message holds the firing nemesis" );
	Check( TFRadar_DevLeakCount() == 0, "radar-gun: the guard dropped nothing (no leak)" );
	ALERT( at_console, "tf_test_nemesis: radar-gun %d passed, %d failed\n", g_passed, g_failed );
}

void Cmd_TestNemesis_f( void )
{
	g_passed = g_failed = 0;
	if( !g_pGameRules )
	{
		ALERT( at_console, "TFNEMESISTEST FAIL no game rules (run it in a map)\n" );
		return;
	}
	const char *stage = CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : "type";
	if( !strcmp( stage, "type" ))
		TestType();
	else if( !strcmp( stage, "pick" ))
		TestPick();
	else if( !strcmp( stage, "heal" ))
		TestHeal();
	else if( !strcmp( stage, "hit" ))
		TestHit();
	else if( !strcmp( stage, "shove" ))
		TestShove();
	else if( !strcmp( stage, "death" ))
		TestDeath();
	else if( !strcmp( stage, "stand" ))
		TestStand();
	else if( !strcmp( stage, "late" ))
		TestLate();
	else if( !strcmp( stage, "wire" ))
		TestWire();
	else if( !strcmp( stage, "god" ))
		TestGod();
	else if( !strcmp( stage, "kill" ))
		TestKill();
	else if( !strcmp( stage, "leave" ))
		TestLeave();
	else if( !strcmp( stage, "gravity" ))
		TestGravity();
	else if( !strcmp( stage, "radar" ))
		TestRadar();
	else if( !strcmp( stage, "radar-human" ))
		TestRadarHuman();
	else if( !strcmp( stage, "radar-dead" ))
		TestRadarDead();
	else if( !strcmp( stage, "radar-classic" ))
		TestRadarNone( "radar-classic" );
	else if( !strcmp( stage, "radar-guard" ))
		TestRadarGuard();
	else if( !strcmp( stage, "radar-gun" ))
		TestRadarGun();
	else if( !strcmp( stage, "classic" ))
		TestKind( tf_zombie_type::RoundKind::Classic, "classic" );
	else if( !strcmp( stage, "survivor" ))
		TestKind( tf_zombie_type::RoundKind::Survivor, "survivor" );
	else
	{
		ALERT( at_console, "usage: tf_test_nemesis <type|pick|heal|hit|shove|death|stand|late|wire|god|kill|leave|gravity|radar|radar-human|radar-dead|radar-classic|radar-guard|radar-gun|classic|survivor>\n" );
		return;
	}
	ALERT( at_console, "tf_test_nemesis: %d passed, %d failed\n", g_passed, g_failed );
}

cvar_t tf_dev_nemesis_pick = { "tf_dev_nemesis_pick", "0", 0 };	// test build: a player index = that player is the first nemesis of the next Nemesis round (0 = random)
cvar_t tf_dev_nemesis_hostout = { "tf_dev_nemesis_hostout", "0", 0 };	// test build (P15cs.4): 1 = every human client (the host) watches the Nemesis rounds as an observer, never a candidate (bot-only evidence matches)
cvar_t tf_dev_nemesis_cmd = { "tf_dev_nemesis_cmd", "", 0 };	// test build: a console text that runs at the pick of a Nemesis round (evidence runs: screenshots at the right moment)
}

void TF_Nemesis_RegisterTest( void )
{
	CVAR_REGISTER( &tf_dev_nemesis_pick );
	CVAR_REGISTER( &tf_dev_nemesis_hostout );
	CVAR_REGISTER( &tf_dev_nemesis_cmd );
	g_engfuncs.pfnAddServerCommand( "tf_test_nemesis", Cmd_TestNemesis_f );
}
#endif // TF_DEV_TESTS
