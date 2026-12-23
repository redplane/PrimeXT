/*
tf_bot_bombdrop_test.cpp - Tactical Force P15cf.1: the live checks of the dropped C4 (test build only)
tf_test_bombdrop <stage> [args], every result a line "TFBOMBDROPTEST stage=<s> ... ok|FAIL":
  learn                      ok when a C4 lies dropped, every living Rebel bot holds BombKind::Dropped with its position, exactly one is the fetcher and no Rebel escorts to a site
  sfknow none|all            none: ok when no Special Force bot holds the position and the team has not seen it; all: ok when the team has seen it and every living Special Force bot holds it
  guards <n|auto>            auto: n is the rule (2, or 1 at 3 players or fewer, never more than the bots). ok when exactly n Special Force bots are drop guards (role drop-guard, a spot picked); prints the Special Force team size
  giveup                     ok when the fetch was given up: no fetcher, no Rebel goes to the bomb
  reset                      ok when no drop, no latch, no guard and no fetcher is left
  movebox here|<x y z>|offgraph   moves the lying C4 (the host's origin, a point, or a spot more than 520 u from every graph node)
  see <player|sfhuman>       puts that Special Force player on a graph node with a clear line to the lying C4, looking at it
  killguard                  kills the first drop guard (no frag or death change)
  guardcam [dist] [up]       the host (noclip) behind the first guard looking along his view, for the screenshots
  bombcam [dist] [up]        the host (noclip) beside the lying C4 looking at it
  botcam fetcher|carrier|guard [dist] [up]   the host (noclip) beside that bot looking at him
  dropc4 [player]            the player (default the host) drops his C4 on purpose
  status                     the drop, the fetcher, the Rebels' and Special Force bots' roles
  sched <seconds> <command...>   runs the server command after that many seconds (prefix the command with "c:" to run it as the host's client command, e.g. c:screenshot)
Summary: "TFBOMBDROPTEST summary pass=<n> fail=<n>" after every stage.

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
#include "gamerules.h"
#include "tf_bomb_drop.h"
#include "tf_bomb_vis.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_dropped_bomb.h"
#include "bot/tf_bot_team.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot_map.h"
#include "nav/tf_nav_world.h"
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <math.h>

namespace
{
struct Job
{
	float at;
	bool client;
	char cmd[256];
};
Job g_jobs[64];
int g_nJobs = 0;
int g_pass = 0, g_fail = 0;
constexpr float kRad2Deg = 180.0f / 3.14159265f;

void Line( const char *stage, bool ok, const char *fmt, ... )
{
	char buf[400];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	ALERT( at_console, "TFBOMBDROPTEST stage=%s %s %s\n", stage, buf, ok ? "ok" : "FAIL" );
	if( ok )
		g_pass++;
	else
		g_fail++;
}

CBaseEntity *LyingBomb( void )
{
	CBaseEntity *e = nullptr;
	tf_bomb_vis::Kind kind;
	CBasePlayer *carrier = nullptr;
	return tf_bomb_vis::Current( e, kind, carrier ) && kind == tf_bomb_vis::Kind::Dropped ? e : nullptr;
}

bool Living( int i, tf_teams::Team team, CBasePlayer *&p )
{
	p = (CBasePlayer *)UTIL_PlayerByIndex( i );
	return p && p->IsPlayer() && p->IsAlive() && p->m_tfTeam == team;
}

void Learn( void )
{
	const tf_bomb_drop::Drop &d = tf_bomb_drop::Current();
	int rebels = 0, known = 0, fetchers = 0, toBomb = 0, siteEscorts = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p;
		CTfBot *b = tf_bot_manager::Find( i );
		if( !b || !Living( i, tf_teams::Team::Rebel, p ))
			continue;
		rebels++;
		tf_bot::Vec3 bp;
		if( b->Mem().Bomb() == tf_bot::BombKind::Dropped && b->Mem().BombPos( bp ) && ( Vector( bp.x, bp.y, bp.z ) - d.pos ).Length() < 64.0f )
			known++;
		if( tf_bot_team::Fetcher() == i )
			fetchers++;
		if( b->MissionRole() == tf_bot::Role::Escort && b->ToBomb())
			toBomb++;
		else if( b->MissionRole() == tf_bot::Role::Escort )
			siteEscorts++;
	}
	const bool ok = d.active && rebels > 0 && known == rebels && fetchers == 1 && siteEscorts == 0 && toBomb == rebels - 1;
	Line( "learn", ok, "drop=%d seq=%d rebels=%d known=%d fetchers=%d toBomb=%d siteEscorts=%d gaveUp=%d", d.active ? 1 : 0, d.seq, rebels, known, fetchers, toBomb, siteEscorts, d.gaveUp ? 1 : 0 );
}

void SfKnow( bool all )
{
	const tf_bomb_drop::Drop &d = tf_bomb_drop::Current();
	int sf = 0, holding = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p;
		CTfBot *b = tf_bot_manager::Find( i );
		if( !b || !Living( i, tf_teams::Team::SpecialForce, p ))
			continue;
		sf++;
		tf_bot::Vec3 bp;
		if( b->Mem().Bomb() == tf_bot::BombKind::Dropped && b->Mem().BombPos( bp ))
			holding++;
	}
	const bool ok = d.active && ( all ? ( d.sfKnows && holding == sf ) : ( !d.sfKnows && holding == 0 ));
	Line( all ? "sfknow-all" : "sfknow-none", ok, "drop=%d sfKnows=%d seenBy=%d sfBots=%d holdingPosition=%d", d.active ? 1 : 0, d.sfKnows ? 1 : 0, d.seenBy, sf, holding );
}

void Guards( int want )
{
	bool autoWant = want < 0;
	int guards = 0, spots = 0, sfPlayers = 0, bots = 0;
	char who[96] = "";
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p;
		if( !Living( i, tf_teams::Team::SpecialForce, p ))
			continue;
		sfPlayers++;
		CTfBot *b = tf_bot_manager::Find( i );
		if( !b )
			continue;
		bots++;
		if( tf_bot_team::IsDropGuard( i ) && b->MissionRole() == tf_bot::Role::DropGuard )
		{
			guards++;
			if( b->GuardNode() >= 0 )
				spots++;
			snprintf( who + strlen( who ), sizeof( who ) - strlen( who ), "%d%s ", i, b->GuardArrived() ? "(arrived)" : "" );
		}
	}
	if( autoWant )
		want = tf_bot::DropGuardCount( sfPlayers, bots );		// the rule: 2, or 1 when the Special Force team has 3 players or fewer, never more than the bots
	Line( "guards", guards == want && spots == guards, "want=%d guards=%d withSpot=%d sfPlayers=%d sfBots=%d who=%s", want, guards, spots, sfPlayers, bots, who );
}

void GiveUp( void )
{
	const tf_bomb_drop::Drop &d = tf_bomb_drop::Current();
	int fetching = 0, toBomb = 0, rebels = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p;
		CTfBot *b = tf_bot_manager::Find( i );
		if( !b || !Living( i, tf_teams::Team::Rebel, p ))
			continue;
		rebels++;
		if( b->MissionRole() == tf_bot::Role::Fetch )
			fetching++;
		if( b->ToBomb())
			toBomb++;
	}
	Line( "giveup", d.active && d.gaveUp && tf_bot_team::Fetcher() == 0 && fetching == 0 && toBomb == 0 && tf_bot_team::DropGivenUp(), "drop=%d gaveUp=%d fetcher=%d fetching=%d toBomb=%d rebels=%d", d.active ? 1 : 0, d.gaveUp ? 1 : 0, tf_bot_team::Fetcher(), fetching, toBomb, rebels );
}

void ResetCheck( void )
{
	const tf_bomb_drop::Drop &d = tf_bomb_drop::Current();
	int guards = 0;
	for( int i = 1; i < 33; i++ )
		if( tf_bot_team::IsDropGuard( i ))
			guards++;
	Line( "reset", !d.active && !d.sfKnows && !d.gaveUp && !tf_bomb_drop::SpecialForceKnows() && guards == 0 && tf_bot_team::Fetcher() == 0, "drop=%d sfKnows=%d gaveUp=%d guards=%d fetcher=%d", d.active ? 1 : 0, d.sfKnows ? 1 : 0, d.gaveUp ? 1 : 0, guards, tf_bot_team::Fetcher() );
}

void MoveBox( void )
{
	CBaseEntity *e = LyingBomb();
	if( !e )
	{
		Line( "movebox", false, "no C4 lies on the ground" );
		return;
	}
	Vector to = e->pev->origin;
	const char *a = CMD_ARGV( 2 );
	if( !strcmp( a, "here" ))
	{
		CBaseEntity *h = CBaseEntity::Instance( INDEXENT( 1 ));
		to = h->pev->origin;
	}
	else if( !strcmp( a, "offgraph" ))
	{
		// a spot on the floor more than 520 u from every graph node (the C4 cannot be walked to): a coarse scan of the world, the nearest to the C4 that qualifies
		bool found = false;
		float bestD = 1e9f;
		for( float x = -4096.0f; x <= 4096.0f; x += 128.0f )
			for( float y = -4096.0f; y <= 4096.0f; y += 128.0f )
			{
				TraceResult tr;
				UTIL_TraceLine( Vector( x, y, 2048.0f ), Vector( x, y, -2048.0f ), ignore_monsters, nullptr, &tr );
				if( tr.fAllSolid || tr.flFraction >= 1.0f || tr.vecPlaneNormal.z < 0.7f )
					continue;
				const Vector floor = tr.vecEndPos + Vector( 0, 0, 24 );
				if( POINT_CONTENTS( floor ) != CONTENTS_EMPTY )
					continue;
				int cand[1];
				if( tf_nav_world::Graph().NearestCandidates( tf_nav_world::FromVector( floor ), tf_bot_nav::kMask, 520.0f, cand, 1 ) > 0 )
					continue;
				const float d = ( floor - e->pev->origin ).Length();
				if( d < bestD )
				{
					bestD = d;
					to = floor;
					found = true;
				}
			}
		if( !found )
		{
			Line( "movebox", false, "no spot more than 520 u from every node" );
			return;
		}
	}
	else if( CMD_ARGC() >= 5 )
		to = Vector( (float)atof( CMD_ARGV( 2 )), (float)atof( CMD_ARGV( 3 )), (float)atof( CMD_ARGV( 4 )));
	UTIL_SetOrigin( e, to );
	e->pev->velocity = g_vecZero;
	Line( "movebox", true, "to=(%.0f %.0f %.0f)", to.x, to.y, to.z );
}

void See( void )
{
	CBaseEntity *e = LyingBomb();
	CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 2 )));
	if( !strcmp( CMD_ARGV( 2 ), "sfhuman" ))		// the first living human Special Force player
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *q = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( q && q->IsPlayer() && q->IsAlive() && q->m_tfTeam == tf_teams::Team::SpecialForce && !FBitSet( q->pev->flags, FL_FAKECLIENT ))
				p = q;
		}
	if( !e || !p || !p->IsPlayer() || !p->IsAlive())
	{
		Line( "see", false, "no C4 on the ground or no such living player" );
		return;
	}
	int cand[64];
	const int n = tf_nav_world::Graph().NearestCandidates( tf_nav_world::FromVector( e->pev->origin ), tf_bot_nav::kMask, 700.0f, cand, 64 );
	for( int i = 0; i < n; i++ )
	{
		const Vector floor = tf_bot_map::Floor( cand[i] );
		const float dist = ( floor - e->pev->origin ).Length();
		if( dist < 250.0f )
			continue;
		TraceResult tr;
		UTIL_TraceLine( floor + Vector( 0, 0, 64 ), e->pev->origin + Vector( 0, 0, 8 ), ignore_monsters, e->edict(), &tr );
		if( tr.flFraction < 0.999f )
			continue;
		const Vector d = e->pev->origin - floor;
		const float yaw = atan2f( d.y, d.x ) * kRad2Deg;
		UTIL_SetOrigin( p, floor + Vector( 0, 0, 36 ));
		p->pev->velocity = g_vecZero;
		p->pev->angles = p->pev->v_angle = Vector( 0, yaw, 0 );
		p->pev->fixangle = 1;
		Line( "see", true, "player=%d at=(%.0f %.0f %.0f) dist=%.0f", p->entindex(), floor.x, floor.y, floor.z, dist );
		return;
	}
	Line( "see", false, "no node with a clear line to the C4 within 700 u" );
}

// the first living drop guard; one that stands at his spot comes first (the evidence cameras)
CBasePlayer *FirstGuard( void )
{
	CBasePlayer *any = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p;
		if( !tf_bot_team::IsDropGuard( i ) || !Living( i, tf_teams::Team::SpecialForce, p ))
			continue;
		CTfBot *b = tf_bot_manager::Find( i );
		if( b && b->GuardArrived())
			return p;
		if( !any )
			any = p;
	}
	return any;
}

void KillGuard( void )
{
	CBasePlayer *p = FirstGuard();
	if( !p )
	{
		Line( "killguard", false, "no guard" );
		return;
	}
	const float frags = p->pev->frags;
	const int deaths = p->m_iDeaths;
	p->pev->health = 0;
	p->Killed( p->pev, GIB_NEVER );
	p->pev->frags = frags;
	p->m_iDeaths = deaths;
	Line( "killguard", true, "slot=%d", p->entindex());
}

// the host (noclip, sv_cheats 1) at pos looking at `look`: the dev client command tf_dev_setpos sets the origin and the view in one go (yaw, pitch positive = down)
void PlaceHost( const Vector &pos, const Vector &look )
{
	edict_t *host = INDEXENT( 1 );
	if( FNullEnt( host ))
		return;
	host->v.movetype = MOVETYPE_NOCLIP;
	const Vector d = look - ( pos + Vector( 0, 0, 17 ));
	const float hd = sqrtf( d.x * d.x + d.y * d.y );
	const float yaw = atan2f( d.y, d.x ) * kRad2Deg, pitch = -atan2f( d.z, hd > 1.0f ? hd : 1.0f ) * kRad2Deg;
	CLIENT_COMMAND( host, "tf_dev_setpos %.0f %.0f %.0f %.1f %.1f\n", pos.x, pos.y, pos.z, yaw, pitch );
}

void GuardCam( void )
{
	CBasePlayer *p = FirstGuard();
	if( !p )
	{
		Line( "guardcam", false, "no guard" );
		return;
	}
	const float dist = CMD_ARGC() > 2 ? (float)atof( CMD_ARGV( 2 )) : 110.0f, up = CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : 40.0f;
	const float yaw = p->pev->v_angle.y / kRad2Deg;
	Vector pos = p->pev->origin - Vector( cosf( yaw ), sinf( yaw ), 0.0f ) * dist + Vector( 0, 0, up );
	for( float k = dist; POINT_CONTENTS( pos ) == CONTENTS_SOLID && k > 30.0f; k -= 15.0f )
		pos = p->pev->origin - Vector( cosf( yaw ), sinf( yaw ), 0.0f ) * k + Vector( 0, 0, up );
	CBaseEntity *bomb = LyingBomb();
	PlaceHost( pos, bomb ? bomb->pev->origin : p->pev->origin + Vector( cosf( yaw ), sinf( yaw ), 0.0f ) * 300.0f );
	Line( "guardcam", true, "guard=%d", p->entindex());
}

// botcam fetcher|carrier|guard [dist] [up]: the host (noclip) beside that bot, looking at his chest
void BotCam( void )
{
	const char *who = CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "fetcher";
	int idx = 0;
	if( !strcmp( who, "fetcher" ))
		idx = tf_bot_team::Fetcher();
	else if( !strcmp( who, "carrier" ))
		idx = tf_bot_team::CarrierIndex();
	else if( CBasePlayer *g = FirstGuard())
		idx = g->entindex();
	CBasePlayer *p = idx > 0 ? (CBasePlayer *)UTIL_PlayerByIndex( idx ) : nullptr;
	if( !p || !p->IsAlive())
	{
		Line( "botcam", false, "no such bot (%s)", who );
		return;
	}
	const float dist = CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : 130.0f, up = CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 30.0f;
	const float yaw = p->pev->v_angle.y / kRad2Deg;
	Vector pos = p->pev->origin + Vector( sinf( yaw ), -cosf( yaw ), 0.0f ) * dist + Vector( 0, 0, up );		// to the bot's right
	for( float k = dist; POINT_CONTENTS( pos ) == CONTENTS_SOLID && k > 40.0f; k -= 15.0f )
		pos = p->pev->origin + Vector( sinf( yaw ), -cosf( yaw ), 0.0f ) * k + Vector( 0, 0, up );
	PlaceHost( pos, p->pev->origin + Vector( 0, 0, 20 ));
	Line( "botcam", true, "%s=%d", who, idx );
}

void BombCam( void )
{
	CBaseEntity *e = LyingBomb();
	if( !e )
	{
		Line( "bombcam", false, "no C4 on the ground" );
		return;
	}
	const float dist = CMD_ARGC() > 2 ? (float)atof( CMD_ARGV( 2 )) : 150.0f, up = CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : 70.0f;
	Vector pos = e->pev->origin + Vector( dist, 0, up );
	for( float k = dist; POINT_CONTENTS( pos ) == CONTENTS_SOLID && k > 30.0f; k -= 15.0f )
		pos = e->pev->origin + Vector( k, 0, up );
	PlaceHost( pos, e->pev->origin );
	Line( "bombcam", true, "bomb=(%.0f %.0f %.0f)", e->pev->origin.x, e->pev->origin.y, e->pev->origin.z );
}

void DropC4( void )
{
	CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 1 );
	if( !p || !p->IsPlayer() || !p->IsAlive())
	{
		Line( "dropc4", false, "no such living player" );
		return;
	}
	for( int s = 0; s < MAX_ITEM_TYPES; s++ )
		for( CBasePlayerItem *it = p->m_rgpPlayerItems[s]; it; it = it->m_pNext )
			if( it->TF_IsBomb())
			{
				Line( "dropc4", p->TF_DropItem( it ), "player=%d", p->entindex());
				return;
			}
	Line( "dropc4", false, "player=%d carries no C4", p->entindex());
}

void Status( void )
{
	const tf_bomb_drop::Drop &d = tf_bomb_drop::Current();
	ALERT( at_console, "TFBOMBDROPTEST status drop=%d seq=%d pos=(%.0f %.0f %.0f) since=%.1f sfKnows=%d seenBy=%d gaveUp=%d fetcher=%d\n", d.active ? 1 : 0, d.seq, d.pos.x, d.pos.y, d.pos.z, d.active ? gpGlobals->time - d.since : 0.0f, d.sfKnows ? 1 : 0, d.seenBy, d.gaveUp ? 1 : 0, tf_bot_team::Fetcher());
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		CTfBot *b = tf_bot_manager::Find( i );
		if( !p || !p->IsPlayer() || !p->IsAlive() || !b )
			continue;
		ALERT( at_console, "TFBOMBDROPTEST status slot=%d team=%s role=%s toBomb=%d fetcher=%d guard=%d guardNode=%d origin=(%.0f %.0f %.0f)\n", i, p->m_tfTeam == tf_teams::Team::Rebel ? "rebel" : "sf", b->RoleLogName(),
			b->ToBomb() ? 1 : 0, tf_bot_team::Fetcher() == i ? 1 : 0, tf_bot_team::IsDropGuard( i ) ? 1 : 0, b->GuardNode(), p->pev->origin.x, p->pev->origin.y, p->pev->origin.z );
	}
}

void Cmd_TestBombDrop_f( void )
{
	if( CMD_ARGC() < 2 )
	{
		ALERT( at_console, "usage: tf_test_bombdrop learn | sfknow none|all | guards <n> | giveup | reset | movebox here|<x y z>|offgraph | see <player> | killguard | guardcam | bombcam | status | sched <seconds> <command...>\n" );
		return;
	}
	const char *stage = CMD_ARGV( 1 );
	if( !strcmp( stage, "sched" ) && CMD_ARGC() >= 4 )
	{
		if( g_nJobs >= 64 )
		{
			Line( "sched", false, "queue full" );
			return;
		}
		Job &j = g_jobs[g_nJobs++];
		j.at = gpGlobals->time + (float)atof( CMD_ARGV( 2 ));
		const char *c = CMD_ARGV( 3 );
		j.client = !strncmp( c, "c:", 2 );
		char line[256] = "";
		for( int i = 3; i < CMD_ARGC(); i++ )
		{
			strncat( line, i == 3 && j.client ? c + 2 : CMD_ARGV( i ), sizeof( line ) - strlen( line ) - 2 );
			strncat( line, " ", sizeof( line ) - strlen( line ) - 1 );
		}
		snprintf( j.cmd, sizeof( j.cmd ), "%s\n", line );
		return;
	}
	if( !strcmp( stage, "learn" ) ) Learn();
	else if( !strcmp( stage, "sfknow" ) ) SfKnow( CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "all" ));
	else if( !strcmp( stage, "guards" ) ) Guards( CMD_ARGC() > 2 && strcmp( CMD_ARGV( 2 ), "auto" ) ? atoi( CMD_ARGV( 2 )) : -1 );
	else if( !strcmp( stage, "giveup" ) ) GiveUp();
	else if( !strcmp( stage, "reset" ) ) ResetCheck();
	else if( !strcmp( stage, "movebox" ) ) MoveBox();
	else if( !strcmp( stage, "see" ) ) See();
	else if( !strcmp( stage, "killguard" ) ) KillGuard();
	else if( !strcmp( stage, "guardcam" ) ) GuardCam();
	else if( !strcmp( stage, "bombcam" ) ) BombCam();
	else if( !strcmp( stage, "botcam" ) ) BotCam();
	else if( !strcmp( stage, "status" ) ) Status();
	else if( !strcmp( stage, "dropc4" ) ) DropC4();
	else
	{
		ALERT( at_console, "tf_test_bombdrop: unknown stage %s\n", stage );
		return;
	}
	ALERT( at_console, "TFBOMBDROPTEST summary pass=%d fail=%d\n", g_pass, g_fail );
}
}

void TF_BombDropTestFrame( void )
{
	for( int i = 0; i < g_nJobs; )
	{
		if( g_jobs[i].at > gpGlobals->time )
		{
			i++;
			continue;
		}
		const Job j = g_jobs[i];
		g_jobs[i] = g_jobs[--g_nJobs];
		if( j.client )
		{
			edict_t *host = INDEXENT( 1 );
			if( !FNullEnt( host ))
				CLIENT_COMMAND( host, "%s", j.cmd );
		}
		else
			SERVER_COMMAND( j.cmd );
	}
}

void TF_Bot_RegisterBombDropTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_bombdrop", Cmd_TestBombDrop_f );
}
#endif // TF_DEV_TESTS
