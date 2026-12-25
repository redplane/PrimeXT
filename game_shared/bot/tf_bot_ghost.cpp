/*
tf_bot_ghost.cpp - Tactical Force P15cf.9: Special Force bots hunt ghosts by "shooting to check" (see tf_bot_ghost.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_ghost.h"
#include "tf_bot_aim.h"
#include "npc/tf_npc_aim.h"
#include "weapons/tf_speed.h"
#include "weapons/tf_flashbang.h"
#include <math.h>

namespace tf_bot
{
NoticeWhy NoticesGhost( bool still, float distU, bool sees, float sinceHitByHim )
{
	if( sinceHitByHim >= 0.0f && sinceHitByHim <= kHitNoticeSeconds )
		return NoticeWhy::Hit;
	if( still || !( distU == distU ) || distU < 0.0f )
		return NoticeWhy::None;
	if( distU < kGhostTouchM * kUnitsPerMeter )
		return NoticeWhy::Touch;
	if( sees && distU <= kGhostSightM * kUnitsPerMeter )
		return NoticeWhy::Sight;
	return NoticeWhy::None;
}

bool InSfView( float angleOffAimDeg, bool clearTrace )
{
	return clearTrace && angleOffAimDeg == angleOffAimDeg && angleOffAimDeg <= kSfViewHalfDeg;
}

bool SafeToRun( float nearestKnownSfU, bool inAnyKnownSfView )
{
	if( !( nearestKnownSfU == nearestKnownSfU ))
		return false;
	return nearestKnownSfU >= kSafeRunM * kUnitsPerMeter && !inAnyKnownSfView;
}

bool GhostAttackSafe( const GhostAttackIn &in )
{
	if( !( in.distU == in.distU ) || in.distU > kChargeM * kUnitsPerMeter || in.otherSfSeesMe )
		return false;
	if( !in.inHisView )
		return true;		// from behind or the side
	if( in.reloading || in.plantingOrDefusing || in.blinded )
		return true;		// busy
	return in.firingElsewhere && in.aimOffDeg > kBusyOffDeg;
}

bool ShouldFlee( float health, int sfSeenMe, int sfAware, float sinceLastResume )
{
	if( !( health == health ) || sinceLastResume < kFleeCooldown )
		return false;
	return ( health < kFleeHealth && sfSeenMe >= 1 ) || sfAware >= 2;
}

bool FleeSpotOk( float pathU, bool visibleFromAnyAware )
{
	return pathU > kFleeMinPathM * kUnitsPerMeter && !visibleFromAnyAware;
}

bool ShouldResume( float quietSeconds )
{
	return quietSeconds >= kResumeQuiet;
}

bool CarrierMustRush( float roundLeft, float pathToSiteU )
{
	if( !( roundLeft == roundLeft ) || !( pathToSiteU == pathToSiteU ))
		return false;
	const float need = pathToSiteU / tf_speed::kMinMaxSpeed + kPlantSlack;		// the walk speed (1.75 m/s)
	return roundLeft < ( need > kGhostRushLeft ? need : kGhostRushLeft );
}

const char *NoticeWhyName( NoticeWhy w )
{
	return w == NoticeWhy::Hit ? "hit" : ( w == NoticeWhy::Touch ? "touch" : ( w == NoticeWhy::Sight ? "sight" : "none" ));
}

float GhostAimAccuracy( float accuracyPct )
{
	if( !( accuracyPct == accuracyPct ))
		return 0.0f;
	const float a = accuracyPct * kGhostAimFactor;
	return a < 0.0f ? 0.0f : ( a > 100.0f ? 100.0f : a );
}

float GhostSfAimConeDeg( float accuracyPct, float distU, bool targetCrouched )
{
	const float kPi = 3.14159265358979f;
	const float capDeg = tf_npc_aim::kMaxDeviationDeg;
	if( !( accuracyPct == accuracyPct ) || accuracyPct <= 0.0f )
		return capDeg;
	const float d = ( distU == distU && distU > kGhostSfMinDistU ) ? distU : kGhostSfMinDistU;
	// the body rectangle seen from distance d, projected to the reference plane
	const float scale = kAimRefRange / d;
	const float hw = kBodyHalfWidth * scale, hh = ( targetCrouched ? kBodyHalfHeightCrouched : kBodyHalfHeight ) * scale;
	const float s0 = DiscInRectShare( BotAimRadiusFor( accuracyPct, targetCrouched ), hw, hh );
	const float r1 = BotAimRadius( 100.0f * kGhostSfHitCut * s0, hw, hh );
	const float deg = atanf( r1 / kAimRefRange ) * 180.0f / kPi;
	return deg > capDeg ? capDeg : deg;
}

int CheckShots( WeaponKind k, float roll )
{
	if( k == WeaponKind::Shotgun )
		return 1;
	return roll >= 0.5f ? 3 : 2;
}

CheckMode CheckModeFor( WeaponKind k, bool hasSemi )
{
	return k == WeaponKind::Shotgun ? CheckMode::Shotgun : ( hasSemi ? CheckMode::Semi : CheckMode::Tap );
}

const char *CheckModeName( CheckMode m )
{
	return m == CheckMode::Shotgun ? "shotgun" : ( m == CheckMode::Tap ? "tap" : "semi" );
}

int PickCue( const Cue *c, int n, float now )
{
	int best = -1;
	for( int i = 0; c && i < n; i++ )
	{
		const float age = now - c[i].time;
		if( !( age == age ) || age > kCueMaxAge )
			continue;
		if( best < 0 || c[i].time > c[best].time || ( c[i].time == c[best].time && c[i].dist < c[best].dist ))
			best = i;
	}
	return best;
}

void OnCue( CheckState &s, const Cue &c, int shots, float now, bool fighting, bool blind )
{
	if( s.phase != CheckPhase::Listen || fighting || blind || shots <= 0 || now - s.lastCheckEnd < kCheckRearm )
		return;
	s.phase = CheckPhase::Check;
	s.ghost = c.ghost;
	s.point = c.pos;
	s.shotsLeft = shots;
	s.nextShotAt = now;
}

void OnShotFired( CheckState &s, float now )
{
	if( s.phase != CheckPhase::Check )
		return;
	s.shotsLeft--;
	s.nextShotAt = now + kCheckShotGap;
	if( s.shotsLeft <= 0 )
	{
		s.shotsLeft = 0;
		s.phase = CheckPhase::Listen;
		s.lastCheckEnd = now;
	}
}

void OnHitGhost( CheckState &s, int ghost, const Vec3 &at, float now )
{
	s.phase = CheckPhase::Attack;
	s.ghost = ghost;
	s.point = at;
	s.shotsLeft = 0;
	s.attackUntil = now + kAttackWindow;
}

void Tick( CheckState &s, float now )
{
	if( s.phase == CheckPhase::Attack && now > s.attackUntil )
	{
		s.phase = CheckPhase::Listen;
		s.lastCheckEnd = now;
	}
}

GhostRunWhy GhostStepRuns( const GhostStepIn &in )
{
	if( in.fleeing )
		return GhostRunWhy::Flee;		// D30: the flee overrides "walk unless safe to run"
	if( in.attackRun )
		return GhostRunWhy::Attack;
	if( in.rush )
		return GhostRunWhy::Rush;
	if( in.safeRun && in.runHoldOver )
		return GhostRunWhy::Safe;
	return GhostRunWhy::Walk;
}

const char *GhostRunWhyName( GhostRunWhy w )
{
	switch( w )
	{
	case GhostRunWhy::Safe: return "safe";
	case GhostRunWhy::Rush: return "rush-plant";
	case GhostRunWhy::Attack: return "attack";
	case GhostRunWhy::Flee: return "flee";
	default: return "walk";
	}
}

GhostShieldStyle GhostShieldStyleFor( bool carriesShield, Personality p )
{
	if( !carriesShield )
		return GhostShieldStyle::None;
	return p == Personality::Rusher ? GhostShieldStyle::Back : GhostShieldStyle::Front;
}

const char *GhostShieldStyleName( GhostShieldStyle s )
{
	return s == GhostShieldStyle::Back ? "back" : ( s == GhostShieldStyle::Front ? "front" : "none" );
}

GhostApproachStep NextGhostApproach( const GhostApproachIn &in )
{
	if( !( in.distU == in.distU ))
		return GhostApproachStep::Stalk;
	if( in.flashWaiting )
		return GhostApproachStep::Flash;
	if( in.guessBlind && in.distU <= kFlashChargeM * kUnitsPerMeter )
		return GhostApproachStep::Charge;		// P15cl.4: no shield step, no flash: he is guessed blind
	if( in.distU > kGhostApproachM * kUnitsPerMeter )
		return GhostApproachStep::Stalk;
	if( in.hasFlash && !in.flashDone && in.distU <= kGhostFlashM * kUnitsPerMeter )
		return GhostApproachStep::Flash;
	if( in.attackSafe && ( in.flashDone || !in.hasFlash ))
		return GhostApproachStep::Charge;
	if( in.style == GhostShieldStyle::Front )
		return in.distU > kGhostShieldDropM * kUnitsPerMeter ? GhostApproachStep::ShieldFront : GhostApproachStep::Charge;
	if( in.style == GhostShieldStyle::Back && in.targetAware )
		return GhostApproachStep::ShieldBack;
	return GhostApproachStep::Stalk;
}

const char *GhostApproachStepName( GhostApproachStep s )
{
	switch( s )
	{
	case GhostApproachStep::ShieldFront: return "shield-front";
	case GhostApproachStep::ShieldBack: return "shield-back";
	case GhostApproachStep::Flash: return "flash";
	case GhostApproachStep::Charge: return "charge";
	default: return "stalk";
	}
}

const char *CheckPhaseName( CheckPhase p )
{
	return p == CheckPhase::Check ? "check" : ( p == CheckPhase::Attack ? "attack" : ( p == CheckPhase::Probe ? "probe" : "listen" ));
}

float GuessBlindLeft( const tf_grenade::Def &flash, const GuessBlindIn &in )
{
	if( !( in.distU >= 0.0f ) || !( in.wallU >= 0.0f ) || !( in.sinceBurst >= 0.0f ))
		return 0.0f;		// also false for a NaN
	tf_flashbang::StrengthIn si;
	si.distance = in.distU;
	si.wallU = in.wallU;
	si.eyeBlocked = in.eyeBlocked;
	si.viewForward = { 1.0f, 0.0f, 0.0f };
	si.eyeToBlast = { 1.0f, 0.0f, 0.0f };		// the guess assumes he faced the burst
	const float strength = tf_flashbang::StrengthFor( flash, si ).afterimage;
	if( !( strength >= kGuessBlindMin ))
		return 0.0f;
	const float left = kGuessBlindShare * tf_flashbang::EffectDuration( strength, flash.effectTime ) - in.sinceBurst;
	return left > 0.0f ? left : 0.0f;
}

bool FlashChargeWorth( float pathU, float leftS )
{
	if( !( pathU >= 0.0f ) || !( leftS > 0.0f ) || pathU > kFlashChargeM * kUnitsPerMeter )
		return false;
	return pathU / tf_speed::kGhostRunSpeed + kFlashChargeSlack <= leftS;
}

int GhostGroups( const GhostGroupPos *p, int n, float linkU, float maxDzU, int *group )
{
	if( n <= 0 )
		return 0;
	for( int i = 0; i < n; i++ )
		group[i] = -1;
	int count = 0;
	int stack[64];
	for( int i = 0; i < n; i++ )
	{
		if( group[i] >= 0 )
			continue;
		group[i] = count;
		const bool ok = p[i].x == p[i].x && p[i].y == p[i].y && p[i].z == p[i].z;
		if( ok )
		{
			int sp = 0;
			stack[sp++] = i;
			while( sp > 0 )
			{
				const int a = stack[--sp];
				for( int j = 0; j < n; j++ )
				{
					if( group[j] >= 0 || !( p[j].x == p[j].x && p[j].y == p[j].y && p[j].z == p[j].z ))
						continue;
					const float dx = p[a].x - p[j].x, dy = p[a].y - p[j].y;
					if( dx * dx + dy * dy <= linkU * linkU && fabsf( p[a].z - p[j].z ) <= maxDzU && sp < 64 )
					{
						group[j] = count;
						stack[sp++] = j;
					}
				}
			}
		}
		count++;
	}
	return count;
}

int PickGroupTarget( const float *distU, const int *attackers, const float *leftS, int n )
{
	int best = -1, bestAny = -1;
	for( int i = 0; i < n; i++ )
	{
		if( !( distU[i] >= 0.0f ) || !( leftS[i] > 0.0f ))
			continue;
		if( bestAny < 0 || distU[i] < distU[bestAny] )
			bestAny = i;
		if( attackers[i] < kGroupAttackersPerSf && ( best < 0 || distU[i] < distU[best] ))
			best = i;
	}
	return best >= 0 ? best : bestAny;
}

bool GroupChargeSafe( int groupSize, int watchersNotBlind )
{
	return groupSize >= 2 && watchersNotBlind >= 0 && groupSize > watchersNotBlind;
}

LowHealthChoice ChooseLowHealth( float health, int teammates, int enemiesNear, float sinceLastResume )
{
	if( !( health == health ) || health >= kFleeHealth || enemiesNear <= 0 )
		return LowHealthChoice::None;
	if( teammates < 0 )
		teammates = 0;
	if( teammates >= enemiesNear )
		return LowHealthChoice::Attack;
	return sinceLastResume < kFleeCooldown ? LowHealthChoice::None : LowHealthChoice::Flee;
}

const char *LowHealthChoiceName( LowHealthChoice c )
{
	return c == LowHealthChoice::Attack ? "attack" : ( c == LowHealthChoice::Flee ? "flee" : "none" );
}

bool AwareFleeStays( int teammates, int aware )
{
	return teammates >= aware;
}

int GroupFlashStartAsk( const float *distU, const bool *hasFlash, int n, bool busy )
{
	if( busy )
		return -1;
	int best = -1;
	for( int i = 0; i < n; i++ )
		if( hasFlash[i] && distU[i] >= 0.0f && distU[i] <= kGroupFlashStartM * kUnitsPerMeter && ( best < 0 || distU[i] < distU[best] ))
			best = i;
	return best;
}
}
