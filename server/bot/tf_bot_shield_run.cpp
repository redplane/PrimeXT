/*
tf_bot_shield_run.cpp - Tactical Force P15ba.8: bots and the ballistic shield (CTfBot members)
A bot that carries a shield raises it while it moves and lowers it to fight (D1), keeping the view on the threat while it is up (D2). A bot that fights a shield holder reads
the open body parts perception found (D3), uses what hurts him through the shield (D4) and picks one tactic (D5): aim at an open part, shoot through with a gun that works,
throw an M61 behind him or a flashbang, close in, fall back out of his line of fire while facing him, or, against the VIP, press on and flank him (D11). The pure rules are
game_shared/bot/tf_bot_shield; the posed boxes and body samples are tf_shield_server's.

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
#include "tf_shield_server.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_grenade_weapon.h"
#include "weapons/m61.h"
#include "weapons/flashbang.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_chat_server.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot_steer.h"
#include "bot/tf_bot_combat.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_perception.h"
#include "tf_ghost_server.h"
#include "nav/tf_nav_world.h"
#include <math.h>
#include <string.h>

using namespace tf_bot;

static_assert( (int)tf_bot::ShieldCarry::None == (int)tf_shield::Carry::None && (int)tf_bot::ShieldCarry::InHand == (int)tf_shield::Carry::InHand && (int)tf_bot::ShieldCarry::OnBack == (int)tf_shield::Carry::OnBack,
	"tf_bot::ShieldCarry mirrors tf_shield::Carry" );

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

CBasePlayerItem *FindShield( CBasePlayer *pl )
{
	for( int s = 0; s < MAX_ITEM_TYPES; s++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[s]; it; it = it->m_pNext )
			if( ClassOf( it ) == kClassShield )
				return it;
	return nullptr;
}

bool GunHasAmmo( CBasePlayer *pl, CBasePlayerItem *it )
{
	CBasePlayerWeapon *g = (CBasePlayerWeapon *)it->GetWeaponPtr();
	if( !g || !g->m_pWeaponContext )
		return false;
	if( g->iMaxClip() <= 0 )
		return true;
	const int ai = g->PrimaryAmmoIndex();
	return g->m_pWeaponContext->m_iClip > 0 || ( ai >= 0 && pl->m_rgAmmo[ai] > 0 );
}

bool IsGunClass( int c ) { return c >= kClassPistol && c <= kClassSmg; }

// a gun the bot may fight with (the shield never counts): at least one carried gun with rounds in the magazine or the reserve
bool GunUsable( CBasePlayer *pl )
{
	for( int s = 0; s < MAX_ITEM_TYPES; s++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[s]; it; it = it->m_pNext )
			if( IsGunClass( ClassOf( it )) && it->CanDeploy() && GunHasAmmo( pl, it ))
				return true;
	return false;
}

// D4: the carried gun with rounds that does the most damage through a shield with this reduction at this distance (0 = none)
int BestThroughWeapon( CBasePlayer *pl, float dist, int reduction )
{
	int best = 0, bestDmg = 0;
	for( int s = 0; s < MAX_ITEM_TYPES; s++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[s]; it; it = it->m_pNext )
		{
			if( !IsGunClass( ClassOf( it )) || !it->CanDeploy() || !GunHasAmmo( pl, it ))
				continue;
			const int d = ThroughShieldDamage( it->iWeaponID(), dist, reduction );
			if( d > bestDmg )
			{
				bestDmg = d;
				best = it->iWeaponID();
			}
		}
	return best;
}

CBasePlayerItem *FindById( CBasePlayer *pl, int weaponId )
{
	for( int s = 0; s < MAX_ITEM_TYPES; s++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[s]; it; it = it->m_pNext )
			if( it->iWeaponID() == weaponId )
				return it;
	return nullptr;
}

Vector FloorUnder( const Vector &p )
{
	TraceResult tr;
	UTIL_TraceLine( p + Vector( 0, 0, 24 ), p - Vector( 0, 0, 160 ), ignore_monsters, nullptr, &tr );
	return tr.flFraction < 1.0f ? tr.vecEndPos + Vector( 0, 0, 2 ) : p;
}

Vec3 V3( const Vector &v ) { Vec3 r = { v.x, v.y, v.z }; return r; }

float YawTo( const Vector &from, const Vector &to ) { return atan2f( to.y - from.y, to.x - from.x ) * kRad2Deg; }

const char *PartList( unsigned mask, char *buf, int size )
{
	buf[0] = 0;
	for( int p = 0; p < (int)BodyPart::Count; p++ )
		if( mask & ( 1u << p ))
		{
			if( buf[0] )
				strncat( buf, ",", size - strlen( buf ) - 1 );
			strncat( buf, PartName( (BodyPart)p ), size - strlen( buf ) - 1 );
		}
	return buf[0] ? buf : "none";
}
}

const CTfBot::ShieldView *CTfBot::ShieldViewOf( int ent ) const
{
	for( int i = 0; i < m_pc.shieldCount && i < 2; i++ )
		if( m_pc.shield[i].ent == ent )
			return &m_pc.shield[i];
	return nullptr;
}

// ---- P15bb.1 D1: a Seen enemy with a shield that nothing the bot holds hurts now ----
bool CTfBot::ShieldBlocked( CBasePlayer *pl, const SeenInfo &s ) const
{
	if( s.shieldCarry == 0 )
		return false;
	const ShieldView *sv = ShieldViewOf( s.ent );
	if( !sv )
		return s.shieldCarry == 1 && s.frontal;		// no view this tick (more than 2 holders in view): the shield in hand facing the bot blocks
	if( sv->exposedMask != 0 )
		return false;
	if( sv->meleeOpen && ClassOf( pl->m_pActiveItem ) == kClassMelee )
		return false;
	return BestThroughWeapon( pl, s.dist, sv->reduction ) == 0;
}

// P15bb.1 D3 / D4: another Seen enemy the bot can shoot now
bool CTfBot::GunTargetInView( CBasePlayer *pl, float now, int exceptEnt ) const
{
	if( !GunUsable( pl ))
		return false;
	for( int i = 0; i < m_pc.seenCount; i++ )
	{
		const SeenInfo &s = m_pc.seen[i];
		if( s.ent == exceptEnt || s.dist > kGunTargetRange || ShieldBlocked( pl, s ))
			continue;
		if( m_mem.CanAimAt( s.ent, now, ReactionNow( now )))
			return true;
	}
	return false;
}

// ---- the 2 Hz grenade facts for DecideVsShield: the M61 lands where D7 says (40 u behind him), the flashbang where P15ba.10's flash rule finds a point ----
void CTfBot::ShieldGrenadeCheck( CBasePlayer *pl, float now, const ShieldView &sv, const Vector &holderPos, const Vector &holderFeet )
{
	if( now < m_shGrenAt && m_shGrenEnt == sv.ent )
		return;
	m_shGrenAt = now + 0.5f;
	m_shGrenEnt = sv.ent;
	m_shFragReady = m_shFragTooClose = m_shFlashReady = m_shTooFar = false;
	MissionFacts f = { false, Phase::NoMission, 0, 0.0f, 0, 0.0f };
	if( tf_mode::Active())
		tf_mode::Active()->GetMissionFacts( f );
	const bool live = f.phase == Phase::NoMission || f.phase == Phase::Live;
	if( !live || tf_mode::RoundFrozen() || m_throw.active || SightNow( now ) == Sight::Blind || now < m_shGrenFailUntil )
		return;
	const bool hasFrag = GrenadeCount( pl, GrenadeKind::Frag ) > 0 && FindById( pl, WEAPON_M61 ) != nullptr;
	const bool hasFlash = GrenadeCount( pl, GrenadeKind::Flash ) > 0 && FindById( pl, WEAPON_FLASHBANG ) != nullptr;
	if( hasFrag && now - LastThrowAt( GrenadeKind::Frag ) >= ThrowCooldownFor( m_difficulty ))
	{
		const Vec3 landing3 = GrenadeLandingPoint( V3( holderFeet ), V3( holderPos ), V3( sv.boxCentre ));
		const Vector landing = FloorUnder( Vector( landing3.x, landing3.y, holderFeet.z + 8.0f ));
		const char *why = "";
		if( tf_bot_manager::SpotTaken( pl, landing, now ))
			why = "spot-taken";
		else if( FragLandingAt( pl, holderPos, landing, why ))
		{
			m_shFragReady = true;
			m_shFragLand = landing;
		}
		else if( !strcmp( why, "self-blast" ))
			m_shFragTooClose = true;
		else if( !why[0] )
			m_shTooFar = true;		// the thrown flight cannot reach the landing: only the reach fails
	}
	if( hasFlash && now - LastThrowAt( GrenadeKind::Flash ) >= ThrowCooldownFor( m_difficulty ) && !tf_bot_manager::SpotTaken( pl, holderPos, now ))
	{
		int nc = 0;
		Vector land;
		if( FlashLandingFor( pl, holderPos, land, nc ))
		{
			m_shFlashReady = true;
			m_shFlashLand = land;
		}
	}
}

// ---- D5: the tactic against the target when it carries a shield (the 10 Hz brain tick) ----
void CTfBot::VsShieldStep( CBasePlayer *pl, float now )
{
	const bool retreatShield = m_retreat.active && !strcmp( m_retreat.why, "shield" );
	const bool otherRetreat = m_retreat.active && !retreatShield;
	const ShieldView *sv = ( m_targetEnt > 0 && !otherRetreat ) ? ShieldViewOf( m_targetEnt ) : nullptr;
	const Entry *te = sv ? m_mem.LastKnown( sv->ent ) : nullptr;
	if( !sv || !te )
	{
		if( m_vs.tactic != ShieldTactic::None && now >= m_vsLogAt )
		{
			m_vsLogAt = now + 1.0f;
			ALERT( at_console, "TFBOT vsshield slot=%d target=%d tactic=none note=no-holder\n", m_index, m_vs.target );
		}
		m_vs = ShieldNow();
		if( retreatShield && now - m_lastHolderAt > kFallBackForget )
			EndRetreat( "gone" );
		if( m_vsFaceOn && !m_retreat.active )
			SetFace( false, 0, Vector( 0, 0, 0 ));
		m_vsFaceOn = false;
		return;
	}
	m_lastHolderAt = now;
	const Vector holderPos( te->pos.x, te->pos.y, te->pos.z );
	CBaseEntity *he = CBaseEntity::Instance( INDEXENT( sv->ent ));
	const Vector holderFeet = he ? he->pev->origin + Vector( 0, 0, he->pev->mins.z ) : holderPos - Vector( 0, 0, 36 );
	const Vector holderOrigin = he ? he->pev->origin : holderPos;
	const int vipEnt = tf_mode::Active() ? tf_mode::Active()->VipIndex() : 0;

	ShieldGrenadeCheck( pl, now, *sv, holderOrigin, holderFeet );
	ShieldFightIn in = {};
	in.carry = sv->carry;
	in.holderIsVip = vipEnt > 0 && vipEnt == sv->ent;
	in.exposedMask = sv->exposedMask;
	in.meleeOpen = sv->meleeOpen;
	in.meleeInHand = ClassOf( pl->m_pActiveItem ) == kClassMelee;
	in.headRoll = m_headAim;
	in.dist = ( holderPos - pl->EyePosition()).Length();
	in.throughWeaponId = BestThroughWeapon( pl, in.dist, sv->reduction );
	in.fragReady = m_shFragReady;
	in.fragTooClose = m_shFragTooClose;
	in.flashReady = m_shFlashReady;
	in.grenadeTooFar = m_shTooFar;
	in.flankWindow = now < m_flankUntil;
	in.ticksNothing = m_vs.ticksNothing;
	in.gunTargetElsewhere = GunTargetInView( pl, now, sv->ent );		// P15bb.1 D3
	const ShieldFightOut o = DecideVsShield( in );

	const ShieldTactic before = m_vs.tactic;
	const int beforePart = m_vs.part;
	m_vs.ticksNothing = o.nothing ? m_vs.ticksNothing + 1 : 0;
	m_vs.tactic = o.tactic;
	m_vs.part = o.part;
	m_vs.target = sv->ent;
	m_vs.switchTo = o.switchToWeaponId;
	m_vs.flank = o.flank;
	m_vs.at = now;
	if(( o.tactic != before || o.part != beforePart ) && now >= m_vsLogAt )
	{
		m_vsLogAt = now + 1.0f;
		char parts[96];
		const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindById( pl->m_pActiveItem ? pl->m_pActiveItem->iWeaponID() : 0 );
		ALERT( at_console, "TFBOT vsshield slot=%d target=%d carry=%s exposed=%s tactic=%s part=%s weapon=%s dist=%.0f vip=%d through=%d\n", m_index, sv->ent,
			sv->carry == ShieldCarry::InHand ? "hand" : "back", PartList( sv->exposedMask, parts, sizeof( parts )), TacticName( o.tactic ),
			o.part >= 0 ? PartName( (BodyPart)o.part ) : "-", we ? we->classname : "none", in.dist, in.holderIsVip ? 1 : 0, o.switchToWeaponId );
	}

	// P15bb.1 D3: the tactic would only close in, fall back or wait while another enemy can be shot: ignore this holder for kShieldDemoteTime and shoot the gun target
	// (never the VIP of a VIP round or the C4 carrier: the objective stays first; perception does not report a defuser as a target flag today)
	if( in.gunTargetElsewhere && ( o.tactic == ShieldTactic::CloseIn || o.tactic == ShieldTactic::FallBack || o.nothing ) && !in.holderIsVip && now >= m_demoteUntil )
	{
		bool objective = false;
		for( int i = 0; i < m_pc.seenCount; i++ )
			if( m_pc.seen[i].ent == sv->ent && m_pc.seen[i].carriesC4 )
				objective = true;
		if( !objective )
		{
			m_demoteEnt = sv->ent;
			m_demoteUntil = now + kShieldDemoteTime;
			m_demoteCount++;
			ALERT( at_console, "TFBOT vsshield slot=%d demote=%d for=%.1f why=%s note=gun-elsewhere\n", m_index, sv->ent, kShieldDemoteTime, o.tactic == ShieldTactic::FallBack ? "fallback" : ( o.tactic == ShieldTactic::CloseIn ? "close-in" : "nothing" ));
			m_vs = ShieldNow();
			if( m_vsFaceOn && !m_retreat.active )
				SetFace( false, 0, Vector( 0, 0, 0 ));
			m_vsFaceOn = false;
			return;
		}
	}

	// a fallback ends when something better shows (D8)
	if( retreatShield && o.tactic != ShieldTactic::FallBack && !o.nothing )
		EndRetreat( o.tactic == ShieldTactic::Press ? "press" : "expose" );

	switch( o.tactic )
	{
	case ShieldTactic::ShootThrough:
		if( o.switchToWeaponId > 0 && ( !pl->m_pActiveItem || pl->m_pActiveItem->iWeaponID() != o.switchToWeaponId ) && now - m_shSwitchAt > 1.0f )
		{
			const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindById( o.switchToWeaponId );
			if( we )
			{
				m_shSwitchAt = now;
				pl->SelectItem( we->classname );
			}
		}
		break;
	case ShieldTactic::ThrowFrag:
		if( !m_throw.active && !m_retreat.active && !PlanThrow( pl, GrenadeKind::Frag, m_shFragLand, sv->ent, Opportunity::Shield ))
			m_shGrenFailUntil = now + 2.0f;
		break;
	case ShieldTactic::ThrowFlash:
		if( !o.flank && !m_throw.active && !m_retreat.active && !PlanThrow( pl, GrenadeKind::Flash, m_shFlashLand, sv->ent, Opportunity::Shield ))
			m_shGrenFailUntil = now + 2.0f;
		break;
	case ShieldTactic::FallBack:
		if( !m_retreat.active && !m_throw.active )
		{
			BeginRetreat( pl, holderPos, sv->ent, "shield" );
			m_retreat.until = now + kFallBackMax;
			m_tasks.Push( TaskStack::Make( TaskId::Retreat, sv->ent, m_retreat.until ));
		}
		break;
	default:
		break;
	}
	// the view on him while it walks round or closes in (D5 rules 4 and 5, D11)
	const bool walk = o.tactic == ShieldTactic::CloseIn || o.tactic == ShieldTactic::Press || ( o.tactic == ShieldTactic::ThrowFlash && o.flank );
	if( walk && !m_retreat.active )
	{
		SetFace( true, sv->ent, holderPos );
		m_vsFaceOn = true;
	}
	else if( m_vsFaceOn )
	{
		if( !m_retreat.active )
			SetFace( false, 0, Vector( 0, 0, 0 ));
		m_vsFaceOn = false;
	}
}

// ---- D1 / D2: the posture of a bot that carries a shield ----
void CTfBot::ShieldPostureStep( CBasePlayer *pl, float now )
{
	if( tf_ghost_server::IsGhost( pl ))
		return;		// P15cj.1 (D8): a ghost bot's shield is raised and lowered by the ghost approach (tf_bot_ghost_run.cpp), never by the Special Force posture rules
	CBasePlayerItem *shield = FindShield( pl );
	if( !shield )
	{
		m_shieldUp = false;
		if( m_shieldFaceOn && !m_vsFaceOn && !m_retreat.active )
			SetFace( false, 0, Vector( 0, 0, 0 ));
		m_shieldFaceOn = false;
		return;
	}
	CBasePlayerItem *act = pl->m_pActiveItem;
	CBasePlayerWeapon *aw = act ? (CBasePlayerWeapon *)act->GetWeaponPtr() : nullptr;
	PostureIn in = {};
	in.carriesShield = true;
	in.shieldActive = act == shield;
	in.task = m_tasks.Current().id;
	in.gunUsable = GunUsable( pl );
	in.sinceSwitch = now - m_postureAt;
	in.seenEnemyDist = -1.0f;
	for( int i = 0; i < m_pc.seenCount; i++ )
		if( in.seenEnemyDist < 0.0f || m_pc.seen[i].dist < in.seenEnemyDist )
			in.seenEnemyDist = m_pc.seen[i].dist;
	in.inReload = aw && aw->m_pWeaponContext && aw->m_pWeaponContext->m_fInReload;
	const Posture p = DecideShieldPosture( in );
	const bool isNear = p == Posture::Lower && in.sinceSwitch < kShieldPostureHold;
	const char *taskName = TaskName();
	if( p == Posture::Raise )
	{
		m_shieldUp = true;
		m_postureAt = now;
		pl->SelectItem( STRING( shield->pev->classname ));
		ALERT( at_console, "TFBOT shield-posture slot=%d raise task=%s why=task\n", m_index, taskName );
	}
	else if( p == Posture::Lower )
	{
		m_shieldUp = false;
		m_postureAt = now;
		m_nextWeapon = 0.0f;
		m_lastSwitch = -100.0f;
		ALERT( at_console, "TFBOT shield-posture slot=%d lower task=%s why=%s\n", m_index, taskName, isNear ? "near" : "task" );
	}
	else
	{
		const TaskId t = in.task;
		if( in.shieldActive && t != TaskId::FightEnemy && t != TaskId::ThrowGrenade && t != TaskId::DestroyBreakable )
			m_shieldUp = true;		// it is in hand and the task wants it up
		else if( !in.shieldActive && m_shieldUp && now - m_postureAt > 3.0f )
			m_shieldUp = false;		// the raise did not happen (the switch was refused): the weapon step takes over again
	}

	int tent = 0;
	Vector tpos( 0, 0, 0 );
	const Entry *se = m_targetEnt > 0 ? m_mem.LastKnown( m_targetEnt ) : nullptr;
	if( se && se->src == KnowSource::Seen )
	{
		tent = m_targetEnt;
		tpos = Vector( se->pos.x, se->pos.y, se->pos.z );
	}
	else
	{
		float best = kShieldThreatRange;
		for( int k = 0; k < m_mem.Count(); k++ )
		{
			const Entry &e = m_mem.At( k );
			if( e.ent <= 0 )
				continue;
			const Vector pp( e.pos.x, e.pos.y, e.pos.z );
			const float d = ( pp - pl->pev->origin ).Length();
			if( d < best )
			{
				best = d;
				tent = e.ent;
				tpos = pp;
			}
		}
	}
#ifdef TF_DEV_TESTS
	if( m_adv.threat > 0 && tent > 0 )
	{
		// the test arms this (advance): one sample per brain tick while a threat is known: is the shield in hand, and is the view on the threat the posture chose (D2)
		m_adv.samples++;
		if( in.shieldActive )
			m_adv.up++;
		const bool fighting = in.task == TaskId::FightEnemy || in.task == TaskId::ThrowGrenade || in.task == TaskId::DestroyBreakable;		// P15bb.6
		if( fighting )
		{
			m_adv.fightSamples++;
			if( !in.shieldActive )
				m_adv.fightLowered++;
		}
		else
		{
			m_adv.moveSamples++;
			if( in.shieldActive )
				m_adv.moveUp++;
		}
		if( now - m_adv.startAt > 1.0f )
		{
			m_adv.afterFirst++;
			if( fabsf( NormalizeAngle( m_viewYaw - YawTo( pl->pev->origin, tpos ))) <= 30.0f )
				m_adv.faced++;
		}
	}
#endif
	// D2: the shield up, the view on the threat: the fight target if Seen, else the nearest remembered enemy within kShieldThreatRange (a Server note too: bots may know hidden positions)
	if( m_vsFaceOn || m_retreat.active )
	{
		m_shieldFaceOn = false;
		return;
	}
	const bool raised = m_shieldUp && in.shieldActive;
	if( !raised )
	{
		if( m_shieldFaceOn )
			SetFace( false, 0, Vector( 0, 0, 0 ));
		m_shieldFaceOn = false;
		return;
	}
	if( tent > 0 )
	{
		SetFace( true, tent, tpos );
		m_shieldFaceOn = true;
		if( now >= m_shieldFaceLogAt )
		{
			m_shieldFaceLogAt = now + 3.0f;
			const float err = fabsf( NormalizeAngle( m_viewYaw - YawTo( pl->pev->origin, tpos )));
			ALERT( at_aiconsole, "TFBOT shield-face slot=%d threat=%d err=%.0f\n", m_index, tent, err );
		}
	}
	else
	{
		if( m_shieldFaceOn )
			SetFace( false, 0, Vector( 0, 0, 0 ));
		m_shieldFaceOn = false;
		if( now >= m_shieldFaceLogAt )
		{
			m_shieldFaceLogAt = now + 3.0f;
			ALERT( at_aiconsole, "TFBOT shield-face slot=%d threat=path err=0\n", m_index );
		}
	}
}

// ---- D5 rule 4 / 5, D11: walk round to his side (or behind him when pressing), or straight at him, the view on him. Returns true when the walk is over (arrived / no path) ----
bool CTfBot::FlankStep( CBasePlayer *pl, float dt, const ShieldView *sv, const Vector &holderPos, bool press )
{
	const float now = gpGlobals->time;
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	if( !tf_bot_nav::Available())
		return WalkTo( pl, holderPos, dt, true );
	if( sv && now >= m_flankPickAt )
	{
		m_flankPickAt = now + 2.0f;
		m_flankNode = -1;
		const int from = tf_nav_world::NearestReachableNode( feet, tf_bot_nav::kMask, m_edict );
		int cand[32];
		const int n = from >= 0 ? tf_nav_world::Graph().NearestCandidates( tf_nav_world::FromVector( holderPos ), tf_bot_nav::kMask, kFlankRadius, cand, 32 ) : 0;
		FlankCand fc[32];
		int nodeOf[32];
		int m = 0;
		const float fr = sv->facingYaw / kRad2Deg;
		const Vector facing( cosf( fr ), sinf( fr ), 0.0f );
		for( int i = 0; i < n && m < 32; i++ )
		{
			bool rejected = cand[i] == from;
			for( int k = 0; k < m_nFlankRejected; k++ )
				if( m_flankRejected[k] == cand[i] )
					rejected = true;
			if( rejected )
				continue;
			const Vector at = tf_nav_world::ToVector( tf_nav_world::Graph().At( cand[i] ).floor );
			Vector d = at - holderPos;
			d.z = 0.0f;
			const float len = d.Length();
			FlankCand c = {};
			c.dist = len;
			c.offFacingDeg = len > 1.0f ? acosf( bound( -1.0f, DotProduct( d * ( 1.0f / len ), facing ), 1.0f )) * kRad2Deg : 0.0f;
			c.reachable = true;
			fc[m] = c;
			nodeOf[m++] = cand[i];
		}
		static tf_nav::Path path;
		for( int tries = 0; tries < 3; tries++ )
		{
			const int pick = PickFlankNode( fc, m, press );
			if( pick < 0 )
				break;
			const tf_nav::SearchResult r = tf_nav_world::FindPath( from, nodeOf[pick], tf_bot_nav::kMask, &m_blacklist, now, path );
			if( r == tf_nav::SearchResult::Busy )
			{
				m_flankPickAt = now;		// no search slot this frame: ask again next frame
				break;
			}
			bool usable = r == tf_nav::SearchResult::Found && path.count > 0;
			for( int k = 0; k + 1 < path.count && usable; k++ )
			{
				const tf_nav::Node &nd = tf_nav_world::Graph().At( path.nodes[k] );
				for( int sl = 0; sl < nd.linkCount; sl++ )
					if( nd.links[sl].to == path.nodes[k + 1] && tf_nav::StyleFor( tf_nav_world::Graph(), path.nodes[k], sl, tf_bot_nav::kMask ) == tf_nav::MoveStyle::Ladder )
						usable = false;
			}
			if( usable )
			{
				m_flankNode = nodeOf[pick];
				m_follower.Clear();
				ALERT( at_console, "TFBOT flank slot=%d node=%d off-facing=%.0f dist=%.0f press=%d\n", m_index, m_flankNode, fc[pick].offFacingDeg, fc[pick].dist, press ? 1 : 0 );
				{ tf_bot_chat_server::PlanDetail pd; pd.why = "shield-flank"; tf_bot_chat_server::Plan( pl, tf_bot_chat::Event::PlanFlank, pd ); }		// P15co.6
				break;
			}
			fc[pick].reachable = false;
			if( m_nFlankRejected < 16 )
				m_flankRejected[m_nFlankRejected++] = nodeOf[pick];
		}
	}
	if( m_flankNode >= 0 )
	{
		const Vector at = tf_nav_world::ToVector( tf_nav_world::Graph().At( m_flankNode ).floor );
		Vector d = at - feet;
		d.z = 0.0f;
		if( d.Length() > 48.0f )
			return WalkTo( pl, at, dt, false );
		Look( pl, holderPos, dt, 1.0f );		// at the node: stand and face him (the next pick, in 2 s, may move it on)
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return true;
	}
	return WalkTo( pl, holderPos, dt, false );
}
