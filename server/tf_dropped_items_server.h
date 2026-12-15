/*
tf_dropped_items_server.h - dropped items are bounded (Tactical Force P15bd.1): the server side of game_shared/tf_dropped_items.h
Every dropped weapon lies in its own weaponbox; OnDropped stamps the box and enforces the cap of 128 and the low-edict backstop.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#ifndef TF_DROPPED_ITEMS_SERVER_H
#define TF_DROPPED_ITEMS_SERVER_H

#include "tf_dropped_items.h"

class CWeaponBox;

namespace tf_dropped_server
{
void OnDropped( CWeaponBox *box );                               // stamp, cap, backstop; null or FL_KILLME -> nothing
void StartFrame( void );                                         // backstop once per kBackstopPeriod; test build: the census per kCensusPeriod
bool Remove( CWeaponBox *box, tf_dropped_items::Reason why );    // false when skipped (null or already FL_KILLME)
void LogRemoval( CWeaponBox *box, tf_dropped_items::Reason why );
int  CountDropped( void );                                       // boxes for which Counts() is true
tf_dropped_items::ItemFacts FactsFor( CWeaponBox *box );
bool DropperIsVip( edict_t *owner );                             // the dropper (box owner) is the current VIP
#ifdef TF_DEV_TESTS
void Census( const char *why );                                  // the TFEDICTS line
void DevBackstopNow( void );                                     // run the backstop check now
void DevForceUsed( int used );                                   // the next backstop checks read this instead of NUMBER_OF_ENTITIES (-1 = off)
void DevVipStandIn( edict_t *pent );                             // the dropper counted as the VIP (null = off)
int  DevBackstopFired( void );                                   // how many backstop events fired since the map start
void RegisterCommands( void );                                   // tf_dev_edicts
#endif
}

#endif
