/*
tf_viewmodel_opacity.h - Tactical Force P15cg.3: the view model takes the player's opacity
Pure rules, compiled into the client DLL (the self-test, the apply) and the server DLL. No engine calls.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_viewmodel_opacity
{
constexpr int kOpaque = 255;
// D3.1: ghostAmt -1 = not a living ghost, else 0..255 (0 = not drawn); renderMode / renderAmt: the player's pev. Returns 0..255 (255 opaque).
int SelfAmt( int ghostAmt, int renderMode, float renderAmt );
// D3.3: the clientdata code: 0 = opaque, 1 + amt for a translucent amount (1 = not drawn)
int EncodeCode( int amt );
int DecodeCode( int code );
struct ViewDraw { bool draw; int renderMode; int renderAmt; };
ViewDraw ForAmt( int amt );	// 255 -> normal / 255; 0 -> not drawn; else trans texture / amt
int FromKillcamSample( int sampleRenderAmt );	// D3.6: 0 -> 255 (opaque), 255 -> 0 (not drawn), else the amount
}
