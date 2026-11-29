/*
firemode_event.h - Tactical Force P12o: the click of a firing mode change (events/firemode.sc)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "base_game_event.h"

class CFireModeEvent : public CBaseGameEvent
{
public:
	CFireModeEvent(event_args_t *args);
	~CFireModeEvent() = default;

	void Execute();
};
