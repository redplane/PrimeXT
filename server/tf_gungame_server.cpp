/*
tf_gungame_server.cpp - Tactical Force P15cz.1: the Gun game on the server (see tf_gungame_server.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "gamerules.h"
#include "tf_mode.h"
#include "tf_gungame_server.h"
#include "tf_loadout_server.h"
#include "tf_magazines_server.h"
#include "tf_vip_server.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_weapon_switch.h"
#include "weapons/tf_ammo.h"
#include "weapons/tf_magazines.h"
#include <string.h>
#include <stdio.h>

namespace tf_gungame_server
{
namespace
{
cvar_t tf_deathmatch_type_cvar = { "tf_deathmatch_type", "default", FCVAR_SERVER };	// default | gungame (task 79 adds random)
#ifdef TF_DEV_TESTS
cvar_t tf_dev_gungame_force_cvar = { "tf_dev_gungame_force", "", 0 };	// a weapon class: every draw returns it when it is in the pool
#endif

bool g_match = false;
tf_deathmatch_type::DeathmatchType g_type = tf_deathmatch_type::kDefaultType;
int g_pool[tf_gungame_rules::kMaxPool];
int g_poolN = 0;
int g_last[33] = {};		// the weapon id of the player's last draw
#ifdef TF_DEV_TESTS
int g_rollTrace[16] = {};		// test build: the weapon ids of the last Frame's chained draws
int g_rollTraceN = 0;
#endif
unsigned char g_pending[33] = {};	// rolls queued by counting kills
bool g_inKnife[33] = {};	// the slot was last equipped knife only (for the log of a stage change)

int Slot( const CBasePlayer *pl )
{
	const int i = pl ? const_cast<CBasePlayer *>( pl )->entindex() : 0;
	return ( i > 0 && i < 33 ) ? i : -1;
}

bool IsBot( const CBasePlayer *pl ) { return pl && FBitSet( pl->pev->flags, FL_FAKECLIENT ); }

const char *ClassOf( int weaponId )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( weaponId );
	return e ? e->classname : "none";
}

bool HasPoolGun( CBasePlayer *pl )
{
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
		{
			const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( it->iWeaponID());
			if( e && tf_gungame_rules::PoolClass( e->weaponClass ))
				return true;
		}
	return false;
}

int DrawOne( int lastId )
{
	bool forced = false;
#ifdef TF_DEV_TESTS
	if( tf_dev_gungame_force_cvar.string && *tf_dev_gungame_force_cvar.string )
	{
		const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( tf_dev_gungame_force_cvar.string );
		if( e )
			for( int i = 0; i < g_poolN; i++ )
				if( g_pool[i] == e->weaponId )
					return e->weaponId;
	}
#endif
	const int id = tf_gungame_rules::Draw( g_pool, g_poolN, lastId, RANDOM_FLOAT( 0.0f, 0.999999f ), forced );
	if( forced )
		ALERT( at_console, "TFGUNGAME repeat-forced weapon=%s\n", ClassOf( id ));
	if( id < 0 )
		ALERT( at_console, "TFGUNGAME pool-empty\n" );
	return id;
}

int AmmoIndexOf( int weaponId )
{
	if( weaponId <= 0 )
		return -1;
	const char *a = CBaseWeaponContext::ItemInfoArray[weaponId].pszAmmo1;
	return a ? CBasePlayer::GetAmmoIndex( a ) : -1;
}

// the one re-equip: strip, the knife, and (gun stage) the gun with its spare; the gun or the knife in hand at once
void Reequip( CBasePlayer *pl, const char *why, bool knifeOnly, int weaponId )
{
	const int s = Slot( pl );
	if( s < 0 )
		return;
	tf_loadout_server::Strip( pl, why );
	tf_magazines_server::BeginGunGame( pl );
	tf_loadout_server::ApplyArmour( pl, tf_loadout_choice::ArmorKind::None );
	const char *melee = tf_loadout_choice::DefaultMelee()->classname;
	const char *gun = nullptr;
	{
		tf_vip_server::GrantScope grant;
		tf_magazines_server::EquipScope scope( pl );
		tf_loadout_server::TF_GiveLoadoutItem( pl, melee );
		if( !knifeOnly && weaponId > 0 )
		{
			const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( weaponId );
			if( e && tf_loadout_server::TF_GiveLoadoutItem( pl, e->classname ))
			{
				gun = e->classname;
				tf_magazines_server::GiveSpare( pl, e->classname );
			}
		}
	}
	const char *hand = gun ? gun : melee;
	pl->SelectItem( hand, tf_weapon_switch::How::Instant );
	g_inKnife[s] = gun == nullptr;
	if( gun )
		g_last[s] = weaponId;
	int score = 0, limit = 0;
	tf_mode::Active()->GunGameStanding( pl, score, limit );
	const int idx = AmmoIndexOf( gun ? weaponId : 0 );
	const char *type = idx >= 0 ? CBaseWeaponContext::AmmoInfoArray[idx].pszName : "none";
	ALERT( at_console, "TFGUNGAME equip player=%d why=%s stage=%s weapon=%s last=%s score=%d limit=%d reserve=%d carry=%d\n", pl->entindex(), why, gun ? "gun" : "knife", hand,
		ClassOf( g_last[s] ), score, limit, idx >= 0 ? pl->m_rgAmmo[idx] : 0, idx >= 0 ? pl->m_tfAmmoLimit[idx] : 0 );
	if( gun && idx >= 0 )
		ALERT( at_console, "TFGUNGAME carry weapon=%s type=%s limit=%d reserve=%d\n", gun, type, pl->m_tfAmmoLimit[idx], pl->m_rgAmmo[idx] );
}
}

void RegisterCvars( void )
{
	CVAR_REGISTER( &tf_deathmatch_type_cvar );
#ifdef TF_DEV_TESTS
	CVAR_REGISTER( &tf_dev_gungame_force_cvar );
	RegisterDevCommands();
#endif
}

void BeginMap( const tf_game_mode::Resolution &res )
{
	memset( g_last, 0, sizeof( g_last ));
	memset( g_pending, 0, sizeof( g_pending ));
	memset( g_inKnife, 0, sizeof( g_inKnife ));
	g_match = false;
	g_type = tf_deathmatch_type::kDefaultType;
	g_poolN = 0;
	const char *text = tf_deathmatch_type_cvar.string ? tf_deathmatch_type_cvar.string : "";
	tf_deathmatch_type::DeathmatchType t = tf_deathmatch_type::kDefaultType;
	const char *why = "host";
	if( !tf_deathmatch_type::FromWord( text, t ) && *text )
	{
		why = "bad-host";
		ALERT( at_console, "TFGUNGAME type-bad value=\"%s\"\n", text );
	}
	const bool applies = gpGlobals->deathmatch && tf_deathmatch_type::AppliesTo( res.mode );
	if( applies && t == tf_deathmatch_type::DeathmatchType::GunGame )
	{
		g_match = true;
		g_type = t;
		g_poolN = tf_gungame_rules::BuildPool( g_pool, tf_gungame_rules::kMaxPool );
		char list[1024] = "";
		for( int i = 0; i < g_poolN; i++ )
		{
			strncat( list, i ? "," : "", sizeof( list ) - strlen( list ) - 1 );
			strncat( list, ClassOf( g_pool[i] ), sizeof( list ) - strlen( list ) - 1 );
		}
		ALERT( at_console, "TFGUNGAME pool n=%d list=%s\n", g_poolN, list );
	}
	ALERT( at_console, "TFGUNGAME type=%s why=%s match=%s mode=%s\n", tf_deathmatch_type::Word( g_match ? g_type : tf_deathmatch_type::kDefaultType ), why, g_match ? "on" : "off",
		tf_game_mode::Name( res.mode ));
}

bool MatchOn( void ) { return g_match; }

tf_deathmatch_type::DeathmatchType MatchType( void ) { return g_match ? g_type : tf_deathmatch_type::kDefaultType; }

bool KnifeStage( const CBasePlayer *pl )
{
	ITfGameMode *m = tf_mode::Active();
	int score = 0, limit = 0;
	return g_match && m && m->GunGameStanding( pl, score, limit ) && tf_gungame_rules::InKnifeStage( score, limit );
}

void EquipSpawn( CBasePlayer *pl, const char *why )
{
	const int s = Slot( pl );
	if( s < 0 )
		return;
	g_pending[s] = 0;
	bool knife = KnifeStage( pl );
	const char *reason = why;
	if( !knife && tf_loadout_server::CurrentMapRule() == tf_map_loadout::MapRule::MeleeOnly )
	{
		knife = true;
		reason = "melee-only-map";
	}
	Reequip( pl, reason, knife, knife ? 0 : DrawOne( g_last[s] ));
}

void OnKill( CBasePlayer *killer, const tf_gungame_rules::KillVerdict &v )
{
	const int s = Slot( killer );
	if( s < 0 || !g_match || !v.counts || !v.reroll )
		return;
	if( g_pending[s] < tf_gungame_rules::kMaxPendingRolls )
		g_pending[s]++;
}

void OnDeath( CBasePlayer *victim )
{
	const int s = Slot( victim );
	if( s >= 0 )
		g_pending[s] = 0;
}

void OnMatchStart( void )
{
	memset( g_pending, 0, sizeof( g_pending ));
	memset( g_inKnife, 0, sizeof( g_inKnife ));
}

void OnDisconnect( CBasePlayer *pl )
{
	const int s = Slot( pl );
	if( s < 0 )
		return;
	g_last[s] = 0;
	g_pending[s] = 0;
	g_inKnife[s] = false;
}

void Frame( void )
{
	if( !g_match )
		return;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !pl || !pl->IsPlayer() || !pl->IsAlive())
			continue;
		if( KnifeStage( pl ))
		{
			g_pending[i] = 0;
			if( HasPoolGun( pl ))
			{
				int score = 0, limit = 0;
				tf_mode::Active()->GunGameStanding( pl, score, limit );
				ALERT( at_console, "TFGUNGAME knife-stage player=%d who=%s score=%d limit=%d\n", i, tf_mode::Active()->HasTeams() ? "team" : "player", score, limit );
				Reequip( pl, "knife-stage", true, 0 );
			}
			continue;
		}
		if( g_pending[i] == 0 )
			continue;
		const int n = g_pending[i];
		g_pending[i] = 0;
		int id = g_last[i];
#ifdef TF_DEV_TESTS
		g_rollTraceN = 0;
#endif
		for( int k = 1; k <= n; k++ )
		{
			const int prev = id;
			id = DrawOne( id );
#ifdef TF_DEV_TESTS
			if( g_rollTraceN < 16 )
				g_rollTrace[g_rollTraceN++] = id;
#endif
			ALERT( at_console, "TFGUNGAME roll player=%d n=%d/%d weapon=%s last=%s\n", i, k, n, ClassOf( id ), ClassOf( prev ));
		}
		if( tf_loadout_server::CurrentMapRule() == tf_map_loadout::MapRule::MeleeOnly )
			Reequip( pl, "melee-only-map", true, 0 );
		else
			Reequip( pl, "roll", false, id );
	}
}

int LastGun( int slot ) { return slot > 0 && slot < 33 ? g_last[slot] : 0; }
}

#ifdef TF_DEV_TESTS
extern entvars_t *g_pevLastInflictor;

namespace tf_gungame_server
{
namespace
{
int g_pass = 0, g_fail = 0;
const char *g_stage = "";

void Check( bool ok, const char *name )
{
	( ok ? g_pass : g_fail )++;
	ALERT( at_console, "%s tf_test_gungame %s %s\n", ok ? "PASS" : "FAIL", g_stage, name );
}

CBasePlayer *Player( int i ) { CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i ); return p && p->IsPlayer() ? p : nullptr; }

int ActiveId( CBasePlayer *p ) { return p->m_pActiveItem ? p->m_pActiveItem->iWeaponID() : 0; }

int CountPoolGuns( CBasePlayer *p )
{
	int n = 0;
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = p->m_rgpPlayerItems[t]; it; it = it->m_pNext )
		{
			const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( it->iWeaponID());
			if( e && tf_gungame_rules::PoolClass( e->weaponClass ))
				n++;
		}
	return n;
}

int CountItems( CBasePlayer *p )
{
	int n = 0;
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = p->m_rgpPlayerItems[t]; it; it = it->m_pNext )
			n++;
	return n;
}

bool IsPoolId( int id )
{
	for( int i = 0; i < g_poolN; i++ )
		if( g_pool[i] == id )
			return true;
	return false;
}

bool FfaMode( void ) { return tf_mode::Active() && tf_mode::Active()->Kind() == tf_game_mode::Mode::FreeForAll; }

void Revive( CBasePlayer *p )
{
	p->pev->health = 100;
	p->pev->deadflag = DEAD_NO;
	p->pev->takedamage = DAMAGE_AIM;
	p->Spawn();
}

// the killer kills the victim through the real Killed -> PlayerKilled path with the real inflictor (his own entvars, as a bullet or a knife); killer null = the world
void Kill( CBasePlayer *killer, CBasePlayer *victim )
{
	if( !victim->IsAlive())
		Revive( victim );
	victim->pev->health = 0;
	entvars_t *k = killer ? killer->pev : VARS( INDEXENT( 0 ));
	g_pevLastInflictor = k;
	victim->Killed( k, GIB_NEVER );
	g_pevLastInflictor = nullptr;
}

int Score( CBasePlayer *p ) { int s = 0, l = 0; tf_mode::Active()->GunGameStanding( p, s, l ); return s; }
int Limit( CBasePlayer *p ) { int s = 0, l = 0; tf_mode::Active()->GunGameStanding( p, s, l ); return l; }

// the player's standing (frags in FFA, his team's kills in TDM; the other team 0)
void SetScore( CBasePlayer *p, int score )
{
	if( FfaMode())
	{
		p->pev->frags = (float)score;
		return;
	}
	tf_mode::Active()->DevGunGameSetScores( p->m_tfTeam == tf_teams::Team::Rebel ? score : 0, p->m_tfTeam == tf_teams::Team::SpecialForce ? score : 0 );
}

CBasePlayer *Bot( int nth, int team, bool sameTeam, CBasePlayer *than )
{
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = Player( i );
		if( !p || p == than || !IsBot( p ))
			continue;
		if( team >= 0 && ( (int)p->m_tfTeam == team ) != sameTeam )
			continue;
		if( n++ == nth )
			return p;
	}
	return nullptr;
}

bool KnifeOnly( CBasePlayer *p )
{
	return CountPoolGuns( p ) == 0 && CountItems( p ) == 1 && p->HasNamedPlayerItem( "weapon_knife" ) && p->m_pActiveItem && !strcmp( STRING( p->m_pActiveItem->pev->classname ), "weapon_knife" );
}

bool AllLimitsZero( CBasePlayer *p )
{
	for( int i = 0; i < tf_ammo::Count(); i++ )
	{
		const tf_ammo::AmmoType &a = tf_ammo::At( i );
		const int idx = CBasePlayer::GetAmmoIndex( a.name );
		if( !a.isGrenade && idx >= 0 && idx < MAX_AMMO_SLOTS && ( p->m_tfAmmoLimit[idx] != 0 || p->m_rgAmmo[idx] != 0 ))
			return false;
	}
	return true;
}

void ToGunStage( CBasePlayer *h )
{
	SetScore( h, 0 );
	Revive( h );	// a fresh spawn: the knife and a gun
}

void StageSpawn( CBasePlayer *h )
{
	Check( MatchOn(), "a Gun game match is on" );
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = Player( i );
		if( !p || !p->IsAlive())
			continue;
		const bool melee = tf_loadout_server::CurrentMapRule() == tf_map_loadout::MapRule::MeleeOnly;
		char name[64];
		snprintf( name, sizeof( name ), "player %d (%s): the knife and %s", i, IsBot( p ) ? "bot" : "human", melee ? "no gun (melee-only map)" : "exactly one pool gun in hand" );
		const bool knife = p->HasNamedPlayerItem( "weapon_knife" );
		const bool ok = melee ? ( knife && CountPoolGuns( p ) == 0 ) : ( knife && CountPoolGuns( p ) == 1 && IsPoolId( ActiveId( p )) && LastGun( i ) == ActiveId( p ));
		Check( ok, name );
		snprintf( name, sizeof( name ), "player %d: no grenade, no armour, %d items", i, CountItems( p ));
		Check( CountItems( p ) == ( melee ? 1 : 2 ) && p->pev->armorvalue == 0, name );
	}
}

void StageRoll( CBasePlayer *h )
{
	CBasePlayer *v = Bot( 0, FfaMode() ? -1 : (int)h->m_tfTeam, false, h );
	if( !v ) { Check( false, "needs a living bot (enemy)" ); return; }
	ToGunStage( h );
	int before = ActiveId( h );
	const int score = Score( h );
	Kill( h, v );
	Check( Score( h ) == score + 1, "a gun kill: the score is +1" );
	Frame();
	Check( ActiveId( h ) != before && IsPoolId( ActiveId( h )) && CountPoolGuns( h ) == 1 && h->HasNamedPlayerItem( "weapon_knife" ), "a gun kill: next frame a different pool gun in hand, one gun and the knife" );
	before = ActiveId( h );
	h->SelectItem( "weapon_knife", tf_weapon_switch::How::Instant );
	Kill( h, v );
	Frame();
	Check( Score( h ) == score + 2 && ActiveId( h ) != before && IsPoolId( ActiveId( h )), "a knife kill also rolls a new gun (score +2)" );
	SetScore( h, 0 );
}

void StageNoCount( CBasePlayer *h )
{
	CBasePlayer *a = Bot( 0, -1, true, h ), *b = Bot( 1, -1, true, h );
	if( !a || !b ) { Check( false, "needs two living bots" ); return; }
	ToGunStage( h );
	const int score = Score( h ), gun = ActiveId( h );
	Kill( nullptr, a );
	Frame();
	Check( Score( h ) == score && ActiveId( h ) == gun, "a world kill changes nobody's gun or score" );
	const int sa = Score( a ), ga = ActiveId( a );
	Kill( a, a );
	Frame();
	Check( Score( a ) == sa || !a->IsAlive(), "a suicide adds no score" );
	Revive( a );
	Revive( b );
	if( !FfaMode())
	{
		CBasePlayer *mate = Bot( 0, (int)a->m_tfTeam, true, a );
		if( mate )
		{
			const int s2 = Score( a );
			Kill( a, mate );
			Frame();
			Check( Score( a ) == s2, "a team kill adds no score" );
		}
		else
			ALERT( at_console, "SKIP tf_test_gungame nocount: no teammate bot for the team kill\n" );
	}
	(void)ga;
}

void StageMultiKill( CBasePlayer *h )
{
	ToGunStage( h );
	const int before = ActiveId( h );
	g_pending[h->entindex()] = 3;
	Frame();
	bool chain = g_rollTraceN == 3 && g_rollTrace[0] != before && g_rollTrace[1] != g_rollTrace[0] && g_rollTrace[2] != g_rollTrace[1];
	Check( chain, "three queued rolls: three draws, none equal to its predecessor" );
	Check( ActiveId( h ) == g_rollTrace[2] && LastGun( h->entindex()) == g_rollTrace[2] && CountPoolGuns( h ) == 1, "the last roll is kept and in hand" );
}

void StageKnifeFfa( CBasePlayer *h )
{
	if( !FfaMode()) { Check( false, "needs Free For All" ); return; }
	CBasePlayer *v = Bot( 0, -1, true, h );
	if( !v ) { Check( false, "needs a living bot" ); return; }
	Revive( h );
	const int lim = Limit( h );
	SetScore( h, lim - 2 );
	Kill( h, v );
	Check( Score( h ) == lim - 1, "a gun kill at limit - 2 goes to limit - 1" );
	Kill( h, v );
	Check( Score( h ) == lim - 1, "a second gun kill before the strip is not counted (not-knife-at-stage)" );
	Frame();
	Check( KnifeOnly( h ) && AllLimitsZero( h ), "next frame: knife only, reserve 0, every ammo limit 0" );
	Kill( v, h );
	Revive( h );
	Check( KnifeOnly( h ) && Score( h ) == lim - 1, "dying in the knife stage: respawns knife only, the score stays" );
	Kill( h, v );
	Check( tf_mode::Active()->IsMatchWinningKill( h ), "a knife kill at limit - 1 reaches the frag limit (match won)" );
	SetScore( h, 0 );
	Revive( h );
}

void StageKnifeTdm( CBasePlayer *h )
{
	if( FfaMode()) { Check( false, "needs Team Deathmatch" ); return; }
	CBasePlayer *mate = Bot( 0, (int)h->m_tfTeam, true, h ), *enemy = Bot( 0, (int)h->m_tfTeam, false, h );
	if( !mate || !enemy ) { Check( false, "needs a bot on each team" ); return; }
	Revive( h );
	const int lim = Limit( h );
	SetScore( h, lim - 2 );
	Revive( mate );
	Kill( mate, enemy );
	Check( Score( h ) == lim - 1, "a teammate's kill takes the team to limit - 1" );
	Frame();
	Check( KnifeOnly( h ) && KnifeOnly( mate ), "next frame every living member of the team is knife only" );
	Kill( enemy, mate );
	Revive( mate );
	Check( KnifeOnly( mate ), "a member who dies respawns knife only" );
	{
		Revive( enemy );
		Revive( mate );
		Frame();
		const int g = ActiveId( enemy );
		Kill( enemy, mate );
		Frame();
		Check( ActiveId( enemy ) != g && CountPoolGuns( enemy ) == 1, "a kill by the other team still rolls its killer" );
	}
	Kill( h, enemy );
	Check( tf_mode::Active()->IsMatchWinningKill( h ), "only a knife kill of that team reaches the kill limit" );
	SetScore( h, 0 );
	Revive( h );
}

void StageCarry( CBasePlayer *h )
{
	const int ai = CBasePlayer::GetAmmoIndex( "556nato" ), a9 = CBasePlayer::GetAmmoIndex( "9mm" );
	CBasePlayer *targets[2] = { h, Bot( 0, -1, true, h ) };
	for( int t = 0; t < 2; t++ )
	{
		CBasePlayer *p = targets[t];
		if( !p ) continue;
		ToGunStage( p );
		const char *who = t ? "bot" : "human";
		char name[96];
		int lim1 = 0, lim2 = 0;
		CVAR_SET_STRING( "tf_dev_gungame_force", "weapon_m4a1" );
		g_pending[p->entindex()] = 1;
		Frame();
		lim1 = p->m_tfAmmoLimit[ai];
		snprintf( name, sizeof( name ), "%s: M4A1 roll: reserve %d = limit %d (the shared spare rule), never 0", who, p->m_rgAmmo[ai], lim1 );
		Check( lim1 > 0 && p->m_rgAmmo[ai] == lim1, name );
		CVAR_SET_STRING( "tf_dev_gungame_force", "weapon_famasg2" );
		g_pending[p->entindex()] = 1;
		Frame();
		lim2 = p->m_tfAmmoLimit[ai];
		const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( "weapon_famasg2" );
		snprintf( name, sizeof( name ), "%s: FAMAS roll: limit %d equals the M4A1 roll's %d, below the sum, m_tfMagGuns = its own spare", who, lim2, lim1 );
		Check( lim2 == lim1 && lim2 < lim1 * 2 && p->m_tfMagGuns[ai] == tf_magazines::SpareRounds( e->classname ) && p->m_rgAmmo[ai] == lim2, name );
		bool others = true;
		for( int i = 0; i < tf_ammo::Count(); i++ )
		{
			const tf_ammo::AmmoType &a = tf_ammo::At( i );
			const int idx = CBasePlayer::GetAmmoIndex( a.name );
			if( !a.isGrenade && idx >= 0 && idx != ai && p->m_tfAmmoLimit[idx] != 0 )
				others = false;
		}
		Check( others, "every other ammo type's limit is 0" );
		CVAR_SET_STRING( "tf_dev_gungame_force", "weapon_glock18" );
		g_pending[p->entindex()] = 1;
		Frame();
		snprintf( name, sizeof( name ), "%s: Glock 18 roll: 5.56 limit 0, 9x19 limit %d = reserve %d", who, p->m_tfAmmoLimit[a9], p->m_rgAmmo[a9] );
		Check( p->m_tfAmmoLimit[ai] == 0 && p->m_tfAmmoLimit[a9] > 0 && p->m_rgAmmo[a9] == p->m_tfAmmoLimit[a9], name );
	}
	CVAR_SET_STRING( "tf_dev_gungame_force", "" );
}

void StageJoin( CBasePlayer *h )
{
	if( FfaMode()) { Check( false, "needs Team Deathmatch" ); return; }
	CBasePlayer *b = Bot( 0, (int)h->m_tfTeam, false, h );
	if( !b ) { Check( false, "needs a bot on the other team" ); return; }
	const int lim = Limit( h );
	const tf_teams::Team home = b->m_tfTeam, away = h->m_tfTeam;
	SetScore( h, lim - 1 );	// h's team at limit - 1, the other team 0
	tf_mode::Active()->RequestTeam( b, (int)away, "bot" );
	Revive( b );
	Check( b->m_tfTeam == away && KnifeOnly( b ), "a bot moved to the team at limit - 1 spawns knife only" );
	tf_mode::Active()->RequestTeam( b, (int)home, "bot" );
	Revive( b );
	Check( b->m_tfTeam == home && CountPoolGuns( b ) == 1, "moved back, he spawns with a gun" );
	SetScore( h, 0 );
	Revive( h );
}

void StageDefault( CBasePlayer *h )
{
	Check( !MatchOn(), "no Gun game match (tf_deathmatch_type default)" );
	Check( h->m_tfLoadout.hasGiven, "a spawn gives the loadout as today (TFLOADOUT equip ran)" );
}

void StageNoLoadout( CBasePlayer *h )
{
	Check( tf_mode::Active()->AllowsLoadoutChange( h ) == !MatchOn(), "the B loadout change is refused in a Gun game match and allowed otherwise" );
}

void Cmd_Test_f( void )
{
	g_pass = g_fail = 0;
	static char stage[32];
	snprintf( stage, sizeof( stage ), "%s", CMD_ARGV( 1 ));
	g_stage = stage;
	CBasePlayer *h = Player( 1 );
	if( !h || !h->IsAlive() || !tf_mode::Active())
	{
		ALERT( at_console, "tf_test_gungame <spawn|roll|nocount|multikill|knife-ffa|knife-tdm|carry|join|default|noloadout>: needs a living player 1\n" );
		return;
	}
	if( strcmp( g_stage, "default" ) && strcmp( g_stage, "noloadout" ) && !MatchOn())
	{
		ALERT( at_console, "tf_test_gungame: needs tf_mode tdm|ffa with tf_deathmatch_type gungame\n" );
		return;
	}
	if( !strcmp( g_stage, "spawn" )) StageSpawn( h );
	else if( !strcmp( g_stage, "roll" )) StageRoll( h );
	else if( !strcmp( g_stage, "nocount" )) StageNoCount( h );
	else if( !strcmp( g_stage, "multikill" )) StageMultiKill( h );
	else if( !strcmp( g_stage, "knife-ffa" )) StageKnifeFfa( h );
	else if( !strcmp( g_stage, "knife-tdm" )) StageKnifeTdm( h );
	else if( !strcmp( g_stage, "carry" )) StageCarry( h );
	else if( !strcmp( g_stage, "join" )) StageJoin( h );
	else if( !strcmp( g_stage, "default" )) StageDefault( h );
	else if( !strcmp( g_stage, "noloadout" )) StageNoLoadout( h );
	else { ALERT( at_console, "tf_test_gungame: unknown stage\n" ); return; }
	ALERT( at_console, "tf_test_gungame %s: %d passed, %d failed\n", g_stage, g_pass, g_fail );
}

void Cmd_Roll_f( void )
{
	CBasePlayer *p = Player( atoi( CMD_ARGV( 1 )));
	if( !p || !MatchOn())
	{
		ALERT( at_console, "usage: tf_dev_gungame_roll <player index> [n] (Gun game match)\n" );
		return;
	}
	const int n = CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 1;
	const int i = p->entindex();
	g_pending[i] = (unsigned char)( n < 0 ? 0 : n > tf_gungame_rules::kMaxPendingRolls ? tf_gungame_rules::kMaxPendingRolls : n );
}
}

void RegisterDevCommands( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_dev_gungame_roll", Cmd_Roll_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_gungame", Cmd_Test_f );
}
}
#endif
