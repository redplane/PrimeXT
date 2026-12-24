/*
tf_zombie_test.cpp - Tactical Force P15ci.1: tf_test_zombie (test build only)
  tf_test_zombie match: MatchOn, the resolution, the description and the published key agree with the map and tf_mode
  tf_test_zombie look:  every player is on the Human side (team 2) and wears the model and spawns on the spawn class of his look
  tf_test_zombie zombify [n]: (P15ci.2) player n (default the first living one) with a rifle, armour and a grenade becomes the Classic zombie in place; Humanize puts it all back
  tf_test_zombie speed [n]:   (P15ci.2) the zombie's maxspeed, key and sv_maxspeed against the rule; every other player against the plain rule
  tf_test_zombie heal arm|check [n]: (P15ci.2) arm hurts a zombie to 2000 of 2500 and starts the count; check (3 s or more later) reads the healing events
  tf_dev_zombie_make <n> [health] / tf_dev_zombie_human <n>: turn a player into the Classic zombie / back to a human (evidence runs)
Prints "TFZOMBIETEST ok|FAIL <what>" lines and a summary.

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
#include "tf_spawn_file_server.h"
#include "tf_zombie_rules.h"
#include "tf_teams.h"
#include "tf_handshake.h"
#include "tf_vip_server.h"
#include "tf_ghost_server.h"
#include "weapons/tf_speed.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/knife.h"
#include "weapons/ak47.h"
#include "tf_zombie_class.h"
#include <string.h>
#include <math.h>

namespace
{
int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; ALERT( at_console, "TFZOMBIETEST ok %s\n", name ); }
	else { g_failed++; ALERT( at_console, "TFZOMBIETEST FAIL %s\n", name ); }
}

void TestMatch( void )
{
	const bool mp = gpGlobals->deathmatch ? true : false;
	const char *map = STRING( gpGlobals->mapname );
	const char *setting = tf_mode::Setting();
	const tf_game_mode::Resolution res = tf_game_mode::Resolve( setting, map, mp );
	const bool wantOn = mp && tf_game_mode::IsZombieSetting( setting ) && tf_zombie_rules::MapAllowsZombie( map );
	ALERT( at_console, "TFZOMBIETEST state mp=%d setting=\"%s\" map=%s matchOn=%d mode=%s refused=%d spDowngraded=%d description=\"%s\"\n", mp ? 1 : 0, setting, map,
		tf_zombie_server::MatchOn() ? 1 : 0, tf_game_mode::Name( res.mode ), res.zombieRefused ? 1 : 0, res.spDowngraded ? 1 : 0, g_pGameRules->GetGameDescription());
	Check( tf_zombie_server::MatchOn() == wantOn, "MatchOn follows multiplayer, tf_mode zombie and the map prefix" );
	Check(( res.mode == tf_game_mode::Mode::Zombie ) == wantOn, "Resolve agrees with MatchOn" );
	Check( tf_mode::Active() && tf_mode::Active()->Kind() == res.mode, "the active mode is the resolved one" );
	Check( !strcmp( g_pGameRules->GetGameDescription(), wantOn ? "Tactical Force - Zombie" : tf_mode::Active()->GetGameDescription()), "GetGameDescription says Zombie only in a Zombie match" );
	Check( !strcmp( CVAR_GET_STRING( "sv_tf_zombie" ), wantOn ? "1" : "0" ), "sv_tf_zombie follows MatchOn" );
	Check( !strcmp( CVAR_GET_STRING( "sv_tf_gameplay" ), tf_handshake::GameplayName( tf_handshake::GameplayFor( tf_mode::Active()->Kind()))) && ( !wantOn || !strcmp( CVAR_GET_STRING( "sv_tf_gameplay" ), "Team rounds" )), "sv_tf_gameplay stays Team rounds in a Zombie match (an older menu still lists the server)" );
}

void TestLook( void )
{
	if( !tf_zombie_server::MatchOn())
	{
		Check( false, "look: not a Zombie match" );
		return;
	}
	int humans = 0, rebelLook = 0, sfLook = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || p->m_tfTeam == tf_teams::Team::Unassigned )
			continue;
		humans++;
		const tf_teams::Team look = tf_zombie_server::LookTeam( p );
		( look == tf_teams::Team::Rebel ? rebelLook : sfLook )++;
		const char *model = g_engfuncs.pfnInfoKeyValue( g_engfuncs.pfnGetInfoKeyBuffer( p->edict()), "model" );
		const char *wantModel = look == tf_teams::Team::SpecialForce && tf_mode::SpecialForceModelInstalled() ? "sas" : "terror";
		CBaseEntity *spot = nullptr;
		const bool spotted = tf_mode::Active()->GetPlayerSpawnSpot( p, spot ) && spot;
		const char *wantClass = tf_teams::SpawnClass( look );
		ALERT( at_console, "TFZOMBIETEST player=%d name=%s team=%d side=%s look=%s model=%s spawn=%s\n", i, STRING( p->pev->netname ), (int)p->m_tfTeam, tf_zombie_rules::SideName( (int)p->m_tfTeam ),
			look == tf_teams::Team::Rebel ? "rebel" : "sf", model ? model : "", spotted ? STRING( spot->pev->classname ) : "none" );
		Check( tf_zombie_server::IsHuman( p ) && (int)p->m_tfTeam == tf_zombie_rules::kHumanTeam, "the player is on the Human side (team 2)" );
		Check( look != tf_teams::Team::Unassigned, "the player has a look" );
		Check( model && !strcmp( model, wantModel ), "the player wears the model of his look" );
		// P15ci.7 replaces Z9 where the map has a CSDM spawn file: then the spot is a random file point, else it is of his look's class
		Check( spotted && ( tf_spawn_file_server::Active() ? tf_spawn_file_server::IsFilePoint( spot ) : !strcmp( STRING( spot->pev->classname ), wantClass )), "the spawn spot is a file point (map with a spawn file) or of his look's class (no file)" );
		Check( !strcmp( p->m_szTeamName, "Human" ), "the team name is Human" );
	}
	ALERT( at_console, "TFZOMBIETEST looks humans=%d rebel-look=%d sf-look=%d\n", humans, rebelLook, sfLook );
}

CBasePlayer *Target( int argIndex )
{
	if( CMD_ARGC() > argIndex )
	{
		const int n = atoi( CMD_ARGV( argIndex ));
		CBasePlayer *p = n > 0 ? (CBasePlayer *)UTIL_PlayerByIndex( n ) : nullptr;
		return ( p && p->IsPlayer()) ? p : nullptr;
	}
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && p->IsAlive() && !( p->m_afPhysicsFlags & PFLAG_OBSERVER ) && p->m_tfTeam != tf_teams::Team::Unassigned )
			return p;
	}
	return nullptr;
}

int CountItems( CBasePlayer *p )
{
	int n = 0;
	for( int s = 0; s < MAX_ITEM_TYPES; s++ )
		for( CBasePlayerItem *it = p->m_rgpPlayerItems[s]; it; it = it->m_pNext )
			n++;
	return n;
}

const char *PhysValue( CBasePlayer *p, const char *key )
{
	char *info = (char *)g_engfuncs.pfnGetPhysicsInfoString( p->edict());
	return info ? g_engfuncs.pfnInfoKeyValue( info, key ) : "";
}

void TestZombify( void )
{
	if( !tf_zombie_server::MatchOn())
	{
		Check( false, "zombify: not a Zombie match" );
		return;
	}
	CBasePlayer *p = Target( 2 );
	if( !p )
	{
		Check( false, "zombify: no such living player" );
		return;
	}
	const tf_zombie_class::Def *d = tf_zombie_class::Find( tf_zombie_class::ClassId::Classic );
	{
		tf_ghost_server::DevGrantScope grant;	// the test gives a human his kit
		tf_vip_server::GrantScope pick;
		p->GiveNamedItem( "weapon_ak47" );
		p->GiveNamedItem( "weapon_m61" );
		p->pev->armorvalue = 100.0f;
	}
	const Vector before = p->pev->origin;
	const bool duckBefore = ( p->pev->flags & FL_DUCKING ) != 0;
	const int itemsBefore = CountItems( p );
	ALERT( at_console, "TFZOMBIETEST before player=%d items=%d armour=%.0f health=%.0f team=%d model=%s\n", p->entindex(), itemsBefore, p->pev->armorvalue, p->pev->health, (int)p->m_tfTeam,
		g_engfuncs.pfnInfoKeyValue( g_engfuncs.pfnGetInfoKeyBuffer( p->edict()), "model" ));
	Check( itemsBefore >= 3 && tf_zombie_server::IsHuman( p ), "zombify: the human holds a rifle, a grenade and the knife and wears armour" );
	Check( tf_zombie_server::Zombify( p, tf_zombie_class::ClassId::Classic, 2500, "test" ), "Zombify returns true for a living human" );
	const char *model = g_engfuncs.pfnInfoKeyValue( g_engfuncs.pfnGetInfoKeyBuffer( p->edict()), "model" );
	const bool modelHere = tf_zombie_server::PlayerModelInstalled();
	Check(( p->pev->origin - before ).Length() < 1.0f, "in place: the origin moved less than 1 u" );
	Check((( p->pev->flags & FL_DUCKING ) != 0 ) == duckBefore, "in place: the stance is kept" );
	Check( tf_zombie_server::IsZombie( p ) && (int)p->m_tfTeam == tf_zombie_rules::kZombieTeam && !strcmp( p->m_szTeamName, "Zombie" ), "the side is Zombie (team 1, named Zombie)" );
	Check( CountItems( p ) == 1 && p->HasNamedPlayerItem( "weapon_knife" ) && p->m_pActiveItem && p->m_pActiveItem->iWeaponID() == WEAPON_KNIFE, "he holds only the knife, selected" );
	Check( p->pev->armorvalue == 0.0f && p->m_iTfArmorKind == 0, "armour 0" );
	bool noAmmo = true;
	for( int a = 0; a < MAX_AMMO_SLOTS; a++ )
		noAmmo = noAmmo && p->m_rgAmmo[a] == 0;
	Check( noAmmo, "no ammunition" );
	Check( p->pev->health == 2500.0f && p->pev->max_health == 2500.0f, "health and max health are the class health 2500" );
	const char *want = tf_zombie_class::HandModelFor( PhysValue( p, tf_speed::kZombiePhysKey ));
	Check( want && !strcmp( want, d->handModel ), "the key tfzm names the Classic hand model" );
	const bool handHere = g_engfuncs.pfnGetFileSize( (char *)d->handModel ) > 0;
	ALERT( at_console, "TFZOMBIETEST view viewmodel=%s weaponmodel=%s hand-installed=%d model=%s model-installed=%d\n", STRING( p->pev->viewmodel ), p->pev->weaponmodel ? STRING( p->pev->weaponmodel ) : "-", handHere ? 1 : 0, model ? model : "", modelHere ? 1 : 0 );
	Check( !strcmp( STRING( p->pev->viewmodel ), handHere ? d->handModel : KNIFE_V_MODEL ), "the view model is the class hand model (the knife's own when the hand model is not installed)" );
	Check( !p->pev->weaponmodel || !STRING( p->pev->weaponmodel )[0], "no third-person weapon model" );
	Check( model && !strcmp( model, modelHere ? d->modelKey : tf_zombie_server::LookTeam( p ) == tf_teams::Team::SpecialForce ? "sas" : "terror" ), "the player model is the zombie's (the look model when it is not installed)" );
	Check( !strcmp( PhysValue( p, tf_speed::kZombiePhysKey ), d->physKey ) && !strcmp( PhysValue( p, tf_speed::kGhostPhysKey ), "0" ) || !PhysValue( p, tf_speed::kGhostPhysKey )[0], "the physics key tfzm is 1 and the ghost key is off" );
	// nothing but the hand: a rifle, an armoury item and a give are refused outside the dev scope
	p->GiveNamedItem( "weapon_ak47" );
	p->GiveNamedItem( "weapon_m61" );
	Check( !p->HasNamedPlayerItem( "weapon_ak47" ) && !p->HasNamedPlayerItem( "weapon_m61" ) && CountItems( p ) == 1, "a give of a rifle and a grenade is refused: he still holds only the knife" );
	Check( tf_vip_server::RefusesPickup( p, "armoury_entity" ) && tf_vip_server::RefusesPickup( p, "weaponbox" ) && tf_vip_server::RefusesPickup( p, "item_battery" ), "an armoury, a weapon box and armour are refused" );
	Check( tf_vip_server::Banned( p, WEAPON_AK47 ) && !tf_vip_server::Banned( p, WEAPON_KNIFE ), "the mode bans every class but melee for a zombie" );
	Check( !g_pGameRules->Mode()->AllowsLoadoutChange( p ) && !g_pGameRules->Mode()->AllowsWorldPickup( p ), "a zombie may not change his loadout or take from the world" );
	tf_loadout_choice::Loadout l;
	memset( &l, 0, sizeof( l ));
	l.slot[(int)tf_loadout_choice::Slot::Primary] = tf_loadout_choice::FindByClassname( "weapon_ak47" );
	l.slot[(int)tf_loadout_choice::Slot::Melee] = tf_loadout_choice::FindByClassname( "weapon_knife" );
	tf_zombie_server::ApplyLoadout( p, l );
	Check( !l.slot[(int)tf_loadout_choice::Slot::Primary] && l.slot[(int)tf_loadout_choice::Slot::Melee], "a loadout applied to a zombie keeps only the melee entry" );
	// the other players are untouched
	int others = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( o && o->IsPlayer() && o != p && o->m_tfTeam != tf_teams::Team::Unassigned )
		{
			others++;
			Check( tf_zombie_server::IsHuman( o ) && !tf_zombie_server::IsZombie( o ), "another player is still a human" );
		}
	}
	ALERT( at_console, "TFZOMBIETEST zombify others=%d\n", others );
	// Humanize reverses it
	tf_zombie_server::Humanize( p, "test" );
	const char *model2 = g_engfuncs.pfnInfoKeyValue( g_engfuncs.pfnGetInfoKeyBuffer( p->edict()), "model" );
	const char *wantLook = tf_zombie_server::LookTeam( p ) == tf_teams::Team::SpecialForce && tf_mode::SpecialForceModelInstalled() ? "sas" : "terror";
	Check( tf_zombie_server::IsHuman( p ) && !tf_zombie_server::IsZombie( p ) && p->m_tfZombieClass == -1 && !strcmp( p->m_szTeamName, "Human" ), "Humanize: the side is Human, no class" );
	Check( model2 && !strcmp( model2, wantLook ), "Humanize: the look model is back" );
	Check( !strcmp( PhysValue( p, tf_speed::kZombiePhysKey ), "0" ), "Humanize: the key tfzm is 0" );
	ALERT( at_console, "TFZOMBIETEST humanized player=%d model=%s items=%d health=%.0f max=%.0f\n", p->entindex(), model2 ? model2 : "", CountItems( p ), p->pev->health, p->pev->max_health );
}

void TestSpeed( void )
{
	if( !tf_zombie_server::MatchOn())
	{
		Check( false, "speed: not a Zombie match" );
		return;
	}
	int zombies = 0, others = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || p->m_tfTeam == tf_teams::Team::Unassigned || !p->IsAlive())
			continue;
		const bool z = tf_zombie_server::IsZombie( p );
		float penalty = 0.0f;
		CBasePlayerWeapon *w = p->m_pActiveItem ? (CBasePlayerWeapon *)p->m_pActiveItem->GetWeaponPtr() : nullptr;
		if( w && w->m_pWeaponContext ) penalty = w->m_pWeaponContext->GetSpeedPenalty();
		const float want = tf_speed::EffectiveMaxSpeed( true, false, p->m_pActiveItem != nullptr, penalty, tf_speed::IsFrozenSpeed( p->pev->maxspeed ), z ? 250.0f / tf_speed::kBaseMaxSpeed : 1.0f );
		const char *key = PhysValue( p, tf_speed::kZombiePhysKey );
		ALERT( at_console, "TFZOMBIETEST speed player=%d zombie=%d maxspeed=%.2f want=%.2f key=%s\n", i, z ? 1 : 0, p->pev->maxspeed, want, key ? key : "" );
		Check( fabsf( p->pev->maxspeed - want ) < 0.01f, "player maxspeed matches the rule" );
		Check( !z || fabsf( p->pev->maxspeed - 250.0f ) < 0.01f, "a Classic zombie with the knife has a top speed of exactly 250 u/s" );
		Check( z == ( key && !strcmp( key, "1" )), "the key tfzm is 1 exactly for a zombie" );
		( z ? zombies : others )++;
	}
	if( zombies )
		Check( CVAR_GET_FLOAT( "sv_maxspeed" ) >= 275.0f, "sv_maxspeed is at least the fastest zombie speed (275)" );
	ALERT( at_console, "TFZOMBIETEST speed zombies=%d others=%d\n", zombies, others );
}

void TestHeal( void )
{
	static float s_armedAt = -1.0f;
	static int s_armedHealth = 0;
	const char *sub = CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "";
	CBasePlayer *p = Target( 3 );
	if( !p || !tf_zombie_server::IsZombie( p ))
	{
		Check( false, "heal: the target is no living zombie" );
		return;
	}
	if( !strcmp( sub, "arm" ))
	{
		p->pev->health = 2000.0f;
		p->pev->max_health = 2500.0f;
		tf_zombie_server::DevResetHeal( p );
		s_armedAt = gpGlobals->time;
		s_armedHealth = 2000;
		ALERT( at_console, "TFZOMBIETEST heal armed player=%d health=2000 max=2500 t=%.2f\n", p->entindex(), s_armedAt );
	}
	else if( !strcmp( sub, "check" ))
	{
		const int events = tf_zombie_server::DevHealCount( p );
		const float first = tf_zombie_server::DevFirstHealAt( p );
		const int wantHealth = s_armedHealth + 300 * events > 2500 ? 2500 : s_armedHealth + 300 * events;
		ALERT( at_console, "TFZOMBIETEST heal check events=%d first=%.2f armed=%.2f health=%.0f want=%d\n", events, first, s_armedAt, p->pev->health, wantHealth );
		Check( s_armedAt >= 0.0f, "heal: armed first" );
		Check( events >= 1 && first - s_armedAt >= 3.0f - 0.2f, "the first heal came 3 s or more after he stood still and unhurt" );
		Check( (int)p->pev->health == wantHealth && p->pev->health <= p->pev->max_health, "his health is the start plus 300 per heal, never above his start health" );
	}
	else
		ALERT( at_console, "usage: tf_test_zombie heal arm|check [player]%s", "\n" );
}

void Cmd_DevZombieMake_f( void )
{
	CBasePlayer *p = Target( 1 );
	const int hp = CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 2500;
	ALERT( at_console, "tf_dev_zombie_make player=%d -> %s\n", p ? p->entindex() : 0, p && tf_zombie_server::Zombify( p, tf_zombie_class::ClassId::Classic, hp, "test" ) ? "zombie" : "refused" );
}

void Cmd_DevZombieHuman_f( void )
{
	CBasePlayer *p = Target( 1 );
	if( p )
		tf_zombie_server::Humanize( p, "test" );
	ALERT( at_console, "tf_dev_zombie_human player=%d%s", p ? p->entindex() : 0, "\n" );
}

void Cmd_TestZombie_f( void )
{
	g_passed = g_failed = 0;
	if( !g_pGameRules )
	{
		ALERT( at_console, "TFZOMBIETEST FAIL no game rules (run it in a map)\n" );
		return;
	}
	const char *stage = CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : "match";
	if( !strcmp( stage, "match" ))
		TestMatch();
	else if( !strcmp( stage, "look" ))
		TestLook();
	else if( !strcmp( stage, "zombify" ))
		TestZombify();
	else if( !strcmp( stage, "speed" ))
		TestSpeed();
	else if( !strcmp( stage, "heal" ))
		TestHeal();
	else
	{
		ALERT( at_console, "usage: tf_test_zombie <match|look|zombify|speed|heal>\n" );
		return;
	}
	ALERT( at_console, "tf_test_zombie: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Zombie_RegisterTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_zombie", Cmd_TestZombie_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_zombie_make", Cmd_DevZombieMake_f );	// P15ci.2: <player> [health]
	g_engfuncs.pfnAddServerCommand( "tf_dev_zombie_human", Cmd_DevZombieHuman_f );	// P15ci.2: <player>
}
#endif // TF_DEV_TESTS
