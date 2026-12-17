/*
tf_kill_mark.h - Tactical Force P15ca.6: the kill mark image effect (pure rules, no engine calls)
Behaviour reference: the human's TFM_EffectKiller.sma (Counter Strike RED). The server decides per kill (and per bomb plant / defuse) which mark the acting human
sees (TFKillMark, one byte = Mark); the client draws the image. Compiled into the server and the client so the client self-test can check every branch.
Plugin rules kept: a kill 8 s or more after the killer's previous kill restarts his streak; the Nth kill of a streak shows "N KILL" (the 9th starts again at 1: the
plugin indexed one past its table there and showed nothing, fixed); precedence FIRST KILL, LAST KILL, REVENGE, HEADSHOT, KNIFE KILL / GRENADE KILL (only as the first
of a streak), then the streak image. Not copied: the plugin raised the level before it dropped a team kill, and its revenge never fired (it stored the killer's own index).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_kill_mark
{
enum class Mark : unsigned char { None = 0, Kill1, Kill2, Kill3, Kill4, Kill5, Kill6, Kill7, Kill8, Headshot, Knife, Grenade, FirstKill, LastKill, Revenge, BombPlanted, BombDefused, Count };	// the wire value of TFKillMark

constexpr int   kStreakLevels = 8;
constexpr float kStreakWindow = 8.0f;			// [sma] KILL_MARK_EXPIRE_TIME
constexpr float kHoldSeconds = 2.5f, kFadeSeconds = 2.5f;	// [sma] MMCL_DrawTGA( ..., 2.5, 2.5 ): opaque 2.5 s, then a linear fade over 2.5 s
constexpr int   kCanvasW = 512, kCanvasH = 256, kRefScreenH = 1080;	// the TGAs are 512 x 256; the canvas is scaled by screenH / 1080
constexpr float kAnchorX = 180.0f;			// the canvas column that sits on the horizontal centre of the screen (the art is in the left part of the canvas)
constexpr float kCentreY = 0.70f;			// the canvas centre, a fraction of the screen height (below the crosshair, above the HUD bars, clear of the mission image at 0.38)

struct PlayerState
{
	int level = -1;					// -1 = no streak; 0 = the first kill of a streak was shown ... 7 = the eighth
	float lastKillTime = -1000.0f;
	int lastKilledBy = 0;				// the player index who killed him last (0 = nobody, the world, an NPC, himself)
};

struct KillFacts
{
	float now;
	bool suicide;					// the killer is the victim
	bool teamKill;					// the victim is on the killer's team (players only)
	bool headshot;
	bool knife;
	bool grenade;
	bool firstKill;					// the first counted kill of the round / match
	bool lastKill;					// this kill wins the match (team deathmatch kill limit, free-for-all frag limit)
	int victimIndex;				// the victim's player index, 0 for an NPC
};

void  OnSpawn( PlayerState &s );			// level -1 (lastKilledBy kept: revenge survives a respawn)
void  OnKilledBy( PlayerState &victim, int killerIndex );	// the victim's streak ends (level -1), lastKilledBy = killer (0 = world / NPC / himself)
Mark  OnKill( PlayerState &killer, const KillFacts &k );	// updates the streak (not for a suicide or a team kill) and returns the winning mark (None for those two)
const char *ImagePath( Mark m );			// "gfx/icons/killmarks/kill_1.tga" ...; "" for None and out of range
const char *Name( Mark m );				// "kill_1" ... "defused_c4"; "none" for None and out of range
Mark  FromName( const char *name );			// the inverse of Name (case-insensitive); None when unknown
bool  IsValid( int wire );				// 1 .. Count - 1
float Alpha( float secondsSinceShown );		// 1 in [0, 2.5], linear to 0 at 5.0, 0 after; negative and NaN -> 0

struct Rect { int x, y, w, h; };
Rect  Place( int screenW, int screenH );		// the canvas, 2:1, scaled by screenH / 1080, the anchor column on the screen centre, integer pixels
}
