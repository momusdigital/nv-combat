// arc.h: Fallout 4's grenade arc in New Vegas (10 Dec 2026). Notes and takes: arc/NOTES.md.
// Included by nvcombat.cpp after melee.h; the core calls Frame, Value and Verb. INI section [Arc] in NVCombat.ini.
//
// Hook sites taken: none in the game's code. One in Direct3D: the game's device's Present (IDirect3DDevice9 vtable
// slot 17; the device is NiDX9Renderer +0x288, and the renderer is found once as the .data pointer to an object whose
// vtable is NiDX9Renderer's, 0x010EE4BC), where the arc is drawn over the finished frame. Game functions called:
// TES::Pick 0x00458420 on *0x011DEA10, with a bhkPickData (constructor 0x004a3c20, from 0x004a3da0, to 0x004a3eb0,
// collision filter at +0x24: layer in the low 7 bits, the group not to hit in the high 16); the player's collision
// filter, MobileObject 0x00931ed0; MenuMode 0x00702360.
//
// Fallout 4 (1.10.163, arc/NOTES.md): MeleeThrowHandler::HandleEvent (0x140f498d0) creates the arc when the grenade
// comes into the hand on the Melee key's hold (weapon type 10, grenades only: no mines), if the perk entry point 0x85
// "Show Grenade Trajectory" says so (Demolition Expert rank 2). PerkUtilities' update (0x140ec7e60, each frame while
// CanShowTrajectory 0x140ec7d10: not sprinting, melee attacking, jumping, swimming or flying, no menu, VATS or
// workshop) aims fPerkGrenadeTrajectoryAimDistance (8192) ahead, finds where the projectile lands (its speed and
// gravity times the world's) and draws the exact parabola to that point, ending at the first thing it hits (no
// bounce), at most the projectile's speed times its timer long: a tube 2 units thick (fPerkGrenadeTrajectory
// SplineThickness, 12 sides), colour iPerkGrenadeTrajectorySplineColor 0x6BFC7D, led in from behind the launch point
// (kStartOff below); a soft green dot where it lands. Filmed (f4c, a4):
// it shows 0.46-0.54 s after the key's press and goes when the grenade leaves the hand (0.73 s after the release).
// When: HandleEvent creates it (PerkUtilities::CreateGrenadeTrajectory 0x140ec7bc0) in the same step that brings the
// grenade into the hand, once the key has been held fThrowDelay:Controls (0.3 s; the exe's Setting, value 0x3e99999a);
// the rest of the visible 0.46-0.54 s is the trajectory object's 3D loading in (a temporary reference of
// DAT_145a01568 whose model loads in the background) and the capture, which New Vegas has nothing to stand for.
//
// Here: the arc is New Vegas's own throw: the grenade's projectile (speed, gravity) launched as New Vegas launches it
// (measured: arc/NOTES.md, the launch fit), cut at the first thing a Havok ray along it hits (the projectile's
// collision layer, the player left out), at most the projectile's timer long. It shows for the quick throw (melee.h)
// from the moment the quick throw starts (melee.h: fThrowDelay held, F4's code) until the grenade leaves the hand
// (fShowDelay adds a delay after that, 0 by default), and for New Vegas's own grenade throw on the fire button (bTriggerThrow: F4 has no grenade in hand on the trigger; here the same arc while the throw is held)
// for grenades only (F4's type check). It is on for everyone (F4 needs the perk: bEnabled turns it off).
// APPROX(f4-arc-look): the tube is a flat ribbon (fWidth, F4's thickness, as its radius: 4 units across) with brighter
// edges and the dot a soft disc on the ground, matched to F4's frames, drawn over the frame (no depth test: the path
// already ends at what it hits). Drawn in Present because it needs no game objects, nothing in the save, and costs a
// few draw calls (the path: 0.03-0.08 ms a frame, in the lab).
#pragma once

namespace arc
{
struct Settings
{
    bool loaded = false;
    bool enabled = true;      // [Arc] bEnabled
    bool trigger = true;      // [Arc] bTriggerThrow: New Vegas's own grenade throw on the fire button too
    float showDelay = 0.f;    // [Arc] fShowDelay: an extra delay after F4's fThrowDelay (F4's code: none)
    float width = 2.f;        // [Arc] fWidth: units (F4's fPerkGrenadeTrajectorySplineThickness)
    float alpha = 1.f;        // [Arc] fAlpha: scales the look's opacity
    int layer = 6;            // the ray's collision layer (6: projectiles, the grenade's own)
} AS;

void LoadSettings()
{
    AS.enabled = IniBool("Arc", "bEnabled", true);
    AS.trigger = IniBool("Arc", "bTriggerThrow", true);
    AS.showDelay = (float)atof(IniStr("Arc", "fShowDelay", "0").c_str());
    AS.width = (float)atof(IniStr("Arc", "fWidth", "2.0").c_str());
    AS.alpha = (float)atof(IniStr("Arc", "fAlpha", "1.0").c_str());
    AS.loaded = true;
}

// ---------------------------------------------------------------------------------------------------
// Game facts (FalloutNV.exe 1.4.0.525)

// BGSProjectile: its data at +0x60 (ProjectileProperties: flags +0, gravity +4, speed +8, the alternate trigger's
// timer +0x20); TESObjectWEAP's projectile at +0x118
inline void* WeaponProjectile(void* weap) { return weap ? *(void**)((char*)weap + 0x118) : nullptr; }
inline float ProjGravity(void* proj) { return *(float*)((char*)proj + 0x64); }
inline float ProjSpeed(void* proj) { return *(float*)((char*)proj + 0x68); }
inline float ProjTimer(void* proj) { return *(float*)((char*)proj + 0x80); }
inline bool MenuMode() { return ((bool(__cdecl*)())0x00702360)(); }
// NiAVObject's world rotation (+0x68, row major) and translation (+0x8C)
inline float* NodeRot(void* o) { return (float*)((char*)o + 0x68); }
inline float* NodePos(void* o) { return (float*)((char*)o + 0x8C); }

// A Havok ray from a to b: the fraction along it where it first hits (1 when nothing), through TES::Pick
alignas(16) static unsigned char g_pick[0xC0];
float Pick(const float* a, const float* b, int layer)
{
    void* tes = *(void**)0x011DEA10;
    void* p = Player();
    if (!tes || !p)
        return 1.f;
    ((void(__thiscall*)(void*))0x004a3c20)(g_pick);
    ((void(__thiscall*)(void*, const float*))0x004a3da0)(g_pick, a);
    ((void(__thiscall*)(void*, const float*))0x004a3eb0)(g_pick, b);
    UInt32 pf = 0;
    ((UInt32*(__thiscall*)(void*, UInt32*))0x00931ed0)(p, &pf);
    *(UInt32*)(g_pick + 0x24) = (UInt32)(layer & 0x7F) | (pf & 0xFFFF0000u);
    void* hit = ((void*(__thiscall*)(void*, void*))0x00458420)(tes, g_pick);
    if (!hit)
        return 1.f;
    float f = *(float*)(g_pick + 0x40);
    return f >= 0.f && f <= 1.f ? f : 1.f;
}

// ---------------------------------------------------------------------------------------------------
// New Vegas's grenade launch (measured: arc/NOTES.md "Launch"; the lab nvarcfit1, nvarcgas, nvarcholy, nvarcchk1: 13 throws
// of frag, gas and Holy Frag grenades at pitches -20..+20): the projectile is created at the camera plus (19.7, 31.7,
// 13.5) in the camera's frame (right, forward, up; scatter under 1 unit) and leaves along the look at 0.4867 times the
// projectile's speed, then flies as a Havok body: gravity 635.3 units/s2 times the projectile's gravity, and linear
// damping 0.1 per second (dv/dt = g - 0.1 v). With these the path from the spawn point stays within 2.5 units of all
// 13 flights to the first bounce (without the damping: up to 20). APPROX(nv-grenade-launch): measured, not read from
// the decomp.
float kOffset[3] = {19.7f, 31.7f, 13.5f};
float kPitchUp = 0.f;       // degrees, + up
float kSpeedScale = 0.4867f;
float kGravity = 635.3f;    // units/s2 for gravity 1
float kDamping = 0.1001f;   // per second
// New Vegas's own throw (the grenade in hand, the fire button held; the lab nvarctrig1-3: 11 throws at -20..+10, landing
// 300-1300 units away): the grenade flies from the camera along the look 1.05 degrees lower, at the projectile's own
// speed (fit 1.003), with the same gravity and damping. Where the hand lets go moves from throw to throw (up to 120
// units along the throw, 0.5-11.5 to the right, between sessions), so this throw lands within about 27 units of the
// arc's end, not a few. APPROX(nv-grenade-launch).
const float kTrigOffset[3] = {0.f, 0.f, 0.f};
const float kTrigPitchUp = -1.05f;
const float kTrigSpeedScale = 1.0f;
bool g_trigModel = false;  // this frame's arc is for New Vegas's own throw

// The grenade's body: its centre stops this far above the ground it lands on (in the lab, nvarcchk1: the centre at the first
// bounce 8.45 and 8.8 above the ground straight below; frag grenade). The path is the centre's; each step is picked
// this far lower, so it stops where the grenade's underside meets the ground, and the dot is drawn on the ground.
float kRadius = 8.6f;

// The path: points every so often (the steps grow by 1.1, as F4's segments), ending at the first hit
const int kMaxPts = 96;
float g_pts[kMaxPts][3];
int g_n = 0;
bool g_hit = false;
float g_land[3];  // the ground under the end, where the dot goes
float g_disp[kMaxPts][3];  // the points drawn: the path, its start bent to F4's start offset
float g_start[3];          // F4's start offset from the camera, this frame
// F4 (0x140ec7e60, read 25 Dec) leads in to the real path with a Hermite curve of 10 points, in first person only: from
// fPerkGrenadeTrajectoryStartOffsetX/Y/Z = 44 BEHIND, 12 left, 16 below ITS launch point (its X is forward, Y left),
// setting out up (tangent 30) and arriving along the look (50). Its launch point comes from the held weapon's data
// (Actor::GetCurrentFireLocation 0x140e044d0); New Vegas's is 20 right and 14 above the eye, and that curve hung on it
// comes in from the upper right. APPROX(f4-arc-look): so the start here is a place off the bottom left of the screen,
// where F4's frames show it coming in, joined by a smoothstep; the path itself and its end are the real ones.
const float kStartOff[3] = {-44.f, 12.f, -16.f};  // right, forward, up of the camera; F4's three numbers, not its axes
const int kStartSegs = 10;
bool g_show = false;
UInt32 g_shown = 0, g_draws = 0;
double g_computeMs = 0;

void Launch(void* p, void* proj, float* p0, float* v0, float* ds)
{
    void* camN = SceneCamera();
    const float* c = camN ? NodePos(camN) : Pos(p);
    float pitch = Rot(p)[0] - (g_trigModel ? kTrigPitchUp : kPitchUp) / kRad2DegF, h = Rot(p)[2];
    float fwd[3] = {sinf(h) * cosf(pitch), cosf(h) * cosf(pitch), -sinf(pitch)};
    float right[3] = {cosf(h), -sinf(h), 0.f};
    float up[3] = {right[1] * fwd[2] - right[2] * fwd[1], right[2] * fwd[0] - right[0] * fwd[2],
                   right[0] * fwd[1] - right[1] * fwd[0]};
    float s = ProjSpeed(proj) * (g_trigModel ? kTrigSpeedScale : kSpeedScale);
    const float* o = g_trigModel ? kTrigOffset : kOffset;
    for (int i = 0; i < 3; ++i)
    {
        p0[i] = c[i] + right[i] * o[0] + fwd[i] * o[1] + up[i] * o[2];
        v0[i] = fwd[i] * s;
        // F4's start offset, in the camera's frame (it stays at the bottom left at any pitch, as in F4's frames)
        ds[i] = c[i] + right[i] * kStartOff[0] + fwd[i] * kStartOff[1] + up[i] * kStartOff[2];
    }
}

void Compute(void* p, void* proj)
{
    float p0[3], v0[3];
    Launch(p, proj, p0, v0, g_start);
    float g = ProjGravity(proj) * kGravity;
    float tMax = ProjTimer(proj) > 0.f ? ProjTimer(proj) : 5.f;
    memcpy(g_pts[0], p0, sizeof p0);
    g_n = 1;
    g_hit = false;
    float t = 0.f, dt = 0.02f;
    while (g_n < kMaxPts && t < tMax)
    {
        float t1 = std::min(tMax, t + dt);
        // p(t) = p0 + (gv / c) t + (v0 - gv / c) (1 - e^(-c t)) / c, gv = (0, 0, -g)
        float e = (1.f - expf(-kDamping * t1)) / kDamping;
        float q[3] = {p0[0] + v0[0] * e, p0[1] + v0[1] * e,
                      p0[2] - g / kDamping * t1 + (v0[2] + g / kDamping) * e};
        float a[3] = {g_pts[g_n - 1][0], g_pts[g_n - 1][1], g_pts[g_n - 1][2] - kRadius};
        float b[3] = {q[0], q[1], q[2] - kRadius};
        float f = Pick(a, b, AS.layer);
        for (int i = 0; i < 3; ++i)
            g_pts[g_n][i] = g_pts[g_n - 1][i] + (q[i] - g_pts[g_n - 1][i]) * f;
        ++g_n;
        if (f < 1.f)
        {
            g_hit = true;
            g_land[0] = g_pts[g_n - 1][0];
            g_land[1] = g_pts[g_n - 1][1];
            g_land[2] = g_pts[g_n - 1][2] - kRadius;
            break;
        }
        t = t1;
        dt *= 1.1f;
    }
    // the drawn points: the start moved to F4's offset, the move fading out over the first segments (by length, at
    // most half the path, so the end is always the real one)
    float len[kMaxPts];
    len[0] = 0.f;
    for (int i = 1; i < g_n; ++i)
    {
        float dx = g_pts[i][0] - g_pts[i - 1][0], dy = g_pts[i][1] - g_pts[i - 1][1], dz = g_pts[i][2] - g_pts[i - 1][2];
        len[i] = len[i - 1] + sqrtf(dx * dx + dy * dy + dz * dz);
    }
    float lb = std::min(len[std::min(kStartSegs, g_n - 1)], 0.5f * len[g_n - 1]);
    float mv[3] = {g_start[0] - g_pts[0][0], g_start[1] - g_pts[0][1], g_start[2] - g_pts[0][2]};
    for (int i = 0; i < g_n; ++i)
    {
        float u = lb > 0.f ? std::min(1.f, len[i] / lb) : 1.f;
        float w = 1.f - u * u * (3.f - 2.f * u);
        for (int k = 0; k < 3; ++k)
            g_disp[i][k] = g_pts[i][k] + mv[k] * w;
    }
}

// ---------------------------------------------------------------------------------------------------
// Drawing: over the finished frame in Present, projected through the scene camera's world-to-screen matrix
// (NiCamera +0x9C, 4x4 row major: x, y in -1..1 over w)

// Direct3D 9 through the device's vtable (d3d9.h can't be included inside the core's namespace): the slots and
// constants used, from the D3D9 headers
enum : int
{
    kGetBackBuffer = 18, kSetRenderTarget = 37, kGetRenderTarget = 38, kBeginScene = 41, kEndScene = 42,
    kSetViewport = 47, kGetViewport = 48, kSetRenderState = 57, kGetRenderState = 58, kGetTexture = 64,
    kSetTexture = 65, kGetTSS = 66, kSetTSS = 67, kDrawPrimitiveUP = 83, kSetVertexDecl = 87, kSetStream = 100, kGetStream = 101, kGetVertexDecl = 88,
    kSetFVF = 89, kGetFVF = 90, kSetVertexShader = 92, kGetVertexShader = 93, kSetPixelShader = 107,
    kGetPixelShader = 108,
};
struct Viewport
{
    DWORD x, y, w, h;
    float minZ, maxZ;
};
inline void** VT(void* o) { return *(void***)o; }
template <class R, class... A> inline R Call(void* o, int slot, A... a)
{
    return ((R(__stdcall*)(void*, A...))VT(o)[slot])(o, a...);
}
inline void Release(void* o)
{
    if (o)
        Call<ULONG>(o, 2);
}

typedef HRESULT(__stdcall* PresentFn)(void*, const RECT*, const RECT*, HWND, const void*);
PresentFn g_presentNext = nullptr;
void* g_dev = nullptr;
void* g_renderer = nullptr;

struct Vtx
{
    float x, y, z, rhw;
    DWORD c;
};

bool Project(const float* m, const float* w, float W, float H, float& sx, float& sy, float& depth)
{
    float hw = m[12] * w[0] + m[13] * w[1] + m[14] * w[2] + m[15];
    if (hw <= 1.f)
        return false;
    float bx = (m[0] * w[0] + m[1] * w[1] + m[2] * w[2] + m[3]) / hw;
    float by = (m[4] * w[0] + m[5] * w[1] + m[6] * w[2] + m[7]) / hw;
    sx = (bx * 0.5f + 0.5f) * W;
    sy = (1.f - (by * 0.5f + 0.5f)) * H;
    depth = hw;
    return true;
}

inline DWORD Col(float a, int r, int g, int b)
{
    int A = (int)(std::max(0.f, std::min(1.f, a * AS.alpha)) * 255.f + 0.5f);
    return ((DWORD)A << 24) | ((DWORD)r << 16) | ((DWORD)g << 8) | (DWORD)b;
}

// The look (APPROX(f4-arc-look), from F4's frames, arc/NOTES.md): iPerkGrenadeTrajectorySplineColor 0x6BFC7D, the
// tube's middle lighter than its edges; the dot a deeper green fading out
const int kR = 0x6B, kG = 0xFC, kB = 0x7D;
float kEdgeA = 0.75f, kMidA = 0.35f, kDotA = 0.9f, kDotR = 8.f;

void Draw(void* d)
{
    void* cam = SceneCamera();
    if (!cam || g_n < 2)
        return;
    const float* m = (const float*)((char*)cam + 0x9C);
    void* bb = nullptr;
    if (Call<HRESULT>(d, kGetBackBuffer, (UINT)0, (UINT)0, (int)0, &bb) < 0 || !bb)
        return;
    DWORD desc[8] = {};
    Call<HRESULT>(bb, 12, (void*)desc);  // IDirect3DSurface9::GetDesc: width, height at 6, 7
    float W = (float)desc[6], H = (float)desc[7];
    float fpx = 0.5f * W / std::max(0.01f, Frustum(cam)[1]);  // pixels per unit at unit depth
    // the strip: three vertices across each point (edge, middle, edge) drawn as two strips
    static Vtx a[kMaxPts * 2], b[kMaxPts * 2];
    int na = 0;
    float px[kMaxPts], py[kMaxPts], pw[kMaxPts];
    int k = 0;
    for (int i = 0; i < g_n; ++i)
    {
        float sx, sy, dep;
        if (!Project(m, g_disp[i], W, H, sx, sy, dep))
            continue;
        px[k] = sx;
        py[k] = sy;
        pw[k] = std::max(1.2f, 2.f * AS.width * fpx / dep);  // fWidth is F4's Thickness: the tube's radius
        ++k;
    }
    DWORD ce = Col(kEdgeA, kR, kG, kB), cm = Col(kMidA, kR, kG, kB);
    for (int i = 0; i < k; ++i)
    {
        int i0 = std::max(0, i - 1), i1 = std::min(k - 1, i + 1);
        float dx = px[i1] - px[i0], dy = py[i1] - py[i0];
        float l = sqrtf(dx * dx + dy * dy);
        if (l < 1e-3f)
            dx = 1.f, dy = 0.f, l = 1.f;
        float nx = -dy / l * pw[i] * 0.5f, ny = dx / l * pw[i] * 0.5f;
        a[na] = {px[i] + nx, py[i] + ny, 0.f, 1.f, ce};
        a[na + 1] = {px[i], py[i], 0.f, 1.f, cm};
        b[na] = {px[i], py[i], 0.f, 1.f, cm};
        b[na + 1] = {px[i] - nx, py[i] - ny, 0.f, 1.f, ce};
        na += 2;
    }
    // the dot where it lands: a fan, deeper green in the middle, fading out
    Vtx fan[26];
    int nf = 0;
    float sx, sy, dep;
    if (g_hit && Project(m, g_land, W, H, sx, sy, dep))
    {
        float r = std::max(4.f, kDotR * fpx / dep);
        fan[nf++] = {sx, sy, 0.f, 1.f, Col(kDotA, 0x30, 0xD0, 0x48)};
        for (int i = 0; i <= 24; ++i)
        {
            float an = i * 6.2831853f / 24.f;
            fan[nf++] = {sx + r * cosf(an), sy + r * sinf(an), 0.f, 1.f, Col(0.f, 0x50, 0xF0, 0x60)};
        }
    }
    // state: what is changed is put back. Render states: ZENABLE 7, ZWRITEENABLE 14, ALPHATESTENABLE 15, SRCBLEND 19
    // (SRCALPHA 5), DESTBLEND 20 (INVSRCALPHA 6), CULLMODE 22 (NONE 1), ALPHABLENDENABLE 27, FOGENABLE 28,
    // STENCILENABLE 52, LIGHTING 137, COLORWRITEENABLE 168, BLENDOP 171 (ADD 1), SCISSORTESTENABLE 174,
    // SRGBWRITEENABLE 194, SEPARATEALPHABLENDENABLE 206
    static const DWORD rs[][2] = {{7, 0},   {14, 0},  {15, 0},  {19, 5},   {20, 6},   {22, 1},   {27, 1},  {28, 0},
                                  {52, 0},  {137, 0}, {168, 0xF}, {171, 1}, {174, 0}, {194, 0}, {206, 0}};
    const int nrs = sizeof rs / sizeof rs[0];
    DWORD old[nrs];
    bool had[nrs], hadT[4], hadT1, hadTex, hadVS, hadPS, hadRT, hadVP, hadStream;  // read? if not (a device without reads), left alone
    for (int i = 0; i < nrs; ++i)
    {
        had[i] = Call<HRESULT>(d, kGetRenderState, rs[i][0], &old[i]) >= 0;
        Call<HRESULT>(d, kSetRenderState, rs[i][0], rs[i][1]);
    }
    // stage 0: COLOROP 1 / ALPHAOP 4 SELECTARG1 (2) of COLORARG1 2 / ALPHAARG1 5 DIFFUSE (0); stage 1 COLOROP DISABLE (1)
    static const DWORD tss[][2] = {{1, 2}, {2, 0}, {4, 2}, {5, 0}};
    DWORD oldT[4], oldT1 = 0;
    for (int i = 0; i < 4; ++i)
    {
        hadT[i] = Call<HRESULT>(d, kGetTSS, (DWORD)0, tss[i][0], &oldT[i]) >= 0;
        Call<HRESULT>(d, kSetTSS, (DWORD)0, tss[i][0], tss[i][1]);
    }
    hadT1 = Call<HRESULT>(d, kGetTSS, (DWORD)1, (DWORD)1, &oldT1) >= 0;
    Call<HRESULT>(d, kSetTSS, (DWORD)1, (DWORD)1, (DWORD)1);
    void *tex0 = nullptr, *vs = nullptr, *ps = nullptr, *decl = nullptr, *rt0 = nullptr, *vb = nullptr;
    UINT vbOff = 0, vbStride = 0;
    DWORD fvf = 0;
    Viewport vp0;
    hadTex = Call<HRESULT>(d, kGetTexture, (DWORD)0, &tex0) >= 0;
    hadVS = Call<HRESULT>(d, kGetVertexShader, &vs) >= 0;
    hadPS = Call<HRESULT>(d, kGetPixelShader, &ps) >= 0;
    Call<HRESULT>(d, kGetVertexDecl, &decl);
    Call<HRESULT>(d, kGetFVF, &fvf);
    hadRT = Call<HRESULT>(d, kGetRenderTarget, (DWORD)0, &rt0) >= 0;
    hadVP = Call<HRESULT>(d, kGetViewport, &vp0) >= 0;
    hadStream = Call<HRESULT>(d, kGetStream, (UINT)0, &vb, &vbOff, &vbStride) >= 0;  // DrawPrimitiveUP takes the stream away
    Call<HRESULT>(d, kSetTexture, (DWORD)0, (void*)nullptr);
    Call<HRESULT>(d, kSetVertexShader, (void*)nullptr);
    Call<HRESULT>(d, kSetPixelShader, (void*)nullptr);
    Call<HRESULT>(d, kSetFVF, (DWORD)(0x004 | 0x040));  // XYZRHW | DIFFUSE
    Call<HRESULT>(d, kSetRenderTarget, (DWORD)0, bb);
    Viewport vp = {0, 0, desc[6], desc[7], 0.f, 1.f};
    Call<HRESULT>(d, kSetViewport, &vp);
    if (Call<HRESULT>(d, kBeginScene) >= 0)
    {
        if (na >= 4)
        {
            Call<HRESULT>(d, kDrawPrimitiveUP, (int)5, (UINT)(na - 2), (const void*)a, (UINT)sizeof(Vtx));
            Call<HRESULT>(d, kDrawPrimitiveUP, (int)5, (UINT)(na - 2), (const void*)b, (UINT)sizeof(Vtx));
        }
        if (nf >= 3)
            Call<HRESULT>(d, kDrawPrimitiveUP, (int)6, (UINT)(nf - 2), (const void*)fan, (UINT)sizeof(Vtx));
        Call<HRESULT>(d, kEndScene);
        ++g_draws;
    }
    if (hadRT)
        Call<HRESULT>(d, kSetRenderTarget, (DWORD)0, rt0);
    if (hadVP)
        Call<HRESULT>(d, kSetViewport, &vp0);
    if (hadVS)
        Call<HRESULT>(d, kSetVertexShader, vs);
    if (hadPS)
        Call<HRESULT>(d, kSetPixelShader, ps);
    if (decl)
        Call<HRESULT>(d, kSetVertexDecl, decl);
    else
        Call<HRESULT>(d, kSetFVF, fvf);
    if (hadTex)
        Call<HRESULT>(d, kSetTexture, (DWORD)0, tex0);
    for (int i = 0; i < 4; ++i)
        if (hadT[i])
            Call<HRESULT>(d, kSetTSS, (DWORD)0, tss[i][0], oldT[i]);
    if (hadT1)
        Call<HRESULT>(d, kSetTSS, (DWORD)1, (DWORD)1, oldT1);
    for (int i = 0; i < nrs; ++i)
        if (had[i])
            Call<HRESULT>(d, kSetRenderState, rs[i][0], old[i]);
    if (hadStream)
        Call<HRESULT>(d, kSetStream, (UINT)0, vb, vbOff, vbStride);
    for (void* u : {rt0, tex0, vs, ps, decl, bb, vb})
        Release(u);
}

HRESULT __stdcall PresentHook(void* d, const RECT* s, const RECT* t, HWND w, const void* r)
{
    if (g_show && d == g_dev)
        Draw(d);
    return g_presentNext(d, s, t, w, r);
}

// The renderer: NiDX9Renderer's own pointer at 0x011C73B4 (found by looking for its vtable 25 Dec 2026), checked by that vtable
void* FindRenderer()
{
    void* r = *(void**)0x011C73B4;
    return r && *(UInt32*)r == 0x010EE4BC ? r : nullptr;
}

bool InstallPresent()
{
    static int tries = 0;
    if (g_presentNext && g_renderer)  // the game made its device again: the same class, so the hook is in, but another object
    {
        void* now = *(void**)((char*)g_renderer + 0x288);
        if (now && now != g_dev && (*(void***)now)[17] == (void*)&PresentHook)
            g_dev = now;
    }
    if (g_presentNext || tries > 3)
        return g_presentNext != nullptr;
    ++tries;
    g_renderer = FindRenderer();
    if (!g_renderer)
    {
        Log("arc: no renderer found");
        return false;
    }
    g_dev = *(void**)((char*)g_renderer + 0x288);
    if (!g_dev)
        return false;
    void** vt = *(void***)g_dev;
    DWORD old;
    if (!VirtualProtect(&vt[17], 4, PAGE_EXECUTE_READWRITE, &old))
        return false;
    g_presentNext = (PresentFn)vt[17];
    vt[17] = (void*)&PresentHook;
    VirtualProtect(&vt[17], 4, old, &old);
    Log("arc: renderer %p, device %p, Present %p hooked", g_renderer, g_dev, (void*)g_presentNext);
    return true;
}

// ---------------------------------------------------------------------------------------------------
// When it shows, and the flight log (test builds' probe)

bool g_force = false;     // test builds: nc arc force on
UInt32 g_seenShots = 0;   // the core's shot count already looked at
double g_trigStart = -1;  // New Vegas's own throw: when its throw group began (-1: not throwing)
UInt32 g_trigShots = 0;
struct Fly
{
    UInt32 ref = 0;
    double t0 = 0;
} g_fly;

// the grenade to draw for: the quick throw's (melee.h), or the grenade in hand being thrown on the fire button
void* ShowFor(void* p)
{
    using namespace melee;
    double now = NowMs();
    g_trigModel = false;
    if (g_phase == kThrowEquip || g_phase == kThrowHold || g_phase == kThrowAttack)
    {
        void* w = g_grenadeForm;
        // F4 (MeleeThrowHandler::HandleEvent): the arc comes with the grenade, at fThrowDelay held: this phase
        if (WeaponType(w) == 10 && g_shotCount == g_shotsAtThrow &&
            now - g_keyDownMs >= (MES.throwDelay + AS.showDelay) * 1000.0)
            return w;
        return nullptr;
    }
    void* w = WeaponFormInHand(p);
    bool throwing = AS.trigger && WeaponType(w) == 10 && IsThrowGroup(SlotGroup(LogicAnim(p), 4));
    if (!throwing)
    {
        g_trigStart = -1;
        return nullptr;
    }
    if (g_trigStart < 0)
    {
        g_trigStart = now;
        g_trigShots = g_shotCount;
    }
    g_trigModel = true;
    // F4 has no arc on the trigger: the same hold as the Melee key's (fThrowDelay) from New Vegas's throw group
    return g_shotCount == g_trigShots && now - g_trigStart >= (MES.throwDelay + AS.showDelay) * 1000.0 ? w : nullptr;
}

void Frame(void* p)
{
    if (!AS.loaded)
        LoadSettings();
    if (AS.enabled)
        InstallPresent();
    void* w = p && AS.enabled ? ShowFor(p) : nullptr;
    if (g_force && p)
    {
        w = melee::PickGrenade(p);
        g_trigModel = false;
        if (melee::WeaponType(w) != 10)
            w = nullptr;
    }
    bool ok = w && !MenuMode() && !tp::InVats() && !mv_Sprinting() && !mv::g_airborne;
    void* proj = ok ? WeaponProjectile(w) : nullptr;
    if (proj)
    {
        double t0 = WallMs();
        Compute(p, proj);
        g_computeMs = WallMs() - t0;
        if (!g_show)
            ++g_shown;
    }
    g_show = proj != nullptr;
    // the probe: the arc's end, and each player projectile's flight for 3 s (the launch fit, arc/NOTES.md)
    if (!g_probe)
        return;
    if (g_show)
        fprintf(g_probe, "arc\t%u\t%.1f\t%d\t%d\t%.1f\t%.1f\t%.1f\t%.3f\t%.1f\t%.1f\t%.1f\n", g_frame, NowMs(), g_n,
                g_hit ? 1 : 0, g_pts[g_n - 1][0], g_pts[g_n - 1][1], g_pts[g_n - 1][2], g_computeMs, g_pts[0][0],
                g_pts[0][1], g_pts[0][2]);
    if (g_shotCount != g_seenShots)
    {
        g_seenShots = g_shotCount;
        const ShotEvent& e = g_ring[(g_ringHead.load() - 1) % kRing];
        void* base = LookupForm(e.projBase);
        void* camN = SceneCamera();
        const float* c = camN ? NodePos(camN) : Pos(p);
        g_fly.ref = e.projRef;
        g_fly.t0 = NowMs();
        fprintf(g_probe, "arc_launch\t%u\t%.1f\t%08X\t%08X\t%.2f\t%.3f\t%.3f\t%.2f\t%.2f\t%.2f\t%.4f\t%.4f\t%.2f\t%.2f\t%.2f\n",
                g_frame, NowMs(), e.projRef, e.projBase, base ? ProjSpeed(base) : -1.f, base ? ProjGravity(base) : -1.f,
                base ? ProjTimer(base) : -1.f, c[0], c[1], c[2], Rot(p)[0], Rot(p)[2], e.projPos[0], e.projPos[1],
                e.projPos[2]);
    }
    if (g_fly.ref)
    {
        void* r = LookupForm(g_fly.ref);
        if (!r || NowMs() - g_fly.t0 > 3000.0)
            g_fly.ref = 0;
        else
            fprintf(g_probe, "arc_fly\t%u\t%.1f\t%08X\t%.2f\t%.2f\t%.2f\n", g_frame, NowMs(), g_fly.ref, Pos(r)[0],
                    Pos(r)[1], Pos(r)[2]);
    }
}

#ifdef NC_TESTBUS
// get player arcshow | arcn | archit | arcx | arcy | arcz | arcdraws | arcshown
bool Value(void* a, const std::string& prop, float& v)
{
    if (prop == "arcshow")
        v = g_show ? 1.f : 0.f;
    else if (prop == "arcn")
        v = (float)g_n;
    else if (prop == "archit")
        v = g_hit ? 1.f : 0.f;
    else if (prop == "arcx" || prop == "arcy" || prop == "arcz")
        v = g_n ? g_pts[g_n - 1][prop[3] - 'x'] : 0.f;
    else if (prop == "arcdraws")
        v = (float)g_draws;
    else if (prop == "arcshown")
        v = (float)g_shown;
    else
        return false;
    return true;
}

// test bus: "nc arc ..." (t[0] == "nc"); 1 if handled
//   nc arc [on|off]              the switch, and the state
//   nc arc force on|off          draw the arc for the grenade carried now, without a throw (frames of the look)
//   nc arc pick X Y Z X Y Z      a Havok ray (the arc's layer): the fraction where it hits
//   nc arc model OX OY OZ PITCHUP GRAV SPEEDSCALE   the launch model (the fit's numbers)
//   nc arc radius R / damping C  the grenade body's radius, the flight's linear damping
//   nc arc delay S               fShowDelay: seconds after F4's fThrowDelay (0 = F4; 0.2 = the old 0.5 s stand-in)
//   nc arc look EDGEA MIDA DOTA DOTR WIDTH   the look
int Verb(const std::vector<std::string>& t)
{
    if (t[1] != "arc")
        return 0;
    if (!AS.loaded)
        LoadSettings();
    if (t.size() >= 3 && (t[2] == "on" || t[2] == "off"))
        AS.enabled = t[2] == "on";
    else if (t.size() >= 4 && t[2] == "force")
        g_force = t[3] == "on";
    else if (t.size() >= 9 && t[2] == "pick")
    {
        float a[3], b[3];
        for (int i = 0; i < 3; ++i)
            a[i] = (float)atof(t[3 + i].c_str()), b[i] = (float)atof(t[6 + i].c_str());
        float f = Pick(a, b, t.size() >= 10 ? atoi(t[9].c_str()) : AS.layer);
        modlab::Out("arc pick: %.4f (%.1f %.1f %.1f)", f, a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f,
                    a[2] + (b[2] - a[2]) * f);
        return 1;
    }
    else if (t.size() >= 9 && t[2] == "model")
    {
        kSpeedScale = (float)atof(t[8].c_str());
        for (int i = 0; i < 3; ++i)
            kOffset[i] = (float)atof(t[3 + i].c_str());
        kPitchUp = (float)atof(t[6].c_str());
        kGravity = (float)atof(t[7].c_str());
    }
    else if (t.size() >= 4 && t[2] == "delay")
        AS.showDelay = (float)atof(t[3].c_str());
    else if (t.size() >= 4 && t[2] == "radius")
        kRadius = (float)atof(t[3].c_str());
    else if (t.size() >= 4 && t[2] == "damping")
        kDamping = std::max(1e-4f, (float)atof(t[3].c_str()));
    else if (t.size() >= 8 && t[2] == "look")
    {
        kEdgeA = (float)atof(t[3].c_str());
        kMidA = (float)atof(t[4].c_str());
        kDotA = (float)atof(t[5].c_str());
        kDotR = (float)atof(t[6].c_str());
        AS.width = (float)atof(t[7].c_str());
    }
    else if (t.size() >= 4 && t[2] == "layer")
        AS.layer = atoi(t[3].c_str());
    modlab::Out("arc %s: show %d (%u times, %u draws), %d points, hit %d, end %.1f %.1f %.1f, %.3f ms; renderer %p "
                "device %p; model %.1f %.1f %.1f up %.2f g %.1f speed x%.3f; layer %d",
                AS.enabled ? "on" : "off", g_show ? 1 : 0, g_shown, g_draws, g_n, g_hit ? 1 : 0,
                g_n ? g_pts[g_n - 1][0] : 0.f, g_n ? g_pts[g_n - 1][1] : 0.f, g_n ? g_pts[g_n - 1][2] : 0.f,
                g_computeMs, g_renderer, g_dev, kOffset[0], kOffset[1], kOffset[2], kPitchUp, kGravity,
                kSpeedScale, AS.layer);
    return 1;
}
#endif
}  // namespace arc
