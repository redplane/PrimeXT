/*
tf_vip_mode.cpp - Tactical Force P15ba: the VIP assassination game mode (see tf_vip_mode.h)
Task 1: team rounds decided like the elimination mode. Task 2: one random Special Force player is the VIP each round (picked before the respawns, wears the VIP model,
spawns at the info_vip_start); his fate decides the round (tf_round_rules::DecideVip): escaped -> Special Force, dead / gone / changed team -> Rebel, every Rebel dead
-> Special Force, the clock out with the VIP alive -> Rebel.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules.h"
#include "enginecallback.h"
#include "user_messages.h"
#include "tf_vip_mode.h"
#include "tf_team_round_mode.h"
#include "tf_map_reset.h"
#include "tf_round_rules.h"
#include "tf_vip_rules.h"
#include "tf_vip_ban.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_grenade.h"
#include "tf_vip_zone.h"
#include "tf_vip_server.h"
#include "../tf_vip_test.h"
#include <string.h>
#include <stdio.h>

class CVipMode : public CTeamRoundModeBase
{
public:
	CVipMode();
	~CVipMode() override;
	tf_game_mode::Mode Kind() const override { return tf_game_mode::Mode::VipAssassination; }
	const char *GetGameDescription() const override { return "Tactical Force - VIP Assassination"; }

	// D9: no bomb mission (hasMission stays false), but the real phase, round and clock, so the bots respect the freeze and the restart;
	// P15ba.6 (D1): the VIP round facts (the VIP's identity is public, his position is not in the facts)
	void GetMissionFacts( tf_bot::MissionFacts &out ) const override
	{
		out.hasMission = false;
		out.vipRound = true;
		out.vipEnt = m_vip > 0 ? m_vip : 0;
		CBasePlayer *vp = m_vip > 0 ? (CBasePlayer *)UTIL_PlayerByIndex( m_vip ) : nullptr;
		out.vipAlive = vp && vp->IsPlayer() && IsVip( vp ) && vp->IsAlive() && vp->m_tfTeam == Team::SpecialForce && !m_escaped && m_gone == tf_vip_rules::GoneWhy::None;
		out.round = m_round;
		out.phase = m_phase == Phase::Freeze ? tf_bot::Phase::Freeze : ( m_phase == Phase::Live ? tf_bot::Phase::Live : ( m_phase == Phase::Ended ? tf_bot::Phase::Ended : tf_bot::Phase::Idle ));
		out.roundLeft = m_phase == Phase::Live ? ( m_liveEnd > gpGlobals->time ? m_liveEnd - gpGlobals->time : 0.0f ) : 0.0f;
		out.bombState = 0;
		out.bombLeft = 0.0f;
	}

	void OnLevelStart() override
	{
		tf_map_reset::Seal();	// P15j: the entities the round restart puts back
		const int zones = tf_vip_zone::Count();
		const int starts = tf_vip_zone::StartCount();
		ALERT( at_console, "TFVIP map zones=%d starts=%d map=%s\n", zones, starts, STRING( gpGlobals->mapname ));
		if( zones == 0 )
			ALERT( at_console, "TFVIP map has no escape zone\n" );
	}

	void Think() override
	{
		CTeamRoundModeBase::Think();
		tf_vip_test::Think();
#ifdef TF_DEV_TESTS
		tf_vip_test::ThinkEquip();
		TestThink();
#endif
	}

	bool IsVip( const CBasePlayer *pl ) const override
	{
		if( !pl || m_vip <= 0 )
			return false;
		CBasePlayer *p = const_cast<CBasePlayer *>( pl );
		return p->entindex() == m_vip && GETPLAYERUSERID( p->edict()) == m_vipUserId;	// a reconnect into the same slot is not the VIP
	}
	int VipIndex( void ) const override { return m_vip; }

	// P15ba.3 (D5 to D7): the VIP's kit is fixed: no loadout change, no drop, no pickup (the server's own give opens a grant scope)
	bool AllowsLoadoutChange( const CBasePlayer *pl ) const override { return !IsVip( pl ); }
	bool AllowsDrop( const CBasePlayer *pl ) const override { return !IsVip( pl ); }
	bool AllowsWorldPickup( const CBasePlayer *pl ) const override { return !IsVip( pl ); }
	// P15ba.4 (D3): everybody but the VIP may not carry a shield, a sniper rifle or an explosive grenade
	bool WeaponBanned( const CBasePlayer *pl, int weaponId ) const override
	{
		if( CTeamRoundModeBase::WeaponBanned( pl, weaponId ))	// P15cf.6 (D6.3): a Ghost Rebel's own rule (the VIP is Special Force: never banned by it)
			return true;
		if( IsVip( pl ))
			return false;
		const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindById( weaponId );
		if( !we )
			return false;
		const tf_grenade::Def *gd = tf_grenade::DefFor( weaponId );
		return tf_vip_rules::BannedWeapon( we->weaponClass, gd && gd->blastKind == tf_grenade::BlastKind::Frag );
	}
	// P15ba.3: the former VIP of the last round (a bot survivor) starts from nothing: the kit (shield, Deagle, one grenade each) is gone before the default loadout
	bool StripsAtSpawn( const CBasePlayer *pl ) const override
	{
		const int i = pl ? const_cast<CBasePlayer *>( pl )->entindex() : 0;
		return i > 0 && i == m_formerVip && i != m_vip;
	}

	// D7: the VIP wears the VIP model while he is on Special Force and the model is installed, else the Special Force model
	const char *PlayerModelKey( CBasePlayer *pl ) const override
	{
		return WearsVipModel( pl ) ? tf_vip_server::kModelKey : CTeamRoundModeBase::PlayerModelKey( pl );
	}
	const char *PlayerModelPath( CBasePlayer *pl ) const override
	{
		return WearsVipModel( pl ) ? tf_vip_server::kModelPath : CTeamRoundModeBase::PlayerModelPath( pl );
	}

	// D8: the VIP spawns at the info_vip_start when it exists and no living player stands within 32 u of it
	bool GetPlayerSpawnSpot( CBasePlayer *pl, CBaseEntity *&spot ) override
	{
		const bool vip = pl && IsVip( pl ) && pl->m_tfTeam == Team::SpecialForce;
		bool atStart = false;
		if( vip )
		{
			CBaseEntity *s = tf_vip_zone::Start();
			if( s && !StartBlocked( pl, s ))
			{
				spot = s;
				atStart = true;
			}
		}
		if( !atStart && !CTeamRoundModeBase::GetPlayerSpawnSpot( pl, spot ))
			return false;
		const bool former = !vip && pl->entindex() == m_formerVip && m_formerVip != m_vip;	// the VIP of the last round is back to the Special Force model
		if( vip || former )
		{
			const char *key = PlayerModelKey( pl );
			ALERT( at_console, "TFVIP spawn player=%d spot=%s model=%s%s\n", pl->entindex(), atStart ? "vip-start" : "team", key ? key : "terror", former ? " former-vip=1" : "" );
		}
		return true;
	}

	// D6: only the living VIP of a Live round escapes; anyone else in the zone does nothing
	void OnVipZoneTouch( CBasePlayer *pl ) override
	{
		if( m_phase != Phase::Live || m_escaped || !pl || !IsVip( pl ) || !pl->IsAlive() || pl->m_tfTeam != Team::SpecialForce )
			return;
		m_escaped = true;
		ALERT( at_console, "TFVIP escaped player=%d t=%.1f\n", pl->entindex(), gpGlobals->time - m_liveStart );
	}

	// the killer goes to the log only; the poll of D4 decides
	void PlayerKilled( CBasePlayer *victim, entvars_t *killer, entvars_t *inflictor ) override
	{
		if( victim && IsVip( victim ))
		{
			CBaseEntity *k = killer ? CBaseEntity::Instance( killer ) : nullptr;
			if( k && k->IsPlayer() && k != victim )
				snprintf( m_killer, sizeof( m_killer ), "%d", k->entindex());
			else
				strcpy( m_killer, k == victim ? "self" : "world" );
		}
		CTeamRoundModeBase::PlayerKilled( victim, killer, inflictor );
	}

	void ClientDisconnected( CBasePlayer *pl ) override
	{
		if( pl && IsVip( pl ) && m_gone == tf_vip_rules::GoneWhy::None && !m_escaped )
			m_gone = tf_vip_rules::GoneWhy::Disconnected;	// latched before the base clears his team
		CTeamRoundModeBase::ClientDisconnected( pl );
	}

protected:
	// P15ba.5: who the VIP is, for a late joiner (the round-start print is not repeated: the round is running)
	void SendModeState( CBasePlayer *pl ) override
	{
		SendVip( pl );
	}

	tf_round_rules::Decision DecideRound( const tf_round_rules::Counts &c, bool clockExpired ) override
	{
		return tf_round_rules::DecideVip( c, VipNow(), clockExpired );
	}
	const char *MatchKind( void ) const override { return "vip-assassination"; }

	void OnRoundReset( void ) override
	{
		m_formerVip = m_vip;
		m_vip = 0;
		SendVip( nullptr );	// P15ba.5: the old marker goes at the round start
		m_vipUserId = -1;
		m_escaped = false;
		m_gone = tf_vip_rules::GoneWhy::None;
		m_killer[0] = 0;
		m_goneLogged = false;
		m_announceAt = -1.0f;
	}

	// D1 to D3: one random Special Force player (humans and bots alike), before any respawn
	void OnRoundPrepare( void ) override
	{
		int idx[32];
		int n = 0;
		for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( p && p->IsPlayer() && p->m_tfTeam == Team::SpecialForce )
				idx[n++] = i;
		}
		int pick = -1;
#ifdef TF_DEV_TESTS
		if( m_forcePick > 0 )
		{
			for( int k = 0; k < n; k++ )
				if( idx[k] == m_forcePick )
					pick = k;
			m_forcePick = 0;
		}
#endif
		if( pick < 0 )
			pick = tf_vip_rules::PickVip( n, (unsigned)RANDOM_LONG( 0, 0x3fffffff ));
		if( pick < 0 )
		{
			ALERT( at_console, "TFVIP pick none (no Special Force player) round=%d\n", m_round );
			return;
		}
		CBasePlayer *vip = (CBasePlayer *)UTIL_PlayerByIndex( idx[pick] );
		m_vip = idx[pick];
		m_vipUserId = GETPLAYERUSERID( vip->edict());
		ALERT( at_console, "TFVIP pick player=%d name=\"%s\" bot=%d candidates=%d round=%d\n", m_vip, STRING( vip->pev->netname ), FBitSet( vip->pev->flags, FL_FAKECLIENT ) ? 1 : 0, n, m_round );
		tf_vip_server::LogModelMissingOnce();
	}

	// P15ba.5 D1, D3: after the respawns: everybody learns who the VIP is
	void OnRoundBegun( void ) override
	{
		SendVip( nullptr );
		if( m_vip > 0 )
			AnnounceVip();
	}

	// P15ba.5 D1: a freeze longer than 3 s would have taken the first print off the screen: print again when play starts
	void OnRoundLive( void ) override
	{
		if( m_vip > 0 && m_announceAt >= 0.0f && gpGlobals->time - m_announceAt > 3.0f )
			AnnounceVip();
	}

	void OnRoundEnded( const tf_round_rules::Decision &d ) override
	{
		const char *text = tf_vip_rules::RoundEndText( d.why );	// P15ba.5 D2: the two VIP ends; every other end keeps the mission images and "Round draw"
		if( text )
		{
			UTIL_ClientPrintAll( HUD_PRINTCENTER, text );
			ALERT( at_console, "TFVIP end-text why=%s\n", tf_round_rules::WhyName( d.why ));
		}
#ifdef TF_DEV_TESTS
		m_endWinner = d.winner;
		m_endWhy = d.why;
#endif
	}

	// D9: the VIP and the former VIP take the plain respawn (P15ba.3: the kit is given by tf_vip_server::EquipKit at the spawn)
	bool KeepsCarried( CBasePlayer *p ) const override
	{
		const int i = p ? const_cast<CBasePlayer *>( p )->entindex() : 0;
		return !( i > 0 && ( i == m_vip || i == m_formerVip ));
	}

private:
	float m_announceAt = -1.0f;
	void SendVip( CBasePlayer *to )
	{
		MESSAGE_BEGIN( to ? MSG_ONE : MSG_ALL, gmsgTFVip, NULL, to ? to->edict() : NULL );
			WRITE_BYTE( m_vip > 0 ? m_vip : 0 );
		MESSAGE_END();
		if( to )
			ALERT( at_aiconsole, "TFVIP sent vip=%d to=%d\n", m_vip, to->entindex());
	}
	void AnnounceVip( void )
	{
		CBasePlayer *vip = (CBasePlayer *)UTIL_PlayerByIndex( m_vip );
		if( !vip || !vip->IsPlayer())
			return;
		m_announceAt = gpGlobals->time;
		const char *name = STRING( vip->pev->netname );	// a parameter of the TextMsg, never part of its format
		for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !p || !p->IsPlayer() || FBitSet( p->pev->flags, FL_FAKECLIENT ))
				continue;
			if( i == m_vip )
				ClientPrint( p->pev, HUD_PRINTCENTER, tf_vip_rules::RoundStartText( true ));
			else
				ClientPrint( p->pev, HUD_PRINTCENTER, tf_vip_rules::RoundStartText( false ), name );
		}
		ALERT( at_console, "TFVIP announce player=%d round=%d\n", m_vip, m_round );
	}
	int m_vip = 0, m_vipUserId = -1, m_formerVip = 0;
	bool m_escaped = false;
	tf_vip_rules::GoneWhy m_gone = tf_vip_rules::GoneWhy::None;
	char m_killer[16] = {};

	bool WearsVipModel( const CBasePlayer *pl ) const
	{
		return pl && pl->m_tfTeam == Team::SpecialForce && IsVip( pl ) && tf_vip_server::ModelInstalled();
	}

	static bool StartBlocked( CBasePlayer *pl, CBaseEntity *s )
	{
		CBaseEntity *e = nullptr;
		while(( e = UTIL_FindEntityInSphere( e, s->GetAbsOrigin(), 32 )) != nullptr )
			if( e->IsPlayer() && e != pl && e->IsAlive())
				return true;
		return false;
	}

	// D4: the state of the VIP, polled every Live frame; the first cause is logged once and latched
	tf_round_rules::VipState VipNow( void )
	{
		if( m_vip <= 0 )
			return tf_round_rules::VipState::None;
		tf_vip_rules::GoneWhy why = m_gone;
		if( why == tf_vip_rules::GoneWhy::None )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( m_vip );
			const bool connected = p && p->IsPlayer();
			const bool same = connected && GETPLAYERUSERID( p->edict()) == m_vipUserId;
			const tf_round_rules::VipState st = tf_vip_rules::StateOf( true, m_escaped, connected, same, connected && p->m_tfTeam == Team::SpecialForce, connected && p->IsAlive(), why );
			if( st != tf_round_rules::VipState::Dead )
				return st;
			m_gone = why;
		}
		else if( m_escaped )
			return tf_round_rules::VipState::Escaped;
		if( !m_goneLogged )
		{
			m_goneLogged = true;
			ALERT( at_console, "TFVIP gone player=%d why=%s killer=%s\n", m_vip, tf_vip_rules::GoneWhyName( m_gone ), m_killer[0] ? m_killer : "none" );
		}
		return tf_round_rules::VipState::Dead;
	}
	bool m_goneLogged = false;

#ifdef TF_DEV_TESTS
public:
	int m_forcePick = 0;
	Winner m_endWinner = Winner::None;
	tf_round_rules::Why m_endWhy = tf_round_rules::Why::None;
	// the scripted stages of tf_test_vip (one TFVIPTEST line each)
	struct Pending { const char *stage; float at; Winner winner; tf_round_rules::Why why; bool expectEnd; int round; } m_pend = {};
	void RunStage( const char *what );
	void TestThink( void );
	void Report( const char *stage, bool ok, const char *fmt = "", ... );
#endif
};

CVipMode::CVipMode()
{
}

CVipMode::~CVipMode()
{
}

#ifdef TF_DEV_TESTS
static const char *SpMp( void ) { return gpGlobals->maxClients > 1 ? "multiplayer" : "single-player"; }

void CVipMode::Report( const char *stage, bool ok, const char *fmt, ... )
{
	char buf[160];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	ALERT( at_console, "TFVIPTEST %s %s: %s %s\n", SpMp(), stage, ok ? "ok" : "FAIL", buf );
}

static CBasePlayer *PlayerAt( int i )
{
	CBasePlayer *p = i > 0 ? (CBasePlayer *)UTIL_PlayerByIndex( i ) : nullptr;
	return p && p->IsPlayer() ? p : nullptr;
}

// a stage that needs a few frames: after `at` the round must have ended with winner / why (expectEnd) or must still be Live and not escaped
void CVipMode::TestThink( void )
{
	if( !m_pend.stage || gpGlobals->time < m_pend.at )
		return;
	const bool ended = m_phase == Phase::Ended && m_round == m_pend.round;
	bool ok;
	if( m_pend.expectEnd )
		ok = ended && m_endWinner == m_pend.winner && m_endWhy == m_pend.why;
	else
		ok = m_phase == Phase::Live && !m_escaped && m_gone == tf_vip_rules::GoneWhy::None;
	Report( m_pend.stage, ok, "winner=%s why=%s state=%s gone=%s escaped=%d", tf_round_rules::WinnerName( ended ? m_endWinner : Winner::None ),
		tf_round_rules::WhyName( ended ? m_endWhy : tf_round_rules::Why::None ), tf_round_rules::VipStateName( VipNow()), tf_vip_rules::GoneWhyName( m_gone ), m_escaped ? 1 : 0 );
	m_pend.stage = nullptr;
}

void CVipMode::RunStage( const char *what )
{
	CBasePlayer *vip = PlayerAt( m_vip );
	if( !strcmp( what, "status" ))
	{
		ALERT( at_console, "TFVIPTEST %s status: ok mode=vip-assassination round=%d phase=%d vip=%d name=\"%s\" state=%s zones=%d forced=%d\n", SpMp(), m_round, (int)m_phase, m_vip,
			vip ? STRING( vip->pev->netname ) : "", tf_round_rules::VipStateName( VipNow()), tf_vip_zone::Count(), m_forcePick );
		return;
	}
	if( !strcmp( what, "pick" ))
	{
		m_forcePick = CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 0;
		Report( "pick", m_forcePick > 0, "next VIP forced to client %d (then tf_dev_round_restart draw)", m_forcePick );
		return;
	}
	if( !strcmp( what, "hud" ))	// P15ba.5: the VIP index every client is sent (TFVip), and a fresh send to everybody
	{
		int humans = 0;
		for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
		{
			CBasePlayer *p = PlayerAt( i );
			if( p && !FBitSet( p->pev->flags, FL_FAKECLIENT ))
			{
				humans++;
				SendVip( p );
			}
		}
		Report( "hud", m_vip > 0, "TFVip=%d sent to %d humans, announced round time=%.1f", m_vip, humans, m_announceAt );
		return;
	}
	if( !strcmp( what, "model" ))
	{
		const char *key = vip ? PlayerModelKey( vip ) : nullptr;
		const bool installed = tf_vip_server::ModelInstalled();
		Report( "model", vip && ( installed ? ( key && !strcmp( key, "vip" ) && !strcmp( STRING( vip->pev->model ), tf_vip_server::kModelPath )) : ( !key || strcmp( key, "vip" ))),
			"installed=%d key=%s model=%s", installed ? 1 : 0, key ? key : "none", vip ? STRING( vip->pev->model ) : "" );
		return;
	}
	if( !strcmp( what, "spot" ))
	{
		CBaseEntity *s = tf_vip_zone::Start();
		// horizontally within 1 u of the start; vertically within 8 u (the spot is a few units above the floor: he settles on it)
		const Vector dv = ( vip && s ) ? vip->GetAbsOrigin() - s->GetAbsOrigin() : Vector( 9999, 9999, 9999 );
		const float d = ( vip && s ) ? dv.Length() : -1.0f;
		Report( "spot", vip && s && sqrtf( dv.x * dv.x + dv.y * dv.y ) <= 1.0f && fabsf( dv.z ) <= 8.0f, "distance=%.2f origin=(%.1f %.1f %.1f) start=(%.1f %.1f %.1f)", d, vip ? vip->GetAbsOrigin().x : 0.0f, vip ? vip->GetAbsOrigin().y : 0.0f, vip ? vip->GetAbsOrigin().z : 0.0f,
			s ? s->GetAbsOrigin().x : 0.0f, s ? s->GetAbsOrigin().y : 0.0f, s ? s->GetAbsOrigin().z : 0.0f );
		return;
	}
	if( tf_vip_test::IsEquipStage( what ))	// P15ba.3: the equipment stages (kit, armour, drop, pickup, give, change, switch, throw, next)
	{
		tf_vip_test::RunEquipStage( what, vip, m_formerVip );
		return;
	}
	if( m_phase != Phase::Live || !vip || !vip->IsAlive())
	{
		Report( what, false, "needs a Live round with a living VIP (phase=%d vip=%d)", (int)m_phase, m_vip );
		return;
	}
	if( !strcmp( what, "escape" ))
	{
		Vector mn, mx;
		if( !tf_vip_zone::Bounds( 0, mn, mx ))
		{
			Report( "escape", false, "the map has no zone" );
			return;
		}
		UTIL_SetOrigin( vip, ( mn + mx ) * 0.5f );
		m_pend = { "escape", gpGlobals->time + 0.5f, Winner::SpecialForce, tf_round_rules::Why::VipEscaped, true, m_round };
	}
	else if( !strcmp( what, "walkin" ))
	{
		CBasePlayer *o = PlayerAt( CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 0 );
		Vector mn, mx;
		if( !o || o == vip || !o->IsAlive() || !tf_vip_zone::Bounds( 0, mn, mx ))
		{
			Report( "walkin", false, "needs a living non-VIP client number and a zone" );
			return;
		}
		UTIL_SetOrigin( o, ( mn + mx ) * 0.5f );
		m_pend = { "walkin", gpGlobals->time + 0.5f, Winner::None, tf_round_rules::Why::None, false, m_round };
	}
	else if( !strcmp( what, "kill" ))
	{
		vip->pev->health = 0;
		vip->Killed( vip->pev, GIB_NEVER );
		m_pend = { "kill", gpGlobals->time + 0.5f, Winner::Rebel, tf_round_rules::Why::VipAssassinated, true, m_round };
	}
	else if( !strcmp( what, "team" ))
	{
		RequestTeam( vip, 1, "test" );
		m_pend = { "team", gpGlobals->time + 0.5f, Winner::Rebel, tf_round_rules::Why::VipAssassinated, true, m_round };
	}
	else
		ALERT( at_console, "tf_test_vip: unknown stage %s\n", what );
}
#endif

static CVipMode *g_vipMode = nullptr;

namespace tf_vip_mode
{
ITfGameMode *Create( void )
{
	g_vipMode = new CVipMode;
	return g_vipMode;
}

void RegisterCvars( void )
{
	tf_vip_test::Register();
}

bool RunTestStage( const char *what )
{
#ifdef TF_DEV_TESTS
	if( !g_pGameRules || !g_pGameRules->Mode() || g_pGameRules->Mode() != g_vipMode || !g_vipMode )
		return false;
	g_vipMode->RunStage( what );
	return true;
#else
	return false;
#endif
}
}
