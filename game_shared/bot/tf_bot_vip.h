/*
tf_bot_vip.h - Tactical Force P15ba.6: the VIP-round decision of a bot as one pure function (engine-free, like tf_bot_mission)
A bot VIP walks to the escape zone, Special Force bots escort him or hold the zone, Rebel bots hunt with the VIP as the favourite target.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_types.h"

namespace tf_bot
{
constexpr float kVipEscortFar = 500.0f;		// u: farther than this from the VIP, a Special Force escort walks to him
constexpr float kVipStillTime = 3.0f;		// s: a human VIP who has not moved this long: the escorts hold the zone
constexpr float kVipFightDesire = 80.0f;	// the bot VIP with an enemy within kFightFirstDist (or hit): below FightEnemy (85), so he fights first
constexpr float kVipDuelTime = 5.0f;		// s: a duel with the same enemy that lasts this long is no reason for the VIP to stand (the carrier's rule): he runs on
constexpr float kVipRunOnDesire = 92.0f;	// above FightEnemy even when hit (90): the VIP runs on past a duel that does not end
constexpr float kVipHuntMemory = 20.0f;		// s: a Rebel goes to where he last SAW the VIP for this long

struct VipSelf
{
	Team team;
	bool alive, isVip, rusher;
	float distToVip;	// Special Force only: the straight distance to the VIP
	float vipStillFor;	// seconds the human VIP has stood still (0 for a bot VIP)
	bool hasZone;		// the map has an escape route (a goal node near a func_vip_safetyzone)
	bool enemyNear = false;	// the bot VIP sees an enemy within kFightFirstDist, or was hit in the last second
	bool duelLong = false;	// the bot VIP has been dueling the same enemy for kVipDuelTime: he runs on
	int guardZone = -1;	// P15bb.4: a Rebel dealt to guard this escape zone (index), -1 = hunt as before
};
struct VipOrder
{
	Role role;
	TaskId task;
	float desire;		// 0 = the task's default
	enum class Goal : unsigned char { None = 0, Zone, Vip, VipRoute } goal;
	int zone = -1;		// P15bb.4: the zone a Rebel guard holds (goal Zone), else -1
};

// No order outside a Live VIP round, for a dead bot or (except a Rebel hunt) without a zone.
// The VIP: VipEscape / MoveToPosition / Zone, kCarryRunDesire (kVipFightDesire when an enemy is near, kVipRunOnDesire after a long duel).
// Special Force: VIP dead or none -> None; a rusher or a still human VIP -> Guard / Zone; farther than kVipEscortFar -> Escort / Vip; else Escort / VipRoute.
// Rebel: the VIP alive -> Hunt (the hunt goal is the VIP's last SEEN position when the caller has one).
VipOrder DecideVip( const MissionFacts &f, const VipSelf &s );
const char *RoleName( Role r );		// every role's log name, "vip-escape" for VipEscape
}
