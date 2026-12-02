/*
npc_dev_player.cpp - Tactical Force P14r: npc_dev_player and the server self-test (test build only)
CDevNpcPlayer is a player-model NPC that holds a weapon (its p_ model, the weapon class's player animation set) and plays aim / shoot / reload on command, for the
evidence of criterion 3. It never fights and never deals damage. tf_dev_npcplayer <fire|reload|crouch|stand> [index|all] drives it, tf_dev_npc_crouch <0|1> ducks every
player-model NPC, tf_npc_server_selftest checks the class tree.
Compiled only when TF_DEV_TESTS is defined (never in the real game).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#ifdef TF_DEV_TESTS

#include "npc/npc_player.h"
#include "npc/npc_zombie.h"
#include "npc/npc_human.h"
#include "npc/tf_npc_spawner.h"
#include "npc/tf_npc_weapon.h"
#include "weapons.h"
#include "weapons/tf_player_anim.h"
#include "weapons/tf_weapon_registry.h"
#include <type_traits>
#include <string.h>
#include <stdlib.h>

static_assert( std::is_base_of<CNpcBase, CBaseNpcPlayer>::value && !std::is_base_of<CNpcHuman, CBaseNpcPlayer>::value, "CBaseNpcPlayer derives from CNpcBase, not from CNpcHuman" );
static_assert( std::is_base_of<CBaseNpcPlayer, CBaseNpcPlayerZombie>::value, "the zombie is a CBaseNpcPlayer" );

class CDevNpcPlayer : public CBaseNpcPlayer
{
	DECLARE_CLASS( CDevNpcPlayer, CBaseNpcPlayer );
public:
	void Precache( void ) override
	{
		BaseClass::Precache();
		for( int i = 0; i < tf_npc_weapon::Count(); i++ )
			PRECACHE_SOUND( (char *)tf_npc_weapon::At( i ).fireSound );
	}
	int IRelationship( CBaseEntity *pTarget ) override { return R_NO; }	// it never fights
	int Classify( void ) override { return CLASS_NONE; }
	void Fire( void )
	{
		PlayUpper( tf_npc_player::UpperAction::Shoot );
		const tf_npc_weapon::Spec *spec = tf_npc_weapon::SpecFor( m_iTfHandWeaponId );
		if( spec )
			EMIT_SOUND( edict(), CHAN_WEAPON, spec->fireSound, 1.0f, ATTN_NORM );
	}
protected:
	bool CanFight( void ) const override { return false; }
	bool CanHitFromHere( void ) override { return false; }
	Schedule_t *CombatSchedule( CBaseEntity *pEnemy ) override { return GetScheduleOfType( SCHED_TF_GUARD ); }
};

LINK_ENTITY_TO_CLASS( npc_dev_player, CDevNpcPlayer );

namespace
{
CBaseNpcPlayer *NextPlayerNpc( CBaseEntity *prev )
{
	for( int i = prev ? prev->entindex() + 1 : 1; i < gpGlobals->maxEntities; i++ )
	{
		edict_t *ed = INDEXENT( i );
		if( FNullEnt( ed ) || ed->free || !( ed->v.flags & FL_MONSTER ))
			continue;
		CBaseEntity *e = CBaseEntity::Instance( ed );
		CBaseNpcPlayer *p = e ? dynamic_cast<CBaseNpcPlayer *>( e ) : nullptr;
		if( p )
			return p;
	}
	return nullptr;
}

// tf_dev_npcplayer <fire|reload|crouch|stand> [entindex|all]
void DevNpcPlayer_f( void )
{
	if( CMD_ARGC() < 2 )
	{
		ALERT( at_console, "usage: tf_dev_npcplayer <fire|reload|crouch|stand> [entindex|all]\n" );
		return;
	}
	const char *what = CMD_ARGV( 1 );
	const int only = ( CMD_ARGC() > 2 && strcmp( CMD_ARGV( 2 ), "all" )) ? atoi( CMD_ARGV( 2 )) : 0;
	CBaseNpcPlayer *p = nullptr;
	while(( p = NextPlayerNpc( p )) != nullptr )
	{
		if( only > 0 && p->entindex() != only )
			continue;
		if( !strcmp( what, "fire" ))
		{
			if( CDevNpcPlayer *d = dynamic_cast<CDevNpcPlayer *>( p ))
				d->Fire();
			else
				p->PlayUpper( tf_npc_player::UpperAction::Shoot );
		}
		else if( !strcmp( what, "reload" ))
			p->PlayUpper( tf_npc_player::UpperAction::Reload );
		else if( !strcmp( what, "crouch" ))
			p->SetDucked( true );
		else if( !strcmp( what, "stand" ))
			p->SetDucked( false );
	}
}

// P14x: tf_dev_hold <weapon-code> <hip-ext> [<scoped-ext>] | off | (nothing = print): override one weapon's third-person extension
// (players and player-model NPCs) to photograph a hold the game does not use. A diagnostic only.
void DevHold_f( void )
{
	const int argc = CMD_ARGC();
	if( argc < 2 )
	{
		const tf_player_anim::DevHold *row = tf_player_anim::GetDevHold();
		if( row )
			ALERT( at_console, "tf_dev_hold: weapon id %d hip '%s' scoped '%s'\n", row->weaponId, row->hip, row->scoped[0] ? row->scoped : "(same)" );
		else
			ALERT( at_console, "tf_dev_hold: off. usage: tf_dev_hold <weapon-code> <hip-ext> [<scoped-ext>] | off\n" );
		return;
	}
	if( !strcmp( CMD_ARGV( 1 ), "off" ))
	{
		tf_player_anim::SetDevHold( nullptr );
		ALERT( at_console, "tf_dev_hold: off\n" );
		return;
	}
	const tf_weapon_registry::WeaponEntry *entry = tf_weapon_registry::Resolve( CMD_ARGV( 1 ));
	if( argc < 3 || !entry || strlen( CMD_ARGV( 2 )) > 31 || ( argc > 3 && strlen( CMD_ARGV( 3 )) > 31 ))
	{
		ALERT( at_console, "usage: tf_dev_hold <weapon-code> <hip-ext> [<scoped-ext>] | off (known weapon code, extensions up to 31 characters)\n" );
		return;
	}
	tf_player_anim::DevHold row = {};
	row.weaponId = entry->weaponId;
	strcpy( row.hip, CMD_ARGV( 2 ));
	if( argc > 3 )
		strcpy( row.scoped, CMD_ARGV( 3 ));
	tf_player_anim::SetDevHold( &row );
	ALERT( at_console, "tf_dev_hold: %s hip '%s' scoped '%s'\n", entry->code, row.hip, row.scoped[0] ? row.scoped : "(same)" );
}

// tf_dev_npc_crouch <0|1>: every player-model NPC ducks (and stays ducked on a path) or stands
void DevNpcCrouch_f( void )
{
	const bool on = CMD_ARGC() > 1 && atoi( CMD_ARGV( 1 )) != 0;
	CBaseNpcPlayer *p = nullptr;
	while(( p = NextPlayerNpc( p )) != nullptr )
	{
		p->ForceDuck( on );
		p->SetDucked( on );
	}
}

int g_passed, g_failed;
void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; ALERT( at_console, "PASS %s\n", name ); }
	else { g_failed++; ALERT( at_console, "FAIL %s\n", name ); }
}

// the class tree: the zombie is a CBaseNpcPlayerZombie < CBaseNpcPlayer < CNpcBase, not a CNpcHuman
void NpcServerSelfTest_f( void )
{
	g_passed = g_failed = 0;
	CBaseEntity *z = CreateEntityByName( "npc_zombie" );
	Check( z != nullptr, "TestNpcClassTree: npc_zombie can be created" );
	if( z )
	{
		Check( dynamic_cast<CBaseNpcPlayerZombie *>( z ) != nullptr, "TestNpcClassTree: npc_zombie is a CBaseNpcPlayerZombie" );
		Check( dynamic_cast<CBaseNpcPlayer *>( z ) != nullptr, "TestNpcClassTree: npc_zombie is a CBaseNpcPlayer" );
		Check( dynamic_cast<CNpcBase *>( z ) != nullptr, "TestNpcClassTree: npc_zombie is a CNpcBase" );
		Check( dynamic_cast<CNpcHuman *>( z ) == nullptr, "TestNpcClassTree: npc_zombie is not a CNpcHuman" );
		Check( FStrEq( STRING( z->pev->classname ), "npc_zombie" ), "TestNpcClassTree: the classname is npc_zombie" );
		UTIL_Remove( z );		// never spawned
	}
	CBaseEntity *b = CreateEntityByName( "npc_blackops" );
	Check( b && dynamic_cast<CNpcHuman *>( b ) != nullptr && dynamic_cast<CBaseNpcPlayer *>( b ) == nullptr, "TestNpcClassTree: npc_blackops is still a CNpcHuman" );
	if( b )
		UTIL_Remove( b );
	CBaseEntity *d = CreateEntityByName( "npc_dev_player" );
	Check( d && dynamic_cast<CBaseNpcPlayer *>( d ) != nullptr && dynamic_cast<CBaseNpcPlayerZombie *>( d ) == nullptr, "TestNpcClassTree: npc_dev_player is a CBaseNpcPlayer, not a zombie" );
	if( d )
		UTIL_Remove( d );
	ALERT( at_console, "tf_npc_server_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_NpcPlayer_RegisterCommands( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_dev_npcplayer", DevNpcPlayer_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_npc_crouch", DevNpcCrouch_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hold", DevHold_f );	// P14x
	g_engfuncs.pfnAddServerCommand( "tf_npc_server_selftest", NpcServerSelfTest_f );
}

#endif // TF_DEV_TESTS
