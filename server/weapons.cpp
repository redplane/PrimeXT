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

===== weapons.cpp ========================================================

  functions governing the selection/use of weapons for players

*/

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "monsters.h"
#include "weapons.h"
#include "tf_attach_server.h"
#include "weapons/tf_weapon_attach_ids.h"
#include "nodes.h"
#include "soundent.h"
#include "decals.h"
#include "gamerules.h"
#include "gamerules/tf_mode.h"
#include "tf_vip_server.h"
#include "sv_materials.h"
#include "user_messages.h"
#include "weapons/tf_ammo.h"
#include "weapons/tf_grenade.h"
#include "weapons/tf_loadout.h"
#include "weapons/tf_carry.h"
#include "weapons/tf_weapon_assets.h"
#include "weapons/tf_net_models.h"
#include "weapons/tf_ground_weapon.h"
#include "weapons/tf_weapon_pose.h"
#include "server_weapon_layer_impl.h"
#include "weapons/tf_muzzle_flash.h"
#include "game.h"
#include "tf_dropped_items.h"
#include "tf_dropped_items_server.h"
#include "tf_shield_server.h"
#include "tf_gore.h"
#include "bot/tf_bot_grenade.h"	// P15bv.4: GrenadeCarryFor

extern int gEvilImpulse101;

#define NOT_USED 255

DLL_GLOBAL short	g_sModelIndexLaser;// holds the index for the laser beam
DLL_GLOBAL const char *g_pModelNameLaser = "sprites/laserbeam.spr";
DLL_GLOBAL short	g_sModelIndexLaserDot;// holds the index for the laser beam dot
DLL_GLOBAL short	g_sModelIndexFireball;// holds the index for the fireball
DLL_GLOBAL short	g_sModelIndexSmoke;// holds the index for the smoke cloud
DLL_GLOBAL short	g_sModelIndexWExplosion;// holds the index for the underwater explosion
DLL_GLOBAL short	g_sModelIndexBubbles;// holds the index for the bubbles model
DLL_GLOBAL short	g_sModelIndexBloodDrop;// holds the sprite index for the initial blood
DLL_GLOBAL short	g_sModelIndexBloodSpray;// holds the sprite index for splattered blood

MULTIDAMAGE gMultiDamage;

#define TRACER_FREQ		4			// Tracers fire every fourth bullet


//=========================================================
// MaxAmmoCarry - pass in a name and this function will tell
// you the maximum amount of that type of ammunition that a 
// player can carry.
//=========================================================
int MaxAmmoCarry( int iszName )
{
	// P11c: the carry limit belongs to the ammo type (tf_ammo), so weapons sharing a type agree on one maximum
	const tf_ammo::AmmoType *tfAmmo = tf_ammo::ByName( STRING( iszName ));
	if ( tfAmmo )
		return tfAmmo->maxCarry;

	for ( int i = 0;  i < MAX_WEAPONS; i++ )
	{
		if ( CBaseWeaponContext::ItemInfoArray[i].pszAmmo1 && !strcmp( STRING(iszName), CBaseWeaponContext::ItemInfoArray[i].pszAmmo1 ) )
			return CBaseWeaponContext::ItemInfoArray[i].iMaxAmmo1;
		if ( CBaseWeaponContext::ItemInfoArray[i].pszAmmo2 && !strcmp( STRING(iszName), CBaseWeaponContext::ItemInfoArray[i].pszAmmo2 ) )
			return CBaseWeaponContext::ItemInfoArray[i].iMaxAmmo2;
	}

	ALERT( at_console, "MaxAmmoCarry() doesn't recognize '%s'!\n", STRING( iszName ) );
	return -1;
}

	
/*
==============================================================================

MULTI-DAMAGE

Collects multiple small damages into a single damage

==============================================================================
*/

//
// ClearMultiDamage - resets the global multi damage accumulator
//
void ClearMultiDamage(void)
{
	gMultiDamage.pEntity = NULL;
	gMultiDamage.amount	= 0;
	gMultiDamage.type = 0;
}


//
// ApplyMultiDamage - inflicts contents of global multi damage register on gMultiDamage.pEntity
//
// GLOBALS USED:
//		gMultiDamage

void ApplyMultiDamage(entvars_t *pevInflictor, entvars_t *pevAttacker )
{
	Vector		vecSpot1;//where blood comes from
	Vector		vecDir;//direction blood should go
	TraceResult	tr;
	
	if ( !gMultiDamage.pEntity )
		return;

	gMultiDamage.pEntity->TakeDamage(pevInflictor, pevAttacker, gMultiDamage.amount, gMultiDamage.type );
}


// GLOBALS USED:
//		gMultiDamage

void AddMultiDamage( entvars_t *pevInflictor, CBaseEntity *pEntity, float flDamage, int bitsDamageType)
{
	if ( !pEntity )
		return;
	
	gMultiDamage.type |= bitsDamageType;

	if ( pEntity != gMultiDamage.pEntity )
	{
		ApplyMultiDamage(pevInflictor,pevInflictor); // UNDONE: wrong attacker!
		gMultiDamage.pEntity	= pEntity;
		gMultiDamage.amount		= 0;
	}

	gMultiDamage.amount += flDamage;
}

/*
================
SpawnBlood
================
*/
void SpawnBlood(Vector vecSpot, int bloodColor, float flDamage)
{
	UTIL_BloodDrips( vecSpot, g_vecAttackDir, bloodColor, (int)flDamage );
}


const char *DamageDecal( CBaseEntity *pEntity, int bitsDamageType )
{
	if (!pEntity) 
	{
		return "shot";
	}
	return pEntity->DamageDecal( bitsDamageType );
}

void DecalGunshot( TraceResult *pTrace, int iBulletType, const vec3_t &origin, const vec3_t &vecEnd)
{
	if (!UTIL_IsValidEntity(pTrace->pHit))
		return;

	CBaseEntity *pTarget = CBaseEntity::Instance(pTrace->pHit);
	matdef_t *pMaterial = nullptr;
	bool characterEntity = pTarget->pev->flags & (FL_MONSTER | FL_CLIENT); // is player/NPC
	bool studiomodelEntity = pTarget->pev->solid == SOLID_CUSTOM;

	if (UTIL_GetModelType(pTarget->pev->modelindex) == mod_brush)
	{
		msurface_t *surf = TRACE_SURFACE(pTrace->pHit, origin, vecEnd);
		pMaterial = COM_MatDefFromSurface(surf, pTrace->vecEndPos);
		if (pMaterial) {
			UTIL_TraceCustomDecal(pTrace, pMaterial->impact_decal, RANDOM_FLOAT(0.0f, 360.0f));
		}
	}
	else if (characterEntity)
	{
		// P15bp.1 (human 2026-12-16): no wound decal and no mark of any kind on a hit body
		tf_gore::NoteRefused( tf_gore::Kind::BodyDecal );
		return;
	}
	else if (studiomodelEntity)
	{
		if (pTrace->materialHash)
		{
			matdesc_t *mat = COM_FindMaterial(pTrace->materialHash);
			pMaterial = mat ? mat->effects : nullptr;
			if (pMaterial) {
				UTIL_StudioDecalTrace(pTrace, pMaterial->impact_decal);
			}
		}
	}
}

//
// EjectBrass - tosses a brass shell from passed origin at passed velocity
//
void EjectBrass ( const Vector &vecOrigin, const Vector &vecVelocity, float rotation, int model, int soundtype )
{
	// FIX: when the player shoots, their gun isn't in the same position as it is on the model other players see.

	MESSAGE_BEGIN( MSG_PVS, SVC_TEMPENTITY, vecOrigin );
		WRITE_BYTE( TE_MODEL);
		WRITE_COORD( vecOrigin.x);
		WRITE_COORD( vecOrigin.y);
		WRITE_COORD( vecOrigin.z);
		WRITE_COORD( vecVelocity.x);
		WRITE_COORD( vecVelocity.y);
		WRITE_COORD( vecVelocity.z);
		WRITE_ANGLE( rotation );
		WRITE_SHORT( model );
		WRITE_BYTE ( soundtype);
		WRITE_BYTE ( 25 );// 2.5 seconds
	MESSAGE_END();
}

int giAmmoIndex = 0;

// P11c: ammo types have fixed IDs from tf_ammo (never the dynamic Half-Life order). This fills AmmoInfoArray.
void RegisterTFAmmoTypes( void )
{
	for ( int i = 0; i < tf_ammo::Count(); i++ )
	{
		const tf_ammo::AmmoType &type = tf_ammo::At( i );
		ASSERT( type.id >= 0 && type.id < MAX_AMMO_SLOTS );
		CBaseWeaponContext::AmmoInfoArray[type.id].pszName = type.name;
		CBaseWeaponContext::AmmoInfoArray[type.id].iId = type.id;
	}

	// developer 2: the registry, for the log
	for ( int i = 0; i < MAX_AMMO_SLOTS; i++ )
		if ( CBaseWeaponContext::AmmoInfoArray[i].pszName )
			ALERT( at_aiconsole, "TF ammo registry: %s at index %d\n", CBaseWeaponContext::AmmoInfoArray[i].pszName, i );
}

// A weapon's ammo must be in tf_ammo (and so registered by RegisterTFAmmoTypes). This only checks: it never assigns an ID.
void AddAmmoNameToAmmoRegistry( const char *szAmmoname )
{
	for ( int i = 0; i < MAX_AMMO_SLOTS; i++ )
	{
		if ( !CBaseWeaponContext::AmmoInfoArray[i].pszName )
			continue;

		if ( stricmp( CBaseWeaponContext::AmmoInfoArray[i].pszName, szAmmoname ) == 0 )
			return; // known
	}

	ALERT( at_error, "weapon uses unknown ammo %s\n", szAmmoname );
}

// Precaches the weapon and queues the weapon info for sending to clients
void UTIL_PrecacheOtherWeapon( const char *szClassname )
{
	CBaseEntity *pEntity = CreateEntityByName( szClassname );

	if( !pEntity )
	{
		ALERT ( at_console, "NULL Ent in UTIL_PrecacheOtherWeapon\n" );
		return;
	}
	
	ItemInfo II;
	pEntity->Precache( );
	memset( &II, 0, sizeof II );

	if ( ((CBasePlayerItem*)pEntity)->GetItemInfo( &II ) )
	{
		CBaseWeaponContext::ItemInfoArray[II.iId] = II;

		if ( II.pszAmmo1 && *II.pszAmmo1 )
		{
			AddAmmoNameToAmmoRegistry( II.pszAmmo1 );
		}

		if ( II.pszAmmo2 && *II.pszAmmo2 )
		{
			AddAmmoNameToAmmoRegistry( II.pszAmmo2 );
		}

		memset( &II, 0, sizeof II );
	}

	REMOVE_ENTITY(pEntity->edict());
}

// P13m: the server precache index of each back weapon's p_ model, asked once per weapon and map (pfnModelIndex scans the list and logs every miss)
tf_back_weapon::ModelIndexCache g_tfBackModelIndex;

// called by worldspawn
void W_Precache(void)
{
	g_tfBackModelIndex.Reset();
	tf_shield_server::Reset();	// P15az.6: the shield boxes read the p_ model again
	tf_attach_server::PrecacheModels();	// P15db.4: the ACOG models (view and player) every client draws on an ACOG gun
#ifdef TF_DEV_TESTS
	{
		// P13n smoke: placeholder models first, so every weapon model below lands at a high index (scripts\dev-model-pad.bat stages the files; a missing one is optional)
		const int pad = tf_net_models::ClampPad( tf_dev_model_pad.value );
		char name[64], optional[80];
		int first = 0, last = 0;
		for( int i = 0; i < pad; i++ )
		{
			if( !tf_net_models::PadModelName( i, name, sizeof( name )))
				break;
			snprintf( optional, sizeof( optional ), "!%s", name );
			const int idx = PRECACHE_MODEL( optional );
			if( !first ) first = idx;
			last = idx;
		}
		if( pad > 0 )
			ALERT( at_console, "TFPAD padded %d models: indices %d..%d\n", pad, first, last );
	}
#endif
	memset( CBaseWeaponContext::ItemInfoArray, 0, sizeof(CBaseWeaponContext::ItemInfoArray) );
	memset( CBaseWeaponContext::AmmoInfoArray, 0, sizeof(CBaseWeaponContext::AmmoInfoArray) );
	giAmmoIndex = 0;
	RegisterTFAmmoTypes();

	// custom items...

	// common world objects
	UTIL_PrecacheOther( "item_antidote" );
	UTIL_PrecacheOther( "item_security" );
	UTIL_PrecacheOther( "item_longjump" );

	// Tactical Force (P12o): the sound every weapon plays when its firing mode changes (switch_fire_mode); a missing dev asset only logs
	PRECACHE_SOUND( (char *)TF_SHARED_WEAPON_SOUND( "select-fire-mode" ));

	// Tactical Force (P11c): the HK USP and its ammo box
	UTIL_PrecacheOtherWeapon( "weapon_hkusp" );
	UTIL_PrecacheOther( "ammo_45acp" );
	// Tactical Force (P11i): the Colt Python and its ammo box
	UTIL_PrecacheOtherWeapon( "weapon_coltpython" );
	UTIL_PrecacheOther( "ammo_357mag" );
	// Tactical Force (P11o): the AWP and its ammo box
	UTIL_PrecacheOtherWeapon( "weapon_awp" );
	UTIL_PrecacheOther( "ammo_338mag" );
	// Tactical Force (P12d): the M3 and its 12-gauge ammo box
	UTIL_PrecacheOtherWeapon( "weapon_m3" );
	UTIL_PrecacheOther( "ammo_12gauge" );
	// Tactical Force (P12o-B): the FAMAS G2 and its 5.56 NATO ammo box
	UTIL_PrecacheOtherWeapon( "weapon_famasg2" );
	UTIL_PrecacheOther( "ammo_556nato" );
	// Tactical Force (P12r): the AUG A3 (shares the 5.56 NATO ammo)
	UTIL_PrecacheOtherWeapon( "weapon_aug" );
	// Tactical Force (P12s): the AR-10 (shares the 5.56 NATO ammo)
	UTIL_PrecacheOtherWeapon( "weapon_ar10" );
	// Tactical Force (P13b): the HK MP7 and its 4.6x30mm ammo box
	UTIL_PrecacheOtherWeapon( "weapon_mp7" );
	// Tactical Force (P15au.2): the MP5 (CS MP5 Navy, class weapon_mp5navy); it shares the 9mm ammo of the Glock 18
	UTIL_PrecacheOtherWeapon( "weapon_mp5navy" );
	// Tactical Force (P15aw): the TMP (CS TMP, class weapon_tmp); it shares the 9mm ammo too
	UTIL_PrecacheOtherWeapon( "weapon_tmp" );
	// Tactical Force (P15bf.1): the UMP-45 (CS UMP45, class weapon_ump45); it shares the .45 ACP ammo with the HK USP and the MAC-10
	UTIL_PrecacheOtherWeapon( "weapon_ump45" );
	UTIL_PrecacheOther( "ammo_46x30" );
	// Tactical Force (P13c): the FN P90 and its 5.7x28mm ammo box
	UTIL_PrecacheOtherWeapon( "weapon_p90" );
	UTIL_PrecacheOther( "ammo_57mm" );
	// Tactical Force (P13d): the Dragunov and its 7.62 NATO ammo box
	UTIL_PrecacheOtherWeapon( "weapon_dragunov" );
	UTIL_PrecacheOther( "ammo_762nato" );
	// Tactical Force (P14l): the XM1014 (shares the 12-gauge ammo)
	UTIL_PrecacheOtherWeapon( "weapon_xm1014" );
	// Tactical Force (P15ca.9): the Serbu Super-Shorty (Secondary shotgun; shares the 12-gauge ammo)
	UTIL_PrecacheOtherWeapon( "weapon_serbu" );
	// Tactical Force (P15ca.13): the SIG P228 (class weapon_p228); it has its own .357 SIG ammo and box
	UTIL_PrecacheOtherWeapon( "weapon_p228" );
	// Tactical Force (P14m): the Glock 18 and its 9mm ammo box
	UTIL_PrecacheOtherWeapon( "weapon_glock18" );
	UTIL_PrecacheOther( "ammo_9mm" );
	// Tactical Force (P15ay.1): the Desert Eagle and its .50 AE ammo box
	UTIL_PrecacheOtherWeapon( "weapon_deagle" );
	// Tactical Force (P15bl.1): the Five-seveN (CS Five-SeveN, class weapon_fiveseven); it shares the 5.7x28 mm ammo with the P90
	UTIL_PrecacheOtherWeapon( "weapon_fiveseven" );
	// Tactical Force (P15ca.8): the Beretta M9 (class weapon_elite, kept from CS); it shares the 9 mm ammo with the Glock 18, MP5 and TMP
	UTIL_PrecacheOtherWeapon( "weapon_elite" );
	UTIL_PrecacheOther( "ammo_50ae" );
	UTIL_PrecacheOther( "ammo_357sig" );
	// Tactical Force (P15ay.2): the Galil (CS Galil, class weapon_galil); it shares the 5.56 NATO ammo
	UTIL_PrecacheOtherWeapon( "weapon_galil" );
	// Tactical Force (P14v): the AK-47 and its 7.62x39mm ammo box
	UTIL_PrecacheOtherWeapon( "weapon_ak47" );
	UTIL_PrecacheOther( "ammo_762x39" );
	// Tactical Force (P14w): the MAC-10 (its .45 ACP ammo box is the USP's)
	UTIL_PrecacheOtherWeapon( "weapon_mac10" );
	// Tactical Force (P15q): the SG 552 (shares the 5.56 NATO ammo of the FAMAS and the AUG)
	UTIL_PrecacheOtherWeapon( "weapon_sg552" );
	// Tactical Force (P15ao): the M4A1 (shares the 5.56 NATO ammo of the FAMAS, the AUG and the SG 552)
	UTIL_PrecacheOtherWeapon( "weapon_m4a1" );
	// Tactical Force (P15ap): the Scout (shares the 7.62 NATO ammo of the Dragunov)
	UTIL_PrecacheOtherWeapon( "weapon_scout" );
	// Tactical Force (P15d): the C4 (no ammo)
	UTIL_PrecacheOtherWeapon( "weapon_c4" );
	// Tactical Force (P15ac): the M61 grenade (the count is its own ammo type, no ammo entity)
	UTIL_PrecacheOtherWeapon( "weapon_m61" );
	UTIL_PrecacheOtherWeapon( "weapon_flashbang" );	// P15ag: the flashbang grenade (grenade slot 2)
	// Tactical Force (P15as): the knife (the Melee slot, no ammo)
	UTIL_PrecacheOtherWeapon( "weapon_knife" );
	// Tactical Force (P15az.5): the ballistic shield (the Primary slot, no ammo)
	UTIL_PrecacheOtherWeapon( "weapon_ballisticshield" );
#ifdef TF_DEV_TESTS
	UTIL_PrecacheOtherWeapon( "weapon_devmelee" );	// P15as: the droppable dev melee weapon
	UTIL_PrecacheOtherWeapon( "weapon_devgrenade1" );
	UTIL_PrecacheOtherWeapon( "weapon_devgrenade2" );
	UTIL_PrecacheOtherWeapon( "weapon_devgrenade3" );
	UTIL_PrecacheOtherWeapon( "weapon_meter" );	// P15ae: the dev measuring tool
	UTIL_PrecacheOtherWeapon( "weapon_tf_devprimary" );	// P11d: dev-only dummy primary (never in a release build)
#endif

	// P11d: dropped weapons exist in single-player too, so the weaponbox is always precached
	UTIL_PrecacheOther( "weaponbox" );// container for dropped weapons

	g_sModelIndexFireball = PRECACHE_MODEL ("sprites/zerogxplode.spr");// fireball
	g_sModelIndexWExplosion = PRECACHE_MODEL ("sprites/WXplo1.spr");// underwater fireball
	g_sModelIndexSmoke = PRECACHE_MODEL ("sprites/steam1.spr");// smoke
	g_sModelIndexBubbles = PRECACHE_MODEL ("sprites/bubble.spr");//bubbles
	// P15bp.1: no blood sprites are precached; g_sModelIndexBloodSpray / g_sModelIndexBloodDrop stay 0 and are never sent

	g_sModelIndexLaser = PRECACHE_MODEL( (char *)g_pModelNameLaser );
	g_sModelIndexLaserDot = PRECACHE_MODEL("sprites/laserdot.spr");

	// used by explosions
	PRECACHE_MODEL("models/grenade.mdl");
	PRECACHE_MODEL("sprites/explode1.spr");
	for( int i = 0; i < tf_muzzle_flash::kSpriteCount; i++ )
		PRECACHE_MODEL( tf_muzzle_flash::kSprites[i] );	// P13t: the Counter-Strike muzzle flash sprites (imported dev assets)

	PRECACHE_SOUND("weapons/debris1.wav");// explosion aftermaths
	PRECACHE_SOUND("weapons/debris2.wav");// explosion aftermaths
	PRECACHE_SOUND("weapons/debris3.wav");// explosion aftermaths

	PRECACHE_SOUND("weapons/grenade_hit1.wav");//grenade
	PRECACHE_SOUND("weapons/grenade_hit2.wav");//grenade
	PRECACHE_SOUND("weapons/grenade_hit3.wav");//grenade

	PRECACHE_SOUND("weapons/bullet_hit1.wav");	// hit by bullet
	PRECACHE_SOUND("weapons/bullet_hit2.wav");	// hit by bullet

	PRECACHE_SOUND("items/weapondrop1.wav");// weapon falls to the ground

}

BEGIN_DATADESC( CBasePlayerItem )
	DEFINE_FIELD( m_pPlayer, FIELD_CLASSPTR ),
	DEFINE_FIELD( m_pNext, FIELD_CLASSPTR ),
	DEFINE_FIELD( m_iszWorldModel, FIELD_STRING ),
	DEFINE_FUNCTION( DestroyItem ),
	DEFINE_FUNCTION( DefaultTouch ),
	DEFINE_FUNCTION( FallThink ),
	DEFINE_FUNCTION( Materialize ),
	DEFINE_FUNCTION( AttemptToMaterialize ),
END_DATADESC()

#define DEFINE_BASEPLAYERWEAPON_FIELD( x, ft ) \
	DEFINE_CUSTOM_FIELD( x, ft, [](CBaseEntity *pEntity, void *pData, size_t dataSize) { \
		CBasePlayerWeapon *p = reinterpret_cast<CBasePlayerWeapon*>(pEntity); \
		std::memcpy(pData, &p->m_pWeaponContext->x, dataSize); \
	}, \
	[](CBaseEntity *pEntity, const void *pData, size_t dataSize) { \
		CBasePlayerWeapon *p = reinterpret_cast<CBasePlayerWeapon*>(pEntity); \
		std::memcpy(&p->m_pWeaponContext->x, pData, dataSize); \
	})
	
BEGIN_DATADESC( CBasePlayerWeapon )
	DEFINE_BASEPLAYERWEAPON_FIELD( m_flNextPrimaryAttack, FIELD_TIME ),
	DEFINE_BASEPLAYERWEAPON_FIELD( m_flNextSecondaryAttack, FIELD_TIME ),
	DEFINE_BASEPLAYERWEAPON_FIELD( m_flTimeWeaponIdle, FIELD_TIME ),
	DEFINE_BASEPLAYERWEAPON_FIELD( m_iPrimaryAmmoType, FIELD_INTEGER ),
	DEFINE_BASEPLAYERWEAPON_FIELD( m_iSecondaryAmmoType, FIELD_INTEGER ),
	DEFINE_BASEPLAYERWEAPON_FIELD( m_iClip, FIELD_INTEGER ),
	DEFINE_BASEPLAYERWEAPON_FIELD( m_iDefaultAmmo, FIELD_INTEGER ),
	DEFINE_BASEPLAYERWEAPON_FIELD( m_iId, FIELD_INTEGER ),
	DEFINE_BASEPLAYERWEAPON_FIELD( m_fDrawnBefore, FIELD_INTEGER ),	// P15p: an old save has no such field: 0 = the first draw is the initial one
	DEFINE_BASEPLAYERWEAPON_FIELD( m_fInSpecialReload, FIELD_INTEGER ),
	// P15x: the picked rate of fire (RPM), sanitised to the weapon's range on load. An old save has no such field: 0 = TF_EnsureRateOfFire( "late" ) picks on the first frame.
	DEFINE_CUSTOM_FIELD( m_iRateOfFire, FIELD_INTEGER, [](CBaseEntity *pEntity, void *pData, size_t dataSize) {
		CBasePlayerWeapon *p = reinterpret_cast<CBasePlayerWeapon*>(pEntity);
		const CBasePlayerGun *gun = p->m_pWeaponContext->AsGun();	// P15az.4: a non-gun saves the neutral value
		const int v = gun ? gun->m_iRateOfFire : tf_rate_of_fire::kUndefined;
		std::memcpy(pData, &v, dataSize);
	},
	[](CBaseEntity *pEntity, const void *pData, size_t dataSize) {
		CBasePlayerWeapon *p = reinterpret_cast<CBasePlayerWeapon*>(pEntity);
		int v = 0;
		std::memcpy(&v, pData, dataSize);
		if( CBasePlayerGun *gun = p->m_pWeaponContext->AsGun())
			gun->ApplyRateOfFireState(v);
	}),
	// P15db.1: the Scope item mounted on the gun instance (the ACOG). An old save has no such field: 0 = none. An unknown code is restored as none and logged.
	DEFINE_CUSTOM_FIELD( m_tfAttachScope, FIELD_INTEGER, [](CBaseEntity *pEntity, void *pData, size_t dataSize) {
		CBasePlayerWeapon *p = reinterpret_cast<CBasePlayerWeapon*>(pEntity);
		const CBasePlayerGun *gun = p->m_pWeaponContext->AsGun();
		const int v = gun ? (int)gun->ScopeItem() : 0;
		std::memcpy(pData, &v, dataSize);
	},
	[](CBaseEntity *pEntity, const void *pData, size_t dataSize) {
		CBasePlayerWeapon *p = reinterpret_cast<CBasePlayerWeapon*>(pEntity);
		int v = 0;
		std::memcpy(&v, pData, dataSize);
		CBasePlayerGun *gun = p->m_pWeaponContext->AsGun();
		if( !gun || v == 0 )
			return;
		const tf_weapon_attach::ItemId id = (tf_weapon_attach::ItemId)v;
		if( v < 0 || v > tf_weapon_attach::kMaxItemCode || !tf_weapon_attach::FindItem( id ) || !tf_weapon_attach::SupportsById( p->m_pWeaponContext->m_iId, id ))
		{
			ALERT( at_console, "TFATTACH restore-bad weapon=%s code=%d\n", p->m_pWeaponContext->WeaponLogName(), v );
			return;
		}
		gun->m_attach.item[(int)tf_weapon_attach::SlotKind::Scope] = id;
		ALERT( at_aiconsole, "TFATTACH restore weapon=%s item=%s\n", p->m_pWeaponContext->WeaponLogName(), tf_weapon_attach::ItemName( id ));
	}),
	// P15ac: the throw state of a grenade (its state and the queued-switch bit, through the net extra); the pin stays out across a save. Other weapons save 0 and ignore it. The phase time is not saved (a restored phase ends at once).
	DEFINE_CUSTOM_FIELD( m_iTfGrenadeState, FIELD_INTEGER, [](CBaseEntity *pEntity, void *pData, size_t dataSize) {
		CBasePlayerWeapon *p = reinterpret_cast<CBasePlayerWeapon*>(pEntity);
		WeaponNetExtra ex;
		if( p->m_pWeaponContext->UsesGrenadeAnims())
			p->m_pWeaponContext->WriteNetExtra( ex );
		std::memcpy(pData, &ex.iuser3, dataSize);
	},
	[](CBaseEntity *pEntity, const void *pData, size_t dataSize) {
		CBasePlayerWeapon *p = reinterpret_cast<CBasePlayerWeapon*>(pEntity);
		WeaponNetExtra ex;
		std::memcpy(&ex.iuser3, pData, dataSize);
		if( p->m_pWeaponContext->UsesGrenadeAnims())
		{
			p->m_pWeaponContext->ReadNetExtra( ex );
			ALERT( at_aiconsole, "TFGREN restore w=%s state=%d\n", p->m_pWeaponContext->WeaponLogName(), ex.iuser3 );
		}
	}),
	// P12i A15: the current firing mode (private in the context, so through its accessors). An old save has no such field: the constructor's default stays.
	// The queued reload and the shoot-animation timer are not saved: a load starts with nothing queued.
	DEFINE_CUSTOM_FIELD( m_iTriggerMode, FIELD_INTEGER, [](CBaseEntity *pEntity, void *pData, size_t dataSize) {
		CBasePlayerWeapon *p = reinterpret_cast<CBasePlayerWeapon*>(pEntity);
		const int v = (int)p->m_pWeaponContext->GetTriggerMode();
		std::memcpy(pData, &v, dataSize);
	},
	[](CBaseEntity *pEntity, const void *pData, size_t dataSize) {
		CBasePlayerWeapon *p = reinterpret_cast<CBasePlayerWeapon*>(pEntity);
		int v = 0;
		std::memcpy(&v, pData, dataSize);
		p->m_pWeaponContext->ApplyTriggerModeState(v, true);
	}),
END_DATADESC()

void CBasePlayerItem :: SetObjectCollisionBox( void )
{
	pev->absmin = GetAbsOrigin() + Vector(-24, -24, 0);
	pev->absmax = GetAbsOrigin() + Vector(24, 24, 16); 
}


//=========================================================
// Sets up movetype, size, solidtype for a new weapon. 
//=========================================================
void CBasePlayerItem :: FallInit( void )
{
	// P11d: remember the world model (a weapon calls SET_MODEL in Spawn before FallInit). It is cleared while carried.
	if ( FStringNull( m_iszWorldModel ) && !FStringNull( pev->model ))
		m_iszWorldModel = pev->model;

	TF_SetGroundTag( true );	// P13p
	TF_SetGroundPose();	// P15p B: idle / idle_empty of the p_ model

	pev->movetype = MOVETYPE_TOSS;
	pev->solid = SOLID_BBOX;

	UTIL_SetSize(pev, g_vecZero, g_vecZero );//pointsize until it lands on the ground.
	
	SetTouch( &CBasePlayerItem::DefaultTouch );
	SetThink( &CBasePlayerItem::FallThink );

	pev->nextthink = gpGlobals->time + 0.1;
}

//=========================================================
// FallThink - Items that have just spawned run this think
// to catch them when they hit the ground. Once we're sure
// that the object is grounded, we change its solid type
// to trigger and set it in a large box that helps the
// player get it.
//=========================================================
void CBasePlayerItem::FallThink ( void )
{
	pev->nextthink = gpGlobals->time + 0.1;

	if ( pev->flags & FL_ONGROUND )
	{
		// clatter if we have an owner (i.e., dropped by someone)
		// don't clatter if the gun is waiting to respawn (if it's waiting, it is invisible!)
		if ( !FNullEnt( pev->owner ) )
		{
			int pitch = 95 + RANDOM_LONG(0,29);
			EMIT_SOUND_DYN(ENT(pev), CHAN_VOICE, "items/weapondrop1.wav", 1, ATTN_NORM, 0, pitch);	
		}

		Vector angles = GetLocalAngles();

		// lie flat
		angles.x = 0;
		angles.z = 0;

		SetLocalAngles( angles );

		Materialize(); 
	}
}

//=========================================================
// Materialize - make a CBasePlayerItem visible and tangible
//=========================================================
void CBasePlayerItem::Materialize( void )
{
	if ( pev->effects & EF_NODRAW )
	{
		// changing from invisible state to visible.
		EMIT_SOUND_DYN( ENT(pev), CHAN_WEAPON, "items/suitchargeok1.wav", 1, ATTN_NORM, 0, 150 );
		pev->effects &= ~EF_NODRAW;
		pev->effects |= EF_MUZZLEFLASH;
	}

	pev->solid = SOLID_TRIGGER;

	RelinkEntity( TRUE ); // link into world.
	SetTouch( &CBasePlayerItem::DefaultTouch);
	SetThink( NULL);

}

//=========================================================
// AttemptToMaterialize - the item is trying to rematerialize,
// should it do so now or wait longer?
//=========================================================
void CBasePlayerItem::AttemptToMaterialize( void )
{
	float time = g_pGameRules->FlWeaponTryRespawn( this );

	if ( time == 0 )
	{
		Materialize();
		return;
	}

	pev->nextthink = gpGlobals->time + time;
}

//=========================================================
// CheckRespawn - a player is taking this weapon, should 
// it respawn?
//=========================================================
void CBasePlayerItem :: CheckRespawn ( void )
{
	switch ( g_pGameRules->WeaponShouldRespawn( this ) )
	{
	case GR_WEAPON_RESPAWN_YES:
		Respawn();
		break;
	case GR_WEAPON_RESPAWN_NO:
		return;
		break;
	}
}

//=========================================================
// Respawn- this item is already in the world, but it is
// invisible and intangible. Make it visible and tangible.
//=========================================================
CBaseEntity* CBasePlayerItem::Respawn( void )
{
	// make a copy of this weapon that is invisible and inaccessible to players (no touch function). The weapon spawn/respawn code
	// will decide when to make the weapon visible and touchable.
	CBaseEntity *pNewWeapon = CBaseEntity::Create( (char *)STRING( pev->classname ), g_pGameRules->VecWeaponRespawnSpot( this ), GetAbsAngles(), pev->owner );

	if ( pNewWeapon )
	{
		pNewWeapon->pev->effects |= EF_NODRAW;// invisible for now
		pNewWeapon->SetTouch( NULL );// no touch
		pNewWeapon->SetThink( &CBasePlayerItem::AttemptToMaterialize );

		UTIL_DropToFloor( this );

		// not a typo! We want to know when the weapon the player just picked up should respawn! This new entity we created is the replacement,
		// but when it should respawn is based on conditions belonging to the weapon that was taken.
		pNewWeapon->pev->nextthink = g_pGameRules->FlWeaponRespawnTime( this );
	}
	else
	{
		ALERT ( at_console, "Respawn failed to create %s!\n", STRING( pev->classname ) );
	}

	return pNewWeapon;
}

void CBasePlayerItem::DefaultTouch( CBaseEntity *pOther )
{
	// if it's not a player, ignore
	if ( !pOther->IsPlayer() )
		return;

	CBasePlayer *pPlayer = (CBasePlayer *)pOther;

	// can I have this?
	if ( !g_pGameRules->CanHavePlayerItem( pPlayer, this ) )
	{
		if ( gEvilImpulse101 )
		{
			UTIL_Remove( this );
		}
		return;
	}

	if (pOther->AddPlayerItem( this ))
	{
		AttachToPlayer( pPlayer );
		EMIT_SOUND(ENT(pPlayer->pev), CHAN_ITEM, "items/gunpickup2.wav", 1, ATTN_NORM);
	}

	SUB_UseTargets( pOther, USE_TOGGLE, 0 ); // UNDONE: when should this happen?
}



void CBasePlayerItem::DestroyItem( void )
{
	if ( m_pPlayer )
	{
		// if attached to a player, remove. 
		m_pPlayer->RemovePlayerItem( this );
	}

	Kill( );
}

int CBasePlayerItem::AddToPlayer( CBasePlayer *pPlayer )
{
	m_pPlayer = pPlayer;

	return TRUE;
}

void CBasePlayerItem::Drop( void )
{
	SetTouch( NULL );
	SetThink( &CBaseEntity::SUB_Remove );
	pev->nextthink = gpGlobals->time + .1;
}

void CBasePlayerItem::Kill( void )
{
	SetTouch( NULL );
	SetThink( &CBaseEntity::SUB_Remove);
	pev->nextthink = gpGlobals->time + .1;
}

void CBasePlayerItem::Holster( void )
{ 
	m_pPlayer->pev->viewmodel = 0; 
	m_pPlayer->pev->weaponmodel = 0;
}

void CBasePlayerItem::TF_SetGroundTag( bool on )
{
	pev->iuser2 = on ? tf_ground_weapon::MakeTag( iWeaponID(), tf_attach_server::ScopeOf( this )) : 0;	// P15db.4 (V16): a gun on the floor keeps its ACOG
}

// P15p B: the p_ model pose of a weapon lying in the world: idle_empty when its real clip is empty, else idle; a model without idle_empty shows sequence 0
int CBasePlayerItem::TF_GroundPoseSequence( void )
{
	const char *model = GetWorldModel();
	return tf_weapon_pose::PoseSequence( TF_ServerStudioHeader( model ), TF_AnimEmpty());
}

void CBasePlayerItem::TF_SetGroundPose( void )
{
	pev->sequence = TF_GroundPoseSequence();
	pev->frame = 0;
	ALERT( at_aiconsole, "TFWPOSE ground item=%d weapon=%d empty=%d seq=%d\n", entindex(), iWeaponID(), TF_AnimEmpty() ? 1 : 0, pev->sequence );
}

void CBasePlayerItem::AttachToPlayer ( CBasePlayer *pPlayer )
{
	TF_SetGroundTag( false );	// P13p: a carried weapon is not drawn on the floor
	pev->movetype = MOVETYPE_FOLLOW;
	pev->solid = SOLID_NOT;
	pev->aiment = pPlayer->edict();
	pev->effects = EF_NODRAW; // ??
	pev->modelindex = 0;// server won't send down to clients if modelindex == 0
	pev->model = iStringNull;
	pev->owner = pPlayer->edict();
	pev->nextthink = gpGlobals->time + .1;

	SetParent( 0 );
	SetTouch( NULL );
	SetThink( NULL );
}

// CALLED THROUGH the newly-touched weapon's instance. The existing player weapon is pOriginal
int CBasePlayerWeapon::AddDuplicate( CBasePlayerItem *pOriginal )
{
	if ( m_pWeaponContext->m_iDefaultAmmo )
	{
		return ExtractAmmo( (CBasePlayerWeapon *)pOriginal );
	}
	else
	{
		// a dead player dropped this.
		return ExtractClipAmmo( (CBasePlayerWeapon *)pOriginal );
	}
}

CBasePlayerWeapon::CBasePlayerWeapon() :
	m_pWeaponContext(nullptr)
{
}

CBasePlayerWeapon::~CBasePlayerWeapon()
{
}

int CBasePlayerWeapon::AddToPlayer( CBasePlayer *pPlayer )
{
	int bResult = CBasePlayerItem::AddToPlayer( pPlayer );

	// P15p (human, 2026-12-04): m_fDrawnBefore belongs to the weapon instance. It starts 0 when the instance is created (loadout, give, armoury, map)
	// and is NOT cleared here: a weapon dropped after its first draw (it travels in the weaponbox, same entity) does not play draw_initial again,
	// whoever picks it up. A duplicate pick-up only takes ammo and destroys the dropped instance; the carried weapon keeps its own flag.
	TF_EnsureRateOfFire( "give" );	// P15x: every way a player gets a weapon ends here (a re-picked dropped instance keeps its RPM)
	tf_attach_server::LogPickup( pPlayer, this );	// P15db.1: a gun that carries an item keeps it through a drop and a pick-up (same entity)
	pPlayer->AddWeapon( m_pWeaponContext->m_iId );
	if ( CBasePlayerGun *gun = m_pWeaponContext->AsGun() )
		tf_accuracy::MarkRested( gun->m_accuracy );	// P12g A10: a newly obtained weapon is fully settled

	if ( !m_pWeaponContext->m_iPrimaryAmmoType )
	{
		m_pWeaponContext->m_iPrimaryAmmoType = pPlayer->GetAmmoIndex( pszAmmo1() );
		m_pWeaponContext->m_iSecondaryAmmoType = pPlayer->GetAmmoIndex( pszAmmo2() );
	}

	if (bResult)
		return AddWeapon( );

	return FALSE;
}

int CBasePlayerWeapon::UpdateClientData( CBasePlayer *pPlayer )
{
	BOOL bSend = FALSE;
	int state = 0;
	if ( pPlayer->m_pActiveItem == this )
	{
		if ( pPlayer->m_fOnTarget )
			state = WEAPON_IS_ONTARGET;
		else
			state = 1;
	}

	// Forcing send of all data!
	if ( !pPlayer->m_fWeapon )
	{
		bSend = TRUE;
	}
	
	// This is the current or last weapon, so the state will need to be updated
	if ( this == pPlayer->m_pActiveItem ||
		 this == pPlayer->m_pClientActiveItem )
	{
		if ( pPlayer->m_pActiveItem != pPlayer->m_pClientActiveItem )
		{
			bSend = TRUE;
		}
	}

	// If the ammo, state, or fov has changed, update the weapon
	if ( m_pWeaponContext->m_iClip != m_pWeaponContext->m_iClientClip || 
		 state != m_pWeaponContext->m_iClientWeaponState || 
		 pPlayer->m_iFOV != pPlayer->m_iClientFOV )
	{
		bSend = TRUE;
	}

	if ( bSend )
	{
		MESSAGE_BEGIN( MSG_ONE, gmsgCurWeapon, NULL, pPlayer->pev );
			WRITE_BYTE( state );
			WRITE_BYTE( m_pWeaponContext->m_iId );
			WRITE_BYTE( m_pWeaponContext->m_iClip );
		MESSAGE_END();

		m_pWeaponContext->m_iClientClip = m_pWeaponContext->m_iClip;
		m_pWeaponContext->m_iClientWeaponState = state;
		pPlayer->m_fWeapon = TRUE;
	}

	if ( m_pNext )
		m_pNext->UpdateClientData( pPlayer );

	return 1;
}

void CBasePlayerWeapon::ItemPostFrame()
{
	TF_EnsureRateOfFire( "late" );	// P15x: an old save, or any path that skipped AddToPlayer
	m_pWeaponContext->ItemPostFrame();
}

// P15x: the one place the RPM of an instance is chosen (the server only; the client reads it from weapon_data_t.iuser4). Once per instance: a
// dropped weapon that is picked up again (same entity) keeps it.
void CBasePlayerWeapon::TF_EnsureRateOfFire( const char *why )
{
	if ( !m_pWeaponContext )
		return;
	CBasePlayerGun *gun = m_pWeaponContext->AsGun();	// P15az.4: the rate of fire is a gun property; a non-gun has none
	if ( !gun )
		return;
	const tf_rate_of_fire::Range r = gun->RateOfFireRange();
	if ( !tf_rate_of_fire::IsDefined( r ))
		return;
	if ( !tf_rate_of_fire::NeedsPick( r, gun->m_iRateOfFire ))
	{
		if ( why && !strcmp( why, "give" ))
			ALERT( at_aiconsole, "TFROF keep w=%s rpm=%d why=%s ent=%d p=%d\n", m_pWeaponContext->WeaponLogName(), gun->m_iRateOfFire, why,
				entindex(), m_pPlayer ? m_pPlayer->entindex() : 0 );
		return;
	}
	int roll = RANDOM_LONG( r.minRpm, r.maxRpm );
	bool forced = false;
#ifdef TF_DEV_TESTS
	if ( tf_dev_rof_force.value != 0.0f )
	{
		roll = (int)tf_dev_rof_force.value;	// clamped into the weapon's range by Pick
		forced = true;
	}
#endif
	gun->PickRateOfFire( roll, why, forced );
}

BOOL CBasePlayerWeapon :: AddPrimaryAmmo( int iCount, char *szName, int iMaxClip, int iMaxCarry )
{
	int iIdAmmo;

	if (iMaxClip < 1)
	{
		m_pWeaponContext->m_iClip = -1;
		iIdAmmo = m_pPlayer->GiveAmmo( iCount, szName, iMaxCarry );
	}
	else if (m_pWeaponContext->m_iClip == 0)
	{
		int i;
		i = Q_min( m_pWeaponContext->m_iClip + iCount, iMaxClip ) - m_pWeaponContext->m_iClip;
		m_pWeaponContext->m_iClip += i;
		iIdAmmo = m_pPlayer->GiveAmmo( iCount - i, szName, iMaxCarry );
	}
	else
	{
		iIdAmmo = m_pPlayer->GiveAmmo( iCount, szName, iMaxCarry );
	}
	
	// m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType] = iMaxCarry; // hack for testing

	if (iIdAmmo > 0)
	{
		m_pWeaponContext->m_iPrimaryAmmoType = iIdAmmo;
		if (m_pPlayer->HasPlayerItem( this ) )
		{
			// play the "got ammo" sound only if we gave some ammo to a player that already had this gun.
			// if the player is just getting this gun for the first time, DefaultTouch will play the "picked up gun" sound for us.
			EMIT_SOUND(ENT(pev), CHAN_ITEM, "items/9mmclip1.wav", 1, ATTN_NORM);
		}
	}

	return iIdAmmo > 0 ? TRUE : FALSE;
}


BOOL CBasePlayerWeapon :: AddSecondaryAmmo( int iCount, char *szName, int iMax )
{
	int iIdAmmo;

	iIdAmmo = m_pPlayer->GiveAmmo( iCount, szName, iMax );

	//m_pPlayer->m_rgAmmo[m_iSecondaryAmmoType] = iMax; // hack for testing

	if (iIdAmmo > 0)
	{
		m_pWeaponContext->m_iSecondaryAmmoType = iIdAmmo;
		EMIT_SOUND(ENT(pev), CHAN_ITEM, "items/9mmclip1.wav", 1, ATTN_NORM);
	}
	return iIdAmmo > 0 ? TRUE : FALSE;
}

BEGIN_DATADESC( CBasePlayerAmmo )
	DEFINE_FUNCTION( DefaultTouch ),
	DEFINE_FUNCTION( Materialize ),
END_DATADESC()

void CBasePlayerAmmo::Spawn( void )
{
	pev->movetype = MOVETYPE_TOSS;
	pev->solid = SOLID_TRIGGER;
	UTIL_SetSize(pev, Vector(-16, -16, 0), Vector(16, 16, 16));

	SetTouch( &CBasePlayerAmmo::DefaultTouch );
}

CBaseEntity* CBasePlayerAmmo::Respawn( void )
{
	pev->effects |= EF_NODRAW;
	SetTouch( NULL );

	UTIL_SetOrigin( this, g_pGameRules->VecAmmoRespawnSpot( this ) );// move to wherever I'm supposed to repawn.

	SetThink( &CBasePlayerAmmo::Materialize );
	pev->nextthink = g_pGameRules->FlAmmoRespawnTime( this );

	return this;
}

void CBasePlayerAmmo::Materialize( void )
{
	if ( pev->effects & EF_NODRAW )
	{
		// changing from invisible state to visible.
		EMIT_SOUND_DYN( ENT(pev), CHAN_WEAPON, "items/suitchargeok1.wav", 1, ATTN_NORM, 0, 150 );
		pev->effects &= ~EF_NODRAW;
		pev->effects |= EF_MUZZLEFLASH;
	}

	SetTouch( &CBasePlayerAmmo::DefaultTouch );
}

void CBasePlayerAmmo :: DefaultTouch( CBaseEntity *pOther )
{
	if ( !pOther->IsPlayer() )
	{
		return;
	}

	if ( tf_vip_server::RefusesPickup( (CBasePlayer *)pOther, STRING( pev->classname ) ) )
		return;	// P15ba.3 (D5): the VIP takes no ammo

	if (AddAmmo( pOther ))
	{
		if ( g_pGameRules->AmmoShouldRespawn( this ) == GR_AMMO_RESPAWN_YES )
		{
			Respawn();
		}
		else
		{
			SetTouch( NULL );
			SetThink( &CBaseEntity::SUB_Remove);
			pev->nextthink = gpGlobals->time + .1;
		}
	}
	else if( gEvilImpulse101 )
	{
		// evil impulse 101 hack, kill always
		UTIL_Remove( this );
	}
}

//=========================================================
// called by the new item with the existing item as parameter
//
// if we call ExtractAmmo(), it's because the player is picking up this type of weapon for 
// the first time. If it is spawned by the world, m_iDefaultAmmo will have a default ammo amount in it.
// if  this is a weapon dropped by a dying player, has 0 m_iDefaultAmmo, which means only the ammo in 
// the weapon clip comes along. 
//=========================================================
int CBasePlayerWeapon::ExtractAmmo( CBasePlayerWeapon *pWeapon )
{
	int	iReturn = 0;

	// P15ac: a grenade brings the count it was given (m_iDefaultAmmo: 1 for a new one, a box's count for a pick-up); no magazine, no DefaultCarry
	if ( const tf_grenade::Def *gd = tf_grenade::DefFor( m_pWeaponContext->m_iId ))
	{
		if ( !pWeapon->m_pPlayer )
			return 0;
		const int n = m_pWeaponContext->m_iDefaultAmmo > 0 ? m_pWeaponContext->m_iDefaultAmmo : 0;
		const int idx = CBasePlayer::GetAmmoIndex( gd->ammoName );
		const int before = idx >= 0 ? pWeapon->m_pPlayer->AmmoInventory( idx ) : 0;
		if ( pWeapon == this )
		{
			pWeapon->AddPrimaryAmmo( n, (char *)gd->ammoName, -1, tf_bot::GrenadeCarryFor( FBitSet( pWeapon->m_pPlayer->pev->flags, FL_FAKECLIENT ) != 0, gd->maxCarry ));	// P15bv.4: a bot holds at most 2
			iReturn = TRUE;
		}
		else
		{
			pWeapon->m_pPlayer->GiveAmmo( n, (char *)gd->ammoName, tf_bot::GrenadeCarryFor( FBitSet( pWeapon->m_pPlayer->pev->flags, FL_FAKECLIENT ) != 0, gd->maxCarry ));
			iReturn = ( idx >= 0 && pWeapon->m_pPlayer->AmmoInventory( idx ) > before ) ? TRUE : FALSE;
			if ( iReturn )
				EMIT_SOUND( ENT( pWeapon->m_pPlayer->pev ), CHAN_ITEM, "items/9mmclip1.wav", 1, ATTN_NORM );
		}
		ALERT( at_aiconsole, "TFGREN %s w=%s offered=%d count=%d->%d max=%d\n", pWeapon == this ? "new" : "duplicate", STRING( pev->classname ), n, before,
			idx >= 0 ? pWeapon->m_pPlayer->AmmoInventory( idx ) : 0, gd->maxCarry );
		m_pWeaponContext->m_iDefaultAmmo = 0;
		return iReturn;
	}

	if ( pszAmmo1() != NULL && m_pWeaponContext->m_iDefaultAmmo > 0 && tf_ammo::ByName( pszAmmo1() ) != NULL && pWeapon->m_pPlayer )
	{
		// P12c: a NEW Tactical Force weapon (m_iDefaultAmmo > 0; a dropped one has 0) brings its DefaultCarry (P12m).
		CBasePlayer *pPlayer = pWeapon->m_pPlayer;
		const int iAmmoIdx = CBasePlayer::GetAmmoIndex( pszAmmo1() );
		const int iBefore = ( iAmmoIdx >= 0 ) ? pPlayer->AmmoInventory( iAmmoIdx ) : 0;
		const int iCarry = m_pWeaponContext->DefaultCarry();
		const int iMaxCarry = iMaxAmmo1();
		const int iMag = iMaxClip();
		const bool bFirst = ( pWeapon == this );
		int iAdd;

		if ( bFirst )
		{
			// the unchanged HL call: m_iDefaultAmmo (the magazine size) fills the empty clip
			pWeapon->AddPrimaryAmmo( m_pWeaponContext->m_iDefaultAmmo, (char *)pszAmmo1(), iMag, iMaxCarry );
			iAdd = tf_carry::ForNewWeapon( iMag, iCarry, ( iAmmoIdx >= 0 ) ? pPlayer->AmmoInventory( iAmmoIdx ) : 0, iMaxCarry ).reserveAdded;
			if ( iAdd > 0 )
				pPlayer->GiveAmmo( iAdd, (char *)pszAmmo1(), iMaxCarry );
			iReturn = TRUE;
		}
		else
		{
			// a duplicate: the held weapon's clip is not touched, only the capped reserve is added
			iAdd = tf_carry::ForDuplicate( iCarry, iBefore, iMaxCarry );
			if ( iAdd > 0 )
			{
				pPlayer->GiveAmmo( iAdd, (char *)pszAmmo1(), iMaxCarry );
				EMIT_SOUND( ENT( pPlayer->pev ), CHAN_ITEM, "items/9mmclip1.wav", 1, ATTN_NORM );
			}
			iReturn = iAdd > 0 ? TRUE : FALSE;
		}

		ALERT( at_aiconsole, "TFCARRY %s %s clip=%d reserve=%d->%d carry=%d cap=%d\n", bFirst ? "new" : "duplicate", STRING( pev->classname ),
			pWeapon->m_pWeaponContext->m_iClip, iBefore, ( iAmmoIdx >= 0 ) ? pPlayer->AmmoInventory( iAmmoIdx ) : 0, iCarry, iMaxCarry );
		m_pWeaponContext->m_iDefaultAmmo = 0;
	}
	else if ( pszAmmo1() != NULL )
	{
		// blindly call with m_iDefaultAmmo. It's either going to be a value or zero. If it is zero,
		// we only get the ammo in the weapon's clip, which is what we want. 
		iReturn = pWeapon->AddPrimaryAmmo( m_pWeaponContext->m_iDefaultAmmo, (char *)pszAmmo1(), iMaxClip(), iMaxAmmo1() );
		m_pWeaponContext->m_iDefaultAmmo = 0;
	}

	if ( pszAmmo2() != NULL )
	{
		iReturn = pWeapon->AddSecondaryAmmo( 0, (char *)pszAmmo2(), iMaxAmmo2() );
	}

	return iReturn;
}

//=========================================================
// called by the new item's class with the existing item as parameter
//=========================================================
int CBasePlayerWeapon::ExtractClipAmmo( CBasePlayerWeapon *pWeapon )
{
	int			iAmmo;

	if ( m_pWeaponContext->m_iClip == WEAPON_NOCLIP )
	{
		iAmmo = 0;// guns with no clips always come empty if they are second-hand
	}
	else
	{
		iAmmo = m_pWeaponContext->m_iClip;
	}
	
	return pWeapon->m_pPlayer->GiveAmmo( iAmmo, (char *)pszAmmo1(), iMaxAmmo1() ); // , &m_iPrimaryAmmoType
}
	
//=========================================================
// RetireWeapon - no more ammo for this gun, put it away.
//=========================================================
void CBasePlayerWeapon::RetireWeapon( void )
{
	// first, no viewmodel at all.
	m_pPlayer->pev->viewmodel = iStringNull;
	m_pPlayer->pev->weaponmodel = iStringNull;
	//m_pPlayer->pev->viewmodelindex = NULL;

	g_pGameRules->GetNextBestWeapon( m_pPlayer, this );
}

//*********************************************************
// weaponbox code:
//*********************************************************

LINK_ENTITY_TO_CLASS( weaponbox, CWeaponBox );

BEGIN_DATADESC( CWeaponBox )
	DEFINE_ARRAY( m_rgAmmo, FIELD_INTEGER, MAX_AMMO_SLOTS ),
	DEFINE_ARRAY( m_rgiszAmmo, FIELD_STRING, MAX_AMMO_SLOTS ),
	DEFINE_ARRAY( m_rgpPlayerItems, FIELD_CLASSPTR, MAX_ITEM_TYPES ),
	DEFINE_FIELD( m_cAmmoTypes, FIELD_INTEGER ),
	DEFINE_FIELD( m_flDropperNoTakeUntil, FIELD_TIME ),
	DEFINE_FUNCTION( Kill ),
	DEFINE_FUNCTION( TF_ExpireThink ),
	DEFINE_FIELD( m_flTFDropTime, FIELD_TIME ),
	DEFINE_FIELD( m_iTFDropSeq, FIELD_INTEGER ),
	DEFINE_FIELD( m_bTFDropped, FIELD_BOOLEAN ),
END_DATADESC()

//=========================================================
//
//=========================================================
void CWeaponBox::Precache( void )
{
	// P11l: the box has no model of its own; it shows the world model of the weapon it holds (that weapon precaches it)
}

//=========================================================
//=========================================================
void CWeaponBox :: KeyValue( KeyValueData *pkvd )
{
	// get support for spirit field too
	if( FStrEq( pkvd->szKeyName, "parent" ) || FStrEq( pkvd->szKeyName, "movewith" ))
	{
		m_iParent = ALLOC_STRING(pkvd->szValue);
		pkvd->fHandled = TRUE;
	}
	else if( FStrEq( pkvd->szKeyName, "reflection" ))
	{
		switch(Q_atoi(pkvd->szValue))
		{
		case 1: pev->effects |= EF_NOREFLECT; break;
		case 2: pev->effects |= EF_REFLECTONLY; break;
		}
	}
	else if ( m_cAmmoTypes < MAX_AMMO_SLOTS )
	{
		PackAmmo( ALLOC_STRING(pkvd->szKeyName), atoi(pkvd->szValue) );
		m_cAmmoTypes++;// count this new ammo type.

		pkvd->fHandled = TRUE;
	}
	else
	{
		ALERT ( at_console, "WeaponBox too full! only %d ammotypes allowed\n", MAX_AMMO_SLOTS );
	}
}

//=========================================================
// CWeaponBox - Spawn 
//=========================================================
void CWeaponBox::Spawn( void )
{
	Precache( );

	// P11l: a box placed by a map has no owner and can only hold ammo, so it would be a box without a weapon: not shown
	if ( tf_loadout::DecideBoxFate( 0, 1, FNullEnt( pev->owner ) ) == tf_loadout::BoxFate::RemoveMapBox )
	{
		ALERT( at_aiconsole, "TFDROP map weaponbox removed (ammo only)\n" );
		UTIL_Remove( this );
		return;
	}

	pev->movetype = MOVETYPE_TOSS;
	pev->solid = SOLID_TRIGGER;

	UTIL_SetSize( pev, g_vecZero, g_vecZero );

	// P11l: no SET_MODEL here; the caller packs a weapon and then calls SetModelOfContents()
}

//=========================================================
// CWeaponBox - Kill - the think function that removes the
// box from the world.
//=========================================================
void CWeaponBox::Kill( void )
{
	CBasePlayerItem *pWeapon;
	int i;
	ALERT( at_aiconsole, "TFDROP box expired or removed (contents: weapon %d)\n", HasAnyWeapon() ? 1 : 0 );

	// destroy the weapons
	for ( i = 0 ; i < MAX_ITEM_TYPES ; i++ )
	{
		pWeapon = m_rgpPlayerItems[ i ];

		while ( pWeapon )
		{
			pWeapon->SetThink( &CBaseEntity::SUB_Remove);
			pWeapon->pev->nextthink = gpGlobals->time + 0.1;
			pWeapon = pWeapon->m_pNext;
		}
	}

	// remove the box
	UTIL_Remove( this );
}

// P15bd.1: the stay time ran out
void CWeaponBox::TF_ExpireThink( void )
{
	tf_dropped_server::LogRemoval( this, tf_dropped_items::Reason::Expired );
	Kill();
}

int CWeaponBox::TF_PackedItemCount( void ) const
{
	int n = 0;
	for ( int i = 0 ; i < MAX_ITEM_TYPES ; i++ )
		for ( CBasePlayerItem *p = m_rgpPlayerItems[ i ]; p; p = p->m_pNext )
			n++;
	return n;
}

// P15bd.1: remove at once (the cap and the backstop count the freed edicts on the next frame). Only items still linked in the box go: an item a
// player took was unlinked in Touch and is never removed here.
void CWeaponBox::TF_RemoveNow( void )
{
	if ( pev->flags & FL_KILLME )
		return;
	for ( int i = 0 ; i < MAX_ITEM_TYPES ; i++ )
		for ( CBasePlayerItem *p = m_rgpPlayerItems[ i ]; p; p = p->m_pNext )
			UTIL_Remove( p );
	UTIL_Remove( this );
}

//=========================================================
// CWeaponBox - Touch: try to add my contents to the toucher
// if the toucher is a player.
//=========================================================
void CWeaponBox::Touch( CBaseEntity *pOther )
{
	if ( !(pev->flags & FL_ONGROUND ) )
	{
		return;
	}

	// P11d: a box that was already taken or is expiring cannot be taken again (two players in one frame)
	if ( pev->flags & FL_KILLME )
	{
		return;
	}

	if ( !pOther->IsPlayer() )
	{
		// only players may touch a weaponbox.
		return;
	}

	if ( !pOther->IsAlive() )
	{
		// no dead guys.
		return;
	}

	// P15ba.3 (D5): the VIP takes nothing from a box (weapons, ammo)
	if ( tf_vip_server::RefusesPickup( (CBasePlayer *)pOther, "weaponbox" ) )
		return;

	// P14z2: the player who dropped this box cannot take it back for tf_loadout::kDropRepickDelay (a box that lands in the dropper's hull would
	// be handed straight back). Everyone else can take it at once. The same in single-player and multiplayer.
	if ( !tf_loadout::MayTakeDroppedBox( pOther->edict() == pev->owner, gpGlobals->time, m_flDropperNoTakeUntil ))
	{
		if ( !m_bDropperRefusedLogged )
		{
			m_bDropperRefusedLogged = true;
			ALERT( at_aiconsole, "TFDROP box refused: the dropper %s cannot take it back for %.2f s more\n", STRING( pOther->pev->netname ), m_flDropperNoTakeUntil - gpGlobals->time );
		}
		return;
	}

	CBasePlayer *pPlayer = (CBasePlayer *)pOther;
	int i;
	int iWeaponsTaken = 0;
	int iAmmoTaken = 0;

	// P15ac (D9): a box that holds a grenade gives its count back by the grenade rule (the same type up to its max carry, another type in the slot
	// refuses); what does not fit stays in the box
	for ( i = 0 ; i < MAX_ITEM_TYPES ; i++ )
	{
		for ( CBasePlayerItem *pGren = m_rgpPlayerItems[ i ] ; pGren ; pGren = pGren->m_pNext )
		{
			const tf_grenade::Def *gd = tf_grenade::DefFor( pGren->iWeaponID() );
			if ( !gd )
				continue;
			int iBoxIdx = -1;
			for ( int a = 0 ; a < MAX_AMMO_SLOTS ; a++ )
				if ( !FStringNull( m_rgiszAmmo[ a ] ) && !stricmp( STRING( m_rgiszAmmo[ a ] ), gd->ammoName ))
					iBoxIdx = a;
			const int iOffered = iBoxIdx >= 0 ? m_rgAmmo[ iBoxIdx ] : 1;
			if ( !g_pGameRules->CanHavePlayerItem( pPlayer, pGren ) )
				return;	// refused (another type in the slot, or at the max): the box stays intact
			const int iAmmoIdx = CBasePlayer::GetAmmoIndex( gd->ammoName );
			const int iBefore = iAmmoIdx >= 0 ? pPlayer->AmmoInventory( iAmmoIdx ) : 0;
			if ( !pPlayer->TF_GiveNewItem( STRING( pGren->pev->classname ), false, iOffered ) )
				return;
			const int iTaken = iAmmoIdx >= 0 ? pPlayer->AmmoInventory( iAmmoIdx ) - iBefore : 0;
			ALERT( at_aiconsole, "TFGREN pickup box w=%s taken=%d of %d p=%d\n", STRING( pGren->pev->classname ), iTaken, iOffered, pPlayer->entindex() );
			EMIT_SOUND( pOther->edict(), CHAN_ITEM, "items/gunpickup2.wav", 1, ATTN_NORM );
			if ( iBoxIdx >= 0 )
				m_rgAmmo[ iBoxIdx ] -= iTaken;
			if ( iBoxIdx < 0 || m_rgAmmo[ iBoxIdx ] <= 0 )
			{
				SetTouch( NULL );
				Kill();	// the whole stack was taken
			}
			return;
		}
	}

	// P11d: the slot rule. If the box holds weapons and the player can take none of them, leave the whole box intact:
	// no weapon and no ammo is taken (CS behaviour, OQ-P8).
	if ( HasAnyWeapon() )
	{
		BOOL bAnyUsable = FALSE;

		for ( i = 0 ; i < MAX_ITEM_TYPES && !bAnyUsable ; i++ )
		{
			for ( CBasePlayerItem *pCheck = m_rgpPlayerItems[ i ] ; pCheck ; pCheck = pCheck->m_pNext )
			{
				if ( g_pGameRules->CanHavePlayerItem( pPlayer, pCheck ) )
				{
					bAnyUsable = TRUE;
					break;
				}
			}
		}

		if ( !bAnyUsable )
		{
			return;
		}

		// give the weapons the player can take. Each one is checked again after the previous was added, so two weapons
		// of one slot in a box can never both be taken. The rest stay in the box.
		for ( i = 0 ; i < MAX_ITEM_TYPES ; i++ )
		{
			CBasePlayerItem **ppLink = &m_rgpPlayerItems[ i ];

			while ( *ppLink )
			{
				CBasePlayerItem *pItem = *ppLink;

				if ( !g_pGameRules->CanHavePlayerItem( pPlayer, pItem ) )
				{
					ppLink = &pItem->m_pNext;	// stays in the box
					continue;
				}

				*ppLink = pItem->m_pNext;	// unlink this weapon from the box

				if ( pPlayer->AddPlayerItem( pItem ) )
				{
					pItem->AttachToPlayer( pPlayer );
					iWeaponsTaken++;
					ALERT( at_aiconsole, "TFDROP box taken: %s by %s\n", STRING( pItem->pev->classname ), STRING( pPlayer->pev->netname ));
					{	// P12p: the mode the new owner receives
						CBasePlayerWeapon *pTaken = dynamic_cast<CBasePlayerWeapon *>( pItem->GetWeaponPtr() );
						if ( pTaken && pTaken->m_pWeaponContext )
							ALERT( at_aiconsole, "TFTRIGGER pickup w=%s mode=%s player=%d source=box\n", pTaken->m_pWeaponContext->WeaponLogName(),
								tf_trigger::ModeName( pTaken->m_pWeaponContext->GetTriggerMode() ), pPlayer->entindex() );
					}
				}
			}
		}

		if ( !iWeaponsTaken )
		{
			return;
		}
	}

	// dole out ammo (with a weapon, or when the box holds only ammo). GiveAmmo returns the index even when nothing fits, so
	// the amount taken is measured by the player's count before and after; the rest stays in the box.
	for ( i = 0 ; i < MAX_AMMO_SLOTS ; i++ )
	{
		if ( !FStringNull( m_rgiszAmmo[ i ] ) )
		{
			const char *szAmmo = STRING( m_rgiszAmmo[ i ] );
			const int iIndex = pPlayer->GetAmmoIndex( szAmmo );
			const int iBefore = ( iIndex >= 0 ) ? pPlayer->AmmoInventory( iIndex ) : 0;

			pPlayer->GiveAmmo( m_rgAmmo[ i ], (char *)szAmmo, MaxAmmoCarry( m_rgiszAmmo[ i ] ) );

			const int iTaken = ( iIndex >= 0 ) ? ( pPlayer->AmmoInventory( iIndex ) - iBefore ) : 0;
			iAmmoTaken += iTaken;
			if ( iTaken > 0 )
				ALERT( at_aiconsole, "TFDROP box ammo: %s %d of %d taken\n", szAmmo, iTaken, m_rgAmmo[ i ] );

			m_rgAmmo[ i ] -= iTaken;
			if ( m_rgAmmo[ i ] <= 0 )
			{
				m_rgiszAmmo[ i ] = iStringNull;
				m_rgAmmo[ i ] = 0;
			}
		}
	}

	if ( iWeaponsTaken || iAmmoTaken > 0 )
		EMIT_SOUND( pOther->edict(), CHAN_ITEM, "items/gunpickup2.wav", 1, ATTN_NORM );

	// remove the box only when it is empty; otherwise it stays with what the player could not take
	if ( IsEmpty() )
	{
		SetTouch( NULL );
		UTIL_Remove( this );
	}
	else if ( HasAnyWeapon() )
	{
		SetModelOfContents();	// the first remaining weapon may have changed
	}
	else
	{
		// P11l: only ammo is left. A box without a weapon is never shown: the rest of the ammo is discarded
		ALERT( at_aiconsole, "TFDROP box without a weapon removed after a partial take (ammo discarded)\n" );
		SetTouch( NULL );
		UTIL_Remove( this );
	}
}

//=========================================================
// CWeaponBox - HasAnyWeapon
//=========================================================
bool CWeaponBox::TF_IsBomb( void ) const
{
	for ( int i = 0; i < MAX_ITEM_TYPES; i++ )
		for ( CBasePlayerItem *pItem = m_rgpPlayerItems[ i ]; pItem; pItem = pItem->m_pNext )
			if ( pItem->TF_IsBomb() )
				return true;
	return false;
}

BOOL CWeaponBox::HasAnyWeapon( void )
{
	for ( int i = 0 ; i < MAX_ITEM_TYPES ; i++ )
	{
		if ( m_rgpPlayerItems[ i ] )
			return TRUE;
	}
	return FALSE;
}

//=========================================================
// CWeaponBox - SetModelOfContents: the box looks like the first packed weapon (its world model). The fallback
// is gone (P11l): a box with no weapon model is removed.
//=========================================================
BOOL CWeaponBox::SetModelOfContents( void )
{
	const char *szModel = NULL;
	CBasePlayerItem *pShown = NULL;

	for ( int i = 0 ; i < MAX_ITEM_TYPES && !szModel ; i++ )
	{
		for ( CBasePlayerItem *pItem = m_rgpPlayerItems[ i ] ; pItem ; pItem = pItem->m_pNext )
		{
			const char *szWorld = pItem->GetWorldModel();
			if ( szWorld && *szWorld )
			{
				szModel = szWorld;
				pShown = pItem;
				break;
			}
		}
	}

	if ( tf_loadout::DecideBoxFate( szModel ? 1 : 0, IsEmpty() ? 0 : 1, FALSE ) != tf_loadout::BoxFate::Show )
	{
		ALERT( at_aiconsole, "TFDROP box without a weapon removed (ammo discarded)\n" );
		Kill();	// also removes any packed weapon that has no world model
		return FALSE;
	}

	SET_MODEL( ENT(pev), szModel );
	UTIL_SetSize( pev, g_vecZero, g_vecZero );
	pev->iuser2 = tf_ground_weapon::MakeTag( pShown ? pShown->iWeaponID() : 0, pShown ? tf_attach_server::ScopeOf( pShown ) : tf_weapon_attach::ItemId::None );	// P13p: the client places the p_ model on the floor with this weapon's ground row
	pev->sequence = pShown ? pShown->TF_GroundPoseSequence() : 0;	// P15p B: the box shows the weapon's real pose
	pev->frame = 0;
	ALERT( at_aiconsole, "TFWPOSE box=%d weapon=%d empty=%d seq=%d\n", entindex(), pShown ? pShown->iWeaponID() : 0, pShown && pShown->TF_AnimEmpty() ? 1 : 0, pev->sequence );
	ALERT( at_aiconsole, "TFGROUND box=%d weapon=%d model=%d %s tag=0x%x\n", entindex(), pShown ? pShown->iWeaponID() : 0, pev->modelindex, szModel, pev->iuser2 );
	return TRUE;
}

//=========================================================
// CWeaponBox - PackWeapon: Add this weapon to the box
//=========================================================
BOOL CWeaponBox::PackWeapon( CBasePlayerItem *pWeapon )
{
	// is one of these weapons already packed in this box?
	if ( HasWeapon( pWeapon ) )
	{
		return FALSE;// box can only hold one of each weapon type
	}

	if ( pWeapon->m_pPlayer )
	{
		if ( !pWeapon->m_pPlayer->RemovePlayerItem( pWeapon ) )
		{
			// failed to unhook the weapon from the player!
			return FALSE;
		}
	}

	int iWeaponSlot = pWeapon->iItemSlot();
	
	if ( m_rgpPlayerItems[ iWeaponSlot ] )
	{
		// there's already one weapon in this slot, so link this into the slot's column
		pWeapon->m_pNext = m_rgpPlayerItems[ iWeaponSlot ];	
		m_rgpPlayerItems[ iWeaponSlot ] = pWeapon;
	}
	else
	{
		// first weapon we have for this slot
		m_rgpPlayerItems[ iWeaponSlot ] = pWeapon;
		pWeapon->m_pNext = NULL;	
	}

	pWeapon->pev->spawnflags |= SF_NORESPAWN;// never respawn
	pWeapon->pev->movetype = MOVETYPE_NONE;
	pWeapon->pev->solid = SOLID_NOT;
	pWeapon->pev->effects = EF_NODRAW;
	pWeapon->TF_SetGroundTag( false );	// P13p: the box shows the first packed weapon
	pWeapon->pev->modelindex = 0;
	pWeapon->pev->model = iStringNull;
	pWeapon->pev->owner = edict();
	pWeapon->SetThink( NULL );// crowbar may be trying to swing again, etc.
	pWeapon->SetTouch( NULL );
	pWeapon->m_pPlayer = NULL;

	//ALERT ( at_console, "packed %s\n", STRING(pWeapon->pev->classname) );

	return TRUE;
}

//=========================================================
// CWeaponBox - PackAmmo
//=========================================================
BOOL CWeaponBox::PackAmmo( int iszName, int iCount )
{
	int iMaxCarry;

	if ( FStringNull( iszName ) )
	{
		// error here
		ALERT ( at_console, "NULL String in PackAmmo!\n" );
		return FALSE;
	}
	
	iMaxCarry = MaxAmmoCarry( iszName );

	if ( iMaxCarry != -1 && iCount > 0 )
	{
		//ALERT ( at_console, "Packed %d rounds of %s\n", iCount, STRING(iszName) );
		GiveAmmo( iCount, (char *)STRING( iszName ), iMaxCarry );
		return TRUE;
	}

	return FALSE;
}

//=========================================================
// CWeaponBox - GiveAmmo
//=========================================================
int CWeaponBox::GiveAmmo( int iCount, char *szName, int iMax, int *pIndex/* = NULL*/ )
{
	int i;

	for (i = 1; i < MAX_AMMO_SLOTS && !FStringNull( m_rgiszAmmo[i] ); i++)
	{
		if (stricmp( szName, STRING( m_rgiszAmmo[i])) == 0)
		{
			if (pIndex)
				*pIndex = i;

			int iAdd = Q_min( iCount, iMax - m_rgAmmo[i]);
			if (iCount == 0 || iAdd > 0)
			{
				m_rgAmmo[i] += iAdd;

				return i;
			}
			return -1;
		}
	}
	if (i < MAX_AMMO_SLOTS)
	{
		if (pIndex)
			*pIndex = i;

		m_rgiszAmmo[i] = MAKE_STRING( szName );
		m_rgAmmo[i] = iCount;

		return i;
	}
	ALERT( at_console, "out of named ammo slots\n");
	return i;
}

//=========================================================
// CWeaponBox::HasWeapon - is a weapon of this type already
// packed in this box?
//=========================================================
BOOL CWeaponBox::HasWeapon( CBasePlayerItem *pCheckItem )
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
// CWeaponBox::IsEmpty - is there anything in this box?
//=========================================================
BOOL CWeaponBox::IsEmpty( void )
{
	int i;

	for ( i = 0 ; i < MAX_ITEM_TYPES ; i++ )
	{
		if ( m_rgpPlayerItems[ i ] )
		{
			return FALSE;
		}
	}

	for ( i = 0 ; i < MAX_AMMO_SLOTS ; i++ )
	{
		if ( !FStringNull( m_rgiszAmmo[ i ] ) )
		{
			// still have a bit of this type of ammo
			return FALSE;
		}
	}

	return TRUE;
}

//=========================================================
//=========================================================
void CWeaponBox::SetObjectCollisionBox( void )
{
	pev->absmin = GetAbsOrigin() + Vector(-16, -16, 0);
	pev->absmax = GetAbsOrigin() + Vector( 16, 16, 16); 
}

void CBasePlayerWeapon::PrintState( void )
{
	ALERT( at_console, "primary:  %f\n", m_pWeaponContext->m_flNextPrimaryAttack );
	ALERT( at_console, "idle   :  %f\n", m_pWeaponContext->m_flTimeWeaponIdle );

//	ALERT( at_console, "nextrl :  %f\n", m_flNextReload );
//	ALERT( at_console, "nextpum:  %f\n", m_flPumpTime );

//	ALERT( at_console, "m_frt  :  %f\n", m_fReloadTime );
	ALERT( at_console, "m_finre:  %i\n", m_pWeaponContext->m_fInReload );
//	ALERT( at_console, "m_finsr:  %i\n", m_fInSpecialReload );

	ALERT( at_console, "m_iclip:  %i\n", m_pWeaponContext->m_iClip );
}

//=========================================================
//=========================================================
BEGIN_DATADESC( CLaserSpot )
	DEFINE_FUNCTION( Revive ),
END_DATADESC()

CLaserSpot *CLaserSpot::CreateSpot( void )
{
	CLaserSpot *pSpot = GetClassPtr( (CLaserSpot *)NULL );
	pSpot->Spawn();

	pSpot->pev->classname = MAKE_STRING("laser_spot");

	return pSpot;
}

//=========================================================
//=========================================================
LINK_ENTITY_TO_CLASS( laser_spot, CLaserSpot );

void CLaserSpot::Spawn( void )
{
	Precache( );
	pev->movetype = MOVETYPE_NONE;
	pev->solid = SOLID_NOT;

	pev->rendermode = kRenderGlow;
	pev->renderfx = kRenderFxNoDissipation;
	pev->renderamt = 255;

	SET_MODEL(edict(), "sprites/laserdot.spr");
}

//=========================================================
// Suspend- make the laser sight invisible. 
//=========================================================
void CLaserSpot::Suspend( float flSuspendTime )
{
	pev->effects |= EF_NODRAW;
	
	SetThink( &CLaserSpot::Revive );
	pev->nextthink = gpGlobals->time + flSuspendTime;
}

//=========================================================
// Revive - bring a suspended laser sight back.
//=========================================================
void CLaserSpot::Revive( void )
{
	pev->effects &= ~EF_NODRAW;

	SetThink( NULL );
}

void CLaserSpot::Precache( void )
{
	PRECACHE_MODEL("sprites/laserdot.spr");
}

//=========================================================
// TF_PackWeaponInBox - P11d / P14c: pack one weapon into its own weaponbox. P12m: only its loaded rounds go with it. Used by the G drop,
// the multiplayer death drop and the NPC death drop. The box shows the weapon's p_ model (P13p); in multiplayer it expires after
// tf_weapon_staytime (0 = never; no think is set at all).
//=========================================================
CWeaponBox *TF_PackWeaponInBox( CBasePlayerItem *pItem, const Vector &origin, const Vector &angles, const Vector &velocity, edict_t *pOwner, int reservePacked, int reserveLeft )
{
	CWeaponBox *pWeaponBox = (CWeaponBox *)CBaseEntity::Create( "weaponbox", origin, angles, pOwner );
	if ( !pWeaponBox )
		return NULL;

	Vector vecAngles = pWeaponBox->GetAbsAngles();
	vecAngles.x = 0;	// don't let the weaponbox tilt
	vecAngles.z = 0;
	pWeaponBox->SetAbsAngles( vecAngles );

	const int iClip = ( pItem->GetWeaponPtr() && ((CBasePlayerWeapon *)pItem->GetWeaponPtr())->m_pWeaponContext ) ? ((CBasePlayerWeapon *)pItem->GetWeaponPtr())->m_pWeaponContext->m_iClip : -1;

	pWeaponBox->PackWeapon( pItem );

	// P15t: the reserve of the weapon's ammo type travels in the weapon's own box (no separate ammo entity)
	if ( reservePacked > 0 && pItem->pszAmmo1() && *pItem->pszAmmo1() )
		pWeaponBox->PackAmmo( ALLOC_STRING( pItem->pszAmmo1() ), reservePacked );

	if ( !pWeaponBox->SetModelOfContents() )
		return NULL;	// P11l: a box without a weapon model is removed (never happens for a TF weapon)
	pWeaponBox->SetAbsVelocity( velocity );
	pWeaponBox->m_flDropperNoTakeUntil = gpGlobals->time + tf_loadout::kDropRepickDelay;	// P14z2: every drop path ends here (G, give-replace, death drop)

	if ( g_pGameRules->IsMultiplayer() )
	{
		float flStay = tf_loadout::ClampStayTime( tf_weapon_staytime.value );
		flStay = g_pGameRules->Mode()->WeaponStayTime( flStay );	// P15s2: team deathmatch 15 s
		// P15bd.1: the C4 and a box dropped by the VIP never expire (the round clean-up still removes them)
		const bool vip = tf_dropped_server::DropperIsVip( pOwner );
		if ( flStay > 0.0f && tf_dropped_items::MayExpire( true, pWeaponBox->TF_IsBomb(), vip ))
		{
			pWeaponBox->SetThink( &CWeaponBox::TF_ExpireThink );
			pWeaponBox->SetNextThink( flStay );
		}
		ALERT( at_aiconsole, "TFDROP %s clip=%d reserve-packed=%d reserve-left=%d staytime=%g (0 = never)\n", STRING( pItem->pev->classname ), iClip, reservePacked, reserveLeft, flStay );
	}
	else
	{
		ALERT( at_aiconsole, "TFDROP %s clip=%d reserve-packed=%d reserve-left=%d (single-player: stays)\n", STRING( pItem->pev->classname ), iClip, reservePacked, reserveLeft );
	}

	tf_dropped_server::OnDropped( pWeaponBox );	// P15bd.1: stamp, the cap of 128, the low-edict backstop (SP and MP)
	return pWeaponBox;
}
