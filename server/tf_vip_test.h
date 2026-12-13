/*
tf_vip_test.h - Tactical Force P15ba.1: the VIP test commands (test build only; empty in the real game)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

class CBasePlayer;

namespace tf_vip_test
{
void Think( void );	// the zone beams of tf_dev_vip_draw 1 (test build)
void Register( void );	// tf_test_vip status|zone|start, tf_dev_vip_draw (test build)
bool IsEquipStage( const char *what );	// P15ba.3: kit, armour, drop, pickup, give, change, switch, throw, next (test build)
bool RunEquipStage( const char *what, CBasePlayer *vip, int formerIdx );	// true = handled (prints the TFVIPTEST line)
void ThinkEquip( void );
bool IsBanStage( const char *what );	// P15ba.4: ban, banspawn, banpickup, banbot (test build; they work in every mode: the expectation is what the active mode bans)
void RunBanStage( const char *what );
}
