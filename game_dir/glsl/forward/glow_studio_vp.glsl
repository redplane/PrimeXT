/*
glow_studio_vp.glsl - Tactical Force P15s: the glow shell of a studio model (renderfx kRenderFxGlowShell)
The mesh is drawn a second time with every vertex pushed along its normal by the shell thickness (u_RenderColor.a, world units), additive.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "const.h"
#include "skinning.h"
#include "tnbasis.h"

attribute vec3		attr_Position;

uniform vec4		u_RenderColor;	// rgb: the shell colour, a: the shell thickness in world units
uniform vec3		u_ViewOrigin;

varying vec3		var_Normal;
varying vec3		var_ViewDir;

void main( void )
{
	vec4 position = vec4( attr_Position, 1.0 );

	mat4 boneMatrix = ComputeSkinningMatrix();
	vec4 worldpos = boneMatrix * position;
	vec3 n = normalize(( boneMatrix * vec4( normalize( attr_Normal ), 0.0 )).xyz );

	worldpos.xyz += n * u_RenderColor.a;

	gl_Position = gl_ModelViewProjectionMatrix * worldpos;
	gl_ClipVertex = gl_ModelViewMatrix * worldpos;

	var_Normal = n;
	var_ViewDir = u_ViewOrigin - worldpos.xyz;
}
