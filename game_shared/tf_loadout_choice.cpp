/*
tf_loadout_choice.cpp - Tactical Force P15aq.1: see tf_loadout_choice.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_loadout_choice.h"
#include "weapons/tf_magazines.h"
#include "weapons/tf_ammo_packs.h"
#include <string.h>
#include <stdio.h>

namespace tf_loadout_choice
{
static_assert( kPackTypes == tf_ammo_packs::kTypes, "the loadout holds one pack count per ammo pack type" );

namespace
{
const Choice kChoices[] = {
	{ "weapon_ak47",       "ak47",       Slot::Primary,   "AK-47", 5 },
	{ "weapon_ar10",       "ar10",       Slot::Primary,   "AR-10", 6 },
	{ "weapon_aug",        "aug",        Slot::Primary,   "AUG A3", 5 },
	{ "weapon_awp",        "awp",        Slot::Primary,   "AWP", 6 },
	{ "weapon_ballisticshield", "ballisticshield", Slot::Primary, "Ballistic Shield", 4 },	// P15az.5
	{ "weapon_dragunov",   "dragunov",   Slot::Primary,   "Dragunov", 5 },
	{ "weapon_famasg2",    "famasg2",    Slot::Primary,   "FAMAS G2", 4 },
	{ "weapon_galil",      "galil",      Slot::Primary,   "Galil", 4 },	// P15ay.2
	{ "weapon_m3",         "m3",         Slot::Primary,   "M3", 4 },
	{ "weapon_m4a1",       "m4a1",       Slot::Primary,   "M4A1", 4 },
	{ "weapon_mac10",      "mac10",      Slot::Primary,   "MAC-10", 2 },
	{ "weapon_mp5navy",    "mp5navy",    Slot::Primary,   "MP5", 3 },	// P15au.2
	{ "weapon_mp7",        "mp7",        Slot::Primary,   "MP7", 3 },
	{ "weapon_p90",        "p90",        Slot::Primary,   "P90", 3 },
	{ "weapon_scout",      "scout",      Slot::Primary,   "Scout", 5 },
	{ "weapon_sg552",      "sg552",      Slot::Primary,   "SG 552", 4 },
	{ "weapon_ump45",      "ump45",      Slot::Primary,   "UMP-45", 3 },	// P15bf.1
	{ "weapon_xm1014",     "xm1014",     Slot::Primary,   "XM1014", 5 },
	{ "weapon_hkusp",      "hkusp",      Slot::Secondary, "HK USP", 2 },
	{ "weapon_coltpython", "coltpython", Slot::Secondary, "Colt Python", 5 },
	{ "weapon_glock18",    "glock18",    Slot::Secondary, "Glock 18", 2 },
	{ "weapon_deagle",     "deagle",     Slot::Secondary, "Desert Eagle", 4 },	// P15ay.1
	{ "weapon_fiveseven",   "fiveseven",  Slot::Secondary, "Five Seven", 3 },	// P15bl.1; P15bq.1 (human 2026-12-16): shown as "Five Seven"
	{ "weapon_elite",      "elite",      Slot::Secondary, "Beretta M9", 2 },	// P15ca.8 (human 2026-12-18: 2 points); class kept from CS
	{ "weapon_tmp",        "tmp",        Slot::Secondary, "TMP", 5 },	// P15aw, P15bn.1: a machine pistol
	{ "weapon_serbu",      "serbu",      Slot::Secondary, "Serbu Super-Shorty", 5 },	// P15ca.9 (human 2026-12-18: 5 points)
	{ "weapon_p228",       "p228",        Slot::Secondary, "P228", 2 },	// P15ca.13 (human 2026-12-19: 2 points)
	{ "weapon_knife",      "knife",      Slot::Melee,     "Knife", 0 },
	{ "weapon_m61",        "m61",        Slot::Explosive, "M61", 2 },
	{ "weapon_flashbang",  "flashbang",  Slot::Flash,     "Flashbang", 2 },
	{ "item_kevlar",       "kevlar",       Slot::Armor,   "Kevlar", 2 },	// P15bv.2: armour items (CS entity names), never weapons
	{ "item_assaultsuit",  "assaultsuit",  Slot::Armor,   "Kevlar + Helmet", 3 },
};

void Sanitise( const char *in, int len, char *out )
{
	int n = 0;
	for( int i = 0; i < len && n < kMaxTokenLength; i++ )
	{
		const unsigned char c = (unsigned char)in[i];
		out[n++] = ( c >= 0x20 && c < 0x7f ) ? (char)c : '?';
	}
	out[n] = 0;
}

bool TokenSyntaxOk( const char *t, int len )
{
	if( len < 1 || len > kMaxTokenLength )
		return false;
	for( int i = 0; i < len; i++ )
		if( !(( t[i] >= 'a' && t[i] <= 'z' ) || ( t[i] >= '0' && t[i] <= '9' )))
			return false;
	return true;
}

void AddReject( Parsed &p, Slot slot, Reject why, const char *tok, int len )
{
	if( p.rejectCount >= kSlotCount )
		return;
	SlotReject &r = p.rejects[p.rejectCount++];
	r.slot = slot;
	r.why = why;
	Sanitise( tok, len, r.token );
}
}

const char *SlotName( Slot s )
{
	switch( s )
	{
	case Slot::Primary: return "primary";
	case Slot::Secondary: return "secondary";
	case Slot::Melee: return "melee";
	case Slot::Explosive: return "explosive";
	case Slot::Flash: return "flash";
	case Slot::Armor: return "armor";
	}
	return "";
}

const char *SlotLabel( Slot s )
{
	switch( s )
	{
	case Slot::Primary: return "Primary";
	case Slot::Secondary: return "Secondary";
	case Slot::Melee: return "Melee";
	case Slot::Explosive: return "Explosive grenade";
	case Slot::Flash: return "Flashbang";
	case Slot::Armor: return "Armor";
	}
	return "";
}

int Count( void ) { return (int)( sizeof( kChoices ) / sizeof( kChoices[0] )); }
const Choice &At( int index ) { return kChoices[index]; }

const Choice *FindByClassname( const char *classname )
{
	if( !classname )
		return nullptr;
	for( const Choice &c : kChoices )
		if( !strcmp( c.classname, classname ))
			return &c;
	return nullptr;
}

const Choice *FindByToken( const char *token )
{
	if( !token )
		return nullptr;
	for( const Choice &c : kChoices )
		if( !strcmp( c.token, token ))
			return &c;
	return nullptr;
}

const char *RejectName( Reject r )
{
	switch( r )
	{
	case Reject::Unknown: return "unknown";
	case Reject::WrongSlot: return "wrong-slot";
	case Reject::NotChoosable: return "not-choosable";
	case Reject::BadCount: return "bad-count";
	case Reject::BadAttachment: return "bad-attachment";
	default: return "";
	}
}

const char *MalformedName( Malformed m )
{
	switch( m )
	{
	case Malformed::TooLong: return "too-long";
	case Malformed::Fields: return "fields";
	case Malformed::Version: return "version";
	case Malformed::Packs: return "packs";
	case Malformed::Attachments: return "attachments";
	default: return "none";
	}
}

Parsed ParseWire( const char *wire, bool ( *isKnownWeapon )( const char *classname ))
{
	Parsed p;
	memset( &p, 0, sizeof( p ));
	if( !wire || !*wire )
		return p;
	const size_t len = strlen( wire );
	if( len > (size_t)kMaxWireLength )
	{
		p.malformed = Malformed::TooLong;
		return p;
	}

	// P15bv.2: version 1 = 6 fields (version + 5 slots), version 2 = 7 (the armour field added); the first field says which
	const char *start[12];
	int flen[12];
	int nf = 0;
	const char *cur = wire;
	for( const char *c = wire;; c++ )
	{
		if( *c == ',' || *c == 0 )
		{
			if( nf >= 12 )
			{
				p.malformed = Malformed::Fields;
				return p;
			}
			start[nf] = cur;
			flen[nf] = (int)( c - cur );
			nf++;
			cur = c + 1;
			if( !*c )
				break;
		}
	}
	if( flen[0] != 1 || WireFieldCount( start[0][0] - '0' ) == 0 )
	{
		p.malformed = Malformed::Version;
		return p;
	}
	if( nf != WireFieldCount( start[0][0] - '0' ))
	{
		p.malformed = Malformed::Fields;
		return p;
	}

	const int version = start[0][0] - '0';
	if( version >= 5 && !tf_ammo_packs::DecodeToken( start[9], flen[9], p.loadout.packs ))	// P15cu.7: the pack field is exactly 12 characters, 0-9 or a
	{
		memset( &p.loadout, 0, sizeof( p.loadout ));
		p.malformed = Malformed::Packs;
		return p;
	}
	const int slotFields = version >= 3 ? 6 : nf - 1;	// the slot fields; a v3 / v4 / v5 wire then has the two grenade counts (v4 also the two extra-magazine counts, v5 the packs)
	for( int i = 0; i < slotFields; i++ )
	{
		const Slot slot = (Slot)i;
		const char *tok = start[i + 1];
		const int tl = flen[i + 1];
		if( tl == 0 )
			continue;
		if( !TokenSyntaxOk( tok, tl ))
		{
			AddReject( p, slot, Reject::Unknown, tok, tl );
			continue;
		}
		char t[kMaxTokenLength + 1];
		memcpy( t, tok, tl );
		t[tl] = 0;
		const Choice *c = FindByToken( t );
		if( !c )		// P15bw.1: a retired token ("glock17", an older client) resolves to its replacement
			for( int ri = 0; ri < RetiredCount() && !c; ri++ )
				if( !strcmp( RetiredAt( ri ).token, t ))
					c = FindByClassname( RetiredAt( ri ).replacedBy );
		if( c )
		{
			if( c->slot == slot )
				p.loadout.slot[i] = c;
			else
				AddReject( p, slot, Reject::WrongSlot, tok, tl );
			continue;
		}
		if( slot == Slot::Armor )	// no armour item is in the weapon registry: never NotChoosable
		{
			AddReject( p, slot, Reject::Unknown, tok, tl );
			continue;
		}
		char cls[kMaxTokenLength + 8];
		snprintf( cls, sizeof( cls ), "weapon_%s", t );
		AddReject( p, slot, ( isKnownWeapon && isKnownWeapon( cls )) ? Reject::NotChoosable : Reject::Unknown, tok, tl );
	}

	// P15bv.4: the counts. A filled weapon or armour slot counts 1; a filled grenade slot counts kDefaultGrenadeCount in a v1 / v2 wire (Q-OLDCOUNT) and the wire's own
	// count in a v3 wire: one decimal digit 1..kMaxGrenadeCount, no sign, no leading zero. A bad count (missing, out of range, malformed, or with no grenade in the slot) is
	// a BadCount reject: the slot is emptied, like the other rejects.
	for( int i = 0; i < slotFields; i++ )
		if( p.loadout.slot[i] )
			p.loadout.count[i] = IsGrenadeSlot( (Slot)i ) ? kDefaultGrenadeCount : 1;
	if( version >= 3 )
	{
		for( int g = 0; g < 2; g++ )
		{
			const Slot slot = g == 0 ? Slot::Explosive : Slot::Flash;
			const int si = (int)slot;
			const char *cs = start[7 + g];
			const int cl = flen[7 + g];
			bool rejectedAlready = false;
			for( int r = 0; r < p.rejectCount; r++ )
				rejectedAlready = rejectedAlready || p.rejects[r].slot == slot;
			if( rejectedAlready )
				continue;
			const bool filled = p.loadout.slot[si] != nullptr;
			const bool numeric = cl > 0 && cl <= 2 && cs[0] >= '1' && cs[0] <= '9';
			int n = 0;
			if( numeric )
			{
				for( int k = 0; k < cl; k++ )
				{
					if( cs[k] < '0' || cs[k] > '9' )
						n = -1;
					else if( n >= 0 )
						n = n * 10 + ( cs[k] - '0' );
				}
			}
			const bool good = filled && numeric && n >= 1 && n <= kMaxGrenadeCount;
			if( good )
				p.loadout.count[si] = n;
			else if( filled || cl > 0 )
			{
				AddReject( p, slot, Reject::BadCount, cs, cl );
				p.loadout.slot[si] = nullptr;
				p.loadout.count[si] = 0;
			}
		}
	}
	// P15cr.3: a v4 wire ends with the Primary and Secondary extra-magazine counts: a whole number 0..kMaxExtraMags (no sign, no leading zero), 0 for an empty slot or for a
	// slot whose gun has no magazine row. Anything else is a BadCount reject of that slot (the slot is emptied, like a bad grenade count). P15cu.7: a good count is converted
	// to packs of the gun's ammo type (tf_ammo_packs::ConvertExtraMags), so an old client keeps what it bought.
	if( version == 4 )
	{
		for( int m = 0; m < 2; m++ )
		{
			const Slot slot = m == 0 ? Slot::Primary : Slot::Secondary;
			const int si = (int)slot;
			const char *cs = start[9 + m];
			const int cl = flen[9 + m];
			bool rejectedAlready = false;
			for( int r = 0; r < p.rejectCount; r++ )
				rejectedAlready = rejectedAlready || p.rejects[r].slot == slot;
			if( rejectedAlready )
				continue;
			bool ok = cl > 0 && cl <= 2;
			int n = 0;
			for( int k = 0; ok && k < cl; k++ )
			{
				if( cs[k] < '0' || cs[k] > '9' || ( k == 0 && cl > 1 && cs[k] == '0' ))
					ok = false;
				else
					n = n * 10 + ( cs[k] - '0' );
			}
			ok = ok && n <= kMaxExtraMags;
			if( ok && n > 0 && ( !p.loadout.slot[si] || !tf_magazines::Find( p.loadout.slot[si]->classname )))
				ok = false;
			if( ok )
			{
				if( n > 0 )
					tf_ammo_packs::ConvertExtraMags( p.loadout.slot[si]->classname, n, p.loadout.packs );
			}
			else
			{
				AddReject( p, slot, Reject::BadCount, cs, cl );
				p.loadout.slot[si] = nullptr;
				p.loadout.count[si] = 0;
			}
		}
	}
	// P15db.1: a v6 wire ends with the attachment field: exactly 2 characters (the Primary's, then the Secondary's Scope item), each '0' (none) or a known item code.
	// A malformed field empties the loadout (like a bad pack field). An item on an empty slot or on a gun that does not take it is a BadAttachment reject (the wire is refused).
	if( version == 6 )
	{
		const char *as = start[10];
		const int al = flen[10];
		tf_weapon_attach::ItemId items[kAttachSlots] = { tf_weapon_attach::ItemId::None, tf_weapon_attach::ItemId::None };
		bool ok = al == kAttachSlots;
		for( int k = 0; ok && k < kAttachSlots; k++ )
		{
			if( as[k] == '0' )
				continue;
			const tf_weapon_attach::Item *it = tf_weapon_attach::FindItemByCode( as[k] );
			if( it )
				items[k] = it->id;
			else
				ok = false;
		}
		if( !ok )
		{
			memset( &p.loadout, 0, sizeof( p.loadout ));
			p.rejectCount = 0;
			p.malformed = Malformed::Attachments;
			return p;
		}
		for( int k = 0; k < kAttachSlots; k++ )
		{
			if( items[k] == tf_weapon_attach::ItemId::None )
				continue;
			const Choice *c = p.loadout.slot[k];
			if( c && tf_weapon_attach::Supports( c->classname, items[k] ))
				p.loadout.attach[k].item[(int)tf_weapon_attach::FindItem( items[k] )->slot] = items[k];
			else
			{
				const char *tok = c ? c->token : "-";
				AddReject( p, (Slot)k, Reject::BadAttachment, tok, (int)strlen( tok ));
			}
		}
	}
	return p;
}

bool IsGrenadeSlot( Slot s )
{
	return s == Slot::Explosive || s == Slot::Flash;
}

// P15bw.1: the one place a rename adds a row
static const Retired kRetired[] =
{
	{ "weapon_glock17", "glock17", "weapon_glock18" },	// the Glock 17 was replaced by the Glock 18
	{ "weapon_auga1", "auga1", "weapon_aug" },	// P15ca.1: the AUG A1 was replaced by the AUG A3 (no alias of the class; a saved profile or a wire message is renamed)
};

int RetiredCount( void ) { return (int)( sizeof( kRetired ) / sizeof( kRetired[0] )); }
const Retired &RetiredAt( int index ) { return kRetired[index]; }

const char *ReplacementFor( const char *classname )
{
	if( !classname )
		return nullptr;
	for( int i = 0; i < RetiredCount(); i++ )
		if( !strcmp( kRetired[i].classname, classname ))
			return kRetired[i].replacedBy;
	return nullptr;
}

int WireFieldCount( int version )
{
	return version == 1 ? 6 : version == 2 ? 7 : version == 3 ? 9 : version == 4 ? 11 : version == 5 ? 10 : version == 6 ? 11 : 0;
}

ArmorKind ArmorKindOfClassname( const char *classname )
{
	if( !classname )
		return ArmorKind::None;
	if( !strcmp( classname, "item_kevlar" ))
		return ArmorKind::Kevlar;
	if( !strcmp( classname, "item_assaultsuit" ))
		return ArmorKind::KevlarHelmet;
	return ArmorKind::None;
}

ArmorKind ArmorOf( const Loadout &l )
{
	const Choice *c = l.slot[(int)Slot::Armor];
	return c ? ArmorKindOfClassname( c->classname ) : ArmorKind::None;
}

const char *ArmorKindName( ArmorKind k )
{
	switch( k )
	{
	case ArmorKind::None: return "none";
	case ArmorKind::Kevlar: return "kevlar";
	case ArmorKind::KevlarHelmet: return "kevlar-helmet";
	}
	return "";
}

bool IsArmorChoice( const char *classname )
{
	const Choice *c = FindByClassname( classname );
	return c && c->slot == Slot::Armor;
}

int SlotCost( const Loadout &l, Slot s )
{
	const Choice *c = l.slot[(int)s];
	if( !c )
		return 0;
	const int n = IsGrenadeSlot( s ) ? ( l.count[(int)s] > 0 ? l.count[(int)s] : kDefaultGrenadeCount ) : 1;
	int attach = 0;	// P15db.1 (V11): attachments cost no loadout points today (tf_weapon_attach::Cost is 0); the sum is kept here so a later price lands in one place
	if( (int)s < kAttachSlots )
		attach = tf_weapon_attach::Cost( l.attach[(int)s] );
	return c->cost * n + attach;
}

int PacksCost( const Loadout &l )
{
	return tf_ammo_packs::PacksCost( l.packs );
}

int LoadoutCost( const Loadout &l )
{
	int total = 0;
	for( int i = 0; i < kSlotCount; i++ )
		total += SlotCost( l, (Slot)i );
	return total + PacksCost( l );
}

Validity Validate( const Parsed &p )
{
	Validity v;
	memset( &v, 0, sizeof( v ));
	if( p.malformed != Malformed::None )
	{
		v.kind = ValidityKind::Malformed;
		v.malformed = p.malformed;
		return v;
	}
	if( p.rejectCount > 0 )
	{
		v.kind = ValidityKind::Rejected;
		v.slot = p.rejects[0].slot;
		v.reject = p.rejects[0].why;
		snprintf( v.token, sizeof( v.token ), "%s", p.rejects[0].token );
		return v;
	}
	v.cost = LoadoutCost( p.loadout );
	if( v.cost > kBudget )
		v.kind = ValidityKind::OverBudget;
	return v;
}

const char *ValidityKindName( ValidityKind k )
{
	switch( k )
	{
	case ValidityKind::Valid: return "valid";
	case ValidityKind::Malformed: return "malformed";
	case ValidityKind::Rejected: return "rejected";
	case ValidityKind::OverBudget: return "over-budget";
	}
	return "";
}

int ValidityText( const Validity &v, char *out, int size )
{
	if( !out || size <= 0 )
		return 0;
	out[0] = 0;
	int n = 0;
	switch( v.kind )
	{
	case ValidityKind::Valid:
		return 0;
	case ValidityKind::Malformed:
		if( v.malformed == Malformed::Attachments )
			n = snprintf( out, size, "Loadout could not be read (attachments)" );
		else
			n = snprintf( out, size, "Damaged loadout value (%s)", MalformedName( v.malformed ));
		break;
	case ValidityKind::Rejected:
		switch( v.reject )
		{
		case Reject::Unknown: n = snprintf( out, size, "Unknown item in the %s slot (%s)", SlotName( v.slot ), v.token ); break;
		case Reject::WrongSlot: n = snprintf( out, size, "%s does not belong in the %s slot", v.token, SlotName( v.slot )); break;
		case Reject::NotChoosable: n = snprintf( out, size, "%s cannot be chosen", v.token ); break;
		case Reject::BadCount:
			if( v.slot == Slot::Primary || v.slot == Slot::Secondary )
				n = snprintf( out, size, "Extra magazines must be 0 to %d for a gun with a magazine (%s slot)", kMaxExtraMags, SlotName( v.slot ));
			else
				n = snprintf( out, size, "Grenade count must be 1 to %d (%s slot)", kMaxGrenadeCount, SlotName( v.slot ));
			break;
		case Reject::BadAttachment: n = snprintf( out, size, "Loadout: an attachment does not fit its weapon (%s)", v.token ); break;
		default: n = snprintf( out, size, "Bad item in the %s slot", SlotName( v.slot )); break;
		}
		break;
	case ValidityKind::OverBudget:
		n = snprintf( out, size, "Loadout over %d points (%d)", kBudget, v.cost );
		break;
	}
	if( n >= size )
		n = size - 1;
	return n < 0 ? 0 : n;
}

int BarFill( int left, int width )
{
	if( width <= 0 || left <= 0 )
		return 0;
	if( left >= kBudget )
		return width;
	return width * left / kBudget;
}

bool BarIsLow( int left )
{
	return left <= kLowPointsLeft;
}

const Choice *DefaultMelee( void )
{
	return FindByClassname( kDefaultMeleeClassname );
}

bool FillDefaultMelee( Loadout &l )
{
	const int m = (int)Slot::Melee;
	if( l.slot[m] )
		return false;
	l.slot[m] = DefaultMelee();
	return l.slot[m] != nullptr;
}

bool IsMeleeChoice( const char *classname )
{
	const Choice *c = FindByClassname( classname );
	return c && c->slot == Slot::Melee;
}

bool IsShieldChoice( const char *classname )
{
	static const char *const kShields[] = { "weapon_ballisticshield" };	// P15db.3: the one list of shield classes in the catalogue (a self-test checks it against the registry's Shield rows)
	if( !classname )
		return false;
	for( const char *sh : kShields )
		if( !strcmp( classname, sh ))
			return true;
	return false;
}

bool OpensVariantsPage( const Choice &c )
{
	return ( c.slot == Slot::Primary || c.slot == Slot::Secondary ) && !IsShieldChoice( c.classname );
}

int PickInHand( const int weights[kSlotCount] )
{
	int best = -1;
	for( int i = 0; i < kSlotCount; i++ )
		if( weights[i] >= 0 && ( best < 0 || weights[i] > weights[best] ))
			best = i;
	return best;
}

// P15db.1 (V7, V19): the variant name rule
bool VariantCharAllowed( int c )
{
	return c >= 0x20 && c <= 0x7E && c != '"' && c != '\\';
}

VariantName CheckVariantName( const char *name )
{
	if( !name || !*name )
		return VariantName::Empty;
	const size_t len = strlen( name );
	if( len > (size_t)kVariantNameMax )
		return VariantName::TooLong;
	for( size_t i = 0; i < len; i++ )
		if( !VariantCharAllowed( (unsigned char)name[i] ))
			return VariantName::BadChar;
	if( name[0] == ' ' || name[len - 1] == ' ' )
		return VariantName::Spaces;
	static const char kDefault[] = "default";
	if( len == sizeof( kDefault ) - 1 )
	{
		bool same = true;
		for( size_t i = 0; i < len; i++ )
		{
			char c = name[i];
			if( c >= 'A' && c <= 'Z' )
				c = (char)( c - 'A' + 'a' );
			same = same && c == kDefault[i];
		}
		if( same )
			return VariantName::Reserved;
	}
	return VariantName::Ok;
}

const char *VariantNameWhy( VariantName v )
{
	switch( v )
	{
	case VariantName::Ok: return "ok";
	case VariantName::Empty: return "empty";
	case VariantName::TooLong: return "too-long";
	case VariantName::BadChar: return "bad-char";
	case VariantName::Spaces: return "spaces";
	case VariantName::Reserved: return "reserved";
	}
	return "";
}

int BuildWire( const Loadout &loadout, char *out, int size )
{
	if( !out || size <= 0 )
		return -1;
	char buf[128];
	bool hasPacks = false;	// P15cu.7: version 5 only when a pack is bought, else the v3 text of before
	for( int i = 0; i < kPackTypes; i++ )
		hasPacks = hasPacks || loadout.packs[i] != 0;
	bool hasAttach = false;	// P15db.1: version 6 only when an attachment is set (the packs field is then always present)
	for( int i = 0; i < kAttachSlots; i++ )
		hasAttach = hasAttach || !tf_weapon_attach::IsEmpty( loadout.attach[i] );
	char packTok[tf_ammo_packs::kTypes + 1] = "";
	if(( hasPacks || hasAttach ) && tf_ammo_packs::EncodeToken( loadout.packs, packTok, sizeof( packTok )) < 0 )
		return -1;	// a count outside 0..10 has no wire form
	int n = snprintf( buf, sizeof( buf ), "%d", hasAttach ? kWireVersion : hasPacks ? kPacksWireVersion : kBaseWireVersion );
	for( int i = 0; i < kSlotCount; i++ )
		n += snprintf( buf + n, sizeof( buf ) - n, ",%s", loadout.slot[i] ? loadout.slot[i]->token : "" );
	for( int g = 0; g < 2; g++ )	// P15bv.4: the explosive and flash counts (empty for an empty slot; a filled slot with a count out of range is written as it is: the server refuses it)
	{
		const int si = g == 0 ? (int)Slot::Explosive : (int)Slot::Flash;
		if( loadout.slot[si] )
			n += snprintf( buf + n, sizeof( buf ) - n, ",%d", loadout.count[si] > 0 ? loadout.count[si] : kDefaultGrenadeCount );	// 0 = a hand-built loadout that set no count
		else
			n += snprintf( buf + n, sizeof( buf ) - n, "," );
	}
	if( hasPacks || hasAttach )
		n += snprintf( buf + n, sizeof( buf ) - n, ",%s", packTok );
	if( hasAttach )
	{
		char at[kAttachSlots + 1];
		for( int i = 0; i < kAttachSlots; i++ )
			at[i] = tf_weapon_attach::WireCodeOf( loadout.attach[i].item[(int)tf_weapon_attach::SlotKind::Scope] );
		at[kAttachSlots] = 0;
		n += snprintf( buf + n, sizeof( buf ) - n, ",%s", at );
	}
	if( n + 1 > size )
		return -1;
	memcpy( out, buf, n + 1 );
	return n;
}

bool MatchesFilter( const Choice &c, Filter f )
{
	switch( f )
	{
	case Filter::Primary:   return c.slot == Slot::Primary;
	case Filter::Secondary: return c.slot == Slot::Secondary;
	case Filter::Melee:     return c.slot == Slot::Melee;
	case Filter::Grenade:   return c.slot == Slot::Explosive || c.slot == Slot::Flash;
	case Filter::Equipment: return c.slot == Slot::Armor;
	default:                return true;
	}
}

const char *FilterLabel( Filter f )
{
	switch( f )
	{
	case Filter::All:       return "All";
	case Filter::Primary:   return "Primary";
	case Filter::Secondary: return "Secondary";
	case Filter::Melee:     return "Melee";
	case Filter::Grenade:   return "Grenade";
	case Filter::Equipment: return "Equipment";
	}
	return "";
}

namespace
{
// the values of IN_ATTACK, IN_ATTACK2, IN_RELOAD, IN_ALT1 (common/const.h; TestLoadoutWeaponAction checks them): this file is also built into the menu, which has no const.h
constexpr int kBtnAttack = 1 << 0;
constexpr int kBtnAttack2 = 1 << 11;
constexpr int kBtnReload = 1 << 13;
constexpr int kBtnAlt1 = 1 << 14;
}

Verdict DecideChange( const ChangeFacts &f )
{
	if( !f.playing )
		return Verdict::NotPlaying;
	if( !f.modeAllows )
		return Verdict::ModeForbids;
	if( f.weaponUsed )
		return Verdict::WeaponUsed;
	if( !f.hasSpawnPoint )
		return Verdict::NoSpawnPoint;
	if( !( f.distance >= 0.0f ) || f.distance > kChangeRadius )	// NaN fails the first test
		return Verdict::TooFar;
	return Verdict::Allowed;
}

bool ApplyCooldownOver( float now, float lastApply )
{
	return !( now - lastApply < kApplyCooldown ) || now < lastApply;
}

const char *VerdictName( Verdict v )
{
	switch( v )
	{
	case Verdict::Allowed:      return "allowed";
	case Verdict::NotPlaying:   return "not-playing";
	case Verdict::ModeForbids:  return "mode";
	case Verdict::WeaponUsed:   return "weapon-used";
	case Verdict::NoSpawnPoint: return "no-spawn-point";
	case Verdict::TooFar:       return "too-far";
	}
	return "";
}

const char *VerdictText( Verdict v )
{
	switch( v )
	{
	case Verdict::Allowed:      return "Change allowed";
	case Verdict::NotPlaying:   return "Locked: you are not playing";
	case Verdict::ModeForbids:  return "Locked: not allowed in this mode";
	case Verdict::WeaponUsed:   return "Locked: you have used a weapon";
	case Verdict::NoSpawnPoint: return "Locked: no spawn point since the level change";
	case Verdict::TooFar:       return "Locked: more than 10 m from your spawn point";
	}
	return "";
}

WeaponAction WeaponActionFromButtons( int pressed )
{
	if( pressed & kBtnAttack )
		return WeaponAction::Attack;
	if( pressed & kBtnAttack2 )
		return WeaponAction::Attack2;
	if( pressed & kBtnReload )
		return WeaponAction::Reload;
	if( pressed & kBtnAlt1 )
		return WeaponAction::FireMode;
	return WeaponAction::None;
}

const char *WeaponActionName( WeaponAction a )
{
	switch( a )
	{
	case WeaponAction::None:     return "none";
	case WeaponAction::Attack:   return "attack";
	case WeaponAction::Attack2:  return "attack2";
	case WeaponAction::Reload:   return "reload";
	case WeaponAction::FireMode: return "firemode";
	}
	return "";
}

unsigned WireTag( const char *wire )
{
	if( !wire )
		return 0;
	unsigned h = 2166136261u;
	for( const unsigned char *p = (const unsigned char *)wire; *p; p++ )
		h = ( h ^ *p ) * 16777619u;
	const unsigned t = ( h ^ ( h >> 16 )) & 0xFFFFu;
	return t ? t : 1u;
}

UiState ParseState( const char *text )
{
	UiState s;
	if( !text )
		return s;
	int v = -1, e = 0, q = 0, t = 0;
	if( sscanf( text, "%d %d %d %d", &v, &e, &q, &t ) != 4 || v < -1 || v >= kVerdictCount || e < 0 || e > (int)Event::Refused || q < 0 || t < 0 || t > 65535 )
		return s;
	s.verdict = v;
	s.event = e;
	s.sequence = q;
	s.tag = t;
	return s;
}

const char *UiStatusLine( const UiState &s )
{
	if( s.verdict < 0 )
		return "Waiting for the server";
	if( s.event == (int)Event::Applied )
		return "Loadout changed";
	return VerdictText( (Verdict)s.verdict );
}

bool UiCanApply( const UiState &s )
{
	return s.verdict == (int)Verdict::Allowed;
}

int TabForKey( int key, int kpEnd, int kpDown, int kpPgDn )
{
	if( key >= '1' && key <= '3' )
		return key - '1';
	if( key == kpEnd )
		return 0;
	if( key == kpDown )
		return 1;
	if( key == kpPgDn )
		return 2;
	return -1;
}

KeyAction ActionForTabKey( bool inGame, bool hasProfile, int tab, int inUseTab )
{
	if( !inGame )
		return KeyAction::SelectOnly;
	if( !hasProfile || tab < 0 || tab >= 3 )
		return KeyAction::Nothing;
	return tab == inUseTab ? KeyAction::Close : KeyAction::Apply;
}

const char *KeyActionName( KeyAction a )
{
	switch( a )
	{
	case KeyAction::SelectOnly: return "select";
	case KeyAction::Apply:      return "apply";
	case KeyAction::Close:      return "close";
	default:                    return "nothing";
	}
}

bool BOpensScreen( bool inGame )
{
	return inGame;
}

int FitText( const char *text, int maxChars, char *out, int size )
{
	if( !out || size <= 0 )
		return 0;
	out[0] = 0;
	if( !text )
		return 0;
	if( size - 1 < maxChars )
		maxChars = size - 1;
	if( maxChars < 0 )
		maxChars = 0;
	const int len = (int)strlen( text );
	if( len <= maxChars )
	{
		memcpy( out, text, len + 1 );
		return len;
	}
	if( maxChars < 4 )	// no room for the dots: a plain cut
	{
		memcpy( out, text, maxChars );
		out[maxChars] = 0;
		return maxChars;
	}
	memcpy( out, text, maxChars - 3 );
	memcpy( out + maxChars - 3, "...", 4 );
	return maxChars;
}

// ---- P15bv.1: the scrolling card window ----

int ScrollMaxRow( int items, int cols, int visibleRows )
{
	if( items <= 0 || cols <= 0 || visibleRows <= 0 )
		return 0;
	const int rows = ( items + cols - 1 ) / cols;
	return rows > visibleRows ? rows - visibleRows : 0;
}

int ClampScrollRow( int row, int items, int cols, int visibleRows )
{
	const int max = ScrollMaxRow( items, cols, visibleRows );
	if( row < 0 )
		return 0;
	return row > max ? max : row;
}

int ScrollRowAfterWheel( int row, int notches, int items, int cols, int visibleRows )
{
	return ClampScrollRow( row + notches, items, cols, visibleRows );
}

ScrollThumb ThumbFor( int row, int items, int cols, int visibleRows, int trackY, int trackH, int minThumbH )
{
	ScrollThumb t = { false, trackY, trackH };
	const int max = ScrollMaxRow( items, cols, visibleRows );
	if( max <= 0 || trackH <= 0 )
		return t;
	const int rows = max + visibleRows;
	int h = trackH * visibleRows / rows;
	if( h < minThumbH )
		h = minThumbH;
	if( h > trackH )
		h = trackH;
	row = ClampScrollRow( row, items, cols, visibleRows );
	t.shown = true;
	t.h = h;
	t.y = trackY + ( trackH - h ) * row / max;
	return t;
}

int RowForTrackClick( int row, int clickY, const ScrollThumb &thumb, int items, int cols, int visibleRows )
{
	if( thumb.shown && clickY < thumb.y )
		row -= visibleRows;
	else if( thumb.shown && clickY >= thumb.y + thumb.h )
		row += visibleRows;
	return ClampScrollRow( row, items, cols, visibleRows );
}

int RowForThumbDrag( int thumbTopY, int trackY, int trackH, int thumbH, int items, int cols, int visibleRows )
{
	const int max = ScrollMaxRow( items, cols, visibleRows );
	const int range = trackH - thumbH;
	if( max <= 0 || range <= 0 )
		return 0;
	int d = thumbTopY - trackY;
	if( d < 0 )
		d = 0;
	if( d > range )
		d = range;
	return ClampScrollRow(( d * max + range / 2 ) / range, items, cols, visibleRows );
}

}
