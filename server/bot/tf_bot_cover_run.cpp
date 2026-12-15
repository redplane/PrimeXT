/*
tf_bot_cover_run.cpp - Tactical Force P15bb.7: a hard or expert bot follows a shield holder close behind him and fires past him (server side)
The pure rules are in game_shared/bot/tf_bot_cover.cpp. This file reads the world for them: the holders (a bot carrier, the bot VIP or a human with a ballistic shield),
the candidates, the slot behind the holder with its traces, and runs the FollowShield task. Bots are multiplayer only; teams only (no teammates in classic).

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
#include "tf_shield_server.h"
#include "weapons/tf_speed.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_cover_board.h"
#include "bot/tf_bot_steer.h"
#include "bot/tf_bot_nav.h"
#include <math.h>
#include <string.h>

using namespace tf_bot;

#ifdef TF_DEV_TESTS
char g_tfFollowLastWhy[24] = "";		// the last follow end (tf_test_botcover)
int g_tfFollowStarts[33] = {};
int g_tfFollowEnds = 0;
void TF_Bot_CoverTestFrame( float now );
#endif

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;
int g_follower[33] = {};		// holder entity index -> the bot following him
float g_nextUpdate = 0.0f;

bool HolderOf( CBasePlayer *pl, tf_shield::Carry &carry )
{
	tf_shield::Box box;
	int reduction = 0;
	return pl && tf_shield_server::BoxFor( pl, box, reduction, carry );
}

float Flat( const Vector &a, const Vector &b )
{
	const float dx = a.x - b.x, dy = a.y - b.y;
	return sqrtf( dx * dx + dy * dy );
}
}

void tf_bot_cover::Reset( void )
{
	memset( g_follower, 0, sizeof( g_follower ));
	g_nextUpdate = 0.0f;
}

int tf_bot_cover::FollowerOf( int holderEnt )
{
	return ( holderEnt >= 1 && holderEnt < 33 ) ? g_follower[holderEnt] : 0;
}

void tf_bot_cover::Set( int holderEnt, int botEnt )
{
	if( holderEnt >= 1 && holderEnt < 33 )
		g_follower[holderEnt] = botEnt;
}

bool CTfBot::SpacingExempt( int otherEnt ) const
{
	if( otherEnt <= 0 )
		return false;
	return otherEnt == m_followHolder || tf_bot_cover::FollowerOf( m_index ) == otherEnt;		// D8: his own holder, and on a holder bot his own follower
}

bool CTfBot::FollowMissionTask( CBasePlayer *pl )
{
	return m_tasks.Has( TaskId::PlantBomb ) || m_tasks.Has( TaskId::DefuseBomb ) || m_tasks.Has( TaskId::EscapeFromBomb ) || m_wantC4 || HasC4( pl );
}

// D3 from this bot's side: a fight near (a sighting or a hit in the last 3 s by this bot or by a holder bot), an enemy known near the holder (Server notes excluded), the holder advancing
bool CTfBot::FollowActiveNow( CBasePlayer *pl, CBasePlayer *holder, float now ) const
{
	tf_shield::Carry carry;
	const bool has = HolderOf( holder, carry );
	CTfBot *hb = tf_bot_manager::Find( holder->entindex());
	bool fight = now - m_lastSeenAt <= kFollowFightSeen || now - m_hitAt <= kFollowFightSeen;
	if( hb && ( now - hb->m_lastSeenAt <= kFollowFightSeen || now - hb->m_hitAt <= kFollowFightSeen ))
		fight = true;
	bool known = false;
#ifdef TF_DEV_TESTS
	known = m_testKnown;
#endif
	float nearestKnown = 99999.0f;
	for( int i = 0; i < m_mem.Count(); i++ )
	{
		const Entry &e = m_mem.At( i );
		if( e.src == KnowSource::Server || e.src == KnowSource::Bomb || e.src == KnowSource::Radar )
			continue;
		if( now - e.time >= kSpacingKnownFresh )
			continue;
		const float d = Flat( holder->pev->origin, Vector( e.pos.x, e.pos.y, e.pos.z ));
		if( d < nearestKnown )
			nearestKnown = d;
	}
	if( nearestKnown < kFollowKnownNear )
		known = true;
	bool advancing = false;
	if( hb )
	{
		const char *t = hb->TaskName();
		advancing = !strcmp( t, "move" ) || !strcmp( t, "hunt" );
	}
	else
	{
		const Vector v = holder->pev->velocity;
		advancing = v.x * v.x + v.y * v.y > 50.0f * 50.0f && nearestKnown < 2000.0f;
	}
	(void)pl;
	const FollowActiveIn in = { holder->IsAlive(), has, fight, known, advancing };
	return FollowActive( in );
}

bool CTfBot::FollowCandidate( CBasePlayer *pl, CBasePlayer *holder, float now, FollowCand &out )
{
	if( !pl->IsAlive() || Kicking() || m_isVip || pl == holder )
		return false;
	out.ent = m_index;
	out.d = m_difficulty;
	out.alive = true;
	out.teammate = pl->m_tfTeam == holder->m_tfTeam;
	tf_shield::Carry carry;
	out.isHolder = HolderOf( pl, carry );
	out.isVip = m_isVip;
	out.onBombTask = m_tasks.Has( TaskId::PlantBomb ) || m_tasks.Has( TaskId::DefuseBomb ) || m_tasks.Has( TaskId::EscapeFromBomb );
	out.carriesC4 = m_wantC4 || HasC4( pl );
	out.following = m_followHolder != 0;
	out.sinceReleased = now - m_followReleasedAt;
	out.pathLen = 1e9f;
	if( Flat( pl->pev->origin, holder->pev->origin ) <= kRecruitRadius && fabsf( pl->pev->origin.z - holder->pev->origin.z ) < 200.0f && FollowActiveNow( pl, holder, now ))
		out.pathLen = PathCostTo( pl, holder->pev->origin );
	return true;
}

void tf_bot_cover::Update( float now )
{
#ifdef TF_DEV_TESTS
	TF_Bot_CoverTestFrame( now );
#endif
	if( now < g_nextUpdate )
		return;
	g_nextUpdate = now + 0.5f;
	ITfGameMode *mode = tf_mode::Active();
	if( !mode || !mode->HasTeams() || !g_pGameRules || !g_pGameRules->IsMultiplayer())
		return;
	for( int h = 1; h <= gpGlobals->maxClients; h++ )
	{
		CBasePlayer *holder = (CBasePlayer *)UTIL_PlayerByIndex( h );
		if( !holder || !holder->IsPlayer() || !holder->IsAlive())
			continue;
		tf_shield::Carry carry;
		if( !HolderOf( holder, carry ))
			continue;
		const int cur = g_follower[h];
		if( cur )
		{
			CTfBot *fb = tf_bot_manager::Find( cur );
			if( fb && fb->FollowingHolder() == h )
				continue;		// kept while it stays valid (its own checks end it)
			g_follower[h] = 0;
		}
		FollowCand cand[32];
		CTfBot *bots[32];
		int n = 0;
		for( int i = 1; i <= gpGlobals->maxClients && n < 32; i++ )
		{
			CTfBot *b = tf_bot_manager::Find( i );
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !b || !p || !p->IsPlayer() || i == h )
				continue;
			if( b->Difficulty() != Difficulty::Hard && b->Difficulty() != Difficulty::Expert )
				continue;		// D2 / AC4: easy and normal never follow (no path work for them)
			FollowCand c = {};
			if( !b->FollowCandidate( p, holder, now, c ))
				continue;
			cand[n] = c;
			bots[n++] = b;
		}
		const int pick = PickFollower( cand, n );
		if( pick >= 0 )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( bots[pick]->Index());
			bots[pick]->StartFollow( p, holder, now );
		}
	}
}

void CTfBot::StartFollow( CBasePlayer *pl, CBasePlayer *holder, float now )
{
	m_followHolder = holder->entindex();
	m_fs = FollowStat();
	m_fs.holder = m_followHolder;
	m_fs.startAt = now;
	m_followTickAt = now;
	m_followSlotAt = -100.0f;
	m_followPlan = Vector( 0, 0, 0 );
	m_followFlipAt = -100.0f;
	// the first side: the side of his slot that is nearer to the bot
	const Vector toBot = pl->pev->origin - holder->pev->origin;
	const float yr = holder->pev->v_angle.y / kRad2Deg;
	m_followSide = ( toBot.x * sinf( yr ) - toBot.y * cosf( yr )) >= 0.0f ? 1 : -1;
	tf_bot_cover::Set( m_followHolder, m_index );
#ifdef TF_DEV_TESTS
	g_tfFollowStarts[m_index]++;
#endif
	CTfBot *hb = tf_bot_manager::Find( m_followHolder );
	ITfGameMode *mode = tf_mode::Active();
	const char *kind = ( mode && mode->VipIndex() == m_followHolder ) ? "vip" : ( hb ? "bot" : "human" );
	ALERT( at_console, "TFBOT follow start slot=%d holder=%d holder-kind=%s dist=%.0f\n", m_index, m_followHolder, kind, ( pl->pev->origin - holder->pev->origin ).Length());
}

void CTfBot::EndFollow( const char *why, float now )
{
	if( !m_followHolder )
		return;
	ALERT( at_console, "TFBOT follow end slot=%d holder=%d why=%s time=%.1f in-slot=%.1f flips=%d samples=%d good=%d blocked-both=%d/%d\n", m_index, m_followHolder, why, now - m_fs.startAt, m_fs.inSlot, m_fs.flips, m_fs.samples, m_fs.good, m_fs.bothBlocked, m_fs.evals );
#ifdef TF_DEV_TESTS
	snprintf( g_tfFollowLastWhy, sizeof( g_tfFollowLastWhy ), "%s", why );
	g_tfFollowEnds++;
#endif
	if( tf_bot_cover::FollowerOf( m_followHolder ) == m_index )
		tf_bot_cover::Set( m_followHolder, 0 );
	m_followHolder = 0;
	m_followReleasedAt = now;
	m_tasks.Remove( TaskId::FollowShield );
	SetFace( false, 0, Vector( 0, 0, 0 ));
}

void CTfBot::FollowFlipSide( float now, const char *why )
{
	m_followSide = -m_followSide;
	m_followFlipAt = now;
	m_followSlotAt = -100.0f;
	m_fs.flips++;
	if( now - m_followSideLogAt >= 1.0f )
	{
		m_followSideLogAt = now;
		ALERT( at_aiconsole, "TFBOT follow-side slot=%d side=%s why=%s\n", m_index, m_followSide > 0 ? "right" : "left", why );
	}
}

// the slot (D4): behind the holder along the cover direction, a side offset; the first valid of the preferred side, the other side, straight behind, the loose slot
bool CTfBot::FollowSlotNow( CBasePlayer *pl, Vector &slot, Vector &faceAt )
{
	const float now = gpGlobals->time;
	CBasePlayer *holder = m_followHolder ? (CBasePlayer *)UTIL_PlayerByIndex( m_followHolder ) : nullptr;
	if( !holder )
		return false;
	if( now - m_followSlotAt < 0.2f )
	{
		slot = m_followSlot;
		faceAt = m_followFace;
		return true;
	}
	m_followSlotAt = now;
	tf_shield::Carry carry = tf_shield::Carry::None;
	HolderOf( holder, carry );
	float yaw = holder->pev->v_angle.y;
	if( carry != tf_shield::Carry::InHand )
	{
		// the shield is on his back: the cover direction is toward the nearest threat this bot knows (Server notes excluded)
		float best = 99999.0f;
		for( int i = 0; i < m_mem.Count(); i++ )
		{
			const Entry &e = m_mem.At( i );
			if( e.src == KnowSource::Server || e.src == KnowSource::Bomb || e.src == KnowSource::Radar || now - e.time >= kSpacingKnownFresh )
				continue;
			const float d = Flat( holder->pev->origin, Vector( e.pos.x, e.pos.y, e.pos.z ));
			if( d < best )
			{
				best = d;
				yaw = atan2f( e.pos.y - holder->pev->origin.y, e.pos.x - holder->pev->origin.x ) * kRad2Deg;
			}
		}
	}
	const Vec3 hp = { holder->pev->origin.x, holder->pev->origin.y, holder->pev->origin.z };
	const int tries[4][3] = { { m_followSide, 0, 0 }, { -m_followSide, 0, 0 }, { 0, 0, 0 }, { 0, 1, 0 } };		// side, loose
	Vector found = holder->pev->origin;
	int foundSide = 2;
	bool ok = false;
	bool sidesBlocked = true;
	for( int k = 0; k < 4 && !ok; k++ )
	{
		const Vec3 s = tries[k][1] ? FollowSlot( hp, yaw, 0, kFollowLoose, 0.0f ) : FollowSlot( hp, yaw, tries[k][0], kFollowBack, kFollowSide );
		const Vector at( s.x, s.y, s.z );
		// three waist-height lines from the holder to the slot (the follower's 16 u half-width); a hull trace failed on every slope
		bool clear = true;
		const Vector lat( -sinf( yaw / kRad2Deg ), cosf( yaw / kRad2Deg ), 0.0f );
		for( int o = -1; o <= 1 && clear; o++ )
		{
			TraceResult tr;
			UTIL_TraceLine( holder->pev->origin + lat * ( 12.0f * o ), at + lat * ( 12.0f * o ), ignore_monsters, holder->edict(), &tr );
			clear = !tr.fStartSolid && tr.flFraction >= 0.99f;
		}
		if( !clear )
		{
			if( k == 0 ) ALERT( at_aiconsole, "TFBOT follow-dbg slot=%d try=%d clear=0 yaw=%.0f holder=(%.0f %.0f %.0f) at=(%.0f %.0f %.0f)\n", m_index, k, yaw, holder->pev->origin.x, holder->pev->origin.y, holder->pev->origin.z, at.x, at.y, at.z );
			continue;
		}
		TraceResult fl;
		UTIL_TraceLine( at, at - Vector( 0, 0, 36.0f + 24.0f ), ignore_monsters, holder->edict(), &fl );
		if( fl.flFraction >= 1.0f )
		{
			if( k == 0 ) ALERT( at_aiconsole, "TFBOT follow-dbg slot=%d try=%d floor=0 yaw=%.0f at=(%.0f %.0f %.0f)\n", m_index, k, yaw, at.x, at.y, at.z );
			continue;
		}
		found = at;
		foundSide = tries[k][1] ? 2 : tries[k][0];
		ok = true;
		if( k < 2 )
			sidesBlocked = false;
	}
	m_fs.evals++;
	if( sidesBlocked )
	{
		m_fs.bothBlocked++;
		if( now - m_followSideLogAt >= 1.0f )
		{
			m_followSideLogAt = now;
			ALERT( at_aiconsole, "TFBOT follow-side slot=%d side=%s why=blocked\n", m_index, foundSide == 0 ? "behind" : "loose" );
		}
	}
	if( !ok )
		found = Vector( hp.x, hp.y, hp.z );		// nothing valid: stay by the holder
	m_followSideNow = foundSide;
	const float r = yaw / kRad2Deg;
	m_followSlot = found;
	m_followFace = Vector( holder->pev->origin.x + cosf( r ) * 600.0f, holder->pev->origin.y + sinf( r ) * 600.0f, pl->EyePosition().z );
	slot = m_followSlot;
	faceAt = m_followFace;
	return true;
}

// 10 Hz from BrainDecide
void CTfBot::FollowTick( CBasePlayer *pl, float now )
{
	if( !m_followHolder )
	{
		if( m_tasks.Has( TaskId::FollowShield ))
			m_tasks.Remove( TaskId::FollowShield );
		return;
	}
	CBasePlayer *holder = (CBasePlayer *)UTIL_PlayerByIndex( m_followHolder );
	ITfGameMode *mode = tf_mode::Active();
	if( !holder || !holder->IsPlayer() || holder->m_tfTeam != pl->m_tfTeam || !mode || !mode->HasTeams())
	{
		EndFollow( FollowEndName( FollowEnd::HolderLeft ), now );
		return;
	}
	tf_shield::Carry carry;
	const bool has = HolderOf( holder, carry );
	const float dist = ( holder->pev->origin - pl->pev->origin ).Length();
	const bool reachable = fabsf( holder->pev->origin.z - pl->pev->origin.z ) < 200.0f;
	const bool active = FollowActiveNow( pl, holder, now );
	const FollowEnd e = FollowCheck( holder->IsAlive(), has, dist, reachable, active, FollowMissionTask( pl ));
	if( e != FollowEnd::None )
	{
		EndFollow( FollowEndName( e ), now );
		return;
	}
	if( !m_tasks.Has( TaskId::FollowShield ))
		m_tasks.Push( TaskStack::Make( TaskId::FollowShield, m_followHolder ));
	// the stats: time in the slot, and the gap / behind samples (the evidence sampler)
	Vector slot, face;
	const TaskId cur = m_tasks.Current().id;
	const bool excursion = cur == TaskId::SeekCover || cur == TaskId::Retreat || cur == TaskId::ThrowGrenade;		// a reload behind cover, a retreat or a throw is no slot time: left out of the stats
	const float dt = now - m_followTickAt;
	m_followTickAt = now;
	if( !excursion && FollowSlotNow( pl, slot, face ))
	{
		m_fs.total += dt;
		if( Flat( pl->pev->origin, slot ) <= kFollowFightTol )
			m_fs.inSlot += dt;
		const float fyaw = atan2f( face.y - holder->pev->origin.y, face.x - holder->pev->origin.x );
		const Vector toBot = pl->pev->origin - holder->pev->origin;
		const float gap = Flat( pl->pev->origin, holder->pev->origin );
		const bool behind = gap > 1.0f && ( toBot.x * cosf( fyaw ) + toBot.y * sinf( fyaw )) / gap < -0.5f;
		m_fs.samples++;
		if( gap >= 40.0f && gap <= 120.0f && behind )
			m_fs.good++;
		if( now >= m_followGapLogAt )
		{
			m_followGapLogAt = now + 2.0f;
			ALERT( at_aiconsole, "TFBOT follow-gap slot=%d holder=%d gap=%.0f behind=%d slot-dist=%.0f task=%s\n", m_index, m_followHolder, gap, behind ? 1 : 0, Flat( pl->pev->origin, slot ), TaskName());
		}
	}
}

// the FollowShield task
void CTfBot::FollowStep( CBasePlayer *pl, float dt )
{
	Vector slot, face;
	if( !FollowSlotNow( pl, slot, face ))
	{
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	const float d = Flat( pl->pev->origin, slot );
	m_triggerDown = false;
	SetFace( true, 0, face );
	if( d > kFollowDirect )
	{
		if( Flat( slot, m_followPlan ) > 96.0f )
		{
			m_follower.Clear();		// the holder moved on: plan again
			m_followPlan = slot;
		}
		const bool done = WalkTo( pl, slot, dt, false );
		static float s_dbgAt = 0.0f;
		if( gpGlobals->time > s_dbgAt )
		{
			s_dbgAt = gpGlobals->time + 1.0f;
			ALERT( at_aiconsole, "TFBOT follow-dbg slot=%d walk done=%d active=%d d=%.0f vel=%.0f\n", m_index, done ? 1 : 0, m_follower.Active() ? 1 : 0, d, pl->pev->velocity.Length2D());
		}
	}
	else if( d > kFollowStand )
		WalkTo( pl, slot, dt, true );
	else
	{
		Look( pl, face, dt, 1.0f );
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
	}
	SetFace( false, 0, Vector( 0, 0, 0 ));
}

// FightStep: a follower that fights stays within kFollowFightTol of the slot, the view on the target, the shot fired on the way (the FlankStep pattern)
bool CTfBot::FollowKeepSlot( CBasePlayer *pl, unsigned short buttons, const Vector &targetPos, int targetEnt, float dt )
{
	Vector slot, face;
	if( !m_followHolder || m_stand || !FollowSlotNow( pl, slot, face ))
		return false;
	const float d = Flat( pl->pev->origin, slot );
	if( d <= kFollowFightTol )
		return false;
	(void)targetEnt;
	if( d <= 160.0f )
	{
		const float moveYaw = atan2f( slot.y - pl->pev->origin.y, slot.x - pl->pev->origin.x ) * kRad2Deg;
		float fwd, side;
		const float speed = pl->pev->maxspeed > 1.0f ? pl->pev->maxspeed : tf_speed::kBaseMaxSpeed;
		MoveFromDirection( m_viewYaw, moveYaw, speed, fwd, side );
		Send( pl, fwd, side, 0.0f, buttons, dt );
		return true;
	}
	if( Flat( slot, m_followPlan ) > 96.0f )
	{
		m_follower.Clear();
		m_followPlan = slot;
	}
	m_extraButtons = buttons;
	SetFace( true, targetEnt, targetPos );
	WalkTo( pl, slot, dt, false );
	SetFace( false, 0, Vector( 0, 0, 0 ));
	return true;
}
