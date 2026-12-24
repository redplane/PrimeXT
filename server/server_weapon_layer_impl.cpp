/*
server_weapon_layer_impl.cpp - part of server-side weapons predicting implementation
Copyright (C) 2025 SNMetamorph

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#include "weapons/tf_ballistics.h"
#include "weapons/tf_pellets.h"
#include "weapons/tf_shoot_anim.h"
#include "physcallback.h"
#include "server_weapon_layer_impl.h"
#include "tf_killcam_server.h"
#include "gamerules.h"
#include "game.h"
#include "tf_item_push_server.h"
#include "tf_bullets.h"
#include "tf_eye_server.h"
#include "tf_radar.h"

CServerWeaponLayerImpl::CServerWeaponLayerImpl(CBasePlayerWeapon *weaponEntity) :
	m_pWeapon(weaponEntity)
{
}

int CServerWeaponLayerImpl::GetWeaponBodygroup()
{
	return m_pWeapon->pev->body;
}

void CServerWeaponLayerImpl::SetWeaponBodygroup(int value)
{
	m_pWeapon->pev->body = value;
}

Vector CServerWeaponLayerImpl::GetGunPosition()
{
#ifdef TF_DEV_TESTS
	if( tf_eye_server::DevLogLevel() >= 2.0f )
		ALERT( at_console, "TFEYE gun side=server ofs=%g\n", m_pWeapon->m_pPlayer->pev->view_ofs.z );
#endif
	return m_pWeapon->m_pPlayer->GetAbsOrigin() + m_pWeapon->m_pPlayer->pev->view_ofs;
}

matrix3x3 CServerWeaponLayerImpl::GetCameraOrientation()
{
	CBasePlayer *player = m_pWeapon->m_pPlayer;
	return matrix3x3(player->pev->v_angle + player->pev->punchangle);
}

Vector CServerWeaponLayerImpl::GetViewAngles()
{
	return m_pWeapon->m_pPlayer->pev->v_angle;
}

Vector CServerWeaponLayerImpl::GetAutoaimVector(float delta)
{
	CBasePlayer *player = m_pWeapon->m_pPlayer;

	if (g_iSkillLevel == SKILL_HARD)
	{
		UTIL_MakeVectors( player->pev->v_angle + player->pev->punchangle );
		return gpGlobals->v_forward;
	}

	Vector vecSrc = GetGunPosition( );
	float flDist = 8192;

	// always use non-sticky autoaim
	// UNDONE: use sever variable to chose!
	if (1 || g_iSkillLevel == SKILL_MEDIUM)
	{
		player->m_vecAutoAim = Vector( 0, 0, 0 );
		// flDelta *= 0.5;
	}

	BOOL m_fOldTargeting = player->m_fOnTarget;
	Vector angles = player->AutoaimDeflection(vecSrc, flDist, delta );

	// update ontarget if changed
	if ( !g_pGameRules->AllowAutoTargetCrosshair() )
		player->m_fOnTarget = 0;
	else if (m_fOldTargeting != player->m_fOnTarget)
	{
		player->m_pActiveItem->UpdateItemInfo( );
	}

	if (angles.x > 180)
		angles.x -= 360;
	if (angles.x < -180)
		angles.x += 360;
	if (angles.y > 180)
		angles.y -= 360;
	if (angles.y < -180)
		angles.y += 360;

	if (angles.x > 25)
		angles.x = 25;
	if (angles.x < -25)
		angles.x = -25;
	if (angles.y > 12)
		angles.y = 12;
	if (angles.y < -12)
		angles.y = -12;


	// always use non-sticky autoaim
	// UNDONE: use sever variable to chose!
	if (0 || g_iSkillLevel == SKILL_EASY)
	{
		player->m_vecAutoAim = player->m_vecAutoAim * 0.67 + angles * 0.33;
	}
	else
	{
		player->m_vecAutoAim = angles * 0.9;
	}

	// m_vecAutoAim = m_vecAutoAim * 0.99;

	// Don't send across network if sv_aim is 0
	if ( g_psv_aim->value != 0 )
	{
		if ( player->m_vecAutoAim.x != player->m_lastx ||
			 player->m_vecAutoAim.y != player->m_lasty )
		{
			SET_CROSSHAIRANGLE( player->edict(), -player->m_vecAutoAim.x, player->m_vecAutoAim.y );
			
			player->m_lastx = player->m_vecAutoAim.x;
			player->m_lasty = player->m_vecAutoAim.y;
		}
	}

	// ALERT( at_console, "%f %f\n", angles.x, angles.y );

	UTIL_MakeVectors( player->pev->v_angle + player->pev->punchangle + player->m_vecAutoAim );
	return gpGlobals->v_forward;
}

Vector CServerWeaponLayerImpl::FireBullets(int bullets, Vector origin, matrix3x3 orientation, float distance, float spread, int bulletType, uint32_t seed, int damage)
{
	// P14d: the bullet loop is shared with the NPCs (tf_bullets.cpp); the player path passes no damage filter
	tf_killcam_server::OnShot( m_pWeapon->m_pPlayer, m_pWeapon->iWeaponID());	// P15ca.14: the shot list of the killcam
	TFRadar_OnPlayerShot( m_pWeapon->m_pPlayer );	// P15by.1: every player gun shot (a multi-pellet pull is one call): enemies within 25 m hear it, the shooter shows on their minimap
	return TF_FireBullets( m_pWeapon->m_pPlayer, bullets, origin, orientation, distance, spread, bulletType, seed, damage, nullptr );
}

int CServerWeaponLayerImpl::GetPlayerAmmo(int ammoType)
{
	return m_pWeapon->m_pPlayer->m_rgAmmo[ammoType];
}

void CServerWeaponLayerImpl::SetPlayerAmmo(int ammoType, int count)
{
	m_pWeapon->m_pPlayer->m_rgAmmo[ammoType] = count;
}

void CServerWeaponLayerImpl::SetPlayerWeaponAnim(int anim)
{
	m_pWeapon->m_pPlayer->pev->weaponanim = anim;
	tf_killcam_server::OnWeaponAnim( m_pWeapon->m_pPlayer, anim );	// P15ca.14
}

void CServerWeaponLayerImpl::SetPlayerViewmodel(std::string_view model)
{
	m_pWeapon->m_pPlayer->pev->viewmodel = MAKE_STRING(model.data());
}

void CServerWeaponLayerImpl::DisablePlayerViewmodel()
{
	m_pWeapon->m_pPlayer->pev->viewmodel = iStringNull;
}

int CServerWeaponLayerImpl::GetPlayerViewmodel()
{
	return m_pWeapon->m_pPlayer->pev->viewmodel;
}

int CServerWeaponLayerImpl::GetPlayerFlags()
{
	return m_pWeapon->m_pPlayer->pev->flags;
}

int CServerWeaponLayerImpl::GetPlayerWaterlevel()
{
	return m_pWeapon->m_pPlayer->pev->waterlevel;
}

bool CServerWeaponLayerImpl::CheckPlayerButtonFlag(int buttonMask)
{
	return FBitSet(m_pWeapon->m_pPlayer->pev->button, buttonMask);
}

void CServerWeaponLayerImpl::ClearPlayerButtonFlag(int buttonMask)
{
	ClearBits(m_pWeapon->m_pPlayer->pev->button, buttonMask);
}

float CServerWeaponLayerImpl::GetPlayerNextAttackTime()
{
	return m_pWeapon->m_pPlayer->m_flNextAttack; 
}

void CServerWeaponLayerImpl::SetPlayerNextAttackTime(float value)
{
	m_pWeapon->m_pPlayer->m_flNextAttack = value;
}

void CServerWeaponLayerImpl::SetPlayerFOV(float value)
{
	m_pWeapon->m_pPlayer->pev->fov = value;
	m_pWeapon->m_pPlayer->m_iFOV = value;
}

float CServerWeaponLayerImpl::GetPlayerFOV()
{
	return m_pWeapon->m_pPlayer->pev->fov;
}

Vector CServerWeaponLayerImpl::GetPlayerVelocity()
{
	return m_pWeapon->m_pPlayer->GetAbsVelocity();
}

void CServerWeaponLayerImpl::SetPlayerVelocity(Vector value)
{
	m_pWeapon->m_pPlayer->SetAbsVelocity(value);
}

void CServerWeaponLayerImpl::AddPlayerPunchangle(float pitch, float yaw, float roll)
{
	m_pWeapon->m_pPlayer->pev->punchangle += Vector(pitch, yaw, roll);
	ALERT( at_aiconsole, "TFSHOT punch pitch=%g now=%g\n", pitch, m_pWeapon->m_pPlayer->pev->punchangle.x );
}

// P12i: the same file, the same arithmetic as the client (CBaseAnimating::GetModelPtr( int ) reaches the header the same way)
const studiohdr_t *TF_ServerStudioHeader( const char *modelPath )
{
	if( !modelPath || !*modelPath )
		return nullptr;
	const int modelIndex = MODEL_INDEX( modelPath );
	if( !g_fPhysicInitialized || modelIndex <= 1 )
		return nullptr;
	model_t *mod = (model_t *)MODEL_HANDLE( modelIndex );
	if( !mod || mod->type != mod_studio )
		return nullptr;
	return (const studiohdr_t *)mod->cache.data;
}

const char *CServerWeaponLayerImpl::GetOwnerPhysValue( const char *key )
{
	if( !m_pWeapon->m_pPlayer || !m_pWeapon->m_pPlayer->edict())
		return nullptr;
	char *info = (char *)g_engfuncs.pfnGetPhysicsInfoString( m_pWeapon->m_pPlayer->edict());
	return info ? g_engfuncs.pfnInfoKeyValue( info, key ) : nullptr;
}

bool CServerWeaponLayerImpl::ModelFileExists( const char *path )
{
	return g_engfuncs.pfnGetFileSize( (char *)path ) > 0;
}

const studiohdr_t *CServerWeaponLayerImpl::GetViewModelHeader()
{
	if( !m_pWeapon->m_pPlayer || !m_pWeapon->m_pPlayer->pev->viewmodel )
		return nullptr;
	return TF_ServerStudioHeader( STRING( m_pWeapon->m_pPlayer->pev->viewmodel ));
}

float CServerWeaponLayerImpl::GetViewModelSequenceLength(int seq)
{
	return tf_shoot_anim::SequenceLength( GetViewModelHeader(), seq );
}

tf_empty_weapon::Policy CServerWeaponLayerImpl::GetOwnerEmptyWeaponPolicy()
{
	return m_pWeapon->m_pPlayer ? m_pWeapon->m_pPlayer->EmptyWeaponPolicy() : tf_empty_weapon::kPlayerPolicy;
}

Vector CServerWeaponLayerImpl::GetPlayerPunchangle()
{
	return m_pWeapon->m_pPlayer->pev->punchangle;
}

void CServerWeaponLayerImpl::SetPlayerPunchangle(Vector value)
{
	m_pWeapon->m_pPlayer->pev->punchangle = value;
}

float CServerWeaponLayerImpl::GetWeaponTimeBase(bool usePredicting)
{
	return usePredicting ? 0.0f : gpGlobals->time;
}

float CServerWeaponLayerImpl::GetTime()
{
	return gpGlobals->time;
}

uint32_t CServerWeaponLayerImpl::GetRandomSeed()
{
	return m_pWeapon->m_pPlayer->random_seed;
}

uint32_t CServerWeaponLayerImpl::GetRandomInt(uint32_t seed, int32_t min, int32_t max)
{
	return m_randomGenerator.GetInteger(seed, min, max);
}

float CServerWeaponLayerImpl::GetRandomFloat(uint32_t seed, float min, float max)
{
	return m_randomGenerator.GetFloat(seed, min, max);
}

uint16_t CServerWeaponLayerImpl::PrecacheEvent(const char *eventName)
{
	return g_engfuncs.pfnPrecacheEvent(1, eventName);
}

void CServerWeaponLayerImpl::PlaybackWeaponEvent(const WeaponEventParams &params)
{
	// this weird division-multiplying by 3 is somehow relatable to stupid quake bug
	// TODO maybe create new features flag in engine to get rid of this hack entirely?
	Vector anglesFixed = params.angles;
	anglesFixed[PITCH] /= 3.f;
	g_engfuncs.pfnPlaybackEvent(static_cast<int>(params.flags), m_pWeapon->m_pPlayer->edict(),
		params.eventindex, params.delay, 
		params.origin, anglesFixed, 
		params.fparam1, params.fparam2, 
		params.iparam1, params.iparam2, 
		params.bparam1, params.bparam2);
}

bool CServerWeaponLayerImpl::ShouldRunFuncs()
{
	return true; // always true, because server do not any kind of subticking for weapons
}

bool CServerWeaponLayerImpl::IsMultiplayer()
{
	// in case gamerules not available at the moment, likely this is singleplayer
	// and we're loading from save-file. therefore return false as default value.
	return g_pGameRules ? g_pGameRules->IsMultiplayer() : false;
}
