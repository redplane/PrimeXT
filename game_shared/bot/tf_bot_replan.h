/*
tf_bot_replan.h - Tactical Force (bot-roam-loop-fix): when a bot may search a path again (engine-free)
A bot that walks to a point asks for a path to the waypoint node nearest to the point. When that node is the one under the bot (the target stands in the same
node cell, a crowd at one waypoint) the path has one node: it ends at once and the bot goes nowhere, the walk reports "arrived", and the next frame searches the
same one-node path again (about 12 000 searches in a 4 minute Zombie match on de_dust2_cz, bots idle in a crowd at nodes 191 and 255). The rule: a goal that is the
node under the bot is not searched, the bot walks straight at the point; the same goal is not searched again within kMinReplanS.
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_bot
{
constexpr float kMinReplanS = 0.5f;		// s: the same goal node is not searched again sooner than this (the bot walks straight at the point meanwhile)

enum class WalkPlan : unsigned char { Search = 0, Straight };

// A walk to a point whose goal node is `goal`, the node under the bot being `from` (-1 = none). lastGoal / lastAt: the goal of the previous search and its time
// (lastGoal -1 = none). Straight: no search, walk straight at the point.
WalkPlan PlanForWalk( int from, int goal, int lastGoal, float lastAt, float now );
// A roam goal is never the node under the bot (a roam to where it stands is a one-node path that ends at once).
bool RoamGoalOk( int goal, int from );
}
