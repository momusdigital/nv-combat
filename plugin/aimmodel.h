// Fallout 4's aim model (1.10.163), ported from the F4 decomp for NV Combat (PLAN.md P1, P2).
//
// Each function names the F4 function it follows. The game's own decisions (what the player is doing) come in through
// AimInputs, which the New Vegas side fills; where New Vegas has no exact counterpart the filler carries APPROX(id)
// and a row in v2/STANDINS.md. Values the F4 functions read from game settings are in AimSettings with the
// defaults the F4 exe and Fallout4.esm give (phase0/RESULTS.md).
#pragma once
#include <cmath>
#include <cstdint>

namespace f4
{
const float kDegToRad = 0.01745329238f;  // DAT_14374d9fc

struct NiPoint2
{
    float x = 0, y = 0;  // the aim model's offsets: x yaw, y pitch (radians)
};

// BSSpring::SpringState<NiPoint2> and its Simulate (0x14082ca70): a critically damped spring of stiffness k.
struct Spring
{
    NiPoint2 pos, vel;
    float k = 0;
    void Simulate(float dt, const NiPoint2& target)
    {
        const float omega = sqrtf(k);
        const float dx = pos.x - target.x, dy = pos.y - target.y;
        const float decay = expf(-(omega * dt));
        const float ox = (dx + (vel.x + dx * omega) * dt) * decay;
        const float oy = (dy + (vel.y + dy * omega) * dt) * decay;
        vel.x = (vel.x - (vel.x * omega + dx * k) * dt) * decay;
        vel.y = (vel.y - (vel.y * omega + dy * k) * dt) * decay;
        pos.x = target.x + ox;
        pos.y = target.y + oy;
    }
};

// BGSAimModel::Data (0x40 bytes, the order of the decompiled AimModel::Update's reads).
struct AimData
{
    float coneMinDeg, coneMaxDeg, coneIncreasePerShot, coneDecreasePerSec;
    uint32_t coneDecreaseDelayMs;
    float coneSneakMult, recoilDiminishSpringForce, recoilDiminishSightsMult, recoilMaxDegPerShot,
        recoilMinDegPerShot, recoilHipMult;
    uint32_t recoilRunawayShots;
    float recoilArcDeg, recoilArcRotateDeg, coneSightsMult, baseStability;
};

// Game settings the aim model reads (F4 exe defaults; the crippled-limb ones from Fallout4.esm's GMSTs).
struct AimSettings
{
    float recoilSpringForce = 3000.f;          // fAimModelRecoilSpringForce
    uint32_t continuousShotBreakMs = 200;      // uAimModelContinuousShotBreakMs
    uint32_t recoilDecreaseDelayMs = 200;      // uAimModelRecoilDecreaseDelayMs
    float movementSightsConeMult = 0.f;        // fAimModelPlayerMovementIronSightsConeMult
    float recoilRunawayExp = 3.f;              // fAimModelRecoilRunawayExp
    float recoilMaxYawDeg = 5.f;               // fAimModelRecoilMaxYawDeg
    float player3rdSightsConeMultMin = 0.2f;   // fAimModelPlayer3rdSightsConeMultMin
    float coneAngleLimitMax = 30.f;            // fAimModelFireConeAngleLimitMax
    float coneAngleLimitMin = 20.f;            // fAimModelFireConeAngleLimitMin
    // fAimModel...{Single,Multiple}CrippledLimbMult
    float arcLimb1 = 1.0f, arcLimb2 = 1.5f, recoilMinLimb1 = 1.5f, recoilMinLimb2 = 2.0f, recoilMaxLimb1 = 1.5f,
          recoilMaxLimb2 = 2.0f, coneMinLimb1 = 1.5f, coneMinLimb2 = 3.0f, coneMaxLimb1 = 1.5f, coneMaxLimb2 = 3.0f,
          sightsLimb1 = 1.0f, sightsLimb2 = 1.0f;
    // fAimModelCone{Min,Max}{Single,Multiple}CrippledLimbMult (min and max alike), fAimModelConePerceptionCrippledLimbMult
    float coneLimb1 = 1.5f, coneLimb2 = 3.0f, conePerception = 1.5f;
    bool crippledCone = true;  // bAimModelCrippledLimbsAffectPlayer: 1 in the exe, no override
};

// What the actor is doing this frame (F4 reads these from the actor; the New Vegas side fills them).
struct AimInputs
{
    bool sighted = false;      // gun state Sighted (6) or FireSighted (8)
    bool sneaking = false;     // stance flags >> 11 == 1
    bool sprinting = false;    // IMovementState::DoGetSprinting
    bool thirdPerson = false;  // the camera's state id >= 8 and not the "always 1st person sights" flag
    float moveNorm = 0.f;      // IMovementState::NormalizeSpeed(GetMovementSpeed())
    unsigned crippledLimbs = 0;
    bool crippledHead = false;
};

inline float LimbMult(unsigned limbs, float one, float many) { return limbs > 1 ? many : limbs ? one : 1.0f; }

// AimModel (0xa0 bytes in F4), for the player only.
struct AimModel
{
    AimData d{};
    Spring recoilSpring, diminishSpring;  // RecoilSpring 0x40, RecoilDiminishSpring 0x54
    NiPoint2 target, current, prev;       // TargetRecoilRad 0x68, CurrentRecoilRad 0x70, PrevRecoilRad 0x78
    float cone = 0.f;                     // fFireConeSize 0x90, 0..1 between the min and max cone
    float sinceShotMs = 0.f;              // fLastShotDeltaMs 0x94
    unsigned shots = 0;                   // uiContinuousShots 0x98

    void Reset(const AimData& data)
    {
        *this = AimModel();
        d = data;
    }

    // AimModel::Update (0x1408422f0)
    void Update(float dt, const AimInputs& in, const AimSettings& s)
    {
        sinceShotMs += dt * 1000.0f;
        if (sinceShotMs > (float)d.coneDecreaseDelayMs)
        {
            float c = cone - dt * d.coneDecreasePerSec;
            cone = c < 0.0f ? 0.0f : c;
        }
        float move;
        if (in.sprinting)
            move = 1.0f;
        else
        {
            move = in.moveNorm * 0.5f;
            move = move > 1.0f ? 1.0f : move < 0.0f ? 0.0f : move;
        }
        if (in.sighted)  // the player: in sights the movement cone is scaled (by 0 by default)
            move *= s.movementSightsConeMult;
        cone = move > cone ? move : cone;
        if (sinceShotMs > (float)s.continuousShotBreakMs)
            shots = 0;
        if (sinceShotMs > (float)s.recoilDecreaseDelayMs)
        {
            float sightsMult = in.sighted ? d.recoilDiminishSightsMult : 1.0f;
            diminishSpring.k = d.recoilDiminishSpringForce * sightsMult;
            diminishSpring.pos = target;
            diminishSpring.Simulate(dt, NiPoint2());  // DAT_145c08fd8: the zero point
            target = diminishSpring.pos;
        }
        recoilSpring.k = s.recoilSpringForce;
        recoilSpring.pos = current;
        recoilSpring.Simulate(dt, target);
        current = recoilSpring.pos;
    }

    // AimModel::ApplyShotRecoil (0x1408429a0). randRange: BSRandom::Float(lo, hi) (0x141b12e50), a uniform draw.
    template <class Rand>
    void ApplyShotRecoil(const AimInputs& in, const AimSettings& s, Rand randRange)
    {
        sinceShotMs = 0.0f;
        unsigned limbs = in.crippledLimbs;
        float arc = LimbMult(limbs, s.arcLimb1, s.arcLimb2) * d.recoilArcDeg;
        float low = LimbMult(limbs, s.recoilMinLimb1, s.recoilMinLimb2) * d.recoilMinDegPerShot;
        float high = LimbMult(limbs, s.recoilMaxLimb1, s.recoilMaxLimb2) * d.recoilMaxDegPerShot;
        float angle = randRange(-0.5f * kDegToRad * arc, 0.5f * kDegToRad * arc) + d.recoilArcRotateDeg * kDegToRad;
        float ix = sinf(angle), iy = cosf(angle);
        float ratio = 1.0f - (high > 0 ? low / high : 1.0f);
        float t = d.recoilRunawayShots ? float(shots) / float(d.recoilRunawayShots) : 1.0f;
        float ramp = powf(t, s.recoilRunawayExp);
        ramp = ramp > 1.0f ? 1.0f : ramp >= 0.0f ? ramp : 0.0f;
        float amount = low + ratio * high * ramp;
        if (!in.sighted)
            amount *= d.recoilHipMult;
        NiPoint2 o = target;
        float rad = amount * kDegToRad;
        o.x += ix * rad;
        o.y += iy * rad;
        float limit = s.recoilMaxYawDeg * kDegToRad;
        o.x = o.x > limit ? limit : o.x >= 0.0f ? o.x : 0.0f;
        target = o;
        float c = d.coneIncreasePerShot + cone;
        cone = c > 1.0f ? 1.0f : c;
        ++shots;
    }

    // AimModel::GetFireConeRadiusExtents (0x140842c40), the player's branch: radians. Perks (the process's cone
    // adjustment, 0x140843920) are left to New Vegas's own spread perk entry, which still runs after the cone.
    void ConeExtents(const AimInputs& in, const AimSettings& s, float& maxRad, float& minRad) const
    {
        float stance = in.sneaking ? d.coneSneakMult : 1.0f;
        float sights = 1.0f;
        if (in.sighted)
        {
            sights = d.coneSightsMult;
            if (in.thirdPerson)
                sights = sights > s.player3rdSightsConeMultMin ? sights : s.player3rdSightsConeMultMin;
            sights *= LimbMult(in.crippledLimbs, s.sightsLimb1, s.sightsLimb2);
        }
        // crippled arms widen the player's cone too, a crippled head adds to that (0x14374dab8 reads 1)
        float limb = 1.0f;
        if (s.crippledCone)
        {
            limb = LimbMult(in.crippledLimbs, s.coneLimb1, s.coneLimb2);
            if (in.crippledHead)
                limb += s.conePerception;
        }
        float scale = 0.5f * stance * sights * limb;
        float hi = scale * d.coneMaxDeg;
        if (hi >= s.coneAngleLimitMax)
            hi = s.coneAngleLimitMax;
        maxRad = hi * kDegToRad;
        float lo = scale * d.coneMinDeg;
        if (lo >= s.coneAngleLimitMin)
            lo = s.coneAngleLimitMin;
        minRad = lo * kDegToRad;
    }

    // AimModel::GetFireConeRadius (0x140842f40): radians
    float ConeRadius(const AimInputs& in, const AimSettings& s) const
    {
        float hi = 0, lo = 0;
        ConeExtents(in, s, hi, lo);
        return (hi - lo) * cone + lo;
    }
};
}  // namespace f4
