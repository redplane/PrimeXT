/*
tf_bot_hostage_test.cpp - Tactical Force P15cm.6: the live checks of the bots in a hostage rescue round (test build only)
tf_test_bot_hostage <stage> [args], every result a line "TFBOTHTEST stage=<s> ... ok|FAIL" and "TFBOTHTEST summary pass=<n> fail=<n>":
  status                     the bots' roles and tasks, the hostages' states, the counts
  trait coward|neutral|brave sets the characteristic of every living hostage (the evidence forces the rolls; a bot never reads it)
  call                       ok when a hostage follows a bot (the bot called it with Use: same rules and rolls as a human)
  lead                       ok when a bot led a hostage into a rescue zone (the rescued count and the bot rescue count are above 0)
  flee                       a gunfight mark at a hostage that follows a bot: a coward flees, a neutral pauses (the stage keeps its entity for "return")
  return                     ok when the hostage that fled follows a bot again (a Special Force bot went back for it)
  guard                      ok when every Rebel bot of the guard split holds within 10 m of its group and the count is the rule's (70 %)
  holdfire                   puts a Special Force bot, a hostage and a frozen Rebel in a line (the hostage between them) on open floor
  holdfire-check             ok when the line-of-fire rule held shots since "holdfire" and the hostage is unhurt
  lead-links                 for the first leading bot: the route to the nearest zone with the hostage's links has no node or link a hostage cannot take; the player's route may have some
  cam lead|call|goto|return|guard|sf|<slot> [dist] [up]   the host (noclip) beside the first bot of that role looking at its chest, for the screenshots
  arm-return                 waits for a hostage that follows a bot, makes it a coward, fires a shot at it (it flees and stops following) and reports when a Special Force bot has gone back and it follows a bot again (FAIL after 120 s)
  sched <seconds> <command...>   runs the server command after that many seconds (prefix the command with "c:" to run it as the host's client command)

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
#include "gamerules.h"
#include "gamerules/tf_mode.h"
#include "npc/npc_hostage.h"
#include "tf_hostage_server.h"
#include "tf_hostage_rules.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_team.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot_perception.h"
#include "bot/tf_bot_hostage.h"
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
int g_fleeEnt = 0, g_holdBase = 0, g_holdHostage = 0;
// arm-return: 0 off, 1 waiting for a follower, 2 shot fired (wait for it to stop following), 3 fled (wait for a bot to bring it back)
int g_retPhase = 0, g_retEnt = 0;
float g_retAt = 0.0f, g_retStart = 0.0f, g_retFledAt = 0.0f;
float g_holdHealth = 0.0f;

void Line( const char *stage, bool ok, const char *fmt, ... )
{
	char buf[500];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	ALERT( at_console, "TFBOTHTEST stage=%s %s %s\n", stage, buf, ok ? "ok" : "FAIL" );
	if( ok )
		g_pass++;
	else
		g_fail++;
}

const char *TeamName( CBasePlayer *p ) { return p->m_tfTeam == tf_teams::Team::SpecialForce ? "sf" : ( p->m_tfTeam == tf_teams::Team::Rebel ? "rebel" : "none" ); }

CNpcHostage *Hostage( CBaseEntity *e ) { return e ? dynamic_cast<CNpcHostage *>( e ) : nullptr; }

bool IsBot( CBaseEntity *e ) { return e && e->IsPlayer() && FBitSet( e->pev->flags, FL_FAKECLIENT ); }

void Status( void )
{
	int sf = 0, rebel = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		CTfBot *b = tf_bot_manager::Find( i );
		if( !p || !p->IsPlayer() || !p->IsAlive() || !b )
			continue;
		( p->m_tfTeam == tf_teams::Team::SpecialForce ? sf : rebel )++;
		ALERT( at_console, "TFBOTHTEST bot slot=%d team=%s role=%s task=%s ent=%d followers=%d walking=%d lag=%.0f planHostage=%d pos=(%.0f %.0f %.0f)\n", i, TeamName( p ), b->RoleLogName(), tf_bot::HostageTaskName( b->HostageTaskNow()), b->HostageEnt(), b->HostageFollowers(),
			b->LeadWalking() ? 1 : 0, b->LeadLag(), b->PlanIsHostage() ? 1 : 0, p->pev->origin.x, p->pev->origin.y, p->pev->origin.z );
	}
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int n = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
	for( int i = 0; i < n; i++ )
	{
		CNpcHostage *h = Hostage( ents[i] );
		CBaseEntity *l = h ? h->Leader() : nullptr;
		ALERT( at_console, "TFBOTHTEST hostage ent=%d state=%s trait=%s following=%d leader=%d bot-leader=%d cowering=%d pos=(%.0f %.0f %.0f)\n", ents[i]->entindex(), h ? CNpcHostage::StateName( h->GetState()) : "?", h ? tf_hostage_rules::TraitName( h->TraitOf()) : "?",
			h && h->Following() ? 1 : 0, l ? l->entindex() : 0, IsBot( l ) ? 1 : 0, h && h->Cowering() ? 1 : 0, ents[i]->pev->origin.x, ents[i]->pev->origin.y, ents[i]->pev->origin.z );
	}
	const tf_round_rules::HostageCounts c = tf_hostage_server::Counts();
	Line( "status", true, "sf-bots=%d rebel-bots=%d hostages=%d alive=%d rescued=%d dead=%d bot-rescues=%d holds=%d", sf, rebel, c.total, c.alive, c.rescued, c.dead, tf_hostage_server::BotRescues(), tf_bot_perception::HostageHolds());
}

void Trait( const char *what )
{
	tf_hostage_rules::Trait t = tf_hostage_rules::Trait::Neutral;
	if( !strcmp( what, "coward" )) t = tf_hostage_rules::Trait::Coward;
	else if( !strcmp( what, "brave" )) t = tf_hostage_rules::Trait::Brave;
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int n = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
	for( int i = 0; i < n; i++ )
		if( CNpcHostage *h = Hostage( ents[i] ))
			h->DevSetTrait( t );
	Line( "trait", n > 0, "trait=%s hostages=%d", what, n );
}

void Call( void )
{
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int n = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
	int byBot = 0, byHuman = 0;
	for( int i = 0; i < n; i++ )
		if( CNpcHostage *h = Hostage( ents[i] ))
			if( h->Following())
				( IsBot( h->Leader()) ? byBot : byHuman )++;
	Line( "call", byBot > 0, "following-a-bot=%d following-a-human=%d hostages=%d", byBot, byHuman, n );
}

void Lead( void )
{
	const tf_round_rules::HostageCounts c = tf_hostage_server::Counts();
	Line( "lead", c.rescued > 0 && tf_hostage_server::BotRescues() > 0, "rescued=%d bot-rescues=%d alive=%d", c.rescued, tf_hostage_server::BotRescues(), c.alive );
}

void Flee( void )
{
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int n = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
	for( int i = 0; i < n; i++ )
	{
		CNpcHostage *h = Hostage( ents[i] );
		if( !h || !h->Following() || !IsBot( h->Leader()))
			continue;
		g_fleeEnt = ents[i]->entindex();
		// a shot at the hostage's feet: a gunfight mark within 10 m (the hostage's own reaction: a coward flees to cover, a neutral pauses)
		tf_hostage_server::NoteShot( ents[i]->pev->origin + Vector( 0, 0, 40 ) );
		Line( "flee", true, "ent=%d trait=%s leader=%d", g_fleeEnt, tf_hostage_rules::TraitName( h->TraitOf()), h->Leader()->entindex());
		return;
	}
	Line( "flee", false, "no hostage follows a bot" );
}

void Return( void )
{
	CBaseEntity *e = g_fleeEnt > 0 ? CBaseEntity::Instance( INDEXENT( g_fleeEnt )) : nullptr;
	CNpcHostage *h = Hostage( e );
	if( !h )
	{
		Line( "return", false, "the hostage that fled (ent %d) is gone", g_fleeEnt );
		return;
	}
	int returning = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
		if( CTfBot *b = tf_bot_manager::Find( i ))
			if( b->HostageEnt() == g_fleeEnt && b->HostageTaskNow() == tf_bot::HostageTask::Return )
				returning++;
	Line( "return", h->Following() && IsBot( h->Leader()), "ent=%d following=%d bot-leader=%d cowering=%d bots-returning=%d", g_fleeEnt, h->Following() ? 1 : 0, IsBot( h->Leader()) ? 1 : 0, h->Cowering() ? 1 : 0, returning );
}

void Guard( void )
{
	const int groups = tf_bot_team::HostageGroupCount();
	int rebels = 0, guards = 0, perGroup[tf_bot::kMaxSites] = {};
	float farthest = 0.0f;
	int arrived = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		CTfBot *b = tf_bot_manager::Find( i );
		if( !p || !p->IsPlayer() || !p->IsAlive() || !b || p->m_tfTeam != tf_teams::Team::Rebel )
			continue;
		rebels++;
		const int g = tf_bot_team::HostageGuardGroup( i );
		if( g < 0 )
			continue;
		guards++;
		if( g < tf_bot::kMaxSites )
			perGroup[g]++;
		Vector c;
		if( tf_bot_team::HostageGroupCentre( g, c ))
		{
			const float d = ( p->pev->origin - c ).Length2D();
			if( d > farthest )
				farthest = d;
			if( d <= tf_bot::kGuardRadius )
				arrived++;
		}
		ALERT( at_console, "TFBOTHTEST guard slot=%d group=%d role=%s dist=%.0f\n", i, g, b->RoleLogName(), c.x == 0 && c.y == 0 ? -1.0f : ( p->pev->origin - c ).Length2D());
	}
	char al[80] = "";
	for( int g = 0; g < groups && g < tf_bot::kMaxSites; g++ )
		snprintf( al + strlen( al ), sizeof( al ) - strlen( al ), "%sH%d:%d", g ? "," : "", g, perGroup[g] );
	Line( "guard", groups > 0 && guards == tf_bot::HostageGuardCount( rebels ) && arrived == guards, "groups=%d rebels=%d guards=%d (rule %d) arrived-within-10m=%d farthest=%.0f alloc=%s", groups, rebels, guards, tf_bot::HostageGuardCount( rebels ), arrived, farthest, al );
}

bool ClearLine( const Vector &from, const Vector &to )
{
	TraceResult tr;
	UTIL_TraceHull( from, to, ignore_monsters, human_hull, nullptr, &tr );
	return !tr.fStartSolid && !tr.fAllSolid && tr.flFraction >= 1.0f;
}

void Place( CBasePlayer *p, const Vector &feet, const Vector &lookDir )
{
	UTIL_SetOrigin( p, feet + Vector( 0, 0, 38 ));
	p->pev->velocity = g_vecZero;
	p->pev->v_angle = UTIL_VecToAngles( lookDir );
	p->pev->v_angle.x = 0.0f;
	p->pev->angles = p->pev->v_angle;
	p->pev->fixangle = 1;
}

void HoldFire( void )
{
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int n = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
	CBasePlayer *sf = nullptr, *rebel = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || !p->IsAlive() || !tf_bot_manager::Find( i ))
			continue;
		if( !sf && p->m_tfTeam == tf_teams::Team::SpecialForce ) sf = p;
		if( !rebel && p->m_tfTeam == tf_teams::Team::Rebel ) rebel = p;
	}
	if( !sf || !rebel || n == 0 )
	{
		Line( "holdfire", false, "needs a Special Force bot, a Rebel bot and a living hostage (sf=%d rebel=%d hostages=%d)", sf ? 1 : 0, rebel ? 1 : 0, n );
		return;
	}
	for( int i = 0; i < n; i++ )
	{
		CNpcHostage *h = Hostage( ents[i] );
		if( !h || h->Following())
			continue;
		const Vector feet = ents[i]->pev->origin + Vector( 0, 0, ents[i]->pev->mins.z );
		for( int k = 0; k < 8; k++ )
		{
			const float a = (float)k * 45.0f * 3.14159265f / 180.0f;
			const Vector dir( cosf( a ), sinf( a ), 0 );
			const Vector near1 = feet + Vector( 0, 0, 38 ) - dir * 200.0f, far1 = feet + Vector( 0, 0, 38 ) + dir * 200.0f;
			if( !ClearLine( near1, far1 ))
				continue;
			// the Rebel stands frozen behind the hostage, the Special Force bot in front of it, both on the hostage's floor line
			Place( sf, feet - dir * 200.0f, dir );
			Place( rebel, feet + dir * 200.0f, dir * -1.0f );
			rebel->pev->flags |= FL_FROZEN;
			sf->pev->takedamage = DAMAGE_NO;
			g_holdBase = tf_bot_perception::HostageHolds();
			g_holdHostage = ents[i]->entindex();
			g_holdHealth = ents[i]->pev->health;
			Line( "holdfire", true, "hostage=%d sf=%d rebel=%d dir=%d holds-before=%d hostage-health=%.0f", g_holdHostage, sf->entindex(), rebel->entindex(), k * 45, g_holdBase, g_holdHealth );
			return;
		}
	}
	Line( "holdfire", false, "no hostage with 200 u of open floor on both sides" );
}

void HoldFireCheck( void )
{
	CBaseEntity *e = g_holdHostage > 0 ? CBaseEntity::Instance( INDEXENT( g_holdHostage )) : nullptr;
	const bool alive = e && e->IsAlive();
	const int holds = tf_bot_perception::HostageHolds() - g_holdBase;
	Line( "holdfire-check", alive && holds > 0 && e->pev->health >= g_holdHealth, "holds=%d hostage-alive=%d health=%.0f (was %.0f)", holds, alive ? 1 : 0, alive ? e->pev->health : 0.0f, g_holdHealth );
}

// the number of links and nodes of a route a hostage cannot take
int BadSteps( const tf_nav::Path &path, int &badNodes, int &badLinks )
{
	const tf_nav::Graph &g = tf_nav_world::Graph();
	badNodes = badLinks = 0;
	for( int i = 0; i < path.count; i++ )
	{
		if( !g.NodeAllowed( path.nodes[i], tf_hostage_rules::kAbilityHostage ))
			badNodes++;
		if( i + 1 >= path.count )
			continue;
		const tf_nav::Node &a = g.At( path.nodes[i] );
		for( int s = 0; s < a.linkCount; s++ )
			if( a.links[s].to == path.nodes[i + 1] )
			{
				const tf_nav::Node &b = g.At( a.links[s].to );
				const float dx = b.floor.x - a.floor.x, dy = b.floor.y - a.floor.y;
				const tf_hostage_rules::LinkFacts f = { a.links[s].flags, a.links[s].derived, b.floor.z - a.floor.z, sqrtf( dx * dx + dy * dy ) };
				if( !tf_hostage_rules::HostageMayTake( f ))
					badLinks++;
				break;
			}
	}
	return badNodes + badLinks;
}

void LeadLinks( void )
{
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		CTfBot *b = tf_bot_manager::Find( i );
		if( !p || !p->IsAlive() || !b || b->MissionRole() != tf_bot::Role::LeadOut )
			continue;
		Vector zone;
		const Vector feet = p->pev->origin + Vector( 0, 0, p->pev->mins.z );
		if( tf_hostage_server::NearestZone( feet, zone ) < 0 )
			continue;
		const int from = tf_nav_world::NearestReachableNode( feet, tf_hostage_rules::kAbilityHostage, p->edict());
		const int to = tf_bot_nav::NodeNearPoint( zone, 300.0f, p->edict());
		if( from < 0 || to < 0 )
			continue;
		tf_nav::Path *hp = new tf_nav::Path(), *pp = new tf_nav::Path();
		const tf_nav::SearchResult rh = tf_nav_world::FindPath( from, to, tf_hostage_rules::kAbilityHostage, nullptr, gpGlobals->time, *hp, tf_hostage_server::HostageLinkCost());
		const tf_nav::SearchResult rp = tf_nav_world::FindPath( from, to, tf_nav::kAbilityPlayerLike, nullptr, gpGlobals->time, *pp );
		int hn = 0, hl = 0, pn = 0, pl = 0;
		if( rh == tf_nav::SearchResult::Found )
			BadSteps( *hp, hn, hl );
		if( rp == tf_nav::SearchResult::Found )
			BadSteps( *pp, pn, pl );
		Line( "lead-links", rh == tf_nav::SearchResult::Found && hn + hl == 0, "slot=%d abilities=0x%x hostage-route=%s nodes=%d bad-nodes=%d bad-links=%d | player-route=%s nodes=%d bad-nodes=%d bad-links=%d", i, (unsigned)b->PlanMask(), rh == tf_nav::SearchResult::Found ? "found" : "none", hp->count, hn, hl,
			rp == tf_nav::SearchResult::Found ? "found" : "none", pp->count, pn, pl );
		delete hp;
		delete pp;
		return;
	}
	Line( "lead-links", false, "no bot is leading hostages now" );
}

constexpr float kRad2Deg = 180.0f / 3.14159265f;

CBasePlayer *CamBot( const char *who )
{
	const int slot = atoi( who );
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		CTfBot *b = tf_bot_manager::Find( i );
		if( !p || !p->IsPlayer() || !p->IsAlive() || !b )
			continue;
		if( slot > 0 && i == slot )
			return p;
		if( slot > 0 )
			continue;
		const bool sf = p->m_tfTeam == tf_teams::Team::SpecialForce;
		if(( !strcmp( who, "lead" ) && b->MissionRole() == tf_bot::Role::LeadOut ) || ( !strcmp( who, "call" ) && b->HostageTaskNow() == tf_bot::HostageTask::Call ) || ( !strcmp( who, "goto" ) && b->HostageTaskNow() == tf_bot::HostageTask::GoTo )
			|| ( !strcmp( who, "return" ) && b->HostageTaskNow() == tf_bot::HostageTask::Return ) || ( !strcmp( who, "guard" ) && b->MissionRole() == tf_bot::Role::GuardHostages ) || ( !strcmp( who, "sf" ) && sf ))
			return p;
	}
	return nullptr;
}

void Cam( void )
{
	const char *who = CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "lead";
	CBasePlayer *p = CamBot( who );
	if( !p )
	{
		Line( "cam", false, "no bot for %s", who );
		return;
	}
	edict_t *host = INDEXENT( 1 );
	if( FNullEnt( host ))
		return;
	const float dist = CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : 150.0f, up = CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 40.0f;
	const float yaw = p->pev->v_angle.y / kRad2Deg;
	Vector pos = p->pev->origin + Vector( sinf( yaw ), -cosf( yaw ), 0.0f ) * dist + Vector( 0, 0, up );
	for( float k = dist; POINT_CONTENTS( pos ) == CONTENTS_SOLID && k > 40.0f; k -= 15.0f )
		pos = p->pev->origin + Vector( sinf( yaw ), -cosf( yaw ), 0.0f ) * k + Vector( 0, 0, up );
	host->v.movetype = MOVETYPE_NOCLIP;
	const Vector look = p->pev->origin + Vector( cosf( yaw ), sinf( yaw ), 0.0f ) * 60.0f + Vector( 0, 0, 10 );
	const Vector d = look - ( pos + Vector( 0, 0, 17 ));
	const float hd = sqrtf( d.x * d.x + d.y * d.y );
	CLIENT_COMMAND( host, "tf_dev_setpos %.0f %.0f %.0f %.1f %.1f\n", pos.x, pos.y, pos.z, atan2f( d.y, d.x ) * kRad2Deg, -atan2f( d.z, hd > 1.0f ? hd : 1.0f ) * kRad2Deg );
	Line( "cam", true, "%s=%d role=%s task=%s", who, p->entindex(), tf_bot_manager::Find( p->entindex())->RoleLogName(), tf_bot::HostageTaskName( tf_bot_manager::Find( p->entindex())->HostageTaskNow()));
}

CNpcHostage *HostageByEnt( int idx )
{
	if( idx <= 0 )
		return nullptr;
	edict_t *e = INDEXENT( idx );
	if( FNullEnt( e ) || e->free )
		return nullptr;
	CBaseEntity *b = CBaseEntity::Instance( e );
	CNpcHostage *h = Hostage( b );
	return h && h->IsAlive() ? h : nullptr;
}

void ReturnThink( void )
{
	if( g_retPhase == 0 )
		return;
	const float now = gpGlobals->time;
	if( now - g_retStart > 120.0f )
	{
		Line( "arm-return", false, "no complete flee and return within 120 s (phase %d, ent %d)", g_retPhase, g_retEnt );
		g_retPhase = 0;
		return;
	}
	if( g_retPhase == 1 )
	{
		CBaseEntity *ents[tf_hostage_server::kMaxRecords];
		const int n = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
		for( int i = 0; i < n; i++ )
		{
			CNpcHostage *h = Hostage( ents[i] );
			if( !h || !h->Following() || !IsBot( h->Leader()))
				continue;
			if( g_retAt == 0.0f )
			{
				g_retAt = now + 1.5f;		// it has followed for a moment
				g_retEnt = ents[i]->entindex();
			}
			if( ents[i]->entindex() != g_retEnt || now < g_retAt )
				continue;
			h->DevSetTrait( tf_hostage_rules::Trait::Coward );
			tf_hostage_server::NoteShot( ents[i]->pev->origin + Vector( 0, 0, 40 ));
			ALERT( at_console, "TFBOTHTEST arm-return ent=%d leader=%d: a coward now, a shot fired at it\n", g_retEnt, h->Leader()->entindex());
			g_retPhase = 2;
			return;
		}
		if( g_retAt != 0.0f && !HostageByEnt( g_retEnt ))
			g_retAt = 0.0f;
		return;
	}
	CNpcHostage *h = HostageByEnt( g_retEnt );
	if( !h )
	{
		Line( "arm-return", false, "the hostage (ent %d) died or is gone in phase %d", g_retEnt, g_retPhase );
		g_retPhase = 0;
		return;
	}
	if( g_retPhase == 2 && !h->Following())
	{
		g_retPhase = 3;
		g_retFledAt = now;
		ALERT( at_console, "TFBOTHTEST arm-return ent=%d fled (cowering=%d state=%s)\n", g_retEnt, h->Cowering() ? 1 : 0, CNpcHostage::StateName( h->GetState()));
	}
	else if( g_retPhase == 3 && h->Following() && IsBot( h->Leader()))
	{
		Line( "arm-return", true, "ent=%d fled and followed a bot again after %.1f s (leader %d)", g_retEnt, now - g_retFledAt, h->Leader()->entindex());
		g_retPhase = 0;
	}
}

void Cmd_f( void )
{
	if( CMD_ARGC() < 2 )
	{
		ALERT( at_console, "usage: tf_test_bot_hostage status | trait coward|neutral|brave | call | lead | flee | return | guard | holdfire | holdfire-check | lead-links | sched <seconds> <command...>\n" );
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
	if( !g_pGameRules || !g_pGameRules->Mode() || !g_pGameRules->Mode()->KeepsHostages())
	{
		ALERT( at_console, "tf_test_bot_hostage: this is not a hostage rescue round (a cs_ map in multiplayer)\n" );
		return;
	}
	if( !strcmp( stage, "status" )) Status();
	else if( !strcmp( stage, "trait" ) && CMD_ARGC() > 2 ) Trait( CMD_ARGV( 2 ));
	else if( !strcmp( stage, "call" )) Call();
	else if( !strcmp( stage, "lead" )) Lead();
	else if( !strcmp( stage, "flee" )) Flee();
	else if( !strcmp( stage, "return" )) Return();
	else if( !strcmp( stage, "guard" )) Guard();
	else if( !strcmp( stage, "holdfire" )) HoldFire();
	else if( !strcmp( stage, "holdfire-check" )) HoldFireCheck();
	else if( !strcmp( stage, "lead-links" )) LeadLinks();
	else if( !strcmp( stage, "cam" )) Cam();
	else if( !strcmp( stage, "arm-return" ))
	{
		g_retPhase = 1;
		g_retAt = 0.0f;
		g_retEnt = 0;
		g_retStart = gpGlobals->time;
		ALERT( at_console, "TFBOTHTEST arm-return armed\n" );
	}
	else
	{
		ALERT( at_console, "tf_test_bot_hostage: unknown stage %s\n", stage );
		return;
	}
	ALERT( at_console, "TFBOTHTEST summary pass=%d fail=%d\n", g_pass, g_fail );
}
}

void TF_BotHostageTestFrame( void )
{
	ReturnThink();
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

void TF_Bot_RegisterHostageTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_bot_hostage", Cmd_f );
}
#endif // TF_DEV_TESTS
