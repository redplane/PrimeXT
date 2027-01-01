/*
tf_bot_gungame_run.cpp - Tactical Force P15cz.4 (G18, D-GG6): a bot in the knife stage of a Gun game match rushes its nearest reachable enemy

GunGameStep (10 Hz, after BrainDecide): while the bot's standing (player in Free For All, team in Team Deathmatch) is at limit - 1 it hunts the server position of the nearest
reachable living enemy (not spawn-protected), refreshed every half second; the cover, camp and pick-up tasks are removed while it runs. The approach and the strafe are in
MeleeFightStep, the attack is task 85's tf_bot_melee (the slash, or a stab that kills in one hit). Nothing bot-specific otherwise: the rolls, the knife stage and the
pick-up refusals are the shared Gun game rules of tasks 77 and 78.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "gamerules.h"
#include "gamerules/tf_mode.h"
#include "tf_gungame_server.h"
#include "nav/tf_nav_world.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_gungame.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

using namespace tf_bot;

void CTfBot::GunGameStep( CBasePlayer *pl, float now )
{
	if( !tf_gungame_server::MatchOn() || !pl->IsAlive() || !tf_gungame_server::KnifeStage( pl ))
	{
		if( m_ggRush )
		{
			m_ggRush = false;
			m_ggTarget = -1;
		}
		return;
	}
	if( !m_ggRush )
	{
		m_ggRush = true;
		m_ggTarget = -1;
		m_ggNextPick = 0.0f;
	}
	// a knife fighter does not hide, camp or look for a weapon
	m_tasks.Remove( TaskId::SeekCover );
	m_tasks.Remove( TaskId::Camp );
	m_tasks.Remove( TaskId::PickupItem );
#ifdef TF_DEV_TESTS
	if( m_ggTarget > 0 && now >= m_ggProgAt )
	{
		m_ggProgAt = now + 1.0f;
		CBasePlayer *pt = (CBasePlayer *)UTIL_PlayerByIndex( m_ggTarget );
		ALERT( at_console, "TFBOTGG rush-step bot=%d target=%d dist=%.0f task=%s\n", m_index, m_ggTarget, pt ? ( pt->pev->origin - pl->pev->origin ).Length() : -1.0f, TaskName());
	}
#endif
	if( now < m_ggNextPick )
		return;
	m_ggNextPick = now + kRushRetargetS;

	// the living enemies (FFA every other player, TDM the other team), not spawn-protected; the route is measured for the nearest few by straight line
	struct Nearby { int ent; float straight; };
	Nearby nearby[32];
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients && n < 32; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || p == pl || !p->IsPlayer() || !p->IsAlive() || p->pev->takedamage == DAMAGE_NO )
			continue;
		if( g_pGameRules && g_pGameRules->PlayerRelationship( pl, p ) == GR_TEAMMATE )
			continue;
		if( g_pGameRules && g_pGameRules->Mode() && g_pGameRules->Mode()->IsSpawnProtected( p ))
			continue;
		nearby[n++] = Nearby{ i, ( p->pev->origin - pl->pev->origin ).Length() };
	}
	for( int i = 1; i < n; i++ )
		for( int j = i; j > 0 && nearby[j].straight < nearby[j - 1].straight; j-- )
		{
			const Nearby t = nearby[j];
			nearby[j] = nearby[j - 1];
			nearby[j - 1] = t;
		}
	RushCand cand[8];
	int m = 0;
	for( int i = 0; i < n && m < 8; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( nearby[i].ent );
		const float route = PathCostTo( pl, p->pev->origin );
		cand[m++] = RushCand{ nearby[i].ent, route, nearby[i].straight, route < kRushRouteCap };
	}
	const int pick = PickRushTarget( cand, m );
	if( pick < 0 )
	{
		if( m_ggTarget >= 0 && now >= m_ggLogAt )
		{
			m_ggLogAt = now + 1.0f;
			ALERT( at_console, "TFBOTGG rush bot=%d target=%d route=0 why=lost\n", m_index, m_ggTarget );
		}
		m_ggTarget = -1;
		return;
	}
	float routeU = 0.0f;
	for( int i = 0; i < m; i++ )
		if( cand[i].ent == pick )
			routeU = cand[i].reachable ? cand[i].routeU : -1.0f;
	if( pick != m_ggTarget && now >= m_ggLogAt )
	{
		m_ggLogAt = now + 1.0f;
		ALERT( at_console, "TFBOTGG rush bot=%d target=%d route=%.0f why=%s\n", m_index, pick, routeU, m_ggTarget < 0 ? "enter" : "retarget" );
	}
	m_ggTarget = pick;

	// hunt his current server position (no sight needed: the rush follows the Server source); a bot already fighting him keeps the fight
	CBasePlayer *tp = (CBasePlayer *)UTIL_PlayerByIndex( pick );
	if( !tp )
		return;
	if(( tp->pev->origin - m_huntPos ).Length() > 96.0f )
		m_follower.Clear();
	m_huntPos = tp->pev->origin;
	m_huntEnt = pick;
	m_huntUntil = now + 2.0f;
	if( !m_tasks.Has( TaskId::FightEnemy ) && !m_tasks.Has( TaskId::HuntEnemy ))
		m_tasks.Push( TaskStack::Make( TaskId::HuntEnemy ));
}
