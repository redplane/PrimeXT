/*
tf_bot_stab_run.cpp - Tactical Force P15cz.8 (G20, human 2027-01-01): a bot slashes and stabs; the server glue of tf_bot_melee.h
JudgeStabFor gathers the facts (read-only server queries) and MeleeButtons turns DecideMeleeFire's answer into the buttons: the slash as before, or a stab when one stab kills.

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
#include "bot/tf_bot.h"
#include "bot/tf_bot_melee.h"
#include "bot/tf_bot_steer.h"
#include "weapons/tf_melee.h"
#include "weapons/tf_melee_weapon.h"
#include "tf_ghost_server.h"
#include "tf_zombie_server.h"
#include "tf_shield_server.h"
#include "tf_loadout_choice.h"

using namespace tf_bot;

tf_bot_melee::OneHitOut CTfBot::JudgeStabFor( CBasePlayer *pl, CBaseEntity *target, float reachDist )
{
	using namespace tf_bot_melee;
	OneHitIn in = {};
	OneHitOut none = { false, 0.0f, StabWhy::NoDamage };
	CBasePlayerItem *act = pl ? pl->m_pActiveItem : nullptr;
	const tf_melee::Def *def = act ? tf_melee::DefFor( act->iWeaponID()) : nullptr;
	if( !def || !target || !target->pev )
	{
		m_stab.lastIn = in;
		m_stab.lastOut = none;
		return none;
	}
	const tf_melee::Def hand = tf_zombie_server::HandDef( pl, *def );		// the nemesis's hand does double damage
	m_stab.strike = StrikeDistance( reachDist, hand );
	in.stabDamage = PredictStabDamage( hand, m_stab.strike, hand.stabFps );
	const bool player = target->IsPlayer();
	in.botVsHuman = FBitSet( pl->pev->flags, FL_FAKECLIENT ) && player && !FBitSet( target->pev->flags, FL_FAKECLIENT );
	float rearOff = -1.0f;
	in.rearMult = tf_ghost_server::KnifeMultiplierFor( pl, target, rearOff );
	in.shieldCrossed = false;
	in.shieldReduction = 0.0f;
	if( player )
	{
		tf_shield_server::MeleeStop st;
		const float d0 = (float)tf_melee::BotBonusDamage( in.stabDamage, in.botVsHuman, in.botVsHuman ) * in.rearMult;
		if( tf_shield_server::MeleeShieldQuery( target, pl, d0, st ) && st.crossed )
		{
			in.shieldCrossed = true;
			in.shieldReduction = (float)st.reduction;
		}
	}
	in.health = target->pev->health;
	in.armour = player ? target->pev->armorvalue : 0.0f;
	in.armourKind = player ? (tf_loadout_choice::ArmorKind)static_cast<CBasePlayer *>( target )->m_iTfArmorKind : tf_loadout_choice::ArmorKind::None;
	in.infects = tf_zombie_server::WouldInfect( pl, target );
	in.takesDamage = target->pev->takedamage != DAMAGE_NO && target->IsAlive();
	if( in.takesDamage && player && g_pGameRules && !g_pGameRules->FPlayerCanTakeDamage( static_cast<CBasePlayer *>( target ), pl ))
		in.takesDamage = false;
	m_stab.lastIn = in;
	m_stab.lastOut = JudgeStab( in );
	return m_stab.lastOut;
}

unsigned short CTfBot::MeleeButtons( CBasePlayer *pl, CBaseEntity *target, const MeleeFireInput &fin, const MeleeFireOutput &fire, float now )
{
	using namespace tf_bot_melee;
	if( now - m_stab.callAt > 1.0f )
		m_stab.logTarget = m_stab.logDecision = -1;		// a new fight: the first decision is logged again
	m_stab.callAt = now;
	CBasePlayerWeapon *w = pl->m_pActiveItem ? (CBasePlayerWeapon *)pl->m_pActiveItem->GetWeaponPtr() : nullptr;
	CBaseWeaponContext *c = w ? w->m_pWeaponContext.get() : nullptr;
	const tf_melee::Def *def = c ? tf_melee::DefFor( c->m_iId ) : nullptr;
	ButtonsIn in = {};
	in.fire = fire;
	in.canAim = fin.canAim;
	in.inCone = fin.inCone;
	in.friendInLine = fin.friendInLine;
	in.frozen = fin.frozen;
	in.reachDist = fin.reachDist;
	in.stabReach = def ? def->stabReach : 48.0f;
	in.state = tf_melee::State::Idle;
	in.attack2Latched = false;
	if( def )
	{
		CPlayerBaseMelee *k = static_cast<CPlayerBaseMelee *>( c );
		in.state = k->MeleeState();
		in.attack2Latched = k->AttackLatched();
	}
	in.targetGone = !target || !target->pev || !target->IsAlive();
	in.stabAllowed = def != nullptr && TF_BotStabAllowed();
	if( in.state == tf_melee::State::Hold )
	{
		if( m_stab.holdSince < 0.0f )
			m_stab.holdSince = now;
		in.holdFor = now - m_stab.holdSince;
	}
	else
		m_stab.holdSince = -1.0f;
	const int tIdx = target && target->pev ? target->entindex() : 0;
	if( in.state == tf_melee::State::Idle && def && !in.targetGone && in.stabAllowed && in.canAim && fin.reachDist == fin.reachDist && fin.reachDist <= in.stabReach + kStabStartMarginU + 40.0f )
	{
		const OneHitOut j = JudgeStabFor( pl, target, fin.reachDist );
		in.stabKills = j.stab || ( TF_BotStabForce() && ( j.why == StabWhy::Kills || j.why == StabWhy::TooHealthy ));
		const int dec = in.stabKills ? 1 : 0;
		if( tIdx != m_stab.logTarget || dec != m_stab.logDecision )
		{
			m_stab.logTarget = tIdx;
			m_stab.logDecision = dec;
			LogStabDecision( pl, tIdx, in.stabKills, fin.reachDist );
		}
	}
	if( in.state == tf_melee::State::Hold && def && !in.targetGone )
		in.releaseKills = JudgeStabFor( pl, target, fin.reachDist ).stab || TF_BotStabForce();		// judged again where the blade will meet him now
	const ButtonsOut out = DecideMeleeButtons( in );
	m_stab.running = out.attack2;
	if( out.attack2 && in.state == tf_melee::State::Idle && !m_stab.on )
	{
		m_stab.on = true;
		m_stab.target = tIdx;
		m_stab.startedAt = now;
		m_stab.predicted = m_stab.lastOut.healthDamage;
		LogStabDecision( pl, tIdx, true, fin.reachDist );		// every wind-up start
	}
	const bool logStep = out.step == Step::Windup || out.step == Step::Hold || out.step == Step::Release || out.step == Step::HoldTimeout || out.step == Step::GiveUp || out.step == Step::FriendWait;
	if( logStep && out.step != m_stab.lastStep )
	{
#ifdef TF_DEV_TESTS
		TfStabEvent e = {};
		e.time = now; e.slot = m_index; e.target = tIdx; e.kind = 1; e.step = (int)out.step; e.dist = fin.reachDist;
		TF_BotStabEventAdd( e );
#endif
		ALERT( at_console, "TFBOT stab-step slot=%d target=%d step=%s reach=%.0f\n", m_index, tIdx, StepName( out.step ), fin.reachDist );
	}
	m_stab.lastStep = logStep ? out.step : Step::None;
	if(( in.state == tf_melee::State::Idle && !out.attack2 ) || in.state == tf_melee::State::Thrust || in.state == tf_melee::State::Reverse )
		m_stab.on = false;
	return (unsigned short)(( out.attack ? tf_bot::kBtnAttack : 0 ) | ( out.attack2 ? tf_bot::kBtnAttack2 : 0 ));
}

void CTfBot::LogStabDecision( CBasePlayer *pl, int targetIdx, bool stab, float dist )
{
	const tf_bot_melee::OneHitIn &i = m_stab.lastIn;
	const tf_bot_melee::OneHitOut &o = m_stab.lastOut;
#ifdef TF_DEV_TESTS
	{
		TfStabEvent e = {};
		e.time = gpGlobals->time; e.slot = m_index; e.target = targetIdx; e.kind = 0; e.stab = stab; e.why = (int)o.why; e.pred = o.healthDamage; e.mult = i.rearMult; e.hp = i.health; e.armour = i.armour; e.dist = dist; e.shield = i.shieldCrossed;
		TF_BotStabEventAdd( e );
	}
#endif
	ALERT( at_console, "TFBOT stab slot=%d target=%d pred=%.1f hp=%.0f armour=%.0f mult=%.2f bonus=%d shield=%d dist=%.0f decision=%s why=%s\n", m_index, targetIdx, o.healthDamage, i.health, i.armour,
		i.rearMult, i.botVsHuman ? 1 : 0, i.shieldCrossed ? 1 : 0, dist, stab ? "stab" : "slash", tf_bot_melee::StabWhyName( o.why ));
	(void)pl;
}
