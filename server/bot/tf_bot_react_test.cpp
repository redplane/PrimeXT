/*
tf_bot_react_test.cpp - Tactical Force P15bb.2: the live checks of a bot answering an attack (test build only)
tf_test_bothit <victim#|role:<name>> <stage> [args], every result a line "TFBOTHITTEST stage=<s> ... ok|FAIL". An attacker is a slot number, "host" (slot 1) or "foe"
(the first living hostile bot); mode is behind, side or front (where the attacker stands relative to the victim's view).
  shot <attacker> <dist> <mode> [hit|trace] [walk]   a clean victim (the bot stands; sees, aims and fires, never walks), the attacker placed on a clear line, the victim turned away from him
                                              (behind), 90 degrees (side) or toward him (front); then ONE hit: hit = TakeDamage( attacker, attacker, 5, DMG_BULLET ); trace = the path of a bullet
                                              (a trace from the attacker's eye, TraceAttack, ApplyMultiDamage). The attacker bot is paused, the host is god and a target.
  live <attacker> <dist> <mode>               as shot, but the attacker is a bot that stands and shoots with its own gun (the time runs from the victim's first hit)
  check [budget]                              the answer: first aimed shot back within the budget of the difficulty (or the given seconds); prints first-shot
  hidden <attacker> <dist>                    the attacker is placed with NO line of sight and hits once; hiddencheck: the victim turned and took cover, fired nothing
  world                                       damage from the world (a fall), then from a teammate bot; worldcheck: no reaction, the view did not turn
  blast <known|unknown> <attacker> <dist>     a blast (the inflictor is not a player) owned by the attacker; blastcheck: known turned (hit-react), unknown did not
  flash <attacker> <dist> <mode>              the victim is flashed (Blind), then hit; flashcheck: the hit was ignored
  multi <hiddenAttacker> <seenAttacker> <dist> two attackers hit, one hidden behind a wall and one in view; multicheck: the victim fights the one in view
  killatk <attacker>                          the attacker dies now (mission: the answer ends, the task goes back)
  hideatk <attacker>                          the attacker leaves: out of sight, far away (the answer ends, the task goes back)
  missioncheck [mid]                          the victim answered and its task is no longer fight / answer (mid: it is still fighting, the answer is running)
  reset                                       every bot a normal target again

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
#include "gamerules/tf_mode.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_steer.h"
#include "bot/tf_bot_perception.h"
#include "bot/tf_bot_react.h"
#include <string.h>
#include <math.h>
#include <stdarg.h>

using namespace tf_bot;

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;

struct State
{
	int victim = 0, attacker = 0, other = 0;
	float yaw0 = 0.0f, at = 0.0f;
	bool live = false;
	char mode[8] = "behind";
} g;

void Line( const char *stage, bool ok, const char *fmt, ... )
{
	char buf[320];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	ALERT( at_console, "TFBOTHITTEST stage=%s %s %s\n", stage, buf, ok ? "ok" : "FAIL" );
}

CBasePlayer *Resolve( CBasePlayer *victim, const char *spec )
{
	if( !strcmp( spec, "host" ))
		return (CBasePlayer *)UTIL_PlayerByIndex( 1 );
	if( !strcmp( spec, "foe" ) || !strcmp( spec, "foe2" ) || !strcmp( spec, "friend" ))
	{
		const bool foe = strcmp( spec, "friend" ) != 0;
		int skip = !strcmp( spec, "foe2" ) ? 1 : 0;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( o && o != victim && o->IsPlayer() && o->IsAlive() && ( o->pev->flags & FL_FAKECLIENT ) && tf_bot_perception::IsHostile( victim, o ) == foe )
			{
				if( skip-- > 0 )
					continue;
				return o;
			}
		}
		return nullptr;
	}
	return (CBasePlayer *)UTIL_PlayerByIndex( atoi( spec ));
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

void FaceTo( CBasePlayer *pl, float yaw )
{
	CTfBot *tb = tf_bot_manager::Find( pl->entindex());
	if( tb )
		tb->SetView( yaw );
	pl->pev->angles = Vector( 0, yaw, 0 );
	pl->pev->v_angle = pl->pev->angles;
	pl->pev->fixangle = 1;
}

// a spot for the attacker: dist u (and nearer, in steps of 30) from the victim, a floor, room for the hull, and a clear (visible) or a blocked (hidden) line from the victim's eye
bool FindSpot( CBasePlayer *victim, CBasePlayer *att, float dist, bool visible, Vector &spot )
{
	for( int di = 0; di < 12; di++ )
		for( int k = 0; k < 72; k++ )
		{
			const float r = k * 5.0f / kRad2Deg;
			const Vector want = victim->pev->origin + Vector( cosf( r ), sinf( r ), 0 ) * ( dist - 30.0f * di );
			Vector org;
			if( !FloorSpot( want, att, org ))
				continue;
			TraceResult tr;
			UTIL_TraceLine( victim->pev->origin + victim->pev->view_ofs, org + Vector( 0, 0, 24 ), visible ? dont_ignore_monsters : ignore_monsters, victim->edict(), &tr );		// visible: no player in the line either (the bot's own sight check counts them)
			if( visible ? tr.flFraction < 1.0f : tr.flFraction >= 1.0f )
				continue;
			if( visible )		// head, chest and feet all in plain view (the bot's sight check accepts any one of them, the test shot needs the chest)
			{
				const float zs[2] = { 0.0f, -28.0f };
				bool all = true;
				for( int k2 = 0; k2 < 2 && all; k2++ )
				{
					UTIL_TraceLine( victim->pev->origin + victim->pev->view_ofs, org + Vector( 0, 0, zs[k2] ), dont_ignore_monsters, victim->edict(), &tr );
					all = tr.flFraction >= 1.0f;
				}
				if( !all )
					continue;
			}
			spot = org;
			return true;
		}
	return false;
}

void CleanVictim( CTfBot *vb, CBasePlayer *victim )
{
	if( vb->Retreating())
		vb->EndRetreat( "test" );
	if( vb->Throwing())
		vb->AbortThrow( "test" );
	vb->ClearKnowledge();
	vb->SetPaused( false );
	vb->SetStand( true );
	victim->pev->health = 1000.0f;
	victim->pev->flags &= ~( FL_GODMODE | FL_NOTARGET );
}

// attacker: a bot (paused unless live, standing, god) or the host (god, a target)
void PrepareAttacker( CBasePlayer *att, bool live )
{
	att->pev->flags |= FL_GODMODE;
	att->pev->flags &= ~FL_NOTARGET;
	att->pev->health = 9999.0f;
	CTfBot *ab = tf_bot_manager::Find( att->entindex());
	if( ab )
	{
		ab->ClearKnowledge();
		ab->SetPaused( !live );
		ab->SetStand( true );
	}
	else if( att->entindex() != 1 )
		return;
}

void SpareHost( int attackerIdx )
{
	if( attackerIdx != 1 && INDEXENT( 1 ) && !FNullEnt( INDEXENT( 1 )))
		INDEXENT( 1 )->v.flags |= FL_NOTARGET | FL_GODMODE;
}

float YawOf( const Vector &from, const Vector &to )
{
	return atan2f( to.y - from.y, to.x - from.x ) * kRad2Deg;
}

CTfBot *FindByRole( const char *role )
{
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CTfBot *b = tf_bot_manager::Find( i );
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( b && p && p->IsAlive() && !strcmp( b->RoleLogName(), role ))
			return b;
	}
	return nullptr;
}

void Hit( CBasePlayer *victim, CBasePlayer *att, bool trace )
{
	if( !trace )
	{
		victim->TakeDamage( att->pev, att->pev, 5.0f, DMG_BULLET );
		return;
	}
	const Vector eye = att->EyePosition();
	const Vector chest = victim->pev->origin;
	const Vector dir = ( chest - eye ).Normalize();
	TraceResult tr;
	UTIL_TraceLine( eye, chest + dir * 8.0f, dont_ignore_monsters, att->edict(), &tr );
	CBaseEntity *hit = CBaseEntity::Instance( tr.pHit );
	if( hit != victim )
	{
		ALERT( at_console, "TFBOTHITTEST note: the bullet trace hit %s, the hit is applied directly\n", hit ? STRING( hit->pev->classname ) : "nothing" );
		victim->TakeDamage( att->pev, att->pev, 5.0f, DMG_BULLET );
		return;
	}
	ClearMultiDamage();
	hit->TraceAttack( att->pev, 5.0f, dir, &tr, DMG_BULLET );
	ApplyMultiDamage( att->pev, att->pev );
}

void Cmd_TestBotHit_f( void )
{
	if( CMD_ARGC() < 3 )
	{
		ALERT( at_console, "usage: tf_test_bothit <victim#|role:name> shot <attacker> <dist> <behind|side|front> [hit|trace] | live ... | check [budget] | hidden <attacker> <dist> | hiddencheck | world | worldcheck | blast <known|unknown> <attacker> <dist> | blastcheck | flash <attacker> <dist> <mode> | flashcheck | multi <hiddenAtk> <seenAtk> <dist> | multicheck | killatk <attacker> | missioncheck | reset\n" );
		return;
	}
	CBasePlayer *victim = nullptr;
	CTfBot *vb = nullptr;
	if( !strncmp( CMD_ARGV( 1 ), "role:", 5 ))
	{
		// a stage after the first one keeps the victim of the last shot (its role may change when it is hit)
		vb = ( CMD_ARGC() > 2 && strcmp( CMD_ARGV( 2 ), "shot" ) && g.victim > 0 ) ? tf_bot_manager::Find( g.victim ) : FindByRole( CMD_ARGV( 1 ) + 5 );
		victim = vb ? (CBasePlayer *)UTIL_PlayerByIndex( vb->Index()) : nullptr;
	}
	else
	{
		victim = (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 1 )));
		vb = victim ? tf_bot_manager::Find( victim->entindex()) : nullptr;
	}
	if( !vb || !victim )
	{
		if( !strcmp( CMD_ARGV( 2 ), "shot" ))
			g.victim = 0;		// a later stage must not run on the victim of an earlier shot
		ALERT( at_console, "tf_test_bothit: no bot %s\n", CMD_ARGV( 1 ));
		return;
	}
	const char *stage = CMD_ARGV( 2 );
	const float now = gpGlobals->time;
	const float budget = HitRowFor( vb->Difficulty()).budget;
	const char *dn = Name( vb->Difficulty());

	if( !strcmp( stage, "shot" ) || !strcmp( stage, "live" ) || !strcmp( stage, "flash" ))
	{
		const bool live = !strcmp( stage, "live" );
		const bool flash = !strcmp( stage, "flash" );
		CBasePlayer *att = CMD_ARGC() > 3 ? Resolve( victim, CMD_ARGV( 3 )) : nullptr;
		const float dist = CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 500.0f;
		const char *mode = CMD_ARGC() > 5 ? CMD_ARGV( 5 ) : "behind";
		const bool trace = CMD_ARGC() > 6 && !strcmp( CMD_ARGV( 6 ), "trace" );
		if( !att || att == victim )
		{
			Line( stage, false, "no attacker" );
			return;
		}
		CleanVictim( vb, victim );
		if( CMD_ARGC() > 7 && !strcmp( CMD_ARGV( 7 ), "walk" ))
		{
			vb->SetStand( false );		// a mission bot keeps walking its route until the hit
			for( int i = 1; i <= gpGlobals->maxClients; i++ )		// every other bot stands still, so nothing else draws the victim into a fight
				if( i != victim->entindex() && i != att->entindex())
					if( CTfBot *ob = tf_bot_manager::Find( i ))
						ob->SetPaused( true );
		}
		SpareHost( att->entindex());
		PrepareAttacker( att, live );
		Vector spot;
		if( !FindSpot( victim, att, dist, true, spot ))
		{
			Line( stage, false, "no spot at %.0f", dist );
			return;
		}
		UTIL_SetOrigin( att, spot );
		att->pev->velocity = g_vecZero;
		const float toAtt = YawOf( victim->pev->origin, att->pev->origin );
		const float yaw = !strcmp( mode, "front" ) ? toAtt : ( !strcmp( mode, "side" ) ? toAtt + 90.0f : toAtt + 180.0f );
		FaceTo( victim, yaw );
		if( live )
			FaceTo( att, YawOf( att->pev->origin, victim->pev->origin ));
		g.victim = victim->entindex();
		g.attacker = att->entindex();
		g.live = live;
		g.at = now;
		g.yaw0 = yaw;
		snprintf( g.mode, sizeof( g.mode ), "%s", mode );
		if( flash )
		{
			vb->OnFlashed( 1.0f, 0.5f, 6.0f, victim->pev->origin );
			Hit( victim, att, false );
			Line( "flash", true, "victim=%d attacker=%d sight=%d", g.victim, g.attacker, (int)vb->SightNow( now ));
			return;
		}
		if( !live )
			Hit( victim, att, trace );
		Line( stage, true, "victim=%d attacker=%d dist=%.0f mode=%s difficulty=%s budget=%.2f via=%s", g.victim, g.attacker, ( att->pev->origin - victim->pev->origin ).Length(), mode, dn, budget, live ? "gun" : ( trace ? "trace" : "hit" ));
		return;
	}
	if( !strcmp( stage, "check" ))
	{
		const CTfBot::HitReact &r = vb->ReactNow();
		const float lim = CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : budget;
		const bool ok = r.answered && r.firstShot >= 0.0f && r.firstShot <= lim + 0.0001f;
		Line( "check", ok, "attacker=%d mode=%s difficulty=%s first-shot=%.3f budget=%.2f answered=%d covered=%d age=%.2f", r.attacker, g.mode, dn, r.firstShot, lim, r.answered ? 1 : 0, r.covered ? 1 : 0, r.hitAt > -50.0f ? now - r.hitAt : -1.0f );
		return;
	}
	if( !strcmp( stage, "hidden" ) || !strcmp( stage, "blast" ) || !strcmp( stage, "multi" ))
	{
		const bool blast = !strcmp( stage, "blast" );
		const bool multi = !strcmp( stage, "multi" );
		const bool known = blast && CMD_ARGC() > 3 && !strcmp( CMD_ARGV( 3 ), "known" );
		const int ai = blast ? 4 : 3;
		CBasePlayer *att = CMD_ARGC() > ai ? Resolve( victim, CMD_ARGV( ai )) : nullptr;
		CBasePlayer *seenAtt = multi && CMD_ARGC() > 4 ? Resolve( victim, CMD_ARGV( 4 )) : nullptr;
		const int di0 = multi ? 5 : ai + 1;
		const float dist = CMD_ARGC() > di0 ? (float)atof( CMD_ARGV( di0 )) : 500.0f;
		if( !att || att == victim || ( multi && ( !seenAtt || seenAtt == victim )))
		{
			Line( stage, false, "no attacker" );
			return;
		}
		CleanVictim( vb, victim );
		SpareHost( att->entindex());
		PrepareAttacker( att, false );
		Vector spot;
		if( !FindSpot( victim, att, dist, blast, spot ))
		{
			Line( stage, false, "no spot at %.0f (hidden=%d)", dist, blast ? 0 : 1 );
			return;
		}
		UTIL_SetOrigin( att, spot );
		att->pev->velocity = g_vecZero;
		g.victim = victim->entindex();
		g.attacker = att->entindex();
		g.other = seenAtt ? seenAtt->entindex() : 0;
		g.at = now;
		g.live = false;
		float yaw = YawOf( victim->pev->origin, att->pev->origin ) + 180.0f;
		if( multi )
		{
			PrepareAttacker( seenAtt, false );
			Vector spot2;
			bool placed = false;
			for( int di = 0; di < 12 && !placed; di++ )		// the seen one: a visible spot at least 60 degrees from the hidden one, in front of the victim
				for( int k = 0; k < 72 && !placed; k++ )
				{
					const float r = k * 5.0f / kRad2Deg;
					Vector org;
					if( !FloorSpot( victim->pev->origin + Vector( cosf( r ), sinf( r ), 0 ) * ( dist - 30.0f * di ), seenAtt, org ))
						continue;
					TraceResult tr;
					UTIL_TraceLine( victim->pev->origin + victim->pev->view_ofs, org + Vector( 0, 0, 24 ), ignore_monsters, victim->edict(), &tr );
					if( tr.flFraction < 1.0f )
						continue;
					if( fabsf( NormalizeAngle( YawOf( victim->pev->origin, org ) - YawOf( victim->pev->origin, att->pev->origin ))) < 90.0f )
						continue;
					spot2 = org;
					placed = true;
				}
			if( !placed )
			{
				Line( stage, false, "no spot for the seen attacker" );
				return;
			}
			UTIL_SetOrigin( seenAtt, spot2 );
			yaw = YawOf( victim->pev->origin, spot2 ) + 180.0f;		// the victim looks away from the one in view: he is behind it
		}
		else if( blast )
			yaw = YawOf( victim->pev->origin, att->pev->origin ) + 180.0f;
		FaceTo( victim, yaw );
		g.yaw0 = yaw;
		if( blast )
		{
			if( known )
			{
				const Vec3 p = { att->pev->origin.x, att->pev->origin.y, att->pev->origin.z };
				vb->Mem().Note( att->entindex(), KnowSource::Seen, p, now );
			}
			victim->TakeDamage( INDEXENT( 0 ) ? VARS( INDEXENT( 0 )) : att->pev, att->pev, 40.0f, DMG_BLAST );
			Line( "blast", true, "victim=%d thrower=%d known=%d difficulty=%s", g.victim, g.attacker, known ? 1 : 0, dn );
			return;
		}
		Hit( victim, att, false );
		if( multi )
			Hit( victim, seenAtt, false );
		Line( stage, true, "victim=%d attacker=%d seen-attacker=%d dist=%.0f difficulty=%s", g.victim, g.attacker, multi ? g.other : 0, ( att->pev->origin - victim->pev->origin ).Length(), dn );
		return;
	}
	if( !strcmp( stage, "hiddencheck" ))
	{
		const CTfBot::HitReact &r = vb->ReactNow();
		const bool ok = r.covered && r.attacks == 0;
		Line( "hiddencheck", ok, "attacker=%d covered=%d attacks=%d phase=%s task=%s", r.attacker, r.covered ? 1 : 0, r.attacks, ReactPhaseName( r.phase ), vb->TaskName());
		return;
	}
	if( !strcmp( stage, "world" ))
	{
		CleanVictim( vb, victim );
		SpareHost( 0 );
		const float yaw = victim->pev->v_angle.y;
		FaceTo( victim, yaw );
		g.yaw0 = yaw;
		g.victim = victim->entindex();
		g.at = now;
		entvars_t *world = INDEXENT( 0 ) ? VARS( INDEXENT( 0 )) : nullptr;
		victim->TakeDamage( world, world, 10.0f, DMG_FALL );
		CBasePlayer *mate = Resolve( victim, "friend" );
		if( mate )
			victim->TakeDamage( mate->pev, mate->pev, 5.0f, DMG_BULLET );
		Line( "world", true, "victim=%d teammate=%d", g.victim, mate ? mate->entindex() : 0 );
		return;
	}
	if( !strcmp( stage, "worldcheck" ))
	{
		const CTfBot::HitReact &r = vb->ReactNow();
		const float moved = fabsf( NormalizeAngle( vb->ViewYaw() - g.yaw0 ));
		const bool ok = r.phase == ReactPhase::Idle && !r.newHit && r.hitAt < -50.0f && moved < 5.0f;
		Line( "worldcheck", ok, "phase=%s hit-at=%.1f view-moved=%.1f", ReactPhaseName( r.phase ), r.hitAt, moved );
		return;
	}
	if( !strcmp( stage, "blastcheck" ))
	{
		const CTfBot::HitReact &r = vb->ReactNow();
		const bool turned = r.hitAt > -50.0f;
		const bool wantTurn = CMD_ARGC() > 3 && !strcmp( CMD_ARGV( 3 ), "known" );
		Line( "blastcheck", turned == wantTurn, "expect=%s turned=%d attacker=%d kind=%s", wantTurn ? "turn" : "no-turn", turned ? 1 : 0, r.attacker, r.kindBlast ? "blast" : "bullet" );
		return;
	}
	if( !strcmp( stage, "flashcheck" ))
	{
		const CTfBot::HitReact &r = vb->ReactNow();
		const bool ok = r.hitAt < -50.0f && r.phase == ReactPhase::Idle;
		Line( "flashcheck", ok, "sight=%d phase=%s retreating=%d hit-at=%.1f", (int)vb->SightNow( now ), ReactPhaseName( r.phase ), vb->Retreating() ? 1 : 0, r.hitAt );
		return;
	}
	if( !strcmp( stage, "multicheck" ))
	{
		const CTfBot::HitReact &r = vb->ReactNow();
		const bool ok = r.attacker == g.other && r.answered;
		Line( "multicheck", ok, "chose=%d seen-one=%d hidden-one=%d answered=%d first-shot=%.3f", r.attacker, g.other, g.attacker, r.answered ? 1 : 0, r.firstShot );
		return;
	}
	if( !strcmp( stage, "killatk" ))
	{
		CBasePlayer *att = CMD_ARGC() > 3 ? Resolve( victim, CMD_ARGV( 3 )) : nullptr;
		if( !att )
		{
			Line( "killatk", false, "no attacker" );
			return;
		}
		att->pev->flags &= ~FL_GODMODE;
		att->pev->health = 0.0f;
		att->Killed( victim->pev, GIB_NEVER );
		Line( "killatk", true, "attacker=%d dead=%d", att->entindex(), att->IsAlive() ? 0 : 1 );
		return;
	}
	if( !strcmp( stage, "hideatk" ))
	{
		// the attacker leaves: placed out of sight far away (killing him can end the round, which stops the clock)
		CBasePlayer *att = CMD_ARGC() > 3 ? Resolve( victim, CMD_ARGV( 3 )) : nullptr;
		Vector spot;
		bool ok = false;
		for( float d = 1800.0f; att && !ok && d >= 400.0f; d -= 400.0f )
			ok = FindSpot( victim, att, d, false, spot );
		if( ok )
		{
			UTIL_SetOrigin( att, spot );
			att->pev->velocity = g_vecZero;
		}
		Line( "hideatk", ok, "attacker=%d moved out of sight", att ? att->entindex() : 0 );
		return;
	}
	if( !strcmp( stage, "missioncheck" ))
	{
		const CTfBot::HitReact &r = vb->ReactNow();
		const char *task = vb->TaskName();
		const bool back = strcmp( task, "fight" ) && strcmp( task, "answer" );
		const bool mid = CMD_ARGC() > 3 && !strcmp( CMD_ARGV( 3 ), "mid" );		// mid: it is answering now (fight / answer task); else: it went back to its mission task
		Line( mid ? "missionmid" : "missioncheck", mid ? ( r.answered && !back ) : ( r.answered && back ), "role=%s answered=%d first-shot=%.3f task=%s phase=%s since-hit=%.2f", vb->RoleLogName(), r.answered ? 1 : 0, r.firstShot, task, ReactPhaseName( r.phase ), r.hitAt > -50.0f ? now - r.hitAt : -1.0f );
		return;
	}
	if( !strcmp( stage, "reset" ))
	{
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !o || !o->IsPlayer())
				continue;
			o->pev->flags &= ~( FL_GODMODE | FL_NOTARGET );
			CTfBot *ob = tf_bot_manager::Find( i );
			if( ob )
			{
				ob->SetPaused( false );
				ob->SetStand( false );
			}
		}
		Line( "reset", true, "all bots normal" );
		return;
	}
	ALERT( at_console, "tf_test_bothit: unknown stage %s\n", stage );
}
}

void TF_Bot_RegisterReactTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_bothit", Cmd_TestBotHit_f );
}
#endif // TF_DEV_TESTS
