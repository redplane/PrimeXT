/*
tf_bomb.cpp - Tactical Force P15e: planting the C4, the bomb settings and the messages of the bomb (see tf_bomb.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "gamerules.h"
#include "gamerules/tf_mode.h"
#include "user_messages.h"
#include "tf_bomb.h"
#include "tf_bomb_vis.h"
#include "tf_bomb_rules.h"
#include "tf_teams.h"
#include "entities/tf_planted_c4.h"
#include "weapons/c4.h"
#include "weapons/tf_ground_weapon.h"
#include "weapon_context.h"
#include <math.h>

using namespace tf_bomb_rules;

cvar_t mp_c4timer_cvar = { "mp_c4timer", "45", FCVAR_SERVER };	// [RGD] game.cpp:31; clamped to 10..90 when read

namespace
{
int g_bombRadius = kDefaultBombRadius;
EHANDLE g_hPlanted;
bool g_blast = false;

bool InBombDefuse( void )
{
	return g_pGameRules && g_pGameRules->Mode()->Kind() == tf_game_mode::Mode::BombDefuse;
}

CC4WeaponContext *C4Context( CBasePlayerWeapon *c4 )
{
	return c4 ? static_cast<CC4WeaponContext *>( c4->m_pWeaponContext.get() ) : nullptr;
}

const char *LogSite( CBaseEntity *site, char *buf, size_t size )
{
	sprintf_s( buf, size, "%d", site ? site->entindex() : 0 );
	return buf;
}

#ifdef TF_DEV_TESTS
void Cmd_TestBomb_f( void );
#endif
}

namespace tf_bomb
{
void RegisterCvars( void )
{
	CVAR_REGISTER( &mp_c4timer_cvar );
#ifdef TF_DEV_TESTS
	g_engfuncs.pfnAddServerCommand( "tf_test_bomb", Cmd_TestBomb_f );
#endif
}

int C4Timer( void )
{
	return ClampTimer( mp_c4timer_cvar.value );
}

int BombRadius( void ) { return g_bombRadius; }
void SetBombRadius( int key ) { g_bombRadius = ClampBombRadius( key ); }

void ResetMap( void )
{
	g_bombRadius = kDefaultBombRadius;
	g_hPlanted = nullptr;
	g_blast = false;
	tf_bomb_vis::Reset();
}

CPlantedC4 *Planted( void )
{
	CBaseEntity *e = g_hPlanted;
	return e ? static_cast<CPlantedC4 *>( e ) : nullptr;
}

void SetPlanted( CPlantedC4 *bomb ) { g_hPlanted = bomb; }
bool BlastInProgress( void ) { return g_blast; }
void SetBlastInProgress( bool on ) { g_blast = on; }

bool InZone( CBasePlayer *pl, CBaseEntity **site )
{
	if( site )
		*site = nullptr;
	if( !pl )
		return false;
	CBaseEntity *brush = pl->m_hTfBombSite;
	if( gpGlobals->time < pl->m_tfBombZoneUntil && brush )
	{
		if( site )
			*site = brush;
		return true;
	}
	// info_bomb_target: within 256 u (3D) of the point ([RGD] player.cpp:7135-7139); func_bomb_target wins when a map has both (above)
	CBaseEntity *e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, "info_bomb_target" )) != nullptr )
	{
		if( InInfoTargetZone(( e->GetAbsOrigin() - pl->GetAbsOrigin()).Length()))
		{
			if( site )
				*site = e;
			return true;
		}
	}
	return false;
}

bool IsFrozen( CBasePlayer *pl )
{
	if( !pl )
		return false;
	if( pl->m_tfPlant.arming )
		return true;
	CPlantedC4 *b = Planted();
	return b && b->DefuseActive() && b->DefuserIndex() == pl->entindex();
}

void SendBar( CBasePlayer *to, int seconds )
{
	if( !to )
		return;
	MESSAGE_BEGIN( MSG_ONE, gmsgTFBarTime, NULL, to->edict());
		WRITE_SHORT( seconds < 0 ? 0 : seconds );
	MESSAGE_END();
}

void SendState( CBasePlayer *to, int state )
{
	CPlantedC4 *b = Planted();
	const float elapsed = b ? gpGlobals->time - b->PlantTime() : 0.0f;
	MESSAGE_BEGIN( to ? MSG_ONE : MSG_ALL, gmsgTFBomb, NULL, to ? to->edict() : NULL );	// no position: state and timer only (design 3.6)
		WRITE_BYTE( state );
		WRITE_SHORT( (int)( elapsed * 10.0f ));
		WRITE_BYTE( b ? b->TimerSeconds() : 0 );
	MESSAGE_END();
}

void SendSound( int snd, const Vector &origin, float volume, float attenuation, bool reliable )
{
	int sent = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || !tf_bomb_vis::AllowsClient( p, tf_bomb_vis::Kind::Planted ))
			continue;
		MESSAGE_BEGIN( reliable ? MSG_ONE : MSG_ONE_UNRELIABLE, gmsgTFBombSnd, NULL, p->edict());
			WRITE_BYTE( snd );
			WRITE_LONG( (int)origin.x );
			WRITE_LONG( (int)origin.y );
			WRITE_LONG( (int)origin.z );
			WRITE_BYTE( (int)( volume * 255.0f ));
			WRITE_BYTE( (int)( attenuation * 64.0f ));
		MESSAGE_END();
		sent++;
	}
	if( !reliable )
		return;
	ALERT( at_aiconsole, "TFBOMB sound snd=%d sentTo=%d\n", snd, sent );
}

void PlantAbort( CBasePlayer *pl, const char *why )
{
	if( !pl || !pl->m_tfPlant.arming )
		return;
	pl->m_tfPlant.arming = false;
	SendBar( pl, 0 );
	ALERT( at_console, "TFBOMB plant cancel why=%s player=%d\n", why, pl->entindex());
}

void PostThink( CBasePlayer *pl )
{
	if( !pl->m_tfPlant.arming )
		return;
	if( !pl->IsAlive())
		PlantAbort( pl, "died" );
	else if( !pl->m_pActiveItem || !pl->m_pActiveItem->TF_IsBomb())
		PlantAbort( pl, "holstered" );
}

void PlantStep( CBasePlayer *pl, CBasePlayerWeapon *c4 )
{
	CC4WeaponContext *ctx = C4Context( c4 );
	if( !pl || !ctx )
		return;

	const float now = gpGlobals->time;
	const bool bombDefuse = InBombDefuse();
	CBaseEntity *site = nullptr;
	const bool inZone = bombDefuse && InZone( pl, &site );
	const bool onGround = FBitSet( pl->pev->flags, FL_ONGROUND ) != 0;
	const bool fireHeld = ( pl->pev->button & IN_ATTACK ) != 0;
	const bool isRebel = bombDefuse && tf_teams::CanCarryC4( pl->m_tfTeam );
	PlantState &st = pl->m_tfPlant;
	const bool wasDropAnim = st.dropAnimDone;
	char buf[16];

	const PlantAction act = PlantDecide( st, inZone, onGround, fireHeld, isRebel, now );
	switch( act )
	{
	case PlantAction::None:
		break;
	case PlantAction::RefuseTeam:
		ClientPrint( pl->pev, HUD_PRINTCENTER, bombDefuse ? "Only Rebels plant the bomb" : "Bomb planting is only in bomb defuse" );
		ALERT( at_aiconsole, "TFBOMB plant refused why=%s player=%d\n", bombDefuse ? "team" : "not-bomb-defuse", pl->entindex());
		ctx->DelayAttack( 1.0f );
		break;
	case PlantAction::RefuseZone:
		ClientPrint( pl->pev, HUD_PRINTCENTER, "C4 must be planted at a bomb site" );
		ALERT( at_aiconsole, "TFBOMB plant refused why=no-site player=%d at=(%.0f %.0f %.0f)\n", pl->entindex(), pl->pev->origin.x, pl->pev->origin.y, pl->pev->origin.z );
		ctx->DelayAttack( 1.0f );
		break;
	case PlantAction::RefuseGround:
		ClientPrint( pl->pev, HUD_PRINTCENTER, "C4 must be planted on the ground" );
		ALERT( at_aiconsole, "TFBOMB plant refused why=airborne player=%d\n", pl->entindex());
		ctx->DelayAttack( 1.0f );
		break;
	case PlantAction::Start:
		pl->m_hTfBombSite = site;
		ctx->PlayAnim( C4_ARM );
		ctx->DelayIdle( kArmingTime + 1.0f );
		pl->SetAnimation( PLAYER_ATTACK1 );
		SendBar( pl, (int)kArmingTime );
		ALERT( at_console, "TFBOMB plant start player=%d site=%s\n", pl->entindex(), LogSite( site, buf, sizeof( buf )));
		break;
	case PlantAction::DropAnim:
		ctx->PlayAnim( C4_DROP );
		break;
	case PlantAction::Plant:
	{
		SendBar( pl, 0 );
		CBaseEntity *plantSite = pl->m_hTfBombSite;
		CPlantedC4 *bomb = CPlantedC4::Plant( pl, plantSite, pl->GetAbsOrigin(), pl->pev->angles.y );
		if( bomb )
		{
			// the weapon goes: select another one first (the C4 is the active item), then take it out of the inventory
			if( g_pGameRules )
				g_pGameRules->GetNextBestWeapon( pl, c4 );
			pl->RemovePlayerItem( c4 );
			c4->Kill();
		}
		break;
	}
	case PlantAction::CancelLeftZone:
	case PlantAction::CancelAirborne:
	case PlantAction::CancelReleased:
		SendBar( pl, 0 );
		ClientPrint( pl->pev, HUD_PRINTCENTER, act == PlantAction::CancelAirborne ? "C4 must be planted on the ground" : "Arming cancelled" );
		ALERT( at_console, "TFBOMB plant cancel why=%s player=%d\n", PlantActionName( act ), pl->entindex());
		ctx->PlayAnim( wasDropAnim ? C4_DRAW : C4_IDLE );
		ctx->DelayAttack( 1.5f );
		ctx->DelayIdle( 3.0f );
		break;
	}
}
}

#ifdef TF_DEV_TESTS
namespace tf_bomb
{
// tf_dev_bomb_plant [a|b|here]: an owner-less bomb at a site's centre (the 1st or 2nd func_bomb_target) or at the caller's feet, as if a Rebel planted it. Bomb defuse only.
bool DevPlant( CBasePlayer *pl, const char *arg )
{
	if( !InBombDefuse())
	{
		ClientPrint( pl->pev, HUD_PRINTCONSOLE, "tf_dev_bomb_plant: refused, the game mode is not bomb defuse\n" );
		ALERT( at_console, "TFBOMB dev plant refused: not bomb defuse\n" );
		return false;
	}
	Vector at = pl->GetAbsOrigin();
	CBaseEntity *site = nullptr;
	if( arg && ( arg[0] == 'a' || arg[0] == 'b' ))
	{
		int want = arg[0] == 'a' ? 0 : 1, n = 0;
		CBaseEntity *e = nullptr;
		while(( e = UTIL_FindEntityByClassname( e, "func_bomb_target" )) != nullptr )
			if( n++ == want ) { site = e; break; }
		if( !site )
		{
			ClientPrint( pl->pev, HUD_PRINTCONSOLE, "tf_dev_bomb_plant: no such site\n" );
			return false;
		}
		at = ( site->pev->absmin + site->pev->absmax ) * 0.5f;
		TraceResult tr;
		UTIL_TraceLine( at, at - Vector( 0, 0, 2048 ), ignore_monsters, nullptr, &tr );
		at = tr.vecEndPos;
	}
	if( CPlantedC4 *old = Planted())
		UTIL_Remove( old );
	return CPlantedC4::Plant( nullptr, site, at, 0.0f ) != nullptr;
}
}

namespace
{
void Cmd_TestBomb_f( void )
{
	int failed = 0, passed = 0;
	auto check = [&]( bool ok, const char *name ) { ( ok ? passed : failed )++; ALERT( at_console, "%s tf_test_bomb %s\n", ok ? "PASS" : "FAIL", name ); };
	CBaseEntity *planted = CBaseEntity::Create( "tf_planted_c4", Vector( 0, 0, 0 ), g_vecZero, nullptr );
	check( planted != nullptr, "tf_planted_c4 is a registered class" );
	if( planted )
	{
		check( planted->TF_BombKind() == 2, "the planted bomb is bomb kind 2" );
		check( planted->TF_OcclusionClass() == TF_OCCLUSION_ITEM, "the planted bomb is an occlusion item (culled by line of sight)" );
		check( planted->pev->iuser2 == tf_ground_weapon::MakeTag( WEAPON_C4 ), "it carries the C4 ground tag" );
		check( ( planted->ObjectCaps() & FCAP_CONTINUOUS_USE ) != 0, "it is held-Use" );
		UTIL_Remove( planted );
	}
	check( tf_bomb::C4Timer() >= kMinTimer && tf_bomb::C4Timer() <= kMaxTimer, "mp_c4timer is clamped" );
	check( tf_bomb::BombRadius() >= 1 && tf_bomb::BombRadius() <= kMaxBombRadius, "the bomb radius is in range" );
	// info_bomb_target: a point site, the zone is within 256 u (3D) of it; needs a connected player
	CBasePlayer *tp = (CBasePlayer *)UTIL_PlayerByIndex( 1 );
	if( tp && tp->IsPlayer())
	{
		CBaseEntity *pt = CBaseEntity::Create( "info_bomb_target", tp->pev->origin + Vector( 200, 0, 0 ), g_vecZero, nullptr );
		check( pt != nullptr, "info_bomb_target is a registered class" );
		if( pt )
		{
			CBaseEntity *site = nullptr;
			const float savedUntil = tp->m_tfBombZoneUntil;
			tp->m_tfBombZoneUntil = 0.0f;
			check( tf_bomb::InZone( tp, &site ) && site == pt, "a player 200 u from an info_bomb_target is in its zone" );
			UTIL_SetOrigin( pt, tp->pev->origin + Vector( 300, 0, 0 ));
			check( !tf_bomb::InZone( tp, &site ) && site == nullptr, "300 u away is out of the zone" );
			UTIL_SetOrigin( pt, tp->pev->origin + Vector( 180, 180, 0 ));	// 254.6 u
			check( tf_bomb::InZone( tp, &site ), "the zone distance is 3D / Euclidean (254.6 u is in)" );
			UTIL_Remove( pt );
			tp->m_tfBombZoneUntil = savedUntil;
		}
	}
	ALERT( at_console, "tf_test_bomb: %d passed, %d failed\n", passed, failed );
}
}
#endif
