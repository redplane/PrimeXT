/*
tf_radar_rules.h - Tactical Force P15by.1: the minimap radar rules (pure, no engine calls)
Who is shown on a minimap: teammates (blue) and enemies heard firing (red, frozen at the firing position), per hearer.
Compiled into both DLLs so the client self-test (tf_minimap_selftest) can check every branch.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_radar_rules
{
constexpr int kFlagTeammate = 1 << 0, kFlagSpotted = 1 << 1, kFlagMonster = 1 << 2, kFlagBomb = 1 << 3, kFlagLastKnown = 1 << 6;
// P15cq.7 (H75): bit 7 marks a hostage entry (the entity index is the hostage's, no other bit is set with it); bits 4-5 are the bomb kind
constexpr int kFlagHostage = 1 << 7;
constexpr int kHostageEntryOtherBits = 0x7F;	// an entry is a hostage only when bit 7 is set and none of these is (a stray bit 7 on a player entry stays ignored)
bool IsHostageEntry( int flags );
// P15cv.4 (H128, replaces H75): who is sent a hostage's position. clientTeam: tf_teams 0 / 1 / 2 (0 = a team-less spectator). Every Special Force player (alive, dead or spectating) and every
// team-less spectator gets every living hostage, whatever its state (tf_hostage_rules::KnowsHostages); a Rebel (a ghost too), alive or dead, never does; outside a hostage round nobody.
bool HostageShownTo( int clientTeam, bool hostageRound );
constexpr int kMaxPlayers = 32;
constexpr float kInchesPerMeter = 39.37f;	// = tf_grenade::kInchesPerMeter (static_assert in tf_radar.cpp)
constexpr float kDefaultHearRangeM = 25.0f;	// 984.25 u
constexpr float kDefaultHold = 3.0f;

// P15cd.4 (human 2026-12-22): everyoneEnemy = multiplayer without teams (Free For All, classic): every other player is an enemy, so a heard shooter shows as in the team game plays
struct Policy { bool teammates; bool heardEnemies; bool monsters; bool everyoneEnemy = false; };
Policy PolicyFor( bool multiplayer, bool hasTeams, bool coop );

enum class Relation : unsigned char { None = 0, Teammate, Enemy };
Relation RelationOf( int teamA, int teamB );	// tf_teams::Team values; Unassigned (0) or out of range on either side -> None
// everyoneEnemy: two different valid player indices (1..kMaxPlayers) are Enemy, the same index or an invalid one None; else RelationOf( teamA, teamB )
Relation RelationIn( const Policy &p, int indexA, int teamA, int indexB, int teamB );

float HearRangeUnits( float metres );		// metres x kInchesPerMeter, negative -> 0
bool ShotIsHeard( bool suppressed );		// !suppressed (the hook for a future silencer)
bool FlashBlocksHearing( bool blind, bool deaf );	// blind || deaf

enum class HearResult : unsigned char { Heard = 0, Far, Flashed, Dead, Teammate, Unassigned, Suppressed, Self };
const char *HearResultName( HearResult r );

struct Member { int index; int team; bool alive; bool flashed; float pos[3]; };
// everyoneEnemy (P15cd.4): the team checks (Unassigned, Teammate) are skipped; Self, Dead, Suppressed, Far and Flashed apply as before, in the same order
HearResult Hears( const Member &hearer, int shooter, int shooterTeam, const float shotPos[3], float rangeU, bool suppressed, bool everyoneEnemy = false );

enum class EnemyState : unsigned char { Hidden = 0, Heard };	// a later spotting feature adds Live
const char *StateName( EnemyState s );		// "hidden", "heard"

class RevealBook
{
public:
	RevealBook() { Reset(); }
	void Reset();					// map change
	void Forget( int player );			// as hearer and as shooter: spawn, disconnect
	// every member that Hears() the shot gets a record (hearer, shooter); returns how many; results[] (optional, n entries) gets each member's result
	int NoteShot( int shooter, int shooterTeam, const float pos[3], float now, const Member *members, int n, float rangeU, bool suppressed, HearResult *results, bool everyoneEnemy = false );
	EnemyState Classify( int hearer, int shooter, float now, float hold, float outPos[3] ) const;
private:
	struct Rec { bool valid; float time; float pos[3]; };
	Rec m_heard[kMaxPlayers + 1][kMaxPlayers + 1];	// [hearer][shooter]
};

// P15by.1 bots: the bot news of a shot. A bot hearer gets the shooter and the firing position (BotGetsShotNews), and so does every living,
// unflashed, same-team bot teammate of a hearing bot (ShareShotNews). Humans are never told this way.
bool BotGetsShotNews( const Policy &policy, HearResult r );
// results[i] is the Hears() result of members[i]; isBot[i] says if it is a bot. Marks outTold[i]; returns how many are marked.
int ShareShotNews( const Member *members, int n, const HearResult *results, const bool *isBot, bool *outTold );
// P15cs.3: a living nemesis's minimap lists every living human at his real position (the human-named exception to the anti-wallhack radar rule, for a living nemesis only).
// zombieMatch: a Zombie match is on; receiverLivingNemesis: the receiver is a living nemesis; the target is a living human other than the receiver.
bool TracksLivingHumans( bool zombieMatch, bool receiverLivingNemesis, bool targetLivingHuman, bool targetIsReceiver );
// P15cs.3 (human 2026-12-29: "Only nemesis knows human position on map, human cannot know nemesis's"): the position of a living nemesis is in no radar message
// to anybody but a living nemesis (a human alive, dead or spectating, a dead nemesis, any other client). One rule, applied to every entry of every message.
bool MayHoldNemesisPosition( bool targetLivingNemesis, bool receiverLivingNemesis );
}
