/*
tf_chat_notes.h - Tactical Force P15co.4: the pure rules of the server notes in the chat: who joined, who left, and loadout changes (no engine calls)
The texts, who announces a join or a leave, when a join is due (the player has a team) and who is told about a loadout change: the player himself always (applied, refused or kept for the next spawn),
his teammates only when it was applied (the server picks the receivers: an enemy is never sent anything). Kills and round results are never notes.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_chat.h"
#include "tf_loadout_choice.h"
#include <string>

namespace tf_chat_notes
{
constexpr float kJoinTeamWait = 3.0f;		// a join is announced when he has a team, or after this long without one ("joined.")
constexpr float kRepopulateSeconds = 10.0f;	// a bot the quota adds this soon after a level start is the re-population of the new map, not a join

// the team part of a join note from the team name of the player (m_szTeamName): "Rebel" -> "the Rebels", "Special Force" -> "Special Force", "Zombie" -> "the Zombies", "Human" -> "the Humans"; anything else "" (no team)
const char *TeamPhrase( const char *teamName );
std::string JoinText( const char *name, const char *teamPhrase );	// "<name> joined <team phrase>." or "<name> joined." when the phrase is empty or null
std::string LeaveText( const char *name );				// "<name> left the game."

struct JoinFacts { bool bot; bool carried; float sinceLevelStart; };	// carried: a human who was already in the game when the last level ended (he is carried to the next map)
bool AnnounceJoin( const JoinFacts &f );	// a human unless carried; a bot only later than kRepopulateSeconds after the level started
struct LeaveFacts { bool bot; bool removedByManager; };	// removedByManager: the bot manager kicked it (quota, tf_bot_kick), not the engine dropping every bot at a level change
bool AnnounceLeave( const LeaveFacts &f );	// a human always; a bot only when the manager removed it
bool JoinDue( bool hasTeam, bool modeHasTeams, float secondsWaiting );	// a team now, a mode without teams, or kJoinTeamWait seconds without a team

enum class ApplyOutcome : unsigned char { Applied, Same, Ignored, Refused, ProfileNextSpawn, ProfileRefused, ProfileSame };	// P15da.1: the last three are the profile change notes (him only)
struct LoadoutFacts
{
	ApplyOutcome outcome;
	int number;			// the loadout tab 1..3 (anything else: unknown, the texts say "your loadout")
	bool modeHasTeams, onTeam;	// teammates are told only in a mode with teams and when he is on a team
	const char *name;		// his name
	const tf_loadout_choice::Loadout *given;	// the loadout really given (after the map, Ghost, Zombie and VIP rules)
	int changesLeft = 0;		// P15da.1: the profile changes left on this map (ProfileNextSpawn)
	const char *refusal = nullptr;	// P15da.1: the whole refusal text (ProfileRefused); never a profile name
	bool inUse = false;		// P15da.1: ProfileNextSpawn: the new profile's loadout is the one he already has
	const char *variant[2] = { nullptr, nullptr };	// P15db.1 (V19, R7): the variant names of the given Primary / Secondary (null or "" = Default); only the teammates' text shows them
};
struct LoadoutNoteTexts { std::string self, mates; };	// an empty text is not sent
LoadoutNoteTexts LoadoutNotes( const LoadoutFacts &f );
// "AK-47, Glock 18, 2 x M61, Knife": primary, secondary, explosive, flashbang, melee by display name (a count of 1 is written without "1 x"); primaryAndSecondaryOnly: the first two only, "melee only" when both are empty; at most kMaxNoteText characters
std::string LoadoutList( const tf_loadout_choice::Loadout &l, bool primaryAndSecondaryOnly, const char *const *variant = nullptr );	// P15db.1: variant[0] / [1] = the Primary's / Secondary's variant name, written in brackets after the gun ("M4A1 (Long range)")
}
