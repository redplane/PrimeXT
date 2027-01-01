/*
tf_loadout_ui.cpp - Tactical Force P15da.2: see tf_loadout_ui.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_loadout_ui.h"
#include "weapons/tf_ammo_packs.h"
#include <stdio.h>
#include <string.h>

namespace tf_loadout_lock
{
namespace lc = tf_loadout_choice;
namespace lp = tf_loadout_profile;

UiState ParseUiState( const char *text )
{
	UiState s;
	if( !text )
		return s;
	int ph = 0, left = 0, ev = 0, why = 0, flags = 0, seq = 0, mapSeq = 0;
	unsigned tag = 0;
	if( sscanf( text, "%d %d %d %d %d %u %d %d", &ph, &left, &ev, &why, &flags, &tag, &seq, &mapSeq ) != 8 )
		return s;
	if( ph < 0 || ph > (int)Phase::Unsupported || left < 0 || left > kChangesPerMap || ev < 0 || ev > (int)ProfileEvent::Refused
		|| why < 0 || why > (int)Refusal::Malformed || flags < 0 || flags > 15 || tag > 65535 || seq < 0 || mapSeq < 0 )
		return UiState();
	s.phase = (Phase)ph;
	s.left = left;
	s.event = (ProfileEvent)ev;
	s.reason = (Refusal)why;
	s.flags = flags;
	s.tag = tag;
	s.seq = seq;
	s.mapSeq = mapSeq;
	return s;
}

int FormatUiState( const UiState &s, char *out, int size )
{
	if( !out || size <= 0 )
		return -1;
	const int n = snprintf( out, size, "%d %d %d %d %d %u %d %d", (int)s.phase, s.left, (int)s.event, (int)s.reason, s.flags, s.tag, s.seq, s.mapSeq );
	return n >= 0 && n < size ? n : -1;
}

ChangeButton ButtonFor( const UiState &s )
{
	ChangeButton b = {};
	b.hint = "";
	const int left = s.left < 0 ? 0 : s.left > kChangesPerMap ? kChangesPerMap : s.left;
	snprintf( b.label, sizeof( b.label ), "Change (%d left)", left );
	if( s.phase == Phase::Unsupported )
	{
		b.why = ButtonWhy::Unsupported;
		snprintf( b.label, sizeof( b.label ), "Change" );
		b.hint = "Not supported by this server";
	}
	else if( s.phase == Phase::Waiting || s.phase == Phase::Pending )
	{
		b.why = s.phase == Phase::Waiting ? ButtonWhy::Waiting : ButtonWhy::Pending;
		snprintf( b.label, sizeof( b.label ), "Change" );
		b.hint = "Waiting for the server";
	}
	else if( s.flags & kFlagGunGame )
	{
		b.why = ButtonWhy::GunGame;
		b.hint = RefusalText( Refusal::ModeForbids );
	}
	else if( left <= 0 )
	{
		b.why = ButtonWhy::NoChangesLeft;
		b.hint = RefusalText( Refusal::NoChangesLeft );
	}
	else
		b.why = ButtonWhy::Enabled;
	return b;
}

const char *ButtonWhyName( ButtonWhy w )
{
	switch( w )
	{
	case ButtonWhy::Enabled: return "enabled";
	case ButtonWhy::Waiting: return "waiting";
	case ButtonWhy::Pending: return "pending";
	case ButtonWhy::NoChangesLeft: return "no-changes-left";
	case ButtonWhy::GunGame: return "gungame";
	case ButtonWhy::Unsupported: return "unsupported";
	}
	return "";
}

ProfileSet SetOf( const lp::Profile &p )
{
	ProfileSet s;
	Clear( s );
	for( int l = 0; l < kLoadouts; l++ )
	{
		const std::string w = lp::WireForLoadout( p, l );
		snprintf( s.wire[l], sizeof( s.wire[l] ), "%s", w.c_str());
	}
	s.selected = p.selectedLoadout >= 0 && p.selectedLoadout < kLoadouts ? p.selectedLoadout : 0;
	return s;
}

int FindViewProfile( const lp::Store &s, unsigned tag )
{
	if( !tag )
		return -1;
	for( int i = 0; i < (int)s.profiles.size(); i++ )
		if( SetTag( SetOf( s.profiles[i] )) == tag )
			return i;
	return -1;
}

bool SetIsEmpty( const ProfileSet &s )
{
	for( int l = 0; l < kLoadouts; l++ )
		if( s.wire[l][0] )
			return false;
	return true;
}

lp::Profile ProfileFromWires( const ProfileSet &set )
{
	lp::Profile p;
	p.name = kLockedProfileName;
	p.selectedLoadout = set.selected >= 0 && set.selected < kLoadouts ? set.selected : 0;
	for( int l = 0; l < kLoadouts; l++ )
	{
		const lc::Parsed parsed = lc::ParseWire( set.wire[l], nullptr );
		lp::Loadout &out = p.loadouts[l];
		for( int i = 0; i < lc::kSlotCount; i++ )
		{
			if( parsed.loadout.slot[i] )
			{
				out.slot[i] = parsed.loadout.slot[i]->classname;
				out.count[i] = lc::IsGrenadeSlot( (lc::Slot)i ) ? parsed.loadout.count[i] : 0;
			}
		}
		for( int t = 0; t < lc::kPackTypes; t++ )
			out.packs[t] = parsed.loadout.packs[t];
		for( int k = 0; k < lc::kAttachSlots; k++ )	// P15db.2: a v6 wire keeps its attachments (no variant name: the rows show the gun alone)
			out.attach[k] = parsed.loadout.attach[k];
	}
	return p;
}

PickerRow PickerRowFor( const lp::Profile &p, unsigned inUseTag )
{
	PickerRow r = {};
	if( inUseTag && SetTag( SetOf( p )) == inUseTag )
	{
		r.inUse = true;
		snprintf( r.note, sizeof( r.note ), "In use" );
		return r;
	}
	const lp::ProfileCheck pc = lp::ProfileValidity( p );
	if( pc.loadout >= 0 )
	{
		char why[80];
		lc::ValidityText( pc.validity, why, sizeof( why ));
		snprintf( r.note, sizeof( r.note ), "Invalid: Loadout %d: %s", pc.loadout + 1, why );
		return r;
	}
	r.pickable = true;
	return r;
}

namespace
{
int Add( char *out, int size, int n, const char *fmt, const char *a, const char *b = "" )
{
	if( n < 0 || n >= size )
		return n;
	const int w = snprintf( out + n, size - n, fmt, a, b );
	return w < 0 ? n : n + w;
}

// the display text of a stored slot: "none", the catalogue name, or the stored name as it is
void SlotText( const lp::Loadout &l, lc::Slot slot, char *out, int size )
{
	const std::string &stored = l.slot[(int)slot];
	if( stored.empty())
	{
		snprintf( out, size, "none" );
		return;
	}
	const lc::Choice *c = lc::FindByClassname( stored.c_str());
	const char *name = c ? c->displayName : stored.c_str();
	if( lc::IsGrenadeSlot( slot ))
	{
		const int cnt = l.count[(int)slot] > 0 ? l.count[(int)slot] : lc::kDefaultGrenadeCount;
		if( cnt > 1 )
		{
			snprintf( out, size, "%d x %s", cnt, name );
			return;
		}
	}
	if( (int)slot < lc::kAttachSlots && !l.variant[(int)slot].empty())	// P15db.3 (AC10): "M4A1 (Long range)"
	{
		snprintf( out, size, "%s (%s)", name, l.variant[(int)slot].c_str());
		return;
	}
	snprintf( out, size, "%s", name );
}
}

int PreviewLine( const lp::Profile &p, int loadout, int part, char *out, int size )
{
	if( !out || size <= 0 )
		return 0;
	out[0] = 0;
	if( loadout < 0 || loadout >= kLoadouts )
		return 0;
	const lp::Loadout &l = p.loadouts[loadout];
	char t[96];
	int n = 0;
	if( part == 0 )
	{
		char head[48];
		snprintf( head, sizeof( head ), loadout == p.selectedLoadout ? "Loadout %d (selected): " : "Loadout %d: ", loadout + 1 );
		n = Add( out, size, n, "%s", head );
		SlotText( l, lc::Slot::Primary, t, sizeof( t ));
		n = Add( out, size, n, "Primary %s", t );
		SlotText( l, lc::Slot::Secondary, t, sizeof( t ));
		n = Add( out, size, n, " | Secondary %s", t );
		const std::string &melee = l.slot[(int)lc::Slot::Melee];
		if( !melee.empty() && melee != lc::kDefaultMeleeClassname )
		{
			SlotText( l, lc::Slot::Melee, t, sizeof( t ));
			n = Add( out, size, n, " | Melee %s", t );
		}
	}
	else
	{
		SlotText( l, lc::Slot::Explosive, t, sizeof( t ));
		n = Add( out, size, n, "Explosive %s", t );
		SlotText( l, lc::Slot::Flash, t, sizeof( t ));
		n = Add( out, size, n, " | Flashbang %s", t );
		SlotText( l, lc::Slot::Armor, t, sizeof( t ));
		n = Add( out, size, n, " | Armor %s", t );
		n = Add( out, size, n, " | Packs %s", "" );
		bool any = false;
		for( int k = 0; k < lc::kPackTypes && k < tf_ammo_packs::kTypes; k++ )
			if( l.packs[k] > 0 )
			{
				char b[48];
				snprintf( b, sizeof( b ), "%s%d x %s", any ? ", " : "", l.packs[k], tf_ammo_packs::At( k ).displayName );
				n = Add( out, size, n, "%s", b );
				any = true;
			}
		if( !any )
			n = Add( out, size, n, "%s", "none" );
	}
	out[size - 1] = 0;
	return (int)strlen( out );
}

int ConfirmTitle( const char *profileName, int left, char *out, int size )
{
	if( !out || size <= 0 )
		return 0;
	snprintf( out, size, "Change to %s? %d %s left on this map", profileName ? profileName : "", left, left == 1 ? "change" : "changes" );
	return (int)strlen( out );
}
}
