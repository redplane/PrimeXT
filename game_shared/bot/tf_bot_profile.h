/*
tf_bot_profile.h - Tactical Force P15o: difficulty and personality rows, argument parsing (engine-free)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_types.h"

namespace tf_bot
{
// design 6.6. reaction in seconds, turnRate in degrees per second, aim errors and tapAccuracy in percent, aimIn in seconds, hearing a scale
// P15bb.3a: burstRounds = rounds a full-auto gun fires before the bot releases the trigger, burstResume = the weapon's own sustained accuracy (percent) it waits for before the next burst
struct DifficultyRow { float reaction, turnRate, aimMin, aimMax, aimIn, headshot, tapAccuracy, hearing, burstRounds, burstResume; };
// SyPB m_agressionLevel / m_fearLevel, 0..100
struct PersonalityRow { float aggression, fear; };

const DifficultyRow &RowFor( Difficulty d );
const PersonalityRow &RowFor( Personality p );
const char *Name( Difficulty d );
const char *Name( Personality p );
const char *TraitName( Personality p );			// P15cj.1 (D7): Normal "neutral", Rusher "aggressive", Careful "defensive"; anything else "?" (the Zombie match's ZombieTraitName forwards here)
Difficulty ClampDifficulty( float v );				// NaN -> Normal; below 0 -> Easy; above 3 -> Expert; fractions truncate
bool ParseDifficulty( const char *s, Difficulty &out );	// easy normal hard expert (any case) or 0..3; out is untouched on false
bool ParseTeamArg( const char *s, TeamArg &out );		// t rebel / ct sf / auto any (any case); out is untouched on false
float LastSeenWindow( Difficulty d );				// P15o-D 6.9.2: seconds a bot may keep firing at an enemy it just lost: easy 0 (never), normal 1.0, hard 1.5, expert 2.0
Personality PersonalityFor( float roll );			// roll in [0,1): 60 % Normal, 20 % Rusher, 20 % Careful
}
