/*
armoury_entity.cpp - Tactical Force P12e: armoury_entity on Counter-Strike maps
Item 10 -> weapon_awp, 11 -> weapon_m3, 25 -> weapon_hkusp, 29 -> weapon_deagle, 101 -> weapon_coltpython, 20 -> weapon_famasg2, 7 -> weapon_aug, 21 -> weapon_ar10, 0 -> weapon_mp5navy, 1 -> weapon_tmp, 100 -> weapon_mp7, 2 -> weapon_p90, 9 -> weapon_dragunov, 12 -> weapon_xm1014, 4 -> weapon_ak47, 3 -> weapon_mac10, 24 -> weapon_glock18, 5 -> weapon_sg552, 6 -> weapon_m4a1, 8 -> weapon_scout, 22 -> weapon_galil, 23 -> weapon_ump45, 27 -> weapon_fiveseven, 26 -> weapon_elite (Beretta M9), 28 -> weapon_p228 (P228), 19 -> weapon_ballisticshield (see game_shared/weapons/tf_armoury.h).
Any other item is removed at map load (one summary line per map). One pick-up uses an armoury up (P12m: quantity 1, the `count` key is ignored); then the
model is hidden. There is no respawn during a round: a map restart re-creates the entities from the BSP, and every round restart
(every round mode and map kind, P15f; fy_ / aim_ too, P15bi.1) brings every armoury back (ResetForRound).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_weapon_pose.h"
#include "server_weapon_layer_impl.h"
#include "armoury_entity.h"
#include "weapons/tf_armoury.h"
#include "weapons/tf_ammo.h"
#include "tf_vip_server.h"
#include "tf_magazines_server.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_grenade.h"
#include "weapons/tf_grenade.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_ground_weapon.h"

LINK_ENTITY_TO_CLASS( armoury_entity, CArmoury );

BEGIN_DATADESC( CArmoury )
	DEFINE_FIELD( m_iItem, FIELD_INTEGER ),
	DEFINE_FIELD( m_iCount, FIELD_INTEGER ),
	DEFINE_FUNCTION( ArmouryTouch ),
END_DATADESC()

void CArmoury::KeyValue( KeyValueData *pkvd )
{
	if( FStrEq( pkvd->szKeyName, "item" ))
	{
		m_iItem = atoi( pkvd->szValue );
		pkvd->fHandled = TRUE;
	}
	else if( FStrEq( pkvd->szKeyName, "count" ))
	{
		m_iMapCount = atoi( pkvd->szValue );	// P12m: read for the log only; the quantity is always 1
		pkvd->fHandled = TRUE;
	}
	else
		CBaseEntity::KeyValue( pkvd );
}

void CArmoury::Precache( void )
{
	const tf_armoury::ItemMap *map = tf_armoury::Find( m_iItem );
	if( map && tf_armoury::ModelFor( *map ))
		PRECACHE_MODEL( (char *)tf_armoury::ModelFor( *map ));	// P13p: the p_ model is the world model
}

void CArmoury::Spawn( void )
{
	const tf_armoury::ItemMap *map = tf_armoury::Find( m_iItem );

	if( !map )
	{
		tf_armoury::NoteRemoved( tf_armoury::MapTally(), m_iItem );
		ALERT( at_aiconsole, "TFARMOURY removed item=%d at (%g %g %g)\n", m_iItem, GetAbsOrigin().x, GetAbsOrigin().y, GetAbsOrigin().z );
		UTIL_Remove( this );
		return;
	}

	tf_armoury::NoteKept( tf_armoury::MapTally());
	m_iCount = tf_armoury::kQuantity;	// P12m (human 2026-11-29): one armoury = one item
	ALERT( at_aiconsole, "TFARMOURY kept item=%d (%s) count=%d (ignored, quantity 1) at (%g %g %g)\n", m_iItem, map->csName, m_iMapCount, GetAbsOrigin().x, GetAbsOrigin().y, GetAbsOrigin().z );
	Precache();

	m_vecHome = GetAbsOrigin();
	pev->movetype = MOVETYPE_TOSS;
	pev->solid = SOLID_TRIGGER;
	SET_MODEL( ENT( pev ), tf_armoury::ModelFor( *map ));	// P13p: the p_ model, laid on the floor by the client (ground row)
	const tf_weapon_registry::WeaponEntry *entry = tf_weapon_registry::FindByClassname( map->classname );
	pev->iuser2 = tf_ground_weapon::MakeTag( entry ? entry->weaponId : 0 );
	ALERT( at_aiconsole, "TFGROUND armoury=%d item=%d weapon=%d model=%d %s\n", entindex(), m_iItem, entry ? entry->weaponId : 0, pev->modelindex, tf_armoury::ModelFor( *map ));
	pev->sequence = tf_weapon_pose::PoseSequence( TF_ServerStudioHeader( tf_armoury::ModelFor( *map )), false );	// P15p B: an armoury weapon is full: idle
	pev->frame = 0;
	UTIL_SetSize( pev, Vector( -16, -16, 0 ), Vector( 16, 16, 16 ));
	SetTouch( &CArmoury::ArmouryTouch );
}

void CArmoury::Hide( void )
{
	pev->effects |= EF_NODRAW;
	pev->solid = SOLID_NOT;
	SetTouch( NULL );
	RelinkEntity( TRUE );
}

// P15f: a bomb-defuse round restart brings every armoury back (CS CleanUpMap): visible, touchable, quantity 1, at its place
bool CArmoury::ResetForRound( void )
{
	if( !tf_armoury::Find( m_iItem ) || ( pev->flags & FL_KILLME ))
		return false;	// a removed (unknown item) armoury never comes back
	const bool taken = m_iCount <= 0 || ( pev->effects & EF_NODRAW ) != 0;
	const bool moved = ( GetAbsOrigin() - m_vecHome ).Length() > 4.0f;	// a shot push slides it; the settling of the toss does not count
	if( !taken && !moved )
		return false;
	ALERT( at_aiconsole, "TFARMOURY reset ent=%d item=%d taken=%d moved=%d\n", entindex(), m_iItem, taken ? 1 : 0, moved ? 1 : 0 );
	m_iCount = tf_armoury::kQuantity;
	m_tfSlide = {};
	pev->effects &= ~EF_NODRAW;
	pev->solid = SOLID_TRIGGER;
	pev->movetype = MOVETYPE_TOSS;
	SetAbsVelocity( g_vecZero );
	UTIL_SetOrigin( this, m_vecHome );
	SetTouch( &CArmoury::ArmouryTouch );
	RelinkEntity( TRUE );
	return taken;	// the log counts the armouries that were really taken
}

const char *CArmoury::WeaponClassname( void ) const
{
	const tf_armoury::ItemMap *map = tf_armoury::Find( m_iItem );
	return map ? map->classname : nullptr;
}

void CArmoury::ArmouryTouch( CBaseEntity *pOther )
{
	if( !pOther || !pOther->IsPlayer())
		return;

	CBasePlayer *pPlayer = (CBasePlayer *)pOther;
	if( !pPlayer->IsAlive() || ( pPlayer->pev->flags & FL_SPECTATOR ) || ( pPlayer->m_afPhysicsFlags & PFLAG_OBSERVER ) || pPlayer->pev->movetype == MOVETYPE_NOCLIP )	// P13p: a noclipping (cheating or screenshot) player does not pick anything up
		return;

	const tf_armoury::ItemMap *map = tf_armoury::Find( m_iItem );
	const tf_weapon_registry::WeaponEntry *entry = map ? tf_weapon_registry::FindByClassname( map->classname ) : NULL;
	if( !entry )
		return;
	if(( pPlayer->pev->flags & FL_FAKECLIENT ) && !tf_weapon_registry::BotMayCarry( entry->weaponClass ) && !tf_bot_manager::ShieldPickupOk( pPlayer, false ))
		return;	// P15az.5 (D12): a bot never picks up a shield
	if( tf_vip_server::RefusesPickup( pPlayer, map->classname ))
		return;	// P15ba.3 (D5): the VIP takes nothing from an armoury

	const ItemInfo &info = CBaseWeaponContext::ItemInfoArray[ entry->weaponId ];
	const bool same = pPlayer->HasNamedPlayerItem( map->classname ) ? true : false;
	int other = pPlayer->TF_CountItemsInSlot( info.iSlot, NULL, 0 ) - ( same ? 1 : 0 );
	if( const tf_grenade::Def *gd = tf_grenade::DefFor( entry->weaponId ))
	{
		// P15ac: one grenade type per grenade slot: another type in this slot refuses (the generic slot-full rule), the same type counts to its max carry
		CBasePlayerItem *held[ 8 ];
		const int n = pPlayer->TF_CountItemsInSlot( info.iSlot, held, 8 );
		other = 0;
		for( int i = 0; i < n && i < 8; i++ )
		{
			const tf_grenade::Def *od = tf_grenade::DefFor( held[ i ]->iWeaponID());
			if( od && od->grenadeSlot == gd->grenadeSlot && od->weaponId != gd->weaponId )
				other = 99;
		}
	}

	bool atCap = false;
	const tf_ammo::AmmoType *ammo = info.pszAmmo1 ? tf_ammo::ByName( info.pszAmmo1 ) : NULL;
	if( ammo )
		atCap = pPlayer->AmmoInventory( pPlayer->GetAmmoIndex( ammo->name )) >= ( ammo->isGrenade ? tf_bot::GrenadeCarryFor( FBitSet( pPlayer->pev->flags, FL_FAKECLIENT ) != 0, ammo->maxCarry ) : tf_magazines_server::CapFor( pPlayer, pPlayer->GetAmmoIndex( ammo->name ), ammo->maxCarry ));	// P15cr.2: a human's limit	// P15bv.4: a bot holds at most 2 grenades of a type

	const tf_armoury::TouchResult r = tf_armoury::Decide( m_iCount, info.iSlot, same, other, atCap );
	if( r == tf_armoury::TouchResult::Empty )
		return;

	if( r == tf_armoury::TouchResult::RefuseSlotFull || r == tf_armoury::TouchResult::RefuseAtCap )
	{
		if( gpGlobals->time >= m_flNextRefuseLog )
		{
			m_flNextRefuseLog = gpGlobals->time + 1.0f;
			ALERT( at_aiconsole, "TFARMOURY refused item=%d weapon=%s player=%s reason=%s count=%d\n", m_iItem, map->classname,
				STRING( pPlayer->pev->netname ), tf_armoury::TouchResultName( r ), m_iCount );
		}
		return;
	}

	if( !pPlayer->TF_GiveNewItem( map->classname, true ))
		return;	// nothing taken: the count stays

	m_iCount = 0;	// P12m: one successful take uses the armoury up (also an old save with a larger count)
	ALERT( at_aiconsole, "TFARMOURY take item=%d weapon=%s player=%s result=%s left=%d ent=%d\n", m_iItem, map->classname,
		STRING( pPlayer->pev->netname ), tf_armoury::TouchResultName( r ), m_iCount, entindex());

	if( m_iCount <= 0 )
		Hide();
}
