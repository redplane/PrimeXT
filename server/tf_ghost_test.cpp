/*
tf_ghost_test.cpp - Tactical Force P15cf.6: tf_test_ghost (test build only)
  tf_test_ghost equip [client#]   the equipment of every living player (or one): Rebel human / Rebel bot / Special Force
  tf_test_ghost view              (P15cf.7) a still ghost is not sent to Special Force, the opacity per state, the Rebel view, no shadow, the radar
  tf_test_ghost viewmodel         (P15cg.3) the view model code of a ghost (still 1, walk 14, run 27, strike 27) and a Special Force player (0)
  tf_test_ghost speed             (P15cf.8) maxspeed and the tfgh key of every player against the ghost speed rule
  tf_test_ghost bombround <a|b|real> [defuse|explode|sfdead]  (P15cl.1) a planted bomb decides the round with every ghost dead
  tf_test_ghost backstab <ghost#> <Special Force#> <front|behind|arc>  (P15cu.5) the ghost knife (slash and full stab) from the front, from behind and at 30 / 44 / 46 / 90 degrees off behind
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

struct Carry { int guns, frags, flash, shield, knife, c4, others; char list[256]; };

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

void EquipOne( CBasePlayer *pl )
{
	const bool ghostTeam = tf_ghost_server::IsGhostTeam( pl );
	const bool bot = IsBot( pl );
	const bool shieldOk = tf_ghost_rules::ShieldAllowedOn( STRING( gpGlobals->mapname ));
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
		Check( (int)pl->pev->armorvalue == 0, "%s %d has no armour (%d)", kind, n, (int)pl->pev->armorvalue );
		if( bot )	// P15cj.1: a drawn carrier (70 % of the Rebel bots of a round) has the shield on its back, never on an as_ map; a bot with none carries the knife and its flashbang only
			Check(( c.shield == 0 || ( shieldOk && c.shield == 1 )) && FlashCount( pl ) == tf_ghost_rules::kGhostBotFlashbangs && c.flash == 1, "%s %d carries exactly %d flashbang and a shield only as a drawn carrier, never on as_ (flash=%d shield=%d allowed=%d)", kind, n, tf_ghost_rules::kGhostBotFlashbangs, FlashCount( pl ), c.shield, shieldOk ? 1 : 0 );
		else
			Check( c.shield == 0 || shieldOk, "%s %d: a shield only where the map allows it (shield=%d, allowed=%d)", kind, n, c.shield, shieldOk ? 1 : 0 );
	}
	else
	{
		Check( c.guns >= 1 || c.shield >= 1, "%s %d keeps his normal loadout (guns=%d shield=%d)", kind, n, c.guns, c.shield );
		if( tf_ghost_server::MatchOn())	// P15cg.4 (D4.3, D4.5): the Special Force carry no shield in a Ghost match
		{
			Check( c.shield == 0, "%s %d carries no shield in a Ghost match (shield=%d)", kind, n, c.shield );
			if( !bot )
				Check( (int)pl->pev->armorvalue > 0, "%s %d keeps his armour (%d)", kind, n, (int)pl->pev->armorvalue );
		}
	}
}

void CmdEquip( void )
{
	if( CMD_ARGC() <= 2 )	// P15cg.4 (D4.5): no Special Force bot carries a shield in a Ghost match
	{
		int eligible = 0;
		Check( tf_bot_manager::ShieldCarriersOf( 2, &eligible ) == 0 && tf_bot_manager::ShieldCountOf( 2 ) == 0, "no Special Force bot is a shield carrier in a Ghost match (eligible bots %d)", eligible );
	}
	if( CMD_ARGC() > 2 )
	{
		CBasePlayer *p = PlayerAt( atoi( CMD_ARGV( 2 )));
		if( !p ) { Check( false, "no such client" ); return; }
		EquipOne( p );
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

void CmdPickup( void )
{
	CBasePlayer *pl = PlayerAt( CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 1 );
	if( !pl || !pl->IsAlive())
	{
		Check( false, "pickup needs a living client" );
		return;
	}
	const bool ghostTeam = tf_ghost_server::IsGhostTeam( pl );
	const bool shieldOk = tf_ghost_rules::ShieldAllowedOn( STRING( gpGlobals->mapname ));
	const int n = pl->entindex();
	ALERT( at_console, "TFGHOSTTEST pickup player=%d ghostTeam=%d shieldAllowed=%d\n", n, ghostTeam ? 1 : 0, shieldOk ? 1 : 0 );
	if( !ghostTeam )
	{
		RemoveClass( pl, "weapon_ak47" );
		Check( Touch( pl, "weapon_ak47" ), "special force player %d picks up a gun as before", n );
		RemoveClass( pl, "weapon_ak47" );
		// P15cg.4 (D4.2): a shield is refused on every map: lying on the ground, in an armoury (item 19), in a weaponbox
		RemoveClass( pl, "weapon_ballisticshield" );
		Check( !Touch( pl, "weapon_ballisticshield" ), "special force player %d touching a dropped shield keeps nothing", n );
		{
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
			Check( !FNullEnt( ed ) && !kept, "special force player %d touching an armoury shield keeps nothing", n );
		}
		{
			CBasePlayer *giver = nullptr;
			for( int i = 1; i <= gpGlobals->maxClients && !giver; i++ )
			{
				CBasePlayer *o = PlayerAt( i );
				if( o && o != pl && o->IsAlive() && tf_ghost_server::IsGhostTeam( o ))
					giver = o;
			}
			CWeaponBox *box = nullptr;
			if( giver )
			{
				{
					tf_ghost_server::DevGrantScope grant;
					tf_vip_server::GrantScope botGrant;	// a bot refuses a shield outside a grant (CanHavePlayerItemDefault)
					RemoveClass( giver, "weapon_ballisticshield" );
					giver->GiveNamedItem( "weapon_ballisticshield" );
				}
				CBasePlayerItem *it = nullptr;
				for( int t = 0; t < MAX_ITEM_TYPES && !it; t++ )
					for( CBasePlayerItem *i2 = giver->m_rgpPlayerItems[t]; i2 && !it; i2 = i2->m_pNext )
						if( !strcmp( STRING( i2->pev->classname ), "weapon_ballisticshield" ))
							it = i2;
				if( it && giver->TF_DropItem( it, false ))
					for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, "weaponbox" )) != nullptr; )
						if( e->pev->owner == giver->edict())
							box = (CWeaponBox *)e;
			}
			if( box )
			{
				box->SetAbsOrigin( pl->GetAbsOrigin());
				box->SetAbsVelocity( g_vecZero );
				box->m_flDropperNoTakeUntil = 0.0f;
				box->pev->flags |= FL_ONGROUND;
				DispatchTouch( box->edict(), pl->edict());
				Check( !pl->HasNamedPlayerItem( "weapon_ballisticshield" ), "special force player %d touching a weaponbox with a shield keeps nothing", n );
				UTIL_Remove( box );
			}
			else
				ALERT( at_console, "TFGHOSTTEST skip shield weaponbox (no living rebel to drop one)\n" );
		}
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
	// the shield: taken on de_ / cs_, refused on as_
	{
		RemoveClass( pl, "weapon_ballisticshield" );
		const bool got = Touch( pl, "weapon_ballisticshield" );
		Check( got == shieldOk, "rebel %d %s a shield (map allows=%d)", n, got ? "picks up" : "refuses", shieldOk ? 1 : 0 );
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

// tf_test_ghost vipkit (P15cg.4, D4.6; an as_ map): the living VIP carries his kit without the shield, the Deagle in hand, armour 200, and a shield touch is refused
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
	Check( !vip->HasNamedPlayerItem( "weapon_ballisticshield" ), "the VIP %d carries no shield in a Ghost match", vip->entindex());
	Check( items == tf_vip_rules::KitCount() - 1, "the VIP carries the kit minus the shield (%d of %d)", items, tf_vip_rules::KitCount() - 1 );
	Check( vip->m_pActiveItem && !strcmp( STRING( vip->m_pActiveItem->pev->classname ), tf_vip_rules::kKitInHand ), "the VIP holds the Deagle" );
	Check( (int)vip->pev->armorvalue == tf_vip_rules::kVipArmour, "the VIP has armour %d", (int)vip->pev->armorvalue );
	Check( !Touch( vip, "weapon_ballisticshield" ), "the VIP touching a shield keeps nothing" );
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

// P15cj.1 (D5, D6): tf_test_ghost botshield, right after a Ghost round start: the Rebel bots that carry the shield are the drawn 70 % (none on an as_ map), each with the knife in hand, no Special Force bot has one
void CmdBotShield( void )
{
	int eligible = 0;
	const int carriers = tf_bot_manager::GhostShieldCarriers( &eligible );
	const bool allowed = tf_ghost_server::ShieldAllowed();
	const int want = tf_ghost_rules::GhostShieldCount( eligible, allowed );
	ALERT( at_console, "TFGHOSTTEST botshield map=%s rebel-bots=%d carriers=%d want=%d allowed=%d\n", STRING( gpGlobals->mapname ), eligible, carriers, want, allowed ? 1 : 0 );
	Check( eligible > 0, "botshield: there are living Rebel bots (%d)", eligible );
	Check( carriers == want, "botshield: %d of %d Rebel bots carry the shield (70 %% rounded = %d, allowed=%d)", carriers, eligible, want, allowed ? 1 : 0 );
	if( !allowed )
		Check( carriers == 0, "botshield: no ghost bot carries a shield on this map (as_)" );
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( !p || !p->IsAlive() || !IsBot( p ))
			continue;
		const bool shield = p->HasNamedPlayerItem( "weapon_ballisticshield" ) ? true : false;
		if( tf_ghost_server::IsGhostTeam( p ) && shield )
		{
			const char *act = p->m_pActiveItem ? STRING( p->m_pActiveItem->pev->classname ) : "";
			CTfBot *b = tf_bot_manager::Find( i );
			Check( !strcmp( act, "weapon_knife" ) || ( b && b->RebelNow().step == tf_bot::GhostApproachStep::ShieldFront ), "botshield: carrier %d has the knife in hand, the shield on its back (active %s)", i, act );
			Check( p->TF_CountItemsInSlot( 0, nullptr, 0 ) == 1, "botshield: carrier %d holds the shield in its Primary slot", i );
		}
		else if( !tf_ghost_server::IsGhostTeam( p ))
			Check( !shield, "botshield: Special Force bot %d carries no shield", i );
	}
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
	else
	{
		ALERT( at_console, "TFGHOSTTEST FAIL unknown stage %s (equip, pickup, vipkit, view, speed, viewmodel, immune, botshield, backstab, bombround)\n", what );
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
