/*
tf_version.h - Tactical Force P15ax.1: the build's version, the oldest client it accepts, and the compare rule
Compiled into the client, the server and the menu DLL. Pure functions, no engine calls.

THE ONE PLACE: kVersion and kMinClient below are the only version numbers of the mod; every text is formatted from them.
They are raised only when the human says so. Only kMinClient is set by hand for the accepted range: the upper bound is
always the next major version of the build and is never stored. See TACTICAL_FORCE.md "Version (P15ax.1)".

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_version
{
struct Version { int major, minor, patch; };

constexpr Version kVersion   = { 1, 0, 0 };	// this build; raised only when the human says so
constexpr Version kMinClient = { 1, 0, 0 };	// the oldest client this build accepts; set by the human when a release breaks older clients

constexpr int kMaxField = 65535;	// each number of a version text is 0..65535

constexpr Version UpperBound( Version v ) { return { v.major + 1, 0, 0 }; }	// exclusive: the next major version

// numeric per field (1.10.0 is newer than 1.9.0): < 0, 0, > 0
constexpr int Compare( Version a, Version b )
{
	return a.major != b.major ? ( a.major < b.major ? -1 : 1 )
		: a.minor != b.minor ? ( a.minor < b.minor ? -1 : 1 )
		: a.patch != b.patch ? ( a.patch < b.patch ? -1 : 1 ) : 0;
}

static_assert( Compare( kMinClient, kVersion ) <= 0, "a build always accepts itself: kMinClient must not be above kVersion" );

enum class Verdict : unsigned char { Accepted = 0, TooOld, TooNew, Malformed };

struct Range { Version min, below; };	// accepted: min <= client < below

Range BuildRange( void );	// { kMinClient, UpperBound( kVersion ) }

// exactly three decimal numbers 0..65535 separated by dots; no sign, space or suffix ("01.0.0" reads 1.0.0). false on nullptr, "" or anything else
bool Parse( const char *text, Version &out );

Verdict Check( const char *clientVersion, const Range &r );	// Malformed when the text does not parse
Verdict Check( Version client, const Range &r );

// "1.0.0"; returns the length, 0 when it (with its terminating zero) does not fit
int Format( Version v, char *out, int size );

// the log line: "TFVERSION <side> 1.0.0 accepts 1.0.0 to below 2.0.0 kind=<kind>"; returns the length, 0 when it does not fit
int InfoLine( const char *side, const char *kind, char *out, int size );

const char *Label( void );	// "Tactical Force 1.0.0" (static buffer, built once)
const char *VerdictName( Verdict v );	// "accepted", "too-old", "too-new", "malformed"; "" for a value out of range
}
