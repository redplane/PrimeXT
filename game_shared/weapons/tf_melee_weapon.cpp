/*
tf_melee_weapon.cpp - Tactical Force P15as: CPlayerBaseMelee (see tf_melee_weapon.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_melee_weapon.h"
#include "weapons/tf_weapon_registry.h"
#include <utility>
#include <stdio.h>

#ifdef CLIENT_DLL
#include "const.h"
#include "hud.h"
#include "utils.h"
#else
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "weapons.h"
#include "nodes.h"
#include "player.h"
#include "gamerules.h"
#include "tf_player_melee.h"
#endif

using tf_melee::State;
using tf_melee::Action;
using tf_weapon_anim::MeleeRole;

CPlayerBaseMelee::CPlayerBaseMelee( std::unique_ptr<IWeaponLayer> &&layer, int weaponId, bool droppable ) :
	CBaseWeaponContext( std::move( layer ), false, false, tf_trigger::kSemiOnly ),
	m_fDroppable( droppable )
{
	m_iId = weaponId;
	m_iClip = WEAPON_NOCLIP;	// no magazine
	m_iDefaultAmmo = 0;		// no ammo of any kind
}

int CPlayerBaseMelee::FillMeleeItemInfo( ItemInfo *p, const char *classname ) const
{
	p->pszName = classname;
	p->pszAmmo1 = NULL;
	p->iMaxAmmo1 = -1;
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = WEAPON_NOCLIP;
	p->iSlot = 2;			// Melee slot, key 3
	p->iPosition = 0;
	p->iFlags = ITEM_FLAG_SELECTONEMPTY | ITEM_FLAG_NOAUTORELOAD | ITEM_FLAG_NOAUTOSWITCHEMPTY;
	p->iId = m_iId;
	p->iWeight = tf_melee::kAutoSelectWeight;	// O2: primary > secondary > melee > grenades in the auto-select order
	return 1;
}

void CPlayerBaseMelee::Log( const char *what, const char *extra )
{
	char line[200];
	sprintf_s( line, sizeof( line ), "TFMELEE %s w=%s%s%s", what, WeaponLogName(), extra[0] ? " " : "", extra );
	NamedLog( line );
}

float CPlayerBaseMelee::BusyAnimLeft()
{
	const float cycleLeft = m_flNextPrimaryAttack - m_pLayer->GetWeaponTimeBase( UsePredicting() );
	return tf_melee::BusyLeft( m_state, m_flPhaseLeft, m_flSlashAnimLeft, cycleLeft, tf_melee::kSlashSwitchLock );
}

void CPlayerBaseMelee::AdvanceTimers( float dt )
{
	m_flPhaseLeft -= dt;
	if( m_flPhaseLeft < -0.001f )
		m_flPhaseLeft = -0.001f;
	m_flSlashAnimLeft -= dt;
	if( m_flSlashAnimLeft < -0.001f )
		m_flSlashAnimLeft = -0.001f;
}

bool CPlayerBaseMelee::Deploy()
{
	m_fSwitchDeferred = false;
	m_state = State::Idle;
	m_flPhaseLeft = 0.0f;
	m_flSlashAnimLeft = 0.0f;
	m_fAttack2Latched = false;
	if( !DefaultDeploy( const_cast<char *>( ViewModel() ), const_cast<char *>( WorldModel() ), tf_weapon_anim::kFromMeleeSet, const_cast<char *>( HoldExtension() )))
		return false;
	m_iClip = WEAPON_NOCLIP;
#ifndef CLIENT_DLL
	const tf_melee::Def *d = Def();
	CBasePlayerWeapon *weapon = m_pLayer->GetWeaponEntity();
	if( d && weapon && weapon->m_pPlayer )
		EMIT_SOUND( ENT( weapon->m_pPlayer->pev ), CHAN_ITEM, d->deploySound, 1.0f, ATTN_NORM );
#endif
	return true;
}

void CPlayerBaseMelee::Holster()
{
	if( m_state != State::Idle || m_flSlashAnimLeft > 0.0f )
		Log( "reset", "why=holster" );	// the slash (or, in P15as.2, a stab) in progress is gone: no damage after the weapon left the hand
	m_state = State::Idle;
	m_flPhaseLeft = 0.0f;
	m_flSlashAnimLeft = 0.0f;
	m_fSwitchDeferred = false;
	m_fAttack2Latched = false;
	CBaseWeaponContext::Holster();
}

void CPlayerBaseMelee::WeaponIdle()
{
	if( m_state != State::Idle || m_flTimeWeaponIdle > m_pLayer->GetWeaponTimeBase( UsePredicting() ))
		return;
	int seq = -1;
	bool fromModel = false;
	const float len = MeleeAnimLength( MeleeRole::Idle, &seq, &fromModel );
	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting() ) + ( len > 1.0f ? len : 60.0f );	// a looping idle is sent again at its end
	if( seq >= 0 )
		SendWeaponAnim( seq );
}

void CPlayerBaseMelee::ItemPostFrameBegin()
{
	tf_melee::StepIn in;
	in.state = m_state;
	in.phaseLeft = m_flPhaseLeft;
	in.attack = m_pLayer->CheckPlayerButtonFlag( IN_ATTACK );
	in.attack2 = m_pLayer->CheckPlayerButtonFlag( IN_ATTACK2 );
	in.attack2Latched = m_fAttack2Latched;
	in.cycleReady = CanAttack( m_flNextPrimaryAttack );
	in.switchDeferred = m_fSwitchDeferred;
	const tf_melee::StepOut out = tf_melee::Step( in );
	m_state = out.state;
	m_fAttack2Latched = out.attack2Latched;

	switch( out.action )
	{
	case Action::Slash:
		DoSlash();
		break;
	case Action::None:
	case Action::StartWindup:	// P15as.2
	case Action::EnterHold:
	case Action::StartReverse:
	case Action::StartThrust:
	case Action::BackToIdle:
		break;
	}
}

void CPlayerBaseMelee::DoSlash()
{
	const tf_melee::Def *d = Def();
	if( !d )
		return;
	int seq = -1;
	bool fromModel = false;
	const float len = MeleeAnimLength( MeleeRole::Slash, &seq, &fromModel );
	SendWeaponAnim( seq >= 0 ? seq : 0 );	// a new slash restarts the animation
	m_flSlashAnimLeft = len;
	const float now = m_pLayer->GetWeaponTimeBase( UsePredicting() );
	m_flTimeWeaponIdle = now + len;		// the idle follows the slash
	// the client predicts a miss; the server decides below and the networked next-attack time corrects it
	m_flNextPrimaryAttack = m_flNextSecondaryAttack = now + tf_melee::SlashCycle( *d, tf_melee::SlashResult::Miss );
	char extra[96];
	sprintf_s( extra, sizeof( extra ), "seq=%d len=%.4f src=%s", seq, len, fromModel ? "model" : "fallback" );
	Log( "slash", extra );

#ifndef CLIENT_DLL
	CBasePlayerWeapon *weapon = m_pLayer->GetWeaponEntity();
	CBasePlayer *pl = weapon ? weapon->m_pPlayer : nullptr;
	if( pl )
	{
		pl->SetAnimation( PLAYER_ATTACK1 );	// the third-person swing (ref_shoot_knife)
		const tf_melee::SlashResult r = tf_player_melee::Slash( pl, *d, WeaponLogName() );
		m_flNextPrimaryAttack = m_flNextSecondaryAttack = now + tf_melee::SlashCycle( *d, r );
	}
#endif
}

void CPlayerBaseMelee::WriteNetExtra( WeaponNetExtra &out ) const
{
	out.iuser3 = tf_melee::PackNet( m_state, m_fSwitchDeferred, m_fAttack2Latched );
	out.fuser2 = m_flPhaseLeft > 0.0f ? m_flPhaseLeft : 0.0f;
	out.fuser3 = m_flSlashAnimLeft > 0.0f ? m_flSlashAnimLeft : 0.0f;
}

void CPlayerBaseMelee::ReadNetExtra( const WeaponNetExtra &in )
{
	m_state = tf_melee::NetState( in.iuser3 );
	m_fSwitchDeferred = tf_melee::NetDeferred( in.iuser3 );
	m_fAttack2Latched = tf_melee::NetLatched( in.iuser3 );
	m_flPhaseLeft = in.fuser2;
	m_flSlashAnimLeft = in.fuser3;
}
