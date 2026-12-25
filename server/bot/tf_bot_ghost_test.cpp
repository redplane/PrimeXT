/*
tf_bot_ghost_test.cpp - Tactical Force P15cf.9: the live checks of the Special Force bots' hunt for ghosts (test build only)
tf_test_ghostsf <sf bot#> <ghost#> <stage> [args], every result a line "TFGHOSTSFTEST stage=<s> ... ok|FAIL" and a summary line (the ghost is a Rebel, normally a paused bot):
  setup <code> <m> <front|back|side> <still|walk|run> [probe]  the SF bot holds only that gun and the knife (god mode, never walks), the Rebel (health 1000) is placed that far away on a clear line, in front of the bot
                                       or behind it, standing still or walking / running to and fro across the line (+-40 u); every counter is cleared. The first seconds after a spawn
                                       are the spawn protection and the freeze time: wait for them first.
  hit                                  the bot's bullet hurts the ghost through the real CBasePlayer::TakeDamage (8 damage, DMG_BULLET): the attack window starts or restarts
  strike                               the ghost hits the bot (5 damage through TakeDamage): the hit notice and the hit cue
  evict                                the ghost is moved 90 m away and stops (no more hits, no more noise)
  flash                                the bot is flashed (full white, 4 s) through the real OnPlayerFlashed path
  check unknown                        ok when the bot's memory holds nothing of the ghost
  check notice <hit|touch|sight|any|none>  ok when the bot noticed him (any reason) / did not
  check cue                            ok when the bot heard the ghost's footsteps (a step cue was made)
  check nocue                          ok when no cue was made
  check shots <min> <max>              ok when the bot fired that many checking shots
  check mode <semi|tap|shotgun>        ok when every checking shot was fired in that mode
  check attack                         ok when the bot is in the Attack phase
  check attackend <seconds>            ok when the last attack ended that long (+-0.4 s) after the last hit
  check nocheck                        ok when no check ever started
  check probe <min>                    P15cl.3: ok when the bot started at least that many probes and fired a probing round (probing is on only when setup got the word "probe")
  check noprobe                        ok when no probe started
  check probepoint                     ok when the last probe point is 3 - 15 m from the bot's eye, has a clear line and has no living teammate within 2 m
  check teamcue <slot>                 ok when that bot got a team cue (a teammate's shot hurt the ghost)
  check glimpse                        ok when a glimpse cue was made (a walking ghost in sight is a guess, never a lock)
  check guess                          ok when the attack drew at least 2 guess points, they differ and the last one lies within the guess radius of the last known position
  check focus <yes|no>                 ok when the bot has the ghost as a seen target (yes) / does not (no)
  mate <slot> <m>                      P15cl.3: another Special Force bot (paused, god mode) is placed that far from the ghost with a clear line to him (a team cue receiver)
  cam [back] [up] [side]               the host (slot 1, noclip) stands behind and beside the bot looking at the ghost, for the screenshots
  status                               prints the state
Summary: "TFGHOSTSFTEST summary pass=<n> fail=<n>" after every check.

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
#include "tf_ghost_server.h"
#include "tf_teams.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_trigger_mode.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_ghost_server.h"
#include "bot/tf_bot_perception.h"
#include <string.h>
#include <math.h>
#include <stdarg.h>

using namespace tf_bot;

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;
int g_pass = 0, g_fail = 0;

struct Tread { bool on; int ghost; Vector anchor, along; float speed; float sign; };
Tread g_tread;
int g_botIdx = 0;
float g_setupAt = 0.0f;

void Line( const char *stage, bool ok, const char *fmt, ... )
{
	char buf[400];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	ALERT( at_console, "TFGHOSTSFTEST stage=%s %s %s\n", stage, buf, ok ? "ok" : "FAIL" );
	if( ok )
		g_pass++;
	else
		g_fail++;
	ALERT( at_console, "TFGHOSTSFTEST summary pass=%d fail=%d\n", g_pass, g_fail );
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

// a floor spot dist u from the bot with a clear line from its eye to the target's body; also a clear stretch of 60 u each side across the line for the treadmill
bool FindSpot( CBasePlayer *bot, CBasePlayer *tgt, const Vector &botOrg, float dist, Vector &org, float &yaw )
{
	const Vector eye = botOrg + bot->pev->view_ofs;
	for( int k = 0; k < 72; k++ )
	{
		const float r = k * 5.0f / kRad2Deg;
		Vector o;
		if( !FloorSpot( botOrg + Vector( cosf( r ), sinf( r ), 0 ) * dist, tgt, o ))
			continue;
		bool clear = true;
		const float zs[3] = { 28.0f, 0.0f, -30.0f };
		for( int z = 0; z < 3 && clear; z++ )
		{
			TraceResult tr;
			UTIL_TraceLine( eye, o + Vector( 0, 0, zs[z] ), ignore_monsters, bot->edict(), &tr );
			clear = tr.flFraction >= 1.0f;
		}
		const Vector across( -sinf( r ), cosf( r ), 0 );
		for( int s = -1; s <= 1 && clear; s += 2 )
		{
			Vector side;
			clear = FloorSpot( o + across * ( 60.0f * s ) - Vector( 0, 0, 36.0f ), tgt, side ) && fabsf( side.z - o.z ) < 18.0f;
		}
		if( !clear )
			continue;
		org = o;
		yaw = r * kRad2Deg;
		return true;
	}
	return false;
}

bool Place( CBasePlayer *bot, CBasePlayer *tgt, float dist, float &yaw )
{
	static const char *const kSpawns[] = { "info_player_deathmatch", "info_player_start", "info_player_terrorist", "info_player_counterterrorist", "info_target" };
	for( int c = 0; c < 5; c++ )
	{
		edict_t *e = nullptr;
		while( !FNullEnt( e = FIND_ENTITY_BY_CLASSNAME( e, kSpawns[c] )))
		{
			Vector botOrg, org;
			if( !FloorSpot( e->v.origin, bot, botOrg ))
				continue;
			if( FindSpot( bot, tgt, botOrg, dist, org, yaw ))
			{
				UTIL_SetOrigin( bot, botOrg );
				UTIL_SetOrigin( tgt, org );
				return true;
			}
		}
	}
	return false;
}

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

void Cmd_TestGhostSf_f( void )
{
	if( CMD_ARGC() < 4 )
	{
		ALERT( at_console, "usage: tf_test_ghostsf <sf bot#> <ghost#> setup <code> <m> <front|back|side> <still|walk|run> | hit | strike | evict | flash | check <what> | status\n" );
		return;
	}
	CBasePlayer *bot = (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 1 )));
	CBasePlayer *gh = (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 2 )));
	CTfBot *bb = bot ? tf_bot_manager::Find( bot->entindex()) : nullptr;
	if( !bb || !gh || !bot->IsAlive() || !gh->IsAlive() || bot == gh )
	{
		Line( "args", false, "no living bot %s or ghost %s", CMD_ARGV( 1 ), CMD_ARGV( 2 ));
		return;
	}
	CTfBot *gb = tf_bot_manager::Find( gh->entindex());
	const char *stage = CMD_ARGV( 3 );
	const float now = gpGlobals->time;
	const int gi = gh->entindex();
	const float distM = ( gh->pev->origin - bot->pev->origin ).Length() / kUnitsPerMeter;
	const CTfBot::GhostSense &g = bb->GhostNow();

	if( !strcmp( stage, "setup" ) && CMD_ARGC() >= 8 )
	{
		const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindByCode( CMD_ARGV( 4 ));
		if( !we )
		{
			Line( "setup", false, "no weapon %s", CMD_ARGV( 4 ));
			return;
		}
		const float dist = (float)atof( CMD_ARGV( 5 )) * kUnitsPerMeter;
		const char *where = CMD_ARGV( 6 ), *how = CMD_ARGV( 7 );
		bot->RemoveAllItems( FALSE );
		if( const tf_weapon_registry::WeaponEntry *kn = tf_weapon_registry::FindByCode( "knife" ))
			bot->TF_GiveWeapon( *kn );
		bot->TF_GiveWeapon( *we );
		bot->SelectItem( we->classname, tf_weapon_switch::How::Instant );
		bb->ClearKnowledge();
		bb->TestGhostReset();
		CVAR_SET_FLOAT( "tf_dev_ghost_probe", ( CMD_ARGC() >= 9 && !strcmp( CMD_ARGV( 8 ), "probe" )) ? 1.0f : 0.0f );		// P15cl.3: probing only when asked
		bb->SetPaused( false );
		bb->SetStand( true );
		bb->SetDuck( false );
		bot->pev->health = 1000.0f;
		bot->pev->flags |= FL_GODMODE;
		gh->pev->health = 1000.0f;
		gh->pev->flags &= ~( FL_GODMODE | FL_NOTARGET );
		if( gb )
		{
			gb->ClearKnowledge();
			gb->SetPaused( true );
			gb->SetStand( true );
		}
		if( INDEXENT( 1 ) && !FNullEnt( INDEXENT( 1 )) && bot->entindex() != 1 && gh->entindex() != 1 )
			INDEXENT( 1 )->v.flags |= FL_NOTARGET | FL_GODMODE;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
			if( i != bot->entindex() && i != gi )
				if( CTfBot *ob = tf_bot_manager::Find( i ))
					ob->SetPaused( true );
		float yaw = 0.0f;
		if( !Place( bot, gh, dist, yaw ))
		{
			Line( "setup", false, "no clear line of %.0f u on this map", dist );
			return;
		}
		float face = yaw;
		if( !strcmp( where, "back" ))
			face = yaw + 180.0f;
		else if( !strcmp( where, "side" ))
			face = yaw + 90.0f;
		Refill( bot );
		bot->pev->velocity = g_vecZero;
		gh->pev->velocity = g_vecZero;
		bb->SetView( face );
		bot->pev->angles = Vector( 0, face, 0 );
		bot->pev->v_angle = bot->pev->angles;
		bot->pev->fixangle = 1;
		CVAR_SET_FLOAT( "tf_bot_unlimited_ammo", 1.0f );
		// everyone else goes 90 m away (a paused bot standing near would be noticed or heard instead)
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !o || !o->IsPlayer() || !o->IsAlive() || i == 1 || i == bot->entindex() || i == gi )
				continue;
			Vector farSpot;
			for( int k = 0; k < 72; k++ )
				if( FloorSpot( bot->pev->origin + Vector( cosf( k * 5.0f / kRad2Deg ), sinf( k * 5.0f / kRad2Deg ), 0 ) * ( 90.0f * kUnitsPerMeter ), o, farSpot ))
				{
					UTIL_SetOrigin( o, farSpot );
					break;
				}
			o->pev->velocity = g_vecZero;
		}
		if( g_tread.ghost > 0 )
			tf_ghost_server::DevSetDrive( g_tread.ghost, 0.0f, 0.0f );		// the treadmill of the last scenario stops
		g_tread.on = strcmp( how, "still" ) != 0;
		if( !g_tread.on )
			tf_ghost_server::DevSetState( gh, true, -100.0f );	// a ghost that stands still from the start (a fresh placement would count as moving for 0.3 s)
		g_tread.ghost = gi;
		g_tread.anchor = gh->pev->origin;
		const float r = yaw / kRad2Deg;
		g_tread.along = Vector( -sinf( r ), cosf( r ), 0 );
		g_tread.speed = !strcmp( how, "run" ) ? 175.0f : 70.0f;
		g_tread.sign = 1.0f;
		g_botIdx = bot->entindex();
		g_setupAt = now;
		Line( "setup", true, "bot=%d ghost=%d weapon=%s dist=%.2fm where=%s how=%s sfbot=%d rebel=%d", bot->entindex(), gi, we->classname, ( gh->pev->origin - bot->pev->origin ).Length() / kUnitsPerMeter, where, how,
			bot->m_tfTeam == tf_teams::Team::SpecialForce ? 1 : 0, gh->m_tfTeam == tf_teams::Team::Rebel ? 1 : 0 );
		return;
	}
	if( !strcmp( stage, "hit" ))
	{
		const float before = gh->pev->health;
		gh->TakeDamage( bot->pev, bot->pev, 8.0f, DMG_BULLET | DMG_NEVERGIB );
		Line( "hit", gh->pev->health < before, "ghost health %.0f -> %.0f phase=%s until=%.2f now=%.2f", before, gh->pev->health, CheckPhaseName( g.check.phase ), g.check.attackUntil, now );
		return;
	}
	if( !strcmp( stage, "strike" ))
	{
		bot->pev->flags &= ~FL_GODMODE;
		const float before = bot->pev->health;
		bot->TakeDamage( gh->pev, gh->pev, 5.0f, DMG_BULLET | DMG_NEVERGIB );
		bot->pev->flags |= FL_GODMODE;
		Line( "strike", bot->pev->health < before, "bot health %.0f -> %.0f since-hit=%.2f", before, bot->pev->health, bb->SinceHitByGhost( gi, now ));
		return;
	}
	if( !strcmp( stage, "mate" ) && CMD_ARGC() >= 6 )
	{
		CBasePlayer *mate = (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 4 )));
		const float dist = (float)atof( CMD_ARGV( 5 )) * kUnitsPerMeter;
		bool ok = false;
		if( mate && mate->IsAlive() && mate != bot && mate != gh )
		{
			for( int k = 0; k < 72 && !ok; k++ )
			{
				const float r = k * 5.0f / kRad2Deg;
				Vector o;
				if( !FloorSpot( gh->pev->origin + Vector( cosf( r ), sinf( r ), 0 ) * dist, mate, o ))
					continue;
				TraceResult tr;
				UTIL_TraceLine( o + mate->pev->view_ofs, gh->pev->origin + Vector( 0, 0, 28 ), ignore_monsters, mate->edict(), &tr );
				if( tr.flFraction < 1.0f )
					continue;
				UTIL_SetOrigin( mate, o );
				mate->pev->velocity = g_vecZero;
				mate->pev->flags |= FL_GODMODE;
				if( CTfBot *mb = tf_bot_manager::Find( mate->entindex()))
				{
					mb->ClearKnowledge();
					mb->TestGhostReset();
					mb->SetPaused( true );
				}
				ok = true;
			}
		}
		Line( "mate", ok, "slot=%s %.1fm from the ghost, sf=%d", CMD_ARGV( 4 ), dist / kUnitsPerMeter, mate && mate->m_tfTeam == tf_teams::Team::SpecialForce ? 1 : 0 );
		return;
	}
	if( !strcmp( stage, "evict" ))
	{
		g_tread.on = false;
		tf_ghost_server::DevSetDrive( gi, 0.0f, 0.0f );
		gh->pev->velocity = g_vecZero;
		Vector org;
		bool ok = false;
		for( int k = 0; k < 72 && !ok; k++ )
		{
			const float r = k * 5.0f / kRad2Deg;
			ok = FloorSpot( bot->pev->origin + Vector( cosf( r ), sinf( r ), 0 ) * ( 90.0f * kUnitsPerMeter ), gh, org );
		}
		if( ok )
			UTIL_SetOrigin( gh, org );
		Line( "evict", ok, "ghost now %.1fm away", ( gh->pev->origin - bot->pev->origin ).Length() / kUnitsPerMeter );
		return;
	}
	if( !strcmp( stage, "cam" ))
	{
		CBasePlayer *host = (CBasePlayer *)UTIL_PlayerByIndex( 1 );
		if( !host || host == bot || host == gh )
		{
			Line( "cam", false, "no host" );
			return;
		}
		const float back = CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 150.0f, up = CMD_ARGC() > 5 ? (float)atof( CMD_ARGV( 5 )) : 40.0f, side = CMD_ARGC() > 6 ? (float)atof( CMD_ARGV( 6 )) : 50.0f;
		Vector f = gh->pev->origin - bot->pev->origin;
		f.z = 0.0f;
		f = f.Length() > 1.0f ? f * ( 1.0f / f.Length()) : Vector( 1, 0, 0 );
		const Vector right( f.y, -f.x, 0.0f );
		host->pev->movetype = MOVETYPE_NOCLIP;
		host->pev->solid = SOLID_NOT;
		host->pev->flags |= FL_GODMODE | FL_NOTARGET;
		const Vector at = bot->pev->origin - f * back + right * side + Vector( 0, 0, up );
		UTIL_SetOrigin( host, at );
		host->pev->velocity = g_vecZero;
		const Vector look = gh->pev->origin - at;
		Vector ang;
		VEC_TO_ANGLES( look, ang );
		host->pev->angles = Vector( -ang.x, ang.y, 0 );
		host->pev->v_angle = host->pev->angles;
		host->pev->fixangle = 1;
		Line( "cam", true, "host behind bot %d looking at the ghost", bot->entindex());
		return;
	}
	if( !strcmp( stage, "flash" ))
	{
		tf_bot_manager::OnPlayerFlashed( bot, 1.0f, 1.0f, 4.0f, bot->pev->origin + Vector( 40, 0, 0 ));
		Line( "flash", bb->SightNow( now ) != Sight::Clear, "sight=%d", (int)bb->SightNow( now ));
		return;
	}
	if( !strcmp( stage, "status" ))
	{
		const Entry *k = bb->Mem().LastKnown( gi );
		ALERT( at_console, "TFGHOSTSFTEST status ghost-speed=%.1f still=%d tread=%d alive=%d isghost=%d ground=%d movetype=%d flags=%x org=%.0f,%.0f,%.0f\n", sqrtf( gh->pev->velocity.x * gh->pev->velocity.x + gh->pev->velocity.y * gh->pev->velocity.y ), tf_ghost_server::IsStill( gh ) ? 1 : 0, g_tread.on ? 1 : 0, gh->IsAlive() ? 1 : 0, tf_ghost_server::IsGhost( gh ) ? 1 : 0, ( gh->pev->flags & FL_ONGROUND ) ? 1 : 0, (int)gh->pev->movetype, (unsigned)gh->pev->flags, gh->pev->origin.x, gh->pev->origin.y, gh->pev->origin.z );
		ALERT( at_console, "TFGHOSTSFTEST status phase=%s dist=%.2fm known=%s noticedAgo=%.2f cue=%.2f shots=%d checks=%d attacks=%d lastHit=%.2f until=%.2f end=%.2f modes=%d task=%s\n", CheckPhaseName( g.check.phase ), distM,
			k ? ( k->src == KnowSource::Seen ? "seen" : "other" ) : "none", now - g.noticedAt[gi], now - g.cueAt[gi], bb->GhostShotsFired(), bb->GhostChecksStarted(), bb->GhostAttacksStarted(), bb->GhostLastHitAt(),
			bb->GhostLastAttackUntil(), bb->GhostLastAttackEnd(), bb->GhostModeMask(), bb->TaskName());
		return;
	}
	if( !strcmp( stage, "check" ) && CMD_ARGC() >= 5 )
	{
		const char *what = CMD_ARGV( 4 );
		const Entry *k = bb->Mem().LastKnown( gi );
		if( !strcmp( what, "unknown" ))
		{
			Line( "unknown", k == nullptr && g.noticedAt[gi] < 0.0f, "dist=%.2fm known=%s", distM, k ? "yes" : "no" );
			return;
		}
		if( !strcmp( what, "notice" ) && CMD_ARGC() >= 6 )
		{
			const bool noticed = g.noticedAt[gi] > 0.0f && !( k && k->src == KnowSource::Heard );		// P15cl.3: a glimpsed (walking) ghost is noticed but has no memory entry
			const bool want = strcmp( CMD_ARGV( 5 ), "none" ) != 0;
			Line( "notice", noticed == want, "expect=%s noticed=%d dist=%.2fm since-hit=%.2f", CMD_ARGV( 5 ), noticed ? 1 : 0, distM, bb->SinceHitByGhost( gi, now ));
			return;
		}
		if( !strcmp( what, "cue" ))
		{
			Line( "cue", g.cueAt[gi] > g_setupAt, "dist=%.2fm cue-age=%.2f", distM, now - g.cueAt[gi] );
			return;
		}
		if( !strcmp( what, "nocue" ))
		{
			Line( "nocue", g.cueAt[gi] < g_setupAt, "dist=%.2fm checks=%d", distM, bb->GhostChecksStarted());
			return;
		}
		if( !strcmp( what, "shots" ) && CMD_ARGC() >= 7 )
		{
			const int n = bb->GhostShotsFired();
			Line( "shots", n >= atoi( CMD_ARGV( 5 )) && n <= atoi( CMD_ARGV( 6 )), "shots=%d expect=%s-%s checks=%d", n, CMD_ARGV( 5 ), CMD_ARGV( 6 ), bb->GhostChecksStarted());
			return;
		}
		if( !strcmp( what, "mode" ) && CMD_ARGC() >= 6 )
		{
			const int m = bb->GhostModeMask();
			const bool semi = ( m & tf_trigger::kSemi ) != 0, autos = ( m & ( tf_trigger::kFullAuto | tf_trigger::kBurst )) != 0;
			const bool ok = !strcmp( CMD_ARGV( 5 ), "tap" ) ? ( autos && !semi ) : semi && !autos;
			Line( "mode", bb->GhostShotsFired() > 0 && ok, "expect=%s semi=%d auto=%d shots=%d", CMD_ARGV( 5 ), semi ? 1 : 0, autos ? 1 : 0, bb->GhostShotsFired());
			return;
		}
		if( !strcmp( what, "attack" ))
		{
			Line( "attack", g.check.phase == CheckPhase::Attack, "phase=%s until-in=%.2f attacks=%d", CheckPhaseName( g.check.phase ), g.check.attackUntil - now, bb->GhostAttacksStarted());
			return;
		}
		if( !strcmp( what, "attackend" ) && CMD_ARGC() >= 6 )
		{
			const float want = (float)atof( CMD_ARGV( 5 )), got = bb->GhostLastAttackEnd() - bb->GhostLastHitAt();
			Line( "attackend", g.check.phase == CheckPhase::Listen && bb->GhostLastAttackEnd() > bb->GhostLastHitAt() && fabsf( got - want ) < 0.4f, "last-hit-to-end=%.2fs expect=%.1fs phase=%s", got, want, CheckPhaseName( g.check.phase ));
			return;
		}
		const CTfBot::GhostProbe &pr = bb->GhostProbeNow();
		if( !strcmp( what, "probe" ) && CMD_ARGC() >= 6 )
		{
			Line( "probe", pr.probes >= atoi( CMD_ARGV( 5 )) && pr.probeShots > 0, "probes=%d probe-shots=%d min=%s last-dist=%.1fm score=%.1f behind=%d evidence=%d narrow=%d", pr.probes, pr.probeShots, CMD_ARGV( 5 ), pr.lastProbeDist / kUnitsPerMeter, pr.lastProbeScore,
				pr.lastProbeBehind ? 1 : 0, pr.lastProbeEvidence ? 1 : 0, pr.lastProbeNarrow ? 1 : 0 );
			return;
		}
		if( !strcmp( what, "noprobe" ))
		{
			Line( "noprobe", pr.probes == 0 && pr.probeShots == 0, "probes=%d probe-shots=%d", pr.probes, pr.probeShots );
			return;
		}
		if( !strcmp( what, "probepoint" ))
		{
			const Vector pt( pr.lastPoint.x, pr.lastPoint.y, pr.lastPoint.z + 28.0f );
			const Vector eye = bot->EyePosition();
			const float d = ( pt - eye ).Length() / kUnitsPerMeter;
			TraceResult tr;
			UTIL_TraceLine( eye, pt, ignore_monsters, bot->edict(), &tr );
			bool mate = false;
			for( int i = 1; i <= gpGlobals->maxClients; i++ )
			{
				CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( i );
				if( o && o != bot && o->IsAlive() && o->m_tfTeam == bot->m_tfTeam && ( o->pev->origin - Vector( pr.lastPoint.x, pr.lastPoint.y, pr.lastPoint.z )).Length() < 2.0f * kUnitsPerMeter )
					mate = true;
			}
			Line( "probepoint", pr.probes > 0 && d >= 2.95f && d <= 15.05f && tr.flFraction >= 1.0f && !mate, "probes=%d dist=%.1fm clear=%d teammate-near=%d", pr.probes, d, tr.flFraction >= 1.0f ? 1 : 0, mate ? 1 : 0 );
			return;
		}
		if( !strcmp( what, "teamcue" ) && CMD_ARGC() >= 6 )
		{
			CTfBot *tb = tf_bot_manager::Find( atoi( CMD_ARGV( 5 )));
			Line( "teamcue", tb && tb->GhostProbeNow().teamCues > 0, "slot=%s team-cues=%d", CMD_ARGV( 5 ), tb ? tb->GhostProbeNow().teamCues : -1 );
			return;
		}
		if( !strcmp( what, "glimpse" ))
		{
			Line( "glimpse", pr.glimpses > 0, "glimpses=%d dist=%.2fm", pr.glimpses, distM );
			return;
		}
		if( !strcmp( what, "guess" ))
		{
			const float off = sqrtf(( pr.lastGuessPoint.x - g.check.point.x ) * ( pr.lastGuessPoint.x - g.check.point.x ) + ( pr.lastGuessPoint.y - g.check.point.y ) * ( pr.lastGuessPoint.y - g.check.point.y ));
			const bool differ = pr.lastGuessPoint.x != pr.prevGuessPoint.x || pr.lastGuessPoint.y != pr.prevGuessPoint.y;
			Line( "guess", pr.guesses >= 2 && differ && off <= pr.lastGuessRadius + 1.0f, "guesses=%d rounds=%d differ=%d off=%.0fu radius=%.0fu", pr.guesses, pr.guessRounds, differ ? 1 : 0, off, pr.lastGuessRadius );
			return;
		}
		if( !strcmp( what, "focus" ) && CMD_ARGC() >= 6 )
		{
			const bool focused = k && k->src == KnowSource::Seen && now - k->time < 1.0f;
			Line( "focus", focused == ( strcmp( CMD_ARGV( 5 ), "yes" ) == 0 ), "expect=%s seen-target=%d dist=%.2fm", CMD_ARGV( 5 ), focused ? 1 : 0, distM );
			return;
		}
		if( !strcmp( what, "nocheck" ))
		{
			Line( "nocheck", bb->GhostChecksStarted() == 0 && bb->GhostShotsFired() == 0, "checks=%d shots=%d sight=%d", bb->GhostChecksStarted(), bb->GhostShotsFired(), (int)bb->SightNow( now ));
			return;
		}
	}
	ALERT( at_console, "tf_test_ghostsf: unknown stage %s\n", stage );
}
}

// every frame (tf_bot_manager::Frame): the ghost of the test walks or runs to and fro across the line (+-40 u), so he is moving, on the ground and (running) heard
void TF_GhostSf_TestFrame( void )
{
	if( !g_tread.on )
		return;
	CBasePlayer *gh = (CBasePlayer *)UTIL_PlayerByIndex( g_tread.ghost );
	if( !gh || !gh->IsAlive())
	{
		g_tread.on = false;
		return;
	}
	const float off = DotProduct( gh->pev->origin - g_tread.anchor, g_tread.along );
	if( off > 40.0f )
		g_tread.sign = -1.0f;
	else if( off < -40.0f )
		g_tread.sign = 1.0f;
	const Vector dir = g_tread.along * g_tread.sign;
	tf_ghost_server::DevSetDrive( g_tread.ghost, g_tread.speed, atan2f( dir.y, dir.x ) * kRad2Deg );		// applied by tf_ghost_server::Frame right before it measures his speed
}

void TF_Bot_RegisterGhostSfTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_ghostsf", Cmd_TestGhostSf_f );
}
#endif // TF_DEV_TESTS
