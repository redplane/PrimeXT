/*
tf_shield_weapon.cpp - Tactical Force P15az.5: CBasePlayerShield (see tf_shield_weapon.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_shield_weapon.h"
#include "weapons/tf_weapon_anim.h"
#include "weapons/tf_weapon_registry.h"
#include <utility>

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
#endif

using tf_weapon_anim::ShieldRole;

CBasePlayerShield::CBasePlayerShield( std::unique_ptr<IWeaponLayer> &&layer, int damageReduction, bool bashable ) :
	CBaseWeaponContext( std::move( layer ), tf_trigger::kSemiOnly ),
	m_iDamageReduction( damageReduction < 0 ? 0 : ( damageReduction > kMaxDamageReduction ? kMaxDamageReduction : damageReduction )),
	m_fBashable( bashable )
{
	m_iClip = WEAPON_NOCLIP;	// no magazine
	m_iDefaultAmmo = 0;		// no ammo of any kind
}

int CBasePlayerShield::FillShieldItemInfo( ItemInfo *p, const char *classname, int position, int weight ) const
{
	p->pszName = classname;
	p->pszAmmo1 = NULL;
	p->iMaxAmmo1 = -1;
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = WEAPON_NOCLIP;
	p->iSlot = 0;			// Primary slot, key 1
	p->iPosition = position;
	p->iFlags = ITEM_FLAG_SELECTONEMPTY | ITEM_FLAG_NOAUTORELOAD | ITEM_FLAG_NOAUTOSWITCHEMPTY;
	p->iId = m_iId;
	p->iWeight = weight;
	return 1;
}

bool CBasePlayerShield::ShieldDeploy()
{
	if( !DefaultDeploy( const_cast<char *>( ViewModel() ), const_cast<char *>( WorldModel() ), tf_weapon_anim::kFromShieldSet, const_cast<char *>( HoldExtension() )))
		return false;
	m_iClip = WEAPON_NOCLIP;
	return true;
}

void CBasePlayerShield::PrimaryAttack()
{
	// a shield that cannot bash does nothing at all: no animation, no sound, no dry click (the press is still a press for the weapon-used latch of the player)
	if( m_fBashable )
		Bash();
}

void CBasePlayerShield::SendIdle()
{
	int seq = -1;
	bool fromModel = false;
	const float len = ShieldAnimLength( ShieldRole::Idle, &seq, &fromModel );
	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting() ) + ( len > 1.0f ? len : 60.0f );	// a looping idle is sent again at its end
	if( seq >= 0 )
		SendWeaponAnim( seq );
}

void CBasePlayerShield::WeaponIdle()
{
	if( m_flTimeWeaponIdle > m_pLayer->GetWeaponTimeBase( UsePredicting() ))
		return;
	SendIdle();
}
