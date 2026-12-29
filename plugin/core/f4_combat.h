// Fallout 4's combat AI formulas (CombatAIFormulas, 1.10.163), ported line by line from the decomp. Pure code: no game, no globals.
// The same header is compiled into the plugin and into the offline proof (v2/proof/prove_combat.py), which runs each one
// beside Fallout 4's own function on the same inputs. The settings are Fallout 4's (f4_combat_settings.h, generated).
#pragma once
#include <float.h>
#include <math.h>
#include "f4_combat_settings.h"

namespace f4
{
// what a fighter's style gives (CSTY; TESCombatStyle +0x20 on)
struct CombatStyle
{
    float offensive, defensive, groupOffensive;                            // +0x20, +0x24, +0x28
    float avoidThreat, dodge, evade;                                       // +0x44, +0x48, +0x4C
    float circle, fallback, flankDistance, flankVariance;                  // +0x7C, +0x80, +0x84, +0xA4
    float strafe, adjustRange, crouch, wait, coverDistance;                // +0xA8, +0xAC, +0xB0, +0xB4, +0xBC
};
// the fighter and the gun in hand as the formulas see them
struct Fighter
{
    const CombatStyle* style;
    float group;           // CalcGroupOffensiveMult: 1, or style.groupOffensive to the power attackers - 1
    float closest;         // the nearest target's distance (CombatInventory's effective minimum), FLT_MAX with no controller
    float speed;           // moving, units/s
    int crippledAttack;    // crippled limbs that count for attacking (0 where the race has none)
    bool sighted, seated;
};
struct Gun
{
    float attackDelay, speed, fireSeconds, maxRange, shotsPerSecond;
    float recoilPerShot, recoilHipMult, minCone, sightedConeMult, explosionInnerRadius;
    int capacity, projectiles;
    bool aimModel, automatic, charging, continuous;  // continuous: a flame or beam projectile (flag 12)
};
// what the fighter's weapons reach (CombatInventory +0x1B0 on)
struct Reach
{
    float maximum;       // +0x1B0
    float currentMax;  // +0x1B4: the optimal range of the shorter of his two kinds of weapon (DetermineEquipment 0x141042A20)
    float optimalMax;    // +0x1B8
    float extents;       // +0x1BC, the fighter's own size and the target's
    float minimum;       // +0x1C0
    float limit;         // +0x1DC, how far it may fight from at all
};
struct Range
{
    float lo, hi;
};
typedef float (*RandomFn)(float lo, float hi);  // BSRandom::Float

inline float Max(float a, float b) { return a > b ? a : b; }
inline float Min(float a, float b) { return a < b ? a : b; }
// Interpolate 0x14123ba30, 0x14123ba50, 0x14123ba90, 0x14123bad0
inline float Lerp(float t, float a, float b) { return (b - a) * t + a; }
inline float Remap(float v, float inLo, float inHi, float outLo, float outHi)
{
    float t = (v - inLo) / (inHi - inLo);
    t = t > 1.f ? 1.f : t < 0.f ? 0.f : t;
    return (outHi - outLo) * t + outLo;
}
inline float Lerp3(float t, float lo, float mid, float hi) { return t > 0.f ? (hi - mid) * t + mid : (mid - lo) * (t + 1.f) + lo; }
inline float Remap3(float v, float a, float b, float c, float lo, float mid, float hi)
{
    return v > b ? Remap(v, b, c, mid, hi) : Remap(v, a, b, lo, mid);
}

struct CombatFormulas
{
    CombatSettings S;
    RandomFn Random;
    explicit CombatFormulas(RandomFn r) : Random(r) {}

    // CalcGroupOffensiveMult 0x14123b8e0: only against the player with more than one attacker, and not for one the player
    // looks at who also holds the place F4 reserved in front (`free`)
    float Group(const CombatStyle& c, int attackers, bool free) const
    {
        if (attackers <= 1 || !(c.groupOffensive < 1.f) || free)
            return 1.f;
        return powf(c.groupOffensive, (float)attackers - 1.f);
    }
    float Off(const Fighter& f) const { return f.style->offensive * Max(f.group, S.fCombatGroupOffensiveMultMin); }  // 0x14123b7b0
    float OffMinusDef(const Fighter& f) const { return Off(f) - f.style->defensive; }                               // 0x14123b800
    float DefMinusOff(const Fighter& f) const { return f.style->defensive - Off(f); }                               // 0x14123b870
    float RawOffMinusDef(const Fighter& f) const { return f.style->offensive - f.style->defensive; }                // 0x14123b730
    float RawDefMinusOff(const Fighter& f) const { return f.style->defensive - f.style->offensive; }                // 0x14123b770
    float RangedOff(const Fighter& f) const                                                                         // 0x14123f570
    {
        float o = Off(f);
        if (!(o < S.fCombatRangedTargetCloseOffsensiveMult))
            return o;
        return Lerp(Remap(f.closest, S.fCombatRangedTargetCloseDistanceMin, S.fCombatRangedTargetCloseDistanceMax, 1.f, 0.f), o,
                    S.fCombatRangedTargetCloseOffsensiveMult);
    }

    // ---- cover
    float CoverWaitTime(const Fighter& f) const  // 0x14123cd10
    {
        float t = Lerp3(DefMinusOff(f), S.fCombatCoverWaitTimeMin, S.fCombatCoverWaitTimeMid, S.fCombatCoverWaitTimeMax);
        return (Random(-S.fCombatCoverWaitTimeVariance, S.fCombatCoverWaitTimeVariance) + 1.f) * t;
    }
    float CoverAttackTime(const Fighter& f) const  // 0x14123cd80
    {
        float t = Lerp3(OffMinusDef(f), S.fCombatCoverAttackTimeMin, S.fCombatCoverAttackTimeMid, S.fCombatCoverAttackTimeMax);
        return (Random(-S.fCombatCoverAttackTimeVariance, S.fCombatCoverAttackTimeVariance) + 1.f) * t;
    }
    // the share of health taken in the last burst of hits (CombatState::GetContinuousDamageTaken / health)
    float CoverAttackStopChance(const Fighter& f, float share) const  // 0x14123cdf0
    {
        float at = Lerp(f.style->defensive, S.fCombatCoverAttackStopHealthPercentageMax, S.fCombatCoverAttackStopHealthPercentageMin);
        return share > at ? Remap(share, at, S.fCombatCoverAttackStopHealthPercentageMax, S.fCombatCoverAttackStopChanceMin,
                                  S.fCombatCoverAttackStopChanceMax)
                          : 0.f;
    }
    float CoverBlindFireChance(const Fighter& f, float sinceHit) const  // 0x14123cea0
    {
        float c = Lerp3(RawDefMinusOff(f), S.fCombatCoverBlindFireChanceMin, S.fCombatCoverBlindFireChanceMid, S.fCombatCoverBlindFireChanceMax);
        return sinceHit < S.fCombatCoverBlindFireChanceBonusLastAttackedTime ? c * S.fCombatCoverBlindFireChanceBonusMult : c;
    }
    float CoverBlindFireTime() const { return Random(S.fCombatCoverBlindFireTimeMin, S.fCombatCoverBlindFireTimeMax); }  // 0x14123cf10
    float CoverChangeStanceChance() const { return S.fCombatCoverChangeStanceChance; }                                   // 0x14123cf30
    float CoverChangePositionChance() const { return S.fCombatCoverChangePositionChance; }                               // 0x14123cf40
    float CoverChangeCoverChance() const { return S.fCombatCoverChangeCoverChance; }                                     // 0x14123cfb0
    float CoverAdvanceChance(const Fighter& f) const                                                                     // 0x14123cf50
    {
        return Lerp3(RawOffMinusDef(f), S.fCombatCoverAdvanceChanceMin, S.fCombatCoverAdvanceChanceMid, S.fCombatCoverAdvanceChanceMax);
    }
    float CoverFlankChance(const Fighter& f) const  // 0x14123cf80
    {
        return Lerp3(RawOffMinusDef(f), S.fCombatCoverFlankChanceMin, S.fCombatCoverFlankChanceMid, S.fCombatCoverFlankChanceMax);
    }
    float CoverPairedRushChance(const Fighter& f) const  // 0x14123cfc0
    {
        return Lerp3(RawOffMinusDef(f), S.fCombatCoverPairedRushChanceMin, S.fCombatCoverPairedRushChanceMid, S.fCombatCoverPairedRushChanceMax);
    }
    float CoverSearchDistance(const Fighter& f) const  // 0x14123ccd0 (F4 gives none for a style of 0)
    {
        return f.style->coverDistance > 0.f ? Lerp(f.style->coverDistance, S.fCombatCoverSearchDistanceMin, S.fCombatCoverSearchDistanceMax) : 0.f;
    }
    float ReloadBehindCoverChance(const Fighter& f) const  // 0x141240610
    {
        return Lerp3(DefMinusOff(f), S.fCombatRangedGunReloadBehindCoverChanceMin, S.fCombatRangedGunReloadBehindCoverChanceMid,
                     S.fCombatRangedGunReloadBehindCoverChanceMax);
    }

    // ---- shooting
    float GunRecoil(const Fighter& f, const Gun& g) const  // 0x1412402a0
    {
        if (!g.aimModel || f.seated)
            return 0.f;
        float crip = f.crippledAttack > 1 ? S.fAimModelRecoilMaxDegMultipleCrippledLimbMult
                                          : f.crippledAttack ? S.fAimModelRecoilMaxDegSingleCrippledLimbMult : 1.f;
        return (f.sighted ? 1.f : g.recoilHipMult) * (crip * g.recoilPerShot) * (g.automatic ? g.shotsPerSecond : 1.f);
    }
    float GunAttackChance(const Fighter& f) const { return Lerp(RangedOff(f), S.fCombatRangedGunAttackChanceMin, S.fCombatRangedGunAttackChanceMax); }  // 0x14123f760
    float Crippled(int n, float oneLo, float oneHi, float manyLo, float manyHi) const
    {
        return n > 1 ? Random(manyLo, manyHi) : n ? Random(oneLo, oneHi) : 0.f;
    }
    float Moving(float speed, float lo, float hi) const
    {
        if (!(speed >= S.fCombatRangedGunMovementSpeedThreshold))
            return 0.f;
        return Random(lo, Remap(speed, S.fCombatRangedGunMovementSpeedMin, S.fCombatRangedGunMovementSpeedMax, lo, hi));
    }
    // between two single shots: 0x14123f790, and while keeping someone's head down 0x14123f980
    float GunFireWaitTime(const Fighter& f, const Gun& g, bool suppressing) const
    {
        float t = Max(g.attackDelay / g.speed - g.fireSeconds / g.speed, 0.f);
        float most = suppressing ? Lerp(RangedOff(f), S.fCombatRangedGunSuppressionFireWaitTimeMax, S.fCombatRangedGunSuppressionFireWaitTimeMin)
                                 : Lerp(RangedOff(f), S.fCombatRangedGunFireWaitTimeMax, S.fCombatRangedGunFireWaitTimeMin);
        most = Random(0.f, most);
        t += Random(0.f, most);
        t += Remap(GunRecoil(f, g), S.fCombatRangedGunSemiAutoRecoilMin, S.fCombatRangedGunSemiAutoRecoilMax,
                   suppressing ? S.fCombatRangedGunSuppressionFireWaitRecoilTimeMin : S.fCombatRangedGunFireWaitRecoilTimeMin,
                   suppressing ? S.fCombatRangedGunSuppressionFireWaitRecoilTimeMax : S.fCombatRangedGunFireWaitRecoilTimeMax);
        t += Crippled(f.crippledAttack, S.fCombatRangedGunFireWaitCrippledSingleTimeMin, S.fCombatRangedGunFireWaitCrippledSingleTimeMax,
                      S.fCombatRangedGunFireWaitCrippledMultipleTimeMin, S.fCombatRangedGunFireWaitCrippledMultipleTimeMax);
        return (Moving(f.speed, S.fCombatRangedGunFireWaitMovementSpeedMultMin, S.fCombatRangedGunFireWaitMovementSpeedMultMax) + 1.f) * t;
    }
    // how long an automatic is held down: 0x14123fb70, and suppressing 0x14123fdf0
    float GunBurstFireTime(const Fighter& f, const Gun& g, float distance2, bool suppressing) const
    {
        float recoil = GunRecoil(f, g), t;
        if (recoil > 0.f && !g.continuous)
            t = suppressing ? Remap3(recoil, S.fCombatRangedGunAutomaticRecoilMin, S.fCombatRangedGunAutomaticRecoilMid,
                                     S.fCombatRangedGunAutomaticRecoilMax, S.fCombatRangedGunSuppressionBurstFireTimeMax,
                                     S.fCombatRangedGunSuppressionBurstFireTimeMid, S.fCombatRangedGunSuppressionBurstFireTimeMin)
                            : Remap3(recoil, S.fCombatRangedGunAutomaticRecoilMin, S.fCombatRangedGunAutomaticRecoilMid,
                                     S.fCombatRangedGunAutomaticRecoilMax, S.fCombatRangedGunBurstFireTimeMax, S.fCombatRangedGunBurstFireTimeMid,
                                     S.fCombatRangedGunBurstFireTimeMin);
        else
            t = suppressing ? Random(S.fCombatRangedGunSuppressionBurstFireTimeContinuousMin, S.fCombatRangedGunSuppressionBurstFireTimeContinuousMax)
                            : S.fCombatRangedGunBurstFireTimeContinuous;
        t += g.charging ? S.fCombatRangedGunChargeFireTimeMult * g.fireSeconds : 0.f;
        float nearD = Max(g.maxRange * S.fCombatRangedGunBurstFireTimeMinDistanceMult, S.fCombatRangedGunBurstFireTimeMinDistance);
        float farD = Min(g.maxRange * S.fCombatRangedGunBurstFireTimeMaxDistanceMult, S.fCombatRangedGunBurstFireTimeMaxDistance);
        float dm = suppressing ? S.fCombatRangedGunSuppressionBurstFireTimeDistanceMult : S.fCombatRangedGunBurstFireTimeDistanceMult;
        float dist = Remap(distance2, nearD * nearD, farD * farD, dm, -dm);
        float crip = Crippled(f.crippledAttack, S.fCombatRangedGunBurstFireCrippledSingleMultMin, S.fCombatRangedGunBurstFireCrippledSingleMultMax,
                              S.fCombatRangedGunBurstFireCrippledMultipleMultMin, S.fCombatRangedGunBurstFireCrippledMultipleMultMax);
        float var = suppressing ? S.fCombatRangedGunSuppressionBurstFireTimeVarianceMult : S.fCombatRangedGunBurstFireTimeVarianceMult;
        return (dist + 1.f + Random(-var, var) + crip) * t;
    }
    float GunCooldownTime(const Fighter& f, const Gun& g) const  // 0x141240070, after a burst
    {
        float most = Random(0.f, Lerp(RangedOff(f), S.fCombatRangedGunCooldownTimeMax, S.fCombatRangedGunCooldownTimeMin));
        float t = Random(0.f, most);
        t = (g.charging ? S.fCombatRangedGunChargeCooldownTimeMult * g.fireSeconds : 0.f) + t;
        // F4 passes the longest time for no recoil and the shortest for the most
        t += Remap3(GunRecoil(f, g), S.fCombatRangedGunAutomaticRecoilMin, S.fCombatRangedGunAutomaticRecoilMid, S.fCombatRangedGunAutomaticRecoilMax,
                    S.fCombatRangedGunCooldownRecoilTimeMax, S.fCombatRangedGunCooldownRecoilTimeMid, S.fCombatRangedGunCooldownRecoilTimeMin);
        t += Crippled(f.crippledAttack, S.fCombatRangedGunCooldownCrippledSingleTimeMin, S.fCombatRangedGunCooldownCrippledSingleTimeMax,
                      S.fCombatRangedGunCooldownCrippledMultipleTimeMin, S.fCombatRangedGunCooldownCrippledMultipleTimeMax);
        float move = Moving(f.speed, S.fCombatRangedGunCooldownMovementSpeedMultMin, S.fCombatRangedGunCooldownMovementSpeedMultMax);
        return (Random(-S.fCombatRangedGunCooldownTimeVarianceMult, S.fCombatRangedGunCooldownTimeVarianceMult) + 1.f + move) * t;
    }
    // how long the rounds left will last: 0x1412406a0 (one for a gun that takes them one at a time; no charge-up time)
    float TimeUntilReload(const Fighter& f, const Gun& g, int rounds) const
    {
        if (!g.capacity)
            return FLT_MAX;
        float recoil = GunRecoil(f, g);
        if (g.automatic)
        {
            float burst = Remap3(recoil, S.fCombatRangedGunAutomaticRecoilMin, S.fCombatRangedGunAutomaticRecoilMid, S.fCombatRangedGunAutomaticRecoilMax,
                                 S.fCombatRangedGunBurstFireTimeMax, S.fCombatRangedGunBurstFireTimeMid, S.fCombatRangedGunBurstFireTimeMin);
            float cool = Lerp(RangedOff(f), S.fCombatRangedGunCooldownTimeMax, S.fCombatRangedGunCooldownTimeMin) * .25f;
            float more = Remap3(recoil, S.fCombatRangedGunAutomaticRecoilMin, S.fCombatRangedGunAutomaticRecoilMid, S.fCombatRangedGunAutomaticRecoilMax,
                                S.fCombatRangedGunCooldownRecoilTimeMax, S.fCombatRangedGunCooldownRecoilTimeMid, S.fCombatRangedGunCooldownRecoilTimeMin);
            return rounds / (g.shotsPerSecond * burst) * (more + cool + burst);
        }
        float shot = Max(g.attackDelay / g.speed, S.fCombatRangedGunShotTime);
        float wait = Lerp(RangedOff(f), S.fCombatRangedGunFireWaitTimeMax, S.fCombatRangedGunFireWaitTimeMin);
        float more = Remap(recoil, S.fCombatRangedGunSemiAutoRecoilMin, S.fCombatRangedGunSemiAutoRecoilMax, S.fCombatRangedGunFireWaitRecoilTimeMin,
                           S.fCombatRangedGunFireWaitRecoilTimeMax);
        return (more + (wait * .25f + shot)) * rounds;
    }
    // how far off a target of that size (half its smaller side) can be hit: 0x1412403e0; size 0: no target
    float GunAccurateRange(const Gun& g, float halfSize) const
    {
        float r = FLT_MAX;
        if (g.aimModel)
        {
            float size = (halfSize > 0.f ? halfSize : S.fCombatRangedGunAccuracyTargetDefaultSize) +
                         S.fCombatRangedGunAccuracyExplosionRadiusMult * g.explosionInnerRadius;
            float cone = Max(g.sightedConeMult * g.minCone, S.fCombatRangedGunAccuracyMinFireConeSize);
            r = size / (cone * 0.261799395f * S.fCombatRangedGunAccuracyMinAccuracy);
            if (g.automatic && (float)g.capacity > S.fCombatRangedGunAccuracyRoFCapacityThreshold &&
                g.shotsPerSecond > S.fCombatRangedGunAccuracyRoFThreshold)
                r *= S.fCombatRangedGunAccuracyRoFMult;
            else if (g.projectiles > 1)
                r *= S.fCombatRangedGunAccuracyMultipleProjectileMult;
        }
        return Max(r, S.fCombatRangedGunAccuracyMinRange);
    }
    float ThrowChance(const Fighter& f) const { return Lerp(Off(f), S.fCombatRangedThrowChanceMin, S.fCombatRangedThrowChanceMax); }                 // 0x1412409d0
    float GrenadeChance(const Fighter& f) const { return Lerp(Off(f), S.fCombatRangedGrenadeThrowChanceMin, S.fCombatRangedGrenadeThrowChanceMax); }  // 0x141240a00

    // ---- how far to fight from; `above`: how much higher the target is
    Range ActiveOptimalRange(const Fighter& f, const Reach& r, float above) const  // 0x1412416b0
    {
        float low = Lerp3(RawOffMinusDef(f), S.fCombatOptimalActiveMinimumRangeMin, S.fCombatOptimalActiveMinimumRangeMid,
                          S.fCombatOptimalActiveMinimumRangeMax);
        low = Max(low, Max(S.fCombatOptimalActiveRangeActorOffset + r.extents, r.minimum));
        low = Max(low, above * S.fCombatActiveOptimalRangeTargetHeightMult);
        low = Min(low, Max(r.maximum - S.fCombatActiveOptimalRangeMaxRangeOffset, r.minimum));
        float high = Min(S.fCombatOptimalActiveMaxRangeOffset + r.optimalMax, S.fCombatOptimalActiveMaxRangeMax);
        low = Min(Max(r.currentMax - S.fCombatOptimalActiveMinRangeOffset - low, 0.f) * S.fCombatOptimalActiveMinRangeMult + low, high);
        high = Min(high, Min(r.maximum, r.limit));
        Range o = {Min(low, high), high};
        return o;
    }
    Range OptimalRange(const Fighter& f, const Reach& r, float above) const  // 0x141241570
    {
        Range o = ActiveOptimalRange(f, r, above);
        float span = o.hi - o.lo, d = RawOffMinusDef(f);
        float lo = Lerp3(d, S.fCombatOptimalMinRangeOffsetMultMin, S.fCombatOptimalMinRangeOffsetMultMid, S.fCombatOptimalMinRangeOffsetMultMax);
        float hi = Lerp3(d, S.fCombatOptimalMaxRangeOffsetMultMin, S.fCombatOptimalMaxRangeOffsetMultMid, S.fCombatOptimalMaxRangeOffsetMultMax);
        hi = Max(o.hi - Max(hi * span, S.fCombatOptimalMaxRangeOffsetMin), o.lo);
        lo = Min(Max(lo * span, S.fCombatOptimalMinRangeOffsetMin) + o.lo, hi);
        hi = Min(hi, Min(r.maximum, r.limit));
        o.lo = Min(lo, hi);
        o.hi = hi;
        return o;
    }
    Range CoverRange(const Fighter& f, const Reach& r, float above) const  // 0x14123cb40, looking for cover
    {
        Range o = ActiveOptimalRange(f, r, above);
        o.hi = Min(Max(S.fCombatCoverRangeMultMax * o.hi + S.fCombatCoverRangeOffsetMax, 0.f), Min(r.maximum, r.limit));
        o.lo = Min(Max(S.fCombatCoverRangeMultMin * o.lo + S.fCombatCoverRangeOffsetMin, S.fCombatCoverMinimumRange), o.hi);
        return o;
    }
    Range ActiveCoverRange(const Fighter& f, const Reach& r, float above) const  // 0x14123cc10, staying in it
    {
        Range o = ActiveOptimalRange(f, r, above);
        o.hi = Min(Max(S.fCombatCoverActiveRangeMultMax * o.hi + S.fCombatCoverActiveRangeOffsetMax, 0.f), r.maximum);
        o.lo = Min(Max(S.fCombatCoverActiveRangeMultMin * o.lo + S.fCombatCoverActiveRangeOffsetMin, S.fCombatCoverMinimumActiveRange), o.hi);
        return o;
    }

    // ---- moving about
    float MovementWaitTime(const Fighter& f) const  // 0x141241270
    {
        return Random(Lerp(f.style->wait, S.fCombatRangedMovementMinWaitTimeMin, S.fCombatRangedMovementMinWaitTimeMax),
                      Lerp(f.style->wait, S.fCombatRangedMovementMaxWaitTimeMin, S.fCombatRangedMovementMaxWaitTimeMax));
    }
    float StrafeDistance(float radius) const  // 0x1412412e0
    {
        return Max(Random(S.fCombatStrafeDistanceMin, S.fCombatStrafeDistanceMax), radius * S.fCombatStrafeMinDistanceRadiusMult);
    }
    float StrafeChance(const Fighter& f, bool targetAims) const  // 0x141241340 (its test that the gun can turn that far is the caller's)
    {
        return Lerp(f.style->strafe, S.fCombatStrafeChanceMin, S.fCombatStrafeChanceMax) + (targetAims ? S.fCombatStrafeChanceTargetAimBonus : 0.f);
    }
    float StrafeDelayTime(const Fighter& f) const { return Lerp(f.style->strafe, S.fCombatStrafeDelayTimeMax, S.fCombatStrafeDelayTimeMin); }                // 0x141241430
    float AdjustRangeChance(const Fighter& f) const { return Lerp(f.style->adjustRange, S.fCombatAdjustRangeChanceMin, S.fCombatAdjustRangeChanceMax); }      // 0x141241460
    float AdjustRangeDelayTime(const Fighter& f) const { return Lerp(f.style->adjustRange, S.fCombatAdjustRangeDelayTimeMax, S.fCombatAdjustRangeDelayTimeMin); }  // 0x141241490
    float CrouchChance(const Fighter& f, bool sneaking) const  // 0x1412414c0
    {
        return (sneaking ? S.fCombatCrouchSneakBonus : 1.f) * Lerp(f.style->crouch, S.fCombatCrouchChanceMin, S.fCombatCrouchChanceMax);
    }
    float CrouchTime(const Fighter& f) const  // 0x141241530
    {
        return Random(S.fCombatCrouchTimeMin, Lerp(f.style->crouch, S.fCombatCrouchTimeMin, S.fCombatCrouchTimeMax));
    }
    float FallbackChance(const Fighter& f) const { return Lerp(f.style->fallback, S.fCombatFallbackChanceMin, S.fCombatFallbackChanceMax); }  // 0x14123c1f0
    float FallbackDistance(const Fighter& f, float radius) const  // 0x14123c220
    {
        return Max(Lerp(f.style->fallback, S.fCombatFallbackDistanceMin, S.fCombatFallbackDistanceMax), radius * 2.f);
    }
    float FallbackWaitTime(const Fighter& f) const { return Lerp(f.style->fallback, S.fCombatFallbackWaitTimeMin, S.fCombatFallbackWaitTimeMax); }  // 0x14123c280
    float CircleChance(const Fighter& f) const { return Lerp(f.style->circle, S.fCombatCircleChanceMin, S.fCombatCircleChanceMax); }                // 0x14123c2b0
    float FlankDistance(const Fighter& f) const  // 0x14123c440
    {
        float a = Lerp(f.style->flankDistance, S.fCombatFlankingDistanceMin, S.fCombatFlankingDistanceMax);
        float v = Lerp(f.style->flankVariance, S.fCombatFlankingVarianceMin, S.fCombatFlankingVarianceMax);
        return (Random(-v, v) + 1.f) * a;
    }
    float FindAttackLocationDistance(const Fighter& f) const  // 0x141241860
    {
        return Lerp3(RawOffMinusDef(f), S.fCombatFindAttackLocationSearchDistanceMin, S.fCombatFindAttackLocationSearchDistanceMid,
                     S.fCombatFindAttackLocationSearchDistanceMax);
    }
    // ---- threats
    float AvoidThreatChance(const Fighter& f) const { return Lerp(f.style->avoidThreat, S.fCombatAvoidThreatChanceMin, S.fCombatAvoidThreatChanceMax); }  // 0x14123f0e0
    float DodgeChance(const Fighter& f) const { return Lerp(f.style->dodge, S.fCombatDodgeChanceMin, S.fCombatDodgeChanceMax); }                          // 0x14123f110
    float EvadeChance(const Fighter& f) const { return Lerp(f.style->evade, S.fCombatEvadeChanceMin, S.fCombatEvadeChanceMax); }                          // 0x14123f140
};
}  // namespace f4
