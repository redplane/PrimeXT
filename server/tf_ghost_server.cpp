/*
tf_ghost_server.cpp - Tactical Force P15cf.2: see tf_ghost_server.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules/gamerules.h"
#include "gamerules/tf_mode.h"
#include "tf_ghost_server.h"
#include "tf_ghost_rules.h"
#include "tf_spectate.h"
#include "tf_teams.h"
#include "tf_handshake.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_grenade.h"
#include <stdio.h>
#include <string.h>

namespace tf_ghost_server
{
namespace
{
bool g_matchOn = false;
}

void BeginMap( const tf_game_mode::Resolution &res )
{
	g_matchOn = res.ghost;
	const char *map = STRING( gpGlobals->mapname );
	if( res.ghost )
		ALERT( at_console, "TFGHOST match=on mode=%s map=%s\n", tf_game_mode::Name( res.mode ), map );
	else if( res.ghostRefused )
		ALERT( at_console, "TFMODE ghost refused map=%s reason=prefix\nTFGHOST match=off mode=%s map=%s\n", map, tf_game_mode::Name( res.mode ), map );
	else
		ALERT( at_console, "TFGHOST match=off mode=%s map=%s\n", tf_game_mode::Name( res.mode ), map );
}

bool MatchOn( void )
{
	return g_matchOn;
}

bool IsGhostTeam( const CBasePlayer *pl )
{
	return g_matchOn && pl && pl->m_tfTeam == tf_teams::Team::Rebel;
}

bool IsGhost( const CBasePlayer *pl )
{
	if( !IsGhostTeam( pl ))
		return false;
	CBasePlayer *p = const_cast<CBasePlayer *>( pl );
	return p->IsAlive() && !( p->m_afPhysicsFlags & PFLAG_OBSERVER ) && !tf_spectate::IsSpectating( pl );
}

const char *GameDescription( void )
{
	return "Tactical Force - Ghost";
}

namespace
{
#ifdef TF_DEV_TESTS
int g_devGrant = 0;
#endif

bool ShieldAllowed( void )
{
	return tf_ghost_rules::ShieldAllowedOn( STRING( gpGlobals->mapname ));
}

void AppendClass( char *out, int size, const char *classname )
{
	if( out[0] )
		strncat( out, ",", size - strlen( out ) - 1 );
	strncat( out, classname, size - strlen( out ) - 1 );
}
}

#ifdef TF_DEV_TESTS
DevGrantScope::DevGrantScope() { g_devGrant++; }
DevGrantScope::~DevGrantScope() { if( g_devGrant > 0 ) g_devGrant--; }
#endif

bool ApplyLoadout( CBasePlayer *pl, tf_loadout_choice::Loadout &l )
{
	if( !IsGhostTeam( pl ))
		return false;
	char before[tf_loadout_choice::kSlotCount][32];
	for( int s = 0; s < tf_loadout_choice::kSlotCount; s++ )
		snprintf( before[s], sizeof( before[s] ), "%s", l.slot[s] ? l.slot[s]->classname : "" );
	tf_ghost_rules::FilterLoadout( l, ShieldAllowed());
	char kept[256] = "", removed[256] = "";
	for( int s = 0; s < tf_loadout_choice::kSlotCount; s++ )
	{
		if( !before[s][0] )
			continue;
		AppendClass( l.slot[s] ? kept : removed, 256, before[s] );
	}
	ALERT( at_console, "TFGHOST equip player=%d kept=%s removed=%s armour=0\n", pl->entindex(), kept[0] ? kept : "none", removed[0] ? removed : "none" );
	return true;
}

bool WeaponBanned( const CBasePlayer *pl, int weaponId )
{
#ifdef TF_DEV_TESTS
	if( g_devGrant > 0 )
		return false;
#endif
	if( !IsGhostTeam( pl ))
		return false;
	const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindById( weaponId );
	if( !we )
		return false;
	const tf_grenade::Def *gd = tf_grenade::DefFor( weaponId );
	return !tf_ghost_rules::GhostMayCarry( (int)we->weaponClass, gd && gd->blastKind == tf_grenade::BlastKind::Frag, ShieldAllowed());
}

void LogPickupRefused( const CBasePlayer *pl, const char *classname )
{
	static float s_next = 0.0f;
	if( gpGlobals->time >= s_next || gpGlobals->time < s_next - 5.0f )
	{
		s_next = gpGlobals->time + 1.0f;
		ALERT( at_console, "TFGHOST pickup refused player=%d weapon=%s\n", pl ? const_cast<CBasePlayer *>( pl )->entindex() : 0, classname ? classname : "" );
	}
}
}

#ifdef TF_DEV_TESTS
namespace
{
int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; ALERT( at_console, "TFGHOSTTEST ok %s\n", name ); }
	else { g_failed++; ALERT( at_console, "TFGHOSTTEST FAIL %s\n", name ); }
}

// tf_test_ghostmatch: MatchOn, the resolution and GetGameDescription must agree with the map and tf_mode
void Cmd_TestGhostMatch_f( void )
{
	g_passed = g_failed = 0;
	if( !g_pGameRules )
	{
		ALERT( at_console, "TFGHOSTTEST FAIL no game rules (run it in a map)\n" );
		return;
	}
	const bool mp = gpGlobals->deathmatch ? true : false;
	const char *map = STRING( gpGlobals->mapname );
	const char *setting = tf_mode::Setting();
	const tf_game_mode::Resolution res = tf_game_mode::Resolve( setting, map, mp );
	const bool wantOn = mp && tf_game_mode::IsGhostSetting( setting ) && tf_ghost_rules::MapAllowsGhost( map );
	ALERT( at_console, "TFGHOSTTEST state mp=%d setting=\"%s\" map=%s matchOn=%d resolveGhost=%d refused=%d mode=%s description=\"%s\"\n", mp ? 1 : 0, setting, map,
		tf_ghost_server::MatchOn() ? 1 : 0, res.ghost ? 1 : 0, res.ghostRefused ? 1 : 0, tf_game_mode::Name( res.mode ), g_pGameRules->GetGameDescription());
	Check( tf_ghost_server::MatchOn() == wantOn, "MatchOn follows multiplayer, tf_mode ghost and the map prefix" );
	Check( res.ghost == wantOn, "Resolve agrees with MatchOn" );
	Check( tf_mode::Active() && tf_mode::Active()->Kind() == res.mode, "the active mode is the resolved mission (Default's rules)" );
	Check( !strcmp( g_pGameRules->GetGameDescription(), wantOn ? "Tactical Force - Ghost" : tf_mode::Active()->GetGameDescription()), "GetGameDescription says Ghost only in a Ghost match" );
	Check( !strcmp( CVAR_GET_STRING( "sv_tf_ghost" ), wantOn ? "1" : "0" ), "sv_tf_ghost follows MatchOn" );
	ALERT( at_console, "tf_test_ghostmatch: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_GhostEquip_RegisterTest( void );	// server/tf_ghost_test.cpp

void TF_Ghost_RegisterTest( void )
{
	TF_GhostEquip_RegisterTest();	// P15cf.6: tf_test_ghost
	g_engfuncs.pfnAddServerCommand( "tf_test_ghostmatch", Cmd_TestGhostMatch_f );
}
#endif // TF_DEV_TESTS
