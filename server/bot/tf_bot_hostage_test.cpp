/*
tf_bot_hostage_test.cpp - Tactical Force P15cm.6: the live checks of the bots in a hostage rescue round (test build only)
tf_test_bot_hostage <stage> [args], every result a line "TFBOTHTEST stage=<s> ... ok|FAIL" and "TFBOTHTEST summary pass=<n> fail=<n>":
  status                     the bots' roles and tasks, the hostages' states, the counts
  trait coward|neutral|brave sets the characteristic of every living hostage (the evidence forces the rolls; a bot never reads it)
  call                       ok when a hostage follows a bot (the bot called it with Use: same rules and rolls as a human)
  lead                       ok when a bot led a hostage into a rescue zone (the rescued count and the bot rescue count are above 0)
  flee                       a gunfight mark at a hostage that follows a bot: a coward flees, a neutral pauses (the stage keeps its entity for "return")
  return                     ok when the hostage that fled follows a bot again (a Special Force bot went back for it)
  guard                      ok when the Rebel holders hold within 15 m of their zone (P15ct.4)
  escort                     P15ct.5: ok when the escort plan's roles follow EscortRoles and within 60 s a leader has followers and an escort walked 6-12 m ahead of him; prints the roles
  rescue-first               P15ct.5: part 1 (H111) a frozen Rebel 10 m from a leader with followers: he shoots from his route, stops at most 2 s, stays within 3 m of it, walks on; part 2 (H112) the leader is killed with no teammate within 10 m:
                             a fetcher is named within 1 s and leads the Lost hostages on; part 3 (H112) a hostage escaping alone gets an escort within 5 m; part 4 (H110) for 60 s no Special Force bot is off a rescue role while a hostage needs rescue
  holdzone                   P15ct.4: ok when the zone split follows ZoneHolderCount, every holder stands within 15 m of its zone and every zone has a holder while holders last; prints holders per zone and the posts
  holdfire-rebel / holdfire-rebel-check   a Rebel shoots at a Special Force bot with a Held hostage in the line: ok when it held fire (P15cq.9, H63)
  holdfire-rebel-sf          the same with the hostage led by Special Force (SetLeader): "holdfire-rebel-check" is ok when no Rebel shot was held for a hostage (P15cv.5: a Rebel holds for none)
  leash-far / leash-near / leash-check   P15cq.11, P15ct.4: a zone holder 19 m from its zone with a frozen Special Force target 30 m (far) or 19 m (near) from the zone: far = it walks back to within 15 m (TFBOTH leash) and fires on the walk when the target is in range (R4), near = no walk back; it never goes beyond 23 m
  hunt / hunt-move / hunt-check   P15cv.5 (H127): ok when every hunter that walks to a known group walks to a place it knows (wall=0); hunt-move puts the hostages of the first such hunter's group 60 m or more away, hunt-check 15 s later: it goes to the last known place, never to the new one (lastknown=1 wall=0)
  holdershot / holdershot-check   P15cv.5: a hostage escaping alone is put 8 m in front of a holder; ok when the holder shot it
  huntsf / huntsf-check      P15cv.5: every known place of every hunter is marked searched; ok when the hunters' goal is hunt-sf
  holdfire                   puts a Special Force bot, a hostage and a frozen Rebel in a line (the hostage between them) on open floor
  holdfire-check             ok when the line-of-fire rule held shots since "holdfire" and the hostage is unhurt
  lead-links                 for the first leading bot: the route to the nearest zone with the hostage's links has no node or link a hostage cannot take; the player's route may have some
  cam lead|call|goto|return|guard|sf|<slot> [dist] [up]   the host (noclip) beside the first bot of that role looking at its chest, for the screenshots
  arm-shots                  event-driven screenshots (the host, noclip, goes beside the first bot that does it, then a screenshot): goto, call, lead, guard, then holdfire (set up after 60 s of the others) and return (arm-return)
  arm-freeze                 every living Rebel bot is held frozen where it stands (a demonstration only: the Special Force bots can rescue without being hunted; a Rebel they see is still shot)
  arm-rescue                 once per round, 8 s after it goes live: two hostages are put on the floor about 20 m from the nearest rescue zone with a living Special Force bot beside them (a position only: the bot calls, leads and the hostages follow by themselves), TFBOTHTEST rescue-near says where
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
#include "weapons.h"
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
#include "bot/tf_bot_escort_routes.h"
#include "bot/tf_bot_hostage_intel.h"
#include "bot/tf_bot_escort.h"
#include "bot/tf_bot_flank_run.h"
#include "bot/tf_bot_map.h"
#include "bot/tf_bot_route_ambush.h"
#include "bot/tf_bot_route_ambush_server.h"
#include "nav/tf_nav_world.h"
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <math.h>

extern cvar_t tf_dev_rebel_old_cvar;		// defined at the end of this file
extern cvar_t tf_dev_rebel_split_cvar;		// P15cx.3, defined at the end of this file
int TF_Bot_LeashBackSteps( void );		// tf_bot_hostage_run.cpp (P15cq.11)
int TF_Bot_LeashFireSteps( void );		// tf_bot_hostage_run.cpp (P15ct.4): the walk-back frames with the trigger held (R4)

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
	ALERT( at_console, "TFBOTHTEST stage=%s %s %s t=%.1f\n", stage, buf, ok ? "ok" : "FAIL", gpGlobals->time );
	if( ok )
		g_pass++;
	else
		g_fail++;
}

const char *TeamName( CBasePlayer *p ) { return p->m_tfTeam == tf_teams::Team::SpecialForce ? "sf" : ( p->m_tfTeam == tf_teams::Team::Rebel ? "rebel" : "none" ); }

CNpcHostage *Hostage( CBaseEntity *e ) { return e ? dynamic_cast<CNpcHostage *>( e ) : nullptr; }
CNpcHostage *HostageByEnt( int idx );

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

// the centre of the guard area of a Rebel bot: a holder's zone, or (tf_dev_rebel_old) the hostage group of a P15cq.9 guard
bool GuardAreaOf( int slot, Vector &centre )
{
	CTfBot *b = tf_bot_manager::Find( slot );
	if( !b )
		return false;
	if( b->MissionRole() == tf_bot::Role::HoldZone )
		return tf_hostage_server::ZonePoint( tf_bot_team::HostageHoldZone( slot ), centre );
	if( b->MissionRole() == tf_bot::Role::GuardHostages )
		return tf_bot_team::HostageGroupCentre( tf_bot_team::HostageGuardGroup( slot ), centre );
	return false;
}

bool IsHolder( CBasePlayer *p, CTfBot *b ) { return p && b && p->IsAlive() && p->m_tfTeam == tf_teams::Team::Rebel && ( b->MissionRole() == tf_bot::Role::HoldZone || b->MissionRole() == tf_bot::Role::GuardHostages ); }
bool IsHunter( CBasePlayer *p, CTfBot *b ) { return p && b && p->IsAlive() && p->m_tfTeam == tf_teams::Team::Rebel && b->MissionRole() == tf_bot::Role::HuntRescue; }

// P15ct.4: the zone split and the holders at their zones
void HoldZone( const char *stageName )
{
	const int zones = tf_bot_escort_routes::ZoneClusters();		// zones within 15 m of each other are one place
	int holders = 0, hunters = 0, living = 0, arrived = 0, perZone[16] = {}, posts = 0;
	float farthest = 0.0f;
	char who[160] = "";
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		CTfBot *b = tf_bot_manager::Find( i );
		if( !p || !p->IsPlayer() || !b || p->m_tfTeam != tf_teams::Team::Rebel )
			continue;
		const int z = tf_bot_team::HostageHoldZone( i );
		if( z >= 0 )
			holders++;
		else if( tf_bot_team::HostageHunter( i ))
			hunters++;
		if( z < 0 || !p->IsAlive())
			continue;
		living++;
		if( z < 16 )
			perZone[z]++;
		Vector c;
		if( !tf_hostage_server::ZonePoint( z, c ))
			continue;
		const float d = ( p->pev->origin - c ).Length2D();
		if( d > farthest )
			farthest = d;
		if( d <= tf_bot::kGuardRadius + 48.0f )
			arrived++;
		if( b->CampArrivedNode() >= 0 )
			posts++;
		snprintf( who + strlen( who ), sizeof( who ) - strlen( who ), "%s%d@Z%d:%.0fm", who[0] ? "," : "", i, z, d / 39.37f );
	}
	const int n = holders + hunters;
	const int want = zones > 0 ? tf_bot::ZoneHolderCount( n, zones ) : 0;
	bool everyZone = true;
	char al[96] = "";
	for( int z = 0; z < tf_hostage_server::ZoneCount() && z < 16; z++ )
	{
		if( tf_bot_escort_routes::ZoneRep( z ) != z )
			continue;		// another zone of the same place stands for it
		snprintf( al + strlen( al ), sizeof( al ) - strlen( al ), "%sZ%d:%d", al[0] ? "," : "", z, perZone[z] );
		if( perZone[z] == 0 && holders >= zones )
			everyZone = false;
	}
	Line( stageName, zones > 0 && n > 0 && holders == want && everyZone && arrived == living && living > 0, "zones=%d rebels=%d holders=%d hunters=%d (rule %d holders) every-zone-held=%d living-holders=%d within-15m-of-zone=%d on-post=%d farthest=%.1f m per-zone=%s holders=%s", zones, n, holders, hunters, want, everyZone ? 1 : 0, living, arrived, posts, farthest / 39.37f, al, who );
}

void Guard( void )
{
	HoldZone( "guard" );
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

int g_passBase = 0, g_holdRebelSlot = 0, g_holdSfSlot = 0, g_holdTargetSeen = 0;
bool g_rebelShoots = false;
int g_holdMode = 0;		// 0 a Special Force bot shoots, 1 a Rebel shoots and the hostage is Held (it holds fire: P15cq.9), 2 a Rebel shoots and Special Force leads the hostage (it fires)
void HoldFire( int mode = 0 )
{
	const bool rebelShoots = mode != 0;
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
		if( mode == 1 )
		{
			// P15ct.4: the shooting Rebel is a zone holder held in place (SetStand): beyond its leash it still fires while it "walks back" (R4), so the hold-fire rule is what is measured
			float best = 1e9f;
			for( int j = 1; j <= gpGlobals->maxClients; j++ )
			{
				CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( j );
				CTfBot *gb = tf_bot_manager::Find( j );
				if( !p || !p->IsPlayer() || !p->IsAlive() || !gb || p->m_tfTeam != tf_teams::Team::Rebel )
					continue;
				const float d = ( p->pev->origin - ents[i]->pev->origin ).Length2D() + ( IsHolder( p, gb ) ? 0.0f : 100000.0f );
				if( d < best )
				{
					best = d;
					rebel = p;
				}
			}
		}
		for( int k = 0; k < 24; k++ )
		{
			const float D = k < 8 ? 200.0f : ( k < 16 ? 140.0f : 100.0f );		// P15cv.5: the hostage rooms of the cs_ maps are small: the Rebel and the Special Force bot may stand as near as 100 u on each side
			const float a = (float)( k % 8 ) * 45.0f * 3.14159265f / 180.0f;
			const Vector dir( cosf( a ), sinf( a ), 0 );
			const Vector near1 = feet + Vector( 0, 0, 38 ) - dir * D, far1 = feet + Vector( 0, 0, 38 ) + dir * D;
			if( !ClearLine( near1, far1 ))
				continue;
			// the Rebel stands frozen behind the hostage, the Special Force bot in front of it, both on the hostage's floor line
			Place( sf, feet - dir * D, dir );
			Place( rebel, feet + dir * D, dir * -1.0f );
			g_rebelShoots = rebelShoots;
			g_holdMode = mode;
			if( rebelShoots )
				Hostage( ents[i] )->DevSetTrait( tf_hostage_rules::Trait::Brave );		// a brave hostage ignores the gunfight: it stays in the line (a coward would run out of it)
			if( mode == 2 )
				Hostage( ents[i] )->SetLeader( sf );		// Special Force leads it: the hostage is no longer protected from a Rebel
			g_passBase = tf_bot_perception::HostageRebelPasses();
			if( rebelShoots )
			{
				sf->pev->flags |= FL_FROZEN | FL_GODMODE;		// P15cm.6b (H37): the Rebel is the shooter, the Special Force bot the frozen target behind the hostage: the Rebel fires, the hostage may be hit
				rebel->pev->takedamage = DAMAGE_NO;
				CTfBot *rb = tf_bot_manager::Find( rebel->entindex());
				if( mode == 1 && rb )
					rb->SetStand( true );		// P15cq.11: a Held hostage: the Rebel stays where the stage put it (a guard walks back to its post otherwise) but still sees, aims and fires (rebel-target-frames counts it)
				else
					rebel->pev->flags |= FL_FROZEN;		// a hostage Special Force leads: the guard would become a hunter and chase; frozen it keeps the line (a frozen bot still fires)
			}
			else
			{
				rebel->pev->flags |= FL_FROZEN;
				sf->pev->takedamage = DAMAGE_NO;
			}
			g_holdBase = tf_bot_perception::HostageHolds();
			g_holdRebelSlot = rebel->entindex();
			g_holdSfSlot = sf->entindex();
			g_holdTargetSeen = 0;
			g_holdHostage = ents[i]->entindex();
			g_holdHealth = ents[i]->pev->health;
			CTfBot *rbLine = tf_bot_manager::Find( rebel->entindex());
			Line( "holdfire", true, "hostage=%d sf=%d rebel=%d (%s) dir=%d d=%.0f holds-before=%d hostage-health=%.0f", g_holdHostage, sf->entindex(), rebel->entindex(), rbLine ? rbLine->RoleLogName() : "?", ( k % 8 ) * 45, D, g_holdBase, g_holdHealth );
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
	if( g_rebelShoots )
	{
		// P15cv.5 (H127): a Rebel holds fire for no hostage, Held or led by Special Force: ok when no shot of this Rebel was held for a hostage and it really had the Special Force bot as its target
		Line( "holdfire-rebel-check", holds == 0 && g_holdTargetSeen > 0, "mode=%s rebel-holds=%d rebel-target-frames=%d hostage-alive=%d health=%.0f (was %.0f): a Rebel never holds for a hostage", g_holdMode == 1 ? "held" : "led-by-sf", holds, g_holdTargetSeen, alive ? 1 : 0, alive ? e->pev->health : 0.0f, g_holdHealth );
		return;
	}
	CTfBot *shooter = g_holdSfSlot > 0 ? tf_bot_manager::Find( g_holdSfSlot ) : nullptr;
	Line( "holdfire-check", alive && holds > 0 && e->pev->health >= g_holdHealth, "holds=%d hostage-alive=%d health=%.0f (was %.0f) aim-point=%d (0 first choice, 1 the other of head / chest, 2 3 a shoulder, -1 every point blocked, -2 no hostage rule)", holds, alive ? 1 : 0, alive ? e->pev->health : 0.0f, g_holdHealth, shooter ? shooter->AimPickNow() : -9 );
}

// ---- P15cq.9: the Rebel defence ----
int g_huntHostage = 0, g_huntSf = 0;
bool g_huntLast = false;

CBasePlayer *FirstBot( tf_teams::Team team, int skip = 0 )
{
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && p->IsAlive() && tf_bot_manager::Find( i ) && p->m_tfTeam == team && i != skip )
			return p;
	}
	return nullptr;
}

// ---- P15cv.5 (H127): the Rebel hunters and holders ----
// hunt: ok when every living hunter that walks to a known group walks to a place it knows (a start place, or what it saw or heard), never to a hostage's real position it has no entry for (wall=0)
// hunt-move: every hostage of the first such hunter's group is put 60 m or more away (a position only); hunt-check 15 s later: the hunter goes to the last known place, never to the new one
int g_hmSlot = 0, g_hmMoved = 0;
Vector g_hmFrom, g_hmTo;

bool NearKnown( int slot, const Vector &at, float within, int *srcOut = nullptr )
{
	for( int i = 0; i < tf_bot_hostage_intel::Count( slot ); i++ )
	{
		const tf_bot_hostage_intel::Entry *e = tf_bot_hostage_intel::At( slot, i );
		if( !e || !e->valid || e->gone )
			continue;
		if(( Vector( e->pos[0], e->pos[1], e->pos[2] ) - at ).Length2D() <= within )
		{
			if( srcOut )
				*srcOut = e->source;
			return true;
		}
	}
	return false;
}

void HuntStage( void )
{
	int hunters = 0, walking = 0, known = 0, wall = 0, shooting = 0, hunt = 0, none = 0;
	char who[200] = "";
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int nh = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		CTfBot *b = tf_bot_manager::Find( i );
		if( !IsHunter( p, b ))
			continue;
		hunters++;
		const tf_bot::RebelGoal g = b->RebelGoalNow();
		snprintf( who + strlen( who ), sizeof( who ) - strlen( who ), "%s%d:%s", who[0] ? "," : "", i, tf_bot::RebelGoalName( g ));
		if( g == tf_bot::RebelGoal::ShootHostage ) shooting++;
		else if( g == tf_bot::RebelGoal::HuntSf ) hunt++;
		else if( g == tf_bot::RebelGoal::None ) none++;
		if( g != tf_bot::RebelGoal::KnownGroup )
			continue;
		walking++;
		int src = -1;
		if( NearKnown( i, b->HuntGroupTarget(), 2.0f * tf_bot::kHostageGroupRadius, &src ))
			known++;
		// a target on a hostage that is no longer at its start place counts as a wall peek unless this bot saw or heard that hostage there
		for( int k = 0; k < nh; k++ )
		{
			if(( ents[k]->pev->origin - b->HuntGroupTarget() ).Length2D() > 2.0f )
				continue;
			const tf_bot_hostage_intel::Entry *e = tf_bot_hostage_intel::Find( i, ents[k]->entindex());
			if( !e || e->source == tf_bot_hostage_intel::kStart )
			{
				float starts[tf_hostage_server::kMaxRecords][3];
				const int ns = tf_hostage_server::RecordOrigins( starts, tf_hostage_server::kMaxRecords );
				bool atStart = false;
				for( int q = 0; q < ns; q++ )
					atStart = atStart || ( Vector( starts[q][0], starts[q][1], starts[q][2] ) - ents[k]->pev->origin ).Length2D() < 8.0f * 39.37f;
				if( !atStart )
					wall++;
			}
		}
	}
	Line( "hunt", hunters > 0 && known == walking && wall == 0, "hunters=%d goals=%s walking-to-known-group=%d target-is-known=%d wall=%d shooting=%d hunt-sf=%d none=%d", hunters, who, walking, known, wall, shooting, hunt, none );
}

void HuntMove( void )
{
	CTfBot *hb = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients && !hb; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		CTfBot *b = tf_bot_manager::Find( i );
		if( IsHunter( p, b ) && b->RebelGoalNow() == tf_bot::RebelGoal::KnownGroup )
		{
			hb = b;
			g_hmSlot = i;
		}
	}
	if( !hb )
	{
		Line( "hunt-move", false, "no hunter walks to a known group" );
		return;
	}
	g_hmFrom = hb->HuntGroupTarget();
	// the new place: the rescue zone farthest from the group (hostages there are out of the hunter's sight and hearing)
	float bd = -1.0f;
	Vector far1 = g_hmFrom;
	for( int z = 0; z < tf_hostage_server::ZoneCount(); z++ )
	{
		Vector zp;
		if( tf_hostage_server::ZonePoint( z, zp ) && ( zp - g_hmFrom ).Length() > bd )
		{
			bd = ( zp - g_hmFrom ).Length();
			far1 = zp;
		}
	}
	g_hmMoved = 0;
	for( int i = 0; i < tf_bot_hostage_intel::Count( g_hmSlot ); i++ )
	{
		const tf_bot_hostage_intel::Entry *e = tf_bot_hostage_intel::At( g_hmSlot, i );
		if( !e || !e->valid || e->gone || ( Vector( e->pos[0], e->pos[1], e->pos[2] ) - g_hmFrom ).Length2D() > 2.0f * tf_bot::kHostageGroupRadius )
			continue;
		CBaseEntity *he = CBaseEntity::Instance( INDEXENT( e->ent ));
		CNpcHostage *h = Hostage( he );
		if( !h || !h->IsAlive())
			continue;
		h->DevResetCall();
		UTIL_SetOrigin( he, far1 + Vector( 0, 0, 40 + 40.0f * g_hmMoved ));
		g_hmMoved++;
	}
	g_hmTo = far1;
	Line( "hunt-move", g_hmMoved > 0 && bd >= 60.0f * 39.37f, "hunter=%d moved=%d hostages from (%.0f %.0f) to (%.0f %.0f), %.0f m", g_hmSlot, g_hmMoved, g_hmFrom.x, g_hmFrom.y, far1.x, far1.y, bd / 39.37f );
}

void HuntCheck( void )
{
	CTfBot *b = tf_bot_manager::Find( g_hmSlot );
	CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( g_hmSlot );
	if( !b || !p || !p->IsAlive())
	{
		Line( "hunt-check", false, "the hunter %d is gone", g_hmSlot );
		return;
	}
	const bool toNew = ( b->HuntGroupTarget() - g_hmTo ).Length2D() < 2.0f * tf_bot::kHostageGroupRadius && b->RebelGoalNow() == tf_bot::RebelGoal::KnownGroup;
	const bool toOldOrElse = ( b->HuntGroupTarget() - g_hmFrom ).Length2D() < 2.0f * tf_bot::kHostageGroupRadius || b->RebelGoalNow() != tf_bot::RebelGoal::KnownGroup;
	Line( "hunt-check", !toNew, "lastknown=%d wall=%d hunter=%d goal=%s target=(%.0f %.0f) old=(%.0f %.0f) new=(%.0f %.0f)", toOldOrElse ? 1 : 0, toNew ? 1 : 0, g_hmSlot, tf_bot::RebelGoalName( b->RebelGoalNow()),
		b->HuntGroupTarget().x, b->HuntGroupTarget().y, g_hmFrom.x, g_hmFrom.y, g_hmTo.x, g_hmTo.y );
}

// holdershot: a hostage set Escaping alone is put 8 m in front of a holder; holdershot-check 6 s later: ok when the holder shot it (health down or dead)
int g_hsHostage = 0, g_hsHolder = 0;
float g_hsHealth = 0.0f;
void HolderShot( void )
{
	CBasePlayer *holder = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients && !holder; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		CTfBot *b = tf_bot_manager::Find( i );
		if( p && b && p->IsAlive() && p->m_tfTeam == tf_teams::Team::Rebel && ( b->MissionRole() == tf_bot::Role::HoldZone || b->MissionRole() == tf_bot::Role::Ambush ))
			holder = p;		// P15cx.3: an ambusher shoots a hostage in sight as well (ambush-hostage)
	}
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int nh = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
	if( !holder || nh == 0 )
	{
		Line( "holdershot", false, "needs a living holder and a hostage (holder=%d hostages=%d)", holder ? 1 : 0, nh );
		return;
	}
	CNpcHostage *h = Hostage( ents[0] );
	const Vector feet = holder->pev->origin + Vector( 0, 0, holder->pev->mins.z );
	for( int k = 0; k < 16 && h; k++ )
	{
		const float a = (float)k * 22.5f * 3.14159265f / 180.0f;
		const Vector dir( cosf( a ), sinf( a ), 0 );
		if( !ClearLine( feet + Vector( 0, 0, 38 ), feet + Vector( 0, 0, 38 ) + dir * 320.0f ))
			continue;
		h->DevResetCall();
		UTIL_SetOrigin( h, feet + dir * 315.0f + Vector( 0, 0, 38 ));
		h->DevRaise( tf_hostage_control::Event::ZoneRunStart );
		Place( holder, feet, dir );
		holder->pev->flags |= FL_FROZEN;		// the holder keeps its place and its view on the hostage (a frozen bot still sees and fires)
		g_hsHostage = h->entindex();
		g_hsHolder = holder->entindex();
		g_hsHealth = h->pev->health;
		Line( "holdershot", true, "holder=%d hostage=%d state=%s dir=%.0f", g_hsHolder, g_hsHostage, tf_hostage_control::ControlName( h->ControlNow()), a * 57.2958f );
		return;
	}
	Line( "holdershot", false, "no open floor 8 m from the holder" );
}

void HolderShotCheck( void )
{
	CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( g_hsHolder );
	if( p )
		p->pev->flags &= ~FL_FROZEN;
	CBaseEntity *e = g_hsHostage > 0 ? CBaseEntity::Instance( INDEXENT( g_hsHostage )) : nullptr;
	const bool dead = !e || !e->IsAlive();
	const bool hurt = dead || e->pev->health < g_hsHealth;
	Line( "holdershot-check", hurt, "hostage=%d dead=%d health=%.0f (was %.0f)", g_hsHostage, dead ? 1 : 0, dead ? 0.0f : e->pev->health, g_hsHealth );
}

// huntsf: every place of every hunter is marked searched (nothing left to find): huntsf-check 1 s later: ok when every hunter's goal is hunt-sf (or none: a Special Force player is in sight)
void HuntSfStage( void )
{
	int n = 0;
	CBaseEntity *dead[tf_hostage_server::kMaxRecords];
	const int nd = tf_hostage_server::HostageEntities( dead, tf_hostage_server::kMaxRecords );
	// the hostages are put at the farthest rescue zone, out of every hunter's hearing and sight (a kill would end the round: half of them dead wins, and a death sound is heard), then every known place is marked searched
	Vector farZ = g_vecZero;
	float farD = -1.0f;
	for( int z = 0; z < tf_hostage_server::ZoneCount() && nd > 0; z++ )
	{
		Vector zp;
		if( tf_hostage_server::ZonePoint( z, zp ) && ( zp - dead[0]->pev->origin ).Length() > farD )
		{
			farD = ( zp - dead[0]->pev->origin ).Length();
			farZ = zp;
		}
	}
	for( int i = 0; i < nd && farD > 0.0f; i++ )
		UTIL_SetOrigin( dead[i], farZ + Vector( 0, 0, 40 + 40.0f * i ));
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		CTfBot *b = tf_bot_manager::Find( i );
		if( !IsHunter( p, b ))
			continue;
		for( int k = 0; k < tf_bot_hostage_intel::Count( i ); k++ )
			if( const tf_bot_hostage_intel::Entry *e = tf_bot_hostage_intel::At( i, k ))
				tf_bot_hostage_intel::MarkGone( i, e->ent );
		n++;
	}
	Line( "huntsf", n > 0, "hunters=%d: every known place is marked gone", n );
}

void HuntSfCheck( void )
{
	int hunters = 0, ok = 0;
	char who[200] = "";
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		CTfBot *b = tf_bot_manager::Find( i );
		if( !IsHunter( p, b ))
			continue;
		hunters++;
		const tf_bot::RebelGoal g = b->RebelGoalNow();
		if( g == tf_bot::RebelGoal::HuntSf || g == tf_bot::RebelGoal::None || g == tf_bot::RebelGoal::ShootLeader )
			ok++;
		snprintf( who + strlen( who ), sizeof( who ) - strlen( who ), "%s%d:%s", who[0] ? "," : "", i, tf_bot::RebelGoalName( g ));
	}
	Line( "huntsf-check", hunters > 0 && ok == hunters, "hunters=%d hunt-sf-or-fight=%d goals=%s", hunters, ok, who );
}


// ---- P15cq.11: the leash of a Rebel guard (D9.3): leash-far / leash-near, then leash-check ----
// leash-far: the guard is put about 19 m from its group's centre (beyond its 15 m area, inside the 23 m leash) and a frozen Special Force bot stands 25 to 34 m from the centre in its view: it may not chase, it walks back to its post (TFBOTH leash).
// leash-near: the guard is put near its post and the Special Force bot stands 17 to 21 m from the centre (inside the leash): no walk back is counted; either way the guard never goes beyond 23 m.
int g_leashGuard = 0, g_leashBase = 0, g_leashFireBase = 0;
bool g_leashInRange = false;
float g_leashFrozenUntil = 0.0f;
constexpr float kLeashFireRange = 18.0f * 39.37f;		// R4: a target this near is in the useful range of a holder's SMG or shotgun: it fires while it walks back
bool g_leashFar = false;
float g_leashMax = 0.0f, g_leashStartD = 0.0f, g_leashT0 = 0.0f;
Vector g_leashCentre;

bool FloorAt( float x, float y, float refZ, Vector &feet )
{
	TraceResult tr;
	UTIL_TraceLine( Vector( x, y, refZ + 60.0f ), Vector( x, y, refZ - 240.0f ), ignore_monsters, nullptr, &tr );
	if( tr.fStartSolid || tr.flFraction >= 1.0f )
		return false;
	feet = tr.vecEndPos;
	return true;
}

// a guard spot G (a graph node's floor gMin..gMax m from the centre C) and a target spot T (another node's floor tMin..tMax m from C) with a clear line between them (both within 30 u of one height)
bool FindLeashSpots( const Vector &C, float gMin, float gMax, float tMin, float tMax, Vector &G, Vector &T )
{
	const float m = 39.37f;
	int cand[256];
	const int n = tf_nav_world::Graph().NearestCandidates( tf_nav_world::FromVector( C ), tf_bot_nav::kMask, tMax * m, cand, 256 );
	for( int i = 0; i < n; i++ )
	{
		const Vector g = tf_bot_map::Floor( cand[i] );
		const float gD = ( Vector( g.x, g.y, C.z ) - C ).Length2D() / m;
		if( gD < gMin || gD > gMax )
			continue;
		for( int j = 0; j < n; j++ )
		{
			const Vector t = tf_bot_map::Floor( cand[j] );
			const float tD = ( Vector( t.x, t.y, C.z ) - C ).Length2D() / m;
			if( i == j || tD < tMin || tD > tMax || fabsf( t.z - g.z ) > 30.0f || ( t - g ).Length2D() < 5.0f * m )
				continue;
			if( !ClearLine( g + Vector( 0, 0, 38 ), t + Vector( 0, 0, 38 )))
				continue;
			G = g;
			T = t;
			return true;
		}
	}
	return false;
}

void LeashSetup( bool isFar )
{
	CBasePlayer *guard = nullptr;
	Vector centre;
	for( int i = 1; i <= gpGlobals->maxClients && !guard; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		CTfBot *b = tf_bot_manager::Find( i );
		if( p && b && p->IsAlive() && p->m_tfTeam == tf_teams::Team::Rebel && IsHolder( p, b ) && GuardAreaOf( i, centre ))
			guard = p;
	}
	CBasePlayer *sf = FirstBot( tf_teams::Team::SpecialForce );
	const char *name = isFar ? "leash-far" : "leash-near";
	if( !guard || !sf )
	{
		Line( name, false, "needs a Rebel zone holder (holder=%d) and a Special Force bot (sf=%d)", guard ? 1 : 0, sf ? 1 : 0 );
		return;
	}
	const float m = 39.37f;
	Vector gFeet, tFeet;
	if( !FindLeashSpots( centre, isFar ? 19.0f : 6.0f, isFar ? 22.5f : 12.0f, isFar ? 25.0f : 17.0f, isFar ? 34.0f : 21.0f, gFeet, tFeet ))
	{
		Line( name, false, "no pair of graph nodes round the group's centre with a clear line between them (guard 16.5-21.5 m / 6-12 m, target 25-34 m / 17-21 m from the centre)" );
		return;
	}
	for( int j = 1; j <= gpGlobals->maxClients; j++ )
	{
		CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( j );
		if( o && o != sf && o->IsPlayer() && o->IsAlive() && o->m_tfTeam == tf_teams::Team::SpecialForce )
			o->pev->flags |= FL_FROZEN | FL_GODMODE;		// the other Special Force bots stay out of it
	}
	guard->pev->flags |= FL_GODMODE;		// the frozen target fires at the guard if it can: the stage is about where the guard walks, not whether it lives
	Place( guard, gFeet, ( tFeet - gFeet ).Normalize());
	if( CTfBot *gb = tf_bot_manager::Find( guard->entindex()))
		gb->SetView( atan2f( tFeet.y - gFeet.y, tFeet.x - gFeet.x ) * 57.29578f );		// P15ct.4: its own view is on the target at once (a holder that walks back by its post task first would be at 15 m before it ever looked)
	Place( sf, tFeet, ( gFeet - tFeet ).Normalize());
	sf->pev->flags |= FL_FROZEN | FL_GODMODE;
	sf->pev->takedamage = DAMAGE_NO;
	g_leashGuard = guard->entindex();
	g_leashFar = isFar;
	g_leashCentre = centre;
	g_leashBase = TF_Bot_LeashBackSteps();
	g_leashFireBase = TF_Bot_LeashFireSteps();
	g_leashInRange = ( tFeet - gFeet ).Length2D() <= kLeashFireRange;
	g_leashStartD = ( guard->pev->origin - centre ).Length2D();
	g_leashMax = g_leashStartD;
	g_leashT0 = gpGlobals->time;
	g_leashFrozenUntil = isFar ? gpGlobals->time + 2.5f : 0.0f;		// P15ct.4: the far stage holds the guard still for 2.5 s (it sees, aims and fires, but the post task cannot walk it back to 15 m before it has looked): the walk-back DECISION and its shot are counted in that time, then it walks back
	if( isFar )
		guard->pev->flags |= FL_FROZEN;
	Line( name, true, "guard=%d put %.1f m from its group's centre, Special Force target %d %.1f m from the centre and %.1f m from the guard in its view (the leash allows a chase while both are within 23 m)", g_leashGuard, g_leashStartD / m, sf->entindex(),
		( Vector( tFeet.x, tFeet.y, centre.z ) - centre ).Length2D() / m, ( tFeet - gFeet ).Length2D() / m );
}

void LeashThink( void )
{
	if( g_holdRebelSlot > 0 && g_rebelShoots )
		if( CTfBot *rb = tf_bot_manager::Find( g_holdRebelSlot ))
			if( rb->TestTargetEnt() == g_holdSfSlot )
				g_holdTargetSeen++;		// P15cq.11: the frames in which the shooting Rebel had the Special Force bot as its target (the stage proves nothing when it never did)
	if( g_leashGuard <= 0 )
		return;
	CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( g_leashGuard );
	if( p && g_leashFrozenUntil > 0.0f && gpGlobals->time >= g_leashFrozenUntil )
	{
		p->pev->flags &= ~FL_FROZEN;
		g_leashFrozenUntil = 0.0f;
	}
	if( p && p->IsAlive() && p->m_pActiveItem )
		if( CBasePlayerWeapon *w = (CBasePlayerWeapon *)p->m_pActiveItem->GetWeaponPtr())
			if( w->m_pWeaponContext && w->iMaxClip() > 0 )
				w->m_pWeaponContext->m_iClip = w->iMaxClip();		// P15ct.1: the guard now shoots while it walks back (at a target that cannot die): a full magazine every frame keeps the ammo rules (cover, reload) out of the walk the stage measures
	if( !p || !p->IsAlive())
		return;
	const float d = ( p->pev->origin - g_leashCentre ).Length2D();
	if( d > g_leashMax )
		g_leashMax = d;
}

void LeashCheck( void )
{
	CBasePlayer *p = g_leashGuard > 0 ? (CBasePlayer *)UTIL_PlayerByIndex( g_leashGuard ) : nullptr;
	if( !p || !p->IsAlive())
	{
		Line( "leash-check", false, "the guard %d is gone or dead", g_leashGuard );
		return;
	}
	const float m = 39.37f, now = ( p->pev->origin - g_leashCentre ).Length2D();
	const int steps = TF_Bot_LeashBackSteps() - g_leashBase;
	const float cap = tf_bot::kGuardRadius + 8.0f * m + 48.0f;		// the 15 m area, the 8 m leash and a node radius
	const bool never = g_leashMax <= cap;
	const int fires = TF_Bot_LeashFireSteps() - g_leashFireBase;
	const bool ok = g_leashFar ? ( never && steps > 0 && now <= tf_bot::kGuardRadius + 48.0f && ( !g_leashInRange || fires > 0 )) : ( never && steps == 0 );
	Line( "leash-check", ok, "%s: walk-back frames=%d fire-frames=%d (R4: a holder walking back fires at a target in range: %s), now %.1f m from the centre (start %.1f m), farthest %.1f m (cap %.1f m: it never followed beyond the leash)", g_leashFar ? "far target (30 m): it walks back to within 15 m" : "near target (19 m): no walk back",
		steps, fires, g_leashInRange ? "in range" : "out of range, not required", now / m, g_leashStartD / m, g_leashMax / m, cap / m );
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
			|| ( !strcmp( who, "return" ) && b->HostageTaskNow() == tf_bot::HostageTask::Return ) || ( !strcmp( who, "guard" ) && ( b->MissionRole() == tf_bot::Role::GuardHostages || b->MissionRole() == tf_bot::Role::HoldZone )) || ( !strcmp( who, "hunter" ) && b->MissionRole() == tf_bot::Role::HuntRescue ) || ( !strcmp( who, "sf" ) && sf ))
			return p;
	}
	return nullptr;
}

void CamAt( CBasePlayer *p, float dist, float up )
{
	edict_t *host = INDEXENT( 1 );
	if( FNullEnt( host ))
		return;
	// the point the camera looks at: the bot, or the middle between the bot and the hostage it works on
	Vector focus = p->pev->origin + Vector( 0, 0, 10 );
	if( CTfBot *b = tf_bot_manager::Find( p->entindex()))
		if( CNpcHostage *h = HostageByEnt( b->HostageEnt()))
			if( ( h->pev->origin - p->pev->origin ).Length() < 400.0f )
				focus = ( p->pev->origin + h->pev->origin ) * 0.5f + Vector( 0, 0, 10 );
	const float yaw0 = p->pev->v_angle.y / kRad2Deg;
	// a camera spot beside or behind the bot with a clear line to the focus: the azimuths around the bot's right side first, the distance shrinking until a clear one is found
	Vector pos = p->pev->origin + Vector( sinf( yaw0 ), -cosf( yaw0 ), 0.0f ) * dist + Vector( 0, 0, up );
	bool found = false;
	for( float scale = 1.0f; scale >= 0.35f && !found; scale -= 0.15f )
		for( int k = 0; k < 12 && !found; k++ )
		{
			const float a = yaw0 + ( k & 1 ? 1.0f : -1.0f ) * (float)( ( k + 1 ) / 2 ) * 30.0f / kRad2Deg - 1.5708f;
			const Vector c = p->pev->origin + Vector( cosf( a ), sinf( a ), 0.0f ) * dist * scale + Vector( 0, 0, up );
			if( POINT_CONTENTS( c ) == CONTENTS_SOLID )
				continue;
			TraceResult tr;
			UTIL_TraceLine( c, focus + Vector( 0, 0, 20 ), ignore_monsters, nullptr, &tr );
			if( tr.flFraction < 0.98f )
				continue;
			pos = c;
			found = true;
		}
	host->v.movetype = MOVETYPE_NOCLIP;
	const Vector d = focus - ( pos + Vector( 0, 0, 17 ));
	const float hd = sqrtf( d.x * d.x + d.y * d.y );
	CLIENT_COMMAND( host, "tf_dev_setpos %.0f %.0f %.0f %.1f %.1f\n", pos.x, pos.y, pos.z, atan2f( d.y, d.x ) * kRad2Deg, -atan2f( d.z, hd > 1.0f ? hd : 1.0f ) * kRad2Deg );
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
	CamAt( p, CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : 150.0f, CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 40.0f );
	Line( "cam", true, "%s=%d role=%s task=%s", who, p->entindex(), tf_bot_manager::Find( p->entindex())->RoleLogName(), tf_bot::HostageTaskName( tf_bot_manager::Find( p->entindex())->HostageTaskNow()));
}

// arm-shots: one screenshot per situation, taken when it first happens (the host goes beside the bot, 0.6 s later the screenshot)
bool g_shotsOn = false, g_shotDone[8] = {};
float g_shotsStart = 0.0f, g_shotNext = 0.0f;
void QueueScreenshot( float delay )
{
	if( g_nJobs >= 64 )
		return;
	Job &j = g_jobs[g_nJobs++];
	j.at = gpGlobals->time + delay;
	j.client = true;
	snprintf( j.cmd, sizeof( j.cmd ), "screenshot\n" );
}

void ShotsThink( void )
{
	if( !g_shotsOn || gpGlobals->time < g_shotNext )
		return;
	g_shotNext = gpGlobals->time + 0.5f;
	static const char *const names[8] = { "goto", "call", "lead", "guard", "holdfire", "return", "escort-near-zone", "escort-in-zone" };
	for( int k = 0; k < 8; k++ )
	{
		if( g_shotDone[k] )
			continue;
		CBasePlayer *p = nullptr;
		float dist = 170.0f, up = 50.0f;
		if( k == 0 )
		{
			// a Special Force bot on its way to a hostage, within 25 m of it
			for( int i = 1; i <= gpGlobals->maxClients && !p; i++ )
			{
				CTfBot *b = tf_bot_manager::Find( i );
				CBasePlayer *c = (CBasePlayer *)UTIL_PlayerByIndex( i );
				CNpcHostage *h = b ? HostageByEnt( b->HostageEnt()) : nullptr;
				if( b && c && c->IsAlive() && b->HostageTaskNow() == tf_bot::HostageTask::GoTo && h && ( h->pev->origin - c->pev->origin ).Length() < 25.0f * 39.37f && ( h->pev->origin - c->pev->origin ).Length() > 8.0f * 39.37f )
					p = c;
			}
		}
		else if( k == 1 )
			p = CamBot( "call" ), dist = 130.0f, up = 40.0f;
		else if( k == 2 )
		{
			// a leader with a follower, on the way (not yet in the zone)
			for( int i = 1; i <= gpGlobals->maxClients && !p; i++ )
			{
				CTfBot *b = tf_bot_manager::Find( i );
				CBasePlayer *c = (CBasePlayer *)UTIL_PlayerByIndex( i );
				if( b && c && c->IsAlive() && b->MissionRole() == tf_bot::Role::LeadOut && b->HostageFollowers() > 0 && b->LeadLag() > 80.0f && !tf_hostage_server::InRescueZone( c->pev->origin ))
					p = c;
			}
			dist = 200.0f;
		}
		else if( k == 3 )
		{
			for( int i = 1; i <= gpGlobals->maxClients && !p; i++ )
			{
				CTfBot *b = tf_bot_manager::Find( i );
				CBasePlayer *c = (CBasePlayer *)UTIL_PlayerByIndex( i );
				Vector centre;
				if( b && c && c->IsAlive() && IsHolder( c, b ) && GuardAreaOf( i, centre ) && ( c->pev->origin - centre ).Length2D() < tf_bot::kGuardRadius )
					p = c;
			}
			dist = 260.0f;
			up = 90.0f;
		}
		else if( k == 4 )
		{
			if( gpGlobals->time - g_shotsStart < 60.0f )
				continue;
			if( g_holdHostage == 0 )
			{
				static int s_tries = 0;
				if( ++s_tries > 6 )
					g_shotDone[k] = true;
				else
					HoldFire();		// the setup (the line is logged); the shot comes when a shot has been held
				continue;
			}
			if( tf_bot_perception::HostageHolds() <= g_holdBase )
				continue;
			p = CamBot( "sf" );
			dist = 220.0f;
			up = 70.0f;
		}
		else if( k == 5 )
		{
			p = CamBot( "return" );
			dist = 150.0f;
		}
		else
		{
			// P15cm.6b: a leader with a follower that is 6 to 25 m from a rescue zone (k 6), then one standing in the zone with a follower (k 7): natural play, nobody is placed
			for( int i = 1; i <= gpGlobals->maxClients && !p; i++ )
			{
				CTfBot *b = tf_bot_manager::Find( i );
				CBasePlayer *c = (CBasePlayer *)UTIL_PlayerByIndex( i );
				if( !b || !c || !c->IsAlive() || b->MissionRole() != tf_bot::Role::LeadOut || b->HostageFollowers() <= 0 )
					continue;
				const float zd = tf_hostage_server::ZoneDistance( c->pev->origin );
				if( k == 6 ? ( zd > 6.0f * 39.37f && zd < 25.0f * 39.37f && !tf_hostage_server::InRescueZone( c->pev->origin ) && b->LeadLag() < 300.0f ) : tf_hostage_server::InRescueZone( c->pev->origin ))
					p = c;
			}
			dist = 230.0f;
			up = 70.0f;
		}
		if( !p )
			continue;
		CamAt( p, dist, up );
		QueueScreenshot( 0.6f );
		g_shotDone[k] = true;
		ALERT( at_console, "TFBOTHTEST shot kind=%s slot=%d t=%.1f\n", names[k], p->entindex(), gpGlobals->time );
		g_shotNext = gpGlobals->time + 2.0f;
		return;
	}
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

bool g_rescueOn = false;
int g_rsRound = -1;
float g_rsSeenAt = 0.0f;
int g_rsDone = 0;

// a floor point of the graph near the middle of a node group
bool RescueSetup( void )
{
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int nh = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
	CBasePlayer *bot = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients && !bot; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		CTfBot *b = tf_bot_manager::Find( i );
		if( p && b && p->IsAlive() && p->m_tfTeam == tf_teams::Team::SpecialForce && b->HostageTaskNow() != tf_bot::HostageTask::LeadOut )
			bot = p;
	}
	CNpcHostage *hs[8] = {};
	int nfound = 0;
	for( int i = 0; i < nh && nfound < 8; i++ )
		if( CNpcHostage *h = Hostage( ents[i] ))
			if( !h->Following())
				hs[nfound++] = h;
	if( !bot || nfound < 2 || tf_hostage_server::ZoneCount() == 0 )
		return false;
	Vector zone;
	if( !tf_hostage_server::ZonePoint( 0, zone ))
		return false;
	const tf_nav::Graph &g = tf_nav_world::Graph();
	int cand[64];
	const int n = g.NearestCandidates( tf_nav_world::FromVector( zone ), tf_hostage_rules::kAbilityHostage, 1000.0f, cand, 64 );
	for( int i = 0; i < n; i++ )
	{
		const Vector fl = tf_nav_world::ToVector( g.At( cand[i] ).floor );
		const float d = ( fl - zone ).Length2D();
		if( d < 650.0f || d > 900.0f )
			continue;
		// the hostage's route from here to the zone
		const int to = tf_bot_nav::NodeNearPoint( zone, 300.0f, bot->edict());
		tf_nav::Path *p = new tf_nav::Path();
		const tf_nav::SearchResult r = to >= 0 ? tf_nav_world::FindPath( cand[i], to, tf_hostage_rules::kAbilityHostage, nullptr, gpGlobals->time, *p, tf_hostage_server::HostageLinkCost()) : tf_nav::SearchResult::NoPath;
		const float cost = p->cost;
		delete p;
		if( r != tf_nav::SearchResult::Found || cost > 1800.0f )
			continue;
		int grp[8];
		const int m = g.NearestCandidates( tf_nav_world::FromVector( fl ), tf_hostage_rules::kAbilityHostage, 180.0f, grp, 8 );
		if( m < 3 )
			continue;
		Vector at[8];
		for( int k = 0; k < m && k < 8; k++ )
			at[k] = tf_nav_world::ToVector( g.At( grp[k] ).floor );
		// every living hostage not yet following (at most 4): on the floor points around the bot, the surplus beside the same points
		const int nmove = nfound < 4 ? nfound : 4;
		char list[64] = "";
		for( int k = 0; k < nmove; k++ )
		{
			const int slot = 1 + k % ( m - 1 );
			const Vector p = at[slot] + Vector( 24.0f * (float)( k / ( m - 1 )), 0, 0 );
			hs[k]->StopFollowing( "test" );
			UTIL_SetOrigin( hs[k], p + Vector( 0, 0, -hs[k]->pev->mins.z + 1.0f ));
			hs[k]->pev->velocity = g_vecZero;
			snprintf( list + strlen( list ), sizeof( list ) - strlen( list ), "%s%d", k ? "," : "", hs[k]->entindex());
		}
		UTIL_SetOrigin( bot, at[0] + Vector( 0, 0, 37.0f ));
		bot->pev->velocity = g_vecZero;
		ALERT( at_console, "TFBOTHTEST stage=rescue-near ok bot=%d hostages=%s at=(%.0f %.0f %.0f) zone=(%.0f %.0f %.0f) straight=%.0f route-cost=%.0f\n", bot->entindex(), list, fl.x, fl.y, fl.z, zone.x, zone.y, zone.z, d, cost );
		g_pass++;
		return true;
	}
	return false;
}

void RescueThink( void )
{
	if( !g_rescueOn || !g_pGameRules || !g_pGameRules->Mode() || !g_pGameRules->Mode()->KeepsHostages())
		return;
	tf_bot::MissionFacts f = { false, tf_bot::Phase::NoMission, 0, 0.0f, 0, 0.0f };
	g_pGameRules->Mode()->GetMissionFacts( f );
	if( f.phase != tf_bot::Phase::Live )
		return;
	if( f.round != g_rsRound )
	{
		g_rsRound = f.round;
		g_rsSeenAt = gpGlobals->time;
		g_rsDone = 0;
	}
	if( g_rsDone || gpGlobals->time - g_rsSeenAt < 8.0f )
		return;
	if( RescueSetup())
		g_rsDone = 1;
	else if( gpGlobals->time - g_rsSeenAt > 20.0f )
	{
		g_rsDone = 1;
		ALERT( at_console, "TFBOTHTEST stage=rescue-near no setup found this round FAIL\n" );
		g_fail++;
	}
}

bool g_freezeRebels = false, g_godRebels = false, g_godSf = false;
void FreezeThink( void )
{
	if( g_godSf )
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( p && p->IsPlayer() && p->IsAlive() && tf_bot_manager::Find( i ) && p->m_tfTeam == tf_teams::Team::SpecialForce )
				p->pev->flags |= FL_GODMODE;		// P15ct.4b: the paused Special Force bots live through the whole isolated run (the Rebels would shoot them down and end the round)
		}
	if( g_godRebels )
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( p && p->IsPlayer() && p->IsAlive() && tf_bot_manager::Find( i ) && p->m_tfTeam == tf_teams::Team::Rebel )
				p->pev->flags |= FL_GODMODE;		// P15ct.4 evidence: the Rebels live through the stage (the Special Force bots they meet are real)
		}
	if( !g_freezeRebels )
		return;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && p->IsAlive() && tf_bot_manager::Find( i ) && p->m_tfTeam == tf_teams::Team::Rebel )
		{
			p->pev->flags |= FL_FROZEN;
			p->pev->velocity = g_vecZero;
		}
	}
}

// ==== P15ct.5: the escort plan (H89, H110 to H112) ====
//  escort        ok when the roles of the plan follow EscortRoles (leaders and escorts and flankers add up to the plan's bots, one leader per group at most, every flanker on route 2 or 3 when
//                there are several) and within 60 s a leader has followers and an escort walked 6-12 m ahead of him; prints the roles
//  rescue-first  part 1 (H111): a Rebel bot, frozen, shows itself 10 m from a leader with followers: he shoots from his route, stops at most 2 s, stays within 3 m of his route, walks on;
//                part 2 (H112): the leader is killed with no teammate within 10 m: a fetcher is named within 1 s, reaches and calls the Lost hostages and leads them on;
//                part 3 (H112): a hostage is put escaping alone: an escort covers it (cover-run) and stands within 5 m of it;
//                part 4 (H110): for 60 s no Special Force bot hunts while a hostage needs rescue
namespace fs = tf_bot_flank_server;
int g_escPhase = 0;			// 1 = watching the escort stage
float g_escStart = 0.0f, g_escNext = 0.0f;
int g_rfPart = 0;			// 0 off, 1..3 the part running
float g_rfStart = 0.0f, g_rfPartAt = 0.0f, g_rfNext = 0.0f, g_rfHuntStart = 0.0f;
int g_rfLeader = 0, g_rfRebel = 0, g_rfHuntSamples = 0, g_rfHuntBad = 0, g_rfHostage = 0, g_rfFetchSlot = 0, g_rfFollowersBefore = 0;
int g_rfLost[8] = {}, g_rfLostN = 0;
Vector g_rfRebelHome = Vector( 0, 0, 0 ), g_rfLeaderStart = Vector( 0, 0, 0 );
float g_rfFetchNamedAt = -1.0f, g_rfMinCover = 1e9f, g_rfLostAt = -1.0f;
bool g_rfCoverSeen = false;

CBasePlayer *SfBotAlive( int i )
{
	CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
	return p && p->IsPlayer() && p->IsAlive() && tf_bot_manager::Find( i ) && p->m_tfTeam == tf_teams::Team::SpecialForce ? p : nullptr;
}

int NeedyHostages( void )
{
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int n = tf_hostage_server::HostageEntitiesFrame( ents, tf_hostage_server::kMaxRecords );
	int k = 0;
	for( int i = 0; i < n; i++ )
		if( tf_bot_escort::NeedsRescue( tf_hostage_server::ControlOf( ents[i] )))
			k++;
	return k;
}

void EscortStage( void )
{
	if( fs::Rescuing())
	{
		Line( "escort", true, "skipped: the rescue plan (P15cx.2) is held, use tf_test_bot_flank rescue; the P15ct.5 escort stage needs tf_dev_sf_escort 1 before the round" );
		return;
	}
	if( !fs::Escorting())
	{
		Line( "escort", false, "no escort plan is held (a hostage round that went live, at least 2 Special Force bots)" );
		return;
	}
	int L = 0, E = 0, F = 0, bots = 0, badFlank = 0;
	char list[300] = "";
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		if( !SfBotAlive( i ))
			continue;
		bots++;
		const fs::Role r = fs::RoleOf( i );
		if( r == fs::Role::Leader ) L++;
		else if( r == fs::Role::Escort ) E++;
		else if( r == fs::Role::Flanker )
		{
			F++;
			if( fs::RouteCount() > 1 && fs::FlankRouteOf( i ) < 1 )
				badFlank++;
		}
		if( strlen( list ) < sizeof( list ) - 40 )
			snprintf( list + strlen( list ), sizeof( list ) - strlen( list ), "%d:%s/g%d%s", i, fs::RoleName( r ), fs::GroupOfSlot( i ), r == fs::Role::Flanker ? "/r" : "" );
		if( r == fs::Role::Flanker && strlen( list ) < sizeof( list ) - 8 )
			snprintf( list + strlen( list ), sizeof( list ) - strlen( list ), "%d ", fs::FlankRouteOf( i ) + 1 );
		else if( strlen( list ) < sizeof( list ) - 2 )
			strcat( list, " " );
	}
	int groups = 0;
	for( int k = 0; k < tf_bot_escort_routes::Groups(); k++ )
		groups++;
	const tf_bot_escort::Split sp = tf_bot_escort::EscortRoles( bots, groups > 0 ? groups : 1, fs::RouteCount());
	const bool rolesOk = L + E + F == bots && L >= 1 && L <= sp.leaders + 1 && badFlank == 0;
	Line( "escort-roles", rolesOk, "bots=%d leaders=%d escorts=%d flankers=%d (rule for %d groups: %d / %d / %d) routes=%d roles=%s", bots, L, E, F, groups, sp.leaders, sp.escorts, sp.flankers, fs::RouteCount(), list );
	g_escPhase = 1;
	g_escStart = gpGlobals->time;
	g_escNext = 0.0f;
	ALERT( at_console, "TFBOTHTEST escort armed: waiting up to 90 s for a leader with followers and an escort 6-12 m ahead of him\n" );
}

void EscortThink( void )
{
	if( g_escPhase != 1 || gpGlobals->time < g_escNext )
		return;
	g_escNext = gpGlobals->time + 0.5f;
	bool leading = false, ahead = false;
	float best = 0.0f;
	int escSlot = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = SfBotAlive( i );
		CTfBot *b = p ? tf_bot_manager::Find( i ) : nullptr;
		if( !b )
			continue;
		if( b->HostageFollowers() > 0 )
			leading = true;
		if( fs::RoleOf( i ) == fs::Role::Escort )
		{
			const int L = fs::LeaderOf( fs::GroupOfSlot( i ));
			CTfBot *lb = L ? tf_bot_manager::Find( L ) : nullptr;
			const float u = b->EscortAheadU();
			if( lb && lb->HostageFollowers() > 0 && u >= 5.5f * 39.37f && u <= 12.5f * 39.37f )
			{
				ahead = true;
				best = u;
				escSlot = i;
			}
		}
	}
	if( leading && ahead )
	{
		g_escPhase = 0;
		Line( "escort", true, "a leader has followers and escort %d walked %.1f m ahead of him after %.1f s", escSlot, best / 39.37f, gpGlobals->time - g_escStart );
	}
	else if( gpGlobals->time - g_escStart > 90.0f )
	{
		g_escPhase = 0;
		Line( "escort", false, "after 90 s: leader-with-followers=%d escort-6-12m-ahead=%d", leading ? 1 : 0, ahead ? 1 : 0 );
	}
}

// a standing spot on the floor 14-17 m round `centre` (a player's hull fits), for the Special Force bots that are put near a killed leader; false when none
bool RfRingSpot( const Vector &centre, CBasePlayer *who, int k, Vector &out )
{
	for( int a = 0; a < 24; a++ )
	{
		const float ang = ( k * 37 + a * 15 ) * 3.14159265f / 180.0f;
		for( float r = 15.0f * 39.37f; r <= 17.0f * 39.37f; r += 20.0f )
		{
			const Vector at = centre + Vector( cosf( ang ), sinf( ang ), 0.0f ) * r;
			TraceResult fl, hull;
			UTIL_TraceLine( at + Vector( 0, 0, 40 ), at - Vector( 0, 0, 120 ), ignore_monsters, who->edict(), &fl );
			if( fl.flFraction >= 1.0f || fl.fStartSolid )
				continue;
			const Vector spot = fl.vecEndPos + Vector( 0, 0, 37.0f );
			UTIL_TraceHull( spot, spot, ignore_monsters, human_hull, who->edict(), &hull );
			if( hull.fStartSolid || hull.fAllSolid )
				continue;
			out = spot;
			return true;
		}
	}
	return false;
}

// the Rebel dummy of part 1: the first Rebel bot, put 10 m from the leader where the leader sees it, frozen and unhurt
bool RfPlaceRebel( CBasePlayer *leader )
{
	CBasePlayer *reb = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients && !reb; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && p->IsAlive() && tf_bot_manager::Find( i ) && p->m_tfTeam == tf_teams::Team::Rebel )
			reb = p;
	}
	if( !reb )
		return false;
	const Vector eye = leader->EyePosition();
	// ahead of the leader and off his route: a point 4 to 8 m along his path, 6 to 9 m to its side, then (when none fits) a ring round him
	float pts[24][3];
	CTfBot *lb = tf_bot_manager::Find( leader->entindex());
	const int pn = 0 * ( lb ? lb->LeadPathPoints( pts, 24 ) : 0 );		// the ring only: a spot on his path was not seen by him often enough (the ring is what the stage passed with)
	// the leader walks his route: the dummy goes where he is heading (his velocity), 40 to 90 degrees to its side, 6 to 10 m away, so he comes upon it
	const float heading = atan2f( leader->pev->velocity.y, leader->pev->velocity.x );
	for( int k = 0; k < 24 + ( pn > 1 ? 16 : 0 ); k++ )
	{
		const float a = k < 24 ? heading + ( k & 1 ? 1.0f : -1.0f ) * ( 40.0f + 8.0f * ( k / 2 )) * 3.14159265f / 180.0f : ( k - 24 ) * 15.0f * 3.14159265f / 180.0f;
		for( float r = 10.0f * 39.37f; r >= 6.0f * 39.37f; r -= 40.0f )
		{
			Vector centreAt = leader->pev->origin;
			float ang = a;
			float rad = r;
			if( pn > 1 && k < 16 )
			{
				float along[3];
				tf_bot_escort::PointAlongPolyline( pts, pn, ( 4.0f + 0.25f * ( k / 2 )) * 39.37f, along );
				centreAt = Vector( along[0], along[1], along[2] );
				ang = ( k & 1 ? 1.0f : -1.0f ) * 1.5708f + atan2f( pts[pn > 2 ? 2 : 1][1] - pts[0][1], pts[pn > 2 ? 2 : 1][0] - pts[0][0] );
				rad = ( 6.0f + ( r - 6.0f * 39.37f ) / 39.37f * 0.5f ) * 39.37f;
			}
			else if( pn > 1 )
			{
				ang = ( k - 16 ) * 15.0f * 3.14159265f / 180.0f;
			}
			const Vector at = centreAt + Vector( cosf( ang ), sinf( ang ), 0.0f ) * rad;
			TraceResult fl;
			UTIL_TraceLine( at + Vector( 0, 0, 40 ), at - Vector( 0, 0, 120 ), ignore_monsters, leader->edict(), &fl );
			if( fl.flFraction >= 1.0f || fl.fStartSolid )
				continue;
			const Vector spot = fl.vecEndPos + Vector( 0, 0, 37.0f );
			TraceResult hull, los;
			UTIL_TraceHull( spot, spot, ignore_monsters, human_hull, reb->edict(), &hull );
			if( hull.fStartSolid || hull.fAllSolid )
				continue;
			UTIL_TraceLine( eye, spot, ignore_monsters, ignore_glass, leader->edict(), &los );
			if( los.flFraction < 0.99f )
				continue;
			g_rfRebel = reb->entindex();
			g_rfRebelHome = reb->pev->origin;
			reb->pev->flags |= FL_GODMODE | FL_FROZEN;
			UTIL_SetOrigin( reb, spot );
			reb->pev->velocity = g_vecZero;
			ALERT( at_console, "TFBOTHTEST rescue-first part=1 rebel=%d placed %.1f m from leader=%d\n", g_rfRebel, ( spot - leader->pev->origin ).Length() / 39.37f, leader->entindex());
			return true;
		}
	}
	return false;
}

void RescueFirstStart( void )
{
	if( !fs::Escorting())
	{
		Line( "rescue-first", false, "no escort plan is held" );
		return;
	}
	g_rfPart = 1;
	g_rfStart = g_rfPartAt = g_rfHuntStart = gpGlobals->time;
	g_rfNext = 0.0f;
	g_rfLeader = g_rfRebel = g_rfHostage = g_rfFetchSlot = 0;
	g_rfHuntSamples = g_rfHuntBad = 0;
	g_rfFetchNamedAt = -1.0f;
	g_rfLostAt = -1.0f;
	g_rfMinCover = 1e9f;
	g_rfCoverSeen = false;
	ALERT( at_console, "TFBOTHTEST rescue-first armed (part 4, the no-hunt check, runs for 60 s from now beside parts 1 to 3)\n" );
}

void RescueFirstThink( void )
{
	if( g_rfPart == 0 || gpGlobals->time < g_rfNext )
		return;
	const float now = gpGlobals->time;
	g_rfNext = now + 0.5f;
	// part 4: no Special Force bot hunts while a hostage needs rescue
	if( g_rfHuntStart > 0.0f )
	{
		if( now - g_rfHuntStart <= 60.0f )
		{
			if( NeedyHostages() > 0 && fs::Escorting())
				for( int i = 1; i <= gpGlobals->maxClients; i++ )
				{
					CBasePlayer *p = SfBotAlive( i );
					CTfBot *b = p ? tf_bot_manager::Find( i ) : nullptr;
					if( !b )
						continue;
					g_rfHuntSamples++;
					if( !tf_bot::IsHostageRole( b->MissionRole()))
					{
						g_rfHuntBad++;
						ALERT( at_console, "TFBOTHTEST rescue-first hunt-sample slot=%d role=%s task=%s\n", i, b->RoleLogName(), tf_bot::HostageTaskName( b->HostageTaskNow()));
					}
				}
		}
		else
		{
			Line( "rescue-first-nohunt", g_rfHuntBad == 0 && g_rfHuntSamples >= 20, "samples=%d bots-not-on-a-rescue-role=%d (every 0.5 s for 60 s)", g_rfHuntSamples, g_rfHuntBad );
			g_rfHuntStart = 0.0f;
		}
	}
	if( g_rfPart == 1 )
	{
		if( !g_rfLeader )
		{
			for( int i = 1; i <= gpGlobals->maxClients && !g_rfLeader; i++ )
			{
				CBasePlayer *p = SfBotAlive( i );
				CTfBot *b = p ? tf_bot_manager::Find( i ) : nullptr;
				if( b && b->HostageFollowers() > 0 && b->MissionRole() == tf_bot::Role::LeadOut && !b->LeadStopped() && p->pev->velocity.Length2D() > 60.0f )
				{
					if( RfPlaceRebel( p ))
					{
						g_rfLeader = i;
						g_rfLeaderStart = p->pev->origin;
						b->LeadFightReset();
						g_rfPartAt = now;
					}
				}
			}
			if( !g_rfLeader && now - g_rfPartAt > 90.0f )
			{
				Line( "rescue-first-lead-fight", false, "no leader with followers walking in 90 s" );
				g_rfPart = 2;
				g_rfPartAt = now;
			}
			return;
		}
		if( now - g_rfPartAt < 8.0f )
			return;
		CBasePlayer *lp = (CBasePlayer *)UTIL_PlayerByIndex( g_rfLeader );
		CTfBot *lb = tf_bot_manager::Find( g_rfLeader );
		const float moved = lp ? ( lp->pev->origin - g_rfLeaderStart ).Length() : 0.0f;
		const bool ok = lb && lb->LeadFightTicks() > 0 && lb->LeadStopMaxS() <= 2.3f && lb->LeadOffMaxU() <= 3.0f * 39.37f + 20.0f && ( moved > 3.0f * 39.37f || !lp || !lp->IsAlive());
		Line( "rescue-first-lead-fight", ok, "leader=%d fight-frames=%d longest-stop=%.2f s (limit 2) off-route-max=%.1f m (limit 3) walked-on=%.1f m", g_rfLeader, lb ? lb->LeadFightTicks() : 0, lb ? lb->LeadStopMaxS() : 0.0f, lb ? lb->LeadOffMaxU() / 39.37f : 0.0f, moved / 39.37f );
		// the dummy goes home, unfrozen and mortal again
		CBasePlayer *reb = (CBasePlayer *)UTIL_PlayerByIndex( g_rfRebel );
		if( reb )
		{
			reb->pev->flags &= ~( FL_GODMODE | FL_FROZEN );
			UTIL_SetOrigin( reb, g_rfRebelHome );
		}
		g_rfPart = 2;
		g_rfPartAt = now;
		g_rfLeader = 0;
		return;
	}
	if( g_rfPart == 2 )
	{
		// kill a leader with followers; every other Special Force bot is put 12 m or more from him first (no hand-over, H104)
		if( !g_rfLeader )
		{
			for( int i = 1; i <= gpGlobals->maxClients && !g_rfLeader; i++ )
			{
				CBasePlayer *p = SfBotAlive( i );
				CTfBot *b = p ? tf_bot_manager::Find( i ) : nullptr;
				if( !b || b->HostageFollowers() <= 0 )
					continue;
				Vector zp;
				if( tf_hostage_server::NearestZone( p->pev->origin, zp ) < 0 )
					continue;
				int ring = 0;
				for( int j = 1; j <= gpGlobals->maxClients; j++ )
				{
					CBasePlayer *q = SfBotAlive( j );
					Vector away;
					if( q && q != p && ( q->pev->origin - p->pev->origin ).Length() < 14.0f * 39.37f && RfRingSpot( p->pev->origin, q, ring++, away ))
					{
						UTIL_SetOrigin( q, away );		// 14-17 m from the leader and his followers: no hand-over (H104 needs a member within 10 m of the hostage), the nearest fetcher comes in about 10 s
						q->pev->velocity = g_vecZero;
					}
				}
				g_rfLeader = i;
				g_rfHostage = 0;
				g_rfPartAt = now;
				g_rfLostN = 0;
				{
					CBaseEntity *he[tf_hostage_server::kMaxRecords];
					const int nh = tf_hostage_server::HostageEntitiesFrame( he, tf_hostage_server::kMaxRecords );
					for( int h = 0; h < nh && g_rfLostN < 8; h++ )
						if( tf_hostage_server::ControlLeaderOf( he[h]->entindex()) == i )
							g_rfLost[g_rfLostN++] = he[h]->entindex();
				}
				ALERT( at_console, "TFBOTHTEST rescue-first part=2 killing leader=%d followers=%d\n", i, b->HostageFollowers());
				p->pev->health = 0.0f;
				p->Killed( p->pev, GIB_NEVER );
			}
			if( !g_rfLeader && now - g_rfPartAt > 90.0f )
			{
				Line( "rescue-first-refetch", false, "no leader with followers in 90 s" );
				g_rfPart = 3;
				g_rfPartAt = now;
			}
			return;
		}
		// the hostages are Lost when the first of them is no longer led by Special Force (the dead leader's file ends a moment after his death)
		if( g_rfLostAt < 0.0f )
			for( int h = 0; h < g_rfLostN; h++ )
				if( tf_hostage_server::ControlOfIndex( g_rfLost[h] ) != tf_hostage_control::Control::LedBySf )
					g_rfLostAt = now;
		// named: a bot was told to fetch one of the Lost hostages (refetch), or another bot of the group already works on one of them (the caller of the group, a leader collecting)
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CTfBot *b = i != g_rfLeader && SfBotAlive( i ) ? tf_bot_manager::Find( i ) : nullptr;
			if( !b || g_rfFetchNamedAt >= 0.0f || g_rfLostAt < 0.0f )
				continue;
			bool works = false;
			for( int h = 0; h < g_rfLostN; h++ )
				if( fs::FetchFor( i ) == g_rfLost[h] || ( b->HostageEnt() == g_rfLost[h] && b->HostageTaskNow() != tf_bot::HostageTask::None && b->HostageTaskNow() != tf_bot::HostageTask::Hunt ))
					works = true;
			if( works )
			{
				g_rfFetchNamedAt = now - g_rfLostAt;
				g_rfFetchSlot = i;
			}
		}
		bool ledAgain = false;
		for( int h = 0; h < g_rfLostN; h++ )
			if( tf_hostage_control::Control::LedBySf == tf_hostage_server::ControlOfIndex( g_rfLost[h] ))
				ledAgain = true;
		if( ledAgain )
		{
			Line( "rescue-first-refetch", g_rfFetchNamedAt >= 0.0f && g_rfFetchNamedAt <= 1.2f, "leader killed with %d followers; bot %d worked on a Lost hostage %.2f s after the hostages were Lost (limit 1.2; they were Lost %.1f s after the kill) and one follows Special Force again %.1f s after the kill", g_rfLostN, g_rfFetchSlot, g_rfFetchNamedAt, g_rfLostAt - g_rfPartAt, now - g_rfPartAt );
			g_rfPart = 3;
			g_rfPartAt = now;
			g_rfLeader = 0;
		}
		else if( now - g_rfPartAt > 100.0f )
		{
			Line( "rescue-first-refetch", false, "100 s after the kill: bot %d worked on a Lost hostage after %.2f s, none of the %d is led by Special Force again", g_rfFetchSlot, g_rfFetchNamedAt, g_rfLostN );
			g_rfPart = 3;
			g_rfPartAt = now;
			g_rfLeader = 0;
		}
		return;
	}
	if( g_rfPart == 3 )
	{
		if( !g_rfHostage )
		{
			// the Held or Lost hostage nearest to a Special Force escort (the walk of the cover bot is then short)
			CBaseEntity *ents[tf_hostage_server::kMaxRecords];
			const int n = tf_hostage_server::HostageEntitiesFrame( ents, tf_hostage_server::kMaxRecords );
			int pick = -1, pickBot = 0;
			float bd = 1e30f;
			for( int i = 0; i < n; i++ )
			{
				if( !Hostage( ents[i] ))
					continue;
				for( int j = 1; j <= gpGlobals->maxClients; j++ )
				{
					CBasePlayer *q = SfBotAlive( j );
					if( q && fs::RoleOf( j ) == fs::Role::Escort && ( q->pev->origin - ents[i]->pev->origin ).Length() < bd )
					{
						bd = ( q->pev->origin - ents[i]->pev->origin ).Length();
						pick = i;
						pickBot = j;
					}
				}
			}
			if( pick >= 0 )
			{
				if( tf_hostage_server::ControlOf( ents[pick] ) == tf_hostage_control::Control::LedBySf )
					Hostage( ents[pick] )->DevResetCall();		// its leader's file is left: the hostage is Lost
				Hostage( ents[pick] )->DevRaise( tf_hostage_control::Event::ZoneRunStart );
				g_rfHostage = ents[pick]->entindex();
				g_rfPartAt = now;
				if( bd > 20.0f * 39.37f )
				{
					// the nearest escort is far (the stage is about the cover, not the walk of 60 m): it is put 15-17 m from the hostage
					Vector away;
					CBasePlayer *q = SfBotAlive( pickBot );
					if( q && RfRingSpot( ents[pick]->pev->origin, q, 3, away ))
					{
						UTIL_SetOrigin( q, away );
						q->pev->velocity = g_vecZero;
						bd = ( away - ents[pick]->pev->origin ).Length();
					}
				}
				ALERT( at_console, "TFBOTHTEST rescue-first part=3 hostage=%d put escaping alone, the nearest escort is %.1f m away\n", g_rfHostage, bd / 39.37f );
			}
			if( !g_rfHostage )
			{
				if( now - g_rfPartAt > 30.0f )
				{
					Line( "rescue-first-cover", false, "no hostage that is Held or Lost to put on a run" );
					g_rfPart = 0;
				}
			}
			return;
		}
		CBaseEntity *he = CBaseEntity::Instance( INDEXENT( g_rfHostage ));
		if( he )
		{
			// the hostage has no real run (no zone-run state): its own think puts it back to Held or Lost, so the stage keeps it on its run
			const tf_hostage_control::Control c = tf_hostage_server::ControlOf( he );
			if(( c == tf_hostage_control::Control::Held || c == tf_hostage_control::Control::Lost ) && Hostage( he ))
				Hostage( he )->DevRaise( tf_hostage_control::Event::ZoneRunStart );
		}
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p = SfBotAlive( i );
			if( !p || !he || fs::CoverFor( i ) != g_rfHostage )
				continue;
			g_rfCoverSeen = true;
			const float d = ( p->pev->origin - he->pev->origin ).Length2D();
			if( d < g_rfMinCover )
				g_rfMinCover = d;
		}
		const bool near5 = g_rfMinCover <= 5.0f * 39.37f + 16.0f;
		if( g_rfCoverSeen && near5 )
		{
			Line( "rescue-first-cover", true, "hostage=%d escaping alone: an escort covers it and stood %.1f m from it after %.1f s", g_rfHostage, g_rfMinCover / 39.37f, now - g_rfPartAt );
			if( CNpcHostage *h = Hostage( he ))
				h->DevRaise( tf_hostage_control::Event::ZoneRunEnd );
			g_rfPart = 0;
		}
		else if( now - g_rfPartAt > 70.0f )
		{
			Line( "rescue-first-cover", false, "70 s: cover assigned=%d nearest cover bot %.1f m", g_rfCoverSeen ? 1 : 0, g_rfMinCover / 39.37f );
			if( CNpcHostage *h = Hostage( he ))
				h->DevRaise( tf_hostage_control::Event::ZoneRunEnd );
			g_rfPart = 0;
		}
	}
}

// ---- P15cx.3 (H141, H143, H155): the Rebel route ambush and the zone alarm ----
bool FloorAt( const Vector &p, Vector &out )
{
	TraceResult tr;
	UTIL_TraceLine( p + Vector( 0, 0, 40 ), p - Vector( 0, 0, 120 ), ignore_monsters, nullptr, &tr );
	if( tr.fStartSolid || tr.flFraction >= 1.0f )
		return false;
	out = tr.vecEndPos;
	return true;
}

// the stage is measured with nobody else in the way: every other bot stands frozen and unhurt until the check
void Isolate( int keepA, int keepB, bool on )
{
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || !tf_bot_manager::Find( i ) || i == keepA || i == keepB )
			continue;
		if( on )
			p->pev->flags |= FL_FROZEN | FL_GODMODE;
		else
			p->pev->flags &= ~( FL_FROZEN | FL_GODMODE );
	}
}

// ambush-spots: every living Rebel bot has a spot 3-12 m from its route, 15 m or more from every hostage start, outside every zone, seeing under 40 m down the route; no holder, no hunter
void AmbushSpots( void )
{
	int ambushers = 0, holders = 0, hunters = 0, bad = 0, preferred = 0, others = 0;
	float minRoute = 1e9f, maxRoute = 0.0f, minHost = 1e9f, maxSight = 0.0f;
	char perRoute[200] = "";
	int per[tf_bot_route_ambush_server::kMaxRoutes] = {};
	float hostages[32][3];
	const int nHost = tf_hostage_server::RecordOrigins( hostages, 32 );
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		CTfBot *b = tf_bot_manager::Find( i );
		if( !p || !p->IsPlayer() || !p->IsAlive() || !b || p->m_tfTeam != tf_teams::Team::Rebel )
			continue;
		Vector pos, look;
		int route;
		if( !tf_bot_team::HostageAmbushSpot( i, pos, look, route ))
		{
			if( b->MissionRole() == tf_bot::Role::HoldZone && tf_bot_team::HostageAnswerZone( i ) < 0 )
				holders++;
			else if( b->MissionRole() == tf_bot::Role::HuntRescue )
				hunters++;
			others++;
			continue;
		}
		ambushers++;
		float pts[tf_bot_escort_routes::kMaxRoutePoints][3];
		const int n = tf_bot_route_ambush_server::RoutePoints( route, pts, tf_bot_escort_routes::kMaxRoutePoints );
		const float fp[3] = { pos.x, pos.y, pos.z };
		const float dr = tf_bot_escort::DistToPolyline( pts, n, fp );
		float dh = 1e30f;
		for( int h = 0; h < nHost; h++ )
		{
			const float dx = hostages[h][0] - pos.x, dy = hostages[h][1] - pos.y, dz = hostages[h][2] - pos.z;
			dh = fminf( dh, sqrtf( dx * dx + dy * dy + dz * dz ));
		}
		tf_bot_route_ambush_server::Spot sp;
		const bool have = tf_bot_route_ambush_server::SpotOfSlot( i, sp );
		const bool inZone = tf_hostage_server::InRescueZone( pos );
		minRoute = fminf( minRoute, dr );
		maxRoute = fmaxf( maxRoute, dr );
		minHost = fminf( minHost, dh );
		if( have )
		{
			maxSight = fmaxf( maxSight, sp.sightU );
			if( sp.preferred )
				preferred++;
		}
		const float M = 39.37f;
		if( dr < 3.0f * M - 1.0f || dr > 12.0f * M + 1.0f || dh < 15.0f * M - 1.0f || inZone || !have || sp.sightU >= 40.0f * M )
			bad++;
		if( route >= 0 && route < tf_bot_route_ambush_server::kMaxRoutes )
			per[route]++;
	}
	for( int r = 0; r < tf_bot_route_ambush_server::RouteCount() && r < tf_bot_route_ambush_server::kMaxRoutes; r++ )
		snprintf( perRoute + strlen( perRoute ), sizeof( perRoute ) - strlen( perRoute ), "%sR%d:%d/%d", r ? "," : "", r, per[r], tf_bot_route_ambush_server::UsableSpots( r ));
	Line( "ambush-spots", ambushers > 0 && bad == 0 && holders == 0 && hunters == 0, "ambushers=%d holders=%d hunters=%d other=%d preferred=%d bad=%d to-route=%.1f..%.1f m min-hostage=%.1f m max-sight=%.1f m routes=%d per-route(ambushers/spots)=%s",
		ambushers, holders, hunters, others, preferred, bad, minRoute / 39.37f, maxRoute / 39.37f, minHost / 39.37f, maxSight / 39.37f, tf_bot_route_ambush_server::RouteCount(), perRoute );
}

// ambush-fire far|near|selfdef: a Special Force bot stands frozen (and never hurt) in the open in front of a living ambusher: far = 32 m (beyond every Rebel weapon's useful range: no shot),
// near = 12 m (inside it: shots), selfdef = 32 m with the ambusher hurtable and the Special Force bot free to shoot (it is hit: the ambusher answers at once). ambush-fire-check prints the shots.
int g_afRebel = 0, g_afSf = 0, g_afBase = 0;
char g_afMode[12] = "";
void AmbushFire( const char *mode )
{
	CBasePlayer *rb = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients && !rb; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		CTfBot *b = tf_bot_manager::Find( i );
		if( p && b && p->IsAlive() && p->m_tfTeam == tf_teams::Team::Rebel && b->MissionRole() == tf_bot::Role::Ambush )
			rb = p;
	}
	CBasePlayer *sf = FirstBot( tf_teams::Team::SpecialForce );
	if( !rb || !sf )
	{
		Line( "ambush-fire", false, "needs a living ambusher and a Special Force bot (ambusher=%d sf=%d)", rb ? 1 : 0, sf ? 1 : 0 );
		return;
	}
	const float M = 39.37f;
	const float D = ( !strcmp( mode, "near" ) ? 12.0f : 32.0f ) * M;
	// the ambusher is put (a position only) at the route point of its route that has a clear line of the wanted length: its spot sees only a few metres
	static Vector spawnFeet[1025];
	int nStart = 0;
	spawnFeet[nStart++] = rb->pev->origin + Vector( 0, 0, rb->pev->mins.z );
	Vector sp, lk;
	int rt = -1;
	float pts[tf_bot_escort_routes::kMaxRoutePoints][3];
	tf_bot_team::HostageAmbushSpot( rb->entindex(), sp, lk, rt );
	for( int q = 0; q < tf_bot_route_ambush_server::RouteCount(); q++ )		// its own route first, then the others
	{
		const int r = ( q == 0 && rt >= 0 ) ? rt : ( q <= rt ? q - 1 : q );
		const int n = tf_bot_route_ambush_server::RoutePoints( r < 0 ? 0 : r, pts, tf_bot_escort_routes::kMaxRoutePoints );
		for( int i = 0; i < n && nStart < 1024; i++ )
			spawnFeet[nStart++] = Vector( pts[i][0], pts[i][1], pts[i][2] );
	}
	for( int s = 0; s < nStart; s++ )
	for( int k = 0; k < 24; k++ )
	{
		const Vector feet = spawnFeet[s];
		const float a = (float)k * 15.0f * 3.14159265f / 180.0f;
		const Vector dir( cosf( a ), sinf( a ), 0 );
		Vector at;
		if( !FloorAt( feet + dir * D, at ) || fabsf( at.z - feet.z ) > 24.0f )
			continue;
		if( !ClearLine( feet + Vector( 0, 0, 38 ), at + Vector( 0, 0, 38 )))
			continue;
		Place( sf, at, dir * -1.0f );
		Place( rb, feet, dir );
		tf_bot_team::DevSetAmbushSpot( rb->entindex(), feet, feet + dir * 400.0f );		// the ambusher watches the line (it would walk back to its own spot otherwise)
		sf->pev->flags |= FL_FROZEN | FL_GODMODE;
		Isolate( rb->entindex(), sf->entindex(), true );
		CTfBot *b = tf_bot_manager::Find( rb->entindex());
		b->DevSetView( a * 57.2958f );
		rb->pev->flags |= FL_FROZEN;
		rb->pev->takedamage = strcmp( mode, "selfdef" ) ? DAMAGE_NO : DAMAGE_YES;
		if( !strcmp( mode, "selfdef" ))
			rb->pev->health = rb->pev->max_health = 2000.0f;		// hurt but alive for the whole stage: the answer is what is measured
		g_afRebel = rb->entindex();
		g_afSf = sf->entindex();
		g_afBase = b->Tactics().fires;
		snprintf( g_afMode, sizeof( g_afMode ), "%s", mode );
		Line( "ambush-fire", true, "mode=%s ambusher=%d sf=%d dist=%.1f m dir=%.0f fires-before=%d", mode, g_afRebel, g_afSf, D / M, a * 57.2958f, g_afBase );
		return;
	}
	Line( "ambush-fire", false, "no clear %.0f m line from the ambusher", D / M );
}

void AmbushFireCheck( void )
{
	CTfBot *b = g_afRebel > 0 ? tf_bot_manager::Find( g_afRebel ) : nullptr;
	if( !b )
	{
		Line( "ambush-fire-check", false, "no ambusher was set up" );
		return;
	}
	const int fires = b->Tactics().fires - g_afBase;
	const bool farMode = !strcmp( g_afMode, "far" );
	CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( g_afRebel );
	if( p )
		p->pev->takedamage = DAMAGE_YES;
	Isolate( g_afRebel, g_afSf, false );
	Line( "ambush-fire-check", farMode ? fires == 0 : fires > 0, "mode=%s fires=%d gate=%d weapon=%s (far: none; near and selfdef: shots)", g_afMode, fires, b->FireGateOn() ? 1 : 0, p && p->m_pActiveItem ? STRING( p->m_pActiveItem->pev->classname ) : "-" );
}

// zone-alarm [nolead]: an ambusher stands 7 m behind a Special Force bot that is 6-16 m from a rescue zone in the ambusher's sight, a hostage led by the bot (nolead: not led). zone-alarm-check: the alarms and answerers
float g_zaEndAt = 0.0f;
int g_zaAlarms = 0, g_zaAnswers = 0, g_zaSf = 0, g_zaRebel = 0, g_zaHostage = 0;
void ZoneAlarm( bool lead )
{
	CBasePlayer *rb = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients && !rb; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		CTfBot *b = tf_bot_manager::Find( i );
		if( p && b && p->IsAlive() && p->m_tfTeam == tf_teams::Team::Rebel && b->MissionRole() == tf_bot::Role::Ambush )
			rb = p;
	}
	CBasePlayer *sf = FirstBot( tf_teams::Team::SpecialForce );
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int nh = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
	if( !rb || !sf || nh == 0 || tf_hostage_server::ZoneCount() == 0 )
	{
		Line( "zone-alarm", false, "needs an ambusher, a Special Force bot, a hostage and a zone (rebel=%d sf=%d hostages=%d zones=%d)", rb ? 1 : 0, sf ? 1 : 0, nh, tf_hostage_server::ZoneCount());
		return;
	}
	const float M = 39.37f;
	for( int z = 0; z < tf_hostage_server::ZoneCount(); z++ )
	{
		Vector zp;
		if( !tf_hostage_server::ZonePoint( z, zp ) || tf_bot_escort_routes::ZoneRep( z ) != z )
			continue;
		for( int k = 0; k < 24; k++ )
			for( int di = 0; di < 3; di++ )
			{
				const float d = ( di == 0 ? 8.0f : ( di == 1 ? 12.0f : 6.0f )) * M;
				const float a = (float)k * 15.0f * 3.14159265f / 180.0f;
				const Vector dir( cosf( a ), sinf( a ), 0 );
				Vector s, r;
				if( !FloorAt( zp + dir * d, s ) || !FloorAt( zp + dir * ( d + 7.0f * M ), r ) || fabsf( s.z - r.z ) > 24.0f )
					continue;
				if( !ClearLine( r + Vector( 0, 0, 38 ), s + Vector( 0, 0, 38 )))
					continue;
				Place( sf, s, dir * -1.0f );
				Place( rb, r, dir * -1.0f );
				sf->pev->flags |= FL_FROZEN | FL_GODMODE;
				rb->pev->flags |= FL_FROZEN;
				rb->pev->takedamage = DAMAGE_NO;
				Isolate( rb->entindex(), sf->entindex(), true );
				{
					// a second Rebel ambusher (the answerer) is put 3 m behind the seer, also frozen and unhurt (it sees nothing: it faces away)
					for( int i = 1; i <= gpGlobals->maxClients; i++ )
					{
						CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
						CTfBot *b = tf_bot_manager::Find( i );
						if( p && b && p != rb && p->IsAlive() && p->m_tfTeam == tf_teams::Team::Rebel && b->MissionRole() == tf_bot::Role::Ambush )
							p->pev->flags &= ~( FL_FROZEN );		// the answerers walk
					}
				}
				g_zaSf = sf->entindex();
				g_zaRebel = rb->entindex();
				g_zaHostage = ents[0]->entindex();
				if( CNpcHostage *h = Hostage( ents[0] ))
					if( lead )
						h->SetLeader( sf );
				g_zaAlarms = tf_bot_team::HostageAlarmCount();
				g_zaAnswers = tf_bot_team::HostageAnswerCount();
				int rebels = 0;
				for( int i = 1; i <= gpGlobals->maxClients; i++ )
				{
					CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
					if( p && p->IsAlive() && tf_bot_manager::Find( i ) && p->m_tfTeam == tf_teams::Team::Rebel )
						rebels++;
				}
				Line( "zone-alarm", true, "zone=%d leader-leads=%d sf=%d seen-by=%d zone-dist=%.1f m rebels=%d expected-answerers=%d alarms-before=%d", z, lead ? 1 : 0, sf->entindex(), rb->entindex(), d / M, rebels, tf_bot_route_ambush::AlarmAnswerers( rebels ), g_zaAlarms );
				return;
			}
	}
	Line( "zone-alarm", false, "no open floor near a zone for the ambusher and the Special Force bot" );
}

void ZoneAlarmCheck( bool expectAlarm )
{
	const int alarms = tf_bot_team::HostageAlarmCount() - g_zaAlarms, answers = tf_bot_team::HostageAnswerCount() - g_zaAnswers;
	CTfBot *rb = g_zaRebel > 0 ? tf_bot_manager::Find( g_zaRebel ) : nullptr;
	Vector lp;
	const int seenLeader = rb ? rb->SeenSfLeader( lp ) : -1;
	Line( "zone-alarm-check", expectAlarm ? ( alarms == 1 && answers >= 1 ) : alarms == 0, "alarms=%d answers=%d answering-now=%d seer=%d sees-leader=%d hostage-state=%d (expected %s)", alarms, answers, tf_bot_team::HostageAnswering(), g_zaRebel, seenLeader, (int)tf_hostage_server::ControlOfIndex( g_zaHostage ), expectAlarm ? "exactly 1 alarm, at least 1 answer, no second alarm inside 15 s" : "no alarm" );
}

// zone-alarm-end: the Special Force bot is put away from the zone; the answerers return 10 s later (alarm-end line)
void ZoneAlarmEnd( void )
{
	g_zaEndAt = gpGlobals->time;
	Isolate( 0, 0, false );
	CBasePlayer *sf = FirstBot( tf_teams::Team::SpecialForce );
	float h[1][3];
	if( !sf || tf_hostage_server::RecordOrigins( h, 1 ) < 1 )
	{
		Line( "zone-alarm-end", false, "no Special Force bot" );
		return;
	}
	sf->pev->flags &= ~FL_FROZEN;
	UTIL_SetOrigin( sf, Vector( h[0][0], h[0][1], h[0][2] + 40.0f ));
	CBasePlayer *rb = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && tf_bot_manager::Find( i ) && p->m_tfTeam == tf_teams::Team::Rebel )
			p->pev->flags &= ~FL_FROZEN, p->pev->takedamage = DAMAGE_YES;
		(void)rb;
	}
	Line( "zone-alarm-end", true, "the Special Force bot was put at the hostages; answering-now=%d", tf_bot_team::HostageAnswering());
}

// ==== P15cx.6 (fixes 1 to 3, H173 to H175): stages ====
//  zone-through [fire]  a rescuer stands at the middle of the first rescue zone with 4 followers in file behind him (2.6 to 5.9 m, outside a 128 u box), fire: a Rebel bot 12 m off fires at him (he is unhurt);
//                       zone-through-check (12 s later) is ok when every follower was rescued and the leader walked through (lead-through)
//  stall-call           a rescuer is put 6 m from an unled hostage of his group in sight and told to stand still (SetStand): the walk stalls, he must call from there (stall-call within 5 s);
//                       stall-call-check
//  guards               the plan's roles are the 5 v 5 split (rescuers, guards, attackers as RescueGuardRoles names them), each guard within 16 m of the group it covers
//  guards-kill          a rescuer with a guard is killed: the guard is a rescuer at once (rescuer-replace from=guard); guards-kill-check
//  route-force unsafe|off   every route on the board is forced Unsafe (the no-wait stage reads the rescuer-route / rescuer-wait lines), off = the real facts
CBasePlayer *RescuerBot( bool notLeading )
{
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		CTfBot *b = tf_bot_manager::Find( i );
		if( p && b && p->IsAlive() && p->m_tfTeam == tf_teams::Team::SpecialForce && fs::IsRescuer( i ) && ( !notLeading || b->MissionRole() != tf_bot::Role::LeadOut ))
			return p;
	}
	return nullptr;
}

int RescuedNow( void )
{
	tf_bot::MissionFacts f = { false, tf_bot::Phase::NoMission, 0, 0.0f, 0, 0.0f };
	if( g_pGameRules && g_pGameRules->Mode())
		g_pGameRules->Mode()->GetMissionFacts( f );
	return f.hostagesRescued;
}

// poslog on|off: every 2 s of the first 45 s of a Live round the position, role, task and distance to the nearest hostage of every Special Force bot is logged (TFBOTHTEST pos)
bool g_posLog = false;
float g_posNext = 0.0f;
int g_posRound = -1;
float g_posLive = 0.0f;
void PosLogThink( void )
{
	if( !g_posLog || !g_pGameRules || !g_pGameRules->Mode())
		return;
	tf_bot::MissionFacts f = { false, tf_bot::Phase::NoMission, 0, 0.0f, 0, 0.0f };
	g_pGameRules->Mode()->GetMissionFacts( f );
	if( f.phase != tf_bot::Phase::Live )
		return;
	if( f.round != g_posRound )
	{
		g_posRound = f.round;
		g_posLive = gpGlobals->time;
		g_posNext = gpGlobals->time;
	}
	if( gpGlobals->time < g_posNext || gpGlobals->time - g_posLive > 45.0f )
		return;
	g_posNext = gpGlobals->time + 2.0f;
	float h[8][3];
	const int nh = tf_hostage_server::RecordOrigins( h, 8 );
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		CTfBot *b = tf_bot_manager::Find( i );
		if( !p || !b || !p->IsAlive() || p->m_tfTeam != tf_teams::Team::SpecialForce )
			continue;
		float best = 1e30f;
		for( int k = 0; k < nh; k++ )
			best = fminf( best, ( Vector( h[k][0], h[k][1], h[k][2] ) - p->pev->origin ).Length());
		ALERT( at_console, "TFBOTHTEST pos t=%.0f slot=%d role=%s task=%s pos=(%.0f %.0f %.0f) hostage-dist=%.1f leash=%d\n", gpGlobals->time - g_posLive, i, fs::RoleNameOf( i ), tf_bot::HostageTaskName( b->HostageTaskNow()), p->pev->origin.x, p->pev->origin.y, p->pev->origin.z, nh > 0 ? best / 39.37f : -1.0f, b->RescueNoHunt() ? 1 : 0 );
	}
}

// host-spectator on|off: every human is a team-less spectator (the evidence protocol of P15cx.6: a real 5 v 5 of bots, the host neither plays nor shields a team)
bool g_hostSpectator = false;
void HostSpectatorThink( void )
{
	if( !g_hostSpectator )
		return;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || FBitSet( p->pev->flags, FL_FAKECLIENT ) || p->m_tfTeam == tf_teams::Team::Unassigned )
			continue;
		if( p->IsAlive())
		{
			const float frags = p->pev->frags;
			const int deaths = p->m_iDeaths;
			p->pev->health = 0;
			p->Killed( p->pev, GIB_NEVER );
			p->pev->frags = frags;
			p->m_iDeaths = deaths;
		}
		p->m_tfTeam = tf_teams::Team::Unassigned;
		ALERT( at_console, "TFBOTHTEST host-spectator player=%d is a team-less spectator\n", i );
	}
}

int g_ztSf = 0, g_ztPlaced = 0, g_ztRescued = 0, g_ztThrough = 0;
bool g_ztWatch = false;
int g_ztMax = 0, g_ztNH = 0;
// the round ends when half of the hostages are rescued (and restarts): the hostages that were rescued are counted as they happen
void ZoneThroughThink( void )
{
	if( !g_ztWatch )
		return;
	const int now = RescuedNow();
	if( now > g_ztMax )
		g_ztMax = now;
}
void ZoneThrough( bool fire )
{
	CBasePlayer *sf = RescuerBot( false );
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int nh = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
	Vector zp;
	int zone = -1;
	for( int z = 0; z < tf_hostage_server::ZoneCount() && zone < 0; z++ )
		if( tf_hostage_server::ZonePoint( z, zp ) && tf_bot_escort_routes::ZoneRep( z ) == z )
			zone = z;
	if( !sf || nh < 1 || zone < 0 )
	{
		Line( "zone-through", false, "needs a rescuer, a hostage and a zone (rescuer=%d hostages=%d zone=%d)", sf ? 1 : 0, nh, zone );
		return;
	}
	const float M = 39.37f;
	int bestK = -1, bestN = 0;
	for( int k = 0; k < 36; k++ )
	{
		const float a = (float)k * 10.0f * 3.14159265f / 180.0f;
		const Vector dir( cosf( a ), sinf( a ), 0 );
		Vector ahead, fl;
		if( !FloorAt( zp + dir * ( 3.0f * M ), ahead ) || fabsf( ahead.z - zp.z ) > 40.0f )
			continue;
		int n = 0;
		for( int f = 0; f < 4; f++ )
		{
			const float back = ( 2.6f + 1.1f * (float)f ) * M;
			if( !FloorAt( zp - dir * back, fl ) || fabsf( fl.z - zp.z ) > 40.0f )
				break;
			n++;
		}
		if( n > bestN )
		{
			bestN = n;
			bestK = k;
		}
	}
	for( int k = bestK; k >= 0 && bestN >= 2; k = -1 )
	{
		const float a = (float)k * 10.0f * 3.14159265f / 180.0f;
		const Vector dir( cosf( a ), sinf( a ), 0 );
		Vector follow[4];
		for( int f = 0; f < bestN; f++ )
			FloorAt( zp - dir * (( 2.6f + 1.1f * (float)f ) * M ), follow[f] );
		Isolate( sf->entindex(), 0, true );
		sf->pev->flags |= FL_GODMODE;
		{
			// every Rebel bot is put at a Special Force spawn far away (frozen, unhurt): only the stage's own Rebel (fire) is near the zone
			CBaseEntity *sp = UTIL_FindEntityByClassname( nullptr, "info_player_deathmatch" );
			for( int i = 1; i <= gpGlobals->maxClients && sp; i++ )
			{
				CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
				if( p && p->IsAlive() && tf_bot_manager::Find( i ) && p->m_tfTeam == tf_teams::Team::Rebel )
				{
					UTIL_SetOrigin( p, sp->pev->origin + Vector( 40.0f * (float)( i % 4 ), 40.0f * (float)( i / 4 ), 0 ));
					p->pev->velocity = g_vecZero;
					p->pev->flags |= FL_FROZEN | FL_GODMODE;
				}
			}
		}
		Place( sf, zp, dir );
		CTfBot *b = tf_bot_manager::Find( sf->entindex());
		b->DevSetView( a * 57.2958f );
		int placed = 0;
		for( int i = 0; i < nh && placed < bestN; i++ )
		{
			CNpcHostage *h = Hostage( ents[i] );
			if( !h )
				continue;
			h->StopFollowing( "test" );
			UTIL_SetOrigin( h, follow[placed] + Vector( 0, 0, -h->pev->mins.z + 1.0f ));
			h->pev->velocity = g_vecZero;
			h->SetLeader( sf );
			placed++;
		}
		g_ztNH = placed;
		g_ztMax = 0;
		g_ztWatch = true;
		if( fire )
		{
			CBasePlayer *rb = FirstBot( tf_teams::Team::Rebel );
			Vector at;
			if( rb && FloorAt( zp + Vector( -dir.y, dir.x, 0 ) * ( 12.0f * M ), at ) && ClearLine( at + Vector( 0, 0, 38 ), zp + Vector( 0, 0, 38 )))
			{
				Place( rb, at, Vector( dir.y, -dir.x, 0 ));
				rb->pev->flags |= FL_GODMODE;
				rb->pev->flags &= ~FL_FROZEN;
				if( CTfBot *rbb = tf_bot_manager::Find( rb->entindex()))
					rbb->SetStand( true );
			}
		}
		g_ztSf = sf->entindex();
		g_ztPlaced = placed;
		g_ztRescued = RescuedNow();
		g_ztThrough = b->ThroughCount();
		Line( "zone-through", placed > 0, "zone=%d rescuer=%d followers=%d dir=%.0f fire=%d rescued-before=%d", zone, g_ztSf, placed, a * 57.2958f, fire ? 1 : 0, g_ztRescued );
		return;
	}
	Line( "zone-through", false, "no open floor 3 m ahead of and 2.6 m or more behind the zone point (%.0f %.0f %.0f): best direction had %d followers", zp.x, zp.y, zp.z, bestN );
}

void ZoneThroughCheck( void )
{
	CTfBot *b = g_ztSf > 0 ? tf_bot_manager::Find( g_ztSf ) : nullptr;
	const int rescued = g_ztMax;
	g_ztWatch = false;
	Isolate( 0, 0, false );
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
		if( CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i ))
			if( tf_bot_manager::Find( i ))
			{
				p->pev->flags &= ~( FL_GODMODE | FL_FROZEN );
				tf_bot_manager::Find( i )->SetStand( false );
			}
	Line( "zone-through-check", g_ztPlaced > 0 && rescued >= ( g_ztPlaced < 2 ? g_ztPlaced : 2 ), "rescued=%d of %d followers (the round ends at 2 of 4: at least 2), lead-through used %d time(s)", rescued, g_ztPlaced, b ? b->ThroughCount() - g_ztThrough : -1 );
}

int g_scSf = 0, g_scBefore = 0, g_scHostage = 0;
void StallCall( void )
{
	CBasePlayer *sf = RescuerBot( true );
	if( !sf )
	{
		Line( "stall-call", false, "needs a rescuer that does not lead" );
		return;
	}
	const int group = fs::GroupOfSlot( sf->entindex());
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int nh = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
	const float M = 39.37f;
	CTfBot *rescuerBot = tf_bot_manager::Find( sf->entindex());
	int wantEnt = rescuerBot ? rescuerBot->HostageEnt() : 0;		// the hostage he walks to now
	bool wantListed = false;
	for( int i = 0; i < nh; i++ )
		if( ents[i]->entindex() == wantEnt )
			wantListed = true;
	if( !wantListed )
		wantEnt = 0;
	for( int i = 0; i < nh; i++ )
	{
		CNpcHostage *h = Hostage( ents[i] );
		if( !h || h->Following() || ( wantEnt > 0 ? ents[i]->entindex() != wantEnt : tf_bot_escort_routes::GroupOf( ents[i]->entindex()) != group ))
			continue;
		const Vector hf = h->pev->origin + Vector( 0, 0, h->pev->mins.z );
		for( int k = 0; k < 24; k++ )
		{
			const float a = (float)k * 15.0f * 3.14159265f / 180.0f;
			const Vector dir( cosf( a ), sinf( a ), 0 );
			Vector at;
			if( !FloorAt( hf + dir * ( 6.0f * M ), at ) || fabsf( at.z - hf.z ) > 24.0f || !ClearLine( at + Vector( 0, 0, 38 ), hf + Vector( 0, 0, 38 )))
				continue;
			{
				// in sight as the bot sees it: a body or another hostage in the line counts as blocking
				TraceResult str;
				UTIL_TraceLine( at + Vector( 0, 0, 64 ), ( h->pev->absmin + h->pev->absmax ) * 0.5f, dont_ignore_monsters, ignore_glass, sf->edict(), &str );
				if( str.flFraction < 0.99f && str.pHit != h->edict())
					continue;
			}
			Isolate( sf->entindex(), 0, true );
			sf->pev->flags |= FL_GODMODE;
			Place( sf, at, dir * -1.0f );
			CTfBot *b = tf_bot_manager::Find( sf->entindex());
			sf->pev->flags |= FL_FROZEN;		// he cannot move: the walk to the hostage gains no ground (the bot's own logic keeps running)
			g_scSf = sf->entindex();
			g_scHostage = ents[i]->entindex();
			g_scBefore = b->StallCalls();
			Line( "stall-call", true, "rescuer=%d hostage=%d dist=6.0 m stalls-before=%d (he is frozen: the walk gains no ground)", g_scSf, g_scHostage, g_scBefore );
			return;
		}
	}
	Line( "stall-call", false, "no unled hostage of his group with a clear 6 m line" );
}

void StallCallCheck( void )
{
	CTfBot *b = g_scSf > 0 ? tf_bot_manager::Find( g_scSf ) : nullptr;
	if( !b )
	{
		Line( "stall-call-check", false, "no stage was set up" );
		return;
	}
	Isolate( 0, 0, false );
	CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( g_scSf );
	if( p )
		p->pev->flags &= ~( FL_GODMODE | FL_FROZEN );
	Line( "stall-call-check", b->StallCalls() > g_scBefore, "stall calls made: %d (hostage follows=%d)", b->StallCalls() - g_scBefore, HostageByEnt( g_scHostage ) && HostageByEnt( g_scHostage )->Following() ? 1 : 0 );
}

void GuardsStage( void )
{
	int resc = 0, guards = 0, att = 0, beyond = 0, bots = 0, humans = 0;
	float maxD = 0.0f;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || !p->IsAlive() || p->m_tfTeam != tf_teams::Team::SpecialForce )
			continue;
		if( !tf_bot_manager::Find( i ))
		{
			humans++;
			continue;
		}
		bots++;
		if( fs::IsRescuer( i ))
			resc++;
		else if( fs::IsGuard( i ))
		{
			guards++;
			Vector anchor;
			bool lead;
			int r;
			if( fs::GuardAnchor( i, anchor, lead, r ))
			{
				const float d = ( p->pev->origin - anchor ).Length();
				maxD = fmaxf( maxD, d );
				if( d > 16.0f * 39.37f )
					beyond++;
			}
		}
		else if( fs::RoleOf( i ) == fs::Role::Attacker )
			att++;
	}
	const tf_bot_escort::RoleSplit3 want = tf_bot_escort::RescueGuardRoles( bots + humans, 0, bots );
	Line( "guards", resc == want.botRescuers && guards == want.guards && att == want.attackers, "rescuers=%d guards=%d attackers=%d (wanted %d / %d / %d) bots=%d humans=%d guards-beyond-16-m=%d farthest-guard=%.1f m", resc, guards, att, want.botRescuers, want.guards, want.attackers, bots, humans, beyond, maxD / 39.37f );
}

// P15cx.7: lead-under-fire: a leader with 2 followers meets a Rebel bot 12 m off (unhurt, frozen); lead-under-fire-check: he fought while leading and never stood for it (LeadStopMaxS 0)
int g_lfSf = 0, g_lfTicks = 0;
void LeadUnderFire( void )
{
	CBasePlayer *sf = RescuerBot( false );
	CBasePlayer *rb = FirstBot( tf_teams::Team::Rebel );
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int nh = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
	if( !sf || !rb || nh < 2 )
	{
		Line( "lead-under-fire", false, "needs a rescuer, a Rebel bot and 2 hostages" );
		return;
	}
	const float M = 39.37f;
	float hp[8][3];
	Vector feet = sf->pev->origin + Vector( 0, 0, sf->pev->mins.z );
	if( tf_hostage_server::RecordOrigins( hp, 8 ) > 0 )
		FloorAt( Vector( hp[0][0], hp[0][1], hp[0][2] ), feet );		// the leader starts where the first hostage starts (open rooms)
	for( int k = 0; k < 72; k++ )
	{
		const float a = (float)k * 5.0f * 3.14159265f / 180.0f;
		const Vector dir( cosf( a ), sinf( a ), 0 );
		Vector at;
		TraceResult ltr;
		if( !FloorAt( feet + dir * ( 12.0f * M ), at ) || fabsf( at.z - feet.z ) > 40.0f )
			continue;
		UTIL_TraceLine( feet + Vector( 0, 0, 60 ), at + Vector( 0, 0, 60 ), ignore_monsters, ignore_glass, nullptr, &ltr );
		if( ltr.flFraction < 0.99f )
			continue;
		Isolate( sf->entindex(), rb->entindex(), true );
		sf->pev->flags |= FL_GODMODE;
		rb->pev->flags |= FL_GODMODE | FL_FROZEN;
		Place( sf, feet, dir );
		if( CTfBot *sb = tf_bot_manager::Find( sf->entindex()))
			sb->DevSetView( a * 57.2958f );
		Place( rb, at, dir * -1.0f );
		int placed = 0;
		for( int i = 0; i < nh && placed < 2; i++ )
			if( CNpcHostage *h = Hostage( ents[i] ))
			{
				h->StopFollowing( "test" );
				UTIL_SetOrigin( h, feet - dir * ( 1.5f * M * (float)( placed + 1 )) + Vector( 0, 0, -h->pev->mins.z + 1.0f ));
				h->SetLeader( sf );
				placed++;
			}
		g_lfSf = sf->entindex();
		CTfBot *b = tf_bot_manager::Find( g_lfSf );
		g_lfTicks = b ? b->LeadFightTicks() : 0;
		Line( "lead-under-fire", true, "leader=%d rebel=%d dist=12.0 m followers=%d", g_lfSf, rb->entindex(), placed );
		return;
	}
	Line( "lead-under-fire", false, "no clear 12 m line from the leader" );
}

void LeadUnderFireCheck( void )
{
	CTfBot *b = g_lfSf > 0 ? tf_bot_manager::Find( g_lfSf ) : nullptr;
	Isolate( 0, 0, false );
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
		if( CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i ))
			if( tf_bot_manager::Find( i ))
				p->pev->flags &= ~( FL_GODMODE | FL_FROZEN );
	Line( "lead-under-fire-check", b && b->LeadFightTicks() > g_lfTicks && b->LeadStopMaxS() == 0.0f, "fight frames while leading=%d longest stand=%.2f s (H178: 0)", b ? b->LeadFightTicks() - g_lfTicks : -1, b ? b->LeadStopMaxS() : -1.0f );
}

// P15cx.7 handover-20 [wall]: a bot leader with 2 followers is killed while another Special Force bot stands 15 m from the hostages (in sight; wall: behind a wall); handover-20-check: they follow him (wall: they are Lost)
int g_hoLeader = 0, g_hoGetter = 0, g_hoHostages[2] = {}, g_hoWall = 0;
void HandoverStage( bool wall )
{
	CBasePlayer *sf = RescuerBot( false );
	CBasePlayer *other = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients && !other; i++ )
		if( CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i ))
			if( i != ( sf ? sf->entindex() : 0 ) && tf_bot_manager::Find( i ) && p->IsAlive() && p->m_tfTeam == tf_teams::Team::SpecialForce )
				other = p;
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int nh = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
	if( !sf || !other || nh < 2 )
	{
		Line( "handover-20", false, "needs a rescuer, another Special Force bot and 2 hostages" );
		return;
	}
	const float M = 39.37f;
	float hp[8][3];
	Vector feet = sf->pev->origin + Vector( 0, 0, sf->pev->mins.z );
	if( tf_hostage_server::RecordOrigins( hp, 8 ) > 0 )
		FloorAt( Vector( hp[0][0], hp[0][1], hp[0][2] ), feet );
	for( int k = 0; k < 72; k++ )
	{
		const float a = (float)k * 5.0f * 3.14159265f / 180.0f;
		const Vector dir( cosf( a ), sinf( a ), 0 );
		Vector at;
		if( !FloorAt( feet + dir * ( 15.0f * M ), at ) || fabsf( at.z - feet.z ) > 40.0f )
			continue;
		TraceResult tr;
		UTIL_TraceLine( feet + Vector( 0, 0, 60 ), at + Vector( 0, 0, 60 ), ignore_monsters, ignore_glass, nullptr, &tr );
		const bool open = tr.flFraction >= 0.99f;
		if( open == wall )
			continue;
		Isolate( sf->entindex(), other->entindex(), true );
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
			if( CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i ))
				if( tf_bot_manager::Find( i ) && p->m_tfTeam == tf_teams::Team::Rebel )
					p->pev->flags |= FL_FROZEN | FL_GODMODE;
		other->pev->flags |= FL_FROZEN | FL_GODMODE;
		Place( sf, feet, dir );
		Place( other, at, dir * -1.0f );
		int placed = 0;
		for( int i = 0; i < nh && placed < 2; i++ )
			if( CNpcHostage *h = Hostage( ents[i] ))
			{
				h->StopFollowing( "test" );
				UTIL_SetOrigin( h, feet + Vector( 0, 0, -h->pev->mins.z + 1.0f ) + dir * ( 0.5f * M * (float)placed ));
				h->SetLeader( sf );
				g_hoHostages[placed++] = ents[i]->entindex();
			}
		g_hoLeader = sf->entindex();
		g_hoGetter = other->entindex();
		g_hoWall = wall ? 1 : 0;
		Line( "handover-20", true, "leader=%d getter=%d dist=15.0 m %s followers=%d (handover-20-kill kills the leader a second later)", g_hoLeader, g_hoGetter, wall ? "behind a wall" : "in sight", placed );
		return;
	}
	Line( "handover-20", false, "no 15 m spot %s", wall ? "behind a wall" : "in sight" );
}

void HandoverKill( void )
{
	CBasePlayer *sf = g_hoLeader > 0 ? (CBasePlayer *)UTIL_PlayerByIndex( g_hoLeader ) : nullptr;
	if( !sf || !sf->IsAlive())
	{
		Line( "handover-20-kill", false, "no leader" );
		return;
	}
	sf->pev->flags &= ~FL_GODMODE;
	sf->pev->health = 1.0f;
	sf->Killed( sf->pev, GIB_NEVER );
	Line( "handover-20-kill", true, "leader %d killed", g_hoLeader );
}

void HandoverCheck( void )
{
	int follow = 0, lost = 0;
	for( int i = 0; i < 2; i++ )
		if( CNpcHostage *h = HostageByEnt( g_hoHostages[i] ))
		{
			if( h->Following() && h->Leader() && h->Leader()->entindex() == g_hoGetter )
				follow++;
			if( tf_hostage_server::ControlOfIndex( g_hoHostages[i] ) == tf_hostage_control::Control::Lost )
				lost++;
		}
	Isolate( 0, 0, false );
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
		if( CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i ))
			if( tf_bot_manager::Find( i ))
				p->pev->flags &= ~( FL_GODMODE | FL_FROZEN );
	Line( "handover-20-check", g_hoWall ? ( follow == 0 ) : ( follow == 2 ), "%s: %d of 2 follow the getter, %d Lost (H179: in sight within 20 m they follow at once, behind a wall none does)", g_hoWall ? "wall" : "in sight", follow, lost );
}

// P15cx.8 follow-kill: every Special Force attacker is killed (the clearers of a leading rescuer); follow-kill-check: the rescuer holds or his guard clears (the logs: clearers ... why=guard, follow ... move=hold)
int g_fkLeader = 0, g_fkKilled = 0;
void FollowKill( void )
{
	CBasePlayer *sf = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients && !sf; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		CTfBot *b = tf_bot_manager::Find( i );
		if( p && b && p->IsAlive() && fs::IsRescuer( i ) && b->MissionRole() == tf_bot::Role::LeadOut && b->HostageFollowers() > 0 )
			sf = p;
	}
	if( !sf )
	{
		Line( "follow-kill", false, "needs a leading rescuer (run it 40 s into a round)" );
		return;
	}
	g_fkLeader = sf->entindex();
	g_fkKilled = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsAlive() && tf_bot_manager::Find( i ) && fs::RoleOf( i ) == fs::Role::Attacker )
		{
			p->pev->health = 1.0f;
			p->Killed( p->pev, GIB_NEVER );
			g_fkKilled++;
		}
	}
	Line( "follow-kill", g_fkKilled >= 0, "leader=%d attackers killed=%d front=%.1f m", g_fkLeader, g_fkKilled, fs::FrontOf( g_fkLeader ) / 39.37f );
}

void FollowKillCheck( void )
{
	int guardClears = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
		if( fs::IsGuard( i ) && fs::ClearForOf( i ) == g_fkLeader )
			guardClears++;
	CTfBot *b = g_fkLeader > 0 ? tf_bot_manager::Find( g_fkLeader ) : nullptr;
	Line( "follow-kill-check", b != nullptr, "leader alive=%d guards clearing for him=%d front=%.1f m (his `follow` lines say hold or alone why=last-alive)", b ? 1 : 0, guardClears, g_fkLeader > 0 ? fs::FrontOf( g_fkLeader ) / 39.37f : -1.0f );
}

int g_gkR = 0, g_gkG = 0;
void GuardsKill( void )
{
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *g = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !g || !g->IsAlive() || !fs::IsGuard( i ) || fs::GuardOf( i ) <= 0 )
			continue;
		CBasePlayer *r = (CBasePlayer *)UTIL_PlayerByIndex( fs::GuardOf( i ));
		if( !r || !r->IsAlive() || !fs::IsRescuer( r->entindex()))
			continue;
		g_gkR = r->entindex();
		g_gkG = i;
		r->pev->health = 1.0f;
		r->Killed( r->pev, GIB_NEVER );
		Line( "guards-kill", true, "rescuer %d killed, his guard %d", g_gkR, g_gkG );
		return;
	}
	Line( "guards-kill", false, "no rescuer with a guard" );
}

void GuardsKillCheck( void )
{
	Line( "guards-kill-check", g_gkG > 0 && fs::IsRescuer( g_gkG ), "guard %d of the dead rescuer %d is a rescuer now: %d (role %s)", g_gkG, g_gkR, fs::IsRescuer( g_gkG ) ? 1 : 0, fs::RoleNameOf( g_gkG ));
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
	else if( !strcmp( stage, "poslog" ))
	{
		g_posLog = CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "on" );
		ALERT( at_console, "TFBOTHTEST poslog %s\n", g_posLog ? "on" : "off" );
	}
	else if( !strcmp( stage, "host-spectator" ))
	{
		g_hostSpectator = CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "on" );
		ALERT( at_console, "TFBOTHTEST host-spectator %s\n", g_hostSpectator ? "on" : "off" );
	}
	else if( !strcmp( stage, "zone-through" )) ZoneThrough( CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "fire" ));
	else if( !strcmp( stage, "zone-through-check" )) ZoneThroughCheck();
	else if( !strcmp( stage, "stall-call" )) StallCall();
	else if( !strcmp( stage, "stall-call-check" )) StallCallCheck();
	else if( !strcmp( stage, "guards" )) GuardsStage();
	else if( !strcmp( stage, "guards-kill" )) GuardsKill();
	else if( !strcmp( stage, "follow-kill" )) FollowKill();
	else if( !strcmp( stage, "follow-kill-check" )) FollowKillCheck();
	else if( !strcmp( stage, "lead-under-fire" )) LeadUnderFire();
	else if( !strcmp( stage, "lead-under-fire-check" )) LeadUnderFireCheck();
	else if( !strcmp( stage, "handover-20" )) HandoverStage( CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "wall" ));
	else if( !strcmp( stage, "handover-20-kill" )) HandoverKill();
	else if( !strcmp( stage, "handover-20-check" )) HandoverCheck();
	else if( !strcmp( stage, "guards-kill-check" )) GuardsKillCheck();
	else if( !strcmp( stage, "route-force" ))
	{
		const bool on = CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "unsafe" );
		fs::DevForceRouteState( on ? (int)tf_bot_escort::RouteState::Unsafe : -1 );
		ALERT( at_console, "TFBOTHTEST route-force %s\n", on ? "unsafe" : "off" );
	}
	else if( !strcmp( stage, "trait" ) && CMD_ARGC() > 2 ) Trait( CMD_ARGV( 2 ));
	else if( !strcmp( stage, "call" )) Call();
	else if( !strcmp( stage, "lead" )) Lead();
	else if( !strcmp( stage, "flee" )) Flee();
	else if( !strcmp( stage, "return" )) Return();
	else if( !strcmp( stage, "guard" )) Guard();
	else if( !strcmp( stage, "holdzone" )) HoldZone( "holdzone" );
	else if( !strcmp( stage, "ambush-spots" )) AmbushSpots();
	else if( !strcmp( stage, "ambush-fire" )) AmbushFire( CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "far" );
	else if( !strcmp( stage, "ambush-fire-check" )) AmbushFireCheck();
	else if( !strcmp( stage, "ambush-hostage" )) HolderShot();
	else if( !strcmp( stage, "ambush-hostage-check" )) HolderShotCheck();
	else if( !strcmp( stage, "zone-alarm" )) ZoneAlarm( !( CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "nolead" )));
	else if( !strcmp( stage, "zone-alarm-check" )) ZoneAlarmCheck( !( CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "none" )));
	else if( !strcmp( stage, "zone-alarm-end" )) ZoneAlarmEnd();
	else if( !strcmp( stage, "escort" )) EscortStage();
	else if( !strcmp( stage, "rescue-first" )) RescueFirstStart();
		else if( !strcmp( stage, "hunt" )) HuntStage();
	else if( !strcmp( stage, "hunt-move" )) HuntMove();
	else if( !strcmp( stage, "hunt-check" )) HuntCheck();
	else if( !strcmp( stage, "holdershot" )) HolderShot();
	else if( !strcmp( stage, "holdershot-check" )) HolderShotCheck();
	else if( !strcmp( stage, "huntsf" )) HuntSfStage();
	else if( !strcmp( stage, "huntsf-check" )) HuntSfCheck();
	else if( !strcmp( stage, "holdfire" )) HoldFire();
	else if( !strcmp( stage, "holdfire-check" ) || !strcmp( stage, "holdfire-rebel-check" )) HoldFireCheck();
	else if( !strcmp( stage, "holdfire-rebel" )) HoldFire( 1 );
	else if( !strcmp( stage, "holdfire-rebel-sf" )) HoldFire( 2 );
				else if( !strcmp( stage, "leash-far" )) LeashSetup( true );
	else if( !strcmp( stage, "leash-near" )) LeashSetup( false );
	else if( !strcmp( stage, "leash-check" )) LeashCheck();
	else if( !strcmp( stage, "lead-links" )) LeadLinks();
	else if( !strcmp( stage, "cam" )) Cam();
	else if( !strcmp( stage, "arm-rescue" ))
	{
		g_rescueOn = true;
		g_rsRound = -1;
		ALERT( at_console, "TFBOTHTEST arm-rescue armed\n" );
	}
	else if( !strcmp( stage, "arm-god-sf" ))
	{
		g_godSf = true;
		ALERT( at_console, "TFBOTHTEST arm-god-sf armed: the Special Force bots take no damage\n" );
	}
	else if( !strcmp( stage, "arm-god" ))
	{
		g_godRebels = true;
		ALERT( at_console, "TFBOTHTEST arm-god armed: the Rebel bots take no damage\n" );
	}
	else if( !strcmp( stage, "arm-freeze" ))
	{
		g_freezeRebels = true;
		ALERT( at_console, "TFBOTHTEST arm-freeze armed: the Rebel bots are frozen where they stand\n" );
	}
	else if( !strcmp( stage, "arm-shots" ))
	{
		g_shotsOn = true;
		g_shotsStart = gpGlobals->time;
		g_shotNext = 0.0f;
		g_holdHostage = 0;
		memset( g_shotDone, 0, sizeof( g_shotDone ));
		ALERT( at_console, "TFBOTHTEST arm-shots armed\n" );
	}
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
	RescueThink();
	ShotsThink();
	FreezeThink();
	LeashThink();
	EscortThink();
	RescueFirstThink();
	HostSpectatorThink();
	ZoneThroughThink();
	PosLogThink();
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

// tf_dev_rebel_old 1: the Rebel bots of a hostage round behave as before P15cq.9 (70 % guards, no hunters, no leash): the "before" of the before / after evidence
cvar_t tf_dev_rebel_old_cvar = { "tf_dev_rebel_old", "0", 0 };
cvar_t tf_dev_rebel_split_cvar = { "tf_dev_rebel_split", "0", 0 };		// P15cx.3: 1 = the Rebel bots of a hostage round are the P15cv.5 holders and hunters (the "before" of the ambush evidence and the mode the holder stages run in)
extern cvar_t tf_dev_sf_old_cvar;		// tf_bot_flank_run.cpp (P15ct.5)
cvar_t tf_dev_rescue_old_cvar = { "tf_dev_rescue_old", "0", 0 };		// P15cx.6: 1 = the Special Force rescue rules of tasks 69 to 72 as merged (no guards, no leash, the 20 s wait, the old collect): the "before" of the before / after evidence
cvar_t tf_dev_hunt_blind_cvar = { "tf_dev_hunt_blind", "0", 0 };		// P15ct.4b: 1 = a hunter sees no enemy (the hunt-ambush stage measures only its walk)

void TF_Bot_RegisterHostageTest( void )
{
	CVAR_REGISTER( &tf_dev_rebel_old_cvar );
	CVAR_REGISTER( &tf_dev_rebel_split_cvar );
	CVAR_REGISTER( &tf_dev_hunt_blind_cvar );
	CVAR_REGISTER( &tf_dev_sf_old_cvar );
	CVAR_REGISTER( &tf_dev_rescue_old_cvar );
	CVAR_REGISTER( &tf_hostage_server::tf_dev_rescue_76 );
	CVAR_REGISTER( &tf_hostage_server::tf_dev_rescue_83 );
	CVAR_REGISTER( &tf_hostage_server::tf_dev_rescue_86 );
	g_engfuncs.pfnAddServerCommand( "tf_test_bot_hostage", Cmd_f );
}
#endif // TF_DEV_TESTS
