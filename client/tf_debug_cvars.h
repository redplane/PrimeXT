/*
tf_debug_cvars.h - debug display cvars forced off in the real game (Tactical Force P15bz.2)

The real game never shows debug output or a debug overlay: the client forces every cvar of this list to 0 at start and again
every kRecheckSeconds, so a value saved in config.cfg (s_show "1" was) or typed in the console cannot turn one on. The test build
leaves them all alone. The list is pure data and logic (no engine calls), compiled in both builds, tested by tf_hud_selftest
(TestDebugCvars). Not in the list on purpose (player-facing): cl_showfps, net_graph (and its net_graph* settings), crosshair, hud_draw,
dev_overview (the map overview), r_drawentities, r_drawparticles, r_drawtracers, r_drawbeams, r_drawviewmodel, r_dynamic, the gl_ quality
settings; http_show_headers, cl_log_outofband and sv_log_outofband (privileged cvars the client cannot set; console text only).
*/
#pragma once
#include <string.h>

namespace tf_debug_cvars
{
constexpr double kRecheckSeconds = 0.5;

// Each is "0" off. Engine cvars first, then the PrimeXT renderer, then ours.
constexpr const char *kForcedOff[] =
{
	// engine sound, network, prediction, entity and renderer overlays
	"s_show",			// the "room_type ... painted" and "chan N, pos ..." sound overlay (FCVAR_ARCHIVE)
	"r_speeds",			// renderer speeds text (FCVAR_ARCHIVE)
	"r_showtree",		// BSP tree graph (FCVAR_ARCHIVE)
	"r_showtextures",	// atlas of every uploaded texture
	"r_lightmap",		// lightmap view
	"r_fullbright",		// fullbright view
	"r_novis",			// ignore vis
	"r_nocull",			// ignore frustum culling
	"r_lockpvs",		// lock the PVS at the current point
	"r_lockfrustum",	// lock the frustum at the current point
	"gl_wireframe",		// wireframe overlay
	"gl_nosort",		// no sorting of translucent surfaces
	"gl_test",			// the engine's quick-test cvar
	"cl_showerror",		// prediction error text (FCVAR_ARCHIVE)
	"cl_showevents",	// event playback text (FCVAR_ARCHIVE)
	"cl_showpos",		// position and velocity text (FCVAR_ARCHIVE)
	"cl_showents",		// entity information (FCVAR_ARCHIVE)
	"net_speeds",		// network packet text (FCVAR_ARCHIVE)
	"cl_trace_consistency",
	"cl_trace_stufftext",
	"cl_trace_messages",
	"cl_trace_events",
	"developer",		// the engine's developer level: debug text and the console messages
	// PrimeXT renderer debug views
	"r_pssm_show_split",
	"r_scissor_glass_debug",
	"r_scissor_light_debug",
	"r_showlightmaps",
	"r_dof_debug",
	"gl_decals_debug",
	"r_show_lightprobes",
	"r_show_cubemaps",
	"r_show_viewleaf",
	"r_show_luminance",
	"gl_show_basis",
	"cl_debug_rain",
	// Tactical Force debug displays
	"tf_minimap_debug",
	"tf_spread_debug",
	"tf_view_tilt_debug",
};
constexpr int kCount = (int)( sizeof( kForcedOff ) / sizeof( kForcedOff[0] ));

// True when the cvar named `name` is one of the forced-off list.
inline bool IsForcedOff( const char *name )
{
	if( !name ) return false;
	for( int i = 0; i < kCount; i++ )
		if( !strcmp( kForcedOff[i], name )) return true;
	return false;
}

// The test build never forces anything.
inline bool Applies( bool testBuild ) { return !testBuild; }

// A cvar is set back to 0 only when it reads nonzero (no console traffic while it is already off).
inline bool NeedsReset( float value ) { return value != 0.0f; }

// True when `now` is at least kRecheckSeconds after `last` (or the clock went back); updates `last` when it is due.
inline bool Due( double now, double &last )
{
	if( last >= 0.0 && now >= last && now - last < kRecheckSeconds ) return false;
	last = now;
	return true;
}
}
