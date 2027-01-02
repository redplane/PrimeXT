/*
weapon_predicting_context.cpp - part of client-side weapons predicting implementation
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

#include "weapon_predicting_context.h"
#include "client_weapon_layer_impl.h"
#include "hud.h"
#include "utils.h"
#include "parsemsg.h"
#include "event_api.h"
#include <math.h>
#include "weapons/tf_accuracy.h"
#include "weapons/tf_gun_weapon.h"
#include "weapons/tf_speed.h"
#include "weapons/hk_usp.h"
#include "weapons/colt_python.h"
#include "weapons/awp.h"
#include "weapons/m3.h"
#include "weapons/xm1014.h"
#include "weapons/serbu.h"
#include "weapons/glock18.h"
#include "weapons/deagle.h"
#include "weapons/galil.h"
#include "weapons/ump45.h"
#include "weapons/fiveseven.h"
#include "weapons/beretta_m9.h"
#include "weapons/p228.h"
#include "weapons/ak47.h"
#include "weapons/mac10.h"
#include "weapons/sg552.h"
#include "weapons/mp5.h"
#include "weapons/tmp.h"
#include "weapons/m4a1.h"
#include "weapons/scout.h"
#include "weapons/c4.h"
#include "weapons/m61.h"
#include "weapons/flashbang.h"
#include "weapons/knife.h"
#include "weapons/ballistic_shield.h"
#include "tf_view_frame.h"
#include "weapons/tf_dev_melee.h"
#ifdef TF_DEV_TESTS
#include "weapons/tf_dev_grenade.h"
#endif
#include "weapons/famas_g2.h"
#include "weapons/aug_a3.h"
#include "weapons/ar10.h"
#include "weapons/mp7.h"
#include "weapons/p90.h"
#include "weapons/dragunov.h"
#include "hud_firemode.h"
#include "weapons/tf_scope.h"
#include "weapons/tf_weapon_select.h"
#include "weapons/tf_weapon_switch.h"
#include "weapons/tf_attach_net.h"
#include "tf_attach_draw.h"
#include "weapons/tf_dev_primary.h"
#include "weapons/tf_dev_meter.h"
#include <cstring>

// P15p: the pending switch target for the HUD slot keys: the predicted one (cl_lw 1, fresh) else the last one the server sent (clientdata vuser3.x)
static struct { int id; double time; } g_predictedPending;
static int g_serverPending;

CWeaponPredictingContext::CWeaponPredictingContext()
{
}

void TF_NoteServerPendingSwitch(int id)
{
	g_serverPending = id;
}

int TF_PendingWeaponSwitch(void)
{
	if (CVAR_GET_FLOAT("cl_lw") > 0.0f && (gEngfuncs.GetClientTime() - g_predictedPending.time) < 0.25)
		return g_predictedPending.id;
	return g_serverPending;
}

void CWeaponPredictingContext::PostThink(local_state_t *from, local_state_t *to, usercmd_t *cmd, bool runfuncs, double time, uint32_t randomSeed)
{
	m_playerState.time = time;
	m_playerState.randomSeed = randomSeed;
	m_playerState.runfuncs = runfuncs;
	ReadPlayerState(from, to, cmd);
	ReadWeaponsState(from);

	const bool playerAlive = m_playerState.deadflag != (DEAD_DISCARDBODY + 1);
	CBaseWeaponContext *currWeapon = GetWeaponContext(from->client.m_iId);
	if (currWeapon)
	{
		if (runfuncs) {
			HandlePlayerSpawnDeath(to, currWeapon);
		}

		// P15ac (D16): a switch queued behind a busy grenade starts its holster as soon as the grenade animation is over (as the server's ItemPostFrame)
		if (playerAlive && m_playerState.pendingSwitch && tf_weapon_switch::DeferDue(m_playerState.pendingSwitch, currWeapon->SwitchDeferred(), currWeapon->BusyAnimLeft())) {
			currWeapon->SetSwitchDeferred(false);
			if (currWeapon->StartHolster()) {
				m_playerState.nextAttack = currWeapon->HolsterLength();
			}
		}

		// P15p: the holster wait is over: the weapon in hand is put away and the one asked for is deployed, before anything else (as the server's ItemPostFrame)
		bool completedSwitch = false;
		if (playerAlive && tf_weapon_switch::CompleteDue(m_playerState.pendingSwitch, m_playerState.nextAttack) && !currWeapon->SwitchDeferred()) {
			completedSwitch = CompletePendingSwitch(from, to, currWeapon);
		}

		if (playerAlive && m_playerState.viewmodel)
		{
			if (!m_playerState.pendingSwitch) {
				currWeapon->TriggerSwitchFrame();	// P12o: switch_fire_mode (IN_ALT1), decided before the next-attack gate as on the server (P15p: not during a holster)
			}
			if (m_playerState.nextAttack <= 0.0f) {
				currWeapon->ItemPostFrame();
			}
		}

		if (playerAlive && cmd->weaponselect)
		{
			// handle weapon switching on weapons code side
			HandleWeaponSwitch(from, to, cmd, currWeapon);
		}
		else if (!completedSwitch)
		{
			// does not changing weapons now, keep weapon ID same
			to->client.m_iId = from->client.m_iId;
		}

		// check for desync between local & server-side weapon animation
		if (runfuncs && (m_playerState.activeWeaponanim != m_playerState.weaponanim))
		{
			gEngfuncs.Con_DPrintf( "TFANIMSYNC from=%d to=%d side=client\n", m_playerState.activeWeaponanim, m_playerState.weaponanim );	// P12i: the desync corrector fired
			gEngfuncs.pfnWeaponAnim( m_playerState.weaponanim, 0 );
			m_playerState.activeWeaponanim = m_playerState.weaponanim;
		}
	}

	// P11p: the same top speed rule as the server (CBasePlayer::PostThink). Spectators do not run weapon
	// prediction, so "observing" is false here; a dead player gets 0 (no clamp), as on the server.
	CBaseWeaponContext *speedWeapon = GetWeaponContext(to->client.m_iId);	// the weapon after a switch in this command
	// P15e: a planting or defusing player is frozen by the server (1 u/s); the prediction follows the server's value, one command later
	m_playerState.maxSpeed = tf_speed::EffectiveMaxSpeed(playerAlive, false, speedWeapon != nullptr,
		speedWeapon ? speedWeapon->GetSpeedPenalty() : 0.0f, tf_speed::IsFrozenSpeed(from->client.maxspeed),
		tf_speed::FactorsFromKeys(gEngfuncs.PhysInfo_ValueForKey(tf_speed::kGhostPhysKey), gEngfuncs.PhysInfo_ValueForKey(tf_speed::kZombiePhysKey), gEngfuncs.PhysInfo_ValueForKey(tf_speed::kZombieStaggerPhysKey)).run);	// P15cf.8 / P15cf.11: the ghost run factor (250 u/s with the knife), from the physics key the server sets; P15ci.2: a Classic zombie's (250 u/s, 275 with the skill) from the key tfzm

	UpdatePlayerTimers(cmd);
	WritePlayerState(to);
	WriteWeaponsState(to, cmd);

	if (runfuncs) {
		CaptureAccuracySample(to, cmd, playerAlive);
		{	// P15as.2: the view model held at the frame the weapon chooses (the stab's reverse)
			CBaseWeaponContext *frameWeapon = playerAlive ? GetWeaponContext(to->client.m_iId) : nullptr;
			float viewFrame = 0.0f;
			int viewFrames = 0;
			const bool hold = frameWeapon && frameWeapon->ViewFrameOverride(viewFrame, viewFrames);
			TF_NoteViewFrameOverride(hold, viewFrame, viewFrames);
		}
		{	// P15db.4: the Scope item of the weapon in hand after this command: a predicted switch shows or hides the ACOG with the new v_ model
			CBaseWeaponContext *held = playerAlive ? GetWeaponContext(to->client.m_iId) : nullptr;
			const CBasePlayerGun *heldGun = held ? held->AsGun() : nullptr;
			tf_attach_client::NotePredicted(heldGun ? heldGun->ScopeItem() : tf_weapon_attach::ItemId::None);
			for (int id = 1; id < 64; id++)
			{
				CBaseWeaponContext *w = GetWeaponContext(id);
				const CBasePlayerGun *g = w ? w->AsGun() : nullptr;
				tf_attach_client::NotePredictedWeapon(id, g ? g->ScopeItem() : tf_weapon_attach::ItemId::None);
			}
		}
		g_predictedPending.id = m_playerState.pendingSwitch;	// P15p
		g_predictedPending.time = gEngfuncs.GetClientTime();
	}
}

void CWeaponPredictingContext::ReadPlayerState(const local_state_t *from, const local_state_t *to, usercmd_t *cmd)
{
	m_playerState.cached.buttons = from->playerstate.oldbuttons;
	int32_t buttonsChanged = (m_playerState.cached.buttons ^ cmd->buttons);
	m_playerState.buttonsPressed = buttonsChanged & cmd->buttons;	
	m_playerState.buttonsReleased = buttonsChanged & (~cmd->buttons);

	m_playerState.viewAngles = cmd->viewangles;
	m_playerState.buttons = cmd->buttons;
	// P10a: post-move flags (FL_ONGROUND/FL_DUCKING), the same state the server sees in PostThink.
	// CL_FinishPMove writes pmove->flags into to->client.flags; nothing else reads m_playerState.flags.
	m_playerState.flags = to->client.flags;

	m_playerState.deadflag = from->client.deadflag;
	m_playerState.waterlevel = from->client.waterlevel;
	m_playerState.maxSpeed = from->client.maxspeed;

	m_playerState.fov = from->client.fov;
	m_playerState.weaponanim = from->client.weaponanim;
	m_playerState.viewmodel = from->client.viewmodel;
	m_playerState.nextAttack = from->client.m_flNextAttack;
	m_playerState.pendingSwitch = (int32_t)from->client.vuser3.x;	// P15p

	// it's counterintuitive, but for some things we should take value from "to" state
	// because player movement prediction spits out calculations results in there
	// see CL_FinishPMove engine function to see list of such things.
	m_playerState.velocity = to->client.velocity;
	m_playerState.viewOffset = to->client.view_ofs;
#ifdef TF_DEV_TESTS
	{	// P15z: tf_dev_eye_log 1: the predicted view height, on change, when the functions run
		static float s_lastEyeZ = -1000.0f;
		if( m_playerState.runfuncs && gEngfuncs.pfnGetCvarFloat( "tf_dev_eye_log" ) >= 1.0f && s_lastEyeZ != to->client.view_ofs[2] )
		{
			s_lastEyeZ = to->client.view_ofs[2];
			gEngfuncs.Con_Printf( "TFEYE view side=client z=%g\n", to->client.view_ofs[2] );
		}
	}
#endif
	m_playerState.origin = to->playerstate.origin;
	m_playerState.punchAngle = to->client.punchangle;
}

void CWeaponPredictingContext::WritePlayerState(local_state_t *to)
{
	// here we need to write back values that potentially could be modified from weapons code
	to->client.viewmodel				= m_playerState.viewmodel;
	to->client.fov						= m_playerState.fov;
	to->client.weaponanim				= m_playerState.weaponanim;
	to->client.m_flNextAttack			= m_playerState.nextAttack;
	to->client.vuser3.x					= (float)m_playerState.pendingSwitch;	// P15p
	to->client.maxspeed					= m_playerState.maxSpeed;
	to->client.velocity					= m_playerState.velocity;
	to->client.punchangle				= m_playerState.punchAngle;
}

void CWeaponPredictingContext::UpdatePlayerTimers(const usercmd_t *cmd)
{
	m_playerState.nextAttack -= cmd->msec / 1000.0;
	if (m_playerState.nextAttack < -0.001)
		m_playerState.nextAttack = -0.001;
}

void CWeaponPredictingContext::UpdateWeaponTimers(CBaseWeaponContext *weapon, const usercmd_t *cmd)
{
	weapon->m_flNextPrimaryAttack		-= cmd->msec / 1000.0;
	weapon->m_flNextSecondaryAttack		-= cmd->msec / 1000.0;
	weapon->m_flTimeWeaponIdle			-= cmd->msec / 1000.0;
	CBasePlayerGun *gun = weapon->AsGun();	// P15az.4: the burst, the shoot-animation block and the accuracy state are gun-only
	if (gun)
	{
		gun->m_flShootAnimEnd			-= cmd->msec / 1000.0;	// P12i
		gun->m_flBurstNext			-= cmd->msec / 1000.0;	// P12o
	}
	weapon->AdvanceTimers( cmd->msec / 1000.0f );	// P15ac: the grenade's phase

	if (weapon->m_flNextPrimaryAttack < -1.0)
		weapon->m_flNextPrimaryAttack = -1.0;

	if (weapon->m_flNextSecondaryAttack < -0.001)
		weapon->m_flNextSecondaryAttack = -0.001;

	if (weapon->m_flTimeWeaponIdle < -0.001)
		weapon->m_flTimeWeaponIdle = -0.001;

	if (!gun)
		return;

	if (gun->m_flBurstNext < -0.001)
		gun->m_flBurstNext = -0.001;

	if (gun->m_flShootAnimEnd < -0.001)
		gun->m_flShootAnimEnd = -0.001;

	gun->AdvanceAccuracy(cmd->msec / 1000.0f);	// P15dg.2 R4: after this command's m_flNextPrimaryAttack countdown, as the server does
}

void CWeaponPredictingContext::ReadWeaponsState(const local_state_t *from)
{
	for (size_t i = 0; i < MAX_LOCAL_WEAPONS; i++)
	{
		CBaseWeaponContext *weapon = GetWeaponContext(i);
		const weapon_data_t &data = from->weapondata[i];
		if (weapon)
		{
			weapon->m_fInReload				= data.m_fInReload;
			weapon->m_fInSpecialReload		= data.m_fInSpecialReload;
			weapon->m_iClip					= data.m_iClip;
			weapon->m_flNextPrimaryAttack	= data.m_flNextPrimaryAttack;
			weapon->m_flNextSecondaryAttack	= data.m_flNextSecondaryAttack;
			weapon->m_flTimeWeaponIdle		= data.m_flTimeWeaponIdle;

			weapon->m_iSecondaryAmmoType = static_cast<int>(from->client.vuser3.z);
			weapon->m_iPrimaryAmmoType = static_cast<int>(from->client.vuser4.x);
			m_playerState.ammo[weapon->m_iPrimaryAmmoType] = static_cast<int>(from->client.vuser4.y);
			m_playerState.ammo[weapon->m_iSecondaryAmmoType] = static_cast<int>(from->client.vuser4.z);

			ReadWeaponSpecificData(weapon, from);
		}
	}
}

void CWeaponPredictingContext::WriteWeaponsState(local_state_t *to, const usercmd_t *cmd)
{
	for (size_t i = 0; i < MAX_LOCAL_WEAPONS; i++)
	{
		weapon_data_t &data = to->weapondata[i];
		CBaseWeaponContext *weapon = GetWeaponContext(i);
		if (!weapon)
		{
			std::memset(&data, 0x0, sizeof(weapon_data_t));
			continue;
		}
		else
		{
			UpdateWeaponTimers(weapon, cmd);
			data.m_fInReload				= weapon->m_fInReload;
			data.m_fInSpecialReload			= weapon->m_fInSpecialReload;
			data.m_iClip					= weapon->m_iClip; 
			data.m_flNextPrimaryAttack		= weapon->m_flNextPrimaryAttack;
			data.m_flNextSecondaryAttack	= weapon->m_flNextSecondaryAttack;
			data.m_flTimeWeaponIdle			= weapon->m_flTimeWeaponIdle;
			WriteWeaponSpecificData(weapon, to);
		}
	}
}

// don't forget to check that according information are being sent in UpdateClientData/GetWeaponData within server/client.cpp 
void CWeaponPredictingContext::ReadWeaponSpecificData(CBaseWeaponContext *weapon, const local_state_t *from)
{
	const weapon_data_t &data = from->weapondata[weapon->m_iId];
	CBasePlayerGun *gun = weapon->AsGun();	// P15az.4: the accuracy, rate of fire, shoot-animation block and burst state are gun-only (a non-gun keeps the neutral values)
	if (gun && gun->HasAccuracy())
	{
		// P10a / P15dg.2: networked at x1000 / x100, so re-quantise to get exactly the server value
		gun->m_accuracy.crouchIdle = tf_accuracy::QuantizeSeconds(data.fuser1);
		gun->m_accuracy.shots = data.iuser1;
		gun->m_accuracy.age = data.fuser4;
		// m_fReloadTime carries the deficit (points, x100); 0 = never sent (a new context): rested
		gun->m_accuracy.deficit = data.m_fReloadTime > 0.0f ? tf_accuracy::QuantizePercent(data.m_fReloadTime) : 0.0f;
	}

	weapon->m_fTriggerLatched = data.iuser2;	// P11c: the trigger latch (P12i: every weapon, the base class honours it for every mode)
	if (gun)
	{
		gun->ApplyRateOfFireState(data.iuser4);	// P15x: the RPM the server picked for this instance (0 = none; sanitised to the weapon range)
		{
			tf_weapon_attach::Mounted m = gun->Attachments();	// P15db.4: the instance's Scope item (m_fAimedDamage, unused since Half-Life)
			m.item[(int)tf_weapon_attach::SlotKind::Scope] = tf_attach_net::FromWeaponData(data.m_fAimedDamage);
			gun->SetAttachments(m);
		}
		gun->m_flShootAnimEnd = data.m_flNextReload;	// P12i: the end of the shoot animation
		gun->m_fReloadQueued = data.m_fInZoom;		// P12i: a reload is queued
	}
	{
		// P12o: m_iWeaponState is packed (mode, switch latch, burst rounds left); the burst timer and spread ride in m_flPumpTime / m_fNextAimBonus
		int mode = 0, latch = 0, left = 0;
		tf_trigger::UnpackNetState(data.m_iWeaponState, mode, latch, left);
		weapon->ApplyTriggerModeState(mode, mode != 0);	// P12i: 0 = a weapon the server did not send: the default, silently
		weapon->m_fSwitchLatched = latch;
		weapon->m_fDrawnBefore = tf_weapon_anim::DrawnOf(data.m_iWeaponState) ? 1 : 0;	// P15p: bit 6
		if (gun)
		{
			gun->m_iBurstLeft = left;
			gun->m_flBurstNext = data.m_flPumpTime;
		}
	}

	{
		// P12q: the weapon-owned part through the virtual hook (AWP resume flag and kick, M3 reload interrupt, FAMAS kick direction)
		WeaponNetExtra extra;
		extra.iuser3 = data.iuser3;
		extra.fuser2 = data.fuser2;
		extra.fuser3 = data.fuser3;
		weapon->ReadNetExtra(extra);
	}
}

void CWeaponPredictingContext::WriteWeaponSpecificData(CBaseWeaponContext *weapon, local_state_t *to)
{
	weapon_data_t &data = to->weapondata[weapon->m_iId];
	const CBasePlayerGun *gun = weapon->AsGun();	// P15az.4: a non-gun writes the neutral values (no rate, no shoot-animation block, no burst), the same bytes as before
	if (gun && gun->HasAccuracy())
	{
		data.fuser1 = gun->m_accuracy.crouchIdle;
		data.iuser1 = gun->m_accuracy.shots;
		data.fuser4 = gun->m_accuracy.age;
		data.m_fReloadTime = gun->m_accuracy.deficit;	// P15dg.2
	}

	data.iuser2 = weapon->m_fTriggerLatched;	// P11c: the trigger latch (P12i: every weapon)
	data.iuser4 = gun ? gun->m_iRateOfFire : tf_rate_of_fire::kUndefined;	// P15x
	data.m_fAimedDamage = gun ? tf_attach_net::WeaponDataValue(gun->ScopeItem()) : 0.0f;	// P15db.4
	data.m_flNextReload = gun ? gun->m_flShootAnimEnd : -0.001f;	// P12i
	data.m_fInZoom = gun ? gun->m_fReloadQueued : 0;		// P12i
	data.m_iWeaponState = tf_weapon_anim::PackDrawn(tf_trigger::PackNetState(weapon->GetTriggerMode(), weapon->m_fSwitchLatched, gun ? gun->m_iBurstLeft : 0), weapon->m_fDrawnBefore != 0);	// P12i / P12o; P15p: bit 6 = drawn before
	data.m_flPumpTime = gun ? gun->m_flBurstNext : -0.001f;
	data.m_fNextAimBonus = 0.0f;	// P15dg.2: no longer used

	{
		WeaponNetExtra extra;
		weapon->WriteNetExtra(extra);
		data.iuser3 = extra.iuser3;
		data.fuser2 = extra.fuser2;
		data.fuser3 = extra.fuser3;
	}
}

void CWeaponPredictingContext::HandlePlayerSpawnDeath(local_state_t *to, CBaseWeaponContext *weapon)
{
	if (to->client.health <= 0 && m_playerState.cached.health > 0) {
		weapon->Holster();
	}
	else if (to->client.health > 0 && m_playerState.cached.health <= 0) {
		// P15p: the server already deployed the weapon (and set its drawn flag) before this command. The replayed draw must be the draw the server
		// played, so when the server's animation is the weapon's draw_initial, the flag is put back to "not drawn yet" for this one Deploy.
		if (weapon->UsesNamedAnims()) {
			const tf_weapon_anim::AnimSet &set = weapon->NamedAnims();
			const int initial = set.seq[(int)tf_weapon_anim::Role::DrawInitial];
			if (initial >= 0 && initial != set.seq[(int)tf_weapon_anim::Role::Draw] && m_playerState.weaponanim == initial) {
				weapon->m_fDrawnBefore = 0;
			}
		}
		weapon->Deploy();
	}
	m_playerState.cached.health = to->client.health;
}

void CWeaponPredictingContext::HandleWeaponSwitch(const local_state_t *from, local_state_t *to, const usercmd_t *cmd, CBaseWeaponContext *weapon)
{
	if (from->weapondata[cmd->weaponselect].m_iId == cmd->weaponselect)
	{
		CBaseWeaponContext *selectedWeapon = GetWeaponContext(cmd->weaponselect);
		if (!selectedWeapon) {
			return;
		}

		// P15p: the same pure rule as the server's SelectItem (the Q4 rule of P14p is inside it): a weapon with a holster animation is put
		// away for its length first, the player's next attack carries the wait, the target rides in pendingSwitch
		tf_weapon_switch::RequestIn in;
		in.hasActive = true;
		in.activeCanHolster = weapon->CanHolster();
		in.activeId = weapon->m_iId;
		in.requestedId = selectedWeapon->m_iId;
		in.pendingId = m_playerState.pendingSwitch;
		in.holsterLen = weapon->HolsterLength();
		in.how = tf_weapon_switch::How::Holster;
		in.activeBusyLeft = weapon->BusyAnimLeft();	// P15ac (D16)

		switch (tf_weapon_switch::OnRequest(in))
		{
		case tf_weapon_switch::Request::Ignore:
			return;
		case tf_weapon_switch::Request::CancelHolster:
			m_playerState.pendingSwitch = 0;
			m_playerState.nextAttack = 0.0f;
			if (weapon->SwitchDeferred()) {
				weapon->SetSwitchDeferred(false);	// P15ac: a queued switch never started a holster: the grenade in hand plays on
				return;
			}
			weapon->Deploy();	// the weapon in hand draws again
			return;
		case tf_weapon_switch::Request::Defer:
			m_playerState.pendingSwitch = selectedWeapon->m_iId;	// P15ac (D16): the weapon in hand is busy: the switch waits for its animation
			weapon->SetSwitchDeferred(true);
			return;
		case tf_weapon_switch::Request::Retarget:
			m_playerState.pendingSwitch = selectedWeapon->m_iId;
			return;
		case tf_weapon_switch::Request::StartHolster:
			if (weapon->StartHolster())
			{
				m_playerState.pendingSwitch = selectedWeapon->m_iId;
				m_playerState.nextAttack = in.holsterLen;
				return;
			}
			break;	// no holster after all: switch now
		case tf_weapon_switch::Request::SwitchNow:
			break;
		}

		m_playerState.pendingSwitch = 0;
		weapon->Holster();
		selectedWeapon->Deploy();
		to->client.m_iId = cmd->weaponselect;
	}
}

bool CWeaponPredictingContext::CompletePendingSwitch(const local_state_t *from, local_state_t *to, CBaseWeaponContext *&weapon)
{
	const int target = m_playerState.pendingSwitch;
	m_playerState.pendingSwitch = 0;
	CBaseWeaponContext *targetWeapon = (from->weapondata[target].m_iId == target) ? GetWeaponContext(target) : nullptr;
	if (!targetWeapon || targetWeapon == weapon)
	{
		// the target is gone (dropped, died): the weapon in hand draws again, as on the server
		m_playerState.nextAttack = 0.0f;
		weapon->Deploy();
		return false;
	}

	weapon->Holster();
	targetWeapon->Deploy();		// sets the player's next attack to the draw length
	to->client.m_iId = target;
	weapon = targetWeapon;
	return true;
}

CBaseWeaponContext* CWeaponPredictingContext::GetWeaponContext(uint32_t weaponID)
{
	if (m_weaponsState.count(weaponID)) {
		return m_weaponsState[weaponID].get();
	}
	else
	{
		switch (weaponID)
		{
			case WEAPON_HKUSP:
				m_weaponsState[weaponID] = std::make_unique<CHKUSPWeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_AWP:
				m_weaponsState[weaponID] = std::make_unique<CAWPWeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_M3:
				m_weaponsState[weaponID] = std::make_unique<CM3WeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_FAMASG2:
				m_weaponsState[weaponID] = std::make_unique<CFamasG2WeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_AUGA3:
				m_weaponsState[weaponID] = std::make_unique<CAugA3WeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_AR10:
				m_weaponsState[weaponID] = std::make_unique<CAR10WeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_MP7:
				m_weaponsState[weaponID] = std::make_unique<CMP7WeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_P90:
				m_weaponsState[weaponID] = std::make_unique<CP90WeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_DRAGUNOV:
				m_weaponsState[weaponID] = std::make_unique<CDragunovWeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_GLOCK18:
				m_weaponsState[weaponID] = std::make_unique<CGlock18WeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_DEAGLE:
				m_weaponsState[weaponID] = std::make_unique<CDeagleWeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_GALIL:
				m_weaponsState[weaponID] = std::make_unique<CGalilWeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_UMP45:
				m_weaponsState[weaponID] = std::make_unique<CUMP45WeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_FIVESEVEN:
				m_weaponsState[weaponID] = std::make_unique<CFiveSevenWeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_P228:
				m_weaponsState[weaponID] = std::make_unique<CP228WeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_BERETTAM9:
				m_weaponsState[weaponID] = std::make_unique<CBerettaM9WeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_TMP:
				m_weaponsState[weaponID] = std::make_unique<CTMPWeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_MP5NAVY:
				m_weaponsState[weaponID] = std::make_unique<CMP5WeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_SG552:
				m_weaponsState[weaponID] = std::make_unique<CSG552WeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_SCOUT:
				m_weaponsState[weaponID] = std::make_unique<CScoutWeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_M4A1:
				m_weaponsState[weaponID] = std::make_unique<CM4A1WeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_MAC10:
				m_weaponsState[weaponID] = std::make_unique<CMac10WeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_C4:
				m_weaponsState[weaponID] = std::make_unique<CC4WeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_M61:	// P15ac
				m_weaponsState[weaponID] = std::make_unique<CM61WeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_FLASHBANG:	// P15ag
				m_weaponsState[weaponID] = std::make_unique<CFlashbangWeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_BALLISTICSHIELD:	// P15az.5
				m_weaponsState[weaponID] = std::make_unique<CBallisticShieldWeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_KNIFE:	// P15as
				m_weaponsState[weaponID] = std::make_unique<CPlayerMeleeKnife>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
#ifdef TF_DEV_TESTS
			case WEAPON_TF_DEVMELEE:	// P15as: the droppable dev melee weapon
				m_weaponsState[weaponID] = std::make_unique<CDevMeleeWeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
#endif
#ifdef TF_DEV_TESTS
			case WEAPON_TF_DEVGRENADE1:
				m_weaponsState[weaponID] = std::make_unique<CDevGrenade1WeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_TF_DEVGRENADE2:
				m_weaponsState[weaponID] = std::make_unique<CDevGrenade2WeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_TF_DEVGRENADE3:
				m_weaponsState[weaponID] = std::make_unique<CDevGrenade3WeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
#endif
			case WEAPON_AK47:
				m_weaponsState[weaponID] = std::make_unique<CAK47WeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_SERBU:	// P15ca.9
				m_weaponsState[weaponID] = std::make_unique<CSerbuWeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_XM1014:
				m_weaponsState[weaponID] = std::make_unique<CXM1014WeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_COLTPYTHON:
				m_weaponsState[weaponID] = std::make_unique<CColtPythonWeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
#ifdef TF_DEV_TESTS
			case WEAPON_TF_METER:	// P15ae
				m_weaponsState[weaponID] = std::make_unique<CMeterWeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
			case WEAPON_TF_DEVPRIMARY:
				m_weaponsState[weaponID] = std::make_unique<CTFDevPrimaryWeaponContext>(std::make_unique<CClientWeaponLayerImpl>(m_playerState));
				break;
#endif
			default: 
				return nullptr;
		}

		ItemInfo itemInfo;
		m_weaponsState[weaponID]->GetItemInfo(&itemInfo);
		CBaseWeaponContext::ItemInfoArray[weaponID] = itemInfo;
		return m_weaponsState[weaponID].get();
	}
}

//=========================================================
// Tactical Force P10a: local accuracy sample (tester readout, P10b crosshair)
//=========================================================
static LocalAccuracySample g_predictedSample;	// last runfuncs command with cl_lw prediction

// P12o: the firing mode of the active weapon as of the last runfuncs command (the HUD indicator, cl_lw 1)
static struct { bool valid; int weaponId; int mode; int mask; double time; } g_predictedMode;

// cl_lw 0 fallback: the server sends TFAccuracy on every counted shot and on deploy/reload
static struct {
	bool valid;
	int weaponId;
	tf_accuracy::AccuracyState state;
	float lastShotSpread;
	int opticCode;
	bool zoomedForAccuracy;
	double time;
} g_msgSample;

static struct {
	float speed2D;
	float velocity[3];
	bool onGround;
	double time;
} g_viewMove;

void CWeaponPredictingContext::CaptureAccuracySample(const local_state_t *to, const usercmd_t *cmd, bool playerAlive)
{
	LocalAccuracySample &s = g_predictedSample;
	CBaseWeaponContext *weapon = GetWeaponContext(to->client.m_iId);
	g_predictedMode.valid = (weapon != nullptr) && playerAlive;
	if (g_predictedMode.valid)
	{
		g_predictedMode.weaponId = weapon->m_iId;
		g_predictedMode.mode = weapon->GetTriggerMode();
		g_predictedMode.mask = weapon->SupportedTriggerModes();
		g_predictedMode.time = gEngfuncs.GetClientTime();
	}
	s.valid = (weapon != nullptr) && playerAlive;
	if (!s.valid)
		return;

	s.weaponId = weapon->m_iId;
	const CBasePlayerGun *gun = weapon->AsGun();	// P15az.4
	s.acc = gun && gun->HasAccuracy() ? tf_accuracy::AccuracyFor(weapon->m_iId) : nullptr;
	s.optic = gun ? gun->ActiveOptic() : tf_accuracy::kNoOptic;
	s.accZoomed = gun && gun->ZoomedForAccuracy();
	s.accState = gun ? gun->m_accuracy : tf_accuracy::AccuracyState();
	s.movement.onGround = (m_playerState.flags & FL_ONGROUND) != 0;
	s.movement.ducking = (m_playerState.flags & FL_DUCKING) != 0;
	s.movement.speed2D = sqrtf(m_playerState.velocity.x * m_playerState.velocity.x + m_playerState.velocity.y * m_playerState.velocity.y);
	s.secondaryHeld = (cmd->buttons & IN_ATTACK2) != 0;
	s.zoomed = tf_scope::IsZoomedFov(to->client.fov);	// P11o: scoped weapons pick the spread tier by the zoom
	s.predicted = true;
	s.sampleTime = gEngfuncs.GetClientTime();
	s.lastShotSpread = gun ? gun->m_flLastShotSpread : 0.0f;
	s.shotCounter = gun ? gun->m_uShotCounter : 0u;
	s.triggerMode = weapon->GetTriggerMode();	// P12o-B: a Rifle profile picks the spread tier by the firing mode
}

void TF_NoteViewMovement(const float *simvel, int onground)
{
	g_viewMove.speed2D = sqrtf(simvel[0] * simvel[0] + simvel[1] * simvel[1]);
	g_viewMove.velocity[0] = simvel[0];
	g_viewMove.velocity[1] = simvel[1];
	g_viewMove.velocity[2] = simvel[2];
	g_viewMove.onGround = onground != 0;
	g_viewMove.time = gEngfuncs.GetClientTime();
}

int TF_MsgFunc_TFAccuracy(const char *pszName, int iSize, void *pbuf)
{
	BEGIN_READ(pszName, pbuf, iSize);
	g_msgSample.weaponId = READ_BYTE();
	g_msgSample.state.deficit = READ_SHORT() / 100.0f;	// P15dg.2 layout: deficit x100, shots, last spread x10000, age x1000, crouch idle x1000, optic item code, flags
	g_msgSample.state.shots = READ_BYTE();
	g_msgSample.lastShotSpread = READ_SHORT() / 10000.0f;
	g_msgSample.state.age = READ_SHORT() / 1000.0f;
	g_msgSample.state.crouchIdle = READ_SHORT() / 1000.0f;
	g_msgSample.opticCode = READ_BYTE();
	g_msgSample.zoomedForAccuracy = (READ_BYTE() & 1) != 0;
#ifdef TF_DEV_TESTS
	if (gEngfuncs.pfnGetCvarFloat("tf_spread_debug") != 0.0f)
		gEngfuncs.Con_Printf("TFSPREAD msg w=%d def=%.2f shots=%d last=%.4f age=%.2f idle=%.2f optic=%d zoom=%d\n", g_msgSample.weaponId, g_msgSample.state.deficit, g_msgSample.state.shots,
			g_msgSample.lastShotSpread, g_msgSample.state.age, g_msgSample.state.crouchIdle, g_msgSample.opticCode, g_msgSample.zoomedForAccuracy ? 1 : 0);
#endif
	g_msgSample.time = gEngfuncs.GetClientTime();
	g_msgSample.valid = true;
	END_READ();
	return 1;
}

bool GetLocalAccuracySample(LocalAccuracySample &out)
{
	const double now = gEngfuncs.GetClientTime();

	// prediction runs: use the latest predicted command while it is fresh
	if (g_predictedSample.valid && g_predictedSample.predicted && (now - g_predictedSample.sampleTime) < 0.5 && CVAR_GET_FLOAT("cl_lw") > 0.0f)
	{
		out = g_predictedSample;
		return true;
	}

	if (!g_msgSample.valid || CVAR_GET_FLOAT("cl_lw") > 0.0f)
	{
		out = LocalAccuracySample();
		out.valid = false;
		return false;
	}

	out.valid = true;
	out.weaponId = g_msgSample.weaponId;
	out.acc = tf_accuracy::AccuracyFor(g_msgSample.weaponId);
	out.optic = tf_scope::OpticFor(g_msgSample.weaponId, (tf_weapon_attach::ItemId)g_msgSample.opticCode);
	out.accZoomed = g_msgSample.zoomedForAccuracy;
	out.accState = g_msgSample.state;
	out.movement.onGround = g_viewMove.onGround;
	out.movement.ducking = gEngfuncs.pEventAPI->EV_LocalPlayerDucking() != 0;
	out.movement.speed2D = g_viewMove.speed2D;
	out.secondaryHeld = false;
	out.zoomed = gHUD.m_zoomMode;
	out.predicted = false;
	out.sampleTime = g_msgSample.time;
	out.lastShotSpread = g_msgSample.lastShotSpread;
	out.triggerMode = HUD_FireModeFor(g_msgSample.weaponId);	// P12o-B: the last TFTrigger value (cl_lw 0)
	return true;
}

float LocalNextSpread(const LocalAccuracySample &s, double now)
{
	if (!s.valid || !s.acc)
		return 0.0f;

	// P15dg.2: the sampled state aged by the time since the sample (ready the whole time), then the spread of the next shot
	tf_accuracy::AccuracyState st = s.accState;
	const double dt = now - s.sampleTime;
	if (dt > 0.0)
		tf_accuracy::AdvanceAccuracy(*s.acc, s.optic, s.accZoomed, st, (float)dt, s.movement, (float)dt);
	return tf_accuracy::NextShotSpread(*s.acc, s.optic, s.accZoomed, st, s.movement);
}

bool TF_GetViewVelocity(Vector &out)
{
	out = Vector(g_viewMove.velocity[0], g_viewMove.velocity[1], g_viewMove.velocity[2]);
	return g_viewMove.time > 0.0;
}

bool TF_GetViewMovement(tf_accuracy::Movement &out)
{
	if (g_viewMove.time <= 0.0 || (gEngfuncs.GetClientTime() - g_viewMove.time) > 0.5)
		return false;
	out.onGround = g_viewMove.onGround;
	out.ducking = gEngfuncs.pEventAPI->EV_LocalPlayerDucking() != 0;
	out.speed2D = g_viewMove.speed2D;
	return true;
}

bool TF_GetPredictedTriggerMode(int weaponId, int &mode, int &mask)
{
	if (!g_predictedMode.valid || g_predictedMode.weaponId != weaponId || (gEngfuncs.GetClientTime() - g_predictedMode.time) > 0.5)
		return false;
	mode = g_predictedMode.mode;
	mask = g_predictedMode.mask;
	return true;
}
