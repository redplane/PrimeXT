/*
tf_bot_ghost_rebel_test.cpp - Tactical Force P15cf.10: the live checks of the Rebel bots that play as ghosts (test build only)
tf_test_ghostrebel <rebel bot#> <sf#> <stage> [args] in a Ghost match (tf_mode ghost, a de_ / as_ / cs_ map with a .pwf); every result a line "TFGHOSTREBELTEST stage=<s> ... ok|FAIL" and a summary line.
The Rebel bot is the one under test (it plays freely, health 1000, god mode off); the Special Force player (a bot, paused, only a knife, standing at its yaw) is the dummy.
  setup <m> <front|back|side>   the dummy stands m metres from the Rebel bot on a clear line and looks at it (front), away from it (back) or across (side); the other bots wait 90 m away; the
                                tracker (the Rebel's top speed, whether it ever stood still, the dummy's health) restarts. The first seconds of a round are the freeze time: wait for them first.
  goal <m>                      the Rebel bot is sent to a roam goal about m metres away (it keeps walking, so its speed can be read)
  hurt <health>                 the dummy hits the Rebel bot through the real TakeDamage (the hit note) and its health is set to <health>
  evict                         the dummy is moved 90 m away (no more sight, no more noise)
  look <front|back|side>        the dummy turns to face the Rebel bot, away from it or across
  check walk | run              the Rebel's top speed since setup is <= 75 u/s (the walk 68.75: silent below the run threshold 75) / >= 150 u/s (run)
  check charge | nocharge       a safe attack began (ghost-attack) and the dummy was struck / no attack began and the dummy is untouched
  check still                   the Rebel bot stood still at some moment since setup (IsStill)
  check flee                    a flee began (the spot, its path above 15 m)
  check spot                    the Rebel bot reached the spot (still), the spot is not visible from the dummy's eye and its path was above 15 m
  check resume                  the flee ended 10 s after the last sighting (+-1.5 s)
  check rush                    the C4 carrier runs (the risky plant: tf_dev_round_time 30 first; every Rebel bot is asked, the arguments are not used)
  cam [back] [up] [side] | cam off  the host (slot 1, noclip) follows the Rebel bot from behind, looking between it and the dummy (screenshots)
  status                        prints the state
Summary: "TFGHOSTREBELTEST summary pass=<n> fail=<n>" after every check.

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
#include "tf_ghost_server.h"
#include "tf_teams.h"
#include "weapons/tf_weapon_registry.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_ghost_server.h"
#include "bot/tf_bot_nav.h"
#include "nav/tf_nav_world.h"
#include <string.h>
#include <math.h>
#include <stdarg.h>

using namespace tf_bot;

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;
int g_pass = 0, g_fail = 0;
struct Track { bool on = false; int rebel = 0, sf = 0; float maxSpeed = 0.0f, setupAt = 0.0f, sfHealth = 1000.0f; bool stillSeen = false; int chargesBase = 0, fleesBase = 0, resumesBase = 0; float fleeSense = 0.0f; };
Track g_t;
struct Cam { bool on = false; int host = 1, rebel = 0, sf = 0; float back = 130.0f, up = 50.0f, side = 40.0f; };
Cam g_cam;

void Line( const char *stage, bool ok, const char *fmt, ... )
{
	char buf[400];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	ALERT( at_console, "TFGHOSTREBELTEST stage=%s %s %s\n", stage, buf, ok ? "ok" : "FAIL" );
	if( ok )
		g_pass++;
	else
		g_fail++;
	ALERT( at_console, "TFGHOSTREBELTEST summary pass=%d fail=%d\n", g_pass, g_fail );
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

// a floor spot dist u from the Rebel with a clear line from its eye to the dummy's body
bool FindSpot( CBasePlayer *reb, CBasePlayer *sf, float dist, Vector &org, float &yaw )
{
	const Vector eye = reb->pev->origin + reb->pev->view_ofs;
	for( int k = 0; k < 72; k++ )
	{
		const float r = k * 5.0f / kRad2Deg;
		Vector o;
		if( !FloorSpot( reb->pev->origin + Vector( cosf( r ), sinf( r ), 0 ) * dist, sf, o ))
			continue;
		bool clear = true;
		const float zs[3] = { 28.0f, 0.0f, -30.0f };
		for( int z = 0; z < 3 && clear; z++ )
		{
			TraceResult tr;
			UTIL_TraceLine( eye, o + Vector( 0, 0, zs[z] ), ignore_monsters, reb->edict(), &tr );
			clear = tr.flFraction >= 1.0f;
		}
		if( !clear )
			continue;
		org = o;
		yaw = r * kRad2Deg;
		return true;
	}
	return false;
}

void Face( CBasePlayer *sf, CTfBot *sb, float yaw )
{
	sb->SetView( yaw );
	sf->pev->angles = Vector( 0, yaw, 0 );
	sf->pev->v_angle = sf->pev->angles;
	sf->pev->fixangle = 1;
}

float YawFromTo( const Vector &a, const Vector &b )
{
	return atan2f( b.y - a.y, b.x - a.x ) * kRad2Deg;
}

void Cmd_TestGhostRebel_f( void )
{
	if( CMD_ARGC() < 4 )
	{
		ALERT( at_console, "usage: tf_test_ghostrebel <rebel bot#> <sf#> setup <m> <front|back|side> | goal <m> | hurt <health> | evict | look <front|back|side> | check <what> | status\n" );
		return;
	}
	CBasePlayer *reb = (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 1 )));
	CBasePlayer *sf = (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 2 )));
	CTfBot *rb = reb ? tf_bot_manager::Find( reb->entindex()) : nullptr;
	CTfBot *sb = sf ? tf_bot_manager::Find( sf->entindex()) : nullptr;
	const char *stage = CMD_ARGV( 3 );
	if( !rb || !sb || !reb->IsAlive() || !sf->IsAlive() || reb == sf )
	{
		Line( "args", false, "no living Rebel bot %s or Special Force bot %s", CMD_ARGV( 1 ), CMD_ARGV( 2 ));
		return;
	}
	const float now = gpGlobals->time;
	const CTfBot::GhostRebel &g = rb->RebelNow();
	const float distM = ( sf->pev->origin - reb->pev->origin ).Length() / kUnitsPerMeter;
	if( !strcmp( stage, "setup" ) && CMD_ARGC() >= 6 )
	{
		const float dist = (float)atof( CMD_ARGV( 4 )) * kUnitsPerMeter;
		const char *where = CMD_ARGV( 5 );
		if( reb->m_tfTeam != tf_teams::Team::Rebel || sf->m_tfTeam != tf_teams::Team::SpecialForce )
		{
			Line( "setup", false, "teams rebel=%d sf=%d (the first must be a Rebel, the second a Special Force player)", (int)reb->m_tfTeam, (int)sf->m_tfTeam );
			return;
		}
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !o || !o->IsPlayer() || !o->IsAlive() || o == reb || o == sf )
				continue;
			if( CTfBot *ob = tf_bot_manager::Find( i ))
				ob->SetPaused( true );
			o->pev->flags |= FL_NOTARGET | FL_GODMODE;
		}
		rb->ClearKnowledge();
		rb->TestRebelReset();
		rb->SetPaused( false );
		rb->SetStand( false );
		sb->ClearKnowledge();
		sf->RemoveAllItems( FALSE );		// no shield or gun: the dummy only stands (a shield would start the Rebel bot's shield tactics) and its health shows the knife
		if( const tf_weapon_registry::WeaponEntry *kn = tf_weapon_registry::FindByCode( "knife" ))
		{
			sf->TF_GiveWeapon( *kn );
			sf->SelectItem( kn->classname, tf_weapon_switch::How::Instant );
		}
		sb->SetPaused( true );
		sb->SetStand( true );
		reb->pev->health = 1000.0f;
		reb->pev->flags &= ~( FL_GODMODE | FL_NOTARGET );
		sf->pev->health = 1000.0f;
		sf->pev->flags &= ~( FL_NOTARGET | FL_GODMODE );		// the knife must hurt it: its health shows the strike
		Vector org;
		float yaw = 0.0f;
		if( !FindSpot( reb, sf, dist, org, yaw ))
		{
			Line( "setup", false, "no clear line of %.0f u from the Rebel bot's spot", dist );
			return;
		}
		UTIL_SetOrigin( sf, org );
		sf->pev->velocity = g_vecZero;
		rb->SetView( yaw );		// the Rebel bot looks at the dummy (a bot sees only what is in its view)
		reb->pev->angles = Vector( 0, yaw, 0 );
		reb->pev->v_angle = reb->pev->angles;
		reb->pev->fixangle = 1;
		reb->pev->velocity = g_vecZero;
		const float toReb = yaw + 180.0f;
		float face = toReb;
		if( !strcmp( where, "back" ))
			face = yaw;
		else if( !strcmp( where, "side" ))
			face = yaw + 90.0f;
		Face( sf, sb, face );
		// everybody else (the host included) goes 90 m away
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !o || !o->IsPlayer() || !o->IsAlive() || o == reb || o == sf )
				continue;
			Vector farSpot;
			for( int k = 0; k < 72; k++ )
				if( FloorSpot( reb->pev->origin + Vector( cosf( k * 5.0f / kRad2Deg ), sinf( k * 5.0f / kRad2Deg ), 0 ) * ( 90.0f * kUnitsPerMeter ), o, farSpot ))
				{
					UTIL_SetOrigin( o, farSpot );
					break;
				}
			o->pev->velocity = g_vecZero;
		}
		g_t = Track();
		g_t.on = true;
		g_t.rebel = reb->entindex();
		g_t.sf = sf->entindex();
		g_t.setupAt = now;
		g_t.chargesBase = g.chargesTotal;
		g_t.fleesBase = g.fleesTotal;
		g_t.resumesBase = g.resumesTotal;
		Line( "setup", true, "rebel=%d sf=%d dist=%.2fm where=%s sf-yaw=%.0f", reb->entindex(), sf->entindex(), ( sf->pev->origin - reb->pev->origin ).Length() / kUnitsPerMeter, where, face );
		return;
	}
	if( !strcmp( stage, "goal" ) && CMD_ARGC() >= 5 )
	{
		const float want = (float)atof( CMD_ARGV( 4 )) * kUnitsPerMeter;
		const tf_nav::Graph &gr = tf_nav_world::Graph();
		int best = -1;
		float bd = 1e9f;
		for( int i = 0; i < gr.Count(); i++ )
		{
			if( !gr.NodeAllowed( i, tf_bot_nav::kMask ))
				continue;
			const float d = ( tf_nav_world::ToVector( gr.At( i ).floor ) - reb->pev->origin ).Length();
			if( fabsf( d - want ) < bd )
			{
				bd = fabsf( d - want );
				best = i;
			}
		}
		Line( "goal", best >= 0 && rb->OrderGoto( best ), "node=%d", best );
		return;
	}
	if( !strcmp( stage, "hurt" ) && CMD_ARGC() >= 5 )
	{
		const float hp = (float)atof( CMD_ARGV( 4 ));
		reb->pev->flags &= ~FL_GODMODE;
		reb->TakeDamage( sf->pev, sf->pev, 1.0f, DMG_BULLET | DMG_NEVERGIB );
		reb->pev->health = hp;
		Line( "hurt", reb->pev->health == hp, "health=%.0f", reb->pev->health );
		return;
	}
	if( !strcmp( stage, "evict" ))
	{
		Vector org;
		bool ok = false;
		const float tries[4] = { 90.0f, 70.0f, 50.0f, 35.0f };
		for( int d = 0; d < 4 && !ok; d++ )
			for( int k = 0; k < 72 && !ok; k++ )
				ok = FloorSpot( reb->pev->origin + Vector( cosf( k * 5.0f / kRad2Deg ), sinf( k * 5.0f / kRad2Deg ), 0 ) * ( tries[d] * kUnitsPerMeter ), sf, org );
		if( ok )
			UTIL_SetOrigin( sf, org );
		Line( "evict", ok, "dummy now %.1fm away", ( sf->pev->origin - reb->pev->origin ).Length() / kUnitsPerMeter );
		return;
	}
	if( !strcmp( stage, "look" ) && CMD_ARGC() >= 5 )
	{
		const float toReb = YawFromTo( sf->pev->origin, reb->pev->origin );
		const char *where = CMD_ARGV( 4 );
		Face( sf, sb, !strcmp( where, "front" ) ? toReb : ( !strcmp( where, "back" ) ? toReb + 180.0f : toReb + 90.0f ));
		Line( "look", true, "dummy faces %s", where );
		return;
	}
	if( !strcmp( stage, "cam" ))
	{
		CBasePlayer *host = (CBasePlayer *)UTIL_PlayerByIndex( 1 );
		if( CMD_ARGC() >= 5 && !strcmp( CMD_ARGV( 4 ), "off" ))
		{
			g_cam.on = false;
			Line( "cam", true, "off" );
			return;
		}
		if( !host || host == reb || host == sf )
		{
			Line( "cam", false, "no host" );
			return;
		}
		g_cam.on = true;
		g_cam.rebel = reb->entindex();
		g_cam.sf = sf->entindex();
		if( CMD_ARGC() >= 5 )
			g_cam.back = (float)atof( CMD_ARGV( 4 ));
		if( CMD_ARGC() >= 6 )
			g_cam.up = (float)atof( CMD_ARGV( 5 ));
		if( CMD_ARGC() >= 7 )
			g_cam.side = (float)atof( CMD_ARGV( 6 ));
		host->pev->movetype = MOVETYPE_NOCLIP;
		host->pev->solid = SOLID_NOT;
		host->pev->flags |= FL_GODMODE | FL_NOTARGET;
		Line( "cam", true, "host follows the Rebel bot %d (the dummy %d)", g_cam.rebel, g_cam.sf );
		return;
	}
	if( !strcmp( stage, "status" ))
	{
		ALERT( at_console, "TFGHOSTREBELTEST status dist=%.2fm speed=%.1f max=%.1f cap=%.1f mode=%d why=%s flee=%d node=%d path=%.1fm charges=%d flees=%d resumes=%d still=%d known=%d nearest=%.1f inview=%d safe-atk=%d target=%d health=%.0f sf-health=%.0f task=%s\n",
			distM, sqrtf( reb->pev->velocity.x * reb->pev->velocity.x + reb->pev->velocity.y * reb->pev->velocity.y ), g_t.maxSpeed, rb->MoveCapNow(), g.mode, g.why, g.flee, g.fleeNode, g.fleePathU / kUnitsPerMeter,
			g.chargesTotal, g.fleesTotal, g.resumesTotal, tf_ghost_server::IsStill( reb ) ? 1 : 0, g.knownCount, g.nearestU > 1e8f ? -1.0f : g.nearestU / kUnitsPerMeter, g.inView ? 1 : 0, g.atkSafe ? 1 : 0, g.atkTarget, reb->pev->health, sf->pev->health, rb->TaskName());
		return;
	}
	if( !strcmp( stage, "check" ) && CMD_ARGC() >= 5 )
	{
		const char *what = CMD_ARGV( 4 );
		if( !strcmp( what, "walk" ))
		{
			Line( "walk", g_t.maxSpeed > 20.0f && g_t.maxSpeed <= 75.0f, "top-speed=%.1f u/s (walk 68.75, silent up to 75, and moving) nearest-sf=%.1fm", g_t.maxSpeed, g.nearestU > 1e8f ? -1.0f : g.nearestU / kUnitsPerMeter );
			return;
		}
		if( !strcmp( what, "run" ))
		{
			Line( "run", g_t.maxSpeed >= 150.0f, "top-speed=%.1f u/s (>= 150) nearest-sf=%.1fm", g_t.maxSpeed, g.nearestU > 1e8f ? -1.0f : g.nearestU / kUnitsPerMeter );
			return;
		}
		if( !strcmp( what, "charge" ))
		{
			Line( "charge", g.chargesTotal > g_t.chargesBase && sf->pev->health < g_t.sfHealth && g_t.maxSpeed >= 150.0f, "attacks=%d dummy-health=%.0f->%.0f top-speed=%.1f", g.chargesTotal - g_t.chargesBase, g_t.sfHealth, sf->pev->health, g_t.maxSpeed );
			return;
		}
		if( !strcmp( what, "nocharge" ))
		{
			Line( "nocharge", g.chargesTotal == g_t.chargesBase && sf->pev->health >= g_t.sfHealth, "attacks=%d dummy-health=%.0f dist=%.2fm top-speed=%.1f", g.chargesTotal - g_t.chargesBase, sf->pev->health, distM, g_t.maxSpeed );
			return;
		}
		if( !strcmp( what, "still" ))
		{
			Line( "still", g_t.stillSeen, "stood-still=%d isghost=%d", g_t.stillSeen ? 1 : 0, tf_ghost_server::IsGhost( reb ) ? 1 : 0 );
			return;
		}
		if( !strcmp( what, "flee" ))
		{
			Line( "flee", g.fleesTotal > g_t.fleesBase && g.fleeNode >= 0 && g.fleePathU > 15.0f * kUnitsPerMeter, "flees=%d node=%d path=%.1fm health=%.0f", g.fleesTotal - g_t.fleesBase, g.fleeNode, g.fleePathU / kUnitsPerMeter, reb->pev->health );
			return;
		}
		if( !strcmp( what, "spot" ))
		{
			bool visible = true;
			Vector floor = reb->pev->origin;
			if( g.fleeNode >= 0 )
			{
				floor = tf_nav_world::ToVector( tf_nav_world::Graph().At( g.fleeNode ).floor );
				TraceResult tr;
				UTIL_TraceLine( sf->EyePosition(), floor + Vector( 0, 0, 36 ), ignore_monsters, nullptr, &tr );
				visible = tr.flFraction >= 1.0f;
			}
			const Vector feet = reb->pev->origin + Vector( 0, 0, reb->pev->mins.z );
			const float flat = sqrtf(( floor.x - feet.x ) * ( floor.x - feet.x ) + ( floor.y - feet.y ) * ( floor.y - feet.y ));
			Line( "spot", g.flee == 2 && !visible && flat < 56.0f && g.fleePathU > 15.0f * kUnitsPerMeter, "flee-state=%d node=%d at-spot=%.0fu visible-from-dummy=%d path=%.1fm", g.flee, g.fleeNode, flat, visible ? 1 : 0, g.fleePathU / kUnitsPerMeter );
			return;
		}
		if( !strcmp( what, "resume" ))
		{
			Line( "resume", g.resumesTotal > g_t.resumesBase && g.flee == 0 && fabsf( g.lastQuiet - 10.0f ) < 1.5f, "resumes=%d quiet=%.1fs flee-state=%d", g.resumesTotal - g_t.resumesBase, g.lastQuiet, g.flee );
			return;
		}
		if( !strcmp( what, "rush" ))
		{
			// the carrier is whichever Rebel bot holds the C4: every Rebel bot is asked
			bool ok = false;
			char who[120] = "";
			for( int i = 1; i <= gpGlobals->maxClients; i++ )
			{
				CTfBot *ob = tf_bot_manager::Find( i );
				CBasePlayer *op = ob ? (CBasePlayer *)UTIL_PlayerByIndex( i ) : nullptr;
				if( !ob || !op || !op->IsAlive() || op->m_tfTeam != tf_teams::Team::Rebel )
					continue;
				const bool carrier = ob->MissionRole() == Role::Carry || ob->MissionRole() == Role::Rush;
				if( carrier && ob->RebelNow().rush && ob->MoveCapNow() == 0.0f )
					ok = true;
				snprintf( who + strlen( who ), sizeof( who ) - strlen( who ), " bot%d(role=%s rush=%d cap=%.1f)", i, ob->RoleLogName(), ob->RebelNow().rush ? 1 : 0, ob->MoveCapNow());
			}
			Line( "rush", ok, "carrier runs:%s", who );
			return;
		}
	}
	ALERT( at_console, "tf_test_ghostrebel: unknown stage %s\n", stage );
}
}

// every frame (tf_bot_manager::Frame): the Rebel bot's top speed, whether it ever stood still, the dummy's health at setup
void TF_GhostRebel_TestFrame( void )
{
	if( g_cam.on )
	{
		CBasePlayer *host = (CBasePlayer *)UTIL_PlayerByIndex( g_cam.host );
		CBasePlayer *r = (CBasePlayer *)UTIL_PlayerByIndex( g_cam.rebel ), *f = (CBasePlayer *)UTIL_PlayerByIndex( g_cam.sf );
		if( host && r && f && r->IsAlive() && f->IsAlive())
		{
			Vector d = f->pev->origin - r->pev->origin;
			d.z = 0.0f;
			d = d.Length() > 1.0f ? d * ( 1.0f / d.Length()) : Vector( 1, 0, 0 );
			const Vector right( d.y, -d.x, 0.0f );
			const Vector at = r->pev->origin - d * g_cam.back + right * g_cam.side + Vector( 0, 0, g_cam.up );
			UTIL_SetOrigin( host, at );
			host->pev->velocity = g_vecZero;
			Vector ang;
			VEC_TO_ANGLES(( r->pev->origin + f->pev->origin ) * 0.5f - at, ang );
			host->pev->angles = Vector( -ang.x, ang.y, 0 );
			host->pev->v_angle = host->pev->angles;
			host->pev->fixangle = 1;
		}
	}
	if( !g_t.on )
		return;
	CBasePlayer *reb = (CBasePlayer *)UTIL_PlayerByIndex( g_t.rebel );
	if( !reb || !reb->IsAlive())
	{
		g_t.on = false;
		return;
	}
	const float sp = sqrtf( reb->pev->velocity.x * reb->pev->velocity.x + reb->pev->velocity.y * reb->pev->velocity.y );
	if( sp > g_t.maxSpeed && gpGlobals->time - g_t.setupAt > 1.0f )		// the first second is the teleport and the first look round
		g_t.maxSpeed = sp;
	if( gpGlobals->time - g_t.setupAt > 0.5f && tf_ghost_server::IsStill( reb ))
		g_t.stillSeen = true;
}

void TF_Bot_RegisterGhostRebelTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_ghostrebel", Cmd_TestGhostRebel_f );
}
#endif // TF_DEV_TESTS
