/*
tf_zombie_test.cpp - Tactical Force P15ci.1: tf_test_zombie (test build only)
  tf_test_zombie match: MatchOn, the resolution, the description and the published key agree with the map and tf_mode
  tf_test_zombie look:  every player is on the Human side (team 2) and wears the model and spawns on the spawn class of his look
  tf_test_zombie zombify [n]: (P15ci.2) player n (default the first living one) with a rifle, armour and a grenade becomes the Classic zombie in place; Humanize puts it all back
  tf_test_zombie body [n]:    (P15ci.7) a human with the C4 wears the pack (body 1); as a zombie: no C4, only the knife, body 0; every living zombie has body 0
  tf_test_zombie speed [n]:   (P15ci.2) the zombie's maxspeed, key and sv_maxspeed against the rule; every other player against the plain rule
  tf_test_zombie heal arm|check [n]: (P15ci.2) arm hurts a zombie to 2000 of 2500 and starts the count; check (3 s or more later) reads the healing events
  tf_test_zombie round:       (P15ci.3) the round's state: phase, countdown, the zombies and humans; every invariant of the phase (nobody is a zombie before the selection, the count after it)
  tf_test_zombie infect armoured|plain|stab [zombie [human]]: (P15ci.3) a zombie's hand hits a human through the real slash / stab code: infected at once, armour untouched before, +1 frag, no death
  tf_test_zombie damage:      (P15ci.3) the damage between the sides (same side never, human on zombie yes, zombie on human only through the infection, self yes, whatever mp_friendlyfire)
  tf_test_zombie flash|frag [zombie [thrower]]: (P15ci.3) a human's grenade at 2 m of a zombie: the damage, armour, push, blind; a human 2 m from the blast takes none
  tf_test_zombie skill arm|check|low [n]: (P15ci.4) arm presses the skill of a Ready zombie (Started, 500 HP paid); check (any time later) reads the clock against the time since: Active and 275 u/s up to 10 s,
                           250 u/s and a refused press in the cooldown, Ready from 30 s; low refuses a press at 500 HP and below (nothing paid)
  tf_dev_zombie_skill <n>: (P15ci.4) the skill press of a zombie bot or a player, as the key (and P15ci.6) would
  tf_dev_zombie_countdown <s> (cvar): the countdown length of the next round (0 = 20); tf_dev_zombie_pick <player> (cvar): this player is the first zombie (0 = random)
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
#include "tf_player_melee.h"
#include "tf_player_grenade.h"
#include "weapons/tf_melee.h"
#include "weapons/tf_grenade.h"
#include "weapons/m61.h"
#include "weapons/flashbang.h"
#include "tf_loadout_server.h"
#include "tf_round_rules.h"
#include "tf_knockback.h"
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
	const tf_game_mode::Resolution res = tf_game_mode::Resolve( setting, map, mp, tf_zombie_server::AssetsPresent());
	const bool wantOn = mp && tf_game_mode::IsZombieSetting( setting ) && tf_zombie_rules::MapAllowsZombie( map ) && tf_zombie_server::AssetsPresent();	// a missing zombie file refuses the match
	ALERT( at_console, "TFZOMBIETEST state mp=%d setting=\"%s\" map=%s matchOn=%d mode=%s refused=%d spDowngraded=%d description=\"%s\"\n", mp ? 1 : 0, setting, map,
		tf_zombie_server::MatchOn() ? 1 : 0, tf_game_mode::Name( res.mode ), res.zombieRefused ? 1 : 0, res.spDowngraded ? 1 : 0, g_pGameRules->GetGameDescription());
	Check( tf_zombie_server::MatchOn() == wantOn, "MatchOn follows multiplayer, tf_mode zombie, the map prefix and the zombie files" );
	Check( res.zombieAssetsMissing == ( !tf_zombie_server::AssetsPresent() && mp && tf_game_mode::IsZombieSetting( setting ) && tf_zombie_rules::MapAllowsZombie( map )), "a missing zombie file is reported by Resolve and by AssetsPresent alike" );
	Check( tf_zombie_server::AssetsPresent() == ( tf_zombie_server::AssetsError()[0] == 0 ), "AssetsPresent is true exactly when there is no error text" );
	Check( !tf_zombie_server::RefusePending() || !tf_zombie_server::AssetsPresent(), "a refusal is pending only for a missing zombie file" );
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
	int humans = 0, rebelLook = 0, sfLook = 0, zombies = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || p->m_tfTeam == tf_teams::Team::Unassigned )
			continue;
		if( tf_zombie_server::IsZombie( p ))	// P15ci.4: once the first zombies are picked, a zombie is on the Zombie side with the zombie model: the look checks are for humans
		{
			zombies++;
			continue;
		}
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
	ALERT( at_console, "TFZOMBIETEST looks humans=%d rebel-look=%d sf-look=%d zombies-skipped=%d\n", humans, rebelLook, sfLook, zombies );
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
		const bool skill = z && tf_zombie_server::SkillActive( p );	// P15ci.4: 275 while the sprint runs
		const float want = tf_speed::EffectiveMaxSpeed( true, false, p->m_pActiveItem != nullptr, penalty, tf_speed::IsFrozenSpeed( p->pev->maxspeed ), z ? ( skill ? 275.0f : 250.0f ) / tf_speed::kBaseMaxSpeed : 1.0f );
		const char *key = PhysValue( p, tf_speed::kZombiePhysKey );
		ALERT( at_console, "TFZOMBIETEST speed player=%d zombie=%d maxspeed=%.2f want=%.2f key=%s\n", i, z ? 1 : 0, p->pev->maxspeed, want, key ? key : "" );
		Check( fabsf( p->pev->maxspeed - want ) < 0.01f, "player maxspeed matches the rule" );
		Check( !z || fabsf( p->pev->maxspeed - ( skill ? 275.0f : 250.0f )) < 0.01f, "a Classic zombie with the knife has a top speed of exactly 250 u/s (275 while his sprint runs)" );
		Check( z == ( key && ( !strcmp( key, "1" ) || !strcmp( key, "1s" ))) && ( !z || !strcmp( key, skill ? "1s" : "1" )), "the key tfzm is 1 (1s during the sprint) exactly for a zombie" );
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

// P15ci.4: the skill. arm: a Ready zombie presses the skill; check: the clock against the time since the press; low: the health refusal
void TestSkill( void )
{
	static float s_armedAt = -1.0f;
	static int s_armedHealth = 0;
	const char *sub = CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "";
	CBasePlayer *p = Target( 3 );
	const tf_zombie_class::Def *d = tf_zombie_class::Find( tf_zombie_class::ClassId::Classic );
	if( !p || !tf_zombie_server::IsZombie( p ) || !p->IsAlive())
	{
		Check( false, "skill: the target is no living zombie" );
		return;
	}
	const float top = tf_zombie_server::SkillActive( p ) ? 275.0f : 250.0f;
	if( !strcmp( sub, "arm" ))
	{
		p->pev->health = p->pev->max_health = 2500.0f;
		Check( tf_zombie_server::SkillReady( p ) && !tf_zombie_server::SkillActive( p ), "skill: the zombie is Ready before the press" );
		Check( fabsf( p->pev->maxspeed - 250.0f ) < 1.0f && !strcmp( PhysValue( p, tf_speed::kZombiePhysKey ), "1" ), "skill: 250 u/s and the key 1 before the press" );
		s_armedHealth = (int)p->pev->health;
		const tf_zombie_class::SkillResult r = tf_zombie_server::TryUseSkill( p );
		s_armedAt = gpGlobals->time;
		ALERT( at_console, "TFZOMBIETEST skill armed player=%d result=%d health=%d->%.0f t=%.2f\n", p->entindex(), (int)r, s_armedHealth, p->pev->health, s_armedAt );
		Check( r == tf_zombie_class::SkillResult::Started, "skill: the press starts the skill" );
		Check( (int)p->pev->health == s_armedHealth - d->skill.healthCost, "skill: 500 HP were paid" );
		Check( tf_zombie_server::SkillActive( p ) && !strcmp( PhysValue( p, tf_speed::kZombiePhysKey ), "1s" ), "skill: Active and the key is 1s at once" );
		Check( tf_zombie_server::TryUseSkill( p ) == tf_zombie_class::SkillResult::NotReady && (int)p->pev->health == s_armedHealth - d->skill.healthCost, "skill: a second press while Active is NotReady and pays nothing" );
	}
	else if( !strcmp( sub, "check" ))
	{
		const float dt = gpGlobals->time - s_armedAt;
		const int healthNow = (int)p->pev->health;
		ALERT( at_console, "TFZOMBIETEST skill check player=%d since=%.2f maxspeed=%.2f key=%s active=%d ready=%d left=%.2f health=%d top=%.0f\n", p->entindex(), dt, p->pev->maxspeed, PhysValue( p, tf_speed::kZombiePhysKey ),
			tf_zombie_server::SkillActive( p ) ? 1 : 0, tf_zombie_server::SkillReady( p ) ? 1 : 0, tf_zombie_server::DevSkillTimeLeft( p ), healthNow, top );
		Check( s_armedAt >= 0.0f, "skill: armed first" );
		if( dt < d->skill.duration - 0.5f )
		{
			Check( tf_zombie_server::SkillActive( p ) && fabsf( p->pev->maxspeed - 275.0f ) < 1.0f && !strcmp( PhysValue( p, tf_speed::kZombiePhysKey ), "1s" ), "skill: during the 10 s: Active, 275 u/s, key 1s" );
		}
		else if( dt > d->skill.duration + 0.5f && dt < d->skill.duration + d->skill.cooldown - 0.5f )
		{
			const int before = healthNow;
			Check( !tf_zombie_server::SkillActive( p ) && !tf_zombie_server::SkillReady( p ) && fabsf( p->pev->maxspeed - 250.0f ) < 1.0f && !strcmp( PhysValue( p, tf_speed::kZombiePhysKey ), "1" ), "skill: in the cooldown: not Active, not Ready, 250 u/s, key 1" );
			Check( tf_zombie_server::TryUseSkill( p ) == tf_zombie_class::SkillResult::NotReady && (int)p->pev->health == before, "skill: a press in the cooldown is NotReady and pays nothing" );
		}
		else if( dt > d->skill.duration + d->skill.cooldown + 0.5f )
			Check( tf_zombie_server::SkillReady( p ) && !tf_zombie_server::SkillActive( p ) && fabsf( p->pev->maxspeed - 250.0f ) < 1.0f, "skill: after the cooldown (30 s): Ready again, 250 u/s" );
		else
			ALERT( at_console, "TFZOMBIETEST skill check: at a boundary (%.2f s), nothing asserted\n", dt );
	}
	else if( !strcmp( sub, "low" ))
	{
		Check( tf_zombie_server::SkillReady( p ), "skill low: the zombie is Ready (wait for the cooldown first)" );
		for( int hp = 500; hp >= 10; hp -= 490 )
		{
			p->pev->health = (float)hp;
			Check( tf_zombie_server::TryUseSkill( p ) == tf_zombie_class::SkillResult::NoHealth && (int)p->pev->health == hp && !tf_zombie_server::SkillActive( p ) && tf_zombie_server::SkillReady( p ),
				UTIL_VarArgs( "skill low: at %d HP the press is refused, nothing is paid, the skill stays Ready", hp ));
		}
		p->pev->health = p->pev->max_health;
	}
	else
		ALERT( at_console, "usage: tf_test_zombie skill arm|check|low [player]%s", "\n" );
}

int CountSide( bool zombies, bool living )
{
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || p->m_tfTeam == tf_teams::Team::Unassigned )
			continue;
		if( living && ( !p->IsAlive() || ( p->m_afPhysicsFlags & PFLAG_OBSERVER )))
			continue;
		if( zombies ? tf_zombie_server::IsZombie( p ) : tf_zombie_server::IsHuman( p ))
			n++;
	}
	return n;
}

void TestRound( void )
{
	if( !tf_zombie_server::MatchOn())
	{
		Check( false, "round: not a Zombie match" );
		return;
	}
	const tf_zombie_rules::ZPhase ph = tf_zombie_server::Phase();
	const int left = tf_zombie_server::CountdownLeft();
	const int zombies = CountSide( true, false ), humans = CountSide( false, false ), zLive = CountSide( true, true ), hLive = CountSide( false, true );
	ALERT( at_console, "TFZOMBIETEST round live=%d phase=%d left=%d humans=%d zombies=%d living-humans=%d living-zombies=%d time=%.2f\n", tf_zombie_server::RoundLive() ? 1 : 0, (int)ph, left, humans, zombies, hLive, zLive, gpGlobals->time );
	if( !tf_zombie_server::RoundLive())
		return;
	if( ph == tf_zombie_rules::ZPhase::Countdown )
	{
		Check( zombies == 0, "countdown: nobody is a zombie yet" );
		Check( left >= 1 && left <= tf_zombie_rules::kCountdownSeconds, "countdown: 1 to 20 seconds left" );
	}
	else if( ph == tf_zombie_rules::ZPhase::Waiting )
	{
		Check( zombies == 0 && hLive < tf_zombie_rules::kMinPlayersToStart, "waiting: nobody is a zombie and fewer than 2 living players" );
		Check( left == 0, "waiting: no countdown" );
	}
	else
	{
		const int total = humans + zombies;
		const int want = tf_zombie_rules::FirstZombieCount( total );
		ALERT( at_console, "TFZOMBIETEST round total=%d want-first-zombies=%d zombies=%d\n", total, want, zombies );
		Check( zombies >= 1 && left == 0, "selected: at least one zombie, no countdown" );
		Check( zombies >= want || zLive < zombies || humans + zombies != total, "selected: the zombies number at least the first-zombie count (infections add more)" );
		const tf_zombie_class::Def *cls = tf_zombie_class::Find( tf_zombie_class::ClassId::Classic );
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !p || !p->IsPlayer() || !tf_zombie_server::IsZombie( p ))
				continue;
			ALERT( at_console, "TFZOMBIETEST round zombie=%d health=%.0f max=%.0f\n", i, p->pev->health, p->pev->max_health );
			Check( p->pev->max_health >= (float)cls->health && p->pev->max_health <= (float)cls->firstHealthMax, "a zombie's start health is between the class health and the first-zombie cap" );
		}
	}
}

// the player named by argument `i`, nullptr when the command has no such argument (Target() would fall back to the first living player)
CBasePlayer *ArgPlayer( int i )
{
	return CMD_ARGC() > i ? Target( i ) : nullptr;
}

CBasePlayer *Human( CBasePlayer *not1, CBasePlayer *not2 )
{
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && p != not1 && p != not2 && p->IsAlive() && tf_zombie_server::IsHuman( p ))
			return p;
	}
	return nullptr;
}

CBasePlayer *ZombieOf( CBasePlayer *not1 )
{
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && p != not1 && p->IsAlive() && tf_zombie_server::IsZombie( p ))
			return p;
	}
	return nullptr;
}

// the victim stands 40 u in front of the attacker, both level, facing each other
void Face( CBasePlayer *a, CBasePlayer *v )
{
	static int s_turn = 0;	// each call faces another way: the zombie made by the last call stands where the last victim did
	const float yaw = a->pev->v_angle.y + 90.0f * (float)( s_turn++ % 4 );
	a->pev->v_angle.y = yaw;
	UTIL_MakeVectors( Vector( 0, yaw, 0 ));
	const Vector at = a->pev->origin + gpGlobals->v_forward * 40.0f;
	UTIL_SetOrigin( v, at );
	v->pev->velocity = g_vecZero;
	v->pev->angles = Vector( 0, yaw + 180.0f, 0 );
	v->pev->v_angle = v->pev->angles;
	v->pev->fixangle = 1;
	a->pev->v_angle.x = 0.0f;
	a->pev->angles = a->pev->v_angle;
	a->pev->fixangle = 1;
	// every other living player steps 500 u away behind the attacker: nobody else stands in the swing (test only)
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( o && o->IsPlayer() && o != a && o != v && o->IsAlive())
		{
			UTIL_SetOrigin( o, a->pev->origin - gpGlobals->v_forward * 500.0f + Vector( 0, 0, 2.0f * (float)i ));
			o->pev->velocity = g_vecZero;
		}
	}
}

void TestInfect( void )
{
	if( !tf_zombie_server::MatchOn() || tf_zombie_server::Phase() != tf_zombie_rules::ZPhase::Live || !tf_zombie_server::RoundLive())
	{
		Check( false, "infect: needs a Live Zombie round with the first zombies picked" );
		return;
	}
	const char *how = CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "armoured";
	CBasePlayer *z = ArgPlayer( 3 );
	if( !z || !tf_zombie_server::IsZombie( z ))
		z = ZombieOf( nullptr );
	CBasePlayer *v = ArgPlayer( 4 ) ? ArgPlayer( 4 ) : Human( z, nullptr );
	if( !z || !v || !tf_zombie_server::IsHuman( v ))
	{
		Check( false, "infect: needs a living zombie and a living human" );
		return;
	}
	const bool armoured = strcmp( how, "plain" ) != 0;
	const bool stab = !strcmp( how, "stab" );
	tf_loadout_server::ApplyArmour( v, armoured ? tf_loadout_choice::ArmorKind::KevlarHelmet : tf_loadout_choice::ArmorKind::None );
	v->pev->health = 100.0f;
	const float armourBefore = v->pev->armorvalue;
	const float fragsBefore = z->pev->frags;
	const int deathsBefore = v->m_iDeaths;
	Face( z, v );
	const tf_melee::Def *d = tf_melee::DefFor( WEAPON_KNIFE );
	Check( d && z->m_pActiveItem && z->m_pActiveItem->iWeaponID() == WEAPON_KNIFE, "infect: the zombie holds the knife (his hand)" );
	Check( armoured ? armourBefore >= 99.0f : armourBefore == 0.0f, armoured ? "infect: the human wears Kevlar + Helmet (armour 100) before the hit" : "infect: the human has no armour before the hit" );
	bool resolved = true;
	if( stab )
		resolved = tf_player_melee::Stab( z, *d, 1.0f, 0.9f, d->stabFps, "knife" );
	else
		tf_player_melee::Slash( z, *d, "knife" );
	ALERT( at_console, "TFZOMBIETEST infect how=%s zombie=%d human=%d armour-before=%.0f after: zombie=%d health=%.0f armour=%.0f frags %.0f->%.0f deaths %d->%d\n", how, z->entindex(), v->entindex(), armourBefore, tf_zombie_server::IsZombie( v ) ? 1 : 0,
		v->pev->health, v->pev->armorvalue, fragsBefore, z->pev->frags, deathsBefore, v->m_iDeaths );
	Check( resolved, "infect: the swing touched the human" );
	Check( tf_zombie_server::IsZombie( v ) && v->IsAlive(), "infect: the human is a living zombie after one hit" );
	Check( v->pev->health == 2500.0f && v->pev->armorvalue == 0.0f, "infect: Classic health 2500, armour 0" );
	Check( v->m_iDeaths == deathsBefore, "infect: the victim has no death" );
	Check( z->pev->frags == fragsBefore + 1.0f, "infect: the infector has +1 frag" );
	Check( CountItems( v ) == 1 && v->HasNamedPlayerItem( "weapon_knife" ), "infect: his weapons are removed, only the hand is left" );
}

void TestDamage( void )
{
	if( !tf_zombie_server::MatchOn())
	{
		Check( false, "damage: not a Zombie match" );
		return;
	}
	CBasePlayer *h1 = Human( nullptr, nullptr ), *h2 = Human( h1, nullptr );
	CBasePlayer *z1 = ZombieOf( nullptr ), *z2 = ZombieOf( z1 );
	if( !h1 || !h2 || !z1 || !z2 )
	{
		Check( false, "damage: needs 2 living humans and 2 living zombies (tf_dev_zombie_make)" );
		return;
	}
	const float ff = CVAR_GET_FLOAT( "mp_friendlyfire" );
	for( int pass = 0; pass < 2; pass++ )
	{
		CVAR_SET_FLOAT( "mp_friendlyfire", pass ? 1.0f : 0.0f );
		const char *tag = pass ? "mp_friendlyfire 1" : "mp_friendlyfire 0";
		Check( !g_pGameRules->FPlayerCanTakeDamage( h2, h1 ), UTIL_VarArgs( "damage (%s): a human never hurts a human", tag ));
		Check( !g_pGameRules->FPlayerCanTakeDamage( z2, z1 ), UTIL_VarArgs( "damage (%s): a zombie never hurts a zombie", tag ));
		Check( g_pGameRules->FPlayerCanTakeDamage( z1, h1 ), UTIL_VarArgs( "damage (%s): a human hurts a zombie (bullets, the knife, every grenade)", tag ));
		Check( !g_pGameRules->FPlayerCanTakeDamage( h1, z1 ), UTIL_VarArgs( "damage (%s): a zombie hurts a human only through the infection", tag ));
		Check( g_pGameRules->FPlayerCanTakeDamage( h1, h1 ) && g_pGameRules->FPlayerCanTakeDamage( z1, z1 ), UTIL_VarArgs( "damage (%s): self damage is allowed", tag ));
		Check( g_pGameRules->FPlayerCanTakeDamage( h1, CBaseEntity::Instance( INDEXENT( 0 ))), UTIL_VarArgs( "damage (%s): the world hurts anybody", tag ));
	}
	CVAR_SET_FLOAT( "mp_friendlyfire", ff );
}

// a human's grenade of `code` goes off 2 m from a zombie (and from a second human): the damage, the armour, the push, the blind
void TestGrenadeOnZombie( bool flash )
{
	if( !tf_zombie_server::MatchOn())
	{
		Check( false, "grenade: not a Zombie match" );
		return;
	}
	CBasePlayer *z = ArgPlayer( 2 );
	if( !z || !tf_zombie_server::IsZombie( z ))
		z = ZombieOf( nullptr );
	CBasePlayer *thrower = ArgPlayer( 3 ) ? ArgPlayer( 3 ) : Human( nullptr, nullptr );
	CBasePlayer *other = Human( thrower, nullptr );
	if( !z || !thrower || !tf_zombie_server::IsHuman( thrower ))
	{
		Check( false, "grenade: needs a living zombie and a living human thrower" );
		return;
	}
	const tf_grenade::Def *def = tf_grenade::DefFor( flash ? WEAPON_FLASHBANG : WEAPON_M61 );
	if( !def )
	{
		Check( false, "grenade: no such grenade def" );
		return;
	}
	const float two = 2.0f * tf_grenade::kInchesPerMeter;
	const Vector blast = z->pev->origin + Vector( two, 0, 0 );
	z->pev->health = z->pev->max_health = 2500.0f;
	z->pev->velocity = g_vecZero;
	const float armourBefore = z->pev->armorvalue;
	// a second human 2 m on the other side (the human's grenade never hurts him)
	float otherBefore = 0.0f;
	if( other )
	{
		UTIL_SetOrigin( other, z->pev->origin + Vector( 2.0f * two, 0, 0 ));
		other->pev->velocity = g_vecZero;
		other->pev->health = 100.0f;
		otherBefore = other->pev->health;
	}
	const Vector velBefore = z->pev->velocity;
	CPlayerGrenade *g = CPlayerGrenade::Throw( thrower, *def, blast, g_vecZero, 1.5f, "test" );
	g->pev->movetype = MOVETYPE_NONE;
	g->Detonate();
	const float lost = 2500.0f - z->pev->health;
	const float push = ( z->pev->velocity - velBefore ).Length();
	ALERT( at_console, "TFZOMBIETEST grenade kind=%s zombie=%d thrower=%d dist=2m lost=%.1f armour=%.0f->%.0f push=%.2f other-human-health=%.0f->%.0f\n", flash ? "flash" : "frag", z->entindex(), thrower->entindex(), lost, armourBefore, z->pev->armorvalue, push,
		otherBefore, other ? other->pev->health : 0.0f );
	if( flash )
	{
		Check( lost >= 11.0f && lost <= 15.1f, "flashbang at 2 m: the zombie loses 13 +- 2 HP (the existing concussion damage, up to 15)" );
		Check( push < 0.5f, "flashbang: no push (concussion has no knock-back)" );
	}
	else
	{
		Check( lost >= 60.0f && lost <= 150.1f, "frag at 2 m: the zombie loses the explosion damage (up to 150)" );
		Check( push <= tf_knockback::kInchesPerMeter * 1.5f + 1.0f, "frag: the push stays within the real-unit explosion limit (1.5 m/s)" );
	}
	Check( z->pev->armorvalue == armourBefore, "the zombie's armour is untouched" );
	if( other )
		Check( other->pev->health == otherBefore, "a human 2 m from the blast takes no damage (humans never hurt humans)" );
}

void Cmd_DevZombieMake_f( void )
{
	CBasePlayer *p = Target( 1 );
	const int hp = CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 2500;
	ALERT( at_console, "tf_dev_zombie_make player=%d -> %s\n", p ? p->entindex() : 0, p && tf_zombie_server::Zombify( p, tf_zombie_class::ClassId::Classic, hp, "test" ) ? "zombie" : "refused" );
}

void Cmd_DevZombieSkill_f( void )
{
	CBasePlayer *p = Target( 1 );
	const tf_zombie_class::SkillResult r = p ? tf_zombie_server::TryUseSkill( p ) : tf_zombie_class::SkillResult::NoSkill;
	ALERT( at_console, "tf_dev_zombie_skill player=%d result=%d\n", p ? p->entindex() : 0, (int)r );
}

void Cmd_DevZombieHuman_f( void )
{
	CBasePlayer *p = Target( 1 );
	if( p )
		tf_zombie_server::Humanize( p, "test" );
	ALERT( at_console, "tf_dev_zombie_human player=%d%s", p ? p->entindex() : 0, "\n" );
}

void Cmd_DevZombieDump_f( void )
{
	if( CMD_ARGC() > 2 )
	{
		if( CBasePlayer *t = (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 1 )))) t->pev->body = atoi( CMD_ARGV( 2 ));
	}
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || !p->pev )
			continue;
		char items[256] = "";
		for( int s = 0; s < MAX_ITEM_TYPES; s++ )
			for( CBasePlayerItem *it = p->m_rgpPlayerItems[s]; it; it = it->m_pNext )
			{
				strncat( items, STRING( it->pev->classname ), sizeof( items ) - strlen( items ) - 2 );
				strncat( items, " ", sizeof( items ) - strlen( items ) - 1 );
			}
		ALERT( at_console, "TFZOMBIEDUMP player=%d alive=%d zombie=%d body=%d model=%s items=[%s]\n", i, p->IsAlive() ? 1 : 0, tf_zombie_server::IsZombie( p ) ? 1 : 0, p->pev->body,
			STRING( p->pev->model ), items );
	}
}

void TestBody( void )
{
	if( !tf_zombie_server::MatchOn())
	{
		Check( false, "body: not a Zombie match" );
		return;
	}
	CBasePlayer *p = Target( 2 );
	if( !p )
	{
		Check( false, "body: no such living player" );
		return;
	}
	{
		tf_ghost_server::DevGrantScope grant;
		tf_vip_server::GrantScope pick;
		p->GiveNamedItem( "weapon_ak47" );
		p->GiveNamedItem( "weapon_c4" );
	}
	const bool hasC4 = p->HasNamedPlayerItem( "weapon_c4" );
	p->TF_UpdateCarrierBody();
	ALERT( at_console, "TFZOMBIETEST body before player=%d c4=%d body=%d\n", p->entindex(), hasC4 ? 1 : 0, p->pev->body );
	Check( !hasC4 || p->pev->body == 1 || ( p->m_pActiveItem && p->m_pActiveItem->TF_IsBomb()), "body: a human who carries the C4 out of hand wears the pack (body 1)" );
	Check( tf_zombie_server::Zombify( p, tf_zombie_class::ClassId::Classic, 2500, "test" ), "body: Zombify returns true" );
	p->TF_UpdateCarrierBody();
	bool bomb = false, gun = false;
	for( int s = 0; s < MAX_ITEM_TYPES; s++ )
		for( CBasePlayerItem *it = p->m_rgpPlayerItems[s]; it; it = it->m_pNext )
		{
			bomb = bomb || it->TF_IsBomb();
			gun = gun || ( it->iWeaponID() != WEAPON_KNIFE );
		}
	Check( !bomb && !p->HasNamedPlayerItem( "weapon_c4" ), "body: a zombie carries no C4" );
	Check( !gun && CountItems( p ) == 1, "body: a zombie carries only the knife (no back weapon)" );
	Check( p->pev->body == 0, "body: a zombie's body is 0 (no C4 pack) whichever model he wears" );
	// every zombie of the match, now (the dump line is the evidence of the other zombies)
	int zombies = 0, bad = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *z = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !z || !z->IsPlayer() || !tf_zombie_server::IsZombie( z ) || !z->IsAlive())
			continue;
		z->TF_UpdateCarrierBody();
		zombies++;
		bad += z->pev->body != 0 ? 1 : 0;
	}
	Check( zombies >= 1 && bad == 0, "body: every living zombie has body 0" );
	tf_zombie_server::Humanize( p, "test" );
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
	else if( !strcmp( stage, "body" ))
		TestBody();
	else if( !strcmp( stage, "speed" ))
		TestSpeed();
	else if( !strcmp( stage, "heal" ))
		TestHeal();
	else if( !strcmp( stage, "round" ))
		TestRound();
	else if( !strcmp( stage, "infect" ))
		TestInfect();
	else if( !strcmp( stage, "skill" ))
		TestSkill();
	else if( !strcmp( stage, "damage" ))
		TestDamage();
	else if( !strcmp( stage, "flash" ))
		TestGrenadeOnZombie( true );
	else if( !strcmp( stage, "frag" ))
		TestGrenadeOnZombie( false );
	else
	{
		ALERT( at_console, "usage: tf_test_zombie <match|look|zombify|speed|heal|skill|round|infect|damage|flash|frag>\n" );
		return;
	}
	ALERT( at_console, "tf_test_zombie: %d passed, %d failed\n", g_passed, g_failed );
}
}

static cvar_t tf_dev_zombie_countdown = { "tf_dev_zombie_countdown", "0", 0 };	// P15ci.3 test build: > 0 = the countdown of the next round in seconds (0 = 20)
static cvar_t tf_dev_zombie_pick = { "tf_dev_zombie_pick", "0", 0 };		// P15ci.3 test build: a player index = that player is the first zombie (0 = random)

void TF_Zombie_RegisterTest( void )
{
	CVAR_REGISTER( &tf_dev_zombie_countdown );
	CVAR_REGISTER( &tf_dev_zombie_pick );
	g_engfuncs.pfnAddServerCommand( "tf_test_zombie", Cmd_TestZombie_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_zombie_make", Cmd_DevZombieMake_f );	// P15ci.2: <player> [health]
	g_engfuncs.pfnAddServerCommand( "tf_dev_zombie_human", Cmd_DevZombieHuman_f );	// P15ci.2: <player>
	g_engfuncs.pfnAddServerCommand( "tf_dev_zombie_dump", Cmd_DevZombieDump_f );	// P15ci.7: every player's side, body, model and items
	g_engfuncs.pfnAddServerCommand( "tf_dev_zombie_skill", Cmd_DevZombieSkill_f );	// P15ci.4: <player>
}
#endif // TF_DEV_TESTS
