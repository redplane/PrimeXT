/*
tf_bot_ammo.cpp - Tactical Force P15o phase D: low magazine (6.9.1), the low-ammo weapon pickup (human 2026-12-03) and last-seen fire (6.9.2)
(CTfBot members). Reads the bot's own weapons, its memory and the waypoint graph; the only entity scan is tf_bot_perception::FindWeaponsInReach.

Portions ported from SyPB (CCNHsK-Dev), Project SyPB/SyPB_BOT/source/combat.cpp (CheckReload) @4c364fb. SyPB is GPL-3.0 (repository) with MIT notices
(files): Copyright (c) 2003-2023, by HsK-Dev Blog; Copyright (c) 2003-2009, by Yet Another POD-Bot Development Team. MIT notice: see licenses/NOTICE.txt.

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
#include "tf_gungame_server.h"	// P15cz.4
#include "weapons/tf_weapon_registry.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_chat_server.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot_steer.h"
#include "bot/tf_bot_combat.h"
#include "bot/tf_bot_perception.h"
#include "nav/tf_nav_world.h"
#include <math.h>

using namespace tf_bot;

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;
const char *const kActionName[] = { "none", "switch", "cover", "reload", "last-stand", "pickup" };

#ifdef TF_DEV_TESTS
cvar_t tf_bot_lowammo_roll = { "tf_bot_lowammo_roll", "-1", 0 };		// test build: a fixed roll for the low-ammo pickup (-1 = random)
bool g_registered = false;
#endif

int ClassOf( CBasePlayerItem *it )
{
	const tf_weapon_registry::WeaponEntry *we = it ? tf_weapon_registry::FindById( it->iWeaponID()) : nullptr;
	return we ? (int)we->weaponClass : -1;
}

CBasePlayerWeapon *GunOf( CBasePlayerItem *it )
{
	return it ? (CBasePlayerWeapon *)it->GetWeaponPtr() : nullptr;
}

bool IsLow( CBasePlayerItem *it )
{
	CBasePlayerWeapon *w = GunOf( it );
	return w && w->m_pWeaponContext && w->iMaxClip() > 0 && MagazineLow( w->m_pWeaponContext->m_iClip, w->iMaxClip());
}

int SlotOf( CBasePlayerItem *it )
{
	const int id = it ? it->iWeaponID() : 0;
	return ( id > 0 && id < MAX_WEAPONS ) ? CBaseWeaponContext::ItemInfoArray[id].iSlot : -1;
}

int HasRounds( CBasePlayerItem *it )
{
	CBasePlayerWeapon *w = GunOf( it );
	return w && w->m_pWeaponContext && w->m_pWeaponContext->m_iClip > 0;
}
}

#ifdef TF_DEV_TESTS
void TF_Bot_RegisterAmmoCvars( void )
{
	if( !g_registered )
	{
		g_registered = true;
		CVAR_REGISTER( &tf_bot_lowammo_roll );
	}
}
#endif

float CTfBot::PathCostTo( CBasePlayer *pl, const Vector &point )
{
	if( !tf_bot_nav::Available())
		return ( point - pl->pev->origin ).Length();
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	const int from = tf_nav_world::NearestReachableNode( feet, tf_bot_nav::kMask, m_edict );
	const int to = tf_nav_world::NearestReachableNode( point, tf_bot_nav::kMask, m_edict );
	if( from < 0 || to < 0 )
		return 99999.0f;
	tf_nav::Path *path = new tf_nav::Path();
	const tf_nav::SearchResult r = tf_nav_world::FindPath( from, to, tf_bot_nav::kMask, &m_blacklist, gpGlobals->time, *path );
	const float cost = ( r == tf_nav::SearchResult::Found ) ? path->cost : 99999.0f;
	delete path;
	return cost;
}

// ---- the 10 Hz ammo decision (6.9.1): called from BrainDecide after the target pick ----
void CTfBot::AmmoStep( CBasePlayer *pl, float now, bool haveSeen, float nearest )
{
	CBasePlayerItem *act = pl->m_pActiveItem;
	CBasePlayerWeapon *w = GunOf( act );
	const bool gun = w && w->m_pWeaponContext && w->iMaxClip() > 0 && !( act->TF_IsBomb());
	const bool reloading = gun && w->m_pWeaponContext->m_fInReload;
	const bool low = gun && !reloading && IsLow( act );
	if( haveSeen )
		m_lowSeenAt = now;
	if( !low )
	{
		if( m_lowOccur && !reloading )
			m_lowOccur = false;		// the magazine is back up: the next low-ammo spell is a new occurrence
		if( !m_lpActive )
			m_ammoAction = AmmoAction::None;
		return;
	}
	if( !m_lowOccur )
	{
		m_lowOccur = true;
		m_lowRolled = m_lowWon = false;
		m_coverReload = false;
		strncpy( m_lowWeapon, STRING( act->pev->classname ), sizeof( m_lowWeapon ) - 1 );
	}
	if( m_lpActive )
		return;		// on its way to a weapon

	// the other weapons: a loaded one to switch to, or low ones
	CBasePlayerItem *other = nullptr;
	bool otherLow = false;
	for( int s = 0; s < MAX_ITEM_TYPES; s++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[s]; it; it = it->m_pNext )
		{
			if( it == act || it->TF_IsBomb() || !GunOf( it ) || it->iMaxClip() <= 0 )
				continue;
			if( !it->CanDeploy())
				continue;
			if( HasRounds( it ) && !IsLow( it ))
			{
				if( !other ) other = it;
			}
			else
				otherLow = true;
		}
	const bool fighting = haveSeen || now - m_lowSeenAt < 2.0f;
	float dist = haveSeen ? nearest : 99999.0f;
	bool knownNear = haveSeen && nearest <= kCoverKnownDist;
	for( int i = 0; i < m_mem.Count() && !knownNear; i++ )
	{
		const Entry &e = m_mem.At( i );
		if( e.src != KnowSource::Seen && e.src != KnowSource::Server )
			continue;
		const float d = ( Vector( e.pos.x, e.pos.y, e.pos.z ) - pl->pev->origin ).Length();
		if( d <= kCoverKnownDist )
			knownNear = true;
		if( d < dist ) dist = d;
	}
	if( !haveSeen && fighting && dist > 5000.0f )
		dist = 600.0f;		// lost a moment ago: the distance is a guess

	AmmoInput in = {};
	in.low = true;
	in.enemySeenRecently = fighting;
	in.enemyKnownNear = knownNear;
	in.enemyDist = dist;
	in.otherLoaded = other != nullptr;
	in.otherLow = otherLow;
	// the human's rule: nothing to switch to, fighting -> one roll per occurrence; the search only after a won roll
	const bool nothingToSwitch = other == nullptr;
	if( nothingToSwitch && fighting && !m_lowRolled && !m_isVip && !tf_gungame_server::MatchOn())		// P15ba.6: the VIP picks nothing up
	{
		m_lowRolled = true;
		float roll = RANDOM_FLOAT( 0.0f, 0.9999f );
#ifdef TF_DEV_TESTS
		if( tf_bot_lowammo_roll.value >= 0.0f )
			roll = tf_bot_lowammo_roll.value;
#endif
		m_lowWon = LowAmmoPickupWon( roll );
		if( !m_lowWon )
			ALERT( at_console, "TFBOT lowammo pickup slot=%d ent=0 result=roll-lost roll=%.2f\n", m_index, roll );
	}
	in.pickupWon = m_lowWon;
	bool lpFound = false;
	if( m_lowWon && nothingToSwitch && fighting )
	{
		if( now >= m_ammoNoSwitchUntil )		// the search result is kept for the occurrence through m_lpTargetClass; searched again at most every 1 s
		{
			lpFound = LowAmmoPickup( pl, now, act );
			m_ammoNoSwitchUntil = now + 1.0f;
			if( !lpFound )
				m_lowWon = false;		// nothing in reach: the fall-back is cover and reload (logged by LowAmmoPickup)
		}
	}
	in.pickupAvailable = lpFound;
	const AmmoAction a = DecideAmmo( in );
	if( lpFound )
		return;		// LowAmmoPickup pushed the task

	if( a != m_ammoAction || now >= m_ammoLogAt )
	{
		if( a != m_ammoAction )
		{
			ALERT( at_console, "TFBOT ammo low slot=%d weapon=%s clip=%d action=%s\n", m_index, STRING( act->pev->classname ), w->m_pWeaponContext->m_iClip, kActionName[(int)a] );
			if(( a == AmmoAction::Reload || a == AmmoAction::Cover ) && now - m_lowSeenAt < tf_bot_chat::kInFightSeconds )		// P15co.6: reloading in a fight
			{
				tf_bot_chat_server::PlanDetail pd; pd.why = kActionName[(int)a];
				tf_bot_chat_server::Plan( pl, tf_bot_chat::Event::PlanReload, pd );
			}
		}
		m_ammoLogAt = now + 4.0f;
	}
	m_ammoAction = a;
	switch( a )
	{
	case AmmoAction::Switch:
		if( other && now - m_lastSwitch > 0.5f )
		{
			m_lastSwitch = now;
			m_triggerDown = false;
			pl->SelectItem( STRING( other->pev->classname ));
		}
		break;
	case AmmoAction::Cover:
		m_coverReload = true;
		if( now >= m_coverUntil && !m_tasks.Has( TaskId::SeekCover ))
			m_tasks.Push( TaskStack::Make( TaskId::SeekCover ));
		break;
	case AmmoAction::Reload:
		m_wantReload = true;
		break;
	default:
		break;
	}
}

// the weapon search and the PickupItem task for the low-ammo rule. true = a target in reach was found and the task is pushed
bool CTfBot::LowAmmoPickup( CBasePlayer *pl, float now, CBasePlayerItem *low )
{
	const int slot = SlotOf( low );
	tf_bot_perception::WeaponSpot spots[4];
	const int n = slot >= 0 ? tf_bot_perception::FindWeaponsInReach( pl, slot, STRING( low->pev->classname ), kLowAmmoPickupRadius, spots, 4 ) : 0;
	for( int i = 0; i < n; i++ )
	{
		if( PathCostTo( pl, spots[i].pos ) > kLowAmmoPathCost )
			continue;
		m_lpActive = true;
		m_lpDropped = false;
		m_lpSlot = slot;
		strncpy( m_lpDropClass, STRING( low->pev->classname ), sizeof( m_lpDropClass ) - 1 );
		strncpy( m_lpTargetClass, spots[i].classname, sizeof( m_lpTargetClass ) - 1 );
		m_itemPos = spots[i].pos;
		m_itemEnt = spots[i].ent;
		m_itemShield = false; m_itemUntil = now + 8.0f;
		Task t = TaskStack::Make( TaskId::PickupItem );
		t.desire = 88.0f;		// above FightEnemy (85, 90 when hit): the walk to the weapon is the decision
		m_tasks.Push( t );
		m_follower.Clear();
		m_ammoAction = AmmoAction::Pickup;
		ALERT( at_console, "TFBOT lowammo pickup slot=%d ent=%d result=go weapon=%s target=%s dist=%.0f\n", m_index, spots[i].ent, STRING( low->pev->classname ), spots[i].classname, ( spots[i].pos - pl->pev->origin ).Length());
		return true;
	}
	ALERT( at_console, "TFBOT lowammo pickup slot=%d ent=0 result=none-in-reach candidates=%d\n", m_index, n );
	return false;
}

// ---- last-seen fire (6.9.2): the target was seen by this bot, then lost; the shot goes at his current position when only breakables are between ----
bool CTfBot::LastSeenStep( CBasePlayer *pl, float dt )
{
	const float now = gpGlobals->time;
	const DifficultyRow &row = RowFor( m_difficulty );
	const float window = LastSeenWindow( m_difficulty );
	if( m_huntEnt < 0 || m_targetLostAt <= 0.0f || window <= 0.0f )
		return false;
	if( m_lsLostFor != m_targetLostAt )
	{
		m_lsLostFor = m_targetLostAt;
		m_lsDone = false;
		m_lsFiring = false;
		m_lsRounds = 0;
		m_lsClip = -1;
	}
	if( m_lsDone )
		return false;
	const Entry *e = m_mem.LastKnown( m_huntEnt );
	if( !e || e->src != KnowSource::Server || now - e->time > 0.6f )
		return false;		// his current position (Server) is needed, Q-B12
	CBasePlayerItem *act = pl->m_pActiveItem;
	CBasePlayerWeapon *w = GunOf( act );
	const int wclass = ClassOf( act );
	if( !w || !w->m_pWeaponContext || wclass < 0 || wclass == kClassEquipment || wclass == kClassGrenade || wclass == kClassMelee )
		return false;

	const Vector point( e->pos.x, e->pos.y, e->pos.z + 28.0f );		// the chest of a standing player (Server gives the origin)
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

	const bool shotgunOrSniper = wclass == kClassShotgun || wclass == kClassSniper;
	const bool semi = wclass == kClassPistol || wclass == kClassShotgun || wclass == kClassMarksman || wclass == kClassSniper;
	if( m_lsClip < 0 )
		m_lsClip = w->m_pWeaponContext->m_iClip;
	if( w->m_pWeaponContext->m_iClip < m_lsClip )
	{
		m_lsRounds += shotgunOrSniper ? 1 : ( m_lsClip - w->m_pWeaponContext->m_iClip );
		m_lsClip = w->m_pWeaponContext->m_iClip;
	}
	else if( w->m_pWeaponContext->m_iClip > m_lsClip )
		m_lsClip = w->m_pWeaponContext->m_iClip;

	LastSeenInput in = {};
	in.ownSighting = true;
	in.sinceLost = now - m_targetLostAt;
	in.window = window;
	in.dist = dist;
	in.tracePasses = tf_bot_perception::ShotPasses( pl, eye, point, m_huntEnt );
	in.friendInLine = tf_bot_perception::FriendInLine( pl, axis, dist );
	in.magazineLow = IsLow( act );
	in.phaseAllowsFire = !tf_mode::RoundFrozen();
	in.roundsFired = m_lsRounds;
	in.roundBudget = LastSeenRounds( !semi, semi && !shotgunOrSniper, shotgunOrSniper );
	LastSeenStop why = LastSeenStop::None;
	const bool fire = DecideLastSeenFire( in, why ) && inCone;
	if( why != LastSeenStop::None )
	{
		m_lsDone = true;
		static const char *const n[] = { "none", "window", "budget", "seen", "blocked", "ammo" };
		ALERT( at_console, "TFBOT lastseen stop slot=%d why=%s rounds=%d\n", m_index, n[(int)why], m_lsRounds );
		m_triggerDown = false;
		return false;
	}
	bool attack = fire && !( semi && m_triggerDown );
	if( fire && !m_lsFiring )
	{
		m_lsFiring = true;
		ALERT( at_console, "TFBOT lastseen fire slot=%d target=%d since=%.2f rounds=%d dist=%.0f\n", m_index, m_huntEnt, now - m_targetLostAt, m_lsRounds, dist );
	}
	m_triggerDown = attack;
	unsigned short buttons = ButtonsFor( 0, true, attack, false, false, false );
	if( attack )
	{
		const Vec3 ax = { axis.x, axis.y, axis.z };
		float acc = 0.0f, cone = 0.0f;
		const Vec3 d = AimShot( pl, m_huntEnt, ax, dist, 0.3f, RANDOM_FLOAT( 0.0f, 1.0f ), RANDOM_FLOAT( 0.0f, 1.0f ), acc, cone );
		m_fireYaw = atan2f( d.y, d.x ) * kRad2Deg;
		m_firePitch = atan2f( -d.z, sqrtf( d.x * d.x + d.y * d.y )) * kRad2Deg;
		m_hasFire = true;
	}
	Send( pl, 0.0f, 0.0f, 0.0f, buttons, dt );
	return true;
}
