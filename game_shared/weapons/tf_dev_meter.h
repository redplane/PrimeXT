/*
tf_dev_meter.h - Tactical Force P15ae: weapon_meter, a DEV-ONLY measuring tool (TF_DEV_TESTS builds only, never in the real game)
It uses the AR-10's models and scope: Fire places the measuring points (A, then B, then clears, see tf_aim_distance.h OnClick) and never fires a bullet;
Fire2 zooms exactly like the AR-10 (CScopedWeaponContext: the AR-10's scope code, one tf_scope row). The line from the barrel tip to the aim point and the
readout "<xxx> Unit - <yyyy> meter" are drawn by the client (client/hud_meter.cpp). No ammo, no sound, no flash, no shell, no recoil, no accuracy.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#ifdef TF_DEV_TESTS

#include "weapons/ar10.h"

#define WEAPON_TF_METER		60
#define METER_ZOOM_FOV		40		// P15df.2: the old AR-10 zoom the meter keeps (the AR-10 itself has no built-in scope any more)
#define METER_CODE		"meter"
#define METER_CLASSNAME		weapon_meter
#define METER_V_MODEL		TF_WEAPON_MODEL( AR10_CODE, "v" )
#define METER_P_MODEL		AR10_P_MODEL
#define METER_HOLD_EXT		AR10_HOLD_EXT
#define METER_WEIGHT_KG		0.0f		// measuring never slows the player
#define METER_NAMED_ANIMS	true
#define METER_TRIGGER_MODES	tf_trigger::kSemiOnly
#define METER_CLICK_INTERVAL	0.2f		// s between two clicks
#define METER_SLOT		0		// Primary (key 1)
#define METER_POSITION		13

class CMeterWeaponContext : public CScopedWeaponContext
{
public:
	CMeterWeaponContext() = delete;
	CMeterWeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CMeterWeaponContext() = default;

	int iItemSlot() override { return 1; }	// server item-list index = HUD slot + 1 (as the AR-10)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	bool IsUseable() override { return true; }	// no ammo, no clip: never "empty"
	const char *PlayerWeaponModel() const override { return METER_P_MODEL; }
	void PrimaryAttack() override;		// a click: no bullet, no animation, no sound
	void Reload() override {}
	void WeaponIdle() override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;	// the AR-10's lengths
	float WeightKg() const override { return METER_WEIGHT_KG; }
	bool SlowsAsZoomed() const override { return false; }	// P15dd.2: a measuring tool, no speed penalty zoomed
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CMeterWeaponContext> {
	static constexpr int32_t value = WEAPON_TF_METER;
};

#ifndef CLIENT_DLL
int TF_Meter_ServerClicks( void );	// the clicks the server weapon has seen (tf_test_meter)
#endif

#ifdef CLIENT_DLL
void TF_Meter_Click( void );	// client/hud_meter.cpp: counts one click, consumed by the next frame's trace
int TF_Meter_TakeClicksForTest( void );	// the clicks counted since the last call (cleared); the self-test
#endif

#endif // TF_DEV_TESTS
