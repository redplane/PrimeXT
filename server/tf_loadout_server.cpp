/*
tf_loadout_server.cpp - Tactical Force P15aq.1: see tf_loadout_server.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "gamerules.h"
#include "tf_loadout_server.h"
#include "tf_bomb.h"
#include "user_messages.h"
#include "tf_mode.h"
#include "tf_game_mode.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_grenade.h"
#include "tf_build.h"
#include "weapons/tf_ammo.h"
#include "weapons/tf_loadout.h"
#include "bot/tf_bot_manager.h"
#include "tf_vip_server.h"
#include "tf_ghost_server.h"
#include "tf_zombie_server.h"
#include "tf_server_switch.h"
#include "tf_chat_server.h"
#include "tf_magazines_server.h"
#include "tf_gungame_server.h"
#include "tf_loadout_lock_server.h"
#include "weapons/tf_ammo_packs.h"
#include "tf_attach_server.h"
#include "tf_variant_names.h"
#include <string.h>
#include <stdio.h>

extern DLL_GLOBAL BOOL g_fGameOver;

namespace tf_loadout_server
{
using namespace tf_loadout_choice;

namespace
{
char g_reason[16] = "spawn";
int g_reasonRound = 0;
int g_recvLines = 0;
int g_equipLines = 0;
#ifdef TF_DEV_TESTS
bool g_testForbidMode = false;
cvar_t tf_dev_loadout_kick = { "tf_dev_loadout_kick", "1", FCVAR_SERVER };	// P15bv.5, test build only: 1 (default) kicks a connected player whose loadout becomes invalid; 0 logs "would-kick" and keeps the old reject-and-skip behaviour (the older stages send over-budget wires)
cvar_t tf_dev_melee_only = { "tf_dev_melee_only", "-1", FCVAR_SERVER };	// P15as.5, test build only: -1 auto from the map name, 0 full loadout, 1 melee only
#endif
char g_ruleLoggedMap[64] = "";

bool IsKnownWeapon( const char *classname )
{
	return tf_weapon_registry::FindByClassname( classname ) != nullptr;
}

bool IsBotPlayer( const CBasePlayer *pl )
{
	return pl && FBitSet( pl->pev->flags, FL_FAKECLIENT );
}

const char *SlotText( const Loadout &l, int s )
{
	return l.slot[s] ? l.slot[s]->classname : "-";
}

void Notice( CBasePlayer *pl, const char *text )
{
	ClientPrint( pl->pev, HUD_PRINTTALK, UTIL_VarArgs( "%s\n", text ));
}

// the messages a parse earned (printed once per new raw value)
void PrintNotices( CBasePlayer *pl )
{
	PlayerState &st = pl->m_tfLoadout;
	if( !st.noticePending )
		return;
	st.noticePending = false;
	const Parsed &p = st.parsed;
	if( p.malformed != Malformed::None )
	{
		Notice( pl, "Loadout: the server could not read your loadout; you get the knife only" );
		return;
	}
	for( int i = 0; i < p.rejectCount; i++ )
	{
		const SlotReject &r = p.rejects[i];
		const Choice *c = FindByToken( r.token );
		switch( r.why )
		{
		case Reject::Unknown:
			Notice( pl, UTIL_VarArgs( "Loadout: \"%s\" is not a weapon on this server", r.token ));
			break;
		case Reject::WrongSlot:
			Notice( pl, UTIL_VarArgs( "Loadout: %s was not given (it is not a %s weapon)", c ? c->displayName : r.token, SlotName( r.slot )));
			break;
		case Reject::NotChoosable:
			if( !strcmp( r.token, "c4" ))
				Notice( pl, "Loadout: the C4 cannot be chosen" );
			else
				Notice( pl, UTIL_VarArgs( "Loadout: \"%s\" cannot be chosen", r.token ));
			break;
		case Reject::BadCount:
			Notice( pl, UTIL_VarArgs( "Loadout: the %s was not given (its count must be 1 to %d)", SlotName( r.slot ), kMaxGrenadeCount ));
			break;
		case Reject::BadAttachment:
			Notice( pl, UTIL_VarArgs( "Loadout: an attachment does not fit its weapon (%s)", r.token ));
			break;
		default:
			break;
		}
	}
}

void LogParsed( CBasePlayer *pl, const char *source )
{
	PlayerState &st = pl->m_tfLoadout;
	const Parsed &p = st.parsed;
	const float now = gpGlobals->time;
	if( now - st.logWindowStart >= kLogWindow || now < st.logWindowStart )
	{
		st.logWindowStart = now;
		st.logCount = 0;
	}
	if( st.logCount >= kLogBurst )
	{
		st.suppressed++;
		return;
	}
	st.logCount++;
	char extra[32] = "";
	if( st.suppressed > 0 )
		snprintf( extra, sizeof( extra ), " suppressed=%d", st.suppressed );
	st.suppressed = 0;
	g_recvLines++;
	ALERT( at_console, "TFLOADOUT recv player=%d src=%s primary=%s secondary=%s melee=%s explosive=%s flash=%s counts=%d,%d len=%d rejected=%d malformed=%s%s\n", pl->entindex(), source,
		SlotText( p.loadout, 0 ), SlotText( p.loadout, 1 ), SlotText( p.loadout, 2 ), SlotText( p.loadout, 3 ), SlotText( p.loadout, 4 ),
		p.loadout.count[(int)Slot::Explosive], p.loadout.count[(int)Slot::Flash], st.rawLen,
		p.rejectCount, MalformedName( p.malformed ), extra );
	for( int i = 0; i < p.rejectCount; i++ )
		ALERT( at_console, "TFLOADOUT reject player=%d slot=%s token=%s why=%s\n", pl->entindex(), SlotName( p.rejects[i].slot ), p.rejects[i].token, RejectName( p.rejects[i].why ));
}

// the HUD slot (ItemInfo::iSlot) of a weapon class, -1 if unknown
int HudSlotOf( const char *classname )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( classname );
	return e ? CBaseWeaponContext::ItemInfoArray[e->weaponId].iSlot : -1;
}

int ItemCount( CBasePlayer *pl )
{
	int n = 0;
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
			n++;
	return n;
}

// the HL auto-switch weight of a weapon class, -1 if unknown (P15as.3: the spawn selection and GetNextBestWeapon use the same number)
int WeightOf( const char *classname )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( classname );
	return e ? CBaseWeaponContext::ItemInfoArray[e->weaponId].iWeight : -1;
}

CBasePlayerItem *FindItem( CBasePlayer *pl, const char *classname )
{
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
			if( FClassnameIs( it->pev, classname ))
				return it;
	return nullptr;
}

CBasePlayerItem *FindBomb( CBasePlayer *pl )
{
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
			if( it->TF_IsBomb())
				return it;
	return nullptr;
}

void RemoveOne( CBasePlayer *pl, CBasePlayerItem *it )
{
	pl->RemoveWeapon( it->iWeaponID());
	pl->RemovePlayerItem( it );
	it->Kill();
}

// touch every game_player_equip: returns how many items the player has after minus before
int TouchMapEquip( CBasePlayer *pl )
{
	const int before = ItemCount( pl );
	CBaseEntity *e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, "game_player_equip" )))
		e->Touch( pl );
	return ItemCount( pl ) - before;
}

}

// the reserve of the weapon's ammo type up to its max carry (P15ba.3: public, the VIP kit uses it too)
void TopUpReserve( CBasePlayer *pl, const char *classname )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( classname );
	if( !e )
		return;
	const char *ammoName = CBaseWeaponContext::ItemInfoArray[e->weaponId].pszAmmo1;
	const tf_ammo::AmmoType *ammo = ammoName ? tf_ammo::ByName( ammoName ) : nullptr;
	if( !ammo )
		return;
	const int idx = CBasePlayer::GetAmmoIndex( ammo->name );
	if( idx < 0 )
		return;
	if( !IsBotPlayer( pl ) && tf_magazines_server::Limited( pl ))
	{
		tf_magazines_server::GiveSpare( pl, classname );	// P15cr.2: a human gets his spare magazines (reserve and carry limit), not the full carry (P15cu.7: his bought packs are given by GivePacks)
		return;
	}
	const int have = pl->AmmoInventory( idx );
	if( have < ammo->maxCarry )
		pl->GiveAmmo( ammo->maxCarry - have, (char *)ammo->name, ammo->maxCarry );
}

tf_map_loadout::MapRule CurrentMapRule( void )
{
	const char *map = STRING( gpGlobals->mapname );
	tf_map_loadout::MapRule rule = tf_map_loadout::RuleForMap( map );
	const char *source = "name";
#ifdef TF_DEV_TESTS
	const int dev = (int)tf_dev_melee_only.value;
	if( dev == 0 || dev == 1 )
	{
		rule = tf_map_loadout::Override( rule, dev );
		source = "dev";
	}
#endif
	char key[64];
	snprintf( key, sizeof( key ), "%s:%s", map ? map : "", source );
	if( strcmp( g_ruleLoggedMap, key ))
	{
		snprintf( g_ruleLoggedMap, sizeof( g_ruleLoggedMap ), "%s", key );
		ALERT( at_console, "TFLOADOUT map-rule map=%s rule=%s source=%s\n", map ? map : "", tf_map_loadout::RuleName( rule ), source );
	}
	return rule;
}

#ifdef TF_DEV_TESTS
void RegisterDevCvar( void ) { CVAR_REGISTER( &tf_dev_melee_only ); CVAR_REGISTER( &tf_dev_loadout_kick ); tf_loadout_lock_server::RegisterDevCvar(); }
#endif

void SetSpawnReason( const char *why, int round )
{
	snprintf( g_reason, sizeof( g_reason ), "%s", why ? why : "spawn" );
	g_reasonRound = round;
}

#ifdef TF_DEV_TESTS
void TestForbidMode( bool forbid ) { g_testForbidMode = forbid; }
int TestRecvLines( void ) { return g_recvLines; }
int TestEquipLines( void ) { return g_equipLines; }
const Parsed &TestParsed( CBasePlayer *pl ) { return pl->m_tfLoadout.parsed; }
void TestResetLogLimit( CBasePlayer *pl ) { pl->m_tfLoadout.logCount = 0; pl->m_tfLoadout.suppressed = 0; pl->m_tfLoadout.logWindowStart = gpGlobals->time; }
#endif

static int g_kickLines = 0;
#ifdef TF_DEV_TESTS
int TestKickLines( void ) { return g_kickLines; }
#endif

bool CheckConnect( edict_t *e, char reason[128] )
{
	reason[0] = '\0';
	if( !e || FBitSet( e->v.flags, FL_FAKECLIENT ))	// a bot has no loadout
		return true;
	char *buf = g_engfuncs.pfnGetInfoKeyBuffer( e );
	const char *wire = buf ? g_engfuncs.pfnInfoKeyValue( buf, kUserInfoKey ) : "";
	const Validity v = Validate( ParseWire( wire, IsKnownWeapon ));
	if( v.kind == ValidityKind::Valid )
		return true;
	char text[80];
	ValidityText( v, text, sizeof( text ));
	snprintf( reason, 128, "Tactical Force: your loadout is not valid: %s. Fix it in Loadouts.", text );
	const char *name = buf ? g_engfuncs.pfnInfoKeyValue( buf, "name" ) : "";
	ALERT( at_console, "TFLOADOUT refuse name=\"%s\" why=%s detail=\"%s\" len=%d\n", name, ValidityKindName( v.kind ), text, (int)strlen( wire ));
	return false;
}

// a connected player whose loadout is invalid (a changed userinfo, a tf_loadout_apply): he is told why and kicked, so the budget cannot be bypassed after the connect check
static bool EnforceValid( CBasePlayer *pl, const char *source )
{
	PlayerState &st = pl->m_tfLoadout;
	if( !st.spawned || st.kicked )
		return false;
	const Validity v = Validate( st.parsed );
	if( v.kind == ValidityKind::Valid )
		return false;
	char text[80];
	ValidityText( v, text, sizeof( text ));
	bool kick = true;
#ifdef TF_DEV_TESTS
	kick = tf_build::DebugLevel( &tf_dev_loadout_kick ) != 0;
#endif
	g_kickLines++;
	if( !kick )
	{
		ALERT( at_console, "TFLOADOUT kick player=%d src=%s why=%s detail=\"%s\" would-kick=1\n", pl->entindex(), source ? source : "", ValidityKindName( v.kind ), text );
		return false;
	}
	st.kicked = true;
	ALERT( at_console, "TFLOADOUT kick player=%d src=%s why=%s detail=\"%s\"\n", pl->entindex(), source ? source : "", ValidityKindName( v.kind ), text );
	ClientPrint( pl->pev, HUD_PRINTTALK, UTIL_VarArgs( "Tactical Force: your loadout is not valid: %s. Fix it in Loadouts.\n", text ));
	SERVER_COMMAND( UTIL_VarArgs( "kick #%d\n", GETPLAYERUSERID( pl->edict())));
	return true;
}

// the store part of OnUserInfo: the raw value, its parse and the parse's notices
static void StoreWire( CBasePlayer *pl, const char *wire, const char *source )
{
	if( !source )
		source = "userinfo";
	PlayerState &st = pl->m_tfLoadout;
	st.rawLen = (int)strlen( wire );
	snprintf( st.raw, sizeof( st.raw ), "%s", wire );	// cut to 79 characters
	st.parsed = ParseWire( wire, IsKnownWeapon );
	st.noticePending = ( st.parsed.malformed != Malformed::None ) || st.parsed.rejectCount > 0;

	LogParsed( pl, source ? source : "userinfo" );
}

static bool SameAsStored( CBasePlayer *pl, const char *wire )
{
	const PlayerState &st = pl->m_tfLoadout;
	return st.rawLen == (int)strlen( wire ) && !strncmp( st.raw, wire, sizeof( st.raw ) - 1 );
}

void OnUserInfo( CBasePlayer *pl, const char *wire, const char *source )
{
	if( !pl || IsBotPlayer( pl ))	// a bot never has a loadout
		return;
	if( !wire )
		wire = "";
#ifdef TF_DEV_TESTS
	if( source && !strcmp( source, "test" ))
		tf_loadout_lock_server::TestSuspend( pl );	// P15da.1: the older stages set raw wires: the lock is off for him until his next tf_loadout_profile
#endif
	if( SameAsStored( pl, wire ))
		return;		// unchanged (spam costs a compare)
	// P15da.1: a connected player with a registered profile uses only its three loadouts; any other value is ignored (his current loadout is kept, nobody is kicked)
	if( source && ( !strcmp( source, "userinfo" ) || !strcmp( source, "spawn" )) && !tf_loadout_lock_server::Allows( pl, wire, source ))
		return;
	StoreWire( pl, wire, source );

	if( source && ( !strcmp( source, "userinfo" ) || !strcmp( source, "apply" )) && EnforceValid( pl, source ))
		return;
	if( source && !strcmp( source, "userinfo" ) )
		tf_loadout_lock_server::NoteInSetWire( pl, wire );

	if( source && !strcmp( source, "userinfo" ) && pl->IsAlive() && !IsBotPlayer( pl ))
		PrintNotices( pl );
}

void SetFromProfile( CBasePlayer *pl, const char *wire )
{
	if( !pl || IsBotPlayer( pl ))
		return;
	if( !wire )
		wire = "";
	if( SameAsStored( pl, wire ))
		return;
	StoreWire( pl, wire, "profile" );
}

int Strip( CBasePlayer *pl, const char *why )
{
	pl->TF_CancelPendingSwitch( "loadout", false );
	pl->TF_DropKeyCancel( why );
	tf_bomb::PlantAbort( pl, why );

	if( pl->m_pActiveItem )
	{
		pl->ResetAutoaim();
		pl->m_pActiveItem->Holster();		// a pin-out grenade becomes safe: never released live here
		pl->m_pActiveItem = nullptr;
	}
	pl->m_pLastItem = nullptr;

	CBasePlayerItem *bomb = FindBomb( pl );
	int removed = 0;
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
	{
		CBasePlayerItem *it = pl->m_rgpPlayerItems[t];
		while( it )
		{
			CBasePlayerItem *next = it->m_pNext;
			if( !it->TF_IsBomb())
			{
				RemoveOne( pl, it );
				removed++;
			}
			it = next;
		}
	}

	int keepAmmo = -1;
	if( bomb )
	{
		const char *a = CBaseWeaponContext::ItemInfoArray[bomb->iWeaponID()].pszAmmo1;
		keepAmmo = a ? CBasePlayer::GetAmmoIndex( a ) : -1;
	}
	for( int i = 0; i < MAX_AMMO_SLOTS; i++ )
		if( i != keepAmmo )
			pl->m_rgAmmo[i] = 0;

	if( !pl->m_pActiveItem )
	{
		pl->pev->viewmodel = 0;
		pl->pev->weaponmodel = 0;
	}
	// No UpdateClientData() here (P15aq.3b): at the first spawn this runs inside Spawn(), before the client can receive, and it would use up the one-time
	// messages (WeaponList, ResetHUD, InitHUD) so the client never learned the weapon table: no HUD, no slot keys. The per-frame UpdateClientData sends the weapon bits.
	MESSAGE_BEGIN( MSG_ONE, gmsgCurWeapon, NULL, pl->pev );
		WRITE_BYTE( 0 );
		WRITE_BYTE( 0 );
		WRITE_BYTE( 0 );
	MESSAGE_END();
	return removed;
}

CBasePlayerItem *TF_GiveLoadoutItem( CBasePlayer *pl, const char *classname )
{
	if( !pl->TF_GiveNewItem( classname ))	// a refused entity is removed there
		return nullptr;
	return FindItem( pl, classname );
}

void ApplyArmour( CBasePlayer *pl, ArmorKind k )
{
	if( !pl )
		return;
	if( k == ArmorKind::None )
	{
		pl->pev->armorvalue = 0;
		pl->m_iTfArmorKind = (int)ArmorKind::None;
		return;
	}
	pl->pev->armorvalue = (float)Q_min( kSpawnArmour, pl->ArmourCap());
	pl->m_iTfArmorKind = (int)k;
}

void Give( CBasePlayer *pl, const Loadout &l, const char *why )
{
	// P15bv.2: the Armor slot is not an item (Equip applies it), so it is not in this order
	static const int order[5] = { (int)Slot::Primary, (int)Slot::Secondary, (int)Slot::Melee, (int)Slot::Explosive, (int)Slot::Flash };
	for( int k = 0; k < 5; k++ )
	{
		const Choice *c = l.slot[order[k]];
		if( !c )
			continue;
		const int hud = HudSlotOf( c->classname );
		if( order[k] == (int)Slot::Primary || order[k] == (int)Slot::Secondary || order[k] == (int)Slot::Melee )
		{
			// NQ-1: a map item that fills the slot is replaced (removed, never dropped)
			CBasePlayerItem *occupants[8];
			const int n = pl->TF_CountItemsInSlot( hud, occupants, 8 );
			for( int i = 0; i < n; i++ )
				if( !occupants[i]->TF_IsBomb())
					RemoveOne( pl, occupants[i] );
		}
		// P15bv.4: a grenade slot is given with exactly its count (not topped up to the carry cap)
		if( IsGrenadeSlot( (Slot)order[k] ))
		{
			const int count = l.count[order[k]] > 0 ? l.count[order[k]] : kDefaultGrenadeCount;
			if( !pl->TF_GiveNewItem( c->classname, false, count ) || !FindItem( pl, c->classname ))
				ALERT( at_console, "TFLOADOUT give-failed player=%d weapon=%s why=%s\n", pl->entindex(), c->classname, why );
			continue;
		}
		CBasePlayerItem *given = TF_GiveLoadoutItem( pl, c->classname );
		if( !given )
		{
			ALERT( at_console, "TFLOADOUT give-failed player=%d weapon=%s why=%s\n", pl->entindex(), c->classname, why );
			continue;
		}
		if( order[k] == (int)Slot::Primary || order[k] == (int)Slot::Secondary )
			tf_attach_server::Mount( pl, given, l.attach[order[k]], "loadout" );	// P15db.1: the ACOG of the variant, on this instance only
		TopUpReserve( pl, c->classname );
	}
}

void Equip( CBasePlayer *pl, const char *why )
{
	PlayerState &st = pl->m_tfLoadout;
	const bool hadBomb = FindBomb( pl ) != nullptr;
	const int stripped = Strip( pl, why );
	tf_magazines_server::BeginEquip( pl );	// P15cr.2: a human's carry limits start at 0 and grow with the guns he is given
	const int mapEquip = TouchMapEquip( pl );

	// P15as.3: a loadout always holds a melee weapon: a missing or rejected melee entry (an old client, hand-edited data) is the knife
	Loadout eff = st.parsed.loadout;
	if( FillDefaultMelee( eff ))
	{
		bool rejected = false;
		for( int i = 0; i < st.parsed.rejectCount; i++ )
			if( st.parsed.rejects[i].slot == Slot::Melee )
				rejected = true;
		ALERT( at_console, "TFLOADOUT melee-default player=%d why=%s\n", pl->entindex(),
			st.parsed.malformed != Malformed::None ? "malformed" : rejected ? "rejected" : "empty" );
	}
	const tf_map_loadout::MapRule mapRule = CurrentMapRule();
	tf_map_loadout::Apply( mapRule, eff );		// P15as.5: fy_ / aim_ maps give only the melee weapon (the strip already cleared every ammo count)
	const bool ghost = tf_ghost_server::ApplyLoadout( pl, eff );	// P15cf.6 (D6.2): a Ghost Rebel keeps only melee, flashbangs and the armour (P15cu.3), never a shield
	tf_zombie_server::ApplyLoadout( pl, eff );	// P15ci.1 (Z25): no shield in a Zombie match
	tf_vip_server::ApplyBan( pl, eff );		// P15ba.4: a VIP round bans shields, sniper rifles and explosive grenades (the slot stays empty)
	for( int a = 0; a < kAttachSlots; a++ )
		if( !eff.slot[a] )
			eff.attach[a] = tf_weapon_attach::Mounted();	// P15db.1: a rule that cleared the gun cleared its attachment with it
	{
		tf_magazines_server::EquipScope magScope( pl );
		Give( pl, eff, why );
		if( tf_ammo_packs::GivenAtSpawn( mapRule == tf_map_loadout::MapRule::MeleeOnly, false ))	// P15cu.7: the bought packs, whatever the guns the rules left (packs are never lost)
			tf_magazines_server::GivePacks( pl, eff.packs );
	}
	tf_magazines_server::LogSpawn( pl );
	for( int a = 0; a < kAttachSlots; a++ )	// P15db.1: an attachment that was not really mounted (the item is not held) is not reported either
		if( eff.slot[a] && !tf_weapon_attach::IsEmpty( eff.attach[a] ))
		{
			CBasePlayerItem *held = FindItem( pl, eff.slot[a]->classname );
			if( !held || !tf_weapon_attach::Same( tf_attach_server::MountedOn( held ), eff.attach[a] ))
				eff.attach[a] = tf_weapon_attach::Mounted();
		}
	st.given = eff;	// P15co.4
	st.hasGiven = true;
	memset( st.givenNames, 0, sizeof( st.givenNames ));
	const tf_variant_names::Names *known = st.names.Find( st.raw );	// P15db.1 (V19): the names the client sent for exactly this wire, only for a slot that really carries an attachment
	for( int a = 0; a < kAttachSlots; a++ )
		if( known && !tf_weapon_attach::IsEmpty( eff.attach[a] ))
			snprintf( st.givenNames[a], sizeof( st.givenNames[a] ), "%s", known->name[a] );
	const ArmorKind armor = ArmorOf( eff );		// P15bv.2: a spawn and the B change set the armour the same way (100 with an item, else 0)
	ApplyArmour( pl, armor );

	// select (P15as.3): the given item with the highest auto-switch weight (primary, secondary, knife, grenades), ties in slot order, else the kept C4
	if( !pl->m_pActiveItem )
	{
		int weights[kSlotCount];
		for( int s = 0; s < kSlotCount; s++ )
			weights[s] = ( s != (int)Slot::Armor && eff.slot[s] && FindItem( pl, eff.slot[s]->classname )) ? WeightOf( eff.slot[s]->classname ) : -1;
		const int pick = PickInHand( weights );
		const char *name = pick >= 0 ? eff.slot[pick]->classname : "weapon_c4";
		if( FindItem( pl, name ))
			pl->SelectItem( name, tf_weapon_switch::How::Instant );
	}

	char given[256] = "";
	for( int s = 0; s < kSlotCount; s++ )
	{
		const Choice *c = eff.slot[s];
		if( c && s != (int)Slot::Armor && FindItem( pl, c->classname ))
		{
			if( given[0] )
				strncat( given, ",", sizeof( given ) - strlen( given ) - 1 );
			strncat( given, c->classname, sizeof( given ) - strlen( given ) - 1 );
			if( IsGrenadeSlot( (Slot)s ))	// P15bv.4: weapon_m61x3
			{
				char x[8];
				snprintf( x, sizeof( x ), "x%d", pl->AmmoInventory( CBasePlayer::GetAmmoIndex( tf_grenade::DefFor( tf_weapon_registry::FindByClassname( c->classname )->weaponId )->ammoName )));
				strncat( given, x, sizeof( given ) - strlen( given ) - 1 );
			}
		}
	}
	char round[24] = "";
	if( !strcmp( why, "round" ))
		snprintf( round, sizeof( round ), " round=%d", g_reasonRound );
	snprintf( st.equipped, sizeof( st.equipped ), "%s", st.raw );
	st.hasEquipped = true;
	g_equipLines++;
	char attachText[160];	// P15db.1: what each gun really carries; the variant names only here (AC15)
	snprintf( attachText, sizeof( attachText ), " attach=primary:%s,secondary:%s", tf_weapon_attach::ItemName( eff.attach[0].item[0] ), tf_weapon_attach::ItemName( eff.attach[1].item[0] ));
	if( st.givenNames[0][0] || st.givenNames[1][0] )
	{
		const size_t used = strlen( attachText );
		snprintf( attachText + used, sizeof( attachText ) - used, " names=\"%s\"|\"%s\"", st.givenNames[0], st.givenNames[1] );
	}
	ALERT( at_console, "TFLOADOUT equip player=%d why=%s%s stripped=%d kept-c4=%d map-equip=%d given=%s armor=%s armour=%d active=%s mode=%s sp=%d map-rule=%s ghost=%d%s\n", pl->entindex(), why, round, stripped,
		hadBomb ? 1 : 0, mapEquip, given[0] ? given : "none", ArmorKindName( armor ), (int)pl->pev->armorvalue, pl->m_pActiveItem ? STRING( pl->m_pActiveItem->pev->classname ) : "none",
		tf_game_mode::Name( g_pGameRules->Mode()->Kind()), g_pGameRules->IsMultiplayer() ? 0 : 1, tf_map_loadout::RuleName( mapRule ), ghost ? 1 : 0, attachText );
	PrintNotices( pl );
}

void PlayerSpawn( CBasePlayer *pl, bool keepCarried )
{
	pl->m_tfLoadout.spawned = !IsBotPlayer( pl );	// P15bv.5
	const bool vip = g_pGameRules && g_pGameRules->Mode() && g_pGameRules->Mode()->IsVip( pl );	// P15ba.3: the VIP's kit is fixed, humans and bots alike
	if( vip && IsBotPlayer( pl ))
	{
		tf_vip_server::EquipKit( pl, g_reason );
		return;
	}
	if( tf_gungame_server::MatchOn() && IsBotPlayer( pl ))
	{
		tf_gungame_server::EquipSpawn( pl, g_reason );	// P15cz.1: Gun game: the knife and one random gun
		return;
	}
	if( IsBotPlayer( pl ))
	{
		// bots: today's spawn (game_player_equip, then the default loadout unless the bomb-defuse survivor keeps what he carries)
		if( !keepCarried && g_pGameRules && g_pGameRules->Mode() && g_pGameRules->Mode()->StripsAtSpawn( pl ))
			Strip( pl, g_reason );	// P15ba.3: the former VIP bot loses the kit
		TouchMapEquip( pl );
		if( !keepCarried )
			TF_GiveDefaultLoadout( pl );
		return;
	}

	pl->m_vecTfSpawnPoint = pl->GetAbsOrigin();
	pl->m_fTfHasSpawnPoint = TRUE;
	pl->m_fTfWeaponUsed = FALSE;
	pl->m_flTfSpawnTime = gpGlobals->time;
	pl->m_iTfSpawnPressed = pl->m_afButtonPressed;	// P15aq.3: an attack press that respawned him (multiplayer) is no weapon action in this frame
	pl->m_iTfVerdictSent = -1;				// the screen is told the new verdict at once
	pl->m_flTfNextStatus = 0.0f;

	// the client's value is already in the info buffer at the first spawn (ClientUserInfoChanged returns early before the entity exists)
	char *info = g_engfuncs.pfnGetInfoKeyBuffer( pl->edict());
	tf_loadout_lock_server::EntryFor( pl );	// P15da.1: a player who came back to this map gets his registered profile first (the userinfo value is then checked against it)
	OnUserInfo( pl, info ? g_engfuncs.pfnInfoKeyValue( info, kUserInfoKey ) : "", "spawn" );
	if( EnforceValid( pl, "spawn" ))	// P15bv.5: a loadout that became invalid before his first spawn (the connect check saw no value yet) never equips: he is told why and kicked
		return;
	if( tf_gungame_server::MatchOn())
		tf_gungame_server::EquipSpawn( pl, g_reason );	// P15cz.1: Gun game: the knife and one random gun, never his loadout
	else if( vip )
		tf_vip_server::EquipKit( pl, g_reason );	// his own profile is parsed (the log) but not given
	else
		Equip( pl, g_reason );
	tf_loadout_lock_server::OnSpawn( pl );	// P15da.1: his changes left and the registered profile go to a client that registered; the legacy timer starts
}

void OnRestore( CBasePlayer *pl )
{
	if( pl )
	{
		pl->m_fTfHasSpawnPoint = FALSE;
		pl->m_iTfVerdictSent = -1;
		pl->m_flTfNextStatus = 0.0f;
	}
}

// ---- P15aq.3: the in-game change (B) ----

void NoteWeaponAction( CBasePlayer *pl, int pressed )
{
	if( !pl || pl->m_fTfWeaponUsed || IsBotPlayer( pl ) || !pl->IsAlive() || !pl->m_pActiveItem )
		return;
	if( pl->m_flTfSpawnTime == gpGlobals->time )
		pressed &= ~pl->m_iTfSpawnPressed;	// the press that respawned him
	if( tf_mode::RoundFrozen())
		pressed &= ~( IN_ATTACK | IN_ATTACK2 );	// the freeze time of a bomb-defuse round strips them, so the weapon cannot act
	const WeaponAction a = WeaponActionFromButtons( pressed );
	if( a == WeaponAction::None )
		return;
	pl->m_fTfWeaponUsed = TRUE;
	ALERT( at_console, "TFLOADOUT weapon-used player=%d action=%s weapon=%s t=%.2f\n", pl->entindex(), WeaponActionName( a ), STRING( pl->m_pActiveItem->pev->classname ),
		gpGlobals->time - pl->m_flTfSpawnTime );
}

Verdict CurrentVerdict( CBasePlayer *pl, float *distance )
{
	ChangeFacts f;
	ITfGameMode *mode = g_pGameRules ? g_pGameRules->Mode() : nullptr;
	f.playing = pl && pl->IsAlive() && !( pl->pev->flags & FL_SPECTATOR ) && !( pl->m_afPhysicsFlags & PFLAG_OBSERVER ) && !g_fGameOver
		&& !( mode && mode->HasTeams() && pl->m_tfTeam == tf_teams::Team::Unassigned );
	f.modeAllows = !mode || mode->AllowsLoadoutChange( pl );
#ifdef TF_DEV_TESTS
	if( g_testForbidMode )
		f.modeAllows = false;
#endif
	f.weaponUsed = pl && pl->m_fTfWeaponUsed;
	f.hasSpawnPoint = pl && pl->m_fTfHasSpawnPoint;
	f.distance = f.hasSpawnPoint ? ( pl->GetAbsOrigin() - pl->m_vecTfSpawnPoint ).Length() : 0.0f;
	if( distance )
		*distance = f.distance;
	return DecideChange( f );
}

void SendStatus( CBasePlayer *pl, Event e )
{
	if( !pl || IsBotPlayer( pl ))
		return;
	const Verdict v = CurrentVerdict( pl );
	pl->m_iTfVerdictSent = (int)v;
	MESSAGE_BEGIN( MSG_ONE, gmsgTFLoadout, NULL, pl->pev );
		WRITE_BYTE( (int)v );
		WRITE_BYTE( (int)e );
		WRITE_SHORT( pl->m_tfLoadout.hasEquipped ? (int)WireTag( pl->m_tfLoadout.equipped ) : 0 );
	MESSAGE_END();
}

void ThinkStatus( CBasePlayer *pl )
{
	if( !pl || IsBotPlayer( pl ) || gpGlobals->time < pl->m_flTfNextStatus )
		return;
	pl->m_flTfNextStatus = gpGlobals->time + kStatusInterval;
	tf_loadout_lock_server::Think( pl );	// P15da.1
	if( (int)CurrentVerdict( pl ) != pl->m_iTfVerdictSent )
		SendStatus( pl, Event::Status );
}

ApplyResult Apply( CBasePlayer *pl, const char *wire, Verdict *verdictOut, int loadoutNumber )
{
	if( !pl || IsBotPlayer( pl ))
		return ApplyResult::Ignored;
	if( !ApplyCooldownOver( gpGlobals->time, pl->m_flTfLastApply ))
	{
		ALERT( at_aiconsole, "TFLOADOUT apply-ignored player=%d why=cooldown\n", pl->entindex());
		return ApplyResult::Ignored;
	}
	pl->m_flTfLastApply = gpGlobals->time;
	if( !wire )
		wire = "";

	// the value is kept as the latest, so the next spawn uses it even when the change is refused now
	OnUserInfo( pl, wire, "apply" );
	if( pl->m_tfLoadout.kicked )	// P15bv.5: an invalid loadout asked for in a game: he is kicked (see EnforceValid)
		return ApplyResult::Refused;
	float dist = 0.0f;
	const Verdict v = CurrentVerdict( pl, &dist );
	if( verdictOut )
		*verdictOut = v;

	PlayerState &st = pl->m_tfLoadout;
	const bool same = st.hasEquipped && !strncmp( st.equipped, wire, sizeof( st.equipped ) - 1 ) && (int)strlen( wire ) < (int)sizeof( st.equipped );
	ITfGameMode *mode = g_pGameRules ? g_pGameRules->Mode() : nullptr;
	const bool applied = v == Verdict::Allowed && !same;
	ALERT( at_console, "TFLOADOUT change player=%d verdict=%s dist=%.1f weapon-used=%d mode=%s sp=%d applied=%d same=%d\n", pl->entindex(), VerdictName( v ), dist,
		pl->m_fTfWeaponUsed ? 1 : 0, mode ? tf_game_mode::Name( mode->Kind()) : "none", g_pGameRules->IsMultiplayer() ? 0 : 1, applied ? 1 : 0, same ? 1 : 0 );

	if( v != Verdict::Allowed )
	{
		SendStatus( pl, Event::Refused );
		ClientPrint( pl->pev, HUD_PRINTCENTER, UTIL_VarArgs( "%s\nIt will be used at your next spawn", VerdictText( v )));
		tf_chat_server::LoadoutNotes( pl, tf_chat_notes::ApplyOutcome::Refused, loadoutNumber, nullptr );	// P15co.4
		return ApplyResult::Refused;
	}
	if( same )
	{
		SendStatus( pl, Event::Status );	// the loadout in use again: nothing is stripped or given
		tf_chat_server::LoadoutNotes( pl, tf_chat_notes::ApplyOutcome::Same, loadoutNumber, nullptr );	// P15co.4: no note
		return ApplyResult::Applied;
	}
	{
		CTfServerSwitchScope tfServerSwitch( pl, "loadout-change" );	// P15ca.3: the new weapon's draw is sent to the owner, whatever the old weapon was playing
		Equip( pl, "change" );
	}
	SendStatus( pl, Event::Applied );
	ClientPrint( pl->pev, HUD_PRINTCENTER, "Loadout changed" );
	tf_chat_server::LoadoutNotes( pl, tf_chat_notes::ApplyOutcome::Applied, loadoutNumber, st.hasGiven ? &st.given : nullptr, st.givenNames );	// P15co.4: him, and his teammates (P15db.1: the mates' note names the variants)
	return ApplyResult::Applied;
}

// P15db.1 (V19): the variant names beside a wire. A bad command is ignored as a whole, a bad name alone (it stays Default); nobody is kicked for a name.
void ReceiveNames( CBasePlayer *pl, int argc, const char *const *argv )
{
	if( !pl || IsBotPlayer( pl ))
		return;
	PlayerState &st = pl->m_tfLoadout;
	const float now = gpGlobals->time;
	if( now - st.namesWindowStart >= 1.0f || now < st.namesWindowStart )
	{
		st.namesWindowStart = now;
		st.namesInWindow = 0;
		st.namesLimitLogged = false;
	}
	if( st.namesInWindow >= tf_variant_names::kNamesPerSecond )
	{
		if( !st.namesLimitLogged )
			ALERT( at_console, "TFLOADOUT names ignored player=%d why=rate-limit\n", pl->entindex());
		st.namesLimitLogged = true;
		return;
	}
	st.namesInWindow++;
	const tf_variant_names::Request req = tf_variant_names::ParseRequest( argc, argv );
	if( req.bad != tf_variant_names::Bad::None )
	{
		ALERT( at_console, "TFLOADOUT names bad player=%d why=%s\n", pl->entindex(), tf_variant_names::BadName( req.bad ));
		return;
	}
	for( int i = 0; i < 2; i++ )
	{
		if( req.why[i] != VariantName::Ok )
			ALERT( at_console, "TFLOADOUT names ignored player=%d slot=%s why=%s\n", pl->entindex(), i == 0 ? "primary" : "secondary", VariantNameWhy( req.why[i] ));
		else if( req.noAttachment[i] )
			ALERT( at_console, "TFLOADOUT names ignored player=%d slot=%s why=no-attachment\n", pl->entindex(), i == 0 ? "primary" : "secondary" );
	}
	st.names.Put( req.wire, req.names );
#ifdef TF_DEV_TESTS
	ALERT( at_console, "TFLOADOUT names ok player=%d wire=%s p=\"%s\" s=\"%s\"\n", pl->entindex(), req.wire, req.names.name[0], req.names.name[1] );
#endif
}

void OnDisconnect( edict_t *e )
{
	CBaseEntity *ent = e ? CBaseEntity::Instance( e ) : nullptr;
	if( ent && ent->IsPlayer())
		static_cast<CBasePlayer *>( ent )->m_tfLoadout.names.Clear();
}

void LevelStart( void )
{
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *pl = static_cast<CBasePlayer *>( UTIL_PlayerByIndex( i ));
		if( pl )
			pl->m_tfLoadout.names.Clear();
	}
}

bool ClientCommand( CBasePlayer *pl, const char *cmd )
{
	if( !cmd )
		return false;
	if( !strcmp( cmd, "tf_loadout_profile" ))	// P15da.1: tf_loadout_profile <v> "<wire1>" "<wire2>" "<wire3>" <selected 1-3>
	{
		const char *argv[8] = {};
		const int argc = CMD_ARGC() < 8 ? CMD_ARGC() : 8;
		for( int i = 0; i < argc; i++ )
			argv[i] = CMD_ARGV( i );
		tf_loadout_lock_server::Receive( pl, CMD_ARGC() > 8 ? 8 : argc, argv );
		return true;
	}
	if( !strcmp( cmd, tf_variant_names::kCommand ))	// P15db.1 (V19): tf_loadout_names 1 "<wire>" "<primary name>" "<secondary name>"
	{
		const char *argv[8] = {};
		const int argc = CMD_ARGC() < 8 ? CMD_ARGC() : 8;
		for( int i = 0; i < argc; i++ )
			argv[i] = CMD_ARGV( i );
		ReceiveNames( pl, argc, argv );
		return true;
	}
	if( !strcmp( cmd, "tf_loadout_status" ))
	{
		if( !IsBotPlayer( pl ))
		{
			SendStatus( pl, Event::Status );
			tf_loadout_lock_server::SendState( pl, tf_loadout_lock::ProfileEvent::Status, tf_loadout_lock::Refusal::None, 0 );	// P15da.1: the screen opening asks
		}
		return true;
	}
	if( !strcmp( cmd, "tf_loadout_apply" ))
	{
		ApplyCommand( pl, CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : "", CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 0 );	// P15co.4: the optional second argument is the loadout number
		return true;
	}
	return false;
}

void ApplyCommand( CBasePlayer *pl, const char *wire, int loadoutNumber )
{
	if( !IsBotPlayer( pl ) && !tf_loadout_lock_server::Allows( pl, wire, "apply" ))	// P15da.1: not one of the three registered loadouts: ignored, his own is kept, nobody is kicked
	{
		SendStatus( pl, Event::Status );
		tf_loadout_lock_server::SendState( pl, tf_loadout_lock::ProfileEvent::Status, tf_loadout_lock::Refusal::None, 0 );
		return;
	}
	const ApplyResult res = Apply( pl, wire, nullptr, loadoutNumber );
	if( res != ApplyResult::Ignored )
		tf_loadout_lock_server::NoteInSetWire( pl, wire );	// AC8: a tab of the registered profile, never counted
}

}
