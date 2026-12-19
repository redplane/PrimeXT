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
#include "aug_fire_event.h"
#include "ar10_fire_event.h"
#include "mp7_fire_event.h"
#include "p90_fire_event.h"
#include "dragunov_fire_event.h"
#include "coltpython_fire_event.h"
#include "awp_fire_event.h"
#include "scope_zoom_event.h"
#include "m3_fire_event.h"
#include "xm1014_fire_event.h"
#include "serbu_fire_event.h"
#include "glock18_fire_event.h"
#include "ak47_fire_event.h"
#include "mac10_fire_event.h"
#include "sg552_fire_event.h"
#include "mp5_fire_event.h"
#include "tmp_fire_event.h"
#include "ump45_fire_event.h"
#include "deagle_fire_event.h"
#include "fiveseven_fire_event.h"
#include "berettam9_fire_event.h"
#include "p228_fire_event.h"
#include "galil_fire_event.h"
#include "m4a1_fire_event.h"
#include "scout_fire_event.h"
#include "firemode_event.h"
#include "game_event_utils.h"
#include "tf_killcam.h"
#include "tf_killcam_client.h"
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
	RegisterXM1014Events();
	RegisterSerbuEvents();
	RegisterGlock18Events();
	RegisterDeagleEvents();
	RegisterFiveSevenEvents();
	RegisterBerettaM9Events();
	RegisterP228Events();
	RegisterGalilEvents();
	RegisterAK47Events();
	RegisterMac10Events();
	RegisterSG552Events();
	RegisterMP5Events();
	RegisterTMPEvents();
	RegisterUMP45Events();
	RegisterM4A1Events();
	RegisterScoutEvents();
	RegisterFamasG2Events();
	RegisterAugA3Events();
	RegisterAR10Events();
	RegisterMP7Events();
	RegisterP90Events();
	RegisterDragunovEvents();
	RegisterFireModeEvents();
	RegisterScopeEvents();
}

void CGameEventManager::RegisterColtPythonEvents()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("coltpython"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CColtPythonFireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterFamasG2Events()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("famasg2"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CFamasG2FireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterAugA3Events()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("aug"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CAugA3FireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterAR10Events()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("ar10"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CAR10FireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterMP7Events()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("mp7"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CMP7FireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterP90Events()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("p90"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CP90FireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterDragunovEvents()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("dragunov"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CDragunovFireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterHKUSPEvents()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("hkusp"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CHKUSPFireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterAWPEvents()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("awp"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CAWPFireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterScopeEvents()
{
	// P12q: the zoom click of every scoped weapon (iparam1 = weapon id, the sound comes from its tf_scope row)
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("scopezoom"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CScopeZoomEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterM3Events()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("m3"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CM3FireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterXM1014Events()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("xm1014"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CXM1014FireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterSerbuEvents()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("serbu"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CSerbuFireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterGlock18Events()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("glock18"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CGlock18FireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterDeagleEvents()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("deagle"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CDeagleFireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterFiveSevenEvents()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("fiveseven"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CFiveSevenFireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterBerettaM9Events()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("berettam9"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CBerettaM9FireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterP228Events()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("p228"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CP228FireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterGalilEvents()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("galil"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CGalilFireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterAK47Events()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("ak47"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CAK47FireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterMac10Events()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("mac10"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CMac10FireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterSG552Events()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("sg552"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CSG552FireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterMP5Events()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("mp5"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CMP5FireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterTMPEvents()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("tmp"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CTMPFireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterUMP45Events()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("ump45"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CUMP45FireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterM4A1Events()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("m4a1"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CM4A1FireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterScoutEvents()
{
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("scout"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CScoutFireEvent event(args);
		event.Execute();
	});
}

void CGameEventManager::RegisterFireModeEvents()
{
	// P12o: the switch_fire_mode click, shared by every weapon
	gEngfuncs.pfnHookEvent(TF_WEAPON_EVENT("firemode"), [](event_args_s *args) {
		if( tf_killcam_client::DropLiveEvent()) return;	// P15ca.18.3: a killcam shows only the past
		CFireModeEvent event(args);
		event.Execute();
	});
}
