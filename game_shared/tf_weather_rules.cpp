/*
tf_weather_rules.cpp - Tactical Force P15ck.2: the pure rules of the dynamic sky and weather (see tf_weather_rules.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_weather_rules.h"

namespace tf_weather_rules
{
namespace
{
// D2.2: the chance tables, whole percent, goal.md Q1. Only the human changes them.
const Chances kOpen = { { 40, 20, 20, 20 }, { 70, 18, 12 }, { 80, 15, 5 }, 30 };
const Chances kDark = { { 0, 0, 50, 50 }, { 55, 45, 0 }, { 60, 30, 10 }, 35 };

unsigned Mix( unsigned x )	// the murmur3 finaliser: a small seed gives a well spread number
{
	x ^= x >> 16;
	x *= 0x85ebca6bu;
	x ^= x >> 13;
	x *= 0xc2b2ae35u;
	x ^= x >> 16;
	return x;
}

// D2.3: xorshift32 behind a mixer; the same seed always gives the same draws
struct Rng
{
	unsigned s;
	explicit Rng( unsigned short seed ) : s( Mix( (unsigned)seed * 2654435761u + 0x9E3779B9u )) { if( !s ) s = 1; }
	unsigned Next( void )
	{
		s ^= s << 13;
		s ^= s >> 17;
		s ^= s << 5;
		return Mix( s );
	}
};

// One value of a row: `roll` picks among the allowed entries in proportion to their weights (a masked entry is as if its weight were 0).
int Draw( unsigned roll, const int *weight, const bool *allowed, int n )
{
	int sum = 0;
	for( int i = 0; i < n; i++ )
		if( allowed[i] )
			sum += weight[i];
	if( sum <= 0 )
		return 0;
	int pick = (int)( roll % (unsigned)sum );
	for( int i = 0; i < n; i++ )
	{
		if( !allowed[i] )
			continue;
		if( pick < weight[i] )
			return i;
		pick -= weight[i];
	}
	return 0;
}

Fog DrawFog( unsigned roll, const Chances &c, const Bans &bans )
{
	const bool allowed[3] = { true, !bans.fog, !bans.fog };
	return (Fog)Draw( roll, c.fog, allowed, 3 );
}
}

const Chances &ChancesFor( Family f ) { return f == Family::Dark ? kDark : kOpen; }

bool Active( const Plan &p ) { return p.family == Family::Open || p.family == Family::Dark; }

Plan Pick( const PickInput &in )
{
	using tf_weather_choice::HostKind;
	using tf_weather_choice::HostTime;

	Plan p;
	p.seed = in.seed;
	p.family = in.family;
	if( in.family == Family::Off || in.family == Family::Sp || in.kind == HostKind::Off )
	{
		p.family = in.family == Family::Sp ? Family::Sp : Family::Off;
		p.why = p.family == Family::Sp ? Why::Sp : Why::Off;
		return p;
	}

	const bool dark = in.family == Family::Dark;
	const Chances &c = ChancesFor( in.family );
	Rng rng( in.seed );
	const unsigned rollTime = rng.Next(), rollPrecip = rng.Next(), rollFog = rng.Next(), rollStorm = rng.Next();
	p.windX = (signed char)( (int)( rng.Next() % 201u ) - 100 );
	p.windY = (signed char)( (int)( rng.Next() % 201u ) - 100 );

	// time of day: a value the family never uses (Original, Dawn in Dark) is refused and drawn
	const bool timeAllowed[4] = { !dark, !dark, true, true };
	int t = -1;
	if( in.time != HostTime::Random && in.time < HostTime::Count )
	{
		t = (int)in.time - 1;
		if( !timeAllowed[t] )
		{
			p.corrections |= kRefusedFamily;
			t = -1;
		}
	}
	if( t < 0 )
		t = Draw( rollTime, c.time, timeAllowed, 4 );
	p.time = (TimeOfDay)t;

	// weather kind: the forced value when allowed, else (and for Random) the drawn one with the banned precipitations masked out
	bool drawn = false;
	switch( in.kind )
	{
	case HostKind::Clear:
		break;
	case HostKind::Rain:
		if( in.bans.rain ) { p.corrections |= kBanned; drawn = true; }
		else { p.precip = Precip::Rain; p.fog = DrawFog( rollFog, c, in.bans ); }
		break;
	case HostKind::Snow:
		if( dark ) { p.corrections |= kRefusedFamily; drawn = true; }
		else if( in.bans.snow ) { p.corrections |= kBanned; drawn = true; }
		else { p.precip = Precip::Snow; p.fog = DrawFog( rollFog, c, in.bans ); }
		break;
	case HostKind::Fog:
		if( in.bans.fog ) { p.corrections |= kBanned; drawn = true; }
		else
		{
			// D2.4: fog present, drawn from Light / Dense as their chances say; Night never gets Dense
			const bool allowed[3] = { false, true, p.time != TimeOfDay::Night };
			p.fog = (Fog)Draw( rollFog, c.fog, allowed, 3 );
		}
		break;
	case HostKind::Storm:
		if( in.bans.rain || in.bans.storm ) { p.corrections |= kBanned; drawn = true; }
		else { p.precip = Precip::Rain; p.storm = true; p.fog = DrawFog( rollFog, c, in.bans ); }
		break;
	default:
		drawn = true;
		break;
	}
	if( drawn )
	{
		const bool precipAllowed[3] = { true, !in.bans.rain, !in.bans.snow };
		p.precip = (Precip)Draw( rollPrecip, c.precip, precipAllowed, 3 );
		p.fog = DrawFog( rollFog, c, in.bans );
		p.storm = p.precip == Precip::Rain && !in.bans.storm && !in.bans.rain && (int)( rollStorm % 100u ) < c.storm;
	}

	// D2.4: the fairness limits, always
	if( in.applyFairness )
	{
		if( p.storm && p.precip != Precip::Rain )
		{
			p.precip = Precip::Rain;
			p.corrections |= kStormNeedsRain;
		}
		if( p.time == TimeOfDay::Night && p.fog == Fog::Dense )
		{
			p.fog = Fog::Light;
			p.corrections |= kNightDenseToLight;
		}
		if( p.precip == Precip::Snow && p.time == TimeOfDay::Original )
		{
			p.time = TimeOfDay::Dawn;
			p.corrections |= kSnowOriginalToDawn;
		}
	}

	const bool voted = ( in.time != HostTime::Random && in.timeVoted ) || ( in.kind != HostKind::Random && in.kindVoted );
	const bool forced = in.time != HostTime::Random || in.kind != HostKind::Random;
	p.why = voted ? Why::Voted : forced ? Why::Forced : Why::Random;
	return p;
}

void Encode( const Plan &p, unsigned char flags, unsigned char out[kWireBytes] )
{
	unsigned char f = (unsigned char)( flags & kFlagSkyDarkened );
	if( p.storm )
		f |= kFlagStorm;
	if( Active( p ))
		f |= kFlagActive;
	out[0] = kWireVersion;
	out[1] = (unsigned char)p.time;
	out[2] = (unsigned char)p.precip;
	out[3] = (unsigned char)p.fog;
	out[4] = f;
	out[5] = (unsigned char)( p.seed & 0xFF );
	out[6] = (unsigned char)( p.seed >> 8 );
	out[7] = (unsigned char)p.windX;
	out[8] = (unsigned char)p.windY;
	out[9] = (unsigned char)p.family;
}

bool Decode( const unsigned char *in, int len, Plan &out, unsigned char &flags )
{
	if( !in || len != kWireBytes || in[0] != kWireVersion )
		return false;
	if( in[1] > (unsigned char)TimeOfDay::Night || in[2] > (unsigned char)Precip::Snow || in[3] > (unsigned char)Fog::Dense || in[9] > (unsigned char)Family::Dark )
		return false;
	if( in[4] & ~( kFlagStorm | kFlagSkyDarkened | kFlagActive ))
		return false;
	Plan p;
	p.time = (TimeOfDay)in[1];
	p.precip = (Precip)in[2];
	p.fog = (Fog)in[3];
	p.storm = ( in[4] & kFlagStorm ) != 0;
	p.seed = (unsigned short)( in[5] | ( in[6] << 8 ));
	p.windX = (signed char)in[7];
	p.windY = (signed char)in[8];
	p.family = (Family)in[9];
	p.why = Why::Random;
	if( p.family == Family::Off ) p.why = Why::Off;
	if( p.family == Family::Sp ) p.why = Why::Sp;
	out = p;
	flags = in[4];
	return true;
}

const char *TimeName( TimeOfDay t )
{
	switch( t )
	{
	case TimeOfDay::Original: return "original";
	case TimeOfDay::Dawn: return "dawn";
	case TimeOfDay::Dusk: return "dusk";
	case TimeOfDay::Night: return "night";
	}
	return "";
}

const char *PrecipName( Precip p )
{
	switch( p )
	{
	case Precip::None: return "none";
	case Precip::Rain: return "rain";
	case Precip::Snow: return "snow";
	}
	return "";
}

const char *FogName( Fog f )
{
	switch( f )
	{
	case Fog::None: return "none";
	case Fog::Light: return "light";
	case Fog::Dense: return "dense";
	}
	return "";
}

const char *FamilyName( Family f )
{
	switch( f )
	{
	case Family::Off: return "off";
	case Family::Sp: return "sp";
	case Family::Open: return "open";
	case Family::Dark: return "dark";
	}
	return "";
}

const char *WhyName( Why w )
{
	switch( w )
	{
	case Why::Random: return "random";
	case Why::Forced: return "forced";
	case Why::Voted: return "voted";
	case Why::Off: return "off";
	case Why::Sp: return "sp";
	}
	return "";
}

std::string CorrectionsText( unsigned c )
{
	static const struct { unsigned bit; const char *name; } kNames[] = {
		{ kRefusedFamily, "refused-family" }, { kBanned, "banned" }, { kNightDenseToLight, "night-dense-to-light" },
		{ kSnowOriginalToDawn, "snow-original-to-dawn" }, { kStormNeedsRain, "storm-needs-rain" } };
	std::string s;
	for( const auto &n : kNames )
		if( c & n.bit )
		{
			if( !s.empty() )
				s += ",";
			s += n.name;
		}
	return s;
}
}
