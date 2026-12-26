/*
tf_bot_split.cpp - Tactical Force P15bb.4: see tf_bot_split.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_split.h"
#include <string.h>

namespace tf_bot
{
namespace
{
float Clamp( float v, float lo, float hi ) { return v < lo ? lo : ( v > hi ? hi : v ); }
}

void ResetExperience( TargetExperience &e, int targets, TargetKind kind )
{
	memset( &e, 0, sizeof( e ));
	e.targets = targets < 0 ? 0 : ( targets > kMaxSites ? kMaxSites : targets );
	e.kind = kind;
}

void DecayExperience( TargetExperience &e )
{
	for( int t = 0; t < 2; t++ )
		for( int s = 0; s < kMaxSites; s++ )
		{
			TeamExp &x = e.team[t][s];
			x.deaths *= kExpDecay;
			x.enemyDeaths *= kExpDecay;
			x.plants *= kExpDecay;
			x.defuses *= kExpDecay;
			x.explosions *= kExpDecay;
			x.attackedNoPlant *= kExpDecay;
			x.escapes *= kExpDecay;
			x.vipKills *= kExpDecay;
			x.rescues *= kExpDecay;
		}
	e.rounds++;
}

const char *ExpEventName( ExpEvent ev )
{
	switch( ev )
	{
	case ExpEvent::Death: return "death";
	case ExpEvent::Plant: return "plant";
	case ExpEvent::Defuse: return "defuse";
	case ExpEvent::Explode: return "explode";
	case ExpEvent::AttackedNoPlant: return "attackednoplant";
	case ExpEvent::Escape: return "escape";
	case ExpEvent::VipKill: return "vipkill";
	case ExpEvent::Rescue: return "rescue";
	}
	return "?";
}

void AddEvent( TargetExperience &e, int team, int target, ExpEvent ev, float amount )
{
	if( team < 0 || team > 1 || target < 0 || target >= e.targets || target >= kMaxSites || !( amount == amount ))
		return;
	TeamExp &x = e.team[team][target];
	switch( ev )
	{
	case ExpEvent::Death: x.deaths += amount; e.team[1 - team][target].enemyDeaths += amount; break;
	case ExpEvent::Plant: x.plants += amount; break;
	case ExpEvent::Defuse: x.defuses += amount; break;
	case ExpEvent::Explode: x.explosions += amount; break;
	case ExpEvent::AttackedNoPlant: x.attackedNoPlant += amount; break;
	case ExpEvent::Escape: x.escapes += amount; break;
	case ExpEvent::VipKill: x.vipKills += amount; break;
	case ExpEvent::Rescue: x.rescues += amount; break;
	}
}

void SetPresence( TargetExperience &e, const float *sfShare, int targets )
{
	if( !sfShare )
		return;
	for( int s = 0; s < targets && s < e.targets && s < kMaxSites; s++ )
		e.team[1][s].presence = 0.5f * e.team[1][s].presence + 0.5f * Clamp( sfShare[s], 0.0f, 1.0f );
}

float LossScore( const TargetExperience &e, int team, int target )
{
	if( team < 0 || team > 1 || target < 0 || target >= e.targets || target >= kMaxSites )
		return 0.0f;
	const TeamExp &r = e.team[0][target], &sf = e.team[1][target];
	if( e.kind == TargetKind::Site )
	{
		if( team == 1 )
			return 3.0f * r.explosions + r.plants + 0.5f * sf.deaths - 2.0f * sf.defuses - 0.25f * sf.enemyDeaths;
		return 2.0f * r.attackedNoPlant + 0.5f * r.deaths - r.plants - 3.0f * r.explosions - 0.25f * r.enemyDeaths;
	}
	if( e.kind == TargetKind::Hostages )
		return team == 0 ? 3.0f * sf.rescues + 0.5f * r.deaths - 0.25f * r.enemyDeaths : 0.0f;
	if( team == 0 )
		return 3.0f * sf.escapes + 0.5f * r.deaths - 2.0f * r.vipKills;
	return 0.0f;
}

const char *SplitModeName( SplitMode m )
{
	return m == SplitMode::Stack ? "stack" : ( m == SplitMode::Split ? "split" : "none" );
}

DefenceOut DecideDefence( const DefenceIn &in )
{
	DefenceOut o;
	memset( &o, 0, sizeof( o ));
	o.mode = SplitMode::None;
	o.top = -1;
	int n = in.targets < 0 ? 0 : ( in.targets > kMaxSites ? kMaxSites : in.targets );
	float w[kMaxSites] = {};
	int reach = 0;
	float sum = 0.0f;
	for( int i = 0; i < n; i++ )
	{
		if( in.reachable && !in.reachable[i] )
			continue;
		const float loss = in.exp ? LossScore( *in.exp, in.team, i ) : 0.0f;
		w[i] = 1.0f + ( loss > 0.0f ? loss : 0.0f );
		reach++;
		sum += w[i];
	}
	if( reach == 0 )
		return o;
	for( int i = 0; i < n; i++ )
	{
		o.share[i] = w[i] / sum;
		if( w[i] > 0.0f && ( o.top < 0 || w[i] > w[o.top] ))
			o.top = i;
	}
	const int bots = in.bots < 0 ? 0 : in.bots;
	if( reach == 1 )
	{
		o.count[o.top] = bots;
		return o;
	}
	if( bots == 0 )
		return o;
	// the reachable targets by weight, highest first (ties: the lower index)
	int order[kMaxSites], k = 0;
	for( int i = 0; i < n; i++ )
		if( w[i] > 0.0f )
			order[k++] = i;
	for( int a = 1; a < k; a++ )
		for( int b = a; b > 0 && w[order[b]] > w[order[b - 1]]; b-- )
		{
			const int t = order[b]; order[b] = order[b - 1]; order[b - 1] = t;
		}
	if( bots == 1 || o.share[o.top] >= kStackShare )
	{
		o.mode = SplitMode::Stack;
		int left = bots;
		for( int r = 1; r < k && left > 1; r++ )
		{
			o.count[order[r]] = 1;
			left--;
		}
		o.count[o.top] = left;
		return o;
	}
	o.mode = SplitMode::Split;
	if( bots < k )
	{
		for( int r = 0; r < bots; r++ )
			o.count[order[r]] = 1;
		return o;
	}
	// one each, the rest by the largest remainder of the shares
	int left = bots - k;
	for( int r = 0; r < k; r++ )
		o.count[order[r]] = 1;
	float rem[kMaxSites] = {};
	for( int r = 0; r < k; r++ )
	{
		const float exact = o.share[order[r]] * (float)( bots - k );
		const int whole = (int)exact;
		o.count[order[r]] += whole;
		left -= whole;
		rem[order[r]] = exact - (float)whole;
	}
	while( left > 0 )
	{
		int best = -1;
		for( int r = 0; r < k; r++ )
			if( best < 0 || rem[order[r]] > rem[best] )
				best = order[r];
		o.count[best]++;
		rem[best] = -1.0f;
		left--;
	}
	return o;
}

float ExpAttackFactor( const TargetExperience &e, int target )
{
	if( target < 0 || target >= e.targets || e.targets <= 0 )
		return 1.0f;
	const float sites = (float)e.targets;
	return Clamp( 1.0f - 0.3f * LossScore( e, 0, target ) + 0.5f * ( 1.0f / sites - e.team[1][target].presence ) * sites, 0.25f, 3.0f );
}

int PickWeighted( const float *weights, int n, float roll )
{
	if( !weights || n <= 0 )
		return -1;
	if( n > kMaxSites ) n = kMaxSites;
	if( !( roll == roll ) || roll < 0.0f ) roll = 0.0f;
	if( roll >= 1.0f ) roll = 0.9999f;
	float sum = 0.0f;
	int last = -1;
	for( int i = 0; i < n; i++ )
		if( weights[i] > 0.0f ) { sum += weights[i]; last = i; }
	if( last < 0 )
		return -1;
	const float x = roll * sum;
	float acc = 0.0f;
	for( int i = 0; i < n; i++ )
	{
		if( weights[i] <= 0.0f )
			continue;
		acc += weights[i];
		if( x < acc )
			return i;
	}
	return last;
}

AttackOut DecideAttack( const AttackIn &in )
{
	AttackOut o = { SplitMode::None, in.plan, -1, 0 };
	if( in.plan < 0 || in.plan >= kMaxSites || in.targets < 2 || !in.planWeights || in.bots <= 0 )
		return o;
	o.mode = SplitMode::Stack;
	if( in.bots < kSplitMinBots )
		return o;
	int second = -1;
	for( int i = 0; i < in.targets && i < kMaxSites; i++ )
	{
		if( i == in.plan || ( in.reachable && !in.reachable[i] ) || in.planWeights[i] <= 0.0f )
			continue;
		if( second < 0 || in.planWeights[i] > in.planWeights[second] )
			second = i;
	}
	if( second < 0 || in.planWeights[in.plan] <= 0.0f )
		return o;
	const float a = in.planWeights[in.plan], b = in.planWeights[second];
	const float lo = a < b ? a : b, hi = a < b ? b : a;
	if( lo < ( 1.0f - kAttackNearTie ) * hi || !( in.roll < kAttackSplitChance ))
		return o;
	o.mode = SplitMode::Split;
	o.second = second;
	o.secondCount = in.bots / 3 < 1 ? 1 : in.bots / 3;
	return o;
}

int ZoneGuardCount( int rebelBots, int zones )
{
	return zones >= 2 && rebelBots > 0 ? ( rebelBots + 1 ) / 2 : 0;
}
}
