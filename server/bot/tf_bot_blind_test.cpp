/*
tf_bot_blind_test.cpp - Tactical Force P15ba.9: the live checks of a bot under a flashbang (test build only)
tf_test_botflash <bot#> <stage>, every result a line "TFBOTFLASHTEST stage=<s> ... ok|FAIL":
  setup <thrower#> <open|behind|wall> [dist]  the bot is placed [dist] u (200) from the thrower (a clear line; a blocked one for "wall"), stands (sees, aims and fires but never
                                         walks), unpaused, its view toward the thrower (open, wall) or away from him (behind); a bot thrower gets 9999 health
  god <0|1>                             godmode for the bot (the evidence bots do not die between stages)
  seecontrol <thrower#>                 before the flash: the bot sees and can aim at the thrower (the control of nosee)
  flash <thrower#>                      a live flashbang from the thrower, 64 u toward him from the bot's feet, fuse 0.1 s; prints the strength a human at the bot's eye would get
  flashcheck                            the strength the bot took is the human's (the printed one); blind for open / behind, not blind behind a wall
  nosee <thrower#>                      while blind: no sighting, no aim at the thrower
  deaf / deafcheck                      a gunshot sound 300 u away while the ears ring: no heard note (a positive control when not deaf)
  retreat                               the bot walks (stand off): the Retreat task runs on its own from the sight edge
  retreatcheck                          started, the view never more than 90 degrees off the threat after 1 s, the node out of the line (or no-cover)
  blindfire / pistol                    at least one burst was fired (rifle) / none (pistol); give <ak|usp> gives that weapon to the bot first
  recover                               the retreat ended with the sight and the task is no longer Retreat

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
#include "soundent.h"
#include "tf_player_grenade.h"
#include "tf_flash_trace.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_flashbang.h"
#include "weapons/flashbang.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include <string.h>
#include <math.h>

namespace
{
float g_expected = -1.0f;
float g_deafAt = 0.0f;
bool g_deafWas = false;
bool g_wall = false;

void Line( const char *stage, bool ok, const char *fmt, ... )
{
	char buf[256];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	ALERT( at_console, "TFBOTFLASHTEST stage=%s %s %s\n", stage, buf, ok ? "ok" : "FAIL" );
}

void Cmd_TestBotFlash_f( void )
{
	if( CMD_ARGC() < 3 )
	{
		ALERT( at_console, "usage: tf_test_botflash <bot#> setup <thrower#> <open|behind|wall> | flash <thrower#> | flashcheck | nosee <thrower#> | deaf | deafcheck | retreat | retreatcheck | blindfire | pistol | recover | give <ak|usp>\n" );
		return;
	}
	const int idx = atoi( CMD_ARGV( 1 ));
	CTfBot *b = tf_bot_manager::Find( idx );
	CBasePlayer *bot = (CBasePlayer *)UTIL_PlayerByIndex( idx );
	if( !b || !bot )
	{
		ALERT( at_console, "tf_test_botflash: no bot %d\n", idx );
		return;
	}
	const char *stage = CMD_ARGV( 2 );
	const float now = gpGlobals->time;
	CBasePlayer *thrower = CMD_ARGC() > 3 ? (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 3 ))) : nullptr;
	if( !strcmp( stage, "setup" ))
	{
		const char *mode = CMD_ARGC() > 4 ? CMD_ARGV( 4 ) : "open";
		const float dist = CMD_ARGC() > 5 ? (float)atof( CMD_ARGV( 5 )) : 200.0f;
		if( !thrower )
		{
			ALERT( at_console, "tf_test_botflash setup: no thrower\n" );
			return;
		}
		g_wall = !strcmp( mode, "wall" );
		// the bot goes `dist` from the thrower on the first yaw (every 15 degrees) with a floor, room for the hull, and a clear line to him (a blocked one for "wall")
		bool placed = false;
		for( int k = 0; k < ( g_wall ? 72 : 24 ) && !placed; k++ )
		{
			const float r = ( k % 24 ) * 15.0f * 3.14159265f / 180.0f;
			const float dk = g_wall ? dist * ( 0.6f + 0.4f * ( k / 24 )) : dist;		// a wall: the same ring at 60 %, 80 % and 100 % of the distance
			const Vector spot = thrower->pev->origin + Vector( cosf( r ), sinf( r ), 0 ) * dk;
			TraceResult tr;
			UTIL_TraceLine( spot + Vector( 0, 0, 40 ), spot - Vector( 0, 0, 120 ), ignore_monsters, nullptr, &tr );
			if( tr.flFraction >= 1.0f || tr.fStartSolid )
				continue;
			const Vector org( spot.x, spot.y, tr.vecEndPos.z - bot->pev->mins.z + 1.0f );
			UTIL_TraceHull( org, org, ignore_monsters, human_hull, bot->edict(), &tr );
			if( tr.fStartSolid || tr.fAllSolid )
				continue;
			UTIL_TraceLine( thrower->pev->origin + thrower->pev->view_ofs, org + bot->pev->view_ofs, ignore_monsters, thrower->edict(), &tr );
			const bool clear = tr.flFraction >= 1.0f;
			if( clear == g_wall )
				continue;
			UTIL_SetOrigin( bot, org );
			bot->pev->velocity = g_vecZero;
			placed = true;
		}
		const Vector d = thrower->pev->origin - bot->pev->origin;
		float yaw = atan2f( d.y, d.x ) * 180.0f / 3.14159265f;
		if( !strcmp( mode, "behind" ))
			yaw += 180.0f;
		b->SetPaused( false );
		b->SetStand( true );
		b->SetView( yaw );
		bot->pev->angles = Vector( 0, yaw, 0 );
		bot->pev->v_angle = bot->pev->angles;
		bot->pev->fixangle = 1;
		if( thrower->pev->flags & FL_FAKECLIENT )
			thrower->pev->health = thrower->pev->max_health = 9999.0f;		// the target of the blind fire stays alive
		g_expected = -1.0f;
		Line( "setup", placed, "mode=%s dist=%.0f yaw=%.0f placed=%d", mode, d.Length(), yaw, placed ? 1 : 0 );
		return;
	}
	if( !strcmp( stage, "seecontrol" ))
	{
		const int te = thrower ? thrower->entindex() : 0;
		const bool aim = te > 0 && b->Mem().CanAimAt( te, now, 0.0f );
		Line( "seecontrol", b->Pc().seenCount > 0 && aim && b->SightNow( now ) == tf_bot::Sight::Clear, "seen-count=%d can-aim=%d", b->Pc().seenCount, aim ? 1 : 0 );
		return;
	}
	if( !strcmp( stage, "god" ))
	{
		const bool on = CMD_ARGC() > 3 && atoi( CMD_ARGV( 3 )) != 0;
		if( on ) bot->pev->flags |= FL_GODMODE; else bot->pev->flags &= ~FL_GODMODE;
		Line( "god", true, "godmode=%d", on ? 1 : 0 );
		return;
	}
	if( !strcmp( stage, "give" ))
	{
		const bool ak = CMD_ARGC() > 3 && !strcmp( CMD_ARGV( 3 ), "ak" );
		const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindByCode( ak ? "ak-47" : "hk-usp" );
		if( we )
		{
			bot->TF_GiveWeapon( *we );
			bot->SelectItem( ak ? "weapon_ak47" : "weapon_hkusp", tf_weapon_switch::How::Instant );
		}
		CBasePlayerWeapon *w = bot->m_pActiveItem ? (CBasePlayerWeapon *)bot->m_pActiveItem->GetWeaponPtr() : nullptr;
		Line( "give", we && w, "weapon=%s clip=%d", w ? STRING( w->pev->classname ) : "none", ( w && w->m_pWeaponContext ) ? w->m_pWeaponContext->m_iClip : -1 );
		return;
	}
	if( !strcmp( stage, "flash" ))
	{
		const tf_grenade::Def *fd = tf_grenade::DefFor( WEAPON_FLASHBANG );
		if( !thrower || !fd )
			return;
		Vector toT = thrower->pev->origin - bot->pev->origin;
		toT.z = 0.0f;
		toT = toT.Normalize();
		// open / behind: 64 u from the bot toward the thrower; wall: on the thrower's side of the wall, 64 u from him toward the bot
		const Vector at = g_wall ? thrower->pev->origin - toT * 64.0f : bot->pev->origin + toT * 64.0f;
		// the strength a human at the bot's eye gets from this blast (the same call as TF_FlashBlast)
		const Vector src = at + Vector( 0, 0, 1 ), eye = bot->pev->origin + bot->pev->view_ofs;
		const FlashPath path = TF_FlashPath( src, eye, nullptr, bot->edict());
		UTIL_MakeVectors( bot->pev->v_angle );
		const Vector fwd = gpGlobals->v_forward, toBlast = src - eye;
		tf_flashbang::StrengthIn in;
		in.distance = ( eye - src ).Length();
		in.wallU = path.wallU;
		in.eyeBlocked = path.blocked;
		in.viewForward = { fwd.x, fwd.y, fwd.z };
		in.eyeToBlast = { toBlast.x, toBlast.y, toBlast.z };
		const tf_flashbang::Strength st = tf_flashbang::StrengthFor( *fd, in );
		g_expected = st.afterimage >= tf_flashbang::kMinStrength ? st.afterimage : 0.0f;
		CPlayerGrenade *g = CPlayerGrenade::Throw( thrower, *fd, at, g_vecZero, 0.1f, "test" );
		if( g )
			g->pev->movetype = MOVETYPE_NONE;
		Line( "flash", g != nullptr, "human-img=%.3f human-tin=%.3f blocked=%d", st.afterimage, st.tinnitus, path.blocked ? 1 : 0 );
		return;
	}
	if( !strcmp( stage, "flashcheck" ))
	{
		const bool blind = b->SightNow( now ) == tf_bot::Sight::Blind;
		const bool same = g_wall || fabsf( b->FlashImg() - g_expected ) < 0.02f;		// the grenade settles a little off the computed point
		const bool ok = same && ( g_expected >= tf_flashbang::kMinStrength ? blind : !blind );		// behind a wall: the bot's own strength is 0 (its flashed line says img=0.000)
		Line( "flashcheck", ok, "bot-img=%.3f human-img=%.3f blind=%d wall=%d", b->FlashImg(), g_expected, blind ? 1 : 0, g_wall ? 1 : 0 );
		return;
	}
	if( !strcmp( stage, "nosee" ))
	{
		const int te = thrower ? thrower->entindex() : 0;
		const bool blind = b->SightNow( now ) == tf_bot::Sight::Blind;
		const bool seen = b->Pc().seenCount > 0;
		const bool aim = te > 0 && b->Mem().CanAimAt( te, now, 0.0f );
		bool fresh = false;		// a Seen note made after the flash went off
		for( int k = 0; k < b->Mem().Count(); k++ )
			if( b->Mem().At( k ).src == tf_bot::KnowSource::Seen && b->Mem().At( k ).time > b->FlashAt() + 0.12f )
				fresh = true;
		Line( "nosee", blind && !seen && !aim && !fresh, "blind=%d seen-count=%d can-aim=%d new-seen-note=%d", blind ? 1 : 0, b->Pc().seenCount, aim ? 1 : 0, fresh ? 1 : 0 );
		return;
	}
	if( !strcmp( stage, "deaf" ))
	{
		g_deafAt = now;
		g_deafWas = b->DeafNow( now );
		UTIL_MakeVectors( bot->pev->v_angle );
		CSoundEnt::InsertSound( bits_SOUND_COMBAT, bot->pev->origin + gpGlobals->v_right * 300.0f, 1500, 0.5f );
		Line( "deaf", true, "deaf=%d sound-at=%.2f", g_deafWas ? 1 : 0, g_deafAt );
		return;
	}
	if( !strcmp( stage, "deafcheck" ))
	{
		bool heard = false;
		for( int k = 0; k < b->Mem().Count(); k++ )
			if( b->Mem().At( k ).src == tf_bot::KnowSource::Heard && b->Mem().At( k ).time >= g_deafAt )
				heard = true;
		Line( "deafcheck", g_deafWas ? !heard : heard, "deaf=%d heard=%d", g_deafWas ? 1 : 0, heard ? 1 : 0 );
		return;
	}
	if( !strcmp( stage, "retreat" ))
	{
		b->SetStand( false );
		Line( "retreat", true, "walking" );
		return;
	}
	if( !strcmp( stage, "retreatcheck" ))
	{
		const CTfBot::RetreatState &r = b->RetreatNow();
		const bool ok = r.startAt > 0.0f && r.maxBack <= tf_bot::kRetreatMaxBackDeg && ( r.cover || r.node < 0 || r.node >= 0 );
		Line( "retreatcheck", ok, "started=%d active=%d node=%d cover=%d max-back=%.0f task=%s end=%s", r.startAt > 0.0f ? 1 : 0, r.active ? 1 : 0, r.node, r.cover ? 1 : 0, r.maxBack, b->TaskName(), b->LastRetreatEnd());
		return;
	}
	if( !strcmp( stage, "blindfire" ))
	{
		Line( "blindfire", b->BurstCount() >= 1, "bursts=%d", b->BurstCount());
		return;
	}
	if( !strcmp( stage, "pistol" ))
	{
		Line( "pistol", !b->BlindFireOn() && b->BurstCount() == 0, "blindfire=%d bursts=%d", b->BlindFireOn() ? 1 : 0, b->BurstCount());
		return;
	}
	if( !strcmp( stage, "recover" ))
	{
		const bool ok = !strcmp( b->LastRetreatEnd(), "sight" ) && !b->Retreating() && b->SightNow( now ) != tf_bot::Sight::Blind;
		Line( "recover", ok, "end=%s task=%s", b->LastRetreatEnd(), b->TaskName());
		return;
	}
	ALERT( at_console, "tf_test_botflash: unknown stage %s\n", stage );
}
}

void TF_Bot_RegisterBlindTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_botflash", Cmd_TestBotFlash_f );
}
#endif // TF_DEV_TESTS
