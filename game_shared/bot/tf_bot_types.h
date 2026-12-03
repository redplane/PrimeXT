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
enum class TaskId : unsigned char { Normal = 0, Pause, MoveToPosition, PickupItem, Camp, PlantBomb, DefuseBomb, FightEnemy, HuntEnemy, SeekCover, EscapeFromBomb, DestroyBreakable, Count };
// P15o phase B: where a piece of knowledge came from (design 5.1)
enum class KnowSource : unsigned char { Seen = 0, LastSeen, Radar, Heard, Hit, Bomb, Team };
enum class BombKind : unsigned char { None = 0, Carried, Dropped, Planted };
using Vec3 = tf_nav::Vec3;
}
