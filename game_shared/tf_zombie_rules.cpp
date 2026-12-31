/*
tf_zombie_rules.cpp - Tactical Force P15ci.1: the pure rules of the Zombie game play (see tf_zombie_rules.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_zombie_rules.h"
#include <math.h>
#include "tf_game_mode.h"
#include "tf_ghost_rules.h"
#include "weapons/tf_weapon_registry.h"
#include "tf_loadout_choice.h"
#include <stdio.h>
#include <string.h>

namespace tf_zombie_rules
{
bool MapAllowsZombie( const char *map )
{
	return tf_game_mode::MapAllowsZombie( map );
}

bool DropsWeaponsOnZombify( tf_zombie_type::RoundKind kind, ZombifyCause cause )
{
	return kind == tf_zombie_type::RoundKind::Classic && ( cause == ZombifyCause::First || cause == ZombifyCause::Infect );
}

ZombifyCause CauseFromWhy( const char *why )
{
	if( !why )
		return ZombifyCause::Test;
	if( !strcmp( why, "first" ))
		return ZombifyCause::First;
	if( !strcmp( why, "infect" ))
		return ZombifyCause::Infect;
	if( !strcmp( why, "survivor-round" ))
		return ZombifyCause::SurvivorRound;
	if( !strcmp( why, "nemesis" ))
		return ZombifyCause::Nemesis;
	return ZombifyCause::Test;
}

const char *SideName( int team )
{
	if( team == kZombieTeam )
		return "Zombie";
	if( team == kHumanTeam )
		return "Human";
	return "";
}

tf_round_rules::Decision DecideZombie( const ZombieCounts &c, bool clockExpired )
{
	using tf_round_rules::Decision;
	using tf_round_rules::Winner;
	using tf_round_rules::Why;
	if( c.humans <= 0 && !c.selected )
		return Decision{ Winner::None, Why::None };	// nobody on the Human side and nobody picked: no round to decide
	if( c.selected && c.humansAlive <= 0 )
		return Decision{ Winner::Rebel, Why::HumansInfected };	// the Zombie side
	if( c.selected && c.zombiesAlive <= 0 )
		return Decision{ Winner::SpecialForce, Why::ZombiesEliminated };	// the Human side
	if( clockExpired && c.humansAlive > 0 )
		return Decision{ Winner::SpecialForce, Why::TimeUp };
	if( clockExpired )
		return Decision{ Winner::Draw, Why::TimeUp };	// nobody was picked and no human is left alive (a fall, the world): the clock still ends the round, as a draw, so it never hangs
	return Decision{ Winner::None, Why::None };
}

int FilterHumanLoadout( tf_loadout_choice::Loadout &l )
{
	// a shield Primary goes, every other slot stays (P15cg.4); its own body since P15cu.4, when the Ghost rule stopped banning the shield
	const int p = (int)tf_loadout_choice::Slot::Primary;
	const tf_loadout_choice::Choice *c = l.slot[p];
	const tf_weapon_registry::WeaponEntry *we = c ? tf_weapon_registry::FindByClassname( c->classname ) : nullptr;
	if( !we || we->weaponClass != tf_weapon_registry::WeaponClass::Shield )
		return 0;
	l.slot[p] = nullptr;
	l.count[p] = 0;
	return 1;
}

int ClampHealth( int h )
{
	return h < 1 ? 1 : ( h > kMaxWireHealth ? kMaxWireHealth : h );
}

int StockHealthByte( int h )
{
	return h < 0 ? 0 : ( h > 255 ? 255 : h );
}

int HealCap( int startHealth )
{
	return HealCap( startHealth, kHealCapPercent );
}

int HealCap( int startHealth, int percent )
{
	if( percent > 100 )
		percent = 100;
	return ( startHealth > 0 && percent > 0 ) ? (int)( (long long)startHealth * percent / 100 ) : 0;
}

int HealStep( HealClock &c, float now, float lastHurt, bool still, int health, int maxHealth, const tf_zombie_class::HealRow &row )
{
	if( !( now == now ))	// NaN
		return 0;
	if( !still || health < 1 )
	{
		c.quietSince = -1.0f;
		c.lastTick = -1.0f;
		return 0;
	}
	if( c.quietSince < 0.0f )
		c.quietSince = now;
	if( lastHurt >= 0.0f && lastHurt > c.quietSince )	// hurt while still: the stretch starts again
	{
		c.quietSince = lastHurt;
		c.lastTick = -1.0f;
	}
	if( now - c.quietSince < row.delay )
		return 0;
	const int cap = HealCap( maxHealth, row.capPercent > 0 ? row.capPercent : kHealCapPercent );	// P15cr.1: up to half of the start health; P15cs.1: the class's share (Nemesis 75 %)
	if( health >= cap )
		return 0;
	if( c.lastTick >= 0.0f && now - c.lastTick < row.period )
		return 0;
	c.lastTick = now;
	const int room = cap - health;
	return row.amount < room ? row.amount : room;
}

int HealStep( HealClock &c, float now, const HealInputs &in, int health, int maxHealth, const tf_zombie_class::HealRow &row )
{
	const float latest = in.lastAttack > in.lastHurt ? in.lastAttack : in.lastHurt;	// -1 never; NaN compares false
	return HealStep( c, now, latest, in.still, health, maxHealth, row );
}

bool IsLowHealth( int health, int maxHealth )
{
	return health >= 1 && maxHealth > 0 && (long long)health * 100 < (long long)maxHealth * kLowHealthPercent;
}

bool LowHealthBlinkShown( bool matchOn, bool targetLivingZombie, int health, int maxHealth, int viewerTeam, bool viewerIsTarget )
{
	return matchOn && targetLivingZombie && !viewerIsTarget && viewerTeam != kZombieTeam && IsLowHealth( health, maxHealth );
}

float BlinkStrength( float t )
{
	if( !( t == t ) || t > 3.0e38f || t < -3.0e38f )
		return 0.0f;
	float p = fmodf( t, kBlinkPeriod );
	if( p < 0.0f )
		p += kBlinkPeriod;
	if( p < kBlinkEdge )
		return p / kBlinkEdge;
	if( p < kBlinkOn - kBlinkEdge )
		return 1.0f;
	if( p < kBlinkOn )
		return ( kBlinkOn - p ) / kBlinkEdge;
	return 0.0f;
}

BodyTint LowHealthTint( void )
{
	return { 1.0f, 0.12f, 0.08f, 1.2f, 0.36f, 0.58f };
}

void ApplyBodyTint( const BodyTint &t, float s, float &r, float &g, float &b )
{
	const float luma = 0.299f * r + 0.587f * g + 0.114f * b;
	const float k = t.floor + luma * t.gain;	// the body keeps its shading on top of the floor
	const float m = t.maxMix * s;
	r = r + ( t.r * k - r ) * m;
	g = g + ( t.g * k - g ) * m;
	b = b + ( t.b * k - b ) * m;
}

float MaxSpeedCvarRaise( bool matchOn, float current )
{
	if( !matchOn )
		return 0.0f;
	int n = 0;
	const tf_zombie_class::Def *t = tf_zombie_class::Table( n );
	float top = 0.0f;
	for( int i = 0; i < n; i++ )
	{
		top = t[i].runSpeed > top ? t[i].runSpeed : top;
		top = t[i].skill.speed > top ? t[i].skill.speed : top;
	}
	return current >= top ? 0.0f : top;	// NaN compares false: too low
}

const char *InfectedSound( int i )
{
	static const char *const kPath[kInfectedSoundCount] = { "zombie/infected_male_1.wav", "zombie/infected_male_2.wav", "zombie/infected_female_1.wav", "zombie/infected_female_2.wav" };
	return ( i >= 0 && i < kInfectedSoundCount ) ? kPath[i] : nullptr;
}

const char *AppearSound( int i )
{
	static const char *const kPath[kAppearSoundCount] = { "zombie/appear_1.wav", "zombie/appear_2.wav", "zombie/appear_3.wav", "zombie/appear_4.wav", "zombie/appear_5.wav" };
	return ( i >= 0 && i < kAppearSoundCount ) ? kPath[i] : nullptr;
}

const char *WinSound( bool zombiesWin )
{
	return zombiesWin ? "zombie/win_zombie.wav" : "zombie/win_human.wav";
}

int WirePhase( bool roundLive, ZPhase p )
{
	if( !roundLive )
		return 0;
	return p == ZPhase::Countdown ? 1 : ( p == ZPhase::Waiting ? 2 : 3 );
}

const char *CountdownSoundFor( int secondsLeft )
{
	static const char *const kPath[kCountdownSoundFrom] = { "zombie/countdown/1.wav", "zombie/countdown/2.wav", "zombie/countdown/3.wav", "zombie/countdown/4.wav", "zombie/countdown/5.wav",
		"zombie/countdown/6.wav", "zombie/countdown/7.wav", "zombie/countdown/8.wav", "zombie/countdown/9.wav", "zombie/countdown/10.wav" };
	return ( secondsLeft >= 1 && secondsLeft <= kCountdownSoundFrom ) ? kPath[secondsLeft - 1] : nullptr;
}

int CentreText( int wirePhase, int left, char *buf, int bufSize )
{
	if( !buf || bufSize < 1 )
		return 0;
	buf[0] = 0;
	if( wirePhase == 1 && left >= 1 )
		snprintf( buf, bufSize, "Zombies appear in %d", left );
	else if( wirePhase == 2 )
		snprintf( buf, bufSize, "Waiting for players" );
	buf[bufSize - 1] = 0;
	int n = 0;
	while( buf[n] )
		n++;
	return n;
}

int FirstZombieCount( int living )
{
	if( living < kMinPlayersToStart )
		return 0;
	if( living <= 8 )
		return 1;
	if( living <= 15 )
		return 2;
	if( living <= 29 )
		return 3;
	return kMaxFirstZombies;
}

int PickFirstZombies( const int *candidates, int n, int count, const int *previous, int nPrevious, const float *rolls, int *out )
{
	if( !candidates || !rolls || !out || n <= 0 || count <= 0 )
		return 0;
	if( count > kMaxFirstZombies )
		count = kMaxFirstZombies;
	if( count > n )
		count = n;
	// two pools: the candidates the last round did not pick, then the ones it did (used only when the first pool runs out)
	int fresh[64], again[64];
	int nFresh = 0, nAgain = 0;
	for( int i = 0; i < n && i < 64; i++ )
	{
		bool was = false;
		for( int k = 0; previous && k < nPrevious; k++ )
			was = was || previous[k] == candidates[i];
		( was ? again[nAgain++] : fresh[nFresh++] ) = candidates[i];
	}
	int picked = 0;
	for( int k = 0; k < count; k++ )
	{
		int *pool = nFresh > 0 ? fresh : again;
		int &size = nFresh > 0 ? nFresh : nAgain;
		if( size <= 0 )
			break;
		float r = rolls[k];
		if( !( r >= 0.0f ))
			r = 0.0f;	// NaN or negative
		int idx = (int)( r * (float)size );
		if( idx >= size )
			idx = size - 1;
		out[picked++] = pool[idx];
		pool[idx] = pool[size - 1];	// no repeat
		size--;
	}
	return picked;
}

int FirstZombieHealth( int classHealth, int bonusPerPlayer, int healthMax, int livingPlayers, int pickedSoFar )
{
	int others = livingPlayers - 1 - pickedSoFar;
	if( others < 0 )
		others = 0;
	long long h = (long long)classHealth + (long long)bonusPerPlayer * others;
	if( h > healthMax )
		h = healthMax;
	if( h < classHealth )
		h = classHealth;
	return (int)h;
}

bool InfectsOnHit( bool phaseLive, bool attackerZombie, bool targetLivingHuman )
{
	return phaseLive && attackerZombie && targetLivingHuman;
}

bool HumanDamageHurtsZombie( tf_damage_kind::Kind k )
{
	// bullet, melee, explosion and concussion hurt (Z17); any other known kind keeps the Half-Life default (damage allowed); a value outside the enum is no damage
	return (unsigned char)k < (unsigned char)tf_damage_kind::Kind::Count;
}

bool SidesMayHurt( int attackerTeam, int victimTeam, bool self )
{
	if( self )
		return true;
	const bool aKnown = attackerTeam == kZombieTeam || attackerTeam == kHumanTeam;
	const bool vKnown = victimTeam == kZombieTeam || victimTeam == kHumanTeam;
	if( !aKnown || !vKnown )
		return true;
	if( attackerTeam == victimTeam )
		return false;
	return attackerTeam == kHumanTeam;	// a human on a zombie: yes; a zombie on a human: only through the infection
}
}
