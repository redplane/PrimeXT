/*
tf_intermission_server.cpp - the intermission spots on the server (see tf_intermission_server.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules.h"
#include "entity_state.h"
#include "info_intermission.h"
#include "tf_intermission_server.h"
#include "tf_intermission_join.h"
#include "gamerules/tf_mode.h"
#include "gamerules/tf_team_mode.h"
#include "tf_teams.h"
#include "tf_game_mode.h"
#include "bot/tf_bot_manager.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern DLL_GLOBAL BOOL g_fGameOver;

namespace tf_intermission_server
{
bool IsSpot( const edict_t *ent )
{
	if( !ent || ent->free )
		return false;
	if( ent->v.effects != EF_NODRAW || ent->v.modelindex != 0 )
		return false;
	return FClassnameIs( const_cast<edict_t *>( ent ), "info_intermission" ) != 0;
}

int FillSpotState( entity_state_t *state, int e, edict_t *ent )
{
	memset( state, 0, sizeof( *state ));
	state->number = e;
	state->entityType = ENTITY_NORMAL;
	state->onground = -1;
	state->modelindex = 0;
	state->effects = EF_NODRAW;
	state->eflags = EFLAG_INTERMISSION;
	state->solid = SOLID_NOT;
	state->movetype = MOVETYPE_NONE;

	CBaseEntity *pEntity = CBaseEntity::Instance( ent );
	if( pEntity )
	{
		state->origin = pEntity->GetAbsOrigin();
		state->angles = pEntity->GetAbsAngles();
		CInfoIntermission *spot = static_cast<CInfoIntermission *>( pEntity );
		state->angles = spot->ViewAngles();
	}
	else
	{
		state->origin = ent->v.origin;
		state->angles = ent->v.angles;
	}
	return 1;
}

int CountSpots( void )
{
	int n = 0;
	CBaseEntity *ent = nullptr;
	while(( ent = UTIL_FindEntityByClassname( ent, "info_intermission" )) != nullptr )
		n++;
	return n;
}

// ---- P15bi.2: a player who joins during the intermission ----
namespace
{
struct HeldPlace
{
	const char *spotClass;
	int ent;
	Vector origin, angles;
};
HeldPlace g_lastPlace = { nullptr, -1, Vector( 0, 0, 0 ), Vector( 0, 0, 0 ) };

int CountClass( const char *cls )
{
	int n = 0;
	CBaseEntity *e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, cls )) != nullptr )
		n++;
	return n;
}

bool IsBotPlayer( const CBasePlayer *pl )
{
	return pl && FBitSet( pl->pev->flags, FL_FAKECLIENT );
}
}

bool HoldsNewPlayers( void )
{
	return tf_intermission_join::HoldOnSpawn( g_fGameOver != 0 );
}

bool IsHeld( const CBasePlayer *pl )
{
	return pl && pl->m_bTfIntermissionHeld;
}

void PlaceHeld( CBasePlayer *pl )
{
	pl->m_bTfIntermissionHeld = true;

	const tf_teams::Team team = pl->m_tfTeam;
	const tf_teams::Team other = team == tf_teams::Team::Rebel ? tf_teams::Team::SpecialForce : ( team == tf_teams::Team::SpecialForce ? tf_teams::Team::Rebel : tf_teams::Team::Unassigned );
	const char *order[4];
	const int n = tf_intermission_join::SpotClassOrder( g_pGameRules && g_pGameRules->Mode() ? g_pGameRules->Mode()->SpawnClassFor( team ) : tf_teams::SpawnClass( team ),
		g_pGameRules && g_pGameRules->Mode() ? g_pGameRules->Mode()->SpawnClassFor( other ) : tf_teams::SpawnClass( other ), order, 4 );

	const char *cls = nullptr;
	int count = 0;
	for( int i = 0; i < n && !cls; i++ )
	{
		count = CountClass( order[i] );
		if( count > 0 )
			cls = order[i];
	}

	CBaseEntity *spot = nullptr;
	if( cls )
	{
		int pick = tf_intermission_join::PickSpot( count, (unsigned)RANDOM_LONG( 0, 0x7fffffff ));
		CBaseEntity *e = nullptr;
		while(( e = UTIL_FindEntityByClassname( e, cls )) != nullptr )
		{
			spot = e;
			if( pick-- <= 0 )
				break;
		}
	}

	Vector origin = g_vecZero, angles = g_vecZero;
	if( spot )
	{
		origin = spot->GetAbsOrigin() + Vector( 0, 0, 1 );
		angles = spot->GetAbsAngles();
	}
	pl->SetAbsOrigin( origin );
	pl->SetAbsVelocity( g_vecZero );
	pl->SetAbsAngles( angles );
	pl->pev->v_angle = angles;
	pl->pev->punchangle = g_vecZero;
	pl->pev->fixangle = 1;
	pl->m_vecTfHoldOrigin = origin;

	g_lastPlace.spotClass = spot ? cls : nullptr;
	g_lastPlace.ent = spot ? spot->entindex() : -1;
	g_lastPlace.origin = origin;
	g_lastPlace.angles = angles;
}

void Hold( CBasePlayer *pl )
{
	pl->m_bTfIntermissionHeld = true;
	{
		// RemoveAllItems ends with UpdateClientData, which would send the HUD start now (inside the spawn, before the joiner can take it); JoinerThink sends it on his first PreThink
		const BOOL initPending = pl->m_fInitHUD;
		pl->m_fInitHUD = FALSE;
		pl->RemoveAllItems( FALSE );
		pl->m_fInitHUD = initPending;
	}

	entvars_t *pev = pl->pev;
	pev->effects = EF_NODRAW;	// the model stays set: the host still receives his own entity
	pev->solid = SOLID_NOT;
	pev->movetype = MOVETYPE_NONE;
	pev->takedamage = DAMAGE_NO;
	pev->flags |= FL_NOTARGET;
	pl->SetAbsVelocity( g_vecZero );
	pl->RelinkEntity( FALSE );

	const bool bot = IsBotPlayer( pl );
	if( !bot )
	{
		MESSAGE_BEGIN( MSG_ONE, SVC_INTERMISSION, NULL, pev );
		MESSAGE_END();
	}

	const char *team = tf_team_mode::LogName( pl->m_tfTeam );
	ALERT( at_console, "TFINTERMISSION join player=%d bot=%d team=%s spot=%s ent=%d origin=%.0f %.0f %.0f angles=%.1f %.1f %.1f\n", pl->entindex(), bot ? 1 : 0, team,
		g_lastPlace.spotClass ? g_lastPlace.spotClass : "none", g_lastPlace.ent, g_lastPlace.origin.x, g_lastPlace.origin.y, g_lastPlace.origin.z,
		g_lastPlace.angles.x, g_lastPlace.angles.y, g_lastPlace.angles.z );
}

void JoinerThink( CBasePlayer *pl )
{
	if( !pl || !tf_intermission_join::SendHudNow( g_fGameOver != 0, pl->m_fInitHUD != 0 ))
		return;
	ALERT( at_console, "TFINTERMISSION inithud player=%d bot=%d\n", pl->entindex(), IsBotPlayer( pl ) ? 1 : 0 );
	pl->SendInitHUD( false );
}

void LogBegin( void )
{
	const char *mode = "-";
	if( ITfGameMode *m = tf_mode::Active())
		mode = tf_game_mode::Name( m->Kind());
	ALERT( at_console, "TFINTERMISSION server begin rules=%s mode=%s map=%s spots=%d\n", g_pGameRules && g_pGameRules->IsMultiplayer() ? "multiplay" : "singleplay",
		mode, STRING( gpGlobals->mapname ), CountSpots());
}
}

#ifdef TF_DEV_TESTS
extern DLL_GLOBAL BOOL g_fGameOver;
extern int AddToFullPack( struct entity_state_s *state, int e, edict_t *ent, edict_t *host, int hostflags, int player, unsigned char *pSet );

namespace tf_intermission_server
{
namespace
{
cvar_t tf_dev_intermission_autospots_cvar = { "tf_dev_intermission_autospots", "0", 0 };	// spots at the first n spawn points on every map start
cvar_t tf_dev_intermission_on_connect_cvar = { "tf_dev_intermission_on_connect", "0", 0 };	// P15bi.2: 1 = the next human client's connect ends the match at once

CBasePlayer *Host( void )
{
	CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( 1 );
	return ( p && p->IsPlayer()) ? p : nullptr;
}

CInfoIntermission *MakeSpot( const Vector &origin, const Vector &angles )
{
	CBaseEntity *e = CBaseEntity::Create( "info_intermission", origin, angles );
	return static_cast<CInfoIntermission *>( e );
}

void ClearSpots( void )
{
	CBaseEntity *e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, "info_intermission" )) != nullptr )
		UTIL_Remove( e );
}

// a thing that changes the level to the current map a few seconds after the dev SP match end (the path of a level change)
class CDevSpEnd : public CBaseEntity
{
	DECLARE_CLASS( CDevSpEnd, CBaseEntity );
public:
	void Spawn( void ) { pev->effects = EF_NODRAW; pev->solid = SOLID_NOT; }
	void Think( void )
	{
		char map[64];
		strncpy( map, STRING( gpGlobals->mapname ), sizeof( map ) - 1 );
		map[sizeof( map ) - 1] = '\0';
		ALERT( at_console, "TFINTERMISSION dev sp-change map=%s\n", map );
		CHANGE_LEVEL( map, NULL );
	}
};
LINK_ENTITY_TO_CLASS( tf_dev_sp_end, CDevSpEnd );

void Cmd_MatchEnd_f( void )
{
	if( !g_pGameRules )
		return;
	if( g_pGameRules->IsMultiplayer())
	{
		if( g_fGameOver )
			return;
		ITfGameMode *m = tf_mode::Active();
		ALERT( at_console, "TFINTERMISSION dev match-end mode=%s\n", m ? tf_game_mode::Name( m->Kind()) : "-" );
		g_pGameRules->EndMultiplayerGame();
		return;
	}
	if( UTIL_FindEntityByClassname( nullptr, "tf_dev_sp_end" ))
		return;	// a second call during the intermission does nothing
	LogBegin();
	MESSAGE_BEGIN( MSG_ALL, SVC_INTERMISSION );
	MESSAGE_END();
	float seconds = CVAR_GET_FLOAT( "mp_chattime" );
	if( seconds < 1 ) seconds = 1;
	if( seconds > 120 ) seconds = 120;
	CBaseEntity *e = CBaseEntity::Create( "tf_dev_sp_end", g_vecZero, g_vecZero );
	if( e )
		e->pev->nextthink = gpGlobals->time + seconds;
}

void PrintSpot( const char *what, CBaseEntity *e )
{
	CInfoIntermission *s = static_cast<CInfoIntermission *>( e );
	const Vector o = e->GetAbsOrigin();
	const Vector a = s->ViewAngles();
	ALERT( at_console, "TFINTERMISSION dev spot %s ent=%d origin=%.0f %.0f %.0f angles=%.1f %.1f %.1f\n", what, e->entindex(), o.x, o.y, o.z, a.x, a.y, a.z );
}

void Cmd_Spot_f( void )
{
	const char *sub = CMD_ARGV( 1 );
	if( !strcmp( sub, "add" ))
	{
		Vector origin, angles;
		if( CMD_ARGC() >= 7 )
		{
			origin = Vector( (float)atof( CMD_ARGV( 2 )), (float)atof( CMD_ARGV( 3 )), (float)atof( CMD_ARGV( 4 )));
			angles = Vector( (float)atof( CMD_ARGV( 5 )), (float)atof( CMD_ARGV( 6 )), 0 );
		}
		else
		{
			CBasePlayer *h = Host();
			if( !h ) { ALERT( at_console, "usage: tf_dev_intermission_spot add [x y z pitch yaw] (needs player 1)\n" ); return; }
			origin = h->pev->origin + h->pev->view_ofs;
			angles = h->pev->v_angle;
		}
		if( CInfoIntermission *s = MakeSpot( origin, angles ))
			PrintSpot( "add", s );
	}
	else if( !strcmp( sub, "aim" ))
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 2 )));
		if( !p || !p->IsPlayer())
		{
			ALERT( at_console, "usage: tf_dev_intermission_spot aim <player index>\n" );
			return;
		}
		CBaseEntity *tgt = CBaseEntity::Create( "info_target", p->pev->origin, g_vecZero );
		if( !tgt )
			return;
		tgt->pev->targetname = MAKE_STRING( "tf_dev_intermission_aim" );

		// 200 u away and 100 u above, behind him first, then around; the first place with a clear line to him (a spot inside a wall shows only the wall)
		Vector place = p->pev->origin + Vector( 0, 0, 100 );
		bool found = false;
		const float dists[] = { 200, 150, 100 };
		for( float dist : dists )
		{
			for( int k = 0; k < 8 && !found; k++ )
			{
				UTIL_MakeVectors( Vector( 0, p->pev->angles.y + 180 + k * 45, 0 ));
				const Vector cand = p->pev->origin + gpGlobals->v_forward * dist + Vector( 0, 0, 100 );
				TraceResult tr;
				UTIL_TraceLine( cand, p->pev->origin, ignore_monsters, p->edict(), &tr );
				TraceResult up;
				UTIL_TraceLine( p->pev->origin, cand, ignore_monsters, p->edict(), &up );
				if( tr.flFraction >= 1.0f && up.flFraction >= 1.0f )
				{
					place = cand;
					found = true;
				}
			}
			if( found )
				break;
		}
		if( CInfoIntermission *s = MakeSpot( place, g_vecZero ))
		{
			s->pev->target = MAKE_STRING( "tf_dev_intermission_aim" );
			PrintSpot( found ? "aim" : "aim-no-clear-line", s );
		}
	}
	else if( !strcmp( sub, "clear" ))
	{
		ClearSpots();
		ALERT( at_console, "TFINTERMISSION dev spot clear spots=%d\n", CountSpots());
	}
	else if( !strcmp( sub, "list" ))
	{
		CBaseEntity *e = nullptr;
		while(( e = UTIL_FindEntityByClassname( e, "info_intermission" )) != nullptr )
			PrintSpot( "list", e );
		ALERT( at_console, "TFINTERMISSION dev spot list spots=%d\n", CountSpots());
	}
	else
		ALERT( at_console, "usage: tf_dev_intermission_spot add [x y z pitch yaw] | aim <player> | clear | list\n" );
}

// spawn points in the order: info_player_deathmatch, then info_player_start
int FindSpawns( CBaseEntity **out, int max )
{
	int n = 0;
	CBaseEntity *e = nullptr;
	while( n < max && ( e = UTIL_FindEntityByClassname( e, "info_player_deathmatch" )) != nullptr )
		out[n++] = e;
	e = nullptr;
	while( n < max && ( e = UTIL_FindEntityByClassname( e, "info_player_start" )) != nullptr )
		out[n++] = e;
	return n;
}

int g_passed, g_failed;
void Check( bool ok, const char *name, const char *what )
{
	( ok ? g_passed : g_failed )++;
	ALERT( at_console, "TFINTERMISSIONTEST %s %s %s\n", name, ok ? "PASS" : "FAIL", what );
}

void Cmd_Test_f( void )
{
	g_passed = g_failed = 0;
	CBasePlayer *host = Host();
	if( !host || !host->IsAlive())
	{
		ALERT( at_console, "tf_test_intermission: needs a living player 1\n" );
		return;
	}
	const bool mp = g_pGameRules && g_pGameRules->IsMultiplayer();
	unsigned char *pvs = ENGINE_SET_PVS( (float *)&host->pev->origin );

	// send: a spot farSpot from the host (the farthest spawn point), outside the host's PVS, is sent whatever the PVS
	{
		CBaseEntity *spawns[64];
		const int n = FindSpawns( spawns, 64 );
		Vector farSpot = host->pev->origin + Vector( 4000, 0, 0 );
		float best = 0;
		for( int i = 0; i < n; i++ )
		{
			const float d = ( spawns[i]->GetAbsOrigin() - host->pev->origin ).Length();
			if( d > best ) { best = d; farSpot = spawns[i]->GetAbsOrigin(); }
		}
		// the premise: outside the host's PVS. The farthest spawn point first, then points far outside the map (a small map shows everything from its spawn points)
		const Vector candidates[] = { farSpot, host->pev->origin + Vector( 0, 0, 9000 ), host->pev->origin + Vector( 9000, 9000, 0 ), host->pev->origin + Vector( -9000, 0, -9000 ) };
		CInfoIntermission *s = nullptr;
		bool premise = false;
		for( const Vector &c : candidates )
		{
			s = MakeSpot( c, Vector( 10, 20, 0 ));
			if( !s )
				break;
			if( !ENGINE_CHECK_VISIBILITY( (const struct edict_s *)s->edict(), pvs ))
			{
				premise = true;
				break;
			}
			UTIL_Remove( s );
			s = nullptr;
		}
		if( !s )
			s = MakeSpot( farSpot, Vector( 10, 20, 0 ));	// no hidden place on this map (a small map, or a point outside the world counts as visible): the premise is skipped, the rest still runs
		if( s )
			farSpot = s->GetAbsOrigin();
		if( !s )
			Check( false, "send", "could not create a spot" );
		else
		{
			const bool hidden = !ENGINE_CHECK_VISIBILITY( (const struct edict_s *)s->edict(), pvs );
			entity_state_t st;
			memset( &st, 0xAB, sizeof( st ));
			const int r = AddToFullPack( &st, s->entindex(), s->edict(), host->edict(), 0, 0, pvs );
			if( premise )
				Check( hidden, "send", "the spot is outside the host PVS (the test premise)" );
			else
				ALERT( at_console, "TFINTERMISSIONTEST send SKIP premise: no place outside the host PVS on this map\n" );
			Check( r == 1 && st.modelindex == 0 && st.effects == EF_NODRAW && ( st.eflags & EFLAG_INTERMISSION ) && st.solid == SOLID_NOT && st.movetype == MOVETYPE_NONE
				&& fabs( st.origin.x - farSpot.x ) < 0.01f && fabs( st.origin.y - farSpot.y ) < 0.01f && fabs( st.origin.z - farSpot.z ) < 0.01f, "send", "sent whatever the PVS: modelindex 0, EF_NODRAW, EFLAG_INTERMISSION, SOLID_NOT, MOVETYPE_NONE, origin equal" );
			Check( fabs( st.angles.x - 10 ) < 0.01f && fabs( st.angles.y - 20 ) < 0.01f, "send", "a spot with no target sends its map angles" );
			UTIL_Remove( s );
		}
	}

	// angles: a target 100 u ahead (+x) and 100 u below: pitch +45 (looks down), yaw 0
	{
		const Vector o = host->pev->origin + Vector( 0, 0, 300 );
		CBaseEntity *tgt = CBaseEntity::Create( "info_target", o + Vector( 100, 0, -100 ), g_vecZero );
		CInfoIntermission *s = MakeSpot( o, g_vecZero );
		if( tgt && s )
		{
			tgt->pev->targetname = MAKE_STRING( "tf_test_intermission_tgt" );
			s->pev->target = MAKE_STRING( "tf_test_intermission_tgt" );
			s->Think();
			entity_state_t st;
			AddToFullPack( &st, s->entindex(), s->edict(), host->edict(), 0, 0, pvs );
			Check( fabs( st.angles.x - 45 ) < 0.5f && fabs( st.angles.y ) < 0.5f, "angles", "after Think the sent angles look at the target: pitch +45 (down), yaw 0" );
		}
		else
			Check( false, "angles", "could not create the entities" );
		if( s ) UTIL_Remove( s );
		if( tgt ) UTIL_Remove( tgt );
	}

	// others: only info_intermission is a spot
	{
		CBaseEntity *t = CBaseEntity::Create( "info_target", host->pev->origin, g_vecZero );
		CInfoIntermission *s = MakeSpot( host->pev->origin, g_vecZero );
		if( t && s )
		{
			t->pev->effects = EF_NODRAW;
			t->pev->modelindex = 0;
			entity_state_t st;
			const int r = AddToFullPack( &st, t->entindex(), t->edict(), host->edict(), 0, 0, pvs );
			const bool plainSpot = IsSpot( s->edict());
			s->pev->modelindex = 1;
			const bool withModel = IsSpot( s->edict());
			Check( r == 0 && !IsSpot( t->edict()), "others", "an info_target with EF_NODRAW and no model is not sent and is not a spot" );
			Check( plainSpot && !withModel, "others", "IsSpot is true for the spot and false for an info_intermission given a model" );
		}
		else
			Check( false, "others", "could not create the entities" );
		if( s ) UTIL_Remove( s );
		if( t ) UTIL_Remove( t );
	}

	// culling: the decision for another player does not change with a spot in the world (P13q is MP only)
	if( !mp )
		ALERT( at_console, "TFINTERMISSIONTEST culling SKIP single-player (P13q is multiplayer only)\n" );
	else
	{
		CBasePlayer *other = nullptr;
		for( int i = 2; i <= gpGlobals->maxClients && !other; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( p && p->IsPlayer() && p->IsAlive())
				other = p;
		}
		if( !other )
			ALERT( at_console, "TFINTERMISSIONTEST culling SKIP no second living player\n" );
		else
		{
			entity_state_t st;
			const int before = AddToFullPack( &st, other->entindex(), other->edict(), host->edict(), 0, 1, pvs );
			CInfoIntermission *s = MakeSpot( host->pev->origin, g_vecZero );
			const int after = AddToFullPack( &st, other->entindex(), other->edict(), host->edict(), 0, 1, pvs );
			Check( before == after, "culling", "the player's AddToFullPack decision is the same with and without a spot in the world" );
			if( s ) UTIL_Remove( s );
		}
	}

	ALERT( at_console, "TFINTERMISSIONTEST summary passed=%d failed=%d rules=%s\n", g_passed, g_failed, mp ? "mp" : "sp" );
}
}

// ---- P15bi.2: tf_intermission_join_selftest (pure) ----
namespace
{
int g_jp, g_jf;
void JCheck( bool ok, const char *name )
{
	( ok ? g_jp : g_jf )++;
	ALERT( at_console, "%s %s\n", ok ? "PASS" : "FAIL", name );
}

void Cmd_JoinSelftest_f( void )
{
	using namespace tf_intermission_join;
	g_jp = g_jf = 0;

	JCheck( !HoldOnSpawn( false ) && HoldOnSpawn( true ), "HoldOnSpawn follows gameOver" );
	JCheck( !SendHudNow( false, false ) && !SendHudNow( false, true ) && !SendHudNow( true, false ) && SendHudNow( true, true ), "SendHudNow only for gameOver and pending" );

	{
		const unsigned draws[] = { 0u, 7u, 0xFFFFFFFFu };
		bool ok = true;
		for( unsigned d : draws )
			ok = ok && PickSpot( 0, d ) == -1 && PickSpot( -2, d ) == -1;
		JCheck( ok, "PickSpot count 0 and -2 give -1" );
	}
	{
		bool ok = true;
		for( unsigned d = 0; d < 100; d++ )
			ok = ok && PickSpot( 1, d * 2654435761u ) == 0;
		JCheck( ok, "PickSpot count 1 gives 0" );
	}
	{
		bool seen[5] = { false, false, false, false, false };
		bool inRange = true;
		unsigned x = 12345u;
		for( int i = 0; i < 10000; i++ )
		{
			x = x * 1664525u + 1013904223u;
			const int p = PickSpot( 5, x >> 8 );
			if( p < 0 || p >= 5 ) { inRange = false; continue; }
			seen[p] = true;
		}
		JCheck( inRange && seen[0] && seen[1] && seen[2] && seen[3] && seen[4], "PickSpot count 5 stays in range and reaches every index" );
	}
	{
		const char *out[4] = { nullptr, nullptr, nullptr, nullptr };
		int n = SpotClassOrder( "info_player_deathmatch", "info_player_start", out, 4 );
		JCheck( n == 2 && !strcmp( out[0], "info_player_deathmatch" ) && !strcmp( out[1], "info_player_start" ), "SpotClassOrder removes duplicates of the fixed tail" );
		n = SpotClassOrder( nullptr, nullptr, out, 4 );
		JCheck( n == 2 && !strcmp( out[0], "info_player_deathmatch" ) && !strcmp( out[1], "info_player_start" ), "SpotClassOrder nullptr entries give the fixed classes" );
		n = SpotClassOrder( "", "x", out, 4 );
		JCheck( n == 3 && !strcmp( out[0], "x" ), "SpotClassOrder skips an empty entry, keeps x first" );
		n = SpotClassOrder( "a", "b", out, 1 );
		JCheck( n == 1 && !strcmp( out[0], "a" ), "SpotClassOrder max 1 gives one entry" );
		JCheck( SpotClassOrder( "a", "b", nullptr, 4 ) == 0 && SpotClassOrder( "a", "b", out, 0 ) == 0, "SpotClassOrder null out or max 0 gives 0" );
		n = SpotClassOrder( "INFO_PLAYER_START", nullptr, out, 4 );
		JCheck( n == 2 && !strcmp( out[0], "INFO_PLAYER_START" ) && !strcmp( out[1], "info_player_deathmatch" ), "SpotClassOrder duplicates are case-insensitive" );
	}
	JCheck( RefuseCommand( true, "jointeam" ) && RefuseCommand( true, "JoinTeam" ) && !RefuseCommand( false, "jointeam" ) && !RefuseCommand( true, "say" ) && !RefuseCommand( true, nullptr ), "RefuseCommand" );

	ALERT( at_console, "tf_intermission_join_selftest: %d passed, %d failed\n", g_jp, g_jf );
}

// ---- P15bi.2: tf_test_intermission_join (live) ----
int g_lp, g_lf;
void LCheck( bool ok, const char *name, const char *what )
{
	( ok ? g_lp : g_lf )++;
	ALERT( at_console, "TFINTERMISSIONJOIN %s %s %s\n", name, ok ? "PASS" : "FAIL", what );
}

bool CarriesNothing( CBasePlayer *p )
{
	if( p->m_pActiveItem )
		return false;
	for( int i = 0; i < MAX_ITEM_TYPES; i++ )
		if( p->m_rgpPlayerItems[i] )
			return false;
	for( int i = 0; i < MAX_AMMO_SLOTS; i++ )
		if( p->m_rgAmmo[i] != 0 )
			return false;
	return true;
}

// the staged part (DevFrame, called from StartFrame): 2 s after the bot was added, then 1 s after its kick
struct JoinTestState
{
	bool active = false;
	int stage = 0;		// 0 = bot-still, 1 = kick check
	float due = 0.0f;
	int botSlot = 0;
	int botUserId = 0;
	Vector botOrigin;
	Vector origins[33];
	bool wasHeld[33];
};
JoinTestState g_jt;

void JoinTestSummary( void )
{
	int humans = 0, bots = 0, held = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer())
			continue;
		( FBitSet( p->pev->flags, FL_FAKECLIENT ) ? bots : humans )++;
		if( IsHeld( p ))
			held++;
	}
	ALERT( at_console, "TFINTERMISSIONJOIN summary passed=%d failed=%d held=%d humans=%d bots=%d\n", g_lp, g_lf, held, humans, bots );
}

void Cmd_JoinTest_f( void )
{
	g_lp = g_lf = 0;
	if( !g_fGameOver || !g_pGameRules || !g_pGameRules->IsMultiplayer())
	{
		ALERT( at_console, "TFINTERMISSIONJOIN SKIP no intermission\n" );
		ALERT( at_console, "TFINTERMISSIONJOIN summary passed=0 failed=0 held=0 humans=0 bots=0\n" );
		return;
	}

	bool had[33] = { false };
	int heldBefore = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer())
			continue;
		had[i] = true;
		if( !IsHeld( p ))
			continue;
		heldBefore++;
		const bool bot = FBitSet( p->pev->flags, FL_FAKECLIENT ) != 0;
		LCheck( ( p->pev->effects & EF_NODRAW ) && p->pev->solid == SOLID_NOT && p->pev->movetype == MOVETYPE_NONE && p->pev->takedamage == DAMAGE_NO && CarriesNothing( p ) && p->IsAlive(), "held",
			UTIL_VarArgs( "player %d (%s): not drawn, not solid, no movement, no damage, nothing carried, alive", i, bot ? "bot" : "human" ));
		if( !bot )
			LCheck( p->m_fGameHUDInitialized && !p->m_fInitHUD, "hud", UTIL_VarArgs( "player %d: the HUD start ran during the intermission", i ));
		LCheck(( p->pev->origin - p->m_vecTfHoldOrigin ).Length() < 1.0f && p->m_vecTfHoldOrigin.Length() > 0.5f, "place", UTIL_VarArgs( "player %d is at his hold origin (not the world origin)", i ));
	}
	if( !heldBefore )
		ALERT( at_console, "TFINTERMISSIONJOIN held SKIP no held player yet\n" );

	const bool added = tf_bot_manager::Add( tf_bot::TeamArg::Auto, tf_bot::Difficulty::Normal, nullptr, "test" );
	int slot = 0;
	CBasePlayer *bot = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients && added; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && !had[i] )
		{
			slot = i;
			bot = p;
		}
	}
	LCheck( added && bot && IsHeld( bot ) && CarriesNothing( bot ), "bot-add", "a bot added during the intermission is held and carries nothing after Add returned" );
	if( !bot )
	{
		LCheck( false, "bot-still", "no test bot to watch" );
		JoinTestSummary();
		return;
	}
	g_jt.active = true;
	g_jt.stage = 0;
	g_jt.botSlot = slot;
	g_jt.botUserId = GETPLAYERUSERID( bot->edict());
	g_jt.botOrigin = bot->pev->origin;
	g_jt.due = gpGlobals->time + 2.0f;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		g_jt.wasHeld[i] = p && p->IsPlayer() && IsHeld( p ) && i != slot;
		if( p && p->IsPlayer())
			g_jt.origins[i] = p->pev->origin;
	}
}
}

void DevFrame( void )
{
	if( !g_jt.active || gpGlobals->time < g_jt.due )
		return;
	CBasePlayer *bot = (CBasePlayer *)UTIL_PlayerByIndex( g_jt.botSlot );
	if( g_jt.stage == 0 )
	{
		const bool ok = bot && bot->IsPlayer() && ( bot->pev->origin - g_jt.botOrigin ).Length() < 1.0f && CarriesNothing( bot ) && bot->pev->button == 0 && IsHeld( bot );
		LCheck( ok, "bot-still", "2 s later the held bot is at its hold place, carries nothing, presses nothing" );
		if( bot && bot->IsPlayer())
		{
			char sel[24];
			_snprintf( sel, sizeof( sel ), "#%d", GETPLAYERUSERID( bot->edict()));
			const int n = tf_bot_manager::Kick( sel, "test" );
			LCheck( n == 1, "kick", "the test bot was kicked" );
		}
		g_jt.stage = 1;
		g_jt.due = gpGlobals->time + 1.0f;
		return;
	}
	const bool freed = !bot || !bot->IsPlayer() || !tf_bot_manager::IsBot( bot ) || GETPLAYERUSERID( bot->edict()) != g_jt.botUserId;	// the stock ClientDisconnect returns early during the intermission: the player object stays; the bot is gone (or the quota gave the slot to a new bot, another user id)
	bool unchanged = true;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( i == g_jt.botSlot || !p || !p->IsPlayer() || !g_jt.wasHeld[i] )
			continue;
		if( !IsHeld( p ) || ( p->pev->origin - g_jt.origins[i] ).Length() > 1.0f )
			unchanged = false;
	}
	// the kick is a console command (the bot manager's KickOne): the engine runs it when the command buffer reaches it, which a driver that keeps a wait loop in the buffer can delay, so the slot being free is only reported
	LCheck( g_fGameOver && unchanged, "kick", UTIL_VarArgs( "1 s after the kick the intermission still runs (%d), no other held player changed (%d)", g_fGameOver ? 1 : 0, unchanged ? 1 : 0 ));
	ALERT( at_console, "TFINTERMISSIONJOIN kick INFO slot-free=%d\n", freed ? 1 : 0 );
	JoinTestSummary();
	g_jt.active = false;
}

void OnClientConnect( edict_t *ent )
{
	if( (int)CVAR_GET_FLOAT( "tf_dev_intermission_on_connect" ) == 0 )
		return;
	if( !ent || FBitSet( ent->v.flags, FL_FAKECLIENT ) || ENTINDEX( ent ) <= 1 )
		return;
	if( g_fGameOver || !g_pGameRules || !g_pGameRules->IsMultiplayer())
		return;
	CVAR_SET_FLOAT( "tf_dev_intermission_on_connect", 0 );
	ALERT( at_console, "TFINTERMISSION dev match-end why=connect player=%d\n", ENTINDEX( ent ));
	g_pGameRules->EndMultiplayerGame();
}

void RegisterDevCommands( void )
{
	CVAR_REGISTER( &tf_dev_intermission_on_connect_cvar );
	g_engfuncs.pfnAddServerCommand( "tf_intermission_join_selftest", Cmd_JoinSelftest_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_intermission_join", Cmd_JoinTest_f );
	CVAR_REGISTER( &tf_dev_intermission_autospots_cvar );
	g_engfuncs.pfnAddServerCommand( "tf_dev_match_end", Cmd_MatchEnd_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_intermission_spot", Cmd_Spot_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_intermission", Cmd_Test_f );
}

void OnServerActivate( void )
{
	const int n = (int)CVAR_GET_FLOAT( "tf_dev_intermission_autospots" );
	if( n <= 0 )
		return;
	CBaseEntity *spawns[64];
	const int count = FindSpawns( spawns, n < 64 ? n : 64 );
	for( int i = 0; i < count; i++ )
		MakeSpot( spawns[i]->GetAbsOrigin() + Vector( 0, 0, 64 ), Vector( 15, spawns[i]->GetAbsAngles().y, 0 ));
	ALERT( at_console, "TFINTERMISSION dev autospots requested=%d created=%d\n", n, count );
}
}
#endif // TF_DEV_TESTS
