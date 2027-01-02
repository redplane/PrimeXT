cmake_minimum_required(VERSION 3.19)

project(server)
include(CheckIncludeFile)
include(CompilerRuntime)
check_include_file("tgmath.h" HAVE_TGMATH_H)

list(APPEND SVDLL_SOURCES
	"animating.cpp"
	"animation.cpp"
	"cbase.cpp"
	"client.cpp"
	"combat.cpp"
	"defaultai.cpp"
	"ggrenade.cpp"
	"base_tank.cpp"
	"dll_int.cpp"
	"effects.cpp"
	"ehandle.cpp"
	"game.cpp"
	"globals.cpp"
	"h_ai.cpp"
	"items.cpp"
	"lights.cpp"
	"mapents.cpp"
	"maprules.cpp"
	"monsters.cpp"
	"monsterstate.cpp"
	"nodes.cpp"
	"physic.cpp"
	"plats.cpp"
	"player.cpp"
	"ropes/CElectrifiedWire.cpp"
	"ropes/CRope.cpp"
	"ropes/CRopeSegment.cpp"
	"schedule.cpp"
	"scripted.cpp"
	"saverestore.cpp"
	"skill.cpp"
	"sound.cpp"
	"soundent.cpp"
	"spectator.cpp"
	"stats.cpp"
	"strings.cpp"
	"subs.cpp"
	"sv_materials.cpp"
	"triggers.cpp"
	"user_messages.cpp"
	"util.cpp"
	"weapons.cpp"
	"server_weapon_layer_impl.cpp"
	"tf_radar.cpp"
	"tf_item_push_server.cpp"
	"tf_bullets.cpp"
	"tf_shield_server.cpp"
	"tf_hitbox_debug.cpp"
	"tf_hitbox_pose.cpp"	# P15ct.9
	"tf_hitbox_test.cpp"	# P15ct.9
	"tf_shield_test.cpp"
	"tf_player_pitch_test.cpp"
	"tf_dropped_items_server.cpp"
	"tf_dropped_items_test.cpp"
	"tf_corpse_test.cpp"
	"tf_gore_test.cpp"
	"tf_occlusion.cpp"
	"tf_bomb.cpp"
	"tf_spawn_file_server.cpp"
	"tf_hostage_spawn_server.cpp"
	"tf_intermission_server.cpp"
	"tf_kill_mark_server.cpp"
	"tf_spectate.cpp"	# P15ca.15
	"tf_name_tags_server.cpp"	# P15ca.20
	"tf_hostage_hp_server.cpp"	# P15cu.1
	"tf_player_marks_server.cpp"	# P15ch.1
	"tf_killcam_server.cpp"
	"tf_killcam_gate.cpp"	# P15ca.18.3
	"tf_intermission_join.cpp"
	"tf_player_grenade.cpp"
	"tf_player_melee.cpp"
	"tf_flash_trace.cpp"
	"tf_bomb_vis.cpp"
	"tf_bomb_drop.cpp"	# P15cf.1
	"tf_map_reset.cpp"
	"tf_corpse_support.cpp"
	"tf_eye_server.cpp"
	"tf_loadout_server.cpp"
	"tf_attach_server.cpp"	# P15db.1
	"tf_variant_pool_server.cpp"	# P15db.5
	"tf_attach_test.cpp"	# P15db.4 (test build only inside)
	"tf_loadout_lock_server.cpp"	# P15da.1
	"tf_loadout_lock_test.cpp"	# P15da.1
	"tf_magazines_server.cpp"	# P15cr.2
	"tf_loadout_test.cpp"
	"tf_armour_test.cpp"
	"tf_shotgun_test.cpp"	# P15dg.5 (test build only inside)
	"tf_knockback_test.cpp"
	"tf_vip_test.cpp"
	"tf_vip_server.cpp"
	"tf_hostage_server.cpp"
	"tf_hostage_test.cpp"
	"tf_melee_test.cpp"
	"tf_locked_server.cpp"
	"tf_handshake_server.cpp"
	"tf_ghost_server.cpp"
	"tf_ghost_test.cpp"
	"tf_zombie_server.cpp"	# P15ci.1
	"tf_zombie_test.cpp"
	"tf_survivor_test.cpp"	# P15cr.4
	"tf_nemesis_test.cpp"	# P15cs.1
	"tf_zombie_type_server.cpp"	# P15cr.4
	"tf_gungame_server.cpp"	# P15cz.1
	"tf_weather_server.cpp"	# P15ck.2
	"tf_weather_test.cpp"
	"tf_map_vote_server.cpp"
	"tf_team_vote_server.cpp"
	"tf_chat_server.cpp"	# P15co.1
	"tf_handshake_test.cpp"
	"tf_locked_test.cpp"
	"world.cpp"
)

# shared source files
list(APPEND SVDLL_SOURCES
	"${CMAKE_SOURCE_DIR}/game_shared/bone_setup.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/common.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/ikcontext.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/mathlib.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/matrix.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/material.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/plane.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/playermove.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/stringlib.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_game_mode.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_ghost_rules.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_zombie_rules.cpp"	# P15ci.1
	"${CMAKE_SOURCE_DIR}/game_shared/tf_zombie_type.cpp"	# P15cr.4
	"${CMAKE_SOURCE_DIR}/game_shared/tf_deathmatch_type.cpp"	# P15cz.1
	"${CMAKE_SOURCE_DIR}/game_shared/tf_gungame_rules.cpp"	# P15cz.1
	"${CMAKE_SOURCE_DIR}/game_shared/tf_variant_pool.cpp"	# P15db.5
	"${CMAKE_SOURCE_DIR}/game_shared/tf_gungame_order.cpp"	# P15dc.1
	"${CMAKE_SOURCE_DIR}/game_shared/tf_survivor_rules.cpp"	# P15cr.4
	"${CMAKE_SOURCE_DIR}/game_shared/tf_nemesis_rules.cpp"	# P15cs.1
	"${CMAKE_SOURCE_DIR}/game_shared/tf_drawn_pose.cpp"	# P15ct.9
	"${CMAKE_SOURCE_DIR}/game_shared/tf_drawn_view.cpp"	# P15ct.9
	"${CMAKE_SOURCE_DIR}/game_shared/tf_hitbox_lag.cpp"	# P15ct.9
	"${CMAKE_SOURCE_DIR}/game_shared/tf_hitbox_rules.cpp"	# P15ct.9
	"${CMAKE_SOURCE_DIR}/game_shared/tf_weather_rules.cpp"	# P15ck.2
	"${CMAKE_SOURCE_DIR}/game_shared/tf_weather_storm.cpp"	# P15ck.7
	"${CMAKE_SOURCE_DIR}/game_shared/tf_weather_choice.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_weather_maps.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_weather_skies.cpp"	# P15ck.3
	"${CMAKE_SOURCE_DIR}/game_shared/tf_weather_fog.cpp"	# P15ck.6
	"${CMAKE_SOURCE_DIR}/game_shared/tf_zombie_class.cpp"	# P15ci.2
	"${CMAKE_SOURCE_DIR}/game_shared/tf_zombie_assets.cpp"	# a missing zombie model is an error
	"${CMAKE_SOURCE_DIR}/game_shared/tf_viewmodel_opacity.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_vip_rules.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_hostage_rules.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_hostage_ban.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_hostage_control.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_hostage_follow.cpp"	# P15ct.7
	"${CMAKE_SOURCE_DIR}/game_shared/tf_hostage_lost.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_locked_rules.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_handshake.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_team_choice.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_next_map.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_map_vote.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_chat.cpp"	# P15co.1
	"${CMAKE_SOURCE_DIR}/game_shared/tf_chat_notes.cpp"	# P15co.4
	"${CMAKE_SOURCE_DIR}/game_shared/tf_team_vote.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_create_server.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_version.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_loadout_choice.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_variant_names.cpp"	# P15db.1
	"${CMAKE_SOURCE_DIR}/game_shared/tf_loadout_lock.cpp"	# P15da.1
	"${CMAKE_SOURCE_DIR}/game_shared/tf_armour.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_damage_kind.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_knockback.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_dropped_items.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_weapon_data_parse.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_teams.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_bomb_rules.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_round_rules.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_mission_result.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_kill_mark.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_spectate_rules.cpp"	# P15ca.15
	"${CMAKE_SOURCE_DIR}/game_shared/tf_tdm_rules.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_name_tags.cpp"	# P15ca.20
	"${CMAKE_SOURCE_DIR}/game_shared/tf_hostage_hp.cpp"	# P15cu.1
	"${CMAKE_SOURCE_DIR}/game_shared/tf_player_marks.cpp"	# P15ch.1
	"${CMAKE_SOURCE_DIR}/game_shared/tf_corpse_rules.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_gore.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_ffa_rules.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_spawn_pick.cpp"	# P15cg.5
	"${CMAKE_SOURCE_DIR}/game_shared/tf_spawn_file.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_hostage_spawn.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_radar_order.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_radar_rules.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_killcam.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_eye_height.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_eye_model.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/vector.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/virtualfs.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/trace.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/weapon_context.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/seeded_random_generator.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/meshdesc.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/meshdesc_factory.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/filesystem_utils.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/filesystem_manager.cpp"
	"${CMAKE_SOURCE_DIR}/public/crclib.cpp"
)

if(ENABLE_PHYSX)
	include(FindPhysX)
	list(APPEND SVDLL_SOURCES
		"physx/physx_impl.cpp"
		"physx/event_handler.cpp"
		"physx/assert_handler.cpp"
		"physx/collision_filter_data.cpp"
		"physx/contact_modify_callback.cpp"
		"physx/debug_renderer.cpp"
		"physx/decomposed_shape.cpp"
		"physx/holdable_item_controller.cpp"
		"physx/io_streams.cpp"
		"physx/error_stream.cpp"
	)
endif()

file(GLOB ENTITIES_SOURCES "entities/*.cpp")
file(GLOB MONSTERS_SOURCES "monsters/*.cpp")
file(GLOB WEAPONS_SOURCES "weapons/*.cpp")
file(GLOB GAMERULES_SOURCES "gamerules/*.cpp")
file(GLOB WEAPONS_SHARED_SOURCES "${CMAKE_SOURCE_DIR}/game_shared/weapons/*.cpp")
file(GLOB NAV_SHARED_SOURCES "${CMAKE_SOURCE_DIR}/game_shared/nav/*.cpp")
file(GLOB NAV_SOURCES "nav/*.cpp")
file(GLOB NPC_SHARED_SOURCES "${CMAKE_SOURCE_DIR}/game_shared/npc/*.cpp")
file(GLOB NPC_SOURCES "npc/*.cpp")
file(GLOB BOT_SHARED_SOURCES "${CMAKE_SOURCE_DIR}/game_shared/bot/*.cpp")
file(GLOB BOT_SOURCES "bot/*.cpp")

# add .def file to sources
if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
	list(APPEND SVDLL_SOURCES "server.def")
endif()

list(APPEND SVDLL_SOURCES ${ENTITIES_SOURCES})
list(APPEND SVDLL_SOURCES ${MONSTERS_SOURCES})
list(APPEND SVDLL_SOURCES ${WEAPONS_SOURCES})
list(APPEND SVDLL_SOURCES ${GAMERULES_SOURCES})
list(APPEND SVDLL_SOURCES ${WEAPONS_SHARED_SOURCES})
list(APPEND SVDLL_SOURCES ${NAV_SHARED_SOURCES})
list(APPEND SVDLL_SOURCES ${NAV_SOURCES})
list(APPEND SVDLL_SOURCES ${NPC_SHARED_SOURCES})
list(APPEND SVDLL_SOURCES ${NPC_SOURCES})
list(APPEND SVDLL_SOURCES ${BOT_SHARED_SOURCES})
list(APPEND SVDLL_SOURCES ${BOT_SOURCES})
add_library(${PROJECT_NAME} SHARED ${SVDLL_SOURCES})
add_dependencies(${PROJECT_NAME} build_info)

target_include_directories(${PROJECT_NAME} PRIVATE
	"."
	"monsters"
	"weapons"
	"entities"
	"gamerules"
	"wpn_shared"
	"${CMAKE_SOURCE_DIR}/common"
	"${CMAKE_SOURCE_DIR}/engine"
	"${CMAKE_SOURCE_DIR}/game_shared"
	"${CMAKE_SOURCE_DIR}/public"
)

if(HAVE_TGMATH_H)
	target_compile_definitions(${PROJECT_NAME} PRIVATE HAVE_TGMATH_H=1)
endif()

if(ENABLE_PHYSX)
	target_include_directories(${PROJECT_NAME} PRIVATE "physx")
	target_compile_definitions(${PROJECT_NAME} PRIVATE USE_PHYSICS_ENGINE=1)
endif()

if(NOT MSVC)
	target_compile_options(${PROJECT_NAME} PRIVATE -fno-exceptions) # GCC/Clang flag
	target_compile_options(${PROJECT_NAME} PRIVATE -Wno-write-strings) # GCC/Clang flag
	target_compile_options(${PROJECT_NAME} PRIVATE -fvisibility=hidden) # GCC/Clang flag
	target_compile_definitions(${PROJECT_NAME} PRIVATE _LINUX=1 LINUX=1) # It seems enough for all non-Win32 systems
	target_compile_definitions(${PROJECT_NAME} PRIVATE stricmp=strcasecmp strnicmp=strncasecmp)
	if(NOT MINGW)
		target_compile_definitions(${PROJECT_NAME} PRIVATE _snprintf=snprintf _vsnprintf=vsnprintf)
	endif()
else()
	# disable annoying CRT warnings
	target_compile_definitions(${PROJECT_NAME} PRIVATE _CRT_SECURE_NO_WARNINGS=1 _CRT_NONSTDC_NO_DEPRECATE=1)
endif()

if(MSVC)
	# debug mode compiler flags
	target_compile_options(${PROJECT_NAME} PRIVATE $<$<CONFIG:Debug>:/Od>) # disable optimizing at all
	target_compile_options(${PROJECT_NAME} PRIVATE $<$<CONFIG:Debug>:/ZI>) # enable "Edit and Continue" MSVC feature
	target_link_options(${PROJECT_NAME} PRIVATE $<$<CONFIG:Debug>:
		/INCREMENTAL 
		/SAFESEH:NO
	>)

	# release mode compiler flags
	target_compile_options(${PROJECT_NAME} PRIVATE $<$<CONFIG:Release,RelWithDebInfo>:/O2>) # enable optimizing to maximize speed
	target_compile_options(${PROJECT_NAME} PRIVATE $<$<CONFIG:Release>:/GL>) # enable whole program optimization

	# enable dynamic debugging feature for release mode
	if(CMAKE_SIZEOF_VOID_P EQUAL 8)
		target_compile_options(${PROJECT_NAME} PRIVATE $<$<CONFIG:RelWithDebInfo>:/dynamicdeopt>)
		target_link_options(${PROJECT_NAME} PRIVATE $<$<CONFIG:RelWithDebInfo>:/dynamicdeopt>)
	endif()
endif()

# set static compiler runtime
if(ENABLE_STATIC_CRT_LINKING)
	set_compiler_runtime(${PROJECT_NAME} STATIC)
endif()

# link dependency libraries
find_package(fmt CONFIG REQUIRED)
target_link_libraries(${PROJECT_NAME} PRIVATE fmt::fmt)

# P15az.6: the server reads the shield's back row with the shared data-file parsers
find_package(RapidJSON CONFIG REQUIRED)
target_link_libraries(${PROJECT_NAME} PRIVATE rapidjson)

if(ENABLE_PHYSX)
	find_package(PhysX REQUIRED)
	target_link_libraries(${PROJECT_NAME} PRIVATE
		PhysX::PhysX
	)
	find_path(PHYSX_HEADERS_DIR "PxPhysicsAPI.h")
	target_include_directories(${PROJECT_NAME} PRIVATE
		"${PHYSX_HEADERS_DIR}"
		"${PHYSX_HEADERS_DIR}/cooking"
		"${PHYSX_HEADERS_DIR}/geometry"
		"${PHYSX_HEADERS_DIR}/foundation"
	)
endif()

if(XASH_ANDROID)
	target_link_libraries(${PROJECT_NAME} PRIVATE log)
endif()

set_target_properties (${PROJECT_NAME} PROPERTIES
	CXX_STANDARD 17
	CXX_STANDARD_REQUIRED YES
	CXX_EXTENSIONS NO
	POSITION_INDEPENDENT_CODE 1
)

# disable library prefix for Windows/iOS/Linux
if(APPLE OR WIN32 OR ${CMAKE_SYSTEM_NAME} STREQUAL "Linux")
	set_target_properties(${PROJECT_NAME} PROPERTIES
		OUTPUT_NAME ${SERVER_LIBRARY_NAME}
		PREFIX "")
endif()

# copy .pdb files to install directory too
if(MSVC)
	install(FILES $<TARGET_PDB_FILE:${PROJECT_NAME}> DESTINATION "${GAMEDIR}/${SERVER_INSTALL_DIR}/" OPTIONAL)
endif()

install(TARGETS ${PROJECT_NAME}
	DESTINATION "${GAMEDIR}/${SERVER_INSTALL_DIR}/"
	PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE
	    GROUP_READ GROUP_EXECUTE
		WORLD_READ WORLD_EXECUTE
)
