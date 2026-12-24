/*
client_weapon_layer_impl.cpp - part of client-side weapons predicting implementation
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

#include "client_weapon_layer_impl.h"
#include <string>
#include <vector>
#include <utility>
#include "weapons/tf_pellets.h"
#include "weapons/tf_shoot_anim.h"
#include "hud.h"
#include "utils.h"
#include "event_api.h"
#include "event_args.h"

CClientWeaponLayerImpl::CClientWeaponLayerImpl(CWeaponPredictingContext::PlayerState &state) :
	m_playerState(state)
{
}

int CClientWeaponLayerImpl::GetWeaponBodygroup()
{
	// stub for now, later this better to be sent thru network within weapon_data_t
	// but anyway it isn't much important, because it is not even used by default
	return 0; 
}

void CClientWeaponLayerImpl::SetWeaponBodygroup(int value)
{
	// also stub for now, investigate it later
}

Vector CClientWeaponLayerImpl::GetGunPosition()
{
#ifdef TF_DEV_TESTS
	if( gEngfuncs.pfnGetCvarFloat( "tf_dev_eye_log" ) >= 2.0f )
		gEngfuncs.Con_Printf( "TFEYE gun side=client ofs=%g\n", m_playerState.viewOffset[2] );
#endif
	return m_playerState.origin + m_playerState.viewOffset;
}

matrix3x3 CClientWeaponLayerImpl::GetCameraOrientation()
{
	return matrix3x3(m_playerState.viewAngles + m_playerState.punchAngle);
}

Vector CClientWeaponLayerImpl::GetViewAngles()
{
	return m_playerState.viewAngles;
}

Vector CClientWeaponLayerImpl::GetAutoaimVector(float delta)
{
	const matrix3x3 camera = GetCameraOrientation();
	return camera.GetForward(); // stub
}

Vector CClientWeaponLayerImpl::FireBullets(int bullets, Vector origin, matrix3x3 orientation, float distance, float spread, int bulletType, uint32_t seed, int damage)
{
	float x, y, z;

	for (uint32_t i = 1; i <= bullets; i++)
	{
		// use player's random seed, get circular gaussian spread
		// TODO: reimplement it for proper uniform-distributed generating of points within circle
		x = m_randomGenerator.GetFloat(tf_pellets::Seed(seed, i, 1), -0.5f, 0.5f) + m_randomGenerator.GetFloat(tf_pellets::Seed(seed, i, 2), -0.5f, 0.5f);	// P12d: pellet seeds
		y = m_randomGenerator.GetFloat(tf_pellets::Seed(seed, i, 3), -0.5f, 0.5f) + m_randomGenerator.GetFloat(tf_pellets::Seed(seed, i, 4), -0.5f, 0.5f);
		z = x * x + y * y;
	}

	return Vector( x * spread, y * spread, 0.0 );
}

int CClientWeaponLayerImpl::GetPlayerAmmo(int ammoType)
{
	return m_playerState.ammo[ammoType];
}

void CClientWeaponLayerImpl::SetPlayerAmmo(int ammoType, int count)
{
	m_playerState.ammo[ammoType] = count;
}

void CClientWeaponLayerImpl::SetPlayerWeaponAnim(int anim)
{
	m_playerState.weaponanim = anim;
	if (m_playerState.runfuncs) 
	{
		// to avoid animation desync, this should changed only when runfuncs is true.
		// i don't know why it works like this, but this is the only way.
		m_playerState.activeWeaponanim = anim;
	}
}

void CClientWeaponLayerImpl::SetPlayerViewmodel(std::string_view model)
{
	int modelIndex;
	gEngfuncs.CL_LoadModel(model.data(), &modelIndex);
	m_playerState.viewmodel = modelIndex;
}

void CClientWeaponLayerImpl::DisablePlayerViewmodel()
{
	m_playerState.viewmodel = 0;
}

int CClientWeaponLayerImpl::GetPlayerViewmodel()
{
	return m_playerState.viewmodel;
}

int CClientWeaponLayerImpl::GetPlayerFlags()
{
	return m_playerState.flags;
}

int CClientWeaponLayerImpl::GetPlayerWaterlevel()
{
	return m_playerState.waterlevel;
}

bool CClientWeaponLayerImpl::CheckPlayerButtonFlag(int buttonMask)
{
	return FBitSet(m_playerState.buttons, buttonMask);
}

void CClientWeaponLayerImpl::ClearPlayerButtonFlag(int buttonMask)
{
	ClearBits(m_playerState.buttons, buttonMask);
}

float CClientWeaponLayerImpl::GetPlayerNextAttackTime()
{
	return m_playerState.nextAttack; 
}

void CClientWeaponLayerImpl::SetPlayerNextAttackTime(float value)
{
	m_playerState.nextAttack = value;
}

void CClientWeaponLayerImpl::SetPlayerFOV(float value)
{
	m_playerState.fov = value;
}

float CClientWeaponLayerImpl::GetPlayerFOV()
{
	return m_playerState.fov;
}

Vector CClientWeaponLayerImpl::GetPlayerVelocity()
{
	return m_playerState.velocity;
}

void CClientWeaponLayerImpl::SetPlayerVelocity(Vector value)
{
	m_playerState.velocity = value;
}

void CClientWeaponLayerImpl::AddPlayerPunchangle(float pitch, float yaw, float roll)
{
	m_playerState.punchAngle += Vector(pitch, yaw, roll);
}

float TF_ClientSequenceLength(int modelIndex, int seq)
{
	if( modelIndex <= 0 )
		return -1.0f;
	model_t *mod = IEngineStudio.GetModelByIndex( modelIndex );
	if( !mod || mod->type != mod_studio )
		return -1.0f;
	return tf_shoot_anim::SequenceLength( (const studiohdr_t *)IEngineStudio.Mod_Extradata( mod ), seq );
}

const studiohdr_t *TF_ClientStudioHeader(int modelIndex)
{
	if( modelIndex <= 0 )
		return nullptr;
	model_t *mod = IEngineStudio.GetModelByIndex( modelIndex );
	if( !mod || mod->type != mod_studio )
		return nullptr;
	return (const studiohdr_t *)IEngineStudio.Mod_Extradata( mod );
}

const char *CClientWeaponLayerImpl::GetOwnerPhysValue( const char *key )
{
	return gEngfuncs.PhysInfo_ValueForKey( key );
}

bool CClientWeaponLayerImpl::ModelFileExists( const char *path )
{
	static std::vector<std::pair<std::string, bool>> s_known;
	for( const auto &k : s_known )
		if( k.first == path )
			return k.second;
	int len = 0;
	byte *file = gEngfuncs.COM_LoadFile( path, 5, &len );
	const bool ok = file != nullptr && len > 0;
	if( file )
		gEngfuncs.COM_FreeFile( file );
	s_known.emplace_back( path, ok );
	return ok;
}

const studiohdr_t *CClientWeaponLayerImpl::GetViewModelHeader()
{
	return TF_ClientStudioHeader( m_playerState.viewmodel );
}

float CClientWeaponLayerImpl::GetViewModelSequenceLength(int seq)
{
	return TF_ClientSequenceLength( m_playerState.viewmodel, seq );
}

// P15k: the predicted player is always a human (a bot is never predicted); the self-test sets emptyPolicy to prove the bot rule
tf_empty_weapon::Policy CClientWeaponLayerImpl::GetOwnerEmptyWeaponPolicy()
{
	return m_playerState.emptyPolicy;
}

Vector CClientWeaponLayerImpl::GetPlayerPunchangle()
{
	return m_playerState.punchAngle;
}

void CClientWeaponLayerImpl::SetPlayerPunchangle(Vector value)
{
	m_playerState.punchAngle = value;
}

float CClientWeaponLayerImpl::GetWeaponTimeBase(bool usePredicting)
{
	return usePredicting ? 0.0f : m_playerState.time;
}

float CClientWeaponLayerImpl::GetTime()
{
	return static_cast<float>(m_playerState.time);
}

uint32_t CClientWeaponLayerImpl::GetRandomSeed()
{
	return m_playerState.randomSeed;
}

uint32_t CClientWeaponLayerImpl::GetRandomInt(uint32_t seed, int32_t min, int32_t max)
{
	return m_randomGenerator.GetInteger(seed, min, max);
}

float CClientWeaponLayerImpl::GetRandomFloat(uint32_t seed, float min, float max)
{
	return m_randomGenerator.GetFloat(seed, min, max);
}

uint16_t CClientWeaponLayerImpl::PrecacheEvent(const char *eventName)
{
	return gEngfuncs.pfnPrecacheEvent(1, eventName);
}

void CClientWeaponLayerImpl::PlaybackWeaponEvent(const WeaponEventParams &params)
{
	gEngfuncs.pfnPlaybackEvent(static_cast<int>(params.flags), nullptr,
		params.eventindex, params.delay, 
		params.origin, params.angles, 
		params.fparam1, params.fparam2, 
		params.iparam1, params.iparam2, 
		params.bparam1, params.bparam2);
}

// if you need to do something that has visible effects for user or that should happen only 
// once per game frame, then you should use this function for doing check before running such code. 
// that's because CBaseWeaponContext::ItemPostFrame could be run multiple times within one game frame.
// if it returns true, you should run desired code. otherwise, you can just update some internal state,
// but do not run code that meant to be invoked once a frame - it will be called multiple times.
bool CClientWeaponLayerImpl::ShouldRunFuncs()
{
	return m_playerState.runfuncs;
}

bool CClientWeaponLayerImpl::IsMultiplayer()
{
	return gEngfuncs.GetMaxClients() > 1;
}
