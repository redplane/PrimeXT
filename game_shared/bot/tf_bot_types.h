/*
tf_bot_types.h - Tactical Force P15o: the shared types of the bot modules (engine-free, compiled into both DLLs)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_bot
{
enum class Difficulty : unsigned char { Easy = 0, Normal, Hard, Expert };
enum class Personality : unsigned char { Normal = 0, Rusher, Careful };
enum class TeamArg : unsigned char { Auto = 0, Rebel, SpecialForce };	// the team a bot asks for (the numbers of the jointeam argument)
enum class QuotaMode : unsigned char { Normal = 0, Fill };
// the task ids of the design (6.2); phase A runs Normal only, the rest is declared so the numbers never change
enum class TaskId : unsigned char { Normal = 0, Pause, MoveToPosition, PickupItem, Camp, PlantBomb, DefuseBomb, FightEnemy, HuntEnemy, SeekCover, EscapeFromBomb, DestroyBreakable, Count };
}
