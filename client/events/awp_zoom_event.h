/*
awp_zoom_event.h - Tactical Force P11o: the AWP zoom click (events/awpzoom.sc)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "base_game_event.h"

class CAWPZoomEvent : public CBaseGameEvent
{
public:
	CAWPZoomEvent(event_args_t *args);
	~CAWPZoomEvent() = default;

	void Execute();
};
