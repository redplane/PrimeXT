/*
tf_bot_cover_test.cpp - Tactical Force P15bb.7: the live checks of the shield cover (test build only)
tf_test_botcover <stage> ..., every result a line "TFBOTCOVERTEST stage=<s> ... ok|FAIL".
  setup <holder> <b1> <b2> <enemy>   the holder (a bot carrier, or the host with the shield in hand) where it stands, the enemy (paused, god mode) in view 300-800 u ahead,
                                     the two bots 300 u behind the holder, everyone else paused and parked out of sight; a human holder is walked toward the enemy (teleport steps)
  check                              ok when exactly one of b1 / b2 follows the holder, the other does not, and >= 80 % of the follower's samples (>= 50) are 40-120 u from the holder
                                     and behind his cover direction; prints the follower stats
  fire                               ok when the follower has fired at the enemy and no friendly damage named the holder
  easy                               the two bots must be normal / easy: ok when neither followed
  vip                                ok when exactly one escort follows the VIP (as_oilrig) and the VIP's maxspeed is the plain one
  spacing                            ok when the follower and the holder never logged a spacing move against each other (exempt) and the other bot kept >= 140 u from both (min printed)
  trigger dead|drop|far|mission      end the follow on purpose; releasecheck: ok when the follow ended with the matching why (dead, no-shield, far, mission)
  hold <0|1>                         1 = the walk-the-host teleport is on (setup turns it on for a human holder)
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
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_cover_board.h"
#include "bot/tf_bot_map.h"
#include "bot/tf_bot_nav.h"
#include "nav/tf_nav_world.h"
#include <string.h>
#include <math.h>
#include <stdarg.h>

using namespace tf_bot;

extern char g_tfFollowLastWhy[24];
extern int g_tfFollowStarts[33];
extern int g_tfFollowEnds;
extern int g_tfFriendlyVictim[33];
extern int g_tfFriendlyPair[33][33];
extern int g_tfSpacingMoveBySlot[33];

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;
struct State
{
	bool on = false, walkHost = false;
	int holder = 0, b1 = 0, b2 = 0, enemy = 0;
	float start = 0.0f, nextNote = 0.0f, nextWalk = 0.0f, minSecond = 99999.0f, yaw = 0.0f;
	int friendly0 = 0, spacing0[2] = {}, pair0[2] = {};
	int ends0 = 0;
	CTfBot::FollowStat mark;
	int secondN = 0, secondOk = 0;
} g;

void Line( const char *stage, bool ok, const char *fmt, ... )
{
	char buf[500];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	ALERT( at_console, "TFBOTCOVERTEST stage=%s %s %s\n", stage, buf, ok ? "ok" : "FAIL" );
}

CBasePlayer *Pl( int i ) { return (CBasePlayer *)UTIL_PlayerByIndex( i ); }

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

void Face( CBasePlayer *pl, float yaw )
{
	CTfBot *tb = tf_bot_manager::Find( pl->entindex());
	if( tb )
		tb->SetView( yaw );
	pl->pev->angles = Vector( 0, yaw, 0 );
	pl->pev->v_angle = pl->pev->angles;
	pl->pev->fixangle = 1;
}

float Flat( CBasePlayer *a, CBasePlayer *b )
{
	const Vector d = a->pev->origin - b->pev->origin;
	return sqrtf( d.x * d.x + d.y * d.y );
}

bool PlaceEnemy( CBasePlayer *h, CBasePlayer *en, float &yawToEnemy )
{
	const Vector eye = h->pev->origin + h->pev->view_ofs;
	for( float dist = 800.0f; dist >= 300.0f; dist -= 100.0f )
		for( int k = 0; k < 72; k++ )
		{
			const float r = k * 5.0f / kRad2Deg;
			Vector o;
			if( !FloorSpot( h->pev->origin + Vector( cosf( r ), sinf( r ), 0 ) * dist, en, o ))
				continue;
			bool clear = true;
			const float zs[3] = { 28.0f, 0.0f, -30.0f };
			for( int z = 0; z < 3 && clear; z++ )
			{
				TraceResult tr;
				UTIL_TraceLine( eye, o + Vector( 0, 0, zs[z] ), ignore_monsters, h->edict(), &tr );
				clear = tr.flFraction >= 1.0f;
			}
			if( !clear )
				continue;
			UTIL_SetOrigin( en, o );
			yawToEnemy = r * kRad2Deg;
			return true;
		}
	return false;
}

// a spot `back` u behind the holder (opposite the enemy yaw), `lat` u to the side; tries a few lateral shifts
bool PlaceBehind( CBasePlayer *h, CBasePlayer *b, float yaw, float back, float lat )
{
	const float r = yaw / kRad2Deg;
	for( int k = 0; k < 9; k++ )
	{
		const float l = lat + ( k % 2 ? 1 : -1 ) * ( k / 2 ) * 30.0f;
		const Vector at = h->pev->origin - Vector( cosf( r ), sinf( r ), 0 ) * back + Vector( -sinf( r ), cosf( r ), 0 ) * l;
		Vector o;
		TraceResult vis;
		UTIL_TraceLine( h->pev->origin, at + Vector( 0, 0, 20 ), ignore_monsters, h->edict(), &vis );
		if( vis.flFraction >= 1.0f && FloorSpot( at, b, o ))
		{
			UTIL_SetOrigin( b, o );
			b->pev->velocity = g_vecZero;
			return true;
		}
	}
	return false;
}

void Park( const int *keep, int nKeep )
{
	Vector taken[33];
	int nTaken = 0;
	CBasePlayer *h = Pl( keep[0] );
	for( int i = 2; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *o = Pl( i );
		bool k = false;
		for( int j = 0; j < nKeep; j++ )
			k = k || keep[j] == i;
		if( !o || !o->IsAlive() || k )
			continue;
		bool done = false;
		for( float dist = 1600.0f; dist >= 1000.0f && !done; dist -= 200.0f )
			for( int a = 0; a < 72 && !done; a++ )
			{
				const float r = a * 5.0f / kRad2Deg;
				Vector org;
				if( !FloorSpot( h->pev->origin + Vector( cosf( r ), sinf( r ), 0 ) * dist, o, org ))
					continue;
				TraceResult tr;
				UTIL_TraceLine( h->pev->origin, org, ignore_monsters, nullptr, &tr );
				if( tr.flFraction >= 1.0f )
					continue;
				bool crowded = false;
				for( int t = 0; t < nTaken; t++ )
					crowded = crowded || ( taken[t] - org ).Length2D() < 160.0f;
				if( crowded )
					continue;
				taken[nTaken++] = org;
				UTIL_SetOrigin( o, org );
				o->pev->velocity = g_vecZero;
				done = true;
			}
	}
}

// the nearest graph node (200 to 3000 u from the point, same level) with at least 350 u of free ground to every side at waist height: an open place for the group
bool OpenSpot( const Vector &from, Vector &out )
{
	const tf_nav::Graph &gr = tf_nav_world::Graph();
	float bestD = 99999.0f;
	for( int i = 0; i < gr.Count(); i++ )
	{
		const Vector f = tf_bot_map::Floor( i );
		const float d = ( f - from ).Length2D();
		if( d > 3000.0f || d >= bestD )
			continue;
		bool open = true;
		for( int k = 0; k < 8 && open; k++ )
		{
			const float r = k * 45.0f / kRad2Deg;
			TraceResult tr;
			UTIL_TraceLine( f + Vector( 0, 0, 40 ), f + Vector( 0, 0, 40 ) + Vector( cosf( r ), sinf( r ), 0 ) * 350.0f, ignore_monsters, nullptr, &tr );
			open = tr.flFraction >= 1.0f;
		}
		if( open )
		{
			out = f + Vector( 0, 0, 37 );
			bestD = d;
		}
	}
	return bestD < 99999.0f;
}

CBasePlayer *Holder( void ) { return Pl( g.holder ); }
CTfBot *Bot( int i ) { return tf_bot_manager::Find( i ); }
}

// every frame (called from tf_bot_cover::Update): the Team note of the enemy for the bots, the human holder's walk, the second bot's distance
void TF_Bot_CoverTestFrame( float now )
{
	if( !g.on )
		return;
	CBasePlayer *h = Holder(), *en = Pl( g.enemy );
	if( !h || !en || !en->IsAlive())
		return;
	if( now >= g.nextNote )
	{
		g.nextNote = now + 0.5f;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
			if( CTfBot *b = Bot( i ))
				if( Pl( i ) && Pl( i )->m_tfTeam == h->m_tfTeam )
					b->TestNoteTeamEnemy( g.enemy, en->pev->origin );
	}
	if( g.walkHost && now >= g.nextWalk && Flat( h, en ) > 350.0f )
	{
		g.nextWalk = now + 0.25f;
		const Vector d = en->pev->origin - h->pev->origin;
		const float len = sqrtf( d.x * d.x + d.y * d.y );
		const Vector dir( d.x / len, d.y / len, 0 );
		Vector o;
		if( FloorSpot( h->pev->origin + dir * 24.0f, h, o ) && fabsf( o.z - h->pev->origin.z ) < 20.0f )
		{
			UTIL_SetOrigin( h, o );
			h->pev->velocity = dir * 96.0f;
		}
	}
	else if( g.walkHost )
		h->pev->velocity = g_vecZero;
	// the bot that does not follow: its distance to the follower and the holder
	for( int k = 0; k < 2; k++ )
	{
		const int me = k ? g.b2 : g.b1, other = k ? g.b1 : g.b2;
		CTfBot *bm = Bot( me );
		CBasePlayer *pm = Pl( me ), *po = Pl( other );
		if( bm && pm && po && pm->IsAlive() && po->IsAlive() && bm->FollowingHolder() == 0 && Bot( other ) && Bot( other )->FollowingHolder() == g.holder )
		{
			const float m = now - g.start < 8.0f ? 99999.0f : fminf( Flat( pm, h ), Flat( pm, po ));
			if( m < g.minSecond )
				g.minSecond = m;
			if( now - g.start >= 8.0f )
			{
				g.secondN++;
				if( m >= 140.0f )
					g.secondOk++;
			}
		}
	}
}

static void Cmd_f( void )
{
	if( CMD_ARGC() < 2 )
	{
		ALERT( at_console, "usage: tf_test_botcover setup <holder> <b1> <b2> <enemy> | check | fire | easy | vip | spacing | trigger dead|drop|far|mission | releasecheck | hold <0|1> | off\n" );
		return;
	}
	const char *stage = CMD_ARGV( 1 );
	if( !strcmp( stage, "setup" ) || !strcmp( stage, "auto" ))
	{
		CBasePlayer *h = Pl( atoi( CMD_ARGV( 2 ))), *b1 = Pl( atoi( CMD_ARGV( 3 ))), *b2 = Pl( atoi( CMD_ARGV( 4 ))), *en = Pl( atoi( CMD_ARGV( 5 )));
		if( !strcmp( stage, "auto" ))
		{
			// auto [easy] [human]: the holder is the first living bot carrier (or the host with "human"); b1, b2 two teammate bots of the wanted kind (hard or expert; "easy": normal or easy); the enemy any other-team bot
			const bool easy = CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "easy" ), human = CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "human" );
			h = b1 = b2 = en = nullptr;
			for( int i = 1; i <= gpGlobals->maxClients && !h; i++ )
			{
				CBasePlayer *p = Pl( i );
				if( p && p->IsAlive() && ( human ? i == 1 : ( Bot( i ) && Bot( i )->ShieldCarrier())))
					h = p;
			}
			for( int i = 2; h && i <= gpGlobals->maxClients; i++ )
			{
				CBasePlayer *p = Pl( i );
				CTfBot *tb = Bot( i );
				if( !p || !tb || !p->IsAlive() || p == h )
					continue;
				if( p->m_tfTeam != h->m_tfTeam )
				{
					if( !en && !tb->ShieldCarrier())
						en = p;
					continue;
				}
				const bool strong = tb->Difficulty() >= Difficulty::Hard;
				if( tb->ShieldCarrier() || tb->IsVipBot() || strong == easy )
					continue;
				if( !b1 ) b1 = p;
				else if( !b2 ) b2 = p;
			}
			if( !h || !b1 || !b2 || !en )
			{
				Line( stage, false, "no holder / two %s teammates / enemy found (holder=%d b1=%d b2=%d enemy=%d)", easy ? "easy" : "hard", h ? h->entindex() : 0, b1 ? b1->entindex() : 0, b2 ? b2->entindex() : 0, en ? en->entindex() : 0 );
				return;
			}
		}
		if( !h || !b1 || !b2 || !en || !h->IsAlive() || !b1->IsAlive() || !b2->IsAlive() || !en->IsAlive() || !Bot( b1->entindex()) || !Bot( b2->entindex()))
		{
			Line( stage, false, "need a living holder, two living bots and an enemy" );
			return;
		}
		const bool humanHolder = !Bot( h->entindex());
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
			if( CTfBot *ob = Bot( i ))
			{
				ob->ClearKnowledge();
				ob->TestForceKnown( false );
				ob->SetStand( false );
				ob->SetDuck( false );
				ob->SetPaused( i != h->entindex() && i != b1->entindex() && i != b2->entindex());
			}
		en->pev->health = 1000.0f;
		en->pev->flags |= FL_GODMODE;
		if( CTfBot *te = Bot( en->entindex()))
			te->SetPaused( true );
		float yaw = 0.0f;
		const bool tight = CMD_ARGC() > 3 && !strcmp( CMD_ARGV( 3 ), "tight" );		// auto <kind> tight: stay where the holder is (a corridor test)
		Vector open;
		if( !strcmp( stage, "auto" ) && !tight && OpenSpot( h->pev->origin, open ))
		{
			UTIL_SetOrigin( h, open );
			h->pev->velocity = g_vecZero;
		}
		if( !PlaceEnemy( h, en, yaw ) || !PlaceBehind( h, b1, yaw, 300.0f, -50.0f ) || !PlaceBehind( h, b2, yaw, 300.0f, 200.0f ))
		{
			Line( stage, false, "no open ground for the group" );
			return;
		}
		en->pev->velocity = g_vecZero;
		if( !humanHolder )
		{
			Bot( h->entindex())->SetPaused( true );		// a scripted holder: it stands (or is walked by the "hold 1" teleport steps), the shield in hand, the view on the enemy
			h->SelectItem( "weapon_ballisticshield" );
		}
		Face( h, yaw );
		Face( b1, yaw );
		Face( b2, yaw );
		Face( en, yaw + 180.0f );
		const int keep[5] = { h->entindex(), b1->entindex(), b2->entindex(), en->entindex(), 1 };
		Park( keep, 5 );
		g = State();
		g.on = true;
		g.walkHost = false;
		g.holder = h->entindex();
		g.b1 = b1->entindex();
		g.b2 = b2->entindex();
		g.enemy = en->entindex();
		g.yaw = yaw;
		g.start = gpGlobals->time;
		g.friendly0 = g_tfFriendlyVictim[g.holder];
		g.pair0[0] = g_tfFriendlyPair[g.b1][g.holder];
		g.pair0[1] = g_tfFriendlyPair[g.b2][g.holder];
		g.spacing0[0] = g_tfSpacingMoveBySlot[g.b1];
		g.spacing0[1] = g_tfSpacingMoveBySlot[g.b2];
		g.ends0 = g_tfFollowEnds;
		Line( stage, true, "started holder=%d (%s) bots=%d,%d (%d,%d) enemy=%d enemy-dist=%.0f", g.holder, humanHolder ? "human" : "bot", g.b1, g.b2, (int)Bot( g.b1 )->Difficulty(), (int)Bot( g.b2 )->Difficulty(), g.enemy, Flat( h, en ));
		return;
	}
	if( !strcmp( stage, "hold" ))
	{
		g.walkHost = atoi( CMD_ARGV( 2 )) != 0;
		return;
	}
	if( !strcmp( stage, "off" ))
	{
		g.on = false;
		return;
	}
	if( !g.on )
	{
		ALERT( at_console, "tf_test_botcover: run setup first\n" );
		return;
	}
	CBasePlayer *h = Holder();
	CTfBot *t1 = Bot( g.b1 ), *t2 = Bot( g.b2 );
	if( !h || !t1 || !t2 )
		return;
	const float t = gpGlobals->time - g.start;
	const bool f1 = t1->FollowingHolder() == g.holder, f2 = t2->FollowingHolder() == g.holder;
	CTfBot *fol = f1 ? t1 : ( f2 ? t2 : nullptr );
	if( !strcmp( stage, "trigger" ))
	{
		const char *what = CMD_ARGV( 2 );
		CBasePlayer *fp = fol ? Pl( fol->Index()) : nullptr;
		if( !strcmp( what, "dead" ))
		{
			h->pev->flags &= ~FL_GODMODE;
			h->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 10000.0f, DMG_GENERIC );
		}
		else if( !strcmp( what, "drop" ))
			h->DropPlayerItem( "weapon_ballisticshield" );
		else if( !strcmp( what, "far" ))
		{
			bool moved = false;
			const float rings[4] = { 1500.0f, 1400.0f, 1700.0f, 2000.0f };
			for( int ring = 0; ring < 4 && !moved; ring++ )
				for( int k = 0; k < 72 && !moved; k++ )
				{
					const float r = k * 5.0f / kRad2Deg;
					Vector o;
					if( FloorSpot( h->pev->origin + Vector( cosf( r ), sinf( r ), 0 ) * rings[ring], h, o ))
					{
						g.walkHost = false;
						UTIL_SetOrigin( h, o );
						moved = true;
					}
				}
		}
		else if( !strcmp( what, "mission" ) && fol )
			fol->TestPushTask( TaskId::PlantBomb );
		(void)fp;
		g.ends0 = g_tfFollowEnds;
		Line( "trigger", fol != nullptr, "%s follower=%d dist=%.0f", what, fol ? fol->Index() : 0, fp ? Flat( h, fp ) : 0.0f );
		return;
	}
	if( !strcmp( stage, "cam" ))
	{
		// cam side|above [dist] [height]: the host (noclip) beside / above the holder and the follower, looking at the middle of them (the evidence screenshots)
		CBasePlayer *host = Pl( 1 ), *fp = fol ? Pl( fol->Index()) : Pl( g.b1 );
		if( !host || host == h )
		{
			Line( "cam", false, "the host is the holder: use the third person view" );
			return;
		}
		const bool above = CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "above" );
		const float dist = CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : 200.0f;
		const float ht = CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 40.0f;
		const Vector mid = ( h->pev->origin + fp->pev->origin ) * 0.5f;
		const float yaw = h->pev->v_angle.y, r = yaw / kRad2Deg;
		const Vector side( -sinf( r ), cosf( r ), 0 );
		Vector pos = above ? mid - Vector( cosf( r ), sinf( r ), 0 ) * dist + Vector( 0, 0, ht ) : mid + side * dist + Vector( 0, 0, ht );		// above: behind the pair and up (the view pitch of a teleported player stays small)
		const Vector d = mid - pos;
		const float pitch = atan2f( -d.z, sqrtf( d.x * d.x + d.y * d.y ) + 1.0f ) * kRad2Deg;
		const float vy = atan2f( d.y, d.x ) * kRad2Deg;
		UTIL_SetOrigin( host, pos );
		host->pev->velocity = g_vecZero;
		host->pev->v_angle = Vector( pitch, vy, 0.0f );
		host->pev->angles = Vector( pitch / 3.0f, vy, 0.0f );
		host->pev->punchangle = g_vecZero;
		host->pev->fixangle = 1;
		Line( "cam", true, "%s gap=%.0f host=(%.0f %.0f %.0f) holder=(%.0f %.0f %.0f) follower=(%.0f %.0f %.0f) pitch=%.0f", above ? "above" : "side", Flat( h, fp ), pos.x, pos.y, pos.z, h->pev->origin.x, h->pev->origin.y, h->pev->origin.z, fp->pev->origin.x, fp->pev->origin.y, fp->pev->origin.z, pitch );
		return;
	}
	if( !strcmp( stage, "releasecheck" ))
	{
		Line( "release", g_tfFollowEnds > g.ends0, "why=%s ends=%d", g_tfFollowLastWhy, g_tfFollowEnds - g.ends0 );
		return;
	}
	if( !strcmp( stage, "mark" ))
	{
		if( fol )
			g.mark = fol->FollowStats();
		Line( "mark", fol != nullptr, "follower=%d", fol ? fol->Index() : 0 );
		return;
	}
	if( !strcmp( stage, "check" ))
	{
		CTfBot::FollowStat s = fol ? fol->FollowStats() : CTfBot::FollowStat();
		s.samples -= g.mark.samples;
		s.good -= g.mark.good;
		s.inSlot -= g.mark.inSlot;
		s.total -= g.mark.total;
		s.flips -= g.mark.flips;
		s.bothBlocked -= g.mark.bothBlocked;
		s.evals -= g.mark.evals;
		const float share = s.samples ? (float)s.good / s.samples : 0.0f;
		const bool one = ( f1 != f2 );
		Line( CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "bot", one && s.samples >= 50 && share >= 0.8f, "t=%.1f follower=%d other-follows=%d samples=%d good=%.0f%% in-slot=%.1f/%.1f s flips=%d both-sides-blocked=%d/%d", t, fol ? fol->Index() : 0, ( f1 && f2 ) ? 1 : 0, s.samples, share * 100.0f, s.inSlot, s.total, s.flips, s.bothBlocked, s.evals );
		return;
	}
	if( !strcmp( stage, "fire" ))
	{
		const bool fired = fol && fol->FiredFor() > 0;		// at any enemy in view (the first target of its life)
		const int fr = g_tfFriendlyVictim[g.holder] - g.friendly0;
		const int byFol = fol ? g_tfFriendlyPair[fol->Index()][g.holder] - g.pair0[f1 ? 0 : 1] : 0;		// the fire-through count: shots of the follower that hurt the holder (must be 0)
		Line( "fire", fired && byFol == 0, "follower=%d fired=%d fire-through-by-follower=%d friendly-damage-on-holder-any=%d flips=%d", fol ? fol->Index() : 0, fired ? 1 : 0, byFol, fr, fol ? fol->FollowStats().flips : 0 );
		return;
	}
	if( !strcmp( stage, "easy" ))
	{
		Line( "easy", !f1 && !f2 && g_tfFollowStarts[g.b1] == 0 && g_tfFollowStarts[g.b2] == 0, "t=%.1f difficulty=%d,%d follows=%d,%d starts=%d,%d", t, (int)t1->Difficulty(), (int)t2->Difficulty(), f1, f2, g_tfFollowStarts[g.b1], g_tfFollowStarts[g.b2] );
		return;
	}
	if( !strcmp( stage, "vip" ))
	{
		const bool vip = tf_mode::Active() && tf_mode::Active()->VipIndex() == g.holder;
		Line( "vip", vip && ( f1 != f2 ), "holder-is-vip=%d follows=%d,%d holder-maxspeed=%.1f", vip ? 1 : 0, f1, f2, h->pev->maxspeed );
		return;
	}
	if( !strcmp( stage, "spacing" ))
	{
		const int idx = f1 ? 0 : 1;
		const int mv = fol ? g_tfSpacingMoveBySlot[fol->Index()] - g.spacing0[idx] : -1;
		const bool exempt = fol && fol->SpacingExempt( g.holder );
		const float share = g.secondN ? (float)g.secondOk / g.secondN : 0.0f;
		Line( "spacing", fol && exempt && share >= 0.8f, "follower=%d exempt-holder=%d follower-spacing-moves=%d second-bot-min-gap=%.0f second-bot-at-140u+=%.0f%%", fol ? fol->Index() : 0, exempt ? 1 : 0, mv, g.minSecond, share * 100.0f );
		return;
	}
	ALERT( at_console, "tf_test_botcover: unknown stage %s\n", stage );
}

void TF_Bot_RegisterCoverTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_botcover", Cmd_f );
}
#endif // TF_DEV_TESTS
