/*
tf_bot_loadout_run.cpp - Tactical Force P15o phase D: the bot's round primary and its unlimited reserve (CTfBot members)
A bot's primary is stripped at every round start (it is not dropped: no weaponbox) and a new one is rolled by the bot's class and preference
(design 6.10). The controller keeps at least one magazine of reserve for every carried weapon (6.9.3). Only the controller touches the ammo:
the weapon code and the human player's ammo are unchanged.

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
#include "tf_vip_server.h"
#include "tf_ghost_server.h"
#include "tf_mode.h"
#include "weapons/tf_weapon_registry.h"
#include "tf_loadout_server.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_loadout.h"
#include "bot/tf_bot_combat.h"
#include "bot/tf_bot_manager.h"

#include "weapons/hk_usp.h"
#include "weapons/tmp.h"

using namespace tf_bot;

#ifdef TF_DEV_TESTS
static cvar_t tf_bot_secondary_roll = { "tf_bot_secondary_roll", "-1", 0 };	// P15bn.1, test build: a fixed secondary roll (-1 = random)
#endif

namespace
{
// the primary pool: every registry row of an installed rifle-type class (the C4, the pistols and the equipment are not primaries)
void BuildPool( PrimaryPool &pool, CBasePlayer *pl, int &banned )
{
	pool.count = 0;
	banned = 0;
	for( int i = 0; i < tf_weapon_registry::Count() && pool.count < kPoolMax; i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		using WC = tf_weapon_registry::WeaponClass;
		if( e.weaponClass == WC::Shotgun || e.weaponClass == WC::Rifle || e.weaponClass == WC::MarksmanRifle || e.weaponClass == WC::SniperRifle || e.weaponClass == WC::SubmachineGun )
		{
			if( tf_vip_server::Banned( pl, e.weaponId ))	// P15ba.4: a VIP round bans the sniper rifles (the Sniper class rolls another primary)
			{
				banned++;
				continue;
			}
			pool.ids[pool.count++] = e.weaponId;
		}
	}
}
}

void CTfBot::GiveRolledPrimary( CBasePlayer *pl, const char *why )
{
	if( tf_ghost_server::IsGhostTeam( pl ))	// P15cf.6 (D6.4): a Rebel bot of a Ghost match carries no gun
	{
		ALERT( at_console, "TFBOT loadout slot=%d skipped why=ghost\n", m_index );
		return;
	}
	PrimaryPool pool;
	int banned = 0;
	BuildPool( pool, pl, banned );
	if( banned > 0 && ( !g_pGameRules || !g_pGameRules->Mode() || !g_pGameRules->Mode()->IsVip( pl )))
	{
		static int s_lastRound = -1;
		tf_bot::MissionFacts mf;
		g_pGameRules->Mode()->GetMissionFacts( mf );
		if( mf.round != s_lastRound )
		{
			s_lastRound = mf.round;
			ALERT( at_console, "TFBOT loadout pool vip-ban removed=%d\n", banned );
		}
	}
	bool preferred = false;
	const float rollPref = RANDOM_FLOAT( 0.0f, 0.9999f ), rollPick = RANDOM_FLOAT( 0.0f, 0.9999f );
	const int id = RollPrimary( m_class, m_pref, pool, rollPref, rollPick, preferred );
	const tf_weapon_registry::WeaponEntry *we = id >= 0 ? tf_weapon_registry::FindById( id ) : nullptr;
	if( !we || !pl->IsAlive())
		return;
	if( g_pGameRules && g_pGameRules->Mode() && g_pGameRules->Mode()->IsVip( pl ))	// P15ba.3 (D3): the VIP kit is fixed
	{
		ALERT( at_console, "TFBOT loadout slot=%d skipped why=vip\n", m_index );
		return;
	}
	if( tf_loadout_server::CurrentMapRule() == tf_map_loadout::MapRule::MeleeOnly )	// P15as.5: fy_ / aim_ maps give only the knife
	{
		ALERT( at_console, "TFBOT loadout slot=%d skipped why=melee-only-map\n", m_index );
		return;
	}

	// the old primary is removed without a drop (like the C4 at the round start): the HUD slot 1 items
	char stripped[32] = "none";
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
	{
		CBasePlayerItem *next = nullptr;
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = next )
		{
			next = it->m_pNext;
			const int wid = it->iWeaponID();
			if( it->TF_IsBomb() || wid <= 0 || wid >= MAX_WEAPONS || CBaseWeaponContext::ItemInfoArray[wid].iSlot != 0 )
				continue;
			strncpy( stripped, STRING( it->pev->classname ), sizeof( stripped ) - 1 );
			stripped[sizeof( stripped ) - 1] = 0;
			if( g_pGameRules && pl->m_pActiveItem == it )
				g_pGameRules->GetNextBestWeapon( pl, it );
			pl->RemovePlayerItem( it );
			it->Kill();
		}
	}
	pl->GiveNamedItem( we->classname );
	{	// P15t: the new primary gets its 1 or 2 magazines of reserve (the next RefillReserve frame)
		CBasePlayerItem *ni = nullptr;
		for( int t = 0; t < MAX_ITEM_TYPES && !ni; t++ )
			for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
				if( !strcmp( STRING( it->pev->classname ), we->classname )) { ni = it; break; }
		const int nai = ni ? ni->PrimaryAmmoIndex() : -1;
		if( nai >= 0 && nai < 64 )
			m_reserveInit &= ~( 1ULL << nai );
	}
	pl->SelectItem( we->classname, tf_weapon_switch::How::Instant );	// P15p (Q-P2): the round loadout never holsters
	ALERT( at_console, "TFBOT loadout slot=%d class=%s p=%.0f roll=%.2f preferred=%d weapon=%s stripped=%s why=%s\n", m_index, ClassName( m_class ), m_pref, rollPref, preferred ? 1 : 0, we->classname, stripped, why ? why : "" );
}

// P15bn.1 (human 2026-12-16): the bot secondary is the HK USP or, with kTmpSecondaryChance, the TMP. The old HUD-slot-2 item goes without a drop; the
// weapon in hand changes only when it was the removed one (a primary or the shield stays in hand).
void CTfBot::GiveRolledSecondary( CBasePlayer *pl, const char *why )
{
	if( !pl || !pl->IsAlive())
	{
		ALERT( at_console, "TFBOT loadout-secondary slot=%d skipped why=dead\n", m_index );
		return;
	}
	if( tf_ghost_server::IsGhostTeam( pl ))		// P15cf.6 (D6.4): a Rebel bot of a Ghost match carries no gun
	{
		ALERT( at_console, "TFBOT loadout-secondary slot=%d skipped why=ghost\n", m_index );
		return;
	}
	if( g_pGameRules && g_pGameRules->Mode() && g_pGameRules->Mode()->IsVip( pl ))		// the VIP kit is fixed (P15ba.3)
	{
		ALERT( at_console, "TFBOT loadout-secondary slot=%d skipped why=vip\n", m_index );
		return;
	}
	if( tf_loadout_server::CurrentMapRule() == tf_map_loadout::MapRule::MeleeOnly )
	{
		ALERT( at_console, "TFBOT loadout-secondary slot=%d skipped why=melee-only-map\n", m_index );
		return;
	}
	float roll = RANDOM_FLOAT( 0.0f, 0.9999f );
#ifdef TF_DEV_TESTS
	if( tf_bot_secondary_roll.value >= 0.0f )
		roll = tf_bot_secondary_roll.value;
#endif
	const int id = RollSecondary( roll );
	const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindById( id );
	if( !we )
		return;
	char stripped[32] = "none";
	bool wasActive = false, has = false;
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
	{
		CBasePlayerItem *next = nullptr;
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = next )
		{
			next = it->m_pNext;
			const int wid = it->iWeaponID();
			if( it->TF_IsBomb() || wid <= 0 || wid >= MAX_WEAPONS || CBaseWeaponContext::ItemInfoArray[wid].iSlot != 1 )
				continue;
			if( wid == id )
			{
				has = true;
				continue;
			}
			strncpy( stripped, STRING( it->pev->classname ), sizeof( stripped ) - 1 );
			stripped[sizeof( stripped ) - 1] = 0;
			if( pl->m_pActiveItem == it )
			{
				wasActive = true;
				if( g_pGameRules )
					g_pGameRules->GetNextBestWeapon( pl, it );
			}
			pl->RemovePlayerItem( it );
			it->Kill();
		}
	}
	if( !has )
	{
		pl->GiveNamedItem( we->classname );
		CBasePlayerItem *ni = nullptr;
		for( int t = 0; t < MAX_ITEM_TYPES && !ni; t++ )
			for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
				if( !strcmp( STRING( it->pev->classname ), we->classname )) { ni = it; break; }
		const int nai = ni ? ni->PrimaryAmmoIndex() : -1;
		if( nai >= 0 && nai < 64 )
			m_reserveInit &= ~( 1ULL << nai );		// P15t: its reserve is topped up on the next RefillReserve frame
		if( wasActive )
			pl->SelectItem( we->classname, tf_weapon_switch::How::Instant );
	}
	ALERT( at_console, "TFBOT loadout-secondary slot=%d roll=%.2f weapon=%s stripped=%s why=%s\n", m_index, roll, we->classname, stripped, why ? why : "" );
}

// P15bb.6 (D4): the shield kit: the HUD-slot-1 items go without a drop, the ballistic shield is given and selected (it starts raised); the pistol and the knife stay
void CTfBot::GiveShieldKit( CBasePlayer *pl, const char *why )
{
	if( !pl || !pl->IsAlive())
		return;
	if( g_pGameRules && g_pGameRules->Mode() && g_pGameRules->Mode()->IsVip( pl ))
		return;		// the VIP kit is fixed (P15ba.3)
	char stripped[32] = "none";
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
	{
		CBasePlayerItem *next = nullptr;
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = next )
		{
			next = it->m_pNext;
			const int wid = it->iWeaponID();
			if( it->TF_IsBomb() || wid <= 0 || wid >= MAX_WEAPONS || CBaseWeaponContext::ItemInfoArray[wid].iSlot != 0 )
				continue;
			if( !strcmp( STRING( it->pev->classname ), "weapon_ballisticshield" ))
				continue;		// already carrying one
			strncpy( stripped, STRING( it->pev->classname ), sizeof( stripped ) - 1 );
			stripped[sizeof( stripped ) - 1] = 0;
			if( g_pGameRules && pl->m_pActiveItem == it )
				g_pGameRules->GetNextBestWeapon( pl, it );
			pl->RemovePlayerItem( it );
			it->Kill();
		}
	}
	if( !pl->HasNamedPlayerItem( "weapon_ballisticshield" ))
	{
		tf_vip_server::GrantScope grant;		// the bot-shield rule (P15az.5 D12) lets this server give through
		pl->GiveNamedItem( "weapon_ballisticshield" );
	}
	m_hadShield = true;
	pl->SelectItem( "weapon_ballisticshield", tf_weapon_switch::How::Instant );
	ALERT( at_console, "TFBOT loadout slot=%d class=%s shield=1 stripped=%s why=%s\n", m_index, ClassName( m_class ), stripped, why ? why : "" );
}

// P15cj.1 (D6): a ghost bot carries the ballistic shield on its back: given inside the bot grant (the Rebel shield rule allows it where the map does), never left selected: the knife stays in hand
void CTfBot::GiveGhostShieldKit( CBasePlayer *pl, const char *why )
{
	if( !pl || !pl->IsAlive())
		return;
	if( !pl->HasNamedPlayerItem( "weapon_ballisticshield" ))
	{
		tf_vip_server::GrantScope grant;
		pl->GiveNamedItem( "weapon_ballisticshield" );
	}
	m_hadShield = true;
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
		{
			const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindById( it->iWeaponID());
			if( we && we->weaponClass == tf_weapon_registry::WeaponClass::Melee )
			{
				pl->SelectItem( STRING( it->pev->classname ), tf_weapon_switch::How::Instant );
				ALERT( at_console, "TFBOT loadout slot=%d class=%s shield=1 ghost=1 why=%s\n", m_index, ClassName( m_class ), why ? why : "" );
				return;
			}
		}
}

void CTfBot::RemoveGhostShield( CBasePlayer *pl, const char *why )
{
	if( !pl || !pl->IsAlive() || !pl->HasNamedPlayerItem( "weapon_ballisticshield" ))
		return;
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
	{
		CBasePlayerItem *next = nullptr;
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = next )
		{
			next = it->m_pNext;
			if( strcmp( STRING( it->pev->classname ), "weapon_ballisticshield" ))
				continue;
			if( pl->m_pActiveItem == it && g_pGameRules )
				g_pGameRules->GetNextBestWeapon( pl, it );
			pl->RemovePlayerItem( it );
			it->Kill();
		}
	}
	m_hadShield = false;
	m_shieldUp = false;
	ALERT( at_console, "TFBOT loadout slot=%d class=%s shield=0 ghost=1 why=%s note=not-drawn\n", m_index, ClassName( m_class ), why ? why : "" );
}

void CTfBot::LogGhostEquip( CBasePlayer *pl, const char *why )
{
	if( !pl )
		return;
	const bool shield = pl->HasNamedPlayerItem( "weapon_ballisticshield" ) ? true : false;
	const tf_bot::GhostShieldStyle style = tf_bot::GhostShieldStyleFor( shield, m_personality );
	ALERT( at_console, "TFGHOST bot-equip slot=%d shield=%d flash=%d trait=%s style=%s why=%s\n", m_index, shield ? 1 : 0, GrenadeCount( pl, tf_bot::GrenadeKind::Flash ), tf_bot::TraitName( m_personality ),
		tf_bot::GhostShieldStyleName( style ), why ? why : "" );
}

bool CTfBot::ShieldCarrier( void ) const
{
	CBasePlayer *pl = Player();
	return pl && pl->IsAlive() && pl->HasNamedPlayerItem( "weapon_ballisticshield" );
}

void CTfBot::RefillReserve( bool enabled )
{
	CBasePlayer *pl = Player();
	if( !enabled || !pl || !pl->IsAlive())
		return;
	const bool vip = g_pGameRules && g_pGameRules->Mode() && g_pGameRules->Mode()->IsVip( pl );
	unsigned long long seen = 0;	// each ammo type once per call, the primary first (a shared type, 45acp: sized from the primary's magazine)
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
		{
			const int ai = it->PrimaryAmmoIndex();
			if( ai < 0 || ai >= MAX_AMMO_SLOTS || ai >= 64 || it->TF_IsBomb() || ( seen & ( 1ULL << ai )))
				continue;		// no ammo type (the C4 and other equipment), or the type was handled
			seen |= 1ULL << ai;
			if( vip )
				m_reserveInit |= 1ULL << ai;	// P15ba.3: the VIP keeps the kit's full reserve (the spawn clamp to 1 or 2 magazines is for the rolled loadout); only an empty reserve is refilled
			const int magazines = RANDOM_LONG( 1, 2 );
			const int before = pl->m_rgAmmo[ai];
			int after = before;
			const char *what = "refill";
			if( !( m_reserveInit & ( 1ULL << ai )))
			{
				m_reserveInit |= 1ULL << ai;
				after = BotSpawnReserve( before, it->iMaxClip(), it->iMaxAmmo1(), enabled, magazines );
				what = "spawn";
			}
			else
				after = BotReserveRefill( before, it->iMaxClip(), it->iMaxAmmo1(), enabled, magazines );
			if( after != before )
			{
				pl->m_rgAmmo[ai] = after;
				ALERT( at_aiconsole, "TFBOT reserve %s slot=%d weapon=%s magazines=%d reserve=%d (was %d)\n", what, m_index, STRING( it->pev->classname ), magazines, after, before );
			}
		}
}

void CTfBot::ResetLife( void )
{
	m_ammoLoggedN = 0;
	m_reserveInit = 0;
	m_lowOccur = m_lowRolled = m_lowWon = m_coverReload = false;
	m_ammoAction = AmmoAction::None;
	m_lpActive = m_lpDropped = false;
	m_lsLostFor = -1.0f;
	m_lsDone = m_lsFiring = false;
	m_lsRounds = 0;
	m_lsClip = -1;
}

#ifdef TF_DEV_TESTS
// tf_test_bot_secondary: P15bn.1. For the first living non-VIP bot: roll 0 -> the TMP, no USP, no weaponbox made, the weapon in hand unchanged; roll 0.9 -> the USP, no TMP
namespace
{
int WeaponBoxCount( void )
{
	int n = 0;
	for( CBaseEntity *e = UTIL_FindEntityByClassname( nullptr, "weaponbox" ); e; e = UTIL_FindEntityByClassname( e, "weaponbox" ))
		n++;
	return n;
}
void Cmd_TestBotSecondary_f( void )
{
	CBasePlayer *pl = nullptr;
	CTfBot *bot = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients && !bot; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		CTfBot *b = tf_bot_manager::Find( i );
		if( p && b && p->IsAlive() && !( g_pGameRules && g_pGameRules->Mode() && g_pGameRules->Mode()->IsVip( p )))
		{
			pl = p;
			bot = b;
		}
	}
	int passed = 0, failed = 0;
	auto check = [&]( bool ok, const char *what ) { ( ok ? passed : failed )++; ALERT( at_console, "TFBOTSEC %s %s\n", ok ? "PASS" : "FAIL", what ); };
	if( !bot )
	{
		ALERT( at_console, "tf_test_bot_secondary: no living non-VIP bot\n" );
		return;
	}
	if( tf_loadout_server::CurrentMapRule() == tf_map_loadout::MapRule::MeleeOnly )
	{
		bot->GiveRolledSecondary( pl, "test" );		// logs skipped why=melee-only-map
		check( !pl->HasNamedPlayerItem( "weapon_tmp" ), "melee-only map: no TMP given" );
		ALERT( at_console, "TFBOTSEC passed=%d failed=%d\n", passed, failed );
		return;
	}
	CBasePlayerItem *before = pl->m_pActiveItem;
	const int boxes = WeaponBoxCount();
	const float keep = tf_bot_secondary_roll.value;
	tf_bot_secondary_roll.value = 0.0f;
	bot->GiveRolledSecondary( pl, "test" );
	check( pl->HasNamedPlayerItem( "weapon_tmp" ), "roll 0: the bot carries the TMP" );
	check( !pl->HasNamedPlayerItem( "weapon_hkusp" ), "roll 0: no HK USP" );
	check( WeaponBoxCount() == boxes, "roll 0: no weaponbox was made" );
	check( before == nullptr || pl->m_pActiveItem == before || FStrEq( STRING( before->pev->classname ), "weapon_hkusp" ), "roll 0: the weapon in hand is unchanged (or the TMP when the USP was in hand)" );
	tf_bot_secondary_roll.value = 0.9f;
	bot->GiveRolledSecondary( pl, "test" );
	check( pl->HasNamedPlayerItem( "weapon_hkusp" ), "roll 0.9: the bot carries the HK USP" );
	check( !pl->HasNamedPlayerItem( "weapon_tmp" ), "roll 0.9: no TMP" );
	check( WeaponBoxCount() == boxes, "roll 0.9: no weaponbox was made" );
	tf_bot_secondary_roll.value = keep;
	ALERT( at_console, "TFBOTSEC passed=%d failed=%d\n", passed, failed );
}
}
#endif

void TF_Bot_RegisterSecondaryTest( void )
{
#ifdef TF_DEV_TESTS
	CVAR_REGISTER( &tf_bot_secondary_roll );
	g_engfuncs.pfnAddServerCommand( "tf_test_bot_secondary", Cmd_TestBotSecondary_f );
#endif
}
