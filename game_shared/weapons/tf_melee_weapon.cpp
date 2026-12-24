/*
tf_melee_weapon.cpp - Tactical Force P15as: CPlayerBaseMelee (see tf_melee_weapon.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_melee_weapon.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_shoot_anim.h"
#include "weapons/tf_speed.h"
#include "tf_zombie_class.h"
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
	CBaseWeaponContext( std::move( layer ), tf_trigger::kSemiOnly ),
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
	m_flReverseLen = 0.0f;
	m_flStabReleaseLen = 0.0f;
	m_fStabResolved = true;
	m_flStabPrevElapsed = 0.0f;
	if( !DefaultDeploy( const_cast<char *>( ViewModel() ), const_cast<char *>( WorldModel() ), tf_weapon_anim::kFromMeleeSet, const_cast<char *>( HoldExtension() )))
		return false;
	m_iClip = WEAPON_NOCLIP;
#ifndef CLIENT_DLL
	const tf_melee::Def *d = Def();
	CBasePlayerWeapon *weapon = m_pLayer->GetWeaponEntity();
	if( d && weapon && weapon->m_pPlayer )
	{
		bool inSkill = false;
		const tf_zombie_class::Def *zd = tf_zombie_class::FromPhysKey( m_pLayer->GetOwnerPhysValue( tf_speed::kZombiePhysKey ), inSkill );	// P15ci.2: a zombie's own draw sound
		char soundFile[128];
		snprintf( soundFile, sizeof( soundFile ), "sound/%s", zd ? zd->handDeploy : "" );
		EMIT_SOUND( ENT( weapon->m_pPlayer->pev ), CHAN_ITEM, ( zd && m_pLayer->ModelFileExists( soundFile )) ? zd->handDeploy : d->deploySound, 1.0f, ATTN_NORM );
	}
#endif
	return true;
}

void CPlayerBaseMelee::CancelStab( const char *why )
{
	const bool stabbing = m_state != State::Idle;
	if( stabbing )
	{
		char extra[48];
		sprintf_s( extra, sizeof( extra ), "why=%s state=%s", why, tf_melee::StateName( m_state ));
		Log( "stab cancel", extra );
	}
	m_state = State::Idle;
	m_flPhaseLeft = 0.0f;
	m_fStabResolved = true;
	m_fAttack2Latched = true;	// secondary attack must be released before the next stab
}

void CPlayerBaseMelee::OnMeleeHolsterStart()
{
	if( m_state == State::Thrust && m_flPhaseLeft <= 0.0f )
	{
		BackToIdle( "thrust" );	// the thrust was over: the switch was just due
		return;
	}
	if( m_state != State::Idle )
		CancelStab( "holster" );	// from the hold (or a wind-up that just ended): no damage
}

void CPlayerBaseMelee::Holster()
{
	if( m_state != State::Idle || m_flSlashAnimLeft > 0.0f )
		Log( "reset", "why=holster" );	// the slash or the stab in progress is gone: no damage after the weapon left the hand
	if( m_state != State::Idle )
		CancelStab( "holster" );
	m_state = State::Idle;
	m_flPhaseLeft = 0.0f;
	m_flSlashAnimLeft = 0.0f;
	m_fSwitchDeferred = false;
	m_fAttack2Latched = false;
	m_fStabResolved = true;
	CBaseWeaponContext::Holster();
}

void CPlayerBaseMelee::SendIdle()
{
	int seq = -1;
	bool fromModel = false;
	const float len = MeleeAnimLength( MeleeRole::Idle, &seq, &fromModel );
	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting() ) + ( len > 1.0f ? len : 60.0f );	// a looping idle is sent again at its end
	if( seq >= 0 )
		SendWeaponAnim( seq );
}

void CPlayerBaseMelee::WeaponIdle()
{
	if( m_state != State::Idle || m_flTimeWeaponIdle > m_pLayer->GetWeaponTimeBase( UsePredicting() ))
		return;
	SendIdle();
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
	const State stateBefore = m_state;
	m_state = out.state;
	m_fAttack2Latched = out.attack2Latched;

	const float phaseLeftBefore = m_flPhaseLeft;
	switch( out.action )
	{
	case Action::Slash:
		DoSlash();
		break;
	case Action::StartWindup:
		StartWindup();
		break;
	case Action::EnterHold:
		m_flPhaseLeft = 0.0f;
		Log( "stab hold" );
		break;
	case Action::StartReverse:
		StartReverse( phaseLeftBefore );
		break;
	case Action::StartThrust:
		StartThrust();
		break;
	case Action::BackToIdle:
		BackToIdle( stateBefore == State::Thrust ? "thrust" : "cancel" );
		break;
	case Action::None:
		break;
	}
#ifndef CLIENT_DLL
	if( m_state == State::Thrust )
		ProbeStab();
#endif
}

float CPlayerBaseMelee::StabFps( tf_weapon_anim::MeleeRole r )
{
	const tf_melee::Def *d = Def();
	const float fps = tf_shoot_anim::SequenceFps( m_pLayer->GetViewModelHeader(), MeleeAnim( r ));
	return fps > 0.0f ? fps : ( d ? d->stabFps : 35.0f );
}

void CPlayerBaseMelee::StartWindup()
{
	int seq = -1;
	bool fromModel = false;
	const float len = MeleeAnimLength( MeleeRole::StabStart, &seq, &fromModel );
	SendWeaponAnim( seq >= 0 ? seq : 0 );
	m_flPhaseLeft = len;
	m_flSlashAnimLeft = 0.0f;	// a slash that was still playing is cut by the wind-up
	m_flReverseLen = 0.0f;
	m_flStabReleaseLen = 0.0f;
	m_fStabResolved = true;
	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting() ) + len + 60.0f;	// nothing idles during the stab
	char extra[96];
	sprintf_s( extra, sizeof( extra ), "seq=%d len=%.4f src=%s", seq, len, fromModel ? "model" : "fallback" );
	Log( "stab windup", extra );
}

void CPlayerBaseMelee::StartReverse( float phaseLeftAtRelease )
{
	const float windupLen = MeleeAnimLength( MeleeRole::StabStart );
	m_flReverseLen = tf_melee::ReverseLength( windupLen, phaseLeftAtRelease );
	m_flPhaseLeft = m_flReverseLen;	// nothing is sent: the client sets the frame of stab_start itself (ViewFrameOverride)
	const float fps = StabFps( MeleeRole::StabStart );
	char extra[96];
	sprintf_s( extra, sizeof( extra ), "reverse=%.4f frame=%.1f", m_flReverseLen, m_flReverseLen * fps );
	Log( "stab cancel", extra );
}

void CPlayerBaseMelee::StartThrust()
{
	int seq = -1;
	bool fromModel = false;
	const float len = MeleeAnimLength( MeleeRole::StabRelease, &seq, &fromModel );
	SendWeaponAnim( seq >= 0 ? seq : 0 );
	m_flPhaseLeft = len;
	m_flStabReleaseLen = len;
	m_flReverseLen = 0.0f;
	m_fStabResolved = false;
	m_flStabPrevElapsed = 0.0f;
	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting() ) + len + 60.0f;
	char extra[96];
	sprintf_s( extra, sizeof( extra ), "seq=%d len=%.4f src=%s", seq, len, fromModel ? "model" : "fallback" );
	Log( "stab thrust", extra );
#ifndef CLIENT_DLL
	CBasePlayerWeapon *weapon = m_pLayer->GetWeaponEntity();
	if( weapon && weapon->m_pPlayer )
	{
		weapon->m_pPlayer->SetAnimation( PLAYER_ATTACK1 );	// the third-person thrust (ref_shoot_knife)
		if( const tf_melee::Def *d = Def())
			tf_player_melee::StabSwing( weapon->m_pPlayer, *d, WeaponLogName());	// P15ce.4: every stab is heard, hit or miss
	}
#endif
}

void CPlayerBaseMelee::BackToIdle( const char *why )
{
	const float now = m_pLayer->GetWeaponTimeBase( UsePredicting() );
	m_state = State::Idle;
	m_flPhaseLeft = 0.0f;
	m_fStabResolved = true;
	m_flNextPrimaryAttack = m_flNextSecondaryAttack = now;	// ready: the knife can slash or stab again
	SendIdle();
	char extra[48];
	sprintf_s( extra, sizeof( extra ), "why=%s", why );
	Log( "stab end", extra );
}

void CPlayerBaseMelee::ProbeStab()
{
#ifndef CLIENT_DLL
	if( m_fStabResolved )
		return;
	const tf_melee::Def *d = Def();
	CBasePlayerWeapon *weapon = m_pLayer->GetWeaponEntity();
	CBasePlayer *pl = weapon ? weapon->m_pPlayer : nullptr;
	if( !d || !pl )
	{
		m_fStabResolved = true;
		return;
	}
	const float fps = StabFps( MeleeRole::StabRelease );
	const float elapsed = m_flStabReleaseLen - ( m_flPhaseLeft > 0.0f ? m_flPhaseLeft : 0.0f );
	if( elapsed < tf_melee::FrameTime( d->thrustStartFrame, fps ))
		return;		// the hold pose: the blade has not started
	if( elapsed > tf_melee::FrameTime( d->thrustEndFrame, fps ))
	{
		// the window passed with nothing touched: the blade is on its way back
		tf_player_melee::StabMiss( pl, *d, WeaponLogName(), elapsed );
		m_fStabResolved = true;
		return;
	}
	if( tf_player_melee::Stab( pl, *d, elapsed, m_flStabPrevElapsed, fps, WeaponLogName() ))
		m_fStabResolved = true;
	m_flStabPrevElapsed = elapsed;
#endif
}

bool CPlayerBaseMelee::ViewFrameOverride( float &frame, int &numFrames )
{
	if( m_state != State::Reverse || !Def() )
		return false;
	const float fps = StabFps( MeleeRole::StabStart );
	const float len = MeleeAnimLength( MeleeRole::StabStart );
	numFrames = (int)( len * fps + 0.5f ) + 1;
	if( numFrames < 2 )
		return false;
	frame = tf_melee::ReverseFrame( m_flPhaseLeft, fps, numFrames );
	return true;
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
