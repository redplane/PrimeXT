/*
tf_hostage_rules.cpp - Tactical Force P15cm.1: the pure rules of hostage rescue (see tf_hostage_rules.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_hostage_rules.h"
#include "tf_hostage_memory.h"
#include <math.h>

namespace tf_hostage_rules
{
namespace
{
char Lower( char c ) { return ( c >= 'A' && c <= 'Z' ) ? (char)( c - 'A' + 'a' ) : c; }

bool EqualsNoCase( const char *a, const char *b )
{
	if( !a || !b )
		return false;
	for( ; *a && *b; a++, b++ )
		if( Lower( *a ) != Lower( *b ))
			return false;
	return *a == 0 && *b == 0;
}

bool HasPrefixNoCase( const char *s, const char *prefix )
{
	if( !s )
		return false;
	for( ; *prefix; s++, prefix++ )
		if( Lower( *s ) != *prefix )
			return false;
	return true;
}

Zone MakeBox( ZoneKind k, const float o[3], float hw, float hh )
{
	Zone z;
	z.kind = k;
	z.mins[0] = o[0] - hw; z.mins[1] = o[1] - hw; z.mins[2] = o[2] - hh;
	z.maxs[0] = o[0] + hw; z.maxs[1] = o[1] + hw; z.maxs[2] = o[2] + hh;
	return z;
}
}

bool TraitFromName( const char *name, Trait &out )
{
	for( int i = 0; i < (int)Trait::Count; i++ )
		if( EqualsNoCase( name, TraitName( (Trait)i )))
		{
			out = (Trait)i;
			return true;
		}
	return false;
}

const char *TraitName( Trait t )
{
	switch( t )
	{
	case Trait::Coward: return "coward";
	case Trait::Neutral: return "neutral";
	case Trait::Brave: return "brave";
	default: return "";
	}
}

bool TraitFromKey( const char *value, Trait &out, bool &random )
{
	random = false;
	if( !value || !value[0] || EqualsNoCase( value, "random" ))
	{
		random = true;
		return true;
	}
	return TraitFromName( value, out );
}

Trait DrawTrait( float roll )
{
	if( roll < 1.0f / 3.0f )
		return Trait::Coward;
	if( roll < 2.0f / 3.0f )
		return Trait::Neutral;
	return Trait::Brave;
}

namespace
{
const char *const kModelPaths[] = { "models/npc/hostage/coward_a.mdl", "models/npc/hostage/coward_c.mdl", "models/npc/hostage/calm_a.mdl", "models/npc/hostage/calm_b.mdl" };
}

int ModelVariants( Trait t )
{
	return (int)t >= 0 && t < Trait::Count ? 2 : 0;
}

const char *ModelFor( Trait t, int variant )
{
	// the one place that maps a characteristic to a model (H14, H66): the file names never say the characteristic beyond the stem
	if( variant < 0 )
		variant = 0;
	if( variant > 1 )
		variant = 1;
	return kModelPaths[( t == Trait::Coward ? 0 : 2 ) + variant];
}

int ModelPathCount( void ) { return (int)( sizeof( kModelPaths ) / sizeof( kModelPaths[0] )); }
const char *ModelPathAt( int i ) { return i >= 0 && i < ModelPathCount() ? kModelPaths[i] : nullptr; }

Zone BrushZone( const float mins[3], const float maxs[3] )
{
	Zone z;
	z.kind = ZoneKind::Brush;
	for( int i = 0; i < 3; i++ )
	{
		z.mins[i] = mins[i];
		z.maxs[i] = maxs[i];
	}
	return z;
}

Zone PointZone( const float origin[3] )
{
	return MakeBox( ZoneKind::Point, origin, kInfoRescueHalfWidth, kInfoRescueHalfHeight );
}

Zone SpawnZone( const float origin[3] )
{
	return MakeBox( ZoneKind::SpawnFallback, origin, kSpawnRescueRadius, kSpawnRescueHeight );
}

bool Inside( const Zone &z, const float p[3] )
{
	for( int i = 0; i < 3; i++ )
		if( p[i] < z.mins[i] || p[i] > z.maxs[i] )
			return false;
	if( z.kind == ZoneKind::SpawnFallback )
	{
		const float cx = ( z.mins[0] + z.maxs[0] ) * 0.5f, cy = ( z.mins[1] + z.maxs[1] ) * 0.5f;
		const float dx = p[0] - cx, dy = p[1] - cy;
		return dx * dx + dy * dy <= kSpawnRescueRadius * kSpawnRescueRadius;
	}
	return true;
}

float InsideDepth( const Zone &z, const float p[3] )
{
	if( !Inside( z, p ))
		return -1.0f;
	float d = p[0] - z.mins[0];
	if( z.maxs[0] - p[0] < d )
		d = z.maxs[0] - p[0];
	if( p[1] - z.mins[1] < d )
		d = p[1] - z.mins[1];
	if( z.maxs[1] - p[1] < d )
		d = z.maxs[1] - p[1];
	if( z.kind == ZoneKind::SpawnFallback )
	{
		const float cx = ( z.mins[0] + z.maxs[0] ) * 0.5f, cy = ( z.mins[1] + z.maxs[1] ) * 0.5f;
		const float dx = p[0] - cx, dy = p[1] - cy;
		const float r = kSpawnRescueRadius - sqrtf( dx * dx + dy * dy );
		if( r < d )
			d = r;
	}
	return d < 0.0f ? 0.0f : d;
}

float ZoneStopDepthFor( float halfWidth )
{
	const float cap = halfWidth * kZoneStopShare;
	return cap < kZoneStopDepth ? ( cap > 0.0f ? cap : 0.0f ) : kZoneStopDepth;
}

bool ApproachNodeOk( float flatDist, float dz, bool clearWalk )
{
	return clearWalk && flatDist >= 0.0f && flatDist <= kApproachReach && fabsf( dz ) <= kApproachRise;
}

void ApproachSpot( const float middle[3], const float towardApproach[2], float halfWidth, float out[3] )
{
	out[0] = middle[0];
	out[1] = middle[1];
	out[2] = middle[2];
	const float len = sqrtf( towardApproach[0] * towardApproach[0] + towardApproach[1] * towardApproach[1] );
	if( len < 1.0f )
		return;
	float r = halfWidth * kApproachSpotShare;
	if( r > kApproachSpotMax )
		r = kApproachSpotMax;
	if( r < 0.0f )
		r = 0.0f;
	out[0] -= towardApproach[0] / len * r;
	out[1] -= towardApproach[1] / len * r;
}

bool NarrowLink( const NarrowFacts &l )
{
	if( l.flags & ( kLinkFlagJump | kLinkFlagDouble | kLinkFlagCrouchJump ))
		return true;
	if( l.derived & kLinkDerivedDropBit )
		return true;
	if( l.crouch )
		return true;
	if( fabsf( l.rise ) >= kNarrowRise )
		return true;
	return l.clearWidth >= 0.0f && l.clearWidth < kNarrowWidth;
}

void LinkTurns::Clear( void )
{
	for( int i = 0; i < kTurnLinks; i++ )
	{
		m_slot[i].used = false;
		m_slot[i].from = m_slot[i].to = m_slot[i].holder = -1;
		m_slot[i].holderSince = m_slot[i].holderLast = 0.0f;
		m_slot[i].queued = 0;
		for( int k = 0; k < kTurnQueue; k++ )
		{
			m_slot[i].queue[k] = 0;
			m_slot[i].queueLast[k] = 0.0f;
		}
	}
}

LinkTurns::Slot *LinkTurns::Find( int from, int to )
{
	for( int i = 0; i < kTurnLinks; i++ )
		if( m_slot[i].used && m_slot[i].from == from && m_slot[i].to == to )
			return &m_slot[i];
	return nullptr;
}

const LinkTurns::Slot *LinkTurns::Find( int from, int to ) const
{
	for( int i = 0; i < kTurnLinks; i++ )
		if( m_slot[i].used && m_slot[i].from == from && m_slot[i].to == to )
			return &m_slot[i];
	return nullptr;
}

bool LinkTurns::HolderLive( const Slot &s, float now ) const
{
	return s.holder > 0 && now - s.holderLast <= kTurnGrace && now - s.holderSince <= kTurnHoldMax;
}

// the queue loses the entries not heard from for a while (a waiter that left) and the holder that lapsed
void LinkTurns::Drop( Slot &s, float now )
{
	int n = 0;
	for( int k = 0; k < s.queued; k++ )
		if( now - s.queueLast[k] <= kTurnGrace )
		{
			s.queue[n] = s.queue[k];
			s.queueLast[n] = s.queueLast[k];
			n++;
		}
	s.queued = n;
	if( s.holder > 0 && !HolderLive( s, now ))
		s.holder = -1;
}

Turn LinkTurns::Request( int from, int to, int who, float now, float waitedFor )
{
	if( who <= 0 )
		return Turn::Go;
	Slot *s = Find( from, to );
	if( !s )
	{
		for( int i = 0; i < kTurnLinks && !s; i++ )
			if( !m_slot[i].used )
				s = &m_slot[i];
		if( !s )
		{
			// the table is full: reuse a slot nobody holds or waits for
			for( int i = 0; i < kTurnLinks && !s; i++ )
			{
				Drop( m_slot[i], now );
				if( m_slot[i].holder <= 0 && m_slot[i].queued == 0 )
					s = &m_slot[i];
			}
		}
		if( !s )
			return Turn::Go;		// every slot is busy: no rule rather than a wrong wait
		s->used = true;
		s->from = from;
		s->to = to;
		s->holder = -1;
		s->queued = 0;
	}
	Drop( *s, now );
	if( s->holder == who )
	{
		s->holderLast = now;
		return Turn::Go;
	}
	// the queue: who is in it keeps his place; a newcomer goes to the back
	int pos = -1;
	for( int k = 0; k < s->queued; k++ )
		if( s->queue[k] == who )
			pos = k;
	if( pos < 0 && s->queued < kTurnQueue )
	{
		pos = s->queued++;
		s->queue[pos] = who;
	}
	if( pos >= 0 )
		s->queueLast[pos] = now;
	const bool free = s->holder <= 0;
	const bool first = pos <= 0;		// the head of the queue (or no room in it: first come)
	if(( free && first ) || waitedFor >= kTurnWaitMax )
	{
		s->holder = who;
		s->holderSince = now;
		s->holderLast = now;
		if( pos >= 0 )
		{
			for( int k = pos; k + 1 < s->queued; k++ )
			{
				s->queue[k] = s->queue[k + 1];
				s->queueLast[k] = s->queueLast[k + 1];
			}
			s->queued--;
		}
		return Turn::Go;
	}
	if( pos < 0 )
		return free ? Turn::Go : Turn::Wait;		// no room in the queue: the one who finds the link free goes
	return Turn::Wait;
}

void LinkTurns::Release( int from, int to, int who )
{
	Slot *s = Find( from, to );
	if( !s )
		return;
	if( s->holder == who )
		s->holder = -1;
	for( int k = 0; k < s->queued; k++ )
		if( s->queue[k] == who )
		{
			for( int j = k; j + 1 < s->queued; j++ )
			{
				s->queue[j] = s->queue[j + 1];
				s->queueLast[j] = s->queueLast[j + 1];
			}
			s->queued--;
			break;
		}
	if( s->holder <= 0 && s->queued == 0 )
		s->used = false;
}

int LinkTurns::Holder( int from, int to, float now ) const
{
	const Slot *s = Find( from, to );
	return s && HolderLive( *s, now ) ? s->holder : 0;
}

int LinkTurns::Queued( int from, int to, float now ) const
{
	const Slot *s = Find( from, to );
	if( !s )
		return 0;
	int n = 0;
	for( int k = 0; k < s->queued; k++ )
		if( now - s->queueLast[k] <= kTurnGrace )
			n++;
	return n;
}

const char *TurnName( Turn t )
{
	return t == Turn::Go ? "go" : ( t == Turn::Wait ? "wait" : "" );
}

int BuildZones( const Zone *brushAndPoint, int nBrushAndPoint, const float ( *sfSpawns )[3], int nSpawns, Zone *out, int cap )
{
	if( !out || cap <= 0 )
		return 0;
	int n = 0;
	if( brushAndPoint && nBrushAndPoint > 0 )
	{
		for( int i = 0; i < nBrushAndPoint && n < cap; i++ )
			out[n++] = brushAndPoint[i];
		return n;
	}
	if( sfSpawns )
		for( int i = 0; i < nSpawns && n < cap; i++ )
			out[n++] = SpawnZone( sfSpawns[i] );
	return n;
}

bool InsideAny( const Zone *zones, int n, const float point[3] )
{
	if( !zones )
		return false;
	for( int i = 0; i < n; i++ )
		if( Inside( zones[i], point ))
			return true;
	return false;
}

bool IsHostageClass( const char *classname )
{
	return EqualsNoCase( classname, kClassname ) || EqualsNoCase( classname, "func_hostage_rescue" ) || EqualsNoCase( classname, "info_hostage_rescue" );
}

bool IsScientistOnCsMap( const char *classname, const char *map )
{
	return EqualsNoCase( classname, "monster_scientist" ) && HasPrefixNoCase( map, "cs_" );
}

bool ShouldRemove( const char *classname, const char *map, bool keepsHostages )
{
	(void)map;
	return IsHostageClass( classname ) && !keepsHostages;
}

bool ReplaceScientist( const char *classname, const char *map, bool keepsHostages )
{
	return keepsHostages && IsScientistOnCsMap( classname, map );
}

tf_round_rules::HostageKiller KillerOf( int attackerTeam )
{
	if( attackerTeam == 1 )
		return tf_round_rules::HostageKiller::Rebel;
	if( attackerTeam == 2 )
		return tf_round_rules::HostageKiller::SpecialForce;
	return tf_round_rules::HostageKiller::None;
}

// ---- P15cm.2 ----

bool SeesFor( float dist, bool lineOfSight, bool alive, bool ghost, float now, float lastAnnouncedForHim )
{
	if( !alive || ghost || !lineOfSight )
		return false;
	if( !( dist <= kSeeRange ))
		return false;
	return now - lastAnnouncedForHim >= kSeeRepeat;
}

bool AimCounts( HeldKind held, bool alive, float dist, float offAxisDeg, bool lineOfSight )
{
	return held == HeldKind::Gun && alive && lineOfSight && dist <= kAimRange && offAxisDeg <= kAimConeDeg;
}

bool StepAim( AimTimer &t, bool aimedNow, float now )
{
	if( aimedNow )
	{
		if( t.since < 0.0f )
			t.since = now;
		if( now - t.since >= kAimHold )
			t.lastAimed = now;	// only an aim held for kAimHold frightens, and it frightens for kScaredLinger more
	}
	else
		t.since = -1.0f;
	return now - t.lastAimed <= kScaredLinger;
}

bool VoiceAllowed( float now, float lastVoice, bool deathOrPain )
{
	return deathOrPain || now - lastVoice >= kVoiceGap;
}

namespace
{
// the CS RED names of sound\hostage\<group> (the .ztmp twins are never listed)
#define HV( g, n ) "hostage/" g "/" n ".wav"
const char *const kWavect[] = { HV( "hwavect", "helpme1" ), HV( "hwavect", "helpme2" ), HV( "hwavect", "hey1" ), HV( "hwavect", "hey2" ), HV( "hwavect", "overhere1" ), HV( "hwavect", "overhere2" ) };
const char *const kSeenByCt[] = { HV( "hseenbyct", "areyousave" ), HV( "hseenbyct", "finallyhere" ), HV( "hseenbyct", "getmeoutta1" ), HV( "hseenbyct", "getmeoutta2" ), HV( "hseenbyct", "imahostage" ),
	HV( "hseenbyct", "rescueme1" ), HV( "hseenbyct", "rescueme2" ), HV( "hseenbyct", "theyregonna" ) };
const char *const kSeenByT[] = { HV( "hseenbyt", "donthurtme1" ), HV( "hseenbyt", "donthurtme2" ), HV( "hseenbyt", "dontkill" ), HV( "hseenbyt", "endpeace" ), HV( "hseenbyt", "nevernegotiate" ),
	HV( "hseenbyt", "nottellanything" ), HV( "hseenbyt", "surrender" ), HV( "hseenbyt", "whatdoyou" ), HV( "hseenbyt", "whyareyou" ) };
const char *const kPain[] = { HV( "hpain", "hpain1" ), HV( "hpain", "hpain2" ), HV( "hpain", "hpain3" ), HV( "hpain", "hpain4" ), HV( "hpain", "hpain5" ), HV( "hpain", "hpain6" ) };
const char *const kDie[] = { HV( "hdie", "hdeath1" ), HV( "hdie", "hdeath2" ), HV( "hdie", "hdeath3" ) };
const char *const kFlash[] = { HV( "hflash", "cantsee" ), HV( "hflash", "myeyes" ) };
const char *const kGrenade[] = { HV( "hgrenade", "grenade1" ), HV( "hgrenade", "grenade2" ), HV( "hgrenade", "run" ), HV( "hgrenade", "watchout" ) };
const char *const kUse[] = { HV( "huse", "getouttahere" ), HV( "huse", "illfollow" ), HV( "huse", "letsdoit" ), HV( "huse", "letsgo" ), HV( "huse", "letshurry" ), HV( "huse", "letsmove" ),
	HV( "huse", "okletsgo" ), HV( "huse", "youlead" ) };
const char *const kUnuse[] = { HV( "hunuse", "comeback" ), HV( "hunuse", "dontleaveme" ), HV( "hunuse", "illstayhere" ), HV( "hunuse", "notleaveme" ), HV( "hunuse", "yeahillstay" ) };
const char *const kRescued[] = { HV( "hrescued", "finally" ), HV( "hrescued", "finallysafe" ), HV( "hrescued", "thankyou" ), HV( "hrescued", "wemadeit1" ), HV( "hrescued", "wemadeit2" ), HV( "hrescued", "wemadeit3" ) };
const char *const kSeeZone[] = { HV( "hseezone", "almostouttahere" ), HV( "hseezone", "almostthere" ), HV( "hseezone", "keepgoing" ), HV( "hseezone", "notfar" ), HV( "hseezone", "thereitis" ) };
const char *const kRetreat[] = { HV( "hretreat", "illgoback1" ), HV( "hretreat", "illgoback2" ), HV( "hretreat", "okokgoing" ), HV( "hretreat", "okokgoing2" ), HV( "hretreat", "sorry1" ), HV( "hretreat", "sorry2" ),
	HV( "hretreat", "sorry3" ) };
#undef HV

struct Group { const char *name; const char *const *files; int count; };
#define GRP( n, a ) { n, a, (int)( sizeof( a ) / sizeof( a[0] )) }
const Group kGroups[] = { GRP( "hwavect", kWavect ), GRP( "hseenbyct", kSeenByCt ), GRP( "hseenbyt", kSeenByT ), GRP( "hpain", kPain ), GRP( "hdie", kDie ), GRP( "hflash", kFlash ), GRP( "hgrenade", kGrenade ),
	GRP( "huse", kUse ), GRP( "hunuse", kUnuse ), GRP( "hrescued", kRescued ), GRP( "hseezone", kSeeZone ), GRP( "hretreat", kRetreat ) };
#undef GRP
constexpr int kGroupCount = (int)( sizeof( kGroups ) / sizeof( kGroups[0] ));

const Group *FindGroup( const char *name )
{
	if( !name )
		return nullptr;
	for( int i = 0; i < kGroupCount; i++ )
		if( EqualsNoCase( kGroups[i].name, name ))
			return &kGroups[i];
	return nullptr;
}
}

int VoiceGroupCount( Voice v )
{
	if( v == Voice::SeenBySf )
		return 2;
	return v < Voice::Count ? 1 : 0;
}

const char *VoiceGroup( Voice v, int alternative )
{
	if( alternative < 0 || alternative >= VoiceGroupCount( v ))
		return nullptr;
	switch( v )
	{
	case Voice::SeenBySf: return alternative == 0 ? "hwavect" : "hseenbyct";
	case Voice::SeenByRebel: return "hseenbyt";
	case Voice::Pain: return "hpain";
	case Voice::Death: return "hdie";
	case Voice::Flashed: return "hflash";
	case Voice::Grenade: return "hgrenade";
	case Voice::Obeyed: return "huse";
	case Voice::Refused: return "hunuse";
	case Voice::Rescued: return "hrescued";
	case Voice::NearZone: return "hseezone";
	case Voice::Flee: return "hretreat";
	default: return nullptr;
	}
}

int VoiceFileCount( const char *group )
{
	const Group *g = FindGroup( group );
	return g ? g->count : 0;
}

const char *VoiceFile( const char *group, int i )
{
	const Group *g = FindGroup( group );
	return ( g && i >= 0 && i < g->count ) ? g->files[i] : nullptr;
}

int VoiceGroupTotal( void ) { return kGroupCount; }

const char *VoiceGroupAt( int i ) { return i >= 0 && i < kGroupCount ? kGroups[i].name : nullptr; }

const char *SeqName( Seq s, int alternative )
{
	struct Row { const char *const *names; int count; };
	static const char *const kIdle[] = { "idle_1", "idle_2", "idle_3", "idle_4", "idle_5", "idle_6", "idle_7", "idle_8" };
	static const char *const kIdleFollow[] = { "idle_following_1", "idle_following_2", "idle_following_3", "idle_following_4", "idle_following_5" };
	static const char *const kScared[] = { "afraid_idle_scared_1", "afraid_idle_scared_2", "afraid_idle_scared_3" };
	static const char *const kScaredFollow[] = { "afraid_idle_following_1", "afraid_idle_following_2", "afraid_idle_following_3" };
	static const char *const kBlinded[] = { "afraid_idle_scared_2" };
	static const char *const kWalk[] = { "walk" };
	static const char *const kRun[] = { "run" };
	static const char *const kWalkScared[] = { "afraid_walk" };
	static const char *const kRunScared[] = { "afraid_run_1", "afraid_run_2", "afraid_run_3", "afraid_run_4" };
	static const char *const kWalkBack[] = { "walk_back" };
	static const char *const kCrouchIdle[] = { "crouch_idle_1" };
	static const char *const kCrouchWalk[] = { "crouch_walk" };
	static const char *const kCrouchScared[] = { "afraid_crouch_idle_1", "afraid_crouch_idle_2" };
	static const char *const kCrouchWalkScared[] = { "afraid_crouch_walk" };
	static const char *const kCowerInto[] = { "cower_into_1", "cower_into_2", "cower_into_3" };
	static const char *const kCowerLoop[] = { "cower_loop_1", "cower_loop_2", "cower_loop_3" };
	static const char *const kCowerExit[] = { "cower_exit_1", "cower_exit_2", "cower_exit_3" };
	static const char *const kSneakIdle[] = { "sneak_idle_1", "sneak_idle_2", "sneak_idle_3" };
	static const char *const kSneakWalk[] = { "sneak_walk" };
	static const char *const kWave[] = { "wave" };
	static const char *const kYes[] = { "yes" };
	static const char *const kNo[] = { "no" };
	static const char *const kFlinch[] = { "flinch_1", "flinch_2", "flinch_3" };
	static const char *const kFlinchLeftArm[] = { "flinch_left_arm" };
	static const char *const kFlinchRightArm[] = { "flinch_right_arm" };
	static const char *const kFlinchLeftLeg[] = { "flinch_left_leg" };
	static const char *const kFlinchRightLeg[] = { "flinch_right_leg" };
	static const char *const kDie[] = { "die_1", "die_2", "die_3" };
	static const char *const kDieHead[] = { "die_1_head", "die_2_head" };
	static const char *const kDieChest[] = { "die_1_chest" };
	static const char *const kDieGut[] = { "die_1_gut", "die_2_gut" };
	static const char *const kDieCrouch[] = { "crouch_die_1", "crouch_die_2" };
	static const char *const kJump[] = { "jump" };
	static const char *const kFall[] = { "fall" };
#define ROW( a ) { a, (int)( sizeof( a ) / sizeof( a[0] )) }
	static const Row kRows[(int)Seq::Count] = {
		ROW( kIdle ),
		ROW( kIdleFollow ),
		ROW( kScared ),
		ROW( kScaredFollow ),
		ROW( kBlinded ),
		ROW( kWalk ),
		ROW( kRun ),
		ROW( kWalkScared ),
		ROW( kRunScared ),
		ROW( kWalkBack ),
		ROW( kCrouchIdle ),
		ROW( kCrouchWalk ),
		ROW( kCrouchScared ),
		ROW( kCrouchWalkScared ),
		ROW( kCowerInto ),
		ROW( kCowerLoop ),
		ROW( kCowerExit ),
		ROW( kSneakIdle ),
		ROW( kSneakWalk ),
		ROW( kWave ),
		ROW( kYes ),
		ROW( kNo ),
		ROW( kFlinch ),
		ROW( kFlinchLeftArm ),
		ROW( kFlinchRightArm ),
		ROW( kFlinchLeftLeg ),
		ROW( kFlinchRightLeg ),
		ROW( kDie ),
		ROW( kDieHead ),
		ROW( kDieChest ),
		ROW( kDieGut ),
		ROW( kDieCrouch ),
		ROW( kJump ),
		ROW( kFall ),
	};
#undef ROW
	if( (int)s < 0 || s >= Seq::Count || alternative < 0 || alternative >= kRows[(int)s].count )
		return nullptr;
	return kRows[(int)s].names[alternative];
}

const char *SeqRoleName( Seq s )
{
	static const char *const kNames[(int)Seq::Count] = {
		"idle",
		"idle-follow",
		"scared",
		"scared-follow",
		"blinded",
		"walk",
		"run",
		"walk-scared",
		"run-scared",
		"walk-back",
		"crouch-idle",
		"crouch-walk",
		"crouch-scared",
		"crouch-walk-scared",
		"cower-into",
		"cower-loop",
		"cower-exit",
		"sneak-idle",
		"sneak-walk",
		"wave",
		"yes",
		"no",
		"flinch",
		"flinch-left-arm",
		"flinch-right-arm",
		"flinch-left-leg",
		"flinch-right-leg",
		"die",
		"die-head",
		"die-chest",
		"die-gut",
		"die-crouch",
		"jump",
		"fall",
	};
	return (int)s >= 0 && s < Seq::Count ? kNames[(int)s] : "";
}

Seq DeathRoleFor( int hitgroup, bool ducked )
{
	if( ducked )
		return Seq::DieCrouch;
	switch( hitgroup )
	{
	case 1: return Seq::DieHead;
	case 2: return Seq::DieChest;
	case 3: return Seq::DieGut;
	default: return Seq::Die;
	}
}

Seq FlinchRoleFor( int hitgroup )
{
	switch( hitgroup )
	{
	case 4: return Seq::FlinchLeftArm;
	case 5: return Seq::FlinchRightArm;
	case 6: return Seq::FlinchLeftLeg;
	case 7: return Seq::FlinchRightLeg;
	default: return Seq::Flinch;
	}
}
//=========================================================
// P15cm.3: calling, the gunfight, the cover spot and following
//=========================================================
float ObeyChance( Trait t, int followingDeaths )
{
	return tf_hostage_memory::ObeyChance( t, followingDeaths );	// P15cm.4 (H33): the base chance minus 10 points per hostage that died while following, with the floors
}

CallResult DecideCall( const CallFacts &f )
{
	if( !f.callerSf )
	{
		// P15cq.3 (H76, H77): a Rebel's Use within 2 m always works (every trait); his second Use stops it; beyond 2 m, with no line of sight or on a Special Force-led hostage it only scares (a cowering one still follows, as for Special Force H22)
		if( f.callerIsLeader )
			return CallResult::StopFollow;
		if( f.controlLedBySf || f.dist > kCloseRange || !f.lineOfSight )
			return CallResult::ScaredOnly;
		return CallResult::RebelLead;
	}
	if( f.callerIsLeader )
		return CallResult::StopFollow;
	if( f.dist > kCallRange || !f.lineOfSight )
		return CallResult::OutOfReach;
	if( f.followsOtherSf )
		return CallResult::Taken;		// P15ct.7 (H97): no take-over while it follows its rescuer: a head shake, no lock
	if( f.refusesCaller )
		return CallResult::Refused;
	if( f.dist <= kCloseRange )
		return CallResult::Follow;
	if( f.cowering || f.trait == Trait::Coward )
		return CallResult::Yield;
	if( f.lockedForCaller )
		return CallResult::Locked;
	if( f.gunfightNear && f.trait == Trait::Neutral )
		return CallResult::GunfightRefused;
	return f.roll * 100.0f < f.obeyChance ? CallResult::Follow : CallResult::RollFailed;
}

const char *CallResultName( CallResult r )
{
	switch( r )
	{
	case CallResult::Follow: return "follow";
	case CallResult::StopFollow: return "stop";
	case CallResult::ScaredOnly: return "scared";
	case CallResult::OutOfReach: return "out-of-reach";
	case CallResult::Refused: return "refused";
	case CallResult::Yield: return "yield";
	case CallResult::Locked: return "locked";
	case CallResult::RollFailed: return "roll-failed";
	case CallResult::GunfightRefused: return "gunfight";
	case CallResult::RebelLead: return "rebel-lead";
	case CallResult::Taken: return "taken";
	default: return "";
	}
}

void AddFight( FightLog &log, const float pos[3], float time, FightEvent kind )
{
	FightMark &m = log.marks[log.next];
	m.pos[0] = pos[0];
	m.pos[1] = pos[1];
	m.pos[2] = pos[2];
	m.time = time;
	m.kind = kind;
	log.next = ( log.next + 1 ) % kFightMarks;
	if( log.count < kFightMarks )
		log.count++;
}

int GunfightNear( const FightLog &log, const float at[3], float now, float radius, float window )
{
	int best = -1;
	float bestDist = 0.0f;
	for( int i = 0; i < log.count; i++ )
	{
		const FightMark &m = log.marks[i];
		const float age = now - m.time;
		if( age < 0.0f || age > window )
			continue;
		const float dx = m.pos[0] - at[0], dy = m.pos[1] - at[1], dz = m.pos[2] - at[2];
		const float d = sqrtf( dx * dx + dy * dy + dz * dz );
		if( d > radius )
			continue;
		if( best < 0 || d < bestDist )
		{
			best = i;
			bestDist = d;
		}
	}
	return best;
}

FightReaction ReactToFight( Trait t, bool following )
{
	if( t == Trait::Coward )
		return FightReaction::FleeToCover;
	if( t == Trait::Neutral && following )
		return FightReaction::Pause;
	return FightReaction::None;
}

int PickCover( const CoverCand *c, int n )
{
	int best = -1;
	for( int i = 0; c && i < n; i++ )
	{
		if( !c[i].reachable || !c[i].hiddenFromFight || c[i].pathLen > kCoverMaxDist )
			continue;
		if( best < 0 || c[i].pathLen < c[best].pathLen )
			best = i;
	}
	return best;
}

FollowMove FollowStep( float dist, bool hasPath, FollowMove last )
{
	if( dist <= kFollowNear )
		return FollowMove::Stand;
	if( !hasPath )
		return FollowMove::Wait;	// P15cm.3b: no route to the leader: it waits where it is at any distance (it never walks at him off a ledge)
	if( dist <= kFollowFar )
		return ( last == FollowMove::Walk || last == FollowMove::Run ) ? FollowMove::Walk : FollowMove::Stand;
	if( last == FollowMove::Walk && dist <= kRunBeyond + kRunHysteresis )
		return FollowMove::Walk;		// P15cm.3b: a walker keeps walking until the leader is 1 m beyond the running range (a hostage hovering at 5 m switched every think)
	return dist <= kRunBeyond ? FollowMove::Walk : FollowMove::Run;
}

const char *FollowMoveName( FollowMove m )
{
	switch( m )
	{
	case FollowMove::Stand: return "stand";
	case FollowMove::Walk: return "walk";
	case FollowMove::Run: return "run";
	case FollowMove::Wait: return "wait";
	default: return "";
	}
}

bool BlocksLeader( float leaderDist, float speedToward )
{
	return leaderDist <= kBlockDist && speedToward > kBlockSpeed;
}

bool HostageMayTake( const LinkFacts &l )
{
	if( l.flags & ( kLinkFlagDouble | kLinkFlagCrouchJump ))
		return false;
	const bool jump = ( l.flags & kLinkFlagJump ) != 0, drop = ( l.derived & kLinkDerivedDropBit ) != 0;
	if( jump && ( l.rise > kMaxJumpRise || l.gap > kMaxJumpGap ))
		return false;
	if(( jump || drop ) && -l.rise > kMaxDrop )
		return false;
	return true;
}

BlockedAction OnBlocked( bool bodyIsLeader, bool slideMoved, float blockedFor, bool rerouteFound, float rerouteLen, float remainingLen )
{
	if( bodyIsLeader )
		return BlockedAction::SideStep;
	if( slideMoved || blockedFor < kBlockedReplan )
		return BlockedAction::Slide;
	if( rerouteFound && rerouteLen <= kBlockedDetour * remainingLen )
		return BlockedAction::Reroute;
	return BlockedAction::Wait;
}

const char *BlockedActionName( BlockedAction a )
{
	switch( a )
	{
	case BlockedAction::Slide: return "slide";
	case BlockedAction::Reroute: return "reroute";
	case BlockedAction::Wait: return "wait";
	case BlockedAction::SideStep: return "sidestep";
	default: return "";
	}
}

bool YieldsTo( const BodyFacts &me, const BodyFacts &other )
{
	if( !other.hostage )
		return true;
	if( me.following != other.following )
		return !me.following;
	if( me.following && fabsf( me.leaderDist - other.leaderDist ) > kYieldLeaderMargin )
		return me.leaderDist > other.leaderDist;
	return me.index > other.index;
}

bool NoRouteHop( float noRouteFor, float leaderDist )
{
	return noRouteFor >= kNoRouteGrace && leaderDist > kFollowNear;
}

// ---- P15cm.5: the hostage HUD ----
static unsigned char ClampByte( int v ) { return (unsigned char)( v < 0 ? 0 : ( v > 255 ? 255 : v )); }

int EncodeCounts( const HudCounts &c, unsigned char out[4] )
{
	out[0] = (unsigned char)kMsgCounts;
	out[1] = ClampByte( c.alive );
	out[2] = ClampByte( c.rescued );
	out[3] = ClampByte( c.dead );
	return 4;
}

int EncodeKilled( int killerIndex, unsigned char out[4] )
{
	out[0] = (unsigned char)kMsgKilled;
	out[1] = (unsigned char)( killerIndex < 1 ? 1 : ( killerIndex > 32 ? 32 : killerIndex ));
	return 2;
}

bool DecodeHostageMsg( const unsigned char *in, int size, int &kind, HudCounts &counts, int &killer )
{
	if( !in || size < 2 )
		return false;
	if( in[0] == kMsgCounts )
	{
		if( size < 4 )
			return false;
		kind = kMsgCounts;
		counts.alive = in[1];
		counts.rescued = in[2];
		counts.dead = in[3];
		return true;
	}
	if( in[0] == kMsgKilled )
	{
		kind = kMsgKilled;
		killer = in[1];
		return true;
	}
	return false;
}

const char *RoundEndText( tf_round_rules::Why w )
{
	switch( w )
	{
	case tf_round_rules::Why::HostagesRescued: return "All hostages have been rescued";
	case tf_round_rules::Why::HostagesNotRescued: return "The hostages have not been rescued";
	case tf_round_rules::Why::LastHostageKilled: return "%s killed the last hostage";
	case tf_round_rules::Why::HostagesDead: return "Every hostage is dead";
	default: return nullptr;
	}
}

bool ShowsHostageCounts( int tfMode, int phase )
{
	return tfMode == 7 && ( phase == (int)tf_round_rules::Phase::Freeze || phase == (int)tf_round_rules::Phase::Live || phase == (int)tf_round_rules::Phase::Ended );
}
}
