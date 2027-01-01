/*
tf_gungame_server.cpp - Tactical Force P15cz.1: the Gun game on the server (see tf_gungame_server.h)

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
#include "tf_mode.h"
#include "tf_gungame_server.h"
#include "tf_loadout_server.h"
#include "tf_magazines_server.h"
#include "tf_vip_server.h"
#include "tf_chat_server.h"
#include "tf_chat.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_weapon_switch.h"
#include "weapons/tf_ammo.h"
#include "weapons/tf_magazines.h"
#include "bot/tf_bot_manager.h"	// P15cz.4: OnGunGameReequip
#include "tf_variant_pool_server.h"	// P15db.5: the variant of a rolled gun
#ifdef TF_DEV_TESTS
#include "bot/tf_bot.h"
#endif
#include <string.h>
#include <stdio.h>

namespace tf_gungame_server
{
namespace
{
cvar_t tf_deathmatch_type_cvar = { "tf_deathmatch_type", "default", FCVAR_SERVER };	// default | gungame | random (P15cz.3: Random is drawn at every map load)
cvar_t tf_deathmatch_type_vote_cvar = { "tf_deathmatch_type_vote", "", FCVAR_UNLOGGED };	// P15cz.3: internal, the vote's kind for the next map only (read and cleared by BeginMap)
cvar_t tf_gungame_order_cvar = { "tf_gungame_order", "random", FCVAR_SERVER };	// P15dc.1: random | sequential (read once per map load; used when the map plays Gun game)
cvar_t tf_gungame_order_vote_cvar = { "tf_gungame_order_vote", "", FCVAR_UNLOGGED };	// P15dc.1: internal, the vote's order for the next map only (read and cleared by BeginMap; task 100 writes it)
#ifdef TF_DEV_TESTS
cvar_t tf_dev_gungame_force_cvar = { "tf_dev_gungame_force", "", 0 };	// a weapon class: every draw returns it when it is in the pool
cvar_t tf_dev_gungame_hold_cvar = { "tf_dev_gungame_hold", "0", 0 };	// P15cz.4: 1 = a kill queues no roll (the tf_test_gungame botguns check)
void BotGunsFrame( void );
void BotGunsKill( CBasePlayer *killer );
#endif

bool g_match = false;
tf_deathmatch_type::DeathmatchType g_type = tf_deathmatch_type::kDefaultType;	// the resolved kind of this map (Default or GunGame)
tf_deathmatch_type::DeathmatchType g_requested = tf_deathmatch_type::kDefaultType;	// the word asked for this map (Random stays Random)
bool g_randomDrawn = false;	// P15cz.3: this map load drew a Random (a Team Deathmatch / Free For All map asked for it)
bool g_announced = false;	// P15cz.3: a Random match announced its pick at its first match start
int g_announceCount = 0;	// P15cz.3: announcements sent this map (tf_test_gungame random)
int g_pool[tf_gungame_rules::kMaxPool];
int g_poolN = 0;
int g_last[33] = {};		// the weapon id of the player's last draw = the kept gun (P15dc.1: a respawn gives it back; 0 = none yet)
int g_lastVar[33] = {};		// P15db.5 (R6): the pool index + 1 of the variant of the player's current gun (0 = Default); a respawn that keeps the gun keeps it
int g_step[33];			// P15dc.1: Sequential: the player's 0-based step in the list, -1 = none yet (set to -1 by ClearPlayers)
tf_gungame_order::Order g_order = tf_gungame_order::kDefaultOrder;		// the order this map's Gun game match plays (Random outside a match)
tf_gungame_order::Order g_requestedOrder = tf_gungame_order::kDefaultOrder;	// the order asked for this map (vote or host)
tf_gungame_rules::Sequence g_seq;	// P15dc.1: the map's Sequential list, one for every player (O7)
bool g_seqFullNoted = false;
#ifdef TF_DEV_TESTS
int g_rollTrace[16] = {};		// test build: the weapon ids of the last Frame's chained draws
int g_rollTraceN = 0;
#endif
bool g_toldSlot[33] = {};	// P15cz.3: the slot has been told the Random pick this map
bool g_noted[33] = {};		// P15cz.2: the loadout note was sent to the slot this map
#ifdef TF_DEV_TESTS
int g_devGive = 0;
int g_noteCount = 0;	// the loadout notes sent this map (the tf_test_gungame extras stage)
#endif
unsigned char g_pending[33] = {};	// rolls queued by counting kills
bool g_inKnife[33] = {};	// the slot was last equipped knife only (for the log of a stage change)
bool g_knifeNoted[33] = {};	// P15cz.5: the chat note "<name> is on the knife" was sent for this slot (Free For All)
bool g_knifeNotedTeam[3] = {};	// the same for a team (Team Deathmatch), indexed by tf_teams::Team
#ifdef TF_DEV_TESTS
int g_lineCount = 0, g_knifeLineCount = 0, g_noteKnifeCount = 0;	// the lines sent to humans / the knife notes sent this map (tf_test_gungame notes)
char g_lastLine[64] = "";
#endif

int Slot( const CBasePlayer *pl )
{
	const int i = pl ? const_cast<CBasePlayer *>( pl )->entindex() : 0;
	return ( i > 0 && i < 33 ) ? i : -1;
}

bool IsBot( const CBasePlayer *pl ) { return pl && FBitSet( pl->pev->flags, FL_FAKECLIENT ); }

const char *ClassOf( int weaponId )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( weaponId );
	return e ? e->classname : "none";
}

bool HasPoolGun( CBasePlayer *pl )
{
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
		{
			const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( it->iWeaponID());
			if( e && tf_gungame_rules::PoolClass( e->weaponClass ))
				return true;
		}
	return false;
}

// the test build's forced gun (tf_dev_gungame_force, when it is in the pool), else 0
int ForcedId( void )
{
#ifdef TF_DEV_TESTS
	if( tf_dev_gungame_force_cvar.string && *tf_dev_gungame_force_cvar.string )
	{
		const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( tf_dev_gungame_force_cvar.string );
		if( e )
			for( int i = 0; i < g_poolN; i++ )
				if( g_pool[i] == e->weaponId )
					return e->weaponId;
	}
#endif
	return 0;
}

int DrawOne( int lastId )
{
	bool forced = false;
	if( const int f = ForcedId())
		return f;
	const int id = tf_gungame_rules::Draw( g_pool, g_poolN, lastId, RANDOM_FLOAT( 0.0f, 0.999999f ), forced );
	if( forced )
		ALERT( at_console, "TFGUNGAME repeat-forced weapon=%s\n", ClassOf( id ));
	if( id < 0 )
		ALERT( at_console, "TFGUNGAME pool-empty\n" );
	return id;
}

void ClearPlayers( void )
{
	memset( g_last, 0, sizeof( g_last ));
	memset( g_lastVar, 0, sizeof( g_lastVar ));
	memset( g_pending, 0, sizeof( g_pending ));
	memset( g_inKnife, 0, sizeof( g_inKnife ));
	for( int i = 0; i < 33; i++ )
		g_step[i] = -1;
}

// P15dc.1 (O6, R1): the server appends the next shuffled pass once, the first time anybody needs it; every player reads the same entries
bool AppendNextPass( void )
{
	bool repeatForced = false;
	const int prevLast = g_seq.n > 0 ? g_seq.ids[g_seq.n - 1] : 0;
	const unsigned seed = (unsigned)RANDOM_LONG( 1, 0x7fffffff );
	if( tf_gungame_rules::AppendPass( g_seq, g_pool, g_poolN, seed, repeatForced ) <= 0 )
	{
		if( g_seq.full && !g_seqFullNoted )
		{
			g_seqFullNoted = true;
			ALERT( at_console, "TFGUNGAME seq-full n=%d\n", g_seq.n );
		}
		return false;
	}
	char list[1400] = "";
	for( int i = g_seq.n - g_seq.passLen; i < g_seq.n; i++ )
	{
		strncat( list, i > g_seq.n - g_seq.passLen ? "," : "", sizeof( list ) - strlen( list ) - 1 );
		strncat( list, ClassOf( g_seq.ids[i] ), sizeof( list ) - strlen( list ) - 1 );
	}
	ALERT( at_console, "TFGUNGAME seq pass=%d n=%d seed=%u first=%s prev-last=%s list=%s\n", g_seq.passes, g_seq.passLen, seed, ClassOf( g_seq.ids[g_seq.n - g_seq.passLen] ),
		prevLast ? ClassOf( prevLast ) : "none", list );
	if( repeatForced )
		ALERT( at_console, "TFGUNGAME repeat-forced weapon=%s\n", ClassOf( prevLast ));
	return true;
}

// Sequential: the gun at a step of the list (extending the list when the step is past it); the test build's forced gun wins
int SeqAt( int step )
{
	while( tf_gungame_rules::NeedsPass( g_seq, step ) && AppendNextPass())
	{
	}
	if( g_seq.full && step >= g_seq.n && !g_seqFullNoted )
	{
		g_seqFullNoted = true;
		ALERT( at_console, "TFGUNGAME seq-full step=%d\n", step );
	}
	const int id = tf_gungame_rules::IdAt( g_seq, step );
	if( id < 0 )
		ALERT( at_console, "TFGUNGAME pool-empty\n" );
	if( const int f = ForcedId())
		return f;
	return id;
}

// P15dc.1 (O8, O15): the player's n counting kills, applied: Random n chained draws (each never the one before, the last kept; startId is the gun before the first); Sequential n steps along the list
// (a multi-kill lands on the last); returns the gun he gets and remembers the step
int Advance( int s, int n, int startId )
{
	if( n <= 0 )
		return startId;
	if( g_order == tf_gungame_order::Order::Random )
	{
		int id = startId;
#ifdef TF_DEV_TESTS
		g_rollTraceN = 0;
#endif
		for( int k = 1; k <= n; k++ )
		{
			const int prev = id;
			id = DrawOne( id );
#ifdef TF_DEV_TESTS
			if( g_rollTraceN < 16 )
				g_rollTrace[g_rollTraceN++] = id;
#endif
			ALERT( at_console, "TFGUNGAME roll player=%d n=%d/%d weapon=%s last=%s\n", s, k, n, ClassOf( id ), ClassOf( prev ));
		}
		return id;
	}
	const int prev = startId;
	if( g_step[s] < 0 )
		g_step[s] = 0;
	g_step[s] += n;
	const int id = SeqAt( g_step[s] );
#ifdef TF_DEV_TESTS
	g_rollTraceN = 1;
	g_rollTrace[0] = id;
#endif
	ALERT( at_console, "TFGUNGAME step player=%d n=%d step=%d pass=%d weapon=%s last=%s\n", s, n, g_step[s], tf_gungame_rules::PassOf( g_seq, g_step[s] ), ClassOf( id ), ClassOf( prev ));
	return id;
}

int AmmoIndexOf( int weaponId )
{
	if( weaponId <= 0 )
		return -1;
	const char *a = CBaseWeaponContext::ItemInfoArray[weaponId].pszAmmo1;
	return a ? CBasePlayer::GetAmmoIndex( a ) : -1;
}

// P15cz.5 (G19): the centre line of a human through the engine centre print (the path of the C4 notes; UTIL_HudMessage does not draw in this client); bots and anybody else get nothing
void CentreLine( CBasePlayer *pl, const char *text )
{
	if( !pl || IsBot( pl ) || !FBitSet( pl->pev->flags, FL_CLIENT ) || !text || !*text )
		return;
#ifdef TF_DEV_TESTS
	g_lineCount++;
	snprintf( g_lastLine, sizeof( g_lastLine ), "%s", text );
#endif
	ClientPrint( pl->pev, HUD_PRINTCENTER, text );
}

void ShowRoll( CBasePlayer *pl, const char *classname, const char *variantName = "" )	// D5.1; P15db.5: "New weapon: M4A1 (ACOG)"
{
	const tf_loadout_choice::Choice *c = classname ? tf_loadout_choice::FindByClassname( classname ) : nullptr;
	if( !c )
		return;
	char text[64];
	if( tf_gungame_rules::RollTextWithVariant( c->displayName, variantName, text, sizeof( text )) > 0 )
		CentreLine( pl, text );
}

void ShowKnife( CBasePlayer *pl )	// D5.2
{
#ifdef TF_DEV_TESTS
	if( pl && !IsBot( pl ))
		g_knifeLineCount++;
#endif
	CentreLine( pl, tf_gungame_rules::KnifeText());
}

// D5.3: one chat note to everybody per entry into the knife stage (FFA per player, TDM per team); state, not event: the first frame or spawn that sees the stage sends it
void NoteKnifeEntry( CBasePlayer *pl )
{
	const int s = Slot( pl );
	if( s < 0 || !g_match )
		return;
	char text[96];
	char who[48];
	if( tf_mode::Active()->HasTeams())
	{
		const int t = (int)pl->m_tfTeam;
		if( t < 1 || t > 2 || g_knifeNotedTeam[t] )
			return;
		g_knifeNotedTeam[t] = true;
		snprintf( who, sizeof( who ), "team:%s", tf_teams::DisplayName( pl->m_tfTeam ));
		tf_gungame_rules::KnifeNote( tf_teams::DisplayName( pl->m_tfTeam ), text, sizeof( text ));
		tf_chat_server::Note( tf_chat::Audience::All(), text );
	}
	else
	{
		if( g_knifeNoted[s] )
			return;
		g_knifeNoted[s] = true;
		snprintf( who, sizeof( who ), "player:%d", s );
		tf_gungame_rules::KnifeNote( STRING( pl->pev->netname ), text, sizeof( text ));
		tf_chat_server::Note( tf_chat::Audience::All(), text, s, tf_chat_server::ChatIdOf( pl ));
	}
#ifdef TF_DEV_TESTS
	g_noteKnifeCount++;
#endif
	ALERT( at_console, "TFGUNGAME note what=knife who=%s\n", who );
}

// the one re-equip: strip, the knife, and (gun stage) the gun with its spare; the gun or the knife in hand at once
void Reequip( CBasePlayer *pl, const char *why, bool knifeOnly, int weaponId, int variant = tf_variant_pool_server::kDraw )
{
	const int s = Slot( pl );
	if( s < 0 )
		return;
	tf_loadout_server::Strip( pl, why );
	tf_magazines_server::BeginGunGame( pl );
	tf_loadout_server::ApplyArmour( pl, tf_loadout_choice::ArmorKind::None );
	const char *melee = tf_loadout_choice::DefaultMelee()->classname;
	const char *gun = nullptr;
	{
		tf_vip_server::GrantScope grant;
		tf_magazines_server::EquipScope scope( pl );
		tf_loadout_server::TF_GiveLoadoutItem( pl, melee );
		if( !knifeOnly && weaponId > 0 )
		{
			const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( weaponId );
			if( e && tf_loadout_server::TF_GiveLoadoutItem( pl, e->classname ))
			{
				gun = e->classname;
				if( CBasePlayerItem *given = tf_variant_pool_server::FindGiven( pl, e->classname ))
					g_lastVar[s] = tf_variant_pool_server::DrawAndMount( pl, given, "gungame", variant ) + 1;	// P15db.5 (V18): Default or the pool's variant, per roll; a kept gun keeps its own
				else
					g_lastVar[s] = 0;
				tf_magazines_server::GiveSpare( pl, e->classname );
			}
		}
	}
	const char *hand = gun ? gun : melee;
	pl->SelectItem( hand, tf_weapon_switch::How::Instant );
	g_inKnife[s] = gun == nullptr;
	if( gun )
		g_last[s] = weaponId;
	int score = 0, limit = 0;
	tf_mode::Active()->GunGameStanding( pl, score, limit );
	const int idx = AmmoIndexOf( gun ? weaponId : 0 );
	const char *type = idx >= 0 ? CBaseWeaponContext::AmmoInfoArray[idx].pszName : "none";
	char stepText[12] = "-";
	if( g_order == tf_gungame_order::Order::Sequential && g_step[s] >= 0 )
		snprintf( stepText, sizeof( stepText ), "%d", g_step[s] );
	ALERT( at_console, "TFGUNGAME equip player=%d why=%s stage=%s weapon=%s last=%s score=%d limit=%d reserve=%d carry=%d order=%s step=%s\n", pl->entindex(), why, gun ? "gun" : "knife", hand,
		ClassOf( g_last[s] ), score, limit, idx >= 0 ? pl->m_rgAmmo[idx] : 0, idx >= 0 ? pl->m_tfAmmoLimit[idx] : 0, tf_gungame_order::Word( g_order ), stepText );
	if( gun && idx >= 0 )
		ALERT( at_console, "TFGUNGAME carry weapon=%s type=%s limit=%d reserve=%d\n", gun, type, pl->m_tfAmmoLimit[idx], pl->m_rgAmmo[idx] );
	if( IsBot( pl ))
		tf_bot_manager::OnGunGameReequip( pl );	// P15cz.4 (D4.3): the bot drops the per-weapon state of the removed gun
}
}

void RegisterCvars( void )
{
	CVAR_REGISTER( &tf_deathmatch_type_cvar );
	CVAR_REGISTER( &tf_deathmatch_type_vote_cvar );
	CVAR_REGISTER( &tf_gungame_order_cvar );
	CVAR_REGISTER( &tf_gungame_order_vote_cvar );
#ifdef TF_DEV_TESTS
	CVAR_REGISTER( &tf_dev_gungame_force_cvar );
	CVAR_REGISTER( &tf_dev_gungame_hold_cvar );
	RegisterDevCommands();
#endif
}

void BeginMap( const tf_game_mode::Resolution &res )
{
	ClearPlayers();
	tf_gungame_rules::ClearSequence( g_seq );
	g_seqFullNoted = false;
	g_order = tf_gungame_order::kDefaultOrder;
	g_requestedOrder = tf_gungame_order::kDefaultOrder;
	memset( g_noted, 0, sizeof( g_noted ));
	memset( g_knifeNoted, 0, sizeof( g_knifeNoted ));
	memset( g_knifeNotedTeam, 0, sizeof( g_knifeNotedTeam ));
	memset( g_toldSlot, 0, sizeof( g_toldSlot ));
	g_match = false;
	g_type = tf_deathmatch_type::kDefaultType;
	g_requested = tf_deathmatch_type::kDefaultType;
	g_announced = false;
	g_randomDrawn = false;
	g_announceCount = 0;
	g_poolN = 0;
	// P15cz.3 (D3.2): the vote's one-shot kind first (cleared at once: the next map uses the host's setting again), else the host's setting
	const char *voteText = tf_deathmatch_type_vote_cvar.string ? tf_deathmatch_type_vote_cvar.string : "";
	const char *hostText = tf_deathmatch_type_cvar.string ? tf_deathmatch_type_cvar.string : "";
	tf_deathmatch_type::DeathmatchType t = tf_deathmatch_type::kDefaultType;
	const char *why = "host";
	if( *voteText && tf_deathmatch_type::FromWord( voteText, t ))
		why = "voted";
	else if( !tf_deathmatch_type::FromWord( hostText, t ) && *hostText )
	{
		why = "bad-host";
		ALERT( at_console, "TFGUNGAME type-bad value=\"%s\"\n", hostText );
	}
	if( *voteText )
		CVAR_SET_STRING( kVoteCvar, "" );
	g_requested = t;
	const bool applies = gpGlobals->deathmatch && tf_deathmatch_type::AppliesTo( res.mode );
	// a Random is drawn once per map load (every map load draws again, a voted Random too), only where the kind applies
	char rollText[16] = "-";
	tf_deathmatch_type::DeathmatchType resolved = t;
	if( applies && t == tf_deathmatch_type::DeathmatchType::Random )
	{
		const float roll = RANDOM_FLOAT( 0.0f, 1.0f );
		resolved = tf_deathmatch_type::Resolve( t, roll );
		g_randomDrawn = true;
		snprintf( rollText, sizeof( rollText ), "%.2f", roll );
	}
	else if( t == tf_deathmatch_type::DeathmatchType::Random )
		resolved = tf_deathmatch_type::kDefaultType;
	if( applies && resolved == tf_deathmatch_type::DeathmatchType::GunGame )
	{
		g_match = true;
		g_type = resolved;
		g_poolN = tf_gungame_rules::BuildPool( g_pool, tf_gungame_rules::kMaxPool );
		char list[1024] = "";
		for( int i = 0; i < g_poolN; i++ )
		{
			strncat( list, i ? "," : "", sizeof( list ) - strlen( list ) - 1 );
			strncat( list, ClassOf( g_pool[i] ), sizeof( list ) - strlen( list ) - 1 );
		}
		ALERT( at_console, "TFGUNGAME pool n=%d list=%s\n", g_poolN, list );
	}
	ALERT( at_console, "TFGUNGAME type=%s requested=%s why=%s roll=%s match=%s mode=%s\n", tf_deathmatch_type::Word( g_match ? g_type : tf_deathmatch_type::kDefaultType ), tf_deathmatch_type::Word( t ), why, rollText, g_match ? "on" : "off",
		tf_game_mode::Name( res.mode ));
	// P15dc.1 (O10): the weapon order: the vote's one-shot first (cleared at once, used or not), else the host's setting; an unknown text plays Random; used only when the map plays Gun game
	{
		const char *oVote = tf_gungame_order_vote_cvar.string ? tf_gungame_order_vote_cvar.string : "";
		const char *oHost = tf_gungame_order_cvar.string ? tf_gungame_order_cvar.string : "";
		tf_gungame_order::Order o = tf_gungame_order::kDefaultOrder;
		const char *oWhy = "host";
		if( *oVote && tf_gungame_order::FromWord( oVote, o ))
			oWhy = "voted";
		else if( !tf_gungame_order::FromWord( oHost, o ) && *oHost )
		{
			oWhy = "bad-host";
			ALERT( at_console, "TFGUNGAME order-bad value=\"%s\"\n", oHost );
		}
		if( *oVote )
			CVAR_SET_STRING( kOrderVoteCvar, "" );
		g_requestedOrder = o;
		g_order = g_match ? o : tf_gungame_order::kDefaultOrder;
		ALERT( at_console, "TFGUNGAME order=%s requested=%s why=%s match=%s\n", tf_gungame_order::Word( g_order ), tf_gungame_order::Word( o ), oWhy, g_match ? "on" : "off" );
		if( g_match && g_order == tf_gungame_order::Order::Sequential )
			AppendNextPass();	// pass 1 (O5): every pool gun once, shuffled
	}
}

bool MatchOn( void ) { return g_match; }

tf_deathmatch_type::DeathmatchType MatchType( void ) { return g_match ? g_type : tf_deathmatch_type::kDefaultType; }

tf_deathmatch_type::DeathmatchType RequestedType( void ) { return g_requested; }

tf_gungame_order::Order MatchOrder( void ) { return g_match ? g_order : tf_gungame_order::kDefaultOrder; }

tf_gungame_order::Order RequestedOrder( void ) { return g_requestedOrder; }

int Step( int slot ) { return slot > 0 && slot < 33 ? g_step[slot] : -1; }

const tf_gungame_rules::Sequence &List( void ) { return g_seq; }

namespace
{
// P15cz.3 (D3.3): "Sub game play: Default"; P15dc.2 (D2.13, O12): "Sub game play: Gun game (Sequential)" / "Sub game play: Gun game (Random)" names the order the match plays
void AnnounceText( char *out, int size )
{
	if( MatchType() == tf_deathmatch_type::DeathmatchType::GunGame )
		snprintf( out, size, "Sub game play: %s (%s)", tf_deathmatch_type::Label( MatchType()), tf_gungame_order::Label( MatchOrder()));
	else
		snprintf( out, size, "Sub game play: %s", tf_deathmatch_type::Label( MatchType()));
}
bool RandomAnnounced( void )	// a Random request resolved in a Team Deathmatch / Free For All map (a Random that does not apply announces nothing)
{
	return g_randomDrawn;
}

// tells every human whose HUD runs and who was not told yet: the centre text and a chat note to him only; bots nothing
void PollAnnounce( void )
{
	if( !g_announced || !RandomAnnounced())
		return;
	char text[48];
	AnnounceText( text, sizeof( text ));
	int told = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		if( g_toldSlot[i] )
			continue;
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !pl || !pl->IsPlayer() || IsBot( pl ) || !FBitSet( pl->pev->flags, FL_CLIENT ) || !pl->m_fGameHUDInitialized )
			continue;
		ClientPrint( pl->pev, HUD_PRINTCENTER, text );	// the centre text: the engine's centre print (the same path as the C4 notes); UTIL_HudMessage's TE text does not draw in this client
		tf_chat_server::Note( tf_chat::Audience::One( i ), text );
		g_toldSlot[i] = true;
		told++;
	}
	if( told )
	{
		g_announceCount += told;
		ALERT( at_console, "TFGUNGAME announce type=%s humans=%d\n", tf_deathmatch_type::Word( MatchType()), told );
	}
}
}

bool KnifeStage( const CBasePlayer *pl )
{
	ITfGameMode *m = tf_mode::Active();
	int score = 0, limit = 0;
	return g_match && m && m->GunGameStanding( pl, score, limit ) && tf_gungame_rules::InKnifeStage( score, limit );
}

void EquipSpawn( CBasePlayer *pl, const char *why )
{
	const int s = Slot( pl );
	if( s < 0 )
		return;
	AnnounceToLateJoiner( pl );	// P15cz.3
	NoteLoadoutUnused( pl );
	bool knife = KnifeStage( pl );
	const char *reason = why;
	if( !knife && tf_loadout_server::CurrentMapRule() == tf_map_loadout::MapRule::MeleeOnly )
	{
		knife = true;
		reason = "melee-only-map";
		if( g_pending[s] > 0 )
			Advance( s, g_pending[s], g_last[s] );	// the knife is handed, the counted kills still move his memory (as Frame does)
	}
	int id = 0;
	int variant = tf_variant_pool_server::kDraw;
	const int pending = g_pending[s];
	g_pending[s] = 0;	// a knife-stage spawn drops them (the standing never goes down)
	if( !knife )
	{
		// P15dc.1 (O1, O2, D1.4): the first spawn of the match gets a new gun; a later spawn gets the kept gun, after the kills made at or after his death moved him on
		const bool first = g_last[s] == 0 && g_step[s] < 0;
		if( first )
		{
			if( g_order == tf_gungame_order::Order::Sequential )
			{
				g_step[s] = 0;
				id = SeqAt( 0 );	// O9: the first gun of the list
			}
			else
				id = DrawOne( 0 );	// R9
		}
		else
			id = g_last[s];
		if( pending > 0 )
		{
			ALERT( at_console, "TFGUNGAME spawn-apply player=%d pending=%d\n", s, pending );
			id = Advance( s, pending, id );
		}
		if( !first && pending <= 0 )
			variant = g_lastVar[s] - 1;	// P15db.5 (R6): the kept gun comes back with the variant it had
		reason = first ? "spawn-first" : ( pending > 0 ? "spawn-next" : "spawn-kept" );
		if( !first && pending <= 0 )
			ALERT( at_console, "TFGUNGAME keep player=%d weapon=%s order=%s step=%d\n", s, ClassOf( id ), tf_gungame_order::Word( g_order ), g_step[s] );
	}
	Reequip( pl, reason, knife, id, variant );	// P15db.5 (R6): the kept gun comes back with its variant
	if( KnifeStage( pl ))
	{
		ShowKnife( pl );	// D-GG5: every knife-stage spawn
		NoteKnifeEntry( pl );
	}
	else if( !knife )
		ShowRoll( pl, ClassOf( g_last[s] ), tf_variant_pool_server::NameOf( g_lastVar[s] - 1 ));
}

void OnKill( CBasePlayer *killer, const tf_gungame_rules::KillVerdict &v )
{
	const int s = Slot( killer );
	if( s < 0 || !g_match || !v.counts || !v.reroll )
		return;
#ifdef TF_DEV_TESTS
	BotGunsKill( killer );
	if( tf_dev_gungame_hold_cvar.value != 0.0f )
		return;
#endif
	if( g_pending[s] < tf_gungame_rules::kMaxPendingRolls )
		g_pending[s]++;
}

void OnDeath( CBasePlayer *victim )
{
	// P15dc.1 (O1, O2): a death changes nothing: the gun is kept and the kills queued (made in the same moment or by a grenade after his death) still count at his respawn
	(void)victim;
}

void OnMatchStart( void )
{
	ClearPlayers();	// O4: everybody starts over; the Sequential list is kept (the same list, step 0 for all)
	if( g_match )
		ALERT( at_console, "TFGUNGAME restart order=%s first=%s\n", tf_gungame_order::Word( g_order ), g_order == tf_gungame_order::Order::Sequential && g_seq.n > 0 ? ClassOf( g_seq.ids[0] ) : "-" );
	memset( g_knifeNoted, 0, sizeof( g_knifeNoted ));
	memset( g_knifeNotedTeam, 0, sizeof( g_knifeNotedTeam ));
	// P15cz.3 (D3.3): a Random match tells every human which kind it drew, once per map load. The first match start opens the announcement; a human is told as soon as his HUD runs
	// (at the match start of a new map the client is still loading: a message sent then is lost), so the first match start and the frames after it tell whoever is ready
	if( g_announced || !RandomAnnounced())
		return;
	g_announced = true;
	PollAnnounce();
}

void AnnounceToLateJoiner( CBasePlayer *pl )
{
	const int s = Slot( pl );
	if( s < 0 || !g_announced || g_toldSlot[s] )
		return;
	PollAnnounce();
}

void OnDisconnect( CBasePlayer *pl )
{
	const int s = Slot( pl );
	if( s < 0 )
		return;
	g_last[s] = 0;
	g_lastVar[s] = 0;
	g_step[s] = -1;
	g_pending[s] = 0;
	g_inKnife[s] = false;
	g_knifeNoted[s] = false;
	g_noted[s] = false;
	g_toldSlot[s] = false;
}

void Frame( void )
{
	if( g_announced )
		PollAnnounce();	// P15cz.3: a human whose HUD starts after the match start is told now
	if( !g_match )
		return;
#ifdef TF_DEV_TESTS
	BotGunsFrame();
#endif
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !pl || !pl->IsPlayer() || !pl->IsAlive())
			continue;
		if( KnifeStage( pl ))
		{
			g_pending[i] = 0;
			if( HasPoolGun( pl ))
			{
				int score = 0, limit = 0;
				tf_mode::Active()->GunGameStanding( pl, score, limit );
				ALERT( at_console, "TFGUNGAME knife-stage player=%d who=%s score=%d limit=%d\n", i, tf_mode::Active()->HasTeams() ? "team" : "player", score, limit );
				Reequip( pl, "knife-stage", true, 0 );
				ShowKnife( pl );
			}
			NoteKnifeEntry( pl );
			continue;
		}
		if( g_pending[i] == 0 )
			continue;
		const int n = g_pending[i];
		g_pending[i] = 0;
		const int id = Advance( i, n, g_last[i] );
		if( tf_loadout_server::CurrentMapRule() == tf_map_loadout::MapRule::MeleeOnly )
			Reequip( pl, "melee-only-map", true, 0 );
		else
		{
			Reequip( pl, "roll", false, id );
			ShowRoll( pl, ClassOf( id ), tf_variant_pool_server::NameOf( g_lastVar[i] - 1 ));	// a multi-kill shows only the last gun
		}
	}
}

int LastGun( int slot ) { return slot > 0 && slot < 33 ? g_last[slot] : 0; }

namespace
{
// at most one refusal line per second, whatever the item or the player
void LogRefuse( CBasePlayer *pl, const char *what, const char *via )
{
	static float s_next = 0.0f;
	if( gpGlobals->time >= s_next || gpGlobals->time < s_next - 5.0f )
	{
		s_next = gpGlobals->time + 1.0f;
		ALERT( at_console, "TFGUNGAME refuse player=%d item=%s via=%s why=gungame\n", pl ? pl->entindex() : 0, what ? what : "", via );
	}
}

bool DevGiving( void )
{
#ifdef TF_DEV_TESTS
	return g_devGive > 0;
#else
	return false;
#endif
}
}

bool RefusesPickup( CBasePlayer *pl, const char *what )
{
	if( !g_match || !pl || DevGiving() || !tf_gungame_rules::PickupRefused( what ))
		return false;
	LogRefuse( pl, what, "pickup" );
	return true;
}

bool RefusesDrop( CBasePlayer *pl, const char *what )
{
	if( !g_match || !pl || DevGiving())
		return false;
	LogRefuse( pl, what, "drop" );
	return true;
}

bool RefusesGive( CBasePlayer *pl )
{
#ifdef TF_DEV_TESTS
	if( g_match )
		ALERT( at_console, "TFGUNGAME give allowed player=%d why=test-build\n", pl ? pl->entindex() : 0 );
	return false;
#else
	if( !g_match )
		return false;
	LogRefuse( pl, "give", "give" );
	return true;
#endif
}

bool DeathDropsNothing( void ) { return g_match; }

bool BansFloorGuns( void ) { return g_match && !DevGiving() && !tf_vip_server::GrantActive(); }

void NoteLoadoutUnused( CBasePlayer *pl )
{
	const int s = Slot( pl );
	if( s < 0 || !g_match || IsBot( pl ) || g_noted[s] )
		return;
	const tf_loadout_choice::Loadout &l = pl->m_tfLoadout.parsed.loadout;
	bool extra = false;
	for( int k = 0; k < tf_loadout_choice::kSlotCount; k++ )
		if( l.slot[k] && (tf_loadout_choice::Slot)k != tf_loadout_choice::Slot::Melee )
			extra = true;
	for( int k = 0; k < tf_loadout_choice::kPackTypes; k++ )
		if( l.packs[k] > 0 )
			extra = true;
	if( !extra )
		return;
	g_noted[s] = true;
#ifdef TF_DEV_TESTS
	g_noteCount++;
#endif
	tf_chat_server::Note( tf_chat::Audience::One( s ), "Gun game: your loadout is not used" );
	ALERT( at_console, "TFGUNGAME note player=%d what=loadout\n", s );
}
}

#ifdef TF_DEV_TESTS
extern entvars_t *g_pevLastInflictor;

namespace tf_gungame_server
{
DevGiveScope::DevGiveScope() { g_devGive++; }
DevGiveScope::~DevGiveScope() { if( g_devGive > 0 ) g_devGive--; }
bool DevGiveActive( void ) { return g_devGive > 0; }
}

namespace tf_gungame_server
{
namespace
{
int g_pass = 0, g_fail = 0;
const char *g_stage = "";

void Check( bool ok, const char *name )
{
	( ok ? g_pass : g_fail )++;
	ALERT( at_console, "%s tf_test_gungame %s %s\n", ok ? "PASS" : "FAIL", g_stage, name );
}

CBasePlayer *Player( int i ) { CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i ); return p && p->IsPlayer() ? p : nullptr; }

int ActiveId( CBasePlayer *p ) { return p->m_pActiveItem ? p->m_pActiveItem->iWeaponID() : 0; }

int CountPoolGuns( CBasePlayer *p )
{
	int n = 0;
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = p->m_rgpPlayerItems[t]; it; it = it->m_pNext )
		{
			const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( it->iWeaponID());
			if( e && tf_gungame_rules::PoolClass( e->weaponClass ))
				n++;
		}
	return n;
}

int CountItems( CBasePlayer *p )
{
	int n = 0;
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = p->m_rgpPlayerItems[t]; it; it = it->m_pNext )
			n++;
	return n;
}

bool IsPoolId( int id )
{
	for( int i = 0; i < g_poolN; i++ )
		if( g_pool[i] == id )
			return true;
	return false;
}

bool FfaMode( void ) { return tf_mode::Active() && tf_mode::Active()->Kind() == tf_game_mode::Mode::FreeForAll; }

void Revive( CBasePlayer *p )
{
	p->pev->health = 100;
	p->pev->deadflag = DEAD_NO;
	p->pev->takedamage = DAMAGE_AIM;
	p->Spawn();
}

// the killer kills the victim through the real Killed -> PlayerKilled path with the real inflictor (his own entvars, as a bullet or a knife); killer null = the world
void Kill( CBasePlayer *killer, CBasePlayer *victim )
{
	if( !victim->IsAlive())
		Revive( victim );
	victim->pev->health = 0;
	entvars_t *k = killer ? killer->pev : VARS( INDEXENT( 0 ));
	g_pevLastInflictor = k;
	victim->Killed( k, GIB_NEVER );
	g_pevLastInflictor = nullptr;
}

int Score( CBasePlayer *p ) { int s = 0, l = 0; tf_mode::Active()->GunGameStanding( p, s, l ); return s; }
int Limit( CBasePlayer *p ) { int s = 0, l = 0; tf_mode::Active()->GunGameStanding( p, s, l ); return l; }

// the player's standing (frags in FFA, his team's kills in TDM; the other team 0)
void SetScore( CBasePlayer *p, int score )
{
	if( FfaMode())
	{
		p->pev->frags = (float)score;
		return;
	}
	tf_mode::Active()->DevGunGameSetScores( p->m_tfTeam == tf_teams::Team::Rebel ? score : 0, p->m_tfTeam == tf_teams::Team::SpecialForce ? score : 0 );
}

CBasePlayer *Bot( int nth, int team, bool sameTeam, CBasePlayer *than )
{
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = Player( i );
		if( !p || p == than || !IsBot( p ))
			continue;
		if( team >= 0 && ( (int)p->m_tfTeam == team ) != sameTeam )
			continue;
		if( n++ == nth )
			return p;
	}
	return nullptr;
}

bool KnifeOnly( CBasePlayer *p )
{
	return CountPoolGuns( p ) == 0 && CountItems( p ) == 1 && p->HasNamedPlayerItem( "weapon_knife" ) && p->m_pActiveItem && !strcmp( STRING( p->m_pActiveItem->pev->classname ), "weapon_knife" );
}

bool AllLimitsZero( CBasePlayer *p )
{
	for( int i = 0; i < tf_ammo::Count(); i++ )
	{
		const tf_ammo::AmmoType &a = tf_ammo::At( i );
		const int idx = CBasePlayer::GetAmmoIndex( a.name );
		if( !a.isGrenade && idx >= 0 && idx < MAX_AMMO_SLOTS && ( p->m_tfAmmoLimit[idx] != 0 || p->m_rgAmmo[idx] != 0 ))
			return false;
	}
	return true;
}

void ToGunStage( CBasePlayer *h )
{
	SetScore( h, 0 );
	Revive( h );	// a fresh spawn: the knife and a gun
}

void StageSpawn( CBasePlayer *h )
{
	Check( MatchOn(), "a Gun game match is on" );
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = Player( i );
		if( !p || !p->IsAlive())
			continue;
		const bool melee = tf_loadout_server::CurrentMapRule() == tf_map_loadout::MapRule::MeleeOnly;
		char name[64];
		snprintf( name, sizeof( name ), "player %d (%s): the knife and %s", i, IsBot( p ) ? "bot" : "human", melee ? "no gun (melee-only map)" : "exactly one pool gun in hand" );
		const bool knife = p->HasNamedPlayerItem( "weapon_knife" );
		const bool ok = melee ? ( knife && CountPoolGuns( p ) == 0 ) : ( knife && CountPoolGuns( p ) == 1 && IsPoolId( ActiveId( p )) && LastGun( i ) == ActiveId( p ));
		Check( ok, name );
		snprintf( name, sizeof( name ), "player %d: no grenade, no armour, %d items", i, CountItems( p ));
		Check( CountItems( p ) == ( melee ? 1 : 2 ) && p->pev->armorvalue == 0, name );
	}
}

void StageRoll( CBasePlayer *h )
{
	CBasePlayer *v = Bot( 0, FfaMode() ? -1 : (int)h->m_tfTeam, false, h );
	if( !v ) { Check( false, "needs a living bot (enemy)" ); return; }
	ToGunStage( h );
	int before = ActiveId( h );
	const int score = Score( h );
	Kill( h, v );
	Check( Score( h ) == score + 1, "a gun kill: the score is +1" );
	Frame();
	Check( ActiveId( h ) != before && IsPoolId( ActiveId( h )) && CountPoolGuns( h ) == 1 && h->HasNamedPlayerItem( "weapon_knife" ), "a gun kill: next frame a different pool gun in hand, one gun and the knife" );
	before = ActiveId( h );
	h->SelectItem( "weapon_knife", tf_weapon_switch::How::Instant );
	Kill( h, v );
	Frame();
	Check( Score( h ) == score + 2 && ActiveId( h ) != before && IsPoolId( ActiveId( h )), "a knife kill also rolls a new gun (score +2)" );
	SetScore( h, 0 );
}

void StageNoCount( CBasePlayer *h )
{
	CBasePlayer *a = Bot( 0, -1, true, h ), *b = Bot( 1, -1, true, h );
	if( !a || !b ) { Check( false, "needs two living bots" ); return; }
	ToGunStage( h );
	const int score = Score( h ), gun = ActiveId( h );
	Kill( nullptr, a );
	Frame();
	Check( Score( h ) == score && ActiveId( h ) == gun, "a world kill changes nobody's gun or score" );
	const int sa = Score( a ), ga = ActiveId( a );
	Kill( a, a );
	Frame();
	Check( Score( a ) == sa || !a->IsAlive(), "a suicide adds no score" );
	Revive( a );
	Revive( b );
	if( !FfaMode())
	{
		CBasePlayer *mate = Bot( 0, (int)a->m_tfTeam, true, a );
		if( mate )
		{
			const int s2 = Score( a );
			Kill( a, mate );
			Frame();
			Check( Score( a ) == s2, "a team kill adds no score" );
		}
		else
			ALERT( at_console, "SKIP tf_test_gungame nocount: no teammate bot for the team kill\n" );
	}
	(void)ga;
}

void StageMultiKill( CBasePlayer *h )
{
	ToGunStage( h );
	const int before = ActiveId( h );
	const int step0 = g_step[h->entindex()];
	g_pending[h->entindex()] = 3;
	Frame();
	if( g_order == tf_gungame_order::Order::Sequential )
	{
		Check( g_step[h->entindex()] == step0 + 3 && ActiveId( h ) == tf_gungame_rules::IdAt( g_seq, step0 + 3 ) && CountPoolGuns( h ) == 1, "three queued kills: three steps, he gets the gun he lands on" );
		return;
	}
	bool chain = g_rollTraceN == 3 && g_rollTrace[0] != before && g_rollTrace[1] != g_rollTrace[0] && g_rollTrace[2] != g_rollTrace[1];
	Check( chain, "three queued rolls: three draws, none equal to its predecessor" );
	Check( ActiveId( h ) == g_rollTrace[2] && LastGun( h->entindex()) == g_rollTrace[2] && CountPoolGuns( h ) == 1, "the last roll is kept and in hand" );
}

void StageKnifeFfa( CBasePlayer *h )
{
	if( !FfaMode()) { Check( false, "needs Free For All" ); return; }
	CBasePlayer *v = Bot( 0, -1, true, h );
	if( !v ) { Check( false, "needs a living bot" ); return; }
	Revive( h );
	const int lim = Limit( h );
	SetScore( h, lim - 2 );
	Kill( h, v );
	Check( Score( h ) == lim - 1, "a gun kill at limit - 2 goes to limit - 1" );
	Kill( h, v );
	Check( Score( h ) == lim - 1, "a second gun kill before the strip is not counted (not-knife-at-stage)" );
	Frame();
	Check( KnifeOnly( h ) && AllLimitsZero( h ), "next frame: knife only, reserve 0, every ammo limit 0" );
	Kill( v, h );
	Revive( h );
	Check( KnifeOnly( h ) && Score( h ) == lim - 1, "dying in the knife stage: respawns knife only, the score stays" );
	Kill( h, v );
	Check( tf_mode::Active()->IsMatchWinningKill( h ), "a knife kill at limit - 1 reaches the frag limit (match won)" );
	SetScore( h, 0 );
	Revive( h );
}

void StageKnifeTdm( CBasePlayer *h )
{
	if( FfaMode()) { Check( false, "needs Team Deathmatch" ); return; }
	CBasePlayer *mate = Bot( 0, (int)h->m_tfTeam, true, h ), *enemy = Bot( 0, (int)h->m_tfTeam, false, h );
	if( !mate || !enemy ) { Check( false, "needs a bot on each team" ); return; }
	Revive( h );
	const int lim = Limit( h );
	SetScore( h, lim - 2 );
	Revive( mate );
	Kill( mate, enemy );
	Check( Score( h ) == lim - 1, "a teammate's kill takes the team to limit - 1" );
	Frame();
	Check( KnifeOnly( h ) && KnifeOnly( mate ), "next frame every living member of the team is knife only" );
	Kill( enemy, mate );
	Revive( mate );
	Check( KnifeOnly( mate ), "a member who dies respawns knife only" );
	{
		Revive( enemy );
		Revive( mate );
		Frame();
		const int g = ActiveId( enemy );
		Kill( enemy, mate );
		Frame();
		Check( ActiveId( enemy ) != g && CountPoolGuns( enemy ) == 1, "a kill by the other team still rolls its killer" );
	}
	Kill( h, enemy );
	Check( tf_mode::Active()->IsMatchWinningKill( h ), "only a knife kill of that team reaches the kill limit" );
	SetScore( h, 0 );
	Revive( h );
}

void StageCarry( CBasePlayer *h )
{
	const int ai = CBasePlayer::GetAmmoIndex( "556nato" ), a9 = CBasePlayer::GetAmmoIndex( "9mm" );
	CBasePlayer *targets[2] = { h, Bot( 0, -1, true, h ) };
	for( int t = 0; t < 2; t++ )
	{
		CBasePlayer *p = targets[t];
		if( !p ) continue;
		ToGunStage( p );
		const char *who = t ? "bot" : "human";
		char name[96];
		int lim1 = 0, lim2 = 0;
		CVAR_SET_STRING( "tf_dev_gungame_force", "weapon_m4a1" );
		g_pending[p->entindex()] = 1;
		Frame();
		lim1 = p->m_tfAmmoLimit[ai];
		snprintf( name, sizeof( name ), "%s: M4A1 roll: reserve %d = limit %d (the shared spare rule), never 0", who, p->m_rgAmmo[ai], lim1 );
		Check( lim1 > 0 && p->m_rgAmmo[ai] == lim1, name );
		CVAR_SET_STRING( "tf_dev_gungame_force", "weapon_famasg2" );
		g_pending[p->entindex()] = 1;
		Frame();
		lim2 = p->m_tfAmmoLimit[ai];
		const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( "weapon_famasg2" );
		snprintf( name, sizeof( name ), "%s: FAMAS roll: limit %d equals the M4A1 roll's %d, below the sum, m_tfMagGuns = its own spare", who, lim2, lim1 );
		Check( lim2 == lim1 && lim2 < lim1 * 2 && p->m_tfMagGuns[ai] == tf_magazines::SpareRounds( e->classname ) && p->m_rgAmmo[ai] == lim2, name );
		bool others = true;
		for( int i = 0; i < tf_ammo::Count(); i++ )
		{
			const tf_ammo::AmmoType &a = tf_ammo::At( i );
			const int idx = CBasePlayer::GetAmmoIndex( a.name );
			if( !a.isGrenade && idx >= 0 && idx != ai && p->m_tfAmmoLimit[idx] != 0 )
				others = false;
		}
		Check( others, "every other ammo type's limit is 0" );
		CVAR_SET_STRING( "tf_dev_gungame_force", "weapon_glock18" );
		g_pending[p->entindex()] = 1;
		Frame();
		snprintf( name, sizeof( name ), "%s: Glock 18 roll: 5.56 limit 0, 9x19 limit %d = reserve %d", who, p->m_tfAmmoLimit[a9], p->m_rgAmmo[a9] );
		Check( p->m_tfAmmoLimit[ai] == 0 && p->m_tfAmmoLimit[a9] > 0 && p->m_rgAmmo[a9] == p->m_tfAmmoLimit[a9], name );
		// P15cz.7: the floors of the shared spare rule (M4A1 90, then FAMAS 90 never 180, Glock 120, M3 56, Scout 90)
		snprintf( name, sizeof( name ), "%s: floors: M4A1 %d, FAMAS %d (want 90 / 90), Glock %d (want 120)", who, lim1, lim2, p->m_tfAmmoLimit[a9] );
		Check( lim1 == 90 && lim2 == 90 && p->m_tfAmmoLimit[a9] == 120 && p->m_rgAmmo[a9] == 120, name );
		const int a12 = CBasePlayer::GetAmmoIndex( "12gauge" ), a762 = CBasePlayer::GetAmmoIndex( "762nato" );
		CVAR_SET_STRING( "tf_dev_gungame_force", "weapon_m3" );
		g_pending[p->entindex()] = 1;
		Frame();
		const int m3 = p->m_tfAmmoLimit[a12], m3r = p->m_rgAmmo[a12];
		CVAR_SET_STRING( "tf_dev_gungame_force", "weapon_scout" );
		g_pending[p->entindex()] = 1;
		Frame();
		snprintf( name, sizeof( name ), "%s: M3 roll 12-gauge limit %d reserve %d (want 56 / 56), Scout roll 7.62 NATO limit %d (want 90), 12-gauge back to %d", who, m3, m3r, p->m_tfAmmoLimit[a762], p->m_tfAmmoLimit[a12] );
		Check( m3 == 56 && m3r == 56 && p->m_tfAmmoLimit[a762] == 90 && p->m_rgAmmo[a762] == 90 && p->m_tfAmmoLimit[a12] == 0, name );
	}
	CVAR_SET_STRING( "tf_dev_gungame_force", "" );
}

void StageJoin( CBasePlayer *h )
{
	if( FfaMode()) { Check( false, "needs Team Deathmatch" ); return; }
	CBasePlayer *b = Bot( 0, (int)h->m_tfTeam, false, h );
	if( !b ) { Check( false, "needs a bot on the other team" ); return; }
	const int lim = Limit( h );
	const tf_teams::Team home = b->m_tfTeam, away = h->m_tfTeam;
	SetScore( h, lim - 1 );	// h's team at limit - 1, the other team 0
	tf_mode::Active()->RequestTeam( b, (int)away, "bot" );
	Revive( b );
	Check( b->m_tfTeam == away && KnifeOnly( b ), "a bot moved to the team at limit - 1 spawns knife only" );
	tf_mode::Active()->RequestTeam( b, (int)home, "bot" );
	Revive( b );
	Check( b->m_tfTeam == home && CountPoolGuns( b ) == 1, "moved back, he spawns with a gun" );
	SetScore( h, 0 );
	Revive( h );
}

// P15cz.5: the centre lines and the chat notes
void StageNotes( CBasePlayer *h )
{
	Revive( h );
	char want[64];
	g_lineCount = 0;
	g_pending[h->entindex()] = 3;	// a multi-kill: one line, the last gun
	Frame();
	const tf_loadout_choice::Choice *c = tf_loadout_choice::FindByClassname( ClassOf( LastGun( h->entindex())));
	tf_gungame_rules::RollTextWithVariant( c ? c->displayName : "", tf_variant_pool_server::NameOf( g_lastVar[h->entindex()] - 1 ), want, sizeof( want ));	// P15db.5: a pool variant shows "(ACOG)"
	Check( g_lineCount == 1 && !strcmp( g_lastLine, want ) && c, "three queued rolls: one line, 'New weapon: <display name of the last gun>'" );
	Revive( h );
	Check( g_lineCount == 2 && !strncmp( g_lastLine, "New weapon: ", 12 ), "a spawn shows the roll line" );
	CBasePlayer *b = Bot( 0, -1, true, h );
	if( b )
	{
		const int before = g_lineCount;
		g_pending[b->entindex()] = 1;
		Revive( b );
		Frame();
		Check( g_lineCount == before, "a bot gets no line" );
	}
	const int lim = Limit( h );
	memset( g_knifeNoted, 0, sizeof( g_knifeNoted ));
	memset( g_knifeNotedTeam, 0, sizeof( g_knifeNotedTeam ));
	g_knifeLineCount = g_noteKnifeCount = 0;
	SetScore( h, lim - 1 );
	Frame();
	Check( KnifeOnly( h ) && g_knifeLineCount == 1 && !strcmp( g_lastLine, "Knife only: one kill to win" ), "entering the knife stage: the knife line" );
	Check( g_noteKnifeCount == 1, FfaMode() ? "one chat note '<name> is on the knife'" : "one chat note '<team> is on the knife'" );
	Frame();
	Revive( h );
	Check( g_knifeLineCount == 2 && g_noteKnifeCount == 1, "a knife-only respawn shows the knife line again, no second chat note" );
	if( !FfaMode())
	{
		CBasePlayer *mate = Bot( 0, (int)h->m_tfTeam, true, h );
		if( mate )
		{
			Revive( mate );
			Frame();
			Check( g_noteKnifeCount == 1, "TDM: a teammate of the team on the knife adds no second note" );
		}
	}
	SetScore( h, 0 );
	Revive( h );
}

void StageDefault( CBasePlayer *h )
{
	Check( !MatchOn(), "no Gun game match (tf_deathmatch_type default)" );
	Check( h->m_tfLoadout.hasGiven, "a spawn gives the loadout as today (TFLOADOUT equip ran)" );
	Check( g_lineCount == 0 && g_noteKnifeCount == 0, "P15cz.5: no Gun game line or note in a Default match" );
}

void StageNoLoadout( CBasePlayer *h )
{
	Check( tf_mode::Active()->AllowsLoadoutChange( h ) == !MatchOn(), "the B loadout change is refused in a Gun game match and allowed otherwise" );
}


int CountNear( const Vector &at, float radius, const char *prefix )
{
	int n = 0;
	for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityInSphere( e, at, radius )) != nullptr; )
		if( e->pev && !( e->pev->flags & FL_KILLME ) && !strncmp( STRING( e->pev->classname ), prefix, strlen( prefix )))
			n++;
	return n;
}

CBaseEntity *Spawn( const char *cls, const Vector &at )
{
	CBaseEntity *e = CreateEntityByName( cls );
	if( !e )
		return nullptr;
	e->SetAbsOrigin( at );
	DispatchSpawn( e->edict());
	return e;
}

bool Gone( CBaseEntity *e ) { return !e || !e->pev || ( e->pev->flags & FL_KILLME ) != 0; }

void StageExtras( CBasePlayer *h )
{
	tf_loadout_choice::Loadout l = {};
	l.slot[(int)tf_loadout_choice::Slot::Primary] = tf_loadout_choice::FindByClassname( "weapon_m4a1" );
	l.slot[(int)tf_loadout_choice::Slot::Secondary] = tf_loadout_choice::FindByClassname( "weapon_hkusp" );
	l.slot[(int)tf_loadout_choice::Slot::Melee] = tf_loadout_choice::FindByClassname( "weapon_knife" );
	l.slot[(int)tf_loadout_choice::Slot::Explosive] = tf_loadout_choice::FindByClassname( "weapon_m61" );
	l.count[(int)tf_loadout_choice::Slot::Explosive] = 2;
	l.slot[(int)tf_loadout_choice::Slot::Flash] = tf_loadout_choice::FindByClassname( "weapon_flashbang" );
	l.count[(int)tf_loadout_choice::Slot::Flash] = 1;
	l.slot[(int)tf_loadout_choice::Slot::Armor] = tf_loadout_choice::FindByClassname( "item_assaultsuit" );
	l.packs[2] = 2;
	char wire[96];
	Check( tf_loadout_choice::BuildWire( l, wire, sizeof( wire )) > 0, "the scratch profile builds" );
	char *info = g_engfuncs.pfnGetInfoKeyBuffer( h->edict());
	if( info )
		g_engfuncs.pfnSetClientKeyValue( h->entindex(), info, (char *)tf_loadout_choice::kUserInfoKey, wire );
	tf_loadout_server::OnUserInfo( h, wire, "test" );
	const char *before = h->m_tfLoadout.raw;
	char saved[80];
	snprintf( saved, sizeof( saved ), "%s", before );
	g_noted[h->entindex()] = false;
	g_noteCount = 0;
	CVAR_SET_STRING( "tf_dev_gungame_force", "weapon_glock18" );
	for( int k = 0; k < 3; k++ )
		Revive( h );
	CVAR_SET_STRING( "tf_dev_gungame_force", "" );
	const int m61 = CBasePlayer::GetAmmoIndex( "m61" ), fb = CBasePlayer::GetAmmoIndex( "flashbang" ), a556 = CBasePlayer::GetAmmoIndex( "556nato" );
	char name[128];
	snprintf( name, sizeof( name ), "after 3 spawns with a full profile: %d items (knife + one gun), armour %.0f", CountItems( h ), h->pev->armorvalue );
	Check( CountItems( h ) == 2 && h->pev->armorvalue == 0 && h->HasNamedPlayerItem( "weapon_knife" ), name );
	Check( !h->HasNamedPlayerItem( "weapon_m61" ) && !h->HasNamedPlayerItem( "weapon_flashbang" ) && ( m61 < 0 || h->m_rgAmmo[m61] == 0 ) && ( fb < 0 || h->m_rgAmmo[fb] == 0 ), "no grenade item and no grenade ammo" );
	snprintf( name, sizeof( name ), "no pack rounds: 5.56 reserve %d limit %d", a556 >= 0 ? h->m_rgAmmo[a556] : -1, a556 >= 0 ? h->m_tfAmmoLimit[a556] : -1 );
	Check( a556 < 0 || ( h->m_rgAmmo[a556] == 0 && h->m_tfAmmoLimit[a556] == 0 ), name );
	snprintf( name, sizeof( name ), "the chat note was sent %d time(s) over three spawns (want 1)", g_noteCount );
	Check( g_noteCount == 1, name );
	Check( !strcmp( h->m_tfLoadout.raw, saved ), "his saved loadout (raw _tfl) is unchanged" );
	Check( tf_loadout_choice::ParseWire( saved, nullptr ).loadout.packs[2] == 2, "the parsed loadout still holds the two packs" );
	tf_loadout_server::OnUserInfo( h, "", "test" );
	if( info )
		g_engfuncs.pfnSetClientKeyValue( h->entindex(), info, (char *)tf_loadout_choice::kUserInfoKey, (char *)"" );
}

void StageDrop( CBasePlayer *h )
{
	ToGunStage( h );
	const int boxes = CountNear( h->pev->origin, 512, "weaponbox" );
	const int items = CountItems( h );
	CBasePlayerItem *gun = h->m_pActiveItem;
	Check( gun && !h->TF_DropItem( gun, false ) && CountItems( h ) == items && h->m_pActiveItem == gun, "the gun: TF_DropItem refused, still in hand" );
	Check( !h->TF_DropItem( gun, true ) && CountItems( h ) == items, "the gun: a drop with the reserve is refused too" );
	h->DropPlayerItem( nullptr, false );
	h->DropPlayerItem( nullptr, true );
	Check( CountItems( h ) == items && CountNear( h->pev->origin, 512, "weaponbox" ) == boxes, "the G tap and hold (DropPlayerItem): nothing dropped, no weaponbox" );
	h->SelectItem( "weapon_knife", tf_weapon_switch::How::Instant );
	CBasePlayerItem *knife = h->m_pActiveItem;
	Check( knife && !h->TF_DropItem( knife, false ) && h->HasNamedPlayerItem( "weapon_knife" ) && CountNear( h->pev->origin, 512, "weaponbox" ) == boxes, "the knife: nothing happens" );
}

void StageDeath( CBasePlayer *h )
{
	CBasePlayer *v = Bot( 0, FfaMode() ? -1 : (int)h->m_tfTeam, false, h );
	if( !v ) { Check( false, "needs a living bot (enemy)" ); return; }
	Revive( v );
	const Vector at = v->pev->origin;
	const int boxes = CountNear( at, 256, "weaponbox" ), ammo = CountNear( at, 256, "ammo_" );
	Check( DeathDropsNothing() && g_pGameRules->DeadPlayerWeapons( v ) == GR_PLR_DROP_GUN_NO && g_pGameRules->DeadPlayerAmmo( v ) == GR_PLR_DROP_AMMO_NO, "the rules say: no weapon drop, no ammo drop" );
	Kill( h, v );
	v->PackDeadPlayerItems();	// the death think does this a moment later; run it now
	Check( CountNear( at, 256, "weaponbox" ) == boxes && CountNear( at, 256, "ammo_" ) == ammo, "a kill left no weaponbox and no loose ammo within 256 u" );
	Check( CountItems( v ) == 0, "the victim's weapons are gone" );
	Revive( v );
}

void StagePickup( CBasePlayer *h )
{
	ToGunStage( h );
	CBasePlayer *bot = Bot( 0, -1, true, h );
	const int items = CountItems( h );
	const int boxes = CountNear( h->pev->origin, 512, "weaponbox" );
	CBaseEntity *ak = Spawn( "weapon_ak47", h->pev->origin );
	DispatchTouch( ak->edict(), h->edict());
	Check( !Gone( ak ) && !h->HasNamedPlayerItem( "weapon_ak47" ) && CountItems( h ) == items, "a weapon_ak47 touched by the human: refused, it stays on the floor" );
	if( bot )
	{
		ak->SetAbsOrigin( bot->pev->origin );
		const int bi = CountItems( bot );
		DispatchTouch( ak->edict(), bot->edict());
		Check( !Gone( ak ) && !bot->HasNamedPlayerItem( "weapon_ak47" ) && CountItems( bot ) == bi, "the same weapon touched by a bot: refused too" );
	}
	UTIL_Remove( ak );
	CBaseEntity *box = CreateEntityByName( "weaponbox" );	// with an owner, or the map-box rule removes it at spawn
	box->pev->owner = bot ? bot->edict() : nullptr;
	box->SetAbsOrigin( h->pev->origin );
	DispatchSpawn( box->edict());
	DispatchTouch( box->edict(), h->edict());
	Check( !Gone( box ) && CountItems( h ) == items, "a weaponbox touched: refused, it stays" );
	UTIL_Remove( box );
	CBaseEntity *suit = Spawn( "item_battery", h->pev->origin );
	if( suit )
	{
		const float arm = h->pev->armorvalue;
		DispatchTouch( suit->edict(), h->edict());
		Check( h->pev->armorvalue == arm, "map armour: refused" );
		UTIL_Remove( suit );
	}
	Check( tf_vip_server::RefusesPickup( h, "armoury_entity" ) && tf_vip_server::RefusesPickup( h, "item_kevlar" ) && tf_vip_server::RefusesPickup( h, "item_assaultsuit" ) && !tf_vip_server::RefusesPickup( h, "item_healthkit" )
		&& !tf_vip_server::RefusesPickup( h, "ammo_556nato" ), "armoury and armour refused, health kit and ammo allowed" );
	Check( tf_vip_server::PickupBanned( h, 1 ) , "the bot searches ignore every gun (PickupBanned)" );
	Check( CountNear( h->pev->origin, 512, "weaponbox" ) == boxes, "no weaponbox was made" );
}

void StageAmmo( CBasePlayer *h )
{
	ToGunStage( h );
	CVAR_SET_STRING( "tf_dev_gungame_force", "weapon_m4a1" );
	g_pending[h->entindex()] = 1;
	Frame();
	CVAR_SET_STRING( "tf_dev_gungame_force", "" );
	const int a556 = CBasePlayer::GetAmmoIndex( "556nato" ), a45 = CBasePlayer::GetAmmoIndex( "45acp" );
	const int limit = h->m_tfAmmoLimit[a556];
	h->m_rgAmmo[a556] = 0;
	char name[128];
	for( int k = 0; k < 6; k++ )
	{
		CBaseEntity *e = Spawn( "ammo_556nato", h->pev->origin );
		DispatchTouch( e->edict(), h->edict());
		UTIL_Remove( e );
		if( h->m_rgAmmo[a556] > limit )
			break;
	}
	snprintf( name, sizeof( name ), "5.56 boxes refill the M4A1's reserve to the limit %d and no further (reserve %d)", limit, h->m_rgAmmo[a556] );
	Check( limit > 0 && h->m_rgAmmo[a556] == limit, name );
	const int before = a45 >= 0 ? h->m_rgAmmo[a45] : 0;
	CBaseEntity *e = Spawn( "ammo_45acp", h->pev->origin );
	DispatchTouch( e->edict(), h->edict());
	UTIL_Remove( e );
	Check( a45 < 0 || h->m_rgAmmo[a45] == before, "a .45 ACP box gives nothing to an M4A1 player (type limit 0)" );
}

void StageGive( CBasePlayer *h )
{
	ToGunStage( h );
	const int items = CountItems( h );
	Check( !RefusesGive( h ), "the test build never refuses give" );
	{
		DevGiveScope g;
		const tf_weapon_registry::WeaponEntry *awp = tf_weapon_registry::Resolve( "weapon_awp" );
		if( awp )
			h->TF_GiveWeapon( *awp );	// what the give command does
	}
	Check( h->HasNamedPlayerItem( "weapon_awp" ) && CountItems( h ) >= items, "give weapon_awp works in the test build (DevGiveScope, why=test-build)" );
	{
		DevGiveScope g;
		CBasePlayerItem *awp = nullptr;
		for( int t = 0; t < MAX_ITEM_TYPES; t++ )
			for( CBasePlayerItem *it = h->m_rgpPlayerItems[t]; it; it = it->m_pNext )
				if( FClassnameIs( it->pev, "weapon_awp" ))
					awp = it;
		Check( awp && !tf_vip_server::RefusesDrop( h, "weapon_awp" ) == true, "inside the DevGiveScope the drop refusal stands down" );
	}
	Check( tf_vip_server::RefusesDrop( h, "weapon_awp" ), "outside it the drop is refused again" );
	Revive( h );
}

// a Default match (tf_deathmatch_type default): the drop makes a weaponbox, the death leaves one, the pick-up works, armour and ammo as today
void StageNoExtras( CBasePlayer *h )
{
	Check( !MatchOn() && !DeathDropsNothing(), "no Gun game match" );
	Check( !tf_vip_server::RefusesPickup( h, "weaponbox" ) && !tf_vip_server::RefusesPickup( h, "armoury_entity" ) && !tf_vip_server::RefusesDrop( h, "weapon_ak47" ), "no Gun game refusal of a pick-up or a drop" );
	Check( g_pGameRules->DeadPlayerWeapons( h ) == GR_PLR_DROP_GUN_TF && g_pGameRules->DeadPlayerAmmo( h ) == GR_PLR_DROP_AMMO_ACTIVE, "the death drop rules are today's" );
	Check( !tf_vip_server::PickupBanned( h, 1 ), "the bots' pick-up searches are untouched" );
	h->GiveNamedItem( "weapon_ak47" );
	const int boxes = CountNear( h->pev->origin, 512, "weaponbox" );
	h->SelectItem( "weapon_ak47", tf_weapon_switch::How::Instant );
	h->DropPlayerItem( nullptr, false );
	Check( CountNear( h->pev->origin, 512, "weaponbox" ) > boxes, "the drop makes a weaponbox as today" );
	CBasePlayer *v = Bot( 0, FfaMode() ? -1 : (int)h->m_tfTeam, false, h );
	if( v )
	{
		Revive( v );
		const int b2 = CountNear( v->pev->origin, 256, "weaponbox" );
		Kill( h, v );
		v->PackDeadPlayerItems();	// the death think does this a moment later; run it now
		Check( CountNear( v->pev->origin, 256, "weaponbox" ) > b2, "a death leaves a weaponbox as today" );
		Revive( v );
	}
}

// P15cz.3: tf_test_gungame random: the draw gives both kinds, the resolved kind is never Random, and a Random map load announced its pick once (run on a map loaded with tf_deathmatch_type random)
void StageRandom( CBasePlayer *h )
{
	(void)h;
	int n[3] = { 0, 0, 0 };
	for( int i = 0; i < 40; i++ )
		n[(int)tf_deathmatch_type::Resolve( tf_deathmatch_type::DeathmatchType::Random, RANDOM_FLOAT( 0.0f, 1.0f ))]++;
	Check( n[0] > 0 && n[1] > 0 && n[2] == 0, "40 draws of Random give both Default and Gun game" );
	Check( MatchType() != tf_deathmatch_type::DeathmatchType::Random && MatchType() != tf_deathmatch_type::DeathmatchType::Count, "the resolved kind of the map is never Random" );
	Check( RequestedType() == tf_deathmatch_type::DeathmatchType::Random, "the map was loaded with tf_deathmatch_type random (requested=random)" );
	Check( g_randomDrawn && g_announced && g_announceCount >= 1, "a Random map load announced its pick to the human" );
	{
		// P15dc.2 (D2.13, O12): the announcement names the order when Random drew Gun game
		char text[48];
		AnnounceText( text, sizeof( text ));
		const std::string want = MatchType() == tf_deathmatch_type::DeathmatchType::GunGame ? std::string( "Sub game play: Gun game (" ) + tf_gungame_order::Label( MatchOrder()) + ")" : std::string( "Sub game play: Default" );
		ALERT( at_console, "TFGUNGAME randomtest announce=\"%s\"\n", text );
		Check( want == text, "the announcement text names the order when Random drew Gun game (Sub game play: Gun game (Sequential) / (Random)), else Default" );
	}
	bool once = true;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
		if( g_toldSlot[i] != ( Player( i ) && !IsBot( Player( i )) && g_toldSlot[i] ))
			once = false;
	Check( once, "only humans were told" );
	ALERT( at_console, "TFGUNGAME randomtest type=%s announced=%d count=%d\n", tf_deathmatch_type::Word( MatchType()), g_announced ? 1 : 0, g_announceCount );
}

// P15cz.4 (D4.7): tf_test_gungame botguns [seconds]: every pool gun is handed to the living bots in turn (Free For All); a gun passes with one kill, else one hit and a shot
// (a gun that fails is tried up to 3 times); a test bot's kills never re-roll it (tf_dev_gungame_hold) and its frags stay 0. Driven by Frame().
struct BotGunAsg { int gun = -1; float start = 0.0f; int lastClip = -1; bool wasReload = false; int shots = 0, hits = 0, kills = 0, reloads = 0; };
struct BotGunRes { bool done = false, pass = false; int tries = 0, shots = 0, hits = 0, kills = 0, zoomed = 0, switches = 0, reloads = 0; };
struct BotGunsState
{
	bool on = false;
	float per = 40.0f, startedAt = 0.0f;
	BotGunRes res[tf_gungame_rules::kMaxPool];
	BotGunAsg asg[33];
	int n = 0;
} g_bg;

int PoolIndexOf( int id ) { for( int i = 0; i < g_bg.n; i++ ) if( g_pool[i] == id ) return i; return -1; }

CBasePlayerItem *ItemOf( CBasePlayer *pl, int id )
{
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
			if( it->iWeaponID() == id )
				return it;
	return nullptr;
}

int ClipOf( CBasePlayerItem *it )
{
	CBasePlayerWeapon *w = it ? (CBasePlayerWeapon *)it->GetWeaponPtr() : nullptr;
	return ( w && w->m_pWeaponContext ) ? w->m_pWeaponContext->m_iClip : -1;
}

void BotGunsFinish( int slot, bool timedOut )
{
	BotGunAsg &a = g_bg.asg[slot];
	if( a.gun < 0 )
		return;
	BotGunRes &r = g_bg.res[a.gun];
	CBasePlayer *pl = Player( slot );
	CTfBot *b = pl ? tf_bot_manager::Find( slot ) : nullptr;
	r.tries++;
	r.shots = a.shots; r.hits = a.hits; r.kills = a.kills; r.reloads = a.reloads;
	r.zoomed = b ? b->Tactics().firesZoomed : 0;
	r.switches = b ? b->Tactics().switches : 0;
	r.pass = a.kills > 0 || ( a.hits > 0 && a.shots > 0 );
	if( r.pass || r.tries >= 3 )
		r.done = true;
	ALERT( at_console, "TFBOTGG botgun weapon=%s bot=%d shots=%d hits=%d kills=%d zoomed=%d mode-switches=%d reloads=%d tries=%d%s result=%s\n", ClassOf( g_pool[a.gun] ), slot, a.shots, a.hits, a.kills, r.zoomed, r.switches, a.reloads,
		r.tries, timedOut ? " timeout=1" : "", r.pass ? "pass" : "fail" );
	a = BotGunAsg();
}

bool BotGunsAssign( CBasePlayer *pl )
{
	const int slot = pl->entindex();
	bool taken[tf_gungame_rules::kMaxPool] = {};
	for( int i = 1; i < 33; i++ )
		if( g_bg.asg[i].gun >= 0 )
			taken[g_bg.asg[i].gun] = true;
	int pick = -1;
	for( int i = 0; i < g_bg.n; i++ )
		if( !g_bg.res[i].done && !taken[i] && ( pick < 0 || g_bg.res[i].tries < g_bg.res[pick].tries ))
			pick = i;
	if( pick < 0 )
		return false;
	Reequip( pl, "botguns", false, g_pool[pick] );
	BotGunAsg &a = g_bg.asg[slot];
	a = BotGunAsg();
	a.gun = pick;
	a.start = gpGlobals->time;
	a.lastClip = ClipOf( ItemOf( pl, g_pool[pick] ));
	if( CTfBot *b = tf_bot_manager::Find( slot ))
		b->TestResetTactics();
	ALERT( at_console, "TFBOTGG botgun-assign weapon=%s bot=%d try=%d\n", ClassOf( g_pool[pick] ), slot, g_bg.res[pick].tries + 1 );
	return true;
}

void BotGunsHit( CBasePlayer *attacker, float damage )
{
	const int s = Slot( attacker );
	if( !g_bg.on || s < 0 || !( damage > 0.0f ) || g_bg.asg[s].gun < 0 || !attacker->m_pActiveItem || attacker->m_pActiveItem->iWeaponID() != g_pool[g_bg.asg[s].gun] )
		return;
	g_bg.asg[s].hits++;
}

void BotGunsKill( CBasePlayer *killer )
{
	const int s = Slot( killer );
	if( !g_bg.on || s < 0 || g_bg.asg[s].gun < 0 || !killer->m_pActiveItem || killer->m_pActiveItem->iWeaponID() != g_pool[g_bg.asg[s].gun] )
		return;
	g_bg.asg[s].kills++;
}

void BotGunsFrame( void )
{
	if( !g_bg.on )
		return;
	const float now = gpGlobals->time;
	bool busy = false, any = false;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *pl = Player( i );
		if( !pl || !IsBot( pl ) || !tf_bot_manager::Find( i ))
			continue;
		any = true;
		pl->pev->frags = 0.0f;		// a test bot never reaches the knife stage
		BotGunAsg &a = g_bg.asg[i];
		if( a.gun >= 0 )
		{
			if( !pl->IsAlive())
			{
				a.start = now;	// the time of a dead bot does not count
				busy = true;
				continue;
			}
			const int id = g_pool[a.gun];
			CBasePlayerItem *it = ItemOf( pl, id );
			if( !it )
				Reequip( pl, "botguns-respawn", false, id );	// the respawn gave another random gun: the assigned one again
			it = ItemOf( pl, id );
			const int clip = ClipOf( it );
			if( clip >= 0 && a.lastClip >= 0 && clip < a.lastClip )
				a.shots += a.lastClip - clip;
			a.lastClip = clip;
			CBasePlayerWeapon *w = it ? (CBasePlayerWeapon *)it->GetWeaponPtr() : nullptr;
			const bool rel = w && w->m_pWeaponContext && w->m_pWeaponContext->m_fInReload;
			if( rel && !a.wasReload )
				a.reloads++;
			a.wasReload = rel;
			if( a.kills > 0 )
				BotGunsFinish( i, false );
			else if( now - a.start >= g_bg.per )
				BotGunsFinish( i, true );
			else
			{
				busy = true;
				continue;
			}
		}
		if( pl->IsAlive() && BotGunsAssign( pl ))
			busy = true;
	}
	bool left = false;
	for( int i = 0; i < g_bg.n; i++ )
		if( !g_bg.res[i].done )
			left = true;
	if(( !left && !busy ) || !any || now - g_bg.startedAt > g_bg.per * ( g_bg.n + 4 ))
	{
		int passed = 0;
		char failed[512] = "";
		for( int i = 0; i < g_bg.n; i++ )
		{
			if( g_bg.res[i].pass )
				passed++;
			else
				snprintf( failed + strlen( failed ), sizeof( failed ) - strlen( failed ), "%s%s", failed[0] ? "," : "", ClassOf( g_pool[i] ));
		}
		ALERT( at_console, "TFBOTGG botguns passed=%d/%d failed=%s\n", passed, g_bg.n, failed[0] ? failed : "none" );
		g_bg.on = false;
		CVAR_SET_FLOAT( "tf_dev_gungame_hold", 0.0f );
	}
}

void StageBotGuns( CBasePlayer *h )
{
	(void)h;
	if( g_bg.on )
	{
		Check( false, "botguns already running" );
		return;
	}
	int bots = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
		if( Player( i ) && IsBot( Player( i )) && tf_bot_manager::Find( i ))
			bots++;
	Check( FfaMode() && bots >= 2 && g_poolN > 0, "Free For All with at least 2 bots and a pool" );
	if( !FfaMode() || bots < 2 || g_poolN <= 0 )
		return;
	g_bg = BotGunsState();
	g_bg.n = g_poolN;
	const float sec = (float)atof( CMD_ARGV( 2 ));
	g_bg.per = sec > 1.0f ? sec : 40.0f;
	g_bg.startedAt = gpGlobals->time;
	g_bg.on = true;
	CVAR_SET_FLOAT( "tf_dev_gungame_hold", 1.0f );
	ALERT( at_console, "TFBOTGG botguns start guns=%d bots=%d seconds=%.0f\n", g_bg.n, bots, g_bg.per );
}

// P15cz.4: the short bot stages. bot-same-rules; bot-dry then (2 s later) bot-dry-check; bot-reroll then bot-reroll-check; bot-rush then (3 s later) bot-rush-check
int g_stageBot = 0, g_stageGun = 0;
float g_stageDist = 0.0f;

CBasePlayer *FirstBotWithGun( void )
{
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = Player( i );
		if( p && IsBot( p ) && p->IsAlive() && tf_bot_manager::Find( i ) && CountPoolGuns( p ) == 1 && IsPoolId( ActiveId( p )))
			return p;
	}
	return nullptr;
}

void StageBotSameRules( CBasePlayer *h )
{
	(void)h;
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = Player( i );
		if( !p || !IsBot( p ) || !p->IsAlive() || !tf_bot_manager::Find( i ))
			continue;
		n++;
		const int gun = ActiveId( p );
		const int idx = AmmoIndexOf( gun );
		char name[96];
		snprintf( name, sizeof( name ), "bot %d: the knife and one pool gun, no grenade, no armour (%d items, armour %.0f)", i, CountItems( p ), p->pev->armorvalue );
		Check( p->HasNamedPlayerItem( "weapon_knife" ) && CountPoolGuns( p ) == 1 && CountItems( p ) == 2 && p->pev->armorvalue == 0, name );
		snprintf( name, sizeof( name ), "bot %d: carry-limited like a human (reserve %d, limit %d)", i, idx >= 0 ? p->m_rgAmmo[idx] : -1, idx >= 0 ? p->m_tfAmmoLimit[idx] : -1 );
		Check( idx >= 0 && p->m_tfAmmoLimit[idx] > 0 && p->m_rgAmmo[idx] <= p->m_tfAmmoLimit[idx], name );
	}
	Check( n > 0, "at least one living bot" );
}

void StageBotDry( CBasePlayer *h )
{
	(void)h;
	CBasePlayer *b = FirstBotWithGun();
	Check( b != nullptr, "a living bot holds a pool gun" );
	if( !b )
		return;
	CBasePlayerItem *it = b->m_pActiveItem;
	CBasePlayerWeapon *w = (CBasePlayerWeapon *)it->GetWeaponPtr();
	const int idx = AmmoIndexOf( it->iWeaponID());
	if( w && w->m_pWeaponContext )
		w->m_pWeaponContext->m_iClip = 0;
	if( idx >= 0 )
		b->m_rgAmmo[idx] = 0;
	g_stageBot = b->entindex();
	g_stageGun = it->iWeaponID();
	Check( true, "the bot's clip and reserve set to 0 (run bot-dry-check 2 s later)" );
}

void StageBotDryCheck( CBasePlayer *h )
{
	(void)h;
	CBasePlayer *b = Player( g_stageBot );
	CTfBot *bot = b ? tf_bot_manager::Find( g_stageBot ) : nullptr;
	if( !b || !bot || !b->IsAlive())
	{
		Check( false, "the dry bot is alive" );
		return;
	}
	Check( b->m_pActiveItem && !strcmp( STRING( b->m_pActiveItem->pev->classname ), "weapon_knife" ), "a dry bot has the knife in hand" );
	Check( strcmp( bot->TaskName(), "pickup" ) != 0, "a dry bot never walks to pick a weapon up (no pickup task)" );
	Check( CountPoolGuns( b ) == 1 && ActiveId( b ) != g_stageGun, "the empty gun is still carried (nothing picked up, nothing dropped)" );
}

void StageBotReroll( CBasePlayer *h )
{
	(void)h;
	CBasePlayer *b = FirstBotWithGun();
	Check( b != nullptr, "a living bot holds a pool gun" );
	if( !b )
		return;
	g_stageBot = b->entindex();
	g_stageGun = ActiveId( b );
	g_pending[g_stageBot] = 1;
	Check( true, "a roll queued for the bot mid-fight (run bot-reroll-check next frame)" );
}

void StageBotRerollCheck( CBasePlayer *h )
{
	(void)h;
	CBasePlayer *b = Player( g_stageBot );
	CTfBot *bot = b ? tf_bot_manager::Find( g_stageBot ) : nullptr;
	if( !b || !bot || !b->IsAlive())
	{
		Check( false, "the bot is alive" );
		return;
	}
	Check( ActiveId( b ) != g_stageGun && IsPoolId( ActiveId( b )) && CountPoolGuns( b ) == 1 && b->HasNamedPlayerItem( "weapon_knife" ), "the new gun is in hand, one gun and the knife" );
	Check( bot->AmmoActionNow() == 0, "the per-weapon state was reset (low-ammo action None)" );
}

void StageBotRush( CBasePlayer *h )
{
	(void)h;
	CBasePlayer *b = FirstBotWithGun();
	Check( b != nullptr, "a living bot holds a pool gun" );
	if( !b )
		return;
	g_stageBot = b->entindex();
	SetScore( b, Limit( b ) - 1 );
	CBasePlayer *b2 = nullptr;	// a second knife fighter: two rushers meet each other as well as the host
	for( int i = 1; i <= gpGlobals->maxClients && i < 33 && !b2; i++ )
	{
		CBasePlayer *p = Player( i );
		if( p && p != b && IsBot( p ) && p->IsAlive() && tf_bot_manager::Find( i ) && FfaMode())
			b2 = p;
	}
	if( b2 )
		SetScore( b2, Limit( b2 ) - 1 );
	if( !strcmp( CMD_ARGV( 2 ), "near" ) && h )
	{
		// evidence helper: the rushers start 350 u in front of the host (the first clear spot along his view), so the approach and the swing are seen within seconds
		CBasePlayer *rushers[2] = { b, b2 };
		Vector fwd, r, u;
		UTIL_MakeVectors( Vector( 0, h->pev->v_angle.y, 0 ));
		fwd = gpGlobals->v_forward;
		r = gpGlobals->v_right;
		for( int k = 0; k < 2; k++ )
		{
			if( !rushers[k] )
				continue;
			const Vector from = h->pev->origin;
			const Vector to = from + fwd * 350.0f + r * ( k == 0 ? 0.0f : 120.0f );
			TraceResult tr;
			UTIL_TraceHull( from, to, ignore_monsters, human_hull, h->edict(), &tr );
			UTIL_SetOrigin( rushers[k], tr.vecEndPos );
			rushers[k]->pev->velocity = g_vecZero;
			ALERT( at_console, "TFBOTGG rush-near bot=%d placed %.0f u from the host\n", rushers[k]->entindex(), ( tr.vecEndPos - from ).Length());
		}
	}
	Check( true, "the bots' standing set to limit - 1 (run bot-rush-check 3 s later)" );
}

void StageBotRushCheck( CBasePlayer *h )
{
	(void)h;
	int rushing = 0, knives = 0, n = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = Player( i );
		CTfBot *bot = ( p && IsBot( p ) && p->IsAlive()) ? tf_bot_manager::Find( i ) : nullptr;
		if( !bot || !KnifeStage( p ))
			continue;
		n++;
		if( KnifeOnly( p ))
			knives++;
		if( bot->GunGameRush() && bot->GunGameTarget() > 0 )
			rushing++;
		CBasePlayer *t = Player( bot->GunGameTarget());
		ALERT( at_console, "TFBOTGG rushcheck bot=%d target=%d dist=%.0f task=%s knife=%d\n", i, bot->GunGameTarget(), t ? ( t->pev->origin - p->pev->origin ).Length() : -1.0f, bot->TaskName(), KnifeOnly( p ) ? 1 : 0 );
		Check( strcmp( bot->TaskName(), "cover" ) != 0 && strcmp( bot->TaskName(), "camp" ) != 0, "a knife-stage bot does not hide or hold a post" );
	}
	if( n == 0 )
	{
		ALERT( at_console, "SKIP tf_test_gungame bot-rush-check: no living knife-stage bot at this moment (killed; see the TFBOTGG rush-step lines)\n" );
		return;
	}
	Check( knives == n && rushing == n, "every living knife-stage bot holds only the knife and rushes a target" );
}

// ---- P15dc.1: the gun is kept on respawn, the Sequential order ----
int ClipNow( CBasePlayer *p ) { return ClipOf( p->m_pActiveItem ); }

// the human and a bot: a gun rolled (M4A1 forced), the clip and the reserve spent, killed by the world (no counting kill), respawned -> the same gun, loaded, fresh spare (O1, R8)
void StageKept( CBasePlayer *h )
{
	CBasePlayer *targets[2] = { h, Bot( 0, -1, true, h ) };
	const int a556 = CBasePlayer::GetAmmoIndex( "556nato" );
	for( int t = 0; t < 2; t++ )
	{
		CBasePlayer *p = targets[t];
		if( !p ) { Check( false, "needs a living bot" ); continue; }
		const char *who = t ? "bot" : "human";
		char name[128];
		ToGunStage( p );
		SetScore( p, 0 );
		CVAR_SET_STRING( "tf_dev_gungame_force", "weapon_m4a1" );
		g_pending[p->entindex()] = 1;
		Frame();
		CVAR_SET_STRING( "tf_dev_gungame_force", "" );
		const int gun = ActiveId( p ), clip0 = ClipNow( p ), step0 = g_step[p->entindex()];
		const tf_weapon_registry::WeaponEntry *m4 = tf_weapon_registry::FindByClassname( "weapon_m4a1" );
		Check( m4 && gun == m4->weaponId && clip0 > 0, "the M4A1 was rolled (forced) and is loaded" );
		CBasePlayerWeapon *w = p->m_pActiveItem ? (CBasePlayerWeapon *)p->m_pActiveItem->GetWeaponPtr() : nullptr;
		if( w && w->m_pWeaponContext )
			w->m_pWeaponContext->m_iClip = 3;
		p->m_rgAmmo[a556] = 10;
		const int lines = g_lineCount;
		Kill( nullptr, p );	// the world: no counting kill
		Revive( p );
		snprintf( name, sizeof( name ), "%s: killed by the world, respawned: the same gun in hand (%s), one gun and the knife", who, ClassOf( ActiveId( p )));
		Check( ActiveId( p ) == gun && CountPoolGuns( p ) == 1 && p->HasNamedPlayerItem( "weapon_knife" ) && LastGun( p->entindex()) == gun, name );
		snprintf( name, sizeof( name ), "%s: the kept gun comes fully loaded (clip %d, was %d) with fresh spare %d / limit %d (M4A1 90)", who, ClipNow( p ), clip0, p->m_rgAmmo[a556], p->m_tfAmmoLimit[a556] );
		Check( ClipNow( p ) == clip0 && p->m_rgAmmo[a556] == 90 && p->m_tfAmmoLimit[a556] == 90, name );
		Check( g_step[p->entindex()] == step0 && ( g_order != tf_gungame_order::Order::Sequential || step0 >= 0 ), "a respawn moves no step" );
		if( !t )
			Check( g_lineCount == lines + 1 && !strncmp( g_lastLine, "New weapon: ", 12 ), "Q-DC1: the 'New weapon' line still shows on a kept respawn" );
		else
			Check( g_lineCount == lines, "a bot gets no line" );
		// two more deaths: still the same gun
		Kill( nullptr, p );
		Revive( p );
		Kill( nullptr, p );
		Revive( p );
		Check( ActiveId( p ) == gun, "three deaths with no counting kill: still the same gun" );
	}
}

// O2: a counting kill made while the killer is dead counts; at his respawn he gets the next gun
void StagePosthumous( CBasePlayer *h )
{
	CBasePlayer *v = Bot( 0, FfaMode() ? -1 : (int)h->m_tfTeam, false, h );
	if( !v ) { Check( false, "needs a living bot (enemy)" ); return; }
	OnMatchStart();
	ToGunStage( h );
	SetScore( h, 0 );
	const int before = LastGun( h->entindex()), step0 = g_step[h->entindex()];
	Kill( nullptr, h );
	Check( !h->IsAlive(), "player 1 is dead" );
	const int lines = g_lineCount;
	Kill( h, v );	// his grenade, or a shot in the same moment as his death
	Check( Score( h ) == 1 && g_pending[h->entindex()] == 1, "a kill made while he is dead counts: score 1, one kill queued" );
	Frame();
	Check( !h->IsAlive() && g_lineCount == lines && LastGun( h->entindex()) == before, "no re-equip while dead" );
	Revive( h );
	char name[128];
	snprintf( name, sizeof( name ), "at his respawn the next gun: %s (was %s)", ClassOf( ActiveId( h )), ClassOf( before ));
	Check( ActiveId( h ) != before && IsPoolId( ActiveId( h )) && CountPoolGuns( h ) == 1 && g_pending[h->entindex()] == 0, name );
	if( g_order == tf_gungame_order::Order::Sequential )
		Check( g_step[h->entindex()] == step0 + 1 && ActiveId( h ) == tf_gungame_rules::IdAt( g_seq, step0 + 1 ), "Sequential: exactly one step on, the gun of that step" );
	Check( g_lineCount == lines + 1, "one 'New weapon' line at the respawn" );
	SetScore( h, 0 );
}

void StagePosthumousKnife( CBasePlayer *h )
{
	CBasePlayer *v = Bot( 0, FfaMode() ? -1 : (int)h->m_tfTeam, false, h );
	if( !v ) { Check( false, "needs a living bot (enemy)" ); return; }
	ToGunStage( h );
	const int lim = Limit( h );
	SetScore( h, lim - 2 );
	Kill( nullptr, h );
	Kill( h, v );
	Check( Score( h ) == lim - 1, "a kill made while he is dead takes him to limit - 1" );
	Revive( h );
	Check( KnifeOnly( h ) && g_pending[h->entindex()] == 0, "at respawn: the knife only, nothing queued" );
	SetScore( h, 0 );
	Revive( h );
}

// the order of this map (run on a map loaded with tf_gungame_order sequential): one list of the pool, every player's first gun is its first entry
void StageOrder( CBasePlayer *h )
{
	Check( MatchOrder() == tf_gungame_order::Order::Sequential && RequestedOrder() == tf_gungame_order::Order::Sequential, "the map plays the Sequential order (map loaded with tf_gungame_order sequential)" );
	Check( g_seq.n >= g_poolN && g_seq.passes >= 1 && g_seq.passLen == g_poolN && g_poolN > 1, "the list holds a pass of the whole pool" );
	char name[96];
	snprintf( name, sizeof( name ), "pass 1 is a permutation of the pool (%d guns)", g_poolN );
	bool perm = true;
	for( int i = 0; i < g_poolN && perm; i++ )
	{
		int c = 0;
		for( int k = 0; k < g_poolN; k++ )
			if( g_seq.ids[k] == g_pool[i] )
				c++;
		perm = c == 1;
	}
	Check( perm, name );
	SetScore( h, 0 );
	OnMatchStart();
	int living = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = Player( i );
		if( !p || !( p->m_tfTeam == tf_teams::Team::Rebel || p->m_tfTeam == tf_teams::Team::SpecialForce || FfaMode()) )
			continue;
		Revive( p );
		living++;
		snprintf( name, sizeof( name ), "player %d (%s): first spawn = step 0 = %s", i, IsBot( p ) ? "bot" : "human", ClassOf( tf_gungame_rules::IdAt( g_seq, 0 )));
		Check( ActiveId( p ) == tf_gungame_rules::IdAt( g_seq, 0 ) && g_step[i] == 0, name );
	}
	Check( living >= 2, "at least two players checked (a human and a bot)" );
}

void OneBotKills( CBasePlayer *h, CBasePlayer *&killer, CBasePlayer *&victim )
{
	killer = Bot( 0, -1, true, h );
	victim = killer ? Bot( 0, FfaMode() ? -1 : (int)killer->m_tfTeam, FfaMode(), killer ) : nullptr;
}

void StageSeqSteps( CBasePlayer *h )
{
	if( g_order != tf_gungame_order::Order::Sequential ) { Check( false, "needs tf_gungame_order sequential" ); return; }
	CBasePlayer *a, *b;
	OneBotKills( h, a, b );
	CBasePlayer *v = Bot( 0, FfaMode() ? -1 : (int)h->m_tfTeam, false, h );
	if( !a || !b || !v ) { Check( false, "needs two living bots" ); return; }
	OnMatchStart();
	SetScore( h, 0 );
	Revive( h );
	Revive( a );
	Revive( b );
	Revive( v );
	const int hs = h->entindex();
	Check( g_step[hs] == 0 && ActiveId( h ) == tf_gungame_rules::IdAt( g_seq, 0 ), "start: step 0, the first gun" );
	Kill( h, v );
	Frame();
	Check( g_step[hs] == 1 && ActiveId( h ) == tf_gungame_rules::IdAt( g_seq, 1 ), "one counting kill: step 1, the gun of step 1 in hand" );
	const int lines = g_lineCount;
	g_pending[hs] = 3;	// tf_dev_gungame_roll 1 3
	Frame();
	Check( g_step[hs] == 4 && ActiveId( h ) == tf_gungame_rules::IdAt( g_seq, 4 ) && g_lineCount == lines + 1, "a multi-kill of 3: step 4, the gun he lands on, one 'New weapon' line" );
	Revive( a );	// the bot killed by h above may be a: its kill must come from a living bot
	Revive( b );
	const int before = g_step[hs], sa = g_step[a->entindex()];
	Kill( a, b );
	Revive( b );
	Frame();
	Check( g_step[a->entindex()] == sa + 1 && ActiveId( a ) == tf_gungame_rules::IdAt( g_seq, sa + 1 ) && g_step[hs] == before, "a bot's kill moves only the bot's step, and it walks the same list" );
	if( !FfaMode())
	{
		CBasePlayer *mate = Bot( 0, (int)h->m_tfTeam, true, h );
		CBasePlayer *enemy = Bot( 0, (int)h->m_tfTeam, false, h );
		if( mate && enemy )
		{
			Revive( mate );
			Revive( enemy );
			const int ms = g_step[mate->entindex()];
			Kill( mate, enemy );
			Frame();
			Check( g_step[hs] == before && g_step[mate->entindex()] == ms + 1, "TDM: a teammate's kill never moves player 1's step (O8)" );
		}
	}
	SetScore( h, 0 );
}

void StageSeqPass( CBasePlayer *h )
{
	if( g_order != tf_gungame_order::Order::Sequential ) { Check( false, "needs tf_gungame_order sequential" ); return; }
	CBasePlayer *a, *b;
	OneBotKills( h, a, b );
	CBasePlayer *v = Bot( 0, FfaMode() ? -1 : (int)h->m_tfTeam, false, h );
	if( !a || !b || !v ) { Check( false, "needs two living bots" ); return; }
	OnMatchStart();
	SetScore( h, 0 );
	Revive( h );
	Revive( a );
	Revive( b );
	Revive( v );
	const int n = g_seq.n, passes = g_seq.passes, hs = h->entindex();
	g_step[hs] = n - 1;
	g_step[a->entindex()] = n - 1;
	Kill( h, v );
	Frame();
	char name[128];
	snprintf( name, sizeof( name ), "one kill at the end of the list: a new pass is appended once (passes %d -> %d)", passes, g_seq.passes );
	Check( g_seq.passes == passes + 1 && g_seq.n == n + g_seq.passLen, name );
	snprintf( name, sizeof( name ), "his gun %s is the first of pass %d and differs from the last gun %s", ClassOf( ActiveId( h )), g_seq.passes, ClassOf( g_seq.ids[n - 1] ));
	Check( g_step[hs] == n && ActiveId( h ) == tf_gungame_rules::IdAt( g_seq, n ) && ActiveId( h ) != g_seq.ids[n - 1], name );
	Revive( a );
	Revive( b );
	Kill( a, b );
	Frame();
	Check( g_step[a->entindex()] == n && ActiveId( a ) == ActiveId( h ) && g_seq.passes == passes + 1, "a bot stepping past the same end gets the same gun and no third pass is built (R1)" );
	SetScore( h, 0 );
}

void StageSeqLate( CBasePlayer *h )
{
	if( g_order != tf_gungame_order::Order::Sequential ) { Check( false, "needs tf_gungame_order sequential" ); return; }
	CBasePlayer *a = Bot( 0, -1, true, h );
	if( !a ) { Check( false, "needs a living bot" ); return; }
	Revive( h );
	g_pending[h->entindex()] = 2;
	g_pending[a->entindex()] = 2;
	Frame();
	const int hs = h->entindex(), as = a->entindex();
	const int hstep = g_step[hs];
	Check( g_step[as] > 0 && hstep > 0, "both players are past step 0" );
	OnDisconnect( a );	// what a kick does to the slot; the bot added again takes a fresh slot
	Revive( a );
	Check( g_step[as] == 0 && ActiveId( a ) == tf_gungame_rules::IdAt( g_seq, 0 ), "a player new to the match starts at step 0 (the first gun, O9)" );
	Check( g_step[hs] == hstep, "player 1's step is unchanged" );
}

void StageSeqTeam( CBasePlayer *h )
{
	if( FfaMode()) { Check( false, "needs Team Deathmatch" ); return; }
	CBasePlayer *b = Bot( 0, (int)h->m_tfTeam, false, h );
	if( !b ) { Check( false, "needs a bot on the other team" ); return; }
	const bool seq = g_order == tf_gungame_order::Order::Sequential;
	OnMatchStart();
	SetScore( h, 0 );
	Revive( h );
	Revive( b );
	const int hs = h->entindex(), bs = b->entindex();
	g_pending[hs] = 3;
	g_pending[bs] = 2;
	Frame();
	const int hg = ActiveId( h ), bg = ActiveId( b ), hstep = g_step[hs], bstep = g_step[bs];
	const tf_teams::Team hhome = h->m_tfTeam, bhome = b->m_tfTeam;
	tf_mode::Active()->RequestTeam( h, (int)bhome, "human" );
	Revive( h );
	Check( h->m_tfTeam == bhome && ActiveId( h ) == hg && g_step[hs] == hstep && ( !seq || hstep == 3 ), "a team change: he keeps his gun and his step" );
	tf_mode::Active()->RequestTeam( h, (int)hhome, "human" );
	Revive( h );
	Check( h->m_tfTeam == hhome && ActiveId( h ) == hg && g_step[hs] == hstep, "and back: the same gun and step" );
	// R2: a team at limit - 1 spawns him knife only; leaving it gives back the kept gun
	const int lim = Limit( h );
	SetScore( h, lim - 1 );
	tf_mode::Active()->RequestTeam( b, (int)hhome, "bot" );
	Revive( b );
	Check( b->m_tfTeam == hhome && KnifeOnly( b ) && g_step[bs] == bstep && LastGun( bs ) == bg, "a bot moved to a team at limit - 1 spawns knife only and keeps his memory" );
	tf_mode::Active()->RequestTeam( b, (int)bhome, "bot" );
	SetScore( h, 0 );
	Revive( b );
	Check( b->m_tfTeam == bhome && ActiveId( b ) == bg && g_step[bs] == bstep, "moved back, he gets his kept gun" );
}

// a match restart: every slot starts over, the Sequential list is kept
void StageRestart( CBasePlayer *h )
{
	const bool seq = g_order == tf_gungame_order::Order::Sequential;
	g_pending[h->entindex()] = 2;
	Frame();
	int first5[5] = {};
	for( int i = 0; i < 5; i++ )
		first5[i] = g_seq.n > i ? g_seq.ids[i] : 0;
	const int n = g_seq.n, passes = g_seq.passes;
	OnMatchStart();	// what the mode's StartMatch does before it respawns every player
	Check( g_step[h->entindex()] == -1 && LastGun( h->entindex()) == 0 && g_pending[h->entindex()] == 0, "the match start clears every slot's gun, step and queue" );
	bool same = true;
	for( int i = 0; i < 5; i++ )
		same = same && ( !seq || g_seq.ids[i] == first5[i] );
	Check( same && g_seq.n == n && g_seq.passes == passes, "the list is the same (the restart never rebuilds it)" );
	SetScore( h, 0 );
	int ok = 0, total = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = Player( i );
		if( !p )
			continue;
		Revive( p );
		total++;
		if( seq ? ( g_step[i] == 0 && ActiveId( p ) == tf_gungame_rules::IdAt( g_seq, 0 )) : ( LastGun( i ) == ActiveId( p ) && IsPoolId( ActiveId( p ))))
			ok++;
	}
	char name[96];
	snprintf( name, sizeof( name ), "after the restart every player (%d) starts over: %s", total, seq ? "step 0, the first gun of the same list" : "a new random gun" );
	Check( total >= 2 && ok == total, name );
}

// a map loaded with tf_gungame_order_vote sequential: why=voted, the cvar cleared, the next load asks the host again (the reload is the evidence run's; this checks the state)
void StageOrderVote( CBasePlayer *h )
{
	(void)h;
	Check( MatchOrder() == tf_gungame_order::Order::Sequential && RequestedOrder() == tf_gungame_order::Order::Sequential, "the voted order is played" );
	const char *v = CVAR_GET_STRING( kOrderVoteCvar );
	Check( !v || !*v, "the one-shot cvar tf_gungame_order_vote is empty after the map load" );
}

void StageOrderBad( CBasePlayer *h )
{
	(void)h;
	Check( MatchOrder() == tf_gungame_order::Order::Random && RequestedOrder() == tf_gungame_order::Order::Random, "an unknown tf_gungame_order plays Random (see the TFGUNGAME order-bad line)" );
}

void Cmd_Test_f( void )
{
	g_pass = g_fail = 0;
	static char stage[32];
	snprintf( stage, sizeof( stage ), "%s", CMD_ARGV( 1 ));
	g_stage = stage;
	CBasePlayer *h = Player( 1 );
	if( !h || !h->IsAlive() || !tf_mode::Active())
	{
		ALERT( at_console, "tf_test_gungame <spawn|roll|nocount|multikill|knife-ffa|knife-tdm|carry|join|default|noloadout>: needs a living player 1\n" );
		return;
	}
	if( strcmp( g_stage, "default" ) && strcmp( g_stage, "noloadout" ) && strcmp( g_stage, "noextras" ) && strcmp( g_stage, "random" ) && strcmp( g_stage, "order-bad" ) && !MatchOn())
	{
		ALERT( at_console, "tf_test_gungame: needs tf_mode tdm|ffa with tf_deathmatch_type gungame\n" );
		return;
	}
	if( !strcmp( g_stage, "spawn" )) StageSpawn( h );
	else if( !strcmp( g_stage, "roll" )) StageRoll( h );
	else if( !strcmp( g_stage, "nocount" )) StageNoCount( h );
	else if( !strcmp( g_stage, "multikill" )) StageMultiKill( h );
	else if( !strcmp( g_stage, "knife-ffa" )) StageKnifeFfa( h );
	else if( !strcmp( g_stage, "knife-tdm" )) StageKnifeTdm( h );
	else if( !strcmp( g_stage, "carry" )) StageCarry( h );
	else if( !strcmp( g_stage, "join" )) StageJoin( h );
	else if( !strcmp( g_stage, "default" )) StageDefault( h );
	else if( !strcmp( g_stage, "notes" )) StageNotes( h );
	else if( !strcmp( g_stage, "knifeshot" )) { SetScore( h, Limit( h ) - 1 ); Check( true, "score set to limit - 1 (the next frame strips to the knife)" ); }	// screenshots only
	else if( !strcmp( g_stage, "noloadout" )) StageNoLoadout( h );
	else if( !strcmp( g_stage, "extras" )) StageExtras( h );
	else if( !strcmp( g_stage, "drop" )) StageDrop( h );
	else if( !strcmp( g_stage, "death" )) StageDeath( h );
	else if( !strcmp( g_stage, "pickup" )) StagePickup( h );
	else if( !strcmp( g_stage, "ammo" )) StageAmmo( h );
	else if( !strcmp( g_stage, "give" )) StageGive( h );
	else if( !strcmp( g_stage, "noextras" )) StageNoExtras( h );
	else if( !strcmp( g_stage, "random" )) StageRandom( h );
	else if( !strcmp( g_stage, "botguns" )) StageBotGuns( h );
	else if( !strcmp( g_stage, "bot-same-rules" )) StageBotSameRules( h );
	else if( !strcmp( g_stage, "bot-dry" )) StageBotDry( h );
	else if( !strcmp( g_stage, "bot-dry-check" )) StageBotDryCheck( h );
	else if( !strcmp( g_stage, "bot-reroll" )) StageBotReroll( h );
	else if( !strcmp( g_stage, "bot-reroll-check" )) StageBotRerollCheck( h );
	else if( !strcmp( g_stage, "bot-rush" )) StageBotRush( h );
	else if( !strcmp( g_stage, "bot-rush-check" )) StageBotRushCheck( h );
	else if( !strcmp( g_stage, "kept" )) StageKept( h );
	else if( !strcmp( g_stage, "posthumous" )) StagePosthumous( h );
	else if( !strcmp( g_stage, "posthumous-knife" )) StagePosthumousKnife( h );
	else if( !strcmp( g_stage, "order" )) StageOrder( h );
	else if( !strcmp( g_stage, "seq-steps" )) StageSeqSteps( h );
	else if( !strcmp( g_stage, "seq-pass" )) StageSeqPass( h );
	else if( !strcmp( g_stage, "seq-late" )) StageSeqLate( h );
	else if( !strcmp( g_stage, "seq-team" )) StageSeqTeam( h );
	else if( !strcmp( g_stage, "restart" )) StageRestart( h );
	else if( !strcmp( g_stage, "order-vote" )) StageOrderVote( h );
	else if( !strcmp( g_stage, "order-bad" )) StageOrderBad( h );
	else { ALERT( at_console, "tf_test_gungame: unknown stage\n" ); return; }
	ALERT( at_console, "tf_test_gungame %s: %d passed, %d failed\n", g_stage, g_pass, g_fail );
}

void Cmd_Roll_f( void )
{
	CBasePlayer *p = Player( atoi( CMD_ARGV( 1 )));
	if( !p || !MatchOn())
	{
		ALERT( at_console, "usage: tf_dev_gungame_roll <player index> [n] (Gun game match)\n" );
		return;
	}
	const int n = CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 1;
	const int i = p->entindex();
	g_pending[i] = (unsigned char)( n < 0 ? 0 : n > tf_gungame_rules::kMaxPendingRolls ? tf_gungame_rules::kMaxPendingRolls : n );
}
}

void DevNoteHit( CBasePlayer *attacker, float damage ) { BotGunsHit( attacker, damage ); }

void RegisterDevCommands( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_dev_gungame_roll", Cmd_Roll_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_gungame", Cmd_Test_f );
}
}
#endif
