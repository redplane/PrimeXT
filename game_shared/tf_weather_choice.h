/*
tf_weather_choice.h - Tactical Force P15ck.2: the host's weather choices (Weather and Time of day), their setting words and labels
Compiled into the server, the client and the menu DLL (Create Server P15ck.8 and the vote stage P15ck.9 use it), so it needs no engine call, no rapidjson and no rules.
Also holds Bans, the per-map data file result (game_shared/tf_weather_maps.h), so the menu never links the rules.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_weather_choice
{
enum class HostKind : unsigned char { Random = 0, Off, Clear, Rain, Snow, Fog, Storm, Count };
enum class HostTime : unsigned char { Random = 0, Original, Dawn, Dusk, Night, Count };

const char *SettingWord( HostKind k );	// "random", "off", "clear", "rain", "snow", "fog", "storm"; "" out of range
const char *SettingWord( HostTime t );	// "random", "original", "dawn", "dusk", "night"; "" out of range
const char *Label( HostKind k );	// "Random", "Off", "Clear", "Rain", "Snow", "Fog", "Thunderstorm"
const char *Label( HostTime t );	// "Random", "Original", "Dawn", "Dusk", "Night"
// The setting word with spaces around and letter case ignored. "" and nullptr are Random (true). An unknown word: false, out = Random.
bool FromSetting( const char *word, HostKind &out );
bool FromSetting( const char *word, HostTime &out );
// Dark family (Ghost, Zombie): Snow, Original and Dawn are never used there (false); everything else true
bool OfferedInDark( HostKind k );
bool OfferedInDark( HostTime t );
// The one-shot vote result (P15ck.9 writes it, P15ck.2 reads it): "<time word> <kind word>", for example "night rain". A missing or junk word is Random for that row.
void ParseVote( const char *text, HostTime &t, HostKind &k );
void FormatVote( HostTime t, HostKind k, char *out, int size );	// the same text; "random random" for the two Random rows

// What the per-map data file says about a map (rain banned implies storm banned). urban marks the maps that may use the city night sky (P15ck.3).
struct Bans { bool rain = false; bool snow = false; bool fog = false; bool storm = false; bool urban = false; };
}
