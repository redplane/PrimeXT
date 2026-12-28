/*
tf_hostage_memory.h - Tactical Force P15cm.4: what the hostages of a map remember (pure rules, no engine calls)
Compiled into the client (self-test), the server and the menu DLL (it follows tf_hostage_rules.cpp). The server keeps one MapMemory for the map (tf_hostage_server): the Special Force
players who killed a hostage (H32), the hostages that died while following (H33) and the players punished for a hostage death (P15cq.4, H57 to H59: replaces H34). A map change clears it (H31).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_hostage_rules.h"
#include "tf_hostage_control.h"
#include "tf_loadout_choice.h"

namespace tf_hostage_memory
{
constexpr int kMaxKillers = 32;
constexpr float kRefuseChance = 0.50f;				// H32: each hostage, each round, once per remembered killer; not stacked by the number of kills
constexpr float kRefuseBackAway = 5.0f * 39.37f;		// u: a refusing hostage backs away from the refused player within 5 m
constexpr float kBackAwayDist = 3.0f * 39.37f;			// u: how far it walks away (3 m)
constexpr float kBackAwayGap = 2.0f;				// s: at most one back-away walk every 2 s
// P15cm.9: the back-away settles. A hostage keeps off the other hostages (each walk goes to a spot at least kBackAwayApart from every other hostage and from where another is walking), makes at most
// kBackAwayMaxTries walks in one episode, then stays where it is; an episode ends when no refused player has been within kRefuseBackAway for kBackAwayResetS. The H30 to H32 rules are unchanged.
constexpr float kBackAwayApart = 2.0f * 39.37f;			// u: the distance a back-away spot keeps from every other hostage
constexpr int kBackAwayMaxTries = 3;				// walks per episode
constexpr float kBackAwayResetS = 8.0f;				// s without a refused player near: a new episode
constexpr int kBackAwayDirs = 7;				// the directions tried: straight away, then 45, 90 and 135 degrees to each side
struct BackSpot { float x, y; bool clear; };			// a candidate spot (clear: the hull walks there)
// the first clear candidate that keeps kBackAwayApart from every other point; else the clear one with the largest distance to the nearest other point; -1 when none is clear
int PickBackSpot( const BackSpot *cand, int n, const float ( *others )[2], int nOthers );
bool BackAwayGivesUp( int tries );					// tries >= kBackAwayMaxTries
constexpr float kDropPerDeath = 10.0f;				// H33: percentage points of obey chance per hostage that died while following
constexpr float kBraveFloor = 30.0f, kNeutralFloor = 10.0f;	// H33
constexpr int kMaxPenalised = 32;				// P15cq.4: players punished for the next round

struct PlayerKey { char name[32]; char id[40]; };		// id "" = absent (a bot, a LAN / loopback / pending id)
bool IsRealAuthId( const char *authId );			// not empty and not one of the engine's placeholders (BOT, ID_BOT, ID_LOOPBACK, ID_LAN, STEAM_ID_LAN, VALVE_ID_LAN, STEAM_ID_PENDING, UNKNOWN, HLTV ...; letter case ignored)
PlayerKey MakeKey( const char *name, const char *authId );	// the name cut to 31 characters; a non-real auth id becomes ""
bool SameKey( const PlayerKey &a, const PlayerKey &b );		// both ids present: the ids equal (the names may differ); else the names equal (exact; an empty name never matches)

// P15cq.4: why a player is punished
enum class Reason : unsigned char { None = 0, RebelKilledHeld, SfKilledHostage, LostWhileLeading };
const char *ReasonName( Reason r );				// "rebel-killed-held" "sf-killed-hostage" "lost-while-leading"; "" for None / out of range

struct MapMemory
{
	PlayerKey sfKillers[kMaxKillers];
	int nSfKillers;						// Special Force players who killed a hostage, no duplicates
	int followingDeaths;					// hostages killed while following, any killer (also the world)
	PlayerKey penalised[kMaxPenalised];			// P15cq.4 (H58, H59): punished for the next round only, no duplicates (once per round however many hostages)
	Reason why[kMaxPenalised];
	int nPenalised;
};
void Clear( MapMemory &m );					// map start (H31)
// a hostage died: killerIsSf adds the killer's key (a player on Special Force at the kill; killer may be null); wasFollowing counts one following death
void NoteHostageDeath( MapMemory &m, const PlayerKey *killer, bool killerIsSf, bool wasFollowing );
bool IsSfKiller( const MapMemory &m, const PlayerKey &k );
// P15cq.4: the facts of a hostage's death (taken before any state change). killerTeam: tf_teams number of the attacker (1 Rebel, 2 Special Force, else none); killer / leader: player entity index (0 none)
struct DeathFacts { int killerTeam; bool killerIsPlayer; int killer; tf_hostage_control::Control control; int leader; };
// H58, H59, H57: a Rebel killer of a hostage that is not being rescued (RebelKilledHeld); a Special Force killer in any state (SfKilledHostage); the Special Force leader of a hostage that dies
// while LedBySf, whoever killed it (LostWhileLeading; listed once when he is also the killer). A Rebel who kills a LedBySf hostage is free. Returns 0 to 2 player indices.
int PunishmentsFor( const DeathFacts &f, int outPlayer[2], Reason outWhy[2] );
void Punish( MapMemory &m, const PlayerKey &k, Reason r );		// no duplicates (the first reason stays); a full table ignores the rest
bool IsPenalised( const MapMemory &m, const PlayerKey &k );
int TakePenalised( MapMemory &m, PlayerKey *out, Reason *why, int cap );	// copies up to cap and clears the whole list (next round only); returns the number copied
// H33: the obey chance with the drop (replaces the P15cm.3 body; tf_hostage_rules::ObeyChance forwards here):
// Coward 0; Neutral max( kNeutralFloor, 50 - 10 d ); Brave max( kBraveFloor, 80 - 10 d ); d < 0 counts as 0; any other trait 0
float ObeyChance( tf_hostage_rules::Trait t, int followingDeaths );
bool RollRefuses( float roll );					// roll < kRefuseChance
// H58 (was H34): the penalty loadout: the primary cleared, the explosive and flashbang slots cleared (count 0), the melee kept (the knife when empty), the secondary kept or the HK USP when empty
constexpr const char *kPenaltySecondary = "weapon_hkusp";
void PenaltyLoadout( tf_loadout_choice::Loadout &l );
}
