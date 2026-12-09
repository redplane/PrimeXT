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
#include "tf_player_grenade.h"
#include "weapons/tf_grenade.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_ammo.h"
#include "weapons/tf_grenade_weapon.h"
#include "weapons/tf_loadout.h"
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

int ItemCount( CBasePlayer *pl )
{
	int n = 0;
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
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

const char *kFull = "1,ak47,glock17,,m61,flashbang";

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

void Cmd_f( void )
{
	const char *rules = g_pGameRules->IsMultiplayer() ? "multiplayer" : "single-player";
	if( CMD_ARGC() < 3 )
	{
		ALERT( at_console, "usage: tf_test_loadout <client#> <full|partial|empty|strip|shared|pin|c4|reject|malformed|spam|carry|mid-action|map-equip|spectator|restore|bot|round-setup|round-report|round-c4|round-bot-setup|round-bot-report>\n" );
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

	if( !strcmp( stage, "full" ))
	{
		SetWire( pl, kFull );
		Respawn( pl );
		r.Check( ItemCount( pl ) == 4, UTIL_VarArgs( "carries %d items, not 4", ItemCount( pl )));
		r.Check( ActiveIs( pl, "weapon_ak47" ), "the AK-47 is not in hand" );
		r.Check( Reserve( pl, "weapon_ak47" ) == MaxCarry( "weapon_ak47" ) && MaxCarry( "weapon_ak47" ) > 0, "AK-47 reserve is not the full carry" );
		r.Check( Reserve( pl, "weapon_glock17" ) == MaxCarry( "weapon_glock17" ) && MaxCarry( "weapon_glock17" ) > 0, "Glock 17 reserve is not the full carry" );
		r.Check( Reserve( pl, "weapon_m61" ) == 2 && Reserve( pl, "weapon_flashbang" ) == 2, UTIL_VarArgs( "grenades %d + %d, not 2 + 2", Reserve( pl, "weapon_m61" ), Reserve( pl, "weapon_flashbang" )));
		r.Check( !Has( pl, "weapon_hkusp" ), "the HK USP default was given to a human" );
	}
	else if( !strcmp( stage, "partial" ))
	{
		SetWire( pl, "1,ak47,,,,flashbang" );
		Respawn( pl );
		r.Check( ItemCount( pl ) == 2 && Has( pl, "weapon_ak47" ) && Has( pl, "weapon_flashbang" ) && ActiveIs( pl, "weapon_ak47" ), UTIL_VarArgs( "carries %d items (want ak47 + flashbang, ak47 in hand)", ItemCount( pl )));
		r.Check( !Has( pl, "weapon_hkusp" ) && !Has( pl, "weapon_glock17" ), "something was given for the empty secondary" );
	}
	else if( !strcmp( stage, "empty" ))
	{
		pl->GiveNamedItem( "weapon_m4a1" );
		SetWire( pl, "" );
		Respawn( pl );
		r.Check( ItemCount( pl ) == 0 && !pl->m_pActiveItem, UTIL_VarArgs( "carries %d items, active=%s", ItemCount( pl ), pl->m_pActiveItem ? STRING( pl->m_pActiveItem->pev->classname ) : "none" ));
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
		r.Check( ItemCount( pl ) == 1 && Has( pl, "weapon_ak47" ), "the respawn did not leave exactly the loadout" );
		r.Check( CountEntities( "weaponbox" ) == boxes, UTIL_VarArgs( "weapon boxes %d -> %d: the strip dropped something", boxes, CountEntities( "weaponbox" )));
	}
	else if( !strcmp( stage, "shared" ))
	{
		SetWire( pl, "1,mac10,hkusp,,," );
		Respawn( pl );
		const int acp = MaxCarry( "weapon_mac10" );
		r.Check( ItemCount( pl ) == 2 && acp > 0 && MaxCarry( "weapon_hkusp" ) == acp && Reserve( pl, "weapon_mac10" ) == acp && Reserve( pl, "weapon_hkusp" ) == acp,
			UTIL_VarArgs( "shared .45 ACP reserve is %d (max %d)", Reserve( pl, "weapon_mac10" ), acp ));
	}
	else if( !strcmp( stage, "pin" ))
	{
		SetWire( pl, "1,,,,m61," );
		Respawn( pl );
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
			SetWire( pl, "1,ak47,glock17,,," );
			Equip( pl, "test" );
			r.Check( Has( pl, "weapon_c4" ) && Has( pl, "weapon_ak47" ) && Has( pl, "weapon_glock17" ) && ItemCount( pl ) == 3, UTIL_VarArgs( "carries %d items; the C4 must survive the strip", ItemCount( pl )));
			Respawn( pl );
			r.Check( Has( pl, "weapon_c4" ) && ItemCount( pl ) == 3, "the C4 did not survive a real spawn" );
			SetWire( pl, "" );
			Equip( pl, "test" );
			r.Check( ItemCount( pl ) == 1 && ActiveIs( pl, "weapon_c4" ), "with an empty loadout the kept C4 must be in hand" );
		}
	}
	else if( !strcmp( stage, "reject" ))
	{
		const int rejects = 4;
		SetWire( pl, "1,glock17,ak47,,flashbang,m61" );
		r.Check( TestParsed( pl ).rejectCount == rejects, UTIL_VarArgs( "%d rejects, not %d", TestParsed( pl ).rejectCount, rejects ));
		Respawn( pl );
		r.Check( ItemCount( pl ) == 0, UTIL_VarArgs( "carries %d items: a wrong-slot weapon was given", ItemCount( pl )));
	}
	else if( !strcmp( stage, "malformed" ))
	{
		char big[80];
		memset( big, 'a', 64 );
		big[64] = 0;
		TestResetLogLimit( pl );
		const int lines = TestRecvLines();
		SetWire( pl, big );
		r.Check( TestParsed( pl ).malformed == tf_loadout_choice::Malformed::TooLong, "64 characters is not reported as too long" );
		r.Check( TestRecvLines() == lines + 1, "malformed value did not log exactly one line" );
		Respawn( pl );
		r.Check( ItemCount( pl ) == 0, "a malformed loadout gave something" );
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
			const int want = c.slot == Slot::Primary ? 0 : c.slot == Slot::Secondary ? 1 : 3;
			r.Check( hud == want, UTIL_VarArgs( "%s: HUD slot %d, catalogue slot wants %d", c.classname, hud, want ));
			r.Check( MaxCarry( c.classname ) > 0, UTIL_VarArgs( "%s: no ammo type with a carry", c.classname ));
			if( c.slot == Slot::Explosive || c.slot == Slot::Flash )
				r.Check( MaxCarry( c.classname ) == 2, UTIL_VarArgs( "%s: grenade carry is %d, not 2", c.classname, MaxCarry( c.classname )));
		}
		r.Check( MaxCarry( "weapon_mac10" ) == MaxCarry( "weapon_hkusp" ) && MaxCarry( "weapon_mac10" ) > 0, "MAC-10 and USP do not share an ammo type" );
		pl->RemoveAllItems( FALSE );
	}
	else if( !strcmp( stage, "mid-action" ))
	{
		SetWire( pl, kFull );
		Respawn( pl );
		const int boxes = CountEntities( "weaponbox" );
		pl->SelectItem( "weapon_glock17", tf_weapon_switch::How::Holster );	// a holster is running (a pending switch)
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
			SetWire( pl, "1,ak47,glock17,,," );
			Respawn( pl );
			r.Check( Has( pl, "weapon_glock17" ) && !Has( pl, "weapon_hkusp" ) && ItemCount( pl ) == 2, "the loadout secondary did not replace the map's secondary" );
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
				want++;
				r.Check( Has( pl, pp.loadout.slot[s2]->classname ), UTIL_VarArgs( "%s is not carried", pp.loadout.slot[s2]->classname ));
				r.Check( Reserve( pl, pp.loadout.slot[s2]->classname ) == MaxCarry( pp.loadout.slot[s2]->classname ), UTIL_VarArgs( "%s: reserve is not the full carry", pp.loadout.slot[s2]->classname ));
			}
		ALERT( at_console, "TFLOADOUTTEST %s own: player=%d items=%s sent=%d weapons\n", rules, pl->entindex(), list, want );
		r.Check( ItemCount( pl ) == want, UTIL_VarArgs( "carries %d items, the client sent %d", ItemCount( pl ), want ));
	}
	else if( !strcmp( stage, "round-setup" ))
	{
		// the human has a pick-up and spent ammo; the host then restarts the round (tf_dev_round_restart) and runs round-report
		SetWire( pl, "1,,glock17,,m61,flashbang" );
		Equip( pl, "test" );
		pl->GiveNamedItem( "weapon_m4a1" );
		const int glockAmmo = pl->GetAmmoIndex( CBaseWeaponContext::ItemInfoArray[tf_weapon_registry::FindByClassname( "weapon_glock17" )->weaponId].pszAmmo1 );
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
		r.Check( Has( pl, "weapon_glock17" ) && Has( pl, "weapon_m61" ) && Has( pl, "weapon_flashbang" ), "the loadout is not complete" );
		r.Check( Reserve( pl, "weapon_glock17" ) == MaxCarry( "weapon_glock17" ), UTIL_VarArgs( "Glock reserve %d, not the full %d", Reserve( pl, "weapon_glock17" ), MaxCarry( "weapon_glock17" )));
		r.Check( Reserve( pl, "weapon_m61" ) == 2 && Reserve( pl, "weapon_flashbang" ) == 2, "the grenades are not back to 2 + 2" );
		r.Check( CountEntities( "weaponbox" ) <= g_boxesBefore, "a weapon box appeared (the strip dropped something)" );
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
		}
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
}

#endif // TF_DEV_TESTS
