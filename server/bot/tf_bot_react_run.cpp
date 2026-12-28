/*
tf_bot_react_run.cpp - Tactical Force P15bb.2: a bot answers an attack fast, also from behind (CTfBot members; the pure rules are in game_shared/bot/tf_bot_react.h)
A hit by a hostile player (a bullet, or the blast of a grenade whose thrower the bot knows) turns the bot toward where the shot came from (the attacker's eye at
the hit: a human reads the same from the damage indicator), then it fights when it sees him, or takes cover when he stays hidden. It never aims or fires at the
point itself: firing still needs an own sighting (the knowledge contract of P15o). The world, a fall, a teammate and the bot himself cause no turn.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "gamerules.h"
#include "gamerules/tf_mode.h"
#include "tf_bomb_rules.h"
#include "bot/tf_bot.h"
#include "tf_ghost_server.h"
#include "bot/tf_bot_steer.h"
#include "bot/tf_bot_react.h"
#include <math.h>

using namespace tf_bot;

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;

CBasePlayer *PlayerOf( int ent )
{
	if( ent < 1 || ent > 32 )
		return nullptr;
	CBaseEntity *e = UTIL_PlayerByIndex( ent );
	return ( e && e->IsPlayer()) ? (CBasePlayer *)e : nullptr;
}
}

void CTfBot::LogHitIgnored( const char *why, float now )
{
	if( now - m_hitIgnoredAt < 1.0f )
		return;
	m_hitIgnoredAt = now;
	ALERT( at_aiconsole, "TFBOT hit-ignored slot=%d why=%s\n", m_index, why );
}

void CTfBot::OnHit( int attacker, HitKind k, const Vector &point, float dmg, float now )
{
	HitReact &r = m_react;
	m_lastHitAt = now;		// P15cf.5: the outmatched check reads the latest hit by the target
	m_lastHitEnt = attacker;
	if( m_za.on )
	{
		// P15cp.2 D2.5: a zombie bot never stops to turn, never answers the hit and never seeks cover, whatever the hit (bullet or blast): the hit only tells it who hit it (m_za.hitBy: the zombie plan
		// makes him its target when it has no fight target); m_hitAt is set elsewhere and still counts
		m_za.hitBy = attacker;
		m_za.hitByAt = now;
		if( now - m_hitIgnoredAt >= 1.0f )
		{
			m_hitIgnoredAt = now;
			ALERT( at_console, "TFBOTZ hit-react-skip bot=%d kind=%s attacker=%d\n", m_index, k == HitKind::Blast ? "blast" : "bullet", attacker );
		}
		if( r.phase != ReactPhase::Idle || r.newHit )
		{
			r.phase = ReactPhase::Idle;		// a bot infected in the middle of a reaction
			r.newHit = false;
			m_tasks.Remove( TaskId::AnswerHit );
			m_tasks.Remove( TaskId::SeekCover );
		}
		return;
	}
	// the recent damage per attacker (4 slots, the oldest is replaced)
	int slot = -1, oldest = 0;
	for( int i = 0; i < 4; i++ )
	{
		if( r.recent[i].ent == attacker && now - r.recent[i].at <= 1.0f )
			slot = i;
		if( r.recent[i].at < r.recent[oldest].at )
			oldest = i;
	}
	if( slot >= 0 )
	{
		r.recent[slot].dmg += dmg;
		r.recent[slot].at = now;
	}
	else
	{
		r.recent[oldest].ent = attacker;
		r.recent[oldest].dmg = dmg;
		r.recent[oldest].at = now;
	}
	if( SightNow( now ) == Sight::Blind )
	{
		LogHitIgnored( "blind", now );
		return;
	}
	if( tf_mode::RoundFrozen())
	{
		LogHitIgnored( "frozen", now );
		return;
	}
	if( r.phase != ReactPhase::Idle )
	{
		if( attacker == r.attacker )
			r.point = point;		// the same attacker: only the point is refreshed
		return;		// another attacker: ReactTick may switch to him (recent[] holds his damage)
	}
	r.attacker = attacker;
	r.point = point;
	r.kindBlast = k == HitKind::Blast;
	r.startAt = now;
	r.hitAt = now;
	r.facedUnseenAt = -1.0f;
	r.lastSeenAt = -100.0f;
	r.newHit = true;
	r.answered = false;
	r.covered = false;
	r.attackerDied = false;
	r.firstShot = -1.0f;
	r.attacks = 0;
	m_nextBrain = now;		// the first brain tick runs on the next frame (D3)
}

float CTfBot::ReactionFor( int ent, float now ) const
{
	const float base = RowFor( m_difficulty ).reaction;
	float r = base;
	if( m_react.phase != ReactPhase::Idle && ent == m_react.attacker )
	{
		const float hr = HitRowFor( m_difficulty ).sightReaction;
		r = hr < base ? hr : base;
	}
	return SightNow( now ) == Sight::Dazzled ? r * kDazzleReactionScale : r;
}

int CTfBot::ReactForcedTarget( void ) const
{
	if( m_react.phase == ReactPhase::Idle && !m_react.newHit )
		return -1;
	for( int i = 0; i < m_pc.seenCount; i++ )
		if( m_pc.seen[i].ent == m_react.attacker )
			return m_react.attacker;
	return -1;
}

void CTfBot::ReactTick( CBasePlayer *pl, float now, bool haveSeen )
{
	HitReact &r = m_react;
	if( r.phase == ReactPhase::Idle && !r.newHit )
		return;
	if( m_za.on )
	{
		// P15cp.1 (D1.5), widened by P15cp.2 (D2.5) to every hit kind: a zombie bot does not stop to turn toward the attacker and does not seek cover (OnHit already skipped the new hits; this ends a
		// reaction that was running when the bot became a zombie)
		r.phase = ReactPhase::Idle;
		r.newHit = false;
		m_tasks.Remove( TaskId::AnswerHit );
		m_tasks.Remove( TaskId::SeekCover );
		return;
	}
	const DifficultyRow &row = RowFor( m_difficulty );
	const HitReactRow &hr = HitRowFor( m_difficulty );
	const Vector eye = pl->EyePosition();

	// several attackers: the one it can fight (D6)
	HitCand cands[4];
	int nc = 0;
	for( int i = 0; i < 4; i++ )
	{
		if( r.recent[i].ent < 0 || now - r.recent[i].at > 1.0f )
			continue;
		CBasePlayer *a = PlayerOf( r.recent[i].ent );
		if( !a || !a->IsAlive())
			continue;
		bool seen = false;
		for( int j = 0; j < m_pc.seenCount; j++ )
			if( m_pc.seen[j].ent == r.recent[i].ent )
				seen = true;
		cands[nc++] = HitCand{ r.recent[i].ent, seen, r.recent[i].dmg, now - r.recent[i].at, ( a->pev->origin - pl->pev->origin ).Length() };
	}
	const int pick = PickHitAttacker( cands, nc, r.attacker, now - r.switchAt );
	bool switched = false;
	if( pick >= 0 && pick != r.attacker && r.phase != ReactPhase::Idle )
	{
		CBasePlayer *a = PlayerOf( pick );
		if( a )
		{
			r.attacker = pick;
			r.point = a->EyePosition();
			r.switchAt = now;
			r.facedUnseenAt = -1.0f;
			r.attackerDied = false;
			switched = true;
		}
	}

	bool seen = false;
	for( int j = 0; j < m_pc.seenCount; j++ )
		if( m_pc.seen[j].ent == r.attacker )
			seen = true;
	if( seen )
		r.lastSeenAt = now;
	CBasePlayer *att = PlayerOf( r.attacker );
	if( !att || !att->IsAlive())
		r.attackerDied = true;		// latched: a respawned attacker is a new life, not the one that hit
	const float yawTo = atan2f( r.point.y - eye.y, r.point.x - eye.x ) * kRad2Deg;
	const float viewErr = fabsf( NormalizeAngle( m_viewYaw - yawTo ));
	if( viewErr <= kAnswerFaceTol && !seen )
	{
		if( r.facedUnseenAt < 0.0f )
			r.facedUnseenAt = now;
	}
	else
		r.facedUnseenAt = -1.0f;

#ifdef TF_DEV_TESTS
	if( now >= r.logAt )
	{
		r.logAt = now + 0.25f;
		ALERT( at_aiconsole, "TFBOT hit-turn slot=%d phase=%s view-err=%.0f faced-unseen=%.2f seen=%d since=%.2f\n", m_index, ReactPhaseName( r.phase ), viewErr, r.facedUnseenAt >= 0.0f ? now - r.facedUnseenAt : 0.0f, seen ? 1 : 0, now - r.startAt );
	}
#endif
	ReactIn in = {};
	in.phase = r.phase;
	in.newHit = r.newHit;
	in.attackerSeen = seen;
	in.attackerGone = r.attackerDied || ( r.phase == ReactPhase::Engage && r.lastSeenAt > -50.0f && now - r.lastSeenAt > 3.0f * ( row.reaction > 0.1f ? row.reaction : 0.1f ));
	in.viewErrDeg = viewErr;
	in.facedUnseenFor = r.facedUnseenAt >= 0.0f ? now - r.facedUnseenAt : 0.0f;
	in.sinceStart = now - r.startAt;
	in.budget = hr.budget;
	in.blind = SightNow( now ) == Sight::Blind;
	in.defuseAlmostDone = m_defuseLogged && m_role == Role::Defuse && tf_bomb_rules::kDefuseTime - ( now - m_defuseStartAt ) <= kDefuseKeepLeft;
	const bool wasIdle = r.phase == ReactPhase::Idle;
	const ReactOut out = StepHitReact( in );
	if( r.newHit && wasIdle && out.phase == ReactPhase::Idle )
		LogHitIgnored( in.blind ? "blind" : "defusing", now );
	r.newHit = false;

	if(( out.phase != r.phase && wasIdle ) || switched )
		ALERT( at_console, "TFBOT hit-react slot=%d attacker=%d kind=%s angle=%.0f seen=%d phase=%s\n", m_index, r.attacker, r.kindBlast ? "blast" : "bullet", viewErr, seen ? 1 : 0, ReactPhaseName( out.phase ));
	r.phase = out.phase;
	// P15cj.1 (D11): a ghost bot in its flash throw (the flash before the charge) finishes the throw under fire: the hit answer waits (the flee at low health still ends it)
	if( out.pushAnswer && !( m_throw.active && m_gr.flashAsk && tf_ghost_server::IsGhost( pl )))
		m_tasks.Push( TaskStack::Make( TaskId::AnswerHit, r.attacker ));
	if( out.pushFight )
		m_tasks.Remove( TaskId::AnswerHit );
	if( r.phase == ReactPhase::Engage && seen )
	{
		Task t = TaskStack::Make( TaskId::FightEnemy, r.attacker );
		t.desire = kAnswerDesire;
		m_tasks.Push( t );
	}
	if( out.pushCover )
	{
		m_tasks.Remove( TaskId::AnswerHit );
		if( !m_tasks.Has( TaskId::SeekCover ))
			m_tasks.Push( TaskStack::Make( TaskId::SeekCover ));
		r.covered = true;
		ALERT( at_console, "TFBOT hit-cover slot=%d attacker=%d kind=%s after=%.2f\n", m_index, r.attacker, r.kindBlast ? "blast" : "bullet", now - r.startAt );
	}
	if( out.end )
	{
		m_tasks.Remove( TaskId::AnswerHit );
		if( !haveSeen )
			m_tasks.Remove( TaskId::FightEnemy );		// the answer ends: the mission task is the highest again (D7)
	}
}

void CTfBot::AnswerStep( CBasePlayer *pl, float dt )
{
	const float rate = HitRowFor( m_difficulty ).turnRate / RowFor( m_difficulty ).turnRate;
	m_triggerDown = false;
	Look( pl, m_react.point, dt, rate > 1.0f ? rate : 1.0f );
	Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
}

void CTfBot::ReactAnswerLog( float now, int target )
{
	if( now - m_react.hitAt < HitRowFor( m_difficulty ).budget + kAnswerWindowExtra )
		m_react.attacks++;
	if( m_react.answered || target != m_react.attacker || m_react.phase == ReactPhase::Idle )
		return;
	m_react.answered = true;
	m_react.firstShot = now - m_react.hitAt;
	ALERT( at_console, "TFBOT hit-answer slot=%d attacker=%d first-shot=%.3f budget=%.2f difficulty=%s\n", m_index, target, now - m_react.hitAt, HitRowFor( m_difficulty ).budget, Name( m_difficulty ));
}
