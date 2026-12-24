/*
tf_weather_rules.h - Tactical Force P15ck.2: the pure rules of the dynamic sky and weather (one plan per multiplayer map)
Compiled into the server and the client DLL. No engine calls, so the self-tests (tf_test_weather, tf_weather_selftest) check every branch.

A plan is a time of day, a precipitation, a fog, a thunderstorm flag and a wind; it is picked once per map load from a seed with the chance table of the game play's
family (Open: Default, Team Deathmatch, Free For All, classic; Dark: Ghost, Zombie), then the host's forced or the vote's values, the family filter, the per-map bans and the
fairness limits are applied. See TACTICAL_FORCE.md "Dynamic sky and weather (P15ck)". The chance tables are pinned by TestWeatherChances and change only when the human says so.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_weather_choice.h"
#include <string>

namespace tf_weather_rules
{
enum class TimeOfDay : unsigned char { Original = 0, Dawn, Dusk, Night };
enum class Precip : unsigned char { None = 0, Rain, Snow };
enum class Fog : unsigned char { None = 0, Light, Dense };
enum class Family : unsigned char { Off = 0, Sp, Open, Dark };
enum class Why : unsigned char { Random = 0, Forced, Voted, Off, Sp };
enum Correction : unsigned
{
	kRefusedFamily = 1,		// a forced or voted value the game play never uses (Snow, Original, Dawn in Dark)
	kBanned = 2,			// a forced or voted kind the per-map data file bans
	kNightDenseToLight = 4,	// fairness: Night + Dense fog
	kSnowOriginalToDawn = 8,	// fairness: Snow + Original
	kStormNeedsRain = 16	// fairness: a thunderstorm always has rain
};

using Bans = tf_weather_choice::Bans;

struct Plan
{
	TimeOfDay time = TimeOfDay::Original;
	Precip precip = Precip::None;
	Fog fog = Fog::None;
	bool storm = false;
	unsigned short seed = 0;
	signed char windX = 0, windY = 0;	// -100..100 each (the P15ck.5 rain and snow lean)
	Family family = Family::Off;
	Why why = Why::Off;
	unsigned corrections = 0;
};

struct PickInput
{
	Family family = Family::Open;
	unsigned short seed = 1;
	tf_weather_choice::HostTime time = tf_weather_choice::HostTime::Random;	// the host's (or the vote's) Time of day
	tf_weather_choice::HostKind kind = tf_weather_choice::HostKind::Random;	// the host's (or the vote's) Weather
	bool timeVoted = false, kindVoted = false;	// the value came from the end-of-match vote (why = Voted)
	Bans bans;				// the per-map data file result
	bool applyFairness = true;	// false only for the self-test that checks the raw chance table
};

// The chance table of a family, whole percent (what TestWeatherChances pins).
struct Chances
{
	int time[4];	// Original, Dawn, Dusk, Night
	int precip[3];	// None, Rain, Snow
	int fog[3];		// None, Light, Dense
	int storm;		// percent of the rainy plans
};
const Chances &ChancesFor( Family f );	// Open and Dark; Off and Sp give the Open row (never used)

Plan Pick( const PickInput &in );	// Family Off / Sp (or kind Off): an inactive plan (Original, None, None, no storm)
bool Active( const Plan &p );		// family Open or Dark

constexpr int kWireBytes = 10;
constexpr unsigned char kWireVersion = 1;
enum Flag : unsigned char { kFlagStorm = 1, kFlagSkyDarkened = 2, kFlagActive = 4 };
// byte version, time, precip, fog, flags, seed low, seed high, windX, windY, family (the design's reserved byte carries the family so a client knows Open from Dark)
void Encode( const Plan &p, unsigned char flags, unsigned char out[kWireBytes] );	// flags: kFlagSkyDarkened only; storm and active come from the plan
bool Decode( const unsigned char *in, int len, Plan &out, unsigned char &flags );	// false: wrong length, version 0 or another version, out-of-range value

const char *TimeName( TimeOfDay t );	// "original", "dawn", "dusk", "night"
const char *PrecipName( Precip p );	// "none", "rain", "snow"
const char *FogName( Fog f );		// "none", "light", "dense"
const char *FamilyName( Family f );	// "off", "sp", "open", "dark"
const char *WhyName( Why w );		// "random", "forced", "voted", "off", "sp"
std::string CorrectionsText( unsigned c );	// "refused-family,banned,night-dense-to-light,snow-original-to-dawn,storm-needs-rain" (the set ones, comma separated; "" for none)
}
