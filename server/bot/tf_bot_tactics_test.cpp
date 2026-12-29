/*
tf_bot_tactics_test.cpp - Tactical Force P15cf.4: the live checks of the weapon tactics (test build only)
tf_test_bottactics <bot#> <target#> <stage> [args], every result a line "TFBOTTACTICSTEST stage=<s> ... ok|FAIL" and a summary line:
  setup <weapon code> <meters> [air] [stand]   the bot holds only that gun and the knife (given, selected, unlimited ammo, free to walk; stand: it never walks), the god-mode target stands still on a clear line that far
                                       away (the bot's own spot first, then the map's spawns); air: the target hangs 10 m up on a clear line (no route to him)
  place <meters>                       moves the target to that distance from where the bot stands now (a band change)
  reset                                clears the counters of the bot's tactics
  hide <seconds>                       P15ct.1: the target is out of sight (notarget) for that long, then visible again: the between-contacts moment where the bot switches the fire mode
  check nohold                         P15ct.1: ok when the bot fired at once in the mode its weapon had (fires > 0) and pressed no mode switch while the target was in sight (presses == 0)
  check mode <semi|auto|burst>         ok when the weapon is in that mode and the bot fired in it (after a hide of at least 1 s the bot switched between the contacts and fired in the new mode)
  check zoom                           ok when the bot fired, always zoomed (a scoped gun)
  check hip                            ok when the bot fired, never zoomed
  check close <meters>                 ok when the bot ended within that distance of the target after a cover hop or a rush
  check stuck                          ok when the bot gave the approach up (move=stuck) and fired from where it was
  cam [back] [up] [side]               the host (slot 1, noclip) stands behind and beside the bot looking along its line to the target, for the screenshots
  status                               prints the tactics state
Summary: "TFBOTTACTICSTEST summary pass=<n> fail=<n>" after every check.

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
#include "gamerules.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_trigger_mode.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_perception.h"
#include <string.h>
#include <math.h>
#include <stdarg.h>

using namespace tf_bot;

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;
int g_pass = 0, g_fail = 0;

void Line( const char *stage, bool ok, const char *fmt, ... )
{
	char buf[400];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	ALERT( at_console, "TFBOTTACTICSTEST stage=%s %s %s\n", stage, buf, ok ? "ok" : "FAIL" );
	if( ok )
		g_pass++;
	else
		g_fail++;
	ALERT( at_console, "TFBOTTACTICSTEST summary pass=%d fail=%d\n", g_pass, g_fail );
}

float g_hideUntil = 0.0f;
int g_hideEnt = 0, g_hideBot = 0;
Vector g_setupTgt = Vector( 0, 0, 0 ), g_setupBot = Vector( 0, 0, 0 );		// where the last setup put the two (hide gives them back there: the fight drifts)

bool FloorSpot( const Vector &spot, CBasePlayer *who, Vector &org )
{
	TraceResult tr;
	UTIL_TraceLine( spot + Vector( 0, 0, 40 ), spot - Vector( 0, 0, 120 ), ignore_monsters, nullptr, &tr );
	if( tr.flFraction >= 1.0f || tr.fStartSolid )
		return false;
	org = Vector( spot.x, spot.y, tr.vecEndPos.z + 36.0f + 1.0f );
	UTIL_TraceHull( org, org, ignore_monsters, human_hull, who->edict(), &tr );
	return !( tr.fStartSolid || tr.fAllSolid );
}

// a floor spot dist u from the bot (horizontally; air: dist is the 3D distance, the spot hangs up) with a clear line from the bot's eye to the target's body
bool FindTargetSpot( CBasePlayer *bot, CBasePlayer *tgt, const Vector &botOrg, float dist, bool air, Vector &org, float &yaw )
{
	const Vector eye = botOrg + bot->pev->view_ofs;
	const float up = air ? 250.0f : 0.0f;
	const float flat = air ? sqrtf( fmaxf( dist * dist - up * up, 100.0f * 100.0f )) : dist;
	for( int k = 0; k < 72; k++ )
	{
		const float r = k * 5.0f / kRad2Deg;
		Vector o;
		if( air )
			o = botOrg + Vector( cosf( r ) * flat, sinf( r ) * flat, up );
		else if( !FloorSpot( botOrg + Vector( cosf( r ), sinf( r ), 0 ) * flat, tgt, o ))
			continue;
		bool clear = true;
		const float zs[3] = { 28.0f, 0.0f, -30.0f };
		for( int z = 0; z < 3 && clear; z++ )
		{
			TraceResult tr;
			UTIL_TraceLine( eye, o + Vector( 0, 0, zs[z] ), dont_ignore_monsters, bot->edict(), &tr );
			if( tr.pHit && tr.pHit != tgt->edict() && tr.flFraction < 1.0f && CBaseEntity::Instance( tr.pHit ) && CBaseEntity::Instance( tr.pHit )->IsPlayer())
				clear = false;
			else
				clear = tr.flFraction >= 1.0f;
		}
		if( !clear )
			continue;
		org = o;
		yaw = r * kRad2Deg;
		return true;
	}
	return false;
}

bool Place( CBasePlayer *bot, CBasePlayer *tgt, float dist, bool air, bool here, float &yaw )
{
	Vector org;
	if( here && FindTargetSpot( bot, tgt, bot->pev->origin, dist, air, org, yaw ))
	{
		UTIL_SetOrigin( tgt, org );
		return true;
	}
	static const char *const kSpawns[] = { "info_player_deathmatch", "info_player_start", "info_player_terrorist", "info_player_counterterrorist", "info_target" };
	for( int c = 0; c < 5; c++ )
	{
		edict_t *e = nullptr;
		while( !FNullEnt( e = FIND_ENTITY_BY_CLASSNAME( e, kSpawns[c] )))
		{
			Vector botOrg;
			if( !FloorSpot( e->v.origin, bot, botOrg ))
				continue;
			if( FindTargetSpot( bot, tgt, botOrg, dist, air, org, yaw ))
			{
				UTIL_SetOrigin( bot, botOrg );
				UTIL_SetOrigin( tgt, org );
				return true;
			}
		}
	}
	return false;
}

// a full magazine and a reserve for the gun in hand (the check windows are long: the bot must not leave the fight to reload or switch to the knife)
void Refill( CBasePlayer *bot )
{
	CBasePlayerWeapon *w = bot->m_pActiveItem ? (CBasePlayerWeapon *)bot->m_pActiveItem->GetWeaponPtr() : nullptr;
	if( !w || !w->m_pWeaponContext || w->iMaxClip() <= 0 )
		return;
	w->m_pWeaponContext->m_iClip = w->iMaxClip();
	const int ai = w->PrimaryAmmoIndex();
	if( ai >= 0 )
		bot->m_rgAmmo[ai] = 90;
}

const char *ModeName( int m )
{
	return m == tf_trigger::kSemi ? "semi" : m == tf_trigger::kFullAuto ? "auto" : m == tf_trigger::kBurst ? "burst" : "none";
}

// the setup of the gun test: the bot holds only `we` and the knife, the target stands still on a clear line `dist` u away (stand: the bot never walks); false when no spot has the line
bool DoSetup( CBasePlayer *bot, CBasePlayer *tgt, CTfBot *bb, CTfBot *tb, const tf_weapon_registry::WeaponEntry *we, float dist, bool air, bool stand )
{
	bot->RemoveAllItems( FALSE );		// only the gun under test (and the knife): the bot's own weapon choice must not swap it for another
	if( const tf_weapon_registry::WeaponEntry *kn = tf_weapon_registry::FindByCode( "knife" ))
		bot->TF_GiveWeapon( *kn );
	bot->TF_GiveWeapon( *we );
	bot->SelectItem( we->classname, tf_weapon_switch::How::Instant );
	bb->ClearKnowledge();
	bb->SetPaused( false );
	bb->SetStand( stand );
	bb->SetDuck( false );
	bot->pev->health = 1000.0f;
	bot->pev->flags |= FL_GODMODE;
	tgt->pev->health = 1000.0f;
	tgt->pev->flags |= FL_GODMODE;
	tgt->pev->flags &= ~FL_NOTARGET;
	if( tb )
	{
		tb->ClearKnowledge();
		tb->SetPaused( true );
		tb->SetStand( true );
	}
	if( INDEXENT( 1 ) && !FNullEnt( INDEXENT( 1 )) && bot->entindex() != 1 && tgt->entindex() != 1 )
		INDEXENT( 1 )->v.flags |= FL_NOTARGET | FL_GODMODE;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
		if( i != bot->entindex() && i != tgt->entindex())
			if( CTfBot *ob = tf_bot_manager::Find( i ))
				ob->SetPaused( true );
	float yaw = 0.0f;
	if( !Place( bot, tgt, dist, air, false, yaw ))
	{
		Line( "setup", false, "no clear line of %.0f u on this map", dist );
		return false;
	}
	if( air )
	{
		tgt->pev->movetype = MOVETYPE_NOCLIP;
		tgt->pev->flags &= ~FL_ONGROUND;
	}
	Refill( bot );
	g_setupTgt = tgt->pev->origin;
	g_setupBot = bot->pev->origin;
	bot->pev->velocity = g_vecZero;
	tgt->pev->velocity = g_vecZero;
	bb->SetView( yaw );
	bot->pev->angles = Vector( 0, yaw, 0 );
	bot->pev->v_angle = bot->pev->angles;
	bot->pev->fixangle = 1;
	CVAR_SET_FLOAT( "tf_bot_unlimited_ammo", 1.0f );
	bb->TestResetTactics();
	Line( "setup", true, "bot=%d target=%d weapon=%s dist=%.1fm air=%d hostile=%d", bot->entindex(), tgt->entindex(), we->classname, ( tgt->pev->origin - bot->pev->origin ).Length() / kUnitsPerMeter, air ? 1 : 0, tf_bot_perception::IsHostile( bot, tgt ) ? 1 : 0 );
	return true;
}

void Cmd_TestBotTactics_f( void )
{
	if( CMD_ARGC() < 4 )
	{
		ALERT( at_console, "usage: tf_test_bottactics <bot#> <target#> setup <code> <m> [air] [stand] | place <m> | reset | hide <s> | check nohold | check mode <semi|auto|burst> | check zoom | check hip | check close <m> | check stuck | status\n" );
		return;
	}
	CBasePlayer *bot = (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 1 )));
	CBasePlayer *tgt = (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 2 )));
	CTfBot *bb = bot ? tf_bot_manager::Find( bot->entindex()) : nullptr;
	if( !bb || !tgt || !bot->IsAlive() || !tgt->IsAlive() || bot == tgt )
	{
		Line( "args", false, "no living bot %s or target %s", CMD_ARGV( 1 ), CMD_ARGV( 2 ));
		return;
	}
	CTfBot *tb = tf_bot_manager::Find( tgt->entindex());
	const char *stage = CMD_ARGV( 3 );
	const CTfBot::TacticsNow &t = bb->Tactics();
	const float distM = ( tgt->pev->origin - bot->pev->origin ).Length() / kUnitsPerMeter;

	if( !strcmp( stage, "setup" ) && CMD_ARGC() >= 6 )
	{
		const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindByCode( CMD_ARGV( 4 ));
		if( !we )
		{
			Line( "setup", false, "no weapon %s", CMD_ARGV( 4 ));
			return;
		}
		const float dist = (float)atof( CMD_ARGV( 5 )) * kUnitsPerMeter;
		const bool air = CMD_ARGC() > 6 && ( !strcmp( CMD_ARGV( 6 ), "air" ) || ( CMD_ARGC() > 7 && !strcmp( CMD_ARGV( 7 ), "air" )));
		const bool stand = CMD_ARGC() > 6 && ( !strcmp( CMD_ARGV( 6 ), "stand" ) || ( CMD_ARGC() > 7 && !strcmp( CMD_ARGV( 7 ), "stand" )));
		DoSetup( bot, tgt, bb, tb, we, dist, air, stand );
		return;
	}
	if( !strcmp( stage, "hide" ) && CMD_ARGC() >= 5 )
	{
		const float secs = (float)atof( CMD_ARGV( 4 ));
		tgt->pev->flags |= FL_NOTARGET;
		g_hideEnt = tgt->entindex();
		g_hideBot = bot->entindex();
		g_hideUntil = gpGlobals->time + secs;
		bb->TestResetTactics();		// the counters of the next window start here
		Line( "hide", true, "target %d hidden for %.1f s", tgt->entindex(), secs );
		return;
	}
	if( !strcmp( stage, "place" ) && CMD_ARGC() >= 5 )
	{
		float yaw = 0.0f;
		const bool ok = Place( bot, tgt, (float)atof( CMD_ARGV( 4 )) * kUnitsPerMeter, false, true, yaw );
		tgt->pev->velocity = g_vecZero;
		Refill( bot );
		Line( "place", ok, "dist=%.1fm", ( tgt->pev->origin - bot->pev->origin ).Length() / kUnitsPerMeter );
		return;
	}
	if( !strcmp( stage, "cam" ))
	{
		CBasePlayer *host = (CBasePlayer *)UTIL_PlayerByIndex( 1 );
		if( !host || host == bot || host == tgt )
		{
			Line( "cam", false, "no host" );
			return;
		}
		const float back = CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 170.0f, up = CMD_ARGC() > 5 ? (float)atof( CMD_ARGV( 5 )) : 50.0f, side = CMD_ARGC() > 6 ? (float)atof( CMD_ARGV( 6 )) : 60.0f;
		Vector f = tgt->pev->origin - bot->pev->origin;
		f.z = 0.0f;
		f = f.Length() > 1.0f ? f * ( 1.0f / f.Length()) : Vector( 1, 0, 0 );
		const Vector right( f.y, -f.x, 0.0f );
		host->pev->movetype = MOVETYPE_NOCLIP;
		host->pev->solid = SOLID_NOT;
		host->pev->flags |= FL_GODMODE | FL_NOTARGET;
		const Vector at = bot->pev->origin - f * back + right * side + Vector( 0, 0, up );
		UTIL_SetOrigin( host, at );
		host->pev->velocity = g_vecZero;
		const Vector look = bot->pev->origin + f * 120.0f - at;
		Vector ang;
		VEC_TO_ANGLES( look, ang );
		host->pev->angles = Vector( -ang.x, ang.y, 0 );
		host->pev->v_angle = host->pev->angles;
		host->pev->fixangle = 1;
		Line( "cam", true, "host behind bot %d", bot->entindex());
		return;
	}
	if( !strcmp( stage, "reset" ))
	{
		bb->TestResetTactics();
		Refill( bot );
		Line( "reset", true, "counters cleared" );
		return;
	}
	if( !strcmp( stage, "status" ))
	{
		ALERT( at_console, "TFBOTTACTICSTEST status kind=%s band=%s mode=%s want=%s zoomWant=%d move=%s dist=%.1fm fires=%d zoomed=%d hip=%d semi=%d auto=%d burst=%d hops=%d rush=%d cover=%d stuck=%d presses=%d switches=%d gaveUp=%d\n",
			KindName( t.kind ), BandName( t.band ), ModeName( t.curMode ), ModeName( t.wantMode ), t.zoomWant, t.moveName, distM, t.fires, t.firesZoomed, t.firesUnzoomed, t.firesSemi, t.firesAuto, t.firesBurst, t.hops, t.rushTicks, t.coverTicks, t.stuckEnts, t.presses, t.switches, t.gaveUp );
		return;
	}
	if( !strcmp( stage, "check" ) && CMD_ARGC() >= 5 )
	{
		const char *what = CMD_ARGV( 4 );
		if( !strcmp( what, "nohold" ))
		{
			Line( "nohold", t.fires > 0 && t.presses == 0, "mode=%s band=%s fired=%d presses=%d dist=%.1fm", ModeName( t.curMode ), BandName( t.band ), t.fires, t.presses, distM );
			return;
		}
		if( !strcmp( what, "mode" ) && CMD_ARGC() >= 6 )
		{
			const char *e = CMD_ARGV( 5 );
			const int want = !strcmp( e, "semi" ) ? tf_trigger::kSemi : !strcmp( e, "burst" ) ? tf_trigger::kBurst : tf_trigger::kFullAuto;
			const int fired = want == tf_trigger::kSemi ? t.firesSemi : want == tf_trigger::kBurst ? t.firesBurst : t.firesAuto;
			Line( "mode", t.curMode == want && fired > 0, "expect=%s mode=%s band=%s fired=%d presses=%d switches=%d dist=%.1fm", e, ModeName( t.curMode ), BandName( t.band ), fired, t.presses, t.switches, distM );
			return;
		}
		if( !strcmp( what, "zoom" ))
		{
			Line( "zoom", t.fires > 0 && t.firesUnzoomed == 0 && t.firesZoomed > 0, "band=%s fires=%d zoomed=%d hip=%d dist=%.1fm", BandName( t.band ), t.fires, t.firesZoomed, t.firesUnzoomed, distM );
			return;
		}
		if( !strcmp( what, "hip" ))
		{
			Line( "hip", t.fires > 0 && t.firesZoomed == 0, "band=%s fires=%d zoomed=%d hip=%d dist=%.1fm", BandName( t.band ), t.fires, t.firesZoomed, t.firesUnzoomed, distM );
			return;
		}
		if( !strcmp( what, "close" ) && CMD_ARGC() >= 6 )
		{
			const float m = (float)atof( CMD_ARGV( 5 ));
			Line( "close", distM <= m && ( t.hops + t.rushTicks ) > 0, "dist=%.1fm limit=%.1fm hops=%d coverTicks=%d rushTicks=%d fires=%d", distM, m, t.hops, t.coverTicks, t.rushTicks, t.fires );
			return;
		}
		if( !strcmp( what, "stuck" ))
		{
			Line( "stuck", t.stuckEnts > 0 && t.fires > 0, "stuck=%d fires=%d dist=%.1fm move=%s", t.stuckEnts, t.fires, distM, t.moveName );
			return;
		}
	}
	ALERT( at_console, "tf_test_bottactics: unknown stage %s\n", stage );
}
}

bool TF_Bot_TacticsSetup( int botIdx, int tgtIdx, const char *code, float meters, bool stand )
{
	CBasePlayer *bot = (CBasePlayer *)UTIL_PlayerByIndex( botIdx );
	CBasePlayer *tgt = (CBasePlayer *)UTIL_PlayerByIndex( tgtIdx );
	CTfBot *bb = bot ? tf_bot_manager::Find( bot->entindex()) : nullptr;
	const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindByCode( code );
	if( !bb || !tgt || !we || bot == tgt || !bot->IsAlive() || !tgt->IsAlive())
		return false;
	return DoSetup( bot, tgt, bb, tf_bot_manager::Find( tgt->entindex()), we, meters * kUnitsPerMeter, false, stand );
}

void TF_Bot_TacticsTestFrame( float now )
{
	if( g_hideEnt > 0 && now >= g_hideUntil )
	{
		CBaseEntity *e = UTIL_PlayerByIndex( g_hideEnt ), *bt = UTIL_PlayerByIndex( g_hideBot );
		if( e && bt )
		{
			UTIL_SetOrigin( e, g_setupTgt );		// back where the setup put them (the fight drifts), the bot's view on him
			UTIL_SetOrigin( bt, g_setupBot );
			e->pev->velocity = g_vecZero;
			bt->pev->velocity = g_vecZero;
		}
		if( e )
			e->pev->flags &= ~FL_NOTARGET;
		g_hideEnt = 0;
	}
}

void TF_Bot_RegisterTacticsTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_bottactics", Cmd_TestBotTactics_f );
}
#endif // TF_DEV_TESTS
