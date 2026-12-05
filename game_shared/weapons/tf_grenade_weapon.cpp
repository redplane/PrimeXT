/*
tf_grenade_weapon.cpp - Tactical Force P15ac: the held grenade (see tf_grenade_weapon.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_grenade_weapon.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_shoot_anim.h"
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
#include "tf_player_grenade.h"
#endif

using tf_grenade::State;
using tf_grenade::Action;
using tf_weapon_anim::GrenadeRole;

namespace
{
constexpr int kDeferredBit = 16;	// iuser3 bit 4: the player's switch is queued behind this grenade
}

CGrenadeWeaponContext::CGrenadeWeaponContext( std::unique_ptr<IWeaponLayer> &&layer, int weaponId, int defaultAmmo ) :
	CBaseWeaponContext( std::move( layer ), false, false, tf_trigger::kSemiOnly )
{
	m_iId = weaponId;
	m_iClip = WEAPON_NOCLIP;	// no magazine
	m_iDefaultAmmo = defaultAmmo;	// a new grenade brings this many (the count is player ammo)
}

int CGrenadeWeaponContext::FillGrenadeItemInfo( ItemInfo *p, const char *classname, int weight ) const
{
	const tf_grenade::Def *d = Def();
	p->pszName = classname;
	p->pszAmmo1 = d ? d->ammoName : NULL;
	p->iMaxAmmo1 = d ? d->maxCarry : -1;
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = WEAPON_NOCLIP;
	p->iSlot = tf_grenade::kHudSlot;				// key 4
	p->iPosition = d ? tf_grenade::HudPosition( *d, 0 ) : 0;	// grenade slot 1 -> 0, slot 2 -> 4, slot 3 -> 8: key 4 cycles them in order
	p->iFlags = ITEM_FLAG_SELECTONEMPTY | ITEM_FLAG_NOAUTORELOAD | ITEM_FLAG_NOAUTOSWITCHEMPTY | ITEM_FLAG_LIMITINWORLD | ITEM_FLAG_EXHAUSTIBLE;
	p->iId = m_iId;
	p->iWeight = weight;
	return 1;
}

int CGrenadeWeaponContext::Count()
{
	const int idx = PrimaryAmmoIndex();
	return idx > 0 ? m_pLayer->GetPlayerAmmo( idx ) : 0;
}

void CGrenadeWeaponContext::Log( const char *what, const char *extra )
{
	char line[200];
	sprintf_s( line, sizeof( line ), "TFGREN %s w=%s count=%d%s%s", what, WeaponLogName(), Count(), extra[0] ? " " : "", extra );
	NamedLog( line );
}

void CGrenadeWeaponContext::AdvanceTimers( float dt )
{
	const float before = m_flPhaseLeft;
	m_flPhaseLeft -= dt;
	if( m_state == State::PinReturning && before > 0.0f && m_flPhaseLeft <= 0.0f )
		Log( "pin-seat" );	// the pin is back in: the grenade is safe from here on
	if( m_flPhaseLeft < -0.001f )
		m_flPhaseLeft = -0.001f;
}

void CGrenadeWeaponContext::PlayPhase( GrenadeRole role, State next, const char *what )
{
	int seq = -1;
	bool fromModel = false;
	const float len = GrenadeAnimLength( role, &seq, &fromModel );
	SendWeaponAnim( seq >= 0 ? seq : 0 );
	m_state = next;
	m_flPhaseLeft = len;
	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting() ) + len + 60.0f;	// nothing idles during the phase
	char extra[96];
	sprintf_s( extra, sizeof( extra ), "seq=%d len=%.4f src=%s", seq, len, fromModel ? "model" : "fallback" );
	Log( what, extra );
}

bool CGrenadeWeaponContext::Deploy()
{
	m_fSwitchDeferred = false;
	if( !DefaultDeploy( const_cast<char *>( ViewModel() ), const_cast<char *>( WorldModel() ), tf_weapon_anim::kFromGrenadeSet, const_cast<char *>( HoldExtension() )))
		return false;
	m_iClip = WEAPON_NOCLIP;
	m_state = State::Drawing;
	m_flPhaseLeft = m_pLayer->GetPlayerNextAttackTime();	// the draw length DefaultDeploy set
	return true;
}

void CGrenadeWeaponContext::Holster()
{
	if( m_state == State::Armed || m_state == State::PinPulling )
		Log( "safe", "why=holster" );	// the pin goes back in: nothing was thrown
	else if( m_state == State::PinReturning )
		Log( "safe", "why=holster-pulledpin" );	// holster_pulledpin is over: the count is unchanged (P15af)
	m_state = State::Idle;
	m_flPhaseLeft = 0.0f;
	m_fSwitchDeferred = false;
	CBaseWeaponContext::Holster();
}

void CGrenadeWeaponContext::WeaponIdle()
{
	if( m_state != State::Idle || m_flTimeWeaponIdle > m_pLayer->GetWeaponTimeBase( UsePredicting() ))
		return;
	const int seq = GrenadeAnim( GrenadeRole::Idle );
	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting() ) + 60.0f;
	if( seq >= 0 )
		SendWeaponAnim( seq );
}

void CGrenadeWeaponContext::ItemPostFrameBegin()
{
	tf_grenade::StepIn in;
	in.state = m_state;
	in.phaseLeft = m_flPhaseLeft;
	in.attack = m_pLayer->CheckPlayerButtonFlag( IN_ATTACK );
	in.prevAttack = false;
	in.count = Count();
	in.switchDeferred = m_fSwitchDeferred;
	const tf_grenade::StepOut out = tf_grenade::Step( in );
	m_state = out.state;

	switch( out.action )
	{
	case Action::StartPullPin:
		PlayPhase( GrenadeRole::PullPin, State::PinPulling, "pullpin" );
		break;
	case Action::Release:
		DoRelease();
		break;
	case Action::StartDraw:
		PlayPhase( GrenadeRole::Draw, State::Drawing, "draw" );
		break;
	case Action::StartHolster:
		// the player's deferred switch is due now (CBasePlayer::ItemPostFrame / the prediction run DeferDue next); nothing to play here
		m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting() ) + 60.0f;
		break;
	case Action::SwitchNow:
		Log( "retire", "why=last-thrown deferred=1" );
		ServerRetire( true );
		break;
	case Action::Retire:
		Log( "retire", "why=last-thrown" );
		ServerRetire( false );
		break;
	case Action::None:
		break;
	}
}

void CGrenadeWeaponContext::DoRelease()
{
	const int idx = PrimaryAmmoIndex();
	const int before = Count();
	if( idx > 0 && before > 0 )
		m_pLayer->SetPlayerAmmo( idx, before - 1 );

	int seq = -1;
	bool fromModel = false;
	const float len = GrenadeAnimLength( GrenadeRole::Throw, &seq, &fromModel );
	SendWeaponAnim( seq >= 0 ? seq : 0 );
	m_state = State::Throwing;
	m_flPhaseLeft = len;
	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting() ) + len + 60.0f;
	char extra[96];
	sprintf_s( extra, sizeof( extra ), "seq=%d len=%.4f src=%s", seq, len, fromModel ? "model" : "fallback" );
	Log( "release", extra );

#ifndef CLIENT_DLL
	CBasePlayer *pl = m_pLayer->GetWeaponEntity()->m_pPlayer;
	const tf_grenade::Def *d = Def();
	if( pl && d )
	{
		pl->SetAnimation( PLAYER_ATTACK1 );	// the third-person throw gesture
		TF_ThrowPlayerGrenade( pl, *d, d->fuseSeconds, "throw" );
	}
#endif
}

GrenadeRole CGrenadeWeaponContext::GrenadeHolsterRole() const
{
	return m_state == State::Armed || m_state == State::PinReturning ? GrenadeRole::HolsterPulledPin : GrenadeRole::Holster;
}

float CGrenadeWeaponContext::PinSeatTime()
{
	const studiohdr_t *hdr = m_pLayer->GetViewModelHeader();
	const int seq = GrenadeAnim( GrenadeRole::HolsterPulledPin );
	const float fps = seq >= 0 ? tf_shoot_anim::SequenceFps( hdr, seq ) : -1.0f;
	if( fps <= 0.0f )
		return FallbackPinSeatTime();
	float t = (float)PinSeatFrame() / fps;
	const float len = tf_shoot_anim::SequenceLength( hdr, seq );
	if( len >= 0.0f && t > len )
		t = len;
	return t;
}

void CGrenadeWeaponContext::OnGrenadeHolsterStart()
{
	if( m_state != State::Armed )
		return;
	m_state = State::PinReturning;
	m_flPhaseLeft = PinSeatTime();
	char extra[48];
	sprintf_s( extra, sizeof( extra ), "seat=%.4f", m_flPhaseLeft );
	Log( "pin-return", extra );
}

bool CGrenadeWeaponContext::ReleaseForDeath()
{
#ifndef CLIENT_DLL
	if( !IsPinOut())
		return false;
	CBasePlayer *pl = m_pLayer->GetWeaponEntity()->m_pPlayer;
	const tf_grenade::Def *d = Def();
	if( !pl || !d )
		return false;
	const int idx = PrimaryAmmoIndex();
	const int before = Count();
	if( idx > 0 && before > 0 )
		m_pLayer->SetPlayerAmmo( idx, before - 1 );
	m_state = State::Idle;
	TF_ReleaseDeadPlayerGrenade( pl, *d, d->fuseSeconds );
	return true;
#else
	return false;
#endif
}

void CGrenadeWeaponContext::ServerRetire( bool selectPending )
{
#ifndef CLIENT_DLL
	CBasePlayerWeapon *weapon = m_pLayer->GetWeaponEntity();
	CBasePlayer *pl = weapon ? weapon->m_pPlayer : nullptr;
	if( !pl )
		return;
	m_state = State::Idle;
	TF_RetireGrenadeWeapon( pl, weapon, selectPending );
#endif
}

void CGrenadeWeaponContext::WriteNetExtra( WeaponNetExtra &out ) const
{
	out.iuser3 = tf_grenade::PackNet( m_state ) | ( m_fSwitchDeferred ? kDeferredBit : 0 );
	out.fuser2 = m_flPhaseLeft > 0.0f ? m_flPhaseLeft : 0.0f;
}

void CGrenadeWeaponContext::ReadNetExtra( const WeaponNetExtra &in )
{
	m_state = tf_grenade::NetState( in.iuser3 & ( kDeferredBit - 1 ));
	m_fSwitchDeferred = ( in.iuser3 & kDeferredBit ) != 0;
	m_flPhaseLeft = in.fuser2;
}
