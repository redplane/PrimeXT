/*
scope_zoom_event.h - Tactical Force P12q: the zoom click of every scoped weapon (events/scopezoom.sc)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "base_game_event.h"

class CScopeZoomEvent : public CBaseGameEvent
{
public:
	CScopeZoomEvent(event_args_t *args);
	~CScopeZoomEvent() = default;

	void Execute();
};
