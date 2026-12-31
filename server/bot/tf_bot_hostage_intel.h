/*
tf_bot_hostage_intel.h - Tactical Force P15cv.5 (H127): what each Rebel bot of a hostage round knows about the hostages
Every living Rebel bot starts the round knowing the hostages' start positions (the map knowledge a Rebel has) and learns more only by its own senses: it SEES a living hostage within 50 m
through the bot sight rule (view cone, fog limit, clear trace from the shared budget: tf_bot_perception::SeeCheck), or HEARS its voice, pain or death sound within 20 m (straight line, as it hears gunfire).
A known place is "gone" once the bot stood within 3 m of it for 2 s and saw no hostage there. Nothing here reads a hostage's position that the bot has not seen or heard after the start; the
knowledge is per bot (a teammate's sight through a wall never reaches another bot). Bots are multiplayer only.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"
#include "bot/tf_bot_hostage.h"
#include "tf_hostage_server.h"

class CBasePlayer;

namespace tf_bot_hostage_intel
{
constexpr int kMax = tf_hostage_server::kMaxRecords;
enum Source : unsigned char { kStart = 0, kSeen = 1, kHeard = 2 };
struct Entry
{
	int ent;			// the hostage entity
	float pos[3];			// where the bot last knew it (the floor point under it)
	float at;			// when (game time)
	unsigned char source;		// kStart, kSeen, kHeard
	bool gone;			// searched there and not found
	bool valid;
	float nearSince;		// the bot has stood within kGoneReachU since (-1: not near)
};
void BeginRound( int round, const tf_bot::HostageView *views, int n );	// once per round (the first live tick): the start positions every bot starts from; idempotent for a round
void Update( CBasePlayer *bot, float now );				// the 10 Hz step of a living Rebel bot: the sight pass (4 Hz inside), the gone rule
void NoteSound( int hostageEnt, const Vector &feet );			// a hostage's voice, pain or death sound: every living Rebel bot within kHostageHearU learns the place
int Count( int slot );
const Entry *At( int slot, int i );
const Entry *Find( int slot, int ent );
bool SeenNow( int slot, int ent, float now, float within = 0.6f );	// seen through the bot's own sight in the last `within` s
int KnownGroups( int slot, float ( *centres )[3], int *count, int maxGroups );	// the not-gone entries grouped (tf_bot::KnownGroups)
void MarkGone( int slot, int ent );
}
