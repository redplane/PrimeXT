/*
tf_corpse_rules.cpp - Tactical Force P15bm.1: see tf_corpse_rules.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_corpse_rules.h"
#include <cmath>

namespace tf_corpse_rules
{
CorpseAction Decide( float now, float diedAt, float stay, float &hideAt )
{
	hideAt = -1.0f;
	if( !std::isfinite( now ) || !std::isfinite( diedAt ) || !std::isfinite( stay ) || stay < 0.0f )
		return CorpseAction::Keep;
	hideAt = diedAt + stay;
	return hideAt <= now ? CorpseAction::HideNow : CorpseAction::HideAt;
}

const char *ActionName( CorpseAction a )
{
	switch( a )
	{
	case CorpseAction::Keep: return "keep";
	case CorpseAction::HideAt: return "hide-at";
	case CorpseAction::HideNow: return "hide-now";
	}
	return "unknown";
}
}
