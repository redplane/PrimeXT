/*
tf_bot_types.h - Tactical Force P15o: the shared types of the bot modules (engine-free, compiled into both DLLs)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "nav/tf_nav_types.h"

namespace tf_bot
{
enum class Difficulty : unsigned char { Easy = 0, Normal, Hard, Expert };
enum class Personality : unsigned char { Normal = 0, Rusher, Careful };
enum class TeamArg : unsigned char { Auto = 0, Rebel, SpecialForce };	// the team a bot asks for (the numbers of the jointeam argument)
enum class QuotaMode : unsigned char { Normal = 0, Fill };
// the task ids of the design (6.2); phase A runs Normal only, the rest is declared so the numbers never change
enum class TaskId : unsigned char { Normal = 0, Pause, MoveToPosition, PickupItem, Camp, PlantBomb, DefuseBomb, FightEnemy, HuntEnemy, SeekCover, EscapeFromBomb, DestroyBreakable, Retreat, ThrowGrenade, AnswerHit, FollowShield, Count };	// P15ba.9: Retreat appended before Count; P15ba.10: ThrowGrenade; P15bb.2: AnswerHit; P15bb.7: FollowShield
// P15o phase B: where a piece of knowledge came from (design 5.1)
enum class KnowSource : unsigned char { Seen = 0, LastSeen, Radar, Heard, Hit, Bomb, Team, Server };	// Radar unused since Q-B12; Server (every enemy's position, never allows fire) appended
enum class BotClass : unsigned char { Shotgunner = 0, Rifleman, Sniper, SubMachineGunner, Count };	// P15o-D: the four bot classes (Q-B16)
enum class AmmoAction : unsigned char { None = 0, Switch, Cover, Reload, LastStand, Pickup };	// P15o-D 6.9.1 (Pickup: the human's low-ammo rule, 2026-12-03)
enum class LastSeenStop : unsigned char { None = 0, Window, Budget, Seen, Blocked, Ammo };
enum class BombKind : unsigned char { None = 0, Carried, Dropped, Planted };
using Vec3 = tf_nav::Vec3;
// P15o phase C: the mission (design 6.3). The facts are public ones (the HUD clock, the centre print): never a bomb position.
enum class Phase : unsigned char { NoMission = 0, Idle, Freeze, Live, Ended };
enum class Team : unsigned char { None = 0, Rebel, SpecialForce };	// the tf_teams::Team numbers
enum class Role : unsigned char { None = 0, Carry, Rush, Fetch, Escort, Guard, Escape, Defend, Hunt, Defuse, Cover, Search, VipEscape, DropGuard, Rescue, LeadOut, GuardHostages, HuntRescue, HoldZone, Attack, Ambush, GuardRescue };	// P15ba.6: VipEscape appended (the bot VIP walking to the escape zone); P15cf.1: DropGuard (a Special Force bot guarding a dropped C4); P15cm.6: Rescue (a Special Force bot of a hostage round going to, calling or going back for hostages), LeadOut (it leads followers to the rescue zone), GuardHostages (a Rebel bot holding a hostage group), P15cq.9: HuntRescue (a Rebel hunter chasing the Special Force leader of a rescue; P15ct.4: also the hunter's ambush on the escort route), P15ct.4: HoldZone (a Rebel holder of a rescue zone), P15cx.3: Ambush (a Rebel bot of a Default hostage round waiting in a close-range ambush on an escort route), P15cx.2: Attack (a Special Force attacker of a hostage round: it sweeps an escort route, holds the zone entrances, then hunts), P15cx.6: GuardRescue (a Special Force guard of a hostage round: it stays close to a rescuer and his hostages and covers them, H175)
struct MissionFacts
{
	bool hasMission;		// bomb defuse (false in classic: the bots only fight and roam)
	Phase phase;
	int round;
	float roundLeft;		// seconds on the round clock (Live), else 0
	int bombState;			// tf_bomb::BombState: 0 none, 1 planted, 2 defused, 3 exploded
	float bombLeft;			// seconds to the blast when planted (the HUD clock), else 0
	// P15ba.6: the VIP round facts (public ones: the scoreboard shows who the VIP is); defaults keep every existing six-value initialiser valid
	bool vipRound = false;		// a VIP assassination round (hasMission stays false: the bomb mission code is off)
	int vipEnt = 0;			// the VIP's player index, 0 = none
	bool vipAlive = false;
	// P15cm.6: the hostage rescue round facts (public ones: the HUD shows the counts); defaults keep every existing initialiser valid
	bool hostageRound = false;	// a hostage rescue round (hasMission stays false: the bomb mission code is off)
	int hostagesAlive = 0, hostagesRescued = 0;
};
}
