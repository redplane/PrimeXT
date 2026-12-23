/*
tf_viewmodel_opacity.cpp - Tactical Force P15cg.3: the view model takes the player's opacity
*/
#include "tf_viewmodel_opacity.h"

namespace tf_viewmodel_opacity
{
namespace
{
constexpr int kRmNormal = 0, kRmTransTexture = 2;	// common/const.h values (this file stays engine-free)
int Clamp255( int v ) { return v < 0 ? 0 : ( v > 255 ? 255 : v ); }
}

int SelfAmt( int ghostAmt, int renderMode, float renderAmt )
{
	if( ghostAmt >= 0 )
		return Clamp255( ghostAmt );
	if( renderMode == kRmNormal )
		return kOpaque;
	if( !( renderAmt == renderAmt ))
		return kOpaque;
	if( renderAmt <= 0.0f )
		return 0;
	if( renderAmt >= 255.0f )
		return kOpaque;
	return (int)( renderAmt + 0.5f );
}

int EncodeCode( int amt )
{
	if( amt >= kOpaque )
		return 0;
	if( amt < 0 )
		return 1;
	return 1 + amt;
}

int DecodeCode( int code )
{
	if( code >= 1 && code <= 256 )
		return Clamp255( code - 1 );
	return kOpaque;
}

ViewDraw ForAmt( int amt )
{
	ViewDraw d;
	if( amt >= kOpaque )
	{
		d.draw = true; d.renderMode = kRmNormal; d.renderAmt = kOpaque;
	}
	else if( amt <= 0 )
	{
		d.draw = false; d.renderMode = kRmTransTexture; d.renderAmt = 0;
	}
	else
	{
		d.draw = true; d.renderMode = kRmTransTexture; d.renderAmt = amt;
	}
	return d;
}

int FromKillcamSample( int sampleRenderAmt )
{
	if( sampleRenderAmt <= 0 )
		return kOpaque;
	if( sampleRenderAmt >= 255 )
		return 0;
	return sampleRenderAmt;
}
}
