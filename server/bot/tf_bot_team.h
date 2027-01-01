/*
tf_bot_team.h - Tactical Force P15o phase C: what the bots of a team share (the "Team" knowledge of design 5.1)
Plan site of the Rebels, Special Force roles, the searched sites, the fetcher of a dropped C4, the defusers, claimed camp nodes. Only what a human team
shares through the radar and team talk: the bomb position is never put here, a Special Force bot reads it from its own knowledge.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"
#include "tf_round_rules.h"
#include "bot/tf_bot_split.h"

namespace tf_bot_team
{
void Update( void );				// StartFrame, before the bots run: 2 Hz
int PlanSite( void );				// the Rebel plan, -1 none yet
int CarrierIndex( void );			// the living Rebel who carries the C4 (0 none)
bool CarrierIsBot( void );
int Fetcher( void );				// entity index of the Rebel bot fetching a dropped C4 (0 none)
bool IsDefuser( int idx );
float TravelToBomb( int idx );			// seconds
int DefendSite( int idx );			// SF: the dealt site, -1 hunt
// P15bb.4: the team split by experience (design D1-D10)
int PlanSiteFor( int idx, bool carriesC4 );	// Rebel: the site this bot attacks: the plan site, or the second site for a bot of the split group (never the carrier or the fetcher; after the plant, the planted site)
int HostageGuardGroup( int idx );		// P15cm.6: hostage round, Rebel bot: the hostage group he holds, -1 hunts as before
int HostageHunt( int idx );			// P15cq.9: a Rebel hunter: the Special Force leader he chases (a player index), 0 guards
int HostageHoldZone( int idx );			// P15ct.4 (H87): a Rebel holder: the rescue zone he holds, -1 none
bool HostageSplitDone( void );			// P15ct.4: the Rebel zone split of this round was made (the bots stand still until it is)
bool HostageHunter( int idx );			// P15ct.4: a Rebel hunter (ambush on an escort route while no hostage is led, then the chase)
int HostageHuntGroup( int idx );	// P15ct.4: the escort route (0 based, -1 none) of a hunter's ambush and the hostage group it belongs to
// P15cx.3 (H141, H143, H155, H158): a Default hostage round: every Rebel bot is an ambusher on a route Special Force take, and a Rebel sighting of a leader near a zone raises an alarm
bool HostageAmbusher( int idx );		// the bot has an ambush spot this round
bool HostageAmbushSpot( int idx, Vector &pos, Vector &look, int &route );	// its spot (feet), the point it watches (10 m down the route toward where Special Force come from) and the route index of tf_bot_route_ambush_server
bool HostageGhostMatch( void );			// P15cx.4: this round's Rebel bots are ghosts and ambush (H142)
bool HostageGhostFree( int idx );		// P15cx.4: a ghost bot with no route spot (it takes the no-mission spots, never hunts)
void GhostNote( int what );			// P15cx.4 (AC7): 0 near-event, 1 went, 2 swing, 3 hostage killed, 4 held by a throw, 5 held by the flee
bool HostageAmbushMode( void );			// this round's Rebel bots ambush (false: the P15cv.5 holders and hunters: a Ghost match, no route, tf_dev_rebel_split 1)
int HostageAnswerZone( int idx );
#ifdef TF_DEV_TESTS
void DevSetAmbushSpot( int idx, const Vector &pos, const Vector &look );	// tf_test_bot_hostage ambush-fire: the bot ambushes here now
#endif
int HostageAlarmCount( void );			// this round: the alarms raised
int HostageAnswerCount( void );			// this round: the answers given (a bot sent to a zone)
int HostageAnswering( void );			// the ambushers answering an alarm now		// the zone this ambusher answers an alarm for, -1 none
int EntranceCount( int group );			// P15cq.9 (D9.2): the entrances of a hostage group (the Special Force routes into its 15 m area)
bool Entrance( int group, int k, Vector &out );
void SetRouteEntrances( const Vector &objective, const float ( *entrances )[3], int n );	// P15cq.10: the Special Force plan's route entrances (n <= kMaxEntrances) for the hostage group at `objective`
bool HostageGroupCentre( int group, Vector &out );	// the centre of a hostage group (the hostages' round-start positions)
int HostageGroupCount( void );
void OnHostageRescued( int hostageEntIndex );	// tf_hostage_server::OnRescued: the Special Force rescue of that hostage's group, for the experience
int GuardZone( int idx );			// VIP round, Rebel: the escape zone this bot guards, -1 hunts as before
void NoteDeath( CBasePlayer *victim );			// P15cq.9: a hostage round: log where a player died (TFBOTH death, the distance to the nearest hostage group)
void OnPlayerKilled( int victimTeam, const Vector &where );	// tf_teams::Team as int: counted in the death region of a target (humans too)
void OnRoundEnd( const tf_round_rules::Decision &d );		// EndRound: decay the experience, add the round's events, log
const tf_bot::TargetExperience &Experience( void );
#ifdef TF_DEV_TESTS
tf_bot::TargetExperience &DevExperience( void );			// tf_test_botsplit inject
bool DevAlloc( int *count, int *n, bool sf );			// this round's decided allocation (SF sites / Rebel attack is not kept: use DevAttackSite); false = not decided yet
int DevAttackSite( int idx );					// the second site of a Rebel of the split group, -1 none
#endif
bool CampUsed( int node, int byIdx );
bool CampNear( const Vector &floor, int byIdx, float radius );	// P15bb.5: a node another bot claimed within `radius` of this floor point
void ClaimCamp( int node, int idx );
void OnNavReady( void );		// P15cb.4: a graph became available mid-map: a plan skipped for "no-waypoints" is tried again
void Reset( void );				// a map start: the attack-site history and the board
bool BombKnown( void );				// the planted bomb is known to the Special Force team (Q-B12: as soon as it is planted)
bool IsDropGuard( int idx );			// P15cf.1: a Special Force bot guarding the dropped C4 the team has seen (up to 2, 1 when the team has 3 players or fewer)
bool DropGivenUp( void );			// P15cf.1: the Rebel fetch of the dropped C4 was abandoned (unreachable, no progress, too long): the Rebels play their normal roles
}
