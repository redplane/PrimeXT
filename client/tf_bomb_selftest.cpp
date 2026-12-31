/*
tf_bomb_selftest.cpp - tf_bomb_selftest console command (Tactical Force P15e)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line.
Exercises (P15g: the notification, client/tf_bomb_notify.h) the pure rules of the bomb (game_shared/tf_bomb_rules.h), the frozen speed (weapons/tf_speed.h) and, P15f, the rounds (game_shared/tf_round_rules.h).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_bomb_rules.h"
#include "tf_radar_order.h"
#include "weapons/tf_speed.h"
#include "tf_round_rules.h"
#include "tf_game_mode.h"
#include "tf_bomb_notify.h"
#include "tf_mission_result.h"
#include "tf_teams.h"
#include "tf_map_reset_rules.h"
#include "hud_panels.h"
#include "hud_glyph_bake.h"
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <vector>
#include <limits>

using namespace tf_bomb_rules;

namespace {

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool Near( float a, float b, float eps = 1e-3f ) { return fabsf( a - b ) <= eps; }

// a fresh arming state started at `now`
PlantState Started( float now )
{
	PlantState s;
	PlantDecide( s, true, true, true, true, now );
	return s;
}

void TestPlantDecide()
{
	PlantState s;
	Check( PlantDecide( s, true, true, true, false, 0.0f ) == PlantAction::RefuseTeam && !s.arming, "plant: a non-Rebel is refused (team)" );
	Check( PlantDecide( s, false, true, true, true, 0.0f ) == PlantAction::RefuseZone && !s.arming, "plant: outside a bomb site is refused (zone)" );
	Check( PlantDecide( s, false, false, true, true, 0.0f ) == PlantAction::RefuseZone, "plant: zone is checked before the ground" );
	Check( PlantDecide( s, true, false, true, true, 0.0f ) == PlantAction::RefuseGround && !s.arming, "plant: airborne in the zone is refused (ground)" );
	Check( PlantDecide( s, false, false, true, false, 0.0f ) == PlantAction::RefuseTeam, "plant: team is checked before the zone" );

	Check( PlantDecide( s, true, true, true, true, 10.0f ) == PlantAction::Start && s.arming && Near( s.armedAt, 13.0f ) && !s.dropAnimDone, "plant: start arms for 3.0 s" );
	Check( PlantDecide( s, true, true, true, true, 11.0f ) == PlantAction::None, "plant: continue at 1.0 s" );
	Check( PlantDecide( s, true, true, true, true, 12.24f ) == PlantAction::None, "plant: no drop animation before armedAt - 0.75" );
	Check( PlantDecide( s, true, true, true, true, 12.25f ) == PlantAction::DropAnim && s.dropAnimDone, "plant: the drop animation at armedAt - 0.75" );
	Check( PlantDecide( s, true, true, true, true, 12.5f ) == PlantAction::None, "plant: the drop animation exactly once" );
	Check( PlantDecide( s, true, true, true, true, 13.0f ) == PlantAction::Plant && !s.arming, "plant: plant at armedAt" );

	s = Started( 0.0f );
	Check( PlantDecide( s, false, true, true, true, 1.0f ) == PlantAction::CancelLeftZone && !s.arming, "plant: cancel when the zone is left" );
	s = Started( 0.0f );
	Check( PlantDecide( s, true, false, true, true, 1.0f ) == PlantAction::CancelAirborne && !s.arming, "plant: cancel when airborne" );
	s = Started( 0.0f );
	Check( PlantDecide( s, true, true, false, true, 1.0f ) == PlantAction::CancelReleased && !s.arming, "plant: cancel when Fire is released" );
	s = Started( 0.0f );
	Check( PlantDecide( s, false, false, false, true, 1.0f ) == PlantAction::CancelLeftZone, "plant: cancel order zone, then ground, then release" );
	s = Started( 0.0f );
	Check( PlantDecide( s, true, true, false, true, 3.5f ) == PlantAction::CancelReleased, "plant: released at the very end still cancels (Fire is checked before the plant)" );
	// a cancelled arming can start again
	Check( PlantDecide( s, true, true, true, true, 20.0f ) == PlantAction::Start && Near( s.armedAt, 23.0f ), "plant: start again after a cancel" );
	Check( !strcmp( PlantActionName( PlantAction::Plant ), "plant" ) && !strcmp( PlantActionName( PlantAction::CancelLeftZone ), "left-zone" )
		&& !strcmp( PlantActionName( PlantAction::CancelAirborne ), "airborne" ) && !strcmp( PlantActionName( PlantAction::CancelReleased ), "released" )
		&& !strcmp( PlantActionName( PlantAction::None ), "none" ) && !strcmp( PlantActionName( PlantAction::RefuseZone ), "refuse-zone" )
		&& !strcmp( PlantActionName( PlantAction::RefuseGround ), "refuse-ground" ) && !strcmp( PlantActionName( PlantAction::RefuseTeam ), "refuse-team" )
		&& !strcmp( PlantActionName( PlantAction::Start ), "start" ) && !strcmp( PlantActionName( PlantAction::DropAnim ), "drop-anim" ), "plant: action names" );
}

void TestTimerClamp()
{
	Check( ClampTimer( 45.0f ) == 45, "timer: 45 -> 45" );
	Check( ClampTimer( 5.0f ) == 10, "timer: 5 -> 10" );
	Check( ClampTimer( 200.0f ) == 90, "timer: 200 -> 90" );
	Check( ClampTimer( 10.0f ) == 10 && ClampTimer( 90.0f ) == 90, "timer: the limits stay" );
	Check( ClampTimer( -3.0f ) == 45 && ClampTimer( 0.0f ) == 45, "timer: negative and zero -> 45" );
	Check( ClampTimer( NAN ) == 45, "timer: NaN -> 45" );
	Check( ClampTimer( 60.7f ) == 60, "timer: a fraction is cut" );
}

void TestBeepWaves()
{
	// timer 45: the interval is 45 / 4 = 11 (integer division), x 0.9 per wave
	Check( Near( WaveStart( 1, 45 ), 0.0f ) && Near( WaveStart( 2, 45 ), 11.0f ) && Near( WaveStart( 3, 45 ), 20.9f ) && Near( WaveStart( 4, 45 ), 29.81f )
		&& Near( WaveStart( 5, 45 ), 37.829f ), "beeps: timer 45 waves start at 0, 11, 20.9, 29.81, 37.829 s" );
	Check( BeepWaveAt( 0.0f, 45 ).wave == 1 && BeepWaveAt( 10.99f, 45 ).wave == 1, "beeps: wave 1 until 11 s" );
	Check( BeepWaveAt( 11.0f, 45 ).wave == 2 && BeepWaveAt( 20.89f, 45 ).wave == 2, "beeps: wave 2" );
	Check( BeepWaveAt( 20.9f, 45 ).wave == 3 && BeepWaveAt( 29.8f, 45 ).wave == 3, "beeps: wave 3" );
	Check( BeepWaveAt( 29.82f, 45 ).wave == 4 && BeepWaveAt( 37.8f, 45 ).wave == 4, "beeps: wave 4" );
	Check( BeepWaveAt( 37.83f, 45 ).wave == 5 && BeepWaveAt( 44.9f, 45 ).wave == 5 && BeepWaveAt( 500.0f, 45 ).wave == 5, "beeps: wave 5 is kept to the end" );
	const float att[5] = { 1.5f, 1.0f, 0.8f, 0.5f, 0.2f };
	bool ok = true;
	const char *names[5] = { "weapons/c4/beep1_c4.wav", "weapons/c4/beep2_c4.wav", "weapons/c4/beep3_c4.wav", "weapons/c4/beep4_c4.wav", "weapons/c4/beep5_c4.wav" };
	for( int w = 1; w <= 5; w++ )
	{
		const BeepWave b = BeepWaveAt( WaveStart( w, 45 ), 45 );
		ok = ok && b.wave == w && Near( b.attenuation, att[w - 1] ) && !strcmp( b.sound, names[w - 1] );
	}
	Check( ok, "beeps: file and attenuation per wave" );
	Check( Near( WaveStart( 2, 10 ), 2.0f ) && Near( WaveStart( 3, 10 ), 3.8f ), "beeps: timer 10 has an interval of 2" );
	Check( Near( WaveStart( 2, 90 ), 22.0f ) && Near( WaveStart( 3, 90 ), 41.8f ), "beeps: timer 90 has an interval of 22" );
	Check( Near( FirstBeepAt(), 0.5f ) && Near( kBeepEvery, 1.4f ) && Near( kBlinkEvery, 2.0f ), "beeps: the first beep at 0.5 s, then every 1.4 s; the blink every 2 s" );
	Check( Near( WaveStart( 9, 45 ), WaveStart( 5, 45 ) ), "beeps: no wave beyond 5" );
}

void TestDefuseTime()
{
	Check( Near( DefuseDuration(), 10.0f ), "defuse: always 10 s (no kit)" );

	DefuseState s;
	Check( DefuseOnUse( s, 3, false, true, true, 0.0f ) == DefuseAction::RefuseTeam && !s.active, "defuse: a Rebel is refused" );
	Check( DefuseOnUse( s, 3, true, false, true, 0.0f ) == DefuseAction::RefuseGround && !s.active, "defuse: airborne is refused" );
	Check( DefuseOnUse( s, 3, true, true, false, 0.0f ) == DefuseAction::RefuseNotArmed && !s.active, "defuse: a bomb that is not armed is refused" );
	Check( DefuseOnUse( s, 3, true, true, true, 5.0f ) == DefuseAction::Start && s.active && s.defuser == 3 && Near( s.startedAt, 5.0f ), "defuse: a Special Force player on the ground starts" );
	Check( DefuseOnUse( s, 4, true, true, true, 5.2f ) == DefuseAction::IgnoreOther && s.defuser == 3, "defuse: a second defuser is ignored" );
	Check( DefuseOnUse( s, 3, true, true, true, 5.3f ) == DefuseAction::Extend && Near( s.lastUse, 5.3f ), "defuse: Use extends" );
	Check( DefuseTick( s, true, true, 5.7f, 50.0f ) == DefuseAction::None && s.active, "defuse: held (gap 0.4 s)" );
	Check( DefuseTick( s, true, true, 5.81f, 50.0f ) == DefuseAction::CancelReleased && !s.active, "defuse: cancel when Use is released for more than 0.5 s" );

	s = DefuseState();
	DefuseOnUse( s, 3, true, true, true, 0.0f );
	Check( DefuseTick( s, false, true, 1.0f, 50.0f ) == DefuseAction::CancelDied && !s.active, "defuse: cancel when the defuser dies" );
	s = DefuseState();
	DefuseOnUse( s, 3, true, true, true, 0.0f );
	Check( DefuseTick( s, true, false, 1.0f, 50.0f ) == DefuseAction::CancelAirborne && !s.active, "defuse: cancel when the defuser is airborne" );
	s = DefuseState();
	Check( DefuseTick( s, true, true, 1.0f, 50.0f ) == DefuseAction::None, "defuse: nothing to tick when nobody defuses" );

	s = DefuseState();
	DefuseOnUse( s, 3, true, true, true, 0.0f );
	float t = 0.0f;
	DefuseAction last = DefuseAction::None;
	for( ; t < 20.0f; t += 0.1f )
	{
		DefuseOnUse( s, 3, true, true, true, t );
		last = DefuseTick( s, true, true, t, 100.0f );
		if( last != DefuseAction::None )
			break;
	}
	Check( last == DefuseAction::Success && t >= 10.0f - 1e-3f && t < 10.15f, "defuse: success after 10 s of held Use" );
	Check( !strcmp( DefuseActionName( DefuseAction::Success ), "success" ) && !strcmp( DefuseActionName( DefuseAction::CancelReleased ), "released" )
		&& !strcmp( DefuseActionName( DefuseAction::CancelAirborne ), "airborne" ) && !strcmp( DefuseActionName( DefuseAction::CancelDied ), "died" )
		&& !strcmp( DefuseActionName( DefuseAction::CancelTime ), "time" ) && !strcmp( DefuseActionName( DefuseAction::None ), "none" )
		&& !strcmp( DefuseActionName( DefuseAction::Start ), "start" ) && !strcmp( DefuseActionName( DefuseAction::Extend ), "extend" )
		&& !strcmp( DefuseActionName( DefuseAction::IgnoreOther ), "ignore-other" ) && !strcmp( DefuseActionName( DefuseAction::RefuseTeam ), "refuse-team" )
		&& !strcmp( DefuseActionName( DefuseAction::RefuseGround ), "refuse-ground" ) && !strcmp( DefuseActionName( DefuseAction::RefuseNotArmed ), "refuse-not-armed" ), "defuse: action names" );
}

void TestBlastDamage()
{
	Check( Near( kRadiusPerDamage, 3.5f ), "blast: radius = 3.5 x damage" );
	Check( Near( BlastDamageAt( 0.0f, 500.0f ), 500.0f ), "blast: 500 at the centre" );
	Check( Near( BlastDamageAt( 875.0f, 500.0f ), 250.0f ), "blast: 250 at 875 u" );
	Check( Near( BlastDamageAt( 1750.0f, 500.0f ), 0.0f ), "blast: 0 at 1750 u" );
	Check( Near( BlastDamageAt( 3000.0f, 500.0f ), 0.0f ), "blast: 0 beyond" );
	Check( Near( BlastDamageAt( 100.0f, 0.0f ), 0.0f ) && Near( BlastDamageAt( 100.0f, -5.0f ), 0.0f ) && Near( BlastDamageAt( 100.0f, NAN ), 0.0f ), "blast: a bad damage gives 0" );
	Check( Near( BlastDamageAt( -10.0f, 500.0f ), 500.0f ) && Near( BlastDamageAt( NAN, 500.0f ), 500.0f ), "blast: a bad distance counts as the centre" );
	Check( ClampBombRadius( 0 ) == 500 && ClampBombRadius( -7 ) == 500, "blast: bombradius 0 or negative -> 500" );
	Check( ClampBombRadius( 5000 ) == 2048 && ClampBombRadius( 2048 ) == 2048 && ClampBombRadius( 350 ) == 350 && ClampBombRadius( 1 ) == 1, "blast: bombradius clamp to 2048" );
}

void TestKnowsBomb()
{
	Check( KnowsBomb( 1, false, false ) && KnowsBomb( 1, true, false ) && KnowsBomb( 1, false, true ), "knows: a Rebel always knows" );
	Check( !KnowsBomb( 2, false, false ), "knows: Special Force, nobody sees it: no" );
	Check( KnowsBomb( 2, true, false ), "knows: Special Force, a teammate sees it: yes" );
	Check( KnowsBomb( 2, false, true ), "knows: Special Force, defusing: yes" );
	Check( !KnowsBomb( 2, false, false ), "knows: no linger: the answer follows the flags at once" );
	Check( !KnowsBomb( 0, true, true ) && !KnowsBomb( 0, false, false ), "knows: unassigned never" );
	Check( !KnowsBomb( 3, true, true ) && !KnowsBomb( -1, true, true ) && !KnowsBomb( 99, true, true ), "knows: any other team value never" );
}

void TestInfoTargetZone()
{
	Check( InInfoTargetZone( 255.9f ), "zone: 255.9 u is in" );
	Check( InInfoTargetZone( 256.0f ), "zone: 256 u is in" );
	Check( !InInfoTargetZone( 256.1f ), "zone: 256.1 u is out" );
	Check( Near( kZoneRadius, 256.0f ), "zone: the radius is 256" );
}

// the planted bomb's two timers against each other, as CPlantedC4::C4Think runs them
void TestExplodeVsDefuse()
{
	// a defuse that completes before the blow time wins
	DefuseState s;
	DefuseOnUse( s, 2, true, true, true, 30.0f );
	DefuseAction a = DefuseAction::None;
	float t = 30.0f;
	for( ; t < 60.0f && a == DefuseAction::None; t += 0.1f )
	{
		DefuseOnUse( s, 2, true, true, true, t );
		a = DefuseTick( s, true, true, t, 45.0f );
	}
	Check( a == DefuseAction::Success && t < 45.0f, "explode vs defuse: a defuse that completes at 40 s with a blow time of 45 s wins" );

	// the blow time comes first while defusing: the defuse is cut
	s = DefuseState();
	DefuseOnUse( s, 2, true, true, true, 40.0f );
	a = DefuseAction::None;
	for( t = 40.0f; t < 60.0f && a == DefuseAction::None; t += 0.1f )
	{
		DefuseOnUse( s, 2, true, true, true, t );
		a = DefuseTick( s, true, true, t, 45.0f );
	}
	Check( a == DefuseAction::CancelTime && t >= 45.0f && t < 45.2f && !s.active, "explode vs defuse: the blow time reached while defusing cuts the defuse" );

	// the defuse that would finish exactly at the blow time wins (<=)
	s = DefuseState();
	DefuseOnUse( s, 2, true, true, true, 35.0f );
	DefuseOnUse( s, 2, true, true, true, 45.0f );	// Use held to the end
	Check( DefuseTick( s, true, true, 45.0f, 45.0f ) == DefuseAction::Success, "explode vs defuse: a defuse that finishes at the blow time wins" );
}

// P15i: the radar flags of the bomb per team (design 3.1)
const int kT = kRadarFlagTeammate, kS = kRadarFlagSpotted, kB = kRadarFlagBomb;
int Bits( BombKind k ) { return kB | ( (int)k << kRadarBombKindShift ); }

void TestRadarBombFlagsRebel()
{
	const BombKind kinds[3] = { BombKind::Carried, BombKind::Dropped, BombKind::Planted };
	for( int i = 0; i < 3; i++ )
	{
		const BombKind k = kinds[i];
		const int want = k == BombKind::Carried ? ( kT | Bits( k )) : Bits( k );
		char name[96];
		snprintf( name, sizeof( name ), "radar flags Rebel kind %d: always, whatever knowsBomb and carrierSpotted say", (int)k );
		Check( RadarBombFlags( 1, true, true, k, false, false ) == want && RadarBombFlags( 1, true, false, k, false, true ) == want
			&& RadarBombFlags( 1, true, false, k, true, false ) == want, name );
	}
	Check( RadarBombFlags( 1, true, true, BombKind::Carried, true, false ) == ( kT | Bits( BombKind::Carried )), "radar flags Rebel: the carrier himself gets TEAMMATE | BOMB | carried (his own entry)" );
	Check( ( RadarBombFlags( 1, true, true, BombKind::Planted, false, false ) & ( kT | kS )) == 0, "radar flags Rebel: dropped / planted carry no team flag (an entry of their own)" );
	Check( RadarBombFlags( 1, false, true, BombKind::Planted, false, false ) == 0, "radar flags Rebel: a dead client gets none" );
	Check( RadarBombFlags( 1, true, true, BombKind::None, false, false ) == 0, "radar flags Rebel: no bomb, no flags" );
}

void TestRadarBombFlagsSpecialForce()
{
	Check( RadarBombFlags( 2, true, true, BombKind::Carried, false, false ) == 0, "radar flags SF carried: 0 while the carrier is not spotted (knowsBomb does not matter)" );
	Check( RadarBombFlags( 2, true, false, BombKind::Carried, false, true ) == ( kS | Bits( BombKind::Carried )), "radar flags SF carried: SPOTTED | BOMB | carried once the carrier is spotted" );
	Check( RadarBombFlags( 2, true, true, BombKind::Carried, true, true ) == 0, "radar flags SF carried: a Special Force client never carries it, 0" );
	Check( RadarBombFlags( 2, true, false, BombKind::Dropped, false, true ) == 0 && RadarBombFlags( 2, true, false, BombKind::Planted, false, true ) == 0, "radar flags SF dropped / planted: 0 when knowsBomb is false (a spotted carrier is no help)" );
	Check( RadarBombFlags( 2, true, true, BombKind::Dropped, false, false ) == Bits( BombKind::Dropped ), "radar flags SF dropped: BOMB | dropped when knowsBomb" );
	Check( RadarBombFlags( 2, true, true, BombKind::Planted, false, false ) == Bits( BombKind::Planted ), "radar flags SF planted: BOMB | planted when knowsBomb (seen or defusing)" );
	Check( RadarBombFlags( 2, false, true, BombKind::Planted, false, false ) == 0 && RadarBombFlags( 2, false, true, BombKind::Carried, false, true ) == 0, "radar flags SF: a dead client gets none" );
	Check( RadarBombFlags( 0, true, true, BombKind::Planted, false, true ) == 0 && RadarBombFlags( 3, true, true, BombKind::Dropped, false, true ) == 0 && RadarBombFlags( -1, true, true, BombKind::Carried, false, true ) == 0, "radar flags Unassigned / unknown team: 0" );
	Check( RadarBombFlags( 2, true, true, BombKind::None, false, true ) == 0, "radar flags SF: no bomb, no flags" );
	// classic mode: the server never asks (no bomb exists); the client side gate is tested in tf_minimap_selftest
	Check( RadarBombKindOf( 0 ) == BombKind::None && RadarBombKindOf( kB ) == BombKind::None && RadarBombKindOf( 3 << kRadarBombKindShift ) == BombKind::None, "radar kind: no BOMB bit or kind 0 is None" );
	Check( RadarBombKindOf( Bits( BombKind::Carried )) == BombKind::Carried && RadarBombKindOf( kT | Bits( BombKind::Dropped )) == BombKind::Dropped && RadarBombKindOf( kS | Bits( BombKind::Planted )) == BombKind::Planted, "radar kind: decodes 1 / 2 / 3 next to the team bits" );
	Check( RadarBombKindOf( 0xC0 | Bits( BombKind::Planted )) == BombKind::Planted && RadarBombKindOf( 0xC0 ) == BombKind::None, "radar kind: unknown high bits are ignored" );
}

// the entry limit never cuts the bomb entry (R5)
void TestRadarOrder()
{
	using tf_radar_order::Item;
	std::vector<Item> v;
	for( int i = 0; i < 64; i++ )
		v.push_back( Item{ 100.0f + (float)i, false, i } );
	v.push_back( Item{ 9000.0f, true, 99 } );	// the farthest, but the bomb
	int n = tf_radar_order::Order( v, 64 );
	Check( n == 64 && v.size() == 64 && v[0].id == 99 && v[0].bomb, "radar order: 64 normal + 1 bomb entry keeps the bomb, first" );
	Check( v[1].id == 0 && v[63].id == 62, "radar order: the others stay nearest first, the farthest normal entry is the one cut" );

	v.clear();
	v.push_back( Item{ 500.0f, false, 1 } ); v.push_back( Item{ 100.0f, false, 2 } ); v.push_back( Item{ 100.0f, false, 3 } ); v.push_back( Item{ 700.0f, true, 4 } );
	n = tf_radar_order::Order( v, 64 );
	Check( n == 4 && v[0].id == 4 && v[1].id == 2 && v[2].id == 3 && v[3].id == 1, "radar order: bomb first, then nearest first, ties keep their order" );

	v.clear();
	n = tf_radar_order::Order( v, 64 );
	Check( n == 0, "radar order: an empty list stays empty" );

	v.push_back( Item{ 1.0f, false, 1 } ); v.push_back( Item{ 2.0f, true, 2 } ); v.push_back( Item{ 3.0f, true, 3 } );
	n = tf_radar_order::Order( v, 2 );
	Check( n == 2 && v[0].id == 2 && v[1].id == 3, "radar order: more bomb entries than the limit cut by distance among themselves" );
	n = tf_radar_order::Order( v, -5 );
	Check( n == 0 && v.empty(), "radar order: a negative limit keeps none" );
}

void TestFrozenSpeed()
{
	using namespace tf_speed;
	Check( Near( EffectiveMaxSpeed( true, false, true, 0.0f, true ), kFrozenSpeed ) && Near( kFrozenSpeed, 1.0f ), "speed: a frozen player moves at 1 u/s" );
	Check( Near( EffectiveMaxSpeed( true, false, true, 0.0f, false ), kBaseMaxSpeed ) && Near( EffectiveMaxSpeed( true, false, true, 0.0f ), kBaseMaxSpeed ), "speed: not frozen is unchanged (the argument defaults to false)" );
	Check( Near( EffectiveMaxSpeed( false, false, true, 0.0f, true ), 0.0f ) && Near( EffectiveMaxSpeed( true, true, true, 0.0f, true ), 0.0f ), "speed: dead or observing is 0 even when frozen" );
	Check( IsFrozenSpeed( 1.0f ) && IsFrozenSpeed( 1.5f ) && !IsFrozenSpeed( 1.6f ) && !IsFrozenSpeed( 0.0f ) && !IsFrozenSpeed( -1.0f ) && !IsFrozenSpeed( 225.0f ) && !IsFrozenSpeed( 120.0f ), "speed: the client reads a freeze from the server's maxspeed" );
}

// ---- P15f: the rounds ----
using namespace tf_round_rules;

Counts Cn( int rebels, int rebelsAlive, int sf, int sfAlive )
{
	Counts c = { rebels, rebelsAlive, rebels - rebelsAlive, sf, sfAlive, sf - sfAlive };
	return c;
}

bool Is( const Decision &d, Winner w, Why y ) { return d.winner == w && d.why == y; }

// P15az.7: the team rounds with no mission (fy_ / aim_ / cs_)
void TestRoundDecideElimination()
{
	// a team wiped out loses, a team of one included
	Check( Is( DecideElimination( Cn( 2, 1, 2, 0 ), false, true ), Winner::Rebel, Why::SfEliminated ), "elimination: every Special Force dead, a Rebel alive -> Rebel (sf-eliminated)" );
	Check( Is( DecideElimination( Cn( 2, 0, 2, 1 ), false, true ), Winner::SpecialForce, Why::RebelsEliminated ), "elimination: every Rebel dead, a Special Force alive -> Special Force (rebels-eliminated)" );
	Check( Is( DecideElimination( Cn( 1, 0, 0, 0 ), false, true ), Winner::SpecialForce, Why::RebelsEliminated ), "elimination: a lone Rebel dead with nobody on Special Force -> Special Force wins" );
	Check( Is( DecideElimination( Cn( 0, 0, 1, 0 ), false, true ), Winner::Rebel, Why::SfEliminated ), "elimination: a lone Special Force dead with nobody on Rebel -> Rebel wins" );
	Check( Is( DecideElimination( Cn( 1, 0, 1, 1 ), false, true ), Winner::SpecialForce, Why::RebelsEliminated ), "elimination: a team of one wiped out loses to a team of one" );
	// everybody dead on both teams: a draw
	Check( Is( DecideElimination( Cn( 2, 0, 2, 0 ), false, true ), Winner::Draw, Why::AllDead ), "elimination: both teams dead -> Draw (all-dead)" );
	// the round clock
	Check( Is( DecideElimination( Cn( 2, 2, 2, 2 ), true, true ), Winner::Draw, Why::TimeUp ), "elimination: the clock expired with both teams alive -> Draw (time-up)" );
	Check( Is( DecideElimination( Cn( 2, 1, 2, 1 ), true, true ), Winner::Draw, Why::TimeUp ), "elimination: the clock expired with both teams hurt -> Draw (time-up)" );
	Check( Is( DecideElimination( Cn( 1, 1, 0, 0 ), true, true ), Winner::Draw, Why::TimeUp ), "elimination: a lone Rebel alive when the clock expires -> Draw (time-up)" );
	Check( Is( DecideElimination( Cn( 2, 2, 2, 0 ), true, true ), Winner::Rebel, Why::SfEliminated ), "elimination: an extermination beats the clock" );
	Check( Is( DecideElimination( Cn( 2, 0, 2, 0 ), true, true ), Winner::Draw, Why::AllDead ), "elimination: everybody dead beats the clock (all-dead, not time-up)" );
	// no decision
	Check( Is( DecideElimination( Cn( 2, 2, 2, 2 ), false, true ), Winner::None, Why::None ), "elimination: both teams alive, the clock running -> no decision" );
	Check( Is( DecideElimination( Cn( 1, 1, 0, 0 ), false, true ), Winner::None, Why::None ), "elimination: a lone living Rebel with nobody on Special Force and time left -> no decision" );
	Check( Is( DecideElimination( Cn( 0, 0, 0, 0 ), false, true ), Winner::None, Why::None ) && Is( DecideElimination( Cn( 0, 0, 0, 0 ), true, true ), Winner::None, Why::None ),
		"elimination: nobody on a team -> no round, no decision (also with the clock expired)" );
	// the one-team rule off
	Check( Is( DecideElimination( Cn( 1, 0, 0, 0 ), false, false ), Winner::None, Why::None ) && Is( DecideElimination( Cn( 1, 1, 0, 0 ), true, false ), Winner::None, Why::None ),
		"elimination: one-team rule off and a team with no player -> no decision (also with the clock expired)" );
	Check( Is( DecideElimination( Cn( 2, 0, 2, 1 ), false, false ), Winner::SpecialForce, Why::RebelsEliminated ), "elimination: one-team rule off, both teams present -> the elimination rows apply" );
	// the bomb rows are not used: the same counts through Decide with a planted bomb would wait for the bomb
	Check( !Is( DecideElimination( Cn( 2, 0, 2, 1 ), false, true ), Winner::None, Why::None ), "elimination: no bomb state is read (rebels dead ends the round)" );
}

void TestRoundDecide()
{
	const BombState none = { false, false, false }, planted = { true, false, false }, exploded = { false, true, false }, defused = { false, false, true };
	const BombState plantedExploded = { true, true, false }, plantedDefused = { true, false, true }, both = { false, true, true };

	// row 2 and 3: the bomb events
	Check( Is( Decide( Cn( 2, 2, 2, 2 ), exploded, false, true ), Winner::Rebel, Why::TargetBombed ), "round: exploded -> Rebel win (target-bombed)" );
	Check( Is( Decide( Cn( 2, 2, 2, 2 ), defused, false, true ), Winner::SpecialForce, Why::BombDefused ), "round: defused -> Special Force win (bomb-defused)" );
	Check( Is( Decide( Cn( 2, 0, 2, 0 ), exploded, true, true ), Winner::Rebel, Why::TargetBombed ), "round: exploded beats everybody dead and the clock" );
	Check( Is( Decide( Cn( 2, 2, 2, 0 ), plantedExploded, false, true ), Winner::Rebel, Why::TargetBombed ), "round: exploded beats an extermination (the blast killed the last Special Force)" );
	Check( Is( Decide( Cn( 2, 0, 2, 2 ), plantedDefused, true, true ), Winner::SpecialForce, Why::BombDefused ), "round: defused beats Rebels eliminated and the time-out" );
	Check( Is( Decide( Cn( 2, 2, 2, 2 ), both, false, true ), Winner::Rebel, Why::TargetBombed ), "round: exploded and defused at once -> exploded first (CS order)" );

	// row 4: Special Force eliminated, also with the bomb planted
	Check( Is( Decide( Cn( 2, 1, 2, 0 ), none, false, true ), Winner::Rebel, Why::SfEliminated ), "round: all Special Force dead, a Rebel alive -> Rebel win (sf-eliminated)" );
	Check( Is( Decide( Cn( 2, 1, 2, 0 ), planted, false, true ), Winner::Rebel, Why::SfEliminated ), "round: sf-eliminated also with the bomb planted" );
	Check( !Is( Decide( Cn( 2, 2, 2, 1 ), none, false, true ), Winner::Rebel, Why::SfEliminated ), "round: one Special Force alive -> no extermination" );

	// row 5: Rebels eliminated, only without a plant
	Check( Is( Decide( Cn( 2, 0, 2, 1 ), none, false, true ), Winner::SpecialForce, Why::RebelsEliminated ), "round: all Rebels dead, a Special Force alive, no bomb -> Special Force win (rebels-eliminated)" );
	Check( Decide( Cn( 2, 0, 2, 1 ), planted, false, true ).winner == Winner::None, "round: all Rebels dead with the bomb planted -> no decision (the bomb decides)" );
	Check( Decide( Cn( 2, 1, 2, 1 ), none, false, true ).winner == Winner::None, "round: both teams alive -> no decision" );

	// row 6: everybody dead
	Check( Is( Decide( Cn( 1, 0, 1, 0 ), none, false, true ), Winner::Draw, Why::AllDead ), "round: everybody dead, no bomb -> draw (all-dead)" );
	Check( Is( Decide( Cn( 1, 0, 1, 0 ), planted, false, true ), Winner::Rebel, Why::SfEliminated ), "round: everybody dead with the bomb planted -> Rebel win at once (sf-eliminated; P15cl.1c, human 2026-12-25: was: the bomb decides)" );
	Check( Is( Decide( Cn( 1, 0, 1, 0 ), none, true, true ), Winner::Draw, Why::AllDead ), "round: everybody dead beats the time-out (draw)" );

	// row 7: the clock
	Check( Is( Decide( Cn( 2, 2, 2, 2 ), none, true, true ), Winner::SpecialForce, Why::TargetSaved ), "round: time-out, no bomb -> Special Force win (target-saved)" );
	Check( Decide( Cn( 2, 2, 2, 2 ), none, false, true ).winner == Winner::None, "round: the clock still running -> no decision" );
	Check( Decide( Cn( 2, 2, 2, 2 ), planted, true, true ).winner == Winner::None, "round: time-out with the bomb planted -> no decision (a planted bomb stops the clock)" );
	Check( Is( Decide( Cn( 2, 0, 2, 1 ), none, true, true ), Winner::SpecialForce, Why::RebelsEliminated ), "round: rebels-eliminated comes before target-saved" );

	// one team empty (Q-F1b, P15az.1): rows 2 to 5 and 7 apply, 6 (draw) does not
	Check( Is( Decide( Cn( 1, 1, 0, 0 ), exploded, false, true ), Winner::Rebel, Why::TargetBombed ), "round: a lone Rebel's explosion ends the round (one-team rule on)" );
	Check( Is( Decide( Cn( 1, 1, 0, 0 ), defused, false, true ), Winner::SpecialForce, Why::BombDefused ), "round: defused with no Special Force counted (one-team rule on)" );
	Check( Is( Decide( Cn( 1, 1, 0, 0 ), none, true, true ), Winner::SpecialForce, Why::TargetSaved ), "round: a lone Rebel's time-out -> Special Force win (one-team rule on)" );
	Check( Is( Decide( Cn( 1, 0, 0, 0 ), none, false, true ), Winner::SpecialForce, Why::RebelsEliminated ), "round: a lone Rebel dead, no bomb -> Special Force win (rebels-eliminated, P15az.1)" );
	Check( Is( Decide( Cn( 0, 0, 1, 0 ), none, false, true ), Winner::Rebel, Why::SfEliminated ), "round: a lone Special Force dead -> Rebel win (sf-eliminated, P15az.1)" );
	Check( Decide( Cn( 1, 0, 0, 0 ), planted, false, true ).winner == Winner::None, "round: a lone Rebel dead with the bomb planted -> the bomb decides (P15az.1)" );
	Check( Is( Decide( Cn( 1, 0, 0, 0 ), plantedExploded, false, true ), Winner::Rebel, Why::TargetBombed ), "round: a lone Rebel dead, the bomb exploded -> Rebel win (target-bombed, P15az.1)" );
	Check( Is( Decide( Cn( 0, 0, 1, 0 ), planted, false, true ), Winner::Rebel, Why::SfEliminated ), "round: a lone Special Force dead with a bomb flag -> Rebel win (row order, P15az.1)" );
	Check( Is( Decide( Cn( 2, 0, 0, 0 ), none, false, true ), Winner::SpecialForce, Why::RebelsEliminated ), "round: two Rebels, both dead, no Special Force -> Special Force win (P15az.1)" );
	Check( Decide( Cn( 2, 1, 0, 0 ), none, false, true ).winner == Winner::None, "round: two Rebels, one alive, no Special Force -> no decision (P15az.1)" );
	Check( Decide( Cn( 1, 0, 0, 0 ), none, false, false ).winner == Winner::None, "round: a lone Rebel dead, one-team rule off -> free play, no decision (P15az.1)" );
	Check( Is( Decide( Cn( 1, 0, 1, 0 ), none, false, true ), Winner::Draw, Why::AllDead ), "round: both teams present and dead -> draw still needs both teams (P15az.1)" );
	// P15az.1: Eliminated directly (the shared rows 4 to 6)
	Check( Is( Eliminated( Cn( 1, 0, 0, 0 ), false ), Winner::SpecialForce, Why::RebelsEliminated ) && Eliminated( Cn( 1, 0, 0, 0 ), true ).winner == Winner::None, "eliminated: a lone Rebel dead, with and without a bomb" );
	Check( Is( Eliminated( Cn( 0, 0, 1, 0 ), false ), Winner::Rebel, Why::SfEliminated ) && Is( Eliminated( Cn( 0, 0, 1, 0 ), true ), Winner::Rebel, Why::SfEliminated ), "eliminated: a lone Special Force dead, with and without a bomb" );
	Check( Is( Eliminated( Cn( 1, 0, 1, 0 ), false ), Winner::Draw, Why::AllDead ) && Eliminated( Cn( 1, 0, 1, 0 ), true ).winner == Winner::None, "eliminated: everybody dead is a draw only without a bomb" );
	Check( Eliminated( Cn( 1, 1, 1, 1 ), false ).winner == Winner::None && Eliminated( Cn( 0, 0, 0, 0 ), false ).winner == Winner::None && Eliminated( Cn( 0, 0, 0, 0 ), true ).winner == Winner::None, "eliminated: everybody alive or nobody -> no decision" );
	Check( Decide( Cn( 1, 1, 0, 0 ), exploded, true, false ).winner == Winner::None, "round: one team empty, one-team rule off -> no decision even with an explosion (waiting)" );
	Check( Decide( Cn( 0, 0, 1, 1 ), none, true, false ).winner == Winner::None, "round: the other team empty, one-team rule off -> no decision" );
	Check( Is( Decide( Cn( 1, 1, 1, 1 ), exploded, false, false ), Winner::Rebel, Why::TargetBombed ), "round: both teams present, one-team rule off -> the rules apply" );

	// nobody on a team: no round
	Check( Decide( Cn( 0, 0, 0, 0 ), exploded, true, true ).winner == Winner::None && Decide( Cn( 0, 0, 0, 0 ), none, true, false ).winner == Winner::None, "round: nobody on a team -> no decision (idle)" );

	Check( strcmp( WhyName( Why::TargetBombed ), "target-bombed" ) == 0 && strcmp( WhyName( Why::BombDefused ), "bomb-defused" ) == 0 && strcmp( WhyName( Why::SfEliminated ), "sf-eliminated" ) == 0
		&& strcmp( WhyName( Why::RebelsEliminated ), "rebels-eliminated" ) == 0 && strcmp( WhyName( Why::AllDead ), "all-dead" ) == 0 && strcmp( WhyName( Why::TargetSaved ), "target-saved" ) == 0
		&& WhyName( Why::None )[0] == 0 && strcmp( WhyName( Why::TimeUp ), "time-up" ) == 0, "round: the Why names (time-up: P15az.7)" );
	Check( strcmp( WinnerName( Winner::Rebel ), "rebel" ) == 0 && strcmp( WinnerName( Winner::SpecialForce ), "sf" ) == 0 && strcmp( WinnerName( Winner::Draw ), "draw" ) == 0 && strcmp( WinnerName( Winner::None ), "none" ) == 0, "round: the Winner names" );
}

// P15cl.1: in a Ghost match (the bomb defuse rule, the Ghosts are the Rebels) the planted bomb decides the round even when every ghost is dead
void TestPlantedGhostsDead()
{
	const BombState none = { false, false, false }, planted = { true, false, false }, plantedExploded = { true, true, false }, plantedDefused = { true, false, true };
	Check( Decide( Cn( 3, 0, 3, 3 ), planted, false, true ).winner == Winner::None, "ghosts dead: every Rebel dead with the bomb planted -> the round goes on" );
	Check( Decide( Cn( 3, 0, 3, 3 ), planted, true, true ).winner == Winner::None, "ghosts dead: ... also with the clock expired (a planted bomb stops it)" );
	Check( Is( Decide( Cn( 3, 0, 3, 3 ), plantedExploded, false, true ), Winner::Rebel, Why::TargetBombed ), "ghosts dead: the bomb explodes -> Rebel win (target-bombed), every ghost dead" );
	Check( Is( Decide( Cn( 3, 0, 3, 3 ), plantedDefused, false, true ), Winner::SpecialForce, Why::BombDefused ), "ghosts dead: the bomb is defused -> Special Force win (bomb-defused)" );
	Check( Is( Decide( Cn( 3, 0, 3, 0 ), planted, false, true ), Winner::Rebel, Why::SfEliminated ), "ghosts dead: every Rebel and every Special Force dead, planted -> Rebel win at once (P15cl.1c, every bomb round)" );
	// P15cl.1b / P15cl.1c (every bomb round): the bomb planted and every Special Force dead -> the Rebels win at once, also with every ghost dead
	Check( Is( Decide( Cn( 3, 1, 3, 0 ), planted, false, true ), Winner::Rebel, Why::SfEliminated ), "all dead: a ghost alive, every Special Force dead, planted -> Rebel win (row 4)" );
	Check( Decide( Cn( 3, 0, 3, 0 ), none, false, true ).winner == Winner::Draw, "all dead: everybody dead with no bomb planted -> still a draw (the rule needs the plant)" );
	Check( Decide( Cn( 3, 0, 3, 1 ), planted, false, true ).winner == Winner::None, "all dead: every ghost dead, a Special Force alive, planted -> the bomb decides" );
	Check( Is( Decide( Cn( 3, 0, 3, 0 ), plantedDefused, false, true ), Winner::SpecialForce, Why::BombDefused ), "all dead: defused beats the all-dead win" );
	Check( Is( Decide( Cn( 3, 0, 3, 0 ), plantedExploded, false, true ), Winner::Rebel, Why::TargetBombed ), "all dead: exploded keeps target-bombed" );
	Check( Decide( Cn( 3, 0, 0, 0 ), planted, false, true ).winner == Winner::None, "all dead: no Special Force on the map, every ghost dead, planted -> the bomb decides" );
	Check( Is( Decide( Cn( 3, 0, 3, 0 ), plantedExploded, false, true ), Winner::Rebel, Why::TargetBombed ), "ghosts dead: everybody dead, the bomb explodes -> Rebel win" );
	Check( Decide( Cn( 1, 0, 3, 2 ), planted, false, true ).winner == Winner::None, "ghosts dead: the lone planter dies after the plant -> the round goes on" );
	Check( Is( Decide( Cn( 3, 0, 3, 3 ), none, false, true ), Winner::SpecialForce, Why::RebelsEliminated ), "ghosts dead: no bomb planted -> Special Force win (rebels-eliminated)" );
}

void TestRoundSettings()
{
	Check( Near( kDefaultRoundTimeMin, 2.5f ) && Near( kDefaultFreeze, 0.0f ) && kDefaultMaxRounds == 9 && Near( kDefaultRestartDelay, 5.0f ), "round: defaults 2.5 min / 0 s freeze / 9 rounds / 5 s delay (the TFM values)" );
	const float nan = nanf( "" );
	Check( Near( ClampRoundTime( 2.5f ), 2.5f ) && Near( ClampRoundTime( 0.2f ), 1.0f ) && Near( ClampRoundTime( -3.0f ), 1.0f ) && Near( ClampRoundTime( 99.0f ), 9.0f ) && Near( ClampRoundTime( nan ), 2.5f ) && Near( ClampRoundTime( 1.0f ), 1.0f ) && Near( ClampRoundTime( 9.0f ), 9.0f ), "round: mp_roundtime clamps to 1..9 (NaN -> 2.5)" );
	// P15cm.7 (H45, human 2026-12-27): mp_roundtime 0 = the mode's own default (hostage rescue 5, Zombie 3, else 2.5); a host value wins
	{
		using tf_game_mode::Mode;
		Check( Near( tf_game_mode::DefaultRoundMinutes( Mode::HostageRescue ), 5.0f ) && Near( tf_game_mode::DefaultRoundMinutes( Mode::Zombie ), 3.0f ) && Near( tf_game_mode::DefaultRoundMinutes( Mode::BombDefuse ), 2.5f ) && Near( tf_game_mode::DefaultRoundMinutes( Mode::Elimination ), 2.5f )
			&& Near( tf_game_mode::DefaultRoundMinutes( Mode::VipAssassination ), 2.5f ) && Near( tf_game_mode::DefaultRoundMinutes( Mode::TeamDeathmatch ), 2.5f ) && Near( tf_game_mode::DefaultRoundMinutes( Mode::Classic ), 2.5f ), "round: default minutes per mode (hostage 5, zombie 3, else 2.5)" );
		const float h = tf_game_mode::DefaultRoundMinutes( Mode::HostageRescue ), b = tf_game_mode::DefaultRoundMinutes( Mode::BombDefuse );
		Check( Near( RoundMinutes( kRoundTimeAuto, h ), 5.0f ) && Near( RoundMinutes( 0.0f, b ), 2.5f ) && Near( RoundMinutes( 2.5f, h ), 2.5f ) && Near( RoundMinutes( 4.0f, h ), 4.0f ) && Near( RoundMinutes( 99.0f, h ), 9.0f ) && Near( RoundMinutes( -1.0f, h ), 1.0f ) && Near( RoundMinutes( nan, h ), 2.5f ), "round: mp_roundtime 0 is the mode's default, an explicit value (even 2.5) wins" );
	}
	Check( Near( ClampFreeze( 0.0f ), 0.0f ) && Near( ClampFreeze( 6.0f ), 6.0f ) && Near( ClampFreeze( -5.0f ), 0.0f ) && Near( ClampFreeze( 600.0f ), 60.0f ) && Near( ClampFreeze( nan ), 0.0f ), "round: mp_freezetime clamps to 0..60 (NaN -> 0)" );
	Check( ClampMaxRounds( 9.0f ) == 9 && ClampMaxRounds( 0.0f ) == 0 && ClampMaxRounds( -4.0f ) == 0 && ClampMaxRounds( 100000.0f ) == 250 && ClampMaxRounds( nan ) == 9 && ClampMaxRounds( 3.9f ) == 3, "round: mp_maxrounds clamps to 0..250 (NaN -> 9, fractions cut)" );
	Check( Near( ClampRestartDelay( 5.0f ), 5.0f ) && Near( ClampRestartDelay( 0.0f ), 1.0f ) && Near( ClampRestartDelay( -1.0f ), 1.0f ) && Near( ClampRestartDelay( 99.0f ), 15.0f ) && Near( ClampRestartDelay( nan ), 5.0f ), "round: mp_round_restart_delay clamps to 1..15 (NaN -> 5)" );
	Check( !MatchOver( 9, 0 ) && !MatchOver( 1000, 0 ) && !MatchOver( 8, 9 ) && MatchOver( 9, 9 ) && MatchOver( 10, 9 ) && !MatchOver( 0, 9 ) && !MatchOver( 5, -1 ), "round: the match ends when the round target is reached (0 = never)" );

	char buf[16];
	Check( FormatClock( 150.0f, buf, sizeof( buf )) == 4 && strcmp( buf, "2:30" ) == 0, "round: the clock shows 150 s as 2:30" );
	Check( FormatClock( 149.2f, buf, sizeof( buf )) == 4 && strcmp( buf, "2:30" ) == 0, "round: the clock rounds the seconds up (149.2 -> 2:30)" );
	Check( FormatClock( 9.0f, buf, sizeof( buf )) == 4 && strcmp( buf, "0:09" ) == 0 && FormatClock( 0.0f, buf, sizeof( buf )) == 4 && strcmp( buf, "0:00" ) == 0, "round: the clock pads the seconds (0:09, 0:00)" );
	Check( FormatClock( -3.0f, buf, sizeof( buf )) == 4 && strcmp( buf, "0:00" ) == 0 && FormatClock( nanf( "" ), buf, sizeof( buf )) == 4 && strcmp( buf, "0:00" ) == 0, "round: a negative or NaN time shows 0:00" );
	Check( FormatClock( 600.0f, buf, sizeof( buf )) == 5 && strcmp( buf, "10:00" ) == 0 && FormatClock( 1e9f, buf, sizeof( buf )) == 5 && strcmp( buf, "99:59" ) == 0, "round: ten minutes and more (10:00, capped at 99:59)" );
	Check( FormatClock( 5.0f, buf, 6 ) == 0 && FormatClock( 5.0f, nullptr, 16 ) == 0, "round: a buffer that is too small or missing gives 0" );
}

void TestLateJoin()
{
	Check( CanLateSpawn( 0.0f ) && CanLateSpawn( 19.9f ), "late join: 0 s and 19.9 s into the round spawn at once" );
	Check( !CanLateSpawn( 20.0f ) && !CanLateSpawn( 20.1f ) && !CanLateSpawn( 150.0f ), "late join: 20.0 s and later wait for the next round" );
	Check( CanLateSpawn( -1.0f ), "late join: a negative time (a clock jump) spawns" );
}

// P15cv.4 (Q14, H134): a team-less spectator of a Live hostage round never spawns in it, whatever the clock says
void TestMaySpawnLate()
{
	Check( MaySpawnLate( false, CanLateSpawn( 5.0f )), "spectator rule: a joiner who was never a spectator, 5 s in: spawns" );
	Check( !MaySpawnLate( false, CanLateSpawn( 25.0f )), "spectator rule: a joiner who was never a spectator, 25 s in: waits (as before)" );
	Check( !MaySpawnLate( true, CanLateSpawn( 0.0f )) && !MaySpawnLate( true, CanLateSpawn( 19.9f )), "spectator rule: a player who was a spectator in the Live round waits for the next round even inside the 20 s window" );
	Check( !MaySpawnLate( true, false ) && MaySpawnLate( false, true ), "spectator rule: the mode's own window (Zombie) still decides for everybody else" );
}

// P15ce.1: a human who joins after the late-spawn window restarts the round while at most one human takes part in it
void TestRestartForJoiner()
{
	JoinFacts f = { true, 25.0f, true, 1 };
	Check( RestartForJoiner( f ), "restart for joiner: a human at 25 s with one human in the round -> restart" );
	f.humansInRound = 0;
	Check( RestartForJoiner( f ), "restart for joiner: the only human taking part left (0 humans in the round, bots only) -> restart" );
	f.humansInRound = 2;
	Check( !RestartForJoiner( f ), "restart for joiner: two humans already play -> the third waits" );
	f.humansInRound = 1; f.human = false;
	Check( !RestartForJoiner( f ), "restart for joiner: a bot never restarts the round" );
	f.human = true; f.secondsIntoLive = 19.9f;
	Check( !RestartForJoiner( f ), "restart for joiner: 19.9 s into the round he spawns (no restart)" );
	f.secondsIntoLive = 20.0f;
	Check( RestartForJoiner( f ), "restart for joiner: 20.0 s is already too late to spawn -> restart" );
	f.secondsIntoLive = -1.0f;
	Check( !RestartForJoiner( f ), "restart for joiner: a negative time (a clock jump) spawns him, no restart" );
	f.secondsIntoLive = 150.0f; f.live = false;
	Check( !RestartForJoiner( f ), "restart for joiner: not Live (Freeze, Ended, Idle) -> no restart" );
	Check( kVoidRestartDelay == 3.0f && kVoidRestartDelay >= 1.0f && kVoidRestartDelay < kDefaultRestartDelay, "restart for joiner: the void delay is 3 s, shorter than the end-of-round delay" );
}

void TestPickC4Carrier()
{
	Check( PickC4Carrier( 0, 7 ) == -1 && PickC4Carrier( -2, 7 ) == -1, "c4: no Rebel -> nobody carries it" );
	Check( PickC4Carrier( 1, 0 ) == 0 && PickC4Carrier( 1, 12345u ) == 0, "c4: one Rebel carries it" );
	bool inRange = true, hit[5] = {};
	for( unsigned seed = 0; seed < 100; seed++ )
	{
		const int pick = PickC4Carrier( 5, seed * 2654435761u );
		if( pick < 0 || pick >= 5 )
			inRange = false;
		else
			hit[pick] = true;
	}
	Check( inRange, "c4: the carrier index is in range for 100 seeds" );
	Check( hit[0] && hit[1] && hit[2] && hit[3] && hit[4], "c4: every one of 5 Rebels can be drawn" );
}

void TestNotifyPulseTiming()
{
	using namespace tf_bomb_notify;
	Check( !Pulse( 0.0f, 45.0f ).visible && !Pulse( 0.99f, 45.0f ).visible && !Pulse( -3.0f, 45.0f ).visible, "notify: nothing before 1 s after the plant" );
	Look l = Pulse( 1.0f, 45.0f );
	Check( l.visible && Near( l.alpha, 0.0f ), "notify: the first pulse starts at 1.0 s with alpha 0" );
	Check( Near( Pulse( 1.25f, 45.0f ).alpha, 0.5f ) && Near( Pulse( 1.5f, 45.0f ).alpha, 1.0f ) && Near( Pulse( 1.75f, 45.0f ).alpha, 0.5f ), "notify: 1.25 s -> 0.5, 1.5 s -> 1.0, 1.75 s -> 0.5" );
	Check( Near( Pulse( 2.0f, 45.0f ).alpha, 0.0f ) && Near( Pulse( 2.5f, 45.0f ).alpha, 1.0f ), "notify: the next pulse starts at 2.0 s (alpha 0) and peaks at 2.5 s" );
	l = Pulse( 37.3f, 45.0f );
	Check( l.visible && Near( l.alpha, 0.6f, 2e-3f ), "notify: 37.3 s is 0.3 s into pulse 37 (alpha 0.6)" );
	l = Pulse( 37.8f, 45.0f );
	Check( l.visible && Near( l.alpha, 0.4f, 2e-3f ), "notify: 37.8 s is 0.8 s into pulse 37 (alpha 0.4)" );
	Check( !Pulse( nanf( "" ), 45.0f ).visible, "notify: NaN time shows nothing" );
}

void TestNotifyBands()
{
	using namespace tf_bomb_notify;
	unsigned char r = 9, g = 9, b = 9;
	Check( BandColour( 100, r, g, b ) && r == 0 && g == 255 && b == 0, "notify band: 100 is green" );
	Check( BandColour( 81, r, g, b ) && r == 0 && g == 255 && b == 0, "notify band: 81 is green" );
	Check( BandColour( 80, r, g, b ) && r == 144 && g == 248 && b == 8, "notify band: 80 is yellow-green (144, 248, 8)" );
	Check( BandColour( 61, r, g, b ) && r == 144 && g == 248 && b == 8, "notify band: 61 is yellow-green" );
	Check( BandColour( 60, r, g, b ) && r == 255 && g == 255 && b == 0, "notify band: 60 is yellow" );
	Check( BandColour( 41, r, g, b ) && r == 255 && g == 255 && b == 0, "notify band: 41 is yellow" );
	Check( BandColour( 40, r, g, b ) && r == 255 && g == 127 && b == 0, "notify band: 40 is orange (255, 127, 0)" );
	Check( BandColour( 21, r, g, b ) && r == 255 && g == 127 && b == 0, "notify band: 21 is orange" );
	Check( BandColour( 20, r, g, b ) && r == 255 && g == 0 && b == 0, "notify band: 20 is red" );
	Check( BandColour( 0, r, g, b ) && r == 255 && g == 0 && b == 0, "notify band: 0 is red" );
	r = g = b = 9;
	Check( !BandColour( -1, r, g, b ) && r == 9 && g == 9 && b == 9, "notify band: -1 draws nothing (colour untouched)" );

	Check( PercentLeft( 1, 45.0f ) == 98 && PercentLeft( 9, 45.0f ) == 80 && PercentLeft( 45, 45.0f ) == 0 && PercentLeft( 46, 45.0f ) == -2, "notify: percent left at timer 45 (1 -> 98, 9 -> 80 exactly, 45 -> 0, 46 -> -2)" );
	Check( PercentLeft( 1, 8.0f ) == 87 && PercentLeft( 1, 16.0f ) == 94, "notify: .5 rounds away from zero (1/8 = 12.5 -> 13, so 87; 1/16 = 6.25 -> 6, so 94)" );
	Check( PercentLeft( 5, 10.0f ) == 50 && PercentLeft( 9, 90.0f ) == 90 && PercentLeft( 89, 90.0f ) == 1, "notify: percent left at timers 10 and 90" );
	Check( PercentLeft( 1, 0.0f ) < 0 && PercentLeft( 1, -5.0f ) < 0, "notify: timer 0 or negative -> no percent (no division by zero)" );

	Look l = Pulse( 1.5f, 45.0f );
	Check( l.visible && l.r == 0 && l.g == 255 && l.b == 0 && Near( l.alpha, 1.0f ), "notify: pulse 1 at timer 45 (98 %) is green at its peak" );
	l = Pulse( 45.5f, 45.0f );
	Check( l.visible && l.r == 255 && l.g == 0 && l.b == 0, "notify: the pulse at 45 s (0 %) is red" );
	Check( !Pulse( 46.5f, 45.0f ).visible && !Pulse( 100.0f, 45.0f ).visible, "notify: the pulse at 46 s (-2 %) draws nothing" );
	Check( Pulse( 9.5f, 45.0f ).g == 248 && Pulse( 10.5f, 45.0f ).g == 248, "notify: pulses 9 (80 %) and 10 (78 %) are yellow-green" );
	Check( !Pulse( 5.5f, 0.0f ).visible && !Pulse( 5.5f, -3.0f ).visible, "notify: timer 0 or negative shows nothing" );
	Check( Pulse( 6.5f, 10.0f ).g == 127 && Pulse( 8.5f, 10.0f ).g == 0 && Pulse( 8.5f, 10.0f ).r == 255, "notify: timer 10: pulse 6 (40 %) orange, pulse 8 (20 %) red" );
	Check( Pulse( 17.5f, 90.0f ).r == 0 && Pulse( 17.5f, 90.0f ).g == 255 && Pulse( 18.5f, 90.0f ).r == 144, "notify: timer 90: pulse 17 (81 %) green, pulse 18 (80 %) yellow-green" );
}

void TestNotifyHide()
{
	using namespace tf_bomb_notify;
	// planted, defused at 10.3 s: the pulse started at 10 finishes, nothing at 11.0
	Look l = PulseAfterHide( 10.75f, 10.3f, 45.0f );
	Check( l.visible && Near( l.alpha, 0.5f ), "notify hide: the pulse running at 10.3 s fades out (alpha 0.5 at 10.75 s)" );
	Check( !PulseAfterHide( 11.0f, 10.3f, 45.0f ).visible && !PulseAfterHide( 11.5f, 10.3f, 45.0f ).visible, "notify hide: nothing at 11.0 s" );
	Check( PulseAfterHide( 10.3f, 10.3f, 45.0f ).visible, "notify hide: the pulse is still shown at the hide instant" );
	Check( !PulseAfterHide( 0.5f, 0.5f, 45.0f ).visible && !PulseAfterHide( 1.2f, 0.5f, 45.0f ).visible, "notify hide: hidden before the first pulse -> no pulse ever" );
	Check( PulseAfterHide( 45.2f, 45.0f, 45.0f ).visible && !PulseAfterHide( 46.2f, 45.0f, 45.0f ).visible, "notify hide: explosion at 45.0 s: the red pulse at 45 finishes, none after" );
	Check( !PulseAfterHide( 10.5f, 9.0f, 45.0f ).visible, "notify hide: a pulse that began after the hide (hide 9.0 s, time 10.5 s) is not shown" );
	Check( !PulseAfterHide( nanf( "" ), 3.0f, 45.0f ).visible, "notify hide: NaN shows nothing" );
}

void TestNotifyPlacement()
{
	using namespace tf_bomb_notify;
	Rect r = Place( 1600, 900 );
	Check( r.w == 320 && r.h == 160 && r.x == 640 && r.y == kTopY, "notify place: 1600 x 900 is 320 x 160, centred, top at the constant" );
	r = Place( 1920, 1080 );
	Check( r.w == 384 && r.h == 192 && r.x == 768 && r.y == kTopY, "notify place: 1920 x 1080 is 384 x 192, left 768" );
	r = Place( 1024, 768 );
	Check( r.w == 273 && r.h == 137 && r.x == ( 1024 - 273 ) / 2, "notify place: 1024 x 768 is 273 x 137, centred" );
	r = Place( 1600, 900, 2.0f, 5 );
	Check( r.w == 640 && r.x == 480 && r.y == kTopY + 5, "notify place: the tuning multiplier and y offset (test cvars)" );
	r = Place( 1, 1 );
	Check( r.w >= 1 && r.h >= 1, "notify place: a tiny screen keeps a non-empty rectangle" );
}

void TestNotifyTga()
{
	using namespace tf_bomb_notify;
	// 2 x 2, 32-bit, bottom-left origin: rows are stored bottom first; pixels are BGRA
	unsigned char bl[18 + 16] = { 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 2, 0, 32, 8 };
	const unsigned char px[16] = { 1, 2, 3, 4,  5, 6, 7, 8,  9, 10, 11, 12,  13, 14, 15, 16 };
	memcpy( bl + 18, px, 16 );
	unsigned char out[16];
	int w = 0, h = 0;
	Check( TgaToRgba( bl, sizeof( bl ), w, h, out, sizeof( out )) && w == 2 && h == 2, "notify tga: a 2 x 2 32-bit file decodes" );
	Check( out[0] == 11 && out[1] == 10 && out[2] == 9 && out[3] == 12 && out[8] == 3 && out[9] == 2 && out[10] == 1 && out[11] == 4, "notify tga: bottom-left origin is flipped to top-down, BGRA -> RGBA" );
	unsigned char td[sizeof( bl )];
	memcpy( td, bl, sizeof( bl ));
	td[17] = 0x28;
	Check( TgaToRgba( td, sizeof( td ), w, h, out, sizeof( out )) && out[0] == 3 && out[2] == 1 && out[8] == 11, "notify tga: top-left origin keeps the row order" );
	unsigned char rgb[18 + 12] = { 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 2, 0, 24, 0x20 };
	for( int i = 0; i < 12; i++ ) rgb[18 + i] = (unsigned char)( 20 + i );
	Check( TgaToRgba( rgb, sizeof( rgb ), w, h, out, sizeof( out )) && out[0] == 22 && out[3] == 255 && out[4] == 25, "notify tga: 24-bit gets alpha 255" );
	unsigned char bad[sizeof( bl )];
	memcpy( bad, bl, sizeof( bl )); bad[2] = 10;
	Check( !TgaToRgba( bad, sizeof( bad ), w, h, out, sizeof( out )), "notify tga: a compressed type is refused" );
	memcpy( bad, bl, sizeof( bl )); bad[16] = 16;
	Check( !TgaToRgba( bad, sizeof( bad ), w, h, out, sizeof( out )), "notify tga: 16 bits per pixel is refused" );
	memcpy( bad, bl, sizeof( bl )); bad[1] = 1;
	Check( !TgaToRgba( bad, sizeof( bad ), w, h, out, sizeof( out )), "notify tga: a colour map is refused" );
	Check( !TgaToRgba( bl, sizeof( bl ) - 1, w, h, out, sizeof( out )) && !TgaToRgba( bl, 10, w, h, out, sizeof( out )), "notify tga: a truncated file is refused" );
	Check( !TgaToRgba( bl, sizeof( bl ), w, h, out, 15 ) && !TgaToRgba( nullptr, 40, w, h, out, sizeof( out )) && !TgaToRgba( bl, sizeof( bl ), w, h, nullptr, 16 ), "notify tga: a small or missing buffer is refused" );
	memcpy( bad, bl, sizeof( bl )); bad[12] = 0;
	Check( !TgaToRgba( bad, sizeof( bad ), w, h, out, sizeof( out )), "notify tga: a zero width is refused" );
}

// P15h: who sees which image (design M5): winners success, losers failed, nobody on a draw / no decision / no team
void TestMissionResultFor()
{
	using namespace tf_mission_result;
	Check( ResultFor( 1, 1 ) == Result::Success, "mission: Rebel, Rebel wins -> success" );
	Check( ResultFor( 1, 2 ) == Result::Failed, "mission: Rebel, Special Force wins -> failed" );
	Check( ResultFor( 2, 2 ) == Result::Success, "mission: Special Force, Special Force wins -> success" );
	Check( ResultFor( 2, 1 ) == Result::Failed, "mission: Special Force, Rebel wins -> failed" );
	Check( ResultFor( 0, 1 ) == Result::None && ResultFor( 0, 2 ) == Result::None, "mission: unassigned -> none" );
	Check( ResultFor( 1, 3 ) == Result::None && ResultFor( 2, 3 ) == Result::None, "mission: a draw -> none" );
	Check( ResultFor( 1, 0 ) == Result::None && ResultFor( 2, 0 ) == Result::None, "mission: no winner -> none" );
	Check( ResultFor( 3, 1 ) == Result::None && ResultFor( -1, 2 ) == Result::None && ResultFor( 1, 200 ) == Result::None, "mission: out of range -> none" );
	Check(( (int)Result::Success ) == 1 && ( (int)Result::Failed ) == 2 && ( (int)Result::None ) == 0, "mission: wire values 0 / 1 / 2" );
}

void TestMissionVisible()
{
	using namespace tf_mission_result;
	Check( kHoldSeconds == 5.0f, "mission: hold 5 s (the plugin's MMCL_DrawTGA hold)" );
	Check( Visible( 0.0f ) && Visible( 4.99f ), "mission: visible at 0 and 4.99 s" );
	Check( !Visible( 5.0f ) && !Visible( 6.0f ) && !Visible( 1000.0f ), "mission: hidden at 5.0 s and later" );
	Check( !Visible( -0.01f ) && !Visible( -100.0f ), "mission: hidden for a negative time (a clock jump)" );
	const float nan = std::numeric_limits<float>::quiet_NaN();
	Check( !Visible( nan ), "mission: hidden for NaN" );
}

void TestMissionPlacement()
{
	using namespace tf_mission_result;
	const int sizes[][2] = { { 1600, 900 }, { 1920, 1080 }, { 1024, 768 }, { 640, 480 }, { 2560, 1440 } };
	bool centred = true, inside = true, ratio = true, clear = true;
	for( const auto &s : sizes )
	{
		const Rect r = Place( s[0], s[1] );
		centred = centred && r.x * 2 + r.w == s[0];
		inside = inside && r.x >= 0 && r.y >= 0 && r.x + r.w <= s[0] && r.y + r.h <= s[1];
		ratio = ratio && r.w == r.h * 2;
		// the notification of P15g sits in the top band, the round clock in the bottom band
		clear = clear && r.y >= s[1] / 10 && r.y + r.h <= s[1] - s[1] / 5;
		gEngfuncs.Con_Printf( "  %dx%d -> x=%d y=%d w=%d h=%d\n", s[0], s[1], r.x, r.y, r.w, r.h );
	}
	Check( centred, "mission: centred horizontally to the pixel at 5 sizes" );
	Check( inside, "mission: inside the screen at 5 sizes" );
	Check( ratio, "mission: 2:1 integer size at 5 sizes" );
	Check( clear, "mission: clear of the top (notification) and bottom (clock) bands at 5 sizes" );
	const Rect a = Place( 1920, 1080 );
	Check( a.w == kCanvasW && a.h == kCanvasH, "mission: 1080 high is the 512 x 256 canvas 1:1" );
	const Rect z = Place( 0, 0 );
	Check( z.w >= 2 && z.h >= 1, "mission: a zero screen does not divide or go negative" );
}

// P15h: the scoreboard rows (CHudScoreboard::Draw): bomb defuse always shows both teams, classic only a team with a player
void TestScoreboardTeamRows()
{
	using tf_teams::ShowTeamRow;
	Check( ShowTeamRow( true, "Rebel", 0 ) && ShowTeamRow( true, "Special Force", 0 ), "scoreboard: bomb defuse shows an empty Rebel and an empty Special Force row" );
	Check( ShowTeamRow( true, "rebel", 0 ) && ShowTeamRow( true, "SPECIAL FORCE", 0 ), "scoreboard: the team name match ignores the case" );
	Check( ShowTeamRow( true, "Rebel", 3 ) && ShowTeamRow( true, "Special Force", 1 ), "scoreboard: bomb defuse shows a populated row" );
	Check( !ShowTeamRow( true, "Spectators", 0 ) && !ShowTeamRow( true, "", 0 ) && !ShowTeamRow( true, nullptr, 0 ), "scoreboard: bomb defuse hides an unknown empty team" );
	Check( ShowTeamRow( true, "Blue", 2 ), "scoreboard: bomb defuse shows an unknown team that has a player" );
	Check( !ShowTeamRow( false, "Rebel", 0 ) && !ShowTeamRow( false, "Special Force", 0 ), "scoreboard: classic hides an empty row (unchanged)" );
	Check( ShowTeamRow( false, "Rebel", 1 ) && ShowTeamRow( false, "red", 4 ), "scoreboard: classic shows a row with a player" );
	Check( !ShowTeamRow( false, "red", -1 ) && !ShowTeamRow( true, "red", -1 ), "scoreboard: a negative player count shows nothing" );
}


// ---- P15j ----
void TestClockPadded()
{
	using namespace tf_round_rules;
	char buf[16];
	Check( FormatClockPadded( 5.0f, buf, sizeof( buf )) == 5 && !strcmp( buf, "00:05" ), "clock frame: 0:05 shows 00:05" );
	Check( FormatClockPadded( 150.0f, buf, sizeof( buf )) == 5 && !strcmp( buf, "02:30" ), "clock frame: 2:30 shows 02:30" );
	Check( FormatClockPadded( 600.0f, buf, sizeof( buf )) == 5 && !strcmp( buf, "10:00" ), "clock frame: 10:00 shows 10:00" );
	Check( FormatClockPadded( 149.2f, buf, sizeof( buf )) == 5 && !strcmp( buf, "02:30" ), "clock frame: the seconds round up (149.2 -> 02:30)" );
	Check( FormatClockPadded( 0.0f, buf, sizeof( buf )) == 5 && !strcmp( buf, "00:00" ) && FormatClockPadded( -4.0f, buf, sizeof( buf )) == 5 && !strcmp( buf, "00:00" )
		&& FormatClockPadded( nanf( "" ), buf, sizeof( buf )) == 5 && !strcmp( buf, "00:00" ), "clock frame: zero, negative and NaN show 00:00" );
	Check( FormatClockPadded( 1e9f, buf, sizeof( buf )) == 5 && !strcmp( buf, "99:59" ), "clock frame: capped at 99:59" );
	Check( FormatClockPadded( 5.0f, buf, 5 ) == 0 && FormatClockPadded( 5.0f, nullptr, 16 ) == 0, "clock frame: a buffer that is too small or missing gives 0" );
}

void TestClockBombTime()
{
	using namespace tf_round_rules;
	const int P = (int)Phase::Live;
	Check( ClockFor( P, 0 ) == ClockKind::Round && ClockFor( (int)Phase::Freeze, 0 ) == ClockKind::Freeze, "clock kind: no bomb shows the round time (live) / freeze time" );
	Check( ClockFor( P, 1 ) == ClockKind::Bomb && ClockFor( (int)Phase::Freeze, 1 ) == ClockKind::Bomb, "clock kind: a planted bomb switches the frame to the bomb time" );
	Check( ClockFor( P, 2 ) == ClockKind::Round && ClockFor( P, 3 ) == ClockKind::Round, "clock kind: defused / exploded in a live phase falls back to the round rules (the server ends the round)" );
	Check( ClockFor( (int)Phase::Ended, 2 ) == ClockKind::Hidden && ClockFor( (int)Phase::Ended, 3 ) == ClockKind::Hidden && ClockFor( (int)Phase::Ended, 0 ) == ClockKind::Hidden, "clock kind: defuse, explosion and round end hide the frame (Ended)" );
	Check( ClockFor( (int)Phase::Idle, 0 ) == ClockKind::Hidden, "clock kind: idle hides the frame" );
	Check( Near( ClockSeconds( 100.0f, false, 40.0f ), 100.0f ) && Near( ClockSeconds( 100.0f, true, 40.0f ), 40.0f ), "clock seconds: the bomb time replaces the round time at the plant" );
	Check( Near( BombRemaining( 45.0f, 0.0f ), 45.0f ) && Near( BombRemaining( 45.0f, 12.5f ), 32.5f ) && Near( BombRemaining( 45.0f, 45.0f ), 0.0f ), "bomb remaining: timer minus elapsed" );
	Check( Near( BombRemaining( 45.0f, 60.0f ), 0.0f ) && Near( BombRemaining( 45.0f, -3.0f ), 45.0f ), "bomb remaining: clamped to 0..timer" );
	Check( Near( BombRemaining( 0.0f, 3.0f ), 0.0f ) && Near( BombRemaining( -5.0f, 0.0f ), 0.0f ) && Near( BombRemaining( 45.0f, nanf( "" )), 0.0f ), "bomb remaining: timer 0 / negative / NaN elapsed -> 0" );
	char buf[16];
	FormatClockPadded( BombRemaining( 45.0f, 3.4f ), buf, sizeof( buf ));
	Check( !strcmp( buf, "00:42" ), "bomb frame: 3.4 s after a 45 s plant shows 00:42" );
}

void TestClockLayoutAndIcon()
{
	using namespace hud_panels;
	using namespace tf_bomb_notify;
	const int sizes[3][2] = { { 1600, 900 }, { 1920, 1080 }, { 1024, 768 } };
	for( int i = 0; i < 3; i++ )
	{
		Metrics m; memset( &m, 0, sizeof( m )); m.screenW = sizes[i][0]; m.screenH = sizes[i][1]; m.hudScale = 1.0f;
		const ClockLayout c = LayoutClock( m );
		AmmoInput in; memset( &in, 0, sizeof( in )); in.hasClip = true;
		const AmmoLayout a = LayoutAmmo( m, in );
		const HealthLayout h = LayoutHealth( m );
		const int H = c.box.h;
		char name[200];
		snprintf( name, sizeof( name ), "clock layout %dx%d: same height, bottom edge and corner radius as the ammo box", sizes[i][0], sizes[i][1] );
		Check( c.box.h == a.box.h && c.box.y == a.box.y && c.box.y + c.box.h == h.box.y + h.box.h && c.radius == a.radius, name );
		snprintf( name, sizeof( name ), "clock layout %dx%d: centred at the bottom, between the HP box and the AMMO box (the circle too)", sizes[i][0], sizes[i][1] );
		Check( abs( ( c.box.x * 2 + c.box.w ) - m.screenW ) <= 1 && c.circle.x > h.box.x + h.box.w && c.box.x + c.box.w < a.box.x, name );
		snprintf( name, sizeof( name ), "clock layout %dx%d: five cells inside the frame, digits as the ammo digits", sizes[i][0], sizes[i][1] );
		bool inside = c.digitH == a.digitH && c.digitW == a.digitW;
		for( int k = 0; k < kClockChars; k++ )
			inside = inside && c.cell[k].x >= c.box.x && c.cell[k].x + c.cell[k].w <= c.box.x + c.box.w && c.cell[k].y >= c.box.y && c.cell[k].y + c.cell[k].h <= c.box.y + c.box.h;
		for( int k = 1; k < kClockChars; k++ )
			inside = inside && c.cell[k].x == c.cell[k - 1].x + c.cell[k - 1].w;
		Check( inside, name );

		// the clock icon: 50 % of H, vertically centred, 10 px from the left edge, 7 px before the digits (at H = 46, scaled), the frame fits it
		const int pad = (int)floorf( kClockPadAtRef * H / kClockRefH + 0.5f ), gap = (int)floorf( kClockIconGapAtRef * H / kClockRefH + 0.5f );
		snprintf( name, sizeof( name ), "clock icon %dx%d: %.0f%% of the frame height, vertically centred on the frame", sizes[i][0], sizes[i][1], kClockIconOfH * 100.0f );
		Check( c.icon.w == c.icon.h && c.icon.w == (int)floorf( kClockIconOfH * H + 0.5f ) && abs( ( c.icon.y * 2 + c.icon.h ) - ( c.box.y * 2 + H )) <= 1, name );
		snprintf( name, sizeof( name ), "clock icon %dx%d: %d px from the frame's left edge, %d px before the digits", sizes[i][0], sizes[i][1], pad, gap );
		Check( c.icon.x - c.box.x == pad && c.pad == pad && c.cell[0].x - ( c.icon.x + c.icon.w ) == c.iconGap && c.iconGap == gap, name );
		snprintf( name, sizeof( name ), "clock frame %dx%d: width = pad + icon + gap + digits + pad (widened for the icon)", sizes[i][0], sizes[i][1] );
		Check( c.box.w == pad + c.icon.w + gap + ( 4 * c.digitW + c.colonW ) + pad && c.box.x + c.box.w - ( c.cell[4].x + c.cell[4].w ) == pad, name );

		// the bomb circle: diameter H, vertically centred, left of the frame with a gap of 0.12 H
		snprintf( name, sizeof( name ), "bomb circle %dx%d: diameter = frame height, vertically centred, gap 0.12 H left of the frame", sizes[i][0], sizes[i][1] );
		Check( c.circle.w == H && c.circle.h == H && c.circle.y == c.box.y && c.box.x - ( c.circle.x + c.circle.w ) == (int)floorf( kCircleGapOfH * H + 0.5f ), name );
		bool rows = true;	// the circle is drawn by the box code with radius D / 2: symmetric rows, full width in the middle, narrower at the ends
		const int rad = c.circle.w / 2;
		for( int r = 0; r < H / 2; r++ )
			rows = rows && hud_style::Row( r, H, rad, hud_style::kBoxAlpha ).inset == hud_style::Row( H - 1 - r, H, rad, hud_style::kBoxAlpha ).inset;
		rows = rows && hud_style::Row( H / 2, H, rad, hud_style::kBoxAlpha ).inset <= 1 && hud_style::Row( 0, H, rad, hud_style::kBoxAlpha ).inset > H / 4;
		snprintf( name, sizeof( name ), "bomb circle %dx%d: round (symmetric rows, widest in the middle)", sizes[i][0], sizes[i][1] );
		Check( rows, name );

		// the bomb glyph: its ink box is centred on the circle centre, 60 % of H high
		const tf_bomb_notify::Rect r = PlaceInCircle( c.circle.x, c.circle.y, c.circle.w );
		const float sx = (float)r.w / (float)kCanvasW, sy = (float)r.h / (float)kCanvasH;
		const float inkCX = r.x + kInkCX * sx, inkCY = r.y + kInkCY * sy;
		const float circleCX = c.circle.x + c.circle.w * 0.5f, circleCY = c.circle.y + c.circle.h * 0.5f;
		snprintf( name, sizeof( name ), "bomb icon %dx%d: ink centre = circle centre (x and y), ink height %.0f%% of the frame height", sizes[i][0], sizes[i][1], kIconInkOfFrame * 100.0f );
		Check( fabsf( inkCX - circleCX ) <= 0.5f && fabsf( inkCY - circleCY ) <= 0.5f && fabsf( kInkH * sy - H * kIconInkOfFrame ) <= 1.0f && fabsf( kInkW * sx - kInkW * sy ) <= 1.0f, name );
	}
	Check( kIconInkOfFrame == 0.60f && kClockIconOfH == 0.50f && kCircleOfH == 1.0f && kCircleGapOfH == 0.12f, "P15k constants: glyph 60 %, clock icon 50 %, circle = H, gap 0.12 H" );
	{
		Metrics m; memset( &m, 0, sizeof( m )); m.screenW = 1600; m.screenH = 900; m.hudScale = 1.0f;
		const ClockLayout c = LayoutClock( m );
		Check( c.pad == 10 && c.iconGap == 7, "clock icon 1600x900: 10 px from the left edge, 7 px before the digits (the proposal's values)" );
	}
	const tf_bomb_notify::Rect tiny = PlaceInCircle( 10, 10, 0 );
	Check( tiny.w >= 1 && tiny.h >= 1, "bomb icon: a zero-size circle keeps a non-empty rectangle" );

	// the baked clock icon: a ring, a minute hand up, an hour hand right, a centre dot
	{
		const int S = 23;
		std::vector<unsigned char> px( S * S * 4 );
		hud_bake::BakeClockIcon( px.data(), S );
		const int cc = S / 2;
		Check( hud_bake::ClockIconCoverage( cc, cc, S ) == 255 && hud_bake::ClockIconCoverage( 0, 0, S ) == 0 && hud_bake::ClockIconCoverage( S - 1, S - 1, S ) == 0, "clock icon glyph: centre dot covered, corners empty" );
		Check( hud_bake::ClockIconCoverage( cc, 3, S ) > 0 && hud_bake::ClockIconCoverage( cc + 4, cc, S ) > 0 && hud_bake::ClockIconCoverage( cc, cc + 5, S ) == 0 && hud_bake::ClockIconCoverage( cc - 5, cc, S ) == 0,
			"clock icon glyph: minute hand up, hour hand right, nothing down or left" );
		Check( hud_bake::ClockIconCoverage( cc, 1, S ) > 0 || hud_bake::ClockIconCoverage( cc, 2, S ) > 0, "clock icon glyph: the ring reaches the top" );
		Check( hud_bake::ClockIconCoverage( -1, 0, S ) == 0 && hud_bake::ClockIconCoverage( 0, S, S ) == 0 && hud_bake::ClockIconCoverage( 0, 0, 0 ) == 0, "clock icon glyph: outside the cell and a zero size give 0" );
		const float iy = hud_bake::InkCentreY( px.data(), S, S, 40 ), ix = hud_bake::InkCentreX( px.data(), S, S, 40 );
		Check( px[3] == 255 && px[( S * S - 1 ) * 4 + 3] == 255 && fabsf( iy - S * 0.5f ) <= 1.0f && fabsf( ix - S * 0.5f ) <= 1.0f, "clock icon glyph: alpha 255 and the ink centred in the cell (the icon is centred on the frame)" );
	}

	// the TGA's ink bounding box (alpha > 0) matches the constants the placement uses; the asset is never committed, so a missing file is skipped
	{
		int len = 0;
		byte *file = LOAD_FILE( "gfx/icons/bomb_notification.tga", &len );
		if( !file )
			gEngfuncs.Con_Printf( "SKIP bomb icon: gfx/icons/bomb_notification.tga is not installed (ink box not checked)\n" );
		else
		{
			std::vector<unsigned char> px( (size_t)kCanvasW * kCanvasH * 4 * 4 );
			int w = 0, hh = 0;
			const bool ok = TgaToRgba( file, (size_t)len, w, hh, px.data(), px.size());
			FREE_FILE( file );
			int x0 = w, y0 = hh, x1 = -1, y1 = -1;
			for( int y = 0; ok && y < hh; y++ )
				for( int x = 0; x < w; x++ )
					if( px[( (size_t)y * w + x ) * 4 + 3] > 0 )
					{
						if( x < x0 ) x0 = x;
						if( x > x1 ) x1 = x;
						if( y < y0 ) y0 = y;
						if( y > y1 ) y1 = y;
					}
			Check( ok && w == kCanvasW && hh == kCanvasH && x0 == kInkX0 && y0 == kInkY0 && x1 + 1 - x0 == (int)kInkW && y1 + 1 - y0 == (int)kInkH
				&& kInkCX == x0 + kInkW * 0.5f && kInkCY == y0 + kInkH * 0.5f, "bomb icon: the constants are the TGA's ink bounding box (alpha > 0), not the canvas" );
		}
	}
}

void TestMapResetRules()
{
	using namespace tf_map_reset;
	const char *yes[] = { "func_breakable", "func_pushable", "func_door", "func_door_rotating", "func_plat", "func_platrot", "func_train", "func_tracktrain", "func_button", "func_rot_button", "func_wall_toggle", "func_water" };
	bool all = true;
	for( const char *c : yes ) all = all && IsRestorable( c );
	Check( all, "map reset: every listed class is restored" );
	int n = 0; RestoredClasses( n );
	Check( n == 12, "map reset: 12 restored classes" );
	Check( !IsRestorable( "func_wall" ) && !IsRestorable( "trigger_multiple" ) && !IsRestorable( "trigger_once" ) && !IsRestorable( "multi_manager" ) && !IsRestorable( "func_bomb_target" ) && !IsRestorable( "" ) && !IsRestorable( nullptr ),
		"map reset: triggers, logic, statics, bomb sites, empty and null are not restored" );
	Check( IsDebrisClass( "gib" ) && IsDebrisClass( "grenade" ) && !IsDebrisClass( "weaponbox" ) && !IsDebrisClass( nullptr ), "map reset: gibs and grenades are debris" );
	Check( !ShouldSkip( false, false ) && ShouldSkip( true, false ) && ShouldSkip( false, true ) && ShouldSkip( true, true ), "map reset: a parent or a child is skipped" );
}

void TestBombSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestPlantDecide();
	TestTimerClamp();
	TestBeepWaves();
	TestDefuseTime();
	TestBlastDamage();
	TestKnowsBomb();
	TestInfoTargetZone();
	TestExplodeVsDefuse();
	TestFrozenSpeed();
	TestRoundDecide();
	TestRoundDecideElimination();	// P15az.7
	TestPlantedGhostsDead();	// P15cl.1
	TestRoundSettings();
	TestLateJoin();
	TestMaySpawnLate();	// P15cv.4
	TestRestartForJoiner();
	TestPickC4Carrier();
	TestMissionResultFor();
	TestMissionVisible();
	TestMissionPlacement();
	TestScoreboardTeamRows();
	TestRadarBombFlagsRebel();
	TestRadarBombFlagsSpecialForce();
	TestRadarOrder();
	TestNotifyPulseTiming();
	TestNotifyBands();
	TestNotifyHide();
	TestNotifyPlacement();
	TestNotifyTga();
	TestClockPadded();
	TestClockBombTime();
	TestClockLayoutAndIcon();
	TestMapResetRules();
	gEngfuncs.Con_Printf( "tf_bomb_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Bomb_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_bomb_selftest", TestBombSelfTest_f );
}

#endif // TF_DEV_TESTS
