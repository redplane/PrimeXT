/*
game_event_manager.h - class that responsible for registering game events handlers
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

#pragma once

class CGameEventManager
{
public:
	CGameEventManager();
	~CGameEventManager() = default;

private:
	CGameEventManager(const CGameEventManager&) = delete;
	CGameEventManager(CGameEventManager&&) = delete;
	CGameEventManager& operator=(const CGameEventManager&) = delete;
	CGameEventManager& operator=(CGameEventManager&&) = delete;

	void RegisterHKUSPEvents();
	void RegisterColtPythonEvents();
	void RegisterAWPEvents();
	void RegisterM3Events();
	void RegisterXM1014Events();
	void RegisterSerbuEvents();
	void RegisterGlock18Events();
	void RegisterDeagleEvents();
	void RegisterFiveSevenEvents();
	void RegisterBerettaM9Events();
	void RegisterP228Events();
	void RegisterGalilEvents();
	void RegisterAK47Events();
	void RegisterMac10Events();
	void RegisterSG552Events();
	void RegisterMP5Events();
	void RegisterTMPEvents();
	void RegisterUMP45Events();
	void RegisterM4A1Events();
	void RegisterScoutEvents();
	void RegisterFamasG2Events();
	void RegisterAugA3Events();
	void RegisterAR10Events();
	void RegisterMP7Events();
	void RegisterP90Events();
	void RegisterDragunovEvents();
	void RegisterFireModeEvents();
	void RegisterScopeEvents();

};
