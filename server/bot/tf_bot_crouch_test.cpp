/*
tf_bot_crouch_test.cpp - Tactical Force P15cf.5: the live checks of the crouch rule (test build only)
tf_test_botcrouch <bot#> <target#> <stage>, every result a line "TFBOTCROUCHTEST stage=<s> ... ok|FAIL" and a summary line "TFBOTCROUCHTEST summary pass=<n> fail=<n>".
The scene is made with tf_test_bottactics setup (the gun, the god-mode target, the distance); this command reads and provokes:
  reset              clears the crouch counters of the bot
  hit                the target hurts the bot once (5 damage, his bullet): the bot reads it as a hit by its target
  check crouch       ok when the bot is crouched (FL_DUCKING), still, has fired and counted crouch ticks
  check stand        ok when the bot is not crouched and not in the crouch state
  check never        ok when the bot never crouched since reset, is not ducking and has fired
  check closing      ok when the bot never crouched since reset and closed in (a cover hop or a rush)
  check outmatched   ok when the bot stood up because it was outmatched and began the retreat why=outmatched
  status             prints the crouch state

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
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_weapon_tactics.h"
#include <string.h>
#include <math.h>
#include <stdarg.h>

namespace
{
int g_pass = 0, g_fail = 0;

void Line( const char *stage, bool ok, const char *fmt, ... )
{
	char buf[400];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	ALERT( at_console, "TFBOTCROUCHTEST stage=%s %s %s\n", stage, buf, ok ? "ok" : "FAIL" );
	if( ok )
		g_pass++;
	else
		g_fail++;
	ALERT( at_console, "TFBOTCROUCHTEST summary pass=%d fail=%d\n", g_pass, g_fail );
}

void Cmd_TestBotCrouch_f( void )
{
	if( CMD_ARGC() < 4 )
	{
		ALERT( at_console, "usage: tf_test_botcrouch <bot#> <target#> reset | hit | status | check crouch|stand|never|closing|outmatched\n" );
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
	const char *stage = CMD_ARGV( 3 );
	const CTfBot::TacticsNow &t = bb->Tactics();
	const bool ducking = ( bot->pev->flags & FL_DUCKING ) != 0;
	const float speed = sqrtf( bot->pev->velocity.x * bot->pev->velocity.x + bot->pev->velocity.y * bot->pev->velocity.y );
	const float distM = ( tgt->pev->origin - bot->pev->origin ).Length() / tf_bot::kUnitsPerMeter;
	if( !strcmp( stage, "reset" ))
	{
		bb->TestResetCrouch();
		bb->TestResetTactics();
		Line( "reset", true, "crouch counters cleared" );
		return;
	}
	if( !strcmp( stage, "hit" ))
	{
		bot->pev->flags &= ~FL_GODMODE;
		bot->pev->health = 1000.0f;
		bot->TakeDamage( tgt->pev, tgt->pev, 5.0f, DMG_BULLET );
		Line( "hit", true, "target=%d hurt bot=%d", tgt->entindex(), bot->entindex());
		return;
	}
	if( !strcmp( stage, "status" ))
	{
		ALERT( at_console, "TFBOTCROUCHTEST status crouching=%d ducking=%d speed=%.0f band=%s kind=%s dist=%.1fm crouchCount=%d crouchTicks=%d fires=%d outmatched=%d retreat=%d why=%s hops=%d rush=%d button=%d ground=%d viewz=%.0f bInDuck=%d\n",
			bb->Crouching() ? 1 : 0, ducking ? 1 : 0, speed, tf_bot::BandName( t.band ), tf_bot::KindName( t.kind ), distM, bb->CrouchCount(), bb->CrouchTicks(), t.fires, bb->OutmatchedCount(), bb->Retreating() ? 1 : 0, bb->RetreatNow().why, t.hops, t.rushTicks,
			bot->pev->button, ( bot->pev->flags & FL_ONGROUND ) ? 1 : 0, bot->pev->view_ofs.z, bot->pev->bInDuck );
		return;
	}
	if( !strcmp( stage, "check" ) && CMD_ARGC() >= 5 )
	{
		const char *what = CMD_ARGV( 4 );
		if( !strcmp( what, "crouch" ))
			Line( "crouch", bb->Crouching() && ducking && speed < 5.0f && bb->CrouchTicks() > 0 && t.fires > 0, "ducking=%d speed=%.0f band=%s dist=%.1fm ticks=%d fires=%d", ducking ? 1 : 0, speed, tf_bot::BandName( t.band ), distM, bb->CrouchTicks(), t.fires );
		else if( !strcmp( what, "stand" ))
			Line( "stand", !bb->Crouching() && !ducking, "crouching=%d ducking=%d band=%s dist=%.1fm", bb->Crouching() ? 1 : 0, ducking ? 1 : 0, tf_bot::BandName( t.band ), distM );
		else if( !strcmp( what, "never" ))
			Line( "never", bb->CrouchCount() == 0 && !ducking && t.fires > 0, "crouchCount=%d ducking=%d fires=%d band=%s dist=%.1fm", bb->CrouchCount(), ducking ? 1 : 0, t.fires, tf_bot::BandName( t.band ), distM );
		else if( !strcmp( what, "closing" ))
			Line( "closing", bb->CrouchCount() == 0 && !ducking && ( t.hops + t.rushTicks + t.coverTicks ) > 0, "crouchCount=%d ducking=%d hops=%d cover=%d rush=%d dist=%.1fm", bb->CrouchCount(), ducking ? 1 : 0, t.hops, t.coverTicks, t.rushTicks, distM );
		else if( !strcmp( what, "outmatched" ))
			Line( "outmatched", bb->OutmatchedCount() > 0 && !bb->Crouching() && bb->Retreating() && !strcmp( bb->RetreatNow().why, "outmatched" ), "outmatched=%d crouching=%d retreating=%d why=%s", bb->OutmatchedCount(), bb->Crouching() ? 1 : 0, bb->Retreating() ? 1 : 0, bb->RetreatNow().why );
		else
			ALERT( at_console, "tf_test_botcrouch: unknown check %s\n", what );
		return;
	}
	ALERT( at_console, "tf_test_botcrouch: unknown stage %s\n", stage );
}
}

void TF_Bot_RegisterCrouchTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_botcrouch", Cmd_TestBotCrouch_f );
}
#endif // TF_DEV_TESTS
