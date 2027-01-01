/*
tf_vip_server.cpp - Tactical Force P15ba.2 / P15ba.3: the server side of the VIP (see tf_vip_server.h)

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
#include "tf_vip_rules.h"
#include "tf_ghost_server.h"
#include "tf_zombie_server.h"
#include "tf_gungame_server.h"
#include "tf_ghost_rules.h"
#include "tf_loadout_server.h"
#include "tf_magazines_server.h"
#include "tf_mode.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_ammo.h"
#include "weapons/tf_weapon_switch.h"
#include <string.h>
#include <stdio.h>

static_assert( tf_vip_rules::kNormalArmourCap == MAX_NORMAL_BATTERY, "the VIP rules' normal armour cap is the Half-Life battery cap" );

namespace tf_vip_server
{
static bool g_installed = false;
static bool g_missingLogged = false;
static int g_grantDepth = 0;

void NoteModel( bool installed )
{
	g_installed = installed;
	g_missingLogged = false;
}

bool ModelInstalled( void )
{
	return g_installed;
}

void LogModelMissingOnce( void )
{
	if( g_installed || g_missingLogged )
		return;
	g_missingLogged = true;
	ALERT( at_console, "TFVIP model missing path=%s (the VIP wears the Special Force model)\n", kModelPath );
}

GrantScope::GrantScope()
{
	g_grantDepth++;
}

GrantScope::~GrantScope()
{
	if( g_grantDepth > 0 )
		g_grantDepth--;
}

bool GrantActive( void )
{
	return g_grantDepth > 0;
}

static bool VipMode( CBasePlayer *pl )
{
	return pl && g_pGameRules && g_pGameRules->Mode() && g_pGameRules->Mode()->IsVip( pl );
}

bool RefusesPickup( CBasePlayer *pl, const char *what )
{
	if( !GrantActive() && tf_gungame_server::RefusesPickup( pl, what ))
		return true;	// P15cz.2 (D2.2): a Gun game player takes no gun, weapon box, armoury item or armour from the world
	if( !GrantActive() && tf_zombie_server::RefusesPickup( pl, what ))
		return true;	// P15ci.2 (D2.8): a zombie takes nothing from the world
	if( GrantActive() || !VipMode( pl ) || g_pGameRules->Mode()->AllowsWorldPickup( pl ))
		return false;
	static float s_next = 0.0f;
	if( gpGlobals->time >= s_next || gpGlobals->time < s_next - 5.0f )
	{
		s_next = gpGlobals->time + 1.0f;
		ALERT( at_console, "TFVIP pickup refused player=%d what=%s\n", pl->entindex(), what ? what : "" );
	}
	return true;
}

bool Banned( CBasePlayer *pl, int weaponId )
{
	return pl && weaponId > 0 && g_pGameRules && g_pGameRules->Mode() && g_pGameRules->Mode()->WeaponBanned( pl, weaponId );
}

bool PickupBanned( CBasePlayer *pl, int weaponId )
{
	return pl && weaponId > 0 && g_pGameRules && g_pGameRules->Mode() && g_pGameRules->Mode()->PickupBanned( pl, weaponId );
}

bool RefusesBanned( CBasePlayer *pl, int weaponId, const char *classname )
{
	if( !PickupBanned( pl, weaponId ))
		return false;
	if( tf_ghost_server::WeaponBanned( pl, weaponId ))	// P15cf.6 (D6.3), P15cg.4 (D4.4): a refusal by the Ghost rule has its own line
	{
		tf_ghost_server::LogPickupRefused( pl, classname );
		return true;
	}
	static float s_next = 0.0f;
	if( gpGlobals->time >= s_next || gpGlobals->time < s_next - 5.0f )
	{
		s_next = gpGlobals->time + 1.0f;
		if( g_pGameRules->Mode()->Kind() == tf_game_mode::Mode::HostageRescue )	// P15cm.7b (H48)
			ALERT( at_console, "TFLOADOUT hostage-ban refused player=%d weapon=%s via=pickup team=%d\n", pl->entindex(), classname ? classname : "", (int)pl->m_tfTeam );
		else
			ALERT( at_console, "TFVIP ban refused player=%d weapon=%s via=pickup\n", pl->entindex(), classname ? classname : "" );
	}
	return true;
}

int ApplyBan( CBasePlayer *pl, tf_loadout_choice::Loadout &l )
{
	if( !pl || !g_pGameRules || !g_pGameRules->Mode() )
		return 0;
	// the mode decides per weapon (the VIP is exempt); a catalogue row maps to its registry id by class name
	int cleared = 0;
	for( int s = 0; s < tf_loadout_choice::kSlotCount; s++ )
	{
		const tf_loadout_choice::Choice *c = l.slot[s];
		const tf_weapon_registry::WeaponEntry *we = c ? tf_weapon_registry::FindByClassname( c->classname ) : nullptr;
		if( !we || !Banned( pl, we->weaponId ))
			continue;
		l.slot[s] = nullptr;
		cleared++;
		const bool hostage = g_pGameRules->Mode()->Kind() == tf_game_mode::Mode::HostageRescue;	// P15cm.7b (H48)
		ALERT( at_console, "TFLOADOUT %s player=%d slot=%s weapon=%s\n", hostage ? "hostage-ban" : "vip-ban", pl->entindex(), tf_loadout_choice::SlotName( (tf_loadout_choice::Slot)s ), c->classname );
		if( !( pl->pev->flags & FL_FAKECLIENT ))
			ClientPrint( pl->pev, HUD_PRINTTALK, UTIL_VarArgs( hostage ? "Not allowed in a hostage round: %s\n" : "Not allowed on as_ maps: %s\n", c->displayName ));
	}
	return cleared;
}

bool RefusesDrop( CBasePlayer *pl, const char *what )
{
	if( tf_gungame_server::RefusesDrop( pl, what ))
		return true;	// P15cz.2 (D2.4): nothing is dropped in a Gun game match
	if( !VipMode( pl ) || g_pGameRules->Mode()->AllowsDrop( pl ))
		return false;
	static float s_next = 0.0f;
	if( gpGlobals->time >= s_next || gpGlobals->time < s_next - 5.0f )
	{
		s_next = gpGlobals->time + 1.0f;
		ALERT( at_console, "TFVIP drop refused player=%d weapon=%s\n", pl->entindex(), what ? what : "" );
	}
	return true;
}

static int ReserveOf( CBasePlayer *pl, const char *classname )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( classname );
	if( !e )
		return 0;
	const char *ammoName = CBaseWeaponContext::ItemInfoArray[e->weaponId].pszAmmo1;
	const int idx = ammoName ? CBasePlayer::GetAmmoIndex( ammoName ) : -1;
	return idx >= 0 ? pl->AmmoInventory( idx ) : 0;
}

static bool Holds( CBasePlayer *pl, const char *classname )
{
	return pl->HasNamedPlayerItem( classname ) ? true : false;
}

void EquipKit( CBasePlayer *pl, const char *why )
{
	if( !pl )
		return;
	const bool profileIgnored = pl->m_tfLoadout.raw[0] != 0 && !FBitSet( pl->pev->flags, FL_FAKECLIENT );
	tf_loadout_server::Strip( pl, why ? why : "spawn" );
	tf_magazines_server::BeginEquip( pl );	// P15cr.2: a human VIP's Deagle brings its spare magazines too (a bot keeps the full reserve)
	tf_magazines_server::EquipScope magScope( pl );

	char given[256] = "";
	const char *shieldSkipped = nullptr;
	{
		GrantScope grant;
		for( int i = 0; i < tf_vip_rules::KitCount(); i++ )
		{
			const tf_vip_rules::KitItem &k = tf_vip_rules::KitAt( i );
			if( !tf_ghost_rules::VipKitRowKept( k.classname, tf_ghost_server::MatchOn()))	// P15cg.4 (D4.6): no shield in the VIP kit of a Ghost match
			{
				shieldSkipped = k.classname;
				continue;
			}
			if( !pl->TF_GiveNewItem( k.classname, false, k.grenadeCount ) && !Holds( pl, k.classname ))
			{
				ALERT( at_console, "TFVIP kit give-failed player=%d weapon=%s\n", pl->entindex(), k.classname );
				continue;
			}
			if( k.fullReserve )
				tf_loadout_server::TopUpReserve( pl, k.classname );
			if( given[0] )
				strncat( given, ",", sizeof( given ) - strlen( given ) - 1 );
			strncat( given, k.classname, sizeof( given ) - strlen( given ) - 1 );
		}
	}
	if( tf_ammo_packs::GivenAtSpawn( false, true ))	// P15cu.7 (human 2026-12-30): the VIP carries the pack rounds he bought, on top of his fixed kit (a bot has no profile: none)
		tf_magazines_server::GivePacks( pl, pl->m_tfLoadout.parsed.loadout.packs );
	tf_magazines_server::LogSpawn( pl );
	if( Holds( pl, tf_vip_rules::kKitInHand ))
		pl->SelectItem( tf_vip_rules::kKitInHand, tf_weapon_switch::How::Instant );
	pl->pev->armorvalue = (float)tf_vip_rules::kVipArmour;
	pl->m_iTfArmorKind = (int)tf_loadout_choice::ArmorKind::KevlarHelmet;	// P15bv.3 (Q-VIP, human 2026-12-16): the VIP's 200 armour includes a helmet

	if( shieldSkipped )
		ALERT( at_console, "TFGHOST equip player=%d team=sf kept=%s removed=%s why=vip-kit\n", pl->entindex(), given, shieldSkipped );
	ALERT( at_console, "TFVIP kit player=%d why=%s given=%s deagle-reserve=%d m61=%d flashbang=%d armour=%d active=%s profile-ignored=%d\n", pl->entindex(), why ? why : "spawn", given,
		ReserveOf( pl, "weapon_deagle" ), ReserveOf( pl, "weapon_m61" ), ReserveOf( pl, "weapon_flashbang" ), (int)pl->pev->armorvalue,
		pl->m_pActiveItem ? STRING( pl->m_pActiveItem->pev->classname ) : "none", profileIgnored ? 1 : 0 );
}
}
