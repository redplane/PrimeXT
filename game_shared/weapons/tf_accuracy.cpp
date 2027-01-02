/*
tf_accuracy.cpp - Tactical Force P10a: shared accuracy (bullet spread) model

Sources ("[RGD]" = ReGameDLL_CS commit 1f16a7f25c14225931f8df1abc51f68d18ded839, regamedll/dlls/):
  wpn_shared/wpn_glock18.cpp:120-151 spread by state, :178-186 accuracy update, :18/:75/:280 start 0.9
  wpn_shared/wpn_deagle.cpp:78-90 spread by state, :113-121 accuracy update, :15/:63/:198 start 0.9
  wpn_shared/wpn_mp5navy.cpp:72,76 spread, :88-91 accuracy from shots fired, :13/:61/:176 start 0
  wpn_shared/wpn_m3.cpp:3 M3_CONE_VECTOR 0.0675
  weapons.cpp:1124-1154 shots-fired decay (0.4 s delay then one shot per 0.0225 s, cap 15)
  weapons.h:600 MP5N_ACCURACY_DIVISOR 220.1, :512/:595/:903/:1060 *_MAX_SPEED 250
"[CSC]" = Velaron/cs16-client commit 4120cba6ca205bed0e0b5e02a9ed51e08d73b080 cl_dll/ammo.cpp crosshair factors
(air x2, run x1.5, duck x0.5), used only for states where the CS weapon has no spread term (TF extension).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_accuracy.h"
#include "weapons/hk_usp.h"
#include "weapons/colt_python.h"
#include "weapons/awp.h"
#include "weapons/scout.h"
#include "weapons/m3.h"
#include "weapons/xm1014.h"
#include "weapons/serbu.h"
#include "weapons/glock18.h"
#include "weapons/deagle.h"
#include "weapons/fiveseven.h"
#include "weapons/beretta_m9.h"
#include "weapons/p228.h"
#include "weapons/galil.h"
#include "weapons/ak47.h"
#include "weapons/mac10.h"
#include "weapons/sg552.h"
#include "weapons/m4a1.h"
#include "weapons/famas_g2.h"
#include "weapons/aug_a3.h"
#include "weapons/ar10.h"
#include "weapons/mp7.h"
#include "weapons/mp5.h"
#include "weapons/tmp.h"
#include "weapons/ump45.h"
#include "weapons/p90.h"
#include "weapons/dragunov.h"
#include <math.h>

namespace tf_accuracy
{

namespace
{
// HK USP (CS USP, unsilenced). Pistol archetype with one bullet mode (the secondary tier equals the primary).
// [RGD] wpn_usp.cpp PrimaryAttack: air 1.2, moving 0.225, ducking 0.08, standing 0.1 (each * (1 - accuracy));
// USPFire: accuracy window 0.3, rate 0.275, clamp [0.6, 0.92]; Deploy and Reload set accuracy 0.92.
constexpr Profile kUSP = {
	ProfileKind::Pistol,
	{ 1.2f, 0.225f, 0.08f, 0.1f },	// primary: air, moving, ducking, standing
	{ 1.2f, 0.225f, 0.08f, 0.1f },	// secondary = primary (no secondary fire)
	0.6f, 0.92f, 0.3f, 0.275f,	// accMin accMax window rate
	0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0,
	"USP"
};

// Glock 18 (P14m, P15bw.1). Pistol archetype with the CS Glock 18 semi-automatic values, one bullet mode (the secondary tier equals the primary).
// [RGD] wpn_glock18.cpp GlockFire (semi): air 1.0, moving 0.165, ducking 0.075, standing 0.1 (each * (1 - accuracy));
// accuracy 0.9 at rest, -= ( 0.325 - dt ) * 0.275 per shot, clamp [0.6, 0.9]; reset to 0.9 on reload. The default sustained-fire rule applies (no SustainedFor row).
constexpr Profile kGlock18 = {
	ProfileKind::Pistol,
	{ 1.0f, 0.165f, 0.075f, 0.1f },	// primary: air, moving, ducking, standing
	{ 1.0f, 0.165f, 0.075f, 0.1f },	// secondary = primary (no burst)
	0.6f, 0.9f, 0.325f, 0.275f,	// accMin accMax window rate
	0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0,
	"Glock 18"
};

// Desert Eagle (P15ay.1). Pistol archetype with the CS Desert Eagle values, one bullet mode (the secondary tier equals the primary).
// [RGD] wpn_deagle.cpp PrimaryAttack: air 1.5, moving 0.25, ducking 0.115, standing 0.13 (each * (1 - accuracy));
// accuracy 0.9 at rest, -= ( 0.4 - dt ) * 0.35 per shot, clamp [0.55, 0.9]; reset to 0.9 on reload. The default sustained-fire rule applies (no SustainedFor row).
constexpr Profile kDeagle = {
	ProfileKind::Pistol,
	{ 1.5f, 0.25f, 0.115f, 0.13f },	// primary: air, moving, ducking, standing
	{ 1.5f, 0.25f, 0.115f, 0.13f },	// secondary = primary (no burst)
	DEAGLE_ACC_MIN, DEAGLE_ACC_MAX, DEAGLE_ACC_WINDOW, DEAGLE_ACC_RATE,	// accMin accMax window rate
	0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0,
	"Desert Eagle"
};

// Five-seveN (P15bl.1). Pistol archetype with the CS Five-SeveN values, one bullet mode (the secondary tier equals the primary).
// [RGD] wpn_fiveseven.cpp:75-90 PrimaryAttack: air 1.5, moving 0.255, ducking 0.075, standing 0.15 (each * (1 - accuracy));
// accuracy 0.92 at rest, -= ( 0.275 - dt ) * 0.25 per shot, clamp [0.725, 0.92]; reset to 0.92 on reload. The default sustained-fire rule applies (no SustainedFor row).
constexpr Profile kFiveSeven = {
	ProfileKind::Pistol,
	{ 1.5f, 0.255f, 0.075f, 0.15f },	// primary: air, moving, ducking, standing
	{ 1.5f, 0.255f, 0.075f, 0.15f },	// secondary = primary (no burst)
	FIVESEVEN_ACC_MIN, FIVESEVEN_ACC_MAX, FIVESEVEN_ACC_WINDOW, FIVESEVEN_ACC_RATE,	// accMin accMax window rate
	0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0,
	"Five-seveN"
};

// Beretta M9 (P15ca.8). Pistol archetype with the CS Elites values of ONE gun, one bullet mode (the secondary tier equals the primary).
// [RGD] wpn_elite.cpp:76-91 PrimaryAttack: air 1.3, moving 0.175, ducking 0.08, standing 0.1 (each * (1 - accuracy));
// accuracy 0.88 at rest, -= ( 0.325 - dt ) * 0.275 per shot, clamp [0.55, 0.88]; reset to 0.88 on deploy and reload. The default sustained-fire rule applies (no SustainedFor row).
constexpr Profile kBerettaM9 = {
	ProfileKind::Pistol,
	{ 1.3f, 0.175f, 0.08f, 0.1f },	// primary: air, moving, ducking, standing
	{ 1.3f, 0.175f, 0.08f, 0.1f },	// secondary = primary (no burst)
	BERETTAM9_ACC_MIN, BERETTAM9_ACC_MAX, BERETTAM9_ACC_WINDOW, BERETTAM9_ACC_RATE,	// accMin accMax window rate
	0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0,
	"Beretta M9"
};

// SIG P228 (P15ca.13). Pistol archetype with the CS P228 values, one bullet mode (the secondary tier equals the primary).
// [RGD] wpn_p228.cpp:75-90 PrimaryAttack: air 1.5, moving 0.255, ducking 0.075, standing 0.15 (each * (1 - accuracy));
// accuracy 0.9 at rest, -= ( 0.325 - dt ) * 0.3 per shot, clamp [0.6, 0.9]; reset to 0.9 on deploy and reload. The default sustained-fire rule applies (no SustainedFor row).
constexpr Profile kP228 = {
	ProfileKind::Pistol,
	{ 1.5f, 0.255f, 0.075f, 0.15f },	// primary: air, moving, ducking, standing
	{ 1.5f, 0.255f, 0.075f, 0.15f },	// secondary = primary (no burst)
	P228_ACC_MIN, P228_ACC_MAX, P228_ACC_WINDOW, P228_ACC_RATE,	// accMin accMax window rate
	0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0,
	"P228"
};

// Colt Python: the REST cone is Half-Life weapon_357's VECTOR_CONE_1DEGREES = 0.00873 (python.cpp PrimaryAttack; git a56747f^ before P11a
// removed it, game_shared/weapons/python.cpp:29-30 and item_info.h:28; human requirement 2026-11-28). P11m (human, 2026-11-29): a real
// per-shot penalty on the Pistol archetype: spread = base * ( 1 - accuracy ), a shot costs window * rate = 0.5 accuracy, recovery 1.0 s.
// base = cone / ( 1 - accMax ) with 1 - accMax = 1/8 (a power of two), so the rested shot is exactly the HL cone. All four tiers are equal:
// no movement, ducking or jump term (OQ-M2).
constexpr float kColtPythonBase = COLTPYTHON_CONE / ( 1.0f - COLTPYTHON_ACC_MAX );	// 0.06984
static_assert( kColtPythonBase * ( 1.0f - COLTPYTHON_ACC_MAX ) == COLTPYTHON_CONE, "P11m: the rested Colt shot is exactly HL's 1 degree cone" );
constexpr Tier kColtPythonTier = { kColtPythonBase, kColtPythonBase, kColtPythonBase, kColtPythonBase };
constexpr Profile kColtPython = {
	ProfileKind::Pistol,
	kColtPythonTier,
	kColtPythonTier,
	COLTPYTHON_ACC_MIN, COLTPYTHON_ACC_MAX, COLTPYTHON_RECOVERY_TIME, COLTPYTHON_RECOVERY_RATE,	// accMin accMax window rate
	0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0,
	"Colt Python"
};

// AWP (P11o, reworked by P12g). Settle archetype (human, 2026-11-29): accuracy = 1 - spread / 0.25 (A1), so spread = 0.25 * ( 1 - accuracy ).
// Scoped, on the ground (best = settled, worst = right after a shot, A2/A3): crouched 98 % / 95 %, standing 98 % / 92 %, moving at 150 u/s
// or faster 85 % / 70 %. In the air 0.85 whatever the settle (A6; [RGD] wpn_awp.cpp:97 value kept). Unscoped (Secondary tiers) = scoped + 0.08,
// [RGD] wpn_awp.cpp:133-137 (tf_scope::AccuracyMode picks Primary when zoomed, Secondary otherwise), at every stance, speed and settle (A5).
constexpr Tier AddTier( const Tier &t, float d ) { return { t.air + d, t.move + d, t.duck + d, t.stand + d }; }
constexpr Tier kSniperScopeBest = { 0.85f, SpreadForAccuracy( 0.85f ), SpreadForAccuracy( 0.98f ), SpreadForAccuracy( 0.98f ) };
constexpr Tier kSniperScopeWorst = { 0.85f, SpreadForAccuracy( 0.70f ), SpreadForAccuracy( 0.95f ), SpreadForAccuracy( 0.92f ) };
constexpr Profile kAWPNpc = {	// D8 (P15dd.3): single-player NPCs carrying an AWP keep exactly this sniper profile (the values of the scoped AWP of P12g)
	ProfileKind::Settle,
	kSniperScopeBest,				// primary (scoped, settled): air, moving, ducking, standing
	AddTier( kSniperScopeBest, 0.08f ),	// secondary (unscoped, settled)
	0.0f, 0.0f, 0.0f, 0.0f,
	0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0,
	"AWP",
	{ kSniperScopeWorst, AddTier( kSniperScopeWorst, 0.08f ), AWP_SETTLE_HOLD, AWP_SETTLE_TIME, AWP_STILL_SPEED, AWP_MOVE_SPEED }
};

// P15dd.3 Q1 (human 2027-01-02): the AWP has no scope of its own. Zoomed with the ACOG: standing / ducking settled 85 %, moving 72 %, right after a shot
// 79 % / 82 % / 57 %, air 0.85; not zoomed (the Default AWP, or the ACOG AWP unzoomed) = the zoomed tier + AWP_UNSCOPED_ADD (10 points): 75 % standing settled.
constexpr Tier kAWPZoomBest = { 0.85f, SpreadForAccuracy( AWP_ZOOM_MOVE_ACC ), SpreadForAccuracy( AWP_ZOOM_DUCK_ACC ), SpreadForAccuracy( AWP_ZOOM_STAND_ACC ) };
constexpr Tier kAWPZoomWorst = { 0.85f, SpreadForAccuracy( AWP_ZOOM_WORST_MOVE_ACC ), SpreadForAccuracy( AWP_ZOOM_WORST_DUCK_ACC ), SpreadForAccuracy( AWP_ZOOM_WORST_STAND_ACC ) };
constexpr Profile kAWP = {
	ProfileKind::Settle,
	kAWPZoomBest,				// primary (zoomed with the ACOG, settled): air, moving, ducking, standing
	AddTier( kAWPZoomBest, AWP_UNSCOPED_ADD ),	// secondary (not zoomed, settled)
	0.0f, 0.0f, 0.0f, 0.0f,
	0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0,
	"AWP",
	{ kAWPZoomWorst, AddTier( kAWPZoomWorst, AWP_UNSCOPED_ADD ), AWP_SETTLE_HOLD, AWP_SETTLE_TIME, AWP_STILL_SPEED, AWP_MOVE_SPEED }
};

// Scout (P15ap, human 2026-12-09: "the accuracy should be similar to AWP"): the AWP's Settle profile, the same tiers (kSniperScopeBest settled, kSniperScopeWorst right after a shot)
// and the same settle timing (hold 1.25 s = the Scout's bolt cycle, then 0 -> 1 over 1.0 s) through the same shared path; the unscoped add is the old scoped AWP's 0.08 (SCOUT_UNSCOPED_ADD). The CS flat
// per-stance cone ([RGD] wpn_scout.cpp:94-130) is not used.
constexpr Profile kScout = {
	ProfileKind::Settle,
	kSniperScopeBest,
	AddTier( kSniperScopeBest, SCOUT_UNSCOPED_ADD ),
	0.0f, 0.0f, 0.0f, 0.0f,
	0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0,
	"Scout",
	{ kSniperScopeWorst, AddTier( kSniperScopeWorst, SCOUT_UNSCOPED_ADD ), SCOUT_SETTLE_HOLD, SCOUT_SETTLE_TIME, SCOUT_STILL_SPEED, SCOUT_MOVE_SPEED }
};

// M3 (P12d). Fixed archetype, the P10a shotgun numbers: [RGD] wpn_m3.cpp:3 M3_CONE_VECTOR 0.0675, no state term and no sustained term
// (P10a OQ-A4): the pellet cone stays fixed. P12n: the crosshair uses the range model instead (rest = pellet spread at 10 m, each shot
// opens it to the spread at 60 m, see CrosshairParams). The moving, ducking and air factors are TF extensions
// (P10a OQ-A1): air x2.0, move x1.5, duck x0.5 ([CSC] cl_dll/ammo.cpp). Secondary = primary (no second fire mode).
constexpr Tier kM3Tier = { M3_CONE * 2.0f, M3_CONE * 1.5f, M3_CONE * 0.5f, M3_CONE };	// air, moving, ducking, standing
constexpr Profile kM3 = {
	ProfileKind::Fixed,
	kM3Tier,
	kM3Tier,
	0.0f, 0.0f, 0.0f, 0.0f,
	0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0,
	"M3",
	{},
	{ CrosshairGap::Range, M3_XHAIR_REST_RANGE, M3_XHAIR_SHOT_RANGE, M3_XHAIR_ANCHOR_GAP, M3_XHAIR_MAX_GAP }
};

// XM1014 (P14l). Fixed archetype as the M3 with the CS XM1014 cone 0.0725 ([RGD] wpn_xm1014.cpp:3); the default sustained-fire rule applies (no SustainedFor row).
constexpr Tier kXM1014Tier = { XM1014_CONE * 2.0f, XM1014_CONE * 1.5f, XM1014_CONE * 0.5f, XM1014_CONE };	// air, moving, ducking, standing
constexpr Profile kXM1014 = {
	ProfileKind::Fixed,
	kXM1014Tier,
	kXM1014Tier,
	0.0f, 0.0f, 0.0f, 0.0f,
	0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0,
	"XM1014",
	{},
	{ CrosshairGap::Range, XM1014_XHAIR_REST_RANGE, XM1014_XHAIR_SHOT_RANGE, XM1014_XHAIR_ANCHOR_GAP, XM1014_XHAIR_MAX_GAP }
};

// Serbu Super-Shorty (P15ca.9). The M3's Fixed archetype with the Serbu constants (the M3 cone and range crosshair); the default sustained-fire rule applies (no SustainedFor row).
constexpr Tier kSerbuTier = { SERBU_CONE * 2.0f, SERBU_CONE * 1.5f, SERBU_CONE * 0.5f, SERBU_CONE };	// air, moving, ducking, standing
constexpr Profile kSerbu = {
	ProfileKind::Fixed,
	kSerbuTier,
	kSerbuTier,
	0.0f, 0.0f, 0.0f, 0.0f,
	0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0,
	"Serbu",
	{},
	{ CrosshairGap::Range, SERBU_XHAIR_REST_RANGE, SERBU_XHAIR_SHOT_RANGE, SERBU_XHAIR_ANCHOR_GAP, SERBU_XHAIR_MAX_GAP }
};

// FAMAS G2 (P12o-B). Rifle archetype, the CS formula [RGD] wpn_famas.cpp:95-130: air 0.030 + 0.3 * acc, moving (> 140 u/s) 0.030 + 0.07 * acc,
// else 0.02 * acc; full-auto adds 0.01 to every tier (:97-106), burst and (TF) semi do not. acc = shots^3 / 215 + 0.3 (max 1.0, :125-130),
// 0.2 at rest (deploy, :68). TF keeps P10a's linear speed blend instead of CS's hard 140 u/s threshold (design R-B3) and one rested value
// after a reload (R-B2). The decay is the P10a one ([RGD] weapons.cpp:1124-1154). The crosshair stays at the Spread default.
constexpr Tier kFamasScale = { 0.3f, 0.07f, 0.02f, 0.02f };
constexpr Profile kFamasG2 = {
	ProfileKind::Rifle,
	kFamasScale,
	kFamasScale,
	0.0f, 0.0f, 0.0f, 0.0f,
	0.0f, 0.0f, 0.0f, 0.4f, 0.0225f, 15,
	"FAMAS",
	{},
	{},
	{ { 0.030f, 0.030f, 0.0f, 0.0f }, { 0.040f, 0.040f, 0.010f, 0.010f }, 0.2f, 0.3f, 215.0f, 1.0f, 3 }
};

// AUG A3 (P12r). Rifle archetype, the CS AUG formula [RGD] wpn_aug.cpp:92-103: air 0.035 + 0.4 * acc, moving (> 140 u/s) 0.035 + 0.07 * acc, else
// 0.02 * acc; CS has no full-auto penalty and the zoom does not change the spread, so Semi and Full-Auto share one cone (both offsets equal).
// acc = shots^3 / 215 + 0.3 (max 1.0, :114-117), 0.2 at rest (:13, :62). Linear speed blend (R-B3) and one rested value after a reload (R-B2) as the FAMAS.
constexpr Profile kAugA3 = {
	ProfileKind::Rifle,
	{ 0.4f, 0.07f, 0.02f, 0.02f },
	{ 0.4f, 0.07f, 0.02f, 0.02f },
	0.0f, 0.0f, 0.0f, 0.0f,
	0.0f, 0.0f, 0.0f, 0.4f, 0.0225f, 15,
	"AUG",
	{},
	{},
	{ { 0.035f, 0.035f, 0.0f, 0.0f }, { 0.035f, 0.035f, 0.0f, 0.0f }, 0.2f, 0.3f, 215.0f, 1.0f, 3 }
};

// AR-10 (P12s). Settle archetype, the P12g sniper model: the CS SG550 accuracy is a pure function of the time since the previous shot, linear from 0.65 to 0.98
// over 0.943 s ([RGD] wpn_sg550.cpp:126-136), and every spread is linear in 1 - acc, so the Settle blend reproduces it exactly: standing 0.05 * ( 1 - acc ),
// ducking 0.04 * ( 1 - acc ), moving 0.15, unscoped + 0.025 ([RGD] :96-124). Air: TF keeps the CS right-after-a-shot value 0.45 * 0.35 = 0.1575 in both columns
// (CS's 0.45 * ( 1 - acc ) would make a rested rifle more accurate in the air than standing, OQ-S4). Hold time 0, the AWP's movement blend (10 -> 150 u/s).
constexpr Tier kAR10Best = { 0.1575f, 0.15f, 0.04f * ( 1.0f - 0.98f ), 0.05f * ( 1.0f - 0.98f ) };	// settled (acc 0.98): 0.0008, 0.001
constexpr Tier kAR10Worst = { 0.1575f, 0.15f, 0.04f * ( 1.0f - 0.65f ), 0.05f * ( 1.0f - 0.65f ) };	// right after a shot (acc 0.65): 0.014, 0.0175
constexpr Profile kAR10 = {
	ProfileKind::Settle,
	kAR10Best,				// primary (scoped, settled): air, moving, ducking, standing
	AddTier( kAR10Best, AR10_UNSCOPED_ADD ),	// secondary (unscoped, settled)
	0.0f, 0.0f, 0.0f, 0.0f,
	0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0,
	"SG550",
	{ kAR10Worst, AddTier( kAR10Worst, AR10_UNSCOPED_ADD ), 0.0f, AR10_SETTLE_TIME, AR10_STILL_SPEED, AR10_MOVE_SPEED }
};

// HK MP7 (P13b). Shots archetype, the CS MP5 Navy formula: [RGD] wpn_mp5navy.cpp:72 air 0.2 * acc, :76 ground 0.04 * acc; acc = min( 0.45 + k^2 / 220.1, 0.75 )
// ([RGD] :88-91, weapons.h:600), 0 with no counted shots; the decay is the P10a one ([RGD] weapons.cpp:1124-1154). Moving x1.5 and ducking x0.5 are the
// TF extensions (P10a OQ-A1), the same as the fixture kFixtureMP5Navy of the self-test. Sustained-fire accuracy: the defaults (no SustainedFor row).
constexpr Profile kMP7 = {
	ProfileKind::Shots,
	{ 0.2f, 0.04f * 1.5f, 0.04f * 0.5f, 0.04f },
	{ 0.2f, 0.04f * 1.5f, 0.04f * 0.5f, 0.04f },
	0.0f, 0.0f, 0.0f, 0.0f,
	220.1f, 0.45f, 0.75f, 0.4f, 0.0225f, 15,
	"MP7"
};

// MP5 (P15au.2). The CS MP5 Navy formula, the same numbers as the MP7 above: [RGD] wpn_mp5navy.cpp:72 air 0.2 * acc, :76 ground 0.04 * acc. Sustained-fire accuracy: the defaults (no SustainedFor row).
constexpr Profile kMP5 = {
	ProfileKind::Shots,
	{ 0.2f, 0.04f * 1.5f, 0.04f * 0.5f, 0.04f },
	{ 0.2f, 0.04f * 1.5f, 0.04f * 0.5f, 0.04f },
	0.0f, 0.0f, 0.0f, 0.0f,
	220.1f, 0.45f, 0.75f, 0.4f, 0.0225f, 15,
	"MP5"
};

// FN P90 (P13c). Rifle archetype with no offsets (the CS formula, [RGD] wpn_p90.cpp:73-84): air 0.3 * acc, moving 0.115 * acc, otherwise 0.045 * acc (no ducking term in CS: ducking keeps
// the standing value); acc = 0.2 at rest (deploy and reload, :64, :182), else min( 0.45 + shots^2 / 175, 1.0 ) ([RGD] :95-98, weapons.h:1568). The decay is the P10a one
// ([RGD] weapons.cpp:1124-1154). TF keeps P10a's linear speed blend instead of CS's hard step above 170 u/s (the FAMAS R-B3 precedent: a walking player is between
// the tiers). Semi and Full-Auto share one cone (CS has no full-auto term). Sustained-fire accuracy: the defaults (no SustainedFor row).
constexpr Profile kP90 = {
	ProfileKind::Rifle,
	{ 0.3f, 0.115f, 0.045f, 0.045f },
	{ 0.3f, 0.115f, 0.045f, 0.045f },
	0.0f, 0.0f, 0.0f, 0.0f,
	0.0f, 0.0f, 0.0f, 0.4f, 0.0225f, 15,
	"P90",
	{},
	{},
	{ { 0.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f }, 0.2f, 0.45f, 175.0f, 1.0f, 2 }
};

// AK-47 (P14v). Rifle archetype, the CS AK-47 formula [RGD] wpn_ak47.cpp:75-100: air 0.04 + 0.4 * acc, moving (> 140 u/s) 0.04 + 0.07 * acc, else 0.0275 * acc; CS has
// no full-auto term (Full-Auto, mapped to the secondary tier in the Rifle kind, equals the primary: both offsets equal, as the AUG). acc = shots^3 / 200 + 0.35 (max 1.25,
// :97-100: above 1, as CS and as the Rifle code does not clamp), 0.2 at rest (:61, :180). Linear speed blend (R-B3) and one rested value after a reload (R-B2) as the FAMAS.
// The decay is the P10a one ([RGD] weapons.cpp:1124-1154). Sustained fire: the 2 % override below.
constexpr Profile kAK47 = {
	ProfileKind::Rifle,
	{ 0.4f, 0.07f, 0.0275f, 0.0275f },
	{ 0.4f, 0.07f, 0.0275f, 0.0275f },
	0.0f, 0.0f, 0.0f, 0.0f,
	0.0f, 0.0f, 0.0f, 0.4f, 0.0225f, 15,
	"AK-47",
	{},
	{},
	{ { 0.04f, 0.04f, 0.0f, 0.0f }, { 0.04f, 0.04f, 0.0f, 0.0f }, 0.2f, 0.35f, 200.0f, 1.25f, 3 }
};

// Galil (P15ay.2). Rifle archetype, the CS Galil formula [RGD] wpn_galil.cpp PrimaryAttack / GalilFire: air 0.04 + 0.3 * acc, moving (> 140 u/s) 0.04 + 0.07 * acc, else 0.0375 * acc; CS has
// no ducking and no full-auto term (ducking = standing; Semi and Full-Auto share one cone, the secondary tier equals the primary: both offsets equal, as the AK-47; P15ay.4). acc = shots^3 / 200 + 0.35 (max 1.25, GalilFire),
// 0.2 at rest (Deploy, Reload). As the AK-47 the CS integer division in shots^3 / 200 is not copied (float division, the Rifle profile code) and the 140 u/s step is the linear speed blend.
// The decay is the P10a one ([RGD] weapons.cpp:1124-1154). Sustained-fire accuracy: the defaults (no SustainedFor row).
constexpr Profile kGalil = {
	ProfileKind::Rifle,
	{ 0.3f, 0.07f, 0.0375f, 0.0375f },
	{ 0.3f, 0.07f, 0.0375f, 0.0375f },
	0.0f, 0.0f, 0.0f, 0.0f,
	0.0f, 0.0f, 0.0f, 0.4f, 0.0225f, 15,
	"Galil",
	{},
	{},
	{ { 0.04f, 0.04f, 0.0f, 0.0f }, { 0.04f, 0.04f, 0.0f, 0.0f }, 0.2f, 0.35f, 200.0f, 1.25f, 3 }
};

// MAC-10 (P14w). Rifle archetype with no offsets (the P90 pattern), the CS formula [RGD] wpn_mac10.cpp:67-90: air 0.375 * acc, otherwise 0.03 * acc: CS has no moving or ducking term, so
// moving, ducking and standing share one scale (and Semi / Full-Auto one cone); acc = 0.6 + shots^3 / 200 (max 1.65, :87-90), 0.15 at rest (deploy :60; TF keeps one rested value after a
// reload, R-B2). The decay is the P10a one ([RGD] weapons.cpp:1124-1154). Sustained-fire accuracy: the defaults (no SustainedFor row).
constexpr Profile kMac10 = {
	ProfileKind::Rifle,
	{ 0.375f, 0.03f, 0.03f, 0.03f },
	{ 0.375f, 0.03f, 0.03f, 0.03f },
	0.0f, 0.0f, 0.0f, 0.0f,
	0.0f, 0.0f, 0.0f, 0.4f, 0.0225f, 15,
	"MAC-10",
	{},
	{},
	{ { 0.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f }, 0.15f, 0.6f, 200.0f, 1.65f, 3 }
};

// TMP (P15aw). Rifle archetype with no offsets (the MAC-10 pattern), the CS formula [RGD] wpn_tmp.cpp PrimaryAttack / TMPFire: air 0.25 * acc, otherwise 0.03 * acc (CS has no moving or ducking term, so
// moving, ducking and standing share one scale, and Semi / Full-Auto one cone); acc = 0.55 + shots^3 / 200 (max 1.4), 0.2 at rest (deploy and reload). As the MAC-10 the CS integer division in
// shots^3 / 200 is not copied (float division, the Rifle profile code). The decay is the P10a one ([RGD] weapons.cpp:1124-1154). Sustained-fire accuracy: the defaults (no SustainedFor row).
constexpr Profile kTMP = {
	ProfileKind::Rifle,
	{ 0.25f, 0.03f, 0.03f, 0.03f },
	{ 0.25f, 0.03f, 0.03f, 0.03f },
	0.0f, 0.0f, 0.0f, 0.0f,
	0.0f, 0.0f, 0.0f, 0.4f, 0.0225f, 15,
	"TMP",
	{},
	{},
	{ { 0.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f }, 0.2f, 0.55f, 200.0f, 1.4f, 3 }
};

// UMP-45 (P15bf.1). Rifle archetype with no offsets (the MAC-10 / TMP pattern), the CS formula [RGD] wpn_ump45.cpp:73-94: air 0.24 * acc, otherwise 0.04 * acc (CS has no moving or ducking term, so
// moving, ducking and standing share one scale, and Semi / Full-Auto one cone); acc = shots^2 / 210 + 0.5 (max 1.0), 0 at rest (Spawn :13, Deploy :64 and Reload :179-180). The divisor is the float 210.0f
// of ReGameDLL with REGAMEDLL_FIXES (weapons.h:1934-1938); the retail integer division is not copied. The decay is the P10a one ([RGD] weapons.cpp:1124-1154). Sustained-fire accuracy: the defaults (no SustainedFor row).
constexpr Profile kUMP45 = {
	ProfileKind::Rifle,
	{ 0.24f, 0.04f, 0.04f, 0.04f },
	{ 0.24f, 0.04f, 0.04f, 0.04f },
	0.0f, 0.0f, 0.0f, 0.0f,
	0.0f, 0.0f, 0.0f, 0.4f, 0.0225f, 15,
	"UMP-45",
	{},
	{},
	{ { 0.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f }, 0.0f, 0.5f, 210.0f, 1.0f, 2 }
};

// SG 552 (P15q). Rifle archetype, the CS SG 552 formula unzoomed ([RGD] wpn_sg552.cpp PrimaryAttack): air 0.035 + 0.45 * acc, moving (> 140 u/s) 0.035 + 0.075 * acc,
// else 0.02 * acc (CS has no ducking term: ducking = standing; no zoom, so the zoomed 0.135 s cycle is never used); Full-Auto equals Semi (both tiers equal, as the AK-47).
// acc = shots^3 / 220 + 0.3 (max 1.0), 0.2 at rest (Deploy). The decay is the P10a one. Sustained-fire accuracy: the defaults (no SustainedFor row).
constexpr Profile kSG552 = {
	ProfileKind::Rifle,
	{ 0.45f, 0.075f, 0.02f, 0.02f },
	{ 0.45f, 0.075f, 0.02f, 0.02f },
	0.0f, 0.0f, 0.0f, 0.0f,
	0.0f, 0.0f, 0.0f, 0.4f, 0.0225f, 15,
	"SG 552",
	{},
	{},
	{ { 0.035f, 0.035f, 0.0f, 0.0f }, { 0.035f, 0.035f, 0.0f, 0.0f }, 0.2f, 0.3f, 220.0f, 1.0f, 3 }
};

// M4A1 (P15ao). Rifle archetype, the CS M4A1 formula unsilenced ([RGD] wpn_m4a1.cpp PrimaryAttack): air 0.035 + 0.4 * acc, moving (> 140 u/s) 0.035 + 0.07 * acc,
// else 0.02 * acc (CS has no ducking term: ducking = standing; the silenced 0.025 term is not used, the model has no silencer); Full-Auto equals Semi (both tiers equal, as the SG 552).
// acc = shots^3 / 220 + 0.3 (max 1.0), 0.2 at rest (Deploy). The decay is the P10a one. Sustained-fire accuracy: the defaults (no SustainedFor row).
constexpr Profile kM4A1 = {
	ProfileKind::Rifle,
	{ 0.4f, 0.07f, 0.02f, 0.02f },
	{ 0.4f, 0.07f, 0.02f, 0.02f },
	0.0f, 0.0f, 0.0f, 0.0f,
	0.0f, 0.0f, 0.0f, 0.4f, 0.0225f, 15,
	"M4A1",
	{},
	{},
	{ { 0.035f, 0.035f, 0.0f, 0.0f }, { 0.035f, 0.035f, 0.0f, 0.0f }, 0.2f, 0.3f, 220.0f, 1.0f, 3 }
};

// Dragunov (P13d). Settle archetype built like the AR-10 from the CS G3SG1 ([RGD] wpn_g3sg1.cpp:91-131): the accuracy is a pure function of the time since the previous shot, linear
// from 0.55 to 0.98 at 0.3 per second (1.433 s), and the spreads are linear in 1 - acc: standing 0.055 * ( 1 - acc ), ducking 0.035 * ( 1 - acc ), moving 0.15 (flat), unscoped + 0.025
// (flat, [RGD] :114-117). Air: as the AR-10 (OQ-S4), TF keeps the right-after-a-shot value 0.45 * ( 1 - 0.55 ) = 0.2025 in both columns. Hold time 0, the AWP's movement blend (10 -> 150 u/s).
// Deviation from the design table D4, which scaled the moving and the unscoped terms by ( 1 - acc ) too: the CS source (and so the AR-10 pattern D4 asks for) does not.
constexpr Tier kDragunovBest = { 0.45f * ( 1.0f - DRAGUNOV_ACC_WORST ), 0.15f, 0.035f * ( 1.0f - DRAGUNOV_ACC_BEST ), 0.055f * ( 1.0f - DRAGUNOV_ACC_BEST ) };	// settled (acc 0.98): 0.2025, 0.15, 0.0007, 0.0011
constexpr Tier kDragunovWorst = { 0.45f * ( 1.0f - DRAGUNOV_ACC_WORST ), 0.15f, 0.035f * ( 1.0f - DRAGUNOV_ACC_WORST ), 0.055f * ( 1.0f - DRAGUNOV_ACC_WORST ) };	// right after a shot (acc 0.55): 0.2025, 0.15, 0.01575, 0.02475
constexpr Profile kDragunov = {
	ProfileKind::Settle,
	kDragunovBest,				// primary (scoped, settled): air, moving, ducking, standing
	AddTier( kDragunovBest, DRAGUNOV_UNSCOPED_ADD ),	// secondary (unscoped, settled)
	0.0f, 0.0f, 0.0f, 0.0f,
	0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0,
	"G3SG1",
	{ kDragunovWorst, AddTier( kDragunovWorst, DRAGUNOV_UNSCOPED_ADD ), 0.0f, DRAGUNOV_SETTLE_TIME, DRAGUNOV_STILL_SPEED, DRAGUNOV_MOVE_SPEED }
};

// Profile registry: one row per bullet weapon. Adding a weapon = add its Profile above and one row here.
struct RegistryEntry { int weaponId; const Profile *profile; };
constexpr RegistryEntry kRegistry[] = {
	{ WEAPON_HKUSP, &kUSP },
	{ WEAPON_COLTPYTHON, &kColtPython },
	{ WEAPON_GLOCK18, &kGlock18 },
	{ WEAPON_DEAGLE, &kDeagle },	// P15ay.1
	{ WEAPON_GALIL, &kGalil },	// P15ay.2
	{ WEAPON_UMP45, &kUMP45 },	// P15bf.1
	{ WEAPON_FIVESEVEN, &kFiveSeven },	// P15bl.1
	{ WEAPON_BERETTAM9, &kBerettaM9 },	// P15ca.8
	{ WEAPON_P228, &kP228 },	// P15ca.13
	{ WEAPON_AWP, &kAWP },
	{ WEAPON_M3, &kM3 },
	{ WEAPON_XM1014, &kXM1014 },
	{ WEAPON_SERBU, &kSerbu },	// P15ca.9
	{ WEAPON_FAMASG2, &kFamasG2 },
	{ WEAPON_AUGA3, &kAugA3 },
	{ WEAPON_AR10, &kAR10 },
	{ WEAPON_MP7, &kMP7 },
	{ WEAPON_MP5NAVY, &kMP5 },	// P15au.2
	{ WEAPON_P90, &kP90 },
	{ WEAPON_AK47, &kAK47 },
	{ WEAPON_MAC10, &kMac10 },
	{ WEAPON_TMP, &kTMP },	// P15aw
	{ WEAPON_SG552, &kSG552 },	// P15q
	{ WEAPON_M4A1, &kM4A1 },	// P15ao
	{ WEAPON_SCOUT, &kScout },	// P15ap
	{ WEAPON_DRAGUNOV, &kDragunov },
};

// P12u: the weapons that override the CBaseWeaponContext defaults (kDefaultSustained); one row each, the same constants as the weapon's constructor
struct SustainedEntry { int weaponId; Sustained su; };
constexpr SustainedEntry kSustainedRegistry[] = {
	{ WEAPON_FAMASG2, { FAMASG2_SUSTAINED_MIN, FAMASG2_SUSTAINED_DROP, FAMASG2_SUSTAINED_STABLE_TIME, kSustainedMaxSpread, FAMASG2_SUSTAINED_BURST_DROP } },
	{ WEAPON_AK47, { AK47_SUSTAINED_MIN, AK47_SUSTAINED_DROP, AK47_SUSTAINED_STABLE_TIME, kSustainedMaxSpread, AK47_SUSTAINED_DROP } },
	{ WEAPON_AR10, { AR10_SUSTAINED_MIN, AR10_SUSTAINED_DROP, AR10_SUSTAINED_STABLE_TIME, kSustainedMaxSpread, AR10_SUSTAINED_DROP } },
	{ WEAPON_DRAGUNOV, { DRAGUNOV_SUSTAINED_MIN, DRAGUNOV_SUSTAINED_DROP, DRAGUNOV_SUSTAINED_STABLE_TIME, kSustainedMaxSpread, DRAGUNOV_SUSTAINED_DROP } },
	{ WEAPON_SCOUT, { SCOUT_SUSTAINED_MIN, SCOUT_SUSTAINED_DROP, SCOUT_SUSTAINED_STABLE_TIME, kSustainedMaxSpread, SCOUT_SUSTAINED_DROP } },	// P15ap: the defaults, explicit (sniper rule)
};

float Clampf( float v, float lo, float hi ) { return v < lo ? lo : ( v > hi ? hi : v ); }

// shots-fired still counted after the decay of `age` seconds since the last shot
int EffectiveShots( const Profile &p, const State &s )
{
	double over = (double)s.age - (double)p.decayDelay;
	int decayed = over > 0.0 ? (int)floor( over / (double)p.decayStep ) : 0;
	int k = s.shots - decayed;
	return k > 0 ? k : 0;
}

float RifleAccuracy( const Profile &p, int k )
{
	if( k <= 0 )
		return p.rifle.accRest;
	float pw = 1.0f;
	for( int i = 0; i < p.rifle.exponent; i++ )
		pw *= (float)k;
	const float acc = p.rifle.accBase + pw / p.rifle.accDivisor;
	return acc > p.rifle.accMax ? p.rifle.accMax : acc;
}

float ShotsAccuracy( const Profile &p, int k )
{
	if( k <= 0 )
		return 0.0f;
	float acc = p.shotsBase + (float)( k * k ) / p.shotsDivisor;
	return acc > p.shotsAccMax ? p.shotsAccMax : acc;
}
}

#ifdef TF_DEV_TESTS
// Dev-only (P10b E14): lets a test give any weapon id a profile at run time. Empty by default.
static int g_overrideId[8];
static const Profile *g_overrideProfile[8];
static int g_overrideCount = 0;

void DevSetProfileOverride( int weaponId, const Profile *profile )
{
	for( int i = 0; i < g_overrideCount; i++ )
	{
		if( g_overrideId[i] == weaponId )
		{
			g_overrideProfile[i] = profile;
			return;
		}
	}
	if( profile && g_overrideCount < 8 )
	{
		g_overrideId[g_overrideCount] = weaponId;
		g_overrideProfile[g_overrideCount++] = profile;
	}
}
#endif

const Profile *NpcProfile( int weaponId )
{
	if( weaponId == WEAPON_AWP )
		return &kAWPNpc;	// D8: the NPC AWP keeps today's sniper spread
	return GetProfile( weaponId );
}

const Profile *GetProfile( int weaponId )
{
#ifdef TF_DEV_TESTS
	for( int i = 0; i < g_overrideCount; i++ )
		if( g_overrideId[i] == weaponId && g_overrideProfile[i] )
			return g_overrideProfile[i];
#endif
	for( const RegistryEntry &e : kRegistry )
		if( e.weaponId == weaponId )
			return e.profile;
	return nullptr;
}

Sustained SustainedFor( int weaponId )
{
	for( const SustainedEntry &e : kSustainedRegistry )
		if( e.weaponId == weaponId )
			return e.su;
	return kDefaultSustained;
}

Sustained MakeSustained( float minAccuracy, float drop, float stableTime, float burstDrop )
{
	Sustained su = kDefaultSustained;
	su.minAccuracy = Clampf( minAccuracy, 0.0f, 100.0f );
	su.drop = Clampf( drop, 0.0f, 100.0f );
	su.burstDrop = burstDrop < 0.0f ? su.drop : Clampf( burstDrop, 0.0f, 100.0f );
	su.stableTime = stableTime < 0.0f ? 0.0f : stableTime;
	return su;
}

float SustainedSpread( const Sustained &su, float sustained )
{
	return su.maxSpread * ( 1.0f - Clampf( sustained, 0.0f, 100.0f ) / 100.0f );
}

bool IsStill( const Movement &mv )
{
	return mv.onGround && mv.speed2D < kStillSpeed;
}

float QuantizeSustained( float percent )
{
	return (float)( floor( (double)percent * 100.0 + 0.5 ) / 100.0 );
}

void NoteSustainedShot( const Sustained &su, State &s )
{
	const float lo = Clampf( su.minAccuracy, 0.0f, 100.0f );
	float v = s.sustained - su.drop;
	s.sustained = QuantizeSustained( v < lo ? lo : v );
}

void AdvanceSustained( const Sustained &su, State &s, float seconds, const Movement &mv )
{
	const float lo = Clampf( su.minAccuracy, 0.0f, 100.0f );
	if( s.sustained < lo )
		s.sustained = lo;	// a raised floor lifts the value
	if( seconds <= 0.0f || s.sustained >= 100.0f || !IsStill( mv ))
		return;
	// only the part of this step after the hold (s.age = seconds since the last shot, before this step is added)
	float usable = seconds - ( kRecoveryHold > s.age ? kRecoveryHold - s.age : 0.0f );
	if( usable <= 0.0f )
		return;
	const float stable = su.stableTime * ( mv.ducking ? kCrouchRecoveryFactor : 1.0f );
	if( stable <= 0.0f || lo >= 100.0f )
	{
		s.sustained = 100.0f;
		return;
	}
	s.sustained += ( 100.0f - lo ) / stable * usable;
	if( s.sustained > 100.0f )
		s.sustained = 100.0f;
}

void ResetState( const Profile &p, State &s )
{
	s.accuracy = 0.0f;
	s.shots = 0;
	if( p.kind != ProfileKind::Settle )
		s.age = kAgeCap;	// P12g A10: a Settle weapon keeps its clock through holster, deploy and reload
	if( p.kind == ProfileKind::Pistol )
		s.accuracy = p.accMax;
}

void MarkRested( State &s )
{
	s.age = kAgeCap;
	s.sustained = 100.0f;	// P12u: a newly obtained weapon starts at full accuracy
}

float Settle( const Profile &p, const State &s )
{
	if( p.kind != ProfileKind::Settle )
		return 1.0f;
	return Clampf(( s.age - p.settle.holdTime ) / p.settle.settleTime, 0.0f, 1.0f );
}

float MoveBlend( const Profile &p, float speed2D )
{
	if( p.kind != ProfileKind::Settle )
		return SpeedBlend( speed2D );
	return Clampf(( speed2D - p.settle.stillSpeed ) / ( p.settle.moveSpeed - p.settle.stillSpeed ), 0.0f, 1.0f );
}

float AccuracyFromSpread( float spread )
{
	return Clampf( 1.0f - spread / kAccuracyRefSpread, 0.0f, 1.0f );
}

float Quantize( float accuracy )
{
	return (float)( floor( (double)accuracy * 1000.0 + 0.5 ) / 1000.0 );
}

void AdvanceAge( State &s, float seconds )
{
	if( seconds <= 0.0f )
		return;
	s.age += seconds;
	if( s.age > kAgeCap )
		s.age = kAgeCap;
}

float NextAccuracy( const Profile &p, const State &s )
{
	switch( p.kind )
	{
	case ProfileKind::Pistol:
		return Clampf( s.accuracy + p.rate * s.age, p.accMin, p.accMax );
	case ProfileKind::Shots:
		return ShotsAccuracy( p, EffectiveShots( p, s ));
	case ProfileKind::Rifle:
		return RifleAccuracy( p, EffectiveShots( p, s ));
	default:
		return 1.0f;
	}
}

float SpeedBlend( float speed2D )
{
	return Clampf(( speed2D - 1.0f ) / ( kRunRef - 1.0f ), 0.0f, 1.0f );
}

static float BlendTier( const Tier &t, const Movement &mv, float k )
{
	if( !mv.onGround )
		return t.air;
	float still = mv.ducking ? t.duck : t.stand;
	return still + ( t.move - still ) * k;
}

float TierBase( const Profile &p, FireMode m, const Movement &mv )
{
	const Tier &t = ( m == FireMode::Secondary ) ? p.secondary : p.primary;
	return BlendTier( t, mv, MoveBlend( p, mv.speed2D ));
}

static float NextSpreadBase( const Profile &p, FireMode m, const State &s, const Movement &mv )
{
	float base = TierBase( p, m, mv );
	switch( p.kind )
	{
	case ProfileKind::Settle:
	{
		const Tier &w = ( m == FireMode::Secondary ) ? p.settle.worstSecondary : p.settle.worstPrimary;
		const float worst = BlendTier( w, mv, MoveBlend( p, mv.speed2D ));
		return worst + ( base - worst ) * Settle( p, s );
	}
	case ProfileKind::Pistol:
		return base * ( 1.0f - NextAccuracy( p, s ));
	case ProfileKind::Shots:
		return base * NextAccuracy( p, s );
	case ProfileKind::Rifle:
	{
		const Tier &o = ( m == FireMode::Secondary ) ? p.rifle.offsetSecondary : p.rifle.offsetPrimary;
		return BlendTier( o, mv, MoveBlend( p, mv.speed2D )) + base * NextAccuracy( p, s );
	}
	default:
		return base;
	}
}

float NextSpread( const Profile &p, FireMode m, const State &s, const Movement &mv, const Sustained *su )
{
	float spread = NextSpreadBase( p, m, s, mv );
	if( su )
		spread += SustainedSpread( *su, s.sustained );	// P12u: in addition to the movement, jump, duck and settle terms
	return spread;
}

float ConsumeShot( const Profile &p, FireMode m, State &s, const Movement &mv, const Sustained *su )
{
	float spread = NextSpread( p, m, s, mv, su );
	if( su )
		NoteSustainedShot( *su, s );	// the shot used the accuracy before its own drop
	if( p.kind == ProfileKind::Pistol )
	{
		float accNext = NextAccuracy( p, s );
		s.accuracy = Quantize( accNext - p.window * p.rate );
		s.age = 0.0f;
	}
	else if( p.kind == ProfileKind::Settle )
	{
		s.age = 0.0f;	// P12g: the shot restarts the settle clock; accuracy and shots stay 0
	}
	else if( p.kind == ProfileKind::Shots || p.kind == ProfileKind::Rifle )
	{
		int k = EffectiveShots( p, s ) + 1;
		s.shots = k > p.shotsCap ? p.shotsCap : k;
		s.age = 0.0f;
	}
	return spread;
}

FireMode ModeForTrigger( const Profile &p, int triggerMode )
{
	// P12o-B: only the Rifle kind has a spread that depends on the firing mode; 2 = tf_trigger::kFullAuto (a literal: tf_accuracy stays free of tf_trigger)
	return ( p.kind == ProfileKind::Rifle && triggerMode == 2 ) ? FireMode::Secondary : FireMode::Primary;
}

const char *TierName( const Movement &mv )
{
	if( !mv.onGround )
		return "air";
	float k = SpeedBlend( mv.speed2D );
	if( k >= 1.0f )
		return "move";
	if( k > 0.0f )
		return "walk";
	return mv.ducking ? "duck" : "stand";
}

const char *TierNameFor( const Profile &p, const Movement &mv )
{
	if( !mv.onGround )
		return "air";
	float k = MoveBlend( p, mv.speed2D );
	if( k >= 1.0f )
		return "move";
	if( k > 0.0f )
		return "walk";
	return mv.ducking ? "duck" : "stand";
}

// ---- P15dg.1: one accuracy percentage per gun instance (see tf_accuracy.h) ----
namespace
{
// The human's final table (2027-01-03): the values live in the weapon headers (<W>_MAX_ACCURACY, _MIN_ACCURACY, _ACCURACY_DROP, _ACCURACY_RESTORE_TIME)
#define TF_ACC_ROW( id, W ) { id, { W##_MAX_ACCURACY, W##_MIN_ACCURACY, W##_ACCURACY_DROP, W##_ACCURACY_DROP, W##_ACCURACY_RESTORE_TIME } }
struct AccuracyEntry { int weaponId; WeaponAccuracy acc; };
constexpr AccuracyEntry kWeaponAccuracy[] = {
	TF_ACC_ROW( WEAPON_HKUSP, HKUSP ),
	TF_ACC_ROW( WEAPON_GLOCK18, GLOCK18 ),
	TF_ACC_ROW( WEAPON_BERETTAM9, BERETTAM9 ),
	TF_ACC_ROW( WEAPON_FIVESEVEN, FIVESEVEN ),
	TF_ACC_ROW( WEAPON_P228, P228 ),
	TF_ACC_ROW( WEAPON_DEAGLE, DEAGLE ),
	TF_ACC_ROW( WEAPON_COLTPYTHON, COLTPYTHON ),
	TF_ACC_ROW( WEAPON_MP5NAVY, MP5 ),
	TF_ACC_ROW( WEAPON_MP7, MP7 ),
	TF_ACC_ROW( WEAPON_UMP45, UMP45 ),
	TF_ACC_ROW( WEAPON_TMP, TMP ),
	TF_ACC_ROW( WEAPON_P90, P90 ),
	TF_ACC_ROW( WEAPON_MAC10, MAC10 ),
	TF_ACC_ROW( WEAPON_AUGA3, AUGA3 ),
	TF_ACC_ROW( WEAPON_M4A1, M4A1 ),
	TF_ACC_ROW( WEAPON_AK47, AK47 ),
	TF_ACC_ROW( WEAPON_GALIL, GALIL ),
	TF_ACC_ROW( WEAPON_SG552, SG552 ),
	{ WEAPON_FAMASG2, { FAMASG2_MAX_ACCURACY, FAMASG2_MIN_ACCURACY, FAMASG2_ACCURACY_DROP, FAMASG2_ACCURACY_BURST_DROP, FAMASG2_ACCURACY_RESTORE_TIME } },
	TF_ACC_ROW( WEAPON_AWP, AWP ),
	TF_ACC_ROW( WEAPON_SCOUT, SCOUT ),
	TF_ACC_ROW( WEAPON_AR10, AR10 ),
	TF_ACC_ROW( WEAPON_DRAGUNOV, DRAGUNOV ),
	TF_ACC_ROW( WEAPON_M3, M3 ),
	TF_ACC_ROW( WEAPON_XM1014, XM1014 ),
	TF_ACC_ROW( WEAPON_SERBU, SERBU ),
};
#undef TF_ACC_ROW

constexpr ShotgunPattern kShotgunPatterns[] = {
	{ WEAPON_M3, M3_CONE, { CrosshairGap::Range, M3_XHAIR_REST_RANGE, M3_XHAIR_SHOT_RANGE, M3_XHAIR_ANCHOR_GAP, M3_XHAIR_MAX_GAP } },
	{ WEAPON_XM1014, XM1014_CONE, { CrosshairGap::Range, XM1014_XHAIR_REST_RANGE, XM1014_XHAIR_SHOT_RANGE, XM1014_XHAIR_ANCHOR_GAP, XM1014_XHAIR_MAX_GAP } },
	{ WEAPON_SERBU, SERBU_CONE, { CrosshairGap::Range, SERBU_XHAIR_REST_RANGE, SERBU_XHAIR_SHOT_RANGE, SERBU_XHAIR_ANCHOR_GAP, SERBU_XHAIR_MAX_GAP } },
};

// the deficit the stance and the cap allow: at least the stance floor, at most cap - min (the value never sits below min)
float ClampDeficit( const WeaponAccuracy &w, const Optic &o, bool zoomed, float deficit, const Movement &mv )
{
	const float hi = Cap( w, o, zoomed ) - w.minAccuracy;
	float lo = DeficitFloor( mv );
	if( lo > hi )
		lo = hi;
	if( deficit < lo )
		deficit = lo;
	if( deficit > hi )
		deficit = hi;
	return deficit < 0.0f ? 0.0f : deficit;
}
}

WeaponAccuracy MakeWeaponAccuracy( float maxAccuracy, float minAccuracy, float drop, float restoreTime, float burstDrop )
{
	WeaponAccuracy w;
	w.maxAccuracy = Clampf( maxAccuracy, 0.0f, 100.0f );
	w.minAccuracy = Clampf( minAccuracy, 0.0f, w.maxAccuracy );
	w.drop = Clampf( drop, 0.0f, 100.0f );
	w.burstDrop = burstDrop < 0.0f ? w.drop : Clampf( burstDrop, 0.0f, 100.0f );
	w.restoreTime = restoreTime < 0.01f ? 0.01f : restoreTime;
	return w;
}

const WeaponAccuracy *AccuracyFor( int weaponId )
{
	for( const AccuracyEntry &e : kWeaponAccuracy )
		if( e.weaponId == weaponId )
			return &e.acc;
	return nullptr;
}

const ShotgunPattern *PatternFor( int weaponId )
{
	for( const ShotgunPattern &p : kShotgunPatterns )
		if( p.weaponId == weaponId )
			return &p;
	return nullptr;
}

float QuantizePercent( float points )
{
	return (float)( floor( (double)points * 100.0 + 0.5 ) / 100.0 );
}

float Cap( const WeaponAccuracy &w, const Optic &o, bool zoomed )
{
	const float c = w.maxAccuracy + ( zoomed ? o.maxBonus : 0.0f );
	return c > 100.0f ? 100.0f : c;
}

float DeficitFloor( const Movement &mv )
{
	return mv.ducking ? 0.0f : kStandingMargin;
}

float Current( const WeaponAccuracy &w, const Optic &o, bool zoomed, const AccuracyState &s, const Movement &mv )
{
	const float v = Cap( w, o, zoomed ) - ClampDeficit( w, o, zoomed, s.deficit, mv );
	return v < w.minAccuracy ? w.minAccuracy : v;
}

MoveClass ClassOf( const Movement &mv )
{
	if( !mv.onGround )
		return MoveClass::Air;
	if( mv.speed2D < kStillSpeed )
		return MoveClass::Still;
	return mv.speed2D <= tf_speed::kRunThreshold ? MoveClass::Walk : MoveClass::Run;
}

const char *MoveClassName( MoveClass c )
{
	switch( c )
	{
	case MoveClass::Still: return "still";
	case MoveClass::Walk: return "walk";
	case MoveClass::Run: return "run";
	default: return "air";
	}
}

float MovementPenalty( const Movement &mv )
{
	switch( ClassOf( mv ))
	{
	case MoveClass::Still: return 0.0f;
	case MoveClass::Walk: return kWalkPenalty;
	case MoveClass::Run: return kRunPenalty;
	default: return kAirPenalty;
	}
}

float ShotAccuracy( const WeaponAccuracy &w, const Optic &o, bool zoomed, const AccuracyState &s, const Movement &mv )
{
	const float v = Current( w, o, zoomed, s, mv ) - MovementPenalty( mv );
	return v < 0.0f ? 0.0f : v;
}

float SpreadForPercent( float percent )
{
	return kAccuracyRefSpread * ( 1.0f - Clampf( percent, 0.0f, 100.0f ) / 100.0f );
}

float NextShotSpread( const WeaponAccuracy &w, const Optic &o, bool zoomed, const AccuracyState &s, const Movement &mv )
{
	return SpreadForPercent( ShotAccuracy( w, o, zoomed, s, mv ));
}

int RecoilShots( const AccuracyState &s )
{
	const double over = (double)s.age - (double)kRecoilDecayDelay;
	const int decayed = over > 0.0 ? (int)floor( over / (double)kRecoilDecayStep ) : 0;
	const int k = s.shots - decayed;
	return k > 0 ? k : 0;
}

float ConsumeAccuracyShot( const WeaponAccuracy &w, const Optic &o, bool zoomed, bool burstMode, AccuracyState &s, const Movement &mv )
{
	const float spread = NextShotSpread( w, o, zoomed, s, mv );
	const float d = ClampDeficit( w, o, zoomed, s.deficit, mv );
	const float drop = ( burstMode ? w.burstDrop : w.drop ) * ( zoomed ? 1.0f - o.dropCut : 1.0f );
	s.deficit = QuantizePercent( ClampDeficit( w, o, zoomed, d + drop, mv ));	// the movement penalty never touches the stored value
	s.crouchIdle = 0.0f;
	const int k = RecoilShots( s ) + 1;
	s.shots = k > kRecoilShotsCap ? kRecoilShotsCap : k;
	s.age = 0.0f;
	return spread;
}

void AdvanceAccuracy( const WeaponAccuracy &w, const Optic &o, bool zoomed, AccuracyState &s, float dt, const Movement &mv, float readySeconds )
{
	if( dt <= 0.0f )
		return;
	if( mv.onGround && mv.ducking && mv.speed2D < kStillSpeed )
	{
		s.crouchIdle += dt;
		if( s.crouchIdle > kCrouchIdleCap )
			s.crouchIdle = kCrouchIdleCap;
	}
	else
		s.crouchIdle = 0.0f;
	s.age += dt;
	if( s.age > kAgeCap )
		s.age = kAgeCap;
	s.deficit = ClampDeficit( w, o, zoomed, s.deficit, mv );
	if( !mv.onGround || mv.speed2D >= kStillSpeed )
		return;	// moving or in the air: the restore pauses, it does not reset
	const float ready = Clampf( readySeconds, 0.0f, dt );
	const float fast = mv.ducking ? Clampf( s.crouchIdle - kCrouchIdleTime, 0.0f, ready ) : 0.0f;
	const float slow = ready - fast;
	const float floorDef = DeficitFloor( mv );
	if( slow > 0.0f && s.deficit > kStandingMargin )
	{
		const float v = s.deficit - slow / w.restoreTime;
		s.deficit = v < kStandingMargin ? kStandingMargin : v;
	}
	if( fast > 0.0f )
	{
		const float v = s.deficit - fast / ( w.restoreTime * kCrouchRecoveryFactor );
		s.deficit = v < floorDef ? floorDef : v;
	}
	s.deficit = ClampDeficit( w, o, zoomed, s.deficit, mv );
}

float ReadySeconds( float nextAttackAfterStep, float dt, bool burstRunning )
{
	if( burstRunning )
		return 0.0f;
	return Clampf( -nextAttackAfterStep, 0.0f, dt > 0.0f ? dt : 0.0f );
}

float RecoveredPercent( const WeaponAccuracy &w, const Optic &o, bool zoomed, const AccuracyState &s, const Movement &mv )
{
	const float cap = Cap( w, o, zoomed );
	const float best = cap - DeficitFloor( mv );	// the best value the stance reaches
	if( best <= w.minAccuracy )
		return 100.0f;
	return Clampf( 100.0f * ( Current( w, o, zoomed, s, mv ) - w.minAccuracy ) / ( best - w.minAccuracy ), 0.0f, 100.0f );
}

void MarkRested( AccuracyState &s )
{
	s.deficit = 0.0f;
	s.crouchIdle = 0.0f;
	s.shots = 0;
	s.age = kAgeCap;
}

}
