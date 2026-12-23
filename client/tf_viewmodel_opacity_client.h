/*
tf_viewmodel_opacity_client.h - Tactical Force P15cg.3: the client side of the view model opacity
The server sends a code in clientdata vuser2.x (0 opaque, 1 + amt translucent); Apply sets the view model's render state every frame.
*/
#pragma once

struct cl_entity_s;

namespace tf_viewmodel_opacity_client
{
void NoteServer( int code );		// HUD_TxferLocalOverrides: client->vuser2.x
void Apply( struct cl_entity_s *view );	// end of V_CalcRefdef: the render state of this frame
bool DrawnThisFrame( void );		// DrawViewModel: false = skip the draw list (events still run)
int CurrentAmt( void );		// 0..255 (255 opaque)
}
