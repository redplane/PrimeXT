/*
tf_hostage_test.cpp - Tactical Force P15cm.2: the live checks of the hostage NPC (test build only)
tf_test_hostage <stage> (the stages of P15cm.1 are in gamerules/tf_hostage_mode.cpp); the stages here run in a hostage rescue round (a Live round, the bots paused and in god mode):
  react        a Special Force bot (knife) stands 5 m from a hostage: it yields (Yielding); then a Rebel bot (knife) stands 5 m on another side: it is Scared (H8, H10)
  aim          a Special Force bot with a pistol points at the hostage from 8 m: Scared after 0.3 s (H11); the same bot with the knife: not Scared 1 s later
  damage       bullet, explosion, concussion, melee and other damage of 10 each, 1.5 s apart, from a Rebel and a Special Force attacker (mp_friendlyfire 0): the health drops each time (H12)
  frag         a real M61 bursts 0.6 of its radius from a hostage: it loses health and lives (H12)
  flash        a real flashbang bursts 4 m from a hostage: Blinded for the effect time, then not (H13)
  death-floor <stand|air|stairs|ledge> [hitgroup 0-7] [duck|-] [shot]   one living hostage is put on the floor / in the air 60 u up / on a stair spot / at a ledge edge (ducked when asked, hit in that group) and killed: its body rests on the floor (NPC rule) and its death role is the one DeathRoleFor names (P15cq.2)
  pose <role|clear>  P15cq.2: one hostage of each of the four models stands in a row 4.8 m from the host and plays the role (a role name of tf_hostage_rules::SeqRoleName) for 30 s; the host looks at the row (screenshots)
  leader-duck   P15cq.2 (H69): a Special Force bot leads the first hostage and ducks: the hostage ducks too (the 36 u hull), and stands again when the bot stands
  models        P15cq.2: 12 hostages of each characteristic are spawned beside the first hostage: each shows a model of its pool (both variants seen), skin 0, body 0, and every sequence role resolved; then they are removed
  lost-<coward|neutral|brave>   P15cq.5 (H70 to H72): the leader of the hostage is killed: the coward runs about and cowers, the neutral and the brave take cover; a Rebel sends them home (see the stage's comment)
  voice        the voice gap: a hostage is hurt twice within 3 s: one pain line; a death line is always played
P15ct.3 stages: spawns (every living Rebel stands within 25 m of a zone, outside every zone and 2 m from a hostage, every living Special Force player at an info_player_deathmatch point, nobody within 32 u of another; the Rebel start positions of every call are kept to show they differ between rounds), spawns-reset (forget them), spawns-cam rebel|sf (the host, noclip, above the first start of that team).
P15cq.1 stages: weapons (the loadout and pick-up verdicts of a Rebel and a Special Force bot for an AK-47, an M61, a flashbang, an AWP, an MP5 and a USP, through the mode hook and the real pick-up guard), weapons-check (no player carries a weapon his loadout bans: run it after a round restart), botpickup [enemy] (a Rebel bot with an MP5 and an AWP 8 m and an M4A1 12 m away takes the M4A1; with an enemy in sight it does not move)
P15cm.3b stages (cs_office on its waypoints, a map with no .pwf on the navigation mesh): nav-source, link-crouch|drop|jump [k], link-refused [k] [ladder], blocked [k]; tf_dev_hostage_links prints the link inventory
tf_dev_hostage_info prints one TFHOSTAGE info line per hostage; tf_dev_hostage_trait <entity index|all> <coward|neutral|brave> forces the characteristic.
One TFHOSTAGETEST line per stage: "TFHOSTAGETEST <multiplayer|single-player> <stage>: ok|FAIL <details>".

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#ifdef TF_DEV_TESTS
#include <vector>
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "gamerules.h"
#include "gamerules/tf_mode.h"
#include "tf_hostage_server.h"
#include "tf_hostage_spawn_server.h"
#include "tf_hostage_spawn.h"
#include "tf_radar.h"
#include "tf_radar_rules.h"
#include "tf_hostage_hp_server.h"
#include "tf_hostage_rules.h"
#include "tf_hostage_lost.h"
#include "tf_hostage_ban.h"
#include "tf_game_mode.h"
#include "tf_vip_server.h"
#include "tf_ghost_server.h"
#include "tf_teams.h"
#include "tf_damage_kind.h"
#include "npc/npc_hostage.h"
#include "npc/npc_player.h"
#include "npc/tf_npc_spawner.h"
#include "npc/tf_npc_mission.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_weapon_switch.h"
#include "weapons/tf_grenade.h"
#include "weapons/m61.h"
#include "weapons/flashbang.h"
#include "tf_player_grenade.h"
#include "tf_bullets.h"
#include "tf_occlusion.h"
#include "weapons/tf_speed.h"
#include "tf_hostage_follow.h"
#include "nav/tf_nav_world.h"
#include "nav/tf_navmesh_world.h"
#include <string.h>
#include <math.h>
#include <stdio.h>

extern int ED_SpawnEdict( edict_t *ent );	// mapents.cpp
#include <stdarg.h>
#include <stdlib.h>

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;
const char *SpMp( void ) { return gpGlobals->maxClients > 1 ? "multiplayer" : "single-player"; }

void Line( const char *stage, bool ok, const char *fmt = "", ... )
{
	char buf[900];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	ALERT( at_console, "TFHOSTAGETEST %s %s: %s %s\n", SpMp(), stage, ok ? "ok" : "FAIL", buf );
}

// P15ct.8 evidence: the host takes a screenshot (the camera is tf_dev_hostage_cam; the stage option "shots")
void ShotNow( void )
{
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && !( p->pev->flags & FL_FAKECLIENT ))
		{
			CLIENT_COMMAND( p->edict(), "screenshot\n" );
			return;
		}
	}
}

CBasePlayer *HumanHost( void )
{
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && p->IsAlive() && !( p->pev->flags & FL_FAKECLIENT ) && p->m_tfTeam != tf_teams::Team::Unassigned )
			return p;
	}
	return nullptr;
}

CBasePlayer *HumanHostAny( void )
{
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && !( p->pev->flags & FL_FAKECLIENT ))
			return p;
	}
	return nullptr;
}

struct Script
{
	bool active = false;
	char name[24] = {};
	int step = 0, which = 0;
	float at = 0.0f;
	EHANDLE hostage, sf, rebel;
	float hp0 = 0.0f;
	int voices0 = 0, wantRole = 0;
	char note[640] = {};
	// P15cm.3
	EHANDLE sf2, host;
	char res[4][16] = {};
	int flags = 0, n = 0;
	float t0 = 0.0f, hp1 = 0.0f;
	Vector spot, sx;
} g_s;

CNpcHostage *HostageN( int n )
{
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int count = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
	return n >= 0 && n < count ? dynamic_cast<CNpcHostage *>( ents[n] ) : nullptr;
}

// P15cm.9: the hostage the lead stage uses: the first one (map order) whose own search finds a rescue spot (the stages deep, inside, approach, inside-any), else the first one. On a navigation mesh a hostage may have
// no hostage-walkable way out (a jump link of more than 96 u between two big areas), and the stage then shows the rule on a hostage that has one
CNpcHostage *LeadCandidate( CNpcHostage *first )
{
	if( !tf_nav_world::Loaded())
		return first;
	static unsigned char goalFlags[tf_nav::kMaxNodes];
	static int goalZone[tf_nav::kMaxNodes];
	for( int i = 0; i < 8; i++ )
	{
		CNpcHostage *c = HostageN( i );
		if( !c )
			continue;
		const int from = tf_nav_world::NearestReachableNode( c->FeetPos(), tf_hostage_rules::kAbilityHostage, c->edict());
		for( int stage = 0; stage < tf_hostage_server::kStageCount && from >= 0; stage++ )
		{
			if( tf_hostage_server::MarkZoneGoals( goalFlags, goalZone, tf_nav::kMaxNodes, stage < tf_hostage_server::kStageInsideAny ? from : -1, stage, gpGlobals->time ) <= 0 )
				continue;
			tf_nav::Path *p = new tf_nav::Path();
			tf_nav_world::ResetSearchBudget();
			const bool found = tf_nav_world::FindPathToAny( from, goalFlags, tf_hostage_rules::kAbilityHostage, nullptr, gpGlobals->time, *p, c->DevLinkCost()) == tf_nav::SearchResult::Found && p->count > 1;
			delete p;
			if( found )
				return c;
		}
	}
	return first;
}

int tf_occlusion_last( int host, int ent ) { return TF_Occlusion_LastDecision( host, ent ); }

CBasePlayer *BotOfTeam( tf_teams::Team t )
{
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && p->IsAlive() && p->m_tfTeam == t && ( p->pev->flags & FL_FAKECLIENT ))
			return p;
	}
	return nullptr;
}

// a bot of the team, else any living player of it (P15cq.7: the screenshot run has humans on both teams, and a bot may be dead)
CBasePlayer *LeaderOfTeam( tf_teams::Team t )
{
	if( CBasePlayer *b = BotOfTeam( t ))
		return b;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && p->IsAlive() && p->m_tfTeam == t )
			return p;
	}
	return nullptr;
}

// every other bot waits (paused), every player lives (god mode): the stage owns the scene
void Prepare( void )
{
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || !p->IsAlive())
			continue;
		if( CTfBot *b = tf_bot_manager::Find( i ))
		{
			b->SetPaused( true );
			b->SetStand( true );
		}
		p->pev->flags |= FL_GODMODE | FL_NOTARGET;
	}
	CVAR_SET_FLOAT( "mp_friendlyfire", 0.0f );
	CVAR_SET_FLOAT( "tf_dev_hostage_zonerun", 0.0f );	// P15ct.8: the stages that pin other behaviour do not want a hostage to run off to a zone (the zone-run stages set it back)
}

void Hold( CBasePlayer *pl, const char *code )
{
	pl->RemoveAllItems( FALSE );
	if( const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( code ))
	{
		pl->TF_GiveWeapon( *e );
		pl->SelectItem( e->classname, tf_weapon_switch::How::Instant );
	}
}

bool FloorSpot( const Vector &spot, CBasePlayer *who, Vector &org )
{
	TraceResult tr;
	UTIL_TraceLine( spot + Vector( 0, 0, 40 ), spot - Vector( 0, 0, 120 ), ignore_monsters, nullptr, &tr );
	if( tr.flFraction >= 1.0f || tr.fStartSolid )
		return false;
	org = Vector( spot.x, spot.y, tr.vecEndPos.z + 36.0f + 1.0f );
	UTIL_TraceHull( org, org, ignore_monsters, human_hull, who->edict(), &tr );
	return !( tr.fStartSolid || tr.fAllSolid );
}

// the player stands dist u from the hostage on a clear line (eye to the hostage's head and chest), starting at the angle startDeg, and looks at it
bool Place( CBasePlayer *pl, CNpcHostage *h, float dist, float startDeg, bool needCrosshair = false )
{
	const Vector hEye = h->pev->origin + h->pev->view_ofs;
	for( int k = 0; k < 72; k++ )
	{
		const float r = ( startDeg + k * 5.0f ) / kRad2Deg;
		Vector o;
		if( !FloorSpot( h->pev->origin + Vector( cosf( r ), sinf( r ), 0 ) * dist, pl, o ))
			continue;
		bool clear = true;
		const float zs[2] = { 28.0f, 0.0f };
		for( int z = 0; z < 2 && clear; z++ )
		{
			TraceResult tr;
			UTIL_TraceLine( hEye, o + Vector( 0, 0, zs[z] ), ignore_monsters, h->edict(), &tr );
			clear = tr.flFraction >= 1.0f;
		}
		if( !clear )
			continue;
		// P15cu.9: a call is judged by the 3D distance from the caller's eye to the hostage's box centre (CNpcHostage::Call), not by the distance on the floor. A stage that wants the
		// caller inside the 2 m close range (kCloseRange: the coward's yield, the Rebel's Use) must not take a spot on a stair or a ledge whose eye is 40 u above the hostage: that call
		// is 2.1 m, a coward yields and every later check of the stage fails. So such a spot is skipped (the next angle).
		// P15ct.6: only when the requested floor distance is itself inside the close range by 2 u: a stage that asks for exactly 2 m (strict-fight, strict-stuck, strict-jump place the leader 2 m away) keeps every clear spot, as before P15cu.9.
		if( dist < tf_hostage_rules::kCloseRange - 2.0f && ( ( h->pev->absmin + h->pev->absmax ) * 0.5f - ( o + pl->pev->view_ofs )).Length() > tf_hostage_rules::kCloseRange - 2.0f )
			continue;
		UTIL_SetOrigin( pl, o );
		pl->pev->velocity = g_vecZero;
		const Vector eye = o + pl->pev->view_ofs;
		const Vector to = ( h->pev->origin + Vector( 0, 0, 30 )) - eye;
		const float yaw = atan2f( to.y, to.x ) * kRad2Deg;
		const float horiz = sqrtf( to.x * to.x + to.y * to.y );
		const float pitch = -atan2f( to.z, horiz ) * kRad2Deg;
		if( CTfBot *b = tf_bot_manager::Find( pl->entindex()))
		{
			b->SetView( yaw );
			b->SetViewPitch( pitch );
		}
		pl->pev->angles = Vector( pitch, yaw, 0 );
		pl->pev->v_angle = pl->pev->angles;
		pl->pev->fixangle = 1;
		if( needCrosshair && CNpcHostage::UnderCrosshair( pl ) != h )
			continue;	// glass, a window or a rail on the line: the next angle
		return true;
	}
	return false;
}

// Place, then check that the crosshair of the player really hits the hostage (glass, a window or a thin wall can sit on the line): another start angle when it does not
bool PlaceClear( CBasePlayer *pl, CNpcHostage *h, float dist, float startDeg )
{
	return Place( pl, h, dist, startDeg, true );
}

float FloorZ( const Vector &p )
{
	TraceResult tr;
	UTIL_TraceLine( p + Vector( 0, 0, 80 ), p - Vector( 0, 0, 400 ), ignore_monsters, nullptr, &tr );
	return tr.flFraction >= 1.0f ? -99999.0f : tr.vecEndPos.z;
}

// P15cq.2a: the nearest floor spot within 8 m of the hostage with 40 u of free room on all four sides (the standing hull) and no other body within 80 u. The doorway stage needs it: a hostage
// in a cell (cs_office keeps them in a closet) has no side to step to, which is the rule's "no free side" case, not what the stage tests.
bool FindRoomySpot( CNpcHostage *h, Vector &out )
{
	const Vector c = h->pev->origin;
	float best = 1e9f;
	bool found = false;
	for( float dx = -320.0f; dx <= 320.0f; dx += 16.0f )
		for( float dy = -320.0f; dy <= 320.0f; dy += 16.0f )
		{
			const float d2 = dx * dx + dy * dy;
			if( d2 >= best )
				continue;
			const Vector p = c + Vector( dx, dy, 0 );
			const float z = FloorZ( p + Vector( 0, 0, 40 ));
			if( z < -90000.0f || fabsf( z - c.z ) > 40.0f )
				continue;
			const Vector mid( p.x, p.y, z + 37.0f );
			bool clear = true;
			const float off[4][2] = { { 40, 0 }, { -40, 0 }, { 0, 40 }, { 0, -40 } };
			TraceResult tr;
			UTIL_TraceHull( mid, mid, ignore_monsters, human_hull, nullptr, &tr );
			clear = !tr.fStartSolid && !tr.fAllSolid;
			for( int k = 0; clear && k < 4; k++ )
			{
				UTIL_TraceHull( mid, mid + Vector( off[k][0], off[k][1], 0 ), ignore_monsters, human_hull, nullptr, &tr );
				clear = tr.flFraction >= 1.0f && !tr.fStartSolid && !tr.fAllSolid;
				if( clear && fabsf( FloorZ( mid + Vector( off[k][0], off[k][1], 0 )) - z ) > 4.0f )
					clear = false;		// a step or a drop beside it is no flat floor
			}
			CBaseEntity *nb = nullptr;
			while( clear && ( nb = UTIL_FindEntityInSphere( nb, mid, 80.0f )) != nullptr )
				if( nb != h && ( nb->pev->flags & ( FL_MONSTER | FL_CLIENT )))
					clear = false;
			if( !clear )
				continue;
			best = d2;
			out = Vector( p.x, p.y, z + 1.0f );
			found = true;
		}
	return found;
}

// a floor spot within 12 m of the hostage that is a stair (the floor rises and falls in small steps around it) or a ledge edge (a drop of 40 u or more within 24 u)
bool FindSurface( CNpcHostage *h, bool ledge, Vector &out )
{
	const Vector c = h->pev->origin;
	float bestScore = 0.0f;
	bool found = false;
	for( float dx = -480.0f; dx <= 480.0f; dx += 16.0f )
		for( float dy = -480.0f; dy <= 480.0f; dy += 16.0f )
		{
			const Vector p = c + Vector( dx, dy, 0 );
			const float z = FloorZ( p + Vector( 0, 0, 40 ));
			if( z < -90000.0f )
				continue;
			TraceResult tr;
			UTIL_TraceHull( Vector( p.x, p.y, z + 37 ), Vector( p.x, p.y, z + 37 ), ignore_monsters, human_hull, nullptr, &tr );
			if( tr.fStartSolid || tr.fAllSolid || fabsf( z - c.z ) > 220.0f )
				continue;
			float lowest = z, highest = z;
			int steps = 0;
			const float off[4][2] = { { 24, 0 }, { -24, 0 }, { 0, 24 }, { 0, -24 } };
			for( int k = 0; k < 4; k++ )
			{
				const float nz = FloorZ( Vector( p.x + off[k][0], p.y + off[k][1], z + 40 ));
				if( nz > -90000.0f && fabsf( nz - z ) >= 4.0f )
					steps++;
				if( nz < lowest ) lowest = nz;
				if( nz > highest ) highest = nz;
			}
			float score = 0.0f;
			if( ledge )
			{
				// the spot itself is the high side, 8 u inside the edge; the drop beside it is 40 u or more
				if( z - lowest >= 40.0f && z - lowest < 200.0f && highest - z < 4.0f )
					score = z - lowest;
			}
			else if( steps >= 2 && highest - lowest >= 8.0f && highest - lowest <= 40.0f )
				score = steps * 10.0f - ( highest - lowest ) * 0.1f;
			if( score > bestScore )
			{
				bestScore = score;
				out = Vector( p.x, p.y, z + 1.0f );
				found = true;
			}
		}
	return found;
}

bool g_hostIgnored = false;	// P15ct.8: a stage that made the hostages ignore the (human) host gives him back at its end

void Finish( const char *stage, bool ok, const char *fmt = "", ... )
{
	char buf[900];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	Line( stage, ok, "%s", buf );
	g_s.active = false;
	tf_hostage_server::SetForcedRoll( -1.0f );
	CVAR_SET_FLOAT( "tf_dev_hostage_zonerun", 1.0f );	// P15ct.8: a stage that ends gives the zone run back
	if( g_hostIgnored )
	{
		CNpcHostage::DevIgnoreHost( false );
		g_hostIgnored = false;
	}
}

void Begin( const char *name, float after )
{
	g_s = Script();
	g_s.active = true;
	strncpy( g_s.name, name, sizeof( g_s.name ) - 1 );
	g_s.at = gpGlobals->time + after;
}

CNpcHostage *Live( void )
{
	CNpcHostage *h = g_s.hostage ? dynamic_cast<CNpcHostage *>( (CBaseEntity *)g_s.hostage ) : nullptr;
	return h && h->pev->deadflag == DEAD_NO ? h : nullptr;
}
}

namespace
{
// tf_dev_hostage_cam <n|off> [dist 220] [yaw 40] [height 90]: the (human) host is a camera that keeps hostage n in view from dist u away, yaw degrees off the hostage's own heading, height u above its feet
// (screenshots of a following hostage; the camera stops short of a wall); the host should be in noclip
Vector g_leadFinal;			// P15cm.9: the last stretch off the graph (a zone with no node inside: the leader walks from the approach node to a spot in the box)
bool g_leadHasFinal = false;
int g_leadRoute[1024], g_leadCount = 0, g_leadIdx = 0;	// the lead stage: the walkable route (the hostage's own ability) the leader walks node by node
Vector g_leadPutAt;			// P15ct.10: `tf_test_hostage lead put <x> <y> <z> <waypoint>`: when the leader reaches that waypoint the hostage is put at the floor point (a place the hostage once stalled at)
int g_leadPutWp = -1;
Vector g_leadStillAt;			// P15ct.10: the longest time the hostage stood still (less than 16 u in that time) while it was more than 1 m behind its place
float g_leadStillSince = 0.0f, g_leadStillMax = 0.0f;
bool g_leadStillOn = false, g_leadPutUsed = false;
float g_leadDoneAt = -1.0f, g_leadPushAt = 0.0f;		// P15ct.10: when the leader's route ended; the last push toward the zone's middle
struct Cam { bool on = false; int n = 0; float dist = 220.0f, yaw = 40.0f, height = 90.0f; } g_cam;

void UpdateCamera( void )
{
	if( !g_cam.on )
		return;
	CNpcHostage *h = nullptr;
	if( g_cam.n == 99 )
	{
		// P15ct.7: the last follower of the file (the one with the most followers ahead of it): the camera behind it shows the whole file
		int best = -1;
		for( int i = 0; i < 8; i++ )
			if( CNpcHostage *c = HostageN( i ))
				if( c->Following() && c->DevFileOrder() > best )
				{
					best = c->DevFileOrder();
					h = c;
				}
	}
	else
		h = HostageN( g_cam.n );
	CBasePlayer *host = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33 && !host; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && !( p->pev->flags & FL_FAKECLIENT ))
			host = p;
	}
	if( !h || !host )
		return;
	const float a = ( h->pev->angles.y + 180.0f + g_cam.yaw ) / kRad2Deg;	// behind the hostage, turned by yaw
	const Vector target = h->pev->origin + Vector( 0, 0, 48 );
	Vector want = h->pev->origin + Vector( cosf( a ) * g_cam.dist, sinf( a ) * g_cam.dist, g_cam.height );
	TraceResult tr;
	UTIL_TraceLine( target, want, ignore_monsters, h->edict(), &tr );
	if( tr.flFraction < 1.0f )
		want = target + ( want - target ) * ( tr.flFraction * 0.92f );
	const Vector to = target - want;
	const float yaw = atan2f( to.y, to.x ) * kRad2Deg, pitch = -atan2f( to.z, sqrtf( to.x * to.x + to.y * to.y )) * kRad2Deg;
	UTIL_SetOrigin( host, want );
	host->pev->velocity = g_vecZero;
	host->pev->angles = host->pev->v_angle = Vector( pitch, yaw, 0 );
	host->pev->fixangle = 1;
}
}


namespace
{
// ---- P15cm.3b: the navigation stages (nav-source, link-crouch, link-drop, link-jump, link-refused, blocked) and tf_dev_hostage_links ----
//  nav-source            the source the map's navigation came from (TFNAV source=), the node and link counts, the links of the graph by style as a hostage sees them
//  link-<crouch|drop|jump> [k]  the k-th best link of that style (default 0) that a hostage's own route search uses: the hostage stands at its start and is called by a Special Force bot, the bot is moved to the
//                        far side (a node the hostage reaches through that link); it must arrive within 3 m of him, having ducked (crouch) or been in the air (drop, jump)
//  link-refused [k] [ladder]  a hostage-allowed node pair that only a link a person takes but a hostage does not (a crouch-jump, a boost jump, a long jump, a high drop; "ladder": a ladder) joins: the hostage
//                        stands at the near node, its leader at the far one; it waits where it is (TFHOSTAGE wait why=no-route), never moves off the ledge, and plans again every second
//  blocked [k]           a Special Force bot stands still in the narrowest spot of the hostage's route to its leader and is moved away after 14 s: the hostage slides past it, re-routes around it or waits for it
//  blocked-hostage [k]   P15cm.6b: the same, but the body in the narrowest spot is a second hostage that stands (does not follow) and never leaves: the first hostage asks it to step aside (the tie-break,
//                        tf_hostage_rules::YieldsTo) and reaches its leader (before P15cm.6b it waited for the standing hostage for ever)
constexpr float kMetre = 39.37f;
using tf_nav::MoveStyle;

struct NavStage
{
	int a = -1, b = -1, c = -1, s = -1, pathNodes = 0;
	Vector midPos, midDir;
	EHANDLE blocker2;		// a second bot beside the first fills a doorway a single body leaves room in
	bool leaderDuck = false;		// the leader's goal is inside a crouch passage: he is crouched there
	MoveStyle style = MoveStyle::Walk;
	char kind[16] = {};
	float t0 = 0.0f, lastLog = 0.0f, maxMoved = 0.0f, width = 0.0f, startDist = 0.0f;
	Vector start;
	bool ducked = false, air = false;
	int block0 = 0, wait0 = 0, hp0 = 0;
	bool blockerGone = false;
	float firstBlock = 0.0f;		// the time of the first block event
	EHANDLE blocker, leader, blockerH, blockerH2;		// blockerH: the standing hostage of blocked-hostage
	int yield0 = 0;
} g_n;

const char *StyleText( MoveStyle s )
{
	switch( s )
	{
	case MoveStyle::Walk: return "walk";
	case MoveStyle::Run: return "run";
	case MoveStyle::Crouch: return "crouch";
	case MoveStyle::Jump: return "jump";
	case MoveStyle::Ladder: return "ladder";
	case MoveStyle::Swim: return "swim";
	case MoveStyle::Drop: return "drop";
	case MoveStyle::CrouchJump: return "crouchjump";
	}
	return "?";
}

Vector NodeFloor( int node ) { return tf_nav_world::ToVector( tf_nav_world::Graph().At( node ).floor ); }
Vector PlayerSpot( int node ) { return NodeFloor( node ) + Vector( 0, 0, 37.0f ); }

// a node a hostage standing there would be rescued at (within 250 u of a rescue zone): no stage uses it (the rescue ends the hostage's walk)
bool NearZone( int node )
{
	return tf_hostage_server::ZoneDistance( NodeFloor( node ) + Vector( 0, 0, 36.0f )) < 250.0f;
}

bool PathHasLink( const tf_nav::Path &p, int a, int b )
{
	for( int i = 0; i + 1 < p.count; i++ )
		if( p.nodes[i] == a && p.nodes[i + 1] == b )
			return true;
	return false;
}

// why a hostage may not take the link (never a plain link): "boost-jump", "crouch-jump", "long-jump", "high-drop"; nullptr when it may
const char *RefusedWhy( const tf_nav::Graph &g, int a, int slot )
{
	const tf_nav::Node &n = g.At( a );
	const tf_nav::Link &l = n.links[slot];
	const tf_nav::Node &t = g.At( l.to );
	const float dx = t.floor.x - n.floor.x, dy = t.floor.y - n.floor.y;
	const tf_hostage_rules::LinkFacts f = { l.flags, l.derived, t.floor.z - n.floor.z, sqrtf( dx * dx + dy * dy ) };
	if( tf_hostage_rules::HostageMayTake( f ))
		return nullptr;
	if( l.flags & tf_nav::kLinkDouble )
		return "boost-jump";
	if(( l.flags & tf_nav::kLinkCrouchJump ) || tf_nav::StyleFor( g, a, slot, tf_nav::kAbilityPlayerLike ) == MoveStyle::CrouchJump )
		return "crouch-jump";
	if( -f.rise > tf_hostage_rules::kMaxDrop )
		return "high-drop";
	return "long-jump";
}

struct LinkCand { int a, slot, b; float score; };

int CollectLinks( MoveStyle want, LinkCand *out, int cap, tf_nav::AbilityMask m = tf_hostage_rules::kAbilityHostage, const tf_nav::ILinkCost *cost = tf_hostage_server::HostageLinkCost())
{
	const tf_nav::Graph &g = tf_nav_world::Graph();
	static LinkCand all[1024];
	int n = 0;
	for( int a = 0; a < g.Count(); a++ )
		for( int s = 0; s < g.At( a ).linkCount && n < 1024; s++ )
		{
			if( !g.LinkAllowed( a, s, m ) || ( cost && !cost->Allowed( a, s )) || tf_nav::StyleFor( g, a, s, m ) != want )
				continue;
			const tf_nav::Node &na = g.At( a ), &nb = g.At( g.At( a ).links[s].to );
			const float rise = nb.floor.z - na.floor.z, dx = nb.floor.x - na.floor.x, dy = nb.floor.y - na.floor.y, gap = sqrtf( dx * dx + dy * dy );
			float score = 0.0f;
			if( want == MoveStyle::Crouch )
			{
				if( na.flags & tf_nav::kNodeCrouch )
					continue;		// the hostage stands at its start: a node under a low ceiling is no place for it
				score = ( nb.flags & tf_nav::kNodeCrouch ) ? 100.0f : 0.0f;
			}
			else if( want == MoveStyle::Drop )
				score = -rise;
			else
				score = rise + gap * 0.5f;
			all[n].a = a;
			all[n].slot = s;
			all[n].b = g.At( a ).links[s].to;
			all[n].score = score;
			n++;
		}
	const int take = n < cap ? n : cap;
	for( int i = 0; i < take; i++ )		// the best first (a selection sort of the top)
	{
		int best = i;
		for( int j = i + 1; j < n; j++ )
			if( all[j].score > all[best].score )
				best = j;
		const LinkCand tmp = all[i];
		all[i] = all[best];
		all[best] = tmp;
		out[i] = all[i];
	}
	return take;
}

// the leader's goal for the link a -> b: a node 250 u or more from a (the hostage then does not simply stand beside him) that the hostage's own route search reaches through that very link
// (nodes near b first, every few of them tried, at most 40 searches)
bool ResolveLink( const LinkCand &lc, MoveStyle want, NavStage &n, tf_nav::AbilityMask m = tf_hostage_rules::kAbilityHostage, const tf_nav::ILinkCost *cost = tf_hostage_server::HostageLinkCost())
{
	const tf_nav::Graph &g = tf_nav_world::Graph();
	(void)want;
	n.a = lc.a;
	n.b = lc.b;
	n.c = -1;
	n.pathNodes = 0;
	static int cand[512];
	static float dist[512];
	int count = 0;
	const Vector fb = NodeFloor( n.b ), fa = NodeFloor( n.a );
	for( int i = 0; i < g.Count(); i++ )
	{
		if( !g.NodeAllowed( i, m ) || ( g.At( i ).flags & ( tf_nav::kNodeCrouch | tf_nav::kNodeNoHostage )) || ( NodeFloor( i ) - fa ).Length2D() < 250.0f || ( NodeFloor( i ) - fb ).Length() > 1100.0f || NearZone( i ))
			continue;
		const float d = ( NodeFloor( i ) - fb ).Length();
		int pos = count < 512 ? count++ : 511;
		while( pos > 0 && dist[pos - 1] > d )
		{
			dist[pos] = dist[pos - 1];
			cand[pos] = cand[pos - 1];
			pos--;
		}
		dist[pos] = d;
		cand[pos] = i;
	}
	tf_nav::Path *p = new tf_nav::Path();
	bool ok = false;
	const int stride = count > 120 ? 3 : 1;
	for( int i = 0, tries = 0; i < count && tries < 40 && !ok; i += stride, tries++ )
	{
		tf_nav_world::ResetSearchBudget();
		if( tf_nav_world::FindPath( n.a, cand[i], m, nullptr, gpGlobals->time, *p, cost, tf_nav_danger::kNoDanger ) == tf_nav::SearchResult::Found && PathHasLink( *p, n.a, n.b ) && p->count <= 24 )
		{
			n.c = cand[i];
			n.pathNodes = p->count;
			ok = true;
		}
	}
	static int shown = 0;
	if( !ok && shown++ < 4 )
		ALERT( at_console, "TFHOSTAGETEST resolve: link %d -> %d: no goal node (candidates beyond 250 u: %d)\n", n.a, n.b, count );
	delete p;
	return ok;
}

void PrintInventory( const char *what )
{
	const tf_nav::Graph &g = tf_nav_world::Graph();
	const tf_nav::AbilityMask m = tf_hostage_rules::kAbilityHostage;
	const tf_nav::ILinkCost *cost = tf_hostage_server::HostageLinkCost();
	int taken[8] = {}, refused[8] = {}, why[4] = {}, links = 0, ladderNodes = 0, crouchNodes = 0, noHostage = 0;
	for( int a = 0; a < g.Count(); a++ )
	{
		const tf_nav::Node &na = g.At( a );
		ladderNodes += ( na.flags & tf_nav::kNodeLadder ) ? 1 : 0;
		crouchNodes += ( na.flags & tf_nav::kNodeCrouch ) ? 1 : 0;
		noHostage += ( na.flags & tf_nav::kNodeNoHostage ) ? 1 : 0;
		for( int s = 0; s < na.linkCount; s++ )
		{
			if( !g.LinkAllowed( a, s, tf_nav::kAbilityPlayerLike ))
				continue;
			links++;
			const int st = (int)tf_nav::StyleFor( g, a, s, tf_nav::kAbilityPlayerLike );
			if( g.LinkAllowed( a, s, m ) && cost->Allowed( a, s ))
				taken[st]++;
			else
			{
				refused[st]++;
				const char *w = RefusedWhy( g, a, s );
				if( w )
					why[!strcmp( w, "boost-jump" ) ? 0 : ( !strcmp( w, "crouch-jump" ) ? 1 : ( !strcmp( w, "long-jump" ) ? 2 : 3 ))]++;
			}
		}
	}
	ALERT( at_console, "TFHOSTAGETEST %s %s: ok source=%s nodes=%d links=%d (walk/run/crouch/jump/ladder/swim/drop/crouchjump) hostage-takes=%d/%d/%d/%d/%d/%d/%d/%d refused=%d/%d/%d/%d/%d/%d/%d/%d refused-by-rule: boost=%d crouch-jump=%d long-jump=%d high-drop=%d; nodes: crouch=%d ladder=%d no-hostage=%d\n",
		SpMp(), what, tf_nav_source::Name( tf_nav_world::Source()), g.Count(), links, taken[0], taken[1], taken[2], taken[3], taken[4], taken[5], taken[6], taken[7], refused[0], refused[1], refused[2], refused[3], refused[4], refused[5], refused[6], refused[7],
		why[0], why[1], why[2], why[3], crouchNodes, ladderNodes, noHostage );
}

CBasePlayer *SecondSf( CBasePlayer *not1, CBasePlayer *not2 = nullptr )
{
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && p->IsAlive() && p != not1 && p != not2 && p->m_tfTeam == tf_teams::Team::SpecialForce && ( p->pev->flags & FL_FAKECLIENT ))
			return p;
	}
	return nullptr;
}

// false when the hostage's standing hull does not fit at the spot (a waypoint at a wall or a ledge lip): the stage tries another link
bool PutHostage( CNpcHostage *h, const Vector &floor )
{
	h->SetDucked( false );
	UTIL_SetOrigin( h, floor + Vector( 0, 0, 2.0f ));
	h->pev->velocity = g_vecZero;
	h->pev->flags &= ~FL_ONGROUND;
	TraceResult tr;
	TRACE_MONSTER_HULL( h->edict(), h->pev->origin, h->pev->origin, dont_ignore_monsters, h->edict(), &tr );
	if( tr.fStartSolid || tr.fAllSolid )
		return false;
	return tf_nav_world::NearestReachableNode( h->FeetPos(), h->Ability(), h->edict()) >= 0;
}

void PutPlayer( CBasePlayer *p, const Vector &org, const Vector &lookAt, bool ducked = false )
{
	if( ducked )
	{
		// a leader inside a vent: crouched (the duck hull, origin 18 u above the floor), as a player is who crouches through it
		p->pev->flags |= FL_DUCKING;
		UTIL_SetSize( p->pev, VEC_DUCK_HULL_MIN, VEC_DUCK_HULL_MAX );
		p->pev->view_ofs = VEC_DUCK_VIEW;
		UTIL_SetOrigin( p, org - Vector( 0, 0, 18.0f ));
	}
	else
	{
		p->pev->flags &= ~FL_DUCKING;
		UTIL_SetSize( p->pev, VEC_HULL_MIN, VEC_HULL_MAX );
		p->pev->view_ofs = VEC_VIEW;
		UTIL_SetOrigin( p, org );
	}
	p->pev->velocity = g_vecZero;
	const Vector d = lookAt - org;
	const float yaw = atan2f( d.y, d.x ) * kRad2Deg;
	p->pev->angles = p->pev->v_angle = Vector( 0, yaw, 0 );
	p->pev->fixangle = 1;
	if( CTfBot *b = tf_bot_manager::Find( p->entindex()))
		b->SetView( yaw );
}

// the width of the free space across the route at a node: two traces at right angles to the way on, 32 u above the floor
float WidthAt( const Vector &floorPoint, const Vector &dir )
{
	const Vector o = floorPoint + Vector( 0, 0, 32.0f ), side( -dir.y, dir.x, 0.0f );
	TraceResult l, r;
	UTIL_TraceLine( o, o + side * 160.0f, ignore_monsters, nullptr, &l );
	UTIL_TraceLine( o, o - side * 160.0f, ignore_monsters, nullptr, &r );
	return ( l.flFraction + r.flFraction ) * 160.0f;
}

// the k-th route of the hostage's own search (s -> t, 300 to 900 u apart, at most 16 nodes, no node near a rescue zone) that contains a link of the style `want`: s is the hostage's start,
// t the leader's goal, a -> b the first link of that style. A crouch link costs three times a walking one, so it is only on a route when there is no way round: this finds those routes.
bool RouteWithStyle( MoveStyle want, int k, NavStage &n, tf_nav::AbilityMask m = tf_hostage_rules::kAbilityHostage, const tf_nav::ILinkCost *cost = tf_hostage_server::HostageLinkCost())
{
	const tf_nav::Graph &g = tf_nav_world::Graph();
	tf_nav::Path *p = new tf_nav::Path();
	int found = 0, searches = 0;
	bool ok = false;
	const bool crouchGoal = want == MoveStyle::Crouch;		// a crouch link costs three times a walk: the leader waits inside the passage (crouched), 170 u or more from the start
	// one pair: true when the route s -> t contains a link of the style (and is the k-th such route)
	auto tryPair = [&]( int s, int t ) -> bool
	{
		const float flat = ( NodeFloor( t ) - NodeFloor( s )).Length2D();
		if( t == s || flat < ( crouchGoal ? 170.0f : 300.0f ) || flat > 900.0f || !g.NodeAllowed( t, m ) || ( g.At( t ).flags & ( ( crouchGoal ? 0u : tf_nav::kNodeCrouch ) | tf_nav::kNodeNoHostage )) || NearZone( t ))
			return false;
		searches++;
		tf_nav_world::ResetSearchBudget();
		if( tf_nav_world::FindPath( s, t, m, nullptr, gpGlobals->time, *p, cost, tf_nav_danger::kNoDanger ) != tf_nav::SearchResult::Found || p->count > 16 )
			return false;
		bool clean = true;
		int at = -1;
		for( int i = 0; i < p->count && clean; i++ )
		{
			clean = !NearZone( p->nodes[i] );
			for( int sl = 0; sl < g.At( p->nodes[i] ).linkCount && at < 0 && i + 1 < p->count; sl++ )
				if( g.At( p->nodes[i] ).links[sl].to == p->nodes[i + 1] && tf_nav::StyleFor( g, p->nodes[i], sl, m ) == want )
					at = i;
		}
		if( !clean || at < 0 || found++ < k )
			return false;
		n.s = s;
		n.a = p->nodes[at];
		n.b = p->nodes[at + 1];
		n.c = t;
		n.leaderDuck = ( g.At( t ).flags & tf_nav::kNodeCrouch ) != 0;
		n.pathNodes = p->count;
		return true;
	};
	for( int s = 0; s < g.Count() && !ok && searches < 3000; s++ )
	{
		if( !g.NodeAllowed( s, m ) || ( g.At( s ).flags & ( tf_nav::kNodeCrouch | tf_nav::kNodeNoHostage )) || NearZone( s ))
			continue;
		for( int t = 0; t < g.Count() && !ok && searches < 3000; t++ )
			ok = tryPair( s, t );
	}
	if( !ok && crouchGoal )
	{
		// a big map: the routes of the sweep above never met a crouch link; start at the tail of each crouch link and aim at the nodes within 600 u of its far end
		LinkCand lc[96];
		const int nc = CollectLinks( want, lc, 96, m, cost );
		for( int i = 0; i < nc && !ok && searches < 9000; i++ )
		{
			const Vector fb = NodeFloor( lc[i].b );
			for( int t = 0; t < g.Count() && !ok && searches < 9000; t++ )
				if(( NodeFloor( t ) - fb ).Length() <= 600.0f )
					ok = tryPair( lc[i].a, t );
		}
	}
	delete p;
	return ok;
}

// the hostage on its start node, the leader beside it, the stage begun; false = no clear spot (the next candidate)
bool StartLink( const char *what, CNpcHostage *h, CBasePlayer *sf )
{
	const Vector fs = NodeFloor( g_n.s );
	g_n.start = fs;
	tf_hostage_server::SetForcedRoll( 0.0f );
	if( !PutHostage( h, fs ) || !PlaceClear( sf, h, 1.7f * kMetre, 20.0f ))
		return false;
	Begin( what, 0.8f );		// the hostage settles on the floor first
	g_s.hostage = h;
	g_s.sf = sf;
	const tf_nav::Graph &g = tf_nav_world::Graph();
	const tf_nav::Node &na = g.At( g_n.a ), &nb = g.At( g_n.b );
	ALERT( at_console, "TFHOSTAGETEST %s %s: start node %d, the link %d -> %d (rise %.0f, gap %.0f), the leader's goal node %d (%.0f %.0f %.0f), the hostage's own route has %d nodes\n", SpMp(), what, g_n.s, g_n.a, g_n.b, nb.floor.z - na.floor.z,
		( NodeFloor( g_n.b ) - NodeFloor( g_n.a )).Length2D(), g_n.c, NodeFloor( g_n.c ).x, NodeFloor( g_n.c ).y, NodeFloor( g_n.c ).z, g_n.pathNodes );
	return true;
}

// zombie-<crouch|jump|crouchjump|drop> [k]: the regression of the moved code: a zombie NPC (hunting) is put at the start of such a link of the map and the host (the prey, in god mode) at its far side:
// it must reach him (within 2 m) having ducked or been in the air; the same link choice as the hostage stages, with the zombie's own ability mask
bool RunZombie( const char *what )
{
	MoveStyle want = MoveStyle::Walk;
	if( !strcmp( what, "zombie-crouch" )) want = MoveStyle::Crouch;
	else if( !strcmp( what, "zombie-jump" )) want = MoveStyle::Jump;
	else if( !strcmp( what, "zombie-crouchjump" )) want = MoveStyle::CrouchJump;
	else if( !strcmp( what, "zombie-drop" )) want = MoveStyle::Drop;
	else
	{
		Line( what, false, "usage: zombie-<crouch|jump|crouchjump|drop> [k]" );
		return true;
	}
	if( !tf_nav_world::Loaded())
	{
		Line( what, false, "no navigation loaded yet" );
		return true;
	}
	CBasePlayer *host = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33 && !host; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && p->IsAlive() && !( p->pev->flags & FL_FAKECLIENT ))
			host = p;
	}
	if( !host )
	{
		Line( what, false, "needs the human host (the prey)" );
		return true;
	}
	const int pick = CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 0;
	const tf_nav::Graph &g = tf_nav_world::Graph();
	CNpcBase *z = tf_npc_spawner::SpawnPlayerNpcAt( "zombie", host->pev->origin - Vector( 0, 0, 36 ), Vector( 0, 0, 0 ), nullptr, -2, tf_npc_mission::kHunt );
	if( !z )
	{
		Line( what, false, "the zombie NPC was not spawned (tf_npc 1? the model installed?)" );
		return true;
	}
	const tf_nav::AbilityMask m = z->Ability();
	if( want == MoveStyle::Crouch )
	{
		// a crouch link is only on a route when there is no way round: a route of the zombie's own search that contains one, the host crouched inside the passage
		g_n = NavStage();
		strncpy( g_n.kind, what, sizeof( g_n.kind ) - 1 );
		if( !RouteWithStyle( want, pick, g_n, m, nullptr ))
		{
			UTIL_Remove( z );
			Line( what, false, "no route with a crouch link for a zombie (number %d wanted)", pick );
			return true;
		}
		const Vector fs = NodeFloor( g_n.s );
		UTIL_SetOrigin( z, fs + Vector( 0, 0, 36.0f + 2.0f ));
		z->pev->velocity = g_vecZero;
		PutPlayer( host, PlayerSpot( g_n.c ), PlayerSpot( g_n.c ) + Vector( 100, 0, 0 ), g_n.leaderDuck );
		host->pev->flags |= FL_GODMODE;
		Begin( what, 0.5f );
		g_s.hostage = nullptr;
		g_n.blocker = z;
		g_n.t0 = gpGlobals->time;
		g_n.start = fs;
		g_s.step = 1;
		ALERT( at_console, "TFHOSTAGETEST %s %s: the zombie NPC (ability mask %u) at node %d, the host at node %d (crouched: %d), the crouch link %d -> %d on its route of %d nodes\n", SpMp(), what, (unsigned)m, g_n.s, g_n.c, g_n.leaderDuck ? 1 : 0, g_n.a, g_n.b, g_n.pathNodes );
		return true;
	}
	LinkCand cands[96];
	const int nc = CollectLinks( want, cands, 96, m, nullptr );
	int found = 0;
	g_n = NavStage();
	strncpy( g_n.kind, what, sizeof( g_n.kind ) - 1 );
	for( int i = 0; i < nc && i < 60; i++ )
	{
		if( !ResolveLink( cands[i], want, g_n, m, nullptr ) || found++ < pick )
			continue;
		const Vector fa = NodeFloor( g_n.a );
		UTIL_SetOrigin( z, fa + Vector( 0, 0, 36.0f + 2.0f ));		// a player-model NPC's origin is its hull centre
		z->pev->velocity = g_vecZero;
		PutPlayer( host, PlayerSpot( g_n.c ), PlayerSpot( g_n.c ) + Vector( 100, 0, 0 ));
		host->pev->flags |= FL_GODMODE;
		Begin( what, 0.5f );
		g_s.hostage = nullptr;
		g_n.blocker = z;
		g_n.t0 = gpGlobals->time;
		g_n.start = fa;
		g_s.step = 1;
		ALERT( at_console, "TFHOSTAGETEST %s %s: the zombie NPC (ability mask %u) at node %d, the host at node %d, link %d -> %d style=%s (%d links of this style on the map)\n", SpMp(), what, (unsigned)m, g_n.a, g_n.c, g_n.a, g_n.b, StyleText( want ), nc );
		return true;
	}
	UTIL_Remove( z );
	Line( what, false, "no usable %s link for a zombie (candidates %d, number %d wanted)", StyleText( want ), nc, pick );
	return true;
}

void ZombieThink( void )
{
	const float now = gpGlobals->time;
	CNpcBase *z = g_n.blocker ? dynamic_cast<CNpcBase *>( (CBaseEntity *)g_n.blocker ) : nullptr;
	CBasePlayer *host = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33 && !host; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && !( p->pev->flags & FL_FAKECLIENT ))
			host = p;
	}
	if( !z || !host || z->pev->deadflag != DEAD_NO )
	{
		Finish( g_s.name, false, "the zombie or the host is gone" );
		return;
	}
	g_s.at = now;
	CBaseNpcPlayer *zp = dynamic_cast<CBaseNpcPlayer *>( z );
	g_n.ducked = g_n.ducked || ( zp && zp->Ducked());
	g_n.air = g_n.air || ( !FBitSet( z->pev->flags, FL_ONGROUND ) && z->pev->waterlevel < 2 );
	const float dist = ( z->pev->origin - host->pev->origin ).Length();
	const float t = now - g_n.t0;
	if( now - g_n.lastLog >= 3.0f )
	{
		g_n.lastLog = now;
		ALERT( at_console, "TFHOSTAGETEST %s: ... %.0f s: zombie (%.0f %.0f %.0f) %.1f m from the host ducked=%d air=%d\n", g_s.name, t, z->pev->origin.x, z->pev->origin.y, z->pev->origin.z, dist / kMetre, g_n.ducked ? 1 : 0, g_n.air ? 1 : 0 );
	}
	const bool wantDuck = !strcmp( g_s.name, "zombie-crouch" );
	const bool seen = wantDuck ? g_n.ducked : g_n.air;
	if( g_n.startDist <= 0.0f )
		g_n.startDist = dist;
	const bool progress = dist <= 2.0f * kMetre || dist < g_n.startDist * 0.8f;		// the zombie hunts the host: the link done, it is on its way (or there)
	if(( seen && progress ) || t >= 30.0f )
	{
		const bool ok = seen && progress;
		Finish( g_s.name, ok, "link %d -> %d: the zombie executed the link (ducked=%d airborne=%d) and is %.1f m from the host (it started %.1f m away) after %.1f s", g_n.a, g_n.b, g_n.ducked ? 1 : 0, g_n.air ? 1 : 0, dist / kMetre, g_n.startDist / kMetre, t );
		UTIL_Remove( z );
	}
}

// the stage commands: false = not a navigation stage
bool RunNav( const char *what )
{
	const bool inv = !strcmp( what, "nav-source" ), link = !strncmp( what, "link-", 5 ), blocked = !strcmp( what, "blocked" ) || !strcmp( what, "blocked-hostage" ), zombie = !strncmp( what, "zombie-", 7 );
	const bool blockedH = !strcmp( what, "blocked-hostage" );
	if( !inv && !link && !blocked && !zombie )
		return false;
	if( zombie )
		return RunZombie( what );
	if( !tf_nav_world::Loaded())
	{
		Line( what, false, "no navigation loaded yet (the mesh of a map with no waypoint file is built at the map load: wait for the TFNAV line)" );
		return true;
	}
	if( inv )
	{
		PrintInventory( what );
		return true;
	}
	const int pick = CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 0;
	const bool ladder = CMD_ARGC() > 3 && !strcmp( CMD_ARGV( 3 ), "ladder" );
	MoveStyle want = MoveStyle::Walk;
	const bool refused = !strcmp( what, "link-refused" );
	if( !strcmp( what, "link-crouch" ))
		want = MoveStyle::Crouch;
	else if( !strcmp( what, "link-drop" ))
		want = MoveStyle::Drop;
	else if( !strcmp( what, "link-jump" ))
		want = MoveStyle::Jump;
	else if( !refused && !blocked )
	{
		Line( what, false, "usage: link-<crouch|drop|jump|refused> [k] [ladder]" );
		return true;
	}
	CNpcHostage *h = HostageN( 0 );
	if( !h )
	{
		Line( what, false, "needs a living hostage" );
		return true;
	}
	Prepare();
	CBasePlayer *sf = BotOfTeam( tf_teams::Team::SpecialForce );
	if( !sf )
	{
		Line( what, false, "needs a living Special Force bot" );
		return true;
	}
	const tf_nav::Graph &g = tf_nav_world::Graph();
	const tf_nav::AbilityMask m = tf_hostage_rules::kAbilityHostage;
	const tf_nav::ILinkCost *cost = tf_hostage_server::HostageLinkCost();
	g_n = NavStage();
	strncpy( g_n.kind, what, sizeof( g_n.kind ) - 1 );
	h->DevForgetAnnounced();
	h->pev->health = h->pev->max_health;
	h->DevSetTrait( tf_hostage_rules::Trait::Brave );
	h->DevResetCall();
	Hold( sf, "knife" );

	if( link )
	{
		if( !refused )
		{
			LinkCand cands[96];
			const int nc = want == MoveStyle::Crouch ? 0 : CollectLinks( want, cands, 96 );
			int found = 0, tried = 0;
			ALERT( at_console, "TFHOSTAGETEST %s %s: %d %s links a hostage may take on this map (the best first); stage number %d\n", SpMp(), what, nc, StyleText( want ), pick );
			for( int i = 0; i < nc && tried < 60; i++, tried++ )
			{
				if( !ResolveLink( cands[i], want, g_n ))
					continue;
				if( found++ < pick )
					continue;
				g_n.s = g_n.a;
				if( StartLink( what, h, sf ))
					return true;
				found--;		// no clear spot at this start: the next link
			}
			// the routes of the hostage's own search that contain a link of this style (the only way for a crouch link: it costs three times a walk)
			int skipped = 0;
			for( int k = 0; k < 40; k++ )
			{
				if( !RouteWithStyle( want, k, g_n ))
					break;
				if( skipped++ < ( nc > 0 ? 0 : pick ))
					continue;
				if( StartLink( what, h, sf ))
					return true;
			}
			Line( what, false, "no usable %s link (link candidates %d, resolved %d, number %d wanted)", StyleText( want ), nc, found, pick );
			return true;
		}
		// link-refused: a node pair joined only by a link (or a ladder) a person takes and a hostage does not
		int found = 0;
		const int ladderPick = pick;
		(void)ladderPick;
		tf_nav::Path *p = new tf_nav::Path(), *q = new tf_nav::Path();
		char why[24] = "";
		int chosenA = -1, chosenB = -1, scanned = 0;
		if( !ladder )
		{
			for( int a = 0; a < g.Count() && chosenA < 0; a++ )
				for( int s = 0; s < g.At( a ).linkCount && chosenA < 0; s++ )
				{
					if( !g.LinkAllowed( a, s, tf_nav::kAbilityPlayerLike ) || !g.NodeAllowed( a, m ) || ( g.At( a ).flags & tf_nav::kNodeNoHostage ))
						continue;
					const char *w = RefusedWhy( g, a, s );
					const int b = g.At( a ).links[s].to;
					if( !w || !g.NodeAllowed( b, m ) || ( g.At( b ).flags & tf_nav::kNodeNoHostage ) || ( NodeFloor( b ) - NodeFloor( a )).Length() < 40.0f )
						continue;
					if( scanned++ > 600 )
						continue;
					tf_nav_world::ResetSearchBudget();
					if( tf_nav_world::FindPath( a, b, m, nullptr, gpGlobals->time, *p, cost, tf_nav_danger::kNoDanger ) == tf_nav::SearchResult::Found )
						continue;		// another way round for a hostage: not a refused crossing
					if( found++ < pick )
						continue;
					chosenA = a;
					chosenB = b;
					strncpy( why, w, sizeof( why ) - 1 );
				}
		}
		else
		{
			// a ladder: an allowed node next to a ladder node, and an allowed node on the other side of it that a player reaches by the ladder and a hostage does not
			int entries[256], ne = 0;
			for( int a = 0; a < g.Count() && ne < 256; a++ )
			{
				if( !g.NodeAllowed( a, m ) || ( g.At( a ).flags & tf_nav::kNodeNoHostage ))
					continue;
				for( int s = 0; s < g.At( a ).linkCount; s++ )
					if( g.At( g.At( a ).links[s].to ).flags & tf_nav::kNodeLadder )
					{
						entries[ne++] = a;
						break;
					}
			}
			for( int i = 0; i < ne && chosenA < 0; i++ )
				for( int j = 0; j < ne && chosenA < 0; j++ )
				{
					const Vector fi = NodeFloor( entries[i] ), fj = NodeFloor( entries[j] );
					if( i == j || fj.z - fi.z < 60.0f || ( fj - fi ).Length2D() > 400.0f || scanned++ > 800 )
						continue;
					tf_nav_world::ResetSearchBudget();
					if( tf_nav_world::FindPath( entries[i], entries[j], tf_nav::kAbilityPlayerLike, nullptr, gpGlobals->time, *q, nullptr, tf_nav_danger::kNoDanger ) != tf_nav::SearchResult::Found )
						continue;
					bool lad = false;
					for( int k = 0; k + 1 < q->count && !lad; k++ )
						lad = ( g.At( q->nodes[k] ).flags & tf_nav::kNodeLadder ) != 0;
					if( !lad )
						continue;
					tf_nav_world::ResetSearchBudget();
					if( tf_nav_world::FindPath( entries[i], entries[j], m, nullptr, gpGlobals->time, *p, cost, tf_nav_danger::kNoDanger ) == tf_nav::SearchResult::Found )
						continue;
					if( found++ < pick )
						continue;
					chosenA = entries[i];
					chosenB = entries[j];
					strncpy( why, "ladder", sizeof( why ) - 1 );
				}
		}
		delete p;
		delete q;
		if( chosenA < 0 )
		{
			Line( what, false, "no hostage-allowed node pair joined only by a %s (scanned %d, number %d wanted)", ladder ? "ladder" : "link a hostage may not take", scanned, pick );
			return true;
		}
		g_n.a = chosenA;
		g_n.b = chosenB;
		g_n.c = chosenB;
		strncpy( g_n.kind, why, sizeof( g_n.kind ) - 1 );
		const Vector fa = NodeFloor( chosenA );
		g_n.start = fa;
		if( !PutHostage( h, fa ))
			ALERT( at_console, "TFHOSTAGETEST %s: note: the hostage's hull is not clear at node %d\n", what, chosenA );
		tf_hostage_server::SetForcedRoll( 0.0f );
		Begin( what, 0.8f );
		g_s.hostage = h;
		g_s.sf = sf;
		if( !PlaceClear( sf, h, 1.7f * kMetre, 20.0f ))
		{
			Finish( what, false, "no clear spot for the leader at node %d", chosenA );
			return true;
		}
		ALERT( at_console, "TFHOSTAGETEST %s %s: refused by %s: node %d (%.0f %.0f %.0f) -> node %d (%.0f %.0f %.0f), the hostage's search finds no route\n", SpMp(), what, why, chosenA, fa.x, fa.y, fa.z, chosenB, NodeFloor( chosenB ).x, NodeFloor( chosenB ).y, NodeFloor( chosenB ).z );
		return true;
	}

	// blocked: the hostage's route (walk and run links only), the narrowest spot on it
	CBasePlayer *blocker = SecondSf( sf ), *blocker2 = blocker ? SecondSf( blocker, sf ) : nullptr;
	CNpcHostage *blockerH = blockedH ? HostageN( 1 ) : nullptr, *blockerH2 = blockedH ? HostageN( 2 ) : nullptr;		// a second standing hostage beside the first fills a doorway one body leaves room in
	if( blockedH )
	{
		if( !blockerH || blockerH == h )
		{
			Line( what, false, "needs a second living hostage to stand in the way" );
			return true;
		}
		blocker = sf;		// not used as a body: the stage only needs the check below to pass
		blocker2 = nullptr;
	}
	for( int i = 1; i <= gpGlobals->maxClients && i < 33 && blocker && !blocker2 && !blockedH; i++ )		// no third Special Force bot: any other bot (the hostage fears a Rebel for two seconds, then goes on)
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && p->IsAlive() && ( p->pev->flags & FL_FAKECLIENT ) && p != sf && p != blocker )
			blocker2 = p;
	}
	if( !blocker )
	{
		Line( what, false, "needs a second Special Force bot to stand in the way" );
		return true;
	}
	int found = 0, scanned = 0;
	tf_nav::Path *p = new tf_nav::Path();
	int bestA = -1, bestC = -1;
	Vector bestMidPos, bestMidDir;
	float bestWidth = 0.0f, minSeen = 1e9f;
	for( int a = 0; a < g.Count() && bestA < 0; a += 3 )
	{
		if( !g.NodeAllowed( a, m ) || ( g.At( a ).flags & ( tf_nav::kNodeNoHostage | tf_nav::kNodeCrouch )))
			continue;
		for( int c = 0; c < g.Count() && bestA < 0; c += 5 )
		{
			const float flat = ( NodeFloor( c ) - NodeFloor( a )).Length2D();
			if( c == a || flat < 500.0f || flat > 1300.0f || !g.NodeAllowed( c, m ) || ( g.At( c ).flags & ( tf_nav::kNodeNoHostage | tf_nav::kNodeCrouch )) || scanned++ > 1500 )
				continue;
			tf_nav_world::ResetSearchBudget();
			if( tf_nav_world::FindPath( a, c, m, nullptr, gpGlobals->time, *p, cost, tf_nav_danger::kNoDanger ) != tf_nav::SearchResult::Found || p->count < 5 || p->count > 60 )
				continue;
			bool plain = true;
			for( int k = 0; k < p->count && plain; k++ )
				plain = !NearZone( p->nodes[k] );
			for( int k = 0; k + 1 < p->count && plain; k++ )
				for( int s = 0; s < g.At( p->nodes[k] ).linkCount; s++ )
					if( g.At( p->nodes[k] ).links[s].to == p->nodes[k + 1] )
					{
						const MoveStyle st = tf_nav::StyleFor( g, p->nodes[k], s, m );
						plain = plain && ( st == MoveStyle::Walk || st == MoveStyle::Run );
						break;
					}
			if( !plain )
				continue;
			// the narrowest spot of the route, sampled every 24 u along each link (not the two end links): a doorway or a corridor a body fills, at most 110 u wide
			float w = 1e9f;
			bool have = false;
			Vector pos, posDir;
			float cum = 0.0f;		// the way along the route from the hostage's start: the blocker stands 300 to 900 u along it, so the hostage meets him soon
			for( int k = 0; k + 1 < p->count - 1; k++ )
			{
				const Vector a0 = NodeFloor( p->nodes[k] ), seg = NodeFloor( p->nodes[k + 1] ) - a0;
				const float len = seg.Length2D();
				const float before = cum;
				cum += len;
				if( len < 8.0f || k < 1 )
					continue;
				const Vector dir( seg.x / len, seg.y / len, 0.0f );
				for( float d = 0.0f; d < len; d += 24.0f )
				{
					if( before + d < 300.0f || before + d > 900.0f )
						continue;
					const Vector pt = a0 + seg * ( d / len );
					const float wd = WidthAt( pt, dir );
					if( wd > 10.0f && wd < w )
					{
						w = wd;
						pos = pt;
						posDir = dir;
						have = true;
					}
				}
			}
			if( have && w < minSeen )
				minSeen = w;
			if( !have || w > 110.0f || found++ < pick )
				continue;
			if( !PutHostage( h, NodeFloor( a )))
			{
				found--;		// the hostage does not fit at this start: the next route
				continue;
			}
			bestA = a;
			bestC = c;
			bestMidPos = pos;
			bestMidDir = posDir;
			bestWidth = w;
		}
	}
	delete p;
	if( bestA < 0 )
	{
		Line( what, false, "no route of 5 to 60 plain nodes with a spot at most 110 u wide (scanned %d routes, the narrowest spot seen %.0f u, number %d wanted)", scanned, minSeen, pick );
		return true;
	}
	g_n.a = bestA;
	g_n.c = bestC;
	g_n.midPos = bestMidPos;
	g_n.midDir = bestMidDir;
	g_n.blocker2 = blocker2;
	g_n.width = bestWidth;
	if( !PutHostage( h, NodeFloor( bestA )))
		ALERT( at_console, "TFHOSTAGETEST %s: note: the hostage's hull is not clear at node %d\n", what, bestA );
	g_n.start = NodeFloor( bestA );
	tf_hostage_server::SetForcedRoll( 0.0f );
	Begin( what, 0.8f );
	g_s.hostage = h;
	g_s.sf = sf;
	g_n.blocker = blockedH ? nullptr : blocker;
	g_n.blockerH = blockerH;
	g_n.blockerH2 = blockerH2;
	for( CNpcHostage *bh : { blockerH, blockerH2 } )
		if( bh )
		{
			bh->DevForgetAnnounced();
			bh->pev->health = bh->pev->max_health;
			bh->DevSetTrait( tf_hostage_rules::Trait::Brave );
			bh->DevResetCall();
		}
	if( !PlaceClear( sf, h, 1.7f * kMetre, 20.0f ))
	{
		Finish( what, false, "no clear spot for the leader at node %d", bestA );
		return true;
	}
	ALERT( at_console, "TFHOSTAGETEST %s %s: the hostage at node %d, its leader's goal node %d, the blocker (a Special Force bot, not the leader%s) at (%.0f %.0f %.0f), the free width there %.0f u\n", SpMp(), what, bestA, bestC,
		blocker2 ? ", and a second bot beside it" : "", bestMidPos.x, bestMidPos.y, bestMidPos.z, bestWidth );
	return true;
}

// the frame step of the link, refused and blocked stages
void NavThink( CNpcHostage *h, CBasePlayer *sf )
{
	const float now = gpGlobals->time;
	const char *name = g_s.name;
	const bool refused = !strcmp( name, "link-refused" ), blockedH = !strcmp( name, "blocked-hostage" ), blocked = !strcmp( name, "blocked" ) || blockedH;
	CBasePlayer *bl = g_n.blocker ? (CBasePlayer *)(CBaseEntity *)g_n.blocker : nullptr;
	CNpcHostage *blH = g_n.blockerH ? dynamic_cast<CNpcHostage *>( (CBaseEntity *)g_n.blockerH ) : nullptr, *blH2 = g_n.blockerH2 ? dynamic_cast<CNpcHostage *>( (CBaseEntity *)g_n.blockerH2 ) : nullptr;
	if( g_s.step == 0 )
	{
		h->Call( sf, true );
		if( !h->Following())
		{
			Finish( name, false, "the call did not make it follow (state=%s)", CNpcHostage::StateName( h->GetState()));
			return;
		}
		// the leader goes to the far side at once; the hostage plans its own way
		ALERT( at_console, "TFHOSTAGETEST %s: hostage feet (%.0f %.0f %.0f) nearest node %d (wanted %d), leader goal node %d\n", name, h->FeetPos().x, h->FeetPos().y, h->FeetPos().z, tf_nav_world::NearestReachableNode( h->FeetPos(), h->Ability(), h->edict()), g_n.a, g_n.c );
		PutPlayer( sf, PlayerSpot( g_n.c ), PlayerSpot( g_n.c ) + Vector( 100, 0, 0 ), g_n.leaderDuck );
		if( blockedH && blH )
		{
			const Vector side( -g_n.midDir.y, g_n.midDir.x, 0.0f );
			PutHostage( blH, g_n.midPos + ( blH2 ? side * 17.0f : g_vecZero ));		// standing hostages in the narrowest spot (they follow no one and never leave)
			if( blH2 )
				PutHostage( blH2, g_n.midPos - side * 17.0f );
			g_n.yield0 = blH->DevYieldCount() + ( blH2 ? blH2->DevYieldCount() : 0 ) + h->DevYieldCount();
		}
		if( blocked && bl )
		{
			// the doorway: one body, or two side by side (33 u apart) when a second bot is there to fill it
			CBasePlayer *bl2 = g_n.blocker2 ? (CBasePlayer *)(CBaseEntity *)g_n.blocker2 : nullptr;
			const Vector side( -g_n.midDir.y, g_n.midDir.x, 0.0f );
			PutPlayer( bl, g_n.midPos + Vector( 0, 0, 37.0f ) + ( bl2 ? side * 16.5f : g_vecZero ), PlayerSpot( g_n.c ));
			if( bl2 )
				PutPlayer( bl2, g_n.midPos + Vector( 0, 0, 37.0f ) - side * 16.5f, PlayerSpot( g_n.c ));
		}
		g_n.t0 = now;
		g_n.lastLog = now;
		g_n.block0 = h->DevBlockedCount();
		g_n.wait0 = h->DevWaitCount();
		g_s.step = 1;
		g_s.at = now;
		return;
	}
	g_s.at = now;
	g_n.ducked = g_n.ducked || h->Ducked();
	g_n.air = g_n.air || h->DevAirborne();
	const float away = ( h->pev->origin - g_n.start ).Length();
	if( away > g_n.maxMoved )
		g_n.maxMoved = away;
	const Vector lf( sf->pev->origin.x, sf->pev->origin.y, sf->pev->absmin.z );
	const float dist = ( Vector( h->pev->origin.x, h->pev->origin.y, h->pev->absmin.z ) - lf ).Length();
	if( now - g_n.lastLog >= 2.0f )
	{
		g_n.lastLog = now;
		ALERT( at_console, "TFHOSTAGETEST %s: ... %.0f s: hostage (%.0f %.0f %.0f) state=%s move=%s ducked=%d air=%d dist-to-leader=%.1f m blocked=%d waits=%d\n", name, now - g_n.t0, h->pev->origin.x, h->pev->origin.y, h->pev->origin.z,
			CNpcHostage::StateName( h->GetState()), tf_hostage_rules::FollowMoveName( h->CurrentMove()), h->Ducked() ? 1 : 0, h->DevAirborne() ? 1 : 0, dist / kMetre, h->DevBlockedCount() - g_n.block0, h->DevWaitCount() - g_n.wait0 );
	}
	const float t = now - g_n.t0;
	if( refused )
	{
		// it waits where it is: no route, never off the ledge, the wait line
		if( t >= 8.0f )
		{
			const bool waited = h->DevWaitCount() > g_n.wait0;
			const bool still = g_n.maxMoved < 80.0f;
			Finish( name, waited && still && h->Following() && !g_n.air, "refused by %s: the hostage waited (%d thinks with no route), moved at most %.0f u from its start in 8 s, %.1f m from its leader, airborne=%d, still following=%d",
				g_n.kind, h->DevWaitCount() - g_n.wait0, g_n.maxMoved, dist / kMetre, g_n.air ? 1 : 0, h->Following() ? 1 : 0 );
		}
		return;
	}
	if( blockedH )
	{
		// P15cm.6b: the blocker never leaves; the hostage must reach its leader within 45 s (the standing hostage steps aside when asked)
		if( dist <= 3.0f * kMetre || t >= 45.0f )
			Finish( name, dist <= 3.0f * kMetre, "a standing hostage in the narrowest spot (%.0f u wide) at (%.0f %.0f %.0f): the hostage %s its leader (%.1f m) after %.1f s, %d block events, %d yields (blocker alive=%d)", g_n.width, g_n.midPos.x, g_n.midPos.y,
				g_n.midPos.z, dist <= 3.0f * kMetre ? "reached" : "did not reach", dist / kMetre, t, h->DevBlockedCount() - g_n.block0, ( blH ? blH->DevYieldCount() : 0 ) + ( blH2 ? blH2->DevYieldCount() : 0 ) + h->DevYieldCount() - g_n.yield0, blH ? 1 : 0 );
		return;
	}
	if( blocked )
	{
		if( h->DevBlockedCount() > g_n.block0 && g_n.firstBlock <= 0.0f )
			g_n.firstBlock = now;
		if( !g_n.blockerGone && bl && (( g_n.firstBlock > 0.0f && now - g_n.firstBlock >= 8.0f ) || t >= 30.0f ))
		{
			g_n.blockerGone = true;
			ALERT( at_console, "TFHOSTAGETEST %s: the blocker leaves after %.0f s (hostage %.1f m from the leader, %d block events, state %s)\n", name, t, dist / kMetre, h->DevBlockedCount() - g_n.block0, CNpcHostage::StateName( h->GetState()));
			PutPlayer( bl, PlayerSpot( g_n.a ) + Vector( 0, 0, 0 ), PlayerSpot( g_n.c ));
			if( g_n.blocker2 )
				PutPlayer(( CBasePlayer *)(CBaseEntity *)g_n.blocker2, PlayerSpot( g_n.c ) + Vector( 40, 40, 0 ), PlayerSpot( g_n.a ));
		}
		if( dist <= 3.0f * kMetre || t >= 70.0f )
		{
			const int events = h->DevBlockedCount() - g_n.block0;
			Finish( name, dist <= 3.0f * kMetre, "blocker at (%.0f %.0f %.0f) (free width %.0f u): the hostage reached its leader (%.1f m) after %.1f s, %d block events, %s", g_n.midPos.x, g_n.midPos.y, g_n.midPos.z, g_n.width, dist / kMetre, t,
				events, g_n.blockerGone ? "after the blocker left" : "with the blocker still there (it went round)" );
		}
		return;
	}
	const bool wantDuck = !strcmp( name, "link-crouch" );
	const bool seen = wantDuck ? g_n.ducked : g_n.air;
	if( dist <= 3.0f * kMetre && seen )
	{
		Finish( name, true, "link %d -> %d, leader goal node %d: the hostage arrived %.1f m from its leader after %.1f s; ducked=%d airborne=%d (route nodes %d)", g_n.a, g_n.b, g_n.c, dist / kMetre, t, g_n.ducked ? 1 : 0, g_n.air ? 1 : 0, g_n.pathNodes );
		return;
	}
	if( t >= 45.0f )
		Finish( name, false, "link %d -> %d: after 45 s the hostage is %.1f m from its leader, state=%s move=%s ducked=%d airborne=%d (needed %s)", g_n.a, g_n.b, dist / kMetre, CNpcHostage::StateName( h->GetState()), tf_hostage_rules::FollowMoveName( h->CurrentMove()),
			g_n.ducked ? 1 : 0, g_n.air ? 1 : 0, wantDuck ? "a crouch" : "time in the air" );
}

// ---- P15cq.3: the control stage ----
//  control   a Rebel bot uses a held hostage (rebel-lead, no roll), walks 10 m away and back: it follows and is Held again within 3 m of its spot; the Rebel leads it again, a Special Force bot takes it over (led-sf), the Rebel's
//            Use on it only scares; the Special Force bot dies (lost), the Rebel leads it again (rebel-lead); led through a rescue zone by the Rebel it is NOT rescued, a Special Force member takes it over there and it is rescued.
//            Every step prints the TFHOSTAGE control lines of the hostage; one TFHOSTAGETEST control line sums up the checks.
bool ControlFarSpot( CNpcHostage *h, float dist, CBasePlayer *who, Vector &out )
{
	const Vector hold = h->HoldSpot();
	const int from = tf_nav_world::Loaded() ? tf_nav_world::NearestReachableNode( hold + Vector( 0, 0, h->pev->mins.z ), tf_hostage_rules::kAbilityHostage, h->edict()) : -1;
	for( float d = dist; d >= 7.5f * tf_hostage_rules::kInchesPerMeter; d -= 0.5f * tf_hostage_rules::kInchesPerMeter )
		for( int k = 0; k < 24; k++ )
		{
			const float r = k * 15.0f / kRad2Deg;
			Vector o;
			if( !FloorSpot( hold + Vector( cosf( r ), sinf( r ), 0 ) * d, who, o ))
				continue;
			TraceResult tr;
			TRACE_MONSTER_HULL( h->edict(), hold + Vector( 0, 0, 1 ), o - Vector( 0, 0, 36 ) + Vector( 0, 0, 1 ), ignore_monsters, h->edict(), &tr );
			if( tr.flFraction < 1.0f || tr.fStartSolid || tr.fAllSolid )
				continue;
			// the hostage's own route search must find a way there (a straight hull clear is not a walk)
			if( from >= 0 )
			{
				const int to = tf_nav_world::NearestReachableNode( o - Vector( 0, 0, 36.0f ), tf_hostage_rules::kAbilityHostage, h->edict());
				bool found = false;
				if( to >= 0 )
				{
					tf_nav::Path *p = new tf_nav::Path();
					tf_nav_world::ResetSearchBudget();
					found = tf_nav_world::FindPath( from, to, tf_hostage_rules::kAbilityHostage, nullptr, gpGlobals->time, *p, h->DevLinkCost()) == tf_nav::SearchResult::Found;
					delete p;
				}
				if( !found )
					continue;
			}
			out = o;
			return true;
		}
	return false;
}

const char *ControlName( CNpcHostage *h ) { return h ? tf_hostage_control::ControlName( h->ControlNow()) : "gone"; }

// P15cq.7 (H75, D7.3): the hostage on the minimap of each team in every control state. The one human host is the receiver: it is switched to a team, the radar is left to send
// (5 Hz), and the entity indexes of the last list sent to him are read back (the message as written, not a rule call). g_s.step = state * 2 + team (0 Rebel, 1 Special Force); g_s.n counts the failed reads.
struct RadarRow { const char *label; tf_hostage_control::Control want, alt; bool rebelSees, sfSees; };	// alt: another state the same row may already have moved to (a going-home hostage at its hold spot is Held at once)
const RadarRow kRadarRows[] = {
	{ "held",                 tf_hostage_control::Control::Held, tf_hostage_control::Control::Held, true, false },
	{ "led-by-special-force", tf_hostage_control::Control::LedBySf, tf_hostage_control::Control::LedBySf, false, true },
	{ "lost",                 tf_hostage_control::Control::Lost, tf_hostage_control::Control::Lost, false, false },
	{ "held-again",           tf_hostage_control::Control::Held, tf_hostage_control::Control::Held, true, false },
	{ "led-by-rebel",         tf_hostage_control::Control::LedByRebel, tf_hostage_control::Control::LedByRebel, true, false },
	{ "going-home",           tf_hostage_control::Control::GoingHome, tf_hostage_control::Control::Held, true, false },
	{ "escaping-alone",       tf_hostage_control::Control::EscapingAlone, tf_hostage_control::Control::EscapingAlone, false, false },
	{ "zone-run-ended",       tf_hostage_control::Control::Held, tf_hostage_control::Control::Held, true, false },
};
constexpr int kRadarRowCount = (int)( sizeof( kRadarRows ) / sizeof( kRadarRows[0] ));

// puts the hostage into row `row` of the table through the real paths (a Use call puts a leader next to it; the other states are control events)
void ApplyRadarRow( int row, CNpcHostage *h, CBasePlayer *sf, CBasePlayer *rb )
{
	using tf_hostage_control::Event;
	const float m = tf_hostage_rules::kInchesPerMeter;
	switch( row )
	{
	case 0: case 3: h->DevResetCall(); break;
	case 1: h->DevResetCall(); if( Place( sf, h, 1.5f * m, 20.0f )) h->Call( sf, true ); break;
	case 2: h->RaiseControl( Event::LeaderDied ); break;
	case 4: h->DevResetCall(); if( Place( rb, h, 1.5f * m, 20.0f )) h->Call( rb, true ); break;
	case 5: h->RaiseControl( Event::StoppedByRebel ); break;
	case 6: h->DevResetCall(); h->RaiseControl( Event::ZoneRunStart ); break;
	case 7: h->RaiseControl( Event::ZoneRunEnd ); break;
	default: break;
	}
}

void RadarThink( CNpcHostage *h, CBasePlayer *sf, CBasePlayer *rb )
{
	const char *name = "radar";
	CBasePlayer *host = g_s.host ? (CBasePlayer *)(CBaseEntity *)g_s.host : nullptr;
	if( !host || !host->IsAlive() || !sf || !rb )
	{
		Finish( name, false, "the human host, the Rebel bot or the Special Force bot is gone" );
		return;
	}
	const int total = kRadarRowCount * 2;
	if( g_s.step < total )
	{
		const int row = g_s.step / 2, side = g_s.step % 2;
		const RadarRow &r = kRadarRows[row];
		if( !h && row < kRadarRowCount )
		{
			Finish( name, false, "the hostage is gone at row %s", r.label );
			return;
		}
		if( g_s.hp0 == 0.0f )	// the first look at this step: apply the state (once per row) and the team, then wait for the next radar send
		{
			if( side == 0 )
				ApplyRadarRow( row, h, sf, rb );
			host->m_tfTeam = side == 0 ? tf_teams::Team::Rebel : tf_teams::Team::SpecialForce;
			g_s.hp0 = gpGlobals->time;
			g_s.at = gpGlobals->time + 0.45f;
			return;
		}
		int ents[tf_hostage_server::kMaxRecords];
		float sentAt = 0.0f;
		const int n = TFRadar_DevLastHostages( host->entindex(), ents, tf_hostage_server::kMaxRecords, &sentAt );
		bool has = false;
		for( int i = 0; i < n; i++ )
			if( ents[i] == h->entindex())
				has = true;
		const bool want = side == 0 ? r.rebelSees : r.sfSees;
		const bool fresh = sentAt > g_s.hp0;	// a list sent after the switch
		const bool ok = fresh && has == want && ( h->ControlNow() == r.want || h->ControlNow() == r.alt );
		if( !ok )
			g_s.n++;
		Line( "radar-step", ok, "%s: client %d is %s, hostage %d control=%s: %d hostage entr%s sent%s, this hostage %s (wanted %s)", r.label, host->entindex(), side == 0 ? "Rebel" : "Special Force", h->entindex(),
			tf_hostage_control::ControlName( h->ControlNow()), n, n == 1 ? "y" : "ies", fresh ? "" : " (no fresh list!)", has ? "SHOWN" : "not shown", want ? "shown" : "not shown" );
		g_s.hp0 = 0.0f;
		g_s.step++;
		g_s.at = gpGlobals->time + 0.05f;
		return;
	}
	if( g_s.step == total )	// the end: the hostage is killed: removed from every minimap
	{
		if( !h )
		{
			Finish( name, false, "the hostage is gone before the kill step" );
			return;
		}
		h->TakeDamage( rb->pev, rb->pev, 10000.0f, DMG_BULLET );
		g_s.step++;
		g_s.at = gpGlobals->time + 0.8f;
		return;
	}
	int ents[tf_hostage_server::kMaxRecords];
	float sentAt = 0.0f;
	const int n = TFRadar_DevLastHostages( host->entindex(), ents, tf_hostage_server::kMaxRecords, &sentAt );
	const int eh = g_s.hostage ? ( (CBaseEntity *)g_s.hostage )->entindex() : 0;
	bool has = false;
	for( int i = 0; i < n; i++ )
		if( ents[i] == eh )
			has = true;
	Line( "radar-step", !has && sentAt > 0.0f, "killed: the dead hostage %d is %s on the minimap (%d hostage entries sent)", eh, has ? "SHOWN" : "not shown", n );
	Finish( name, g_s.n == 0 && !has, "%d of %d rows wrong (each control state, a Rebel and a Special Force receiver, then the kill)", g_s.n + ( has ? 1 : 0 ), total + 1 );
}

// P15cu.1 (H115 to H118): the hostage health bar. The one human host is the receiver; it is switched to each team in turn (Rebel, Special Force, none = a pure spectator), the server is left to send
// (TFHostHP, every frame), and the last list sent to him is read back with its time (the message as written, not a rule call). The rule list of each team (BuildForTeam) is also read in the very frame the
// event is applied (the same-frame check). g_s.step = row * 3 + side; g_s.hp0 != 0 means the row's event was applied; g_s.n counts the failed reads.
enum HpAct { HpRebelLead, HpHealth40, HpHealthLow, HpSfTakeover, HpSfStop, HpSfRecall, HpLost, HpGoingHome, HpHeld, HpRebelLead2, HpRebelStop, HpEscaping, HpRunEnded, HpRebelLead3, HpKilled };
struct HpRow { const char *label; HpAct act; bool has[3]; };	// has: the Rebel, Special Force and no-team receiver's list holds the hostage
const HpRow kHpRows[] = {
	{ "rebel-lead",       HpRebelLead,  { true,  false, true  } },
	{ "health-40",        HpHealth40,   { true,  false, true  } },
	{ "health-below-1",   HpHealthLow,  { true,  false, true  } },
	{ "sf-takeover",      HpSfTakeover, { false, true,  true  } },
	{ "sf-stopped",       HpSfStop,     { false, false, false } },
	{ "sf-recall",        HpSfRecall,   { false, true,  true  } },
	{ "lost",             HpLost,       { false, false, false } },
	{ "going-home",       HpGoingHome,  { false, false, false } },
	{ "held",             HpHeld,       { false, false, false } },
	{ "rebel-lead-2",     HpRebelLead2, { true,  false, true  } },
	{ "rebel-stopped",    HpRebelStop,  { false, false, false } },
	{ "escaping-alone",   HpEscaping,   { false, false, false } },
	{ "zone-run-ended",   HpRunEnded,   { false, false, false } },
	{ "rebel-lead-3",     HpRebelLead3, { true,  false, true  } },
	{ "killed",           HpKilled,     { false, false, false } },
};
constexpr int kHpRowCount = (int)( sizeof( kHpRows ) / sizeof( kHpRows[0] ));
const char *kHpSide[3] = { "Rebel", "Special Force", "no team" };
const tf_teams::Team kHpTeam[3] = { tf_teams::Team::Rebel, tf_teams::Team::SpecialForce, tf_teams::Team::Unassigned };

void ApplyHpRow( int row, CNpcHostage *h, CBasePlayer *sf, CBasePlayer *rb )
{
	using tf_hostage_control::Event;
	const float m = tf_hostage_rules::kInchesPerMeter;
	switch( kHpRows[row].act )
	{
	case HpRebelLead: case HpRebelLead2: case HpRebelLead3: h->DevResetCall(); h->pev->health = h->pev->max_health; if( Place( rb, h, 1.5f * m, 20.0f )) h->Call( rb, true ); break;
	case HpHealth40: h->pev->health = 40.0f; break;
	case HpHealthLow: h->pev->health = 0.4f; break;
	case HpSfTakeover: h->pev->health = h->pev->max_health; if( Place( sf, h, 1.5f * m, 20.0f )) h->Call( sf, true ); break;
	case HpSfStop: if( Place( sf, h, 1.5f * m, 20.0f )) h->Call( sf, true ); break;
	case HpSfRecall: if( Place( sf, h, 1.5f * m, 20.0f )) h->Call( sf, true ); break;
	case HpLost: h->RaiseControl( Event::LeaderDied ); break;
	case HpGoingHome: h->RaiseControl( Event::SentHome ); break;
	case HpHeld: h->RaiseControl( Event::ArrivedHome ); break;
	case HpRebelStop: h->RaiseControl( Event::StoppedByRebel ); break;
	case HpEscaping: h->DevResetCall(); h->RaiseControl( Event::ZoneRunStart ); break;
	case HpRunEnded: h->RaiseControl( Event::ZoneRunEnd ); break;
	case HpKilled: h->TakeDamage( rb->pev, rb->pev, 10000.0f, DMG_BULLET ); break;
	}
}

bool HpListHas( const tf_hostage_hp::List &l, int ent, int *health )
{
	for( int i = 0; i < l.n; i++ )
		if( l.e[i].ent == ent ) { if( health ) *health = l.e[i].health; return true; }
	return false;
}

void HpBarThink( CNpcHostage *h, CBasePlayer *sf, CBasePlayer *rb )
{
	const char *name = "hpbar";
	CBasePlayer *host = g_s.host ? (CBasePlayer *)(CBaseEntity *)g_s.host : nullptr;
	const int total = kHpRowCount * 3;
	if( !host || !sf || !rb )
	{
		Finish( name, false, "the human host, the Rebel bot or the Special Force bot is gone" );
		return;
	}
	if( g_s.step < total )
	{
		const int row = g_s.step / 3, side = g_s.step % 3;
		const HpRow &r = kHpRows[row];
		const int ent = g_s.which;	// the hostage's entity index (it stays valid after its death for the killed row)
		if( !h && r.act != HpKilled && row < kHpRowCount )
		{
			Finish( name, false, "the hostage is gone at row %s", r.label );
			return;
		}
		if( g_s.hp0 == 0.0f )	// the first look at this step: apply the row's event (once per row) and the receiver's team, then wait for the server to send
		{
			if( side == 0 )
			{
				ApplyHpRow( row, h, sf, rb );
				g_s.t0 = gpGlobals->time;
				// the same frame as the event: the lists the rule gives to a Rebel, a Special Force member and a spectator
				bool same = true;
				char got[64] = "";
				for( int t = 0; t < 3; t++ )
				{
					tf_hostage_hp::List now;
					tf_hostage_hp_server::BuildForTeam( (int)kHpTeam[t], now );
					const bool has = HpListHas( now, ent, nullptr );
					same = same && has == r.has[t];
					snprintf( got + strlen( got ), sizeof( got ) - strlen( got ), "%s%d", t ? "," : "", has ? 1 : 0 );
				}
				if( !same ) g_s.n++;
				Line( "hpbar-frame", same, "%s: in the frame of the event the rule lists hold the hostage for (Rebel, Special Force, no team) = (%s), wanted (%d,%d,%d)", r.label, got, r.has[0] ? 1 : 0, r.has[1] ? 1 : 0, r.has[2] ? 1 : 0 );
			}
			host->m_tfTeam = kHpTeam[side];
			g_s.hp0 = gpGlobals->time;
			g_s.at = gpGlobals->time + 0.3f;
			return;
		}
		tf_hostage_hp::List sent;
		float sentAt = 0.0f;
		const bool any = tf_hostage_hp_server::DevSent( host->entindex(), sent, &sentAt );
		if( !any ) sent.n = 0;
		int pct = 0;
		const bool has = HpListHas( sent, ent, &pct );
		bool ok = has == r.has[side];
		char extra[120] = "";
		if( ok && has && r.act == HpHealth40 && pct != 40 ) { ok = false; snprintf( extra, sizeof( extra ), " (health %d %%, wanted 40)", pct ); }
		if( ok && has && r.act == HpHealthLow && pct != 1 ) { ok = false; snprintf( extra, sizeof( extra ), " (health %d %%, wanted 1: a living hostage never shows an empty bar)", pct ); }
		if( ok && has && ( r.act == HpRebelLead || r.act == HpSfTakeover ) && pct != 100 ) { ok = false; snprintf( extra, sizeof( extra ), " (health %d %%, wanted 100)", pct ); }
		if( ok && side == 0 && r.act != HpKilled && has && sentAt < g_s.t0 && ( r.act == HpHealth40 || r.act == HpHealthLow || r.act == HpRebelLead || r.act == HpRebelLead2 || r.act == HpRebelLead3 ))
		{
			ok = false;
			snprintf( extra, sizeof( extra ), " (the list was sent at %.2f, before the event at %.2f)", sentAt, g_s.t0 );
		}
		if( !ok ) g_s.n++;
		Line( "hpbar-step", ok, "%s: client %d is %s, hostage %d control=%s following=%d: %d entr%s sent, this hostage %s (wanted %s)%s", r.label, host->entindex(), kHpSide[side], ent,
			h ? tf_hostage_control::ControlName( h->ControlNow()) : "dead", h && h->Following() ? 1 : 0, sent.n, sent.n == 1 ? "y" : "ies", has ? "SHOWN" : "not shown", r.has[side] ? "shown" : "not shown", extra );
		g_s.hp0 = 0.0f;
		g_s.step++;
		g_s.at = gpGlobals->time + 0.05f;
		return;
	}
	// the end: the bots never got a message
	int botSends = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && ( p->pev->flags & FL_FAKECLIENT ))
			botSends += tf_hostage_hp_server::DevSends( i );
	}
	Line( "hpbar-step", botSends == 0, "bots: %d TFHostHP messages sent to bots (must be 0)", botSends );
	Finish( name, g_s.n == 0 && botSends == 0, "%d of %d reads wrong (every control state, a Rebel, a Special Force and a no-team receiver, health, take-over and the kill)", g_s.n + ( botSends ? 1 : 0 ), total + kHpRowCount );
}

// P15cq.5: every living Rebel is put 40 m or more from the hostage (a Lost hostage reacts to a Rebel near it or in its sight), spread over different spots
void ParkRebels( CNpcHostage *h )
{
	const float m = tf_hostage_rules::kInchesPerMeter;
	int k = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || !p->IsAlive() || p->m_tfTeam != tf_teams::Team::Rebel )
			continue;
		if( !tf_nav_world::Loaded())
			continue;
		const tf_nav::Graph &g = tf_nav_world::Graph();
		int seen = 0;
		for( int n = 0; n < g.Count(); n++ )
		{
			const Vector fl = tf_nav_world::ToVector( g.At( n ).floor );
			if(( fl - h->GetAbsOrigin()).Length() < 40.0f * m )
				continue;
			Vector o;
			if( seen++ < k * 7 || !FloorSpot( fl, p, o ))
				continue;
			PutPlayer( p, o, h->GetAbsOrigin());
			k++;
			break;
		}
	}
}

// P15ct.7 (H104): a Special Force member within 10 m in sight takes a hostage whose rescuer dies (hostages start beside Special Force since P15ct.3): the stages of the rescuer's death need nobody near,
// so every other Special Force player is put 40 m or more away (a set-up change: the expectations of the stage stay)
void ParkOtherSf( CNpcHostage *h, CBasePlayer *keep )
{
	const float m = tf_hostage_rules::kInchesPerMeter;
	int k = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || p == keep || !p->IsPlayer() || !p->IsAlive() || p->m_tfTeam != tf_teams::Team::SpecialForce || !tf_nav_world::Loaded())
			continue;
		const tf_nav::Graph &g = tf_nav_world::Graph();
		int seen = 0;
		for( int n = 0; n < g.Count(); n++ )
		{
			const Vector fl = tf_nav_world::ToVector( g.At( n ).floor );
			if(( fl - h->GetAbsOrigin()).Length() < 40.0f * m )
				continue;
			Vector o;
			if( seen++ < k * 7 || !FloorSpot( fl, p, o ))
				continue;
			PutPlayer( p, o, h->GetAbsOrigin());
			k++;
			break;
		}
	}
}

void ControlThink( CNpcHostage *h, CBasePlayer *sf, CBasePlayer *rb )
{
	using tf_hostage_control::Control;
	const float now = gpGlobals->time;
	const float m = tf_hostage_rules::kInchesPerMeter;
	const char *name = "control";
	// g_s.flags: bit i = check i passed; g_s.n counts the checks
	auto Pass = [&]( int bit, bool ok ) { if( ok ) g_s.flags |= 1 << bit; else g_s.flags &= ~( 1 << bit ); };
	if( !sf || !rb )
	{
		Finish( name, false, "a Rebel bot or the Special Force bot is gone" );
		return;
	}
	if( g_s.step != 11 && !h )
	{
		Finish( name, false, "the hostage is gone at step %d", g_s.step );
		return;
	}
	const Vector hold = h ? h->HoldSpot() : g_vecZero;
	const float homeDist = h ? ( h->GetAbsOrigin() - hold ).Length2D() : 0.0f;
	switch( g_s.step )
	{
	case 0:	// a Rebel within 1.5 m uses the held hostage; the roll is forced to 0.99: a Rebel's Use never rolls
		Pass( 0, h->ControlNow() == Control::Held );
		tf_hostage_server::SetForcedRoll( 0.99f );
		if( !Place( rb, h, 1.5f * m, 20.0f ))
		{
			Finish( name, false, "no spot for the Rebel bot" );
			return;
		}
		h->Call( rb, true );
		Pass( 1, !strcmp( h->DevLastCall(), "rebel-lead" ) && h->Following() && h->Leader() == rb && h->ControlNow() == Control::LedByRebel );
		g_s.step = 1;
		g_s.at = now + 0.3f;
		return;
	case 1:	// the Rebel is moved 10 m away
	{
		Vector farSpot;
		if( !ControlFarSpot( h, 10.0f * m, rb, farSpot ))
		{
			Finish( name, false, "no spot 5 to 10 m from the hold spot" );
			return;
		}
		PutPlayer( rb, farSpot, hold );
		g_s.spot = farSpot;
		g_s.t0 = now;
		g_s.step = 2;
		g_s.at = now + 0.5f;
		return;
	}
	case 2:	// it follows him out of the 3 m circle (and is still led by the Rebel there)
		if( homeDist > 4.0f * m && h->ControlNow() == Control::LedByRebel )
		{
			Pass( 2, true );
			g_s.hp0 = homeDist;
			g_s.step = 3;
			g_s.at = now + 0.2f;
		}
		else if( now - g_s.t0 > 20.0f )
			Finish( name, false, "the hostage did not follow the Rebel out of the circle in 20 s (%.1f m from its spot, control %s, Rebel %.1f m from the spot, follow move %s)", homeDist / m, ControlName( h ), ( rb->pev->origin - hold ).Length2D() / m, tf_hostage_rules::FollowMoveName( h->CurrentMove()));
		return;
	case 3:	// the Rebel is back at the hold spot: the hostage follows and is Held again within 3 m of it (H77)
	{
		Vector o;
		if( !FloorSpot( hold + Vector( 60, 0, 0 ), rb, o ) && !FloorSpot( hold + Vector( -60, 0, 0 ), rb, o ) && !FloorSpot( hold + Vector( 0, 60, 0 ), rb, o ))
			o = hold + Vector( 0, 0, 37 );
		PutPlayer( rb, o, o + Vector( 100, 0, 0 ));
		g_s.t0 = now;
		g_s.step = 4;
		g_s.at = now + 0.3f;
		return;
	}
	case 4:
		if( h->ControlNow() == Control::Held && !h->Following() && homeDist <= 3.0f * m )
		{
			Pass( 3, true );
			g_s.hp1 = homeDist;
			g_s.step = 5;
			g_s.at = now + 0.3f;
		}
		else if( now - g_s.t0 > 25.0f )
			Finish( name, false, "the hostage was not Held again within 25 s (%.1f m from its spot, control %s, following %d)", homeDist / m, ControlName( h ), h->Following() ? 1 : 0 );
		return;
	case 5:	// the Rebel leads it again and walks out; the Rebel's own second Use stops it: it walks home alone (H77)
		if( !Place( rb, h, 1.5f * m, 20.0f ))
		{
			Finish( name, false, "no spot for the Rebel bot (second lead)" );
			return;
		}
		h->Call( rb, true );
		g_s.step = 6;
		g_s.at = now + 0.3f;
		return;
	case 6:
	{
		Vector farSpot;
		if( !ControlFarSpot( h, 10.0f * m, rb, farSpot ))
		{
			Finish( name, false, "no far spot (second lead)" );
			return;
		}
		PutPlayer( rb, farSpot, hold );
		g_s.t0 = now;
		g_s.step = 7;
		g_s.at = now + 0.5f;
		return;
	}
	case 7:	// out of the circle: the Rebel's second Use stops it and it walks home alone (H77)
		if( homeDist > 4.0f * m )
		{
			if( !Place( rb, h, 1.5f * m, 20.0f ))
			{
				Finish( name, false, "no spot for the Rebel bot (stop)" );
				return;
			}
			h->Call( rb, true );
			Pass( 11, !strcmp( h->DevLastCall(), "stop" ) && !h->Following() && h->ControlNow() == Control::GoingHome );
			g_s.t0 = now;
			g_s.step = 20;
			g_s.at = now + 0.3f;
		}
		else if( now - g_s.t0 > 20.0f )
			Finish( name, false, "the hostage did not follow out of the circle (second lead): %.1f m, control %s", homeDist / m, ControlName( h ));
		return;
	case 20:	// it walks home by itself and is Held there; then the Rebel leads it again and walks out (third lead)
		if( h->ControlNow() == Control::Held && !h->Following() && homeDist <= 3.0f * m )
		{
			Pass( 12, true );
			if( !Place( rb, h, 1.5f * m, 20.0f ))
			{
				Finish( name, false, "no spot for the Rebel bot (third lead)" );
				return;
			}
			h->Call( rb, true );
			g_s.step = 21;
			g_s.at = now + 0.3f;
		}
		else if( now - g_s.t0 > 25.0f )
			Finish( name, false, "after the stop the hostage was not Held at its spot within 25 s (%.1f m away, control %s, following %d)", homeDist / m, ControlName( h ), h->Following() ? 1 : 0 );
		return;
	case 21:
	{
		Vector farSpot;
		if( !ControlFarSpot( h, 10.0f * m, rb, farSpot ))
		{
			Finish( name, false, "no far spot (third lead)" );
			return;
		}
		PutPlayer( rb, farSpot, hold );
		g_s.t0 = now;
		g_s.step = 22;
		g_s.at = now + 0.5f;
		return;
	}
	case 22:	// out of the circle: a Special Force member takes it over (H76: the normal call; roll forced 0)
		if( homeDist > 4.0f * m )
		{
			tf_hostage_server::SetForcedRoll( 0.0f );
			if( !PlaceClear( sf, h, 1.7f * m, 140.0f ))
			{
				Finish( name, false, "no spot for the Special Force bot" );
				return;
			}
			h->Call( sf, true );
			Pass( 4, h->ControlNow() == Control::LedBySf && h->Leader() == sf && !strcmp( h->DevLastCall(), "follow" ));
			// the Rebel's Use on a hostage a Special Force member leads: only the scared pose
			if( !PlaceClear( rb, h, 1.2f * m, 20.0f ))
			{
				Finish( name, false, "no spot for the Rebel bot (scared check)" );
				return;
			}
			h->Call( rb, true );
			Pass( 5, !strcmp( h->DevLastCall(), "scared" ) && h->ControlNow() == Control::LedBySf && h->Leader() == sf );
			g_s.step = 8;
			g_s.at = now + 0.4f;
		}
		else if( now - g_s.t0 > 20.0f )
			Finish( name, false, "the hostage did not follow out of the circle (second lead): %.1f m, control %s", homeDist / m, ControlName( h ));
		return;
	case 8:	// the Special Force leader dies: Lost (P15cq.5: it acts by its trait; the Rebels are first parked far away, a Rebel near it would send it home); a Rebel's Use within 2 m leads it (H72, H76)
		ParkRebels( h );
		ParkOtherSf( h, sf );		// P15cu.9: P15ct.7 (H104) hands a hostage whose rescuer dies to a Special Force member within 10 m in sight (a bot beside it did, then rescued it): nobody near, as the other death stages do
		sf->pev->flags &= ~FL_GODMODE;
		sf->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 1000.0f, DMG_BULLET );
		g_s.step = 9;
		g_s.at = now + 0.6f;
		return;
	case 9:
		Pass( 6, !sf->IsAlive() && h->ControlNow() == Control::Lost && !h->Following());
		if( !PlaceClear( rb, h, 1.2f * m, 20.0f ))
		{
			Finish( name, false, "no spot for the Rebel bot (lost hostage)" );
			return;
		}
		h->Call( rb, true );
		Pass( 7, !strcmp( h->DevLastCall(), "rebel-lead" ) && h->ControlNow() == Control::LedByRebel && h->Leader() == rb );
		g_s.step = 10;
		g_s.at = now + 0.3f;
		return;
	case 10:	// the Rebel leads it through a rescue zone: it is NOT rescued (a Rebel-led hostage is never rescued by a zone)
	{
		Vector zp;
		if( tf_hostage_server::ZoneCount() < 1 || !tf_hostage_server::ZonePoint( 0, zp ))
		{
			Finish( name, false, "the map has no rescue zone" );
			return;
		}
		Vector o;
		if( !FloorSpot( zp + Vector( 40, 0, 0 ), rb, o ))
			o = zp + Vector( 0, 0, 37 );
		PutPlayer( rb, o, zp );
		h->pev->velocity = g_vecZero;
		UTIL_SetOrigin( h, zp + Vector( 0, 0, 37.0f ));
		g_s.sx = zp;
		g_s.hp0 = (float)tf_hostage_server::RescuedCount();
		g_s.step = 11;
		g_s.at = now + 1.5f;
		return;
	}
	case 11:
		if( g_s.which == 0 )
		{
			// 1.5 s later in the zone: still alive, still led by the Rebel, not rescued
			Pass( 8, h && h->ControlNow() == Control::LedByRebel && h->Following() && tf_hostage_server::RescuedCount() == (int)g_s.hp0 );
			if( !h )
			{
				Finish( name, false, "the hostage was rescued while led by the Rebel" );
				return;
			}
			if( !PlaceClear( ( g_s.sf2 ? (CBasePlayer *)(CBaseEntity *)g_s.sf2 : sf ), h, 1.7f * m, 140.0f ))
			{
				Finish( name, false, "no spot for the second Special Force bot" );
				return;
			}
			g_s.which = 1;
			tf_hostage_server::SetForcedRoll( 0.0f );
			h->Call( ( g_s.sf2 ? (CBasePlayer *)(CBaseEntity *)g_s.sf2 : sf ), true );	// a living Special Force member takes it over inside the zone
			Pass( 9, h->ControlNow() == Control::LedBySf );
			g_s.at = now + 1.0f;
			return;
		}
		Pass( 10, !h && tf_hostage_server::RescuedCount() == (int)g_s.hp0 + 1 );
		Finish( name, g_s.flags == 0x1FFF, "checks=0x%x (need 0x1FFF): rebel-lead no roll, out and home %.1f m (Held again at %.1f m), the Rebel's second Use sends it home alone, SF take-over, scared, lost, rebel-lead of a lost one, zone with a Rebel: not rescued, with SF: rescued (rescues %d -> %d)",
			g_s.flags, g_s.hp0 / m, g_s.hp1 / m, (int)g_s.hp0, tf_hostage_server::RescuedCount());
		return;
	default:
		Finish( name, false, "bad step" );
		return;
	}
}

// P15ct.8 helpers of the zone-run stages
float FragSum( void )
{
	float sum = 0.0f;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer())
			sum += p->pev->frags;
	}
	return sum;
}

// every living bot of the Rebels (and of Special Force when sfToo; never `keep`) goes to a waypoint 26 m or more from the hostage and 14 m or more from the route and the zone goal (so no Rebel sees the hostage, watches the route or holds the zone)
void ParkAway( CNpcHostage *h, const CNpcHostage::ZonePlan &plan, CBasePlayer *keep, bool sfToo )
{
	const float m = tf_hostage_rules::kInchesPerMeter;
	if( !tf_nav_world::Loaded())
		return;
	const tf_nav::Graph &g = tf_nav_world::Graph();
	const Vector hp = h->GetAbsOrigin();
	std::vector<int> good, fallback;
	for( int n = 0; n < g.Count(); n++ )
	{
		const Vector fl = tf_nav_world::ToVector( g.At( n ).floor );
		if(( fl - hp ).Length() < 26.0f * m )
			continue;
		fallback.push_back( n );
		bool clearOf = ( fl - plan.goal ).Length() >= 14.0f * m;
		for( int k = 0; k < plan.n && clearOf; k++ )
			clearOf = ( fl - plan.pts[k] ).Length() >= 14.0f * m;
		if( clearOf )
			good.push_back( n );
	}
	const std::vector<int> &pool = good.empty() ? fallback : good;
	if( good.empty())
		ALERT( at_console, "TFHOSTAGETEST park-away: no waypoint 14 m from the route and the zone goal: parking 26 m from the hostage only\n" );
	int k = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || p == keep || !p->IsPlayer() || !p->IsAlive() || !( p->pev->flags & FL_FAKECLIENT ))
			continue;
		if( p->m_tfTeam != tf_teams::Team::Rebel && !( sfToo && p->m_tfTeam == tf_teams::Team::SpecialForce ))
			continue;
		for( size_t tries = 0; tries < pool.size() && !pool.empty(); tries++ )
		{
			const int node = pool[( (size_t)k * 31 + tries * 7 + 3 ) % pool.size()];
			Vector o;
			if( !FloorSpot( tf_nav_world::ToVector( g.At( node ).floor ), p, o ))
				continue;
			PutPlayer( p, o, hp );
			k++;
			break;
		}
	}
}

// one step of the search for a spot for the hostage whose route to a zone is [lo, hi] long, out of sight of every zone; g_s.n is the cursor over the waypoints. 1 found (placed: the hostage is there, its senses are cleared), 0 go on, -1 none left
int FindRouteSpot( CNpcHostage *h, CBasePlayer *who, float lo, float hi, CNpcHostage::ZonePlan &plan )
{
	if( !tf_nav_world::Loaded())
		return -1;
	const tf_nav::Graph &g = tf_nav_world::Graph();
	const int count = g.Count();
	for( int tries = 0; tries < 6; tries++ )
	{
		if( g_s.n >= count )
			return -1;
		const int node = (int)( ( (long long)g_s.n * 97 + 13 ) % count );
		Vector o;
		if( !FloorSpot( tf_nav_world::ToVector( g.At( node ).floor ), who, o ))
		{
			g_s.n++;
			continue;
		}
		const Vector feet = o - Vector( 0, 0, 36.0f );
		if( !h->DevPlanRoute( feet, plan ))
		{
			if( plan.busy )
				return 0;	// the search budget of this frame is used: the same waypoint again
			g_s.n++;
			continue;
		}
		g_s.n++;
		if( plan.len < lo || plan.len > hi )
			continue;
		int zone = -1;
		Vector pt;
		float dist = 0.0f;
		if( tf_hostage_server::ZoneSeenFrom( feet + h->pev->view_ofs, 1e9f, zone, pt, dist ))
			continue;	// it must not see the zone
		UTIL_SetOrigin( h, feet );
		h->pev->velocity = g_vecZero;
		h->DevZoneReset();
		h->DevResetCall();
		return 1;
	}
	return 0;
}

CNpcHostage *RawHostage( void )
{
	CNpcHostage *h = g_s.hostage ? dynamic_cast<CNpcHostage *>( (CBaseEntity *)g_s.hostage ) : nullptr;
	if( h && ( h->pev->deadflag != DEAD_NO || ( h->pev->flags & FL_KILLME ) || h->Rescued()))
		return nullptr;
	return h;
}

// ---- P15cq.6: the zone-run stages (P15ct.8: out of range = beyond the route reach, a route of reach + 5 m, or "--" when the map has no such spot; the Rebels are parked clear of the route and the zone; no start in the first 10 s of Live) ----
//  zonerun-<coward|neutral|brave> [fight]   every other player is parked; the hostage (forced trait) is put on a clear line to a rescue zone: first out of range (brave / neutral 25 m, coward 15 m: it stays put), then in range
//            (15 m, coward 8 m: it runs: control escaping-alone, not being rescued) until it is rescued with no leader (no frag). With "fight": a Rebel bot 8 m away fires (noted shots) for 4 s: brave and neutral take cover
//            (zone-run cover), a coward scatters (zone-run scatter, toward=); after 3 s of quiet the run goes on and ends in the rescue. One TFHOSTAGETEST line with the checks.
bool PlaceHostageForZone( CNpcHostage *h, CBasePlayer *who, float loDist, float hiDist, int k )
{
	Vector zp;
	if( tf_hostage_server::NearestZone( h->HoldSpot(), zp ) < 0 )
		return false;
	const float a = k * 15.0f / kRad2Deg;
	for( float r = 0.0f; r <= 2400.0f; r += 16.0f )
	{
		const Vector spot = zp + Vector( cosf( a ), sinf( a ), 0.0f ) * r;
		const float box = tf_hostage_server::ZoneDistance( spot );
		if( box < loDist )
			continue;
		if( box > hiDist )
			return false;
		Vector o;
		if( !FloorSpot( spot, who, o ))
			continue;
		const Vector feet = o - Vector( 0, 0, 36.0f );
		int zone = -1;
		Vector pt;
		float dist = 0.0f;
		if( !tf_hostage_server::ZoneSeenFrom( feet + h->pev->view_ofs, 80.0f * tf_hostage_rules::kInchesPerMeter, zone, pt, dist ) || dist < loDist || dist > hiDist )
			continue;
		UTIL_SetOrigin( h, feet );
		h->pev->velocity = g_vecZero;
		h->DevZoneReset();
		h->DevResetCall();
		return true;
	}
	return false;
}

void ZoneRunThink( void )
{
	using tf_hostage_control::Control;
	using tf_hostage_rules::Trait;
	const float now = gpGlobals->time;
	const float m = tf_hostage_rules::kInchesPerMeter;
	const char *name = g_s.name;
	CNpcHostage *h = g_s.hostage ? dynamic_cast<CNpcHostage *>( (CBaseEntity *)g_s.hostage ) : nullptr;
	if( h && ( h->pev->deadflag != DEAD_NO || ( h->pev->flags & FL_KILLME ) || h->Rescued()))
		h = nullptr;	// rescued (removed) or dead
	CBasePlayer *rb = g_s.rebel ? (CBasePlayer *)(CBaseEntity *)g_s.rebel : nullptr;
	CBasePlayer *who = rb ? rb : (CBasePlayer *)UTIL_PlayerByIndex( 1 );
	const bool fight = g_s.which != 0;
	Trait t = Trait::Neutral;
	tf_hostage_rules::TraitFromName( name + 8, t );
	const bool coward = t == Trait::Coward;
	auto Pass = [&]( int bit, bool ok ) { if( ok ) g_s.flags |= 1 << bit; else g_s.flags &= ~( 1 << bit ); };
	if( !h )
	{
		if( g_s.step == 3 && tf_hostage_server::RescuedCount() == (int)g_s.hp0 + 1 )
			Pass( 1, true );	// a short run (a coward 1 to 9 m away) ended in the rescue before the first look: it ran by itself, the log line shows the escaping-alone start
		if( g_s.step != 4 && !( g_s.step == 3 && ( g_s.flags & 2 )))
		{
			Finish( name, false, "the hostage died or is gone before the run (step %d, flags 0x%x)", g_s.step, g_s.flags );
			return;
		}
		// rescued: the round count went up by one (no leader, so no frag to anybody)
		Pass( 4, tf_hostage_server::RescuedCount() == (int)g_s.hp0 + 1 );
		bool intoZone = false;
		if( fight && coward && ( g_s.flags & 4 ) && !( g_s.flags & 8 ) && ( g_s.flags & 16 ))
		{
			// P15ct.8: a scared coward near a big zone ran into it while scattering and was rescued there: the scatter was seen (check 2), the run going on after the fight cannot be (the run was over)
			Pass( 3, true );
			Pass( 5, true );
			intoZone = true;
		}
		const int want = fight ? ( coward ? 0x3F : 0x1F ) : 0x13;
		g_s.step = 4;
		Finish( name, g_s.flags == want, "flags=0x%x (need 0x%x): out of range it stays (%s), in range it runs as escaping-alone (not being rescued), it is rescued with no leader (rescues %d -> %d)%s", g_s.flags, want, tf_hostage_rules::TraitName( t ), (int)g_s.hp0,
			tf_hostage_server::RescuedCount(), fight ? ( intoZone ? "; the fight: it scattered and ran into the zone: rescued there (the run going on and the lean statistics are not observable)" : "; the fight: cover (brave, neutral) or scatter (coward), then the run went on" ) : "" );
		return;
	}
	if( g_s.step == 0 && tf_hostage_server::LiveFor() < 10.5f )
	{
		g_s.at = now + 0.5f;	// P15ct.8 (H109): no run in the first 10 s of Live
		return;
	}
	switch( g_s.step )
	{
	case 0:	// out of range (P15ct.8): a route of reach + 5 m, out of sight of every zone: it holds (why=far)
	{
		CNpcHostage::ZonePlan *pl = new CNpcHostage::ZonePlan();
		const float reach = tf_hostage_lost::RunReach( t );
		const int r = FindRouteSpot( h, who, reach + 4.0f * m, reach + 30.0f * m, *pl );
		if( r == 1 )
			ParkAway( h, *pl, nullptr, false );
		delete pl;
		if( r == 0 )
		{
			g_s.at = now + 0.05f;
			return;
		}
		g_s.n = 0;
		if( r < 0 )
		{
			ALERT( at_console, "TFHOSTAGETEST %s %s: no spot at a route of %.0f m (reach + 5 m) out of sight of a zone on this map: the out-of-range check is skipped (--)\n", SpMp(), name, reach / m + 5.0f );
			Pass( 0, true );
			g_s.step = 2;
			g_s.at = now + 0.05f;
			return;
		}
		g_s.step = 1;
		g_s.at = now + 5.0f;
		return;
	}
	case 1:
		Pass( 0, h->ControlNow() == Control::Held && !h->DevZoneRunning() && !strcmp( h->DevHoldWhy(), "far" ));
		g_s.step = 2;
		g_s.n = 0;
		g_s.at = now + 0.05f;
		return;
	case 2:	// in range: a spot from which it finds a hostage route (other angles are tried)
		if( !PlaceHostageForZone( h, who, ( coward ? ( fight ? 12.0f : 1.0f ) : 10.0f ) * m, ( coward ? ( fight ? 17.0f : 9.4f ) : 19.4f ) * m, g_s.n ))	// P15ct.8: a scared coward runs 5 to 10 m of path from the fight: 12 m or more from the zone it cannot run into it
		{
			if( ++g_s.n >= 24 )
			{
				Finish( name, false, "no clear spot in range of a rescue zone with a route (flags 0x%x)", g_s.flags );
				return;
			}
			g_s.at = now + 0.05f;
			return;
		}
		{
			CNpcHostage::ZonePlan *pl = new CNpcHostage::ZonePlan();
			const bool routed = h->DevPlanRoute( h->GetAbsOrigin(), *pl );
			if( routed )
				ParkAway( h, *pl, nullptr, false );	// P15ct.8: no Rebel near the route or the zone
			delete pl;
			if( !routed )
			{
				if( ++g_s.n >= 24 )
				{
					Finish( name, false, "no clear spot in range of a rescue zone with a route (flags 0x%x)", g_s.flags );
					return;
				}
				g_s.at = now + 0.05f;
				return;
			}
		}
		g_s.hp0 = (float)tf_hostage_server::RescuedCount();
		g_s.step = 3;
		g_s.at = now + ( fight ? 1.3f : 4.0f );	// a run of 7 to 19 m is over within 4 s: the fight must reach it on the way
		return;
	case 3:
		if( h->ControlNow() != Control::EscapingAlone )
		{
			if( ++g_s.n >= 24 )
			{
				Finish( name, false, "it never started a zone run (control=%s, flags 0x%x)", tf_hostage_control::ControlName( h->ControlNow()), g_s.flags );
				return;
			}
			g_s.step = 2;
			g_s.at = now + 0.05f;
			return;
		}
		Pass( 1, h->DevZoneRunning() && !tf_hostage_control::BeingRescued( h->ControlNow()) && !h->Following());
		g_s.t0 = now;
		g_s.n = 0;
		g_s.step = 4;
		g_s.at = now + ( fight ? 0.05f : 0.3f );
		return;
	case 4:	// running; with "fight": a gunfight 8 m from it for 4 s
		if( fight && g_s.n >= 0 )
		{
			if( g_s.n == 0 && rb )
			{
				if( !Place( rb, h, 8.0f * m, 200.0f ))
				{
					Finish( name, false, "no spot for the Rebel bot (fight)" );
					return;
				}
				g_s.t0 = now;
				g_s.n = 1;
			}
			if( g_s.n == 1 )
			{
				if( rb )
					tf_hostage_server::NoteShot( rb->pev->origin + rb->pev->view_ofs );
				if( now - g_s.t0 > 1.0f && !( g_s.flags & ( 1 << 2 )))
				{
					const int ph = h->DevZonePhase();
					Pass( 2, coward ? ph == 5 : ( ph >= 2 && ph <= 4 ));
					g_s.hp1 = ( h->pev->origin - h->DevZoneGoal()).Length() / m;
					ALERT( at_console, "TFHOSTAGETEST %s %s: fight %.1f s: phase=%d (coward 5 = scatter, brave / neutral 2-4 = cover) control=%s %.1f m from its goal\n", SpMp(), name, now - g_s.t0, ph, tf_hostage_control::ControlName( h->ControlNow()), g_s.hp1 );
				}
				if( now - g_s.t0 > 4.0f )
				{
					g_s.n = 2;	// the shooting stops: the Rebel leaves, then the quiet window of the trait (P15ct.8: 3 / 5 / 8 s and no Rebel seen), then the run goes on
					g_s.t0 = now;
					CNpcHostage::ZonePlan *pl = new CNpcHostage::ZonePlan();
					h->DevPlanRoute( h->GetAbsOrigin(), *pl );
					ParkAway( h, *pl, nullptr, false );
					delete pl;
				}
				g_s.at = now + 0.3f;
				return;
			}
			if( g_s.n == 2 )
			{
				if( h->DevZonePhase() == 1 )
				{
					Pass( 3, true );
					if( coward )
					{
						int leaned = 0, nearest = 0, cands = 0;
						h->DevScatterStats( 200, leaned, nearest, cands );
						Pass( 5, cands >= 2 && leaned >= 30 && leaned <= 70 && nearest == leaned );
						ALERT( at_console, "TFHOSTAGETEST %s %s: scatter picks over %d candidates: 200 rolls, %d leaned toward the shooter (about a quarter wanted: 30 to 70), %d of them chose the candidate nearest to his direction\n", SpMp(), name, cands, leaned, nearest );
					}
					ALERT( at_console, "TFHOSTAGETEST %s %s: quiet for %.1f s: the run goes on\n", SpMp(), name, now - g_s.t0 );
					g_s.n = -1;
				}
				else if( now - g_s.t0 > 30.0f )
				{
					Finish( name, false, "the run did not go on 30 s after the fight (phase %d, flags 0x%x)", h->DevZonePhase(), g_s.flags );
					return;
				}
				g_s.at = now + 0.3f;
				return;
			}
		}
		if( now - g_s.t0 > 120.0f )
		{
			Finish( name, false, "not rescued in 120 s (control=%s phase=%d, %.1f m from the goal, flags 0x%x)", tf_hostage_control::ControlName( h->ControlNow()), h->DevZonePhase(), ( h->pev->origin - h->DevZoneGoal()).Length() / m, g_s.flags );
			return;
		}
		g_s.at = now + 0.3f;
		return;
	default:
		break;
	}
}

// ---- P15ct.8: the safe zone-run stages ----
//  saferun-<coward|neutral|brave>   every other player is parked out of sight of the route and the zone. The hostage (forced trait) is put out of sight of every zone at a route of reach + 5 m: it holds (why=far) for 15 s; then at reach - 5 m:
//            it starts a run (the log shows it did not see the zone), is rescued alone and nobody gets a frag.
//  saferun-unsafe [trait]   (neutral): the first 10 s of Live (why=round-start), a Special Force bot in sight within 15 m (why=sf-near), a Rebel bot within 12 m of the zone goal in sight of it (zone / route), the Rebel leaves:
//            the run starts; a Rebel bot appears 8 m away in its sight: cover (brave, neutral) or scatter (coward); it leaves: the run goes on and ends in the rescue.
//  saferun-cower   (coward): a Rebel bot fires 8 m away for 3 s: it flees and cowers; the Rebel is parked: it comes out and runs when 8 s have passed since the last shot and the Rebel was last seen.
void SafeRunThink( void )
{
	using tf_hostage_control::Control;
	using tf_hostage_rules::Trait;
	const float now = gpGlobals->time;
	const float m = tf_hostage_rules::kInchesPerMeter;
	const char *name = g_s.name;
	const bool unsafe = !strcmp( name, "saferun-unsafe" ), cower = !strcmp( name, "saferun-cower" );
	CNpcHostage *h = RawHostage();
	CBasePlayer *rb = g_s.rebel ? (CBasePlayer *)(CBaseEntity *)g_s.rebel : nullptr;
	CBasePlayer *sf = g_s.sf ? (CBasePlayer *)(CBaseEntity *)g_s.sf : nullptr;
	const Trait t = (Trait)g_s.which;
	const float reach = tf_hostage_lost::RunReach( t ), window = tf_hostage_lost::QuietWindow( t );
	const float live = tf_hostage_server::LiveFor();
	auto Pass = [&]( int bit, bool ok ) { if( ok ) g_s.flags |= 1 << bit; else g_s.flags &= ~( 1 << bit ); };
	CNpcHostage::ZonePlan *plan = new CNpcHostage::ZonePlan();
	struct Free { CNpcHostage::ZonePlan *p; ~Free() { delete p; } } freePlan = { plan };
	if( !h )
	{
		// rescued (removed) or dead: only the last step may see that
		if( g_s.step == 90 )
		{
			const bool alone = tf_hostage_server::RescuedCount() == (int)g_s.hp0 + 1;
			Pass( 30, alone );
			const bool noFrag = FragSum() == g_s.hp1;
			Pass( 29, noFrag );
			const int want = (int)g_s.sx.x;
			const int got = g_s.flags & want;
			Finish( name, got == want && alone && noFrag, "flags=0x%x (need 0x%x): %s | rescued alone: %d (rescues %d -> %d), nobody got a frag: %d", g_s.flags & 0xFFFFFF, want, g_s.note, alone ? 1 : 0, (int)g_s.hp0, tf_hostage_server::RescuedCount(), noFrag ? 1 : 0 );
			return;
		}
		Finish( name, false, "the hostage died or is gone before the end (step %d, flags 0x%x)", g_s.step, g_s.flags );
		return;
	}
	auto Running = [&]() { return h->ControlNow() == Control::EscapingAlone && h->DevZoneRunning(); };
	if( !unsafe && !cower )
	{
		// ---- saferun-<trait>: far, then near ----
		switch( g_s.step )
		{
		case 0:	// the hostage is put at reach + 5 m of route
		case 1:
		{
			if( g_s.step == 0 )
			{
				g_s.n = 0;
				g_s.step = 1;
			}
			CBasePlayer *who = rb ? rb : (CBasePlayer *)UTIL_PlayerByIndex( 1 );
			const int r = FindRouteSpot( h, who, reach + 4.0f * m, reach + 30.0f * m, *plan );
			if( r == 0 )
			{
				g_s.at = now + 0.05f;
				return;
			}
			if( r < 0 )
			{
				ALERT( at_console, "TFHOSTAGETEST %s %s: no spot at a route of %.0f m (reach + 5 m) out of sight of a zone on this map: the far check is skipped (--)\n", SpMp(), name, reach / m + 5.0f );
				Pass( 0, true );
				strncat( g_s.note, "far: -- (no such spot) ", sizeof( g_s.note ) - strlen( g_s.note ) - 1 );
				g_s.n = 0;
				g_s.step = 3;
				g_s.at = now + 0.05f;
				return;
			}
			ParkAway( h, *plan, nullptr, true );
			g_s.hp1 = plan->len / m;
			g_s.t0 = now;
			g_s.step = 2;
			g_s.at = now + 0.5f;
			return;
		}
		case 2:	// 15 s: it holds with why=far
			if( h->ControlNow() != Control::Held || h->DevZoneRunning())
			{
				Finish( name, false, "far (route %.1f m, reach %.0f m): it started a run (control=%s)", g_s.hp1, reach / m, tf_hostage_control::ControlName( h->ControlNow()));
				return;
			}
			if( now - g_s.t0 < 15.0f )
			{
				g_s.at = now + 0.5f;
				return;
			}
			Pass( 0, !strcmp( h->DevHoldWhy(), "far" ));
			{
				char b[80];
				snprintf( b, sizeof( b ), "far: route %.1f m > reach %.0f m: no run in 15 s, hold why=%s | ", g_s.hp1, reach / m, h->DevHoldWhy());
				strncat( g_s.note, b, sizeof( g_s.note ) - strlen( g_s.note ) - 1 );
			}
			g_s.n = 0;
			g_s.step = 3;
			g_s.which = (int)t;
			g_s.at = now + 0.05f;
			return;
		case 3:	// at reach - 5 m (after the first 10 s of Live, H109)
		{
			if( live < 10.5f )
			{
				g_s.at = now + 0.5f;
				return;
			}
			CBasePlayer *who = rb ? rb : (CBasePlayer *)UTIL_PlayerByIndex( 1 );
			const int r = FindRouteSpot( h, who, reach - 7.0f * m, reach - 3.0f * m, *plan );
			if( r == 0 )
			{
				g_s.at = now + 0.05f;
				return;
			}
			if( r < 0 )
			{
				Finish( name, false, "no spot at a route of %.0f m (reach - 5 m) out of sight of a zone on this map (flags 0x%x)", reach / m - 5.0f, g_s.flags );
				return;
			}
			ParkAway( h, *plan, nullptr, true );
			g_s.hp0 = (float)tf_hostage_server::RescuedCount();
			g_s.hp1 = FragSum();
			g_s.spot.x = plan->len / m;
			g_s.t0 = now;
			g_s.step = 4;
			g_s.at = now + 0.3f;
			return;
		}
		case 4:	// it starts a run within the window + 2 s, without seeing the zone
			if( Running())
			{
				int zone = -1;
				Vector pt;
				float dist = 0.0f;
				const bool sees = tf_hostage_server::ZoneSeenFrom( h->pev->origin + h->pev->view_ofs, 1e9f, zone, pt, dist );
				const float delay = now - g_s.t0;
				Pass( 1, delay <= window + 2.0f );
				Pass( 2, !sees );
				char b[120];
				snprintf( b, sizeof( b ), "near: route %.1f m: run started after %.1f s (limit %.0f s), sees the zone: %d", g_s.spot.x, delay, window + 2.0f, sees ? 1 : 0 );
				strncat( g_s.note, b, sizeof( g_s.note ) - strlen( g_s.note ) - 1 );
				g_s.sx.x = (float)0x7;
				g_s.step = 90;
				g_s.t0 = now;
				g_s.at = now + 0.3f;
				return;
			}
			if( now - g_s.t0 > window + 10.0f )
			{
				Finish( name, false, "near (route %.1f m, reach %.0f m): no run in %.0f s (control=%s, hold why=%s, flags 0x%x)", g_s.spot.x, reach / m, now - g_s.t0, tf_hostage_control::ControlName( h->ControlNow()), h->DevHoldWhy(), g_s.flags );
				return;
			}
			g_s.at = now + 0.3f;
			return;
		case 90:
			if( now - g_s.t0 > 120.0f )
			{
				Finish( name, false, "not rescued in 120 s (control=%s phase=%d, flags 0x%x)", tf_hostage_control::ControlName( h->ControlNow()), h->DevZonePhase(), g_s.flags );
				return;
			}
			if( g_s.wantRole == 1 && g_s.n < 3 && now - g_s.t0 > 1.0f + 1.2f * g_s.n )
			{
				ShotNow();	// the hostage running alone (evidence)
				g_s.n++;
			}
			g_s.at = now + 0.3f;
			return;
		default:
			break;
		}
		return;
	}
	if( cower )
	{
		// ---- saferun-cower ----
		switch( g_s.step )
		{
		case 0:
		{
			if( live < 10.5f )
			{
				g_s.at = now + 0.5f;
				return;
			}
			CBasePlayer *who = rb ? rb : (CBasePlayer *)UTIL_PlayerByIndex( 1 );
			const int r = FindRouteSpot( h, who, reach - 7.0f * m, reach - 3.0f * m, *plan );
			if( r == 0 )
			{
				g_s.at = now + 0.05f;
				return;
			}
			if( r < 0 )
			{
				Finish( name, false, "no spot at a route of %.0f m out of sight of a zone on this map", reach / m - 5.0f );
				return;
			}
			g_s.hp0 = (float)tf_hostage_server::RescuedCount();
			g_s.hp1 = FragSum();
			// the fight marks come first, so no check slips in before the shots
			tf_hostage_server::NoteShot( h->pev->origin + Vector( 0, 0, 40 ));
			if( !rb || !Place( rb, h, 8.0f * m, 200.0f ))
			{
				Finish( name, false, "no spot for the Rebel bot 8 m from the hostage" );
				return;
			}
			ParkAway( h, *plan, rb, true );
			g_s.t0 = now;
			g_s.spot.x = 0.0f;
			g_s.step = 1;
			g_s.at = now + 0.1f;
			return;
		}
		case 1:	// 3 s of shots; it flees and cowers
			if( now - g_s.t0 < 3.0f )
			{
				tf_hostage_server::NoteShot( rb->pev->origin + rb->pev->view_ofs );
				g_s.spot.x = now;	// the time of the last shot
				g_s.at = now + 0.2f;
				return;
			}
			g_s.step = 2;
			g_s.t0 = now;
			g_s.at = now + 0.2f;
			return;
		case 2:	// cowering
			if( h->Cowering() && h->DevCoverPhase() == 3 )
			{
				Pass( 0, true );
				ParkAway( h, *plan, nullptr, true );
				h->DevPlanRoute( h->GetAbsOrigin(), *plan );
				ParkAway( h, *plan, nullptr, true );	// again, with the route from its hiding place
				g_s.t0 = now;
				g_s.step = 3;
				g_s.at = now + 0.3f;
				return;
			}
			if( now - g_s.t0 > 20.0f )
			{
				Finish( name, false, "it never cowered after the fight (control=%s cowering=%d coverPhase=%d)", tf_hostage_control::ControlName( h->ControlNow()), h->Cowering() ? 1 : 0, h->DevCoverPhase());
				return;
			}
			g_s.at = now + 0.2f;
			return;
		case 3:	// the quiet window: no run before 8 s since the last shot, a run after it
		{
			if( Running())
			{
				const float since = now - g_s.spot.x;
				Pass( 1, since >= window - 0.2f );
				Pass( 2, since <= window + 14.0f );
				char b[140];
				snprintf( b, sizeof( b ), "cowered after the fight, the run began %.1f s after the last shot (quiet window %.0f s: between %.0f and %.0f s), no longer cowering: %d", since, window, window, window + 14.0f, h->Cowering() ? 0 : 1 );
				strncat( g_s.note, b, sizeof( g_s.note ) - strlen( g_s.note ) - 1 );
				Pass( 3, !h->Cowering());
				g_s.sx.x = (float)0xF;
				g_s.step = 90;
				g_s.t0 = now;
				g_s.at = now + 0.3f;
				return;
			}
			if( now - g_s.spot.x > window + 20.0f )
			{
				Finish( name, false, "it did not come out %.0f s after the last shot (control=%s cowering=%d, hold why=%s, flags 0x%x)", now - g_s.spot.x, tf_hostage_control::ControlName( h->ControlNow()), h->Cowering() ? 1 : 0, h->DevHoldWhy(), g_s.flags );
				return;
			}
			g_s.at = now + 0.3f;
			return;
		}
		case 90:
			if( now - g_s.t0 > 120.0f )
			{
				Finish( name, false, "not rescued in 120 s (control=%s phase=%d, flags 0x%x)", tf_hostage_control::ControlName( h->ControlNow()), h->DevZonePhase(), g_s.flags );
				return;
			}
			g_s.at = now + 0.3f;
			return;
		default:
			break;
		}
		return;
	}
	// ---- saferun-unsafe ----
	switch( g_s.step )
	{
	case 0:	// the hostage at reach - 5 m, in the first seconds of Live
	{
		CBasePlayer *who = rb ? rb : (CBasePlayer *)UTIL_PlayerByIndex( 1 );
		const int r = FindRouteSpot( h, who, reach - 7.0f * m, reach - 3.0f * m, *plan );
		if( r == 0 )
		{
			g_s.at = now + 0.05f;
			return;
		}
		if( r < 0 )
		{
			Finish( name, false, "no spot at a route of %.0f m out of sight of a zone on this map", reach / m - 5.0f );
			return;
		}
		ParkAway( h, *plan, nullptr, true );
		g_s.hp0 = (float)tf_hostage_server::RescuedCount();
		g_s.hp1 = FragSum();
		g_s.spot = plan->goal;
		g_s.sx.x = (float)0x3F;
		g_s.step = 1;
		g_s.at = now + 0.3f;
		return;
	}
	case 1:	// part 4 (H109): no run before 10 s of Live
		if( live >= 4.0f && !g_s.voices0 )
		{
			g_s.voices0 = 1;
			Pass( 0, !h->DevZoneRunning() && !strcmp( h->DevHoldWhy(), "round-start" ));
			ALERT( at_console, "TFHOSTAGETEST %s %s: %.1f s into Live: running=%d hold why=%s\n", SpMp(), name, live, h->DevZoneRunning() ? 1 : 0, h->DevHoldWhy());
			strncat( g_s.note, "round-start: no run in the first 10 s, hold why=round-start | ", sizeof( g_s.note ) - strlen( g_s.note ) - 1 );
		}
		if( h->DevZoneRunning() && live < 10.0f )
		{
			Finish( name, false, "it started a run %.1f s into Live (H109)", live );
			return;
		}
		if( live >= 9.2f )
		{
			// part 3: a Special Force bot 10 m away in its sight
			if( !sf || !Place( sf, h, 10.0f * m, 40.0f ))
			{
				Finish( name, false, "no Special Force bot or no spot for it 10 m from the hostage" );
				return;
			}
			g_s.t0 = now;
			g_s.step = 2;
		}
		g_s.at = now + 0.3f;
		return;
	case 2:	// 9 s with the Special Force bot beside it: no run, hold why=sf-near
		if( h->DevZoneRunning() )
		{
			Finish( name, false, "it started a run with a Special Force bot 10 m away in its sight (flags 0x%x)", g_s.flags );
			return;
		}
		if( now - g_s.t0 > 9.0f )
		{
			Pass( 1, !strcmp( h->DevHoldWhy(), "sf-near" ));
			strncat( g_s.note, "sf-near: a Special Force bot in sight at 10 m: no run in 9 s, hold why=sf-near | ", sizeof( g_s.note ) - strlen( g_s.note ) - 1 );
			g_s.step = 3;
			g_s.at = now + 0.1f;
			return;
		}
		g_s.at = now + 0.3f;
		return;
	case 3:	// part 1: the Special Force bot leaves; a Rebel bot within 12 m of the zone goal, in sight of it
	{
		h->DevPlanRoute( h->GetAbsOrigin(), *plan );
		ParkAway( h, *plan, rb, true );
		if( !rb )
		{
			Finish( name, false, "no Rebel bot" );
			return;
		}
		const Vector goal = plan->goal;
		bool placed = false;
		for( int pass = 0; pass < 2 && !placed; pass++ )
			for( int a = 0; a < 360 && !placed; a += 15 )
			{
				const float r = ( a + 7 ) / kRad2Deg;
				Vector o;
				if( !FloorSpot( goal + Vector( cosf( r ), sinf( r ), 0.0f ) * ( 11.0f * m ), rb, o ))
					continue;
				TraceResult tr;
				UTIL_TraceLine( o + rb->pev->view_ofs, goal + Vector( 0, 0, 36 ), ignore_monsters, ignore_glass, nullptr, &tr );
				if( tr.flFraction < 1.0f )
					continue;
				if( pass == 0 )
				{
					bool clear = true;
					for( int k = 0; k < plan->n && clear; k++ )
						clear = ( plan->pts[k] - o ).Length() > 10.3f * m;
					if( !clear )
						continue;
				}
				PutPlayer( rb, o, goal );
				placed = true;
			}
		if( !placed )
		{
			Finish( name, false, "no spot 11 m from the zone goal in sight of it for the Rebel bot" );
			return;
		}
		h->DevHoldClear();
		g_s.t0 = now;
		g_s.step = 4;
		g_s.at = now + 0.3f;
		return;
	}
	case 4:	// 12 s: no run while a Rebel holds the zone
		if( h->DevZoneRunning() )
		{
			Finish( name, false, "it started a run with a Rebel bot 11 m from the zone goal in sight of it (flags 0x%x)", g_s.flags );
			return;
		}
		if( now - g_s.t0 > 12.0f )
		{
			const char *why = h->DevHoldWhy();
			Pass( 2, !strcmp( why, "zone" ) || !strcmp( why, "route" ) || !strcmp( why, "rebel-seen" ) || !strcmp( why, "rebel-near" ));
			char b[120];
			snprintf( b, sizeof( b ), "zone: a Rebel bot 11 m from the zone goal: no run in 12 s, hold why=%s | ", why );
			strncat( g_s.note, b, sizeof( g_s.note ) - strlen( g_s.note ) - 1 );
			h->DevPlanRoute( h->GetAbsOrigin(), *plan );
			ParkAway( h, *plan, nullptr, true );
			g_s.t0 = now;
			g_s.step = 5;
			g_s.at = now + 0.3f;
			return;
		}
		g_s.at = now + 0.3f;
		return;
	case 5:	// the Rebel is away: the run starts within the window + 2 s
		if( Running())
		{
			const float delay = now - g_s.t0;
			Pass( 3, delay <= window + 2.0f );
			char b[100];
			snprintf( b, sizeof( b ), "the Rebel moved away: the run started after %.1f s (limit %.0f s) | ", delay, window + 2.0f );
			strncat( g_s.note, b, sizeof( g_s.note ) - strlen( g_s.note ) - 1 );
			g_s.t0 = now;
			g_s.step = 6;
			g_s.at = now + 1.2f;
			return;
		}
		if( now - g_s.t0 > window + 8.0f )
		{
			Finish( name, false, "the Rebel moved away but there was no run in %.0f s (control=%s, hold why=%s, flags 0x%x)", now - g_s.t0, tf_hostage_control::ControlName( h->ControlNow()), h->DevHoldWhy(), g_s.flags );
			return;
		}
		g_s.at = now + 0.3f;
		return;
	case 6:	// part 2: a Rebel bot appears 8 m away in its sight while it runs
		if( !Running() || h->DevZonePhase() != 1 )
		{
			Finish( name, false, "the run was over before the Rebel appeared (control=%s phase=%d, flags 0x%x)", tf_hostage_control::ControlName( h->ControlNow()), h->DevZonePhase(), g_s.flags );
			return;
		}
		if( g_s.wantRole == 1 && g_s.n == 0 )
		{
			ShotNow();	// the hostage running alone
			g_s.n = 1;
			g_s.at = now + 0.5f;
			return;
		}
		g_s.n = 0;
		if( !Place( rb, h, 8.0f * m, 100.0f ))
		{
			Finish( name, false, "no spot for the Rebel bot 8 m from the running hostage" );
			return;
		}
		g_s.t0 = now;
		g_s.step = 7;
		g_s.at = now + ( g_s.wantRole == 1 ? 1.6f : 2.5f );
		return;
	case 7:
	{
		if( g_s.wantRole == 1 && g_s.n == 0 )
		{
			ShotNow();	// the hostage in cover (or scattering) with the Rebel in sight
			g_s.n = 1;
			g_s.at = now + 0.9f;
			return;
		}
		const int ph = h->DevZonePhase();
		const bool coward = t == Trait::Coward;
		Pass( 4, coward ? ( ph == 5 || ph == 4 ) : ( ph >= 2 && ph <= 4 ));	// a coward scatters (5) and, the Rebel gone from the fight, waits where it ended (4)
		char b[120];
		snprintf( b, sizeof( b ), "a Rebel in sight 8 m away on the way: phase %d (%s) | ", ph, coward ? "5 = scatter, 4 = waiting after the scatter" : "2-4 = cover" );
		strncat( g_s.note, b, sizeof( g_s.note ) - strlen( g_s.note ) - 1 );
		h->DevPlanRoute( h->GetAbsOrigin(), *plan );
		ParkAway( h, *plan, nullptr, true );
		g_s.t0 = now;
		g_s.step = 8;
		g_s.at = now + 0.5f;
		return;
	}
	case 8:	// the Rebel left: the run goes on after the window
		if( h->DevZonePhase() == 1 )
		{
			Pass( 5, true );
			char b[100];
			snprintf( b, sizeof( b ), "the run went on %.1f s after the Rebel left | ", now - g_s.t0 );
			strncat( g_s.note, b, sizeof( g_s.note ) - strlen( g_s.note ) - 1 );
			g_s.t0 = now;
			g_s.step = 90;
			g_s.at = now + 0.3f;
			return;
		}
		if( now - g_s.t0 > window + 25.0f )
		{
			Finish( name, false, "the run did not go on %.0f s after the Rebel left (phase %d, control=%s, flags 0x%x)", now - g_s.t0, h->DevZonePhase(), tf_hostage_control::ControlName( h->ControlNow()), g_s.flags );
			return;
		}
		g_s.at = now + 0.3f;
		return;
	case 90:
		if( now - g_s.t0 > 120.0f )
		{
			Finish( name, false, "not rescued in 120 s (control=%s phase=%d, flags 0x%x)", tf_hostage_control::ControlName( h->ControlNow()), h->DevZonePhase(), g_s.flags );
			return;
		}
		g_s.at = now + 0.3f;
		return;
	default:
		break;
	}
}

// ---- P15cq.5: the lost stages ----
//  lost-<coward|neutral|brave>   a Special Force bot (knife) leads the hostage (forced trait) and is killed: it is Lost. Every other Rebel bot is parked 40 m away.
//            coward: up to 3 random runs of 8 to 20 m (TFHOSTAGE lost run lines), then it cowers; a Rebel in sight 12 m away changes nothing, one at 4.5 m sends it home (home why=near), Held at its spot.
//            neutral: cover within 15 m of the death spot, a Rebel in sight 12 m away: stays; at 8 m: home (why=seen).   brave: cover, a second Special Force bot calls it (follow) and dies (Lost again, a second cover);
//            a Rebel (knife) at 3 m in sight: stays; with a pistol aimed at it: home (why=aim).   One TFHOSTAGETEST line per run with the checks.
void LostThink( CNpcHostage *h, CBasePlayer *sf, CBasePlayer *rb )
{
	using tf_hostage_control::Control;
	using tf_hostage_rules::Trait;
	const float now = gpGlobals->time;
	const float m = tf_hostage_rules::kInchesPerMeter;
	const char *name = g_s.name;
	const Trait t = h->TraitOf();
	CBasePlayer *sf2 = g_s.sf2 ? (CBasePlayer *)(CBaseEntity *)g_s.sf2 : nullptr;
	auto Pass = [&]( int bit, bool ok ) { if( ok ) g_s.flags |= 1 << bit; else g_s.flags &= ~( 1 << bit ); };
	auto Kill = [&]( CBasePlayer *p ) { p->pev->flags &= ~FL_GODMODE; p->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 1000.0f, DMG_BULLET ); };
	if( !sf || !rb )
	{
		Finish( name, false, "a Rebel bot or the Special Force bot is gone" );
		return;
	}
	const Vector hold = h->HoldSpot();
	switch( g_s.step )
	{
	case 0:	// the Special Force bot calls it (roll forced to 0)
		h->Call( sf, true );
		Pass( 0, h->Following() && h->ControlNow() == Control::LedBySf && h->Leader() == sf );
		g_s.step = 1;
		g_s.at = now + 1.0f;
		return;
	case 1:	// the leader dies
		Kill( sf );
		g_s.step = 2;
		g_s.at = now + 0.5f;
		return;
	case 2:
		Pass( 1, !sf->IsAlive() && h->ControlNow() == Control::Lost && !h->Following());
		Pass( 2, h->DevLostActive());
		g_s.t0 = now;
		g_s.step = 3;
		g_s.at = now + 0.3f;
		return;
	case 3:	// the plan of the trait runs
		if( t == Trait::Coward )
		{
			if( h->DevLostRuns() >= 3 && h->Cowering())
			{
				Pass( 3, true );
				g_s.hp0 = (float)h->DevLostRuns();
				g_s.step = 4;
				g_s.at = now + ( g_s.which ? 12.0f : 0.5f );	// "hold": the evidence run keeps the scene 12 s for the screenshots
			}
			else if( now - g_s.t0 > 90.0f )
				Finish( name, false, "the coward did not finish its runs in 90 s: runs=%d cowering=%d control=%s", h->DevLostRuns(), h->Cowering() ? 1 : 0, ControlName( h ));
			return;
		}
		if( h->DevCoverPhase() == 3 && h->DevLostActive())
		{
			g_s.hp0 = ( h->GetAbsOrigin() - h->DevDeathSpot()).Length() / m;
			Pass( 3, h->DevLostCoverFound() && h->CoverGoal() != g_vecZero && ( h->CoverGoal() - h->DevDeathSpot()).Length() <= tf_hostage_lost::kLostCoverRadius + 1.0f );
			g_s.step = ( t == Trait::Brave && sf2 && sf2->IsAlive()) ? 10 : 4;
			g_s.at = now + ( g_s.which ? 12.0f : 0.5f );
		}
		else if( now - g_s.t0 > 60.0f )
			Finish( name, false, "no cover reached in 60 s: phase=%d found=%d control=%s", h->DevCoverPhase(), h->DevLostCoverFound() ? 1 : 0, ControlName( h ));
		return;
	case 10:	// brave: a second Special Force member calls it again (H72), then dies: Lost again
		if( !PlaceClear( sf2, h, 5.0f * m, 140.0f ))
		{
			Finish( name, false, "no spot for the second Special Force bot" );
			return;
		}
		g_s.n = 1;
		h->Call( sf2, true );
		Pass( 7, h->Following() && h->ControlNow() == Control::LedBySf && h->Leader() == sf2 && !strcmp( h->DevLastCall(), "follow" ));
		g_s.step = 11;
		g_s.at = now + 1.0f;
		return;
	case 11:
		Kill( sf2 );
		g_s.step = 12;
		g_s.at = now + 0.5f;
		return;
	case 12:
		Pass( 8, !sf2->IsAlive() && h->ControlNow() == Control::Lost && !h->Following());
		g_s.t0 = now;
		g_s.step = 13;
		g_s.at = now + 0.3f;
		return;
	case 13:
		if( h->DevCoverPhase() == 3 && h->DevLostActive())
		{
			g_s.step = 4;
			g_s.at = now + 0.5f;
		}
		else if( now - g_s.t0 > 60.0f )
			Finish( name, false, "no second cover in 60 s: phase=%d control=%s", h->DevCoverPhase(), ControlName( h ));
		return;
	case 4:	// a Rebel that must not send it home
		ALERT( at_console, "TFHOSTAGE lost-test ent=%d trait=%s pose=%s at=(%.0f %.0f %.0f) death=(%.0f %.0f %.0f)\n", h->entindex(), tf_hostage_rules::TraitName( t ), tf_hostage_rules::SeqRoleName( (tf_hostage_rules::Seq)h->DevCurrentRole()),
			h->pev->origin.x, h->pev->origin.y, h->pev->origin.z, h->DevDeathSpot().x, h->DevDeathSpot().y, h->DevDeathSpot().z );
		Hold( rb, "knife" );
		{
			// brave: 3 m in sight, not aiming. coward and neutral: a clear line to the hostage from farther than 10 m (a cover spot is often in a small room: 12, 14, 17, 22 m are tried)
			bool placed = false;
			const float tryDist[4] = { t == Trait::Brave ? 3.0f : 12.0f, 14.0f, 17.0f, 22.0f };
			for( int k = 0; k < ( t == Trait::Brave ? 1 : 4 ) && !placed; k++ )
				placed = Place( rb, h, tryDist[k] * m, 20.0f );
			for( int k = 0; k < 72 && !placed && t != Trait::Brave; k++ )
			{
				// no clear line at 12 to 22 m (a cover spot in a small room): a floor spot 12 m away behind the walls, which it does not see: it stays as well
				const float r = ( 20.0f + k * 5.0f ) / kRad2Deg;
				Vector o;
				if( FloorSpot( h->pev->origin + Vector( cosf( r ), sinf( r ), 0 ) * ( 12.0f * m ), rb, o ))
				{
					PutPlayer( rb, o, h->pev->origin );
					placed = true;
				}
			}
			if( !placed )
			{
				Finish( name, false, "no spot for the Rebel bot (%s)", t == Trait::Brave ? "3 m" : "12 m" );
				return;
			}
		}
		g_s.step = 5;
		g_s.at = now + 1.5f;
		return;
	case 5:	// it stayed; now the Rebel that does
		Pass( 4, h->ControlNow() == Control::Lost );
		if( t == Trait::Brave )
		{
			Hold( rb, "hk-usp" );
			if( !Place( rb, h, 3.0f * m, 20.0f ))
			{
				Finish( name, false, "no clear spot for the aiming Rebel bot" );
				return;
			}
		}
		else if( !Place( rb, h, ( t == Trait::Coward ? 4.5f : 8.0f ) * m, 20.0f ))
		{
			Finish( name, false, "no clear spot for the near Rebel bot" );
			return;
		}
		g_s.step = 6;
		g_s.at = now + 1.2f;
		return;
	case 6:
		Pass( 5, h->ControlNow() == Control::GoingHome );
		g_s.t0 = now;
		g_s.step = 7;
		g_s.at = now + 0.3f;
		return;
	case 7:	// it walks home and is Held at its spot
		if( h->ControlNow() == Control::Held && ( h->GetAbsOrigin() - hold ).Length2D() <= tf_hostage_control::kHomeRadius )
		{
			Pass( 6, true );
			Finish( name, ( g_s.flags & 0x7F ) == 0x7F && ( g_s.n == 0 || ( g_s.flags & 0x180 ) == 0x180 ),
				"checks=0x%x: led, lost, plan started, %s, stays for the far or unaimed Rebel, home for the near / seen / aiming one, Held at its spot (%.1f m from it)%s", g_s.flags,
				t == Trait::Coward ? "3 runs then cower" : "cover within 15 m of the death spot", ( h->GetAbsOrigin() - hold ).Length2D() / m, t == Trait::Brave && sf2 ? ", re-called and lost again" : "" );
		}
		else if( now - g_s.t0 > 120.0f )
			Finish( name, false, "it did not reach its hold spot in 120 s: control=%s %.1f m away", ControlName( h ), ( h->GetAbsOrigin() - hold ).Length2D() / m );
		return;
	default:
		Finish( name, false, "bad step" );
		return;
	}
}

void Cmd_Links_f( void )
{
	if( !tf_nav_world::Loaded())
	{
		ALERT( at_console, "TFHOSTAGE links: no navigation loaded\n" );
		return;
	}
	PrintInventory( "links" );
}
}

namespace
{
// ---- P15cq.1: the weapon rules of a hostage round ----
const char *const kWeaponNames[6] = { "weapon_ak47", "weapon_m61", "weapon_flashbang", "weapon_awp", "weapon_mp5navy", "weapon_hkusp" };
// expected verdicts for Rebel / Special Force: loadout banned, pick-up banned
const bool kRebelLoadoutBan[6] = { true, false, true, true, false, false };
const bool kSfBan[6] = { false, true, false, false, false, false };

struct BotPickup { EHANDLE rb, sf; Vector start; int awp = 0, m4 = 0; EHANDLE awpEnt, m4Ent; bool enemy = false; float began = 0.0f; } g_bp;

bool Carries( CBasePlayer *p, int weaponId )
{
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = p->m_rgpPlayerItems[t]; it; it = it->m_pNext )
			if( it->iWeaponID() == weaponId )
				return true;
	return false;
}

// weapons: the verdicts of the active mode for one Rebel and one Special Force player
bool RunWeapons( const char *what )
{
	if( !strcmp( what, "weapons-check" ))
	{
		int bad = 0, players = 0;
		char list[200] = "";
		for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !p || !p->IsPlayer() || !p->IsAlive())
				continue;
			players++;
			for( int t = 0; t < MAX_ITEM_TYPES; t++ )
				for( CBasePlayerItem *it = p->m_rgpPlayerItems[t]; it; it = it->m_pNext )
					if( tf_vip_server::Banned( p, it->iWeaponID()))
					{
						bad++;
						char one[48];
						snprintf( one, sizeof( one ), " p%d:%s", i, STRING( it->pev->classname ));
						strncat( list, one, sizeof( list ) - strlen( list ) - 1 );
					}
		}
		Line( what, players > 0 && bad == 0, "players=%d carried-but-banned=%d%s", players, bad, list );
		return true;
	}
	if( !strcmp( what, "weapons-give" ))
	{
		// weapons-give <client#> <classname>: the primaries of the player are removed, then the weapon is given (the kit of the round does not hold it: the next round must not either)
		CBasePlayer *p = CMD_ARGC() > 3 ? (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 2 ))) : nullptr;
		if( !p || !p->IsPlayer() || !p->IsAlive())
		{
			Line( what, false, "usage: tf_test_hostage weapons-give <client#> <classname>" );
			return true;
		}
		for( int t = 0; t < MAX_ITEM_TYPES; t++ )
			for( CBasePlayerItem *it = p->m_rgpPlayerItems[t], *next; it; it = next )
			{
				next = it->m_pNext;
				const int wid = it->iWeaponID();
				if( it->TF_IsBomb() || wid <= 0 || wid >= MAX_WEAPONS || CBaseWeaponContext::ItemInfoArray[wid].iSlot != 0 )
					continue;
				if( p->m_pActiveItem == it && g_pGameRules )
					g_pGameRules->GetNextBestWeapon( p, it );
				p->RemovePlayerItem( it );
				it->Kill();
			}
		p->GiveNamedItem( CMD_ARGV( 3 ));
		const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindByClassname( CMD_ARGV( 3 ));
		Line( what, we && Carries( p, we->weaponId ), "player=%d now carries %s", atoi( CMD_ARGV( 2 )), CMD_ARGV( 3 ));
		return true;
	}
	if( strcmp( what, "weapons" ))
		return false;
	if( !g_pGameRules || !g_pGameRules->Mode() || g_pGameRules->Mode()->Kind() != tf_game_mode::Mode::HostageRescue )
	{
		Line( what, false, "needs a hostage rescue round" );
		return true;
	}
	CBasePlayer *rb = BotOfTeam( tf_teams::Team::Rebel ), *sf = BotOfTeam( tf_teams::Team::SpecialForce );
	if( !rb || !sf )
	{
		Line( what, false, "needs a living Rebel bot and a Special Force bot" );
		return true;
	}
	const bool ghost = tf_ghost_server::IsGhostTeam( rb );
	int wrong = 0;
	for( int pass = 0; pass < 2; pass++ )
	{
		CBasePlayer *p = pass == 0 ? rb : sf;
		for( int w = 0; w < 6; w++ )
		{
			const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindByClassname( kWeaponNames[w] );
			if( !we )
			{
				wrong++;
				continue;
			}
			const bool loadoutBan = tf_vip_server::Banned( p, we->weaponId );
			const bool pickupBan = tf_vip_server::PickupBanned( p, we->weaponId );
			const bool refused = tf_vip_server::RefusesBanned( p, we->weaponId, kWeaponNames[w] );		// the real pick-up guard of CanHavePlayerItem (logs the refusal)
			const bool wantLoadout = pass == 0 ? kRebelLoadoutBan[w] : kSfBan[w];
			const bool wantPickup = pass == 0 ? false : kSfBan[w];
			const bool ok = ghost && pass == 0 ? true : ( loadoutBan == wantLoadout && pickupBan == wantPickup && refused == pickupBan );
			if( !ok )
				wrong++;
			ALERT( at_console, "TFHOSTAGETEST weapons detail team=%s weapon=%s loadout-banned=%d pickup-banned=%d refused=%d%s\n", pass == 0 ? "rebel" : "special-force", kWeaponNames[w], loadoutBan, pickupBan, refused, ok ? "" : " WRONG" );
		}
	}
	Line( what, wrong == 0, "%s wrong=%d", ghost ? "ghost match (the Rebel side follows the Ghost rule, not asserted)" : "default rules", wrong );
	return true;
}

CBasePlayer *BpPlayer( EHANDLE &h ) { return h ? (CBasePlayer *)(CBaseEntity *)h : nullptr; }

// botpickup [enemy]
bool StartBotPickup( bool enemy )
{
	if( !g_pGameRules || !g_pGameRules->Mode() || g_pGameRules->Mode()->Kind() != tf_game_mode::Mode::HostageRescue )
	{
		Line( "botpickup", false, "needs a hostage rescue round" );
		return true;
	}
	Prepare();
	CBasePlayer *rb = BotOfTeam( tf_teams::Team::Rebel ), *sf = BotOfTeam( tf_teams::Team::SpecialForce );
	CTfBot *b = rb ? tf_bot_manager::Find( rb->entindex()) : nullptr;
	if( !rb || !b || ( enemy && !sf ))
	{
		Line( "botpickup", false, "needs a living Rebel bot%s", enemy ? " and a Special Force bot" : "" );
		return true;
	}
	// the primary becomes the MP5 (rank SMG)
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = rb->m_rgpPlayerItems[t], *next; it; it = next )
		{
			next = it->m_pNext;
			const int wid = it->iWeaponID();
			if( it->TF_IsBomb() || wid <= 0 || wid >= MAX_WEAPONS || CBaseWeaponContext::ItemInfoArray[wid].iSlot != 0 )
				continue;
			if( rb->m_pActiveItem == it && g_pGameRules )
				g_pGameRules->GetNextBestWeapon( rb, it );
			rb->RemovePlayerItem( it );
			it->Kill();
		}
	rb->GiveNamedItem( "weapon_mp5navy" );
	float yaw = rb->pev->v_angle.y;
	static const float offsets[] = { 0.0f, 20.0f, -20.0f, 35.0f, -35.0f };		// inside the bot's field of view (tf_bot_fov 100)
	bool placed = false;
	CBaseEntity *awp = nullptr, *m4 = nullptr;
	// the bot's own spot first, then every spawn point of the map: the first spot with a clear line to two places 8 m and 12 m away
	CBaseEntity *spawn = nullptr;
	for( int attempt = 0; attempt < 64 && !placed; attempt++ )
	{
		if( attempt > 0 )
		{
			spawn = UTIL_FindEntityByClassname( spawn, "info_player_deathmatch" );
			if( !spawn )
				break;
			UTIL_SetOrigin( rb, spawn->pev->origin + Vector( 0, 0, 1 ));
			yaw = spawn->pev->angles.y;
			rb->pev->v_angle.y = yaw;
			rb->pev->angles.y = yaw;
			rb->pev->velocity = g_vecZero;
			b->SetView( yaw );
		}
		for( int i = 0; i < 5 && !placed; i++ )
			for( int j = 0; j < 5 && !placed; j++ )
			{
				if( i == j )
					continue;
				const Vector eye = rb->pev->origin + rb->pev->view_ofs;
				Vector a, c;
				UTIL_MakeVectors( Vector( 0, yaw + offsets[i], 0 ));
				a = Vector( rb->pev->origin.x + gpGlobals->v_forward.x * 315.0f, rb->pev->origin.y + gpGlobals->v_forward.y * 315.0f, rb->pev->absmin.z + 6.0f );		// 8 m
				UTIL_MakeVectors( Vector( 0, yaw + offsets[j], 0 ));
				c = Vector( rb->pev->origin.x + gpGlobals->v_forward.x * 472.0f, rb->pev->origin.y + gpGlobals->v_forward.y * 472.0f, rb->pev->absmin.z + 6.0f );		// 12 m
				TraceResult ta, tc, fa, fc;
				UTIL_TraceLine( eye, a + Vector( 0, 0, 20 ), ignore_monsters, rb->edict(), &ta );
				UTIL_TraceLine( eye, c + Vector( 0, 0, 20 ), ignore_monsters, rb->edict(), &tc );
				UTIL_TraceLine( a + Vector( 0, 0, 20 ), a - Vector( 0, 0, 20 ), ignore_monsters, rb->edict(), &fa );		// floor under each spot
				UTIL_TraceLine( c + Vector( 0, 0, 20 ), c - Vector( 0, 0, 20 ), ignore_monsters, rb->edict(), &fc );
				if( ta.flFraction < 1.0f || tc.flFraction < 1.0f || fa.flFraction >= 1.0f || fc.flFraction >= 1.0f )
					continue;
				awp = CBaseEntity::Create( "weapon_awp", a, Vector( 0, yaw, 0 ), nullptr );
				m4 = CBaseEntity::Create( "weapon_m4a1", c, Vector( 0, yaw, 0 ), nullptr );
				placed = awp && m4;
			}
	}
	if( !placed )
	{
		Line( "botpickup", false, "no spot with a clear line to two places 8 m and 12 m away on this map (bot %d)", rb->entindex());
		return true;
	}
	if( enemy )
	{
		// a Special Force bot (paused, god mode) 14 m ahead in view: the Rebel bot sees an enemy and must not leave for the weapon
		UTIL_MakeVectors( Vector( 0, yaw, 0 ));
		const Vector at = rb->pev->origin + gpGlobals->v_forward * 550.0f;
		PutPlayer( sf, at, rb->pev->origin );
	}
	Begin( "botpickup", 0.3f );
	g_bp = BotPickup();
	g_bp.rb = rb;
	g_bp.sf = sf;
	g_bp.start = rb->pev->origin;
	g_bp.awpEnt = awp;
	g_bp.m4Ent = m4;
	g_bp.enemy = enemy;
	g_bp.began = gpGlobals->time;
	b->SetPaused( false );
	b->SetStand( false );
	Line( "botpickup", true, "started: Rebel bot %d has an MP5, an AWP lies 8 m and an M4A1 12 m ahead%s (the result line follows)", rb->entindex(), enemy ? ", an enemy stands 14 m ahead" : "" );
	return true;
}

void BotPickupThink( void )
{
	CBasePlayer *rb = BpPlayer( g_bp.rb );
	if( !rb || !rb->IsAlive())
	{
		Finish( "botpickup", false, "the bot is gone" );
		return;
	}
	const int m4a1 = tf_weapon_registry::FindByClassname( "weapon_m4a1" )->weaponId, awp = tf_weapon_registry::FindByClassname( "weapon_awp" )->weaponId;
	const float dt = gpGlobals->time - g_bp.began, away = ( rb->pev->origin - g_bp.start ).Length();
	const bool gotM4 = Carries( rb, m4a1 ), gotAwp = Carries( rb, awp );
	if( !g_bp.enemy )
	{
		if( gotM4 || dt > 25.0f )
		{
			Finish( "botpickup", gotM4 && !gotAwp, "m4a1=%d awp=%d after %.1f s, now %.0f u from where it started (it walks back to its post)", gotM4, gotAwp, dt, away );
			return;
		}
	}
	else if( dt > 8.0f )
	{
		Finish( "botpickup", !gotM4 && !gotAwp && away < 120.0f, "with an enemy in sight: m4a1=%d awp=%d, moved %.0f u in %.1f s", gotM4, gotAwp, away, dt );
		return;
	}
	g_s.at = gpGlobals->time + 0.5f;
}
}

namespace
{
// ---- P15ct.7: the strict follow stages (strict-follow, strict-fight, strict-takeover, strict-handover, strict-stuck, strict-jump) ----
constexpr int kStMax = 4;
struct StrictRun
{
	int kind = 0;				// 0 follow, 1 fight, 2 takeover, 3 handover, 4 stuck, 5 jump
	int pace = 0;				// 0 walk, 1 run, 2 crouch, 3 mixed
	int n = 1, phase = 0;
	EHANDLE hs[kStMax];
	EHANDLE a, b, body;
	int route[1024] = {};
	int routeN = 0, idx = 0;
	bool hasFinal = false;
	Vector final;
	float routeLen = 0.0f, travelled = 0.0f;
	float t0 = 0.0f, tPhase = 0.0f, stopUntil = 0.0f, nextStopAt[2] = {};
	int stopsDone = 0;
	bool stopped[2] = {};
	float stopTime[2] = {};
	bool stopChecked[2] = {};
	bool stopOk[2] = {};
	// the snapshot of each follower (it is removed when rescued)
	tf_hostage_follow::LagStats lag[kStMax];
	float standMax[kStMax] = {}, modeT[kStMax][4] = {}, lagNow[kStMax] = {};
	int stalls[kStMax] = {}, rec[kStMax][4] = {};
	bool gone[kStMax] = {};
	int orderViol = 0, crouched = 0, notFollowing = 0, paused = 0, cowered = 0, fightSeen = 0, graphThenTrail = 0;
	float bodyAt = 0.0f, stallSeen = 0.0f;
	Vector fightEye, spot, hostPos0;
	int flags = 0, fightK = 0, bodyK = 0;
	float routeDoneAt = 0.0f, leaderMovedAt = 0.0f, nextPush = 0.0f;
	int pushes = 0;
	int leaderSnaps = 0;
	float fightP95[2] = {}, fightMax[2] = {}, fightStand[2] = {};
	Vector lastLeaderPos;
	char note[200] = {};
	float standMaxAll = 0.0f;
	bool mapDoorsOpened = false;
} g_st;

const char *StrictPaceName( int p ) { return p == 0 ? "walk" : ( p == 1 ? "run" : ( p == 2 ? "crouch" : "mixed" )); }

CNpcHostage *StHostage( int i )
{
	CNpcHostage *h = i >= 0 && i < kStMax && g_st.hs[i] ? dynamic_cast<CNpcHostage *>( (CBaseEntity *)g_st.hs[i] ) : nullptr;
	return h && h->pev->deadflag == DEAD_NO && !( h->pev->flags & FL_KILLME ) && !h->Rescued() ? h : nullptr;
}

void OpenDoorsForLeader( CBasePlayer *sf )
{
	// as the lead stage: a door that opens when a player walks into it is opened and kept open (the leader of a real round has opened it for the hostages behind him)
	for( const char *cls : { "func_door", "func_door_rotating" } )
		for( CBaseEntity *d = nullptr; ( d = UTIL_FindEntityByClassname( d, cls )) != nullptr; )
			if( tf_navmesh_world::WalkThroughDoor( d->edict()))
			{
				d->pev->spawnflags |= 32;		// SF_DOOR_NO_AUTO_RETURN
				d->Use( sf, sf, USE_ON, 1.0f );
			}
}

// the route of the hostage's own search from h to a rescue spot (the stages deep, inside, approach, inside-any, as the bot and the lead stage do): st.route, st.routeN, st.final
bool StrictRoute( CNpcHostage *h, StrictRun &st, bool allowLeaps )
{
	st.routeN = 0;
	st.hasFinal = false;
	if( !tf_nav_world::Loaded())
		return false;
	const int from = tf_nav_world::NearestReachableNode( h->FeetPos(), tf_hostage_rules::kAbilityHostage, h->edict());
	static unsigned char goalFlags[tf_nav::kMaxNodes];
	static int goalZone[tf_nav::kMaxNodes];
	for( int stage = 0; stage < tf_hostage_server::kStageCount && from >= 0 && st.routeN == 0; stage++ )
	{
		if( tf_hostage_server::MarkZoneGoals( goalFlags, goalZone, tf_nav::kMaxNodes, stage < tf_hostage_server::kStageInsideAny ? from : -1, stage, gpGlobals->time ) <= 0 )
			continue;
		tf_nav::Path *p = new tf_nav::Path();
		tf_nav_world::ResetSearchBudget();
		// the plain walking route first (a person leads along stairs and corridors, not off every ledge): jumps and drops only when the map has no other way, or for strict-jump
		bool found = false;
		if( !allowLeaps )
			found = tf_nav_world::FindPathToAny( from, goalFlags, tf_hostage_rules::kAbilityHostage & ~( tf_nav::kAbilityDrop | tf_nav::kAbilityJump ), nullptr, gpGlobals->time, *p, h->DevLinkCost()) == tf_nav::SearchResult::Found && p->count > 1;
		if( !found )
			found = tf_nav_world::FindPathToAny( from, goalFlags, tf_hostage_rules::kAbilityHostage, nullptr, gpGlobals->time, *p, h->DevLinkCost()) == tf_nav::SearchResult::Found && p->count > 1;
		if( found )
		{
			for( int i = 0; i < p->count && i < 1024; i++ )
				st.route[st.routeN++] = p->nodes[i];
			const int node = p->nodes[p->count - 1];
			if( stage == tf_hostage_server::kStageApproach && goalZone[node] >= 0 )
			{
				Vector zp;
				if( tf_hostage_server::ZonePoint( goalZone[node], zp ))
				{
					const Vector fl = tf_nav_world::ToVector( tf_nav_world::Graph().At( node ).floor );
					const float mid[3] = { zp.x, zp.y, zp.z }, toward[2] = { fl.x - zp.x, fl.y - zp.y };
					float spot[3];
					tf_hostage_rules::ApproachSpot( mid, toward, tf_hostage_server::ZoneHalfWidth( goalZone[node] ), spot );
					st.final = Vector( spot[0], spot[1], spot[2] + 36.0f );
					st.hasFinal = true;
				}
			}
		}
		delete p;
	}
	if( st.routeN < 2 )
		return false;
	if( !st.hasFinal )
	{
		// after the last waypoint the leader walks on to the middle of the zone, so that up to four followers (the last one 4.4 m behind him) are inside it as well
		Vector zc;
		if( tf_hostage_server::NearestZone( tf_nav_world::ToVector( tf_nav_world::Graph().At( st.route[st.routeN - 1] ).floor ), zc ) >= 0 )
		{
			st.final = zc + Vector( 0, 0, 36.0f );
			st.hasFinal = true;
		}
	}
	const tf_nav::Graph &gr = tf_nav_world::Graph();
	st.routeLen = 0.0f;
	for( int i = 1; i < st.routeN; i++ )
		st.routeLen += ( tf_nav_world::ToVector( gr.At( st.route[i] ).floor ) - tf_nav_world::ToVector( gr.At( st.route[i - 1] ).floor )).Length();
	return true;
}

Vector StRoutePoint( StrictRun &st, int i )
{
	return tf_nav_world::ToVector( tf_nav_world::Graph().At( st.route[i] ).floor ) + Vector( 0, 0, 36.0f );
}

// one frame of the leader: the pace of the stage, the stops of the mixed pace, the next waypoint of the route by real player movement (a bot driven straight at it), then the last stretch off the graph.
// false = the route is done
bool StDriveLeader( StrictRun &st, CBasePlayer *sf, float now )
{
	CTfBot *b = tf_bot_manager::Find( sf->entindex());
	if( !b )
		return false;
	const Vector feet = sf->pev->origin - Vector( 0, 0, 36.0f );
	const int last = st.kind == 1 ? st.routeN - 3 : st.routeN - 1;
	Vector tgt;
	bool finalLeg = false;
	if( st.idx <= last )
		tgt = StRoutePoint( st, st.idx ) - Vector( 0, 0, 36.0f );
	else if( st.hasFinal && st.kind != 1 )
	{
		tgt = st.final - Vector( 0, 0, 36.0f );
		finalLeg = true;
	}
	else
	{
		b->DevDrive( feet, 0.0f, false );
		st.idx = st.routeN;
		return false;
	}
	// a leader that a crate, a corner or a ledge holds for 2 s (the straight walk between two waypoints is not always one a person walks) is put on the next waypoint: a test aid for the leader only, logged;
	// the hostages are never moved by the stage
	if(( feet - st.lastLeaderPos ).Length2D() > 24.0f || now < st.stopUntil )
	{
		st.lastLeaderPos = feet;
		st.leaderMovedAt = now;
	}
	else if( now - st.leaderMovedAt > 2.0f )
	{
		const Vector at = finalLeg ? st.final : StRoutePoint( st, st.idx );
		Vector look = at;
		const Vector heldAt = sf->pev->origin;
		PutPlayer( sf, at + Vector( 0, 0, 1.0f ), look );
		st.leaderSnaps++;
		for( int i = 0; i < st.n; i++ )
			if( CNpcHostage *fh = StHostage( i ))
				fh->DevSettleAgain();
		st.leaderMovedAt = now;
		st.lastLeaderPos = at - Vector( 0, 0, 36.0f );
		const char *linkStyle = "-";
		if( !finalLeg && st.idx > 0 && st.idx < st.routeN )
		{
			const tf_nav::Graph &gr = tf_nav_world::Graph();
			for( int s = 0; s < gr.At( st.route[st.idx - 1] ).linkCount; s++ )
				if( gr.At( st.route[st.idx - 1] ).links[s].to == st.route[st.idx] )
					linkStyle = StyleText( tf_nav::StyleFor( gr, st.route[st.idx - 1], s, tf_hostage_rules::kAbilityHostage ));
		}
		TraceResult ahead;
		const Vector dirTo = Vector( at.x - heldAt.x, at.y - heldAt.y, 0 ).Length() > 1.0f ? Vector( at.x - heldAt.x, at.y - heldAt.y, 0 ).Normalize() : Vector( 1, 0, 0 );
		UTIL_TraceHull( heldAt, heldAt + dirTo * 40.0f, ignore_monsters, human_hull, sf->edict(), &ahead );
		ALERT( at_console, "TFHOSTAGETEST strict-leader-snap #%d to waypoint %d at (%.0f %.0f %.0f): the leader was held for 2 s at (%.0f %.0f %.0f), link style %s, ahead %s at %.0f u\n", st.leaderSnaps, st.idx, at.x, at.y, at.z, heldAt.x, heldAt.y, heldAt.z, linkStyle, ahead.pHit ? STRING( ahead.pHit->v.classname ) : "free", ahead.flFraction * 40.0f );
		return true;
	}
	const Vector dd = tgt - feet;
	if( sqrtf( dd.x * dd.x + dd.y * dd.y ) < ( finalLeg ? 30.0f : 40.0f ) && fabsf( dd.z ) < 70.0f )
	{
		if( finalLeg )
			st.hasFinal = false;
		else
			st.idx++;
		return true;
	}
	const float frac = st.routeN > 1 ? (float)st.idx / (float)st.routeN : 1.0f;
	float cap = 0.0f;
	bool duck = false;
	switch( st.pace )
	{
	case 0: cap = tf_speed::kMinMaxSpeed; break;
	case 1: break;
	case 2: duck = true; break;
	default:
		if( frac < 0.30f ) {}
		else if( frac < 0.50f ) cap = tf_speed::kMinMaxSpeed;
		else if( frac < 0.60f ) duck = true;
		break;
	}
	if( st.pace == 3 )
	{
		for( int s = 0; s < 2; s++ )
		{
			const float at = s == 0 ? 0.40f : 0.75f;
			if( !st.stopped[s] && frac >= at )
			{
				st.stopped[s] = true;
				st.stopUntil = now + 3.0f;
				st.stopTime[s] = now;
			}
		}
		if( now < st.stopUntil )
		{
			b->DevDrive( feet, 0.0f, false );		// stands where it is
			return true;
		}
	}
	b->DevDrive( tgt, cap, duck, true );
	return true;
}

void StSnapshot( StrictRun &st )
{
	for( int i = 0; i < st.n; i++ )
	{
		CNpcHostage *h = StHostage( i );
		if( !h )
		{
			st.gone[i] = true;
			continue;
		}
		st.lag[i] = h->DevLag();
		st.standMax[i] = h->DevStandRunMax();
		st.stalls[i] = h->DevStallCount();
		st.lagNow[i] = h->TrailLag();
		for( int r = 0; r < 4; r++ )
		{
			st.rec[i][r] = h->DevRecoverCount( (tf_hostage_follow::Recover)r );
			st.modeT[i][r] = h->DevModeTime( (tf_hostage_follow::Mode)r );
		}
		if( h->Ducked())
			st.crouched++;
		if( !h->Following())
			st.notFollowing++;
		if( h->PausedByFight())
			st.paused++;
		if( h->Cowering())
			st.cowered++;
		if( h->DevFightSeenAt() > 0.0f && gpGlobals->time - h->DevFightSeenAt() < 0.5f )
			st.fightSeen++;
		const tf_hostage_follow::Mode m = h->FollowMode();
		if( m == tf_hostage_follow::Mode::Graph )
			st.flags |= 1;
		else if(( st.flags & 1 ) && ( m == tf_hostage_follow::Mode::Trail || m == tf_hostage_follow::Mode::Direct ))
			st.flags |= 2;		// it left the trail for the graph and is on the trail again
	}
}

// the worst follower of the stage: the numbers of the line and of the table
struct StrictNums { float p95 = 0.0f, max = 0.0f, standMax = 0.0f; int stalls = 0; float modeT[4] = {}; int samples = 0; };
StrictNums StNums( StrictRun &st )
{
	StrictNums n;
	for( int i = 0; i < st.n; i++ )
	{
		if( st.lag[i].P95() > n.p95 ) n.p95 = st.lag[i].P95();
		if( st.lag[i].Max() > n.max ) n.max = st.lag[i].Max();
		if( st.standMax[i] > n.standMax ) n.standMax = st.standMax[i];
		n.stalls += st.stalls[i];
		for( int m = 0; m < 4; m++ )
			n.modeT[m] += st.modeT[i][m];
		n.samples += st.lag[i].Count();
	}
	return n;
}

bool StSetup( const char *what, int kind, int pace, int n, bool needSecond )
{
	CNpcHostage *first = HostageN( 0 );
	CBasePlayer *sf = BotOfTeam( tf_teams::Team::SpecialForce ), *sf2 = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && p->IsAlive() && p->m_tfTeam == tf_teams::Team::SpecialForce && ( p->pev->flags & FL_FAKECLIENT ) && p != sf && !sf2 )
			sf2 = p;
	}
	if( !first || !sf || ( needSecond && !sf2 ))
	{
		Line( what, false, "needs a living hostage, a Special Force bot%s", needSecond ? " and a second one" : "" );
		return false;
	}
	CNpcHostage *h0 = kind == 3 || kind == 2 ? first : LeadCandidate( first );
	Prepare();
	g_st = StrictRun();
	g_st.kind = kind;
	g_st.pace = pace;
	g_st.n = n < 1 ? 1 : ( n > kStMax ? kStMax : n );
	g_st.a = sf;
	g_st.b = sf2;
	// the followers: the hostages nearest to the first one
	CBaseEntity *all[tf_hostage_server::kMaxRecords];
	const int total = tf_hostage_server::HostageEntities( all, tf_hostage_server::kMaxRecords );
	int count = 0;
	g_st.hs[count++] = h0;
	for( int pass = 1; pass < g_st.n; pass++ )
	{
		CBaseEntity *best = nullptr;
		float bestD = 1e9f;
		for( int i = 0; i < total; i++ )
		{
			bool used = false;
			for( int k = 0; k < count; k++ )
				used = used || (CBaseEntity *)g_st.hs[k] == all[i];
			const float d = ( all[i]->pev->origin - h0->pev->origin ).Length();
			if( !used && d < bestD )
			{
				bestD = d;
				best = all[i];
			}
		}
		if( !best )
			break;
		g_st.hs[count++] = best;
	}
	g_st.n = count;
	for( int i = 0; i < count; i++ )
	{
		CNpcHostage *h = StHostage( i );
		h->DevForgetAnnounced();
		h->pev->health = h->pev->max_health;
		h->DevResetCall();
	}
	Hold( sf, "knife" );
	if( sf2 )
		Hold( sf2, "knife" );
	tf_hostage_server::SetForcedRoll( 0.0f );
	Begin( what, 0.5f );
	g_s.hostage = h0;
	g_s.sf = sf;
	g_s.sf2 = sf2;
	g_st.t0 = gpGlobals->time;
	return true;
}

// the leader takes the first hostages as followers (a stage sets the leader; the call rules have their own stages) and the route is built
bool StLead( const char *what )
{
	CNpcHostage *h0 = StHostage( 0 );
	CBasePlayer *sf = (CBasePlayer *)(CBaseEntity *)g_st.a;
	if( !h0 || !sf )
		return false;
	if( !Place( sf, h0, 2.0f * tf_hostage_rules::kInchesPerMeter, 20.0f ))
	{
		Finish( what, false, "no clear spot for the leader" );
		return false;
	}
	if( !StrictRoute( h0, g_st, g_st.kind == 5 ))
	{
		Finish( what, false, "no hostage route to a rescue zone on this map from the first hostage (a map with no rescue zone or no waypoints)" );
		return false;
	}
	OpenDoorsForLeader( sf );
	// a follower is a hostage the leader could call: one more than 9 m from the first (another room, the map's far end) is put beside it, as the call range of a real round puts it (a test aid, logged)
	for( int i = 1; i < g_st.n; i++ )
	{
		CNpcHostage *h = StHostage( i );
		if( !h )
			continue;
		TraceResult seen;
		UTIL_TraceLine( h0->pev->origin + h0->pev->view_ofs, h->pev->origin + h->pev->view_ofs, ignore_monsters, h0->edict(), &seen );
		if(( h->pev->origin - h0->pev->origin ).Length() <= 9.0f * tf_hostage_rules::kInchesPerMeter && fabsf( h->pev->origin.z - h0->pev->origin.z ) < 40.0f && seen.flFraction >= 1.0f )
			continue;
		bool put = false;
		for( int ring = 0; ring < 4 && !put; ring++ )
			for( int k = 0; k < 24 && !put; k++ )
			{
				const float r = ( 70.0f + 30.0f * ring ), a = ( k * 15.0f + i * 40.0f ) / kRad2Deg;
				const Vector at = h0->pev->origin + Vector( cosf( a ) * r, sinf( a ) * r, 0 );
				const float z = FloorZ( at + Vector( 0, 0, 40 ));
				if( z < -90000.0f || fabsf( z - h0->pev->origin.z ) > 40.0f )
					continue;
				TraceResult tr;
				UTIL_TraceLine( h0->pev->origin, Vector( at.x, at.y, h0->pev->origin.z ), ignore_monsters, h0->edict(), &tr );
				if( tr.flFraction < 1.0f )
					continue;
				bool closeBy = false;
				for( int j = 0; j < i; j++ )
					if( CNpcHostage *o = StHostage( j ))
						closeBy = closeBy || ( o->pev->origin - Vector( at.x, at.y, o->pev->origin.z )).Length() < 56.0f;
				if( closeBy || !PutHostage( h, Vector( at.x, at.y, z )))
					continue;
				put = true;
			}
		ALERT( at_console, "TFHOSTAGETEST strict-follower-put ent=%d beside the first hostage (%s)\n", h->entindex(), put ? "ok" : "no spot" );
	}
	for( int i = 0; i < g_st.n; i++ )
		StHostage( i )->SetLeader( sf );
	g_st.idx = 1;
	return true;
}

void StFinishFollow( const char *name, bool pass, const char *extra )
{
	const StrictNums nm = StNums( g_st );
	char per[300] = "";
	for( int i = 0; i < g_st.n; i++ )
		snprintf( per + strlen( per ), sizeof( per ) - strlen( per ), " f%d(p95=%.2f max=%.2f standmax=%.1f stalls=%d)", i, g_st.lag[i].P95(), g_st.lag[i].Max(), g_st.standMax[i], g_st.stalls[i] );
	ALERT( at_console, "TFHOSTAGETEST STRICTSUM map=%s strict=%d stage=%s pace=%s n=%d p95=%.2f max=%.2f standmax=%.1f stalls=%d graph=%.1f trail=%.1f direct=%.1f samples=%d ok=%d\n", STRING( gpGlobals->mapname ), tf_hostage_server::StrictFollowOn() ? 1 : 0, name, StrictPaceName( g_st.pace ), g_st.n,
		nm.p95, nm.max, nm.standMax, nm.stalls, nm.modeT[3], nm.modeT[2], nm.modeT[1], nm.samples, pass ? 1 : 0 );
	Finish( name, pass, "strict=%d pace=%s n=%d rescued=%d: worst p95=%.2f m max=%.2f m longest-stand-behind=%.1f s stalls=%d |%s | %s", tf_hostage_server::StrictFollowOn() ? 1 : 0, StrictPaceName( g_st.pace ), g_st.n, tf_hostage_server::Counts().rescued, nm.p95, nm.max, nm.standMax, nm.stalls, per, extra );
	CTfBot *b = g_st.a ? tf_bot_manager::Find( ( (CBaseEntity *)g_st.a )->entindex()) : nullptr;
	if( b )
		b->DevDriveStop();
}

// the file order: nobody passes another (the straight distance to the leader grows with the place in the file, 1.5 m of room), checked twice a second while he moves
void StCheckOrder( CBasePlayer *sf, float now )
{
	static float next = 0.0f;
	if( now < next )
		return;
	next = now + 0.5f;
	CNpcHostage *byOrder[kStMax] = {};
	for( int i = 0; i < g_st.n; i++ )
		if( CNpcHostage *h = StHostage( i ))
		{
			const int o = h->DevFileOrder();
			if( o >= 0 && o < kStMax )
				byOrder[o] = h;
		}
	for( int o = 0; o + 1 < kStMax; o++ )
		// along the trail (a hairpin makes the straight distances of a file cross): nobody is nearer to the leader along his path than the follower in front of it, with 1.5 m of room
		if( byOrder[o] && byOrder[o + 1] && byOrder[o]->TrailLag() < 59.0f && byOrder[o + 1]->TrailLag() < 59.0f
			&& byOrder[o]->TrailLag() + tf_hostage_follow::SlotDistance( o ) > byOrder[o + 1]->TrailLag() + tf_hostage_follow::SlotDistance( o + 1 ) + 59.0f )
			g_st.orderViol++;
}

void StrictThink( void )
{
	const float now = gpGlobals->time;
	const char *name = g_s.name;
	CBasePlayer *sf = g_st.a ? (CBasePlayer *)(CBaseEntity *)g_st.a : nullptr, *sf2 = g_st.b ? (CBasePlayer *)(CBaseEntity *)g_st.b : nullptr;
	g_s.at = now;
	if( !sf || !sf->IsAlive())
	{
		if( g_st.kind != 3 )
		{
			StFinishFollow( name, false, "the leader died or is gone" );
			return;
		}
	}
	CNpcHostage *h0 = StHostage( 0 );
	const float m = tf_hostage_rules::kInchesPerMeter;
	if( g_st.kind == 0 || g_st.kind == 1 || g_st.kind == 4 || g_st.kind == 5 )
	{
		static float nextProgress = 0.0f;
		if( now >= nextProgress )
		{
			nextProgress = now + 5.0f;
			ALERT( at_console, "TFHOSTAGETEST strict-progress t=%.0f leader=(%.0f %.0f %.0f) idx=%d/%d final=%d speed=%.0f lag=%.2f m\n", now - g_st.t0, sf->pev->origin.x, sf->pev->origin.y, sf->pev->origin.z, g_st.idx, g_st.routeN, g_st.hasFinal ? 1 : 0, sf->pev->velocity.Length2D(), g_st.lagNow[0] / m );
		}
		StSnapshot( g_st );
		if( g_st.kind == 1 && g_st.idx >= g_st.routeN - 3 )
		{
			if( CTfBot *lb = tf_bot_manager::Find( sf->entindex()))
				lb->DevDrive( sf->pev->origin - Vector( 0, 0, 36 ), 0.0f, false );		// strict-fight: the leader stops before the zone
		}
		else if(( g_st.kind == 0 || g_st.kind == 5 ) && !( g_st.flags & 0x800 ))
		{
			// the leader stands until every follower is at its place (at most 12 s): the escort sets out from a settled file, as the first steps of a real one do (a test aid, logged)
			bool settled = now - g_st.t0 > 2.5f;
			for( int i = 0; i < g_st.n; i++ )
				if( StHostage( i ) && g_st.lagNow[i] > 0.8f * m )
					settled = false;
			if( settled || now - g_st.t0 > 12.0f )
			{
				g_st.flags |= 0x800;
				ALERT( at_console, "TFHOSTAGETEST strict-start after %.1f s: the file is %s\n", now - g_st.t0, settled ? "in its places" : "not settled (12 s)" );
			}
			if( CTfBot *lb = tf_bot_manager::Find( sf->entindex()))
				lb->DevDrive( sf->pev->origin - Vector( 0, 0, 36 ), 0.0f, false );
		}
		else if( g_st.kind != 4 || g_st.phase < 2 )
			StDriveLeader( g_st, sf, now );
		if( g_st.kind == 0 || g_st.kind == 5 )
			StCheckOrder( sf, now );
	}
	switch( g_st.kind )
	{
	case 0:
	case 5:
	{
		// mixed: after each stop of the leader it is within its place + 0.5 m within 2 s
		for( int s = 0; s < 2; s++ )
			if( g_st.stopped[s] && !g_st.stopChecked[s] && now - g_st.stopTime[s] >= 2.0f )
			{
				g_st.stopChecked[s] = true;
				bool ok = true;
				for( int i = 0; i < g_st.n; i++ )
					if( StHostage( i ) && g_st.lagNow[i] > 0.5f * m )
						ok = false;
				g_st.stopOk[s] = ok;
			}
		const int rescued = tf_hostage_server::Counts().rescued;
		const bool routeDone = g_st.idx >= g_st.routeN && !g_st.hasFinal;
		if( routeDone && g_st.routeDoneAt == 0.0f )
		{
			g_st.routeDoneAt = now;
			g_st.nextPush = now + 4.0f;
		}
		// a rescue zone can be smaller than the file (the last follower stands 3.7 m behind him): the leader walks on into it, 2.4 m at a time along his last leg, until they are in (a test aid, logged)
		if( routeDone && rescued < g_st.n && now >= g_st.nextPush && g_st.pushes < 4 )
		{
			Vector dir = g_st.final - StRoutePoint( g_st, g_st.routeN - 1 );
			dir.z = 0.0f;
			dir = dir.Length() > 1.0f ? dir.Normalize() : Vector( 1, 0, 0 );
			const Vector from = sf->pev->origin;
			TraceResult tr;
			UTIL_TraceHull( from, from + dir * 96.0f, ignore_monsters, human_hull, sf->edict(), &tr );
			g_st.final = tr.vecEndPos;
			g_st.hasFinal = true;
			g_st.leaderMovedAt = now;
			g_st.lastLeaderPos = from - Vector( 0, 0, 36.0f );
			g_st.pushes++;
			g_st.nextPush = now + 4.0f;
			ALERT( at_console, "TFHOSTAGETEST strict-leader-push #%d: the leader walks on into the zone (%d of %d rescued)\n", g_st.pushes, rescued, g_st.n );
		}
		if( rescued >= g_st.n || now - g_st.t0 > 190.0f || ( routeDone && now - g_st.routeDoneAt > 25.0f ))
		{
			const StrictNums nm = StNums( g_st );
			bool pass = rescued >= g_st.n && nm.p95 <= 1.5f && nm.max <= 4.0f && nm.standMax <= 1.0f && g_st.orderViol == 0;
			const bool wantStops = g_st.pace == 3;
			bool stopsOk = true;
			for( int s = 0; wantStops && s < 2; s++ )
				stopsOk = stopsOk && g_st.stopChecked[s] && g_st.stopOk[s];
			const bool wantCrouch = g_st.pace == 2 || g_st.pace == 3;
			pass = pass && stopsOk && ( !wantCrouch || g_st.crouched > 0 );
			char extra[220];
			snprintf( extra, sizeof( extra ), "leader-snaps=%d stops-ok=%d/%d order-violations=%d crouched-samples=%d rescued=%d/%d secs=%.0f%s", g_st.leaderSnaps, ( g_st.stopOk[0] ? 1 : 0 ) + ( g_st.stopOk[1] ? 1 : 0 ), wantStops ? 2 : 0, g_st.orderViol, g_st.crouched, rescued, g_st.n, now - g_st.t0, g_st.kind == 5 ? ( ( g_st.flags & 2 ) ? " graph-then-trail=1" : " graph-then-trail=0" ) : "" );
			if( g_st.kind == 5 )
			{
				const bool left = ( g_st.flags & 1 ) != 0, back = ( g_st.flags & 2 ) != 0;
				if( !left )
				{
					Line( name, true, "-- (skipped: on this route no stretch of the leader's trail was one a hostage cannot walk, the follower never left the trail for the graph; %s)", extra );
					g_s.active = false;
					tf_hostage_server::SetForcedRoll( -1.0f );
					if( CTfBot *lb = tf_bot_manager::Find( sf->entindex())) lb->DevDriveStop();
					return;
				}
				pass = rescued >= g_st.n && back && nm.standMax <= 3.0f;
			}
			StFinishFollow( name, pass, extra );
		}
		return;
	}
	case 1:
	{
		// strict-fight: a neutral and a coward follow a walking Special Force leader; five shots and impacts 8 m away
		CNpcHostage *h1 = StHostage( 1 );
		if( !h0 || !h1 )
		{
			StFinishFollow( name, false, "a follower is gone before the fight" );
			return;
		}
		if( g_st.phase == 0 )
		{
			const bool settled = g_st.lagNow[0] <= 1.0f * m && g_st.lagNow[1] <= 1.0f * m;
			if(( settled && now - g_st.t0 > 8.0f ) || now - g_st.t0 > 40.0f )
			{
				h0->DevLagReset();
				h1->DevLagReset();
				g_st.phase = 1;
				g_st.tPhase = now;
				g_st.n = 2;
				// the fight: 8 m from the first follower on a clear line
				bool found = false;
				for( int k = 0; k < 72 * 5 && !found; k++ )
				{
					const float r = ( k % 72 ) * 5.0f / kRad2Deg;
					static const float kDist[5] = { 8.0f, 7.0f, 9.0f, 6.0f, 10.0f };		// 8 m from the follower, or as near to it as the map allows (within the 10 m of the gunfight rule)
					Vector o;
					if( FloorSpot( h0->pev->origin + Vector( cosf( r ), sinf( r ), 0 ) * kDist[k / 72] * m, sf, o ))
					{
						TraceResult tr;
						UTIL_TraceLine( h0->pev->origin + h0->pev->view_ofs, o + Vector( 0, 0, 28 ), ignore_monsters, h0->edict(), &tr );
						if( tr.flFraction >= 1.0f )
						{
							g_st.fightEye = o + sf->pev->view_ofs;
							found = true;
						}
					}
				}
				if( !found )
				{
					StFinishFollow( name, false, "no clear spot for the fight" );
					return;
				}
				g_st.stallSeen = now + 5.0f;	// reused: the 5th mark is at now + 1.5 s
			}
			return;
		}
		if( g_st.phase == 1 )
		{
			const int k = (int)( ( now - g_st.tPhase ) / 0.3f );
			if( k > g_st.fightK && k <= 5 )
			{
				g_st.fightK = k;
				tf_hostage_server::NoteShot( g_st.fightEye );
				tf_hostage_server::NoteImpact( h0->pev->origin + Vector( 0, 0, 30 ) + ( g_st.fightEye - h0->pev->origin ).Normalize() * -96.0f );
			}
			if( now - g_st.tPhase >= 10.0f )
			{
				// the numbers of the 10 s of the fight (the flash that follows blinds a follower for 2 s and is judged on its own)
				for( int i = 0; i < 2; i++ )
				{
					g_st.fightP95[i] = g_st.lag[i].P95();
					g_st.fightMax[i] = g_st.lag[i].Max();
					g_st.fightStand[i] = g_st.standMax[i];
				}
				g_st.phase = 2;
				g_st.tPhase = now;
			}
			return;
		}
		if( g_st.phase == 2 )
		{
			// the flash: the first follower stands blinded for its time, then catches up
			g_st.phase = 3;
			g_st.tPhase = now;
			g_st.spot = h0->pev->origin;
			h0->DevBlind( 2.0f );
			return;
		}
		if( g_st.phase == 3 )
		{
			if( now - g_st.tPhase < 0.4f )
				return;
			if( now - g_st.tPhase < 1.5f )
			{
				if( g_st.fightK >= 0 )
				{
					g_st.fightK = -1;
					g_st.spot = h0->pev->origin;		// where it stands when the blind has taken hold (the walk of the last think is over)
				}
				if( h0->GetState() != CNpcHostage::State::Blinded )
					g_st.flags |= 0x100;		// it did not stand blinded
				return;
			}
			if( !( g_st.flags & 0x400 ))
			{
				g_st.flags |= 0x400;			// judged once, at 1.5 s: it stood where it was when the blind took hold
				g_st.hostPos0 = h0->pev->origin;
				if(( g_st.hostPos0 - g_st.spot ).Length() > 12.0f )
					g_st.flags |= 0x200;		// it walked while blinded
			}
			if( now - g_st.tPhase < 9.0f )
				return;
			const bool caught = g_st.lagNow[0] <= 1.0f * m;
			const float p95 = fmaxf( g_st.fightP95[0], g_st.fightP95[1] ), mx = fmaxf( g_st.fightMax[0], g_st.fightMax[1] ), sm = fmaxf( g_st.fightStand[0], g_st.fightStand[1] );
			const bool pass = g_st.notFollowing == 0 && g_st.paused == 0 && g_st.cowered == 0 && g_st.fightSeen > 0 && p95 <= 1.5f && mx <= 4.0f && sm <= 1.0f && !( g_st.flags & 0x300 ) && caught;
			char extra[300];
			snprintf( extra, sizeof( extra ), "fight 10 s: p95=%.2f m max=%.2f m longest-stand=%.1f s; traits=%s,%s not-following=%d paused=%d cowered=%d fight-seen-samples=%d blind: stood=%d caught-up=%d lag-now=%.2f m", p95, mx, sm, tf_hostage_rules::TraitName( h0->TraitOf()), tf_hostage_rules::TraitName( h1->TraitOf()), g_st.notFollowing, g_st.paused, g_st.cowered, g_st.fightSeen,
				( g_st.flags & 0x300 ) ? 0 : 1, caught ? 1 : 0, g_st.lagNow[0] / m );
			{
				char more[80];
				snprintf( more, sizeof( more ), " (state-blinded=%d stood-still=%d moved=%.0f u)", ( g_st.flags & 0x100 ) ? 0 : 1, ( g_st.flags & 0x200 ) ? 0 : 1, ( g_st.hostPos0 - g_st.spot ).Length());
				strncat( extra, more, sizeof( extra ) - strlen( extra ) - 1 );
			}
			StFinishFollow( name, pass, extra );
		}
		return;
	}
	case 4:
	{
		// strict-stuck: the follower is put on the trail 1 m before a standing body that stands in the narrowest spot (a corridor 80 u or wider) of the leader's trail that he has passed, he waits 6 m past it
		if( !h0 )
		{
			StFinishFollow( name, false, "the follower is gone" );
			return;
		}
		CBasePlayer *body = sf2;
		if( g_st.phase == 0 )
		{
			// wait until it has followed for 10 s and has trail behind it
			if( now - g_st.t0 < 10.0f || g_st.lagNow[0] > 1.0f * m || h0->DevTrailIdx() < 14 )
				return;
			// the spot: the narrowest trail point (at least 80 u wide) of the 6 to 13 points behind its place
			float bestW = 1e9f;
			int bestK = -1;
			const int idx = h0->DevTrailIdx();
			for( int k = idx - 13; k <= idx - 6; k++ )
			{
				Vector a, b2, f;
				if( !h0->DevTrailAt( k - 1, a ) || !h0->DevTrailAt( k + 1, b2 ) || !h0->DevTrailAt( k, f ))
					continue;
				Vector dir = b2 - a;
				dir.z = 0.0f;
				if( dir.Length() < 8.0f )
					continue;
				const float w = WidthAt( f, dir.Normalize());
				if( w >= 80.0f && w < bestW )
				{
					bestW = w;
					bestK = k;
				}
			}
			if( bestK < 0 || !body )
			{
				StFinishFollow( name, false, "no trail point at least 80 u wide just behind the follower (or no second bot)" );
				return;
			}
			Vector x, behind;
			h0->DevTrailAt( bestK, x );
			h0->DevTrailAt( bestK - 6 < 0 ? 0 : bestK - 6, behind );
			// the leader stops 6 m on; the body stands at the spot; the follower stands 1 m before it, on the trail
			CTfBot *lb = tf_bot_manager::Find( sf->entindex());
			if( lb )
				lb->DevDrive( sf->pev->origin - Vector( 0, 0, 36 ), 0.0f, false );
			g_st.phase = 1;
			g_st.hostPos0 = x;
			g_st.spot = behind;
			g_st.stallSeen = bestW;
			g_st.bodyK = bestK;
			Vector o;
			if( !FloorSpot( x + Vector( 0, 0, 4 ), body, o ))
				o = x + Vector( 0, 0, 37.0f );
			PutPlayer( body, o, sf->pev->origin );
			PutHostage( h0, behind );
			h0->DevTrailResync();
			h0->DevLagReset();
			g_st.bodyAt = now;
			g_st.phase = 2;
		}
		// phase 2: the body stands there, the leader waits
		CTfBot *lb = tf_bot_manager::Find( sf->entindex());
		if( lb )
			lb->DevDrive( sf->pev->origin - Vector( 0, 0, 36 ), 0.0f, false );
		if( now - g_st.bodyAt >= 12.0f || ( g_st.lagNow[0] <= 1.0f * m && now - g_st.bodyAt > 3.0f ))
		{
			const bool reached = g_st.lagNow[0] <= 1.0f * m;
			const bool pass = reached && g_st.standMax[0] < 3.3f;
			char extra[240];
			snprintf( extra, sizeof( extra ), "body on trail point %d (a corridor %.0f u wide), the follower put 1 m before it: longest stand %.1f s, steps slide=%d graph-ahead=%d hop=%d, in its place %.1f s later: %d (lag now %.2f m), nobody teleported during the wait", g_st.bodyK, g_st.stallSeen, g_st.standMax[0], g_st.rec[0][1], g_st.rec[0][2], g_st.rec[0][3], now - g_st.bodyAt, reached ? 1 : 0, g_st.lagNow[0] / m );
			StFinishFollow( name, pass, extra );
		}
		return;
	}
	case 2:
	{
		// strict-takeover
		if( !h0 || !sf2 )
		{
			Finish( name, false, "the hostage or the second member is gone" );
			return;
		}
		if( g_st.phase == 0 )
		{
			h0->Call( sf, true );
			g_st.flags = h0->Following() && h0->Leader() == sf ? 1 : 0;
			g_st.phase = 1;
			g_s.at = now + 0.5f;
			return;
		}
		if( g_st.phase == 1 )
		{
			if( !PlaceClear( sf2, h0, 1.7f * m, 140.0f ))
			{
				Finish( name, false, "no spot for the second member" );
				return;
			}
			h0->Call( sf2, true );
			strncpy( g_s.res[0], h0->DevLastCall(), 15 );
			g_st.flags |= ( !strcmp( g_s.res[0], "taken" ) && h0->Following() && h0->Leader() == sf && h0->DevLockLeft( sf2->entindex()) == 0.0f ) ? 2 : 0;
			g_st.phase = 2;
			g_s.at = now + 0.5f;
			return;
		}
		if( g_st.phase == 2 )
		{
			h0->Call( sf, true );		// the rescuer's second Use: it stops
			strncpy( g_s.res[1], h0->DevLastCall(), 15 );
			g_st.flags |= ( !strcmp( g_s.res[1], "stop" ) && !h0->Following()) ? 4 : 0;
			g_st.phase = 3;
			g_s.at = now + 0.5f;
			return;
		}
		if( !PlaceClear( sf2, h0, 1.7f * m, 140.0f ))
		{
			Finish( name, false, "no spot for the second member (second call)" );
			return;
		}
		h0->Call( sf2, true );
		strncpy( g_s.res[2], h0->DevLastCall(), 15 );
		g_st.flags |= ( !strcmp( g_s.res[2], "follow" ) && h0->Following() && h0->Leader() == sf2 ) ? 8 : 0;
		tf_hostage_server::SetForcedRoll( -1.0f );
		Finish( name, g_st.flags == 15, "first call: followed=%d | second member's call while it follows the first: %s (still the first's: %d) | the first's second Use: %s | the second member's call after the stop: %s (follows him: %d)", g_st.flags & 1, g_s.res[0], ( g_st.flags >> 1 ) & 1, g_s.res[1], g_s.res[2], ( g_st.flags >> 3 ) & 1 );
		return;
	}
	default:
		break;
	}
	// case 3: strict-handover
	if( !h0 && g_st.phase < 3 )
	{
		Finish( name, false, "the hostage is gone" );
		return;
	}
	CBasePlayer *a = sf, *b = sf2;
	if( g_st.phase == 0 )
	{
		if( now - g_st.tPhase < 1.0f )
			return;
		a->pev->flags &= ~FL_GODMODE;
		a->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 1000.0f, DMG_BULLET );
		g_st.tPhase = now;
		g_st.phase = 1;
		return;
	}
	const int variant = g_st.pace;		// 0 near, 1 far, 2 late
	if( g_st.phase == 1 )
	{
		if( variant == 2 && now - g_st.tPhase >= 1.0f )
		{
			Place( b, h0, 5.0f * m, 20.0f );		// a member arrives within 2 s of the death
			g_st.phase = 2;
			g_st.tPhase = now;
		}
		else if( variant != 2 && now - g_st.tPhase >= ( variant == 0 ? 0.5f : 3.2f ))
			g_st.phase = 2;
		if( g_st.phase != 2 )
			return;
	}
	if( variant == 2 && now - g_st.tPhase < 1.0f )
		return;
	CBasePlayer *newLeader = h0->Leader() && h0->Leader()->IsPlayer() ? (CBasePlayer *)h0->Leader() : nullptr;	// the nearest Special Force member in sight: the second member, or another bot standing nearer
	const bool follows = h0->Following() && newLeader && newLeader != a && newLeader->IsAlive() && newLeader->m_tfTeam == tf_teams::Team::SpecialForce && h0->ControlNow() == tf_hostage_control::Control::LedBySf;
	const bool lost = !h0->Following() && h0->ControlNow() == tf_hostage_control::Control::Lost && h0->DevLostActive();
	const tf_hostage_rules::Trait t = h0->TraitOf();
	bool pass = false;
	if( variant == 1 )
		pass = ( lost && ( t == tf_hostage_rules::Trait::Coward ? h0->DevLostPlanRuns() : !h0->DevLostPlanRuns())) || ( follows && newLeader && ( newLeader->pev->origin - h0->pev->origin ).Length() <= tf_hostage_follow::kHandoverReach );	// or another Special Force member stood within 10 m in sight (a bot of the scene): it was handed to him
	else
		pass = follows && !h0->DevLostActive();
	Finish( name, pass, "trait=%s variant=%s: the rescuer was killed, %s: following the second member=%d control=%s lost-plan-started=%d plan=%s (%.1f m away)", tf_hostage_rules::TraitName( t ), variant == 0 ? "near, in sight" : ( variant == 1 ? "far, out of sight" : "arrives within 2 s" ),
		variant == 1 ? "the second member 12 m or more away out of sight" : "the second member within 10 m in sight", follows ? 1 : 0, tf_hostage_control::ControlName( h0->ControlNow()), h0->DevLostActive() ? 1 : 0, h0->DevLostPlanRuns() ? "runs" : "cover", ( b->pev->origin - h0->pev->origin ).Length() / m );
}

// a floor spot 12 to 30 m from the hostage that the hostage cannot see (no line from its eyes to the spot's head, chest, feet)
bool HiddenSpot( CNpcHostage *h, CBasePlayer *who, Vector &out )
{
	const float m = tf_hostage_rules::kInchesPerMeter;
	for( int r = 0; r < 19; r++ )
		for( int k = 0; k < 72; k++ )
		{
			const float dist = ( 12.0f + r ) * m, a = k * 5.0f / kRad2Deg;
			Vector o;
			if( !FloorSpot( h->pev->origin + Vector( cosf( a ), sinf( a ), 0 ) * dist, who, o ))
				continue;
			bool hidden = true;
			for( int ts = 0; ts < 3 && hidden; ts++ )
			{
				TraceResult tr;
				UTIL_TraceLine( h->pev->origin + h->pev->view_ofs, o + Vector( 0, 0, ts == 0 ? -30.0f : ( ts == 1 ? 0.0f : 28.0f )), ignore_monsters, ignore_glass, nullptr, &tr );
				hidden = tr.flFraction < 1.0f;
			}
			if( hidden )
			{
				out = o;
				return true;
			}
		}
	return false;
}

// tf_test_hostage strict-<stage> ...
bool RunStrict( const char *what )
{
	const int argc = CMD_ARGC();
	if( !strcmp( what, "strict-follow" ) || !strcmp( what, "strict-jump" ))
	{
		const bool jump = !strcmp( what, "strict-jump" );
		int pace = jump ? 1 : 0;
		int n = 1;
		for( int i = 2; i < argc; i++ )
		{
			const char *a = CMD_ARGV( i );
			if( !strcmp( a, "walk" )) pace = 0;
			else if( !strcmp( a, "run" )) pace = 1;
			else if( !strcmp( a, "crouch" )) pace = 2;
			else if( !strcmp( a, "mixed" )) pace = 3;
			else if( atoi( a ) >= 1 && atoi( a ) <= kStMax ) n = atoi( a );
		}
		if( !StSetup( what, jump ? 5 : 0, pace, n, false ) || !StLead( what ))
			return true;
		g_s.hp1 = 0.0f;
		ALERT( at_console, "TFHOSTAGETEST %s %s: leader walks the hostage route (%d nodes, %.0f m) at the %s pace with %d follower(s), strict=%d\n", SpMp(), what, g_st.routeN, g_st.routeLen / tf_hostage_rules::kInchesPerMeter, StrictPaceName( pace ), g_st.n, tf_hostage_server::StrictFollowOn() ? 1 : 0 );
		return true;
	}
	if( !strcmp( what, "strict-fight" ))
	{
		if( !StSetup( what, 1, 0, 2, false ) || !StLead( what ))
			return true;
		StHostage( 0 )->DevSetTrait( tf_hostage_rules::Trait::Neutral );
		if( StHostage( 1 ))
			StHostage( 1 )->DevSetTrait( tf_hostage_rules::Trait::Coward );
		return true;
	}
	if( !strcmp( what, "strict-stuck" ))
	{
		if( !StSetup( what, 4, 0, 1, true ) || !StLead( what ))
			return true;
		return true;
	}
	if( !strcmp( what, "strict-takeover" ))
	{
		if( !StSetup( what, 2, 0, 1, true ))
			return true;
		CNpcHostage *h = StHostage( 0 );
		CBasePlayer *sf = (CBasePlayer *)(CBaseEntity *)g_st.a;
		h->DevSetTrait( tf_hostage_rules::Trait::Brave );
		if( !PlaceClear( sf, h, 1.7f * tf_hostage_rules::kInchesPerMeter, 20.0f ))
			Finish( what, false, "no clear spot for the first member" );
		return true;
	}
	if( !strcmp( what, "strict-handover" ))
	{
		tf_hostage_rules::Trait t = tf_hostage_rules::Trait::Coward;
		if( argc > 2 )
			tf_hostage_rules::TraitFromName( CMD_ARGV( 2 ), t );
		const char *v = argc > 3 ? CMD_ARGV( 3 ) : "near";
		const int variant = !strcmp( v, "far" ) ? 1 : ( !strcmp( v, "late" ) ? 2 : 0 );
		if( !StSetup( what, 3, variant, 1, true ))
			return true;
		CNpcHostage *h = StHostage( 0 );
		CBasePlayer *a = (CBasePlayer *)(CBaseEntity *)g_st.a, *b = (CBasePlayer *)(CBaseEntity *)g_st.b;
		h->DevSetTrait( t );
		if( !Place( a, h, 1.7f * tf_hostage_rules::kInchesPerMeter, 20.0f ))
		{
			Finish( what, false, "no spot for the rescuer" );
			return true;
		}
		h->SetLeader( a );
		Vector spot;
		bool ok;
		if( variant == 0 )
			ok = Place( b, h, 5.0f * tf_hostage_rules::kInchesPerMeter, 200.0f );
		else
		{
			ok = HiddenSpot( h, b, spot );
			if( ok )
				PutPlayer( b, spot, h->pev->origin );
		}
		if( !ok )
		{
			Finish( what, false, "no spot for the second member (%s)", v );
			return true;
		}
		g_st.tPhase = gpGlobals->time;
		return true;
	}
	return false;
}
}

namespace tf_hostage_test
{
void Think( void )
{
	UpdateCamera();
	if( !g_s.active || gpGlobals->time < g_s.at )
		return;
	const char *name = g_s.name;
	if( !strcmp( name, "botpickup" ))
	{
		BotPickupThink();
		return;
	}
	if( !strncmp( name, "strict-", 7 ))
	{
		StrictThink();		// P15ct.7
		return;
	}
	CNpcHostage *h = Live();
	CBasePlayer *sf = g_s.sf ? (CBasePlayer *)(CBaseEntity *)g_s.sf : nullptr, *rb = g_s.rebel ? (CBasePlayer *)(CBaseEntity *)g_s.rebel : nullptr;
	if( !strcmp( name, "radar" ))
	{
		CNpcHostage *raw = g_s.hostage ? dynamic_cast<CNpcHostage *>( (CBaseEntity *)g_s.hostage ) : nullptr;
		RadarThink( raw, sf, rb );
		return;
	}
	if( !strcmp( name, "hpbar" ))
	{
		CNpcHostage *raw = g_s.hostage ? dynamic_cast<CNpcHostage *>( (CBaseEntity *)g_s.hostage ) : nullptr;
		HpBarThink( raw && raw->pev->deadflag == DEAD_NO && !raw->Dying() ? raw : nullptr, sf, rb );
		return;
	}
	if( !strcmp( name, "control" ))
	{
		CNpcHostage *raw = g_s.hostage ? dynamic_cast<CNpcHostage *>( (CBaseEntity *)g_s.hostage ) : nullptr;
		ControlThink( raw && raw->pev->deadflag == DEAD_NO ? raw : nullptr, sf, rb );
		return;
	}
	if( !strncmp( name, "zonerun-", 8 ))
	{
		ZoneRunThink();
		return;
	}
	if( !strncmp( name, "saferun-", 8 ))
	{
		SafeRunThink();
		return;
	}
	if( !strncmp( name, "lost-", 5 ))
	{
		if( !h )
			Finish( name, false, "the hostage died or is gone (a new round started: the stage kills Special Force bots, keep one alive)" );
		else
			LostThink( h, sf, rb );
		return;
	}
	if( strcmp( name, "death-floor" ) && strcmp( name, "lead" ) && strncmp( name, "zombie-", 7 ) && !h )
	{
		Finish( name, false, "the hostage died or is gone" );
		return;
	}
	if( !strcmp( name, "leader-duck" ) && sf )
	{
		// the bot's duck flag is held every frame until the step ends (the bot's own movement would clear it)
		if( g_s.step == 0 )
			sf->pev->flags |= FL_DUCKING;		// the bot ducks for a second ...
		else
			sf->pev->flags &= ~FL_DUCKING;		// ... then stands again
		if( g_s.step == 0 )
		{
			g_s.at = gpGlobals->time + 1.0f;
			g_s.step = 1;
			return;
		}
		if( g_s.step == 1 )
		{
			g_s.flags = h->Ducked() && h->DevLeaderDuck() ? 1 : 0;
			g_s.n = h->pev->sequence;
			g_s.step = 2;
			g_s.at = gpGlobals->time + 1.5f;
			return;
		}
		Finish( name, g_s.flags == 1 && !h->Ducked() && !h->DevLeaderDuck(), "the leader ducked: the hostage ducked=%d (sequence %d, role %d); the leader stood: the hostage ducked=%d leaderDuck=%d", g_s.flags, g_s.n, h->DevCurrentRole(), h->Ducked() ? 1 : 0, h->DevLeaderDuck() ? 1 : 0 );
		return;
	}
	if( !strncmp( name, "zombie-", 7 ))
	{
		ZombieThink();
		return;
	}
	if( !strncmp( name, "link-", 5 ) || !strncmp( name, "blocked", 7 ))
	{
		if( !sf )
			Finish( name, false, "the leader is gone" );
		else
			NavThink( h, sf );
		return;
	}
	if( !strcmp( name, "mem-crowd" ))
	{
		// P15cm.9: every hostage that refuses the SF player stood within 2 m of him and of each other for the whole time; each made at most kBackAwayMaxTries walks, none is walking now,
		// and they ended up apart (the closest pair at least 1 m)
		int refusing = 0, walked = 0, over = 0, walking = 0, settled = 0, total = 0;
		float closest = 1e9f;
		CNpcHostage *list[8];
		for( int i = 0; i < 8; i++ )
		{
			CNpcHostage *c = HostageN( i );
			if( !c || !sf || !c->Refuses( sf ))
				continue;
			list[refusing++] = c;
			const int t = c->DevBackTries();
			total += t;
			if( t > 0 ) walked++;
			if( t > tf_hostage_memory::kBackAwayMaxTries ) over++;
			if( c->BackingAway()) walking++;
			if( c->DevBackSettled()) settled++;
		}
		for( int i = 0; i < refusing; i++ )
			for( int j = i + 1; j < refusing; j++ )
				closest = fminf( closest, ( list[i]->pev->origin - list[j]->pev->origin ).Length2D());
		Finish( name, refusing >= 2 && walked >= 1 && over == 0 && walking == 0 && closest >= 20.0f, "%d hostages refuse him: %d walked, %d walks in all (at most %d each), %d gave up, %d walking now, closest pair %.1f m apart (was %.1f m; bodies touch below 0.5 m)", refusing, walked, total, tf_hostage_memory::kBackAwayMaxTries,
			settled, walking, closest > 1e8f ? 0.0f : closest / tf_hostage_rules::kInchesPerMeter, g_s.hp0 / tf_hostage_rules::kInchesPerMeter );
		return;
	}
	if( !strcmp( name, "mem-backaway" ))
	{
		const CBasePlayer *from = sf;
		const float moved = ( h->pev->origin - g_s.spot ).Length2D();
		const float d0 = g_s.hp0, d1 = from ? ( h->pev->origin - from->pev->origin ).Length2D() : 0.0f;
		Finish( name, from && moved >= 60.0f && d1 > d0 + 40.0f, "the refused SF bot stood %.1f m away: the hostage moved %.1f m, now %.1f m from him (3 m wanted)", d0 / tf_hostage_rules::kInchesPerMeter,
			moved / tf_hostage_rules::kInchesPerMeter, d1 / tf_hostage_rules::kInchesPerMeter );
		return;
	}
	if( !strcmp( name, "react" ))
	{
		if( g_s.step == 0 )
		{
			const bool yielding = h->GetState() == CNpcHostage::State::Yielding;
			const int said = h->DevVoiceCount();
			snprintf( g_s.note, sizeof( g_s.note ), "sf: state=%s voice=%s", CNpcHostage::StateName( h->GetState()), said > 0 ? h->DevLastVoice() : "(silent)" );
			g_s.which = yielding ? 1 : 0;
			g_s.voices0 = said;
			if( !rb || !Place( rb, h, 5.0f * tf_hostage_rules::kInchesPerMeter, 200.0f ))
			{
				Finish( name, false, "%s; no spot for the Rebel bot", g_s.note );
				return;
			}
			g_s.step = 1;
			g_s.at = gpGlobals->time + 3.5f;
			return;
		}
		const bool scared = h->GetState() == CNpcHostage::State::Scared;
		Finish( name, g_s.which == 1 && scared, "%s; rebel: state=%s voice=%s", g_s.note, CNpcHostage::StateName( h->GetState()), h->DevVoiceCount() > g_s.voices0 ? h->DevLastVoice() : "(silent)" );
		return;
	}
	if( !strcmp( name, "aim" ))
	{
		if( g_s.step == 0 )
		{
			g_s.which = h->GetState() == CNpcHostage::State::Scared ? 1 : 0;
			snprintf( g_s.note, sizeof( g_s.note ), "pistol: state=%s", CNpcHostage::StateName( h->GetState()));
			Hold( sf, "knife" );
			g_s.step = 1;
			g_s.at = gpGlobals->time + 1.5f;
			return;
		}
		const bool calm = h->GetState() != CNpcHostage::State::Scared;
		Finish( name, g_s.which == 1 && calm, "%s; knife: state=%s", g_s.note, CNpcHostage::StateName( h->GetState()));
		return;
	}
	if( !strcmp( name, "damage" ))
	{
		static const struct { const char *kind; int bits; } kRows[] = { { "bullet", DMG_BULLET }, { "explosion", DMG_BLAST }, { "concussion", DMG_SONIC }, { "melee", DMG_SLASH }, { "other", DMG_FALL } };
		if( g_s.step > 0 )
		{
			const int k = g_s.step - 1;
			const float drop = g_s.hp0 - h->pev->health;
			Line( "damage-step", fabsf( drop - 10.0f ) < 0.01f, "kind=%s attacker=%s hp=%.0f->%.0f state=%s", kRows[k].kind, ( k % 2 ) ? "special-force" : "rebel", g_s.hp0, h->pev->health, CNpcHostage::StateName( h->GetState()));
			if( fabsf( drop - 10.0f ) >= 0.01f )
				g_s.which++;
		}
		if( g_s.step >= 5 )
		{
			Finish( name, g_s.which == 0 && h->pev->health > 0.0f, "five kinds, hp 100->%.0f, failures=%d", h->pev->health, g_s.which );
			return;
		}
		CBasePlayer *who = ( g_s.step % 2 ) ? sf : rb;
		g_s.hp0 = h->pev->health;
		h->TakeDamage( who ? who->pev : VARS( INDEXENT( 0 )), who ? who->pev : VARS( INDEXENT( 0 )), 10.0f, kRows[g_s.step].bits );
		g_s.step++;
		g_s.at = gpGlobals->time + 1.5f;
		return;
	}
	if( !strcmp( name, "frag" ))
	{
		const float hp = h->pev->health;
		Finish( name, hp < g_s.hp0 && hp > 0.0f && h->pev->deadflag == DEAD_NO, "hp %.0f->%.0f state=%s", g_s.hp0, hp, CNpcHostage::StateName( h->GetState()));
		return;
	}
	if( !strcmp( name, "flash" ))
	{
		if( g_s.step == 0 )
		{
			g_s.which = h->GetState() == CNpcHostage::State::Blinded ? 1 : 0;
			snprintf( g_s.note, sizeof( g_s.note ), "blinded=%d left=%.1fs hp %.0f->%.0f voice=%s", g_s.which, h->DevBlindLeft(), g_s.hp0, h->pev->health, h->DevVoiceCount() > g_s.voices0 ? h->DevLastVoice() : "(silent)" );
			g_s.step = 1;
			g_s.at = gpGlobals->time + h->DevBlindLeft() + 1.0f;
			return;
		}
		Finish( name, g_s.which == 1 && h->GetState() != CNpcHostage::State::Blinded, "%s; after the effect time: state=%s", g_s.note, CNpcHostage::StateName( h->GetState()));
		return;
	}
	if( !strcmp( name, "voice" ))
	{
		const bool oneLine = h->DevVoiceCount() - g_s.voices0 <= 1;
		Finish( name, oneLine, "two hits 0.1 s apart: voice lines=%d (at most 1 within the 3 s gap)", h->DevVoiceCount() - g_s.voices0 );
		return;
	}
	// ---- P15cm.3 stages ----
	if( !strncmp( name, "call-", 5 ))
	{
		tf_hostage_rules::Trait t = tf_hostage_rules::Trait::Neutral;
		tf_hostage_rules::TraitFromName( name + 5, t );
		const bool coward = t == tf_hostage_rules::Trait::Coward;
		if( !sf )
		{
			Finish( name, false, "the caller is gone" );
			return;
		}
		switch( g_s.step )
		{
		case 0:	// 10 m, a failing roll
			g_s.flags = CNpcHostage::UnderCrosshair( sf ) == h ? 1 : 0;
			if( !g_s.flags )
			{
				TraceResult tr;
				UTIL_MakeVectors( sf->pev->v_angle );
				UTIL_TraceLine( sf->EyePosition(), sf->EyePosition() + gpGlobals->v_forward * 600.0f, dont_ignore_monsters, sf->edict(), &tr );
				ALERT( at_console, "TFHOSTAGETEST %s %s: crosshair missed: hit=%s ent=%d frac=%.2f hostage=%d at dist %.0f u\n", SpMp(), name, !FNullEnt( tr.pHit ) ? STRING( tr.pHit->v.classname ) : "nothing", !FNullEnt( tr.pHit ) ? ENTINDEX( tr.pHit ) : 0, tr.flFraction,
					h->entindex(), ( h->pev->origin - sf->pev->origin ).Length());
			}
			tf_hostage_server::SetForcedRoll( 0.99f );
			h->Call( sf, true );
			strncpy( g_s.res[0], h->DevLastCall(), 15 );
			g_s.flags |= h->Following() ? 2 : 0;
			g_s.step = 1;
			g_s.at = gpGlobals->time + 0.6f;
			return;
		case 1:	// 10 m, a winning roll
			h->DevResetCall();
			tf_hostage_server::SetForcedRoll( 0.0f );
			h->Call( sf, true );
			strncpy( g_s.res[1], h->DevLastCall(), 15 );
			g_s.flags |= h->Following() ? 4 : 0;
			g_s.step = 2;
			g_s.at = gpGlobals->time + 0.6f;
			return;
		case 2:	// 1.7 m (74.6 u from the eye to the body centre): a failing roll, which the 2 m rule ignores
			h->DevResetCall();
			if( !Place( sf, h, 1.7f * tf_hostage_rules::kInchesPerMeter, 100.0f ))
			{
				Finish( name, false, "no spot at 1.7 m" );
				return;
			}
			tf_hostage_server::SetForcedRoll( 0.99f );
			g_s.step = 3;
			g_s.at = gpGlobals->time + 0.4f;
			return;
		default:
			h->Call( sf, true );
			strncpy( g_s.res[2], h->DevLastCall(), 15 );
			g_s.flags |= h->Following() ? 8 : 0;
			tf_hostage_server::SetForcedRoll( -1.0f );
			const bool ok = ( g_s.flags & 1 ) && !strcmp( g_s.res[2], "follow" ) && ( g_s.flags & 8 )
				&& ( coward ? ( !strcmp( g_s.res[0], "yield" ) && !strcmp( g_s.res[1], "yield" ) && !( g_s.flags & 6 ))
					    : ( !strcmp( g_s.res[0], "roll-failed" ) && !( g_s.flags & 2 ) && !strcmp( g_s.res[1], "follow" ) && ( g_s.flags & 4 )));
			Finish( name, ok, "crosshair=%d | 10 m roll 0.99: %s following=%d | 10 m roll 0.00: %s following=%d | 1.7 m roll 0.99: %s following=%d", g_s.flags & 1, g_s.res[0], ( g_s.flags >> 1 ) & 1, g_s.res[1], ( g_s.flags >> 2 ) & 1,
				g_s.res[2], ( g_s.flags >> 3 ) & 1 );
			return;
		}
	}
	if( !strcmp( name, "stop" ))
	{
		if( g_s.step == 0 )
		{
			h->Call( sf, true );	// the forced roll 0
			g_s.which = h->Following() ? 1 : 0;
			g_s.step = 1;
			g_s.at = gpGlobals->time + 0.8f;
			return;
		}
		if( g_s.step == 1 )
		{
			g_s.hp0 = h->pev->origin.x;
			h->Call( sf, true );	// the leader's second Use
			strncpy( g_s.res[0], h->DevLastCall(), 15 );
			g_s.step = 2;
			g_s.at = gpGlobals->time + 0.8f;
			return;
		}
		tf_hostage_server::SetForcedRoll( -1.0f );
		Finish( name, g_s.which == 1 && !strcmp( g_s.res[0], "stop" ) && !h->Following() && h->GetState() != CNpcHostage::State::Following && h->CurrentMove() == tf_hostage_rules::FollowMove::Stand,
			"followed=%d, second Use: %s, then following=%d state=%s move=%s", g_s.which, g_s.res[0], h->Following() ? 1 : 0, CNpcHostage::StateName( h->GetState()), tf_hostage_rules::FollowMoveName( h->CurrentMove()));
		return;
	}
	if( !strcmp( name, "takeover" ))
	{
		CBasePlayer *sf2 = g_s.sf2 ? (CBasePlayer *)(CBaseEntity *)g_s.sf2 : nullptr;
		if( !sf2 )
		{
			Finish( name, false, "the second member is gone" );
			return;
		}
		// P15ct.7 (H97, approved by the human 2026-12-29): a hostage that follows its Special Force rescuer is not taken over: the second member's call is `taken`, it still follows the first;
		// after the first member's stop (second Use) the second member's call takes it as before
		if( g_s.step == 0 )
		{
			h->Call( sf, true );
			g_s.which = h->Following() && h->Leader() == sf ? 1 : 0;
			g_s.step = 1;
			g_s.at = gpGlobals->time + 0.3f;
			return;
		}
		if( g_s.step == 1 )
		{
			if( !PlaceClear( sf2, h, 1.7f * tf_hostage_rules::kInchesPerMeter, 140.0f ))	// the hostage walks to its leader: the second member steps up to it and calls in the same frame
			{
				Finish( name, false, "no spot for the second member" );
				return;
			}
			tf_hostage_server::SetForcedRoll( 0.99f );
			h->Call( sf2, true );
			tf_hostage_server::SetForcedRoll( -1.0f );
			strncpy( g_s.res[0], h->DevLastCall(), 15 );
			g_s.flags = !strcmp( g_s.res[0], "taken" ) && h->Following() && h->Leader() == sf && h->DevLockLeft( sf2->entindex()) == 0.0f ? 1 : 0;
			h->Call( sf, true );	// the first member's second Use: it stops
			strncpy( g_s.res[1], h->DevLastCall(), 15 );
			g_s.flags |= !strcmp( g_s.res[1], "stop" ) && !h->Following() ? 2 : 0;
			g_s.step = 2;
			g_s.at = gpGlobals->time + 0.3f;
			return;
		}
		if( !PlaceClear( sf2, h, 1.7f * tf_hostage_rules::kInchesPerMeter, 140.0f ))
		{
			Finish( name, false, "no spot for the second member (after the stop)" );
			return;
		}
		tf_hostage_server::SetForcedRoll( 0.99f );
		h->Call( sf2, true );
		tf_hostage_server::SetForcedRoll( -1.0f );
		Finish( name, g_s.which == 1 && g_s.flags == 3 && !strcmp( h->DevLastCall(), "follow" ) && h->Leader() == sf2, "first leader=%d, second member (1.7 m) while it follows the first: %s (still the first's, no lock: %d), the first's second Use: %s, then the second member: %s, leader now %d (the second member is %d)", g_s.which, g_s.res[0], g_s.flags & 1, g_s.res[1], h->DevLastCall(), h->Leader() ? h->Leader()->entindex() : 0, sf2->entindex());
		return;
	}
	if( !strcmp( name, "rebel-use" ))
	{
		if( g_s.step == 0 )
		{
			h->Call( rb, true );
			strncpy( g_s.res[0], h->DevLastCall(), 15 );
			g_s.step = 1;
			g_s.at = gpGlobals->time + 0.4f;
			return;
		}
		Finish( name, !strcmp( g_s.res[0], "scared" ) && h->GetState() == CNpcHostage::State::Scared && !h->Following(), "a Rebel's Use: %s, state=%s following=%d", g_s.res[0], CNpcHostage::StateName( h->GetState()), h->Following() ? 1 : 0 );
		return;
	}
	if( !strcmp( name, "lock" ))
	{
		const float now = gpGlobals->time;
		if( g_s.step == 0 )
		{
			tf_hostage_server::SetForcedRoll( 0.99f );
			h->Call( sf, true );
			strncpy( g_s.res[0], h->DevLastCall(), 15 );
			g_s.hp0 = h->DevLockLeft( sf->entindex());
			g_s.t0 = now;
			g_s.step = 1;
			g_s.at = now + 4.0f;
			return;
		}
		if( g_s.step == 1 )
		{
			tf_hostage_server::SetForcedRoll( 0.0f );
			h->Call( sf, true );
			strncpy( g_s.res[1], h->DevLastCall(), 15 );
			g_s.flags = h->Following() ? 1 : 0;
			g_s.step = 2;
			g_s.at = g_s.t0 + 5.1f;
			return;
		}
		h->Call( sf, true );
		strncpy( g_s.res[2], h->DevLastCall(), 15 );
		tf_hostage_server::SetForcedRoll( -1.0f );
		Finish( name, !strcmp( g_s.res[0], "roll-failed" ) && !strcmp( g_s.res[1], "locked" ) && !g_s.flags && !strcmp( g_s.res[2], "follow" ) && h->Following(),
			"t=0 roll 0.99: %s (lock %.1f s); t=4.0 roll 0.00: %s following=%d; t=5.1 roll 0.00: %s following=%d", g_s.res[0], g_s.hp0, g_s.res[1], g_s.flags, g_s.res[2], h->Following() ? 1 : 0 );
		return;
	}
	if( !strcmp( name, "gunfight-coward" ))
	{
		const float now = gpGlobals->time;
		const Vector fightEye = g_s.spot;
		if( g_s.step == 0 )
		{
			g_s.hp0 = h->pev->origin.x;	// where it stood
			g_s.sx = h->pev->origin;
			g_s.step = 1;
			g_s.n = 0;
		}
		if( g_s.step == 1 )
		{
			tf_hostage_server::NoteShot( fightEye );	// a gunfight 8 m away: a shot and its impact, five times 0.3 s apart
			tf_hostage_server::NoteImpact( h->pev->origin + Vector( 0, 0, 30 ) + ( fightEye - h->pev->origin ).Normalize() * -96.0f );
			if( ++g_s.n >= 5 )
			{
				g_s.step = 2;
				g_s.at = now + 1.0f;
			}
			else
				g_s.at = now + 0.3f;
			return;
		}
		if( g_s.step == 2 )
		{
			snprintf( g_s.note, sizeof( g_s.note ), "after 1 s: state=%s cowering=%d", CNpcHostage::StateName( h->GetState()), h->Cowering() ? 1 : 0 );
			g_s.which = h->Cowering() ? 1 : 0;
			g_s.step = 3;
			g_s.at = now + 7.0f;
			return;
		}
		if( g_s.step == 3 )
		{
			TraceResult tr;
			UTIL_TraceLine( h->DevFightPos() + Vector( 0, 0, 48 ), h->CoverGoal() + Vector( 0, 0, 36 ), ignore_monsters, ignore_glass, nullptr, &tr );	// the rule of the cover pick: the fight position + 48 u to the spot + 36 u
			g_s.flags = tr.flFraction < 1.0f ? 1 : 0;	// hidden from the fight
			g_s.hp1 = ( h->pev->origin - g_s.sx ).Length();
			snprintf( g_s.note + strlen( g_s.note ), sizeof( g_s.note ) - strlen( g_s.note ), "; at cover: state=%s hasCover=%d moved=%.0f u hidden=%d", CNpcHostage::StateName( h->GetState()), h->HasCoverGoal() ? 1 : 0, g_s.hp1, g_s.flags );
			g_s.which |= ( h->GetState() == CNpcHostage::State::Cowering && h->HasCoverGoal() && g_s.flags && g_s.hp1 < 15.0f * tf_hostage_rules::kInchesPerMeter + 40.0f && g_s.hp1 > 40.0f ) ? 2 : 0;
			if( !Place( sf, h, 1.7f * tf_hostage_rules::kInchesPerMeter, 100.0f ))
			{
				Finish( name, false, "%s; no spot for the call", g_s.note );
				return;
			}
			g_s.step = 4;
			g_s.at = now + 0.5f;
			return;
		}
		if( g_s.step == 4 )
		{
			tf_hostage_server::SetForcedRoll( 0.99f );
			h->Call( sf, true );
			tf_hostage_server::SetForcedRoll( -1.0f );
			strncpy( g_s.res[0], h->DevLastCall(), 15 );
			g_s.step = 5;
			g_s.at = now + 2.0f;
			return;
		}
		Finish( name, g_s.which == 3 && !strcmp( g_s.res[0], "follow" ) && h->Following() && !h->Cowering(), "%s; Use at 1.7 m: %s, then following=%d cowering=%d", g_s.note, g_s.res[0], h->Following() ? 1 : 0, h->Cowering() ? 1 : 0 );
		return;
	}
	if( !strcmp( name, "gunfight-neutral" ))
	{
		const float now = gpGlobals->time;
		CBasePlayer *sf2 = g_s.sf2 ? (CBasePlayer *)(CBaseEntity *)g_s.sf2 : nullptr;
		const Vector fightEye = g_s.spot;
		if( g_s.step == 0 )
		{
			h->Call( sf, true );	// the forced roll 0 (and 1.7 m anyway)
			g_s.which = h->Following() ? 1 : 0;
			g_s.step = 1;
			g_s.n = 0;
			g_s.at = now + 0.6f;
			return;
		}
		if( g_s.step == 1 )
		{
			tf_hostage_server::NoteShot( fightEye );
			tf_hostage_server::NoteImpact( fightEye + Vector( 0, 0, -20 ));
			if( ++g_s.n >= 4 )
			{
				g_s.t0 = now;
				g_s.step = 2;
				g_s.at = now + 0.4f;
			}
			else
				g_s.at = now + 0.3f;
			return;
		}
		if( g_s.step == 2 )
		{
			g_s.flags = h->PausedByFight() && h->GetState() == CNpcHostage::State::Paused ? 1 : 0;
			snprintf( g_s.note, sizeof( g_s.note ), "following=%d, a gunfight 8 m away: state=%s paused=%d move=%s", g_s.which, CNpcHostage::StateName( h->GetState()), h->PausedByFight() ? 1 : 0, tf_hostage_rules::FollowMoveName( h->CurrentMove()));
			if( sf2 && Place( sf2, h, 10.0f * tf_hostage_rules::kInchesPerMeter, 200.0f ))
			{
				tf_hostage_server::NoteShot( fightEye );	// the fight goes on while the second member calls
				tf_hostage_server::SetForcedRoll( 0.0f );
				h->Call( sf2, true );
				tf_hostage_server::SetForcedRoll( -1.0f );
				strncpy( g_s.res[0], h->DevLastCall(), 15 );
				g_s.t0 = now;
			}
			else
				strncpy( g_s.res[0], "(no caller)", 15 );
			g_s.step = 3;
			g_s.at = now + 5.0f;
			return;
		}
		Finish( name, g_s.which == 1 && g_s.flags == 1 && !strcmp( g_s.res[0], "gunfight" ) && h->Following() && !h->PausedByFight() && h->GetState() == CNpcHostage::State::Following,
			"%s; a call during it: %s; 5 s later: state=%s paused=%d", g_s.note, g_s.res[0], CNpcHostage::StateName( h->GetState()), h->PausedByFight() ? 1 : 0 );
		return;
	}
	if( !strcmp( name, "leader-dead" ))
	{
		const float now = gpGlobals->time;
		if( g_s.step == 0 )
		{
			h->Call( sf, true );
			g_s.which = h->Following() ? 1 : 0;
			g_s.step = 1;
			g_s.at = now + 1.0f;
			return;
		}
		if( g_s.step == 1 )
		{
			sf->pev->flags &= ~FL_GODMODE;
			sf->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 1000.0f, DMG_BULLET );
			g_s.sx = h->pev->origin;
			g_s.step = 2;
			g_s.at = now + 0.6f;
			return;
		}
		const float moved = ( h->pev->origin - g_s.sx ).Length();
		// P15cq.5 (H70 to H72, approved H80): the hostage is Lost and acts by its trait (the lost-<trait> stages show the plans); it no longer just stays
		Finish( name, g_s.which == 1 && !sf->IsAlive() && !h->Following() && h->ControlNow() == tf_hostage_control::Control::Lost && h->DevLostActive(),
			"followed=%d, the leader died: following=%d control=%s lost-plan=%d move=%s state=%s moved=%.0f u in 0.6 s", g_s.which, h->Following() ? 1 : 0, tf_hostage_control::ControlName( h->ControlNow()), h->DevLostActive() ? 1 : 0, tf_hostage_rules::FollowMoveName( h->CurrentMove()), CNpcHostage::StateName( h->GetState()), moved );
		return;
	}
	if( !strcmp( name, "lead" ))
	{
		const float now = gpGlobals->time;
		if( g_s.step == 0 )
		{
			h->Call( sf, true );
			g_s.which = h->Following() ? 1 : 0;
			g_s.hp0 = sf->pev->frags;
			// P15cm.9: the leader of this stage is moved from node to node and never touches a door; a door that opens when a player walks into it is opened and kept open (the no-auto-return flag), as the leader of a
			// real round has opened it for the hostages behind him (a hostage cannot open a door)
			for( const char *cls : { "func_door", "func_door_rotating" } )
				for( CBaseEntity *d = nullptr; ( d = UTIL_FindEntityByClassname( d, cls )) != nullptr; )
					if( tf_navmesh_world::WalkThroughDoor( d->edict()))
					{
						d->pev->spawnflags |= 32;		// SF_DOOR_NO_AUTO_RETURN
						d->Use( sf, sf, USE_ON, 1.0f );
					}
			CTfBot *b = tf_bot_manager::Find( sf->entindex());
			Vector zc;
			int node = -1, from = -1, stageUsed = -1;
			g_leadCount = g_leadIdx = 0;
			g_leadHasFinal = false;
			if( b && tf_hostage_server::ZoneCentre( 0, zc ) && tf_nav_world::Loaded())
			{
				// a human leads along a way the hostage can walk: the leader walks the route the hostage's own search finds (walk and run links, no kNodeNoHostage node), node by node.
				// P15cm.9: the goal is chosen as the bot does (P15cm.7c / 7d): the stages deep, inside, approach (a zone with no node inside: a node with a clear straight walk to the middle) and inside-any
				from = tf_nav_world::NearestReachableNode( h->FeetPos(), tf_hostage_rules::kAbilityHostage, h->edict());
				static unsigned char goalFlags[tf_nav::kMaxNodes];
				static int goalZone[tf_nav::kMaxNodes];
				g_s.note[0] = 0;
				for( int stage = 0; stage < tf_hostage_server::kStageCount && from >= 0 && node < 0; stage++ )
				{
					const int goals = tf_hostage_server::MarkZoneGoals( goalFlags, goalZone, tf_nav::kMaxNodes, stage < tf_hostage_server::kStageInsideAny ? from : -1, stage, now );
					if( goals <= 0 )
					{
						snprintf( g_s.note + strlen( g_s.note ), sizeof( g_s.note ) - strlen( g_s.note ), " stage%d:no-goals", stage );
						continue;
					}
					tf_nav::Path *p = new tf_nav::Path();
					tf_nav_world::ResetSearchBudget();
					const tf_nav::SearchResult sr = tf_nav_world::FindPathToAny( from, goalFlags, tf_hostage_rules::kAbilityHostage, nullptr, now, *p, h->DevLinkCost());
					snprintf( g_s.note + strlen( g_s.note ), sizeof( g_s.note ) - strlen( g_s.note ), " stage%d:%d-goals-%s", stage, goals, tf_nav::SearchResultName( sr ));
					if( sr == tf_nav::SearchResult::Found && p->count > 1 )
					{
						g_leadCount = 0;
						for( int i = 0; i < p->count && i < 1024; i++ )
							g_leadRoute[g_leadCount++] = p->nodes[i];
						node = p->nodes[p->count - 1];
						stageUsed = stage;
						if( stage == tf_hostage_server::kStageApproach && goalZone[node] >= 0 )
						{
							// as the bot does: the spot in the box on the side away from the approach node, so the hostages behind him are inside too
							Vector zp;
							if( tf_hostage_server::ZonePoint( goalZone[node], zp ))
							{
								const Vector fl = tf_nav_world::ToVector( tf_nav_world::Graph().At( node ).floor );
								const float mid[3] = { zp.x, zp.y, zp.z }, toward[2] = { fl.x - zp.x, fl.y - zp.y };
								float spot[3];
								tf_hostage_rules::ApproachSpot( mid, toward, tf_hostage_server::ZoneHalfWidth( goalZone[node] ), spot );
								g_leadFinal = Vector( spot[0], spot[1], spot[2] + 36.0f );
								g_leadHasFinal = true;
							}
						}
					}
					delete p;
				}
			}
			if( !g_s.which || !b || node < 0 || g_leadCount < 2 )
			{
				Finish( name, false, "followed=%d bot=%d from-node=%d goal-node=%d (stage %d) route-nodes=%d:%s", g_s.which, b ? 1 : 0, from, node, stageUsed, g_leadCount, g_s.note );
				return;
			}
			g_leadIdx = 1;
			ALERT( at_console, "TFHOSTAGETEST %s lead: the leader walks %d waypoints from node %d to the zone node %d (stage %d%s)\n", SpMp(), g_leadCount, from, node, stageUsed, g_leadHasFinal ? ", then off the graph to the zone point" : "" );
			g_s.t0 = now;
			g_s.hp1 = now;
			g_s.step = 1;
			g_s.at = now + 0.5f;
			return;
		}
		CBaseEntity *e = g_s.hostage;
		const bool gone = !e || ( e->pev->flags & FL_KILLME ) || e->pev->deadflag != DEAD_NO;
		const bool rescued = gone && tf_hostage_server::Counts().rescued > 0;
		if( !rescued && now - g_s.t0 < 150.0f && !( gone && !rescued ))
		{
			g_s.at = now;	// the leader moves every frame
			CNpcHostage *lh = dynamic_cast<CNpcHostage *>( e );
			if( g_leadIdx >= g_leadCount && g_leadHasFinal )
			{
				// the last stretch off the graph: straight to the spot in the zone box at a man's run
				Vector d = g_leadFinal - sf->pev->origin;
				const float flat = sqrtf( d.x * d.x + d.y * d.y ), step = 147.5f * gpGlobals->frametime;
				if( flat <= step )
				{
					UTIL_SetOrigin( sf, g_leadFinal );
					g_leadHasFinal = false;
					sf->pev->velocity = g_vecZero;
				}
				else
				{
					UTIL_SetOrigin( sf, sf->pev->origin + Vector( d.x / flat * step, d.y / flat * step, d.z / flat * step ));
					sf->pev->velocity = Vector( d.x / flat * 147.5f, d.y / flat * 147.5f, 0.0f );
				}
			}
			if( lh )
			{
				const bool behind = lh->TrailLag() > tf_hostage_rules::kInchesPerMeter;
				if( !behind || ( lh->pev->origin - g_leadStillAt ).Length() >= 16.0f || !g_leadStillOn )
				{
					g_leadStillAt = lh->pev->origin;
					g_leadStillSince = now;
					g_leadStillOn = true;
				}
				else if( now - g_leadStillSince > g_leadStillMax )
					g_leadStillMax = now - g_leadStillSince;
			}
			if( g_leadPutWp >= 0 && g_leadIdx >= g_leadPutWp && lh )
			{
				const bool put = PutHostage( lh, g_leadPutAt );
				ALERT( at_console, "TFHOSTAGETEST lead put: the hostage is put at (%.0f %.0f %.0f): %s\n", g_leadPutAt.x, g_leadPutAt.y, g_leadPutAt.z, put ? "ok" : "no room" );
				g_leadPutWp = -1;
			}
			if( g_leadIdx < g_leadCount )
			{
				// the leader walks the route at a man's run (147.5 u/s), node by node, as a human would lead: no bot AI, the bot is paused
				const tf_nav::Graph &gr = tf_nav_world::Graph();
				const Vector nf = tf_nav_world::ToVector( gr.At( g_leadRoute[g_leadIdx] ).floor ) + Vector( 0, 0, 36.0f );
				Vector d = nf - sf->pev->origin;
				const float flat = sqrtf( d.x * d.x + d.y * d.y ), step = 147.5f * gpGlobals->frametime;
				if( flat <= step )
				{
					UTIL_SetOrigin( sf, nf );
					g_leadIdx++;
				}
				else
				{
					const Vector org = sf->pev->origin + Vector( d.x / flat * step, d.y / flat * step, d.z / flat * step );
					UTIL_SetOrigin( sf, org );
					sf->pev->velocity = Vector( d.x / flat * 147.5f, d.y / flat * 147.5f, 0.0f );
					const float yaw = atan2f( d.y, d.x ) * kRad2Deg;
					sf->pev->angles = sf->pev->v_angle = Vector( 0, yaw, 0 );
					sf->pev->fixangle = 1;
					if( CTfBot *lb = tf_bot_manager::Find( sf->entindex()))
						lb->SetView( yaw );
				}
				if( g_leadIdx >= g_leadCount )
					sf->pev->velocity = g_vecZero;
			}
			if( g_leadIdx >= g_leadCount && !g_leadHasFinal )
			{
				// P15ct.10: the route ended (the last spot of the route can be at the edge of a rescue zone box that is smaller than the file: the first follower stands 1.5 m behind him): after 5 s with nobody rescued he walks on
				// toward the zone's middle 24 u a second, as a bot does (kZoneStandDist, 28 u), so the file ends inside the box
				if( g_leadDoneAt < 0.0f )
					g_leadDoneAt = now;
				Vector zc;
				if( now - g_leadDoneAt >= 5.0f && now >= g_leadPushAt && tf_hostage_server::ZoneCentre( 0, zc ))
				{
					g_leadPushAt = now + 1.0f;
					Vector d( zc.x - sf->pev->origin.x, zc.y - sf->pev->origin.y, 0.0f );
					const float len = d.Length();
					if( len > 28.0f )
					{
						const float step = fminf( 24.0f, len - 28.0f );
						UTIL_SetOrigin( sf, sf->pev->origin + d * ( step / len ));
						ALERT( at_console, "TFHOSTAGETEST lead: the leader walks on toward the zone's middle (%.0f u left)\n", len - step );
					}
				}
			}
			if( now - g_s.hp1 >= 5.0f )
			{
				g_s.hp1 = now;
				ALERT( at_console, "TFHOSTAGETEST %s lead: ... %.0f s: waypoint %d of %d, hostage at (%.0f %.0f %.0f) state=%s move=%s, leader at (%.0f %.0f %.0f), %.1f m apart, leader %.1f m from the zone\n", SpMp(), now - g_s.t0, g_leadIdx, g_leadCount, e->pev->origin.x, e->pev->origin.y,
					e->pev->origin.z, lh ? CNpcHostage::StateName( lh->GetState()) : "?", lh ? tf_hostage_rules::FollowMoveName( lh->CurrentMove()) : "?", sf->pev->origin.x, sf->pev->origin.y, sf->pev->origin.z,
					( e->pev->origin - sf->pev->origin ).Length() / tf_hostage_rules::kInchesPerMeter, tf_hostage_server::ZoneDistance( sf->pev->origin ) / tf_hostage_rules::kInchesPerMeter );
			}
			return;
		}
		const tf_round_rules::HostageCounts c = tf_hostage_server::Counts();
		// P15ct.10: a hostage put at a place it once stalled at (lead put ...) must never stand still for more than 6 s while it is behind its place (the ladder starts a new attempt every 3 s)
		const bool stillOk = !g_leadPutUsed || ( g_leadPutWp == -1 && g_leadStillMax <= 6.0f );
		Finish( name, rescued && sf->pev->frags >= g_s.hp0 + 1.0f && stillOk, "rescued=%d after %.1f s, the leader's frags %.0f -> %.0f, rescued-count=%d alive=%d, longest still behind its place %.1f s (limit 6 s)", rescued ? 1 : 0, now - g_s.t0, g_s.hp0, sf->pev->frags, c.rescued, c.alive, g_leadStillMax );
		if( rescued )
		{
			// the other hostages of the map are sent to the zone by their own leader (the rescue of every hostage ends the round): the same frame-by-frame rule, shortened for the test
			Vector zc;
			CBaseEntity *rest[tf_hostage_server::kMaxRecords];
			const int n = tf_hostage_server::HostageEntities( rest, tf_hostage_server::kMaxRecords );
			if( n > 0 && tf_hostage_server::ZoneCentre( 0, zc ))
				ALERT( at_console, "TFHOSTAGETEST %s lead: the other %d hostage(s) are sent to the zone to end the round\n", SpMp(), n );
			for( int i = 0; i < n; i++ )
				if( CNpcHostage *o = dynamic_cast<CNpcHostage *>( rest[i] ))
				{
					o->SetLeader( sf );
					UTIL_SetOrigin( o, zc );
				}
		}
		return;
	}
	if( !strcmp( name, "cull" ))
	{
		const float now = gpGlobals->time;
		CBasePlayer *host = g_s.host ? (CBasePlayer *)(CBaseEntity *)g_s.host : nullptr;
		if( !host )
		{
			Finish( name, false, "no human host" );
			return;
		}
		if( g_s.step == 0 )
		{
			h->Call( sf, true );
			g_s.which = h->Following() ? 1 : 0;
			g_s.step = 1;
			g_s.at = now + 0.3f;
			return;
		}
		const int hostIdx = host->entindex(), ent = h->entindex();
		if( g_s.step == 1 )
		{
			// the host stands where a wall hides the following hostage (6 to 24 m), looking toward it
			const Vector c = h->pev->origin + Vector( 0, 0, 30 );
			bool placed = false;
			for( int r = 0; r < 18 && !placed; r++ )
				for( int k = 0; k < 72 && !placed; k++ )
				{
					const float dist = ( 6.0f + r ) * tf_hostage_rules::kInchesPerMeter, a = k * 5.0f / kRad2Deg;
					Vector o;
					if( !FloorSpot( h->pev->origin + Vector( cosf( a ), sinf( a ), 0 ) * dist, host, o ))
						continue;
					// hidden: no line from the eye (and from 24 u to each side of it) to the hostage's feet, centre and head
					const Vector eye = o + host->pev->view_ofs;
					const Vector fwd = ( c - eye ).Normalize(), side( -fwd.y, fwd.x, 0.0f );
					bool hidden = true;
					for( int vs = -1; vs <= 1 && hidden; vs++ )
						for( int ts = 0; ts < 3 && hidden; ts++ )
						{
							TraceResult tr2;
							UTIL_TraceLine( eye + side * ( 24.0f * vs ), h->pev->origin + Vector( 0, 0, ts == 0 ? 4.0f : ( ts == 1 ? 30.0f : 58.0f )), ignore_monsters, ignore_glass, nullptr, &tr2 );
							hidden = tr2.flFraction < 1.0f;
						}
					if( !hidden )
						continue;
					UTIL_SetOrigin( host, o );
					host->pev->velocity = g_vecZero;
					const Vector to = c - ( o + host->pev->view_ofs );
					host->pev->angles = host->pev->v_angle = Vector( 0, atan2f( to.y, to.x ) * kRad2Deg, 0 );
					host->pev->fixangle = 1;
					g_s.sx = o;
					placed = true;
				}
			if( !placed )
			{
				Finish( name, false, "no spot hidden from the hostage" );
				return;
			}
			g_s.step = 2;
			g_s.at = now + 1.2f;
			return;
		}
		if( g_s.step == 2 )
		{
			g_s.flags = tf_occlusion_last( hostIdx, ent );
			snprintf( g_s.note, sizeof( g_s.note ), "behind a wall (host at (%.0f %.0f %.0f), %.1f m): following hostage decision=%s", g_s.sx.x, g_s.sx.y, g_s.sx.z, ( g_s.sx - h->pev->origin ).Length() / tf_hostage_rules::kInchesPerMeter,
				g_s.flags == 0 ? "culled" : ( g_s.flags == 1 ? "shadow-only" : ( g_s.flags == 2 ? "sent" : "never decided" )));
			// the same hostage in the open: the host looks at it from 6 m
			if( !Place( host, h, 6.0f * tf_hostage_rules::kInchesPerMeter, 20.0f ))
			{
				Finish( name, false, "%s; no open spot", g_s.note );
				return;
			}
			g_s.step = 3;
			g_s.at = now + 1.0f;
			return;
		}
		const int open = tf_occlusion_last( hostIdx, ent );
		// the hostage that follows nobody: class 0, never decided (always sent)
		int idle = -2;
		CBaseEntity *rest[tf_hostage_server::kMaxRecords];
		const int n = tf_hostage_server::HostageEntities( rest, tf_hostage_server::kMaxRecords );
		for( int i = 0; i < n; i++ )
			if( rest[i] != h && !( (CNpcHostage *)rest[i] )->Following() )
				idle = tf_occlusion_last( hostIdx, rest[i]->entindex());
		Finish( name, g_s.which == 1 && g_s.flags == 0 && open == 2, "%s; in the open (6 m): %s; a hostage that follows nobody: %s", g_s.note, open == 2 ? "sent" : ( open == 0 ? "culled" : "other" ),
			idle == -2 ? "(none)" : ( idle == -1 ? "class 0, never decided = always sent" : "decided (should not)" ));
		return;
	}
	if( !strcmp( name, "doorway" ))
	{
		const float now = gpGlobals->time;
		if( g_s.step == 0 )
		{
			h->Call( sf, true );
			g_s.which = h->Following() ? 1 : 0;
			g_s.step = 1;
			g_s.t0 = now + 1.0f;
			g_s.at = now + 1.0f;
			return;
		}
		if( g_s.step == 1 )
		{
			// the leader walks into the hostage: 30 u in front of it, at 120 u/s toward it, every frame for 1.5 s
			Vector dir = sf->pev->origin - h->pev->origin;
			dir.z = 0.0f;
			if( dir.Length() < 1.0f )
				dir = Vector( 1, 0, 0 );
			dir = dir.Normalize();
			// P15cq.2a: along an axis, so the two standing hulls (32 u wide, 30 u apart) never overlap on a diagonal: the hostage's side trace would start inside the leader and find no free side
			dir = fabsf( dir.x ) >= fabsf( dir.y ) ? Vector( dir.x < 0.0f ? -1.0f : 1.0f, 0, 0 ) : Vector( 0, dir.y < 0.0f ? -1.0f : 1.0f, 0 );
			if( g_s.n == 0 )
			{
				g_s.sx = h->pev->origin;
				g_s.spot = dir;
			}
			g_s.n++;
			Vector at = h->pev->origin + g_s.spot * 30.0f;
			at.z = sf->pev->origin.z;
			UTIL_SetOrigin( sf, at );
			sf->pev->velocity = g_s.spot * -120.0f;
			if( now - g_s.t0 < 1.5f )
			{
				g_s.at = now;
				return;
			}
			g_s.step = 2;
		}
		const float moved = ( h->pev->origin - g_s.sx ).Length();
		const Vector side = h->pev->origin - g_s.sx;
		const float lateral = fabsf( side.x * -g_s.spot.y + side.y * g_s.spot.x );	// along the direction at right angles to the leader's line
		Finish( name, g_s.which == 1 && lateral >= 20.0f, "followed=%d, the leader walked into it: it moved %.0f u, %.0f u of it to the side (a 32 u step-aside); leader speed (%.0f %.0f) at (%.0f %.0f) hostage at (%.0f %.0f)", g_s.which, moved, lateral, sf->pev->velocity.x, sf->pev->velocity.y, sf->pev->origin.x, sf->pev->origin.y, h->pev->origin.x, h->pev->origin.y );
		return;
	}
	if( !strcmp( name, "real-shot" ))
	{
		const float now = gpGlobals->time;
		if( g_s.step == 0 )
		{
			// three real bullets through the shared bullet loop (TF_FireBullets), 25 degrees to the side of the hostage so they land in the wall or the floor
			g_s.flags = tf_hostage_server::FightMarkCount();
			Vector ang = sf->pev->v_angle;
			ang.y += 25.0f;
			for( int i = 0; i < 3; i++ )
				TF_FireBullets( sf, 1, sf->EyePosition(), matrix3x3( ang ), 2048.0f, 0.0f, BULLET_PLAYER_9MM_GLOCK18, (uint32_t)RANDOM_LONG( 1, 0x7fffffff ), 0, nullptr );
			g_s.n = tf_hostage_server::FightMarkCount() - g_s.flags;
			g_s.step = 1;
			g_s.at = now + 1.0f;
			return;
		}
		Finish( name, g_s.n >= 6 && h->Cowering(), "3 real bullets 8 m away: %d marks logged (3 shots + their impacts), the coward: state=%s cowering=%d hasCover=%d", g_s.n, CNpcHostage::StateName( h->GetState()), h->Cowering() ? 1 : 0, h->HasCoverGoal() ? 1 : 0 );
		return;
	}
	if( !strcmp( name, "death-floor" ))
	{
		CBaseEntity *e = g_s.hostage;
		CNpcHostage *dead = e ? dynamic_cast<CNpcHostage *>( e ) : nullptr;
		if( !dead )
		{
			Finish( name, false, "the corpse is gone" );
			return;
		}
		const float rest = dead->DevRestClearance();
		const float floorZ = FloorZ( dead->pev->origin + Vector( 0, 0, 8 ));
		const bool roleOk = dead->DevDeathRole() == g_s.wantRole;
		if( g_s.flags == 7 )
			if( CBasePlayer *host = HumanHost())
			{
				Place( host, dead, 110.0f, 90.0f );		// the side view of the corpse for the screenshot, the view aimed at the body
				const Vector to = dead->pev->origin - ( host->pev->origin + host->pev->view_ofs );
				host->pev->v_angle = host->pev->angles = Vector( -atan2f( to.z, sqrtf( to.x * to.x + to.y * to.y )) * kRad2Deg, atan2f( to.y, to.x ) * kRad2Deg, 0 );
				host->pev->fixangle = 1;
			}
		Finish( name, dead->pev->deadflag != DEAD_NO && rest > -2.5f && rest < 2.5f && roleOk, "case=%s deadflag=%d rest-clearance=%.2f origin-z-above-floor=%.1f death-role=%s (wanted %s) sequence=%d model=%s (TFNPC corpse lines above)", g_s.note, dead->pev->deadflag, rest, dead->pev->origin.z - floorZ,
			tf_hostage_rules::SeqRoleName( (tf_hostage_rules::Seq)dead->DevDeathRole()), tf_hostage_rules::SeqRoleName( (tf_hostage_rules::Seq)g_s.wantRole ), dead->pev->sequence, dead->DevModelInUse());
		return;
	}
}

namespace
{
EHANDLE g_memKiller;	// the player of the last mem-lastkill stage (mem-weapons-* checks him)

CBasePlayer *PlayerByKey( const tf_hostage_memory::PlayerKey &k )
{
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && tf_hostage_memory::SameKey( k, tf_hostage_server::KeyOf( p )))
			return p;
	}
	return nullptr;
}


// the HUD slot counts and the class names a player carries
void ItemsOf( CBasePlayer *p, char *out, int size, int slotCount[4] )
{
	out[0] = 0;
	slotCount[0] = slotCount[1] = slotCount[2] = slotCount[3] = 0;
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = p->m_rgpPlayerItems[t]; it; it = it->m_pNext )
		{
			const int s = CBaseWeaponContext::ItemInfoArray[it->iWeaponID()].iSlot;
			if( s >= 0 && s < 4 )
				slotCount[s]++;
			if( out[0] )
				strncat( out, ",", size - strlen( out ) - 1 );
			strncat( out, STRING( it->pev->classname ), size - strlen( out ) - 1 );
		}
}

int LivingHostages( void )
{
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	return tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
}

// P15cm.4: the memory stages (one TFHOSTAGETEST line each; the rounds between them are the script's: tf_test_hostage mem-end starts the next one)
bool RunMemory( const char *what )
{
	using namespace tf_hostage_memory;
	const float m = tf_hostage_rules::kInchesPerMeter;
	const MapMemory &mem = tf_hostage_server::Memory();
	if( !strcmp( what, "mem-status" ) || !strcmp( what, "mem-status-empty" ))
	{
		const bool empty = mem.nSfKillers == 0 && mem.followingDeaths == 0 && mem.nPenalised == 0;
		Line( what, !strcmp( what, "mem-status" ) || empty, "killers=%d followingDeaths=%d penalised=%d obey(neutral)=%.0f obey(brave)=%.0f", mem.nSfKillers, mem.followingDeaths, mem.nPenalised,
			tf_hostage_memory::ObeyChance( tf_hostage_rules::Trait::Neutral, mem.followingDeaths ), tf_hostage_memory::ObeyChance( tf_hostage_rules::Trait::Brave, mem.followingDeaths ));
		tf_hostage_server::PrintMemory();
		return true;
	}
	Prepare();
	if( !strcmp( what, "mem-sfkill" ) || !strcmp( what, "mem-rebelkill" ))
	{
		const bool reb = !strcmp( what, "mem-rebelkill" );
		CBasePlayer *k = BotOfTeam( reb ? tf_teams::Team::Rebel : tf_teams::Team::SpecialForce );
		CNpcHostage *h = HostageN( 0 );
		if( !k || !h || LivingHostages() < 2 )
		{
			Line( what, false, "needs a %s bot, and two living hostages (the round must go on)", reb ? "Rebel" : "Special Force" );
			return true;
		}
		const int n0 = mem.nSfKillers, d0 = mem.followingDeaths;
		const float f0 = k->pev->frags;
		const bool already = IsSfKiller( mem, tf_hostage_server::KeyOf( k ));
		h->TakeDamage( k->pev, k->pev, 1000.0f, DMG_BULLET );
		const int want = reb ? n0 : ( already ? n0 : n0 + 1 );
		Line( what, mem.nSfKillers == want && fabsf( k->pev->frags - ( f0 - 1.0f )) < 0.01f && mem.followingDeaths == d0, "killer=%s team=%s remembered-before=%d killers %d->%d frags %.0f->%.0f followingDeaths %d->%d",
			STRING( k->pev->netname ), reb ? "rebel" : "sf", already ? 1 : 0, n0, mem.nSfKillers, f0, k->pev->frags, d0, mem.followingDeaths );
		return true;
	}
	if( !strcmp( what, "mem-followkill" ))
	{
		CBasePlayer *sf = BotOfTeam( tf_teams::Team::SpecialForce );
		const int alive = LivingHostages();
		const int kills = alive >= 3 ? 2 : ( alive >= 2 ? 1 : 0 );
		if( !sf || kills == 0 )
		{
			Line( what, false, "needs a Special Force bot and at least two living hostages" );
			return true;
		}
		const int d0 = mem.followingDeaths, n0 = mem.nSfKillers;
		for( int i = 0; i < kills; i++ )
		{
			CNpcHostage *h = HostageN( 0 );
			h->SetLeader( sf );	// it follows him ...
			h->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 1000.0f, DMG_BULLET );	// ... and the world kills it
		}
		Line( what, mem.followingDeaths == d0 + kills && mem.nSfKillers == n0, "%d following hostages killed by the world: followingDeaths %d->%d, killers %d->%d, next round obey(neutral)=%.0f obey(brave)=%.0f", kills, d0,
			mem.followingDeaths, n0, mem.nSfKillers, tf_hostage_memory::ObeyChance( tf_hostage_rules::Trait::Neutral, mem.followingDeaths ), tf_hostage_memory::ObeyChance( tf_hostage_rules::Trait::Brave, mem.followingDeaths ));
		return true;
	}
	if( !strcmp( what, "mem-call" ))
	{
		// every living hostage is called by the first remembered killer at 1.7 m (inside the 2 m rule: every trait follows) with a roll that always passes: Refused exactly when it refuses him
		CBasePlayer *caller = mem.nSfKillers > 0 ? PlayerByKey( mem.sfKillers[0] ) : nullptr;
		if( !caller || !caller->IsAlive() || caller->m_tfTeam != tf_teams::Team::SpecialForce )
		{
			Line( what, false, "needs a remembered killer who is a living Special Force player" );
			return true;
		}
		tf_hostage_server::SetForcedRoll( 0.0f );
		int checked = 0, refused = 0, wrong = 0;
		char list[300] = "";
		for( int i = 0; i < 8; i++ )
		{
			CNpcHostage *h = HostageN( i );
			if( !h )
				break;
			h->DevForgetAnnounced();
			h->DevResetCall();
			if( !Place( caller, h, 1.7f * m, 20.0f ))
				continue;
			const bool refuses = h->Refuses( caller );
			h->Call( caller, false );
			const bool isRefused = !strcmp( h->DevLastCall(), "refused" );
			checked++;
			refused += isRefused ? 1 : 0;
			wrong += ( isRefused != refuses || ( !refuses && strcmp( h->DevLastCall(), "follow" ))) ? 1 : 0;
			snprintf( list + strlen( list ), sizeof( list ) - strlen( list ), "%sent%d:%s", i ? " " : "", h->entindex(), h->DevLastCall());
			h->DevResetCall();
		}
		tf_hostage_server::SetForcedRoll( -1.0f );
		Line( what, checked > 0 && wrong == 0, "caller=%s at 1.7 m, roll 0.00: %d of %d hostages refused him [%s]", STRING( caller->pev->netname ), refused, checked, list );
		return true;
	}
	if( !strcmp( what, "mem-obey" ))
	{
		CBasePlayer *sf = BotOfTeam( tf_teams::Team::SpecialForce );
		CNpcHostage *h = HostageN( 0 );
		if( !sf || !h )
		{
			Line( what, false, "needs a Special Force bot and a living hostage" );
			return true;
		}
		static const tf_hostage_rules::Trait kTraits[3] = { tf_hostage_rules::Trait::Neutral, tf_hostage_rules::Trait::Brave, tf_hostage_rules::Trait::Coward };
		bool ok = true;
		char list[400] = "";
		for( int t = 0; t < 3; t++ )
		{
			h->ClearRefused();
			h->DevSetTrait( kTraits[t] );
			const float chance = tf_hostage_memory::ObeyChance( kTraits[t], mem.followingDeaths );
			char res[2][16] = {};
			for( int k = 0; k < 2; k++ )
			{
				h->DevResetCall();
				h->DevForgetAnnounced();
				if( !PlaceClear( sf, h, 10.0f * m, 20.0f ))
				{
					ok = false;
					continue;
				}
				// k 0: a roll just under the chance (it obeys when the chance is above 0), k 1: just above it
				const float roll = k == 0 ? ( chance - 0.5f ) / 100.0f : ( chance + 0.5f ) / 100.0f;
				tf_hostage_server::SetForcedRoll( roll < 0.0f ? 0.0f : ( roll > 0.99999f ? 0.99999f : roll ));
				h->Call( sf, false );
				strncpy( res[k], h->DevLastCall(), sizeof( res[k] ) - 1 );
				h->DevResetCall();
			}
			const bool expectUnder = chance > 0.0f;	// a coward (0 %) yields at 10 m whatever the roll
			ok = ok && ( expectUnder ? !strcmp( res[0], "follow" ) : !strcmp( res[0], "yield" )) && ( expectUnder ? !strcmp( res[1], "roll-failed" ) : !strcmp( res[1], "yield" ));
			snprintf( list + strlen( list ), sizeof( list ) - strlen( list ), "%s%s chance=%.0f (roll just under: %s, just over: %s)", t ? "; " : "", tf_hostage_rules::TraitName( kTraits[t] ), chance, res[0], res[1] );
		}
		tf_hostage_server::SetForcedRoll( -1.0f );
		Line( what, ok, "followingDeaths=%d: %s", mem.followingDeaths, list );
		return true;
	}
	if( !strcmp( what, "mem-crowd" ))
	{
		// P15cm.9 (test build): the crowd of cs_italy: every hostage that refuses the remembered SF killer is put in a ring 1.5 m around the first one, the player stands 2 m from it; 45 s later the
		// stage counts the walks (tf_hostage_memory::kBackAwayMaxTries each), the walkers and the closest pair
		CBasePlayer *caller = mem.nSfKillers > 0 ? PlayerByKey( mem.sfKillers[0] ) : nullptr;
		if( !caller || !caller->IsAlive() || caller->m_tfTeam != tf_teams::Team::SpecialForce )
		{
			Line( what, false, "needs a remembered killer who is a living Special Force player" );
			return true;
		}
		CNpcHostage *first = nullptr;
		int n = 0;
		for( int i = 0; i < 8; i++ )
		{
			CNpcHostage *c = HostageN( i );
			if( !c || !c->Refuses( caller ))
				continue;
			c->DevForgetAnnounced();
			if( !first )
			{
				first = c;
				++n;
				continue;
			}
			Vector o;
			bool put = false;
			for( int k = 0; k < 24 && !put; k++ )
			{
				const float a = ( 360.0f / 24.0f * k + n * 70.0f ) / kRad2Deg;
				const float r = ( 1.2f + 0.1f * n ) * m;
				if( FloorSpot( first->pev->origin + Vector( cosf( a ), sinf( a ), 0 ) * r, caller, o ))
				{
					bool free = true;
					for( int j = 0; j < 8 && free; j++ )
					{
						CNpcHostage *q = HostageN( j );
						if( q && q != c && ( q->pev->origin - o ).Length2D() < 30.0f )
							free = false;
					}
					if( free )
					{
						UTIL_SetOrigin( c, o );
						c->pev->velocity = g_vecZero;
						put = true;
					}
				}
			}
			if( put )
				++n;
		}
		if( !first || n < 2 )
		{
			Line( what, false, "needs at least two hostages that refuse %s (tf_dev_hostage_memroll 0 before the round start makes them all refuse): %d", STRING( caller->pev->netname ), n );
			return true;
		}
		Hold( caller, "knife" );
		if( !Place( caller, first, 2.0f * m, 20.0f ))
		{
			Line( what, false, "no clear spot 2 m from the first hostage" );
			return true;
		}
		Begin( what, 45.0f );
		g_s.hostage = first;
		g_s.sf = caller;
		{
			float closest0 = 1e9f;
			for( int i = 0; i < 8; i++ )
				for( int j = i + 1; j < 8; j++ )
				{
					CNpcHostage *a = HostageN( i ), *b2 = HostageN( j );
					if( a && b2 && a->Refuses( caller ) && b2->Refuses( caller ))
						closest0 = fminf( closest0, ( a->pev->origin - b2->pev->origin ).Length2D());
				}
			g_s.hp0 = closest0 > 1e8f ? 0.0f : closest0;		// the closest pair when the stage starts
		}
		ALERT( at_console, "TFHOSTAGETEST %s mem-crowd: %d refusing hostages put in a ring around the first, %s stands 2 m from it\n", SpMp(), n, STRING( caller->pev->netname ));
		return true;
	}
	if( !strcmp( what, "mem-backaway" ))
	{
		CBasePlayer *caller = mem.nSfKillers > 0 ? PlayerByKey( mem.sfKillers[0] ) : nullptr;
		if( !caller || !caller->IsAlive() || caller->m_tfTeam != tf_teams::Team::SpecialForce )
		{
			Line( what, false, "needs a remembered killer who is a living Special Force player" );
			return true;
		}
		CNpcHostage *h = nullptr;
		for( int i = 0; i < 8 && !h; i++ )
		{
			CNpcHostage *c = HostageN( i );
			if( c && c->Refuses( caller ))
				h = c;
		}
		if( !h )
		{
			Line( what, false, "no living hostage refuses %s this round (tf_dev_hostage_memroll 0 before the round start makes them all refuse)", STRING( caller->pev->netname ));
			return true;
		}
		h->DevForgetAnnounced();
		Hold( caller, "knife" );
		if( !Place( caller, h, 3.0f * m, 20.0f ))
		{
			Line( what, false, "no clear spot 3 m from the hostage" );
			return true;
		}
		Begin( what, 3.5f );		// P15cm.9: 3.5 s: the first walk (3 m, the route search of several hostages in the same frames) is over, a second walk (2 s gap) has not got far
		g_s.hostage = h;
		g_s.sf = caller;
		g_s.spot = h->pev->origin;
		g_s.hp0 = ( h->pev->origin - caller->pev->origin ).Length2D();
		return true;
	}
	const bool lastHost = !strcmp( what, "mem-lastkill-host" ), lastSfBot = !strcmp( what, "mem-lastkill-sfbot" ), lastRebBot = !strcmp( what, "mem-lastkill-rebelbot" );
	if( lastHost || lastSfBot || lastRebBot )
	{
		CBasePlayer *k = lastHost ? HumanHost() : BotOfTeam( lastSfBot ? tf_teams::Team::SpecialForce : tf_teams::Team::Rebel );
		if( !k || LivingHostages() <= 0 )
		{
			Line( what, false, "needs the killer (%s) and a living hostage", what + 13 );
			return true;
		}
		g_memKiller = k;
		const float f0 = k->pev->frags;
		const int kills = LivingHostages();
		for( int i = 0; i < kills; i++ )
			if( CNpcHostage *h = HostageN( 0 ))
				h->TakeDamage( k->pev, k->pev, 1000.0f, DMG_BULLET );
		Line( what, tf_hostage_memory::IsPenalised( mem, tf_hostage_server::KeyOf( k )), "killer=%s (%s, team %d) killed the last %d hostages: frags %.0f->%.0f (-1 each), the round ends in this frame (TFHOSTAGE end why=last-hostage-killed)", STRING( k->pev->netname ),
			( k->pev->flags & FL_FAKECLIENT ) ? "bot" : "human", (int)k->m_tfTeam, kills, f0, k->pev->frags );
		return true;
	}
	if( !strncmp( what, "mem-weapons-", 12 ))
	{
		// mem-weapons-<penalty|full>: the player of the last mem-lastkill stage carries only the secondary and the melee weapon (penalty) or his full kit (full)
		const bool penalty = !strcmp( what + 12, "penalty" );
		CBasePlayer *k = g_memKiller ? (CBasePlayer *)(CBaseEntity *)g_memKiller : nullptr;
		if( !k || !k->IsAlive())
		{
			Line( what, false, "the killer of the last mem-lastkill stage is gone or dead" );
			return true;
		}
		char items[300];
		int slot[4];
		ItemsOf( k, items, sizeof( items ), slot );
		const bool onlySecMelee = slot[0] == 0 && slot[3] == 0 && slot[1] >= 1 && slot[2] >= 1;
		Line( what, penalty ? onlySecMelee : slot[0] >= 1, "player=%s (%s) items=[%s] primary=%d secondary=%d melee=%d grenades=%d", STRING( k->pev->netname ), ( k->pev->flags & FL_FAKECLIENT ) ? "bot" : "human", items, slot[0], slot[1], slot[2], slot[3] );
		return true;
	}
	// P15cq.4 (D4.4): the punishment stages. mem-punish-<held|led|sf> each kill one hostage and show who is on the penalty list; mem-punish-last-<led|lost> kill every other hostage first (the world kills them: nobody is
	// punished) and then the last one, which ends the round in its own frame (TFHOSTAGE end line). The script restarts the round (tf_test_hostage mem-end) and mem-weapons-penalty shows the kit of the player in g_memKiller.
	if( !strncmp( what, "mem-punish-", 11 ))
	{
		const char *kind = what + 11;
		const bool last = !strncmp( kind, "last-", 5 );
		CBasePlayer *sf = BotOfTeam( tf_teams::Team::SpecialForce ), *rb = BotOfTeam( tf_teams::Team::Rebel );
		const int alive = LivingHostages();
		if( !sf || !rb || alive < ( last ? 1 : 2 ))
		{
			Line( what, false, "needs a Special Force bot, a Rebel bot and %d living hostages", last ? 1 : 2 );
			return true;
		}
		if( last )
			for( int i = alive; i > 1; i-- )
				if( CNpcHostage *w = HostageN( 0 ))
					w->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 1000.0f, DMG_BULLET );
		CNpcHostage *h = HostageN( 0 );
		if( !h )
		{
			Line( what, false, "no hostage left" );
			return true;
		}
		const bool led = !strcmp( kind, "led" ) || !strcmp( kind, "last-led" ), lost = !strcmp( kind, "last-lost" );
		const bool sfKills = !strcmp( kind, "sf" );
		CBasePlayer *killer = sfKills ? sf : rb;
		if( led || lost )
			h->SetLeader( sf );
		if( lost )
			h->RaiseControl( tf_hostage_control::Event::LeaderDied );
		const tf_hostage_control::Control ctl = h->ControlNow();
		const int n0 = mem.nPenalised;
		const bool killerWas = IsPenalised( mem, tf_hostage_server::KeyOf( killer )), leaderWas = IsPenalised( mem, tf_hostage_server::KeyOf( sf ));
		h->TakeDamage( killer->pev, killer->pev, 1000.0f, DMG_BULLET );
		const bool killerNow = IsPenalised( mem, tf_hostage_server::KeyOf( killer )), leaderNow = IsPenalised( mem, tf_hostage_server::KeyOf( sf ));
		bool ok;
		if( sfKills )
			ok = killerNow && !killerWas;	// a Special Force player who kills a held hostage
		else if( led )
			ok = !killerNow && leaderNow && !leaderWas;	// a Rebel kills a hostage a Special Force member leads: free; the leader is punished
		else
			ok = killerNow && !killerWas && !leaderNow;	// held (or Lost): the Rebel is punished
		CBasePlayer *punished = ( sfKills || led ) ? sf : rb;
		g_memKiller = punished;
		const tf_round_rules::HostageCounts hc = tf_hostage_server::Counts();
		tf_round_rules::Counts pc = {};
		pc.rebels = pc.rebelsAlive = pc.sf = pc.sfAlive = 1;
		const tf_round_rules::Decision d = tf_round_rules::DecideHostage( pc, hc, false, true );
		bool roundOk = true;
		if( last )
			roundOk = d.why == tf_round_rules::Why::LastHostageKilled && d.winner == ( led ? tf_round_rules::Winner::Rebel : tf_round_rules::Winner::SpecialForce );
		Line( what, ok && roundOk, "killer=%s (%s) hostage control=%s: listed %d->%d, killer-punished=%d leader-punished=%d; counts dead=%d/%d lastKilledLed=%d -> decision winner=%s why=%s; memKiller=%s (TFHOSTAGE penalty / end lines)", STRING( killer->pev->netname ),
			sfKills ? "sf" : "rebel", tf_hostage_control::ControlName( ctl ), n0, mem.nPenalised, killerNow ? 1 : 0, leaderNow ? 1 : 0, hc.dead, hc.total, hc.lastKilledLed ? 1 : 0,
			tf_round_rules::WinnerName( d.winner ), tf_round_rules::WhyName( d.why ), STRING( punished->pev->netname ));
		return true;
	}
	Line( what, false, "unknown memory stage" );
	return true;
}
}


// ---- P15ct.3 (H81-H86): the reversed spawns of a hostage round ----
float g_spawnSeen[64][3];
int g_spawnSeenN = 0, g_spawnCalls = 0;

bool RunSpawns( const char *what )
{
	namespace hs = tf_hostage_spawn;
	if( !strcmp( what, "spawns-reset" ))
	{
		g_spawnSeenN = g_spawnCalls = 0;
		Line( what, true, "history cleared" );
		return true;
	}
	if( !strcmp( what, "spawns-cam" ))
	{
		const bool rebel = CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "rebel" );
		CBasePlayer *host = HumanHost();
		CBasePlayer *target = nullptr;
		for( int i = 1; i <= gpGlobals->maxClients && i < 33 && !target; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( p && p != host && p->IsPlayer() && p->IsAlive() && p->m_tfTeam == ( rebel ? tf_teams::Team::Rebel : tf_teams::Team::SpecialForce ))
				target = p;
		}
		if( !host || !target )
		{
			Line( what, false, "needs a human host and a living %s", rebel ? "Rebel" : "Special Force player" );
			return true;
		}
		host->pev->movetype = MOVETYPE_NOCLIP;
		const float yaw = target->pev->v_angle.y, rad = yaw * 3.14159265f / 180.0f;
		const Vector at = target->pev->origin + Vector( -cosf( rad ) * 120.0f, -sinf( rad ) * 120.0f, 30.0f );
		UTIL_SetOrigin( host, at );
		host->pev->v_angle = Vector( 5.0f, yaw, 0.0f );
		host->pev->angles = Vector( 5.0f, yaw, 0.0f );
		host->pev->fixangle = TRUE;
		Line( what, true, "host behind the %s start at (%.0f %.0f %.0f)", rebel ? "Rebel" : "Special Force", target->pev->origin.x, target->pev->origin.y, target->pev->origin.z );
		return true;
	}
	tf_hostage_rules::Zone zones[16];
	const int nz = tf_hostage_server::Zones( zones, 16 );
	float hostages[tf_hostage_server::kMaxRecords][3];
	const int nh = tf_hostage_server::RecordOrigins( hostages, tf_hostage_server::kMaxRecords );
	const bool ctSource = tf_hostage_spawn_server::LastBuiltSource() == hs::Source::CtSpawn;
	int rebels = 0, nearOk = 0, sf = 0, atDm = 0, atT = 0, bad = 0;
	Vector pos[33];
	int np = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || !p->IsAlive())
			continue;
		const float o[3] = { p->pev->origin.x, p->pev->origin.y, p->pev->origin.z };
		const int badBefore = bad;
		pos[np++] = p->pev->origin;
		if( p->m_tfTeam == tf_teams::Team::Rebel )
		{
			rebels++;
			const bool ok = ctSource || ( hs::NearZone( o, zones, nz ) && hs::Allowed( o, zones, nz, hostages, nh ));
			if( ok )
				nearOk++;
			else
				bad++;
			if( g_spawnSeenN < 64 )
			{
				bool known = false;
				for( int k = 0; k < g_spawnSeenN && !known; k++ )
					known = ( Vector( g_spawnSeen[k][0], g_spawnSeen[k][1], g_spawnSeen[k][2] ) - p->pev->origin ).Length() < 32.0f;
				if( !known )
				{
					g_spawnSeen[g_spawnSeenN][0] = o[0]; g_spawnSeen[g_spawnSeenN][1] = o[1]; g_spawnSeen[g_spawnSeenN][2] = o[2];
					g_spawnSeenN++;
				}
			}
		}
		else if( p->m_tfTeam == tf_teams::Team::SpecialForce )
		{
			sf++;
			bool at = false;
			CBaseEntity *e = nullptr;
			while( !at && ( e = UTIL_FindEntityByClassname( e, "info_player_deathmatch" )) != nullptr )
				at = ( e->pev->origin - p->pev->origin ).Length() < 40.0f;
			if( at )
				atDm++;
			else
				bad++;
		}
		else
			continue;
		if( bad > badBefore )
			ALERT( at_console, "TFHOSTAGETEST spawns detail: player=%d team=%d at=(%.0f %.0f %.0f) dist-zone=%.1f\n", i, (int)p->m_tfTeam, o[0], o[1], o[2], tf_hostage_spawn_server::ZoneDistanceM( p->pev->origin ));
	}
	bool apart = true;
	for( int a = 0; a < np; a++ )
		for( int b = a + 1; b < np; b++ )
			apart = apart && ( pos[a] - pos[b] ).Length() >= 32.0f;
	g_spawnCalls++;
	Line( what, rebels > 0 && sf > 0 && bad == 0 && apart, "rebels=%d near=%d sf=%d atDm=%d atT=%d apart=%d source=%s points=%d calls=%d distinct=%d", rebels, nearOk, sf, atDm, atT, apart ? 1 : 0,
		hs::SourceName( tf_hostage_spawn_server::LastBuiltSource()), tf_hostage_spawn_server::Count(), g_spawnCalls, g_spawnSeenN );
	return true;
}

bool Run( const char *what )
{
	if( !strncmp( what, "strict-", 7 ))
		return RunStrict( what );		// P15ct.7
	if( !strncmp( what, "spawns", 6 ))
		return RunSpawns( what );
	if( !strcmp( what, "spawngen" ))
		return tf_hostage_spawn_server::RunGenTest( what );
	if( !strncmp( what, "control-host", 12 ))
	{
		// P15cq.3: the human host (a Rebel) is put in front of the first hostage (near), 8 m or more away on a route the hostage can walk (far), or back at its hold spot (home); the script presses Use itself
		const char *where = CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "near";
		CNpcHostage *h = HostageN( 0 );
		CBasePlayer *host = HumanHost();
		if( !h || !host )
		{
			Line( what, false, "needs a living hostage and a human host" );
			return true;
		}
		Prepare();
		const float m = tf_hostage_rules::kInchesPerMeter;
		bool ok = false;
		if( !strcmp( where, "near" ))
			ok = Place( host, h, 1.5f * m, 20.0f, true );
		else if( !strcmp( where, "far" ))
		{
			Vector f;
			ok = ControlFarSpot( h, 10.0f * m, host, f );
			if( ok )
				PutPlayer( host, f, h->HoldSpot());
		}
		else
		{
			Vector o;
			ok = FloorSpot( h->HoldSpot() + Vector( 60, 0, 0 ), host, o ) || FloorSpot( h->HoldSpot() + Vector( -60, 0, 0 ), host, o );
			if( ok )
				PutPlayer( host, o, o + Vector( 100, 0, 0 ));
		}
		Line( what, ok, "%s: host %d (team %d) at (%.0f %.0f %.0f), hostage %d control=%s following=%d, %.1f m from its hold spot", where, host->entindex(), (int)host->m_tfTeam, host->pev->origin.x, host->pev->origin.y, host->pev->origin.z, h->entindex(),
			tf_hostage_control::ControlName( h->ControlNow()), h->Following() ? 1 : 0, ( h->GetAbsOrigin() - h->HoldSpot()).Length2D() / m );
		return true;
	}
	if( !strcmp( what, "radar-put" ))
	{
		// P15cq.7: radar-put <client#> <metres> [start degrees]: a human client is put that far from the first hostage, facing it (screenshots of two clients on the minimap)
		CNpcHostage *h = HostageN( 0 );
		CBasePlayer *pl = CMD_ARGC() > 2 ? (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 2 ))) : nullptr;
		const float metres = CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : 4.0f;
		const float deg = CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 20.0f;
		if( !h || !pl || !pl->IsPlayer() || !pl->IsAlive())
		{
			Line( what, false, "usage: radar-put <client#> <metres> [degrees] with a living hostage and a living player" );
			return true;
		}
		Prepare();
		const bool ok = Place( pl, h, metres * tf_hostage_rules::kInchesPerMeter, deg );
		Line( what, ok, "client %d (team %d) put %.1f m from hostage %d at (%.0f %.0f %.0f)", pl->entindex(), (int)pl->m_tfTeam, metres, h->entindex(), pl->pev->origin.x, pl->pev->origin.y, pl->pev->origin.z );
		return true;
	}
	if( !strcmp( what, "radar-state" ))
	{
		// P15cq.7: radar-state <row> puts the first hostage into row <row> of the radar table (the events of that row, in order; a screenshot run walks the rows 0 to 6 and 7 = kill)
		CNpcHostage *h = HostageN( 0 );
		CBasePlayer *sf = LeaderOfTeam( tf_teams::Team::SpecialForce ), *rb = LeaderOfTeam( tf_teams::Team::Rebel );
		const int row = CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 0;
		if( !h || !sf || !rb || row < 0 || row > kRadarRowCount )
		{
			Line( what, false, "needs a living hostage (%s), a living Special Force player (%s) and a living Rebel (%s), row 0 to %d", h ? "yes" : "no", sf ? "yes" : "no", rb ? "yes" : "no", kRadarRowCount );
			return true;
		}
		if( row == kRadarRowCount )
			h->TakeDamage( rb->pev, rb->pev, 10000.0f, DMG_BULLET );
		else
		{
			ApplyRadarRow( row, h, sf, rb );
		}
		Line( what, row == kRadarRowCount || h->ControlNow() == kRadarRows[row].want || h->ControlNow() == kRadarRows[row].alt, "row %d (%s): hostage %d control=%s", row, row < kRadarRowCount ? kRadarRows[row].label : "killed", h->entindex(), tf_hostage_control::ControlName( h->ControlNow()));
		return true;
	}
	if( !strcmp( what, "radar" ))
	{
		// P15cq.7: the hostage on each team's minimap in every control state; needs the human host, a Special Force bot and a Rebel bot
		CNpcHostage *h = HostageN( 0 );
		CBasePlayer *host = HumanHost(), *sf = BotOfTeam( tf_teams::Team::SpecialForce ), *rb = BotOfTeam( tf_teams::Team::Rebel );
		if( !h || !host || !sf || !rb )
		{
			Line( what, false, "needs a living hostage, a human host, a Special Force bot and a Rebel bot" );
			return true;
		}
		Prepare();
		h->DevResetCall();
		Begin( what, 0.5f );
		g_s.hostage = h;
		g_s.sf = sf;
		g_s.rebel = rb;
		g_s.host = host;
		return true;
	}
	if( !strcmp( what, "hpbar" ))
	{
		// P15cu.1: the hostage health bar: every control state, a Rebel, a Special Force and a no-team receiver (the human host, switched), health 40 and below 1 %, a take-over and the kill; needs the human host, a Special Force bot and a Rebel bot
		CNpcHostage *h = HostageN( 0 );
		CBasePlayer *host = HumanHost(), *sf = BotOfTeam( tf_teams::Team::SpecialForce ), *rb = BotOfTeam( tf_teams::Team::Rebel );
		if( !h || !host || !sf || !rb )
		{
			Line( what, false, "needs a living hostage, a human host, a Special Force bot and a Rebel bot" );
			return true;
		}
		Prepare();
		h->DevResetCall();
		Begin( what, 0.5f );
		g_s.hostage = h;
		g_s.which = h->entindex();
		g_s.sf = sf;
		g_s.rebel = rb;
		g_s.host = host;
		return true;
	}
	if( !strcmp( what, "hpbar-team" ))
	{
		// P15cu.1: hpbar-team <rebel|sf|none> switches the human host's team (screenshots of the bar for each receiver)
		CBasePlayer *host = HumanHostAny();
		const char *t = CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "";
		if( !host ) { Line( what, false, "needs a human host" ); return true; }
		if( !strcmp( t, "rebel" )) host->m_tfTeam = tf_teams::Team::Rebel;
		else if( !strcmp( t, "sf" )) host->m_tfTeam = tf_teams::Team::SpecialForce;
		else if( !strcmp( t, "none" )) host->m_tfTeam = tf_teams::Team::Unassigned;
		else { Line( what, false, "usage: hpbar-team <rebel|sf|none>" ); return true; }
		Line( what, true, "host %d is now team %d", host->entindex(), (int)host->m_tfTeam );
		return true;
	}
	if( !strcmp( what, "hpbar-view" ))
	{
		// P15cu.1: hpbar-view <clear|blocked> <metres>: the host (noclip) goes to a spot that far (eye to the hostage's head) from the first hostage and aims at its head; the line is clear of the world (clear) or crosses it (blocked)
		CNpcHostage *h = HostageN( 0 );
		CBasePlayer *v = HumanHostAny();
		if( !h || !v || CMD_ARGC() < 4 ) { Line( what, false, "usage: hpbar-view <clear|blocked> <metres> with a living hostage and a human host" ); return true; }
		const bool wantClear = !strcmp( CMD_ARGV( 2 ), "clear" );
		const float D = (float)atof( CMD_ARGV( 3 )) * tf_hostage_rules::kInchesPerMeter;
		const Vector head = h->pev->origin + Vector( 0, 0, 56 );
		static const float kRise[] = { 0.0f, 150.0f, 400.0f, 800.0f, 1200.0f };
		for( float rise : kRise )
			for( int deg = 0; deg < 360; deg += 7 )
			{
				const float dz = rise + v->pev->view_ofs.z - 56.0f, h2 = D * D - dz * dz;
				if( h2 <= 0.0f ) continue;
				const float r = sqrtf( h2 ), rad = deg * 0.017453292f;
				const Vector pos = h->pev->origin + Vector( cosf( rad ) * r, sinf( rad ) * r, rise );
				if( UTIL_PointContents( pos ) != CONTENTS_EMPTY ) continue;
				const Vector eye = pos + v->pev->view_ofs;
				if( UTIL_PointContents( eye ) != CONTENTS_EMPTY ) continue;
				TraceResult tr;
				UTIL_TraceLine( eye, head, ignore_monsters, ignore_glass, v->edict(), &tr );
				const bool clear = tr.flFraction >= 1.0f && !tr.fStartSolid;
				if( clear != wantClear ) continue;
				const Vector d = head - eye;
				v->SetAbsOrigin( pos );
				v->SetAbsVelocity( g_vecZero );
				v->pev->angles = v->pev->v_angle = Vector( -atan2f( d.z, sqrtf( d.x * d.x + d.y * d.y )) * 57.29578f, atan2f( d.y, d.x ) * 57.29578f, 0.0f );
				v->pev->fixangle = 1;
				Line( what, true, "viewer %d at %.0f %.0f %.0f, %.1f u (%.1f m) from the hostage's head, %s", v->entindex(), pos.x, pos.y, pos.z, d.Length(), d.Length() / tf_hostage_rules::kInchesPerMeter, wantClear ? "clear" : "blocked" );
				return true;
			}
		Line( what, false, "no spot found" );
		return true;
	}
	if( !strcmp( what, "hpbar-state" ))
	{
		// P15cu.1: hpbar-state <row> puts the first hostage into row <row> of the table (a screenshot run walks the rows 0 to 14 for the bar of a team, switching the host's team by hand)
		CNpcHostage *h = HostageN( 0 );
		CBasePlayer *sf = LeaderOfTeam( tf_teams::Team::SpecialForce ), *rb = LeaderOfTeam( tf_teams::Team::Rebel );
		const int row = CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 0;
		if( !h || !sf || !rb || row < 0 || row >= kHpRowCount )
		{
			Line( what, false, "needs a living hostage (%s), a living Special Force player (%s) and a living Rebel (%s), row 0 to %d", h ? "yes" : "no", sf ? "yes" : "no", rb ? "yes" : "no", kHpRowCount - 1 );
			return true;
		}
		ApplyHpRow( row, h, sf, rb );
		Line( what, true, "row %d (%s): hostage %d control=%s following=%d health=%.1f", row, kHpRows[row].label, h->entindex(), tf_hostage_control::ControlName( h->ControlNow()), h->Following() ? 1 : 0, h->pev->health );
		return true;
	}
	if( !strcmp( what, "control" ))
	{
		CNpcHostage *h = HostageN( 0 );
		CBasePlayer *sf = BotOfTeam( tf_teams::Team::SpecialForce ), *rb = BotOfTeam( tf_teams::Team::Rebel ), *sf2 = nullptr;
		for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( p && p->IsPlayer() && p->IsAlive() && p->m_tfTeam == tf_teams::Team::SpecialForce && ( p->pev->flags & FL_FAKECLIENT ) && p != sf && !sf2 )
				sf2 = p;
		}
		if( !h || !sf || !rb )
		{
			Line( what, false, "needs a living hostage, a Special Force bot and a Rebel bot" );
			return true;
		}
		Prepare();
		h->DevForgetAnnounced();
		h->pev->health = h->pev->max_health;
		h->DevSetTrait( tf_hostage_rules::Trait::Coward );	// the hardest trait: a Rebel's Use within 2 m works anyway
		h->DevResetCall();
		Begin( what, 0.5f );
		g_s.hostage = h;
		g_s.sf = sf;
		g_s.rebel = rb;
		g_s.sf2 = sf2 ? sf2 : sf;
		Hold( sf, "knife" );
		Hold( rb, "knife" );
		if( sf2 )
			Hold( sf2, "knife" );
		return true;
	}
	if( !strncmp( what, "saferun-", 8 ))
	{
		tf_hostage_rules::Trait t = tf_hostage_rules::Trait::Neutral;
		const bool unsafe = !strcmp( what + 8, "unsafe" ), cower = !strcmp( what + 8, "cower" );
		if( unsafe )
		{
			if( CMD_ARGC() > 2 && !tf_hostage_rules::TraitFromName( CMD_ARGV( 2 ), t ))
			{
				Line( what, false, "usage: saferun-<coward|neutral|brave> | saferun-unsafe [coward|neutral|brave] | saferun-cower" );
				return true;
			}
		}
		else if( cower )
			t = tf_hostage_rules::Trait::Coward;
		else if( !tf_hostage_rules::TraitFromName( what + 8, t ))
		{
			Line( what, false, "usage: saferun-<coward|neutral|brave> | saferun-unsafe [coward|neutral|brave] | saferun-cower" );
			return true;
		}
		CNpcHostage *h = HostageN( 0 );
		CBasePlayer *rb = BotOfTeam( tf_teams::Team::Rebel );
		CBasePlayer *sf = BotOfTeam( tf_teams::Team::SpecialForce );
		if( !h || !rb || !sf || tf_hostage_server::ZoneCount() <= 0 )
		{
			Line( what, false, "needs a living hostage, a Rebel bot, a Special Force bot and a rescue zone" );
			return true;
		}
		Prepare();
		CVAR_SET_FLOAT( "tf_dev_hostage_zonerun", 1.0f );
		CNpcHostage::DevIgnoreHost( true );	// the (human) host is a Rebel standing about: a hostage does not count him
		g_hostIgnored = true;
		h->DevForgetAnnounced();
		h->pev->health = h->pev->max_health;
		h->DevSetTrait( t );
		h->DevResetCall();
		h->DevZoneReset();
		Begin( what, 0.5f );
		g_s.hostage = h;
		g_s.rebel = rb;
		g_s.sf = sf;
		g_s.which = (int)t;
		g_s.wantRole = ( unsafe && CMD_ARGC() > 3 && !strcmp( CMD_ARGV( 3 ), "shots" )) || ( !unsafe && !cower && CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "shots" )) ? 1 : 0;	// the evidence option: screenshots at the moments
		Hold( rb, "knife" );
		Hold( sf, "knife" );
		return true;
	}
	if( !strncmp( what, "zonerun-", 8 ))
	{
		tf_hostage_rules::Trait t;
		if( !tf_hostage_rules::TraitFromName( what + 8, t ))
		{
			Line( what, false, "usage: zonerun-<coward|neutral|brave> [fight]" );
			return true;
		}
		CNpcHostage *h = HostageN( 0 );
		CBasePlayer *rb = BotOfTeam( tf_teams::Team::Rebel );
		if( !h || !rb || tf_hostage_server::ZoneCount() <= 0 )
		{
			Line( what, false, "needs a living hostage, a Rebel bot and a rescue zone" );
			return true;
		}
		Prepare();
		CVAR_SET_FLOAT( "tf_dev_hostage_zonerun", 1.0f );	// P15ct.8
		CNpcHostage::DevIgnoreHost( true );
		g_hostIgnored = true;
		h->DevForgetAnnounced();
		h->pev->health = h->pev->max_health;
		h->DevSetTrait( t );
		h->DevResetCall();
		h->DevZoneReset();
		Begin( what, 0.5f );
		g_s.hostage = h;
		g_s.rebel = rb;
		g_s.which = CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "fight" ) ? 1 : 0;
		Hold( rb, "knife" );
		ParkRebels( h );
		return true;
	}
	if( !strncmp( what, "lost-", 5 ))
	{
		tf_hostage_rules::Trait t;
		if( !tf_hostage_rules::TraitFromName( what + 5, t ))
		{
			Line( what, false, "usage: lost-<coward|neutral|brave>" );
			return true;
		}
		CNpcHostage *h = HostageN( 0 );
		CBasePlayer *sf = BotOfTeam( tf_teams::Team::SpecialForce ), *rb = BotOfTeam( tf_teams::Team::Rebel ), *sf2 = nullptr;
		for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( p && p->IsPlayer() && p->IsAlive() && p->m_tfTeam == tf_teams::Team::SpecialForce && ( p->pev->flags & FL_FAKECLIENT ) && p != sf && !sf2 )
				sf2 = p;
		}
		if( !h || !sf || !rb )
		{
			Line( what, false, "needs a living hostage, a Special Force bot and a Rebel bot" );
			return true;
		}
		Prepare();
		h->DevForgetAnnounced();
		h->pev->health = h->pev->max_health;
		h->DevSetTrait( t );
		h->DevResetCall();
		Begin( what, 0.5f );
		g_s.hostage = h;
		g_s.sf = sf;
		g_s.rebel = rb;
		g_s.sf2 = sf2;
		Hold( sf, "knife" );
		Hold( rb, "knife" );
		if( sf2 )
			Hold( sf2, "knife" );
		g_s.which = CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "hold" ) ? 1 : 0;	// P15cq.5 evidence: lost-<trait> hold keeps the finished plan on screen for 12 s
		tf_hostage_server::SetForcedRoll( 0.0f );
		ParkRebels( h );
		ParkOtherSf( h, sf );
		if( !PlaceClear( sf, h, 1.7f * tf_hostage_rules::kInchesPerMeter, 20.0f ))
		{
			Finish( what, false, "no clear spot for the Special Force bot" );
			return true;
		}
		return true;
	}
	if( RunWeapons( what ))
		return true;
	if( !strcmp( what, "botpickup" ) || !strcmp( what, "botpickup-enemy" ))
		return StartBotPickup( !strcmp( what, "botpickup-enemy" ));
	if( RunNav( what ))
		return true;
	if( !strncmp( what, "mem-", 4 ) && strcmp( what, "mem-end" ))
		return RunMemory( what );
	const bool react = !strcmp( what, "react" ), aim = !strcmp( what, "aim" ), damage = !strcmp( what, "damage" ), frag = !strcmp( what, "frag" ), flash = !strcmp( what, "flash" ), voice = !strcmp( what, "voice" );
	const bool p3 = !strncmp( what, "call-", 5 ) || !strcmp( what, "stop" ) || !strcmp( what, "takeover" ) || !strcmp( what, "rebel-use" ) || !strcmp( what, "lock" ) || !strcmp( what, "gunfight-coward" )
		|| !strcmp( what, "gunfight-neutral" ) || !strcmp( what, "leader-dead" ) || !strcmp( what, "lead" ) || !strcmp( what, "cull" ) || !strcmp( what, "doorway" ) || !strcmp( what, "real-shot" );
	if( !react && !aim && !damage && !frag && !flash && !voice && !p3 && strncmp( what, "death-floor", 11 ) && strcmp( what, "models" ) && strcmp( what, "pose" ) && strcmp( what, "leader-duck" ))
		return false;
	if( !strcmp( what, "pose" ))
	{
		static EHANDLE row[4];
		for( EHANDLE &r : row )
		{
			if( CBaseEntity *old = r )
				UTIL_Remove( old );
			r = nullptr;
		}
		const char *roleName = CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "idle";
		if( !strcmp( roleName, "clear" ))
		{
			Line( what, true, "cleared" );
			return true;
		}
		int role = -1;
		for( int r = 0; r < (int)tf_hostage_rules::Seq::Count; r++ )
			if( !strcmp( tf_hostage_rules::SeqRoleName( (tf_hostage_rules::Seq)r ), roleName ))
				role = r;
		CNpcHostage *first = HostageN( 0 );
		CBasePlayer *host = HumanHost();
		if( role < 0 || !first || !host )
		{
			Line( what, false, "usage: pose <role> with a living hostage and a human host (role %s)", roleName );
			return true;
		}
		const Vector base = first->pev->origin + Vector( 0, 0, 0 );
		int have = 0;
		char got[256] = "";
		for( int attempt = 0; attempt < 80 && have < 4; attempt++ )
		{
			CBaseEntity *e = CreateEntityByName( tf_hostage_rules::kClassname );
			if( !e )
				break;
			char buf[96];
			const Vector at = base + Vector( 0, 36.0f * have, 4.0f );
			snprintf( buf, sizeof( buf ), "%g %g %g", at.x, at.y, at.z );
			KeyValueData kvd;
			kvd.szClassName = (char *)tf_hostage_rules::kClassname;
			kvd.szKeyName = (char *)"origin";
			kvd.szValue = buf;
			kvd.fHandled = false;
			DispatchKeyValue( e->edict(), &kvd );
			kvd.szKeyName = (char *)"angles";
			kvd.szValue = (char *)"0 180 0";
			kvd.fHandled = false;
			DispatchKeyValue( e->edict(), &kvd );
			kvd.szKeyName = (char *)"trait";
			kvd.szValue = (char *)tf_hostage_rules::TraitName( attempt % 2 ? tf_hostage_rules::Trait::Coward : tf_hostage_rules::Trait::Brave );
			kvd.fHandled = false;
			DispatchKeyValue( e->edict(), &kvd );
			ED_SpawnEdict( e->edict());
			CNpcHostage *nh = dynamic_cast<CNpcHostage *>( e );
			bool wanted = nh && !( nh->pev->flags & FL_KILLME );
			for( int j = 0; wanted && j < have; j++ )
				wanted = strcmp( ((CNpcHostage *)(CBaseEntity *)row[j])->DevModelInUse(), nh->DevModelInUse());
			if( !wanted )
			{
				UTIL_Remove( e );
				continue;
			}
			nh->pev->takedamage = DAMAGE_NO;
			nh->DevHoldRole( (tf_hostage_rules::Seq)role, 30.0f );
			row[have++] = e;
			snprintf( got + strlen( got ), sizeof( got ) - strlen( got ), " %s", strrchr( nh->DevModelInUse(), '/' ) + 1 );
		}
		bool ok = have == 4;
		for( int j = 0; j < have; j++ )
			ok = ok && ((CNpcHostage *)(CBaseEntity *)row[j])->DevInRole( (tf_hostage_rules::Seq)role );
		if( have > 0 )
			Place( host, (CNpcHostage *)(CBaseEntity *)row[have > 1 ? 1 : 0], 150.0f, 0.0f );
		Line( what, ok, "role=%s models:%s (each plays one of the role's sequences)", roleName, got );
		return true;
	}
	if( !strcmp( what, "leader-duck" ))
	{
		Prepare();
		CNpcHostage *h = HostageN( 0 );
		CBasePlayer *sf = BotOfTeam( tf_teams::Team::SpecialForce );
		if( !h || !sf )
		{
			Line( what, false, "needs a hostage and a Special Force bot" );
			return true;
		}
		Vector o;
		if( !FloorSpot( h->pev->origin + Vector( 60, 0, 0 ), sf, o ))
			o = h->pev->origin + Vector( 60, 0, 0 );
		UTIL_SetOrigin( sf, o );
		h->DevResetCall();
		h->SetLeader( sf );
		Begin( what, 0.5f );
		g_s.hostage = h;
		g_s.sf = sf;
		g_s.step = 0;
		return true;
	}
	if( !strcmp( what, "models" ))
	{
		CNpcHostage *first = HostageN( 0 );
		if( !first )
		{
			Line( what, false, "needs a living hostage (a map with hostages)" );
			return true;
		}
		bool ok = true;
		int missingRoles = 0;
		char why[512] = "";
		for( int t = 0; t < (int)tf_hostage_rules::Trait::Count; t++ )
		{
			const tf_hostage_rules::Trait trait = (tf_hostage_rules::Trait)t;
			bool seen[2] = {};
			int made = 0;
			for( int k = 0; k < 12; k++ )
			{
				CBaseEntity *e = CreateEntityByName( tf_hostage_rules::kClassname );
				if( !e )
					continue;
				char buf[96];
				const Vector at = first->pev->origin + Vector( 24.0f * ( k % 4 ), 24.0f * ( k / 4 ) + 120.0f * t, 8.0f );
				snprintf( buf, sizeof( buf ), "%g %g %g", at.x, at.y, at.z );
				KeyValueData kvd;
				kvd.szClassName = (char *)tf_hostage_rules::kClassname;
				kvd.fHandled = false;
				kvd.szKeyName = (char *)"origin";
				kvd.szValue = buf;
				kvd.fHandled = false;
				DispatchKeyValue( e->edict(), &kvd );
				kvd.szKeyName = (char *)"trait";
				kvd.szValue = (char *)tf_hostage_rules::TraitName( trait );
				kvd.fHandled = false;
				DispatchKeyValue( e->edict(), &kvd );
				kvd.szKeyName = (char *)"skin";		// the mapper's keys are ignored (H67)
				kvd.szValue = (char *)"3";
				kvd.fHandled = false;
				DispatchKeyValue( e->edict(), &kvd );
				kvd.szKeyName = (char *)"body";
				kvd.szValue = (char *)"1";
				kvd.fHandled = false;
				DispatchKeyValue( e->edict(), &kvd );
				kvd.szKeyName = (char *)"model";
				kvd.szValue = (char *)"models/scientist.mdl";
				kvd.fHandled = false;
				DispatchKeyValue( e->edict(), &kvd );
				ED_SpawnEdict( e->edict());
				CNpcHostage *nh = dynamic_cast<CNpcHostage *>( e );
				if( !nh || ( nh->pev->flags & FL_KILLME ))
				{
					ok = false;
					snprintf( why + strlen( why ), sizeof( why ) - strlen( why ), " spawn-failed(trait=%d k=%d)", t, k );
					UTIL_Remove( e );
					continue;
				}
				made++;
				const int variant = nh->DevModelVariant();
				const bool inPool = variant >= 0 && variant < 2 && nh->TraitOf() == trait && !strcmp( nh->DevModelInUse(), tf_hostage_rules::ModelFor( trait, variant ));
				if( inPool )
					seen[variant] = true;
				else
				{
					ok = false;
					snprintf( why + strlen( why ), sizeof( why ) - strlen( why ), " bad-model(%s variant=%d)", nh->DevModelInUse(), variant );
				}
				if( nh->pev->skin != 0 || nh->pev->body != 0 )
				{
					ok = false;
					snprintf( why + strlen( why ), sizeof( why ) - strlen( why ), " keys-not-ignored(skin=%d body=%d)", nh->pev->skin, nh->pev->body );
				}
				for( int r = 0; r < (int)tf_hostage_rules::Seq::Count; r++ )
					if( nh->DevSeqVariantCount( (tf_hostage_rules::Seq)r ) <= 0 )
					{
						missingRoles++;
						ok = false;
						snprintf( why + strlen( why ), sizeof( why ) - strlen( why ), " seq-missing(%s)", tf_hostage_rules::SeqRoleName( (tf_hostage_rules::Seq)r ));
					}
				if( k < 2 )
					ALERT( at_console, "TFHOSTAGETEST models: trait=%s model=%s variant=%d skin=%d body=%d idle-index=%d die-head-index=%d crouch-die-index=%d%s" "\n", tf_hostage_rules::TraitName( trait ), nh->DevModelInUse(), variant, nh->pev->skin, nh->pev->body,
						nh->DevSeqIndex( tf_hostage_rules::Seq::Idle ), nh->DevSeqIndex( tf_hostage_rules::Seq::DieHead ), nh->DevSeqIndex( tf_hostage_rules::Seq::DieCrouch ), "" );
				UTIL_Remove( nh );
			}
			if( !seen[0] || !seen[1] )
			{
				ok = false;
				snprintf( why + strlen( why ), sizeof( why ) - strlen( why ), " variants-seen(trait=%s: %d %d of %d)", tf_hostage_rules::TraitName( trait ), seen[0] ? 1 : 0, seen[1] ? 1 : 0, made );
			}
		}
		Line( what, ok, "3 characteristics x 12 hostages: both variants of every pool, skin 0, body 0, every role resolved (missing roles %d)%s", missingRoles, why );
		return true;
	}
	// ---- P15cm.3 stages ----
	const bool call = !strncmp( what, "call-", 5 ), stop = !strcmp( what, "stop" ), takeover = !strcmp( what, "takeover" ), rebelUse = !strcmp( what, "rebel-use" ), lock = !strcmp( what, "lock" );
	const bool fightC = !strcmp( what, "gunfight-coward" ), fightN = !strcmp( what, "gunfight-neutral" ), leaderDead = !strcmp( what, "leader-dead" ), lead = !strcmp( what, "lead" ), cull = !strcmp( what, "cull" ), doorway = !strcmp( what, "doorway" ), realShot = !strcmp( what, "real-shot" );
	if( call || stop || takeover || rebelUse || lock || fightC || fightN || leaderDead || lead || cull || doorway || realShot )
	{
		tf_hostage_rules::Trait t = tf_hostage_rules::Trait::Brave;
		if( call && !tf_hostage_rules::TraitFromName( what + 5, t ))
		{
			Line( what, false, "usage: call-<coward|neutral|brave>" );
			return true;
		}
		if( fightC || realShot )
			t = tf_hostage_rules::Trait::Coward;
		else if( fightN )
			t = tf_hostage_rules::Trait::Neutral;
		CNpcHostage *h = HostageN( 0 );
		if( !h )
		{
			Line( what, false, "needs a living hostage" );
			return true;
		}
		if( lead )
			h = LeadCandidate( h );
		g_leadPutWp = -1;
		g_leadStillMax = 0.0f;
		g_leadStillOn = false;
		g_leadPutUsed = false;
		g_leadDoneAt = -1.0f;
		g_leadPushAt = 0.0f;
		if( lead && CMD_ARGC() >= 7 && !strcmp( CMD_ARGV( 2 ), "put" ))
		{
			g_leadPutAt = Vector( (float)atof( CMD_ARGV( 3 )), (float)atof( CMD_ARGV( 4 )), (float)atof( CMD_ARGV( 5 )));
			g_leadPutWp = atoi( CMD_ARGV( 6 ));
			g_leadPutUsed = true;
		}
		Prepare();
		CBasePlayer *sf = BotOfTeam( tf_teams::Team::SpecialForce ), *rb = BotOfTeam( tf_teams::Team::Rebel ), *sf2 = nullptr, *host = nullptr;
		for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( p && p->IsPlayer() && p->IsAlive() && !( p->pev->flags & FL_FAKECLIENT ) && !host )
				host = p;
			if( p && p->IsPlayer() && p->IsAlive() && p->m_tfTeam == tf_teams::Team::SpecialForce && ( p->pev->flags & FL_FAKECLIENT ) && p != sf && !sf2 )
				sf2 = p;
		}
		if(( !sf && !rebelUse && !fightN ) || (( rebelUse || fightN ) && !rb ) || ( takeover && !sf2 ) || ( cull && !host ))
		{
			Line( what, false, "needs a living %s%s%s", rebelUse ? "Rebel bot" : "Special Force bot", takeover ? " and a second one" : "", cull ? " and a human host" : "" );
			return true;
		}
		h->DevForgetAnnounced();
		h->pev->health = h->pev->max_health;
		h->DevSetTrait( t );
		h->DevResetCall();
		if( doorway )
		{
			Vector roomy;
			if( FindRoomySpot( h, roomy ))
			{
				UTIL_SetOrigin( h, roomy );
				h->pev->velocity = g_vecZero;
			}
		}
		// the other hostages stay out of it (they do not follow, they hear nothing of the stage)
		Begin( what, 0.5f );
		g_s.hostage = h;
		g_s.sf = ( rebelUse || fightN ) ? rb : sf;	// P15ct.7: the gunfight-neutral leader is a Rebel bot
		g_s.rebel = rb;
		g_s.sf2 = sf2;
		g_s.host = host;
		tf_hostage_server::SetForcedRoll( 0.0f );
		if( sf )
			Hold( sf, "knife" );
		if( leaderDead && sf )
			ParkOtherSf( h, sf );		// P15ct.7 (H104): nobody near to take it over
		const float m = tf_hostage_rules::kInchesPerMeter;
		bool placed = true;
		if( call || stop || lock )
			placed = PlaceClear( sf, h, 10.0f * m, 20.0f );
		else if( takeover )
			placed = PlaceClear( sf, h, 10.0f * m, 20.0f ) && ( Hold( sf2, "knife" ), true );
		else if( rebelUse )
			placed = Place( rb, h, 3.0f * m, 20.0f );
		else if( leaderDead || lead || cull || doorway )
			placed = Place( sf, h, 1.7f * m, 20.0f );
		else if( realShot )
			placed = Place( sf, h, 8.0f * m, 200.0f );
		else if( fightC || fightN )
		{
			// the fight is 8 m away on a clear line; the neutral's leader stands at 1.7 m
			CBasePlayer *shooter = fightC ? sf : sf2;
			if( !shooter )
				shooter = sf;
			placed = Place( shooter, h, 8.0f * m, 200.0f );
			g_s.spot = shooter->pev->origin + shooter->pev->view_ofs;
			if( fightN && placed )
				placed = Place( rb, h, 1.7f * m, 20.0f );		// P15ct.7 (H98): the neutral's leader is a Rebel bot (RebelLead, within 2 m): it keeps pinning H21 for a hostage that is not a strict rescue
			if( fightC && placed )
				g_s.spot = sf->pev->origin + sf->pev->view_ofs;
		}
		if( !placed )
		{
			tf_hostage_server::SetForcedRoll( -1.0f );
			Finish( what, false, "no clear spot" );
			return true;
		}
		if( fightN )
			g_s.spot = ( sf2 ? sf2 : sf )->pev->origin + ( sf2 ? sf2 : sf )->pev->view_ofs;
		return true;
	}
	CNpcHostage *h = HostageN( 0 );
	if( !h )
	{
		Line( what, false, "needs a living hostage" );
		return true;
	}
	Prepare();
	CBasePlayer *sf = BotOfTeam( tf_teams::Team::SpecialForce ), *rb = BotOfTeam( tf_teams::Team::Rebel );
	h->DevForgetAnnounced();
	h->pev->health = h->pev->max_health;
	if( react || aim )
	{
		if( !sf || ( react && !rb ))
		{
			Line( what, false, "needs a living Special Force bot%s", react ? " and a Rebel bot" : "" );
			return true;
		}
		Begin( what, 0.8f );
		g_s.hostage = h;
		g_s.sf = sf;
		g_s.rebel = rb;
		Hold( sf, react ? "knife" : "hk-usp" );
		if( rb )
			Hold( rb, "knife" );
		if( !Place( sf, h, ( react ? 5.0f : 8.0f ) * tf_hostage_rules::kInchesPerMeter, 20.0f ))
		{
			Finish( what, false, "no clear spot for the Special Force bot" );
			return true;
		}
		return true;
	}
	if( damage || voice )
	{
		Begin( what, 0.3f );
		g_s.hostage = h;
		g_s.sf = sf;
		g_s.rebel = rb;
		g_s.voices0 = h->DevVoiceCount();
		if( voice )
		{
			h->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 5.0f, DMG_BULLET );
			h->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 5.0f, DMG_BULLET );
			g_s.at = gpGlobals->time + 0.2f;
		}
		return true;
	}
	if( frag )
	{
		const tf_grenade::Def *d = tf_grenade::DefFor( WEAPON_M61 );
		if( !d )
		{
			Line( what, false, "no M61 row" );
			return true;
		}
		const Vector hc = h->pev->origin + Vector( 0, 0, 30 );
		for( int k = 0; k < 72; k++ )
		{
			const float r = k * 5.0f / kRad2Deg;
			const Vector centre = hc + Vector( cosf( r ), sinf( r ), 0 ) * ( 0.6f * d->blastRadius );
			TraceResult tr;
			UTIL_TraceLine( centre, hc, ignore_monsters, h->edict(), &tr );
			if( tr.flFraction < 1.0f || UTIL_PointContents( centre ) == CONTENTS_SOLID )
				continue;
			Begin( what, 0.6f );
			g_s.hostage = h;
			g_s.hp0 = h->pev->health;
			CPlayerGrenade *gr = CPlayerGrenade::Throw( NULL, *d, centre, g_vecZero, 1.5f, "test" );
			gr->pev->movetype = MOVETYPE_NONE;
			gr->Detonate();
			return true;
		}
		Line( what, false, "no clear spot for the blast" );
		return true;
	}
	if( flash )
	{
		const tf_grenade::Def *d = tf_grenade::DefFor( WEAPON_FLASHBANG );
		if( !d )
		{
			Line( what, false, "no flashbang row" );
			return true;
		}
		const Vector hc = h->pev->origin + Vector( 0, 0, 30 );
		for( int k = 0; k < 72; k++ )
		{
			const float r = k * 5.0f / kRad2Deg;
			const Vector centre = hc + Vector( cosf( r ), sinf( r ), 0 ) * ( 4.0f * tf_hostage_rules::kInchesPerMeter );
			TraceResult tr;
			UTIL_TraceLine( centre, hc, ignore_monsters, h->edict(), &tr );
			if( tr.flFraction < 1.0f || UTIL_PointContents( centre ) == CONTENTS_SOLID )
				continue;
			Begin( what, 0.4f );
			g_s.hostage = h;
			g_s.hp0 = h->pev->health;
			g_s.voices0 = h->DevVoiceCount();
			CPlayerGrenade *gr = CPlayerGrenade::Throw( NULL, *d, centre, g_vecZero, 1.5f, "test" );
			gr->pev->movetype = MOVETYPE_NONE;
			gr->Detonate();
			return true;
		}
		Line( what, false, "no clear spot for the flash" );
		return true;
	}
	// death-floor <case>
	const char *which = CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "stand";
	Vector spot = h->pev->origin;
	if( !strcmp( which, "air" ))
		spot.z += 60.0f;
	else if( !strcmp( which, "stairs" ) || !strcmp( which, "ledge" ))
	{
		if( !FindSurface( h, !strcmp( which, "ledge" ), spot ))
		{
			Line( what, false, "case=%s: no such spot within 12 m of the hostage", which );
			return true;
		}
	}
	else if( strcmp( which, "stand" ))
	{
		Line( what, false, "unknown case %s (stand air stairs ledge)", which );
		return true;
	}
	if( CMD_ARGC() > 8 )		// P15cq.2a: an explicit spot (x y z of the origin) for any case, so one named ledge spot can be re-run
		spot = Vector( (float)atof( CMD_ARGV( 6 )), (float)atof( CMD_ARGV( 7 )), (float)atof( CMD_ARGV( 8 )));
	if( strcmp( which, "stand" ) || CMD_ARGC() > 8 )
	{
		UTIL_SetOrigin( h, spot );
		h->pev->velocity = g_vecZero;
		h->pev->flags &= ~FL_ONGROUND;
	}
	const int hitgroup = CMD_ARGC() > 3 ? atoi( CMD_ARGV( 3 )) : 0;
	const bool duck = CMD_ARGC() > 4 && !strcmp( CMD_ARGV( 4 ), "duck" );
	if( duck )
		h->SetDucked( true );
	h->m_LastHitGroup = hitgroup;
	const int wantRole = (int)tf_hostage_rules::DeathRoleFor( hitgroup, duck );
	ALERT( at_console, "TFHOSTAGETEST %s death-floor: case=%s killed at (%.0f %.0f %.0f) ent=%d\n", SpMp(), which, spot.x, spot.y, spot.z, h->entindex());
	Begin( "death-floor", 5.0f );
	g_s.hostage = h;
	g_s.wantRole = wantRole;
	g_s.flags = CMD_ARGC() > 5 && !strcmp( CMD_ARGV( 5 ), "shot" ) ? 7 : 0;
	strncpy( g_s.note, which, sizeof( g_s.note ) - 1 );
	h->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 1000.0f, DMG_BULLET );
	return true;
}

static void Cmd_Info_f( void )
{
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int n = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
	for( int i = 0; i < n; i++ )
		if( CNpcHostage *h = dynamic_cast<CNpcHostage *>( ents[i] ))
			ALERT( at_console, "TFHOSTAGE info ent=%d trait=%s state=%s hp=%.0f origin=(%.0f %.0f %.0f) voices=%d seq=%d\n", h->entindex(), tf_hostage_rules::TraitName( h->TraitOf()), CNpcHostage::StateName( h->GetState()),
				h->pev->health, h->pev->origin.x, h->pev->origin.y, h->pev->origin.z, h->DevVoiceCount(), h->pev->sequence );
	if( n == 0 )
		ALERT( at_console, "TFHOSTAGE info: no living hostage\n" );
}

static void Cmd_Camera_f( void )
{
	const bool on = CMD_ARGC() < 2 || atoi( CMD_ARGV( 1 )) != 0;
	CNpcHostage::DevIgnoreHost( on );
	ALERT( at_console, "TFHOSTAGE camera: the hostages %s the host\n", on ? "ignore" : "notice" );
}

static void Cmd_Trait_f( void )
{
	tf_hostage_rules::Trait t;
	if( CMD_ARGC() < 3 || !tf_hostage_rules::TraitFromName( CMD_ARGV( 2 ), t ))
	{
		ALERT( at_console, "usage: tf_dev_hostage_trait <entity index|all> <coward|neutral|brave>\n" );
		return;
	}
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int n = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
	const bool all = !strcmp( CMD_ARGV( 1 ), "all" );
	const int idx = atoi( CMD_ARGV( 1 ));
	int set = 0;
	for( int i = 0; i < n; i++ )
		if( CNpcHostage *h = dynamic_cast<CNpcHostage *>( ents[i] ))
			if( all || h->entindex() == idx )
			{
				h->DevSetTrait( t );
				set++;
			}
	ALERT( at_console, "TFHOSTAGE trait forced to %s on %d hostage(s)\n", tf_hostage_rules::TraitName( t ), set );
}

// tf_dev_hostage_route: for every living hostage, the route from its node to the node of the first rescue zone: with the hostage's own ability (walk, run) and with a player's, the links by style
static void Cmd_Route_f( void )
{
	Vector zc;
	if( !tf_nav_world::Loaded() || !tf_hostage_server::ZoneCentre( 0, zc ))
	{
		ALERT( at_console, "TFHOSTAGE route: no navigation or no zone\n" );
		return;
	}
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int n = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
	const tf_nav::AbilityMask masks[2] = { tf_nav::kAbilityFootOnly, tf_nav::kAbilityPlayerLike };
	int noHostage = 0;
	for( int i = 0; i < tf_nav_world::Graph().Count(); i++ )
		noHostage += ( tf_nav_world::Graph().At( i ).flags & tf_nav::kNodeNoHostage ) ? 1 : 0;
	ALERT( at_console, "TFHOSTAGE route: %d nodes, %d flagged kNodeNoHostage (the hostage search never uses them)\n", tf_nav_world::Graph().Count(), noHostage );
	for( int i = 0; i < n; i++ )
	{
		CNpcHostage *h = dynamic_cast<CNpcHostage *>( ents[i] );
		if( !h )
			continue;
		for( int k = 0; k < 2; k++ )
		{
			tf_nav_world::ResetSearchBudget();
			const int from = tf_nav_world::NearestReachableNode( h->FeetPos(), masks[k], h->edict());
			const int to = tf_nav_world::NearestReachableNode( Vector( zc.x, zc.y, zc.z - 60.0f ), masks[k], nullptr );
			tf_nav::Path *p = new tf_nav::Path();
			const tf_nav::SearchResult r = tf_nav_world::FindPath( from, to, masks[k], nullptr, gpGlobals->time, *p, k == 0 ? h->DevLinkCost() : nullptr );
			int style[8] = {};
			for( int j = 0; r == tf_nav::SearchResult::Found && j + 1 < p->count; j++ )
			{
				const tf_nav::Node &a = tf_nav_world::Graph().At( p->nodes[j] );
				for( int s = 0; s < a.linkCount; s++ )
					if( a.links[s].to == p->nodes[j + 1] )
					{
						style[(int)tf_nav::StyleFor( tf_nav_world::Graph(), p->nodes[j], s, masks[k] )]++;
						break;
					}
			}
			ALERT( at_console, "TFHOSTAGE route ent=%d trait=%s %s from=%d to=%d result=%s nodes=%d cost=%.0f walk=%d run=%d crouch=%d jump=%d ladder=%d swim=%d drop=%d crouchjump=%d\n", h->entindex(), tf_hostage_rules::TraitName( h->TraitOf()),
				k == 0 ? "hostage(walk|run)" : "player", from, to, tf_nav::SearchResultName( r ), p->count, p->cost, style[0], style[1], style[2], style[3], style[4], style[5], style[6], style[7] );
			delete p;
		}
	}
}

// P15cm.7d (H51): tf_dev_hostage_review: the hostage routes of the map, room by room (the evidence of the review of cs_italy's waypoints). TFREVIEW lines: the graph's links by kind and how many fail the hull probe,
// every rescue zone (box, floor, the goal nodes of each stage), and for every living hostage the route to the rescue spot of each stage with every link (kind, flat length, height difference, narrow, probe)
static const char *StyleName( tf_nav::MoveStyle s )
{
	switch( s )
	{
	case tf_nav::MoveStyle::Walk: return "walk";
	case tf_nav::MoveStyle::Run: return "run";
	case tf_nav::MoveStyle::Crouch: return "crouch";
	case tf_nav::MoveStyle::Jump: return "jump";
	case tf_nav::MoveStyle::Ladder: return "ladder";
	case tf_nav::MoveStyle::Swim: return "swim";
	case tf_nav::MoveStyle::Drop: return "drop";
	case tf_nav::MoveStyle::CrouchJump: return "crouchjump";
	default: return "?";
	}
}

static void Cmd_Review_f( void )
{
	if( !tf_nav_world::Loaded())
	{
		ALERT( at_console, "TFREVIEW no navigation\n" );
		return;
	}
	const tf_nav::Graph &g = tf_nav_world::Graph();
	const tf_nav::ILinkCost *lc = tf_hostage_server::HostageLinkCost();
	const tf_nav::IReachProbe &probe = tf_nav_world::HullProbe( nullptr );
	if( CMD_ARGC() >= 2 && !strcmp( CMD_ARGV( 1 ), "probe" ))
	{
		// tf_dev_hostage_review probe: every hostage-allowed walk, run or crouch link whose straight hull probe fails (the walk of a hostage slides along a wall, but it cannot walk through one)
		for( int i = 0; i < g.Count(); i++ )
		{
			const tf_nav::Node &a = g.At( i );
			for( int s = 0; s < a.linkCount; s++ )
			{
				if( !lc->Allowed( i, s ) || !g.LinkAllowed( i, s, tf_hostage_rules::kAbilityHostage ))
					continue;
				const tf_nav::MoveStyle sty = tf_nav::StyleFor( g, i, s, tf_hostage_rules::kAbilityHostage );
				if( sty != tf_nav::MoveStyle::Walk && sty != tf_nav::MoveStyle::Run && sty != tf_nav::MoveStyle::Crouch )
					continue;
				const tf_nav::Node &b = g.At( a.links[s].to );
				tf_nav::Vec3 to = b.floor;
				to.z += 1.0f;
				if( probe.Direct( a.floor, to ))
					continue;
				const float dx = b.floor.x - a.floor.x, dy = b.floor.y - a.floor.y;
				ALERT( at_console, "TFREVIEW probe-fail %d->%d %s flat=%.0f dz=%.0f from=(%.0f %.0f %.0f) to=(%.0f %.0f %.0f)\n", i, (int)a.links[s].to, StyleName( sty ), sqrtf( dx * dx + dy * dy ), b.floor.z - a.floor.z, a.floor.x, a.floor.y, a.floor.z, b.floor.x, b.floor.y, b.floor.z );
			}
		}
		return;
	}
	if( CMD_ARGC() >= 2 && !strcmp( CMD_ARGV( 1 ), "nodes" ))
	{
		// tf_dev_hostage_review nodes <minZ> <maxZ>: every node with its floor z in that range and all its links (the player view of the link, whether a hostage may take it)
		const float lo = CMD_ARGC() > 2 ? (float)atof( CMD_ARGV( 2 )) : -1e9f, hi = CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : 1e9f;
		for( int i = 0; i < g.Count(); i++ )
		{
			const tf_nav::Node &a = g.At( i );
			if( a.floor.z < lo || a.floor.z > hi )
				continue;
			ALERT( at_console, "TFREVIEW node %d floor=(%.0f %.0f %.0f) flags=0x%x comp=%d links=%d\n", i, a.floor.x, a.floor.y, a.floor.z, (unsigned)a.flags, tf_hostage_server::HostageComponent( i, gpGlobals->time ), (int)a.linkCount );
			for( int s = 0; s < a.linkCount; s++ )
			{
				const tf_nav::Node &b = g.At( a.links[s].to );
				const tf_nav::MoveStyle sty = tf_nav::StyleFor( g, i, s, tf_nav::kAbilityPlayerLike );
				const float dx = b.floor.x - a.floor.x, dy = b.floor.y - a.floor.y;
				ALERT( at_console, "TFREVIEW   %d->%d style=%s flags=0x%x derived=%d flat=%.0f dz=%.0f hostage=%s to=(%.0f %.0f %.0f) comp=%d\n", i, (int)a.links[s].to, StyleName( sty ), (unsigned)a.links[s].flags, (int)a.links[s].derived, sqrtf( dx * dx + dy * dy ), b.floor.z - a.floor.z,
					lc->Allowed( i, s ) && g.LinkAllowed( i, s, tf_hostage_rules::kAbilityHostage ) ? "yes" : "NO", b.floor.x, b.floor.y, b.floor.z, tf_hostage_server::HostageComponent( a.links[s].to, gpGlobals->time ));
			}
		}
		return;
	}
	int dropLinks = 0, dropClosed = 0;
	int links = 0, allowed = 0, failProbe = 0, narrow = 0, kind[8] = {}, failKind[8] = {}, rescueNodes = 0;
	for( int i = 0; i < g.Count(); i++ )
	{
		const tf_nav::Node &a = g.At( i );
		rescueNodes += ( a.flags & tf_nav::kNodeRescue ) ? 1 : 0;
		for( int s = 0; s < a.linkCount; s++ )
		{
			links++;
			if( a.links[s].derived & tf_nav::kLinkDerivedDrop )
			{
				dropLinks++;
				if( g.LinkAllowed( i, s, tf_hostage_rules::kAbilityHostage ) && !lc->Allowed( i, s ))
					dropClosed++;
			}
			if( !lc->Allowed( i, s ) || !g.LinkAllowed( i, s, tf_hostage_rules::kAbilityHostage ))
				continue;
			allowed++;
			const tf_nav::MoveStyle st = tf_nav::StyleFor( g, i, s, tf_hostage_rules::kAbilityHostage );
			const int k = (int)st < 8 ? (int)st : 7;
			kind[k]++;
			tf_nav::Vec3 to = g.At( a.links[s].to ).floor;
			to.z += 1.0f;
			if( st == tf_nav::MoveStyle::Walk || st == tf_nav::MoveStyle::Run || st == tf_nav::MoveStyle::Crouch )
				if( !probe.Direct( a.floor, to ))
				{
					failProbe++;
					failKind[k]++;
				}
			if( tf_hostage_server::LinkNarrow( i, a.links[s].to ))
				narrow++;
		}
	}
	ALERT( at_console, "TFREVIEW graph nodes=%d links=%d hostage-allowed=%d walk=%d run=%d crouch=%d jump=%d drop=%d narrow=%d walk-links-failing-the-probe=%d (walk %d run %d crouch %d) rescue-flagged-nodes=%d drop-links=%d closed-for-hostages=%d no-hostage-relaxed=%d\n", g.Count(), links, allowed,
		kind[0], kind[1], kind[2], kind[3], kind[6], narrow, failProbe, failKind[0], failKind[1], failKind[2], rescueNodes, dropLinks, dropClosed, tf_hostage_server::NoHostageRelaxed() ? 1 : 0 );
	const int nz = tf_hostage_server::ZoneCount();
	static unsigned char flags[tf_nav::kMaxNodes];
	static int zoneOf[tf_nav::kMaxNodes];
	for( int z = 0; z < nz; z++ )
	{
		Vector c, p;
		tf_hostage_server::ZoneCentre( z, c );
		tf_hostage_server::ZonePoint( z, p );
		int stageN[tf_hostage_server::kStageCount];
		for( int st = 0; st < tf_hostage_server::kStageCount; st++ )
			stageN[st] = tf_hostage_server::MarkZoneGoals( flags, zoneOf, tf_nav::kMaxNodes, -1, st, gpGlobals->time );
		ALERT( at_console, "TFREVIEW zone=%d centre=(%.0f %.0f %.0f) floor-under=(%.0f %.0f %.0f) half-width=%.0f goals deep=%d inside=%d approach=%d inside-any=%d\n", z, c.x, c.y, c.z, p.x, p.y, p.z, tf_hostage_server::ZoneHalfWidth( z ), stageN[0], stageN[1], stageN[2], stageN[3] );
		tf_hostage_server::MarkZoneGoals( flags, zoneOf, tf_nav::kMaxNodes, -1, tf_hostage_server::kStageApproach, gpGlobals->time );
		for( int i = 0; i < g.Count(); i++ )
			if( flags[i] && zoneOf[i] == z )
				ALERT( at_console, "TFREVIEW zone=%d approach-node=%d floor=(%.0f %.0f %.0f) flat=%.0f dz=%.0f comp=%d flags=0x%x\n", z, i, g.At( i ).floor.x, g.At( i ).floor.y, g.At( i ).floor.z, ( Vector( g.At( i ).floor.x, g.At( i ).floor.y, 0 ) - Vector( p.x, p.y, 0 )).Length(), p.z - g.At( i ).floor.z, tf_hostage_server::HostageComponent( i, gpGlobals->time ), (unsigned)g.At( i ).flags );
		int cand[16];
		const int n = g.NearestCandidates( tf_nav_world::FromVector( p ), tf_hostage_rules::kAbilityHostage, 700.0f, cand, 16 );
		for( int k = 0; k < n; k++ )
		{
			const tf_nav::Node &nd = g.At( cand[k] );
			tf_nav::Vec3 to = tf_nav_world::FromVector( p );
			to.z += 1.0f;
			ALERT( at_console, "TFREVIEW zone=%d near-node=%d floor=(%.0f %.0f %.0f) flat=%.0f dz=%.0f comp=%d direct-to-middle=%d flags=0x%x\n", z, cand[k], nd.floor.x, nd.floor.y, nd.floor.z, ( Vector( nd.floor.x, nd.floor.y, 0 ) - Vector( p.x, p.y, 0 )).Length(), p.z - nd.floor.z,
				tf_hostage_server::HostageComponent( cand[k], gpGlobals->time ), probe.Direct( nd.floor, to ) ? 1 : 0, (unsigned)nd.flags );
		}
	}
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int nh = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
	for( int i = 0; i < nh; i++ )
	{
		CNpcHostage *h = dynamic_cast<CNpcHostage *>( ents[i] );
		if( !h )
			continue;
		const int from = tf_nav_world::NearestReachableNode( h->FeetPos(), tf_hostage_rules::kAbilityHostage, h->edict());
		ALERT( at_console, "TFREVIEW hostage ent=%d at=(%.0f %.0f %.0f) node=%d comp=%d\n", h->entindex(), h->FeetPos().x, h->FeetPos().y, h->FeetPos().z, from, tf_hostage_server::HostageComponent( from, gpGlobals->time ));
		if( from < 0 )
			continue;
		for( int st = 0; st < tf_hostage_server::kStageCount; st++ )
		{
			if( tf_hostage_server::MarkZoneGoals( flags, zoneOf, tf_nav::kMaxNodes, st < tf_hostage_server::kStageInsideAny ? from : -1, st, gpGlobals->time ) <= 0 )
				continue;
			tf_nav_world::ResetSearchBudget();
			tf_nav::Path *p = new tf_nav::Path();
			const tf_nav::SearchResult r = tf_nav_world::FindPathToAny( from, flags, tf_hostage_rules::kAbilityHostage, nullptr, gpGlobals->time, *p, lc, tf_nav_danger::kNoDanger );
			ALERT( at_console, "TFREVIEW hostage ent=%d stage=%d result=%s nodes=%d cost=%.0f goal=%d zone=%d\n", h->entindex(), st, tf_nav::SearchResultName( r ), p->count, p->cost, p->count > 0 ? p->nodes[p->count - 1] : -1, p->count > 0 ? zoneOf[p->nodes[p->count - 1]] : -1 );
			if( r == tf_nav::SearchResult::Found )
			{
				for( int j = 0; j + 1 < p->count; j++ )
				{
					const tf_nav::Node &a = g.At( p->nodes[j] );
					const tf_nav::Node &b = g.At( p->nodes[j + 1] );
					for( int s = 0; s < a.linkCount; s++ )
						if( a.links[s].to == p->nodes[j + 1] )
						{
							const tf_nav::MoveStyle sty = tf_nav::StyleFor( g, p->nodes[j], s, tf_hostage_rules::kAbilityHostage );
							tf_nav::Vec3 to = b.floor;
							to.z += 1.0f;
							const float dx = b.floor.x - a.floor.x, dy = b.floor.y - a.floor.y;
							const bool bad = ( sty == tf_nav::MoveStyle::Walk || sty == tf_nav::MoveStyle::Run || sty == tf_nav::MoveStyle::Crouch ) && !probe.Direct( a.floor, to );
							ALERT( at_console, "TFREVIEW   link %d->%d %s flat=%.0f dz=%.0f narrow=%d probe=%s from=(%.0f %.0f %.0f) to=(%.0f %.0f %.0f)\n", p->nodes[j], p->nodes[j + 1], StyleName( sty ), sqrtf( dx * dx + dy * dy ), b.floor.z - a.floor.z,
								tf_hostage_server::LinkNarrow( p->nodes[j], p->nodes[j + 1] ) ? 1 : 0, bad ? "FAIL" : "ok", a.floor.x, a.floor.y, a.floor.z, b.floor.x, b.floor.y, b.floor.z );
							break;
						}
				}
			}
			delete p;
			if( r == tf_nav::SearchResult::Found )
				break;
		}
	}
	ALERT( at_console, "TFREVIEW done\n" );
}

static void Cmd_Cam_f( void )
{
	if( CMD_ARGC() < 2 || !strcmp( CMD_ARGV( 1 ), "off" ))
	{
		g_cam.on = false;
		ALERT( at_console, "TFHOSTAGE cam off\n" );
		return;
	}
	g_cam.on = true;
	g_cam.n = atoi( CMD_ARGV( 1 ));
	g_cam.dist = CMD_ARGC() > 2 ? (float)atof( CMD_ARGV( 2 )) : 220.0f;
	g_cam.yaw = CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : 40.0f;
	g_cam.height = CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 90.0f;
	ALERT( at_console, "TFHOSTAGE cam on: hostage %d dist=%.0f yaw=%.0f height=%.0f\n", g_cam.n, g_cam.dist, g_cam.yaw, g_cam.height );
}

static void Cmd_Gunfight_f( void )
{
	if( CMD_ARGC() < 4 )
	{
		ALERT( at_console, "usage: tf_dev_hostage_gunfight <x> <y> <z>: a gunshot and its impact at that point (the hostages within 10 m hear a gunfight for 3 s)\n" );
		return;
	}
	const Vector p( (float)atof( CMD_ARGV( 1 )), (float)atof( CMD_ARGV( 2 )), (float)atof( CMD_ARGV( 3 )));
	tf_hostage_server::NoteShot( p );
	tf_hostage_server::NoteImpact( p );
	ALERT( at_console, "TFHOSTAGE gunfight injected at (%.0f %.0f %.0f) marks=%d\n", p.x, p.y, p.z, tf_hostage_server::FightMarkCount());
}

static void Cmd_Roll_f( void )
{
	if( CMD_ARGC() < 2 || !strcmp( CMD_ARGV( 1 ), "off" ))
	{
		tf_hostage_server::SetForcedRoll( -1.0f );
		ALERT( at_console, "TFHOSTAGE roll: random again\n" );
		return;
	}
	const float r = (float)atof( CMD_ARGV( 1 ));
	tf_hostage_server::SetForcedRoll( r < 0.0f ? 0.0f : ( r > 0.99999f ? 0.99999f : r ));
	ALERT( at_console, "TFHOSTAGE roll: every call rolls %.2f until tf_dev_hostage_roll off\n", tf_hostage_server::ForcedRoll());
}

static void Cmd_MemRoll_f( void )
{
	if( CMD_ARGC() < 2 || !strcmp( CMD_ARGV( 1 ), "off" ))
	{
		tf_hostage_server::SetForcedMemoryRoll( -1.0f );
		ALERT( at_console, "TFHOSTAGE memroll: random again\n" );
		return;
	}
	const float r = (float)atof( CMD_ARGV( 1 ));
	tf_hostage_server::SetForcedMemoryRoll( r < 0.0f ? 0.0f : ( r > 0.99999f ? 0.99999f : r ));
	ALERT( at_console, "TFHOSTAGE memroll: every round-start refusal roll and the penalty roll is %.2f until tf_dev_hostage_memroll off\n", r );
}

static void Cmd_Memory_f( void ) { tf_hostage_server::PrintMemory(); }
static void Cmd_MemoryClear_f( void ) { tf_hostage_server::ClearMemory(); ALERT( at_console, "TFHOSTAGE memory cleared by tf_dev_hostage_memory_clear\n" ); }

void RegisterCommands( void )
{
	CVAR_REGISTER( &tf_hostage_server::tf_dev_hostage_strict );	// P15ct.7
	CVAR_REGISTER( &tf_hostage_server::tf_dev_hostage_zonerun );	// P15ct.8
	CVAR_REGISTER( &tf_hostage_server::tf_dev_hostage_walkblock );	// P15ct.8
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_memroll", Cmd_MemRoll_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_memory", Cmd_Memory_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_memory_clear", Cmd_MemoryClear_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_route", Cmd_Route_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_review", Cmd_Review_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_links", Cmd_Links_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_cam", Cmd_Cam_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_gunfight", Cmd_Gunfight_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_roll", Cmd_Roll_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_info", Cmd_Info_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_trait", Cmd_Trait_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_camera", Cmd_Camera_f );
}
}
#endif
