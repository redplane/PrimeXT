/*
tf_loadout_test.cpp - tf_test_loadout <client#> <stage> [arg] (Tactical Force P15aq.1)
Compiled only when TF_DEV_TESTS is defined (never in real builds). Runs on the ACTIVE rules class (single-player or listen server).
Prints  TFLOADOUTTEST <single-player|multiplayer> <stage>: ok|FAIL <why>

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
#include "gamerules/gamerules.h"
#include "gamerules/tf_mode.h"
#include "tf_loadout_server.h"
#include "tf_attach_server.h"
#include "tf_chat_notes.h"
#include "weapons/tf_weapon_attach.h"
#include "tf_loadout_lock_test.h"
#include "tf_server_switch.h"
#include "tf_vip_server.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot.h"
#include "tf_player_grenade.h"
#include "weapons/tf_grenade.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_ammo.h"
#include "weapons/tf_grenade_weapon.h"
#include "weapons/tf_loadout.h"
#include "weapons/serbu.h"
#include "weapons/tf_magazines.h"
#include "tf_magazines_server.h"
#include "weapons/tf_ammo_packs.h"
#include <string.h>
#include <stdio.h>
#include <stdarg.h>

namespace
{
using namespace tf_loadout_choice;

struct Result
{
	const char *rules;
	const char *stage;
	bool ok = true;
	char why[512] = "";
	void Fail( const char *fmt, ... )
	{
		if( ok )
		{
			va_list a;
			va_start( a, fmt );
			vsnprintf( why, sizeof( why ), fmt, a );
			va_end( a );
		}
		ok = false;
	}
	void Check( bool cond, const char *what ) { if( !cond ) Fail( "%s", what ); }
	void Print() { ALERT( at_console, "TFLOADOUTTEST %s %s: %s%s%s\n", rules, stage, ok ? "ok" : "FAIL", ok ? "" : " ", ok ? "" : why ); }
};

CBasePlayer *Client( int argIndex )
{
	edict_t *pent = INDEXENT( atoi( CMD_ARGV( argIndex )));
	if( FNullEnt( pent ) || !( pent->v.flags & FL_CLIENT ))
	{
		ALERT( at_console, "not a client: %s\n", CMD_ARGV( argIndex ));
		return nullptr;
	}
	return (CBasePlayer *)CBaseEntity::Instance( pent );
}

// the items outside the Melee slot (P15as.3: every player also carries exactly one knife; KnifeCount checks that)
int ItemCount( CBasePlayer *pl )
{
	int n = 0;
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
			if( !FClassnameIs( it->pev, "weapon_knife" ))
				n++;
	return n;
}

int KnifeCount( CBasePlayer *pl )
{
	int n = 0;
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
			if( FClassnameIs( it->pev, "weapon_knife" ))
				n++;
	return n;
}

bool Has( CBasePlayer *pl, const char *cls ) { return pl->HasNamedPlayerItem( cls ) != FALSE; }

int Reserve( CBasePlayer *pl, const char *classname )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( classname );
	if( !e )
		return -1;
	const char *a = CBaseWeaponContext::ItemInfoArray[e->weaponId].pszAmmo1;
	const int idx = a ? CBasePlayer::GetAmmoIndex( a ) : -1;
	return idx >= 0 ? pl->AmmoInventory( idx ) : -1;
}

int MaxCarry( const char *classname )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( classname );
	if( !e )
		return -1;
	const char *a = CBaseWeaponContext::ItemInfoArray[e->weaponId].pszAmmo1;
	const tf_ammo::AmmoType *t = a ? tf_ammo::ByName( a ) : nullptr;
	return t ? t->maxCarry : -1;
}

// P15cr.2: the carry limit of the weapon's ammo type (-1 = the type's maximum, a bot's value); the index of the type
int LimitOf( CBasePlayer *pl, const char *classname )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( classname );
	if( !e )
		return -2;
	const char *a = CBaseWeaponContext::ItemInfoArray[e->weaponId].pszAmmo1;
	const int idx = a ? CBasePlayer::GetAmmoIndex( a ) : -1;
	return idx >= 0 ? pl->m_tfAmmoLimit[idx] : -2;
}

// P15cr.2: the reserve a human is given for the guns of the Primary and Secondary slots he carries: the spare rounds of every carried gun on the weapon's ammo type
int SparePool( CBasePlayer *pl, const char *classname )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( classname );
	if( !e )
		return -1;
	const char *a = CBaseWeaponContext::ItemInfoArray[e->weaponId].pszAmmo1;
	int sum = 0;
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
		{
			const char *b = CBaseWeaponContext::ItemInfoArray[it->iWeaponID()].pszAmmo1;
			if( a && b && !strcmp( a, b ))
				sum += tf_magazines::SpareRounds( STRING( it->pev->classname ));
		}
	return sum;
}

int AllReserve( CBasePlayer *pl )
{
	int n = 0;
	for( int i = 0; i < MAX_AMMO_SLOTS; i++ )
		n += pl->m_rgAmmo[i];
	return n;
}

// every non-grenade TF ammo type has this limit
bool AllLimitsAre( CBasePlayer *pl, int want )
{
	for( int i = 0; i < tf_ammo::Count(); i++ )
	{
		const tf_ammo::AmmoType &a = tf_ammo::At( i );
		if( a.isGrenade )
			continue;
		const int idx = CBasePlayer::GetAmmoIndex( a.name );
		if( idx >= 0 && pl->m_tfAmmoLimit[idx] != want )
			return false;
	}
	return true;
}

int CountEntities( const char *cls )
{
	int n = 0;
	CBaseEntity *e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, cls )))
		n++;
	return n;
}

bool ActiveIs( CBasePlayer *pl, const char *cls ) { return pl->m_pActiveItem && FClassnameIs( pl->m_pActiveItem->pev, cls ); }

// the player spawns for real: the rules' PlayerSpawn runs (strip, map equip, loadout)
void Respawn( CBasePlayer *pl )
{
	pl->pev->health = 100;
	pl->pev->deadflag = DEAD_NO;
	pl->Spawn();
}

// the player's userinfo changes (as his client's _tfl cvar would): the info buffer and the server's cache; a spawn re-reads the buffer
void SetWire( CBasePlayer *pl, const char *wire )
{
	char *info = g_engfuncs.pfnGetInfoKeyBuffer( pl->edict());
	if( info )
		g_engfuncs.pfnSetClientKeyValue( pl->entindex(), info, (char *)tf_loadout_choice::kUserInfoKey, (char *)wire );
	tf_loadout_server::OnUserInfo( pl, wire, "test" );
}

bool IsBot( CBasePlayer *pl ) { return pl && FBitSet( pl->pev->flags, FL_FAKECLIENT ); }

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

int HumanCount( void )
{
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && !IsBot( p ) && p->m_tfTeam != tf_teams::Team::Unassigned )
			n++;
	}
	return n;
}

const char *kFull = "3,ak47,glock18,,m61,flashbang,,2,2";	// P15bv.4: v3 with counts 2 + 2 (a v1 wire now gives 1 + 1)

// state kept between the two halves of the round stages
int g_boxesBefore = 0;
int g_equipBefore = 0;
char g_botItems[256] = "";

void ItemList( CBasePlayer *pl, char *out, int size )
{
	out[0] = 0;
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
		{
			strncat( out, STRING( it->pev->classname ), size - strlen( out ) - 1 );
			strncat( out, ",", size - strlen( out ) - 1 );
		}
}


// ---- P15aq.3 helpers ----

// one frame in which `buttons` are newly pressed, run through the real CBasePlayer::ItemPostFrame (the weapon-used hook, then the weapon's own logic)
void Press( CBasePlayer *pl, int buttons )
{
	pl->pev->button = buttons;
	pl->m_afButtonPressed = buttons;
	pl->ItemPostFrame();
	pl->pev->button = 0;
	pl->m_afButtonPressed = 0;
}

// a clean life: the wire is in the info buffer (as the menu's _tfl cvar would be), the player spawns, no button is down, the apply cooldown is over
void Fresh( CBasePlayer *pl, const char *wire )
{
	pl->pev->button = 0;
	pl->m_afButtonPressed = 0;
	tf_loadout_server::TestForbidMode( false );
	pl->RemoveAllItems( FALSE );	// a C4 left by an earlier stage would be kept by the spawn
	SetWire( pl, wire );
	Respawn( pl );
	pl->m_flTfLastApply = -1000.0f;
}

CBaseWeaponContext *Ctx( CBasePlayer *pl )
{
	CBasePlayerWeapon *w = (CBasePlayerWeapon *)( pl->m_pActiveItem ? pl->m_pActiveItem->GetWeaponPtr() : nullptr );
	return w ? w->m_pWeaponContext.get() : nullptr;
}

void PlaceAt( CBasePlayer *pl, const Vector &o )
{
	pl->pev->origin = o;
	pl->SetAbsOrigin( o );
}

tf_loadout_server::ApplyResult Do( CBasePlayer *pl, const char *wire, tf_loadout_choice::Verdict *v )
{
	pl->m_flTfLastApply = -1000.0f;
	return tf_loadout_server::Apply( pl, wire, v );
}

const char *kOther = "1,m4a1,,,,";

// after a weapon action: the latch is set, B says "weapon used" and an apply is refused; the weapons in hand do not change, nothing is dropped, the choice waits for the next spawn
void CheckLocked( Result &r, CBasePlayer *pl, const char *what )
{
	char before[256], after[256];
	ItemList( pl, before, sizeof( before ));
	const int boxes = CountEntities( "weaponbox" );
	r.Check( pl->m_fTfWeaponUsed != FALSE, UTIL_VarArgs( "%s: the weapon-used latch is not set", what ));
	r.Check( tf_loadout_server::CurrentVerdict( pl ) == tf_loadout_choice::Verdict::WeaponUsed, UTIL_VarArgs( "%s: the verdict is %s, not weapon-used", what, tf_loadout_choice::VerdictName( tf_loadout_server::CurrentVerdict( pl ))));
	tf_loadout_choice::Verdict v = tf_loadout_choice::Verdict::Allowed;
	const tf_loadout_server::ApplyResult ar = Do( pl, kOther, &v );
	r.Check( ar == tf_loadout_server::ApplyResult::Refused && v == tf_loadout_choice::Verdict::WeaponUsed, UTIL_VarArgs( "%s: apply was not refused with weapon-used", what ));
	ItemList( pl, after, sizeof( after ));
	r.Check( !strcmp( before, after ) && CountEntities( "weaponbox" ) == boxes, UTIL_VarArgs( "%s: the weapons changed (%s -> %s)", what, before, after ));
	const Parsed &pp = tf_loadout_server::TestParsed( pl );
	r.Check( pp.loadout.slot[0] && !strcmp( pp.loadout.slot[0]->classname, "weapon_m4a1" ), UTIL_VarArgs( "%s: the choice was not kept for the next spawn", what ));
}

// after something that is no weapon action: nothing is locked and an immediate change would be accepted
void CheckOpen( Result &r, CBasePlayer *pl, const char *what )
{
	r.Check( !pl->m_fTfWeaponUsed, UTIL_VarArgs( "%s: the weapon-used latch was set", what ));
	r.Check( tf_loadout_server::CurrentVerdict( pl ) == tf_loadout_choice::Verdict::Allowed, UTIL_VarArgs( "%s: the verdict is %s, not allowed", what, tf_loadout_choice::VerdictName( tf_loadout_server::CurrentVerdict( pl ))));
}

// P15cu.7: the wire of a loadout with ammunition packs, built with EncodeToken (never by hand): the guns by token, then up to two pack types
const char *PackWire( const char *primary, const char *secondary, const char *melee, int type1, int n1, int type2 = -1, int n2 = 0 )
{
	static char wire[96];
	int packs[tf_ammo_packs::kTypes] = {};
	if( type1 >= 0 ) packs[type1] = n1;
	if( type2 >= 0 ) packs[type2] += n2;
	char tok[16];
	tf_ammo_packs::EncodeToken( packs, tok, sizeof( tok ));
	snprintf( wire, sizeof( wire ), "5,%s,%s,%s,,,,,,%s", primary, secondary, melee, tok );
	return wire;
}

int ReserveOfType( CBasePlayer *pl, const char *ammo ) { const int idx = CBasePlayer::GetAmmoIndex( ammo ); return idx >= 0 ? pl->m_rgAmmo[idx] : -1; }
int LimitOfType( CBasePlayer *pl, const char *ammo ) { const int idx = CBasePlayer::GetAmmoIndex( ammo ); return idx >= 0 ? pl->m_tfAmmoLimit[idx] : -2; }

// the pick-up of a gun of a class: a dropped gun comes with its own magazine and carry
void PickUp( CBasePlayer *pl, const char *classname ) { pl->GiveNamedItem( classname ); }

// P15cu.7 (replaces the P15cr.3 bought-magazine stages): the ammunition packs at spawn, in the limit, never lost (a function of its own: the chain of Cmd_f is at the compiler's nesting limit); false = not one of them
bool RunPackStage( CBasePlayer *pl, const char *stage, Result &r )
{
	using namespace tf_loadout_server;
	if( !strcmp( stage, "packs-spawn" ))	// AC3
	{
		Fresh( pl, PackWire( "m4a1", "", "knife", 2, 3 ));	// 4 + 3 = 7 points; 90 + 3 x 30 = 180
		CBaseWeaponContext *m4 = nullptr;
		for( int t = 0; t < MAX_ITEM_TYPES; t++ )
			for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
				if( FClassnameIs( it->pev, "weapon_m4a1" ) && it->GetWeaponPtr())
					m4 = ( (CBasePlayerWeapon *)it->GetWeaponPtr())->m_pWeaponContext.get();
		r.Check( m4 && m4->m_iClip >= 30 && !pl->m_tfLoadout.kicked, "the M4A1 is not loaded" );
		r.Check( Reserve( pl, "weapon_m4a1" ) == 180 && LimitOf( pl, "weapon_m4a1" ) == 180, UTIL_VarArgs( "M4A1 reserve %d limit %d, not 90 + 90 = 180", Reserve( pl, "weapon_m4a1" ), LimitOf( pl, "weapon_m4a1" )));
		const int idx = CBasePlayer::GetAmmoIndex( "556nato" );
		r.Check( tf_magazines_server::BoughtRounds( pl, idx ) == 90, UTIL_VarArgs( "bought rounds %d, not 90", tf_magazines_server::BoughtRounds( pl, idx )));
		pl->m_rgAmmo[idx] = 20;		// a reload spent 130
		for( int k = 0; k < 8; k++ )
		{
			CBaseEntity *e = CreateEntityByName( "ammo_556nato" );
			if( !e )
				break;
			e->SetAbsOrigin( pl->GetAbsOrigin());
			DispatchSpawn( e->edict());
			DispatchTouch( e->edict(), pl->edict());
			UTIL_Remove( e );
			r.Check( pl->m_rgAmmo[idx] <= 180, UTIL_VarArgs( "an ammo box took the reserve to %d, over the limit 180", pl->m_rgAmmo[idx] ));
		}
		r.Check( pl->m_rgAmmo[idx] == 180, UTIL_VarArgs( "the boxes filled the reserve to %d, not up to the limit 180", pl->m_rgAmmo[idx] ));
		pl->m_rgAmmo[idx] = 5;
		for( int k = 0; k < 6; k++ )
			PickUp( pl, "weapon_m4a1" );	// dropped M4A1s of the same type fill only up to the limit
		r.Check( pl->m_rgAmmo[idx] > 5 && pl->m_rgAmmo[idx] <= 180 && pl->m_tfAmmoLimit[idx] == 180, UTIL_VarArgs( "M4A1 pick-ups left reserve %d limit %d (want <= 180 and 180)", pl->m_rgAmmo[idx], pl->m_tfAmmoLimit[idx] ));
		ALERT( at_console, "TFLOADOUT packs-test stage=packs-spawn reserve=%d limit=%d pass=%d\n", pl->m_rgAmmo[idx], pl->m_tfAmmoLimit[idx], r.ok ? 1 : 0 );
		Respawn( pl );
	}
	else if( !strcmp( stage, "packs-shared" ))	// AC4
	{
		Fresh( pl, PackWire( "mp5navy", "glock18", "knife", 4, 2 ));	// 3 + 2 + 2 = 7; 190 + 60 = 250
		r.Check( Reserve( pl, "weapon_mp5navy" ) == 250 && Reserve( pl, "weapon_glock18" ) == 250 && LimitOf( pl, "weapon_glock18" ) == 250, UTIL_VarArgs( "MP5 + Glock 18 9 mm pool %d limit %d, not 250", Reserve( pl, "weapon_mp5navy" ), LimitOf( pl, "weapon_glock18" )));
		ALERT( at_console, "TFLOADOUT packs-test stage=packs-shared pool=%d pass=%d\n", Reserve( pl, "weapon_mp5navy" ), r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "packs-nogun" ))	// AC5
	{
		Fresh( pl, PackWire( "m4a1", "", "knife", 3, 2 ));	// 4 + 2 = 6
		const int ak = CBasePlayer::GetAmmoIndex( "762x39" );
		r.Check( pl->m_rgAmmo[ak] == 60 && pl->m_tfAmmoLimit[ak] == 60 && !Has( pl, "weapon_ak47" ), UTIL_VarArgs( "no-gun pack rounds: reserve %d limit %d, not 60 / 60", pl->m_rgAmmo[ak], pl->m_tfAmmoLimit[ak] ));
		for( int t = 0; t < MAX_ITEM_TYPES; t++ )	// he drops the M4A1 first: the Primary slot is free for the AK-47
			for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
				if( FClassnameIs( it->pev, "weapon_m4a1" ))
				{
					pl->RemovePlayerItem( it );
					it->Kill();
					break;
				}
		PickUp( pl, "weapon_ak47" );	// from a body that carried 60 spare: its own spare magazines raise the limit (once) and the rounds come with it
		r.Check( Has( pl, "weapon_ak47" ) && pl->m_tfAmmoLimit[ak] == 150, UTIL_VarArgs( "a picked-up AK-47 gave limit %d, not 90 + 60 = 150", pl->m_tfAmmoLimit[ak] ));
		pl->GiveAmmo( 90, "762x39", 999 );
		r.Check( pl->m_rgAmmo[ak] == 150 && Reserve( pl, "weapon_ak47" ) == 150, UTIL_VarArgs( "the AK-47 reserve is %d, not 90 + 60 = 150", pl->m_rgAmmo[ak] ));
		ALERT( at_console, "TFLOADOUT packs-test stage=packs-nogun reserve=%d limit=%d pass=%d\n", pl->m_rgAmmo[ak], pl->m_tfAmmoLimit[ak], r.ok ? 1 : 0 );
		Respawn( pl );
	}
	else if( !strcmp( stage, "packs-cleared-melee" ))	// AC6, a melee-only map (human: the packs are given there too)
	{
		CVAR_SET_FLOAT( "tf_dev_melee_only", 1 );
		Fresh( pl, PackWire( "awp", "", "knife", 0, 2 ));	// 6 + 2 = 8
		const int idx = CBasePlayer::GetAmmoIndex( "338mag" );
		const bool noGun = !Has( pl, "weapon_awp" );
		const int reserve = AllReserve( pl ), r338 = pl->m_rgAmmo[idx], l338 = pl->m_tfAmmoLimit[idx];
		PickUp( pl, "weapon_awp" );
		const int limitAfter = pl->m_tfAmmoLimit[idx];
		CVAR_SET_FLOAT( "tf_dev_melee_only", -1 );
		r.Check( noGun && r338 == 20 && l338 == 20 && reserve == 20, UTIL_VarArgs( "a melee-only life holds %d .338 rounds (limit %d, all ammo %d), not 20 / 20 / 20, gun %d", r338, l338, reserve, noGun ? 0 : 1 ));
		r.Check( Has( pl, "weapon_awp" ) && limitAfter == 40, UTIL_VarArgs( "a picked-up AWP gave limit %d, not 20 + 20 = 40", limitAfter ));
		Fresh( pl, PackWire( "awp", "", "knife", 0, 2 ));
		r.Check( Has( pl, "weapon_awp" ) && Reserve( pl, "weapon_awp" ) == 40 && LimitOf( pl, "weapon_awp" ) == 40, UTIL_VarArgs( "without the rule the AWP holds %d limit %d, not 20 + 20 = 40", Reserve( pl, "weapon_awp" ), LimitOf( pl, "weapon_awp" )));
		ALERT( at_console, "TFLOADOUT packs-test stage=packs-cleared-melee pass=%d\n", r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "packs-cleared-ban" ))	// AC6, a mode rule (as_ VIP ban, hostage weapon rule for a Rebel, Ghost Special Force): run in a game where the rule bans the AWP for this player
	{
		Fresh( pl, PackWire( "awp", "", "knife", 0, 2 ));
		const bool banned = !Has( pl, "weapon_awp" );
		const int idx = CBasePlayer::GetAmmoIndex( "338mag" );
		if( !banned )
			ALERT( at_console, "TFLOADOUT packs-test stage=packs-cleared-ban SKIP the AWP was not banned for this player in this game (mode %s)\n", tf_game_mode::Name( g_pGameRules->Mode()->Kind()));
		else
		{
			r.Check( pl->m_rgAmmo[idx] == 20 && pl->m_tfAmmoLimit[idx] == 20, UTIL_VarArgs( "a banned AWP leaves %d .338 rounds limit %d, not 20 / 20", pl->m_rgAmmo[idx], pl->m_tfAmmoLimit[idx] ));
			PickUp( pl, "weapon_awp" );	// a rule that bans the loadout gun usually refuses the pick-up too (as_ VIP rule); then the rounds just stay
			if( Has( pl, "weapon_awp" ))
				r.Check( pl->m_tfAmmoLimit[idx] == 40, UTIL_VarArgs( "a picked-up AWP gave limit %d, not 40", pl->m_tfAmmoLimit[idx] ));
			else
				r.Check( pl->m_rgAmmo[idx] == 20 && pl->m_tfAmmoLimit[idx] == 20, "the refused pick-up changed the rounds" );
			ALERT( at_console, "TFLOADOUT packs-test stage=packs-cleared-ban mode=%s pass=%d\n", tf_game_mode::Name( g_pGameRules->Mode()->Kind()), r.ok ? 1 : 0 );
		}
		Respawn( pl );
	}
	else if( !strcmp( stage, "packs-death" ))	// AC7
	{
		Fresh( pl, PackWire( "m4a1", "", "knife", 3, 2 ));	// 60 rounds of 7.62x39 and no AK; the M4A1 holds 60
		const int nato = CBasePlayer::GetAmmoIndex( "556nato" ), ak = CBasePlayer::GetAmmoIndex( "762x39" );
		pl->m_rgAmmo[nato] = 150;
		const int boxes = CountEntities( "weaponbox" );
		pl->PackDeadPlayerItems();
		int carried556 = 0, carried762 = 0, found = 0;
		CBaseEntity *e = nullptr;
		while(( e = UTIL_FindEntityByClassname( e, "weaponbox" )))
		{
			CWeaponBox *box = (CWeaponBox *)e;
			found++;
			for( int i = 0; i < MAX_AMMO_SLOTS; i++ )
				if( box->m_rgiszAmmo[i] )
				{
					if( !strcmp( STRING( box->m_rgiszAmmo[i] ), "556nato" )) carried556 += box->m_rgAmmo[i];
					if( !strcmp( STRING( box->m_rgiszAmmo[i] ), "762x39" )) carried762 += box->m_rgAmmo[i];
				}
		}
		if( CountEntities( "weaponbox" ) <= boxes )
			ALERT( at_console, "TFLOADOUT packs-test stage=packs-death SKIP this game's rules drop nothing at death\n" );
		else
		{
			r.Check( carried556 >= 150, UTIL_VarArgs( "the dropped M4A1 box carries %d rounds of 5.56, not the 150 reserve", carried556 ));
			r.Check( carried762 == 0, UTIL_VarArgs( "a box carries %d rounds of 7.62x39 that no gun of his used", carried762 ));
			ALERT( at_console, "TFLOADOUT packs-test stage=packs-death boxes=%d 556=%d 762x39=%d (was %d) pass=%d\n", found, carried556, carried762, ak >= 0 ? 60 : 0, r.ok ? 1 : 0 );
		}
		Respawn( pl );
	}
	else if( !strcmp( stage, "packs-old-wire" ))	// AC9
	{
		const int lines = TestKickLines();
		CVAR_SET_FLOAT( "tf_dev_loadout_kick", 1.0f );
		Fresh( pl, "4,ak47,hkusp,knife,,,,,,1,2" );	// an old client: 1 AK-47 magazine and 2 USP magazines
		CVAR_SET_FLOAT( "tf_dev_loadout_kick", 0.0f );
		r.Check( TestKickLines() == lines && !pl->m_tfLoadout.kicked && Has( pl, "weapon_ak47" ) && Has( pl, "weapon_hkusp" ), "the old v4 wire was refused or not equipped" );
		r.Check( Reserve( pl, "weapon_ak47" ) == 120 && LimitOf( pl, "weapon_ak47" ) == 120, UTIL_VarArgs( "AK-47 reserve %d limit %d, not 90 + 30 = 120", Reserve( pl, "weapon_ak47" ), LimitOf( pl, "weapon_ak47" )));
		r.Check( Reserve( pl, "weapon_hkusp" ) == 90 && LimitOf( pl, "weapon_hkusp" ) == 90, UTIL_VarArgs( "USP reserve %d limit %d, not 60 + 30 = 90", Reserve( pl, "weapon_hkusp" ), LimitOf( pl, "weapon_hkusp" )));
		ALERT( at_console, "TFLOADOUT packs-test stage=packs-old-wire ak=%d usp=%d pass=%d\n", Reserve( pl, "weapon_ak47" ), Reserve( pl, "weapon_hkusp" ), r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "packs-budget" ))
	{
		CVAR_SET_FLOAT( "tf_dev_loadout_kick", 0.0f );
		Fresh( pl, "3,m4a1,hkusp,knife,,,,," );
		const int before = TestKickLines();
		TestResetLogLimit( pl );
		OnUserInfo( pl, PackWire( "m4a1", "hkusp", "knife", 2, 5 ), "userinfo" );	// 4 + 2 + 5 = 11
		r.Check( TestKickLines() == before + 1, UTIL_VarArgs( "an over-budget v5 wire: kick lines %d -> %d (want +1)", before, TestKickLines()));
		OnUserInfo( pl, PackWire( "m4a1", "hkusp", "knife", 2, 4 ), "userinfo" );	// 10
		r.Check( TestKickLines() == before + 1, "a valid v5 wire was counted as a kick" );
		OnUserInfo( pl, "5,m4a1,hkusp,knife,,,,,,00300000000", "userinfo" );	// 11 characters
		r.Check( TestKickLines() == before + 2, "a short pack field was not refused" );
		OnUserInfo( pl, "5,m4a1,hkusp,knife,,,,,,0030000000x0", "userinfo" );
		r.Check( TestKickLines() == before + 3, "a bad pack character was not refused" );
		char reason[128];
		SetWire( pl, PackWire( "m4a1", "hkusp", "knife", 2, 5 ));
		r.Check( !CheckConnect( pl->edict(), reason ) && strstr( reason, "your loadout is not valid" ), "an over-budget v5 wire was accepted at connect" );
		SetWire( pl, PackWire( "m4a1", "hkusp", "knife", 2, 4 ));
		r.Check( CheckConnect( pl->edict(), reason ), "a valid v5 wire was refused at connect" );
		SetWire( pl, "" );
		Fresh( pl, "3,ak47,hkusp,knife,,,,," );
		ALERT( at_console, "TFLOADOUT packs-test stage=packs-budget lines=%d pass=%d\n", TestKickLines() - before, r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "packs-apply" ))
	{
		Fresh( pl, "3,m4a1,hkusp,knife,,,,," );
		r.Check( Reserve( pl, "weapon_m4a1" ) == 90, "setup: the M4A1 reserve is not 90" );
		tf_loadout_choice::Verdict v = tf_loadout_choice::Verdict::TooFar;
		const int lines = TestEquipLines();
		r.Check( Do( pl, PackWire( "m4a1", "hkusp", "knife", 2, 2 ), &v ) == ApplyResult::Applied && v == tf_loadout_choice::Verdict::Allowed, "apply with packs was not accepted right after the spawn" );
		r.Check( TestEquipLines() == lines + 1, "not exactly one TFLOADOUT equip" );
		r.Check( Reserve( pl, "weapon_m4a1" ) == 150 && LimitOf( pl, "weapon_m4a1" ) == 150, UTIL_VarArgs( "after the change the M4A1 holds %d limit %d, not 150 / 150", Reserve( pl, "weapon_m4a1" ), LimitOf( pl, "weapon_m4a1" )));
		r.Check( Do( pl, "3,m4a1,hkusp,knife,,,,,", &v ) == ApplyResult::Applied && Reserve( pl, "weapon_m4a1" ) == 90 && LimitOf( pl, "weapon_m4a1" ) == 90, UTIL_VarArgs( "changing back left the M4A1 at %d / %d, not 90 / 90", Reserve( pl, "weapon_m4a1" ), LimitOf( pl, "weapon_m4a1" )));
		ALERT( at_console, "TFLOADOUT packs-test stage=packs-apply pass=%d\n", r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "packs-vip" ))	// AC10
	{
		SetWire( pl, PackWire( "", "", "knife", 4, 2 ));
		tf_vip_server::EquipKit( pl, "test" );
		r.Check( Reserve( pl, "weapon_deagle" ) == 35 && LimitOf( pl, "weapon_deagle" ) == 35, UTIL_VarArgs( "the VIP kit's Deagle reserve %d limit %d, not 35 / 35 (the kit is unchanged)", Reserve( pl, "weapon_deagle" ), LimitOf( pl, "weapon_deagle" )));
		r.Check( ReserveOfType( pl, "9mm" ) == 60 && LimitOfType( pl, "9mm" ) == 60, UTIL_VarArgs( "the VIP holds %d rounds of 9 mm limit %d, not 2 packs = 60", ReserveOfType( pl, "9mm" ), LimitOfType( pl, "9mm" )));
		ALERT( at_console, "TFLOADOUT packs-test stage=packs-vip 9mm=%d pass=%d\n", ReserveOfType( pl, "9mm" ), r.ok ? 1 : 0 );
		SetWire( pl, "" );
		Respawn( pl );
	}
	else if( !strcmp( stage, "packs-bots" ))	// AC10
	{
		CBasePlayer *b = FirstBot();
		if( !b )
			ALERT( at_console, "TFLOADOUT packs-test stage=packs-bots SKIP no bot in this game (bots are multiplayer only)\n" );
		else
		{
			b->Spawn();
			const int idx = CBasePlayer::GetAmmoIndex( "45acp" );
			r.Check( tf_magazines_server::BoughtRounds( b, idx ) == 0 && !tf_magazines_server::Limited( b ) && b->m_tfAmmoLimit[idx] == -1, "a bot has bought rounds or a limit" );
			r.Check( b->m_rgAmmo[idx] == tf_ammo::ByName( "45acp" )->maxCarry, UTIL_VarArgs( "a bot holds %d .45 ACP rounds, not the full %d", b->m_rgAmmo[idx], tf_ammo::ByName( "45acp" )->maxCarry ));
			ALERT( at_console, "TFLOADOUT packs-test stage=packs-bots 45acp=%d pass=%d\n", b->m_rgAmmo[idx], r.ok ? 1 : 0 );
		}
	}
	// the HUD evidence: a loadout in hand, for a screenshot of the ammo panel
	else if( !strcmp( stage, "packs-hud-bought" ))
		Fresh( pl, PackWire( "m4a1", "hkusp", "knife", 2, 4 ));		// 5.56 reserve 60 + 120 = 180
	else if( !strcmp( stage, "packs-hud-wide" ))
		Fresh( pl, PackWire( "p90", "", "knife", 7, 4 ));		// 5.7x28 reserve 150 + 120 = 270, above 254
	else
		return false;
	return true;
}

// P15cz.7: the spare-round floors in every game play and in single-player (stage "floors"); false = not this stage
bool RunFloorsStage( CBasePlayer *pl, const char *stage, Result &r )
{
	if( strcmp( stage, "floors" ))
		return false;
	auto Case = [&]( const char *name, bool pass, const char *ammo )
	{
		const int idx = CBasePlayer::GetAmmoIndex( ammo );
		ALERT( at_console, "TFLOADOUT floors-test case=%s reserve=%d limit=%d %s\n", name, idx >= 0 ? pl->m_rgAmmo[idx] : -1, idx >= 0 ? pl->m_tfAmmoLimit[idx] : -1, pass ? "PASS" : "FAIL" );
		r.Check( pass, UTIL_VarArgs( "floors case %s failed", name ));
	};
	auto Is = [&]( const char *ammo, int v ) { return ReserveOfType( pl, ammo ) == v && LimitOfType( pl, ammo ) == v; };
	const int p556 = tf_ammo_packs::IndexOf( "556nato" ), p12 = tf_ammo_packs::IndexOf( "12gauge" ), p9 = tf_ammo_packs::IndexOf( "9mm" );
	Fresh( pl, "3,m4a1,hkusp,knife,,,,," );
	Case( "a-m4a1-usp", Is( "556nato", 90 ) && Is( "45acp", 60 ), "556nato" );
	Fresh( pl, "3,ak47,glock18,knife,,,,," );
	Case( "b-ak47-glock", Is( "762x39", 90 ) && Is( "9mm", 120 ), "762x39" );
	Fresh( pl, "3,scout,elite,knife,,,,," );
	Case( "c-scout-elite", Is( "762nato", 90 ) && Is( "9mm", 120 ), "762nato" );
	Fresh( pl, "3,galil,tmp,knife,,,,," );
	Case( "d-galil-tmp", Is( "556nato", 90 ) && Is( "9mm", 120 ), "556nato" );
	Fresh( pl, "3,mp5navy,glock18,knife,,,,," );
	Case( "e-mp5-glock", Is( "9mm", 190 ), "9mm" );
	Fresh( pl, "3,m3,serbu,knife,,,,," );
	Case( "f-m3-serbu", Is( "12gauge", 56 ), "12gauge" );
	Fresh( pl, "3,xm1014,hkusp,knife,,,,," );
	Case( "g-xm1014-usp", Is( "12gauge", 56 ), "12gauge" );
	Fresh( pl, PackWire( "m4a1", "", "knife", p556, 2 ));
	Case( "h-m4a1-2packs", Is( "556nato", 150 ), "556nato" );
	Fresh( pl, PackWire( "m3", "", "knife", p12, 1 ));
	Case( "i-m3-1pack", Is( "12gauge", 64 ), "12gauge" );
	Fresh( pl, "3,p90,fiveseven,knife,,,,," );
	Case( "j-p90-fiveseven", Is( "57mm", 250 ), "57mm" );
	// k: a gun of a type the loadout did not give raises the limit to the floor, and the normal sum above it stays
	{
		Fresh( pl, "3,,hkusp,knife,,,,," );
		const int nato = CBasePlayer::GetAmmoIndex( "556nato" );
		pl->GiveNamedItem( "weapon_m4a1" );
		const bool first = pl->m_tfAmmoLimit[nato] == 90;
		CBasePlayerItem *m4 = nullptr;
		for( int t = 0; t < MAX_ITEM_TYPES; t++ )
			for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
				if( FClassnameIs( it->pev, "weapon_m4a1" ))
					m4 = it;
		if( m4 )
		{
			pl->RemovePlayerItem( m4 );
			m4->Kill();
		}
		pl->GiveNamedItem( "weapon_galil" );
		Case( "k-pickup", first && pl->m_tfAmmoLimit[nato] == 130, "556nato" );
	}
	// l: a rule that removes the gun gives no floor, the packs still come (R12)
	{
		CVAR_SET_FLOAT( "tf_dev_melee_only", 1 );
		Fresh( pl, PackWire( "ak47", "glock18", "knife", p9, 2 ));
		const bool none = !Has( pl, "weapon_ak47" ) && !Has( pl, "weapon_glock18" );
		const bool ok = none && ReserveOfType( pl, "762x39" ) == 0 && LimitOfType( pl, "762x39" ) == 0 && Is( "9mm", 60 );
		CVAR_SET_FLOAT( "tf_dev_melee_only", -1 );
		Case( "l-melee-only-packs", ok, "9mm" );
	}
	// m: a bot outside Gun game is not limited (R7)
	{
		CBasePlayer *bot = nullptr;
		for( int i = 1; i <= gpGlobals->maxClients && !bot; i++ )
		{
			CBasePlayer *b = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( b && b->IsPlayer() && IsBot( b ))
				bot = b;
		}
		if( bot )
		{
			bot->Spawn();
			const int idx = CBasePlayer::GetAmmoIndex( "45acp" );
			const bool ok = !tf_magazines_server::Limited( bot ) && idx >= 0 && bot->m_tfAmmoLimit[idx] == -1 && tf_magazines_server::CapFor( bot, idx, tf_ammo::ByName( "45acp" )->maxCarry ) == tf_ammo::ByName( "45acp" )->maxCarry;
			ALERT( at_console, "TFLOADOUT floors-test case=m-bot reserve=%d limit=%d %s\n", bot->m_rgAmmo[idx], bot->m_tfAmmoLimit[idx], ok ? "PASS" : "FAIL" );
			r.Check( ok, "floors case m-bot failed" );
		}
		else
			ALERT( at_console, "TFLOADOUT floors-test case=m-bot SKIP (no bot)\n" );
	}
	// n: a map ammo box refills only up to the floored limit
	{
		Fresh( pl, "3,m4a1,,knife,,,,," );
		const int idx = CBasePlayer::GetAmmoIndex( "556nato" );
		pl->m_rgAmmo[idx] = 10;
		bool never = true;
		for( int k = 0; k < 8; k++ )
		{
			CBaseEntity *e = CreateEntityByName( "ammo_556nato" );
			if( !e )
				break;
			e->SetAbsOrigin( pl->GetAbsOrigin());
			DispatchSpawn( e->edict());
			DispatchTouch( e->edict(), pl->edict());
			UTIL_Remove( e );
			never = never && pl->m_rgAmmo[idx] <= 90;
		}
		Case( "n-ammo-box", never && pl->m_rgAmmo[idx] == 90, "556nato" );
	}
	Fresh( pl, "3,ak47,glock18,knife,,,,," );
	return true;
}


// ---- P15db.1: the attachment stages (the wire, the server check, the gun instance that keeps its ACOG, the teammates' note) ----

CBasePlayerItem *ItemOf( CBasePlayer *pl, const char *classname )
{
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
			if( FClassnameIs( it->pev, classname ))
				return it;
	return nullptr;
}

bool HasAcog( CBasePlayerItem *it )
{
	return it && tf_attach_server::MountedOn( it ).item[0] == tf_weapon_attach::ItemId::Acog;
}

// a weaponbox that holds a gun of this class: the gun instance, or nullptr
CBasePlayerItem *BoxedGun( const char *classname )
{
	CBaseEntity *e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, "weaponbox" )))
	{
		CWeaponBox *box = dynamic_cast<CWeaponBox *>( e );
		if( !box )
			continue;
		for( int t = 0; t < MAX_ITEM_TYPES; t++ )
			if( box->m_rgpPlayerItems[t] && FClassnameIs( box->m_rgpPlayerItems[t]->pev, classname ))
				return box->m_rgpPlayerItems[t];
	}
	return nullptr;
}

CWeaponBox *BoxOf( const char *classname )
{
	CBaseEntity *e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, "weaponbox" )))
	{
		CWeaponBox *box = dynamic_cast<CWeaponBox *>( e );
		if( !box )
			continue;
		for( int t = 0; t < MAX_ITEM_TYPES; t++ )
			if( box->m_rgpPlayerItems[t] && FClassnameIs( box->m_rgpPlayerItems[t]->pev, classname ))
				return box;
	}
	return nullptr;
}

void SendNames( CBasePlayer *pl, const char *wire, const char *p, const char *s )
{
	const char *argv[5] = { "tf_loadout_names", "1", wire, p, s };
	tf_loadout_server::ReceiveNames( pl, 5, argv );
}

const char *kAcog2 = "6,m4a1,tmp,knife,,,,,,000000000000,aa";	// M4A1 + TMP, both with the ACOG (9 points)

bool RunAttachStage( CBasePlayer *pl, const char *stage, Result &r )
{
	using namespace tf_loadout_server;
	if( strncmp( stage, "attach-", 7 ))
		return false;
	if( !strcmp( stage, "attach-equip" ))	// AC2, AC4, AC7, AC15: SP and MP
	{
		Fresh( pl, kAcog2 );
		CBasePlayerItem *m4 = ItemOf( pl, "weapon_m4a1" ), *tmp = ItemOf( pl, "weapon_tmp" );
		r.Check( HasAcog( m4 ) && HasAcog( tmp ), "the M4A1 and the TMP of the ACOG loadout do not both carry the ACOG" );
		r.Check( pl->m_tfLoadout.hasGiven && pl->m_tfLoadout.given.attach[0].item[0] == tf_weapon_attach::ItemId::Acog && pl->m_tfLoadout.given.attach[1].item[0] == tf_weapon_attach::ItemId::Acog, "given does not carry both attachments" );
		r.Check( !pl->m_tfLoadout.kicked && tf_loadout_choice::LoadoutCost( TestParsed( pl ).loadout ) == 9, UTIL_VarArgs( "the ACOG loadout costs %d, not the 9 of the plain guns", tf_loadout_choice::LoadoutCost( TestParsed( pl ).loadout )));
		Fresh( pl, "3,m4a1,tmp,knife,,,,," );
		r.Check( !HasAcog( ItemOf( pl, "weapon_m4a1" )) && !HasAcog( ItemOf( pl, "weapon_tmp" )) && tf_weapon_attach::IsEmpty( pl->m_tfLoadout.given.attach[0] ), "a plain loadout of the same guns carries an ACOG" );
		Fresh( pl, "6,m4a1,tmp,knife,,,,,,000000000000,a0" );
		r.Check( HasAcog( ItemOf( pl, "weapon_m4a1" )) && !HasAcog( ItemOf( pl, "weapon_tmp" )), "only the Primary should carry the ACOG (a0)" );
		Fresh( pl, "6,ak47,tmp,knife,,,,,,000000000000,0a" );
		r.Check( !HasAcog( ItemOf( pl, "weapon_ak47" )) && HasAcog( ItemOf( pl, "weapon_tmp" )), "only the Secondary should carry the ACOG (0a)" );
		Fresh( pl, kAcog2 );	// the evidence runs save here: both guns carry the ACOG
		ALERT( at_console, "TFATTACHTEST stage=attach-equip pass=%d\n", r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "attach-drop" ))	// AC8: the Drop key path, a death drop, the infection-drop helper; a bot picks one up
	{
		Fresh( pl, kAcog2 );
		r.Check( ActiveIs( pl, "weapon_m4a1" ) && HasAcog( ItemOf( pl, "weapon_m4a1" )), "setup: the ACOG M4A1 is not in hand" );
		pl->DropPlayerItem( nullptr );
		r.Check( !Has( pl, "weapon_m4a1" ) && HasAcog( BoxedGun( "weapon_m4a1" )), "the dropped M4A1 lost its ACOG (or was not dropped)" );
		r.Check( HasAcog( ItemOf( pl, "weapon_tmp" )), "the TMP lost its ACOG when the M4A1 was dropped" );
		r.Check( ActiveIs( pl, "weapon_tmp" ) && HasAcog( pl->m_pActiveItem ), UTIL_VarArgs( "after dropping the ACOG primary %s is in hand, not the ACOG TMP", pl->m_pActiveItem ? STRING( pl->m_pActiveItem->pev->classname ) : "nothing" ));
		CBasePlayer *bot = FirstBot();
		CWeaponBox *box = BoxOf( "weapon_m4a1" );
		if( bot && box )
		{
			bot->RemoveAllItems( FALSE );
			box->m_flDropperNoTakeUntil = 0.0f;
			box->pev->flags |= FL_ONGROUND;	// the box has not landed yet in this frame
			DispatchTouch( box->edict(), bot->edict());
			r.Check( HasAcog( ItemOf( bot, "weapon_m4a1" )), "the bot that picked the ACOG M4A1 up does not carry its ACOG" );
			bot->Spawn();	// back to his own loadout
		}
		else if( box )
		{
			box->m_flDropperNoTakeUntil = 0.0f;
			box->pev->owner = nullptr;
			box->pev->flags |= FL_ONGROUND;	// the box has not landed yet in this frame
			DispatchTouch( box->edict(), pl->edict());
			r.Check( HasAcog( ItemOf( pl, "weapon_m4a1" )), "the player who picked his ACOG M4A1 up again does not carry its ACOG" );
		}
		else
			r.Fail( "the dropped M4A1 box was not found" );
		// the death drop and the infection-drop helper drop both guns with their ACOGs
		Fresh( pl, kAcog2 );
		const int dropped = pl->TF_DropLoadoutWeapons( "test" );
		r.Check( dropped >= 2 && HasAcog( BoxedGun( "weapon_m4a1" )) && HasAcog( BoxedGun( "weapon_tmp" )), UTIL_VarArgs( "the helper dropped %d guns; the boxed guns lost an ACOG", dropped ));
		Fresh( pl, "3,ak47,hkusp,knife,,,,," );
		ALERT( at_console, "TFATTACHTEST stage=attach-drop bot=%d pass=%d\n", bot ? 1 : 0, r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "attach-awp" ))	// P15dd.3 AC6, AC10, AC14: the AWP takes the ACOG (wire v6), a plain AWP profile stays plain, the ACOG AWP drops and is picked up with its ACOG
	{
		Fresh( pl, "6,awp,,knife,,,,,,000000000000,a0" );
		r.Check( HasAcog( ItemOf( pl, "weapon_awp" )) && !pl->m_tfLoadout.kicked, "the AWP of the v6 loadout does not carry the ACOG (or the wire was refused)" );
		Fresh( pl, "3,awp,,knife,,,,," );
		r.Check( Has( pl, "weapon_awp" ) && !HasAcog( ItemOf( pl, "weapon_awp" )), "a saved AWP loadout without an attachment does not load as a Default AWP (R3)" );
		Fresh( pl, "6,ak47,,knife,,,,,,000000000000,a0" );
		r.Check( !HasAcog( ItemOf( pl, "weapon_ak47" )), "an ACOG on an AK-47 was accepted" );
		Fresh( pl, "6,awp,,knife,,,,,,000000000000,a0" );
		r.Check( ActiveIs( pl, "weapon_awp" ) && HasAcog( pl->m_pActiveItem ), "setup: the ACOG AWP is not in hand" );
		pl->DropPlayerItem( nullptr );
		r.Check( !Has( pl, "weapon_awp" ) && HasAcog( BoxedGun( "weapon_awp" )), "the dropped AWP lost its ACOG (or was not dropped)" );
		CBasePlayer *bot = FirstBot();
		CWeaponBox *box = BoxOf( "weapon_awp" );
		if( bot && box )
		{
			bot->RemoveAllItems( FALSE );
			box->m_flDropperNoTakeUntil = 0.0f;
			box->pev->flags |= FL_ONGROUND;	// the box has not landed yet in this frame
			DispatchTouch( box->edict(), bot->edict());
			r.Check( HasAcog( ItemOf( bot, "weapon_awp" )), "the bot that picked the ACOG AWP up does not carry its ACOG" );
			bot->Spawn();	// back to his own loadout
		}
		else if( box )
		{
			box->m_flDropperNoTakeUntil = 0.0f;
			box->pev->owner = nullptr;
			box->pev->flags |= FL_ONGROUND;	// the box has not landed yet in this frame
			DispatchTouch( box->edict(), pl->edict());
			r.Check( HasAcog( ItemOf( pl, "weapon_awp" )), "the player who picked his ACOG AWP up again does not carry its ACOG" );
		}
		else
			r.Fail( "the dropped AWP box was not found" );
		Fresh( pl, "6,awp,,knife,,,,,,000000000000,a0" );	// the evidence runs save here: the AWP carries the ACOG
		ALERT( at_console, "TFATTACHTEST stage=attach-awp bot=%d pass=%d\n", bot ? 1 : 0, r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "attach-report" ))	// AC9: after a save + load or a level change: the guns of the last ACOG loadout still carry it
	{
		CBasePlayerItem *m4 = ItemOf( pl, "weapon_m4a1" ), *tmp = ItemOf( pl, "weapon_tmp" );
		ALERT( at_console, "TFATTACHTEST stage=attach-report m4a1=%d tmp=%d\n", m4 ? ( HasAcog( m4 ) ? 1 : 0 ) : -1, tmp ? ( HasAcog( tmp ) ? 1 : 0 ) : -1 );
		r.Check( HasAcog( m4 ) && HasAcog( tmp ), "the M4A1 and the TMP do not both carry the ACOG" );
	}
	else if( !strcmp( stage, "attach-note" ))	// AC10, AC3, AC15: the names, then the teammates' note text
	{
		Fresh( pl, "3,m4a1,tmp,knife,,,,," );
		SendNames( pl, kAcog2, "Long range", "" );
		r.Check( pl->m_tfLoadout.names.Find( kAcog2 ) && !strcmp( pl->m_tfLoadout.names.Find( kAcog2 )->name[0], "Long range" ), "the names table did not take the request" );
		r.Check( Do( pl, kAcog2, nullptr ) == ApplyResult::Applied, "apply was not accepted" );
		r.Check( !strcmp( pl->m_tfLoadout.givenNames[0], "Long range" ) && !pl->m_tfLoadout.givenNames[1][0], UTIL_VarArgs( "the given names are \"%s\" / \"%s\"", pl->m_tfLoadout.givenNames[0], pl->m_tfLoadout.givenNames[1] ));
		tf_chat_notes::LoadoutFacts f;
		f.outcome = tf_chat_notes::ApplyOutcome::Applied;
		f.number = 1; f.modeHasTeams = true; f.onTeam = true; f.name = "Hawk"; f.given = &pl->m_tfLoadout.given;
		f.variant[0] = pl->m_tfLoadout.givenNames[0]; f.variant[1] = pl->m_tfLoadout.givenNames[1];
		const tf_chat_notes::LoadoutNoteTexts t = tf_chat_notes::LoadoutNotes( f );
		r.Check( t.mates == "Hawk changed loadout: M4A1 (Long range), TMP", UTIL_VarArgs( "the mates note reads \"%s\"", t.mates.c_str()));
		// the wire without names: gun names only; a name sent for a wire that is not applied does not leak into it
		SendNames( pl, "6,m4a1,tmp,knife,,,,,,000000000000,a0", "Other", "" );
		pl->m_flTfLastApply = -1000.0f;
		r.Check( Do( pl, "3,m4a1,tmp,knife,,,,,", nullptr ) == ApplyResult::Applied && !pl->m_tfLoadout.givenNames[0][0], "a wire with no names still shows a name" );
		// a name-only difference: the same wire, other names: the table takes them (the wire is not a different loadout)
		SendNames( pl, kAcog2, "Short range", "Fast" );
		r.Check( !strcmp( pl->m_tfLoadout.names.Find( kAcog2 )->name[0], "Short range" ) && pl->m_tfLoadout.names.Count() == 2, "the same wire with new names was not replaced in the table" );
		ALERT( at_console, "TFATTACHTEST stage=attach-note mates=\"%s\" pass=%d\n", t.mates.c_str(), r.ok ? 1 : 0 );
		Fresh( pl, "3,ak47,hkusp,knife,,,,," );
	}
	else if( !strcmp( stage, "attach-names-bad" ))	// AC6: every bad name is ignored and logged, nobody is kicked, the gun is still given
	{
		Fresh( pl, kAcog2 );
		pl->m_tfLoadout.names.Clear();
		const char *bad[] = { "Default", "default", " lead", "trail ", "quo\"te", "back\\slash", "abcdefghijklmnopqrstuvwxy" };
		int n = 0;
		for( const char *b : bad )
		{
			pl->m_tfLoadout.namesWindowStart = -1000.0f;	// a fresh rate window: this stage tests the rule, not the limit
			SendNames( pl, kAcog2, b, "" );
			const tf_variant_names::Names *k = pl->m_tfLoadout.names.Find( kAcog2 );
			r.Check( k && !k->name[0][0], UTIL_VarArgs( "the bad name \"%s\" was kept", b ));
			n++;
		}
		pl->m_tfLoadout.namesWindowStart = -1000.0f;
		SendNames( pl, kAcog2, "Good", "TMP ACOG" );
		r.Check( pl->m_tfLoadout.names.Find( kAcog2 ) && !strcmp( pl->m_tfLoadout.names.Find( kAcog2 )->name[1], "TMP ACOG" ), "a good secondary name beside a bad primary was lost" );
		pl->m_tfLoadout.namesWindowStart = -1000.0f;
		SendNames( pl, "3,m4a1,tmp,knife,,,,,", "Named", "" );	// a name on a wire with no attachment
		r.Check( pl->m_tfLoadout.names.Find( "3,m4a1,tmp,knife,,,,," ) && !pl->m_tfLoadout.names.Find( "3,m4a1,tmp,knife,,,,," )->name[0][0], "a name on a plain wire was kept" );
		const char *argv4[4] = { "tf_loadout_names", "1", kAcog2, "x" };
		const char *argvV[5] = { "tf_loadout_names", "2", kAcog2, "x", "y" };
		const int tableBefore = pl->m_tfLoadout.names.Count();
		pl->m_tfLoadout.namesWindowStart = -1000.0f;
		ReceiveNames( pl, 4, argv4 );
		ReceiveNames( pl, 5, argvV );
		r.Check( pl->m_tfLoadout.names.Count() == tableBefore, "a bad command changed the table" );
		// the rate limit: 8 per second, the rest dropped
		pl->m_tfLoadout.names.Clear();
		pl->m_tfLoadout.namesWindowStart = -1000.0f;
		char w[96];
		for( int i = 0; i < 10; i++ )
		{
			snprintf( w, sizeof( w ), "6,m4a1,tmp,knife,,,,,,00000000000%d,a0", i );
			SendNames( pl, w, "Fast", "" );
		}
		r.Check( pl->m_tfLoadout.names.Count() == tf_variant_names::kMaxNameSets && pl->m_tfLoadout.namesInWindow == tf_variant_names::kNamesPerSecond, UTIL_VarArgs( "rate limit: table %d, accepted %d in the window (want 8 and 8)", pl->m_tfLoadout.names.Count(), pl->m_tfLoadout.namesInWindow ));
		pl->m_tfLoadout.namesWindowStart = -1000.0f;
		r.Check( !pl->m_tfLoadout.kicked && HasAcog( ItemOf( pl, "weapon_m4a1" )) && Has( pl, "weapon_tmp" ), "a bad name kicked the player or removed a gun" );
		ALERT( at_console, "TFATTACHTEST stage=attach-names-bad tried=%d pass=%d\n", n, r.ok ? 1 : 0 );
		Fresh( pl, "3,ak47,hkusp,knife,,,,," );
	}
	else if( !strcmp( stage, "attach-refuse" ))	// AC5, AC13: the hand-made wires are refused at connect and, set later, kick (would-kick here: the host is the one client)
	{
		const char *wires[] = { "6,ak47,tmp,knife,,,,,,000000000000,a0", "6,m4a1,serbu,knife,,,,,,000000000000,0a", "6,,tmp,knife,,,,,,000000000000,a0", "6,ballisticshield,tmp,knife,,,,,,000000000000,a0",
			"6,m4a1,tmp,knife,,,,,,000000000000,a", "6,m4a1,tmp,knife,,,,,,000000000000,ax" };
		bool allRefused = true;
		char reason[128];
		for( const char *wr : wires )
		{
			SetWire( pl, wr );
			const bool ok = CheckConnect( pl->edict(), reason );
			allRefused = allRefused && !ok && strstr( reason, "your loadout is not valid" );
			ALERT( at_console, "TFATTACHTEST connect wire=%s ok=%d reason=%s\n", wr, ok ? 1 : 0, reason );
		}
		r.Check( allRefused, "a hand-made attachment wire was accepted at connect" );
		SetWire( pl, kAcog2 );
		r.Check( CheckConnect( pl->edict(), reason ) && !reason[0], "the valid ACOG wire was refused at connect" );
		CVAR_SET_FLOAT( "tf_dev_loadout_kick", 0.0f );
		Fresh( pl, "3,ak47,hkusp,knife,,,,," );
		const int before = TestKickLines();
		TestResetLogLimit( pl );
		OnUserInfo( pl, "6,ak47,tmp,knife,,,,,,000000000000,a0", "userinfo" );
		r.Check( TestKickLines() == before + 1, UTIL_VarArgs( "an ACOG on an AK-47 set later: kick lines %d -> %d (want +1)", before, TestKickLines()));
		OnUserInfo( pl, "6,m4a1,tmp,knife,,,,,,000000000000,ax", "userinfo" );
		r.Check( TestKickLines() == before + 2, "a malformed attachment field set later was not refused" );
		Fresh( pl, "3,ak47,hkusp,knife,,,,," );
		ALERT( at_console, "TFATTACHTEST stage=attach-refuse refused=%d pass=%d\n", allRefused ? 1 : 0, r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "attach-rules" ))	// AC11, AC12: the weapon-class rules treat an ACOG gun as the plain gun; plain give / armoury give a plain gun
	{
		CVAR_SET_FLOAT( "tf_dev_melee_only", 1 );	// the fy_ / aim_ rule
		Fresh( pl, kAcog2 );
		r.Check( ItemCount( pl ) == 0 && KnifeCount( pl ) == 1 && tf_weapon_attach::IsEmpty( pl->m_tfLoadout.given.attach[0] ) && tf_weapon_attach::IsEmpty( pl->m_tfLoadout.given.attach[1] ), "the melee-only rule kept a gun or its attachment" );
		CVAR_SET_FLOAT( "tf_dev_melee_only", -1 );
		Fresh( pl, "3,,hkusp,knife,,,,," );	// a free Primary slot for the gift
		pl->GiveNamedItem( "weapon_m4a1" );	// give: a plain gun
		r.Check( Has( pl, "weapon_m4a1" ) && !HasAcog( ItemOf( pl, "weapon_m4a1" )), "give weapon_m4a1 gave no gun or an ACOG" );
		Fresh( pl, "3,ak47,hkusp,knife,,,,," );
		CBasePlayerItem *ak = ItemOf( pl, "weapon_ak47" );
		tf_weapon_attach::Mounted acog;
		acog.item[0] = tf_weapon_attach::ItemId::Acog;
		r.Check( !tf_attach_server::Mount( pl, ak, acog, "test" ) && !HasAcog( ak ), "the ACOG was mounted on an AK-47" );
		CBasePlayerItem *knife = ItemOf( pl, "weapon_knife" );
		r.Check( !tf_attach_server::Mount( pl, knife, acog, "test" ) && !HasAcog( knife ), "the ACOG was mounted on the knife" );
		Fresh( pl, "3,m4a1,hkusp,knife,,,,," );
		CBasePlayerItem *m4 = ItemOf( pl, "weapon_m4a1" );
		r.Check( tf_attach_server::Mount( pl, m4, acog, "test" ) && HasAcog( m4 ), "the test mount on an M4A1 failed" );
		// a rule that removes the gun removes its attachment: the VIP / hostage / Ghost bans are exercised in their own games (the same path as the melee-only rule above)
		Fresh( pl, "3,ak47,hkusp,knife,,,,," );
		ALERT( at_console, "TFATTACHTEST stage=attach-rules pass=%d\n", r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "attach-ban" ))	// P15db.6: a weapon-ban rule of the game play clears an ACOG gun together with its ACOG (hostage Rebel, Ghost Rebel / Special Force, as_ VIP); a gun the rule lets stay keeps it
	{
		Fresh( pl, kAcog2 );	// M4A1 + TMP, both with the ACOG
		CBasePlayerItem *gun[2] = { ItemOf( pl, "weapon_m4a1" ), ItemOf( pl, "weapon_tmp" ) };
		for( int a = 0; a < 2; a++ )
		{
			const bool acog = !tf_weapon_attach::IsEmpty( pl->m_tfLoadout.given.attach[a] );
			if( gun[a] )
				r.Check( HasAcog( gun[a] ) && acog, UTIL_VarArgs( "slot %d: the gun stayed but its ACOG is gone (held acog %d, given acog %d)", a, HasAcog( gun[a] ) ? 1 : 0, acog ? 1 : 0 ));
			else
				r.Check( !acog, UTIL_VarArgs( "slot %d: the rule cleared the gun but the loadout still reports its ACOG", a ));
		}
		ALERT( at_console, "TFATTACHTEST stage=attach-ban mode=%s team=%d m4a1=%d m4a1Acog=%d tmp=%d tmpAcog=%d pass=%d\n", tf_game_mode::Name( g_pGameRules->Mode()->Kind()), (int)pl->m_tfTeam,
			gun[0] ? 1 : 0, gun[0] && HasAcog( gun[0] ) ? 1 : 0, gun[1] ? 1 : 0, gun[1] && HasAcog( gun[1] ) ? 1 : 0, r.ok ? 1 : 0 );
		Respawn( pl );
	}
	else if( !strcmp( stage, "attach-oldclient" ))	// AC2, AC13: a v5 wire (packs) and a v3 wire equip exactly as before, no names needed
	{
		pl->m_tfLoadout.names.Clear();
		Fresh( pl, PackWire( "m4a1", "tmp", "knife", 2, 1 ));
		r.Check( Has( pl, "weapon_m4a1" ) && Has( pl, "weapon_tmp" ) && !HasAcog( ItemOf( pl, "weapon_m4a1" )) && !pl->m_tfLoadout.kicked && pl->m_tfLoadout.names.Count() == 0, "the v5 wire did not equip plain guns" );
		Fresh( pl, "3,m4a1,tmp,knife,,,,," );
		r.Check( Has( pl, "weapon_m4a1" ) && Has( pl, "weapon_tmp" ) && !pl->m_tfLoadout.kicked, "the v3 wire did not equip" );
		ALERT( at_console, "TFATTACHTEST stage=attach-oldclient pass=%d\n", r.ok ? 1 : 0 );
		Fresh( pl, "3,ak47,hkusp,knife,,,,," );
	}
	else
		return false;
	return true;
}

void Cmd_f( void )
{
	const char *rules = g_pGameRules->IsMultiplayer() ? "multiplayer" : "single-player";
	if( CMD_ARGC() < 3 )
	{
		ALERT( at_console, "usage: tf_test_loadout <client#> <full|beretta|p228|partial|empty|strip|shared|serbu|pin|c4|reject|malformed|spam|carry|mid-action|map-equip|spectator|restore|bot|round-setup|round-report|round-c4|round-bot-setup|round-bot-report|change|change-empty|refuse-shot|used-dryfire|used-reload|used-scope|used-firemode|used-pin|used-throw-setup|used-throw-report|used-c4|free-switch|free-move|free-use|free-drop|held-at-spawn|refuse-far|edge|twice|same|again|respawn|levelchange|not-playing|mode|bot-apply|latch-round-setup|latch-round-report|spawn|knife-full|knife-only|knife-missing|knife-rejected|knife-malformed|knife-dropchain|knife-respawn|knife-bot|melee-map-full|melee-map-respawn|melee-map-pickup|melee-map-change|melee-map-round-setup|melee-map-round-report|melee-map-bot|clear-armoury|melee-map-off|full-map|armor-kevlar|armor-helmet|armor-none|armor-melee-map|armor-use-now|armor-bots|gren-count|gren-max|gren-old-wire|gren-bad-count|gren-pickup-human|gren-melee-map|gren-vip|gren-bot|budget-ok|budget-over-kick|budget-connect-refuse|budget-bot|draw-after-last-grenade|draw-after-retire-pending|draw-after-drop|no-force-own-switch|no-force-spawn|scope-nesting|change-during-draw|change-same-primary|change-to-knife-only|change-refused|change-same|mags-spawn|mags-shared|mags-limit|mags-pickup|mags-bot|mags-cleared|mags-vip|mags-wide|mags-hud-ak|mags-hud-shared|mags-hud-wide|packs-spawn|packs-shared|packs-nogun|packs-cleared-melee|packs-cleared-ban|packs-death|packs-old-wire|packs-budget|packs-apply|packs-vip|packs-bots|packs-hud-bought|packs-hud-wide|floors|profile-register|profile-change|profile-same|profile-limit|profile-invalid|profile-malformed|profile-lock-userinfo|profile-lock-apply|profile-now|profile-next-spawn|profile-reconnect|profile-clash|profile-mapchange|profile-gungame|profile-legacy|profile-bot|profile-rounds|profile-notes|attach-equip|attach-drop|attach-report|attach-note|attach-names-bad|attach-refuse|attach-rules|attach-ban|attach-oldclient>\n" );
		return;
	}
	CBasePlayer *pl = Client( 1 );
	if( !pl )
		return;
	const char *stage = CMD_ARGV( 2 );
	Result r;
	r.rules = rules;
	r.stage = stage;
	using namespace tf_loadout_server;
	// P15bv.5: the older stages send wires of any size (over the 10-point budget included) through the userinfo / apply paths: they run with the kick off (the budget stages switch it on)
	CVAR_SET_FLOAT( "tf_dev_loadout_kick", strncmp( stage, "budget-", 7 ) ? 0.0f : 1.0f );

	if( !strcmp( stage, "full" ))
	{
		SetWire( pl, kFull );
		Respawn( pl );
		r.Check( ItemCount( pl ) == 4, UTIL_VarArgs( "carries %d items, not 4", ItemCount( pl )));
		r.Check( ActiveIs( pl, "weapon_ak47" ), "the AK-47 is not in hand" );
		r.Check( Reserve( pl, "weapon_ak47" ) == 90 && MaxCarry( "weapon_ak47" ) > 0, UTIL_VarArgs( "AK-47 reserve %d, not 2 spare magazines raised to the floor (90)", Reserve( pl, "weapon_ak47" )));	// P15cr.2: spare magazines, not the full carry
		r.Check( Reserve( pl, "weapon_glock18" ) == 120 && MaxCarry( "weapon_glock18" ) > 0, UTIL_VarArgs( "Glock 18 reserve %d, not the 9x19 floor (120)", Reserve( pl, "weapon_glock18" )));
		r.Check( Reserve( pl, "weapon_m61" ) == 2 && Reserve( pl, "weapon_flashbang" ) == 2, UTIL_VarArgs( "grenades %d + %d, not 2 + 2", Reserve( pl, "weapon_m61" ), Reserve( pl, "weapon_flashbang" )));
		r.Check( !Has( pl, "weapon_hkusp" ), "the HK USP default was given to a human" );
		r.Check( KnifeCount( pl ) == 1, UTIL_VarArgs( "%d knives carried, not 1", KnifeCount( pl )));
	}
	else if( !strcmp( stage, "serbu" ))	// P15ca.9: the Serbu Super-Shorty, a 5-point secondary shotgun on the shared 12-gauge pool (SP and MP rules)
	{
		r.Check( MaxCarry( "weapon_serbu" ) == 64 && MaxCarry( "weapon_m3" ) == 64, "the 12-gauge carry limit is not 64" );
		Fresh( pl, "3,ak47,serbu,knife,,,,," );
		r.Check( Has( pl, "weapon_ak47" ) && Has( pl, "weapon_serbu" ) && !pl->m_tfLoadout.kicked, "the AK-47 + Serbu loadout was not equipped" );
		CBasePlayerWeapon *sw = nullptr;
		for( int t = 0; t < MAX_ITEM_TYPES; t++ )
			for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
				if( FClassnameIs( it->pev, "weapon_serbu" ))
					sw = (CBasePlayerWeapon *)it->GetWeaponPtr();
		r.Check( sw && sw->m_pWeaponContext && sw->m_pWeaponContext->m_iClip == SERBU_MAX_CLIP, "the Serbu does not hold 3 shells at spawn" );
		r.Check( Reserve( pl, "weapon_serbu" ) == 56, UTIL_VarArgs( "12-gauge reserve %d, not the 12-gauge floor (56)", Reserve( pl, "weapon_serbu" )));	// P15cr.2
		Fresh( pl, "3,m3,serbu,knife,,,,," );	// 4 + 5 = 9 points; one pool: 3 tubes of 8 + 5 tubes of 3 = 56
		r.Check( Has( pl, "weapon_m3" ) && Has( pl, "weapon_serbu" ) && Reserve( pl, "weapon_m3" ) == 56 && Reserve( pl, "weapon_serbu" ) == 56, UTIL_VarArgs( "M3 + Serbu pool %d / %d, not one pool of 56", Reserve( pl, "weapon_m3" ), Reserve( pl, "weapon_serbu" )));
		Fresh( pl, "3,serbu,,knife,,,,," );	// the wrong slot: refused
		r.Check( !Has( pl, "weapon_serbu" ), "the Serbu was accepted in the Primary slot" );
		Fresh( pl, "3,m3,serbu,knife,,,,," );
		r.Check( tf_loadout_choice::Validate( TestParsed( pl )).kind == tf_loadout_choice::ValidityKind::Valid && tf_loadout_choice::Validate( TestParsed( pl )).cost == 9, "M3 (4) + Serbu (5) is not valid at 9 points" );
		Fresh( pl, "3,ak47,serbu,knife,m61,,,1," );	// 5 + 5 + 2 = 12 points: refused by the budget
		r.Check( tf_loadout_choice::Validate( TestParsed( pl )).kind == tf_loadout_choice::ValidityKind::OverBudget, "AK-47 + Serbu + M61 (12 points) was not over the budget" );
		Fresh( pl, "3,m3,serbu,knife,,,,," );
		ALERT( at_console, "TFLOADOUT serbu-test stage=serbu pass=%d\n", r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "ninemm-shared" ))	// P15bw.1: every 9 mm weapon shares one pool, capped at 90 (human 2026-12-16)
	{
		r.Check( MaxCarry( "weapon_glock18" ) == 90 && MaxCarry( "weapon_mp5navy" ) == 90 && MaxCarry( "weapon_tmp" ) == 90, "the 9 mm carry limit is not 90" );
		SetWire( pl, "1,mp5navy,glock18,,," );
		Respawn( pl );
		r.Check( Has( pl, "weapon_mp5navy" ) && Has( pl, "weapon_glock18" ), "the MP5 or the Glock 18 was not given" );
		r.Check( Reserve( pl, "weapon_mp5navy" ) == 190 && Reserve( pl, "weapon_glock18" ) == 190, UTIL_VarArgs( "9 mm pool %d / %d, not one pool of 190 (P15cr.2: 3 x 30 + 5 x 20)", Reserve( pl, "weapon_mp5navy" ), Reserve( pl, "weapon_glock18" )));
		SetWire( pl, "1,,tmp,,," );
		Respawn( pl );
		r.Check( Has( pl, "weapon_tmp" ) && Reserve( pl, "weapon_tmp" ) == 120, UTIL_VarArgs( "TMP reserve %d, not 120", Reserve( pl, "weapon_tmp" )));
	}
	else if( !strcmp( stage, "beretta" ))	// P15ca.8: the Beretta M9 (class weapon_elite, token elite, 2 points) from the loadout, on the shared 9 mm pool
	{
		Fresh( pl, "3,ak47,elite,knife,,,,," );
		r.Check( Has( pl, "weapon_ak47" ) && Has( pl, "weapon_elite" ) && !Has( pl, "weapon_hkusp" ), "the AK-47 + Beretta M9 loadout was not equipped" );
		r.Check( Reserve( pl, "weapon_elite" ) == 120 && MaxCarry( "weapon_elite" ) == 90, UTIL_VarArgs( "Beretta M9 9 mm reserve %d, not the 9x19 floor (120)", Reserve( pl, "weapon_elite" )));	// P15cr.2
		Fresh( pl, "3,mp5navy,elite,knife,,,,," );
		r.Check( Has( pl, "weapon_mp5navy" ) && Has( pl, "weapon_elite" ) && Reserve( pl, "weapon_mp5navy" ) == 165 && Reserve( pl, "weapon_elite" ) == 165, UTIL_VarArgs( "9 mm pool %d / %d, not one pool of 165 (3 x 30 + 5 x 15)", Reserve( pl, "weapon_mp5navy" ), Reserve( pl, "weapon_elite" )));
		SetWire( pl, "3,elite,,knife,,,,," );	// a wrong slot: the Beretta M9 is a Secondary
		r.Check( TestParsed( pl ).rejectCount == 1, UTIL_VarArgs( "elite in Primary: %d rejects, not 1", TestParsed( pl ).rejectCount ));
		Fresh( pl, "3,awp,elite,knife,m61,,,1," );	// 6 + 2 + 2 = 10
		r.Check( tf_loadout_choice::Validate( TestParsed( pl )).kind == tf_loadout_choice::ValidityKind::Valid && Has( pl, "weapon_elite" ) && Has( pl, "weapon_m61" ), "AWP (6) + Beretta M9 (2) + M61 x 1 (2) = 10 points was not accepted" );
		SetWire( pl, "3,awp,elite,knife,m61,,,2," );	// 12 points
		r.Check( tf_loadout_choice::Validate( TestParsed( pl )).kind != tf_loadout_choice::ValidityKind::Valid, "AWP + Beretta M9 + M61 x 2 = 12 points was accepted" );
		Fresh( pl, "3,ak47,hkusp,knife,,,,," );
	}
	else if( !strcmp( stage, "p228" ))	// P15ca.13: the SIG P228 (class weapon_p228, token p228, 2 points) from the loadout, on its own .357 SIG pool (52)
	{
		Fresh( pl, "3,ak47,p228,knife,,,,," );
		r.Check( Has( pl, "weapon_ak47" ) && Has( pl, "weapon_p228" ) && !Has( pl, "weapon_hkusp" ), "the AK-47 + P228 loadout was not equipped" );
		r.Check( Reserve( pl, "weapon_p228" ) == 65 && MaxCarry( "weapon_p228" ) == 52, UTIL_VarArgs( "P228 .357 SIG reserve %d, not 5 spare magazines of 13 (65, above the type's 52: P15cr.2)", Reserve( pl, "weapon_p228" )));
		SetWire( pl, "3,p228,,knife,,,,," );	// a wrong slot: the P228 is a Secondary
		r.Check( TestParsed( pl ).rejectCount == 1, UTIL_VarArgs( "p228 in Primary: %d rejects, not 1", TestParsed( pl ).rejectCount ));
		Fresh( pl, "3,awp,p228,knife,m61,,,1," );	// 6 + 2 + 2 = 10
		r.Check( tf_loadout_choice::Validate( TestParsed( pl )).kind == tf_loadout_choice::ValidityKind::Valid && Has( pl, "weapon_p228" ) && Has( pl, "weapon_m61" ), "AWP (6) + P228 (2) + M61 x 1 (2) = 10 points was not accepted" );
		SetWire( pl, "3,awp,p228,knife,m61,,,2," );	// 12 points
		r.Check( tf_loadout_choice::Validate( TestParsed( pl )).kind != tf_loadout_choice::ValidityKind::Valid, "AWP + P228 + M61 x 2 = 12 points was accepted" );
		Fresh( pl, "3,ak47,hkusp,knife,,,,," );
	}
	else if( !strcmp( stage, "partial" ))
	{
		SetWire( pl, "1,ak47,,,,flashbang" );
		Respawn( pl );
		r.Check( ItemCount( pl ) == 2 && Has( pl, "weapon_ak47" ) && Has( pl, "weapon_flashbang" ) && ActiveIs( pl, "weapon_ak47" ), UTIL_VarArgs( "carries %d items (want ak47 + flashbang, ak47 in hand)", ItemCount( pl )));
		r.Check( !Has( pl, "weapon_hkusp" ) && !Has( pl, "weapon_glock18" ), "something was given for the empty secondary" );
		r.Check( KnifeCount( pl ) == 1, UTIL_VarArgs( "%d knives carried, not 1", KnifeCount( pl )));
	}
	else if( !strcmp( stage, "empty" ))
	{
		pl->GiveNamedItem( "weapon_m4a1" );
		SetWire( pl, "" );
		Respawn( pl );
		r.Check( ItemCount( pl ) == 0 && KnifeCount( pl ) == 1 && ActiveIs( pl, "weapon_knife" ), UTIL_VarArgs( "carries %d items + %d knives, active=%s (want the knife only, in hand)", ItemCount( pl ), KnifeCount( pl ), pl->m_pActiveItem ? STRING( pl->m_pActiveItem->pev->classname ) : "none" ));
		r.Check( !Has( pl, "weapon_hkusp" ), "the HK USP default was given to a human" );
		int ammoLeft = 0;
		for( int i = 0; i < MAX_AMMO_SLOTS; i++ )
			ammoLeft += pl->m_rgAmmo[i];
		r.Check( ammoLeft == 0, UTIL_VarArgs( "%d rounds of ammo are left", ammoLeft ));
	}
	else if( !strcmp( stage, "strip" ))
	{
		SetWire( pl, "1,ak47,,,," );
		Respawn( pl );
		pl->GiveNamedItem( "weapon_coltpython" );
		pl->GiveNamedItem( "weapon_hkusp" );
		pl->GiveNamedItem( "weapon_m61" );
		const int boxes = CountEntities( "weaponbox" );
		const int held = ItemCount( pl );
		Respawn( pl );
		r.Check( held >= 3, UTIL_VarArgs( "setup carried only %d items", held ));
		r.Check( !Has( pl, "weapon_coltpython" ) && !Has( pl, "weapon_hkusp" ) && !Has( pl, "weapon_m61" ), "a picked-up weapon survived the respawn" );
		r.Check( ItemCount( pl ) == 1 && Has( pl, "weapon_ak47" ) && KnifeCount( pl ) == 1, "the respawn did not leave exactly the loadout and the knife" );
		r.Check( CountEntities( "weaponbox" ) == boxes, UTIL_VarArgs( "weapon boxes %d -> %d: the strip dropped something", boxes, CountEntities( "weaponbox" )));
	}
	else if( !strcmp( stage, "shared" ))
	{
		SetWire( pl, "1,mac10,hkusp,,," );
		Respawn( pl );
		const int acp = MaxCarry( "weapon_mac10" );
		r.Check( ItemCount( pl ) == 2 && acp > 0 && MaxCarry( "weapon_hkusp" ) == acp && Reserve( pl, "weapon_mac10" ) == 150 && Reserve( pl, "weapon_hkusp" ) == 150,
			UTIL_VarArgs( "shared .45 ACP reserve is %d, not 3 x 30 + 5 x 12 = 150 (type max %d)", Reserve( pl, "weapon_mac10" ), acp ));	// P15cr.2
	}
	else if( !strcmp( stage, "pin" ))
	{
		SetWire( pl, "3,,,,m61,,,2," );	// P15bv.4: v3 with the count 2 (a v1 wire now gives 1)
		Respawn( pl );
		pl->SelectItem( "weapon_m61", tf_weapon_switch::How::Instant );	// P15as.3: the knife outranks a grenade at spawn
		CBasePlayerWeapon *w = (CBasePlayerWeapon *)( pl->m_pActiveItem ? pl->m_pActiveItem->GetWeaponPtr() : nullptr );
		CBaseWeaponContext *c = w ? w->m_pWeaponContext.get() : nullptr;
		if( !c || !c->UsesGrenadeAnims())
			r.Fail( "no grenade in hand to pull the pin of" );
		else
		{
			CGrenadeWeaponContext *gc = static_cast<CGrenadeWeaponContext *>( c );
			WeaponNetExtra armed;
			armed.iuser3 = (int)tf_grenade::State::Armed;
			gc->ReadNetExtra( armed );
			const bool pinOut = gc->IsPinOut();
			const int live = TF_LiveGrenadeCount();
			Respawn( pl );
			r.Check( pinOut, "the pin could not be pulled for the test" );
			r.Check( TF_LiveGrenadeCount() == live, UTIL_VarArgs( "live grenades %d -> %d: the strip released a grenade", live, TF_LiveGrenadeCount()));
			r.Check( Reserve( pl, "weapon_m61" ) == 2 && ItemCount( pl ) == 1, "the new M61 is not a fresh full carry" );
		}
	}
	else if( !strcmp( stage, "c4" ) && !tf_teams::CanCarryC4( pl->m_tfTeam ))
	{
		ALERT( at_console, "TFLOADOUTTEST %s c4: skipped (client %d is not a Rebel in bomb defuse: use jointeam 1)\n", rules, pl->entindex());
		return;
	}
	else if( !strcmp( stage, "c4" ))
	{
		Respawn( pl );
		pl->GiveNamedItem( "weapon_c4" );
		if( !Has( pl, "weapon_c4" ))
			r.Fail( "the C4 could not be given (bomb defuse, Rebel team needed)" );
		else
		{
			SetWire( pl, "1,ak47,glock18,,," );
			Equip( pl, "test" );
			r.Check( Has( pl, "weapon_c4" ) && Has( pl, "weapon_ak47" ) && Has( pl, "weapon_glock18" ) && ItemCount( pl ) == 3, UTIL_VarArgs( "carries %d items; the C4 must survive the strip", ItemCount( pl )));
			Respawn( pl );
			r.Check( Has( pl, "weapon_c4" ) && ItemCount( pl ) == 3, "the C4 did not survive a real spawn" );
			SetWire( pl, "" );
			Equip( pl, "test" );
			r.Check( ItemCount( pl ) == 1 && Has( pl, "weapon_c4" ) && KnifeCount( pl ) == 1 && ActiveIs( pl, "weapon_knife" ), "with an empty loadout the knife is in hand and the C4 carried (O2: the knife ranks above the C4)" );
		}
	}
	else if( !strcmp( stage, "reject" ))
	{
		const int rejects = 4;
		SetWire( pl, "1,glock18,ak47,,flashbang,m61" );
		r.Check( TestParsed( pl ).rejectCount == rejects, UTIL_VarArgs( "%d rejects, not %d", TestParsed( pl ).rejectCount, rejects ));
		Respawn( pl );
		r.Check( ItemCount( pl ) == 0 && KnifeCount( pl ) == 1 && ActiveIs( pl, "weapon_knife" ), UTIL_VarArgs( "carries %d items + %d knives: a wrong-slot weapon was given, or the knife is missing", ItemCount( pl ), KnifeCount( pl )));
	}
	else if( !strcmp( stage, "malformed" ))
	{
		char big[96];
		memset( big, 'a', 80 );
		big[80] = 0;
		TestResetLogLimit( pl );
		const int lines = TestRecvLines();
		SetWire( pl, big );
		r.Check( TestParsed( pl ).malformed == tf_loadout_choice::Malformed::TooLong, "80 characters is not reported as too long" );
		r.Check( TestRecvLines() == lines + 1, "malformed value did not log exactly one line" );
		Respawn( pl );
		r.Check( ItemCount( pl ) == 0 && KnifeCount( pl ) == 1 && ActiveIs( pl, "weapon_knife" ), "a malformed loadout gave a weapon, or not the knife only" );
	}
	else if( !strcmp( stage, "spam" ))
	{
		TestResetLogLimit( pl );
		const int lines = TestRecvLines();
		for( int i = 0; i < 100; i++ )
			SetWire( pl, ( i & 1 ) ? "1,ak47,,,," : "1,awp,,,," );
		SetWire( pl, "1,m4a1,,,," );
		const int printed = TestRecvLines() - lines;
		r.Check( printed <= kLogBurst, UTIL_VarArgs( "%d recv lines for 101 changes (limit %d)", printed, kLogBurst ));
		r.Check( TestParsed( pl ).loadout.slot[0] && !strcmp( TestParsed( pl ).loadout.slot[0]->classname, "weapon_m4a1" ), "the last value was not kept" );
	}
	else if( !strcmp( stage, "carry" ))
	{
		// every catalogue row: its ammo resolves, the full carry is positive; the HUD slot matches the catalogue
		for( int i = 0; i < tf_loadout_choice::Count(); i++ )
		{
			const Choice &c = tf_loadout_choice::At( i );
			const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( c.classname );
			if( !e )
			{
				r.Fail( "%s is not in the registry", c.classname );
				continue;
			}
			pl->RemoveAllItems( FALSE );
			pl->GiveNamedItem( c.classname );
			const int hud = CBaseWeaponContext::ItemInfoArray[e->weaponId].iSlot;
			const int want = c.slot == Slot::Primary ? 0 : c.slot == Slot::Secondary ? 1 : c.slot == Slot::Melee ? 2 : 3;
			r.Check( hud == want, UTIL_VarArgs( "%s: HUD slot %d, catalogue slot wants %d", c.classname, hud, want ));
			if( c.slot != Slot::Melee )
				r.Check( MaxCarry( c.classname ) > 0, UTIL_VarArgs( "%s: no ammo type with a carry", c.classname ));
			if( c.slot == Slot::Explosive || c.slot == Slot::Flash )
				r.Check( MaxCarry( c.classname ) == 5, UTIL_VarArgs( "%s: grenade carry is %d, not 5", c.classname, MaxCarry( c.classname )));
		}
		r.Check( MaxCarry( "weapon_mac10" ) == MaxCarry( "weapon_hkusp" ) && MaxCarry( "weapon_mac10" ) > 0, "MAC-10 and USP do not share an ammo type" );
		pl->RemoveAllItems( FALSE );
	}
	else if( !strcmp( stage, "mid-action" ))
	{
		SetWire( pl, kFull );
		Respawn( pl );
		const int boxes = CountEntities( "weaponbox" );
		pl->SelectItem( "weapon_glock18", tf_weapon_switch::How::Holster );	// a holster is running (a pending switch)
		const bool pending = pl->m_pTfPendingItem != nullptr;
		pl->TF_DropKeyDown();	// the drop key is held
		const bool keyDown = pl->m_tfDropKey.down;
		CBasePlayerWeapon *w = (CBasePlayerWeapon *)( pl->m_pActiveItem ? pl->m_pActiveItem->GetWeaponPtr() : nullptr );
		if( w && w->m_pWeaponContext )
			w->m_pWeaponContext->m_fInReload = TRUE;	// mid-reload
		Equip( pl, "test" );
		r.Check( pending && keyDown, "the test could not start a holster and a drop key hold" );
		r.Check( !pl->m_pTfPendingItem && !pl->m_tfDropKey.down, "the pending switch or the drop key hold carried over" );
		r.Check( ItemCount( pl ) == 4 && ActiveIs( pl, "weapon_ak47" ), "the loadout is not exactly given after the interruption" );
		CBasePlayerWeapon *w2 = (CBasePlayerWeapon *)( pl->m_pActiveItem ? pl->m_pActiveItem->GetWeaponPtr() : nullptr );
		r.Check( w2 && w2->m_pWeaponContext && !w2->m_pWeaponContext->m_fInReload, "a reload carried over into the new weapon" );
		r.Check( CountEntities( "weaponbox" ) == boxes, "something was dropped" );
	}
	else if( !strcmp( stage, "map-equip" ))
	{
		// NQ-1: a map's game_player_equip, then the loadout; the loadout wins a shared slot, an empty slot keeps the map item
		CBaseEntity *eq = CreateEntityByName( "game_player_equip" );
		edict_t *ed = eq ? eq->edict() : nullptr;
		if( FNullEnt( ed ))
			r.Fail( "no game_player_equip entity" );
		else
		{
			char cn[] = "game_player_equip", k1[] = "weapon_m4a1", k2[] = "weapon_hkusp", one[] = "1";
			KeyValueData kv1 = { cn, k1, one, 0 };
			KeyValueData kv2 = { cn, k2, one, 0 };
			DispatchKeyValue( ed, &kv1 );
			DispatchKeyValue( ed, &kv2 );
			DispatchSpawn( ed );
			SetWire( pl, "1,ak47,,,," );
			Respawn( pl );
			r.Check( Has( pl, "weapon_ak47" ) && !Has( pl, "weapon_m4a1" ), "the loadout primary did not replace the map's primary" );
			r.Check( Has( pl, "weapon_hkusp" ) && ItemCount( pl ) == 2, UTIL_VarArgs( "the empty secondary slot did not keep the map's item (%d items)", ItemCount( pl )));
			SetWire( pl, "1,ak47,glock18,,," );
			Respawn( pl );
			r.Check( Has( pl, "weapon_glock18" ) && !Has( pl, "weapon_hkusp" ) && ItemCount( pl ) == 2, "the loadout secondary did not replace the map's secondary" );
			UTIL_Remove( CBaseEntity::Instance( ed ));
		}
	}
	else if( !strcmp( stage, "spectator" ))
	{
		// a dead player is not equipped until he spawns: a changed loadout alone gives nothing
		SetWire( pl, "1,ak47,,,," );
		Respawn( pl );
		pl->pev->health = 0;
		pl->pev->deadflag = DEAD_DEAD;
		const int before = ItemCount( pl );
		const int lines = TestEquipLines();
		SetWire( pl, "1,awp,,,," );
		r.Check( ItemCount( pl ) == before && TestEquipLines() == lines, "a loadout change equipped a dead player" );
		Respawn( pl );
		r.Check( Has( pl, "weapon_awp" ) && !Has( pl, "weapon_ak47" ) && TestEquipLines() == lines + 1, "the spawn did not equip the new loadout" );
	}
	else if( !strcmp( stage, "restore" ))
	{
		// a level change / loaded save restores the player: no strip, no re-equip, no spawn point until the next spawn
		SetWire( pl, kFull );
		Respawn( pl );
		pl->GiveNamedItem( "weapon_m4a1" );
		const int lines = TestEquipLines();
		const int items = ItemCount( pl );
		r.Check( pl->m_fTfHasSpawnPoint, "no spawn point after a spawn" );
		OnRestore( pl );
		r.Check( !pl->m_fTfHasSpawnPoint && ItemCount( pl ) == items && TestEquipLines() == lines, "a restore changed what the player carries" );
	}
	else if( !strcmp( stage, "bot" ))
	{
		CBasePlayer *bot = FirstBot();
		if( !bot )
			r.Fail( "no bot in the game (add one with the bot command)" );
		else
		{
			const int lines = TestEquipLines();
			bot->Spawn();
			r.Check( TestEquipLines() == lines, "a bot got a TFLOADOUT equip" );
			r.Check( Has( bot, "weapon_hkusp" ), "a bot lost today's default weapon" );
			r.Check( KnifeCount( bot ) == 1, UTIL_VarArgs( "a bot carries %d knives, not 1 (Q14)", KnifeCount( bot )));
		}
	}
	else if( !strcmp( stage, "own" ))
	{
		// what the client itself sent (his own profile file): he carries exactly that, with a full carry
		const Parsed &pp = TestParsed( pl );
		int want = 0;
		char list[256];
		ItemList( pl, list, sizeof( list ));
		for( int s2 = 0; s2 < kSlotCount; s2++ )
			if( pp.loadout.slot[s2] )
			{
				if( s2 != (int)Slot::Melee )
					want++;
				r.Check( Has( pl, pp.loadout.slot[s2]->classname ), UTIL_VarArgs( "%s is not carried", pp.loadout.slot[s2]->classname ));
				if( tf_magazines::Find( pp.loadout.slot[s2]->classname ))	// P15cr.2: a gun brings its spare magazines (summed per ammo type); a grenade keeps its count
					r.Check( Reserve( pl, pp.loadout.slot[s2]->classname ) == SparePool( pl, pp.loadout.slot[s2]->classname ), UTIL_VarArgs( "%s: reserve is not the spare magazines", pp.loadout.slot[s2]->classname ));
				else
					r.Check( Reserve( pl, pp.loadout.slot[s2]->classname ) == MaxCarry( pp.loadout.slot[s2]->classname ), UTIL_VarArgs( "%s: reserve is not the full carry", pp.loadout.slot[s2]->classname ));
			}
		ALERT( at_console, "TFLOADOUTTEST %s own: player=%d items=%s sent=%d weapons\n", rules, pl->entindex(), list, want );
		r.Check( ItemCount( pl ) == want && KnifeCount( pl ) == 1, UTIL_VarArgs( "carries %d items + %d knives, the client sent %d weapons + the knife", ItemCount( pl ), KnifeCount( pl ), want ));
	}
	else if( !strcmp( stage, "round-setup" ))
	{
		// the human has a pick-up and spent ammo; the host then restarts the round (tf_dev_round_restart) and runs round-report
		SetWire( pl, "1,,glock18,,m61,flashbang" );
		Equip( pl, "test" );
		pl->GiveNamedItem( "weapon_m4a1" );
		const int glockAmmo = pl->GetAmmoIndex( CBaseWeaponContext::ItemInfoArray[tf_weapon_registry::FindByClassname( "weapon_glock18" )->weaponId].pszAmmo1 );
		pl->m_rgAmmo[glockAmmo] = 3;
		pl->m_rgAmmo[CBasePlayer::GetAmmoIndex( "m61" )] = 1;
		g_boxesBefore = CountEntities( "weaponbox" );
		g_equipBefore = TestEquipLines();
		r.Check( Has( pl, "weapon_m4a1" ) && ItemCount( pl ) - ( Has( pl, "weapon_c4" ) ? 1 : 0 ) == 4, UTIL_VarArgs( "setup: %d items, the M4A1 %s", ItemCount( pl ), Has( pl, "weapon_m4a1" ) ? "carried" : "missing" ));
	}
	else if( !strcmp( stage, "round-report" ))
	{
		char list[256];
		ItemList( pl, list, sizeof( list ));
		ALERT( at_console, "TFLOADOUTTEST %s round-report: player=%d alive=%d items=%s boxes=%d (before %d) equip-lines=%d (before %d)\n", rules, pl->entindex(), pl->IsAlive() ? 1 : 0, list,
			CountEntities( "weaponbox" ), g_boxesBefore, TestEquipLines(), g_equipBefore );
		r.Check( TestEquipLines() > g_equipBefore, "no TFLOADOUT equip happened since the setup" );
		r.Check( !Has( pl, "weapon_m4a1" ), "the picked-up M4A1 survived the round start" );
		r.Check( Has( pl, "weapon_glock18" ) && Has( pl, "weapon_m61" ) && Has( pl, "weapon_flashbang" ), "the loadout is not complete" );
		r.Check( Reserve( pl, "weapon_glock18" ) == 120, UTIL_VarArgs( "Glock reserve %d, not the 9x19 floor (120)", Reserve( pl, "weapon_glock18" )));	// P15cr.2
		r.Check( Reserve( pl, "weapon_m61" ) == 1 && Reserve( pl, "weapon_flashbang" ) == 1, UTIL_VarArgs( "the grenades are M61 %d flashbang %d, not back to 1 + 1 (the counts of the v1 setup wire, P15bv.4)", Reserve( pl, "weapon_m61" ), Reserve( pl, "weapon_flashbang" )));	// P15cr.3: was 2 + 2 before P15bv.4 gave a human exactly his loadout count
		r.Check( CountEntities( "weaponbox" ) <= g_boxesBefore, "a weapon box appeared (the strip dropped something)" );
		r.Check( KnifeCount( pl ) == 1, UTIL_VarArgs( "%d knives carried after the round start, not 1", KnifeCount( pl )));
	}
	else if( !strcmp( stage, "round-c4" ))
	{
		int c4s = 0;
		char holder[96] = "";
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !p || !p->IsPlayer())
				continue;
			int n = 0;
			for( int t = 0; t < MAX_ITEM_TYPES; t++ )
				for( CBasePlayerItem *it = p->m_rgpPlayerItems[t]; it; it = it->m_pNext )
					if( it->TF_IsBomb())
						n++;
			c4s += n;
			if( n )
			{
				char list[256];
				ItemList( p, list, sizeof( list ));
				ALERT( at_console, "TFLOADOUTTEST %s round-c4: carrier=%d bot=%d items=%s active=%s\n", rules, p->entindex(), IsBot( p ) ? 1 : 0, list, p->m_pActiveItem ? STRING( p->m_pActiveItem->pev->classname ) : "none" );
			}
		}
		r.Check( c4s == 1, UTIL_VarArgs( "%d C4 carried in total, not 1", c4s ));
	}
	else if( !strcmp( stage, "round-bot-setup" ))
	{
		CBasePlayer *bot = FirstBot();
		if( !bot )
			r.Fail( "no bot in the game" );
		else
		{
			ItemList( bot, g_botItems, sizeof( g_botItems ));
			g_equipBefore = TestEquipLines();
			ALERT( at_console, "TFLOADOUTTEST %s round-bot-setup: bot=%d items=%s humans=%d\n", rules, bot->entindex(), g_botItems, HumanCount());
		}
	}
	else if( !strcmp( stage, "round-bot-report" ))
	{
		CBasePlayer *bot = FirstBot();
		if( !bot )
			r.Fail( "no bot in the game" );
		else
		{
			char list[256];
			ItemList( bot, list, sizeof( list ));
			ALERT( at_console, "TFLOADOUTTEST %s round-bot-report: bot=%d items=%s (before %s) equip-lines=%d (before %d) humans=%d\n", rules, bot->entindex(), list, g_botItems, TestEquipLines(), g_equipBefore, HumanCount());
			r.Check( TestEquipLines() - g_equipBefore <= HumanCount(), "more TFLOADOUT equip lines than humans: a bot was equipped by the loadout" );
			r.Check( KnifeCount( bot ) == 1, UTIL_VarArgs( "the bot carries %d knives after the round start, not 1", KnifeCount( bot )));
		}
	}

	// ---- P15aq.3: the B change (the server's rule, SP and MP) ----
	else if( !strcmp( stage, "change" ))
	{
		Fresh( pl, "1,ak47,,,," );
		pl->GiveNamedItem( "weapon_coltpython" );
		pl->GiveNamedItem( "weapon_hkusp" );
		pl->GiveNamedItem( "weapon_m61" );
		const int boxes = CountEntities( "weaponbox" );
		const int lines = TestEquipLines();
		r.Check( ItemCount( pl ) >= 3, "setup: no picked-up weapons carried" );
		CheckOpen( r, pl, "after the spawn" );
		tf_loadout_choice::Verdict v = tf_loadout_choice::Verdict::TooFar;
		r.Check( Do( pl, "3,awp,glock18,,m61,flashbang,,2,2", &v ) == ApplyResult::Applied && v == tf_loadout_choice::Verdict::Allowed, "apply was not accepted right after the spawn" );
		r.Check( ItemCount( pl ) == 4 && Has( pl, "weapon_awp" ) && Has( pl, "weapon_glock18" ) && Has( pl, "weapon_m61" ) && Has( pl, "weapon_flashbang" ), UTIL_VarArgs( "carries %d items, not the 4 of loadout 2", ItemCount( pl )));
		r.Check( !Has( pl, "weapon_ak47" ) && !Has( pl, "weapon_coltpython" ) && !Has( pl, "weapon_hkusp" ), "an old or picked-up weapon survived" );
		r.Check( ActiveIs( pl, "weapon_awp" ), "the primary is not in hand" );
		r.Check( CountEntities( "weaponbox" ) == boxes, UTIL_VarArgs( "weapon boxes %d -> %d: the change dropped something", boxes, CountEntities( "weaponbox" )));
		r.Check( TestEquipLines() == lines + 1, "not exactly one TFLOADOUT equip" );
		r.Check( Reserve( pl, "weapon_awp" ) == 20 && Reserve( pl, "weapon_glock18" ) == 120 && Reserve( pl, "weapon_m61" ) == 2, "not the spare rounds (AWP 20, Glock 120) and 2 grenades" );	// P15cr.2
		CheckOpen( r, pl, "after the change" );
		r.Check( pl->m_fTfHasSpawnPoint, "the change cleared the spawn point" );
	}
	else if( !strcmp( stage, "spawn" ))
	{
		// a plain respawn with what the client sent (the evidence runs use it between two scenarios)
		pl->pev->button = 0;
		pl->m_afButtonPressed = 0;
		Respawn( pl );
		pl->m_flTfLastApply = -1000.0f;
		ALERT( at_console, "TFLOADOUTTEST %s spawn: verdict=%s\n", rules, tf_loadout_choice::VerdictName( tf_loadout_server::CurrentVerdict( pl )));
	}
	else if( !strcmp( stage, "change-empty" ))
	{
		Fresh( pl, kFull );
		r.Check( Do( pl, "1,,,,,", nullptr ) == ApplyResult::Applied, "apply was not accepted" );
		r.Check( ItemCount( pl ) == 0 && KnifeCount( pl ) == 1 && ActiveIs( pl, "weapon_knife" ), UTIL_VarArgs( "carries %d items + %d knives after a change to an empty loadout (want the knife only, in hand)", ItemCount( pl ), KnifeCount( pl )));
		int ammoLeft = 0;
		for( int i = 0; i < MAX_AMMO_SLOTS; i++ )
			ammoLeft += pl->m_rgAmmo[i];
		r.Check( ammoLeft == 0, UTIL_VarArgs( "%d rounds of ammo are left", ammoLeft ));
	}
	else if( !strcmp( stage, "refuse-shot" ))
	{
		Fresh( pl, "1,ak47,glock18,,," );
		CheckOpen( r, pl, "before the shot" );
		const int clip = Ctx( pl ) ? Ctx( pl )->m_iClip : -1;
		Press( pl, IN_ATTACK );
		CheckLocked( r, pl, "after an attack press" );
		ALERT( at_console, "TFLOADOUTTEST %s refuse-shot: clip %d -> %d\n", rules, clip, Ctx( pl ) ? Ctx( pl )->m_iClip : -1 );
	}
	else if( !strcmp( stage, "used-dryfire" ))
	{
		Fresh( pl, "1,ak47,glock18,,," );
		if( Ctx( pl ))
			Ctx( pl )->m_iClip = 0;
		Press( pl, IN_ATTACK );
		CheckLocked( r, pl, "a dry-fire click" );
	}
	else if( !strcmp( stage, "used-reload" ))
	{
		Fresh( pl, "1,ak47,glock18,,," );
		Press( pl, IN_RELOAD );	// a full magazine: the reload is refused, the press still counts
		CheckLocked( r, pl, "R with a full magazine" );
		Fresh( pl, "1,ak47,glock18,,," );
		CheckOpen( r, pl, "a new life" );
		if( Ctx( pl ))
			Ctx( pl )->m_iClip -= 5;
		Press( pl, IN_RELOAD );
		CheckLocked( r, pl, "R with a partial magazine" );
		pl->SelectItem( "weapon_glock18", tf_weapon_switch::How::Instant );	// the reload is cancelled by a weapon switch; the lock stays
		CheckLocked( r, pl, "R then a weapon switch" );
	}
	else if( !strcmp( stage, "used-scope" ))
	{
		Fresh( pl, "1,awp,glock18,,," );
		Press( pl, IN_ATTACK2 );
		CheckLocked( r, pl, "a scope press" );
		Press( pl, IN_ATTACK2 );	// zoom out
		CheckLocked( r, pl, "scoping in and out" );
	}
	else if( !strcmp( stage, "used-firemode" ))
	{
		Fresh( pl, "1,famasg2,glock18,,," );
		Press( pl, IN_ALT1 );
		CheckLocked( r, pl, "the fire-mode key" );
	}
	else if( !strcmp( stage, "used-pin" ))
	{
		Fresh( pl, "1,,,,m61,flashbang" );
		pl->SelectItem( "weapon_m61", tf_weapon_switch::How::Instant );	// P15as.3: the knife outranks a grenade at spawn
		CBaseWeaponContext *c = Ctx( pl );
		r.Check( c && c->UsesGrenadeAnims(), "no grenade in hand" );
		Press( pl, IN_ATTACK );	// the pin is pulled (the button stays down in the game; the latch needs only the press)
		CheckLocked( r, pl, "a pulled pin" );
		pl->SelectItem( "weapon_flashbang", tf_weapon_switch::How::Instant );	// the pin goes back in
		CheckLocked( r, pl, "a pin pulled then put back by a holster" );
	}
	else if( !strcmp( stage, "used-throw-setup" ))
	{
		Fresh( pl, "1,,,,m61," );
		pl->SelectItem( "weapon_m61", tf_weapon_switch::How::Instant );	// P15as.3: the knife outranks a grenade at spawn
		pl->m_iTfDevForceButtons |= IN_ATTACK;	// Fire held 1.7 s: the pin is pulled, then thrown at the release (as the grenade tests do)
		pl->m_flTfDevForceUntil = gpGlobals->time + 1.7f;
		ALERT( at_console, "TFLOADOUTTEST %s used-throw-setup: fire held until %.2f (run used-throw-report 3 s later)\n", rules, pl->m_flTfDevForceUntil );
		return;
	}
	else if( !strcmp( stage, "used-throw-report" ))
	{
		r.Check( Reserve( pl, "weapon_m61" ) < 2, UTIL_VarArgs( "the grenade was not thrown (reserve %d)", Reserve( pl, "weapon_m61" )));
		CheckLocked( r, pl, "a throw" );
	}
	else if( !strcmp( stage, "used-c4" ))
	{
		Fresh( pl, "1,ak47,glock18,,," );
		pl->GiveNamedItem( "weapon_c4" );
		if( !Has( pl, "weapon_c4" ))
		{
			ALERT( at_console, "TFLOADOUTTEST %s used-c4: skipped (client %d cannot carry the C4: bomb defuse, Rebel team)\n", rules, pl->entindex());
			return;
		}
		pl->SelectItem( "weapon_c4", tf_weapon_switch::How::Instant );
		r.Check( ActiveIs( pl, "weapon_c4" ), "the C4 is not in hand" );
		Press( pl, IN_ATTACK );	// a plant attempt (anywhere: the press counts)
		CheckLocked( r, pl, "a C4 plant attempt" );
	}
	else if( !strcmp( stage, "free-switch" ))
	{
		Fresh( pl, "1,ak47,glock18,,m61," );
		pl->SelectItem( "weapon_glock18", tf_weapon_switch::How::Holster );
		pl->SelectItem( "weapon_ak47", tf_weapon_switch::How::Instant );
		pl->SelectLastItem();
		pl->SelectItem( "weapon_m61", tf_weapon_switch::How::Instant );
		pl->SelectItem( "weapon_ak47", tf_weapon_switch::How::Instant );
		CheckOpen( r, pl, "weapon switches" );
		Press( pl, 0 );
		CheckOpen( r, pl, "a frame with no button" );
	}
	else if( !strcmp( stage, "free-move" ))
	{
		Fresh( pl, "1,ak47,glock18,,," );
		Press( pl, IN_FORWARD | IN_MOVELEFT );
		Press( pl, IN_JUMP );
		Press( pl, IN_DUCK );
		Press( pl, IN_RUN | IN_LEFT | IN_RIGHT | IN_BACK | IN_MOVERIGHT );
		pl->pev->v_angle.y += 90.0f;	// turning
		Press( pl, 0 );
		const float h = pl->pev->health;
		pl->TakeDamage( pl->pev, pl->pev, 5.0f, DMG_GENERIC );
		CheckOpen( r, pl, "moving, jumping, crouching, turning and damage" );
		ALERT( at_console, "TFLOADOUTTEST %s free-move: health %.0f -> %.0f\n", rules, h, pl->pev->health );
	}
	else if( !strcmp( stage, "free-use" ))
	{
		Fresh( pl, "1,ak47,glock18,,," );
		Press( pl, IN_USE );
		CheckOpen( r, pl, "the use key" );
	}
	else if( !strcmp( stage, "free-drop" ))
	{
		Fresh( pl, "1,ak47,glock18,,," );
		pl->DropPlayerItem( (char *)"weapon_glock18" );	// the G key
		CheckOpen( r, pl, "dropping a weapon" );
	}
	else if( !strcmp( stage, "held-at-spawn" ))
	{
		// multiplayer respawns on an attack press: the same press must not lock the new life
		pl->pev->button = IN_ATTACK;
		pl->m_afButtonPressed = IN_ATTACK;
		SetWire( pl, "1,ak47,glock18,,," );
		Respawn( pl );
		pl->ItemPostFrame();	// the same frame, the press still "newly pressed"
		CheckOpen( r, pl, "the press that respawned the player" );
		pl->m_afButtonPressed = 0;
		pl->ItemPostFrame();	// held through the next frames
		CheckOpen( r, pl, "attack held after the respawn" );
		pl->pev->button = 0;
		pl->m_flTfSpawnTime -= 0.5f;	// a later frame
		Press( pl, IN_ATTACK );	// released, then pressed again: a real action
		CheckLocked( r, pl, "a new attack press after the respawn" );
	}
	else if( !strcmp( stage, "refuse-far" ))
	{
		Fresh( pl, "1,ak47,glock18,,," );
		const Vector sp = pl->m_vecTfSpawnPoint;
		PlaceAt( pl, sp + Vector( 394.0f, 0, 0 ));
		r.Check( CurrentVerdict( pl ) == Verdict::TooFar, UTIL_VarArgs( "394 u: verdict %s", VerdictName( CurrentVerdict( pl ))));
		char before[256], after[256];
		ItemList( pl, before, sizeof( before ));
		Verdict v = Verdict::Allowed;
		r.Check( Do( pl, kOther, &v ) == ApplyResult::Refused && v == Verdict::TooFar, "apply at 394 u was not refused as too-far" );
		ItemList( pl, after, sizeof( after ));
		r.Check( !strcmp( before, after ), "the weapons changed" );
		PlaceAt( pl, sp + Vector( 0, 0, 394.0f ));
		r.Check( CurrentVerdict( pl ) == Verdict::TooFar, "394 u straight up (a lift): not too-far" );
		PlaceAt( pl, sp + Vector( 300.0f, 0, 300.0f ));
		r.Check( CurrentVerdict( pl ) == Verdict::TooFar, "300 u + 300 u (424 u straight line): not too-far" );
		PlaceAt( pl, sp + Vector( 200.0f, 0, 200.0f ));
		r.Check( CurrentVerdict( pl ) == Verdict::Allowed, "200 u + 200 u (283 u): not allowed" );
		PlaceAt( pl, sp );
		CheckOpen( r, pl, "back at the spawn point" );
	}
	else if( !strcmp( stage, "edge" ))
	{
		Fresh( pl, "1,ak47,glock18,,," );
		const Vector sp = pl->m_vecTfSpawnPoint;
		PlaceAt( pl, sp + Vector( kChangeRadius - 0.1f, 0, 0 ));
		r.Check( CurrentVerdict( pl ) == Verdict::Allowed, "393.6 u is not allowed" );
		PlaceAt( pl, sp + Vector( kChangeRadius + 0.5f, 0, 0 ));
		r.Check( CurrentVerdict( pl ) == Verdict::TooFar, "394.2 u is not too-far" );
		r.Check( Do( pl, "1,awp,,,,", nullptr ) == ApplyResult::Refused, "apply just above 10 m was not refused" );
		PlaceAt( pl, sp + Vector( kChangeRadius - 0.1f, 0, 0 ));
		r.Check( Do( pl, "1,awp,,,,", nullptr ) == ApplyResult::Applied && Has( pl, "weapon_awp" ) && ItemCount( pl ) == 1, "apply just inside 10 m was not accepted" );
	}
	else if( !strcmp( stage, "twice" ))
	{
		Fresh( pl, "1,ak47,glock18,,," );
		const int boxes = CountEntities( "weaponbox" );
		const int lines = TestEquipLines();
		pl->m_flTfLastApply = -1000.0f;
		const ApplyResult a1 = Apply( pl, "1,awp,,,m61,", nullptr );
		const ApplyResult a2 = Apply( pl, "1,awp,,,m61,", nullptr );	// the same frame: inside the cooldown
		const ApplyResult a3 = Apply( pl, "1,m4a1,,,,", nullptr );
		r.Check( a1 == ApplyResult::Applied && a2 == ApplyResult::Ignored && a3 == ApplyResult::Ignored, "a double confirm was not one change" );
		r.Check( ItemCount( pl ) == 2 && Has( pl, "weapon_awp" ) && Has( pl, "weapon_m61" ), UTIL_VarArgs( "carries %d items, not awp + m61", ItemCount( pl )));
		r.Check( TestEquipLines() == lines + 1 && CountEntities( "weaponbox" ) == boxes, "more than one equip, or a weapon box" );
	}
	else if( !strcmp( stage, "same" ))
	{
		Fresh( pl, "1,ak47,glock18,,," );
		const int lines = TestEquipLines();
		r.Check( Do( pl, "1,ak47,glock18,,,", nullptr ) == ApplyResult::Applied, "the loadout in use again was refused" );
		r.Check( TestEquipLines() == lines, "the loadout in use again was stripped and given again" );
		CheckOpen( r, pl, "choosing the loadout in use" );
	}
	else if( !strcmp( stage, "again" ))
	{
		Fresh( pl, "1,ak47,glock18,,," );
		const Vector sp = pl->m_vecTfSpawnPoint;
		r.Check( Do( pl, "1,awp,,,,", nullptr ) == ApplyResult::Applied && Has( pl, "weapon_awp" ), "the first change failed" );
		r.Check( Do( pl, "1,m4a1,hkusp,,,flashbang", nullptr ) == ApplyResult::Applied && Has( pl, "weapon_m4a1" ) && Has( pl, "weapon_hkusp" ) && Has( pl, "weapon_flashbang" ) && !Has( pl, "weapon_awp" ) && ItemCount( pl ) == 3, "the second change failed" );
		r.Check(( pl->m_vecTfSpawnPoint - sp ).Length() == 0.0f && !pl->m_fTfWeaponUsed, "a change moved the spawn point or set the weapon-used latch" );
		Press( pl, IN_ATTACK );
		r.Check( Do( pl, "1,ak47,,,,", nullptr ) == ApplyResult::Refused, "a change after a shot was accepted" );
	}
	else if( !strcmp( stage, "respawn" ))
	{
		Fresh( pl, "1,ak47,glock18,,," );
		Press( pl, IN_ATTACK );
		SetWire( pl, "1,awp,hkusp,,," );	// the menu sets _tfl, then asks
		r.Check( Do( pl, "1,awp,hkusp,,,", nullptr ) == ApplyResult::Refused && Has( pl, "weapon_ak47" ), "setup: the change was not refused after a shot" );
		const Vector farPos = pl->m_vecTfSpawnPoint + Vector( 600.0f, 0, 0 );
		PlaceAt( pl, farPos );
		Respawn( pl );
		CheckOpen( r, pl, "after the respawn" );
		r.Check( Has( pl, "weapon_awp" ) && Has( pl, "weapon_hkusp" ) && ItemCount( pl ) == 2, "the respawn did not give the chosen loadout" );
		r.Check(( pl->GetAbsOrigin() - pl->m_vecTfSpawnPoint ).Length() < 1.0f, "the spawn point is not the new spawn position" );
	}
	else if( !strcmp( stage, "levelchange" ))
	{
		Fresh( pl, "1,ak47,glock18,,," );
		OnRestore( pl );
		r.Check( CurrentVerdict( pl ) == Verdict::NoSpawnPoint, UTIL_VarArgs( "after a restore the verdict is %s", VerdictName( CurrentVerdict( pl ))));
		r.Check( Do( pl, kOther, nullptr ) == ApplyResult::Refused && Has( pl, "weapon_ak47" ), "a change without a spawn point was accepted" );
		Respawn( pl );
		CheckOpen( r, pl, "after the next spawn" );
	}
	else if( !strcmp( stage, "not-playing" ))
	{
		Fresh( pl, "1,ak47,glock18,,," );
		pl->pev->flags |= FL_SPECTATOR;
		r.Check( CurrentVerdict( pl ) == Verdict::NotPlaying, "a spectator is not 'not playing'" );
		pl->pev->flags &= ~FL_SPECTATOR;
		pl->pev->health = 0;
		pl->pev->deadflag = DEAD_DEAD;
		r.Check( CurrentVerdict( pl ) == Verdict::NotPlaying, "a dead player is not 'not playing'" );
		const int items = ItemCount( pl );
		r.Check( Do( pl, kOther, nullptr ) == ApplyResult::Refused && ItemCount( pl ) == items, "a dead player was equipped" );
		Respawn( pl );
	}
	else if( !strcmp( stage, "mode" ))
	{
		Fresh( pl, "1,ak47,glock18,,," );
		tf_loadout_server::TestForbidMode( true );
		Verdict v = Verdict::Allowed;
		r.Check( CurrentVerdict( pl ) == Verdict::ModeForbids && Do( pl, kOther, &v ) == ApplyResult::Refused && v == Verdict::ModeForbids && Has( pl, "weapon_ak47" ), "a mode that forbids the change did not refuse it" );
		tf_loadout_server::TestForbidMode( false );
		CheckOpen( r, pl, "the mode allows again" );
	}
	else if( !strcmp( stage, "bot-apply" ))
	{
		CBasePlayer *bot = FirstBot();
		if( !bot )
			r.Fail( "no bot in the game (add one with the bot command)" );
		else
		{
			char before[256], after[256];
			ItemList( bot, before, sizeof( before ));
			const int lines = TestEquipLines();
			bot->m_flTfLastApply = -1000.0f;
			r.Check( tf_loadout_server::Apply( bot, "1,awp,,,,", nullptr ) == ApplyResult::Ignored, "a bot's apply was not ignored" );
			bot->m_fTfWeaponUsed = FALSE;
			Press( bot, IN_ATTACK );
			r.Check( !bot->m_fTfWeaponUsed, "a bot's attack set the weapon-used latch" );
			ItemList( bot, after, sizeof( after ));
			r.Check( !strcmp( before, after ) && TestEquipLines() == lines, "a bot's items changed" );
		}
	}
	else if( !strcmp( stage, "latch-round-setup" ))
	{
		Fresh( pl, "1,,glock18,,m61,flashbang" );
		Press( pl, IN_ATTACK );
		g_equipBefore = TestEquipLines();
		r.Check( pl->m_fTfWeaponUsed != FALSE, "setup: the latch is not set" );
		ALERT( at_console, "TFLOADOUTTEST %s latch-round-setup: latch=1 spawn=(%.0f %.0f %.0f); restart the round (tf_dev_round_restart), then run latch-round-report\n", rules, pl->m_vecTfSpawnPoint.x, pl->m_vecTfSpawnPoint.y, pl->m_vecTfSpawnPoint.z );
	}
	else if( !strcmp( stage, "latch-round-report" ))
	{
		char list[256];
		ItemList( pl, list, sizeof( list ));
		ALERT( at_console, "TFLOADOUTTEST %s latch-round-report: alive=%d latch=%d verdict=%s items=%s spawn=(%.0f %.0f %.0f) equip-lines=%d (before %d)\n", rules, pl->IsAlive() ? 1 : 0, pl->m_fTfWeaponUsed ? 1 : 0,
			VerdictName( CurrentVerdict( pl )), list, pl->m_vecTfSpawnPoint.x, pl->m_vecTfSpawnPoint.y, pl->m_vecTfSpawnPoint.z, TestEquipLines(), g_equipBefore );
		r.Check( TestEquipLines() > g_equipBefore, "no TFLOADOUT equip since the setup" );
		r.Check( !pl->m_fTfWeaponUsed && CurrentVerdict( pl ) == Verdict::Allowed, "the new round did not clear the latch" );
		r.Check( Has( pl, "weapon_glock18" ) && Has( pl, "weapon_m61" ) && Has( pl, "weapon_flashbang" ) && KnifeCount( pl ) == 1, "the loadout and the knife are not complete after the round start" );
	}
	// ---- P15bv.2: the Armor slot (SP and MP): armour 100 at spawn with an armour item, 0 without; the helmet kind is recorded ----
	else if( !strcmp( stage, "armor-kevlar" ))
	{
		Fresh( pl, "2,ak47,hkusp,knife,,,kevlar" );
		r.Check( TestParsed( pl ).rejectCount == 0 && TestParsed( pl ).malformed == Malformed::None, "the v2 wire with kevlar was rejected" );
		r.Check( (int)pl->pev->armorvalue == 100 && pl->m_iTfArmorKind == (int)ArmorKind::Kevlar, UTIL_VarArgs( "armour %d kind %d (want 100, Kevlar)", (int)pl->pev->armorvalue, pl->m_iTfArmorKind ));
		r.Check( ActiveIs( pl, "weapon_ak47" ) && Has( pl, "weapon_hkusp" ) && KnifeCount( pl ) == 1 && ItemCount( pl ) == 2, "the weapons were disturbed by the armour (the AK-47 must be in hand)" );
		ALERT( at_console, "TFLOADOUT armor-test stage=armor-kevlar armour=%d kind=%s pass=%d\n", (int)pl->pev->armorvalue, ArmorKindName( (ArmorKind)pl->m_iTfArmorKind ), r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "armor-helmet" ))
	{
		Fresh( pl, "2,,,knife,,,assaultsuit" );
		r.Check( (int)pl->pev->armorvalue == 100 && pl->m_iTfArmorKind == (int)ArmorKind::KevlarHelmet, UTIL_VarArgs( "armour %d kind %d (want 100, KevlarHelmet)", (int)pl->pev->armorvalue, pl->m_iTfArmorKind ));
		ALERT( at_console, "TFLOADOUT armor-test stage=armor-helmet armour=%d kind=%s pass=%d\n", (int)pl->pev->armorvalue, ArmorKindName( (ArmorKind)pl->m_iTfArmorKind ), r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "armor-none" ))
	{
		Fresh( pl, "2,ak47,,knife,,," );
		r.Check( (int)pl->pev->armorvalue == 0 && pl->m_iTfArmorKind == (int)ArmorKind::None, UTIL_VarArgs( "v2 without armour: armour %d kind %d (want 0, None)", (int)pl->pev->armorvalue, pl->m_iTfArmorKind ));
		Fresh( pl, "1,ak47,,knife,," );	// an old client (v1 wire): no armour
		r.Check( TestParsed( pl ).malformed == Malformed::None && (int)pl->pev->armorvalue == 0 && pl->m_iTfArmorKind == (int)ArmorKind::None, UTIL_VarArgs( "v1 wire: armour %d kind %d (want 0, None)", (int)pl->pev->armorvalue, pl->m_iTfArmorKind ));
		Fresh( pl, "2,ak47,,knife,,,ak47" );	// a weapon in the armour field is rejected: no armour, the rest stays
		r.Check( TestParsed( pl ).rejectCount == 1 && (int)pl->pev->armorvalue == 0 && Has( pl, "weapon_ak47" ), "a rejected armour field gave armour or cost the rest of the loadout" );
		ALERT( at_console, "TFLOADOUT armor-test stage=armor-none armour=%d kind=%s pass=%d\n", (int)pl->pev->armorvalue, ArmorKindName( (ArmorKind)pl->m_iTfArmorKind ), r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "armor-melee-map" ))
	{
		// a melee-only map (fy_ / aim_, or tf_dev_melee_only 1): the knife only, and the armour
		CVAR_SET_FLOAT( "tf_dev_melee_only", 1 );
		Fresh( pl, "2,ak47,glock18,knife,m61,flashbang,assaultsuit" );
		const bool knifeOnly = ItemCount( pl ) == 0 && KnifeCount( pl ) == 1 && ActiveIs( pl, "weapon_knife" );
		const int armour = (int)pl->pev->armorvalue, kind = pl->m_iTfArmorKind;
		CVAR_SET_FLOAT( "tf_dev_melee_only", -1 );
		r.Check( knifeOnly, "the melee-only map gave more than the knife" );
		r.Check( armour == 100 && kind == (int)ArmorKind::KevlarHelmet, UTIL_VarArgs( "melee-only map: armour %d kind %d (want 100, KevlarHelmet)", armour, kind ));
		ALERT( at_console, "TFLOADOUT armor-test stage=armor-melee-map armour=%d kind=%d pass=%d\n", armour, kind, r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "armor-use-now" ))
	{
		// the B change sets the armour as a spawn does: 100 with an item (and its kind), 0 without
		Fresh( pl, "2,ak47,,knife,,,kevlar" );
		r.Check( (int)pl->pev->armorvalue == 100 && pl->m_iTfArmorKind == (int)ArmorKind::Kevlar, "setup: no Kevlar at the spawn" );
		r.Check( Do( pl, "2,ak47,,knife,,,", nullptr ) == ApplyResult::Applied && (int)pl->pev->armorvalue == 0 && pl->m_iTfArmorKind == (int)ArmorKind::None, UTIL_VarArgs( "change to no armour: armour %d kind %d (want 0, None)", (int)pl->pev->armorvalue, pl->m_iTfArmorKind ));
		r.Check( Do( pl, "2,ak47,,knife,,,assaultsuit", nullptr ) == ApplyResult::Applied && (int)pl->pev->armorvalue == 100 && pl->m_iTfArmorKind == (int)ArmorKind::KevlarHelmet, UTIL_VarArgs( "change to Kevlar + Helmet: armour %d kind %d (want 100, KevlarHelmet)", (int)pl->pev->armorvalue, pl->m_iTfArmorKind ));
		pl->pev->armorvalue = 30;	// worn down: the change tops it up to 100 as a spawn would
		r.Check( Do( pl, "2,ak47,,knife,,,kevlar", nullptr ) == ApplyResult::Applied && (int)pl->pev->armorvalue == 100 && pl->m_iTfArmorKind == (int)ArmorKind::Kevlar, "change to Kevlar did not set 100" );
		ALERT( at_console, "TFLOADOUT armor-test stage=armor-use-now armour=%d kind=%s pass=%d\n", (int)pl->pev->armorvalue, ArmorKindName( (ArmorKind)pl->m_iTfArmorKind ), r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "armor-bots" ))
	{
		// P15bv.2 (MP only: bots): hard and expert bots always spawn with armour 100 (Kevlar or helmet), easy and normal with 100 or 0 (a 70 % chance; checked over many spawns)
		int bots = 0, armoured = 0, bare = 0, kevlar = 0, helmet = 0, easyGot = 0, easyTries = 0;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *b = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !b || !b->IsPlayer() || !IsBot( b ) || !tf_bot_manager::Find( i ))
				continue;
			b->Spawn();
			tf_bot_manager::OnRoundStart();	// the kit of a team-round game; classic gave it at the spawn already (a second give just rolls again)
			const tf_bot::Difficulty d = tf_bot_manager::Find( i )->Difficulty();
			const bool wears = d == tf_bot::Difficulty::Hard || d == tf_bot::Difficulty::Expert;
			bots++;
			const bool has = (int)b->pev->armorvalue == 100 && ( b->m_iTfArmorKind == (int)ArmorKind::Kevlar || b->m_iTfArmorKind == (int)ArmorKind::KevlarHelmet );
			const bool none = (int)b->pev->armorvalue == 0 && b->m_iTfArmorKind == (int)ArmorKind::None;
			r.Check( wears ? has : ( has || none ), UTIL_VarArgs( "bot %d (%s): armour %d kind %d", i, tf_bot::Name( d ), (int)b->pev->armorvalue, b->m_iTfArmorKind ));
			if( !wears )
			{
				// easy / normal: re-give 20 times, the share with armour is about 70 %
				int got = 0;
				for( int t = 0; t < 20; t++ )
				{
					tf_bot_manager::OnRoundStart();
					got += (int)b->pev->armorvalue == 100 ? 1 : 0;
				}
				easyGot += got;
				easyTries += 20;
			}
			armoured += wears ? 1 : 0;
			bare += wears ? 0 : 1;
			kevlar += b->m_iTfArmorKind == (int)ArmorKind::Kevlar ? 1 : 0;
			helmet += b->m_iTfArmorKind == (int)ArmorKind::KevlarHelmet ? 1 : 0;
			ALERT( at_console, "TFLOADOUT armor-test stage=armor-bots slot=%d difficulty=%s armour=%d kind=%s\n", i, tf_bot::Name( d ), (int)b->pev->armorvalue, ArmorKindName( (ArmorKind)b->m_iTfArmorKind ));
		}
		r.Check( bots > 0, "no bot in the game (add some with tf_bot_add <team> <difficulty>)" );
		ALERT( at_console, "TFLOADOUT armor-test stage=armor-bots bots=%d hard-expert=%d easy-normal=%d kevlar=%d helmet=%d easy-with-armour=%d/%d pass=%d\n", bots, armoured, bare, kevlar, helmet, easyGot, easyTries, r.ok ? 1 : 0 );
	}
	// ---- P15bv.4: the grenade count of a loadout (1 to 5), the carry cap 5 for a human, 2 for a bot (SP and MP; the bot stage needs bots: MP only) ----
	else if( !strcmp( stage, "gren-count" ))
	{
		Fresh( pl, "3,,,knife,m61,flashbang,,3,1" );
		r.Check( TestParsed( pl ).rejectCount == 0 && TestParsed( pl ).malformed == Malformed::None, "the v3 wire with counts was rejected" );
		r.Check( Reserve( pl, "weapon_m61" ) == 3 && Reserve( pl, "weapon_flashbang" ) == 1, UTIL_VarArgs( "M61 %d flashbang %d (want 3 and 1)", Reserve( pl, "weapon_m61" ), Reserve( pl, "weapon_flashbang" )));
		Fresh( pl, "3,,,knife,m61,flashbang,,2,5" );
		r.Check( Reserve( pl, "weapon_m61" ) == 2 && Reserve( pl, "weapon_flashbang" ) == 5, UTIL_VarArgs( "M61 %d flashbang %d (want 2 and 5)", Reserve( pl, "weapon_m61" ), Reserve( pl, "weapon_flashbang" )));
		ALERT( at_console, "TFLOADOUT gren-test stage=gren-count m61=%d flashbang=%d pass=%d\n", Reserve( pl, "weapon_m61" ), Reserve( pl, "weapon_flashbang" ), r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "gren-max" ))
	{
		Fresh( pl, "3,,,knife,m61,flashbang,,5,5" );
		r.Check( Reserve( pl, "weapon_m61" ) == 5 && Reserve( pl, "weapon_flashbang" ) == 5, UTIL_VarArgs( "M61 %d flashbang %d (want 5 and 5)", Reserve( pl, "weapon_m61" ), Reserve( pl, "weapon_flashbang" )));
		ALERT( at_console, "TFLOADOUT gren-test stage=gren-max m61=%d flashbang=%d pass=%d\n", Reserve( pl, "weapon_m61" ), Reserve( pl, "weapon_flashbang" ), r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "gren-old-wire" ))
	{
		Fresh( pl, "2,,,knife,m61,flashbang," );
		r.Check( Reserve( pl, "weapon_m61" ) == 1 && Reserve( pl, "weapon_flashbang" ) == 1, UTIL_VarArgs( "v2 wire: M61 %d flashbang %d (want 1 and 1)", Reserve( pl, "weapon_m61" ), Reserve( pl, "weapon_flashbang" )));
		Fresh( pl, "1,,,knife,m61,flashbang" );
		r.Check( Reserve( pl, "weapon_m61" ) == 1 && Reserve( pl, "weapon_flashbang" ) == 1, UTIL_VarArgs( "v1 wire: M61 %d flashbang %d (want 1 and 1)", Reserve( pl, "weapon_m61" ), Reserve( pl, "weapon_flashbang" )));
		ALERT( at_console, "TFLOADOUT gren-test stage=gren-old-wire m61=%d flashbang=%d pass=%d\n", Reserve( pl, "weapon_m61" ), Reserve( pl, "weapon_flashbang" ), r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "gren-bad-count" ))
	{
		Fresh( pl, "3,ak47,,knife,m61,flashbang,,6,2" );
		r.Check( TestParsed( pl ).rejectCount == 1 && TestParsed( pl ).rejects[0].why == Reject::BadCount, "a count of 6 was not a BadCount reject" );
		r.Check( !Has( pl, "weapon_m61" ) && Has( pl, "weapon_flashbang" ) && Reserve( pl, "weapon_flashbang" ) == 2 && Has( pl, "weapon_ak47" ), "a bad count must empty only its own slot" );
		Fresh( pl, "3,,,knife,m61,flashbang,,0,2" );
		r.Check( !Has( pl, "weapon_m61" ) && Has( pl, "weapon_flashbang" ), "a count of 0 gave the M61" );
		Fresh( pl, "3,,,knife,m61,flashbang,,,2" );
		r.Check( !Has( pl, "weapon_m61" ), "an empty count gave the M61" );
		ALERT( at_console, "TFLOADOUT gren-test stage=gren-bad-count rejects=%d pass=%d\n", TestParsed( pl ).rejectCount, r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "gren-pickup-human" ))
	{
		Fresh( pl, "3,,,knife,m61,flashbang,,2,1" );
		r.Check( Reserve( pl, "weapon_m61" ) == 2, "setup: no 2 M61" );
		pl->TF_GiveNewItem( "weapon_m61", false, 5 );	// a box of 5: a human takes it up to the cap of 5
		r.Check( Reserve( pl, "weapon_m61" ) == 5, UTIL_VarArgs( "after a box of 5 on 2 the human holds %d (want 5)", Reserve( pl, "weapon_m61" )));
		const bool again = pl->TF_GiveNewItem( "weapon_m61", false, 3 );
		r.Check( !again && Reserve( pl, "weapon_m61" ) == 5, "a box on top of 5 was taken or went beyond 5" );
		ALERT( at_console, "TFLOADOUT gren-test stage=gren-pickup-human m61=%d pass=%d\n", Reserve( pl, "weapon_m61" ), r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "gren-melee-map" ))
	{
		CVAR_SET_FLOAT( "tf_dev_melee_only", 1 );
		Fresh( pl, "3,,,knife,m61,flashbang,,5,5" );
		const bool none = !Has( pl, "weapon_m61" ) && !Has( pl, "weapon_flashbang" );
		CVAR_SET_FLOAT( "tf_dev_melee_only", -1 );
		r.Check( none, "a melee-only map gave grenades" );
		ALERT( at_console, "TFLOADOUT gren-test stage=gren-melee-map none=%d pass=%d\n", none ? 1 : 0, r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "gren-vip" ))
	{
		tf_vip_server::EquipKit( pl, "test" );
		r.Check( Reserve( pl, "weapon_m61" ) == 1 && Reserve( pl, "weapon_flashbang" ) == 1, UTIL_VarArgs( "the VIP kit holds M61 %d flashbang %d (want 1 and 1)", Reserve( pl, "weapon_m61" ), Reserve( pl, "weapon_flashbang" )));
		ALERT( at_console, "TFLOADOUT gren-test stage=gren-vip m61=%d flashbang=%d pass=%d\n", Reserve( pl, "weapon_m61" ), Reserve( pl, "weapon_flashbang" ), r.ok ? 1 : 0 );
		Respawn( pl );
	}
	else if( !strcmp( stage, "gren-bot" ))
	{
		int bots = 0;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *b = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !b || !b->IsPlayer() || !IsBot( b ) || !tf_bot_manager::Find( i ))
				continue;
			bots++;
			b->Spawn();
			tf_bot_manager::OnRoundStart();	// the kit of a team-round game (classic gave it at the spawn)
			r.Check( Reserve( b, "weapon_m61" ) == 2 && Reserve( b, "weapon_flashbang" ) == 2, UTIL_VarArgs( "bot %d holds M61 %d flashbang %d after the round give (want 2 and 2)", i, Reserve( b, "weapon_m61" ), Reserve( b, "weapon_flashbang" )));
			b->TF_GiveNewItem( "weapon_m61", false, 5 );	// a box of 5: a bot never holds more than 2
			b->TF_GiveNewItem( "weapon_flashbang", false, 5 );
			r.Check( Reserve( b, "weapon_m61" ) == 2 && Reserve( b, "weapon_flashbang" ) == 2, UTIL_VarArgs( "bot %d holds M61 %d flashbang %d after a box of 5 (want 2 and 2)", i, Reserve( b, "weapon_m61" ), Reserve( b, "weapon_flashbang" )));
			ALERT( at_console, "TFLOADOUT gren-test stage=gren-bot slot=%d m61=%d flashbang=%d\n", i, Reserve( b, "weapon_m61" ), Reserve( b, "weapon_flashbang" ));
		}
		r.Check( bots > 0, "no bot in the game (bots are multiplayer only)" );
		// the same box on a human goes beyond 2
		Fresh( pl, "3,,,knife,m61,flashbang,,2,2" );
		pl->TF_GiveNewItem( "weapon_m61", false, 5 );
		r.Check( Reserve( pl, "weapon_m61" ) == 5, "the human did not take the box up to 5" );
		ALERT( at_console, "TFLOADOUT gren-test stage=gren-bot bots=%d human-m61=%d pass=%d\n", bots, Reserve( pl, "weapon_m61" ), r.ok ? 1 : 0 );
	}
	// ---- P15cr.2: spare magazines at spawn and carry limits (SP and MP) ----
	else if( !strcmp( stage, "mags-spawn" ))
	{
		Fresh( pl, "3,ak47,glock18,knife,,,,," );
		CBaseWeaponContext *ak = nullptr, *gl = nullptr;
		for( int t = 0; t < MAX_ITEM_TYPES; t++ )
			for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
			{
				CBasePlayerWeapon *w = (CBasePlayerWeapon *)it->GetWeaponPtr();
				if( FClassnameIs( it->pev, "weapon_ak47" ) && w ) ak = w->m_pWeaponContext.get();
				if( FClassnameIs( it->pev, "weapon_glock18" ) && w ) gl = w->m_pWeaponContext.get();
			}
		r.Check( ak && gl && ak->m_iClip >= 30 && gl->m_iClip >= 20, "the guns are not loaded" );
		r.Check( Reserve( pl, "weapon_ak47" ) == 90 && LimitOf( pl, "weapon_ak47" ) == 90, UTIL_VarArgs( "AK-47 reserve %d limit %d, not 90 / 90", Reserve( pl, "weapon_ak47" ), LimitOf( pl, "weapon_ak47" )));
		r.Check( Reserve( pl, "weapon_glock18" ) == 120 && LimitOf( pl, "weapon_glock18" ) == 120, UTIL_VarArgs( "Glock 18 reserve %d limit %d, not 120 / 120", Reserve( pl, "weapon_glock18" ), LimitOf( pl, "weapon_glock18" )));
		r.Check( tf_magazines_server::Limited( pl ), "the human has no limits" );
		ALERT( at_console, "TFLOADOUT mags-test stage=mags-spawn ak=%d/%d glock=%d/%d pass=%d\n", Reserve( pl, "weapon_ak47" ), LimitOf( pl, "weapon_ak47" ), Reserve( pl, "weapon_glock18" ), LimitOf( pl, "weapon_glock18" ), r.ok ? 1 : 0 );
		// the other kinds, one loadout each
		struct Row { const char *wire; const char *gun; int want; };
		static const Row rows[] = {
			{ "3,m4a1,,knife,,,,,", "weapon_m4a1", 90 }, { "3,aug,,knife,,,,,", "weapon_aug", 90 }, { "3,awp,,knife,,,,,", "weapon_awp", 20 },
			{ "3,galil,,knife,,,,,", "weapon_galil", 90 }, { "3,p90,,knife,,,,,", "weapon_p90", 150 }, { "3,mp7,,knife,,,,,", "weapon_mp7", 90 },
			{ "3,m3,,knife,,,,,", "weapon_m3", 56 }, { "3,xm1014,,knife,,,,,", "weapon_xm1014", 56 }, { "3,,coltpython,knife,,,,,", "weapon_coltpython", 30 },
			{ "3,,deagle,knife,,,,,", "weapon_deagle", 35 }, { "3,,serbu,knife,,,,,", "weapon_serbu", 56 }, { "3,scout,,knife,,,,,", "weapon_scout", 90 } };
		for( const Row &row : rows )
		{
			Fresh( pl, row.wire );
			r.Check( Has( pl, row.gun ) && Reserve( pl, row.gun ) == row.want && LimitOf( pl, row.gun ) == row.want, UTIL_VarArgs( "%s: reserve %d limit %d, not %d", row.gun, Reserve( pl, row.gun ), LimitOf( pl, row.gun ), row.want ));
		}
		Fresh( pl, "3,ak47,glock18,knife,m61,flashbang,,2,2" );
		r.Check( Reserve( pl, "weapon_m61" ) == 2 && Reserve( pl, "weapon_flashbang" ) == 2 && LimitOf( pl, "weapon_m61" ) == -1, "grenades changed" );
	}
	else if( !strcmp( stage, "mags-shared" ))
	{
		Fresh( pl, "3,ump45,hkusp,knife,,,,," );
		r.Check( Reserve( pl, "weapon_ump45" ) == 135 && Reserve( pl, "weapon_hkusp" ) == 135 && LimitOf( pl, "weapon_hkusp" ) == 135, UTIL_VarArgs( "USP + UMP-45 pool %d / %d limit %d, not 135", Reserve( pl, "weapon_ump45" ), Reserve( pl, "weapon_hkusp" ), LimitOf( pl, "weapon_hkusp" )));
		Fresh( pl, "3,mp5navy,glock18,knife,,,,," );
		r.Check( Reserve( pl, "weapon_mp5navy" ) == 190 && LimitOf( pl, "weapon_glock18" ) == 190, UTIL_VarArgs( "MP5 + Glock 18 pool %d limit %d, not 190", Reserve( pl, "weapon_mp5navy" ), LimitOf( pl, "weapon_glock18" )));
		Fresh( pl, "3,m3,serbu,knife,,,,," );
		r.Check( Reserve( pl, "weapon_m3" ) == 56 && LimitOf( pl, "weapon_serbu" ) == 56, UTIL_VarArgs( "M3 + Serbu pool %d limit %d, not 56", Reserve( pl, "weapon_m3" ), LimitOf( pl, "weapon_serbu" )));
		ALERT( at_console, "TFLOADOUT mags-test stage=mags-shared pass=%d\n", r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "mags-limit" ))
	{
		Fresh( pl, "3,ak47,,knife,,,,," );
		const int idx = CBasePlayer::GetAmmoIndex( "762x39" );
		r.Check( idx >= 0 && pl->m_rgAmmo[idx] == 90, "setup: the AK-47 reserve is not 90" );
		pl->m_rgAmmo[idx] = 20;		// a reload spent 40
		for( int k = 0; k < 6; k++ )
		{
			CBaseEntity *e = CreateEntityByName( "ammo_762x39" );
			if( !e )
				break;
			e->SetAbsOrigin( pl->GetAbsOrigin());
			DispatchSpawn( e->edict());
			DispatchTouch( e->edict(), pl->edict());
			UTIL_Remove( e );
			r.Check( pl->m_rgAmmo[idx] <= 90, UTIL_VarArgs( "an ammo box took the reserve to %d, over the limit 90", pl->m_rgAmmo[idx] ));
		}
		r.Check( pl->m_rgAmmo[idx] == 90, UTIL_VarArgs( "the boxes filled the reserve to %d, not up to the limit 90", pl->m_rgAmmo[idx] ));
		pl->m_rgAmmo[idx] = 5;
		pl->GiveNamedItem( "weapon_ak47" );	// a dropped AK of the same type: its carry fills only up to the limit
		r.Check( pl->m_rgAmmo[idx] > 5 && pl->m_rgAmmo[idx] <= 90, UTIL_VarArgs( "a second AK-47 left the reserve at %d (want 6..90)", pl->m_rgAmmo[idx] ));
		pl->GiveNamedItem( "weapon_ak47" );
		pl->GiveNamedItem( "weapon_ak47" );
		r.Check( pl->m_rgAmmo[idx] == 90, UTIL_VarArgs( "AK-47 pick-ups filled the reserve to %d, not the limit 90", pl->m_rgAmmo[idx] ));
		// the armoury refuses nothing it should not: a full human is at its cap
		r.Check( pl->m_tfAmmoLimit[idx] == 90, "the limit changed" );
		ALERT( at_console, "TFLOADOUT mags-test stage=mags-limit reserve=%d limit=%d pass=%d\n", pl->m_rgAmmo[idx], pl->m_tfAmmoLimit[idx], r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "mags-pickup" ))
	{
		Fresh( pl, "3,,glock18,knife,,,,," );	// no primary: the picked-up guns are free to come in
		const int mm57 = CBasePlayer::GetAmmoIndex( "57mm" ), nato = CBasePlayer::GetAmmoIndex( "556nato" );
		r.Check( mm57 >= 0 && nato >= 0 && pl->m_tfAmmoLimit[mm57] == 0 && pl->m_tfAmmoLimit[nato] == 0, "setup: the 5.7 mm / 5.56 limits are not 0" );
		pl->GiveNamedItem( "weapon_p90" );
		r.Check( Has( pl, "weapon_p90" ) && pl->m_tfAmmoLimit[mm57] == 150, UTIL_VarArgs( "a picked-up P90 gave limit %d, not 150", pl->m_tfAmmoLimit[mm57] ));
		r.Check( pl->m_rgAmmo[mm57] > 0 && pl->m_rgAmmo[mm57] <= 150, UTIL_VarArgs( "a picked-up P90 gave reserve %d", pl->m_rgAmmo[mm57] ));
		CBasePlayerItem *p90 = nullptr;
		for( int t = 0; t < MAX_ITEM_TYPES; t++ )
			for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
				if( FClassnameIs( it->pev, "weapon_p90" ))
					p90 = it;
		if( p90 )
		{
			pl->RemovePlayerItem( p90 );
			p90->Kill();
		}
		pl->GiveNamedItem( "weapon_p90" );
		r.Check( pl->m_tfAmmoLimit[mm57] == 150, UTIL_VarArgs( "a dropped and re-picked P90 changed the limit to %d", pl->m_tfAmmoLimit[mm57] ));
		pl->RemoveAllItems( FALSE );
		Fresh( pl, "3,,glock18,knife,,,,," );
		pl->GiveNamedItem( "weapon_m4a1" );
		r.Check( pl->m_tfAmmoLimit[nato] == 90, UTIL_VarArgs( "a picked-up M4A1 gave 5.56 limit %d, not 90", pl->m_tfAmmoLimit[nato] ));
		CBasePlayerItem *m4 = nullptr;
		for( int t = 0; t < MAX_ITEM_TYPES; t++ )
			for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
				if( FClassnameIs( it->pev, "weapon_m4a1" ))
					m4 = it;
		if( m4 )
		{
			pl->RemovePlayerItem( m4 );
			m4->Kill();
		}
		pl->GiveNamedItem( "weapon_galil" );
		r.Check( pl->m_tfAmmoLimit[nato] == 130, UTIL_VarArgs( "a picked-up Galil on top of the M4A1 gave 5.56 limit %d, not 130", pl->m_tfAmmoLimit[nato] ));
		// a type his loadout did give is never raised
		Fresh( pl, "3,famasg2,glock18,knife,,,,," );
		const int before = pl->m_tfAmmoLimit[nato];
		CBasePlayerItem *famas = nullptr;
		for( int t = 0; t < MAX_ITEM_TYPES; t++ )
			for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
				if( FClassnameIs( it->pev, "weapon_famasg2" ))
					famas = it;
		if( famas )
		{
			pl->RemovePlayerItem( famas );
			famas->Kill();
		}
		pl->GiveNamedItem( "weapon_galil" );
		r.Check( before == 90 && pl->m_tfAmmoLimit[nato] == 90, UTIL_VarArgs( "a Galil after a FAMAS loadout changed the 5.56 limit %d -> %d (want 90 / 90)", before, pl->m_tfAmmoLimit[nato] ));
		ALERT( at_console, "TFLOADOUT mags-test stage=mags-pickup pass=%d\n", r.ok ? 1 : 0 );
		Respawn( pl );
	}
	else if( !strcmp( stage, "mags-bot" ))
	{
		int bots = 0;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *b = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !b || !b->IsPlayer() || !IsBot( b ))
				continue;
			bots++;
			b->Spawn();
			r.Check( !tf_magazines_server::Limited( b ) && LimitOf( b, "weapon_hkusp" ) == -1, UTIL_VarArgs( "bot %d has a carry limit", i ));
			const int idx = CBasePlayer::GetAmmoIndex( "45acp" );
			b->GiveAmmo( 500, (char *)"45acp", tf_ammo::ByName( "45acp" )->maxCarry );
			r.Check( b->m_rgAmmo[idx] == tf_ammo::ByName( "45acp" )->maxCarry, UTIL_VarArgs( "bot %d: an ammo box filled to %d, not the type's %d", i, b->m_rgAmmo[idx], tf_ammo::ByName( "45acp" )->maxCarry ));
			ALERT( at_console, "TFLOADOUT mags-test stage=mags-bot slot=%d 45acp=%d max=%d\n", i, b->m_rgAmmo[idx], tf_ammo::ByName( "45acp" )->maxCarry );
		}
		if( !bots )
			ALERT( at_console, "TFLOADOUT mags-test stage=mags-bot no bot in this game (bots are multiplayer only)\n" );
	}
	else if( !strcmp( stage, "mags-cleared" ))
	{
		CVAR_SET_FLOAT( "tf_dev_melee_only", 1 );
		Fresh( pl, "3,ak47,glock18,knife,m61,flashbang,,2,2" );
		const int reserve = AllReserve( pl );
		const bool zero = AllLimitsAre( pl, 0 );
		CVAR_SET_FLOAT( "tf_dev_melee_only", -1 );
		r.Check( reserve == 0, UTIL_VarArgs( "a melee-only life holds %d rounds of reserve", reserve ));
		r.Check( zero, "a melee-only life has a carry limit above 0" );
		Fresh( pl, "3,ak47,glock18,knife,,,,," );
		ALERT( at_console, "TFLOADOUT mags-test stage=mags-cleared pass=%d\n", r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "mags-vip" ))
	{
		tf_vip_server::EquipKit( pl, "test" );
		r.Check( Reserve( pl, "weapon_deagle" ) == 35 && LimitOf( pl, "weapon_deagle" ) == 35, UTIL_VarArgs( "the VIP kit's Deagle reserve %d limit %d, not 5 x 7 = 35", Reserve( pl, "weapon_deagle" ), LimitOf( pl, "weapon_deagle" )));
		ALERT( at_console, "TFLOADOUT mags-test stage=mags-vip pass=%d\n", r.ok ? 1 : 0 );
		Respawn( pl );
	}
	else if( !strcmp( stage, "mags-wide" ))
	{
		Fresh( pl, "3,p90,fiveseven,knife,,,,," );
		const int idx = CBasePlayer::GetAmmoIndex( "57mm" );
		r.Check( Reserve( pl, "weapon_p90" ) == 250 && Reserve( pl, "weapon_fiveseven" ) == 250 && LimitOf( pl, "weapon_p90" ) == 250, UTIL_VarArgs( "P90 + Five-seveN pool %d limit %d, not 250", Reserve( pl, "weapon_p90" ), LimitOf( pl, "weapon_p90" )));
		ALERT( at_console, "TFLOADOUT mags-test stage=mags-wide 57mm=%d pass=%d\n", pl->m_rgAmmo[idx], r.ok ? 1 : 0 );
	}
	// the HUD evidence: a loadout in hand, for a screenshot of the ammo panel (AK-47 30 / 60, USP in hand with the UMP-45 on the shared 135, P90 in hand with the Five-seveN on 250)
	else if( !strcmp( stage, "mags-hud-ak" ))
		Fresh( pl, "3,ak47,hkusp,knife,,,,," );
	else if( !strcmp( stage, "mags-hud-shared" ))
	{
		Fresh( pl, "3,ump45,hkusp,knife,,,,," );
		pl->SelectItem( "weapon_hkusp", tf_weapon_switch::How::Instant );
	}
	else if( !strcmp( stage, "mags-hud-wide" ))
		Fresh( pl, "3,p90,fiveseven,knife,,,,," );
	// ---- P15bv.5: the 10-point budget on the server (SP and MP) ----
	else if( !strcmp( stage, "budget-ok" ))
	{
		Fresh( pl, "3,awp,deagle,knife,,,,," );	// 6 + 4 = 10
		r.Check( tf_loadout_choice::Validate( TestParsed( pl )).kind == tf_loadout_choice::ValidityKind::Valid, "10 points is not valid" );
		r.Check( Has( pl, "weapon_awp" ) && Has( pl, "weapon_deagle" ) && !pl->m_tfLoadout.kicked, "the 10-point loadout was not equipped" );
		Fresh( pl, "3,ak47,hkusp,knife,m61,,,1," );	// 5 + 2 + 2 = 9, with a grenade
		r.Check( Has( pl, "weapon_ak47" ) && Has( pl, "weapon_m61" ) && !pl->m_tfLoadout.kicked, "the 9-point loadout was not equipped" );
		ALERT( at_console, "TFLOADOUT budget-test stage=budget-ok pass=%d\n", r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "budget-over-kick" ))
	{
		// the host himself is never kicked in a test: the kick is switched off (would-kick is logged and counted) so the rule can be shown on the one client there is
		CVAR_SET_FLOAT( "tf_dev_loadout_kick", 0.0f );
		Fresh( pl, "3,ak47,hkusp,knife,,,,," );
		const int before = TestKickLines();
		TestResetLogLimit( pl );
		OnUserInfo( pl, "3,awp,deagle,knife,m61,,,1,", "userinfo" );	// 12 points, changed while connected
		r.Check( TestKickLines() == before + 1 && !pl->m_tfLoadout.kicked, UTIL_VarArgs( "an over-budget userinfo change: kick lines %d -> %d (want +1, would-kick only)", before, TestKickLines()));
		OnUserInfo( pl, "3,awp,deagle,knife,,,,,", "userinfo" );	// back to 10
		r.Check( TestKickLines() == before + 1, "a valid userinfo change was counted as a kick" );
		OnUserInfo( pl, "3,ak47,,knife,,,,,", "test" );
		OnUserInfo( pl, "3,awp,deagle,knife,m61,,,1,", "spawn" );	// the spawn re-read is not a kick path (the connect and userinfo checks come first)
		r.Check( TestKickLines() == before + 1, "a spawn re-read was counted as a kick" );
		OnUserInfo( pl, "3,xyz,,knife,,,,,", "userinfo" );	// an unknown item: also refused
		r.Check( TestKickLines() == before + 2, "an unknown item in a userinfo change was not refused" );
		OnUserInfo( pl, "3,,,knife,m61,,,9,", "apply" );	// a bad count through tf_loadout_apply: also refused
		r.Check( TestKickLines() == before + 3, "a bad count in an apply was not refused" );
		Fresh( pl, "3,ak47,hkusp,knife,,,,," );
		ALERT( at_console, "TFLOADOUT budget-test stage=budget-over-kick lines=%d pass=%d\n", TestKickLines() - before, r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "budget-connect-refuse" ))
	{
		const char *wires[] = { "3,awp,deagle,knife,m61,,,1,", "3,,,knife,m61,,,9,", "3,xyz,,,,,,,", "4,,,,,,,,," };
		bool allRefused = true, textOk = true;
		char reason[128];
		for( const char *w : wires )
		{
			SetWire( pl, w );
			const bool ok = CheckConnect( pl->edict(), reason );
			allRefused = allRefused && !ok;
			textOk = textOk && strstr( reason, "your loadout is not valid" ) && strlen( reason ) <= 127;
			ALERT( at_console, "TFLOADOUT budget-test connect wire=%s ok=%d reason=%s\n", w, ok ? 1 : 0, reason );
		}
		r.Check( allRefused, "an invalid loadout was accepted at connect" );
		r.Check( textOk, "the refusal reason was missing or longer than 127 characters" );
		SetWire( pl, "3,awp,deagle,knife,,,,," );
		const bool tenOk = CheckConnect( pl->edict(), reason );
		SetWire( pl, "" );
		const bool emptyOk = CheckConnect( pl->edict(), reason ) && !reason[0];
		SetWire( pl, "3,,,knife,,,,," );
		const bool kniveOk = CheckConnect( pl->edict(), reason );
		r.Check( tenOk && emptyOk && kniveOk, UTIL_VarArgs( "a valid loadout was refused (10 points %d, no loadout %d, knife only %d)", tenOk ? 1 : 0, emptyOk ? 1 : 0, kniveOk ? 1 : 0 ));
		Fresh( pl, "3,ak47,hkusp,knife,,,,," );
		ALERT( at_console, "TFLOADOUT budget-test stage=budget-connect-refuse refused=%d valid-ok=%d pass=%d\n", allRefused ? 1 : 0, ( tenOk && emptyOk && kniveOk ) ? 1 : 0, r.ok ? 1 : 0 );
	}
	else if( !strcmp( stage, "budget-bot" ))
	{
		int bots = 0;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *b = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !b || !b->IsPlayer() || !IsBot( b ))
				continue;
			bots++;
			char reason[128];
			r.Check( CheckConnect( b->edict(), reason ) && !reason[0], UTIL_VarArgs( "bot %d was checked at connect", i ));
			const int before = TestKickLines();
			OnUserInfo( b, "3,awp,deagle,knife,m61,,,1,", "userinfo" );	// a bot never has a loadout: ignored
			r.Check( TestKickLines() == before && !b->m_tfLoadout.kicked, UTIL_VarArgs( "bot %d was checked on a userinfo change", i ));
		}
		r.Check( bots > 0, "no bot in the game (bots are multiplayer only)" );
		ALERT( at_console, "TFLOADOUT budget-test stage=budget-bot bots=%d pass=%d\n", bots, r.ok ? 1 : 0 );
	}
	// ---- P15as.3: the knife in every loadout, at spawn and as the last weapon (SP and MP) ----
	else if( !strcmp( stage, "knife-full" ))
	{
		Fresh( pl, "1,ak47,glock18,knife,m61,flashbang" );
		r.Check( ItemCount( pl ) == 4 && KnifeCount( pl ) == 1 && Has( pl, "weapon_ak47" ) && Has( pl, "weapon_glock18" ) && Has( pl, "weapon_m61" ) && Has( pl, "weapon_flashbang" ),
			UTIL_VarArgs( "carries %d items + %d knives, not the full loadout + 1 knife", ItemCount( pl ), KnifeCount( pl )));
		r.Check( ActiveIs( pl, "weapon_ak47" ), "the primary is not in hand" );
		r.Check( TestParsed( pl ).rejectCount == 0, "the wire with the knife was rejected" );
	}
	else if( !strcmp( stage, "knife-only" ))
	{
		Fresh( pl, "1,,,knife,," );
		r.Check( ItemCount( pl ) == 0 && KnifeCount( pl ) == 1 && ActiveIs( pl, "weapon_knife" ), UTIL_VarArgs( "carries %d items + %d knives (want the knife only, in hand)", ItemCount( pl ), KnifeCount( pl )));
		r.Check( CurrentVerdict( pl ) == Verdict::Allowed, "a knife-only player cannot change his loadout at spawn" );
	}
	else if( !strcmp( stage, "knife-missing" ))
	{
		// an old client: no melee entry; the server adds the knife and keeps the rest (the log shows melee-default why=empty)
		Fresh( pl, "1,ak47,,,," );
		r.Check( ItemCount( pl ) == 1 && Has( pl, "weapon_ak47" ) && KnifeCount( pl ) == 1, UTIL_VarArgs( "carries %d items + %d knives (want the AK-47 + the knife)", ItemCount( pl ), KnifeCount( pl )));
		r.Check( ActiveIs( pl, "weapon_ak47" ), "the primary is not in hand" );
	}
	else if( !strcmp( stage, "knife-rejected" ))
	{
		Fresh( pl, "1,m4a1,,ak47,," );
		r.Check( TestParsed( pl ).rejectCount == 1 && ItemCount( pl ) == 1 && Has( pl, "weapon_m4a1" ) && KnifeCount( pl ) == 1 && !Has( pl, "weapon_ak47" ), "a wrong-slot melee entry: the knife is not given, or the rest was lost" );
		Fresh( pl, "1,,,zzz,," );
		r.Check( TestParsed( pl ).rejectCount == 1 && ItemCount( pl ) == 0 && KnifeCount( pl ) == 1 && ActiveIs( pl, "weapon_knife" ), "an unknown melee token: the knife is not given" );
		Fresh( pl, "1,,,c4,," );
		r.Check( TestParsed( pl ).rejectCount == 1 && ItemCount( pl ) == 0 && KnifeCount( pl ) == 1, "the C4 as melee: the knife is not given" );
	}
	else if( !strcmp( stage, "knife-malformed" ))
	{
		char big[96];
		memset( big, 'a', 80 );
		big[80] = 0;
		Fresh( pl, big );
		r.Check( TestParsed( pl ).malformed == tf_loadout_choice::Malformed::TooLong, "80 characters is not reported as too long" );
		r.Check( ItemCount( pl ) == 0 && KnifeCount( pl ) == 1 && ActiveIs( pl, "weapon_knife" ), "a malformed loadout did not give the knife only, in hand" );
	}
	// ---- P15ca.3: a loadout change is a server-made switch: the new weapon's draw is sent to the owner, whatever the old weapon was playing ----
	else if( !strcmp( stage, "change-during-draw" ))
	{
		Fresh( pl, "1,ak47,hkusp,knife,," );	// the AK was just deployed: its draw_initial is playing
		r.Check( ActiveIs( pl, "weapon_ak47" ), "setup: the AK-47 is not in hand" );
		const int before = CBaseWeaponContext::s_weaponAnimsToOwner;
		tf_loadout_choice::Verdict v = tf_loadout_choice::Verdict::TooFar;
		r.Check( Do( pl, "1,m4a1,hkusp,knife,,", &v ) == ApplyResult::Applied && v == tf_loadout_choice::Verdict::Allowed, "the change was not applied" );
		r.Check( ActiveIs( pl, "weapon_m4a1" ), "the M4A1 is not in hand" );
		r.Check( CBaseWeaponContext::s_weaponAnimsToOwner >= before + 1, UTIL_VarArgs( "the M4A1's draw was not sent to the owner (%d -> %d)", before, CBaseWeaponContext::s_weaponAnimsToOwner ));
		r.Check( pl->m_iTfServerSwitch == 0, "the scope is still open" );
	}
	else if( !strcmp( stage, "change-same-primary" ))
	{
		Fresh( pl, "1,ak47,hkusp,knife,," );
		const int before = CBaseWeaponContext::s_weaponAnimsToOwner;
		r.Check( Do( pl, "1,ak47,glock18,knife,,", nullptr ) == ApplyResult::Applied, "the change was not applied" );
		r.Check( ActiveIs( pl, "weapon_ak47" ) && Has( pl, "weapon_glock18" ) && !Has( pl, "weapon_hkusp" ), "the new AK-47 / Glock 18 are not carried" );
		r.Check( CBaseWeaponContext::s_weaponAnimsToOwner >= before + 1, UTIL_VarArgs( "the new AK-47's draw was not sent to the owner (%d -> %d)", before, CBaseWeaponContext::s_weaponAnimsToOwner ));
	}
	else if( !strcmp( stage, "change-to-knife-only" ))
	{
		Fresh( pl, "1,ak47,hkusp,knife,," );
		const int before = CBaseWeaponContext::s_weaponAnimsToOwner;
		r.Check( Do( pl, "1,,,knife,,", nullptr ) == ApplyResult::Applied, "the change was not applied" );
		r.Check( ActiveIs( pl, "weapon_knife" ) && ItemCount( pl ) == 0, "the knife is not alone in hand" );
		r.Check( CBaseWeaponContext::s_weaponAnimsToOwner >= before + 1, UTIL_VarArgs( "the knife's draw was not sent to the owner (%d -> %d)", before, CBaseWeaponContext::s_weaponAnimsToOwner ));
	}
	else if( !strcmp( stage, "change-refused" ))
	{
		Fresh( pl, "1,ak47,hkusp,knife,," );
		Press( pl, IN_ATTACK );	// a shot: the weapon-used latch refuses the change
		const int before = CBaseWeaponContext::s_weaponAnimsToOwner;
		r.Check( Do( pl, "1,m4a1,hkusp,knife,,", nullptr ) == ApplyResult::Refused, "the change was not refused" );
		r.Check( ActiveIs( pl, "weapon_ak47" ), "the weapon in hand changed" );
		r.Check( CBaseWeaponContext::s_weaponAnimsToOwner == before, "a refused change sent an animation to the owner" );
	}
	else if( !strcmp( stage, "change-same" ))
	{
		Fresh( pl, "1,ak47,hkusp,knife,," );
		const int before = CBaseWeaponContext::s_weaponAnimsToOwner;
		r.Check( Do( pl, "1,ak47,hkusp,knife,,", nullptr ) == ApplyResult::Applied, "the loadout in use again was refused" );
		r.Check( ActiveIs( pl, "weapon_ak47" ), "the weapon in hand changed" );
		r.Check( CBaseWeaponContext::s_weaponAnimsToOwner == before, "an unchanged loadout sent an animation to the owner" );
	}
	// ---- P15ca.2: a switch the server makes on its own shows its draw to the owner (root cause: SendWeaponAnim skips a predicting owner, the client's corrector
	// replays only a different sequence index; the last throw is 2 and the next draw is 2). The counter counts the animations sent to a predicting owner. ----
	else if( !strcmp( stage, "draw-after-last-grenade" ))
	{
		const char *wires[2] = { "1,,hkusp,knife,m61,", "1,,,knife,m61," };
		const char *nexts[2] = { "weapon_hkusp", "weapon_knife" };
		for( int i = 0; i < 2 && r.ok; i++ )
		{
			Fresh( pl, wires[i] );
			pl->SelectItem( "weapon_m61", tf_weapon_switch::How::Instant );
			CBasePlayerItem *g = pl->m_pActiveItem;
			r.Check( g && FClassnameIs( g->pev, "weapon_m61" ), "setup: the M61 is not in hand" );
			if( !g )
				break;
			const int before = CBaseWeaponContext::s_weaponAnimsToOwner;
			TF_RetireGrenadeWeapon( pl, (CBasePlayerWeapon *)g->GetWeaponPtr(), false );
			r.Check( ActiveIs( pl, nexts[i] ), UTIL_VarArgs( "case %d: %s is not in hand after the last grenade", i, nexts[i] ));
			r.Check( CBaseWeaponContext::s_weaponAnimsToOwner == before + 1, UTIL_VarArgs( "case %d: the draw of %s was not sent to the owner (%d -> %d)", i, nexts[i], before, CBaseWeaponContext::s_weaponAnimsToOwner ));
			r.Check( pl->m_iTfServerSwitch == 0, UTIL_VarArgs( "case %d: the scope is still open (%d)", i, pl->m_iTfServerSwitch ));
		}
	}
	else if( !strcmp( stage, "draw-after-retire-pending" ))
	{
		Fresh( pl, "1,,hkusp,knife,m61," );
		pl->SelectItem( "weapon_m61", tf_weapon_switch::How::Instant );
		CBasePlayerItem *g = pl->m_pActiveItem;
		r.Check( g && FClassnameIs( g->pev, "weapon_m61" ), "setup: the M61 is not in hand" );
		CBasePlayerItem *knife = nullptr;
		for( int t = 0; t < MAX_ITEM_TYPES; t++ )
			for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it && !knife; it = it->m_pNext )
				if( FClassnameIs( it->pev, "weapon_knife" ))
					knife = it;
		r.Check( knife != nullptr, "setup: no knife carried" );
		if( g && knife )
		{
			pl->m_pTfPendingItem = knife;
			const int before = CBaseWeaponContext::s_weaponAnimsToOwner;
			TF_RetireGrenadeWeapon( pl, (CBasePlayerWeapon *)g->GetWeaponPtr(), true );
			r.Check( ActiveIs( pl, "weapon_knife" ), "the pending knife is not in hand" );
			r.Check( CBaseWeaponContext::s_weaponAnimsToOwner == before + 1, UTIL_VarArgs( "the knife's draw was not sent to the owner (%d -> %d)", before, CBaseWeaponContext::s_weaponAnimsToOwner ));
			r.Check( pl->m_iTfServerSwitch == 0, "the scope is still open" );
		}
	}
	else if( !strcmp( stage, "draw-after-drop" ))
	{
		Fresh( pl, "1,ak47,hkusp,knife,," );
		r.Check( ActiveIs( pl, "weapon_ak47" ), "setup: the AK-47 is not in hand" );
		const int before = CBaseWeaponContext::s_weaponAnimsToOwner;
		pl->DropPlayerItem( nullptr );
		r.Check( ActiveIs( pl, "weapon_hkusp" ), "the USP is not in hand after the drop" );
		r.Check( CBaseWeaponContext::s_weaponAnimsToOwner == before + 1, UTIL_VarArgs( "the USP's draw was not sent to the owner (%d -> %d)", before, CBaseWeaponContext::s_weaponAnimsToOwner ));
		r.Check( pl->m_iTfServerSwitch == 0, "the scope is still open" );
	}
	else if( !strcmp( stage, "no-force-own-switch" ))
	{
		Fresh( pl, "1,ak47,hkusp,knife,," );
		const int before = CBaseWeaponContext::s_weaponAnimsToOwner;
		pl->SelectItem( "weapon_hkusp", tf_weapon_switch::How::Holster );	// the player's own switch
		pl->TF_CompletePendingSwitch();
		r.Check( ActiveIs( pl, "weapon_hkusp" ), "the own switch did not put the USP in hand" );
		r.Check( CBaseWeaponContext::s_weaponAnimsToOwner == before, UTIL_VarArgs( "a player-made switch sent %d animation(s) to the owner", CBaseWeaponContext::s_weaponAnimsToOwner - before ));
	}
	else if( !strcmp( stage, "no-force-spawn" ))
	{
		Fresh( pl, "1,ak47,hkusp,knife,," );
		const int before = CBaseWeaponContext::s_weaponAnimsToOwner;
		Respawn( pl );
		r.Check( ActiveIs( pl, "weapon_ak47" ), "the loadout's primary is not in hand after the respawn" );
		r.Check( CBaseWeaponContext::s_weaponAnimsToOwner == before, UTIL_VarArgs( "the respawn sent %d animation(s) to the owner", CBaseWeaponContext::s_weaponAnimsToOwner - before ));
		r.Check( pl->m_iTfServerSwitch == 0 && !pl->m_fTfInSpawn, "a scope or the spawn flag is still set" );
	}
	else if( !strcmp( stage, "scope-nesting" ))
	{
		r.Check( pl->m_iTfServerSwitch == 0 && !pl->TF_AnimToOwner(), "setup: a scope is open" );
		{
			CTfServerSwitchScope a( pl, "test-a" );
			r.Check( pl->m_iTfServerSwitch == 1 && pl->TF_AnimToOwner(), "depth is not 1" );
			{
				CTfServerSwitchScope b( pl, "test-b" );
				r.Check( pl->m_iTfServerSwitch == 2, "depth is not 2" );
			}
			r.Check( pl->m_iTfServerSwitch == 1, "depth is not back to 1" );
			CTfServerSwitchScope none( nullptr, "test-null" );	// a null player: no crash, no change
			r.Check( pl->m_iTfServerSwitch == 1, "a null scope changed the depth" );
		}
		r.Check( pl->m_iTfServerSwitch == 0 && !pl->TF_AnimToOwner(), "depth is not back to 0" );
	}
	else if( !strcmp( stage, "knife-dropchain" ))
	{
		// dropping the primary, then the secondary ends on the knife, never on the grenade (the HL weights 25 > 5 > 4 > 2)
		Fresh( pl, "1,ak47,hkusp,knife,m61," );
		r.Check( ActiveIs( pl, "weapon_ak47" ) && KnifeCount( pl ) == 1 && Has( pl, "weapon_m61" ), "setup: not the full loadout, the AK-47 in hand" );
		pl->DropPlayerItem( nullptr );
		r.Check( ActiveIs( pl, "weapon_hkusp" ), UTIL_VarArgs( "after dropping the primary %s is in hand, not the USP", pl->m_pActiveItem ? STRING( pl->m_pActiveItem->pev->classname ) : "nothing" ));
		pl->DropPlayerItem( nullptr );
		r.Check( ActiveIs( pl, "weapon_knife" ), UTIL_VarArgs( "after dropping the secondary %s is in hand, not the knife", pl->m_pActiveItem ? STRING( pl->m_pActiveItem->pev->classname ) : "nothing" ));
		pl->DropPlayerItem( nullptr );
		r.Check( ActiveIs( pl, "weapon_knife" ) && KnifeCount( pl ) == 1, "the knife was dropped (it is not droppable)" );
		// the last grenade: only the M61 and the knife; the grenade is used up and the knife is in hand
		Fresh( pl, "1,,,knife,m61," );
		pl->SelectItem( "weapon_m61", tf_weapon_switch::How::Instant );
		CBasePlayerItem *g = pl->m_pActiveItem;
		r.Check( g && FClassnameIs( g->pev, "weapon_m61" ), "setup: the M61 is not in hand" );
		if( g )
		{
			TF_RetireGrenadeWeapon( pl, (CBasePlayerWeapon *)g->GetWeaponPtr(), false );
			r.Check( ActiveIs( pl, "weapon_knife" ) && !Has( pl, "weapon_m61" ), UTIL_VarArgs( "after the last grenade %s is in hand", pl->m_pActiveItem ? STRING( pl->m_pActiveItem->pev->classname ) : "nothing" ));
		}
	}
	else if( !strcmp( stage, "knife-respawn" ))
	{
		Fresh( pl, "1,ak47,,knife,m61,flashbang" );
		pl->GiveNamedItem( "weapon_coltpython" );
		pl->GiveNamedItem( "weapon_hkusp" );
		const int boxes = CountEntities( "weaponbox" );
		r.Check( ItemCount( pl ) >= 4 && Has( pl, "weapon_coltpython" ), "setup: no picked-up weapons carried" );
		Respawn( pl );
		r.Check( !Has( pl, "weapon_coltpython" ) && !Has( pl, "weapon_hkusp" ), "a picked-up weapon survived the respawn" );
		r.Check( ItemCount( pl ) == 3 && KnifeCount( pl ) == 1 && ActiveIs( pl, "weapon_ak47" ), UTIL_VarArgs( "carries %d items + %d knives after the respawn (want the loadout + 1 knife)", ItemCount( pl ), KnifeCount( pl )));
		r.Check( CountEntities( "weaponbox" ) == boxes, "the respawn dropped something" );
	}
	else if( !strcmp( stage, "knife-bot" ))
	{
		CBasePlayer *bot = FirstBot();
		if( !bot )
			r.Fail( "no bot in the game (add one with the bot command)" );
		else
		{
			bot->Spawn();
			r.Check( Has( bot, "weapon_hkusp" ) && KnifeCount( bot ) == 1, UTIL_VarArgs( "a bot carries the USP %d and %d knives (want the USP + 1 knife)", Has( bot, "weapon_hkusp" ) ? 1 : 0, KnifeCount( bot )));
			r.Check( !ActiveIs( bot, "weapon_knife" ), "a bot has the knife in hand at spawn (it never uses it before P15as.4)" );
		}
	}
	// ---- P15as.5: fy_ / aim_ maps give only the melee weapon (SP and MP; the bomb-defuse round and the bot run on the map the host loaded) ----
	else if( !strcmp( stage, "melee-map-full" ))
	{
		// a full loadout (ak47, glock18, knife, m61, flashbang) is reduced to the knife, in hand, no ammo
		r.Check( tf_loadout_server::CurrentMapRule() == tf_map_loadout::MapRule::MeleeOnly, UTIL_VarArgs( "the rule of map %s is not melee-only", STRING( gpGlobals->mapname )));
		Fresh( pl, "1,ak47,glock18,knife,m61,flashbang" );
		r.Check( ItemCount( pl ) == 0 && KnifeCount( pl ) == 1 && ActiveIs( pl, "weapon_knife" ), UTIL_VarArgs( "carries %d items + %d knives, active=%s (want the knife only, in hand)", ItemCount( pl ), KnifeCount( pl ), pl->m_pActiveItem ? STRING( pl->m_pActiveItem->pev->classname ) : "none" ));
		int ammoLeft = 0;
		for( int i = 0; i < MAX_AMMO_SLOTS; i++ )
			ammoLeft += pl->m_rgAmmo[i];
		r.Check( ammoLeft == 0, UTIL_VarArgs( "%d rounds of ammo are given", ammoLeft ));
		r.Check( !Has( pl, "weapon_hkusp" ) && !Has( pl, "weapon_ak47" ), "a gun was given" );
	}
	else if( !strcmp( stage, "melee-map-respawn" ))
	{
		// picked-up weapons are stripped (never dropped) by the respawn, then only the knife
		Fresh( pl, "1,ak47,glock18,knife,m61,flashbang" );
		pl->GiveNamedItem( "weapon_awp" );
		pl->GiveNamedItem( "weapon_m61" );
		const int boxes = CountEntities( "weaponbox" );
		r.Check( Has( pl, "weapon_awp" ) && Has( pl, "weapon_m61" ), "setup: the picked-up AWP and M61 are not carried" );
		Respawn( pl );
		r.Check( ItemCount( pl ) == 0 && KnifeCount( pl ) == 1 && ActiveIs( pl, "weapon_knife" ), UTIL_VarArgs( "carries %d items + %d knives after the respawn (want the knife only)", ItemCount( pl ), KnifeCount( pl )));
		r.Check( CountEntities( "weaponbox" ) == boxes, "the respawn dropped something" );
	}
	else if( !strcmp( stage, "melee-map-pickup" ))
	{
		// after the spawn a weapon on the floor (the AK-47) and, after a fresh spawn, an armoury item (CS item 4, the AK-47) can be picked up
		Fresh( pl, "1,ak47,glock18,knife,m61,flashbang" );
		r.Check( ItemCount( pl ) == 0, "setup: the spawn gave a weapon" );
		pl->GiveNamedItem( "weapon_ak47" );
		r.Check( Has( pl, "weapon_ak47" ), "a weapon on the floor could not be picked up" );
		pl->RemoveAllItems( FALSE );
		Respawn( pl );
		CBaseEntity *ar = CreateEntityByName( "armoury_entity" );
		edict_t *ed = ar ? ar->edict() : nullptr;
		if( FNullEnt( ed ))
			r.Fail( "no armoury_entity" );
		else
		{
			char cn[] = "armoury_entity", k[] = "item", v[] = "4";
			KeyValueData kv = { cn, k, v, 0 };
			DispatchKeyValue( ed, &kv );
			ar->SetAbsOrigin( pl->GetAbsOrigin());
			DispatchSpawn( ed );
			CBaseEntity::Instance( ed )->Touch( pl );
			r.Check( Has( pl, "weapon_ak47" ), "an armoury item (the AK-47, CS item 4) could not be picked up" );
			UTIL_Remove( CBaseEntity::Instance( ed ));
		}
		r.Check( KnifeCount( pl ) == 1, "the knife was lost" );
	}
	else if( !strcmp( stage, "melee-map-change" ))
	{
		// the B change gives only the new loadout's melee weapon
		Fresh( pl, "1,ak47,,,," );
		pl->GiveNamedItem( "weapon_coltpython" );
		const int boxes = CountEntities( "weaponbox" );
		tf_loadout_choice::Verdict v = tf_loadout_choice::Verdict::TooFar;
		r.Check( Do( pl, "1,awp,glock18,knife,m61,flashbang", &v ) == ApplyResult::Applied && v == tf_loadout_choice::Verdict::Allowed, "apply was not accepted right after the spawn" );
		r.Check( ItemCount( pl ) == 0 && KnifeCount( pl ) == 1 && ActiveIs( pl, "weapon_knife" ), UTIL_VarArgs( "carries %d items + %d knives after the change (want the knife only)", ItemCount( pl ), KnifeCount( pl )));
		r.Check( CountEntities( "weaponbox" ) == boxes, "the change dropped something" );
	}
	else if( !strcmp( stage, "melee-map-round-setup" ))
	{
		// the human has a pick-up; the host then restarts the round (tf_dev_round_restart) and runs melee-map-round-report
		Fresh( pl, "1,ak47,glock18,knife,m61,flashbang" );
		pl->GiveNamedItem( "weapon_m4a1" );
		g_boxesBefore = CountEntities( "weaponbox" );
		g_equipBefore = TestEquipLines();
		r.Check( tf_loadout_server::CurrentMapRule() == tf_map_loadout::MapRule::MeleeOnly, "the rule is not melee-only (set tf_dev_melee_only 1)" );
		r.Check( Has( pl, "weapon_m4a1" ), "setup: the M4A1 is not carried" );
	}
	else if( !strcmp( stage, "melee-map-round-report" ))
	{
		char list[256];
		ItemList( pl, list, sizeof( list ));
		ALERT( at_console, "TFLOADOUTTEST %s melee-map-round-report: player=%d alive=%d items=%s boxes=%d (before %d) equip-lines=%d (before %d)\n", rules, pl->entindex(), pl->IsAlive() ? 1 : 0, list,
			CountEntities( "weaponbox" ), g_boxesBefore, TestEquipLines(), g_equipBefore );
		const int c4 = Has( pl, "weapon_c4" ) ? 1 : 0;
		r.Check( TestEquipLines() > g_equipBefore, "no TFLOADOUT equip happened since the setup" );
		r.Check( !Has( pl, "weapon_m4a1" ), "the picked-up M4A1 survived the round start" );
		r.Check( ItemCount( pl ) - c4 == 0 && KnifeCount( pl ) == 1, UTIL_VarArgs( "carries %d items + %d knives (want the knife, and the C4 when this player carries it)", ItemCount( pl ) - c4, KnifeCount( pl )));
		r.Check( CountEntities( "weaponbox" ) <= g_boxesBefore, "a weapon box appeared (the strip dropped something)" );
	}
	else if( !strcmp( stage, "clear-armoury" ))
	{
		// evidence helper: remove every armoury_entity so a knife fight is not changed by a pick-up (the pick-up itself is shown by melee-map-pickup)
		int n = 0;
		CBaseEntity *e = nullptr;
		while(( e = UTIL_FindEntityByClassname( e, "armoury_entity" )))
		{
			UTIL_Remove( e );
			n++;
		}
		ALERT( at_console, "TFLOADOUTTEST %s clear-armoury: removed %d armoury entities\n", rules, n );
	}
	else if( !strcmp( stage, "melee-map-bot" ))
	{
		CBasePlayer *bot = FirstBot();
		if( !bot )
			r.Fail( "no bot in the game (add one with the bot command)" );
		else
		{
			r.Check( tf_loadout_server::CurrentMapRule() == tf_map_loadout::MapRule::MeleeOnly, "the rule is not melee-only" );
			bot->RemoveAllItems( FALSE );	// as after a death: what the bot picked up from the armoury is gone
			bot->Spawn();
			char list[256];
			ItemList( bot, list, sizeof( list ));
			ALERT( at_console, "TFLOADOUTTEST %s melee-map-bot: bot=%d items=%s active=%s\n", rules, bot->entindex(), list, bot->m_pActiveItem ? STRING( bot->m_pActiveItem->pev->classname ) : "none" );
			r.Check( ItemCount( bot ) == 0 && KnifeCount( bot ) == 1 && !Has( bot, "weapon_hkusp" ), UTIL_VarArgs( "the bot carries %d items + %d knives, the USP %d (want the knife only)", ItemCount( bot ), KnifeCount( bot ), Has( bot, "weapon_hkusp" ) ? 1 : 0 ));
			r.Check( ActiveIs( bot, "weapon_knife" ), "the bot does not hold the knife" );
		}
	}
	else if( !strcmp( stage, "melee-map-off" ))
	{
		// the test-build override: the full loadout on a melee-only map
		CVAR_SET_FLOAT( "tf_dev_melee_only", 0 );
		Fresh( pl, "1,ak47,glock18,knife,m61,flashbang" );
		const bool full = ItemCount( pl ) == 4 && Has( pl, "weapon_ak47" ) && Has( pl, "weapon_glock18" ) && Has( pl, "weapon_m61" ) && Has( pl, "weapon_flashbang" ) && KnifeCount( pl ) == 1 && ActiveIs( pl, "weapon_ak47" );
		const bool ruleFull = tf_loadout_server::CurrentMapRule() == tf_map_loadout::MapRule::FullLoadout;
		CVAR_SET_FLOAT( "tf_dev_melee_only", -1 );
		r.Check( ruleFull, "tf_dev_melee_only 0 did not give the full-loadout rule" );
		r.Check( full, "tf_dev_melee_only 0 did not give the full loadout" );
	}
	else if( !strcmp( stage, "full-map" ))
	{
		// a non-prefixed map (auto): the full loadout plus the knife
		Fresh( pl, "1,ak47,glock18,,m61,flashbang" );
		r.Check( tf_loadout_server::CurrentMapRule() == tf_map_loadout::MapRule::FullLoadout, UTIL_VarArgs( "the rule of map %s is not full", STRING( gpGlobals->mapname )));
		r.Check( ItemCount( pl ) == 4 && Has( pl, "weapon_ak47" ) && Has( pl, "weapon_glock18" ) && Has( pl, "weapon_m61" ) && Has( pl, "weapon_flashbang" ) && KnifeCount( pl ) == 1 && ActiveIs( pl, "weapon_ak47" ), UTIL_VarArgs( "carries %d items + %d knives (want the 4 of the loadout + the knife)", ItemCount( pl ), KnifeCount( pl )));
	}
	else if( RunPackStage( pl, stage, r ))
	{
	}
	else if( RunAttachStage( pl, stage, r ))	// P15db.1
	{
	}
	else if( RunFloorsStage( pl, stage, r ))
	{
	}
	else if( !strncmp( stage, "profile-", 8 ))	// P15da.1: the server's profile lock (server/tf_loadout_lock_test.cpp)
	{
		bool ok = true;
		char why[400] = "";
		tf_loadout_lock_test::Run( pl, stage, rules, &ok, why, sizeof( why ));
		if( !ok )
			r.Fail( "%s", why );
	}
	else
	{
		ALERT( at_console, "tf_test_loadout: unknown stage '%s'\n", stage );
		return;
	}
	r.Print();
}
}

void TF_Loadout_RegisterTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_loadout", Cmd_f );
	tf_loadout_server::RegisterDevCvar();	// P15as.5: tf_dev_melee_only
}

#endif // TF_DEV_TESTS
