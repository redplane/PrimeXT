/*
scope_math.h - Tactical Force P11o: pure helpers of the scope overlay and its movement blur (no engine calls, no weapon ids)

Human change 2026-11-29: only the scope overlay (circle and reticle sprite) blurs while moving, never the 3D world seen through it
and never the rest of the HUD. The blur is done on the 2D pictures themselves: pre-blurred copies, cross-faded by the blur amount.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once

namespace scope_math
{
constexpr int kBlurLevels = 6;			// pre-blurred copies: level 0 = sharp ... level kBlurLevels - 1 = full blur
constexpr float kReferenceTapPx = 1.5f;		// the table value blurTapPx (pixels per tap at 1080 lines) that gives kReferenceSigmaPx
constexpr float kReferenceSigmaPx = 5.0f;	// the blur at full amount: a gaussian of about 5 px at 1080 lines (OQ-W7)

// amount in [0,1]: 0 = sharp, 1 = full blur. Not zoomed -> 0 at once. Otherwise it moves towards the target (1 when not
// steady, 0 when steady) at 1 / fadeTime per second; dt <= 0 or non-finite leaves it unchanged; fadeTime <= 0 jumps.
float StepBlurAmount( float amount, bool zoomed, bool steady, float dt, float fadeTime );

// amount (clamped to [0,1], NaN = 0) -> the pre-blurred level 0 .. kBlurLevels - 1 (rounded)
int BlurLevel( float amount );

// P12v (human 2026-11-30): the reticle sprite is never blurred. The pre-blurred level the reticle is drawn from, whatever the mask level
// (the blur applies to the rest of the overlay only): always level 0, the sharp copy.
constexpr int ReticleLevel( int /*maskLevel*/ ) { return 0; }

// The blur size of the overlay as a fraction of the screen height: tapPx (pixels per tap at 1080 lines, table or dev value)
// scales kReferenceSigmaPx / 1080. Non-positive or non-finite tap -> 0 (no blur).
float SigmaFraction( float tapPx1080 );

// The CS scope layout: a centred square of side = screen height, a circle of radius height / 2 inside it, black bars left
// and right of the square. (No cross lines, human change 2026-11-29: the reticle sprite is the cross.)
struct Layout { float left, right, cx, cy, radius; };
Layout ComputeLayout( int w, int h );

// Unit space: the circle has radius 1. 255 = fully black (outside), 0 = clear (inside), a soft edge of +-featherUnits
// around the radius (about half on the radius).
float MaskAlpha( float x, float y, float featherUnits );

// Opacity floor (human change 2026-11-29): a drawn pixel of the overlay never gets less opaque than this while it blurs, so the
// scope never becomes see-through or vanishes while running. 64 / 255 = 0.251.
constexpr float kMinOpacity = 0.25f;
constexpr int kMinOpacityByte = 64;
// The alpha of a blur level: the sharp alpha cross-faded towards the blurred alpha by t (clamped to 0..1), but never below
// min( sharp, kMinOpacityByte ), so a pixel that is drawn when sharp keeps at least kMinOpacity (a pixel that is clear stays clear).
unsigned char BlendBlurredAlpha( unsigned char sharp, unsigned char blurred, float t );
// The blurred circle mask: the soft edge widens only INSIDE the circle (max with the sharp mask), so the black surround beyond
// the scope stays fully opaque at every blur level and the world outside the scope is never visible.
float BlurredMaskAlpha( float x, float y, float sharpFeather, float blurFeather );

// The soft edge of the blurred circle: a gaussian of sigmaFraction * screen height pixels on a circle of height / 2 pixels has an edge
// of about 1.8 sigma on each side, in unit space (radius 1): featherUnits = 1.8 * sigmaFraction * 2. 0 for sigma 0.
float BlurFeather( float sigmaFraction );

// A gaussian blur of an 8 bit mask (separable, clamped edges). sigmaPx <= 0 or non-finite copies. src and dst must not overlap;
// tmp is a w * h scratch buffer. Returns false for a non-positive size.
bool BlurAlpha( const unsigned char *src, unsigned char *dst, unsigned char *tmp, int w, int h, float sigmaPx );

// The reticle sprite (scope_awp.spr, 556x556, human change 2026-11-29) is drawn as a square the size of the scope square
// (the screen height), centred. 0 for a non-positive height.
float CrosshairSize( int screenH );

// Decodes the first frame of a Half-Life sprite (.spr, version 2) into an 8 bit alpha mask. texFormat 2 (SPR_INDEXALPHA) uses
// the palette index as the alpha, texFormat 3 (SPR_ALPHTEST, like scope_awp) is opaque except index 255 (transparent),
// every other format is opaque. Returns false (and touches nothing) for a bad header, a truncated file, a frame that is
// not a single frame or one larger than capacity pixels. w and h are the frame size.
// P12q: which reticle cache slot a weapon uses. ids[i] = the weapon id baked in slot i (0 = empty), lastUse[i] = the frame counter of its
// last draw. Returns the slot holding weaponId, else the first empty slot, else the slot with the smallest lastUse (evicted). n <= 0 or null -> -1.
int PickReticleSlot( const int *ids, const unsigned *lastUse, int n, int weaponId );

bool DecodeSpriteAlpha( const unsigned char *data, int size, unsigned char *alpha, int capacity, int &w, int &h );
}
