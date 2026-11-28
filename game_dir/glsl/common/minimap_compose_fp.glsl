/*
minimap_compose_fp.glsl - minimap slice compose pass (Tactical Force P9)

Inputs are the raw bake of one height band and the raw full pass (top-most surface per texel).
Depth is linear in the ortho bake: height z = zTop - depth * range (the overview depth range is reversed).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

uniform sampler2D u_BandColor;
uniform sampler2D u_BandDepth;
uniform sampler2D u_FullColor;
uniform sampler2D u_FullDepth;

uniform vec2  u_TexelSize;	// 1 / texture size
uniform vec2  u_BandRange;	// x = zTop of the band pass, y = zTop - zBottom
uniform vec2  u_FullRange;	// same for the full pass
uniform vec3  u_BandInfo;	// x = reference height, y = band top (cut plane), z = depth shown below the reference

varying vec2 var_TexCoord;

const vec3 VOID_COLOR = vec3( 0.04, 0.06, 0.09 );
const vec3 TINT = vec3( 0.80, 0.90, 1.00 );

// the bake is linear, unlit-by-exposure radiance: normalise it into a readable range
vec3 NormalizeColor( vec3 c )
{
	c = clamp( c * 6.0, 0.0, 1.0 );
	c = pow( c, vec3( 0.7 ));
	float l = dot( c, vec3( 0.299, 0.587, 0.114 ));
	c = mix( vec3( l ), c, 0.45 );	// desaturate
	return c * TINT;
}

float BandHeight( vec2 uv )
{
	return u_BandRange.x - texture2D( u_BandDepth, uv ).r * u_BandRange.y;
}

float FullHeight( vec2 uv )
{
	return u_FullRange.x - texture2D( u_FullDepth, uv ).r * u_FullRange.y;
}

void main()
{
	vec2 uv = var_TexCoord;

	// a one-texel transparent border so clamping never smears the edge
	vec2 edge = min( uv, 1.0 - uv );
	if( edge.x < u_TexelSize.x || edge.y < u_TexelSize.y )
	{
		gl_FragColor = vec4( VOID_COLOR, 0.0 );
		return;
	}

	vec4 band = texture2D( u_BandColor, uv );
	vec4 full = texture2D( u_FullColor, uv );

	if( band.a > 0.5 )
	{
		float h = BandHeight( uv );
		vec3 col = NormalizeColor( band.rgb );

		// brightness falls from 1.0 (within 48 units of the reference) to 0.45 at the bottom of the slice
		float below = u_BandInfo.x - h;
		float k = clamp(( below - 48.0 ) / max( u_BandInfo.z - 48.0, 1.0 ), 0.0, 1.0 );
		col *= mix( 1.0, 0.45, k );

		// outline: a light edge where hit / no-hit changes, or where the height jumps
		float edgeAmount = 0.0;
		vec2 offs[4];
		offs[0] = vec2( u_TexelSize.x, 0.0 );
		offs[1] = vec2( -u_TexelSize.x, 0.0 );
		offs[2] = vec2( 0.0, u_TexelSize.y );
		offs[3] = vec2( 0.0, -u_TexelSize.y );

		for( int i = 0; i < 4; i++ )
		{
			vec2 nuv = uv + offs[i];
			if( texture2D( u_BandColor, nuv ).a < 0.5 )
				edgeAmount = 1.0;
			else if( abs( BandHeight( nuv ) - h ) > 20.0 )
				edgeAmount = max( edgeAmount, step( h, BandHeight( nuv )));	// only the lower side of a step
		}

		col = mix( col, vec3( 0.88, 0.94, 1.0 ), edgeAmount * 0.75 );
		gl_FragColor = vec4( col, 1.0 );
		return;
	}

	// nothing in the band: if the full pass hit above the cut, show it faintly ("upper level")
	if( full.a > 0.5 && FullHeight( uv ) > u_BandInfo.y )
	{
		vec3 col = mix( NormalizeColor( full.rgb ), VOID_COLOR, 0.65 );
		gl_FragColor = vec4( col, 0.7 );
		return;
	}

	gl_FragColor = vec4( VOID_COLOR, 0.55 );
}
