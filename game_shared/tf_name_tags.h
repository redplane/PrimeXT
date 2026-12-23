/*
tf_name_tags.h - Tactical Force P15ca.20: the pure rules of the overhead teammate names (name, health and armour bars above a player's head)
Compiled into both the client and the server DLL. No engine calls, so the client self-test (tf_nametags_selftest) checks every branch.
The server decides WHO gets a tag (SubjectOf) and sends the list with health and armour percent (the TFTags message, Encode / Decode);
the client decides whether a tag is DRAWN (Classify: on screen, in front of the camera, within 52 m, not behind the world) and where (Place).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_game_mode.h"

namespace tf_name_tags
{
constexpr float kMaxRangeU = 2048.0f;	// 52 m, inclusive: a head at exactly 2048.0 u is still shown
constexpr float kTagHeightStand = 44.0f, kTagHeightDuck = 26.0f;	// the label anchor above the origin
constexpr float kHeadStand = 30.0f, kHeadDuck = 12.0f;	// the visibility point above the origin (hull top 36 / 18 minus 6)
constexpr float kValueResendGap = 0.1f;	// seconds, a change of values only
constexpr int kMaxSubjects = 32;
constexpr int kBarWidthPx = 64, kHealthBarPx = 5, kArmourBarPx = 3, kMaxNamePx = 200;
constexpr int kGapAnchorPx = 4, kGapBarsPx = 2, kGapNamePx = 3;	// the bars have a 1 px dark outline inside the gaps

enum class Viewer : unsigned char { None = 0, Teammates, Everyone };
// !multiplayer or a mode without teams -> None; a viewer on team 1 / 2 -> Teammates; a viewer on no team in a team mode (a pure Spectator) -> Everyone
Viewer ViewerOf( tf_game_mode::Mode mode, bool multiplayer, int viewerTeam );
// false for None, oneself, a dead player, an observer, a subject on no team; Teammates: the same team; Everyone: any team 1 / 2
bool SubjectOf( Viewer v, int viewerIndex, int viewerTeam, int subjectIndex, int subjectTeam, bool subjectAlive, bool subjectObserver );
int HealthPercent( float health, float maxHealth );	// ceil, 1..100 (a living player never shows an empty bar); maxHealth <= 0 -> 100; NaN -> 1
int ArmourPercent( float armour, int cap );	// round, 0..100; cap <= 0 or NaN -> 0

struct Entry { unsigned char index, health, armour; };
struct List { int n; Entry e[kMaxSubjects]; };
enum class Change : unsigned char { None = 0, Values, Set };
Change Compare( const List &sent, const List &now );	// Set when the set of indexes differs (order-insensitive), else Values when a number differs, else None
bool SendDue( Change c, float now, float lastSent );	// Set: at once; Values: now - lastSent >= kValueResendGap; None: never
int Encode( const List &l, unsigned char *out, int outSize );	// the TFTags body: byte n, then n x ( index, health %, armour % ); returns the bytes written (0 when outSize < 1)
bool Decode( const unsigned char *in, int size, List &out );	// false and out.n = 0 on a short or bad message

// ---- P15cg.2 (D2.3, D2.4): the position of a hidden ghost, sent to Rebel human clients only (the TFTagPos message) so his tag can be drawn at his head ----
constexpr float kPosGap = 0.05f, kPosMarginU = 256.0f, kPosDelay = 0.1f, kPosStale = 0.5f;
constexpr int kMaxPos = 20, kPosBytes = 8;
struct Pos { unsigned char index; bool ducking; float x, y, z; };
struct PosList { int n; Pos p[kMaxPos]; };
int EncodePos( const PosList &l, unsigned char *out, int outSize );	// byte n, then n x ( byte index, byte flags (bit 0 ducking), int16 x, y, z ); returns the bytes written (0 when outSize < 1); n clamped to what fits
bool DecodePos( const unsigned char *in, int size, PosList &out );	// false and out.n = 0 on a short or bad message (n > kMaxPos, size != 1 + n x 8, index outside 1..kMaxSubjects)
// does this receiver get the position of this subject? viewerRebel: the receiver's team is Rebel; subjectGhost: a living ghost; inTagList: the subject is in the receiver's TFTags list;
// dist: from the receiver's view origin to the subject's origin (NaN false)
bool HiddenPosFor( bool matchOn, bool viewerRebel, bool viewerIsBot, bool subjectGhost, bool inTagList, bool isSelf, bool isWatched, float dist );
struct PosTrack { bool hasA = false, hasB = false; float tA = 0.0f, tB = 0.0f; Pos a = {}, b = {}; };
void PushPos( PosTrack &t, const Pos &p, float now );	// B becomes A, p becomes B
// the position at now - kPosDelay, linear between A and B (clamped to them, no extrapolation); false when there is no sample or B is older than kPosStale
bool PosAt( const PosTrack &t, float now, float out[3], bool &ducking );

enum class Skip : unsigned char { None = 0, Self, Watched, NotInPacket, NoDraw, ShadowOnly, Spectator, NoTeam, BehindCamera, OffScreen, TooFar, Blocked };
const char *SkipName( Skip s );
struct Candidate
{
	int index, localIndex, watchedIndex;
	bool inPacket, noDraw, shadowOnly, spectator, hasTeamColour, behindCamera, labelOnScreen;
	float distance;
	bool traceClear;
	bool cameraOnly = false;	// P15cg.2 (D2.4): the entity is the camera-only one of a hidden ghost: the player this spectator watches
};
Skip Classify( const Candidate &c );	// the first failing check, in the order of Skip; distance > kMaxRangeU -> TooFar
// true when the tags may be drawn this frame
bool HudAllows( bool hudDraw, bool hideAll, bool intermission, bool killcam, bool scope, float flashWhite, int mode, int maxClients );
float AnchorHeight( bool ducking );
float HeadHeight( bool ducking );

struct Layout { int nameX, nameY, barX, healthY, armourY, width, height; bool onScreen; };
// anchor = the projected label anchor; the box grows up from it: gap, armour bar, gap, health bar, gap, name. onScreen = the whole box is inside the screen
Layout Place( float anchorX, float anchorY, int nameW, int nameH, int screenW, int screenH );
int FilledPx( int percent, int barW );	// percent * barW / 100, rounded, clamped 0..barW

using MeasureFn = int ( * )( const char *utf8 );
// removes control bytes and the engine colour codes ^0..^9, then cuts a name wider than maxPx on a UTF-8 code point boundary and ends it with "..."
void CleanName( const char *in, char *out, int outSize, int maxPx, MeasureFn measure );
}
