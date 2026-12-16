/*
tf_viewmodel_style.h - view-model profile read from the v_ model itself (Tactical Force P15bu.1)

A v_ model converted from another game (Counter-Strike: Source today) and kept at that game's position carries its view settings in a
$keyvalues block named "viewmodel" in its QC (compiled by pxstudiomdl into the studiohdr2 key-values):
	$keyvalues { "viewmodel" { "game" "cstrike_source" "fov" "74" "znear" "1" } }
fov = the source game's view-model field of view in 4:3 horizontal degrees (CS:S 74), znear = the near plane in units (default 1).
A model with the block is drawn with that field of view (shifted by the zoom and cl_viewmodel_fov, widened for the window), that near plane and no GoldSrc
1-unit drop. A model without the block, or with a bad block (one warning), is drawn the GoldSrc way, exactly as before.

Everything here is pure (no engine calls): the block parser, the header read, the projection arithmetic and the origin offset. The renderer
(gl_studio_draw.cpp) and r_view.cpp call it.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "studio.h"

namespace tf_viewmodel_style
{
constexpr float kDefaultZNear = 1.0f;	// a block without znear: the Source zNearViewmodel
constexpr float kMinFov = 20.0f, kMaxFov = 170.0f;
constexpr float kMinZNear = 0.25f, kMaxZNear = 8.0f;
constexpr const char *kBlockName = "viewmodel";

// GoldSrc view-model settings (the code before P15bu.1)
constexpr float kGoldSrcMinCvarFov = 50.0f, kGoldSrcMaxCvarFov = 120.0f;	// cl_viewmodel_fov bounds
constexpr float kGoldSrcDefaultZNear = 4.0f;	// cl_viewmodel_znear <= 0

struct Profile
{
	bool fromModel = false;	// false = GoldSrc
	float fov = 0.0f;		// 4:3 horizontal degrees
	float zNear = 0.0f;		// units
};

enum class ParseResult { NoBlock, Ok, BadFov, BadZNear, Malformed };

// text = the model's key-value text (studiohdr2 keyvalueindex / keyvaluesize; may be null / 0). `out` is set only on Ok.
ParseResult ParseKeyValues( const char *text, int size, Profile &out );
const char *ParseResultName( ParseResult r );

// The header read: studiohdr2 -> key-value text -> ParseKeyValues. Every index is checked against hdr->length; any bad index = NoBlock.
ParseResult ParseFromHeader( const studiohdr_t *hdr, Profile &out );

struct Projection { float fovX; float fovY; float zNear; bool custom; };
// cvarFov = cl_viewmodel_fov (90 default), cvarZNear = cl_viewmodel_znear (4 default), viewFovX / viewFovY = the world view, width x height = the window.
// GoldSrc profile: the legacy arithmetic, unchanged. Model profile: see the design (D4).
Projection Compute( const Profile &p, float cvarFov, float cvarZNear, float viewFovX, float viewFovY, int width, int height );

// The view model's vertical offset from the view origin (added to view->origin.z in r_view.cpp). GoldSrc: -1 plus the viewsize fudge; a model profile: 0.
float OriginUp( const Profile &p, float viewsize );
}
