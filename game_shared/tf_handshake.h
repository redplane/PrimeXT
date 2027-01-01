/*
tf_handshake.h - Tactical Force P15ax.5: the pure rules of the Tactical Force handshake
Compiled into the client, the server and the menu DLL. No engine calls.

The carrier is the engine's own server-rules query (A2S_RULES): the server DLL publishes the answer as FCVAR_SERVER cvars (the keys below), the menu asks with the
net API (NETAPI_REQUEST_RULES) and ParseAnswer reads the "\key\value..." string the engine hands over. The client publishes its version as the userinfo key _tfver, the
server's ClientConnect checks it (CheckClient / RefuseReason).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "tf_version.h"
#include "tf_game_mode.h"
#include "tf_zombie_type.h"
#include "tf_deathmatch_type.h"
#include "tf_gungame_order.h"

namespace tf_handshake
{
constexpr const char *kFormatKey = "sv_tf_handshake", *kVersionKey = "sv_tf_version", *kMinKey = "sv_tf_client_min", *kBelowKey = "sv_tf_client_below",
	*kGameplayKey = "sv_tf_gameplay", *kGhostKey = "sv_tf_ghost", *kZombieKey = "sv_tf_zombie", *kZombieTypeKey = "sv_tf_zombie_type", *kDeathmatchTypeKey = "sv_tf_deathmatch_type", *kGunGameOrderKey = "sv_tf_gungame_order", *kIdKey = "sv_tf_id", *kUserinfoKey = "_tfver";
constexpr int kFormat = 1;	// raised when the fields change; a newer format is "no answer" to an older client
constexpr float kTryTimeout = 2.0f;	// seconds per try, the challenge round trip included
constexpr int kTries = 2;	// one try and one retry
constexpr int kMaxInFlight = 16;	// handshakes asked at the same time by one client
constexpr int kReasonMax = 128;	// the engine's refusal reason buffer

// P15ax.6 pacing. A server answers a handshake through the challenge bucket of its asking address (SV_RATELIMIT_CHALLENGE: 1 token per second, burst 5, fixed) and an
// info / rules query through the query bucket (sv_query_rate_limit: 1 per second, burst 5), so the same address must not be asked again and again: one handshake per address at a time (requests for it share the result), at least kMinGapSameAddress seconds
// between two tries to it, at most one new address started every kStartGap seconds (8 per second), and a server that was found alive (it answered info) gets
// kTriesKnownAlive tries (a busy timeout is not an answer); every other address keeps kTries.
constexpr double kMinGapSameAddress = 1.2, kStartGap = 0.125, kBackoffKnownAlive = 2.0;
constexpr int kTriesKnownAlive = 3;
int TriesAllowed( bool knownAlive );	// kTriesKnownAlive or kTries
double RetryDelay( int triesDone, bool knownAlive );	// seconds to wait after a timed-out try: 0 before the second try (the 2 s timeout already covers the gap), kBackoffKnownAlive before the third
bool InfoValue( const char *info, const char *key, char *out, int size );	// the value of key in "\k\k...": copied into out; false when the key is missing or the value does not fit

enum class Gameplay : unsigned char { Deathmatch = 0, BombDefuse, TeamDeathmatch, FreeForAll, TeamRounds };	// P15az.7: TeamRounds
const char *GameplayName( Gameplay g );	// "Deathmatch", "Bomb defuse", "Team Deathmatch", "Free for all", "Team rounds"; "" out of range
bool GameplayFromName( const char *name, Gameplay &out );	// exact names only (case matters)
Gameplay GameplayFor( tf_game_mode::Mode m );	// Classic -> Deathmatch, BombDefuse -> Bomb defuse, ...

struct Answer
{
	tf_version::Version version;
	tf_version::Range accepts;	// [client_min, client_below)
	Gameplay gameplay;
	char id[17];	// 16 hex digits, one per server process
	bool ghost = false;	// P15cf.2: the optional key sv_tf_ghost is "1" (a Ghost match); missing or anything else: false
	int zombieType = -1;	// P15cr.5: the optional key sv_tf_zombie_type (classic, survivor, mix) as a tf_zombie_type::ZombieType value; -1 = no valid key (an older server, or not a Zombie match)
	int deathmatchType = -1;	// P15cz.3: the optional key sv_tf_deathmatch_type (default, gungame) as a tf_deathmatch_type::DeathmatchType value; -1 = no valid key (an older server, a map that is not Team Deathmatch / Free For All, or "random": the server publishes the resolved kind)
	int gungameOrder = -1;	// P15dc.2 (D2.11): the optional key sv_tf_gungame_order (sequential, random) as a tf_gungame_order::Order value; -1 = no valid key (an older server, or a match that is not Gun game); read only with a valid sv_tf_deathmatch_type of gungame
	bool zombie = false;	// P15ci.1: the optional key sv_tf_zombie is "1" (a Zombie match; sv_tf_gameplay then says "Team rounds", so an older menu still lists the server); missing or anything else: false
};

// The rules string of a Tactical Force server: sv_tf_handshake = kFormat and the five other keys, each valid (the three versions parse and
// min <= version < below, the game play is one of the four names, the id is 16 hex digits). Anything else (nullptr, empty, another game's rules,
// a missing or bad field, another format) is false: "no answer". Unknown extra keys are ignored.
bool ParseAnswer( const char *infoString, Answer &out );
const char *DisplayName( const Answer &a );	// P15cf.2: "Ghost" in a Ghost match, "Zombie" in a Zombie match, else GameplayName( a.gameplay ) (the server list column, sort and filter)
// P15cr.5: the server list's label: "Zombie (Survivor)" in a Zombie match whose key sv_tf_zombie_type is valid, else DisplayName( a ) (an older server shows "Zombie"). The Mode filter keeps DisplayName
// ("Zombie" matches every type); the Mode column and its sort use this label. Returns a pointer into a static table (valid for the program's life)
// P15cz.3 (D3.12): "Team Deathmatch (Gun game)" / "Free for all (Gun game)" for a Gun game answer of those two game plays (a valid key sv_tf_deathmatch_type = gungame); a Default match, a missing or bad key and every other game play keep DisplayName; P15dc.2 (D2.11): with a valid key sv_tf_gungame_order the label names the order, "Team Deathmatch (Gun game, Sequential)" / "Free for all (Gun game, Random)"
const char *DisplayLabel( const Answer &a );
int FormatId( unsigned long long value, char *out, int size );	// 16 lower-case hex digits; returns 16, 0 when it does not fit (size < 17)

// the server's connect check: the userinfo _tfver of the client against the server's accepted range
tf_version::Verdict CheckClient( const char *userinfoVersion, const tf_version::Range &r );
// the text of the refusal (under kReasonMax characters); "" for Accepted; returns the length
int RefuseReason( tf_version::Verdict v, const char *clientVersion, const tf_version::Range &r, char *out, int size );
}
