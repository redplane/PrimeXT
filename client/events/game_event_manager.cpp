/*
game_event_manager.cpp - class that responsible for registering game events handlers
Copyright (C) 2024 SNMetamorph

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/


#include "game_event_manager.h"
#include "hud.h"
#include "utils.h"
#include "event_api.h"
#include "event_args.h"
#include "hkusp_fire_event.h"
#include "famasg2_fire_event.h"
#include "coltpython_fire_event.h"
#include "awp_fire_event.h"
#include "awp_zoom_event.h"
#include "m3_fire_event.h"
#include "firemode_event.h"
#include "game_event_utils.h"
#include "weapons/tf_weapon_assets.h"

// P11a: every Half-Life weapon fire event handler was removed with the weapons. Tactical Force weapons
// (P11c onwards) register their events here, one RegisterXxxEvents() per weapon.
CGameEventManager::CGameEventManager()
{
	GameEventUtils::RegisterTracerCvars();	// P11e
	RegisterHKUSPEvents();
	RegisterColtPythonEvents();
	RegisterAWPEvents();
	RegisterM3Events();
	RegisterFamasG2Events();
	RegisterFireModeEvents();
}

void CGameEventManager::RegisterColtPythonEvents()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("coltpython"), [](event_args_s *args) {
		CColtPythonFireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterFamasG2Events()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("famasg2"), [](event_args_s *args) {
		CFamasG2FireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterHKUSPEvents()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("hkusp"), [](event_args_s *args) {
		CHKUSPFireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterAWPEvents()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("awp"), [](event_args_s *args) {
		CAWPFireEvent event(args);
		event.Execute();
	});
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("awpzoom"), [](event_args_s *args) {
		CAWPZoomEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterM3Events()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("m3"), [](event_args_s *args) {
		CM3FireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterFireModeEvents()
{
	// P12o: the switch_fire_mode click, shared by every weapon
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("firemode"), [](event_args_s *args) {
		CFireModeEvent event(args);
		event.Execute();
	});
}
