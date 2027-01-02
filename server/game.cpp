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
#include "tf_intermission_server.h"
#include "tf_map_vote_server.h"
#include "tf_team_vote_server.h"
#include "tf_spawn_file_server.h"
#include "extdll.h"
#include "eiface.h"
#include "util.h"
#include "game.h"
#include "cbase.h"
#include "client.h"
#include "user_messages.h"
#include "tf_killcam_server.h"
#include "tf_name_tags_server.h"	// P15ca.20
#include "tf_player_marks_server.h"	// P15ch.1
#include "sv_materials.h"
#include "tf_radar.h"
#include "tf_occlusion.h"
#include "tf_build.h"
#include "tf_spectate.h"	// P15ca.15
#include "tf_version.h"
#include "tf_locked_server.h"
#include "tf_handshake_server.h"
#include "tf_ghost_server.h"
#include "tf_zombie_server.h"
#include "tf_zombie_type_server.h"
#include "tf_gungame_server.h"
#include "tf_weather_server.h"
#include "tf_chat_server.h"	// P15co.1
#include "nav/tf_nav_world.h"
#include "npc/tf_npc_spawner.h"
#include "bot/tf_bot_manager.h"
#include "tf_corpse_support.h"
#include "player.h"
#include "weapons.h"
#include "weapons/tf_loadout.h"
#include "gamerules/gamerules.h"
#include "gamerules/tf_mode.h"
#include "tf_bomb.h"
#include "weapons/tf_map_filter.h"
#include "weapons/tf_ground_weapon.h"
#include "weapons/c4.h"
#include "weapons/tf_grenade.h"
#include "weapons/tf_speed.h"
#include "weapons/tf_scope.h"
#include "weapons/tf_grenade_weapon.h"
#include "weapons/tf_weapon_registry.h"
#include "tf_player_grenade.h"
#include "weapons/flashbang.h"
#include "weapons/tf_flashbang.h"
#include "tf_flash_trace.h"
#include "weapons/tf_armoury.h"
#ifdef TF_DEV_TESTS
#include "weapons/tf_dev_grenade.h"
#include "weapons/tf_dev_meter.h"
#endif
#include <type_traits>
#include "weapons/tf_weapon_pose.h"
#include "server_weapon_layer_impl.h"
#include "weapons/aug_a3.h"
#include "weapons/m3.h"
#include "weapons/xm1014.h"
#include "weapons/serbu.h"
#include "tf_eye_server.h"
#include "npc/npc_player.h"
#include "tf_eye_height.h"
#include "tf_attach_server.h"

cvar_t	displaysoundlist = {"displaysoundlist","0"};
cvar_t	tf_spread_log = { "tf_spread_log", "0", FCVAR_SERVER | FCVAR_UNLOGGED };	// P10a: one console line per counted shot
#ifdef TF_DEV_TESTS
cvar_t	tf_dev_rof_force = { "tf_dev_rof_force", "0", FCVAR_SERVER };	// P15x: test build only
cvar_t	tf_dev_speed_log = { "tf_dev_speed_log", "0", FCVAR_SERVER };	// real speeds (2026-12-05): 1 = log the measured 2D speed of each player twice a second
cvar_t	tf_dev_model_pad = { "tf_dev_model_pad", "0", FCVAR_SERVER };	// P13n smoke: precache this many placeholder models (models/tfpad/NNNN.mdl) before the weapons so their indices are high (set before the map loads)
#endif
cvar_t	tf_hl_allow = { "tf_hl_allow", "", FCVAR_SERVER };	// P11l: "npcs items grenades voice" or "all": groups the Half-Life filter lets spawn again (restore their files first; set before the map loads)
cvar_t	tf_weapon_staytime = { "tf_weapon_staytime", "300", FCVAR_SERVER };	// P11d: seconds a dropped weapon stays in multiplayer (0 = never, negative = 0, max 3600)
cvar_t	tf_item_push_on = { "tf_item_push", "1", FCVAR_SERVER };	// P13o: 0 disables the shot push
cvar_t	tf_item_push_scale = { "tf_item_push_scale", "2.5", FCVAR_SERVER };	// P13o: u/s per point of bullet damage (0..10)
cvar_t	tf_item_push_maxspeed = { "tf_item_push_maxspeed", "200", FCVAR_SERVER };	// P13o: cap on the push speed (u/s, 0..400)

// multiplayer server rules
cvar_t	fragsleft	= {"mp_fragsleft","0", FCVAR_SERVER | FCVAR_UNLOGGED };	  // Don't spam console/log files/users with this changing
cvar_t	timeleft	= {"mp_timeleft","0" , FCVAR_SERVER | FCVAR_UNLOGGED };	  // "      "

// multiplayer server rules
cvar_t	fraglimit	= {"mp_fraglimit","0", FCVAR_SERVER };
cvar_t	timelimit	= {"mp_timelimit","0", FCVAR_SERVER };
cvar_t	falldamage	= {"mp_falldamage","0", FCVAR_SERVER };
cvar_t	weaponstay	= {"mp_weaponstay","0", FCVAR_SERVER };
cvar_t	forcerespawn= {"mp_forcerespawn","1", FCVAR_SERVER };
cvar_t	aimcrosshair= {"mp_autocrosshair","0", FCVAR_SERVER };	// P15ax.3: locked to 0
cvar_t	decalfrequency = {"decalfrequency","1", FCVAR_SERVER };
cvar_t	allowmonsters={"mp_allowmonsters","0", FCVAR_SERVER };

cvar_t	mp_chattime = {"mp_chattime","10", FCVAR_SERVER };
cvar_t	debugdraw = { "phys_debug", "0", FCVAR_ARCHIVE };
cvar_t	physdebug = { "phys_qdebug", "0", 0 };
cvar_t	physstats = { "p_speeds", "0", FCVAR_ARCHIVE };

// Engine Cvars
cvar_t 	*g_psv_gravity = NULL;
cvar_t	*g_psv_aim = NULL;
cvar_t	*g_footsteps = NULL;
cvar_t	*g_psv_stepsize = NULL;
cvar_t	*g_debugdraw = NULL;
cvar_t	*g_physdebug = NULL;
cvar_t	*p_speeds = NULL;
cvar_t	*g_allow_physx = NULL;
cvar_t	g_sync_physic = { "sv_sync_physic", "0", FCVAR_ARCHIVE };

//CVARS FOR SKILL LEVEL SETTINGS
// Agrunt
cvar_t	sk_agrunt_health1 = {"sk_agrunt_health1","0"};
cvar_t	sk_agrunt_health2 = {"sk_agrunt_health2","0"};
cvar_t	sk_agrunt_health3 = {"sk_agrunt_health3","0"};

cvar_t	sk_agrunt_dmg_punch1 = {"sk_agrunt_dmg_punch1","0"};
cvar_t	sk_agrunt_dmg_punch2 = {"sk_agrunt_dmg_punch2","0"};
cvar_t	sk_agrunt_dmg_punch3 = {"sk_agrunt_dmg_punch3","0"};

// Apache
cvar_t	sk_apache_health1	= {"sk_apache_health1","0"};
cvar_t	sk_apache_health2	= {"sk_apache_health2","0"};
cvar_t	sk_apache_health3	= {"sk_apache_health3","0"};

// Barney
cvar_t	sk_barney_health1	= {"sk_barney_health1","0"};
cvar_t	sk_barney_health2	= {"sk_barney_health2","0"};
cvar_t	sk_barney_health3	= {"sk_barney_health3","0"};

// Bullsquid
cvar_t	sk_bullsquid_health1 = {"sk_bullsquid_health1","0"};
cvar_t	sk_bullsquid_health2 = {"sk_bullsquid_health2","0"};
cvar_t	sk_bullsquid_health3 = {"sk_bullsquid_health3","0"};

cvar_t	sk_bullsquid_dmg_bite1 = {"sk_bullsquid_dmg_bite1","0"};
cvar_t	sk_bullsquid_dmg_bite2 = {"sk_bullsquid_dmg_bite2","0"};
cvar_t	sk_bullsquid_dmg_bite3 = {"sk_bullsquid_dmg_bite3","0"};

cvar_t	sk_bullsquid_dmg_whip1 = {"sk_bullsquid_dmg_whip1","0"};
cvar_t	sk_bullsquid_dmg_whip2 = {"sk_bullsquid_dmg_whip2","0"};
cvar_t	sk_bullsquid_dmg_whip3 = {"sk_bullsquid_dmg_whip3","0"};

cvar_t	sk_bullsquid_dmg_spit1 = {"sk_bullsquid_dmg_spit1","0"};
cvar_t	sk_bullsquid_dmg_spit2 = {"sk_bullsquid_dmg_spit2","0"};
cvar_t	sk_bullsquid_dmg_spit3 = {"sk_bullsquid_dmg_spit3","0"};


// Big Momma
cvar_t	sk_bigmomma_health_factor1 = {"sk_bigmomma_health_factor1","1.0"};
cvar_t	sk_bigmomma_health_factor2 = {"sk_bigmomma_health_factor2","1.0"};
cvar_t	sk_bigmomma_health_factor3 = {"sk_bigmomma_health_factor3","1.0"};

cvar_t	sk_bigmomma_dmg_slash1 = {"sk_bigmomma_dmg_slash1","50"};
cvar_t	sk_bigmomma_dmg_slash2 = {"sk_bigmomma_dmg_slash2","50"};
cvar_t	sk_bigmomma_dmg_slash3 = {"sk_bigmomma_dmg_slash3","50"};

cvar_t	sk_bigmomma_dmg_blast1 = {"sk_bigmomma_dmg_blast1","100"};
cvar_t	sk_bigmomma_dmg_blast2 = {"sk_bigmomma_dmg_blast2","100"};
cvar_t	sk_bigmomma_dmg_blast3 = {"sk_bigmomma_dmg_blast3","100"};

cvar_t	sk_bigmomma_radius_blast1 = {"sk_bigmomma_radius_blast1","250"};
cvar_t	sk_bigmomma_radius_blast2 = {"sk_bigmomma_radius_blast2","250"};
cvar_t	sk_bigmomma_radius_blast3 = {"sk_bigmomma_radius_blast3","250"};

// Gargantua
cvar_t	sk_gargantua_health1 = {"sk_gargantua_health1","0"};
cvar_t	sk_gargantua_health2 = {"sk_gargantua_health2","0"};
cvar_t	sk_gargantua_health3 = {"sk_gargantua_health3","0"};

cvar_t	sk_gargantua_dmg_slash1	= {"sk_gargantua_dmg_slash1","0"};
cvar_t	sk_gargantua_dmg_slash2	= {"sk_gargantua_dmg_slash2","0"};
cvar_t	sk_gargantua_dmg_slash3	= {"sk_gargantua_dmg_slash3","0"};

cvar_t	sk_gargantua_dmg_fire1 = {"sk_gargantua_dmg_fire1","0"};
cvar_t	sk_gargantua_dmg_fire2 = {"sk_gargantua_dmg_fire2","0"};
cvar_t	sk_gargantua_dmg_fire3 = {"sk_gargantua_dmg_fire3","0"};

cvar_t	sk_gargantua_dmg_stomp1	= {"sk_gargantua_dmg_stomp1","0"};
cvar_t	sk_gargantua_dmg_stomp2	= {"sk_gargantua_dmg_stomp2","0"};
cvar_t	sk_gargantua_dmg_stomp3	= {"sk_gargantua_dmg_stomp3","0"};


// Hassassin
cvar_t	sk_hassassin_health1 = {"sk_hassassin_health1","0"};
cvar_t	sk_hassassin_health2 = {"sk_hassassin_health2","0"};
cvar_t	sk_hassassin_health3 = {"sk_hassassin_health3","0"};


// Headcrab
cvar_t	sk_headcrab_health1 = {"sk_headcrab_health1","0"};
cvar_t	sk_headcrab_health2 = {"sk_headcrab_health2","0"};
cvar_t	sk_headcrab_health3 = {"sk_headcrab_health3","0"};

cvar_t	sk_headcrab_dmg_bite1 = {"sk_headcrab_dmg_bite1","0"};
cvar_t	sk_headcrab_dmg_bite2 = {"sk_headcrab_dmg_bite2","0"};
cvar_t	sk_headcrab_dmg_bite3 = {"sk_headcrab_dmg_bite3","0"};


// Hgrunt 
cvar_t	sk_hgrunt_health1 = {"sk_hgrunt_health1","0"};
cvar_t	sk_hgrunt_health2 = {"sk_hgrunt_health2","0"};
cvar_t	sk_hgrunt_health3 = {"sk_hgrunt_health3","0"};

cvar_t	sk_hgrunt_kick1 = {"sk_hgrunt_kick1","0"};
cvar_t	sk_hgrunt_kick2 = {"sk_hgrunt_kick2","0"};
cvar_t	sk_hgrunt_kick3 = {"sk_hgrunt_kick3","0"};

cvar_t	sk_hgrunt_pellets1 = {"sk_hgrunt_pellets1","0"};
cvar_t	sk_hgrunt_pellets2 = {"sk_hgrunt_pellets2","0"};
cvar_t	sk_hgrunt_pellets3 = {"sk_hgrunt_pellets3","0"};

cvar_t	sk_hgrunt_gspeed1 = {"sk_hgrunt_gspeed1","0"};
cvar_t	sk_hgrunt_gspeed2 = {"sk_hgrunt_gspeed2","0"};
cvar_t	sk_hgrunt_gspeed3 = {"sk_hgrunt_gspeed3","0"};

// Houndeye
cvar_t	sk_houndeye_health1 = {"sk_houndeye_health1","0"};
cvar_t	sk_houndeye_health2 = {"sk_houndeye_health2","0"};
cvar_t	sk_houndeye_health3 = {"sk_houndeye_health3","0"};

cvar_t	sk_houndeye_dmg_blast1 = {"sk_houndeye_dmg_blast1","0"};
cvar_t	sk_houndeye_dmg_blast2 = {"sk_houndeye_dmg_blast2","0"};
cvar_t	sk_houndeye_dmg_blast3 = {"sk_houndeye_dmg_blast3","0"};


// ISlave
cvar_t	sk_islave_health1 = {"sk_islave_health1","0"};
cvar_t	sk_islave_health2 = {"sk_islave_health2","0"};
cvar_t	sk_islave_health3 = {"sk_islave_health3","0"};

cvar_t	sk_islave_dmg_claw1 = {"sk_islave_dmg_claw1","0"};
cvar_t	sk_islave_dmg_claw2 = {"sk_islave_dmg_claw2","0"};
cvar_t	sk_islave_dmg_claw3 = {"sk_islave_dmg_claw3","0"};

cvar_t	sk_islave_dmg_clawrake1	= {"sk_islave_dmg_clawrake1","0"};
cvar_t	sk_islave_dmg_clawrake2	= {"sk_islave_dmg_clawrake2","0"};
cvar_t	sk_islave_dmg_clawrake3	= {"sk_islave_dmg_clawrake3","0"};
	
cvar_t	sk_islave_dmg_zap1 = {"sk_islave_dmg_zap1","0"};
cvar_t	sk_islave_dmg_zap2 = {"sk_islave_dmg_zap2","0"};
cvar_t	sk_islave_dmg_zap3 = {"sk_islave_dmg_zap3","0"};


// Icthyosaur
cvar_t	sk_ichthyosaur_health1	= {"sk_ichthyosaur_health1","0"};
cvar_t	sk_ichthyosaur_health2	= {"sk_ichthyosaur_health2","0"};
cvar_t	sk_ichthyosaur_health3	= {"sk_ichthyosaur_health3","0"};

cvar_t	sk_ichthyosaur_shake1	= {"sk_ichthyosaur_shake1","0"};
cvar_t	sk_ichthyosaur_shake2	= {"sk_ichthyosaur_shake2","0"};
cvar_t	sk_ichthyosaur_shake3	= {"sk_ichthyosaur_shake3","0"};


// Leech
cvar_t	sk_leech_health1 = {"sk_leech_health1","0"};
cvar_t	sk_leech_health2 = {"sk_leech_health2","0"};
cvar_t	sk_leech_health3 = {"sk_leech_health3","0"};

cvar_t	sk_leech_dmg_bite1 = {"sk_leech_dmg_bite1","0"};
cvar_t	sk_leech_dmg_bite2 = {"sk_leech_dmg_bite2","0"};
cvar_t	sk_leech_dmg_bite3 = {"sk_leech_dmg_bite3","0"};

// Controller
cvar_t	sk_controller_health1 = {"sk_controller_health1","0"};
cvar_t	sk_controller_health2 = {"sk_controller_health2","0"};
cvar_t	sk_controller_health3 = {"sk_controller_health3","0"};

cvar_t	sk_controller_dmgzap1 = {"sk_controller_dmgzap1","0"};
cvar_t	sk_controller_dmgzap2 = {"sk_controller_dmgzap2","0"};
cvar_t	sk_controller_dmgzap3 = {"sk_controller_dmgzap3","0"};

cvar_t	sk_controller_speedball1 = {"sk_controller_speedball1","0"};
cvar_t	sk_controller_speedball2 = {"sk_controller_speedball2","0"};
cvar_t	sk_controller_speedball3 = {"sk_controller_speedball3","0"};

cvar_t	sk_controller_dmgball1 = {"sk_controller_dmgball1","0"};
cvar_t	sk_controller_dmgball2 = {"sk_controller_dmgball2","0"};
cvar_t	sk_controller_dmgball3 = {"sk_controller_dmgball3","0"};

// Nihilanth
cvar_t	sk_nihilanth_health1 = {"sk_nihilanth_health1","0"};
cvar_t	sk_nihilanth_health2 = {"sk_nihilanth_health2","0"};
cvar_t	sk_nihilanth_health3 = {"sk_nihilanth_health3","0"};

cvar_t	sk_nihilanth_zap1 = {"sk_nihilanth_zap1","0"};
cvar_t	sk_nihilanth_zap2 = {"sk_nihilanth_zap2","0"};
cvar_t	sk_nihilanth_zap3 = {"sk_nihilanth_zap3","0"};

// Scientist
cvar_t	sk_scientist_health1 = {"sk_scientist_health1","0"};
cvar_t	sk_scientist_health2 = {"sk_scientist_health2","0"};
cvar_t	sk_scientist_health3 = {"sk_scientist_health3","0"};


// Snark
cvar_t	sk_snark_health1 = {"sk_snark_health1","0"};
cvar_t	sk_snark_health2 = {"sk_snark_health2","0"};
cvar_t	sk_snark_health3 = {"sk_snark_health3","0"};

cvar_t	sk_snark_dmg_bite1 = {"sk_snark_dmg_bite1","0"};
cvar_t	sk_snark_dmg_bite2 = {"sk_snark_dmg_bite2","0"};
cvar_t	sk_snark_dmg_bite3 = {"sk_snark_dmg_bite3","0"};

cvar_t	sk_snark_dmg_pop1 = {"sk_snark_dmg_pop1","0"};
cvar_t	sk_snark_dmg_pop2 = {"sk_snark_dmg_pop2","0"};
cvar_t	sk_snark_dmg_pop3 = {"sk_snark_dmg_pop3","0"};



// Zombie
cvar_t	sk_zombie_health1 = {"sk_zombie_health1","0"};
cvar_t	sk_zombie_health2 = {"sk_zombie_health2","0"};
cvar_t	sk_zombie_health3 = {"sk_zombie_health3","0"};

cvar_t	sk_zombie_dmg_one_slash1 = {"sk_zombie_dmg_one_slash1","0"};
cvar_t	sk_zombie_dmg_one_slash2 = {"sk_zombie_dmg_one_slash2","0"};
cvar_t	sk_zombie_dmg_one_slash3 = {"sk_zombie_dmg_one_slash3","0"};

cvar_t	sk_zombie_dmg_both_slash1 = {"sk_zombie_dmg_both_slash1","0"};
cvar_t	sk_zombie_dmg_both_slash2 = {"sk_zombie_dmg_both_slash2","0"};
cvar_t	sk_zombie_dmg_both_slash3 = {"sk_zombie_dmg_both_slash3","0"};


//Turret
cvar_t	sk_turret_health1 = {"sk_turret_health1","0"};
cvar_t	sk_turret_health2 = {"sk_turret_health2","0"};
cvar_t	sk_turret_health3 = {"sk_turret_health3","0"};


// MiniTurret
cvar_t	sk_miniturret_health1 = {"sk_miniturret_health1","0"};
cvar_t	sk_miniturret_health2 = {"sk_miniturret_health2","0"};
cvar_t	sk_miniturret_health3 = {"sk_miniturret_health3","0"};


// Sentry Turret
cvar_t	sk_sentry_health1 = {"sk_sentry_health1","0"};
cvar_t	sk_sentry_health2 = {"sk_sentry_health2","0"};
cvar_t	sk_sentry_health3 = {"sk_sentry_health3","0"};


// PLAYER WEAPONS

// Crowbar whack
cvar_t	sk_plr_crowbar1 = {"sk_plr_crowbar1","0"};
cvar_t	sk_plr_crowbar2 = {"sk_plr_crowbar2","0"};
cvar_t	sk_plr_crowbar3 = {"sk_plr_crowbar3","0"};

// Glock Round
cvar_t	sk_plr_9mm_bullet1 = {"sk_plr_9mm_bullet1","0"};
cvar_t	sk_plr_9mm_bullet2 = {"sk_plr_9mm_bullet2","0"};
cvar_t	sk_plr_9mm_bullet3 = {"sk_plr_9mm_bullet3","0"};

// 357 Round
cvar_t	sk_plr_357_bullet1 = {"sk_plr_357_bullet1","0"};
cvar_t	sk_plr_357_bullet2 = {"sk_plr_357_bullet2","0"};
cvar_t	sk_plr_357_bullet3 = {"sk_plr_357_bullet3","0"};

// MP5 Round
cvar_t	sk_plr_9mmAR_bullet1 = {"sk_plr_9mmAR_bullet1","0"};
cvar_t	sk_plr_9mmAR_bullet2 = {"sk_plr_9mmAR_bullet2","0"};
cvar_t	sk_plr_9mmAR_bullet3 = {"sk_plr_9mmAR_bullet3","0"};


// M203 grenade
cvar_t	sk_plr_9mmAR_grenade1 = {"sk_plr_9mmAR_grenade1","0"};
cvar_t	sk_plr_9mmAR_grenade2 = {"sk_plr_9mmAR_grenade2","0"};
cvar_t	sk_plr_9mmAR_grenade3 = {"sk_plr_9mmAR_grenade3","0"};


// Shotgun buckshot
cvar_t	sk_plr_buckshot1 = {"sk_plr_buckshot1","0"};
cvar_t	sk_plr_buckshot2 = {"sk_plr_buckshot2","0"};
cvar_t	sk_plr_buckshot3 = {"sk_plr_buckshot3","0"};


// Crossbow
cvar_t	sk_plr_xbow_bolt_client1 = {"sk_plr_xbow_bolt_client1","0"};
cvar_t	sk_plr_xbow_bolt_client2 = {"sk_plr_xbow_bolt_client2","0"};
cvar_t	sk_plr_xbow_bolt_client3 = {"sk_plr_xbow_bolt_client3","0"};

cvar_t	sk_plr_xbow_bolt_monster1 = {"sk_plr_xbow_bolt_monster1","0"};
cvar_t	sk_plr_xbow_bolt_monster2 = {"sk_plr_xbow_bolt_monster2","0"};
cvar_t	sk_plr_xbow_bolt_monster3 = {"sk_plr_xbow_bolt_monster3","0"};


// RPG
cvar_t	sk_plr_rpg1 = {"sk_plr_rpg1","0"};
cvar_t	sk_plr_rpg2 = {"sk_plr_rpg2","0"};
cvar_t	sk_plr_rpg3 = {"sk_plr_rpg3","0"};


// Zero Point Generator
cvar_t	sk_plr_gauss1 = {"sk_plr_gauss1","0"};
cvar_t	sk_plr_gauss2 = {"sk_plr_gauss2","0"};
cvar_t	sk_plr_gauss3 = {"sk_plr_gauss3","0"};


// Tau Cannon
cvar_t	sk_plr_egon_narrow1 = {"sk_plr_egon_narrow1","0"};
cvar_t	sk_plr_egon_narrow2 = {"sk_plr_egon_narrow2","0"};
cvar_t	sk_plr_egon_narrow3 = {"sk_plr_egon_narrow3","0"};

cvar_t	sk_plr_egon_wide1 = {"sk_plr_egon_wide1","0"};
cvar_t	sk_plr_egon_wide2 = {"sk_plr_egon_wide2","0"};
cvar_t	sk_plr_egon_wide3 = {"sk_plr_egon_wide3","0"};


// Hand Grendade
cvar_t	sk_plr_hand_grenade1 = {"sk_plr_hand_grenade1","0"};
cvar_t	sk_plr_hand_grenade2 = {"sk_plr_hand_grenade2","0"};
cvar_t	sk_plr_hand_grenade3 = {"sk_plr_hand_grenade3","0"};


// Satchel Charge
cvar_t	sk_plr_satchel1	= {"sk_plr_satchel1","0"};
cvar_t	sk_plr_satchel2	= {"sk_plr_satchel2","0"};
cvar_t	sk_plr_satchel3	= {"sk_plr_satchel3","0"};


// Tripmine
cvar_t	sk_plr_tripmine1 = {"sk_plr_tripmine1","0"};
cvar_t	sk_plr_tripmine2 = {"sk_plr_tripmine2","0"};
cvar_t	sk_plr_tripmine3 = {"sk_plr_tripmine3","0"};


// WORLD WEAPONS
cvar_t	sk_12mm_bullet1 = {"sk_12mm_bullet1","0"};
cvar_t	sk_12mm_bullet2 = {"sk_12mm_bullet2","0"};
cvar_t	sk_12mm_bullet3 = {"sk_12mm_bullet3","0"};

cvar_t	sk_9mmAR_bullet1 = {"sk_9mmAR_bullet1","0"};
cvar_t	sk_9mmAR_bullet2 = {"sk_9mmAR_bullet2","0"};
cvar_t	sk_9mmAR_bullet3 = {"sk_9mmAR_bullet3","0"};

cvar_t	sk_9mm_bullet1 = {"sk_9mm_bullet1","0"};
cvar_t	sk_9mm_bullet2 = {"sk_9mm_bullet2","0"};
cvar_t	sk_9mm_bullet3 = {"sk_9mm_bullet3","0"};


// HORNET
cvar_t	sk_hornet_dmg1 = {"sk_hornet_dmg1","0"};
cvar_t	sk_hornet_dmg2 = {"sk_hornet_dmg2","0"};
cvar_t	sk_hornet_dmg3 = {"sk_hornet_dmg3","0"};

// HEALTH/CHARGE
cvar_t	sk_suitcharger1	= { "sk_suitcharger1","0" };
cvar_t	sk_suitcharger2	= { "sk_suitcharger2","0" };		
cvar_t	sk_suitcharger3	= { "sk_suitcharger3","0" };		

cvar_t	sk_battery1	= { "sk_battery1","0" };			
cvar_t	sk_battery2	= { "sk_battery2","0" };			
cvar_t	sk_battery3	= { "sk_battery3","0" };			

cvar_t	sk_healthcharger1	= { "sk_healthcharger1","0" };		
cvar_t	sk_healthcharger2	= { "sk_healthcharger2","0" };		
cvar_t	sk_healthcharger3	= { "sk_healthcharger3","0" };		

cvar_t	sk_healthkit1	= { "sk_healthkit1","0" };		
cvar_t	sk_healthkit2	= { "sk_healthkit2","0" };		
cvar_t	sk_healthkit3	= { "sk_healthkit3","0" };		

cvar_t	sk_scientist_heal1	= { "sk_scientist_heal1","0" };	
cvar_t	sk_scientist_heal2	= { "sk_scientist_heal2","0" };	
cvar_t	sk_scientist_heal3	= { "sk_scientist_heal3","0" };	


// monster damage adjusters
cvar_t	sk_monster_head1	= { "sk_monster_head1","2" };
cvar_t	sk_monster_head2	= { "sk_monster_head2","2" };
cvar_t	sk_monster_head3	= { "sk_monster_head3","2" };

cvar_t	sk_monster_chest1	= { "sk_monster_chest1","1" };
cvar_t	sk_monster_chest2	= { "sk_monster_chest2","1" };
cvar_t	sk_monster_chest3	= { "sk_monster_chest3","1" };

cvar_t	sk_monster_stomach1	= { "sk_monster_stomach1","1" };
cvar_t	sk_monster_stomach2	= { "sk_monster_stomach2","1" };
cvar_t	sk_monster_stomach3	= { "sk_monster_stomach3","1" };

cvar_t	sk_monster_arm1	= { "sk_monster_arm1","1" };
cvar_t	sk_monster_arm2	= { "sk_monster_arm2","1" };
cvar_t	sk_monster_arm3	= { "sk_monster_arm3","1" };

cvar_t	sk_monster_leg1	= { "sk_monster_leg1","1" };
cvar_t	sk_monster_leg2	= { "sk_monster_leg2","1" };
cvar_t	sk_monster_leg3	= { "sk_monster_leg3","1" };

// player damage adjusters
cvar_t	sk_player_head1	= { "sk_player_head1","2" };
cvar_t	sk_player_head2	= { "sk_player_head2","2" };
cvar_t	sk_player_head3	= { "sk_player_head3","2" };

cvar_t	sk_player_chest1	= { "sk_player_chest1","1" };
cvar_t	sk_player_chest2	= { "sk_player_chest2","1" };
cvar_t	sk_player_chest3	= { "sk_player_chest3","1" };

cvar_t	sk_player_stomach1	= { "sk_player_stomach1","1" };
cvar_t	sk_player_stomach2	= { "sk_player_stomach2","1" };
cvar_t	sk_player_stomach3	= { "sk_player_stomach3","1" };

cvar_t	sk_player_arm1	= { "sk_player_arm1","1" };
cvar_t	sk_player_arm2	= { "sk_player_arm2","1" };
cvar_t	sk_player_arm3	= { "sk_player_arm3","1" };

cvar_t	sk_player_leg1	= { "sk_player_leg1","1" };
cvar_t	sk_player_leg2	= { "sk_player_leg2","1" };
cvar_t	sk_player_leg3	= { "sk_player_leg3","1" };

// END Cvars for Skill Level settings

void Cmd_ShowTriggers_f( void )
{
	edict_t *pEdict = INDEXENT( 1 );
	if( !pEdict ) return;

	for( int i = 1; i < gpGlobals->maxEntities; i++, pEdict++ )
	{
		if( pEdict->free )	// Not in use
			continue;
		
		CBaseEntity *pEntity = CBaseEntity :: Instance( pEdict );
		if( !pEntity || !FBitSet( pEntity->m_iFlags, MF_TRIGGER|MF_LADDER ))
			continue;

		if( FBitSet( pEntity->m_iFlags, MF_LADDER ))
		{
			if( pEntity->pev->renderamt <= 0 )
				pEntity->pev->renderamt = 255;
			else pEntity->pev->renderamt = 0;
		}
		else if( FBitSet( pEntity->m_iFlags, MF_TRIGGER ))
		{
			if( FBitSet( pEntity->pev->effects, EF_NODRAW ))
				pEntity->pev->effects &= ~EF_NODRAW;
			else pEntity->pev->effects |= EF_NODRAW;
		}
	}
}

// Register your console variables here
// This gets called one time when the game is initialied

#ifdef TF_DEV_TESTS
cvar_t tf_dev_grenade_fuse = { "tf_dev_grenade_fuse", "0", 0 };	// P15ac test build: > 0 overrides the fuse of a thrown grenade (0 = the type's fuse)
/*
=================
tf_test_usermsg <motd|textmsg|weaponlist|hudmsg|saytext> <client#>

Debug-only (compiled in only when TF_DEV_TESTS is defined, never in release builds).
Sends oversized or out-of-range user messages to one client to prove the receiver-side
hardening (P7). Before the fixes the same command corrupts memory on the client.
=================
*/
static void BuildTestString( char *dst, int len, char fill )
{
	for ( int i = 0; i < len; i++ )
		dst[i] = fill;
	dst[len] = 0;
}

static void Cmd_TestUserMsg_f( void )
{
	char buf[1024];

	if ( CMD_ARGC() < 3 )
	{
		ALERT( at_console, "usage: tf_test_usermsg <motd|textmsg|weaponlist|hudmsg|saytext> <client#>\n" );
		return;
	}

	const char *what = CMD_ARGV( 1 );
	edict_t *pent = INDEXENT( atoi( CMD_ARGV( 2 )));

	if ( FNullEnt( pent ) || !( pent->v.flags & FL_CLIENT ))
	{
		ALERT( at_console, "tf_test_usermsg: client %s not found\n", CMD_ARGV( 2 ));
		return;
	}

	if ( !strcmp( what, "motd" ))
	{
		// 4 KB in chunks: the client buffer holds 1536 bytes
		BuildTestString( buf, 200, 'M' );
		for ( int i = 0; i < 20; i++ )
		{
			MESSAGE_BEGIN( MSG_ONE, gmsgMOTD, NULL, pent );
				WRITE_BYTE( i == 19 ? 1 : 0 );
				WRITE_STRING( buf );
			MESSAGE_END();
		}
	}
	else if ( !strcmp( what, "textmsg" ))
	{
		// 1 KB of text in the format string and in every substitution argument
		BuildTestString( buf, 600, 'T' );
		MESSAGE_BEGIN( MSG_ONE, gmsgTextMsg, NULL, pent );
			WRITE_BYTE( HUD_PRINTCONSOLE );
			WRITE_STRING( buf );
			for ( int i = 0; i < 4; i++ )
				WRITE_STRING( buf + 300 );
		MESSAGE_END();
	}
	else if ( !strcmp( what, "weaponlist" ))
	{
		// id 200 (out of range) and a 300-character name
		BuildTestString( buf, 300, 'W' );
		MESSAGE_BEGIN( MSG_ONE, gmsgWeaponList, NULL, pent );
			WRITE_STRING( buf );
			WRITE_BYTE( 0 );	// ammo type
			WRITE_BYTE( 10 );	// max ammo 1
			WRITE_BYTE( 255 );	// ammo2 type (-1)
			WRITE_BYTE( 255 );	// max ammo 2
			WRITE_BYTE( 0 );	// slot
			WRITE_BYTE( 0 );	// position
			WRITE_BYTE( 200 );	// id
			WRITE_BYTE( 0 );	// flags
		MESSAGE_END();
	}
	else if ( !strcmp( what, "hudmsg" ))
	{
		// a 200-character line without a newline
		BuildTestString( buf, 200, 'H' );
		MESSAGE_BEGIN( MSG_ONE, gmsgHudText, NULL, pent );
			WRITE_STRING( buf );
		MESSAGE_END();
	}
	else if ( !strcmp( what, "saytext" ))
	{
		// 1000 bytes (the client line buffer holds 256)
		BuildTestString( buf, 1000, 'S' );
		MESSAGE_BEGIN( MSG_ONE, gmsgSayText, NULL, pent );
			WRITE_BYTE( 1 );
			WRITE_STRING( buf );
		MESSAGE_END();
	}
	else
	{
		ALERT( at_console, "tf_test_usermsg: unknown test '%s'\n", what );
		return;
	}

	ALERT( at_console, "tf_test_usermsg: %s sent to client %s\n", what, CMD_ARGV( 2 ));
}

// tf_dev_aurora <client#> <aur file> [dx dy dz] [attachment]: P15ck.1 evidence helper, an env_particle with the aurora system at <client origin + offset> (a smoke or spark source for the faded-model depth evidence)
static void Cmd_DevAurora_f( void )
{
	if ( CMD_ARGC() < 3 )
	{
		ALERT( at_console, "usage: tf_dev_aurora <client#> <aur file> [dx dy dz] [attachment]\n" );
		return;
	}
	edict_t *pAt = INDEXENT( atoi( CMD_ARGV( 1 )));
	if ( FNullEnt( pAt ) || !( pAt->v.flags & FL_CLIENT ))
	{
		ALERT( at_console, "tf_dev_aurora: not a client\n" );
		return;
	}
	Vector offset( CMD_ARGC() > 3 ? atof( CMD_ARGV( 3 )) : 0.0, CMD_ARGC() > 4 ? atof( CMD_ARGV( 4 )) : 0.0, CMD_ARGC() > 5 ? atof( CMD_ARGV( 5 )) : 0.0 );
	CBaseEntity *pEnt = CBaseEntity::Create( "env_particle", pAt->v.origin + offset, g_vecZero, NULL );
	if ( !pEnt )
	{
		ALERT( at_console, "tf_dev_aurora: no entity\n" );
		return;
	}
	pEnt->pev->body = 1;
	UTIL_CreateAuroraSystem( UTIL_PlayerByIndex( 1 ), pEnt, CMD_ARGV( 2 ), CMD_ARGC() > 6 ? atoi( CMD_ARGV( 6 )) : 1 );
	ALERT( at_console, "tf_dev_aurora: %s at %.0f %.0f %.0f\n", CMD_ARGV( 2 ), pEnt->pev->origin.x, pEnt->pev->origin.y, pEnt->pev->origin.z );
}

// tf_test_tp <from client#> <to client#> [dx dy dz]: P11d dev helper, moves one player onto another (two players on one box, E14).
static void Cmd_TestTeleport_f( void )
{
	if ( CMD_ARGC() < 3 )
	{
		ALERT( at_console, "usage: tf_test_tp <from client#> <to client#> [dx dy dz]\n" );
		return;
	}

	edict_t *pFrom = INDEXENT( atoi( CMD_ARGV( 1 )));
	edict_t *pTo = INDEXENT( atoi( CMD_ARGV( 2 )));

	if ( FNullEnt( pFrom ) || FNullEnt( pTo ) || !( pFrom->v.flags & FL_CLIENT ) || !( pTo->v.flags & FL_CLIENT ))
	{
		ALERT( at_console, "tf_test_tp: not a client\n" );
		return;
	}

	Vector offset( CMD_ARGC() > 3 ? atof( CMD_ARGV( 3 )) : 0.0, CMD_ARGC() > 4 ? atof( CMD_ARGV( 4 )) : 0.0, CMD_ARGC() > 5 ? atof( CMD_ARGV( 5 )) : 0.0 );
	CBaseEntity *pPlayer = CBaseEntity::Instance( pFrom );
	pPlayer->SetAbsOrigin( pTo->v.origin + offset );
	pPlayer->SetAbsVelocity( g_vecZero );
	ALERT( at_console, "tf_test_tp: client %s moved to client %s\n", CMD_ARGV( 1 ), CMD_ARGV( 2 ));
}

// tf_test_bombsites: P15b dev helper. Prints how many bomb-site entities exist now (func_bomb_target, info_bomb_target, weapon_c4)
// and how many the map filter removed at the last map start, with the resolved mode.
static void Cmd_TestBombSites_f( void )
{
	const char *classes[3] = { "func_bomb_target", "info_bomb_target", "weapon_c4" };
	int counts[3] = { 0, 0, 0 };
	for ( int i = 0; i < 3; i++ )
	{
		CBaseEntity *pEnt = NULL;
		while (( pEnt = UTIL_FindEntityByClassname( pEnt, classes[i] )) != NULL )
			if ( !( pEnt->pev->flags & FL_KILLME ))
				counts[i]++;
	}
	ALERT( at_console, "TFBOMBSITES mode=%s func_bomb_target=%d info_bomb_target=%d weapon_c4=%d\n",
		g_pGameRules ? tf_game_mode::Name( g_pGameRules->Mode()->Kind()) : "none", counts[0], counts[1], counts[2] );
	ALERT( at_console, "%d %d %d\n", counts[0], counts[1], counts[2] );
}

// tf_test_c4: P15d dev helper. Checks the C4 entity: it is an item lying in the world for the anti-wallhack culling (P13q), a bomb for the
// team visibility rule (P15e / P15i), a weaponbox holding it is a bomb, the map filter names it, and a named map weapon_c4 is removed.
static void Cmd_TestC4_f( void )
{
	int fails = 0;
	auto check = [&]( bool ok, const char *what ) { ALERT( at_console, "TFC4TEST %s %s\n", ok ? "ok  " : "FAIL", what ); if ( !ok ) fails++; };
	CBaseEntity *pEnt = CBaseEntity::Create( (char *)"weapon_c4", Vector( 0, 0, 0 ), g_vecZero, NULL );
	CBasePlayerItem *pItem = pEnt ? dynamic_cast<CBasePlayerItem *>( pEnt ) : NULL;
	check( pItem != NULL, "weapon_c4 is created and is a CBasePlayerItem" );
	if ( pItem )
	{
		check( pItem->TF_OcclusionClass() == TF_OCCLUSION_ITEM, "an unnamed C4 lying in the world is an occlusion item (culled by line of sight)" );
		check( pItem->TF_IsBomb(), "the C4 is a bomb (TF_IsBomb)" );
		check( pItem->iWeaponID() == WEAPON_C4 && pItem->iItemSlot() == 5, "id 32, item slot 5" );
		check( pItem->pev->iuser2 == tf_ground_weapon::MakeTag( WEAPON_C4 ) && tf_ground_weapon::TagWeaponId( pItem->pev->iuser2 ) == WEAPON_C4, "the floor tag carries id 32" );
		check( pItem->pev->modelindex != 0 && !strcmp( STRING( pItem->pev->model ), C4_P_MODEL ), "the C4 lying in the world shows the p_ model (no w_ model)" );
		CBaseEntity *pBoxEnt = CBaseEntity::Create( (char *)"weaponbox", Vector( 0, 0, 0 ), g_vecZero, NULL );
		CWeaponBox *pBox = pBoxEnt ? dynamic_cast<CWeaponBox *>( pBoxEnt ) : NULL;
		check( pBox != NULL, "a weaponbox is created" );
		if ( pBox )
		{
			check( !pBox->TF_IsBomb(), "an empty weaponbox is not a bomb" );
			pBox->PackWeapon( pItem );
			check( pBox->TF_IsBomb(), "a weaponbox holding the C4 is a bomb" );
			check( pBox->TF_OcclusionClass() == TF_OCCLUSION_ITEM, "the weaponbox is an occlusion item" );
			UTIL_Remove( pBox );
		}
		else
			UTIL_Remove( pItem );
	}
	check( tf_map_filter::ShouldRemove( "weapon_c4", false, true ) && !tf_map_filter::ShouldRemove( "weapon_c4", true, true ), "the map filter removes a map weapon_c4 outside bomb defuse and keeps it in bomb defuse" );
	check( !tf_map_filter::ShouldRemove( "weapon_c4", false, false ), "a run-time weapon_c4 (give c4) is never filtered" );
	CBaseEntity *pNamed2 = CreateEntityByName( "weapon_c4" );
	if ( pNamed2 )
	{
		pNamed2->pev->targetname = ALLOC_STRING( "tf_test_c4_named" );
		DispatchSpawn( pNamed2->edict());
		check(( pNamed2->pev->flags & FL_KILLME ) != 0, "a named map weapon_c4 is removed at spawn (pre-planted bombs are not supported)" );
	}
	ALERT( at_console, "TFC4TEST %s (%d failure(s))\n", fails ? "FAIL" : "PASS", fails );
}

// P11d dev helpers (TF_DEV_TESTS only): act on another client so a two-player test can be scripted from the host
static CBasePlayer *TestClientArg( int argIndex )
{
	edict_t *pent = INDEXENT( atoi( CMD_ARGV( argIndex )));
	if ( FNullEnt( pent ) || !( pent->v.flags & FL_CLIENT ))
	{
		ALERT( at_console, "not a client: %s\n", CMD_ARGV( argIndex ));
		return NULL;
	}
	return (CBasePlayer *)CBaseEntity::Instance( pent );
}

// tf_test_give <client#> <classname> [acog|8x]: P15db.1 / P15de.1: with an optic token the gun is given and that optic mounted on it (refused and logged when the class does not take it)
static void Cmd_TestGive_f( void )
{
	if ( CMD_ARGC() < 3 )
		return;
	CBasePlayer *pPlayer = TestClientArg( 1 );
	if ( pPlayer )
	{
		tf_ghost_server::DevGrantScope devGrant;	// P15cf.6 (D6.6): evidence runs may give a Ghost Rebel anything (test build only)
		tf_gungame_server::DevGiveScope devGive;	// P15cz.2 (D2.6)
		pPlayer->GiveNamedItem( CMD_ARGV( 2 ));
		if ( CMD_ARGC() >= 4 )
		{
			const tf_weapon_attach::Item *att = tf_weapon_attach::FindItemByToken( CMD_ARGV( 3 ));
			if ( !att )
			{
				ALERT( at_console, "TFATTACH refuse player=%d weapon=%s item=%s why=unknown-item\n", pPlayer->entindex(), CMD_ARGV( 2 ), CMD_ARGV( 3 ));
				return;
			}
			tf_weapon_attach::Mounted m;
			m.item[(int)att->slot] = att->id;
			bool found = false;
			for ( int t = 0; t < MAX_ITEM_TYPES; t++ )
				for ( CBasePlayerItem *it = pPlayer->m_rgpPlayerItems[t]; it; it = it->m_pNext )
					if ( FClassnameIs( it->pev, CMD_ARGV( 2 )))
					{
						found = true;
						tf_attach_server::Mount( pPlayer, it, m, "test" );
					}
			if ( !found )
				ALERT( at_console, "TFATTACH refuse player=%d weapon=%s item=%s why=not-carried\n", pPlayer->entindex(), CMD_ARGV( 2 ), CMD_ARGV( 3 ));
		}
	}
}

// tf_test_attach <client#> <stage>: P15db.4, the server stages of the ACOG drawing (hand, back, floor; see server/tf_attach_test.cpp)
namespace tf_attach_test { void Run( CBasePlayer *pl, const char *stage ); }
static void Cmd_TestAttach_f( void )
{
	if ( CMD_ARGC() < 3 )
		return;
	tf_attach_test::Run( TestClientArg( 1 ), CMD_ARGV( 2 ));
}

// tf_test_gunprops <client#>: P15az.4, logs the magazine and reserve properties of the gun the client holds
//   TFGUNPROPS w=<code> clip=<n> mag=<n> full=<n> reserve=<n> max=<n> reload=<n>   (a weapon that is not a gun logs TFGUNPROPS w=<code> gun=0)
static void Cmd_TestGunProps_f( void )
{
	if ( CMD_ARGC() < 2 )
		return;
	CBasePlayer *pPlayer = TestClientArg( 1 );
	if ( !pPlayer || !pPlayer->m_pActiveItem )
		return;
	CBasePlayerWeapon *pWeapon = dynamic_cast<CBasePlayerWeapon *>( pPlayer->m_pActiveItem->GetWeaponPtr());
	if ( !pWeapon || !pWeapon->m_pWeaponContext )
		return;
	CBasePlayerGun *gun = pWeapon->m_pWeaponContext->AsGun();
	if ( !gun )
	{
		ALERT( at_console, "TFGUNPROPS w=%s gun=0\n", pWeapon->m_pWeaponContext->WeaponLogName());
		return;
	}
	ALERT( at_console, "TFGUNPROPS w=%s clip=%d mag=%d full=%d reserve=%d max=%d reload=%d\n", gun->WeaponLogName(), gun->Clip(), gun->MagazineSize(), gun->FullLoad(),
		gun->ReserveAmmo(), gun->MaxReserveAmmo(), gun->RoundsToReload());
}

// tf_test_ammo <client#> <ammo name> <count>
static void Cmd_TestAmmo_f( void )
{
	if ( CMD_ARGC() < 4 )
		return;
	CBasePlayer *pPlayer = TestClientArg( 1 );
	if ( pPlayer )
		pPlayer->GiveAmmo( atoi( CMD_ARGV( 3 )), (char *)CMD_ARGV( 2 ), 100 );
}

// tf_test_kill <client#>
static void Cmd_TestKill_f( void )
{
	if ( CMD_ARGC() < 2 )
		return;
	CBasePlayer *pPlayer = TestClientArg( 1 );
	if ( pPlayer )
		pPlayer->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 10000, DMG_GENERIC );
}

// tf_test_hurt <client#> <amount>: P12f, deals DMG_GENERIC damage from the world (low-health screenshots)
static void Cmd_TestHurt_f( void )
{
	if ( CMD_ARGC() < 3 )
		return;
	CBasePlayer *pPlayer = TestClientArg( 1 );
	if ( !pPlayer )
		return;
	int amount = atoi( CMD_ARGV( 2 ));
	if ( amount < 1 ) amount = 1;
	if ( amount > 1000 ) amount = 1000;
	pPlayer->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), amount, DMG_GENERIC );
	ALERT( at_console, "TFDEV hurt %s %d -> health %g\n", CMD_ARGV( 1 ), amount, pPlayer->pev->health );
}

// tf_test_health <client#>: P12e, prints the client's health and armour to the server log
static void Cmd_TestHealth_f( void )
{
	if ( CMD_ARGC() < 2 )
		return;
	CBasePlayer *pPlayer = TestClientArg( 1 );
	if ( pPlayer )
		ALERT( at_console, "tf_test_health: client %s health=%g armor=%g\n", CMD_ARGV( 1 ), pPlayer->pev->health, pPlayer->pev->armorvalue );
}

// tf_test_armour <client#> <amount>: P15ba.7, gives the client armour (TakeArmor: capped at his ArmourCap), for the HUD AC row evidence (SP and MP)
static void Cmd_TestArmour_f( void )
{
	if ( CMD_ARGC() < 3 )
		return;
	CBasePlayer *pPlayer = TestClientArg( 1 );
	if ( !pPlayer )
		return;
	pPlayer->TakeArmor( (float)atoi( CMD_ARGV( 2 )), 0 );
	ALERT( at_console, "TFDEV armour %s -> armour %g\n", CMD_ARGV( 1 ), pPlayer->pev->armorvalue );
}

// tf_test_drop <client#> [classname]: runs the G drop for another client
static void Cmd_TestDrop_f( void )
{
	if ( CMD_ARGC() < 2 )
		return;
	CBasePlayer *pPlayer = TestClientArg( 1 );
	if ( pPlayer )
		pPlayer->DropPlayerItem( (char *)( CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "" ));
}

// P14z: dropping the weapon in hand selects the next best one, in single-player and multiplayer alike. Both rules classes must use the one
// CGameRules implementation: this fails to compile when either declares its own FShouldSwitchWeapon or GetNextBestWeapon again.
static_assert( std::is_same<decltype( &CHalfLifeRules::GetNextBestWeapon ), BOOL ( CGameRules::* )( CBasePlayer *, CBasePlayerItem * )>::value,
	"CHalfLifeRules must not override GetNextBestWeapon (P14z)" );
static_assert( std::is_same<decltype( &CHalfLifeMultiplay::GetNextBestWeapon ), BOOL ( CGameRules::* )( CBasePlayer *, CBasePlayerItem * )>::value,
	"CHalfLifeMultiplay must not override GetNextBestWeapon (P14z)" );
static_assert( std::is_same<decltype( &CHalfLifeRules::FShouldSwitchWeapon ), BOOL ( CGameRules::* )( CBasePlayer *, CBasePlayerItem * )>::value,
	"CHalfLifeRules must not override FShouldSwitchWeapon (P14z)" );
static_assert( std::is_same<decltype( &CHalfLifeMultiplay::FShouldSwitchWeapon ), BOOL ( CGameRules::* )( CBasePlayer *, CBasePlayerItem * )>::value,
	"CHalfLifeMultiplay must not override FShouldSwitchWeapon (P14z)" );

// tf_test_nextweapon <client#>: P14z self-test of the drop auto-select on the ACTIVE rules class (run it in single-player and on a
// listen server). Strips the player, gives AK-47 + USP, drops the AK-47 (USP must be selected), drops the USP (nothing in hand,
// no view model). Prints TFNEXTWEAPON lines and one PASS/FAIL line.
static void Cmd_TestNextWeapon_f( void )
{
	if ( CMD_ARGC() < 2 )
	{
		ALERT( at_console, "usage: tf_test_nextweapon <client#>\n" );
		return;
	}
	CBasePlayer *pPlayer = TestClientArg( 1 );
	if ( !pPlayer )
		return;

	int fails = 0;
	const char *rules = g_pGameRules->IsMultiplayer() ? "multiplayer" : "single-player";
	auto check = [&]( bool ok, const char *what )
	{
		ALERT( at_console, "TFNEXTWEAPON %s: %s %s\n", rules, ok ? "ok  " : "FAIL", what );
		if ( !ok ) fails++;
	};

	pPlayer->RemoveAllItems( FALSE );
	pPlayer->GiveNamedItem( "weapon_ak47" );
	pPlayer->GiveNamedItem( "weapon_hkusp" );
	pPlayer->SelectItem( "weapon_ak47", tf_weapon_switch::How::Instant );
	check( pPlayer->m_pActiveItem && FClassnameIs( pPlayer->m_pActiveItem->pev, "weapon_ak47" ), "AK-47 in hand before the drop" );

	pPlayer->DropPlayerItem( "weapon_ak47" );
	check( pPlayer->m_pActiveItem && FClassnameIs( pPlayer->m_pActiveItem->pev, "weapon_hkusp" ), "AK-47 dropped, USP selected" );
	check( pPlayer->m_pActiveItem && pPlayer->pev->viewmodel != 0, "USP has a view model" );

	pPlayer->DropPlayerItem( "weapon_hkusp" );
	check( pPlayer->m_pActiveItem == NULL, "last weapon dropped, nothing in hand" );
	check( pPlayer->pev->viewmodel == 0 && pPlayer->pev->weaponmodel == 0, "last weapon dropped, no view or world model (HUD hidden)" );

	ALERT( at_console, "TFNEXTWEAPON %s: %s\n", rules, fails ? "FAIL" : "PASS" );
}

// tf_test_dropreserve <client#> <hold|tap|shared|sharedusp|keydown|keyup|report>: P15t self-test of the drop with the reserve on the ACTIVE rules class
// (run it in single-player and on a listen server). Each setup case strips the player, builds the loadout, drops and prints TFDROPRESERVE lines and one PASS / FAIL.
//  hold      AK-47 + USP, 90 reserve of each type: the held drop of the AK-47 packs its magazine + 90 (7.62), the USP and its reserve stay
//  tap       the same with the tap drop: the box holds the magazine only, the reserve stays
//  shared    MAC-10 + USP (both .45 ACP, 90 reserve): the held drop of the MAC-10 takes the whole reserve, the USP keeps its magazine only
//  sharedusp the held drop of the USP while the MAC-10 is carried takes the whole reserve of the type too
//  keydown / keyup  the real key path (TF_DropKeyDown / TF_DropKeyUp; the 1 s mark comes from PreThink): use with wait in a cfg
//  report    one line per weaponbox: weapons, ammo
static CWeaponBox *TestNewestBoxWith( const char *szClass )
{
	CWeaponBox *pFound = NULL;
	CBaseEntity *pEnt = NULL;
	while (( pEnt = UTIL_FindEntityByClassname( pEnt, "weaponbox" )) != NULL )
	{
		CWeaponBox *pBox = (CWeaponBox *)pEnt;
		for ( int i = 0; i < MAX_ITEM_TYPES; i++ )
			for ( CBasePlayerItem *pItem = pBox->m_rgpPlayerItems[i]; pItem; pItem = pItem->m_pNext )
				if ( FClassnameIs( pItem->pev, szClass ))
					pFound = pBox;
	}
	return pFound;
}

static int TestBoxAmmo( CWeaponBox *pBox, const char *szAmmo )
{
	for ( int i = 0; pBox && i < MAX_AMMO_SLOTS; i++ )
		if ( !FStringNull( pBox->m_rgiszAmmo[i] ) && !stricmp( STRING( pBox->m_rgiszAmmo[i] ), szAmmo ))
			return pBox->m_rgAmmo[i];
	return 0;
}

static CBasePlayerWeapon *TestCarried( CBasePlayer *pPlayer, const char *szClass )
{
	for ( int i = 0; i < MAX_ITEM_TYPES; i++ )
		for ( CBasePlayerItem *pItem = pPlayer->m_rgpPlayerItems[i]; pItem; pItem = pItem->m_pNext )
			if ( FClassnameIs( pItem->pev, szClass ))
				return (CBasePlayerWeapon *)pItem->GetWeaponPtr();
	return NULL;
}

static void Cmd_TestDropReserve_f( void )
{
	const char *rules = g_pGameRules->IsMultiplayer() ? "multiplayer" : "single-player";
	if ( CMD_ARGC() < 3 )
	{
		ALERT( at_console, "usage: tf_test_dropreserve <client#> <hold|tap|shared|sharedusp|keydown|keyup|report>\n" );
		return;
	}
	CBasePlayer *pPlayer = TestClientArg( 1 );
	if ( !pPlayer )
		return;
	const char *stage = CMD_ARGV( 2 );

	if ( !strcmp( stage, "keydown" ))
	{
		pPlayer->TF_DropKeyDown();
		return;
	}
	if ( !strcmp( stage, "keyup" ))
	{
		pPlayer->TF_DropKeyUp();
		return;
	}
	if ( !strcmp( stage, "report" ))
	{
		CBaseEntity *pEnt = NULL;
		while (( pEnt = UTIL_FindEntityByClassname( pEnt, "weaponbox" )) != NULL )
		{
			CWeaponBox *pBox = (CWeaponBox *)pEnt;
			char szWeapons[96] = "";
			for ( int i = 0; i < MAX_ITEM_TYPES; i++ )
				for ( CBasePlayerItem *pItem = pBox->m_rgpPlayerItems[i]; pItem; pItem = pItem->m_pNext )
				{
					const CBasePlayerWeapon *pGun = (CBasePlayerWeapon *)pItem->GetWeaponPtr();
					char szOne[40];
					_snprintf( szOne, sizeof( szOne ), "%s(clip %d) ", STRING( pItem->pev->classname ), ( pGun && pGun->m_pWeaponContext ) ? pGun->m_pWeaponContext->m_iClip : -1 );
					strncat( szWeapons, szOne, sizeof( szWeapons ) - strlen( szWeapons ) - 1 );
				}
			char szAmmo[96] = "";
			for ( int i = 0; i < MAX_AMMO_SLOTS; i++ )
				if ( !FStringNull( pBox->m_rgiszAmmo[i] ))
				{
					char szOne[40];
					_snprintf( szOne, sizeof( szOne ), "%s=%d ", STRING( pBox->m_rgiszAmmo[i] ), pBox->m_rgAmmo[i] );
					strncat( szAmmo, szOne, sizeof( szAmmo ) - strlen( szAmmo ) - 1 );
				}
			ALERT( at_console, "TFDROPRESERVE %s: box weapons=%s ammo=%s\n", rules, szWeapons, szAmmo[0] ? szAmmo : "(none)" );
		}
		return;
	}

	int fails = 0;
	auto check = [&]( bool ok, const char *what )
	{
		ALERT( at_console, "TFDROPRESERVE %s: %s %s\n", rules, ok ? "ok  " : "FAIL", what );
		if ( !ok ) fails++;
	};

	if ( !strcmp( stage, "setupmac" ) || !strcmp( stage, "setupak" ))
	{
		// the death-drop case: the loadout with 90 reserve, no drop; then tf_test_kill <client#> and report (multiplayer)
		const char *szPrim = !strcmp( stage, "setupmac" ) ? "weapon_mac10" : "weapon_ak47";
		pPlayer->RemoveAllItems( FALSE );
		pPlayer->GiveNamedItem( szPrim );
		pPlayer->GiveNamedItem( "weapon_hkusp" );
		pPlayer->SelectItem( szPrim, tf_weapon_switch::How::Instant );
		CBasePlayerWeapon *pA = TestCarried( pPlayer, szPrim ), *pB = TestCarried( pPlayer, "weapon_hkusp" );
		if ( pA && pB )
		{
			pPlayer->m_rgAmmo[pPlayer->GetAmmoIndex( pA->pszAmmo1() )] = 90;
			pPlayer->m_rgAmmo[pPlayer->GetAmmoIndex( pB->pszAmmo1() )] = 90;
		}
		ALERT( at_console, "TFDROPRESERVE %s: %s ready (90 reserve of each type)\n", rules, szPrim );
		return;
	}

	const bool bHold = !strcmp( stage, "hold" ), bTap = !strcmp( stage, "tap" ), bShared = !strcmp( stage, "shared" ), bSharedUsp = !strcmp( stage, "sharedusp" );
	if ( !bHold && !bTap && !bShared && !bSharedUsp )
	{
		ALERT( at_console, "usage: tf_test_dropreserve <client#> <hold|tap|shared|sharedusp|keydown|keyup|report>\n" );
		return;
	}

	// kill the boxes of the earlier run so the lookups find the new ones
	CBaseEntity *pOld = NULL;
	while (( pOld = UTIL_FindEntityByClassname( pOld, "weaponbox" )) != NULL )
		UTIL_Remove( pOld );

	pPlayer->RemoveAllItems( FALSE );
	const char *szPrimary = ( bShared || bSharedUsp ) ? "weapon_mac10" : "weapon_ak47";
	pPlayer->GiveNamedItem( szPrimary );
	pPlayer->GiveNamedItem( "weapon_hkusp" );
	pPlayer->SelectItem( szPrimary, tf_weapon_switch::How::Instant );
	CBasePlayerWeapon *pPrim = TestCarried( pPlayer, szPrimary );
	CBasePlayerWeapon *pUsp = TestCarried( pPlayer, "weapon_hkusp" );
	if ( !pPrim || !pUsp || !pPrim->m_pWeaponContext || !pUsp->m_pWeaponContext )
	{
		check( false, "the weapons could not be given" );
		ALERT( at_console, "TFDROPRESERVE %s: FAIL\n", rules );
		return;
	}
	const char *szPrimAmmo = pPrim->pszAmmo1(), *szUspAmmo = pUsp->pszAmmo1();
	const int iPrimType = pPlayer->GetAmmoIndex( szPrimAmmo ), iUspType = pPlayer->GetAmmoIndex( szUspAmmo );
	const bool bSame = iPrimType == iUspType;
	pPlayer->m_rgAmmo[iPrimType] = 90;
	pPlayer->m_rgAmmo[iUspType] = 90;
	const int iPrimClip = pPrim->m_pWeaponContext->m_iClip, iUspClip = pUsp->m_pWeaponContext->m_iClip;
	check( bSame == ( bShared || bSharedUsp ), bSame ? "primary and secondary share one ammo type" : "primary and secondary use different ammo types" );

	const char *szDropped = bSharedUsp ? "weapon_hkusp" : szPrimary;
	if ( bSharedUsp )
		pPlayer->SelectItem( "weapon_hkusp", tf_weapon_switch::How::Instant );
	pPlayer->DropPlayerItem( (char *)szDropped, !bTap );	// the tap variant for "tap", the held variant otherwise

	CWeaponBox *pBox = TestNewestBoxWith( szDropped );
	check( pBox != NULL, "the dropped weapon is in a weaponbox" );
	const char *szDroppedAmmo = bSharedUsp ? szUspAmmo : szPrimAmmo;
	const int iInBox = TestBoxAmmo( pBox, szDroppedAmmo );
	const int iDroppedType = bSharedUsp ? iUspType : iPrimType;
	if ( bTap )
	{
		check( iInBox == 0, "tap drop: the box holds no reserve" );
		check( pPlayer->m_rgAmmo[iDroppedType] == 90, "tap drop: the player keeps the whole reserve (90)" );
	}
	else
	{
		check( iInBox == 90, "held drop: the box holds the whole reserve (90)" );
		check( pPlayer->m_rgAmmo[iDroppedType] == 0, "held drop: the player's reserve of the type is 0" );
		if ( !bSame )
			check( pPlayer->m_rgAmmo[bSharedUsp ? iPrimType : iUspType] == 90, "held drop: the reserve of the other ammo type is untouched" );
	}
	CBasePlayerWeapon *pStays = TestCarried( pPlayer, bSharedUsp ? szPrimary : "weapon_hkusp" );
	check( pStays != NULL && pPlayer->m_pActiveItem == pStays, "the other weapon is still carried and in hand" );
	if ( pStays && pStays->m_pWeaponContext )
		check( pStays->m_pWeaponContext->m_iClip == ( bSharedUsp ? iPrimClip : iUspClip ), "the other weapon keeps its magazine" );
	ALERT( at_console, "TFDROPRESERVE %s: reserve of the dropped type now %d, box %s=%d\n", rules, pPlayer->m_rgAmmo[iDroppedType], szDroppedAmmo, iInBox );
	ALERT( at_console, "TFDROPRESERVE %s: %s %s\n", rules, stage, fails ? "FAIL" : "PASS" );
}

// tf_test_emptyweapon <client#> <setup|owner|report> <arg>: P15k self-test of "an empty weapon stays in hand and is reloaded by hand" on the ACTIVE
// rules class (run it in single-player and on a listen server, on every client).
//  setup <a|b|c|d|f|g>  strip the player and build the case: a = AK-47 + USP, USP in hand, clip 0, no reserve; b = as a with 24 .45 ACP;
//                       c = AK-47 empty in hand, no reserve, USP carried; d = USP only, empty, no reserve; f = M3 empty, 8 shells;
//                       g = AWP zoomed, 1 round, 10 reserve
//  mode <semi|full-auto>  set the trigger mode of the weapon in hand; setup m = MAC-10 empty in hand with 90 reserve, USP carried
//  owner <auto|player|bot>  the test override of the empty-weapon policy (bot = today's automatic switch and reload)
//  press <reload|attack|attack2> [s]  hold that button on the server side for s seconds (default 0.1)
//  report <hold|switch|reload>  the weapon in hand, clip, reserve, reload state, owner; PASS / FAIL against the expected outcome
static char s_szEmptyCase[8];		// the last setup case
static char s_szEmptyClass[48];		// the class of the weapon the setup put in hand

static CBasePlayerWeapon *TestEmptyGive( CBasePlayer *pPlayer, const char *szClass, int iClip, int iReserve )
{
	pPlayer->GiveNamedItem( szClass );
	pPlayer->SelectItem( szClass, tf_weapon_switch::How::Instant );
	CBasePlayerWeapon *pWeapon = NULL;
	for ( int i = 0; i < MAX_ITEM_TYPES && !pWeapon; i++ )
		for ( CBasePlayerItem *pItem = pPlayer->m_rgpPlayerItems[i]; pItem; pItem = pItem->m_pNext )
			if ( FClassnameIs( pItem->pev, szClass ))
			{
				pWeapon = (CBasePlayerWeapon *)pItem->GetWeaponPtr();
				break;
			}
	if ( pWeapon && pWeapon->m_pWeaponContext )
	{
		CBaseWeaponContext *ctx = pWeapon->m_pWeaponContext.get();
		ctx->m_iClip = iClip;
		if ( ctx->m_iPrimaryAmmoType >= 0 )
			pPlayer->m_rgAmmo[ctx->m_iPrimaryAmmoType] = iReserve;
	}
	return pWeapon;
}

static void Cmd_TestEmptyWeapon_f( void )
{
	const char *rules = g_pGameRules->IsMultiplayer() ? "multiplayer" : "single-player";
	if ( CMD_ARGC() < 4 )
	{
		ALERT( at_console, "usage: tf_test_emptyweapon <client#> <setup|owner|report> <arg>\n" );
		return;
	}
	edict_t *pent = INDEXENT( atoi( CMD_ARGV( 1 )));
	if ( FNullEnt( pent ) || !( pent->v.flags & FL_CLIENT ))
	{
		ALERT( at_console, "TFEMPTYTEST %s: no such client\n", rules );
		return;
	}
	CBasePlayer *pPlayer = (CBasePlayer *)CBaseEntity::Instance( pent );
	const char *stage = CMD_ARGV( 2 );
	const char *arg = CMD_ARGV( 3 );

	if ( !strcmp( stage, "owner" ))
	{
		if ( !strcmp( arg, "auto" )) pPlayer->m_iTfDevEmptyOwner = -1;
		else if ( !strcmp( arg, "player" )) pPlayer->m_iTfDevEmptyOwner = 0;
		else if ( !strcmp( arg, "bot" )) pPlayer->m_iTfDevEmptyOwner = 1;
		else
		{
			ALERT( at_console, "usage: tf_test_emptyweapon <client#> <setup|owner|report> <arg>\n" );
			return;
		}
		ALERT( at_console, "TFEMPTYTEST %s: owner override %s\n", rules, arg );
		return;
	}
	if ( !strcmp( stage, "press" ))
	{
		// press <reload|attack|attack2> [seconds, default 0.1]: hold that button for the client on the server side (test build; for the second client of a listen server)
		const int mask = !strcmp( arg, "reload" ) ? IN_RELOAD : !strcmp( arg, "attack" ) ? IN_ATTACK : !strcmp( arg, "attack2" ) ? IN_ATTACK2 : 0;
		if ( !mask )
		{
			ALERT( at_console, "usage: tf_test_emptyweapon <client#> <setup|owner|report|press> <arg>\n" );
			return;
		}
		const float seconds = CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 0.1f;
		pPlayer->m_iTfDevForceButtons = mask;
		pPlayer->m_flTfDevForceUntil = gpGlobals->time + seconds;
		ALERT( at_console, "TFEMPTYTEST %s: client %s presses %s for %.2f s\n", rules, CMD_ARGV( 1 ), arg, seconds );
		return;
	}
	if ( !strcmp( stage, "mode" ))
	{
		// mode <semi|full-auto>: the trigger mode of the weapon in hand (AK-47 and MAC-10 have both since P15j)
		CBasePlayerWeapon *pWeapon = pPlayer->m_pActiveItem ? (CBasePlayerWeapon *)pPlayer->m_pActiveItem->GetWeaponPtr() : NULL;
		const int mode = !strcmp( arg, "semi" ) ? tf_trigger::kSemi : !strcmp( arg, "full-auto" ) ? tf_trigger::kFullAuto : 0;
		if ( !mode || !pWeapon || !pWeapon->m_pWeaponContext )
		{
			ALERT( at_console, "usage: tf_test_emptyweapon <client#> <setup|owner|report|press|mode> <arg>\n" );
			return;
		}
		const bool ok = pWeapon->m_pWeaponContext->SetTriggerMode( mode );
		ALERT( at_console, "TFEMPTYTEST %s: mode %s %s\n", rules, arg, ok ? "accepted" : "REFUSED" );
		return;
	}
	if ( !strcmp( stage, "setup" ))
	{
		const char c = arg[0];
		if ( !arg[0] || arg[1] || !strchr( "abcdfgm", c ))
		{
			ALERT( at_console, "usage: tf_test_emptyweapon <client#> <setup|owner|report> <arg>\n" );
			return;
		}
		pPlayer->RemoveAllItems( FALSE );
		const char *cls = "weapon_hkusp";
		switch ( c )
		{
		case 'a': TestEmptyGive( pPlayer, "weapon_ak47", 30, 90 ); TestEmptyGive( pPlayer, "weapon_hkusp", 0, 0 ); break;
		case 'b': TestEmptyGive( pPlayer, "weapon_ak47", 30, 90 ); TestEmptyGive( pPlayer, "weapon_hkusp", 0, 24 ); break;
		case 'c': cls = "weapon_ak47"; TestEmptyGive( pPlayer, "weapon_hkusp", 12, 24 ); TestEmptyGive( pPlayer, "weapon_ak47", 0, 0 ); break;
		case 'd': TestEmptyGive( pPlayer, "weapon_hkusp", 0, 0 ); break;
		case 'm': cls = "weapon_mac10"; TestEmptyGive( pPlayer, "weapon_hkusp", 12, 24 ); TestEmptyGive( pPlayer, "weapon_mac10", 0, 90 ); break;
		case 'f': cls = "weapon_m3"; TestEmptyGive( pPlayer, "weapon_m3", 0, 8 ); break;
		case 'g':
		{
			cls = "weapon_awp";
			CBasePlayerWeapon *pAwp = TestEmptyGive( pPlayer, "weapon_awp", 1, 10 );
			if ( pAwp && pAwp->m_pWeaponContext )
				pAwp->m_pWeaponContext->SecondaryAttack();	// zoom in, as the right mouse button does
			break;
		}
		}
		strcpy_s( s_szEmptyCase, sizeof( s_szEmptyCase ), arg );
		strcpy_s( s_szEmptyClass, sizeof( s_szEmptyClass ), cls );
		ALERT( at_console, "TFEMPTYTEST %s: setup %s, %s in hand\n", rules, arg, cls );
		return;
	}
	if ( !strcmp( stage, "report" ))
	{
		const bool wantHold = !strcmp( arg, "hold" ), wantSwitch = !strcmp( arg, "switch" ), wantReload = !strcmp( arg, "reload" );
		if ( !wantHold && !wantSwitch && !wantReload )
		{
			ALERT( at_console, "usage: tf_test_emptyweapon <client#> <setup|owner|report> <arg>\n" );
			return;
		}
		CBasePlayerWeapon *pWeapon = pPlayer->m_pActiveItem ? (CBasePlayerWeapon *)pPlayer->m_pActiveItem->GetWeaponPtr() : NULL;
		CBaseWeaponContext *ctx = pWeapon ? pWeapon->m_pWeaponContext.get() : NULL;
		const bool sameWeapon = pPlayer->m_pActiveItem && FClassnameIs( pPlayer->m_pActiveItem->pev, s_szEmptyClass );
		const int clip = ctx ? ctx->m_iClip : -1;
		const int reserve = ctx && ctx->m_iPrimaryAmmoType >= 0 ? pPlayer->m_rgAmmo[ctx->m_iPrimaryAmmoType] : -1;
		const bool inReload = ctx && ( ctx->m_fInReload || ctx->m_fInSpecialReload );
		const char *owner = pPlayer->m_iTfDevEmptyOwner < 0 ? "auto" : ( pPlayer->m_iTfDevEmptyOwner ? "bot" : "player" );
		ALERT( at_console, "TFEMPTYTEST %s: case %s in hand %s clip=%d reserve=%d inReload=%d owner=%s fov=%d\n", rules, s_szEmptyCase,
			pPlayer->m_pActiveItem ? STRING( pPlayer->m_pActiveItem->pev->classname ) : "(none)", clip, reserve, inReload ? 1 : 0, owner, pPlayer->m_iFOV );
		bool ok;
		if ( wantHold ) ok = sameWeapon && clip == 0 && !inReload;
		else if ( wantSwitch ) ok = pPlayer->m_pActiveItem && !sameWeapon;
		else ok = sameWeapon && ( inReload || clip > 0 );
		ALERT( at_console, "TFEMPTYTEST %s: report %s %s\n", rules, arg, ok ? "PASS" : "FAIL" );
		return;
	}
	ALERT( at_console, "usage: tf_test_emptyweapon <client#> <setup|owner|report> <arg>\n" );
}

// tf_test_weaponanim <client#> <setup|select|report|press|drop|ground> [arg]: P15p self-test of the named weapon animation set and the holster switch on the
// ACTIVE rules class (run it in single-player and on a listen server, on a human client and on a bot's client number).
//  setup <usp-ak|usp-ak-c4|usp-ak-5|ak-usp|usp-only|usp-empty|usp-5|usp-ak-empty>  strip the player, give the weapons (clears the drawn-before flag), set clip and reserve, select the USP at once
//  select <code|classname>  SelectItem( classname ) with the default Holster: exactly a key press on the server side
//  press <reload|attack> [s]  hold that button on the server side for s seconds (default 0.1)
//  setup none  strip the player (to pick up a dropped weapon next)
//  take  pick up the first weaponbox holding a USP (the weaponbox touch)
//  drop  the G key (drops the weapon in hand)
//  report  the weapon in hand, the pending switch, the player's next attack, the weapon animation and its label, the drawn flag, clip, reserve, reload
static int TestCountBoxes( const char *szClass, CWeaponBox **ppFirst );

static void Cmd_TestWeaponAnim_f( void )
{
	const char *rules = g_pGameRules->IsMultiplayer() ? "multiplayer" : "single-player";
	if ( CMD_ARGC() < 3 )
	{
		ALERT( at_console, "usage: tf_test_weaponanim <client#> <setup|select|report|press|drop|ground> [arg]\n" );
		return;
	}
	edict_t *pent = INDEXENT( atoi( CMD_ARGV( 1 )));
	if ( FNullEnt( pent ) || !( pent->v.flags & FL_CLIENT ))
	{
		ALERT( at_console, "TFWANIMTEST %s: no such client\n", rules );
		return;
	}
	CBasePlayer *pPlayer = (CBasePlayer *)CBaseEntity::Instance( pent );
	const char *stage = CMD_ARGV( 2 );
	const char *arg = CMD_ARGC() > 3 ? CMD_ARGV( 3 ) : "";

	if ( !strcmp( stage, "setup" ))
	{
		const bool ak = !strcmp( arg, "usp-ak" ) || !strcmp( arg, "usp-ak-empty" );
		const bool c4 = !strcmp( arg, "usp-ak-c4" );
		const bool ak5 = !strcmp( arg, "usp-ak-5" ), akUsp = !strcmp( arg, "ak-usp" );
		const bool none = !strcmp( arg, "none" );
		// P15ai: m3-usp (M3 8 + 32 and a USP), m3-usp-empty (0 + 32), m3-usp-5 (5 + 32), m3-noreserve (0 + 0), m3-full (8 + 32); the M3 ends in the hand
		int m3Clip = -1, m3Reserve = 32;
		if ( !strcmp( arg, "m3-usp" ) || !strcmp( arg, "m3-full" )) m3Clip = 8;
		else if ( !strcmp( arg, "m3-usp-empty" )) m3Clip = 0;
		else if ( !strcmp( arg, "m3-usp-5" )) m3Clip = 5;
		else if ( !strcmp( arg, "m3-noreserve" )) { m3Clip = 0; m3Reserve = 0; }
		// P15ak: the same five setups for the XM1014 (xm-usp 7 + 32, xm-usp-empty, xm-usp-5, xm-noreserve, xm-full)
		const char *shotgunClass = "weapon_m3", *shotgunName = "M3";
		if ( !strncmp( arg, "xm-", 3 ))
		{
			shotgunClass = "weapon_xm1014"; shotgunName = "XM1014";
			if ( !strcmp( arg, "xm-usp" ) || !strcmp( arg, "xm-full" )) m3Clip = XM1014_MAX_CLIP;
			else if ( !strcmp( arg, "xm-usp-empty" )) m3Clip = 0;
			else if ( !strcmp( arg, "xm-usp-5" )) m3Clip = 5;
			else if ( !strcmp( arg, "xm-noreserve" )) { m3Clip = 0; m3Reserve = 0; }
		}
		// P15ca.9: the Serbu with an AK-47 carried and the Serbu in hand: serbu-full 3 + 32, serbu-empty 0 + 32, serbu-1 1 + 32, serbu-noreserve 0 + 0
		int serbuClip = -1, serbuReserve = 32;
		if ( !strcmp( arg, "serbu-full" )) serbuClip = SERBU_MAX_CLIP;
		else if ( !strcmp( arg, "serbu-empty" )) serbuClip = 0;
		else if ( !strcmp( arg, "serbu-1" )) serbuClip = 1;
		else if ( !strcmp( arg, "serbu-noreserve" )) { serbuClip = 0; serbuReserve = 0; }
		const bool known = none || m3Clip >= 0 || serbuClip >= 0 || ak || c4 || ak5 || akUsp || !strcmp( arg, "usp-only" ) || !strcmp( arg, "usp-empty" ) || !strcmp( arg, "usp-5" );
		if ( !known )
		{
			ALERT( at_console, "usage: tf_test_weaponanim <client#> <setup|select|report|press|drop|ground> [arg]\n" );
			return;
		}
		const int clip = ( !strcmp( arg, "usp-empty" ) || !strcmp( arg, "usp-ak-empty" )) ? 0 : ( !strcmp( arg, "usp-5" ) || ak5 ) ? 5 : 12;
		pPlayer->RemoveAllItems( FALSE );
		if ( none )
		{
			ALERT( at_console, "TFWANIMTEST %s: setup none, nothing carried\n", rules );
			return;
		}
		if ( serbuClip >= 0 )
		{
			TestEmptyGive( pPlayer, "weapon_ak47", 30, 90 );
			TestEmptyGive( pPlayer, "weapon_serbu", serbuClip, serbuReserve );
			ALERT( at_console, "TFWANIMTEST %s: setup %s, Serbu in hand clip=%d reserve=%d, AK-47 carried\n", rules, arg, serbuClip, serbuReserve );
			return;
		}
		if ( m3Clip >= 0 )
		{
			TestEmptyGive( pPlayer, "weapon_hkusp", 12, 24 );
			TestEmptyGive( pPlayer, shotgunClass, m3Clip, m3Reserve );
			ALERT( at_console, "TFWANIMTEST %s: setup %s, %s in hand clip=%d reserve=%d, USP carried\n", rules, arg, shotgunName, m3Clip, m3Reserve );
			return;
		}
		if ( akUsp )
		{
			// the USP is carried but never drawn: the AK-47 goes into the hand last
			TestEmptyGive( pPlayer, "weapon_hkusp", clip, 24 );
			TestEmptyGive( pPlayer, "weapon_ak47", 30, 90 );
			ALERT( at_console, "TFWANIMTEST %s: setup %s, AK-47 in hand, USP carried and not drawn yet\n", rules, arg );
			return;
		}
		if ( ak || c4 || ak5 )
			TestEmptyGive( pPlayer, "weapon_ak47", 30, 90 );
		if ( c4 )
			TestEmptyGive( pPlayer, "weapon_c4", 0, 0 );
		TestEmptyGive( pPlayer, "weapon_hkusp", clip, 24 );
		ALERT( at_console, "TFWANIMTEST %s: setup %s, USP in hand clip=%d\n", rules, arg, clip );
		return;
	}
	if ( !strcmp( stage, "scopedgive" ))
	{
		// P15ce.5: scopedgive <weapon_class>: strip, give a USP and that scoped weapon (full clip, reserve 30), the scoped weapon in hand
		if ( strncmp( arg, "weapon_", 7 ))
		{
			ALERT( at_console, "usage: tf_test_weaponanim <client#> scopedgive <weapon_class>\n" );
			return;
		}
		pPlayer->RemoveAllItems( FALSE );
		TestEmptyGive( pPlayer, "weapon_hkusp", 12, 24 );
		TestEmptyGive( pPlayer, arg, 10, 30 );
		ALERT( at_console, "TFWANIMTEST %s: scopedgive %s, in hand %s\n", rules, arg, pPlayer->m_pActiveItem ? STRING( pPlayer->m_pActiveItem->pev->classname ) : "(none)" );
		return;
	}
	if ( !strcmp( stage, "scopedzoom" ))
	{
		// press the zoom (secondary attack) on the server side once
		pPlayer->m_iTfDevForceButtons = IN_ATTACK2;
		pPlayer->m_flTfDevForceUntil = gpGlobals->time + 0.1f;
		ALERT( at_console, "TFWANIMTEST %s: scopedzoom pressed\n", rules );
		return;
	}
	if ( !strcmp( stage, "scopedcheck" ))
	{
		// scopedcheck <0|1> [label]: the player's FOV must be zoomed (1) or not (0) right now
		const bool expect = atoi( arg ) != 0;
		const bool zoomed = tf_scope::IsZoomedFov( pPlayer->pev->fov );
		ALERT( at_console, "TFWANIMTEST %s: scopedcheck %s fov=%.0f zoomed=%d expect=%d active=%s %s\n", rules, CMD_ARGC() > 4 ? CMD_ARGV( 4 ) : "-", pPlayer->pev->fov, zoomed ? 1 : 0, expect ? 1 : 0,
			pPlayer->m_pActiveItem ? STRING( pPlayer->m_pActiveItem->pev->classname ) : "(none)", zoomed == expect ? "PASS" : "FAIL" );
		return;
	}
	if ( !strcmp( stage, "select" ))
	{
		char cls[48];
		if ( !strncmp( arg, "weapon_", 7 ))
			strcpy_s( cls, sizeof( cls ), arg );
		else if ( !strcmp( arg, "hk-usp" ))
			strcpy_s( cls, sizeof( cls ), "weapon_hkusp" );
		else
			sprintf_s( cls, sizeof( cls ), "weapon_%s", arg );
		ALERT( at_console, "TFWANIMTEST %s: select %s\n", rules, cls );
		pPlayer->SelectItem( cls );	// the default Holster, as a key press
		return;
	}
	if ( !strcmp( stage, "press" ))
	{
		const int mask = !strcmp( arg, "reload" ) ? IN_RELOAD : !strcmp( arg, "attack" ) ? IN_ATTACK : 0;
		if ( !mask )
		{
			ALERT( at_console, "usage: tf_test_weaponanim <client#> <setup|select|report|press|drop|ground> [arg]\n" );
			return;
		}
		const float seconds = CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 0.1f;
		pPlayer->m_iTfDevForceButtons = mask;
		pPlayer->m_flTfDevForceUntil = gpGlobals->time + seconds;
		ALERT( at_console, "TFWANIMTEST %s: client %s presses %s for %.2f s\n", rules, CMD_ARGV( 1 ), arg, seconds );
		return;
	}
	if ( !strcmp( stage, "take" ))
	{
		// take: the client picks up the first weaponbox holding a USP (as walking onto it does; the weaponbox touch rules apply)
		CWeaponBox *pBox = NULL;
		if ( !TestCountBoxes( "weapon_hkusp", &pBox ) || !pBox )
		{
			ALERT( at_console, "TFWANIMTEST %s: take: no weaponbox with a USP\n", rules );
			return;
		}
		( (CBaseEntity *)pBox )->Touch( pPlayer );
		ALERT( at_console, "TFWANIMTEST %s: take, now holding %s\n", rules, pPlayer->m_pActiveItem ? STRING( pPlayer->m_pActiveItem->pev->classname ) : "(none)" );
		return;
	}
	if ( !strcmp( stage, "ground" ))
	{
		// P15p B: ground <empty|loaded>: strip, give a USP with that clip, drop it, and check the weaponbox's p_ pose (pev->sequence) against the clip
		const bool empty = !strcmp( arg, "empty" );
		if ( !empty && strcmp( arg, "loaded" ))
		{
			ALERT( at_console, "usage: tf_test_weaponanim <client#> ground <empty|loaded>\n" );
			return;
		}
		pPlayer->RemoveAllItems( FALSE );
		TestEmptyGive( pPlayer, "weapon_hkusp", empty ? 0 : 12, 24 );
		pPlayer->DropPlayerItem( "" );
		CWeaponBox *pBox = NULL;
		{	// the newest box (the highest entity index) is the one just dropped
			CBaseEntity *pEnt = NULL;
			while (( pEnt = UTIL_FindEntityByClassname( pEnt, "weaponbox" )) != NULL )
				if ( !( pEnt->pev->flags & FL_KILLME ) && ( !pBox || pEnt->entindex() > pBox->entindex()))
					pBox = (CWeaponBox *)pEnt;
		}
		if ( !pBox )
		{
			ALERT( at_console, "TFWANIMTEST %s: ground %s FAIL no weaponbox\n", rules, arg );
			return;
		}
		const studiohdr_t *hdr = TF_ServerStudioHeader( STRING( pBox->pev->model ));
		const int expect = tf_weapon_pose::PoseSequence( hdr, empty );
		ALERT( at_console, "TFWANIMTEST %s: ground %s box=%d model=%s seq=%d expect=%d %s\n", rules, arg, pBox->entindex(), STRING( pBox->pev->model ), pBox->pev->sequence, expect,
			pBox->pev->sequence == expect && ( !hdr || empty == ( expect != 0 ) || expect == 0 ) ? "PASS" : "FAIL" );
		return;
	}
	if ( !strcmp( stage, "drop" ))
	{
		pPlayer->DropPlayerItem( "" );
		ALERT( at_console, "TFWANIMTEST %s: drop, now holding %s\n", rules, pPlayer->m_pActiveItem ? STRING( pPlayer->m_pActiveItem->pev->classname ) : "(none)" );
		return;
	}
	if ( !strcmp( stage, "report" ))
	{
		CBasePlayerWeapon *pWeapon = pPlayer->m_pActiveItem ? (CBasePlayerWeapon *)pPlayer->m_pActiveItem->GetWeaponPtr() : NULL;
		CBaseWeaponContext *ctx = pWeapon ? pWeapon->m_pWeaponContext.get() : NULL;
		const char *label = "-";
		if ( ctx && ctx->UsesNamedAnims())
		{
			const tf_weapon_anim::AnimSet &set = ctx->NamedAnims();
			for ( int r = 0; r < tf_weapon_anim::kRoleCount; r++ )
				if ( set.seq[r] == pPlayer->pev->weaponanim )
				{
					label = tf_weapon_anim::RoleLabel( (tf_weapon_anim::Role)r );
					break;
				}
		}
		if ( ctx && ctx->UsesShotgunAnims())	// P15ai: the reload stages come from the shotgun set
		{
			const tf_weapon_anim::ShotgunAnimSet &sset = ctx->ShotgunAnims();
			for ( int r = 0; r < tf_weapon_anim::kShotgunRoleCount; r++ )
				if ( sset.seq[r] == pPlayer->pev->weaponanim )
				{
					label = tf_weapon_anim::ShotgunRoleLabel( (tf_weapon_anim::ShotgunRole)r );
					break;
				}
		}
		const CM3WeaponContext *m3ctx = ctx && ctx->m_iId == WEAPON_M3 ? static_cast<const CM3WeaponContext *>( ctx ) : NULL;
		const CXM1014WeaponContext *xmctx = ctx && ctx->m_iId == WEAPON_XM1014 ? static_cast<const CXM1014WeaponContext *>( ctx ) : NULL;	// P15ak
		const CSerbuWeaponContext *sbctx = ctx && ctx->m_iId == WEAPON_SERBU ? static_cast<const CSerbuWeaponContext *>( ctx ) : NULL;	// P15ca.9
		ALERT( at_console, "TFWANIMTEST %s: hand=%s pending=%d nextAttack=%.3f anim=%d(%s) drawn=%d clip=%d reserve=%d inReload=%d poseBits=%d animEmpty=%d fromEmpty=%d phase=%d\n", rules,
			pPlayer->m_pActiveItem ? STRING( pPlayer->m_pActiveItem->pev->classname ) : "(none)", pPlayer->TF_PendingSwitchId(), pPlayer->m_flNextAttack,
			pPlayer->pev->weaponanim, label, ctx ? ctx->m_fDrawnBefore : -1, ctx ? ctx->m_iClip : -1,
			ctx && ctx->m_iPrimaryAmmoType >= 0 ? pPlayer->m_rgAmmo[ctx->m_iPrimaryAmmoType] : -1, ctx && ctx->m_fInReload ? 1 : 0, pPlayer->TF_WeaponPoseBits(), ctx && ctx->IsAnimEmpty() ? 1 : 0,
			m3ctx ? m3ctx->m_fReloadFromEmpty : xmctx ? xmctx->m_fReloadFromEmpty : sbctx ? sbctx->m_fReloadFromEmpty : -1, ctx ? ctx->m_fInSpecialReload : -1 );
		return;
	}
	ALERT( at_console, "usage: tf_test_weaponanim <client#> <setup|select|report|press|drop|ground> [arg]\n" );
}

// P14z2: the live weaponboxes that hold a given weapon class (NULL class = every box); ppFirst gets the first match
static int TestCountBoxes( const char *szClass, CWeaponBox **ppFirst )
{
	int n = 0;
	CBaseEntity *pEnt = NULL;
	while (( pEnt = UTIL_FindEntityByClassname( pEnt, "weaponbox" )) != NULL )
	{
		if ( pEnt->pev->flags & FL_KILLME )
			continue;
		CWeaponBox *pBox = (CWeaponBox *)pEnt;
		bool match = ( szClass == NULL );
		for ( int i = 0; !match && i < MAX_ITEM_TYPES; i++ )
			for ( CBasePlayerItem *pItem = pBox->m_rgpPlayerItems[i]; pItem; pItem = pItem->m_pNext )
				if ( FClassnameIs( pItem->pev, szClass ))
					match = true;
		if ( match )
		{
			if ( ppFirst && !n ) *ppFirst = pBox;
			n++;
		}
	}
	return n;
}

// tf_test_droprepick <client#> [setup | tobox | strip | report | touch]: P14z2 self-test, on the ACTIVE rules class (single-player or listen server).
//  (no stage)  synchronous: AK-47 + USP, drop both in a row, put both boxes under the dropper's feet on the ground, touch them: both boxes
//              stay, the player is empty-handed. In multiplayer a second client touches them at once and takes them.
//  tobox       move the client onto the first weaponbox in the world (the engine touch then runs as in play)
//  strip       take every weapon from the client (the second player of the live multiplayer run)
//  setup       strip the client, give AK-47 + USP (the live run then uses the real `drop` command twice, a moment apart)
//  report      log the boxes in the world and what the client carries
//  touch       touch every box in the world as the client, now (run it after the repick delay: the dropper takes them back)
static void Cmd_TestDropRepick_f( void )
{
	if ( CMD_ARGC() < 2 )
	{
		ALERT( at_console, "usage: tf_test_droprepick <client#> [setup|strip|report|touch]\n" );
		return;
	}
	CBasePlayer *pPlayer = TestClientArg( 1 );
	if ( !pPlayer )
		return;

	const char *rules = g_pGameRules->IsMultiplayer() ? "multiplayer" : "single-player";
	const char *stage = CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "";

	if ( !strcmp( stage, "setup" ))
	{
		for ( CBaseEntity *pLeft = UTIL_FindEntityByClassname( NULL, "weaponbox" ); pLeft; pLeft = UTIL_FindEntityByClassname( pLeft, "weaponbox" ))
			UTIL_Remove( pLeft );
		pPlayer->RemoveAllItems( FALSE );
		pPlayer->GiveNamedItem( "weapon_ak47" );
		pPlayer->GiveNamedItem( "weapon_hkusp" );
		pPlayer->SelectItem( "weapon_ak47", tf_weapon_switch::How::Instant );
		ALERT( at_console, "TFDROPREPICK %s: setup, carrying AK-47 + USP\n", rules );
		return;
	}
	if ( !strcmp( stage, "tobox" ))
	{
		CBaseEntity *pBox = UTIL_FindEntityByClassname( NULL, "weaponbox" );
		if ( pBox )
		{
			pPlayer->SetAbsOrigin( pBox->GetAbsOrigin() + Vector( 0, 0, 18 ));
			pPlayer->SetAbsVelocity( g_vecZero );
		}
		ALERT( at_console, "TFDROPREPICK %s: t=%.2f client %s moved onto the first box (%s)\n", rules, gpGlobals->time, CMD_ARGV( 1 ), pBox ? "found" : "no box" );
		return;
	}
	if ( !strcmp( stage, "strip" ))
	{
		pPlayer->RemoveAllItems( FALSE );
		ALERT( at_console, "TFDROPREPICK %s: client %s stripped\n", rules, CMD_ARGV( 1 ));
		return;
	}
	if ( !strcmp( stage, "report" ))
	{
		ALERT( at_console, "TFDROPREPICK %s: t=%.2f boxes-in-world=%d (ak47=%d usp=%d) carrying ak47=%d usp=%d in-hand=%s\n", rules, gpGlobals->time,
			TestCountBoxes( NULL, NULL ), TestCountBoxes( "weapon_ak47", NULL ), TestCountBoxes( "weapon_hkusp", NULL ),
			pPlayer->HasNamedPlayerItem( "weapon_ak47" ) ? 1 : 0, pPlayer->HasNamedPlayerItem( "weapon_hkusp" ) ? 1 : 0,
			pPlayer->m_pActiveItem ? STRING( pPlayer->m_pActiveItem->pev->classname ) : "nothing" );
		for ( CBaseEntity *pBx = UTIL_FindEntityByClassname( NULL, "weaponbox" ); pBx; pBx = UTIL_FindEntityByClassname( pBx, "weaponbox" ))
			ALERT( at_console, "TFDROPREPICK   box at (%.0f %.0f %.0f) dist %.0f onground=%d\n", pBx->GetAbsOrigin().x, pBx->GetAbsOrigin().y, pBx->GetAbsOrigin().z,
				( pBx->GetAbsOrigin() - pPlayer->GetAbsOrigin() ).Length(), ( pBx->pev->flags & FL_ONGROUND ) ? 1 : 0 );
		return;
	}
	if ( !strcmp( stage, "touch" ))
	{
		CBaseEntity *pEnt = NULL;
		while (( pEnt = UTIL_FindEntityByClassname( pEnt, "weaponbox" )) != NULL )
		{
			if ( pEnt->pev->flags & FL_KILLME )
				continue;
			pEnt->pev->flags |= FL_ONGROUND;
			pEnt->Touch( pPlayer );
		}
		ALERT( at_console, "TFDROPREPICK %s: t=%.2f touched every box, boxes-in-world=%d carrying ak47=%d usp=%d\n", rules, gpGlobals->time,
			TestCountBoxes( NULL, NULL ), pPlayer->HasNamedPlayerItem( "weapon_ak47" ) ? 1 : 0, pPlayer->HasNamedPlayerItem( "weapon_hkusp" ) ? 1 : 0 );
		return;
	}

	int fails = 0;
	auto check = [&]( bool ok, const char *what )
	{
		ALERT( at_console, "TFDROPREPICK %s: %s %s\n", rules, ok ? "ok  " : "FAIL", what );
		if ( !ok ) fails++;
	};

	// clear earlier boxes so the counts are this test's
	CBaseEntity *pOld = NULL;
	while (( pOld = UTIL_FindEntityByClassname( pOld, "weaponbox" )) != NULL )
		UTIL_Remove( pOld );

	pPlayer->RemoveAllItems( FALSE );
	pPlayer->GiveNamedItem( "weapon_ak47" );
	pPlayer->GiveNamedItem( "weapon_hkusp" );
	pPlayer->SelectItem( "weapon_ak47", tf_weapon_switch::How::Instant );
	pPlayer->DropPlayerItem( "weapon_ak47" );
	pPlayer->DropPlayerItem( "weapon_hkusp" );
	CWeaponBox *pAk = NULL, *pUsp = NULL;
	check( TestCountBoxes( "weapon_ak47", &pAk ) == 1 && TestCountBoxes( "weapon_hkusp", &pUsp ) == 1, "two drops in a row made two boxes" );
	check( pPlayer->m_pActiveItem == NULL, "player is empty-handed after the two drops" );
	if ( !pAk || !pUsp )
	{
		ALERT( at_console, "TFDROPREPICK %s: FAIL\n", rules );
		return;
	}

	// the case that broke: both boxes at the dropper's feet, on the ground, touched at once
	CWeaponBox *boxes[2] = { pAk, pUsp };
	for ( CWeaponBox *pBox : boxes )
	{
		pBox->SetAbsOrigin( pPlayer->GetAbsOrigin() );
		pBox->SetAbsVelocity( g_vecZero );
		pBox->pev->flags |= FL_ONGROUND;
		( (CBaseEntity *)pBox )->Touch( pPlayer );
	}
	check( TestCountBoxes( "weapon_ak47", NULL ) == 1 && TestCountBoxes( "weapon_hkusp", NULL ) == 1, "dropper touching both boxes: both stay on the ground" );
	check( !pPlayer->HasNamedPlayerItem( "weapon_ak47" ) && !pPlayer->HasNamedPlayerItem( "weapon_hkusp" ) && pPlayer->m_pActiveItem == NULL, "dropper is still empty-handed" );

	// the pure rule: the dropper waits until the delay ends, everyone else never waits
	check( !tf_loadout::MayTakeDroppedBox( true, 10.0f, 11.0f ) && tf_loadout::MayTakeDroppedBox( true, 11.0f, 11.0f ) && tf_loadout::MayTakeDroppedBox( true, 12.0f, 11.0f ), "MayTakeDroppedBox: the dropper waits for the delay, then may" );
	check( tf_loadout::MayTakeDroppedBox( false, 10.0f, 11.0f ), "MayTakeDroppedBox: another player may at once" );

	// after the delay the dropper takes both boxes back (the delay is made over here; the live run waits it out in real time)
	for ( CWeaponBox *pBox : boxes )
	{
		pBox->m_flDropperNoTakeUntil = gpGlobals->time;
		( (CBaseEntity *)pBox )->Touch( pPlayer );
	}
	check( pPlayer->HasNamedPlayerItem( "weapon_ak47" ) && pPlayer->HasNamedPlayerItem( "weapon_hkusp" ) && TestCountBoxes( NULL, NULL ) == 0, "after the delay the dropper picks both boxes up again" );

	// drop both again for the other-player check
	pPlayer->SelectItem( "weapon_ak47", tf_weapon_switch::How::Instant );
	pPlayer->DropPlayerItem( "weapon_ak47" );
	pPlayer->DropPlayerItem( "weapon_hkusp" );
	pAk = pUsp = NULL;
	check( TestCountBoxes( "weapon_ak47", &pAk ) == 1 && TestCountBoxes( "weapon_hkusp", &pUsp ) == 1 && pPlayer->m_pActiveItem == NULL, "dropped both again, empty-handed" );
	if ( !pAk || !pUsp )
	{
		ALERT( at_console, "TFDROPREPICK %s: FAIL\n", rules );
		return;
	}
	boxes[0] = pAk;
	boxes[1] = pUsp;
	for ( CWeaponBox *pBox : boxes )
	{
		pBox->SetAbsOrigin( pPlayer->GetAbsOrigin() );
		pBox->SetAbsVelocity( g_vecZero );
		pBox->pev->flags |= FL_ONGROUND;
	}

	// another player takes them at once (multiplayer only: single-player has one player)
	CBasePlayer *pOther = NULL;
	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *pCand = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if ( pCand && pCand != pPlayer && pCand->IsAlive() )
		{
			pOther = pCand;
			break;
		}
	}
	if ( pOther )
	{
		pOther->RemoveAllItems( FALSE );
		for ( CWeaponBox *pBox : boxes )
			( (CBaseEntity *)pBox )->Touch( pOther );
		check( pOther->HasNamedPlayerItem( "weapon_ak47" ) && pOther->HasNamedPlayerItem( "weapon_hkusp" ), "another player picks both boxes up at once" );
		check( TestCountBoxes( NULL, NULL ) == 0, "both boxes are gone after the other player took them" );
		pOther->RemoveAllItems( FALSE );
	}
	else
		ALERT( at_console, "TFDROPREPICK %s: skip another-player pickup (only one player in this game)\n", rules );

	// leave no test boxes in the world
	for ( CBaseEntity *pLeft = UTIL_FindEntityByClassname( NULL, "weaponbox" ); pLeft; pLeft = UTIL_FindEntityByClassname( pLeft, "weaponbox" ))
		UTIL_Remove( pLeft );

	ALERT( at_console, "TFDROPREPICK %s: %s\n", rules, fails ? "FAIL" : "PASS" );
}

// P15x: the weapon instance of a class a player carries (NULL = none), and the same inside a weaponbox
static CBasePlayerWeapon *TestCarriedWeapon( CBasePlayer *pPlayer, const char *classname )
{
	for ( int slot = 0; slot < MAX_ITEM_TYPES; slot++ )
		for ( CBasePlayerItem *pItem = pPlayer->m_rgpPlayerItems[slot]; pItem; pItem = pItem->m_pNext )
			if ( FClassnameIs( pItem->pev, classname ))
				return dynamic_cast<CBasePlayerWeapon *>( pItem );
	return NULL;
}

static CBasePlayerWeapon *TestBoxWeapon( CWeaponBox *pBox, const char *classname )
{
	if ( !pBox )
		return NULL;
	for ( int slot = 0; slot < MAX_ITEM_TYPES; slot++ )
		for ( CBasePlayerItem *pItem = pBox->m_rgpPlayerItems[slot]; pItem; pItem = pItem->m_pNext )
			if ( FClassnameIs( pItem->pev, classname ))
				return dynamic_cast<CBasePlayerWeapon *>( pItem );
	return NULL;
}

static int TestRpmOf( CBasePlayerWeapon *pWeapon )
{
	if ( !pWeapon || !pWeapon->m_pWeaponContext )
		return -1;
	const CBasePlayerGun *gun = pWeapon->m_pWeaponContext->AsGun();	// P15az.4
	return gun ? gun->RateOfFire() : tf_rate_of_fire::kUndefined;
}

// tf_test_rof <client#> [setup [rpm] | report]: P15x self-test of the per-instance rate of fire, on the ACTIVE rules class (single-player or listen server).
//  (no stage)  synchronous: give AUG + USP (AUG rpm in 650..750, USP 0); drop the AUG with the USP carried and take it back (same rpm, D-a); a duplicate AUG
//              pick-up keeps the carried rpm (D-b); 30 strip + give cycles stay in range and are random; tf_dev_rof_force 712 / 900 / 0.
//  setup [rpm] strip the client and give AUG + USP (a forced rpm when given), for the live runs
//  report      log the rpm of the AUG the client carries and of every AUG box in the world
static void Cmd_TestRof_f( void )
{
	if ( CMD_ARGC() < 2 )
	{
		ALERT( at_console, "usage: tf_test_rof <client#> [setup [rpm] | report]\n" );
		return;
	}
	CBasePlayer *pPlayer = TestClientArg( 1 );
	if ( !pPlayer )
		return;

	const char *rules = g_pGameRules->IsMultiplayer() ? "multiplayer" : "single-player";
	const char *stage = CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "";

	if ( !strcmp( stage, "setup" ))
	{
		for ( CBaseEntity *pLeft = UTIL_FindEntityByClassname( NULL, "weaponbox" ); pLeft; pLeft = UTIL_FindEntityByClassname( pLeft, "weaponbox" ))
			UTIL_Remove( pLeft );
		pPlayer->RemoveAllItems( FALSE );
		if ( CMD_ARGC() > 3 )
			CVAR_SET_FLOAT( "tf_dev_rof_force", (float)atoi( CMD_ARGV( 3 )));
		pPlayer->GiveNamedItem( "weapon_aug" );
		pPlayer->GiveNamedItem( "weapon_hkusp" );
		CVAR_SET_FLOAT( "tf_dev_rof_force", 0.0f );
		pPlayer->SelectItem( "weapon_aug", tf_weapon_switch::How::Instant );
		ALERT( at_console, "TFROFTEST %s: setup, carrying AUG A3 (rpm %d) + USP\n", rules, TestRpmOf( TestCarriedWeapon( pPlayer, "weapon_aug" )));
		return;
	}
	if ( !strcmp( stage, "report" ))
	{
		ALERT( at_console, "TFROFTEST %s: t=%.2f carrying aug rpm=%d usp rpm=%d\n", rules, gpGlobals->time,
			TestRpmOf( TestCarriedWeapon( pPlayer, "weapon_aug" )), TestRpmOf( TestCarriedWeapon( pPlayer, "weapon_hkusp" )));
		for ( CBaseEntity *pBx = UTIL_FindEntityByClassname( NULL, "weaponbox" ); pBx; pBx = UTIL_FindEntityByClassname( pBx, "weaponbox" ))
			ALERT( at_console, "TFROFTEST %s:   box aug rpm=%d\n", rules, TestRpmOf( TestBoxWeapon( (CWeaponBox *)pBx, "weapon_aug" )));
		return;
	}

	int fails = 0;
	auto check = [&]( bool ok, const char *what )
	{
		ALERT( at_console, "TFROFTEST %s: %s %s\n", rules, ok ? "ok  " : "FAIL", what );
		if ( !ok ) fails++;
	};
	CVAR_SET_FLOAT( "tf_dev_rof_force", 0.0f );
	for ( CBaseEntity *pOld = UTIL_FindEntityByClassname( NULL, "weaponbox" ); pOld; pOld = UTIL_FindEntityByClassname( pOld, "weaponbox" ))
		UTIL_Remove( pOld );

	// a new AUG gets an rpm in range, the USP none
	pPlayer->RemoveAllItems( FALSE );
	pPlayer->GiveNamedItem( "weapon_aug" );
	pPlayer->GiveNamedItem( "weapon_hkusp" );
	pPlayer->SelectItem( "weapon_aug", tf_weapon_switch::How::Instant );
	CBasePlayerWeapon *pAug = TestCarriedWeapon( pPlayer, "weapon_aug" );
	const int rpm = TestRpmOf( pAug );
	check( pAug && rpm >= AUGA3_MIN_RPM && rpm <= AUGA3_MAX_RPM, "a given AUG A3 has a picked rpm in 650..750" );
	check( TestRpmOf( TestCarriedWeapon( pPlayer, "weapon_hkusp" )) == 0, "the USP (no range) has no rpm" );
	ALERT( at_console, "TFROFTEST %s: AUG rpm %d\n", rules, rpm );

	// drop with the USP still carried; the box holds the same instance; the dropper takes it back after the delay: the same rpm (D-a)
	pPlayer->DropPlayerItem( "weapon_aug" );
	CWeaponBox *pBox = NULL;
	check( TestCountBoxes( "weapon_aug", &pBox ) == 1 && TestBoxWeapon( pBox, "weapon_aug" ) == pAug && TestRpmOf( pAug ) == rpm, "the dropped box holds the same AUG instance with the same rpm" );
	check( pPlayer->HasNamedPlayerItem( "weapon_hkusp" ) && pPlayer->m_pActiveItem != NULL, "the USP is still carried and in hand after the drop" );
	if ( pBox )
	{
		pBox->SetAbsOrigin( pPlayer->GetAbsOrigin() );
		pBox->SetAbsVelocity( g_vecZero );
		pBox->pev->flags |= FL_ONGROUND;
		pBox->m_flDropperNoTakeUntil = gpGlobals->time;
		( (CBaseEntity *)pBox )->Touch( pPlayer );
	}
	check( TestCarriedWeapon( pPlayer, "weapon_aug" ) == pAug && TestRpmOf( pAug ) == rpm && pPlayer->HasNamedPlayerItem( "weapon_hkusp" ), "the re-picked AUG is the same instance with the same rpm (kept, not re-rolled)" );

	// a duplicate while carrying one only takes ammo (D-b)
	pPlayer->GiveNamedItem( "weapon_aug" );
	check( TestCarriedWeapon( pPlayer, "weapon_aug" ) == pAug && TestRpmOf( pAug ) == rpm, "a second weapon_aug while carrying one leaves the carried rpm unchanged" );

	// every new instance is random and in range
	bool inRange = true;
	int distinct = 0, seen[2048] = {};
	for ( int i = 0; i < 30; i++ )
	{
		pPlayer->RemoveAllItems( FALSE );
		pPlayer->GiveNamedItem( "weapon_aug" );
		const int v = TestRpmOf( TestCarriedWeapon( pPlayer, "weapon_aug" ));
		inRange = inRange && v >= AUGA3_MIN_RPM && v <= AUGA3_MAX_RPM;
		if ( v >= 0 && v < 2048 && !seen[v]++ )
			distinct++;
	}
	check( inRange && distinct >= 2, "30 strip + give cycles: every rpm is in range and at least 2 distinct values appear (random)" );
	ALERT( at_console, "TFROFTEST %s: %d distinct rpm values in 30 picks\n", rules, distinct );

	// the forced rpm (test build): clamped into the range
	CVAR_SET_FLOAT( "tf_dev_rof_force", 712.0f );
	pPlayer->RemoveAllItems( FALSE );
	pPlayer->GiveNamedItem( "weapon_aug" );
	check( TestRpmOf( TestCarriedWeapon( pPlayer, "weapon_aug" )) == 712, "tf_dev_rof_force 712 -> a fresh give has rpm 712" );
	CVAR_SET_FLOAT( "tf_dev_rof_force", 900.0f );
	pPlayer->RemoveAllItems( FALSE );
	pPlayer->GiveNamedItem( "weapon_aug" );
	check( TestRpmOf( TestCarriedWeapon( pPlayer, "weapon_aug" )) == 750, "tf_dev_rof_force 900 -> clamped to 750" );
	CVAR_SET_FLOAT( "tf_dev_rof_force", 0.0f );

	// another player takes the dropped AUG (multiplayer only): it keeps the host's rpm
	CBasePlayer *pOther = NULL;
	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *pCand = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if ( pCand && pCand != pPlayer && pCand->IsAlive() )
		{
			pOther = pCand;
			break;
		}
	}
	if ( pOther )
	{
		pPlayer->RemoveAllItems( FALSE );
		pPlayer->GiveNamedItem( "weapon_aug" );
		pPlayer->GiveNamedItem( "weapon_hkusp" );
		CBasePlayerWeapon *pMine = TestCarriedWeapon( pPlayer, "weapon_aug" );
		const int mine = TestRpmOf( pMine );
		pPlayer->SelectItem( "weapon_aug", tf_weapon_switch::How::Instant );
		pPlayer->DropPlayerItem( "weapon_aug" );
		CWeaponBox *pBox2 = NULL;
		pOther->RemoveAllItems( FALSE );
		if ( TestCountBoxes( "weapon_aug", &pBox2 ) == 1 && pBox2 )
		{
			pBox2->SetAbsOrigin( pOther->GetAbsOrigin() );
			pBox2->SetAbsVelocity( g_vecZero );
			pBox2->pev->flags |= FL_ONGROUND;
			( (CBaseEntity *)pBox2 )->Touch( pOther );
		}
		check( TestCarriedWeapon( pOther, "weapon_aug" ) == pMine && TestRpmOf( pMine ) == mine && mine > 0, "another player picking up the dropped AUG keeps its rpm (same instance)" );
		pOther->RemoveAllItems( FALSE );
	}
	else
		ALERT( at_console, "TFROFTEST %s: skip another-player pick-up (only one player in this game)\n", rules );

	for ( CBaseEntity *pLeft = UTIL_FindEntityByClassname( NULL, "weaponbox" ); pLeft; pLeft = UTIL_FindEntityByClassname( pLeft, "weaponbox" ))
		UTIL_Remove( pLeft );
	ALERT( at_console, "TFROFTEST %s: %s\n", rules, fails ? "FAIL" : "PASS" );
}
// tf_test_eye <client#> [team | teamcheck | report]: P15z self-test of the per-model eye heights, on the ACTIVE rules class (single-player or listen server).
//  (no stage)  the store holds every precached player model computed once; a repeated precache does not compute again; the client's physinfo key equals the store key of its model;
//              a standing player has the stand height; a model that was never precached gets the stock key (AC18); the NPC players keep 28 / 12 (AC13)
//  team        (team modes) moves the client to the other team: the model changes at the respawn; run `teamcheck` after the respawn
//  teamcheck   the key equals the new model's store entry, nothing was computed again (AC8)
//  report      every store entry and every client's key and view_ofs.z
static int g_eyeTestModelBefore = 0;
static void Cmd_TestEye_f( void )
{
	if ( CMD_ARGC() < 2 )
	{
		ALERT( at_console, "usage: tf_test_eye <client#> [team | teamcheck | report]\n" );
		return;
	}
	CBasePlayer *pPlayer = TestClientArg( 1 );
	if ( !pPlayer )
		return;
	const char *rules = g_pGameRules->IsMultiplayer() ? "multiplayer" : "single-player";
	const char *stage = CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "";
	auto keyOf = []( CBasePlayer *p ) -> const char * { return g_engfuncs.pfnInfoKeyValue( (char *)g_engfuncs.pfnGetPhysicsInfoString( p->edict()), (char *)tf_eye::kPhysKey ); };

	if ( !strcmp( stage, "report" ))
	{
		for ( int i = 0; i < tf_eye_server::EntryCount(); i++ )
		{
			const tf_eye_model::ModelResult *r = tf_eye_server::EntryResult( i );
			ALERT( at_console, "TFEYETEST %s: entry %s idx=%d key=%s computes=%d\n", rules, tf_eye_server::EntryPath( i ), tf_eye_server::EntryIndex( i ), r ? r->key : "-", tf_eye_server::ComputeCount( tf_eye_server::EntryPath( i )));
			for ( int s = 0; r && s < tf_eye::kStateCount; s++ )
				ALERT( at_console, "TFEYETEST %s:   %s=%g verdict=%s raw=%.2f upper=%s gait=%s reason=%s\n", rules, tf_eye::StateName( s ), r->state[s].height, tf_eye::VerdictName( r->state[s].verdict ), r->state[s].rawZ, r->state[s].upper, r->state[s].gait, r->state[s].reason );
		}
		for ( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if ( p ) ALERT( at_console, "TFEYETEST %s: client %d model=%d key=%s view_ofs.z=%g\n", rules, i, p->pev->modelindex, keyOf( p ), p->pev->view_ofs.z );
		}
		return;
	}

	int fails = 0;
	auto check = [&]( bool ok, const char *what )
	{
		ALERT( at_console, "TFEYETEST %s: %s %s\n", rules, ok ? "ok  " : "FAIL", what );
		if ( !ok ) fails++;
	};
	if ( !strcmp( stage, "team" ))
	{
		if ( !g_pGameRules->Mode()->HasTeams())
		{
			ALERT( at_console, "TFEYETEST %s: skip team (no teams in this mode)\n", rules );
			return;
		}
		g_eyeTestModelBefore = pPlayer->pev->modelindex;
		const int arg = pPlayer->m_tfTeam == tf_teams::Team::Rebel ? 2 : 1;
		g_pGameRules->Mode()->RequestTeam( pPlayer, arg, "test" );
		ALERT( at_console, "TFEYETEST %s: team requested (model before=%d); run tf_test_eye %s teamcheck after the respawn\n", rules, g_eyeTestModelBefore, CMD_ARGV( 1 ));
		return;
	}
	if ( !strcmp( stage, "teamcheck" ))
	{
		const tf_eye_model::ModelResult *r = tf_eye_server::Lookup( pPlayer->pev->modelindex );
		check( pPlayer->pev->modelindex != g_eyeTestModelBefore, "the model changed with the team" );
		check( r && !strcmp( keyOf( pPlayer ), r->key ), "the key equals the new model's store entry" );
		for ( int i = 0; i < tf_eye_server::EntryCount(); i++ )
			check( tf_eye_server::ComputeCount( tf_eye_server::EntryPath( i )) == 1, UTIL_VarArgs( "%s was computed once", tf_eye_server::EntryPath( i )));
		ALERT( at_console, "TFEYETEST %s: team %s\n", rules, fails ? "FAIL" : "PASS" );
		return;
	}

	// AC1: every precached model computed once
	check( tf_eye_server::EntryCount() >= 1, "the store holds the precached player models" );
	for ( int i = 0; i < tf_eye_server::EntryCount(); i++ )
	{
		const char *path = tf_eye_server::EntryPath( i );
		check( tf_eye_server::ComputeCount( path ) == 1, UTIL_VarArgs( "%s computed once", path ));
		const int idx = tf_eye_server::EntryIndex( i );
		const int computesBefore = tf_eye_server::EntryCount();
		check( tf_eye_server::PrecachePlayerModel( path ) == idx && tf_eye_server::ComputeCount( path ) == 1 && tf_eye_server::EntryCount() == computesBefore, UTIL_VarArgs( "a second precache of %s returns the same index and does not compute", path ));
	}
	// the jump height is the stand height in every model (human 2026-12-04)
	for ( int i = 0; i < tf_eye_server::EntryCount(); i++ )
	{
		const tf_eye_model::ModelResult *r = tf_eye_server::EntryResult( i );
		check( r && r->heights.h[tf_eye::kJump] == r->heights.h[tf_eye::kStand], UTIL_VarArgs( "%s: jump height == stand height", tf_eye_server::EntryPath( i )));
	}
	// lookup on set
	{
		const tf_eye_model::ModelResult *r = tf_eye_server::Lookup( pPlayer->pev->modelindex );
		check( r != NULL, "the client's model is in the store" );
		check( r && !strcmp( keyOf( pPlayer ), r->key ), "the client's physinfo key equals the store key of its model" );
		if ( r && pPlayer->IsAlive() && !FBitSet( pPlayer->pev->flags, FL_DUCKING ) && FBitSet( pPlayer->pev->flags, FL_ONGROUND ) && pPlayer->pev->waterlevel < 2 )
			check( pPlayer->pev->view_ofs.z == r->heights.h[tf_eye::kStand], "standing on the ground: view_ofs.z is the stand height" );
		else
			ALERT( at_console, "TFEYETEST %s: skip stand-height check (not standing still on the ground)\n", rules );
	}
	// AC18: a model that was never precached through the store
	{
		const int entries = tf_eye_server::EntryCount();
		tf_eye_server::ApplyForModelIndex( pPlayer, -1, "test", false );
		check( !strcmp( keyOf( pPlayer ), "28,12,28,28" ), "an unknown model index gets the stock key 28,12,28,28" );
		check( tf_eye_server::EntryCount() == entries, "no late calculation for an unknown model" );
		tf_eye_server::ApplyToPlayer( pPlayer, "test", false );
		const tf_eye_model::ModelResult *r = tf_eye_server::Lookup( pPlayer->pev->modelindex );
		check( r && !strcmp( keyOf( pPlayer ), r->key ), "the model's own key is restored" );
	}
	// AC13: NPC players keep the stock heights
	{
		check( VEC_VIEW.z == 28.0f && VEC_DUCK_VIEW.z == 12.0f, "VEC_VIEW / VEC_DUCK_VIEW are still 28 / 12" );
		check( tf_eye::kStockStand == VEC_VIEW.z && tf_eye::kStockDuck == VEC_DUCK_VIEW.z, "the tf_eye stock heights equal VEC_VIEW / VEC_DUCK_VIEW" );
		int npcs = 0, bad = 0;
		for ( int i = gpGlobals->maxClients + 1; i < gpGlobals->maxEntities; i++ )
		{
			edict_t *pe = INDEXENT( i );
			if ( FNullEnt( pe ) || !pe->pvPrivateData ) continue;
			CBaseNpcPlayer *npc = dynamic_cast<CBaseNpcPlayer *>( CBaseEntity::Instance( pe ));
			if ( !npc ) continue;
			npcs++;
			if ( pe->v.view_ofs.z != 28.0f && pe->v.view_ofs.z != 12.0f ) bad++;
		}
		if ( npcs ) check( bad == 0, UTIL_VarArgs( "%d NPC player(s) keep view_ofs.z 28 or 12", npcs ));
		else ALERT( at_console, "TFEYETEST %s: skip NPC check (no NPC player alive)\n", rules );
	}
	ALERT( at_console, "TFEYETEST %s: %s\n", rules, fails ? "FAIL" : "PASS" );
}


// tf_test_grenade <client#> [setup [count] | throw [pitch] | runthrow [pitch] | armed | report | ...]: P15ac / P15af self-test of the player grenades on the ACTIVE rules class.
// No stage: the synchronous checks (give, carry, drop, pick-up, the explosion, death with the pin out, the switch with the pin out, the throw range). Stages for the live runs:
//  setup [n]  strip, give a USP, n M61 (default 2), dev-grenade-2 and dev-grenade-3
//  armed      hold Fire for 2 s (the pin is pulled and stays out, the throw follows at the end)
//  throw [p]  face pitch p (default -35) and throw: Fire is held 1.7 s then released
//  runthrow [p]  the same while running forward (+forward is sent to the client first: the run reaches its top speed before the release; `stuff -forward` stops it)
//             the switch with the pin out in a live run: armed, then select <code> while the pin is out
//  select <code>  the system selection of that weapon (the real key path is the slot key)
//  report     state, counts, live grenades
static void TestGrenadeLine( bool ok, const char *rules, const char *what, int &fails )
{
	ALERT( at_console, "TFGRENTEST %s: %s %s\n", rules, ok ? "ok  " : "FAIL", what );
	if ( !ok ) fails++;
}

static int TestGrenadeCount( CBasePlayer *pl, const char *ammo )
{
	const int idx = CBasePlayer::GetAmmoIndex( ammo );
	return idx >= 0 ? pl->AmmoInventory( idx ) : -1;
}

static int TestGrenadeCarriedInSlot( CBasePlayer *pl, int hudSlot )
{
	return pl->TF_CountItemsInSlot( hudSlot, NULL, 0 );
}

static CGrenadeWeaponContext *TestGrenadeCtx( CBasePlayer *pl, const char *cls )
{
	CBasePlayerWeapon *w = TestCarried( pl, cls );
	CBaseWeaponContext *c = w ? w->m_pWeaponContext.get() : NULL;
	return ( c && c->UsesGrenadeAnims() ) ? static_cast<CGrenadeWeaponContext *>( c ) : NULL;
}

static void Cmd_TestGrenade_f( void )
{
	const char *rules = g_pGameRules->IsMultiplayer() ? "multiplayer" : "single-player";
	if ( CMD_ARGC() < 2 )
	{
		ALERT( at_console, "usage: tf_test_grenade <client#> [setup [n]|throw [pitch]|runthrow [pitch]|armed|select <code>|report]\n" );
		return;
	}
	CBasePlayer *pl = TestClientArg( 1 );
	if ( !pl )
		return;
	const char *stage = CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "";
	const tf_weapon_registry::WeaponEntry *m61 = tf_weapon_registry::FindByCode( "m-61" );
	const tf_weapon_registry::WeaponEntry *usp = tf_weapon_registry::FindByCode( "hk-usp" );
	const tf_weapon_registry::WeaponEntry *d1 = tf_weapon_registry::FindByCode( "dev-grenade-1" );
	const tf_weapon_registry::WeaponEntry *d2 = tf_weapon_registry::FindByCode( "dev-grenade-2" );
	const tf_weapon_registry::WeaponEntry *d3 = tf_weapon_registry::FindByCode( "dev-grenade-3" );

	if ( !strcmp( stage, "report" ))
	{
		CGrenadeWeaponContext *g = TestGrenadeCtx( pl, "weapon_m61" );
		ALERT( at_console, "TFGRENTEST %s: report m61=%d state=%s phase=%.3f active=%s live=%d frags=%.0f health=%.0f pose=%d\n", rules, TestGrenadeCount( pl, "m61" ), g ? tf_grenade::StateName( g->GrenadeState()) : "none",
			g ? g->PhaseLeft() : 0.0f, pl->m_pActiveItem ? STRING( pl->m_pActiveItem->pev->classname ) : "none", TF_LiveGrenadeCount(), pl->pev->frags, pl->pev->health, pl->TF_WeaponPoseBits());
		for ( CBaseEntity *e = NULL; ( e = UTIL_FindEntityByClassname( e, "grenade" )) != NULL; )
			if ( CPlayerGrenade *pg = dynamic_cast<CPlayerGrenade *>( e ))
				ALERT( at_console, "TFGRENTEST %s: live grenade ent=%d fuse-left=%.2f pos=(%.0f %.0f %.0f) bounces=%d\n", rules, pg->entindex(), pg->pev->dmgtime - gpGlobals->time,
					pg->GetAbsOrigin().x, pg->GetAbsOrigin().y, pg->GetAbsOrigin().z, pg->m_iBounces );
		return;
	}
	if ( !strcmp( stage, "setup" ))
	{
		const int n = CMD_ARGC() > 3 ? atoi( CMD_ARGV( 3 )) : 2;
		pl->RemoveAllItems( FALSE );
		pl->TF_GiveWeapon( *usp );
		for ( int i = 0; i < n; i++ )
			pl->TF_GiveWeapon( *m61 );
		pl->TF_GiveWeapon( *d2 );
		pl->TF_GiveWeapon( *d3 );
		pl->SelectItem( "weapon_m61", tf_weapon_switch::How::Instant );
		ALERT( at_console, "TFGRENTEST %s: setup m61=%d dev2=%d dev3=%d\n", rules, TestGrenadeCount( pl, "m61" ), TestGrenadeCount( pl, TF_DEVGRENADE2_AMMO ), TestGrenadeCount( pl, TF_DEVGRENADE3_AMMO ));
		return;
	}
	if ( !strcmp( stage, "select" ))
	{
		if ( CMD_ARGC() > 3 )
			pl->SelectItem( CMD_ARGV( 3 ), tf_weapon_switch::How::Holster );
		return;
	}
	if ( !strcmp( stage, "place" ))
	{
		// place <x> <y> <z> <pitch> <yaw>: put the player there, facing that way (screenshots of the grenade on the floor)
		if ( CMD_ARGC() < 8 )
			return;
		UTIL_SetOrigin( pl, Vector( (float)atof( CMD_ARGV( 3 )), (float)atof( CMD_ARGV( 4 )), (float)atof( CMD_ARGV( 5 ))));
		pl->pev->velocity = g_vecZero;
		pl->pev->angles = Vector( (float)atof( CMD_ARGV( 6 )), (float)atof( CMD_ARGV( 7 )), 0 );
		pl->pev->v_angle = pl->pev->angles;
		pl->pev->fixangle = 1;
		return;
	}
	if ( !strcmp( stage, "stuff" ))
	{
		// stuff <command>: runs a console command on that client (+attack / -attack / weapon_x: the real input path, for the two-client evidence runs)
		if ( CMD_ARGC() > 3 )
			CLIENT_COMMAND( pl->edict(), "%s\n", CMD_ARGV( 3 ));
		return;
	}
	if ( !strcmp( stage, "boom" ))
	{
		// boom <target client#>: a grenade owned by this client detonates on the target at once (the kill credit and the self / friendly damage rules)
		CBasePlayer *target = CMD_ARGC() > 3 ? TestClientArg( 3 ) : NULL;
		if ( !target )
			return;
		const tf_grenade::Def *bd = tf_grenade::DefFor( WEAPON_M61 );
		CPlayerGrenade *bg = CPlayerGrenade::Throw( pl, *bd, target->GetAbsOrigin() + Vector( 0, 0, 8 ), g_vecZero, 0.05f, "boom" );
		bg->pev->movetype = MOVETYPE_NONE;
		ALERT( at_console, "TFGRENTEST %s: boom on client %s owner=%d\n", rules, CMD_ARGV( 3 ), pl->entindex());
		return;
	}
	if ( !strcmp( stage, "npcplace" ))
	{
		// npcplace <x> <y> <z>: moves every living NPC there (a stair step or the edge of the ledge) just before the grenade
		if ( CMD_ARGC() < 6 )
			return;
		for ( CBaseEntity *e = NULL; ( e = UTIL_FindEntityByClassname( e, "npc_blackops" )) != NULL; )
			if ( e->IsAlive())
			{
				UTIL_SetOrigin( e, Vector( (float)atof( CMD_ARGV( 3 )), (float)atof( CMD_ARGV( 4 )), (float)atof( CMD_ARGV( 5 ))));
				e->SetAbsVelocity( g_vecZero );
			}
		return;
	}
	if ( !strcmp( stage, "boomnpc" ))
	{
		// boomnpc: a grenade owned by this client detonates on every living NPC at once (the no-gib and corpse-on-the-floor evidence)
		const tf_grenade::Def *nd = tf_grenade::DefFor( WEAPON_M61 );
		int n = 0;
		for ( CBaseEntity *e = NULL; ( e = UTIL_FindEntityByClassname( e, "npc_blackops" )) != NULL; )
		{
			if ( !e->IsAlive())
				continue;
			ALERT( at_console, "TFGRENTEST %s: boomnpc ent=%d at (%.1f %.1f %.1f) health=%.0f\n", rules, e->entindex(), e->GetAbsOrigin().x, e->GetAbsOrigin().y, e->GetAbsOrigin().z, e->pev->health );
			CPlayerGrenade *ng = CPlayerGrenade::Throw( pl, *nd, e->GetAbsOrigin() + Vector( 0, 0, 24 ), g_vecZero, 0.05f, "boomnpc" );
			ng->pev->movetype = MOVETYPE_NONE;
			n++;
		}
		ALERT( at_console, "TFGRENTEST %s: boomnpc %d NPC(s)\n", rules, n );
		return;
	}
	if ( !strcmp( stage, "angle" ))
	{
		// face a pitch without pressing anything (the real +attack / -attack of the client does the throw)
		const float pitch = CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : -35.0f;
		pl->pev->angles = Vector( pitch, pl->pev->v_angle.y, 0 );
		pl->pev->v_angle = pl->pev->angles;
		pl->pev->fixangle = 1;
		ALERT( at_console, "TFGRENTEST %s: angle pitch %.1f\n", rules, pitch );
		return;
	}
	if ( !strcmp( stage, "armed" ) || !strcmp( stage, "throw" ) || !strcmp( stage, "runthrow" ))
	{
		if ( !strcmp( stage, "throw" ) || !strcmp( stage, "runthrow" ))
		{
			const float pitch = CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : -35.0f;
			pl->pev->angles = Vector( pitch, pl->pev->v_angle.y, 0 );
			pl->pev->v_angle = pl->pev->angles;
			pl->pev->fixangle = 1;
		}
		pl->m_iTfDevForceButtons |= IN_ATTACK;
		if ( !strcmp( stage, "runthrow" ))
			CLIENT_COMMAND( pl->edict(), "+forward\n" );	// the real move input (the forced buttons are applied after the movement): send `stuff -forward` afterwards
		pl->m_flTfDevForceUntil = gpGlobals->time + ( !strcmp( stage, "armed" ) ? 2.0f : 1.7f );
		ALERT( at_console, "TFGRENTEST %s: %s (Fire held until %.2f)\n", rules, stage, pl->m_flTfDevForceUntil );
		return;
	}

	// ---- the synchronous checks
	int fails = 0;
	auto check = [&]( bool ok, const char *what ) { TestGrenadeLine( ok, rules, what, fails ); };
	pl->RemoveAllItems( FALSE );
	for ( CBaseEntity *e = NULL; ( e = UTIL_FindEntityByClassname( e, "weaponbox" )) != NULL; )
		UTIL_Remove( e );
	pl->TF_GiveWeapon( *usp );
	pl->SelectItem( "weapon_hkusp", tf_weapon_switch::How::Instant );

	pl->TF_GiveWeapon( *m61 );
	check( TestGrenadeCount( pl, "m61" ) == 1 && pl->m_pActiveItem && FClassnameIs( pl->m_pActiveItem->pev, "weapon_m61" ), "give m-61: 1 grenade, selected" );
	pl->TF_GiveWeapon( *m61 );
	check( TestGrenadeCount( pl, "m61" ) == 2, "give m-61 again: 2 grenades" );
	// P15bv.4: the carry cap is 5 now: the third to the fifth give are taken, the sixth is ignored; the count is then set back to 2 for the checks below
	const bool gaveThird = pl->TF_GiveWeapon( *m61 );
	const bool gaveFourth = pl->TF_GiveWeapon( *m61 );
	const bool gaveFifth = pl->TF_GiveWeapon( *m61 );
	const bool gaveSixth = pl->TF_GiveWeapon( *m61 );
	check( gaveThird && gaveFourth && gaveFifth && !gaveSixth && TestGrenadeCount( pl, "m61" ) == 5, "give m-61 up to the max carry (5): taken; the sixth is ignored, still 5" );
	pl->m_rgAmmo[ CBasePlayer::GetAmmoIndex( "m61" ) ] = 2;

	pl->TF_GiveWeapon( *d2 );
	pl->TF_GiveWeapon( *d3 );
	CBasePlayerItem *held[ 8 ];
	const int nHeld = pl->TF_CountItemsInSlot( 3, held, 8 );
	bool pos = nHeld == 3;
	int seen = 0;
	for ( int i = 0; i < nHeld && i < 8; i++ )
	{
		const int id = held[i]->iWeaponID();
		const int p = CBaseWeaponContext::ItemInfoArray[ id ].iPosition;
		if ( id == WEAPON_M61 && p == 0 ) seen |= 1;
		if ( id == WEAPON_TF_DEVGRENADE2 && p == 4 ) seen |= 2;
		if ( id == WEAPON_TF_DEVGRENADE3 && p == 8 ) seen |= 4;
	}
	check( pos && seen == 7, "three grenade types carried in HUD slot 4: positions 0 / 4 / 8 (key 4 cycles them)" );

	// another type in grenade slot 1: the stack of M61 is dropped, the new type is given (Q-G6)
	pl->TF_GiveWeapon( *d1 );
	CWeaponBox *box = TestNewestBoxWith( "weapon_m61" );
	check( box && TestBoxAmmo( box, "m61" ) == 2 && !pl->HasNamedPlayerItem( "weapon_m61" ) && pl->HasNamedPlayerItem( "weapon_devgrenade1" ) && TestGrenadeCount( pl, TF_DEVGRENADE1_AMMO ) == 1,
		"give dev-grenade-1 (slot 1 taken by the M61): the stack of 2 M61 is in a box, dev-grenade-1 is carried" );
	if ( box )
	{
		CBasePlayerItem *bi = NULL;
		for ( int i = 0; i < MAX_ITEM_TYPES && !bi; i++ ) bi = box->m_rgpPlayerItems[i];
		check( bi && !g_pGameRules->CanHavePlayerItem( pl, bi ), "the box of M61 is refused while dev-grenade-1 holds grenade slot 1 (another type)" );
	}
	pl->TF_GiveWeapon( *m61 );
	check( pl->HasNamedPlayerItem( "weapon_m61" ) && !pl->HasNamedPlayerItem( "weapon_devgrenade1" ) && TestGrenadeCount( pl, "m61" ) == 1, "give m-61 back: the M61 returns (1), dev-grenade-1 is dropped" );

	// the pick-up counts (a box offers 2): with 1 carried it gives 1, with 2 it is refused, with none it gives 2
	// P15bv.4 (cap 5): a box of 5 with 1 carried gives 4, with 5 it is refused
	const bool took1 = pl->TF_GiveNewItem( "weapon_m61", false, 5 );
	check( took1 && TestGrenadeCount( pl, "m61" ) == 5, "pick-up of a box of 5 with 1 carried: 4 are taken (max carry 5)" );
	const bool took0 = pl->TF_GiveNewItem( "weapon_m61", false, 5 );
	check( !took0 && TestGrenadeCount( pl, "m61" ) == 5, "pick-up with 5 carried: refused" );
	const tf_armoury::ItemMap *arm = tf_armoury::Find( 15 );
	check( arm && !strcmp( arm->classname, "weapon_m61" ), "armoury item 15 is the M61" );

	// drop the active M61 (the G tap path) while a USP and dev-grenade-2 are carried: the box holds the M61 with 2, the next best weapon is in hand
	pl->SelectItem( "weapon_m61", tf_weapon_switch::How::Instant );
	pl->DropPlayerItem( (char *)"", false );
	CWeaponBox *box2 = TestNewestBoxWith( "weapon_m61" );
	check( box2 && TestBoxAmmo( box2, "m61" ) == 5 && TestGrenadeCount( pl, "m61" ) == 0 && !pl->HasNamedPlayerItem( "weapon_m61" ), "drop the active M61 (G tap): the box holds the whole stack of 5" );
	check( pl->HasNamedPlayerItem( "weapon_hkusp" ) && pl->HasNamedPlayerItem( "weapon_devgrenade2" ) && pl->m_pActiveItem != NULL, "... the USP and dev-grenade-2 are still carried and a weapon is in hand (next best)" );

	// the explosion: distances come from the type's row (P15af): half the radius costs about half the damage, one metre past the radius nothing
	pl->pev->health = 1000;
	pl->pev->armorvalue = 0;
	const tf_grenade::Def *def = tf_grenade::DefFor( WEAPON_M61 );
	const Vector at = pl->GetAbsOrigin();
	float hp = pl->pev->health;
	{
		CPlayerGrenade *g = CPlayerGrenade::Throw( NULL, *def, at + Vector( def->blastRadius * 0.5f, 0, 0 ), g_vecZero, 4.0f, "test" );
		g->pev->movetype = MOVETYPE_NONE;
		g->Detonate();
	}
	const float lostHalf = hp - pl->pev->health;
	check( lostHalf > def->maxDamage * 0.4f && lostHalf < def->maxDamage * 0.6f, UTIL_VarArgs( "a detonation at half the blast radius (%.1f m) costs about half the damage of %.0f (lost %.1f)", def->blastRadius * 0.5f / 39.37f, def->maxDamage, lostHalf ));
	hp = pl->pev->health;
	{
		CPlayerGrenade *g = CPlayerGrenade::Throw( NULL, *def, at + Vector( def->blastRadius + 39.37f, 0, 0 ), g_vecZero, 4.0f, "test" );
		g->pev->movetype = MOVETYPE_NONE;
		g->Detonate();
	}
	check( hp - pl->pev->health < 0.5f, UTIL_VarArgs( "a detonation 1 m past the blast radius (%.1f m) does no damage", ( def->blastRadius + 39.37f ) / 39.37f ));

	// the screen shake: each client gets the amplitude of ITS distance (wire value = amplitude * 4096): 16 at the centre, linear to 0 at the type's shake radius (P15af: 18 m)
	{
		// every client is in the blast too: keep them all alive (the other test client must not die), restore them below
		float others[33] = {};
		for ( int i = 1; i <= gpGlobals->maxClients; i++ )
			if ( CBaseEntity *o = UTIL_PlayerByIndex( i )) { others[i] = o->pev->health; o->pev->health = 1000; }
		const float full = (float)tf_grenade::ShakeFixed( def->shakeAmplitude, 4096.0f );
		const float fracs[4] = { 0.0f, 0.2f, 0.5f, 0.96f };	// of the shake radius
		for ( int k = 0; k < 4; k++ )
		{
			for ( int i = 1; i <= gpGlobals->maxClients; i++ )
				if ( CBaseEntity *o = UTIL_PlayerByIndex( i )) o->pev->health = 1000;
			TF_ClearShakeLog();
			CPlayerGrenade *g = CPlayerGrenade::Throw( NULL, *def, at + Vector( fracs[k] * def->shakeRadius, 0, 0 ), g_vecZero, 4.0f, "test" );
			g->pev->movetype = MOVETYPE_NONE;
			g->Detonate();
			const float want = full * ( 1.0f - fracs[k] );
			const int got = TF_LastShakeWire( pl->entindex() );
			check( fabsf( (float)got - want ) <= 0.02f * full, UTIL_VarArgs( "shake at %.1f m (%.0f%% of the shake radius): amplitude %.2f (wire %d, wanted %.0f)", fracs[k] * def->shakeRadius / 39.37f, fracs[k] * 100.0f, got / 4096.0f, got, want ));
		}
		pl->pev->health = 1000;
		TF_ClearShakeLog();
		{
			CPlayerGrenade *g = CPlayerGrenade::Throw( NULL, *def, at + Vector( def->shakeRadius + 39.37f, 0, 0 ), g_vecZero, 4.0f, "test" );
			g->pev->movetype = MOVETYPE_NONE;
			g->Detonate();
		}
		check( TF_LastShakeWire( pl->entindex() ) == 0, "shake 1 m past the shake radius: none is sent" );
		pl->pev->health = 1000;
		TF_ClearShakeLog();
		{
			CPlayerGrenade *g = CPlayerGrenade::Throw( NULL, *def, at + Vector( 0.5f * def->shakeRadius, 0, 0 ), g_vecZero, 4.0f, "test" );
			g->pev->movetype = MOVETYPE_NONE;
			pl->pev->deadflag = DEAD_DEAD;
			g->Detonate();
			pl->pev->deadflag = DEAD_NO;
		}
		check( TF_LastShakeWire( pl->entindex() ) == 0, "shake: a dead player gets none" );
		for ( int i = 1; i <= gpGlobals->maxClients; i++ )
			if ( CBaseEntity *o = UTIL_PlayerByIndex( i )) o->pev->health = i == pl->entindex() ? 1000 : others[i];
	}

	// death with the pin out releases a live grenade with the full fuse; with the pin in nothing is released
	pl->pev->health = 100;
	pl->TF_GiveWeapon( *m61 );
	pl->TF_GiveWeapon( *m61 );
	CGrenadeWeaponContext *gc = TestGrenadeCtx( pl, "weapon_m61" );
	const int liveBefore = TF_LiveGrenadeCount();
	if ( gc )
	{
		WeaponNetExtra armed;
		armed.iuser3 = (int)tf_grenade::State::Armed;
		gc->ReadNetExtra( armed );
		check( TF_ReleaseLiveGrenade( pl, "death" ) && TF_LiveGrenadeCount() == liveBefore + 1 && TestGrenadeCount( pl, "m61" ) == 1, "death with the pin out: one live grenade is released and one is taken from the count" );
		float fuse = 0.0f;
		for ( CBaseEntity *e = NULL; ( e = UTIL_FindEntityByClassname( e, "grenade" )) != NULL; )
			if ( CPlayerGrenade *pg = dynamic_cast<CPlayerGrenade *>( e ))
				fuse = pg->pev->dmgtime - gpGlobals->time;
		check( fuse > 3.9f && fuse <= 4.0f, UTIL_VarArgs( "the released grenade has the full 4 s fuse (%.2f s left)", fuse ));
		WeaponNetExtra idle;
		idle.iuser3 = (int)tf_grenade::State::Idle;
		gc->ReadNetExtra( idle );
		check( !TF_ReleaseLiveGrenade( pl, "death" ) && TF_LiveGrenadeCount() == liveBefore + 1, "death with the pin in: nothing is released" );
	}
	else
		check( false, "the M61 is carried for the death test" );

	// P15af: death while holster_pulledpin plays: before the pin seats the grenade leaves the hand live (count - 1), after it is safe (nothing is released)
	pl->TF_GiveWeapon( *m61 );
	pl->TF_GiveWeapon( *m61 );
	if ( gc )
	{
		WeaponNetExtra ret;
		ret.iuser3 = (int)tf_grenade::State::PinReturning;
		ret.fuser2 = 0.5f;
		gc->ReadNetExtra( ret );
		const int liveB = TF_LiveGrenadeCount(), countB = TestGrenadeCount( pl, "m61" );
		check( gc->IsPinOut() && gc->IsPinOutPose() && TF_ReleaseLiveGrenade( pl, "death" ) && TF_LiveGrenadeCount() == liveB + 1 && TestGrenadeCount( pl, "m61" ) == countB - 1,
			"death during holster_pulledpin before the pin seats: one live grenade is released and one is taken from the count" );
		ret.fuser2 = 0.0f;
		gc->ReadNetExtra( ret );
		check( !gc->IsPinOut() && !gc->IsPinOutPose() && !TF_ReleaseLiveGrenade( pl, "death" ) && TF_LiveGrenadeCount() == liveB + 1,
			"death after the pin seated (holster_pulledpin, time 0): nothing is released" );
		WeaponNetExtra idle2;
		idle2.iuser3 = (int)tf_grenade::State::Idle;
		gc->ReadNetExtra( idle2 );
	}

	// P15af: a switch with the pin out goes through the real SelectItem( Holster ): holster_pulledpin plays at once (no deferral, no throw), the pin goes back in, the count is unchanged
	{
		pl->RemoveAllItems( FALSE );
		pl->TF_GiveWeapon( *usp );
		pl->TF_GiveWeapon( *m61 );
		pl->TF_GiveWeapon( *m61 );
		pl->TF_GiveWeapon( *d2 );
		pl->SelectItem( "weapon_m61", tf_weapon_switch::How::Instant );
		CGrenadeWeaponContext *mc = TestGrenadeCtx( pl, "weapon_m61" );
		auto settle = [&]() {	// run the holster waits out: the player's next-attack timer reaches 0 and ItemPostFrame completes the switch
			for ( int i = 0; i < 6 && pl->m_pTfPendingItem; i++ )
			{
				// a grenade just drawn is busy until its draw is over: let time pass for the grenades in hand (the queued switch waits for it)
				for ( const char *gcls : { "weapon_m61", "weapon_devgrenade2" } )
					if ( CGrenadeWeaponContext *ac = TestGrenadeCtx( pl, gcls ))
						ac->AdvanceTimers( 3.0f );
				pl->m_flNextAttack = 0.0f;
				pl->ItemPostFrame();
			}
			pl->m_flNextAttack = 0.0f;
		};
		auto activeIs = [&]( const char *cls ) { return pl->m_pActiveItem && FClassnameIs( pl->m_pActiveItem->pev, cls ); };
		if ( mc )
		{
			WeaponNetExtra armed;
			armed.iuser3 = (int)tf_grenade::State::Armed;
			mc->ReadNetExtra( armed );
			const float len = mc->HolsterLength();
			const int liveB = TF_LiveGrenadeCount();
			pl->m_flNextAttack = 0.0f;
			pl->SelectItem( "weapon_hkusp", tf_weapon_switch::How::Holster );
			if ( len > 0.0f )
			{
				check( mc->GrenadeState() == tf_grenade::State::PinReturning && mc->IsPinOut() && pl->m_pTfPendingItem && activeIs( "weapon_m61" ) && !mc->SwitchDeferred() && fabsf( pl->m_flNextAttack - len ) < 0.01f,
					UTIL_VarArgs( "switch with the pin out: holster_pulledpin starts at once (%.3f s), state PinReturning, the pin is still out, the grenade is still in hand", len ));
				mc->AdvanceTimers( mc->PhaseLeft() + 0.01f );
				check( !mc->IsPinOut() && !mc->IsPinOutPose(), "... when the pin seats the pin is back in (the p_ model shows idle)" );
			}
			else
				check( true, "switch with the pin out: the installed v_m-61.mdl has no holster_pulledpin (or no model): the switch is instant (SKIP of the animation checks)" );
			settle();
			check( activeIs( "weapon_hkusp" ) && TestGrenadeCount( pl, "m61" ) == 2 && TF_LiveGrenadeCount() == liveB && mc->GrenadeState() == tf_grenade::State::Idle && pl->HasNamedPlayerItem( "weapon_devgrenade2" ),
				"... then the USP is in hand, the M61 count is unchanged (2), nothing was thrown, dev-grenade-2 is still carried" );
			pl->SelectItem( "weapon_devgrenade2", tf_weapon_switch::How::Holster );
			settle();
			check( activeIs( "weapon_devgrenade2" ) && TestGrenadeCount( pl, "m61" ) == 2, "multi-item: USP -> dev-grenade-2 works" );
			pl->SelectItem( "weapon_m61", tf_weapon_switch::How::Holster );
			settle();
			check( activeIs( "weapon_m61" ) && TestGrenadeCount( pl, "m61" ) == 2 && mc->GrenadeState() != tf_grenade::State::Armed && !mc->IsPinOut(), "multi-item: back to the M61: the pin is in, 2 grenades" );
		}
		else
			check( false, "the M61 is carried for the pin-out switch test" );
	}

	// P15af: the throw reaches at most the type's range on the floor: 12 m standing, 15 m at a full forward run (the best launch angle, view pitch -31 + the 10 degree loft)
	{
		pl->RemoveAllItems( FALSE );
		pl->TF_GiveWeapon( *usp );
		pl->TF_GiveWeapon( *m61 );
		pl->pev->flags |= FL_ONGROUND;
		const tf_grenade::Def *td = tf_grenade::DefFor( WEAPON_M61 );
		const Vector oldAng = pl->pev->v_angle, oldVel = pl->GetAbsVelocity();
		auto throwRangeM = [&]( float forwardSpeed, float pitch, float *speedOut ) {
			pl->pev->v_angle = Vector( pitch, oldAng.y, 0 );
			UTIL_MakeVectors( Vector( 0, oldAng.y, 0 ));
			pl->SetAbsVelocity( gpGlobals->v_forward * forwardSpeed );
			int top = 0;
			for ( CBaseEntity *e = NULL; ( e = UTIL_FindEntityByClassname( e, "grenade" )) != NULL; )
				if ( dynamic_cast<CPlayerGrenade *>( e ) && e->entindex() > top ) top = e->entindex();
			TF_ThrowPlayerGrenade( pl, *td, 4.0f, "test" );
			CPlayerGrenade *pg = NULL;
			for ( CBaseEntity *e = NULL; ( e = UTIL_FindEntityByClassname( e, "grenade" )) != NULL; )
				if ( CPlayerGrenade *c = dynamic_cast<CPlayerGrenade *>( e )) if ( c->entindex() > top ) pg = c;
			float r = -1.0f;
			if ( pg )
			{
				const Vector v = pg->GetAbsVelocity();
				const float sp = v.Length(), horiz = sqrtf( v.x * v.x + v.y * v.y );
				const float elev = atan2f( v.z, horiz ) * 180.0f / 3.14159265f;
				const float h = pg->GetAbsOrigin().z - ( pl->GetAbsOrigin().z + pl->pev->mins.z );
				r = tf_grenade::LandingRange( sp, elev, h, tf_grenade::kRealGravity ) / 39.37f;
				if ( speedOut ) *speedOut = sp;
				UTIL_Remove( pg );
			}
			return r;
		};
		float sp1 = 0.0f, sp2 = 0.0f;
		const float stand = throwRangeM( 0.0f, -31.0f, &sp1 );
		check( stand > 11.8f && stand < 12.05f, UTIL_VarArgs( "a standing throw at view pitch -31 lands at most 12 m on the floor (predicted %.2f m, speed %.1f u/s)", stand, sp1 ));
		const float runSpeed = tf_speed::SpeedFromPenalty( tf_speed::PenaltyFromWeight( M61_WEIGHT_KG ));
		const float run = throwRangeM( runSpeed, -31.0f, &sp2 );
		check( run > 14.8f && run < 15.05f && sp2 > sp1, UTIL_VarArgs( "a throw at a full forward run (%.1f u/s) lands at most 15 m (predicted %.2f m, speed %.1f u/s)", runSpeed, run, sp2 ));
		const float fast = throwRangeM( 400.0f, -31.0f, NULL );
		check( fast > 0.0f && fast < 15.05f, UTIL_VarArgs( "a throw at 400 u/s forward still lands at most 15 m (%.2f m)", fast ));
		const float back = throwRangeM( -runSpeed, -31.0f, NULL );
		check( back > 0.0f && back < 12.05f, UTIL_VarArgs( "a throw running backward lands at most 12 m (%.2f m)", back ));
		bool nowhere = true;
		for ( float p = -80.0f; p <= 80.0f; p += 10.0f )
		{
			const float r = throwRangeM( runSpeed, p, NULL );
			nowhere = nowhere && r <= 15.05f;
		}
		check( nowhere, "at every view pitch from -80 to 80 degrees a full-run throw lands at most 15 m" );
		pl->pev->v_angle = oldAng;
		pl->SetAbsVelocity( oldVel );
	}

	ALERT( at_console, "TFGRENTEST %s: %s (%d failure(s))\n", rules, fails ? "FAIL" : "PASS", fails );
}

// tf_test_flashbang <client#> [stage]: P15ag self-test of the flashbang on the ACTIVE rules class (single-player or multiplayer).
// No stage: the synchronous checks. The give / carry / drop / armoury checks run on any map; the path and blast checks need the map tf_flashtest
// (nine lanes, see scripts/maps/gen_flashtest_map.py: the blast point of lane L is ( 0, Y[L], 64 ) and the player's eye is on the same line at x = dx).
// Stages for the live runs (the evidence video):
//  setup               strip, give a USP, an M61 and a flashbang (2), select the flashbang
//  scene <name> [dx]   put the player on a lane facing the blast: throw (lane 0, yaw 150, a clear throw), open (lane 0, 1 m), away (lane 0, back to the blast), far (lane 0, 6 m), wall8 / wall (lane 1 / 2, 2 m), glass (the breakable pane, lane 5), mixed (lane 8)
//  fire                detonate a flashbang at the blast point of the last scene (owner: nobody)
//  throw [pitch]       the real throw: face that pitch and hold Fire for 1.7 s (the pin is pulled, then it is thrown)
//  label <text>        a HUD caption (top left) for the evidence video
//  hp <n>              set the player's health
//  result [hud]        what the last blast did to the player (the bytes TFFlash carried, the health lost): a log line, and a HUD line with "hud"
//  report              health, flash bytes last sent, muffle end
static const float kFlashLaneY[9] = { 0.0f, 160.0f, 320.0f, 480.0f, 640.0f, 800.0f, 960.0f, 1120.0f, 1280.0f };
static const float kFlashBlastZ = 64.0f, kFlashEye2m = 78.74f;
static int g_flashSceneLane = 0;
static float g_flashSceneHp = 100.0f;

static void TestFlashLine( bool ok, const char *rules, const char *what, int &fails )
{
	ALERT( at_console, "TFFLASHTEST %s: %s %s\n", rules, ok ? "ok  " : "FAIL", what );
	if ( !ok ) fails++;
}

static void FlashPlace( CBasePlayer *pl, int lane, float dx, float yaw )
{
	g_flashSceneLane = lane;
	UTIL_SetOrigin( pl, Vector( dx, kFlashLaneY[lane], kFlashBlastZ - pl->pev->view_ofs.z ));
	pl->pev->velocity = g_vecZero;
	pl->pev->angles = Vector( 0, yaw, 0 );
	pl->pev->v_angle = pl->pev->angles;
	pl->pev->fixangle = 1;
}

// detonates a flashbang at the lane's blast point (the owner is nobody: no friendly-fire rule involved); every other client is kept alive by the caller
static void FlashDetonate( int lane )
{
	const tf_grenade::Def *fd = tf_grenade::DefFor( WEAPON_FLASHBANG );
	CPlayerGrenade *g = CPlayerGrenade::Throw( NULL, *fd, Vector( 0, kFlashLaneY[lane], kFlashBlastZ ), g_vecZero, 1.5f, "test" );
	g->pev->movetype = MOVETYPE_NONE;
	g->Detonate();
}

static void Cmd_TestFlashbang_f( void )
{
	const char *rules = g_pGameRules->IsMultiplayer() ? "multiplayer" : "single-player";
	if ( CMD_ARGC() < 2 )
	{
		ALERT( at_console, "usage: tf_test_flashbang <client#> [setup|scene <name>|fire|throw [pitch]|label <text>|hp <n>|report]\n" );
		return;
	}
	CBasePlayer *pl = TestClientArg( 1 );
	if ( !pl )
		return;
	const char *stage = CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "";
	const tf_weapon_registry::WeaponEntry *fbe = tf_weapon_registry::FindByCode( "flashbang" );
	const tf_weapon_registry::WeaponEntry *m61 = tf_weapon_registry::FindByCode( "m-61" );
	const tf_weapon_registry::WeaponEntry *usp = tf_weapon_registry::FindByCode( "hk-usp" );

	if ( !strcmp( stage, "report" ))
	{
		int img = -1, tin = -1;
		TF_LastFlashSent( pl->entindex(), &img, &tin );
		ALERT( at_console, "TFFLASHTEST %s: report health=%.1f img=%d tin=%d muffle-end=%.2f now=%.2f flashbang=%d m61=%d emptysounds=%d\n", rules, pl->pev->health, img, tin, pl->m_flFlashMuffleEnd, gpGlobals->time,
			TestGrenadeCount( pl, FLASHBANG_AMMO ), TestGrenadeCount( pl, "m61" ), CBaseWeaponContext::s_emptySoundsPlayed );
		return;
	}
	if ( !strcmp( stage, "setup" ))
	{
		pl->RemoveAllItems( FALSE );
		pl->TF_GiveWeapon( *usp );
		pl->TF_GiveWeapon( *m61 );
		pl->TF_GiveWeapon( *fbe );
		pl->TF_GiveWeapon( *fbe );
		pl->SelectItem( "weapon_flashbang", tf_weapon_switch::How::Instant );
		pl->pev->health = 100;
		TF_ClearFlashLog();
		ALERT( at_console, "TFFLASHTEST %s: setup flashbang=%d m61=%d\n", rules, TestGrenadeCount( pl, FLASHBANG_AMMO ), TestGrenadeCount( pl, "m61" ));
		return;
	}
	if ( !strcmp( stage, "label" ))
	{
		hudtextparms_t tp = {};
		tp.x = 0.02f; tp.y = 0.06f; tp.effect = 0; tp.r1 = 255; tp.g1 = 255; tp.b1 = 80; tp.a1 = 255; tp.r2 = 255; tp.g2 = 255; tp.b2 = 80; tp.a2 = 255;
		tp.fadeinTime = 0.0f; tp.fadeoutTime = 0.2f; tp.holdTime = 6.0f; tp.fxTime = 0.0f; tp.channel = 3;
		UTIL_HudMessageAll( tp, CMD_ARGC() > 3 ? CMD_ARGV( 3 ) : "" );
		return;
	}
	if ( !strcmp( stage, "result" ))
	{
		int img = -1, tin = -1;
		const bool sent = TF_LastFlashSent( pl->entindex(), &img, &tin );
		char text[200];
		if ( sent )
			snprintf( text, sizeof( text ), "afterimage %d/255 (%s)   tinnitus %d/255 (%s)   health %.0f -> %.0f", img, img > 0 ? "white flash + afterimage" : "NO screen effect", tin,
				tin * 1.0f / 255.0f >= tf_flashbang::kMuffleMinStrength ? "ring + muffle" : "ring only", g_flashSceneHp, pl->pev->health );
		else
			snprintf( text, sizeof( text ), "no effect (out of range)   health %.0f -> %.0f", g_flashSceneHp, pl->pev->health );
		if ( CMD_ARGC() > 3 && !strcmp( CMD_ARGV( 3 ), "hud" ))
		{
		hudtextparms_t tp = {};
		tp.x = 0.02f; tp.y = 0.12f; tp.effect = 0; tp.r1 = 120; tp.g1 = 255; tp.b1 = 160; tp.a1 = 255; tp.r2 = 120; tp.g2 = 255; tp.b2 = 160; tp.a2 = 255;
		tp.fadeinTime = 0.0f; tp.fadeoutTime = 0.2f; tp.holdTime = 6.0f; tp.fxTime = 0.0f; tp.channel = 4;
		UTIL_HudMessageAll( tp, text );
		}
		ALERT( at_console, "TFFLASHTEST %s: result %s\n", rules, text );
		return;
	}
	if ( !strcmp( stage, "hp" ))
	{
		pl->pev->health = CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : 100.0f;
		return;
	}
	if ( !strcmp( stage, "scene" ))
	{
		const char *name = CMD_ARGC() > 3 ? CMD_ARGV( 3 ) : "open";
		int lane = 0;
		float dx = 40.0f, yaw = 180.0f;
		if ( !strcmp( name, "away" )) yaw = 0.0f;
		else if ( !strcmp( name, "throw" )) yaw = 150.0f;	// the throw demo: the lane, aimed a little to the side of the prop
		else if ( !strcmp( name, "far" )) dx = 236.0f;
		else if ( !strcmp( name, "wall8" )) { lane = 1; dx = kFlashEye2m; }
		else if ( !strcmp( name, "wall" )) { lane = 2; dx = kFlashEye2m; }
		else if ( !strcmp( name, "glass" )) { lane = 5; dx = 50.0f; }
		else if ( !strcmp( name, "mixed" )) { lane = 8; dx = 60.0f; }
		else if ( strcmp( name, "open" )) { ALERT( at_console, "TFFLASHTEST %s: unknown scene %s\n", rules, name ); return; }
		if ( CMD_ARGC() > 4 ) dx = (float)atof( CMD_ARGV( 4 ));
		FlashPlace( pl, lane, dx, yaw );
		pl->pev->health = 100;
		g_flashSceneHp = 100.0f;
		TF_ClearFlashLog();
		ALERT( at_console, "TFFLASHTEST %s: scene %s lane %d dx %.1f yaw %.0f\n", rules, name, lane, dx, yaw );
		return;
	}
	if ( !strcmp( stage, "fire" ))
	{
		FlashDetonate( g_flashSceneLane );
		return;
	}
	if ( !strcmp( stage, "throw" ))
	{
		const float pitch = CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : -35.0f;
		pl->pev->angles = Vector( pitch, pl->pev->v_angle.y, 0 );
		pl->pev->v_angle = pl->pev->angles;
		pl->pev->fixangle = 1;
		pl->m_iTfDevForceButtons |= IN_ATTACK;
		pl->m_flTfDevForceUntil = gpGlobals->time + 1.7f;
		ALERT( at_console, "TFFLASHTEST %s: throw (Fire held until %.2f)\n", rules, pl->m_flTfDevForceUntil );
		return;
	}

	// ---- the synchronous checks
	int fails = 0;
	auto check = [&]( bool ok, const char *what ) { TestFlashLine( ok, rules, what, fails ); };
	pl->RemoveAllItems( FALSE );
	for ( CBaseEntity *e = NULL; ( e = UTIL_FindEntityByClassname( e, "weaponbox" )) != NULL; )
		UTIL_Remove( e );
	pl->TF_GiveWeapon( *usp );
	pl->SelectItem( "weapon_hkusp", tf_weapon_switch::How::Instant );

	// give / carry / the multi-item case: an M61 (slot 1) and a flashbang (slot 2) together
	check( pl->TF_GiveWeapon( *fbe ) && TestGrenadeCount( pl, FLASHBANG_AMMO ) == 1 && pl->m_pActiveItem && FClassnameIs( pl->m_pActiveItem->pev, "weapon_flashbang" ), "give flashbang: 1 grenade, selected" );
	pl->TF_GiveWeapon( *fbe );
	check( TestGrenadeCount( pl, FLASHBANG_AMMO ) == 2, "give flashbang again: 2 grenades" );
	check( !pl->TF_GiveWeapon( *fbe ) && TestGrenadeCount( pl, FLASHBANG_AMMO ) == 2, "give flashbang at max carry (2): ignored, still 2" );
	pl->TF_GiveWeapon( *m61 );
	check( pl->HasNamedPlayerItem( "weapon_m61" ) && pl->HasNamedPlayerItem( "weapon_flashbang" ) && TestGrenadeCount( pl, "m61" ) == 1 && TestGrenadeCount( pl, FLASHBANG_AMMO ) == 2 && TestGrenadeCarriedInSlot( pl, 3 ) == 2,
		"multi-item: an M61 and 2 flashbangs are carried together (two grenade slots under key 4)" );
	CGrenadeWeaponContext *fctx = TestGrenadeCtx( pl, "weapon_flashbang" ), *mctx = TestGrenadeCtx( pl, "weapon_m61" );
	check( fctx && mctx && fctx != mctx && fctx->m_iId == WEAPON_FLASHBANG && mctx->m_iId == WEAPON_M61, "multi-item: each type has its own grenade context" );
	pl->SelectItem( "weapon_m61", tf_weapon_switch::How::Instant );
	check( pl->m_pActiveItem && FClassnameIs( pl->m_pActiveItem->pev, "weapon_m61" ), "multi-item: key 4 reaches the M61" );
	pl->SelectItem( "weapon_flashbang", tf_weapon_switch::How::Instant );
	check( pl->m_pActiveItem && FClassnameIs( pl->m_pActiveItem->pev, "weapon_flashbang" ), "multi-item: ... and the flashbang" );
	// drop the active flashbang (the G tap): the box holds its stack, the M61 stays
	pl->DropPlayerItem( (char *)"", false );
	CWeaponBox *box = TestNewestBoxWith( "weapon_flashbang" );
	check( box && TestBoxAmmo( box, FLASHBANG_AMMO ) == 2 && TestGrenadeCount( pl, FLASHBANG_AMMO ) == 0 && !pl->HasNamedPlayerItem( "weapon_flashbang" ) && pl->HasNamedPlayerItem( "weapon_m61" ) && TestGrenadeCount( pl, "m61" ) == 1,
		"multi-item: dropping the flashbang puts both in a box and the M61 stays carried" );
	pl->TF_GiveWeapon( *fbe );
	check( TestGrenadeCount( pl, FLASHBANG_AMMO ) == 1 && TestGrenadeCount( pl, "m61" ) == 1, "multi-item: a flashbang given back, the M61 count is untouched" );
	const tf_armoury::ItemMap *arm = tf_armoury::Find( 14 );
	check( arm && !strcmp( arm->classname, "weapon_flashbang" ), "armoury item 14 is the flashbang" );
	const tf_grenade::Def *fd = tf_grenade::DefFor( WEAPON_FLASHBANG );
	check( fd && fd->blastKind == tf_grenade::BlastKind::Flash && fd->effectTime == FLASHBANG_EFFECT_TIME, "the flashbang row is a Flash blast with the effect-time property" );

	// (the M61 frag blast, now the Frag handler of the dispatch, is covered by the half-radius checks of tf_test_grenade)

	if ( strcmp( STRING( gpGlobals->mapname ), "tf_flashtest" ))
		ALERT( at_console, "TFFLASHTEST %s: skip the path and blast checks (they need the map tf_flashtest, this is %s)\n", rules, STRING( gpGlobals->mapname ));
	else
	{
		// ---- the paths (D4): blast point -> the eye point of the lane, 2 m
		auto path = [&]( int lane, float dx ) { return TF_FlashPath( Vector( 0, kFlashLaneY[lane], kFlashBlastZ ), Vector( dx, kFlashLaneY[lane], kFlashBlastZ ), NULL, NULL ); };
		const float K = tf_flashbang::kMaxWallU;
		FlashPath p0 = path( 0, kFlashEye2m ), p1 = path( 1, kFlashEye2m ), p2 = path( 2, kFlashEye2m ), p3 = path( 3, kFlashEye2m ), p4 = path( 4, kFlashEye2m );
		check( p0.wallU == 0.0f && !p0.blocked && p0.segments == 0, "path: the open lane has no wall and does not block" );
		check( fabsf( p1.wallU - 8.0f ) <= 1.5f && p1.blocked, UTIL_VarArgs( "path: the 8 u wall counts as %.1f u and blocks", p1.wallU ));
		check( fabsf( p2.wallU - 16.0f ) <= 1.5f && p2.blocked, UTIL_VarArgs( "path: the 16 u wall counts as %.1f u and blocks", p2.wallU ));
		check( fabsf( p3.wallU - 32.0f ) <= 1.5f && p3.blocked, UTIL_VarArgs( "path: the 32 u wall counts as %.1f u and blocks", p3.wallU ));
		check( p4.wallU >= K - 0.01f && p4.capped && p4.blocked, UTIL_VarArgs( "path: the 48 u wall is capped at 1 m (%.1f u) and blocks", p4.wallU ));
		FlashPath p5 = path( 5, kFlashEye2m ), p6 = path( 6, kFlashEye2m ), p7 = path( 7, kFlashEye2m ), p8 = path( 8, kFlashEye2m );
		check( p5.wallU == 0.0f && p5.glassU > 2.0f && p5.glassU < 7.0f && !p5.blocked, UTIL_VarArgs( "path: the func_breakable glass (render mode texture) is glass %.1f u, no wall, not blocked", p5.glassU ));
		check( p6.wallU == 0.0f && p6.glassU > 2.0f && p6.glassU < 7.0f && !p6.blocked, UTIL_VarArgs( "path: the world brush with the tf_dev_glass texture (material glass) is glass %.1f u, no wall, not blocked", p6.glassU ));
		check( fabsf( p7.wallU - 8.0f ) <= 1.5f && p7.blocked, UTIL_VarArgs( "path: the solid func_wall counts as %.1f u and blocks", p7.wallU ));
		check( fabsf( p8.wallU - 8.0f ) <= 1.5f && p8.glassU > 2.0f && p8.blocked, UTIL_VarArgs( "path: glass then an 8 u wall: the wall is %.1f u (glass %.1f u not counted) and blocks", p8.wallU, p8.glassU ));

		// ---- the blasts (D5): the player is teleported, every other client is kept alive and restored below
		float others[33] = {};
		for ( int i = 1; i <= gpGlobals->maxClients; i++ )
			if ( CBaseEntity *o = UTIL_PlayerByIndex( i )) others[i] = o->pev->health;
		auto keepAlive = [&]() { for ( int i = 1; i <= gpGlobals->maxClients; i++ ) if ( CBaseEntity *o = UTIL_PlayerByIndex( i )) o->pev->health = 1000; };
		struct Result { bool sent; int img, tin; float lost; };
		auto blast = [&]( int lane, float dx, float yaw ) {
			FlashPlace( pl, lane, dx, yaw );
			keepAlive();
			pl->m_flFlashMuffleEnd = 0.0f;
			TF_ClearFlashLog();
			FlashDetonate( lane );
			Result r = { false, -1, -1, 1000.0f - pl->pev->health };
			r.sent = TF_LastFlashSent( pl->entindex(), &r.img, &r.tin );
			return r;
		};
		const tf_grenade::Def *fd = tf_grenade::DefFor( WEAPON_FLASHBANG );	// P15al: every expectation derives from the row's radius (15 m)
		const float r2 = 1.0f - kFlashEye2m / fd->blastRadius;	// the range factor at the 2 m lanes
		const float r4 = 1.0f - 157.48f / fd->blastRadius, r9 = 1.0f - 354.3f / fd->blastRadius, r135 = 1.0f - 531.5f / fd->blastRadius;
		Result r = blast( 0, 0.0f, 180.0f );
		check( r.sent && r.img >= 253 && r.tin >= 253 && r.lost >= 13.5f && r.lost <= 15.1f, UTIL_VarArgs( "blast at 0 m in the open (the engine truncates the damage to whole points): afterimage %d, tinnitus %d, lost %.2f (15)", r.img, r.tin, r.lost ));
		r = blast( 0, 157.48f, 180.0f );
		check( r.sent && abs( r.img - (int)( r4 * 255.0f + 0.5f )) <= 2 && abs( r.tin - (int)( r4 * 255.0f + 0.5f )) <= 2 && r.lost >= 15.0f * r4 - 1.2f && r.lost <= 15.0f * r4 + 0.1f, UTIL_VarArgs( "blast at 4 m in the open (P15al: 0.733 of the 15 m range): afterimage %d, tinnitus %d, lost %.2f (%.2f)", r.img, r.tin, r.lost, 15.0f * r4 ));
		check( pl->m_flFlashMuffleEnd > gpGlobals->time + 5.0f * r4 - 0.25f && pl->m_flFlashMuffleEnd < gpGlobals->time + 5.0f * r4 + 0.25f, UTIL_VarArgs( "... the muffle lasts T x tinnitus = 3.67 s (ends in %.2f s)", pl->m_flFlashMuffleEnd - gpGlobals->time ));
		r = blast( 0, 354.3f, 180.0f );
		check( r.sent && abs( r.img - 102 ) <= 3 && abs( r.tin - 102 ) <= 3 && r.lost >= 15.0f * r9 - 1.2f && r.lost <= 15.0f * r9 + 0.1f, UTIL_VarArgs( "blast at 9 m (P15al: inside the 15 m range, it did nothing at 8 m): afterimage %d, tinnitus %d (102), lost %.2f (%.2f)", r.img, r.tin, r.lost, 15.0f * r9 ));
		check( pl->m_flFlashMuffleEnd > gpGlobals->time + 1.75f && pl->m_flFlashMuffleEnd < gpGlobals->time + 2.25f, UTIL_VarArgs( "... at 9 m the muffle is on (0.4 >= 0.25) and lasts 2.0 s (ends in %.2f s)", pl->m_flFlashMuffleEnd - gpGlobals->time ));
		r = blast( 0, 531.5f, 180.0f );
		check( r.sent && r.tin > 20 && r.tin < 40 && pl->m_flFlashMuffleEnd == 0.0f, UTIL_VarArgs( "blast at 13.5 m: tinnitus %d (weak, %.0f) and NO muffle (under 0.25)", r.tin, r135 * 255.0f ));
		r = blast( 0, 610.24f, 180.0f );
		check( !r.sent && r.lost < 0.01f, UTIL_VarArgs( "blast at 15.5 m (outside the 15 m radius): no message, lost %.2f", r.lost ));
		const struct { int lane; float f; const char *name; } walls[] = { { 1, 0.797f, "8 u wall" }, { 2, 0.594f, "16 u wall" }, { 3, 0.187f, "32 u wall" }, { 4, 0.0f, "48 u wall" }, { 7, 0.797f, "solid func_wall (8 u)" } };
		for ( auto &w : walls )
		{
			r = blast( w.lane, kFlashEye2m, 180.0f );
			const float tinWant = r2 * w.f * 255.0f, lostWant = 15.0f * r2 * w.f;
			if ( w.f == 0.0f )
				check( !r.sent && r.lost < 0.05f, UTIL_VarArgs( "behind the %s at 2 m: no message, no damage (lost %.2f)", w.name, r.lost ));
			else
				check( r.sent && r.img == 0 && fabsf( (float)r.tin - tinWant ) <= 4.0f && r.lost >= lostWant - 1.2f && r.lost <= lostWant + 0.1f, UTIL_VarArgs( "behind the %s at 2 m: afterimage %d (no screen effect), tinnitus %d (%.0f), lost %.2f (%.2f)", w.name, r.img, r.tin, tinWant, r.lost, lostWant ));
		}
		r = blast( 5, kFlashEye2m, 180.0f );
		check( r.sent && abs( r.img - (int)( r2 * 255.0f )) <= 3 && abs( r.tin - (int)( r2 * 255.0f )) <= 3 && r.lost >= 15.0f * r2 - 1.2f && r.lost <= 15.0f * r2 + 0.1f, UTIL_VarArgs( "behind the breakable glass at 2 m: as the open case (img %d, tin %d, lost %.2f)", r.img, r.tin, r.lost ));
		r = blast( 6, kFlashEye2m, 180.0f );
		check( r.sent && abs( r.img - (int)( r2 * 255.0f )) <= 3 && abs( r.tin - (int)( r2 * 255.0f )) <= 3 && r.lost >= 15.0f * r2 - 1.2f && r.lost <= 15.0f * r2 + 0.1f, UTIL_VarArgs( "behind the world glass pane at 2 m: as the open case (img %d, tin %d, lost %.2f)", r.img, r.tin, r.lost ));
		r = blast( 8, kFlashEye2m, 180.0f );
		check( r.sent && r.img == 0 && fabsf( (float)r.tin - r2 * 0.797f * 255.0f ) <= 4.0f && r.lost >= 15.0f * r2 * 0.797f - 1.2f && r.lost <= 15.0f * r2 * 0.797f + 0.1f, UTIL_VarArgs( "behind glass + an 8 u wall: afterimage %d, the wall alone reduces (tin %d, lost %.2f)", r.img, r.tin, r.lost ));
		r = blast( 0, kFlashEye2m, 0.0f );
		check( r.sent && abs( r.img - (int)floorf( r2 * 255.0f * 0.95f + 0.5f )) <= 2 && abs( r.tin - (int)( r2 * 255.0f )) <= 3, UTIL_VarArgs( "facing away at 2 m in the open: afterimage x 0.95 (%d), tinnitus unchanged (%d)", r.img, r.tin ));
		pl->pev->deadflag = DEAD_DEAD;
		r = blast( 0, 78.74f, 180.0f );
		pl->pev->deadflag = DEAD_NO;
		check( !r.sent, "a dead player gets no message" );
		pl->m_afPhysicsFlags |= PFLAG_OBSERVER;
		r = blast( 0, 78.74f, 180.0f );
		pl->m_afPhysicsFlags &= ~PFLAG_OBSERVER;
		check( !r.sent, "a spectator gets no message" );
		for ( int i = 1; i <= gpGlobals->maxClients; i++ )
			if ( CBaseEntity *o = UTIL_PlayerByIndex( i )) o->pev->health = i == pl->entindex() ? 100 : others[i];
		pl->m_flFlashMuffleEnd = 0.0f;
	}
	ALERT( at_console, "TFFLASHTEST %s: %s\n", rules, fails ? "FAIL" : "ok" );
}

// tf_test_meter <client#> [report]: P15ae self-test of weapon_meter on the ACTIVE rules class (single-player or multiplayer).
// No stage: give, slot, no ammo, the click (no bullet, no ammo), the AR-10 zoom through Fire2, the AR-10 given back. report: the live counters of a real-input run.
static void TestMeterLine( bool ok, const char *rules, const char *what, int &fails )
{
	ALERT( at_console, "TFMETERTEST %s: %s %s\n", rules, ok ? "ok  " : "FAIL", what );
	if ( !ok ) fails++;
}

static void Cmd_TestMeter_f( void )
{
	const char *rules = g_pGameRules->IsMultiplayer() ? "multiplayer" : "single-player";
	if ( CMD_ARGC() < 2 )
	{
		ALERT( at_console, "usage: tf_test_meter <client#> [report|equip]\n" );
		return;
	}
	CBasePlayer *pl = TestClientArg( 1 );
	if ( !pl )
		return;
	if ( CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "report" ))
	{
		CBasePlayerWeapon *rm = TestCarried( pl, "weapon_meter" );
		ALERT( at_console, "TFMETERTEST %s: report meter=%d active=%s clicks=%d fov=%.0f health=%.0f\n", rules, rm ? 1 : 0, pl->m_pActiveItem ? STRING( pl->m_pActiveItem->pev->classname ) : "none", TF_Meter_ServerClicks(), pl->pev->fov, pl->pev->health );
		return;
	}
	if ( CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "equip" ))
	{
		// equip: strip, give the meter and select it (the two-client runs drive that client's real input from the host with tf_test_grenade <n> stuff)
		const tf_weapon_registry::WeaponEntry *em = tf_weapon_registry::FindByCode( "meter" );
		if ( em )
		{
			pl->RemoveAllItems( FALSE );
			pl->TF_GiveWeapon( *em );
			pl->SelectItem( "weapon_meter", tf_weapon_switch::How::Instant );
		}
		ALERT( at_console, "TFMETERTEST %s: equip meter=%d active=%s\n", rules, TestCarried( pl, "weapon_meter" ) ? 1 : 0, pl->m_pActiveItem ? STRING( pl->m_pActiveItem->pev->classname ) : "none" );
		return;
	}
	int fails = 0;
	const tf_weapon_registry::WeaponEntry *meter = tf_weapon_registry::FindByCode( "meter" );
	const tf_weapon_registry::WeaponEntry *ar10 = tf_weapon_registry::FindByCode( "ar-10" );
	if ( !meter || !ar10 )
	{
		TestMeterLine( false, rules, "the meter and ar-10 rows exist", fails );
		return;
	}
	pl->RemoveAllItems( FALSE );
	pl->TF_GiveWeapon( *ar10 );
	pl->SelectItem( "weapon_ar10", tf_weapon_switch::How::Instant );
	TestMeterLine( pl->HasNamedPlayerItem( "weapon_ar10" ), rules, "setup: the AR-10 is carried", fails );
	pl->TF_GiveWeapon( *meter );
	CBasePlayerWeapon *mw = TestCarried( pl, "weapon_meter" );
	CBaseWeaponContext *mc = mw ? mw->m_pWeaponContext.get() : NULL;
	TestMeterLine( mw && mc && CBaseWeaponContext::ItemInfoArray[WEAPON_TF_METER].iSlot == 0 && CBaseWeaponContext::ItemInfoArray[WEAPON_TF_METER].iPosition == 13, rules, "give meter: carried, Primary slot (key 1), position 13", fails );
	CWeaponBox *box = TestNewestBoxWith( "weapon_ar10" );
	TestMeterLine( !pl->HasNamedPlayerItem( "weapon_ar10" ) && box != NULL, rules, "give meter drops the carried primary (the AR-10 is in a box), as any give", fails );
	pl->SelectItem( "weapon_meter", tf_weapon_switch::How::Instant );
	TestMeterLine( pl->m_pActiveItem && FClassnameIs( pl->m_pActiveItem->pev, "weapon_meter" ), rules, "the meter is in hand", fails );
	if ( !mc )
		return;
	ItemInfo ii;
	memset( &ii, 0, sizeof( ii ));
	mc->GetItemInfo( &ii );
	TestMeterLine( !ii.pszAmmo1 && ii.iMaxClip == WEAPON_NOCLIP && mc->m_iClip == 0 && mc->IsUseable(), rules, "no ammo type, no clip, always useable", fails );
	int ammoBefore = 0;
	for ( int i = 0; i < MAX_AMMO_SLOTS; i++ ) ammoBefore += pl->AmmoInventory( i );
	const int clicksBefore = TF_Meter_ServerClicks();
	const int liveBefore = TF_LiveGrenadeCount();
	pl->pev->health = 100;
	for ( int i = 0; i < 5; i++ ) mc->PrimaryAttack();
	int ammoAfter = 0;
	for ( int i = 0; i < MAX_AMMO_SLOTS; i++ ) ammoAfter += pl->AmmoInventory( i );
	TestMeterLine( TF_Meter_ServerClicks() == clicksBefore + 5 && ammoAfter == ammoBefore && mc->m_iClip == 0 && pl->pev->health == 100.0f && TF_LiveGrenadeCount() == liveBefore, rules, "5 clicks: counted, no ammo used, no clip, no damage", fails );
	// the zoom is the AR-10's: Fire2 toggles one level, a switch away drops it
	mc->m_flNextSecondaryAttack = 0.0f;
	mc->SecondaryAttack();
	TestMeterLine( pl->pev->fov == (float)METER_ZOOM_FOV, rules, UTIL_VarArgs( "Fire2 zooms to the meter's FOV, the old AR-10 zoom (%.0f)", pl->pev->fov ), fails );
	TestMeterLine( mc->ExtraSpeedPenalty() == 0.0f && mc->WeightKg() == 0.0f, rules, "no speed penalty zoomed (the player keeps tf_speed::kBaseMaxSpeed)", fails );
	pl->TF_GiveWeapon( *ar10 );
	pl->SelectItem( "weapon_ar10", tf_weapon_switch::How::Instant );
	TestMeterLine( pl->pev->fov == 0.0f && pl->m_pActiveItem && FClassnameIs( pl->m_pActiveItem->pev, "weapon_ar10" ), rules, "a switch to the AR-10 unzooms; the AR-10 works again", fails );
	ALERT( at_console, "TFMETERTEST %s: %s (%d failure(s))\n", rules, fails ? "FAIL" : "PASS", fails );
}

#endif // TF_DEV_TESTS

#ifdef TF_DEV_TESTS
void TF_Loadout_RegisterTest( void );	// server/tf_loadout_test.cpp
void TF_Melee_RegisterTest( void );	// server/tf_melee_test.cpp (P15as)
void TF_PlayerPitch_RegisterTest( void );	// server/tf_player_pitch_test.cpp (P15cc.6)
void TF_Shield_RegisterTest( void );	// server/tf_shield_test.cpp (P15az.6)
void TF_Hitbox_RegisterTest( void );	// server/tf_hitbox_test.cpp (P15ct.9)
void TF_DroppedItems_RegisterTest( void );	// server/tf_dropped_items_test.cpp (P15bd.1)
void TF_Corpse_RegisterTest( void );	// server/tf_corpse_test.cpp (P15bm.1)
void TF_Gore_RegisterTest( void );	// server/tf_gore_test.cpp (P15bp.1)
void TF_Knockback_RegisterTest( void );	// server/tf_knockback_test.cpp (P15cd.3)
namespace tf_hitbox_debug { void Register( void ); void Frame( void ); }	// server/tf_hitbox_debug.cpp (P15ct.2)
void TF_Shotgun_RegisterTest( void );	// server/tf_shotgun_test.cpp (P15dg.5)
void TF_Armour_RegisterTest( void );	// server/tf_armour_test.cpp (P15bv.3)
namespace tf_kill_mark_server { void RegisterTest( void ); }	// server/tf_kill_mark_server.cpp (P15ca.6)
#endif

void GameDLLInit( void )
{
	ALERT( at_console, "TFBUILD kind=%s side=server\n", tf_build::KindName() );	// P14e
	{	// P15ax.1: the build's version and the client range it accepts
		char versionLine[160];
		if( tf_version::InfoLine( "server", tf_build::KindName(), versionLine, sizeof( versionLine )))
			ALERT( at_console, "%s\n", versionLine );
	}

	// Register cvars here:

	g_psv_gravity = CVAR_GET_POINTER( "sv_gravity" );
	g_psv_aim = CVAR_GET_POINTER( "sv_aim" );
	g_footsteps = CVAR_GET_POINTER( "mp_footsteps" );
	g_psv_stepsize = CVAR_GET_POINTER( "sv_stepsize" );
	CVAR_REGISTER( &g_sync_physic );

	g_engfuncs.pfnAddServerCommand( "showtriggers_toggle", Cmd_ShowTriggers_f );

#ifdef TF_DEV_TESTS
	g_engfuncs.pfnAddServerCommand( "tf_test_usermsg", Cmd_TestUserMsg_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_tp", Cmd_TestTeleport_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_aurora", Cmd_DevAurora_f );
	tf_corpse_support::RegisterCommands();	// P15o phase B: tf_dev_corpse_cam
	g_engfuncs.pfnAddServerCommand( "tf_test_bombsites", Cmd_TestBombSites_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_c4", Cmd_TestC4_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_give", Cmd_TestGive_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_ammo", Cmd_TestAmmo_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_gunprops", Cmd_TestGunProps_f );	// P15az.4
	g_engfuncs.pfnAddServerCommand( "tf_test_attach", Cmd_TestAttach_f );	// P15db.4
	g_engfuncs.pfnAddServerCommand( "tf_test_kill", Cmd_TestKill_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_drop", Cmd_TestDrop_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_dropreserve", Cmd_TestDropReserve_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_nextweapon", Cmd_TestNextWeapon_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_emptyweapon", Cmd_TestEmptyWeapon_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_weaponanim", Cmd_TestWeaponAnim_f );	// P15p
	g_engfuncs.pfnAddServerCommand( "tf_test_droprepick", Cmd_TestDropRepick_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_rof", Cmd_TestRof_f );	// P15x
	g_engfuncs.pfnAddServerCommand( "tf_test_grenade", Cmd_TestGrenade_f );	// P15ac
	g_engfuncs.pfnAddServerCommand( "tf_test_flashbang", Cmd_TestFlashbang_f );	// P15ag
	g_engfuncs.pfnAddServerCommand( "tf_test_meter", Cmd_TestMeter_f );	// P15ae
	TF_Loadout_RegisterTest();	// P15aq.1: tf_test_loadout
	TF_Melee_RegisterTest();	// P15as: tf_test_melee
	TF_PlayerPitch_RegisterTest();	// P15cc.6: tf_test_pitch
	TF_Shield_RegisterTest();	// P15az.6: tf_test_shield, tf_dev_shield_draw
	TF_Corpse_RegisterTest();	// P15bm.1: tf_test_corpse
	TF_Gore_RegisterTest();	// P15bp.1: tf_test_gore
	TF_Knockback_RegisterTest();	// P15cd.3: tf_test_knockback
	TF_Shotgun_RegisterTest();	// P15dg.5: tf_test_shotgun
	TF_Armour_RegisterTest();	// P15bv.3: tf_test_armour_hit
	tf_hitbox_debug::Register();	// P15ct.2: tf_dev_hitboxes
	TF_Hitbox_RegisterTest();	// P15ct.9: tf_test_hitbox
	tf_kill_mark_server::RegisterTest();	// P15ca.6: tf_test_killmark
	tf_killcam_server::RegisterDevCommands();	// P15ca.14: tf_test_killcam, tf_dev_killcam_dump
	TF_DroppedItems_RegisterTest();	// P15bd.1: tf_test_dropclean, tf_dev_edicts
	TF_Locked_RegisterTest();	// P15ax.3: tf_test_locked
	TF_Handshake_RegisterTest();	// P15ax.5: tf_test_handshake
	TF_Ghost_RegisterTest();	// P15cf.2: tf_test_ghostmatch
	TF_Zombie_RegisterTest();	// P15ci.1: tf_test_zombie
	TF_Survivor_RegisterTest();	// P15cr.4: tf_test_survivor
	TF_Nemesis_RegisterTest();	// P15cs.1: tf_test_nemesis
	tf_weather_server::RegisterDevCommands();	// P15ck.2: tf_dev_weather*, tf_test_weather
	CVAR_REGISTER( &tf_dev_grenade_fuse );	// P15ac
	tf_eye_server::RegisterDev();	// P15z: tf_dev_eye_* cvars
	g_engfuncs.pfnAddServerCommand( "tf_test_eye", Cmd_TestEye_f );	// P15z
	g_engfuncs.pfnAddServerCommand( "tf_test_health", Cmd_TestHealth_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_hurt", Cmd_TestHurt_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_armour", Cmd_TestArmour_f );	// P15ba.7
#endif

	g_engfuncs.pfnAddServerCommand( "dump_entity_sizes", DumpEntitySizes_f );
	g_engfuncs.pfnAddServerCommand( "dump_entity_names", DumpEntityNames_f );

#ifdef HAVE_STRINGPOOL
	g_engfuncs.pfnAddServerCommand( "dump_strings", DumpStrings_f );
#endif
	CVAR_REGISTER (&displaysoundlist);

	TFRadar_RegisterCvars();
	TF_Occlusion_RegisterCvars();	// P13q
	tf_killcam_server::RegisterCvars();	// P15ca.14
	tf_bot_manager::RegisterCvars();	// P15o: tf_bot_* settings and commands
	tf_nav_world::RegisterCvars();	// P14b: test build only registers the tf_nav cvars and commands
	tf_npc_spawner::RegisterCvars();	// P14c: tf_npc* settings (test build adds the commands and tf_npc_debug)
#ifdef TF_DEV_TESTS
	CVAR_REGISTER (&tf_spread_log);	// P14e: test build only (unregistered it reads 0)
#endif
	CVAR_REGISTER (&tf_hl_allow);
	tf_mode::RegisterCvars();	// P15b: tf_mode
	tf_weather_server::RegisterCvars();	// P15ck.2: tf_weather, tf_weather_time
	tf_gungame_server::RegisterCvars();	// P15cz.1: tf_deathmatch_type (the test build adds tf_dev_gungame_*, tf_test_gungame)
	tf_zombie_type_server::RegisterCvars();	// P15cr.4: tf_zombie_type, tf_zombie_type_vote
	tf_spectate::RegisterCvars();	// P15ca.15: tf_spectate_mode (the test build adds tf_test_spectate)
	tf_map_vote_server::RegisterCvars();	// P15ca.17: tf_map_vote
	tf_chat_server::RegisterCommands();	// P15co.1: tf_say (the test build adds tf_test_chat)
#ifdef TF_DEV_TESTS
	tf_intermission_server::RegisterDevCommands();	// P15be.1
	tf_map_vote_server::RegisterDevCommands();	// P15ca.17
	tf_team_vote_server::RegisterDevCommands();	// P15cn.2: tf_test_teamvote
	tf_player_marks_server::RegisterDevCommands();	// P15ch.1: tf_test_playermarks
	tf_name_tags_server::RegisterDevCommands();	// P15ca.20: tf_test_nametags
	tf_spawn_file_server::RegisterCommands();	// P15bk.1
#endif
	tf_bomb::RegisterCvars();	// P15e: mp_c4timer (test build: tf_test_bomb)
	// P15y: the match settings of the team modes (mp_ffa_*, mp_tdm_*) come from the configuration the mod ships. Queued once per process after the cvars exist: it runs at the first
	// command-buffer pass, before config.cfg, the command line, the console and the server.cfg, so each of those overrides the shipped values.
	{
		static bool s_tfModesQueued = false;
		if( !s_tfModesQueued )
		{
			s_tfModesQueued = true;
			if( g_engfuncs.pfnGetFileSize( "tf_modes.cfg" ) > 0 )
			{
				ALERT( at_console, "TFCONFIG exec tf_modes.cfg\n" );
				SERVER_COMMAND( "exec tf_modes.cfg\n" );
			}
			else
				ALERT( at_console, "TFCONFIG missing tf_modes.cfg, using built-in defaults\n" );
		}
	}
#ifdef TF_DEV_TESTS
	CVAR_REGISTER (&tf_dev_model_pad);
	CVAR_REGISTER (&tf_dev_rof_force);
	CVAR_REGISTER (&tf_dev_speed_log);
#endif
	CVAR_REGISTER (&tf_weapon_staytime);
	CVAR_REGISTER (&tf_item_push_on);
	CVAR_REGISTER (&tf_item_push_scale);
	CVAR_REGISTER (&tf_item_push_maxspeed);
	CVAR_REGISTER (&fraglimit);
	CVAR_REGISTER (&timelimit);

	CVAR_REGISTER (&fragsleft);
	CVAR_REGISTER (&timeleft);
	CVAR_REGISTER (&debugdraw);
	CVAR_REGISTER (&physstats);
	CVAR_REGISTER (&physdebug);

	CVAR_REGISTER (&falldamage);
	CVAR_REGISTER (&weaponstay);
	CVAR_REGISTER (&forcerespawn);
	CVAR_REGISTER (&aimcrosshair);
	CVAR_REGISTER (&decalfrequency);
	CVAR_REGISTER (&allowmonsters);

	CVAR_REGISTER (&mp_chattime);

	// server debug drawing support requires build up to 1940
	g_debugdraw = CVAR_GET_POINTER( "phys_debug" );
	g_physdebug = CVAR_GET_POINTER( "qphys_debug" );
	p_speeds = CVAR_GET_POINTER( "p_speeds" );
	g_allow_physx = CVAR_GET_POINTER( "sv_allow_PhysX" );

// REGISTER CVARS FOR SKILL LEVEL STUFF
	// Agrunt
	CVAR_REGISTER ( &sk_agrunt_health1 );// {"sk_agrunt_health1","0"};
	CVAR_REGISTER ( &sk_agrunt_health2 );// {"sk_agrunt_health2","0"};
	CVAR_REGISTER ( &sk_agrunt_health3 );// {"sk_agrunt_health3","0"};

	CVAR_REGISTER ( &sk_agrunt_dmg_punch1 );// {"sk_agrunt_dmg_punch1","0"};
	CVAR_REGISTER ( &sk_agrunt_dmg_punch2 );// {"sk_agrunt_dmg_punch2","0"};
	CVAR_REGISTER ( &sk_agrunt_dmg_punch3 );// {"sk_agrunt_dmg_punch3","0"};

	// Apache
	CVAR_REGISTER ( &sk_apache_health1 );// {"sk_apache_health1","0"};
	CVAR_REGISTER ( &sk_apache_health2 );// {"sk_apache_health2","0"};
	CVAR_REGISTER ( &sk_apache_health3 );// {"sk_apache_health3","0"};

	// Barney
	CVAR_REGISTER ( &sk_barney_health1 );// {"sk_barney_health1","0"};
	CVAR_REGISTER ( &sk_barney_health2 );// {"sk_barney_health2","0"};
	CVAR_REGISTER ( &sk_barney_health3 );// {"sk_barney_health3","0"};

	// Bullsquid
	CVAR_REGISTER ( &sk_bullsquid_health1 );// {"sk_bullsquid_health1","0"};
	CVAR_REGISTER ( &sk_bullsquid_health2 );// {"sk_bullsquid_health2","0"};
	CVAR_REGISTER ( &sk_bullsquid_health3 );// {"sk_bullsquid_health3","0"};

	CVAR_REGISTER ( &sk_bullsquid_dmg_bite1 );// {"sk_bullsquid_dmg_bite1","0"};
	CVAR_REGISTER ( &sk_bullsquid_dmg_bite2 );// {"sk_bullsquid_dmg_bite2","0"};
	CVAR_REGISTER ( &sk_bullsquid_dmg_bite3 );// {"sk_bullsquid_dmg_bite3","0"};

	CVAR_REGISTER ( &sk_bullsquid_dmg_whip1 );// {"sk_bullsquid_dmg_whip1","0"};
	CVAR_REGISTER ( &sk_bullsquid_dmg_whip2 );// {"sk_bullsquid_dmg_whip2","0"};
	CVAR_REGISTER ( &sk_bullsquid_dmg_whip3 );// {"sk_bullsquid_dmg_whip3","0"};

	CVAR_REGISTER ( &sk_bullsquid_dmg_spit1 );// {"sk_bullsquid_dmg_spit1","0"};
	CVAR_REGISTER ( &sk_bullsquid_dmg_spit2 );// {"sk_bullsquid_dmg_spit2","0"};
	CVAR_REGISTER ( &sk_bullsquid_dmg_spit3 );// {"sk_bullsquid_dmg_spit3","0"};


	CVAR_REGISTER ( &sk_bigmomma_health_factor1 );// {"sk_bigmomma_health_factor1","1.0"};
	CVAR_REGISTER ( &sk_bigmomma_health_factor2 );// {"sk_bigmomma_health_factor2","1.0"};
	CVAR_REGISTER ( &sk_bigmomma_health_factor3 );// {"sk_bigmomma_health_factor3","1.0"};

	CVAR_REGISTER ( &sk_bigmomma_dmg_slash1 );// {"sk_bigmomma_dmg_slash1","50"};
	CVAR_REGISTER ( &sk_bigmomma_dmg_slash2 );// {"sk_bigmomma_dmg_slash2","50"};
	CVAR_REGISTER ( &sk_bigmomma_dmg_slash3 );// {"sk_bigmomma_dmg_slash3","50"};

	CVAR_REGISTER ( &sk_bigmomma_dmg_blast1 );// {"sk_bigmomma_dmg_blast1","100"};
	CVAR_REGISTER ( &sk_bigmomma_dmg_blast2 );// {"sk_bigmomma_dmg_blast2","100"};
	CVAR_REGISTER ( &sk_bigmomma_dmg_blast3 );// {"sk_bigmomma_dmg_blast3","100"};

	CVAR_REGISTER ( &sk_bigmomma_radius_blast1 );// {"sk_bigmomma_radius_blast1","250"};
	CVAR_REGISTER ( &sk_bigmomma_radius_blast2 );// {"sk_bigmomma_radius_blast2","250"};
	CVAR_REGISTER ( &sk_bigmomma_radius_blast3 );// {"sk_bigmomma_radius_blast3","250"};

	// Gargantua
	CVAR_REGISTER ( &sk_gargantua_health1 );// {"sk_gargantua_health1","0"};
	CVAR_REGISTER ( &sk_gargantua_health2 );// {"sk_gargantua_health2","0"};
	CVAR_REGISTER ( &sk_gargantua_health3 );// {"sk_gargantua_health3","0"};

	CVAR_REGISTER ( &sk_gargantua_dmg_slash1 );// {"sk_gargantua_dmg_slash1","0"};
	CVAR_REGISTER ( &sk_gargantua_dmg_slash2 );// {"sk_gargantua_dmg_slash2","0"};
	CVAR_REGISTER ( &sk_gargantua_dmg_slash3 );// {"sk_gargantua_dmg_slash3","0"};

	CVAR_REGISTER ( &sk_gargantua_dmg_fire1 );// {"sk_gargantua_dmg_fire1","0"};
	CVAR_REGISTER ( &sk_gargantua_dmg_fire2 );// {"sk_gargantua_dmg_fire2","0"};
	CVAR_REGISTER ( &sk_gargantua_dmg_fire3 );// {"sk_gargantua_dmg_fire3","0"};

	CVAR_REGISTER ( &sk_gargantua_dmg_stomp1 );// {"sk_gargantua_dmg_stomp1","0"};
	CVAR_REGISTER ( &sk_gargantua_dmg_stomp2 );// {"sk_gargantua_dmg_stomp2","0"};
	CVAR_REGISTER ( &sk_gargantua_dmg_stomp3	);// {"sk_gargantua_dmg_stomp3","0"};


	// Hassassin
	CVAR_REGISTER ( &sk_hassassin_health1 );// {"sk_hassassin_health1","0"};
	CVAR_REGISTER ( &sk_hassassin_health2 );// {"sk_hassassin_health2","0"};
	CVAR_REGISTER ( &sk_hassassin_health3 );// {"sk_hassassin_health3","0"};


	// Headcrab
	CVAR_REGISTER ( &sk_headcrab_health1 );// {"sk_headcrab_health1","0"};
	CVAR_REGISTER ( &sk_headcrab_health2 );// {"sk_headcrab_health2","0"};
	CVAR_REGISTER ( &sk_headcrab_health3 );// {"sk_headcrab_health3","0"};

	CVAR_REGISTER ( &sk_headcrab_dmg_bite1 );// {"sk_headcrab_dmg_bite1","0"};
	CVAR_REGISTER ( &sk_headcrab_dmg_bite2 );// {"sk_headcrab_dmg_bite2","0"};
	CVAR_REGISTER ( &sk_headcrab_dmg_bite3 );// {"sk_headcrab_dmg_bite3","0"};


	// Hgrunt 
	CVAR_REGISTER ( &sk_hgrunt_health1 );// {"sk_hgrunt_health1","0"};
	CVAR_REGISTER ( &sk_hgrunt_health2 );// {"sk_hgrunt_health2","0"};
	CVAR_REGISTER ( &sk_hgrunt_health3 );// {"sk_hgrunt_health3","0"};

	CVAR_REGISTER ( &sk_hgrunt_kick1 );// {"sk_hgrunt_kick1","0"};
	CVAR_REGISTER ( &sk_hgrunt_kick2 );// {"sk_hgrunt_kick2","0"};
	CVAR_REGISTER ( &sk_hgrunt_kick3 );// {"sk_hgrunt_kick3","0"};

	CVAR_REGISTER ( &sk_hgrunt_pellets1 );
	CVAR_REGISTER ( &sk_hgrunt_pellets2 );
	CVAR_REGISTER ( &sk_hgrunt_pellets3 );

	CVAR_REGISTER ( &sk_hgrunt_gspeed1 );
	CVAR_REGISTER ( &sk_hgrunt_gspeed2 );
	CVAR_REGISTER ( &sk_hgrunt_gspeed3 );

	// Houndeye
	CVAR_REGISTER ( &sk_houndeye_health1 );// {"sk_houndeye_health1","0"};
	CVAR_REGISTER ( &sk_houndeye_health2 );// {"sk_houndeye_health2","0"};
	CVAR_REGISTER ( &sk_houndeye_health3 );// {"sk_houndeye_health3","0"};

	CVAR_REGISTER ( &sk_houndeye_dmg_blast1 );// {"sk_houndeye_dmg_blast1","0"};
	CVAR_REGISTER ( &sk_houndeye_dmg_blast2 );// {"sk_houndeye_dmg_blast2","0"};
	CVAR_REGISTER ( &sk_houndeye_dmg_blast3 );// {"sk_houndeye_dmg_blast3","0"};


	// ISlave
	CVAR_REGISTER ( &sk_islave_health1 );// {"sk_islave_health1","0"};
	CVAR_REGISTER ( &sk_islave_health2 );// {"sk_islave_health2","0"};
	CVAR_REGISTER ( &sk_islave_health3 );// {"sk_islave_health3","0"};

	CVAR_REGISTER ( &sk_islave_dmg_claw1 );// {"sk_islave_dmg_claw1","0"};
	CVAR_REGISTER ( &sk_islave_dmg_claw2 );// {"sk_islave_dmg_claw2","0"};
	CVAR_REGISTER ( &sk_islave_dmg_claw3 );// {"sk_islave_dmg_claw3","0"};

	CVAR_REGISTER ( &sk_islave_dmg_clawrake1	);// {"sk_islave_dmg_clawrake1","0"};
	CVAR_REGISTER ( &sk_islave_dmg_clawrake2	);// {"sk_islave_dmg_clawrake2","0"};
	CVAR_REGISTER ( &sk_islave_dmg_clawrake3	);// {"sk_islave_dmg_clawrake3","0"};
		
	CVAR_REGISTER ( &sk_islave_dmg_zap1 );// {"sk_islave_dmg_zap1","0"};
	CVAR_REGISTER ( &sk_islave_dmg_zap2 );// {"sk_islave_dmg_zap2","0"};
	CVAR_REGISTER ( &sk_islave_dmg_zap3 );// {"sk_islave_dmg_zap3","0"};


	// Icthyosaur
	CVAR_REGISTER ( &sk_ichthyosaur_health1	);// {"sk_ichthyosaur_health1","0"};
	CVAR_REGISTER ( &sk_ichthyosaur_health2	);// {"sk_ichthyosaur_health2","0"};
	CVAR_REGISTER ( &sk_ichthyosaur_health3	);// {"sk_ichthyosaur_health3","0"};

	CVAR_REGISTER ( &sk_ichthyosaur_shake1	);// {"sk_ichthyosaur_health3","0"};
	CVAR_REGISTER ( &sk_ichthyosaur_shake2	);// {"sk_ichthyosaur_health3","0"};
	CVAR_REGISTER ( &sk_ichthyosaur_shake3	);// {"sk_ichthyosaur_health3","0"};



	// Leech
	CVAR_REGISTER ( &sk_leech_health1 );// {"sk_leech_health1","0"};
	CVAR_REGISTER ( &sk_leech_health2 );// {"sk_leech_health2","0"};
	CVAR_REGISTER ( &sk_leech_health3 );// {"sk_leech_health3","0"};

	CVAR_REGISTER ( &sk_leech_dmg_bite1 );// {"sk_leech_dmg_bite1","0"};
	CVAR_REGISTER ( &sk_leech_dmg_bite2 );// {"sk_leech_dmg_bite2","0"};
	CVAR_REGISTER ( &sk_leech_dmg_bite3 );// {"sk_leech_dmg_bite3","0"};


	// Controller
	CVAR_REGISTER ( &sk_controller_health1 );
	CVAR_REGISTER ( &sk_controller_health2 );
	CVAR_REGISTER ( &sk_controller_health3 );

	CVAR_REGISTER ( &sk_controller_dmgzap1 );
	CVAR_REGISTER ( &sk_controller_dmgzap2 );
	CVAR_REGISTER ( &sk_controller_dmgzap3 );

	CVAR_REGISTER ( &sk_controller_speedball1 );
	CVAR_REGISTER ( &sk_controller_speedball2 );
	CVAR_REGISTER ( &sk_controller_speedball3 );

	CVAR_REGISTER ( &sk_controller_dmgball1 );
	CVAR_REGISTER ( &sk_controller_dmgball2 );
	CVAR_REGISTER ( &sk_controller_dmgball3 );

	// Nihilanth
	CVAR_REGISTER ( &sk_nihilanth_health1 );// {"sk_nihilanth_health1","0"};
	CVAR_REGISTER ( &sk_nihilanth_health2 );// {"sk_nihilanth_health2","0"};
	CVAR_REGISTER ( &sk_nihilanth_health3 );// {"sk_nihilanth_health3","0"};

	CVAR_REGISTER ( &sk_nihilanth_zap1 );
	CVAR_REGISTER ( &sk_nihilanth_zap2 );
	CVAR_REGISTER ( &sk_nihilanth_zap3 );

	// Scientist
	CVAR_REGISTER ( &sk_scientist_health1 );// {"sk_scientist_health1","0"};
	CVAR_REGISTER ( &sk_scientist_health2 );// {"sk_scientist_health2","0"};
	CVAR_REGISTER ( &sk_scientist_health3 );// {"sk_scientist_health3","0"};


	// Snark
	CVAR_REGISTER ( &sk_snark_health1 );// {"sk_snark_health1","0"};
	CVAR_REGISTER ( &sk_snark_health2 );// {"sk_snark_health2","0"};
	CVAR_REGISTER ( &sk_snark_health3 );// {"sk_snark_health3","0"};

	CVAR_REGISTER ( &sk_snark_dmg_bite1 );// {"sk_snark_dmg_bite1","0"};
	CVAR_REGISTER ( &sk_snark_dmg_bite2 );// {"sk_snark_dmg_bite2","0"};
	CVAR_REGISTER ( &sk_snark_dmg_bite3 );// {"sk_snark_dmg_bite3","0"};

	CVAR_REGISTER ( &sk_snark_dmg_pop1 );// {"sk_snark_dmg_pop1","0"};
	CVAR_REGISTER ( &sk_snark_dmg_pop2 );// {"sk_snark_dmg_pop2","0"};
	CVAR_REGISTER ( &sk_snark_dmg_pop3 );// {"sk_snark_dmg_pop3","0"};



	// Zombie
	CVAR_REGISTER ( &sk_zombie_health1 );// {"sk_zombie_health1","0"};
	CVAR_REGISTER ( &sk_zombie_health2 );// {"sk_zombie_health3","0"};
	CVAR_REGISTER ( &sk_zombie_health3 );// {"sk_zombie_health3","0"};

	CVAR_REGISTER ( &sk_zombie_dmg_one_slash1 );// {"sk_zombie_dmg_one_slash1","0"};
	CVAR_REGISTER ( &sk_zombie_dmg_one_slash2 );// {"sk_zombie_dmg_one_slash2","0"};
	CVAR_REGISTER ( &sk_zombie_dmg_one_slash3 );// {"sk_zombie_dmg_one_slash3","0"};

	CVAR_REGISTER ( &sk_zombie_dmg_both_slash1 );// {"sk_zombie_dmg_both_slash1","0"};
	CVAR_REGISTER ( &sk_zombie_dmg_both_slash2 );// {"sk_zombie_dmg_both_slash2","0"};
	CVAR_REGISTER ( &sk_zombie_dmg_both_slash3 );// {"sk_zombie_dmg_both_slash3","0"};


	//Turret
	CVAR_REGISTER ( &sk_turret_health1 );// {"sk_turret_health1","0"};
	CVAR_REGISTER ( &sk_turret_health2 );// {"sk_turret_health2","0"};
	CVAR_REGISTER ( &sk_turret_health3 );// {"sk_turret_health3","0"};


	// MiniTurret
	CVAR_REGISTER ( &sk_miniturret_health1 );// {"sk_miniturret_health1","0"};
	CVAR_REGISTER ( &sk_miniturret_health2 );// {"sk_miniturret_health2","0"};
	CVAR_REGISTER ( &sk_miniturret_health3 );// {"sk_miniturret_health3","0"};


	// Sentry Turret
	CVAR_REGISTER ( &sk_sentry_health1 );// {"sk_sentry_health1","0"};
	CVAR_REGISTER ( &sk_sentry_health2 );// {"sk_sentry_health2","0"};
	CVAR_REGISTER ( &sk_sentry_health3 );// {"sk_sentry_health3","0"};


	// PLAYER WEAPONS

	// Crowbar whack
	CVAR_REGISTER ( &sk_plr_crowbar1 );// {"sk_plr_crowbar1","0"};
	CVAR_REGISTER ( &sk_plr_crowbar2 );// {"sk_plr_crowbar2","0"};
	CVAR_REGISTER ( &sk_plr_crowbar3 );// {"sk_plr_crowbar3","0"};

	// Glock Round
	CVAR_REGISTER ( &sk_plr_9mm_bullet1 );// {"sk_plr_9mm_bullet1","0"};
	CVAR_REGISTER ( &sk_plr_9mm_bullet2 );// {"sk_plr_9mm_bullet2","0"};
	CVAR_REGISTER ( &sk_plr_9mm_bullet3 );// {"sk_plr_9mm_bullet3","0"};

	// 357 Round
	CVAR_REGISTER ( &sk_plr_357_bullet1 );// {"sk_plr_357_bullet1","0"};
	CVAR_REGISTER ( &sk_plr_357_bullet2 );// {"sk_plr_357_bullet2","0"};
	CVAR_REGISTER ( &sk_plr_357_bullet3 );// {"sk_plr_357_bullet3","0"};

	// MP5 Round
	CVAR_REGISTER ( &sk_plr_9mmAR_bullet1 );// {"sk_plr_9mmAR_bullet1","0"};
	CVAR_REGISTER ( &sk_plr_9mmAR_bullet2 );// {"sk_plr_9mmAR_bullet2","0"};
	CVAR_REGISTER ( &sk_plr_9mmAR_bullet3 );// {"sk_plr_9mmAR_bullet3","0"};


	// M203 grenade
	CVAR_REGISTER ( &sk_plr_9mmAR_grenade1 );// {"sk_plr_9mmAR_grenade1","0"};
	CVAR_REGISTER ( &sk_plr_9mmAR_grenade2 );// {"sk_plr_9mmAR_grenade2","0"};
	CVAR_REGISTER ( &sk_plr_9mmAR_grenade3 );// {"sk_plr_9mmAR_grenade3","0"};


	// Shotgun buckshot
	CVAR_REGISTER ( &sk_plr_buckshot1 );// {"sk_plr_buckshot1","0"};
	CVAR_REGISTER ( &sk_plr_buckshot2 );// {"sk_plr_buckshot2","0"};
	CVAR_REGISTER ( &sk_plr_buckshot3 );// {"sk_plr_buckshot3","0"};


	// Crossbow
	CVAR_REGISTER ( &sk_plr_xbow_bolt_monster1 );// {"sk_plr_xbow_bolt1","0"};
	CVAR_REGISTER ( &sk_plr_xbow_bolt_monster2 );// {"sk_plr_xbow_bolt2","0"};
	CVAR_REGISTER ( &sk_plr_xbow_bolt_monster3 );// {"sk_plr_xbow_bolt3","0"};

	CVAR_REGISTER ( &sk_plr_xbow_bolt_client1 );// {"sk_plr_xbow_bolt1","0"};
	CVAR_REGISTER ( &sk_plr_xbow_bolt_client2 );// {"sk_plr_xbow_bolt2","0"};
	CVAR_REGISTER ( &sk_plr_xbow_bolt_client3 );// {"sk_plr_xbow_bolt3","0"};


	// RPG
	CVAR_REGISTER ( &sk_plr_rpg1 );// {"sk_plr_rpg1","0"};
	CVAR_REGISTER ( &sk_plr_rpg2 );// {"sk_plr_rpg2","0"};
	CVAR_REGISTER ( &sk_plr_rpg3 );// {"sk_plr_rpg3","0"};


	// Gauss Gun
	CVAR_REGISTER ( &sk_plr_gauss1 );// {"sk_plr_gauss1","0"};
	CVAR_REGISTER ( &sk_plr_gauss2 );// {"sk_plr_gauss2","0"};
	CVAR_REGISTER ( &sk_plr_gauss3 );// {"sk_plr_gauss3","0"};


	// Egon Gun
	CVAR_REGISTER ( &sk_plr_egon_narrow1 );// {"sk_plr_egon_narrow1","0"};
	CVAR_REGISTER ( &sk_plr_egon_narrow2 );// {"sk_plr_egon_narrow2","0"};
	CVAR_REGISTER ( &sk_plr_egon_narrow3 );// {"sk_plr_egon_narrow3","0"};

	CVAR_REGISTER ( &sk_plr_egon_wide1 );// {"sk_plr_egon_wide1","0"};
	CVAR_REGISTER ( &sk_plr_egon_wide2 );// {"sk_plr_egon_wide2","0"};
	CVAR_REGISTER ( &sk_plr_egon_wide3 );// {"sk_plr_egon_wide3","0"};


	// Hand Grendade
	CVAR_REGISTER ( &sk_plr_hand_grenade1 );// {"sk_plr_hand_grenade1","0"};
	CVAR_REGISTER ( &sk_plr_hand_grenade2 );// {"sk_plr_hand_grenade2","0"};
	CVAR_REGISTER ( &sk_plr_hand_grenade3 );// {"sk_plr_hand_grenade3","0"};


	// Satchel Charge
	CVAR_REGISTER ( &sk_plr_satchel1 );// {"sk_plr_satchel1","0"};
	CVAR_REGISTER ( &sk_plr_satchel2 );// {"sk_plr_satchel2","0"};
	CVAR_REGISTER ( &sk_plr_satchel3 );// {"sk_plr_satchel3","0"};


	// Tripmine
	CVAR_REGISTER ( &sk_plr_tripmine1 );// {"sk_plr_tripmine1","0"};
	CVAR_REGISTER ( &sk_plr_tripmine2 );// {"sk_plr_tripmine2","0"};
	CVAR_REGISTER ( &sk_plr_tripmine3 );// {"sk_plr_tripmine3","0"};


	// WORLD WEAPONS
	CVAR_REGISTER ( &sk_12mm_bullet1 );// {"sk_12mm_bullet1","0"};
	CVAR_REGISTER ( &sk_12mm_bullet2 );// {"sk_12mm_bullet2","0"};
	CVAR_REGISTER ( &sk_12mm_bullet3 );// {"sk_12mm_bullet3","0"};

	CVAR_REGISTER ( &sk_9mmAR_bullet1 );// {"sk_9mm_bullet1","0"};
	CVAR_REGISTER ( &sk_9mmAR_bullet2 );// {"sk_9mm_bullet1","0"};
	CVAR_REGISTER ( &sk_9mmAR_bullet3 );// {"sk_9mm_bullet1","0"};

	CVAR_REGISTER ( &sk_9mm_bullet1 );// {"sk_9mm_bullet1","0"};
	CVAR_REGISTER ( &sk_9mm_bullet2 );// {"sk_9mm_bullet2","0"};
	CVAR_REGISTER ( &sk_9mm_bullet3 );// {"sk_9mm_bullet3","0"};


	// HORNET
	CVAR_REGISTER ( &sk_hornet_dmg1 );// {"sk_hornet_dmg1","0"};
	CVAR_REGISTER ( &sk_hornet_dmg2 );// {"sk_hornet_dmg2","0"};
	CVAR_REGISTER ( &sk_hornet_dmg3 );// {"sk_hornet_dmg3","0"};

	// HEALTH/SUIT CHARGE DISTRIBUTION
	CVAR_REGISTER ( &sk_suitcharger1 );
	CVAR_REGISTER ( &sk_suitcharger2 );
	CVAR_REGISTER ( &sk_suitcharger3 );

	CVAR_REGISTER ( &sk_battery1 );
	CVAR_REGISTER ( &sk_battery2 );
	CVAR_REGISTER ( &sk_battery3 );

	CVAR_REGISTER ( &sk_healthcharger1 );
	CVAR_REGISTER ( &sk_healthcharger2 );
	CVAR_REGISTER ( &sk_healthcharger3 );

	CVAR_REGISTER ( &sk_healthkit1 );
	CVAR_REGISTER ( &sk_healthkit2 );
	CVAR_REGISTER ( &sk_healthkit3 );

	CVAR_REGISTER ( &sk_scientist_heal1 );
	CVAR_REGISTER ( &sk_scientist_heal2 );
	CVAR_REGISTER ( &sk_scientist_heal3 );

// monster damage adjusters
	CVAR_REGISTER ( &sk_monster_head1 );
	CVAR_REGISTER ( &sk_monster_head2 );
	CVAR_REGISTER ( &sk_monster_head3 );

	CVAR_REGISTER ( &sk_monster_chest1 );
	CVAR_REGISTER ( &sk_monster_chest2 );
	CVAR_REGISTER ( &sk_monster_chest3 );

	CVAR_REGISTER ( &sk_monster_stomach1 );
	CVAR_REGISTER ( &sk_monster_stomach2 );
	CVAR_REGISTER ( &sk_monster_stomach3 );

	CVAR_REGISTER ( &sk_monster_arm1 );
	CVAR_REGISTER ( &sk_monster_arm2 );
	CVAR_REGISTER ( &sk_monster_arm3 );

	CVAR_REGISTER ( &sk_monster_leg1 );
	CVAR_REGISTER ( &sk_monster_leg2 );
	CVAR_REGISTER ( &sk_monster_leg3 );

// player damage adjusters
	CVAR_REGISTER ( &sk_player_head1 );
	CVAR_REGISTER ( &sk_player_head2 );
	CVAR_REGISTER ( &sk_player_head3 );

	CVAR_REGISTER ( &sk_player_chest1 );
	CVAR_REGISTER ( &sk_player_chest2 );
	CVAR_REGISTER ( &sk_player_chest3 );

	CVAR_REGISTER ( &sk_player_stomach1 );
	CVAR_REGISTER ( &sk_player_stomach2 );
	CVAR_REGISTER ( &sk_player_stomach3 );

	CVAR_REGISTER ( &sk_player_arm1 );
	CVAR_REGISTER ( &sk_player_arm2 );
	CVAR_REGISTER ( &sk_player_arm3 );

	CVAR_REGISTER ( &sk_player_leg1 );
	CVAR_REGISTER ( &sk_player_leg2 );
	CVAR_REGISTER ( &sk_player_leg3 );
// END REGISTER CVARS FOR SKILL LEVEL STUFF

	SERVER_COMMAND( "exec skill.cfg\n" );

	WorldPhysic->InitPhysic();	// initialize physic world
	LinkUserMessages();			// yes in the Xash3D we can register messages here

	// initialize material system
	COM_InitMatdef();
	SV_InitMaterials();
	tf_handshake_server::RegisterCvars();	// P15ax.5: the published handshake cvars
	tf_locked_server::Enforce( "init" );	// P15ax.3: every cvar is registered now: the locked rules from the first moment (mp_footsteps, sv_aim and the others)
}

void GameDLLShutdown( void )
{
	WorldPhysic->FreePhysic();	// release physic world
}
