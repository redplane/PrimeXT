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
#include "tf_ghost_rules.h"
#include "tf_zombie_server.h"
#include "tf_teams.h"
#include "tf_bomb.h"
#include "tf_hostage_server.h"
#include "tf_shield_server.h"
#include "bot/tf_bot_steer.h"
#include "tf_radar.h"
#include "weapons/tf_speed.h"
#include "nav/tf_nav_world.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot_map.h"
#include "bot/tf_bot_blind.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_trigger_mode.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_ghost_server.h"
#include "bot/tf_bot_ghost_probe.h"
#include "bot/tf_bot_perception.h"
#include "bot/tf_bot_team.h"
#include "bot/tf_bot_hostage_intel.h"
#include "tf_flash_trace.h"
#include "bot/tf_bot_combat.h"
#include "weapons/tf_melee.h"
#include "npc/tf_npc_melee.h"
#include "weapons/tf_flashbang.h"
#include "weapons/flashbang.h"
#include "bot/tf_bot_steer.h"
#include <math.h>
#include <algorithm>

using namespace tf_bot;

// P15cu.6 (D6.8): the test-build switch: 0 = the target and approach code of before this task (the evidence's baseline); the real game always sneaks
#ifdef TF_DEV_TESTS
extern cvar_t tf_dev_ghost_sneak_cvar, tf_dev_ghost_nomission_cvar, tf_dev_ghost_b_cvar;
static bool SneakOn( void ) { return tf_dev_ghost_sneak_cvar.value > 0.0f; }
static bool SneakBOn( void ) { return tf_dev_ghost_b_cvar.value > 0.0f; }		// P15cu.6b: 0 = the code of tf-base-460 (the evidence's baseline)
#else
static bool SneakOn( void ) { return true; }
static bool SneakBOn( void ) { return true; }
#endif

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
	GhostEvidence( Vector( c.pos.x, c.pos.y, c.pos.z ), c.time );		// P15cl.3: a cue is a sign that a ghost is around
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
	if( GhostFocused( ghost, now ))
		return;
	const bool restart = m_ghs.check.phase == CheckPhase::Attack;
	OnHitGhost( m_ghs.check, ghost, ToVec3( at ), now );
	m_gsLastHitAt = now;
	m_gsLastUntil = m_ghs.check.attackUntil;
	if( !restart )
		m_gsAttacks++;
	// P15cl.3: the last known position is fresh again (the guess radius restarts at its base), a new burst is drawn, and the Special Force bots near with a line to the point learn it (D5)
	m_gp.knownAt = now;
	m_gp.burstLeft = 0;
	GhostEvidence( at, now );
	for( int bi = 1; bi <= gpGlobals->maxClients; bi++ )
	{
		CTfBot *other = tf_bot_manager::Find( bi );
		if( other && other != this )
			other->OnGhostTeamCue( m_index, ghost, at, now );
	}
	ALERT( at_console, "TFBOT ghost-hit slot=%d ghost=%d until=+%.1f%s\n", m_index, ghost, kAttackWindow, restart ? " restart=1" : "" );
}

void CTfBot::GhostEndAttack( const char *why, float now )
{
	ALERT( at_console, "TFBOT ghost-attack-end slot=%d ghost=%d why=%s\n", m_index, m_ghs.check.ghost, why );
	m_gsLastEnd = now;
	m_ghs.check.phase = CheckPhase::Listen;
	m_ghs.check.lastCheckEnd = now;
	m_triggerDown = false;
	m_gp.burstLeft = 0;
	m_gp.atkClip = -1;
}

// D9.8: the fight at the attack point with the P15cf.4 behaviour: the band from the distance, the fire mode and the zoom of the weapon kind; the aim error is the worse one against a ghost
bool CTfBot::GhostAttackFire( CBasePlayer *pl, float dt, float now )
{
	CBasePlayerItem *act = pl->m_pActiveItem;
	CBasePlayerWeapon *w = GunOf( act );
	const int wclass = ClassOf( act );
	if( !w || !w->m_pWeaponContext || !IsGunClass( wclass ) || w->m_pWeaponContext->m_iClip <= 0 )
		return false;
	// P15cl.3 (D4): the attack guesses. Each burst aims at a new point drawn around the last known position within a radius that grows with its age (the P15cl.2 cut applies on top in AimShot)
	GhostProbe &gp = m_gp;
	{
		const int clipNow = w->m_pWeaponContext->m_iClip;
		if( gp.burstLeft > 0 && gp.atkClip >= 0 && clipNow < gp.atkClip )
		{
			gp.burstLeft -= gp.atkClip - clipNow;
			gp.guessRounds += gp.atkClip - clipNow;
			if( gp.burstLeft <= 0 )
			{
				gp.burstLeft = 0;
				gp.nextBurstAt = now + kGuessGap;
			}
		}
		gp.atkClip = clipNow;
		if( gp.burstLeft <= 0 && now >= gp.nextBurstAt )
		{
			const float age = now - gp.knownAt;
			gp.guess = GuessPoint( m_ghs.check.point, age, RANDOM_FLOAT( 0.0f, 1.0f ), RANDOM_FLOAT( 0.0f, 1.0f ));
			gp.burstLeft = GuessBurst( KindOf( ClassOf( act )), RANDOM_FLOAT( 0.0f, 1.0f ));
			gp.guesses++;
			gp.prevGuessPoint = gp.lastGuessPoint;
			gp.lastGuessPoint = gp.guess;
			gp.lastGuessRadius = GuessRadius( age );
			if( now - gp.guessLogAt >= 0.5f )
			{
				gp.guessLogAt = now;
				ALERT( at_console, "TFBOT ghost-guess slot=%d ghost=%d age=%.1f radius=%.0f rounds=%d\n", m_index, m_ghs.check.ghost, age, gp.lastGuessRadius, gp.burstLeft );
			}
		}
	}
	const Vector point = Vector( gp.guess.x, gp.guess.y, gp.guess.z + 12.0f );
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
	const bool mountScope = gunCtx && gunCtx->MountedScope() != nullptr;	// P15db.5 (R5): a gun with an ACOG zooms like the AUG A3
	in.scoped = gunCtx && gunCtx->CanZoomNow();	// P15dd.3: see tf_bot_brain
	in.zoomed = pl->m_iFOV > 0 && pl->m_iFOV < 90;
	in.dist = dist;
	in.weaponAccuracy = gunCtx ? gunCtx->AccuracyRecoveredPercent() : 100.0f;	// P15dg.2: the percent of the stance's range recovered (100 = as accurate as it gets standing or crouched)
	in.tapAccuracy = RowFor( m_difficulty ).tapAccuracy;
	in.triggerWasDown = m_triggerDown;
	if(( kind == WeaponKind::Rifle || kind == WeaponKind::Marksman ) && gunCtx )
	{
		want = WantedMode( kind, m_band, gunCtx->TriggerModeDef().supported, m_shortRoll );
		in.semi = gunCtx->GetTriggerMode() == tf_trigger::kSemi;
		in.burst = gunCtx->GetTriggerMode() == tf_trigger::kBurst;
		modeOk = WantTriggerMode( pl, want.mode, now, in.canAim );
	}
	in.zoomWant = (signed char)ZoomWant( mountScope ? WeaponKind::Marksman : kind, m_band );
	FireOutput out = DecideFire( in );
	if( !modeOk || gp.burstLeft <= 0 )
		out.attack = false;		// P15cl.3: between two bursts the bot only turns to the next guess
	m_triggerDown = out.attack;
	if( gunCtx && out.attack )
		m_gsModes |= (int)gunCtx->GetTriggerMode();
	unsigned short buttons = ButtonsFor( 0, true, out.attack, out.attack2, false, false );
	if( out.attack )
	{
		const Vec3 ax = { axis.x, axis.y, axis.z };
		float acc = 0.0f, cone = 0.0f;
		const Vec3 d = AimShot( pl, m_ghs.check.ghost, ax, dist, 0.3f, RANDOM_FLOAT( 0.0f, 1.0f ), RANDOM_FLOAT( 0.0f, 1.0f ), acc, cone );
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
		if( g.hitCued[gi] || now - g.hitAt[gi] < kHitNoticeSeconds || GhostFocused( gi, now ))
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
	if( g.pressed && g.clip >= 0 && clip >= 0 && clip < g.clip && s.phase == CheckPhase::Probe )
	{
		// P15cl.3: a probing round (counted apart from the checking shots)
		g.pressed = false;
		m_gp.probeShots++;
		s.shotsLeft--;
		s.nextShotAt = now + kCheckShotGap;
		if( s.shotsLeft <= 0 )
			GhostProbeEnd( pl, now, "done" );
	}
	else if( g.pressed && g.clip >= 0 && clip >= 0 && clip < g.clip )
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
		if( s.phase == CheckPhase::Attack && GhostFocused( s.ghost, now ) && fightingSeen )
			GhostEndAttack( "noticed", now );
		else if( s.phase == CheckPhase::Check )
			s.phase = CheckPhase::Listen;
		else if( s.phase == CheckPhase::Probe )
			GhostProbeEnd( pl, now, "busy" );
		if( fightingSeen || cur == TaskId::AnswerHit )
			g.cueCount = 0;
		return false;
	}
	if( s.phase == CheckPhase::Attack && GhostFocused( s.ghost, now ))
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
	// P15cl.3 (D3): a cue is better information than a probe: it ends the probe and a check starts at once
	if( s.phase == CheckPhase::Probe && ( !gun || blind || PickCue( g.cues, g.cueCount, now ) >= 0 ))
		GhostProbeEnd( pl, now, blind ? "blind" : ( gun ? "cue" : "no-gun" ));
	if( s.phase == CheckPhase::Listen )
	{
		g.pressed = false;
		if( !gun || clip <= 0 || blind )
			return false;
		const int pick = PickCue( g.cues, g.cueCount, now );
		if( pick < 0 )
		{
			if( !GhostProbeStart( pl, now, w, wclass, clip ))
				return false;
			// the probe began: its first shot comes in this same step (the Check code below)
			goto fire;
		}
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
fire:
	// ---- Check (or Probe): turn to the point, then one single shot every kCheckShotGap ----
	if( s.phase != CheckPhase::Check && s.phase != CheckPhase::Probe )
		return false;
	if( !gun || blind || clip <= 0 || now - g.checkStart > kCheckGiveUp )
	{
		if( s.phase == CheckPhase::Probe )
			GhostProbeEnd( pl, now, "give-up" );
		else
		{
			s.phase = CheckPhase::Listen;
			s.lastCheckEnd = now;
		}
		return false;
	}
	const Vector point( s.point.x, s.point.y, s.point.z + 28.0f );
	const Vector eye = pl->EyePosition();
	Vector axis = point - eye;
	const float dist = axis.Length();
	if( dist < 1.0f )
	{
		if( s.phase == CheckPhase::Probe )
			GhostProbeEnd( pl, now, "give-up" );
		else
		{
			s.phase = CheckPhase::Listen;
			s.lastCheckEnd = now;
		}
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
		modeOk = WantTriggerMode( pl, tf_trigger::kSemi, now, true );		// P15cf.4: a weapon with a semi-auto mode checks in it
	bool attack = false;
	const bool ready = now >= s.nextShotAt && inCone && modeOk && !tf_bot_perception::FriendInLine( pl, view, dist, 0.3f );		// P15cv.6: AimShot below uses 0.3 s on target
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
		const Vec3 d = AimShot( pl, s.ghost, ax, dist, 0.3f, RANDOM_FLOAT( 0.0f, 1.0f ), RANDOM_FLOAT( 0.0f, 1.0f ), acc, cone );
		m_fireYaw = atan2f( d.y, d.x ) * kRad2Deg;
		m_firePitch = atan2f( -d.z, sqrtf( d.x * d.x + d.y * d.y )) * kRad2Deg;
		m_hasFire = true;
#ifdef TF_DEV_TESTS
		ALERT( at_console, "TFBOT aim slot=%d dist=%.0f accuracy=%.0f%% cone=%.2fdeg ghost=1 source=%s\n", m_index, dist, acc, cone, s.phase == CheckPhase::Probe ? "probe" : "check" );
#endif
	}
	Send( pl, 0.0f, 0.0f, 0.0f, ButtonsFor( 0, true, attack, false, false, false ), dt );
	return true;
}

// ---- P15cf.10: Rebel bots play as ghosts (D10.1 - D10.10) ----
namespace
{
constexpr float kHumanSeeGhostM = 30.0f;		// a human Special Force player sees a moving ghost's faint shimmer this far (his view cone and a clear line)
constexpr float kCarrierBlockU = 118.0f;		// 3 m: the carrier fights only a target this near (he blocks the way), else it walks on and hides
constexpr float kMeleeLatchU = 100.0f;			// within knife reach the fight goes on whatever the test says
constexpr float kFlashDecide = 0.7f;			// s after a charge starts in which a flash can still be decided
constexpr float kAtkLatch = 1.0f;			// a charge, once started, is kept this long (no dithering at the test's edge)
constexpr float kFleeGiveUp = 40.0f;			// s: a flee that has not reached the spot hides where it stands
constexpr float kRouteFactor = 1.3f;			// straight line -> path length to the bomb site (the risky-plant estimate)
constexpr int kMaxKnown = 12;
constexpr int kMaxKnownPick = 12;
constexpr float kSneakKeepS = 8.0f;		// P15cu.6: how long the target of an approach stays known after it was last seen
constexpr float kStrikeStartU = 120.0f;		// P15cu.6: the swing of an unaware, not blind player starts within 3 m (D6.4: the pace within 10 m is the walk)

struct KnownSf { CBasePlayer *pl; float distU; bool inView; };

// P15cl.4 (D1): the flashbang bursts of a Ghost match, a ring of 4 (the ghost bots read them in their 10 Hz step)
struct FlashBurst { int id = 0; float time = -100.0f; Vector centre = Vector( 0, 0, 0 ); float radiusU = 0.0f, effectTime = 0.0f; int thrower = 0; };
constexpr int kBurstRing = 4;
constexpr float kBurstAge = 0.3f;			// s: a bot reacts to a burst this fresh (its step runs at 10 Hz), once
constexpr float kEyeUp = 17.0f;			// u: the standing eye above the last known origin
FlashBurst g_bursts[kBurstRing];
int g_burstCount = 0;

// P15cl.5 (D1): the ghost groups, rebuilt every kGroupEvery by tf_ghost_bot::Frame. g_groupOf[ent] = the group id of a living ghost in a group of 2 or more, else -1
constexpr float kGroupEvery = 0.5f, kGroupMemoryS = 8.0f;
int g_groupOf[33];
int g_groupCount = 0;
float g_groupAt = -100.0f, g_flashUntil[33];
bool g_groupInit = false;

bool SfAlive( CBasePlayer *p )
{
	return p && p->IsPlayer() && p->IsAlive() && p->m_tfTeam == tf_teams::Team::SpecialForce;
}

// the angle between a player's aim and the line from his eye to `at` (degrees), and whether that line is clear (D10.3)
float ViewOffDeg( CBasePlayer *sf, const Vector &at, bool &clear )
{
	const Vector eye = sf->EyePosition();
	Vector d = at - eye;
	const float len = d.Length();
	clear = true;
	if( len < 1.0f )
		return 0.0f;
	d = d * ( 1.0f / len );
	UTIL_MakeVectors( sf->pev->v_angle );
	const float c = DotProduct( gpGlobals->v_forward, d );
	TraceResult tr;
	UTIL_TraceLine( eye, at, ignore_monsters, sf->edict(), &tr );
	clear = tr.flFraction >= 1.0f;
	return acosf( bound( -1.0f, c, 1.0f )) * kRad2Deg;
}

bool Reloading( CBasePlayer *p )
{
	CBasePlayerWeapon *w = GunOf( p->m_pActiveItem );
	return w && w->m_pWeaponContext && w->m_pWeaponContext->m_fInReload != 0;
}

// ---- P15cu.6 helpers ----
float WrapDeg( float a )
{
	while( a > 180.0f )
		a -= 360.0f;
	while( a < -180.0f )
		a += 360.0f;
	return a;
}

// signed degrees from a player's facing to the direction from his origin to `from` (0 = in front of him, + = his left)
float OffFacingDeg( CBasePlayer *tp, const Vector &from )
{
	const Vector d = from - tp->pev->origin;
	return WrapDeg( atan2f( d.y, d.x ) * kRad2Deg - tp->pev->v_angle.y );
}

bool Watches( CBasePlayer *sf, const Vector &at )
{
	bool clear;
	const float off = ViewOffDeg( sf, at, clear );
	return InSfView( off, clear );
}

ShieldCarry ShieldCarryOf( CBasePlayer *p )
{
	tf_shield::Box box;
	int red = 0;
	tf_shield::Carry c = tf_shield::Carry::None;
	if( !tf_shield_server::BoxFor( p, box, red, c ))
		return ShieldCarry::None;
	return c == tf_shield::Carry::InHand ? ShieldCarry::InHand : ( c == tf_shield::Carry::OnBack ? ShieldCarry::OnBack : ShieldCarry::None );
}

// the living Special Force players other than `skip` that see one of the points (the bot's chest and the way in)
int WayWatchers( const int *ents, int n, int skip, const Vector &a, const Vector &b )
{
	int w = 0;
	for( int i = 0; i < n; i++ )
	{
		if( ents[i] == skip )
			continue;
		CBasePlayer *q = (CBasePlayer *)UTIL_PlayerByIndex( ents[i] );
		if( SfAlive( q ) && ( Watches( q, a ) || Watches( q, b )))
			w++;
	}
	return w;
}

// P15ci.6 (D6.5): the nearest a flee path comes to a living human it leads toward (a human the path only moves away from does not count): the way out of a zombie, 1e9 = none
float PathApproachU( const tf_nav::Graph &gr, const tf_nav::Path &path, const Vector &feet )
{
	float best = 1e9f;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !SfAlive( p ))
			continue;
		const Vector h = p->pev->origin;
		const float startD = ( h - feet ).Length();
		Vector a = feet;
		for( int k = 0; k < path.count; k++ )
		{
			const Vector b = tf_nav_world::ToVector( gr.At( path.nodes[k] ).floor );
			const Vector ab = b - a;
			const float len2 = DotProduct( ab, ab );
			float t = len2 > 1.0f ? DotProduct( h - a, ab ) / len2 : 0.0f;
			t = t < 0.0f ? 0.0f : ( t > 1.0f ? 1.0f : t );
			const float d = ( h - ( a + ab * t )).Length();
			if( d < startD - 20.0f && d < best )
				best = d;
			a = b;
		}
	}
	return best;
}
}

// P15cu.6 (D6.1): the mission target among the Special Force players the bot knows (ents / distU: fresh, its own senses and its group). 0 = none; the reason in m_gr.sneakWhy, the mission in m_gr.mission
int CTfBot::GhostSneakPick( CBasePlayer *pl, float now, const int *ents, const float *distU, int n, int &watchersOut )
{
	GhostRebel &g = m_gr;
	watchersOut = 0;
	g.sneakWhy = GhostTargetWhy::None;
	MissionFacts f = { false, Phase::NoMission, 0, 0.0f, 0, 0.0f };
	if( tf_mode::Active())
		tf_mode::Active()->GetMissionFacts( f );
	GhostMission mission = GhostMission::None;
	if( f.vipRound )
		mission = GhostMission::Vip;
	else if( f.hasMission && tf_bot_map::SiteCount() > 0 )
		mission = GhostMission::Bomb;
	else if( f.hostageRound && f.hostagesAlive > 0 )
		mission = GhostMission::Hostage;
#ifdef TF_DEV_TESTS
	if( tf_dev_ghost_nomission_cvar.value > 0.0f )
		mission = GhostMission::None;		// the evidence of a map with no mission (no cs_ map of the install lacks hostages)
#endif
	g.mission = mission;
	const bool planted = f.bombState == 1;
	const bool carrier = mission == GhostMission::Bomb && HasC4( pl );
	// the plant cover: the first ghost bot that is not the carrier, while a ghost bot carries the C4 and it is not planted
	bool cover = false;
	Vector siteCentre = g_vecZero;
	if( mission == GhostMission::Bomb && !planted && !carrier )
	{
		int carrierEnt = 0, coverEnt = 0;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			CTfBot *b = ( p && p->IsPlayer() && p->IsAlive() && tf_ghost_server::IsGhost( p )) ? tf_bot_manager::Find( i ) : nullptr;
			if( !b )
				continue;
			if( b->HasC4( p ))
				carrierEnt = i;
			else if( !coverEnt )
				coverEnt = i;
		}
		cover = carrierEnt && coverEnt == ENTINDEX( m_edict );
		if( cover )
		{
			CBasePlayer *cp = (CBasePlayer *)UTIL_PlayerByIndex( carrierEnt );
			float bd = 1e30f;
			for( int s = 0; s < tf_bot_map::SiteCount(); s++ )
			{
				const float d = ( tf_bot_map::Centre( s ) - cp->pev->origin ).Length();
				if( d < bd )
				{
					bd = d;
					siteCentre = tf_bot_map::Centre( s );
				}
			}
			g.spotLook = siteCentre;
		}
	}
	g.spotWant = cover ? 2 : ( mission == GhostMission::None ? 1 : 0 );
	bool leads[33] = {};
	if( mission == GhostMission::Hostage )
	{
		CBaseEntity *hs[tf_hostage_server::kMaxRecords];
		const int nh = tf_hostage_server::HostageEntitiesFrame( hs, tf_hostage_server::kMaxRecords );
		for( int i = 0; i < nh; i++ )
			if( tf_hostage_server::ControlOf( hs[i] ) == tf_hostage_control::Control::LedBySf )
			{
				const int l = tf_hostage_server::ControlLeaderOf( hs[i]->entindex());
				if( l > 0 && l < 33 )
					leads[l] = true;
			}
	}
	GhostTargetCand cand[kMaxKnownPick];
	int m = 0;
	const bool holding = g.spotKind == 1 && g.spotArrived;		// an ambusher in place waits for a passer within 10 m only (12 m at a route spot: the spots lie 3-12 m off the route)
	const float holdM = g.spotRoute ? 12.0f : kAmbushMaxM;
	for( int i = 0; i < n && m < kMaxKnownPick; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( ents[i] );
		if( !SfAlive( p ))
			continue;
		const int e = ents[i];
		GhostTargetCand &c = cand[m++];
		c.ent = e;
		c.known = g.avoidUntil[e] <= now && !( holding && distU[i] > holdM * kUnitsPerMeter );
		c.isVip = f.vipRound && e == f.vipEnt;
		c.defusing = planted && tf_bomb::IsFrozen( p );
		c.leadsHostages = leads[e];
		c.pathU = cover ? ( p->pev->origin - siteCentre ).Length() : distU[i] * kRouteFactor;
		c.watchersOfWay = 0;
		if( distU[i] <= kGhostApproachM * kUnitsPerMeter && c.known )
		{
			float back[3], org[3] = { p->pev->origin.x, p->pev->origin.y, p->pev->origin.z };
			SidePoint( org, p->pev->v_angle.y, AttackSide::Back, kStandOffU, back );
			c.watchersOfWay = WayWatchers( ents, n, e, pl->pev->origin, Vector( back[0], back[1], back[2] ));
		}
	}
	const GhostTargetIn in = { mission, carrier, cover, planted };
	GhostTargetWhy why = GhostTargetWhy::None;
	const int idx = PickGhostTarget( in, cand, m, why );
	g.sneakWhy = why;
	if( idx < 0 )
		return 0;
	watchersOut = cand[idx].watchersOfWay;
	if( cand[idx].ent != g.loggedSneakTarget && now >= g.targetLogAt )
	{
		g.targetLogAt = now + 1.0f;
		g.loggedSneakTarget = cand[idx].ent;
		ALERT( at_console, "TFBOT ghost-target slot=%d target=%d why=%s watchers=%d path=%.1f\n", m_index, cand[idx].ent, GhostTargetWhyName( why ), cand[idx].watchersOfWay, cand[idx].pathU / kUnitsPerMeter );
	}
	return cand[idx].ent;
}

void CTfBot::GhostRebelResume( float now, const char *why )
{
	GhostRebel &g = m_gr;
	const float quiet = now - fmaxf( g.lastSenseAt, g.arrivedAt );
	ALERT( at_console, "TFBOT ghost-resume slot=%d quiet=%.1f why=%s\n", m_index, quiet, why );
	g.flee = 0;
	g.fleeNode = -1;
	g.lastResume = now;
	g.lastResumeAt = now;
	g.resumesTotal++;
	g.lastQuiet = quiet;
	m_follower.Clear();
	m_goalNode = -1;
	m_replanAt = 0.0f;
	if( m_tasks.Current().id == TaskId::Normal && m_state != Roam::Dead )
		m_state = tf_bot_nav::Available() ? Roam::NeedGoal : Roam::Hold;
	// P15cl.6 (D3): the group fled from where the Special Force players were: it goes back there (a hunt goal, up to kRevengeSeconds), the normal approach and attack rules apply as soon as it sees one; the carrier goes straight back to his mission
	if( g.nRevenge > 0 )
	{
		if( m_role == Role::Carry || m_role == Role::Rush )
			ALERT( at_console, "TFBOT ghost-resume slot=%d goal=mission (the carrier skips the revenge)\n", m_index );
		else
		{
			int best = 0;
			float bestD = 1e9f;
			for( int i = 0; i < g.nRevenge; i++ )
			{
				const float d = ( g.revengePos[i] - m_edict->v.origin ).Length();
				if( d < bestD )
				{
					bestD = d;
					best = i;
				}
			}
			g.revengeGoal = g.revengePos[best];
			g.revengeGoals++;
			m_huntPos = g.revengeGoal;
			m_huntUntil = now + kRevengeSeconds;
			m_huntEnt = -1;
			m_tasks.Push( TaskStack::Make( TaskId::HuntEnemy ));
			ALERT( at_console, "TFBOT ghost-resume slot=%d quiet=%.1f goal=revenge pos=%.0f,%.0f,%.0f dist=%.1f for=%.0f\n", m_index, quiet, g.revengeGoal.x, g.revengeGoal.y, g.revengeGoal.z, bestD / kUnitsPerMeter, kRevengeSeconds );
		}
		g.nRevenge = 0;
	}
}

// P15cl.6: a mate's order, read at this bot's next step
void CTfBot::GhostGroupOrder( int kind, int fromEnt, float now, const Vector *pos, int n, int target, int teammates, int enemies )
{
	GhostRebel &g = m_gr;
	g.orderKind = kind;
	g.orderFrom = fromEnt;
	g.orderAt = now;
	g.orderTarget = target;
	g.orderTeam = teammates;
	g.orderEnemies = enemies;
	g.nOrderPos = n > 3 ? 3 : n;
	for( int i = 0; i < g.nOrderPos; i++ )
		g.orderPos[i] = pos[i];
}

// P15cl.6 (L6.3): the Special Force players this bot or a ghost of its group knows (seen, last seen or heard, fresh within kSfFresh) within kLowHealthEnemyM of this bot, nearest first
int CTfBot::GhostEnemiesNear( CBasePlayer *pl, float now, int *entOut, Vector *posOut, float *distOut, int maxOut ) const
{
	const int me = ENTINDEX( m_edict );
	int mates[32];
	int nm = tf_ghost_bot::GroupMembers( tf_ghost_bot::GroupOf( me ), mates, 32 );
	if( nm <= 0 )
	{
		mates[0] = me;
		nm = 1;
	}
	int n = 0;
	int ev[32];
	Vector pv[32];
	float dv[32];
	for( int s = 1; s <= gpGlobals->maxClients; s++ )
	{
		CBasePlayer *sp = (CBasePlayer *)UTIL_PlayerByIndex( s );
		if( !SfAlive( sp ))
			continue;
		bool found = false;
		float newest = -1e9f;
		Vector at;
		for( int k = 0; k < nm; k++ )
		{
			const CTfBot *mb = mates[k] == me ? this : tf_bot_manager::Find( mates[k] );
			float t;
			Vector p;
			if( mb && mb->GhostKnownSf( s, t, p ) && now - t <= kSfFresh && t > newest )
			{
				newest = t;
				at = p;
				found = true;
			}
		}
		if( !found )
			continue;
		const float d = ( at - pl->pev->origin ).Length();
		if( d > kLowHealthEnemyM * kUnitsPerMeter )
			continue;
		if( n >= 32 )
			break;
		int pos = n;
		while( pos > 0 && dv[pos - 1] > d )
		{
			ev[pos] = ev[pos - 1];
			pv[pos] = pv[pos - 1];
			dv[pos] = dv[pos - 1];
			pos--;
		}
		ev[pos] = s;
		pv[pos] = at;
		dv[pos] = d;
		n++;
	}
	for( int i = 0; i < n && i < maxOut; i++ )
	{
		entOut[i] = ev[i];
		posOut[i] = pv[i];
		distOut[i] = dv[i];
	}
	return n;
}

// D10.8: the nearest node (by straight line, then checked by its path) out of every aware player's sight, more than 15 m along the graph
int CTfBot::PickFleeSpot( CBasePlayer *pl )
{
	if( !tf_bot_nav::Available())
		return 0;
	const float now = gpGlobals->time;
	const tf_nav::Graph &gr = tf_nav_world::Graph();
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	const int from = tf_nav_world::NearestReachableNode( feet, tf_bot_nav::kMask, m_edict );
	if( from < 0 )
		return 0;
	Vector eyes[8];
	int ne = 0;
	float nearEye = 1e9f;
	Vector threat = feet;
	for( int i = 1; i <= gpGlobals->maxClients && ne < 8; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !SfAlive( p ))
			continue;
		const Entry *e = m_mem.LastKnown( i );
		const bool known = e && ( e->src == KnowSource::Seen || e->src == KnowSource::LastSeen ) && now - e->time <= kSfFresh;
		bool clear;
		const float off = ViewOffDeg( p, pl->pev->origin, clear );
		if( !known && !InSfView( off, clear ))
			continue;
		eyes[ne++] = p->EyePosition();
		const float d = ( p->pev->origin - feet ).Length();
		if( d < nearEye )
		{
			nearEye = d;
			threat = p->pev->origin;
		}
	}
	if( m_gr.orderKind == 1 )
	{
		// P15cl.6: an ordered member flees from where the group last knew the Special Force players (an eye at each place) as well
		for( int k = 0; k < m_gr.nOrderPos && ne < 8; k++ )
		{
			eyes[ne++] = m_gr.orderPos[k] + Vector( 0, 0, 17.0f );
			const float d = ( m_gr.orderPos[k] - feet ).Length();
			if( d < nearEye )
			{
				nearEye = d;
				threat = m_gr.orderPos[k];
			}
		}
	}
	static int cand[48];
	static float candD[48];
	int nc = 0;
	for( int i = 0; i < gr.Count(); i++ )
	{
		if( i == from || !gr.NodeAllowed( i, tf_bot_nav::kMask ))
			continue;
		bool bad = false;
		for( int k = 0; k < m_gr.nRejected; k++ )
			bad = bad || m_gr.rejected[k] == i;
		if( bad )
			continue;
		const Vector floor = tf_nav_world::ToVector( gr.At( i ).floor );
		const float d = ( floor - feet ).Length();
		if( d > kFleeSearchU || d < 150.0f )
			continue;
		if( nc == 48 && d >= candD[nc - 1] )
			continue;
		bool vis = false;
		for( int k = 0; k < ne && !vis; k++ )
		{
			TraceResult tr;
			UTIL_TraceLine( eyes[k], floor + Vector( 0, 0, 36 ), ignore_monsters, nullptr, &tr );
			vis = tr.flFraction >= 1.0f;
		}
		if( !FleeSpotOk( 1e9f, vis ))
			continue;
		int pos = nc < 48 ? nc++ : nc - 1;
		while( pos > 0 && candD[pos - 1] > d )
		{
			candD[pos] = candD[pos - 1];
			cand[pos] = cand[pos - 1];
			pos--;
		}
		candD[pos] = d;
		cand[pos] = i;
	}
	static tf_nav::Path path;
	// the path budget of a frame is small (8 searches): a candidate that was searched and found unusable is skipped on the next asks (m_gr.fleeSkip), so a long list is worked through over a few ticks
	if( now - m_gr.fleeSkipAt > 3.0f )
		m_gr.fleeSkip = 0;
	int searches = 0;
	for( int c = m_gr.fleeSkip; c < nc; c++ )
	{
		if( searches >= 5 )
			return -1;
		const tf_nav::SearchResult r = tf_nav_world::FindPath( from, cand[c], tf_bot_nav::kMask, &m_blacklist, now, path );
		if( r == tf_nav::SearchResult::Busy )
			return -1;
		searches++;
		m_gr.fleeSkip = c + 1;
		m_gr.fleeSkipAt = now;
		if( r != tf_nav::SearchResult::Found || path.count <= 0 )
			continue;
		float len = ( tf_nav_world::ToVector( gr.At( path.nodes[0] ).floor ) - feet ).Length();
		for( int k = 1; k < path.count; k++ )
			len += ( tf_nav_world::ToVector( gr.At( path.nodes[k] ).floor ) - tf_nav_world::ToVector( gr.At( path.nodes[k - 1] ).floor )).Length();
		if( !FleeSpotOk( len, false ))
			continue;
		bool usable = true;
		for( int k = 0; k < path.count && k < 3 && usable; k++ )
		{
			// the first legs must not lead toward the threat (the bot would walk up to him before it turns away)
			Vector leg = tf_nav_world::ToVector( gr.At( path.nodes[k] ).floor ) - feet, ta = feet - threat;
			leg.z = ta.z = 0.0f;
			if( leg.Length() > kRetreatMinDist && ta.Length() > 1.0f && acosf( bound( -1.0f, DotProduct( leg, ta ) / ( leg.Length() * ta.Length()), 1.0f )) * kRad2Deg > kRetreatMaxAwayDeg )
				usable = false;
		}
		for( int k = 0; k + 1 < path.count && usable; k++ )
		{
			const tf_nav::Node &nd = gr.At( path.nodes[k] );
			for( int sl = 0; sl < nd.linkCount; sl++ )
				if( nd.links[sl].to == path.nodes[k + 1] && tf_nav::StyleFor( gr, path.nodes[k], sl, tf_bot_nav::kMask ) == tf_nav::MoveStyle::Ladder )
					usable = false;		// a ladder on the way: never a flee
		}
		if( usable && tf_zombie_server::IsZombie( pl ) && PathApproachU( gr, path, feet ) < kNoFleePassM * kUnitsPerMeter )
		{
			usable = false;		// P15ci.6 (D6.5): a zombie never flees along a way that passes within 5 m of a human
			m_za.pathRejected = true;
		}
		if( !usable )
			continue;
		m_gr.fleeNode = cand[c];
		m_gr.fleePathU = len;
		m_gr.fleeSkip = 0;
		return 1;
	}
	m_gr.fleeSkip = 0;
	return 0;
}

bool CTfBot::GhostKnownSf( int sf, float &timeOut, Vector &posOut ) const
{
	const Entry *e = m_mem.LastKnown( sf );
	if( !e || ( e->src != KnowSource::Seen && e->src != KnowSource::LastSeen && e->src != KnowSource::Heard ))
		return false;
	timeOut = e->time;
	posOut = Vector( e->pos.x, e->pos.y, e->pos.z );
	return true;
}

// P15cl.5 (D2): what a ghost of this bot's group guesses, this bot guesses too (the longest guess of each Special Force player); nothing else of the mates' memories is copied
void CTfBot::GhostShareGuesses( CBasePlayer *pl, float now )
{
	( void )pl;
	const int me = ENTINDEX( m_edict );
	const int grp = tf_ghost_bot::GroupOf( me );
	if( grp < 0 )
		return;
	int mates[32];
	const int nm = tf_ghost_bot::GroupMembers( grp, mates, 32 );
	for( int mi = 0; mi < nm; mi++ )
	{
		CTfBot *mb = mates[mi] != me ? tf_bot_manager::Find( mates[mi] ) : nullptr;
		if( !mb )
			continue;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			const float theirs = mb->m_gr.blindGuessUntil[i];
			if( theirs > now && theirs > m_gr.blindGuessUntil[i] && i != me )
			{
				const bool fresh = !( m_gr.blindGuessUntil[i] > now );
				m_gr.blindGuessUntil[i] = theirs;
				if( fresh )
					m_gr.groupShared++;
				if( fresh )
					ALERT( at_console, "TFBOT ghost-groupguess slot=%d from=%d sf=%d left=%.1f group=%d\n", m_index, mb->m_index, i, theirs - now, grp );
			}
		}
	}
}

// P15cl.4 (D3): this bot reacts once to each burst of the last kBurstAge: it notices it within kBurstNoticeM (heard) or with a clear line from its eye (seen), then guesses, for each
// Special Force player it knew of less than kSfFresh before the burst and who stood within the burst radius at his last known place, how long he is blind. Never the real state of anybody.
void CTfBot::GhostNoticeBursts( CBasePlayer *pl, float now )
{
	GhostRebel &g = m_gr;
	const tf_grenade::Def *flash = tf_grenade::DefFor( WEAPON_FLASHBANG );
	if( !flash )
		return;
	const int me = ENTINDEX( m_edict );
	for( int bi = 0; bi < kBurstRing; bi++ )
	{
		const FlashBurst &b = g_bursts[bi];
		if( b.id <= g.lastBurstId || now - b.time > kBurstAge )
			continue;
		g.lastBurstId = b.id;
		const Vector eye = pl->EyePosition();
		const float dMe = ( eye - b.centre ).Length();
		bool notices = dMe <= kBurstNoticeM * kUnitsPerMeter;
		if( !notices )
		{
			TraceResult tr;
			UTIL_TraceLine( eye, b.centre + Vector( 0, 0, 1 ), ignore_monsters, pl->edict(), &tr );
			notices = tr.flFraction >= 1.0f;
		}
		if( !notices )
			continue;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !SfAlive( p ) || i == me )
				continue;
			const Entry *e = m_mem.LastKnown( i );
			if( !e || ( e->src != KnowSource::Seen && e->src != KnowSource::LastSeen && e->src != KnowSource::Heard ) || b.time - e->time > kSfFresh )
				continue;
			const Vector lastEye = Vector( e->pos.x, e->pos.y, e->pos.z + kEyeUp );
			const float d = ( lastEye - b.centre ).Length();
			if( d > b.radiusU )
				continue;
			const FlashPath path = TF_FlashPath( b.centre + Vector( 0, 0, 1 ), lastEye, nullptr, nullptr );
			const float left = GuessBlindLeft( *flash, GuessBlindIn{ d, path.wallU, path.blocked, now - b.time } );
			g.blindGuessUntil[i] = left > 0.0f ? now + left : 0.0f;
			g.guessesTotal += left > 0.0f ? 1 : 0;
			if( left > 0.0f )
				ALERT( at_console, "TFBOT ghost-flashguess slot=%d burst=%d sf=%d d=%.1f wall=%.2f left=%.1f\n", m_index, b.id, i, d / kUnitsPerMeter, path.wallU / kUnitsPerMeter, left );
			else
				ALERT( at_console, "TFBOT ghost-flashguess slot=%d burst=%d sf=%d d=%.1f wall=%.2f left=none\n", m_index, b.id, i, d / kUnitsPerMeter, path.wallU / kUnitsPerMeter );
		}
	}
}

// P15cl.4 (D4): the nearest guessed-blind Special Force player worth the run (straight line x kRouteFactor against the time left); 0 = none. Uses his last known place only.
int CTfBot::GhostGuessTarget( CBasePlayer *pl, float now, float &leftOut )
{
	GhostRebel &g = m_gr;
	const int me = ENTINDEX( m_edict );
	const int grp = tf_ghost_bot::GroupOf( me );
	float distU[33], leftS[33];
	int idx[33], attackers[33], n = 0;
	Vector posOf[33];
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		const float left = g.blindGuessUntil[i] - now;
		if( !( left > 0.0f ))
			continue;
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		Vector pos;
		float t;
		bool known = SfAlive( p ) && i != me && GhostKnownSf( i, t, pos );
		if( !known && SfAlive( p ) && i != me && grp >= 0 )
			known = tf_ghost_bot::GroupKnows( grp, i, now, pos );		// P15cl.5 (D2): a mate knows where he was
		if( !known )
		{
			g.blindGuessUntil[i] = 0.0f;
			continue;
		}
		const float d = ( pos - pl->pev->origin ).Length();
		idx[n] = i;
		posOf[n] = pos;
		distU[n] = d;
		leftS[n] = FlashChargeWorth( d * kRouteFactor, left ) ? left : 0.0f;
		attackers[n] = 0;
		n++;
	}
	int pick = -1;
	if( grp >= 0 )
	{
		int mates[32];
		const int nm = tf_ghost_bot::GroupMembers( grp, mates, 32 );
		for( int mi = 0; mi < nm; mi++ )
		{
			CTfBot *mb = mates[mi] != me ? tf_bot_manager::Find( mates[mi] ) : nullptr;
			if( !mb || mb->m_gr.groupPick <= 0 )
				continue;
			for( int k = 0; k < n; k++ )
				if( idx[k] == mb->m_gr.groupPick )
					attackers[k]++;
		}
		for( int k = 0; k < n; k++ )
			if( g.groupPick > 0 && idx[k] == g.groupPick && leftS[k] > 0.0f )
				pick = k;		// the bot keeps the target it took
		if( pick < 0 )
			pick = PickGroupTarget( distU, attackers, leftS, n );
	}
	else
	{
		float bestD = 1e9f;
		for( int k = 0; k < n; k++ )
			if( leftS[k] > 0.0f && distU[k] < bestD )
			{
				pick = k;
				bestD = distU[k];
			}
	}
	if( pick < 0 )
	{
		g.groupPick = 0;
		return 0;
	}
	leftOut = leftS[pick];
	g.guessPos = posOf[pick];
	g.groupPick = grp >= 0 ? idx[pick] : 0;
	return idx[pick];
}

// P15cl.5 (D4, L5.5): true when this bot must not throw: the group's flash is on the way, or a member that holds a flashbang and has the same target is nearer to him (it throws, the others wait for the burst)
bool CTfBot::GhostGroupHolds( CBasePlayer *pl, float now )
{
	( void )pl;
	const int me = ENTINDEX( m_edict );
	const int grp = tf_ghost_bot::GroupOf( me );
	if( grp < 0 )
		return false;
	if( tf_ghost_bot::GroupFlashBusy( grp, now, me ))
		return true;
	int mates[32], ents[32], n = 0;
	float dist[32];
	bool has[32];
	const int nm = tf_ghost_bot::GroupMembers( grp, mates, 32 );
	for( int mi = 0; mi < nm; mi++ )
	{
		CTfBot *mb = mates[mi] == me ? this : tf_bot_manager::Find( mates[mi] );
		if( !mb || mb->m_gr.atkTarget != m_gr.atkTarget )
			continue;
		ents[n] = mates[mi];
		dist[n] = mb->m_gr.atkDist;
		has[n] = mb->m_gr.hasFlashNow && !mb->m_gr.flashDone;
		n++;
	}
	const int who = GroupFlashStartAsk( dist, has, n, false );
	return who >= 0 && ents[who] != me;
}

// the 10 Hz step
void CTfBot::GhostRebelStep( CBasePlayer *pl, float now )
{
	GhostRebel &g = m_gr;
	if( !tf_ghost_server::IsGhost( pl ))
	{
		if( g.on )
			g = GhostRebel();
		m_moveCap = 0.0f;
		return;
	}
	g.on = true;
	const int me = ENTINDEX( m_edict );
	const Vector chest = pl->pev->origin;
	// ---- what the bot knows of the Special Force (D10.2: its own senses only, 3 s fresh) ----
	KnownSf ks[kMaxKnown];
	int nk = 0;
	float nearest = 1e9f;
	bool anyView = false;
	for( int i = 1; i <= gpGlobals->maxClients && nk < kMaxKnown; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !SfAlive( p ) || i == me )
			continue;
		const Entry *e = m_mem.LastKnown( i );
		const bool keep = g.sneak && i == g.sneakKeepEnt && e && now - e->time <= kSneakKeepS;		// P15cu.6: the mission target stays known a little longer while the bot circles to his side (it cannot look at him all the way)
		if( !e || ( e->src != KnowSource::Seen && e->src != KnowSource::LastSeen ) || ( now - e->time > kSfFresh && !keep ))
			continue;
		bool clear;
		const float off = ViewOffDeg( p, chest, clear );
		const float d = ( p->pev->origin - chest ).Length();
		ks[nk++] = KnownSf{ p, d, InSfView( off, clear ) };
		nearest = fminf( nearest, d );
		anyView = anyView || InSfView( off, clear );
		g.lastSenseAt = fmaxf( g.lastSenseAt, e->time );
	}
	for( int j = 0; j < m_mem.Count(); j++ )
	{
		const Entry &e = m_mem.At( j );
		if(( e.src != KnowSource::Heard && e.src != KnowSource::Hit ) || now - e.time > kSfFresh )
			continue;
		nearest = fminf( nearest, ( Vector( e.pos.x, e.pos.y, e.pos.z ) - chest ).Length());
		g.lastSenseAt = fmaxf( g.lastSenseAt, e.time );
	}
	g.knownCount = nk;
	g.nearestU = nearest;
	g.inView = anyView;
	// ---- P15cu.6: how many known players see the bot, and who holds still (D6.5) ----
	g.sneak = SneakOn();
	g.viewCount = 0;
	g.heldCount = 0;
	int entsK[kMaxKnown];
	float distsK[kMaxKnown];
	for( int k = 0; k < nk; k++ )
	{
		const int ent = ks[k].pl->entindex();
		entsK[k] = ent;
		distsK[k] = ks[k].distU;
		g.viewCount += ks[k].inView ? 1 : 0;
		const float moved = ( ks[k].pl->pev->origin - g.heldAt[ent] ).Length();
		if( moved >= kHeldMoveU || g.heldSince[ent] <= 0.0f )
		{
			g.heldAt[ent] = ks[k].pl->pev->origin;
			g.heldSince[ent] = now;
		}
		else if( IsHeld( moved, now - g.heldSince[ent], false ))
			g.heldCount++;
	}
	const bool hitRecently = now - m_hitAt < kSfFresh;
	// ---- D10.3: walk unless it is safe to run ----
	const bool safeRun = SafeToRun( nearest, anyView );
	if( !safeRun )
		g.walkUntil = now + kRunHold;
	const char *walkWhy = safeRun ? "safe" : ( nearest < kSafeRunM * kUnitsPerMeter ? "sf-near" : "in-view" );	// the words of a walking step
	// ---- D10.9: the carrier runs when walking would not reach the site and plant in time ----
	g.rush = false;
	if(( m_role == Role::Carry || m_role == Role::Rush ) && HasC4( pl ) && tf_mode::Active())
	{
		MissionFacts f = { false, Phase::NoMission, 0, 0.0f, 0, 0.0f };
		tf_mode::Active()->GetMissionFacts( f );
		if( f.hasMission && f.roundLeft > 0.0f )
		{
			float pathU = 1e9f;
			if( tf_bomb::InZone( pl, nullptr ))
				pathU = 0.0f;
			else
				for( int s = 0; s < tf_bot_map::SiteCount(); s++ )
					pathU = fminf( pathU, ( tf_bot_map::Centre( s ) - pl->pev->origin ).Length() * kRouteFactor );
			if( pathU < 1e8f && CarrierMustRush( f.roundLeft, pathU ))
			{
				g.rush = true;
			}
		}
	}
	// ---- D10.8: the flee ----
	const int seen = tf_ghost_bot::SfSeenBy( me, now ) + ( hitRecently ? 1 : 0 );
	const int aware = tf_ghost_bot::SfAware( me, now );
	// ---- P15cl.6: a wounded ghost weighs his teammates (the other ghosts of his group, not himself) against the Special Force players the group knows within 20 m ----
	const int grpNow = tf_ghost_bot::GroupOf( me );
	const int teammates = grpNow >= 0 ? ( tf_ghost_bot::GroupSize( grpNow ) > 1 ? tf_ghost_bot::GroupSize( grpNow ) - 1 : 0 ) : 0;
	if( g.orderKind == 2 )
	{
		// a mate's push order: charge this player (the normal approach, the unaware-or-busy test skipped)
		CBasePlayer *ot = (CBasePlayer *)UTIL_PlayerByIndex( g.orderTarget );
		if( g.flee == 0 && SfAlive( ot ) && now - g.orderAt <= kLowOrderValidS )
		{
			g.pushTarget = g.orderTarget;
			g.pushUntil = now + kLowPushHoldS;
			g.pushTeam = g.orderTeam;
			g.pushEnemies = g.orderEnemies;
			g.groupPushes++;
			ALERT( at_console, "TFBOT ghost-push slot=%d target=%d why=group-order from=%d teammates=%d enemies=%d\n", m_index, g.pushTarget, g.orderFrom, g.orderTeam, g.orderEnemies );
		}
		g.orderKind = 0;
	}
	if( g.pushUntil > 0.0f && ( now >= g.pushUntil || g.flee != 0 || !SfAlive( (CBasePlayer *)UTIL_PlayerByIndex( g.pushTarget ))))
	{
		g.pushUntil = 0.0f;
		g.pushTarget = 0;
	}
	LowHealthChoice lh = LowHealthChoice::None;
	if( g.flee == 0 && pl->pev->health < kFleeHealth && now >= g.pushUntil )
	{
		int ee[8];
		Vector ep[8];
		float ed[8];
		const int ne = GhostEnemiesNear( pl, now, ee, ep, ed, 8 );
		lh = ChooseLowHealth( pl->pev->health, teammates, ne, now - g.lastResume );
		if( lh != LowHealthChoice::None && now >= g.lowOrderedUntil )
		{
			g.lowOrderedUntil = now + 5.0f;
			ALERT( at_console, "TFBOT ghost-lowhealth slot=%d health=%.0f teammates=%d enemies=%d choice=%s nearest=%.1f\n", m_index, pl->pev->health, teammates, ne, LowHealthChoiceName( lh ), ed[0] / kUnitsPerMeter );
			if( lh == LowHealthChoice::Flee )
			{
				g.nRevenge = ne < kRevengeMax ? ne : kRevengeMax;
				for( int i = 0; i < g.nRevenge; i++ )
					g.revengePos[i] = ep[i];
				g.lowFlees++;
				tf_ghost_bot::OrderGroupFlee( me, now, ep, g.nRevenge );
			}
			else
			{
				g.pushTarget = ee[0];
				g.pushUntil = now + kLowPushHoldS;
				g.pushTeam = teammates;
				g.pushEnemies = ne;
				g.lowPushes++;
				tf_ghost_bot::OrderGroupAttack( me, now, ee[0], teammates, ne );
			}
		}
	}
	// a flee order of a mate (not for a carrier planting in a zone, nor for a bot already in a knife fight)
	bool ordered = false;
	if( g.orderKind == 1 )
	{
		const bool planting = ( m_role == Role::Carry || m_role == Role::Rush ) && HasC4( pl ) && tf_bomb::InZone( pl, nullptr );
		const bool knifeFight = g.atkTarget > 0 && now < g.atkLatchUntil && g.atkDist < kMeleeLatchU;
		if( now - g.orderAt > kLowOrderValidS || g.flee != 0 || planting || knifeFight )
		{
			if( now - g.orderAt <= kLowOrderValidS && g.flee == 0 )
				ALERT( at_console, "TFBOT ghost-flee slot=%d order-ignored from=%d why=%s\n", m_index, g.orderFrom, planting ? "planting" : "knife-fight" );
			g.orderKind = 0;
		}
		else
		{
			ordered = true;
			g.nRevenge = g.nOrderPos;
			for( int i = 0; i < g.nOrderPos; i++ )
				g.revengePos[i] = g.orderPos[i];
		}
	}
	bool wantFlee;
	if( ordered || lh == LowHealthChoice::Flee )
		wantFlee = true;
	else if( lh == LowHealthChoice::Attack || now < g.pushUntil )
		wantFlee = false;		// the group is strong enough (or a push is on): no flee
	else
		wantFlee = ShouldFlee( pl->pev->health, seen, 0, now - g.lastResume ) || ( ShouldFlee( kFleeHealth + 1.0f, 0, aware, now - g.lastResume ) && !AwareFleeStays( teammates, aware )) || ( g.sneak && g.frozenLeave );
	if( g.flee == 0 && now >= g.noSpotUntil && ( now < g.repickUntil || wantFlee ))
	{
		const int r = PickFleeSpot( pl );
		if( r < 0 && now >= g.fleeLogAt )
		{
			g.fleeLogAt = now + 1.0f;
			ALERT( at_aiconsole, "TFBOT ghost-flee slot=%d pick busy (the path budget of this frame is spent, asked again next tick)\n", m_index );
		}
		if( r == 1 )
		{
			g.frozenLeave = false;
			g.flee = 1;
			g.fleeStartAt = now;
			g.bestSpotU = 1e9f;
			g.bestSpotAt = now;
			g.repickUntil = 0.0f;
			g.lastFleeAt = now;
			g.lastSenseAt = fmaxf( g.lastSenseAt, now );
			g.fleesTotal++;
			g.atkLatchUntil = 0.0f;
			g.chargeWant = false;
			m_follower.Clear();
			m_goalNode = -1;
			if( m_throw.active )
				AbortThrow( "flee" );
			ALERT( at_console, "TFBOT ghost-flee slot=%d health=%.0f seen=%d aware=%d spot=%d path=%.1f why=%s from=%d teammates=%d\n", m_index, pl->pev->health, seen, aware, g.fleeNode, g.fleePathU / kUnitsPerMeter, ordered ? "group-order" : ( lh == LowHealthChoice::Flee ? "low-health" : "health-or-aware" ), ordered ? g.orderFrom : m_index, teammates );
			if( ordered )
			{
				g.groupFlees++;
				g.orderKind = 0;
			}
		}
		else if( r == 0 )
		{
			g.noSpotUntil = now + 2.0f;
			g.noSpotTotal++;
			ALERT( at_console, "TFBOT ghost-flee slot=%d health=%.0f seen=%d aware=%d spot=-1 path=0.0 note=no-spot-fights-back\n", m_index, pl->pev->health, seen, aware );
			if( ordered )
			{
				g.orderKind = 0;
				g.nRevenge = 0;
			}
		}
	}
	else if( g.flee == 1 && now - g.fleeStartAt > kFleeGiveUp )
	{
		g.flee = 2;		// it did not get there: it hides where it stands
		g.arrivedAt = now;
		m_follower.Clear();
	}
	else if( g.flee == 2 && ShouldResume( now - fmaxf( g.lastSenseAt, g.arrivedAt )))		// the quiet is counted at the spot: arrival or the last sighting, whichever is later
		GhostRebelResume( now, "quiet" );
	// ---- D10.6 + P15cj.1 (D8): the attack test on the bot's target, and the approach step (stalk, shield front / back, flash, charge) ----
	g.atkTarget = 0;
	g.intercepting = false;
	g.arcRun = false;
	g.atkSafe = false;
	g.fightBack = false;
	g.backHeld = false;
	g.step = GhostApproachStep::Stalk;
	const bool hasFlash = GrenadeCount( pl, GrenadeKind::Flash ) > 0 && pl->HasNamedPlayerItem( "weapon_flashbang" );
	g.hasFlashNow = hasFlash;
	if( g.flashDone && now >= g.flashNextAt )
		g.flashDone = false;		// a flash given up (no landing) is tried again 6 s later, on this or another target
	int tgt = 0;
	bool held = false;
	// ---- P15cl.4 (D3): a flashbang burst: guess who it blinded (from what the bot knows only), then charge the nearest guessed-blind Special Force player it can reach in time ----
	GhostNoticeBursts( pl, now );
	GhostShareGuesses( pl, now );
	g.guessing = false;
	g.guessLeft = 0.0f;
	if( g.flee == 0 )
	{
		const int gt = GhostGuessTarget( pl, now, g.guessLeft );
		if( gt > 0 )
		{
			tgt = gt;
			g.guessing = true;
			const Entry *ge = m_mem.LastKnown( gt );
			held = !( ge && ge->src == KnowSource::Seen && now - ge->time < 0.6f );
		}
		else
			g.groupPick = 0;
	}
	g.pushing = false;
	if( g.flee == 0 && !g.guessing && g.pushTarget > 0 && now < g.pushUntil )
	{
		// P15cl.6 (D4): the low-health push: the nearest known Special Force player is the target (the flash first, then the charge); the unaware-or-busy test is skipped
		CBasePlayer *pt = (CBasePlayer *)UTIL_PlayerByIndex( g.pushTarget );
		if( SfAlive( pt ))
		{
			tgt = g.pushTarget;
			g.pushing = true;
			const Entry *pe = m_mem.LastKnown( tgt );
			const bool seenNow = pe && pe->src == KnowSource::Seen && now - pe->time < 0.6f;
			held = !seenNow;
			Vector gp;
			if( seenNow )
				g.pushPos = pt->pev->origin;
			else if( pe && ( pe->src == KnowSource::Seen || pe->src == KnowSource::LastSeen || pe->src == KnowSource::Heard ))
				g.pushPos = Vector( pe->pos.x, pe->pos.y, pe->pos.z );
			else if( tf_ghost_bot::GroupKnows( tf_ghost_bot::GroupOf( me ), tgt, now, gp ))
				g.pushPos = gp;
			else if( g.pushPos.Length() < 1.0f )
				g.pushPos = pt->pev->origin;
		}
	}
	// ---- P15cu.6 (D6.1): the mission target among the known players (the brain prefers it next tick), and the hold spot (D6.6) ----
	g.preferEnt = 0;
	g.sneakTarget = 0;
	g.sneakApproach = false;
	int sneakEnt = 0, sneakWatchers = 0;
	if( g.sneak && g.flee == 0 )
		sneakEnt = GhostSneakPick( pl, now, entsK, distsK, nk, sneakWatchers );
	else
		g.mission = GhostMission::None;
	GhostSpotUpdate( pl, now, g.sneak && g.flee == 0 );
	// ---- P15cv.5 (H127, D7): a hostage this ghost hunter sees (any state): the sneak up to it and the knife ----
	g.hostWaiting = false;
	if( g.sneak && SneakBOn() && g.mission == GhostMission::Hostage && tf_bot_team::HostageGhostMatch())
	{
		// P15cx.4 (H157): a near hostage is this ghost's FIRST target, ahead of every Special Force player; no ghost-wait, no 2.5 m, no hit-recently, no guess / push gate; only a grenade throw in progress holds it
		const float up[3] = { g.hostBackPt.x, g.hostBackPt.y, g.hostBackPt.z + 36.0f };
		const int hw = g.hostEnt > 0 ? WayWatchers( entsK, nk, 0, chest, Vector( up[0], up[1], up[2] )) : 0;
		const int ne = GhostNearHostagePick( pl, now, hw );
		g.hostWatchers = hw;
		if( ne > 0 && g.flee != 0 )
		{
			if( !g.nearHeld )
			{
				g.nearHeld = true;
				tf_bot_team::GhostNote( 5 );
				ALERT( at_console, "TFBOT ghost-hostage slot=%d hostage=%d held why=flee\n", m_index, ne );
			}
			g.hostEnt = 0;
		}
		else if( ne > 0 && !tf_bot::NearHostageMayGo( m_throw.active ))
		{
			if( !g.nearHeld )
			{
				g.nearHeld = true;
				tf_bot_team::GhostNote( 4 );
				ALERT( at_console, "TFBOT ghost-hostage slot=%d hostage=%d held why=throw\n", m_index, ne );
			}
			g.hostEnt = 0;
		}
		else if( ne > 0 )
		{
			g.hostEnt = ne;
			if( !g.nearWent )
			{
				g.nearWent = true;
				tf_bot_team::GhostNote( 1 );
			}
		}
		else
			g.hostEnt = 0;
	}
	else if( g.sneak && SneakBOn() && g.flee == 0 && g.mission == GhostMission::Hostage && !g.guessing && !g.pushing && !hitRecently && ( nearest > 100.0f || g.hostEnt > 0 ))
	{
		if( GhostHostagePick( pl, now, sneakEnt, sneakWatchers ) > 0 )
		{
			const float up[3] = { g.hostBackPt.x, g.hostBackPt.y, g.hostBackPt.z + 36.0f };
			g.hostWatchers = ( g.hostPos - chest ).Length() <= kGhostApproachM * kUnitsPerMeter ? WayWatchers( entsK, nk, 0, chest, Vector( up[0], up[1], up[2] )) : 0;
			if( !HostageHuntMayGo( g.hostWatchers ))
			{
				g.hostWaiting = true;
				if( g.hostWaitSince < 0.0f )
				{
					g.hostWaitSince = now;
					g.approachesBlocked++;
					ALERT( at_console, "TFBOT ghost-wait slot=%d target=%d watchers=%d hostage=1\n", m_index, g.hostEnt, g.hostWatchers );
				}
				else if( now - g.hostWaitSince >= kWaitSwitchS )
				{
					g.hostPauseUntil = now + 8.0f;
					g.hostEnt = 0;
					g.hostWaiting = false;
					g.hostWaitSince = -100.0f;
					ALERT( at_console, "TFBOT ghost-wait slot=%d hostage=1 switch=1\n", m_index );
				}
			}
			else
				g.hostWaitSince = -100.0f;
		}
	}
	else
		g.hostEnt = 0;
	if( g.flee == 0 && !g.guessing && !g.pushing && g.hostEnt == 0 )
	{
		bool seenTarget = false;
		if( m_targetEnt > 0 && m_targetEnt <= gpGlobals->maxClients )
		{
			CBasePlayer *tp0 = (CBasePlayer *)UTIL_PlayerByIndex( m_targetEnt );
			const Entry *te0 = SfAlive( tp0 ) ? m_mem.LastKnown( m_targetEnt ) : nullptr;
			seenTarget = te0 && te0->src == KnowSource::Seen && now - te0->time < 0.6f;
		}
		const bool holdOnly = g.sneak && g.spotKind != 0 && g.spotArrived && sneakEnt == 0 && !hitRecently;		// an ambusher or the plant cover in place fights only what comes near
		if( sneakEnt > 0 )
		{
			tgt = sneakEnt;
			g.sneakTarget = sneakEnt;
			g.sneakKeepEnt = sneakEnt;
			g.preferEnt = sneakEnt;
			const Entry *se = m_mem.LastKnown( sneakEnt );
			held = !( se && se->src == KnowSource::Seen && now - se->time < 0.6f );
			// self-defence: the player the brain fights wins when he hurts the bot or is within 5 m
			if( seenTarget && m_targetEnt != sneakEnt )
			{
				CBasePlayer *bt = (CBasePlayer *)UTIL_PlayerByIndex( m_targetEnt );
				if( hitRecently || ( bt->pev->origin - chest ).Length() < 5.0f * kUnitsPerMeter )
				{
					tgt = m_targetEnt;
					held = false;
					g.sneakTarget = 0;
				}
			}
		}
		else if( seenTarget && !holdOnly )
			tgt = m_targetEnt;
	}
	if( tgt > 0 )
	{
		CBasePlayer *tp = (CBasePlayer *)UTIL_PlayerByIndex( tgt );
		g.atkTarget = tgt;
		g.backHeld = held;
		Vector tNow = tp->pev->origin;
		if( g.pushing && held )
			tNow = g.pushPos;
		if( g.guessing && held )
			tNow = g.guessPos;		// P15cl.4: a guessed-blind player it does not see is run to where it last knew him (P15cl.5: or a mate did), not where he is
		if( g.sneakTarget == tgt && held )
			if( const Entry *ke = m_mem.LastKnown( tgt ))
				tNow = Vector( ke->pos.x, ke->pos.y, ke->pos.z );		// P15cu.6: a mission target it does not see now: where it last knew him
		const float dist = ( tNow - chest ).Length();
		g.atkDist = dist;
		bool clear;
		const float off = ViewOffDeg( tp, chest, clear );
		const bool inHis = InSfView( off, clear );
		bool others = false, nearTarget = false;
		int watchers = 0;
		for( int k = 0; k < nk; k++ )
		{
			if( ks[k].pl == tp )
				continue;
			const bool watches = ks[k].inView && !( g.blindGuessUntil[ks[k].pl->entindex()] > now );		// P15cl.4: a player it guesses blind does not count as a watcher
			others = others || watches;
			watchers += watches ? 1 : 0;
			nearTarget = nearTarget || ( ks[k].pl->pev->origin - tp->pev->origin ).Length() <= kSafeRunM * kUnitsPerMeter;
		}
		const int groupSize = tf_ghost_bot::GroupSize( tf_ghost_bot::GroupOf( me ));
		const bool groupCharge = g.guessing && groupSize >= 2;
		if( groupCharge && others && GroupChargeSafe( groupSize, watchers ))
			others = false;		// P15cl.5 (L5.4): a group bigger than the watchers who are not blind charges anyway
		if( groupCharge && g.chargeWant && !g.flashAsk )
			g.chargeWant = false;		// the burst has come: a waiting member goes now, not at the end of its wait
		const bool reloading = Reloading( tp ), planting = tf_bomb::IsFrozen( tp ), blind = tf_radar_server::IsFlashed( tp, now );
		const bool firing = ( tp->pev->button & IN_ATTACK ) != 0;
		const GhostAttackIn in = { dist, inHis, reloading, planting, blind, firing, off, others };
		const bool safe = GhostAttackSafe( in ) || g.pushing;		// P15cl.6: a push goes although he is aware
		// being hit on the way and close to the target: fight back (no freeze, D10.8)
		g.fightBack = hitRecently && dist <= kChargeM * kUnitsPerMeter && now - m_hitAt < 1.5f;
		bool go = safe || g.fightBack || dist < kMeleeLatchU;
		const bool was = now < g.atkLatchUntil;
		bool hasFlashEff = hasFlash && !g.fightBack;
		bool shieldFront = false;
		const bool blindOrBusy = reloading || planting || blind;
		g.targetBlindBusy = blindOrBusy;
		// ---- P15cu.6: who sees the way in (both modes: the baseline counts too), the side, the wait, the freeze guard, the flash only where it pays ----
		int wayW = 0;
		float backPt[3];
		const float org[3] = { tNow.x, tNow.y, tNow.z };
		SidePoint( org, tp->pev->v_angle.y, AttackSide::Back, kStandOffU, backPt );
		if( dist <= kGhostApproachM * kUnitsPerMeter )
			wayW = WayWatchers( entsK, nk, tgt, chest, Vector( backPt[0], backPt[1], backPt[2] ));
		g.watchersWay = wayW;
		g.sneakApproach = g.sneak && !g.guessing && !g.pushing;
		g.waiting = false;
		ShieldCarry carry = ShieldCarry::None;
		float offBot = 0.0f;
		AttackSide side = AttackSide::Back;
		if( g.sneak )
		{
			// the side and its point are kept for every target (a guessed-blind one too: the flank entry runs to it)
			carry = ShieldCarryOf( tp );
			offBot = OffFacingDeg( tp, chest );
			g.offBot = offBot;
			bool preferredWatched = wayW > ( SneakBOn() ? kGroupWatchers - 1 : 0 ) && carry != ShieldCarry::OnBack;		// P15cu.6b: one watcher no longer sends the bot to his side (it approaches the back, the group rule stops two or more)
			if( carry == ShieldCarry::OnBack )
			{
				float frontPt[3];
				SidePoint( org, tp->pev->v_angle.y, AttackSide::Front, kStandOffU, frontPt );
				preferredWatched = WayWatchers( entsK, nk, tgt, chest, Vector( frontPt[0], frontPt[1], frontPt[2] )) > 0;
			}
			side = AttackSideFor( carry, preferredWatched, offBot > 0.0f );
			float sp[3];
			SidePoint( org, tp->pev->v_angle.y, side, kStandOffU, sp );
			g.sidePt = Vector( sp[0], sp[1], sp[2] );
			// P15cu.6b (D7.5): an ambusher in place does not chase a passer (he walks as fast as it runs): it runs to where he will be when it arrives
			g.intercepting = false;
			if( SneakBOn() && g.spotKind == 1 && g.spotArrived && !held && carry == ShieldCarry::None )
			{
				Vector vel = tp->pev->velocity;
				vel.z = 0.0f;
				if( vel.Length() > 40.0f )
				{
					Vector pp = tNow;
					for( int it = 0; it < 3; it++ )
						pp = tNow + vel * fminf( 2.0f, ( pp - chest ).Length2D() / tf_speed::kBaseMaxSpeed );
					g.sidePt = Vector( pp.x, pp.y, g.sidePt.z );
					g.intercepting = true;
				}
			}
			g.sidePtAt = now;
			g.side = side;
			g.carry = carry;
			if( (int)side * 4 + (int)carry != g.loggedSide )
			{
				g.loggedSide = (int)side * 4 + (int)carry;
				ALERT( at_console, "TFBOT ghost-side slot=%d target=%d carry=%s side=%s\n", m_index, tgt, ShieldCarryName( carry ), AttackSideName( side ));
			}
		}
		if( g.sneakApproach )
		{
			const bool arcOk = ( SneakBOn() ? InStrikeArc( side, offBot ) : InSideArc( side, offBot )) || ( g.intercepting && !inHis );		// an ambusher strikes a passer who does not see it, from his back or his side
			shieldFront = carry == ShieldCarry::InHand && fabsf( offBot ) < 45.0f;		// the covered face: the knife never meets it
			const bool arcWanted = blindOrBusy && SneakBOn() && WantsBackArc( 0.0f, planting || ( reloading && dist > 2.5f * kUnitsPerMeter ));		// P15cu.6b (D7.4): a player busy planting or defusing is struck from his back, after the run round to it
			const bool arcGate = ( arcOk || ( blindOrBusy && !arcWanted )) && !shieldFront;
			go = ( safe || dist < kMeleeLatchU ) && arcGate && ( blindOrBusy || dist <= kStrikeStartU );		// a player who is not blind or busy is struck from within 3 m: the dash is the last 96 u
			if( g.fightBack && !shieldFront )
				go = true;
			// the freeze guard (D6.7): within 3 m of a player who faces the bot for 2 s, it swings or leaves
			const bool facing = inHis && dist <= kFreezeM * kUnitsPerMeter;
			if( facing )
			{
				if( g.frontSince < 0.0f )
					g.frontSince = now;
			}
			else
				g.frontSince = -100.0f;
			if( facing && FrozenInFront( dist, true, now - g.frontSince ) && g.frozenLeave == false )
			{
				const bool swing = pl->pev->health >= 50.0f && wayW == 0 && !shieldFront;
				g.freezes++;
				g.frontSince = now;
				ALERT( at_console, "TFBOT ghost-freeze slot=%d target=%d action=%s dist=%.1f\n", m_index, tgt, swing ? "swing" : "leave", dist / kUnitsPerMeter );
				if( swing )
					go = true;
				else
					g.frozenLeave = true;
			}
			const bool held2 = g.heldSince[tgt] > 0.0f && IsHeld(( tp->pev->origin - g.heldAt[tgt] ).Length(), now - g.heldSince[tgt], blindOrBusy );
			hasFlashEff = hasFlashEff && ( held2 || wayW >= kGroupWatchers || inHis );		// a flashbang pays on a held position, a group or a player who faces the bot; an unaware lone player gets the knife
			if( !was && dist <= kGhostApproachM * kUnitsPerMeter && !g.fightBack && !MayStartApproach( wayW, blindOrBusy ))
			{
				g.waiting = true;
				go = false;
				if( g.waitSince < 0.0f )
				{
					g.waitSince = now;
					g.approachesBlocked++;
					g.waitLogAt = now;
					ALERT( at_console, "TFBOT ghost-wait slot=%d target=%d watchers=%d dist=%.1f\n", m_index, tgt, wayW, dist / kUnitsPerMeter );
				}
				else if( now - g.waitSince >= kWaitSwitchS )
				{
					g.avoidUntil[tgt] = now + 8.0f;
					g.waitSince = -100.0f;
					if( g.sneakKeepEnt == tgt )
						g.sneakKeepEnt = 0;
					ALERT( at_console, "TFBOT ghost-wait slot=%d target=%d watchers=%d switch=1\n", m_index, tgt, wayW );
				}
			}
			else
				g.waitSince = -100.0f;
		}
		else
		{
			g.waitSince = -100.0f;
			g.frontSince = -100.0f;
		}
		// the approach start (the baseline logs it too, for the same count): the target is within 20 m and nothing holds the bot back
		if( dist <= kGhostApproachM * kUnitsPerMeter && !g.waiting )
		{
			if( !g.inApproach )
			{
				g.inApproach = true;
				g.approachesStarted++;
				ALERT( at_console, "TFBOT ghost-approach-start slot=%d target=%d watchers=%d sneak=%d dist=%.1f busy=%d\n", m_index, tgt, wayW, g.sneak ? 1 : 0, dist / kUnitsPerMeter, blindOrBusy ? 1 : 0 );
			}
		}
		else if( dist > kGhostApproachM * kUnitsPerMeter )
			g.inApproach = false;
		// P15cu.6b (D7.4): a guessed-blind player is struck from his back when the blindness lasts long enough to run round to it (the run to his side point, then the swing)
		g.arcRun = false;
		if( g.sneak && SneakBOn() && g.guessing && !g.fightBack && !held && dist <= kGhostApproachM * kUnitsPerMeter && WantsBackArc( g.guessLeft, planting ) && !InStrikeArc( side, offBot ))
		{
			g.arcRun = true;
			go = false;
			if( now >= g.arcLogAt )
			{
				g.arcLogAt = now + 1.5f;
				g.arcWaits++;
				ALERT( at_console, "TFBOT ghost-arc slot=%d target=%d left=%.1f dist=%.1f off=%.0f side=%s\n", m_index, tgt, g.guessLeft, dist / kUnitsPerMeter, offBot, AttackSideName( side ));
			}
		}
		const GhostApproachIn ain = { hasFlashEff, g.flashDone, g.chargeWant && now < g.flashWaitUntil, dist, go, inHis, g.guessing };
		g.step = NextGhostApproach( ain );
		if( g.arcRun && g.step == GhostApproachStep::Charge && !was )
			g.step = GhostApproachStep::Stalk;
		if( was && g.step != GhostApproachStep::Flash && !( g.sneakApproach && shieldFront && !blindOrBusy ))
			g.step = GhostApproachStep::Charge;		// a charge that began goes on (kAtkLatch)
		if( g.step == GhostApproachStep::Charge )
		{
			if( !was )
			{
				g.chargesTotal++;
				const int vip = tf_mode::Active() ? tf_mode::Active()->VipIndex() : 0;
				const char *w = ( vip > 0 && tgt == vip ) ? "vip" : ( !inHis ? ( off > 120.0f ? "behind" : "side" ) : ( g.fightBack ? "fight-back" : "busy" ));
				if( groupCharge )
				{
					g.flashChargesTotal++;
					g.groupCharges++;
					ALERT( at_console, "TFBOT ghost-attack slot=%d target=%d why=group-flash group=%d size=%d dist=%.1f left=%.1f watchers=%d flash=%d\n", m_index, tgt, tf_ghost_bot::GroupOf( me ), groupSize, dist / kUnitsPerMeter, g.guessLeft, watchers, hasFlash ? 1 : 0 );
				}
				else if( g.pushing )
				{
					ALERT( at_console, "TFBOT ghost-attack slot=%d target=%d why=low-health-push dist=%.1f teammates=%d enemies=%d flash=%d\n", m_index, tgt, dist / kUnitsPerMeter, g.pushTeam, g.pushEnemies, hasFlash ? 1 : 0 );
				}
				else if( g.guessing )
				{
					g.flashChargesTotal++;
					ALERT( at_console, "TFBOT ghost-attack slot=%d target=%d why=flash-guess dist=%.1f left=%.1f known=%d near=%d flash=%d\n", m_index, tgt, dist / kUnitsPerMeter, g.guessLeft, nk, nearTarget ? 1 : 0, hasFlash ? 1 : 0 );
				}
				else
					ALERT( at_console, "TFBOT ghost-attack slot=%d target=%d why=%s dist=%.1f known=%d near=%d flash=%d\n", m_index, tgt, w, dist / kUnitsPerMeter, nk, nearTarget ? 1 : 0, hasFlash ? 1 : 0 );
				g.chargeStartAt = now;
				if( g.sneak && g.spotKind == 1 && g.spotArrived )
				{
					g.ambushHits++;
					g.spotArrivedAt = now;
					ALERT( at_console, "TFBOT ghost-ambush-hit slot=%d target=%d spot=%d dist=%.1f\n", m_index, tgt, g.spotNode, dist / kUnitsPerMeter );
				}
				if( g.sneak && g.flankPending )
				{
					g.flankPending = false;
					const bool ok = FlankEntryOk( g.offBot );
					ALERT( at_console, "TFBOT ghost-flank-entry slot=%d target=%d angle=%.0f ok=%d\n", m_index, tgt, fabsf( g.offBot ), ok ? 1 : 0 );
					if( !ok )
					{
						g.flankRoute = true;
						g.flankUntil = now + 3.0f;
					}
				}
			}
			g.atkLatchUntil = now + kAtkLatch;
		}
		g.atkSafe = g.step == GhostApproachStep::Charge;
		// the carrier prefers walking and hiding over fighting: it fights only a target that blocks the way
		const bool carrier = m_role == Role::Carry || m_role == Role::Rush;
		if( carrier && !g.fightBack && dist > kCarrierBlockU )
		{
			g.atkSafe = false;
			g.atkTarget = 0;
			g.step = GhostApproachStep::Stalk;
			m_tasks.Remove( TaskId::FightEnemy );
		}
	}
	// ---- P15cj.1 (D8, D11): the flash goes first. Begin: ask the grenade planner for a forced throw at the target; thrown: wait for the burst; no landing in kGhostFlashSearchS: give it up for 6 s ----
	if( g.step == GhostApproachStep::Flash && !g.chargeWant && g.atkTarget > 0 && hasFlash && GhostGroupHolds( pl, now ))
	{
		// P15cl.5 (D4): another member throws the group's flash (it is nearer to the target, or its flash is already on the way): this one keeps its flashbang and waits for the burst
		g.chargeWant = true;
		g.flashAsk = false;
		g.flashWaitUntil = now + kGhostFlashSearchS + 0.5f;
		g.flashDone = true;
		g.flashNextAt = now + 6.0f;
		g.groupFlashSkips++;
		ALERT( at_console, "TFBOT ghost-flash slot=%d target=%d skipped why=group-flash-busy group=%d\n", m_index, g.atkTarget, tf_ghost_bot::GroupOf( me ));
	}
	else if( g.step == GhostApproachStep::Flash && !g.chargeWant && g.atkTarget > 0 && hasFlash )
	{
		tf_ghost_bot::NoteGroupFlash( me, now + kGhostFlashSearchS + 2.2f );
		g.chargeWant = true;
		g.flashAsk = true;
		g.flashAskAt = now;
		g.flashWaitUntil = now + kGhostFlashSearchS;
		g.thrownBase = ThrownTotal();
		g.flashTarget = g.atkTarget;
		ALERT( at_console, "TFBOT ghost-flash slot=%d target=%d ask dist=%.1f group=%d\n", m_index, g.atkTarget, g.atkDist / kUnitsPerMeter, tf_ghost_bot::GroupOf( me ));
	}
	if( g.chargeWant && g.flashAsk && m_throw.active )
		g.flashWaitUntil = fmaxf( g.flashWaitUntil, now + 0.5f );		// the throw in progress keeps the charge waiting
	if( g.chargeWant && g.flashAsk && ThrownTotal() > g.thrownBase )
	{
		g.flashesTotal++;
		g.thrownBase = ThrownTotal();
		g.flashAsk = false;
		tf_ghost_bot::NoteGroupFlash( me, now + 2.2f );
		g.flashWaitUntil = now + 1.8f;		// the 1.5 s fuse and the burst: the charge starts when the Special Force player is blind
		ALERT( at_console, "TFBOT ghost-flash slot=%d target=%d thrown after=%.1f\n", m_index, g.flashTarget, now - g.flashAskAt );
		g.flankThrows++;
		g.flankPending = g.sneak;
		ALERT( at_console, "TFBOT ghost-flank slot=%d target=%d holders=%d watchers=%d throw=ok\n", m_index, g.flashTarget, g.heldCount, g.watchersWay );
	}
	if( g.chargeWant && g.flashAsk && now >= g.flashWaitUntil && !m_throw.active )
	{
		g.flashAsk = false;
		g.chargeWant = false;
		g.flashDone = true;
		g.flashNextAt = now + 6.0f;
		tf_ghost_bot::NoteGroupFlash( me, 0.0f );
		ALERT( at_console, "TFBOT ghost-flash slot=%d target=%d skipped why=%s\n", m_index, g.flashTarget, hasFlash ? "no-landing" : "no-flash" );
		if( hasFlash )
			ALERT( at_console, "TFBOT ghost-flank slot=%d target=%d holders=%d watchers=%d throw=no-landing\n", m_index, g.flashTarget, g.heldCount, g.watchersWay );
	}
	if( g.chargeWant && !g.flashAsk && now >= g.flashWaitUntil )
		g.chargeWant = false;		// the burst has been waited for
	if( g.atkTarget == 0 && !m_throw.active && g.chargeWant )
	{
		g.chargeWant = false;
		g.flashAsk = false;
	}
	if( g.step != g.loggedStep || g.atkTarget != g.loggedTarget )
	{
		g.loggedStep = g.step;
		g.loggedTarget = g.atkTarget;
		if( g.atkTarget > 0 && now >= g.stepLogAt )
		{
			g.stepLogAt = now + 0.5f;
			ALERT( at_console, "TFBOT ghost-approach slot=%d target=%d step=%s dist=%.1f\n", m_index, g.atkTarget, GhostApproachStepName( g.step ), g.atkDist / kUnitsPerMeter );
		}
	}
	// ---- the speed of this step (P15cf.11 D30: Flee > Attack > Rush > Safe > Walk; a fleeing bot is never walk-capped) ----
	const GhostStepIn stepIn = { g.flee == 1, safeRun, now >= g.walkUntil, g.rush, g.atkSafe && !g.chargeWant };	// P15cu.3: no shield approach run any more
	const GhostRunWhy runWhy = GhostStepRuns( stepIn );
	bool run = Runs( runWhy );
	const char *why = run ? GhostRunWhyName( runWhy ) : walkWhy;
	m_moveCap = run ? 0.0f : tf_speed::kMinMaxSpeed;
	// ---- P15cu.6 (D6.4): closing on a target the bot walks, or crouches when he or a second player may see it; a spot walk is a silent walk ----
	g.paceCrouch = false;
	if( g.sneak && g.flee == 0 && g.atkTarget > 0 && g.sneakApproach && !g.atkSafe )
	{
		const bool nearView = fabsf( g.offBot ) <= kSfViewHalfDeg + kSneakViewNearDeg;
		const PaceIn pin = { g.atkDist, g.targetBlindBusy, g.atkDist <= kFinalDashU, false, g.rush || g.intercepting, nearView, g.watchersWay, safeRun && now >= g.walkUntil };
		g.pace = PaceFor( pin );
		run = g.pace == SneakPace::Run;
		why = run ? "approach-run" : "sneak";
		m_moveCap = run ? 0.0f : tf_speed::kMinMaxSpeed;
		g.paceCrouch = g.pace == SneakPace::Crouch;
		if( (int)g.pace != g.loggedPace || now >= g.approachLogAt )
		{
			g.loggedPace = (int)g.pace;
			g.approachLogAt = now + 1.5f;
			ALERT( at_console, "TFBOT ghost-approach-pace slot=%d target=%d dist=%.1f pace=%s seen-by=%d\n", m_index, g.atkTarget, g.atkDist / kUnitsPerMeter, SneakPaceName( g.pace ), g.watchersWay + ( g.offBot != 0.0f && fabsf( g.offBot ) <= kSfViewHalfDeg ? 1 : 0 ));
		}
	}
	else if( g.sneak && g.flee == 0 && g.atkTarget <= 0 && g.spotKind != 0 )
	{
		run = false;
		m_moveCap = tf_speed::kMinMaxSpeed;
	}
	if( g.sneak && g.flee == 0 && g.arcRun && g.atkTarget > 0 )
	{
		run = true;		// P15cu.6b: round a blind player to his back, at the run (he cannot see it)
		why = "arc-run";
		m_moveCap = 0.0f;
	}
	if( g.sneak && g.flee == 0 && g.hostEnt > 0 )
	{
		// P15cu.6b (D7): to a hostage: the walk, the crouch when a player may see the way, the run for the last 96 u or when its rescue is about to finish
		const float hd = ( g.hostPos - chest ).Length();
		const bool urgent = false;		// P15cv.5: no rescue-about-to-finish rush any more (the HunterPick rule is gone)
		run = urgent || hd <= kFinalDashU || ( hd > kSneakM * kUnitsPerMeter && safeRun && now >= g.walkUntil );
		if( tf_bot_team::HostageGhostMatch())
			run = tf_bot::HostageDash( hd, g.inView );		// P15cx.4 (H157): the sneak walk only while the hostage is more than 3 m away and nobody sees the ghost, else the dash
		why = run ? "hostage-run" : "hostage-sneak";
		m_moveCap = run ? 0.0f : tf_speed::kMinMaxSpeed;
		g.paceCrouch = !run && g.hostWatchers > 0 && hd <= kSneakM * kUnitsPerMeter;
	}
	g.runNow = run;
	// ---- the log: on a change only ----
	const int mode = g.stillNow ? 2 : ( run ? 1 : 0 );
	const char *lw = g.stillNow ? ( g.flee == 2 ? "hide" : ( m_tasks.Current().id == TaskId::Camp ? "ambush" : ( g.flee == 0 && g.atkTarget > 0 ? "aware-target" : "wait" ))) : why;
	if( mode != g.mode || strcmp( lw, g.why ))
	{
		g.mode = mode;
		strncpy( g.why, lw, sizeof( g.why ) - 1 );
		g.why[sizeof( g.why ) - 1] = 0;
		ALERT( at_console, "TFBOT ghost-move slot=%d mode=%s why=%s nearest=%.1f\n", m_index, mode == 2 ? "still" : ( mode == 1 ? "run" : "walk" ), g.why, nearest > 1e8f ? -1.0f : nearest / kUnitsPerMeter );
	}
}

// every frame: true when this frame's command was sent here
bool CTfBot::GhostRebelMove( CBasePlayer *pl, float dt )
{
	GhostRebel &g = m_gr;
	g.stillNow = false;
	if( !g.on || !tf_ghost_server::IsGhost( pl ))
		return false;
	const float now = gpGlobals->time;
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	if( g.flee == 1 )
	{
		const tf_nav::Graph &gr = tf_nav_world::Graph();
		const Vector spot = gr.Valid( g.fleeNode ) ? tf_nav_world::ToVector( gr.At( g.fleeNode ).floor ) : feet;
		Vector d = spot - feet;
		const float flat = sqrtf( d.x * d.x + d.y * d.y );
		if( flat < 56.0f && fabsf( d.z ) < 72.0f )
		{
			g.flee = 2;
			g.arrivedAt = now;
			m_follower.Clear();
			ALERT( at_console, "TFBOT ghost-flee slot=%d arrived spot=%d\n", m_index, g.fleeNode );
		}
		else if( flat < g.bestSpotU - 24.0f )
		{
			g.bestSpotU = flat;
			g.bestSpotAt = now;
		}
		if( g.flee == 1 && flat >= 56.0f && now - g.bestSpotAt > 5.0f )
		{
			// no nearer to the spot for 5 s (a link it cannot pass): this spot is dropped and the next brain tick picks another one
			if( g.nRejected < 8 )
				g.rejected[g.nRejected++] = g.fleeNode;
			ALERT( at_console, "TFBOT ghost-flee slot=%d spot=%d unreachable best=%.0f\n", m_index, g.fleeNode, g.bestSpotU );
			g.flee = 0;
			g.fleeNode = -1;
			g.noSpotUntil = 0.0f;
			g.repickUntil = now + 8.0f;		// the reason to flee is still there: the next tick picks another spot without asking again
			m_follower.Clear();
			m_goalNode = -1;
			return false;
		}
		if( g.flee == 1 )
		{
			m_walkKind = tf_bot_reroute::WalkKind::Flee;
			const bool done = WalkTo( pl, spot, dt, false );
			if( now >= g.fleeLogAt )
			{
				g.fleeLogAt = now + 1.0f;
				ALERT( at_aiconsole, "TFBOT ghost-flee-walk slot=%d spot-dist=%.0f done=%d follower=%d speed=%.1f cap=%d\n", m_index, flat, done ? 1 : 0, m_follower.Active() ? 1 : 0, pl->pev->velocity.Length2D(), ( m_moveCap > 0.0f && !m_capFree ) ? 1 : 0);
			}
			if( !done )
				return true;
			g.flee = 2;		// no way on: it hides where it stands
			g.arrivedAt = now;
			m_follower.Clear();
		}
	}
	if( g.flee == 2 )
	{
		m_triggerDown = false;
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		g.stillNow = true;
		return true;
	}
	// P15cu.6b (D7): the sneak to a led hostage and the knife at it
	if( g.sneak && g.hostEnt > 0 && GhostHostageMove( pl, dt ))
		return true;
	// P15cu.6: an ambusher or the plant cover walks to its spot and holds it crouched, when nothing is in play
	if( g.sneak && g.atkTarget <= 0 && g.spotKind != 0 && !m_throw.active && tf_bot_team::HostageAnswerZone( m_index ) < 0 )
	{
		const TaskId c0 = m_tasks.Current().id;
		if(( c0 == TaskId::Normal || c0 == TaskId::Pause || c0 == TaskId::MoveToPosition || c0 == TaskId::Camp || c0 == TaskId::HuntEnemy ) && GhostSpotMove( pl, dt ))
			return true;
	}
	const TaskId cur = m_tasks.Current().id;
	// a held target (the back-shield approach cannot see him) is walked to from any task that is not busy with something else
	const bool taskOk = cur == TaskId::FightEnemy || ( g.backHeld && cur != TaskId::Retreat && cur != TaskId::AnswerHit && cur != TaskId::ThrowGrenade && cur != TaskId::PlantBomb
		&& cur != TaskId::DefuseBomb && cur != TaskId::EscapeFromBomb && cur != TaskId::SeekCover );
	if( g.atkTarget <= 0 || !taskOk || m_throw.active )
		return false;
	CBasePlayer *tp = (CBasePlayer *)UTIL_PlayerByIndex( g.atkTarget );
	if( !SfAlive( tp ))
		return false;
	Vector tpos = tp->pev->origin;
	if( g.guessing && g.backHeld )
		if( const Entry *ke = m_mem.LastKnown( g.atkTarget ))
			tpos = Vector( ke->pos.x, ke->pos.y, ke->pos.z );		// P15cl.4: where it last knew him
	if( g.pushing && g.backHeld )
		tpos = g.pushPos;		// P15cl.6: where it (or a mate) last knew the push target
	if( g.sneakTarget == g.atkTarget && g.backHeld )
		if( const Entry *ke = m_mem.LastKnown( g.atkTarget ))
			tpos = Vector( ke->pos.x, ke->pos.y, ke->pos.z );		// P15cu.6: where it last knew the mission target
	if( g.step == GhostApproachStep::Flash )
	{
		// P15cj.1 (D8, D11): the flash goes first: it waits still, facing him (the throw task, when planned, takes over from the brain tick), then for the burst
		Look( pl, tpos, dt, 1.0f );
		m_triggerDown = false;
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		g.stillNow = true;
		return true;
	}
	if( g.sneak && g.flankRoute && !g.fightBack )
	{
		// P15cu.6 (D6.5): the follow-up of a flashbang goes in from the side or the back: it runs to the side point until its angle is 60 degrees off his facing, or 2.5 s
		if( FlankEntryOk( g.offBot ) || now >= g.flankUntil )
		{
			g.flankRoute = false;
			ALERT( at_console, "TFBOT ghost-flank-entry slot=%d target=%d angle=%.0f reached=%d\n", m_index, g.atkTarget, fabsf( g.offBot ), FlankEntryOk( g.offBot ) ? 1 : 0 );
		}
		else
		{
			// the entry goes in from a side (90 degrees off his facing), the side the bot is already on, so the run is a curve and not a straight line at his face
			float fp[3];
			CBasePlayer *ft = (CBasePlayer *)UTIL_PlayerByIndex( g.atkTarget );
			const float org[3] = { ft->pev->origin.x, ft->pev->origin.y, ft->pev->origin.z };
			SidePoint( org, ft->pev->v_angle.y, g.offBot > 0.0f ? AttackSide::Left : AttackSide::Right, kStandOffU, fp );
			const Vector fpv( fp[0], fp[1], fp[2] );
			TraceResult htr;
			UTIL_TraceHull( pl->pev->origin, Vector( fpv.x, fpv.y, pl->pev->origin.z ), ignore_monsters, human_hull, pl->edict(), &htr );
			if( htr.flFraction >= 1.0f )
			{
				// a clear way: it runs straight to the side point with its eyes on him
				Look( pl, ft->pev->origin, dt, 1.0f );
				m_triggerDown = false;
				float fwd = 0.0f, sd = 0.0f;
				const Vector dd = fpv - feet;
				MoveFromDirection( m_viewYaw, atan2f( dd.y, dd.x ) * kRad2Deg, pl->pev->maxspeed > 1.0f ? pl->pev->maxspeed : tf_speed::kBaseMaxSpeed, fwd, sd );
				Send( pl, fwd, sd, 0.0f, 0, dt );
				return true;
			}
			WalkTo( pl, fpv, dt, false, true );
			return true;
		}
	}
	if( g.atkSafe && ( g.guessing || g.pushing || g.sneakTarget == g.atkTarget ) && g.backHeld )
	{
		WalkTo( pl, tpos, dt, false, true );		// P15cl.4: a guessed-blind player it does not see now: it runs to where he is (the knife fight takes over when it sees him)
		return true;
	}
	if( g.atkSafe )
		return false;		// the knife fight (MeleeFightStep) at the run
	if( g.sneakApproach || g.arcRun )
		return GhostSneakMove( pl, tpos, dt );		// P15cu.6 (D6.2 - D6.4): wait, or walk to the side point at the sneaking pace
	if( g.atkDist > kChargeM * kUnitsPerMeter )
	{
		// D10.6: too far to charge: it stalks toward his back along the graph, walking
		UTIL_MakeVectors( tp->pev->v_angle );
		Vector f = gpGlobals->v_forward;
		f.z = 0.0f;
		const Vector back = tpos - f.Normalize() * kStalkBackU;
		g.stalking = true;
		WalkTo( pl, back, dt, false, true );
		return true;
	}
	// D10.6: close, and he is aware and facing it (or another Special Force player sees it): it waits still or circles to his flank for 2 s, then the test runs again
	Look( pl, tpos, dt, 1.0f );
	m_triggerDown = false;
	if( now < g.circleUntil )
	{
		Vector r = feet - tpos;
		r.z = 0.0f;
		const Vector tang = Vector( -r.y, r.x, 0.0f ) * (float)g.circleDir;
		float fwd = 0.0f, side = 0.0f;
		MoveFromDirection( m_viewYaw, atan2f( tang.y, tang.x ) * kRad2Deg, tf_speed::kMinMaxSpeed, fwd, side );
		Send( pl, fwd, side, 0.0f, 0, dt );
		return true;
	}
	if( now >= g.circleWaitUntil )
	{
		UTIL_MakeVectors( tp->pev->v_angle );
		Vector f = gpGlobals->v_forward, r = feet - tpos;
		const float cross = f.x * r.y - f.y * r.x;
		g.circleDir = cross >= 0.0f ? 1 : -1;
		g.circleUntil = now + kCircleSeconds;
		g.circleWaitUntil = now + kCircleSeconds + 1.0f;
		ALERT( at_console, "TFBOT ghost-circle slot=%d target=%d dir=%d dist=%.1f\n", m_index, g.atkTarget, g.circleDir, g.atkDist / kUnitsPerMeter );
	}
	Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
	g.stillNow = true;
	return true;
}

// P15cu.6: the wait, the walk to the side point, the stand at it (the approach of D6.2 - D6.4)
bool CTfBot::GhostSneakMove( CBasePlayer *pl, const Vector &tpos, float dt )
{
	GhostRebel &g = m_gr;
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	if( g.waiting || ( g.sidePt - feet ).Length2D() < 40.0f )
	{
		Look( pl, tpos, dt, 1.0f );
		m_triggerDown = false;
		Send( pl, 0.0f, 0.0f, 0.0f, tf_bot::kBtnDuck, dt );
		g.stillNow = true;
		return true;
	}
	// the last 6 m with a clear way: it keeps its eyes on him and strafes round to the point (the walk of a path looks along the path, and the target would leave its view and its memory)
	const float flat = ( g.sidePt - feet ).Length2D();
	if( flat < 6.0f * kUnitsPerMeter && fabsf( g.sidePt.z - feet.z ) < 40.0f )
	{
		// near him it goes round on a circle (a straight line to the point behind him runs into his body): a step of at most 35 degrees along it, never closer than the stand-off
		Vector goal = g.sidePt;
		const Vector rel( feet.x - tpos.x, feet.y - tpos.y, 0.0f );
		const float rl = rel.Length();
		if( rl > 1.0f && rl < 5.0f * kUnitsPerMeter )
		{
			const float curAng = atan2f( rel.y, rel.x ) * kRad2Deg, goalAng = atan2f( g.sidePt.y - tpos.y, g.sidePt.x - tpos.x ) * kRad2Deg;
			const float da = WrapDeg( goalAng - curAng );
			if( fabsf( da ) > 25.0f )
			{
				const float a = ( curAng + ( da > 0.0f ? 35.0f : -35.0f )) / kRad2Deg, rr = fmaxf( rl, kStandOffU );
				goal = Vector( tpos.x + cosf( a ) * rr, tpos.y + sinf( a ) * rr, g.sidePt.z );
			}
		}
		TraceResult tr;
		UTIL_TraceHull( pl->pev->origin, Vector( goal.x, goal.y, pl->pev->origin.z ), ignore_monsters, human_hull, pl->edict(), &tr );
		if( tr.flFraction >= 1.0f )
		{
			Look( pl, tpos, dt, 1.0f );
			m_triggerDown = false;
			float fwd = 0.0f, sd = 0.0f;
			const Vector d = goal - feet;
			MoveFromDirection( m_viewYaw, atan2f( d.y, d.x ) * kRad2Deg, pl->pev->maxspeed > 1.0f ? pl->pev->maxspeed : tf_speed::kBaseMaxSpeed, fwd, sd );
			Send( pl, fwd, sd, 0.0f, g.paceCrouch ? tf_bot::kBtnDuck : 0, dt );
			return true;
		}
	}
	if( g.paceCrouch )
		m_extraButtons |= tf_bot::kBtnDuck;
	WalkTo( pl, g.sidePt, dt, false, true );
	return true;
}


// ---- P15cv.5 (H127, D7): the hostage a ghost hunter strikes ----
// The 10 Hz pick: a ghost hunter (the Rebel split, tf_bot_team) strikes the nearest living hostage it sees now by its own sight pass (tf_bot_hostage_intel, a clear line within kHostageHuntSeeM, kept
// kHostageHuntKeepS after) in any state; a hostage it only knows (start place, a sound) is walked to by the hunter step (HostageHunterStep) until it is seen. Returns its entity index, 0 none.
int CTfBot::GhostHostagePick( CBasePlayer *pl, float now, int sneakEnt, int sneakWatchers )
{
	(void)sneakEnt;
	(void)sneakWatchers;
	GhostRebel &g = m_gr;
	const int hadEnt = g.hostEnt;
	auto drop = [&]( const char *why ) -> int
	{
		if( hadEnt > 0 && now >= g.hostLogAt )
		{
			g.hostLogAt = now + 0.5f;
			ALERT( at_console, "TFBOT ghost-hostage slot=%d hostage=%d dropped why=%s\n", m_index, hadEnt, why );
		}
		return g.hostEnt = 0;
	};
	if( now < g.hostPauseUntil )
		return drop( "pause" );
	if( !tf_bot_team::HostageHunter( m_index ))
		return drop( "holder" );
	CBaseEntity *hs[tf_hostage_server::kMaxRecords];
	const int nh = tf_hostage_server::HostageEntitiesFrame( hs, tf_hostage_server::kMaxRecords );
	const Vector eye = pl->EyePosition();
	CBaseEntity *best = nullptr;
	float bestD = 1e30f;
	bool bestSeen = false;
	for( int i = 0; i < nh; i++ )
	{
		const tf_hostage_control::Control c = tf_hostage_server::ControlOf( hs[i] );
		if( c == tf_hostage_control::Control::Rescued || c == tf_hostage_control::Control::Dead )
			continue;
		const Vector c0 = ( hs[i]->pev->absmin + hs[i]->pev->absmax ) * 0.5f;
		const float d = ( c0 - eye ).Length();
		const bool seen = d <= kHostageHuntSeeM * kUnitsPerMeter && tf_bot_hostage_intel::SeenNow( m_index, hs[i]->entindex(), now, 1.0f );
		const bool kept = hs[i]->entindex() == g.hostEnt && now - g.hostSeenAt <= kHostageHuntKeepS;
		if( !seen && !kept )
			continue;
		if( d < bestD )
		{
			bestD = d;
			best = hs[i];
			bestSeen = seen;
		}
	}
	if( !best )
		return drop( "not-seen" );
	const int hent = best->entindex();
	const Vector bc = ( best->pev->absmin + best->pev->absmax ) * 0.5f;
	const bool hunting = g.hostEnt == hent;
	if( bestSeen )
	{
		g.hostSeenAt = now;
		g.hostPos = bc;
	}
	g.hostYaw = best->pev->angles.y;
	g.hostZoneU = 1e9f;
	g.hostLast = false;
	const float org[3] = { g.hostPos.x, g.hostPos.y, g.hostPos.z };
	float bp[3];
	SidePoint( org, g.hostYaw, AttackSide::Back, kStandOffU, bp );
	g.hostBackPt = Vector( bp[0], bp[1], bp[2] - 36.0f );
	if( !hunting )
	{
		g.hostSince = now;
		g.hostHunts++;
		g.hostWaitSince = -100.0f;
		ALERT( at_console, "TFBOT ghost-target slot=%d target=%d why=hostage-hunt hostage=1 control=%d dist=%.1f\n", m_index, hent, (int)tf_hostage_server::ControlOf( best ), bestD / kUnitsPerMeter );
	}
	else if( now - g.hostSince > kHostageHuntGiveUpS )
	{
		g.hostPauseUntil = now + kHostageHuntPauseS;
		ALERT( at_console, "TFBOT ghost-hostage slot=%d hostage=%d gave-up=1\n", m_index, hent );
		return g.hostEnt = 0;
	}
	return g.hostEnt = hent;
}

// ---- P15cx.4 (H157): the hostage a ghost goes for first ----
// The 10 Hz pick: the nearest living hostage (any state but Rescued or Dead) within 10 m straight line of the ghost's eye (12 m once it is the target), with a clear line (never through a wall;
// no view cone) and a walking route of at most 15 m (one search per ghost per 0.5 s) is the ghost's first target. Every ghost may; nothing but a throw in progress holds it (the caller).
// Counts a near-event when a hostage first becomes near to this ghost. Returns its entity index, 0 none.
int CTfBot::GhostNearHostagePick( CBasePlayer *pl, float now, int watchers )
{
	GhostRebel &g = m_gr;
	const int hadEnt = g.hostEnt;
	CBaseEntity *hs[tf_hostage_server::kMaxRecords];
	const int nh = tf_hostage_server::HostageEntitiesFrame( hs, tf_hostage_server::kMaxRecords );
	const Vector eye = pl->EyePosition();
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	struct Cand { CBaseEntity *e; float d; Vector c; };
	Cand cands[tf_hostage_server::kMaxRecords];
	int nc = 0;
	float hadD = -1.0f, hadFrac = -1.0f;
	for( int i = 0; i < nh; i++ )
	{
		const tf_hostage_control::Control c = tf_hostage_server::ControlOf( hs[i] );
		if( c == tf_hostage_control::Control::Rescued || c == tf_hostage_control::Control::Dead )
			continue;
		const Vector c0 = ( hs[i]->pev->absmin + hs[i]->pev->absmax ) * 0.5f;
		const float d = ( c0 - eye ).Length();
		const float lim = ( hs[i]->entindex() == hadEnt ? kNearHostageKeepM : kNearHostageM ) * kUnitsPerMeter;
		if( hs[i]->entindex() == hadEnt )
			hadD = d;
		if( d > lim )
			continue;
		TraceResult tr;
		UTIL_TraceLine( eye, c0, ignore_monsters, ignore_glass, pl->edict(), &tr );
		if( hs[i]->entindex() == hadEnt )
			hadFrac = tr.flFraction;
		if( tr.flFraction < 0.99f )
			continue;		// a wall between: never a target, never known through it
		cands[nc++] = { hs[i], d, c0 };
	}
	std::sort( cands, cands + nc, []( const Cand &a, const Cand &b ) { return a.d < b.d; } );
	CBaseEntity *best = nullptr;
	float bestD = 0.0f;
	int newNear[8], nNew = 0, nearList[8], nNearList = 0;
	for( int i = 0; i < nc; i++ )
	{
		const int ent = cands[i].e->entindex();
		float routeU = -1.0f;
		bool known = true;
		bool inSet = ent == hadEnt;
		for( int q = 0; q < g.nearCount; q++ )
			inSet = inSet || g.nearEnt[q] == ent;
		if( inSet )
			routeU = 0.0f;		// kept: the route was checked when it became near
		else if( g.routeEnt == ent && now - g.routeAt < 0.5f )
			routeU = g.routeU;
		else if( now >= g.routeBudgetAt )
		{
			g.routeBudgetAt = now + 0.5f;
			const int from = tf_nav_world::NearestReachableNode( feet, tf_bot_nav::kMask, m_edict );
			const Vector hf( cands[i].c.x, cands[i].c.y, cands[i].e->pev->absmin.z );
			const int to = tf_bot_nav::NodeNearPoint( hf, 300.0f, m_edict );
			if( from < 0 || to < 0 || from == to )
				routeU = cands[i].d;		// no graph under one of them: the straight line is the walk
			else
			{
				tf_nav::Path *path = new tf_nav::Path();
				const tf_nav::SearchResult r = tf_nav_world::FindPath( from, to, tf_bot_nav::kMask, &m_blacklist, now, *path, nullptr, (int)pl->m_tfTeam, false );
				if( r == tf_nav::SearchResult::Found )
				{
					// the walk's real length (the search cost holds penalties): feet -> node floors -> the hostage
					const tf_nav::Graph &gr = tf_nav_world::Graph();
					Vector a = feet;
					routeU = 0.0f;
					for( int k = 0; k < path->count; k++ )
					{
						const Vector b = tf_nav_world::ToVector( gr.At( path->nodes[k] ).floor );
						routeU += ( b - a ).Length();
						a = b;
					}
					routeU += ( hf - a ).Length();
				}
				else if( r == tf_nav::SearchResult::NoPath )
					routeU = -1.0f;
				else
					known = false;		// Busy: asked again next tick
				delete path;
			}
			if( known )
			{
				g.routeEnt = ent;
				g.routeAt = now;
				g.routeU = routeU;
			}
		}
		else
			known = false;
		if( !known )
			continue;
		const NearHostageIn in = { cands[i].d, true, routeU, true };
		if( !HostageIsNear( in ) && !( inSet && cands[i].d <= kNearHostageKeepM * kUnitsPerMeter ))
		{
			if( now >= g.nearLogAt )
			{
				g.nearLogAt = now + 1.0f;
				ALERT( at_console, "TFBOT ghost-hostage slot=%d hostage=%d refused dist=%.1f route=%.1f\n", m_index, ent, cands[i].d / kUnitsPerMeter, routeU / kUnitsPerMeter );
			}
			continue;		// beyond 10 m, or the walk to it is over 15 m
		}
		bool had = false;
		for( int q = 0; q < g.nearCount; q++ )
			had = had || g.nearEnt[q] == ent;
		if( !had && nNew < 8 )
			newNear[nNew++] = ent;
		nearList[nNearList++] = ent;
		if( !best || ( ent == hadEnt && best->entindex() != hadEnt ))
		{
			best = cands[i].e;		// the nearest, but the hostage already being struck stays the target while it is near (no flip between the hostages of a led group)
			bestD = cands[i].d;
		}
	}
	// the set of hostages near this ghost now: the new ones are near-events
	int keep[8];
	unsigned char keepState[8];
	int nKeep = 0;
	for( int i = 0; i < nNearList && nKeep < 8; i++ )
	{
		const int ent = nearList[i];
		keep[nKeep] = ent;
		keepState[nKeep] = 0;
		for( int q = 0; q < g.nearCount; q++ )
			if( g.nearEnt[q] == ent )
				keepState[nKeep] = g.nearState[q];
		nKeep++;
	}
	if( nNew > 0 && g.nearCount == 0 )
	{
		tf_bot_team::GhostNote( 0 );		// a near episode starts: one near-event however many hostages come near together
		g.nearWent = g.nearHeld = false;
	}
	for( int q = 0; q < nNew; q++ )
	{
		for( int i = 0; i < nc; i++ )
			if( cands[i].e->entindex() == newNear[q] )
				ALERT( at_console, "TFBOT ghost-hostage slot=%d hostage=%d near=1 dist=%.1f watchers=%d sf-near=%d hit-recent=%d control=%s\n", m_index, newNear[q], cands[i].d / kUnitsPerMeter, watchers, g.nearestU <= 2.5f * kUnitsPerMeter ? 1 : 0, now - m_hitAt < kSfFresh ? 1 : 0, tf_hostage_control::ControlName( tf_hostage_server::ControlOf( cands[i].e )));
	}
	g.nearCount = nKeep;
	for( int q = 0; q < nKeep; q++ )
	{
		g.nearEnt[q] = keep[q];
		g.nearState[q] = keepState[q];
	}
	if( !best )
	{
		g.nearLogEnt = 0;
		if( hadEnt > 0 )
		{
			CBaseEntity *he = nullptr;
			for( int i = 0; i < nh; i++ )
				if( hs[i]->entindex() == hadEnt )
					he = hs[i];
			const tf_hostage_control::Control c = he ? tf_hostage_server::ControlOf( he ) : tf_hostage_control::Control::Dead;
			if( c == tf_hostage_control::Control::Dead )
				tf_bot_team::GhostNote( 3 );		// the hostage this ghost was going for died (by its knife or not)
		}
		if( hadEnt > 0 && now >= g.nearLogAt )
		{
			g.nearLogAt = now + 0.5f;
			CBaseEntity *he = nullptr;
			for( int i = 0; i < nh; i++ )
				if( hs[i]->entindex() == hadEnt )
					he = hs[i];
			const tf_hostage_control::Control c = he ? tf_hostage_server::ControlOf( he ) : tf_hostage_control::Control::Dead;
			ALERT( at_console, "TFBOT ghost-hostage slot=%d hostage=%d dropped why=%s dist=%.1f line=%.2f\n", m_index, hadEnt, c == tf_hostage_control::Control::Dead ? "dead" : ( c == tf_hostage_control::Control::Rescued ? "rescued" : ( hadD > kNearHostageKeepM * kUnitsPerMeter ? "far" : "no-line" )), hadD / kUnitsPerMeter, hadFrac );
		}
		return g.hostEnt = 0;
	}
	(void)bestD;
	const int hent = best->entindex();
	const Vector bc = ( best->pev->absmin + best->pev->absmax ) * 0.5f;
	g.hostSeenAt = now;
	g.hostPos = bc;
	g.hostYaw = best->pev->angles.y;
	g.hostZoneU = 1e9f;
	g.hostLast = false;
	const float org[3] = { g.hostPos.x, g.hostPos.y, g.hostPos.z };
	float bp[3];
	SidePoint( org, g.hostYaw, AttackSide::Back, kStandOffU, bp );
	g.hostBackPt = Vector( bp[0], bp[1], bp[2] - 36.0f );
	if( g.hostEnt != hent && g.nearLogEnt != hent )
	{
		g.nearLogEnt = hent;
		g.hostSince = now;
		g.hostHunts++;
		g.hostWaitSince = -100.0f;
		ALERT( at_console, "TFBOT ghost-target slot=%d target=%d why=hostage-near hostage=1 control=%d dist=%.1f\n", m_index, hent, (int)tf_hostage_server::ControlOf( best ), bestD / kUnitsPerMeter );
	}
	return hent;
}

// every frame while a hostage is hunted: wait while a group watches the way, walk to the hostage's back (the pace is the step's), then swing the knife at it, only while Special Force leads it
bool CTfBot::GhostHostageMove( CBasePlayer *pl, float dt )
{
	GhostRebel &g = m_gr;
	const float now = gpGlobals->time;
	if( g.hostEnt <= 0 )
		return false;
	CBaseEntity *h = nullptr;
	CBaseEntity *hs[tf_hostage_server::kMaxRecords];
	const int nh = tf_hostage_server::HostageEntitiesFrame( hs, tf_hostage_server::kMaxRecords );
	float pfeet[1][3], pheight[1];
	const int np = 0;		// P15cv.5 (H127): no hostage is spared by a Rebel's knife
	for( int i = 0; i < nh; i++ )
		if( hs[i]->entindex() == g.hostEnt )
			h = hs[i];
	if( !h || tf_hostage_server::ControlOf( h ) == tf_hostage_control::Control::Rescued || tf_hostage_server::ControlOf( h ) == tf_hostage_control::Control::Dead || m_throw.active )
	{
		if( tf_bot_team::HostageGhostMatch() && h && tf_hostage_server::ControlOf( h ) == tf_hostage_control::Control::Dead )
			tf_bot_team::GhostNote( 3 );		// P15cx.4: the hostage this ghost went for died
		ALERT( at_console, "TFBOT ghost-hostage slot=%d hostage=%d dropped why=%s\n", m_index, g.hostEnt, !h ? "gone" : ( m_throw.active ? "throwing" : "not-a-hostage" ));
		g.hostEnt = 0;		// the hostage died, was rescued, or is no longer led by Special Force: nothing is struck
		return false;
	}
	CBasePlayerItem *act = pl->m_pActiveItem;
	const tf_melee::Def *def = act ? tf_melee::DefFor( act->iWeaponID()) : nullptr;
	if( !def )
	{
		if( now >= g.hostSwingAt )
		{
			g.hostSwingAt = now + 1.0f;
			pl->SelectItem( "weapon_knife" );
		}
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return true;
	}
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	const Vector eye = pl->EyePosition();
	const Vector hc = ( h->pev->absmin + h->pev->absmax ) * 0.5f;
	const float distU = ( hc - pl->pev->origin).Length();
	if( g.hostWaiting )
	{
		Look( pl, g.hostPos, dt, 1.0f );
		m_triggerDown = false;
		Send( pl, 0.0f, 0.0f, 0.0f, tf_bot::kBtnDuck, dt );
		g.stillNow = true;
		return true;
	}
	const float flatBack = ( g.hostBackPt - feet ).Length2D();
	if( distU > 2.0f * kUnitsPerMeter && flatBack > 40.0f )
	{
		if( g.paceCrouch )
			m_extraButtons |= tf_bot::kBtnDuck;
		WalkTo( pl, g.hostBackPt, dt, false, true );
		return true;
	}
	// within 2 m: straight at it with the knife (the same reach rule as the knife fight)
	Look( pl, hc, dt, 1.0f );
	Vector axis = hc - eye;
	const float dist = axis.Length();
	if( dist > 1.0f )
		axis = axis * ( 1.0f / dist );
	const float yr = m_viewYaw / kRad2Deg, pr = m_viewPitch / kRad2Deg;
	const Vector view( cosf( pr ) * cosf( yr ), cosf( pr ) * sinf( yr ), -sinf( pr ));
	const float maxAng = fmaxf( 4.0f, atanf( 20.0f / fmaxf( dist, 50.0f )) * kRad2Deg * 1.5f );
	MeleeFireInput in = {};
	in.canAim = true;
	in.inCone = acosf( bound( -1.0f, DotProduct( view, axis ), 1.0f )) * kRad2Deg <= maxAng;
	in.frozen = tf_mode::RoundFrozen();
	in.reachDist = tf_npc_melee::ReachDistance( tf_nav::MakeVec3( eye.x, eye.y, eye.z ), tf_nav::MakeVec3( h->pev->absmin.x, h->pev->absmin.y, h->pev->absmin.z ), tf_nav::MakeVec3( h->pev->absmax.x, h->pev->absmax.y, h->pev->absmax.z ));
	in.reach = def->slashReach;
	const float a[3] = { eye.x, eye.y, eye.z }, b[3] = { hc.x, hc.y, hc.z };
	in.friendInLine = tf_bot::HostageInLineOfFire( a, b, pfeet, pheight, np, nullptr, 0.0f );		// np = 0: nothing is spared (H127)
	const MeleeFireOutput out = DecideMeleeFire( in );
	const unsigned short mb = MeleeButtons( pl, h, in, out, now );		// P15cz.8 (G20): the slash, or a stab when it kills the hostage
	m_triggerDown = mb != 0;
	float fwd = 0.0f;
	if( !in.friendInLine && ( out.approach || ( out.attack && in.reachDist > def->slashReach * 0.8f )))
		fwd = pl->pev->maxspeed > 1.0f ? pl->pev->maxspeed : tf_speed::kBaseMaxSpeed;
	if( mb != 0 )
		g.hostHits++;
	if( mb != 0 && now >= g.hostLogAt )
	{
		g.hostLogAt = now + 0.5f;
		tf_bot_team::GhostNote( 2 );
		const float rear = tf_ghost_rules::RearOffDeg( g.hostYaw, h->pev->origin.x, h->pev->origin.y, feet.x, feet.y );
		ALERT( at_console, "TFBOT ghost-hostage slot=%d hostage=%d action=swing dist=%.1f rear=%.0f behind=%d control=%d\n", m_index, g.hostEnt, dist / kUnitsPerMeter, rear, tf_ghost_rules::FromBehind( rear ) ? 1 : 0, (int)tf_hostage_server::ControlOf( h ));
	}
	fwd = tf_bot_melee::StabSpacing( m_stab.running, in.reachDist, def->stabReach, pl->pev->maxspeed > 1.0f ? pl->pev->maxspeed : tf_speed::kBaseMaxSpeed, fwd );		// P15cz.8
	Send( pl, fwd, 0.0f, 0.0f, ButtonsFor( 0, true, ( mb & tf_bot::kBtnAttack ) != 0, ( mb & tf_bot::kBtnAttack2 ) != 0, false, false ), dt );
	return true;
}

// ---- tf_ghost_bot ----
namespace tf_ghost_bot
{
// P15cl.4 (D1): a flashbang burst of a Ghost match, stored in a ring of kBurstRing for the ghost bots
void OnFlashBurst( const Vector &center, int thrower, float radiusU, float effectTime )
{
	static int nextId = 0;
	FlashBurst &b = g_bursts[g_burstCount % kBurstRing];
	g_burstCount++;
	b.id = ++nextId;
	b.time = gpGlobals->time;
	b.centre = center;
	b.radiusU = radiusU;
	b.effectTime = effectTime;
	b.thrower = thrower;
	ALERT( at_console, "TFBOT ghost-burst id=%d thrower=%d radius=%.1f\n", b.id, thrower, radiusU / kUnitsPerMeter );
}

int GroupOf( int entindex )
{
	return entindex > 0 && entindex < 33 && g_groupInit ? g_groupOf[entindex] : -1;
}

int GroupMembers( int group, int *out, int maxOut )
{
	int n = 0;
	if( group < 0 || !g_groupInit )
		return 0;
	for( int i = 1; i < 33 && n < maxOut; i++ )
		if( g_groupOf[i] == group )
			out[n++] = i;
	return n;
}

int GroupSize( int group )
{
	int out[32];
	return GroupMembers( group, out, 32 );
}

bool GroupKnows( int group, int sf, float now, Vector &pos )
{
	int out[32];
	const int n = GroupMembers( group, out, 32 );
	float newest = -1e9f;
	bool found = false;
	for( int i = 0; i < n; i++ )
	{
		CTfBot *b = tf_bot_manager::Find( out[i] );
		float t;
		Vector p;
		if( b && b->GhostKnownSf( sf, t, p ) && now - t <= kGroupMemoryS && t > newest )
		{
			newest = t;
			pos = p;
			found = true;
		}
	}
	return found;
}

bool GroupFlashBusy( int group, float now, int exceptEnt )
{
	int out[32];
	const int n = GroupMembers( group, out, 32 );
	for( int i = 0; i < n; i++ )
		if( out[i] != exceptEnt && g_flashUntil[out[i]] > now )
			return true;
	return false;
}

// P15cl.6: the orders go to the other ghost bots of the issuer's group (humans are counted in the group but never commanded)
void OrderGroupFlee( int issuerEnt, float now, const Vector *from, int n )
{
	int out[32];
	const int cnt = GroupMembers( GroupOf( issuerEnt ), out, 32 );
	int sent = 0;
	for( int i = 0; i < cnt; i++ )
	{
		CTfBot *b = out[i] != issuerEnt ? tf_bot_manager::Find( out[i] ) : nullptr;
		if( !b )
			continue;
		b->GhostGroupOrder( 1, issuerEnt, now, from, n, 0, 0, 0 );
		sent++;
	}
	ALERT( at_console, "TFBOT ghost-order kind=flee from=%d group=%d members=%d sent=%d positions=%d\n", issuerEnt, GroupOf( issuerEnt ), cnt, sent, n );
}

void OrderGroupAttack( int issuerEnt, float now, int target, int teammates, int enemies )
{
	int out[32];
	const int cnt = GroupMembers( GroupOf( issuerEnt ), out, 32 );
	int sent = 0;
	for( int i = 0; i < cnt; i++ )
	{
		CTfBot *b = out[i] != issuerEnt ? tf_bot_manager::Find( out[i] ) : nullptr;
		if( !b )
			continue;
		b->GhostGroupOrder( 2, issuerEnt, now, nullptr, 0, target, teammates, enemies );
		sent++;
	}
	ALERT( at_console, "TFBOT ghost-order kind=push from=%d group=%d members=%d sent=%d target=%d teammates=%d enemies=%d\n", issuerEnt, GroupOf( issuerEnt ), cnt, sent, target, teammates, enemies );
}

void NoteGroupFlash( int entindex, float until )
{
	if( entindex > 0 && entindex < 33 )
		g_flashUntil[entindex] = until;
}

namespace
{
// rebuilds the groups of the living ghosts (bots and humans); a log line for every group that appears or changes
void RebuildGroups( float now )
{
	static char prev[1024] = "";
	GhostGroupPos pos[32];
	int ent[32], grp[32], n = 0;
	for( int i = 1; i <= gpGlobals->maxClients && n < 32; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && p->IsAlive() && tf_ghost_server::IsGhost( p ))
		{
			ent[n] = i;
			pos[n] = { p->pev->origin.x, p->pev->origin.y, p->pev->origin.z };
			n++;
		}
	}
	for( int i = 0; i < 33; i++ )
		g_groupOf[i] = -1;
	const int raw = GhostGroups( pos, n, kGhostGroupLinkM * kUnitsPerMeter, kGhostGroupDzU, grp );
	int remap[32], used = 0;
	for( int r = 0; r < raw && r < 32; r++ )
	{
		int c = 0;
		for( int k = 0; k < n; k++ )
			c += grp[k] == r ? 1 : 0;
		remap[r] = c >= 2 ? used++ : -1;
	}
	char now_s[1024] = "";
	for( int u = 0; u < used; u++ )
	{
		char line[256];
		int len = snprintf( line, sizeof( line ), "TFGHOST group id=%d members=", u );
		bool first = true;
		for( int k = 0; k < n; k++ )
			if( grp[k] >= 0 && remap[grp[k]] == u )
			{
				g_groupOf[ent[k]] = u;
				len += snprintf( line + len, sizeof( line ) - len, first ? "%d" : ",%d", ent[k] );
				first = false;
			}
		strncat( now_s, line, sizeof( now_s ) - strlen( now_s ) - 2 );
		strncat( now_s, "\n", sizeof( now_s ) - strlen( now_s ) - 1 );
	}
	g_groupCount = used;
	g_groupInit = true;
	if( strcmp( now_s, prev ))
	{
		strncpy( prev, now_s, sizeof( prev ) - 1 );
		prev[sizeof( prev ) - 1] = 0;
		if( used == 0 )
			ALERT( at_console, "TFGHOST group none\n" );
		else
			ALERT( at_console, "%s", now_s );
	}
	( void )now;
}
}

void RefreshGroups( void )
{
	if( !tf_ghost_server::MatchOn())
		return;
	g_groupAt = gpGlobals->time;
	RebuildGroups( gpGlobals->time );
}

void Frame( void )
{
	if( !tf_ghost_server::MatchOn())
		return;
	const float now = gpGlobals->time;
	if( now - g_groupAt >= kGroupEvery || now < g_groupAt )
	{
		g_groupAt = now;
		RebuildGroups( now );
	}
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

namespace
{
// the human Special Force players who have a moving ghost in view within kHumanSeeGhostM and a clear line (a still ghost is not sent to them at all, P15cf.7)
int HumansWatching( CBasePlayer *gh )
{
	if( !gh || tf_ghost_server::IsStill( gh ))
		return 0;
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !SfAlive( p ) || FBitSet( p->pev->flags, FL_FAKECLIENT ) || ( p->pev->origin - gh->pev->origin ).Length() > kHumanSeeGhostM * kUnitsPerMeter )
			continue;
		bool clear;
		const float off = ViewOffDeg( p, gh->pev->origin, clear );
		if( InSfView( off, clear ))
			n++;
	}
	return n;
}

int BotsNoticing( int ghostIndex )
{
	int n = 0;
	const float now = gpGlobals->time;
	for( int bi = 1; bi <= gpGlobals->maxClients; bi++ )
	{
		CTfBot *b = tf_bot_manager::Find( bi );
		CBasePlayer *pl = b ? (CBasePlayer *)UTIL_PlayerByIndex( bi ) : nullptr;
		if( SfAlive( pl ) && b->GhostNoticed( ghostIndex, now ))
			n++;
	}
	return n;
}
}

int SfSeenBy( int ghostIndex, float now )
{
	( void )now;
	CBasePlayer *gh = ghostIndex > 0 ? (CBasePlayer *)UTIL_PlayerByIndex( ghostIndex ) : nullptr;
	if( !tf_ghost_server::MatchOn() || !gh || !gh->IsPlayer())
		return 0;
	return BotsNoticing( ghostIndex ) + HumansWatching( gh );
}

int SfAware( int ghostIndex, float now )
{
	( void )now;
	CBasePlayer *gh = ghostIndex > 0 ? (CBasePlayer *)UTIL_PlayerByIndex( ghostIndex ) : nullptr;
	if( !tf_ghost_server::MatchOn() || !gh || !gh->IsPlayer())
		return 0;
	return SfAwareOf( ghostIndex ) + HumansWatching( gh );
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
