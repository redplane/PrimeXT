/*
tf_vip_test.cpp - Tactical Force P15ba.1: tf_test_vip and tf_dev_vip_draw (test build only)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules.h"
#include "gamerules/tf_mode.h"
#include "tf_vip_test.h"
#include "tf_vip_zone.h"
#include "weapons.h"
#include "gamerules/tf_vip_mode.h"
#include "tf_vip_rules.h"
#include "tf_loadout_server.h"
#include "tf_loadout_choice.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_ammo.h"
#include "weapons/tf_weapon_switch.h"
#include <stdarg.h>
#include <stdio.h>

#ifdef TF_DEV_TESTS
static cvar_t tf_dev_vip_draw_cvar = { "tf_dev_vip_draw", "0", 0 };	// 1: the escape zone boxes drawn as beams, refreshed once a second

static void Cmd_TestVip_f( void )
{
	const char *what = CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : "status";
	const char *mode = g_pGameRules && g_pGameRules->Mode() ? tf_game_mode::Name( g_pGameRules->Mode()->Kind()) : "none";
	if( !strcmp( what, "zone" ))
	{
		Vector mn, mx;
		const int n = tf_vip_zone::Count();
		for( int i = 0; i < n; i++ )
			if( tf_vip_zone::Bounds( i, mn, mx ))
				ALERT( at_console, "TFVIP zone %d mins=(%.0f %.0f %.0f) maxs=(%.0f %.0f %.0f)\n", i, mn.x, mn.y, mn.z, mx.x, mx.y, mx.z );
		if( n == 0 )
			ALERT( at_console, "TFVIP zone none\n" );
	}
	else if( !strcmp( what, "start" ))
	{
		CBaseEntity *s = tf_vip_zone::Start();
		if( s )
			ALERT( at_console, "TFVIP start origin=(%.0f %.0f %.0f)\n", s->pev->origin.x, s->pev->origin.y, s->pev->origin.z );
		else
			ALERT( at_console, "TFVIP start none\n" );
	}
	else if( !strcmp( what, "status" ))
	{
		ALERT( at_console, "TFVIP status mode=%s zones=%d starts=%d map=%s\n", mode, tf_vip_zone::Count(), tf_vip_zone::StartCount(), STRING( gpGlobals->mapname ));
		if( !tf_vip_mode::RunTestStage( what ))
			ALERT( at_console, "TFVIPTEST %s status: ok mode=%s (no VIP round, no VIP)\n", gpGlobals->maxClients > 1 ? "multiplayer" : "single-player", mode );
	}
	else if( !tf_vip_mode::RunTestStage( what ))
		ALERT( at_console, "TFVIPTEST %s %s: FAIL not a VIP round (mode=%s)\n", gpGlobals->maxClients > 1 ? "multiplayer" : "single-player", what, mode );
}

// box beams: the 12 edges of every zone, sent to the listen-server host once a second (a beam lives 1.2 s)
static void DrawBox( edict_t *host, const Vector &mn, const Vector &mx )
{
	const Vector c[8] = { Vector( mn.x, mn.y, mn.z ), Vector( mx.x, mn.y, mn.z ), Vector( mx.x, mx.y, mn.z ), Vector( mn.x, mx.y, mn.z ),
		Vector( mn.x, mn.y, mx.z ), Vector( mx.x, mn.y, mx.z ), Vector( mx.x, mx.y, mx.z ), Vector( mn.x, mx.y, mx.z ) };
	const int e[12][2] = { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 0 }, { 4, 5 }, { 5, 6 }, { 6, 7 }, { 7, 4 }, { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 } };
	for( int i = 0; i < 12; i++ )
	{
		MESSAGE_BEGIN( MSG_ONE, SVC_TEMPENTITY, nullptr, host );
			WRITE_BYTE( TE_BEAMPOINTS );
			WRITE_COORD( c[e[i][0]].x ); WRITE_COORD( c[e[i][0]].y ); WRITE_COORD( c[e[i][0]].z );
			WRITE_COORD( c[e[i][1]].x ); WRITE_COORD( c[e[i][1]].y ); WRITE_COORD( c[e[i][1]].z );
			WRITE_SHORT( g_sModelIndexLaser );
			WRITE_BYTE( 0 );	// frame start
			WRITE_BYTE( 10 );	// framerate
			WRITE_BYTE( 12 );	// life (0.1 s units)
			WRITE_BYTE( 8 );	// width
			WRITE_BYTE( 0 );	// noise
			WRITE_BYTE( 80 ); WRITE_BYTE( 255 ); WRITE_BYTE( 80 );	// green
			WRITE_BYTE( 255 );	// brightness
			WRITE_BYTE( 10 );	// speed
		MESSAGE_END();
	}
}
#endif

namespace tf_vip_test
{
void Think( void )
{
#ifdef TF_DEV_TESTS
	static float s_next = 0.0f;
	if( tf_dev_vip_draw_cvar.value == 0.0f || gpGlobals->time < s_next || IS_DEDICATED_SERVER())
		return;
	s_next = gpGlobals->time + 1.0f;
	edict_t *host = INDEXENT( 1 );
	if( FNullEnt( host ) || !( host->v.flags & FL_CLIENT ))
		return;
	Vector mn, mx;
	for( int i = 0; tf_vip_zone::Bounds( i, mn, mx ); i++ )
		DrawBox( host, mn, mx );
#endif
}

void Register( void )
{
#ifdef TF_DEV_TESTS
	CVAR_REGISTER( &tf_dev_vip_draw_cvar );
	g_engfuncs.pfnAddServerCommand( "tf_test_vip", Cmd_TestVip_f );
#endif
}
}

// ---- P15ba.3: the equipment stages of tf_test_vip (kit, armour, drop, pickup, give, change, switch, throw, next) ----
#ifdef TF_DEV_TESTS
namespace
{
const char *SpMpName( void ) { return gpGlobals->maxClients > 1 ? "multiplayer" : "single-player"; }

void ReportStage( const char *stage, bool ok, const char *fmt, ... )
{
	char buf[256];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	ALERT( at_console, "TFVIPTEST %s %s: %s %s\n", SpMpName(), stage, ok ? "ok" : "FAIL", buf );
}

CBasePlayer *PlayerAtIndex( int i )
{
	CBasePlayer *p = i > 0 ? (CBasePlayer *)UTIL_PlayerByIndex( i ) : nullptr;
	return p && p->IsPlayer() ? p : nullptr;
}

int ReserveOfClass( CBasePlayer *pl, const char *classname, int *maxCarry = nullptr )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( classname );
	if( !e )
		return -1;
	const char *an = CBaseWeaponContext::ItemInfoArray[e->weaponId].pszAmmo1;
	const tf_ammo::AmmoType *at = an ? tf_ammo::ByName( an ) : nullptr;
	if( !at )
		return -1;
	if( maxCarry )
		*maxCarry = at->maxCarry;
	const int idx = CBasePlayer::GetAmmoIndex( at->name );
	return idx >= 0 ? pl->AmmoInventory( idx ) : -1;
}

int ItemTotal( CBasePlayer *pl )
{
	int n = 0;
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
			n++;
	return n;
}

bool ActiveIsClass( CBasePlayer *pl, const char *classname )
{
	return pl->m_pActiveItem && !strcmp( STRING( pl->m_pActiveItem->pev->classname ), classname );
}

int BoxCount( void )
{
	int n = 0;
	for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, "weaponbox" )) != nullptr; )
		n++;
	return n;
}

// exactly the five kit items and nothing else; fills `why`
bool KitComplete( CBasePlayer *pl, char *why, int whySize )
{
	why[0] = 0;
	if( ItemTotal( pl ) != tf_vip_rules::KitCount())
	{
		snprintf( why, whySize, "carries %d items (want %d)", ItemTotal( pl ), tf_vip_rules::KitCount());
		return false;
	}
	for( int i = 0; i < tf_vip_rules::KitCount(); i++ )
		if( !pl->HasNamedPlayerItem( tf_vip_rules::KitAt( i ).classname ))
		{
			snprintf( why, whySize, "missing %s", tf_vip_rules::KitAt( i ).classname );
			return false;
		}
	return true;
}

struct ThrowCheck { int idx = 0; float start = 0.0f; int phase = 0; int boxes = 0; } g_throw;
}

namespace tf_vip_test
{
bool IsEquipStage( const char *what )
{
	static const char *names[] = { "kit", "armour", "drop", "pickup", "give", "change", "switch", "throw", "next", "cam" };
	for( const char *n : names )
		if( !strcmp( what, n ))
			return true;
	return false;
}

void ThinkEquip( void )
{
	if( g_throw.idx <= 0 )
		return;
	CBasePlayer *vip = PlayerAtIndex( g_throw.idx );
	if( !vip )
	{
		g_throw.idx = 0;
		return;
	}
	const float t = gpGlobals->time - g_throw.start;
	if( g_throw.phase == -1 )
	{
		if( t >= 1.5f )
		{
			g_throw.start = gpGlobals->time;
			g_throw.phase = 0;
			vip->pev->angles = Vector( -20.0f, vip->pev->v_angle.y, 0 );	// as tf_test_grenade throw: a lob, Fire held 1.7 s (pullpin, then the throw at the release)
			vip->pev->v_angle = vip->pev->angles;
			vip->pev->fixangle = 1;
			vip->m_iTfDevForceButtons |= IN_ATTACK;
			vip->m_flTfDevForceUntil = gpGlobals->time + 1.7f;
		}
		return;
	}
	if( g_throw.phase == 0 && t >= 4.0f )
	{
		// the grenade has left: the slot is empty; an M61 lies at his feet
		const bool gone = !vip->HasNamedPlayerItem( "weapon_m61" ) && ReserveOfClass( vip, "weapon_m61" ) == 0;
		CBaseEntity *e = CreateEntityByName( "weapon_m61" );
		if( e )
		{
			e->SetAbsOrigin( vip->GetAbsOrigin());
			e->pev->spawnflags |= SF_NORESPAWN;
			DispatchSpawn( e->edict());
			DispatchTouch( e->edict(), vip->edict());
		}
		ReportStage( "throw-1", gone, "after the throw the grenade slot is %s (M61 reserve %d)", gone ? "empty" : "NOT empty", ReserveOfClass( vip, "weapon_m61" ));
		g_throw.phase = 1;
	}
	else if( g_throw.phase == 1 && t >= 9.5f )
	{
		const bool still = !vip->HasNamedPlayerItem( "weapon_m61" ) && ReserveOfClass( vip, "weapon_m61" ) == 0;
		for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, "weapon_m61" )) != nullptr; )
			if( !e->pev->owner )
				UTIL_Remove( e );
		ReportStage( "throw", still, "5 s with an M61 at his feet: the grenade slot stays empty" );
		g_throw.idx = 0;
	}
}

bool RunEquipStage( const char *what, CBasePlayer *vip, int formerIdx )
{
	if( !vip || !vip->IsAlive())
	{
		ReportStage( what, false, "needs a living VIP" );
		return true;
	}
	char why[96];
	if( !strcmp( what, "kit" ))
	{
		int mx = 0;
		const bool complete = KitComplete( vip, why, sizeof( why ));
		const int reserve = ReserveOfClass( vip, "weapon_deagle", &mx );
		const int m61 = ReserveOfClass( vip, "weapon_m61" ), fb = ReserveOfClass( vip, "weapon_flashbang" );
		ReportStage( "kit", complete && ActiveIsClass( vip, tf_vip_rules::kKitInHand ) && reserve == mx && m61 == 1 && fb == 1 && (int)vip->pev->armorvalue == 200 && vip->ArmourCap() == 200,
			"complete=%d(%s) active=%s deagle-reserve=%d/%d m61=%d flashbang=%d armour=%.0f cap=%d", complete ? 1 : 0, why, vip->m_pActiveItem ? STRING( vip->m_pActiveItem->pev->classname ) : "none",
			reserve, mx, m61, fb, vip->pev->armorvalue, vip->ArmourCap());
	}
	else if( !strcmp( what, "armour" ))
	{
		CBasePlayer *o = PlayerAtIndex( CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 0 );
		if( !o || o == vip || !o->IsAlive())
		{
			ReportStage( "armour", false, "needs a living non-VIP client number (tf_test_vip armour <client#>)" );
			return true;
		}
		const float va = vip->pev->armorvalue, oa = o->pev->armorvalue;
		vip->pev->armorvalue = 0;
		o->pev->armorvalue = 0;
		vip->TakeArmor( 300 );
		o->TakeArmor( 300 );
		const float v2 = vip->pev->armorvalue, o2 = o->pev->armorvalue;
		const int oc = o->ArmourCap();
		vip->pev->armorvalue = va;
		o->pev->armorvalue = oa;
		ReportStage( "armour", v2 == 200.0f && o2 == 100.0f && oc == 100, "TakeArmor(300): VIP -> %.0f (cap %d), client %d -> %.0f (cap %d)", v2, vip->ArmourCap(), o->entindex(), o2, oc );
	}
	else if( !strcmp( what, "drop" ))
	{
		const int boxes = BoxCount(), items = ItemTotal( vip );
		vip->DropPlayerItem( nullptr, false );
		vip->DropPlayerItem( nullptr, true );
		vip->DropPlayerItem( (char *)"weapon_deagle", false );
		vip->DropPlayerItem( (char *)"weapon_ballisticshield", true );
		vip->DropPlayerItem( (char *)"weapon_m61", true );
		const bool complete = KitComplete( vip, why, sizeof( why ));
		ReportStage( "drop", complete && BoxCount() == boxes && ItemTotal( vip ) == items, "items %d -> %d, boxes %d -> %d (%s)", items, ItemTotal( vip ), boxes, BoxCount(), why );
	}
	else if( !strcmp( what, "pickup" ))
	{
		const char *kind = CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "weapon";
		const int items = ItemTotal( vip );
		bool ok = false;
		char detail[96] = "";
		if( !strcmp( kind, "weapon" ))
		{
			CBaseEntity *e = CreateEntityByName( "weapon_awp" );
			if( e )
			{
				e->SetAbsOrigin( vip->GetAbsOrigin());
				e->pev->spawnflags |= SF_NORESPAWN;
				DispatchSpawn( e->edict());
				DispatchTouch( e->edict(), vip->edict());
				ok = !vip->HasNamedPlayerItem( "weapon_awp" ) && ItemTotal( vip ) == items;
				UTIL_Remove( e );
			}
		}
		else if( !strcmp( kind, "ammo" ))
		{
			const int before = ReserveOfClass( vip, "weapon_awp" );
			CBaseEntity *e = CreateEntityByName( "ammo_338mag" );
			if( e )
			{
				e->SetAbsOrigin( vip->GetAbsOrigin());
				DispatchSpawn( e->edict());
				DispatchTouch( e->edict(), vip->edict());
				const int after = ReserveOfClass( vip, "weapon_awp" );
				ok = before == after;
				snprintf( detail, sizeof( detail ), "338mag %d -> %d", before, after );
				UTIL_Remove( e );
			}
		}
		else if( !strcmp( kind, "armoury" ))
		{
			CBaseEntity *ar = CreateEntityByName( "armoury_entity" );
			edict_t *ed = ar ? ar->edict() : nullptr;
			if( !FNullEnt( ed ))
			{
				char cn[] = "armoury_entity", k[] = "item", v[] = "4";
				KeyValueData kv = { cn, k, v, 0 };
				DispatchKeyValue( ed, &kv );
				ar->SetAbsOrigin( vip->GetAbsOrigin());
				DispatchSpawn( ed );
				CBaseEntity::Instance( ed )->Touch( vip );
				ok = !vip->HasNamedPlayerItem( "weapon_ak47" ) && ItemTotal( vip ) == items;
				UTIL_Remove( CBaseEntity::Instance( ed ));
			}
		}
		else if( !strcmp( kind, "box" ))
		{
			// a weapon box a bot dropped (the real drop path) lies at his feet: it is not taken (tf_test_vip pickup box [dropper client#], default 2)
			CBasePlayer *o = PlayerAtIndex( CMD_ARGC() > 3 ? atoi( CMD_ARGV( 3 )) : 2 );
			CWeaponBox *box = nullptr;
			if( o && o != vip && o->IsAlive())
			{
				const int boxes = BoxCount();
				for( int t = 0; t < MAX_ITEM_TYPES && !box; t++ )
					for( CBasePlayerItem *it = o->m_rgpPlayerItems[t]; it && !box; it = it->m_pNext )
						if( o->TF_DropItem( it, false ))
						{
							for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, "weaponbox" )) != nullptr; )
								if( e->pev->owner == o->edict())
									box = (CWeaponBox *)e;
							break;
						}
				if( box && BoxCount() > boxes )
				{
					box->SetAbsOrigin( vip->GetAbsOrigin());
					box->SetAbsVelocity( g_vecZero );
					box->m_flDropperNoTakeUntil = 0.0f;
					box->pev->flags |= FL_ONGROUND;
					DispatchTouch( box->edict(), vip->edict());
					ok = !( box->pev->flags & FL_KILLME ) && ItemTotal( vip ) == items;
					snprintf( detail, sizeof( detail ), "box of client %d, killme=%d", o->entindex(), ( box->pev->flags & FL_KILLME ) ? 1 : 0 );
					UTIL_Remove( box );
				}
				else
					snprintf( detail, sizeof( detail ), "client %d dropped nothing", o->entindex());
			}
			else
				snprintf( detail, sizeof( detail ), "needs a living non-VIP dropper" );
		}
		ReportStage( "pickup", ok, "kind=%s items %d -> %d %s", kind, items, ItemTotal( vip ), detail );
	}
	else if( !strcmp( what, "give" ))
	{
		const int items = ItemTotal( vip );
		vip->GiveNamedItem( "weapon_ak47" );
		for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, "weapon_ak47" )) != nullptr; )
			if( !e->pev->owner )
				UTIL_Remove( e );	// the refused gun stays on the floor at his feet: clear it
		ReportStage( "give", !vip->HasNamedPlayerItem( "weapon_ak47" ) && ItemTotal( vip ) == items, "give weapon_ak47 refused, items %d -> %d", items, ItemTotal( vip ));
	}
	else if( !strcmp( what, "change" ))
	{
		tf_loadout_choice::Verdict v = tf_loadout_choice::Verdict::Allowed;
		const tf_loadout_server::ApplyResult r = tf_loadout_server::Apply( vip, "1,ak47,glock17,knife,m61,flashbang", &v );
		const bool complete = KitComplete( vip, why, sizeof( why ));
		ReportStage( "change", r == tf_loadout_server::ApplyResult::Refused && v == tf_loadout_choice::Verdict::ModeForbids && complete, "apply result=%d verdict=%s kit=%s", (int)r, tf_loadout_choice::VerdictName( v ), complete ? "intact" : why );
	}
	else if( !strcmp( what, "switch" ))
	{
		int okCount = 0;
		for( int i = 0; i < tf_vip_rules::KitCount(); i++ )
		{
			vip->SelectItem( tf_vip_rules::KitAt( i ).classname, tf_weapon_switch::How::Instant );
			if( ActiveIsClass( vip, tf_vip_rules::KitAt( i ).classname ))
				okCount++;
		}
		vip->SelectItem( tf_vip_rules::kKitInHand, tf_weapon_switch::How::Instant );
		ReportStage( "switch", okCount == tf_vip_rules::KitCount(), "%d of %d kit items became active in turn", okCount, tf_vip_rules::KitCount());
	}
	else if( !strcmp( what, "throw" ))
	{
		vip->SelectItem( "weapon_m61", tf_weapon_switch::How::Instant );
		g_throw = ThrowCheck();
		g_throw.phase = -1;	// the draw runs first; ThinkEquip then holds Fire (tf_test_grenade throw)
		g_throw.idx = vip->entindex();
		g_throw.start = gpGlobals->time;
	}
	else if( !strcmp( what, "cam" ))
	{
		// tf_test_vip cam <right|back-right|behind|left|front> [dist] [host client#, default 1]: puts the host next to the VIP, looking at him (screenshots of the shield on his back)
		const char *side = CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "right";
		const float dist = CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : 80.0f;
		CBasePlayer *host = PlayerAtIndex( CMD_ARGC() > 4 ? atoi( CMD_ARGV( 4 )) : 1 );
		if( !host || host == vip )
		{
			ReportStage( "cam", false, "needs a host client that is not the VIP" );
			return true;
		}
		const float yaw = vip->pev->angles.y * (float)M_PI / 180.0f;
		const Vector f( cosf( yaw ), sinf( yaw ), 0 ), r( sinf( yaw ), -cosf( yaw ), 0 );
		Vector off = r * dist;	// right
		if( !strcmp( side, "back-right" ))
			off = r * dist * 0.7071f - f * dist * 0.7071f;
		else if( !strcmp( side, "behind" ))
			off = -f * dist;
		else if( !strcmp( side, "left" ))
			off = -r * dist;
		else if( !strcmp( side, "front" ))
			off = f * dist;
		const Vector p = vip->GetAbsOrigin() + off;
		UTIL_SetOrigin( host, p );
		host->pev->velocity = g_vecZero;
		const Vector d = vip->GetAbsOrigin() - p;
		host->pev->angles = Vector( 0, atan2f( d.y, d.x ) * 180.0f / (float)M_PI, 0 );
		host->pev->v_angle = host->pev->angles;
		host->pev->fixangle = 1;
		ReportStage( "cam", true, "side=%s dist=%.0f host=(%.0f %.0f %.0f) vip=(%.0f %.0f %.0f) vip-yaw=%.0f", side, dist, p.x, p.y, p.z, vip->GetAbsOrigin().x, vip->GetAbsOrigin().y, vip->GetAbsOrigin().z, vip->pev->angles.y );
	}
	else if( !strcmp( what, "next" ))
	{
		CBasePlayer *f = PlayerAtIndex( formerIdx );
		const char *own = CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "weapon_ak47";
		const bool isVip = f && g_pGameRules->Mode()->IsVip( f );
		if( !f || f == vip || !f->IsAlive())
		{
			ReportStage( "next", false, "no living former VIP (index %d)", formerIdx );
			return true;
		}
		ReportStage( "next", !isVip && f->ArmourCap() == 100 && (int)f->pev->armorvalue == 0 && f->HasNamedPlayerItem( own ) && !f->HasNamedPlayerItem( "weapon_ballisticshield" ),
			"former VIP %d: vip=%d cap=%d armour=%.0f has %s=%d shield=%d", formerIdx, isVip ? 1 : 0, f->ArmourCap(), f->pev->armorvalue, own, f->HasNamedPlayerItem( own ) ? 1 : 0, f->HasNamedPlayerItem( "weapon_ballisticshield" ) ? 1 : 0 );
	}
	return true;
}
}
#endif
