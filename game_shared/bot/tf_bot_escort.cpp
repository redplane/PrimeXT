/*
tf_bot_escort.cpp - Tactical Force P15ct.5: the Special Force escort of a hostage round (engine-free, pure)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_escort.h"
#include <math.h>

namespace tf_bot_escort
{
namespace
{
float Seg( const float a[3], const float b[3], const float p[3], float &t )
{
	const float dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2];
	const float len2 = dx * dx + dy * dy + dz * dz;
	t = len2 > 0.0001f ? ( ( p[0] - a[0] ) * dx + ( p[1] - a[1] ) * dy + ( p[2] - a[2] ) * dz ) / len2 : 0.0f;
	if( t < 0.0f )
		t = 0.0f;
	if( t > 1.0f )
		t = 1.0f;
	const float qx = a[0] + dx * t - p[0], qy = a[1] + dy * t - p[1], qz = a[2] + dz * t - p[2];
	return qx * qx + qy * qy + qz * qz;
}
float Len( const float a[3], const float b[3] )
{
	const float dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2];
	return sqrtf( dx * dx + dy * dy + dz * dz );
}
float NanZero( float v ) { return v != v ? 0.0f : v; }
}

Split EscortRoles( int bots, int groups, int routes )
{
	(void)routes;
	Split s = { 0, 0, 0 };
	if( bots <= 0 )
		return s;
	if( groups <= 0 )
		groups = 1;
	s.leaders = bots < groups ? bots : groups;
	const int rest = bots - s.leaders;
	s.flankers = rest / 3;
	s.escorts = rest - s.flankers;
	return s;
}

int DealEscorts( const int *hostagesPerLeader, int leaders, int escorts, int *outPerLeader )
{
	if( !outPerLeader || leaders <= 0 )
		return 0;
	for( int i = 0; i < leaders; i++ )
		outPerLeader[i] = 0;
	if( !hostagesPerLeader || escorts <= 0 )
		return 0;
	int dealt = 0;
	for( int i = 0; i < leaders && dealt < escorts; i++ )
	{
		outPerLeader[i] = 1;
		dealt++;
	}
	while( dealt < escorts )
	{
		int best = 0;
		float bestKey = -1.0f;
		for( int i = 0; i < leaders; i++ )
		{
			const float key = (float)( hostagesPerLeader[i] > 0 ? hostagesPerLeader[i] : 1 ) / (float)( outPerLeader[i] + 1 );
			if( key > bestKey + 0.0001f )
			{
				best = i;
				bestKey = key;
			}
		}
		outPerLeader[best]++;
		dealt++;
	}
	return dealt;
}

EscortMove EscortAction( float along, bool leaderStopped )
{
	if( along != along )
		return EscortMove::Advance;
	if( along > kAheadMaxU )
		return EscortMove::Hold;
	if( leaderStopped && along >= kAheadMinU )
		return EscortMove::Hold;
	return EscortMove::Advance;
}

FlankMove FlankerPace( float myProgress, float leaderProgress, float leaderToZoneU, int routes, float waited, PushWhy *why )
{
	PushWhy w = PushWhy::None;
	if( routes <= 1 )
		w = PushWhy::OneRoute;
	else if( leaderToZoneU >= 0.0f && leaderToZoneU <= kFlankPushU )
		w = PushWhy::LeaderNear;
	else if( waited >= kFlankWaitMaxS )
		w = PushWhy::Waited;
	if( why )
		*why = w;
	if( w != PushWhy::None )
		return FlankMove::Push;
	if( NanZero( myProgress ) > NanZero( leaderProgress ) + kFlankLead )
		return FlankMove::Wait;
	return FlankMove::Advance;
}

const char *PushWhyName( PushWhy w )
{
	switch( w )
	{
	case PushWhy::OneRoute: return "one-route";
	case PushWhy::LeaderNear: return "leader-near";
	case PushWhy::Waited: return "waited";
	default: break;
	}
	return "";
}

float AlongPolyline( const float ( *pts )[3], int n, const float p[3] )
{
	if( !pts || !p || n < 2 )
		return 0.0f;
	float best = 1e30f, bestAlong = 0.0f, run = 0.0f;
	for( int i = 0; i + 1 < n; i++ )
	{
		float t;
		const float d2 = Seg( pts[i], pts[i + 1], p, t );
		const float segLen = Len( pts[i], pts[i + 1] );
		if( d2 < best )
		{
			best = d2;
			bestAlong = run + segLen * t;
		}
		run += segLen;
	}
	return bestAlong;
}

float PolylineLength( const float ( *pts )[3], int n )
{
	if( !pts || n < 2 )
		return 0.0f;
	float run = 0.0f;
	for( int i = 0; i + 1 < n; i++ )
		run += Len( pts[i], pts[i + 1] );
	return run;
}

bool PointAlongPolyline( const float ( *pts )[3], int n, float d, float out[3] )
{
	if( !pts || !out || n < 1 )
		return false;
	if( d < 0.0f || d != d )
		d = 0.0f;
	for( int i = 0; i + 1 < n; i++ )
	{
		const float segLen = Len( pts[i], pts[i + 1] );
		if( d <= segLen && segLen > 0.0001f )
		{
			const float t = d / segLen;
			for( int k = 0; k < 3; k++ )
				out[k] = pts[i][k] + ( pts[i + 1][k] - pts[i][k] ) * t;
			return true;
		}
		d -= segLen;
	}
	for( int k = 0; k < 3; k++ )
		out[k] = pts[n - 1][k];
	return true;
}

bool NeedsRescue( tf_hostage_control::Control c )
{
	using tf_hostage_control::Control;
	switch( c )
	{
	case Control::Held:
	case Control::Lost:
	case Control::EscapingAlone:
		return true;
	default: break;
	}
	return false;
}

int PickFetcher( const FetchCand *c, int n )
{
	if( !c || n <= 0 )
		return -1;
	int best = -1;
	for( int i = 0; i < n; i++ )
	{
		if( !c[i].alive || c[i].hasFollowers )
			continue;
		if( best < 0 )
		{
			best = i;
			continue;
		}
		const bool iPref = c[i].sameGroup && c[i].isEscortOrFlanker, bPref = c[best].sameGroup && c[best].isEscortOrFlanker;
		if( iPref != bPref )
		{
			if( iPref )
				best = i;
			continue;
		}
		if( c[i].routeLen < c[best].routeLen )
			best = i;
	}
	return best;
}

const char *EscortMoveName( EscortMove m ) { return m == EscortMove::Hold ? "hold" : "advance"; }
const char *FlankMoveName( FlankMove m )
{
	switch( m )
	{
	case FlankMove::Wait: return "wait";
	case FlankMove::Push: return "push";
	default: break;
	}
	return "advance";
}
// ================= P15cx.2 =================
int RescuersWanted( int players )
{
	if( players <= 0 )
		return 0;
	return players >= kLargeTeamFrom ? 2 : 1;
}

RescueSplit RescueRoles( int players, int humanLeaders, int bots )
{
	RescueSplit r = { 0, 0 };
	if( bots <= 0 )
		return r;
	int want = RescuersWanted( players ) - ( humanLeaders > 0 ? humanLeaders : 0 );
	if( want < 0 )
		want = 0;
	if( want > bots )
		want = bots;
	r.botRescuers = want;
	r.attackers = bots - want;
	return r;
}

int DealRescuers( const int *living, int groups, int rescuers, int *out )
{
	if( !out || groups <= 0 )
		return 0;
	for( int i = 0; i < groups; i++ )
		out[i] = 0;
	if( !living || rescuers <= 0 )
		return 0;
	int order[64];
	if( groups > 64 )
		groups = 64;
	for( int i = 0; i < groups; i++ )
		order[i] = i;
	for( int a = 0; a < groups; a++ )		// the group with the most living hostages first, ties to the lower index
		for( int b = a + 1; b < groups; b++ )
			if( living[order[b]] > living[order[a]] || ( living[order[b]] == living[order[a]] && order[b] < order[a] ))
			{
				const int t = order[a];
				order[a] = order[b];
				order[b] = t;
			}
	int dealt = 0;
	for( int i = 0; i < groups && dealt < rescuers; i++ )
	{
		if( living[order[i]] <= 0 )
			continue;
		out[order[i]] = 1;
		dealt++;
	}
	if( dealt == 0 )		// no group has a living hostage: the first group takes the rescuers
	{
		out[order[0]] = 1;
		dealt = 1;
	}
	while( dealt < rescuers )
	{
		out[order[0]]++;
		dealt++;
	}
	return dealt;
}

AttackPhase AttackerPhase( const AttackIn &in, AttackPhase previous )
{
	if( !in.hostagesNeedRescue || previous == AttackPhase::Hunt )
		return AttackPhase::Hunt;
	switch( previous )
	{
	case AttackPhase::Sweep:
		if( !in.reachedEnd )
			return AttackPhase::Sweep;
		return in.routeEndIsZone ? AttackPhase::HoldZone : AttackPhase::SweepBack;
	case AttackPhase::SweepBack:
		return in.reachedEnd && in.routeEndIsZone ? AttackPhase::HoldZone : AttackPhase::SweepBack;
	case AttackPhase::HoldZone:
		return in.rescuerToZoneU >= 0.0f && in.rescuerToZoneU <= kRescuerAtZoneU ? AttackPhase::Hunt : AttackPhase::HoldZone;
	default: break;
	}
	return AttackPhase::Hunt;
}

bool ChaseAllowed( float offRouteU, AttackPhase p )
{
	if( p == AttackPhase::Hunt )
		return true;
	return offRouteU <= kChaseOffRouteU;
}

bool SweepBackHolds( float ahead ) { return ahead >= 0.0f && ahead > kAheadHoldU; }

const char *AttackPhaseName( AttackPhase p )
{
	switch( p )
	{
	case AttackPhase::Sweep: return "sweep";
	case AttackPhase::SweepBack: return "sweep-back";
	case AttackPhase::HoldZone: return "hold-zone";
	case AttackPhase::Hunt: return "hunt";
	default: break;
	}
	return "";
}

RouteState RouteStateFor( const RouteFacts &f )
{
	if( f.sinceRebelNearS < kClearQuietS )
		return RouteState::Unsafe;
	if( f.reachedZoneEnd )
		return RouteState::Clear;
	if( f.reachedMiddle )
		return RouteState::HalfClear;
	return RouteState::Unknown;
}

const char *RouteStateName( RouteState s )
{
	switch( s )
	{
	case RouteState::HalfClear: return "half-clear";
	case RouteState::Clear: return "clear";
	case RouteState::Unsafe: return "unsafe";
	default: break;
	}
	return "unknown";
}

namespace
{
// the best of the routes with this state: highest value, a tie within kValueTie goes to the shorter; -1 none
int BestOf( const RouteChoiceIn &in, RouteState want )
{
	int best = -1;
	for( int i = 0; i < in.n; i++ )
	{
		if( in.state[i] != want )
			continue;
		if( best < 0 )
		{
			best = i;
			continue;
		}
		const float vi = in.value ? in.value[i] : 0.0f, vb = in.value ? in.value[best] : 0.0f;
		const float li = in.lenU ? in.lenU[i] : 0.0f, lb = in.lenU ? in.lenU[best] : 0.0f;
		if( vi > vb + kValueTie || ( fabsf( vi - vb ) <= kValueTie && li < lb ))
			best = i;
	}
	return best;
}
}

int PickRescueRoute( const RouteChoiceIn &in )
{
	if( in.n <= 0 || !in.state )
		return -1;
	int pick = BestOf( in, RouteState::Clear );
	if( pick >= 0 )
		return pick;
	pick = BestOf( in, RouteState::HalfClear );
	if( pick >= 0 )
		return pick;
	if( in.waitedS < kRescuerWaitMaxS )
		return -1;
	int best = 0;
	for( int i = 1; i < in.n; i++ )
	{
		const int ai = in.attackersAlive ? in.attackersAlive[i] : 0, ab = in.attackersAlive ? in.attackersAlive[best] : 0;
		const float li = in.lenU ? in.lenU[i] : 0.0f, lb = in.lenU ? in.lenU[best] : 0.0f;
		if( ai > ab || ( ai == ab && li < lb ))
			best = i;
	}
	return best;
}

bool RescuerSwitches( RouteState mine, RouteState other, bool atJunction )
{
	return atJunction && mine == RouteState::Unsafe && ( other == RouteState::Clear || other == RouteState::HalfClear );
}

int GuardsWanted76( int players, int rescuers )
{
	if( players <= 0 || rescuers <= 0 )
		return 0;
	const int others = players - rescuers;
	const int g = rescuers < others ? rescuers : others;
	return g > 0 ? g : 0;
}

int GuardsWanted( int players, int rescuers )
{
	// H177: one guard for two rescuers; with one rescuer a guard only when at least 2 other players are left (an attacker remains)
	if( players <= 0 || rescuers <= 0 )
		return 0;
	if( rescuers >= 2 )
		return players - rescuers >= 1 ? 1 : 0;
	return players - 1 >= 2 ? 1 : 0;
}

RoleSplit3 RescueGuardRoles( int players, int humanLeaders, int bots, bool rescue76 )
{
	RoleSplit3 r = { 0, 0, 0, 0 };
	const RescueSplit rs = RescueRoles( players, humanLeaders, bots );
	r.botRescuers = rs.botRescuers;
	if( bots <= 0 )
		return r;
	const int leading = r.botRescuers + ( humanLeaders > 0 ? humanLeaders : 0 );
	int want = rescue76 ? GuardsWanted76( players, leading ) : GuardsWanted( players, leading );
	const int room = bots - r.botRescuers;
	if( want > room )
		want = room;
	if( want < 0 )
		want = 0;
	r.guards = want;
	r.attackers = room - want;
	// the plan wanted this many guards; when the bots are too few the attackers went first (none left), then the guards
	const int wantedGuards = rescue76 ? GuardsWanted76( players, leading ) : GuardsWanted( players, leading );
	if( wantedGuards > r.guards )
		r.dropped = 2;
	else if( r.attackers == 0 && room > 0 )
		r.dropped = 1;
	return r;
}

// ---- P15cx.7 ----
int PickCoveredRescuer( const CoverCand *c, int n, int current, float sinceLastSwitchS )
{
	if( !c || n <= 0 )
		return -1;
	int best = -1;
	for( int i = 0; i < n; i++ )
	{
		if( best < 0 )
		{
			best = i;
			continue;
		}
		const bool li = c[i].followers > 0, lb = c[best].followers > 0;
		bool better = false;
		if( li != lb )
			better = li;
		else if( li && c[i].followers != c[best].followers )
			better = c[i].followers > c[best].followers;
		else if( li )
			better = c[i].routeToZoneU > c[best].routeToZoneU;
		else if( c[i].assignedAtLive != c[best].assignedAtLive )
			better = c[i].assignedAtLive;
		if( better )
			best = i;
	}
	if( current >= 0 && current < n && best != current && sinceLastSwitchS < kCoverHoldS )
		return current;
	return best;
}

bool LeaderStopsForFight( bool rescue76, float enemyDistU, float sinceFightStartS )
{
	return rescue76 && enemyDistU <= kLeadFightStopDist && sinceFightStartS < kLeadFightMaxStopS;
}

bool GroupDone( int livingNotFollowingAnybody )
{
	return livingNotFollowingAnybody <= 0;
}

int PickNextGroup( const GroupCand *c, int n )
{
	int best = -1;
	for( int i = 0; c && i < n; i++ )
	{
		if( c[i].fetchable <= 0 || c[i].claimedByOther )
			continue;
		if( best < 0 || ( c[i].pathU >= 0.0f && ( c[best].pathU < 0.0f || c[i].pathU < c[best].pathU )))
			best = i;
	}
	return best;
}

At30State RescuerAt30( float groupDistU, float gainedLast5sU, bool strayedSinceLive )
{
	if( groupDistU >= 0.0f && groupDistU <= kAt30NearU )
		return At30State::AtGroup;
	if( !strayedSinceLive && gainedLast5sU >= kAt30GainU )
		return At30State::Walking;
	return At30State::Strayed;
}

const char *At30StateName( At30State s )
{
	switch( s )
	{
	case At30State::AtGroup: return "at-group";
	case At30State::Walking: return "walking";
	case At30State::Strayed: return "strayed";
	}
	return "?";
}

// ---- P15cx.8 ----
float FrontAlong( const FrontMark *m, int n )
{
	float best = -1.0f;
	for( int i = 0; m && i < n; i++ )
		if( m[i].alive && m[i].clearing && m[i].lateralU <= kFrontLateralU && m[i].ageS < kFrontKeepS && m[i].along > best )
			best = m[i].along;
	return best;
}

float FollowTargetAlong( float frontAlong )
{
	const float t = frontAlong - kBehindFrontU;
	return t > 0.0f ? t : 0.0f;
}

FollowMove RescuerFollow( const FollowIn &in, GoAloneWhy *why )
{
	if( why )
		*why = GoAloneWhy::None;
	if( in.lastAlive )
	{
		if( why )
			*why = GoAloneWhy::LastAlive;
		return FollowMove::GoAlone;
	}
	if( in.frontAlong < 0.0f )
	{
		if( in.onlyHumansLeft && in.humansAbsentS >= kHumanOnlyWaitS )
		{
			if( why )
				*why = GoAloneWhy::NoBotTeammate;
			return FollowMove::GoAlone;
		}
		return FollowMove::Hold;
	}
	if( in.onlyHumansLeft && in.humansAbsentS >= kHumanOnlyWaitS && in.frontAlong - in.myAlong <= kBehindFrontU )
	{
		if( why )
			*why = GoAloneWhy::NoBotTeammate;
		return FollowMove::GoAlone;
	}
	return in.frontAlong - in.myAlong > kBehindFrontU ? FollowMove::Walk : FollowMove::Hold;
}

const char *GoAloneWhyName( GoAloneWhy w )
{
	return w == GoAloneWhy::LastAlive ? "last-alive" : ( w == GoAloneWhy::NoBotTeammate ? "no-bot-teammate" : "" );
}

bool ClearerHolds( float aheadOfRescuerU, bool holding )
{
	return holding ? aheadOfRescuerU > kFrontResumeU : aheadOfRescuerU > kFrontHoldAheadU;
}

int DealClearers( const int *followers, const float *routeLenU, int leaders, int attackers, int *out )
{
	if( !out || leaders <= 0 )
		return 0;
	for( int i = 0; i < leaders; i++ )
		out[i] = 0;
	if( attackers <= 0 || !followers )
		return 0;
	// the order: more followers first, the longer route on a tie
	int order[8];
	const int n = leaders < 8 ? leaders : 8;
	for( int i = 0; i < n; i++ )
		order[i] = i;
	for( int a = 0; a < n; a++ )
		for( int b = a + 1; b < n; b++ )
		{
			const int ia = order[a], ib = order[b];
			const float la = routeLenU ? routeLenU[ia] : 0.0f, lb = routeLenU ? routeLenU[ib] : 0.0f;
			if( followers[ib] > followers[ia] || ( followers[ib] == followers[ia] && lb > la ))
			{
				order[a] = ib;
				order[b] = ia;
			}
		}
	int dealt = 0;
	for( int k = 0; k < n && dealt < attackers; k++ )
	{
		out[order[k]] = 1;
		dealt++;
	}
	// the rest goes round by followers, starting with the first
	for( int k = 0; dealt < attackers; k = ( k + 1 ) % n )
	{
		out[order[k]]++;
		dealt++;
	}
	return dealt;
}

bool FrontStalled( float sinceFrontGainS )
{
	return sinceFrontGainS >= kStallS;
}

At30State2 RescuerAt30H182( float groupDistU, float gainedLast5sU, bool strayedSinceLive, bool heldBehindFront )
{
	if( heldBehindFront )
		return At30State2::Held;
	const At30State s = RescuerAt30( groupDistU, gainedLast5sU, strayedSinceLive );
	return s == At30State::AtGroup ? At30State2::AtGroup : ( s == At30State::Walking ? At30State2::Walking : At30State2::Strayed );
}

const char *At30State2Name( At30State2 s )
{
	switch( s )
	{
	case At30State2::AtGroup: return "at-group";
	case At30State2::Walking: return "walking";
	case At30State2::Held: return "held";
	case At30State2::Strayed: return "strayed";
	}
	return "?";
}

GuardMove GuardAction( bool leaderLeading, float distToGroupU )
{
	if( distToGroupU > kGuardRingU + kGuardChaseU )
		return GuardMove::Return;
	return leaderLeading ? GuardMove::Ahead : GuardMove::Cover;
}

const char *GuardMoveName( GuardMove m )
{
	switch( m )
	{
	case GuardMove::Cover: return "cover";
	case GuardMove::Ahead: return "ahead";
	case GuardMove::Return: return "return";
	}
	return "?";
}

bool GuardMayFight( float enemyToGroupU, bool hitRecently )
{
	return hitRecently || enemyToGroupU <= kGuardFightU;
}

int PickSuccessor( const bool *guardAlive, int nGuards, const float *attackerDistU, const bool *attackerAlive, int nAttackers, bool *isGuard )
{
	if( isGuard )
		*isGuard = false;
	if( guardAlive )
		for( int i = 0; i < nGuards; i++ )
			if( guardAlive[i] )
			{
				if( isGuard )
					*isGuard = true;
				return i;
			}
	int best = -1;
	if( attackerDistU )
		for( int i = 0; i < nAttackers; i++ )
		{
			if( attackerAlive && !attackerAlive[i] )
				continue;
			if( best < 0 || attackerDistU[i] < attackerDistU[best] )
				best = i;
		}
	return best;
}

bool RescuerMayFight( float enemyToMeU, float enemyToGroupU, float sinceHitS, bool leading )
{
	if( leading )
		return true;
	return enemyToMeU <= kRescuerLeashU || enemyToGroupU <= kRescuerLeashU || ( sinceHitS >= 0.0f && sinceHitS <= kRescuerHitS );
}

bool RescuerMayThrow( bool leading )
{
	return leading;
}

bool RescuerMustReturn( float toGroupU, bool leading )
{
	return !leading && toGroupU > kRescuerLeashU;
}

int PickRescueRouteNow( const RouteChoiceIn &in )
{
	if( in.n <= 0 || !in.state )
		return -1;
	int best = -1;
	bool anySafe = false;
	for( int i = 0; i < in.n; i++ )
		if( in.state[i] != RouteState::Unsafe )
			anySafe = true;
	for( int i = 0; i < in.n; i++ )
	{
		if( anySafe && in.state[i] == RouteState::Unsafe )
			continue;
		if( best < 0 )
		{
			best = i;
			continue;
		}
		const float vi = in.value ? in.value[i] : 0.0f, vb = in.value ? in.value[best] : 0.0f;
		const float li = in.lenU ? in.lenU[i] : 0.0f, lb = in.lenU ? in.lenU[best] : 0.0f;
		if( vi > vb + kValueTie || ( fabsf( vi - vb ) <= kValueTie && li < lb ))
			best = i;
	}
	return best;
}

bool RescuerSwitchesNow( RouteState mine, RouteState other, float myValue, float otherValue, bool atJunction )
{
	return atJunction && mine == RouteState::Unsafe && other != RouteState::Unsafe && otherValue >= myValue;
}

bool RescuerMayPassMiddle( RouteState mine, float waitedS )
{
	return mine == RouteState::Clear || waitedS >= kRescuerWaitMaxS;
}

float DistToPolyline( const float ( *pts )[3], int n, const float p[3] )
{
	if( !pts || !p || n < 1 )
		return 1e30f;
	float best = 1e30f;
	for( int i = 0; i < n; i++ )
	{
		float t;
		const float *b = pts[i + 1 < n ? i + 1 : i];
		const float d2 = Seg( pts[i], b, p, t );
		if( d2 < best )
			best = d2;
	}
	return sqrtf( best );
}

bool StraightStretch( const float ( *pts )[3], int from, int to, float maxDev )
{
	if( !pts || from < 0 || to < from )
		return false;
	for( int i = from; i <= to; i++ )
	{
		float t;
		if( sqrtf( Seg( pts[from], pts[to], pts[i], t )) > maxDev )
			return false;
	}
	return true;
}

bool IsLongHall( float clearLineU ) { return clearLineU >= kLongHallU; }

int LongRifleAttackers( int attackers )
{
	if( attackers < 2 )
		return 0;
	const int n = attackers / 3;
	return n < 1 ? 1 : n;
}

HallMove LongRifleHallMove( bool atNearEnd, float heldS, bool otherAtFarEnd )
{
	if( !atNearEnd )
		return HallMove::Walk;
	if( heldS < kHallHoldMaxS && !otherAtFarEnd )
		return HallMove::Hold;
	return HallMove::Leave;
}

const char *HallMoveName( HallMove m )
{
	switch( m )
	{
	case HallMove::Hold: return "hold";
	case HallMove::Leave: return "leave";
	default: break;
	}
	return "walk";
}

bool RoleWeaponsApply( bool ghostMatch, bool anyLongHall, bool oldMode )
{
	return !ghostMatch && anyLongHall && !oldMode;
}

const char *RouteSide( const float g[3], const float z[3], const float m[3], int routes )
{
	if( routes <= 1 )
		return "main";
	const float dx = z[0] - g[0], dy = z[1] - g[1], len = sqrtf( dx * dx + dy * dy );
	if( len < 1.0f )
		return "middle";
	const float side = ( dx * ( m[1] - g[1] ) - dy * ( m[0] - g[0] )) / len;		// > 0: to the left of the way from the group to the zone
	if( fabsf( side ) <= 4.0f * kUnitsPerMeter )
		return "middle";
	return side > 0.0f ? "left" : "right";
}

// ================= P15cx.11 =================
int DealGroupAttackers( const int *hostagesPerRescuer, int rescuers, int attackers, int *outPerRescuer )
{
	for( int i = 0; i < rescuers && i < 8; i++ )
		outPerRescuer[i] = 0;
	if( rescuers <= 0 || attackers <= 0 )
		return 0;
	int dealt = 0;
	while( dealt < attackers )
	{
		int best = 0;
		float bk = -1.0f;
		for( int i = 0; i < rescuers && i < 8; i++ )
		{
			// the first attacker of each rescuer goes to the one with the most hostages; later ones by hostages per attacker
			const float key = ( outPerRescuer[i] == 0 ? 1000.0f : 0.0f ) + (float)( hostagesPerRescuer[i] > 0 ? hostagesPerRescuer[i] : 0 ) / (float)( outPerRescuer[i] + 1 );
			if( key > bk )
			{
				bk = key;
				best = i;
			}
		}
		outPerRescuer[best]++;
		dealt++;
	}
	return dealt;
}

GroupState GroupStateFor( bool collectEnded, int attackersNear, int attackersAlive, float sinceCollectEndS )
{
	if( !collectEnded )
		return GroupState::Gathering;
	if( attackersAlive <= 0 )
		return GroupState::Moving;
	const int need = attackersAlive < 2 ? attackersAlive : 2;
	if( attackersNear >= need || sinceCollectEndS >= kFormMaxS )
		return GroupState::Moving;
	return GroupState::Forming;
}

const char *GroupStateName( GroupState s )
{
	return s == GroupState::Gathering ? "gathering" : ( s == GroupState::Forming ? "forming" : "moving" );
}

int PickGuide( const float *alongOfAttacker, const bool *alive, int n, float firstHostageAlong )
{
	int best = -1, behind = -1;
	float bd = 1e30f, bb = 1e30f;
	for( int i = 0; i < n; i++ )
	{
		if( !alive[i] )
			continue;
		const float d = alongOfAttacker[i] - firstHostageAlong;
		if( d >= 0.0f )
		{
			if( d < bd )
			{
				bd = d;
				best = i;
			}
		}
		else if( -d < bb )
		{
			bb = -d;
			behind = i;
		}
	}
	return best >= 0 ? best : behind;
}

float PointTargetAlong( float guideAlong )
{
	return guideAlong + 0.5f * ( kPointMinU + kPointMaxU );
}

float RearTargetAlong( float lastHostageAlong )
{
	const float t = lastHostageAlong - 0.5f * ( kRearMinU + kRearMaxU );
	return t < 0.0f ? 0.0f : t;
}

bool RearFacesBack( bool enemySeenAhead )
{
	return !enemySeenAhead;
}

bool GroupStopAllowed( GroupStopWhy why, float stoppedS )
{
	if( why == GroupStopWhy::Stuck )
		return false;
	if( why == GroupStopWhy::None )
		return stoppedS <= kGroupStopMaxS;
	return true;
}

const char *GroupStopName( GroupStopWhy w )
{
	switch( w )
	{
	case GroupStopWhy::Call: return "call";
	case GroupStopWhy::HostageLag: return "lag";
	case GroupStopWhy::InZone: return "in-zone";
	case GroupStopWhy::Forming: return "forming";
	case GroupStopWhy::Stuck: return "stuck";
	default: return "none";
	}
}

StuckAct LeaderStuck( float movedU, float windowS )
{
	if( movedU >= 0.5f * kUnitsPerMeter )
		return StuckAct::None;
	if( windowS >= 9.0f )
		return StuckAct::SkipNode;
	if( windowS >= 6.0f )
		return StuckAct::Unstuck;
	return windowS >= 3.0f ? StuckAct::Replan : StuckAct::None;
}

bool At30AtSpawn( float distToStartU, bool forming )
{
	return !forming && distToStartU >= 0.0f && distToStartU <= kAtSpawnU;
}

bool GhostGroupMode( bool ghostMatch, bool hostageRound )
{
	return ghostMatch && hostageRound;
}

float GhostSectorFor( int memberIdx, int members, bool isRescuerLeading )
{
	if( isRescuerLeading )
		return 180.0f;
	if( members <= 1 )
		return 0.0f;
	if( members == 2 )
		return memberIdx <= 0 ? 0.0f : 180.0f;
	if( members == 3 )
		return memberIdx <= 0 ? 0.0f : ( memberIdx == 1 ? 135.0f : -135.0f );
	static const float four[4] = { 0.0f, 90.0f, -90.0f, 180.0f };
	return memberIdx >= 0 && memberIdx < 4 ? four[memberIdx] : 0.0f;
}

GhostPace GhostGroupPace( float farthestMemberU, float farthestSinceS, float heldS )
{
	if( farthestMemberU > kGhostStopU && farthestSinceS >= kGhostStopAfterS && heldS < kGhostHoldMaxS )
		return GhostPace::Hold;
	if( farthestMemberU > kGhostSlowU )
		return GhostPace::Slow;
	return GhostPace::Walk;
}

bool GhostMayChase( float distFromCentreU )
{
	return distFromCentreU <= kGhostRingU;
}

bool GhostMayHunt( bool hostageNeedsRescue )
{
	return !hostageNeedsRescue;
}
}
