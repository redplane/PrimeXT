/*
tf_weather_precip.cpp - Tactical Force P15ck.5: the rain and snow amounts of the weather plan (see tf_weather_precip.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_weather_precip.h"

namespace tf_weather_precip
{
bool ParamsFor( const tf_weather_rules::Plan &plan, RainParams &out )
{
	using namespace tf_weather_rules;
	out = RainParams();
	if( !Active( plan ) || plan.precip == Precip::None )
		return false;

	const float wx = (float)plan.windX, wy = (float)plan.windY;
	if( plan.precip == Precip::Snow )
	{
		out.dripsPerSecond = kSnowDrips;
		out.distFromPlayer = kSnowRadius;
		out.windX = wx * kSnowWind;
		out.windY = wy * kSnowWind;
		out.randX = out.randY = kSnowRand;
		out.mode = 1;
		out.alphaScale = kSnowAlpha;
		out.sizeScale = kSnowSize;
		return true;
	}

	const float lean = kRainWind * ( plan.storm ? kStormWindMore : 1.0f );
	out.dripsPerSecond = plan.storm ? kStormDrips : kRainDrips;
	out.distFromPlayer = plan.storm ? kStormRadius : kRainRadius;
	out.windX = wx * lean;
	out.windY = wy * lean;
	out.randX = out.randY = kRainRand;
	out.mode = 0;
	out.alphaScale = plan.storm ? kStormAlpha : kRainAlpha;
	return true;
}
}
