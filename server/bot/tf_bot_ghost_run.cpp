/*
tf_bot_ghost_run.cpp - Tactical Force P15cf.9: Special Force bots hunt ghosts by "shooting to check" (CTfBot members, the footstep cues)
A ghost is invisible, so a Special Force bot knows him only by what a player could sense (notice rule, tf_bot_perception.cpp), hears his running footsteps, answers an
unseen noise with 2 or 3 single checking shots, and attacks around the last hit point for 3 s when a checking shot draws blood (each new hit restarts the 3 s).
The pure rules are in game_shared/bot/tf_bot_ghost.h. Only a Special Force bot in a Ghost match is touched; every other bot and game play is unchanged.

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
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_trigger_mode.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_ghost_server.h"
#include "bot/tf_bot_perception.h"
#include "bot/tf_bot_steer.h"
#include <math.h>

using namespace tf_bot;

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;
constexpr float kNoticeFresh = 0.35f;		// s: a notice is "now" for this long (perception runs at 10 Hz)
constexpr float kCheckGiveUp = 4.0f;		// s: a check that cannot fire (no ammo, a teammate in the line, a weapon that never answers) ends
constexpr float kPressRetry = 0.6f;		// s: a press that fired no round is repeated

bool IsSf( CBasePlayer *pl )
{
	return pl && pl->m_tfTeam == tf_teams::Team::SpecialForce;
}

int ClassOf( CBasePlayerItem *it )
{
	const tf_weapon_registry::WeaponEntry *we = it ? tf_weapon_registry::FindById( it->iWeaponID()) : nullptr;
	return we ? (int)we->weaponClass : -1;
}

CBasePlayerWeapon *GunOf( CBasePlayerItem *it )
{
	return it ? (CBasePlayerWeapon *)it->GetWeaponPtr() : nullptr;
}

bool IsGunClass( int c )
{
	return c >= 0 && c != kClassEquipment && c != kClassGrenade && c != kClassMelee && c != kClassShield;
}

Vec3 ToVec3( const Vector &v )
{
	return Vec3{ v.x, v.y, v.z };
}
}

// ---- per-bot state ----
void CTfBot::NoteGhostCue( const Cue &c )
{
	if( c.ghost <= 0 || c.ghost >= 33 )
		return;
	if( c.time - m_ghs.cueAt[c.ghost] < kCueGap )
		return;
	m_ghs.cueAt[c.ghost] = c.time;
	// one slot per ghost (the newest replaces the old one), else the oldest slot
	int slot = -1;
	for( int i = 0; i < m_ghs.cueCount; i++ )
		if( m_ghs.cues[i].ghost == c.ghost )
			slot = i;
	if( slot < 0 )
	{
		if( m_ghs.cueCount < 6 )
			slot = m_ghs.cueCount++;
		else
		{
			slot = 0;
			for( int i = 1; i < 6; i++ )
				if( m_ghs.cues[i].time < m_ghs.cues[slot].time )
					slot = i;
		}
	}
	m_ghs.cues[slot] = c;
}

void CTfBot::NoteGhostHitBy( int ghost, const Vector &at, float now )
{
	if( ghost <= 0 || ghost >= 33 )
		return;
	m_ghs.hitAt[ghost] = now;
	m_ghs.hitPosX[ghost] = at.x;
	m_ghs.hitPosY[ghost] = at.y;
	m_ghs.hitPosZ[ghost] = at.z;
	m_ghs.hitCued[ghost] = false;
}

float CTfBot::SinceHitByGhost( int ghost, float now ) const
{
	if( ghost <= 0 || ghost >= 33 || m_ghs.hitAt[ghost] < -50.0f )
		return -1.0f;
	return now - m_ghs.hitAt[ghost];
}

void CTfBot::NoteGhostNoticed( int ghost, float now, NoticeWhy why, float distU )
{
	if( ghost <= 0 || ghost >= 33 )
		return;
	const bool fresh = now - m_ghs.noticedAt[ghost] <= kNoticeFresh;
	m_ghs.noticedAt[ghost] = now;
	if( !fresh || now - m_ghs.noticeLogAt[ghost] > 2.0f )
	{
		m_ghs.noticeLogAt[ghost] = now;
		ALERT( at_console, "TFBOT ghost-notice slot=%d ghost=%d why=%s dist=%.1f\n", m_index, ghost, NoticeWhyName( why ), distU / kUnitsPerMeter );
	}
}

bool CTfBot::GhostNoticed( int ghost, float now ) const
{
	return ghost > 0 && ghost < 33 && now - m_ghs.noticedAt[ghost] <= kNoticeFresh;
}

void CTfBot::OnGhostDamaged( int ghost, const Vector &at, float now )
{
	// the fight on a noticed ghost is the normal one: only an unnoticed ghost hit by a checking (or a lucky) shot starts the attack window
	if( GhostNoticed( ghost, now ))
		return;
	const bool restart = m_ghs.check.phase == CheckPhase::Attack;
	OnHitGhost( m_ghs.check, ghost, ToVec3( at ), now );
	m_gsLastHitAt = now;
	m_gsLastUntil = m_ghs.check.attackUntil;
	if( !restart )
		m_gsAttacks++;
	ALERT( at_console, "TFBOT ghost-hit slot=%d ghost=%d until=+%.1f%s\n", m_index, ghost, kAttackWindow, restart ? " restart=1" : "" );
}

void CTfBot::GhostEndAttack( const char *why, float now )
{
	ALERT( at_console, "TFBOT ghost-attack-end slot=%d ghost=%d why=%s\n", m_index, m_ghs.check.ghost, why );
	m_gsLastEnd = now;
	m_ghs.check.phase = CheckPhase::Listen;
	m_ghs.check.lastCheckEnd = now;
	m_triggerDown = false;
}

// D9.8: the fight at the attack point with the P15cf.4 behaviour: the band from the distance, the fire mode and the zoom of the weapon kind; the aim error is the worse one against a ghost
bool CTfBot::GhostAttackFire( CBasePlayer *pl, float dt, float now )
{
	CBasePlayerItem *act = pl->m_pActiveItem;
	CBasePlayerWeapon *w = GunOf( act );
	const int wclass = ClassOf( act );
	if( !w || !w->m_pWeaponContext || !IsGunClass( wclass ) || w->m_pWeaponContext->m_iClip <= 0 )
		return false;
	const Vector point = Vector( m_ghs.check.point.x, m_ghs.check.point.y, m_ghs.check.point.z + 12.0f );
	const Vector eye = pl->EyePosition();
	Vector axis = point - eye;
	const float dist = axis.Length();
	if( dist < 1.0f )
		return false;
	axis = axis * ( 1.0f / dist );
	Look( pl, point, dt, 1.0f );
	const float yr = m_viewYaw / kRad2Deg, pr = m_viewPitch / kRad2Deg;
	const Vector view( cosf( pr ) * cosf( yr ), cosf( pr ) * sinf( yr ), -sinf( pr ));
	const bool inCone = acosf( bound( -1.0f, DotProduct( view, axis ), 1.0f )) * kRad2Deg <= fmaxf( 4.0f, atanf( 20.0f / fmaxf( dist, 50.0f )) * kRad2Deg * 1.5f );
	const CBasePlayerGun *gunCtx = w->m_pWeaponContext->AsGun();
	const WeaponKind kind = KindOf( wclass );
	m_band = BandFor( dist, m_band );
	bool modeOk = true;
	ModeWant want = { 0, 0 };
	FireInput in = {};
	in.canAim = true;
	in.inCone = inCone;
	in.friendInLine = tf_bot_perception::FriendInLine( pl, view, dist );
	in.frozen = tf_mode::RoundFrozen();
	in.semi = wclass == kClassPistol || wclass == kClassShotgun || wclass == kClassMarksman || wclass == kClassSniper;
	in.scoped = wclass == kClassSniper || wclass == kClassMarksman;
	in.zoomed = pl->m_iFOV > 0 && pl->m_iFOV < 90;
	in.dist = dist;
	in.weaponAccuracy = gunCtx ? gunCtx->m_accuracy.sustained : 100.0f;
	in.tapAccuracy = RowFor( m_difficulty ).tapAccuracy;
	in.triggerWasDown = m_triggerDown;
	if(( kind == WeaponKind::Rifle || kind == WeaponKind::Marksman ) && gunCtx )
	{
		want = WantedMode( kind, m_band, gunCtx->TriggerModeDef().supported, m_shortRoll );
		in.semi = gunCtx->GetTriggerMode() == tf_trigger::kSemi;
		in.burst = gunCtx->GetTriggerMode() == tf_trigger::kBurst;
		modeOk = WantTriggerMode( pl, want.mode, now );
	}
	in.zoomWant = (signed char)ZoomWant( kind, m_band );
	FireOutput out = DecideFire( in );
	if( !modeOk )
		out.attack = false;
	m_triggerDown = out.attack;
	if( gunCtx && out.attack )
		m_gsModes |= (int)gunCtx->GetTriggerMode();
	unsigned short buttons = ButtonsFor( 0, true, out.attack, out.attack2, false, false );
	if( out.attack )
	{
		const Vec3 ax = { axis.x, axis.y, axis.z };
		float acc = 0.0f, cone = 0.0f;
		const Vec3 d = AimShot( pl, m_ghs.check.ghost, ax, 0.3f, RANDOM_FLOAT( 0.0f, 1.0f ), RANDOM_FLOAT( 0.0f, 1.0f ), acc, cone );
		m_fireYaw = atan2f( d.y, d.x ) * kRad2Deg;
		m_firePitch = atan2f( -d.z, sqrtf( d.x * d.x + d.y * d.y )) * kRad2Deg;
		m_hasFire = true;
#ifdef TF_DEV_TESTS
		if( now >= m_ghs.aimLogAt )
		{
			m_ghs.aimLogAt = now + 0.3f;
			ALERT( at_console, "TFBOT aim slot=%d dist=%.0f accuracy=%.0f%% cone=%.2fdeg ghost=1 source=attack\n", m_index, dist, acc, cone );
		}
#endif
	}
	Send( pl, 0.0f, 0.0f, 0.0f, buttons, dt );
	return true;
}

// D9.7: Listen -> Check -> Attack. True: this frame's command was sent here.
bool CTfBot::GhostCheckStep( CBasePlayer *pl, float dt )
{
	const float now = gpGlobals->time;
	GhostSense &g = m_ghs;
	CheckState &s = g.check;
	if( !tf_ghost_server::MatchOn() || !IsSf( pl ))
		return false;
	if( s.phase == CheckPhase::Attack && now > s.attackUntil )
		GhostEndAttack( "window", now );
	// a hit by a ghost the bot cannot (any more) see: after the notice window the hit position is a cue (D9.6)
	for( int gi = 1; gi < 33; gi++ )
	{
		if( g.hitCued[gi] || now - g.hitAt[gi] < kHitNoticeSeconds || GhostNoticed( gi, now ))
			continue;		// not yet over, or he is still noticed (then the fight has him)
		g.hitCued[gi] = true;
		const Vector hp( g.hitPosX[gi], g.hitPosY[gi], g.hitPosZ[gi] );
		const float d = ( hp - pl->pev->origin ).Length(), err = d * 0.1f;
		Cue c = { gi, Vec3{ hp.x + RANDOM_FLOAT( -err, err ), hp.y + RANDOM_FLOAT( -err, err ), hp.z }, now, d };
		ALERT( at_console, "TFBOT ghost-cue slot=%d ghost=%d kind=hit dist=%.1f\n", m_index, gi, d / kUnitsPerMeter );
		NoteGhostCue( c );
	}
	CBasePlayerItem *act = pl->m_pActiveItem;
	CBasePlayerWeapon *w = GunOf( act );
	const int wclass = ClassOf( act );
	const bool gun = w && w->m_pWeaponContext && IsGunClass( wclass );
	const int clip = gun ? w->m_pWeaponContext->m_iClip : -1;
	// a checking press that fired a round: one shot done (the hit, if any, was reported while the command ran)
	if( g.pressed && g.clip >= 0 && clip >= 0 && clip < g.clip )
	{
		g.shotsDone++;
		m_gsShotsTotal++;
		ALERT( at_console, "TFBOT ghost-shot slot=%d ghost=%d n=%d of=%d clip=%d\n", m_index, s.ghost, g.shotsDone, g.shotsTotal, clip );
		OnShotFired( s, now );
		g.pressed = false;
	}
	g.clip = clip;
	// who is busy: a fight, a reaction, a retreat, a throw, the defuse and the escape (D9.9: those keep their action)
	const TaskId cur = m_tasks.Current().id;
	// a fight on a target the bot sees now keeps the bot busy; a FightEnemy task that only looks at where he was (he is lost) does not: that is when it shoots to check
	const Entry *fe = ( cur == TaskId::FightEnemy && m_targetEnt >= 0 ) ? m_mem.LastKnown( m_targetEnt ) : nullptr;
	const bool fightingSeen = fe && fe->src == KnowSource::Seen && now - fe->time <= kSeenStale;
	const bool busy = fightingSeen || cur == TaskId::AnswerHit || cur == TaskId::Retreat || cur == TaskId::ThrowGrenade || cur == TaskId::DefuseBomb || cur == TaskId::EscapeFromBomb
		|| m_isVip || m_role == Role::Defuse || tf_mode::RoundFrozen();
	const bool blind = SightNow( now ) != Sight::Clear;
	if( busy )
	{
		if( s.phase == CheckPhase::Attack && GhostNoticed( s.ghost, now ) && fightingSeen )
			GhostEndAttack( "noticed", now );
		else if( s.phase == CheckPhase::Check )
			s.phase = CheckPhase::Listen;
		if( fightingSeen || cur == TaskId::AnswerHit )
			g.cueCount = 0;
		return false;
	}
	if( s.phase == CheckPhase::Attack && GhostNoticed( s.ghost, now ))
	{
		GhostEndAttack( "noticed", now );
		return false;
	}
	if( s.phase == CheckPhase::Attack )
	{
		if( blind )
			return false;
		return GhostAttackFire( pl, dt, now );
	}
	if( s.phase == CheckPhase::Listen )
	{
		g.pressed = false;
		if( !gun || clip <= 0 || blind )
			return false;
		const int pick = PickCue( g.cues, g.cueCount, now );
		if( pick < 0 )
			return false;
		const WeaponKind kind = KindOf( wclass );
		const int shots = CheckShots( kind, RANDOM_FLOAT( 0.0f, 1.0f ));
		const CBasePlayerGun *gunCtx = w->m_pWeaponContext->AsGun();
		const bool hasSemi = gunCtx && tf_trigger::IsSupported( gunCtx->TriggerModeDef(), tf_trigger::kSemi );
		const char *mode = CheckModeName( CheckModeFor( kind, hasSemi ));
		OnCue( s, g.cues[pick], shots, now, false, blind );
		if( s.phase != CheckPhase::Check )
			return false;
		g.cueCount = 0;
		g.shotsTotal = shots;
		g.shotsDone = 0;
		g.checkStart = now;
		g.pressAt = -100.0f;
		m_gsChecks++;
		ALERT( at_console, "TFBOT ghost-check slot=%d ghost=%d shots=%d mode=%s\n", m_index, s.ghost, shots, mode );
	}
	// ---- Check: turn to the cue point, then one single shot every kCheckShotGap ----
	if( s.phase != CheckPhase::Check )
		return false;
	if( !gun || blind || clip <= 0 || now - g.checkStart > kCheckGiveUp )
	{
		s.phase = CheckPhase::Listen;
		s.lastCheckEnd = now;
		return false;
	}
	const Vector point( s.point.x, s.point.y, s.point.z + 28.0f );
	const Vector eye = pl->EyePosition();
	Vector axis = point - eye;
	const float dist = axis.Length();
	if( dist < 1.0f )
	{
		s.phase = CheckPhase::Listen;
		s.lastCheckEnd = now;
		return false;
	}
	axis = axis * ( 1.0f / dist );
	Look( pl, point, dt, 1.0f );
	const float yr = m_viewYaw / kRad2Deg, pr = m_viewPitch / kRad2Deg;
	const Vector view( cosf( pr ) * cosf( yr ), cosf( pr ) * sinf( yr ), -sinf( pr ));
	const bool inCone = acosf( bound( -1.0f, DotProduct( view, axis ), 1.0f )) * kRad2Deg <= fmaxf( 4.0f, atanf( 20.0f / fmaxf( dist, 50.0f )) * kRad2Deg * 1.5f );
	const CBasePlayerGun *gunCtx = w->m_pWeaponContext->AsGun();
	bool modeOk = true;
	if(( KindOf( wclass ) == WeaponKind::Rifle || KindOf( wclass ) == WeaponKind::Marksman ) && gunCtx && tf_trigger::IsSupported( gunCtx->TriggerModeDef(), tf_trigger::kSemi ))
		modeOk = WantTriggerMode( pl, tf_trigger::kSemi, now );		// P15cf.4: a weapon with a semi-auto mode checks in it
	bool attack = false;
	const bool ready = now >= s.nextShotAt && inCone && modeOk && !tf_bot_perception::FriendInLine( pl, view, dist );
	if( ready && !m_triggerDown && ( !g.pressed || now - g.pressAt >= kPressRetry ))
	{
		attack = true;
		g.pressed = true;
		g.pressAt = now;
		if( gunCtx )
			m_gsModes |= (int)gunCtx->GetTriggerMode();
	}
	m_triggerDown = attack;		// a press lasts one command: the next frame releases (an automatic gun taps one round)
	if( attack )
	{
		const Vec3 ax = { axis.x, axis.y, axis.z };
		float acc = 0.0f, cone = 0.0f;
		const Vec3 d = AimShot( pl, s.ghost, ax, 0.3f, RANDOM_FLOAT( 0.0f, 1.0f ), RANDOM_FLOAT( 0.0f, 1.0f ), acc, cone );
		m_fireYaw = atan2f( d.y, d.x ) * kRad2Deg;
		m_firePitch = atan2f( -d.z, sqrtf( d.x * d.x + d.y * d.y )) * kRad2Deg;
		m_hasFire = true;
#ifdef TF_DEV_TESTS
		ALERT( at_console, "TFBOT aim slot=%d dist=%.0f accuracy=%.0f%% cone=%.2fdeg ghost=1 source=check\n", m_index, dist, acc, cone );
#endif
	}
	Send( pl, 0.0f, 0.0f, 0.0f, ButtonsFor( 0, true, attack, false, false, false ), dt );
	return true;
}

// ---- tf_ghost_bot ----
namespace tf_ghost_bot
{
void Frame( void )
{
	if( !tf_ghost_server::MatchOn())
		return;
	const float now = gpGlobals->time;
	for( int gi = 1; gi <= gpGlobals->maxClients; gi++ )
	{
		CBasePlayer *gh = (CBasePlayer *)UTIL_PlayerByIndex( gi );
		if( !gh || !gh->IsPlayer() || !tf_ghost_server::IsGhost( gh ) || !tf_ghost_server::StepsHeard( gh ))
			continue;
		for( int bi = 1; bi <= gpGlobals->maxClients; bi++ )
		{
			CTfBot *b = tf_bot_manager::Find( bi );
			CBasePlayer *pl = b ? (CBasePlayer *)UTIL_PlayerByIndex( bi ) : nullptr;
			if( !b || !pl || !pl->IsPlayer() || !pl->IsAlive() || !IsSf( pl ) || b->Kicking() || b->DeafNow( now ) || b->SightNow( now ) != Sight::Clear )
				continue;
			const float d = ( gh->pev->origin - pl->pev->origin ).Length();
			if( d > kFootstepReachU * RowFor( b->Difficulty()).hearing )
				continue;
			const float err = d * 0.1f;
			Cue c = { gi, Vec3{ gh->pev->origin.x + RANDOM_FLOAT( -err, err ), gh->pev->origin.y + RANDOM_FLOAT( -err, err ), gh->pev->origin.z }, now, d };
			const float before = b->GhostNow().cueAt[gi];
			b->NoteGhostCue( c );
			if( b->GhostNow().cueAt[gi] != before )
				ALERT( at_console, "TFBOT ghost-cue slot=%d ghost=%d kind=step dist=%.1f\n", bi, gi, d / kUnitsPerMeter );
		}
	}
}

int SfAwareOf( int ghostIndex )
{
	if( !tf_ghost_server::MatchOn() || ghostIndex <= 0 || ghostIndex >= 33 )
		return 0;
	const float now = gpGlobals->time;
	int n = 0;
	for( int bi = 1; bi <= gpGlobals->maxClients; bi++ )
	{
		CTfBot *b = tf_bot_manager::Find( bi );
		CBasePlayer *pl = b ? (CBasePlayer *)UTIL_PlayerByIndex( bi ) : nullptr;
		if( !b || !pl || !pl->IsPlayer() || !pl->IsAlive() || !IsSf( pl ))
			continue;
		const CheckState &cs = b->GhostNow().check;
		if( b->GhostNoticed( ghostIndex, now ) || ( cs.phase == CheckPhase::Attack && cs.ghost == ghostIndex ))
			n++;
	}
	return n;
}
}
