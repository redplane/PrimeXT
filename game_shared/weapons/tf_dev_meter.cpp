/*
tf_dev_meter.cpp - Tactical Force P15ae: weapon_meter, the DEV-ONLY measuring tool (see tf_dev_meter.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "weapons/tf_dev_meter.h"
#include "weapons/tf_semiauto.h"
#include "weapons/tf_reload.h"
#include <utility>

#ifndef CLIENT_DLL
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "weapons.h"
#include "nodes.h"
#include "player.h"
#endif

#ifndef CLIENT_DLL
static int g_serverClicks = 0;
int TF_Meter_ServerClicks( void ) { return g_serverClicks; }
#endif

CMeterWeaponContext::CMeterWeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) :
	CScopedWeaponContext( std::move( layer ), tf_reload::kDefaultCanChamberRound, false, METER_TRIGGER_MODES )	// no magazine: the chamber rule never applies, so the default stays (TestChamberRule needs no exception)
{
	m_iId = WEAPON_TF_METER;
}

int CMeterWeaponContext::GetItemInfo( ItemInfo *p ) const
{
	p->pszName = CLASSNAME_STR( METER_CLASSNAME );
	p->pszAmmo1 = NULL;
	p->iMaxAmmo1 = -1;
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = WEAPON_NOCLIP;
	p->iSlot = METER_SLOT;
	p->iPosition = METER_POSITION;
	p->iFlags = ITEM_FLAG_SELECTONEMPTY | ITEM_FLAG_NOAUTORELOAD | ITEM_FLAG_NOAUTOSWITCHEMPTY;
	p->iId = m_iId;
	p->iWeight = 0;
	return 1;
}

bool CMeterWeaponContext::Deploy()
{
	if( !DefaultDeploy( METER_V_MODEL, METER_P_MODEL, tf_weapon_anim::kFromSet, METER_HOLD_EXT ))
		return false;
	ScopedDeploy();
	return true;
}

void CMeterWeaponContext::PrimaryAttack()
{
	m_fTriggerLatched = tf_semiauto::NextTriggerLatch( m_fTriggerLatched, true, true );
	m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( METER_CLICK_INTERVAL );
#ifdef CLIENT_DLL
	if( m_pLayer->ShouldRunFuncs())
		TF_Meter_Click();	// once per click: a re-run prediction pass of the same command does not count again
#else
	g_serverClicks++;
	ALERT( at_aiconsole, "TFMETER click side=server n=%d\n", g_serverClicks );
#endif
}

void CMeterWeaponContext::WeaponIdle()
{
	NamedWeaponIdle();
}

float CMeterWeaponContext::FallbackAnimLength( tf_weapon_anim::Role r ) const
{
	using tf_weapon_anim::Role;
	switch( r )
	{
	case Role::Draw: case Role::DrawEmpty:
		return AR10_DRAW_ANIM_TIME;
	case Role::DrawInitial:
		return AR10_DRAW_INITIAL_ANIM_TIME;
	default:
		return 0.0f;
	}
}

#endif // TF_DEV_TESTS
