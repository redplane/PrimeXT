/*
tf_bot_vip.cpp - Tactical Force P15ba.6: the VIP-round decision (see tf_bot_vip.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_vip.h"
#include "tf_bot_mission.h"

namespace tf_bot
{
const char *RoleName( Role r )
{
	static const char *const names[] = { "none", "carry", "rush", "fetch", "escort", "guard", "escape", "defend", "hunt", "defuse", "cover", "search", "vip-escape", "drop-guard", "rescue", "lead", "guard-hostages", "hunt-rescue", "hold-zone", "attack", "ambush", "guard-rescue" };
	const int i = (int)r;
	return i >= 0 && i < (int)( sizeof( names ) / sizeof( names[0] )) ? names[i] : "?";
}

VipOrder DecideVip( const MissionFacts &f, const VipSelf &s )
{
	const VipOrder none = { Role::None, TaskId::Normal, 0.0f, VipOrder::Goal::None };
	if( !f.vipRound || f.phase != Phase::Live || !s.alive )
		return none;
	if( s.isVip )
	{
		if( !s.hasZone )
			return none;
		const float desire = s.duelLong ? kVipRunOnDesire : ( s.enemyNear ? kVipFightDesire : kCarryRunDesire );
		const VipOrder o = { Role::VipEscape, TaskId::MoveToPosition, desire, VipOrder::Goal::Zone };
		return o;
	}
	if( !f.vipAlive || f.vipEnt <= 0 )
		return none;
	if( s.team == Team::SpecialForce )
	{
		if( !s.hasZone )
			return none;
		VipOrder o = { Role::Escort, TaskId::MoveToPosition, 0.0f, VipOrder::Goal::VipRoute };
		if( s.rusher || s.vipStillFor >= kVipStillTime )
		{
			o.role = Role::Guard;
			o.goal = VipOrder::Goal::Zone;
		}
		else if( s.distToVip > kVipEscortFar )
			o.goal = VipOrder::Goal::Vip;
		return o;
	}
	if( s.team == Team::Rebel )
	{
		if( s.guardZone >= 0 && s.hasZone )
		{
			// P15bb.4 D5: a guard dealt to one escape zone walks there and holds it (the order is a walk; the bot stays at the zone)
			VipOrder g = { Role::Guard, TaskId::MoveToPosition, 0.0f, VipOrder::Goal::Zone };
			g.zone = s.guardZone;
			return g;
		}
		const VipOrder o = { Role::Hunt, TaskId::HuntEnemy, 0.0f, VipOrder::Goal::None };
		return o;
	}
	return none;
}
}
