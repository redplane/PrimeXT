/*
tf_hostage_rules.h - Tactical Force P15cm.1: the pure rules of hostage rescue (zones, the map filter, the killer's team, the hostage characteristic and its model)
Compiled into the client, server and menu DLL. No engine calls, so the client self-test (tf_hostage_selftest) checks every branch.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_round_rules.h"

namespace tf_hostage_rules
{
constexpr float kInchesPerMeter = 39.37f;
constexpr float kHealth = 100.0f;						// H12
constexpr float kInfoRescueHalfWidth = 64.0f, kInfoRescueHalfHeight = 64.0f;	// H29: info_hostage_rescue, a 128 u box
constexpr float kSpawnRescueRadius = 4.0f * kInchesPerMeter;			// H29: the fallback, within 4 m of a Special Force spawn point
constexpr float kSpawnRescueHeight = 72.0f;					// u above and below the spawn point's origin
constexpr const char *kClassname = "hostage_entity";
constexpr const char *kFallbackModel = "models/npc/hostage/hostage.mdl";	// P15cm.2 (H5): the Condition Zero hostage model, installed by import-dev-assets.bat (its sequence-group files hostage01..08.mdl sit next to it)
constexpr const char *kScientistModel = "models/scientist.mdl";		// H4: a monster_scientist of a hostage rescue map shows it when it is installed, else the hostage model
constexpr int kSequenceGroupFiles = 8;						// hostage01.mdl .. hostage08.mdl, the engine loads them by the model's own path

// H14 (human addition 2026-12-26): the characteristic stays hidden from players. It is one small enum with ONE mapping function from a characteristic to a model, so a model per characteristic
// can be added later (models/npc/hostage/<trait>.mdl) without touching any other code; today every characteristic maps to the same model.
enum class Trait : unsigned char { Coward = 0, Neutral, Brave, Count };
bool TraitFromName( const char *name, Trait &out );	// "coward" / "neutral" / "brave" (letter case ignored); anything else (nullptr, "", "random") -> false, out untouched
const char *TraitName( Trait t );			// "coward", "neutral", "brave"; "" out of range
bool TraitFromKey( const char *value, Trait &out, bool &random );	// P15cm.2 (H14): the mapper's key: a name -> that trait; "random", "" or nullptr -> random = true; anything else -> false
Trait DrawTrait( float roll );						// roll in [0,1): < 1/3 Coward, < 2/3 Neutral, else Brave (one third each); out of range is clamped
const char *ModelFor( Trait t );			// the model of a hostage with this characteristic: kFallbackModel for every one today; never null

enum class ZoneKind : unsigned char { Brush = 0, Point, SpawnFallback };
struct Zone { ZoneKind kind; float mins[3], maxs[3]; };	// Brush / Point: the box; SpawnFallback: the box around the spawn point (the radius is horizontal, see Inside)
Zone BrushZone( const float mins[3], const float maxs[3] );
Zone PointZone( const float origin[3] );	// 128 u box (+/- 64 on every axis)
Zone SpawnZone( const float origin[3] );	// a cylinder of kSpawnRescueRadius, +/- kSpawnRescueHeight, stored as the box around it
bool Inside( const Zone &z, const float point[3] );	// a box test (edges inside); a SpawnFallback is also within the radius horizontally
// the zones of a map: the brush and point zones when there is at least one (no fallback); else one SpawnFallback per Special Force spawn; returns the count written (<= cap)
int BuildZones( const Zone *brushAndPoint, int nBrushAndPoint, const float ( *sfSpawns )[3], int nSpawns, Zone *out, int cap );
bool InsideAny( const Zone *zones, int n, const float point[3] );

// the map filter (H2, H3, H4): true = the entity is refused at spawn
bool IsHostageClass( const char *classname );				// hostage_entity, func_hostage_rescue, info_hostage_rescue (letter case ignored)
bool IsScientistOnCsMap( const char *classname, const char *map );	// monster_scientist on a cs_ map
bool ShouldRemove( const char *classname, const char *map, bool keepsHostages );	// a hostage class outside hostage rescue
bool ReplaceScientist( const char *classname, const char *map, bool keepsHostages );	// a scientist on a cs_ map in hostage rescue: becomes a hostage_entity (H4)
tf_round_rules::HostageKiller KillerOf( int attackerTeam );	// tf_teams numbers: 1 Rebel, 2 Special Force, anything else (world, none, spectator, -1) -> None

// ---- P15cm.2: what the hostage notices (H8 to H11), what it says (H7), and the animation names it asks the model for ----

// H9, H10: a player the hostage "sees": alive, not a ghost, in line of sight (the server's trace), within kSeeRange, and not announced to this player within kSeeRepeat
constexpr float kSeeRange = 25.0f * kInchesPerMeter, kSeeRepeat = 10.0f;
bool SeesFor( float dist, bool lineOfSight, bool alive, bool ghost, float now, float lastAnnouncedForHim );

// H11: a gun pointed at the hostage
constexpr float kAimConeDeg = 10.0f, kAimRange = 15.0f * kInchesPerMeter, kAimHold = 0.3f, kScaredLinger = 1.0f;
enum class HeldKind : unsigned char { None = 0, Gun, Melee, Grenade, Shield, Other };	// Other: the C4 and the tools
bool AimCounts( HeldKind held, bool alive, float dist, float offAxisDeg, bool lineOfSight );	// a Gun, alive, dist <= kAimRange, offAxis <= kAimConeDeg, line of sight
// the per-player aim timer: aimed for at least kAimHold -> scared; the fear stays kScaredLinger after the last tick of a qualified aim; a break in the aim resets the hold
struct AimTimer { float since = -1.0f, lastAimed = -100.0f; };
bool StepAim( AimTimer &t, bool aimedNow, float now );	// true while the hostage is scared by this player

// H7: the voice, at most one line every kVoiceGap s per hostage; a death line is always allowed
constexpr float kVoiceGap = 3.0f;
enum class Voice : unsigned char { SeenBySf = 0, SeenByRebel, Pain, Death, Flashed, Grenade, Obeyed, Refused, Rescued, NearZone, Flee, Count };
int VoiceGroupCount( Voice v );				// the groups a voice draws from: SeenBySf 2 (hwavect, hseenbyct), the others 1; 0 out of range
const char *VoiceGroup( Voice v, int alternative );	// SeenBySf: "hwavect" (0) / "hseenbyct" (1); SeenByRebel "hseenbyt"; Pain "hpain"; Death "hdie"; Flashed "hflash"; Grenade "hgrenade"; Obeyed "huse"; Refused "hunuse";
							// Rescued "hrescued"; NearZone "hseezone"; Flee "hretreat"; nullptr past the end
int VoiceFileCount( const char *group );		// the fixed list of the CS RED names (no .ztmp); 0 for an unknown group
const char *VoiceFile( const char *group, int i );	// "hostage/hwavect/overhere1.wav" (the path below sound/); nullptr out of range
bool VoiceAllowed( float now, float lastVoice, bool deathOrPain );	// now - lastVoice >= kVoiceGap; a death line is always allowed ("deathOrPain" is the death only: a pain line waits for the gap)
int VoiceGroupTotal( void );				// the number of groups, for the import check and the tests
const char *VoiceGroupAt( int i );			// every group name once

// the sequences, found by name (never by index), the first name present in the model wins; the role is what the code asks for
enum class Seq : unsigned char { Idle = 0, Wave, Scared, Blinded, Walk, Run, WalkScared, CrouchIdle, Cower, Flinch, Count };
const char *SeqName( Seq s, int alternative );		// Idle: idle1, idle3, idle4; Wave: wave; Scared: fear1, fear2, panic; Blinded: eye_wipe, fear2; Walk: walk; Run: run, run1; WalkScared: walk_scared, walk;
							// CrouchIdle: crouch_idle, crouch_idle2; Cower: cowering_in_corner, crouch_idle; Flinch: flinch, flinch1; nullptr past the end
const char *SeqRoleName( Seq s );			// "idle", "wave", ... for the log lines; "" out of range
}
