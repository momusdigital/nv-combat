// f4_tpcam.h: Fallout 4's third-person camera (1.10.163), as its behaviour graphs and ThirdPersonState make it. No game in here:
// plugin/thirdperson.h gives it New Vegas's player, v2/proof/prove_tpcam.cpp the takes recorded in Fallout 4.
//
// The camera layer (CameraStateMachine in WeaponBehavior, MeleeBehavior and MTBehavior) plays clips on the skeleton's nodes Camera and
// CamTarget alone: idle, walk and run of what is held (f4_tpcam_data.h), standing and sneaking, and the sprint.
//   idle <-> moving    1 s either way: with a gun from Speed crossing 50 (CameraLocomotion_EFRM), else from entering and leaving the
//                      walk's state; Speed is the commanded one, so it starts with the key. APPROX(f4-tp-mt-start): with nothing in
//                      hand the walk's state comes 0.24 s after the key (measured in take f4tp)
//   moving             walk at 100, run at 350 of SpeedSmoothed (CameraLocomotionBlend)
//   sneaking           into it and out of it: a gun 0.2 s, melee 0.233 and 0.333, nothing in hand 1 and 0.5; a sprint 0.25 s either way
//   all smooth curves (3u^2 - 2u^3). CameraRelaxedState's own clip has weight 0. CameraHit01 is in no archive of the game.
//   SpeedSmoothed      ActorSpeedSmoothedChannel 0x140f636d0: RotationSpeedQuadraticSmoother 0x140f63440 with fRotationSpeedDelta-
//                      SmoothedMaxSpeed 150, ..MaxAcceleration 5, fRotationSpeedBlendOutTime 1.5
//   APPROX(f4-tp-swap-blend): what is held changes the graph (BSBehaviorGraphSwapGenerator); its blend, 0.5 s to the holstered set and
//   0.25 s to a weapon's, is measured (take f4tp3)
// The place (UpdateAnimationDelta 0x141254ff0, UpdateTranslation 0x141252c90): feet + the camera node's height + Rz(yaw) Rx(pitch)
// (node's x, y, 0) + the zoom along the view; the look goes from there to CamTarget, which turns with the yaw alone (Update 0x141251020).
// CameraPitchOffsetBlend pushes CamTarget forward, to 5.214 at 80 degrees up.
#pragma once
#include <cmath>
#include <vector>

#include "f4_tpcam_data.h"

namespace f4tc
{
// MovementUtils::QuadraticSmoothing 0x1424ebff0
inline float QuadraticSmoothing(float x, float v, float target, float tv, float dt, float acc, float maxSpeed, float tolX, float tolV)
{
    float dist = target - x, dv = tv - v, nv = tv;
    if (fabsf(dist) >= tolX || fabsf(dv) >= tolV)
    {
        float travel = dist * acc, kin = dv * dv * 0.5f, sa = acc, limit = dt * acc;
        if (travel < -kin)
            travel *= -1.f, sa = -acc;
        float rad = kin + travel;
        if (rad > tolV * tolV * tolV)
        {
            float brake = sqrtf(rad) / acc, sw = dv / sa + brake, change;
            if (dt > sw)
                change = dt > sw + brake ? dist / dt + dv : (2.f * sw - sw * sw / dt - 0.5f * dt) * sa;
            else
            {
                float tt = (sw + brake) * tv + dist, step = (sa * dt + v) * dt, f = 1.f;
                if (fabsf(step / dt) > tolV)
                {
                    float a = (sw * sa * sw * 0.5f + sw * v) / step, b = tt / step;
                    if (a >= 0.f && a < f)
                        f = a;
                    if (b >= 0.f && b < f)
                        f = b;
                }
                change = f * (v + sa * dt) - v;
            }
            nv = v + (change > limit ? limit : change < -limit ? -limit : change);
        }
    }
    nv = nv > maxSpeed ? maxSpeed : nv < -maxSpeed ? -maxSpeed : nv;
    return nv * dt + x;
}
inline float Curve(float u)
{
    u = u < 0.f ? 0.f : u > 1.f ? 1.f : u;
    return u * u * (3.f - 2.f * u);
}

struct SpeedSmoother
{
    float x = 0.f, from = 0.f, out = 0.f;
    void Step(float speed, float dt)
    {
        float last = x;
        if (!(fabsf(speed) >= 1.f))
        {
            if (fabsf(last) >= 1.f)
            {
                if (1.1920929e-7f >= out)
                    from = last;
                out += dt;
                x = (1.f - Curve(out / 1.5f)) * from;
            }
            else
                x = speed;
        }
        else
        {
            out = 0.f;
            float v = dt > 1.1920929e-7f ? (speed - last) / dt : 0.f;
            x = QuadraticSmoothing(last, v, speed, 0.f, dt, 5.f, 150.f, 1.f, 1.5f);
        }
        if (!(fabsf(x) >= 1.f))
            x = 0.f;
    }
};

inline Spot Mix(const Spot& a, const Spot& b, float w)
{
    Spot o = a;
    for (int i = 0; i < 3; ++i)
        o.cam[i] = a.cam[i] + (b.cam[i] - a.cam[i]) * w, o.target[i] = a.target[i] + (b.target[i] - a.target[i]) * w;
    return o;
}

// a state machine's blends: a change in the middle of one blends on from what that one shows
struct Machine
{
    struct Turn { int to; float t, length; };
    int from = 0;
    std::vector<Turn> turns;
    int State() const { return turns.empty() ? from : turns.back().to; }
    void Set(int s) { from = s, turns.clear(); }
    void Go(int s, float length)
    {
        if (s != State())
            turns.push_back({s, 0.f, length});
    }
    void Step(float dt)
    {
        for (auto& t : turns)
            t.t += dt;
        for (size_t i = turns.size(); i-- > 0;)
            if (turns[i].t >= turns[i].length)
            {
                from = turns[i].to;
                turns.erase(turns.begin(), turns.begin() + i + 1);
                break;
            }
    }
    template <class F> Spot Now(F at) const
    {
        Spot o = at(from);
        for (auto& t : turns)
            o = Mix(o, at(t.to), Curve(t.t / t.length));
        return o;
    }
};

inline int SetOf(const char* name)
{
    const int n = sizeof kSets / sizeof kSets[0];
    for (int i = 0; i < n; ++i)
    {
        const char *a = kSets[i].name, *b = name;
        while (*a && *a == *b)
            ++a, ++b;
        if (!*a && !*b)
            return i;
    }
    return 4;  // root
}

struct Layer
{
    SpeedSmoother speed;
    Machine moving, sneaking, sprinting, held;
    float on = 0.f;  // seconds since the walk's command
    void Start(int set, bool sneak)
    {
        on = 0.f;
        speed = SpeedSmoother();
        moving.Set(0), sneaking.Set(sneak), sprinting.Set(0), held.Set(set);
    }
    void Step(float dt, float sp, bool sneak, bool sprint, int set)
    {
        speed.Step(sp, dt);
        moving.Step(dt), sneaking.Step(dt), sprinting.Step(dt), held.Step(dt);
        const char k = kSets[set].name[0] == 'M' ? 'M' : kSets[set].name[1] == 'H' || kSets[set].name[1] == '2' ? 'm' : 'g';
        on = sp >= 50.f ? on + dt : 0.f;
        moving.Go(on > (k == 'M' ? 0.24f : 0.f), 1.f);
        sneaking.Go(sneak, k == 'g' ? 0.2f : k == 'm' ? (sneak ? 0.233f : 0.333f) : sneak ? 1.f : 0.5f);
        sprinting.Go(sprint, 0.25f);
        held.Go(set, kSets[set].name[0] == 'M' ? 0.5f : 0.25f);
    }
    Spot Now() const
    {
        float r = (speed.x - 100.f) / 250.f;
        r = r < 0.f ? 0.f : r > 1.f ? 1.f : r;
        return held.Now([&](int set) {
            const Spot* a = kSets[set].at;
            return sprinting.Now([&](int sp) {
                if (sp)
                    return a[kSprint];
                return sneaking.Now([&](int sn) {
                    const Spot* s = a + (sn ? kSneakIdle : kIdle);
                    return moving.Now([&](int mv) { return mv ? Mix(s[1], s[2], r) : s[0]; });
                });
            });
        });
    }
};

// where the camera stands against the feet and which way it looks, for a view turned yaw (clockwise) and pitch (down), radians
inline void Place(const Spot& s, float yaw, float pitch, float zoom, float scale, float* pos, float* look)
{
    const float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch);
    auto turn = [&](float x, float y, float* o) { o[0] = cy * x + sy * y, o[1] = -sy * x + cy * y; };
    const float ahead = s.cam[1] - zoom;
    turn(s.cam[0], ahead * cp, pos);
    pos[2] = s.cam[2] * scale - ahead * sp;
    float up = -pitch * 57.2957795f, t[3];
    turn(s.target[0] * scale, (s.target[1] + 5.214f * (up < 0.f ? 0.f : up > 80.f ? 1.f : up / 80.f)) * scale, t);
    t[2] = s.target[2] * scale;
    float n = 0.f;
    for (int i = 0; i < 3; ++i)
        look[i] = t[i] - pos[i], n += look[i] * look[i];
    n = sqrtf(n);
    for (int i = 0; i < 3; ++i)
        look[i] = n > 1e-3f ? look[i] / n : i == 1;
}
}  // namespace f4tc
