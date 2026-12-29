/*
tf_bot_reaction_test.cpp - Tactical Force P15ct.1: how fast a bot that sees an enemy shoots (test build only)
tf_test_botreact <bot#> <target#> rifle|smg|pistol <meters> [moving]   one case
tf_test_botreact <bot#> <target#> all                                 the 18 cases (rifle, smg, pistol x 8, 15, 30 m x standing, moving), one after the other
The bot gets a gun of the kind (rifle: weapon_m4a1 born in Full-Auto, where the Medium band would want Semi; smg: weapon_mp7; pistol: weapon_hkusp), unlimited ammo, and is turned
20 degrees away from the god-mode target on a clear line; the target is out of sight for 0.5 s, then visible. `moving` sets the bot's speed to its run speed every frame
(the weapon's own "standing still" rule and the burst pause see a moving bot; the bot itself never walks). The bot logs one TFBOTREACT line per contact; the stage prints
  TFBOTREACTTEST kind= dist= moving= difficulty= delay= budget=<reaction + turn + 0.1> why-held= ok|FAIL
ok: the first shot came within the budget and why-held is not mode, burst or budget. A summary line follows every case.
Also: tf_dev_botfire_old (1 = the pre-P15ct.1 rules, the "before" of the evidence) and tf_dev_bot_perception_time (1 = TFBOTPERF perception every 5 s).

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
#include "bot/tf_bot_profile.h"
#include "bot/tf_bot_react.h"
#include "weapons/tf_speed.h"
#include <string.h>
#include <math.h>

using namespace tf_bot;

cvar_t tf_dev_botfire_old_cvar = { "tf_dev_botfire_old", "0", 0 };
cvar_t tf_dev_bot_perception_time_cvar = { "tf_dev_bot_perception_time", "0", 0 };
bool TF_BotFireOld( void ) { return tf_dev_botfire_old_cvar.value > 0.0f; }
bool TF_BotPerceptionTime( void ) { return tf_dev_bot_perception_time_cvar.value > 0.0f; }

bool TF_Bot_TacticsSetup( int botIdx, int tgtIdx, const char *code, float meters, bool stand );		// tf_bot_tactics_test.cpp

namespace
{
constexpr float kTurnAwayDeg = 20.0f, kHiddenS = 0.5f, kTimeoutS = 4.0f;
int g_pass = 0, g_fail = 0;

struct Kind { const char *name; const char *classname; };
const Kind kKinds[3] = { { "rifle", "weapon_m4a1" }, { "smg", "weapon_mp7" }, { "pistol", "weapon_hkusp" } };
const float kDists[3] = { 8.0f, 15.0f, 30.0f };

struct Run
{
	bool active = false, all = false;
	int bot = 0, tgt = 0, kind = 0, distIdx = 0, moving = 0;
	float singleM = 0.0f;
	int phase = 0;				// 0 none, 1 hidden (waiting), 2 waiting for the shot
	float phaseAt = 0.0f, visibleAt = 0.0f;
	float yaw = 0.0f;
} g_run;

void StartCase( void );

void Finish( void )
{
	g_run.active = false;
	ALERT( at_console, "TFBOTREACTTEST summary pass=%d fail=%d\n", g_pass, g_fail );
}

void Next( void )
{
	if( !g_run.all )
	{
		Finish();
		return;
	}
	if( ++g_run.moving > 1 )
	{
		g_run.moving = 0;
		if( ++g_run.distIdx > 2 )
		{
			g_run.distIdx = 0;
			if( ++g_run.kind > 2 )
			{
				Finish();
				return;
			}
		}
	}
	StartCase();
}

void StartCase( void )
{
	CBasePlayer *bot = (CBasePlayer *)UTIL_PlayerByIndex( g_run.bot );
	CBasePlayer *tgt = (CBasePlayer *)UTIL_PlayerByIndex( g_run.tgt );
	CTfBot *bb = bot ? tf_bot_manager::Find( bot->entindex()) : nullptr;
	if( !bb || !tgt || !bot->IsAlive() || !tgt->IsAlive())
	{
		ALERT( at_console, "TFBOTREACTTEST no living bot or target\n" );
		g_fail++;
		Finish();
		return;
	}
	const float m = g_run.all ? kDists[g_run.distIdx] : g_run.singleM;
	const char *code = g_run.kind == 0 ? "m4a1" : ( g_run.kind == 1 ? "mp-7" : "hk-usp" );
	TF_Bot_TacticsSetup( g_run.bot, g_run.tgt, code, m, true );		// the bot never walks (its own movement would leave the line); moving only sets its speed
	if( !bot->m_pActiveItem || strcmp( STRING( bot->m_pActiveItem->pev->classname ), kKinds[g_run.kind].classname ))
	{
		ALERT( at_console, "TFBOTREACTTEST kind=%s setup failed (active weapon %s)\n", kKinds[g_run.kind].name, bot->m_pActiveItem ? STRING( bot->m_pActiveItem->pev->classname ) : "-" );
		g_fail++;
		Next();
		return;
	}
	CBasePlayerWeapon *w = (CBasePlayerWeapon *)bot->m_pActiveItem->GetWeaponPtr();
	if( w && w->m_pWeaponContext && g_run.kind == 0 )
		w->m_pWeaponContext->SetTriggerMode( tf_trigger::kFullAuto );		// born in Full-Auto: the Medium band wants Semi
	// the target is out of sight, the bot looks 20 degrees away from him
	tgt->pev->flags |= FL_NOTARGET;
	Vector d = tgt->pev->origin - bot->pev->origin;
	const float toward = atan2f( d.y, d.x ) * 180.0f / 3.14159265f;
	g_run.yaw = toward + kTurnAwayDeg;
	bb->SetView( g_run.yaw );
	bot->pev->angles = Vector( 0, g_run.yaw, 0 );
	bot->pev->v_angle = bot->pev->angles;
	bot->pev->fixangle = 1;
	bb->ClearKnowledge();
	bb->TestResetContact();
	g_run.phase = 1;
	g_run.phaseAt = gpGlobals->time;
}

void Cmd_f( void )
{
	if( CMD_ARGC() < 4 )
	{
		ALERT( at_console, "usage: tf_test_botreact <bot#> <target#> rifle|smg|pistol <m> [moving] | all\n" );
		return;
	}
	g_run = Run();
	g_run.bot = atoi( CMD_ARGV( 1 ));
	g_run.tgt = atoi( CMD_ARGV( 2 ));
	g_run.active = true;
	if( !strcmp( CMD_ARGV( 3 ), "all" ))
	{
		g_run.all = true;
	}
	else
	{
		g_run.kind = -1;
		for( int i = 0; i < 3; i++ )
			if( !strcmp( CMD_ARGV( 3 ), kKinds[i].name ))
				g_run.kind = i;
		if( g_run.kind < 0 || CMD_ARGC() < 5 )
		{
			ALERT( at_console, "usage: tf_test_botreact <bot#> <target#> rifle|smg|pistol <m> [moving] | all\n" );
			g_run.active = false;
			return;
		}
		g_run.singleM = (float)atof( CMD_ARGV( 4 ));
		g_run.moving = CMD_ARGC() > 5 && !strcmp( CMD_ARGV( 5 ), "moving" ) ? 1 : 0;
	}
	StartCase();
}

}

void TF_Bot_ReactionTestFrame( float now )
{
	if( !g_run.active )
		return;
	CBasePlayer *bot = (CBasePlayer *)UTIL_PlayerByIndex( g_run.bot );
	CBasePlayer *tgt = (CBasePlayer *)UTIL_PlayerByIndex( g_run.tgt );
	CTfBot *bb = bot ? tf_bot_manager::Find( bot->entindex()) : nullptr;
	if( !bb || !tgt )
	{
		Finish();
		return;
	}
	if( g_run.moving && ( bot->pev->flags & FL_ONGROUND ))
	{
		// strafe at the run speed
		// (to the right for 0.4 s, then to the left: the bot stays near its place and its line to the target)
		const float sgn = ( (int)( now * 2.5f ) & 1 ) ? 1.0f : -1.0f;
		const float r = ( g_run.yaw - 90.0f * sgn ) * 3.14159265f / 180.0f;
		bot->pev->velocity = Vector( cosf( r ) * tf_speed::kBaseMaxSpeed, sinf( r ) * tf_speed::kBaseMaxSpeed, bot->pev->velocity.z );
	}
	if( g_run.phase == 1 && now - g_run.phaseAt >= kHiddenS )
	{
		tgt->pev->flags &= ~FL_NOTARGET;
		g_run.visibleAt = now;
		g_run.phase = 2;
		return;
	}
	if( g_run.phase != 2 )
		return;
	const ContactLog &c = bb->Contact();
	const float distM = ( tgt->pev->origin - bot->pev->origin ).Length() / 39.37f;
	const DifficultyRow &row = RowFor( bb->Difficulty());
	if( c.target == tgt->entindex() && c.firstShot >= 0.0f && c.firstSeen >= g_run.visibleAt - 0.05f )
	{
		const float delay = c.firstShot - c.firstSeen;
		const float scale = FirstSightTurnScale( bb->Difficulty(), kTurnAwayDeg, 0.0f, false );
		const float turn = kTurnAwayDeg / ( row.turnRate * scale );
		const float budget = row.reaction + turn + 0.1f;
		const HoldWhy why = c.Dominant();
		const bool badWhy = why == HoldWhy::Mode || why == HoldWhy::Burst || why == HoldWhy::Budget;
		const bool ok = delay <= budget && !badWhy;
		ALERT( at_console, "TFBOTREACTTEST kind=%s dist=%.1f moving=%d difficulty=%s delay=%.2f budget=%.2f why-held=%s %s\n", kKinds[g_run.kind].name, distM, g_run.moving, Name( bb->Difficulty()), delay, budget, HoldWhyName( why ), ok ? "ok" : "FAIL" );
		ok ? g_pass++ : g_fail++;
		Next();
		return;
	}
	if( now - g_run.visibleAt > kTimeoutS )
	{
		ALERT( at_console, "TFBOTREACTTEST kind=%s dist=%.1f moving=%d difficulty=%s no shot in %.0f s why-held=%s FAIL\n", kKinds[g_run.kind].name, distM, g_run.moving, Name( bb->Difficulty()), kTimeoutS, HoldWhyName( c.Dominant()));
		g_fail++;
		Next();
	}
}

void TF_Bot_RegisterReactionTest( void )
{
	CVAR_REGISTER( &tf_dev_botfire_old_cvar );
	CVAR_REGISTER( &tf_dev_bot_perception_time_cvar );
	g_engfuncs.pfnAddServerCommand( "tf_test_botreact", Cmd_f );
}
#endif // TF_DEV_TESTS
