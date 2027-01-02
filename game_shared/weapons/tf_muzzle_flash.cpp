/*
tf_muzzle_flash.cpp - Tactical Force P13t: see tf_muzzle_flash.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "weapons/tf_muzzle_flash.h"

namespace tf_muzzle_flash
{
using tf_weapon_registry::WeaponClass;

const char *const kSprites[kSpriteCount] = { "sprites/weapons/muzzleflash1.spr", "sprites/weapons/muzzleflash2.spr", "sprites/weapons/muzzleflash3.spr" };

const ClassScale kClassScales[] = {
	{ WeaponClass::Pistol, 0.20f },
	{ WeaponClass::SubmachineGun, 0.30f },
	{ WeaponClass::Shotgun, 0.40f },
	{ WeaponClass::Rifle, 0.40f },
	{ WeaponClass::MarksmanRifle, 0.45f },
	{ WeaponClass::SniperRifle, 0.50f },
};
const int kClassScaleCount = (int)( sizeof( kClassScales ) / sizeof( kClassScales[0] ));

const WeaponScale kWeaponScales[] = { { 46, 0.19f }, { 47, 0.40f }, { 48, 0.175f }, { 0, 0.0f } };	// P15ca.10: the Beretta M9 (46) 0.19 so its first-person flash measures the same area as the USP's (class Pistol 0.20 gave 12 % more: its barrel tip sits nearer the eye)	// P15ca.13: the P228 (48) 0.175: its first-person flash measured 30 % more area than the USP, Glock 18 and Beretta M9 at class Pistol 0.20 (same camera, mean bright area of 8 shots, the P15ca.10 method; its barrel tip sits nearer the eye)	// P15ca.9: the Serbu is class Pistol (0.20) but a shotgun flash (the Shotgun class value)

const WeaponScale kViewModelFactors[] = { { 33, 0.72f }, { 0, 0.0f } };	// P15db.8: the SG 552 (33): its v_ model is at true scale and FOV 74, the muzzle sits nearer the eye; first person only (starting value, tuned on screenshots)

Anchor ChooseAnchor( int tipAgeFrames )
{
	if( tipAgeFrames == 0 )
		return Anchor::CurrentTip;
	if( tipAgeFrames == 1 )
		return Anchor::LastTip;
	return Anchor::Attachment;
}

bool SuppressedZoomed( bool viewModel, bool zoomed )
{
	return viewModel && zoomed;
}

int SpriteIndex( int option )
{
	if( option < 0 ) return 0;
	return ( option % 10 ) % kSpriteCount;
}

float ScaleForWeapon( int weaponId )
{
	for( const WeaponScale *w = kWeaponScales; w->weaponId != 0; w++ )
		if( w->weaponId == weaponId )
			return w->scale;
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( weaponId );
	if( !e )
		return kUnknownWeaponScale;
	for( int i = 0; i < kClassScaleCount; i++ )
		if( kClassScales[i].weaponClass == e->weaponClass )
			return kClassScales[i].scale;
	return kUnknownWeaponScale;
}

float Scale( int weaponId, bool viewModel )
{
	float f = viewModel ? 1.0f : kThirdPersonFactor;
	if( viewModel )
		for( const WeaponScale *w = kViewModelFactors; w->weaponId != 0; w++ )
			if( w->weaponId == weaponId )
				f = w->scale;
	return ScaleForWeapon( weaponId ) * f;
}
}
