/*
tf_damage_kind.cpp - Tactical Force P15cd.2 / P15cd.3 (see tf_damage_kind.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_damage_kind.h"

namespace tf_damage_kind
{
Kind FromBits( int bits, const Masks &m )
{
	if(( bits & m.concussion ) != 0 )
		return Kind::Concussion;
	if(( bits & m.blast ) != 0 )
		return Kind::Explosion;
	if(( bits & m.bullet ) != 0 )
		return Kind::Bullet;
	if(( bits & ( m.slash | m.club )) != 0 )
		return Kind::Melee;
	return Kind::Other;
}

const char *Name( Kind k )
{
	switch( k )
	{
	case Kind::Other: return "other";
	case Kind::Bullet: return "bullet";
	case Kind::Melee: return "melee";
	case Kind::Explosion: return "explosion";
	case Kind::Concussion: return "concussion";
	default: return "";
	}
}
}
