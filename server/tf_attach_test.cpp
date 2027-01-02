/*
tf_attach_test.cpp - Tactical Force P15db.4: tf_test_attach <client#> <stage>, the server stages of the ACOG drawing (test build only)
  hand   the gun in the client's hand carries the ACOG: his entity state iuser4 hand bits, the clientdata vuser2.z item and the weapon data value all say Acog
  back   the ACOG Primary is on his back (the active weapon is another one): the back bits say Acog and the hand bits say None
  floor  the gun lying on the floor keeps its item in the tag (an armoury item's tag has none)
Each stage logs one line: TFATTACHTEST stage=<name> ... pass=<0|1>. The other client's copy of the entity state is read in the evidence run from the second game instance.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "tf_attach_server.h"
#include "tf_variant_pool_server.h"
#include "gamerules.h"
#include "weapons/tf_scope.h"
#include "weapons/tf_weapon_attach_ids.h"
#include "tf_spectate.h"
#include "entity_state.h"
#include "weapons/tf_attach_net.h"
#include "weapons/tf_ground_weapon.h"
#include <string.h>
#include <stdlib.h>
#include <math.h>

namespace tf_attach_test
{
void Run( CBasePlayer *pl, const char *stage )
{
	using tf_weapon_attach::ItemId;
	if( !pl || !stage )
		return;
	const int player = pl->entindex();
	const ItemId handItem = pl->TF_HandScopeItem();
	const int packed = pl->TF_AttachPacked();
	if( !strcmp( stage, "hand" ))
	{
		const ItemId gunItem = pl->m_pActiveItem ? tf_attach_server::ScopeOf( pl->m_pActiveItem ) : ItemId::None;
		const float wd = tf_attach_net::WeaponDataValue( gunItem );
		const bool pass = gunItem != ItemId::None && handItem == gunItem && tf_attach_net::HandOf( packed ) == gunItem	// P15de.1: either optic
			&& tf_attach_net::FromWeaponData( wd ) == gunItem;
		ALERT( at_console, "TFATTACHTEST stage=hand player=%d hand=%d packed=%d vuser2z=%d weapondata=%.0f pass=%d\n", player, (int)handItem, packed, (int)handItem, wd, pass ? 1 : 0 );
	}
	else if( !strcmp( stage, "back" ))
	{
		const int backId = pl->TF_BackWeaponId();
		const ItemId back = tf_attach_net::BackOf( packed );
		const bool pass = backId != 0 && back != ItemId::None && handItem == ItemId::None && tf_attach_net::HandOf( packed ) == ItemId::None;
		ALERT( at_console, "TFATTACHTEST stage=back player=%d backId=%d back=%d hand=%d packed=%d pass=%d\n", player, backId, (int)back, (int)handItem, packed, pass ? 1 : 0 );
	}
	else if( !strcmp( stage, "floor" ))
	{
		CBasePlayerItem *item = pl->m_pActiveItem;
		if( !item )
		{
			ALERT( at_console, "TFATTACHTEST stage=floor player=%d pass=0 why=no-active\n", player );
			return;
		}
		const ItemId gunItem = tf_attach_server::ScopeOf( item );
		item->TF_SetGroundTag( true );
		const int tag = item->pev->iuser2;
		item->TF_SetGroundTag( false );
		const int id = item->iWeaponID();
		const bool pass = gunItem != ItemId::None && tf_ground_weapon::TagScopeItem( tag ) == gunItem && tf_ground_weapon::TagWeaponId( tag ) == id
			&& tf_ground_weapon::TagScopeItem( tf_ground_weapon::MakeTag( id )) == ItemId::None;	// an armoury item's tag (MakeTag( id )) never has one
		ALERT( at_console, "TFATTACHTEST stage=floor player=%d weapon=%d tag=0x%x tagItem=%d armouryItem=%d pass=%d\n", player, id, tag, (int)tf_ground_weapon::TagScopeItem( tag ),
			(int)tf_ground_weapon::TagScopeItem( tf_ground_weapon::MakeTag( id )), pass ? 1 : 0 );
	}
	else if( !strcmp( stage, "place" ))
	{
		// tf_test_attach <client#> place <target#> <yaw>: the target player stands frozen, facing that yaw (an other-player view for the evidence run)
		edict_t *e = INDEXENT( CMD_ARGC() > 3 ? atoi( CMD_ARGV( 3 )) : 0 );
		if( FNullEnt( e ) || !( e->v.flags & FL_CLIENT ))
		{
			ALERT( at_console, "TFATTACHTEST stage=place no such player\n" );
			return;
		}
		const float yaw = CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 0.0f;
		e->v.flags |= FL_FROZEN;
		e->v.velocity = g_vecZero;
		e->v.angles.y = yaw;
		e->v.v_angle = Vector( 0, yaw, 0 );
		e->v.fixangle = TRUE;
		ALERT( at_console, "TFATTACHTEST stage=place target=%d yaw=%.0f\n", ENTINDEX( e ), yaw );
	}
	else if( !strcmp( stage, "look" ))
	{
		// tf_test_attach <client#> look <entity# | classname> <dist> <side> <height>: the client stands dist units from the entity (a player, or the newest entity of that class), side degrees round it
		// from its own yaw (0 = in front of it, 180 = behind it, -90 = its right side), height above its origin, looking at it
		if( CMD_ARGC() < 4 )
			return;
		const char *arg = CMD_ARGV( 3 );
		edict_t *target = nullptr;
		if( arg[0] >= '0' && arg[0] <= '9' )
			target = INDEXENT( atoi( arg ));
		else
		{
			for( edict_t *e = FIND_ENTITY_BY_CLASSNAME( nullptr, arg ); !FNullEnt( e ); e = FIND_ENTITY_BY_CLASSNAME( e, arg ))
				if( !target || ENTINDEX( e ) > ENTINDEX( target ))
					target = e;	// the newest of that class
		}
		if( FNullEnt( target ))
		{
			ALERT( at_console, "TFATTACHTEST stage=look no entity %s\n", arg );
			return;
		}
		const float dist = CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 50.0f, side = CMD_ARGC() > 5 ? (float)atof( CMD_ARGV( 5 )) : 0.0f, height = CMD_ARGC() > 6 ? (float)atof( CMD_ARGV( 6 )) : 0.0f;
		const float a = ( target->v.angles.y + side ) * 3.14159265f / 180.0f;
		const Vector at = target->v.origin + Vector( 0, 0, height );
		const Vector eye = Vector( target->v.origin.x + cosf( a ) * dist, target->v.origin.y + sinf( a ) * dist, at.z );
		const Vector d = target->v.origin + Vector( 0, 0, ( target->v.flags & FL_CLIENT ) ? 12.0f : 0.0f ) - eye;
		const float hd = sqrtf( d.x * d.x + d.y * d.y );
		const float yaw = atan2f( d.y, d.x ) * 180.0f / 3.14159265f, pitch = -atan2f( d.z, hd ) * 180.0f / 3.14159265f;
		pl->SetAbsOrigin( eye - pl->pev->view_ofs );
		pl->SetAbsVelocity( g_vecZero );
		pl->pev->angles = Vector( pitch, yaw, 0 );
		pl->pev->v_angle = Vector( pitch, yaw, 0 );
		pl->pev->fixangle = TRUE;
		ALERT( at_console, "TFATTACHTEST stage=look target=%d dist=%.0f side=%.0f height=%.0f\n", ENTINDEX( target ), dist, side, height );
	}
	else if( !strcmp( stage, "spectate" ))
	{
		// tf_test_attach <spectator#> spectate: the clientdata of a spectator in the in-eye view carries the watched player's hand item (vuser2.z); of anybody else 0
		struct clientdata_s cd;
		memset( &cd, 0, sizeof( cd ));
		tf_spectate::FillClientData( pl, &cd );
		const int watched = pl->pev->iuser1 ? pl->pev->iuser2 : 0;
		CBasePlayer *t = watched > 0 ? (CBasePlayer *)CBaseEntity::Instance( INDEXENT( watched )) : nullptr;
		const int want = t && cd.viewmodel ? (int)t->TF_HandScopeItem() : 0;
		const bool pass = (int)cd.vuser2.z == want && ( t == nullptr || want == (int)ItemId::Acog );
		ALERT( at_console, "TFATTACHTEST stage=spectate player=%d watched=%d vuser2z=%.0f expected=%d viewmodel=%d hand=%d active=%s pass=%d\n", player, watched, cd.vuser2.z, want, cd.viewmodel,
			t ? (int)t->TF_HandScopeItem() : -1, t && t->m_pActiveItem ? STRING( t->m_pActiveItem->pev->classname ) : "-", pass ? 1 : 0 );
	}
	else if( !strcmp( stage, "use" ))
	{
		// tf_test_attach <client#> use <classname>: the client (a bot too) takes that weapon in hand at once
		if( CMD_ARGC() > 3 )
		{
			pl->SelectItem( CMD_ARGV( 3 ), tf_weapon_switch::How::Instant );
			ALERT( at_console, "TFATTACHTEST stage=use player=%d weapon=%s\n", player, CMD_ARGV( 3 ));
		}
	}
	else
		{
		if( !strcmp( stage, "zoom" ))
		{
			// P15db.5 / P15de.1: tf_test_attach <client#> zoom [off]: the gun in hand carries an optic and the player's FOV is that optic's FOV (run after the right button was pressed); `off` wants FOV 0
			CBasePlayerWeapon *aw = pl->m_pActiveItem ? (CBasePlayerWeapon *)pl->m_pActiveItem->GetWeaponPtr() : nullptr;
			const CBasePlayerGun *gun = ( aw && aw->m_pWeaponContext ) ? aw->m_pWeaponContext->AsGun() : nullptr;
			const tf_scope::ScopeDef *row = gun ? gun->MountedScope() : nullptr;
			const bool off = CMD_ARGC() > 3 && !strcmp( CMD_ARGV( 3 ), "off" );
			// P15df.1: `zoom 2` wants level 2 (the 16x: FOV 20), `zoom 1` or no argument level 1 (the optic's first FOV)
			const int level = ( CMD_ARGC() > 3 && CMD_ARGV( 3 )[0] == '2' ) ? 2 : 1;
			const float want = off ? 0.0f : ( row ? (float)tf_scope::LevelFov( *row, level ) : -1.0f );
			const bool pass = gun && pl->pev->fov == want && gun->IsMountZoomed() == !off && ( off || ( row && row == tf_scope::ItemScope( tf_attach_server::ScopeOf( pl->m_pActiveItem ))));
			ALERT( at_console, "TFATTACHTEST stage=zoom player=%d weapon=%s item=%d fov=%g want=%g mountZoomed=%d aimingScoped=%d pass=%d\n", player, pl->m_pActiveItem ? STRING( pl->m_pActiveItem->pev->classname ) : "none", (int)tf_attach_server::ScopeOf( pl->m_pActiveItem ),
				pl->pev->fov, want, gun && gun->IsMountZoomed() ? 1 : 0, gun && gun->IsAimingScoped() ? 1 : 0, pass ? 1 : 0 );
		}
		else if( !strcmp( stage, "weight" ))
		{
			// P15db.5: the move speed with the gun in hand: maxspeed, the gun's speed penalty and its attachment weight
			CBasePlayerWeapon *aw = pl->m_pActiveItem ? (CBasePlayerWeapon *)pl->m_pActiveItem->GetWeaponPtr() : nullptr;
			const CBasePlayerGun *gun = ( aw && aw->m_pWeaponContext ) ? aw->m_pWeaponContext->AsGun() : nullptr;
			ALERT( at_console, "TFATTACHTEST stage=weight player=%d weapon=%s item=%d maxspeed=%.3f penalty=%.3f weightKg=%.2f attachKg=%.2f\n", player, pl->m_pActiveItem ? STRING( pl->m_pActiveItem->pev->classname ) : "none",
				(int)tf_attach_server::ScopeOf( pl->m_pActiveItem ), pl->pev->maxspeed, gun ? gun->GetSpeedPenalty() : 0.0f, gun ? gun->WeightKg() : 0.0f, gun ? gun->AttachmentWeightKg() : 0.0f );
		}
		else if( !strcmp( stage, "pool" ))
		{
			const int want = g_pGameRules && g_pGameRules->IsMultiplayer() ? tf_weapon_attach::SupportCount() : 0;	// P15de.1: one variant per (gun, optic): 27 with the 16x (P15df.1)
			ALERT( at_console, "TFATTACHTEST stage=pool n=%d map=%s want=%d pass=%d\n", tf_variant_pool_server::PoolSize(), STRING( gpGlobals->mapname ), want, tf_variant_pool_server::PoolSize() == want ? 1 : 0 );
		}
		else if( !strcmp( stage, "bots" ))
		{
			// P15db.5: every bot's guns and what each carries (the evidence of the pool draw: some plain, some ACOG; the HK USP never)
			int guns = 0, acog = 0, usp = 0, uspAcog = 0;
			for( int i = 1; i <= gpGlobals->maxClients; i++ )
			{
				CBasePlayer *b = (CBasePlayer *)UTIL_PlayerByIndex( i );
				if( !b || !b->IsPlayer() || !FBitSet( b->pev->flags, FL_FAKECLIENT ))
					continue;
				for( int t = 0; t < MAX_ITEM_TYPES; t++ )
					for( CBasePlayerItem *it = b->m_rgpPlayerItems[t]; it; it = it->m_pNext )
					{
						CBasePlayerWeapon *w = dynamic_cast<CBasePlayerWeapon *>( it );
						if( !w || !w->m_pWeaponContext || !w->m_pWeaponContext->AsGun())
							continue;
						const bool has = tf_attach_server::ScopeOf( it ) != ItemId::None;
						guns++;
						acog += has ? 1 : 0;
						if( !strcmp( STRING( it->pev->classname ), "weapon_hkusp" ))
						{
							usp++;
							uspAcog += has ? 1 : 0;
						}
						ALERT( at_console, "TFATTACHTEST stage=bots bot=%d gun=%s item=%s active=%d fov=%g\n", i, STRING( it->pev->classname ), tf_weapon_attach::ItemName( tf_attach_server::ScopeOf( it )), b->m_pActiveItem == it ? 1 : 0, b->pev->fov );
					}
			}
			ALERT( at_console, "TFATTACHTEST stage=bots guns=%d acog=%d hkusp=%d hkuspAcog=%d pass=%d\n", guns, acog, usp, uspAcog, uspAcog == 0 ? 1 : 0 );
		}
		else if( !strcmp( stage, "roll" ))
		{
			// P15db.5: tf_test_attach <client#> roll <0..1>: the next draws use that roll (an ACOG needs >= 0.5 today); no value = random again
			tf_variant_pool_server::DevSetRoll( CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : -1.0f );
			ALERT( at_console, "TFATTACHTEST stage=roll value=%s\n", CMD_ARGC() > 3 ? CMD_ARGV( 3 ) : "random" );
		}
		else
			ALERT( at_console, "TFATTACHTEST stage=%s unknown (hand, back, floor, spectate, place, look, use, zoom, weight, pool, bots, roll)\n", stage );
	}
}
}
#endif
