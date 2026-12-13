/*
tf_vip_mode.cpp - Tactical Force P15ba.1: the VIP assassination game mode (see tf_vip_mode.h)
Task 1: team rounds decided like the elimination mode (a team wiped out loses, the clock running out is a draw); the VIP himself comes in task 2.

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
#include "tf_vip_mode.h"
#include "tf_team_round_mode.h"
#include "tf_map_reset.h"
#include "tf_round_rules.h"
#include "tf_vip_zone.h"
#include "../tf_vip_test.h"

class CVipMode : public CTeamRoundModeBase
{
public:
	tf_game_mode::Mode Kind() const override { return tf_game_mode::Mode::VipAssassination; }
	const char *GetGameDescription() const override { return "Tactical Force - VIP Assassination"; }

	// D9: no mission yet (task 6), but the real phase, round and clock, so the bots respect the freeze and the restart
	void GetMissionFacts( tf_bot::MissionFacts &out ) const override
	{
		out.hasMission = false;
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
	}

	void OnVipZoneTouch( CBasePlayer *pl ) override {}	// task 2

protected:
	tf_round_rules::Decision DecideRound( const tf_round_rules::Counts &c, bool clockExpired ) override
	{
		return tf_round_rules::DecideElimination( c, clockExpired, true );
	}
	const char *MatchKind( void ) const override { return "vip-assassination"; }
};

namespace tf_vip_mode
{
ITfGameMode *Create( void )
{
	return new CVipMode;
}

void RegisterCvars( void )
{
	tf_vip_test::Register();
}
}
