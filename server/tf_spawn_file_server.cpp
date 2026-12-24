/*
tf_spawn_file_server.cpp - Tactical Force P15bk.1: the CSDM spawn point files in the team deathmatch and the free-for-all (see tf_spawn_file_server.h)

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
#include "gamerules/tf_mode.h"
#include "tf_spawn_file_server.h"
#include "tf_zombie_rules.h"
#include "tf_ffa_rules.h"
#include <math.h>
#include <string.h>
#include <stdio.h>

namespace sf = tf_spawn_file;

// the hidden spawn spot of one file point: no model (never sent to clients), SOLID_NOT; not a mapper entity (not in the FGD)
class CTfSpawnFilePoint : public CPointEntity
{
	DECLARE_CLASS( CTfSpawnFilePoint, CPointEntity );
};
LINK_ENTITY_TO_CLASS( tf_spawnfile_point, CTfSpawnFilePoint );

namespace tf_spawn_file_server
{
namespace
{
EHANDLE g_points[sf::kMaxPoints];
int g_nPoints = 0;
bool g_active = false;
bool g_multiplayer = true;
bool g_teamFallbackLogged[3] = { false, false, false };
int g_lastLine = 0;
// the last Pick, for the spawn log line written by ApplySpawnView
struct PickInfo { int player, line, team; float nearest; int freeCount, total; } g_lastPick = {};

const char *TeamName( int t )
{
	return t == 1 ? "rebel" : t == 2 ? "special-force" : "any";
}

const char *MapName( void )
{
	return gpGlobals && gpGlobals->mapname ? STRING( gpGlobals->mapname ) : "";
}

bool Blocked( const Vector &p )
{
	TraceResult tr;
	UTIL_TraceHull( p, p, ignore_monsters, human_hull, nullptr, &tr );
	return tr.fStartSolid || tr.fAllSolid;
}

bool HasFloor( const Vector &p )
{
	TraceResult tr;
	UTIL_TraceHull( p, p - Vector( 0, 0, sf::kFloorSearch ), ignore_monsters, human_hull, nullptr, &tr );
	return !( tr.fStartSolid || tr.fAllSolid ) && tr.flFraction < 1.0f;
}

void LogVec( char *buf, int size, const float *v )
{
	snprintf( buf, size, "(%.0f %.0f %.0f)", v[0], v[1], v[2] );
}

void RemoveAll( void )
{
	for( int i = 0; i < g_nPoints; i++ )
	{
		CBaseEntity *e = g_points[i];
		if( e )
			UTIL_Remove( e );
		g_points[i] = nullptr;
	}
	g_nPoints = 0;
	// anything left over (a class-search for safety, e.g. points of an earlier load kept by a stale handle)
	CBaseEntity *e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, "tf_spawnfile_point" )) != nullptr )
		UTIL_Remove( e );
	g_active = false;
	g_lastLine = 0;
}

LoadResult Load( tf_game_mode::Mode mode, bool nameOk, bool found, const char *text, int length, const char *source )
{
	LoadResult r = {};
	r.reason = sf::Reason::Off;
	RemoveAll();
	memset( g_teamFallbackLogged, 0, sizeof( g_teamFallbackLogged ));
	const bool modeUses = sf::ModeUsesFile( mode ) && g_multiplayer;
	sf::Point pts[sf::kMaxPoints];
	int nParsed = 0;
	if( modeUses && nameOk && found && length <= sf::kMaxFileBytes )
		nParsed = sf::Parse( text, length, pts, sf::kMaxPoints, r.stats );
	else
		memset( &r.stats, 0, sizeof( r.stats ));

	// D7: the world checks keep the usable points
	sf::Point keep[sf::kMaxPoints];
	int nKeep = 0;
	char b1[64], b2[64];
	for( int i = 0; i < nParsed; i++ )
	{
		const Vector in( pts[i].origin[0], pts[i].origin[1], pts[i].origin[2] );
		Vector out;
		const WorldCheck wc = CheckPoint( in, out );
		if( wc == WorldCheck::Solid || wc == WorldCheck::NoFloor )
		{
			if( wc == WorldCheck::Solid )
				r.solid++;
			else
				r.noFloor++;
			LogVec( b1, sizeof( b1 ), pts[i].origin );
			ALERT( at_aiconsole, "TFSPAWNFILE point line=%d check=%s origin=%s\n", pts[i].line, wc == WorldCheck::Solid ? "solid" : "no-floor", b1 );
			continue;
		}
		if( wc == WorldCheck::Lifted )
		{
			r.lifted++;
			LogVec( b1, sizeof( b1 ), pts[i].origin );
			ALERT( at_aiconsole, "TFSPAWNFILE point line=%d check=lifted origin=%s\n", pts[i].line, b1 );
			pts[i].origin[2] = out.z;
		}
		keep[nKeep++] = pts[i];
	}
	r.used = nKeep;
	r.reason = sf::Decide( modeUses, nameOk, found, length, nParsed, nKeep );

	if( r.reason == sf::Reason::Used )
	{
		for( int i = 0; i < nKeep; i++ )
		{
			const sf::Point &p = keep[i];
			char cls[] = "tf_spawnfile_point";
			CBaseEntity *e = CBaseEntity::Create( cls, Vector( p.origin[0], p.origin[1], p.origin[2] ), Vector( p.body[0], p.body[1], p.body[2] ));
			if( !e )
			{
				r.used = i;
				break;
			}
			const sf::SpawnView v = sf::ViewFor( p );
			e->pev->v_angle = Vector( v.angles[0], v.angles[1], v.angles[2] );
			e->pev->team = (int)p.team;
			e->pev->iuser1 = p.line;
			g_points[g_nPoints++] = e;
			if( v.pitchClamped || v.rollIgnored || v.disagree )
			{
				LogVec( b1, sizeof( b1 ), p.body );
				LogVec( b2, sizeof( b2 ), p.view );
				ALERT( at_aiconsole, "TFSPAWNFILE point line=%d check=%s body=%s view=%s\n", p.line,
					v.pitchClamped ? "pitch-clamped" : v.rollIgnored ? "roll-ignored" : "angles-disagree", b1, b2 );
			}
		}
		g_active = g_nPoints >= sf::kMinPoints;
		if( !g_active )
			r.reason = sf::Reason::TooFew;
	}

	const char *result = r.reason == sf::Reason::Used ? "used" : r.reason == sf::Reason::Off ? "off" : "fallback";
	ALERT( at_console, "TFSPAWNFILE map=%s mode=%s rules=%s file=%s result=%s reason=%s lines=%d parsed=%d bad=%d ignored=%d solid=%d nofloor=%d lifted=%d used=%d min=%d\n",
		MapName(), tf_game_mode::Name( mode ), g_multiplayer ? "mp" : "sp", source ? source : "-", result, sf::ReasonName( r.reason ), r.stats.lines, r.stats.parsed,
		r.stats.bad, r.stats.ignored, r.solid, r.noFloor, r.lifted, g_nPoints, sf::kMinPoints );
	for( int i = 0; i < r.stats.bad && i < sf::kLoggedBadLines; i++ )
		ALERT( at_console, "TFSPAWNFILE bad line=%d why=%s\n", r.stats.badLine[i], sf::LineErrorName( r.stats.badWhy[i] ));
	r.used = g_nPoints;
	return r;
}

bool FindMapFile( const char *path, byte *&data, int &len )
{
	len = 0;
	data = g_engfuncs.pfnLoadFileForMe( (char *)path, &len );
	return data != nullptr;
}

// reads `path` and loads it; the same for the map's own file and the test-build command
LoadResult LoadPath( tf_game_mode::Mode mode, const char *path, bool nameOk )
{
	byte *data = nullptr;
	int len = 0;
	const bool found = nameOk && FindMapFile( path, data, len );
	const LoadResult r = Load( mode, nameOk, found, data ? (const char *)data : nullptr, len, nameOk ? path : "-" );
	if( data )
		g_engfuncs.pfnFreeFile( data );
	return r;
}
}

WorldCheck CheckPoint( const Vector &in, Vector &out )
{
	out = in;
	WorldCheck wc = WorldCheck::Ok;
	if( Blocked( in ))
	{
		const Vector up = in + Vector( 0, 0, sf::kLiftUnits );
		if( Blocked( up ))
			return WorldCheck::Solid;
		out = up;
		wc = WorldCheck::Lifted;
	}
	if( !HasFloor( out ))
		return WorldCheck::NoFloor;
	return wc;
}

LoadResult OnLevelStart( tf_game_mode::Mode mode, bool multiplayer )
{
	g_multiplayer = multiplayer;
	char path[128];
	const bool nameOk = sf::FileName( MapName(), path, sizeof( path ));
	if( !sf::ModeUsesFile( mode ) || !multiplayer )
		return Load( mode, nameOk, false, nullptr, 0, nameOk ? path : "-" );	// off: nothing is read
	return LoadPath( mode, path, nameOk );
}

LoadResult LoadText( const char *text, int length, const char *sourceName, tf_game_mode::Mode mode )
{
	return Load( mode, true, text != nullptr, text, length, sourceName );
}

void Clear( void )
{
	RemoveAll();
}

bool Active( void ) { return g_active; }

int Count( void )
{
	int n = 0;
	for( int i = 0; i < g_nPoints; i++ )
		if( g_points[i].Get() && !( g_points[i]->pev->flags & FL_KILLME ))
			n++;
	return n;
}

bool IsFilePoint( const CBaseEntity *spot )
{
	return spot && spot->pev && FStrEq( STRING( spot->pev->classname ), "tf_spawnfile_point" );
}

int LastSpawnLine( void ) { return g_lastLine; }

CBaseEntity *Pick( CBasePlayer *pl, bool modeHasTeams, bool ignoreEnemies, bool *fullOut )
{
	if( fullOut )
		*fullOut = false;
	if( !g_active || !pl )
		return nullptr;
	const tf_teams::Team team = pl->m_tfTeam;
	if( modeHasTeams && team == tf_teams::Team::Unassigned )
		return nullptr;

	CBaseEntity *spots[sf::kMaxPoints];
	int nAllowed = 0;
	for( int i = 0; i < g_nPoints; i++ )
	{
		CBaseEntity *e = g_points[i];
		if( e && !( e->pev->flags & FL_KILLME ) && sf::TeamAllows( (tf_teams::Team)e->pev->team, team, modeHasTeams ))
			spots[nAllowed++] = e;
	}
	if( nAllowed == 0 )	// D12: nothing of this team's kind, every point is used (logged once per team per map)
	{
		for( int i = 0; i < g_nPoints; i++ )
			if( CBaseEntity *e = g_points[i] )
				spots[nAllowed++] = e;
		const int ti = (int)team < 0 || (int)team > 2 ? 0 : (int)team;
		if( nAllowed > 0 && !g_teamFallbackLogged[ti] )
		{
			g_teamFallbackLogged[ti] = true;
			ALERT( at_console, "TFSPAWNFILE team-fallback team=%s points=%d\n", TeamName( ti ), nAllowed );
		}
	}
	if( nAllowed == 0 )
		return nullptr;

	tf_ffa_rules::SpawnCand cand[sf::kMaxPoints];
	int free = 0;
	for( int i = 0; i < nAllowed; i++ )
	{
		float nearest = tf_ffa_rules::kNoEnemy;
		if( !ignoreEnemies )
			for( int k = 1; k <= gpGlobals->maxClients && k < 33; k++ )
			{
				CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( k );
				if( !p || !p->IsPlayer() || p == pl || !p->IsAlive() )
					continue;
				if( modeHasTeams && p->m_tfTeam == team )
					continue;
				const float d = ( p->GetAbsOrigin() - spots[i]->GetAbsOrigin()).Length();
				if( d < nearest )
					nearest = d;
			}
		cand[i].nearestEnemy = nearest;
		cand[i].free = IsSpawnPointValid( pl, spots[i] ) != FALSE;
		if( cand[i].free )
			free++;
	}
	bool telefrag = false;
	const int pick = tf_ffa_rules::PickSpawn( cand, nAllowed, RANDOM_FLOAT( 0.0f, 0.9999f ), telefrag );
	if( pick < 0 || telefrag )	// D13: every point taken, no telefrag: the mode's own pick for this spawn
	{
		if( fullOut )
			*fullOut = true;
		ALERT( at_aiconsole, "TFSPAWNFILE full player=%d points=%d fallback=map\n", pl->entindex(), nAllowed );
		return nullptr;
	}
	g_lastPick.player = pl->entindex();
	g_lastPick.line = spots[pick]->pev->iuser1;
	g_lastPick.team = spots[pick]->pev->team;
	g_lastPick.nearest = cand[pick].nearestEnemy;
	g_lastPick.freeCount = free;
	g_lastPick.total = nAllowed;
	return spots[pick];
}

void ApplySpawnView( CBasePlayer *pl, CBaseEntity *spot )
{
	const Vector view = spot->pev->v_angle;
	pl->pev->v_angle = view;
	pl->SetAbsAngles( view );
	pl->pev->fixangle = TRUE;
	g_lastLine = spot->pev->iuser1;
	char nearest[24];
	if( g_lastPick.player == pl->entindex() && g_lastPick.line == spot->pev->iuser1 && g_lastPick.nearest < tf_ffa_rules::kNoEnemy )
		snprintf( nearest, sizeof( nearest ), "%.0f", g_lastPick.nearest );
	else
		snprintf( nearest, sizeof( nearest ), "none" );
	const bool mine = g_lastPick.player == pl->entindex();
	ALERT( at_aiconsole, "TFSPAWNFILE spawn player=%d team=%s line=%d origin=(%.0f %.0f %.0f) view=(%.0f %.0f %.0f) nearest=%s free=%d/%d\n", pl->entindex(),
		TeamName( spot->pev->team ), spot->pev->iuser1, spot->GetAbsOrigin().x, spot->GetAbsOrigin().y, spot->GetAbsOrigin().z, view.x, view.y, view.z, nearest,
		mine ? g_lastPick.freeCount : 0, mine ? g_lastPick.total : 0 );
}
}

#ifdef TF_DEV_TESTS
// ---------------------------------------------------------------------------------------------------------------------------------------
// test build only: tf_test_spawnfile, tf_dev_spawnfile_load, tf_dev_spawnfile_list
// ---------------------------------------------------------------------------------------------------------------------------------------
namespace tf_spawn_file_server
{
namespace
{
int g_tp, g_tf;

void Check( bool ok, const char *name )
{
	( ok ? g_tp : g_tf )++;
	ALERT( at_console, "%s tf_test_spawnfile %s\n", ok ? "PASS" : "FAIL", name );
}

void Skip( const char *name, const char *why )
{
	ALERT( at_console, "SKIP tf_test_spawnfile %s: %s\n", name, why );
}

// map spots of both classes
int MapSpots( CBaseEntity **out, int max )
{
	static const char *kClasses[2] = { "info_player_deathmatch", "info_player_start" };
	int n = 0;
	for( int c = 0; c < 2; c++ )
	{
		CBaseEntity *e = nullptr;
		while( n < max && ( e = UTIL_FindEntityByClassname( e, kClasses[c] )) != nullptr )
			if( e->GetAbsOrigin() != g_vecZero )
				out[n++] = e;
	}
	return n;
}

// one point line of a synthetic file (10 numbers, or 6 when view is null)
void AppendPoint( char *buf, int size, const Vector &o, float bodyPitch, float yaw, int team, const float *view )
{
	const int at = (int)strlen( buf );
	if( view )
		snprintf( buf + at, size - at, "%d %d %d %.0f %.0f 0 %d %.0f %.0f %.0f\r\n", (int)o.x, (int)o.y, (int)o.z, bodyPitch, yaw, team, view[0], view[1], view[2] );
	else
		snprintf( buf + at, size - at, "%d %d %d %.0f %.0f 0\n", (int)o.x, (int)o.y, (int)o.z, bodyPitch, yaw );
}

CBasePlayer *Host( void )
{
	CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( 1 );
	return p && p->IsPlayer() && p->IsAlive() ? p : nullptr;
}

struct Saved { Vector origin, angles, vangle, vel; int fix; };
Saved Save( CBasePlayer *p ) { return { p->GetAbsOrigin(), p->GetAbsAngles(), p->pev->v_angle, p->GetAbsVelocity(), p->pev->fixangle }; }
void Restore( CBasePlayer *p, const Saved &s )
{
	UTIL_SetOrigin( p, s.origin );
	p->SetAbsAngles( s.angles );
	p->pev->v_angle = s.vangle;
	p->SetAbsVelocity( s.vel );
	p->pev->fixangle = s.fix;
}

struct Parked
{
	CBasePlayer *p[32];
	Saved s[32];
	int n;
	// every other living player is put on `where` (the host's own place), so he occupies no spawn point
	void Park( const Vector &where )
	{
		n = 0;
		for( int i = 2; i <= gpGlobals->maxClients && i < 33; i++ )
		{
			CBasePlayer *q = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( q && q->IsPlayer() && q->IsAlive() )
			{
				p[n] = q;
				s[n++] = Save( q );
				UTIL_SetOrigin( q, where );
			}
		}
	}
	void Unpark( void )
	{
		for( int i = 0; i < n; i++ )
			Restore( p[i], s[i] );
		n = 0;
	}
};

bool IsFilePt( CBaseEntity *e ) { return e && IsFilePoint( e ); }

// a pick that is not the "everything occupied" case, retried a few times (bots may stand on a spot)
CBaseEntity *PickRetry( CBasePlayer *pl, bool teams, bool ignoreEnemies )
{
	for( int t = 0; t < 8; t++ )
		if( CBaseEntity *e = Pick( pl, teams, ignoreEnemies ))
			return e;
	return nullptr;
}

void SelfTest( void )
{
	g_tp = g_tf = 0;
	ITfGameMode *mode = tf_mode::Active();
	if( !mode || !g_pGameRules )
	{
		ALERT( at_console, "tf_test_spawnfile: no game mode\n" );
		return;
	}
	const tf_game_mode::Mode kind = mode->Kind();
	const bool mp = g_pGameRules->IsMultiplayer() != FALSE;
	const bool teams = kind == tf_game_mode::Mode::TeamDeathmatch;
	const bool fileMode = sf::ModeUsesFile( kind ) && mp;
	CBasePlayer *host = Host();
	ALERT( at_console, "TFSPAWNFILETEST map=%s mode=%s rules=%s\n", MapName(), tf_game_mode::Name( kind ), mp ? "mp" : "sp" );
	if( !host )
	{
		ALERT( at_console, "tf_test_spawnfile: needs a living player 1\n" );
		return;
	}
	const Saved hostSaved = Save( host );
	const tf_teams::Team hostTeam = host->m_tfTeam;
	const int startCount = Count();
	const bool startActive = Active();
	CBaseEntity *spots[128];
	const int nSpots = MapSpots( spots, 128 );

	// the map's own file, reloaded so the checks see a clean state
	const LoadResult real = OnLevelStart( kind, mp );
	Check( Active() == ( fileMode && real.reason == sf::Reason::Used ), "mode gate: active only in a file mode (multiplayer) with a valid file" );
	Check( fileMode || ( !Active() && Count() == 0 && real.reason == sf::Reason::Off ), "modes without files keep the map spawns (off, no points)" );

	if( !mp )
	{
		CBaseEntity *starts = UTIL_FindEntityByClassname( nullptr, "info_player_start" );
		edict_t *e = g_pGameRules->GetPlayerSpawnSpot( host );
		CBaseEntity *s = e ? CBaseEntity::Instance( e ) : nullptr;
		Check( !Active() && Count() == 0, "sp uses no file" );
		Check( starts && s && !IsFilePoint( s ) && ( host->GetAbsOrigin() - ( s->GetAbsOrigin() + Vector( 0, 0, 1 ))).Length() < 0.5f, "sp: the spawn is a map spot" );
		Restore( host, hostSaved );
	}
	else if( fileMode && nSpots < 4 )
		Skip( "file cases", "the map has fewer than 4 spawn spots" );

	if( real.reason == sf::Reason::Used )
	{
		Vector out;
		bool allOk = true;
		for( int i = 0; i < g_nPoints; i++ )
			allOk = allOk && g_points[i].Get() && CheckPoint( g_points[i]->GetAbsOrigin(), out ) == WorldCheck::Ok;
		Check( Count() == real.used && allOk, "points match the load and pass the world check" );
		int seen[sf::kMaxPoints] = {}, distinct = 0, filePicks = 0;
		for( int k = 0; k < 32; k++ )
		{
			CBaseEntity *e = PickRetry( host, teams, true );
			if( !IsFilePt( e ))
				continue;
			filePicks++;
			for( int i = 0; i < g_nPoints; i++ )
				if( g_points[i].Get() == e->edict() && !seen[i]++ )
					distinct++;
		}
		Check( filePicks == 32 && distinct >= ( real.used < 4 ? real.used : 4 ), "picks are file points (32 of 32, at least 4 distinct)" );
		if( kind == tf_game_mode::Mode::Zombie )	// P15ci.7: the Zombie game play spawns a human and a zombie on random file points, whatever the point's team column says
		{
			int ruleFile[2] = { 0, 0 }, ruleSeen = 0;
			const int sides[2] = { tf_zombie_rules::kHumanTeam, tf_zombie_rules::kZombieTeam };
			for( int sd = 0; sd < 2; sd++ )
			{
				host->m_tfTeam = (tf_teams::Team)sides[sd];
				for( int k = 0; k < 16; k++ )
				{
					edict_t *e = g_pGameRules->GetPlayerSpawnSpot( host );
					CBaseEntity *s = e ? CBaseEntity::Instance( e ) : nullptr;
					if( IsFilePt( s ))
						ruleFile[sd]++;
					ruleSeen++;
				}
			}
			host->m_tfTeam = hostTeam;
			Check( ruleSeen == 32 && ruleFile[0] == 16 && ruleFile[1] == 16, "P15ci.7 zombie: GetPlayerSpawnSpot gives a file point for a human and for a zombie (16 of 16 each)" );
		}
	}
	else if( fileMode )
		Skip( "points match the load", "the map has no valid spawn file" );

	if( !fileMode )
		Skip( "file cases", "not a file mode in multiplayer" );
	if( fileMode && nSpots >= 4 )
	{
		const Vector a = spots[0]->GetAbsOrigin(), b = spots[nSpots - 1]->GetAbsOrigin();
		const float viewA[3] = { 10, 33, 0 }, viewB[3] = { -20, 200, 0 };
		char txt[1024];

		// view pitch from the file: two points whose body pitch differs from the view pitch, and a 6-column point
		txt[0] = 0;
		AppendPoint( txt, sizeof( txt ), a, -30, 33, 0, viewA );
		AppendPoint( txt, sizeof( txt ), b, 60, 200, 0, viewB );
		LoadResult r = LoadText( txt, (int)strlen( txt ), "selftest", kind );
		if( r.reason == sf::Reason::Used )
		{
			bool placed = true, pitch = true, fix = true;
			int spawns = 0;
			for( int k = 0; k < 24; k++ )
			{
				CBaseEntity *e = PickRetry( host, teams, true );
				if( !e )
					continue;
				host->pev->fixangle = 0;
				ApplySpawnView( host, e );
				host->SetAbsOrigin( e->GetAbsOrigin() + Vector( 0, 0, 1 ));
				spawns++;
				const bool isA = e->pev->iuser1 == 1;
				placed = placed && fabsf( host->pev->v_angle.x - ( isA ? 10.0f : -20.0f )) < 0.01f && fabsf( host->pev->v_angle.y - ( isA ? 33.0f : 200.0f - 360.0f )) < 0.01f
					&& host->pev->v_angle.z == 0 && host->GetAbsAngles() == host->pev->v_angle;
				pitch = pitch && host->pev->v_angle.x != ( isA ? -30.0f : 60.0f );
				fix = fix && host->pev->fixangle != 0;
			}
			Check( spawns > 0 && placed && pitch && fix, "the spawn view is the file's view (pitch included, roll 0, fixangle), not the body angles" );
			Restore( host, hostSaved );
			// the spawn through the game rules: the host is placed on the point
			const int bodyPitch = 5;
			txt[0] = 0;
			AppendPoint( txt, sizeof( txt ), a, bodyPitch, 90, 0, nullptr );
			AppendPoint( txt, sizeof( txt ), b, bodyPitch, 90, 0, nullptr );
			LoadText( txt, (int)strlen( txt ), "selftest", kind );
			bool six = true, atPoint = true;
			int n6 = 0;
			for( int k = 0; k < 12; k++ )
			{
				edict_t *ed = g_pGameRules->GetPlayerSpawnSpot( host );
				CBaseEntity *s = ed ? CBaseEntity::Instance( ed ) : nullptr;
				if( !IsFilePt( s ))
					continue;
				n6++;
				six = six && fabsf( host->pev->v_angle.x - bodyPitch ) < 0.01f && fabsf( host->pev->v_angle.y - 90.0f ) < 0.01f;
				atPoint = atPoint && ( host->GetAbsOrigin() - ( s->GetAbsOrigin() + Vector( 0, 0, 1 ))).Length() < 0.5f && host->pev->fixangle != 0
					&& host->GetAbsAngles() == host->pev->v_angle;
			}
			Check( n6 > 0 && six, "a 6-column point uses its body angles as the view" );
			Check( n6 > 0 && atPoint, "the spawn places the player on the file point (origin + 1 z, v_angle = angles, fixangle)" );
			Restore( host, hostSaved );
		}
		else
			Skip( "view pitch from the file", "the two map spots are not usable file points" );

		// the file inactive: a map spot keeps the level view
		LoadText( "", 0, "selftest", kind );
		Check( !Active() && Count() == 0, "an empty text is no file (empty)" );
		{
			edict_t *ed = g_pGameRules->GetPlayerSpawnSpot( host );
			CBaseEntity *s = ed ? CBaseEntity::Instance( ed ) : nullptr;
			Check( s && !IsFilePoint( s ) && host->pev->v_angle == g_vecZero && host->GetAbsAngles() == s->GetAbsAngles(), "map spots keep the level view (v_angle 0, spot angles)" );
			Restore( host, hostSaved );
		}

		// world checks
		{
			Vector o;
			const Vector s0 = a;
			TraceResult tr;
			UTIL_TraceHull( s0, s0 - Vector( 0, 0, 512 ), ignore_monsters, human_hull, nullptr, &tr );
			const Vector rest = tr.vecEndPos;
			const WorldCheck ok = CheckPoint( s0, o );
			const WorldCheck lifted = CheckPoint( rest - Vector( 0, 0, 18 ), o );
			const bool liftedOk = lifted == WorldCheck::Lifted && fabsf( o.z - rest.z ) < 0.5f;
			const WorldCheck solid = CheckPoint( Vector( 60000, 60000, 60000 ), o );
			const WorldCheck up = CheckPoint( s0 + Vector( 0, 0, 2000 ), o );
			Check( ok == WorldCheck::Ok, "world check: a map spot is Ok" );
			Check( liftedOk, "world check: a point 18 below the floor rest is Lifted to the rest origin" );
			Check( solid == WorldCheck::Solid, "world check: a point outside the world is Solid" );
			Check( up == WorldCheck::Solid || up == WorldCheck::NoFloor, "world check: a spot 2000 up is Solid or NoFloor" );
		}

		// occupancy: two points >= 300 u apart and >= 400 u from the host; every other living player is first parked on the host, so only the two moved ones can occupy a point
		int ia = -1, ib = -1;
		for( int i = 0; i < nSpots && ib < 0; i++ )
		{
			if(( spots[i]->GetAbsOrigin() - hostSaved.origin ).Length() < 400.0f )
				continue;
			if( ia < 0 )
				ia = i;
			else if(( spots[i]->GetAbsOrigin() - spots[ia]->GetAbsOrigin()).Length() >= 300.0f )
				ib = i;
		}
		if( ib < 0 )
			Skip( "occupied point", "no two map spots 300 units apart and 400 from the host" );
		else
		{
			const Vector pa = spots[ia]->GetAbsOrigin(), pb = spots[ib]->GetAbsOrigin();
			txt[0] = 0;
			AppendPoint( txt, sizeof( txt ), pa, 0, 0, 0, viewA );
			AppendPoint( txt, sizeof( txt ), pb, 0, 90, 0, viewB );
			LoadText( txt, (int)strlen( txt ), "selftest", kind );
			Parked park;
			park.Park( hostSaved.origin );
			if( !Active() )
				Skip( "occupied point", "the two spots are not usable file points" );
			else if( park.n < 1 )
				Skip( "occupied point", "needs a second living player" );
			else
			{
				UTIL_SetOrigin( park.p[0], pa );
				int onlyB = 0, any = 0;
				for( int k = 0; k < 16; k++ )
				{
					CBaseEntity *e = Pick( host, teams, true );
					if( !e )
						continue;
					any++;
					if( e->pev->iuser1 == 2 )
						onlyB++;
				}
				Check( any > 0 && any == onlyB, "an occupied point is skipped (16 picks, only the free point)" );
				if( park.n < 2 )
					Skip( "all occupied -> map spawn", "needs 3 living players" );
				else
				{
					const float h1 = park.p[0]->pev->health, h2 = park.p[1]->pev->health;
					UTIL_SetOrigin( park.p[1], pb );
					bool full = false;
					CBaseEntity *e = Pick( host, teams, true, &full );
					CBaseEntity *spot = nullptr;
					const bool got = mode->GetPlayerSpawnSpot( host, spot );
					const bool mapSpot = !got || ( spot && !IsFilePoint( spot ));
					Check( !e && full, "all points occupied: the file gives no point (no telefrag)" );
					Check( mapSpot && park.p[0]->pev->health == h1 && park.p[1]->pev->health == h2, "all points occupied: the mode falls back to a map spot, nobody took damage" );
				}
			}
			park.Unpark();
		}

		// teams (team deathmatch only)
		if( teams && ib >= 0 )
		{
			const Vector pa = spots[ia]->GetAbsOrigin(), pb = spots[ib]->GetAbsOrigin();
			Parked park;
			park.Park( hostSaved.origin );
			txt[0] = 0;
			AppendPoint( txt, sizeof( txt ), pa, 0, 0, 1, viewA );
			AppendPoint( txt, sizeof( txt ), pb, 0, 90, 2, viewB );
			LoadText( txt, (int)strlen( txt ), "selftest", kind );
			if( Active() )
			{
				bool rebelOk = true, sfOk = true;
				int nr = 0, ns = 0;
				host->m_tfTeam = tf_teams::Team::Rebel;
				for( int k = 0; k < 8; k++ )
					if( CBaseEntity *e = PickRetry( host, true, true ))
					{
						nr++;
						rebelOk = rebelOk && e->pev->team == 1;
					}
				host->m_tfTeam = tf_teams::Team::SpecialForce;
				for( int k = 0; k < 8; k++ )
					if( CBaseEntity *e = PickRetry( host, true, true ))
					{
						ns++;
						sfOk = sfOk && e->pev->team == 2;
					}
				host->m_tfTeam = hostTeam;
				Check( nr > 0 && rebelOk && ns > 0 && sfOk, "team filter: a team 1 point only for Rebel, a team 2 point only for Special Force" );
			}
			else
				Skip( "team filter", "the two spots are not usable file points" );
			txt[0] = 0;
			AppendPoint( txt, sizeof( txt ), pa, 0, 0, 2, viewA );
			AppendPoint( txt, sizeof( txt ), pb, 0, 90, 2, viewB );
			LoadText( txt, (int)strlen( txt ), "selftest", kind );
			if( Active() )
			{
				host->m_tfTeam = tf_teams::Team::Rebel;
				CBaseEntity *e = PickRetry( host, true, true );
				host->m_tfTeam = hostTeam;
				Check( e && e->pev->team == 2 && g_teamFallbackLogged[1], "team fallback: a team with no point of its own uses every point (logged once)" );
			}
			else
				Skip( "team fallback", "the two spots are not usable file points" );
			park.Unpark();
		}
		else if( !teams )
			Skip( "team filter / team fallback", "not team deathmatch" );
		else
			Skip( "team filter / team fallback", "no two map spots 300 units apart and 400 from the host" );

		// invalid text falls back
		txt[0] = 0;
		AppendPoint( txt, sizeof( txt ), a, 0, 0, 0, viewA );
		const LoadResult one = LoadText( txt, (int)strlen( txt ), "selftest", kind );
		Check( one.reason == sf::Reason::TooFew && Count() == 0 && !Active(), "invalid text: 1 good point -> too-few, no points" );
		const char junk[] = "hello world\nfoo bar baz\n";
		const LoadResult garbage = LoadText( junk, (int)sizeof( junk ) - 1, "selftest", kind );
		Check( garbage.reason == sf::Reason::Empty && garbage.stats.bad == 2 && Count() == 0 && !Active(), "invalid text: garbage -> empty, bad lines counted" );
	}

	// put everything back as it was
	Restore( host, hostSaved );
	host->m_tfTeam = hostTeam;
	OnLevelStart( kind, mp );
	Check( Active() == startActive && Count() == startCount, "restored: the map's own file is loaded again" );
	ALERT( at_console, "tf_test_spawnfile: %d passed, %d failed\n", g_tp, g_tf );
}

void Cmd_Load_f( void )
{
	ITfGameMode *mode = tf_mode::Active();
	if( !mode )
		return;
	char def[128];
	const char *path = CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : nullptr;
	if( !path )
	{
		if( !sf::FileName( MapName(), def, sizeof( def )))
		{
			ALERT( at_console, "tf_dev_spawnfile_load: the map name cannot name a file\n" );
			return;
		}
		path = def;
	}
	LoadPath( mode->Kind(), path, true );
}

void Cmd_List_f( void )
{
	for( int i = 0; i < g_nPoints; i++ )
	{
		CBaseEntity *e = g_points[i];
		if( !e )
			continue;
		ALERT( at_console, "TFSPAWNFILE point ent=%d line=%d team=%s origin=(%.0f %.0f %.0f) body=(%.0f %.0f %.0f) view=(%.0f %.0f %.0f)\n", e->entindex(), e->pev->iuser1,
			TeamName( e->pev->team ), e->GetAbsOrigin().x, e->GetAbsOrigin().y, e->GetAbsOrigin().z, e->GetAbsAngles().x, e->GetAbsAngles().y, e->GetAbsAngles().z,
			e->pev->v_angle.x, e->pev->v_angle.y, e->pev->v_angle.z );
	}
	ALERT( at_console, "TFSPAWNFILE list points=%d active=%d\n", g_nPoints, g_active ? 1 : 0 );
}
}

void RegisterCommands( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_spawnfile", SelfTest );
	g_engfuncs.pfnAddServerCommand( "tf_dev_spawnfile_load", Cmd_Load_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_spawnfile_list", Cmd_List_f );
}
}
#endif
