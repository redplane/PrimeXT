/***
*
*	Copyright (c) 1996-2002, Valve LLC. All rights reserved.
*	
*	This product contains software technology licensed from Id 
*	Software, Inc. ("Id Technology").  Id Technology (c) 1996 Id Software, Inc. 
*	All Rights Reserved.
*
*   Use, distribution, and modification of this source code and/or resulting
*   object code is restricted to non-commercial enhancements to products from
*   Valve LLC.  All other use, distribution, or modification is prohibited
*   without written permission from Valve LLC.
*
****/

#ifndef GAME_H
#define GAME_H

extern void GameDLLInit( void );
extern void GameDLLShutdown( void );

extern cvar_t	displaysoundlist;

// multiplayer server rules
extern cvar_t	fraglimit;
extern cvar_t	timelimit;
extern cvar_t	falldamage;
extern cvar_t	weaponstay;
#ifdef TF_DEV_TESTS
extern cvar_t	tf_dev_speed_log;	// real speeds (test build): 1 = TFSPEEDLOG lines with the measured 2D speed
extern cvar_t	tf_dev_rof_force;	// P15x (test build): non-zero = the RPM every new pick gets (clamped into the weapon range), 0 = random
extern cvar_t	tf_dev_model_pad;	// P13n: number of placeholder models precached before the weapons (smoke only)
#endif
extern cvar_t	tf_hl_allow;		// P11l: restorable Half-Life groups that may spawn again
extern cvar_t	tf_weapon_staytime;	// P11d
extern cvar_t	tf_item_push_on;		// P13o: 0 disables the shot push of weapons lying on the ground
extern cvar_t	tf_item_push_scale;	// P13o: push speed in u/s per damage point (0..10)
extern cvar_t	tf_item_push_maxspeed;	// P13o: cap on the push and on the item horizontal speed (u/s, 0..400)
extern cvar_t	forcerespawn;
extern cvar_t	aimcrosshair;
extern cvar_t	decalfrequency;
extern cvar_t	allowmonsters;

// Engine Cvars
extern cvar_t	*g_psv_gravity;
extern cvar_t	*g_psv_aim;
extern cvar_t	*g_psv_stepsize;
extern cvar_t	*g_footsteps;
extern cvar_t	*g_debugdraw;	// novodex physics debug
extern cvar_t	*p_speeds;
extern cvar_t	*g_physdebug;	// quake physics debug
extern cvar_t	*g_allow_physx;
extern cvar_t	g_sync_physic;

#endif		// GAME_H

