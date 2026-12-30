/*
tf_bot_tactics_run.cpp - Tactical Force P15cf.4: bots fight by the weapon they hold (CTfBot members)
The fire-mode switch of a rifle (the weapon's own T switch, IN_ALT1, with the weapon's own rules: refused while an animation runs), the close-in of shotgun and
submachine-gun bots (cover to cover over the waypoint graph, a rush over the last metres, no freeze when nothing covers the way), and the tactics log.
The pure rules (bands, kinds, wanted mode, zoom, approach) are in game_shared/bot/tf_bot_weapon_tactics.h.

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
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_trigger_mode.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot_weapon_tactics.h"
#include "nav/tf_nav_world.h"
#include "tf_eye_height.h"
#include "bot/tf_bot_steer.h"
#include <math.h>
#include <string.h>

using namespace tf_bot;

#ifdef TF_DEV_TESTS
extern cvar_t tf_dev_bot_tactics_log_cvar;	// 1 = one line per second per fighting bot (tf_bot_manager.cpp)
#endif

namespace
{
CBaseWeaponContext *ActiveContext( CBasePlayer *pl )
{
	CBasePlayerWeapon *w = pl->m_pActiveItem ? (CBasePlayerWeapon *)pl->m_pActiveItem->GetWeaponPtr() : nullptr;
	return w ? w->m_pWeaponContext.get() : nullptr;
}
int ClassOf( CBasePlayerItem *it )
{
	const tf_weapon_registry::WeaponEntry *we = it ? tf_weapon_registry::FindById( it->iWeaponID()) : nullptr;
	return we ? (int)we->weaponClass : -1;
}
const char *ModeLog( int m )
{
	return m == tf_trigger::kSemi ? "semi" : m == tf_trigger::kFullAuto ? "auto" : m == tf_trigger::kBurst ? "burst" : "none";
}
}

// D4.4 / P15ct.1 (R1): the wanted mode differs from the weapon's: the bot never holds the trigger for it (it fires in the mode the weapon has). The switch (Semi -> Full-Auto -> Burst,
// a mode may be two presses away) runs between contacts only: no enemy in sight and none Seen for kModeSwitchQuietS; a target in sight abandons it. tf_bot::StepModeSwitch is the pure rule.
bool CTfBot::WantTriggerMode( CBasePlayer *pl, int mode, float now, bool targetInSight )
{
	CBaseWeaponContext *ctx = ActiveContext( pl );
	const int wid = pl->m_pActiveItem ? pl->m_pActiveItem->iWeaponID() : 0;
	if( !ctx || mode == 0 )
	{
		m_modeSw.active = false;
		return true;
	}
	const int cur = (int)ctx->GetTriggerMode();
	m_tac.curMode = cur;
	m_tac.wantMode = mode;
	const bool old = TF_BotFireOld();		// the before of the evidence: a switch starts at once, whatever the target does, and holds the trigger while it runs
	ModeSwitchIn in;
	in.weaponId = wid;
	in.current = cur;
	in.wanted = mode;
	in.supportedMask = ctx->TriggerModeDef().supported;
	in.block = tf_trigger::IdleBlock( ctx->GetIdleIn());
	in.now = now;
	in.targetInSight = old ? false : targetInSight;
	in.sinceSeen = old ? 100.0f : ( targetInSight ? 0.0f : now - m_lastEnemySeenAt );
	const ModeSwitchOut out = StepModeSwitch( m_modeSw, in );
	if( out.press )
	{
		m_extraButtons |= IN_ALT1;
		m_tac.presses++;
	}
	switch( out.event )
	{
	case ModeEvent::Ok:
		m_tac.switches++;
		ALERT( at_console, "TFBOT firemode slot=%d from=%s to=%s presses=%d result=ok\n", m_index, ModeLog( m_modeSw.from ), ModeLog( mode ), m_modeSw.presses );
		break;
	case ModeEvent::GaveUp:
		m_tac.gaveUp++;
		ALERT( at_console, "TFBOT firemode slot=%d from=%s to=%s presses=%d result=gave-up\n", m_index, ModeLog( m_modeSw.from ), ModeLog( mode ), m_modeSw.presses );
		break;
	case ModeEvent::Abandoned:
		ALERT( at_console, "TFBOT firemode slot=%d from=%s to=%s presses=%d result=abandoned why=target\n", m_index, ModeLog( m_modeSw.from ), ModeLog( mode ), m_modeSw.presses );
		break;
	default:
		break;
	}
	return old ? !m_modeSw.active : !out.holdFire;
}

// P15ct.1 (R1): between contacts (no enemy Seen this think) a rifle or marksman rifle in hand is put in the mode its last contact's band wants (Medium before the first one), so the
// next contact starts in the right mode. A zombie-match human uses the grouped / alone rule as in the fight. Nothing else in hand does anything.
void CTfBot::ModeUpkeep( CBasePlayer *pl, float now )
{
	CBasePlayerItem *act = pl->m_pActiveItem;
	CBaseWeaponContext *ctx = ActiveContext( pl );
	if( !act || !ctx || !ctx->AsGun())
	{
		m_modeSw.active = false;
		return;
	}
	const WeaponKind kind = KindOf( ClassOf( act ));
	const bool zombieKind = ZombieHuman() && ( kind == WeaponKind::Rifle || kind == WeaponKind::Smg );
	if( kind != WeaponKind::Rifle && kind != WeaponKind::Marksman && !zombieKind )
	{
		m_modeSw.active = false;
		return;
	}
	const int mask = ctx->TriggerModeDef().supported;
	const ModeWant want = zombieKind ? ZombieModeWant( kind, m_zGrouped, mask, m_shortRoll ) : WantedMode( kind, m_band == Band::None ? Band::Medium : m_band, mask, m_shortRoll );
	WantTriggerMode( pl, want.mode, now, false );
}

// the next waypoint within kCoverHopU whose floor + 36 u the enemy's eye cannot see and that is at least kCoverHopGainU nearer him than the bot is; the nearest such node first
int CTfBot::PickCoverHop( CBasePlayer *pl, const Vector &enemyEye, float distToEnemy )
{
	if( !tf_bot_nav::Available())
		return -1;
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	int cand[64];
	const int n = tf_nav_world::Graph().NearestCandidates( tf_nav_world::FromVector( feet ), tf_bot_nav::kMask, kCoverHopU, cand, 64 );
	int traces = 0;
	for( int i = 0; i < n && traces < 48; i++ )
	{
		const Vector at = tf_nav_world::ToVector( tf_nav_world::Graph().At( cand[i] ).floor );
		Vector d = at - feet;
		d.z = 0.0f;
		if( d.Length() < 64.0f || cand[i] == m_hopNode )
			continue;		// where the bot stands now
		bool bad = false;
		for( int b = 0; b < m_nHopBad; b++ )
			bad = bad || m_hopBad[b] == cand[i];
		if( bad )
			continue;		// a node the bot found no way to this fight
		const Vector chest = at + Vector( 0, 0, 36.0f );
		if( distToEnemy - ( chest - enemyEye ).Length() < kCoverHopGainU )
			continue;
		traces++;
		TraceResult tr;
		UTIL_TraceLine( enemyEye, chest, ignore_monsters, nullptr, &tr );
		if( tr.flFraction < 1.0f )
			return cand[i];		// hidden from the enemy
	}
	return -1;
}

// D4.6: a shotgun or SMG bot closes in on a Seen target farther than its weapon's distance (5 m / 10 m). Cover to cover while far, a rush over the last
// kRushM metres, a stop at the distance (resume 2 m beyond). No route, or 3 s without getting 32 u nearer: it fights from where it is until the target changes.
bool CTfBot::CloseInStep( CBasePlayer *pl, const Entry &te, float dist, float dt, unsigned short buttons )
{
	const float now = gpGlobals->time;
	if( m_stuckEnt == m_targetEnt )
	{
		m_tac.moveName = "stuck";
		m_tac.move = Approach::None;
		return false;
	}
	const Approach ap = ApproachFor( m_tac.kind, dist, m_closing );
	m_tac.move = ap;
	if( ap != Approach::Rush && ap != Approach::Cover )
	{
		m_closing = false;
		m_hopNode = -1;
		m_bestCloseAt = 0.0f;
		m_tac.moveName = "hold";
		return false;
	}
	m_closing = true;
	if( m_bestCloseAt <= 0.0f || dist < m_bestCloseDist - kApproachProgressU )
	{
		m_bestCloseDist = dist;
		m_bestCloseAt = now;
	}
	else if( now - m_bestCloseAt >= kApproachStuckSeconds )
	{
		m_stuckEnt = m_targetEnt;
		m_closing = false;
		m_hopNode = -1;
		m_tac.stuckEnts++;
		m_tac.moveName = "stuck";
		m_tac.move = Approach::None;
		ALERT( at_console, "TFBOT closein slot=%d target=%d result=stuck dist=%.1f\n", m_index, m_targetEnt, dist / kUnitsPerMeter );
		return false;
	}
	const Vector enemy( te.pos.x, te.pos.y, te.pos.z );
	m_extraButtons |= buttons;		// the shot (if any) leaves with the walk
	const Face saved = m_face;
	m_face.on = true;
	m_face.ent = m_targetEnt;
	m_face.pos = enemy;
	bool moved = true;
	if( ap == Approach::Rush )
	{
		m_hopNode = -1;
		m_tac.moveName = "rush";
		m_tac.rushTicks++;
		WalkAtEnemy( pl, enemy, dt );
	}
	else
	{
		m_tac.moveName = "cover";
		m_tac.coverTicks++;
		if( now < m_hopPauseUntil )
		{
			Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );		// at a hop node: a short stop (the shot, if any, leaves with it)
		}
		else
		{
			const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
			if( m_hopNode >= 0 )
			{
				const Vector at = tf_nav_world::ToVector( tf_nav_world::Graph().At( m_hopNode ).floor );
				Vector d = at - feet;
				d.z = 0.0f;
				if( d.Length() < 48.0f || now - m_hopStart > 5.0f )
				{
					if( d.Length() < 48.0f )
					{
						m_tac.hops++;
						m_hopPauseUntil = now + kCoverHopPause;
					}
					else if( m_nHopBad < 8 )
						m_hopBad[m_nHopBad++] = m_hopNode;		// too slow: not this one again
					m_hopNode = -1;
					m_hopPickAt = now;
					m_follower.Clear();
				}
			}
			if( m_hopNode < 0 && now >= m_hopPickAt && now >= m_hopPauseUntil )
			{
				m_hopPickAt = now + 0.5f;
				m_hopNode = PickCoverHop( pl, enemy + Vector( 0, 0, 17.0f ), dist );
				m_hopStart = now;
				if( m_hopNode >= 0 )
				{
					m_follower.Clear();
					ALERT( at_console, "TFBOT closein slot=%d target=%d hop=%d dist=%.1f\n", m_index, m_targetEnt, m_hopNode, dist / kUnitsPerMeter );
				}
			}
			if( now < m_hopPauseUntil )
				Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
			else if( m_hopNode >= 0 )
			{
				const Vector at = tf_nav_world::ToVector( tf_nav_world::Graph().At( m_hopNode ).floor );
				Vector d = at - feet;
				d.z = 0.0f;
				if( WalkTo( pl, at, dt, false ) && d.Length() >= 48.0f )
				{
					// the walk ended (or no path exists) short of the node: another node next tick
					if( m_nHopBad < 8 )
						m_hopBad[m_nHopBad++] = m_hopNode;
					m_hopNode = -1;
					m_hopPickAt = now;
					m_follower.Clear();
				}
			}
			else
				WalkAtEnemy( pl, enemy, dt );		// no covered node: straight at him, no freeze
		}
	}
	m_face = saved;
	return moved;
}

// toward the enemy: straight when the hull line is clear and level, else along the waypoints, and straight again once the path has ended short of him
void CTfBot::WalkAtEnemy( CBasePlayer *pl, const Vector &enemy, float dt )
{
	TraceResult tr;
	UTIL_TraceHull( pl->pev->origin, Vector( enemy.x, enemy.y, pl->pev->origin.z ), ignore_monsters, ( pl->pev->flags & FL_DUCKING ) ? head_hull : human_hull, pl->edict(), &tr );
	const bool direct = tr.flFraction >= 1.0f && fabsf( enemy.z - pl->pev->origin.z ) < 40.0f;
	if( direct )
	{
		WalkTo( pl, enemy, dt, true );
		return;
	}
	if( WalkTo( pl, enemy, dt, false ))
	{
		m_follower.Clear();		// the path is done (or none): the next tick plans again; a clear line walks straight
	}
}

void CTfBot::TacticsLog( CBasePlayer *pl, float now )
{
	const bool zoomed = pl->m_iFOV > 0 && pl->m_iFOV < 90;
	const int moveIdx = !strcmp( m_tac.moveName, "cover" ) ? 1 : !strcmp( m_tac.moveName, "rush" ) ? 2 : !strcmp( m_tac.moveName, "stuck" ) ? 3 : 0;
	const int key = (int)m_tac.band | ( m_tac.curMode << 2 ) | ( zoomed ? 1 << 6 : 0 ) | ( moveIdx << 7 ) | ( (int)m_tac.kind << 9 ) | ( ( pl->m_pActiveItem ? pl->m_pActiveItem->iWeaponID() : 0 ) << 12 );
	bool periodic = false;
#ifdef TF_DEV_TESTS
	periodic = tf_dev_bot_tactics_log_cvar.value > 0.0f && now >= m_tacLogAt;
#endif
	if( key == m_tacKey && !periodic )
		return;
	m_tacKey = key;
	m_tacLogAt = now + 1.0f;
	const tf_weapon_registry::WeaponEntry *we = pl->m_pActiveItem ? tf_weapon_registry::FindById( pl->m_pActiveItem->iWeaponID()) : nullptr;
	ALERT( at_console, "TFBOT tactics slot=%d weapon=%s kind=%s band=%s mode=%s zoom=%d move=%s dist=%.1f\n", m_index, we ? we->classname : "none", KindName( m_tac.kind ), BandName( m_tac.band ), ModeLog( m_tac.curMode ), zoomed ? 1 : 0, m_tac.moveName, m_tac.distM );
}

// ---- P15cf.5: hard and expert bots crouch to fire (the crouched accuracy, the faster recovery) and take cover when outmatched ----
void CTfBot::CrouchSet( bool on, const char *why )
{
	m_crouchWhy = why;
	if( on == m_crouchOn )
		return;
	m_crouchOn = on;
	if( on )
		m_crouchCount++;
	ALERT( at_console, "TFBOT crouch slot=%d state=%s why=%s\n", m_index, on ? "on" : "off", why );
}

// D5.1 / D5.2: called by the stand-and-shoot branch of the fight (the bot stands still there); true = hold the duck button this tick
bool CTfBot::CrouchWanted( CBasePlayer *pl, const Vector &aimPoint, bool firing, bool reloading, WeaponKind kind, Approach ap, float now )
{
	if( now - m_crouchLosAt >= kCrouchLosRecheck )
	{
		// the line from the crouched eye (the standing hull's origin is 18 u above the crouched one)
		m_crouchLosAt = now;
		const Vector eye = ( pl->pev->flags & FL_DUCKING ) ? pl->EyePosition() : Vector( pl->pev->origin.x, pl->pev->origin.y, pl->pev->origin.z + pl->pev->mins.z + 18.0f + tf_eye::kStockDuck );
		TraceResult tr;
		UTIL_TraceLine( eye, aimPoint, ignore_monsters, pl->edict(), &tr );
		m_crouchLos = tr.flFraction >= 1.0f;
	}
	CrouchIn in = {};
	in.d = m_difficulty;
	in.band = m_band;
	in.kind = kind;
	in.approach = ap;
	in.standingStill = true;
	in.firing = firing;
	in.reloading = reloading;
	in.crouchLosClear = m_crouchLos;
	in.sinceOutmatched = now - m_outmatchedAt;
	const bool want = CrouchToFire( in );
	const char *why = "band";
	if( !want )
	{
		if( reloading ) why = "reload";
		else if( !firing ) why = "fight-end";
		else if( kind == WeaponKind::Other || m_band == Band::Close || m_band == Band::None || ap == Approach::Cover || ap == Approach::Rush ) why = "close";
		else if( !m_crouchLos ) why = "no-los";
		else if( in.sinceOutmatched < kCrouchRetryAfter ) why = "outmatched";
		else why = "moving";
	}
	CrouchSet( want, why );
	if( want )
		m_crouchTicks++;
	return want;
}

// D5.3: the latest hit on a crouched bot came from its target, who has the better position
bool CTfBot::CheckOutmatched( CBasePlayer *pl, float now )
{
	if( m_lastHitAt <= m_outChecked || m_lastHitEnt != m_targetEnt )
		return false;
	m_outChecked = m_lastHitAt;
	if( now - m_lastHitAt > 1.0f )
		return false;
	CBaseEntity *tgt = m_targetEnt > 0 ? CBaseEntity::Instance( INDEXENT( m_targetEnt )) : nullptr;
	if( !tgt || !tgt->IsPlayer() || !tgt->IsAlive())
		return false;
	const float feetZ = pl->pev->origin.z + pl->pev->mins.z;
	const Vector tEye = ((CBasePlayer *)tgt )->EyePosition();
	OutmatchIn in = {};
	in.hitByTarget = true;
	in.targetEyeAboveU = tEye.z - ( feetZ + 36.0f + tf_eye::kStockStand );
	if( in.targetEyeAboveU < kHighGroundU )
	{
		// three points each (eye, middle, feet), world only: the player boxes are ignored
		const Vector bMe[3] = { pl->EyePosition(), pl->pev->origin, Vector( pl->pev->origin.x, pl->pev->origin.y, feetZ + 4.0f ) };
		const Vector bHim[3] = { tEye, tgt->pev->origin, Vector( tgt->pev->origin.x, tgt->pev->origin.y, tgt->pev->origin.z + tgt->pev->mins.z + 4.0f ) };
		for( int i = 0; i < 3; i++ )
		{
			TraceResult a, b;
			UTIL_TraceLine( bMe[0], bHim[i], ignore_monsters, pl->edict(), &a );
			UTIL_TraceLine( tEye, bMe[i], ignore_monsters, tgt->edict(), &b );
			if( a.flFraction >= 1.0f )
				in.hisPointsSeenByMe++;
			if( b.flFraction >= 1.0f )
				in.myPointsSeenByHim++;
		}
	}
	if( !Outmatched( in ))
		return false;
	m_outmatchedAt = now;
	m_outmatchedCount++;
	ALERT( at_console, "TFBOT outmatched slot=%d target=%d above=%.0f his-seen=%d my-seen=%d\n", m_index, m_targetEnt, in.targetEyeAboveU, in.hisPointsSeenByMe, in.myPointsSeenByHim );
	CrouchSet( false, "outmatched" );
	BeginRetreat( pl, tEye, m_targetEnt, "outmatched" );
	return true;
}

// P15ct.1: the contact (one target from its first sighting) ended with no shot: a TFBOTREACT line with first-shot=-1 (test build); the next sighting is a new contact
void CTfBot::ContactEnd( float now )
{
#ifdef TF_DEV_TESTS
	if( m_firstSightEnt >= 0 && m_contact.firstShot < 0.0f )
		ALERT( at_console, "TFBOTREACT slot=%d target=%d first-seen=%.2f first-shot=-1 delay=-1 difficulty=%s weapon=- dist=- moving=- why-held=%s\n", m_index, m_firstSightEnt, m_contact.firstSeen, tf_bot::Name( m_difficulty ), tf_bot::HoldWhyName( m_contact.Dominant()));
#endif
	(void)now;
	m_firstSightEnt = -1;
}

void CTfBot::ContactShotLog( CBasePlayer *pl, float now, float firstSeen, float distU, bool moving, WeaponKind kind )
{
#ifdef TF_DEV_TESTS
	CBasePlayerItem *act = pl->m_pActiveItem;
	ALERT( at_console, "TFBOTREACT slot=%d target=%d first-seen=%.2f first-shot=%.2f delay=%.2f difficulty=%s weapon=%s kind=%s dist=%.1f moving=%d angle=%.0f turn-held=%.2f why-held=%s\n", m_index, m_targetEnt, firstSeen, now, now - firstSeen, tf_bot::Name( m_difficulty ),
		act ? STRING( act->pev->classname ) : "-", KindName( kind ), distU / kUnitsPerMeter, moving ? 1 : 0, m_firstSightAng, m_contact.heldFor[(int)tf_bot::HoldWhy::Turn], tf_bot::HoldWhyName( m_contact.Dominant()));
#else
	(void)pl; (void)now; (void)firstSeen; (void)distU; (void)moving; (void)kind;
#endif
}
