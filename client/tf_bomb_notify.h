/*
tf_bomb_notify.h - Tactical Force P15g: the bomb-planted notification, pure rules (no engine calls)
Translated from the TFM_BombNotification AMX plugin (see TACTICAL_FORCE.md): a pulse starts every second from one second after the
plant (fade in 0.5 s, fade out 0.5 s), tinted by the share of the bomb timer that is left, green to red.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#ifndef TF_BOMB_NOTIFY_H
#define TF_BOMB_NOTIFY_H

#include <stddef.h>

namespace tf_bomb_notify
{
constexpr float kFirstDelay = 1.0f, kPulse = 1.0f, kFadeIn = 0.5f, kFadeOut = 0.5f;	// TASK_REACTIVE_TIME and its halves
constexpr int kCanvasW = 256, kCanvasH = 128;	// gfx/icons/bomb_notification.tga
constexpr float kReferenceHeight = 1080.0f;	// the canvas is drawn at its own size on a 1080-pixel-high screen, scaled with the height
constexpr float kScale = 1.5f;	// N6: extra scale on top of the height scale (tuned on screenshots)
constexpr int kTopY = 0;	// N6: top edge of the canvas at 1080 high, scaled with the height (the canvas has its own transparent top margin)

struct Look { bool visible; float alpha; unsigned char r, g, b; };
struct Rect { int x, y, w, h; };

// P15k: the glyph sits in a circle left of the round-timer frame. The ink bounding box of the TGA (every pixel with alpha > 0: x 80..173, y 22..105 of the 256 x 128
// canvas, top-down; a self-test checks it against the file) is scaled to kIconInkOfFrame of the frame height H, and the centre of that ink box is the centre of the circle
// (the circle's diameter is H, see hud_panels::ClockLayout).
constexpr float kInkW = 94.0f, kInkH = 84.0f, kInkCX = 127.0f, kInkCY = 64.0f;
constexpr int kInkX0 = 80, kInkY0 = 22;	// top-left of the ink box in the canvas
constexpr float kIconInkOfFrame = 0.60f;	// glyph height / frame height (P15k: 25 % smaller than P15j's 0.80)
int  PercentLeft( int pulseIndex, float timer );	// 100 - roundf( pulseIndex / timer * 100 ); 0 for timer <= 0 is never asked (Pulse checks)
bool BandColour( int percent, unsigned char &r, unsigned char &g, unsigned char &b );	// false when percent < 0
Look Pulse( float secondsSincePlant, float timer );
Look PulseAfterHide( float secondsSincePlant, float hiddenAt, float timer );	// the pulse running at hide time completes its fade-out
Rect PlaceInCircle( int circleX, int circleY, int diameter );	// the canvas rectangle whose ink box is centred on the circle centre (P15k)
Rect Place( int screenW, int screenH, float scaleMul = 1.0f, int yOffset = 0 );	// N6

// Decodes an uncompressed 24 or 32-bit TGA (image type 2, either origin) into top-down RGBA. Returns false (out untouched) on anything else.
bool TgaToRgba( const unsigned char *file, size_t size, int &w, int &h, unsigned char *rgba, size_t rgbaSize );
}

#endif // TF_BOMB_NOTIFY_H
