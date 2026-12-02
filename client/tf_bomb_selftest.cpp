/*
tf_bomb_selftest.cpp - tf_bomb_selftest console command (Tactical Force P15e)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line.
Exercises the pure rules of the bomb (game_shared/tf_bomb_rules.h) and the frozen speed (weapons/tf_speed.h).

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
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <vector>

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
	TestRadarBombFlagsRebel();
	TestRadarBombFlagsSpecialForce();
	TestRadarOrder();
	gEngfuncs.Con_Printf( "tf_bomb_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Bomb_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_bomb_selftest", TestBombSelfTest_f );
}

#endif // TF_DEV_TESTS
