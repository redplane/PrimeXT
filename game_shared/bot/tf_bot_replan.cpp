/*
tf_bot_replan.cpp - Tactical Force (bot-roam-loop-fix): see tf_bot_replan.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_replan.h"

namespace tf_bot
{
WalkPlan PlanForWalk( int from, int goal, int lastGoal, float lastAt, float now )
{
	if( goal >= 0 && goal == from )
		return WalkPlan::Straight;		// the path would be this one node: it ends at once
	if( goal >= 0 && goal == lastGoal && now >= lastAt && now - lastAt < kMinReplanS )
		return WalkPlan::Straight;		// just searched this goal: no tight re-plan loop
	return WalkPlan::Search;
}

bool RoamGoalOk( int goal, int from )
{
	return goal >= 0 && goal != from;
}
}
