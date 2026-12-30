/*
tf_bot_react.cpp - Tactical Force P15bb.2: see tf_bot_react.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_react.h"
#include "tf_bot_profile.h"

namespace tf_bot
{
const HitReactRow &HitRowFor( Difficulty d )
{
	static const HitReactRow rows[4] = {
		{ 1.2f, 300.0f, 0.40f },	// easy
		{ 0.8f, 450.0f, 0.25f },	// normal
		{ 0.5f, 720.0f, 0.12f },	// hard
		{ 0.5f, 900.0f, 0.08f },	// expert
	};
	const int i = (int)d;
	return ( i >= 0 && i < 4 ) ? rows[i] : rows[1];
}

float WorstCaseAnswer( const HitReactRow &r, float fovDeg, float tick )
{
	const float turn = r.turnRate > 1.0f ? r.turnRate : 1.0f;
	const float full = 180.0f / turn;
	const float intoCone = ( 180.0f - fovDeg * 0.5f ) / turn + tick + r.sightReaction;
	return tick + ( full > intoCone ? full : intoCone );
}

HitKind AttributeHit( const HitFacts &f )
{
	if( !f.attackerIsPlayer || !f.attackerAlive || f.attackerIsVictim || !f.attackerHostile )
		return HitKind::None;
	if( f.inflictorIsPlayer )
		return HitKind::Bullet;
	return f.attackerKnown ? HitKind::Blast : HitKind::None;
}

int PickHitAttacker( const HitCand *c, int n, int current, float sinceSwitch )
{
	if( !c || n <= 0 )
		return -1;
	int cur = -1;
	for( int i = 0; i < n; i++ )
		if( c[i].ent == current )
			cur = i;
	int best = -1;
	for( int i = 0; i < n; i++ )
	{
		if( best < 0 ) { best = i; continue; }
		const HitCand &a = c[i], &b = c[best];
		bool better;
		if( a.seen != b.seen )
			better = a.seen;
		else if(( a.ent == current && a.lastHitAgo <= kAttackerRecent ) != ( b.ent == current && b.lastHitAgo <= kAttackerRecent ))
			better = a.ent == current && a.lastHitAgo <= kAttackerRecent;
		else if( a.damage1s != b.damage1s )
			better = a.damage1s > b.damage1s;
		else
			better = a.dist < b.dist;
		if( better )
			best = i;
	}
	// the switch gap: a candidate that is not Seen may not replace the current one before the gap has passed
	if( cur >= 0 && best != cur && sinceSwitch < kAnswerSwitchGap )
		return c[cur].ent;
	return c[best].ent;
}

ReactOut StepHitReact( const ReactIn &in )
{
	ReactOut o = { in.phase, false, false, false, false };
	if( in.blind || in.defuseAlmostDone )
	{
		if( in.phase != ReactPhase::Idle )
		{
			o.phase = ReactPhase::Idle;
			o.end = true;
		}
		return o;
	}
	const float window = in.budget + kAnswerWindowExtra;
	switch( in.phase )
	{
	case ReactPhase::Idle:
		if( in.newHit )
		{
			if( in.attackerSeen )
			{
				o.phase = ReactPhase::Engage;
				o.pushFight = true;
			}
			else
			{
				o.phase = ReactPhase::Turn;
				o.pushAnswer = true;
			}
		}
		break;
	case ReactPhase::Turn:
		if( in.attackerGone || in.sinceStart > window )
		{
			o.phase = ReactPhase::Idle;
			o.end = true;
		}
		else if( in.attackerSeen )
		{
			o.phase = ReactPhase::Engage;
			o.pushFight = true;
		}
		else if( in.viewErrDeg <= kAnswerFaceTol && in.facedUnseenFor >= kHiddenAfterTurn )
		{
			o.phase = ReactPhase::Idle;
			o.pushCover = true;
			o.end = true;
		}
		break;
	case ReactPhase::Engage:
		if( in.attackerGone || in.sinceStart > window )
		{
			o.phase = ReactPhase::Idle;
			o.end = true;
		}
		break;
	}
	return o;
}

const char *ReactPhaseName( ReactPhase p )
{
	switch( p )
	{
	case ReactPhase::Turn: return "turn";
	case ReactPhase::Engage: return "engage";
	default: return "idle";
	}
}
}

namespace tf_bot
{
float FirstSightTurnScale( Difficulty d, float firstAngleDeg, float sinceFirstSeen, bool firedAtIt )
{
	if(( d != Difficulty::Hard && d != Difficulty::Expert ) || firedAtIt )
		return 1.0f;
	if( !( firstAngleDeg <= kFirstSightConeDeg ) || !( sinceFirstSeen < kFirstSightWindowS ))
		return 1.0f;
	const float base = RowFor( d ).turnRate;
	if( base <= 0.0f )
		return 1.0f;
	const float scale = HitRowFor( d ).turnRate / base;
	return scale > 1.0f ? scale : 1.0f;
}
}
