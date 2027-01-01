/***
*
*	Copyright (c) 1996-2002, Valve LLC. All rights reserved.
*	
*	This product contains software technology licensed from Id 
*	Software, Inc. ("Id Technology").  Id Technology (c) 1996 Id Software, Inc. 
*	All Rights Reserved.
*
*   Use, distribution, and modification of this source code and/or resulting
*   object code is restricted to non-commercial enhancements to products from
*   Valve LLC.  All other use, distribution, or modification is prohibited
*   without written permission from Valve LLC.
*
****/
/*

===== player.cpp ========================================================

  functions dealing with the player

*/

#include "tf_locked_rules.h"
#include "tf_attach_server.h"
#include "weapons/tf_attach_net.h"
#include "extdll.h"
#include "util.h"

#include "cbase.h"
#include "player.h"
#include "tf_spawn_pick.h"
#include "tf_dropped_items_server.h"
#include "trains.h"
#include "nodes.h"
#include "weapons.h"
#include "tf_corpse_support.h"
#include "info_intermission.h"
#include "tf_intermission_server.h"
#include "tf_weather_server.h"
#include "bot/tf_bot_manager.h"
#include "soundent.h"
#include "monsters.h"
#include "shake.h"
#include "decals.h"
#include "gamerules.h"
#include "tf_mode.h"
#include "game.h"
#include "hltv.h"
#include "user_messages.h"
#include "tf_killcam_server.h"
#include "tf_radar.h"
#include "ropes/CRope.h"
#include "mathlib.h"
#include "cycler_weapon.h"
#include <algorithm>
#include "weapons/tf_loadout.h"
#include "tf_loadout_server.h"
#include "tf_vip_server.h"
#include "tf_ghost_server.h"
#include "tf_zombie_server.h"
#include "tf_zombie_rules.h"
#include "tf_vip_rules.h"
#include "weapons/tf_back_weapon.h"
#include "weapons/tf_weapon_pose.h"
#include "weapons/tf_player_anim.h"
#include "tf_kill_mark_server.h"
#include "nav/tf_nav_learn.h"	// P15cb.5
#include "tf_spectate.h"	// P15ca.15
#include "tf_hostage_server.h"	// P15cm.3: the 15 m call
#include "tf_corpse_rules.h"	// P15bm.1
#include "tf_gore.h"	// P15bp.1
#include "tf_knockback.h"	// P15cd.3
#include "tf_damage_bits.h"	// P15cd.2
#include "tf_game_mode.h"
#include "tf_armour.h"	// P15bv.3
#include "weapons/tf_ammo.h"
#include "weapons/tf_ballistics.h"
#include "weapons/tf_shield.h"
#include "tf_shield_server.h"
#include "weapons/tf_speed.h"
#include "tf_bomb.h"
#include "tf_eye_server.h"
#include "weapons/tf_scope.h"
#include "weapons/tf_weapon_select.h"
#include "weapons/tf_grenade.h"
#include "weapons/tf_flashbang.h"
#include "weapons/tf_weapon_registry.h"
#include "tf_player_grenade.h"
#include "weapons/tf_grenade_weapon.h"
#include "weapons/tf_player_anim.h"
#include "tf_server_switch.h"
#include "tf_magazines_server.h"
#include "weapons/tf_magazines.h"
#include "tf_kill_mark_server.h"

// #define DUCKFIX

extern DLL_GLOBAL ULONG		g_ulModelIndexPlayer;
extern DLL_GLOBAL BOOL		g_fGameOver;
extern DLL_GLOBAL	BOOL	g_fDrawLines;
int gEvilImpulse101;
extern DLL_GLOBAL int		g_iSkillLevel, gDisplayTitle;


BOOL gInitHUD = TRUE;

extern void CopyToBodyQue( CBaseEntity *pCorpse );
extern CBaseEntity *CopyToBodyQue( CBaseEntity *pCorpse, float hideAt );	// P15bm.1
extern void respawn( CBaseEntity *pClient, BOOL fCopyCorpse );
extern Vector VecBModelOrigin(entvars_t *pevBModel );
extern edict_t *EntSelectSpawnPoint( CBaseEntity *pPlayer );

// the world node graph
extern CGraph	WorldGraph;

#define TRAIN_ACTIVE	0x80 
#define TRAIN_NEW		0xc0
#define TRAIN_OFF		0x00
#define TRAIN_NEUTRAL	0x01
#define TRAIN_SLOW		0x02
#define TRAIN_MEDIUM	0x03
#define TRAIN_FAST		0x04 
#define TRAIN_BACK_SLOW	0x05
#define TRAIN_BACK_MEDIUM	0x06
#define TRAIN_BACK_FAST	0x07
#define TRAIN_LOCKED	0x08


// Global Savedata for player
BEGIN_DATADESC( CBasePlayer )

	DEFINE_FIELD( m_tfTeam, FIELD_INTEGER ),
	DEFINE_FIELD( m_tfLookTeam, FIELD_INTEGER ),
	DEFINE_FIELD( m_tfZombieClass, FIELD_INTEGER ),	// P15ci.2
	DEFINE_FIELD( m_iTfArmorKind, FIELD_INTEGER ),
	DEFINE_FIELD( m_afButtonLast, FIELD_INTEGER ),
	DEFINE_FIELD( m_afButtonPressed, FIELD_INTEGER ),
	DEFINE_FIELD( m_afButtonReleased, FIELD_INTEGER ),

	DEFINE_AUTO_ARRAY( m_rgItems, FIELD_INTEGER ),
	DEFINE_FIELD( m_afPhysicsFlags, FIELD_INTEGER ),

	DEFINE_FIELD( m_flTimeStepSound, FIELD_TIME ),
	DEFINE_FIELD( m_flTimeWeaponIdle, FIELD_TIME ),
	DEFINE_FIELD( m_flSwimTime, FIELD_TIME ),
	DEFINE_FIELD( m_flDuckTime, FIELD_TIME ),
	DEFINE_FIELD( m_flWallJumpTime, FIELD_TIME ),

	DEFINE_FIELD( m_lastDamageAmount, FIELD_INTEGER ),

	DEFINE_AUTO_ARRAY( m_rgpPlayerItems, FIELD_CLASSPTR ),
	DEFINE_FIELD( m_pActiveItem, FIELD_CLASSPTR ),
	DEFINE_FIELD( m_pLastItem, FIELD_CLASSPTR ),
	DEFINE_FIELD( m_pTfPendingItem, FIELD_CLASSPTR ),
	
	DEFINE_AUTO_ARRAY( m_rgAmmo, FIELD_INTEGER ),
	DEFINE_FIELD( m_idrowndmg, FIELD_INTEGER ),
	DEFINE_FIELD( m_idrownrestored, FIELD_INTEGER ),
	DEFINE_FIELD( m_tSneaking, FIELD_TIME ),

	DEFINE_FIELD( m_iTrain, FIELD_INTEGER ),
	DEFINE_FIELD( m_bitsHUDDamage, FIELD_INTEGER ),
	DEFINE_FIELD( m_flFallVelocity, FIELD_FLOAT ),
	DEFINE_FIELD( m_iTargetVolume, FIELD_INTEGER ),
	DEFINE_FIELD( m_iWeaponVolume, FIELD_INTEGER ),
	DEFINE_FIELD( m_iExtraSoundTypes, FIELD_INTEGER ),
	DEFINE_FIELD( m_iWeaponFlash, FIELD_INTEGER ),
	DEFINE_FIELD( m_fLongJump, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_iInCarState, FIELD_INTEGER ),
	DEFINE_FIELD( m_fInitHUD, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_tbdPrev, FIELD_TIME ),

	DEFINE_FIELD( m_pTank, FIELD_EHANDLE ),
	DEFINE_FIELD( m_pMonitor, FIELD_EHANDLE ),
	DEFINE_FIELD( m_pHoldableItem, FIELD_EHANDLE ),
	DEFINE_FIELD( m_pVehicle, FIELD_EHANDLE ),
	DEFINE_FIELD( m_iHideHUD, FIELD_INTEGER ),
	DEFINE_FIELD( m_iFOV, FIELD_INTEGER ),

	DEFINE_FIELD( m_iRainDripsPerSecond, FIELD_INTEGER ),
	DEFINE_FIELD( m_flRainWindX, FIELD_FLOAT ),
	DEFINE_FIELD( m_flRainWindY, FIELD_FLOAT ),
	DEFINE_FIELD( m_flRainRandX, FIELD_FLOAT ),
	DEFINE_FIELD( m_flRainRandY, FIELD_FLOAT ),

	DEFINE_FIELD( m_iRainIdealDripsPerSecond, FIELD_INTEGER ),
	DEFINE_FIELD( m_flRainIdealWindX, FIELD_FLOAT ),
	DEFINE_FIELD( m_flRainIdealWindY, FIELD_FLOAT ),
	DEFINE_FIELD( m_flRainIdealRandX, FIELD_FLOAT ),
	DEFINE_FIELD( m_flRainIdealRandY, FIELD_FLOAT ),

	DEFINE_FIELD( m_flRainEndFade, FIELD_TIME ),
	DEFINE_FIELD( m_flRainNextFadeUpdate, FIELD_TIME ),

	DEFINE_AUTO_ARRAY( m_hKeyCatchers, FIELD_EHANDLE ),
	DEFINE_FIELD( m_iNumKeyCatchers, FIELD_INTEGER ),
 
	// holdable item stuff
	DEFINE_FIELD( m_vecHoldableItemPosition, FIELD_VECTOR ),
	DEFINE_FIELD( m_flHoldableItemDistance, FIELD_FLOAT ),
	
	DEFINE_FIELD( m_nCustomSprayFrames, FIELD_INTEGER ),
	DEFINE_AUTO_ARRAY( m_szAnimExtention, FIELD_CHARACTER ),
	DEFINE_FUNCTION( PlayerDeathThink ),
	DEFINE_FIELD( m_iSndRoomtype, FIELD_INTEGER ),
	DEFINE_FIELD( m_flFlashMuffleEnd, FIELD_TIME ),
	DEFINE_FIELD( m_vecTfSpawnPoint, FIELD_VECTOR ),	// P15aq.1
	DEFINE_FIELD( m_fTfHasSpawnPoint, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_fTfWeaponUsed, FIELD_BOOLEAN ),
END_DATADESC()	

LINK_ENTITY_TO_CLASS( player, CBasePlayer );



void CBasePlayer :: Pain( void )
{
	if( tf_zombie_server::PainSound( this ))	// P15ci.2: a zombie's own pain sound
		return;
	float	flRndSound;//sound randomizer

	flRndSound = RANDOM_FLOAT ( 0 , 1 ); 
	
	if ( flRndSound <= 0.33 )
		EMIT_SOUND(ENT(pev), CHAN_VOICE, "player/pl_pain5.wav", 1, ATTN_NORM);
	else if ( flRndSound <= 0.66 )	
		EMIT_SOUND(ENT(pev), CHAN_VOICE, "player/pl_pain6.wav", 1, ATTN_NORM);
	else
		EMIT_SOUND(ENT(pev), CHAN_VOICE, "player/pl_pain7.wav", 1, ATTN_NORM);
}

/* 
 *
 */
Vector VecVelocityForDamage(float flDamage)
{
	Vector vec(RANDOM_FLOAT(-100,100), RANDOM_FLOAT(-100,100), RANDOM_FLOAT(200,300));

	if (flDamage > -50)
		vec = vec * 0.7;
	else if (flDamage > -200)
		vec = vec * 2;
	else
		vec = vec * 10;
	
	return vec;
}

//-----------------------------------------------------------------------------
// Sets the view angles
//-----------------------------------------------------------------------------
void CBasePlayer :: SnapEyeAngles( const Vector &viewAngles )
{
	pev->v_angle = viewAngles;
	pev->fixangle = TRUE;
}

int TrainSpeed(int iSpeed, int iMax)
{
	float fSpeed, fMax;
	int iBack, iRet = 0;

	fMax = (float)iMax;
	fSpeed = iSpeed;

	fSpeed = fSpeed/fMax;
	iBack = (fSpeed < 0.0f) ? 1 : 0;
	fSpeed = fabs( fSpeed );

	if (iSpeed == 0)
		iRet = TRAIN_NEUTRAL;
	else if (fSpeed < 0.33)
		iRet = (iBack) ? TRAIN_BACK_SLOW : TRAIN_SLOW;
	else if (fSpeed < 0.66)
		iRet = (iBack) ? TRAIN_BACK_MEDIUM : TRAIN_MEDIUM;
	else
		iRet = (iBack) ? TRAIN_BACK_FAST : TRAIN_FAST;

	return iRet;
}

void CBasePlayer :: DeathSound( void )
{
	if( tf_zombie_server::DeathSound( this ))	// P15ci.2: a zombie's own death sound
		return;
	// water death sounds
	/*
	if (pev->waterlevel == 3)
	{
		EMIT_SOUND(ENT(pev), CHAN_VOICE, "player/h2odeath.wav", 1, ATTN_NONE);
		return;
	}
	*/

	// temporarily using pain sounds for death sounds
	switch (RANDOM_LONG(1,5)) 
	{
	case 1: 
		EMIT_SOUND(ENT(pev), CHAN_VOICE, "player/pl_pain5.wav", 1, ATTN_NORM);
		break;
	case 2: 
		EMIT_SOUND(ENT(pev), CHAN_VOICE, "player/pl_pain6.wav", 1, ATTN_NORM);
		break;
	case 3: 
		EMIT_SOUND(ENT(pev), CHAN_VOICE, "player/pl_pain7.wav", 1, ATTN_NORM);
		break;
	}
	// P11b: no HEV death flatline
}

// override takehealth
// bitsDamageType indicates type of damage healed. 

int CBasePlayer :: TakeHealth( float flHealth, int bitsDamageType )
{
	return CBaseMonster :: TakeHealth (flHealth, bitsDamageType);

}

Vector CBasePlayer :: GetGunPosition( )
{
	return EyePosition();
}

//=========================================================
// TraceAttack
//=========================================================
void CBasePlayer :: TraceAttack( entvars_t *pevAttacker, float flDamage, Vector vecDir, TraceResult *ptr, int bitsDamageType)
{
	if ( pev->takedamage )
	{
		// P15az.13: a blast (RadiusDamage traces to the body and meets some hit group) is never a head, stomach or leg hit: generic, x1
		const int hitgroup = tf_ballistics::EffectiveHitgroup( ptr->iHitgroup, ( bitsDamageType & DMG_BLAST ) != 0 );
		m_LastHitGroup = hitgroup;
		m_iTfDamageHitgroup = hitgroup;	// P15bv.3: TakeDamage (via ApplyMultiDamage) reads it for the armour; a multi-pellet shot ends with the last pellet's group

		// P11c: CS hit group multipliers (head x4, stomach x1.25, legs x0.75, others x1) for every bullet hitting a
		// player. [RGD] player.cpp:722-790; OQ-P3 approved.
		flDamage *= tf_ballistics::PlayerHitgroupMultiplier( hitgroup );

		if ( ptr->iHitgroup != tf_ballistics::kHitShield )	// P15az.6: a bullet the shield stopped bleeds nothing (the shield spark was shown at the stop point)
		{
			SpawnBlood(ptr->vecEndPos, BloodColor(), flDamage);// a little surface blood.
			TraceBleed( flDamage, vecDir, ptr, bitsDamageType );
		}
		AddMultiDamage( pevAttacker, this, flDamage, bitsDamageType );
	}
}

/*
	Take some damage.  
	NOTE: each call to TakeDamage with bitsDamageType set to a time-based damage
	type will cause the damage time countdown to be reset.  Thus the ongoing effects of poison, radiation
	etc are implemented with subsequent calls to TakeDamage using DMG_GENERIC.
*/

// P15bv.3: the armour is the Counter-Strike model (game_shared/tf_armour.h); the Half-Life ARMOR_RATIO 0.2 / ARMOR_BONUS and the multiplayer-only blast x2 are gone

// P15ba.3 (D4): the VIP holds up to 200 armour, everyone else 100
int CBasePlayer :: ArmourCap( void ) const
{
	return tf_vip_rules::ArmourCap( g_pGameRules && g_pGameRules->Mode() && g_pGameRules->Mode()->IsVip( this ));
}

int CBasePlayer :: TakeDamage( entvars_t *pevInflictor, entvars_t *pevAttacker, float flDamage, int bitsDamageType )
{
	// the HEV suit voice and its diagnosis were removed in P11b
	int fTookDamage;
	// P15bv.3: the hit group TraceAttack set for this damage (generic when the damage did not come through it); read first so it never leaks into a later call
	const int iHitgroup = m_iTfDamageHitgroup;
	m_iTfDamageHitgroup = tf_ballistics::kHitGeneric;

	// P15cj.1 (human 2026-12-24): a living ghost is immune to concussion (the flashbang): nothing happens, a ghost bot does not even note a hit
	if ( flDamage > 0 && tf_ghost_server::ImmuneToDamage( this, bitsDamageType, flDamage ))
		return 0;

	if ( flDamage > 0 && FBitSet( pev->flags, FL_FAKECLIENT ))
		tf_bot_manager::OnDamaged( this, pevInflictor, pevAttacker, flDamage );	// P15o phase B: the Hit knowledge of a bot

	// Already dead
	if ( !IsAlive() )
		return 0;
	// go take the damage first

	
	CBaseEntity *pAttacker = CBaseEntity::Instance(pevAttacker);

	if ( !g_pGameRules->FPlayerCanTakeDamage( this, pAttacker ) )
	{
		// Refuse the damage
		return 0;
	}

	// P15ci.3 (D3.6a, Z17): a human's grenade on a living zombie is noted in the log (a Zombie match only)
	if ( flDamage > 0 && tf_zombie_server::MatchOn())
		tf_zombie_server::NoteGrenadeDamage( this, pAttacker, tf_damage_kind::FromBits( bitsDamageType, TF_DamageMasks()), flDamage );

	// P15az.6: melee and blast damage that crosses the shield (held in front, or on the back) loses the shield's damage reduction; a bullet was reduced in the bullet loop
	if ( tf_shield::HookReduces( bitsDamageType, DMG_BULLET, DMG_SLASH, DMG_CLUB, DMG_BLAST | DMG_CONCUSSION ) )
	{
		flDamage = tf_shield_server::FilterDamage( this, pevInflictor, pevAttacker, flDamage, bitsDamageType );
		if ( flDamage < 1.0f )
			return 0;	// the shield stopped it all: no pain, no punch, no blood
	}

	// keep track of amount of damage last sustained
	m_lastDamageAmount = flDamage;

	// Armor (P15bv.3): the Counter-Strike model, the same in single-player and multiplayer, for humans, bots and the VIP. Armour with no kind (the HL battery) protects like Kevlar.
	if ( pev->armorvalue > 0 )
	{
		using tf_loadout_choice::ArmorKind;
		const ArmorKind kind = (ArmorKind)m_iTfArmorKind;
		int weaponId = 0;
		CBaseEntity *pWho = CBaseEntity::Instance( pevAttacker );
		if ( pWho && pWho->IsPlayer() && ((CBasePlayer *)pWho)->m_pActiveItem )
			weaponId = ((CBasePlayer *)pWho)->m_pActiveItem->iWeaponID();
		const float flBefore = flDamage, armourBefore = pev->armorvalue;
		const tf_damage_kind::Kind dmgKind = tf_damage_kind::FromBits( bitsDamageType, TF_DamageMasks());	// P15cd.2: explosion 2 %, concussion nothing
		const tf_armour::Result res = tf_armour::Absorb( flDamage, pev->armorvalue, iHitgroup, kind == ArmorKind::None ? ArmorKind::Kevlar : kind,
			( bitsDamageType & ( DMG_FALL | DMG_DROWN )) != 0, tf_armour::PenetrationFor( weaponId ), dmgKind );
		flDamage = res.healthDamage;
		pev->armorvalue = res.armourLeft;
		if ( pev->armorvalue <= 0 )
			m_iTfArmorKind = (int)ArmorKind::None;	// the helmet is gone with the armour
#ifdef TF_DEV_TESTS
		if ( flBefore != flDamage || armourBefore != pev->armorvalue )
			ALERT( at_console, "TFARMOUR hit p=%d group=%d kind=%s dmgkind=%s dmg=%.1f health-%.1f armour-%.1f left=%.1f%s", entindex(), iHitgroup, tf_loadout_choice::ArmorKindName( kind ), tf_damage_kind::Name( dmgKind ), flBefore, flDamage, armourBefore - pev->armorvalue, pev->armorvalue, "\n" );
#else
		(void)flBefore; (void)armourBefore;
#endif
	}

	// this cast to INT is critical!!! If a player ends up with 0.5 health, the engine will get that
	// as an int (zero) and think the player is dead! (this will incite a clientside screentilt, etc)
	const float tfHealthBefore = pev->health;		// P15cb.5
	if ( pAttacker && pAttacker->IsPlayer() && pAttacker != this )
		tf_bot_manager::OnDamageDealt( (CBasePlayer *)pAttacker, this, flDamage );	// P15cf.9 (D9.8): a Special Force bot's bullet hurt a ghost
	tf_zombie_server::NoteDamage( this, flDamage );	// P15ci.8: any damage the server accepted holds a zombie's healing for 3 s
	fTookDamage = CBaseMonster::TakeDamage(pevInflictor, pevAttacker, (int)flDamage, bitsDamageType);
	if( fTookDamage && pev->health < tfHealthBefore )
		tf_nav_learn::OnHurt( this, pevAttacker, tfHealthBefore - pev->health );		// P15cb.5

	// reset damage time countdown for each type of time based damage player just sustained

	{
		for (int i = 0; i < CDMG_TIMEBASED; i++)
			if (bitsDamageType & (DMG_PARALYZE << i))
				m_rgbTimeBasedDamage[i] = 0;
	}

	// tell director about it
	MESSAGE_BEGIN( MSG_SPEC, SVC_DIRECTOR );
		WRITE_BYTE ( 9 );	// command length in bytes
		WRITE_BYTE ( DRC_CMD_EVENT );	// take damage event
		WRITE_SHORT( ENTINDEX(this->edict()) );	// index number of primary entity
		WRITE_SHORT( ENTINDEX(ENT(pevInflictor)) );	// index number of secondary entity
		WRITE_LONG( 5 );   // eventflags (priority and flags)
	MESSAGE_END();


	// P11b: the HEV suit diagnosis voice is gone. Remember the damage bits for the client HUD.
	m_bitsDamageType |= bitsDamageType;
	m_bitsHUDDamage = -1;

	pev->punchangle.x = -2;

	return fTookDamage;
}

//=========================================================
// TF_DropLoadoutWeapons - P11d / P15cw.4: the multiplayer death drop (GR_PLR_DROP_GUN_TF). Every weapon whose slot rule says dropOnDeath
// (primary, then secondary) goes into its own box with its loaded rounds and (P15t, reversing P12m) the player's reserve of its ammo type.
// Nothing else leaves him (no RemoveAllItems here): a death removes the rest, an infection (P15cw.4) lets Zombify do it. Returns the boxes dropped.
//=========================================================
int CBasePlayer::TF_DropLoadoutWeapons( const char *why )
{
	int i;
	CBasePlayerItem *rgpItems[ 20 ];
	int rgSlots[ 20 ];
	tf_loadout::DropOverride rgOverrides[ 20 ];	// P15as: a melee weapon's own droppable property wins over its slot's rule
	int nItems = 0;

	for ( i = 0 ; i < MAX_ITEM_TYPES ; i++ )
	{
		for ( CBasePlayerItem *pCarried = m_rgpPlayerItems[ i ] ; pCarried && nItems < 20 ; pCarried = pCarried->m_pNext )
		{
			const int iId = pCarried->iWeaponID();
			rgpItems[ nItems ] = pCarried;
			rgSlots[ nItems ] = ( iId >= 0 && iId < MAX_WEAPONS ) ? CBaseWeaponContext::ItemInfoArray[ iId ].iSlot : -1;
			rgOverrides[ nItems ] = (tf_loadout::DropOverride)pCarried->TF_DropOverride();
			nItems++;
		}
	}

	int rgDrop[ 8 ];
	const int nDrop = tf_loadout::ChooseDeathDrops( rgSlots, rgOverrides, nItems, rgDrop, 8 );

	// P15t: each dropped weapon's box carries its magazine plus the dead player's reserve of its ammo type; a type shared by two dropped
	// weapons (MAC-10 + USP: 45acp) goes in the first box only (the primary's)
	int rgAmmoType[ 8 ], rgPacked[ 8 ], rgReserve[ MAX_AMMO_SLOTS ];
	for ( i = 0 ; i < MAX_AMMO_SLOTS ; i++ )
		rgReserve[ i ] = m_rgAmmo[ i ];
	for ( i = 0 ; i < nDrop ; i++ )
	{
		const char *szAmmo = rgpItems[ rgDrop[ i ] ]->pszAmmo1();
		rgAmmoType[ i ] = ( szAmmo && *szAmmo ) ? GetAmmoIndex( szAmmo ) : -1;
	}
	tf_loadout::DropReserveSplit( rgAmmoType, nDrop, rgReserve, MAX_AMMO_SLOTS, rgPacked );

	UTIL_MakeVectors( Vector( 0, GetAbsAngles().y, 0 ));	// yaw only, so the boxes sit side by side

	for ( i = 0 ; i < nDrop ; i++ )
	{
		// box 0 left, box 1 right (a lone box in the middle), so two boxes neither overlap nor trigger each other
		const float flSide = ( nDrop == 1 ) ? 0.0f : ( ( i % 2 == 0 ) ? -12.0f : 12.0f ) * ( 1 + i / 2 );
		const Vector vecOrigin = GetAbsOrigin() + gpGlobals->v_right * flSide;
		const Vector vecVelocity = GetAbsVelocity() * 1.2f + gpGlobals->v_right * ( flSide < 0 ? -40.0f : ( flSide > 0 ? 40.0f : 0.0f ));

		TF_DropWeaponInBox( rgpItems[ rgDrop[ i ] ], vecOrigin, vecVelocity, true, rgPacked[ i ] );
	}

	ALERT( at_aiconsole, "TFDROP %s: %d weapon(s) dropped\n", why, nDrop );
	return nDrop;
}

//=========================================================
// PackDeadPlayerItems - call this when a player dies to
// pack up the appropriate weapons and ammo items, and to
// destroy anything that shouldn't be packed.
//
// This is pretty brute force :(
//=========================================================
void CBasePlayer::PackDeadPlayerItems( void )
{
	int iWeaponRules;
	int iAmmoRules;
	int i;
	CBasePlayerWeapon *rgpPackWeapons[ 20 ];// 20 hardcoded for now. How to determine exactly how many weapons we have?
	int iPackAmmo[ MAX_AMMO_SLOTS + 1];
	int iPW = 0;// index into packweapons array
	int iPA = 0;// index into packammo array

	memset(rgpPackWeapons, NULL, sizeof(rgpPackWeapons) );
	memset(iPackAmmo, -1, sizeof(iPackAmmo) );

	// get the game rules 
	iWeaponRules = g_pGameRules->DeadPlayerWeapons( this );
 	iAmmoRules = g_pGameRules->DeadPlayerAmmo( this );

	// P11d: the Tactical Force multiplayer death drop (shared with the infection drop of P15cw.4)
	if ( iWeaponRules == GR_PLR_DROP_GUN_TF )
	{
		TF_DropLoadoutWeapons( "death" );
		RemoveAllItems( TRUE );	// whatever was not dropped (and the ammo nothing carries) is lost
		return;
	}

	if ( iWeaponRules == GR_PLR_DROP_GUN_NO && iAmmoRules == GR_PLR_DROP_AMMO_NO )
	{
		// nothing to pack. Remove the weapons and return. Don't call create on the box!
		RemoveAllItems( TRUE );
		return;
	}

// go through all of the weapons and make a list of the ones to pack
	for ( i = 0 ; i < MAX_ITEM_TYPES ; i++ )
	{
		if ( m_rgpPlayerItems[ i ] )
		{
			// there's a weapon here. Should I pack it?
			CBasePlayerItem *pPlayerItem = m_rgpPlayerItems[ i ];

			while ( pPlayerItem )
			{
				switch( iWeaponRules )
				{
				case GR_PLR_DROP_GUN_ACTIVE:
					if ( m_pActiveItem && pPlayerItem == m_pActiveItem )
					{
						// this is the active item. Pack it.
						rgpPackWeapons[ iPW++ ] = (CBasePlayerWeapon *)pPlayerItem;
					}
					break;

				case GR_PLR_DROP_GUN_ALL:
					rgpPackWeapons[ iPW++ ] = (CBasePlayerWeapon *)pPlayerItem;
					break;

				default:
					break;
				}

				pPlayerItem = pPlayerItem->m_pNext;
			}
		}
	}

// now go through ammo and make a list of which types to pack.
	if ( iAmmoRules != GR_PLR_DROP_AMMO_NO )
	{
		for ( i = 0 ; i < MAX_AMMO_SLOTS ; i++ )
		{
			if ( m_rgAmmo[ i ] > 0 )
			{
				// player has some ammo of this type.
				switch ( iAmmoRules )
				{
				case GR_PLR_DROP_AMMO_ALL:
					iPackAmmo[ iPA++ ] = i;
					break;

				case GR_PLR_DROP_AMMO_ACTIVE:
					if ( m_pActiveItem && i == m_pActiveItem->PrimaryAmmoIndex() ) 
					{
						// this is the primary ammo type for the active weapon
						iPackAmmo[ iPA++ ] = i;
					}
					else if ( m_pActiveItem && i == m_pActiveItem->SecondaryAmmoIndex() ) 
					{
						// this is the secondary ammo type for the active weapon
						iPackAmmo[ iPA++ ] = i;
					}
					break;

				default:
					break;
				}
			}
		}
	}

	// P11l: a box with no weapon in it is never created; the ammo is discarded
	if ( iPW == 0 )
	{
		ALERT( at_aiconsole, "TFDROP legacy death box skipped: no weapon to pack (ammo discarded)\n" );
		RemoveAllItems( TRUE );
		return;
	}

	// create a box to pack the stuff into.
	CWeaponBox *pWeaponBox = (CWeaponBox *)CBaseEntity::Create( "weaponbox", GetAbsOrigin(), GetAbsAngles(), edict() );

	Vector vecAngles = pWeaponBox->GetAbsAngles();

	vecAngles.x = 0;// don't let weaponbox tilt.
	vecAngles.z = 0;

	pWeaponBox->SetAbsAngles( vecAngles );
	pWeaponBox->SetThink( &CWeaponBox::Kill );
	pWeaponBox->SetNextThink( 120 );

	// back these two lists up to their first elements
	iPA = 0;
	iPW = 0;

	// pack the ammo
	while ( iPackAmmo[iPA] != -1 )
	{
		pWeaponBox->PackAmmo( MAKE_STRING( CBaseWeaponContext::AmmoInfoArray[iPackAmmo[iPA]].pszName ), m_rgAmmo[iPackAmmo[iPA]] );
		iPA++;
	}

	// now pack all of the items in the lists
	while ( rgpPackWeapons[iPW] )
	{
		// weapon unhooked from the player. Pack it into der box.
		pWeaponBox->PackWeapon( rgpPackWeapons[iPW] );

		iPW++;
	}

	pWeaponBox->SetModelOfContents();	// P11l: show the first packed weapon (removes the box if none has a model)
	pWeaponBox->SetAbsVelocity( GetAbsVelocity() * 1.2 ); // weaponbox has player's velocity, then some.
	tf_dropped_server::OnDropped( pWeaponBox );	// P15bd.1: the legacy death box counts toward the cap too

	RemoveAllItems( TRUE );// now strip off everything that wasn't handled by the code above.
}

void CBasePlayer::RemoveAllItems( BOOL removeCycler )
{
	TF_CancelPendingSwitch( "remove-all", false );	// P15p
	if (m_pActiveItem)
	{
		ResetAutoaim( );
		m_pActiveItem->Holster( );
		m_pActiveItem = NULL;
	}

	m_pLastItem = NULL;

	int i;
	CBasePlayerItem *pPendingItem;
	for (i = 0; i < MAX_ITEM_TYPES; i++)
	{
		m_pActiveItem = m_rgpPlayerItems[i];
		m_rgpPlayerItems[i] = NULL; // clear first: Drop() can re-enter and walk this list
		while (m_pActiveItem)
		{
			pPendingItem = m_pActiveItem->m_pNext; 
			m_pActiveItem->Drop( );
			m_pActiveItem = pPendingItem;
		}
	}
	m_pActiveItem = NULL;

	pev->viewmodel	= 0;
	pev->weaponmodel	= 0;
	
	// P11b: there is no suit to keep. Only the cycler weapon can survive a strip.
	if( !removeCycler && HasWeapon( WEAPON_CYCLER ))
	{
		RemoveAllWeapons();
		AddWeapon( WEAPON_CYCLER );	// leave only cycler
	}
	else
	{
		RemoveAllWeapons();		// clear all the weapons
	}

	for ( i = 0; i < MAX_AMMO_SLOTS;i++)
		m_rgAmmo[i] = 0;

	UpdateClientData();
	// send Selected Weapon Message to our client
	MESSAGE_BEGIN( MSG_ONE, gmsgCurWeapon, NULL, pev );
		WRITE_BYTE(0);
		WRITE_BYTE(0);
		WRITE_BYTE(0);
	MESSAGE_END();
}

/*
 * GLOBALS ASSUMED SET:  g_ulModelIndexPlayer
 *
 * ENTITY_METHOD(PlayerDie)
 */
entvars_t *g_pevLastInflictor;  // Set in combat.cpp.  Used to pass the damage inflictor for death messages.
								// Better solution:  Add as parameter to all Killed() functions.

void CBasePlayer::Killed( entvars_t *pevAttacker, int iGib )
{
	CSound *pSound;

	m_flTfDiedAt = gpGlobals->time;	// P15bm.1
	{	// P15ca.15: who killed him (the spectator's first target)
		CBaseEntity *k = pevAttacker ? CBaseEntity::Instance( pevAttacker ) : nullptr;
		m_iTfKillerIndex = ( k && k->IsPlayer() && k != this ) ? k->entindex() : 0;
	}
	TF_CancelPendingSwitch( "death", false );	// P15p: no holster on death
	TF_DropKeyCancel( "death" );	// P15t

	// P15ac (D10): a grenade with the pin out leaves the hand live (the fuse starts now); one with the pin in is lost with the body. Same for every rules class.
	TF_ReleaseLiveGrenade( this, "death" );

	// Holster weapon immediately, to allow it to cleanup
	if ( m_pActiveItem )
		m_pActiveItem->Holster( );

	tf_nav_learn::OnKilled( this, pevAttacker );	// P15cb.5: runtime learning of danger (single-player and multiplayer alike)
	g_pGameRules->PlayerKilled( this, pevAttacker, g_pevLastInflictor );
	tf_killcam_server::OnKilled( this, pevAttacker, g_pevLastInflictor );	// P15ca.14: the killcam (the scores are updated)

	if ( m_pTank != NULL )
	{
		m_pTank->Use( this, this, USE_OFF, 0 );
		m_pTank = NULL;
	}

	if (m_pMonitor != NULL )
	{
		m_pMonitor->Use( this, this, USE_RESET, 0 );
		m_pMonitor = NULL;
	}

	if (m_pHoldableItem != NULL )
	{
		DropHoldableItem ();
	}

	// this client isn't going to be thinking for a while, so reset the sound until they respawn
	pSound = CSoundEnt::SoundPointerForIndex( CSoundEnt::ClientSoundIndex( edict() ) );
	{
		if ( pSound )
		{
			pSound->Reset();
		}
	}

	SetAnimation( PLAYER_DIE );
	
	m_flRespawnTimer = 0;

	pev->modelindex = m_iTfModelIndex ? m_iTfModelIndex : g_ulModelIndexPlayer;    // don't use eyes (P15c: this player's own model)

	pev->deadflag		= DEAD_DYING;
	tf_ghost_server::SyncPhysKey( this );	// P15cf.8: a dead ghost is no ghost: the key goes back to 0 (a dead player's PostThink does not run it)
	tf_zombie_server::SyncPhysKey( this );	// P15ci.2: the same for a dead zombie (tfzm)
	pev->movetype		= MOVETYPE_TOSS;
	ClearBits( pev->flags, FL_ONGROUND );
	if( tf_knockback::kDeathToss && GetAbsVelocity().z < 10 )	// P15cd.3 (Q3.2): the stock random upward toss of the body is gone
		ApplyAbsVelocityImpulse( Vector( 0, 0, RANDOM_FLOAT(0,300)));


	// send "health" update message to zero
	m_iClientHealth = 0;
	MESSAGE_BEGIN( MSG_ONE, gmsgHealth, NULL, pev );
		WRITE_BYTE( m_iClientHealth );
	MESSAGE_END();

	// Tell Ammo Hud that the player is dead
	MESSAGE_BEGIN( MSG_ONE, gmsgCurWeapon, NULL, pev );
		WRITE_BYTE(0);
		WRITE_BYTE(0XFF);
		WRITE_BYTE(0xFF);
	MESSAGE_END();

	// reset FOV
	pev->fov = m_iFOV = m_iClientFOV = 0;

	MESSAGE_BEGIN( MSG_ONE, gmsgSetFOV, NULL, pev );
		WRITE_BYTE(0);
	MESSAGE_END();


	// UNDONE: Put this in, but add FFADE_PERMANENT and make fade time 8.8 instead of 4.12
	// UTIL_ScreenFade( edict(), Vector(128,0,0), 6, 15, 255, FFADE_OUT | FFADE_MODULATE );

	// P15bp.1 (human 2026-12-16): no gibs. A death the stock rule would gib is a normal death (death sound, death think, body copy).
	if ( tf_gore::StockWouldGib( iGib == GIB_NEVER ? GIB_NEVER : ( iGib == GIB_ALWAYS ? GIB_ALWAYS : GIB_NORMAL ), pev->health, -40.0f ) && !tf_gore::AllowGib() )
	{
		tf_gore::NoteRefused( tf_gore::Kind::GibDeath );
		ALERT( at_console, "TFGORE gib refused ent=%d class=%s igib=%d health=%g -> corpse\n", ENTINDEX( edict() ), STRING( pev->classname ), iGib, pev->health );
	}
	if ( tf_gore::AllowGib() && ( ( pev->health < -40 && iGib != GIB_NEVER ) || iGib == GIB_ALWAYS ) )
	{
		pev->solid			= SOLID_NOT;
		GibMonster();	// This clears pev->model
		pev->effects |= EF_NODRAW;
		return;
	}

	DeathSound();
	tf_corpse_support::Reset( this );	// P15o phase B

	Vector vecAngles = GetAbsAngles();	
	vecAngles.x = 0;
	vecAngles.z = 0;
	SetAbsAngles( vecAngles );

	SetThink( &CBasePlayer::PlayerDeathThink);
	pev->nextthink = gpGlobals->time + 0.1;
}


// P12z: every player is the terror model. The stock engine draws models/player/<model key>/<model key>.mdl in multiplayer and
// (with developer set, and in the menu preview) in single-player too, so the key is forced in both
// P15c: in bomb defuse the key is the team's (terror for Rebel, sas for Special Force when sas.mdl is installed)
void TF_ForcePlayerModelKey( CBasePlayer *pl )
{
	if( !pl )
		return;
	if( strcmp( g_pszTfPlayerModel, tf_player_anim::kPlayerModelPath ))
		return;		// terror.mdl is not installed: the HL model stays
	const char *key = tf_player_anim::kPlayerModelName;
	if( g_pGameRules )
	{
		const char *teamKey = g_pGameRules->Mode()->PlayerModelKey( pl );
		if( teamKey )
			key = teamKey;
	}
	edict_t *ent = pl->edict();
	char *info = g_engfuncs.pfnGetInfoKeyBuffer( ent );
	if( !info || !FStrEq( g_engfuncs.pfnInfoKeyValue( info, "model" ), key ))	// the check stops any loop
	{
		g_engfuncs.pfnSetClientKeyValue( ENTINDEX( ent ), info, "model", (char *)key );
		ALERT( at_aiconsole, "TFPLAYERMODEL key model=%s client=%d\n", key, ENTINDEX( ent ));
	}
}

// P15c: the path of the model this player is drawn with
const char *TF_PlayerModelPath( CBasePlayer *pl )
{
	const char *path = ( pl && g_pGameRules ) ? g_pGameRules->Mode()->PlayerModelPath( pl ) : nullptr;
	return path ? path : g_pszTfPlayerModel;
}

// P12z: the animation set of the active weapon: ak47 for a rifle, rifle while it aims through the scope
const char *CBasePlayer::CurrentAnimExtension()
{
	const char *ext = m_szAnimExtention;
	bool scoped = false;
	if( m_pActiveItem )
	{
		CBasePlayerWeapon *weapon = dynamic_cast<CBasePlayerWeapon *>( m_pActiveItem->GetWeaponPtr() );
		if( weapon && weapon->m_pWeaponContext )
		{
			ext = weapon->m_pWeaponContext->PlayerAnimExtension( m_szAnimExtention );
			scoped = weapon->m_pWeaponContext->IsAimingScoped();
		}
	}
	if( strcmp( ext, m_szLastAnimExt ))
	{
		ALERT( at_aiconsole, "TFPANIM ext=%s->%s zoomed=%d\n", m_szLastAnimExt[0] ? m_szLastAnimExt : "-", ext, scoped ? 1 : 0 );
		strncpy( m_szLastAnimExt, ext, sizeof( m_szLastAnimExt ) - 1 );
		m_szLastAnimExt[sizeof( m_szLastAnimExt ) - 1] = 0;
	}
	return ext;
}

// P12z: a sequence "<prefix><ext>" or -1; a missing name is logged once (never fall back to sequence 0)
static int TF_LookupPlayerSeq( CBasePlayer *player, const char *prefix, const char *ext )
{
	char name[64];
	_snprintf( name, sizeof( name ), "%s%s", prefix, ext );
	name[sizeof( name ) - 1] = 0;
	int seq = player->LookupSequence( name );
	if( seq == -1 )
	{
		static char logged[16][64];
		static int count = 0;
		for( int i = 0; i < count; i++ )
			if( !strcmp( logged[i], name ))
				return -1;
		if( count < 16 )
			strcpy( logged[count++], name );
		ALERT( at_aiconsole, "TFPANIM missing seq=%s\n", name );
	}
	return seq;
}

// Set the activity based on an event or current state
void CBasePlayer::SetAnimation( PLAYER_ANIM playerAnim )
{
	int animDesired;
	float speed;
	int airborne = 0;	// P12z: 1 = ACT_HOP, 2 = ACT_LEAP: the legs jump, the arms keep the weapon
	bool doAim = false;	// P12z: the shoot/reload sequence is missing, play the aim one

	speed = GetAbsVelocity().Length2D();

	if (pev->flags & FL_FROZEN)
	{
		speed = 0;
		playerAnim = PLAYER_IDLE;
	}

	switch (playerAnim) 
	{
	case PLAYER_JUMP:
		m_IdealActivity = ACT_HOP;
		pev->fuser1 = 0.0f;
		break;
	
	case PLAYER_SUPERJUMP:
		m_IdealActivity = ACT_LEAP;
		pev->fuser1 = 0.0f;
		break;
	
	case PLAYER_DIE:
		m_IdealActivity = ACT_DIESIMPLE;
		m_IdealActivity = GetDeathActivity( );
		break;

	case PLAYER_RELOAD:
	case PLAYER_ATTACK1:	
		switch( m_Activity )
		{
		case ACT_HOVER:
		case ACT_SWIM:
		case ACT_HOP:
		case ACT_LEAP:
		case ACT_DIESIMPLE:
			m_IdealActivity = m_Activity;
			break;
		default:
			m_IdealActivity = ( playerAnim == PLAYER_RELOAD ) ? ACT_RELOAD : ACT_RANGE_ATTACK1;
			break;
		}
		break;
	case PLAYER_IDLE:
	case PLAYER_WALK:
		if ( !FBitSet( pev->flags, FL_ONGROUND ) && (m_Activity == ACT_HOP || m_Activity == ACT_LEAP) )	// Still jumping
		{
			m_IdealActivity = m_Activity;
		}
		else if ( pev->waterlevel > 1 )
		{
			if ( speed == 0 )
				m_IdealActivity = ACT_HOVER;
			else
				m_IdealActivity = ACT_SWIM;
		}
		else
		{
			m_IdealActivity = ACT_WALK;
		}
		break;
	}

	const char *ext = CurrentAnimExtension();
	const bool ducking = FBitSet( pev->flags, FL_DUCKING ) != 0;

	switch (m_IdealActivity)
	{
	case ACT_HOP:
	case ACT_LEAP:
		{
			// the upper body keeps the aim/shoot/reload sequence, the gait (below) plays the jump
			const bool upperBody = ( m_Activity == ACT_WALK || m_Activity == ACT_RANGE_ATTACK1 || m_Activity == ACT_RELOAD );
			m_Activity = m_IdealActivity;
			airborne = ( m_IdealActivity == ACT_HOP ) ? 1 : 2;
			animDesired = pev->sequence;
			if( !upperBody )
			{
				int aim = TF_LookupPlayerSeq( this, ducking ? "crouch_aim_" : "ref_aim_", ext );
				if( aim != -1 )
					animDesired = aim;
			}
		}
		break;

	case ACT_HOVER:
	case ACT_SWIM:
	case ACT_DIESIMPLE:
	default:
		if ( m_Activity == m_IdealActivity)
			return;
		m_Activity = m_IdealActivity;

		animDesired = LookupActivity( m_Activity );
		// Already using the desired animation?
		if (pev->sequence == animDesired)
			return;

		pev->gaitsequence = 0;
		pev->sequence		= animDesired;
		pev->frame			= 0;
		ResetSequenceInfo( );
		return;

	case ACT_RANGE_ATTACK1:
		animDesired = TF_LookupPlayerSeq( this, ducking ? "crouch_shoot_" : "ref_shoot_", ext );
		if (animDesired == -1)
		{
			doAim = true;
			animDesired = pev->sequence;
			break;
		}

		if ( pev->sequence != animDesired || !m_fSequenceLoops )
		{
			pev->frame = 0;
		}

		// P13h: no EF_NOINTERP on a shot: it snapped moving remote players (their origin) on every shot; the upper-body transition is a masked blend on the client
		m_Activity = m_IdealActivity;

		pev->sequence		= animDesired;
		ResetSequenceInfo( );
		break;

	case ACT_RELOAD:
		animDesired = TF_LookupPlayerSeq( this, ducking ? "crouch_reload_" : "ref_reload_", ext );
		if (animDesired == -1)
		{
			doAim = true;
			animDesired = pev->sequence;
			break;
		}
		pev->frame = 0;
		m_Activity = ACT_RELOAD;	// P13h: no EF_NOINTERP at the reload start (it snapped moving remote players)
		pev->sequence = animDesired;
		ResetSequenceInfo( );
		m_flTfReloadSeqSeconds = ( m_flFrameRate > 0.0f ) ? 256.0f / m_flFrameRate : 0.0f;	// P13g: the sequence length for the rate
		break;

	case ACT_WALK:
		doAim = true;
		animDesired = pev->sequence;
		break;
	}

	if( doAim )
	{
		const bool holdShoot = ( m_Activity == ACT_RANGE_ATTACK1 && !m_fSequenceFinished );
		// P13g: the reload pose is held until the end time of the reload (a jump or the end of the sequence no longer cuts it)
		const bool holdReload = ( m_flTfReloadPoseEnd > gpGlobals->time );
		if( m_flTfReloadPoseEnd > 0.0f && !holdReload )
			TF_EndReloadPose( "done" );
		if( holdReload && m_fTfReloadDucking != ducking && m_flTfReloadSeqSeconds > 0.0f )
		{
			// P13h: stance change during the reload: the other stance's reload sequence, same frame and rate (the pair has equal frame counts)
			char cur[64], other[64];
			_snprintf( cur, sizeof( cur ), "%s%s", m_fTfReloadDucking ? "crouch_reload_" : "ref_reload_", ext );
			cur[sizeof( cur ) - 1] = 0;
			int seq = tf_player_anim::OtherStanceReload( cur, other, sizeof( other )) ? LookupSequence( other ) : -1;
			if( seq != -1 )
			{
				const float frame = pev->frame, rate = pev->framerate;
				pev->sequence = seq;
				ResetSequenceInfo();
				pev->frame = frame;
				pev->framerate = rate;
				animDesired = seq;
				ALERT( at_aiconsole, "TFPANIM reload stance swap seq=%s frame=%.1f rate=%.4f p=%d\n", other, frame, rate, entindex() );
			}
			else
				ALERT( at_aiconsole, "TFPANIM missing seq=%s\n", other );
			m_fTfReloadDucking = ducking;
		}
		if( holdReload && m_Activity == ACT_HOP && FBitSet( pev->flags, FL_ONGROUND ))
			m_Activity = ACT_RELOAD;	// landed: the upper body is still in the reload
		if( !holdShoot && !holdReload )
		{
			int aim = TF_LookupPlayerSeq( this, ducking ? "crouch_aim_" : "ref_aim_", ext );
			if( aim != -1 )
				animDesired = aim;
			m_Activity = ACT_WALK;
		}
	}

	// P12z: the legs (gait): the CS gaits are idle1, walk, run, crouchrun, crouch_idle, jump, longjump
	pev->gaitsequence = LookupActivity( tf_player_anim::GaitActivity( m_tfLastGait = tf_player_anim::PickGaitHysteresis( ducking, speed, airborne, m_tfLastGait )));

	// Already using the desired animation?
	if (pev->sequence == animDesired)
		return;

	//ALERT( at_console, "Set animation to %d\n", animDesired );
	// Reset to first frame of desired animation
	pev->sequence		= animDesired;
	pev->frame			= 0;
	ResetSequenceInfo( );
}

/*
===========
WaterMove
============
*/
#define AIRTIME	12		// lung full of air lasts this many seconds

void CBasePlayer::WaterMove()
{
	int air;

	if (pev->movetype == MOVETYPE_NOCLIP)
		return;

	if (pev->health < 0)
		return;

	// waterlevel 0 - not in water
	// waterlevel 1 - feet in water
	// waterlevel 2 - waist in water
	// waterlevel 3 - head in water

	if (pev->waterlevel != 3) 
	{
		// not underwater
		
		// play 'up for air' sound
		if (pev->air_finished < gpGlobals->time)
			EMIT_SOUND(ENT(pev), CHAN_VOICE, "player/pl_wade1.wav", 1, ATTN_NORM);
		else if (pev->air_finished < gpGlobals->time + 9)
			EMIT_SOUND(ENT(pev), CHAN_VOICE, "player/pl_wade2.wav", 1, ATTN_NORM);

		pev->air_finished = gpGlobals->time + AIRTIME;
		pev->dmg = 2;

		// if we took drowning damage, give it back slowly
		if (m_idrowndmg > m_idrownrestored)
		{
			// set drowning damage bit.  hack - dmg_drownrecover actually
			// makes the time based damage code 'give back' health over time.
			// make sure counter is cleared so we start count correctly.
			
			// NOTE: this actually causes the count to continue restarting
			// until all drowning damage is healed.

			m_bitsDamageType |= DMG_DROWNRECOVER;
			m_bitsDamageType &= ~DMG_DROWN;
			m_rgbTimeBasedDamage[itbd_DrownRecover] = 0;
		}

	}
	else
	{	// fully under water
		// stop restoring damage while underwater
		m_bitsDamageType &= ~DMG_DROWNRECOVER;
		m_rgbTimeBasedDamage[itbd_DrownRecover] = 0;

		if (pev->air_finished < gpGlobals->time)		// drown!
		{
			if (pev->pain_finished < gpGlobals->time)
			{
				// take drowning damage
				pev->dmg += 1;
				if (pev->dmg > 5)
					pev->dmg = 5;
				TakeDamage(VARS(eoNullEntity), VARS(eoNullEntity), pev->dmg, DMG_DROWN);
				pev->pain_finished = gpGlobals->time + 1;
				
				// track drowning damage, give it back when
				// player finally takes a breath

				m_idrowndmg += pev->dmg;
			} 
		}
		else
		{
			m_bitsDamageType &= ~DMG_DROWN;
		}
	}

	if (!pev->waterlevel)
	{
		if (FBitSet(pev->flags, FL_INWATER))
		{       
			ClearBits(pev->flags, FL_INWATER);
		}
		return;
	}
	
	// make bubbles

	air = (int)(pev->air_finished - gpGlobals->time);
	if (!RANDOM_LONG(0,0x1f) && RANDOM_LONG(0,AIRTIME-1) >= air)
	{
		switch (RANDOM_LONG(0,3))
			{
			case 0:	EMIT_SOUND(ENT(pev), CHAN_BODY, "player/pl_swim1.wav", 0.8, ATTN_NORM); break;
			case 1:	EMIT_SOUND(ENT(pev), CHAN_BODY, "player/pl_swim2.wav", 0.8, ATTN_NORM); break;
			case 2:	EMIT_SOUND(ENT(pev), CHAN_BODY, "player/pl_swim3.wav", 0.8, ATTN_NORM); break;
			case 3:	EMIT_SOUND(ENT(pev), CHAN_BODY, "player/pl_swim4.wav", 0.8, ATTN_NORM); break;
		}
	}

	if (pev->watertype == CONTENT_LAVA)		// do damage
	{
		if (pev->dmgtime < gpGlobals->time)
			TakeDamage(VARS(eoNullEntity), VARS(eoNullEntity), 10 * pev->waterlevel, DMG_BURN);
	}
	else if (pev->watertype == CONTENT_SLIME)		// do damage
	{
		pev->dmgtime = gpGlobals->time + 1;
		TakeDamage(VARS(eoNullEntity), VARS(eoNullEntity), 4 * pev->waterlevel, DMG_ACID);
	}
	
	if (!FBitSet(pev->flags, FL_INWATER))
	{
		SetBits(pev->flags, FL_INWATER);
		pev->dmgtime = 0;
	}
}


// TRUE if the player is attached to a ladder
BOOL CBasePlayer::IsOnLadder( void )
{ 
	return ( pev->movetype == MOVETYPE_FLY );
}

void CBasePlayer::PlayerDeathThink(void)
{
	float flForward;

	// P15ca.15: a dead human who cannot respawn (a team round) watches the round; the spectator state replaces every dead-body rule below
	if( tf_spectate::IsSpectating( this ))
		return;
	if( pev->deadflag == DEAD_DEAD && tf_spectate::MayStart( this, tf_killcam_server::EndTime( this )))	// holdUntil: the killcam end (P15ca.14)
	{
		tf_spectate::Start( this );
		return;
	}

	if (FBitSet(pev->flags, FL_ONGROUND))
	{
		flForward = GetAbsVelocity().Length() - 20;
		if (flForward <= 0)
			SetAbsVelocity( g_vecZero );
		else    
			SetAbsVelocity( flForward * GetAbsVelocity().Normalize() );
	}

	if ( HasWeapons() )
	{
		// we drop the guns here because weapons that have an area effect and can kill their user
		// will sometimes crash coming back from CBasePlayer::Killed() if they kill their owner because the
		// player class sometimes is freed. It's safer to manipulate the weapons once we know
		// we aren't calling into any of their code anymore through the player pointer.
		PackDeadPlayerItems();
	}


	// P15o phase B: a body on a support too thin for it is pushed off while it still animates (a bot respawns right after the animation)
	if ( pev->movetype != MOVETYPE_NONE && tf_corpse_support::Early( this ))
		return;

	if (pev->modelindex && (!m_fSequenceFinished) && (pev->deadflag == DEAD_DYING))
	{
		StudioFrameAdvance( );

		m_flRespawnTimer = gpGlobals->frametime + m_flRespawnTimer;	// time-based: the old per-usercmd counter depended on the client fps
		if ( m_flRespawnTimer < 4.0f )   // Animations should be no longer than this
			return;
	}

	// once we're done animating our death and we're on the ground, we want to set movetype to None so our dead body won't do collisions and stuff anymore
	// this prevents a bug where the dead body would go to a player's head if he walked over it while the dead player was clicking their button to respawn
	// P15o phase B: a body that came to rest on a support too thin for it (a narrow ledge, rail, trim) is pushed off first
	if ( pev->movetype != MOVETYPE_NONE )
	{
		if ( FBitSet(pev->flags, FL_ONGROUND) || tf_corpse_support::Stuck( this ) )
		{
			if ( tf_corpse_support::Hold( this ) )
				return;		// pushed off the thin support: it is falling, the death is not finished
			pev->movetype = MOVETYPE_NONE;
		}
		else if ( tf_corpse_support::Pushed( this ) )
			return;
	}

	if (pev->deadflag == DEAD_DYING)
	{
		// multiplayer: leave a copy of the finished death animation in the body queue
		if ( g_pGameRules->IsMultiplayer() && pev->movetype == MOVETYPE_NONE )
		{
			// P15bm.1: team deathmatch / free-for-all hide the body 5 s after the death (never in the other modes)
			float hideAt = -1.0f;
			const float stay = g_pGameRules->Mode()->CorpseStayTime();
			const tf_corpse_rules::CorpseAction act = tf_corpse_rules::Decide( gpGlobals->time, m_flTfDiedAt, stay, hideAt );
			if( act == tf_corpse_rules::CorpseAction::HideNow )
				ALERT( at_console, "TFCORPSE hide player=%d slot=-1 age=%.1f why=late mode=%s\n", entindex(), gpGlobals->time - m_flTfDiedAt, g_pGameRules->Mode()->Kind() == tf_game_mode::Mode::TeamDeathmatch ? "tdm" : "ffa" );
			else
				CopyToBodyQue( this, act == tf_corpse_rules::CorpseAction::HideAt ? hideAt : -1.0f );
			pev->modelindex = 0;
		}

		pev->deadflag = DEAD_DEAD;
	}
	
	StopAnimation();

	pev->effects |= EF_NOINTERP;
	pev->framerate = 0.0;

	// P15ca.14: a killcam streams or plays: nothing below (respawn, death camera) until it ends
	if ( pev->deadflag == DEAD_DEAD && tf_killcam_server::Holds( this ))
		return;

	BOOL fAnyButtonDown = (pev->button & ~IN_SCORE );
	
	// wait for all buttons released
	if (pev->deadflag == DEAD_DEAD)
	{
		if (fAnyButtonDown)
			return;

		if ( g_pGameRules->FPlayerCanRespawn( this ) )
		{
			m_fDeadTime = gpGlobals->time;
			pev->deadflag = DEAD_RESPAWNABLE;
		}
		
		return;
	}

// if the player has been dead for one second longer than allowed by forcerespawn, 
// forcerespawn isn't on. Send the player off to an intermission camera until they 
// choose to respawn.
	if ( g_pGameRules->IsMultiplayer() && ( gpGlobals->time > (m_fDeadTime + 6) ) && !(m_afPhysicsFlags & PFLAG_OBSERVER) )
	{
		// go to dead camera. 
		StartDeathCam();
	}
	
// wait for any button down,  or mp_forcerespawn is set and the respawn time is up
	if (!fAnyButtonDown 
		&& !( g_pGameRules->IsMultiplayer() && tf_locked_rules::kForceRespawn && (gpGlobals->time > (m_fDeadTime + 5))) )	// P15ax.3: force respawn is on for every server
		return;

	pev->button = 0;
	m_flRespawnTimer = 0;

	//ALERT(at_console, "Respawn\n");

	respawn( this, !(m_afPhysicsFlags & PFLAG_OBSERVER) );// don't copy a corpse if we're in deathcam.
	pev->nextthink = -1;
}

//=========================================================
// StartDeathCam - find an intermission spot and send the
// player off into observer mode
//=========================================================
void CBasePlayer::StartDeathCam( void )
{
	edict_t *pSpot, *pNewSpot;
	int iRand;

	if ( pev->view_ofs == g_vecZero )
	{
		// don't accept subsequent attempts to StartDeathCam()
		return;
	}

	pSpot = FIND_ENTITY_BY_CLASSNAME( NULL, "info_intermission");	

	if ( !FNullEnt( pSpot ) )
	{
		// at least one intermission spot in the world.
		iRand = RANDOM_LONG( 0, 3 );

		while ( iRand > 0 )
		{
			pNewSpot = FIND_ENTITY_BY_CLASSNAME( pSpot, "info_intermission");
			
			if ( pNewSpot )
			{
				pSpot = pNewSpot;
			}

			iRand--;
		}

		CopyToBodyQue( this );
		StartObserver( pSpot->v.origin, pSpot->v.v_angle );
	}
	else
	{
		// no intermission spot. Push them up in the air, looking down at their corpse
		TraceResult tr;
		CopyToBodyQue( this );
		UTIL_TraceLine( GetAbsOrigin(), GetAbsOrigin() + Vector( 0, 0, 128 ), ignore_monsters, edict(), &tr );
		StartObserver( tr.vecEndPos, UTIL_VecToAngles( tr.vecEndPos - GetAbsOrigin()));
		return;
	}
}

void CBasePlayer::StartObserver( Vector vecPosition, Vector vecViewAngle )
{
	m_afPhysicsFlags |= PFLAG_OBSERVER;

	pev->view_ofs = g_vecZero;
	SetAbsAngles( vecViewAngle );
	SnapEyeAngles( vecViewAngle );
	pev->solid = SOLID_NOT;
	pev->takedamage = DAMAGE_NO;
	pev->movetype = MOVETYPE_NONE;
	pev->modelindex = 0;
	UTIL_SetOrigin( this, vecPosition );
}

// 
// PlayerUse - handles USE keypress
//
#define	PLAYER_SEARCH_RADIUS	(float)64

void CBasePlayer::PlayerUse ( void )
{
	// Was use pressed or released?
	if ( ! ((pev->button | m_afButtonPressed | m_afButtonReleased) & IN_USE) )
		return;

	m_afPhysicsFlags &= ~PFLAG_USING;

	// Hit Use on a train?
	if ( m_afButtonPressed & IN_USE )
	{
		if ( m_pTank != NULL )
		{
			// Stop controlling the tank
			// TODO: Send HUD Update
			m_pTank->Use( this, this, USE_OFF, 0 );
			m_pTank = NULL;
			return;
		}
		else if ( m_pVehicle != NULL )
		{
			// Trying to leave vehicle
			m_pVehicle->Use( this, this, USE_OFF, 0 );
			return;
		}
		else if (m_pMonitor != NULL )
		{
			m_pMonitor->Use( this, this, USE_RESET, 0 );
			m_pMonitor = NULL;
			return;
		}
		else if (m_pHoldableItem != NULL )
		{
			DropHoldableItem ();
			return;
		}
		else
		{
			if ( m_afPhysicsFlags & PFLAG_ONTRAIN )
			{
				m_afPhysicsFlags &= ~PFLAG_ONTRAIN;
				m_iTrain = TRAIN_NEW|TRAIN_OFF;
				return;
			}
			else
			{	// Start controlling the train!
				CFuncTrackTrain *pTrain = CFuncTrackTrain::Instance( pev->groundentity );

				if ( pTrain && !(pev->button & IN_JUMP) && FBitSet(pev->flags, FL_ONGROUND) && (pTrain->ObjectCaps() & FCAP_DIRECTIONAL_USE) && pTrain->OnControls( this ))
				{
					m_afPhysicsFlags |= PFLAG_ONTRAIN;
					m_iTrain = TrainSpeed( pTrain->GetSpeed(), pTrain->GetMaxSpeed());

					if( pTrain->IsLockedByMaster( this ))
					{
						m_iTrain = TRAIN_LOCKED;
                                                  }
                                                  else
                                                  {
						if( pTrain->pev->speed == 0 )
							EMIT_SOUND( ENT(pev), CHAN_ITEM, "plats/train_use1.wav", 0.8, ATTN_NORM);
                                                  }
					m_iTrain |= TRAIN_NEW;
					return;
				}
			}
		}
	}

	// P15cm.3 (H15): a hostage under the crosshair within 15 m is called, in front of the normal 64 u search
	if ( ( m_afButtonPressed & IN_USE ) && tf_hostage_server::CallFromCrosshair( this ) )
		return;

	CBaseEntity *pObject = NULL;
	CBaseEntity *pClosest = NULL;
	float flMaxDot = VIEW_FIELD_NARROW;
	TraceResult tr;
	Vector vecLOS;
	float flDot;

	UTIL_MakeVectors( pev->v_angle ); // so we know which way we are facing

	// LRC- try to get an exact entity to use.
	// (is this causing "use-buttons-through-walls" problems? Surely not!)
	UTIL_TraceLine( EyePosition(), EyePosition() + (gpGlobals->v_forward * PLAYER_SEARCH_RADIUS), dont_ignore_monsters, edict(), &tr );

	if( tr.pHit )
	{
		pObject = CBaseEntity::Instance( tr.pHit );
		if( !pObject || !(pObject->ObjectCaps() & ( FCAP_IMPULSE_USE|FCAP_CONTINUOUS_USE|FCAP_ONOFF_USE|FCAP_HOLDABLE_ITEM )))
		{
			pObject = NULL;
		}
	}

	if( !pObject ) //LRC- couldn't find a direct solid object to use, try the normal method
	{	
		while(( pObject = UTIL_FindEntityInSphere( pObject, GetAbsOrigin(), PLAYER_SEARCH_RADIUS )) != NULL )
		{
			int caps = pObject->ObjectCaps();
			if( caps & (FCAP_IMPULSE_USE|FCAP_CONTINUOUS_USE|FCAP_ONOFF_USE|FCAP_HOLDABLE_ITEM) && !( caps & FCAP_ONLYDIRECT_USE ))
			{
				// !!!PERFORMANCE- should this check be done on a per case basis AFTER we've determined that
				// this object is actually usable? This dot is being done for every object within PLAYER_SEARCH_RADIUS
				// when player hits the use key. How many objects can be in that area, anyway? (sjb)
				vecLOS = (VecBModelOrigin( pObject->pev ) - EyePosition());
			
				// This essentially moves the origin of the target to the corner nearest the player to test to see 
				// if it's "hull" is in the view cone
				vecLOS = UTIL_ClampVectorToBox( vecLOS, pObject->pev->size * 0.5 );
			
				flDot = DotProduct (vecLOS , gpGlobals->v_forward);
				if (flDot > flMaxDot )
				{
					// only if the item is in front of the user
					pClosest = pObject;
					flMaxDot = flDot;
//					ALERT( at_console, "%s : %f\n", STRING( pObject->pev->classname ), flDot );
				}
//				ALERT( at_console, "%s : %f\n", STRING( pObject->pev->classname ), flDot );
			}
		}

		pObject = pClosest;
	}

	// Found an object
	if( pObject )
	{
		//!!!UNDONE: traceline here to prevent USEing buttons through walls			
		int caps = pObject->ObjectCaps();

		if ( m_afButtonPressed & IN_USE )
			EMIT_SOUND( ENT(pev), CHAN_ITEM, "common/wpn_select.wav", 0.4, ATTN_NORM);

		if ( ( (pev->button & IN_USE) && (caps & FCAP_CONTINUOUS_USE) ) ||
			 ( (m_afButtonPressed & IN_USE) && (caps & (FCAP_IMPULSE_USE|FCAP_ONOFF_USE)) ) )
		{
			if ( caps & FCAP_CONTINUOUS_USE )
				m_afPhysicsFlags |= PFLAG_USING;

			pObject->Use( this, this, USE_SET, 1 );
		}
		// UNDONE: Send different USE codes for ON/OFF.  Cache last ONOFF_USE object to send 'off' if you turn away
		else if ( (m_afButtonReleased & IN_USE) && (caps & FCAP_ONOFF_USE) )	// BUGBUG This is an "off" use
		{
			pObject->Use( this, this, USE_SET, 0 );
		}
		else if ( (m_afButtonPressed & IN_USE) && (caps & FCAP_HOLDABLE_ITEM) )
		{
			// picked up the item
			PickHoldableItem( pObject );
		}
	}
	else
	{
		if ( m_afButtonPressed & IN_USE )
			EMIT_SOUND( ENT(pev), CHAN_ITEM, "common/wpn_denyselect.wav", 0.4, ATTN_NORM);
	}
}



void CBasePlayer::Jump()
{
	Vector		vecWallCheckDir;// direction we're tracing a line to find a wall when walljumping
	Vector		vecAdjustedVelocity;
	Vector		vecSpot;
	TraceResult	tr;
	
	if (FBitSet(pev->flags, FL_WATERJUMP))
		return;
	
	if (pev->waterlevel >= 2)
	{
		return;
	}

	// jump velocity is sqrt( height * gravity * 2)

	// If this isn't the first frame pressing the jump button, break out.
	if ( !FBitSet( m_afButtonPressed, IN_JUMP ) )
		return;         // don't pogo stick

	if ( !(pev->flags & FL_ONGROUND) || !pev->groundentity )
	{
		return;
	}

// many features in this function use v_forward, so makevectors now.
	UTIL_MakeVectors (GetAbsAngles());

	// ClearBits(pev->flags, FL_ONGROUND);		// don't stairwalk
	
	SetAnimation( PLAYER_JUMP );

	if ( m_fLongJump &&
		(pev->button & IN_DUCK) &&
		( pev->flDuckTime > 0 ) &&
		GetAbsVelocity().Length() > 50 )
	{
		SetAnimation( PLAYER_SUPERJUMP );
	}

	// If you're standing on a conveyor, add it's velocity to yours (for momentum)
	entvars_t *pevGround = VARS(pev->groundentity);
	if ( pevGround && (pevGround->flags & FL_CONVEYOR) )
	{
		ApplyAbsVelocityImpulse( GetBaseVelocity( ));
	}
}

void CBasePlayer::Duck( )
{
	if (pev->button & IN_DUCK) 
	{
		if ( m_IdealActivity != ACT_LEAP )
		{
			SetAnimation( PLAYER_WALK );
		}
	}
}

//
// ID's player as such.
//
int  CBasePlayer::Classify ( void )
{
	return CLASS_PLAYER;
}


void CBasePlayer::AddPoints( int score, BOOL bAllowNegativeScore )
{
	// Positive score always adds
	if ( score < 0 )
	{
		if ( !bAllowNegativeScore )
		{
			if ( pev->frags < 0 )		// Can't go more negative
				return;
			
			if ( -score > pev->frags )	// Will this go negative?
			{
				score = -pev->frags;		// Sum will be 0
			}
		}
	}

	pev->frags += score;

	MESSAGE_BEGIN( MSG_ALL, gmsgScoreInfo );
		WRITE_BYTE( ENTINDEX(edict()) );
		WRITE_SHORT( pev->frags );
		WRITE_SHORT( m_iDeaths );
		WRITE_SHORT( 0 );
		WRITE_SHORT( g_pGameRules->GetTeamIndex( m_szTeamName ) + 1 );
	MESSAGE_END();
}


void CBasePlayer::AddPointsToTeam( int score, BOOL bAllowNegativeScore )
{
	int index = entindex();

	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBaseEntity *pPlayer = UTIL_PlayerByIndex( i );

		if ( pPlayer && i != index )
		{
			if ( g_pGameRules->PlayerRelationship( this, pPlayer ) == GR_TEAMMATE )
			{
				pPlayer->AddPoints( score, bAllowNegativeScore );
			}
		}
	}
}

// P15ca.20: the crosshair name / health / armour readout (UpdateStatusBar, the StatusText and StatusValue messages) is gone: teammates carry their names overhead (tf_name_tags_server)

void CBasePlayer :: TransferReset( void )
{
	// rebuild key-catcheres after changelevel
	// g-cont. may be put in Restore?
	UpdateKeyCatchers();
}

void CBasePlayer :: UpdateKeyCatchers( void )
{
	CBaseEntity *pTarget = UTIL_FindEntityByClassname( NULL, "player_keycatcher" );
	m_iNumKeyCatchers = 0;

	while( pTarget && ( m_iNumKeyCatchers < MAX_KEYCATCHERS ))
	{
		// make sure what key catcher is active
		if( pTarget->pev->button != 0 )
			m_hKeyCatchers[m_iNumKeyCatchers++] = pTarget;
		pTarget = UTIL_FindEntityByClassname( pTarget, "player_keycatcher" );
	}
}

#define CLIMB_SHAKE_FREQUENCY	22	// how many frames in between screen shakes when climbing
#define	MAX_CLIMB_SPEED			200	// fastest vertical climbing speed possible
#define	CLIMB_SPEED_DEC			15	// climbing deceleration rate
#define	CLIMB_PUNCH_X			-7  // how far to 'punch' client X axis when climbing
#define CLIMB_PUNCH_Z			7	// how far to 'punch' client Z axis when climbing

#include "tf_hitbox_pose.h"	// P15ct.9
// P15ct.9: the normal box, unioned with the box a shot scope widened (an arm, a hand or a crouched head drawn outside it must still be reachable by a shot that crosses only that part)
void CBasePlayer::SetObjectCollisionBox( void )
{
	CBaseMonster::SetObjectCollisionBox();
	float mn[3], mx[3];
	if( !tf_hitbox_pose::Expanded( this, mn, mx ))
		return;
	for( int k = 0; k < 3; k++ )
	{
		if( mn[k] < pev->absmin[k] ) pev->absmin[k] = mn[k];
		if( mx[k] > pev->absmax[k] ) pev->absmax[k] = mx[k];
	}
}

void CBasePlayer::PreThink(void)
{
	// P15az.6: the stock engine traces the Counter-Strike shield hitbox (hit group 8, index 21) of a player model unless gamestate is 1 ("shield not drawn"). It sits in front of the left arm of every
	// terror.mdl / sas.mdl, where it would stop a bullet before the shield box of the carried shield (tf_shield_server) is reached: the shield is the p_ model's own box, so the model's is switched off.
	// P15ct.9: ... but only a model whose LAST hit box is that shield box (the engine drops the last one): zombie.mdl's last box is its Bomb body box, traced again
	pev->gamestate = tf_hitbox_pose::SkipLastBoxFor( this );

	int buttonsChanged = (m_afButtonLast ^ pev->button);	// These buttons have changed this frame
	
	// Debounced button codes for pressed/released
	// UNDONE: Do we need auto-repeat?
	m_afButtonPressed =  buttonsChanged & pev->button;		// The changed ones still down are "pressed"
	m_afButtonReleased = buttonsChanged & (~pev->button);	// The ones not down are "released"
	tf_killcam_server::OnButtons( this );	// P15ca.14: Space skips a killcam

	g_pGameRules->PlayerThink( this );

	if ( g_fGameOver )
	{
		m_tfDropKey.Reset();
		tf_intermission_server::JoinerThink( this );	// P15bi.2: the HUD start a joiner has not had yet
		return;         // intermission or finale
	}
	TF_DropKeyThink();	// P15t: the held drop key

	for( int i = 0; i < m_iNumKeyCatchers && ( pev->button || buttonsChanged ); i++ )
	{
		if( m_hKeyCatchers[i] != NULL )
		{
			CPlayerKeyCatcher *pCatch = (CPlayerKeyCatcher *)(CBaseEntity *)m_hKeyCatchers[i];
			if( pCatch ) pCatch->CatchButton( this, pev->button, m_afButtonPressed, m_afButtonReleased );
		}
	}

	UTIL_MakeVectors(pev->v_angle);             // is this still used?
	
	ItemPreFrame( );

	WaterMove();


	// JOHN: checks if new client data (for HUD and view control) needs to be sent to the client
	UpdateClientData();
	
	CheckTimeBasedDamage();

	CheckGeiger();

	if (pev->deadflag >= DEAD_DYING)
	{
		PlayerDeathThink();
		return;
	}

	// So the correct flags get sent to client asap.
	//
	if ( m_afPhysicsFlags & PFLAG_ONTRAIN )
		pev->flags |= FL_ONTRAIN;
	else 
		pev->flags &= ~FL_ONTRAIN;

	//We're on a rope. - Solokiller
	if( m_afPhysicsFlags & PFLAG_ONROPE && m_pRope )
	{
		SetAbsVelocity( g_vecZero );

		const Vector vecAttachPos = m_pRope->GetAttachedObjectsPosition();

		SetAbsOrigin( vecAttachPos );

		Vector vecForce;

		/*
		//TODO: This causes sideways acceleration that doesn't occur in Op4. - Solokiller
		//TODO: should be IN_MOVERIGHT and IN_MOVELEFT - Solokiller
		if( pev->button & IN_DUCK )
		{
			vecForce.x = gpGlobals->v_right.x;
			vecForce.y = gpGlobals->v_right.y;
			vecForce.z = 0;
			
			m_pRope->ApplyForceFromPlayer( vecForce );
		}

		if( pev->button & IN_JUMP )
		{
			vecForce.x = -gpGlobals->v_right.x;
			vecForce.y = -gpGlobals->v_right.y;
			vecForce.z = 0;
			m_pRope->ApplyForceFromPlayer( vecForce );
		}
		*/

		//Determine if any force should be applied to the rope, or if we should move around. - Solokiller
		if( pev->button & ( IN_BACK | IN_FORWARD ) )
		{
			if( ( gpGlobals->v_forward.x * gpGlobals->v_forward.x + 
				gpGlobals->v_forward.y * gpGlobals->v_forward.y - 
				gpGlobals->v_forward.z * gpGlobals->v_forward.z ) <= 0.0 )
			{
				if( m_bIsClimbing )
				{
					const float flDelta = gpGlobals->time - m_flLastClimbTime;
					m_flLastClimbTime = gpGlobals->time;
					if( pev->button & IN_FORWARD )
					{
						if( gpGlobals->v_forward.z < 0.0 )
						{
							if( !m_pRope->MoveDown( flDelta ) )
							{
								//Let go of the rope, detach. - Solokiller
								pev->movetype = MOVETYPE_WALK;
								pev->solid = SOLID_SLIDEBOX;

								m_afPhysicsFlags &= ~PFLAG_ONROPE;
								m_pRope->DetachObject();
								m_pRope = NULL;
								m_bIsClimbing = false;
							}
						}
						else
						{
							m_pRope->MoveUp( flDelta );
						}
					}

					if( pev->button & IN_BACK )
					{
						if( gpGlobals->v_forward.z < 0.0 )
						{
							m_pRope->MoveUp( flDelta );
						}
						else if( !m_pRope->MoveDown( flDelta ) )
						{
							//Let go of the rope, detach. - Solokiller
							pev->movetype = MOVETYPE_WALK;
							pev->solid = SOLID_SLIDEBOX;
							m_afPhysicsFlags &= ~PFLAG_ONROPE;
							m_pRope->DetachObject();
							m_pRope = NULL;
							m_bIsClimbing = false;
						}
					}
				}
				else
				{
					m_bIsClimbing = true;
					m_flLastClimbTime = gpGlobals->time;
				}
			}
			else
			{
				vecForce.x = gpGlobals->v_forward.x;
				vecForce.y = gpGlobals->v_forward.y;
				vecForce.z = 0.0;
				if( pev->button & IN_BACK )
				{
					vecForce.x = -gpGlobals->v_forward.x;
					vecForce.y = -gpGlobals->v_forward.y;
					vecForce.z = 0;
				}
				m_pRope->ApplyForceFromPlayer( vecForce );
				m_bIsClimbing = false;
			}
		}
		else
		{
			m_bIsClimbing = false;
		}

		if( m_afButtonPressed & IN_JUMP )
		{
			//We've jumped off the rope, give us some momentum - Solokiller
			pev->movetype = MOVETYPE_WALK;
			pev->solid = SOLID_SLIDEBOX;
			this->m_afPhysicsFlags &= ~PFLAG_ONROPE;

			Vector vecDir = gpGlobals->v_up * 165.0 + gpGlobals->v_forward * 150.0;

			Vector vecVelocity = m_pRope->GetAttachedObjectsVelocity() * 2;

			vecVelocity = vecVelocity.Normalize();

			vecVelocity = vecVelocity * 200;

			SetAbsVelocity( vecVelocity + vecDir );

			m_pRope->DetachObject();
			m_pRope = NULL;
			m_bIsClimbing = false;
		}
		return;
	}

	// Train speed control
	if ( m_afPhysicsFlags & PFLAG_ONTRAIN )
	{
		CFuncTrackTrain *pTrain = CFuncTrackTrain::Instance( pev->groundentity );
		float vel;
		
		if ( !pTrain )
		{
			TraceResult trainTrace;
			// Maybe this is on the other side of a level transition
			UTIL_TraceLine( GetAbsOrigin(), GetAbsOrigin() + Vector(0,0,-38), ignore_monsters, edict(), &trainTrace );

			// HACKHACK - Just look for the func_tracktrain classname
			if ( trainTrace.flFraction != 1.0 && trainTrace.pHit )
			pTrain = CFuncTrackTrain::Instance( trainTrace.pHit );

			if ( !pTrain || !(pTrain->ObjectCaps() & FCAP_DIRECTIONAL_USE) || !pTrain->OnControls( this ))
			{
				//ALERT( at_error, "In train mode with no train!\n" );
				m_afPhysicsFlags &= ~PFLAG_ONTRAIN;
				m_iTrain = TRAIN_NEW|TRAIN_OFF;
				return;
			}
		}
		else if ( !FBitSet( pev->flags, FL_ONGROUND ) || FBitSet( pTrain->pev->spawnflags, SF_TRACKTRAIN_NOCONTROL ) || (pev->button & (IN_MOVELEFT|IN_MOVERIGHT) ) )
		{
			// Turn off the train if you jump, strafe, or the train controls go dead
			m_afPhysicsFlags &= ~PFLAG_ONTRAIN;
			m_iTrain = TRAIN_NEW|TRAIN_OFF;
			return;
		}

		SetAbsVelocity( g_vecZero );
		vel = 0;
		if ( m_afButtonPressed & IN_FORWARD )
		{
			vel = 1;
			pTrain->Use( this, this, USE_SET, (float)vel );
		}
		else if ( m_afButtonPressed & IN_BACK )
		{
			vel = -1;
			pTrain->Use( this, this, USE_SET, (float)vel );
		}

		if (vel)
		{
			if( pTrain->IsLockedByMaster( this ))
			{
				m_iTrain = TRAIN_LOCKED;
			}
			else
			{
				m_iTrain = TrainSpeed(pTrain->GetSpeed(), pTrain->GetMaxSpeed());
			}
			m_iTrain |= TRAIN_ACTIVE|TRAIN_NEW;
		}

	} else if (m_iTrain & TRAIN_ACTIVE)
		m_iTrain = TRAIN_NEW; // turn off train

	if (pev->button & IN_JUMP)
	{
		// If on a ladder, jump off the ladder
		// else Jump
		Jump();
	}


	// If trying to duck, already ducked, or in the process of ducking
	if ((pev->button & IN_DUCK) || FBitSet(pev->flags,FL_DUCKING) || (m_afPhysicsFlags & PFLAG_DUCKING) )
		Duck();

	if ( !FBitSet ( pev->flags, FL_ONGROUND ) )
	{
		m_flFallVelocity = -GetAbsVelocity().z;
	}

	// StudioFrameAdvance( );//!!!HACKHACK!!! Can't be hit by traceline when not animating?

	// Clear out ladder pointer
	m_hEnemy = NULL;

	if ( m_afPhysicsFlags & PFLAG_ONBARNACLE )
	{
		SetAbsVelocity( g_vecZero );
	}

	if (m_pHoldableItem != NULL)
		UpdateHoldableItem ();
}
/* Time based Damage works as follows: 
	1) There are several types of timebased damage:

		#define DMG_PARALYZE		(1 << 14)	// slows affected creature down
		#define DMG_NERVEGAS		(1 << 15)	// nerve toxins, very bad
		#define DMG_POISON			(1 << 16)	// blood poisioning
		#define DMG_RADIATION		(1 << 17)	// radiation exposure
		#define DMG_DROWNRECOVER	(1 << 18)	// drown recovery
		#define DMG_ACID			(1 << 19)	// toxic chemicals or acid burns
		#define DMG_SLOWBURN		(1 << 20)	// in an oven
		#define DMG_SLOWFREEZE		(1 << 21)	// in a subzero freezer

	2) A new hit inflicting tbd restarts the tbd counter - each monster has an 8bit counter,
		per damage type. The counter is decremented every second, so the maximum time 
		an effect will last is 255/60 = 4.25 minutes.  Of course, staying within the radius
		of a damaging effect like fire, nervegas, radiation will continually reset the counter to max.

	3) Every second that a tbd counter is running, the player takes damage.  The damage
		is determined by the type of tdb.  
			Paralyze		- 1/2 movement rate, 30 second duration.
			Nervegas		- 5 points per second, 16 second duration = 80 points max dose.
			Poison			- 2 points per second, 25 second duration = 50 points max dose.
			Radiation		- 1 point per second, 50 second duration = 50 points max dose.
			Drown			- 5 points per second, 2 second duration.
			Acid/Chemical	- 5 points per second, 10 second duration = 50 points max.
			Burn			- 10 points per second, 2 second duration.
			Freeze			- 3 points per second, 10 second duration = 30 points max.

	4) Certain actions or countermeasures counteract the damaging effects of tbds:

		Armor/Heater/Cooler - Chemical(acid),burn, freeze all do damage to armor power, then to body
							- recharged by suit recharger
		Air In Lungs		- drowning damage is done to air in lungs first, then to body
							- recharged by poking head out of water
							- 10 seconds if swiming fast
		Air In SCUBA		- drowning damage is done to air in tanks first, then to body
							- 2 minutes in tanks. Need new tank once empty.
		Radiation Syringe	- Each syringe full provides protection vs one radiation dosage
		Antitoxin Syringe	- Each syringe full provides protection vs one poisoning (nervegas or poison).
		Health kit			- Immediate stop to acid/chemical, fire or freeze damage.
		Radiation Shower	- Immediate stop to radiation damage, acid/chemical or fire damage.
		
	
*/

// If player is taking time based damage, continue doing damage to player -
// this simulates the effect of being poisoned, gassed, dosed with radiation etc -
// anything that continues to do damage even after the initial contact stops.
// Update all time based damage counters, and shut off any that are done.

// The m_bitsDamageType bit MUST be set if any damage is to be taken.
// This routine will detect the initial on value of the m_bitsDamageType
// and init the appropriate counter.  Only processes damage every second.

//#define PARALYZE_DURATION	30		// number of 2 second intervals to take damage
//#define PARALYZE_DAMAGE		0.0		// damage to take each 2 second interval

//#define NERVEGAS_DURATION	16
//#define NERVEGAS_DAMAGE		5.0

//#define POISON_DURATION		25
//#define POISON_DAMAGE		2.0

//#define RADIATION_DURATION	50
//#define RADIATION_DAMAGE	1.0

//#define ACID_DURATION		10
//#define ACID_DAMAGE			5.0

//#define SLOWBURN_DURATION	2
//#define SLOWBURN_DAMAGE		1.0

//#define SLOWFREEZE_DURATION	1.0
//#define SLOWFREEZE_DAMAGE	3.0

/* */


void CBasePlayer::CheckTimeBasedDamage() 
{
	int i;
	BYTE bDuration = 0;

	static float gtbdPrev = 0.0;

	if (!(m_bitsDamageType & DMG_TIMEBASED))
		return;

	// only check for time based damage approx. every 2 seconds
	if (abs(gpGlobals->time - m_tbdPrev) < 2.0)
		return;
	
	m_tbdPrev = gpGlobals->time;

	for (i = 0; i < CDMG_TIMEBASED; i++)
	{
		// make sure bit is set for damage type
		if (m_bitsDamageType & (DMG_PARALYZE << i))
		{
			switch (i)
			{
			case itbd_Paralyze:
				// UNDONE - flag movement as half-speed
				bDuration = PARALYZE_DURATION;
				break;
			case itbd_NerveGas:
//				TakeDamage(pev, pev, NERVEGAS_DAMAGE, DMG_GENERIC);	
				bDuration = NERVEGAS_DURATION;
				break;
			case itbd_Poison:
				TakeDamage(pev, pev, POISON_DAMAGE, DMG_GENERIC);
				bDuration = POISON_DURATION;
				break;
			case itbd_Radiation:
//				TakeDamage(pev, pev, RADIATION_DAMAGE, DMG_GENERIC);
				bDuration = RADIATION_DURATION;
				break;
			case itbd_DrownRecover:
				// NOTE: this hack is actually used to RESTORE health
				// after the player has been drowning and finally takes a breath
				if (m_idrowndmg > m_idrownrestored)
				{
					int idif = Q_min(m_idrowndmg - m_idrownrestored, 10);

					TakeHealth(idif, DMG_GENERIC);
					m_idrownrestored += idif;
				}
				bDuration = 4;	// get up to 5*10 = 50 points back
				break;
			case itbd_Acid:
//				TakeDamage(pev, pev, ACID_DAMAGE, DMG_GENERIC);
				bDuration = ACID_DURATION;
				break;
			case itbd_SlowBurn:
//				TakeDamage(pev, pev, SLOWBURN_DAMAGE, DMG_GENERIC);
				bDuration = SLOWBURN_DURATION;
				break;
			case itbd_SlowFreeze:
//				TakeDamage(pev, pev, SLOWFREEZE_DAMAGE, DMG_GENERIC);
				bDuration = SLOWFREEZE_DURATION;
				break;
			default:
				bDuration = 0;
			}

			if (m_rgbTimeBasedDamage[i])
			{
				// use up an antitoxin on poison or nervegas after a few seconds of damage					
				if (((i == itbd_NerveGas) && (m_rgbTimeBasedDamage[i] < NERVEGAS_DURATION)) ||
					((i == itbd_Poison)   && (m_rgbTimeBasedDamage[i] < POISON_DURATION)))
				{
					if (m_rgItems[ITEM_ANTIDOTE])
					{
						m_rgbTimeBasedDamage[i] = 0;
						m_rgItems[ITEM_ANTIDOTE]--;
					}
				}


				// decrement damage duration, detect when done.
				if (!m_rgbTimeBasedDamage[i] || --m_rgbTimeBasedDamage[i] == 0)
				{
					m_rgbTimeBasedDamage[i] = 0;
					// if we're done, clear damage bits
					m_bitsDamageType &= ~(DMG_PARALYZE << i);	
				}
			}
			else
				// first time taking this damage type - init damage duration
				m_rgbTimeBasedDamage[i] = bDuration;
		}
	}
}

/*
THE POWER SUIT

The Suit provides 3 main functions: Protection, Notification and Augmentation. 
Some functions are automatic, some require power. 
The player gets the suit shortly after getting off the train in C1A0 and it stays
with him for the entire game.

Protection

	Heat/Cold
		When the player enters a hot/cold area, the heating/cooling indicator on the suit 
		will come on and the battery will drain while the player stays in the area. 
		After the battery is dead, the player starts to take damage. 
		This feature is built into the suit and is automatically engaged.
	Radiation Syringe
		This will cause the player to be immune from the effects of radiation for N seconds. Single use item.
	Anti-Toxin Syringe
		This will cure the player from being poisoned. Single use item.
	Health
		Small (1st aid kits, food, etc.)
		Large (boxes on walls)
	Armor
		The armor works using energy to create a protective field that deflects a
		percentage of damage projectile and explosive attacks. After the armor has been deployed,
		it will attempt to recharge itself to full capacity with the energy reserves from the battery.
		It takes the armor N seconds to fully charge. 

Notification (via the HUD)

x	Health
x	Ammo  
x	Automatic Health Care
		Notifies the player when automatic healing has been engaged. 
x	Geiger counter
		Classic Geiger counter sound and status bar at top of HUD 
		alerts player to dangerous levels of radiation. This is not visible when radiation levels are normal.
x	Poison
	Armor
		Displays the current level of armor. 

Augmentation 

	Reanimation (w/adrenaline)
		Causes the player to come back to life after he has been dead for 3 seconds. 
		Will not work if player was gibbed. Single use.
	Long Jump
		Used by hitting the ??? key(s). Caused the player to further than normal.
	SCUBA	
		Used automatically after picked up and after player enters the water. 
		Works for N seconds. Single use.	
	
Things powered by the battery

	Armor		
		Uses N watts for every M units of damage.
	Heat/Cool	
		Uses N watts for every second in hot/cold area.
	Long Jump	
		Uses N watts for every jump.
	Alien Cloak	
		Uses N watts for each use. Each use lasts M seconds.
	Alien Shield	
		Augments armor. Reduces Armor drain by one half
 
*/

// if in range of radiation source, ping geiger counter

#define GEIGERDELAY 0.25

void CBasePlayer :: UpdateGeigerCounter( void )
{
	BYTE range;

	// delay per update ie: don't flood net with these msgs
	if (gpGlobals->time < m_flgeigerDelay)
		return;

	m_flgeigerDelay = gpGlobals->time + GEIGERDELAY;
		
	// send range to radition source to client

	range = (BYTE) (m_flgeigerRange / 4);

	if (range != m_igeigerRangePrev)
	{
		m_igeigerRangePrev = range;

		MESSAGE_BEGIN( MSG_ONE, gmsgGeigerRange, NULL, pev );
			WRITE_BYTE( range );
		MESSAGE_END();
	}

	// reset counter and semaphore
	if (!RANDOM_LONG(0,3))
		m_flgeigerRange = 1000;

}
/*
/*
================
CheckGeiger

Ping the geiger counter when in range of a radiation source. P11b: this is an environmental cue and stays
without the HEV suit; the HEV voice that used to share this function is gone.
================
*/
void CBasePlayer::CheckGeiger()
{
	UpdateGeigerCounter();
}

/*
================
CheckPowerups

Check for turning off powerups

GLOBALS ASSUMED SET:  g_ulModelIndexPlayer
================
*/
	static void
CheckPowerups(entvars_t *pev)
{
	if (pev->health <= 0)
		return;

	CBasePlayer *pl = (CBasePlayer *)CBaseEntity::Instance( pev );
	pev->modelindex = ( pl && pl->m_iTfModelIndex ) ? pl->m_iTfModelIndex : g_ulModelIndexPlayer;    // don't use eyes (P15c: this player's own model)
}


//=========================================================
// UpdatePlayerSound - updates the position of the player's
// reserved sound slot in the sound list.
//=========================================================
void CBasePlayer :: UpdatePlayerSound ( void )
{
	int iBodyVolume;
	int iVolume;
	CSound *pSound;

	pSound = CSoundEnt::SoundPointerForIndex( CSoundEnt :: ClientSoundIndex( edict() ) );

	if ( !pSound )
	{
		ALERT ( at_console, "Client lost reserved sound!\n" );
		return;
	}

	pSound->m_iType = bits_SOUND_NONE;

	// now calculate the best target volume for the sound. If the player's weapon
	// is louder than his body/movement, use the weapon volume, else, use the body volume.
	
	if ( FBitSet ( pev->flags, FL_ONGROUND ) )
	{	
		iBodyVolume = GetAbsVelocity().Length(); 

		// clamp the noise that can be made by the body, in case a push trigger,
		// weapon recoil, or anything shoves the player abnormally fast. 
		if ( iBodyVolume > 512 )
		{
			iBodyVolume = 512;
		}
	}
	else
	{
		iBodyVolume = 0;
	}

	if ( pev->button & IN_JUMP )
	{
		iBodyVolume += 100;
	}

	// convert player move speed and actions into sound audible by monsters.
	if ( m_iWeaponVolume > iBodyVolume )
	{
		m_iTargetVolume = m_iWeaponVolume;

		// OR in the bits for COMBAT sound if the weapon is being louder than the player. 
		pSound->m_iType |= bits_SOUND_COMBAT;
	}
	else
	{
		m_iTargetVolume = iBodyVolume;
	}

	// decay weapon volume over time so bits_SOUND_COMBAT stays set for a while
	m_iWeaponVolume -= 250 * gpGlobals->frametime;
	if ( m_iWeaponVolume < 0 )
	{
		iVolume = 0;
	}


	// if target volume is greater than the player sound's current volume, we paste the new volume in 
	// immediately. If target is less than the current volume, current volume is not set immediately to the
	// lower volume, rather works itself towards target volume over time. This gives monsters a much better chance
	// to hear a sound, especially if they don't listen every frame.
	iVolume = pSound->m_iVolume;

	if ( m_iTargetVolume > iVolume )
	{
		iVolume = m_iTargetVolume;
	}
	else if ( iVolume > m_iTargetVolume )
	{
		iVolume -= 250 * gpGlobals->frametime;

		if ( iVolume < m_iTargetVolume )
		{
			iVolume = 0;
		}
	}

	if ( m_fNoPlayerSound )
	{
		// debugging flag, lets players move around and shoot without monsters hearing.
		iVolume = 0;
	}

	if ( gpGlobals->time > m_flStopExtraSoundTime )
	{
		// since the extra sound that a weapon emits only lasts for one client frame, we keep that sound around for a server frame or two 
		// after actual emission to make sure it gets heard.
		m_iExtraSoundTypes = 0;
	}

	if ( pSound )
	{
		pSound->m_vecOrigin = GetAbsOrigin();
		pSound->m_iType |= ( bits_SOUND_PLAYER | m_iExtraSoundTypes );
		pSound->m_iVolume = iVolume;
	}

	// keep track of virtual muzzle flash
	m_iWeaponFlash -= 256 * gpGlobals->frametime;
	if (m_iWeaponFlash < 0)
		m_iWeaponFlash = 0;
}


void CBasePlayer::UpdatePlayerTimers()
{
	m_flNextAttack -= gpGlobals->frametime;
	if ( m_flNextAttack < -0.001 )
		m_flNextAttack = -0.001;
}

void CBasePlayer::UpdateWeaponTimers()
{
	for (int i = 0; i < MAX_ITEM_TYPES; i++)
	{
		CBasePlayerItem *pPlayerItem = m_rgpPlayerItems[i];
		if (pPlayerItem)
		{
			while (pPlayerItem)
			{
				CBasePlayerWeapon *gun = (CBasePlayerWeapon *)pPlayerItem->GetWeaponPtr();
				CBaseWeaponContext *ctx = gun->m_pWeaponContext.get();

				if (gun && ctx->UsePredicting())
				{
					CBasePlayerGun *gunCtx = ctx->AsGun();	// P15az.4: the accuracy state, the shoot-animation block and the burst timer are gun-only
					if (gunCtx)
					{
						tf_accuracy::AdvanceSustained(gunCtx->GetSustained(), gunCtx->m_accuracy, gpGlobals->frametime, gunCtx->GetAccuracyMovement());	// P12u: before AdvanceAge (uses the age)
						tf_accuracy::AdvanceAge(gunCtx->m_accuracy, gpGlobals->frametime);	// P10a
					}
					ctx->m_flNextPrimaryAttack = std::max(ctx->m_flNextPrimaryAttack - gpGlobals->frametime, -1.0f);
					ctx->m_flNextSecondaryAttack = std::max(ctx->m_flNextSecondaryAttack - gpGlobals->frametime, -0.001f);
					if (gunCtx)
					{
						gunCtx->m_flShootAnimEnd = std::max(gunCtx->m_flShootAnimEnd - gpGlobals->frametime, -0.001f);	// P12i
						gunCtx->m_flBurstNext = std::max(gunCtx->m_flBurstNext - gpGlobals->frametime, -0.001f);	// P12o
					}
					ctx->AdvanceTimers( gpGlobals->frametime );	// P15ac: the grenade's phase

					if (ctx->m_flTimeWeaponIdle != 1000)
					{
						ctx->m_flTimeWeaponIdle = std::max(ctx->m_flTimeWeaponIdle - gpGlobals->frametime, -0.001f);
					}

				}
				pPlayerItem = pPlayerItem->m_pNext;
			}
		}
	}
}

//=========================================================
// TF_UpdateCarrierBody - P15d D4 (CS): the terror / sas model shows the C4 pack (body part "backpack" model 1) while the C4 is carried
// and not in hand; in hand (the C4 shows in the player's hands) and when it is not carried, the part is blank. The same in single-player
// (classic, `give c4`) and multiplayer: it only reads the inventory.
//=========================================================
void CBasePlayer::TF_UpdateCarrierBody( void )
{
	int body = 0;
	if ( IsAlive() )
	{
		for ( int i = 0; i < MAX_ITEM_TYPES && !body; i++ )
			for ( CBasePlayerItem *pItem = m_rgpPlayerItems[ i ]; pItem; pItem = pItem->m_pNext )
				if ( pItem->TF_IsBomb() && pItem != m_pActiveItem )
				{
					body = 1;
					break;
				}
	}
	if ( pev->body != body )
	{
		pev->body = body;
		ALERT( at_aiconsole, "TFC4 carrier body=%d player=%d\n", body, entindex() );
	}
}

void CBasePlayer::PostThink()
{
	if ( g_fGameOver )
		return;         // intermission or finale

	TF_UpdateCarrierBody();

#ifdef TF_DEV_TESTS
	tf_eye_server::DevFrame( this );
#endif

	tf_loadout_server::ThinkStatus( this );	// P15aq.3: the loadout screen learns the verdict of the B change (also when the player died)

	if( tf_spectate::IsSpectating( this ))
	{
		if( !tf_killcam_server::IsFinalViewer( this ))	// P15ca.14: the observer state is kept, but its camera and target logic pause while a final killcam plays
			tf_spectate::Think( this );	// P15ca.15
		m_afButtonLast = pev->button;	// the early return skips the end of PostThink, which keeps the debounce of the next frame
		return;
	}

	if (!IsAlive())
		return;

	// update player variables for parent system
	SetAbsAngles( pev->angles );
	SetAbsOrigin( pev->origin );
	SetAbsVelocity( pev->velocity );

	WorldPhysic->MoveCharacter( this );

	// P13h: a duck / unduck moves the origin by the hull difference in one step; clients must not interpolate it (EF_NOINTERP for one frame)
	{
		const bool ducking = FBitSet( pev->flags, FL_DUCKING ) != 0;
		if( ducking != m_fTfWasDucking )
		{
			m_flTfSnapUntil = gpGlobals->time + 0.12f;	// EF_NOINTERP is set in StartFrame (after SV_PrepWorldFrame has cleared the old flags)
			ALERT( at_aiconsole, "TFDUCK snap ducking=%d z=%.1f p=%d\n", ducking ? 1 : 0, pev->origin[2], entindex() );
		}
		m_fTfWasDucking = ducking;
	}

	// Handle Tank controlling
	if ( m_pTank != NULL )
	{
		if ( m_pTank->OnControls( this ) && !pev->weaponmodel )
		{
		}
		else
		{	// they've moved off the platform
			m_pTank->Use( this, this, USE_OFF, 0 );
			m_pTank = NULL;
		}
	}

	if ( m_pMonitor != NULL )
	{
		if ( !m_pMonitor->OnControls( this ))
		{	
			// they've moved off the platform
			m_pMonitor->Use( this, this, USE_RESET, 0 );
			m_pMonitor = NULL;
		}
	}

// P15f: the freeze time of a bomb-defuse round: no shot, no plant (the speed is held at 1 u/s below)
	if( tf_mode::RoundFrozen())
		pev->button &= ~( IN_ATTACK | IN_ATTACK2 );

	tf_zombie_server::OnButtons( this );	// P15ci.4: a zombie's IN_ALT1 (T) press starts his skill

// do weapon stuff
	ItemPostFrame();

	// P11p: the top speed is the base (tf_speed::kBaseMaxSpeed, 147.5 since 2026-12-05) minus the held weapon's penalty, held at the walking floor
	{
		float penalty = 0.0f;
		int weaponId = 0;
		CBasePlayerWeapon *pWeapon = ( m_pActiveItem != NULL ) ? (CBasePlayerWeapon *)m_pActiveItem->GetWeaponPtr() : NULL;
		if ( pWeapon != NULL && pWeapon->m_pWeaponContext )
		{
			penalty = pWeapon->m_pWeaponContext->GetSpeedPenalty();
			weaponId = pWeapon->m_pWeaponContext->m_iId;
		}
		tf_bomb::PostThink( this );	// P15e: an arming that lost its C4 or its player ends here
		const float maxspeed = tf_speed::EffectiveMaxSpeed( IsAlive(), ( m_afPhysicsFlags & PFLAG_OBSERVER ) != 0,
			m_pActiveItem != NULL, penalty, tf_bomb::IsFrozen( this ) || tf_mode::RoundFrozen(),
			tf_ghost_server::IsGhost( this ) ? tf_speed::kGhostSpeedFactor : tf_zombie_server::SpeedFactor( this ));	// P15ci.2: a Classic zombie's run factor (250 u/s)  // P15cf.8 / P15cf.11: the ghost run factor (250 u/s with the knife), after the weapon penalty	// P15e: 1 u/s while planting or defusing; P15f: and in the freeze time
		tf_ghost_server::SyncPhysKey( this );	// P15cf.8: the prediction and PM_Duck read the ghost flag from the physics info
		tf_zombie_server::SyncPhysKey( this );	// P15ci.2: and the zombie class (tfzm)
		if ( maxspeed != pev->maxspeed )
		{
			g_engfuncs.pfnSetClientMaxspeed( edict(), maxspeed );
			CBasePlayerGun *speedGun = ( pWeapon != NULL && pWeapon->m_pWeaponContext ) ? pWeapon->m_pWeaponContext->AsGun() : NULL;
			if ( tf_scope::GetScope( weaponId ) || ( speedGun && speedGun->MountedScope()))	// P15db.5: an ACOG gun logs its zoom too
				ALERT( at_aiconsole, "TFSPEED max=%g penalty=%g weapon=%d zoomed=%d\n", maxspeed, penalty, weaponId, tf_scope::IsZoomedFov( pev->fov ) ? 1 : 0 );	// P11o
			else
				ALERT( at_aiconsole, "TFSPEED max=%g penalty=%g weapon=%d\n", maxspeed, penalty, weaponId );
		}
#ifdef TF_DEV_TESTS
		// real speeds (2026-12-05): the measured 2D speed, to check the top speed in game (m/s and km/h at 1 u = 1 inch)
		if ( tf_dev_speed_log.value != 0.0f && ( gpGlobals->time >= m_flTfSpeedLogAt || gpGlobals->time < m_flTfSpeedLogAt - 1.0f ))
		{
			m_flTfSpeedLogAt = gpGlobals->time + ( tf_dev_speed_log.value > 0.0f && tf_dev_speed_log.value < 1.0f ? tf_dev_speed_log.value : 0.5f );	// P15az.11: a value under 1 is the interval in seconds
			const float v2 = pev->velocity.Length2D();
			ALERT( at_console, "TFSPEEDLOG player=%d v=%.1f u/s (%.2f m/s, %.1f km/h) max=%g weapon=%d duck=%d ground=%d ghost=%d t=%.2f\n", entindex(), v2, v2 * 0.0254f, v2 * 0.0254f * 3.6f, pev->maxspeed, weaponId,
				( pev->flags & FL_DUCKING ) ? 1 : 0, ( pev->flags & FL_ONGROUND ) ? 1 : 0, tf_ghost_server::IsGhost( this ) ? 1 : 0, gpGlobals->time );
		}
#endif
	}

// check to see if player landed hard enough to make a sound
// falling farther than half of the maximum safe distance, but not as far a max safe distance will
// play a bootscrape sound, and no damage will be inflicted. Fallling a distance shorter than half
// of maximum safe distance will make no sound. Falling farther than max safe distance will play a 
// fallpain sound, and damage will be inflicted based on how far the player fell

	if ( (FBitSet(pev->flags, FL_ONGROUND)) && (pev->health > 0) && m_flFallVelocity >= PLAYER_FALL_PUNCH_THRESHHOLD )
	{
		// ALERT ( at_console, "%f\n", m_flFallVelocity );

		if (pev->watertype == CONTENT_WATER)
		{
			// Did he hit the world or a non-moving entity?
			// BUG - this happens all the time in water, especially when 
			// BUG - water has current force
			// if ( !pev->groundentity || VARS(pev->groundentity)->velocity.z == 0 )
				// EMIT_SOUND(ENT(pev), CHAN_BODY, "player/pl_wade1.wav", 1, ATTN_NORM);
		}
		else if ( m_flFallVelocity > PLAYER_MAX_SAFE_FALL_SPEED )
		{// after this point, we start doing damage
			
			const float fallSpeed = m_flFallVelocity;
			float flFallDamage = g_pGameRules->FlPlayerFallDamage( this );
			ALERT( at_console, "TFFALL speed=%.0f damage=%.0f rules=%s\n", fallSpeed, flFallDamage, g_pGameRules->IsMultiplayer() ? "multiplay" : "singleplay" );	// P15ax.3

			// P15bp.1: no body splat sound on a lethal fall (the stock HL splat belongs to the gib death)

			if ( flFallDamage > 0 )
			{
				TakeDamage(VARS(eoNullEntity), VARS(eoNullEntity), flFallDamage, DMG_FALL ); 
				pev->punchangle.x = 0;
			}
		}

		if ( IsAlive() )
		{
			SetAnimation( PLAYER_WALK );
		}
	}

	if (FBitSet(pev->flags, FL_ONGROUND))
	{		
		if (m_flFallVelocity > 64 && !g_pGameRules->IsMultiplayer())
		{
			CSoundEnt::InsertSound ( bits_SOUND_PLAYER, GetAbsOrigin(), m_flFallVelocity, 0.2 );
			// ALERT( at_console, "fall %f\n", m_flFallVelocity );
		}
		m_flFallVelocity = 0;
	}

	// select the proper animation for the player character	
	if ( IsAlive() )
	{
		if (!GetAbsVelocity().x && !GetAbsVelocity().y)
			SetAnimation( PLAYER_IDLE );
		else if ((GetAbsVelocity().x || GetAbsVelocity().y) && (FBitSet(pev->flags, FL_ONGROUND)))
			SetAnimation( PLAYER_WALK );
		else if (pev->waterlevel > 1)
			SetAnimation( PLAYER_WALK );
	}

	// calc gait animation
	StudioGaitFrameAdvance( );

	// calc player animation
	StudioFrameAdvance( );

	CheckPowerups(pev);

	UpdatePlayerSound();
	UpdatePlayerTimers();
	UpdateWeaponTimers();

	// Track button info so we can detect 'pressed' and 'released' buttons next frame
	m_afButtonLast = pev->button;
}

// checks if the spot is clear of players
BOOL IsSpawnPointValid( CBaseEntity *pPlayer, CBaseEntity *pSpot )
{
	CBaseEntity *ent = NULL;

	if( !pSpot->IsTriggered( pPlayer ))
	{
		return FALSE;
	}

	while(( ent = UTIL_FindEntityInSphere( ent, pSpot->GetAbsOrigin(), 128 )) != NULL )
	{
		// if ent is a living client, don't spawn on 'em (P15cg.5: a dead player or a body never blocks a spot)
		if( ent->IsPlayer() && ent != pPlayer && ent->IsAlive())
			return FALSE;
	}

	return TRUE;
}


DLL_GLOBAL CBaseEntity	*g_pLastSpawn;

/*
============
EntSelectSpawnPoint

Returns the entity to spawn at

USES AND SETS GLOBAL g_pLastSpawn
============
*/
edict_t *EntSelectSpawnPoint( CBaseEntity *pPlayer )
{
	CBaseEntity *pSpot;
	edict_t		*player;

	player = pPlayer->edict();

// choose a info_player_deathmatch point
	if (g_pGameRules->IsCoOp())
	{
		pSpot = UTIL_FindEntityByClassname( g_pLastSpawn, "info_player_coop");
		if ( !FNullEnt(pSpot) )
			goto ReturnSpot;
		pSpot = UTIL_FindEntityByClassname( g_pLastSpawn, "info_player_start");
		if ( !FNullEnt(pSpot) ) 
			goto ReturnSpot;
	}
	else if ( g_pGameRules->IsDeathmatch() )
	{
		pSpot = g_pLastSpawn;
		// Randomize the start spot
		for ( int i = RANDOM_LONG(1,5); i > 0; i-- )
			pSpot = UTIL_FindEntityByClassname( pSpot, "info_player_deathmatch" );
		if ( FNullEnt( pSpot ) )  // skip over the null point
			pSpot = UTIL_FindEntityByClassname( pSpot, "info_player_deathmatch" );

		CBaseEntity *pFirstSpot = pSpot;

		do 
		{
			if ( pSpot )
			{
				// check if pSpot is valid
				if ( IsSpawnPointValid( pPlayer, pSpot ) )
				{
					if ( pSpot->GetAbsOrigin() == g_vecZero )
					{
						pSpot = UTIL_FindEntityByClassname( pSpot, "info_player_deathmatch" );
						continue;
					}

					// if so, go to pSpot
					goto ReturnSpot;
				}
			}
			// increment pSpot
			pSpot = UTIL_FindEntityByClassname( pSpot, "info_player_deathmatch" );
		} while ( pSpot != pFirstSpot ); // loop if we're not back to the start

		// P15cg.5: no spot is free: the least crowded one (the nearest living player the farthest away); nobody is killed, the engine's stuck push separates the players
		{
			CBaseEntity *crowd[128];
			float nearest[128];
			int n = 0;
			CBaseEntity *e = NULL;
			while( n < 128 && ( e = UTIL_FindEntityByClassname( e, "info_player_deathmatch" )) != NULL )
			{
				if( e->GetAbsOrigin() == g_vecZero )
					continue;
				float d = tf_spawn_pick::kNoPlayer;
				for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
				{
					CBaseEntity *p = UTIL_PlayerByIndex( i );
					if( !p || !p->IsPlayer() || p == pPlayer || !p->IsAlive())
						continue;
					const float dist = ( p->GetAbsOrigin() - e->GetAbsOrigin()).Length();
					if( dist < d )
						d = dist;
				}
				nearest[n] = d;
				crowd[n++] = e;
			}
			if( n > 0 )
			{
				bool fallback = false;
				const int pick = tf_spawn_pick::Pick( nearest, n, 0, fallback );
				pSpot = crowd[pick];
				ALERT( at_console, "TFSPAWN crowded player=%d spots=%d nearest=%.0f (least crowded spot, nobody damaged)\n", pPlayer->entindex(), n, nearest[pick] );
				goto ReturnSpot;
			}
		}
	}

	// If startspot is set, (re)spawn there.
	if ( FStringNull( gpGlobals->startspot ) || !strlen(STRING(gpGlobals->startspot)))
	{
		pSpot = UTIL_FindEntityByClassname(NULL, "info_player_start");
		if ( !FNullEnt(pSpot) )
			goto ReturnSpot;
	}
	else
	{
		pSpot = UTIL_FindEntityByTargetname( NULL, STRING(gpGlobals->startspot) );
		if ( !FNullEnt(pSpot) )
			goto ReturnSpot;
	}

ReturnSpot:
	if ( FNullEnt( pSpot ) )
	{
		ALERT(at_error, "PutClientInServer: no info_player_start on level");
		return INDEXENT(0);
	}

	g_pLastSpawn = pSpot;
	return pSpot->edict();
}

tf_empty_weapon::Policy CBasePlayer::EmptyWeaponPolicy( void ) const
{
#ifdef TF_DEV_TESTS
	if( m_iTfDevEmptyOwner == 0 )
		return tf_empty_weapon::ForOwner( tf_empty_weapon::Owner::Player );
	if( m_iTfDevEmptyOwner == 1 )
		return tf_empty_weapon::ForOwner( tf_empty_weapon::Owner::Bot );
#endif
	return tf_empty_weapon::ForOwner( FBitSet( pev->flags, FL_FAKECLIENT ) ? tf_empty_weapon::Owner::Bot : tf_empty_weapon::Owner::Player );
}

void CBasePlayer::Spawn( void )
{
	struct TfInSpawn	// P15ca.2: SwitchWeapon opens no server-switch scope during Spawn
	{
		bool &f;
		explicit TfInSpawn( bool &flag ) : f( flag ) { f = true; }
		~TfInSpawn() { f = false; }
	} tfInSpawn( m_fTfInSpawn );
	m_iTfServerSwitch = 0;
	m_bTfIntermissionHeld = false;	// P15bi.2: a reused object is never held by mistake
#ifdef TF_DEV_TESTS
	m_iTfDevEmptyOwner = -1;
	m_iTfDevForceButtons = 0;
	m_flTfDevForceUntil = 0.0f;
#endif
	m_flFlashMuffleEnd = 0.0f;	// P15ag
	m_flTfFlashAt = -100.0f;	// P15by.1
	m_flTfFlashImg = 0.0f;
	m_flTfFlashT = 0.0f;
	TFRadar_OnPlayerSpawn( this );
	tf_spectate::Stop( this, "spawn" );	// P15ca.15: a respawn of any kind ends the spectator view
	pev->classname		= MAKE_STRING("player");
	pev->health		= 100;
	pev->armorvalue		= 0;
	m_iTfArmorKind		= 0;	// P15bv.2: ArmorKind::None
	m_iTfDamageHitgroup	= 0;	// P15bv.3
	pev->takedamage		= DAMAGE_AIM;
	pev->solid		= SOLID_SLIDEBOX;
	pev->movetype		= MOVETYPE_WALK;
	pev->max_health		= pev->health;
	pev->flags		   &= ( FL_PROXY | FL_FAKECLIENT );	// keep proxy flag sey by engine; P15o: and the fake-client flag (a bot, see EmptyWeaponPolicy), which Spawn used to clear
	pev->flags		   |= FL_CLIENT;
	pev->air_finished	= gpGlobals->time + 12;
	pev->dmg			= 2;				// initial water damage
	pev->effects		= 0;
	pev->deadflag		= DEAD_NO;
	pev->dmg_take		= 0;
	pev->dmg_save		= 0;
	pev->friction		= 1.0;
	pev->gravity		= 1.0;
	m_bitsHUDDamage		= -1;
	m_bitsDamageType		= 0;
	m_afPhysicsFlags		= 0;
	m_fLongJump		= FALSE;// no longjump module. 
	m_iInCarState		= VEHICLE_INACTIVE;
	m_tfPlant			= tf_bomb_rules::PlantState();	// P15e
	m_tfBombZoneUntil	= 0.0f;
	m_hTfBombSite		= NULL;

	pev->targetname		= MAKE_STRING( "*player" );

	m_iRainDripsPerSecond = 0;
	m_flRainWindX = 0;
	m_flRainWindY = 0;
	m_flRainRandX = 0;
	m_flRainRandY = 0;
	m_iRainIdealDripsPerSecond = 0;
	m_flRainIdealWindX = 0;
	m_flRainIdealWindY = 0;
	m_flRainIdealRandX = 0;
	m_flRainIdealRandY = 0;
	m_flRainEndFade = 0;
	m_flRainNextFadeUpdate = 0;

	g_engfuncs.pfnSetPhysicsKeyValue( edict(), "slj", "0" );
	g_engfuncs.pfnSetPhysicsKeyValue( edict(), "hl", "1" );
	g_engfuncs.pfnSetPhysicsKeyValue( edict(), "incar", "0" );

	pev->fov = m_iFOV				= 0;// init field of view.
	m_iClientFOV		= -1; // make sure fov reset is sent
	memset( m_iClientWeapons, -1, MAX_WEAPON_BYTES );

	m_flNextDecalTime	= 0;// let this player decal as soon as he spawns.

	m_flgeigerDelay = gpGlobals->time + 2.0;	// wait a few seconds until user-defined message registrations
												// are recieved by all clients
	
	m_flTimeStepSound	= 0;
	m_iStepLeft = 0;
	m_flFieldOfView		= 0.5;// some monsters use this to determine whether or not the player is looking at them.

	m_bloodColor	= BLOOD_COLOR_RED;
	m_flNextAttack	= gpGlobals->time;
	StartSneaking();

	m_iClientSndRoomtype = -1;

// dont let uninitialized value here hurt the player
	m_flFallVelocity = 0;

	g_pGameRules->SetDefaultPlayerTeam( this );
	g_pGameRules->Mode()->AssignTeam( this );	// P15c: bomb defuse puts a new player on Rebel or Special Force (before the spawn spot and the model)
	if( tf_intermission_server::HoldsNewPlayers())
		tf_intermission_server::PlaceHeld( this );	// P15bi.2: spawned while the match is over: a spawn point, no telefrag, held until the map change
	else
		g_pGameRules->GetPlayerSpawnSpot( this );

	// P12z: terror.mdl (models/player.mdl when it is not installed); P15c: sas.mdl for Special Force
	SET_MODEL(ENT(pev), TF_PlayerModelPath( this ));
	m_iTfModelIndex = pev->modelindex;
	g_ulModelIndexPlayer = pev->modelindex;
	TF_ForcePlayerModelKey( this );
	pev->body = 0;					// terror.mdl and sas.mdl body 1 is the backpack (P15d: the C4)
	pev->blending[1] = tf_player_anim::TorsoYawBlend( 0.0f );	// the centre torso-yaw column
	m_szLastAnimExt[0] = 0;
	{
		studiohdr_t *hdr = (studiohdr_t *)GetModelPtr();
		ALERT( at_aiconsole, "TFPLAYERMODEL spawn model=%s seqs=%d\n", TF_PlayerModelPath( this ), hdr ? hdr->numseq : 0 );
	}

	pev->sequence = LookupActivity( ACT_IDLE );

	if ( FBitSet(pev->flags, FL_DUCKING) ) 
		UTIL_SetSize(pev, VEC_DUCK_HULL_MIN, VEC_DUCK_HULL_MAX);
	else
		UTIL_SetSize(pev, VEC_HULL_MIN, VEC_HULL_MAX);

	tf_eye_server::ApplyToPlayer( this, "spawn", true );	// P15z: the eyes of this model (looked up, never computed here); the key reaches the prediction in the first frame
	Precache();
	m_HackedGunPos		= Vector( 0, 32, 0 );

	if ( m_iPlayerSound == SOUNDLIST_EMPTY )
	{
		ALERT ( at_console, "Couldn't alloc player sound slot!\n" );
	}

	m_fNoPlayerSound = FALSE;// normal sound behavior.

	m_pLastItem = NULL;
	m_pTfPendingItem = NULL;	// P15p: a respawn starts with no holster running
	m_tfDropKey.Reset();	// P15t: and no drop key held
	m_iTfDropKeyWeapon = 0;
	m_fInitHUD = TRUE;
	m_iClientHideHUD = -1;  // force this to be recalculated
	m_fWeapon = FALSE;
	m_pClientActiveItem = NULL;
	m_iClientSndRoomtype = -1;

	UpdateKeyCatchers ();

	// reset all ammo values to 0
	for ( int i = 0; i < MAX_AMMO_SLOTS; i++ )
	{
		m_rgAmmo[i] = 0;
		m_rgAmmoLast[i] = 0;  // client ammo values also have to be reset  (the death hud clear messages does on the client side)
	}
	tf_magazines_server::ResetLimits( this );	// P15cr.2: every carry limit is the ammo type's again until Equip sets a human's

	m_lastx = m_lasty = 0;
	
	m_flNextChatTime = gpGlobals->time;

	if( m_bTfIntermissionHeld )
		tf_intermission_server::Hold( this );	// P15bi.2: no loadout, not drawn, not solid, no movement
	else
		g_pGameRules->PlayerSpawn( this );
	tf_kill_mark_server::OnPlayerSpawn( this );	// P15ca.6: the kill streak ends with the respawn
	tf_killcam_server::OnSpawn( this );	// P15ca.14: a new life: the recording starts again

	// create a cinematic collision box
	m_pUserData = WorldPhysic->CreateBoxFromEntity( this );
}

void CBasePlayer :: CheckCompatibility( void )
{
	hudtextparms_t	m_textParms;

	m_textParms.channel = 0;
	m_textParms.x = -1;
	m_textParms.y = -1;
	m_textParms.effect = 0;

	m_textParms.r1 = 255;
	m_textParms.g1 = 255;
	m_textParms.b1 = 255;
	m_textParms.a1 = 200;

	m_textParms.r2 = 255;
	m_textParms.g2 = 160;
	m_textParms.b2 = 0;
	m_textParms.a2 = 200;
	m_textParms.fadeinTime = 3;
	m_textParms.fadeoutTime = 3;
	m_textParms.holdTime = 10;
	m_textParms.fxTime = 0.25;

	if( !g_fPhysicInitialized )
	{
		UTIL_HudMessage( this, m_textParms, "You use is too old version of Xash3D engine.\nVisit www.hlfx.ru/forum for updates." );
	}
}

void CBasePlayer :: Precache( void )
{
	// in the event that the player JUST spawned, and the level node graph
	// was loaded, fix all of the node graph pointers before the game starts.
	
	// !!!BUGBUG - now that we have multiplayer, this needs to be moved!
	if ( WorldGraph.m_fGraphPresent && !WorldGraph.m_fGraphPointersSet )
	{
		if ( !WorldGraph.FSetGraphPointers() )
		{
			ALERT ( at_console, "**Graph pointers were not set!\n");
		}
		else
		{
			ALERT ( at_console, "**Graph Pointers Set!\n" );
		} 
	}

	// SOUNDS / MODELS ARE PRECACHED in ClientPrecache() (game specific)
	// because they need to precache before any clients have connected

	// init geiger counter vars during spawn and each time
	// we cross a level transition

	m_flgeigerRange = 1000;
	m_igeigerRangePrev = 1000;

	memset( m_iClientWeapons, -1, MAX_WEAPON_BYTES );

	m_bitsDamageType = 0;
	m_bitsHUDDamage = -1;

	m_iClientSndRoomtype = -1;

	m_bRainNeedsUpdate = 1;

	m_iTrain |= TRAIN_NEW;

	LinkUserMessages();

	m_iStartMessage = 1;// send player init messages
	m_iUpdateTime = 5;  // won't update for 1/2 a second

	if ( gInitHUD )
		m_fInitHUD = TRUE;
}

//
// Marks everything as new so the player will resend this to the hud.
//
void CBasePlayer::RenewItems(void)
{

}

bool CBasePlayer::CanEnterVehicle( CBaseEntity *pVehicle )
{
	// Must be alive
	if ( IsAlive() == false )
		return false;

	// Can't be pulled by a barnacle
	if ( FBitSet( m_afPhysicsFlags, PFLAG_ONBARNACLE|PFLAG_ONROPE ))
		return false;

	return true;
}

//-----------------------------------------------------------------------------
// Purpose: Entering this player into a vehicle
//-----------------------------------------------------------------------------
bool CBasePlayer::EnterVehicle( CBaseEntity *pVehicle )
{
	if( !CanEnterVehicle( pVehicle ))
		return false;

	SET_VIEW( edict(), pVehicle->edict() );
	MakeNonSolid();
	RelinkEntity();
	g_engfuncs.pfnSetPhysicsKeyValue( edict(), "incar", "1" );
	m_iInCarState = VEHICLE_ENTERING;
	pev->movetype = MOVETYPE_NONE;
	SetLocalAngles( pVehicle->GetAbsAngles() );
	SetLocalOrigin( pVehicle->GetAbsOrigin() );
	SetParent( pVehicle );

	if( m_pActiveItem )
	{
		m_pActiveItem->Holster();
		pev->weaponmodel = 0;
	}

	m_iHideHUD |= HIDEHUD_WEAPONS;
	m_pVehicle = pVehicle;

	return true;
}

//-----------------------------------------------------------------------------
// Purpose: Remove this player from a vehicle
//-----------------------------------------------------------------------------
void CBasePlayer::LeaveVehicle( const Vector &vecExitPoint, const Vector &vecExitAngles )
{
	SetParent( 0 );

	g_engfuncs.pfnSetPhysicsKeyValue( edict(), "incar", "0" );
	m_iInCarState = VEHICLE_INACTIVE;

	SetAbsOrigin( vecExitPoint );
	SetAbsAngles( vecExitAngles );
	// Clear out any leftover velocity
	SetAbsVelocity( g_vecZero );

	Vector qAngles = vecExitAngles;
	qAngles[ROLL] = 0;
	SnapEyeAngles( qAngles );

	m_iHideHUD &= ~HIDEHUD_WEAPONS;
	m_pVehicle = NULL;

	RestoreSolid();
	RelinkEntity();
	pev->movetype = MOVETYPE_WALK;

	SET_VIEW( edict(), edict() );
}

void CBasePlayer::UpdateHoldableItem( void )
{
	// max distance from eye before drag cancels (initial distance + this offset)
	constexpr float cancelDistOffset = 64.0f;

	if (m_pHoldableItem == NULL )
		return;

	UTIL_MakeVectors ( pev->v_angle );

	Vector vecSrc = EyePosition ();
	Vector vecDst = vecSrc + gpGlobals->v_forward * m_flHoldableItemDistance;

	if( m_pHoldableItem->m_iActorType == ACTOR_DYNAMIC )
	{
		Vector vecItemPos = m_pHoldableItem->GetAbsOrigin();

		// cancel dragging if item is too far from player (e.g. stuck on geometry)
		Vector vecToItem = vecItemPos - vecSrc;
		float flDist = vecToItem.Length();
		if( flDist > m_flHoldableItemDistance + cancelDistOffset )
		{
			DropHoldableItem();
			return;
		}

		// build target quaternion from camera + stored relative rotation
		matrix3x3 camMat(Vector(0.f, pev->v_angle.y, 0.f));
		Vector4D camQuat, targetQuat;
		camMat.GetQuaternion( camQuat );
		QuaternionMultiply( camQuat, m_quatHoldableRelative, targetQuat );

		WorldPhysic->SetHoldableTarget( m_pHoldableItem, vecDst, targetQuat );

		// refresh the last valid position
		m_vecHoldableItemPosition = vecItemPos;
	}
	else // old kinematic approach for non-dynamic items
	{
		TraceResult tr;
		TRACE_MONSTER_HULL(m_pHoldableItem->edict(), vecSrc, vecDst, dont_ignore_monsters, m_pHoldableItem->edict(), &tr);

		Vector newOrigin = tr.vecEndPos;
		UTIL_SetOrigin(m_pHoldableItem, newOrigin);

		// make sure what new position is valid
		TRACE_MONSTER_HULL(m_pHoldableItem->edict(), newOrigin, newOrigin, dont_ignore_monsters, m_pHoldableItem->edict(), &tr);

		if (tr.fStartSolid || tr.fAllSolid)
		{
			// this is bad place. Restore old valid origin
			UTIL_SetOrigin(m_pHoldableItem, m_vecHoldableItemPosition);
			return;
		}

		Vector vecAngles = m_pHoldableItem->GetLocalAngles();

		// NOTE: we not afraid gimball lock here because only YAW rotation is used
		vecAngles.y = m_pHoldableItem->pev->fuser2 + pev->v_angle.y;
		m_pHoldableItem->SetLocalAngles(vecAngles);

		// refresh the last valid position
		m_vecHoldableItemPosition = m_pHoldableItem->GetAbsOrigin();
	}
}

void CBasePlayer::PickHoldableItem( CBaseEntity *pObject )
{
	if (pObject->m_fPicked || pObject->m_hParent != NULL)
	{
		// item is already picked by another player, play use sound and return
		EMIT_SOUND( ENT(pev), CHAN_ITEM, "common/wpn_select.wav", 0.4, ATTN_NORM);
		return;
	}

	// member distance and the last valid origin
	constexpr float minimalDistance = 56.0f;
	m_vecHoldableItemPosition = pObject->GetAbsOrigin();
	m_flHoldableItemDistance = std::max((m_vecHoldableItemPosition - EyePosition()).Length(), minimalDistance);

	pObject->ClearGroundEntity ();
	m_pHoldableItem = pObject;
	pObject->m_fPicked = TRUE;

	if( m_pHoldableItem->m_iActorType == ACTOR_DYNAMIC )
	{
		// keep as dynamic rigid body, zero velocity to prevent momentum
		WorldPhysic->SetVelocity( m_pHoldableItem, g_vecZero );
		WorldPhysic->SetAvelocity( m_pHoldableItem, g_vecZero );
		pObject->SetAbsVelocity( g_vecZero );
		pObject->SetLocalAvelocity( g_vecZero );

		// store full camera→object relative rotation as quaternion
		matrix3x3 camMat(Vector(0.f, pev->v_angle.y, 0.f));
		matrix4x4 objTransform;
		WorldPhysic->GetTransform( pObject, objTransform );
		matrix3x3 objMat;
		objMat = objTransform;

		Vector4D camQuat, objQuat, conjCam;
		camMat.GetQuaternion( camQuat );
		objMat.GetQuaternion( objQuat );
		QuaternionConjugate( camQuat, conjCam );
		QuaternionMultiply( conjCam, objQuat, m_quatHoldableRelative );
	}
	else
	{
		pObject->MakeNonMoving ();
		WorldPhysic->MakeKinematic( m_pHoldableItem, TRUE );
		pObject->pev->fuser2 = pObject->GetLocalAngles().y - pev->v_angle.y;
	}
}

void CBasePlayer::DropHoldableItem( void )
{
	CBaseEntity *pObject = m_pHoldableItem;

	m_pHoldableItem = NULL;

	pObject->RestoreMoveType();
	pObject->ClearGroundEntity ();
	pObject->m_fPicked = FALSE;
	pObject->SetAbsVelocity( GetAbsVelocity() );
	pObject->SetBaseVelocity( GetBaseVelocity() );	// in case player is standing on the conveyor belt

	if( pObject->m_iActorType == ACTOR_DYNAMIC )
	{
		WorldPhysic->ClearHoldableTarget( pObject );
		WorldPhysic->MakeKinematic( pObject, FALSE );
		WorldPhysic->AddForce( pObject, GetAbsVelocity() * 3000.0f );
	}
}

int CBasePlayer::Restore( CRestore &restore )
{
	int status = BaseClass::Restore(restore);
	if ( !status )
		return 0;

	SAVERESTOREDATA *pSaveData = (SAVERESTOREDATA *)gpGlobals->pSaveData;

	// landmark isn't present.
	if( !pSaveData->fUseLandmark )
	{
		ALERT( at_console, "No Landmark:%s\n", pSaveData->szLandmarkName );

		// default to normal spawn
		edict_t *pentSpawnSpot = EntSelectSpawnPoint( this );
		CBaseEntity *pSpawnSpot = CBaseEntity::Instance( pentSpawnSpot );
		SetAbsOrigin( pSpawnSpot->GetAbsOrigin() + Vector( 0, 0, 1 ));
		SetAbsAngles( pSpawnSpot->GetAbsAngles( ));
	}

	pev->v_angle.z = 0;		// Clear out roll

	SetAbsAngles( pev->v_angle );
	pev->fixangle = TRUE;	// turn this way immediately

	// Copied from spawn() for now
	m_bloodColor = BLOOD_COLOR_RED;

	g_ulModelIndexPlayer = pev->modelindex;
	m_iTfModelIndex = pev->modelindex;
	tf_loadout_server::OnRestore( this );	// P15aq.1: a level change or a loaded save is not a new game: the player keeps what he carries

	if ( FBitSet(pev->flags, FL_DUCKING) ) 
	{
		UTIL_SetSize(pev, VEC_DUCK_HULL_MIN, VEC_DUCK_HULL_MAX);
	}
	else
	{
		UTIL_SetSize(pev, VEC_HULL_MIN, VEC_HULL_MAX);
	}

	g_engfuncs.pfnSetPhysicsKeyValue( edict(), "hl", "1" );

	if ( m_fLongJump )
	{
		g_engfuncs.pfnSetPhysicsKeyValue( edict(), "slj", "1" );
	}
	else
	{
		g_engfuncs.pfnSetPhysicsKeyValue( edict(), "slj", "0" );
	}

	g_engfuncs.pfnSetPhysicsKeyValue( edict(), "incar", va( "%d", m_iInCarState ));
	tf_eye_server::ApplyToPlayer( this, "restore", false );	// P15z: the saved view_ofs stays

	RenewItems();

	// HACK:	This variable is saved/restored in CBaseMonster as a time variable, but we're using it
	//			as just a counter.  Ideally, this needs its own variable that's saved as a plain float.
	//			Barring that, we clear it out here instead of using the incorrect restored time value.
	m_flNextAttack = 0.0f;

	ClearBits( pev->effects, EF_DIMLIGHT );	// P13r: no player flashlight (an older save may hold it)

	return status;
}

void CBasePlayer::SelectNextItem( int iItem )
{
	CBasePlayerItem *pItem;

	pItem = m_rgpPlayerItems[ iItem ];
	
	if (!pItem)
		return;

	if (pItem == m_pActiveItem)
	{
		// select the next one in the chain
		pItem = m_pActiveItem->m_pNext;  
		if (! pItem)
		{
			return;
		}

		CBasePlayerItem *pLast;
		pLast = pItem;
		while (pLast->m_pNext)
			pLast = pLast->m_pNext;

		// relink chain
		pLast->m_pNext = m_pActiveItem;
		m_pActiveItem->m_pNext = NULL;
		m_rgpPlayerItems[ iItem ] = pItem;
	}

	ResetAutoaim( );

	// FIX, this needs to queue them up and delay
	if (m_pActiveItem)
	{
		m_pActiveItem->Holster( );
	}
	
	m_pActiveItem = pItem;

	if (m_pActiveItem)
	{
		m_pActiveItem->Deploy( );
		m_pActiveItem->UpdateItemInfo( );
	}
}

// P15p: the weapon context of an item (nullptr for an item that is not a gun)
static CBaseWeaponContext *TF_ContextOf( CBasePlayerItem *item )
{
	CBasePlayerWeapon *w = item ? dynamic_cast<CBasePlayerWeapon *>( item->GetWeaponPtr() ) : nullptr;
	return w ? w->m_pWeaponContext.get() : nullptr;
}

static const char *TF_ItemCode( CBasePlayerItem *item )
{
	if( !item )
		return "none";
	CBaseWeaponContext *ctx = TF_ContextOf( item );
	return ctx ? ctx->WeaponLogName() : STRING( item->pev->classname );
}

int CBasePlayer::TF_PendingSwitchId()
{
	return m_pTfPendingItem ? m_pTfPendingItem->iWeaponID() : 0;
}

float CBasePlayer::TF_HolsterLengthOf( CBasePlayerItem *item )
{
	CBaseWeaponContext *ctx = TF_ContextOf( item );
	return ctx ? ctx->HolsterLength() : 0.0f;
}

void CBasePlayer::TF_StartPendingSwitch( CBasePlayerItem *target, float holsterLen )
{
	m_pTfPendingItem = target;
	m_flNextAttack = holsterLen;	// the player timer is the wait: fire, reload and zoom are refused until it ends
}

void CBasePlayer::TF_CancelPendingSwitch( const char *why, bool redeploy )
{
	if( !m_pTfPendingItem )
		return;
	ALERT( at_aiconsole, "TFSWITCH cancel from=%s to=%s why=%s redeploy=%d side=server p=%d\n", TF_ItemCode( m_pActiveItem ), TF_ItemCode( m_pTfPendingItem ), why, redeploy ? 1 : 0, entindex() );
	m_pTfPendingItem = NULL;
	m_flNextAttack = 0.0f;
	if( CBaseWeaponContext *activeCtx = TF_ContextOf( m_pActiveItem ))
	{
		if( activeCtx->SwitchDeferred())
		{
			activeCtx->SetSwitchDeferred( false );	// P15ac: a queued switch never started a holster: the grenade in hand plays on, no draw
			redeploy = false;
		}
	}
	if( redeploy && m_pActiveItem )
	{
		ResetAutoaim();
		m_pActiveItem->Deploy();	// the weapon in hand was half way through its holster: it draws again
		m_pActiveItem->UpdateItemInfo();
	}
}

void CBasePlayer::TF_CompletePendingSwitch()
{
	CBasePlayerItem *target = m_pTfPendingItem;
	m_pTfPendingItem = NULL;

	// the target must still be carried (a drop, a pick-up swap or a death may have removed it), else the weapon in hand draws again
	bool carried = false;
	for( int i = 0; i < MAX_ITEM_TYPES && !carried; i++ )
		for( CBasePlayerItem *it = m_rgpPlayerItems[i]; it; it = it->m_pNext )
			if( it == target )
			{
				carried = true;
				break;
			}

	if( !carried || !m_pActiveItem || target == m_pActiveItem )
	{
		ALERT( at_aiconsole, "TFSWITCH cancel from=%s to=%s why=target-gone redeploy=1 side=server p=%d\n", TF_ItemCode( m_pActiveItem ), TF_ItemCode( target ), entindex() );
		m_flNextAttack = 0.0f;
		if( m_pActiveItem )
		{
			m_pActiveItem->Deploy();
			m_pActiveItem->UpdateItemInfo();
		}
		return;
	}

	ALERT( at_aiconsole, "TFSWITCH complete from=%s to=%s side=server p=%d\n", TF_ItemCode( m_pActiveItem ), TF_ItemCode( target ), entindex() );
	ResetAutoaim();
	m_pActiveItem->Holster();
	m_pLastItem = m_pActiveItem;
	m_pActiveItem = target;
	m_pActiveItem->Deploy();	// sets the player's next attack to the draw length
	m_pActiveItem->UpdateItemInfo();
}

// P15p: the one place a switch request (slot key command, weapon_x, lastinv, a bot's own choice, a system selection) is decided; the client
// prediction asks the same pure function (tf_weapon_switch::OnRequest) on the same networked inputs.
static void TF_DoSwitchRequest( CBasePlayer *pl, CBasePlayerItem *pItem, tf_weapon_switch::How how, bool lastItem )
{
	CBasePlayerItem *&active = pl->m_pActiveItem;
	tf_weapon_switch::RequestIn in;
	in.hasActive = active != NULL;
	in.activeCanHolster = active && active->CanHolster();
	in.activeId = active ? active->iWeaponID() : 0;
	in.requestedId = pItem->iWeaponID();
	in.pendingId = pl->TF_PendingSwitchId();
	in.holsterLen = active ? pl->TF_HolsterLengthOf( active ) : 0.0f;
	in.how = how;
	{
		CBaseWeaponContext *activeCtx = TF_ContextOf( active );
		in.activeBusyLeft = activeCtx ? activeCtx->BusyAnimLeft() : 0.0f;	// P15ac (D16): a busy grenade defers the switch
	}

	tf_weapon_switch::Request req = tf_weapon_switch::OnRequest( in );
	if( how == tf_weapon_switch::How::Instant && req == tf_weapon_switch::Request::SwitchNow )
	{
		// a system selection keeps the instant switch's rules: the weapon in hand may be refused, the same weapon is no change
		const bool same = active && pItem == active;
		if( !tf_weapon_select::AllowSwitch( active != NULL, active && active->CanHolster(), same ))
		{
			if( same && in.pendingId )
				pl->TF_CancelPendingSwitch( "instant-same", true );
			return;
		}
	}

	switch( req )
	{
	case tf_weapon_switch::Request::Ignore:
		return;
	case tf_weapon_switch::Request::CancelHolster:
		pl->TF_CancelPendingSwitch( "reselect", true );
		return;
	case tf_weapon_switch::Request::Retarget:
		ALERT( at_aiconsole, "TFSWITCH retarget from=%s to=%s side=server p=%d\n", TF_ItemCode( active ), TF_ItemCode( pItem ), pl->entindex() );
		pl->m_pTfPendingItem = pItem;
		return;
	case tf_weapon_switch::Request::Defer:
	{
		// P15ac (D16): the weapon in hand is busy (a grenade): the switch is queued, it holsters when the running animation ends
		CBaseWeaponContext *ctx = TF_ContextOf( active );
		pl->m_pTfPendingItem = pItem;
		if( ctx )
			ctx->SetSwitchDeferred( true );
		ALERT( at_aiconsole, "TFSWITCH defer from=%s to=%s busy=%.3f state=%s side=server p=%d\n", TF_ItemCode( active ), TF_ItemCode( pItem ), in.activeBusyLeft, "busy", pl->entindex() );
		return;
	}
	case tf_weapon_switch::Request::StartHolster:
	{
		CBaseWeaponContext *ctx = TF_ContextOf( active );
		if( ctx && ctx->StartHolster())
		{
			ALERT( at_aiconsole, "TFSWITCH holster-start from=%s to=%s len=%.4f side=server p=%d\n", TF_ItemCode( active ), TF_ItemCode( pItem ), in.holsterLen, pl->entindex() );
			pl->TF_StartPendingSwitch( pItem, in.holsterLen );
			return;
		}
		break;	// no holster after all: switch now
	}
	case tf_weapon_switch::Request::SwitchNow:
		break;
	}

	// the instant switch (as before P15p)
	if( in.pendingId )
		pl->TF_CancelPendingSwitch( "instant", false );
	ALERT( at_aiconsole, "TFSWITCH instant from=%s to=%s side=server p=%d\n", TF_ItemCode( active ), TF_ItemCode( pItem ), pl->entindex() );
	pl->ResetAutoaim( );

	// FIX, this needs to queue them up and delay
	if( active )
		active->Holster( );

	CBasePlayerItem *pOld = active;
	if( lastItem )
	{
		active = pl->m_pLastItem;
		pl->m_pLastItem = pOld;
	}
	else
	{
		pl->m_pLastItem = pOld;
		active = pItem;
	}

	if( active )
	{
		active->Deploy( );
		active->UpdateItemInfo( );
	}
}

void CBasePlayer::SelectItem(const char *pstr, tf_weapon_switch::How how)
{
	if (!pstr)
		return;

	CBasePlayerItem *pItem = NULL;

	for (int i = 0; i < MAX_ITEM_TYPES; i++)
	{
		if (m_rgpPlayerItems[i])
		{
			pItem = m_rgpPlayerItems[i];
	
			while (pItem)
			{
				if (FClassnameIs(pItem->pev, pstr))
					break;
				pItem = pItem->m_pNext;
			}
		}

		if (pItem)
			break;
	}

	if (!pItem)
		return;

	// P14p (Q4): the same "may the weapon in hand be put away" rule as SelectLastItem, shared with client prediction (inside OnRequest)
	TF_DoSwitchRequest( this, pItem, how, false );
}


void CBasePlayer::SelectLastItem(void)
{
	if (!m_pLastItem)
	{
		return;
	}

	if ( m_pActiveItem && !m_pActiveItem->CanHolster() )
	{
		return;
	}

	TF_DoSwitchRequest( this, m_pLastItem, tf_weapon_switch::How::Holster, true );
}

//==============================================
// HasWeapons - do I have any weapons at all?
//==============================================
BOOL CBasePlayer::HasWeapons( void )
{
	int i;

	for ( i = 0 ; i < MAX_ITEM_TYPES ; i++ )
	{
		if ( m_rgpPlayerItems[ i ] )
		{
			return TRUE;
		}
	}

	return FALSE;
}

void CBasePlayer::SelectPrevItem( int iItem )
{
}


const char *CBasePlayer::TeamID( void )
{
	if ( pev == NULL )		// Not fully connected yet
		return "";

	// return their team name
	return m_szTeamName;
}


// P15bj.1: no CSprayCan: sprays are not supported (impulse 201 is refused in ImpulseCommands)

class CBloodSplat : public CBaseEntity
{
	DECLARE_CLASS( CBloodSplat, CBaseEntity );
public:
	void Spawn( CBaseEntity *pOwner );
	void Spray( void );
};

void CBloodSplat :: Spawn( CBaseEntity *pOwner )
{
	SetAbsOrigin( pOwner->GetAbsOrigin() + Vector ( 0, 0, 32 ));
	SetAbsAngles( pOwner->pev->v_angle );
	pev->owner = pOwner->edict();

	SetThink( &CBloodSplat::Spray );
	SetNextThink( 0.1 );
}

void CBloodSplat::Spray ( void )
{
	TraceResult tr;	
	
	if( g_Language != LANGUAGE_GERMAN )
	{
		UTIL_MakeVectors( GetAbsAngles() );
		UTIL_TraceLine( GetAbsOrigin(), GetAbsOrigin() + gpGlobals->v_forward * 256, dont_ignore_monsters, pev->owner, &tr );

		CBaseEntity *pEntity = CBaseEntity::Instance( tr.pHit );

		if( pEntity && UTIL_GetModelType( pEntity->pev->modelindex ) == mod_studio )
			UTIL_BloodStudioDecalTrace( &tr, BLOOD_COLOR_RED );
		else UTIL_BloodDecalTrace( &tr, BLOOD_COLOR_RED );
	}

	SetThink( &CBaseEntity::SUB_Remove );
	SetNextThink( 0.1 );
}

//==============================================

void CBasePlayer::GiveNamedItem( const char *pszName )
{
	CBaseEntity *pEnt = CreateEntityByName( pszName );

	if( !pEnt )
	{
		ALERT ( at_console, "NULL Ent in GiveNamedItem!\n" );
		return;
	}

	pEnt->SetAbsOrigin( GetAbsOrigin() );
	pEnt->pev->spawnflags |= SF_NORESPAWN;

	// P11a: a removed Half-Life class is refused by DispatchSpawn (-1): nothing to touch
	if( DispatchSpawn( pEnt->edict() ) < 0 )
		return;

	DispatchTouch( pEnt->edict(), ENT( pev ));
}

// P11c: the default Tactical Force loadout (OQ-P1): each item of tf_loadout, then its reserve ammo.
// P15aq.1: given to BOTS only (the spawn of a human is tf_loadout_server::PlayerSpawn: his own loadout, an empty one gives nothing)
void TF_GiveDefaultLoadout( CBasePlayer *pPlayer )
{
	int count = 0;
	const tf_loadout::LoadoutItem *items = tf_loadout::DefaultLoadout( count );

	// P15as.5: a melee-only map (fy_ / aim_) gives a bot only the knife (no HK USP)
	const tf_map_loadout::MapRule mapRule = tf_loadout_server::CurrentMapRule();
	for( int i = 0; i < count; i++ )
	{
		const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindByClassname( items[i].classname );
		if( !tf_map_loadout::BotItemGiven( mapRule, we && we->weaponClass == tf_weapon_registry::WeaponClass::Melee ))
			continue;
		if( tf_ghost_server::IsGhostTeam( pPlayer ) && !( we && we->weaponClass == tf_weapon_registry::WeaponClass::Melee ))
			continue;	// P15cf.6 (D6.4): a Rebel bot of a Ghost match carries the knife only (its flashbang comes with the round grenades)
		if( !pPlayer->HasNamedPlayerItem( items[i].classname ))
			pPlayer->GiveNamedItem( items[i].classname );

		const tf_ammo::AmmoType *ammo = items[i].ammoName ? tf_ammo::ByName( items[i].ammoName ) : nullptr;
		if( ammo )
		{
			// P12c: the new weapon already brings its DefaultCarry (P12m); top up only what is missing
			const int idx = CBasePlayer::GetAmmoIndex( ammo->name );
			const int have = ( idx >= 0 ) ? pPlayer->AmmoInventory( idx ) : 0;
			if( have < items[i].reserveAmmo )
				pPlayer->GiveAmmo( items[i].reserveAmmo - have, (char *)ammo->name, ammo->maxCarry );
		}
	}
}

CBaseEntity *FindEntityForward( CBaseEntity *pMe )
{
	TraceResult tr;

	UTIL_MakeVectors( pMe->pev->v_angle );
	UTIL_TraceLine( pMe->EyePosition(), pMe->EyePosition() + gpGlobals->v_forward * 8192, dont_ignore_monsters, pMe->edict(), &tr );

	if( tr.flFraction != 1.0 && !FNullEnt( tr.pHit ))
	{
		CBaseEntity *pHit = CBaseEntity::Instance( tr.pHit );
		return pHit;
	}
	return NULL;
}


/*
===============
ForceClientDllUpdate

When recording a demo, we need to have the server tell us the entire client state
so that the client side .dll can behave correctly.
Reset stuff so that the state is transmitted.
===============
*/
void CBasePlayer :: ForceClientDllUpdate( void )
{
	m_iClientHealth  = -1;
	m_iClientSndRoomtype = -1;
	memset( m_iClientWeapons, -1, MAX_WEAPON_BYTES );
	m_iStartMessage = 1; // send player init messages
	m_iTrain |= TRAIN_NEW;  // Force new train message.
	m_fWeapon = FALSE;          // Force weapon send
	m_fKnownItem = FALSE;    // Force weaponinit messages.
	m_bRainNeedsUpdate = true;
	m_fInitHUD = TRUE;		// Force HUD gmsgResetHUD message

	// Now force all the necessary messages
	//  to be sent.
	UpdateClientData();
}

/*
============
ImpulseCommands
============
*/
extern float g_flWeaponCheat;

void CBasePlayer::ImpulseCommands( )
{
	TraceResult	tr;// UNDONE: kill me! This is temporary for PreAlpha CDs

	// Handle use events
	PlayerUse();
		
	int iImpulse = (int)pev->impulse;

	// custom handled buttons
	if( iImpulse >= 1 && iImpulse <= 50 )
	{
		UTIL_FireTargets( "game_firetarget", this, this, USE_TOGGLE, iImpulse );
		pev->impulse = 0;
		return;
	}

	switch (iImpulse)
	{
	case 99:
		{

		int iOn;

		if (!gmsgLogo)
		{
			iOn = 1;
			gmsgLogo = REG_USER_MSG("Logo", 1);
		} 
		else 
		{
			iOn = 0;
		}
		
		ASSERT( gmsgLogo > 0 );
		// send "health" update message
		MESSAGE_BEGIN( MSG_ONE, gmsgLogo, NULL, pev );
			WRITE_BYTE(iOn);
		MESSAGE_END();

		if(!iOn)
			gmsgLogo = 0;
		break;
		}
	case 201:// paint decal
		// P15bj.1: sprays are not supported (decided by the human 2026-12-15): the spray impulse does nothing, single-player and multiplayer alike
		ALERT( at_console, "TFSPRAY refused player=%d (sprays are not supported)\n", entindex( ));
		break;

	default:
		// check all of the cheat impulse commands now
		CheatImpulseCommands( iImpulse );
		break;
	}
	
	pev->impulse = 0;
}

const char *pHitboxNames[] =
{
"Generic",
"Head",
"Chest",
"Stomach",
"Left Arm",
"Right Arm",
"Left Leg",
"Right Leg",
"Unknown8",
"Unknown9",
"Unknown10",
"Unknown11",
"Unknown12",
"Unknown13",
"Unknown14",
"Unknown15",
"",
};

//=========================================================
//=========================================================
void CBasePlayer::CheatImpulseCommands( int iImpulse )
{
	if( g_flWeaponCheat == 0.0 )
	{
		return;
	}

	CBaseEntity *pEntity;
	TraceResult tr;

	switch( iImpulse )
	{
	case 76:
		UTIL_MakeVectors( Vector( 0, pev->v_angle.y, 0 ));
		Create( "monster_human_grunt", GetAbsOrigin() + gpGlobals->v_forward * 128, GetAbsAngles( ));
		break;
	case 101:
		gEvilImpulse101 = TRUE;
		// P11c: the USP, .45 ACP up to its maximum, and one ammo box
		GiveNamedItem( "weapon_hkusp" );
		GiveAmmo( tf_ammo::ByName( "45acp" )->maxCarry, (char *)"45acp", tf_ammo::ByName( "45acp" )->maxCarry );
		GiveNamedItem( "ammo_45acp" );
		gEvilImpulse101 = FALSE;
		break;
	case 102:
		// Gibbage!!!
		CGib::SpawnRandomGibs( pev, 1, 1 );
		break;

	case 103:
		// What the hell are you doing?
		pEntity = FindEntityForward( this );
		if ( pEntity )
		{
			CBaseMonster *pMonster = pEntity->MyMonsterPointer();
			if ( pMonster )
				pMonster->ReportAIState();
		}
		break;

	case 104:
		// Dump all of the global state varaibles (and global entity names)
		gGlobalState.DumpGlobals();
		break;

	case	105:// player makes no sound for monsters to hear.
		{
			if ( m_fNoPlayerSound )
			{
				ALERT ( at_console, "Player is audible\n" );
				m_fNoPlayerSound = FALSE;
			}
			else
			{
				ALERT ( at_console, "Player is silent\n" );
				m_fNoPlayerSound = TRUE;
			}
			break;
		}

	case 106:
		// Give me the classname and targetname of this entity.
		pEntity = FindEntityForward( this );
		if ( pEntity )
			pEntity->ReportInfo();
		break;

	case 107:
		{
			TraceResult tr;

			edict_t *pWorld = INDEXENT( 0 );

			Vector start = EyePosition();
			Vector end = start + gpGlobals->v_forward * 1024;
			UTIL_TraceLine( start, end, dont_ignore_monsters, edict(), &tr );
			if ( tr.pHit )
				pWorld = tr.pHit;

			if( pWorld->v.solid == SOLID_BSP )
			{
				const char *pTextureName = TRACE_TEXTURE( pWorld, start, end );
				if ( pTextureName )
					ALERT( at_console, "Texture: %s\n", pTextureName );
			}
			else ALERT( at_console, "Hitgroup: %s\n", pHitboxNames[tr.iHitgroup] );
		}
		break;
	case	195:// show shortest paths for entire level to nearest node
		{
			Create( "node_viewer_fly", GetAbsOrigin(), GetAbsAngles( ));
		}
		break;
	case	196:// show shortest paths for entire level to nearest node
		{
			Create( "node_viewer_large", GetAbsOrigin(), GetAbsAngles( ));
		}
		break;
	case	197:// show shortest paths for entire level to nearest node
		{
			Create( "node_viewer_human", GetAbsOrigin(), GetAbsAngles( ));
		}
		break;
	case	199:// show nearest node and all connections
		{
			ALERT( at_console, "%d\n", WorldGraph.FindNearestNode( GetAbsOrigin(), bits_NODE_GROUP_REALM ));
			WorldGraph.ShowNodeConnections( WorldGraph.FindNearestNode ( GetAbsOrigin(), bits_NODE_GROUP_REALM ));
		}
		break;
	case	202:// Random blood splatter
		UTIL_MakeVectors(pev->v_angle);
		UTIL_TraceLine ( EyePosition(), EyePosition() + gpGlobals->v_forward * 128, dont_ignore_monsters, edict(), &tr );

		if ( tr.flFraction != 1.0 )
		{// line hit something, so paint a decal
			CBloodSplat *pBlood = GetClassPtr((CBloodSplat *)NULL);
			pBlood->Spawn( this );
		}
		break;
	case	203:// remove creature.
		pEntity = FindEntityForward( this );
		if ( pEntity )
		{
			if( pEntity != g_pWorld )
				UTIL_Remove( pEntity );
		}
		break;
	}
}

//
// Add a weapon to the player (Item == Weapon == Selectable Object)
//
int CBasePlayer::AddPlayerItem( CBasePlayerItem *pItem )
{
	CBasePlayerItem *pInsert;
	
	pInsert = m_rgpPlayerItems[pItem->iItemSlot()];

	while (pInsert)
	{
		if (FClassnameIs( pInsert->pev, STRING( pItem->pev->classname) ))
		{
			if( pItem->AddDuplicate( pInsert ))
			{
				g_pGameRules->PlayerGotWeapon ( this, pItem );
				pItem->CheckRespawn();

				// ugly hack to update clip w/o an update clip message
				pInsert->UpdateItemInfo( );
				if (m_pActiveItem)
					m_pActiveItem->UpdateItemInfo( );

				pItem->Kill( );
			}
			else if( gEvilImpulse101 )
			{
				pItem->Kill( );
			}
			return FALSE;
		}
		pInsert = pInsert->m_pNext;
	}


	tf_magazines_server::BeforeNewGun( this, pItem->iWeaponID());	// P15cr.2: a gun of an ammo type his loadout did not give raises that limit (once per class)
	if( pItem->AddToPlayer( this ))
	{
		g_pGameRules->PlayerGotWeapon ( this, pItem );
		pItem->CheckRespawn();

		pItem->m_pNext = m_rgpPlayerItems[pItem->iItemSlot()];
		m_rgpPlayerItems[pItem->iItemSlot()] = pItem;

		// should we switch to this item?
		if ( g_pGameRules->FShouldSwitchWeapon( this, pItem ) )
		{
			SwitchWeapon( pItem );
		}

		return TRUE;
	}
	else if( gEvilImpulse101 )
	{
		pItem->Kill( );
	}
	return FALSE;
}



int CBasePlayer::RemovePlayerItem( CBasePlayerItem *pItem )
{
	if( m_pTfPendingItem )	// P15p: the active or the pending item leaves: the holster ends; a weapon that stays in hand plays its draw again
		TF_CancelPendingSwitch( "remove", m_pActiveItem && m_pActiveItem != pItem );
	if (m_pActiveItem == pItem)
	{
		ResetAutoaim( );
		pItem->Holster( );
		pItem->pev->nextthink = 0;// crowbar may be trying to swing again, etc.
		pItem->SetThink( NULL );
		m_pActiveItem = NULL;
		pev->viewmodel = 0;
		pev->weaponmodel = 0;
	}
	else if ( m_pLastItem == pItem )
		m_pLastItem = NULL;

	CBasePlayerItem *pPrev = m_rgpPlayerItems[pItem->iItemSlot()];

	if (pPrev == pItem)
	{
		m_rgpPlayerItems[pItem->iItemSlot()] = pItem->m_pNext;
		return TRUE;
	}
	else
	{
		while (pPrev && pPrev->m_pNext != pItem)
		{
			pPrev = pPrev->m_pNext;
		}
		if (pPrev)
		{
			pPrev->m_pNext = pItem->m_pNext;
			return TRUE;
		}
	}
	return FALSE;
}


//
// Returns the unique ID for the ammo, or -1 if error
//
int CBasePlayer :: GiveAmmo( int iCount, char *szName, int iMax )
{
	if ( !szName )
	{
		// no ammo.
		return -1;
	}

	iMax = tf_magazines_server::CapFor( this, GetAmmoIndex( szName ), iMax );	// P15cr.2: a human's limit of this type (the type's maxCarry for a bot and for grenades)

	if ( !g_pGameRules->CanHaveAmmo( this, szName, iMax ) )
	{
		// game rules say I can't have any more of this ammo type.
		if( iCount > 0 )
			tf_magazines_server::NoteCapRefusal( this, GetAmmoIndex( szName ), AmmoInventory( GetAmmoIndex( szName )));
		return -1;
	}

	int i = 0;

	i = GetAmmoIndex( szName );

	if ( i < 0 || i >= MAX_AMMO_SLOTS )
		return -1;

	int iAdd = Q_min( iCount, iMax - m_rgAmmo[i] );
	if ( iAdd < 1 )
		return i;

	m_rgAmmo[ i ] += iAdd;


	if ( gmsgAmmoPickup )  // make sure the ammo messages have been linked first
	{
		// Send the message that ammo has been picked up
		MESSAGE_BEGIN( MSG_ONE, gmsgAmmoPickup, NULL, pev );
			WRITE_BYTE( GetAmmoIndex(szName) );		// ammo ID
			WRITE_BYTE( Q_min( iAdd, 255 ));		// amount
		MESSAGE_END();
	}

	return i;
}


/*
============
ItemPreFrame

Called every frame by the player PreThink
============
*/
void CBasePlayer::ItemPreFrame()
{
	if ( m_flNextAttack > 0.0f )
	{
		return;
	}

	if (!m_pActiveItem)
		return;

	m_pActiveItem->ItemPreFrame( );
}


/*
============
ItemPostFrame

Called every frame by the player PostThink
============
*/
void CBasePlayer::ItemPostFrame()
{
	static int fInSelect = FALSE;

	// check if the player is using a tank
	if ( m_pTank != NULL )
		return;

#ifdef TF_DEV_TESTS
	if( m_iTfDevForceButtons && gpGlobals->time < m_flTfDevForceUntil )
	{
		m_afButtonPressed |= m_iTfDevForceButtons & ~m_afButtonLast;	// P15aq.3: a forced press is a new press, like a key
		pev->button |= m_iTfDevForceButtons;	// P15k: tf_test_emptyweapon press
	}
#endif

	// P15aq.3: the one place that sees every weapon action (a newly pressed attack, attack2, reload or fire-mode key): the loadout change by B is locked from now on
	tf_loadout_server::NoteWeaponAction( this, m_afButtonPressed );
	ImpulseCommands();

	// P15ac (D16): a switch queued behind a busy grenade starts its holster as soon as the grenade animation is over
	if( m_pTfPendingItem && m_pActiveItem )
	{
		CBaseWeaponContext *activeCtx = TF_ContextOf( m_pActiveItem );
		if( activeCtx && tf_weapon_switch::DeferDue( TF_PendingSwitchId(), activeCtx->SwitchDeferred(), activeCtx->BusyAnimLeft()))
		{
			activeCtx->SetSwitchDeferred( false );
			CBasePlayerItem *target = m_pTfPendingItem;
			ALERT( at_aiconsole, "TFSWITCH defer-due from=%s to=%s side=server p=%d\n", TF_ItemCode( m_pActiveItem ), TF_ItemCode( target ), entindex() );
			if( activeCtx->StartHolster())
			{
				ALERT( at_aiconsole, "TFSWITCH holster-start from=%s to=%s len=%.4f side=server p=%d\n", TF_ItemCode( m_pActiveItem ), TF_ItemCode( target ), activeCtx->HolsterLength(), entindex() );
				TF_StartPendingSwitch( target, activeCtx->HolsterLength());
			}
			else
				TF_CompletePendingSwitch();
		}
	}

	// P15p: the holster wait is over: the weapon in hand is put away and the one asked for is deployed (before anything else this frame)
	// P15ac: a switch queued behind a busy grenade has no wait running yet (the player timer is 0): it is not complete
	{
		CBaseWeaponContext *queuedCtx = TF_ContextOf( m_pActiveItem );
		if( tf_weapon_switch::CompleteDue( TF_PendingSwitchId(), m_flNextAttack ) && !( queuedCtx && queuedCtx->SwitchDeferred()))
			TF_CompletePendingSwitch();
	}

	// P12o: switch_fire_mode (IN_ALT1) is decided before the next-attack gate so a press during deploy / reload is logged and refused, not lost
	// P15p: ... and not during a holster (the weapon is being put away)
	if( m_pActiveItem && !m_pTfPendingItem && !FBitSet( m_iHideHUD, HIDEHUD_WEAPONS ))
	{
		CBasePlayerWeapon *pw = dynamic_cast<CBasePlayerWeapon *>( m_pActiveItem->GetWeaponPtr() );
		if( pw && pw->m_pWeaponContext )
			pw->m_pWeaponContext->TriggerSwitchFrame();
	}

	if ( m_flNextAttack > 0.0f )
		return;

	if( FBitSet( m_iHideHUD, HIDEHUD_WEAPONS ))
		return;

	if (!m_pActiveItem)
		return;

	m_pActiveItem->ItemPostFrame();
}

int CBasePlayer::AmmoInventory( int iAmmoIndex )
{
	if (iAmmoIndex == -1)
	{
		return -1;
	}

	return m_rgAmmo[ iAmmoIndex ];
}

int CBasePlayer::GetAmmoIndex(const char *psz)
{
	int i;

	if (!psz)
		return -1;

	for (i = 1; i < MAX_AMMO_SLOTS; i++)
	{
		if ( !CBaseWeaponContext::AmmoInfoArray[i].pszName )
			continue;

		if (stricmp( psz, CBaseWeaponContext::AmmoInfoArray[i].pszName ) == 0)
			return i;
	}

	return -1;
}

// Called from UpdateClientData
// makes sure the client has all the necessary ammo info,  if values have changed
void CBasePlayer::SendAmmoUpdate(void)
{
	for (int i=0; i < MAX_AMMO_SLOTS;i++)
	{
		if (m_rgAmmo[i] != m_rgAmmoLast[i])
		{
			m_rgAmmoLast[i] = m_rgAmmo[i];

			ASSERT( m_rgAmmo[i] >= 0 );
			ASSERT( m_rgAmmo[i] <= tf_magazines::kMaxReserve );

			// send "Ammo" update message (P15cr.2: a short, a reserve passes 254)
			MESSAGE_BEGIN( MSG_ONE, gmsgAmmoX, NULL, pev );
				WRITE_BYTE( i );
				WRITE_SHORT( Q_max( Q_min( m_rgAmmo[i], tf_magazines::kMaxReserve ), 0 ));
			MESSAGE_END();
		}
	}
}

/*
=========================================================
	UpdateClientData

resends any changed player HUD info to the client.
Called every frame by PlayerPreThink
Also called at start of demo recording and playback by
ForceClientDllUpdate to ensure the demo gets messages
reflecting all of the HUD state info.
=========================================================
*/
// P15bi.2: the HUD start (moved unchanged out of UpdateClientData); the intermission sends it with fireMapTargets false
void CBasePlayer :: SendInitHUD( bool fireMapTargets )
{
	{
		m_fInitHUD = FALSE;
		m_iClientBattery = -1;	// P15ba.7: resend the armour (join, respawn, level change, load)
		m_iClientTriggerState = -1;	// P12o: resend the TFTrigger state (join, respawn, level change, load)
		gInitHUD = FALSE;

		MESSAGE_BEGIN( MSG_ONE, gmsgResetHUD, NULL, pev );
			WRITE_BYTE( 0 );
		MESSAGE_END();

		if ( !m_fGameHUDInitialized )
		{
			MESSAGE_BEGIN( MSG_ONE, gmsgInitHUD, NULL, pev );
			MESSAGE_END();

			g_pGameRules->InitHUD( this );
			tf_weather_server::SendTo( this );	// P15ck.2: the weather plan of this map (nothing in single-player)
			m_fGameHUDInitialized = TRUE;
			if ( fireMapTargets && g_pGameRules->IsMultiplayer() )
			{
				UTIL_FireTargets( "game_playerjoin", this, this, USE_TOGGLE, 0 );
			}

			CheckCompatibility();
			m_iStartMessage = 1; //send player init messages
		}

		if ( fireMapTargets )
			UTIL_FireTargets( "game_playerspawn", this, this, USE_TOGGLE, 0 );

	}
}

void CBasePlayer :: UpdateClientData( void )
{
	if (m_fInitHUD)
		SendInitHUD( true );

	if ( m_iHideHUD != m_iClientHideHUD )
	{
		MESSAGE_BEGIN( MSG_ONE, gmsgHideWeapon, NULL, pev );
			WRITE_BYTE( m_iHideHUD );
		MESSAGE_END();

		m_iClientHideHUD = m_iHideHUD;
	}

	if ( memcmp( m_iWeapons, m_iClientWeapons, MAX_WEAPON_BYTES ))
	{
		MESSAGE_BEGIN( MSG_ONE, gmsgWeapons, NULL, pev );
			WRITE_BYTES( m_iWeapons, MAX_WEAPON_BYTES );
		MESSAGE_END();

		memcpy( m_iClientWeapons, m_iWeapons, MAX_WEAPON_BYTES );
	}

	if ( m_iFOV != m_iClientFOV )
	{
		MESSAGE_BEGIN( MSG_ONE, gmsgSetFOV, NULL, pev );
			WRITE_BYTE( m_iFOV );
		MESSAGE_END();

		// cache FOV change at end of function, so weapon updates can see that FOV has changed
	}

	// P15ag: while a flashbang's tinnitus lasts the world is muffled (the DSP underwater preset); the env_sound room type comes back by itself
	int wantRoomtype = m_iSndRoomtype;
	if( m_flFlashMuffleEnd > 0.0f )
	{
		if( gpGlobals->time < m_flFlashMuffleEnd )
			wantRoomtype = tf_flashbang::kMuffleRoomType;
		else
		{
			ALERT( at_aiconsole, "TFFLASH muffle-end p=%d\n", entindex() );
			m_flFlashMuffleEnd = 0.0f;
		}
	}
	if( wantRoomtype != m_iClientSndRoomtype )
	{
		//update dsp sound
		MESSAGE_BEGIN( MSG_ONE, SVC_ROOMTYPE, NULL, pev );
			WRITE_SHORT( wantRoomtype );
		MESSAGE_END();
		m_iClientSndRoomtype = wantRoomtype;
	}
  
	// P12o: the active weapon firing mode for the HUD (cl_lw 0 and server refusals)
	{
		CBasePlayerWeapon *pw = m_pActiveItem ? dynamic_cast<CBasePlayerWeapon *>( m_pActiveItem->GetWeaponPtr() ) : nullptr;
		CBaseWeaponContext *tctx = pw ? pw->m_pWeaponContext.get() : nullptr;
		const int state = tctx ? ( tctx->m_iId << 8 | (int)tctx->GetTriggerMode() ) : 0;
		if( state != m_iClientTriggerState )
		{
			m_iClientTriggerState = state;
			MESSAGE_BEGIN( MSG_ONE, gmsgTFTrigger, NULL, pev );
				WRITE_BYTE( tctx ? tctx->m_iId : 0 );
				WRITE_BYTE( tctx ? (int)tctx->GetTriggerMode() : 0 );
				WRITE_BYTE( tctx ? (int)tctx->SupportedTriggerModes() : 0 );
			MESSAGE_END();
		}
	}

	// HACKHACK -- send the message to display the game title
	if (gDisplayTitle)
	{
		MESSAGE_BEGIN( MSG_ONE, gmsgShowGameTitle, NULL, pev );
		WRITE_BYTE( 0 );
		MESSAGE_END();
		gDisplayTitle = 0;
	}

	if (m_iStartMessage != 0)
	{
		SendStartMessages();
		m_iStartMessage = 0;
	}

	if (pev->health != m_iClientHealth)
	{
		int iHealth = tf_zombie_rules::StockHealthByte( (int)pev->health );  // make sure that no negative health values are sent; P15ci.2: the byte holds at most 255 (a zombie's real health is the TFZombie message)

		// send "health" update message
		MESSAGE_BEGIN( MSG_ONE, gmsgHealth, NULL, pev );
			WRITE_BYTE( iHealth );
		MESSAGE_END();

		m_iClientHealth = pev->health;
	}

	// P15ba.7: the HUD AC row shows the player's own armour (a dead player reads 0); sent only when it changes
	{
		const int iArmour = ( pev->deadflag == DEAD_NO ) ? Q_min( Q_max( (int)pev->armorvalue, 0 ), 32767 ) : 0;
		if( iArmour != m_iClientBattery )
		{
			MESSAGE_BEGIN( MSG_ONE, gmsgBattery, NULL, pev );
				WRITE_SHORT( iArmour );
			MESSAGE_END();
			m_iClientBattery = iArmour;
		}
	}


	if (pev->dmg_take || pev->dmg_save || m_bitsHUDDamage != m_bitsDamageType)
	{
		// Comes from inside me if not set
		Vector damageOrigin = GetAbsOrigin();
		// send "damage" message
		// causes screen to flash, and pain compass to show direction of damage
		edict_t *other = pev->dmg_inflictor;
		if ( other )
		{
			CBaseEntity *pEntity = CBaseEntity::Instance(other);
			if ( pEntity )
				damageOrigin = pEntity->Center();
		}

		// only send down damage type that have hud art
		int visibleDamageBits = m_bitsDamageType & DMG_SHOWNHUD;

		MESSAGE_BEGIN( MSG_ONE, gmsgDamage, NULL, pev );
			WRITE_BYTE( pev->dmg_save );
			WRITE_BYTE( pev->dmg_take );
			WRITE_LONG( visibleDamageBits );
			WRITE_COORD( damageOrigin.x );
			WRITE_COORD( damageOrigin.y );
			WRITE_COORD( damageOrigin.z );
		MESSAGE_END();
	
		pev->dmg_take = 0;
		pev->dmg_save = 0;
		m_bitsHUDDamage = m_bitsDamageType;
		
		// Clear off non-time-based damage indicators
		m_bitsDamageType &= DMG_TIMEBASED;
	}

	// calculate and update rain fading
	if( m_flRainEndFade > 0.0f )
	{
		if( gpGlobals->time < m_flRainEndFade )
		{
			// we're in fading process
			if( m_flRainNextFadeUpdate <= gpGlobals->time )
			{
				int secondsLeft = m_flRainEndFade - gpGlobals->time + 1;

				m_iRainDripsPerSecond += (m_iRainIdealDripsPerSecond - m_iRainDripsPerSecond) / secondsLeft;
				m_flRainWindX += (m_flRainIdealWindX - m_flRainWindX) / (float)secondsLeft;
				m_flRainWindY += (m_flRainIdealWindY - m_flRainWindY) / (float)secondsLeft;
				m_flRainRandX += (m_flRainIdealRandX - m_flRainRandX) / (float)secondsLeft;
				m_flRainRandY += (m_flRainIdealRandY - m_flRainRandY) / (float)secondsLeft;

				m_flRainNextFadeUpdate = gpGlobals->time + 1; // update once per second
				m_bRainNeedsUpdate = true;

				ALERT( at_aiconsole, "Rain fading: curdrips: %i, idealdrips %i\n", m_iRainDripsPerSecond, m_iRainIdealDripsPerSecond );
			}
		}
		else
		{
			// finish fading process
			m_flRainNextFadeUpdate = 0;
			m_flRainEndFade = 0;

			m_iRainDripsPerSecond = m_iRainIdealDripsPerSecond;
			m_flRainWindX = m_flRainIdealWindX;
			m_flRainWindY = m_flRainIdealWindY;
			m_flRainRandX = m_flRainIdealRandX;
			m_flRainRandY = m_flRainIdealRandY;
			m_bRainNeedsUpdate = true;

			ALERT( at_aiconsole, "Rain fading finished at %i drips\n", m_iRainDripsPerSecond );
		}		
	}

	// send rain message
	if( m_bRainNeedsUpdate )
	{
		// search for env_rain entity
		CBaseEntity *pFind; 
		pFind = UTIL_FindEntityByClassname( NULL, "env_rain" );
		if( !FNullEnt( pFind ))
		{
			// rain allowed on this map
			CBaseEntity *pEnt = CBaseEntity::Instance( pFind->edict() );

			float raindistance = pEnt->pev->frags;
			float rainheight = pEnt->pev->origin[2];
			int rainmode = pEnt->pev->impulse;

			// search for constant rain_modifies
			pFind = UTIL_FindEntityByClassname( NULL, "env_rainmodify" );
			while( !FNullEnt( pFind ))
			{
				if( FBitSet( pFind->pev->spawnflags, 1 ))
				{
					// copy settings to player's data and clear fading
					m_iRainDripsPerSecond = pFind->pev->impulse;
					m_flRainWindX = pFind->pev->fuser1;
					m_flRainWindY = pFind->pev->fuser2;
					m_flRainRandX = pFind->pev->fuser3;
					m_flRainRandY = pFind->pev->fuser4;

					m_flRainEndFade = 0;
					break;
				}
				pFind = UTIL_FindEntityByClassname( pFind, "env_rainmodify" );
			}

			MESSAGE_BEGIN( MSG_ONE, gmsgRainData, NULL, pev );
				WRITE_SHORT( m_iRainDripsPerSecond );
				WRITE_COORD( raindistance );
				WRITE_COORD( m_flRainWindX );
				WRITE_COORD( m_flRainWindY );
				WRITE_COORD( m_flRainRandX );
				WRITE_COORD( m_flRainRandY );
				WRITE_SHORT( rainmode );
				WRITE_COORD( rainheight );
			MESSAGE_END();

			if( m_iRainDripsPerSecond )
				ALERT( at_aiconsole, "Sending enabling rain message\n" );
			else
				ALERT( at_aiconsole, "Sending disabling rain message\n" );
		}
		else
		{
			// no rain on this map
			m_iRainDripsPerSecond = 0;
			m_flRainWindX = 0.0f;
			m_flRainWindY = 0.0f;
			m_flRainRandX = 0.0f;
			m_flRainRandY = 0.0f;
			m_iRainIdealDripsPerSecond = 0;
			m_flRainIdealWindX = 0;
			m_flRainIdealWindY = 0;
			m_flRainIdealRandX = 0;
			m_flRainIdealRandY = 0;
			m_flRainEndFade = 0;
			m_flRainNextFadeUpdate = 0;

			ALERT( at_aiconsole, "Clearing rain data\n" );
		}
		m_bRainNeedsUpdate = 0;
	}

	if (m_iTrain & TRAIN_NEW)
	{
		ASSERT( gmsgTrain > 0 );
		// send "health" update message
		MESSAGE_BEGIN( MSG_ONE, gmsgTrain, NULL, pev );
			WRITE_BYTE(m_iTrain & 0xF);
		MESSAGE_END();

		m_iTrain &= ~TRAIN_NEW;
	}

	//
	// New Weapon?
	//
	if (!m_fKnownItem)
	{
		m_fKnownItem = TRUE;

	// WeaponInit Message
	// byte  = # of weapons
	//
	// for each weapon:
	// byte		name str length (not including null)
	// bytes... name
	// byte		Ammo Type
	// byte		Ammo2 Type
	// byte		bucket
	// byte		bucket pos
	// byte		flags	
	// ????		Icons
		
		// Send ALL the weapon info now
		int i;

		for (i = 0; i < MAX_WEAPONS; i++)
		{
			ItemInfo& II = CBaseWeaponContext::ItemInfoArray[i];

			if ( !II.iId )
				continue;

			const char *pszName;
			if (!II.pszName)
				pszName = "Empty";
			else
				pszName = II.pszName;

			MESSAGE_BEGIN( MSG_ONE, gmsgWeaponList, NULL, pev );  
				WRITE_STRING(pszName);			// string	weapon name
				WRITE_BYTE(GetAmmoIndex(II.pszAmmo1));	// byte		Ammo Type
				WRITE_BYTE(II.iMaxAmmo1);				// byte     Max Ammo 1
				WRITE_BYTE(GetAmmoIndex(II.pszAmmo2));	// byte		Ammo2 Type
				WRITE_BYTE(II.iMaxAmmo2);				// byte     Max Ammo 2
				WRITE_BYTE(II.iSlot);					// byte		bucket
				WRITE_BYTE(II.iPosition);				// byte		bucket pos
				WRITE_BYTE(II.iId);						// byte		id (bit index into m_iWeapons)
				WRITE_BYTE(II.iFlags);					// byte		Flags
			MESSAGE_END();
		}
	}


	SendAmmoUpdate();

	// Update all the items
	for ( int i = 0; i < MAX_ITEM_TYPES; i++ )
	{
		if ( m_rgpPlayerItems[i] )  // each item updates it's successors
			m_rgpPlayerItems[i]->UpdateClientData( this );
	}

	// Cache and client weapon change
	m_pClientActiveItem = m_pActiveItem;
	m_iClientFOV = m_iFOV;

}

void CBasePlayer :: SendStartMessages( void )
{
	for( int i = 1; i < gpGlobals->maxEntities; i++ )
	{
		edict_t *pEdict = INDEXENT( i );
		if( !pEdict || pEdict->free || pEdict->v.flags & FL_KILLME )
			continue;

		CBaseEntity *pEntity = CBaseEntity::Instance( pEdict );
		if( !pEntity ) continue;

		pEntity->StartMessage( this );
	}
}

//=========================================================
// FBecomeProne - Overridden for the player to set the proper
// physics flags when a barnacle grabs player.
//=========================================================
BOOL CBasePlayer :: FBecomeProne ( void )
{
	m_afPhysicsFlags |= PFLAG_ONBARNACLE;
	return TRUE;
}

//=========================================================
// BarnacleVictimBitten - bad name for a function that is called
// by Barnacle victims when the barnacle pulls their head
// into its mouth. For the player, just die.
//=========================================================
void CBasePlayer :: BarnacleVictimBitten ( entvars_t *pevBarnacle )
{
	TakeDamage ( pevBarnacle, pevBarnacle, pev->health + pev->armorvalue, DMG_SLASH | DMG_ALWAYSGIB );
}

//=========================================================
// BarnacleVictimReleased - overridden for player who has
// physics flags concerns. 
//=========================================================
void CBasePlayer :: BarnacleVictimReleased ( void )
{
	m_afPhysicsFlags &= ~PFLAG_ONBARNACLE;
}


//=========================================================
// Illumination 
// return player light level plus virtual muzzle flash
//=========================================================
int CBasePlayer :: Illumination( void )
{
	int iIllum = CBaseEntity::Illumination( );

	iIllum += m_iWeaponFlash;
	if (iIllum > 255)
		return 255;
	return iIllum;
}


void CBasePlayer :: EnableControl(BOOL fControl)
{
	if (!fControl)
	{
		pev->flags |= FL_FROZEN;
		SetAbsVelocity( g_vecZero );
	}
	else
		pev->flags &= ~FL_FROZEN;

}

void CBasePlayer :: HideWeapons( BOOL fHideWeapons )
{
	if( fHideWeapons )
	{
		TF_CancelPendingSwitch( "hide-weapons", false );	// P15p
		if( m_pActiveItem )
		{
			m_pActiveItem->Holster();
			pev->weaponmodel = 0;
			// viewmodel reset in tank
		}

		m_iHideHUD |= HIDEHUD_WEAPONS;
	}
	else
	{
		// bring back player's weapons
		if( m_pActiveItem )
			m_pActiveItem->Deploy();

		m_iHideHUD &= ~HIDEHUD_WEAPONS;
	}
}

#define DOT_1DEGREE   0.9998476951564
#define DOT_2DEGREE   0.9993908270191
#define DOT_3DEGREE   0.9986295347546
#define DOT_4DEGREE   0.9975640502598
#define DOT_5DEGREE   0.9961946980917
#define DOT_6DEGREE   0.9945218953683
#define DOT_7DEGREE   0.9925461516413
#define DOT_8DEGREE   0.9902680687416
#define DOT_9DEGREE   0.9876883405951
#define DOT_10DEGREE  0.9848077530122
#define DOT_15DEGREE  0.9659258262891
#define DOT_20DEGREE  0.9396926207859
#define DOT_25DEGREE  0.9063077870367

Vector CBasePlayer :: AutoaimDeflection( Vector &vecSrc, float flDist, float flDelta  )
{
	edict_t		*pEdict = INDEXENT( 1 );
	CBaseEntity	*pEntity;
	float		bestdot;
	Vector		bestdir;
	edict_t		*bestent;
	TraceResult tr;

	if ( g_psv_aim->value == 0 )
	{
		ResetAutoaim ();
		return g_vecZero;
	}

	UTIL_MakeVectors( pev->v_angle + pev->punchangle + m_vecAutoAim );

	// try all possible entities
	bestdir = gpGlobals->v_forward;
	bestdot = flDelta; // +- 10 degrees
	bestent = NULL;

	m_fOnTarget = FALSE;

	UTIL_TraceLine( vecSrc, vecSrc + bestdir * flDist, dont_ignore_monsters, edict(), &tr );


	if ( tr.pHit && tr.pHit->v.takedamage != DAMAGE_NO)
	{
		// don't look through water
		if (!((pev->waterlevel != 3 && tr.pHit->v.waterlevel == 3) 
			|| (pev->waterlevel == 3 && tr.pHit->v.waterlevel == 0)))
		{
			if (tr.pHit->v.takedamage == DAMAGE_AIM)
				m_fOnTarget = TRUE;

			return m_vecAutoAim;
		}
	}

	for ( int i = 1; i < gpGlobals->maxEntities; i++, pEdict++ )
	{
		Vector center;
		Vector dir;
		float dot;

		if ( pEdict->free )	// Not in use
			continue;
		
		if (pEdict->v.takedamage != DAMAGE_AIM)
			continue;
		if (pEdict == edict())
			continue;
//		if (pev->team > 0 && pEdict->v.team == pev->team)
//			continue;	// don't aim at teammate
		if ( !g_pGameRules->ShouldAutoAim( this, pEdict ) )
			continue;

		pEntity = Instance( pEdict );
		if (pEntity == NULL)
			continue;

		if (!pEntity->IsAlive())
			continue;

		// don't look through water
		if ((pev->waterlevel != 3 && pEntity->pev->waterlevel == 3) 
			|| (pev->waterlevel == 3 && pEntity->pev->waterlevel == 0))
			continue;

		center = pEntity->BodyTarget( vecSrc );

		dir = (center - vecSrc).Normalize( );

		// make sure it's in front of the player
		if (DotProduct (dir, gpGlobals->v_forward ) < 0)
			continue;

		dot = fabs( DotProduct (dir, gpGlobals->v_right ) ) 
			+ fabs( DotProduct (dir, gpGlobals->v_up ) ) * 0.5;

		// tweek for distance
		dot *= 1.0 + 0.2 * ((center - vecSrc).Length() / flDist);

		if (dot > bestdot)
			continue;	// to far to turn

		UTIL_TraceLine( vecSrc, center, dont_ignore_monsters, edict(), &tr );
		if (tr.flFraction != 1.0 && tr.pHit != pEdict)
		{
			// ALERT( at_console, "hit %s, can't see %s\n", STRING( tr.pHit->v.classname ), STRING( pEdict->v.classname ) );
			continue;
		}

		// don't shoot at friends
		if (IRelationship( pEntity ) < 0)
		{
			if ( !pEntity->IsPlayer() && !g_pGameRules->IsDeathmatch())
				// ALERT( at_console, "friend\n");
				continue;
		}

		// can shoot at this one
		bestdot = dot;
		bestent = pEdict;
		bestdir = dir;
	}

	if (bestent)
	{
		bestdir = UTIL_VecToAngles (bestdir);
		bestdir = bestdir - pev->v_angle - pev->punchangle;

		if (bestent->v.takedamage == DAMAGE_AIM)
			m_fOnTarget = TRUE;

		return bestdir;
	}

	return Vector( 0, 0, 0 );
}


void CBasePlayer :: ResetAutoaim( void )
{
	if( m_vecAutoAim.x != 0 || m_vecAutoAim.y != 0 )
	{
		SET_CROSSHAIRANGLE( edict(), 0, 0 );
		m_vecAutoAim = g_vecZero;
		m_lastx = m_lastx = 0;
	}

	m_fOnTarget = FALSE;
}

/*
=============
SetCustomDecalFrames

  UNDONE:  Determine real frame limit, 8 is a placeholder.
  Note:  -1 means no custom frames present.
=============
*/
void CBasePlayer :: SetCustomDecalFrames( int nFrames )
{
	if (nFrames > 0 &&
		nFrames < 8)
		m_nCustomSprayFrames = nFrames;
	else
		m_nCustomSprayFrames = -1;
}

/*
=============
GetCustomDecalFrames

  Returns the # of custom frames this player's custom clan logo contains.
=============
*/
int CBasePlayer :: GetCustomDecalFrames( void )
{
	return m_nCustomSprayFrames;
}


//=========================================================
// DropPlayerItem - drop the named item, or if no name,
// the active item. 
//=========================================================
void CBasePlayer::DropPlayerItem ( char *pszItemName, bool withReserve )
{
	// P11d (criterion 7): nothing happens when dead, spectating, observing or at intermission
	if ( !IsAlive() || ( pev->flags & FL_SPECTATOR ) || ( m_afPhysicsFlags & PFLAG_OBSERVER ) || g_fGameOver )
	{
		return;
	}

	if ( pszItemName && !strlen( pszItemName ) )
	{
		// if this string has no length, the client didn't type a name!
		// assume player wants to drop the active item.
		pszItemName = NULL;
	} 

	CBasePlayerItem *pWeapon = NULL;
	int i;

	for ( i = 0 ; i < MAX_ITEM_TYPES && !pWeapon ; i++ )
	{
		pWeapon = m_rgpPlayerItems[ i ];

		while ( pWeapon )
		{
			if ( pszItemName )
			{
				// try to match by name. 
				if ( !strcmp( pszItemName, STRING( pWeapon->pev->classname ) ) )
					break;
			}
			else if ( pWeapon == m_pActiveItem )
			{
				// trying to drop active item
				break;
			}

			pWeapon = pWeapon->m_pNext; 
		}
	}

	if ( !pWeapon )
	{
		return;	// no active weapon, or no weapon of that name
	}

	TF_DropItem( pWeapon, withReserve );
}

//=========================================================
// P15t: the drop key. +tfdrop / -tfdrop (client) send tf_dropdown / tf_dropup. The server decides: released before kDropReserveHoldSeconds = the
// G tap (the weapon in hand drops without the reserve, on release); held that long = the weapon in hand drops with the whole reserve of its
// ammo type at the mark, without waiting for the release. Switching weapon, dying or spawning cancels a hold. Same code in single-player and multiplayer.
//=========================================================
static bool TfDropKeyUsable( CBasePlayer *pl )
{
	return pl->IsAlive() && !( pl->pev->flags & FL_SPECTATOR ) && !( pl->m_afPhysicsFlags & PFLAG_OBSERVER ) && !g_fGameOver;
}

void CBasePlayer::TF_DropKeyDown( void )
{
	if ( !TfDropKeyUsable( this ) || m_tfDropKey.down )
		return;
	m_iTfDropKeyWeapon = m_pActiveItem ? m_pActiveItem->iWeaponID() : 0;
	m_tfDropKey.OnDown( gpGlobals->time );
	ALERT( at_aiconsole, "TFDROP key down t=%.2f weapon=%s\n", gpGlobals->time, m_pActiveItem ? STRING( m_pActiveItem->pev->classname ) : "none" );
}

void CBasePlayer::TF_DropKeyUp( void )
{
	if ( !m_tfDropKey.down )
		return;
	if ( m_tfDropKey.OnUp( gpGlobals->time ) )
	{
		ALERT( at_aiconsole, "TFDROP key tap t=%.2f: drop without the reserve\n", gpGlobals->time );
		if ( m_pActiveItem && m_pActiveItem->iWeaponID() == m_iTfDropKeyWeapon )
			DropPlayerItem( NULL, false );
		else
			ALERT( at_aiconsole, "TFDROP key tap cancelled: the weapon in hand changed\n" );
	}
}

void CBasePlayer::TF_DropKeyCancel( const char *why )
{
	if ( m_tfDropKey.down )
		ALERT( at_aiconsole, "TFDROP key cancelled (%s)\n", why );
	m_tfDropKey.Reset();
}

void CBasePlayer::TF_DropKeyThink( void )
{
	if ( !m_tfDropKey.down )
		return;
	if ( !TfDropKeyUsable( this ) )
	{
		TF_DropKeyCancel( "dead or not playing" );
		return;
	}
	if ( !m_pActiveItem || m_pActiveItem->iWeaponID() != m_iTfDropKeyWeapon )
	{
		TF_DropKeyCancel( "the weapon in hand changed" );	// human 2026-12-04: switching weapon during the hold cancels the drop
		return;
	}
	if ( m_tfDropKey.Think( gpGlobals->time ) )
	{
		ALERT( at_aiconsole, "TFDROP key hold t=%.2f: drop with the reserve\n", gpGlobals->time );
		DropPlayerItem( NULL, true );
		m_tfDropKey.Reset();	// the hold is done: the release later does nothing, and no stale state is left for the weapon the drop selected
	}
}

//=========================================================
// TF_DropItem - P11j: the second half of the G drop (P11d), for one specific item. Used by DropPlayerItem and by give.
//=========================================================
bool CBasePlayer::TF_DropItem( CBasePlayerItem *pWeapon, bool withReserve )
{
	// P15ba.3 (D6): the VIP drops nothing (the G tap, the G hold, drop, dropreserve, the pickup swaps)
	if ( tf_vip_server::RefusesDrop( this, STRING( pWeapon->pev->classname ) ) )
		return false;

	// the slot rule says whether this slot may be dropped by G; P15as: a weapon's own droppable property (a melee weapon) wins over it. The knife: nothing happens.
	const int iId = pWeapon->iWeaponID();
	const int iSlot = ( iId >= 0 && iId < MAX_WEAPONS ) ? CBaseWeaponContext::ItemInfoArray[ iId ].iSlot : -1;
	if ( !tf_loadout::CanDropItem( iSlot, (tf_loadout::DropOverride)pWeapon->TF_DropOverride() ) )
	{
		return false;
	}

	// P15ac (D10): the drop command drops the whole stack of a grenade (the box shows one grenade and gives the whole count back); never while the
	// grenade is busy (the pin is out, pullpin, throw or draw): the throw is the only way to let go of a live grenade
	if ( tf_grenade::DefFor( iId ) )
	{
		CBaseWeaponContext *gctx = TF_ContextOf( pWeapon );
		if ( gctx && gctx->UsesGrenadeAnims() && static_cast<CGrenadeWeaponContext *>( gctx )->ThrowInProgress() )
		{
			ALERT( at_aiconsole, "TFGREN drop refused reason=%s p=%d w=%s\n", static_cast<CGrenadeWeaponContext *>( gctx )->IsPinOut() ? "pin-out" : "throwing", entindex(), STRING( pWeapon->pev->classname ));
			return false;
		}
		withReserve = true;
		ALERT( at_aiconsole, "TFGREN drop p=%d w=%s count=%d\n", entindex(), STRING( pWeapon->pev->classname ), pWeapon->pszAmmo1() ? AmmoInventory( GetAmmoIndex( pWeapon->pszAmmo1() )) : 0 );
	}

	// P15p: no holster on a drop. A holster running toward another weapon ends; the weapon that stays in hand plays its draw again below
	const bool wasHolstering = m_pTfPendingItem != NULL;
	CBasePlayerItem *pActiveBeforeDrop = m_pActiveItem;
	TF_CancelPendingSwitch( "drop", false );

	// dropping during a reload cancels it; the clip keeps the rounds it had before the reload (CS)
	CBasePlayerWeapon *pGun = (CBasePlayerWeapon *)pWeapon->GetWeaponPtr();
	if ( pGun && pGun->m_pWeaponContext && pGun->m_pWeaponContext->m_fInReload )
	{
		pGun->m_pWeaponContext->m_fInReload = FALSE;
		ALERT( at_aiconsole, "TFDROP reload cancelled by the drop\n" );
	}

	g_pGameRules->GetNextBestWeapon( this, pWeapon );
	ALERT( at_aiconsole, "TFDROP %s dropped, now holding %s\n", STRING( pWeapon->pev->classname ), m_pActiveItem == pWeapon ? "nothing else (no other weapon to switch to)" : ( m_pActiveItem ? STRING( m_pActiveItem->pev->classname ) : "nothing" ));

	UTIL_MakeVectors( GetAbsAngles() ); 

	RemoveWeapon( iId );	// take item off hud

	if( wasHolstering && m_pActiveItem && m_pActiveItem == pActiveBeforeDrop && pActiveBeforeDrop != pWeapon )
		m_pActiveItem->Deploy();	// P15p: still in hand, it was mid-holster: it draws again

	// thrown forward in the look direction. P12m: only the loaded rounds go with it and the reserve stays with the player; P15t: a held drop
	// (withReserve) takes the whole reserve of the ammo type with it, even when another carried weapon uses that type
	TF_DropWeaponInBox( pWeapon, GetAbsOrigin() + gpGlobals->v_forward * 10, gpGlobals->v_forward * 400, withReserve );

	if ( !m_pActiveItem )
	{
		// no weapon left: tell the HUD (ammo counter and crosshair hide, as P10b "no weapon")
		MESSAGE_BEGIN( MSG_ONE, gmsgCurWeapon, NULL, pev );
			WRITE_BYTE( 0 );
			WRITE_BYTE( 0 );
			WRITE_BYTE( 0 );
		MESSAGE_END();
	}

	return true;
}

//=========================================================
// TF_CountItemsInSlot - P11j: the items the player carries in a HUD slot (ItemInfo::iSlot), optionally leaving one out.
// Writes up to iMaxOut items to ppOut (may be NULL); returns the full count.
//=========================================================
int CBasePlayer::TF_CountItemsInSlot( int iSlot, CBasePlayerItem **ppOut, int iMaxOut, CBasePlayerItem *pExclude )
{
	int iCount = 0;

	for ( int i = 0; i < MAX_ITEM_TYPES; i++ )
	{
		for ( CBasePlayerItem *pItem = m_rgpPlayerItems[ i ]; pItem; pItem = pItem->m_pNext )
		{
			const int iId = pItem->iWeaponID();
			if ( pItem != pExclude && iId >= 0 && iId < MAX_WEAPONS && CBaseWeaponContext::ItemInfoArray[ iId ].iSlot == iSlot )
			{
				if ( ppOut && iCount < iMaxOut )
					ppOut[ iCount ] = pItem;
				iCount++;
			}
		}
	}

	return iCount;
}

//=========================================================
// P13g: the third-person reload pose. TF_StartReloadPose plays the reload sequence at the rate that makes it last `duration` seconds, the pose is held until then
// (SetAnimation), TF_RetimeReloadPose re-scales the rest of it (the M3 entering its pump early) and TF_EndReloadPose ends it at once (cancel).
//=========================================================
// P13h: called from StartFrame for every player: the one frame of EF_NOINTERP of a duck / unduck, set where SV_PrepWorldFrame cannot clear it before the snapshot
void CBasePlayer::TF_NetSnapFrame( void )
{
	// a client gets a snapshot every 1 / cl_updaterate (20 to 60 Hz), the server runs at 100 Hz: a flag for one frame is mostly missed, so it stays on for 0.12 s
	if( gpGlobals->time >= m_flTfSnapUntil )
		return;
	pev->effects |= EF_NOINTERP;
}

void CBasePlayer::TF_StartReloadPose( float duration, int weaponId )
{
	m_flTfReloadPoseStart = gpGlobals->time;
	m_flTfReloadPoseEnd = gpGlobals->time + duration;
	m_iTfReloadWeapon = weaponId;
	m_fTfReloadDucking = FBitSet( pev->flags, FL_DUCKING ) != 0;
	m_flTfReloadSeqSeconds = 0.0f;
	SetAnimation( PLAYER_RELOAD );
	if ( m_Activity == ACT_RELOAD && m_flTfReloadSeqSeconds > 0.0f )
	{
		pev->framerate = tf_player_anim::ReloadFramerate( m_flTfReloadSeqSeconds, duration );	// after ResetSequenceInfo, which sets 1
		ALERT( at_aiconsole, "TFPANIM reload start seq=%d seconds=%.3f rate=%.4f duration=%.3f weapon=%d p=%d\n", pev->sequence, m_flTfReloadSeqSeconds, pev->framerate, duration, weaponId, entindex() );
	}
	else
	{
		m_flTfReloadPoseEnd = 0.0f;	// no reload sequence for this model/extension: no pose
		ALERT( at_aiconsole, "TFPANIM reload start none (no sequence) weapon=%d p=%d\n", weaponId, entindex() );
	}
}

void CBasePlayer::TF_RetimeReloadPose( float remaining )
{
	if ( m_flTfReloadPoseEnd <= gpGlobals->time || m_flTfReloadSeqSeconds <= 0.0f )
		return;
	m_flTfReloadPoseEnd = gpGlobals->time + remaining;
	pev->framerate = tf_player_anim::RetimeFramerate( pev->frame, m_flTfReloadSeqSeconds, remaining );
	ALERT( at_aiconsole, "TFPANIM reload retime frame=%.1f remaining=%.3f rate=%.4f p=%d\n", pev->frame, remaining, pev->framerate, entindex() );
}

void CBasePlayer::TF_EndReloadPose( const char *why )
{
	if ( m_flTfReloadPoseEnd <= 0.0f )
		return;
	ALERT( at_aiconsole, "TFPANIM reload end why=%s t=%.3f weapon=%d p=%d\n", why, gpGlobals->time - m_flTfReloadPoseStart, m_iTfReloadWeapon, entindex() );
	m_flTfReloadPoseEnd = 0.0f;
	pev->framerate = 1.0f;
}

//=========================================================
// TF_BackWeaponId - P13e: the weapon shown on the back: the carried Primary-slot weapon (HUD slot 1, ItemInfo::iSlot 0) while it is not
// the active item. The rule is tf_back_weapon::Decide (pure, self-tested).
//=========================================================
// P15p B: the pose bits of this player: the weapon in hand is empty (kHandEmpty), the weapon on the back is empty (kBackEmpty). The p_ model of a weapon
// without an idle_empty sequence ignores them (sequence 0).
int CBasePlayer::TF_WeaponPoseBits( void )
{
	bool hand = m_pActiveItem && m_pActiveItem->TF_AnimEmpty();
	bool back = false;
	const int backId = TF_BackWeaponId();
	if ( backId )
	{
		CBasePlayerItem *primary[ 8 ];
		const int n = TF_CountItemsInSlot( 0, primary, 8 );
		for ( int i = 0; i < n && i < 8; i++ )
			if ( primary[ i ]->iWeaponID() == backId )
			{
				back = primary[ i ]->TF_AnimEmpty();
				break;
			}
	}
	return tf_weapon_pose::PackPoseBits( hand, back );
}

// P15db.4: the attachment (ACOG) the gun in the hand carries, and the one on the gun shown on the back: 2 bits each (tf_attach_net), sent in entity_state_t::iuser4
tf_weapon_attach::ItemId CBasePlayer::TF_HandScopeItem( void )
{
	return m_pActiveItem ? tf_attach_server::ScopeOf( m_pActiveItem ) : tf_weapon_attach::ItemId::None;
}

int CBasePlayer::TF_AttachPacked( void )
{
	tf_weapon_attach::ItemId back = tf_weapon_attach::ItemId::None;
	const int backId = TF_BackWeaponId();
	if ( backId )
	{
		CBasePlayerItem *primary[ 8 ];
		const int n = TF_CountItemsInSlot( 0, primary, 8 );
		for ( int i = 0; i < n && i < 8; i++ )
			if ( primary[ i ]->iWeaponID() == backId )
			{
				back = tf_attach_server::ScopeOf( primary[ i ] );
				break;
			}
	}
	return tf_attach_net::PackPlayer( TF_HandScopeItem(), back );
}

int CBasePlayer::TF_BackWeaponId( void )
{
	tf_back_weapon::Input in;
	in.alive = pev->deadflag == DEAD_NO && pev->health > 0;
	in.observer = ( pev->flags & FL_SPECTATOR ) != 0 || ( m_afPhysicsFlags & PFLAG_OBSERVER ) != 0;
	in.noDraw = ( pev->effects & EF_NODRAW ) != 0;
	in.primaryId = 0;
	in.activeId = m_pActiveItem ? m_pActiveItem->iWeaponID() : 0;

	CBasePlayerItem *primary[ 2 ];
	const int nPrimary = TF_CountItemsInSlot( 0, primary, 2 );
	if ( nPrimary > 0 )
		in.primaryId = primary[ 0 ]->iWeaponID();

	// P13j: which primary goes in which back slot (today only slot 0 is networked and drawn: the one carried primary)
	const int gate = tf_back_weapon::Decide( in );
	int carried[ 2 ] = { in.primaryId, 0 }, slots[ tf_back_weapon::kBackSlots ];
	tf_back_weapon::AssignBackSlots( carried, 1, in.activeId, slots );
	( void )nPrimary;
	return gate ? slots[ 0 ] : 0;
}

//=========================================================
// TF_BackWeaponModelIndex - P13m: the server's own precache index of the p_ model of the carried Primary-slot weapon with id backId. The path is read from the
// weapon (CBasePlayerWeapon::PlayerWeaponModel), so a model swap on that weapon is followed. 0 = no such weapon or the model is not precached (warned once per map).
//=========================================================
static int TF_ModelIndexOf( const char *path )
{
	return MODEL_INDEX( path );
}

int CBasePlayer::TF_BackWeaponModelIndex( int backId )
{
	if ( backId < 1 || backId > tf_back_weapon::kMaxId )
		return 0;

	CBasePlayerItem *primary[ 8 ];
	const int nPrimary = TF_CountItemsInSlot( 0, primary, 8 );
	for ( int i = 0; i < nPrimary && i < 8; i++ )
	{
		if ( primary[ i ]->iWeaponID() != backId )
			continue;
		bool newlyMissing = false;
		const int idx = g_tfBackModelIndex.Resolve( backId, primary[ i ]->PlayerWeaponModel(), TF_ModelIndexOf, &newlyMissing );
		if ( newlyMissing )
			ALERT( at_console, "TFBACK server: %s (weapon id %d) is not precached: not drawn on the back\n", primary[ i ]->PlayerWeaponModel(), backId );
		return idx;
	}
	return 0;
}

//=========================================================
// TF_GiveWeapon - P11j: give <weapon>. If the weapon's slot is occupied, drop (or remove) the occupant, then give the new
// weapon and select it. The caller has already checked sv_cheats.
//=========================================================
// P15ag: a flashbang reached this player. The server decides the strength (one authority, single-player and multiplayer alike); the client presents it (TFFlash).
// afterimage 0 = no screen effect (behind a wall): the ring and the muffle only. The muffle lasts as long as the tinnitus and only when it is strong enough.
void CBasePlayer::TF_ApplyFlash( float afterimage, float tinnitus, float effectTime, const Vector &blast )
{
	const unsigned char img = tf_flashbang::PackStrength( afterimage ), tin = tf_flashbang::PackStrength( tinnitus );
	const float strength = afterimage > tinnitus ? afterimage : tinnitus;
	const float dur = tf_flashbang::EffectDuration( strength, effectTime );
	if( afterimage >= tf_flashbang::kMinStrength )	// P15by.1: the afterimage that blinds this player (the bots' rule: the longer remaining wins), read by the radar hearing rule
	{
		const tf_flashbang::Pending running = { m_flTfFlashImg, m_flTfFlashAt, m_flTfFlashT };
		if( !( m_flTfFlashImg > 0.0f ) || tf_flashbang::NewFlashWins( running, gpGlobals->time, afterimage, effectTime ))
		{
			m_flTfFlashAt = gpGlobals->time;
			m_flTfFlashImg = afterimage;
			m_flTfFlashT = effectTime;
		}
	}
	MESSAGE_BEGIN( MSG_ONE, gmsgTFFlash, NULL, pev );
		WRITE_BYTE( img );
		WRITE_BYTE( tin );
		WRITE_SHORT( (int)floorf( effectTime * 100.0f + 0.5f ));
		WRITE_COORD( blast.x );
		WRITE_COORD( blast.y );
		WRITE_COORD( blast.z );
	MESSAGE_END();
	ALERT( at_aiconsole, "TFFLASH send p=%d img=%d tin=%d T=%.2f dur=%.2f\n", entindex(), (int)img, (int)tin, effectTime, dur );
	if( tf_flashbang::MuffleApplies( tinnitus ))
	{
		const float until = gpGlobals->time + tf_flashbang::EffectDuration( tinnitus, effectTime );
		if( until > m_flFlashMuffleEnd )
		{
			m_flFlashMuffleEnd = until;
			ALERT( at_aiconsole, "TFFLASH muffle p=%d until=%.2f\n", entindex(), until );
		}
	}
#ifdef TF_DEV_TESTS
	TF_RecordFlashSent( entindex(), img, tin );
#endif
}

bool CBasePlayer::TF_GiveWeapon( const tf_weapon_registry::WeaponEntry &entry )
{
	if ( !IsAlive() || ( pev->flags & FL_SPECTATOR ) || ( m_afPhysicsFlags & PFLAG_OBSERVER ) || g_fGameOver )
	{
		ClientPrint( pev, HUD_PRINTCONSOLE, "give: not now\n" );
		return false;
	}

	// P15ac (D9): a grenade is given by its own rule: the same type adds one (up to its max carry, else ignored), another type in its grenade slot
	// is dropped (the whole stack) first. Single-player and multiplayer run this one code.
	if ( const tf_grenade::Def *gdef = tf_grenade::DefFor( entry.weaponId ))
	{
		CBasePlayerItem *held[ 8 ];
		const int nHeld = TF_CountItemsInSlot( CBaseWeaponContext::ItemInfoArray[ entry.weaponId ].iSlot, held, 8 );
		CBasePlayerItem *other = NULL;
		bool same = false;
		for ( int i = 0; i < nHeld && i < 8; i++ )
		{
			const tf_grenade::Def *od = tf_grenade::DefFor( held[ i ]->iWeaponID());
			if ( !od || od->grenadeSlot != gdef->grenadeSlot )
				continue;
			if ( od->weaponId == gdef->weaponId )
				same = true;
			else
				other = held[ i ];
		}
		const int idx = GetAmmoIndex( gdef->ammoName );
		const int count = ( same && idx >= 0 ) ? AmmoInventory( idx ) : 0;
		const tf_grenade::GiveKind kind = tf_grenade::DecideGive( same, count, gdef->maxCarry, other != NULL );
		ALERT( at_aiconsole, "TFGREN give p=%d code=%s held=%d max=%d action=%s\n", entindex(), entry.code, count, gdef->maxCarry, tf_grenade::GiveKindName( kind ));
		if ( kind == tf_grenade::GiveKind::IgnoreFull )
		{
			ClientPrint( pev, HUD_PRINTCONSOLE, UTIL_VarArgs( "give: %s already at max carry (%d)\n", entry.code, gdef->maxCarry ));
			return false;
		}
		if ( kind == tf_grenade::GiveKind::DropOtherThenGive && !TF_DropItem( other, true ))
		{
			ClientPrint( pev, HUD_PRINTCONSOLE, "give: cannot drop the grenade of that slot now\n" );
			return false;
		}
		GiveNamedItem( entry.classname );
		SelectItem( entry.classname, tf_weapon_switch::How::Instant );
		ClientPrint( pev, HUD_PRINTCONSOLE, UTIL_VarArgs( "give: gave %s\n", entry.code ));
		return true;
	}

	const int iSlot = CBaseWeaponContext::ItemInfoArray[ entry.weaponId ].iSlot;
	CBasePlayerItem *occupants[ 8 ];
	const int iCount = TF_CountItemsInSlot( iSlot, occupants, 8 );
	// P15as: the occupant's own droppable property decides a full slot (the knife is replaced, a droppable melee weapon is thrown)
	const tf_loadout::GiveAction action = tf_loadout::DecideGive( iSlot, iCount, iCount > 0 ? (tf_loadout::DropOverride)occupants[ 0 ]->TF_DropOverride() : tf_loadout::DropOverride::SlotRule );
	ALERT( at_aiconsole, "TFGIVE player=%d code=%s slot=%d action=%s\n", entindex(), entry.code, iSlot, tf_loadout::GiveActionName( action ));

	char szOld[ 64 ] = "";
	const int iToClear = iCount < 8 ? iCount : 8;
	for ( int i = 0; i < iToClear && action != tf_loadout::GiveAction::Give; i++ )
	{
		CBasePlayerItem *pOld = occupants[ i ];
		const tf_weapon_registry::WeaponEntry *oldEntry = tf_weapon_registry::FindByClassname( STRING( pOld->pev->classname ));
		const char *szOldName = oldEntry ? oldEntry->code : STRING( pOld->pev->classname );

		if ( action == tf_loadout::GiveAction::DropThenGive )
		{
			if ( !TF_DropItem( pOld ))
			{
				ClientPrint( pev, HUD_PRINTCONSOLE, UTIL_VarArgs( "give: cannot drop %s\n", szOldName ));
				return false;
			}
		}
		else
		{
			// not droppable (the knife): replaced, nothing reaches the floor
			g_pGameRules->GetNextBestWeapon( this, pOld );
			RemoveWeapon( pOld->iWeaponID() );
			RemovePlayerItem( pOld );
			pOld->Kill();
		}
		strncpy( szOld, szOldName, sizeof( szOld ) - 1 );
	}

	GiveNamedItem( entry.classname );
	SelectItem( entry.classname, tf_weapon_switch::How::Instant );	// P15p (Q-P2): a system selection never holsters

	if ( szOld[ 0 ] )
		ClientPrint( pev, HUD_PRINTCONSOLE, UTIL_VarArgs( "give: dropped %s, gave %s\n", szOld, entry.code ));
	else
		ClientPrint( pev, HUD_PRINTCONSOLE, UTIL_VarArgs( "give: gave %s\n", entry.code ));
	return true;
}

//=========================================================
// TF_DropWeaponInBox - P11d: pack one weapon into its own weaponbox. P12m: only its loaded rounds go with it; the reserve stays.
// Used by the G drop and by the multiplayer death drop. The box shows the weapon's world model and, in multiplayer, expires
// after tf_weapon_staytime (0 = never; no think is set at all).
//=========================================================
CWeaponBox *CBasePlayer::TF_DropWeaponInBox( CBasePlayerItem *pItem, const Vector &origin, const Vector &velocity, bool withReserve, int reserveOverride )
{
	{	// P12p: the weapon keeps its fire mode in the box (log only)
		CBasePlayerWeapon *pDropped = dynamic_cast<CBasePlayerWeapon *>( pItem->GetWeaponPtr() );
		if ( pDropped && pDropped->m_pWeaponContext )
			ALERT( at_aiconsole, "TFTRIGGER drop w=%s mode=%s player=%d\n", pDropped->m_pWeaponContext->WeaponLogName(), tf_trigger::ModeName( pDropped->m_pWeaponContext->GetTriggerMode() ), entindex() );
	}

	// P12m: the box holds the weapon and its own clip only and the player keeps the reserve. P15t: withReserve (the held G drop, the death drop)
	// also packs the reserve of the weapon's ammo type (reserveOverride >= 0: that many, the death-drop split) and takes it from the player.
	int iReserve = 0, iAmmoIndex = -1;
	const char *szAmmo = pItem->pszAmmo1();
	if ( szAmmo && *szAmmo )
	{
		iAmmoIndex = GetAmmoIndex( szAmmo );
		if ( iAmmoIndex != -1 )
			iReserve = m_rgAmmo[ iAmmoIndex ];
	}

	int iPacked = 0;
	if ( withReserve && iAmmoIndex != -1 )
	{
		iPacked = ( reserveOverride >= 0 ) ? reserveOverride : iReserve;
		if ( iPacked > iReserve )
			iPacked = iReserve;
		m_rgAmmo[ iAmmoIndex ] = iReserve - iPacked;
	}

	return TF_PackWeaponInBox( pItem, origin, GetAbsAngles(), velocity, edict(), iPacked, iReserve - iPacked );	// P14c: the shared body
}

//=========================================================
// HasPlayerItem Does the player already have this item?
//=========================================================
BOOL CBasePlayer::HasPlayerItem( CBasePlayerItem *pCheckItem )
{
	CBasePlayerItem *pItem = m_rgpPlayerItems[pCheckItem->iItemSlot()];

	while (pItem)
	{
		if (FClassnameIs( pItem->pev, STRING( pCheckItem->pev->classname) ))
		{
			return TRUE;
		}
		pItem = pItem->m_pNext;
	}

	return FALSE;
}

//=========================================================
// HasNamedPlayerItem Does the player already have this item?
//=========================================================
BOOL CBasePlayer::HasNamedPlayerItem( const char *pszItemName )
{
	CBasePlayerItem *pItem;
	int i;
 
	for ( i = 0 ; i < MAX_ITEM_TYPES ; i++ )
	{
		pItem = m_rgpPlayerItems[ i ];
		
		while (pItem)
		{
			if ( !strcmp( pszItemName, STRING( pItem->pev->classname ) ) )
			{
				return TRUE;
			}
			pItem = pItem->m_pNext;
		}
	}

	return FALSE;
}

//=========================================================
// 
//=========================================================
BOOL CBasePlayer :: SwitchWeapon( CBasePlayerItem *pWeapon ) 
{
	if ( !pWeapon->CanDeploy() )
	{
		return FALSE;
	}
	
	// P15ca.2: a switch the server makes on its own (drop auto-select, last grenade, pick-up into an empty hand) shows its draw to the owner; not inside Spawn
	// (the client deploys on respawn, P15aq.3b forbids early messages there)
	CTfServerSwitchScope tfServerSwitch( IsAlive() && !m_fTfInSpawn ? this : nullptr, "switch-weapon" );
	ResetAutoaim( );
	TF_CancelPendingSwitch( "switch-weapon", false );	// P15p: the drop auto-select and a pick-up into an empty hand switch at once, no holster
	
	if (m_pActiveItem)
	{
		m_pActiveItem->Holster( );
	}

	m_pActiveItem = pWeapon;
	pWeapon->Deploy( );

	return TRUE;
}

//=========================================================
// Dead HEV suit prop
//=========================================================
class CDeadHEV : public CBaseMonster
{
	DECLARE_CLASS( CDeadHEV, CBaseMonster );
public:
	void Spawn( void );
	int Classify ( void ) { return	CLASS_HUMAN_MILITARY; }

	void KeyValue( KeyValueData *pkvd );

	int m_iPose;// which sequence to display	-- temporary, don't need to save
	static char *m_szPoses[4];
};

char *CDeadHEV::m_szPoses[] = { "deadback", "deadsitting", "deadstomach", "deadtable" };

void CDeadHEV::KeyValue( KeyValueData *pkvd )
{
	if (FStrEq(pkvd->szKeyName, "pose"))
	{
		m_iPose = atoi(pkvd->szValue);
		pkvd->fHandled = TRUE;
	}
	else 
		BaseClass::KeyValue( pkvd );
}

LINK_ENTITY_TO_CLASS( monster_hevsuit_dead, CDeadHEV );

//=========================================================
// ********** DeadHEV SPAWN **********
//=========================================================
void CDeadHEV :: Spawn( void )
{
	PRECACHE_MODEL("models/player.mdl");
	SET_MODEL(ENT(pev), "models/player.mdl");

	pev->effects		= 0;
	pev->yaw_speed		= 8;
	pev->sequence		= 0;
	pev->body			= 1;
	m_bloodColor		= BLOOD_COLOR_RED;

	pev->sequence = LookupSequence( m_szPoses[m_iPose] );

	if (pev->sequence == -1)
	{
		ALERT ( at_console, "Dead hevsuit with bad pose\n" );
		pev->sequence = 0;
		pev->effects = EF_BRIGHTFIELD;
	}

	// Corpses have less health
	pev->health			= 8;

	MonsterInitDead();
}

// =================== PLAYER_KEYCATCHER ==============================================
static catchtable_t gPlayerButtonTable[] =
{
{ "attack", IN_ATTACK },
{ "jump", IN_JUMP },
{ "duck", IN_DUCK },
{ "forward", IN_FORWARD },
{ "back", IN_BACK },
{ "use", IN_USE },
{ "left", IN_LEFT },
{ "right", IN_RIGHT },
{ "moveleft", IN_MOVELEFT },
{ "moveright", IN_MOVERIGHT },
{ "attack2", IN_ATTACK2 },
{ "run", IN_RUN },
{ "reload", IN_RELOAD },
{ "alt1", IN_ALT1 },
{ "score", IN_SCORE },
};

BEGIN_DATADESC( CPlayerKeyCatcher )
	DEFINE_KEYFIELD( m_iszKeyPressed, FIELD_STRING, "m_iszKeyPressed" ),
	DEFINE_KEYFIELD( m_iszKeyReleased, FIELD_STRING, "m_iszKeyReleased" ),
	DEFINE_KEYFIELD( m_iszKeyHoldDown, FIELD_STRING, "m_iszKeyHoldDown" ),
END_DATADESC()

LINK_ENTITY_TO_CLASS( player_keycatcher, CPlayerKeyCatcher );

void CPlayerKeyCatcher :: Spawn( void )
{
	m_iState = STATE_OFF;
}

int CPlayerKeyCatcher :: Restore( CRestore &restore )
{
	int status = BaseClass::Restore(restore);

	m_iState = STATE_OFF;

	return status;
}

void CPlayerKeyCatcher :: KeyValue( KeyValueData *pkvd )
{
	if( FStrEq( pkvd->szKeyName, "m_iszKeyPressed" ))
	{
		m_iszKeyPressed = ALLOC_STRING( pkvd->szValue );
		pkvd->fHandled = TRUE;
	}
	else if( FStrEq( pkvd->szKeyName, "m_iszKeyReleased" ))
	{
		m_iszKeyReleased = ALLOC_STRING( pkvd->szValue );
		pkvd->fHandled = TRUE;
	}
	else if( FStrEq( pkvd->szKeyName, "m_iszKeyHoldDown" ))
	{
		m_iszKeyHoldDown = ALLOC_STRING( pkvd->szValue );
		pkvd->fHandled = TRUE;
	}
	else if( FStrEq( pkvd->szKeyName, "m_iszKeyToCatch" ))
	{
		int i;
		for( i = 0; i < ARRAYSIZE( gPlayerButtonTable ); i++ )
		{
			if( !Q_stricmp( pkvd->szValue, gPlayerButtonTable[i].buttonName ))
			{
				pev->button = gPlayerButtonTable[i].buttonCode;
				break;
			} 
		}

		if( i == ARRAYSIZE( gPlayerButtonTable ))
			ALERT( at_error, "%s has invalid keyname %s\n", GetClassname(), pkvd->szValue );
		pkvd->fHandled = TRUE;
	}
	else CBaseDelay::KeyValue( pkvd );
}

void CPlayerKeyCatcher :: CatchButton( CBaseEntity *pActivator, int buttons, int pressed, int released )
{
	if( !( pressed & pev->button ) && !( released & pev->button ) && !( buttons & pev->button ))
		return;	// ignore other buttons

	if( IsLockedByMaster( pActivator ))
		return;	// temporare blocked

	if( pressed & pev->button )
	{
		m_iState = STATE_ON;
		UTIL_FireTargets( m_iszKeyPressed, pActivator, this, USE_ON );
          }

	if( buttons & pev->button )
	{
		m_iState = STATE_ON;
		UTIL_FireTargets( m_iszKeyHoldDown, pActivator, this, USE_TOGGLE );
	}

	if( released & pev->button )
	{
		m_iState = STATE_OFF;
		UTIL_FireTargets( m_iszKeyReleased, pActivator, this, USE_OFF );
          }
}

#define SF_REMOVE_SUIT	BIT( 0 )
#define SF_REMOVE_CYCLER	BIT( 1 )

class CStripWeapons : public CPointEntity
{
	DECLARE_CLASS( CStripWeapons, CPointEntity );
public:
	void	Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value );
};

LINK_ENTITY_TO_CLASS( player_weaponstrip, CStripWeapons );

void CStripWeapons :: Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value )
{
	CBasePlayer *pPlayer = NULL;

	if ( pActivator && pActivator->IsPlayer() )
	{
		pPlayer = (CBasePlayer *)pActivator;
	}
	else if ( !g_pGameRules->IsDeathmatch() )
	{
		pPlayer = (CBasePlayer *)UTIL_PlayerByIndex( 1 );
	}

	if ( pPlayer )
		pPlayer->RemoveAllItems( FBitSet( pev->spawnflags, SF_REMOVE_CYCLER ));	// P11b: SF_REMOVE_SUIT is ignored (no suit)
}


class CRevertSaved : public CPointEntity
{
	DECLARE_CLASS( CRevertSaved, CPointEntity );
public:
	void	Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value );
	void	MessageThink( void );
	void	LoadThink( void );
	void	KeyValue( KeyValueData *pkvd );

	DECLARE_DATADESC();

	inline	float	Duration( void ) { return pev->dmg_take; }
	inline	float	HoldTime( void ) { return pev->dmg_save; }
	inline	float	MessageTime( void ) { return m_messageTime; }
	inline	float	LoadTime( void ) { return m_loadTime; }

	inline	void	SetDuration( float duration ) { pev->dmg_take = duration; }
	inline	void	SetHoldTime( float hold ) { pev->dmg_save = hold; }
	inline	void	SetMessageTime( float time ) { m_messageTime = time; }
	inline	void	SetLoadTime( float time ) { m_loadTime = time; }

private:
	float	m_messageTime;
	float	m_loadTime;
};

LINK_ENTITY_TO_CLASS( player_loadsaved, CRevertSaved );

BEGIN_DATADESC( CRevertSaved )
	DEFINE_FIELD( m_messageTime, FIELD_FLOAT ),	// These are not actual times, but durations, so save as floats
	DEFINE_FIELD( m_loadTime, FIELD_FLOAT ),
	DEFINE_FUNCTION( MessageThink ),
	DEFINE_FUNCTION( LoadThink ),
END_DATADESC()

void CRevertSaved :: KeyValue( KeyValueData *pkvd )
{
	if (FStrEq(pkvd->szKeyName, "duration"))
	{
		SetDuration( atof(pkvd->szValue) );
		pkvd->fHandled = TRUE;
	}
	else if (FStrEq(pkvd->szKeyName, "holdtime"))
	{
		SetHoldTime( atof(pkvd->szValue) );
		pkvd->fHandled = TRUE;
	}
	else if (FStrEq(pkvd->szKeyName, "messagetime"))
	{
		SetMessageTime( atof(pkvd->szValue) );
		pkvd->fHandled = TRUE;
	}
	else if (FStrEq(pkvd->szKeyName, "loadtime"))
	{
		SetLoadTime( atof(pkvd->szValue) );
		pkvd->fHandled = TRUE;
	}
	else 
		CPointEntity::KeyValue( pkvd );
}

void CRevertSaved :: Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value )
{
	UTIL_ScreenFadeAll( pev->rendercolor, Duration(), HoldTime(), pev->renderamt, FFADE_OUT );
	pev->nextthink = gpGlobals->time + MessageTime();
	SetThink( &CRevertSaved::MessageThink );
}


void CRevertSaved :: MessageThink( void )
{
	UTIL_ShowMessageAll( STRING(pev->message) );
	float nextThink = LoadTime() - MessageTime();
	if ( nextThink > 0 ) 
	{
		pev->nextthink = gpGlobals->time + nextThink;
		SetThink( &CRevertSaved::LoadThink );
	}
	else
		LoadThink();
}


void CRevertSaved :: LoadThink( void )
{
	if ( !gpGlobals->deathmatch )
	{
		SERVER_COMMAND("reload\n");
	}
}


//=========================================================
// Multiplayer intermission spots.
//=========================================================
BEGIN_DATADESC( CInfoIntermission )
	DEFINE_FIELD( m_vecViewAngles, FIELD_VECTOR ),
END_DATADESC()

void CInfoIntermission::Spawn( void )
{
	pev->solid = SOLID_NOT;
	pev->effects = EF_NODRAW;
	pev->v_angle = g_vecZero;
	m_vecViewAngles = pev->angles;	// P15be.1: what the map maker set, until the aim at the target is found

	pev->nextthink = gpGlobals->time + 2;// let targets spawn!
}

void CInfoIntermission::Think ( void )
{
	CBaseEntity *pTarget;

	// find my target
	pTarget = UTIL_FindEntityByTargetname( NULL, STRING(pev->target) );

	if ( !FNullEnt(pTarget) )
	{
		pev->v_angle = UTIL_VecToAngles( (pTarget->GetAbsOrigin() - GetAbsOrigin()).Normalize() );
		m_vecViewAngles = pev->v_angle;	// P15be.1: the client view looks at the target
	}
}

LINK_ENTITY_TO_CLASS( info_intermission, CInfoIntermission );

#define SF_HUDSPR_ACTIVE	BIT( 0 )

class CHudSprite : public CBaseEntity
{
	DECLARE_CLASS( CHudSprite, CBaseEntity );
public:
	void Spawn( void );
	void Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value );
	STATE GetState( void ) { return FBitSet( pev->spawnflags, SF_HUDSPR_ACTIVE ) ? STATE_ON : STATE_OFF; }
	void StartMessage( CBasePlayer *pPlayer );
};

LINK_ENTITY_TO_CLASS( hud_sprite, CHudSprite );

void CHudSprite::Spawn( void )
{
	if( g_pGameRules->IsMultiplayer( ))
	{
		REMOVE_ENTITY( edict() );	// only in single
		return;
	}

	if( FStringNull( pev->targetname ))
	{
		SetBits( pev->spawnflags, SF_HUDSPR_ACTIVE );
	}
}

void CHudSprite :: StartMessage( CBasePlayer *pPlayer )
{
	if( GetState() == STATE_OFF ) return; // inactive

	MESSAGE_BEGIN( MSG_ONE, gmsgStatusIcon, NULL, pPlayer->pev );
		WRITE_BYTE( GetState() );
		WRITE_STRING( STRING( pev->model ));
		WRITE_BYTE( pev->rendercolor.x );
		WRITE_BYTE( pev->rendercolor.y );
		WRITE_BYTE( pev->rendercolor.z );
	MESSAGE_END();
}

void CHudSprite :: Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value )
{
	if( !pActivator || !pActivator->IsPlayer( ))
	{
		pActivator = UTIL_PlayerByIndex( 1 );
	}

	if( ShouldToggle( useType ))
	{
		if( FBitSet( pev->spawnflags, SF_HUDSPR_ACTIVE ))
			ClearBits( pev->spawnflags, SF_HUDSPR_ACTIVE );
		else SetBits( pev->spawnflags, SF_HUDSPR_ACTIVE );
	}

	MESSAGE_BEGIN( MSG_ONE, gmsgStatusIcon, NULL, pActivator->pev );
		WRITE_BYTE( GetState() );
		WRITE_STRING( STRING( pev->model ));
		WRITE_BYTE( pev->rendercolor.x );
		WRITE_BYTE( pev->rendercolor.y );
		WRITE_BYTE( pev->rendercolor.z );
	MESSAGE_END();
}

//=========================================================
// TF_GiveNewItem - P12e: like GiveNamedItem, but reports whether the player took anything (the weapon, or reserve ammo for a
// held weapon) and removes the created weapon when the pick-up was refused, so the armoury can keep its count.
//=========================================================
bool CBasePlayer::TF_GiveNewItem( const char *classname, bool armouryMode, int grenadeCount )
{
	const bool had = HasNamedPlayerItem( classname ) ? true : false;
	const tf_weapon_registry::WeaponEntry *entry = tf_weapon_registry::FindByClassname( classname );
	const tf_ammo::AmmoType *ammo = NULL;
	if ( entry )
	{
		const char *pszAmmo = CBaseWeaponContext::ItemInfoArray[ entry->weaponId ].pszAmmo1;
		ammo = pszAmmo ? tf_ammo::ByName( pszAmmo ) : NULL;
	}
	const int iAmmoIndex = ammo ? GetAmmoIndex( ammo->name ) : -1;
	const int before = iAmmoIndex >= 0 ? AmmoInventory( iAmmoIndex ) : 0;

	CBaseEntity *pEnt = CreateEntityByName( classname );
	if ( !pEnt )
		return false;

	pEnt->SetAbsOrigin( GetAbsOrigin() );
	pEnt->pev->spawnflags |= SF_NORESPAWN;

	if ( DispatchSpawn( pEnt->edict() ) < 0 )
		return false;

	// P12p: a weapon taken NEW from an armoury starts in Full-Auto when it supports it, else Semi (set before the touch, so Deploy/HUD see it)
	if ( armouryMode )
	{
		CBasePlayerWeapon *pWeapon = dynamic_cast<CBasePlayerWeapon *>( pEnt );
		CBaseWeaponContext *ctx = pWeapon ? pWeapon->m_pWeaponContext.get() : NULL;
		if ( ctx )
		{
			const tf_trigger::TriggerMode armoury = tf_trigger::ArmouryMode( ctx->TriggerModeDef() );
			const tf_trigger::TriggerMode own = ctx->GetTriggerMode();
			ctx->SetTriggerMode( armoury );
			ALERT( at_aiconsole, "TFTRIGGER armoury-default w=%s mode=%s default=%s\n", ctx->WeaponLogName(), tf_trigger::ModeName( ctx->GetTriggerMode() ), tf_trigger::ModeName( own ));
		}
	}

	if ( grenadeCount > 0 )
	{
		// P15ac: a box of grenades: the new item brings the box's count (the pick-up rule caps it at the max carry)
		CBasePlayerWeapon *pGren = dynamic_cast<CBasePlayerWeapon *>( pEnt );
		if ( pGren && pGren->m_pWeaponContext )
			pGren->m_pWeaponContext->m_iDefaultAmmo = grenadeCount;
	}

	DispatchTouch( pEnt->edict(), ENT( pev ));

	const int after = iAmmoIndex >= 0 ? AmmoInventory( iAmmoIndex ) : 0;
	const bool taken = ( !had && HasNamedPlayerItem( classname )) || after > before;

	// a refused weapon would stay on the floor (an accepted one is owned by the player; a duplicate kills itself)
	if ( !taken && pEnt->pev && pEnt->pev->owner != edict() )
		UTIL_Remove( pEnt );

	return taken;
}
