/*
tf_zombie_test.cpp - Tactical Force P15ci.1: tf_test_zombie (test build only)
  tf_test_zombie match: MatchOn, the resolution, the description and the published key agree with the map and tf_mode
  tf_test_zombie look:  every player is on the Human side (team 2) and wears the model and spawns on the spawn class of his look
  tf_test_zombie zombify [n]: (P15ci.2) player n (default the first living one) with a rifle, armour and a grenade becomes the Classic zombie in place; Humanize puts it all back
  tf_test_zombie body [n]:    (P15ci.7) a human with the C4 wears the pack (body 1); as a zombie: no C4, only the knife, body 0; every living zombie has body 0
  tf_test_zombie speed [n]:   (P15ci.2) the zombie's maxspeed, key and sv_maxspeed against the rule; every other player against the plain rule
  tf_test_zombie heal arm|check [n]: (P15ci.2) arm hurts a zombie to 1100 of 2500 (the cap is 1250, P15cr.1) and starts the count; check (3 s or more later) reads the healing events (one +150 to 1250, never above the cap)
  tf_test_zombie round:       (P15ci.3) the round's state: phase, countdown, the zombies and humans; every invariant of the phase (nobody is a zombie before the selection, the count after it)
  tf_test_zombie infect armoured|plain|stab [zombie [human]]: (P15ci.3) a zombie's hand hits a human through the real slash / stab code: infected at once, armour untouched before, +1 frag, no death
  tf_test_zombie damage:      (P15ci.3) the damage between the sides (same side never, human on zombie yes, zombie on human only through the infection, self yes, whatever mp_friendlyfire)
  tf_test_zombie flash|frag [zombie [thrower]]: (P15ci.3) a human's grenade at 2 m of a zombie: the damage, armour, push, blind; a human 2 m from the blast takes none
  tf_test_zombie skill arm|check|low [n]: (P15ci.4) arm presses the skill of a Ready zombie (Started, nothing paid, P15cr.1); check (any time later) reads the clock against the time since: Active and 275 u/s up to 10 s,
                           250 u/s and a refused press in the cooldown, Ready from 30 s; low: a press at 1 HP starts the sprint (P15cr.1: no NoHealth), the health stays and the press is not a hurt
  tf_test_zombie ammo:    (P15cw.2) the spare rounds of a human at spawn in a Zombie match: floors 90 (5.56, 7.62x39, 7.62 NATO), 120 (9x19), 56 (12-gauge), packs on top, a pick-up, a bot
  tf_test_zombie knock guns [zombie [human]]: (P15cw.1) a real M3 pull, a Glock 18 bullet and an AWP bullet (TF_FireBullets) on a zombie: the shove of each gun kind (465.1 / <= 212.6 / 318.9 u/s); run it on its own (after `knock` the zombie infects the host)
  tf_test_zombie knock [zombie [human]]: (P15ci.8) a human's bullet, frag, flashbang and fall damage on a zombie of a Live round: the shove, the cap, the stagger key, the 0.75 s interval
  tf_test_zombie knock check [n]: the stagger key is off again (0.3125 s or more after knock)
  tf_test_zombie chase [runs]: (P15cp.4) armed until a Live round has a zombie and a human: the human (a frozen, godded shooter) stands still; the zombie is put 25 m away on flat open ground and hunts him;
                           `runs` runs without a shot (the control), then `runs` runs with one 30-damage rifle bullet every 0.1 s; per run the arrival time (the zombie within 130 u, before his knife reaches the human); a summary line
  tf_test_zombie stepback [runs] [rifle|shotgun|pistol|sniper ...] (up to 4 kinds in a row): (P15cw.1) armed until a Live round has a zombie and a human: the human (godded, frozen) holds the gun of the kind (rifle weapon_ak47, shotgun weapon_m3,
                           pistol weapon_glock18, sniper weapon_awp) and hits a still zombie 6 m away once (rifle / pistol / sniper: one bullet of 30; shotgun: one real 6-pellet pull); logs
                           `TFZOMBIETEST stepback run= kind= travel= peak=` (metres the zombie reaches away from where he stood, within 0.6 s of the hit; his bot holds forward at the human) and a summary per kind
  tf_test_zombie regen [zombie]: (P15ci.8) a simulated clock (Frame run with a fake time): hurt every 2 s, a 0.4 hit, refused damage, a swing, resets; the first heal against the last hit
  tf_test_zombie sprintfx [zombie]: (P15cr.1) clientdata vuser2.y is 1 while the sprint runs and 0 before, after the 10 s and after Humanize
  tf_test_zombie blink [zombie [human]]: (P15ci.8) AddToFullPack sends renderfx 75 for a zombie below 20 % to a human host only; the heal across 20 %; no-side viewer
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
#include "weapons/m3.h"
#include "tf_bullets.h"
#include "weapons/tf_weapon_switch.h"
#include "tf_zombie_class.h"
#include "tf_player_melee.h"
#include "tf_player_grenade.h"
#include "weapons/tf_melee.h"
#include "weapons/tf_grenade.h"
#include "weapons/m61.h"
#include "weapons/tf_grenade_weapon.h"
#include "weapons/flashbang.h"
#include "tf_loadout_server.h"
#include "tf_magazines_server.h"
#include "weapons/tf_magazines.h"
#include "weapons/tf_ammo.h"
#include "weapons/tf_ammo_packs.h"
#include "tf_loadout_choice.h"
#include "tf_round_rules.h"
#include "tf_knockback.h"
#include "nav/tf_nav_world.h"
#include "weapons/tf_occlusion.h"
#include "entity_state.h"
#include "client.h"
#include "usercmd.h"
#include <string.h>
#include <math.h>

int AddToFullPack( struct entity_state_s *state, int e, edict_t *ent, edict_t *host, int hostflags, int player, unsigned char *pSet );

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
		p->pev->health = 1100.0f;	// P15cr.1: below the cap (1250 of 2500)
		p->pev->max_health = 2500.0f;
		tf_zombie_server::DevResetHeal( p );
		s_armedAt = gpGlobals->time;
		s_armedHealth = 1100;
		ALERT( at_console, "TFZOMBIETEST heal armed player=%d health=1100 max=2500 cap=1250 t=%.2f\n", p->entindex(), s_armedAt );
	}
	else if( !strcmp( sub, "check" ))
	{
		const int events = tf_zombie_server::DevHealCount( p );
		const float first = tf_zombie_server::DevFirstHealAt( p );
		const int cap = tf_zombie_rules::HealCap( (int)p->pev->max_health );
		const int wantHealth = s_armedHealth + 300 * events > cap ? cap : s_armedHealth + 300 * events;
		ALERT( at_console, "TFZOMBIETEST heal check events=%d first=%.2f armed=%.2f health=%.0f want=%d\n", events, first, s_armedAt, p->pev->health, wantHealth );
		Check( s_armedAt >= 0.0f, "heal: armed first" );
		Check( events >= 1 && first - s_armedAt >= 3.0f - 0.2f, "the first heal came 3 s or more after he stood still and unhurt" );
		Check( (int)p->pev->health == wantHealth && p->pev->health <= p->pev->max_health, "his health is the start plus 300 per heal, never above half of his start health (P15cr.1)" );
		Check( p->pev->health <= (float)cap, "heal: never above the cap" );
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
		Check( d->skill.healthCost == 0 && (int)p->pev->health == s_armedHealth, "skill: P15cr.1: the sprint is free, his health is the same after the press" );
		Check( tf_zombie_server::SkillActive( p ) && !strcmp( PhysValue( p, tf_speed::kZombiePhysKey ), "1s" ), "skill: Active and the key is 1s at once" );
		Check( tf_zombie_server::TryUseSkill( p ) == tf_zombie_class::SkillResult::NotReady && (int)p->pev->health == s_armedHealth, "skill: a second press while Active is NotReady and pays nothing" );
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
		// P15cr.1: no health refusal any more: at 1 HP the press starts the sprint and the health stays
		Check( tf_zombie_server::SkillReady( p ), "skill low: the zombie is Ready (wait for the cooldown first)" );
		p->pev->health = 1.0f;
		float hurt0 = 0, attack0 = 0, shove0 = 0;
		tf_zombie_server::DevClocks( p, hurt0, attack0, shove0 );
		const tf_zombie_class::SkillResult r = tf_zombie_server::TryUseSkill( p );
		Check( r == tf_zombie_class::SkillResult::Started && (int)p->pev->health == 1 && tf_zombie_server::SkillActive( p ), "skill low: at 1 HP the press starts the sprint (no NoHealth), nothing is paid" );
		float hurt = 0, attack = 0, shove = 0;
		tf_zombie_server::DevClocks( p, hurt, attack, shove );
		Check( hurt == hurt0, "skill low: the press does not count as being hurt (the hurt clock is the same)" );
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

// ---- P15ci.8 ----
void SetFlat( CBasePlayer *z )
{
	z->pev->flags |= FL_ONGROUND;
	z->pev->velocity = g_vecZero;
}

// one hit as a gun does it: the human's bullet is the inflictor and the attacker
float HitZombie( CBasePlayer *z, CBasePlayer *h, float dmg, int bits )
{
	z->pev->velocity.z = 0.0f;
	z->TakeDamage( h->pev, h->pev, dmg, bits );
	return z->pev->velocity.Length2D();
}

// tf_test_zombie knock climb [zombie [human]] (P15cp.3, cs_italy_cz): a 30-damage bullet on a zombie on the facade moulding (node 483) and on one in the air of a jump is not a shove (the
// damage still counts, no stagger); the same zombie on open ground is shoved
void TestKnockClimb( void )
{
	namespace kb = tf_knockback;
	if( !tf_zombie_server::MatchOn() || !tf_zombie_server::RoundLive() || tf_zombie_server::Phase() != tf_zombie_rules::ZPhase::Live )
	{
		Check( false, "knock climb: needs a Live Zombie round (the first zombies picked)" );
		return;
	}
	CBasePlayer *z = ArgPlayer( 3 );
	if( !z || !tf_zombie_server::IsZombie( z ))
		z = ZombieOf( nullptr );
	CBasePlayer *h = ArgPlayer( 4 ) ? ArgPlayer( 4 ) : Human( nullptr, nullptr );
	if( !z || !h || !tf_zombie_server::IsHuman( h ))
	{
		Check( false, "knock climb: needs a living zombie and a living human" );
		return;
	}
	const tf_nav::Graph &g = tf_nav_world::Graph();
	const int ledgeNode = CMD_ARGC() > 5 ? atoi( CMD_ARGV( 5 )) : 483;
	if( !g.Valid( ledgeNode ))
	{
		Check( false, "knock climb: the ledge node is not in the graph (cs_italy_cz node 483)" );
		return;
	}
	const float cap = kb::kZombieHitMaxMps * kb::kInchesPerMeter;
	z->pev->health = z->pev->max_health = 2500.0f;
	z->pev->flags |= FL_ONGROUND;
	// a: on the moulding
	UTIL_SetOrigin( z, tf_nav_world::ToVector( g.At( ledgeNode ).floor ) + Vector( 0, 0, 37.0f ));
	z->pev->flags |= FL_ONGROUND;
	UTIL_SetOrigin( h, z->pev->origin + Vector( 0, -200.0f, 0 ));		// the shooter stands away from the zombie (the push direction is along the line)
	Check( tf_zombie_server::OnClimbLedge( z ), "knock climb: the zombie on the moulding is on a narrow climb ledge" );
	tf_zombie_server::DevResetHeal( z );
	z->pev->velocity = Vector( 0, 0, 0 );
	const float hp0 = z->pev->health;
	z->TakeDamage( h->pev, h->pev, 30.0f, DMG_BULLET );
	Check( z->pev->health < hp0, "knock climb: the hit on the ledge still hurts" );
	Check( z->pev->velocity.Length2D() <= kb::kHitMaxMps * kb::kInchesPerMeter + 0.05f && !tf_zombie_server::Staggered( z ), "knock climb: on the moulding no shove and no stagger (only the P15cd.3 push, <= 9.84 u/s)" );
	// b: in the air of a climb (30 u risen 0.3 s after the take-off)
	tf_zombie_server::DevResetHeal( z );
	z->pev->flags &= ~FL_ONGROUND;
	tf_zombie_server::DevFakeTakeoff( z, 30.0f, 0.3f );
	z->pev->velocity = Vector( 0, 0, 100.0f );
	z->TakeDamage( h->pev, h->pev, 30.0f, DMG_BULLET );
	Check( z->pev->velocity.Length2D() <= kb::kHitMaxMps * kb::kInchesPerMeter + 0.05f && !tf_zombie_server::Staggered( z ), "knock climb: in the air 30 u above the take-off no shove and no stagger" );
	// c: in the air of a fall (feet below the take-off): shoved
	tf_zombie_server::DevResetHeal( z );
	tf_zombie_server::DevFakeTakeoff( z, -30.0f, 0.3f );
	z->pev->velocity = Vector( 0, 0, -100.0f );
	z->TakeDamage( h->pev, h->pev, 30.0f, DMG_BULLET );
	Check( z->pev->velocity.Length2D() > cap * 0.9f, "knock climb: a falling zombie (feet below the take-off) is shoved as before" );
	tf_zombie_server::DevFakeTakeoff( z, 0.0f, 100.0f );
	// d: on open ground (a node with no drop beside it): shoved
	int open = -1;
	for( int i = 0; i < g.Count() && i < 400 && open < 0; i++ )
	{
		UTIL_SetOrigin( z, tf_nav_world::ToVector( g.At( i ).floor ) + Vector( 0, 0, 37.0f ));
		z->pev->flags |= FL_ONGROUND;
		if( !tf_zombie_server::OnClimbLedge( z ))
			open = i;
	}
	if( open < 0 )
	{
		Check( false, "knock climb: no open-ground node found" );
		return;
	}
	UTIL_SetOrigin( h, z->pev->origin + Vector( 0, -200.0f, 0 ));
	tf_zombie_server::DevResetHeal( z );
	z->pev->velocity = Vector( 0, 0, 0 );
	z->TakeDamage( h->pev, h->pev, 30.0f, DMG_BULLET );
	Check( z->pev->velocity.Length2D() > cap * 0.9f && tf_zombie_server::Staggered( z ), "knock climb: the same zombie on open ground is shoved 265.7 u/s and staggers" );
	ALERT( at_console, "TFZOMBIETEST knock climb ledge-node=%d open-node=%d zombie=%d human=%d\n", ledgeNode, open, z->entindex(), h->entindex());
}

bool GiveGun( CBasePlayer *p, const char *classname );	// below, with the chase

// tf_test_zombie knock guns [zombie [human]] (P15cw.1): a real M3 pull (6 pellets) from 40 u, a Glock 18 bullet and an AWP bullet through TF_FireBullets / ApplyMultiDamage: the shove of each gun kind
void TestKnockGuns( void )
{
	namespace kb = tf_knockback;
	if( !tf_zombie_server::MatchOn() || !tf_zombie_server::RoundLive() || tf_zombie_server::Phase() != tf_zombie_rules::ZPhase::Live )
	{
		Check( false, "knock guns: needs a Live Zombie round (the first zombies picked)" );
		return;
	}
	CBasePlayer *z = ArgPlayer( 3 );
	if( !z || !tf_zombie_server::IsZombie( z ))
		z = ZombieOf( nullptr );
	CBasePlayer *h = ArgPlayer( 4 ) ? ArgPlayer( 4 ) : Human( nullptr, nullptr );
	if( !z || !h || !tf_zombie_server::IsHuman( h ))
	{
		Check( false, "knock guns: needs a living zombie and a living human" );
		return;
	}
	const struct { const char *cls; int bullet, pellets; float dist; tf_magazines::Kind kind; const char *name; } rows[] = {
		{ "weapon_m3", BULLET_PLAYER_12GAUGE, M3_PELLETS, M3_DISTANCE, tf_magazines::Kind::Shotgun, "M3 pull" },
		{ "weapon_glock18", BULLET_PLAYER_9MM_GLOCK18, 1, 8192.0f, tf_magazines::Kind::Pistol, "Glock 18 bullet" },
		{ "weapon_awp", BULLET_PLAYER_338MAG, 1, 8192.0f, tf_magazines::Kind::Sniper, "AWP bullet" },
	};
	for( const auto &r : rows )
	{
		if( !GiveGun( h, r.cls ))
		{
			Check( false, r.name );
			ALERT( at_console, "TFZOMBIETEST knock guns: %s was not given (is its model installed?)%c", r.cls, 10 );
			continue;
		}
		z->pev->health = z->pev->max_health = 2500.0f;
		tf_zombie_server::DevResetHeal( z );
		for( int turn = 0; turn < 4; turn++ )	// Face turns a quarter each call: take the way with a clear line from the eye to the zombie (a wall there would stop the pellets) and flat ground under him
		{
			Face( h, z );
			TraceResult clear;
			UTIL_TraceLine( h->EyePosition(), z->pev->origin + Vector( 0, 0, 10.0f ), ignore_monsters, h->edict(), &clear );
			if( clear.flFraction >= 1.0f && !tf_zombie_server::OnClimbLedge( z ))	// and not on a narrow climb ledge (P15cp.3: no shove there)
				break;
		}
		z->pev->velocity = g_vecZero;
		z->pev->flags |= FL_ONGROUND;
		Vector dir = z->pev->origin - h->pev->origin;
		dir.z = 0.0f;
		dir = dir.Normalize();
		const Vector src = h->EyePosition();
		Vector aim = ( z->pev->origin + Vector( 0, 0, 10.0f ) - src ).Normalize();
		Vector right = CrossProduct( Vector( 0, 0, 1 ), aim ).Normalize();
		const Vector up = CrossProduct( aim, right );
		const matrix3x3 orientation( aim.x, aim.y, aim.z, right.x, right.y, right.z, up.x, up.y, up.z );
		const float hp0 = z->pev->health;
		TF_FireBullets( h, r.pellets, src, orientation, r.dist, 0.0f, r.bullet, 4242, 0, nullptr );
		const float lost = hp0 - z->pev->health, speed = z->pev->velocity.x * dir.x + z->pev->velocity.y * dir.y;
		const float want = kb::ZombieShoveSpeed( tf_damage_kind::Kind::Bullet, lost, r.kind );
		ALERT( at_console, "TFZOMBIETEST knock guns %s kind=%s lost=%.1f speed=%.1f want=%.1f max=%.1f%c", r.name, tf_magazines::KindName( r.kind ), lost, speed, want, kb::ZombieShoveMax( tf_damage_kind::Kind::Bullet, r.kind ), 10 );
		Check( lost > 0.0f && fabsf( speed - want ) < 1.0f, r.name );
		Check( r.kind != tf_magazines::Kind::Shotgun || ( lost >= 60.0f && fabsf( speed - 465.1f ) < 1.0f ), "knock guns: a close M3 pull (summed pellets 60 or more) pushes 465.1 u/s" );
		Check( r.kind != tf_magazines::Kind::Sniper || fabsf( speed - 318.9f ) < 1.0f, "knock guns: an AWP bullet pushes 318.9 u/s" );
		Check( r.kind != tf_magazines::Kind::Pistol || speed <= 212.7f, "knock guns: a Glock bullet pushes at most 212.6 u/s" );
	}
	z->pev->velocity = g_vecZero;
	tf_zombie_server::DevResetHeal( z );
}

void TestKnock( void )
{
	if( CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "guns" ))
	{
		TestKnockGuns();
		return;
	}
	if( CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "climb" ))
	{
		TestKnockClimb();
		return;
	}
	namespace kb = tf_knockback;
	const char *sub = CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "";
	if( !strcmp( sub, "check" ))
	{
		CBasePlayer *p = Target( 3 );
		if( !p || !tf_zombie_server::IsZombie( p ))
		{
			Check( false, "knock check: the target is no living zombie" );
			return;
		}
		ALERT( at_console, "TFZOMBIETEST knock check player=%d staggered=%d key=%s\n", p->entindex(), tf_zombie_server::Staggered( p ) ? 1 : 0, PhysValue( p, tf_speed::kZombieStaggerPhysKey ));
		Check( !tf_zombie_server::Staggered( p ) && !strcmp( PhysValue( p, tf_speed::kZombieStaggerPhysKey ), "0" ), "knock check: the stagger is over and the key tfzk is 0" );
		return;
	}
	if( !tf_zombie_server::MatchOn() || !tf_zombie_server::RoundLive() || tf_zombie_server::Phase() != tf_zombie_rules::ZPhase::Live )
	{
		Check( false, "knock: needs a Live Zombie round (the first zombies picked)" );
		return;
	}
	CBasePlayer *z = ArgPlayer( 2 );
	if( !z || !tf_zombie_server::IsZombie( z ))
		z = ZombieOf( nullptr );
	CBasePlayer *h = ArgPlayer( 3 ) ? ArgPlayer( 3 ) : Human( nullptr, nullptr );
	if( !z || !h || !tf_zombie_server::IsHuman( h ))
	{
		Check( false, "knock: needs a living zombie and a living human" );
		return;
	}
	if( !GiveGun( h, "weapon_ak47" ))	// P15cw.1: a bullet shove takes the gun kind; the rifle is the base (1.0)
		Check( false, "knock: the rifle was not given" );
	const float cap = kb::kZombieHitMaxMps * kb::kInchesPerMeter, blastCap = kb::kZombieBlastMaxMps * kb::kInchesPerMeter;
	z->pev->health = z->pev->max_health = 2500.0f;
	// a: a standing zombie hit by a 40-damage bullet (capped at 30's value): 265.7 u/s along the line from the shooter, the vertical speed untouched, the stagger key on
	Face( h, z );
	tf_zombie_server::DevResetHeal( z );
	z->pev->velocity = Vector( 0, 0, 37.0f );
	Vector dir = z->pev->origin - h->pev->origin;
	dir.z = 0.0f;
	dir = dir.Normalize();
	z->TakeDamage( h->pev, h->pev, 40.0f, DMG_BULLET );
	Vector v = z->pev->velocity;
	ALERT( at_console, "TFZOMBIETEST knock standing v=%.1f,%.1f,%.1f want %.1f along %.2f,%.2f\n", v.x, v.y, v.z, cap, dir.x, dir.y );
	Check( fabsf( v.x * dir.x + v.y * dir.y - cap ) < 0.5f && fabsf( v.x * dir.y - v.y * dir.x ) < 0.5f, "knock: a standing zombie is shoved 265.7 +- 0.5 u/s straight away from the shooter" );
	Check( v.z == 37.0f, "knock: his vertical speed is not changed" );
	Check( tf_zombie_server::Staggered( z ) && !strcmp( PhysValue( z, tf_speed::kZombieStaggerPhysKey ), "1" ), "knock: the stagger starts and the key tfzk is 1" );
	Check( fabsf( tf_zombie_server::SpeedFactor( z ) * tf_speed::kBaseMaxSpeed - 250.0f * 0.2f ) < 1.0f, "knock: his top speed is a fifth (50 u/s) while staggered" );
	// b: a second hit 0 s later (inside the 0.75 s): the P15cd.3 push only (<= 9.84 u/s, P15cd.3)
	const Vector v1 = z->pev->velocity;
	z->TakeDamage( h->pev, h->pev, 40.0f, DMG_BULLET );
	Check(( z->pev->velocity - v1 ).Length2D() <= kb::kHitMaxMps * kb::kInchesPerMeter + 0.05f, "knock: a second hit inside the interval pushes by the P15cd.3 rule only (<= 9.84 u/s, P15cd.3)" );
	// c: running 250 at the shooter: the speed toward him is removed first
	tf_zombie_server::DevResetHeal( z );
	z->pev->velocity = Vector( -dir.x * 250.0f, -dir.y * 250.0f, 0 );
	z->TakeDamage( h->pev, h->pev, 60.0f, DMG_BULLET );
	v = z->pev->velocity;
	Check( fabsf( v.x * dir.x + v.y * dir.y - cap ) < 0.5f, "knock: a zombie running 250 at the shooter ends 265.7 away (60 damage is capped at 30's value)" );
	// d: a small hit (5 damage) gives the quarter floor
	tf_zombie_server::DevResetHeal( z );
	z->pev->velocity = g_vecZero;
	z->TakeDamage( h->pev, h->pev, 5.0f, DMG_BULLET );
	Check( fabsf( z->pev->velocity.x * dir.x + z->pev->velocity.y * dir.y - cap * 0.25f ) < 0.5f, "knock: 5 damage gives a quarter of the push (66.4 u/s)" );
	// e: a frag (blast, 100 damage from the grenade at the shooter's place): 354.3 u/s
	tf_zombie_server::DevResetHeal( z );
	z->pev->velocity = g_vecZero;
	z->TakeDamage( h->pev, h->pev, 100.0f, DMG_BLAST );
	Check( fabsf( z->pev->velocity.x * dir.x + z->pev->velocity.y * dir.y - blastCap ) < 0.5f && z->pev->velocity.z == 0.0f, "knock: a frag of 100 damage shoves 354.3 u/s, never upward" );
	// f: a flashbang (concussion) and a fall: no shove (concussion none; a fall keeps the P15cd.3 push)
	tf_zombie_server::DevResetHeal( z );
	z->pev->velocity = g_vecZero;
	z->TakeDamage( h->pev, h->pev, 20.0f, DMG_CONCUSSION );
	Check( z->pev->velocity.Length() < 0.5f && !tf_zombie_server::Staggered( z ), "knock: a flashbang does not push and does not stagger" );
	z->pev->velocity = g_vecZero;
	z->TakeDamage( h->pev, h->pev, 30.0f, DMG_FALL );
	Check( !tf_zombie_server::Staggered( z ), "knock: fall damage does not stagger (the P15cd.3 push rule)" );
	// g: a zombie's own self damage and a human victim keep P15cd.3
	h->pev->health = 100.0f;
	h->pev->velocity = g_vecZero;
	h->TakeDamage( h->pev, h->pev, 40.0f, DMG_BULLET );
	Check( h->pev->velocity.Length2D() <= kb::kHitMaxMps * kb::kInchesPerMeter + 0.05f && !strcmp( PhysValue( h, tf_speed::kZombieStaggerPhysKey ), "0" ) || !PhysValue( h, tf_speed::kZombieStaggerPhysKey )[0], "knock: a human hit keeps the P15cd.3 push (<= 9.84 u/s, P15cd.3), no stagger" );
	tf_zombie_server::DevResetHeal( z );
	z->pev->velocity = g_vecZero;
	z->pev->health = 2500.0f;
	z->TakeDamage( z->pev, z->pev, 40.0f, DMG_BULLET );
	Check( !tf_zombie_server::Staggered( z ), "knock: a zombie hurting himself is not shoved" );
	tf_zombie_server::DevResetHeal( z );
	z->pev->velocity = g_vecZero;
	z->pev->health = z->pev->max_health = 2500.0f;
	ALERT( at_console, "TFZOMBIETEST knock armed zombie=%d human=%d (tf_test_zombie knock check %d)\n", z->entindex(), h->entindex(), z->entindex() );
	z->TakeDamage( h->pev, h->pev, 40.0f, DMG_BULLET );
}

// runs Frame with a fake clock for `seconds` from base: the zombie stands still on the ground; `events` fire at their times; returns the time of the first heal (-1 none)
struct Event { float at; int kind; };	// 0 hit by the human (0.4 damage), 1 hit by a zombie (refused), 2 a swing, 3 a move (speed 100 for 0.1 s)
float RunClock( CBasePlayer *z, CBasePlayer *h, CBasePlayer *z2, float base, float seconds, const Event *ev, int n )
{
	const float real = gpGlobals->time;
	float first = -1.0f;
	const int healsBefore = tf_zombie_server::DevHealCount( z );
	for( float t = 0.0f; t <= seconds; t += 0.1f )
	{
		gpGlobals->time = base + t;
		SetFlat( z );
		for( int k = 0; k < n; k++ )
		{
			if( fabsf( ev[k].at - t ) > 0.05f )
				continue;
			if( ev[k].kind == 0 ) z->TakeDamage( h->pev, h->pev, 0.4f, DMG_BULLET );
			else if( ev[k].kind == 1 && z2 ) z->TakeDamage( z2->pev, z2->pev, 5.0f, DMG_BULLET );
			else if( ev[k].kind == 2 ) tf_zombie_server::OnStrike( z );
			else if( ev[k].kind == 3 ) z->pev->velocity = Vector( 100.0f, 0, 0 );
		}
		tf_zombie_server::Frame();
		if( first < 0.0f && tf_zombie_server::DevHealCount( z ) > healsBefore )
			first = t;
		if( tf_zombie_server::DevHealCount( z ) > healsBefore && first >= 0.0f )
			z->pev->health = 1000.0f;	// the next scenario step is not about the second tick
	}
	gpGlobals->time = real;
	return first;
}

void TestRegen( void )
{
	if( !tf_zombie_server::MatchOn())
	{
		Check( false, "regen: not a Zombie match" );
		return;
	}
	CBasePlayer *z = ArgPlayer( 2 );
	if( !z || !tf_zombie_server::IsZombie( z ))
		z = ZombieOf( nullptr );
	CBasePlayer *h = Human( nullptr, nullptr ), *z2 = ZombieOf( z );
	if( !z || !h )
	{
		Check( false, "regen: needs a living zombie and a living human" );
		return;
	}
	const float t0 = gpGlobals->time + 1000.0f;	// far from the real clock
	// a: hurt every 2 s from 1 to 11 s (0.4 damage: the health shown does not change): no heal, the first heal 3 s after the last hit (14 s)
	z->pev->health = 1000.0f; z->pev->max_health = 2500.0f;
	tf_zombie_server::DevResetHeal( z );
	{
		const Event ev[] = { { 1.0f, 0 }, { 3.0f, 0 }, { 5.0f, 0 }, { 7.0f, 0 }, { 9.0f, 0 }, { 11.0f, 0 } };
		const float first = RunClock( z, h, z2, t0, 20.0f, ev, 6 );
		ALERT( at_console, "TFZOMBIETEST regen a first-heal=%.1f (hits at 1..11 every 2 s)\n", first );
		Check( first > 13.8f && first < 14.4f, "regen: hurt every 2 s (a 0.4 hit leaves the shown health the same): no heal until 3 s after the last hit" );
	}
	// b: damage refused by the side gate (a zombie's hand) does not delay
	z->pev->health = 1000.0f;
	tf_zombie_server::DevResetHeal( z );
	if( z2 )
	{
		const Event ev[] = { { 1.0f, 1 } };
		const float first = RunClock( z, h, z2, t0 + 100.0f, 8.0f, ev, 1 );
		ALERT( at_console, "TFZOMBIETEST regen b first-heal=%.1f (a zombie's hit at 1 s)\n", first );
		Check( first > 3.0f && first < 3.6f, "regen: damage refused by the rules does not delay the healing (still 0.3 s + 3 s)" );
	}
	// c: a swing restarts the 3 s
	z->pev->health = 1000.0f;
	tf_zombie_server::DevResetHeal( z );
	{
		const Event ev[] = { { 2.0f, 2 } };
		const float first = RunClock( z, h, z2, t0 + 200.0f, 8.0f, ev, 1 );
		ALERT( at_console, "TFZOMBIETEST regen c first-heal=%.1f (a swing at 2 s)\n", first );
		Check( first > 4.8f && first < 5.4f, "regen: a swing (hit or miss) restarts the 3 s: the first heal at about 5 s" );
	}
	// d: a move restarts it
	z->pev->health = 1000.0f;
	tf_zombie_server::DevResetHeal( z );
	{
		const Event ev[] = { { 2.0f, 3 } };
		const float first = RunClock( z, h, z2, t0 + 300.0f, 9.0f, ev, 1 );
		ALERT( at_console, "TFZOMBIETEST regen d first-heal=%.1f (a move at 2 s)\n", first );
		Check( first > 5.0f && first < 5.9f, "regen: a move restarts it (still 0.3 s after the move, then 3 s)" );
	}
	// e: no event: the first heal 3.3 s after he is still
	z->pev->health = 1000.0f;
	tf_zombie_server::DevResetHeal( z );
	{
		const float first = RunClock( z, h, z2, t0 + 400.0f, 6.0f, nullptr, 0 );
		Check( first > 3.0f && first < 3.6f, "regen: still and unhurt: the first heal at about 3.3 s (as before P15ci.8)" );
	}
	// g: P15cr.1 the cap: from 1100 of 2500 he heals once (+150, to 1250) and then never again, however long he stands still
	z->pev->health = 1100.0f;
	tf_zombie_server::DevResetHeal( z );
	{
		const float real = gpGlobals->time;
		const int before = tf_zombie_server::DevHealCount( z );
		for( float t = 0.0f; t <= 16.0f; t += 0.1f )
		{
			gpGlobals->time = t0 + 500.0f + t;
			SetFlat( z );
			tf_zombie_server::Frame();
		}
		gpGlobals->time = real;
		ALERT( at_console, "TFZOMBIETEST regen g health=%.0f heals=%d cap=%d\n", z->pev->health, tf_zombie_server::DevHealCount( z ) - before, tf_zombie_rules::HealCap( (int)z->pev->max_health ));
		Check( (int)z->pev->health == 1250 && tf_zombie_server::DevHealCount( z ) - before == 1, "regen: P15cr.1: from 1100 of 2500 one heal to 1250, then nothing for 13 s" );
		z->pev->health = 2000.0f;
		tf_zombie_server::DevResetHeal( z );
		const int b2 = tf_zombie_server::DevHealCount( z );
		for( float t = 0.0f; t <= 8.0f; t += 0.1f )
		{
			gpGlobals->time = t0 + 600.0f + t;
			SetFlat( z );
			tf_zombie_server::Frame();
		}
		gpGlobals->time = real;
		Check( (int)z->pev->health == 2000 && tf_zombie_server::DevHealCount( z ) == b2, "regen: P15cr.1: at 2000 of 2500 (above the cap) he never heals and is never lowered" );
	}
	// f: the clocks are cleared by Humanize / Zombify / DevResetHeal
	{
		float hurt = 0, attack = 0, shove = 0;
		tf_zombie_server::OnStrike( z );
		z->TakeDamage( h->pev, h->pev, 40.0f, DMG_BULLET );
		tf_zombie_server::DevClocks( z, hurt, attack, shove );
		Check( hurt >= 0.0f && attack >= 0.0f && shove >= 0.0f, "regen: a hit, a swing and the shove are on the clocks" );
		const int hp = (int)z->pev->max_health;
		tf_zombie_server::Humanize( z, "test" );
		tf_zombie_server::DevClocks( z, hurt, attack, shove );
		Check( hurt < 0.0f && attack < 0.0f && shove < 0.0f && !tf_zombie_server::Staggered( z ), "regen: Humanize clears the hurt, attack and shove clocks and the stagger" );
		tf_zombie_server::Zombify( z, tf_zombie_class::ClassId::Classic, hp, "test" );
		tf_zombie_server::DevClocks( z, hurt, attack, shove );
		Check( hurt < 0.0f && attack < 0.0f && shove < 0.0f, "regen: a new zombie starts with no pending block" );
	}
	tf_zombie_server::DevResetHeal( z );
	z->pev->health = z->pev->max_health = 2500.0f;
}

// tf_test_zombie sprintfx [zombie]: P15cr.1 the flag the client turns into the wider view: clientdata vuser2.y is 1 while the zombie's sprint runs, 0 before, after the 10 s, after Humanize
float SprintFlag( CBasePlayer *z )
{
	struct clientdata_s cd;
	memset( &cd, 0, sizeof( cd ));
	UpdateClientData( z->edict(), 1, &cd );
	return cd.vuser2.y;
}

void TestSprintFx( void )
{
	if( !tf_zombie_server::MatchOn())
	{
		Check( false, "sprintfx: not a Zombie match" );
		return;
	}
	CBasePlayer *z = ArgPlayer( 2 );
	if( !z || !tf_zombie_server::IsZombie( z ))
		z = ZombieOf( nullptr );
	if( !z )
	{
		Check( false, "sprintfx: needs a living zombie" );
		return;
	}
	const float real = gpGlobals->time;
	const int hp = (int)z->pev->max_health;
	gpGlobals->time = real + 200.0f;	// every clock is Ready
	Check( tf_zombie_server::SkillReady( z ) && SprintFlag( z ) == 0.0f, "sprintfx: Ready: the flag is 0" );
	z->pev->health = 1.0f;
	const tf_zombie_class::SkillResult r = tf_zombie_server::TryUseSkill( z );
	Check( r == tf_zombie_class::SkillResult::Started && SprintFlag( z ) == 1.0f && (int)z->pev->health == 1, "sprintfx: the sprint starts at 1 HP for nothing and the flag is 1" );
	gpGlobals->time = real + 205.0f;
	Check( SprintFlag( z ) == 1.0f, "sprintfx: still 1 five seconds into the sprint" );
	gpGlobals->time = real + 211.0f;
	Check( SprintFlag( z ) == 0.0f, "sprintfx: 0 after the 10 s" );
	gpGlobals->time = real + 240.0f;	// the 20 s cooldown is over
	z->pev->health = z->pev->max_health;
	Check( tf_zombie_server::TryUseSkill( z ) == tf_zombie_class::SkillResult::Started && SprintFlag( z ) == 1.0f, "sprintfx: the second sprint sets the flag again" );
	tf_zombie_server::Humanize( z, "test" );
	Check( SprintFlag( z ) == 0.0f, "sprintfx: Humanize turns the flag off" );
	tf_zombie_server::Zombify( z, tf_zombie_class::ClassId::Classic, hp, "test" );
	Check( SprintFlag( z ) == 0.0f, "sprintfx: a new zombie life starts with the flag 0" );
	gpGlobals->time = real;
	tf_zombie_server::DevResetHeal( z );
	z->pev->health = z->pev->max_health = 2500.0f;
}

void TestBlink( void )
{
	if( !tf_zombie_server::MatchOn())
	{
		Check( false, "blink: not a Zombie match" );
		return;
	}
	CBasePlayer *z = ArgPlayer( 2 );
	if( !z || !tf_zombie_server::IsZombie( z ))
		z = ZombieOf( nullptr );
	CBasePlayer *h = ArgPlayer( 3 ) ? ArgPlayer( 3 ) : Human( nullptr, nullptr );
	CBasePlayer *z2 = ZombieOf( z );
	if( !z || !h )
	{
		Check( false, "blink: needs a living zombie and a living human" );
		return;
	}
	Face( h, z );
	z->pev->max_health = 2500.0f;
	struct entity_state_s st;
	auto sent = [&]( CBasePlayer *target, CBasePlayer *viewer, bool &ok ) -> int
	{
		memset( &st, 0, sizeof( st ));
		ok = AddToFullPack( &st, target->entindex(), target->edict(), viewer->edict(), 0, 1, NULL ) != 0;
		return st.renderfx;
	};
	bool ok = false;
	z->pev->health = 499.0f;
	int fx = sent( z, h, ok );
	Check( ok && fx == tf_occlusion::kRenderFxTfLowHealth, "blink: a zombie at 499 / 2500 is sent to a human host with renderfx 75" );
	z->pev->health = 500.0f;
	fx = sent( z, h, ok );
	Check( ok && fx != tf_occlusion::kRenderFxTfLowHealth, "blink: at exactly 20 % (500 / 2500) he does not blink" );
	z->pev->health = 1.0f;
	fx = sent( z, h, ok );
	Check( ok && fx == tf_occlusion::kRenderFxTfLowHealth, "blink: at 1 HP he blinks" );
	if( z2 )
	{
		fx = sent( z, z2, ok );
		Check( ok && fx != tf_occlusion::kRenderFxTfLowHealth, "blink: a zombie viewer is not sent the blink" );
	}
	Check( z->pev->renderfx == 0.0f || z->pev->renderfx != tf_occlusion::kRenderFxTfLowHealth, "blink: the zombie's own pev->renderfx is untouched" );
	Check( tf_zombie_server::LowHealthFor( z, nullptr ) && !tf_zombie_server::LowHealthFor( z, z ), "blink: a viewer with no side sees it, the zombie himself does not" );
	z->pev->health = 400.0f;
	h->pev->health = 20.0f;
	Check( !tf_zombie_server::LowHealthFor( h, z ) && !tf_zombie_server::LowHealthFor( h, h ), "blink: a human below 20 % never blinks" );
	h->pev->health = 100.0f;
	const int dead = z->pev->deadflag;
	z->pev->deadflag = DEAD_DEAD;
	Check( !tf_zombie_server::LowHealthFor( z, h ), "blink: a dead zombie does not blink" );
	z->pev->deadflag = dead;
	// a heal across 20 %: 400 + 300 = 700 stops it
	z->pev->health = 700.0f;
	fx = sent( z, h, ok );
	Check( ok && fx != tf_occlusion::kRenderFxTfLowHealth, "blink: after a heal to 700 / 2500 he no longer blinks" );
	z->pev->health = z->pev->max_health = 2500.0f;
}

// tf_test_zombie knocktrace [zombie [human]]: one bullet on a zombie that is running (a zombie bot hunting the human), then the zombie's speed and his distance to the shooter every frame for 1.2 s
int g_traceZ = 0, g_traceH = 0;
float g_traceStart = -1.0f;
void TestKnockTrace( void )
{
	CBasePlayer *z = ArgPlayer( 2 );
	if( !z || !tf_zombie_server::IsZombie( z ))
		z = ZombieOf( nullptr );
	CBasePlayer *h = ArgPlayer( 3 ) ? ArgPlayer( 3 ) : Human( nullptr, nullptr );
	if( !tf_zombie_server::MatchOn() || !tf_zombie_server::RoundLive() || !z || !h )
	{
		Check( false, "knocktrace: needs a Live round, a living zombie and a living human" );
		return;
	}
	g_traceZ = z->entindex();
	g_traceH = h->entindex();
	g_traceStart = gpGlobals->time;
	ALERT( at_console, "TFZOMBIETEST trace start zombie=%d human=%d skill=%d\n", g_traceZ, g_traceH, tf_zombie_server::SkillActive( z ) ? 1 : 0 );
	z->TakeDamage( h->pev, h->pev, 36.0f, DMG_BULLET );
}

// P15cw.1: gives a human the gun of a class directly (a touch pick-up is refused by the carry rules; this is about the shove) and selects it
bool GiveGun( CBasePlayer *p, const char *classname )
{
	if( p->m_pActiveItem && FClassnameIs( p->m_pActiveItem->pev, classname ))
		return true;
	p->RemoveAllItems( FALSE );
	if( CBaseEntity *ent = CreateEntityByName( classname ))
	{
		ent->SetAbsOrigin( p->GetAbsOrigin());
		ent->pev->spawnflags |= SF_NORESPAWN;
		if( DispatchSpawn( ent->edict()) >= 0 )
		{
			CBasePlayerItem *it = (CBasePlayerItem *)ent;
			if( p->AddPlayerItem( it ))
				it->AttachToPlayer( p );
		}
	}
	p->SelectItem( classname, tf_weapon_switch::How::Instant );
	return p->m_pActiveItem && FClassnameIs( p->m_pActiveItem->pev, classname );
}

// tf_test_zombie chase [runs] (P15cp.4): the measured effect of the shove, a zombie bot hunting a standing, godded human (the shooter) who fires one 30-damage bullet every 0.1 s
struct Chase
{
	bool on = false, placed = false, fire = false;
	int runs = 0, run = 0, phase = 0;	// phase 0 the control (no shot), 1 the shooting runs
	float runStart = 0.0f, nextShot = 0.0f, nextRun = 0.0f, d0 = 0.0f;
	Vector anchor;
	float sumT[2] = { 0, 0 };
	int arrived[2] = { 0, 0 }, failed[2] = { 0, 0 }, skillRuns[2] = { 0, 0 }, shots = 0, shoves = 0;
	int zIdx = 0;
	bool skill = false;
	float yaw = 0.0f;	// the direction of the run: the human looks down it
};
Chase g_ch;

bool ChaseFlat( CBasePlayer *h, const Vector &from, const Vector &to )
{
	TraceResult tr;
	UTIL_TraceHull( from + Vector( 0, 0, 17.0f ), to + Vector( 0, 0, 17.0f ), ignore_monsters, human_hull, h->edict(), &tr );	// a step (17 u) higher: rubble under a step is walked over
	if( tr.flFraction < 1.0f || tr.fStartSolid )
		return false;
	for( int i = 0; i <= 8; i++ )
	{
		const Vector at = from + ( to - from ) * ( (float)i / 8.0f );
		UTIL_TraceLine( at, at - Vector( 0, 0, 60.0f ), ignore_monsters, h->edict(), &tr );
		if( tr.flFraction >= 1.0f || fabsf( at.z - tr.vecEndPos.z - 36.0f ) > 10.0f )
			return false;
	}
	return true;
}

// the first standing place near any player with at least 4 flat open 25 m lines (15 degrees apart)
bool ChaseFindAnchor( CBasePlayer *h, Vector &anchor )
{
	Vector bases[8];
	int nb = 0;
	for( int i = 1; i <= gpGlobals->maxClients && nb < 8; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && p->pev && p->IsAlive())
			bases[nb++] = p->pev->origin;
	}
	int best = 0, cells = 0;
	for( int b = 0; b < nb; b++ )
		for( int dx = -3000; dx <= 3000; dx += 200 )
			for( int dy = -3000; dy <= 3000; dy += 200 )
			{
				TraceResult tr;
				const Vector top = bases[b] + Vector( (float)dx, (float)dy, 40.0f );
				UTIL_TraceLine( top, top - Vector( 0, 0, 400.0f ), ignore_monsters, h->edict(), &tr );
				if( tr.flFraction >= 1.0f || tr.fAllSolid || tr.fStartSolid )
					continue;
				const Vector at = tr.vecEndPos + Vector( 0, 0, 37.0f );
				UTIL_TraceHull( at, at, ignore_monsters, human_hull, h->edict(), &tr );
				if( tr.fStartSolid || tr.fAllSolid )
					continue;
				int lines = 0;
				for( int k = 0; k < 24; k++ )
				{
					UTIL_MakeVectors( Vector( 0, 15.0f * (float)k, 0 ));
					lines += ChaseFlat( h, at, at + gpGlobals->v_forward * ( 25.0f * 39.37f )) ? 1 : 0;
				}
				best = lines > best ? lines : best;
				cells++;
				if( lines >= 2 )
				{
					anchor = at;
					ALERT( at_console, "TFZOMBIETEST chase anchor=%.0f,%.0f,%.0f lines=%d\n", at.x, at.y, at.z, lines );
					return true;
				}
			}
	ALERT( at_console, "TFZOMBIETEST chase anchor search: %d standing cells, best %d lines\n", cells, best );
	return false;
}

bool ChasePlace( CBasePlayer *z, CBasePlayer *h, int run, float metres = 25.0f )
{
	int valid = 0, total = 0;
	for( int k = 0; k < 24; k++ )
	{
		UTIL_MakeVectors( Vector( 0, 15.0f * (float)k, 0 ));
		total += ChaseFlat( h, g_ch.anchor, g_ch.anchor + gpGlobals->v_forward * ( 25.0f * 39.37f )) ? 1 : 0;
	}
	if( total < 1 )
		return false;
	for( int k = 0; k < 24; k++ )
	{
		const float yaw = 15.0f * (float)k;
		UTIL_MakeVectors( Vector( 0, yaw, 0 ));
		const Vector spot = g_ch.anchor + gpGlobals->v_forward * ( metres * 39.37f );
		if( !ChaseFlat( h, g_ch.anchor, spot ))
			continue;
		if( valid++ < run % total )	// the (run mod total)-th valid line, so every run uses the same lines before and after a change
			continue;
		UTIL_SetOrigin( z, spot );
		z->pev->velocity = g_vecZero;
		z->pev->angles = Vector( 0, yaw + 180.0f, 0 );
		z->pev->v_angle = z->pev->angles;
		z->pev->fixangle = 1;
		g_ch.yaw = yaw;
		ALERT( at_console, "TFZOMBIETEST chase place run=%d yaw=%.0f\n", run, yaw );
		return true;
	}
	return false;
}

void TestChase( void )
{
	g_ch = Chase();
	g_ch.runs = CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 10;
	if( g_ch.runs < 1 ) g_ch.runs = 1;
	g_ch.on = true;
	ALERT( at_console, "TFZOMBIETEST chase armed runs=%d (starts when a Live round has a zombie and a human)\n", g_ch.runs );
}

void ChaseFrame( void )
{
	if( !g_ch.on || !tf_zombie_server::MatchOn() || !tf_zombie_server::RoundLive())
		return;
	CBasePlayer *z = ZombieOf( nullptr ), *h = Human( nullptr, nullptr );
	if( !z || !h )
		return;
	const float now = gpGlobals->time;
	h->pev->flags |= FL_GODMODE;
	h->pev->health = h->pev->max_health = 100000.0f;
	z->pev->max_health = 2500.0f;
	z->pev->health = 400.0f;	// 500 HP and below refuses the skill press, so the zombie runs at 250 u/s in every run (and cannot die of the 30-damage hits)
	if( g_ch.run == 0 && !g_ch.placed && g_ch.phase == 0 && g_ch.anchor == g_vecZero )
	{
		if( !ChaseFindAnchor( h, g_ch.anchor ))
		{
			ALERT( at_console, "TFZOMBIETEST FAIL chase: no standing place with flat open 25 m lines near the players\n" );
			g_ch.on = false;
			return;
		}
		UTIL_SetOrigin( h, g_ch.anchor );
		if( !GiveGun( h, "weapon_ak47" ))	// P15cw.1: the rifle (the base shove) in every run, whatever the human spawned with
			ALERT( at_console, "TFZOMBIETEST FAIL chase: the rifle was not given\n" );
		g_ch.nextRun = now + 1.0f;
	}
	h->pev->velocity = g_vecZero;
	if( g_ch.placed )
	{
		h->pev->angles = h->pev->v_angle = Vector( 0, g_ch.yaw, 0 );
		h->pev->fixangle = 1;
	}
	if(( h->pev->origin - g_ch.anchor ).Length() > 2.0f )
		UTIL_SetOrigin( h, g_ch.anchor );
	if( !g_ch.placed )
	{
		if( now < g_ch.nextRun )
			return;
		if( !ChasePlace( z, h, g_ch.run ))
		{
			ALERT( at_console, "TFZOMBIETEST FAIL chase: no flat open 25 m line from the human's place\n" );
			g_ch.on = false;
			return;
		}
		g_ch.placed = true;
		g_ch.skill = false;
		g_ch.zIdx = z->entindex();
		g_ch.runStart = g_ch.nextShot = now;
		g_ch.d0 = ( z->pev->origin - g_ch.anchor ).Length2D();
		g_ch.fire = g_ch.phase == 1;
		return;
	}
	const float t = now - g_ch.runStart, d = ( z->pev->origin - g_ch.anchor ).Length2D();
	g_ch.skill = g_ch.skill || tf_zombie_server::SkillActive( z );
	if( d < 130.0f || t > 20.0f )
	{
		const bool ok = d < 130.0f && !g_ch.skill;	// a run in which the skill (275 u/s) ran does not count
		g_ch.skillRuns[g_ch.phase] += g_ch.skill ? 1 : 0;
		g_ch.arrived[g_ch.phase] += ok ? 1 : 0;
		g_ch.failed[g_ch.phase] += ( ok || g_ch.skill ) ? 0 : 1;
		g_ch.sumT[g_ch.phase] += ok ? t : 0.0f;
		g_ch.zIdx = 0;
		ALERT( at_console, "TFZOMBIETEST chase run phase=%s run=%d arrived=%d time=%.2f start=%.0f u skill=%d\n", g_ch.phase ? "shooting" : "control", g_ch.run, ok ? 1 : 0, t, g_ch.d0, g_ch.skill ? 1 : 0 );
		g_ch.placed = false;
		g_ch.nextRun = now + 1.5f;
		if( ++g_ch.run >= g_ch.runs )
		{
			g_ch.run = 0;
			if( ++g_ch.phase > 1 )
			{
				for( int ph = 0; ph < 2; ph++ )
				{
					const float mean = g_ch.arrived[ph] ? g_ch.sumT[ph] / g_ch.arrived[ph] : 0.0f;
					ALERT( at_console, "TFZOMBIETEST chase summary phase=%s runs=%d arrived=%d failed=%d skill-runs=%d mean-arrival=%.2f s closing=%.2f m/s\n", ph ? "shooting" : "control", g_ch.runs, g_ch.arrived[ph], g_ch.failed[ph], g_ch.skillRuns[ph], mean, mean > 0.0f ? 25.0f / mean : 0.0f );
				}
				g_ch.on = false;
			}
		}
		return;
	}
	if( g_ch.fire && now >= g_ch.nextShot )
	{
		g_ch.nextShot = now + 0.1f;
		z->TakeDamage( h->pev, h->pev, 30.0f, DMG_BULLET );
	}
}

// tf_test_zombie stepback [runs] [rifle|shotgun|pistol|sniper] (P15cw.1): how far one hit pushes a still zombie back
struct Step
{
	bool on = false, placed = false, fired = false;
	int runs = 0, run = 0;
	char kind[16] = "rifle";
	char kinds[4][16] = { "rifle", "", "", "" };	// the kinds to run one after the other
	int kindCount = 1, kindAt = 0;
	float placedAt = 0.0f, nextRun = 0.0f, firedAt = 0.0f, peak = 0.0f, d0 = 0.0f, peakAt = 0.0f, sumTravel = 0.0f, sumPeak = 0.0f, sumTime = 0.0f;
	Vector hold;	// where the zombie stands until the shot
	float yaw = 0.0f;
	int zIdx = 0;	// the zombie bot: after the hit it holds forward at the human (TF_Zombie_ChaseDrive), as in the chase
};
Step g_st;

void TestStepBack( void )
{
	g_st = Step();
	int n = 1;
	g_st.kindCount = 0;
	for( int i = 2; i < CMD_ARGC(); i++ )
	{
		const char *a = CMD_ARGV( i );
		if( a[0] >= '0' && a[0] <= '9' )
			n = atoi( a );
		else if( g_st.kindCount < 4 )
		{
			strncpy( g_st.kinds[g_st.kindCount], a, 15 );
			g_st.kinds[g_st.kindCount++][15] = 0;
		}
	}
	if( !g_st.kindCount )
		g_st.kindCount = 1;	// rifle
	strcpy( g_st.kind, g_st.kinds[0] );
	g_st.runs = n < 1 ? 1 : n;
	g_st.on = true;
	ALERT( at_console, "TFZOMBIETEST stepback armed runs=%d kinds=%d first=%s (starts when a Live round has a zombie and a human)\n", g_st.runs, g_st.kindCount, g_st.kind );
}

void StepFrame( void )
{
	if( !g_st.on || !tf_zombie_server::MatchOn() || !tf_zombie_server::RoundLive())
		return;
	CBasePlayer *z = ZombieOf( nullptr ), *h = Human( nullptr, nullptr );
	if( !z || !h )
		return;
	const float now = gpGlobals->time;
	const char *cls = !strcmp( g_st.kind, "shotgun" ) ? "weapon_m3" : !strcmp( g_st.kind, "pistol" ) ? "weapon_glock18" : !strcmp( g_st.kind, "sniper" ) ? "weapon_awp" : "weapon_ak47";
	h->pev->flags |= FL_GODMODE;
	h->pev->health = h->pev->max_health = 100000.0f;
	z->pev->max_health = 2500.0f;
	z->pev->health = 450.0f;	// 500 HP and below refuses the skill press (250 u/s in every run); the hits cannot kill him
	if( g_ch.anchor == g_vecZero )
	{
		if( !ChaseFindAnchor( h, g_ch.anchor ))
		{
			ALERT( at_console, "TFZOMBIETEST FAIL stepback: no standing place with flat open lines near the players\n" );
			g_st.on = false;
			return;
		}
		g_st.nextRun = now + 1.0f;
	}
	if(( h->pev->origin - g_ch.anchor ).Length() > 2.0f )
		UTIL_SetOrigin( h, g_ch.anchor );
	h->pev->velocity = g_vecZero;
	if( !g_st.placed )
	{
		if( now < g_st.nextRun )
			return;
		if( !GiveGun( h, cls ))
		{
			ALERT( at_console, "TFZOMBIETEST FAIL stepback: %s was not given\n", cls );
			g_st.on = false;
			return;
		}
		if( !ChasePlace( z, h, g_st.run, 6.0f ))
		{
			ALERT( at_console, "TFZOMBIETEST FAIL stepback: no flat open 6 m line from the human's place\n" );
			g_st.on = false;
			return;
		}
		g_st.hold = z->pev->origin;
		g_st.yaw = g_ch.yaw;
		g_st.placed = true;
		g_st.fired = false;
		g_st.placedAt = now;
		g_st.peak = 0.0f;
		return;
	}
	h->pev->angles = h->pev->v_angle = Vector( 0, g_st.yaw, 0 );
	h->pev->fixangle = 1;
	if( !g_st.fired )
	{
		UTIL_SetOrigin( z, g_st.hold );	// still until the hit
		z->pev->velocity = g_vecZero;
		if( now - g_st.placedAt < 0.4f )
			return;
		g_st.fired = true;
		g_st.firedAt = now;
		g_st.zIdx = z->entindex();
		g_st.d0 = ( z->pev->origin - g_ch.anchor ).Length2D();
		z->pev->flags |= FL_ONGROUND;
		if( !strcmp( g_st.kind, "shotgun" ))
		{
			Vector src = h->EyePosition(), dir = ( z->pev->origin + Vector( 0, 0, 10.0f ) - src ).Normalize();
			Vector right = CrossProduct( Vector( 0, 0, 1 ), dir ).Normalize();
			const Vector up = CrossProduct( dir, right );
			const matrix3x3 orientation( dir.x, dir.y, dir.z, right.x, right.y, right.z, up.x, up.y, up.z );
			ClearMultiDamage();
			TF_FireBullets( h, M3_PELLETS, src, orientation, M3_DISTANCE, 0.0f, BULLET_PLAYER_12GAUGE, (uint32_t)( 1000 + g_st.run ), 0, nullptr );
		}
		else
		{
			const float dmg = !strcmp( g_st.kind, "sniper" ) ? 100.0f : 30.0f;	// the shove is full from 30; the sniper's own damage is irrelevant
			z->TakeDamage( h->pev, h->pev, dmg, DMG_BULLET );
		}
		return;
	}
	const float t = now - g_st.firedAt, d = ( z->pev->origin - g_ch.anchor ).Length2D();
	if( d - g_st.d0 > g_st.peak )
	{
		g_st.peak = d - g_st.d0;
		g_st.peakAt = t;
	}
	if( t < 0.6f )
		return;
	const float travel = d - g_st.d0;
	ALERT( at_console, "TFZOMBIETEST stepback run=%d kind=%s travel=%.2f peak=%.2f peak-at=%.2f\n", g_st.run, g_st.kind, travel / 39.37f, g_st.peak / 39.37f, g_st.peakAt );
	g_st.sumTravel += travel / 39.37f;
	g_st.sumPeak += g_st.peak / 39.37f;
	g_st.sumTime += g_st.peakAt;
	g_st.placed = false;
	g_st.fired = false;
	g_st.zIdx = 0;
	g_st.nextRun = now;	// the next run is placed in the next frame: a free zombie would reach the human and infect him (a 2-player round would end)
	if( ++g_st.run >= g_st.runs )
	{
		ALERT( at_console, "TFZOMBIETEST stepback summary kind=%s runs=%d mean-peak=%.2f m (%.1f u) mean-peak-at=%.2f s\n", g_st.kind, g_st.runs, g_st.sumPeak / g_st.runs, g_st.sumPeak / g_st.runs * 39.37f, g_st.sumTime / g_st.runs );
		if( ++g_st.kindAt >= g_st.kindCount )
		{
			g_st.on = false;
			return;
		}
		strcpy( g_st.kind, g_st.kinds[g_st.kindAt] );
		g_st.run = 0;
		g_st.sumPeak = g_st.sumTravel = g_st.sumTime = 0.0f;
	}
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

// ---- P15cw.2: the spare rounds of a human in a Zombie match ----
int AmmoReserve( CBasePlayer *p, const char *ammo ) { const int i = CBasePlayer::GetAmmoIndex( ammo ); return i >= 0 ? p->m_rgAmmo[i] : -1; }
int AmmoLimit( CBasePlayer *p, const char *ammo ) { const int i = CBasePlayer::GetAmmoIndex( ammo ); return i >= 0 ? p->m_tfAmmoLimit[i] : -2; }

void AmmoEquip( CBasePlayer *p, const char *prim, const char *sec, const char *ammoType = nullptr, int packs = 0 )
{
	int pk[tf_ammo_packs::kTypes] = {};
	const int t = ammoType ? tf_ammo_packs::IndexOf( ammoType ) : -1;
	if( t >= 0 )
		pk[t] = packs;
	char tok[16];
	tf_ammo_packs::EncodeToken( pk, tok, sizeof( tok ));
	char wire[96];
	snprintf( wire, sizeof( wire ), "5,%s,%s,knife,,,,,,%s", prim, sec, tok );
	char *info = g_engfuncs.pfnGetInfoKeyBuffer( p->edict());
	if( info )
		g_engfuncs.pfnSetClientKeyValue( p->entindex(), info, (char *)tf_loadout_choice::kUserInfoKey, wire );
	tf_loadout_server::OnUserInfo( p, wire, "test" );
	p->m_flTfLastApply = -1000.0f;
	tf_loadout_server::Equip( p, "test" );
}

void AmmoCase( const char *name, bool ok )
{
	Check( ok, name );
	ALERT( at_console, "TFZOMBIETEST ammo case=%s %s\n", name, ok ? "PASS" : "FAIL" );
}

void TestAmmo( void )
{
	const bool on = tf_zombie_server::MatchOn();
	ALERT( at_console, "TFZOMBIETEST ammo matchOn=%d\n", on ? 1 : 0 );
	CBasePlayer *p = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients && !p; i++ )
	{
		CBasePlayer *c = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( c && c->IsPlayer() && c->IsAlive() && !FBitSet( c->pev->flags, FL_FAKECLIENT ) && ( !on || tf_zombie_server::IsHuman( c )))
			p = c;
	}
	if( !p )
	{
		Check( false, "ammo: a living human is needed" );
		return;
	}
	// the expected numbers: Zombie floors, or today's numbers outside a Zombie match (the same stage shows both)
	const int r556 = on ? 90 : 60, r9 = on ? 120 : 100, g12 = on ? 56 : 24;
	p->RemoveAllItems( FALSE );
	AmmoEquip( p, "m4a1", "glock18" );
	AmmoCase( "a-m4a1-glock", AmmoReserve( p, "556nato" ) == r556 && AmmoLimit( p, "556nato" ) == r556 && AmmoReserve( p, "9mm" ) == r9 && AmmoLimit( p, "9mm" ) == r9 );
	AmmoEquip( p, "ak47", "elite" );
	AmmoCase( "b-ak47-elite", AmmoReserve( p, "762x39" ) == r556 && AmmoReserve( p, "9mm" ) == ( on ? 120 : 75 ));
	AmmoEquip( p, "galil", "tmp" );
	AmmoCase( "c-galil-tmp", AmmoReserve( p, "556nato" ) == ( on ? 90 : 70 ) && AmmoReserve( p, "9mm" ) == ( on ? 120 : 90 ));
	AmmoEquip( p, "mp5navy", "glock18" );
	AmmoCase( "d-mp5-glock", AmmoReserve( p, "9mm" ) == 190 && AmmoLimit( p, "9mm" ) == 190 );
	AmmoEquip( p, "aug", "hkusp" );
	AmmoCase( "e-aug-usp", AmmoReserve( p, "556nato" ) == r556 && AmmoReserve( p, "45acp" ) == 60 );
	AmmoEquip( p, "scout", "hkusp" );
	AmmoCase( "f-scout-usp", AmmoReserve( p, "762nato" ) == ( on ? 90 : 20 ));
	AmmoEquip( p, "m3", "serbu" );
	AmmoCase( "f2a-m3-serbu", AmmoReserve( p, "12gauge" ) == ( on ? 56 : 39 ) && AmmoLimit( p, "12gauge" ) == ( on ? 56 : 39 ));
	AmmoEquip( p, "xm1014", "hkusp" );
	AmmoCase( "f2b-xm1014-usp", AmmoReserve( p, "12gauge" ) == ( on ? 56 : 21 ));
	AmmoEquip( p, "m3", "hkusp", "12gauge", 1 );
	AmmoCase( "f2c-m3-1pack", AmmoReserve( p, "12gauge" ) == g12 + 8 && AmmoLimit( p, "12gauge" ) == g12 + 8 );
	AmmoEquip( p, "m4a1", "hkusp", "556nato", 2 );
	AmmoCase( "g-m4a1-2packs", AmmoReserve( p, "556nato" ) == r556 + 60 && AmmoLimit( p, "556nato" ) == r556 + 60 );
	AmmoEquip( p, "mp7", "hkusp" );	// a type the Zombie rule does not change (4.6x30: 90)
	AmmoCase( "unchanged-mp7", AmmoReserve( p, "46x30" ) == 90 && AmmoReserve( p, "45acp" ) == 60 );
	AmmoEquip( p, "mac10", "hkusp" );	// .45 ACP: MAC-10 3 x 30 = 90 plus USP 5 x 12 = 60
	AmmoCase( "unchanged-mac10-usp", AmmoReserve( p, "45acp" ) == 150 );
	AmmoEquip( p, "", "hkusp" );
	p->GiveNamedItem( "weapon_m4a1" );	// a gun of a type his loadout did not give: the limit rises to the floor
	AmmoCase( "h-pickup-m4a1", AmmoLimit( p, "556nato" ) == r556 );
	ALERT( at_console, "TFZOMBIETEST ammo h limit556=%d reserve556=%d hasM4=%d\n", AmmoLimit( p, "556nato" ), AmmoReserve( p, "556nato" ), p->HasNamedPlayerItem( "weapon_m4a1" ) ? 1 : 0 );
	CBasePlayer *bot = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients && !bot; i++ )
	{
		CBasePlayer *c = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( c && c->IsPlayer() && FBitSet( c->pev->flags, FL_FAKECLIENT ))
			bot = c;
	}
	if( bot )
	{
		const tf_ammo::AmmoType *a = tf_ammo::ByName( "45acp" );
		const int ci = CBasePlayer::GetAmmoIndex( "45acp" );
		AmmoCase( "i-bot-unchanged", a && !tf_magazines_server::Limited( bot ) && ci >= 0 && bot->m_tfAmmoLimit[ci] == -1 && tf_magazines_server::CapFor( bot, ci, a->maxCarry ) == a->maxCarry );	// a bot has no limit: the type's own carry
		ALERT( at_console, "TFZOMBIETEST ammo i bot=%d alive=%d limited=%d reserve45=%d max=%d\n", bot->entindex(), bot->IsAlive() ? 1 : 0, tf_magazines_server::Limited( bot ) ? 1 : 0, ci >= 0 ? bot->m_rgAmmo[ci] : -9, a ? a->maxCarry : -9 );
	}
	else
		ALERT( at_console, "TFZOMBIETEST ammo case=i-bot skipped (no bot)\n" );
}

// ---- P15cw.4: an infected human drops his weapons ----
// the weapon boxes within `radius` of a point, newest data of each: weapon class, clip and the packed ammo
struct BoxInfo { CWeaponBox *box; char cls[40]; int clip; char ammo[24]; int rounds; };
int BoxesNear( const Vector &at, float radius, BoxInfo *out, int maxOut )
{
	int n = 0;
	for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, "weaponbox" )) != nullptr && n < maxOut; )
	{
		if(( e->pev->origin - at ).Length() > radius )
			continue;
		CWeaponBox *b = static_cast<CWeaponBox *>( e );
		BoxInfo &o = out[n];
		o.box = b;
		o.cls[0] = o.ammo[0] = 0;
		o.clip = -1;
		o.rounds = 0;
		for( int s = 0; s < MAX_ITEM_TYPES; s++ )
			if( b->m_rgpPlayerItems[s] )
			{
				snprintf( o.cls, sizeof( o.cls ), "%s", STRING( b->m_rgpPlayerItems[s]->pev->classname ));
				CBasePlayerWeapon *w = (CBasePlayerWeapon *)b->m_rgpPlayerItems[s]->GetWeaponPtr();
				o.clip = ( w && w->m_pWeaponContext ) ? w->m_pWeaponContext->m_iClip : -1;
			}
		for( int a = 0; a < MAX_AMMO_SLOTS; a++ )
			if( b->m_rgAmmo[a] > 0 && b->m_rgiszAmmo[a] )
			{
				snprintf( o.ammo, sizeof( o.ammo ), "%s", STRING( b->m_rgiszAmmo[a] ));
				o.rounds = b->m_rgAmmo[a];
			}
		n++;
	}
	return n;
}

int AllBoxes( void )
{
	int n = 0;
	for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, "weaponbox" )) != nullptr; )
		n++;
	return n;
}

void TestInfectDrop( void )
{
	if( !tf_zombie_server::MatchOn() || tf_zombie_server::Phase() != tf_zombie_rules::ZPhase::Live || !tf_zombie_server::RoundLive())
	{
		Check( false, "infectdrop: needs a Live Zombie round with the first zombies picked" );
		return;
	}
	const bool classic = tf_zombie_server::RoundKind() == tf_zombie_type::RoundKind::Classic;
	CBasePlayer *z = ZombieOf( nullptr );
	CBasePlayer *v = nullptr;	// a real client (a bot has no profile to equip)
	for( int i = 1; i <= gpGlobals->maxClients && !v; i++ )
	{
		CBasePlayer *c = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( c && c->IsPlayer() && c->IsAlive() && !FBitSet( c->pev->flags, FL_FAKECLIENT ) && tf_zombie_server::IsHuman( c ))
			v = c;
	}
	CBasePlayer *other = Human( v, z );
	if( !z || !v )
	{
		Check( false, "infectdrop: needs a living zombie and a living human" );
		return;
	}
	AmmoEquip( v, "m4a1", "hkusp" );
	{
		tf_ghost_server::DevGrantScope grant;
		tf_vip_server::GrantScope pick;
		v->GiveNamedItem( "weapon_m61" );
	}
	// the frag in hand with its pin out (Q11)
	v->SelectItem( "weapon_m61", tf_weapon_switch::How::Instant );
	CBasePlayerWeapon *gw = (CBasePlayerWeapon *)( v->m_pActiveItem ? v->m_pActiveItem->GetWeaponPtr() : nullptr );
	CBaseWeaponContext *gc = gw ? gw->m_pWeaponContext.get() : nullptr;
	bool pinOut = false;
	if( gc && gc->UsesGrenadeAnims())
	{
		WeaponNetExtra armed;
		armed.iuser3 = (int)tf_grenade::State::Armed;
		static_cast<CGrenadeWeaponContext *>( gc )->ReadNetExtra( armed );
		pinOut = static_cast<CGrenadeWeaponContext *>( gc )->IsPinOut();
	}
	const int clipM4 = [&]() { CBaseEntity *m = nullptr; for( int s = 0; s < MAX_ITEM_TYPES; s++ ) for( CBasePlayerItem *it = v->m_rgpPlayerItems[s]; it; it = it->m_pNext ) if( !strcmp( STRING( it->pev->classname ), "weapon_m4a1" )) m = it; CBasePlayerWeapon *w = m ? (CBasePlayerWeapon *)((CBasePlayerItem *)m)->GetWeaponPtr() : nullptr; return w && w->m_pWeaponContext ? w->m_pWeaponContext->m_iClip : -1; }();
	const int res556 = AmmoReserve( v, "556nato" ), res45 = AmmoReserve( v, "45acp" );
	const int itemsBefore = CountItems( v ), boxesBefore = AllBoxes(), live = TF_LiveGrenadeCount();
	ALERT( at_console, "TFZOMBIETEST infectdrop before human=%d items=%d pin-out=%d m4-clip=%d reserve556=%d reserve45=%d boxes=%d classic=%d\n", v->entindex(), itemsBefore, pinOut ? 1 : 0, clipM4, res556, res45, boxesBefore, classic ? 1 : 0 );
	Check( v->HasNamedPlayerItem( "weapon_m4a1" ) && v->HasNamedPlayerItem( "weapon_hkusp" ) && v->HasNamedPlayerItem( "weapon_m61" ), "infectdrop: the human holds the M4A1, the USP and a frag" );
	Check( pinOut, "infectdrop: the frag in hand has its pin out" );
	const Vector at = v->pev->origin;
	Check( tf_zombie_server::Infect( z, v, false ), "infectdrop: the infection resolves" );
	BoxInfo box[8];
	const int n = BoxesNear( at, 64.0f, box, 8 );
	ALERT( at_console, "TFZOMBIETEST infectdrop after boxes-near=%d boxes-all=%d->%d items=%d live-grenades=%d->%d\n", n, boxesBefore, AllBoxes(), CountItems( v ), live, TF_LiveGrenadeCount());
	for( int i = 0; i < n; i++ )
		ALERT( at_console, "TFZOMBIETEST infectdrop box class=%s clip=%d ammo=%s rounds=%d dist=%.0f\n", box[i].cls, box[i].clip, box[i].ammo, box[i].rounds, ( box[i].box->pev->origin - at ).Length());
	Check( tf_zombie_server::IsZombie( v ) && CountItems( v ) == 1 && v->HasNamedPlayerItem( "weapon_knife" ) && v->pev->armorvalue == 0.0f, "infectdrop: he holds only the knife, armour 0" );
	Check( TF_LiveGrenadeCount() == live, "infectdrop: no live grenade appeared (the pin went back in, nothing was thrown)" );
	if( !classic )
	{
		Check( n == 0 && AllBoxes() == boxesBefore, "infectdrop: this round is not Classic: nothing dropped" );
		return;
	}
	Check( n == 2 && AllBoxes() == boxesBefore + 2, "infectdrop: two weapon boxes appeared within 64 u of him (and no grenade box)" );
	const BoxInfo *rifle = nullptr, *pistol = nullptr;
	for( int i = 0; i < n; i++ )
	{
		if( !strcmp( box[i].cls, "weapon_m4a1" )) rifle = &box[i];
		if( !strcmp( box[i].cls, "weapon_hkusp" )) pistol = &box[i];
	}
	Check( rifle && rifle->clip == clipM4 && !strcmp( rifle->ammo, "556nato" ) && rifle->rounds == res556, "infectdrop: the M4A1 box holds its loaded rounds and his 5.56 reserve" );
	Check( pistol && !strcmp( pistol->ammo, "45acp" ) && pistol->rounds == res45, "infectdrop: the USP box holds its rounds and his .45 ACP reserve" );
	Check( AmmoReserve( v, "556nato" ) == 0 && AmmoReserve( v, "45acp" ) == 0, "infectdrop: he keeps no ammunition" );
	// (c) the new zombie takes nothing; a second human takes the rifle
	if( rifle )
	{
		SetBits( rifle->box->pev->flags, FL_ONGROUND );	// a box takes a touch only once it has landed: the stage does not wait for the fall
		static_cast<CBaseEntity *>( rifle->box )->Touch( v );
		Check( rifle->box->HasAnyWeapon(), "infectdrop: a zombie touching a box takes nothing" );
		if( other )
		{
			other->RemoveAllItems( FALSE );
			other->GiveNamedItem( "weapon_knife" );
			UTIL_SetOrigin( other, rifle->box->pev->origin + Vector( 0, 0, 8 ));
			rifle->box->m_flDropperNoTakeUntil = 0.0f;
			static_cast<CBaseEntity *>( rifle->box )->Touch( other );
			ALERT( at_console, "TFZOMBIETEST infectdrop pickup human=%d has-m4a1=%d reserve556=%d limit556=%d\n", other->entindex(), other->HasNamedPlayerItem( "weapon_m4a1" ) ? 1 : 0, AmmoReserve( other, "556nato" ), AmmoLimit( other, "556nato" ));
			Check( other->HasNamedPlayerItem( "weapon_m4a1" ), "infectdrop: a second human touching the box gets the M4A1" );
		}
		else
			ALERT( at_console, "TFZOMBIETEST infectdrop pickup skipped (no second human)\n" );
	}
	// a conversion that is not a Classic one (the test cause) drops nothing
	CBasePlayer *t = Human( z, v );
	if( t && t != other )
	{
		AmmoEquip( t, "m4a1", "hkusp" );
		const int b0 = AllBoxes();
		tf_zombie_server::Zombify( t, tf_zombie_class::ClassId::Classic, 2500, "test" );
		Check( AllBoxes() == b0, "infectdrop: a conversion with the test cause drops nothing" );
		tf_zombie_server::Humanize( t, "test" );
	}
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
	else if( !strcmp( stage, "knock" ))
		TestKnock();		// "knock climb" (P15cp.3) is inside
	else if( !strcmp( stage, "chase" ))
		TestChase();
	else if( !strcmp( stage, "stepback" ))
		TestStepBack();
	else if( !strcmp( stage, "regen" ))
		TestRegen();
	else if( !strcmp( stage, "blink" ))
		TestBlink();
	else if( !strcmp( stage, "sprintfx" ))
		TestSprintFx();
	else if( !strcmp( stage, "ammo" ))
		TestAmmo();
	else if( !strcmp( stage, "infectdrop" ))
		TestInfectDrop();
	else if( !strcmp( stage, "knocktrace" ))
		TestKnockTrace();
	else
	{
		ALERT( at_console, "usage: tf_test_zombie <match|look|zombify|speed|heal|skill|round|infect|damage|flash|frag|knock|knock guns|chase|stepback|regen|blink|sprintfx|ammo>\n" );
		return;
	}
	ALERT( at_console, "tf_test_zombie: %d passed, %d failed\n", g_passed, g_failed );
}
}

bool TF_Zombie_ChaseDrive( CBasePlayer *pl, float &yaw, float &forward, float &side )
{
	if( g_st.on && g_st.fired && pl && pl->entindex() == g_st.zIdx )	// P15cw.1 stepback: holds forward at the human after the hit
	{
		const Vector toH = g_ch.anchor - pl->pev->origin;
		yaw = atan2f( toH.y, toH.x ) * 180.0f / 3.14159265f;
		forward = 1000.0f;
		side = 0.0f;
		return true;
	}
	if( !g_ch.on || !g_ch.placed || !pl || pl->entindex() != g_ch.zIdx )
		return false;
	const Vector to = g_ch.anchor - pl->pev->origin;
	yaw = atan2f( to.y, to.x ) * 180.0f / 3.14159265f;
	forward = 1000.0f;
	side = 0.0f;
	return true;
}

void TF_Zombie_TestFrame( void )
{
	ChaseFrame();
	StepFrame();
	if( g_traceStart < 0.0f )
		return;
	const float t = gpGlobals->time - g_traceStart;
	CBasePlayer *z = (CBasePlayer *)UTIL_PlayerByIndex( g_traceZ ), *h = (CBasePlayer *)UTIL_PlayerByIndex( g_traceH );
	if( !z || !h || t > 1.2f )
	{
		g_traceStart = -1.0f;
		return;
	}
	ALERT( at_console, "TFZOMBIETEST trace t=%.3f speed=%.1f dist=%.1f stagger=%d\n", t, z->pev->velocity.Length2D(), ( z->pev->origin - h->pev->origin ).Length2D(), tf_zombie_server::Staggered( z ) ? 1 : 0 );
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
