/*
tf_spectate.cpp - Tactical Force P15ca.15: the spectator mode of a dead player in a team round (see the header and TACTICAL_FORCE.md "Spectator mode (P15ca.15)")

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "user_messages.h"
#include "gamerules/gamerules.h"
#include "gamerules/tf_mode.h"
#include "tf_spectate.h"
#include "tf_spectate_rules.h"
#include "tf_build.h"
#include "tf_ghost_server.h"
#include "tf_zombie_server.h"	// P15cr.1
#include "tf_viewmodel_opacity.h"
#include "bot/tf_bot_manager.h"
#include "pm_defs.h"
#include "entity_state.h"
#include <string.h>

using namespace tf_spectate_rules;

static_assert( OBS_IN_EYE == 4 && OBS_CHASE_FREE == 2 && OBS_ROAMING == 3 && OBS_NONE == 0, "tf_spectate_rules::ObsMode must match pm_defs.h" );

cvar_t tf_spectate_mode_cvar = { "tf_spectate_mode", "team", FCVAR_SERVER };	// team | all | free

namespace
{
struct State
{
	bool active = false;
	View view = View::DeathView;
	int target = 0;			// player index, 0 = none
	float targetDiedAt = -1.0f;	// when the watched player was first seen dead
	float nextDeathRetry = 0.0f;
	int sentView = -1, sentTarget = -1, sentSetting = -1, sentHealth = -1;
};
State g_state[33];

const char *ViewName( View v )
{
	switch( v )
	{
	case View::InEye: return "eye";
	case View::Chase: return "chase";
	case View::Roam: return "roam";
	default: return "death";
	}
}

const char *SettingName( Setting s )
{
	return CvarValue( s );
}

Setting ReadSetting( void )
{
	return FromCvar( CVAR_GET_STRING( "tf_spectate_mode" ));
}

CBasePlayer *PlayerAt( int index )
{
	if( index < 1 || index > gpGlobals->maxClients )
		return nullptr;
	CBaseEntity *e = UTIL_PlayerByIndex( index );
	if( !e || !e->IsPlayer() || !e->pev || !STRING( e->pev->netname )[0] )
		return nullptr;
	return (CBasePlayer *)e;
}

bool IsHuman( const CBasePlayer *pl )
{
	return pl && !FBitSet( pl->pev->flags, FL_FAKECLIENT ) && !tf_bot_manager::IsBot( pl );	// bots never spectate
}

int Team( const CBasePlayer *p )
{
	return (int)p->m_tfTeam;
}

// everybody the spectator could watch (alive or not: a dead target is still found for his slot in the order)
int BuildCandidates( CBasePlayer *spec, Candidate *out )
{
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients && n < 32; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( !p || p == spec )
			continue;
		Candidate c;
		c.index = i;
		c.team = Team( p );
		c.alive = p->IsAlive() && !( p->m_afPhysicsFlags & PFLAG_OBSERVER ) && !( p->pev->flags & FL_SPECTATOR );
		c.bot = FBitSet( p->pev->flags, FL_FAKECLIENT ) != 0;
		c.distToBody = ( p->pev->origin - spec->pev->origin ).Length();
		c.isKiller = spec->m_iTfKillerIndex == i;
		out[n++] = c;
	}
	return n;
}

void SendState( CBasePlayer *pl, State &s, Setting setting )
{
	CBasePlayer *t = PlayerAt( s.target );
	const int health = t && t->IsAlive() ? (int)( t->pev->health > 255.0f ? 255.0f : ( t->pev->health < 1.0f ? 1.0f : t->pev->health )) : 0;
	if( s.sentView == (int)s.view && s.sentTarget == s.target && s.sentSetting == (int)setting && s.sentHealth == health )
		return;
	s.sentView = (int)s.view;
	s.sentTarget = s.target;
	s.sentSetting = (int)setting;
	s.sentHealth = health;
	MESSAGE_BEGIN( MSG_ONE, gmsgTFSpec, NULL, pl->pev );
		WRITE_BYTE( (int)s.view );
		WRITE_BYTE( s.target );
		WRITE_BYTE( (int)setting );
		WRITE_BYTE( health );
	MESSAGE_END();
}

void SendCurrentAnim( CBasePlayer *spec, CBasePlayer *t )
{
	if( !t )
		return;
	MESSAGE_BEGIN( MSG_ONE, SVC_WEAPONANIM, NULL, spec->pev );
		WRITE_BYTE( t->pev->weaponanim );
		WRITE_BYTE( 0 );
	MESSAGE_END();
}

// the engine fields of the spectator for the current view
void ApplyView( CBasePlayer *pl, State &s, bool snapAngles )
{
	pl->pev->iuser1 = ObsMode( s.view );
	pl->pev->iuser2 = s.view == View::Roam || s.view == View::DeathView ? 0 : s.target;
	pl->pev->movetype = s.view == View::Roam ? MOVETYPE_NOCLIP : MOVETYPE_NONE;
	if( snapAngles )
		pl->SnapEyeAngles( pl->pev->v_angle );
}

void SetTarget( CBasePlayer *pl, State &s, int target, const char *why )
{
	s.target = target;
	s.targetDiedAt = -1.0f;
	ALERT( at_console, "TFSPECTATE target player=%d target=%d why=%s\n", pl->entindex(), target, why );
	if( s.view == View::DeathView || s.view == View::Roam )
		if( target )
		{
			s.view = View::InEye;
			ALERT( at_console, "TFSPECTATE view player=%d view=%s\n", pl->entindex(), ViewName( s.view ));
		}
	ApplyView( pl, s, false );
	if( s.view == View::InEye )
		SendCurrentAnim( pl, PlayerAt( target ));
}

// no target: Free look flies from where the camera is, the other settings show today's fixed death view (up in the air above the body)
void EnterNoTarget( CBasePlayer *pl, State &s, Setting setting )
{
	s.target = 0;
	s.targetDiedAt = -1.0f;
	if( setting == Setting::FreeLook )
	{
		s.view = View::Roam;
		ApplyView( pl, s, true );
	}
	else
	{
		s.view = View::DeathView;
		TraceResult tr;
		UTIL_TraceLine( pl->pev->origin, pl->pev->origin + Vector( 0, 0, 128 ), ignore_monsters, pl->edict(), &tr );
		pl->pev->view_ofs = g_vecZero;
		UTIL_SetOrigin( pl, tr.vecEndPos );
		pl->pev->v_angle = UTIL_VecToAngles( pl->pev->origin - tr.vecEndPos );
		pl->pev->v_angle.x = 90.0f;	// looking down at the corpse
		ApplyView( pl, s, true );
	}
	ALERT( at_console, "TFSPECTATE view player=%d view=%s\n", pl->entindex(), ViewName( s.view ));
}

void Follow( CBasePlayer *pl, CBasePlayer *t )
{
	// S8: the spectator's origin and eye ARE the watched player's, so the engine's PVS and the anti-wallhack view point are his
	UTIL_SetOrigin( pl, t->pev->origin );
	pl->pev->view_ofs = t->pev->view_ofs;
	if( t->pev->flags & FL_DUCKING )
		pl->pev->flags |= FL_DUCKING;
	else
		pl->pev->flags &= ~FL_DUCKING;
	pl->pev->v_angle = t->pev->v_angle;
	pl->pev->angles = t->pev->angles;
	pl->pev->velocity = g_vecZero;
}
}

namespace tf_spectate
{
void RegisterCvars( void )
{
	CVAR_REGISTER( &tf_spectate_mode_cvar );
#ifdef TF_DEV_TESTS
	RegisterDevCommands();
#endif
}

bool IsSpectating( const CBasePlayer *pl )
{
	const int i = pl ? const_cast<CBasePlayer *>( pl )->entindex() : 0;
	return i >= 1 && i < 33 && g_state[i].active;
}

int WatchedPlayer( const CBasePlayer *pl )
{
	if( !IsSpectating( pl ))
		return 0;
	const State &s = g_state[const_cast<CBasePlayer *>( pl )->entindex()];
	return ( s.view == View::InEye || s.view == View::Chase ) ? s.target : 0;
}

bool MayStart( CBasePlayer *pl, float holdUntil )
{
	if( !pl || IsSpectating( pl ) || !IsHuman( pl ) || !g_pGameRules || !g_pGameRules->IsMultiplayer() )
		return false;
	if( pl->pev->deadflag < DEAD_DEAD )
		return false;
	if( !Applies( g_pGameRules->Mode()->Kind() ))
		return false;
	if( g_pGameRules->FPlayerCanRespawn( pl ))
		return false;
	return StartDue( gpGlobals->time, pl->m_flTfDiedAt, holdUntil );
}

void Start( CBasePlayer *pl )
{
	State &s = g_state[pl->entindex()];
	s = State();
	s.active = true;
	const Setting setting = ReadSetting();

	pl->m_afPhysicsFlags |= PFLAG_OBSERVER;
	pl->pev->solid = SOLID_NOT;
	pl->pev->takedamage = DAMAGE_NO;
	pl->pev->modelindex = 0;
	pl->pev->view_ofs = g_vecZero;

	Candidate c[32];
	const int n = BuildCandidates( pl, c );
	const int first = FirstTarget( setting, Team( pl ), c, n );
	const char *why = "none";
	if( first )
		why = pl->m_iTfKillerIndex == first ? "killer" : "nearest";
	if( first )
	{
		s.target = first;
		s.view = View::InEye;
		ApplyView( pl, s, false );
		SendCurrentAnim( pl, PlayerAt( first ));
	}
	else
		EnterNoTarget( pl, s, setting );
	ALERT( at_console, "TFSPECTATE start player=%d setting=%s target=%d view=%s why=%s name=%s fake=%d\n", pl->entindex(), SettingName( setting ), s.target, ViewName( s.view ), why, STRING( pl->pev->netname ), FBitSet( pl->pev->flags, FL_FAKECLIENT ) ? 1 : 0 );
	SendState( pl, s, setting );
}

void Stop( CBasePlayer *pl, const char *why )
{
	if( !pl )
		return;
	const int i = pl->entindex();
	if( i < 1 || i >= 33 || !g_state[i].active )
		return;
	g_state[i] = State();
	pl->pev->iuser1 = 0;
	pl->pev->iuser2 = 0;
	pl->m_afPhysicsFlags &= ~PFLAG_OBSERVER;
	if( !FBitSet( pl->pev->flags, FL_FAKECLIENT ) && pl->pev->netname )
	{
		MESSAGE_BEGIN( MSG_ONE, gmsgTFSpec, NULL, pl->pev );
			WRITE_BYTE( (int)View::DeathView );
			WRITE_BYTE( 0 );
			WRITE_BYTE( 0 );
			WRITE_BYTE( 0 );
		MESSAGE_END();
	}
	ALERT( at_console, "TFSPECTATE stop player=%d why=%s\n", i, why );
}

void OnDisconnect( CBasePlayer *pl )
{
	if( !pl )
		return;
	const int gone = pl->entindex();
	if( IsSpectating( pl ))
	{
		g_state[gone] = State();
		g_state[gone].active = false;
		pl->pev->iuser1 = pl->pev->iuser2 = 0;
		ALERT( at_console, "TFSPECTATE stop player=%d why=disconnect\n", gone );
	}
	// a spectator watching him moves on in his next Think (the target is gone)
}

void Think( CBasePlayer *pl )
{
	if( !IsSpectating( pl ))
		return;
	State &s = g_state[pl->entindex()];
	const Setting setting = ReadSetting();
	const float now = gpGlobals->time;
	Candidate c[32];
	int n = BuildCandidates( pl, c );
	const int team = Team( pl );

	// a setting changed at run time applies at once
	if( setting != Setting::FreeLook && s.view == View::Roam )
	{
		s.view = View::InEye;
		const int t = s.target ? s.target : FirstTarget( setting, team, c, n );
		if( t )
		{
			SetTarget( pl, s, t, "next" );
			ALERT( at_console, "TFSPECTATE view player=%d view=%s\n", pl->entindex(), ViewName( s.view ));
		}
		else
			EnterNoTarget( pl, s, setting );
	}

	const int pressed = pl->m_afButtonPressed;
	if( pressed & IN_ATTACK )
	{
		const int t = NextTarget( setting, team, c, n, s.target, 1 );
		if( t )
			SetTarget( pl, s, t, "next" );
	}
	else if( pressed & IN_ATTACK2 )
	{
		const int t = NextTarget( setting, team, c, n, s.target, -1 );
		if( t )
			SetTarget( pl, s, t, "prev" );
	}
	if( pressed & IN_JUMP )
	{
		View v = NextView( setting, s.view );
		if( v == View::DeathView )
			v = View::InEye;
		if(( v == View::InEye || v == View::Chase ) && !s.target )
		{
			const int t = FirstTarget( setting, team, c, n );
			if( t )
				s.target = t;
			else
				v = s.view;	// nothing to watch: no change
		}
		if( v != s.view )
		{
			if( v == View::Roam )
			{
				// the free camera starts a little behind the watched player's eye, not inside his body
				UTIL_MakeVectors( pl->pev->v_angle );
				UTIL_SetOrigin( pl, pl->pev->origin - gpGlobals->v_forward * 80.0f );
			}
			s.view = v;
			ApplyView( pl, s, v == View::Roam );
			if( v == View::InEye )
				SendCurrentAnim( pl, PlayerAt( s.target ));
			ALERT( at_console, "TFSPECTATE view player=%d view=%s\n", pl->entindex(), ViewName( s.view ));
		}
	}

	// the watched player: gone, forbidden by the setting, or dead for 2 s
	if( s.target )
	{
		CBasePlayer *t = PlayerAt( s.target );
		bool lost = false;
		const char *why = "gone";
		if( !t || ( t->m_afPhysicsFlags & PFLAG_OBSERVER ))
			lost = true;
		else if( setting == Setting::TeamLocked && team != 0 && Team( t ) != 0 && Team( t ) != team )
		{
			lost = true;
			why = "next";
			ALERT( at_aiconsole, "TFSPECTATE refused player=%d candidate=%d why=enemy-team-locked\n", pl->entindex(), s.target );
		}
		else if( !t->IsAlive() )
		{
			if( s.targetDiedAt < 0.0f )
				s.targetDiedAt = now;
			if( SwitchAfterDeath( now, s.targetDiedAt ))
			{
				lost = true;
				why = "dead";
			}
		}
		else
			s.targetDiedAt = -1.0f;
		if( lost )
		{
			const int next = NextTarget( setting, team, c, n, s.target, 1 );
			if( next && next != s.target )
				SetTarget( pl, s, next, why );
			else
				EnterNoTarget( pl, s, setting );
		}
	}
	else if( s.view == View::DeathView && now >= s.nextDeathRetry )
	{
		// S5: nobody was allowed; look again twice a second
		s.nextDeathRetry = now + 0.5f;
		const int t = FirstTarget( setting, team, c, n );
		if( t )
			SetTarget( pl, s, t, "next" );
	}

	if( s.target && ( s.view == View::InEye || s.view == View::Chase ))
		if( CBasePlayer *t = PlayerAt( s.target ))
			Follow( pl, t );

	SendState( pl, s, setting );
}

void FillClientData( const CBasePlayer *pl, struct clientdata_s *cd )
{
	if( !IsSpectating( pl ))
		return;
	cd->vuser2.y = 0.0f;	// P15cr.1: no sprint effect for a spectator's own view; the in-eye view takes the watched zombie's
	cd->vuser2.x = 0.0f;	// P15cg.3: a spectator's own view model code is opaque; only the in-eye view takes the watched player's
	cd->vuser2.z = 0.0f;	// P15db.4: no ACOG on a spectator's own view; the in-eye view takes the watched player's
	const State &s = g_state[const_cast<CBasePlayer *>( pl )->entindex()];
	cd->iuser1 = pl->pev->iuser1;
	cd->iuser2 = pl->pev->iuser2;
	if( s.view == View::InEye )
	{
		CBasePlayer *t = PlayerAt( s.target );
		if( t )
		{
			cd->viewmodel = t->pev->viewmodel ? MODEL_INDEX( STRING( t->pev->viewmodel )) : 0;
			cd->weaponanim = t->pev->weaponanim;
			cd->fov = t->pev->fov;
			cd->vuser2.y = tf_zombie_server::SkillActive( t ) ? 1.0f : 0.0f;	// P15cr.1: the watched zombie's sprint effect
			cd->vuser2.z = (float)(int)t->TF_HandScopeItem();	// P15db.4: the watched player's gun carries the ACOG or not
			cd->vuser2.x = (float)tf_viewmodel_opacity::EncodeCode( tf_viewmodel_opacity::SelfAmt( tf_ghost_server::ViewModelAmt( t ), t->pev->rendermode, t->pev->renderamt ));	// P15cg.3 (Q13)
			return;
		}
	}
	cd->viewmodel = 0;
}

void MirrorWeaponAnim( CBasePlayer *watched, int anim, int body )
{
	if( !watched )
		return;
	const int w = watched->entindex();
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		const State &s = g_state[i];
		if( !s.active || s.view != View::InEye || s.target != w )
			continue;
		CBasePlayer *spec = PlayerAt( i );
		if( !spec )
			continue;
		MESSAGE_BEGIN( MSG_ONE, SVC_WEAPONANIM, NULL, spec->pev );
			WRITE_BYTE( anim );
			WRITE_BYTE( body );
		MESSAGE_END();
	}
}
}

#ifdef TF_DEV_TESTS
// tf_test_spectate <stage> [team|all|free]: the staged run of the P15ca.15 evidence (a team round map with bots; player 1 is the host)
//   setup <setting>  sets tf_spectate_mode and kills the host           check   the host spectates an allowed target, the rules agree with the engine fields
//   cycle            presses next / previous 8 times, every target allowed targetdeath  kills the host's target; run targetdeath2 2.5 s later
//   targetdeath2     the view moved off the dead target                   roundend run after the round restart: the host is back
void TF_PlayerPitch_Hold( int index, float pitch );	// server/tf_player_pitch_test.cpp (P15cc.6)

namespace
{
int g_fail = 0;
int g_deadTarget = 0;

void Result( const char *stage, bool ok, const char *what )
{
	if( !ok )
		g_fail++;
	ALERT( at_console, "TFSPECTATETEST %s: %s %s\n", stage, ok ? "ok" : "FAIL", what );
}

void Cmd_TestSpectate_f( void )
{
	const char *stage = CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : "";
	CBasePlayer *host = PlayerAt( 1 );
	if( !host )
	{
		ALERT( at_console, "tf_test_spectate: needs player 1\n" );
		return;
	}
	const Setting setting = ReadSetting();
	Candidate c[32];
	const int n = BuildCandidates( host, c );
	State &s = g_state[1];

	if( !strcmp( stage, "setup" ))
	{
		g_fail = 0;
		char cmd[64];
		_snprintf( cmd, sizeof( cmd ), "tf_spectate_mode %s\n", CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "team" );
		SERVER_COMMAND( cmd );
		COMMAND_EXECUTE();
		host->pev->health = 0;
		host->Killed( host->pev, GIB_NEVER );
		Result( "setup", true, "host killed" );
	}
	else if( !strcmp( stage, "check" ))
	{
		Result( "check", s.active, "the host spectates" );
		if( !s.active )
			return;
		CBasePlayer *t = PlayerAt( s.target );
		Result( "check", t != nullptr || s.view == View::Roam, "has a target (or the free camera)" );
		if( t && s.view != View::Roam )
		{
			Result( "check", setting != Setting::TeamLocked || Team( t ) == Team( host ), "the target obeys the setting (no enemy under team)" );
			Result( "check", host->pev->iuser2 == s.target && host->pev->iuser1 == ObsMode( s.view ), "iuser1 / iuser2 follow the state" );
			Result( "check", ( host->pev->origin - t->pev->origin ).Length() < 40.0f, "the spectator is at the target (the culling point)" );
			{
				const Vector eyeSpec = host->pev->origin + host->pev->view_ofs, eyeTarget = t->pev->origin + t->pev->view_ofs;
				Result( "check", ( eyeSpec - eyeTarget ).Length() < 40.0f, "the culling point (spectator origin + view_ofs, what SetupVisibility and P13q read) is the target's eye" );
			}
			ALERT( at_console, "TFSPECTATETEST check: spectator-target distance %.1f view_ofs z %.1f target view_ofs z %.1f\n", ( host->pev->origin - t->pev->origin ).Length(), host->pev->view_ofs.z, t->pev->view_ofs.z );
		}
		Result( "check", ( host->m_afPhysicsFlags & PFLAG_OBSERVER ) != 0 && host->pev->solid == SOLID_NOT, "observer, not solid" );
		Result( "check", s.view != View::Roam || setting == Setting::FreeLook, "roam only under free look" );
		bool anyEnemy = false;
		for( int i = 0; i < n; i++ )
			anyEnemy = anyEnemy || ( c[i].alive && c[i].team != Team( host ));
		ALERT( at_console, "TFSPECTATETEST check: setting=%s target=%d view=%s enemiesAlive=%d fails=%d\n", SettingName( setting ), s.target, ViewName( s.view ), anyEnemy ? 1 : 0, g_fail );
	}
	else if( !strcmp( stage, "cycle" ))
	{
		int cur = s.target;
		bool allOk = true;
		bool sawEnemy = false;
		for( int k = 0; k < 8; k++ )
		{
			cur = NextTarget( setting, Team( host ), c, n, cur, k < 4 ? 1 : -1 );
			if( !cur )
				continue;
			CBasePlayer *t = PlayerAt( cur );
			allOk = allOk && t && t->IsAlive() && ( setting != Setting::TeamLocked || Team( t ) == Team( host ));
			sawEnemy = sawEnemy || ( t && Team( t ) != Team( host ));
		}
		Result( "cycle", allOk, "every cycled target is alive and allowed" );
		Result( "cycle", setting == Setting::TeamLocked ? !sawEnemy : true, "no enemy under team" );
		ALERT( at_console, "TFSPECTATETEST cycle: sawEnemy=%d\n", sawEnemy ? 1 : 0 );
		View v = View::InEye;
		bool roam = false;
		for( int k = 0; k < 6; k++ )
		{
			v = NextView( setting, v );
			roam = roam || v == View::Roam;
		}
		Result( "cycle", roam == ( setting == Setting::FreeLook ), "the view cycle reaches roam only under free look" );
	}
	else if( !strcmp( stage, "targetdeath" ))
	{
		CBasePlayer *t = PlayerAt( s.target );
		if( !t )
		{
			Result( "targetdeath", false, "no target" );
			return;
		}
		g_deadTarget = s.target;
		t->pev->health = 0;
		t->Killed( t->pev, GIB_NEVER );
		Result( "targetdeath", true, "target killed; run targetdeath2 in 2.5 s" );
	}
	else if( !strcmp( stage, "targetdeath2" ))
	{
		Result( "targetdeath2", s.active && s.target != g_deadTarget, "the view moved off the dead target" );
		CBasePlayer *t = PlayerAt( s.target );
		Result( "targetdeath2", !s.target || ( t && t->IsAlive()), "the new target is alive" );
	}
	else if( !strcmp( stage, "pitch" ) && CMD_ARGC() > 2 )
	{
		// P15cc.6 evidence: hold the watched player at this view pitch (tf_test_pitch hold)
		TF_PlayerPitch_Hold( s.target, (float)atof( CMD_ARGV( 2 )));
		ALERT( at_console, "TFSPECTATETEST pitch target=%d view=%s\n", s.target, ViewName( s.view ));
	}
	else if( !strcmp( stage, "roamat" ))
	{
		// P15cc.6 evidence: the free camera beside the watched player, looking at him side-on (the target's right side)
		CBasePlayer *t = PlayerAt( s.target );
		if( !t || s.view != View::Roam )
		{
			Result( "roamat", false, "needs a target and the roam view" );
			return;
		}
		const float dist = CMD_ARGC() > 2 ? (float)atof( CMD_ARGV( 2 )) : 110.0f;
		Vector fwd, right, up;
		UTIL_MakeVectorsPrivate( Vector( 0, t->pev->v_angle.y, 0 ), fwd, right, up );
		const Vector at = t->pev->origin + right * dist + Vector( 0, 0, 20 );
		UTIL_SetOrigin( host, at );
		const Vector d = t->pev->origin - at;
		host->pev->v_angle = host->pev->angles = Vector( 0, UTIL_VecToYaw( d ), 0 );
		host->pev->fixangle = 1;
		Result( "roamat", true, "camera placed" );
	}
	else if( !strcmp( stage, "roundend" ))
	{
		Result( "roundend", !s.active && host->pev->iuser1 == 0 && !( host->m_afPhysicsFlags & PFLAG_OBSERVER ), "the host is back after the round restart" );
	}
	else
		ALERT( at_console, "usage: tf_test_spectate setup <team|all|free> | check | cycle | targetdeath | targetdeath2 | roundend\n" );
}
}

namespace tf_spectate
{
void RegisterDevCommands( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_spectate", Cmd_TestSpectate_f );
}
}
#endif
