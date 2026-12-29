// Fallout 4's shot scatter: AimModel::CalculateFireVecs (0x1408424e0). A shot's direction is the aim turned by a uniform angle at a
// uniform radius inside the cone. With several pellets, one that comes too near an earlier one is thrown again: nearer than half the
// radius of its share of the cone (squared distance under pi R^2 / 4 / n), ten tries for the whole shot, the rest as they fall.
// Pure: no game calls. Proof: v2/proof/prove_pellets.py runs Fallout 4's function beside it on the same random numbers.
#pragma once
#include <cmath>
#include <vector>

namespace f4
{
struct Pellet
{
    float angle, radius;
};

// The pellets that found a place, in order; ask Float for the rest as they are fired (as Fallout 4 does).
template <class Float> void SpreadPellets(float radius, unsigned count, Float rnd, std::vector<Pellet>& out)
{
    out.clear();
    if (!count)
        return;
    const float least = radius * 3.14159274f * radius * .25f / (float)count;
    for (unsigned attempt = 0; attempt < 10 && out.size() < count; ++attempt)
    {
        Pellet s;
        s.angle = rnd(0.f, 6.28318548f);
        s.radius = rnd(0.f, radius);
        bool fits = true;
        for (size_t i = 0; fits && i < out.size(); ++i)
            fits = out[i].radius * out[i].radius + s.radius * s.radius -
                       2.f * s.radius * out[i].radius * cosf(s.angle - out[i].angle) >= least;
        if (fits)
            out.push_back(s);
    }
}

// The aim (yaw clockwise from north, pitch down positive, as both games have them) turned by a pellet
inline void PelletAim(float yaw, float pitch, const Pellet& s, float& outYaw, float& outPitch)
{
    const float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch);
    const float side = sinf(s.radius) * sinf(s.angle), up = -sinf(s.radius) * cosf(s.angle), fwd = cosf(s.radius);
    const float level = fwd * cp + up * sp;
    const float x = side * cy + level * sy, y = -side * sy + level * cy, z = up * cp - fwd * sp;
    outYaw = atan2f(x, y);
    outPitch = -atan2f(z, sqrtf(x * x + y * y));
}
}  // namespace f4
