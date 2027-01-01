/*
tf_map_vote_server.cpp - Tactical Force P15ca.17: see tf_map_vote_server.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules.h"
#include "user_messages.h"
#include "gamerules/tf_mode.h"
#include "tf_map_vote_server.h"
#include "tf_map_vote.h"
#include "tf_next_map.h"
#include "tf_create_server.h"
#include "tf_weather_server.h"
#include "tf_weather_choice.h"
#include "tf_team_vote.h"
#include "tf_team_vote_server.h"
#include "tf_zombie_type.h"
#include "tf_deathmatch_type.h"
#include "bot/tf_bot_profile.h"
#include "tf_game_mode.h"
#include <algorithm>
#include <string>
#include <vector>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

extern DLL_GLOBAL BOOL g_fGameOver;

namespace tf_map_vote_server
{
namespace
{
using namespace tf_map_vote;
using tf_create_server::GamePlay;

cvar_t tf_map_vote_cvar = { "tf_map_vote", "1", FCVAR_SERVER };

constexpr float kSendGap = 0.25f, kRefreshGap = 1.0f;

struct State
{
	bool running = false;
	Timeline tl = { 0, 0, 0, 0, 0, 0 };
	Stage stage = Stage::None;	// the last stage entered (compare with Order(), never < or >)
	std::vector<std::string> installed;
	std::vector<GamePlay> plays;
	GamePlay current = GamePlay::Default;
	GamePlay winnerPlay = GamePlay::Default;
	std::string winnerMap;
	std::vector<std::string> options;	// of the stage being voted
	std::string context;
	int winner = -1;	// the winning option of the stage that just closed (1-based on the wire)
	int votes[kMaxVoters + 1];	// by entity index: the option index, -1 = none (the Weather stage: the pick in the Time of day row)
	int orderVotes[kMaxVoters + 1];	// P15dc.2 (D2.5): the Play stage: the global tile position of the order pick (Sequential / Random), -1 = none
	int kindVotes[kMaxVoters + 1];	// the Weather stage: the pick in the Weather row (index in the kinds), -1 = none; the Play stage (P15cz.3): the global kind position, -1 = none
	bool gone[kMaxVoters + 1];	// disconnected during the vote
	float lastSend = 0.0f;
	bool dirty = false;
	bool early[4] = { false, false, false, false };	// the stage (play, map, team, weather: EarlyIndex) closed because every human had voted
	// P15cr.5: the Zombie type row of the Play stage (only when Zombie is offered): the options are the plays, then Classic, Survivor, Mix
	bool playKinds = false;		// the options on screen are the plays followed by the three kinds (set while the Play stage is open)
	int zombieOption = -1;		// the index of the Zombie play in `plays`, -1 = not offered
	bool zombieTypeVoted = false;	// the Play stage was won by Zombie and at least one Zombie voter took part
	tf_zombie_type::ZombieType zombieType = tf_zombie_type::kDefaultType;
	std::string zombieWhy = "none";	// votes, tie-random, none (for tf_test_mapvote)
	int zombieCounts[kZombieKinds] = { 0, 0, 0, 0 };
	// P15cz.3: the kind rows of the Play stage (Zombie, Team Deathmatch, Free For All) and the deathmatch kind the winning Team Deathmatch / Free For All play got
	PlayRows rows;
	bool dmTypeVoted = false;	// the Play stage was won by Team Deathmatch or Free For All and at least one of its voters took part
	tf_deathmatch_type::DeathmatchType dmType = tf_deathmatch_type::kDefaultType;
	std::string dmWhy = "none";	// votes, tie-random, none (for tf_test_mapvote)
	int dmCounts[kDeathmatchKinds] = { 0, 0, 0 };
	// P15dc.2 (D2.8): the weapon order the winning Team Deathmatch / Free For All voters took (only when the voted kind is Gun game or Random)
	bool orderVoted = false;
	tf_gungame_order::Order order = tf_gungame_order::kDefaultOrder;
	std::string orderWhy = "none";	// votes, tie-random, none, kind-default (for tf_test_mapvote)
	int orderCounts[kGunGameOrders] = { 0, 0 };
	std::string result[2];	// the winners by stage (play, map) for tf_test_mapvote check
	std::string resultWhy[2];
	// P15ck.9: the Weather stage (after the map; not run when the host's weather is Off)
	bool weatherStage = false;
	bool weatherOptions = false;	// the options being voted are the Weather rows (Time of day, then Weather)
	WeatherChoices wc;		// the offered rows for the winning game play and map
	std::string weatherVote;	// the handoff for the next map: "<time word> <kind word>" ("" = no weather stage ran)
	std::string weatherWhy[2];	// the why of the time row and the kind row, for tf_test_mapvote check weather
	// P15cn.1: the Team stage (after the map; only when the next map is played with teams)
	bool teamRan = false;		// the stage was opened (not skipped)
	bool teamFinished = false;	// FinishTeam has run
	bool teamGhost = false;		// the next match is a Ghost match (the Rebel tile reads "Ghosts (Rebel)")
	unsigned voteSeq = 0;		// counts up per accepted Team pick
	unsigned teamOrder[kMaxVoters + 1];	// by entity index: the order number of the player's last Team pick, 0 = none
	tf_game_mode::Resolution nextRes = { tf_game_mode::Mode::Classic, tf_game_mode::Source::Default, tf_game_mode::Missing::None, false, tf_game_mode::Mode::Classic };	// the next match's mode (for P15cn.2)
	std::vector<tf_team_vote::Voter> teamVoters;	// the connected humans' final picks, set when the stage closes
	tf_team_vote::Decision teamDecision;	// P15cn.2: the placement decided when the stage closed
};
State g;
#ifdef TF_DEV_TESTS
bool g_devFreeze = false;	// tf_test_mapvote freeze / release
float g_devLastNow = 0.0f;
#endif

void ClearVotes( void )
{
	for( int i = 0; i <= kMaxVoters; i++ )
	{
		g.votes[i] = g.kindVotes[i] = g.orderVotes[i] = -1;
		g.teamOrder[i] = 0;
	}
}

int EarlyIndex( Stage s )
{
	switch( s )
	{
	case Stage::Play: return 0;
	case Stage::Map: return 1;
	case Stage::Team: return 2;
	default: return 3;	// Weather
	}
}

float StageEnd( Stage s )
{
	switch( s )
	{
	case Stage::Play: return g.tl.playEnd;
	case Stage::Map: return g.tl.mapEnd;
	case Stage::Team: return g.tl.teamEnd;
	case Stage::Weather: return g.tl.weatherEnd;
	default: return g.tl.showEnd;
	}
}
Stage NextStage( Stage s )	// chronological (Team = 7 and Weather = 6 sit between Map and Show)
{
	switch( s )
	{
	case Stage::None: return Stage::Result;
	case Stage::Result: return Stage::Play;
	case Stage::Play: return Stage::Map;
	case Stage::Map: return Stage::Team;
	case Stage::Team: return Stage::Weather;
	case Stage::Weather: return Stage::Show;
	default: return Stage::Finished;
	}
}

bool InWeather( void ) { return g.weatherOptions; }	// the options on screen are the two Weather rows (set while the stage is open, not at the moment the map stage is closed)
int TimeCount( void ) { return InWeather() ? (int)g.wc.times.size() : 0; }	// the first options of the Weather stage are the Time of day row

bool IsBot( const CBasePlayer *pl ) { return pl && FBitSet( pl->pev->flags, FL_FAKECLIENT ); }

bool IsHuman( int i )
{
	if( i < 1 || i > kMaxVoters || i > gpGlobals->maxClients || g.gone[i] )
		return false;
	CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
	return p && p->IsPlayer() && !IsBot( p ) && FBitSet( p->pev->flags, FL_CLIENT ) && p->m_fGameHUDInitialized;	// his HUD runs: a client still loading gets the screen from InitHUD (SendState)
}

int CountHumans( int *voted )
{
	int humans = 0, v = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i <= kMaxVoters; i++ )
		if( IsHuman( i ))
		{
			humans++;
			if( InWeather())
			{
				if( g.votes[i] >= 0 && g.votes[i] < (int)g.wc.times.size() && g.kindVotes[i] >= 0 && g.kindVotes[i] < (int)g.wc.kinds.size())
					v++;	// he has picked both rows
			}
			else if( g.playKinds )
			{
				// P15cr.5, P15cz.3: a play pick, and a kind pick in its row too when the play has a row (Zombie, Team Deathmatch, Free For All)
				if( g.votes[i] >= 0 && g.votes[i] < (int)g.plays.size() && PlayVoterDone( g.votes[i], g.kindVotes[i], g.orderVotes[i], g.rows ))
					v++;
			}
			else if( g.votes[i] >= 0 && g.votes[i] < (int)g.options.size())
				v++;
		}
	if( voted )
		*voted = v;
	return humans;
}

// counts[0..options): the Weather stage lists the Time of day row first, then the Weather row
void Counts( int *counts )
{
	for( size_t k = 0; k < g.options.size() && k < (size_t)kMaxStageOptions; k++ )
		counts[k] = 0;
	const int t = TimeCount();
	for( int i = 1; i <= gpGlobals->maxClients && i <= kMaxVoters; i++ )
	{
		if( !IsHuman( i ))
			continue;
		if( InWeather())
		{
			if( g.votes[i] >= 0 && g.votes[i] < t )
				counts[g.votes[i]]++;
			if( g.kindVotes[i] >= 0 && t + g.kindVotes[i] < (int)g.options.size())
				counts[t + g.kindVotes[i]]++;
		}
		else if( g.playKinds )
		{
			const int plays = (int)g.plays.size();
			if( g.votes[i] >= 0 && g.votes[i] < plays )
				counts[g.votes[i]]++;
			if( g.kindVotes[i] >= 0 && g.votes[i] >= 0 && RowOfKind( g.rows, g.kindVotes[i] ) == RowOfPlay( g.rows, g.votes[i] ) && plays + g.kindVotes[i] < (int)g.options.size())
				counts[plays + g.kindVotes[i]]++;	// P15cz.3: only a kind pick inside the row of the voter's own play counts
			if( g.orderVotes[i] >= 0 && g.votes[i] >= 0 && OrderRowOfPos( g.rows, g.orderVotes[i] ) == OrderRowOfPlay( g.rows, g.votes[i] ) && OrderRowOfPos( g.rows, g.orderVotes[i] ) >= 0
				&& OrderRowShown( g.plays[g.votes[i]], KindInRowOf( g.rows, g.votes[i], g.kindVotes[i] )) && plays + g.orderVotes[i] < (int)g.options.size())
				counts[plays + g.orderVotes[i]]++;	// P15dc.2: an order pick counts only inside the order row of the voter's play while his kind is Gun game or Random
		}
		else if( g.votes[i] >= 0 && g.votes[i] < (int)g.options.size())
			counts[g.votes[i]]++;
	}
}

std::string Names( const std::vector<std::string> &v )
{
	std::string s;
	for( size_t i = 0; i < v.size(); i++ )
		s += ( i ? "," : "" ) + v[i];
	return s;
}

// P15cr.5, P15cz.3: the label of a winning play that got a voted kind: "Zombie (Survivor)", "Team Deathmatch (Gun game)", "Free For All (Random)"; "" when the winner has no voted kind
std::string VotedKindLabel( void )
{
	if( g.winnerPlay == GamePlay::Zombie && g.zombieTypeVoted )
		return PlayKindLabel( GamePlay::Zombie, (int)g.zombieType );
	if(( g.winnerPlay == GamePlay::TeamDeathmatch || g.winnerPlay == GamePlay::FreeForAll ) && g.dmTypeVoted )
		return PlayKindOrderLabel( g.winnerPlay, (int)g.dmType, g.orderVoted ? (int)g.order : -1 );	// P15dc.2: "Team Deathmatch (Gun game, Sequential)" when an order was voted
	return "";
}

// what the Map and Show stages call the winning play
std::string WinnerPlayLabel( void )
{
	const std::string l = VotedKindLabel();
	return l.empty() ? std::string( tf_create_server::GamePlayName( g.winnerPlay )) : l;
}

std::vector<std::string> PlayNames( void )
{
	std::vector<std::string> n;
	for( GamePlay p : g.plays )
		n.push_back( tf_create_server::GamePlayName( p ));
	return n;
}

#ifdef TF_DEV_TESTS
std::string g_devYourTeam;	// tf_test_mapvote your_team <label>: the Show screen's "Your team" line before P15cn.2 decides a team
#endif

// the team label decided for the player at entity index idx ("" = none: the Show screen has no team line): the placement of P15cn.2, matched by slot and user id
std::string YourTeamLabel( int idx )
{
#ifdef TF_DEV_TESTS
	if( !g_devYourTeam.empty())
		return g_devYourTeam;
#endif
	if( !g.teamFinished || idx < 1 || idx > kMaxVoters )
		return "";
	const std::string id = tf_team_vote_server::IdentityOf( (CBasePlayer *)UTIL_PlayerByIndex( idx ));
	for( const tf_team_vote::Placement &p : g.teamDecision.humans )
		if( p.slot == idx && p.id == id )
			return tf_team_vote::TeamLabel( p.team, g.teamGhost );
	return "";
}

void SendTo( CBasePlayer *pl, Stage s, float now, bool strings )
{
	if( !pl || IsBot( pl ))
		return;
	int counts[kMaxStageOptions] = {};
	Counts( counts );
	float end = g.tl.showEnd;
	if( s == Stage::Play ) end = g.tl.playEnd;
	else if( s == Stage::Map ) end = g.tl.mapEnd;
	else if( s == Stage::Team ) end = g.tl.teamEnd;
	else if( s == Stage::Weather ) end = g.tl.weatherEnd;
	const int idx = ENTINDEX( pl->edict());
	int mine = ( idx >= 1 && idx <= kMaxVoters && g.votes[idx] >= 0 ) ? g.votes[idx] + 1 : 0;
	if( s == Stage::Weather )	// the two picks in one byte (tf_map_vote::PackWeatherVote)
		mine = ( idx >= 1 && idx <= kMaxVoters ) ? PackWeatherVote( g.votes[idx] >= 0 ? g.votes[idx] + 1 : 0, g.kindVotes[idx] >= 0 ? g.kindVotes[idx] + 1 : 0 ) : 0;
	else if( s == Stage::Play && g.playKinds )	// P15cr.5, P15dc.2 (D2.5): the play pick, the kind pick within the play's row and the order pick within its order row in one byte (PackPlayVote)
	{
		mine = 0;
		if( idx >= 1 && idx <= kMaxVoters )
		{
			const int k = KindInRowOf( g.rows, g.votes[idx], g.kindVotes[idx] );
			const int o = OrderRowOfPos( g.rows, g.orderVotes[idx] );
			mine = PackPlayVote( g.votes[idx] >= 0 ? g.votes[idx] + 1 : 0, k >= 0 ? k + 1 : 0, o >= 0 && o == OrderRowOfPlay( g.rows, g.votes[idx] ) ? g.orderVotes[idx] - g.rows.order[o].firstKind + 1 : 0 );
		}
	}
	unsigned char buf[kMaxMessageBytes];
	const int n = (int)g.options.size();
	std::string context = g.context;
	if( s == Stage::Show )	// P15cn.1: the team decided for this player (nothing before P15cn.2 decides one)
		context = WithYourTeam( g.context, YourTeamLabel( idx ).c_str());
	const int len = Encode( s, end - now, mine, g.winner >= 0 ? g.winner + 1 : 0, counts, n, strings ? &context : nullptr, strings ? &g.options : nullptr, buf, (int)sizeof( buf ));
	if( len < 0 )
	{
		ALERT( at_console, "TFVOTE error send stage=%s why=encode\n", StageName( s ));
		return;
	}
	MESSAGE_BEGIN( MSG_ONE, gmsgTFVote, NULL, pl->pev );
		for( int i = 0; i < len; i++ )
			WRITE_BYTE( buf[i] );
	MESSAGE_END();
}

void Broadcast( Stage s, float now, bool strings )
{
	for( int i = 1; i <= gpGlobals->maxClients && i <= kMaxVoters; i++ )
		if( IsHuman( i ))
			SendTo( (CBasePlayer *)UTIL_PlayerByIndex( i ), s, now, strings );
	g.lastSend = now;
	g.dirty = false;
}

bool MapValid( const char *map ) { return IS_MAP_VALID( (char *)map ) != 0; }

std::vector<std::string> InstalledMaps( void )
{
	std::vector<std::string> out;
	int num = 0;
	char **files = GET_FILES_LIST( "maps/*.bsp", &num, 0 );
	for( int i = 0; files && i < num; i++ )
	{
		if( !files[i] )
			continue;
		const std::string base = tf_next_map::BaseName( files[i] );
		if( base.empty() || (int)base.size() > kMaxNameChars || !MapValid( base.c_str()))
			continue;
		out.push_back( base );
	}
	return out;
}

float Roll( void ) { return RANDOM_FLOAT( 0.0f, 0.999f ); }

void EnterPlay( float now )
{
	g.options = PlayNames();
	g.context = tf_create_server::GamePlayName( g.current );
	g.zombieOption = (int)( std::find( g.plays.begin(), g.plays.end(), GamePlay::Zombie ) - g.plays.begin());
	if( g.zombieOption >= (int)g.plays.size())
		g.zombieOption = -1;
	g.rows = MakePlayRows( g.plays );
	g.playKinds = g.rows.n > 0;
	if( g.playKinds )
	{
		// P15cr.5, P15cz.3: a second row under the Zombie, Team Deathmatch and Free For All tiles (the kinds of each, in that order)
		g.context = PlayContext( g.context, g.rows );
		for( int r = 0; r < g.rows.n; r++ )
			for( int k = 0; k < g.rows.row[r].kindCount; k++ )
				g.options.push_back( PlayKindName( g.plays[g.rows.row[r].playOption], k ));
		for( int r = 0; r < g.rows.orderN; r++ )	// P15dc.2 (D2.3): then the order tiles (Sequential, Random) of the Team Deathmatch and Free For All rows
			for( int k = 0; k < g.rows.order[r].kindCount; k++ )
				g.options.push_back( tf_gungame_order::Label( (tf_gungame_order::Order)k ));
	}
	g.winner = -1;
	ClearVotes();
	ALERT( at_console, "TFVOTE stage=play options=%s seconds=%.0f\n", Names( g.options ).c_str(), g.tl.playEnd - now );
	Broadcast( Stage::Play, now, true );
}

void Close( int slot, Stage s, const char *why )
{
	const int cur = ( s == Stage::Play ) ? (int)( std::find( g.plays.begin(), g.plays.end(), g.current ) - g.plays.begin()) : -1;
	const int currentOption = ( cur >= 0 && cur < (int)g.plays.size()) ? cur : -1;
	int votes[kMaxVoters], kinds[kMaxVoters], orders[kMaxVoters];
	for( int i = 0; i < kMaxVoters; i++ )
	{
		votes[i] = IsHuman( i + 1 ) ? g.votes[i + 1] : -1;
		kinds[i] = IsHuman( i + 1 ) ? g.kindVotes[i + 1] : -1;
		orders[i] = IsHuman( i + 1 ) ? g.orderVotes[i + 1] : -1;
	}
	int counts[kMaxStageOptions] = {};
	Counts( counts );
	const bool kindRow = s == Stage::Play && g.playKinds;
	const int tallied = kindRow ? (int)g.plays.size() : (int)g.options.size();	// P15cr.5: the kind tiles are not plays
	const TallyResult r = Tally( votes, kMaxVoters, tallied, currentOption, Roll());
	std::string cs;
	for( int i = 0; i < tallied; i++ )
		cs += ( i ? "," : "" ) + std::to_string( counts[i] );
	g.winner = r.winner;
	const std::string name = r.winner >= 0 ? g.options[r.winner] : "";
	g.result[slot] = name;
	g.resultWhy[slot] = TallyWhyName( r.why );
	ALERT( at_console, "TFVOTE close stage=%s why=%s\n", StageName( s ), why );
	ALERT( at_console, "TFVOTE result stage=%s winner=%s counts=%s why=%s\n", StageName( s ), name.c_str(), cs.c_str(), TallyWhyName( r.why ));
	if( kindRow )
	{
		// P15cr.5: Zombie won on its total: the kind with the most votes among the Zombie voters (a Zombie voter with no kind counts for Mix; a tie at random)
		g.zombieTypeVoted = false;
		g.zombieWhy = "none";
		if( r.winner >= 0 && r.winner == g.zombieOption )
		{
			const ZombieKindTally zt = TallyZombieKind( votes, kinds, kMaxVoters, g.zombieOption, Roll());
			g.zombieTypeVoted = zt.voted;
			g.zombieType = zt.type;
			g.zombieWhy = ZombieKindWhyName( zt.why );
			for( int k = 0; k < kZombieKinds; k++ )
				g.zombieCounts[k] = zt.counts[k];
		}
		ALERT( at_console, "TFVOTE zombie-type type=%s counts=%d,%d,%d,%d why=%s\n", g.zombieTypeVoted ? tf_zombie_type::Word( g.zombieType ) : "none", g.zombieCounts[0], g.zombieCounts[1], g.zombieCounts[2], g.zombieCounts[3], g.zombieWhy.c_str());
		// P15cz.3: Team Deathmatch or Free For All won on its total: the kind with the most votes among its voters (a voter with no kind counts for Random; a tie at random)
		g.dmTypeVoted = false;
		g.dmWhy = "none";
		g.orderVoted = false;
		g.orderWhy = "none";
		g.orderCounts[0] = g.orderCounts[1] = 0;
		const GamePlay won = r.winner >= 0 && r.winner < (int)g.plays.size() ? g.plays[r.winner] : GamePlay::Default;
		if( won == GamePlay::TeamDeathmatch || won == GamePlay::FreeForAll )
		{
			const int row = RowOfPlay( g.rows, r.winner );
			if( row >= 0 )
			{
				const KindTally kt = TallyKindRow( g.rows.row[row], votes, kinds, kMaxVoters, (int)tf_deathmatch_type::DeathmatchType::Random, Roll());
				g.dmTypeVoted = kt.voted;
				g.dmType = (tf_deathmatch_type::DeathmatchType)kt.kind;
				g.dmWhy = KindWhyName( kt.why );
				for( int k = 0; k < kDeathmatchKinds; k++ )
					g.dmCounts[k] = kt.counts[k];
			}
			ALERT( at_console, "TFVOTE deathmatch-type play=%s type=%s counts=%d,%d,%d why=%s\n", won == GamePlay::TeamDeathmatch ? "tdm" : "ffa", g.dmTypeVoted ? tf_deathmatch_type::Word( g.dmType ) : "none", g.dmCounts[0], g.dmCounts[1], g.dmCounts[2], g.dmWhy.c_str());
			// P15dc.2 (D2.8): the weapon order among the voters of that play, only when the voted kind is Gun game or Random (a voted Default hands no order)
			const int orow = OrderRowOfPlay( g.rows, r.winner );
			if( g.dmTypeVoted && orow >= 0 && ( g.dmType == tf_deathmatch_type::DeathmatchType::GunGame || g.dmType == tf_deathmatch_type::DeathmatchType::Random ))
			{
				const OrderTally ot = TallyOrderRow( g.rows, orow, votes, kinds, orders, kMaxVoters, Roll());
				g.orderVoted = ot.voted;
				g.order = ot.order;
				g.orderWhy = KindWhyName( ot.why );
				for( int k = 0; k < kGunGameOrders; k++ )
					g.orderCounts[k] = ot.counts[k];
			}
			else if( g.dmTypeVoted )
				g.orderWhy = "kind-default";
			ALERT( at_console, "TFVOTE gungame-order play=%s order=%s counts=%d,%d why=%s\n", won == GamePlay::TeamDeathmatch ? "tdm" : "ffa", g.orderVoted ? tf_gungame_order::Word( g.order ) : "none", g.orderCounts[0], g.orderCounts[1], g.orderWhy.c_str());
		}
	}
}

void EnterMap( float now )
{
	Close( 0, Stage::Play, g.early[0] ? "all-voted" : "time" );
	g.playKinds = false;	// the kind tiles go with the Play stage
	g.winnerPlay = g.winner >= 0 && g.winner < (int)g.plays.size() ? g.plays[g.winner] : g.current;
	std::vector<std::string> maps = PickMaps( g.winnerPlay, g.installed, STRING( gpGlobals->mapname ), (unsigned)RANDOM_LONG( 0, 0x7fffffff ));
	g.options = maps;
	g.context = WinnerPlayLabel();	// P15cr.5, P15cz.3: "Zombie (Survivor)" / "Team Deathmatch (Gun game)" after a vote with a kind
	g.winner = -1;
	ClearVotes();
	// P15cd.1: current=shown when the map just played (it fits the winning game play) is the first option, absent when it does not suit the game play
	std::string curLower = STRING( gpGlobals->mapname ), firstLower = maps.empty() ? "" : maps[0];
	for( char &c : curLower ) c = (char)tolower( (unsigned char)c );
	for( char &c : firstLower ) c = (char)tolower( (unsigned char)c );
	ALERT( at_console, "TFVOTE stage=map options=%s seconds=%.0f current=%s\n", Names( g.options ).c_str(), g.tl.mapEnd - now, !firstLower.empty() && firstLower == curLower ? "shown" : "absent" );
	Broadcast( Stage::Map, now, true );
}

// the map stage is over (the Team, Weather or Show stage follows): the winning map
void FinishMap( void )
{
	Close( 1, Stage::Map, g.early[1] ? "all-voted" : "time" );
	g.winnerMap = g.winner >= 0 && g.winner < (int)g.options.size() ? g.options[g.winner] : "";
}

// P15cn.1: the fourth stage: Rebel, Special Force or Random, only when the next map is played with teams. The map stage has just closed; the walk always passes here
void EnterTeam( float now )
{
	FinishMap();
	// the mode of the next match: the winning game play's setting (the current setting when the play did not change: a classic match that votes Default stays classic)
	const char *setting = g.winnerPlay != g.current ? tf_create_server::ModeSetting( tf_create_server::ModeFor( g.winnerPlay )) : tf_mode::Setting();
	g.nextRes = tf_game_mode::Resolve( setting, g.winnerMap.c_str(), true, true );
	g.teamGhost = g.nextRes.ghost;
	if( !tf_team_vote::StageApplies( g.nextRes ))
	{
		SkipStage( g.tl, Stage::Team );
		ALERT( at_console, "TFVOTE stage=team skipped why=no-teams mode=%s\n", tf_game_mode::Name( g.nextRes.mode ));
		return;
	}
	g.teamRan = true;
	g.options.clear();
	for( int p = 1; p <= tf_team_vote::kOptions; p++ )
		g.options.push_back( tf_team_vote::OptionLabel( (tf_team_vote::Pick)p, g.teamGhost ));
	g.context = TeamContext( g.winnerMap, g.winnerPlay );
	g.winner = -1;
	ClearVotes();
	ALERT( at_console, "TFVOTE stage=team map=%s play=%s mode=%s options=%s seconds=%.0f\n", g.winnerMap.c_str(), tf_create_server::GamePlayName( g.winnerPlay ), tf_game_mode::Name( g.nextRes.mode ), Names( g.options ).c_str(), g.tl.teamEnd - now );
	Broadcast( Stage::Team, now, true );
}

// P15cn.2: place every connected human from the picks and the bots connected now (tf_team_vote::Decide) and log it
void DecideTeams( void )
{
	int bots = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && IsBot( p ))
			bots++;
	}
	tf_bot::TeamArg arg = tf_bot::TeamArg::Auto;
	if( !tf_bot::ParseTeamArg( CVAR_GET_STRING( "tf_bot_join_team" ), arg ))
		arg = tf_bot::TeamArg::Auto;
	const tf_team_vote::BotForce force = tf_team_vote::FromBotTeamArg( (int)arg );
	const char *forceName = force == tf_team_vote::BotForce::Rebel ? "rebel" : ( force == tf_team_vote::BotForce::SpecialForce ? "sf" : "any" );
	g.teamDecision = tf_team_vote::Decide( g.teamVoters, bots, force, (unsigned)RANDOM_LONG( 0, 0x7fffffff ));
	const tf_team_vote::Decision &d = g.teamDecision;
	ALERT( at_console, "TFTEAMVOTE decide humans=%d bots=%d force=%s rebels=%d sf=%d botsRebel=%d botsSf=%d moved=%d unbalanced=%d\n", (int)d.humans.size(), bots, forceName, d.rebels, d.specialForce, d.botsRebel, d.botsSf, d.moved, d.unbalanced ? 1 : 0 );
	for( const tf_team_vote::Placement &p : d.humans )
		ALERT( at_console, "TFTEAMVOTE place player=%d userid=%d pick=%s team=%s why=%s\n", p.slot, p.userId, tf_team_vote::PickLogName( p.pick ), p.team == tf_teams::Team::Rebel ? "rebel" : "sf", tf_team_vote::WhyLogName( p.why ));
}

// the Team stage is over (the Weather or the Show stage follows): log each connected human's final pick, keep them for the placement
void FinishTeam( void )
{
	if( !g.teamRan || g.teamFinished )
		return;
	g.teamFinished = true;
	ALERT( at_console, "TFVOTE close stage=team why=%s\n", g.early[EarlyIndex( Stage::Team )] ? "all-voted" : "time" );
	g.teamVoters.clear();
	int counts[tf_team_vote::kOptions] = {};
	for( int i = 1; i <= gpGlobals->maxClients && i <= kMaxVoters; i++ )
	{
		if( !IsHuman( i ))
			continue;
		tf_team_vote::Voter v = { i, GETPLAYERUSERID( INDEXENT( i )), tf_team_vote::PickFromOption( g.votes[i] + 1 ), g.teamOrder[i], tf_team_vote_server::IdentityOf( (CBasePlayer *)UTIL_PlayerByIndex( i )) };
		if( g.votes[i] < 0 || g.votes[i] >= tf_team_vote::kOptions )
			v.pick = tf_team_vote::Pick::None, v.order = 0;
		else
			counts[g.votes[i]]++;
		g.teamVoters.push_back( v );
		ALERT( at_console, "TFVOTE team player=%d userid=%d pick=%s order=%u\n", v.slot, v.userId, tf_team_vote::PickLogName( v.pick ), v.order );
	}
	ALERT( at_console, "TFVOTE result stage=team counts=%d,%d,%d\n", counts[0], counts[1], counts[2] );
	DecideTeams();
}

std::vector<std::string> WeatherLabels( void )
{
	std::vector<std::string> o;
	for( tf_weather_choice::HostTime t : g.wc.times )
		o.push_back( tf_weather_choice::Label( t ));
	for( tf_weather_choice::HostKind k : g.wc.kinds )
		o.push_back( tf_weather_choice::Label( k ));
	return o;
}

// P15ck.9: the third stage: Time of day and Weather, each with Random, for the winning game play and the winning map
void EnterWeather( float now )
{
	FinishTeam();
	const tf_weather_choice::Bans bans = tf_weather_server::BansFor( g.winnerMap.c_str());
	g.wc = WeatherOptions( g.winnerPlay, bans );
	g.options = WeatherLabels();
	g.context = WeatherContext( g.winnerMap, (int)g.wc.times.size());
	g.winner = -1;
	ClearVotes();
	g.weatherOptions = true;
	std::string times, kinds;
	for( size_t i = 0; i < g.wc.times.size(); i++ )
		times += ( i ? "," : "" ) + std::string( tf_weather_choice::SettingWord( g.wc.times[i] ));
	for( size_t i = 0; i < g.wc.kinds.size(); i++ )
		kinds += ( i ? "," : "" ) + std::string( tf_weather_choice::SettingWord( g.wc.kinds[i] ));
	ALERT( at_console, "TFVOTE stage=weather map=%s play=%s times=%s kinds=%s seconds=%.0f\n", g.winnerMap.c_str(), tf_create_server::GamePlayName( g.winnerPlay ), times.c_str(), kinds.c_str(), g.tl.weatherEnd - now );
	Broadcast( Stage::Weather, now, true );
}

// the Weather stage is over: the two rows are tallied separately; the result is the one-shot value the next map load reads (tf_weather_vote)
void FinishWeather( void )
{
	int tv[kMaxVoters], kv[kMaxVoters];
	for( int i = 0; i < kMaxVoters; i++ )
	{
		const bool human = IsHuman( i + 1 );
		tv[i] = human ? g.votes[i + 1] : -1;
		kv[i] = human ? g.kindVotes[i + 1] : -1;
	}
	int counts[kMaxStageOptions] = {};
	Counts( counts );
	const WeatherTally r = TallyWeather( g.wc, tv, kv, kMaxVoters, Roll(), Roll());
	const int t = (int)g.wc.times.size();
	std::string tc, kc;
	for( int i = 0; i < t; i++ )
		tc += ( i ? "," : "" ) + std::to_string( counts[i] );
	for( int i = 0; i < (int)g.wc.kinds.size(); i++ )
		kc += ( i ? "," : "" ) + std::to_string( counts[t + i] );
	char vote[48];
	tf_weather_choice::FormatVote( r.time, r.kind, vote, sizeof( vote ));
	g.weatherVote = vote;
	g.weatherWhy[0] = WeatherWhyName( r.whyTime );
	g.weatherWhy[1] = WeatherWhyName( r.whyKind );
	ALERT( at_console, "TFVOTE close stage=weather why=%s\n", g.early[EarlyIndex( Stage::Weather )] ? "all-voted" : "time" );
	ALERT( at_console, "TFVOTE weather row=time time=%s kind=%s why=%s counts=%s\n", tf_weather_choice::SettingWord( r.time ), tf_weather_choice::SettingWord( r.kind ), WeatherWhyName( r.whyTime ), tc.c_str());
	ALERT( at_console, "TFVOTE weather row=kind time=%s kind=%s why=%s counts=%s\n", tf_weather_choice::SettingWord( r.time ), tf_weather_choice::SettingWord( r.kind ), WeatherWhyName( r.whyKind ), kc.c_str());
	// the Show stage shows the map and the weather together
	g.options = { g.winnerMap };
	g.context = WeatherShowContext( g.winnerMap, tf_weather_choice::Label( r.time ), tf_weather_choice::Label( r.kind ));
	if( !VotedKindLabel().empty())
		g.context = WithPlayLabel( g.context, VotedKindLabel());	// P15cr.5, P15cz.3
	g.winner = 0;
	g.weatherOptions = false;
	ClearVotes();
}

void EnterShow( float now )
{
	FinishTeam();	// no-op when the Weather stage already closed it, or when the Team stage did not run
	if( g.weatherStage )
		FinishWeather();
	else
	{
		// the winning choices: the map alone (the Team stage, when it ran, and the map stage are closed)
		g.options.clear();
		if( !g.winnerMap.empty())
			g.options.push_back( g.winnerMap );
		g.context = WinnerPlayLabel();	// P15cr.5, P15cz.3
		g.winner = g.options.empty() ? -1 : 0;
		ClearVotes();
	}
	ALERT( at_console, "TFVOTE stage=show options=%s seconds=%.0f\n", g.winnerMap.c_str(), g.tl.showEnd - now );
	Broadcast( Stage::Show, now, true );
}

}

void RegisterCvars( void )
{
	CVAR_REGISTER( &tf_map_vote_cvar );
}

void Reset( void )
{
	g = State();
	ClearVotes();
	for( int i = 0; i <= kMaxVoters; i++ )
		g.gone[i] = false;
}

bool Running( void )
{
	return g.running;
}

bool Begin( float now, float holdUntil )
{
	Reset();
	if( CVAR_GET_FLOAT( "tf_map_vote" ) == 0.0f )
	{
		ALERT( at_console, "TFVOTE skip why=off\n" );
		return false;
	}
	int humans = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i <= kMaxVoters; i++ )
		if( IsHuman( i ))
			humans++;
	if( humans == 0 )
	{
		ALERT( at_console, "TFVOTE skip why=no-human\n" );
		return false;
	}
	g.installed = InstalledMaps();
	g.plays = PlayOptions( g.installed );
	if( g.plays.empty())
	{
		ALERT( at_console, "TFVOTE skip why=no-option\n" );
		return false;
	}
	g.current = CurrentPlay( tf_mode::Setting());
	// P15ck.9: the host's weather Off means no Weather stage (a vote can never switch the weather on again); a server with a bot only never gets here
	g.weatherStage = !tf_weather_server::HostWeatherOff();
	if( !g.weatherStage )
		ALERT( at_console, "TFVOTE stage=weather skipped why=off\n" );
	// P15cn.1: the Team stage window is always built (the winning game play is not known yet); EnterTeam skips it when the next map has no teams
	g.tl = MakeTimeline( now, holdUntil, g.weatherStage, true );
	g.running = true;
	g.stage = Stage::None;
	ALERT( at_console, "TFVOTE begin humans=%d plays=%s maps=%d current=%s resultEnd=%.1f\n", humans, Names( PlayNames()).c_str(), (int)g.installed.size(),
		tf_create_server::GamePlayName( g.current ), ResultEnd( g.tl ));
	return true;
}

FrameResult Frame( float now, Outcome &out )
{
	if( !g.running )
		return FrameResult::Finished;
#ifdef TF_DEV_TESTS
	// tf_test_mapvote freeze: the play, team and weather stages do not run down (a late joiner needs time to load); release lets it go on
	if( g_devFreeze && ( g.stage == Stage::Play || g.stage == Stage::Team || g.stage == Stage::Weather ))
	{
		const float d = now - g_devLastNow;
		g.tl.playEnd += d;
		g.tl.mapEnd += d;
		g.tl.teamEnd += d;
		g.tl.weatherEnd += d;
		g.tl.showEnd += d;
	}
	g_devLastNow = now;
#endif
	// an early close: every human has voted
	if( IsVoteStage( g.stage ) && now < StageEnd( g.stage ))
	{
		int voted = 0;
		const int humans = CountHumans( &voted );
		const float end = StageEnd( g.stage );
		const float e = EarlyClose( end, now, humans, voted );
		if( e < end )
		{
			CloseStage( g.tl, g.stage, e );
			g.early[EarlyIndex( g.stage )] = true;
			Broadcast( g.stage, now, false );	// the new end
		}
	}
	// the walk recomputes the stage on every step: EnterTeam may take the Team window out of the timeline
	for( ;; )
	{
		if( Order( g.stage ) >= Order( StageAt( g.tl, now )))
			break;
		g.stage = NextStage( g.stage );
		if( g.stage == Stage::Weather && !g.weatherStage )
			continue;	// no weather stage on this timeline
		switch( g.stage )
		{
		case Stage::Play: EnterPlay( now ); break;
		case Stage::Map: EnterMap( now ); break;
		case Stage::Team: EnterTeam( now ); break;
		case Stage::Weather: EnterWeather( now ); break;
		case Stage::Show: EnterShow( now ); break;
		default: break;
		}
	}
	const Stage cur = StageAt( g.tl, now );
	if( IsScreenStage( g.stage ) && ( ( g.dirty && now >= g.lastSend + kSendGap ) || now >= g.lastSend + kRefreshGap ))
		Broadcast( g.stage, now, false );
	if( cur != Stage::Finished )
		return FrameResult::Running;
	out.map = g.winnerMap;
	out.setMode = g.winnerPlay != g.current;
	out.tfMode = tf_create_server::ModeSetting( tf_create_server::ModeFor( g.winnerPlay ));
	out.weatherVote = g.weatherStage ? g.weatherVote : "";
	out.zombieTypeVote = ( g.zombieTypeVoted && g.winnerPlay == GamePlay::Zombie ) ? tf_zombie_type::Word( g.zombieType ) : "";	// P15cr.5
	out.gungameOrderVote = ( g.orderVoted && g.dmTypeVoted && ( g.winnerPlay == GamePlay::TeamDeathmatch || g.winnerPlay == GamePlay::FreeForAll )) ? tf_gungame_order::Word( g.order ) : "";	// P15dc.2
	out.deathmatchTypeVote = ( g.dmTypeVoted && ( g.winnerPlay == GamePlay::TeamDeathmatch || g.winnerPlay == GamePlay::FreeForAll )) ? tf_deathmatch_type::Word( g.dmType ) : "";	// P15cz.3
	out.teamPlan = tf_team_vote_server::Plan();
	if( g.teamRan && g.teamFinished )
	{
		out.teamPlan.map = g.winnerMap;
		out.teamPlan.ghost = g.teamGhost;
		for( const tf_team_vote::Placement &p : g.teamDecision.humans )
		{
			// a human who left after the stage closed is not planned for (his place is not reserved)
			CBasePlayer *pl = ( p.slot >= 1 && p.slot <= gpGlobals->maxClients ) ? (CBasePlayer *)UTIL_PlayerByIndex( p.slot ) : nullptr;
			const bool here = pl && pl->IsPlayer() && !IsBot( pl ) && FBitSet( pl->pev->flags, FL_CLIENT ) && tf_team_vote_server::IdentityOf( pl ) == p.id;
			if( !here )
			{
				ALERT( at_console, "TFTEAMVOTE place player=%d userid=%d gone before the level change\n", p.slot, p.userId );
				continue;
			}
			out.teamPlan.entries.push_back( { p.slot, p.userId, p.id, p.team, p.why, p.pick, false, false } );
		}
	}
	ALERT( at_console, "TFVOTE finished map=%s play=%s weather=\"%s\"\n", out.map.c_str(), tf_create_server::GamePlayName( g.winnerPlay ), out.weatherVote.c_str());
	g.running = false;
	return FrameResult::Finished;
}

// one vote (the command and the test build share it); true = counted
bool TryVote( CBasePlayer *pl, int option )
{
	const int idx = pl ? ENTINDEX( pl->edict()) : 0;
	const bool open = g.running && IsVoteStage( g.stage ) && gpGlobals->time < StageEnd( g.stage );
	const char *why = nullptr;
	if( !pl || IsBot( pl ))
		why = "bot";
	else if( !open )
		why = "closed";
	else if( option < 1 || option > (int)g.options.size() || idx < 1 || idx > kMaxVoters )
		why = "range";
	else if( g.stage == Stage::Play && g.playKinds && option > (int)g.plays.size() && option - (int)g.plays.size() - 1 >= TotalKinds( g.rows ))
	{
		// P15dc.2 (D2.5): an order pick is accepted only in the order row of the voter's play pick and while his kind pick there is Gun game or Random
		const int pos = option - (int)g.plays.size() - 1;
		if( OrderRowOfPos( g.rows, pos ) < 0 || OrderRowOfPos( g.rows, pos ) != OrderRowOfPlay( g.rows, g.votes[idx] ) || !OrderRowShown( g.plays[g.votes[idx]], KindInRowOf( g.rows, g.votes[idx], g.kindVotes[idx] )))
			why = "no-order-row";
	}
	else if( g.stage == Stage::Play && g.playKinds && option > (int)g.plays.size() && RowOfKind( g.rows, option - (int)g.plays.size() - 1 ) != RowOfPlay( g.rows, g.votes[idx] ))
		why = RowOfKind( g.rows, option - (int)g.plays.size() - 1 ) >= 0 && g.rows.row[RowOfKind( g.rows, option - (int)g.plays.size() - 1 )].playOption == g.zombieOption ? "no-zombie" : "no-kind-row";	// P15cr.5, P15cz.3: a kind pick is accepted only while this voter's play pick is the play of that kind row
	if( why )
	{
		ALERT( at_console, "TFVOTE refuse player=%d why=%s\n", idx, why );
		return false;
	}
	if( g.stage == Stage::Weather )
	{
		// one pick per row; a new pick replaces the old one in that row only
		const int t = (int)g.wc.times.size();
		if( option <= t )
			g.votes[idx] = option - 1;
		else
			g.kindVotes[idx] = option - t - 1;
	}
	else if( g.stage == Stage::Play && g.playKinds )
	{
		// P15cr.5, P15cz.3: n <= the play count is the play pick (moving to another play clears a kind pick that is not in its row), above it the kind pick
		const int plays = (int)g.plays.size();
		if( option <= plays )
		{
			g.votes[idx] = option - 1;
			if( RowOfKind( g.rows, g.kindVotes[idx] ) != RowOfPlay( g.rows, g.votes[idx] ))
				g.kindVotes[idx] = -1;
		}
		else if( option - plays - 1 >= TotalKinds( g.rows ))
			g.orderVotes[idx] = option - plays - 1;	// P15dc.2: an order pick
		else
			g.kindVotes[idx] = option - plays - 1;
		// P15dc.2 (D2.5): the order pick goes when the play moved away from its row or the kind is no longer Gun game or Random (a change between those two keeps it)
		if( g.orderVotes[idx] >= 0 && ( OrderRowOfPos( g.rows, g.orderVotes[idx] ) != OrderRowOfPlay( g.rows, g.votes[idx] )
			|| !OrderRowShown( g.plays[g.votes[idx]], KindInRowOf( g.rows, g.votes[idx], g.kindVotes[idx] ))))
			g.orderVotes[idx] = -1;
	}
	else
		g.votes[idx] = option - 1;
	g.dirty = true;
	if( g.stage == Stage::Team )
	{
		g.teamOrder[idx] = ++g.voteSeq;	// the order of the last pick ("voted last", P15cn.2)
		ALERT( at_console, "TFVOTE vote player=%d stage=%s option=%d order=%u\n", idx, StageName( g.stage ), option, g.teamOrder[idx] );
		return true;
	}
	ALERT( at_console, "TFVOTE vote player=%d stage=%s option=%d\n", idx, StageName( g.stage ), option );
	return true;
}

bool ClientCommand( CBasePlayer *pl, const char *cmd )
{
	if( !cmd || strcmp( cmd, "tf_vote" ))
		return false;
	TryVote( pl, CMD_ARGC() > 1 ? atoi( CMD_ARGV( 1 )) : 0 );
	return true;
}

void SendState( CBasePlayer *pl )
{
	if( !pl )
		return;
	const int idx = ENTINDEX( pl->edict());
	if( idx >= 1 && idx <= kMaxVoters )
		g.gone[idx] = false;	// a new client in a slot that was left during the vote
	if( !g.running || !IsScreenStage( g.stage ))
		return;
	ALERT( at_console, "TFVOTE state player=%d stage=%s\n", idx, StageName( g.stage ));
	SendTo( pl, g.stage, gpGlobals->time, true );
}

void OnDisconnect( CBasePlayer *pl )
{
	if( !pl )
		return;
	const int idx = ENTINDEX( pl->edict());
	if( idx < 1 || idx > kMaxVoters )
		return;
	g.gone[idx] = true;
	if( g.votes[idx] >= 0 || g.kindVotes[idx] >= 0 || g.orderVotes[idx] >= 0 )
	{
		g.votes[idx] = g.kindVotes[idx] = g.orderVotes[idx] = -1;
		g.teamOrder[idx] = 0;
		g.dirty = true;
	}
}

#ifdef TF_DEV_TESTS
namespace
{
int g_pass, g_fail;
float g_endAfter = -1.0f, g_connectAt = -1.0f;	// tf_test_mapvote on_connect

void Report( const char *stage, bool ok, const char *what )
{
	ALERT( at_console, "TFMAPVOTETEST %s: %s %s\n", stage, ok ? "ok" : "FAIL", what );
	( ok ? g_pass : g_fail )++;
}

void Cmd_Test_f( void )
{
	const char *a = CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : "";
	if( !strcmp( a, "start" ))
	{
		if( g_pGameRules && g_pGameRules->IsMultiplayer() && !g_fGameOver )
			g_pGameRules->EndMultiplayerGame();
		else
			Report( "start", false, "needs a running multiplayer match" );
	}
	else if( !strcmp( a, "on_connect" ))
	{
		g_endAfter = CMD_ARGC() > 2 ? (float)atof( CMD_ARGV( 2 )) : 5.0f;
		g_connectAt = -1.0f;
		ALERT( at_console, "TFMAPVOTETEST on_connect armed after=%.1f\n", g_endAfter );
	}
	else if( !strcmp( a, "freeze" ) || !strcmp( a, "release" ))
	{
		g_devFreeze = !strcmp( a, "freeze" );
		ALERT( at_console, "TFMAPVOTETEST %s\n", a );
	}
	else if( !strcmp( a, "vote" ))
	{
		const bool ok = TryVote( (CBasePlayer *)UTIL_PlayerByIndex( 1 ), CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 0 );
		Report( "vote", ok, "the host votes" );
	}
	else if( !strcmp( a, "vote_as" ))
	{
		// tf_test_mapvote vote_as <slot> <n>: any connected human votes (a listen server with a second client)
		const int slot = CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 0;
		const bool ok = TryVote( (CBasePlayer *)UTIL_PlayerByIndex( slot ), CMD_ARGC() > 3 ? atoi( CMD_ARGV( 3 )) : 0 );
		Report( "vote_as", ok, UTIL_VarArgs( "player %d votes", slot ));
	}
	else if( !strcmp( a, "your_team" ))
	{
		// tf_test_mapvote your_team <label|none>: the team line of the Show screen (P15cn.2 will decide it; this only shows the screen)
		g_devYourTeam = ( CMD_ARGC() > 2 && strcmp( CMD_ARGV( 2 ), "none" )) ? CMD_ARGV( 2 ) : "";
		if( g_devYourTeam == "ghost" ) g_devYourTeam = "Ghosts (Rebel)";
		if( g_devYourTeam == "sf" ) g_devYourTeam = "Special Force";
		ALERT( at_console, "TFMAPVOTETEST your_team=\"%s\"\n", g_devYourTeam.c_str());
	}
	else if( !strcmp( a, "check" ) && CMD_ARGC() > 4 && !strcmp( CMD_ARGV( 2 ), "team" ))
	{
		// tf_test_mapvote check team <slot> <none|rebel|sf|random>: the pick recorded when the Team stage closed
		const int slot = atoi( CMD_ARGV( 3 ));
		const char *want = CMD_ARGV( 4 );
		const char *got = "absent";
		unsigned order = 0;
		for( const tf_team_vote::Voter &v : g.teamVoters )
			if( v.slot == slot )
			{
				got = tf_team_vote::PickLogName( v.pick );
				order = v.order;
			}
		Report( "team", !strcmp( got, want ), UTIL_VarArgs( "slot=%d expected=%s got=%s order=%u ran=%d", slot, want, got, order, g.teamRan ? 1 : 0 ));
	}
	else if( !strcmp( a, "check" ) && CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "weather" ))
	{
		// tf_test_mapvote check weather <time word> <kind word>: the one-shot value the last vote handed to the next map ("" = no weather stage ran: pass "none none")
		const std::string want = CMD_ARGC() > 4 ? std::string( CMD_ARGV( 3 )) + " " + CMD_ARGV( 4 ) : "";
		const bool none = want == "none none";
		Report( "weather", none ? g.weatherVote.empty() : g.weatherVote == want, UTIL_VarArgs( "expected=%s got=\"%s\" whyTime=%s whyKind=%s", want.c_str(), g.weatherVote.c_str(), g.weatherWhy[0].c_str(), g.weatherWhy[1].c_str()));
	}
	else if( !strcmp( a, "check" ) && CMD_ARGC() > 3 && !strcmp( CMD_ARGV( 2 ), "zombie" ))
	{
		// tf_test_mapvote check zombie <classic|survivor|mix|none>: the Zombie type the last vote handed to the next map ("none" = no type voted)
		const std::string want = CMD_ARGV( 3 );
		const std::string got = ( g.zombieTypeVoted && g.winnerPlay == GamePlay::Zombie ) ? tf_zombie_type::Word( g.zombieType ) : "none";
		Report( "zombie", got == want, UTIL_VarArgs( "expected=%s got=%s why=%s counts=%d,%d,%d,%d", want.c_str(), got.c_str(), g.zombieWhy.c_str(), g.zombieCounts[0], g.zombieCounts[1], g.zombieCounts[2], g.zombieCounts[3] ));
	}
	else if( !strcmp( a, "check" ) && CMD_ARGC() > 3 && !strcmp( CMD_ARGV( 2 ), "deathmatch" ))
	{
		// tf_test_mapvote check deathmatch <default|gungame|random|none>: the Team Deathmatch / Free For All kind the last vote handed to the next map ("none" = no kind voted)
		const std::string want = CMD_ARGV( 3 );
		const std::string got = ( g.dmTypeVoted && ( g.winnerPlay == GamePlay::TeamDeathmatch || g.winnerPlay == GamePlay::FreeForAll )) ? tf_deathmatch_type::Word( g.dmType ) : "none";
		Report( "deathmatch", got == want, UTIL_VarArgs( "expected=%s got=%s why=%s counts=%d,%d,%d", want.c_str(), got.c_str(), g.dmWhy.c_str(), g.dmCounts[0], g.dmCounts[1], g.dmCounts[2] ));
	}
	else if( !strcmp( a, "dm-kind" ))
	{
		// P15cz.3 scripted voters: the Team Deathmatch / Free For All kind tally, the rows, the contexts and the labels on made-up picks (a five-play list: Default 0, TDM 1, FFA 2, Ghost 3, Zombie 4)
		const std::vector<GamePlay> plays = { GamePlay::Default, GamePlay::TeamDeathmatch, GamePlay::FreeForAll, GamePlay::Ghost, GamePlay::Zombie };
		const PlayRows rows = MakePlayRows( plays );
		Report( "dm-kind", rows.n == 3 && rows.row[0].playOption == 4 && rows.row[0].firstKind == 0 && rows.row[1].playOption == 1 && rows.row[1].firstKind == 4 && rows.row[2].playOption == 2 && rows.row[2].firstKind == 7, "the rows are Zombie (4 kinds), Team Deathmatch (3), Free For All (3) at kind positions 0, 4, 7" );
		int pv[2] = { 1, 1 }, kv[2] = { 5, -1 };	// TDM + Gun game, TDM with no kind (= Random)
		KindTally t = TallyKindRow( rows.row[1], pv, kv, 2, 2, 0.0f );
		Report( "dm-kind", t.voted && t.why == KindWhy::TieRandom && t.kind == 1, "Gun game / Random tie, roll 0.0 -> Gun game" );
		t = TallyKindRow( rows.row[1], pv, kv, 2, 2, 0.99f );
		Report( "dm-kind", t.voted && t.why == KindWhy::TieRandom && t.kind == 2, "Gun game / Random tie, roll 0.99 -> Random" );
		kv[1] = 5;
		t = TallyKindRow( rows.row[1], pv, kv, 2, 2, 0.5f );
		Report( "dm-kind", t.voted && t.why == KindWhy::Votes && t.kind == 1 && t.counts[1] == 2, "2 Gun game -> Gun game" );
		Report( "dm-early", !PlayVoterDone( 1, -1, rows ) && PlayVoterDone( 1, 5, rows ) && !PlayVoterDone( 1, 8, rows ) && PlayVoterDone( 0, -1, rows ) && !PlayVoterDone( -1, -1, rows ) && !PlayVoterDone( 4, -1, rows ) && PlayVoterDone( 4, 2, rows ), "a TDM voter with no kind has not voted; a kind in his row, or a play with no row, has" );
		PlayRows back; std::string name;
		const std::vector<std::string> opts = { "Default", "Team Deathmatch", "Free For All", "Ghost", "Zombie", "Classic", "Survivor", "Nemesis", "Mix", "Default", "Gun game", "Random", "Default", "Gun game", "Random", "Sequential", "Random", "Sequential", "Random" };
		Report( "dm-kind", PlayContext( "Default", rows ) == "Default|5|4:4,1:3,2:3|1:2,2:2" && ParsePlayRows( PlayContext( "Default", rows ), 19, opts, name, back ) && name == "Default" && back.n == 3 && back.row[2].firstKind == 7 && RowOfKind( back, 8 ) == 2, "the Play context round trip" );
		Report( "dm-kind", PlayKindLabel( GamePlay::TeamDeathmatch, 1 ) == "Team Deathmatch (Gun game)" && PlayKindLabel( GamePlay::FreeForAll, 2 ) == "Free For All (Random)" && PlayKindLabel( GamePlay::Zombie, 1 ) == "Zombie (Survivor)" && PlayKindLabel( GamePlay::Ghost, 0 ).empty(), "the result labels" );
	}
	else if( !strcmp( a, "check" ) && CMD_ARGC() > 3 && !strcmp( CMD_ARGV( 2 ), "order" ))
	{
		// tf_test_mapvote check order <sequential|random|none>: the weapon order the last vote handed to the next map ("none" = no order voted)
		const std::string want = CMD_ARGV( 3 );
		const std::string got = ( g.orderVoted && g.dmTypeVoted && ( g.winnerPlay == GamePlay::TeamDeathmatch || g.winnerPlay == GamePlay::FreeForAll )) ? tf_gungame_order::Word( g.order ) : "none";
		Report( "order", got == want, UTIL_VarArgs( "expected=%s got=%s why=%s counts=%d,%d", want.c_str(), got.c_str(), g.orderWhy.c_str(), g.orderCounts[0], g.orderCounts[1] ));
	}
	else if( !strcmp( a, "gg-order" ))
	{
		// P15dc.2 scripted voters (a five-play list: Default 0, TDM 1, FFA 2, Ghost 3, Zombie 4; kind tiles 0-9, order tiles 10-13): the order tally, the early-close rule, the wire packing and the labels
		const std::vector<GamePlay> plays = { GamePlay::Default, GamePlay::TeamDeathmatch, GamePlay::FreeForAll, GamePlay::Ghost, GamePlay::Zombie };
		const PlayRows rows = MakePlayRows( plays );
		Report( "gg-order", rows.orderN == 2 && rows.order[0].playOption == 1 && rows.order[0].firstKind == 10 && rows.order[1].playOption == 2 && rows.order[1].firstKind == 12 && TotalKinds( rows ) == 10, "order rows: TDM 1:2 at tile 10, FFA 2:2 at tile 12" );
		int pv[4] = { 1, 1, 1, 1 }, kv[4] = { 5, 6, -1, 4 }, ov[4] = { 10, 10, 11, -1 };	// TDM: Gun game + Sequential, Random + Sequential, no kind + Random, Default (ignored)
		OrderTally t = TallyOrderRow( rows, 0, pv, kv, ov, 4, 0.5f );
		Report( "gg-order", t.voted && t.why == KindWhy::Votes && t.order == tf_gungame_order::Order::Sequential && t.counts[0] == 2 && t.counts[1] == 1, "2 Sequential vs 1 Random (the no-kind voter counts, the Default voter does not)" );
		kv[3] = 5;	// the fourth voter is a Gun game voter with no order: counts Random
		t = TallyOrderRow( rows, 0, pv, kv, ov, 4, 0.5f );
		Report( "gg-order", t.voted && t.why == KindWhy::TieRandom && t.counts[0] == 2 && t.counts[1] == 2, "a Gun game voter with no order counts Random: 2 / 2 tie" );
		t = TallyOrderRow( rows, 0, pv, kv, ov, 4, 0.0f );
		const OrderTally t2 = TallyOrderRow( rows, 0, pv, kv, ov, 4, 0.99f );
		Report( "gg-order", t.order == tf_gungame_order::Order::Sequential && t2.order == tf_gungame_order::Order::Random, "the tie is broken by the roll" );
		t = TallyOrderRow( rows, 1, pv, kv, ov, 4, 0.5f );
		Report( "gg-order", !t.voted && t.why == KindWhy::None, "no Free For All voter: the host's setting" );
		Report( "gg-order-early", !PlayVoterDone( 1, 5, -1, rows ) && PlayVoterDone( 1, 5, 10, rows ) && PlayVoterDone( 1, 4, -1, rows ) && !PlayVoterDone( 1, 5, 12, rows ) && PlayVoterDone( 0, -1, -1, rows ) && PlayVoterDone( 4, 1, -1, rows ), "a Gun game voter needs an order in his row; a Default kind, another play, a Zombie kind need none" );
		int p, k, o;
		UnpackPlayVote( PackPlayVote( 5, 4, 2 ), p, k, o );
		Report( "gg-order", p == 5 && k == 4 && o == 2 && PackPlayVote( 9, 0, 0 ) == 0, "the Play vote byte round trip, a play above 7 packs as none" );
		Report( "gg-order", PlayKindOrderLabel( GamePlay::TeamDeathmatch, 1, 0 ) == "Team Deathmatch (Gun game, Sequential)" && PlayKindOrderLabel( GamePlay::FreeForAll, 2, 0 ) == "Free For All (Random, Sequential order)" && PlayKindOrderLabel( GamePlay::FreeForAll, 2, 1 ) == "Free For All (Random, Random order)" && PlayKindOrderLabel( GamePlay::TeamDeathmatch, 0, 1 ) == "Team Deathmatch (Default)" && PlayKindOrderLabel( GamePlay::TeamDeathmatch, 1, -1 ) == "Team Deathmatch (Gun game)", "the result labels" );
		std::string lab, ctx = SplitPlayLabel( WithPlayLabel( "de_dust2|Dusk|Rain", PlayKindOrderLabel( GamePlay::FreeForAll, 2, 0 )), lab );
		Report( "gg-order", lab == "Free For All (Random, Sequential order)" && ctx == "de_dust2|Dusk|Rain", "SplitPlayLabel recognises the order labels" );
	}
	else if( !strcmp( a, "dm-zombie-both" ))
	{
		// P15cz.3: a Zombie voter with Survivor and a TDM voter with Gun game in the same stage: each row tallies its own voters
		const std::vector<GamePlay> plays = { GamePlay::Default, GamePlay::TeamDeathmatch, GamePlay::FreeForAll, GamePlay::Ghost, GamePlay::Zombie };
		const PlayRows rows = MakePlayRows( plays );
		int pv[2] = { 4, 1 }, kv[2] = { 1, 5 };
		const ZombieKindTally zt = TallyZombieKind( pv, kv, 2, 4, 0.5f );
		const KindTally dt = TallyKindRow( rows.row[1], pv, kv, 2, 2, 0.5f );
		Report( "dm-zombie-both", zt.voted && zt.type == tf_zombie_type::ZombieType::Survivor && dt.voted && dt.kind == 1, "Zombie row: Survivor; Team Deathmatch row: Gun game" );
		Report( "dm-zombie-both", PlayVoterDone( 4, 1, rows ) && PlayVoterDone( 1, 5, rows ) && !PlayVoterDone( 1, 1, rows ) && !PlayVoterDone( 4, 5, rows ), "a kind pick counts only inside its own row" );
	}
	else if( !strcmp( a, "dm-worst" ))
	{
		// P15cz.3 (D3.6), P15dc.2 (D2.6): the largest Play stage message fits the 256 byte send buffer
		const std::vector<GamePlay> plays = { GamePlay::Default, GamePlay::TeamDeathmatch, GamePlay::FreeForAll, GamePlay::Ghost, GamePlay::Zombie };
		const PlayRows rows = MakePlayRows( plays );
		std::vector<std::string> o;
		for( GamePlay p : plays ) o.push_back( tf_create_server::GamePlayName( p ));
		for( int r = 0; r < rows.n; r++ )
			for( int k = 0; k < rows.row[r].kindCount; k++ ) o.push_back( PlayKindName( plays[rows.row[r].playOption], k ));
		for( int r = 0; r < rows.orderN; r++ )
			for( int k = 0; k < rows.order[r].kindCount; k++ ) o.push_back( tf_gungame_order::Label( (tf_gungame_order::Order)k ));
		const std::string ctx = PlayContext( "Team Deathmatch", rows );
		int counts[kMaxPlayStageOptions] = {};
		unsigned char buf[kMaxMessageBytes];
		const int len = Encode( Stage::Play, 5.0f, 0, 0, counts, (int)o.size(), &ctx, &o, buf, (int)sizeof( buf ));
		Report( "dm-worst", (int)o.size() == kMaxPlayStageOptions && len > 0 && len <= kMaxMessageBytes, UTIL_VarArgs( "options=%d bytes=%d (limit %d)", (int)o.size(), len, kMaxMessageBytes ));
	}
	else if( !strcmp( a, "zombie-kind" ))
	{
		// P15cr.5 scripted voters (bots never vote, and a listen server has one human): the kind tally, the early-close rule and the Play context on made-up picks
		const int z = 4;	// the Zombie option of a five-play list
		int pv[3] = { z, z, 1 }, kv[3] = { 1, -1, -1 };	// Zombie + Survivor, Zombie without a kind (= Mix), Team Deathmatch
		ZombieKindTally t = TallyZombieKind( pv, kv, 3, z, 0.0f );
		Report( "zombie-kind", t.voted && t.why == ZombieKindWhy::TieRandom && t.type == tf_zombie_type::ZombieType::Survivor, "Survivor / Mix tie, roll 0.0 -> Survivor" );
		t = TallyZombieKind( pv, kv, 3, z, 0.99f );
		Report( "zombie-kind", t.voted && t.why == ZombieKindWhy::TieRandom && t.type == tf_zombie_type::ZombieType::Mix, "Survivor / Mix tie, roll 0.99 -> Mix" );
		kv[1] = 1;
		t = TallyZombieKind( pv, kv, 3, z, 0.5f );
		Report( "zombie-kind", t.voted && t.why == ZombieKindWhy::Votes && t.type == tf_zombie_type::ZombieType::Survivor && t.counts[1] == 2, "2 Survivor -> Survivor, the non-Zombie voter ignored" );
		t = TallyZombieKind( pv, kv, 1, 3, 0.5f );
		Report( "zombie-kind", !t.voted && t.why == ZombieKindWhy::None, "no Zombie voter -> no type" );
		Report( "zombie-early", !PlayVoterDone( z, -1, z ) && PlayVoterDone( z, 0, z ) && PlayVoterDone( 1, -1, z ) && !PlayVoterDone( -1, -1, z ), "Zombie without a kind has not voted; with a kind or another play he has" );
		{
			// P15cs.5: a Nemesis pick (kind index 2) wins with its votes; Nemesis + Mix tie at random; the tolerant kind count
			int pn[3] = { z, z, z }, kn[3] = { 2, 2, 3 };
			t = TallyZombieKind( pn, kn, 3, z, 0.5f );
			Report( "zombie-kind", t.voted && t.why == ZombieKindWhy::Votes && t.type == tf_zombie_type::ZombieType::Nemesis && t.counts[2] == 2, "2 Nemesis + 1 Mix -> Nemesis" );
			Report( "zombie-nemesis", PlayLabel( GamePlay::Zombie, true, t.type ) == "Zombie (Nemesis)", "the result reads Zombie (Nemesis)" );
			Report( "zombie-kind", PlayKindCount( 5, 9 ) == 4 && PlayKindCount( 5, 8 ) == 3 && PlayKindCount( 5, 10 ) == 0 && PlayKindCount( 5, 5 ) == 0, "PlayKindCount: 3 and 4 kinds accepted, 0 and 5 not" );
		}
		std::string name; int count = 0;
		Report( "zombie-kind", ParsePlayContext( PlayContext( "Zombie", 5 ), name, count ) && name == "Zombie" && count == 5 && ParsePlayContext( "Default", name, count ) && count == -1, "the Play context round trip and the old format" );
	}
	else if( !strcmp( a, "zombie-mix-thirds" ))
	{
		// P15cs.5: 60 Mix rolls (the server's RANDOM_FLOAT, as NextRoundKind rolls) reach all three kinds
		int n[3] = { 0, 0, 0 };
		for( int i = 0; i < 60; i++ )
			n[(int)tf_zombie_type::RoundKindFor( tf_zombie_type::ZombieType::Mix, RANDOM_FLOAT( 0.0f, 1.0f ))]++;
		Report( "zombie-mix-thirds", n[0] > 0 && n[1] > 0 && n[2] > 0, UTIL_VarArgs( "classic=%d survivor=%d nemesis=%d", n[0], n[1], n[2] ));
	}
	else if( !strcmp( a, "options" ))
	{
		// tf_test_mapvote options <default|tdm|ffa|ghost|zombie> <map>: the Weather rows offered for that game play and map (the map's bans from the data file)
		const GamePlay p = CurrentPlay( CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "" );
		const std::string map = CMD_ARGC() > 3 ? CMD_ARGV( 3 ) : STRING( gpGlobals->mapname );
		const tf_weather_choice::Bans b = tf_weather_server::BansFor( map.c_str());
		const WeatherChoices c = WeatherOptions( p, b );
		std::string t, k;
		for( size_t i = 0; i < c.times.size(); i++ ) t += ( i ? "," : "" ) + std::string( tf_weather_choice::SettingWord( c.times[i] ));
		for( size_t i = 0; i < c.kinds.size(); i++ ) k += ( i ? "," : "" ) + std::string( tf_weather_choice::SettingWord( c.kinds[i] ));
		ALERT( at_console, "TFMAPVOTETEST options play=%s map=%s bans=%d%d%d%d times=%s kinds=%s\n", tf_create_server::GamePlayName( p ), map.c_str(), b.rain, b.snow, b.fog, b.storm, t.c_str(), k.c_str());
	}
	else if( !strcmp( a, "timeline" ))
	{
		// the stage order with and without the weather and the team stage, walked the way Frame walks it (a stage with no window is skipped)
		for( int w = 0; w < 4; w++ )
		{
			const bool weather = ( w & 1 ) != 0, team = w >= 2;
			const Timeline t = MakeTimeline( 100.0f, 0.0f, weather, team );
			std::string seq;
			Stage s = Stage::None;
			for( float now = 99.0f; now < 160.0f; now += 0.5f )
			{
				const Stage cur = StageAt( t, now );
				while( Order( s ) < Order( cur ))
				{
					s = NextStage( s );
					if( s == Stage::Team && !team )
						continue;
					if( s == Stage::Weather && !weather )
						continue;
					seq += std::string( seq.empty() ? "" : ">" ) + StageName( s );
				}
			}
			static const char *wants[4] = { "result>play>map>show>finished", "result>play>map>weather>show>finished", "result>play>map>team>show>finished", "result>play>map>team>weather>show>finished" };
			static const float ends[4] = { 129.0f, 139.0f, 139.0f, 149.0f };
			Report( "timeline", seq == wants[w] && fabsf( t.showEnd - ends[w] ) < 0.01f, UTIL_VarArgs( "weather=%d team=%d order=%s showEnd=%.1f", weather ? 1 : 0, team ? 1 : 0, seq.c_str(), t.showEnd ));
		}
	}
	else if( !strcmp( a, "check" ))
	{
		const int slot = ( CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "map" )) ? 1 : 0;
		const char *want = CMD_ARGC() > 3 ? CMD_ARGV( 3 ) : "";
		Report( slot ? "map" : "play", !stricmp( g.result[slot].c_str(), want ), UTIL_VarArgs( "expected=%s got=%s why=%s", want, g.result[slot].c_str(), g.resultWhy[slot].c_str()));
	}
	else if( !strcmp( a, "ties" ))
	{
		int v1[4] = { 0, 1, -1, -1 };
		TallyResult r = Tally( v1, 4, 3, 1, 0.0f );
		Report( "ties", r.winner == 1 && r.why == TallyWhy::TieCurrent, "tie with the current option keeps it" );
		r = Tally( v1, 4, 3, -1, 0.99f );
		Report( "ties", r.winner == 1 && r.why == TallyWhy::TieRandom, "tie without the current option, roll 0.99" );
		r = Tally( v1, 0, 3, -1, 0.0f );
		Report( "ties", r.why == TallyWhy::NoneRandom && r.winner == 0, "no votes, stage 2" );
		r = Tally( v1, 0, 3, 2, 0.5f );
		Report( "ties", r.why == TallyWhy::NoneCurrent && r.winner == 2, "no votes, stage 1 keeps the current play" );
	}
	else if( !strcmp( a, "status" ))
	{
		std::string picks;
		for( const tf_team_vote::Voter &v : g.teamVoters )
			picks += ( picks.empty() ? "" : "," ) + std::to_string( v.slot ) + ":" + tf_team_vote::PickLogName( v.pick ) + "#" + std::to_string( v.order );
		ALERT( at_console, "TFMAPVOTETEST status running=%d stage=%s options=%s play=%s map=%s weather=\"%s\" team=%d picks=%s zombieType=%s deathmatchType=%s order=%s\n", g.running ? 1 : 0, StageName( g.stage ), Names( g.options ).c_str(), g.result[0].c_str(), g.result[1].c_str(), g.weatherVote.c_str(), g.teamRan ? 1 : 0, picks.c_str(), g.zombieTypeVoted ? tf_zombie_type::Word( g.zombieType ) : "none", g.dmTypeVoted ? tf_deathmatch_type::Word( g.dmType ) : "none", g.orderVoted ? tf_gungame_order::Word( g.order ) : "none" );
	}
	else
		ALERT( at_console, "tf_test_mapvote <start|on_connect s|freeze|release|vote n|vote_as slot n|your_team label|check play|map winner|check team slot pick|check weather t k|options p m|timeline|ties|status>\n" );
	ALERT( at_console, "TFMAPVOTETEST summary passed=%d failed=%d\n", g_pass, g_fail );
}

void Cmd_BotsVote_f( void )
{
	const int option = CMD_ARGC() > 1 ? atoi( CMD_ARGV( 1 )) : 1;
	int tried = 0, accepted = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || !IsBot( p ))
			continue;
		tried++;
		if( TryVote( p, option ))
			accepted++;
	}
	Report( "bots", accepted == 0, UTIL_VarArgs( "bots tried=%d option=%d accepted=%d", tried, option, accepted ));
}
}

void DevOnConnect( edict_s *ent )
{
	if( g_endAfter < 0.0f || g_connectAt >= 0.0f || !ent || FBitSet( ent->v.flags, FL_FAKECLIENT ) || ENTINDEX( ent ) <= 1 )
		return;
	g_connectAt = gpGlobals->time;
	ALERT( at_console, "TFMAPVOTETEST on_connect player=%d at=%.1f\n", ENTINDEX( ent ), g_connectAt );
}

void DevFrame( void )
{
	if( g_endAfter < 0.0f || g_connectAt < 0.0f || gpGlobals->time < g_connectAt + g_endAfter )
		return;
	g_endAfter = g_connectAt = -1.0f;
	if( g_pGameRules && g_pGameRules->IsMultiplayer() && !g_fGameOver )
		g_pGameRules->EndMultiplayerGame();
}

void RegisterDevCommands( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_mapvote", Cmd_Test_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_mapvote_bots_vote", Cmd_BotsVote_f );
}
#endif
}
