/*
tf_bot_tasks.h - Tactical Force P15o phase B: the task stack with desires (engine-free)
Portions ported from SyPB (CCNHsK-Dev), Project SyPB/SyPB_BOT/source/basecode.cpp (PushTask, TaskComplete, RemoveCertainTask, CheckTasksPriorities) @4c364fb.
SyPB is GPL-3.0 (repository) with MIT notices (files): Copyright (c) 2003-2023, by HsK-Dev Blog; Copyright (c) 2003-2009, by Yet Another POD-Bot
Development Team. MIT notice: see licenses/NOTICE.txt.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_types.h"

namespace tf_bot
{
struct Task { TaskId id; float desire; int data; float until; bool canContinue; };

class TaskStack
{
public:
	static constexpr int kMax = 8;
	void Reset( void );
	// Replaces the same id. A task that cannot continue and has a lower desire than the new one is dropped (SyPB: an interrupted task that cannot resume).
	void Push( const Task &t );
	void Complete( void );				// pops the current (highest desire) task
	void Remove( TaskId id );
	const Task &Current( void ) const;	// Normal (desire 10) when empty
	bool Has( TaskId id ) const;
	int Count( void ) const { return m_n; }
	static float DefaultDesire( TaskId id );	// design 6.2
	static Task Make( TaskId id, int data = 0, float until = 0.0f, bool canContinue = true );

private:
	Task m_t[kMax] = {};
	int m_n = 0;
};
}
