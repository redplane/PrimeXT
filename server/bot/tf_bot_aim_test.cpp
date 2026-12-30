/*
tf_bot_aim_test.cpp - Tactical Force P15bb.3: the live checks of a bot's accuracy as a hit share (test build only)
tf_test_botaim <bot#> <target#> <stage> [args], every result a line "TFBOTAIMTEST stage=<s> ... ok|FAIL".
  place [dist] [crouch] [weapon <code>]   the bot (paused, standing) and the target (paused, still, facing the bot) on a clear line dist u apart (default 787 = 20 m;
                                          the bot's own spot first, then the map's spawns); crouch: the target ducks (wait ~1 s before ray); weapon: the bot holds that gun
  ray [n]                                 n (default 1000) deviated aim rays of the bot at the start (0 s on target) and when settled (aimIn), no shot fired (so no weapon cone
                                          and no sustained-fire drop); counts the rays that meet the target's body hitboxes (hit group 1-7); ok when both shares are within
                                          5 points of the table for the bot's difficulty and weapon
  fire start [dist]                       the bot shoots for real (the brain runs, the target is a god-mode enemy, ammo unlimited); fire stop ends it. The real hit share is read
                                          from the log: TFSHOT hit player hitgroup=N lines over TFSHOT fire lines (developer 2), the weapon's cone and the sustained drop included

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
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_perception.h"
#include "bot/tf_bot_aim.h"
#include <string.h>
#include <math.h>
#include <stdarg.h>

using namespace tf_bot;

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;

struct State
{
	int bot = 0, target = 0;
	bool crouch = false, placed = false;
	float dist = 0.0f;
} g;

void Line( const char *stage, bool ok, const char *fmt, ... )
{
	char buf[400];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	ALERT( at_console, "TFBOTAIMTEST stage=%s %s %s\n", stage, buf, ok ? "ok" : "FAIL" );
}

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

// the bot stands at botOrg: look for a floor spot dist u away (horizontally) with a clear line from the bot's eye to the target's head, chest and feet
bool FindTargetSpot( CBasePlayer *bot, CBasePlayer *tgt, const Vector &botOrg, float dist, Vector &org, float &yawToTarget )
{
	const Vector eye = botOrg + bot->pev->view_ofs;
	for( int k = 0; k < 72; k++ )
	{
		const float r = k * 5.0f / kRad2Deg;
		const Vector want = botOrg + Vector( cosf( r ), sinf( r ), 0 ) * dist;
		Vector o;
		if( !FloorSpot( want, tgt, o ))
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
		yawToTarget = r * kRad2Deg;
		return true;
	}
	return false;
}

void Face( CBasePlayer *pl, float yaw )
{
	CTfBot *tb = tf_bot_manager::Find( pl->entindex());
	if( tb )
		tb->SetView( yaw );
	pl->pev->angles = Vector( 0, yaw, 0 );
	pl->pev->v_angle = pl->pev->angles;
	pl->pev->fixangle = 1;
}

bool Place( CBasePlayer *bot, CBasePlayer *tgt, float dist, float &yaw, bool here )
{
	Vector org;
	if( here && FindTargetSpot( bot, tgt, bot->pev->origin, dist, org, yaw ))
	{
		UTIL_SetOrigin( tgt, org );
		return true;
	}
	// the map's spawns as the bot's spot
	static const char *const kSpawns[] = { "info_player_deathmatch", "info_player_start", "info_player_terrorist", "info_player_counterterrorist", "info_target" };
	for( int c = 0; c < 5; c++ )
	{
		edict_t *e = nullptr;
		while( !FNullEnt( e = FIND_ENTITY_BY_CLASSNAME( e, kSpawns[c] )))
		{
			Vector botOrg;
			if( !FloorSpot( e->v.origin, bot, botOrg ))
				continue;
			if( FindTargetSpot( bot, tgt, botOrg, dist, org, yaw ))
			{
				UTIL_SetOrigin( bot, botOrg );
				UTIL_SetOrigin( tgt, org );
				return true;
			}
		}
	}
	return false;
}

void Cmd_TestBotAim_f( void )
{
	if( CMD_ARGC() < 4 )
	{
		ALERT( at_console, "usage: tf_test_botaim <bot#> <target#> place [dist] [crouch] [weapon <code>] | ray [n] | fire start [dist] | fire stop\n" );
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
	const char *dn = Name( bb->Difficulty());

	if( !strcmp( stage, "place" ) || ( !strcmp( stage, "fire" ) && CMD_ARGC() > 4 && !strcmp( CMD_ARGV( 4 ), "start" )))
	{
		const bool fire = !strcmp( stage, "fire" );
		float dist = kAimRefRange;
		bool crouch = false, here = false, free = false;
		int mateSlot = 0;		// P15bb.5: free = the bot may walk (no pin); mate <bot#> = a paused teammate of the bot is put 60 u beside it (the spacing slide's cost on the hit share)
		const char *weapon = nullptr, *tweapon = nullptr;
		for( int i = 4; i < CMD_ARGC(); i++ )
		{
			if( !strcmp( CMD_ARGV( i ), "crouch" ))
				crouch = true;
			else if( !strcmp( CMD_ARGV( i ), "here" ))
				here = true;
			else if( !strcmp( CMD_ARGV( i ), "free" ))
				free = true;
			else if( !strcmp( CMD_ARGV( i ), "mate" ) && i + 1 < CMD_ARGC())
				mateSlot = atoi( CMD_ARGV( ++i ));
			else if( !strcmp( CMD_ARGV( i ), "weapon" ) && i + 1 < CMD_ARGC())
				weapon = CMD_ARGV( ++i );
			else if( !strcmp( CMD_ARGV( i ), "tweapon" ) && i + 1 < CMD_ARGC())
				tweapon = CMD_ARGV( ++i );
			else if( atof( CMD_ARGV( i )) > 0.0 )
				dist = (float)atof( CMD_ARGV( i ));
		}
		if( weapon )
		{
			const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindByCode( weapon );
			if( !we )
			{
				Line( "place", false, "no weapon %s", weapon );
				return;
			}
			bot->TF_GiveWeapon( *we );
			bot->SelectItem( we->classname, tf_weapon_switch::How::Instant );
		}
		if( !tweapon )
			tweapon = weapon;		// the target holds the same gun unless told otherwise (its pose and hit boxes depend on it)
		if( tweapon )
		{
			const tf_weapon_registry::WeaponEntry *te = tf_weapon_registry::FindByCode( tweapon );
			if( te )
			{
				tgt->TF_GiveWeapon( *te );
				tgt->SelectItem( te->classname, tf_weapon_switch::How::Instant );
			}
		}
		bb->ClearKnowledge();
		bb->SetPaused( !fire );
		bb->SetStand( !free );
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
			tb->SetDuck( crouch );
		}
		if( INDEXENT( 1 ) && !FNullEnt( INDEXENT( 1 )) && bot->entindex() != 1 && tgt->entindex() != 1 )
			INDEXENT( 1 )->v.flags |= FL_NOTARGET | FL_GODMODE;		// the host is no target of the pair
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
			if( i != bot->entindex() && i != tgt->entindex())
				if( CTfBot *ob = tf_bot_manager::Find( i ))
					ob->SetPaused( true );
		float yaw = 0.0f;
		if( !Place( bot, tgt, dist, yaw, here ))
		{
			Line( "place", false, "no clear line of %.0f u on this map", dist );
			return;
		}
		if( mateSlot > 0 )
		{
			CBasePlayer *mate = (CBasePlayer *)UTIL_PlayerByIndex( mateSlot );
			bool put = false;
			for( int k = 0; mate && !put && k < 8; k++ )
			{
				Vector mo;
				const float r = ( yaw + 90.0f + k * 45.0f ) / kRad2Deg;
				if( FloorSpot( bot->pev->origin + Vector( cosf( r ), sinf( r ), 0 ) * 60.0f, mate, mo ))
				{
					UTIL_SetOrigin( mate, mo );
					put = true;
				}
			}
			if( CTfBot *mb = mate ? tf_bot_manager::Find( mateSlot ) : nullptr )
				mb->SetPaused( true );
			if( mate )
				mate->pev->flags |= FL_NOTARGET | FL_GODMODE;
		}
		bot->pev->velocity = g_vecZero;
		tgt->pev->velocity = g_vecZero;
		Face( bot, yaw );
		Face( tgt, yaw + 180.0f );
		g.bot = bot->entindex();
		g.target = tgt->entindex();
		g.crouch = crouch;
		g.placed = true;
		g.dist = dist;
		if( fire )
		{
			bb->TestSetTarget( tgt->entindex(), gpGlobals->time );
			CVAR_SET_FLOAT( "tf_bot_unlimited_ammo", 1.0f );
		}
		CBasePlayerWeapon *w = bot->m_pActiveItem ? (CBasePlayerWeapon *)bot->m_pActiveItem->GetWeaponPtr() : nullptr;
		Line( fire ? "fire-start" : "place", true, "bot=%d target=%d difficulty=%s weapon=%s dist=%.0f crouch=%d hostile=%d", g.bot, g.target, dn, w ? STRING( w->pev->classname ) : "none", ( tgt->pev->origin - bot->pev->origin ).Length(), crouch ? 1 : 0, tf_bot_perception::IsHostile( bot, tgt ) ? 1 : 0 );
		return;
	}
	if( !strcmp( stage, "fire" ))
	{
		bb->SetPaused( true );
		Line( "fire-stop", true, "bot=%d difficulty=%s", bot->entindex(), dn );
		return;
	}
	if( !strcmp( stage, "ray" ))
	{
		if( !g.placed || g.bot != bot->entindex() || g.target != tgt->entindex())
		{
			Line( "ray", false, "run place first" );
			return;
		}
		const int n = CMD_ARGC() > 4 ? atoi( CMD_ARGV( 4 )) : 1000;
		const int wid = bot->m_pActiveItem ? bot->m_pActiveItem->iWeaponID() : 0;
		const bool crouched = ( tgt->pev->flags & FL_DUCKING ) != 0;
		const Vector eye = bot->EyePosition();
		const Vector centre = tgt->pev->origin + ( tgt->pev->mins + tgt->pev->maxs ) * 0.5f;
		const float dist = ( centre - eye ).Length();
		const Vec3 axis = { ( centre.x - eye.x ) / dist, ( centre.y - eye.y ) / dist, ( centre.z - eye.z ) / dist };
		const AccuracyRange rng = BotAccuracyRange( bb->Difficulty(), wid );
		float share[2] = { 0, 0 }, box[2] = { 0, 0 }, acc[2] = { 0, 0 };
		for( int phase = 0; phase < 2; phase++ )
		{
			acc[phase] = BotAimAccuracy( bb->Difficulty(), wid, phase == 0 ? 0.0f : RowFor( bb->Difficulty()).aimIn );
			int hits = 0, boxes = 0;
			for( int i = 0; i < n; i++ )
			{
				const float rollA = ( i + 0.5f ) / n, rollB = fmodf( i * 0.6180339887f, 1.0f );
				const Vec3 d = BotAimDirection( axis, acc[phase], crouched, rollA, rollB );
				TraceResult tr;
				const Vector dir( d.x, d.y, d.z );
				UTIL_TraceLine( eye, eye + dir * ( dist * 1.6f ), dont_ignore_monsters, bot->edict(), &tr );
				if( tr.pHit == tgt->edict())
				{
					boxes++;
					if( tr.iHitgroup >= 1 && tr.iHitgroup <= 7 )
						hits++;
				}
			}
			share[phase] = 100.0f * hits / n;
			box[phase] = 100.0f * boxes / n;
		}
		TraceResult ctr;
		UTIL_TraceLine( eye, eye + Vector( axis.x, axis.y, axis.z ) * ( dist * 1.6f ), dont_ignore_monsters, bot->edict(), &ctr );
		ALERT( at_console, "TFBOTAIMTEST centre hit=%d hitgroup=%d frac=%.3f tgt-origin=%.0f,%.0f,%.0f flags=%x seq=%d gait=%d vel=%.0f bot-origin=%.0f,%.0f,%.0f\n", ctr.pHit == tgt->edict() ? 1 : 0, ctr.iHitgroup, ctr.flFraction, tgt->pev->origin.x, tgt->pev->origin.y, tgt->pev->origin.z, tgt->pev->flags, tgt->pev->sequence, tgt->pev->gaitsequence, tgt->pev->velocity.Length(), bot->pev->origin.x, bot->pev->origin.y, bot->pev->origin.z );
		const bool ok = fabsf( share[0] - rng.low ) <= 5.0f && fabsf( share[1] - rng.high ) <= 5.0f;
		CBasePlayerWeapon *w = bot->m_pActiveItem ? (CBasePlayerWeapon *)bot->m_pActiveItem->GetWeaponPtr() : nullptr;
		Line( "ray", ok, "difficulty=%s weapon=%s dist=%.0f crouch=%d n=%d acc-low=%.0f acc-high=%.0f cone-low=%.2f cone-high=%.2f share-low=%.1f share-high=%.1f any-hit-low=%.1f any-hit-high=%.1f expected=%.0f-%.0f",
			dn, w ? STRING( w->pev->classname ) : "none", dist, crouched ? 1 : 0, n, acc[0], acc[1], BotAimConeDeg( acc[0], crouched ), BotAimConeDeg( acc[1], crouched ), share[0], share[1], box[0], box[1], rng.low, rng.high );
		return;
	}
	if( !strcmp( stage, "ghost" ))
	{
		// ghost [n]: the P15cl.2 live check. n rays (default 400) through the real AimShot at the placed target, settled on it (long time on target), once as a plain target, once as
		// a ghost of a Ghost match shot by a Special Force bot with the cut off (tf_dev_ghost_hitcut 0) and once with it on; ok when cut-on is between 0.55 and 0.90 x cut-off (the wanted 0.70 +- the model error: the model is a rectangle, the real hit boxes are not, and the real share of one cone varies by about 20 points with the target's placement and pose at 3 to 5 m)
		// and the plain share is the same with the cvar at 0 and 1 (nothing else changes). Hits counted on the body hit groups 1-7 like the ray stage.
		if( !g.placed || g.bot != bot->entindex() || g.target != tgt->entindex())
		{
			Line( "ghost", false, "run place first" );
			return;
		}
		const int n = CMD_ARGC() > 4 ? atoi( CMD_ARGV( 4 )) : 400;
		const bool crouched = ( tgt->pev->flags & FL_DUCKING ) != 0;
		const Vector eye = bot->EyePosition();
		const Vector centre = tgt->pev->origin + ( tgt->pev->mins + tgt->pev->maxs ) * 0.5f;
		const float dist = ( centre - eye ).Length();
		const Vec3 axis = { ( centre.x - eye.x ) / dist, ( centre.y - eye.y ) / dist, ( centre.z - eye.z ) / dist };
		float share[4] = { 0, 0, 0, 0 }, cone[4] = { 0, 0, 0, 0 };
		// 0 plain cut on, 1 plain cut off, 2 ghost cut off, 3 ghost cut on
		for( int mode = 0; mode < 4; mode++ )
		{
			CVAR_SET_FLOAT( "tf_dev_ghost_hitcut", ( mode == 1 || mode == 2 ) ? 0.0f : 1.0f );
			bb->TestForceGhostAim( mode >= 2 );
			int hits = 0;
			for( int i = 0; i < n; i++ )
			{
				const float rollA = ( i + 0.5f ) / n, rollB = fmodf( i * 0.6180339887f, 1.0f );
				float acc = 0.0f, cn = 0.0f;
				const Vec3 d = bb->TestAimShot( bot, tgt->entindex(), axis, dist, 1000.0f, rollA, rollB, acc, cn );
				cone[mode] = cn;
				TraceResult tr;
				UTIL_TraceLine( eye, eye + Vector( d.x, d.y, d.z ) * ( dist * 1.6f ), dont_ignore_monsters, bot->edict(), &tr );
				if( tr.pHit == tgt->edict() && tr.iHitgroup >= 1 && tr.iHitgroup <= 7 )
					hits++;
			}
			share[mode] = 100.0f * hits / n;
		}
		bb->TestForceGhostAim( false );
		CVAR_SET_FLOAT( "tf_dev_ghost_hitcut", 1.0f );
		const bool ok = share[3] >= 0.55f * share[2] && share[3] <= 0.90f * share[2] && fabsf( share[0] - share[1] ) < 0.01f && share[2] > 0.0f;
		Line( "ghost", ok, "difficulty=%s dist=%.0f m=%.1f crouch=%d n=%d plain=%.1f ghost-cut-off=%.1f ghost-cut-on=%.1f wanted=%.1f ratio=%.2f cone-cut-off=%.2f cone-cut-on=%.2f plain-cut-cvar-off=%.1f",
			dn, dist, dist / 39.37f, crouched ? 1 : 0, n, share[0], share[2], share[3], 0.70f * share[2], share[2] > 0.0f ? share[3] / share[2] : 0.0f, cone[2], cone[3], share[1] );
		return;
	}
	if( !strcmp( stage, "ident" ))
	{
		// ident <0|1>: 1 = ModelAccuracy is the identity (rayacc then measures the real share against the rectangle model accuracy, the table's own axis); 0 = the table
		g_modelAccuracyIdentity = CMD_ARGC() > 4 && atoi( CMD_ARGV( 4 )) != 0;
		Line( "ident", true, "model accuracy identity=%d", g_modelAccuracyIdentity ? 1 : 0 );
		return;
	}
	if( !strcmp( stage, "rayacc" ))
	{
		// rayacc <n> <p1> <p2> ...: the share of n rays for each accuracy p (percent), on the placed target; one line "TFBOTAIMRAYACC"
		if( !g.placed )
		{
			Line( "rayacc", false, "run place first" );
			return;
		}
		const int n = CMD_ARGC() > 4 ? atoi( CMD_ARGV( 4 )) : 1000;
		const bool crouched = ( tgt->pev->flags & FL_DUCKING ) != 0;
		const Vector eye = bot->EyePosition();
		const Vector centre = tgt->pev->origin + ( tgt->pev->mins + tgt->pev->maxs ) * 0.5f;
		const float dist = ( centre - eye ).Length();
		const Vec3 axis = { ( centre.x - eye.x ) / dist, ( centre.y - eye.y ) / dist, ( centre.z - eye.z ) / dist };
		char out[400] = "";
		for( int a = 5; a < CMD_ARGC(); a++ )
		{
			const float p = (float)atof( CMD_ARGV( a ));
			int hits = 0;
			for( int i = 0; i < n; i++ )
			{
				const Vec3 d = BotAimDirection( axis, p, crouched, ( i + 0.5f ) / n, fmodf( i * 0.6180339887f, 1.0f ));
				TraceResult tr;
				UTIL_TraceLine( eye, eye + Vector( d.x, d.y, d.z ) * ( dist * 1.6f ), dont_ignore_monsters, bot->edict(), &tr );
				if( tr.pHit == tgt->edict() && tr.iHitgroup >= 1 && tr.iHitgroup <= 7 )
					hits++;
			}
			char one[40];
			snprintf( one, sizeof( one ), " %.0f=%.1f", p, 100.0f * hits / n );
			strncat( out, one, sizeof( out ) - strlen( out ) - 1 );
		}
		ALERT( at_console, "TFBOTAIMRAYACC crouch=%d dist=%.0f%s\n", crouched ? 1 : 0, dist, out );
		return;
	}
	if( !strcmp( stage, "sil" ))
	{
		// the silhouette the target's hit groups 1-7 make as seen from the bot: width (u) per height row, plus the area (u^2) and the extents; for the model rectangle (D6)
		const Vector eye = bot->EyePosition();
		const Vector centre = tgt->pev->origin + ( tgt->pev->mins + tgt->pev->maxs ) * 0.5f;
		Vector fwd = ( centre - eye ).Normalize();
		const Vector up0( 0, 0, 1 );
		Vector right = CrossProduct( fwd, up0 ).Normalize();
		const Vector up = CrossProduct( right, fwd ).Normalize();
		const float dist = ( centre - eye ).Length();
		float area = 0.0f, minY = 999.0f, maxY = -999.0f, minZ = 999.0f, maxZ = -999.0f;
		for( float z = -44.0f; z <= 44.0f; z += 2.0f )
		{
			float row = 0.0f, lo = 999.0f, hi = -999.0f;
			for( float y = -34.0f; y <= 34.0f; y += 1.0f )
			{
				TraceResult tr;
				const Vector p = centre + right * y + up * z;
				UTIL_TraceLine( eye, eye + ( p - eye ) * 1.6f, dont_ignore_monsters, bot->edict(), &tr );
				if( tr.pHit == tgt->edict() && tr.iHitgroup >= 1 && tr.iHitgroup <= 7 )
				{
					row += 1.0f;
					lo = fminf( lo, y );
					hi = fmaxf( hi, y );
				}
			}
			area += row * 2.0f;
			if( row > 0.0f )
			{
				minY = fminf( minY, lo ); maxY = fmaxf( maxY, hi ); minZ = fminf( minZ, z ); maxZ = fmaxf( maxZ, z );
			}
			ALERT( at_console, "TFBOTAIMSIL z=%.0f width=%.0f y=%.0f..%.0f\n", z, row, lo, hi );
		}
		for( float z = 8.0f; z >= -8.0f; z -= 2.0f )
		{
			char rowc[40] = "";
			for( float y = -10.0f; y <= 10.0f; y += 2.0f )
			{
				TraceResult tr;
				const Vector p = centre + right * y + up * z;
				UTIL_TraceLine( eye, eye + ( p - eye ) * 1.6f, dont_ignore_monsters, bot->edict(), &tr );
				char one[4] = { tr.pHit == tgt->edict() ? (char)( '0' + tr.iHitgroup ) : '.', ' ', 0, 0 };
				strncat( rowc, one, sizeof( rowc ) - strlen( rowc ) - 1 );
			}
			ALERT( at_console, "TFBOTAIMNEAR z=%+.0f %s\n", z, rowc );
		}
		Line( "sil", true, "dist=%.0f crouch=%d area=%.0f y=%.0f..%.0f z=%.0f..%.0f", dist, ( tgt->pev->flags & FL_DUCKING ) ? 1 : 0, area, minY, maxY, minZ, maxZ );
		return;
	}
	ALERT( at_console, "tf_test_botaim: unknown stage %s\n", stage );
}
}

void TF_Bot_RegisterAimTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_botaim", Cmd_TestBotAim_f );
}
#endif // TF_DEV_TESTS
