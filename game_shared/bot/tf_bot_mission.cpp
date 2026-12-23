/*
tf_bot_mission.cpp - Tactical Force P15o phase C: the bomb-defuse decision tables (see tf_bot_mission.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_mission.h"

namespace tf_bot
{
float EscapeTime( float pathToSafe, float speed )
{
	if( !( speed > 0.0f ) || !( pathToSafe == pathToSafe ) || pathToSafe < 0.0f )
		return 999.0f;
	return pathToSafe / speed + kEscapeExtra;
}

bool DefuseFeasible( float bombLeft, float travel, float defuseTime )
{
	return bombLeft > travel + defuseTime + 1.0f;
}

bool AmongNearest( const float *dist, int n, int me, int k )
{
	if( !dist || me < 0 || me >= n || dist[me] < 0.0f || k <= 0 )
		return false;
	int ahead = 0;
	for( int i = 0; i < n; i++ )
		if( i != me && dist[i] >= 0.0f && ( dist[i] < dist[me] || ( dist[i] == dist[me] && i < me )))
			ahead++;
	return ahead < k;
}

bool ShouldFetch( float myDist, float bestOtherDist, bool fetching )
{
	if( myDist < 0.0f )
		return false;
	if( bestOtherDist < 0.0f )
		return true;
	return fetching ? bestOtherDist >= myDist * kFetchHysteresis : myDist <= bestOtherDist;
}

bool ShouldReplan( float curDist, float otherDist )
{
	return curDist >= 0.0f && otherDist >= 0.0f && otherDist < curDist * kPlanHysteresis;
}

static Order None( void )
{
	Order o = { Role::None, TaskId::Normal, -1, 0.0f, false, false, false };
	return o;
}

static Order Make( Role r, TaskId t, int site = -1, float desire = 0.0f )
{
	Order o = { r, t, site, desire, false, false, false };
	return o;
}

static Order DecideBase( const MissionFacts &f, const SelfState &s, const TeamState &t, BombKind knownBomb, bool bombPosKnown, float bombLeft, float escapeTime )
{
	// no mission order without a live round (Freeze, Ended and Idle never start a task), without a mission, without sites, for the dead
	if( !f.hasMission || f.phase != Phase::Live || t.sites <= 0 || !s.alive )
		return None();
	if( f.bombState == 2 || f.bombState == 3 )
		return None();		// defused or blown: nothing left to do this round
	const bool planted = f.bombState == 1;

	if( s.team == Team::Rebel )
	{
		if( planted )
		{
			if( bombLeft <= escapeTime )
				return Make( Role::Escape, TaskId::EscapeFromBomb );
			return Make( Role::Guard, TaskId::Camp, t.planSite );
		}
		if( s.carriesC4 )
		{
			const bool rush = f.roundLeft > 0.0f && f.roundLeft < kRushLeft;
			Order o;
			if( s.inZone )
			{
				const bool fightFirst = ( ( s.enemySeen && s.enemyDist < kPlantFightDist ) || s.hit ) && !( s.arming && s.plantLeft < 1.0f );
				o = Make( rush ? Role::Rush : Role::Carry, TaskId::PlantBomb, t.planSite, fightFirst ? kPlantDesireLowered : 0.0f );
				o.pressAttack = true;
				o.wantC4 = true;
			}
			else
			{
				const bool runPast = !s.enemySeen || s.enemyDist >= kFightFirstDist;
				o = Make( rush ? Role::Rush : Role::Carry, TaskId::MoveToPosition, t.planSite, runPast ? kCarryRunDesire : 0.0f );
				o.wantC4 = true;
			}
			return o;
		}
		if( t.c4Dropped && t.iAmFetcher && !t.dropGivenUp )
		{
			Order o = Make( Role::Fetch, TaskId::PickupItem );
			o.wantC4 = true;
			return o;
		}
		if( t.c4Dropped && !t.dropGivenUp )
		{
			// P15cf.1: the C4 lies on the ground and nobody carries it: the others go to it with the fetcher, never to a site without the bomb
			Order o = Make( Role::Escort, TaskId::MoveToPosition );
			o.toBomb = true;
			return o;
		}
		if( f.roundLeft > 0.0f && f.roundLeft < kRushLeft )
			return None();		// the escort stops: the carrier rushes, the others fight and roam
		return Make( Role::Escort, TaskId::MoveToPosition, t.planSite );
	}

	if( s.team == Team::SpecialForce )
	{
		if( planted )
		{
			if( knownBomb == BombKind::Planted && bombPosKnown )
			{
				if( t.iAmDefuser )
				{
					if( !DefuseFeasible( bombLeft, t.travelToBomb, s.defuseLeft ) && bombLeft <= escapeTime )
						return Make( Role::Escape, TaskId::EscapeFromBomb );
					if( !DefuseFeasible( bombLeft, t.travelToBomb, s.defuseLeft ))
						return Make( Role::Cover, TaskId::Camp );
					const bool fightFirst = s.enemySeen && s.enemyDist < kFightFirstDist && bombLeft > 10.0f + kFightFirstSlack;
					Order o = Make( Role::Defuse, TaskId::DefuseBomb, -1, fightFirst ? kPlantDesireLowered : 0.0f );
					o.pressUse = true;
					return o;
				}
				if( bombLeft <= escapeTime )
					return Make( Role::Escape, TaskId::EscapeFromBomb );
				return Make( Role::Cover, TaskId::Camp );
			}
			// Q-B12: the planted bomb's position is always known; a bot without it (cannot happen) just covers
			return Make( Role::Cover, TaskId::Camp );
		}
		if( t.iAmDropGuard && knownBomb == BombKind::Dropped && bombPosKnown )
			return Make( Role::DropGuard, TaskId::Camp, -1, kDropGuardDesire );		// P15cf.1: the team knows where the C4 lies: guard it from cover
		if( s.defendSite >= 0 && s.pers != Personality::Rusher )
			return Make( Role::Defend, TaskId::Camp, s.defendSite );
		return Make( Role::Hunt, TaskId::HuntEnemy );
	}
	return None();
}

// P15bb.6 (D6): a shield carrier leads the push: a holding or covering order becomes a forward one (Guard -> Escort of the plan site, Defend / Cover -> Hunt, or Escape when the blast is near)
Order Decide( const MissionFacts &f, const SelfState &s, const TeamState &t, BombKind knownBomb, bool bombPosKnown, float bombLeft, float escapeTime )
{
	Order o = DecideBase( f, s, t, knownBomb, bombPosKnown, bombLeft, escapeTime );
	if( !s.shieldCarrier )
		return o;
	if( o.role == Role::Guard )
		return f.bombState == 1 && bombLeft <= escapeTime ? Make( Role::Escape, TaskId::EscapeFromBomb ) : Make( Role::Escort, TaskId::MoveToPosition, t.planSite );
	if( o.role == Role::DropGuard )
		return Make( Role::Hunt, TaskId::HuntEnemy );		// P15cf.1: a shield carrier never guards or camps
	if( o.role == Role::Defend || o.role == Role::Cover )
		return f.bombState == 1 && bombLeft <= escapeTime ? Make( Role::Escape, TaskId::EscapeFromBomb ) : Make( Role::Hunt, TaskId::HuntEnemy );
	return o;
}

bool ReplanOnDefenders( int atPlan, int atOther ) { return atPlan >= atOther + 2; }
bool RelocateAfterAborts( int aborts ) { return aborts >= 3; }
int RotateCount( int n ) { return n > 0 ? n / 2 : 0; }
}
