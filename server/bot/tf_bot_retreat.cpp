/*
tf_bot_retreat.cpp - Tactical Force P15ba.9: a bot under a flashbang (CTfBot members): the flash state, the sight edge, the Retreat task and the blind fire
The strength is the one the server computes for a human in the bot's place (TF_FlashBlast). Blind (the white screen of a human): no new sighting; Dazzled
(the afterimage fading): sight with the reaction time doubled; Deaf (the muffle): no heard noise. The Retreat task walks to a node out of the threat's line of
fire along the waypoint graph while the view stays on the threat; a weapon with a big magazine fires bursts blindly toward the threat on the way.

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
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_flashbang.h"
#include "weapons/tf_speed.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_chat_server.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot_steer.h"
#include "bot/tf_bot_combat.h"
#include "bot/tf_bot_perception.h"
#include "nav/tf_nav_world.h"
#include <math.h>
#include <string.h>

using namespace tf_bot;

#ifdef TF_DEV_TESTS
extern cvar_t tf_dev_bot_blindfire_cvar;	// -1 roll, 0 / 1 force the once-per-flash roll (tf_bot_manager.cpp)
#endif

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;

int ClassOf( CBasePlayerItem *it )
{
	if( !it )
		return -1;
	const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindById( it->iWeaponID());
	return we ? (int)we->weaponClass : -1;
}

float YawTo( const Vector &from, const Vector &to )
{
	return atan2f( to.y - from.y, to.x - from.x ) * kRad2Deg;
}
}

float CTfBot::ReactionNow( float now ) const
{
	const float r = RowFor( m_difficulty ).reaction;
	return SightNow( now ) == Sight::Dazzled ? r * kDazzleReactionScale : r;
}

Sight CTfBot::SightNow( float now ) const
{
	if( !( m_flashImg > 0.0f ))
		return Sight::Clear;
	return SightAt( BlindLevel( now - m_flashAt, m_flashImg, m_flashT ));
}

void CTfBot::OnFlashed( float img, float tin, float effectTime, const Vector &blast )
{
	CBasePlayer *pl = Player();
	if( !pl )
		return;
	const float now = gpGlobals->time;
	bool replaced = false;
	if( img >= tf_flashbang::kMinStrength )
	{
		const tf_flashbang::Pending running = { m_flashImg, m_flashAt, m_flashT };
		if( !( m_flashImg > 0.0f ) || tf_flashbang::NewFlashWins( running, now, img, effectTime ))
		{
			m_flashAt = now;
			m_flashImg = img;
			m_flashT = effectTime;
			replaced = true;
		}
	}
	if( tf_flashbang::MuffleApplies( tin ))
	{
		const float until = now + tf_flashbang::EffectDuration( tin, effectTime );
		if( until > m_muffleEnd )
			m_muffleEnd = until;
	}
	m_flashFrom = blast;
	if( replaced )
	{
		// the once-per-flash roll of the blind fire (D6): the weapon in hand holds many rounds, and the personality's chance
		CBasePlayerItem *act = pl->m_pActiveItem;
		CBasePlayerWeapon *w = act ? (CBasePlayerWeapon *)act->GetWeaponPtr() : nullptr;
		const int c = ClassOf( act );
		BlindFireIn in = {};
		in.gun = w && w->m_pWeaponContext && c >= 0 && c != kClassEquipment && c != kClassGrenade && c != kClassMelee && c != kClassShield;
		in.maxClip = w ? w->iMaxClip() : 0;
		in.clip = ( w && w->m_pWeaponContext ) ? w->m_pWeaponContext->m_iClip : 0;
		in.roll = RANDOM_FLOAT( 0.0f, 0.9999f );
		in.p = m_personality;
#ifdef TF_DEV_TESTS
		if( tf_dev_bot_blindfire_cvar.value >= 0.0f )
			in.roll = tf_dev_bot_blindfire_cvar.value > 0.0f ? 0.0f : 1.0f;
#endif
		m_blindFire = BlindFireAllowed( in );
		m_burstRounds = 0;
		m_burstSize = RANDOM_LONG( kBlindBurstMin, kBlindBurstMax );
		m_burstPhaseAt = now;
		m_burstPause = 0.0f;
		m_burstClipPrev = -1;
		m_bursts = 0;
	}
	ALERT( at_console, "TFBOT flashed slot=%d img=%.3f tin=%.3f dur=%.2f from=(%.0f %.0f %.0f) blindfire=%d\n", m_index, img, tin, tf_flashbang::EffectDuration( img > tin ? img : tin, effectTime ),
		blast.x, blast.y, blast.z, m_blindFire ? 1 : 0 );
}

// the 10 Hz sight edge: the log line, and the Retreat task while Blind
void CTfBot::BlindCheck( CBasePlayer *pl, float now )
{
	const Sight s = SightNow( now );
	if( (int)s != m_sightLogged )
	{
		if( m_sightLogged >= 0 || s != Sight::Clear )
			ALERT( at_console, "TFBOT sight slot=%d %s t=%.2f\n", m_index, s == Sight::Blind ? "blind" : ( s == Sight::Dazzled ? "dazzled" : "clear" ), now );
		m_sightLogged = (int)s;
		if( s == Sight::Blind && m_za.on )
			ALERT( at_console, "TFBOTZ blind bot=%d action=press-on\n", m_index );
	}
	if( m_za.on )		// P15cp.1 (D1.4): a zombie bot never runs from a flash: it keeps its zombie plan (the blind itself is unchanged)
	{
		if( m_retreat.active && !strcmp( m_retreat.why, "blind" ))
			EndRetreat( "zombie" );
		return;
	}
	if( s == Sight::Blind )
	{
		// the threat: the nearest enemy in memory newer than 3 s (any source but the lenient Server one), else the burst point
		const Vector feet = pl->pev->origin;
		Vector threat = m_flashFrom;
		int ent = 0;
		float best = 1e9f;
		if( now - m_lastSeenAt <= kRetreatThreatFresh )
		{
			threat = m_lastSeenPos;		// an enemy in view just before the flash (the memory entry of a stale sighting is overwritten by the Server note)
			ent = m_lastSeenEnt;
			best = ( threat - feet ).Length();
		}
		for( int k = 0; k < m_mem.Count(); k++ )
		{
			const Entry &e = m_mem.At( k );
			if( e.ent <= 0 || e.src == KnowSource::Server || e.src == KnowSource::Heard || e.src == KnowSource::Hit || now - e.time > kRetreatThreatFresh )		// an enemy entity, not a noise or the blast's own damage
				continue;
			const Vector p( e.pos.x, e.pos.y, e.pos.z );
			const float d = ( p - feet ).Length();
			if( d < best )
			{
				best = d;
				threat = p;
				ent = e.ent;
			}
		}
		if( !m_retreat.active )
		{
			ALERT( at_aiconsole, "TFBOT blind-threat slot=%d ent=%d last-seen-age=%.2f last-seen-ent=%d point=(%.0f %.0f %.0f)\n", m_index, ent, now - m_lastSeenAt, m_lastSeenEnt, threat.x, threat.y, threat.z );
			BeginRetreat( pl, threat, ent, "blind" );
		}
		else if( !strcmp( m_retreat.why, "blind" ))
		{
			m_retreat.threat = threat;		// a second flash keeps the node, the threat point is refreshed
			if( ent > 0 )
				m_retreat.threatEnt = ent;
		}
	}
	else if( m_retreat.active && !strcmp( m_retreat.why, "blind" ))
		EndRetreat( "sight" );
}

void CTfBot::BeginRetreat( CBasePlayer *pl, const Vector &threat, int threatEnt, const char *why )
{
	const float now = gpGlobals->time;
	m_retreat = RetreatState();
	m_retreat.active = true;
	m_retreat.threat = threat;
	m_retreat.threatEnt = threatEnt;
	m_retreat.startAt = now;
	m_retreat.until = !strcmp( why, "blind" ) ? m_flashAt + tf_flashbang::EffectDuration( m_flashImg, m_flashT ) + 0.5f : now + 6.0f;
	strncpy( m_retreat.why, why, sizeof( m_retreat.why ) - 1 );
	m_retreat.why[sizeof( m_retreat.why ) - 1] = 0;
	m_tasks.Push( TaskStack::Make( TaskId::Retreat, threatEnt, m_retreat.until ));
	SetFace( true, threatEnt, threat );
	m_triggerDown = false;
	{ tf_bot_chat_server::PlanDetail pd; pd.why = why; tf_bot_chat_server::Plan( pl, !strcmp( why, "blind" ) ? tf_bot_chat::Event::PlanRetreatBlind : tf_bot_chat::Event::PlanRetreat, pd ); }		// P15co.6
}

void CTfBot::EndRetreat( const char *why )
{
	if( !m_retreat.active )
		return;
	ALERT( at_console, "TFBOT retreat end slot=%d why=%s max-back=%.0f\n", m_index, why, m_retreat.maxBack );
	m_retreat.active = false;
	strncpy( m_retreatEnd, why, sizeof( m_retreatEnd ) - 1 );
	m_retreatEnd[sizeof( m_retreatEnd ) - 1] = 0;
	m_tasks.Remove( TaskId::Retreat );
	SetFace( false, 0, Vector( 0, 0, 0 ));
	m_follower.Clear();
	m_goalNode = -1;
	m_blindFire = false;
}

// the nearest node out of the threat's line of fire (else the farthest from the threat), on the graph. 1 = chosen (m_retreat.node), 0 = none (the bot backs straight
// away), -1 = the path search budget of this frame is spent: ask again next frame (the nodes found unusable are remembered)
int CTfBot::PickRetreat( CBasePlayer *pl )
{
	if( !tf_bot_nav::Available())
	{
		ALERT( at_console, "TFBOT retreat slot=%d why=%s threat=%d node=-1 cover=0 away=0 note=no-waypoints\n", m_index, m_retreat.why, m_retreat.threatEnt );
		return 0;
	}
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	const Vector threat = m_retreat.threat;
	const int from = tf_nav_world::NearestReachableNode( feet, tf_bot_nav::kMask, m_edict );
	if( from < 0 )
	{
		ALERT( at_console, "TFBOT retreat slot=%d why=%s threat=%d node=-1 cover=0 away=0 note=no-start-node\n", m_index, m_retreat.why, m_retreat.threatEnt );
		return 0;
	}
	int cand[32];
	const int n = tf_nav_world::Graph().NearestCandidates( tf_nav_world::FromVector( feet ), tf_bot_nav::kMask, kRetreatRadius, cand, 32 );
	RetreatCand rc[32];
	int nodeOf[32];
	int m = 0;
	Vector tb = feet - threat;
	tb.z = 0.0f;
	const float tbLen = tb.Length();
	for( int i = 0; i < n && m < 32; i++ )
	{
		bool rejected = cand[i] == from;
		for( int k = 0; k < m_retreat.nRejected; k++ )
			if( m_retreat.rejected[k] == cand[i] )
				rejected = true;
		if( rejected )
			continue;
		const Vector at = tf_nav_world::ToVector( tf_nav_world::Graph().At( cand[i] ).floor );
		Vector bv = at - feet;
		bv.z = 0.0f;
		const float bl = bv.Length();
		RetreatCand c = {};
		c.dist = ( at - feet ).Length();
		c.threatDist = ( at - threat ).Length();
		const float cosA = ( bl > 1.0f && tbLen > 1.0f ) ? DotProduct( bv, tb ) / ( bl * tbLen ) : 1.0f;
		c.awayDeg = acosf( bound( -1.0f, cosA, 1.0f )) * kRad2Deg;
		c.reachable = true;		// verified for the chosen one below (a path search each)
		TraceResult tr;
		UTIL_TraceLine( threat, at + Vector( 0, 0, 36 ), ignore_monsters, nullptr, &tr );
		c.blockedFromThreat = tr.flFraction < 1.0f;
		rc[m] = c;
		nodeOf[m++] = cand[i];
	}
	if( m_spacingBase && m > 1 )
	{
		// P15bb.5 D6: a node by a teammate is dropped when another one remains
		RetreatCand keepC[32];
		int keepN[32], keep = 0;
		for( int i = 0; i < m; i++ )
			if( !SpacingNodeTaken( pl, tf_nav_world::ToVector( tf_nav_world::Graph().At( nodeOf[i] ).floor )))
			{
				keepC[keep] = rc[i];
				keepN[keep++] = nodeOf[i];
			}
		if( keep > 0 && keep < m )
		{
			for( int i = 0; i < keep; i++ )
			{
				rc[i] = keepC[i];
				nodeOf[i] = keepN[i];
			}
			m = keep;
		}
	}
	static tf_nav::Path path;
	for( int tries = 0; tries < 3; tries++ )
	{
		const int pick = PickRetreatNode( rc, m );
		if( pick < 0 )
		{
			ALERT( at_console, "TFBOT retreat slot=%d why=%s threat=%d node=-1 cover=0 away=0 note=no-node\n", m_index, m_retreat.why, m_retreat.threatEnt );
			return 0;
		}
		const tf_nav::SearchResult r = tf_nav_world::FindPath( from, nodeOf[pick], tf_bot_nav::kMask, &m_blacklist, gpGlobals->time, path );
		if( r == tf_nav::SearchResult::Busy )
			return -1;
		bool usable = r == tf_nav::SearchResult::Found && path.count > 0;
		for( int k = 0; k < path.count && k < 3 && usable; k++ )
		{
			// the first nodes of the walk must not lead toward the threat (the bot would walk up to him before it turns away)
			Vector leg = tf_nav_world::ToVector( tf_nav_world::Graph().At( path.nodes[k] ).floor ) - feet, ta = feet - threat;
			leg.z = ta.z = 0.0f;
			if( leg.Length() > kRetreatMinDist && ta.Length() > 1.0f && acosf( bound( -1.0f, DotProduct( leg, ta ) / ( leg.Length() * ta.Length()), 1.0f )) * kRad2Deg > kRetreatMaxAwayDeg )
				usable = false;
		}
		if( usable )
			for( int k = 0; k + 1 < path.count && usable; k++ )
			{
				const tf_nav::Node &nd = tf_nav_world::Graph().At( path.nodes[k] );
				for( int sl = 0; sl < nd.linkCount; sl++ )
					if( nd.links[sl].to == path.nodes[k + 1] && tf_nav::StyleFor( tf_nav_world::Graph(), path.nodes[k], sl, tf_bot_nav::kMask ) == tf_nav::MoveStyle::Ladder )
						usable = false;		// a ladder on the way: never a retreat
			}
		if( !usable )
		{
			rc[pick].reachable = false;
			if( m_retreat.nRejected < 16 )
				m_retreat.rejected[m_retreat.nRejected++] = nodeOf[pick];
			continue;
		}
		m_retreat.node = nodeOf[pick];
		m_retreat.cover = rc[pick].blockedFromThreat;
		ALERT( at_console, "TFBOT retreat slot=%d why=%s threat=%d node=%d cover=%d away=%.0f%s\n", m_index, m_retreat.why, m_retreat.threatEnt, m_retreat.node, m_retreat.cover ? 1 : 0, rc[pick].awayDeg,
			m_retreat.cover ? "" : " note=no-cover" );
		return 1;
	}
	return -1;
}

// no node to go to: back straight away from the threat in steps of 1 s, the view on him
void CTfBot::BackAway( CBasePlayer *pl, float dt )
{
	const float now = gpGlobals->time;
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	const float threatYaw = YawTo( pl->pev->origin, m_retreat.threat );
	if( now >= m_retreat.awayAt )
	{
		m_retreat.awayAt = now + 1.0f;
		const float offs[5] = { 0.0f, 45.0f, -45.0f, 90.0f, -90.0f };
		m_retreat.awayYaw = NormalizeAngle( threatYaw + 180.0f );		// stands still when every way is blocked
		bool found = false;
		for( int i = 0; i < 5 && !found; i++ )
		{
			const float y = NormalizeAngle( threatYaw + 180.0f + offs[i] );
			const float r = y / kRad2Deg;
			const Vector a = feet + Vector( 0, 0, 24 );
			TraceResult tr;
			UTIL_TraceLine( a, a + Vector( cosf( r ), sinf( r ), 0 ) * 90.0f, ignore_monsters, pl->edict(), &tr );
			if( tr.flFraction >= 1.0f )
			{
				m_retreat.awayYaw = y;
				found = true;
			}
		}
		m_retreat.backing = found;
	}
	const float rate = RowFor( m_difficulty ).turnRate;
	m_viewYaw = TurnToward( m_viewYaw, FacedLookYaw( true, true, threatYaw, m_retreat.awayYaw ), rate * 1.5f, dt );
	const Vector chest = m_retreat.threat;
	const Vector d = chest - pl->EyePosition();
	const float h = sqrtf( d.x * d.x + d.y * d.y );
	const float pit = bound( -kFacePitchClamp, atan2f( -d.z, h < 1.0f ? 1.0f : h ) * kRad2Deg, kFacePitchClamp );
	m_viewPitch = TurnToward( m_viewPitch, pit, rate, dt );
	float fwd = 0.0f, side = 0.0f;
	if( m_retreat.backing )
	{
		const float speed = pl->pev->maxspeed > 1.0f ? pl->pev->maxspeed : tf_speed::kBaseMaxSpeed;
		MoveFromDirection( m_viewYaw, m_retreat.awayYaw, speed, fwd, side );
	}
	Send( pl, fwd, side, 0.0f, 0, dt );
}

// blind bursts toward the threat point with an extra error; the weapon's own cone and sustained-fire accuracy apply on top
void CTfBot::BlindFireStep( CBasePlayer *pl, float now, const Vector &threat, bool &attack )
{
	attack = false;
	if( !m_blindFire )
		return;
	CBasePlayerItem *act = pl->m_pActiveItem;
	CBasePlayerWeapon *w = act ? (CBasePlayerWeapon *)act->GetWeaponPtr() : nullptr;
	if( !w || !w->m_pWeaponContext )
	{
		m_blindFire = false;
		return;
	}
	const int clip = w->m_pWeaponContext->m_iClip;
	if( m_burstClipPrev >= 0 && clip < m_burstClipPrev )
		m_burstRounds += m_burstClipPrev - clip;
	m_burstClipPrev = clip;
	const Vector eye = pl->EyePosition();
	Vector axis = threat - eye;
	const float dist = axis.Length();
	if( dist > 1.0f )
		axis = axis * ( 1.0f / dist );
	BlindBurstIn in = {};
	in.blind = SightNow( now ) == Sight::Blind;
	in.frozen = tf_mode::RoundFrozen();
	in.friendInLine = tf_bot_perception::FriendInLine( pl, axis, dist );
	in.clip = clip;
	in.sincePhase = now - m_burstPhaseAt;
	in.roundsInBurst = m_burstRounds;
	in.burstSize = m_burstSize;
	in.pause = m_burstPause;
	const BlindBurstOut out = DecideBlindBurst( in );
	if( out.stop )
	{
		m_blindFire = false;
		return;
	}
	if( out.startPause )
	{
		ALERT( at_console, "TFBOT blindfire slot=%d rounds=%d clip=%d\n", m_index, m_burstRounds, clip );
		m_bursts++;
		m_burstPhaseAt = now;
		m_burstPause = RANDOM_FLOAT( kBlindPauseMin, kBlindPauseMax );
		m_burstRounds = 0;
		m_burstSize = RANDOM_LONG( kBlindBurstMin, kBlindBurstMax );
		return;
	}
	if( !out.attack )
		return;
	attack = true;
	const float err = kBlindSpreadDeg;
	m_fireYaw = YawTo( eye, threat ) + RANDOM_FLOAT( -err, err );
	const float h = sqrtf( ( threat.x - eye.x ) * ( threat.x - eye.x ) + ( threat.y - eye.y ) * ( threat.y - eye.y ));
	m_firePitch = atan2f( -( threat.z - eye.z ), h < 1.0f ? 1.0f : h ) * kRad2Deg + RANDOM_FLOAT( -err, err );
	m_hasFire = true;
}

void CTfBot::RetreatStep( CBasePlayer *pl, float dt )
{
	const float now = gpGlobals->time;
	if( !m_retreat.active )
	{
		m_tasks.Remove( TaskId::Retreat );
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	if( now > m_retreat.until )
	{
		EndRetreat( "time" );
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	// the threat's current position while he is known (a sighting or the lenient Server position), else the last point
	if( m_retreat.threatEnt > 0 )
	{
		const Entry *e = m_mem.LastKnown( m_retreat.threatEnt );
		if( e && now - e->time < 1.0f )
			m_retreat.threat = Vector( e->pos.x, e->pos.y, e->pos.z );
	}
	SetFace( true, m_retreat.threatEnt, m_retreat.threat );
	const float threatYaw = YawTo( pl->pev->origin, m_retreat.threat );
	if( now - m_retreat.startAt > 1.0f )
	{
		const float back = fabsf( NormalizeAngle( m_viewYaw - threatYaw ));
		if( back > m_retreat.maxBack )
			m_retreat.maxBack = back;
	}
	if( !m_retreat.planned )
	{
		const int pick = PickRetreat( pl );
		if( pick >= 0 )
		{
			m_retreat.planned = true;
			if( pick == 0 )
				m_retreat.node = -1;
		}
		else if( ++m_retreat.planFails > 30 )
		{
			m_retreat.planned = true;		// the search budget stayed spent: back away instead
			m_retreat.node = -1;
		}
	}
#ifdef TF_DEV_TESTS
	if( now >= m_retreat.sampleAt )
	{
		// the walk against the view: the angle between the view and the threat, and the speed along the line away from the threat (+ = backing away)
		m_retreat.sampleAt = now + 0.25f;
		Vector away = pl->pev->origin - m_retreat.threat;
		away.z = 0.0f;
		const float al = away.Length();
		const float along = al > 1.0f ? DotProduct( pl->pev->velocity, away * ( 1.0f / al )) : 0.0f;
		ALERT( at_aiconsole, "TFBOT retreat step slot=%d t=%.2f view-off=%.0f speed=%.0f away-speed=%.0f node=%d\n", m_index, now - m_retreat.startAt, fabsf( NormalizeAngle( m_viewYaw - threatYaw )),
			Vector( pl->pev->velocity.x, pl->pev->velocity.y, 0 ).Length(), along, m_retreat.node );
	}
#endif
	bool attack = false;
	BlindFireStep( pl, now, m_retreat.threat, attack );
	m_extraButtons = attack ? tf_bot::kBtnAttack : 0;
	m_triggerDown = attack;
	if( !m_retreat.planned )
	{
		BackAway( pl, dt );		// the pick waits for a search slot: back away meanwhile
		return;
	}
	if( m_retreat.node >= 0 && !m_retreat.arrived )
	{
		if( !m_follower.Active())
		{
			if( !PlanTo( pl, m_retreat.node ))
			{
				if( ++m_retreat.planFails > 30 )
					m_retreat.node = -1;
				BackAway( pl, dt );		// no search slot this frame: keep backing away
				return;
			}
		}
		if( m_follower.Active())
		{
			m_arrived = false;
			StepWalk( pl, dt );
			if( m_arrived )
				m_retreat.arrived = true;
			return;
		}
	}
	if( m_retreat.node >= 0 )
	{
		// at the node: face the threat, crouch on a crouch node, wait for the sight to return
		const bool crouch = ( tf_nav_world::Graph().At( m_retreat.node ).flags & tf_nav::kNodeCrouch ) != 0;
		Look( pl, m_retreat.threat, dt, 1.0f );
		Send( pl, 0.0f, 0.0f, 0.0f, crouch ? tf_bot::kBtnDuck : 0, dt );
		return;
	}
	BackAway( pl, dt );
}
