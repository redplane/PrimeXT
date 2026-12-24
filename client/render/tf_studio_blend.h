/*
tf_studio_blend.h - Tactical Force P14j: draw class of a studio mesh from its texture flags (pure, no GL)

GoldSrc draws an additive texture additively and an embedded masked texture alpha-tested. PrimeXT only
did so for textures with an alpha channel (external HQ textures); an embedded 8-bit texture has none.
*/
#pragma once

namespace tf_studio_blend
{
	// copies of engine/studio.h (checked by the self-test and by static_assert in gl_studio_draw.cpp)
	constexpr int kFlagAlphaToCoverage = 0x0010;
	constexpr int kFlagAdditive = 0x0020;
	constexpr int kFlagMasked = 0x0040;

	enum class DrawClass : unsigned char { Opaque, AlphaTest, AlphaBlend, Additive };

	inline DrawClass Classify( int materialFlags, bool textureHasAlpha, bool alphaToCoverage )
	{
		const bool additive = ( materialFlags & kFlagAdditive ) != 0;
		const bool masked = ( materialFlags & kFlagMasked ) != 0;

		if( additive )
		{
			if( !textureHasAlpha ) return DrawClass::Additive;
			return alphaToCoverage ? DrawClass::Opaque : DrawClass::AlphaBlend;
		}
		if( masked )
		{
			if( !textureHasAlpha ) return DrawClass::AlphaTest;
			return alphaToCoverage ? DrawClass::Opaque : DrawClass::AlphaBlend;
		}
		return DrawClass::Opaque;
	}

	inline bool CastsShadow( DrawClass c ) { return c != DrawClass::Additive; }
	inline bool InTransList( DrawClass c ) { return c == DrawClass::AlphaBlend || c == DrawClass::Additive; }

	// P15ck.1: whether a studio mesh drawn in the translucent pass writes depth. A faded model (TransTexture / TransColor below 255, the ghost)
	// never hides what is behind it (rain, snow, particles); an opaque model, the screen-copy refraction path and everything else keep today's behaviour.
	// rendermode values: kRenderTransColor 1, kRenderTransTexture 2 (copies of const.h, checked by the self-test).
	constexpr int kRenderTransColor = 1;
	constexpr int kRenderTransTexture = 2;

	inline bool WritesDepthInTransPass( int rendermode, int renderamt, DrawClass c )
	{
		if( c == DrawClass::Additive ) return false;
		if( rendermode == kRenderTransTexture || rendermode == kRenderTransColor )
			return renderamt >= 255;
		return true;
	}
}
