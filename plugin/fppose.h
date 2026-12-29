// fppose.h: Fallout 4's first-person gun poses on New Vegas's gun (25 Dec 2026, v2/PLAN.md B4). The layer itself is
// core/f4_fppose.h (Fallout 4's behaviour graph; proven against its recorded takes by v2/proof/fppose_takes.py); this file
// feeds it the player and hands camera.h's LagFrame the turn and the move. Included by camera.h beside cover.h.
//
// The clips come from the player's own Fallout 4: anim/fp_pose_build.py writes Data\NVSE\Plugins\NVCombatFPPose.tsv at
// install. Without it, or with something in hand that isn't a gun, the fitted poses camera.h, cover.h and jump.h had play.
//
// Two switches, for the creator chose the sway that was fitted to Fallout 4's takes:
//   [Camera] bFPPoses (1): the held poses by weapon class (sprint, lowered gun) and the jump and landing
//   [Camera] bFPView (1): the view's own motion in those clips (the stride's bob, a sprint, a bash), for the measured bob
//   [Camera] bFPJumpView (1): the jump and landing clips turn the view too, up to 6 degrees, as Fallout 4's do
//   Shots go along the view as these clips turn it (fpanim.h ShotWithView), as in Fallout 4: Projectile::SetOriginAndDirection
//   (0x140fcada0) gives the player's the camera's forward, so they land on the crosshair whatever the view does.
//   [Camera] bFPSway (0): the lean into a turn or a look, the turn's jiggle and the stride, from the clips too
//
// New Vegas's own arms move under all this. Where Fallout 4's clip is the whole motion (a sprint, a jump, and with bFPSway
// the stride) that motion is taken off again: the gun is brought back to where it rests in the view (learned while the
// player stands still, for hip and sights, standing and crouched) by the same weight. Never while an action of New Vegas's
// (a shot, a reload, a draw) plays: those are its own animations.
#pragma once
#include "core/f4_fppose.h"

namespace useit
{
const char* PoseClip(float& t);  // useitem.h: the item clip under way, seconds in
}
namespace fpp
{
f4fp::Table g_table;
f4fp::Layer g_layer;
bool g_loaded = false;
bool g_poses = true, g_sway = false, g_jumps = true, g_fov = true, g_view = true, g_jumpView = true;
f4fp::Output g_out;
bool g_on = false;            // the layer has the gun this frame
UInt32 g_form = 0;
double g_airMs = 0;
bool g_wasAir = false, g_jumped = false;
float g_lastZ = 0, g_lastXY[2] = {}, g_lastHead = 0, g_lastPitch = 0, g_vz = 0, g_sp = 0;
bool g_have = false;
double g_landMs = -1e9;

struct Rest
{
    f4fp::Tf at;
    float still = 0;  // seconds learned standing still
    float seen = 0;   // seconds learned in all
    bool have = false;
} g_rest[4];          // sights + 2 x crouched
float g_ownW = 0;     // how much of New Vegas's own motion is off (eased)

void Load()
{
    if (g_loaded)
        return;
    g_loaded = true;
    g_poses = IniBool("Camera", "bFPPoses", true);
    g_sway = IniBool("Camera", "bFPSway", false);
    g_fov = IniBool("Camera", "bSprintFOV", true);
    g_view = IniBool("Camera", "bFPView", true);
    g_jumpView = IniBool("Camera", "bFPJumpView", true);
    g_jumps = IniBool("Jump", "bLandKick", true);
    std::string path = g_dir + "Data\\NVSE\\Plugins\\NVCombatFPPose.tsv";
    if (g_table.Load(path.c_str()))
        Log("fppose: %d of Fallout 4's first-person clips, %u gun families, %u weapon classes", g_table.clips,
            (unsigned)g_table.fam.size(), (unsigned)g_table.cls.size());
    else
        Log("fppose: no %s (the converter's install step): the fitted poses stay", path.c_str());
}

void Reset()
{
    const f4fp::Family* f = g_layer.fam;
    g_layer = f4fp::Layer();
    g_layer.fam = f;
    g_out = f4fp::Output();
    g_on = g_have = g_wasAir = g_jumped = false;
    g_ownW = 0;
    g_landMs = -1e9;
    for (Rest& r : g_rest)
        r = Rest();
}

// the family of the gun in hand, or none
const f4fp::Family* Family(void* p)
{
    void* e = p ? EquippedWeaponEntry(p) : nullptr;
    void* w = e ? *(void**)((char*)e + 8) : nullptr;
    UInt32 id = w ? FormID(w) : 0;
    static const f4fp::Family* fam = nullptr;
    if (id != g_form)
    {
        g_form = id;
        auto c = g_weaponClass.find(id);
        fam = c == g_weaponClass.end() ? nullptr : g_table.Of(c->second);
        for (Rest& r : g_rest)
            r = Rest();
    }
    return fam;
}

float g_ahead = 15.f;  // units, launchers (below)

// once a frame from LagFrame. dt 0: a pause or a load. wanted: camera.h's own gates (the section's switch, a gun)
void Step(void* p, float dt, bool wanted, bool sprint, bool gunDown)
{
    Load();
    const f4fp::Family* fam = wanted && (g_poses || g_sway) && !cam::PortedClipsPlaying(p) ? Family(p) : nullptr;
    const float* pos = Pos(p);
    const float* rot = Rot(p);
    // what the mouse turned: the view without the recoil on it (Fallout 4's lean reads the mouse, not the view)
    float head = (rot[2] - g_recoilApplied.x) * kRad2DegF, pitch = (rot[0] + g_recoilApplied.y) * kRad2DegF;
    bool step = g_have && dt > 0.f;
    f4fp::Input in;
    if (step)
    {
        in.turn = cam::WrapDeg(head - g_lastHead) / dt;
        in.look = -cam::WrapDeg(pitch - g_lastPitch) / dt;
        float dx = pos[0] - g_lastXY[0], dy = pos[1] - g_lastXY[1], dz = pos[2] - g_lastZ;
        if (dx * dx + dy * dy + dz * dz > 200.f * 200.f)  // moved by something else
            in.turn = in.look = dx = dy = dz = 0.f;
        float k = std::min(1.f, dt / 0.05f);
        g_sp += (sqrtf(dx * dx + dy * dy) / dt - g_sp) * k;
        g_vz += (dz / dt - g_vz) * k;
    }
    g_lastHead = head, g_lastPitch = pitch, g_lastXY[0] = pos[0], g_lastXY[1] = pos[1], g_lastZ = pos[2];
    g_have = true;
    if (!fam)
    {
        if (g_on)
            g_layer = f4fp::Layer(), g_out = f4fp::Output(), g_ownW = 0;
        g_on = false;
        return;
    }
    g_layer.Use(fam);
    g_on = true;
    if (!step)
        return;
    double now = NowMs();
    bool air = mv::g_airborne;
    if (air && !g_wasAir)
        g_airMs = now, g_jumped = false;
    // off the ground at the jump's speed (a step or a slope lifts the player far slower)
    if (air && !g_jumped && now - g_airMs < 100.0 && g_vz > 100.f)
        g_jumped = true;
    if (!air && g_wasAir)
        g_landMs = now;
    g_wasAir = air;
    int act = ((int(__thiscall*)(void*))0x008a7570)(p);
    in.speed = g_sp, in.vz = g_vz;
    in.moving = !air && g_sp > 20.f;
    in.sprint = g_poses && sprint;
    in.gunDown = g_poses && gunDown;
    in.air = g_jumps && g_poses && air;
    in.jumped = g_jumped;
    in.attack = act >= 2 && act <= 4;
    in.sway = g_sway;
    in.jumpView = g_jumpView;
    in.bob = mv::MS.bob;
    in.wobble = g_view ? shot::sc::CrippleView(p) : 0.f;
    g_layer.stag = fpa::Exact() ? g_layer.Other(fpa::g_clips[fpa::g_clip].name.c_str()) : nullptr;
    g_layer.stagT = (float)((now - fpa::g_startMs) / 1000.0);
    const char* use = useit::PoseClip(g_layer.useT);
    g_layer.use = use ? g_layer.Other(use) : nullptr;
    g_layer.draw = g_layer.Other("EquipFast");
    in.sights = f4fp::Smooth(g_sightsU);
    g_out = g_layer.Step(dt, in);
    // APPROX(launcher-ahead): Fallout 4's bash and sprint swing its own launchers past the eye; New Vegas's missile launcher and Fat Man are
    // thicker there, and the camera went into the tube (its near plane is 5 units; the deepest cut measured 4 short of it). Held further ahead
    // for the swing alone: on and off while the launcher is out of view (0.15 .. 0.50 s and 0.9 .. 1.18 s, both launchers, measured; the Fat Man's cradle until 1.01)
    if (cam::CamWeaponType(p) == 9)
    {
        auto ease = [](float x) { return f4fp::Smooth(std::max(0.f, std::min(1.f, x))); };
        float b = g_layer.tBash, w = b < 0.f ? 0.f : ease((b - .2f) / .2f) * (1.f - ease((b - 1.02f) / .14f));
        g_out.T[1] += g_ahead * std::max(w * g_layer.bash.w, g_layer.sprint.w * (1.f - g_layer.bash.w));
    }
}

#ifdef NC_TESTBUS
void SetAhead(float v) { g_ahead = v; }
#endif
bool HasStagger(const char* name) { return g_on && g_layer.Other(name); }
bool StaggerView(const char* name, float t, float* R, float* T)
{
    const f4fp::Clip* s = g_on ? g_layer.Other(name) : nullptr;
    if (s)
        g_layer.View(*s, t, g_sightsU > 0.5f, R, T);
    return s != nullptr;
}

bool Poses() { return g_on && g_poses; }
bool Sway() { return g_on && g_sway; }
// melee.h: a bash starts; its hit and the gun free again, seconds (false: no clip for this gun, or the poses are off)
bool Bash(float& hit, float& free)
{
    if (!Poses() || !g_layer.fam || g_layer.fam->c[f4fp::kMelee].f.empty() || g_layer.fam->bashFree <= 0.f)
        return false;
    g_layer.Bash();
    hit = g_layer.fam->bashHit, free = g_layer.fam->bashFree;
    return true;
}
// scope.h: the scope's sway, the clip's turn of the view T seconds in at weight 1, degrees (right, up)
bool Wobble(float t, float& yaw, float& pitch)
{
    float r[9];
    if (!g_on || !g_layer.Wobble(t, r))
        return false;
    yaw = -atan2f(-r[1], r[4]) * kRad2DegF, pitch = asinf(std::max(-1.f, std::min(1.f, r[7]))) * kRad2DegF;
    return true;
}
bool Bashing() { return Poses() && g_layer.tBash >= 0.f; }
// the view's own motion (fpanim.h ApplyView, movement.h, stance.h)
bool ViewOn() { return Poses() && g_view; }
bool View(float* R, float* T)
{
    float t;
    const char* use = g_on || !g_view || !g_poses ? nullptr : useit::PoseClip(t);
    if (use)  // no gun in hand: the clip's view alone, any family's (they all play the same one)
    {
        for (auto& f : g_table.fam)
        {
            auto c = f.second.other.find(use);
            if (c == f.second.other.end() || c->second.f.empty() || !f.second.Ok() || t >= c->second.dur)
                continue;
            f4fp::Tf v = f4fp::Mul(f4fp::Inv(c->second.f.back().cam), c->second.At(t).cam);
            f4fp::ToView(v.q, R);
            T[0] = v.T[0], T[1] = -v.T[2], T[2] = v.T[1];
            return true;
        }
    }
    if (!ViewOn())
        return false;
    memcpy(R, g_out.vR, sizeof g_out.vR);
    memcpy(T, g_out.vT, sizeof g_out.vT);
    return true;
}
// useitem.h: how long the gun in hand takes to come back after an item, seconds
float DrawTime()
{
    const f4fp::Clip* d = Poses() ? g_layer.Other("EquipFast") : nullptr;
    return d ? d->dur : 0.f;
}
float SprintW() { return g_on ? g_layer.sprint.w : 0.f; }

// New Vegas's own motion of the gun taken off: its pose in the view under the animation alone -> the turn (row major,
// about the gun) and the move that bring it back to rest, by this frame's weight. R, T: identity and 0 when none
void OwnMotion(void* p, float dt, const float* R, const float* T, float* oR, float* oT)
{
    for (int i = 0; i < 9; ++i)
        oR[i] = i % 4 == 0 ? 1.f : 0.f;
    oT[0] = oT[1] = oT[2] = 0.f;
    if (!g_on || dt <= 0.f)
        return;
    f4fp::Tf now;
    memcpy(now.T, T, sizeof now.T);
    {
        float t = R[0] + R[4] + R[8];
        float* q = now.q;
        if (t > 0.f)
        {
            float s = 0.5f / sqrtf(t + 1.f);
            q[3] = 0.25f / s, q[0] = (R[7] - R[5]) * s, q[1] = (R[2] - R[6]) * s, q[2] = (R[3] - R[1]) * s;
        }
        else
        {
            int i = R[0] > R[4] && R[0] > R[8] ? 0 : R[4] > R[8] ? 1 : 2, j = (i + 1) % 3, k = (i + 2) % 3;
            float s = 2.f * sqrtf(std::max(1e-9f, 1.f + R[i * 4] - R[j * 4] - R[k * 4]));
            q[i] = 0.25f * s, q[3] = (R[k * 3 + j] - R[j * 3 + k]) / s;
            q[j] = (R[j * 3 + i] + R[i * 3 + j]) / s, q[k] = (R[k * 3 + i] + R[i * 3 + k]) / s;
        }
    }
    bool settled = g_sightsU <= 0.f || g_sightsU >= 1.f;
    bool quiet = ((int(__thiscall*)(void*))0x008a7570)(p) == -1 && settled && fpa::g_clip < 0;
    Rest& r = g_rest[(g_sightsU >= 1.f ? 1 : 0) + (Sneaking(p) ? 2 : 0)];
    bool ground = !mv::g_airborne && NowMs() - g_landMs > 1200.0;
    // A gun just taken in hand hangs 110-125 units under the eye until its draw begins, and nothing plays meanwhile: learned as the
    // rest it kept the gun there through the next sprint (the creator's riot shotgun, 26 Dec). At rest every gun is within 25 units
    // under the eye; and a rest counts after a quarter of a second of it.
    if (quiet && ground && now.T[2] > -45.f)
    {
        // standing still its idle barely moves: that is the rest. Until it has been seen, the mean of what plays
        bool still = g_sp < 5.f && g_layer.sprint.w <= 0.f;
        if (still || r.still < 0.3f)
        {
            float tau = still ? 0.25f : 1.f;
            r.at = r.seen > 0.f ? f4fp::Lerp(r.at, now, 1.f - expf(-dt / tau)) : now;
            r.seen += dt;
            r.have = r.seen >= 0.25f;
            if (still)
                r.still += dt;
        }
    }
    float jump = g_poses && g_jumps && !ground ? 1.f : 0.f;
    float want = std::max(jump, std::max(g_poses ? std::max(g_layer.UseW(), std::max(g_layer.sprint.w, g_layer.bash.w)) : 0.f, g_sway ? g_out.stride : 0.f));
    if (g_sway)  // under a lean, too: New Vegas's arms trail the view by up to 3 degrees of their own
        want = std::max(want, std::min(1.f, (fabsf(g_layer.turn.out) + fabsf(g_layer.look.out)) / 20.f));
    if (!quiet || !r.have)
        want = 0.f;
    float step = dt / 0.1f;
    g_ownW = g_ownW < want ? std::min(want, g_ownW + step) : std::max(want, g_ownW - step);
    if (g_ownW <= 0.f || !r.have)
        return;
    // v' = back v, back = rest x inverse(now), by the weight
    float inv[4] = {-now.q[0], -now.q[1], -now.q[2], now.q[3]};
    f4fp::Tf none, back;
    f4fp::QMul(r.at.q, inv, back.q);
    back = f4fp::Lerp(none, back, g_ownW);
    const float *q = back.q, x = q[0], y = q[1], z = q[2], w = q[3];
    float m[9] = {1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w),
                  2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w),
                  2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)};
    memcpy(oR, m, sizeof m);
    for (int i = 0; i < 3; ++i)
        oT[i] = (r.at.T[i] - now.T[i]) * g_ownW;
}

// ---------------------------------------------------------------------------------------------------
// The clips' own field of view: Fallout 4 puts the z of its first-person `Camera Control` node on the camera's FOV every
// frame (FirstPersonState::Update 0x141243220), +9.5 degrees in a sprint for most guns. Fallout 4's degrees are the
// screen's width; New Vegas's setting is a 4:3 width (camera.h, Fov1stTarget). On the world's FOV (+0x670) and the
// arms' (+0x674), around New Vegas's own zoom code, which so never sees it.
float g_gave[2] = {}, g_took[2] = {};
// F, a New Vegas field of view, with ADD of Fallout 4's degrees on it
float AddFov(float f, float add)
{
    void* c = SceneCamera();
    float aspect = c && Frustum(c)[2] > 0.f ? Frustum(c)[1] / Frustum(c)[2] : 16.f / 9.f;
    if (aspect < 0.5f || aspect > 5.f)
        aspect = 16.f / 9.f;
    float wide = atanf(tanf(f * 0.5f / kRad2DegF) * aspect * 0.75f) * 2.f * kRad2DegF + add;
    return 2.f * atanf(tanf(wide * 0.5f / kRad2DegF) / aspect / 0.75f) * kRad2DegF;
}
void FovTake(void* p)
{
    for (int i = 0; i < 2; ++i)
    {
        float& f = *(float*)((char*)p + 0x670 + 4 * i);
        if (g_gave[i] != 0.f && f == g_gave[i])
            f = g_took[i];
        g_gave[i] = 0.f;
    }
}
void FovGive(void* p)
{
    if (!g_on || !g_poses || !g_fov || fabsf(g_out.fov) < 0.01f || *(UInt8*)((char*)p + 0x64C) || *(UInt32*)(0x011F2250 + 8))
        return;
    for (int i = 0; i < 2; ++i)
    {
        float& f = *(float*)((char*)p + 0x670 + 4 * i);
        if (f < 5.f || f > 160.f)
            continue;
        g_took[i] = f;
        g_gave[i] = f = AddFov(f, g_out.fov);
    }
}

// get player fppon | fppsprint | fppdown | fppown | fppfov | fppyaw | fpppitch | fpproll | fppx | fppy | fppz
bool Value(const std::string& p, float& v)
{
    const float *m = g_out.R, k = 57.29578f;
    if (p == "fppon")
        v = g_on ? 1.f : 0.f;
    else if (p == "fppsprint")
        v = SprintW();
    else if (p == "fppdown")
        v = g_layer.down.w;
    else if (p == "fppbash")
        v = g_layer.bash.w;
    else if (p == "fppvyaw" || p == "fppvpitch" || p == "fppvroll")
    {
        const float* r = g_out.vR;
        v = p == "fppvyaw" ? -atan2f(-r[1], r[4]) * k : p == "fppvpitch" ? asinf(r[7] > 1.f ? 1.f : r[7] < -1.f ? -1.f : r[7]) * k : -atan2f(-r[6], r[8]) * k;
    }
    else if (p == "fppvx" || p == "fppvy" || p == "fppvz")
        v = g_out.vT[p[4] - 'x'];
    else if (p == "fppown")
        v = g_ownW;
    else if (p == "fppfov")
        v = g_gave[0] != 0.f ? g_gave[0] - g_took[0] : 0.f;
    else if (p == "fppyaw")
        v = -atan2f(-m[1], m[4]) * k;
    else if (p == "fpppitch")
        v = asinf(m[7] > 1.f ? 1.f : m[7] < -1.f ? -1.f : m[7]) * k;
    else if (p == "fpproll")
        v = -atan2f(-m[6], m[8]) * k;
    else if (p == "fppx" || p == "fppy" || p == "fppz")
        v = g_out.T[p[3] - 'x'];
    else
        return false;
    return true;
}

#ifdef NC_TESTBUS
// nc fppose [poses|sway|jumps|fov|view|jumpview|stagger on|off]
int Verb(const std::vector<std::string>& t)
{
    if (t.size() < 2 || t[1] != "fppose")
        return 0;
    if (t.size() >= 4)
    {
        bool on = t[3] == "on";
        if (t[2] == "poses")
            g_poses = on;
        else if (t[2] == "sway")
            g_sway = on;
        else if (t[2] == "jumps")
            g_jumps = on;
        else if (t[2] == "fov")
            g_fov = on;
        else if (t[2] == "view")
            g_view = on;
        else if (t[2] == "jumpview")
            g_jumpView = on;
        else if (t[2] == "stagger")
            fpa::g_exact = on;
    }
    auto c = g_weaponClass.find(g_form);
    modlab::Out("fppose %s: %d clips, weapon %08X class %s, poses %d sway %d jumps %d fov %d exact stagger %d, sprint %.2f down %.2f "
                "stride %.2f own %.2f fov %.2f", g_on ? "on" : "off", g_table.clips, g_form,
                c == g_weaponClass.end() ? "-" : c->second.c_str(), g_poses, g_sway, g_jumps, g_fov, fpa::g_exact, SprintW(),
                g_layer.down.w, g_out.stride, g_ownW, g_out.fov);
    return 1;
}
#endif
}  // namespace fpp
