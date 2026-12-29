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
#include "tf_vip_server.h"
#include "weapons/tf_armoury.h"
#include "tf_loadout_server.h"
#include "tf_loadout_choice.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_ammo.h"
#include "weapons/tf_weapon_switch.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_map.h"
#include "bot/tf_bot_nav.h"
#include "nav/tf_nav_world.h"
#include "weapons/tf_magazines.h"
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
	else if( tf_vip_test::IsBanStage( what ))
		tf_vip_test::RunBanStage( what );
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
struct BotVipWatch { float until = 0.0f, next = 0.0f, fightShieldSince = 0.0f; bool raised = false, reported = true; } g_botVip;	// P15ba.6: tf_test_vip botvip (20 s of one line per second); P15ba.8: the posture check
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

// P15ba.6: one line per second: the VIP (role, goal node, distance to the zone node, weapon in hand, in the zone) and the role of every other living bot
static void ThinkBotVip( void )
{
	if( !g_botVip.reported && g_botVip.until <= gpGlobals->time )
	{
		// P15ba.8 (OQ-8.1): the bot VIP carries the shield up while he moves: he raised it at least once in the 20 s
		g_botVip.reported = true;
		ReportStage( "botvip", g_botVip.raised, "end of the watch: the shield was %s in the 20 s", g_botVip.raised ? "raised" : "never raised" );
	}
	if( g_botVip.until <= gpGlobals->time || gpGlobals->time < g_botVip.next || !g_pGameRules || !g_pGameRules->Mode())
		return;
	g_botVip.next = gpGlobals->time + 1.0f;
	const int vipIdx = g_pGameRules->Mode()->VipIndex();
	CBasePlayer *vip = PlayerAtIndex( vipIdx );
	if( !vip || !vip->IsAlive())
	{
		ReportStage( "botvip", false, "no living VIP (index %d)", vipIdx );
		return;
	}
	CTfBot *vb = tf_bot_manager::Find( vipIdx );
	const Vector f = vip->pev->origin + Vector( 0, 0, vip->pev->mins.z );
	const int node = tf_bot_map::NearestVipZoneNode( f );
	const bool shield = vip->m_pActiveItem && !strcmp( STRING( vip->m_pActiveItem->pev->classname ), "weapon_ballisticshield" );
	char others[400] = "";
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAtIndex( i );
		CTfBot *b = i == vipIdx ? nullptr : tf_bot_manager::Find( i );
		if( !p || !b || !p->IsAlive())
			continue;
		strncat( others, UTIL_VarArgs( " %d:%s:%s@%.0f", i, p->m_tfTeam == tf_teams::Team::SpecialForce ? "sf" : "rebel", b->RoleLogName(), ( p->pev->origin - vip->pev->origin ).Length()), sizeof( others ) - strlen( others ) - 1 );
	}
	// P15ba.8 (OQ-8.1): FAIL only when he holds the shield in a fight with a usable gun after the posture hold and the draw ran out (3 s), or never raises it
	const bool fighting = vb && !strcmp( vb->TaskName(), "fight" );
	if( shield )
		g_botVip.raised = true;
	if( !( shield && fighting ))
		g_botVip.fightShieldSince = 0.0f;
	else if( g_botVip.fightShieldSince == 0.0f )
		g_botVip.fightShieldSince = gpGlobals->time;
	const bool stuckUp = g_botVip.fightShieldSince > 0.0f && gpGlobals->time - g_botVip.fightShieldSince > 3.0f;
	ReportStage( "botvip", !stuckUp, "posture=%s vip=%d bot=%d role=%s goalnode=%d zone-node=%d zone-dist=%.0f pos=(%.0f %.0f %.0f) active=%s inzone=%d others=[%s ]", vb && vb->ShieldUp() ? "raise" : "lower", vipIdx, vb ? 1 : 0, vb ? vb->RoleLogName() : "-", vb ? vb->GoalNode() : -1,
		node, node >= 0 ? ( tf_bot_map::Floor( node ) - f ).Length() : -1.0f, f.x, f.y, f.z, vip->m_pActiveItem ? STRING( vip->m_pActiveItem->pev->classname ) : "none", tf_bot_map::InVipZone( f ) ? 1 : 0, others );
}

void ThinkEquip( void )
{
	ThinkBotVip();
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

bool IsBanStage( const char *what )
{
	static const char *names[] = { "ban", "banspawn", "banpickup", "banbot", "banboxes", "zonenodes", "botvip", "node", "route" };
	for( const char *n : names )
		if( !strcmp( what, n ))
			return true;
	return false;
}

// P15ba.4: the expectation of every ban stage is what the active mode bans for this player (nothing in single-player and in a mode that is not a VIP round)
void RunBanStage( const char *what )
{
	CBasePlayer *pl = PlayerAtIndex( CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 0 );
	if( !strcmp( what, "zonenodes" ))
	{
		int nodes[8];
		const int n = tf_bot_map::VipZoneNodes( nodes, 8 );
		char list[96] = "";
		for( int i = 0; i < n && i < 8; i++ )
			strncat( list, UTIL_VarArgs( " %d", nodes[i] ), sizeof( list ) - strlen( list ) - 1 );
		Vector mn, mx;
		const bool zone = tf_vip_zone::Bounds( 0, mn, mx );
		ReportStage( what, n > 0, "nodes=%d list=[%s ] zone0=%s", n, list, zone ? UTIL_VarArgs( "(%.0f %.0f %.0f)-(%.0f %.0f %.0f)", mn.x, mn.y, mn.z, mx.x, mx.y, mx.z ) : "none" );
		return;
	}
	if( !strcmp( what, "node" ))		// node <n>: the origin, flags and links of a waypoint
	{
		const int n = CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : -1;
		const tf_nav::Graph &g = tf_nav_world::Graph();
		if( !g.Valid( n ))
		{
			ReportStage( what, false, "no node %d", n );
			return;
		}
		const tf_nav::Node &nd = g.At( n );
		char links[300] = "";
		for( int i = 0; i < nd.linkCount; i++ )
			strncat( links, UTIL_VarArgs( " %d(f%x)", nd.links[i].to, (unsigned)nd.links[i].flags ), sizeof( links ) - strlen( links ) - 1 );
		ReportStage( what, true, "node=%d origin=(%.0f %.0f %.0f) floor=(%.0f %.0f %.0f) flags=%x links=[%s ]", n, nd.origin.x, nd.origin.y, nd.origin.z, nd.floor.x, nd.floor.y, nd.floor.z, (unsigned)nd.flags, links );
		return;
	}
	if( !strcmp( what, "route" ))		// route <client#>: the waypoint path from that player's feet to the nearest zone node (nodes with their origins, every 8th)
	{
		CBasePlayer *p = PlayerAtIndex( CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 0 );
		if( !p )
		{
			ReportStage( what, false, "needs a client number (tf_test_vip route <client#>)" );
			return;
		}
		const Vector feet = p->pev->origin + Vector( 0, 0, p->pev->mins.z );
		const int from = tf_nav_world::NearestReachableNode( feet, tf_bot_nav::kMask, p->edict());
		const int to = tf_bot_map::NearestVipZoneNode( feet );
		tf_nav::Path *path = new tf_nav::Path();
		const tf_nav::SearchResult r = ( from >= 0 && to >= 0 ) ? tf_nav_world::FindPath( from, to, tf_bot_nav::kMask, nullptr, gpGlobals->time, *path ) : tf_nav::SearchResult::BadStart;
		char list[400] = "";
		if( r == tf_nav::SearchResult::Found )
			for( int i = 0; i < path->count; i += 8 )
			{
				const Vector f = tf_bot_map::Floor( path->nodes[i] );
				strncat( list, UTIL_VarArgs( " %d(%.0f %.0f %.0f)", path->nodes[i], f.x, f.y, f.z ), sizeof( list ) - strlen( list ) - 1 );
			}
		ReportStage( what, r == tf_nav::SearchResult::Found, "from=%d to=%d result=%d nodes=%d cost=%.0f path=[%s ]", from, to, (int)r, r == tf_nav::SearchResult::Found ? path->count : 0, r == tf_nav::SearchResult::Found ? path->cost : 0.0f, list );
		delete path;
		return;
	}
	if( !strcmp( what, "botvip" ))
	{
		g_botVip.until = gpGlobals->time + 20.0f;
		g_botVip.next = 0.0f;
		g_botVip.fightShieldSince = 0.0f;
		g_botVip.raised = false;
		g_botVip.reported = false;
		ReportStage( what, true, "watching the VIP and the bots for 20 s" );
		return;
	}
	if( !strcmp( what, "banbot" ))
	{
		int bots = 0, bad = 0;
		char list[200] = "";
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *b = PlayerAtIndex( i );
			if( !b || !( b->pev->flags & FL_FAKECLIENT ) || !b->IsAlive() || g_pGameRules->Mode()->IsVip( b ))
				continue;
			bots++;
			for( int t = 0; t < MAX_ITEM_TYPES; t++ )
				for( CBasePlayerItem *it = b->m_rgpPlayerItems[t]; it; it = it->m_pNext )
					if( tf_vip_server::Banned( b, it->iWeaponID()))
					{
						bad++;
						strncat( list, UTIL_VarArgs( " %d:%s", i, STRING( it->pev->classname )), sizeof( list ) - strlen( list ) - 1 );
					}
		}
		ReportStage( what, bad == 0, "%d living non-VIP bots, %d carry a banned weapon%s", bots, bad, list );
		return;
	}
	if( !strcmp( what, "banboxes" ))
	{
		// every weapon box lying in the world (the real drop paths: a death drop, a G drop) is touched by this player: the verdict is per weapon in the box
		int boxes = 0, banned = 0, bannedTaken = 0, allowedLeft = 0;
		char taken[200] = "", left[200] = "";
		CBaseEntity *e = nullptr;
		while( pl && pl->IsAlive() && ( e = UTIL_FindEntityByClassname( e, "weaponbox" )) != nullptr )
		{
			CWeaponBox *box = (CWeaponBox *)e;
			CBasePlayerItem *items[8];
			int n = 0;
			for( int t = 0; t < MAX_ITEM_TYPES; t++ )
				for( CBasePlayerItem *it = box->m_rgpPlayerItems[t]; it && n < 8; it = it->m_pNext )
					items[n++] = it;
			if( n == 0 || ( box->pev->flags & FL_KILLME ))
				continue;
			boxes++;
			const char *names[8];
			bool ban[8];
			bool had[8];
			for( int i = 0; i < n; i++ )
			{
				names[i] = STRING( items[i]->pev->classname );
				ban[i] = tf_vip_server::Banned( pl, items[i]->iWeaponID());
				had[i] = pl->HasNamedPlayerItem( names[i] ) ? true : false;
				banned += ban[i] ? 1 : 0;
			}
			if( CMD_ARGC() > 3 && !strcmp( CMD_ARGV( 3 ), "free" ))	// banboxes <client#> free: the toucher's HUD slots of the box's weapons are emptied first (the slot rule would refuse them)
				for( int i = 0; i < n; i++ )
				{
					const int wid = items[i]->iWeaponID();
					if( wid <= 0 || wid >= MAX_WEAPONS )
						continue;
					const int slot = CBaseWeaponContext::ItemInfoArray[wid].iSlot;
					for( int t = 0; t < MAX_ITEM_TYPES; t++ )
					{
						CBasePlayerItem *nx = nullptr;
						for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = nx )
						{
							nx = it->m_pNext;
							if( it->TF_IsBomb() || it->iWeaponID() <= 0 || it->iWeaponID() >= MAX_WEAPONS || CBaseWeaponContext::ItemInfoArray[it->iWeaponID()].iSlot != slot )
								continue;
							if( pl->m_pActiveItem == it )
								g_pGameRules->GetNextBestWeapon( pl, it );
							pl->RemovePlayerItem( it );
							it->Kill();
						}
					}
				}
			for( int i = 0; i < n; i++ )
				had[i] = pl->HasNamedPlayerItem( names[i] ) ? true : false;
			box->SetAbsOrigin( pl->GetAbsOrigin());
			box->SetAbsVelocity( g_vecZero );
			box->m_flDropperNoTakeUntil = 0.0f;
			box->pev->flags |= FL_ONGROUND;
			DispatchTouch( box->edict(), pl->edict());
			for( int i = 0; i < n; i++ )
			{
				const bool now = pl->HasNamedPlayerItem( names[i] ) ? true : false;
				if( now && !had[i] )
				{
					strncat( taken, UTIL_VarArgs( " %s", names[i] ), sizeof( taken ) - strlen( taken ) - 1 );
					bannedTaken += ban[i] ? 1 : 0;
				}
				else if( !now )
					strncat( left, UTIL_VarArgs( " %s", names[i] ), sizeof( left ) - strlen( left ) - 1 );
			}
		}
		ReportStage( what, boxes > 0 && bannedTaken == 0, "player=%d boxes=%d banned-in-boxes=%d banned-taken=%d taken=[%s ] left=[%s ]", pl ? pl->entindex() : 0, boxes, banned, bannedTaken, taken, left );
		(void)allowedLeft;
		return;
	}
	const char *cn = CMD_ARGC() > 3 ? CMD_ARGV( 3 ) : "weapon_awp";
	if( !pl || !pl->IsAlive())
	{
		ReportStage( what, false, "needs a living client number (tf_test_vip %s <client#> ...)", what );
		return;
	}
	const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindByClassname( cn );
	const bool banned = we && tf_vip_server::Banned( pl, we->weaponId );
	if( !strcmp( what, "ban" ))
	{
		ReportStage( what, we != nullptr, "player=%d weapon=%s banned=%d mode=%s vip=%d", pl->entindex(), cn, banned ? 1 : 0, tf_game_mode::Name( g_pGameRules->Mode()->Kind()), g_pGameRules->Mode()->IsVip( pl ) ? 1 : 0 );
		return;
	}
	if( !strcmp( what, "banspawn" ))
	{
		// the loadout of the design: AWP, Glock, knife, M61, flashbang; the equip gives everything the mode does not ban, the first allowed slot in hand
		// P15cm.7b: "banspawn <client#> <primary token>" tries another primary (ak47 for the hostage round check, H48)
		const char *tok = CMD_ARGC() > 3 && strncmp( CMD_ARGV( 3 ), "weapon_", 7 ) ? CMD_ARGV( 3 ) : "awp";
		char wire[96], first[48];
		snprintf( wire, sizeof( wire ), "1,%s,glock18,knife,m61,flashbang", tok );
		snprintf( first, sizeof( first ), "weapon_%s", tok );
		tf_loadout_server::OnUserInfo( pl, wire, "test" );
		tf_loadout_server::Equip( pl, "test" );
		const char *want[] = { first, "weapon_glock18", "weapon_knife", "weapon_m61", "weapon_flashbang" };
		bool ok = true;
		char held[160] = "", wrong[160] = "";
		for( const char *w : want )
		{
			const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( w );
			const bool has = pl->HasNamedPlayerItem( w ) ? true : false;
			const bool expect = e && !tf_vip_server::Banned( pl, e->weaponId );
			if( has )
				strncat( held, UTIL_VarArgs( "%s%s", held[0] ? "," : "", w ), sizeof( held ) - strlen( held ) - 1 );
			if( has != expect )
			{
				ok = false;
				strncat( wrong, UTIL_VarArgs( " %s", w ), sizeof( wrong ) - strlen( wrong ) - 1 );
			}
		}
		const char *inHand = pl->m_pActiveItem ? STRING( pl->m_pActiveItem->pev->classname ) : "none";
		ReportStage( what, ok, "holds=%s active=%s wrong=%s", held, inHand, wrong[0] ? wrong : "none" );
		return;
	}
	// banpickup <client#> <classname> [weapon|box|armoury]: the item lies at his feet (a touch); the verdict is "taken" == "not banned"
	const char *kind = CMD_ARGC() > 4 ? CMD_ARGV( 4 ) : "weapon";
	if( !we )
	{
		ReportStage( what, false, "unknown weapon %s", cn );
		return;
	}
	const bool had = pl->HasNamedPlayerItem( cn ) ? true : false;
	// the target's HUD slot is freed first (another weapon in it would refuse the pickup for the slot rule, not for the ban)
	int freed = 0;
	if( !had && we->weaponId > 0 && we->weaponId < MAX_WEAPONS )
	{
		const int slot = CBaseWeaponContext::ItemInfoArray[we->weaponId].iSlot;
		for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		{
			CBasePlayerItem *next = nullptr;
			for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = next )
			{
				next = it->m_pNext;
				if( it->TF_IsBomb() || it->iWeaponID() <= 0 || it->iWeaponID() >= MAX_WEAPONS || CBaseWeaponContext::ItemInfoArray[it->iWeaponID()].iSlot != slot )
					continue;
				if( pl->m_pActiveItem == it )
					g_pGameRules->GetNextBestWeapon( pl, it );
				pl->RemovePlayerItem( it );
				it->Kill();
				freed++;
			}
		}
	}
	bool taken = false;
	if( !strcmp( kind, "armoury" ))
	{
		int item = -1;
		for( int i = 0; i < tf_armoury::Count() && item < 0; i++ )
			if( tf_armoury::At( i ).classname && !strcmp( tf_armoury::At( i ).classname, cn ))
				item = tf_armoury::At( i ).item;
		if( item < 0 )
		{
			ReportStage( what, false, "no armoury item for %s", cn );
			return;
		}
		CBaseEntity *ar = CreateEntityByName( "armoury_entity" );
		edict_t *ed = ar ? ar->edict() : nullptr;
		if( !FNullEnt( ed ))
		{
			char kn[] = "armoury_entity", k[] = "item";
			char v[16];
			snprintf( v, sizeof( v ), "%d", item );
			KeyValueData kv = { kn, k, v, 0 };
			DispatchKeyValue( ed, &kv );
			ar->SetAbsOrigin( pl->GetAbsOrigin());
			DispatchSpawn( ed );
			CBaseEntity::Instance( ed )->Touch( pl );
			taken = pl->HasNamedPlayerItem( cn ) ? true : false;
			UTIL_Remove( CBaseEntity::Instance( ed ));
		}
	}
	else if( !strcmp( kind, "box" ))
	{
		CBaseEntity *w = CreateEntityByName( cn );
		if( w )
		{
			w->SetAbsOrigin( pl->GetAbsOrigin());
			w->pev->spawnflags |= SF_NORESPAWN;
			DispatchSpawn( w->edict());
		}
		CWeaponBox *box = w ? TF_PackWeaponInBox( (CBasePlayerItem *)w, pl->GetAbsOrigin(), g_vecZero, g_vecZero, nullptr ) : nullptr;
		if( box )
		{
			box->SetAbsVelocity( g_vecZero );
			box->m_flDropperNoTakeUntil = 0.0f;
			box->pev->flags |= FL_ONGROUND;
			DispatchTouch( box->edict(), pl->edict());
			taken = pl->HasNamedPlayerItem( cn ) ? true : false;
			UTIL_Remove( box );
		}
	}
	else
	{
		CBaseEntity *e = CreateEntityByName( cn );
		if( e )
		{
			e->SetAbsOrigin( pl->GetAbsOrigin());
			e->pev->spawnflags |= SF_NORESPAWN;
			DispatchSpawn( e->edict());
			DispatchTouch( e->edict(), pl->edict());
			taken = pl->HasNamedPlayerItem( cn ) ? true : false;
			if( !( e->pev->flags & FL_KILLME ))
				UTIL_Remove( e );
		}
	}
	// the expectation: a banned weapon is never taken; an allowed one is taken unless the slot rules refuse it (the evidence picks a free slot)
	const bool ok = had || ( banned ? !taken : taken );
	ReportStage( what, ok, "player=%d weapon=%s kind=%s banned=%d taken=%d slot-freed=%d", pl->entindex(), cn, kind, banned ? 1 : 0, taken ? 1 : 0, freed );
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
		// a bot VIP raises the ballistic shield as cover right after spawning (P15ba.8, by design): the weapon in hand is checked for a human VIP only (human 2026-12-29)
		const bool botVip = ( vip->pev->flags & FL_FAKECLIENT ) != 0;
		const int m61 = ReserveOfClass( vip, "weapon_m61" ), fb = ReserveOfClass( vip, "weapon_flashbang" );
		ReportStage( "kit", complete && ( botVip || ActiveIsClass( vip, tf_vip_rules::kKitInHand )) && reserve == tf_magazines::SpareRounds( "weapon_deagle" ) && m61 == 1 && fb == 1 && (int)vip->pev->armorvalue == 200 && vip->ArmourCap() == 200,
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
		const tf_loadout_server::ApplyResult r = tf_loadout_server::Apply( vip, "1,ak47,glock18,knife,m61,flashbang", &v );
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
