// thirdperson.h: Fallout 4's over-the-shoulder third-person camera in New Vegas (10 Dec 2026; from the clips and the code since 25 Dec).
// INI switch [Camera] bF4ThirdPerson. The camera itself is core/f4_tpcam.h (read there): proven against a take recorded in Fallout 4
// (v2/proof/prove_tpcam.py). This file gives it the player and puts its answer in New Vegas's camera update.
//
// Hook sites taken (HookCall):
//   0x0094b7d2   PlayerCharacter::UpdateCamera's call to its collision, FUN_0094a0c0: the place it is asked to reach becomes F4's, the
//                place it starts from F4's (over the player at CamTarget's height: HandleCameraCollision 0x141253a80, fCameraHeightAdjust)
//   0x0094bbc9   its call to SetLookAt: F4 looks from there to CamTarget (ThirdPersonState::Update 0x141251020), not along the aim
//   0x0094375e, 0x00944847   the two calls to PlayerCharacter::UpdateScopeZoom 0x0095de30, after the core's sights hooks: in third
//                person, the aim's world FOV is F4's
// Written each frame: the camera's distance (0x011e0b5c), which the wheel changes and New Vegas reads elsewhere, and the camera's reach
// (setting object 0x011cd568, 120), raised as far as F4's place needs and put back when off.
//
// Left New Vegas's: the collision itself (its own ray and its way back, where F4 blends and leans the player aside), the vanity orbit,
// VATS. In sights: FOV to f3rdPersonAimFOV 50 (from fDefaultWorldFOV 70) in a straight line over f3rdPersonAimFOVAnimateSec 0.15 s, the
// same back; the zoom to fMinCurrentZoom 0. The zoom moves at fMouseWheelZoomSpeed 3 a second (6 in sights), a unit 150 game units. F4's
// shoulder offsets are all 0.
#pragma once
#include "core/f4_tpcam.h"

namespace tp
{
struct Settings
{
    bool enabled = true;
    float aimFov = 50.f, baseFov = 70.f;  // f3rdPersonAimFOV against fDefaultWorldFOV: a tan ratio on New Vegas's FOV
    float fovTime = 0.15f;               // f3rdPersonAimFOVAnimateSec
    float zoomSpeed = 450.f, zoomSpeedSights = 900.f;  // fMouseWheelZoomSpeed, f3rdPersonAimDollySpeed x 150 (units/s)
};
Settings TPS;

void LoadSettings()
{
    TPS.enabled = IniBool("Camera", "bF4ThirdPerson", true);
}

// ---------------------------------------------------------------------------------------------------
// New Vegas's settings and camera state

// A game setting by name: a Setting is {vtable, value, name}; the static ones sit in .data (0x01180000-0x01200000)
// with their name pointing into .rdata. Returns its value.
inline float* FindGmst(const char* name)
{
    for (UInt32 p = 0x01180000; p < 0x01200000; p += 4)
    {
        const char* n = *(const char**)(p + 8);
        if ((UInt32)n >= 0x00401000 && (UInt32)n < 0x01183000 && !IsBadReadPtr(n, 64) && !strcmp(n, name))
            return (float*)(p + 4);
    }
    return nullptr;
}
life::Lent g_lendReach;
// the camera's reach from the player (FUN_0094a0c0's limit: setting object 0x011cd568, value at +4)
inline float& NvReach() { return *(float*)(0x011cd568 + 4); }

// UpdateCamera's distance behind the pivot (the zoom wheel's), its aim blend (0x011e07c8), the player's view flags
// (+0x64A third person now, +0x64C the one it is going to; the core's sights test reads +0x64C), VATS (0x011F2250 +8)
inline float& NvDistance() { return *(float*)0x011e0b5c; }
inline float NvAimBlend() { return *(float*)0x011e07c8; }
inline bool ThirdPerson(void* p) { return p && *((UInt8*)p + 0x64C); }
inline bool InVats() { return *(UInt32*)(0x011F2250 + 8) != 0; }

// ---------------------------------------------------------------------------------------------------
// State

bool g_on = false;          // F4's camera written last frame
f4tc::Layer g_layer;
float g_zoom = 0.f, g_saved = 0.f;  // behind F4's place by the wheel: now, and out of sights (F4's fSavedZoomOffset)
float g_lastDist = -1.f;    // the distance written last frame (a different one now: the wheel moved it)
float g_dist0 = 60.f;       // New Vegas's distance when F4's camera came on (put back, plus any wheel since, when off)
float g_fovF4 = 70.f;       // F4's FOV along its aim curve (deg, F4's scale)
bool g_fovOn = false;       // the last zoom call put F4's FOV in
double g_lastMs = 0;
bool g_sights = false;
bool g_placed = false;      // this camera update has F4's place: the look follows
float g_at[3], g_look[3];   // the place New Vegas's collision left, F4's look
float g_lastX = 0.f, g_lastY = 0.f;  // the player's position last frame (+0x30 / +0x34)
bool g_havePos = false;

void Off()
{
    g_lendReach.Back(&NvReach());
    if (g_lastDist >= 0.f && NvDistance() == g_lastDist)
        NvDistance() = std::max(0.f, g_dist0 + g_saved);
    g_lastDist = -1.f;
    g_on = g_placed = false;
}

void Frame(void* p)
{
    double now = NowMs();
    float dt = g_lastMs > 0 ? std::min(0.1f, (float)((now - g_lastMs) / 1000.0)) : 0.f;
    g_lastMs = now;
    if (!TPS.enabled || !p)
    {
        if (g_on)
            Off();
        return;
    }
    bool third = ThirdPerson(p);
    g_sights = third && !InVats() && IronSights(p);
    const int set = f4tc::SetOf(stg::Grip(p, WeaponDrawnNC(p)));
    if (!g_on)
    {
        g_dist0 = NvDistance();
        g_layer.Start(set, Sneaking(p));
        g_zoom = g_saved = 0.f;
        g_lastDist = -1.f;
        g_on = true;
    }
    if (g_lastDist >= 0.f && fabsf(NvDistance() - g_lastDist) > 0.01f)
    {
        const bool nearest = g_saved <= 0.f && NvDistance() < g_lastDist;
        if (!g_sights)
            g_saved = g_zoom = std::min(150.f, std::max(0.f, g_zoom + NvDistance() - g_lastDist));
        // the wheel turned in with nothing left: first person. New Vegas asks whether its distance falls under fVanityModeWheelMin
        // (AimPlayer 0x009445b0, at 0x00945b48), which the distance written here never does; the same tests and call as there
        if (nearest && third && !((bool(__thiscall*)(void*))0x0093a740)(p) && !*(UInt8*)0x011e07b8 && !*((UInt8*)p + 0x64D) &&
            !((bool(__thiscall*)(void*, int))0x005a03f0)(p, 16))
        {
            ((bool(__thiscall*)(void*, bool))0x00950110)(p, true);
            third = false;
        }
    }
    float want = g_sights ? 0.f : g_saved, step = (g_sights ? TPS.zoomSpeedSights : TPS.zoomSpeed) * dt;
    g_zoom = fabsf(want - g_zoom) <= step ? want : g_zoom + (want > g_zoom ? step : -step);
    // Speed: what the keys ask for (movement.h); with F4's movement off, how fast the player goes
    float px = Pos(p)[0], py = Pos(p)[1], speed = 0.f;
    if (mv::MS.enabled)
    {
        // the player's Move runs each frame they walk the world; three without one: seated, carried
        static UInt32 calls = 0;
        static int idle = 0;
        idle = mv::g_moveCalls != calls ? 0 : idle + 1;
        calls = mv::g_moveCalls;
        speed = idle < 3 ? mv::g_command : 0.f;
    }
    else if (g_havePos && dt > 0.f)
        speed = sqrtf((px - g_lastX) * (px - g_lastX) + (py - g_lastY) * (py - g_lastY)) / dt;
    if (speed > 5000.f)
        speed = 0.f;
    g_lastX = px, g_lastY = py, g_havePos = true;
    g_layer.Step(dt, speed, Sneaking(p), mv::g_sprinting, set);
    const f4tc::Spot s = g_layer.Now();
    NvDistance() = g_lastDist = g_zoom - s.cam[1];
    if (third)
        g_lendReach.Write(&NvReach(), std::max(g_lendReach.Own(&NvReach()), sqrtf(s.cam[0] * s.cam[0] + NvDistance() * NvDistance() + 2500.f) + 2.f));
    else
        g_lendReach.Back(&NvReach());
#ifdef NC_TESTBUS
    if (g_probe)
        fprintf(g_probe, "tp\t%u\t%.1f\t%.2f\t%.4f\t%d\t%d\t%d\t%.2f\t%.2f\t%.2f\t%.2f\t%s\t%.2f\t%.1f\t%.4f\t%.4f\t%.4f\t%.1f\n", g_frame, now, NvDistance(), NvAimBlend(),
                *((UInt8*)p + 0x64A), *((UInt8*)p + 0x64C), g_sights ? 1 : 0, s.cam[0], s.cam[1], s.cam[2], g_fovF4, f4tc::kSets[set].name, g_layer.speed.x, speed,
                g_look[0], g_look[1], g_look[2], g_zoom);
#endif
}

UInt32 g_collideNext = 0, g_lookNext = 0;
void __fastcall CollideHook(void* self, void*, float* to, float* from, UInt32 flag)
{
    g_placed = false;
    if (g_on && self == Player() && ThirdPerson(self) && !InVats() && !*(UInt8*)0x011e07b9)
        if (void* root = ((void*(__thiscall*)(void*, int))0x00950bb0)(self, 0))
        {
            const float yaw = *(float*)0x011e076c + *(float*)0x011e0b60, pitch = *(float*)0x011e0764 + *(float*)0x011e0b58;
            const float scale = ((float(__thiscall*)(void*))0x00567400)(self), *feet = cam::WorldPos(root);
            const f4tc::Spot s = g_layer.Now();
            float at[3];
            f4tc::Place(s, yaw, pitch, g_zoom, scale, at, g_look);
            for (int i = 0; i < 3; ++i)
                to[i] = feet[i] + at[i];
            from[2] = feet[2] + s.target[2] * scale;
            g_placed = true;
        }
    ((void(__thiscall*)(void*, float*, float*, UInt32))g_collideNext)(self, to, from, flag);
    memcpy(g_at, to, sizeof g_at);
}
void __fastcall LookHook(void* camera, void*, float* at, void* up)
{
    float far1[3];
    if (g_placed)
    {
        for (int i = 0; i < 3; ++i)
            far1[i] = g_at[i] + g_look[i] * 1000.f;
        at = far1;
    }
    g_placed = false;
    ((void(__thiscall*)(void*, float*, void*))g_lookNext)(camera, at, up);
}

// ---------------------------------------------------------------------------------------------------
// The aim's FOV: after New Vegas's UpdateScopeZoom (and the core's first-person sights after it), in third person
// F4's: 70 -> 50 in a straight line over 0.15 s, the same back, as a tan ratio on the player's own world FOV setting
// (0x0120315c). At rest out of sights New Vegas's own FOV stands.
UInt32 g_zoomNextA = 0, g_zoomNextB = 0;

void AfterZoom(void* p, float elapsed)
{
    bool was = g_fovOn;
    g_fovOn = false;
    if (!g_on || !ThirdPerson(p) || InVats() || elapsed <= 0.f)
    {
        g_fovF4 = TPS.baseFov;
        return;
    }
    float rate = (TPS.baseFov - TPS.aimFov) / (TPS.fovTime > 0.01f ? TPS.fovTime : 0.15f);
    float want = g_sights ? TPS.aimFov : TPS.baseFov;
    float step = rate * std::min(elapsed, 0.1f);
    g_fovF4 = fabsf(want - g_fovF4) <= step ? want : g_fovF4 + (want > g_fovF4 ? step : -step);
    if (!g_sights && g_fovF4 >= TPS.baseFov && !was)
        return;
    float ratio = tanf(g_fovF4 * 0.5f / kRad2DegF) / tanf(TPS.baseFov * 0.5f / kRad2DegF);
    float world = SettingF(0x0120315c);
    *(float*)((char*)p + 0x670) = 2.f * atanf(ratio * tanf(world * 0.5f / kRad2DegF)) * kRad2DegF;
    g_fovOn = g_fovF4 < TPS.baseFov;
}

void __fastcall ZoomHookA(void* self, void*, float elapsed)
{
    ((void(__thiscall*)(void*, float))g_zoomNextA)(self, elapsed);
    if (self == Player())
        AfterZoom(self, elapsed);
}
void __fastcall ZoomHookB(void* self, void*, float elapsed)
{
    ((void(__thiscall*)(void*, float))g_zoomNextB)(self, elapsed);
    if (self == Player())
        AfterZoom(self, elapsed);
}

bool Install()
{
    LoadSettings();
    bool a = HookCall(0x0094375e, 0x0095de30, (void*)&ZoomHookA, &g_zoomNextA);
    bool b = HookCall(0x00944847, 0x0095de30, (void*)&ZoomHookB, &g_zoomNextB);
    bool c = HookCall(0x0094b7d2, 0x0094a0c0, (void*)&CollideHook, &g_collideNext);
    bool d = HookCall(0x0094bbc9, 0x00a701b0, (void*)&LookHook, &g_lookNext);
    return a && b && c && d;
}

#ifdef NC_TESTBUS
// nc tp on|off | nc tp set NAME VALUE | nc tp get NAME (any GMST)
int Verb(const std::vector<std::string>& t)
{
    if (t.size() < 3 || t[1] != "tp")
        return 0;
    if (t[2] == "on" || t[2] == "off")
    {
        TPS.enabled = t[2] == "on";
        modlab::Out("tp %s", TPS.enabled ? "on" : "off");
        return 1;
    }
    if (t[2] == "wheel" && t.size() >= 4)  // what a turn of the wheel does: New Vegas's distance changed
    {
        NvDistance() += (float)atof(t[3].c_str());
        modlab::Out("tp wheel -> %.1f", NvDistance());
        return 1;
    }
    if ((t[2] == "set" && t.size() >= 5) || (t[2] == "get" && t.size() >= 4))
    {
        float* v = FindGmst(t[3].c_str());
        if (v && t[2] == "set")
            *v = (float)atof(t[4].c_str());
        modlab::Out("tp %s = %.3f", t[3].c_str(), v ? *v : -1.f);
        return 1;
    }
    return 0;
}

bool Value(void* a, const std::string& prop, float& v)
{
    if (prop == "tpdist")
        v = NvDistance();
    else if (prop == "tpaim")
        v = NvAimBlend();
    else if (prop == "tpsights")
        v = g_sights ? 1.f : 0.f;
    else if (prop == "third")
        v = Player() && ThirdPerson(Player()) ? 1.f : 0.f;
    else
        return false;
    return true;
}
#endif
}  // namespace tp
