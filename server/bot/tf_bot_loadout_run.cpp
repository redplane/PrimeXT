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
#include "tf_mode.h"
#include "weapons/tf_weapon_registry.h"
#include "tf_loadout_server.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_loadout.h"
#include "bot/tf_bot_combat.h"
#include "bot/tf_bot_manager.h"

using namespace tf_bot;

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
