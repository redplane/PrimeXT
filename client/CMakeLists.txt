cmake_minimum_required(VERSION 3.19)

project(client)
include(CheckIncludeFile)
include(CompilerRuntime)
check_include_file("tgmath.h" HAVE_TGMATH_H)

# client source files
list(APPEND CLDLL_SOURCES
	"ammo.cpp"
	"ammo_secondary.cpp"
	"ammohistory.cpp"
	"cdll_int.cpp"
	"death.cpp"
	"geiger.cpp"
	"health.cpp"
	"entity.cpp"
	"hud.cpp"
	"hud_msg.cpp"
	"hud_redraw.cpp"
	"hud_update.cpp"
	"hud_minimap.cpp"
	"hud_spread_debug.cpp"
	"hud_meter.cpp"
	"tf_meter_selftest.cpp"
	"hud_test_build_tag.cpp"
	"hud_firemode.cpp"
	"hud_crosshair.cpp"
	"hud_sniper_scope.cpp"
	"scope_math.cpp"
	"scope_selftest.cpp"
	"tf_studio_blend_selftest.cpp"
	"hud_style.cpp"
	"hud_panels.cpp"
	"hud_glyph_bake.cpp"
	"hud_panels_draw.cpp"
	"hud_style_selftest.cpp"
	"hud_panels_selftest.cpp"
	"tf_delayed_shells.cpp"
	"tf_back_weapon_draw.cpp"
	"tf_attach_draw.cpp"	# P15db.4
	"tf_npc_ground_draw.cpp"
	"tf_back_fit.cpp"
	"tf_ground_fit.cpp"
	"tf_ground_weapon_draw.cpp"
	"tf_hitbox_drawn.cpp"	# P15ct.9
	"tf_hitbox_selftest.cpp"	# P15ct.9
	"tf_weapon_data.cpp"
	"crosshair_math.cpp"
	"crosshair_selftest.cpp"
	"tf_accuracy_selftest.cpp"
	"tf_weapons_selftest.cpp"
	"tf_grenade_selftest.cpp"
	"tf_loadout_client.cpp"
	"tf_loadout_selftest.cpp"
	"tf_weapon_attach_selftest.cpp"	# P15db.1
	"tf_armour_selftest.cpp"
	"tf_damage_kind_selftest.cpp"
	"tf_flashbang_selftest.cpp"
	"tf_melee_selftest.cpp"
	"tf_shield_selftest.cpp"
	"tf_view_frame.cpp"
	"tf_flash_effect.cpp"
	"tf_owned_texture.cpp"
	"tf_hud_texture_selftest.cpp"
	"tf_occlusion_selftest.cpp"
	"tf_nav_selftest.cpp"
	"tf_navmesh_selftest.cpp"
	"tf_nav_danger_selftest.cpp"
	"tf_climb_selftest.cpp"
	"tf_bot_selftest.cpp"
	"tf_corpse_selftest.cpp"
	"tf_gore_selftest.cpp"
	"tf_npc_selftest.cpp"
	"tf_trigger_selftest.cpp"
	"tf_weapon_anim_selftest.cpp"
	"tf_view_tilt_selftest.cpp"
	"tf_viewmodel_style.cpp"
	"tf_viewmodel_style_selftest.cpp"
	"tf_material_selftest.cpp"
	"tf_eye_height_selftest.cpp"
	"tf_player_anim_selftest.cpp"
	"tf_mode_selftest.cpp"
	"tf_ghost_selftest.cpp"
	"tf_zombie_selftest.cpp"	# P15ci.1
	"tf_gungame_selftest.cpp"	# P15cz.1
	"tf_survivor_selftest.cpp"	# P15cr.4
	"tf_nemesis_selftest.cpp"	# P15cs.1
	"tf_sprint_fx_client.cpp"	# P15cr.1
	"tf_weather_client.cpp"	# P15ck.2
	"tf_weather_sound.cpp"	# P15ck.5
	"tf_weather_storm_client.cpp"	# P15ck.7
	"tf_weather_selftest.cpp"
	"tf_viewmodel_opacity_client.cpp"
	"tf_viewmodel_opacity_selftest.cpp"
	"tf_intermission_view.cpp"
	"tf_intermission_selftest.cpp"
	"tf_vip_selftest.cpp"
	"tf_hostage_selftest.cpp"
	"tf_version_selftest.cpp"
	"tf_player_body_selftest.cpp"
	"tf_locked_rules_selftest.cpp"
	"tf_create_server_selftest.cpp"
	"tf_map_capacity_selftest.cpp"
	"tf_dropdown_selftest.cpp"
	"tf_team_choice_selftest.cpp"
	"tf_handshake_selftest.cpp"
	"tf_server_list_selftest.cpp"
	"tf_version_client.cpp"
	"tf_debug_cvars.cpp"
	"hud_round_clock.cpp"
	"hud_spectate.cpp"	# P15ca.15
	"tf_spectate_client.cpp"
	"hud_bomb_notify.cpp"
	"tf_bomb_notify.cpp"
	"hud_mission_result.cpp"
	"hud_kill_mark.cpp"
	"tf_kill_mark_selftest.cpp"
	"tf_spectate_selftest.cpp"	# P15ca.15
	"tf_map_vote_client.cpp"
	"tf_chat_client.cpp"	# P15co.1
	"hud_chat.cpp"
	"tf_chat_selftest.cpp"
	"tf_bot_chat_selftest.cpp"	# P15co.5
	"tf_map_vote_selftest.cpp"
	"tf_team_vote_selftest.cpp"
	"tf_bomb_selftest.cpp"
	"hud_progress_bar.cpp"
	"minimap_markers.cpp"
	"hud_font_metrics.cpp"
	"minimap_selftest.cpp"
	"tf_killcam_selftest.cpp"
	"tf_killcam_client.cpp"
	"tf_name_tags_client.cpp"	# P15ca.20
	"tf_hostage_hp_client.cpp"	# P15cu.1
	"tf_zombie_hud.cpp"	# P15ci.2
	"tf_scaled_text.cpp"	# P15ci.6
	"tf_name_tags_selftest.cpp"
	"hud_player_marks.cpp"	# P15ch.1
	"hud_hostage.cpp"	# P15cm.5
	"tf_player_marks_selftest.cpp"
	"input.cpp"
	"input_xash3d.cpp"
	"input_mouse.cpp"
	"menu.cpp"
	"message.cpp"
	"motd.cpp"
	"parsemsg.cpp"
	"saytext.cpp"
	"scoreboard.cpp"
	"status_icons.cpp"
	"text_message.cpp"
	"train.cpp"
	"utils.cpp"
	"r_view.cpp"
	"postfx_controller.cpp"
	"postfx_parameters.cpp"
	"client_weapon_layer_impl.cpp"
	"weapon_predicting_context.cpp"
	"visualizer/debug_visualizer.cpp"
)

# shared source files
list(APPEND CLDLL_SOURCES
	"${CMAKE_SOURCE_DIR}/game_shared/bone_setup.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_drawn_pose.cpp"	# P15ct.9
	"${CMAKE_SOURCE_DIR}/game_shared/tf_drawn_view.cpp"	# P15ct.9
	"${CMAKE_SOURCE_DIR}/game_shared/tf_hitbox_lag.cpp"	# P15ct.9
	"${CMAKE_SOURCE_DIR}/game_shared/tf_hitbox_rules.cpp"	# P15ct.9
	"${CMAKE_SOURCE_DIR}/game_shared/common.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/ikcontext.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/jigglebones.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/material.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/mathlib.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/matrix.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/bounding_box.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/frustum.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/meshdesc.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/meshdesc_factory.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/playermove.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/procbones.cpp"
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
	"${CMAKE_SOURCE_DIR}/game_shared/tf_sprint_fx.cpp"	# P15cr.1
	"${CMAKE_SOURCE_DIR}/game_shared/tf_weather_rules.cpp"	# P15ck.2
	"${CMAKE_SOURCE_DIR}/game_shared/tf_weather_choice.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_weather_maps.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_weather_skies.cpp"	# P15ck.3
	"${CMAKE_SOURCE_DIR}/game_shared/tf_weather_light.cpp"	# P15ck.4
	"${CMAKE_SOURCE_DIR}/game_shared/tf_weather_storm.cpp"	# P15ck.7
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
	"${CMAKE_SOURCE_DIR}/game_shared/tf_create_server.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_map_capacity.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_dropdown_rule.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_handshake.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_team_choice.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_server_list.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_locked_rules.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_next_map.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_map_vote.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_chat.cpp"	# P15co.1
	"${CMAKE_SOURCE_DIR}/game_shared/tf_chat_notes.cpp"	# P15co.4
	"${CMAKE_SOURCE_DIR}/game_shared/tf_chat_bridge.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_chat_history.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_chat_mute.cpp"	# P15co.3
	"${CMAKE_SOURCE_DIR}/game_shared/tf_team_vote.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_version.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_loadout_choice.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_variant_names.cpp"	# P15db.1
	"${CMAKE_SOURCE_DIR}/game_shared/tf_loadout_lock.cpp"	# P15da.1
	"${CMAKE_SOURCE_DIR}/game_shared/tf_loadout_ui.cpp"	# P15da.2
	"${CMAKE_SOURCE_DIR}/game_shared/tf_armour.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_damage_kind.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_knockback.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_crosshair_options.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_dropped_items.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_weapon_data_parse.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_loadout_profile.cpp"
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
	"${CMAKE_SOURCE_DIR}/game_shared/tf_score_panel.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_radar_order.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_radar_rules.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_killcam.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_eye_height.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/tf_eye_model.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/virtualfs.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/trace.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/weapon_context.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/seeded_random_generator.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/filesystem_utils.cpp"
	"${CMAKE_SOURCE_DIR}/game_shared/filesystem_manager.cpp"
	"${CMAKE_SOURCE_DIR}/public/crclib.cpp"
)

# render source files
file(GLOB RENDER_SOURCES "render/*.cpp")

# entity wrappers source files
file(GLOB ENTITIES_SOURCES "entities/*.cpp")

# game events source files
file(GLOB GAME_EVENTS_SOURCES "events/*.cpp")

# weapon shared code source files
file(GLOB WEAPONS_SHARED_SOURCES "${CMAKE_SOURCE_DIR}/game_shared/weapons/*.cpp")

# P14b: shared waypoint navigation (pure, engine-free)
file(GLOB NAV_SHARED_SOURCES "${CMAKE_SOURCE_DIR}/game_shared/nav/*.cpp")
file(GLOB BOT_SHARED_SOURCES "${CMAKE_SOURCE_DIR}/game_shared/bot/*.cpp")
file(GLOB NPC_SHARED_SOURCES "${CMAKE_SOURCE_DIR}/game_shared/npc/*.cpp")

# ImGui source files
list(APPEND IMGUI_SOURCES
	"ui/vgui_support_int.cpp"
	"ui/imgui_manager.cpp"
	"ui/imgui_window_system.cpp"
	"ui/ui_main.cpp"
	"ui/ui_demo_window.cpp"
	"ui/ui_material_editor.cpp"
	"ui/ui_postfx_menu.cpp"
)

list(APPEND CLDLL_SOURCES ${IMGUI_SOURCES})
list(APPEND CLDLL_SOURCES ${RENDER_SOURCES})
list(APPEND CLDLL_SOURCES ${ENTITIES_SOURCES})
list(APPEND CLDLL_SOURCES ${GAME_EVENTS_SOURCES})
list(APPEND CLDLL_SOURCES ${WEAPONS_SHARED_SOURCES})
list(APPEND CLDLL_SOURCES ${NAV_SHARED_SOURCES})
list(APPEND CLDLL_SOURCES ${BOT_SHARED_SOURCES})
list(APPEND CLDLL_SOURCES ${NPC_SHARED_SOURCES})
add_library(${PROJECT_NAME} SHARED ${CLDLL_SOURCES})
add_dependencies(${PROJECT_NAME} build_info)

target_include_directories(${PROJECT_NAME} PRIVATE
	"."
	"render/"
	"ui/"
	"entities/"
	"../common"
	"../engine"
	"../game_shared"
	"../public"
)

if(HAVE_TGMATH_H)
	target_compile_definitions(${PROJECT_NAME} PRIVATE HAVE_TGMATH_H=1)
endif()

target_compile_definitions(${PROJECT_NAME} PRIVATE 
	CLIENT_WEAPONS=1 
	CLIENT_DLL=1
)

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

if(ENABLE_TRACY_PROFILER)
	target_link_libraries(${PROJECT_NAME} PRIVATE tracy-client)
endif()

# link dependency libraries
find_package(RapidJSON CONFIG REQUIRED)
target_link_libraries(${PROJECT_NAME} PRIVATE rapidjson)
find_package(imgui CONFIG REQUIRED)
target_link_libraries(${PROJECT_NAME} PRIVATE imgui::imgui)

find_package(fmt CONFIG REQUIRED)
target_link_libraries(${PROJECT_NAME} PRIVATE fmt::fmt)

if(WIN32)
	target_link_libraries(${PROJECT_NAME} PRIVATE user32.lib)
endif()

set_target_properties(${PROJECT_NAME} PROPERTIES
	CXX_STANDARD 17
	CXX_STANDARD_REQUIRED YES
	CXX_EXTENSIONS NO
	POSITION_INDEPENDENT_CODE 1
)

# disable library prefix for Windows/iOS/Linux
if(APPLE OR WIN32 OR ${CMAKE_SYSTEM_NAME} STREQUAL "Linux")
	set_target_properties(${PROJECT_NAME} PROPERTIES
		OUTPUT_NAME "client"
		PREFIX "")
endif()

# copy .pdb files to install directory too
if(MSVC)
	install(FILES $<TARGET_PDB_FILE:${PROJECT_NAME}> DESTINATION "${GAMEDIR}/${CLIENT_INSTALL_DIR}/" OPTIONAL)
endif()

install(TARGETS ${PROJECT_NAME}
	DESTINATION "${GAMEDIR}/${CLIENT_INSTALL_DIR}/"
	PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE
	    GROUP_READ GROUP_EXECUTE
		WORLD_READ WORLD_EXECUTE 
)
