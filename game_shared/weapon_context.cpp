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
#include "weapons/tf_gun_weapon.h"
#ifndef CLIENT_DLL
#include "tf_spectate.h"	// P15ca.15
#endif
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

CBaseWeaponContext::CBaseWeaponContext(std::unique_ptr<IWeaponLayer> &&layer, tf_trigger::ModeDef triggerModes) :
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
	m_fSwitchLatched(0),
	m_usTriggerSwitch(0),
	m_triggerDef(triggerModes),
	m_iTriggerMode(triggerModes.defaultMode)
{
	m_usTriggerSwitch = m_pLayer->PrecacheEvent( TF_WEAPON_EVENT( "firemode" ));	// P12o: the switch click (every weapon)
}

// P15az.4: the chamber and shell flags are gun properties; a knife, grenade, C4 or shield never chambers a round and never ejects a shell
bool CBaseWeaponContext::CanChamberRound() const
{
	const CBasePlayerGun *gun = AsGun();
	return gun && gun->CanChamberRound();
}

bool CBaseWeaponContext::EjectsShells() const
{
	const CBasePlayerGun *gun = AsGun();
	return gun && gun->EjectsShells();
}

void CBaseWeaponContext::SendAccuracyMessageRaw( const tf_accuracy::AccuracyState &s, float lastSpread, int opticCode, int flags )
{
#ifndef CLIENT_DLL
	// The client does not predict (cl_lw 0): tell it the accuracy state so the readout and P10b still work. P15dg.2 layout: weapon id, deficit x100, shots,
	// last spread x10000, age x1000, crouch idle x1000, the optic item code, flags (bit 0 = zoomed for accuracy).
	CBasePlayer *player = m_pLayer->GetWeaponEntity()->m_pPlayer;
	if( ENGINE_CANSKIP( player->edict() ))
		return;
	MESSAGE_BEGIN( MSG_ONE_UNRELIABLE, gmsgTFAccuracy, NULL, player->pev );
		WRITE_BYTE( m_iId );
		WRITE_SHORT( (int)floorf( s.deficit * 100.0f + 0.5f ));
		WRITE_BYTE( s.shots );
		WRITE_SHORT( (int)floorf( lastSpread * 10000.0f + 0.5f ));
		WRITE_SHORT( (int)floorf( s.age * 1000.0f + 0.5f ));
		WRITE_SHORT( (int)floorf( s.crouchIdle * 1000.0f + 0.5f ));
		WRITE_BYTE( opticCode );
		WRITE_BYTE( flags );
	MESSAGE_END();
#endif
}

void CBaseWeaponContext::NotifyNonGunDeployed()
{
	// not a bullet weapon: still tell a non-predicting client which weapon is active
	const tf_accuracy::AccuracyState none = { 0.0f, 0.0f, 0, 0.0f };
	SendAccuracyMessageRaw( none, 0.0f, 0, 0 );
}

void CBaseWeaponContext::PlaybackFireEvent( WeaponEventParams &params )
{
	params.bparam2 = tf_shells::EncodeEventFlag( EjectsShells());	// P11h: reserved for the shell flag

	if( m_pLayer->ShouldRunFuncs() )
		m_pLayer->PlaybackWeaponEvent( params );
}

CBaseWeaponContext::~CBaseWeaponContext()
{
}

void CBaseWeaponContext::ItemPostFrame()
{
	ItemPostFrameBegin();	// P11o: per-weapon hook, a no-op for every weapon but the AWP

	// P15az.4: the gun-only state is reached through the gun base; a weapon that is not a gun has no burst, no queued reload and no shoot-animation block
	CBasePlayerGun *gun = AsGun();
	if( gun )
		gun->StepBurst();	// P12o step 1b: the running burst

	if ((m_fInReload) && m_pLayer->GetPlayerNextAttackTime() <= m_pLayer->GetWeaponTimeBase(false))
	{
		// complete the reload.
		if( gun )
			gun->CompleteReload();	// P11f: the same arithmetic as when the reload started (the clip does not change in between), with the chamber rule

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
		if (reloadHeld && gun)
			gun->QueueReloadAfterShot();
	}
	else if ( reloadHeld || ( gun && gun->m_fReloadQueued && gun->ReloadAnimOver() ))
	{
		// reload when reload is pressed, or if no buttons are down and weapon is empty.
		// P12i: no reload during the shoot animation. An earlier request is queued and starts by itself when the animation has finished.
		// (a weapon that is not a gun has no shoot animation block and no queue: the animation is always over)
		const bool animOver = !gun || gun->ReloadAnimOver();
		const tf_reload_gate::Out out = tf_reload_gate::Decide( { reloadHeld, gun && gun->m_fReloadQueued != 0, animOver, m_fInReload != 0 } );
		if (gun)
		{
			gun->m_fReloadQueued = out.queued ? 1 : 0;
			if (out.newlyQueued)
			{
				char detail[48];
				sprintf_s( detail, sizeof( detail ), "left=%.3f", gun->m_flShootAnimEnd );
				gun->ReloadQLog( "queued", detail );
			}
		}
		if (out.startReload)
		{
			const bool wasReloading = m_fInReload || m_fInSpecialReload;
			Reload();
			if (out.fromQueue && gun)
			{
				const bool began = !wasReloading && ( m_fInReload || m_fInSpecialReload );
				char detail[96];
				sprintf_s( detail, sizeof( detail ), "late=%.3f clip=%d reserve=%d", -gun->m_flShootAnimEnd, gun->Clip(), gun->ReserveAmmo() );
				gun->ReloadQLog( began ? "start" : "nothing", detail );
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
		in.animOver = !gun || gun->ReloadAnimOver();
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
			if ( gun && !wasReloading && ( m_fInReload || m_fInSpecialReload ))
				gun->ReloadQLog( "auto" );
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
	if( CBasePlayerGun *gun = AsGun() )
		gun->OnHolstered();		// P12o, P12i A8/A9, accuracy reset: no burst round, queued reload, shoot-animation block or accuracy state carries over (switch, drop, give, death)
	m_fEmptyHoldLogged = FALSE;		// P15k
	m_fInReload = FALSE; // cancel any reload in progress.
	EndReloadPose( "cancel" );		// P13g: switch, drop, death or give: the reload gesture ends at once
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
	player->pev->weaponmodel = ( szWeaponModel && szWeaponModel[0] ) ? MAKE_STRING(szWeaponModel) : iStringNull;	// P15ci.2: "" = no third-person model (a zombie's hand)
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
	else if( iAnim == tf_weapon_anim::kFromShieldSet )
	{
		// P15az.5: the shield set's draw (no draw_initial: the first draw is draw); the wait before the shield can be used is the animation's length
		int seq = -1;
		bool fromModel = false;
		drawLen = ShieldAnimLength( tf_weapon_anim::ShieldRole::Draw, &seq, &fromModel );
		idleDue = drawLen;
		SendWeaponAnim( seq >= 0 ? seq : 0, body );
		m_fDrawnBefore = 1;
		char line[160];
		sprintf_s( line, sizeof( line ), "TFSHIELD draw w=%s seq=%d len=%.4f src=%s", WeaponLogName(), seq, drawLen, fromModel ? "model" : "fallback" );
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
	m_fSwitchLatched = 0;
	m_fEmptyHoldLogged = FALSE;		// P15k
	if( CBasePlayerGun *gun = AsGun() )
		gun->OnDeployed();		// P12o, P12i A8/A9, accuracy reset: a redeployed weapon carries no burst, queue, block or accuracy state
	else
		NotifyNonGunDeployed();		// no accuracy state; the client is still told which weapon is active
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
	tf_spectate::MirrorWeaponAnim( player, iAnim, m_pLayer->GetWeaponBodygroup() );	// P15ca.15: his first-person spectators play it too

	if ( UsePredicting() && ENGINE_CANSKIP( player->edict() ) )
	{
		// P15ca.2: a switch the server made on its own (the last grenade retired, a drop's auto-select, a loadout change) is never predicted by the client,
		// and its desync corrector only replays an animation whose index differs from the last one played (throw 2 -> draw 2: nothing). Tell the owner.
		if( !player->TF_AnimToOwner() )
			return;
		ALERT( at_aiconsole, "TFWANIM to-owner player=%d seq=%d\n", player->entindex(), iAnim );
#ifdef TF_DEV_TESTS
		s_weaponAnimsToOwner++;
#endif
	}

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
int CBaseWeaponContext::s_weaponAnimsToOwner = 0;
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
const char *CBaseWeaponContext::pszAmmo1() const	{ return CBaseWeaponContext::ItemInfoArray[ m_iId ].pszAmmo1; }
int CBaseWeaponContext::iMaxAmmo1() const		{ return CBaseWeaponContext::ItemInfoArray[ m_iId ].iMaxAmmo1; }
const char *CBaseWeaponContext::pszAmmo2() const	{ return CBaseWeaponContext::ItemInfoArray[ m_iId ].pszAmmo2; }
int	CBaseWeaponContext::iMaxAmmo2() const		{ return CBaseWeaponContext::ItemInfoArray[ m_iId ].iMaxAmmo2; }
const char *CBaseWeaponContext::pszName() 		{ return CBaseWeaponContext::ItemInfoArray[ m_iId ].pszName; }
int	CBaseWeaponContext::iMaxClip() const			{ return CBaseWeaponContext::ItemInfoArray[ m_iId ].iMaxClip; }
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

tf_trigger::IdleIn CBaseWeaponContext::GetIdleIn()
{
	tf_trigger::IdleIn in;
	in.inReload = m_fInReload != 0;
	in.inSpecialReload = m_fInSpecialReload != 0;
	CBasePlayerGun *gun = AsGun();
	in.burstLeft = gun ? gun->m_iBurstLeft : 0;
	// the player next attack is a countdown (the same test as the ItemPostFrame gates on both sides: server m_flNextAttack > 0, client nextAttack <= 0).
	// NOT compared with GetWeaponTimeBase( false ): that is the absolute time, which would make the test always true.
	in.playerReady = m_pLayer->GetPlayerNextAttackTime() <= 0.0f;
	in.primaryReady = CanAttack( m_flNextPrimaryAttack );
	in.secondaryReady = CanAttack( m_flNextSecondaryAttack );
	in.shootAnimOver = !gun || gun->ShootAnimOver();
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

bool CBaseWeaponContext::UsesShieldAnims() const
{
	const tf_weapon_registry::WeaponEntry *row = tf_weapon_registry::FindById( m_iId );
	return row && row->shieldAnims;
}

const tf_weapon_anim::ShieldAnimSet &CBaseWeaponContext::ShieldAnims()
{
	const studiohdr_t *hdr = m_pLayer->GetViewModelHeader();
	if( !m_shieldSetValid || hdr != m_shieldSetHdr )
	{
		m_shieldSet = tf_weapon_anim::ResolveShield( hdr );
		m_shieldSetHdr = hdr;
		m_shieldSetValid = true;
		char missing[160], line[220];
		tf_weapon_anim::ShieldMissingLabels( tf_weapon_anim::ShieldMissingMask( m_shieldSet ), missing, sizeof( missing ));
		sprintf_s( line, sizeof( line ), "TFSHIELD set w=%s model=%s missing=%s", WeaponLogName(), hdr ? "read" : "unknown", hdr ? missing : "all" );
		NamedLog( line );
	}
	return m_shieldSet;
}

int CBaseWeaponContext::ShieldAnim( tf_weapon_anim::ShieldRole r )
{
	return ShieldAnims().seq[(int)r];
}

float CBaseWeaponContext::ShieldAnimLength( tf_weapon_anim::ShieldRole r, int *seqOut, bool *fromModel )
{
	const int seq = ShieldAnim( r );
	if( seqOut )
		*seqOut = seq;
	const float len = seq >= 0 ? m_pLayer->GetViewModelSequenceLength( seq ) : -1.0f;
	if( fromModel )
		*fromModel = len >= 0.0f;
	return len >= 0.0f ? len : FallbackShieldAnimLength( r );
}

float CBaseWeaponContext::HolsterLength()
{
	if( UsesShieldAnims() )
	{
		// P15az.5: the shield holster; a model with no holster switches at once
		if( ShieldAnim( tf_weapon_anim::ShieldRole::Holster ) < 0 )
			return 0.0f;
		const float slen = ShieldAnimLength( tf_weapon_anim::ShieldRole::Holster );
		return slen > 0.0f ? slen : 0.0f;
	}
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

	if( UsesShieldAnims() )
	{
		int sseq = -1;
		bool sfromModel = false;
		ShieldAnimLength( tf_weapon_anim::ShieldRole::Holster, &sseq, &sfromModel );
		SendWeaponAnim( sseq );
		m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting() ) + len + 60.0f;	// nothing idles during the holster
		char sline[200];
		sprintf_s( sline, sizeof( sline ), "TFSHIELD holster w=%s seq=%d len=%.4f src=%s", WeaponLogName(), sseq, len, sfromModel ? "model" : "fallback" );
		NamedLog( sline );
		return true;
	}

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

	if( CBasePlayerGun *gun = AsGun() )
	{
		gun->EndBurst( "holster" );
		gun->CancelQueuedReload( "holster" );
		gun->m_flShootAnimEnd = -0.001f;
	}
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
