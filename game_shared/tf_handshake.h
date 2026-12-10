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

namespace tf_handshake
{
constexpr const char *kFormatKey = "sv_tf_handshake", *kVersionKey = "sv_tf_version", *kMinKey = "sv_tf_client_min", *kBelowKey = "sv_tf_client_below",
	*kGameplayKey = "sv_tf_gameplay", *kIdKey = "sv_tf_id", *kUserinfoKey = "_tfver";
constexpr int kFormat = 1;	// raised when the fields change; a newer format is "no answer" to an older client
constexpr float kTryTimeout = 2.0f;	// seconds per try, the challenge round trip included
constexpr int kTries = 2;	// one try and one retry
constexpr int kMaxInFlight = 16;	// handshakes asked at the same time by one client
constexpr int kReasonMax = 128;	// the engine's refusal reason buffer

enum class Gameplay : unsigned char { Deathmatch = 0, BombDefuse, TeamDeathmatch, FreeForAll };
const char *GameplayName( Gameplay g );	// "Deathmatch", "Bomb defuse", "Team Deathmatch", "Free for all"; "" out of range
bool GameplayFromName( const char *name, Gameplay &out );	// exact names only (case matters)
Gameplay GameplayFor( tf_game_mode::Mode m );	// Classic -> Deathmatch, BombDefuse -> Bomb defuse, ...

struct Answer
{
	tf_version::Version version;
	tf_version::Range accepts;	// [client_min, client_below)
	Gameplay gameplay;
	char id[17];	// 16 hex digits, one per server process
};

// The rules string of a Tactical Force server: sv_tf_handshake = kFormat and the five other keys, each valid (the three versions parse and
// min <= version < below, the game play is one of the four names, the id is 16 hex digits). Anything else (nullptr, empty, another game's rules,
// a missing or bad field, another format) is false: "no answer". Unknown extra keys are ignored.
bool ParseAnswer( const char *infoString, Answer &out );
int FormatId( unsigned long long value, char *out, int size );	// 16 lower-case hex digits; returns 16, 0 when it does not fit (size < 17)

// the server's connect check: the userinfo _tfver of the client against the server's accepted range
tf_version::Verdict CheckClient( const char *userinfoVersion, const tf_version::Range &r );
// the text of the refusal (under kReasonMax characters); "" for Accepted; returns the length
int RefuseReason( tf_version::Verdict v, const char *clientVersion, const tf_version::Range &r, char *out, int size );
}
