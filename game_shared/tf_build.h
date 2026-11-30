/*
tf_build.h - Tactical Force P14e: test build vs real game
One build switch: CMake option TF_TEST_BUILD (OFF by default) defines the macro TF_DEV_TESTS. The test build has every self-test,
tf_test_* / tf_dev_* command, the dev weapon, the debug cvars and the debug drawing; the real game has none of them.

Rules for code: a test-only command, cvar, entity class, HUD element or self-test is registered only under #ifdef TF_DEV_TESTS.
Code that reads a test-only cvar uses tf_build::DebugLevel( cvar ): 0 in a real build or for a null pointer. Real-game code never
depends on a test-only symbol. The TF... log lines exist in both builds.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#if defined( TF_DEV_TESTS )
#define TF_BUILD_KIND_NAME "test"
#else
#define TF_BUILD_KIND_NAME "game"
#endif

namespace tf_build
{
#if defined( TF_DEV_TESTS )
constexpr bool kTestBuild = true;
#else
constexpr bool kTestBuild = false;
#endif

constexpr const char *KindName( void ) { return TF_BUILD_KIND_NAME; }

// The integer level of a test-only debug cvar (cvar_t of either DLL: both have a float "value"); 0 when not a test build or cvar is null.
template<typename CVAR>
inline int DebugLevel( const CVAR *cvar )
{
	return ( kTestBuild && cvar ) ? (int)cvar->value : 0;
}
}
