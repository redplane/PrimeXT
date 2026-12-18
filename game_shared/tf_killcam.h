/*
tf_killcam.h - Tactical Force P15ca.14: the killcam rules, the replay window, the wire format and the playback sampling (pure, no engine calls)
Compiled into both DLLs so the client self-test (tf_killcam_selftest) can check every branch.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include <vector>

namespace tf_killcam
{
constexpr float kRecordHz = 30.0f, kHistorySeconds = 6.0f, kBefore = 4.5f, kAfter = 0.5f, kMinWindow = 1.0f;
constexpr float kDeathHold = 1.5f, kVisHz = 10.0f, kLinger = 0.25f, kViewConeDeg = 120.0f;
constexpr int kMaxTracesPerFrame = 300, kChunkBytes = 1000, kMaxChunksPerFrame = 2, kMaxShotsPerSlot = 64;
constexpr float kFinalDelay = 1.0f, kFinalTail = 1.0f, kFinalKillMatch = 1.0f;

struct Sample
{
	float time;
	float origin[3];
	float pitch, yaw;
	float viewHeight;
	short sequence, gaitSequence;
	float frame, framerate;
	short weaponModel, viewModel;
	unsigned char weaponAnim;
	float weaponAnimStart;
	bool alive, ducking;
	unsigned char team;
};
struct Shot { float time; unsigned char weaponId; };
struct Interval { float from, to; };

enum class SkipWhy : unsigned char { None = 0, Off, SinglePlayer, BotVictim, Suicide, World, Npc, Bomb, ShortHistory };
struct KillFacts { bool enabled, multiplayer, victimIsBot, killerIsPlayer, killerIsVictim, killerIsNpc, inflictorIsBomb; float killerHistory; };
SkipWhy Eligible( const KillFacts &f );		// None = start a killcam
const char *SkipName( SkipWhy w );

enum class FinalKind : unsigned char { None = 0, Round, Match };
// roundEndWhy = tf_round_rules::Why as int (0 for a TDM / FFA match end); lastKillAge = round end time - last player kill time
struct FinalFacts
{
	bool enabled, multiplayer, anyHuman;
	int roundEndWhy;
	bool matchWinningKill;
	bool killerIsPlayer, killerIsVictim, killerIsNpc, inflictorIsBomb;
	bool victimWasLastOrVip;
	float lastKillAge;
	float killerHistory;
};
FinalKind FinalEligible( const FinalFacts &f );
float FinalEnd( float killTime, float windowLength );		// killTime + kFinalDelay + windowLength
float FinalHoldUntil( float finalEnd );				// finalEnd + kFinalTail
float RestartAt( float todaysRestart, float holdUntil );	// max; holdUntil 0 = today's

struct Window { float from, to, killTime; };
Window MakeWindow( float killTime, float killerSpawnTime );

std::vector<Interval> MergeIntervals( const std::vector<float> &visibleTimes, float linger, float from, float to );
bool InIntervals( const std::vector<Interval> &iv, float t );
bool InViewCone( float viewerYawDeg, const float eye[3], const float target[3], float coneDeg );

enum class Phase : unsigned char { None = 0, Hold, Streaming, Playing, Done };
// now: server time; killTime: the kill; streamDone: every chunk sent; clientReady: the victim confirmed End; playStart: the time Playing began (0 = not yet); length: window length
Phase PhaseAt( float now, float killTime, bool streamDone, bool clientReady, float playStart, float length );
float PlayStartAt( float now, float killTime, bool streamDone, bool clientReady );	// the time playback may begin (0 = not yet)

enum class MsgType : unsigned char { Begin = 1, Track = 2, Shots = 3, Play = 4, Stop = 5, End = 6 };
struct Header { unsigned char killer, victim, weaponId, killerTeam, flags; float windowLength, killOffset; unsigned short tracks, shots; };	// flags: 1 final, 2 match
int EncodeHeader( const Header &h, unsigned char *out, int cap );
bool DecodeHeader( const unsigned char *in, int len, Header &h );
// returns bytes written (0 when nothing fits); `written` = how many samples (shots) fitted
int EncodeTrackChunk( int slot, const Sample *samples, int count, float windowStart, unsigned char *out, int cap, int &written );
bool DecodeTrackChunk( const unsigned char *in, int len, float windowStart, int &slot, std::vector<Sample> &appendTo );
int EncodeShots( int slot, const Shot *shots, int count, float windowStart, unsigned char *out, int cap, int &written );
bool DecodeShots( const unsigned char *in, int len, float windowStart, int &slot, std::vector<Shot> &appendTo );

bool SampleAt( const std::vector<Sample> &track, float t, Sample &out );
}
