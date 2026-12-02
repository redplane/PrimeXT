/*
c4.cpp - Tactical Force P15d: the C4 weapon context (see c4.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "c4.h"
#include <utility>

#ifdef CLIENT_DLL
#else
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "weapons.h"
#include "nodes.h"
#include "player.h"
#include "tf_bomb.h"
#endif

CC4WeaponContext::CC4WeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) :
	CBaseWeaponContext( std::move( layer ), false, false, C4_TRIGGER_MODES )
{
	m_iId = WEAPON_C4;
	m_iClip = WEAPON_NOCLIP;	// no magazine: the base class would auto-reload a clip of 0
	m_iDefaultAmmo = 0;
	// sustained-fire accuracy: the C4 fires no shot, so the per-shot drop never applies (the defaults, no SetSustainedAccuracy call, no SustainedFor row)
}

int CC4WeaponContext::GetItemInfo( ItemInfo *p ) const
{
	p->pszName = CLASSNAME_STR( C4_CLASSNAME );
	p->pszAmmo1 = NULL;
	p->iMaxAmmo1 = -1;
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = WEAPON_NOCLIP;
	p->iSlot = 4;		// Equipment slot, key 5
	p->iPosition = 0;
	p->iFlags = ITEM_FLAG_SELECTONEMPTY | ITEM_FLAG_NOAUTORELOAD | ITEM_FLAG_NOAUTOSWITCHEMPTY | ITEM_FLAG_LIMITINWORLD | ITEM_FLAG_EXHAUSTIBLE;	// CS: LIMITINWORLD | EXHAUSTIBLE
	p->iId = m_iId;
	p->iWeight = C4_WEIGHT;
	return 1;
}

bool CC4WeaponContext::Deploy()
{
	if( !DefaultDeploy( C4_V_MODEL, C4_P_MODEL, C4_DRAW, C4_HOLD_EXT ))
		return false;

	m_iClip = WEAPON_NOCLIP;
	m_pLayer->SetPlayerNextAttackTime( m_pLayer->GetWeaponTimeBase( UsePredicting()) + C4_DEPLOY_DELAY );
	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting()) + m_pLayer->GetRandomFloat( m_pLayer->GetRandomSeed(), C4_IDLE_MIN, C4_IDLE_MAX );
	return true;
}

void CC4WeaponContext::PrimaryAttack()
{
	// Planting is decided by the server (the bomb-site test needs server state; the client only plays deploy and idle, design D2).
	// P15e: the start of the arming, or the refusal text ("C4 must be planted at a bomb site", next attack +1.0 s, [RGD] wpn_c4.cpp:126-131).
#ifndef CLIENT_DLL
	CBasePlayerWeapon *weapon = m_pLayer->GetWeaponEntity();
	tf_bomb::PlantStep( weapon->m_pPlayer, weapon );
#endif
}

void CC4WeaponContext::ItemPostFrameBegin()
{
#ifndef CLIENT_DLL
	CBasePlayerWeapon *weapon = m_pLayer->GetWeaponEntity();
	if( weapon && weapon->m_pPlayer && weapon->m_pPlayer->m_tfPlant.arming )
		tf_bomb::PlantStep( weapon->m_pPlayer, weapon );
#endif
}

void CC4WeaponContext::Holster()
{
#ifndef CLIENT_DLL
	CBasePlayerWeapon *weapon = m_pLayer->GetWeaponEntity();
	if( weapon && weapon->m_pPlayer )
		tf_bomb::PlantAbort( weapon->m_pPlayer, "holstered" );
#endif
	CBaseWeaponContext::Holster();
}

void CC4WeaponContext::DelayAttack( float seconds )
{
	m_flNextPrimaryAttack = m_pLayer->GetWeaponTimeBase( UsePredicting()) + seconds;
}

void CC4WeaponContext::DelayIdle( float seconds )
{
	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting()) + seconds;
}

void CC4WeaponContext::WeaponIdle()
{
	if( m_flTimeWeaponIdle > m_pLayer->GetWeaponTimeBase( UsePredicting()))
		return;

	SendWeaponAnim( C4_IDLE );
	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting()) + m_pLayer->GetRandomFloat( m_pLayer->GetRandomSeed(), C4_IDLE_MIN, C4_IDLE_MAX );
}
