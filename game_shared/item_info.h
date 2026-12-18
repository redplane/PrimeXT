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

#pragma once
#include "cdll_dll.h"

#define ITEM_FLAG_SELECTONEMPTY		1
#define ITEM_FLAG_NOAUTORELOAD		2
#define ITEM_FLAG_NOAUTOSWITCHEMPTY	4
#define ITEM_FLAG_LIMITINWORLD		8
#define ITEM_FLAG_EXHAUSTIBLE		16 // A player can totally exhaust their ammo supply and lose this weapon

#define WEAPON_NOCLIP			-1

// pre-defined vectors for weapon spread calculations
#define VECTOR_CONE_1DEGREES	Vector( 0.00873, 0.00873, 0.00873 )
#define VECTOR_CONE_2DEGREES	Vector( 0.01745, 0.01745, 0.01745 )
#define VECTOR_CONE_3DEGREES	Vector( 0.02618, 0.02618, 0.02618 )
#define VECTOR_CONE_4DEGREES	Vector( 0.03490, 0.03490, 0.03490 )
#define VECTOR_CONE_5DEGREES	Vector( 0.04362, 0.04362, 0.04362 )
#define VECTOR_CONE_6DEGREES	Vector( 0.05234, 0.05234, 0.05234 )
#define VECTOR_CONE_7DEGREES	Vector( 0.06105, 0.06105, 0.06105 )
#define VECTOR_CONE_8DEGREES	Vector( 0.06976, 0.06976, 0.06976 )
#define VECTOR_CONE_9DEGREES	Vector( 0.07846, 0.07846, 0.07846 )
#define VECTOR_CONE_10DEGREES	Vector( 0.08716, 0.08716, 0.08716 )
#define VECTOR_CONE_15DEGREES	Vector( 0.13053, 0.13053, 0.13053 )
#define VECTOR_CONE_20DEGREES	Vector( 0.17365, 0.17365, 0.17365 )

// weapon clip/carry ammo capacities
#define URANIUM_MAX_CARRY		100
#define	_9MM_MAX_CARRY			250
#define _357_MAX_CARRY			36
#define BUCKSHOT_MAX_CARRY		125
#define BOLT_MAX_CARRY			50
#define ROCKET_MAX_CARRY		5
#define HANDGRENADE_MAX_CARRY	10
#define SATCHEL_MAX_CARRY		5
#define TRIPMINE_MAX_CARRY		5
#define SNARK_MAX_CARRY			15
#define HORNET_MAX_CARRY		8
#define M203_GRENADE_MAX_CARRY	10

// bullet types
typedef	enum
{
	BULLET_NONE = 0,
	BULLET_PLAYER_9MM, // glock
	BULLET_PLAYER_MP5, // mp5
	BULLET_PLAYER_357, // python
	BULLET_PLAYER_BUCKSHOT, // shotgun
	BULLET_PLAYER_CROWBAR, // crowbar swipe
	BULLET_MONSTER_9MM,
	BULLET_MONSTER_MP5,
	BULLET_MONSTER_12MM,
	BULLET_PLAYER_45ACP, // HK USP (P11c). Appended: the older values keep their numbers
	BULLET_PLAYER_357MAG, // Colt Python (P11i)
	BULLET_PLAYER_338MAG, // AWP (P11o)
	BULLET_PLAYER_12GAUGE, // M3 (P12d)
	BULLET_PLAYER_556NATO, // FAMAS G2 full-auto and semi (P12o-B). Appended: the older values keep their numbers
	BULLET_PLAYER_556NATO_BURST, // FAMAS G2 burst round (P12o-B)
	BULLET_PLAYER_556NATO_AUG, // AUG A3 (P12r): CS damage 32, not the FAMAS 30
	BULLET_PLAYER_556NATO_AR10, // AR-10 (P12s): CS SG550 damage 70
	BULLET_PLAYER_46X30_MP7, // HK MP7 (P13b): CS MP5 Navy damage 26
	BULLET_PLAYER_57MM, // FN P90 (P13c): CS P90 damage 21
	BULLET_PLAYER_762NATO_DRAGUNOV, // Dragunov (P13d): CS G3SG1 damage 80
	BULLET_PLAYER_12GAUGE_XM1014, // XM1014 (P14l): M3 pellet curve, 12 per pellet
	BULLET_PLAYER_9MM_GLOCK18, // Glock 18 (P14m, P15bw.1): damage 28, range modifier 0.75 (the legacy BULLET_PLAYER_9MM is not reused)
	BULLET_PLAYER_762X39_AK47, // AK-47 (P14v): CS AK-47 damage 36, range modifier 0.98
	BULLET_PLAYER_45ACP_MAC10, // MAC-10 (P14w): CS MAC-10 damage 29, range modifier 0.82 (BULLET_PLAYER_45ACP is the USP's row)
	BULLET_PLAYER_556_SG552, // SG 552 (P15q): CS SG 552 damage 33, range modifier 0.955
	BULLET_PLAYER_556_M4A1, // M4A1 (P15ao): CS M4A1 damage 32, range modifier 0.97
	BULLET_PLAYER_762NATO_SCOUT, // Scout (P15ap): CS Scout damage 75, range modifier 0.98
	BULLET_PLAYER_9MM_MP5, // MP5 (P15au.2): CS MP5 Navy damage 26, range modifier 0.84 (the Glock 18 row is 28 / 0.75)
	BULLET_PLAYER_9MM_TMP, // TMP (P15aw): CS TMP damage 20, range modifier 0.85
	BULLET_PLAYER_50AE_DEAGLE, // Desert Eagle (P15ay.1): CS Desert Eagle damage 54, range modifier 0.81
	BULLET_PLAYER_556_GALIL, // Galil (P15ay.2): CS Galil damage 30, range modifier 0.98
	BULLET_PLAYER_45ACP_UMP45, // UMP-45 (P15bf.1): CS UMP45 damage 30, range modifier 0.82 (BULLET_PLAYER_45ACP is the USP's row, _MAC10 the MAC-10's)
	BULLET_PLAYER_57MM_FIVESEVEN, // Five-seveN (P15bl.1): CS Five-SeveN damage 20, range modifier 0.885, distance 4096 (BULLET_PLAYER_57MM is the P90's row)
	BULLET_PLAYER_9MM_BERETTAM9, // Beretta M9 (P15ca.8): CS Elites damage 36 x 1.1 = 40, range modifier 0.75, distance 8192
	BULLET_PLAYER_357SIG_P228, // P228 (P15ca.13): CS P228 damage 32, range modifier 0.8, distance 4096
} Bullet;

typedef struct
{
	int		iSlot;
	int		iPosition;
	const char	*pszAmmo1;	// ammo 1 type
	int		iMaxAmmo1;		// max ammo 1
	const char	*pszAmmo2;	// ammo 2 type
	int		iMaxAmmo2;		// max ammo 2
	const char	*pszName;
	int		iMaxClip;
	int		iId;
	int		iFlags;
	int		iWeight;// this value used to determine this weapon's importance in autoselection.
} ItemInfo;

typedef struct
{
	const char *pszName;
	int iId;
} AmmoInfo;
