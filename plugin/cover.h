// NV Combat: Fallout 4's cover peeking for the player (task c, 10 Dec). Its own notes; included by
// camera.h (namespace cover), INI [Camera] bCoverPeek. Notes and measurements: cam/NOTES.md, section 11.
//
// Fallout 4 (1.10.163, all decompiled; PlayerCoverData at PlayerCharacter +0x698, PDB 1.10.155):
// - PlayerCharacter::CanUseCover (0x140efc000): first person, a gun (WEAPON_TYPE 9, or 7) drawn. Third person: never.
// - PlayerCharacter::UpdateCover (0x140efc080), every frame: every fPlayerCoverUpdateGunBlockedTime (0.1 s) it runs
//   UpdateGunBlocked; while a peek runs (fPeekTimer >= 0) it moves the player toward its target over fPlayerCoverPeekTime
//   (0.25 s): each frame (target - position) x min(t / 0.25, 1), turned into the player's frame, into Actor::Move. The
//   body itself moves, with its collision: the shot comes from where the view is.
// - PlayerCharacter::UpdateGunBlocked (0x140efc210, read from the exe): a ray from the eye along the view,
//   fPlayerCoverGunBlockedDistance (96) long (from the peek's target while a peek runs); hit: the gun is blocked. The
//   gun goes down (Actor::ChangeGunState 2) when blocked for fPlayerCoverGunDownDelayTime (0.25 s), back up when clear
//   for fPlayerCoverGunUpDelayTime (0.1 s), at once when asked with no time (the sights' checks).
// - PlayerCharacter::CanEnterIronSights (0x140efc560): only when the gun is blocked. Sneaking with the line of fire
//   clear from the standing eye: over (low cover). Then sideways, right before left at each step, steps of
//   fPlayerCoverPeekIntervalDistance (8) up to iPlayerCoverPeekIntervalCount (8; 2 over low cover): the first step whose
//   line of fire (fPlayerCoverPeekLOFDistance, 256, from the eye moved by the step and by the step plus
//   fPlayerCoverPeekBufferDistance, 4) is clear, and that the body has room for (a ray at the feet +
//   fPlayerCoverMoveHeightCheck, 32, the whole range out, less the buffer). The peek goes buffer + step out (12-68).
//   Nothing found: no sights at all.
// - PlayerCharacter::EnterIronSights (0x140efcc20): over: the Sneak action (stand up); sideways: the peek starts.
// - PlayerCharacter::ExitIronSights (0x140efcd10): within fPlayerCoverPeekMaxMovementDistance (16) of the peek's
//   target: back to the cover position (another 0.25 s), or crouch again over low cover; further (the player walked
//   off): stay, but crouch again over low cover if the crouched line of fire is blocked.
// - CalculatePickHitFraction (0x140effe20): the projectile's line of sight for the lines of fire, the movement line of
//   sight for the room check; a dead or hostile actor in the way counts as clear.
//
// New Vegas: the same. The lines of fire are New Vegas's CombatUtilities::CalculateProjectileLOS (0x009a6e90,
// decompiled) with the gun's projectile, as F4 asks its own (since 10 Dec; ProjectileFrac). The room check is New
// Vegas's own pick (CombatUtilities 0x009a7940, decompiled: the AI's line of sight): bhkPickData (0x004a3c20) with a
// closest-hit collector (0x009a7bc0, layer and the player's collision filter), cast by the player's cell (0x00553ee0);
// the hit fraction is the collector's +0x20 (hkpWorldRayCastOutput's m_hitFraction).
// The move goes into the player's Actor::Move through movement.h's hook (MoveAdd: the one line the core calls); the
// sights through the Aim control in the input poll (cam::OnPoll), the crouch through a Sneak control tap there.
// No hook of its own.

#pragma once
#include <float.h>

namespace cover
{
struct Settings
{
    bool enabled = true;
    // Fallout 4's settings: the exe's values, but for the two delays, which Fallout4.esm sets
    float gunBlockedDist = 96.f;  // fPlayerCoverGunBlockedDistance
    float downDelay = 0.3f;       // fPlayerCoverGunDownDelayTime
    float upDelay = 0.2f;         // fPlayerCoverGunUpDelayTime
    float updateTime = 0.1f;      // fPlayerCoverUpdateGunBlockedTime
    float peekTime = 0.25f;       // fPlayerCoverPeekTime
    float lofDist = 256.f;        // fPlayerCoverPeekLOFDistance
    float interval = 8.f;         // fPlayerCoverPeekIntervalDistance
    float buffer = 4.f;           // fPlayerCoverPeekBufferDistance
    float moveHeight = 32.f;      // fPlayerCoverMoveHeightCheck
    float maxMove = 16.f;         // fPlayerCoverPeekMaxMovementDistance
    int intervals = 8;            // iPlayerCoverPeekIntervalCount
    int overIntervals = 2;        // iPlayerCoverPeekOverIntervalCount
    // The lines of fire: F4's CalculatePickHitFraction (0x140effe20) asks CombatUtilities::CalculateProjectileLOS with
    // the gun's projectile; New Vegas's own (0x009a6e90, decompiled) the same way (projectileLOS; 0: a layer-37 pick,
    // the stand-in before 10 Dec). The room check is one closest-hit ray there too (CalculateMovementLOS 0x1410b16a0:
    // the actor's collision group, every layer but the see-through and small ones: transparent, clutter, weapons,
    // projectiles, small debris, small animated things); New Vegas's line-of-sight layer (37) stops at the same
    // kinds: statics, large moving things, terrain, actors
    bool projectileLOS = true;
    int moveLayer = 37;
    // The over peek's standing line of fire: F4's GetStanceEyeLevel (0x140d86da0) for ActorStance {0, 1} is the
    // stance's height (the process's table, index 1: 126.738 standing) less the head room (GetHeight, the cached actor
    // height 128 in every stance, less the eye now), F4's data read on f4c (10 Dec, f4/watch_eye.ini). Crouched that is
    // the crouched eye less 1.26, so F4's over peek never fires (its 256-unit line from there is blocked whenever the
    // 96-unit gun line is): the same here. riseOverLow (bCoverRiseOverLow=1) instead takes New Vegas's standing eye,
    // the stand-in before 10 Dec, which stands up over low cover
    float stanceHeightStand = 126.738f, actorHeight = 128.f;
    bool riseOverLow = false;
    // The gun lowered while blocked: F4 plays its stance's gun-down animation (ChangeGunState 2; data, not code).
    // APPROX(f4-gun-down): a pose on the first-person gun like the sprint pose's (camera.h), fitted to F4's take
    // (cam/NOTES.md, 11): yaw pitch roll deg, x y z units at full weight, about the weapon node in the camera's axes.
    // F4's lowered 10mm (10 Dec): the Weapon node in the camera frame goes (6.9, 24.6, -9.2) -> (1.7, 20.8, -12.8),
    // its barrel 25 deg down and 13 deg left, 10-90% in 0.15-0.167 s (the 0.25 s smoothstep's is 0.152 s); the roll
    // wasn't measured (the watch reads the barrel's axis only)
    bool gunDownPose = true;
    float downPose[6] = {-13.f, -25.f, 0.f, -5.2f, -3.8f, -3.6f};
    float downEase = 0.25f;                  // seconds in and out
} CV;

enum
{
    kNone = 0,
    kOver = 1,  // low cover: stand up
    kLeft = 2,
    kRight = 3
};

struct CoverData  // F4's PlayerCoverData
{
    float coverLoc[3] = {0, 0, 0};
    float peekLoc[3] = {0, 0, 0};
    float peekTimer = -FLT_MAX;
    float updateTimer = 0;
    float blockedTimer = 0;
    int state = kNone;
    bool blocked = false;  // the line of fire is blocked (bGunBlocked)
    bool gunDown = false;  // the gun's state follows it after the delays (ChangeGunState)
} g_cd;

float g_standEye = 120.f, g_crouchEye = 80.f;  // eye over the feet, learned (Frame)
int g_tapSneak = 0;      // polls left to hold the Sneak control down
void TapSneak() { g_tapSneak = 1; }
bool g_overPressed = false;  // OnPoll pressed Sneak with the Aim press (an over peek): EnterIronSights won't again
bool g_aimWas = false;   // the Aim control, last poll
bool g_refuse = false;   // sights refused (blocked, no peek): the Aim control is held off until released
bool g_sightsWas = false;
float g_downW = 0;       // the lowered gun's weight (eased)
double g_lastFrameMs = 0;
UInt32 g_peeks = 0, g_overs = 0, g_refused = 0, g_picks = 0;
float g_lastFrac = 1.f;
float g_lastPeekDist = 0;

// ---------------------------------------------------------------------------------------------------
// F4's CalculatePickHitFraction: an actor in the way counts as clear when dead or hostile to the player, blocks otherwise
// (New Vegas's IsHostileTo 0x008b06d0: the target, a forced fight?, the relation out, no force). Its other test, an actor
// in the aim cone, is only for the one the player is talking with: New Vegas's talk is a menu, with no gun.
bool ClearActor(void* p, void* ref)
{
    if (!ref || (FormType(ref) != 0x3B && FormType(ref) != 0x3C))  // Character, Creature references
        return false;
    int rel = 0;
    return ((bool(__thiscall*)(void*, bool))(*(UInt32**)ref)[0x22C / 4])(ref, false) || ((bool(__thiscall*)(void*, void*, bool, int*, bool))0x008b06d0)(ref, p, false, &rel, false);
}

// New Vegas's pick: the hit fraction (0..1, 1 clear) of the ray from -> to for the player (its own capsule ignored)
float PickFraction(void* p, const float* from, const float* to, int layer)
{
    void* cell = p ? *(void**)((char*)p + 0x40) : nullptr;  // TESObjectREFR::parentCell
    if (!cell)
        return 1.f;
    // 16-byte aligned by hand: MinGW drops alignas on stack variables (the pick holds hkVector4s; deathanim.h)
    alignas(16) char pick_raw[0xC0 + 15], coll_raw[0xA0 + 15];
    char* pick = (char*)(((uintptr_t)pick_raw + 15) & ~(uintptr_t)15);
    char* coll = (char*)(((uintptr_t)coll_raw + 15) & ~(uintptr_t)15);
    ((void(__thiscall*)(void*))0x004a3c20)(pick);  // bhkPickData::bhkPickData
    UInt32 tmp = 0;
    UInt32 filter = *((UInt32 * (__thiscall*)(void*, UInt32*))0x00931ed0)(p, &tmp);  // the player's collision filter
    ((void(__thiscall*)(void*, int, UInt32*))0x009a7bc0)(coll, layer, &filter);     // the closest-hit collector
    ((void(__thiscall*)(void*, void*))0x0059ceb0)(pick, coll);
    UInt32 f2 = filter;
    ((void(__thiscall*)(UInt32*, int))0x004a39f0)(&f2, layer);  // the layer into the filter
    ((void(__thiscall*)(void*, UInt32))0x004a3f70)(pick, f2);
    ((void(__thiscall*)(void*, const float*))0x004a3da0)(pick, from);
    ((void(__thiscall*)(void*, const float*))0x004a3eb0)(pick, to);
    void* hit = ((void*(__thiscall*)(void*, void*))0x00553ee0)(cell, pick);  // TESObjectCELL's pick: the ref hit
    float frac = *(float*)(coll + 0x20);
    ((void(__thiscall*)(void*))0x0059cee0)(coll);
    ++g_picks;
    if (!(frac >= 0.f && frac <= 1.f))
        frac = 1.f;
    return frac < 1.f && ClearActor(p, hit) ? 1.f : frac;
}

inline float FracAlong(void* p, const float* from, const float* vec, int layer)
{
    float to[3] = {from[0] + vec[0], from[1] + vec[1], from[2] + vec[2]};
    return PickFraction(p, from, to, layer);
}

// F4's CalculatePickHitFraction for a line of fire (abProjectileLOS): CombatUtilities::CalculateProjectileLOS for the
// player with the gun's projectile, its maximum FLT_MAX. New Vegas's (0x009a6e90, cdecl: the actor, the projectile, a
// speed (0: the projectile's; FLT_MAX: no drop), start and end by value, the hit point, the hit ref, the hit fraction)
// casts on layer 6 (projectile) with the actor's filter, all hits, the projectile deciding which count (0x009c0d80);
// a projectile with gravity is cast in segments along its arc (none at FLT_MAX). It returns true on a hit.
float ProjectileFrac(void* p, const float* from, const float* vec)
{
    void* e = EquippedWeaponEntry(p);
    void* w = e ? *(void**)((char*)e + 8) : nullptr;
    void* proj = w && FormType(w) == kFormType_Weapon ? *(void**)((char*)w + 0x118) : nullptr;  // TESObjectWEAP's
    void* hitRef = nullptr;
    float frac = 1.f;
    bool hit = ((bool(__cdecl*)(void*, void*, float, float, float, float, float, float, float, float*, void**,
                                 float*))0x009a6e90)(p, proj, FLT_MAX, from[0], from[1], from[2], from[0] + vec[0],
                                                     from[1] + vec[1], from[2] + vec[2], nullptr, &hitRef, &frac);
    ++g_picks;
    if (!hit || !(frac >= 0.f && frac <= 1.f))
        return 1.f;
    return ClearActor(p, hitRef) ? 1.f : frac;
}

// a line of fire's hit fraction (F4: CalculatePickHitFraction(loc, vec, true))
inline float LofFrac(void* p, const float* from, const float* vec)
{
    return CV.projectileLOS ? ProjectileFrac(p, from, vec) : FracAlong(p, from, vec, CV.moveLayer);
}

// GetLineOfFireData (F4 0x140effd30): the camera's eye in x, y, the eye level over the feet in z; the view times dist
void LineOfFire(void* p, float dist, float* loc, float* vec)
{
    void* root = cam::CameraRoot();
    const float* P = Pos(p);
    if (root)
    {
        const float* R = cam::WorldRot(root);
        const float* C = cam::WorldPos(root);
        loc[0] = C[0];
        loc[1] = C[1];
        vec[0] = R[1] * dist;  // the root's Y column: forward
        vec[1] = R[4] * dist;
        vec[2] = R[7] * dist;
    }
    else
    {
        float h = Rot(p)[2], pt = Rot(p)[0];
        loc[0] = P[0];
        loc[1] = P[1];
        vec[0] = sinf(h) * cosf(pt) * dist;
        vec[1] = cosf(h) * cosf(pt) * dist;
        vec[2] = -sinf(pt) * dist;
    }
    loc[2] = P[2] + (Sneaking(p) ? g_crouchEye : g_standEye);
}

bool CanUseCover(void* p)
{
    if (!CV.enabled || !cam::CS.enabled || !p || *(UInt8*)((char*)p + 0x64C) != 0 || !WeaponDrawnNC(p))
        return false;
    int t = cam::CamWeaponType(p);
    return t >= 3 && t <= 9;  // the guns (pistols, rifles, automatics, launchers)
}

// F4's UpdateGunBlocked
void UpdateGunBlocked(void* p, float upd)
{
    float loc[3], vec[3];
    LineOfFire(p, CV.gunBlockedDist, loc, vec);
    if (g_cd.peekTimer >= 0.f)
    {
        const float* s = g_cd.state != kNone ? g_cd.peekLoc : g_cd.coverLoc;
        loc[2] = loc[2] - Pos(p)[2] + s[2];
        loc[0] = s[0];
        loc[1] = s[1];
    }
    g_lastFrac = LofFrac(p, loc, vec);
    bool blocked = g_lastFrac < 1.f;
    if (blocked == g_cd.blocked)
        g_cd.blockedTimer += upd;
    else
    {
        g_cd.blockedTimer = 0;
        g_cd.blocked = blocked;
    }
    if (g_cd.gunDown != g_cd.blocked && !IronSights(p))  // F4: only with the gun state neither sighted nor firing sighted
    {
        float th = g_cd.blocked ? CV.downDelay : CV.upDelay;
        if (th <= g_cd.blockedTimer || upd == 0.f)
            g_cd.gunDown = g_cd.blocked;
    }
}

// F4's CanEnterIronSights: false refuses the sights
bool CanEnterIronSights(void* p)
{
    if (!CanUseCover(p))
        return true;
    UpdateGunBlocked(p, 0.f);
    if (!g_cd.blocked)
        return true;
    float loc[3], vec[3];
    LineOfFire(p, CV.lofDist, loc, vec);
    // the view's right (view x up), level
    float side[3] = {vec[1], -vec[0], 0.f};
    float sl = sqrtf(side[0] * side[0] + side[1] * side[1]);
    if (sl < 1e-6f)
        return false;
    side[0] /= sl;
    side[1] /= sl;
    const float* P = Pos(p);
    g_cd.state = kNone;
    if (Sneaking(p))
    {
        // F4's GetStanceEyeLevel(standing): the stance's height less the head room over the eye now (Settings)
        float eye = CV.riseOverLow ? g_standEye : CV.stanceHeightStand - (CV.actorHeight - g_crouchEye);
        float st[3] = {loc[0], loc[1], P[2] + eye};
        if (LofFrac(p, st, vec) >= 1.f)
            g_cd.state = kOver;
    }
    int count = g_cd.state == kOver ? CV.overIntervals : CV.intervals;
    float m[3] = {P[0], P[1], P[2] + CV.moveHeight};
    float total = (float)count * CV.interval + CV.buffer;
    float sv[3] = {side[0] * total, side[1] * total, 0.f}, nsv[3] = {-sv[0], -sv[1], 0.f};
    float rightMax = FracAlong(p, m, sv, CV.moveLayer) * total - CV.buffer;
    float leftMax = FracAlong(p, m, nsv, CV.moveLayer) * total - CV.buffer;
    float farv[3] = {0, 0, 0};
    for (int i = 1; i <= count; ++i)
    {
        if (g_cd.state > kOver)
            break;
        float dist = (float)i * CV.interval;
        float fd = CV.buffer + dist;
        farv[0] = side[0] * fd;
        farv[1] = side[1] * fd;
        float a[3] = {loc[0] + side[0] * dist, loc[1] + side[1] * dist, loc[2]};
        float b[3] = {loc[0] + farv[0], loc[1] + farv[1], loc[2]};
        float c[3] = {loc[0] - side[0] * dist, loc[1] - side[1] * dist, loc[2]};
        float d[3] = {loc[0] - farv[0], loc[1] - farv[1], loc[2]};
        if (!(dist > rightMax) && LofFrac(p, a, vec) >= 1.f && LofFrac(p, b, vec) >= 1.f)
            g_cd.state = kRight;
        else if (!(dist > leftMax) && LofFrac(p, c, vec) >= 1.f && LofFrac(p, d, vec) >= 1.f)
            g_cd.state = kLeft;
    }
    if (g_cd.state == kNone)
        return false;
    for (int j = 0; j < 3; ++j)
    {
        g_cd.coverLoc[j] = P[j];
        g_cd.peekLoc[j] = g_cd.state == kOver ? P[j] : g_cd.state == kRight ? P[j] + farv[j] : P[j] - farv[j];
    }
    g_lastPeekDist = g_cd.state == kOver ? 0.f : sqrtf(farv[0] * farv[0] + farv[1] * farv[1]);
    g_cd.peekTimer = -FLT_MAX;
    return true;
}

// F4's EnterIronSights: the sights went in
void EnterIronSights(void* p)
{
    if (!CanUseCover(p))
        return;
    if (g_cd.state == kNone && (!CanEnterIronSights(p) || !g_cd.blocked))
        return;
    if (g_cd.state == kOver)
    {
        if (!g_overPressed)
            g_tapSneak = 1;  // stand up (the Sneak action)
        g_overPressed = false;
        ++g_overs;
    }
    else
    {
        g_cd.peekTimer = 0.f;
        ++g_peeks;
    }
}

// F4's ExitIronSights: the sights came out
void ExitIronSights(void* p)
{
    if (!CanUseCover(p) || g_cd.state == kNone)
        return;
    const float* P = Pos(p);
    float dx = P[0] - g_cd.peekLoc[0], dy = P[1] - g_cd.peekLoc[1];
    if (dx * dx + dy * dy < CV.maxMove * CV.maxMove)
    {
        if (g_cd.state != kOver)
            g_cd.peekTimer = 0.f;  // back to the cover position (state none: its target)
        else if (!Sneaking(p))
            g_tapSneak = 1;
    }
    else if (g_cd.state == kOver && !Sneaking(p))
    {
        float loc[3], vec[3];
        LineOfFire(p, CV.gunBlockedDist, loc, vec);
        loc[2] = P[2] + g_crouchEye;
        if (!(LofFrac(p, loc, vec) >= 1.f))
            g_tapSneak = 1;
    }
    g_cd.state = kNone;
    UpdateGunBlocked(p, 0.f);
}

// F4's UpdateCover's move, from movement.h's hook (Actor::Move for the player): adds the peek's step for this frame
// into the frame's move (the player's own frame, +Y forward, +X right, already times the frame's seconds)
void MoveAdd(void* p, float dt, float* v)
{
    if (!v || !p || p != Player() || dt <= 0.f || dt > 0.5f)
        return;
    if (!CanUseCover(p))
    {
        if (g_cd.blocked || g_cd.gunDown)
            g_cd.blocked = g_cd.gunDown = false;
        else
            g_cd.peekTimer = -FLT_MAX;
        return;
    }
    g_cd.updateTimer += dt;
    if (g_cd.updateTimer >= CV.updateTime)
    {
        UpdateGunBlocked(p, g_cd.updateTimer);
        g_cd.updateTimer = 0;
    }
    if (g_cd.peekTimer < 0.f)
        return;
    if (g_cd.peekTimer >= CV.peekTime)
    {
        g_cd.peekTimer = -FLT_MAX;
        return;
    }
    const float* s = g_cd.state == kNone ? g_cd.coverLoc : g_cd.peekLoc;
    float t = g_cd.peekTimer + dt;
    g_cd.peekTimer = t;
    float r = t / CV.peekTime;
    if (r >= 1.f)
        r = 1.f;
    const float* P = Pos(p);
    float wx = (s[0] - P[0]) * r, wy = (s[1] - P[1]) * r;
    float h = Rot(p)[2], ch = cosf(h), sh = sinf(h);
    v[0] += wx * ch - wy * sh;  // onto the player's right (cos h, -sin h)
    v[1] += wx * sh + wy * ch;  // and forward (sin h, cos h)
}

// every input poll (cam::OnPoll): the sights' refusal and the crouch's tap
inline UInt8 Bind(void* in, int ctrl, bool mouse) { return *((UInt8*)in + (mouse ? 0x1BB0 : 0x1B94) + ctrl); }
bool ControlHeld(void* in, int ctrl)
{
    UInt8 k = Bind(in, ctrl, false), m = Bind(in, ctrl, true);
    return (k != 0xFF && (KeyStates(in)[k] & 0x80)) || (m < 8 && (MouseButtons(in)[m] & 0x80));
}
void ControlSet(void* in, int ctrl, bool down)
{
    UInt8 k = Bind(in, ctrl, false), m = Bind(in, ctrl, true);
    if (k != 0xFF)
        KeyStates(in)[k] = down ? 0x80 : 0;
    else if (m < 8)
        MouseButtons(in)[m] = down ? 0x80 : 0;
}
const int kCtrlAim = 6, kCtrlSneak = 8;
void OnPoll(void* in)
{
    void* p = Player();
    if (!in || !life::CanAct(life::kMove | life::kFight | life::kSneak))
    {
        g_refuse = false;
        return;
    }
    if (g_tapSneak > 0)
    {
        ControlSet(in, kCtrlSneak, true);
        --g_tapSneak;
    }
    bool held = ControlHeld(in, kCtrlAim);
    if (held && !g_aimWas && !IronSights(p) && *(void**)((char*)p + 0x40))
    {
        g_refuse = !CanEnterIronSights(p);
        if (g_refuse)
            ++g_refused;
        else if (g_cd.state == kOver && Sneaking(p))
        {
            // F4 stands in EnterIronSights, in the frame the sights go in; New Vegas's sights edge only reaches
            // cam::Frame after this poll, so the Sneak press goes with this one (one poll sooner)
            ControlSet(in, kCtrlSneak, true);
            g_overPressed = true;
        }
    }
    if (!held)
        g_refuse = false;
    if (g_refuse)
    {
        UInt8 m = Bind(in, kCtrlAim, true), k = Bind(in, kCtrlAim, false);
        if (m < 8)
            MouseButtons(in)[m] = 0;
        if (k != 0xFF)
            KeyStates(in)[k] = 0;
    }
    g_aimWas = held;
}

// once a frame in the world (cam::Frame): the sights' edges, the eye heights, the lowered gun's ease
void Frame(void* p)
{
    double now = NowMs();
    float dt = g_lastFrameMs > 0 ? (float)((now - g_lastFrameMs) / 1000.0) : 0.f;
    g_lastFrameMs = now;
    if (dt > 0.1f)
        dt = 0.f;
    bool sights = IronSights(p);
    if (sights && !g_sightsWas)
        EnterIronSights(p);
    else if (!sights && g_sightsWas)
        ExitIronSights(p);
    g_sightsWas = sights;
    // the eye over the feet, standing and crouched (the stance's ease settled: within a unit of the last frame)
    static float lastEye = 0;
    void* root = cam::CameraRoot();
    if (root && *(UInt8*)((char*)p + 0x64C) == 0)
    {
        float e = cam::WorldPos(root)[2] - Pos(p)[2];
        if (fabsf(e - lastEye) < 0.5f && e > 20.f && e < 200.f)
        {
            float& eye = Sneaking(p) ? g_crouchEye : g_standEye;
            eye += (e - eye) * 0.1f;
        }
        lastEye = e;
    }
    float target = CV.gunDownPose && g_cd.gunDown && CanUseCover(p) ? 1.f : 0.f;
    float step = CV.downEase > 0.f ? dt / CV.downEase : 1.f;
    g_downW = g_downW < target ? (g_downW + step > target ? target : g_downW + step)
                               : (g_downW - step < target ? target : g_downW - step);
}

// the lowered gun's pose for LagFrame (yaw pitch roll deg, x y z units), smoothstepped
void DownPose(float* o)
{
    float w = g_downW * g_downW * (3.f - 2.f * g_downW);
    for (int i = 0; i < 6; ++i)
        o[i] = CV.downPose[i] * w;
}

void LoadSettings()
{
    CV.enabled = IniBool("Camera", "bCoverPeek", true);
    CV.gunDownPose = IniBool("Camera", "bCoverGunDown", true);
    CV.riseOverLow = IniBool("Camera", "bCoverRiseOverLow", false);
}

#ifdef NC_TESTBUS
// nc cam cover on|off | set KEY V | ray [DIST] | peek | state  (each prints the state)
int Verb(const std::vector<std::string>& t)
{
    void* p = Player();
    if (t.size() >= 4 && (t[3] == "on" || t[3] == "off"))
        CV.enabled = t[3] == "on";
    else if (t.size() >= 6 && t[3] == "set")
    {
        const std::string& k = t[4];
        float v = (float)atof(t[5].c_str());
        if (k == "gundown")
            CV.gunDownPose = v != 0.f;
        else if (k == "projlos")
            CV.projectileLOS = v != 0.f;
        else if (k == "riseOverLow")
            CV.riseOverLow = v != 0.f;
        else if (k == "moveLayer")
            CV.moveLayer = (int)v;
        else if (k == "peekTime")
            CV.peekTime = v;
        else if (k.size() == 5 && k.compare(0, 4, "down") == 0 && k[4] >= '0' && k[4] <= '5')
            CV.downPose[k[4] - '0'] = v;
    }
    else if (t.size() >= 4 && t[3] == "ray" && p)
    {
        float loc[3], vec[3];
        LineOfFire(p, t.size() >= 5 ? (float)atof(t[4].c_str()) : CV.gunBlockedDist, loc, vec);
        g_lastFrac = LofFrac(p, loc, vec);
        Log("cover: ray from %.1f %.1f %.1f along %.1f %.1f %.1f: %.3f", loc[0], loc[1], loc[2], vec[0], vec[1], vec[2],
            g_lastFrac);
    }
    else if (t.size() >= 4 && t[3] == "peek" && p)
    {
        bool ok = CanEnterIronSights(p);
        Log("cover: peek search %d: state %d, %.1f out", ok, g_cd.state, g_lastPeekDist);
    }
    modlab::Out("cover %s: state %d, blocked %d (frac %.3f), gun down %d (w %.2f), peek t %.3f, cover %.1f %.1f, peek "
                "%.1f %.1f (%.1f out), eye %.1f / %.1f, picks %u, peeks %u, overs %u, refused %u",
                CV.enabled ? "on" : "off", g_cd.state, g_cd.blocked, g_lastFrac, g_cd.gunDown, g_downW,
                g_cd.peekTimer < 0.f ? -1.f : g_cd.peekTimer, g_cd.coverLoc[0], g_cd.coverLoc[1], g_cd.peekLoc[0],
                g_cd.peekLoc[1], g_lastPeekDist, g_standEye, g_crouchEye, g_picks, g_peeks, g_overs, g_refused);
    return 1;
}

// values: coverstate coverblocked covergundown coverpeekt coverfrac coverpeekdist coverdownw coverstandeye
// covercroucheye coverpicks coverpeeks coverovers coverrefused coverx covery sneaking sights
bool Value(const std::string& prop, float& v)
{
    if (prop == "coverstate")
        v = (float)g_cd.state;
    else if (prop == "coverblocked")
        v = g_cd.blocked ? 1.f : 0.f;
    else if (prop == "covergundown")
        v = g_cd.gunDown ? 1.f : 0.f;
    else if (prop == "coverpeekt")
        v = g_cd.peekTimer < 0.f ? -1.f : g_cd.peekTimer;
    else if (prop == "coverfrac")
        v = g_lastFrac;
    else if (prop == "coverpeekdist")
        v = g_lastPeekDist;
    else if (prop == "coverdownw")
        v = g_downW;
    else if (prop == "coverstandeye")
        v = g_standEye;
    else if (prop == "covercroucheye")
        v = g_crouchEye;
    else if (prop == "coverpicks")
        v = (float)g_picks;
    else if (prop == "coverpeeks")
        v = (float)g_peeks;
    else if (prop == "coverovers")
        v = (float)g_overs;
    else if (prop == "coverrefused")
        v = (float)g_refused;
    else if (prop == "sneaking" && Player())
        v = Sneaking(Player()) ? 1.f : 0.f;
    else if (prop == "sights" && Player())
        v = IronSights(Player()) ? 1.f : 0.f;
    else if (prop == "coverx" || prop == "covery")
        v = g_cd.coverLoc[prop[5] - 'x'];
    else
        return false;
    return true;
}
#endif
}  // namespace cover
