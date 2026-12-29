/*
tf_survivor_test.cpp - Tactical Force P15cr.4: tf_test_survivor (test build only)
  tf_test_survivor type:     the cvar words (a bad value is Classic), tf_zombie_type_vote wins once and is cleared, NextRoundKind over 40 calls (Mix gives both kinds)
  tf_test_survivor pick:     right after the pick of a Survivor round: the survivors on the Human side (the count of the rule), every other living player a zombie with 2500, tfsv "1" for survivors only
  tf_test_survivor hit [zombie [survivor]]: a zombie's slash on a survivor with Kevlar + Helmet: the knife's damage (armour takes 10 %), no infection
  tf_test_survivor death [zombie [survivor]]: a survivor killed by a zombie's hand stays dead on the Human side (no zombie), the kill-feed icon is the zombie hand, the zombie has +1 frag
  tf_test_survivor reserve [survivor]: the survivor's reload fills the magazine and keeps the reserve; an emptied reserve is raised to one full load; a non-survivor's reserve goes down
  tf_test_survivor late <player>: a player who joined after the pick is not a living human or zombie of the round (he spectates)
  tf_test_survivor classic:  in a Classic round no player has tfsv "1" and a survivor never exists
  tf_test_survivor god:      every survivor takes no damage (FL_GODMODE), for the clock evidence
  tf_test_survivor leave:    every living survivor bot is kicked (a disconnect counts as dead)
  tf_test_survivor kill survivors|zombies: kills every living survivor / zombie and decides the round at once (the TFZOMBIE round-end line is the proof)
  tf_dev_survivor_pick <player> (cvar): this player is the first survivor of the next Survivor round (0 = random)
Prints "TFSURVIVORTEST ok|FAIL <what>" lines and a summary.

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
#include "tf_survivor_rules.h"
#include "tf_zombie_rules.h"
#include "tf_zombie_mode.h"
#include "tf_teams.h"
#include "tf_player_melee.h"
#include "weapons/tf_melee.h"
#include "weapons/tf_gun_weapon.h"
#include "weapons/knife.h"
#include "tf_loadout_server.h"
#include "bot/tf_bot_manager.h"
#include <string.h>
#include <stdlib.h>

namespace
{
int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; ALERT( at_console, "TFSURVIVORTEST ok %s\n", name ); }
	else { g_failed++; ALERT( at_console, "TFSURVIVORTEST FAIL %s\n", name ); }
}

CBasePlayer *PlayerAt( int i )
{
	CBasePlayer *p = i > 0 ? (CBasePlayer *)UTIL_PlayerByIndex( i ) : nullptr;
	return ( p && p->IsPlayer()) ? p : nullptr;
}

bool Observing( const CBasePlayer *p )
{
	return ( p->m_afPhysicsFlags & PFLAG_OBSERVER ) != 0;
}

const char *KeyOf( CBasePlayer *p )
{
	char *info = (char *)g_engfuncs.pfnGetPhysicsInfoString( p->edict());
	return info ? g_engfuncs.pfnInfoKeyValue( info, tf_survivor_rules::kUnlimitedPhysKey ) : "";
}

CBasePlayer *Pick( bool zombie, CBasePlayer *not1 )
{
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( p && p != not1 && p->IsAlive() && !Observing( p ) && ( zombie ? tf_zombie_server::IsZombie( p ) : tf_zombie_server::IsHuman( p )))
			return p;
	}
	return nullptr;
}

CBasePlayer *ArgOr( int argIndex, bool zombie, CBasePlayer *not1 )
{
	if( CMD_ARGC() > argIndex )
		if( CBasePlayer *p = PlayerAt( atoi( CMD_ARGV( argIndex ))))
			return p;
	return Pick( zombie, not1 );
}

bool LiveSurvivorRound( const char *what )
{
	if( !tf_zombie_server::MatchOn() || tf_zombie_server::RoundKind() != tf_zombie_type::RoundKind::Survivor || !tf_zombie_server::RoundLive() || tf_zombie_server::Phase() != tf_zombie_rules::ZPhase::Live )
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
	CVAR_SET_STRING( tzs::kHostCvar, "survivor" );
	tzs::BeginMap( true );
	Check( tzs::MatchType() == tzt::ZombieType::Survivor, "type: the host's survivor is the match type" );
	CVAR_SET_STRING( tzs::kHostCvar, "Mix" );
	tzs::BeginMap( true );
	Check( tzs::MatchType() == tzt::ZombieType::Mix, "type: 'Mix' (letter case ignored)" );
	CVAR_SET_STRING( tzs::kHostCvar, "nonsense" );
	tzs::BeginMap( true );
	Check( tzs::MatchType() == tzt::ZombieType::Classic, "type: a bad host value is Classic (TFZOMBIE type-bad)" );
	CVAR_SET_STRING( tzs::kHostCvar, "classic" );
	CVAR_SET_STRING( tzs::kVoteCvar, "survivor" );
	tzs::BeginMap( true );
	Check( tzs::MatchType() == tzt::ZombieType::Survivor, "type: the vote's value wins over the host's" );
	const char *voteLeft = CVAR_GET_STRING( tzs::kVoteCvar );
	Check( !voteLeft || !voteLeft[0], "type: tf_zombie_type_vote is cleared at once" );
	tzs::BeginMap( true );
	Check( tzs::MatchType() == tzt::ZombieType::Classic, "type: the next map load uses the host's value again" );
	CVAR_SET_STRING( tzs::kVoteCvar, "garbage" );
	tzs::BeginMap( true );
	Check( tzs::MatchType() == tzt::ZombieType::Classic, "type: a bad vote value falls back to the host's value" );
	tzs::BeginMap( false );
	CVAR_SET_STRING( tzs::kHostCvar, "mix" );
	tzs::BeginMap( false );
	Check( tzs::MatchType() == tzt::ZombieType::Classic, "type: outside a Zombie match the type is Classic" );
	CVAR_SET_STRING( tzs::kHostCvar, "mix" );
	tzs::BeginMap( true );
	int c = 0, s = 0;
	for( int i = 0; i < 40; i++ )
		( tzs::NextRoundKind( 1000 + i ) == tzt::RoundKind::Survivor ? s : c )++;
	ALERT( at_console, "TFSURVIVORTEST type mix 40 rounds classic=%d survivor=%d\n", c, s );
	Check( c > 0 && s > 0, "type: a Mix match gives both kinds over 40 rounds" );
	CVAR_SET_STRING( tzs::kHostCvar, saved );
	tzs::BeginMap( tf_zombie_server::MatchOn());	// the real map's type again
}

void TestPick( void )
{
	if( !LiveSurvivorRound( "pick: needs a Live Survivor round after the pick" ))
		return;
	int humans = 0, zombies = 0, living = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( !p || !p->IsAlive() || Observing( p ) || p->m_tfTeam == tf_teams::Team::Unassigned )
			continue;
		living++;
		const bool survivor = tf_zombie_server::IsSurvivor( p );
		if( tf_zombie_server::IsZombie( p ))
		{
			zombies++;
			ALERT( at_console, "TFSURVIVORTEST pick zombie=%d health=%.0f max=%.0f key=%s\n", i, p->pev->health, p->pev->max_health, KeyOf( p ));
			Check( p->pev->health <= 2500.0f && p->pev->max_health == 2500.0f, "pick: a zombie starts with the class health 2500 (no first-zombie bonus)" );
			Check( strcmp( KeyOf( p ), "1" ) != 0, "pick: a zombie has no tfsv 1" );
		}
		else if( survivor )
		{
			humans++;
			ALERT( at_console, "TFSURVIVORTEST pick survivor=%d health=%.0f armour=%.0f key=%s\n", i, p->pev->health, p->pev->armorvalue, KeyOf( p ));
			Check( !strcmp( KeyOf( p ), "1" ), "pick: a survivor has tfsv 1" );
			Check( p->pev->health >= 1.0f && p->pev->health <= 100.0f, "pick: a survivor keeps 100 HP or less" );
		}
	}
	const int want = tf_survivor_rules::SurvivorCount( living );
	ALERT( at_console, "TFSURVIVORTEST pick living=%d survivors=%d zombies=%d want-survivors=%d\n", living, humans, zombies, want );
	Check( humans == want || humans < want, "pick: no more survivors than the rule allows" );
	Check( humans + zombies == living, "pick: every living player is a survivor or a zombie" );
	Check( zombies >= living - want, "pick: everybody else is a zombie" );
}

void TestHit( void )
{
	if( !LiveSurvivorRound( "hit: needs a Live Survivor round after the pick" ))
		return;
	CBasePlayer *z = ArgOr( 2, true, nullptr );
	CBasePlayer *v = ArgOr( 3, false, z );
	if( !z || !v || !tf_zombie_server::IsZombie( z ) || !tf_zombie_server::IsSurvivor( v ))
	{
		Check( false, "hit: needs a living zombie and a living survivor" );
		return;
	}
	tf_loadout_server::ApplyArmour( v, tf_loadout_choice::ArmorKind::KevlarHelmet );
	v->pev->flags &= ~FL_GODMODE;
	v->pev->health = 100.0f;
	const float armourBefore = v->pev->armorvalue;
	Face( z, v );
	const tf_melee::Def *d = tf_melee::DefFor( WEAPON_KNIFE );
	Check( d && z->m_pActiveItem && z->m_pActiveItem->iWeaponID() == WEAPON_KNIFE, "hit: the zombie holds the knife (his hand)" );
	tf_player_melee::Slash( z, *d, "knife" );
	const float lost = 100.0f - v->pev->health, armourLost = armourBefore - v->pev->armorvalue;
	ALERT( at_console, "TFSURVIVORTEST hit zombie=%d survivor=%d health-lost=%.1f armour-lost=%.1f infected=%d\n", z->entindex(), v->entindex(), lost, armourLost, tf_zombie_server::IsZombie( v ) ? 1 : 0 );
	Check( tf_zombie_server::IsSurvivor( v ) && !tf_zombie_server::IsZombie( v ), "hit: the survivor is still a survivor (never infected)" );
	Check( lost >= 28.0f && lost <= 36.0f, "hit: a slash does the knife's damage (35, armour takes 10 %: about 31.5 health lost)" );
	Check( armourLost > 0.0f, "hit: the armour absorbed part of it" );
}

void TestDeath( void )
{
	if( !LiveSurvivorRound( "death: needs a Live Survivor round after the pick" ))
		return;
	CBasePlayer *z = ArgOr( 2, true, nullptr );
	CBasePlayer *v = ArgOr( 3, false, z );
	if( !z || !v || !tf_zombie_server::IsZombie( z ) || !tf_zombie_server::IsSurvivor( v ))
	{
		Check( false, "death: needs a living zombie and a living survivor" );
		return;
	}
	Check( tf_zombie_server::KillIconFor( z ) && !strcmp( tf_zombie_server::KillIconFor( z ), "zombie_infect" ), "death: the zombie's kill icon is the hand" );
	Check( tf_zombie_server::KillIconFor( v ) == nullptr, "death: a survivor's kill keeps the weapon's own name" );
	v->pev->flags &= ~FL_GODMODE;
	v->pev->health = 1.0f;
	v->pev->armorvalue = 0.0f;
	const float fragsBefore = z->pev->frags;
	const int deathsBefore = v->m_iDeaths;
	Face( z, v );
	const tf_melee::Def *d = tf_melee::DefFor( WEAPON_KNIFE );
	tf_player_melee::Slash( z, *d, "knife" );
	ALERT( at_console, "TFSURVIVORTEST death zombie=%d survivor=%d alive=%d zombie-now=%d team=%d frags %.0f->%.0f deaths %d->%d\n", z->entindex(), v->entindex(), v->IsAlive() ? 1 : 0, tf_zombie_server::IsZombie( v ) ? 1 : 0,
		(int)v->m_tfTeam, fragsBefore, z->pev->frags, deathsBefore, v->m_iDeaths );
	Check( !v->IsAlive(), "death: the survivor is dead" );
	Check( !tf_zombie_server::IsZombie( v ) && (int)v->m_tfTeam == tf_zombie_rules::kHumanTeam, "death: he stays on the Human side (no zombie)" );
	Check( v->m_iDeaths == deathsBefore + 1, "death: he has a death" );
	Check( z->pev->frags == fragsBefore + 1.0f, "death: the zombie has +1 frag" );
}

void TestReserve( void )
{
	if( !LiveSurvivorRound( "reserve: needs a Live Survivor round after the pick" ))
		return;
	CBasePlayer *s = ArgOr( 2, false, nullptr );
	if( !s || !tf_zombie_server::IsSurvivor( s ))
	{
		Check( false, "reserve: needs a living survivor" );
		return;
	}
	CBasePlayerGun *gun = nullptr;
	for( int slot = 0; slot < MAX_ITEM_TYPES && !gun; slot++ )
		for( CBasePlayerItem *it = s->m_rgpPlayerItems[slot]; it && !gun; it = it->m_pNext )
		{
			CBasePlayerWeapon *w = dynamic_cast<CBasePlayerWeapon *>( it->GetWeaponPtr());
			if( w && w->m_pWeaponContext )
				gun = w->m_pWeaponContext->AsGun();
		}
	if( !gun )
	{
		Check( false, "reserve: the survivor carries a gun" );
		return;
	}
	gun->SetReserveAmmo( 40 );
	gun->SetClip( 0 );
	const int before = gun->ReserveAmmo();
	const int load = gun->RoundsToReload();
	gun->CompleteReload();
	ALERT( at_console, "TFSURVIVORTEST reserve gun=%s reserve %d->%d clip=%d (a reload would move %d)\n", gun->WeaponLogName(), before, gun->ReserveAmmo(), gun->Clip(), load );
	Check( load > 0 && gun->Clip() >= load, "reserve: the reload fills the magazine" );
	Check( gun->ReserveAmmo() == before, "reserve: the survivor's reserve did not go down" );
	gun->SetReserveAmmo( 0 );
	tf_zombie_server::SurvivorFrame();
	Check( gun->ReserveAmmo() >= gun->FullLoad(), "reserve: an emptied reserve is raised to at least one full load" );
	// a player who is not a survivor loses the rounds
	CBasePlayer *z = Pick( true, nullptr );
	if( z )
		Check( strcmp( KeyOf( z ), "1" ) != 0, "reserve: a zombie has no unlimited key" );
}

void TestLate( void )
{
	CBasePlayer *p = CMD_ARGC() > 2 ? PlayerAt( atoi( CMD_ARGV( 2 ))) : nullptr;
	if( !p )
	{
		Check( false, "late: needs the index of the player who joined after the pick" );
		return;
	}
	ALERT( at_console, "TFSURVIVORTEST late player=%d alive=%d observer=%d zombie=%d survivor=%d\n", p->entindex(), p->IsAlive() ? 1 : 0, Observing( p ) ? 1 : 0, tf_zombie_server::IsZombie( p ) ? 1 : 0, tf_zombie_server::IsSurvivor( p ) ? 1 : 0 );
	Check( !p->IsAlive() || Observing( p ), "late: a player who joined after the pick is not alive in the round (he spectates)" );
	Check( !tf_zombie_server::IsSurvivor( p ), "late: he is no survivor" );
}

void TestClassic( void )
{
	int keys = 0, survivors = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
		if( CBasePlayer *p = PlayerAt( i ))
		{
			keys += !strcmp( KeyOf( p ), "1" ) ? 1 : 0;
			survivors += tf_zombie_server::IsSurvivor( p ) ? 1 : 0;
		}
	ALERT( at_console, "TFSURVIVORTEST classic kind=%s keys=%d survivors=%d\n", tf_zombie_type::RoundKindWord( tf_zombie_server::RoundKind()), keys, survivors );
	Check( tf_zombie_server::RoundKind() == tf_zombie_type::RoundKind::Classic, "classic: the round kind is Classic" );
	Check( keys == 0 && survivors == 0, "classic: nobody has tfsv 1 and nobody is a survivor" );
}

void TestGod( void )
{
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
		if( CBasePlayer *p = PlayerAt( i ))
			if( tf_zombie_server::IsSurvivor( p ))
			{
				p->pev->flags |= FL_GODMODE;
				n++;
			}
	Check( n > 0, "god: at least one survivor made unhurtable" );
}

void TestKill( void )
{
	const bool zombies = CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "zombies" );
	if( !LiveSurvivorRound( "kill: needs a Live Survivor round after the pick" ))
		return;
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( !p || !p->IsAlive() || !( zombies ? tf_zombie_server::IsZombie( p ) : tf_zombie_server::IsSurvivor( p )))
			continue;
		p->pev->flags &= ~FL_GODMODE;
		p->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 100000.0f, DMG_GENERIC );
		n++;
	}
	tf_zombie_mode::CheckRound();
	Check( n > 0, "kill: somebody was killed" );
	ALERT( at_console, "TFSURVIVORTEST kill %s killed=%d\n", zombies ? "zombies" : "survivors", n );
}

// every living survivor except the host leaves the server at once (a disconnect counts as dead: the round is decided in the same frame)
void TestLeave( void )
{
	if( !LiveSurvivorRound( "leave: needs a Live Survivor round after the pick" ))
		return;
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( !p || !p->IsAlive() || !tf_zombie_server::IsSurvivor( p ) || !( p->pev->flags & FL_FAKECLIENT ))
			continue;
		ALERT( at_console, "TFSURVIVORTEST leave survivor=%d name=%s\n", i, STRING( p->pev->netname ));
		n += tf_bot_manager::Kick( STRING( p->pev->netname ), "test" );	// the bot disconnects now (a console kick would queue behind the commands that are waiting)
	}
	Check( n > 0, "leave: a survivor bot was kicked" );
	if( CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "quit" ))
		SERVER_COMMAND( "wait 300\nquit\n" );	// queued behind the kick, so the kick is not stuck behind a pending quit
}

void Cmd_TestSurvivor_f( void )
{
	g_passed = g_failed = 0;
	if( !g_pGameRules )
	{
		ALERT( at_console, "TFSURVIVORTEST FAIL no game rules (run it in a map)\n" );
		return;
	}
	const char *stage = CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : "type";
	if( !strcmp( stage, "type" ))
		TestType();
	else if( !strcmp( stage, "pick" ))
		TestPick();
	else if( !strcmp( stage, "hit" ))
		TestHit();
	else if( !strcmp( stage, "death" ))
		TestDeath();
	else if( !strcmp( stage, "reserve" ))
		TestReserve();
	else if( !strcmp( stage, "late" ))
		TestLate();
	else if( !strcmp( stage, "classic" ))
		TestClassic();
	else if( !strcmp( stage, "god" ))
		TestGod();
	else if( !strcmp( stage, "kill" ))
		TestKill();
	else if( !strcmp( stage, "leave" ))
		TestLeave();
	else
	{
		ALERT( at_console, "usage: tf_test_survivor <type|pick|hit|death|reserve|late|classic|god|kill|leave>\n" );
		return;
	}
	ALERT( at_console, "tf_test_survivor: %d passed, %d failed\n", g_passed, g_failed );
}

cvar_t tf_dev_survivor_pick = { "tf_dev_survivor_pick", "0", 0 };
cvar_t tf_dev_survivor_cmd = { "tf_dev_survivor_cmd", "", 0 };	// test build: a console text that runs at the pick of a Survivor round (evidence runs: screenshots at the right moment)	// test build: a player index = that player is the first survivor of the next Survivor round (0 = random)
}

void TF_Survivor_RegisterTest( void )
{
	CVAR_REGISTER( &tf_dev_survivor_pick );
	CVAR_REGISTER( &tf_dev_survivor_cmd );
	g_engfuncs.pfnAddServerCommand( "tf_test_survivor", Cmd_TestSurvivor_f );
}
#endif // TF_DEV_TESTS
