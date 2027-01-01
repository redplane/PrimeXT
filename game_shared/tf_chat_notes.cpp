/*
tf_chat_notes.cpp - Tactical Force P15co.4: see tf_chat_notes.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_chat_notes.h"
#include <string.h>
#include <stdio.h>

namespace tf_chat_notes
{
namespace
{
bool SameName( const char *a, const char *b )
{
	if( !a || !b )
		return false;
	for( ; *a && *b; a++, b++ )
	{
		char x = *a, y = *b;
		if( x >= 'A' && x <= 'Z' ) x = (char)( x - 'A' + 'a' );
		if( y >= 'A' && y <= 'Z' ) y = (char)( y - 'A' + 'a' );
		if( x != y )
			return false;
	}
	return !*a && !*b;
}
}

const char *TeamPhrase( const char *teamName )
{
	if( SameName( teamName, "Rebel" )) return "the Rebels";
	if( SameName( teamName, "Special Force" )) return "Special Force";
	if( SameName( teamName, "Zombie" )) return "the Zombies";
	if( SameName( teamName, "Human" )) return "the Humans";
	return "";
}

std::string JoinText( const char *name, const char *teamPhrase )
{
	std::string t = std::string( name ? name : "" ) + " joined";
	if( teamPhrase && teamPhrase[0] )
		t += std::string( " " ) + teamPhrase;
	return t + ".";
}

std::string LeaveText( const char *name )
{
	return std::string( name ? name : "" ) + " left the game.";
}

bool AnnounceJoin( const JoinFacts &f )
{
	if( f.bot )
		return f.sinceLevelStart > kRepopulateSeconds;
	return !f.carried;
}

bool AnnounceLeave( const LeaveFacts &f )
{
	return !f.bot || f.removedByManager;
}

bool JoinDue( bool hasTeam, bool modeHasTeams, float secondsWaiting )
{
	return hasTeam || !modeHasTeams || secondsWaiting >= kJoinTeamWait;
}

std::string LoadoutList( const tf_loadout_choice::Loadout &l, bool primaryAndSecondaryOnly, const char *const *variant )
{
	using tf_loadout_choice::Slot;
	static const Slot order[] = { Slot::Primary, Slot::Secondary, Slot::Explosive, Slot::Flash, Slot::Melee };
	std::string out;
	const int n = primaryAndSecondaryOnly ? 2 : 5;
	for( int i = 0; i < n; i++ )
	{
		const int s = (int)order[i];
		const tf_loadout_choice::Choice *c = l.slot[s];
		if( !c )
			continue;
		if( !out.empty())
			out += ", ";
		const bool grenade = tf_loadout_choice::IsGrenadeSlot( order[i] );
		const int count = grenade ? ( l.count[s] > 1 ? l.count[s] : 1 ) : 1;
		if( count > 1 )
		{
			char pre[16];
			snprintf( pre, sizeof( pre ), "%d x ", count );
			out += pre;
		}
		out += c->displayName;
		if( variant && i < 2 && variant[i] && variant[i][0] )	// P15db.1: the variant name after the gun, never a format string
			out += std::string( " (" ) + variant[i] + ")";
	}
	if( out.empty() && primaryAndSecondaryOnly )
		out = "melee only";
	if( (int)out.size() > tf_chat::kMaxNoteText )
		out.resize( tf_chat::kMaxNoteText );
	return out;
}

LoadoutNoteTexts LoadoutNotes( const LoadoutFacts &f )
{
	LoadoutNoteTexts t;
	if( f.outcome == ApplyOutcome::ProfileSame )	// P15da.1
	{
		t.self = "Same profile: nothing changed";
		return t;
	}
	if( f.outcome == ApplyOutcome::ProfileRefused )
	{
		t.self = f.refusal ? f.refusal : "";
		if( (int)t.self.size() > tf_chat::kMaxNoteText )
			t.self.resize( tf_chat::kMaxNoteText );
		return t;
	}
	if( f.outcome == ApplyOutcome::ProfileNextSpawn )
	{
		char left[48];
		snprintf( left, sizeof( left ), "%d change%s left on this map", f.changesLeft, f.changesLeft == 1 ? "" : "s" );
		t.self = std::string( "Profile changed (" ) + left + ")";
		if( f.inUse )
			t.self += ".";
		else if( f.number >= 1 && f.number <= 3 )
			t.self += std::string( ". Its Loadout " ) + (char)( '0' + f.number ) + " will be used at your next spawn";
		else
			t.self += ". Its loadout will be used at your next spawn";
		return t;
	}
	if( f.outcome == ApplyOutcome::Ignored || f.outcome == ApplyOutcome::Same )
		return t;	// the double confirm, or the loadout already in use: no note
	const bool known = f.number >= 1 && f.number <= 3;
	char which[24];
	if( known )
		snprintf( which, sizeof( which ), "Loadout %d", f.number );
	else
		snprintf( which, sizeof( which ), "your loadout" );
	if( f.outcome == ApplyOutcome::Refused )
	{
		t.self = std::string( which ) + " will be used at your next spawn";
		if( !known )
			t.self = "Your loadout will be used at your next spawn";
		return t;
	}
	// applied
	const std::string full = f.given ? LoadoutList( *f.given, false ) : std::string();
	t.self = known ? std::string( "You now use " ) + which + ": " + full : std::string( "You now use your loadout: " ) + full;
	if( f.modeHasTeams && f.onTeam && f.given )
		t.mates = std::string( f.name ? f.name : "" ) + " changed loadout: " + LoadoutList( *f.given, true, f.variant );
	if( (int)t.self.size() > tf_chat::kMaxNoteText )
		t.self.resize( tf_chat::kMaxNoteText );
	if( (int)t.mates.size() > tf_chat::kMaxNoteText )
		t.mates.resize( tf_chat::kMaxNoteText );
	return t;
}
}
