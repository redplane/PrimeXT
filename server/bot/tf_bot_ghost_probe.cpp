/*
tf_bot_ghost_probe.cpp - Tactical Force P15cl.3: Special Force bots fire probing shots to find ghosts (CTfBot members, the team cue, the evidence of a death)
A bot that is not fighting and has heard nothing fires 1 or 2 single shots at a place a ghost could be, every few seconds; a shot that hurts a ghost makes the bot attack and its
Special Force bot teammates near it get a cue. The pure rules are in game_shared/bot/tf_bot_ghost_probe.h. Only a Special Force bot in a Ghost match is touched.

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
#include "tf_ghost_server.h"
#include "tf_teams.h"
#include "nav/tf_nav_world.h"
#include "bot/tf_bot_nav.h"
#include "weapons/tf_weapon_registry.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_ghost_server.h"
#include "bot/tf_bot_ghost_probe.h"
#include <math.h>

using namespace tf_bot;

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;
constexpr float kNoticeFresh = 0.35f;
constexpr float kChestUp = 28.0f;
constexpr int kMaxCand = 64;

struct SfDeath { Vector at; float time; };
SfDeath g_deaths[4] = { { Vector( 0, 0, 0 ), -100.0f }, { Vector( 0, 0, 0 ), -100.0f }, { Vector( 0, 0, 0 ), -100.0f }, { Vector( 0, 0, 0 ), -100.0f } };
int g_deathNext = 0;

Vec3 ToVec3( const Vector &v )
{
	return Vec3{ v.x, v.y, v.z };
}

Vector ToVector( const Vec3 &v )
{
	return Vector( v.x, v.y, v.z );
}

float YawDelta( float a, float b )
{
	float d = fmodf( a - b, 360.0f );
	if( d > 180.0f )
		d -= 360.0f;
	else if( d < -180.0f )
		d += 360.0f;
	return fabsf( d );
}
}

namespace tf_ghost_bot
{
void OnSfKilledByGhost( const Vector &where, float now )
{
	g_deaths[g_deathNext & 3] = SfDeath{ where, now };
	g_deathNext++;
}

bool SfDeathNear( const Vector &from, float now, Vector &at )
{
	float best = tf_bot::kEvidenceNearM * tf_bot::kUnitsPerMeter;
	bool found = false;
	for( int i = 0; i < 4; i++ )
	{
		if( now < g_deaths[i].time || now - g_deaths[i].time > tf_bot::kEvidenceFresh )
			continue;
		const float d = ( g_deaths[i].at - from ).Length();
		if( d <= best )
		{
			best = d;
			at = g_deaths[i].at;
			found = true;
		}
	}
	return found;
}

void ResetDeaths( void )
{
	for( int i = 0; i < 4; i++ )
		g_deaths[i].time = -100.0f;
}
}

bool CTfBot::GhostFocused( int ghost, float now ) const
{
	return ghost > 0 && ghost < 33 && now - m_ghs.focusAt[ghost] <= kNoticeFresh;
}

void CTfBot::NoteGhostFocus( int ghost, float now )
{
	if( ghost > 0 && ghost < 33 )
		m_ghs.focusAt[ghost] = now;
}

void CTfBot::GhostEvidence( const Vector &at, float now )
{
	m_gp.evidenceAt = now;
	m_gp.evidence = ToVec3( at );
}

// D1: a walking ghost in sight (or brushing past within 3 m) is not a lock-on target: it is a guess (a cue at his position, +-10 % of the distance), and during an attack it moves the attack point
void CTfBot::OnGhostGlimpse( int ghost, const Vector &at, float distU, float now )
{
	if( ghost <= 0 || ghost >= 33 )
		return;
	GhostEvidence( at, now );
	CheckState &s = m_ghs.check;
	if( s.phase == CheckPhase::Attack && s.ghost == ghost )
	{
		s.point = ToVec3( at );
		m_gp.knownAt = now;
	}
	const float err = distU * 0.1f;
	Cue c = { ghost, Vec3{ at.x + RANDOM_FLOAT( -err, err ), at.y + RANDOM_FLOAT( -err, err ), at.z }, now, distU };
	const float before = m_ghs.cueAt[ghost];
	NoteGhostCue( c );
	if( m_ghs.cueAt[ghost] != before )
	{
		m_gp.glimpses++;
		ALERT( at_console, "TFBOT ghost-cue slot=%d ghost=%d kind=glimpse dist=%.1f\n", m_index, ghost, distU / kUnitsPerMeter );
	}
}

// D5: a Special Force teammate's shot hurt a ghost at `at`: a bot within 20 m with a clear line gets a cue there
void CTfBot::OnGhostTeamCue( int fromSlot, int ghost, const Vector &at, float now )
{
	CBasePlayer *pl = (CBasePlayer *)CBaseEntity::Instance( m_edict );
	if( !pl || !pl->IsPlayer() || !pl->IsAlive() || pl->m_tfTeam != tf_teams::Team::SpecialForce || Kicking())
		return;
	const Vector eye = pl->EyePosition();
	const float d = ( at - eye ).Length();
	if( d > kTeamCueM * kUnitsPerMeter )
		return;
	TraceResult tr;
	UTIL_TraceLine( eye, at + Vector( 0, 0, kChestUp ), ignore_monsters, m_edict, &tr );
	if( tr.flFraction < 1.0f )
		return;
	const float err = d * 0.1f;
	Cue c = { ghost, Vec3{ at.x + RANDOM_FLOAT( -err, err ), at.y + RANDOM_FLOAT( -err, err ), at.z }, now, d };
	const float before = m_ghs.cueAt[ghost];
	NoteGhostCue( c );
	if( m_ghs.cueAt[ghost] != before )
	{
		m_gp.teamCues++;
		ALERT( at_console, "TFBOT ghost-cue slot=%d ghost=%d kind=team dist=%.1f from=%d\n", m_index, ghost, d / kUnitsPerMeter, fromSlot );
	}
}

bool CTfBot::GhostEvidenceNear( CBasePlayer *pl, float now, Vector &at )
{
	const Vector org = pl->pev->origin;
	if( now - m_gp.evidenceAt <= kEvidenceFresh )
	{
		const Vector e = ToVector( m_gp.evidence );
		if(( e - org ).Length() <= kEvidenceNearM * kUnitsPerMeter )
		{
			at = e;
			return true;
		}
	}
	return tf_ghost_bot::SfDeathNear( org, now, at );
}

void CTfBot::GhostProbeEnd( CBasePlayer *pl, float now, const char *why )
{
	CheckState &s = m_ghs.check;
	if( s.phase == CheckPhase::Probe )
		s.phase = CheckPhase::Listen;
	s.lastCheckEnd = now;
	m_ghs.pressed = false;
	m_triggerDown = false;
	Vector at;
	const bool ev = pl && GhostEvidenceNear( pl, now, at );
	m_gp.nextProbeAt = now + ProbeGap( m_difficulty, ev, RANDOM_FLOAT( 0.0f, 1.0f ));
	ALERT( at_aiconsole, "TFBOT ghost-probe-end slot=%d why=%s next=+%.1f\n", m_index, why, m_gp.nextProbeAt - now );
}

// D3: the probe gap is over: score the places the bot can see 3 - 15 m away and turn to one. True: the Probe phase began (its first shot comes in this step).
bool CTfBot::GhostProbeStart( CBasePlayer *pl, float now, CBasePlayerWeapon *w, int wclass, int clip )
{
#ifdef TF_DEV_TESTS
	if( CVAR_GET_FLOAT( "tf_dev_ghost_probe" ) == 0.0f )
		return false;
#endif
	GhostProbe &p = m_gp;
	CheckState &s = m_ghs.check;
	Vector evAt( 0, 0, 0 );
	const bool evNear = GhostEvidenceNear( pl, now, evAt );
	if( p.nextProbeAt < 0.0f )
	{
		p.nextProbeAt = now + ProbeGap( m_difficulty, evNear, RANDOM_FLOAT( 0.0f, 1.0f ));
		return false;
	}
	// a fresh sign of a ghost shortens a gap drawn before it: never wait longer than the evidence gap
	const float evGap = ProbeGap( m_difficulty, true, 1.0f );
	if( evNear && p.nextProbeAt - now > evGap )
		p.nextProbeAt = now + evGap;
	if( now < p.nextProbeAt || now - s.lastCheckEnd < kCheckRearm )
		return false;
	const int magazine = w->iMaxClip();
	if( !ProbeAllowed( clip, magazine ))
	{
		// the magazine is low: reload first (the shared reload press) while a whole spare magazine remains
		const int ai = w->PrimaryAmmoIndex();
		const bool reloading = w->m_pWeaponContext && w->m_pWeaponContext->m_fInReload != 0;
		if( magazine > 0 && !reloading && ai >= 0 && pl->m_rgAmmo[ai] >= magazine && now - p.reloadAt > 3.0f )
		{
			p.reloadAt = now;
			m_wantReload = true;
		}
		p.nextProbeAt = now + 1.0f;
		return false;
	}
	if( !tf_bot_nav::Available())
	{
		p.nextProbeAt = now + 1.0f;
		return false;
	}
	const tf_nav::Graph &gr = tf_nav_world::Graph();
	const Vector eye = pl->EyePosition();
	int cand[kMaxCand];
	const int n = gr.NearestCandidates( tf_nav_world::FromVector( pl->pev->origin ), tf_bot_nav::kMask, kProbeMaxM * kUnitsPerMeter, cand, kMaxCand );
	// the living Special Force teammates (humans too)
	CBasePlayer *mates[32];
	int nm = 0;
	for( int i = 1; i <= gpGlobals->maxClients && nm < 32; i++ )
	{
		CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( o && o != pl && o->IsPlayer() && o->IsAlive() && o->m_tfTeam == pl->m_tfTeam )
			mates[nm++] = o;
	}
	float score[kMaxCand];
	Vector floor[kMaxCand];
	bool behindOf[kMaxCand], narrowOf[kMaxCand], evOf[kMaxCand];
	for( int i = 0; i < n; i++ )
	{
		const tf_nav::Node &node = gr.At( cand[i] );
		floor[i] = tf_nav_world::ToVector( node.floor );
		const Vector pt = floor[i] + Vector( 0, 0, kChestUp );
		const Vector d = pt - eye;
		ProbePointIn in = {};
		in.distU = d.Length();
		score[i] = -1.0f;
		if( in.distU < kProbeMinM * kUnitsPerMeter || in.distU > kProbeMaxM * kUnitsPerMeter )
			continue;
		TraceResult tr;
		UTIL_TraceLine( eye, pt, ignore_monsters, m_edict, &tr );
		in.clearLine = tr.flFraction >= 1.0f;
		const float yawTo = atan2f( d.y, d.x ) * kRad2Deg;
		in.behind = YawDelta( yawTo, m_viewYaw ) > kProbeBehindDeg;
		for( int k = 0; k < nm; k++ )
		{
			const Vector m = mates[k]->pev->origin;
			if(( m - floor[i] ).Length() < kProbeTeammateM * kUnitsPerMeter )
				in.nearTeammate = true;
			const Vector md = m + Vector( 0, 0, kChestUp ) - eye;
			const float ml = md.Length();
			if( ml > 1.0f && ml < in.distU + 40.0f )
			{
				const float c = DotProduct( md, d ) / ( ml * in.distU );
				if( acosf( bound( -1.0f, c, 1.0f )) * kRad2Deg <= kProbeTeammateLineDeg )
					in.inTeammateLine = true;
			}
		}
		for( int k = 0; k < 4; k++ )
			if( now - p.ringAt[k] <= kProbeRepeatS && ( floor[i] - ToVector( p.ring[k] )).Length() <= kProbeRepeatM * kUnitsPerMeter )
				in.probedRecently = true;
		in.nearEvidence = evNear && ( floor[i] - evAt ).Length() <= kProbeEvidencePointM * kUnitsPerMeter;
		in.narrow = node.linkCount <= 2;
		behindOf[i] = in.behind;
		narrowOf[i] = in.narrow;
		evOf[i] = in.nearEvidence;
		score[i] = ScoreProbePoint( in );
	}
	const int pick = PickProbePoint( score, n, RANDOM_FLOAT( 0.0f, 1.0f ));
	if( pick < 0 )
	{
		p.nextProbeAt = now + 1.0f;
		return false;
	}
	const WeaponKind kind = KindOf( wclass );
	const int shots = ProbeShots( kind, RANDOM_FLOAT( 0.0f, 1.0f ));
	s.phase = CheckPhase::Probe;
	s.ghost = 0;
	s.point = ToVec3( floor[pick] );
	s.shotsLeft = shots;
	s.nextShotAt = now;
	m_ghs.checkStart = now;
	m_ghs.pressAt = -100.0f;
	m_ghs.pressed = false;
	p.probes++;
	p.lastPoint = s.point;
	p.lastProbeDist = ( floor[pick] + Vector( 0, 0, kChestUp ) - eye ).Length();
	p.lastProbeScore = score[pick];
	p.lastProbeBehind = behindOf[pick];
	p.lastProbeEvidence = evOf[pick];
	p.lastProbeNarrow = narrowOf[pick];
	p.shotsTotal = shots;
	p.ring[p.ringNext & 3] = s.point;
	p.ringAt[p.ringNext & 3] = now;
	p.ringNext++;
	ALERT( at_console, "TFBOT ghost-probe slot=%d dist=%.1f score=%.1f behind=%d evidence=%d narrow=%d shots=%d\n", m_index, p.lastProbeDist / kUnitsPerMeter, p.lastProbeScore, p.lastProbeBehind ? 1 : 0,
		p.lastProbeEvidence ? 1 : 0, p.lastProbeNarrow ? 1 : 0, shots );
	return true;
}
