/*
tf_bot_manager.h - Tactical Force P15o: creation, removal, quota, commands and the per-frame loop of the bots
Portions ported from SyPB (CCNHsK-Dev), Project SyPB/SyPB_BOT/source/control.cpp (CreateBot, MaintainBotQuota, RemoveFromTeam, KillAll) @4c364fb.
SyPB is GPL-3.0 (repository) with MIT notices (files): see licenses/NOTICE.txt.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"
#include "bot/tf_bot_types.h"
#include "bot/tf_bot_grenade.h"

class CBasePlayer;
class CTfBot;

namespace tf_bot_manager
{
void RegisterCvars( void );		// GameDLLInit: the tf_bot_* settings and commands (the test build adds the tf_dev_bot_* commands)
void LevelStart( void );		// ServerActivate, after tf_nav_world::LevelInit: forget the controllers (the engine dropped the fake clients), load the names
void LevelEnd( void );			// ServerDeactivate
void OnNavChanged( void );			// P15cb.4: the navigation graph changed (a mesh finished, tf_nav_reload): rebuild the per-map caches, wake the bots
int NavGeneration( void );			// the generation the bots last saw
void Frame( void );				// StartFrame, after the rules' Think
void TeamPlayers( int &rebel, int &sf );	// P15ca.16: humans + bots per team as the quota counts them (a kicked bot is not counted)
void OnDisconnect( edict_t *e );	// ClientDisconnect, first
void OnClientConnect( edict_t *e );	// P15ca.21: ClientConnect, after the rules accepted: a human starts counting for the quota
void OnPutInServer( edict_t *e );	// P15ca.21: ClientPutInServer, first
bool Add( tf_bot::TeamArg team, tf_bot::Difficulty d, const char *name, const char *why, int botClass = -1 );	// false and one "TFBOT add refused" line when it cannot
int Kick( const char *selector, const char *why );	// name, #userid, all, t, ct (rebel, sf): how many
bool IsBot( const CBasePlayer *pl );
bool Kicking( edict_t *e );	// P15co.4: the manager is removing this bot (quota, tf_bot_kick, kick all): its leave is announced in the chat; the engine dropping every bot at a level change is not
void OnDamaged( CBasePlayer *victim, entvars_t *inflictor, entvars_t *attacker, float damage = 0.0f );	// TakeDamage of a bot: the Hit knowledge (the inflictor's origin, what the Damage message carries)
void OnDamageDealt( CBasePlayer *attacker, CBasePlayer *victim, float damage );	// P15cf.9 (D9.8): CBasePlayer::TakeDamage, any victim: a Special Force bot's bullet hurt a ghost (blood shows there)
CTfBot *Find( int entIndex );	// the controller of that player slot, or null
int Count( void );
int RoundEpoch( void );		// P15cm.6b: counts the rounds started (RoundStartBegin): a failure of the no-progress ledger is kept per (bot, round)
void RoundStartBegin( void );	// phase D: StartRound is about to respawn everyone (the spawn hook then leaves the loadout to OnRoundStart)
void OnRoundStart( void );	// phase D: after the respawns and the C4 give: every living bot gets a new primary (design 6.10)
void OnPlayerFlashed( CBasePlayer *pl, float img, float tin, float effectTime, const Vector &blast );	// P15ba.9: a flashbang reached this player's eyes / ears: a bot's controller takes the strength a human would get
void OnShotHeard( int botIndex, int shooterIndex, const Vector &firingPos, float now, float dist, int viaHearer );	// P15by.1: a shot this bot heard (minimap rule, viaHearer 0) or was told of by a bot teammate that heard it (viaHearer = his slot): a Radar note of the shooter at the firing position
bool IsFlashedBot( int botIndex, float now );		// P15by.1: this bot is Blind or its ears ring (the flashed rule of the minimap)
void MarkSpot( CBasePlayer *thrower, const Vector &pos, float now, float hold = tf_bot::kTeamSpotTime );	// P15ba.10 (D7): a throw to this spot is on its way: no teammate throws within 300 u of it for 4 s
bool SpotTaken( CBasePlayer *thrower, const Vector &pos, float now );
bool ShieldPickupOk( CBasePlayer *pl, bool enemySeen );	// P15bb.6 (D7): this bot may walk to and take a ballistic shield now (free Primary slot, team under its count, not the VIP, not banned)
int GhostShieldCountNow( void );			// P15cj.1 (D5): tf_ghost_rules::GhostShieldCount( the living Rebel bots, the map allows the shield )
int GhostShieldCarriers( int *eligible = nullptr );	// P15cj.1 (D5): the living Rebel bots holding a shield now; eligible (optional) = the living Rebel bots
#ifdef TF_DEV_TESTS
int ShieldCountOf( int group );			// P15bb.6 tests: the drawn count of a group (0 = none drawn), group 0 = the no-team group
int ShieldRowOf( int group );			// P15bc.1 tests: the table row (0..4) the group's count was drawn for, -1 = none
int ShieldPeopleCount( int group );		// P15bc.1 tests: a fresh recount of the group's people (D3)
int ShieldKeptOf( int group );			// P15bc.1 tests: the living bot carriers the last redraw of the group found
int ShieldCarriersOf( int group, int *eligibleBots );	// the living bot carriers of the group; eligibleBots (optional) = the living bots of it
#endif
void OnBotSpawn( CBasePlayer *pl );	// phase D: a spawn outside a round restart (classic: every spawn; a bomb-defuse late joiner): the class primary
}
