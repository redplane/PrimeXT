/*
tf_spawn_file.h - Tactical Force P15bk.1: the CSDM spawn point files (maps/<map>.spawns.cfg) of the team deathmatch and the free-for-all
Pure functions, no engine calls: compiled into the server and the client so the client self-test (tf_mode_selftest) can check every branch.
Format (CSDM 2.1.2): one point per line, 10 numbers (origin x y z, body angles pitch yaw roll, team, view angles pitch yaw roll) or 6 numbers (origin,
body angles). Design: plans/2026-12-14_2026-12-18/p15bk1-csdm-spawn-files/architecture-design.md; rules in TACTICAL_FORCE.md "Spawn point files (P15bk.1)".

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_game_mode.h"
#include "tf_teams.h"

namespace tf_spawn_file
{
constexpr int   kMaxPoints    = 128;	// points after this are ignored (counted)
constexpr int   kMinPoints    = 2;	// fewer usable points: the file is not used (CSDM's minimum)
constexpr int   kMaxFileBytes = 65536;	// a larger file is not parsed
constexpr int   kMaxLineChars = 256;
constexpr int   kMaxMapName   = 64;
constexpr float kMaxCoord     = 65536.0f;	// |origin| sanity bound
constexpr float kLiftUnits    = 18.0f;	// standing minus duck hull half-height (D7)
constexpr float kFloorSearch  = 256.0f;	// no ground within this below a point: no-floor (D7)
constexpr int   kLoggedBadLines = 4;
constexpr float kMaxViewPitch = 89.0f;	// the view pitch is clamped to [-89, 89] (D9)

enum class LineError : unsigned char { None = 0, Columns, Number, Range, Team, TooLong };

// body = columns 4-6; view = columns 8-10 (10 columns) or a copy of body (6 columns, hasView false); team Unassigned = any (column 7 = 0 or a 6-column line)
struct Point { float origin[3]; float body[3]; float view[3]; bool hasView; tf_teams::Team team; int line; };
struct ParseStats
{
	int lines, comments, parsed, bad, ignored;
	int badLine[kLoggedBadLines]; LineError badWhy[kLoggedBadLines];	// the first bad lines, in order
};

// text need not be NUL-terminated; length <= kMaxFileBytes is the caller's check. Returns the number of points written (<= maxOut, <= kMaxPoints); the good points beyond are counted in stats.ignored.
int Parse( const char *text, int length, Point *out, int maxOut, ParseStats &stats );
bool FileName( const char *map, char *out, int outSize );	// "maps/<map>.spawns.cfg"; false for null / empty / too long / '/', '\\', ':' or ".." / too small a buffer
bool ModeUsesFile( tf_game_mode::Mode m );	// TeamDeathmatch, FreeForAll, Zombie (P15ci.7)
bool TeamAllows( tf_teams::Team pointTeam, tf_teams::Team playerTeam, bool modeHasTeams );	// FFA: true; TDM: any-point or same team
float NormalizeAngle( float a );	// (-180, 180]

// D9: the view a spawn applies: view (or body when !hasView), each angle normalised, pitch clamped to +-kMaxViewPitch, roll 0.
// pitchClamped / rollIgnored / disagree (10 columns: |body yaw - view yaw| > 1 degree) report what was changed or found, for the logs.
struct SpawnView { float angles[3]; bool pitchClamped, rollIgnored, disagree; };
SpawnView ViewFor( const Point &p );

enum class Reason : unsigned char { Used = 0, Off, BadName, Missing, Empty, TooLarge, TooFew };
// modeUses false -> Off; !nameOk -> BadName; !found -> Missing; bytes > kMaxFileBytes -> TooLarge; parsed == 0 -> Empty; usable < kMinPoints -> TooFew; else Used
Reason Decide( bool modeUses, bool nameOk, bool found, int bytes, int parsed, int usable );
const char *ReasonName( Reason r );	// "used", "off", "bad-name", "missing", "empty", "too-large", "too-few"; "" out of range
const char *LineErrorName( LineError e );	// "", "columns", "number", "range", "team", "too-long"; "" out of range
}
