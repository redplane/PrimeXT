/*
tf_weapon_attach_selftest.cpp - tf_attach_selftest console command (Tactical Force P15db.1)
Compiled only when TF_DEV_TESTS is defined (never in real builds). Exercises the attachment table, the v6 loadout wire (attachments), the variant name rule and
the tf_loadout_names request (pure code, the same in single-player and multiplayer).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_loadout_choice.h"
#include "tf_variant_names.h"
#include "weapons/tf_weapon_attach.h"
#include "weapons/tf_weapon_attach_ids.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_ammo_packs.h"
#include "weapons/tf_attach_net.h"
#include "weapons/tf_attach_fit.h"
#include "tf_back_fit.h"
#include "gl_studio.h"
#include "weapons/tf_ground_weapon.h"
#include "weapons/tf_net_models.h"
#include "tf_weapon_data.h"
#include "tf_weapon_data_parse.h"
#include "tf_killcam.h"
#include "tf_attach_draw.h"
#include "tf_variant_pool.h"
#include "tf_gungame_rules.h"
#include "weapons/tf_scope.h"
#include "weapons/mp5.h"
#include "weapons/mp7.h"
#include "weapons/tmp.h"
#include "weapons/galil.h"
#include "weapons/sg552.h"
#include "weapons/scout.h"
#include "weapons/ar10.h"
#include "weapons/dragunov.h"
#include "weapons/tf_speed.h"
#include "weapons/tf_scoped_weapon.h"
#include "weapons/m4a1.h"
#include "weapons/awp.h"
#include "weapons/aug_a3.h"
#include "weapons/hk_usp.h"
#include "client_weapon_layer_impl.h"
#include "weapon_predicting_context.h"
#include <memory>
#include "filesystem_utils.h"
#include "studio.h"
#include <vector>
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <string>

using namespace tf_loadout_choice;
namespace wa = tf_weapon_attach;

namespace
{
int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool Known( const char *classname ) { return tf_weapon_registry::FindByClassname( classname ) != nullptr; }

const Choice *Row( const char *token ) { return FindByToken( token ); }

std::string Wire( const Loadout &l )
{
	char buf[128];
	return BuildWire( l, buf, sizeof( buf )) < 0 ? std::string( "<fail>" ) : std::string( buf );
}

bool HasReject( const Parsed &p, Slot s, Reject why )
{
	for( int i = 0; i < p.rejectCount; i++ )
		if( p.rejects[i].slot == s && p.rejects[i].why == why )
			return true;
	return false;
}

Loadout Base( const char *primary, const char *secondary )
{
	Loadout l = {};
	l.slot[(int)Slot::Primary] = primary ? Row( primary ) : nullptr;
	l.slot[(int)Slot::Secondary] = secondary ? Row( secondary ) : nullptr;
	l.slot[(int)Slot::Melee] = Row( "knife" );
	for( int s = 0; s < kSlotCount; s++ )
		l.count[s] = l.slot[s] ? 1 : 0;
	return l;
}

void Mount( Loadout &l, int gun, wa::ItemId id ) { l.attach[gun].item[(int)wa::SlotKind::Scope] = id; }

void TestAttachTable( void )
{
	// P15de.1 (Q1, Q2), P15df.1: 9 guns x 3 optics
	bool six = wa::SupportCount() == 33;
	static const char *const expect[11] = { "weapon_mp5navy", "weapon_mp7", "weapon_tmp", "weapon_galil", "weapon_m4a1", "weapon_sg552", "weapon_awp", "weapon_aug", "weapon_scout", "weapon_ar10", "weapon_dragunov" };
	for( int i = 0; i < 11 && six; i++ )
		six = six && wa::Supports( expect[i], wa::ItemId::Acog ) && wa::Supports( expect[i], wa::ItemId::Scope8x ) && wa::Supports( expect[i], wa::ItemId::Scope16x );
	Check( six, "P15db.1 / P15dd.3 / P15de.1 / P15df.1 table: exactly the MP5, MP7, TMP, Galil, M4A1, SG 552, AWP, AUG A3, Scout, AR-10 and (P15df.3) Dragunov take the ACOG, the 8x and the 16x (33 rows)" );
	bool nothingElse = true;
	for( int i = 0; i < Count(); i++ )
	{
		bool listed = false;
		for( int k = 0; k < 11; k++ )
			listed = listed || !strcmp( At( i ).classname, expect[k] );
		nothingElse = nothingElse && ( wa::Supports( At( i ).classname, wa::ItemId::Acog ) == listed ) && ( wa::Supports( At( i ).classname, wa::ItemId::Scope8x ) == listed ) && ( wa::Supports( At( i ).classname, wa::ItemId::Scope16x ) == listed ) && ( wa::TakesAny( At( i ).classname ) == listed );
	}
	Check( nothingElse, "P15db.1 table: no other catalogue row (shield, knife, grenades, armour, the other guns) takes an attachment" );
	Check( !wa::Supports( "weapon_ak47", wa::ItemId::Acog ) && !wa::Supports( "weapon_ballisticshield", wa::ItemId::Acog ) && !wa::Supports( nullptr, wa::ItemId::Acog ) && wa::Supports( "weapon_ak47", wa::ItemId::None ),
		"P15db.1 table: AK-47 and the shield do not take the ACOG, None is supported by every class" );
	Check( wa::FindItemByCode( '0' ) == nullptr && wa::FindItem( wa::ItemId::None ) == nullptr && wa::FindItemByCode( 'x' ) == nullptr && wa::FindItemByCode( 'a' ) && wa::FindItemByToken( "acog" ) && !wa::FindItemByToken( "Acog" ) && !wa::FindItemByToken( nullptr ),
		"P15db.1 table: code 0 and None are no item, code a / token acog find the ACOG" );
	bool unique = true;
	for( int i = 0; i < wa::ItemCount(); i++ )
	{
		unique = unique && wa::ItemAt( i ).wireCode != '0';
		for( int k = i + 1; k < wa::ItemCount(); k++ )
			unique = unique && wa::ItemAt( i ).wireCode != wa::ItemAt( k ).wireCode && strcmp( wa::ItemAt( i ).token, wa::ItemAt( k ).token ) != 0;
	}
	Check( unique, "P15db.1 table: wire codes and tokens are unique, no code is 0" );
	const wa::Item *acog = wa::FindItem( wa::ItemId::Acog );
	Check( acog && acog->cost == 0 && acog->weightKg == 0.45f && acog->slot == wa::SlotKind::Scope && !strcmp( acog->mountBone, "scope_mount" )
		&& !strncmp( acog->viewModel, "models/weapons/acog/", 20 ) && !strncmp( acog->playerModel, "models/weapons/acog/", 20 ) && !strcmp( acog->displayName, "ACOG" ),
		"P15db.1 table: the ACOG costs 0, weighs 0.45 kg, sits in the Scope slot, mounts on scope_mount, models under models/weapons/acog/" );
	const wa::Item *x8 = wa::FindItem( wa::ItemId::Scope8x );
	Check( wa::ItemCount() == 3 && x8 && x8->cost == 0 && x8->weightKg == 0.30f && x8->slot == wa::SlotKind::Scope && x8->wireCode == 'b' && !strcmp( x8->token, "8x" ) && !strcmp( x8->displayName, "8x" )
		&& !strcmp( x8->mountBone, "scope_mount" ) && !strcmp( x8->viewModel, "models/weapons/8x_scope/v_8x_scope.mdl" ) && !strcmp( x8->playerModel, "models/weapons/8x_scope/p_8x_scope.mdl" )
		&& wa::FindItemByCode( 'b' ) == x8 && wa::FindItemByToken( "8x" ) == x8 && (int)wa::ItemId::Scope8x == 2 && (int)wa::ItemId::Scope8x <= wa::kMaxItemCode,
		"P15de.1 table: the 8x (code b, token and name 8x, 0 points, 0.3 kg, the Scope slot, scope_mount, models/weapons/8x_scope/{v,p}_8x_scope.mdl, item code 2 fits 2 bits)" );
	const wa::Item *x16 = wa::FindItem( wa::ItemId::Scope16x );
	Check( x16 && x16->cost == 0 && x16->weightKg == 0.60f && x16->slot == wa::SlotKind::Scope && x16->wireCode == 'c' && !strcmp( x16->token, "16x" ) && !strcmp( x16->displayName, "16x" )
		&& !strcmp( x16->mountBone, "scope_mount" ) && !strcmp( x16->viewModel, "models/weapons/16x_scope/v_16x_scope.mdl" ) && !strcmp( x16->playerModel, "models/weapons/16x_scope/p_16x_scope.mdl" )
		&& wa::FindItemByCode( 'c' ) == x16 && wa::FindItemByToken( "16x" ) == x16 && (int)wa::ItemId::Scope16x == 3 && (int)wa::ItemId::Scope16x <= wa::kMaxItemCode,
		"P15df.1 table: the 16x (code c, token and name 16x, 0 points, 0.6 kg, the Scope slot, scope_mount, models/weapons/16x_scope/{v,p}_16x_scope.mdl, item code 3 fills the 2-bit space)" );
	bool inCatalogue = true, inRegistry = true;
	for( int k = 0; k < wa::SupportCount(); k++ )
	{
		const Choice *c = FindByClassname( wa::SupportAt( k ).classname );
		inCatalogue = inCatalogue && c && ( c->slot == Slot::Primary || c->slot == Slot::Secondary );
		inRegistry = inRegistry && Known( wa::SupportAt( k ).classname );
	}
	Check( inCatalogue && inRegistry, "P15db.1 table: every supported class is a Primary or Secondary catalogue row and a registry weapon (TestAttachSupport)" );
	int ids[16];
	const int n = wa::ScopeItemWeaponIds( ids, 16 );
	bool idsOk = n == 11;
	for( int i = 0; i < n; i++ )
		idsOk = idsOk && wa::SupportsById( ids[i], wa::ItemId::Acog ) && wa::SupportsById( ids[i], wa::ItemId::Scope8x ) && wa::SupportsById( ids[i], wa::ItemId::Scope16x );
	Check( idsOk && !wa::SupportsById( -5, wa::ItemId::Acog ) && wa::ScopeItemWeaponIds( nullptr, 4 ) == 0, "P15db.1 / P15de.1 table: ScopeItemWeaponIds lists the eleven weapon ids once each, SupportsById agrees for both optics" );
	wa::SlotKind slots[wa::kSlotKinds];
	wa::ItemId items[4];
	Check( wa::SlotsFor( "weapon_m4a1", slots ) == 1 && slots[0] == wa::SlotKind::Scope && wa::SlotsFor( "weapon_ak47", slots ) == 0
		&& wa::ItemsFor( "weapon_tmp", wa::SlotKind::Scope, items, 4 ) == 3 && items[0] == wa::ItemId::Acog && items[1] == wa::ItemId::Scope8x && items[2] == wa::ItemId::Scope16x && wa::ItemsFor( "weapon_ak47", wa::SlotKind::Scope, items, 4 ) == 0
		&& wa::ItemsFor( "weapon_aug", wa::SlotKind::Scope, items, 4 ) == 3 && wa::ItemsFor( "weapon_scout", wa::SlotKind::Scope, items, 4 ) == 3 && wa::SlotsFor( "weapon_aug", slots ) == 1
		&& !strcmp( wa::SlotLabel( wa::SlotKind::Scope ), "Scope" ) && !strcmp( wa::SlotToken( wa::SlotKind::Scope ), "scope" ),
		"P15db.1 table: SlotsFor / ItemsFor (the Create page lists)" );
	wa::Mounted none, withAcog;
	withAcog.item[0] = wa::ItemId::Acog;
	Check( wa::IsEmpty( none ) && !wa::IsEmpty( withAcog ) && wa::NameFor( withAcog ) == "ACOG" && wa::NameFor( none ).empty() && wa::Cost( withAcog ) == 0 && wa::WeightKg( withAcog ) == 0.45f && wa::WeightKg( none ) == 0.0f
		&& wa::Same( none, none ) && !wa::Same( none, withAcog ) && !strcmp( wa::ItemName( wa::ItemId::Acog ), "acog" ) && !strcmp( wa::ItemName( wa::ItemId::None ), "none" ),
		"P15db.1 table: Mounted helpers (empty, name ACOG, cost 0, weight 0.45, same, item names)" );
	wa::Mounted with8x;
	with8x.item[0] = wa::ItemId::Scope8x;
	Check( wa::NameFor( with8x ) == "8x" && wa::Cost( with8x ) == 0 && wa::WeightKg( with8x ) == 0.30f && !wa::Same( withAcog, with8x ) && !strcmp( wa::ItemName( wa::ItemId::Scope8x ), "8x" ) && wa::WireCodeOf( wa::ItemId::Scope8x ) == 'b',
		"P15de.1 table: Mounted helpers for the 8x (name 8x, cost 0, weight 0.3, wire b)" );
}

void TestWireV6RoundTrip( void )
{
	Loadout l = Base( "m4a1", "tmp" );
	Mount( l, 0, wa::ItemId::Acog );
	Mount( l, 1, wa::ItemId::Acog );
	const std::string w = Wire( l );
	Check( w == "6,m4a1,tmp,knife,,,,,,000000000000,aa", "P15db.1 wire: M4A1 + ACOG, TMP + ACOG builds the v6 text" );
	Parsed p = ParseWire( w.c_str(), Known );
	Check( p.malformed == Malformed::None && p.rejectCount == 0 && p.loadout.slot[0] == Row( "m4a1" ) && p.loadout.slot[1] == Row( "tmp" ) && p.loadout.slot[2] == Row( "knife" )
		&& p.loadout.attach[0].item[0] == wa::ItemId::Acog && p.loadout.attach[1].item[0] == wa::ItemId::Acog && Validate( p ).kind == ValidityKind::Valid, "P15db.1 wire: the v6 text parses back with both attachments, valid" );
	Loadout only = Base( "m4a1", "glock18" );
	Mount( only, 0, wa::ItemId::Acog );
	p = ParseWire( Wire( only ).c_str(), Known );
	Check( Wire( only ) == "6,m4a1,glock18,knife,,,,,,000000000000,a0" && p.loadout.attach[0].item[0] == wa::ItemId::Acog && wa::IsEmpty( p.loadout.attach[1] ), "P15db.1 wire: only the Primary carries the ACOG (a0)" );
	Loadout x8 = Base( "aug", "tmp" );	// P15de.1: the 8x is wire code b
	Mount( x8, 0, wa::ItemId::Scope8x );
	Mount( x8, 1, wa::ItemId::Acog );
	p = ParseWire( Wire( x8 ).c_str(), Known );
	Check( Wire( x8 ) == "6,aug,tmp,knife,,,,,,000000000000,ba" && p.malformed == Malformed::None && p.loadout.attach[0].item[0] == wa::ItemId::Scope8x && p.loadout.attach[1].item[0] == wa::ItemId::Acog
		&& Validate( p ).kind == ValidityKind::Valid, "P15de.1 wire: AUG A3 + 8x, TMP + ACOG is \",ba\" and parses back valid" );
	Loadout bad8 = Base( "ak47", "glock18" );
	Mount( bad8, 0, wa::ItemId::Scope8x );
	p = ParseWire( Wire( bad8 ).c_str(), Known );
	Check( HasReject( p, Slot::Primary, Reject::BadAttachment ), "P15de.1 refusal: the 8x on an AK-47 is a BadAttachment reject" );
	Loadout sec = Base( "ak47", "tmp" );
	Mount( sec, 1, wa::ItemId::Acog );
	p = ParseWire( Wire( sec ).c_str(), Known );
	Check( Wire( sec ) == "6,ak47,tmp,knife,,,,,,000000000000,0a" && wa::IsEmpty( p.loadout.attach[0] ) && p.loadout.attach[1].item[0] == wa::ItemId::Acog && Validate( p ).kind == ValidityKind::Valid, "P15db.1 wire: only the Secondary carries the ACOG (0a)" );
	Loadout packs = Base( "m4a1", "tmp" );
	packs.packs[2] = 2;
	Mount( packs, 0, wa::ItemId::Acog );
	p = ParseWire( Wire( packs ).c_str(), Known );
	Check( p.malformed == Malformed::None && p.loadout.packs[2] == 2 && p.loadout.attach[0].item[0] == wa::ItemId::Acog && Wire( packs ).find( ",002000000000,a0" ) != std::string::npos, "P15db.1 wire: v6 with bought packs keeps both" );
	p = ParseWire( "6,m4a1,tmp,knife,,,,,,000000000000,00", Known );
	Check( p.malformed == Malformed::None && wa::IsEmpty( p.loadout.attach[0] ) && wa::IsEmpty( p.loadout.attach[1] ) && p.loadout.slot[0] == Row( "m4a1" ), "P15db.1 wire: a v6 text with no attachment and empty packs reads" );
	p = ParseWire( "6,m4a1,tmp,knife,m61,flashbang,kevlar,2,1,001000000000,aa", Known );
	Check( p.malformed == Malformed::None && p.loadout.count[(int)Slot::Explosive] == 2 && p.loadout.count[(int)Slot::Flash] == 1 && p.loadout.packs[2] == 1 && p.loadout.slot[(int)Slot::Armor] == Row( "kevlar" ), "P15db.1 wire: the grenade counts, armour and packs of v6 are read as in v5" );
}

void TestWireNoAttachmentUnchanged( void )
{
	Loadout l = Base( "ak47", "hkusp" );
	l.slot[(int)Slot::Explosive] = Row( "m61" ); l.count[(int)Slot::Explosive] = 2;
	l.slot[(int)Slot::Flash] = Row( "flashbang" ); l.count[(int)Slot::Flash] = 1;
	l.slot[(int)Slot::Armor] = Row( "kevlar" ); l.count[(int)Slot::Armor] = 1;
	Check( Wire( l ) == "3,ak47,hkusp,knife,m61,flashbang,kevlar,2,1", "P15db.1 wire: a loadout with no attachment and no pack is the v3 text, byte for byte" );
	l.packs[2] = 1;
	Check( Wire( l ) == "5,ak47,hkusp,knife,m61,flashbang,kevlar,2,1,001000000000", "P15db.1 wire: a loadout with a pack and no attachment is the v5 text, byte for byte" );
	Loadout gun = Base( "m4a1", "tmp" );
	Check( Wire( gun ) == "3,m4a1,tmp,knife,,,,,", "P15db.1 wire: an M4A1 + TMP with no ACOG is the v3 text" );
	Check( kBaseWireVersion == 3 && kPacksWireVersion == 5 && kWireVersion == 6, "P15db.1 wire: version constants" );
}

void TestWireAttachmentRefusals( void )
{
	Parsed p = ParseWire( "6,m4a1,tmp,knife,,,,,,000000000000,a", Known );
	Check( p.malformed == Malformed::Attachments, "P15db.1 refusal: a 1-character attachment field is malformed" );
	p = ParseWire( "6,m4a1,tmp,knife,,,,,,000000000000,aaa", Known );
	Check( p.malformed == Malformed::Attachments, "P15db.1 refusal: a 3-character attachment field is malformed" );
	p = ParseWire( "6,m4a1,tmp,knife,,,,,,000000000000,ax", Known );
	Check( p.malformed == Malformed::Attachments && !p.loadout.slot[0], "P15db.1 refusal: an unknown item code is malformed (the loadout is empty)" );
	p = ParseWire( "6,m4a1,tmp,knife,,,,,,000000000000,", Known );
	Check( p.malformed == Malformed::Attachments, "P15db.1 refusal: an empty attachment field is malformed" );
	p = ParseWire( "6,m4a1,tmp,knife,,,,,,00000000000,aa", Known );
	Check( p.malformed == Malformed::Packs, "P15db.1 refusal: a short pack field of a v6 wire is the pack error" );
	p = ParseWire( "6,m4a1,tmp,knife,,,,,000000000000,aa", Known );
	Check( p.malformed == Malformed::Fields, "P15db.1 refusal: a v6 wire with 10 fields is malformed (fields)" );
	p = ParseWire( "6,ak47,tmp,knife,,,,,,000000000000,a0", Known );
	Validity v = Validate( p );
	Check( HasReject( p, Slot::Primary, Reject::BadAttachment ) && v.kind == ValidityKind::Rejected && v.reject == Reject::BadAttachment && v.slot == Slot::Primary && !strcmp( v.token, "ak47" ), "P15db.1 refusal: the ACOG on an AK-47 is a BadAttachment reject (slot and token)" );
	char text[96];
	ValidityText( v, text, sizeof( text ));
	Check( !strcmp( text, "Loadout: an attachment does not fit its weapon (ak47)" ), "P15db.1 refusal: the reason text names the gun" );
	p = ParseWire( "6,,tmp,knife,,,,,,000000000000,a0", Known );
	v = Validate( p );
	Check( HasReject( p, Slot::Primary, Reject::BadAttachment ) && !strcmp( v.token, "-" ), "P15db.1 refusal: the ACOG on an empty Primary is refused (token -)" );
	p = ParseWire( "6,m4a1,serbu,knife,,,,,,000000000000,0a", Known );
	Check( HasReject( p, Slot::Secondary, Reject::BadAttachment ), "P15db.1 refusal: the ACOG on the Serbu (Secondary) is refused" );
	p = ParseWire( "6,ballisticshield,tmp,knife,,,,,,000000000000,a0", Known );
	Check( HasReject( p, Slot::Primary, Reject::BadAttachment ), "P15db.1 refusal: the ACOG on the ballistic shield is refused" );
	p = ParseWire( "6,m4a1,,knife,,,,,,000000000000,0a", Known );
	Check( HasReject( p, Slot::Secondary, Reject::BadAttachment ), "P15db.1 refusal: the ACOG on an empty Secondary is refused" );
	// order: a malformed field wins over a reject, a reject over the budget
	p = ParseWire( "6,ak47,tmp,knife,,,,,,000000000000,ax", Known );
	Check( Validate( p ).kind == ValidityKind::Malformed && Validate( p ).malformed == Malformed::Attachments, "P15db.1 refusal order: a malformed field wins over a reject" );
	ValidityText( Validate( p ), text, sizeof( text ));
	Check( !strcmp( text, "Loadout could not be read (attachments)" ), "P15db.1 refusal: the malformed text" );
	p = ParseWire( "6,ak47,coltpython,knife,m61,flashbang,assaultsuit,5,5,000000000000,a0", Known );
	Check( Validate( p ).kind == ValidityKind::Rejected, "P15db.1 refusal order: a reject wins over the budget" );
	p = ParseWire( "6,m4a1,tmp,knife,m61,flashbang,assaultsuit,5,5,000000000000,aa", Known );
	Check( Validate( p ).kind == ValidityKind::OverBudget, "P15db.1 refusal order: a valid attachment field does not hide the budget" );
	Check( !strcmp( RejectName( Reject::BadAttachment ), "bad-attachment" ) && !strcmp( MalformedName( Malformed::Attachments ), "attachments" ), "P15db.1 refusal: the reason names" );
}

void TestAttachCost( void )
{
	Loadout plain = Base( "m4a1", "tmp" );
	Loadout acog = plain;
	Mount( acog, 0, wa::ItemId::Acog );
	Mount( acog, 1, wa::ItemId::Acog );
	Check( LoadoutCost( acog ) == LoadoutCost( plain ) && SlotCost( acog, Slot::Primary ) == SlotCost( plain, Slot::Primary ) && SlotCost( acog, Slot::Secondary ) == SlotCost( plain, Slot::Secondary ),
		"P15db.1 cost: an ACOG gun costs what the plain gun costs" );
	Loadout ten = Base( "m4a1", "tmp" );	// 4 + 5 = 9
	ten.packs[0] = 1;			// + 1 = 10
	Mount( ten, 0, wa::ItemId::Acog );
	Mount( ten, 1, wa::ItemId::Acog );
	const Parsed p = ParseWire( Wire( ten ).c_str(), Known );
	Check( LoadoutCost( ten ) == 10 && Validate( p ).kind == ValidityKind::Valid, "P15db.1 cost: a full 10-point loadout plus two ACOGs is still valid" );
}

void TestWireV6Longest( void )
{
	Loadout l = {};
	int longest[kSlotCount] = {};
	const Choice *best[kSlotCount] = {};
	for( int i = 0; i < Count(); i++ )
	{
		const int s = (int)At( i ).slot;
		const int len = (int)strlen( At( i ).token );
		if( len > longest[s] ) { longest[s] = len; best[s] = &At( i ); }
	}
	for( int s = 0; s < kSlotCount; s++ )
	{
		l.slot[s] = best[s];
		l.count[s] = IsGrenadeSlot( (Slot)s ) ? kMaxGrenadeCount : 1;
	}
	for( int i = 0; i < kPackTypes; i++ )
		l.packs[i] = tf_ammo_packs::kMaxPacksPerType;
	Mount( l, 0, wa::ItemId::Acog );
	Mount( l, 1, wa::ItemId::Acog );
	const std::string w = Wire( l );
	// the longest wire an ACOG gun can make: the longest Primary and Secondary tokens that take the ACOG (a shield never takes one), the other slots at their longest
	Loadout g = l;
	int lp = 0, ls = 0;
	for( int k = 0; k < wa::SupportCount(); k++ )
	{
		const Choice *c = FindByClassname( wa::SupportAt( k ).classname );
		if( c->slot == Slot::Primary && (int)strlen( c->token ) > lp ) { lp = (int)strlen( c->token ); g.slot[0] = c; }
		if( c->slot == Slot::Secondary && (int)strlen( c->token ) > ls ) { ls = (int)strlen( c->token ); g.slot[1] = c; }
	}
	const std::string gw = Wire( g );
	Check( gw != "<fail>" && (int)gw.size() <= kMaxWireLength && gw[0] == '6', "P15db.1 wire length: the longest v6 wire (guns that take the ACOG, the longest other slots, 5 grenades, full packs, aa) fits the 79-character limit" );
	Check( (int)gw.size() <= (int)w.size(), "P15db.1 wire length: the wire with the longest tokens of any slot is not shorter" );
	const Parsed p = ParseWire( gw.c_str(), Known );
	Check( p.malformed == Malformed::None && p.loadout.attach[0].item[0] == wa::ItemId::Acog, "P15db.1 wire length: that wire parses" );
	gEngfuncs.Con_Printf( "P15db.1 info: the longest v6 wire that can be valid is %d of %d characters (%d with the longest tokens of any slot)\n", (int)gw.size(), kMaxWireLength, (int)w.size());
}

void TestVariantNameRule( void )
{
	Check( CheckVariantName( nullptr ) == VariantName::Empty && CheckVariantName( "" ) == VariantName::Empty, "P15db.1 name: empty is refused" );
	Check( CheckVariantName( "abcdefghijklmnopqrstuvwxy" ) == VariantName::TooLong && CheckVariantName( "abcdefghijklmnopqrstuvwx" ) == VariantName::Ok, "P15db.1 name: 25 bytes is too long, 24 is fine" );
	Check( CheckVariantName( "a\"b" ) == VariantName::BadChar && CheckVariantName( "a\\b" ) == VariantName::BadChar && CheckVariantName( "a\x80" "b" ) == VariantName::BadChar
		&& CheckVariantName( "a\x01" "b" ) == VariantName::BadChar && CheckVariantName( "a\x7f" "b" ) == VariantName::BadChar, "P15db.1 name: a double quote, a backslash, a byte 0x80, a control byte and DEL are refused" );
	Check( CheckVariantName( " abc" ) == VariantName::Spaces && CheckVariantName( "abc " ) == VariantName::Spaces && CheckVariantName( " " ) == VariantName::Spaces && CheckVariantName( "a b" ) == VariantName::Ok, "P15db.1 name: a leading or trailing space is refused, an inner one is fine" );
	Check( CheckVariantName( "Default" ) == VariantName::Reserved && CheckVariantName( "DEFAULT" ) == VariantName::Reserved && CheckVariantName( "default" ) == VariantName::Reserved && CheckVariantName( "Default range" ) == VariantName::Ok
		&& CheckVariantName( "Defaults" ) == VariantName::Ok, "P15db.1 name: Default is reserved in every letter case, Default range is fine" );
	Check( CheckVariantName( "Long range" ) == VariantName::Ok && CheckVariantName( "TMP ACOG" ) == VariantName::Ok && CheckVariantName( "~!@#$%^&*()_+-=" ) == VariantName::Ok, "P15db.1 name: ordinary names pass" );
	Check( !strcmp( VariantNameWhy( VariantName::Ok ), "ok" ) && !strcmp( VariantNameWhy( VariantName::Empty ), "empty" ) && !strcmp( VariantNameWhy( VariantName::TooLong ), "too-long" )
		&& !strcmp( VariantNameWhy( VariantName::BadChar ), "bad-char" ) && !strcmp( VariantNameWhy( VariantName::Spaces ), "spaces" ) && !strcmp( VariantNameWhy( VariantName::Reserved ), "reserved" ), "P15db.1 name: the reason texts" );
	Check( VariantCharAllowed( 'a' ) && VariantCharAllowed( ' ' ) && !VariantCharAllowed( '"' ) && !VariantCharAllowed( '\\' ) && !VariantCharAllowed( 0x1f ) && !VariantCharAllowed( 0x7f ) && !VariantCharAllowed( 0x100 ), "P15db.1 name: the field filter" );
}

void TestNamesRequest( void )
{
	using namespace tf_variant_names;
	const char *wire = "6,m4a1,tmp,knife,,,,,,000000000000,aa";
	const char *ok[5] = { "tf_loadout_names", "1", wire, "Long range", "TMP ACOG" };
	Request r = ParseRequest( 5, ok );
	Check( r.bad == Bad::None && !strcmp( r.wire, wire ) && !strcmp( r.names.name[0], "Long range" ) && !strcmp( r.names.name[1], "TMP ACOG" ) && r.why[0] == VariantName::Ok, "P15db.1 names: a good request" );
	Check( ParseRequest( 4, ok ).bad == Bad::Args && ParseRequest( 6, ok ).bad == Bad::Args && ParseRequest( 5, nullptr ).bad == Bad::Args, "P15db.1 names: 4 and 6 arguments are Args" );
	const char *v0[5] = { "tf_loadout_names", "0", wire, "", "" }, *v2[5] = { "tf_loadout_names", "2", wire, "", "" }, *vt[5] = { "tf_loadout_names", "x", wire, "", "" }, *v11[5] = { "tf_loadout_names", "11", wire, "", "" };
	Check( ParseRequest( 5, v0 ).bad == Bad::Version && ParseRequest( 5, v2 ).bad == Bad::Version && ParseRequest( 5, vt ).bad == Bad::Version && ParseRequest( 5, v11 ).bad == Bad::Version, "P15db.1 names: version 0, 2, 11 and text are Version" );
	char longWire[96];
	memset( longWire, 'a', 80 ); longWire[80] = 0;
	const char *lw[5] = { "tf_loadout_names", "1", longWire, "", "" }, *ew[5] = { "tf_loadout_names", "1", "", "", "" };
	Check( ParseRequest( 5, lw ).bad == Bad::Wire && ParseRequest( 5, ew ).bad == Bad::Wire, "P15db.1 names: an 80-character wire and an empty one are Wire" );
	const char *badP[5] = { "tf_loadout_names", "1", wire, "Default", "TMP ACOG" };
	r = ParseRequest( 5, badP );
	Check( r.bad == Bad::None && !r.names.name[0][0] && r.why[0] == VariantName::Reserved && !strcmp( r.names.name[1], "TMP ACOG" ) && r.why[1] == VariantName::Ok, "P15db.1 names: a bad primary name is cleared with its reason while the secondary stays" );
	const char *noAtt[5] = { "tf_loadout_names", "1", "6,m4a1,tmp,knife,,,,,,000000000000,a0", "Long range", "Fast" };
	r = ParseRequest( 5, noAtt );
	Check( !strcmp( r.names.name[0], "Long range" ) && !r.names.name[1][0] && r.noAttachment[1] && !r.noAttachment[0], "P15db.1 names: a name on a slot with no attachment is cleared" );
	const char *v3[5] = { "tf_loadout_names", "1", "3,m4a1,tmp,knife,,,,,", "Long range", "" };
	r = ParseRequest( 5, v3 );
	Check( !r.names.name[0][0] && r.noAttachment[0], "P15db.1 names: a name on a wire with no attachment at all is cleared" );
	const char *tl[5] = { "tf_loadout_names", "1", wire, "abcdefghijklmnopqrstuvwxy", "" };
	Check( ParseRequest( 5, tl ).why[0] == VariantName::TooLong, "P15db.1 names: an over-long name is cleared" );
	// Format then ParseRequest: the quoted text splits back into the same five arguments
	Names n;
	snprintf( n.name[0], sizeof( n.name[0] ), "Long range" );
	snprintf( n.name[1], sizeof( n.name[1] ), "TMP ACOG" );
	char text[200];
	const bool fit = Format( text, sizeof( text ), wire, n );
	std::string parts[5];
	int np = 0;
	for( const char *c = text; *c && np < 5; )
	{
		while( *c == ' ' ) c++;
		if( *c == '"' ) { c++; while( *c && *c != '"' ) parts[np] += *c++; if( *c ) c++; np++; }
		else { while( *c && *c != ' ' ) parts[np] += *c++; np++; }
	}
	const char *av[5] = { parts[0].c_str(), parts[1].c_str(), parts[2].c_str(), parts[3].c_str(), parts[4].c_str() };
	r = ParseRequest( 5, av );
	Check( fit && np == 5 && r.bad == Bad::None && !strcmp( r.names.name[0], "Long range" ) && !strcmp( r.names.name[1], "TMP ACOG" ) && !strcmp( r.wire, wire ), "P15db.1 names: Format then ParseRequest round trip" );
	char tiny[20];
	Check( !Format( tiny, sizeof( tiny ), wire, n ) && !Format( nullptr, 10, wire, n ), "P15db.1 names: Format refuses a buffer that is too small" );
	Check( strlen( text ) + 1 <= 153 + 1, "P15db.1 names: the command is within the 153 characters of the design" );
	// the table
	Table t;
	Names a;
	snprintf( a.name[0], sizeof( a.name[0] ), "A" );
	char w[kMaxWireLength + 1];
	for( int i = 0; i < 9; i++ )
	{
		snprintf( w, sizeof( w ), "6,wire%d", i );
		t.Put( w, a );
	}
	Check( t.Count() == kMaxNameSets && !t.Find( "6,wire0" ) && t.Find( "6,wire1" ) && t.Find( "6,wire8" ), "P15db.1 names: a 9th wire drops the oldest" );
	Names b;
	snprintf( b.name[0], sizeof( b.name[0] ), "B" );
	t.Put( "6,wire1", b );
	Check( t.Count() == kMaxNameSets && !strcmp( t.Find( "6,wire1" )->name[0], "B" ) && t.Find( "6,wire2" ) && t.Find( "6,wire8" ), "P15db.1 names: the same wire replaces its pair and moves first, nothing else drops" );
	for( int i = 9; i < 16; i++ )
	{
		snprintf( w, sizeof( w ), "6,wire%d", i );
		t.Put( w, a );
	}
	Check( !t.Find( "unknown" ) && !t.Find( nullptr ), "P15db.1 names: Find of an unknown wire is null" );
	t.Clear();
	Check( t.Count() == 0 && !t.Find( "6,wire15" ) && AnyName( a ) && !AnyName( Names()), "P15db.1 names: Clear" );
}

// P15db.4: the codes the server sends (hand, back, floor, kill cam, weapon data) round-trip for every gun and item without touching the value they share a field with
void TestAttachNetCodes( void )
{
	using wa::ItemId;
	bool pack = true;
	for( int h = 0; h <= 3; h++ )
		for( int b = 0; b <= 3; b++ )
		{
			const int p = tf_attach_net::PackPlayer( (ItemId)h, (ItemId)b );
			pack = pack && p >= 0 && p < ( 1 << tf_attach_net::kPlayerBits ) && (int)tf_attach_net::HandOf( p ) == h && (int)tf_attach_net::BackOf( p ) == b;
		}
	Check( pack, "P15db.4 net: PackPlayer / HandOf / BackOf round-trip for every pair of codes 0..3 and fit the 4 bits" );
	Check( tf_attach_net::PackPlayer( (ItemId)4, (ItemId)9 ) == 0 && tf_attach_net::HandOf( 99 ) == tf_attach_net::HandOf( 99 & 3 ), "P15db.4 net: a code above 3 counts as none" );
	bool tags = true, shared = true;
	for( int id = 1; id <= tf_ground_weapon::kMaxId; id++ )
		for( int item = 0; item <= 3; item++ )
		{
			const int tag = tf_ground_weapon::MakeTag( id, (ItemId)item );
			tags = tags && tf_ground_weapon::IsTag( tag ) && tf_ground_weapon::TagWeaponId( tag ) == id && ( tag & tf_ground_weapon::kTagBit ) && (int)tf_ground_weapon::TagScopeItem( tag ) == item
				&& tag < ( 1 << tf_ground_weapon::kMinIuser2Bits );
			shared = shared && tf_ground_weapon::MakeTag( id ) == ( tf_ground_weapon::kTagBit | id );	// the old one-argument call keeps its value
		}
	Check( tags, "P15db.4 net: the floor tag carries the item for every id 1..63 x every item, the id and the tag bit unchanged, below 2^14" );
	Check( shared && tf_ground_weapon::MakeTag( 0, wa::ItemId::Acog ) == 0 && tf_ground_weapon::MakeTag( 64, wa::ItemId::Acog ) == 0 && tf_ground_weapon::TagScopeItem( 0 ) == wa::ItemId::None
		&& tf_ground_weapon::TagScopeItem( 0x40 ) == wa::ItemId::None, "P15db.4 net: MakeTag( id ) keeps its value; an out of range id and a value with no tag have no item" );
	bool kc = true;
	for( int id = 0; id <= 63; id++ )
		for( int item = 0; item <= 3; item++ )
		{
			int wid = -1;
			ItemId hand = ItemId::None;
			tf_attach_net::UnpackWeaponByte( tf_attach_net::PackWeaponByte( id, (ItemId)item ), wid, hand );
			kc = kc && wid == id && (int)hand == item && tf_attach_net::PackWeaponByte( id, (ItemId)item ) <= 255;
		}
	Check( kc, "P15db.4 net: the kill cam weapon byte carries the id 0..63 and the item for every pair" );
	Check( tf_attach_net::FromWeaponData( tf_attach_net::WeaponDataValue( ItemId::Acog )) == ItemId::Acog && tf_attach_net::FromWeaponData( 0.0f ) == ItemId::None
		&& tf_attach_net::FromWeaponData( -1.0f ) == ItemId::None && tf_attach_net::FromWeaponData( 99.0f ) == ItemId::None && tf_attach_net::FromWeaponData( nanf( "" ) ) == ItemId::None
		&& tf_attach_net::FromWeaponData( 0.99f ) == ItemId::Acog, "P15db.4 net: the weapon data value round-trips; NaN, negative and 99 are none" );
	// the kill cam sample on the wire: the weapon id and the item of every sample survive, the other fields are untouched
	std::vector<tf_killcam::Sample> in( 3 ), out;
	for( int i = 0; i < 3; i++ )
	{
		memset( &in[i], 0, sizeof( in[i] ));
		in[i].time = 0.1f * i;
		in[i].weaponId = (unsigned char)( 30 + i );
		in[i].attach = (unsigned char)( i );
		in[i].fov = (unsigned char)( 40 + i );
		in[i].alive = true;
	}
	unsigned char buf[1200];
	int written = 0;
	const int len = tf_killcam::EncodeTrackChunk( 5, in.data(), 3, 0.0f, buf, sizeof( buf ), written );
	int slot = 0;
	const bool dec = len > 0 && tf_killcam::DecodeTrackChunk( buf, len, 0.0f, slot, out );
	bool same = dec && out.size() == 3;
	for( int i = 0; same && i < 3; i++ )
		same = out[i].weaponId == 30 + i && out[i].attach == i && out[i].fov == 40 + i && out[i].alive;
	Check( same, "P15db.4 net: a kill cam sample keeps its weapon id and its item over the wire (the sample stays the same length)" );
}

bool FieldIs( const std::vector<uint8_t> &buf, const char *st, const char *field, int minBits, int maxBits, float multiplier, bool floatField )
{
	const tf_net_models::FieldInfo f = tf_net_models::FindField( (const char *)buf.data(), buf.size(), st, field );
	const bool okStatus = f.status == tf_net_models::FieldStatus::Ok || ( floatField && f.status == tf_net_models::FieldStatus::NotInteger );
	return okStatus && f.bits >= minBits && f.bits <= maxBits && !f.isSigned && ( multiplier == 0.0f || f.multiplier == multiplier );
}

void TestAttachDeltaFields( void )
{
	std::vector<uint8_t> buf;
	if( !fs::LoadFileToBuffer( "delta.lst", buf ) || buf.empty())
	{
		gEngfuncs.Con_Printf( "SKIP P15db.4 delta: delta.lst is not readable\n" );
		return;
	}
	Check( FieldIs( buf, "entity_state_player_t", "iuser4", tf_attach_net::kPlayerBits, tf_attach_net::kPlayerBits, 0.0f, false ), "P15db.4 delta: entity_state_player_t.iuser4 is an unsigned integer of 4 bits" );
	Check( FieldIs( buf, "weapon_data_t", "m_fAimedDamage", 2, 32, 1.0f, true ), "P15db.4 delta: weapon_data_t.m_fAimedDamage is a float of at least 2 bits with multiplier 1.0" );
	const tf_net_models::FieldInfo tag = tf_net_models::FindField( (const char *)buf.data(), buf.size(), "entity_state_t", "iuser2" );
	Check( tag.bits >= tf_ground_weapon::kMinIuser2Bits, "P15db.4 delta: entity_state_t.iuser2 still holds the floor tag (14 bits or more)" );
	const tf_net_models::FieldInfo pc = tf_net_models::FindField( (const char *)buf.data(), buf.size(), "entity_state_player_t", "playerclass" );
	Check( pc.status == tf_net_models::FieldStatus::Ok && pc.bits == 8, "P15db.4 delta: playerclass is still 8 bits (the back weapon id and the pose bits are not touched)" );
}

bool NearF0( float a, float b ) { return fabsf( a - b ) <= 0.001f; }

bool HasBone( const std::vector<uint8_t> &buf, const char *name )
{
	if( buf.size() < sizeof( studiohdr_t )) return false;
	const studiohdr_t *h = (const studiohdr_t *)buf.data();
	if( h->ident != 0x54534449 /* IDST */ || h->boneindex <= 0 || h->numbones <= 0 || (size_t)h->boneindex + h->numbones * sizeof( mstudiobone_t ) > buf.size()) return false;
	const mstudiobone_t *b = (const mstudiobone_t *)( buf.data() + h->boneindex );
	for( int i = 0; i < h->numbones; i++ )
		if( !Q_stricmp( b[i].name, name )) return true;
	return false;
}

void TestAttachModelsInstalled( void )
{
	const wa::Item *it = wa::FindItem( wa::ItemId::Acog );
	std::vector<uint8_t> buf;
	if( !it || !fs::LoadFileToBuffer( it->playerModel, buf ) || buf.empty())
	{
		gEngfuncs.Con_Printf( "SKIP P15db.4 models: %s is not installed (scripts\\import-dev-assets.bat)\n", it ? it->playerModel : "?" );
		return;
	}
	Check( HasBone( buf, it->mountBone ), "P15db.4 models: models/weapons/acog/p_acog.mdl has the scope_mount bone" );
	std::vector<uint8_t> v;
	Check( fs::LoadFileToBuffer( it->viewModel, v ) && HasBone( v, it->mountBone ), "P15db.4 models: models/weapons/acog/v_acog.mdl has the scope_mount bone" );
	const wa::Item *x8 = wa::FindItem( wa::ItemId::Scope8x );
	std::vector<uint8_t> x8v, x8p;
	Check( x8 && fs::LoadFileToBuffer( x8->viewModel, x8v ) && HasBone( x8v, x8->mountBone ) && fs::LoadFileToBuffer( x8->playerModel, x8p ) && HasBone( x8p, x8->mountBone ),
		"P15de.1 models: models/weapons/8x_scope/v_8x_scope.mdl and p_8x_scope.mdl are installed and have the scope_mount bone" );
	const wa::Item *x16 = wa::FindItem( wa::ItemId::Scope16x );
	std::vector<uint8_t> x16v, x16p;
	Check( x16 && fs::LoadFileToBuffer( x16->viewModel, x16v ) && HasBone( x16v, x16->mountBone ) && fs::LoadFileToBuffer( x16->playerModel, x16p ) && HasBone( x16p, x16->mountBone ),
		"P15df.1 models: models/weapons/16x_scope/v_16x_scope.mdl and p_16x_scope.mdl are installed and have the scope_mount bone" );
	int ids[32];
	const int n = wa::ScopeItemWeaponIds( ids, 32 );
	bool all = n == 11;
	for( int i = 0; i < n; i++ )
	{
		const tf_weapon_registry::WeaponEntry *w = tf_weapon_registry::FindById( ids[i] );
		if( !w ) { all = false; continue; }
		char pm[128], vm[128];
		snprintf( pm, sizeof( pm ), "%s", w->playerModel );
		snprintf( vm, sizeof( vm ), "%s", w->playerModel );
		char *slash = strrchr( vm, '/' );
		if( slash ) slash[1] = 'v';
		std::vector<uint8_t> a, b;
		const bool okP = fs::LoadFileToBuffer( pm, a ) && HasBone( a, it->mountBone );
		const bool okV = fs::LoadFileToBuffer( vm, b ) && HasBone( b, it->mountBone );
		if( !okP || !okV ) gEngfuncs.Con_Printf( "  P15db.4 models: %s p_=%d v_=%d\n", w->classname, okP ? 1 : 0, okV ? 1 : 0 );
		all = all && okP && okV;
	}
	Check( all, "P15db.4 / P15de.1 models: each of the eleven guns' installed v_ and p_ models has the scope_mount bone" );
	std::vector<uint8_t> old;
	Check( !fs::LoadFileToBuffer( "models/weapons/attachments/p_acog.mdl", old ) && !fs::LoadFileToBuffer( "models/weapons/attachments/acog.mdl", old ), "P15db.4 models: the hand-copied models/weapons/attachments/ folder is gone" );
}

void TestAttachMountRows( void )
{
	int n = 0, withRow = 0, strays = 0;
	bool six = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &w = tf_weapon_registry::At( i );
		std::vector<uint8_t> buf;
		if( !fs::LoadFileToBuffer( ( std::string( "data/weapons/" ) + w.classname + ".json" ).c_str(), buf )) continue;
		n++;
		tf_weapon_data::MountsData m;
		const tf_weapon_data::ParseResult r = tf_weapon_data::ParseMounts( (const char *)buf.data(), buf.size(), w.classname, m );
		if( !r.ok ) { gEngfuncs.Con_Printf( "  P15db.4 mounts: %s: %s\n", w.classname, r.error ); six = false; continue; }
		const bool takes = wa::TakesAny( w.classname );
		if( m.hasScope ) withRow++;
		for( int c = 1; c < tf_weapon_data::kMountItems; c++ )
		{
			const bool wants = wa::Supports( w.classname, (wa::ItemId)c ) && wa::FindItem( (wa::ItemId)c );
			const tf_weapon_data::MountItemRows &ir = m.item[c];
			if( wants && !( ir.has && ir.hasView && ir.hasPlayer )) { six = false; gEngfuncs.Con_Printf( "  P15de.1 mounts: %s has no full mounts.scope.%s row\n", w.classname, wa::ItemName( (wa::ItemId)c )); }
			if( !wants && ir.has ) strays++;
		}
		if( !takes && m.hasScope ) strays++;
	}
	if( n == 0 )
	{
		gEngfuncs.Con_Printf( "SKIP P15db.4 mounts: no data/weapons file is readable\n" );
		return;
	}
	Check( six && withRow == 11, "P15db.4 / P15de.1 / P15df mounts: the eleven scope guns have a mounts.scope.acog, 8x and 16x row, each with a view and a player row" );
	Check( strays == 0, "P15db.4 mounts: no other weapon data file has a mounts row" );
	tf_weapon_data::MountsData m;
	const char *none = "{ \"version\": 1, \"class\": \"weapon_x\" }";
	const tf_weapon_data::ParseResult r0 = tf_weapon_data::ParseMounts( none, strlen( none ), "weapon_x", m );
	Check( r0.ok && !m.hasScope && !m.item[1].has && !m.item[1].hasView && m.item[1].view.origin[0] == 0.0f, "P15db.4 mounts: a file without the row is zero (the ACOG exactly on the bone)" );
	const char *good = "{ \"version\": 1, \"class\": \"weapon_x\", \"mounts\": { \"scope\": { \"view\": { \"origin\": [1, 2, 3], \"angles\": [4, 5, 6] }, \"player\": { \"origin\": [-1, -2, -3], \"angles\": [0, 90, 0] } } } }";
	const tf_weapon_data::ParseResult r1 = tf_weapon_data::ParseMounts( good, strlen( good ), "weapon_x", m );
	const tf_weapon_data::MountItemRows &ga = m.item[(int)wa::ItemId::Acog];
	Check( r1.ok && m.hasScope && ga.has && ga.hasView && ga.hasPlayer && ga.view.origin[2] == 3.0f && ga.player.angles[1] == 90.0f && ga.player.origin[0] == -1.0f && ga.view.scale == 1.0f && !m.item[2].has,
		"P15db.4 / P15de.1 mounts: a P15db-form row parses as the ACOG's (scale 1), no 8x row" );
	const char *both = "{ \"version\": 1, \"class\": \"weapon_x\", \"mounts\": { \"scope\": { \"acog\": { \"view\": { \"origin\": [0, 0, 0.4], \"angles\": [0, 0, 0], \"scale\": 2.2 }, \"player\": { \"origin\": [0, 0, 0], \"angles\": [0, 0, 0] } }, \"8x\": { \"view\": { \"origin\": [0, -0.1, -0.2], \"angles\": [0, 0, 0], \"scale\": 0.5 }, \"player\": { \"origin\": [0, -0.1, -0.2], \"angles\": [0, 0, 0], \"scale\": 0.925 } } } } }";
	const tf_weapon_data::ParseResult r2 = tf_weapon_data::ParseMounts( both, strlen( both ), "weapon_x", m );
	const tf_weapon_data::MountItemRows &ba = m.item[(int)wa::ItemId::Acog], &b8 = m.item[(int)wa::ItemId::Scope8x];
	Check( r2.ok && ba.has && b8.has && NearF0( ba.view.scale, 2.2f ) && ba.player.scale == 1.0f && NearF0( ba.view.origin[2], 0.4f ) && NearF0( b8.view.scale, 0.5f ) && NearF0( b8.player.scale, 0.925f ) && NearF0( b8.player.origin[1], -0.1f ),
		"P15de.1 mounts: the per-optic form parses both optics with their scales (a row without scale is 1)" );
	const char *badScale = "{ \"version\": 1, \"class\": \"weapon_x\", \"mounts\": { \"scope\": { \"8x\": { \"view\": { \"origin\": [0, 0, 0], \"angles\": [0, 0, 0], \"scale\": 0 } } } } }";
	const char *badItem = "{ \"version\": 1, \"class\": \"weapon_x\", \"mounts\": { \"scope\": { \"red-dot\": { \"view\": { \"origin\": [0, 0, 0], \"angles\": [0, 0, 0] } } } } }";
	Check( !tf_weapon_data::ParseMounts( badScale, strlen( badScale ), "weapon_x", m ).ok && !tf_weapon_data::ParseMounts( badItem, strlen( badItem ), "weapon_x", m ).ok,
		"P15de.1 mounts: a scale out of 0.05..4 and an unknown optic are refused with the reason" );
	const char *bad = "{ \"version\": 1, \"class\": \"weapon_x\", \"mounts\": { \"scope\": { \"view\": { \"origin\": [1, 2], \"angles\": [4, 5, 6] } } } }";
	Check( !tf_weapon_data::ParseMounts( bad, strlen( bad ), "weapon_x", m ).ok && !tf_weapon_data::ParseMounts( good, strlen( good ), "weapon_y", m ).ok, "P15db.4 mounts: a malformed row and a wrong class are refused" );
	int ids[32];
	const int ns = wa::ScopeItemWeaponIds( ids, 32 );
	bool loaded = ns == 11 && tf_attach_fit::RowCount() == 33;
	for( int i = 0; i < ns; i++ ) loaded = loaded && tf_attach_fit::HasRow( ids[i], wa::ItemId::Acog ) && tf_attach_fit::HasRow( ids[i], wa::ItemId::Scope8x ) && tf_attach_fit::HasRow( ids[i], wa::ItemId::Scope16x );
	const tf_attach_fit::Row *aug8 = tf_attach_fit::RowFor( WEAPON_AUGA3, wa::ItemId::Scope8x );
	Check( loaded && aug8 && aug8->viewScale > 0.3f && aug8->viewScale < 0.7f, "P15db.4 / P15de.1 mounts: the client loaded a fit row for each of the eleven guns and each optic (33); the AUG A3's 8x is scaled down (about 0.5)" );
}

void TestAttachViewItem( void )
{
	using wa::ItemId;
	tf_attach_client::NoteServer( 1 );
	tf_attach_client::NotePredicted( ItemId::None );
	const ItemId predicted = tf_attach_client::ViewItem();
	tf_attach_client::NotePredicted( ItemId::Acog );
	const ItemId predictedAcog = tf_attach_client::ViewItem();
	tf_attach_client::NoteServer( 0 );
	tf_attach_client::NotePredicted( ItemId::None );
	Check( predicted == ItemId::None && predictedAcog == ItemId::Acog, "P15db.4 view: the predicted weapon's item wins over the server's own view for a live player (a predicted switch shows or hides the ACOG at once)" );
	Check( tf_attach_client::WeaponIdForModel( nullptr, false ) == 0, "P15db.4 view: no model, no gun id" );
}

// ---- P15db.5: the ACOG in play ----
int g_six[32];
int SixIds( void ) { return wa::ScopeItemWeaponIds( g_six, 32 ); }

bool NearF( float a, float b, float eps = 0.001f ) { return fabsf( a - b ) <= eps; }

void TestAcogScopeRow( void )
{
	using wa::ItemId;
	bool same = true, none = true, modes = true;
	const int nSix = SixIds();
	for( int k = 0; k < nSix; k++ )
	{
		const int id = g_six[k];
		same = same && tf_scope::ScopeFor( id, ItemId::Acog ) == tf_scope::ItemScope( ItemId::Acog ) && tf_scope::ScopeFor( id, ItemId::Acog ) != nullptr
			&& tf_scope::ScopeFor( id, ItemId::Scope8x ) == tf_scope::ItemScope( ItemId::Scope8x ) && tf_scope::ScopeFor( id, ItemId::Scope8x ) != nullptr
			&& tf_scope::ScopeFor( id, ItemId::Scope16x ) == tf_scope::ItemScope( ItemId::Scope16x ) && tf_scope::ScopeFor( id, ItemId::Scope16x ) != nullptr;
		none = none && tf_scope::ScopeFor( id, ItemId::None ) == nullptr;
		for( int zoomed = 0; zoomed < 2; zoomed++ )
			for( int held = 0; held < 2; held++ )
				modes = modes && tf_scope::AccuracyModeFor( id, ItemId::Acog, held != 0, zoomed != 0 ) == tf_scope::AccuracyMode( id, held != 0, zoomed != 0 )
					&& tf_scope::AccuracyModeFor( id, ItemId::Scope8x, held != 0, zoomed != 0 ) == tf_scope::AccuracyMode( id, held != 0, zoomed != 0 )
					&& tf_scope::AccuracyModeFor( id, ItemId::Scope16x, held != 0, zoomed != 0 ) == tf_scope::AccuracyMode( id, held != 0, zoomed != 0 );
	}
	Check( same, "P15db.5 / P15de.1 scope row: the ACOG and the 8x give each of the eleven guns the optic's own row (the same row on every gun)" );
	Check( none, "P15db.5 / P15de.1 scope row: a plain gun of the eleven has no scope row (the right button does nothing)" );
	Check( tf_scope::ScopeFor( WEAPON_AR10, ItemId::Acog ) == tf_scope::ItemScope( ItemId::Acog ) && tf_scope::GetScope( WEAPON_AR10 ) == nullptr && tf_scope::GetScope( WEAPON_AWP ) == nullptr && tf_scope::GetScope( WEAPON_AUGA3 ) == nullptr && tf_scope::GetScope( WEAPON_SCOUT ) == nullptr,
		"P15dd.3 / P15de.1 scope row: no scope gun has a row of its own (the AR-10 lost it in P15df.2): the optic's row is the scope" );
	Check( modes, "P15db.5 / P15de.1 scope row: the accuracy tier of an optic gun is today's rule whatever the optic (the AWP and the Scout follow the zoom, the others the firing mode)" );
}

void TestAcogZoomToggle( void )
{
	typedef CWeaponPredictingContext::PlayerState State;
	State sa = State();
	sa.runfuncs = false;
	sa.time = 0.0;
	CM4A1WeaponContext acog( std::make_unique<CClientWeaponLayerImpl>( sa ));
	State sb = State();
	sb.runfuncs = false;
	sb.time = 0.0;
	CAugA3WeaponContext aug( std::make_unique<CClientWeaponLayerImpl>( sb ));
	wa::Mounted m;
	m.item[0] = wa::ItemId::Acog;
	acog.SetAttachments( m );
	aug.SetAttachments( m );	// P15de.1: the AUG A3 zooms through its ACOG
	acog.m_flNextSecondaryAttack = 0.0f;
	aug.m_flNextSecondaryAttack = 0.0f;
	acog.SecondaryAttack();
	aug.SecondaryAttack();
	const bool on = sa.fov == 55.0f && sb.fov == sa.fov && acog.IsMountZoomed() && NearF( acog.m_flNextSecondaryAttack, tf_scope::kToggleDelay ) && NearF( acog.m_flNextSecondaryAttack, aug.m_flNextSecondaryAttack );
	acog.SecondaryAttack();
	aug.SecondaryAttack();
	Check( on && sa.fov == 0.0f && sb.fov == 0.0f && !acog.IsMountZoomed(), "P15db.5 zoom: the ACOG M4A1's right button toggles FOV 0 -> 55 -> 0 and the next secondary +0.3, step for step as the AUG A3's" );
	sa.fov = 55.0f;
	acog.m_iClip = 30;
	acog.PrimaryAttack();
	Check( sa.fov == 55.0f && acog.m_iKickDirection >= 0 && acog.IsAimingScoped(), "P15db.5 zoom: a shot keeps the zoom (and the shouldered pose)" );
	acog.m_iClip = 20;
	acog.m_iPrimaryAmmoType = 0;
	sa.ammo[0] = 90;
	acog.Reload();
	Check( sa.fov == 0.0f && acog.m_fInReload, "P15db.5 zoom: a reload start drops it" );
	sa.fov = 55.0f;
	acog.OnHolsterStart();
	Check( sa.fov == 0.0f, "P15db.5 zoom: a holster start drops it" );
	sa.fov = 55.0f;
	acog.Holster();
	Check( sa.fov == 0.0f, "P15db.5 zoom: a holster (switch, drop, death) drops it" );
	State sp = State();
	sp.runfuncs = false;
	sp.time = 0.0;
	CM4A1WeaponContext plain( std::make_unique<CClientWeaponLayerImpl>( sp ));
	plain.m_flNextSecondaryAttack = 0.0f;
	plain.SecondaryAttack();
	Check( sp.fov == 0.0f && !plain.IsMountZoomed() && !plain.IsAimingScoped() && plain.m_flNextSecondaryAttack == 0.0f, "P15db.5 zoom (AC2): a plain M4A1's right button does nothing" );
}

// P15df.1: the 16x cycles FOV 40, 20, off on the right button (an M4A1 with the mounted path, an AUG A3 with the scoped-weapon path)
void Test16xCycle( void )
{
	typedef CWeaponPredictingContext::PlayerState State;
	State sa = State();
	sa.runfuncs = false;
	sa.time = 0.0;
	CM4A1WeaponContext m4( std::make_unique<CClientWeaponLayerImpl>( sa ));
	State sb = State();
	sb.runfuncs = false;
	sb.time = 0.0;
	CAugA3WeaponContext aug( std::make_unique<CClientWeaponLayerImpl>( sb ));
	wa::Mounted m;
	m.item[0] = wa::ItemId::Scope16x;
	m4.SetAttachments( m );
	aug.SetAttachments( m );
	float seqA[4], seqB[4];
	for( int i = 0; i < 4; i++ )
	{
		m4.m_flNextSecondaryAttack = 0.0f;
		aug.m_flNextSecondaryAttack = 0.0f;
		m4.SecondaryAttack();
		aug.SecondaryAttack();
		seqA[i] = sa.fov;
		seqB[i] = sb.fov;
	}
	Check( seqA[0] == 40.0f && seqA[1] == 20.0f && seqA[2] == 0.0f && seqA[3] == 40.0f && seqB[0] == 40.0f && seqB[1] == 20.0f && seqB[2] == 0.0f && seqB[3] == 40.0f,
		"P15df.1 zoom: the 16x right button cycles FOV 0 -> 40 -> 20 -> 0 -> 40 on the mounted path (M4A1) and the scoped-weapon path (AUG A3)" );
	sa.fov = 20.0f;
	m4.m_iClip = 30;
	m4.PrimaryAttack();
	Check( sa.fov == 20.0f && m4.IsAimingScoped(), "P15df.1 zoom: a shot at level 2 keeps FOV 20" );
	m4.m_iClip = 20;
	m4.m_iPrimaryAmmoType = 0;
	sa.ammo[0] = 90;
	m4.Reload();
	Check( sa.fov == 0.0f, "P15df.1 zoom: a reload from level 2 gives FOV 0" );
}

void TestAcogWeight( void )
{
	typedef CWeaponPredictingContext::PlayerState State;
	State sa = State();
	sa.runfuncs = false;
	sa.time = 0.0;
	CM4A1WeaponContext acog( std::make_unique<CClientWeaponLayerImpl>( sa ));
	State sp = State();
	sp.runfuncs = false;
	sp.time = 0.0;
	CM4A1WeaponContext plain( std::make_unique<CClientWeaponLayerImpl>( sp ));
	wa::Mounted m;
	m.item[0] = wa::ItemId::Acog;
	acog.SetAttachments( m );
	const float plainPen = tf_speed::PenaltyFromWeight( M4A1_WEIGHT_KG );
	const float acogPen = tf_speed::PenaltyFromWeight( M4A1_WEIGHT_KG + 0.45f );
	Check( NearF( plain.GetSpeedPenalty(), plainPen ) && NearF( acog.GetSpeedPenalty(), acogPen ), "P15db.5 weight: an ACOG M4A1 slows by the weight 3.4 + 0.45 kg, a plain one by 3.4 kg" );
	Check( NearF( acog.GetSpeedPenalty() - plain.GetSpeedPenalty(), tf_speed::PenaltyFromWeight( 0.45f )) && acog.GetSpeedPenalty() - plain.GetSpeedPenalty() > 1.0f, "P15db.5 weight: the ACOG costs about 1.35 u/s" );
	sa.fov = 55.0f;
	State sb = State();
	sb.runfuncs = false;
	sb.time = 0.0;
	CAugA3WeaponContext aug( std::make_unique<CClientWeaponLayerImpl>( sb ));
	aug.SetAttachments( m );	// P15de.1: zoomed through its ACOG
	sb.fov = 55.0f;
	const float acogTop = tf_speed::SpeedFromPenalty( acogPen );
	Check( NearF( tf_speed::SpeedFromPenalty( acog.GetSpeedPenalty()), tf_speed::ZoomedSpeed( acogTop ), 0.01f ) && acog.SlowsAsZoomed() && !plain.SlowsAsZoomed(),
		"P15dd.2: zoomed, an ACOG gun runs at 0.85 x its unzoomed speed (ACOG weight included), like the AUG A3" );
	const float augTop = tf_speed::SpeedFromPenalty( tf_speed::PenaltyFromWeight( AUGA3_WEIGHT_KG + 0.45f ));	// P15de.1: with its ACOG
	Check( aug.SlowsAsZoomed() && NearF( tf_speed::SpeedFromPenalty( aug.GetSpeedPenalty()), tf_speed::ZoomedSpeed( augTop ), 0.01f ), "P15dd.2: the zoomed AUG A3 follows the same rule" );
}

// P15dd.2: a live context, unzoomed (fov 0) and zoomed (fov 55 / 40 / ...): the speed through GetSpeedPenalty against the rule and the AC2 table
template<class W> void CheckZoomSpeed( const char *name, float weightKg, float zoomedExpected, bool acog, float fov, float &slowestZoomed, wa::ItemId optic = wa::ItemId::Acog )
{
	typedef CWeaponPredictingContext::PlayerState State;
	State st = State();
	st.runfuncs = false;
	st.time = 0.0;
	W w( std::make_unique<CClientWeaponLayerImpl>( st ));
	if( acog )
	{
		wa::Mounted m;
		m.item[0] = optic;
		w.SetAttachments( m );
	}
	const float kg = weightKg + ( acog ? wa::FindItem( optic )->weightKg : 0.0f );
	const float top = tf_speed::SpeedFromPenalty( tf_speed::PenaltyFromWeight( kg ));
	const float unzoomed = tf_speed::SpeedFromPenalty( w.GetSpeedPenalty());
	st.fov = fov;
	const float zoomed = tf_speed::SpeedFromPenalty( w.GetSpeedPenalty());
	char line[160];
	snprintf( line, sizeof( line ), "P15dd.2 %s: unzoomed %.1f (weight only), zoomed %.1f = 0.85 x (table %.1f)", name, unzoomed, zoomed, zoomedExpected );
	Check( NearF( unzoomed, top, 0.01f ) && NearF( zoomed, tf_speed::ZoomedSpeed( top ), 0.01f ) && NearF( zoomed, zoomedExpected, 0.2f ) && zoomed >= tf_speed::kMinMaxSpeed, line );
	if( zoomed < slowestZoomed )
		slowestZoomed = zoomed;
}

void TestZoomedSpeedLive( void )
{
	float slowest = 1000.0f;
	CheckZoomSpeed<CScoutWeaponContext>( "Scout + 8x", SCOUT_WEIGHT_KG, 113.9f, true, 40.0f, slowest, wa::ItemId::Scope8x );	// P15de.1: 3.3 + 0.3 kg = today's Scout
	CheckZoomSpeed<CScoutWeaponContext>( "Scout + ACOG", SCOUT_WEIGHT_KG, 113.4f, true, 55.0f, slowest );
	CheckZoomSpeed<CAugA3WeaponContext>( "AUG A3 + 8x", AUGA3_WEIGHT_KG, 111.7f, true, 40.0f, slowest, wa::ItemId::Scope8x );
	CheckZoomSpeed<CAR10WeaponContext>( "AR-10 + 16x", AR10_WEIGHT_KG, 111.0f, true, 40.0f, slowest, wa::ItemId::Scope16x );	// P15df.2: 3.9 + 0.6 kg = today's AR-10
	CheckZoomSpeed<CDragunovWeaponContext>( "Dragunov + 16x", DRAGUNOV_WEIGHT_KG, 110.4f, true, 40.0f, slowest, wa::ItemId::Scope16x );	// P15df.3: 4.1 + 0.6 kg = today's Dragunov
	CheckZoomSpeed<CAugA3WeaponContext>( "AUG A3 + ACOG", AUGA3_WEIGHT_KG, 111.2f, true, 55.0f, slowest );
	CheckZoomSpeed<CAWPWeaponContext>( "AWP + ACOG", AWP_WEIGHT_KG, 103.2f, true, 55.0f, slowest );	// P15dd.3: the AWP has no scope of its own
	CheckZoomSpeed<CAWPWeaponContext>( "AWP + 16x (level 2)", AWP_WEIGHT_KG, 102.8f, true, 20.0f, slowest, wa::ItemId::Scope16x );	// P15df.1: the slowest zoomed run, 7.1 kg
	CheckZoomSpeed<CM4A1WeaponContext>( "M4A1 + ACOG", M4A1_WEIGHT_KG, 113.1f, true, 55.0f, slowest );
	CheckZoomSpeed<CMP5WeaponContext>( "MP5 + ACOG", MP5_WEIGHT_KG, 113.1f, true, 55.0f, slowest );
	CheckZoomSpeed<CSG552WeaponContext>( "SG 552 + ACOG", SG552_WEIGHT_KG, 112.2f, true, 55.0f, slowest );
	CheckZoomSpeed<CGalilWeaponContext>( "Galil + ACOG", GALIL_WEIGHT_KG, 109.9f, true, 55.0f, slowest );
	CheckZoomSpeed<CMP7WeaponContext>( "MP7 + ACOG", MP7_WEIGHT_KG, 117.3f, true, 55.0f, slowest );
	CheckZoomSpeed<CTMPWeaponContext>( "TMP + ACOG", TMP_WEIGHT_KG, 118.2f, true, 55.0f, slowest );
	Check( tf_speed::kMinMaxSpeed < tf_speed::kRunThreshold && tf_speed::kRunThreshold < slowest, "P15dd.2: the run threshold 75 is between the walk 68.75 and the slowest zoomed run" );
}

float g_poolRoll = 0.0f;
float PoolRoll( void * ) { return g_poolRoll; }

void TestPoolBuild( void )
{
	g_poolRoll = 0.0f;
	const tf_variant_pool::Pool p = tf_variant_pool::BuildFromTable( PoolRoll, nullptr );
	bool named = p.variants.size() == 33;
	int nAcog = 0, n8x = 0, n16x = 0;
	for( const tf_variant_pool::Variant &v : p.variants )
	{
		named = named && ( v.name == "ACOG" || v.name == "8x" || v.name == "16x" ) && wa::Supports( v.classname.c_str(), v.attach.item[0] ) && tf_variant_pool::CountFor( p, v.classname.c_str()) == 3;
		nAcog += v.name == "ACOG" ? 1 : 0;
		n8x += v.name == "8x" ? 1 : 0;
		n16x += v.name == "16x" ? 1 : 0;
	}
	Check( named && nAcog == 11 && n8x == 11 && n16x == 11, "P15db.5 / P15de.1 / P15df pool: built from the table: 33 variants, an ACOG, an 8x and a 16x per scope gun" );
	wa::Support rows[35];
	for( int i = 0; i < 33; i++ ) rows[i] = wa::SupportAt( i );
	rows[33].classname = "weapon_ak47";
	rows[33].item = wa::ItemId::Acog;
	rows[34] = rows[0];
	const tf_variant_pool::Pool q = tf_variant_pool::Build( rows, 35, PoolRoll, nullptr );
	Check( wa::SupportCount() == 33 && q.variants.size() == 34 && tf_variant_pool::CountFor( q, "weapon_ak47" ) == 1, "P15db.5 / P15de.1 pool: a gun added to the table joins the pool; a repeated row is not doubled" );
	Check( tf_variant_pool::Build( nullptr, 0, PoolRoll, nullptr ).variants.empty() && tf_variant_pool::ListText( p ).find( "weapon_m4a1:ACOG" ) != std::string::npos, "P15db.5 pool: no rows, no variants; the log list names gun and variant" );
}

void TestPoolDraw( void )
{
	g_poolRoll = 0.0f;
	const tf_variant_pool::Pool p = tf_variant_pool::BuildFromTable( PoolRoll, nullptr );
	const int lo = tf_variant_pool::Draw( p, "weapon_aug", 0.0f ), lo2 = tf_variant_pool::Draw( p, "weapon_aug", 0.24f );
	const int mid = tf_variant_pool::Draw( p, "weapon_aug", 0.26f ), mid2 = tf_variant_pool::Draw( p, "weapon_aug", 0.49f );
	const int hi = tf_variant_pool::Draw( p, "weapon_aug", 0.51f ), hi2 = tf_variant_pool::Draw( p, "weapon_aug", 0.74f );
	const int top = tf_variant_pool::Draw( p, "weapon_aug", 0.76f ), top2 = tf_variant_pool::Draw( p, "weapon_aug", 0.99f );
	Check( lo == -1 && lo2 == -1 && mid >= 0 && mid2 == mid && hi >= 0 && hi2 == hi && top >= 0 && top2 == top && mid != hi && hi != top && p.variants[mid].name == "ACOG" && p.variants[hi].name == "8x" && p.variants[top].name == "16x" && p.variants[top].classname == "weapon_aug",
		"P15df.1 draw (R6): with three variants rolls 0.0 - 0.24 give Default, 0.26 - 0.49 the ACOG, 0.51 - 0.74 the 8x, 0.76 - 0.99 the 16x" );
	bool usp = true;
	for( int i = 0; i <= 10; i++ ) usp = usp && tf_variant_pool::Draw( p, "weapon_hkusp", i / 10.0f ) == -1;
	Check( usp && tf_variant_pool::Draw( tf_variant_pool::Pool(), "weapon_m4a1", 0.9f ) == -1, "P15db.5 draw: the HK USP is always Default; an empty pool is Default" );
	tf_variant_pool::Pool one;
	one.variants.push_back( p.variants[0] );
	Check( tf_variant_pool::Draw( one, one.variants[0].classname.c_str(), 0.9f ) == 0 && tf_variant_pool::Draw( one, "weapon_m4a1", 0.9f ) == -1 || one.variants[0].classname == "weapon_m4a1", "P15db.5 draw: a pool with one gun only still draws" );
	int acog = 0, x8 = 0, x16 = 0, n = 10000;
	unsigned seed = 12345u;
	for( int i = 0; i < n; i++ )
	{
		seed = seed * 1664525u + 1013904223u;
		const int k = tf_variant_pool::Draw( p, "weapon_mp5navy", ( seed >> 8 ) / 16777216.0f );
		if( k >= 0 && p.variants[k].name == "ACOG" ) acog++;
		if( k >= 0 && p.variants[k].name == "8x" ) x8++;
		if( k >= 0 && p.variants[k].name == "16x" ) x16++;
	}
	Check( acog > n * 23 / 100 && acog < n * 27 / 100 && x8 > n * 23 / 100 && x8 < n * 27 / 100 && x16 > n * 23 / 100 && x16 < n * 27 / 100, "P15df.1 draw: 10 000 seeded rolls give Default, the ACOG, the 8x and the 16x a quarter each (+/- 2 %)" );
}

void TestGunGameLine( void )
{
	char a[64], b[64], c[64];
	tf_gungame_rules::RollTextWithVariant( "M4A1", "ACOG", a, sizeof( a ));
	tf_gungame_rules::RollTextWithVariant( "M4A1", "", b, sizeof( b ));
	tf_gungame_rules::RollTextWithVariant( "M4A1", nullptr, c, sizeof( c ));
	Check( !strcmp( a, "New weapon: M4A1 (ACOG)" ) && !strcmp( b, "New weapon: M4A1" ) && !strcmp( c, "New weapon: M4A1" ), "P15db.5 Gun game line: 'New weapon: M4A1 (ACOG)' for a pool variant, 'New weapon: M4A1' for Default" );
	char d[64];
	tf_gungame_rules::RollTextWithVariant( "AUG A3", "8x", d, sizeof( d ));
	Check( !strcmp( d, "New weapon: AUG A3 (8x)" ), "P15de.1 Gun game line: 'New weapon: AUG A3 (8x)'" );
}

// ------------------------------------------------------------------------------------------------------------------------------------
// P15db.7: the ACOG sits on the rail top of every ACOG gun, at its one true size
// ------------------------------------------------------------------------------------------------------------------------------------
const float kNudgeOrigin = 0.3f;	// a fit row is only a nudge: at most 0.3 u per axis
const float kNudgeAngle = 3.0f;	// and 3 degrees
const float kSeatTolerance = 0.15f;	// the gun's top under the ACOG against the ACOG's seat
const float kFootprintHalfY = 0.5f;	// |y| < 0.5 u: the centre strip of the rail under the clamp

void TestAttachRowsAreNudges( void )
{
	int ids[32];
	const int n = wa::ScopeItemWeaponIds( ids, 32 );
	bool all = n == 11;
	for( int i = 0; i < n; i++ )
	{
		const tf_attach_fit::Row *r = tf_attach_fit::RowFor( ids[i], wa::ItemId::Acog );
		const tf_weapon_registry::WeaponEntry *w = tf_weapon_registry::FindById( ids[i] );
		if( !r ) { all = false; continue; }
		if( r->viewScale != 1.0f || r->playerScale != 1.0f ) continue;	// P15de.1: a true-size ACOG on a gun of another scale (the Scout) is raised to its rail top by the row
		bool ok = true;
		for( int k = 0; k < 3; k++ )
		{
			ok = ok && fabsf( r->viewOrigin[k] ) <= kNudgeOrigin + 1e-4f && fabsf( r->playerOrigin[k] ) <= kNudgeOrigin + 1e-4f;
			ok = ok && fabsf( r->viewAngles[k] ) <= kNudgeAngle + 1e-4f && fabsf( r->playerAngles[k] ) <= kNudgeAngle + 1e-4f;
		}
		if( !ok ) gEngfuncs.Con_Printf( "  P15db.7 rows: %s view z=%.2f player z=%.2f is more than a nudge (the model's scope_mount bone is in the wrong place: back to the designer)\n", w ? w->classname : "?", r->viewOrigin[2], r->playerOrigin[2] );
		all = all && ok;
	}
	Check( all, "P15db.7 rows: each ACOG fit row at scale 1 is a nudge (at most 0.3 u per axis, 3 degrees): the bone carries the seat" );
}

struct PosedModel
{
	std::vector<float> pts;		// skinned vertices in the model's own frame (specks skipped)
	matrix3x4 bone;			// the named bone's matrix (identity when absent)
	bool hasBone;
	bool ok;
};

// a model posed at sequence `idle` (else 0), frame 0, skinned the way tf_back_fit does (and the renderer: bone x poseToBone)
PosedModel PoseInstalled( const char *path, const char *boneName )
{
	PosedModel out;
	out.hasBone = false;
	out.ok = false;
	std::vector<uint8_t> probe;
	if( !fs::LoadFileToBuffer( path, probe ) || probe.empty()) return out;
	int idx = 0;
	model_t *mod = gEngfuncs.CL_LoadModel( path, &idx );
	const studiohdr_t *hdr = idx > 0 ? TF_ClientStudioHeader( idx ) : nullptr;
	if( !mod || !hdr ) return out;
	static matrix3x4 bones[MAXSTUDIOBONES];
	int seq = 0;
	const mstudioseqdesc_t *sd = (const mstudioseqdesc_t *)( (const byte *)hdr + hdr->seqindex );
	for( int s = 0; s < hdr->numseq; s++ )
		if( !Q_stricmp( sd[s].label, "idle" )) { seq = s; break; }
	if( !g_StudioRenderer.StudioPoseSequence( mod, bones, seq, 0.0f )) return out;
	static float pts[60000 * 3];
	tf_back_fit::Frame f;
	f.o = Vector( 0, 0, 0 ); f.x = Vector( 1, 0, 0 ); f.y = Vector( 0, 1, 0 ); f.z = Vector( 0, 0, 1 );
	const int n = tf_back_fit::SkinFrame( hdr, bones, f, pts, 60000, -1, nullptr, mod->poseToBone );
	if( n <= 0 ) return out;
	out.pts.assign( pts, pts + n * 3 );
	if( boneName )
	{
		const mstudiobone_t *b = (const mstudiobone_t *)( (const byte *)hdr + hdr->boneindex );
		for( int i = 0; i < hdr->numbones; i++ )
			if( !Q_stricmp( b[i].name, boneName )) { out.bone = bones[i]; out.hasBone = true; break; }
	}
	out.ok = true;
	return out;
}

// the x extent of the ACOG's own model: the footprint of its clamp along the rail
bool AcogFootprint( const char *path, float &minX, float &maxX )
{
	const PosedModel a = PoseInstalled( path, nullptr );
	if( !a.ok ) return false;
	minX = 1e30f; maxX = -1e30f;
	for( size_t i = 0; i + 2 < a.pts.size(); i += 3 )
	{
		if( a.pts[i] < minX ) minX = a.pts[i];
		if( a.pts[i] > maxX ) maxX = a.pts[i];
	}
	return maxX > minX;
}

void TestAttachSeatInstalled( void )
{
	const wa::Item *it = wa::FindItem( wa::ItemId::Acog );
	if( !it )
	{
		Check( false, "P15db.7 seat: the ACOG item row exists" );
		return;
	}
	float vMinX = 0, vMaxX = 0, pMinX = 0, pMaxX = 0;
	if( !AcogFootprint( it->viewModel, vMinX, vMaxX ) || !AcogFootprint( it->playerModel, pMinX, pMaxX ))
	{
		gEngfuncs.Con_Printf( "SKIP P15db.7 seat: the ACOG models are not installed (scripts\\import-dev-assets.bat)\n" );
		return;
	}
	int ids[32];
	const int n = wa::ScopeItemWeaponIds( ids, 32 );
	bool seated = n == 11, unit = n == 11;
	int measured = 0;
	for( int i = 0; i < n; i++ )
	{
		const tf_weapon_registry::WeaponEntry *w = tf_weapon_registry::FindById( ids[i] );
		const tf_attach_fit::Row *row = tf_attach_fit::RowFor( ids[i], wa::ItemId::Acog );
		if( !w || !row ) { seated = unit = false; continue; }
		for( int pass = 0; pass < 2; pass++ )
		{
			const bool view = pass == 0;
			char path[160];
			snprintf( path, sizeof( path ), "%s", w->playerModel );
			if( view )
			{
				char *slash = strrchr( path, '/' );
				if( slash ) slash[1] = 'v';
			}
			const PosedModel m = PoseInstalled( path, it->mountBone );
			if( !m.ok )
			{
				gEngfuncs.Con_Printf( "SKIP P15db.7 seat: %s %s is not installed\n", w->classname, view ? "v_" : "p_" );
				continue;
			}
			measured++;
			if( !m.hasBone ) { seated = unit = false; gEngfuncs.Con_Printf( "P15db.7 seat: %s %s has no %s bone\n", w->classname, view ? "v_" : "p_", it->mountBone ); continue; }
			const Vector fw = m.bone.GetForward(), rt = m.bone.GetRight(), up = m.bone.GetUp();
			const bool isUnit = fabsf( fw.Length() - 1.0f ) < 0.001f && fabsf( rt.Length() - 1.0f ) < 0.001f && fabsf( up.Length() - 1.0f ) < 0.001f
				&& fabsf( DotProduct( fw, rt )) < 0.001f && fabsf( DotProduct( fw, up )) < 0.001f && fabsf( DotProduct( rt, up )) < 0.001f;
			const float sc = view ? row->viewScale : row->playerScale;	// P15de.1: the ACOG's footprint at the row's scale
			const float minX = ( view ? vMinX : pMinX ) * sc, maxX = ( view ? vMaxX : pMaxX ) * sc;
			const float rowZ = view ? row->viewOrigin[2] : row->playerOrigin[2];
			const Vector o = m.bone.GetOrigin();
			float top = -1e30f;
			int under = 0;
			for( size_t k = 0; k + 2 < m.pts.size(); k += 3 )
			{
				const Vector d = m.bone.VectorIRotate( Vector( m.pts[k], m.pts[k + 1], m.pts[k + 2] ) - o );
				if( d.x < minX + ( view ? row->viewOrigin[0] : row->playerOrigin[0] ) || d.x > maxX + ( view ? row->viewOrigin[0] : row->playerOrigin[0] ) || fabsf( d.y ) >= kFootprintHalfY ) continue;
				under++;
				if( d.z > top ) top = d.z;
			}
			const bool okSeat = under > 0 && fabsf( top - rowZ ) <= kSeatTolerance;
			gEngfuncs.Con_Printf( "  P15db.7 seat: %s %s top=%.3f row=%.3f unit=%d under=%d%s\n", w->classname, view ? "v_" : "p_", top, rowZ, isUnit ? 1 : 0, under, okSeat && isUnit ? "" : " FAIL" );
			seated = seated && okSeat;
			unit = unit && isUnit;
		}
	}
	if( measured == 0 )
	{
		gEngfuncs.Con_Printf( "SKIP P15db.7 seat: no ACOG gun model is installed\n" );
		return;
	}
	Check( unit, "P15db.7 seat: the scope_mount bone of each installed ACOG gun model has unit axes (the ACOG is drawn unscaled)" );
	Check( seated, "P15db.7 seat: the gun's top under the ACOG's footprint is within 0.15 u of the ACOG's seat on each installed v_ and p_ model" );
}

void AttachSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestAttachTable();
	TestWireV6RoundTrip();
	TestWireNoAttachmentUnchanged();
	TestWireAttachmentRefusals();
	TestAttachCost();
	TestWireV6Longest();
	TestVariantNameRule();
	TestNamesRequest();
	TestAttachNetCodes();
	TestAttachDeltaFields();
	TestAttachModelsInstalled();
	TestAttachMountRows();
	TestAttachRowsAreNudges();
	TestAttachSeatInstalled();
	TestAttachViewItem();
	TestAcogScopeRow();
	TestAcogZoomToggle();
	Test16xCycle();
	TestAcogWeight();
	TestZoomedSpeedLive();
	TestPoolBuild();
	TestPoolDraw();
	TestGunGameLine();
	gEngfuncs.Con_Printf( "tf_attach_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Attach_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_attach_selftest", AttachSelfTest_f );
}

#endif // TF_DEV_TESTS
