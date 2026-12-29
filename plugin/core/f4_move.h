// Fallout 4's player movement math, ported line by line from the decomp (1.10.163). Pure code: no game, no globals, so
// the same header is compiled into the plugin and into the offline proof (v2/proof/prove_move.py), which runs it beside
// Fallout 4's own functions on the same inputs.
#pragma once
#include <math.h>

namespace f4
{
// BGSMovementType's speeds (MOVT SPED): rows left, right, forward, back; columns standing, walk, run, sprint
struct MaxSpeeds
{
    float s[4][4];
};
enum { kLeft = 0, kRight = 1, kForward = 2, kBack = 3, kWalk = 1, kRun = 2, kSprint = 3 };

// MovementUtils::DenormalizeSpeed 0x1424eb130: 0..1 is up to the walk, 1..2 from the walk to the run (forward's)
inline float DenormalizeSpeed(float n, const MaxSpeeds& m, bool sprinting)
{
    if (sprinting && n >= 1.99000001f)
        return m.s[kForward][kSprint];
    if (n <= 1.f)
        return n * m.s[kForward][kWalk];
    if (n <= 2.f)
        return (2.f - n) * m.s[kForward][kWalk] + (n - 1.f) * m.s[kForward][kRun];
    return (n - 1.f) * m.s[kForward][kRun];
}

// MovementUtils::ComputeCurrentSpeedForDirection 0x1424ea3d0: the speed in a direction (x right, y forward, unit)
inline float SpeedForDirection(float x, float y, float speed, const MaxSpeeds& m)
{
    float ax = fabsf(x), ay = fabsf(y);
    if (!(ax + ay > 0.f))
        return 0.f;
    float walk = m.s[kForward][kWalk], run = m.s[kForward][kRun], n;
    if (speed <= walk)
        n = walk > 0.f ? speed / walk : 0.f;
    else if (speed >= run)
        n = run > 0.f ? speed / run + 1.f : 0.f;
    else
        n = run - walk > 0.f ? (speed - walk) / (run - walk) + 1.f : walk;
    const float* rx = m.s[x >= 0.f ? kRight : kLeft];
    const float* ry = m.s[y < 0.f ? kBack : kForward];
    float sx, sy;
    if (n <= 1.f)
        sx = n * rx[kWalk], sy = n * ry[kWalk];
    else if (n <= 2.f)
        sx = (2.f - n) * rx[kWalk] + (n - 1.f) * rx[kRun], sy = (2.f - n) * ry[kWalk] + (n - 1.f) * ry[kRun];
    else
        sx = (n - 1.f) * rx[kRun], sy = (n - 1.f) * ry[kRun];
    sx *= ax;
    sy *= ay;
    return sqrtf(sx * sx + sy * sy);
}

// PlayerCharacter::DampenInput 0x140ec1b40: the two rates, from the race's base movement type's forward run
inline void DampenRates(float baseRun, float current, float accelTime, float decelTime, float& accel, float& decel)
{
    if (accelTime < 1.1920929e-07f)
        accelTime = 0.1f;
    if (decelTime < 1.1920929e-07f)
        accelTime = 0.1f;  // the game resets the acceleration time here as well
    accel = baseRun / accelTime;
    decel = (baseRun > current ? baseRun : current) / decelTime;
}

// MovementUtils::DampenMovementVector 0x1424eb490, on the ground plane: v moves toward want along the straight line
// between them. Speeding up only when it starts from rest or the two point the same way, and the wanted one is faster.
inline void DampenMovementVector(const float cur[2], float curSpeed, const float want[2], float wantSpeed, float accel,
                                 float decel, float dt, float out[2])
{
    bool up = (curSpeed == 0.f || (wantSpeed > 0.f && cur[0] * want[0] + cur[1] * want[1] > 0.f)) && wantSpeed > curSpeed;
    float limit = (up ? accel : decel) * dt;
    float dx = want[0] - cur[0], dy = want[1] - cur[1];
    float len = sqrtf(dx * dx + dy * dy);
    if (len > limit)
    {
        out[0] = cur[0] + dx * (1.f / len) * limit;
        out[1] = cur[1] + dy * (1.f / len) * limit;
    }
    else
    {
        out[0] = want[0];
        out[1] = want[1];
    }
}

// MovementHandlerAgentPlayerControls::UpdateSmallDelta 0x140283b00, its last step: under 5 units a second it stands
const float kMinMoveSpeed = 5.f;                 // 0x142c4b1b8
inline void MinSpeed(float v[2])
{
    if (!(sqrtf(v[0] * v[0] + v[1] * v[1]) >= kMinMoveSpeed))
        v[0] = v[1] = 0.f;
}
}
