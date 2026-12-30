/*
tf_loadout_gate.cpp - Tactical Force P15bv.5: see tf_loadout_gate.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_loadout_gate.h"
#include "tf_loadout_profile.h"
#include <stdio.h>

bool LoadoutGateOk( char *why, int size )
{
	if( why && size > 0 )
		why[0] = 0;
	std::string dir;
	if( !tf_loadout_profile::Directory( dir ))
		return true;
	tf_loadout_profile::Store store;
	const tf_loadout_profile::LoadReport rep = tf_loadout_profile::LoadFile( dir, store );
	if( rep.result != tf_loadout_profile::LoadResult::Ok || store.selectedProfile < 0 || store.selectedProfile >= (int)store.profiles.size())
		return true;	// no file, an unreadable one, or no profile: the knife only, nothing to refuse
	if( rep.convertedMags > 0 )	// P15cu.7: the old extra magazines became ammo packs: save the file in the new form at once
		tf_loadout_profile::SaveFile( dir, store, false, nullptr );
	const tf_loadout_profile::Profile &p = store.profiles[store.selectedProfile];
	const tf_loadout_profile::ProfileCheck pc = tf_loadout_profile::ProfileValidity( p );
	if( pc.loadout < 0 )
		return true;
	if( why && size > 0 )
	{
		char text[96];
		tf_loadout_choice::ValidityText( pc.validity, text, sizeof( text ));
		snprintf( why, size, "Your profile %s has an invalid loadout (Loadout %d: %s). Fix it in Loadouts.", p.name.c_str(), pc.loadout + 1, text );
	}
	return false;
}
