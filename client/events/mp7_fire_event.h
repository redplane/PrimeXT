/*
mp7_fire_event.h - Tactical Force P13b: the HK MP7 fire event (events/mp7.sc)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "base_game_event.h"
#include "matrix.h"

class CMP7FireEvent : public CBaseGameEvent
{
public:
	CMP7FireEvent(event_args_t *args);
	~CMP7FireEvent() = default;

	void Execute();

private:
	Vector GetShootDirection(const matrix3x3 &camera) const;
};
