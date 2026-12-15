/*
ump45_fire_event.h - Tactical Force P15bf.1: the UMP-45 fire event (events/ump45.sc)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "base_game_event.h"
#include "matrix.h"

class CUMP45FireEvent : public CBaseGameEvent
{
public:
	CUMP45FireEvent(event_args_t *args);
	~CUMP45FireEvent() = default;

	void Execute();

private:
	Vector GetShootDirection(const matrix3x3 &camera) const;
};
