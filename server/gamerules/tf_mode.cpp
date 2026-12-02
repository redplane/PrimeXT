/*
tf_mode.cpp - Tactical Force P15b: game mode strategies (see tf_mode.h)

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
#include "tf_mode.h"
#include "tf_teams.h"
#include "gamerules.h"
#include "weapons.h"
#include "tf_bomb.h"
#include "tf_bomb_vis.h"
#include "entities/tf_planted_c4.h"

cvar_t tf_mode_cvar = { "tf_mode", "", FCVAR_SERVER };	// "" = by map prefix; classic | de (see TACTICAL_FORCE.md "Game modes (P15b)")

void ITfGameMode::InitHUD( CBasePlayer *pl )
{
	// the client reads this to filter the radar bomb sites (and, from P15c, the scoreboard)
	MESSAGE_BEGIN( MSG_ONE, gmsgTFMode, NULL, pl->edict() );
		WRITE_BYTE( (int)Kind() );
	MESSAGE_END();
}

class CClassicMode : public ITfGameMode
{
public:
	tf_game_mode::Mode Kind() const override { return tf_game_mode::Mode::Classic; }
	const char *GetGameDescription() const override { return "Tactical Force"; }
	// P15c: there are no teams here; the command says so instead of "Unknown command" (single-player always, and multiplayer classic maps)
	bool ClientCommand( CBasePlayer *pl, const char *cmd ) override
	{
		if( !pl || !cmd || Q_stricmp( cmd, "jointeam" ))
			return false;
		ClientPrint( pl->pev, HUD_PRINTCONSOLE, "jointeam: only in team modes\n" );
		return true;
	}
};

cvar_t mp_friendlyfire_cvar = { "mp_friendlyfire", "0", FCVAR_SERVER };	// P15c Q-C3: 0 = teammates do not hurt each other (the CS default)

static bool g_sasInstalled = false;
static bool g_sasMissingLogged = false;

using tf_teams::Team;

static Team TeamOfEntity( CBaseEntity *e )
{
	if( e && e->IsPlayer() )
		return ((CBasePlayer *)e)->m_tfTeam;
	return Team::Unassigned;
}

static const char *TeamLogName( Team t )
{
	return t == Team::Rebel ? "rebel" : ( t == Team::SpecialForce ? "sf" : "none" );
}

// P15c: bomb defuse has two teams, Rebel and Special Force (D1 to D8 of the design). The mode keeps no player list: it counts the players by scanning the clients.
// P15d to P15f fill the remaining hooks.
class CBombDefuseMode : public ITfGameMode
{
public:
	tf_game_mode::Mode Kind() const override { return tf_game_mode::Mode::BombDefuse; }
	const char *GetGameDescription() const override { return "Tactical Force - Bomb Defuse"; }
	bool KeepsBombSites() const override { return true; }
	bool HasTeams() const override { return true; }

	CBombDefuseMode() { tf_bomb::ResetMap(); }	// the radius, the planted bomb and the visibility answers start fresh with every map

	// P15e (design 3.1 S5): the bomb sites of the map
	void OnLevelStart() override
	{
		int brush = 0, point = 0;
		CBaseEntity *e = nullptr;
		while(( e = UTIL_FindEntityByClassname( e, "func_bomb_target" )) != nullptr )
			brush++;
		while(( e = UTIL_FindEntityByClassname( e, "info_bomb_target" )) != nullptr )
			point++;
		if( brush + point == 0 )
			ALERT( at_console, "TFBOMB map has no bomb target\n" );
		else
			ALERT( at_console, "TFBOMB sites=%d kind=%s radius=%d timer=%d\n", brush > 0 ? brush : point, brush > 0 ? "brush" : "point", tf_bomb::BombRadius(), tf_bomb::C4Timer());
	}

	// P15e (design 3.5): the events only log and send the state in this task; P15f turns them into round ends
	void OnBombPlanted( CBasePlayer *planter, CBaseEntity *site ) override
	{
		m_bombState = tf_bomb::StatePlanted;
		tf_bomb::SendState( nullptr, m_bombState );
		UTIL_ClientPrintAll( HUD_PRINTCENTER, "The bomb has been planted!" );
		ALERT( at_console, "TFMODE bomb planted planter=%d\n", planter ? planter->entindex() : 0 );
	}

	void OnBombDefused( CBasePlayer *defuser ) override
	{
		m_bombState = tf_bomb::StateDefused;
		tf_bomb::SendState( nullptr, m_bombState );
		UTIL_ClientPrintAll( HUD_PRINTCENTER, "The bomb has been defused!" );
		ALERT( at_console, "TFMODE bomb defused defuser=%d\n", defuser ? defuser->entindex() : 0 );
	}

	void OnBombExploded() override
	{
		m_bombState = tf_bomb::StateExploded;
		tf_bomb::SendState( nullptr, m_bombState );
		ALERT( at_console, "TFMODE bomb exploded\n" );
	}

	int GetTeamIndex( const char *teamName ) override
	{
		const Team t = tf_teams::FromDisplayName( teamName );
		return t == Team::Unassigned ? -1 : (int)t - 1;
	}

	const char *PlayerModelKey( CBasePlayer *pl ) const override
	{
		return ( pl && pl->m_tfTeam == Team::SpecialForce && g_sasInstalled ) ? tf_teams::ModelKey( Team::SpecialForce ) : nullptr;
	}

	const char *PlayerModelPath( CBasePlayer *pl ) const override
	{
		return ( pl && pl->m_tfTeam == Team::SpecialForce && g_sasInstalled ) ? tf_teams::ModelPath( Team::SpecialForce ) : nullptr;
	}

	void AssignTeam( CBasePlayer *pl ) override
	{
		if( !pl || pl->m_tfTeam != Team::Unassigned )
			return;
		int counts[3] = { 0, 0, 0 };
		CountTeams( pl, counts );
		ApplyTeam( pl, tf_teams::AutoAssign( counts[1], counts[2] ), "auto", false );
	}

	bool ClientCommand( CBasePlayer *pl, const char *cmd ) override
	{
		if( !pl || !cmd || Q_stricmp( cmd, "jointeam" ))
			return false;
		Team want = Team::Unassigned;
		bool autoPick = false;
		if( !tf_teams::FromJoinArg( CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : nullptr, want, autoPick ))
		{
			ClientPrint( pl->pev, HUD_PRINTCONSOLE, "jointeam: use 0 (auto), 1 (Rebel) or 2 (Special Force)\n" );
			return true;
		}
		if( autoPick )
		{
			int counts[3] = { 0, 0, 0 };
			CountTeams( pl, counts );
			want = tf_teams::AutoAssign( counts[1], counts[2] );
		}
		if( want == pl->m_tfTeam )
		{
			ClientPrint( pl->pev, HUD_PRINTCONSOLE, UTIL_VarArgs( "jointeam: already on %s\n", tf_teams::DisplayName( want )));
			return true;
		}
		const bool alive = pl->IsAlive();
		const float frags = pl->pev->frags;
		const int deaths = pl->m_iDeaths;
		if( alive )
		{
			pl->pev->health = 0;
			pl->Killed( pl->pev, GIB_NEVER );
			pl->pev->frags = frags;		// a team change is not a suicide: no frag or death change
			pl->m_iDeaths = deaths;
		}
		ApplyTeam( pl, want, "command", alive );
		return true;
	}

	void InitHUD( CBasePlayer *pl ) override
	{
		ITfGameMode::InitHUD( pl );
		SendAllTeamInfo( pl );
		SendTeamInfo( pl, nullptr );
		if( m_bombState != tf_bomb::StateNone )
			tf_bomb::SendState( pl, m_bombState );	// P15e: a late joiner learns the bomb state (no position)
	}

	void Think() override
	{
		tf_bomb_vis::Update();	// P15e: who may know the bomb (every 0.1 s)
		if( gpGlobals->time < m_nextTeamInfo )
			return;
		m_nextTeamInfo = gpGlobals->time + 3.0f;	// a client that did not know a name yet when TeamInfo arrived gets it again
		SendAllTeamInfo( nullptr );
	}

	void ClientDisconnected( CBasePlayer *pl ) override
	{
		if( !pl )
			return;
		tf_bomb::PlantAbort( pl, "disconnected" );
		pl->m_tfTeam = Team::Unassigned;
		pl->m_szTeamName[0] = 0;
		pl->pev->team = 0;
	}

	bool GetPlayerSpawnSpot( CBasePlayer *pl, CBaseEntity *&spot ) override
	{
		if( !pl || pl->m_tfTeam == Team::Unassigned )
			return false;
		const Team team = pl->m_tfTeam;
		const Team other = team == Team::Rebel ? Team::SpecialForce : Team::Rebel;
		spot = PickSpot( pl, team, tf_teams::SpawnClass( team ));
		if( !spot )
		{
			spot = PickSpot( pl, team, tf_teams::SpawnClass( other ));
			if( spot && !m_fallbackLogged[(int)team] )
			{
				m_fallbackLogged[(int)team] = true;
				ALERT( at_console, "TFTEAM spawn fallback team=%s class=%s\n", TeamLogName( team ), tf_teams::SpawnClass( other ));
			}
		}
		if( spot )
			ALERT( at_aiconsole, "TFTEAM spawn player=%d team=%s class=%s origin=(%.0f %.0f %.0f)\n", pl->entindex(), TeamLogName( team ), STRING( spot->pev->classname ),
				spot->GetAbsOrigin().x, spot->GetAbsOrigin().y, spot->GetAbsOrigin().z );
		return spot != nullptr;
	}

	int PlayerRelationship( CBaseEntity *pl, CBaseEntity *target, int defaultAnswer ) override
	{
		if( !pl || !target || !pl->IsPlayer() || !target->IsPlayer() )
			return defaultAnswer;
		return tf_teams::SameTeam( TeamOfEntity( pl ), TeamOfEntity( target )) ? GR_TEAMMATE : GR_NOTTEAMMATE;
	}

	bool FPlayerCanTakeDamage( CBasePlayer *pl, CBaseEntity *attacker, bool defaultAnswer ) override
	{
		if( !defaultAnswer || !attacker || !attacker->IsPlayer() || tf_bomb::BlastInProgress())
			return defaultAnswer;	// world, falls, trigger_hurt, NPCs and the bomb blast (CS: it hurts everyone) are not team damage
		const bool can = tf_teams::CanDamage( TeamOfEntity( attacker ), pl ? pl->m_tfTeam : Team::Unassigned, mp_friendlyfire_cvar.value != 0.0f, attacker == pl );
		if( !can )
			ALERT( at_aiconsole, "TFTEAM damage blocked attacker=%d victim=%d (teammates, mp_friendlyfire 0)\n", attacker->entindex(), pl ? pl->entindex() : 0 );
		return can;
	}

	// P15d (design D3): only a Rebel carries the C4; a Special Force touch on a dropped C4 does nothing (no message, CS)
	bool CanHavePlayerItem( CBasePlayer *pl, CBasePlayerItem *item, bool defaultAnswer ) override
	{
		if( !defaultAnswer || !item || !item->TF_IsBomb() )
			return defaultAnswer;
		const bool can = pl && tf_teams::CanCarryC4( pl->m_tfTeam );
		if( !can )
		{
			static float s_nextLog = 0.0f;	// a refused C4 is touched every frame: log once a second
			if( gpGlobals->time >= s_nextLog )
			{
				s_nextLog = gpGlobals->time + 1.0f;
				ALERT( at_aiconsole, "TFC4 pickup refused: player=%d team=%s (only a Rebel carries the C4)\n", pl ? pl->entindex() : 0, pl ? TeamLogName( pl->m_tfTeam ) : "none" );
			}
		}
		return can;
	}

private:
	float m_nextTeamInfo = 0.0f;
	int m_bombState = 0;	// P15e: tf_bomb::BombState, for the late joiner
	bool m_fallbackLogged[3] = { false, false, false };
	int m_cursor[3] = { 0, 0, 0 };

	// the players on each team, `except` not counted (it is being assigned)
	void CountTeams( CBasePlayer *except, int counts[3] )
	{
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !p || p == except || !p->IsPlayer() )
				continue;
			const int t = (int)p->m_tfTeam;
			if( t >= 1 && t <= 2 )
				counts[t]++;
		}
	}

	// a free spot of the class, round-robin; null when the map has none. When every spot is occupied the next one is taken and the occupant killed (the classic telefrag rule)
	CBaseEntity *PickSpot( CBasePlayer *pl, Team team, const char *cls )
	{
		if( !cls )
			return nullptr;
		CBaseEntity *spots[64];
		int n = 0;
		CBaseEntity *e = nullptr;
		while( n < 64 && ( e = UTIL_FindEntityByClassname( e, cls )) != nullptr )
		{
			if( e->GetAbsOrigin() == g_vecZero )
				continue;
			spots[n++] = e;
		}
		if( n == 0 )
			return nullptr;
		const int start = m_cursor[(int)team] % n;
		for( int k = 0; k < n; k++ )
		{
			CBaseEntity *s = spots[( start + k ) % n];
			if( IsSpawnPointValid( pl, s ))
			{
				m_cursor[(int)team] = ( start + k + 1 ) % n;
				return s;
			}
		}
		CBaseEntity *s = spots[start];
		m_cursor[(int)team] = ( start + 1 ) % n;
		CBaseEntity *ent = nullptr;
		while(( ent = UTIL_FindEntityInSphere( ent, s->GetAbsOrigin(), 128 )) != nullptr )
			if( ent->IsPlayer() && ent != pl )
				ent->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 300, DMG_GENERIC );
		return s;
	}

	void ApplyTeam( CBasePlayer *pl, Team team, const char *reason, bool killed )
	{
		const Team from = pl->m_tfTeam;
		pl->m_tfTeam = team;
		strncpy( pl->m_szTeamName, tf_teams::DisplayName( team ), TEAM_NAME_LENGTH - 1 );
		pl->m_szTeamName[TEAM_NAME_LENGTH - 1] = 0;
		pl->pev->team = (int)team;
		if( from == Team::Unassigned )
			ALERT( at_console, "TFTEAM join player=%d team=%s reason=%s\n", pl->entindex(), TeamLogName( team ), reason );
		else
			ALERT( at_console, "TFTEAM change player=%d from=%s to=%s reason=%s killed=%d\n", pl->entindex(), TeamLogName( from ), TeamLogName( team ), reason, killed ? 1 : 0 );
		SendTeamInfo( pl, nullptr );
		MESSAGE_BEGIN( MSG_ALL, gmsgScoreInfo );
			WRITE_BYTE( pl->entindex() );
			WRITE_SHORT( (int)pl->pev->frags );
			WRITE_SHORT( pl->m_iDeaths );
			WRITE_SHORT( 0 );
			WRITE_SHORT( GetTeamIndex( pl->m_szTeamName ) + 1 );
		MESSAGE_END();
	}

	// TeamInfo( index, name ) of one player: to `to` only, or to everybody when `to` is null
	static void SendTeamInfo( CBasePlayer *p, CBasePlayer *to )
	{
		if( !p )
			return;
		MESSAGE_BEGIN( to ? MSG_ONE : MSG_ALL, gmsgTeamInfo, NULL, to ? to->edict() : NULL );
			WRITE_BYTE( p->entindex() );
			WRITE_STRING( p->m_szTeamName );
		MESSAGE_END();
	}

	// every assigned player's TeamInfo, to `to` (a new client), or to everybody when `to` is null
	static void SendAllTeamInfo( CBasePlayer *to )
	{
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( p && p->IsPlayer() && p->m_tfTeam != Team::Unassigned )
				SendTeamInfo( p, to );
		}
	}
};

namespace tf_mode
{
ITfGameMode *Create( tf_game_mode::Mode m )
{
	if( m == tf_game_mode::Mode::BombDefuse )
		return new CBombDefuseMode;
	return new CClassicMode;
}

void RegisterCvars( void )
{
	CVAR_REGISTER( &tf_mode_cvar );
	CVAR_REGISTER( &mp_friendlyfire_cvar );
}

bool SpecialForceModelInstalled( void )
{
	return g_sasInstalled;
}

void NoteSpecialForceModel( bool installed )
{
	g_sasInstalled = installed;
	if( !installed && !g_sasMissingLogged )
	{
		g_sasMissingLogged = true;
		ALERT( at_console, "TFPLAYERMODEL missing path=%s fallback=terror\n", tf_teams::ModelPath( Team::SpecialForce ));
	}
}

const char *Setting( void )
{
	return tf_mode_cvar.string ? tf_mode_cvar.string : "";
}
}
