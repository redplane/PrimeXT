/*
tf_bot_spacing_run.cpp - Tactical Force P15bb.5: hard and expert bots keep apart in a fight (server side)
The pure rules are in game_shared/bot/tf_bot_spacing.cpp. This file reads the world for them: the living teammates, the free width at the bot, the tasks that
are exempt, and the traces that keep a step aside from leading off a ledge or into a wall. Bots are multiplayer only; teams only (no teammates in classic).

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
#include "weapons/tf_speed.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_combat.h"
#include "bot/tf_bot_steer.h"
#include "bot/tf_bot_team.h"
#include <math.h>
#include <string.h>

using namespace tf_bot;

#ifdef TF_DEV_TESTS
extern cvar_t tf_dev_bot_spacing_cvar;
int g_tfSpacingMoveLines = 0;		// every spacing-move line logged (the tf_test_botspacing stages count them)
int g_tfSpacingMoveBySlot[33] = {};
int g_tfSpacingNarrowLines = 0;
#endif

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;
}

int CTfBot::SpacingMates( CBasePlayer *pl, Mate *out, int max ) const
{
	ITfGameMode *mode = tf_mode::Active();
	if( !mode || !mode->HasTeams())
		return 0;
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients && n < max; i++ )
	{
		CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !o || o == pl || !o->IsPlayer() || !o->IsAlive() || o->m_tfTeam != pl->m_tfTeam )
			continue;
		const CTfBot *ob = tf_bot_manager::Find( i );
		out[n].pos = Vec3{ o->pev->origin.x, o->pev->origin.y, o->pev->origin.z };
		out[n].ent = i;
		out[n].exempt = SpacingExempt( i );
		out[n].spacer = ob && SpacerDifficulty( ob->Difficulty());
		out[n].waiting = ob && ob->SpacingHolding();
		n++;
	}
	return n;
}

// a step of 32 u that does not meet a wall and ends over a floor (never off a ledge)
bool CTfBot::SpacingStepClear( CBasePlayer *pl, float yaw ) const
{
	const float r = yaw / kRad2Deg;
	const Vector dir( cosf( r ), sinf( r ), 0.0f );
	const Vector from = pl->pev->origin + Vector( 0, 0, 2.0f );
	TraceResult tr;
	UTIL_TraceHull( from, from + dir * 32.0f, dont_ignore_monsters, ( pl->pev->flags & FL_DUCKING ) ? head_hull : human_hull, pl->edict(), &tr );
	if( tr.flFraction < 0.65f || tr.fStartSolid )		// at least 21 of the 32 u free (the same room the P15bb.1 sidestep asks for)
		return false;
	TraceResult fl;
	UTIL_TraceLine( tr.vecEndPos, tr.vecEndPos - Vector( 0, 0, 36.0f + 24.0f ), ignore_monsters, pl->edict(), &fl );
	return fl.flFraction < 1.0f;
}

bool CTfBot::SpacingNodeTaken( CBasePlayer *pl, const Vector &floor ) const
{
	if( !m_spacingBase )
		return false;
	Mate mates[32];
	const int n = SpacingMates( pl, mates, 32 );
	for( int i = 0; i < n; i++ )
	{
		if( mates[i].exempt )
			continue;
		const float dx = mates[i].pos.x - floor.x, dy = mates[i].pos.y - floor.y;
		if( sqrtf( dx * dx + dy * dy ) < kSpacingDist )
			return true;
	}
	return false;
}

// 10 Hz: does the rule apply now, and how wide is the gap it asks for
void CTfBot::SpacingTick( CBasePlayer *pl, float now )
{
	ITfGameMode *mode = tf_mode::Active();
	const bool teams = mode && mode->HasTeams();
	bool enabled = true;
#ifdef TF_DEV_TESTS
	enabled = tf_dev_bot_spacing_cvar.value != 0.0f;		// the evidence baseline: the rule off, the state still computed
#endif
	const TaskId cur = m_tasks.Current().id;
	const bool exempt = cur == TaskId::PlantBomb || cur == TaskId::DefuseBomb || cur == TaskId::EscapeFromBomb || cur == TaskId::ThrowGrenade || cur == TaskId::Retreat || cur == TaskId::PickupItem || cur == TaskId::AnswerHit;
	const bool ladderSwim = pl->pev->movetype == MOVETYPE_FLY || pl->pev->waterlevel >= 2;
	bool knownNear = false;
#ifdef TF_DEV_TESTS
	knownNear = m_testKnown;		// the stages force "an enemy is known nearby" without making the bot hunt him
#endif
	for( int i = 0; i < m_mem.Count() && !knownNear; i++ )
	{
		const Entry &e = m_mem.At( i );
		if( e.src == KnowSource::Server || e.src == KnowSource::Bomb || e.src == KnowSource::Radar )
			continue;
		if( now - e.time >= kSpacingKnownFresh )
			continue;
		const float dx = e.pos.x - pl->pev->origin.x, dy = e.pos.y - pl->pev->origin.y, dz = e.pos.z - pl->pev->origin.z;
		if( sqrtf( dx * dx + dy * dy + dz * dz ) < kSpacingEnemyNear )
			knownNear = true;
	}
	SpacingActiveIn in = { m_difficulty, cur == TaskId::FightEnemy, now - m_lastSeenAt, now - m_hitAt, knownNear, false, false };
	const bool fight = in.fightTask || in.sinceSeen <= kSpacingFightSeen || in.sinceHit <= kSpacingFightHit;
	const bool base = teams && SpacingActive( in );
	in.exemptTask = exempt;
	in.onLadderOrSwim = ladderSwim;
	const bool would = teams && SpacingActive( in );
	m_spaceWould = would;
	m_spacingBase = base && enabled;
	const bool on = would && enabled;
	if( on != m_spacingOn )
	{
		m_spacingOn = on;
		m_spaceWhy = fight ? "fight" : ( knownNear ? "known" : "calm" );
		ALERT( at_aiconsole, "TFBOT spacing slot=%d %s why=%s\n", m_index, on ? "on" : "off", on ? m_spaceWhy : ( exempt ? "exempt" : ( ladderSwim ? "ladder" : "calm" )));
		if( !on )
		{
			m_slideLeft = 0.0f;
			memset( m_spaceWait, 0, sizeof( m_spaceWait ));
		}
	}
	if( !m_spacingBase )
	{
		m_spaceRadius = kSpacingDist;
		return;
	}
	// the free width: two horizontal traces at waist height, perpendicular to the walk (or the view when standing), at most 128 u each
	const Vector vel = pl->pev->velocity;
	const float yaw = ( vel.x * vel.x + vel.y * vel.y > 400.0f ) ? atan2f( vel.y, vel.x ) : m_viewYaw / kRad2Deg;
	float width = 0.0f;
	for( int sg = -1; sg <= 1; sg += 2 )
	{
		const float a = yaw + sg * 3.14159265f * 0.5f;
		TraceResult tr;
		UTIL_TraceLine( pl->pev->origin, pl->pev->origin + Vector( cosf( a ), sinf( a ), 0.0f ) * 128.0f, ignore_monsters, pl->edict(), &tr );
		width += tr.flFraction * 128.0f;
	}
	m_spaceWidth = width;
	const int link = now - m_spaceLinkAt < 0.3f ? m_spaceLink : 0;
	m_spaceRadius = SpacingRadius( width, link );
	if( m_spacingOn && m_spaceRadius < kSpacingDist && now - m_spaceNarrowAt >= 3.0f )
	{
		m_spaceNarrowAt = now;
#ifdef TF_DEV_TESTS
		g_tfSpacingNarrowLines++;
#endif
		ALERT( at_aiconsole, "TFBOT spacing-narrow slot=%d width=%.0f link=%d\n", m_index, width, link );
	}
}

// a walking bot: a teammate too close ahead -> wait (at most 1.5 s per mate), beside -> step away
void CTfBot::SpacingWalkInput( CBasePlayer *pl, float moveYaw, float speed, float dt, float &fwd, float &side )
{
	m_spaceLinkAt = gpGlobals->time;
	if( !m_spacingOn )
		return;
	// never make a bot stuck: no wait and no step aside in a narrow place, while the path is blocked (a stuck nudge or a strafe is running) or on a non-walking link
	if( m_spaceRadius < kSpacingDist || m_stuckSteps > 0 || gpGlobals->time < m_strafeUntil )
		return;
	Mate mates[32];
	float waited[32];
	const int n = SpacingMates( pl, mates, 32 );
	if( n == 0 )
		return;
	for( int i = 0; i < n; i++ )
		waited[i] = m_spaceWait[mates[i].ent];
	const bool leads = m_role == Role::Carry || m_isVip;
	const Vec3 self = Vec3{ pl->pev->origin.x, pl->pev->origin.y, pl->pev->origin.z };
	const SpacingWalkIn in = { self, moveYaw, pl->entindex(), m_spaceRadius, mates, n, waited, leads };
	const SpacingWalkOut o = SpacingWalk( in );
	const float rad = moveYaw / kRad2Deg;
	const float dx = cosf( rad ), dy = sinf( rad );
	for( int i = 0; i < n; i++ )
	{
		const float fx = mates[i].pos.x - self.x, fy = mates[i].pos.y - self.y;
		const float len = sqrtf( fx * fx + fy * fy );
		const bool aheadInside = len < m_spaceRadius && len > 1.0f && ( fx * dx + fy * dy ) / len > 0.7f;
		if( !aheadInside )
			m_spaceWait[mates[i].ent] = 0.0f;		// he left the way: the wait starts afresh
	}
	const char *mode = nullptr;
	int mate = 0;
	float gap = 0.0f;
	if( o.waitFwd && o.waitOn >= 0 )
	{
		mate = mates[o.waitOn].ent;
		m_spaceWait[mate] += dt;
		m_spaceHoldAt = gpGlobals->time;
		m_spaceWaitAt = gpGlobals->time;
		fwd = 0.0f;
		side = 0.0f;
		mode = "wait";
		gap = sqrtf(( mates[o.waitOn].pos.x - self.x ) * ( mates[o.waitOn].pos.x - self.x ) + ( mates[o.waitOn].pos.y - self.y ) * ( mates[o.waitOn].pos.y - self.y ));
	}
	else if( o.lateral != 0.0f )
	{
		const float yaw = moveYaw - 90.0f * ( o.lateral > 0.0f ? 1.0f : -1.0f );		// right of the walk when lateral > 0
		if( SpacingStepClear( pl, yaw ))
		{
			side += o.lateral * 0.35f * speed;
			m_spaceHoldAt = gpGlobals->time;
			side = side > speed ? speed : ( side < -speed ? -speed : side );
			const int idx = NearestTooClose( self, m_spaceRadius, mates, n );
			if( idx >= 0 )
			{
				mate = mates[idx].ent;
				gap = sqrtf(( mates[idx].pos.x - self.x ) * ( mates[idx].pos.x - self.x ) + ( mates[idx].pos.y - self.y ) * ( mates[idx].pos.y - self.y ));
			}
			mode = "side";
		}
	}
	if( mode && gpGlobals->time - m_spaceLogAt >= 1.0f )
	{
		m_spaceLogAt = gpGlobals->time;
#ifdef TF_DEV_TESTS
		g_tfSpacingMoveLines++;
#endif
#ifdef TF_DEV_TESTS
		if( m_index > 0 && m_index < 33 ) g_tfSpacingMoveBySlot[m_index]++;
#endif
		ALERT( at_console, "TFBOT spacing-move slot=%d mate=%d gap=%.0f mode=%s radius=%.0f\n", m_index, mate, gap, mode, m_spaceRadius );
	}
}

// a standing, fighting bot: slide apart from a teammate too close, between shots (at once when closer than 96 u)
bool CTfBot::SpacingSlideStep( CBasePlayer *pl, const Vector &aim, bool attacking, bool burstWait, float dt )
{
	const float now = gpGlobals->time;
	if( !m_spacingOn || m_stand )
	{
		if( m_stand && m_spacingOn && now - m_spaceLogAt > 2.0f )
		{
			m_spaceLogAt = now;
			ALERT( at_aiconsole, "TFBOT spacing-slide-skip slot=%d why=stand\n", m_index );
		}
		m_slideLeft = 0.0f;
		return false;
	}
	const float speed = pl->pev->maxspeed > 1.0f ? pl->pev->maxspeed : tf_speed::kBaseMaxSpeed;
	if( m_slideLeft > 0.0f )
	{
		const bool blocked = !SpacingStepClear( pl, m_slideYaw );
		if(( attacking && !m_slideUrgent ) || blocked )
		{
			ALERT( at_aiconsole, "TFBOT spacing-slide-end slot=%d why=%s left=%.2f\n", m_index, blocked ? "blocked" : "shooting", m_slideLeft );
			m_slideLeft = 0.0f;
			return false;
		}
	}
	else
	{
		if( now - m_slideAt < kSpacingSlideGap * 0.375f )
			return false;
		Mate mates[32];
		const int n = SpacingMates( pl, mates, 32 );
		if( n == 0 )
			return false;
		const Vec3 self = Vec3{ pl->pev->origin.x, pl->pev->origin.y, pl->pev->origin.z };
		const int idx = NearestTooClose( self, m_spaceRadius, mates, n );
		if( idx < 0 )
			return false;
		const float gx = mates[idx].pos.x - self.x, gy = mates[idx].pos.y - self.y;
		const float gap = sqrtf( gx * gx + gy * gy );
		const bool urgent = gap < kSpacingOverlap;
		if( now - m_slideAt < ( gap < kSpacingUrgent ? kSpacingSlideGap * 0.375f : kSpacingSlideGap ))
			return false;
		if(( attacking || burstWait ) && !urgent )
			return false;		// P15bb.5: never mid-shot and never in a burst pause (moving would stop the accuracy recovering): the hit share first
		Vec3 dir;
		float need = 0.0f;
		if( !SpacingSlide( self, Vec3{ aim.x, aim.y, aim.z }, m_spaceRadius, mates, n, dir, need ) || need < 8.0f )
		{
			ALERT( at_aiconsole, "TFBOT spacing-slide-skip slot=%d why=need gap=%.0f need=%.0f\n", m_index, gap, need );
			return false;
		}
		float yaw = atan2f( dir.y, dir.x ) * kRad2Deg;
		m_slideAt = now;
		if( !SpacingStepClear( pl, yaw ))
			yaw = atan2f( -gy, -gx ) * kRad2Deg;		// the side is blocked: straight away from the nearest mate (never toward him)
		if( !SpacingStepClear( pl, yaw ))
		{
			ALERT( at_aiconsole, "TFBOT spacing-slide-skip slot=%d why=no-room gap=%.0f\n", m_index, gap );
			return false;
		}
		m_slideYaw = yaw;
		m_slideLeft = need / ( 0.5f * speed );
		m_slideUrgent = urgent;
#ifdef TF_DEV_TESTS
		g_tfSpacingMoveLines++;
		if( m_index > 0 && m_index < 33 ) g_tfSpacingMoveBySlot[m_index]++;
#endif
		ALERT( at_console, "TFBOT spacing-move slot=%d mate=%d gap=%.0f mode=slide radius=%.0f\n", m_index, mates[idx].ent, gap, m_spaceRadius );
	}
	float fwd, side;
	MoveFromDirection( m_viewYaw, m_slideYaw, speed * 0.5f, fwd, side );
	m_slideLeft -= dt;
	m_triggerDown = false;
	m_hasFire = false;
	Send( pl, fwd, side, 0.0f, 0, dt );
	return true;
}
