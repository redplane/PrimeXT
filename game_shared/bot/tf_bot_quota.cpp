/*
tf_bot_quota.cpp - Tactical Force P15o: the bot quota decision (see tf_bot_quota.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_quota.h"

namespace tf_bot
{
namespace
{
int Keep( const QuotaInput &in ) { return in.keepSlot < 0 ? 0 : ( in.keepSlot > 4 ? 4 : in.keepSlot ); }
}

int FreeSlots( const QuotaInput &in )
{
	if( in.maxPlayers <= 1 || !in.multiplayerRules )
		return 0;
	const int f = in.maxPlayers - Keep( in ) - in.humans - in.bots;
	return f < 0 ? 0 : f;
}

int Wanted( const QuotaInput &in )
{
	if( in.maxPlayers <= 1 || !in.multiplayerRules )
		return 0;
	int w = in.mode == QuotaMode::Fill ? in.quota - in.humans : in.quota;
	if( w < 0 )
		w = 0;
	const int cap = in.maxPlayers - Keep( in ) - in.humans;
	if( w > cap )
		w = cap < 0 ? 0 : cap;
	return w;
}

QuotaStep Decide( const QuotaInput &in )
{
	QuotaStep s = { 0, 0, 0 };
	if( in.maxPlayers <= 1 || !in.multiplayerRules )
		return s;
	const int want = Wanted( in );
	if( want > in.bots )
	{
		const int free = FreeSlots( in );
		s.add = want - in.bots < free ? want - in.bots : free;
	}
	else if( want < in.bots )
	{
		s.remove = in.bots - want;
		if( in.teams )
			{
				// P15ca.16: the team with more players (humans counted) loses the bot, so a human joining a side keeps the teams even; a tie keeps the bot-count rule
				if( in.playersRebel + in.playersSf > 0 && in.playersRebel != in.playersSf )
					s.removeTeam = in.playersRebel > in.playersSf ? 1 : 2;
				else
					s.removeTeam = in.botsRebel > in.botsSf ? 1 : ( in.botsSf > in.botsRebel ? 2 : 0 );
			}
	}
	return s;
}
}
