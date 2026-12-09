/*
weapon_context.cpp - part of weapons implementation common for client & server
Copyright (C) 2024 SNMetamorph

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#include "weapon_context.h"
#include "weapons/tf_semiauto.h"
#include "weapons/tf_carry.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_weapon_assets.h"
#include "weapons/tf_player_anim.h"
#include "weapons/tf_empty_weapon.h"
#include <cmath>
#include <utility>

#ifdef CLIENT_DLL
#include "const.h"
#include "hud.h"
#include "utils.h"
#include "event_api.h"
#include "event_args.h"
#else
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "monsters.h"
#include "weapons.h"
#include "nodes.h"
#include "soundent.h"
#include "decals.h"
#include "gamerules.h"
#include "user_messages.h"
#endif

static void TriggerLog( CBaseWeaponContext *ctx, const char *line );

ItemInfo CBaseWeaponContext::ItemInfoArray[ MAX_WEAPONS ];
AmmoInfo CBaseWeaponContext::AmmoInfoArray[ MAX_AMMO_SLOTS ];

CBaseWeaponContext::CBaseWeaponContext(std::unique_ptr<IWeaponLayer> &&layer, bool canChamberRound, bool ejectsShells, tf_trigger::ModeDef triggerModes) :
	m_pLayer(std::move(layer)),
	m_fFireOnEmpty(false),
	m_fTriggerLatched(0),
	m_fInReload(false),
	m_fInSpecialReload(false),
	m_flNextPrimaryAttack(0.0f),
	m_flNextSecondaryAttack(0.0f),
	m_flPrevPrimaryAttack(0.0f),
	m_flLastFireTime(0.0f),
	m_flPumpTime(0.0f),
	m_flTimeWeaponIdle(0.0f),
	m_iClientClip(0),
	m_iClientWeaponState(0),
	m_iClip(0),
	m_iDefaultAmmo(0),
	m_iPlayEmptySound(false),
	m_iPrimaryAmmoType(0),
	m_iSecondaryAmmoType(0),
	m_iId(-1),
	m_accuracy{ 0.9f, 0, tf_accuracy::kAgeCap },
	m_flLastShotSpread(0.0f),
	m_uShotCounter(0),
	m_lastShotMode(tf_accuracy::FireMode::Primary),
	m_iBurstLeft(0),
	m_flBurstNext(-0.001f),
	m_flBurstSpread(0.0f),
	m_fSwitchLatched(0),
	m_usTriggerSwitch(0),
	m_flShootAnimEnd(-0.001f),
	m_fReloadQueued(0),
	m_triggerDef(triggerModes),
	m_fEjectsShells(ejectsShells),
	m_fCanChamberRound(canChamberRound),
	m_iTriggerMode(triggerModes.defaultMode)
{
	m_shotLog.pending = false;
	m_usTriggerSwitch = m_pLayer->PrecacheEvent( TF_WEAPON_EVENT( "firemode" ));	// P12o: the switch click (every weapon)
}

void CBaseWeaponContext::PlaybackFireEvent( WeaponEventParams &params )
{
	params.bparam2 = tf_shells::EncodeEventFlag( m_fEjectsShells );	// P11h: reserved for the shell flag

	if( m_pLayer->ShouldRunFuncs() )
		m_pLayer->PlaybackWeaponEvent( params );
}

CBaseWeaponContext::~CBaseWeaponContext()
{
}

void CBaseWeaponContext::ItemPostFrame()
{
	ItemPostFrameBegin();	// P11o: per-weapon hook, a no-op for every weapon but the AWP

	// P12o step 1b: the running burst. One round per command at most (the gap is measured from the previous round's frame).
	switch( tf_trigger::NextBurstStep( m_iBurstLeft, tf_reload_gate::Due( m_flBurstNext ), m_iClip ))
	{
	case tf_trigger::BurstStep::Fire:
	{
		const float late = -m_flBurstNext;
		FireBurstRound();
		--m_iBurstLeft;
		m_flBurstNext = m_iBurstLeft > 0 ? m_pLayer->GetWeaponTimeBase( UsePredicting() ) + m_triggerDef.burst.laterGap : -0.001f;
		char line[96];
		sprintf_s( line, sizeof( line ), "TFBURST round w=%s left=%d late=%.3f", WeaponLogName(), m_iBurstLeft, late );
		TriggerLog( this, line );
		if( m_iBurstLeft == 0 )
		{
			sprintf_s( line, sizeof( line ), "TFBURST done w=%s", WeaponLogName() );
			TriggerLog( this, line );
		}
		break;
	}
	case tf_trigger::BurstStep::EndEmpty:
		EndBurst( "empty" );	// no dry click (CS weapons.cpp FireRemaining)
		break;
	case tf_trigger::BurstStep::Wait:
		break;
	}

	if ((m_fInReload) && m_pLayer->GetPlayerNextAttackTime() <= m_pLayer->GetWeaponTimeBase(false))
	{
		// complete the reload. 
		// P11f: the same arithmetic as when the reload started (the clip does not change in between), with the chamber rule
		int j = tf_reload::RoundsToLoad( iMaxClip(), m_fCanChamberRound, m_iClip, m_pLayer->GetPlayerAmmo(m_iPrimaryAmmoType) );
#ifndef CLIENT_DLL
		ALERT( at_aiconsole, "TFRELOAD done clip=%d reserve=%d\n", m_iClip + j, m_pLayer->GetPlayerAmmo(m_iPrimaryAmmoType) - j );
#endif

		// Add them to the clip
		m_iClip += j;
		m_pLayer->SetPlayerAmmo( m_iPrimaryAmmoType,  m_pLayer->GetPlayerAmmo(m_iPrimaryAmmoType) - j );

		m_fInReload = FALSE;
		if( UsesNamedAnims())
			m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase(UsePredicting());	// P15p: the idle pose (idle, now that the magazine is full) shows at once
	}

	if (!m_pLayer->CheckPlayerButtonFlag(IN_ATTACK))
	{
		m_flLastFireTime = 0.0f;
		m_fTriggerLatched = tf_semiauto::NextTriggerLatch( m_fTriggerLatched, false, false );	// P11c: released, so the next press may fire (semi-auto)
	}

	// P12i: R held with a clip and no reload running (a reload that is waiting for the shoot animation is decided by tf_reload_gate)
	const bool reloadHeld = m_pLayer->CheckPlayerButtonFlag(IN_RELOAD) && iMaxClip() != WEAPON_NOCLIP && !m_fInReload;

	if (m_pLayer->CheckPlayerButtonFlag(IN_ATTACK2) && CanAttack(m_flNextSecondaryAttack))
	{
		if ( pszAmmo2() && !m_pLayer->GetPlayerAmmo(SecondaryAmmoIndex()) )
		{
			m_fFireOnEmpty = TRUE;
		}

		SecondaryAttack();
		m_pLayer->ClearPlayerButtonFlag(IN_ATTACK2);
	}
	else if (tf_trigger::ShouldFire(GetTriggerMode(), m_pLayer->CheckPlayerButtonFlag(IN_ATTACK), m_fTriggerLatched, CanAttack(m_flNextPrimaryAttack)))
	{
		if ( (m_iClip == 0 && pszAmmo1()) || (iMaxClip() == -1 && !m_pLayer->GetPlayerAmmo(PrimaryAmmoIndex())) )
		{
			m_fFireOnEmpty = TRUE;
		}

		PrimaryAttack();
		// P12i: Semi latches after every attack (one shot per click, for every weapon). Full-Auto keeps what the weapon code latched (a dry click)
		m_fTriggerLatched = tf_trigger::LatchAfterAttack( GetTriggerMode(), m_fTriggerLatched );

		// R held in the very frame of the shot: queued (the animation has just started). A dry click starts no animation, so nothing is queued there.
		if (reloadHeld && !ReloadAnimOver())
		{
			const tf_reload_gate::Out out = tf_reload_gate::Decide( { true, m_fReloadQueued != 0, false, m_fInReload != 0 } );
			m_fReloadQueued = out.queued ? 1 : 0;
			if (out.newlyQueued)
			{
				char detail[48];
				sprintf_s( detail, sizeof( detail ), "left=%.3f", m_flShootAnimEnd );
				ReloadQLog( "queued", detail );
			}
		}
	}
	else if ( reloadHeld || ( m_fReloadQueued && ReloadAnimOver() ))
	{
		// reload when reload is pressed, or if no buttons are down and weapon is empty.
		// P12i: no reload during the shoot animation. An earlier request is queued and starts by itself when the animation has finished.
		const bool animOver = ReloadAnimOver();
		const tf_reload_gate::Out out = tf_reload_gate::Decide( { reloadHeld, m_fReloadQueued != 0, animOver, m_fInReload != 0 } );
		m_fReloadQueued = out.queued ? 1 : 0;
		if (out.newlyQueued)
		{
			char detail[48];
			sprintf_s( detail, sizeof( detail ), "left=%.3f", m_flShootAnimEnd );
			ReloadQLog( "queued", detail );
		}
		if (out.startReload)
		{
			const bool wasReloading = m_fInReload || m_fInSpecialReload;
			Reload();
			if (out.fromQueue)
			{
				const bool began = !wasReloading && ( m_fInReload || m_fInSpecialReload );
				char detail[96];
				sprintf_s( detail, sizeof( detail ), "late=%.3f clip=%d reserve=%d", -m_flShootAnimEnd, m_iClip, m_pLayer->GetPlayerAmmo(m_iPrimaryAmmoType) );
				ReloadQLog( began ? "start" : "nothing", detail );
			}
		}
	}
	else if ( !(m_pLayer->CheckPlayerButtonFlag(IN_ATTACK|IN_ATTACK2) ) )
	{
		// no fire buttons down

		m_fFireOnEmpty = FALSE;
		if( m_iClip > 0 )
			m_fEmptyHoldLogged = FALSE;	// P15k: a new empty spell logs again

		// P15k: an empty weapon is switched away from or reloaded by itself only when its owner is a bot (tf_empty_weapon::Decide);
		// a player keeps it in hand and reloads by hand. The same code runs under CHalfLifeRules and CHalfLifeMultiplay.
		tf_empty_weapon::In in;
#ifdef CLIENT_DLL	// the client is not responsible for changing weapons
		in.serverSide = false;
#else
		in.serverSide = true;
#endif
		in.useable = IsUseable();
		in.cycleOver = m_flNextPrimaryAttack < m_pLayer->GetWeaponTimeBase(UsePredicting());
		in.animOver = ReloadAnimOver();
		in.clip = m_iClip;
		in.noAutoSwitchFlag = ( iFlags() & ITEM_FLAG_NOAUTOSWITCHEMPTY ) != 0;
		in.noAutoReloadFlag = ( iFlags() & ITEM_FLAG_NOAUTORELOAD ) != 0;
		in.policy = m_pLayer->GetOwnerEmptyWeaponPolicy();
		switch( tf_empty_weapon::Decide( in ))
		{
		case tf_empty_weapon::Action::Switch:
#ifndef CLIENT_DLL
			// weapon isn't useable, switch. GetNextBestWeapon does weapon switching
			if ( g_pGameRules->GetNextBestWeapon( m_pLayer->GetWeaponEntity()->m_pPlayer, m_pLayer->GetWeaponEntity() ))
			{
				ALERT( at_aiconsole, "TFEMPTY auto-switch w=%s owner=bot\n", WeaponLogName() );
				m_flNextPrimaryAttack = m_pLayer->GetWeaponTimeBase(UsePredicting()) + 0.3;
				return;
			}
#endif
			break;
		case tf_empty_weapon::Action::Reload:
		{
			// weapon is useable. Reload if empty and weapon has waited as long as it has to after firing
			// P12i A10: the automatic reload of an empty weapon waits for the last-round shoot animation as well
			const bool wasReloading = m_fInReload || m_fInSpecialReload;
			Reload();
			if ( !wasReloading && ( m_fInReload || m_fInSpecialReload ))
				ReloadQLog( "auto" );
			return;
		}
		case tf_empty_weapon::Action::HoldEmpty:
#ifndef CLIENT_DLL
			if( !m_fEmptyHoldLogged && !m_fInReload && !m_fInSpecialReload )	// not while a reload runs
			{
				m_fEmptyHoldLogged = TRUE;
				ALERT( at_aiconsole, "TFEMPTY hold w=%s clip=%d reserve=%d owner=player reason=%s\n", WeaponLogName(), m_iClip,
					m_pLayer->GetPlayerAmmo( m_iPrimaryAmmoType ), in.useable ? "no-auto-reload" : "no-auto-switch" );
			}
#endif
			break;
		case tf_empty_weapon::Action::Idle:
			break;
		}

		WeaponIdle( );
		return;
	}
	
	// catch all
	if ( ShouldWeaponIdle() )
	{
		WeaponIdle();
	}
}

void CBaseWeaponContext::Holster()
{ 
	EndBurst( "holster" );		// P12o: the remaining rounds are never fired (switch, drop, give, death)
	CancelQueuedReload( "holster" );	// P12i A8: any weapon change, drop, death or give cancels a queued reload (switching away and back too)
	m_flShootAnimEnd = -0.001f;		// P12i A9: the shoot animation is gone, no block carries over
	m_fEmptyHoldLogged = FALSE;		// P15k
	m_fInReload = FALSE; // cancel any reload in progress.
	EndReloadPose( "cancel" );		// P13g: switch, drop, death or give: the reload gesture ends at once
	ResetAccuracy( "holster", false );
	m_pLayer->DisablePlayerViewmodel();
#ifndef CLIENT_DLL
	m_pLayer->GetWeaponEntity()->m_pPlayer->pev->weaponmodel = 0;
#endif
}

//=========================================================
// IsUseable - this function determines whether or not a 
// weapon is useable by the player in its current state. 
// (does it have ammo loaded? do I have any ammo for the 
// weapon?, etc)
//=========================================================
bool CBaseWeaponContext :: IsUseable()
{
	if ( m_iClip <= 0 )
	{
		if ( m_pLayer->GetPlayerAmmo( PrimaryAmmoIndex() ) <= 0 && iMaxAmmo1() != -1 )			
		{
			// clip is empty (or nonexistant) and the player has no more ammo of this type. 
			return FALSE;
		}
	}

	return TRUE;
}

bool CBaseWeaponContext :: CanDeploy()
{
	BOOL bHasAmmo = 0;

	// P14p (Q3): a weapon flagged ITEM_FLAG_SELECTONEMPTY (every TF weapon) deploys with an empty magazine and no reserve
	if ( iFlags() & ITEM_FLAG_SELECTONEMPTY )
		return TRUE;

	if ( !pszAmmo1() )
	{
		// this weapon doesn't use ammo, can always deploy.
		return TRUE;
	}

	if ( pszAmmo1() )
	{
		bHasAmmo |= (m_pLayer->GetPlayerAmmo(m_iPrimaryAmmoType) != 0);
	}
	if ( pszAmmo2() )
	{
		bHasAmmo |= (m_pLayer->GetPlayerAmmo(m_iSecondaryAmmoType) != 0);
	}
	if (m_iClip > 0)
	{
		bHasAmmo |= 1;
	}
	if (!bHasAmmo)
	{
		return FALSE;
	}

	return TRUE;
}

bool CBaseWeaponContext :: DefaultDeploy( char *szViewModel, char *szWeaponModel, int iAnim, char *szAnimExt, int body )
{
	if (!CanDeploy( ))
		return FALSE;

#ifndef CLIENT_DLL
	CBasePlayer *player = m_pLayer->GetWeaponEntity()->m_pPlayer;
	player->pev->weaponmodel = MAKE_STRING(szWeaponModel);
	strcpy( player->m_szAnimExtention, szAnimExt );
#endif
	m_pLayer->SetPlayerViewmodel(szViewModel);
	float drawLen = 0.5f;
	float idleDue = 1.0f;
	if( iAnim == tf_weapon_anim::kFromSet )
	{
		// P15p: the role comes from the set (draw_initial the first time a player has the weapon, draw_empty when empty, else draw);
		// the wait before the drawn weapon can fire is the animation's length
		const tf_weapon_anim::Role role = tf_weapon_anim::DrawRole( IsAnimEmpty(), m_fDrawnBefore != 0 );
		int seq = -1;
		bool fromModel = false;
		drawLen = NamedAnimLength( role, &seq, &fromModel );
		idleDue = drawLen;
		SendWeaponAnim( seq >= 0 ? seq : 0, body );
		m_fDrawnBefore = 1;
		char line[160];
		sprintf_s( line, sizeof( line ), "TFWANIM draw w=%s role=%s seq=%d len=%.4f src=%s", WeaponLogName(), tf_weapon_anim::RoleLabel( role ), seq, drawLen, fromModel ? "model" : "fallback" );
		NamedLog( line );
	}
	else if( iAnim == tf_weapon_anim::kFromMeleeSet )
	{
		// P15as: the melee set's draw (no draw_initial: the first draw is draw); the wait before the weapon can be used is the animation's length
		int seq = -1;
		bool fromModel = false;
		drawLen = MeleeAnimLength( tf_weapon_anim::MeleeRole::Draw, &seq, &fromModel );
		idleDue = drawLen;
		SendWeaponAnim( seq >= 0 ? seq : 0, body );
		m_fDrawnBefore = 1;
		char line[160];
		sprintf_s( line, sizeof( line ), "TFMELEE draw w=%s seq=%d len=%.4f src=%s", WeaponLogName(), seq, drawLen, fromModel ? "model" : "fallback" );
		NamedLog( line );
	}
	else if( iAnim == tf_weapon_anim::kFromGrenadeSet )
	{
		// P15ac: the grenade set's draw; the wait before the grenade can be used is the animation's length
		int seq = -1;
		bool fromModel = false;
		drawLen = GrenadeAnimLength( tf_weapon_anim::GrenadeRole::Draw, &seq, &fromModel );
		idleDue = drawLen;
		SendWeaponAnim( seq >= 0 ? seq : 0, body );
		m_fDrawnBefore = 1;
		char line[160];
		sprintf_s( line, sizeof( line ), "TFGREN draw w=%s seq=%d len=%.4f src=%s", WeaponLogName(), seq, drawLen, fromModel ? "model" : "fallback" );
		NamedLog( line );
	}
	else
		SendWeaponAnim( iAnim, body );

	m_pLayer->SetPlayerNextAttackTime(m_pLayer->GetWeaponTimeBase(UsePredicting()) + drawLen);
	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase(UsePredicting()) + idleDue;
	m_flLastFireTime = 0.0f;
	EndBurst( "deploy" );			// P12o
	m_fSwitchLatched = 0;
	m_fEmptyHoldLogged = FALSE;		// P15k
	CancelQueuedReload( "deploy" );		// P12i A8/A9: a redeployed weapon carries no queue and no block
	m_flShootAnimEnd = -0.001f;
	ResetAccuracy( "deploy" );
	return TRUE;
}

const char *CBaseWeaponContext::PlayerAnimExtension( const char *deployExt ) const
{
	const tf_weapon_registry::WeaponEntry *entry = tf_weapon_registry::FindById( m_iId );
	const tf_player_anim::AnimSet *set = entry ? tf_player_anim::ForClass( entry->weaponClass ) : nullptr;
	const char *ext = tf_player_anim::Resolve( set, IsAimingScoped(), deployExt );
#ifdef TF_DEV_TESTS
	ext = tf_player_anim::ApplyDevHold( tf_player_anim::GetDevHold(), m_iId, IsAimingScoped(), ext );	// P14x
#endif
	return ext;
}

// P13g: the third-person reload pose (server only): it lasts `duration` seconds, as long as the reload
void CBaseWeaponContext::StartReloadPose( float duration )
{
#ifndef CLIENT_DLL
	const tf_weapon_registry::WeaponEntry *entry = tf_weapon_registry::FindById( m_iId );
	if( entry && !tf_player_anim::HasReloadPose( entry->weaponClass ))
		return;
	m_pLayer->GetWeaponEntity()->m_pPlayer->TF_StartReloadPose( duration, m_iId );
#endif
}

void CBaseWeaponContext::RetimeReloadPose( float remaining )
{
#ifndef CLIENT_DLL
	m_pLayer->GetWeaponEntity()->m_pPlayer->TF_RetimeReloadPose( remaining );
#endif
}

void CBaseWeaponContext::EndReloadPose( const char *why )
{
#ifndef CLIENT_DLL
	m_pLayer->GetWeaponEntity()->m_pPlayer->TF_EndReloadPose( why );
#endif
}

BOOL CBaseWeaponContext :: DefaultReload( int iClipSize, int iAnim, float fDelay, int body )
{
	// P11f: a reload starts only if it adds at least 1 round and there is reserve (the chamber adds 1 to a non-empty magazine)
	const int reserve = m_pLayer->GetPlayerAmmo(m_iPrimaryAmmoType);
	if (!tf_reload::CanReload( iClipSize, m_fCanChamberRound, m_iClip, reserve ))
		return FALSE;
#ifndef CLIENT_DLL
	ALERT( at_aiconsole, "TFRELOAD start clip=%d reserve=%d target=%d load=%d\n", m_iClip, reserve,
		tf_reload::ReloadTarget( iClipSize, m_fCanChamberRound, m_iClip ), tf_reload::RoundsToLoad( iClipSize, m_fCanChamberRound, m_iClip, reserve ));
#endif

	bool idleAtEnd = false;
	if( iAnim == tf_weapon_anim::kFromSet )
	{
		// P15p: reload, or reload_empty when the magazine is empty; the reload takes the animation's length (fDelay is the fallback)
		const tf_weapon_anim::Role role = tf_weapon_anim::ReloadRole( m_iClip <= 0 );
		int seq = -1;
		bool fromModel = false;
		const float len = NamedAnimLength( role, &seq, &fromModel );
		if( fromModel )
			fDelay = len;
		iAnim = seq >= 0 ? seq : 0;
		idleAtEnd = true;
		char line[160];
		sprintf_s( line, sizeof( line ), "TFWANIM reload w=%s role=%s seq=%d len=%.4f src=%s", WeaponLogName(), tf_weapon_anim::RoleLabel( role ), seq, fDelay, fromModel ? "model" : "fallback" );
		NamedLog( line );
	}

	m_pLayer->SetPlayerNextAttackTime(m_pLayer->GetWeaponTimeBase(UsePredicting()) + fDelay);

	//!!UNDONE -- reload sound goes here !!!
	SendWeaponAnim( iAnim, body );

	StartReloadPose( fDelay );	// P13g: every class plays its reload pose, timed to the reload

	m_fInReload = TRUE;
	ResetAccuracy( "reload" );

	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase(UsePredicting()) + ( idleAtEnd ? fDelay : 3 );
	return TRUE;
}

void CBaseWeaponContext::SendWeaponAnim( int iAnim, int body )
{
#ifdef TF_DEV_TESTS
	s_weaponAnimsSent++;
#endif
	m_pLayer->SetPlayerWeaponAnim(iAnim);

#ifdef CLIENT_DLL
	if (m_pLayer->ShouldRunFuncs()) {
		gEngfuncs.pfnWeaponAnim(iAnim, body);
	}
#else
	CBasePlayer *player = m_pLayer->GetWeaponEntity()->m_pPlayer;

	if ( UsePredicting() && ENGINE_CANSKIP( player->edict() ) )
		return;

	MESSAGE_BEGIN( MSG_ONE, SVC_WEAPONANIM, NULL, player->pev );
		WRITE_BYTE( iAnim );							// sequence number
		WRITE_BYTE( m_pLayer->GetWeaponBodygroup() );	// weaponmodel bodygroup.
	MESSAGE_END();
#endif
}

float CBaseWeaponContext::GetNextPrimaryAttackDelay(float delay)
{
	if (m_flLastFireTime <= (0.0f + FLT_EPSILON) || m_flNextPrimaryAttack <= (-1.0f + FLT_EPSILON))
 	{ 
 		// at this point, we are assuming that the client has stopped firing 
 		// and we are going to reset our book keeping variables. 
 		m_flLastFireTime = m_pLayer->GetTime(); // maybe we should use actual time instead of predicted? not obvious
 		m_flPrevPrimaryAttack = delay; 
 	} 

 	// calculate the time between this shot and the previous 
 	float flTimeBetweenFires = m_pLayer->GetTime() - m_flLastFireTime; 
 	float flCreep = 0.0f; 

	if (flTimeBetweenFires > 0.0f) {
		flCreep = flTimeBetweenFires - m_flPrevPrimaryAttack;
	}
 	 
 	m_flLastFireTime = m_pLayer->GetTime();		 
 	 
	// we need to remember what the m_flNextPrimaryAttack time is set to for each shot,
 	// store it as m_flPrevPrimaryAttack. 
 	float flNextAttack = m_pLayer->GetWeaponTimeBase(UsePredicting()) + delay - flCreep; 
 	m_flPrevPrimaryAttack = flNextAttack - m_pLayer->GetWeaponTimeBase(UsePredicting()); 
 	return flNextAttack; 
}

bool CBaseWeaponContext::CanAttack(float attack_time)
{
	return (static_cast<int>(std::floor(attack_time * 1000.0)) * 1000.0f) <= m_pLayer->GetWeaponTimeBase(UsePredicting());
}

#ifdef TF_DEV_TESTS
int CBaseWeaponContext::s_emptySoundsPlayed = 0;
int CBaseWeaponContext::s_weaponAnimsSent = 0;
#endif

bool CBaseWeaponContext :: PlayEmptySound()
{
	if (!PlaysEmptySound())
		return 0;	// a grenade: never (see PlaysEmptySound)
	if (m_iPlayEmptySound)
	{
#ifdef TF_DEV_TESTS
		s_emptySoundsPlayed++;
#endif
#ifdef CLIENT_DLL
		if (m_pLayer->ShouldRunFuncs()) {
			gEngfuncs.pfnPlaySoundByNameAtLocation((char *)EmptySound(), 0.8, m_pLayer->GetGunPosition());
		}
#else
		EMIT_SOUND(ENT(m_pLayer->GetWeaponEntity()->m_pPlayer->pev), CHAN_WEAPON, EmptySound(), 0.8, ATTN_NORM);
#endif
		m_iPlayEmptySound = 0;
		return 0;
	}
	return 0;
}

void CBaseWeaponContext :: ResetEmptySound()
{
	m_iPlayEmptySound = 1;
}

int CBaseWeaponContext::PrimaryAmmoIndex()
{
	return m_iPrimaryAmmoType;
}

int CBaseWeaponContext::SecondaryAmmoIndex()
{
	return -1;
}

int CBaseWeaponContext::iItemSlot()				{ return 0; }	// return 0 to MAX_ITEMS_SLOTS, used in hud
int	CBaseWeaponContext::iItemPosition() 		{ return CBaseWeaponContext::ItemInfoArray[ m_iId ].iPosition; }
const char *CBaseWeaponContext::pszAmmo1() 		{ return CBaseWeaponContext::ItemInfoArray[ m_iId ].pszAmmo1; }
int CBaseWeaponContext::iMaxAmmo1() 			{ return CBaseWeaponContext::ItemInfoArray[ m_iId ].iMaxAmmo1; }
const char *CBaseWeaponContext::pszAmmo2() 		{ return CBaseWeaponContext::ItemInfoArray[ m_iId ].pszAmmo2; }
int	CBaseWeaponContext::iMaxAmmo2() 			{ return CBaseWeaponContext::ItemInfoArray[ m_iId ].iMaxAmmo2; }
const char *CBaseWeaponContext::pszName() 		{ return CBaseWeaponContext::ItemInfoArray[ m_iId ].pszName; }
int	CBaseWeaponContext::iMaxClip() 				{ return CBaseWeaponContext::ItemInfoArray[ m_iId ].iMaxClip; }
int	CBaseWeaponContext::iWeight() 				{ return CBaseWeaponContext::ItemInfoArray[ m_iId ].iWeight; }
int CBaseWeaponContext::DefaultCarry() const { return tf_carry::DefaultCarryFor( m_iId ); }
int CBaseWeaponContext::iFlags() 				{ return CBaseWeaponContext::ItemInfoArray[ m_iId ].iFlags; }


//=========================================================
// Tactical Force P12i: firing modes, the shoot animation and the queued reload
//=========================================================
const char *CBaseWeaponContext::WeaponLogName() const
{
	static char fallback[24];
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( m_iId );
	if( e )
		return e->code;
	sprintf_s( fallback, sizeof( fallback ), "id%d", m_iId );
	return fallback;
}

void CBaseWeaponContext::ReloadQLog( const char *what, const char *detail )
{
	char line[256];
#ifdef CLIENT_DLL
	if( !m_pLayer->ShouldRunFuncs() )
		return;
	sprintf_s( line, sizeof( line ), "TFRELOADQ %s w=%s %s t=%.3f side=client\n", what, WeaponLogName(), detail, m_pLayer->GetTime() );
	gEngfuncs.Con_DPrintf( "%s", line );
#else
	CBasePlayerWeapon *ent = m_pLayer->GetWeaponEntity();
	sprintf_s( line, sizeof( line ), "TFRELOADQ %s w=%s %s t=%.3f side=server p=%d\n", what, WeaponLogName(), detail, m_pLayer->GetTime(),
		( ent && ent->m_pPlayer ) ? ent->m_pPlayer->entindex() : 0 );
	ALERT( at_aiconsole, "%s", line );
#endif
}

static void TriggerLog( CBaseWeaponContext *ctx, const char *line )
{
#ifdef CLIENT_DLL
	if( ctx->m_pLayer->ShouldRunFuncs() )
		gEngfuncs.Con_DPrintf( "%s side=client\n", line );
#else
	ALERT( at_aiconsole, "%s side=server\n", line );
#endif
}

bool CBaseWeaponContext::SetTriggerMode( int requested )
{
	bool accepted = false;
	const tf_trigger::TriggerMode before = m_iTriggerMode;
	m_iTriggerMode = tf_trigger::TrySet( m_triggerDef, m_iTriggerMode, requested, accepted );
	if( !accepted )
	{
		char line[160];
		sprintf_s( line, sizeof( line ), "TFTRIGGER refused w=%s requested=%d mask=%d current=%s", WeaponLogName(), requested, (int)m_triggerDef.supported,
			tf_trigger::ModeName( before ));
		TriggerLog( this, line );
	}
	return accepted;
}

void CBaseWeaponContext::ApplyTriggerModeState( int raw, bool warn )
{
	bool replaced = false;
	m_iTriggerMode = tf_trigger::FromState( m_triggerDef, raw, replaced );
	if( replaced && warn )
	{
		char line[160];
		sprintf_s( line, sizeof( line ), "TFTRIGGER replaced w=%s raw=%d default=%s source=state", WeaponLogName(), raw, tf_trigger::ModeName( m_triggerDef.defaultMode ));
		TriggerLog( this, line );
	}
}

//=========================================================
// Tactical Force P12o: Burst and the switch_fire_mode command
//=========================================================
void CBaseWeaponContext::StartBurst()
{
	const tf_trigger::BurstDef &b = m_triggerDef.burst;
	if( !tf_trigger::IsValidBurst( b ))
		return;
	m_iBurstLeft = b.rounds - 1;
	m_flBurstNext = m_pLayer->GetWeaponTimeBase( UsePredicting() ) + b.firstGap;
	m_flBurstSpread = tf_accuracy::Quantize( m_flPendingBurstSpread );
	m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( b.cycle );
	char line[96];
	sprintf_s( line, sizeof( line ), "TFBURST start w=%s left=%d spread=%.4f", WeaponLogName(), m_iBurstLeft, m_flBurstSpread );
	TriggerLog( this, line );
}

void CBaseWeaponContext::EndBurst( const char *reason )
{
	const bool wasRunning = m_iBurstLeft > 0;
	m_iBurstLeft = 0;
	m_flBurstNext = -0.001f;
	if( wasRunning )
	{
		char line[96];
		sprintf_s( line, sizeof( line ), "TFBURST end w=%s reason=%s", WeaponLogName(), reason );
		TriggerLog( this, line );
	}
}

tf_trigger::IdleIn CBaseWeaponContext::GetIdleIn()
{
	tf_trigger::IdleIn in;
	in.inReload = m_fInReload != 0;
	in.inSpecialReload = m_fInSpecialReload != 0;
	in.burstLeft = m_iBurstLeft;
	// the player next attack is a countdown (the same test as the ItemPostFrame gates on both sides: server m_flNextAttack > 0, client nextAttack <= 0).
	// NOT compared with GetWeaponTimeBase( false ): that is the absolute time, which would make the test always true.
	in.playerReady = m_pLayer->GetPlayerNextAttackTime() <= 0.0f;
	in.primaryReady = CanAttack( m_flNextPrimaryAttack );
	in.secondaryReady = CanAttack( m_flNextSecondaryAttack );
	in.shootAnimOver = ShootAnimOver();
	in.attackHeld = m_pLayer->CheckPlayerButtonFlag( IN_ATTACK );
	in.attack2Held = m_pLayer->CheckPlayerButtonFlag( IN_ATTACK2 );
	return in;
}

void CBaseWeaponContext::TriggerSwitchFrame()
{
	const tf_trigger::SwitchOut out = tf_trigger::DecideSwitch( m_triggerDef, m_iTriggerMode, m_pLayer->CheckPlayerButtonFlag( IN_ALT1 ), m_fSwitchLatched, GetIdleIn() );
	m_fSwitchLatched = out.latch;
	if( !out.press )
		return;

	char line[160];
	if( !out.switched )
	{
		// silent for the player (no sound, no text, no HUD change); developer 2 only
		sprintf_s( line, sizeof( line ), "TFTRIGGER switch-refused w=%s reason=%s", WeaponLogName(), tf_trigger::SwitchBlockName( out.block ));
		TriggerLog( this, line );
		return;
	}

	const tf_trigger::TriggerMode before = m_iTriggerMode;
	SetTriggerMode( out.mode );	// cannot fail: NextSupported only returns supported modes
	sprintf_s( line, sizeof( line ), "TFTRIGGER switch w=%s from=%s to=%s", WeaponLogName(), tf_trigger::ModeName( before ), tf_trigger::ModeName( m_iTriggerMode ));
	TriggerLog( this, line );

	WeaponEventParams params;
	params.flags = WeaponEventFlags::NotHost;
	params.eventindex = m_usTriggerSwitch;
	params.delay = 0.0f;
	params.origin = m_pLayer->GetGunPosition();
	params.angles = m_pLayer->GetCameraOrientation().GetAngles();
	params.fparam1 = 0.0f;
	params.fparam2 = 0.0f;
	params.iparam1 = m_iTriggerMode;
	params.iparam2 = 0;
	params.bparam1 = 0;
	params.bparam2 = 0;	// not a fire event: no shell flag
	if( m_pLayer->ShouldRunFuncs() )
		m_pLayer->PlaybackWeaponEvent( params );
}

bool CBaseWeaponContext::ShootAnimOver()
{
	return tf_reload_gate::Due( m_flShootAnimEnd );
}

float CBaseWeaponContext::ShootAnimLength( int iAnim, bool *fromModel )
{
	const float len = m_pLayer->GetViewModelSequenceLength( iAnim );
	if( fromModel )
		*fromModel = len >= 0.0f;
	return len >= 0.0f ? len : FallbackShootAnimLength( iAnim );
}

void CBaseWeaponContext::SendShootAnim( int iAnim, int body )
{
	SendWeaponAnim( iAnim, body );

	bool fromModel = false;
	const float len = ShootAnimLength( iAnim, &fromModel );
	FinishShootAnim( iAnim, len, fromModel );
}

void CBaseWeaponContext::FinishShootAnim( int iAnim, float len, bool fromModel )
{
	m_flShootAnimEnd = m_pLayer->GetWeaponTimeBase( UsePredicting() ) + len;

	char line[160];
#ifdef CLIENT_DLL
	if( m_pLayer->ShouldRunFuncs() )
	{
		sprintf_s( line, sizeof( line ), "TFANIM shoot w=%s seq=%d len=%.4f src=%s t=%.3f side=client\n", WeaponLogName(), iAnim, len, fromModel ? "model" : "fallback", m_pLayer->GetTime() );
		gEngfuncs.Con_DPrintf( "%s", line );
	}
#else
	sprintf_s( line, sizeof( line ), "TFANIM shoot w=%s seq=%d len=%.4f src=%s t=%.3f side=server p=%d\n", WeaponLogName(), iAnim, len, fromModel ? "model" : "fallback", m_pLayer->GetTime(),
		m_pLayer->GetWeaponEntity()->m_pPlayer->entindex() );
	ALERT( at_aiconsole, "%s", line );
#endif
	if( m_fReloadQueued )	// A8: a shot does not cancel the queue, it moves it to the end of its own animation
	{
		char detail[48];
		sprintf_s( detail, sizeof( detail ), "left=%.3f", m_flShootAnimEnd );
		ReloadQLog( "moved", detail );
	}
}

int CBaseWeaponContext::LastShotAnim() const
{
	const tf_weapon_registry::WeaponEntry *row = tf_weapon_registry::FindById( m_iId );
	return row ? row->lastShotAnim : -1;
}

void CBaseWeaponContext::CancelQueuedReload( const char *reason )
{
	if( !m_fReloadQueued )
		return;
	m_fReloadQueued = 0;
	char detail[48];
	sprintf_s( detail, sizeof( detail ), "reason=%s", reason );
	ReloadQLog( "cancel", detail );
}

//=========================================================
// Tactical Force P10a: accuracy model glue (the model itself is tf_accuracy.cpp, shared and pure)
//=========================================================
const tf_accuracy::Profile *CBaseWeaponContext::AccuracyProfile() const
{
	return tf_accuracy::GetProfile( m_iId );
}

void CBaseWeaponContext::SetSustainedAccuracy( float minAccuracy, float drop, float stableTime, float burstDrop )
{
	const tf_accuracy::Sustained su = tf_accuracy::MakeSustained( minAccuracy, drop, stableTime, burstDrop );
	m_flMinAccuracy = su.minAccuracy;
	m_flAccuracyDrop = su.drop;
	m_flAccuracyBurstDrop = su.burstDrop;
	m_flAccuracyStableTime = su.stableTime;
}

void CBaseWeaponContext::SetRateOfFireRange( int minRpm, int maxRpm )
{
	const tf_rate_of_fire::Range r = tf_rate_of_fire::MakeRange( minRpm, maxRpm );
	m_iMinRateOfFire = r.minRpm;
	m_iMaxRateOfFire = r.maxRpm;
}

bool CBaseWeaponContext::PickRateOfFire( int roll, const char *why, bool forced )
{
	const tf_rate_of_fire::Range r = RateOfFireRange();
	if( !tf_rate_of_fire::NeedsPick( r, m_iRateOfFire ))
		return false;
	m_iRateOfFire = tf_rate_of_fire::Pick( r, roll );
#ifndef CLIENT_DLL
	CBasePlayerWeapon *ent = m_pLayer->GetWeaponEntity();
	ALERT( at_aiconsole, "TFROF pick w=%s rpm=%d interval=%.4f range=%d-%d src=%s why=%s ent=%d p=%d side=server\n", WeaponLogName(), m_iRateOfFire,
		tf_rate_of_fire::IntervalFor( m_iRateOfFire ), r.minRpm, r.maxRpm, forced ? "forced" : "random", why ? why : "?",
		ent ? ent->entindex() : 0, ( ent && ent->m_pPlayer ) ? ent->m_pPlayer->entindex() : 0 );
#endif
	return true;
}

void CBaseWeaponContext::ApplyRateOfFireState( int raw )
{
	const int v = tf_rate_of_fire::FromState( RateOfFireRange(), raw );
#ifdef CLIENT_DLL
	if( v != m_iRateOfFire && m_pLayer->ShouldRunFuncs())
		gEngfuncs.Con_DPrintf( "TFROF net w=%s rpm=%d->%d side=client\n", WeaponLogName(), m_iRateOfFire, v );
#endif
	m_iRateOfFire = v;
}

tf_accuracy::Sustained CBaseWeaponContext::GetSustained() const
{
	tf_accuracy::Sustained su = tf_accuracy::kDefaultSustained;
	su.minAccuracy = m_flMinAccuracy;
	su.drop = m_flAccuracyDrop;
	su.burstDrop = m_flAccuracyBurstDrop;
	su.stableTime = m_flAccuracyStableTime;
	return su;
}

tf_accuracy::Sustained CBaseWeaponContext::GetSustainedActive() const
{
	tf_accuracy::Sustained su = GetSustained();
	if( GetTriggerMode() == tf_trigger::kBurst )
		su.drop = su.burstDrop;	// P12y: per-mode drop; only a weapon that overrides burstDrop differs
	return su;
}

tf_accuracy::Movement CBaseWeaponContext::GetAccuracyMovement()
{
	tf_accuracy::Movement mv;
	const int flags = m_pLayer->GetPlayerFlags();
	const Vector vel = m_pLayer->GetPlayerVelocity();
	mv.onGround = ( flags & FL_ONGROUND ) != 0;
	mv.ducking = ( flags & FL_DUCKING ) != 0;
	mv.speed2D = sqrtf( vel.x * vel.x + vel.y * vel.y );
	return mv;
}

static bool SpreadLogEnabled( void )
{
#ifdef CLIENT_DLL
	return gEngfuncs.pfnGetCvarFloat( "tf_spread_debug" ) != 0.0f;
#else
	return CVAR_GET_FLOAT( "tf_spread_log" ) != 0.0f;
#endif
}

static void SpreadLogPrint( const char *line )
{
#ifdef CLIENT_DLL
	gEngfuncs.Con_Printf( "%s", line );
#else
	ALERT( at_console, "%s", line );
#endif
}

bool CBaseWeaponContext::SpreadLogOn()
{
	return SpreadLogEnabled();
}

void CBaseWeaponContext::SpreadLogLine( const char *line )
{
	SpreadLogPrint( line );
}

#ifndef CLIENT_DLL
// The client does not predict (cl_lw 0): tell it the accuracy state so the readout and P10b still work.
static void SendAccuracyMessage( CBasePlayer *player, int weaponId, const tf_accuracy::State &s, float lastSpread )
{
	if( ENGINE_CANSKIP( player->edict() ))
		return;
	MESSAGE_BEGIN( MSG_ONE_UNRELIABLE, gmsgTFAccuracy, NULL, player->pev );
		WRITE_BYTE( weaponId );
		WRITE_SHORT( (int)floorf( s.accuracy * 1000.0f + 0.5f ));
		WRITE_BYTE( s.shots );
		WRITE_SHORT( (int)floorf( lastSpread * 10000.0f + 0.5f ));
		WRITE_SHORT( (int)floorf( s.age * 1000.0f + 0.5f ));	// P12g: the settle clock (0 to 10000)
		WRITE_SHORT( (int)floorf( s.sustained * 100.0f + 0.5f ));	// P12u: the sustained-fire accuracy (0 to 10000)
	MESSAGE_END();
}
#endif

float CBaseWeaponContext::ConsumeShotSpread( tf_accuracy::FireMode mode )
{
	const tf_accuracy::Profile *p = AccuracyProfile();
	if( !p )
		return 0.0f;

	const tf_accuracy::Movement mv = GetAccuracyMovement();
	m_shotLog.before = m_accuracy;
	m_shotLog.mv = mv;
	m_shotLog.pending = m_pLayer->ShouldRunFuncs() && SpreadLogEnabled();

	const tf_accuracy::Sustained su = GetSustainedActive();
	float spread = tf_accuracy::ConsumeShot( *p, mode, m_accuracy, mv, &su );	// P12u: the sustained term, then the drop (once per trigger pull)
	// P12o: StartBurst reuses it. P12x: without the sustained term (the one thing that changes inside the burst): round k adds the term of the accuracy it is fired with
	m_flPendingBurstSpread = spread - tf_accuracy::SustainedSpread( su, m_shotLog.before.sustained );
	if( m_pLayer->ShouldRunFuncs() )
	{
		m_flLastShotSpread = spread;
		m_uShotCounter++;
		m_lastShotMode = mode;
	}
#ifndef CLIENT_DLL
	SendAccuracyMessage( m_pLayer->GetWeaponEntity()->m_pPlayer, m_iId, m_accuracy, spread );
#endif
	return spread;
}

float CBaseWeaponContext::BurstRoundSpread()
{
	// P12w/P12x (human 2026-11-30): every round a burst fires is a shot for the sustained-fire accuracy, and a round is fired with the accuracy left by the
	// previous rounds: spread = the 1st round's spread without its sustained term + the term of the current accuracy, then the drop. So a FAMAS burst at 2 % per
	// shot goes 100 -> 98 -> 96, and rounds 2 and 3 spread wider (capped by the minimum accuracy, since the accuracy never goes below it). Only rounds actually
	// fired get here (an empty magazine ends the burst before FireBurstRound). The Rifle shots-fired counter and the kick still belong to the 1st round only.
	const tf_accuracy::Sustained su = GetSustainedActive();
	const float sustainedBefore = m_accuracy.sustained;
	const float spread = m_flBurstSpread + tf_accuracy::SustainedSpread( su, sustainedBefore );
	tf_accuracy::NoteSustainedShot( su, m_accuracy );
	if( m_pLayer->ShouldRunFuncs() )
	{
		m_flLastShotSpread = spread;	// a burst round counts as a shot for the crosshair (P10b)
		m_uShotCounter++;
		if( SpreadLogEnabled() )
		{
			char line[160];
#ifdef CLIENT_DLL
			sprintf_s( line, sizeof( line ), "TFSPREAD client p=0 w=%s burst-round spread=%.4f sust=%.2f\n", WeaponLogName(), spread, sustainedBefore );
#else
			sprintf_s( line, sizeof( line ), "TFSPREAD server p=%d w=%s burst-round spread=%.4f sust=%.2f\n", m_pLayer->GetWeaponEntity()->m_pPlayer->entindex(), WeaponLogName(), spread, sustainedBefore );
#endif
			SpreadLogPrint( line );
		}
	}
#ifndef CLIENT_DLL
	SendAccuracyMessage( m_pLayer->GetWeaponEntity()->m_pPlayer, m_iId, m_accuracy, spread );
#endif
	return spread;
}

void CBaseWeaponContext::NoteShotResult( const Vector &dir )
{
	if( !m_shotLog.pending )
		return;
	m_shotLog.pending = false;

	const tf_accuracy::Profile *p = AccuracyProfile();
	if( !p )
		return;

	char line[320];
#ifdef CLIENT_DLL
	const int player = 0;
	const char *side = "client";
#else
	const int player = m_pLayer->GetWeaponEntity()->m_pPlayer->entindex();
	const char *side = "server";
#endif
	if( p->kind == tf_accuracy::ProfileKind::Settle )
	{
		// P12g: A1 accuracy of the shot spread, the tier by the profile's own speed thresholds, and the settle before the shot
		sprintf_s( line, sizeof( line ), "TFSPREAD %s p=%d w=%s mode=%s tier=%s acc=%.3f shots=%d age=%.3f spread=%.4f dx=%.5f dy=%.5f speed=%.1f settle=%.3f sust=%.2f\n",
			side, player, p->csName, m_lastShotMode == tf_accuracy::FireMode::Secondary ? "sec" : "pri",
			tf_accuracy::TierNameFor( *p, m_shotLog.mv ), tf_accuracy::AccuracyFromSpread( m_flLastShotSpread ), m_shotLog.before.shots, m_shotLog.before.age,
			m_flLastShotSpread, dir.x, dir.y, m_shotLog.mv.speed2D, tf_accuracy::Settle( *p, m_shotLog.before ), m_shotLog.before.sustained );
		SpreadLogPrint( line );
		return;
	}
	sprintf_s( line, sizeof( line ), "TFSPREAD %s p=%d w=%s mode=%s tier=%s acc=%.3f shots=%d age=%.3f spread=%.4f dx=%.5f dy=%.5f speed=%.1f sust=%.2f\n",
		side, player, p->csName, m_lastShotMode == tf_accuracy::FireMode::Secondary ? "sec" : "pri",
		tf_accuracy::TierName( m_shotLog.mv ), m_shotLog.before.accuracy, m_shotLog.before.shots, m_shotLog.before.age,
		m_flLastShotSpread, dir.x, dir.y, m_shotLog.mv.speed2D, m_shotLog.before.sustained );
	SpreadLogPrint( line );
}

void CBaseWeaponContext::ResetAccuracy( const char *reason, bool notify )
{
	const tf_accuracy::Profile *p = AccuracyProfile();
	if( !p )
	{
#ifndef CLIENT_DLL
		// not a bullet weapon: still tell a non-predicting client which weapon is active
		if( notify )
		{
			tf_accuracy::State none = { 0.0f, 0, 0.0f };
			SendAccuracyMessage( m_pLayer->GetWeaponEntity()->m_pPlayer, m_iId, none, 0.0f );
		}
#endif
		return;
	}

	tf_accuracy::ResetState( *p, m_accuracy );
	m_flLastShotSpread = 0.0f;
	if( m_pLayer->ShouldRunFuncs() && SpreadLogEnabled() )
	{
		char line[160];
#ifdef CLIENT_DLL
		sprintf_s( line, sizeof( line ), "TFSPREAD client p=0 w=%s reset=%s\n", p->csName, reason );
#else
		sprintf_s( line, sizeof( line ), "TFSPREAD server p=%d w=%s reset=%s\n", m_pLayer->GetWeaponEntity()->m_pPlayer->entindex(), p->csName, reason );
#endif
		SpreadLogPrint( line );
	}
#ifndef CLIENT_DLL
	if( notify )
		SendAccuracyMessage( m_pLayer->GetWeaponEntity()->m_pPlayer, m_iId, m_accuracy, 0.0f );
#endif
}

//=========================================================
// Tactical Force P15p: the named 11-animation set (tf_weapon_anim.h), shared by the server and the predicting client
//=========================================================
bool CBaseWeaponContext::UsesNamedAnims() const
{
	const tf_weapon_registry::WeaponEntry *row = tf_weapon_registry::FindById( m_iId );
	return row && ( row->namedAnims || row->shotgunAnims );
}

bool CBaseWeaponContext::UsesShotgunAnims() const
{
	const tf_weapon_registry::WeaponEntry *row = tf_weapon_registry::FindById( m_iId );
	return row && row->shotgunAnims;
}

const tf_weapon_anim::ShotgunAnimSet &CBaseWeaponContext::ShotgunAnims()
{
	const studiohdr_t *hdr = m_pLayer->GetViewModelHeader();
	if( !m_shotgunSetValid || hdr != m_shotgunSetHdr )
	{
		m_shotgunSet = tf_weapon_anim::ResolveShotgun( hdr );
		m_shotgunSetHdr = hdr;
		m_shotgunSetValid = true;
		char missing[160], line[220];
		tf_weapon_anim::ShotgunMissingLabels( tf_weapon_anim::ShotgunMissingMask( m_shotgunSet ), missing, sizeof( missing ));
		sprintf_s( line, sizeof( line ), "TFWANIM shotgunset w=%s model=%s missing=%s", WeaponLogName(), hdr ? "read" : "unknown", hdr ? missing : "all" );
		NamedLog( line );
	}
	return m_shotgunSet;
}

int CBaseWeaponContext::ShotgunAnim( tf_weapon_anim::ShotgunRole r )
{
	return tf_weapon_anim::PickShotgun( ShotgunAnims(), r );
}

float CBaseWeaponContext::ShotgunAnimLength( tf_weapon_anim::ShotgunRole r, int *seqOut, bool *fromModel )
{
	const int seq = ShotgunAnim( r );
	if( seqOut )
		*seqOut = seq;
	const float len = seq >= 0 ? m_pLayer->GetViewModelSequenceLength( seq ) : -1.0f;
	if( fromModel )
		*fromModel = len >= 0.0f;
	return len >= 0.0f ? len : FallbackShotgunAnimLength( r );
}

bool CBaseWeaponContext::IsAnimEmpty() const
{
	if( m_iId < 0 || m_iId >= MAX_WEAPONS || ItemInfoArray[ m_iId ].iMaxClip == WEAPON_NOCLIP )
		return false;
	return m_iClip <= 0;
}

void CBaseWeaponContext::NamedLog( const char *line )
{
#ifdef CLIENT_DLL
	if( m_pLayer->ShouldRunFuncs() )
		gEngfuncs.Con_DPrintf( "%s side=client t=%.3f\n", line, m_pLayer->GetTime() );
#else
	ALERT( at_aiconsole, "%s side=server p=%d\n", line, m_pLayer->GetWeaponEntity()->m_pPlayer->entindex() );
#endif
}

const tf_weapon_anim::AnimSet &CBaseWeaponContext::NamedAnims()
{
	const studiohdr_t *hdr = m_pLayer->GetViewModelHeader();
	if( !m_animSetValid || hdr != m_animSetHdr )
	{
		m_animSet = tf_weapon_anim::Resolve( hdr );
		m_animSetHdr = hdr;
		m_animSetValid = true;
		char missing[160], line[220];
		uint32_t mask = tf_weapon_anim::MissingMask( m_animSet );
		if( UsesShotgunAnims() )
			mask &= ~tf_weapon_anim::kGunReloadMask;	// P15ai: a shotgun set has no reload / reload_empty (see the shotgunset line)
		tf_weapon_anim::MissingLabels( mask, missing, sizeof( missing ));
		sprintf_s( line, sizeof( line ), "TFWANIM set w=%s model=%s missing=%s", WeaponLogName(), hdr ? "read" : "unknown", hdr ? missing : "all" );
		NamedLog( line );
	}
	return m_animSet;
}

int CBaseWeaponContext::NamedAnim( tf_weapon_anim::Role r )
{
	return tf_weapon_anim::Pick( NamedAnims(), r );
}

float CBaseWeaponContext::NamedAnimLength( tf_weapon_anim::Role r, int *seqOut, bool *fromModel )
{
	const int seq = NamedAnim( r );
	if( seqOut )
		*seqOut = seq;
	const float len = seq >= 0 ? m_pLayer->GetViewModelSequenceLength( seq ) : -1.0f;
	if( fromModel )
		*fromModel = len >= 0.0f;
	return len >= 0.0f ? len : FallbackAnimLength( r );
}

int CBaseWeaponContext::SendNamedShootAnim( bool lastRound )
{
	const tf_weapon_anim::Role role = tf_weapon_anim::ShootRole( lastRound );
	int seq = -1;
	bool fromModel = false;
	const float len = NamedAnimLength( role, &seq, &fromModel );
	SendWeaponAnim( seq >= 0 ? seq : 0 );
	FinishShootAnim( seq, len, fromModel );
	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting() ) + len;	// the idle ( idle_empty after the last round ) follows the shot animation at once

	char line[160];
	sprintf_s( line, sizeof( line ), "TFWANIM shoot w=%s role=%s seq=%d len=%.4f src=%s", WeaponLogName(), tf_weapon_anim::RoleLabel( role ), seq, len, fromModel ? "model" : "fallback" );
	NamedLog( line );
	return seq;
}

void CBaseWeaponContext::NamedWeaponIdle()
{
	if( m_fInReload || m_flTimeWeaponIdle > m_pLayer->GetWeaponTimeBase( UsePredicting() ))
		return;

	const bool empty = IsAnimEmpty();
	const tf_weapon_anim::IdleAction action = tf_weapon_anim::IdleFor( empty, NamedAnims() );
	if( action.kind == tf_weapon_anim::IdleKind::Hold )
		return;	// no idle_empty in the model: the last-shot frame stays (P14i)

	const int seq = NamedAnim( action.role );
	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting() ) + 60.0f;
	if( seq < 0 )
		return;
	SendWeaponAnim( seq );
	char line[160];
	sprintf_s( line, sizeof( line ), "TFWANIM idle w=%s role=%s seq=%d len=0.0000 src=model", WeaponLogName(), tf_weapon_anim::RoleLabel( action.role ), seq );
	NamedLog( line );
}

bool CBaseWeaponContext::UsesGrenadeAnims() const
{
	const tf_weapon_registry::WeaponEntry *row = tf_weapon_registry::FindById( m_iId );
	return row && row->grenadeAnims;
}

const tf_weapon_anim::GrenadeAnimSet &CBaseWeaponContext::GrenadeAnims()
{
	const studiohdr_t *hdr = m_pLayer->GetViewModelHeader();
	if( !m_grenadeSetValid || hdr != m_grenadeSetHdr )
	{
		m_grenadeSet = tf_weapon_anim::ResolveGrenade( hdr );
		m_grenadeSetHdr = hdr;
		m_grenadeSetValid = true;
		char missing[160], line[220];
		tf_weapon_anim::GrenadeMissingLabels( tf_weapon_anim::GrenadeMissingMask( m_grenadeSet ), missing, sizeof( missing ));
		sprintf_s( line, sizeof( line ), "TFGREN set w=%s model=%s missing=%s", WeaponLogName(), hdr ? "read" : "unknown", hdr ? missing : "all" );
		NamedLog( line );
	}
	return m_grenadeSet;
}

int CBaseWeaponContext::GrenadeAnim( tf_weapon_anim::GrenadeRole r )
{
	return GrenadeAnims().seq[(int)r];
}

float CBaseWeaponContext::GrenadeAnimLength( tf_weapon_anim::GrenadeRole r, int *seqOut, bool *fromModel )
{
	const int seq = GrenadeAnim( r );
	if( seqOut )
		*seqOut = seq;
	const float len = seq >= 0 ? m_pLayer->GetViewModelSequenceLength( seq ) : -1.0f;
	if( fromModel )
		*fromModel = len >= 0.0f;
	return len >= 0.0f ? len : FallbackGrenadeAnimLength( r );
}

bool CBaseWeaponContext::UsesMeleeAnims() const
{
	const tf_weapon_registry::WeaponEntry *row = tf_weapon_registry::FindById( m_iId );
	return row && row->meleeAnims;
}

const tf_weapon_anim::MeleeAnimSet &CBaseWeaponContext::MeleeAnims()
{
	const studiohdr_t *hdr = m_pLayer->GetViewModelHeader();
	if( !m_meleeSetValid || hdr != m_meleeSetHdr )
	{
		m_meleeSet = tf_weapon_anim::ResolveMelee( hdr );
		m_meleeSetHdr = hdr;
		m_meleeSetValid = true;
		char missing[160], line[220];
		tf_weapon_anim::MeleeMissingLabels( tf_weapon_anim::MeleeMissingMask( m_meleeSet ), missing, sizeof( missing ));
		sprintf_s( line, sizeof( line ), "TFMELEE set w=%s model=%s missing=%s", WeaponLogName(), hdr ? "read" : "unknown", hdr ? missing : "all" );
		NamedLog( line );
	}
	return m_meleeSet;
}

int CBaseWeaponContext::MeleeAnim( tf_weapon_anim::MeleeRole r )
{
	return MeleeAnims().seq[(int)r];
}

float CBaseWeaponContext::MeleeAnimLength( tf_weapon_anim::MeleeRole r, int *seqOut, bool *fromModel )
{
	const int seq = MeleeAnim( r );
	if( seqOut )
		*seqOut = seq;
	const float len = seq >= 0 ? m_pLayer->GetViewModelSequenceLength( seq ) : -1.0f;
	if( fromModel )
		*fromModel = len >= 0.0f;
	return len >= 0.0f ? len : FallbackMeleeAnimLength( r );
}

float CBaseWeaponContext::HolsterLength()
{
	if( UsesMeleeAnims() )
	{
		// P15as: the melee holster; a model with no holster switches at once
		if( MeleeAnim( tf_weapon_anim::MeleeRole::Holster ) < 0 )
			return 0.0f;
		const float mlen = MeleeAnimLength( tf_weapon_anim::MeleeRole::Holster );
		return mlen > 0.0f ? mlen : 0.0f;
	}
	if( UsesGrenadeAnims() )
	{
		const tf_weapon_anim::GrenadeRole hrole = GrenadeHolsterRole();
		if( GrenadeAnim( hrole ) < 0 )
			return 0.0f;	// the model has no holster animation: switch at once
		const float glen = GrenadeAnimLength( hrole );
		return glen > 0.0f ? glen : 0.0f;
	}
	if( !UsesNamedAnims() )
		return 0.0f;
	const tf_weapon_anim::Role role = tf_weapon_anim::HolsterRole( IsAnimEmpty() );
	if( NamedAnim( role ) < 0 )
		return 0.0f;	// the model has no holster animation: switch at once (Q1)
	const float len = NamedAnimLength( role );
	return len > 0.0f ? len : 0.0f;
}

bool CBaseWeaponContext::StartHolster()
{
	const float len = HolsterLength();
	if( len <= 0.0f )
		return false;

	if( UsesMeleeAnims() )
	{
		int mseq = -1;
		bool mfromModel = false;
		MeleeAnimLength( tf_weapon_anim::MeleeRole::Holster, &mseq, &mfromModel );
		SendWeaponAnim( mseq );
		m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting() ) + len + 60.0f;	// nothing idles during the holster
		char mline[200];
		sprintf_s( mline, sizeof( mline ), "TFMELEE holster w=%s seq=%d len=%.4f src=%s", WeaponLogName(), mseq, len, mfromModel ? "model" : "fallback" );
		NamedLog( mline );
		OnMeleeHolsterStart();
		return true;
	}

	if( UsesGrenadeAnims() )
	{
		const tf_weapon_anim::GrenadeRole hrole = GrenadeHolsterRole();
		int gseq = -1;
		bool gfromModel = false;
		GrenadeAnimLength( hrole, &gseq, &gfromModel );
		SendWeaponAnim( gseq );
		m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting() ) + len + 60.0f;	// nothing idles during the holster
		char gline[200];
		sprintf_s( gline, sizeof( gline ), "TFGREN holster w=%s role=%s seq=%d len=%.4f src=%s", WeaponLogName(), tf_weapon_anim::GrenadeRoleLabel( hrole ), gseq, len, gfromModel ? "model" : "fallback" );
		NamedLog( gline );
		OnGrenadeHolsterStart();
		return true;
	}

	const tf_weapon_anim::Role role = tf_weapon_anim::HolsterRole( IsAnimEmpty() );
	int seq = -1;
	bool fromModel = false;
	NamedAnimLength( role, &seq, &fromModel );

	EndBurst( "holster" );
	CancelQueuedReload( "holster" );
	m_flShootAnimEnd = -0.001f;
	OnHolsterStart();				// P15ai: the weapon ends its own reload state (the shell-by-shell reload)
	if( m_fInReload )
	{
		m_fInReload = FALSE;			// a reload in progress is cancelled when the holster starts (as an instant switch does)
		EndReloadPose( "holster" );
	}
	SendWeaponAnim( seq );
	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting() ) + len + 60.0f;	// nothing idles during the holster

	char line[160];
	sprintf_s( line, sizeof( line ), "TFWANIM holster w=%s role=%s seq=%d len=%.4f src=%s", WeaponLogName(), tf_weapon_anim::RoleLabel( role ), seq, len, fromModel ? "model" : "fallback" );
	NamedLog( line );
	return true;
}
