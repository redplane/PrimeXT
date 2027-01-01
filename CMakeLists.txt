cmake_minimum_required(VERSION 3.19)

set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${CMAKE_CURRENT_SOURCE_DIR}/cmake/")

cmake_policy(SET CMP0091 NEW)

include(VcpkgIntegration)
include(VcpkgAndroid)

option(BUILD_CLIENT "Build client library" ON)
option(BUILD_SERVER "Build server library" ON)
option(BUILD_MENU "Build the Tactical Force menu library (mainui fork + our screens in menu/), installed as menu_<arch>.dll in the game's bin folder" ON)
option(BUILD_UTILS "Build developer utilities (map/models compilers, etc.)" ON)
option(BUILD_GAME_LAUNCHER "Build game launcher executable" ON)
option(ENABLE_PHYSX "Enable PhysX support" ON)
option(ENABLE_ASAN "Enable AddressSanitizer globally" OFF)
option(ENABLE_STATIC_CRT_LINKING "Enable static runtime linking for project targets" ON)
option(ENABLE_TRACY_PROFILER "Enable Tracy profiler integration" OFF)
set(GAMEDIR "primext" CACHE STRING "Game directory name")
set(SERVER_INSTALL_DIR "bin" CACHE STRING "Server library path relative to game directory")
set(CLIENT_INSTALL_DIR "bin" CACHE STRING "Client library path relative to game directory")
set(UTILS_INSTALL_DIR "devkit" CACHE STRING "Utilities path relative to game directory")
set(SERVER_LIBRARY_NAME "server" CACHE STRING "Library name for Linux/MacOS/Windows")
option(TF_TEST_BUILD "Tactical Force test game: self-tests, tf_test_*, tf_dev_*, debug tools (P14e)" OFF)
set(CMAKE_CXX_STANDARD 17)

# P14e: the real game has no test or debug command; the test game defines the macro the code already uses.
if(TF_TEST_BUILD)
	add_compile_definitions(TF_DEV_TESTS=1 TF_TEST_BUILD=1)
endif()

if(BUILD_CLIENT)
	list(APPEND VCPKG_MANIFEST_FEATURES "client")
endif()

if(BUILD_SERVER)
	list(APPEND VCPKG_MANIFEST_FEATURES "server")
	if(ENABLE_PHYSX)
		list(APPEND VCPKG_MANIFEST_FEATURES "physx")
	endif()
endif()

if(BUILD_UTILS)
	list(APPEND VCPKG_MANIFEST_FEATURES "utils")
endif()

if(BUILD_MENU)
	list(APPEND VCPKG_MANIFEST_FEATURES "menu")
endif()

project(PrimeXT)

# Xash3D FWGS Library Naming Scheme compliance
# Documentation: https://github.com/FWGS/xash3d-fwgs/blob/master/Documentation/library-naming.md
include(LibraryNaming)

if(CMAKE_SIZEOF_VOID_P EQUAL 8)
	message(STATUS "Building for 64-bit")
else()
	message(STATUS "Building for 32-bit")
endif()

# get current git commit short hash at build time
find_package(Git QUIET)

set(GENERATED_BUILD_INFO "${CMAKE_BINARY_DIR}/build_info_gen.h")

add_custom_target(build_info ALL
	COMMAND ${CMAKE_COMMAND}
		-DSOURCE_DIR=${CMAKE_SOURCE_DIR}
		-DGIT_EXECUTABLE=${GIT_EXECUTABLE}
		-DOUTPUT_FILE=${GENERATED_BUILD_INFO}
		-P ${CMAKE_SOURCE_DIR}/cmake/GenerateBuildInfo.cmake
	WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
	COMMENT "Updating build info"
	VERBATIM
)

include_directories(${CMAKE_BINARY_DIR})

# multithreaded build flag for MSVC
add_compile_options($<$<CXX_COMPILER_ID:MSVC>:/MP>) 

# these should be BEFORE any add_library/add_executable calls
if(NOT MSVC)
	#add_compile_options(-Wempty-body) # GCC/Clang flag
	add_compile_options(-Wreturn-type) # GCC/Clang flag
	add_compile_options(-Wno-invalid-offsetof)
	add_compile_options(-Wno-conversion-null)
else()
	add_definitions(-D_CRT_SILENCE_NONCONFORMING_TGMATH_H)
endif()

# enable AddressSanitizer globally for all subprojects
if(ENABLE_ASAN)
	if(MSVC)
		add_compile_options(/fsanitize=address)
	else()
		add_compile_options(-fsanitize=address)
		add_link_options(-fsanitize=address)
	endif()
endif()

if(ENABLE_TRACY_PROFILER)
	add_subdirectory("${CMAKE_SOURCE_DIR}/tracy_client")
endif()

if(BUILD_CLIENT)
	add_subdirectory(client)
endif()

if(BUILD_SERVER)
	add_subdirectory(server)
endif()

if(BUILD_UTILS)
	add_subdirectory(utils)
endif()

if(BUILD_GAME_LAUNCHER)
	add_subdirectory(game_launcher)
endif()

# P15aq.2: the mod's own menu library. The engine loads <gamedir>/bin/menu_<arch>.dll before its own menu.dll.
# external/mainui_cpp is the fork redplane/mainui_cpp (tf-menu branch, pinned to the engine's mainui commit); our screens are menu/.
if(BUILD_MENU)
	# mainui's CMakeLists calls this to name the library the way the engine looks for it (menu_amd64.dll)
	function(set_target_postfix target)
		set_target_properties(${target} PROPERTIES
			DEBUG_POSTFIX "${XASH_BUILD_POSTFIX}" RELEASE_POSTFIX "${XASH_BUILD_POSTFIX}"
			RELWITHDEBINFO_POSTFIX "${XASH_BUILD_POSTFIX}" MINSIZEREL_POSTFIX "${XASH_BUILD_POSTFIX}")
	endfunction()
	add_subdirectory(external/mainui_cpp)
	# P15bg.1: the Multiplayer and Customize screens are ours (menu/tf_multiplayer_menu.cpp, menu/tf_customize_menu.cpp): mainui's own
	# files are taken out of the library (same menu names and show functions), so the mainui fork needs no edit
	get_target_property(TF_MENU_SOURCES menu SOURCES)
	list(FILTER TF_MENU_SOURCES EXCLUDE REGEX "/menus/(Multiplayer|PlayerSetup)[.]cpp$")
	set_target_properties(menu PROPERTIES SOURCES "${TF_MENU_SOURCES}")
	include(CompilerRuntime)
	if(ENABLE_STATIC_CRT_LINKING)
		set_compiler_runtime(menu STATIC)
	endif()
	find_package(RapidJSON CONFIG REQUIRED)
	target_sources(menu PRIVATE
		"${CMAKE_SOURCE_DIR}/menu/tf_loadout_menu.cpp"
		"${CMAKE_SOURCE_DIR}/menu/tf_variants_menu.cpp"	# P15db.3: the Variants and Create pages
		"${CMAKE_SOURCE_DIR}/menu/tf_loadout_gate.cpp"
		"${CMAKE_SOURCE_DIR}/menu/tf_vote_menu.cpp"
		"${CMAKE_SOURCE_DIR}/menu/tf_menu_hooks.cpp"
		"${CMAKE_SOURCE_DIR}/menu/tf_menu_entry.cpp"
		"${CMAKE_SOURCE_DIR}/menu/tf_create_server_menu.cpp"
		"${CMAKE_SOURCE_DIR}/menu/tf_handshake_client.cpp"
		"${CMAKE_SOURCE_DIR}/menu/tf_join_server_menu.cpp"
		"${CMAKE_SOURCE_DIR}/menu/tf_multiplayer_menu.cpp"
		"${CMAKE_SOURCE_DIR}/menu/tf_customize_menu.cpp"
		"${CMAKE_SOURCE_DIR}/menu/tf_menu_dropdown.cpp"
		"${CMAKE_SOURCE_DIR}/game_shared/tf_dropdown_rule.cpp"
		"${CMAKE_SOURCE_DIR}/game_shared/tf_crosshair_options.cpp"
		"${CMAKE_SOURCE_DIR}/game_shared/tf_server_list.cpp"
		"${CMAKE_SOURCE_DIR}/game_shared/tf_handshake.cpp"
		"${CMAKE_SOURCE_DIR}/game_shared/tf_team_choice.cpp"
		"${CMAKE_SOURCE_DIR}/game_shared/tf_create_server.cpp"
		"${CMAKE_SOURCE_DIR}/game_shared/tf_zombie_type.cpp"	# P15cr.4: the Zombie type (P15cr.5 uses it in the menu)
		"${CMAKE_SOURCE_DIR}/game_shared/tf_deathmatch_type.cpp"	# P15cz.1: the Deathmatch type (task 79 uses it in the menu)
		"${CMAKE_SOURCE_DIR}/game_shared/tf_gungame_order.cpp"	# P15dc.1: the Gun game weapon order (task 100 uses it in the menu)
		"${CMAKE_SOURCE_DIR}/game_shared/tf_map_capacity.cpp"
		"${CMAKE_SOURCE_DIR}/game_shared/tf_spawn_file.cpp"
		"${CMAKE_SOURCE_DIR}/game_shared/tf_map_vote.cpp"
		"${CMAKE_SOURCE_DIR}/menu/tf_chat_menu.cpp"	# P15co.1
		"${CMAKE_SOURCE_DIR}/game_shared/tf_chat.cpp"
		"${CMAKE_SOURCE_DIR}/game_shared/tf_chat_bridge.cpp"
		"${CMAKE_SOURCE_DIR}/game_shared/tf_chat_history.cpp"	# P15co.2
		"${CMAKE_SOURCE_DIR}/game_shared/tf_chat_mute.cpp"	# P15co.3
		"${CMAKE_SOURCE_DIR}/game_shared/tf_teams.cpp"
		"${CMAKE_SOURCE_DIR}/game_shared/tf_tdm_rules.cpp"
		"${CMAKE_SOURCE_DIR}/game_shared/tf_round_rules.cpp"
		"${CMAKE_SOURCE_DIR}/game_shared/tf_team_vote.cpp"	# P15cn.1: the Team stage labels (tf_map_vote.cpp splits the Show team suffix with them)
		"${CMAKE_SOURCE_DIR}/game_shared/tf_weather_choice.cpp"	# P15ck.2: the host weather choices (P15ck.8 and .9 use them in the menu)
		"${CMAKE_SOURCE_DIR}/game_shared/tf_game_mode.cpp"
		"${CMAKE_SOURCE_DIR}/game_shared/tf_vip_rules.cpp"
		"${CMAKE_SOURCE_DIR}/game_shared/tf_hostage_rules.cpp"
		"${CMAKE_SOURCE_DIR}/game_shared/tf_hostage_control.cpp"
		"${CMAKE_SOURCE_DIR}/game_shared/tf_hostage_lost.cpp"
		"${CMAKE_SOURCE_DIR}/game_shared/weapons/tf_map_loadout.cpp"
		"${CMAKE_SOURCE_DIR}/game_shared/weapons/tf_magazines.cpp"	# P15cr.2: the magazine table
		"${CMAKE_SOURCE_DIR}/game_shared/weapons/tf_weapon_attach.cpp"	# P15db.1: the attachment table (the loadout check reads it)
		"${CMAKE_SOURCE_DIR}/game_shared/tf_variant_names.cpp"	# P15db.1
		"${CMAKE_SOURCE_DIR}/game_shared/weapons/tf_ammo_packs.cpp"	# P15cu.7: the ammo pack table (task 55 shows the packs in the menu)
		"${CMAKE_SOURCE_DIR}/game_shared/tf_version.cpp"
		"${CMAKE_SOURCE_DIR}/game_shared/tf_loadout_choice.cpp"
		"${CMAKE_SOURCE_DIR}/game_shared/tf_loadout_lock.cpp"	# P15da.1
		"${CMAKE_SOURCE_DIR}/game_shared/tf_loadout_ui.cpp"	# P15da.2
		"${CMAKE_SOURCE_DIR}/game_shared/tf_loadout_profile.cpp")
	target_include_directories(menu PRIVATE "${CMAKE_SOURCE_DIR}/menu" "${CMAKE_SOURCE_DIR}/game_shared")
	target_link_libraries(menu PRIVATE rapidjson)
	set_target_properties(menu PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
endif()

# set build output directory
set(DIR_COMMON_OUTPUT 
	${CMAKE_BINARY_DIR}/${CMAKE_BUILD_TYPE}/${GAMEDIR}/bin/
)
message(STATUS "Compiled binaries output directory: ${DIR_COMMON_OUTPUT}")

if(BUILD_CLIENT)
	set_target_properties(client PROPERTIES DEBUG_POSTFIX "${XASH_BUILD_POSTFIX}")
	set_target_properties(client PROPERTIES RELEASE_POSTFIX "${XASH_BUILD_POSTFIX}")
	set_target_properties(client PROPERTIES RELWITHDEBINFO_POSTFIX "${XASH_BUILD_POSTFIX}")
	set_target_properties(client PROPERTIES MINSIZEREL_POSTFIX "${XASH_BUILD_POSTFIX}")

	set_target_properties(client PROPERTIES 
		ARCHIVE_OUTPUT_DIRECTORY ${DIR_COMMON_OUTPUT}
		LIBRARY_OUTPUT_DIRECTORY ${DIR_COMMON_OUTPUT}
		RUNTIME_OUTPUT_DIRECTORY ${DIR_COMMON_OUTPUT}
	)
endif()

if(BUILD_SERVER)
	set_target_properties(server PROPERTIES DEBUG_POSTFIX "${XASH_BUILD_POSTFIX}")
	set_target_properties(server PROPERTIES RELEASE_POSTFIX "${XASH_BUILD_POSTFIX}")
	set_target_properties(server PROPERTIES RELWITHDEBINFO_POSTFIX "${XASH_BUILD_POSTFIX}")
	set_target_properties(server PROPERTIES MINSIZEREL_POSTFIX "${XASH_BUILD_POSTFIX}")

	set_target_properties(server PROPERTIES 
		ARCHIVE_OUTPUT_DIRECTORY ${DIR_COMMON_OUTPUT}
		LIBRARY_OUTPUT_DIRECTORY ${DIR_COMMON_OUTPUT}
		RUNTIME_OUTPUT_DIRECTORY ${DIR_COMMON_OUTPUT}
	)
endif()
