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
//=========================================================
// GameRules.cpp
//=========================================================

#include	"extdll.h"
#include	"util.h"
#include	"cbase.h"
#include	"player.h"
#include	"weapons.h"
#include	"gamerules.h"
#include	"skill.h"
#include	"game.h"
#include "user_messages.h"
#include "tf_mode.h"
#include "tf_intermission_join.h"
#include "tf_spawn_file_server.h"
#include "tf_hostage_spawn_server.h"
#include "tf_vip_server.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_grenade.h"
#include "weapons/tf_loadout.h"
#include "weapons/tf_carry.h"
#include "tf_locked_server.h"
#include "tf_handshake_server.h"
#include "tf_ghost_server.h"
#include "tf_zombie_server.h"
#include "tf_zombie_type_server.h"
#include "tf_gungame_server.h"
#include "tf_weather_server.h"
#include "tf_team_vote_server.h"
#include "weapons/tf_grenade.h"
#include "weapons/tf_weapon_registry.h"
#include "tf_magazines_server.h"

extern edict_t *EntSelectSpawnPoint( CBaseEntity *pPlayer );
extern DLL_GLOBAL CBaseEntity *g_pLastSpawn;

DLL_GLOBAL CGameRules*	g_pGameRules = NULL;
extern DLL_GLOBAL BOOL	g_fGameOver;


//=========================================================
//=========================================================
BOOL CGameRules::CanHaveAmmo( CBasePlayer *pPlayer, const char *pszAmmoName, int iMaxCarry )
{
	int iAmmoIndex;

	if ( pszAmmoName )
	{
		iAmmoIndex = pPlayer->GetAmmoIndex( pszAmmoName );

		if ( iAmmoIndex > -1 )
		{
			iMaxCarry = tf_magazines_server::CapFor( pPlayer, iAmmoIndex, iMaxCarry );	// P15cr.2
			if ( pPlayer->AmmoInventory( iAmmoIndex ) < iMaxCarry )
			{
				// player has room for more of this type of ammo
				return TRUE;
			}
		}
	}

	return FALSE;
}

//=========================================================
//=========================================================
edict_t *CGameRules :: GetPlayerSpawnSpot( CBasePlayer *pPlayer )
{
	CBaseEntity *pModeSpot = NULL;
	edict_t *pentSpawnSpot = NULL;
	if ( Mode()->GetPlayerSpawnSpot( pPlayer, pModeSpot ) && pModeSpot )	// P15b: a mode (P15c teams) may pick the spot; it is placed below like any other
	{
		pentSpawnSpot = pModeSpot->edict();
		g_pLastSpawn = pModeSpot;
	}
	else
		pentSpawnSpot = EntSelectSpawnPoint( pPlayer );
	CBaseEntity *pSpawnSpot = CBaseEntity::Instance( pentSpawnSpot );

	pPlayer->SetAbsOrigin( pSpawnSpot->GetAbsOrigin() + Vector(0,0,1) );
	pPlayer->SetAbsVelocity( g_vecZero );
	if ( tf_spawn_file_server::IsFilePoint( pSpawnSpot ))
		tf_spawn_file_server::ApplySpawnView( pPlayer, pSpawnSpot );	// P15bk.1 (D9, D10): the view of a CSDM file point (pitch included, roll 0)
	else if ( tf_hostage_spawn_server::IsPoint( pSpawnSpot ))
		tf_hostage_spawn_server::ApplySpawnView( pPlayer, pSpawnSpot );	// P15ct.3: the view of a Rebel point near the rescue zone
	else
	{
		pPlayer->pev->v_angle  = g_vecZero;
		pPlayer->SetAbsAngles( pSpawnSpot->GetAbsAngles() );
	}
	pPlayer->pev->punchangle = g_vecZero;
	pPlayer->pev->fixangle = TRUE;
	// P11b: the START WITH SUIT spawn flag (1) is ignored: there is no suit
	return pentSpawnSpot;
}

//=========================================================
//=========================================================
BOOL CGameRules::CanHavePlayerItem( CBasePlayer *pPlayer, CBasePlayerItem *pWeapon )
{
	if ( tf_vip_server::RefusesPickup( pPlayer, STRING( pWeapon->pev->classname ) ) )
		return FALSE;	// P15ba.3 (D5): the VIP picks nothing up (the kit is given inside a grant scope)
	const BOOL bDefault = CanHavePlayerItemDefault( pPlayer, pWeapon );
	if ( bDefault && tf_vip_server::RefusesBanned( pPlayer, pWeapon->iWeaponID(), STRING( pWeapon->pev->classname ) ) )
		return FALSE;	// P15ba.4 (D5): shields, sniper rifles and explosive grenades are banned on a VIP round (everyone but the VIP)
	return Mode()->CanHavePlayerItem( pPlayer, pWeapon, bDefault ? true : false ) ? TRUE : FALSE;	// P15b: P15d (only Rebels carry the C4)
}

BOOL CGameRules::CanHavePlayerItemDefault( CBasePlayer *pPlayer, CBasePlayerItem *pWeapon )
{
	// only living players can have items
	if ( pPlayer->pev->deadflag != DEAD_NO )
		return FALSE;

	// P15az.5 (D12): a bot never carries a shield (it is never given one and never picks one up)
	if ( ( pPlayer->pev->flags & FL_FAKECLIENT ) && !tf_vip_server::GrantActive() )	// P15ba.3 (OQ-3.2): only the VIP kit (a grant scope) gives a bot the shield
	{
		const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindById( pWeapon->iWeaponID() );
		if ( we && !tf_weapon_registry::BotMayCarry( we->weaponClass ) && !tf_bot_manager::ShieldPickupOk( pPlayer, false ))
			return FALSE;	// P15bb.6 (D7): a bot that may take a shield now (free Primary slot, its team under its count, a map that allows shield bots) is let through
	}

	// P15ac (D9): a grenade follows its own pick-up rule (one type per grenade slot, up to its max carry). One code for every rules class.
	if ( const tf_grenade::Def *gd = tf_grenade::DefFor( pWeapon->iWeaponID() ))
	{
		CBasePlayerWeapon *pGun = (CBasePlayerWeapon *)pWeapon->GetWeaponPtr();
		const int offered = ( pGun && pGun->m_pWeaponContext && pGun->m_pWeaponContext->m_iDefaultAmmo > 0 ) ? pGun->m_pWeaponContext->m_iDefaultAmmo : 1;
		CBasePlayerItem *held[ 8 ];
		const int nHeld = pPlayer->TF_CountItemsInSlot( tf_grenade::kHudSlot, held, 8 );
		bool same = false, other = false;
		for ( int i = 0; i < nHeld && i < 8; i++ )
		{
			const tf_grenade::Def *od = tf_grenade::DefFor( held[ i ]->iWeaponID() );
			if ( !od || od->grenadeSlot != gd->grenadeSlot )
				continue;
			if ( od->weaponId == gd->weaponId )
				same = true;
			else
				other = true;
		}
		const int idx = CBasePlayer::GetAmmoIndex( gd->ammoName );
		const int count = ( same && idx >= 0 ) ? pPlayer->AmmoInventory( idx ) : 0;
		const tf_grenade::Pickup pk = tf_grenade::DecidePickup( same, count, tf_bot::GrenadeCarryFor( FBitSet( pPlayer->pev->flags, FL_FAKECLIENT ) != 0, gd->maxCarry ), other, offered );	// P15bv.4: a bot never holds more than 2 of a type
		if ( pk.kind == tf_grenade::PickupKind::Refuse )
		{
			static float s_flNextGrenLog = 0;
			if ( gpGlobals->time >= s_flNextGrenLog )
			{
				s_flNextGrenLog = gpGlobals->time + 1.0f;
				ALERT( at_aiconsole, "TFGREN pickup refused p=%d w=%s same=%d held=%d other=%d\n", pPlayer->entindex(), STRING( pWeapon->pev->classname ), same ? 1 : 0, count, other ? 1 : 0 );
			}
			return FALSE;
		}
		return TRUE;
	}

	// P11d + P12c (P12m: tf_carry): at most one weapon per slot (tf_loadout slot rules), and a NEW duplicate of a held weapon brings its
	// reserve only (D4). The slot is the HUD slot (ItemInfo::iSlot), not the server item-list index. A dropped duplicate
	// (m_iDefaultAmmo == 0) and a different weapon in the slot stay refused (F11.4 unchanged).
	{
		const int iNewId = pWeapon->iWeaponID();
		const int iNewSlot = ( iNewId >= 0 && iNewId < MAX_WEAPONS ) ? CBaseWeaponContext::ItemInfoArray[ iNewId ].iSlot : -1;
		const bool bSameHeld = pPlayer->HasPlayerItem( pWeapon ) ? true : false;
		CBasePlayerWeapon *pGun = (CBasePlayerWeapon *)pWeapon->GetWeaponPtr();
		const bool bNew = pGun && pGun->m_pWeaponContext && pGun->m_pWeaponContext->m_iDefaultAmmo > 0;
		const int iInSlot = pPlayer->TF_CountItemsInSlot( iNewSlot, NULL, 0, pWeapon ) - ( bSameHeld ? 1 : 0 );	// P11j: shared with give
		const tf_carry::PickupKind kind = tf_carry::DecidePickup( iNewSlot, iInSlot, bSameHeld, bNew );

		if ( kind == tf_carry::PickupKind::Refuse )
		{
			static float s_flNextLog = 0;	// a refused weapon is touched every frame: log it once a second
			if ( gpGlobals->time >= s_flNextLog )
			{
				s_flNextLog = gpGlobals->time + 1.0f;
				ALERT( at_aiconsole, "TFDROP slot %d: %s refused (%s)\n", iNewSlot, STRING( pWeapon->pev->classname ), tf_carry::PickupKindName( kind ));
			}
			return FALSE;
		}
	}

	if ( pWeapon->pszAmmo1() )
	{
		if ( !CanHaveAmmo( pPlayer, pWeapon->pszAmmo1(), pWeapon->iMaxAmmo1() ) )
		{
			// we can't carry anymore ammo for this gun. We can only 
			// have the gun if we aren't already carrying one of this type
			if ( pPlayer->HasPlayerItem( pWeapon ) )
			{
				return FALSE;
			}
		}
	}
	else
	{
		// weapon doesn't use ammo, don't take another if you already have it.
		if ( pPlayer->HasPlayerItem( pWeapon ) )
		{
			return FALSE;
		}
	}

	// note: will fall through to here if GetItemInfo doesn't fill the struct!
	return TRUE;
}

//=========================================================
// load the SkillData struct with the proper values based on the skill level.
//=========================================================
void CGameRules::RefreshSkillData ( void )
{
	int	iSkill;

	iSkill = (int)CVAR_GET_FLOAT("skill");
	g_iSkillLevel = iSkill;

	if ( iSkill < 1 )
	{
		iSkill = 1;
	}
	else if ( iSkill > 3 )
	{
		iSkill = 3; 
	}

	gSkillData.iSkillLevel = iSkill;

	ALERT ( at_console, "\nGAME SKILL LEVEL:%d\n",iSkill );

	//Agrunt		
	gSkillData.agruntHealth = GetSkillCvar( "sk_agrunt_health" );
	gSkillData.agruntDmgPunch = GetSkillCvar( "sk_agrunt_dmg_punch");

	// Apache 
	gSkillData.apacheHealth = GetSkillCvar( "sk_apache_health");

	// Barney
	gSkillData.barneyHealth = GetSkillCvar( "sk_barney_health");

	// Big Momma
	gSkillData.bigmommaHealthFactor = GetSkillCvar( "sk_bigmomma_health_factor" );
	gSkillData.bigmommaDmgSlash = GetSkillCvar( "sk_bigmomma_dmg_slash" );
	gSkillData.bigmommaDmgBlast = GetSkillCvar( "sk_bigmomma_dmg_blast" );
	gSkillData.bigmommaRadiusBlast = GetSkillCvar( "sk_bigmomma_radius_blast" );

	// Bullsquid
	gSkillData.bullsquidHealth = GetSkillCvar( "sk_bullsquid_health");
	gSkillData.bullsquidDmgBite = GetSkillCvar( "sk_bullsquid_dmg_bite");
	gSkillData.bullsquidDmgWhip = GetSkillCvar( "sk_bullsquid_dmg_whip");
	gSkillData.bullsquidDmgSpit = GetSkillCvar( "sk_bullsquid_dmg_spit");

	// Gargantua
	gSkillData.gargantuaHealth = GetSkillCvar( "sk_gargantua_health");
	gSkillData.gargantuaDmgSlash = GetSkillCvar( "sk_gargantua_dmg_slash");
	gSkillData.gargantuaDmgFire = GetSkillCvar( "sk_gargantua_dmg_fire");
	gSkillData.gargantuaDmgStomp = GetSkillCvar( "sk_gargantua_dmg_stomp");

	// Hassassin
	gSkillData.hassassinHealth = GetSkillCvar( "sk_hassassin_health");

	// Headcrab
	gSkillData.headcrabHealth = GetSkillCvar( "sk_headcrab_health");
	gSkillData.headcrabDmgBite = GetSkillCvar( "sk_headcrab_dmg_bite");

	// Hgrunt 
	gSkillData.hgruntHealth = GetSkillCvar( "sk_hgrunt_health");
	gSkillData.hgruntDmgKick = GetSkillCvar( "sk_hgrunt_kick");
	gSkillData.hgruntShotgunPellets = GetSkillCvar( "sk_hgrunt_pellets");
	gSkillData.hgruntGrenadeSpeed = GetSkillCvar( "sk_hgrunt_gspeed");

	// Houndeye
	gSkillData.houndeyeHealth = GetSkillCvar( "sk_houndeye_health");
	gSkillData.houndeyeDmgBlast = GetSkillCvar( "sk_houndeye_dmg_blast");

	// ISlave
	gSkillData.slaveHealth = GetSkillCvar( "sk_islave_health");
	gSkillData.slaveDmgClaw = GetSkillCvar( "sk_islave_dmg_claw");
	gSkillData.slaveDmgClawrake = GetSkillCvar( "sk_islave_dmg_clawrake");
	gSkillData.slaveDmgZap = GetSkillCvar( "sk_islave_dmg_zap");

	// Icthyosaur
	gSkillData.ichthyosaurHealth = GetSkillCvar( "sk_ichthyosaur_health");
	gSkillData.ichthyosaurDmgShake = GetSkillCvar( "sk_ichthyosaur_shake");

	// Leech
	gSkillData.leechHealth = GetSkillCvar( "sk_leech_health");

	gSkillData.leechDmgBite = GetSkillCvar( "sk_leech_dmg_bite");

	// Controller
	gSkillData.controllerHealth = GetSkillCvar( "sk_controller_health");
	gSkillData.controllerDmgZap = GetSkillCvar( "sk_controller_dmgzap");
	gSkillData.controllerSpeedBall = GetSkillCvar( "sk_controller_speedball");
	gSkillData.controllerDmgBall = GetSkillCvar( "sk_controller_dmgball");

	// Nihilanth
	gSkillData.nihilanthHealth = GetSkillCvar( "sk_nihilanth_health");
	gSkillData.nihilanthZap = GetSkillCvar( "sk_nihilanth_zap");

	// Scientist
	gSkillData.scientistHealth = GetSkillCvar( "sk_scientist_health");

	// Snark
	gSkillData.snarkHealth = GetSkillCvar( "sk_snark_health");
	gSkillData.snarkDmgBite = GetSkillCvar( "sk_snark_dmg_bite");
	gSkillData.snarkDmgPop = GetSkillCvar( "sk_snark_dmg_pop");

	// Zombie
	gSkillData.zombieHealth = GetSkillCvar( "sk_zombie_health");
	gSkillData.zombieDmgOneSlash = GetSkillCvar( "sk_zombie_dmg_one_slash");
	gSkillData.zombieDmgBothSlash = GetSkillCvar( "sk_zombie_dmg_both_slash");

	//Turret
	gSkillData.turretHealth = GetSkillCvar( "sk_turret_health");

	// MiniTurret
	gSkillData.miniturretHealth = GetSkillCvar( "sk_miniturret_health");
	
	// Sentry Turret
	gSkillData.sentryHealth = GetSkillCvar( "sk_sentry_health");

// PLAYER WEAPONS

	// Crowbar whack
	gSkillData.plrDmgCrowbar = GetSkillCvar( "sk_plr_crowbar");

	// Glock Round
	gSkillData.plrDmg9MM = GetSkillCvar( "sk_plr_9mm_bullet");

	// 357 Round
	gSkillData.plrDmg357 = GetSkillCvar( "sk_plr_357_bullet");

	// MP5 Round
	gSkillData.plrDmgMP5 = GetSkillCvar( "sk_plr_9mmAR_bullet");

	// M203 grenade
	gSkillData.plrDmgM203Grenade = GetSkillCvar( "sk_plr_9mmAR_grenade");

	// Shotgun buckshot
	gSkillData.plrDmgBuckshot = GetSkillCvar( "sk_plr_buckshot");

	// Crossbow
	gSkillData.plrDmgCrossbowClient = GetSkillCvar( "sk_plr_xbow_bolt_client");
	gSkillData.plrDmgCrossbowMonster = GetSkillCvar( "sk_plr_xbow_bolt_monster");

	// RPG
	gSkillData.plrDmgRPG = GetSkillCvar( "sk_plr_rpg");

	// Gauss gun
	gSkillData.plrDmgGauss = GetSkillCvar( "sk_plr_gauss");

	// Egon Gun
	gSkillData.plrDmgEgonNarrow = GetSkillCvar( "sk_plr_egon_narrow");
	gSkillData.plrDmgEgonWide = GetSkillCvar( "sk_plr_egon_wide");

	// Hand Grendade
	gSkillData.plrDmgHandGrenade = GetSkillCvar( "sk_plr_hand_grenade");

	// Satchel Charge
	gSkillData.plrDmgSatchel = GetSkillCvar( "sk_plr_satchel");

	// Tripmine
	gSkillData.plrDmgTripmine = GetSkillCvar( "sk_plr_tripmine");

	// MONSTER WEAPONS
	gSkillData.monDmg12MM = GetSkillCvar( "sk_12mm_bullet");
	gSkillData.monDmgMP5 = GetSkillCvar ("sk_9mmAR_bullet" );
	gSkillData.monDmg9MM = GetSkillCvar( "sk_9mm_bullet");

	// MONSTER HORNET
	gSkillData.monDmgHornet = GetSkillCvar( "sk_hornet_dmg");

	// PLAYER HORNET
// Up to this point, player hornet damage and monster hornet damage were both using
// monDmgHornet to determine how much damage to do. In tuning the hivehand, we now need
// to separate player damage and monster hivehand damage. Since it's so late in the project, we've
// added plrDmgHornet to the SKILLDATA struct, but not to the engine CVar list, so it's inaccesible
// via SKILLS.CFG. Any player hivehand tuning must take place in the code. (sjb)
	gSkillData.plrDmgHornet = 7;


	// HEALTH/CHARGE
	gSkillData.suitchargerCapacity = GetSkillCvar( "sk_suitcharger" );
	gSkillData.batteryCapacity = GetSkillCvar( "sk_battery" );
	gSkillData.healthchargerCapacity = GetSkillCvar ( "sk_healthcharger" );
	gSkillData.healthkitCapacity = GetSkillCvar ( "sk_healthkit" );
	gSkillData.scientistHeal = GetSkillCvar ( "sk_scientist_heal" );

	// monster damage adj
	gSkillData.monHead = GetSkillCvar( "sk_monster_head" );
	gSkillData.monChest = GetSkillCvar( "sk_monster_chest" );
	gSkillData.monStomach = GetSkillCvar( "sk_monster_stomach" );
	gSkillData.monLeg = GetSkillCvar( "sk_monster_leg" );
	gSkillData.monArm = GetSkillCvar( "sk_monster_arm" );

	// player damage adj
	gSkillData.plrHead = GetSkillCvar( "sk_player_head" );
	gSkillData.plrChest = GetSkillCvar( "sk_player_chest" );
	gSkillData.plrStomach = GetSkillCvar( "sk_player_stomach" );
	gSkillData.plrLeg = GetSkillCvar( "sk_player_leg" );
	gSkillData.plrArm = GetSkillCvar( "sk_player_arm" );
}

//=========================================================
// instantiate the proper game rules object
//=========================================================

CGameRules::~CGameRules( void )
{
	delete m_pTfMode;
	m_pTfMode = NULL;
}

ITfGameMode *CGameRules::Mode( void )
{
	if ( !m_pTfMode )
		m_pTfMode = tf_mode::Create( tf_game_mode::Mode::Classic );
	return m_pTfMode;
}

void CGameRules::SetMode( ITfGameMode *pMode )
{
	delete m_pTfMode;
	m_pTfMode = pMode;
}

int CGameRules::GetTeamIndex( const char *pTeamName )
{
	return Mode()->GetTeamIndex( pTeamName );	// P15c: bomb defuse: Rebel 0, Special Force 1
}

BOOL CGameRules::IsTeamplay( void )
{
	return Mode()->HasTeams() ? TRUE : FALSE;
}

const char *CGameRules::GetGameDescription( void )
{
	if( tf_ghost_server::MatchOn())
		return tf_ghost_server::GameDescription();	// P15cf.2
	return Mode()->GetGameDescription();
}

BOOL CGameRules::FPlayerCanTakeDamage( CBasePlayer *pPlayer, CBaseEntity *pAttacker )
{
	return Mode()->FPlayerCanTakeDamage( pPlayer, pAttacker, true ) ? TRUE : FALSE;
}

BOOL CGameRules::ClientCommand( CBasePlayer *pPlayer, const char *pcmd )
{
	if( tf_intermission_join::RefuseCommand( g_fGameOver != 0, pcmd ))	// P15bi.2 (D7): a team change kills and respawns; nobody spawns during the intermission
	{
		if( pPlayer )
			CLIENT_PRINTF( pPlayer->edict(), print_console, "jointeam: the match is over; teams are chosen on the next map\n" );
		ALERT( at_console, "TFINTERMISSION refuse cmd=jointeam player=%d\n", pPlayer ? pPlayer->entindex() : 0 );
		return TRUE;
	}
	return Mode()->ClientCommand( pPlayer, pcmd ) ? TRUE : FALSE;
}

// P15b: the mode is picked once per map load: the server cvar tf_mode, else the map-name prefix (game_shared/tf_game_mode.h).
// Called from CWorld::Precache, i.e. before any other map entity spawns, so the bomb-site filter in DispatchSpawn knows the answer.
CGameRules *InstallGameRules( void )
{
	SERVER_COMMAND( "exec game.cfg\n" );
	COMMAND_EXECUTE( );
	tf_locked_server::Enforce( "map-start" );	// P15ax.3: a config file never wins, not even for the first round
	tf_locked_server::LogServer();	// P15ax.4

	const bool bMultiplayer = gpGlobals->deathmatch ? true : false;
	const char *pszMap = STRING( gpGlobals->mapname );
	const char *pszSetting = tf_mode::Setting();
	// the zombie model and the zombie hand are required: a Zombie match that would start without them is refused: the server is stopped (tf_zombie_server::RefuseFrame: the listen host goes back to the
	// main menu with the error, a dedicated server stops the map). The rules resolved below are only a placeholder for the few frames until the stop runs; no Zombie match is ever on
	const bool bWantZombie = bMultiplayer && tf_game_mode::IsZombieSetting( pszSetting ) && tf_game_mode::MapAllowsZombie( pszMap );
	const bool bZombieAssets = tf_zombie_server::CheckAssets( pszMap, bWantZombie );
	const tf_game_mode::Resolution res = tf_game_mode::Resolve( pszSetting, pszMap, bMultiplayer, bZombieAssets );

	CGameRules *pRules = bMultiplayer ? (CGameRules *)new CHalfLifeMultiplay : (CGameRules *)new CHalfLifeRules;
	pRules->SetMode( tf_mode::Create( res.mode ));
	tf_ghost_server::BeginMap( res );	// P15cf.2: Ghost is an overlay on the mission mode
	tf_zombie_server::BeginMap( res );	// P15ci.1: Zombie is a mode of its own
	tf_zombie_type_server::BeginMap( tf_zombie_server::MatchOn());	// P15cr.4: the type of the match (host or vote), before the handshake is published
	tf_gungame_server::BeginMap( res );	// P15cz.1: Gun game is a sub game play of Team Deathmatch / Free For All (tf_deathmatch_type)
	tf_weather_server::BeginMap( res, bMultiplayer );	// P15ck.2: one weather plan per multiplayer map load (single-player: none)
	tf_team_vote_server::BeginMap( res, bMultiplayer );	// P15cn.2: the vote's team placement applies to the voted map only (every other map load drops it)
	tf_handshake_server::Publish( res );	// P15ax.5: the handshake answer follows every map change

	ALERT( at_console, "TFGAMERULES rules=%s deathmatch=%d mode=%s source=%s map=%s setting=\"%s\"\n",
		bMultiplayer ? "multiplay" : "singleplay", (int)gpGlobals->deathmatch, tf_game_mode::Name( res.mode ),
		tf_game_mode::SourceName( res.source ), pszMap, pszSetting );
	if ( res.missing != tf_game_mode::Missing::None )
	{
		const char *pszPrefix = "es_";	// P15ba.1: as_ plays VIP assassination, Missing::Vip is never produced; P15cm.1: cs_ plays hostage rescue, Missing::Hostage is never produced
		ALERT( at_console, "TFMODE prefix=%s mode=%s not implemented, using %s\n", pszPrefix, tf_game_mode::MissingName( res.missing ), tf_game_mode::Name( res.mode ));	// P15cm.1: only es_ is still missing
	}
	if ( res.zombieRefused )
		ALERT( at_console, "TFMODE zombie refused map=%s reason=prefix\n", pszMap );
	if ( res.zombieAssetsMissing )
		ALERT( at_console, "TFMODE zombie refused map=%s reason=assets\n", pszMap );
	if ( res.spDowngraded )
		ALERT( at_console, "TFMODE singleplayer: %s is multiplayer only, using classic map=%s source=%s\n", tf_game_mode::Name( res.requested ), pszMap, tf_game_mode::SourceName( res.source ));
	return pRules;
}

//=========================================================
// P14z: one implementation for single-player and multiplayer (CHalfLifeRules used to stub GetNextBestWeapon,
// so dropping the weapon in hand left the player empty-handed in single-player).
//=========================================================
BOOL CGameRules::FShouldSwitchWeapon( CBasePlayer *pPlayer, CBasePlayerItem *pWeapon )
{
	// P12m (human 2026-11-29): picking a weapon up never switches away from the weapon in hand (tf_loadout)
	const bool bDeploy = tf_loadout::ShouldDeployOnPickup( pPlayer->m_pActiveItem != NULL, pWeapon->CanDeploy() ? true : false );
	if ( !bDeploy && pPlayer->m_pActiveItem )
		ALERT( at_aiconsole, "TFPICKUP %s added, still holding %s (no auto-switch)\n", STRING( pWeapon->pev->classname ), STRING( pPlayer->m_pActiveItem->pev->classname ));
	return bDeploy ? TRUE : FALSE;
}

BOOL CGameRules :: GetNextBestWeapon( CBasePlayer *pPlayer, CBasePlayerItem *pCurrentWeapon )
{
	CBasePlayerItem *pCheck;
	CBasePlayerItem *pBest;// this will be used in the event that we don't find a weapon in the same category.
	int iBestWeight;
	int i;

	iBestWeight = -1;// no weapon lower than -1 can be autoswitched to
	pBest = NULL;

	if ( !pCurrentWeapon->CanHolster() )
	{
		// can't put this gun away right now, so can't switch.
		return FALSE;
	}

	for ( i = 0 ; i < MAX_ITEM_TYPES ; i++ )
	{
		pCheck = pPlayer->m_rgpPlayerItems[ i ];

		while ( pCheck )
		{
			if ( pCheck->iWeight() > -1 && pCheck->iWeight() == pCurrentWeapon->iWeight() && pCheck != pCurrentWeapon )
			{
				// this weapon is from the same category. 
				if ( pCheck->CanDeploy() )
				{
					if ( pPlayer->SwitchWeapon( pCheck ) )
					{
						return TRUE;
					}
				}
			}
			else if ( pCheck->iWeight() > iBestWeight && pCheck != pCurrentWeapon )// don't reselect the weapon we're trying to get rid of
			{
				//ALERT ( at_console, "Considering %s\n", STRING( pCheck->pev->classname ) );
				// we keep updating the 'best' weapon just in case we can't find a weapon of the same weight
				// that the player was using. This will end up leaving the player with his heaviest-weighted 
				// weapon. 
				if ( pCheck->CanDeploy() )
				{
					// if this weapon is useable, flag it as the best
					iBestWeight = pCheck->iWeight();
					pBest = pCheck;
				}
			}

			pCheck = pCheck->m_pNext;
		}
	}

	// if we make it here, we've checked all the weapons and found no useable 
	// weapon in the same catagory as the current weapon. 
	
	// if pBest is null, we didn't find ANYTHING. Shouldn't be possible- should always 
	// at least get the crowbar, but ya never know.
	if ( !pBest )
	{
		return FALSE;
	}

	pPlayer->SwitchWeapon( pBest );

	return TRUE;
}
