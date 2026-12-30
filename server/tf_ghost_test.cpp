/*
tf_ghost_test.cpp - Tactical Force P15cf.6: tf_test_ghost (test build only)
  tf_test_ghost equip [client#]   the equipment of every living player (or one): Rebel human / Rebel bot / Special Force
  tf_test_ghost view              (P15cf.7) a still ghost is not sent to Special Force, the opacity per state, the Rebel view, no shadow, the radar
  tf_test_ghost viewmodel         (P15cg.3) the view model code of a ghost (still 1, walk 14, run 27, strike 27) and a Special Force player (0)
  tf_test_ghost speed             (P15cf.8) maxspeed and the tfgh key of every player against the ghost speed rule
  tf_test_ghost bombround <a|b|real> [defuse|explode|sfdead]  (P15cl.1) a planted bomb decides the round with every ghost dead
  tf_test_ghost backstab <ghost#> <Special Force#> <front|behind|arc>  (P15cu.5) the ghost knife (slash and full stab) from the front, from behind and at 30 / 44 / 46 / 90 degrees off behind
  tf_test_ghost armour [n]        (P15cu.3) n spawns of a ghost bot: the ordinary bot armour rule (hard / expert always, easy / normal 50-90 %), never a shield
  tf_test_ghost equip [client#] [none|kevlar|kevlar-helmet]  (P15cu.3) the optional armour is the one the loadout of that Rebel must give
  tf_test_ghost sfsniper [client#]  (P15cu.4) a Special Force human with a sniper Primary: cleared at spawn, one chat note per map; sfbots: no Special Force bot carries or may take a sniper or a shield
  tf_test_ghost pickup <client#>  a Rebel touches a dropped AK-47, a weaponbox, an armoury AWP, an M61, a flashbang, a shield and the C4 (each pick-up is the real touch path)
P15cf.7 and P15cf.8 add sub-commands. Lines: TFGHOSTTEST ok|FAIL <what>, and "tf_test_ghost: n passed, m failed".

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
#include "tf_ghost_server.h"
#include "tf_vip_rules.h"
#include "tf_vip_server.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot.h"
#include "tf_player_grenade.h"
#include "weapons/flashbang.h"
#include "tf_spectate.h"
#include "tf_ghost_rules.h"
#include "tf_bomb.h"
#include "entities/tf_planted_c4.h"
#include "tf_round_rules.h"
#include "tf_teams.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_grenade.h"
#include "weapons/flashbang.h"
#include "tf_radar.h"
#include "weapons/tf_speed.h"
#include "tf_viewmodel_opacity.h"
#include "tf_player_melee.h"
#include "weapons/tf_melee.h"
#include "weapons/knife.h"
#include "tf_loadout_choice.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace
{
int g_passed, g_failed;

void Check( bool ok, const char *fmt, ... )
{
	char buf[256];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	if( ok ) g_passed++; else g_failed++;
	ALERT( at_console, "TFGHOSTTEST %s %s\n", ok ? "ok" : "FAIL", buf );
}

CBasePlayer *PlayerAt( int i )
{
	CBasePlayer *p = i > 0 ? (CBasePlayer *)UTIL_PlayerByIndex( i ) : nullptr;
	return p && p->IsPlayer() ? p : nullptr;
}

bool IsGun( tf_weapon_registry::WeaponClass c )
{
	using WC = tf_weapon_registry::WeaponClass;
	return c == WC::Pistol || c == WC::Shotgun || c == WC::Rifle || c == WC::MarksmanRifle || c == WC::SniperRifle || c == WC::SubmachineGun;
}

struct Carry { int guns, frags, flash, shield, knife, c4, others, snipers; char list[256]; };

Carry Inventory( CBasePlayer *pl )
{
	Carry c = {};
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
		{
			const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindById( it->iWeaponID());
			const char *name = STRING( it->pev->classname );
			if( c.list[0] )
				strncat( c.list, ",", sizeof( c.list ) - strlen( c.list ) - 1 );
			strncat( c.list, name, sizeof( c.list ) - strlen( c.list ) - 1 );
			using WC = tf_weapon_registry::WeaponClass;
			if( !we ) { c.others++; continue; }
			const tf_grenade::Def *gd = tf_grenade::DefFor( we->weaponId );
			if( we->weaponClass == WC::SniperRifle || we->weaponClass == WC::MarksmanRifle ) c.snipers++;	// P15cu.4
			if( IsGun( we->weaponClass )) c.guns++;
			else if( we->weaponClass == WC::Grenade && gd && gd->blastKind == tf_grenade::BlastKind::Frag ) c.frags++;
			else if( we->weaponClass == WC::Grenade ) c.flash++;
			else if( we->weaponClass == WC::Shield ) c.shield++;
			else if( we->weaponClass == WC::Melee ) c.knife++;
			else if( we->weaponClass == WC::Equipment ) c.c4++;
			else c.others++;
		}
	return c;
}

int FlashCount( CBasePlayer *pl )
{
	const tf_grenade::Def *d = tf_grenade::DefFor( WEAPON_FLASHBANG );
	const int idx = d ? CBasePlayer::GetAmmoIndex( d->ammoName ) : -1;
	return idx >= 0 ? pl->AmmoInventory( idx ) : 0;
}

bool IsBot( CBasePlayer *pl ) { return ( pl->pev->flags & FL_FAKECLIENT ) != 0; }

bool IsVipPlayer( CBasePlayer *pl ) { return pl && tf_mode::Active() && tf_mode::Active()->IsVip( pl ); }	// P15cu.4: the VIP (a bot too) keeps the shield of his fixed kit in a Ghost match

const char *ArmourName( CBasePlayer *pl )
{
	if( pl->pev->armorvalue <= 0.0f )
		return "none";
	return tf_loadout_choice::ArmorKindName( (tf_loadout_choice::ArmorKind)pl->m_iTfArmorKind );
}

void EquipOne( CBasePlayer *pl, const char *wantArmour = nullptr )
{
	const bool ghostTeam = tf_ghost_server::IsGhostTeam( pl );
	const bool bot = IsBot( pl );
	const Carry c = Inventory( pl );
	const int n = pl->entindex();
	const char *kind = ghostTeam ? ( bot ? "rebel-bot" : "rebel-human" ) : ( bot ? "special-force-bot" : "special-force-human" );
	ALERT( at_console, "TFGHOSTTEST equip player=%d kind=%s guns=%d frags=%d flash=%d flashAmmo=%d shield=%d knife=%d c4=%d armour=%d items=%s\n", n, kind, c.guns, c.frags, c.flash, FlashCount( pl ), c.shield, c.knife, c.c4,
		(int)pl->pev->armorvalue, c.list );
	if( !pl->IsAlive())
		return;
	if( ghostTeam )
	{
		Check( c.guns == 0 && c.frags == 0 && c.others == 0, "%s %d carries no gun, no explosive grenade, no tool", kind, n );
		Check( c.knife >= 1, "%s %d carries the knife", kind, n );
		Check( c.shield == 0, "%s %d carries no shield, on any map (P15cu.3, shield=%d)", kind, n, c.shield );	// P15cu.3 (Q7)
		ALERT( at_console, "TFGHOSTTEST equip-armour player=%d kind=%s armour=%s value=%d\n", n, kind, ArmourName( pl ), (int)pl->pev->armorvalue );
		Check(( (int)pl->pev->armorvalue > 0 ) == ( pl->m_iTfArmorKind != (int)tf_loadout_choice::ArmorKind::None ), "%s %d: the armour value and the armour kind agree (%d, kind %d)", kind, n, (int)pl->pev->armorvalue, pl->m_iTfArmorKind );
		if( wantArmour )
			Check( !strcmp( ArmourName( pl ), wantArmour ), "%s %d wears the armour of his loadout: %s (wanted %s)", kind, n, ArmourName( pl ), wantArmour );
		const bool hostageRound = g_pGameRules && g_pGameRules->Mode() && g_pGameRules->Mode()->Kind() == tf_game_mode::Mode::HostageRescue;	// P15cq.1: the flashbang is cleared from a Rebel's kit in a hostage round (cs_ maps)
		if( bot && hostageRound )
			Check( c.guns == 0 && c.shield == 0, "%s %d (hostage round on this map): no gun and no shield, the flashbang is banned by the hostage rule (flash=%d)", kind, n, FlashCount( pl ));
		else if( bot )	// P15cj.1: a bot carries the knife and its flashbang only; P15cu.3: its armour is the ordinary bot rule
			Check( FlashCount( pl ) == tf_ghost_rules::kGhostBotFlashbangs && c.flash == 1, "%s %d carries exactly %d flashbang (flash=%d)", kind, n, tf_ghost_rules::kGhostBotFlashbangs, FlashCount( pl ));
	}
	else
	{
		Check( c.guns >= 1 || c.shield >= 1, "%s %d keeps his normal loadout (guns=%d shield=%d)", kind, n, c.guns, c.shield );
		if( tf_ghost_server::MatchOn())	// P15cu.4 (D4.1, D4.6): the Special Force carry no sniper or marksman rifle in a Ghost match; a bot carries no shield either, a human may
		{
			Check( c.snipers == 0, "%s %d carries no sniper or marksman rifle in a Ghost match (snipers=%d)", kind, n, c.snipers );
			if( bot )
				Check( c.shield == ( IsVipPlayer( pl ) ? 1 : 0 ), "%s %d carries no shield (the bot rule, Q7a; the VIP bot keeps his kit's shield; shield=%d)", kind, n, c.shield );
			if( !bot )
				Check( (int)pl->pev->armorvalue > 0, "%s %d keeps his armour (%d)", kind, n, (int)pl->pev->armorvalue );
		}
	}
}

void CmdEquip( void )
{
	if( CMD_ARGC() <= 2 )	// P15cg.4 (D4.5): no Special Force bot carries a shield in a Ghost match
	{
		int eligible = 0, vipShields = 0;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )	// P15cu.4 (D4.5): the VIP bot of an as_ map carries the shield of his fixed kit; every other Special Force bot none
			if( CBasePlayer *p = PlayerAt( i ))
				if( p->IsAlive() && IsBot( p ) && IsVipPlayer( p ) && p->HasNamedPlayerItem( "weapon_ballisticshield" ))
					vipShields++;
		const int carriers = tf_bot_manager::ShieldCarriersOf( 2, &eligible ), drawn = tf_bot_manager::ShieldCountOf( 2 );
		Check( carriers == vipShields && drawn <= vipShields, "no Special Force bot is a shield carrier in a Ghost match, but for the VIP's kit (carriers %d, drawn count %d, eligible bots %d, VIP shields %d)", carriers, drawn, eligible, vipShields );
	}
	if( CMD_ARGC() > 2 )
	{
		CBasePlayer *p = PlayerAt( atoi( CMD_ARGV( 2 )));
		if( !p ) { Check( false, "no such client" ); return; }
		EquipOne( p, CMD_ARGC() > 3 ? CMD_ARGV( 3 ) : nullptr );
		return;
	}
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
		if( CBasePlayer *p = PlayerAt( i ))
			EquipOne( p );
}

// give by the real touch path (GiveNamedItem spawns the item at the player and touches it), return whether he carries it afterwards
bool Touch( CBasePlayer *pl, const char *classname )
{
	if( pl->HasNamedPlayerItem( classname ))
		return false;	// the caller removes it first
	pl->GiveNamedItem( classname );
	const bool got = pl->HasNamedPlayerItem( classname ) ? true : false;
	// a refused item stays on the floor at his feet: clear it
	for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, classname )) != nullptr; )
		if( !e->pev->owner )
			UTIL_Remove( e );
	return got;
}

void RemoveClass( CBasePlayer *pl, const char *classname )
{
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t], *next = nullptr; it; it = next )
		{
			next = it->m_pNext;
			if( !strcmp( STRING( it->pev->classname ), classname ))
			{
				if( pl->m_pActiveItem == it && g_pGameRules )
					g_pGameRules->GetNextBestWeapon( pl, it );
				pl->RemovePlayerItem( it );
				it->Kill();
			}
		}
}

// a weaponbox holding `classname` that `giver` dropped; nullptr when there is no giver or the giver may not carry it. It is given inside the test grants (a bot refuses a shield outside a grant;
// a Rebel can hold a gun in a DevGrantScope but never a shield, a Special Force player a shield but never a sniper rifle: P15cu.4 picks the giver by the class).
CWeaponBox *BoxFrom( CBasePlayer *giver, const char *classname )
{
	if( !giver )
		return nullptr;
	{
		tf_ghost_server::DevGrantScope grant;
		tf_vip_server::GrantScope botGrant;
		RemoveClass( giver, classname );
		giver->GiveNamedItem( classname );
	}
	CBasePlayerItem *it = nullptr;
	for( int t = 0; t < MAX_ITEM_TYPES && !it; t++ )
		for( CBasePlayerItem *i2 = giver->m_rgpPlayerItems[t]; i2 && !it; i2 = i2->m_pNext )
			if( !strcmp( STRING( i2->pev->classname ), classname ))
				it = i2;
	CWeaponBox *box = nullptr;
	if( it && giver->TF_DropItem( it, false ))
		for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, "weaponbox" )) != nullptr; )
			if( e->pev->owner == giver->edict())
				box = (CWeaponBox *)e;
	return box;
}

CWeaponBox *ShieldBoxFrom( CBasePlayer *giver ) { return BoxFrom( giver, "weapon_ballisticshield" ); }

// P15cu.4: the first living player that is not `not`, on the Rebel side (wantRebel) or off it (a Rebel holds a gun in a DevGrantScope, never a shield; a Special Force player the reverse)
CBasePlayer *GiverOf( CBasePlayer *notThis, bool wantRebel )
{
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *o = PlayerAt( i );
		if( o && o != notThis && o->IsAlive() && tf_ghost_server::IsGhostTeam( o ) == wantRebel )
			return o;
	}
	return nullptr;
}

bool ArmouryGives( CBasePlayer *pl, const char *item, const char *classname )
{
	bool kept = true;
	CBaseEntity *ar = CreateEntityByName( "armoury_entity" );
	edict_t *ed = ar ? ar->edict() : nullptr;
	if( FNullEnt( ed ))
		return false;
	char cn[] = "armoury_entity", k[] = "item";
	KeyValueData kv = { cn, k, const_cast<char *>( item ), 0 };
	DispatchKeyValue( ed, &kv );
	ar->SetAbsOrigin( pl->GetAbsOrigin());
	DispatchSpawn( ed );
	CBaseEntity::Instance( ed )->Touch( pl );
	kept = pl->HasNamedPlayerItem( classname ) ? true : false;
	UTIL_Remove( CBaseEntity::Instance( ed ));
	return kept;
}

// a weaponbox from `giver` touched by `pl`: does he carry `classname` afterwards? (-1: no box could be made)
int BoxTouchKeeps( CBasePlayer *pl, CBasePlayer *giver, const char *classname )
{
	CWeaponBox *box = BoxFrom( giver, classname );
	if( !box )
		return -1;
	box->SetAbsOrigin( pl->GetAbsOrigin());
	box->SetAbsVelocity( g_vecZero );
	box->m_flDropperNoTakeUntil = 0.0f;
	box->pev->flags |= FL_ONGROUND;
	DispatchTouch( box->edict(), pl->edict());
	const int kept = pl->HasNamedPlayerItem( classname ) ? 1 : 0;
	UTIL_Remove( box );
	return kept;
}

void CmdPickup( void )
{
	CBasePlayer *pl = PlayerAt( CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 1 );
	if( !pl || !pl->IsAlive())
	{
		Check( false, "pickup needs a living client" );
		return;
	}
	const bool ghostTeam = tf_ghost_server::IsGhostTeam( pl );
	const int n = pl->entindex();
	ALERT( at_console, "TFGHOSTTEST pickup player=%d ghostTeam=%d\n", n, ghostTeam ? 1 : 0 );
	if( !ghostTeam )
	{
		const bool bot = IsBot( pl );
		const bool vipMap = tf_vip_rules::IsVipMapName( STRING( gpGlobals->mapname ));
		const bool isVip = tf_mode::Active() && tf_mode::Active()->IsVip( pl );
		// P15cu.4 (Q7): a human may take a shield on de_ and cs_ (as_ keeps the VIP ban P15ba.4; a bot never takes one, Q7a; the VIP takes nothing from the world)
		const bool shieldKept = !bot && !vipMap && !isVip;
		ALERT( at_console, "TFGHOSTTEST pickup special-force bot=%d vipMap=%d vip=%d expectShield=%d\n", bot ? 1 : 0, vipMap ? 1 : 0, isVip ? 1 : 0, shieldKept ? 1 : 0 );
		RemoveClass( pl, "weapon_ak47" );
		if( isVip || pl->TF_CountItemsInSlot( 0, nullptr, 0 ) > 0 )	// the VIP takes nothing from the world; a full Primary slot (the shield of a shield profile) takes no second primary
			ALERT( at_console, "TFGHOSTTEST skip gun pick-up (vip=%d primary slot busy)\n", isVip ? 1 : 0 );
		else
			Check( Touch( pl, "weapon_ak47" ), "special force player %d picks up a gun as before", n );
		RemoveClass( pl, "weapon_ak47" );
		// the shield: lying on the ground, in an armoury (item 19), in a weaponbox of a Special Force giver
		RemoveClass( pl, "weapon_ballisticshield" );
		const bool shieldGot = Touch( pl, "weapon_ballisticshield" );
		Check( shieldGot == shieldKept, "special force player %d touching a dropped shield: kept=%d (wanted %d)", n, shieldGot ? 1 : 0, shieldKept ? 1 : 0 );
		RemoveClass( pl, "weapon_ballisticshield" );
		{
			const bool kept = ArmouryGives( pl, "19", "weapon_ballisticshield" );
			Check( kept == shieldKept, "special force player %d touching an armoury shield: kept=%d (wanted %d)", n, kept ? 1 : 0, shieldKept ? 1 : 0 );
			RemoveClass( pl, "weapon_ballisticshield" );
		}
		{
			const int kept = BoxTouchKeeps( pl, GiverOf( pl, false ), "weapon_ballisticshield" );
			if( kept < 0 )
				ALERT( at_console, "TFGHOSTTEST skip shield weaponbox (no other living Special Force player to drop one)\n" );
			else
				Check( ( kept == 1 ) == shieldKept, "special force player %d touching a weaponbox with a shield: kept=%d (wanted %d)", n, kept, shieldKept ? 1 : 0 );
			RemoveClass( pl, "weapon_ballisticshield" );
		}
		// P15cu.4 (Q13, Q14): every sniper and marksman rifle of the registry is refused by every path: the floor, a weaponbox, the give command and tf_test_give (DevGrantScope); the AWP also from an armoury (item 10)
		int bannedRows = 0;
		for( int i = 0; i < tf_weapon_registry::Count(); i++ )
		{
			const tf_weapon_registry::WeaponEntry &we = tf_weapon_registry::At( i );
			if( we.weaponClass != tf_weapon_registry::WeaponClass::SniperRifle && we.weaponClass != tf_weapon_registry::WeaponClass::MarksmanRifle )
				continue;
			bannedRows++;
			RemoveClass( pl, we.classname );
			Check( !Touch( pl, we.classname ), "special force player %d touching a dropped %s keeps nothing", n, we.classname );
			const int kept = BoxTouchKeeps( pl, GiverOf( pl, true ), we.classname );	// a Rebel giver holds it in a DevGrantScope
			if( kept < 0 )
				ALERT( at_console, "TFGHOSTTEST skip %s weaponbox (no living Rebel to drop one)\n", we.classname );
			else
				Check( kept == 0, "special force player %d touching a weaponbox with a %s keeps nothing", n, we.classname );
			{
				tf_ghost_server::DevGrantScope grant;	// what give and tf_test_give open
				RemoveClass( pl, we.classname );
				pl->GiveNamedItem( we.classname );
			}
			Check( !pl->HasNamedPlayerItem( we.classname ), "special force player %d: give / tf_test_give of a %s inside a DevGrantScope gives nothing", n, we.classname );
			for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, we.classname )) != nullptr; )
				if( !e->pev->owner )
					UTIL_Remove( e );
		}
		Check( bannedRows == 5, "the registry holds %d sniper and marksman rows (5 today: AWP, Scout, AR-10, Dragunov, AUG A3); a sixth is banned by its class", bannedRows );
		RemoveClass( pl, "weapon_awp" );
		Check( !ArmouryGives( pl, "10", "weapon_awp" ), "special force player %d touching an armoury AWP keeps nothing", n );
		return;
	}
	Check( !Touch( pl, "weapon_ak47" ), "rebel %d touching a dropped AK-47 keeps nothing", n );
	Check( !Touch( pl, "weapon_awp" ), "rebel %d touching a dropped AWP keeps nothing", n );
	Check( !Touch( pl, "weapon_hkusp" ), "rebel %d touching a dropped pistol keeps nothing", n );
	RemoveClass( pl, "weapon_m61" );
	Check( !Touch( pl, "weapon_m61" ), "rebel %d touching an M61 (explosive grenade) refuses it", n );

	// an armoury AWP (item 10)
	{
		bool kept = false;
		CBaseEntity *ar = CreateEntityByName( "armoury_entity" );
		edict_t *ed = ar ? ar->edict() : nullptr;
		if( !FNullEnt( ed ))
		{
			char cn[] = "armoury_entity", k[] = "item", v[] = "10";
			KeyValueData kv = { cn, k, v, 0 };
			DispatchKeyValue( ed, &kv );
			ar->SetAbsOrigin( pl->GetAbsOrigin());
			DispatchSpawn( ed );
			CBaseEntity::Instance( ed )->Touch( pl );
			kept = pl->HasNamedPlayerItem( "weapon_awp" ) ? true : false;
			UTIL_Remove( CBaseEntity::Instance( ed ));
		}
		Check( !FNullEnt( ed ) && !kept, "rebel %d touching an armoury AWP keeps nothing", n );
	}

	// a weaponbox that another player dropped (the real drop path)
	{
		CBasePlayer *dropper = nullptr;
		for( int i = 1; i <= gpGlobals->maxClients && !dropper; i++ )
		{
			CBasePlayer *o = PlayerAt( i );
			if( o && o != pl && o->IsAlive() && !tf_ghost_server::IsGhostTeam( o ) && o->TF_CountItemsInSlot( 0, nullptr, 0 ) > 0 )
				dropper = o;
		}
		CWeaponBox *box = nullptr;
		if( dropper )
		{
			for( int t = 0; t < MAX_ITEM_TYPES && !box; t++ )
				for( CBasePlayerItem *it = dropper->m_rgpPlayerItems[t]; it && !box; it = it->m_pNext )
				{
					const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindById( it->iWeaponID());
					if( we && IsGun( we->weaponClass ) && dropper->TF_DropItem( it, false ))
					{
						for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, "weaponbox" )) != nullptr; )
							if( e->pev->owner == dropper->edict())
								box = (CWeaponBox *)e;
						break;
					}
				}
		}
		if( box )
		{
			const Carry before = Inventory( pl );
			box->SetAbsOrigin( pl->GetAbsOrigin());
			box->SetAbsVelocity( g_vecZero );
			box->m_flDropperNoTakeUntil = 0.0f;
			box->pev->flags |= FL_ONGROUND;
			DispatchTouch( box->edict(), pl->edict());
			const Carry after = Inventory( pl );
			Check( after.guns == before.guns, "rebel %d touching a weaponbox of player %d keeps no gun (guns %d -> %d)", n, dropper->entindex(), before.guns, after.guns );
			UTIL_Remove( box );
		}
		else
			ALERT( at_console, "TFGHOSTTEST skip weaponbox (no other living player with a gun to drop)\n" );
	}

	// the flashbang is taken (when he already carries one it stays, within the carry limit)
	{
		RemoveClass( pl, "weapon_flashbang" );
		Check( Touch( pl, "weapon_flashbang" ), "rebel %d picks up a flashbang", n );
	}
	// the shield (P15cu.3, Q7): refused on every map and by every path: a dropped shield, an armoury shield (item 19), a weaponbox, the give command, tf_test_give (DevGrantScope)
	{
		RemoveClass( pl, "weapon_ballisticshield" );
		Check( !Touch( pl, "weapon_ballisticshield" ), "rebel %d touching a dropped shield keeps nothing (any map)", n );
		bool kept = true;
		CBaseEntity *ar = CreateEntityByName( "armoury_entity" );
		edict_t *ed = ar ? ar->edict() : nullptr;
		if( !FNullEnt( ed ))
		{
			char cn[] = "armoury_entity", k[] = "item", v[] = "19";
			KeyValueData kv = { cn, k, v, 0 };
			DispatchKeyValue( ed, &kv );
			ar->SetAbsOrigin( pl->GetAbsOrigin());
			DispatchSpawn( ed );
			CBaseEntity::Instance( ed )->Touch( pl );
			kept = pl->HasNamedPlayerItem( "weapon_ballisticshield" ) ? true : false;
			UTIL_Remove( CBaseEntity::Instance( ed ));
		}
		Check( !FNullEnt( ed ) && !kept, "rebel %d touching an armoury shield keeps nothing", n );
		CBasePlayer *giver = nullptr;
		for( int i = 1; i <= gpGlobals->maxClients && !giver; i++ )
		{
			CBasePlayer *o = PlayerAt( i );
			if( o && o != pl && o->IsAlive() && !tf_ghost_server::IsGhostTeam( o ))
				giver = o;
		}
		if( CWeaponBox *box = ShieldBoxFrom( giver ))
		{
			box->SetAbsOrigin( pl->GetAbsOrigin());
			box->SetAbsVelocity( g_vecZero );
			box->m_flDropperNoTakeUntil = 0.0f;
			box->pev->flags |= FL_ONGROUND;
			DispatchTouch( box->edict(), pl->edict());
			Check( !pl->HasNamedPlayerItem( "weapon_ballisticshield" ), "rebel %d touching a weaponbox with a shield keeps nothing", n );
			UTIL_Remove( box );
		}
		else
			ALERT( at_console, "TFGHOSTTEST skip rebel shield weaponbox (no living non-Rebel to drop one)\n" );
		{
			tf_ghost_server::DevGrantScope grant;	// what give and tf_test_give open: every other ghost ban stands down, the shield ban does not
			RemoveClass( pl, "weapon_ballisticshield" );
			pl->GiveNamedItem( "weapon_ballisticshield" );
		}
		Check( !pl->HasNamedPlayerItem( "weapon_ballisticshield" ), "rebel %d: give / tf_test_give of a shield inside a DevGrantScope gives nothing", n );
		for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, "weapon_ballisticshield" )) != nullptr; )
			if( !e->pev->owner )
				UTIL_Remove( e );
		{
			tf_ghost_server::DevGrantScope grant;
			RemoveClass( pl, "weapon_m61" );
			pl->GiveNamedItem( "weapon_m61" );
		}
		if( !tf_vip_rules::IsVipMapName( STRING( gpGlobals->mapname )))	// on an as_ map the VIP ban of explosive grenades (P15ba.4) has no test bypass
			Check( pl->HasNamedPlayerItem( "weapon_m61" ) ? true : false, "rebel %d: the test give still hands a ghost the M61 (the other bans keep the bypass)", n );
		RemoveClass( pl, "weapon_m61" );
	}
	// the C4
	{
		const bool had = pl->HasNamedPlayerItem( "weapon_c4" ) ? true : false;
		RemoveClass( pl, "weapon_c4" );
		const bool got = Touch( pl, "weapon_c4" );
		Check( got, "rebel %d picks up and carries the C4 (had it before=%d)", n, had ? 1 : 0 );
	}
}

// tf_test_ghost view: the visibility rules of P15cf.7 on the real server objects (Decide, NoShadow, KillcamAmt, the radar). The ghost's movement flags are set by the test and restored.
void CmdView( void )
{
	using tf_ghost_server::SendDecision;
	CBasePlayer *ghost = nullptr, *sf = nullptr, *rebel2 = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( !p ) continue;
		if( tf_ghost_server::IsGhost( p ))
		{
			if( !ghost ) ghost = p; else if( !rebel2 ) rebel2 = p;
		}
		else if( p->m_tfTeam == tf_teams::Team::SpecialForce && p->IsAlive() && !sf ) sf = p;
	}
	if( !ghost || !sf )
	{
		ALERT( at_console, "TFGHOSTTEST FAIL view needs a living Rebel ghost and a living Special Force player (ghost=%d sf=%d)\n", ghost ? 1 : 0, sf ? 1 : 0 );
		return;
	}
	entvars_t *gv = ghost->pev;
	const Vector oldVel = gv->velocity;
	const int oldFlags = gv->flags;
	const edict_t *he = ghost->edict(), *se = sf->edict();
	int amt = 0;
	auto set = [&]( float speed, bool ground, bool duck ) { gv->velocity = Vector( speed, 0, 0 ); gv->flags = ( oldFlags & ~( FL_ONGROUND | FL_DUCKING )) | ( ground ? FL_ONGROUND : 0 ) | ( duck ? FL_DUCKING : 0 ); gv->groundentity = nullptr; };
	const float now = gpGlobals->time;

	set( 0, true, false );
	tf_ghost_server::DevSetState( ghost, true, -1.0f );
	Check( tf_ghost_server::Decide( se, he, amt ) == SendDecision::NotSent, "a still ghost is NOT SENT to a Special Force client" );
	Check( tf_ghost_server::KillcamAmt( ghost ) == 255, "the kill cam records a still ghost as 255" );
	if( rebel2 )
	{
		amt = 0;
		Check( tf_ghost_server::Decide( rebel2->edict(), he, amt ) == SendDecision::NotSent, "a Rebel teammate does not get the still ghost either (the Special Force rule, P15cg.2)" );
	}
	Check( tf_ghost_server::Decide( he, he, amt ) == SendDecision::NotGhost, "the ghost's own client is untouched" );
	Check( tf_ghost_server::NoShadow( he ), "a still ghost casts no shadow" );

	tf_ghost_server::DevSetState( ghost, false, -1.0f );
	set( 60, true, false );
	{ const bool d = tf_ghost_server::Decide( se, he, amt ) == SendDecision::Faded; Check( d && amt == 13, "a walking ghost (60 u/s) is sent at 13 (5 %%) (amt=%d)", amt ); }
	Check( tf_ghost_server::KillcamAmt( ghost ) == 13, "the kill cam records the walking ghost as 13" );
	set( 250.0f, true, false );
	{ const bool d = tf_ghost_server::Decide( se, he, amt ) == SendDecision::Faded; Check( d && amt == 26, "a running ghost (250 u/s) is sent at 26 (10 %%) (amt=%d)", amt ); }
	set( 199.15f, true, false );
	{ const bool d = tf_ghost_server::Decide( se, he, amt ) == SendDecision::Faded; Check( d && amt == 22, "a shield ghost at full run (199.15 u/s) is sent at 22 (8.6 %%) (amt=%d)", amt ); }
	set( 159.375f, true, false );
	{ const bool d = tf_ghost_server::Decide( se, he, amt ) == SendDecision::Faded; Check( d && amt >= 19 && amt <= 20, "half way (159.375 u/s) is 7.5 %% (amt=%d)", amt ); }
	set( 140, true, true );
	{ const bool d = tf_ghost_server::Decide( se, he, amt ) == SendDecision::Faded; Check( d && amt == 13, "a crouch-moving ghost is 13 (5 %%) (amt=%d)", amt ); }
	set( 0, false, false );
	{ const bool d = tf_ghost_server::Decide( se, he, amt ) == SendDecision::Faded; Check( d && amt == 13, "a ghost in the air at 0 u/s is moving: 13 (amt=%d)", amt ); }
	set( 0, true, false );
	tf_ghost_server::DevSetState( ghost, false, now - 0.2f );
	{ const bool d = tf_ghost_server::Decide( se, he, amt ) == SendDecision::Faded; Check( d && amt == 26, "a still ghost 0.2 s after a slash is sent at 26 (10 %%) (amt=%d)", amt ); }
	tf_ghost_server::DevSetState( ghost, true, now - 1.5f );
	Check( tf_ghost_server::Decide( se, he, amt ) == SendDecision::NotSent, "1.5 s after the slash a still ghost is not sent again" );
	tf_ghost_server::OnStrike( ghost );
	tf_ghost_server::DevSetState( ghost, true, now );
	Check( tf_ghost_server::Decide( se, he, amt ) == SendDecision::Faded && amt == 26, "OnStrike shows the still ghost at 26" );
	if( rebel2 )
	{
		set( 250.0f, true, false );
		{ const bool d = tf_ghost_server::Decide( rebel2->edict(), he, amt ) == SendDecision::Faded; Check( d && amt == 26, "a Rebel teammate gets the running ghost at 26, as the Special Force (amt=%d)", amt ); }
		set( 0, true, false );
		tf_ghost_server::OnStrike( ghost );
		tf_ghost_server::DevSetState( ghost, true, now );
		{ const bool d = tf_ghost_server::Decide( rebel2->edict(), he, amt ) == SendDecision::Faded; Check( d && amt == 26, "a Rebel teammate gets the striking still ghost at 26 (amt=%d)", amt ); }
	}
	// P15cg.2: every other Rebel host (alive, dead or spectating) gets what the Special Force host gets; a Rebel spectator whose camera watches a still ghost gets the camera-only entity
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *h = PlayerAt( i );
		if( !h || h == ghost || h->m_tfTeam != tf_teams::Team::Rebel ) continue;
		const bool watches = tf_spectate::WatchedPlayer( h ) == ghost->entindex();
		int sfAmt = 0, hAmt = 0;
		const SendDecision sfd = tf_ghost_server::Decide( se, he, sfAmt );
		const SendDecision d = tf_ghost_server::Decide( h->edict(), he, hAmt );
		const SendDecision want = watches && sfd == SendDecision::NotSent ? SendDecision::CameraOnly : sfd;
		Check( d == want && ( d != SendDecision::Faded || hAmt == sfAmt ), "Rebel host %d (alive=%d spectating=%d watches this ghost=%d) gets what Special Force gets (%d, amt %d)", i, h->IsAlive() ? 1 : 0, tf_spectate::IsSpectating( h ) ? 1 : 0, watches ? 1 : 0, (int)d, hAmt );
	}
	Check( !TFRadar_IsSpottedBy( sf, ghost ), "a ghost is never spotted by a Special Force player (minimap, bots)" );
	Check( !tf_ghost_server::IsGhostEdict( sf->edict()), "a Special Force player is not a ghost" );
	tf_ghost_server::DevSetState( ghost, false, -1.0f );
	gv->velocity = oldVel;
	gv->flags = oldFlags;
}

// tf_test_ghost viewmodel (P15cg.3): the view model code of UpdateClientData for a ghost in every state, for a Special Force player, and for a dead ghost. The ghost's movement is set by the test and restored.
void CmdViewModel( void )
{
	CBasePlayer *ghost = nullptr, *sf = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( !p ) continue;
		if( tf_ghost_server::IsGhost( p )) { if( !ghost ) ghost = p; }
		else if( p->m_tfTeam == tf_teams::Team::SpecialForce && p->IsAlive() && !sf ) sf = p;
	}
	if( !ghost || !sf )
	{
		ALERT( at_console, "TFGHOSTTEST FAIL viewmodel needs a living Rebel ghost and a living Special Force player (ghost=%d sf=%d)\n", ghost ? 1 : 0, sf ? 1 : 0 );
		return;
	}
	entvars_t *gv = ghost->pev;
	const Vector oldVel = gv->velocity;
	const int oldFlags = gv->flags;
	auto code = [&]( CBasePlayer *p ) { return tf_viewmodel_opacity::EncodeCode( tf_viewmodel_opacity::SelfAmt( tf_ghost_server::ViewModelAmt( p ), p->pev->rendermode, p->pev->renderamt )); };
	auto set = [&]( float speed, bool ground, bool duck ) { gv->velocity = Vector( speed, 0, 0 ); gv->flags = ( oldFlags & ~( FL_ONGROUND | FL_DUCKING )) | ( ground ? FL_ONGROUND : 0 ) | ( duck ? FL_DUCKING : 0 ); gv->groundentity = nullptr; };
	const float now = gpGlobals->time;
	Check( code( sf ) == 0 && tf_ghost_server::ViewModelAmt( sf ) == -1, "a Special Force player's view model code is 0 (opaque)" );
	set( 0, true, false );
	tf_ghost_server::DevSetState( ghost, true, -1.0f );
	Check( code( ghost ) == 1, "a still ghost: code 1 (not drawn) (code=%d)", code( ghost ));
	tf_ghost_server::DevSetState( ghost, false, -1.0f );
	set( 68.75f, true, false );
	Check( code( ghost ) == 14, "a ghost at 68.75 u/s: code 14 (13) (code=%d)", code( ghost ));
	set( 250.0f, true, false );
	Check( code( ghost ) == 27, "a ghost at 250 u/s: code 27 (26) (code=%d)", code( ghost ));
	set( 140, true, true );
	Check( code( ghost ) == 14, "a crouch-moving ghost: code 14 (code=%d)", code( ghost ));
	set( 0, true, false );
	tf_ghost_server::DevSetState( ghost, true, -1.0f );
	tf_ghost_server::OnStrike( ghost );
	tf_ghost_server::DevSetState( ghost, true, now );
	Check( code( ghost ) == 27, "a still ghost just after a strike: code 27 (code=%d)", code( ghost ));
	tf_ghost_server::DevSetState( ghost, true, now - 1.5f );
	Check( code( ghost ) == 1, "1.5 s after the strike a still ghost is code 1 again (code=%d)", code( ghost ));
	tf_ghost_server::DevSetState( ghost, false, -1.0f );
	gv->velocity = oldVel;
	gv->flags = oldFlags;
}

// tf_test_ghost speed (P15cf.8): every player's real maxspeed and physics key against the rule: a living ghost has the key "1" and the ghost run factor x the Special Force speed under the same weapon
// penalty (P15cf.11: 250 with the knife, the shield's speed x 250 / 147.5 = 199.15); everybody else has "0" (or no key) and today's speed; a dead player has maxspeed 0 and "0". Run it again after a kill, a team
// change or a shield pick-up to see the key follow. Not valid during the round freeze or a plant (maxspeed 1).
void CmdSpeed( void )
{
	int ghosts = 0, others = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( !p ) continue;
		const bool ghost = tf_ghost_server::IsGhost( p );
		const bool alive = p->IsAlive() && !( p->m_afPhysicsFlags & PFLAG_OBSERVER );
		float penalty = 0.0f;
		int weaponId = 0;
		CBasePlayerWeapon *w = p->m_pActiveItem ? (CBasePlayerWeapon *)p->m_pActiveItem->GetWeaponPtr() : nullptr;
		if( w && w->m_pWeaponContext ) { penalty = w->m_pWeaponContext->GetSpeedPenalty(); weaponId = w->m_pWeaponContext->m_iId; }
		const float want = tf_speed::EffectiveMaxSpeed( alive, false, p->m_pActiveItem != nullptr, penalty, tf_speed::IsFrozenSpeed( p->pev->maxspeed ), ghost ? tf_speed::kGhostSpeedFactor : 1.0f );
		const char *key = g_engfuncs.pfnInfoKeyValue( (char *)g_engfuncs.pfnGetPhysicsInfoString( p->edict()), tf_speed::kGhostPhysKey );
		const bool keyOne = key && !strcmp( key, "1" );
		if( alive )	// a dead player's maxspeed is not updated (his PostThink does not run it), only the key matters
		Check( fabsf( p->pev->maxspeed - want ) < 0.01f, "player %d (%s, weapon %d, penalty %.1f) maxspeed %.2f expected %.2f", i, ghost ? "ghost" : alive ? "special force" : "dead", weaponId, penalty, p->pev->maxspeed, want );
		if( alive && ghost && tf_ghost_server::MatchOn())
			Check( CVAR_GET_FLOAT( "sv_maxspeed" ) >= tf_speed::kGhostRunSpeed, "sv_maxspeed %.1f is at least the ghost run %.1f", CVAR_GET_FLOAT( "sv_maxspeed" ), tf_speed::kGhostRunSpeed );
		Check( keyOne == ghost, "player %d key tfgh=\"%s\" matches ghost=%d", i, key ? key : "", ghost ? 1 : 0 );
		if( ghost ) ghosts++; else others++;
	}
	if( !ghosts || !others )
		ALERT( at_console, "TFGHOSTTEST note speed saw %d ghosts and %d others (both are needed for the full comparison)\n", ghosts, others );
}

// tf_test_ghost vipkit (P15cg.4, D4.6; P15cu.4 D4.5: the VIP keeps his shield in a Ghost match; an as_ map): the living VIP carries his whole kit, the Deagle in hand, armour 200, and a world pick-up is refused
void CmdVipKit( void )
{
	CBasePlayer *vip = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients && !vip; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( p && p->IsAlive() && tf_mode::Active() && tf_mode::Active()->IsVip( p ))
			vip = p;
	}
	if( !vip )
	{
		Check( false, "vipkit needs a living VIP (an as_ map)" );
		return;
	}
	int items = 0;
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = vip->m_rgpPlayerItems[t]; it; it = it->m_pNext )
			items++;
	Check( vip->HasNamedPlayerItem( "weapon_ballisticshield" ) ? true : false, "the VIP %d carries his shield in a Ghost match (P15cu.4: as in every other game play)", vip->entindex());
	Check( items == tf_vip_rules::KitCount(), "the VIP carries the whole kit (%d of %d)", items, tf_vip_rules::KitCount());
	// the kit puts the Deagle in hand (log TFVIP kit ... active=weapon_deagle); a bot VIP with his shield raises it on his own within seconds, so the shield in hand counts too
	Check( vip->m_pActiveItem && ( !strcmp( STRING( vip->m_pActiveItem->pev->classname ), tf_vip_rules::kKitInHand ) || !strcmp( STRING( vip->m_pActiveItem->pev->classname ), "weapon_ballisticshield" )), "the VIP holds the Deagle (or his raised shield)" );
	Check( (int)vip->pev->armorvalue == tf_vip_rules::kVipArmour, "the VIP has armour %d", (int)vip->pev->armorvalue );
	RemoveClass( vip, "weapon_ballisticshield" );
	Check( !Touch( vip, "weapon_ballisticshield" ), "the VIP touching a shield keeps nothing (the VIP refuses every world pick-up)" );
	{
		tf_vip_server::GrantScope kitGrant;	// the kit's own give path: the shield goes back
		tf_ghost_server::DevGrantScope grant;
		vip->GiveNamedItem( "weapon_ballisticshield" );
	}
}

// P15cu.4 (AC1, AC2, AC8) tf_test_ghost sfsniper [client#]: a Special Force human whose Primary is a sniper or marksman rifle is cleared at spawn (the loadout filter), told once per map (the chat note flag),
// keeps the pistol, grenades, armour, knife and ammo packs; the note is not repeated; a bot is cleared without a note. Calls the spawn filter (tf_ghost_server::ApplyLoadout) on a built loadout, twice.
void CmdSfSniper( void )
{
	using namespace tf_loadout_choice;
	CBasePlayer *pl = nullptr;
	if( CMD_ARGC() > 2 )
		pl = PlayerAt( atoi( CMD_ARGV( 2 )));
	for( int i = 1; i <= gpGlobals->maxClients && !pl; i++ )
	{
		CBasePlayer *o = PlayerAt( i );
		if( o && !IsBot( o ) && !tf_ghost_server::IsGhostTeam( o ))
			pl = o;
	}
	if( !pl || tf_ghost_server::IsGhostTeam( pl ))
	{
		Check( false, "sfsniper needs a Special Force client (client 1 joined to Special Force)" );
		return;
	}
	const bool bot = IsBot( pl );
	const int n = pl->entindex();
	static const char *const k_snipers[] = { "weapon_awp", "weapon_scout", "weapon_ar10", "weapon_dragunov", "weapon_aug" };
	static const char *const k_kept[] = { "weapon_ak47", "weapon_famasg2", "weapon_galil", "weapon_m4a1", "weapon_sg552", "weapon_m3", "weapon_xm1014", "weapon_mac10", "weapon_mp5navy", "weapon_mp7", "weapon_p90", "weapon_ump45" };
	auto mk = [&]( const char *primary ) {
		Loadout l;
		memset( &l, 0, sizeof( l ));
		l.slot[(int)Slot::Primary] = FindByClassname( primary );
		l.slot[(int)Slot::Secondary] = FindByClassname( "weapon_glock18" );
		l.slot[(int)Slot::Melee] = FindByClassname( "weapon_knife" );
		l.slot[(int)Slot::Flash] = FindByClassname( "weapon_flashbang" );
		l.slot[(int)Slot::Armor] = FindByClassname( "item_assaultsuit" );
		for( int s = 0; s < kSlotCount; s++ )
			l.count[s] = l.slot[s] ? 1 : 0;
		l.count[(int)Slot::Flash] = 3;
		l.packs[0] = 2;
		return l;
	};
	int resolved = 0;
	for( const char *cn : k_snipers )
	{
		Loadout l = mk( cn );
		if( !l.slot[(int)Slot::Primary] )
		{
			ALERT( at_console, "TFGHOSTTEST note sfsniper: %s has no catalogue row here (skipped)\n", cn );
			continue;
		}
		resolved++;
		const int packs0 = l.packs[0];
		tf_ghost_server::ApplyLoadout( pl, l );
		Check( !l.slot[(int)Slot::Primary] && l.slot[(int)Slot::Secondary] && l.slot[(int)Slot::Melee] && l.slot[(int)Slot::Flash] && l.count[(int)Slot::Flash] == 3 && l.slot[(int)Slot::Armor] && l.packs[0] == packs0,
			"sfsniper: a %s Primary is cleared; the pistol, flashbang x3, armour, knife and the ammo packs stay", cn );
	}
	Check( resolved >= 4, "sfsniper: %d of the 5 banned classes have a loadout row", resolved );
	for( const char *cn : k_kept )
	{
		Loadout l = mk( cn );
		if( !l.slot[(int)Slot::Primary] )
			continue;
		tf_ghost_server::ApplyLoadout( pl, l );
		Check( l.slot[(int)Slot::Primary] != nullptr, "sfsniper: a %s Primary is kept", cn );
	}
	{
		Loadout l = mk( "weapon_ballisticshield" );
		tf_ghost_server::ApplyLoadout( pl, l );
		Check( l.slot[(int)Slot::Primary] != nullptr, "sfsniper: a shield Primary is kept" );
	}
	// the note: one per map per human slot (the flag is cleared by BeginMap and the slot's disconnect; this stage clears it itself to start from the first spawn of the map)
	tf_ghost_server::OnDisconnect( n );
	Check( !tf_ghost_server::SniperNoteShown( n ), "sfsniper: before the first banned spawn no note was shown to player %d", n );
	Loadout a = mk( "weapon_awp" );
	tf_ghost_server::ApplyLoadout( pl, a );
	Check( tf_ghost_server::SniperNoteShown( n ) == !bot, "sfsniper: the first spawn with an AWP: note shown=%d (a human 1, a bot 0)", tf_ghost_server::SniperNoteShown( n ) ? 1 : 0 );
	Loadout b = mk( "weapon_awp" );
	tf_ghost_server::ApplyLoadout( pl, b );
	Check( !b.slot[(int)Slot::Primary], "sfsniper: the second spawn clears the AWP again" );
	Loadout ok = mk( "weapon_ak47" );
	tf_ghost_server::ApplyLoadout( pl, ok );
	Check( ok.slot[(int)Slot::Primary] && strcmp( tf_ghost_rules::kSniperBanNote, "Sniper rifles are not allowed for Special Force in Ghost" ) == 0, "sfsniper: an AK-47 loadout is untouched; the note text is the decided wording" );
	tf_ghost_server::OnDisconnect( n );
	Check( !tf_ghost_server::SniperNoteShown( n ), "sfsniper: the slot's disconnect clears the note flag" );
}

// P15cu.4 (AC4, AC6) tf_test_ghost sfbots: every living Special Force bot: no sniper or marksman rifle in hand or pack, no shield, the weapon rule refuses the five guns and the shield for him, and no
// bot picks the guns for its primary pool. The natural spawn lines (TFBOT loadout ...) are read from the log by the evidence run.
void CmdSfBots( void )
{
	int bots = 0, bad = 0, shields = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( !p || !p->IsAlive() || !IsBot( p ) || tf_ghost_server::IsGhostTeam( p ))
			continue;
		bots++;
		const Carry c = Inventory( p );
		bad += c.snipers;
		if( !IsVipPlayer( p ))
			shields += c.shield;
		for( int r = 0; r < tf_weapon_registry::Count(); r++ )
		{
			const tf_weapon_registry::WeaponEntry &we = tf_weapon_registry::At( r );
			if( we.weaponClass != tf_weapon_registry::WeaponClass::SniperRifle && we.weaponClass != tf_weapon_registry::WeaponClass::MarksmanRifle )
				continue;
			if( !tf_vip_server::Banned( p, we.weaponId ) || !tf_vip_server::PickupBanned( p, we.weaponId ))
				bad++;
		}
	}
	Check( bots > 0, "sfbots: there are living Special Force bots (%d)", bots );
	Check( bad == 0, "sfbots: no Special Force bot carries a sniper or marksman rifle, and the weapon rule refuses all five for each (violations %d)", bad );
	Check( shields == 0, "sfbots: no Special Force bot carries a shield (Q7a; %d)", shields );
	int eligible = 0;
	int vipShields = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
		if( CBasePlayer *p = PlayerAt( i ))
			if( p->IsAlive() && IsBot( p ) && IsVipPlayer( p ) && p->HasNamedPlayerItem( "weapon_ballisticshield" ))
				vipShields++;
	Check( tf_bot_manager::ShieldCarriersOf( 2, &eligible ) == vipShields, "sfbots: no Special Force bot is a shield carrier but the VIP's kit (carriers %d = VIP shields %d, eligible %d)", tf_bot_manager::ShieldCarriersOf( 2, nullptr ), vipShields, eligible );
}

// P15cj.1 (D1 - D3): tf_test_ghost immune <ghost#> [<sf#>]: a living ghost takes no concussion damage; a flashbang bursting in front of his eyes leaves him unflashed while a Special Force player beside him is flashed.
// The burst comes 0.1 s after the throw: run "tf_test_ghost immune <ghost#> [<sf#>] result" a second later.
struct ImmuneRun { bool on = false; int ghost = 0, sf = 0; bool ghostSentBefore = false; int gImg = 0, gTin = 0; };
ImmuneRun g_imm;

void CmdImmune( void )
{
	CBasePlayer *gh = PlayerAt( CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 0 );
	if( !gh || !tf_ghost_server::IsGhost( gh ))
	{
		Check( false, "immune: client %s is not a living ghost", CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "?" );
		return;
	}
	const bool result = CMD_ARGC() > 3 && !strcmp( CMD_ARGV( CMD_ARGC() - 1 ), "result" );
	CBasePlayer *sf = ( CMD_ARGC() > 3 && !result ) || ( CMD_ARGC() > 4 && result ) ? PlayerAt( atoi( CMD_ARGV( 3 ))) : nullptr;
	if( result )
	{
		if( !g_imm.on || g_imm.ghost != gh->entindex())
		{
			Check( false, "immune result: no run started for client %d", gh->entindex());
			return;
		}
		int img = 0, tin = 0;
		const bool sent = TF_LastFlashSent( gh->entindex(), &img, &tin );
		Check( !sent, "the ghost %d got no flash message from the burst (sent=%d img=%d tin=%d)", gh->entindex(), sent ? 1 : 0, img, tin );
		CTfBot *gb = tf_bot_manager::Find( gh->entindex());
		if( gb )
			Check( gb->SightNow( gpGlobals->time ) == tf_bot::Sight::Clear, "the ghost bot %d is not blind after the burst", gh->entindex());
		if( g_imm.sf > 0 )
		{
			CBasePlayer *s = PlayerAt( g_imm.sf );
			CTfBot *sb = s ? tf_bot_manager::Find( s->entindex()) : nullptr;
			int simg = 0, stin = 0;
			const bool ssent = s && TF_LastFlashSent( s->entindex(), &simg, &stin );
			const bool flashed = sb ? sb->SightNow( gpGlobals->time ) != tf_bot::Sight::Clear : ( ssent && simg >= 0 );
			Check( flashed, "the Special Force player %d beside him is flashed by the same burst (message=%d img=%d bot=%d)", g_imm.sf, ssent ? 1 : 0, simg, sb ? 1 : 0 );
		}
		g_imm.on = false;
		return;
	}
	// the damage: concussion does nothing, a bullet still hurts
	const float h0 = gh->pev->health, a0 = gh->pev->armorvalue;
	const int r = gh->TakeDamage( gh->pev, gh->pev, 15.0f, DMG_CONCUSSION | DMG_NEVERGIB );
	Check( r == 0 && gh->pev->health == h0 && gh->pev->armorvalue == a0, "immune: concussion 15 on ghost %d leaves health %.0f and armour %.0f (returned %d)", gh->entindex(), h0, a0, r );
	const int r2 = gh->TakeDamage( gh->pev, gh->pev, 20.0f, DMG_BLAST | DMG_CONCUSSION | DMG_NEVERGIB );
	Check( r2 == 0 && gh->pev->health == h0, "immune: a blast carrying the concussion bit is concussion: nothing (returned %d)", r2 );
	gh->pev->health = h0 + 100.0f;
	const float h1 = gh->pev->health;
	gh->TakeDamage( gh->pev, gh->pev, 1.0f, DMG_BULLET | DMG_NEVERGIB );
	Check( gh->pev->health < h1, "immune: a bullet of 1 still hurts him (%.0f -> %.0f)", h1, gh->pev->health );
	gh->pev->health = h0;
	// the burst: 80 u ahead of his eyes; a Special Force player beside him looks the same way
	TF_ClearFlashLog();
	CBasePlayer *owner = sf ? sf : gh;
	UTIL_MakeVectors( gh->pev->v_angle );
	const Vector burst = gh->EyePosition() + gpGlobals->v_forward * 80.0f;
	if( sf )
	{
		const Vector at = gh->pev->origin + gpGlobals->v_right * 70.0f;
		UTIL_SetOrigin( sf, at );
		sf->pev->angles = gh->pev->angles;
		sf->pev->v_angle = gh->pev->v_angle;
		sf->pev->fixangle = 1;
		if( CTfBot *sb = tf_bot_manager::Find( sf->entindex()))
			sb->SetView( gh->pev->v_angle.y );
	}
	const tf_grenade::Def *fd = tf_grenade::DefFor( WEAPON_FLASHBANG );
	if( !fd )
	{
		Check( false, "immune: no flashbang definition" );
		return;
	}
	CPlayerGrenade::Throw( owner, *fd, burst, Vector( 0, 0, 0 ), 0.1f, "test" );
	g_imm = ImmuneRun();
	g_imm.on = true;
	g_imm.ghost = gh->entindex();
	g_imm.sf = sf ? sf->entindex() : 0;
	Check( true, "immune: a flashbang thrown 80 u ahead of ghost %d (fuse 0.1 s): read the result a second later", gh->entindex());
}

// P15cj.1 (D5, D6), P15cu.3 (Q7): tf_test_ghost botshield, right after a Ghost round start (and again after a mid-round bot add): no Rebel bot carries a shield, whatever the map; no Special Force
// bot has one either (task 51 changes the Special Force half); the armour of a ghost bot is the ordinary bot rule (the TFBOT armor line shows ghost=1)
void CmdBotShield( void )
{
	int rebelBots = 0, carriers = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( !p || !p->IsAlive() || !IsBot( p ) || !tf_ghost_server::IsGhostTeam( p ))
			continue;
		rebelBots++;
		if( p->HasNamedPlayerItem( "weapon_ballisticshield" ))
			carriers++;
	}
	ALERT( at_console, "TFGHOSTTEST botshield map=%s rebel-bots=%d carriers=%d\n", STRING( gpGlobals->mapname ), rebelBots, carriers );
	Check( rebelBots > 0, "botshield: there are living Rebel bots (%d)", rebelBots );
	Check( carriers == 0, "botshield: no Rebel bot carries a shield (carriers %d of %d)", carriers, rebelBots );
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( !p || !p->IsAlive() || !IsBot( p ))
			continue;
		const bool shield = p->HasNamedPlayerItem( "weapon_ballisticshield" ) ? true : false;
		if( !tf_ghost_server::IsGhostTeam( p ))
			Check( !shield || IsVipPlayer( p ), "botshield: Special Force bot %d carries no shield (but for the VIP's kit, P15cu.4)", i );
	}
}

// P15cu.3 (AC6): tf_test_ghost damage [client#]: an armoured ghost takes bullet, knife, blast and concussion damage by the ordinary armour model (health share: bullet less than the unarmoured hit, melee 90 %,
// blast 98 %, concussion none: a ghost is immune); the same hits on the same ghost with the armour taken off are the reference. The ghost's health and armour are restored.
void CmdDamage( void )
{
	CBasePlayer *gh = nullptr;
	if( CMD_ARGC() > 2 )
		gh = PlayerAt( atoi( CMD_ARGV( 2 )));
	for( int i = 1; i <= gpGlobals->maxClients && !gh; i++ )
		if( CBasePlayer *p = PlayerAt( i ))
			if( tf_ghost_server::IsGhost( p ) && !IsBot( p ))
				gh = p;
	if( !gh || !tf_ghost_server::IsGhost( gh ))
	{
		Check( false, "damage: no living ghost (give a client number)" );
		return;
	}
	CBasePlayer *att = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients && !att; i++ )
		if( CBasePlayer *p = PlayerAt( i ))
			if( p->IsAlive() && !tf_ghost_server::IsGhostTeam( p ))
				att = p;
	entvars_t *by = att ? att->pev : gh->pev;
	const float h0 = gh->pev->health, a0 = gh->pev->armorvalue;
	const int kind0 = gh->m_iTfArmorKind;
	Check( a0 > 0.0f, "damage: ghost %d wears armour (%.0f, kind %d)", gh->entindex(), a0, kind0 );
	struct Hit { const char *name; int bits; float dmg; float lo, hi; };
	const Hit hits[] = {
		{ "bullet", DMG_BULLET | DMG_NEVERGIB, 20.0f, 0.0f, 0.0f },
		{ "knife", DMG_SLASH | DMG_NEVERGIB, 50.0f, 0.90f, 0.90f },
		{ "blast", DMG_BLAST | DMG_NEVERGIB, 50.0f, 0.98f, 0.98f },
		{ "concussion", DMG_CONCUSSION | DMG_NEVERGIB, 15.0f, 0.0f, 0.0f },
	};
	float unarmoured[4] = {};
	for( int pass = 0; pass < 2; pass++ )	// pass 0: the reference (armour off), pass 1: as he stands
		for( int k = 0; k < 4; k++ )
		{
			gh->pev->health = 100.0f;
			gh->pev->armorvalue = pass == 0 ? 0.0f : a0;
			gh->m_iTfArmorKind = pass == 0 ? (int)tf_loadout_choice::ArmorKind::None : kind0;
			gh->TakeDamage( by, by, hits[k].dmg, hits[k].bits );
			const float lost = 100.0f - gh->pev->health;
			ALERT( at_console, "TFGHOSTTEST damage player=%d %s armoured=%d dmg=%.0f health-lost=%.1f armour-left=%.1f\n", gh->entindex(), hits[k].name, pass, hits[k].dmg, lost, gh->pev->armorvalue );
			if( pass == 0 )
				unarmoured[k] = lost;
			else if( k == 0 )
				Check( lost > 0.0f && lost < unarmoured[0], "damage: a bullet of %.0f hurts the armoured ghost %.1f (the same hit unarmoured: %.1f)", hits[k].dmg, lost, unarmoured[0] );
			else if( k == 3 )
				Check( lost == 0.0f && gh->pev->armorvalue == a0, "damage: concussion hurts him not at all and wears no armour (lost %.1f, armour %.1f)", lost, gh->pev->armorvalue );
			else
				Check( fabsf( lost - hits[k].dmg * hits[k].lo ) <= 1.5f, "damage: %s %.0f: %.0f %% reaches his health (lost %.1f, wanted about %.1f)", hits[k].name, hits[k].dmg, hits[k].lo * 100.0f, lost, hits[k].dmg * hits[k].lo );
		}
	gh->pev->health = h0;
	gh->pev->armorvalue = a0;
	gh->m_iTfArmorKind = kind0;
}

// P15cu.3 (Q9, AC5): tf_test_ghost armour [n]: n (default 40) spawns of the first living ghost bot through the real bot spawn rule (tf_bot_manager::OnBotSpawn); a hard or expert bot is always armoured,
// an easy or normal one in 50 to 90 % of the spawns (the rule gives 70 %); a ghost bot never has a shield
void CmdArmour( void )
{
	const int n = CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 40;
	CBasePlayer *bp = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients && !bp; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( p && p->IsAlive() && IsBot( p ) && tf_ghost_server::IsGhostTeam( p ))
			bp = p;
	}
	CTfBot *b = bp ? tf_bot_manager::Find( bp->entindex()) : nullptr;
	if( !bp || !b || n <= 0 )
	{
		Check( false, "armour needs a living ghost bot and n > 0" );
		return;
	}
	int armoured = 0, kevlar = 0, helmet = 0, shields = 0;
	for( int k = 0; k < n; k++ )
	{
		tf_bot_manager::OnBotSpawn( bp );
		const tf_loadout_choice::ArmorKind kind = (tf_loadout_choice::ArmorKind)bp->m_iTfArmorKind;
		if( bp->pev->armorvalue > 0.0f )
		{
			armoured++;
			kevlar += kind == tf_loadout_choice::ArmorKind::Kevlar ? 1 : 0;
			helmet += kind == tf_loadout_choice::ArmorKind::KevlarHelmet ? 1 : 0;
		}
		shields += bp->HasNamedPlayerItem( "weapon_ballisticshield" ) ? 1 : 0;
	}
	const bool always = b->Difficulty() == tf_bot::Difficulty::Hard || b->Difficulty() == tf_bot::Difficulty::Expert;
	const float share = (float)armoured / (float)n;
	ALERT( at_console, "TFGHOSTTEST armour bot=%d difficulty=%s spawns=%d armoured=%d (kevlar %d, helmet %d) share=%.2f shields=%d\n", bp->entindex(), tf_bot::Name( b->Difficulty()), n, armoured, kevlar, helmet, share, shields );
	if( always )
		Check( armoured == n, "armour: a %s ghost bot is armoured in every spawn (%d of %d)", tf_bot::Name( b->Difficulty()), armoured, n );
	else
		Check( share >= 0.50f && share <= 0.90f, "armour: a %s ghost bot is armoured in 50-90 %% of the spawns (%d of %d = %.0f %%)", tf_bot::Name( b->Difficulty()), armoured, n, share * 100.0f );
	Check( kevlar + helmet == armoured && ( n < 20 || ( kevlar > 0 && helmet > 0 )), "armour: both kinds are rolled (Kevlar %d, Kevlar + Helmet %d)", kevlar, helmet );
	Check( shields == 0, "armour: a ghost bot never has a shield (%d)", shields );
}

// P15cl.1: tf_test_ghost bombround <a|b|real> [defuse|explode|sfdead]: a planted bomb decides the round even when every ghost is dead.
// A frame stage (it runs over several seconds from tf_ghost_server::Frame): plant (a / b: an owner-less bomb at the site; real: wait until a ghost bot plants it),
// kill every living Rebel through the real TakeDamage / Killed path, check for 3 s that the round is still Live with the bomb planted, then end the bomb
// (defuse: the real FinishDefuse; explode: the real blast; sfdead: every Special Force dead first, then the blast) and check the winner.
struct BombRoundRun
{
	int step = 0;		// 0 idle, 1 waiting for a natural plant, 2 ghosts dead (watching), 3 waiting for the end, 4 sfdead watch
	char site = 'a';
	bool real = false;
	int end = 0;		// 0 defuse, 1 explode, 2 sfdead
	int round = 0;
	float t0 = 0.0f;
} g_br;

bool BombFacts( tf_bot::MissionFacts &f )
{
	f = tf_bot::MissionFacts{ false, tf_bot::Phase::NoMission, 0, 0.0f, 0, 0.0f };
	if( !g_pGameRules || !g_pGameRules->Mode())
		return false;
	g_pGameRules->Mode()->GetMissionFacts( f );
	return f.hasMission;
}

int KillTeam( tf_teams::Team team )
{
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( p && p->m_tfTeam == team && p->IsAlive())
		{
			p->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 9999.0f, DMG_GENERIC | DMG_NEVERGIB );
			n++;
		}
	}
	return n;
}

int AliveTeam( tf_teams::Team team )
{
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( p && p->m_tfTeam == team && p->IsAlive())
			n++;
	}
	return n;
}

void BombRoundFinish( const char *why )
{
	g_br.step = 0;
	ALERT( at_console, "TFGHOSTTEST bombround finished (%s)\n", why );
	ALERT( at_console, "tf_test_ghost bombround: %d passed, %d failed\n", g_passed, g_failed );
}

void CmdBombRound( void )
{
	g_br = BombRoundRun();
	const char *a = CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "a";
	const char *e = CMD_ARGC() > 3 ? CMD_ARGV( 3 ) : "defuse";
	g_br.real = !strcmp( a, "real" );
	g_br.site = a[0] == 'b' ? 'b' : 'a';
	g_br.end = !strcmp( e, "explode" ) ? 1 : ( !strcmp( e, "sfdead" ) ? 2 : 0 );
	tf_bot::MissionFacts f;
	if( !BombFacts( f ) || f.phase != tf_bot::Phase::Live )
	{
		Check( false, "bombround: needs a Live bomb-defuse round (a de_ map)" );
		return;
	}
	g_br.round = f.round;
	if( f.bombState != tf_bomb::StatePlanted && !g_br.real )
	{
		CBasePlayer *any = nullptr;
		for( int i = 1; i <= gpGlobals->maxClients && !any; i++ )
			any = PlayerAt( i );
		char arg[2] = { g_br.site, 0 };
		Check( any && tf_bomb::DevPlant( any, arg ), "bombround: the owner-less bomb is planted at site %c", g_br.site );
	}
	BombFacts( f );
	if( g_br.real && f.bombState != tf_bomb::StatePlanted )
	{
		g_br.step = 1;
		g_br.t0 = gpGlobals->time;
		ALERT( at_console, "TFGHOSTTEST bombround waiting for a ghost bot to plant (150 s)\n" );
		return;
	}
	g_br.step = 2;
	g_br.t0 = gpGlobals->time;
	Check( f.bombState == tf_bomb::StatePlanted && tf_bomb::Planted(), "bombround: the bomb is planted (state and entity)" );
	const int n = KillTeam( tf_teams::Team::Rebel );
	Check( AliveTeam( tf_teams::Team::Rebel ) == 0, "bombround: %d living Rebels (ghosts) killed, none alive", n );
}
}

void TF_GhostBombRound_Frame( void )
{
	if( g_br.step == 0 )
		return;
	tf_bot::MissionFacts f;
	if( !BombFacts( f ))
		return;
	const float now = gpGlobals->time;
	if( g_br.step == 1 )
	{
		if( f.bombState == tf_bomb::StatePlanted )
		{
			g_br.step = 2;
			g_br.t0 = now;
			const int n = KillTeam( tf_teams::Team::Rebel );
			Check( AliveTeam( tf_teams::Team::Rebel ) == 0, "bombround: a ghost bot planted, %d living Rebels killed, none alive", n );
		}
		else if( now - g_br.t0 > 150.0f || f.phase != tf_bot::Phase::Live || f.round != g_br.round )
		{
			Check( false, "bombround: no ghost bot planted within 150 s (phase %d round %d)", (int)f.phase, f.round );
			BombRoundFinish( "no plant" );
		}
		return;
	}
	if( g_br.step == 2 || g_br.step == 4 )
	{
		// the invariant: every ghost dead, the bomb planted: the round never ends
		const bool live = f.phase == tf_bot::Phase::Live && f.round == g_br.round;
		const bool planted = f.bombState == tf_bomb::StatePlanted && tf_bomb::Planted();
		if( !live || !planted )
		{
			Check( false, "bombround: the round ended or the bomb vanished with every ghost dead (phase %d round %d bomb state %d entity %d, winner %d)", (int)f.phase, f.round, f.bombState, tf_bomb::Planted() ? 1 : 0,
				g_pGameRules->Mode()->DevRoundWinner());
			BombRoundFinish( "invariant broken" );
			return;
		}
		const float watch = g_br.step == 2 ? 3.0f : 1.5f;
		if( now - g_br.t0 < watch )
			return;
		Check( true, "bombround: %.1f s with every ghost%s dead the round is still Live and the bomb planted (%.1f s left)", watch, g_br.step == 4 ? " and every Special Force" : "", f.bombLeft );
		if( g_br.end == 2 && g_br.step == 2 )
		{
			const int n = KillTeam( tf_teams::Team::SpecialForce );
			Check( n > 0 && AliveTeam( tf_teams::Team::SpecialForce ) == 0, "bombround: %d living Special Force killed (needs at least one), none alive", n );
			g_br.step = 5;	// P15cl.1b / P15cl.1c: every bomb round ends at once (Rebel win)
			g_br.t0 = now;
			return;
		}
		CPlantedC4 *b = tf_bomb::Planted();
		if( g_br.end == 0 )
			b->DevDefuseNow();
		else
			b->ForceDetonateNow();
		g_br.step = 3;
		g_br.t0 = now;
		return;
	}
	if( g_br.step == 5 )
	{
		// P15cl.1b / P15cl.1c: bomb planted, every ghost and every Special Force dead: the round ends at once, Rebel win
		if( f.phase == tf_bot::Phase::Ended || f.round != g_br.round )
		{
			const int w = g_pGameRules->Mode()->DevRoundWinner();
			Check( w == (int)tf_round_rules::Winner::Rebel, "bombround: every Special Force dead with the bomb planted: the round ends at once, winner %s (expected rebel), %.1f s after the last death", tf_round_rules::WinnerName( (tf_round_rules::Winner)w ), now - g_br.t0 );
			BombRoundFinish( "done" );
		}
		else if( now - g_br.t0 > 2.0f )
		{
			Check( false, "bombround: the round did not end 2 s after every Special Force died with the bomb planted" );
			BombRoundFinish( "timeout" );
		}
		return;
	}
	if( g_br.step == 3 )
	{
		if( f.phase == tf_bot::Phase::Ended || f.round != g_br.round )
		{
			const int w = g_pGameRules->Mode()->DevRoundWinner();
			const int want = g_br.end == 0 ? (int)tf_round_rules::Winner::SpecialForce : (int)tf_round_rules::Winner::Rebel;
			Check( w == want, "bombround: the %s ends the round: winner %s (expected %s)", g_br.end == 0 ? "defuse" : "blast", tf_round_rules::WinnerName( (tf_round_rules::Winner)w ), tf_round_rules::WinnerName( (tf_round_rules::Winner)want ));
			BombRoundFinish( "done" );
		}
		else if( now - g_br.t0 > 8.0f )
		{
			Check( false, "bombround: the round did not end 8 s after the bomb ended (bomb state %d)", f.bombState );
			BombRoundFinish( "timeout" );
		}
	}
}

// ---- P15cu.5 (AC1 - AC3): the ghost knife from behind. tf_test_ghost backstab <attacker#> <victim#> <front|behind|arc>: the attacker (a living ghost, a human or a bot) knifes the Special Force
// player <victim#> (100 HP... set to 1000 for the measure, Kevlar 100, or none) from the front, from straight behind, or at 30, 44, 46 and 90 degrees off straight behind, a slash and a full stab
// each (the real tf_player_melee code, the real shield / armour / TakeDamage path). The victim's pitch is also tilted (looking up): the flat angle decides. One line per case.
namespace
{
bool BackstabCase( CBasePlayer *att, CBasePlayer *vic, const char *label, float offDeg, int side, bool stab, bool armour, bool lookUp )
{
	const tf_melee::Def *d = tf_melee::DefFor( WEAPON_KNIFE );
	if( !d )
		return false;
	vic->pev->health = 1000.0f;
	vic->pev->armorvalue = armour ? 100.0f : 0.0f;
	vic->m_iTfArmorKind = armour ? (int)tf_loadout_choice::ArmorKind::Kevlar : (int)tf_loadout_choice::ArmorKind::None;
	vic->pev->velocity = g_vecZero;
	vic->pev->angles.x = lookUp ? -70.0f : 0.0f;
	vic->pev->v_angle.x = lookUp ? -70.0f : 0.0f;
	const float pi = 3.14159265358979f;
	const float ang = ( vic->pev->angles.y + 180.0f + side * offDeg ) * pi / 180.0f;
	const Vector dir( cosf( ang ), sinf( ang ), 0.0f );
	att->pev->origin = vic->pev->origin + dir * 40.0f;
	UTIL_SetOrigin( att, att->pev->origin );
	att->pev->velocity = g_vecZero;
	const Vector eyeToChest = vic->pev->origin - ( att->pev->origin + att->pev->view_ofs );
	const float horiz = sqrtf( eyeToChest.x * eyeToChest.x + eyeToChest.y * eyeToChest.y );
	att->pev->v_angle = Vector( atan2f( -eyeToChest.z, horiz ) * 180.0f / pi, UTIL_VecToYaw( eyeToChest ), 0.0f );
	att->pev->angles = att->pev->v_angle;
	att->pev->fixangle = 1;
	const bool attBot = ( att->pev->flags & FL_FAKECLIENT ) != 0, vicBot = ( vic->pev->flags & FL_FAKECLIENT ) != 0;
	const int raw = stab ? tf_melee::StabDamage( *d, d->stabReach, 1.0f ) : tf_melee::SlashDamage( *d );
	const float base = (float)tf_melee::BotBonusDamage( raw, attBot, !vicBot );
	const float mult = offDeg <= 45.0f ? 1.5f : 1.0f;
	const float want = base * mult * ( armour ? 0.9f : 1.0f );
	const float h0 = vic->pev->health;
	bool touched = true;
	if( stab )
	{
		TraceResult tr;
		tf_player_melee::Hit h;
		touched = tf_player_melee::TraceMelee( att, d->stabReach, tr, h ) && h.target == vic;
		if( touched )
			tf_player_melee::ApplyMeleeDamage( att, *d, h, raw, d->stabSound );
	}
	else
		touched = tf_player_melee::Slash( att, *d, "knife" ) == tf_melee::SlashResult::Flesh;
	const float lost = h0 - vic->pev->health;
	const bool ok = touched && fabsf( lost - want ) <= 1.01f && ( want < 100.0f || lost >= 100.0f );
	Check( ok, "backstab %s: %s %s, %s, %s: lost %.0f HP, expected %.2f (base %.0f x %.1f%s), the full stab %s a 100 HP man", label, attBot ? "bot ghost" : "human ghost", stab ? "stab" : "slash",
		armour ? "Kevlar" : "no armour", lookUp ? "victim looking up" : "victim level", lost, want, base, mult, armour ? " x 0.9" : "", lost >= 100.0f ? "kills" : "does not kill" );
	vic->pev->health = 1000.0f;
	return ok;
}

void CmdBackstab( void )
{
	CBasePlayer *att = PlayerAt( CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 0 ), *vic = PlayerAt( CMD_ARGC() > 3 ? atoi( CMD_ARGV( 3 )) : 0 );
	const char *mode = CMD_ARGC() > 4 ? CMD_ARGV( 4 ) : "behind";
	if( !att || !vic || att == vic || !tf_ghost_server::IsGhost( att ) || vic->m_tfTeam != tf_teams::Team::SpecialForce || !vic->IsAlive())
	{
		Check( false, "backstab: usage tf_test_ghost backstab <ghost client#> <living Special Force client#> <front|behind|arc>" );
		return;
	}
	if( !strcmp( mode, "front" ))
	{
		for( int stab = 0; stab < 2; stab++ )
			BackstabCase( att, vic, "front", 180.0f, 1, stab != 0, true, false );
	}
	else if( !strcmp( mode, "behind" ))
	{
		for( int stab = 0; stab < 2; stab++ )
			for( int armour = 1; armour >= 0; armour-- )
				BackstabCase( att, vic, "behind", 0.0f, 1, stab != 0, armour != 0, false );
	}
	else
	{
		const float offs[4] = { 30.0f, 44.0f, 46.0f, 90.0f };
		for( int k = 0; k < 4; k++ )
			for( int side = -1; side <= 1; side += 2 )
				for( int up = 0; up < 2; up++ )
				{
					char label[48];
					snprintf( label, sizeof( label ), "arc %.0f deg (side %d)", offs[k], side );
					BackstabCase( att, vic, label, offs[k], side, false, true, up != 0 );
				}
	}
}
}

namespace
{
void Cmd_TestGhost_f( void )
{
	g_passed = g_failed = 0;
	const char *what = CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : "equip";
	if( !strcmp( what, "bombround" ))
	{
		CmdBombRound();	// P15cl.1: any bomb-defuse round, Ghost or not (the default game play is the regression check); a frame stage, its summary line is printed when it finishes
		return;
	}
	if( !g_pGameRules || !tf_ghost_server::MatchOn())
	{
		ALERT( at_console, "TFGHOSTTEST FAIL no Ghost match (tf_mode ghost on a de_ / cs_ / as_ map, multiplayer)\n" );
		return;
	}
	if( !strcmp( what, "equip" ))
		CmdEquip();
	else if( !strcmp( what, "pickup" ))
		CmdPickup();
	else if( !strcmp( what, "vipkit" ))
		CmdVipKit();
	else if( !strcmp( what, "sfsniper" ))
		CmdSfSniper();
	else if( !strcmp( what, "sfbots" ))
		CmdSfBots();
	else if( !strcmp( what, "view" ))
		CmdView();
	else if( !strcmp( what, "speed" ))
		CmdSpeed();
	else if( !strcmp( what, "viewmodel" ))
		CmdViewModel();
	else if( !strcmp( what, "immune" ))
		CmdImmune();
	else if( !strcmp( what, "botshield" ))
		CmdBotShield();
	else if( !strcmp( what, "backstab" ))
		CmdBackstab();
	else if( !strcmp( what, "armour" ))
		CmdArmour();
	else if( !strcmp( what, "damage" ))
		CmdDamage();
	else
	{
		ALERT( at_console, "TFGHOSTTEST FAIL unknown stage %s (equip, pickup, vipkit, sfsniper, sfbots, view, speed, viewmodel, immune, botshield, armour, damage, backstab, bombround)\n", what );
		return;
	}
	ALERT( at_console, "tf_test_ghost %s: %d passed, %d failed\n", what, g_passed, g_failed );
}
}

void TF_GhostEquip_RegisterTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_ghost", Cmd_TestGhost_f );
}
#endif // TF_DEV_TESTS
