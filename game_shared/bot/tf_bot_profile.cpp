/*
tf_bot_profile.cpp - Tactical Force P15o: difficulty and personality rows (see tf_bot_profile.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_profile.h"
#include <string.h>
#include <math.h>

namespace tf_bot
{
namespace
{
const DifficultyRow kDifficulty[4] =
{
	{ 0.50f, 150.0f, 30.0f, 45.0f, 1.6f,  5.0f, 85.0f, 0.6f, 5.0f, 95.0f },	// 0 easy
	{ 0.35f, 240.0f, 45.0f, 53.0f, 1.1f, 15.0f, 80.0f, 0.8f, 4.0f, 96.0f },	// 1 normal
	{ 0.22f, 360.0f, 53.0f, 64.0f, 0.7f, 30.0f, 75.0f, 1.0f, 3.0f, 98.0f },	// 2 hard
	{ 0.12f, 540.0f, 64.0f, 68.0f, 0.4f, 45.0f, 72.0f, 1.0f, 3.0f, 99.0f },	// 3 expert
};
const PersonalityRow kPersonality[3] = { { 50.0f, 50.0f }, { 80.0f, 20.0f }, { 20.0f, 80.0f } };

bool EqualsNoCase( const char *a, const char *b )
{
	for( ; *a && *b; a++, b++ )
	{
		char x = *a, y = *b;
		if( x >= 'A' && x <= 'Z' ) x = (char)( x - 'A' + 'a' );
		if( y >= 'A' && y <= 'Z' ) y = (char)( y - 'A' + 'a' );
		if( x != y )
			return false;
	}
	return *a == *b;
}
}

const DifficultyRow &RowFor( Difficulty d )
{
	const int i = (int)d;
	return kDifficulty[i < 0 || i > 3 ? 1 : i];
}

const PersonalityRow &RowFor( Personality p )
{
	const int i = (int)p;
	return kPersonality[i < 0 || i > 2 ? 0 : i];
}

const char *Name( Difficulty d )
{
	static const char *const n[4] = { "easy", "normal", "hard", "expert" };
	const int i = (int)d;
	return n[i < 0 || i > 3 ? 1 : i];
}

const char *Name( Personality p )
{
	static const char *const n[3] = { "normal", "rusher", "careful" };
	const int i = (int)p;
	return n[i < 0 || i > 2 ? 0 : i];
}

const char *TraitName( Personality p )
{
	switch( p )
	{
	case Personality::Normal: return "neutral";
	case Personality::Rusher: return "aggressive";
	case Personality::Careful: return "defensive";
	}
	return "?";
}

Difficulty ClampDifficulty( float v )
{
	if( v != v )
		return Difficulty::Normal;
	if( v < 0.0f )
		return Difficulty::Easy;
	if( v >= 3.0f )
		return Difficulty::Expert;
	return (Difficulty)(int)v;
}

bool ParseDifficulty( const char *s, Difficulty &out )
{
	if( !s || !s[0] )
		return false;
	static const char *const words[4] = { "easy", "normal", "hard", "expert" };
	for( int i = 0; i < 4; i++ )
		if( EqualsNoCase( s, words[i] ))
		{
			out = (Difficulty)i;
			return true;
		}
	if( s[0] >= '0' && s[0] <= '3' && s[1] == 0 )
	{
		out = (Difficulty)( s[0] - '0' );
		return true;
	}
	return false;
}

bool ParseTeamArg( const char *s, TeamArg &out )
{
	if( !s || !s[0] )
		return false;
	if( EqualsNoCase( s, "t" ) || EqualsNoCase( s, "rebel" ) )
		out = TeamArg::Rebel;
	else if( EqualsNoCase( s, "ct" ) || EqualsNoCase( s, "sf" ) )
		out = TeamArg::SpecialForce;
	else if( EqualsNoCase( s, "auto" ) || EqualsNoCase( s, "any" ) )
		out = TeamArg::Auto;
	else
		return false;
	return true;
}

float LastSeenWindow( Difficulty d )
{
	static const float w[4] = { 0.0f, 1.0f, 1.5f, 2.0f };
	const int i = (int)d;
	return w[i < 0 || i > 3 ? 1 : i];
}

Personality PersonalityFor( float roll )
{
	if( roll != roll || roll < 0.6f )
		return Personality::Normal;
	return roll < 0.8f ? Personality::Rusher : Personality::Careful;
}
}
