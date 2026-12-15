/*
tf_bot_spacing_test.cpp - Tactical Force P15bb.5: the live checks of the team spacing of hard and expert bots (test build only)
tf_test_botspacing <stage> ..., every result a line "TFBOTSPACINGTEST stage=<s> ... ok|FAIL". Two teammates (b1, b2) and an enemy (a player of the other team).
  pair <b1> <b2> <enemy>      b1 stays where it is, b2 is put 60 u from it, the enemy (paused, god mode) in view about 800 u away; the bots fight him on their own
  paircheck                   ok when >= 4 s passed, the gap is >= 140 u, both fired at the enemy and spacing was on for both
  easy <b1> <b2> <enemy>      as pair (normal bots expected); easycheck: ok when no spacing line came from them
  exempt <b1> <b2> <enemy>    as pair, b1 holds an exempt task (AnswerHit) for 4 s; exemptcheck: ok when b1 logged no spacing-move and spacing was off for it
  walk <b1> <b2> <node> [enemy]   both walk to the node with an enemy noted near (a Team note, refreshed); walkcheck: the mean gap since the start >= 130 u, both within 160 u of the node
  narrow <b1> <b2> <node> [enemy] as walk; narrowcheck: ok when spacing-narrow was logged and both reached the node
  calm <b1> <b2>              both stand together with nothing known; calmcheck: ok when no spacing-move line for 10 s
tf_dev_bot_spacingstats 1: every 0.5 s one line "TFBOTSPACINGSTAT gap=<u> a=<ent> b=<ent> fight=<0|1>": the smallest gap between two living teammates of which one
is a spacer (hard or expert) with the rule applying (SpacingWould), whether or not the rule is switched on (tf_dev_bot_spacing 0 = the baseline)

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
#include "bot/tf_bot_map.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot_perception.h"
#include "nav/tf_nav_world.h"
#include <string.h>
#include <math.h>
#include <stdarg.h>

using namespace tf_bot;

extern int g_tfSpacingMoveLines;
extern int g_tfSpacingMoveBySlot[33];
extern int g_tfSpacingNarrowLines;
cvar_t tf_dev_bot_spacingstats_cvar = { "tf_dev_bot_spacingstats", "0", 0 };

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;

struct State
{
	char stage[12] = "";
	int b1 = 0, b2 = 0, enemy = 0, node = -1;
	float start = 0.0f, nextSample = 0.0f, nextNote = 0.0f, sumGap = 0.0f;
	int samples = 0, moves0 = 0, narrow0 = 0, slotMoves0[2] = { 0, 0 };
	bool on1 = false, on2 = false, reached1 = false, reached2 = false, spacingSeen1 = false, spacingSeen2 = false, spacingSeenAny = false;
	float minGap = 99999.0f;
} g;

void Line( const char *stage, bool ok, const char *fmt, ... )
{
	char buf[400];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	ALERT( at_console, "TFBOTSPACINGTEST stage=%s %s %s\n", stage, buf, ok ? "ok" : "FAIL" );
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

float Gap( CBasePlayer *a, CBasePlayer *b )
{
	const Vector d = a->pev->origin - b->pev->origin;
	return sqrtf( d.x * d.x + d.y * d.y );
}

// the enemy in the open, in view of b1, as far as fits (800 u down to 300)
// the most open graph node of the map: the smallest of 8 free distances (traces up to 400 u at waist height) is the largest; the same node every run
bool OpenSpot( CBasePlayer *who, Vector &org )
{
	const tf_nav::Graph &gr = tf_nav_world::Graph();
	float best = 0.0f;
	for( int i = 0; i < gr.Count(); i++ )
	{
		const Vector f = tf_bot_map::Floor( i );
		float m = 400.0f;
		for( int k = 0; k < 8 && m > best; k++ )
		{
			const float r = k * 45.0f / kRad2Deg;
			TraceResult tr;
			UTIL_TraceLine( f + Vector( 0, 0, 36 ), f + Vector( 0, 0, 36 ) + Vector( cosf( r ), sinf( r ), 0 ) * 400.0f, ignore_monsters, nullptr, &tr );
			m = fminf( m, tr.flFraction * 400.0f );
		}
		Vector o;
		if( m > best && FloorSpot( f, who, o ))
		{
			best = m;
			org = o;
		}
	}
	return best > 200.0f;
}

bool PlaceEnemy( CBasePlayer *b1, CBasePlayer *en, float &yawToEnemy )
{
	const Vector eye = b1->pev->origin + b1->pev->view_ofs;
	for( float dist = 800.0f; dist >= 300.0f; dist -= 100.0f )
		for( int k = 0; k < 72; k++ )
		{
			const float r = k * 5.0f / kRad2Deg;
			Vector o;
			if( !FloorSpot( b1->pev->origin + Vector( cosf( r ), sinf( r ), 0 ) * dist, en, o ))
				continue;
			bool clear = true;
			const float zs[3] = { 28.0f, 0.0f, -30.0f };
			for( int z = 0; z < 3 && clear; z++ )
			{
				TraceResult tr;
				UTIL_TraceLine( eye, o + Vector( 0, 0, zs[z] ), ignore_monsters, b1->edict(), &tr );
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

bool PlaceMate( CBasePlayer *b1, CBasePlayer *b2, float yawToEnemy, float apart )
{
	for( int k = 0; k < 8; k++ )
	{
		const float r = ( yawToEnemy + 90.0f + k * 45.0f ) / kRad2Deg;
		Vector o;
		if( !FloorSpot( b1->pev->origin + Vector( cosf( r ), sinf( r ), 0 ) * apart, b2, o ))
			continue;
		UTIL_SetOrigin( b2, o );
		return true;
	}
	return false;
}

void Ready( CBasePlayer *p, bool paused )
{
	p->pev->health = 1000.0f;
	p->pev->flags |= FL_GODMODE;
	CTfBot *t = tf_bot_manager::Find( p->entindex());
	if( t )
	{
		t->ClearKnowledge();
		t->TestForceKnown( false );
		t->SetPaused( paused );
		t->SetStand( false );
		t->SetDuck( false );
	}
}

// a graph node in a narrow place (the smallest free width over four axes, two 128 u traces each, between 60 and 100 u) 500 to 1500 u from the point: a doorway
int FindNarrowNode( const Vector &fromPos, int who, bool narrow )
{
	const tf_nav::Graph &gr = tf_nav_world::Graph();
	int best = -1;
	float bestD = 99999.0f;
	for( int i = 0; i < gr.Count(); i++ )
	{
		const Vector f = tf_bot_map::Floor( i );
		const float d = ( f - fromPos ).Length2D();
		if( d < 300.0f || d > 2500.0f || d >= bestD || fabsf( f.z - fromPos.z ) > 120.0f )
			continue;
		float w = 9999.0f;
		for( int k = 0; k < 4; k++ )
		{
			const float r = k * 45.0f / kRad2Deg;
			float sum = 0.0f;
			for( int sg = -1; sg <= 1; sg += 2 )
			{
				TraceResult tr;
				UTIL_TraceLine( f + Vector( 0, 0, 36 ), f + Vector( 0, 0, 36 ) + Vector( cosf( r ), sinf( r ), 0 ) * 128.0f * (float)sg, ignore_monsters, nullptr, &tr );
				sum += tr.flFraction * 128.0f;
			}
			if( sum < w )
				w = sum;
		}
		if( narrow ? ( w >= 60.0f && w < 100.0f ) : ( w > 200.0f && d > 800.0f && d < 1400.0f ))
		{
			CTfBot *probe = tf_bot_manager::Find( who );
			const int from = tf_nav_world::NearestReachableNode( fromPos, tf_bot_nav::kMask, probe ? probe->Edict() : nullptr );
			if( from < 0 || tf_bot_nav::Component( from ) != tf_bot_nav::Component( i ) || tf_bot_nav::Component( i ) < 0 )
				continue;
			best = i;
			bestD = d;
		}
	}
	return best;
}

// every other living player is put far from the pair (out of its sight), so only b1 and b2 are teammates in the way
void Park( CBasePlayer *b1, CBasePlayer *b2, CBasePlayer *en )
{
	Vector taken[33];
	int nTaken = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *o = Pl( i );
		if( !o || !o->IsAlive() || o == b1 || o == b2 || o == en || i == 1 )
			continue;
		bool done = false;
		for( float dist = 1600.0f; dist >= 1000.0f && !done; dist -= 200.0f )
			for( int k = 0; k < 72 && !done; k++ )
			{
				const float r = k * 5.0f / kRad2Deg;
				Vector org;
				if( !FloorSpot( b1->pev->origin + Vector( cosf( r ), sinf( r ), 0 ) * dist, o, org ))
					continue;
				TraceResult tr;
				UTIL_TraceLine( b1->pev->origin, org, ignore_monsters, nullptr, &tr );
				if( tr.flFraction >= 1.0f )
					continue;		// hidden from the pair only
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

bool Args( CBasePlayer *&b1, CBasePlayer *&b2, CBasePlayer *&en, bool needEnemy, const char *stage )
{
	b1 = Pl( atoi( CMD_ARGV( 2 )));
	b2 = Pl( atoi( CMD_ARGV( 3 )));
	en = needEnemy ? Pl( atoi( CMD_ARGV( 4 ))) : nullptr;
	if( !b1 || !b2 || b1 == b2 || !b1->IsAlive() || !b2->IsAlive() || ( needEnemy && ( !en || !en->IsAlive())))
	{
		Line( stage, false, "need living players" );
		return false;
	}
	if( !tf_bot_manager::Find( b1->entindex()) || !tf_bot_manager::Find( b2->entindex()))
	{
		Line( stage, false, "b1 and b2 must be bots" );
		return false;
	}
	if( b1->m_tfTeam != b2->m_tfTeam || ( needEnemy && en->m_tfTeam == b1->m_tfTeam ))
	{
		Line( stage, false, "b1 %d and b2 %d must be teammates and the enemy %d of the other team", b1->entindex(), b2->entindex(), en ? en->entindex() : 0 );
		return false;
	}
	return true;
}

void Begin( const char *stage, CBasePlayer *b1, CBasePlayer *b2, int enemy )
{
	snprintf( g.stage, sizeof( g.stage ), "%s", stage );
	g.b1 = b1->entindex();
	g.b2 = b2->entindex();
	g.enemy = enemy;
	g.start = gpGlobals->time;
	g.nextSample = g.start;
	g.samples = 0;
	g.sumGap = 0.0f;
	g.minGap = 99999.0f;
	g.moves0 = g_tfSpacingMoveLines;
	g.narrow0 = g_tfSpacingNarrowLines;
	g.slotMoves0[0] = g_tfSpacingMoveBySlot[g.b1];
	g.slotMoves0[1] = g_tfSpacingMoveBySlot[g.b2];
	g.on1 = g.on2 = g.reached1 = g.reached2 = g.spacingSeen1 = g.spacingSeen2 = false;
}

void Cmd_f( void )
{
	if( CMD_ARGC() < 2 )
	{
		ALERT( at_console, "usage: tf_test_botspacing pair|easy|exempt <b1> <b2> <enemy> | walk|narrow <b1> <b2> <node> [enemy] | calm <b1> <b2> | <stage>check\n" );
		return;
	}
	const char *stage = CMD_ARGV( 1 );
	CBasePlayer *b1, *b2, *en;
	const bool isPair = !strcmp( stage, "pair" ) || !strcmp( stage, "easy" ) || !strcmp( stage, "exempt" );
	if( isPair )
	{
		if( !Args( b1, b2, en, true, stage ))
			return;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
			if( i != b1->entindex() && i != b2->entindex())
				if( CTfBot *ob = tf_bot_manager::Find( i ))
					ob->SetPaused( true );
		Ready( b1, false );
		Ready( b2, false );
		Ready( en, true );
		en->pev->flags &= ~FL_NOTARGET;
		float yaw = 0.0f;
		Vector openAt;
		if( OpenSpot( b1, openAt ))
		{
			UTIL_SetOrigin( b1, openAt );		// fixed placement in the widest open area of the map (the same spot every run)
			b1->pev->velocity = g_vecZero;
		}
		if( !PlaceEnemy( b1, en, yaw ) || !PlaceMate( b1, b2, yaw, 60.0f ))
		{
			Line( stage, false, "no open ground for the pair" );
			return;
		}
		b1->pev->velocity = b2->pev->velocity = en->pev->velocity = g_vecZero;
		Face( b1, yaw );
		Face( b2, yaw );
		Face( en, yaw + 180.0f );
		Park( b1, b2, en );
		Begin( stage, b1, b2, en->entindex());
		Line( stage, true, "started bots=%d,%d enemy=%d difficulty=%s,%s gap=%.0f enemy-dist=%.0f", g.b1, g.b2, g.enemy, tf_bot_manager::Find( g.b1 )->Difficulty() >= Difficulty::Hard ? "spacer" : "plain", tf_bot_manager::Find( g.b2 )->Difficulty() >= Difficulty::Hard ? "spacer" : "plain", Gap( b1, b2 ), Gap( b1, en ));
		return;
	}
	if( !strcmp( stage, "walk" ) || !strcmp( stage, "narrow" ) || !strcmp( stage, "calm" ))
	{
		const bool calm = !strcmp( stage, "calm" );
		CBasePlayer *c1 = Pl( atoi( CMD_ARGV( 2 ))), *c2 = Pl( atoi( CMD_ARGV( 3 )));
		int node = calm ? -1 : atoi( CMD_ARGV( 4 ));
		if( !calm && node < 0 && c1 )
			node = FindNarrowNode( c1->pev->origin, c1->entindex(), !strcmp( stage, "narrow" ));		// node -1: narrow = the nearest doorway, walk = an open node 800 to 1500 u away
		CBasePlayer *foe = ( !calm && CMD_ARGC() > 5 ) ? Pl( atoi( CMD_ARGV( 5 ))) : nullptr;
		if( !c1 || !c2 || !tf_bot_manager::Find( c1->entindex()) || !tf_bot_manager::Find( c2->entindex()) || c1->m_tfTeam != c2->m_tfTeam )
		{
			Line( stage, false, "need two living teammate bots" );
			return;
		}
		if( !calm && ( node < 0 || node >= tf_nav_world::Graph().Count()))
		{
			Line( stage, false, "no node %d", node );
			return;
		}
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
			if( i != c1->entindex() && i != c2->entindex())
				if( CTfBot *ob = tf_bot_manager::Find( i ))
					ob->SetPaused( true );
		Ready( c1, false );
		Ready( c2, false );
		if( !PlaceMate( c1, c2, 0.0f, 60.0f ))
		{
			Line( stage, false, "no room for the pair" );
			return;
		}
		Park( c1, c2, foe );
		if( !calm )
		{
			tf_bot_manager::Find( c1->entindex())->TestForceKnown( true );
			tf_bot_manager::Find( c2->entindex())->TestForceKnown( true );
		}
		Begin( stage, c1, c2, foe ? foe->entindex() : 0 );
		g.node = node;
		if( !calm )
		{
			if( !tf_bot_manager::Find( g.b1 )->OrderGoto( node ) || !tf_bot_manager::Find( g.b2 )->OrderGoto( node ))
			{
				g.stage[0] = 0;
				Line( stage, false, "node %d is not reachable from the pair", node );
				return;
			}
		}
		Line( stage, true, "started bots=%d,%d node=%d", g.b1, g.b2, node );
		return;
	}
	if( !strcmp( stage, "cam" ) )
	{
		// cam <b1> <b2> [height]: the host (noclip) straight above the middle of the pair, looking down (the evidence screenshots)
		CBasePlayer *c1 = Pl( atoi( CMD_ARGV( 2 ))), *c2 = Pl( atoi( CMD_ARGV( 3 ))), *host = Pl( 1 );
		if( !c1 || !c2 || !host )
		{
			Line( stage, false, "need two players" );
			return;
		}
		// behind and above the pair, looking along the way they face (the enemy): both bots side by side in the picture
		float back = CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 330.0f;
		const float h = CMD_ARGC() > 5 ? (float)atof( CMD_ARGV( 5 )) : 160.0f;
		const Vector mid = ( c1->pev->origin + c2->pev->origin ) * 0.5f;
		const float yaw = c1->pev->angles.y;
		const Vector fwd( cosf( yaw / kRad2Deg ), sinf( yaw / kRad2Deg ), 0.0f );
		TraceResult bt;
		UTIL_TraceLine( mid + Vector( 0, 0, 40 ), mid + Vector( 0, 0, 40 + h ) - fwd * back, ignore_monsters, host->edict(), &bt );
		const Vector pos = bt.flFraction < 1.0f ? bt.vecEndPos + fwd * 16.0f - Vector( 0, 0, 8 ) : mid + Vector( 0, 0, 40 + h ) - fwd * back;
		const Vector d = mid - pos;
		const float pitch = atan2f( -d.z, sqrtf( d.x * d.x + d.y * d.y ) + 1.0f ) * kRad2Deg;
		UTIL_SetOrigin( host, pos );
		host->pev->velocity = g_vecZero;
		host->pev->v_angle = Vector( pitch, yaw, 0.0f );
		host->pev->angles = Vector( pitch / 3.0f, yaw, 0.0f );
		host->pev->punchangle = g_vecZero;
		host->pev->fixangle = 1;
		Line( stage, true, "back=%.0f height=%.0f pitch=%.0f gap=%.0f", back, h, pitch, Gap( c1, c2 ));
		return;
	}
	const bool check = strstr( stage, "check" ) != nullptr;
	if( !check || !g.stage[0] )
	{
		ALERT( at_console, "tf_test_botspacing: unknown stage %s\n", stage );
		return;
	}
	CBasePlayer *p1 = Pl( g.b1 ), *p2 = Pl( g.b2 );
	if( !p1 || !p2 )
		return;
	const float t = gpGlobals->time - g.start;
	const float gap = Gap( p1, p2 );
	const float mean = g.samples ? g.sumGap / g.samples : gap;
	CTfBot *t1 = tf_bot_manager::Find( g.b1 ), *t2 = tf_bot_manager::Find( g.b2 );
	if( !strcmp( stage, "paircheck" ))
	{
		const bool ok = t >= 4.0f && gap >= 140.0f && t1 && t2 && t1->FiredFor() == g.enemy && t2->FiredFor() == g.enemy && g.spacingSeen1 && g.spacingSeen2;
		Line( "pair", ok, "t=%.1f gap=%.0f min=%.0f mean=%.0f fired=%d,%d spacing-on=%d,%d moves=%d", t, gap, g.minGap, mean, t1 ? ( t1->FiredFor() == g.enemy ) : 0, t2 ? ( t2->FiredFor() == g.enemy ) : 0, g.spacingSeen1, g.spacingSeen2, g_tfSpacingMoveLines - g.moves0 );
	}
	else if( !strcmp( stage, "easycheck" ))
		Line( "easy", t >= 4.0f && g_tfSpacingMoveBySlot[g.b1] == g.slotMoves0[0] && g_tfSpacingMoveBySlot[g.b2] == g.slotMoves0[1] && !g.spacingSeenAny, "t=%.1f gap=%.0f moves=%d,%d spacing-ever-on=%d", t, gap, g_tfSpacingMoveBySlot[g.b1] - g.slotMoves0[0], g_tfSpacingMoveBySlot[g.b2] - g.slotMoves0[1], g.spacingSeenAny );
	else if( !strcmp( stage, "exemptcheck" ))
		Line( "exempt", t >= 4.0f && g_tfSpacingMoveBySlot[g.b1] == g.slotMoves0[0] && !g.spacingSeen1, "t=%.1f b1-moves=%d b1-spacing-ever-on=%d (b2 moves %d)", t, g_tfSpacingMoveBySlot[g.b1] - g.slotMoves0[0], g.spacingSeen1, g_tfSpacingMoveBySlot[g.b2] - g.slotMoves0[1] );
	else if( !strcmp( stage, "walkcheck" ) || !strcmp( stage, "narrowcheck" ))
	{
		const bool narrow = stage[0] == 'n';
		bool ok = g.reached1 && g.reached2 && mean >= 130.0f;
		if( narrow )
			ok = g.reached1 && g.reached2 && g_tfSpacingNarrowLines > g.narrow0;
		Line( narrow ? "narrow" : "walk", ok, "t=%.1f mean-gap=%.0f min-gap=%.0f reached=%d,%d narrow-lines=%d moves=%d samples=%d", t, mean, g.minGap, g.reached1, g.reached2, g_tfSpacingNarrowLines - g.narrow0, g_tfSpacingMoveLines - g.moves0, g.samples );
	}
	else if( !strcmp( stage, "calmcheck" ))
		Line( "calm", t >= 10.0f && g_tfSpacingMoveLines == g.moves0, "t=%.1f moves=%d spacing-ever-on=%d", t, g_tfSpacingMoveLines - g.moves0, g.spacingSeenAny );
}
}

// every server frame (from tf_bot_manager::Frame): the running stage's samples and the gap statistics
void TF_Bot_SpacingStatsFrame( void )
{
	const float now = gpGlobals->time;
	if( g.stage[0] && now >= g.nextSample )
	{
		g.nextSample = now + 0.25f;
		CBasePlayer *p1 = Pl( g.b1 ), *p2 = Pl( g.b2 );
		CTfBot *t1 = tf_bot_manager::Find( g.b1 ), *t2 = tf_bot_manager::Find( g.b2 );
		if( p1 && p2 && t1 && t2 )
		{
			const float gp = Gap( p1, p2 );
			g.sumGap += gp;
			g.samples++;
			if( gp < g.minGap ) g.minGap = gp;
			g.spacingSeen1 = g.spacingSeen1 || t1->SpacingOn();
			g.spacingSeen2 = g.spacingSeen2 || t2->SpacingOn();
			g.spacingSeenAny = g.spacingSeenAny || t1->SpacingOn() || t2->SpacingOn();
			if( g.node >= 0 && ( !strcmp( g.stage, "walk" ) || !strcmp( g.stage, "narrow" )))
			{
				const Vector fl = tf_bot_map::Floor( g.node );
				g.reached1 = g.reached1 || ( p1->pev->origin - fl ).Length2D() < 160.0f;
				g.reached2 = g.reached2 || ( p2->pev->origin - fl ).Length2D() < 160.0f;
				if( now >= g.nextNote )
				{
					g.nextNote = now + 2.0f;		// the brain's own hunts and covers are not part of the stage: the order is given again until the bot is there
					if( !g.reached1 ) t1->OrderGoto( g.node );
					if( !g.reached2 ) t2->OrderGoto( g.node );
				}
			}
			if( !strcmp( g.stage, "exempt" ) )
				t1->TestPushTask( TaskId::AnswerHit );
		}
	}
	static float nextStat = 0.0f;
	if( tf_dev_bot_spacingstats_cvar.value == 0.0f || now < nextStat )
		return;
	nextStat = now + 0.5f;
	float best = 99999.0f;
	int ba = 0, bb = 0;
	bool fightPair = false;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *a = Pl( i );
		CTfBot *ta = a ? tf_bot_manager::Find( i ) : nullptr;
		if( !a || !ta || !a->IsAlive() || !SpacerDifficulty( ta->Difficulty()) || !ta->SpacingWould())
			continue;
		for( int j = 1; j <= gpGlobals->maxClients; j++ )
		{
			CBasePlayer *b = Pl( j );
			if( j == i || !b || !b->IsAlive() || b->m_tfTeam != a->m_tfTeam || !tf_bot_manager::Find( j ))		// bots only: the host stands at the spawn
				continue;
			const float gp = Gap( a, b );
			if( gp < best )
			{
				best = gp;
				ba = i;
				bb = j;
				fightPair = true;
			}
		}
	}
	if( fightPair )
		ALERT( at_console, "TFBOTSPACINGSTAT gap=%.0f a=%d b=%d spacing=%d\n", best, ba, bb, tf_bot_manager::Find( ba ) && tf_bot_manager::Find( ba )->SpacingOn() ? 1 : 0 );
}

void TF_Bot_RegisterSpacingTest( void )
{
	CVAR_REGISTER( &tf_dev_bot_spacingstats_cvar );
	g_engfuncs.pfnAddServerCommand( "tf_test_botspacing", Cmd_f );
}
#endif // TF_DEV_TESTS
