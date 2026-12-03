/*
tf_bot_team.h - Tactical Force P15o phase C: what the bots of a team share (the "Team" knowledge of design 5.1)
Plan site of the Rebels, Special Force roles, the searched sites, the fetcher of a dropped C4, the defusers, claimed camp nodes. Only what a human team
shares through the radar and team talk: the bomb position is never put here, a Special Force bot reads it from its own knowledge.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"

namespace tf_bot_team
{
void Update( void );				// StartFrame, before the bots run: 2 Hz
int PlanSite( void );				// the Rebel plan, -1 none yet
int CarrierIndex( void );			// the living Rebel who carries the C4 (0 none)
bool CarrierIsBot( void );
int Fetcher( void );				// entity index of the Rebel bot fetching a dropped C4 (0 none)
bool IsDefuser( int idx );
float TravelToBomb( int idx );			// seconds
int DefendSite( int idx );			// SF: the dealt site, -1 hunt
int SearchSite( int idx );			// SF: the site to search, -1 none
bool CampUsed( int node, int byIdx );
void ClaimCamp( int node, int idx );
void NoteScanned( int site, int node );		// a Special Force bot stood at a site node and looked at the site without seeing the bomb
bool BombKnown( void );				// the planted bomb is known to the Special Force team (a living SF player sees it)
}
