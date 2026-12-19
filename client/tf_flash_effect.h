/*
tf_flash_effect.h - Tactical Force P15ag: the client side of the flashbang: the TFFlash message, the state of the screen effect and the ringing
The server decides the strength (afterimage and tinnitus, 0..1) and the effect time; this file keeps what is running and answers "what is drawn now". The curves are tf_flashbang.
The drawing itself is client/render/gl_flash.cpp (called after the scene, before the HUD).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

int TF_MsgFlash( const char *pszName, int iSize, void *pbuf );	// the TFFlash user message
void TF_FlashEffect_Frame( double time );			// once per redraw: the ring volume steps
void TF_FlashFrame_Release( void );				// P15ca.19: frees the captured-frame texture if the flash still owns it (render/gl_flash.cpp)
void TF_FlashEffect_Reset( void );				// ResetHUD / InitHUD / VidInit / death: nothing runs any more

void TF_FlashEffect_Render( void );			// client/render/gl_flash.cpp: called after the scene, before the HUD

struct TFFlashDraw { float white; float frame; bool needCapture; bool captured; };
// What the renderer draws now: the white overlay and the frozen-frame alpha (0 = nothing). needCapture: copy the final frame into the texture before drawing (once per flash).
TFFlashDraw TF_FlashEffect_Query( double time );
void TF_FlashEffect_Captured( void );				// the renderer copied the frame
