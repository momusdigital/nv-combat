// fpanim.h: Fallout 4's own first-person animations in New Vegas, from the converter's install-time output
// (10 Dec 2026; anim/README.md). Included by nvcombat.cpp before camera.h (camera.h calls it).
//
// Hook sites taken: none. camera.h calls Start from its DamageHook (a staggering hit), ApplyView from RootUpdateHook
// (the camera root's update, after UpdateCamera set its local transform) and ArmsPose from LagFrame (added to the gun
// pose it turns Bip01 Rotate by, like cover.h's DownPose), and for the quick throw (melee.h's ThrowHold/ThrowPlay)
// ThrowSample + ThrowGunPose in LagFrame and ThrowArm after its update.
//
// The gun-out stagger. Fallout 4 (1.10.163): a hit with a stagger (CombatFormulas::CalcStagger 0x140660220, ported in
// camera.h) on a player with a gun drawn plays an additive first-person `Common\Stagger*Add` clip; its view is the
// first-person skeleton's Camera node (FirstPersonState::GetTranslation 0x141243ba0 takes the node's world position,
// FirstPersonState::Update builds the camera root from it), so the clip moves the view, and the body (COM) carries the
// arms and the gun. anim/stagger_build.py turns each clip into the view's move (rotation and shift in the camera's own
// axes) and the body's (a turn and the shift it gives the camera's point) per 1/30 s; the table is built at install from
// the player's own Fallout 4 (Data\NVSE\Plugins\NVCombatFPStagger.tsv) and never shipped. Without it New Vegas keeps
// the stand-in (camera.h's 0.9 / 0.35 s shake, APPROX(f4-gun-stagger-camera)).
// APPROX(f4-stagger-pick): which clip plays. F4's behaviour graph picks (not read: Character_FirstPersonBase.hkx); here
// magnitude 1 Small, 2 Medium, 3-4 Large, Back for a hit from the front half and Forward from behind (F4 has Forward
// Small and Medium only: Medium for 2-4), the Alt variant every other time.
// APPROX(f4-stagger-root-motion): the Large clips' root motion (StaggerBackLarge walks the character ~200 units) does not
// move New Vegas's player; only the view's and the body's moves against it play.
#pragma once

namespace fpp  // fppose.h
{
bool HasStagger(const char* name);                                    // the gun in hand's own clip is in the pose table
bool StaggerView(const char* name, float t, float* R, float* T);      // what it does to the view at T seconds
bool ViewOn();
bool View(float* R, float* T);                                        // the view's own motion in the pose clips
}
namespace cam
{
void* Camera1st();  // camera.h: the first-person skeleton's camera bone
}
namespace fpa
{
struct Frame
{
    float vR[9], vT[3];   // the view: rotation (row major, camera axes X right, Y forward, Z up) and shift (units)
    float aA[3], aT[3];   // the body: yaw pitch roll (camera.h's gun turn), the camera point's shift (units)
};
struct ClipData
{
    std::string name;
    float duration = 0;
    std::vector<Frame> f;
};
std::vector<ClipData> g_clips;
bool g_loaded = false;
bool g_on = true;           // [FPAnim] bStagger: F4's clips when the table is installed (0: the shake stand-in)
float g_viewScale = 1.f;    // [FPAnim] fStaggerViewScale, fStaggerArmsScale: 1 = F4's
float g_armsScale = 1.f;
// [FPAnim] fStaggerViewMove: how much of the clip's view shift to play. 0 by default: APPROX(f4-stagger-view-move).
// Measured in F4 (f4c, 10 Dec, the Camera node watched through `player.sae staggerBackSmall` etc.): the node turns as
// the clips say but hardly moves (BackSmall and BackMedium under 1 unit, LargeAlt 12 up) except ForwardMedium (70
// forward: its root motion); the clips' own shifts against their Root (13-86 units) are not what F4 shows.
float g_viewMove = 0.f;
bool g_exact = false;     // [FPAnim] bStaggerExact: the clips read as Fallout 4 adds them (see Exact)
bool g_playExact = false; // the clip playing is such a one
bool g_armsExact = true;  // [FPAnim] bStaggerArmsExact (see ArmsTurn)
int g_clip = -1;            // playing, or -1
unsigned g_blocked = 0;     // hits that came while a clip played (F4: no new stagger while staggered)
double g_startMs = 0;
UInt32 g_started = 0;
float g_cur[6] = {}, g_curView[12] = {};  // this frame's arms (yaw pitch roll x y z) and view (R, T), for the probe

void Load()
{
    if (g_loaded)
        return;
    g_loaded = true;
    g_on = IniBool("FPAnim", "bStagger", true);
    g_viewScale = (float)atof(IniStr("FPAnim", "fStaggerViewScale", "1.0").c_str());
    g_armsScale = (float)atof(IniStr("FPAnim", "fStaggerArmsScale", "1.0").c_str());
    g_viewMove = (float)atof(IniStr("FPAnim", "fStaggerViewMove", "0.0").c_str());
    g_armsExact = IniBool("FPAnim", "bStaggerArmsExact", true);
    g_exact = IniBool("FPAnim", "bStaggerExact", false);
    std::string path = g_dir + "Data\\NVSE\\Plugins\\NVCombatFPStagger.tsv";
    FILE* f = fopen(path.c_str(), "r");
    if (!f)
    {
        Log("fpanim: no %s (run the converter's install step, anim/README.md): the gun-out stagger keeps the shake",
            path.c_str());
        return;
    }
    char line[2048];
    while (fgets(line, sizeof line, f))
    {
        if (!strncmp(line, "clip\t", 5))
        {
            ClipData c;
            char name[128] = "";
            sscanf(line + 5, "%127s %f", name, &c.duration);
            c.name = name;
            g_clips.push_back(c);
        }
        else if (!strncmp(line, "f\t", 2) && !g_clips.empty())
        {
            float v[19];  // t, view R (9) and T (3), arms angles (3) and T (3)
            int n = 0;
            char* s = line + 2;
            while (n < 19)
            {
                char* e;
                v[n] = strtof(s, &e);
                if (e == s)
                    break;
                ++n;
                s = e;
            }
            if (n < 19)
                continue;
            Frame fr;
            memcpy(fr.vR, v + 1, sizeof fr.vR);
            memcpy(fr.vT, v + 10, sizeof fr.vT);
            memcpy(fr.aA, v + 13, sizeof fr.aA);
            memcpy(fr.aT, v + 16, sizeof fr.aT);
            g_clips.back().f.push_back(fr);
        }
    }
    fclose(f);
    Log("fpanim: %u gun-out stagger clips (%u frames in the first) from %s", (unsigned)g_clips.size(),
        g_clips.empty() ? 0u : (unsigned)g_clips[0].f.size(), path.c_str());
}

int Find(const char* name)
{
    for (size_t i = 0; i < g_clips.size(); ++i)
        if (g_clips[i].name == name)
            return (int)i;
    return -1;
}

// a staggering hit on the player (camera.h's DamageHook, the gun drawn, first person): true when F4's clip plays
int g_mag = 0;  // the playing clip's magnitude
bool Start(int stagger, void* attacker)
{
    Load();
    void* p = Player();
    if (!g_on || g_clips.empty() || stagger <= 0 || !p || *(UInt8*)((char*)p + 0x64C) != 0)
        return false;
    // F4's Actor::Stagger (0x140da6a40) does nothing while the actor is staggered (ActorState flags2 0x200, set by
    // SetStaggered): StaggeredStopHandler (0x140f6b9d0) clears it on the graph's stagger stop at the clip's end, or
    // the process timer at +0x45c, set to fStaggerMaxDuration (3.0) by 0x140e79d90, runs out (0x140e7d000). So a hit
    // during a playing clip neither restarts it nor shakes (true: handled), whatever its magnitude.
    // How long: the clip's length capped at 3.0 s, but magnitude 1 0.50 s, F4's measured staggerStop for the player
    // (12 Dec, run d: 0.19-0.61 s, median 0.50, 29 staggers): APPROX(flinch-busy-window)
    float busy = g_clip >= 0 ? (g_clips[g_clip].duration < 3.f ? g_clips[g_clip].duration : 3.f) : 0.f;
    if (g_clip >= 0 && g_mag == 1 && busy > 0.50f)
        busy = 0.50f;
    if (g_clip >= 0 && NowMs() - g_startMs < 1000.0 * busy)
    {
        ++g_blocked;
        if (g_probe)
            fprintf(g_probe, "fpstagger_blocked\t%u\t%.1f\t%d\t%s\n", g_frame + 1, NowMs(), stagger, g_clips[g_clip].name.c_str());
        return true;
    }
    // Fallout 4's pick: its IDLE records under ActionStaggerRoot (0004F509), first match wins. The direction is a part of a
    // turn, 0 from ahead: 0.33 to 0.66 is behind (119 degrees, not half the circle); the Alt clip by a random draw
    bool front = true;
    if (attacker)
    {
        float dx = Pos(attacker)[0] - Pos(p)[0], dy = Pos(attacker)[1] - Pos(p)[1];
        float dir = (atan2f(dx, dy) - Rot(p)[2]) / 6.2831853f;  // heading: 0 north (+y), clockwise
        dir -= floorf(dir);
        front = !(dir > 0.33f && dir < 0.66f);
    }
    bool alt = RandRange(0.f, 1.f) < 0.5f;
    const char* name;
    if (front)
        name = stagger == 1 ? (alt ? "StaggerBackSmallAltAdd" : "StaggerBackSmallAdd")
             : stagger == 2 ? (alt ? "StaggerBackMediumAltAdd" : "StaggerBackMediumAdd")
                            : (alt ? "StaggerBackLargeAltAdd" : "StaggerBackLargeAdd");
    else
        name = stagger == 1 ? "StaggerForwardSmallAdd" : "StaggerForwardMediumAdd";
    int c = Find(name);
    if (c < 0)
        return false;
    g_clip = c;
    g_mag = stagger;
    g_playExact = g_exact && g_armsExact && fpp::HasStagger(name);
    g_startMs = NowMs();
    ++g_started;
    if (g_probe)
        fprintf(g_probe, "fpstagger\t%u\t%.1f\t%d\t%s\t%d\n", g_frame + 1, g_startMs, stagger, name, front ? 1 : 0);
    return true;
}

// this frame's sample of the playing clip (linear between its 1/30 s frames); false when none plays
bool Sample(Frame& out)
{
    if (g_clip < 0)
        return false;
    const ClipData& c = g_clips[g_clip];
    float t = (float)((NowMs() - g_startMs) / 1000.0);
    if (t >= c.duration || c.f.empty())
    {
        g_clip = -1;
        memset(g_cur, 0, sizeof g_cur);
        return false;
    }
    float x = t * 30.f;
    int k = (int)x;
    if (k >= (int)c.f.size() - 1)
        k = (int)c.f.size() - 2;
    if (k < 0)
        k = 0;
    float u = x - k;
    if (u > 1.f)
        u = 1.f;
    const Frame& a = c.f[k];
    const Frame& b = c.f[k + 1 < (int)c.f.size() ? k + 1 : k];
    const float* pa = (const float*)&a;
    const float* pb = (const float*)&b;
    float* po = (float*)&out;
    for (int i = 0; i < (int)(sizeof(Frame) / sizeof(float)); ++i)
        po[i] = pa[i] + (pb[i] - pa[i]) * u;
    if (g_playExact)
        fpp::StaggerView(c.name.c_str(), t, out.vR, out.vT);
    return true;
}
// The table above (stagger_build.py) was made from clips whose positions the converter had wrong (anim/f4add.py): the
// view's turn is right, its shift and the gun's own move in the view are not, so the shift is off (fStaggerViewMove 0)
// and the gun rides the view. bStaggerExact plays the pose table's clips instead: the view's turn and shift, and the gun's
// own motion on it (up to 17 deg in StaggerForwardMedium), through the pose layer (fppose.h). Off by default: the creator
// chose the staggers as they were. APPROX(f4-stagger-root-motion): StaggerForwardMedium's 70 units forward (its Root
// track) stays out: the view would leave the player's body.
bool Exact() { return g_clip >= 0 && g_playExact; }
float ViewMove() { return Exact() ? 1.f : g_viewMove; }

// a rotation scaled toward identity (s in 0..1+), about its own axis
void ScaleRot(const float* R, float s, float* o)
{
    float c = (R[0] + R[4] + R[8] - 1.f) * 0.5f;
    c = c > 1.f ? 1.f : c < -1.f ? -1.f : c;
    float ang = acosf(c);
    float ax[3] = {R[7] - R[5], R[2] - R[6], R[3] - R[1]};
    float n = sqrtf(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]);
    if (n < 1e-6f || ang < 1e-6f)
    {
        float I[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
        memcpy(o, I, sizeof I);
        return;
    }
    for (int i = 0; i < 3; ++i)
        ax[i] /= n;
    float a = ang * s, sa = sinf(a), ca = cosf(a), t = 1.f - ca;
    float x = ax[0], y = ax[1], z = ax[2];
    float m[9] = {t * x * x + ca, t * x * y - sa * z, t * x * z + sa * y, t * x * y + sa * z, t * y * y + ca,
                  t * y * z - sa * x, t * x * z - sa * y, t * y * z + sa * x, t * z * z + ca};
    memcpy(o, m, sizeof m);
}

// camera.h's RootUpdateHook, before the camera root's update: the view's move on its local transform (rotate +0x34,
// row major; translate +0x58), in the root's own axes
// this frame's turn and move of the view, as ApplyView made them: the arms get the same (ArmsTurn)
bool g_viewHave = false, g_viewClip = false;
float g_viewR[9], g_viewT[3];
float g_viewF[9];  // Fallout 4's part of it alone: the turn off the look (ShotWithView)

// New Vegas's own clips turn the view, too: its camera is Camera1st's turn (0x0094ae40), which its landing clip pitches by up
// to 2 degrees (take vw1, 25 Dec). Under Fallout 4's view that comes off: X, in the camera root's axes, takes the root to the
// look the game keeps (heading 0x011e076c, pitch 0x011e0764; 0x011e0770: the part of the pitch the bone's parent already has,
// 0x00952290), the camera's shake kept. Not in its equips (actions 0, 1), reloads (9) and special idles (13), which are New
// Vegas's here with their own camera; a shot in the air leaves action 12 (waiting for the legs) until the landing.
float g_viewOwn = 0.f;
bool OwnView(void* root, float* X)
{
    void* p = Player();
    void* c1 = p ? cam::Camera1st() : nullptr;
    int act = p ? ((int(__thiscall*)(void*))0x008a7570)(p) : 0;
    bool want = c1 && fpp::ViewOn() && !*(UInt8*)((char*)p + 0x64C) && *(UInt32*)(0x011F2250 + 8) == 0 &&
                !((bool(__thiscall*)(void*))0x00933840)(p) && act != 0 && act != 1 && act != 9 && act != 13;
    static double last = 0;
    const double now = NowMs();
    const float step = (float)std::min(100.0, now - last) / 100.f;
    last = now;
    g_viewOwn = want ? std::min(1.f, g_viewOwn + step) : std::max(0.f, g_viewOwn - step);
    if (g_viewOwn <= 0.f || !c1)
        return false;
    const float h = *(float*)0x011e076c, q = *(float*)0x011e0764, b = -*(float*)0x011e0770;
    const float ch = cosf(h), sh = sinf(h), cq = cosf(q), sq = sinf(q), cb = cosf(b), sb = sinf(b);
    const float K[9] = {ch, sh * cq, sh * sq, -sh, ch * cq, ch * sq, 0.f, -sq, cq};
    const float *C = (const float*)((char*)c1 + 0x68), *L = (const float*)((char*)root + 0x34);
    float M[9], S[9], off[9], x[9], a[9];
    for (int i = 0; i < 3; ++i)
        M[i * 3] = C[i * 3], M[i * 3 + 1] = C[i * 3 + 1] * cb - C[i * 3 + 2] * sb, M[i * 3 + 2] = C[i * 3 + 1] * sb + C[i * 3 + 2] * cb;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
        {
            S[i * 3 + j] = M[i] * L[j] + M[3 + i] * L[3 + j] + M[6 + i] * L[6 + j];
            off[i * 3 + j] = M[i] * K[j] + M[3 + i] * K[3 + j] + M[6 + i] * K[6 + j];
        }
    if (off[0] + off[4] + off[8] < 2.6f)  // over 37 degrees: not a clip's sway
        return false;
    ScaleRot(off, g_viewOwn, x);
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            a[i * 3 + j] = S[i] * x[j] + S[3 + i] * x[3 + j] + S[6 + i] * x[6 + j];
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            X[i * 3 + j] = a[i * 3] * S[j] + a[i * 3 + 1] * S[3 + j] + a[i * 3 + 2] * S[6 + j];
    return true;
}

void ApplyView(void* root)
{
    memset(g_curView, 0, sizeof g_curView);
    Frame fr;
    float R[9], pR[9], pT[3];
    g_viewHave = false;
    g_viewClip = root && Sample(fr);
    bool pose = root && fpp::View(pR, pT);  // the stride's, a sprint's and a bash's own (fppose.h)
    if (!g_viewClip && !pose)
        return;
    g_viewHave = true;
    if (g_viewClip)
    {
        ScaleRot(fr.vR, g_viewScale, R);
        for (int i = 0; i < 3; ++i)
            fr.vT[i] *= ViewMove();
    }
    if (pose && g_viewClip)  // both: the stagger's, then the pose's on it
    {
        float a[9];
        for (int i = 0; i < 3; ++i)
        {
            fr.vT[i] += R[i * 3] * pT[0] + R[i * 3 + 1] * pT[1] + R[i * 3 + 2] * pT[2];
            for (int j = 0; j < 3; ++j)
                a[i * 3 + j] = R[i * 3] * pR[j] + R[i * 3 + 1] * pR[3 + j] + R[i * 3 + 2] * pR[6 + j];
        }
        memcpy(R, a, sizeof R);
    }
    else if (pose)
        memcpy(R, pR, sizeof R), memcpy(fr.vT, pT, sizeof pT);
    memcpy(g_viewF, R, sizeof R);
    float X[9];
    if (pose && OwnView(root, X))
    {
        float a[9], t[3];
        for (int i = 0; i < 3; ++i)
        {
            t[i] = X[i * 3] * fr.vT[0] + X[i * 3 + 1] * fr.vT[1] + X[i * 3 + 2] * fr.vT[2];
            for (int j = 0; j < 3; ++j)
                a[i * 3 + j] = X[i * 3] * R[j] + X[i * 3 + 1] * R[3 + j] + X[i * 3 + 2] * R[6 + j];
        }
        memcpy(R, a, sizeof R), memcpy(fr.vT, t, sizeof t);
    }
    memcpy(g_viewR, R, sizeof R);
    memcpy(g_viewT, fr.vT, sizeof g_viewT);
    float* L = (float*)((char*)root + 0x34);
    float* T = (float*)((char*)root + 0x58);
    float o[9];
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            o[i * 3 + j] = L[i * 3 + 0] * R[0 * 3 + j] + L[i * 3 + 1] * R[1 * 3 + j] + L[i * 3 + 2] * R[2 * 3 + j];
    for (int i = 0; i < 3; ++i)
        T[i] += (L[i * 3 + 0] * fr.vT[0] + L[i * 3 + 1] * fr.vT[1] + L[i * 3 + 2] * fr.vT[2]);
    memcpy(L, o, sizeof o);
    memcpy(g_curView, R, sizeof R);
    for (int i = 0; i < 3; ++i)
        g_curView[9 + i] = fr.vT[i];
}

// Fallout 4's shots leave along the drawn camera (Projectile::SetOriginAndDirection 0x140fcada0: the camera root's forward),
// New Vegas's along the player's look: a shot's heading and pitch (down +, radians) turned as ApplyView turned the view
bool ShotWithView(void* p, float& yaw, float& pitch)
{
    if (!g_viewHave || !p || *(UInt8*)((char*)p + 0x64C))
        return false;
    const float h = Rot(p)[2], q = Rot(p)[0], ch = cosf(h), sh = sinf(h), cq = cosf(q), sq = sinf(q);
    const float L[9] = {ch, sh * cq, sh * sq, -sh, ch * cq, ch * sq, 0.f, -sq, cq};  // the look: right, ahead, up as columns
    const float v[3] = {sinf(yaw) * cosf(pitch), cosf(yaw) * cosf(pitch), -sinf(pitch)};
    float d[3], e[3], w[3];
    for (int i = 0; i < 3; ++i)
        d[i] = L[i] * v[0] + L[3 + i] * v[1] + L[6 + i] * v[2];
    for (int i = 0; i < 3; ++i)
        e[i] = g_viewF[i * 3] * d[0] + g_viewF[i * 3 + 1] * d[1] + g_viewF[i * 3 + 2] * d[2];
    for (int i = 0; i < 3; ++i)
        w[i] = L[i * 3] * e[0] + L[i * 3 + 1] * e[1] + L[i * 3 + 2] * e[2];
    yaw = atan2f(w[0], w[1]);
    pitch = -asinf(w[2] > 1.f ? 1.f : w[2] < -1.f ? -1.f : w[2]);
    return true;
}

// camera.h's LagFrame: the arms and gun follow the view's turn (added to dp: yaw pitch roll deg, x y z units, the gun
// turn about the gun); gun: the gun point in the camera's frame (X right, Y forward, Z up). New Vegas's first-person
// arms don't hang from the camera root ApplyView turns, so they get the same turn about the camera's point.
// APPROX(f4-stagger-arms): in F4 (f4c frames 0.25 and 0.75 s into StaggerBackLargeAlt) the gun stays where it rests on
// screen while the view turns 47 deg; the clips' own body move against their Camera node (40-50 units) doesn't show in
// the game's blend, so only the view's turn is carried (fStaggerArmsScale 1 = the arms with the view).
// [FPAnim] bStaggerArmsExact (default 1; test: nc fpanim exact 0|1): the arms carried by the view's own rotation as a
// matrix, in the arms' parent's axes, about the eye (ArmsTurn, applied by camera.h's LagFrame after the gun's pose).
// The old way below (0) took the rotation apart into yaw / pitch / roll, applied them in the arms' parent's axes about
// the gun and added the gun's move from its offset to the camera root: right for the Small clips (the gun held to the
// scene camera within 1.5 units), off by 7-30 units for the Medium and Large ones (in the lab, stg_* takes, 13 Dec: no better
// than no carry for Medium, worse for Large; against the drawn view, Camera1st, 13-34 units).
// (g_armsExact declared with the scales above)
// the view's rotation this frame, scaled for the arms (row major, camera root axes); false when no clip plays
bool ArmsTurn(float* R, float* T)
{
    if (!g_viewHave || (g_viewClip && !g_armsExact))
        return false;
    ScaleRot(g_viewR, g_viewClip ? g_armsScale : 1.f, R);
    for (int i = 0; i < 3; ++i)
        T[i] = g_viewT[i] * (g_viewClip ? g_armsScale : 1.f);
    return true;
}

void ArmsPose(const float* gun, float* dp)
{
    if (g_armsExact)
        return;
    Frame fr;
    if (!Sample(fr))
        return;
    float R[9];
    ScaleRot(fr.vR, g_viewScale * g_armsScale, R);
    // camera.h's LeanMatrix inverted (Rz(-yaw) Rx(pitch) Ry(-roll))
    float yaw = -atan2f(-R[1], R[4]) * 57.29578f, pitch = asinf(R[7] > 1.f ? 1.f : R[7] < -1.f ? -1.f : R[7]) * 57.29578f,
          roll = -atan2f(-R[6], R[8]) * 57.29578f;
    float a[3] = {yaw, pitch, roll};
    for (int i = 0; i < 3; ++i)
    {
        float m = R[i * 3] * gun[0] + R[i * 3 + 1] * gun[1] + R[i * 3 + 2] * gun[2] - gun[i] + fr.vT[i] * g_viewMove;
        g_cur[3 + i] = m;
        dp[3 + i] += m;
        g_cur[i] = a[i];
        dp[i] += a[i];
    }
}

// ---------------------------------------------------------------------------------------------------
// The quick throw (melee.h starts it). Fallout 4's WPNGrenadeThrow / WPNMineThrow per gun family: the gun stays in the
// right hand and dips, the left hand throws (anim/throw_build.py: the table NVCombatFPThrow.tsv, built at install).
// New Vegas keeps its own gun and arms: the gun's move turns them about the gun (ThrowGunPose, in camera.h's gun pose),
// and the left arm is bent by a two-bone IK onto F4's left hand path, with F4's hand turn (ThrowArm, after the gun
// pose's update). The grenade leaves from the left hand (melee.h's Launch).
// The release is the clip's own mark (weaponFire.2: 0.700 s, 0.767 for the heavy guns; mines 0.500, 0.533) and the gun is free
// 0.4 s before its end. A table from before 25 Dec has neither: the left hand's fastest forward frame, and melee.h's times.
struct ThrowFrame
{
    float a[3], g[3], h[3], e[3], hR[9];  // gun turn (deg), gun shift, left hand and elbow in the view, hand turn
    float s[3];                           // F4's left shoulder in the view
};
struct ThrowClip
{
    std::string name;
    float duration = 0, release = 0, free = 0;  // free: 0 in an old table
    float out = 0;  // the left hand's lowest point after the release: the arm leaves F4's path from here
    float armLen = 0;  // F4's left arm (shoulder-elbow-hand), from the first frame
    std::vector<ThrowFrame> f;
};
std::vector<ThrowClip> g_throws;
std::map<std::string, std::string> g_throwOf;  // weapon class -> the family its clips are named by
bool g_throwLoaded = false, g_throwOn = true;
bool g_throwFadeAtLow = true;  // nc fpanim fadelow 0: the old fade (the clip's last 0.25 s)
int g_tc = -1;               // playing, or -1
double g_tcStart = 0;        // when its frame 0 plays (it holds frame 0 before)
ThrowFrame g_tcCur = {};     // this frame's sample (zero when none)
bool g_tcHave = false;
float g_tcW = 0;             // the left arm's weight: in over the clip's first 0.15 s, out over its last 0.25 s
UInt32 g_tcPlayed = 0;
float g_ikErr = 0;
float g_ikDbg[8] = {};       // New Vegas's shoulder in the view, F4's, the scale, New Vegas's arm length           // the left hand's distance from its target after the IK (units, the probe's)

void LoadThrow()
{
    if (g_throwLoaded)
        return;
    g_throwLoaded = true;
    g_throwOn = IniBool("FPAnim", "bThrow", true);
    std::string path = g_dir + "Data\\NVSE\\Plugins\\NVCombatFPThrow.tsv";
    FILE* f = fopen(path.c_str(), "r");
    if (!f)
    {
        Log("fpanim: no %s: the quick throw keeps New Vegas's equip, throw and re-equip", path.c_str());
        return;
    }
    char line[2048];
    while (fgets(line, sizeof line, f))
    {
        if (!strncmp(line, "clip\t", 5))
        {
            ThrowClip c;
            char name[128] = "";
            int frames = 0;
            sscanf(line + 5, "%127s %f %d %f %f", name, &c.duration, &frames, &c.release, &c.free);
            c.name = name;
            g_throws.push_back(c);
        }
        else if (!strncmp(line, "class\t", 6))
        {
            char cls[64] = "", fam[64] = "";
            if (sscanf(line + 6, "%63s %63s", cls, fam) == 2)
                g_throwOf[cls] = fam;
        }
        else if (!strncmp(line, "f\t", 2) && !g_throws.empty())
        {
            float v[25];
            int n = 0;
            char* s = line + 2;
            while (n < 25)
            {
                char* e;
                v[n] = strtof(s, &e);
                if (e == s)
                    break;
                ++n;
                s = e;
            }
            if (n < 25)
                continue;
            ThrowFrame fr;
            memcpy(&fr, v + 1, sizeof fr);
            g_throws.back().f.push_back(fr);
        }
    }
    fclose(f);
    // without the mark, the release: the left hand's fastest forward frame (its y in the view), one frame on
    for (ThrowClip& c : g_throws)
    {
        if (!c.f.empty())
        {
            const ThrowFrame& f0 = c.f[0];
            float u = 0, l = 0;
            for (int i = 0; i < 3; ++i)
            {
                u += (f0.e[i] - f0.s[i]) * (f0.e[i] - f0.s[i]);
                l += (f0.h[i] - f0.e[i]) * (f0.h[i] - f0.e[i]);
            }
            c.armLen = sqrtf(u) + sqrtf(l);
        }
        float best = 0;
        for (size_t k = 1; c.free <= 0.f && k < c.f.size(); ++k)
        {
            float v = c.f[k].h[1] - c.f[k - 1].h[1];
            if (v > best)
            {
                best = v;
                c.release = (k + 1) / 30.f;
            }
        }
        // F4 holds its guns two-handed: after the follow-through its clip brings the left hand back up onto the gun
        // ((3, 20, -13) in the view for the pistol at 1.17 s on), where New Vegas's one-handed guns have no left
        // hand (it rests low, (-24, -11, -38)). Followed to the end, that parked the Pip-Boy across the bottom right
        // until the fade (in the lab, 10 Dec: fpth5 from 1.1 s; frames fp_throw/nvth6_080, handrest/). So the arm fades
        // back to New Vegas's own pose from the hand's lowest point after the release, where both are out of view.
        c.out = c.duration;
        float low = 1e9f;
        for (size_t k = (size_t)(c.release * 30.f); k < c.f.size(); ++k)
            if (c.f[k].h[2] < low)
            {
                low = c.f[k].h[2];
                c.out = k / 30.f;
            }
    }
    Log("fpanim: %u quick throw clips from %s", (unsigned)g_throws.size(), path.c_str());
}

// New Vegas's gun type (TESObjectWEAP +0xF4) to F4's family: one-hand guns the pistol's, two-hand rifles and
// automatics the rifle's, the heavy ones (handle, launcher) the minigun's
const char* ThrowFamily(int wt) { return wt <= 4 ? "pistol" : wt <= 7 ? "rifle" : "minigun"; }

int FindThrow(UInt32 gun, int wt, bool mine)
{
    LoadThrow();
    if (!g_throwOn)
        return -1;
    // the gun's own family, by its class in the aim table, else by New Vegas's kind of weapon
    auto cls = g_weaponClass.find(gun);
    auto fam = cls == g_weaponClass.end() ? g_throwOf.end() : g_throwOf.find(cls->second);
    for (const std::string& f : {fam == g_throwOf.end() ? std::string() : fam->second, std::string(ThrowFamily(wt))})
        for (size_t i = 0; !f.empty() && i < g_throws.size(); ++i)
            if (g_throws[i].name == f + (mine ? "_wpnminethrow" : "_wpngrenadethrow"))
                return (int)i;
    return -1;
}

// melee.h: hold the clip's first pose (the key is down); then play it with its release at `release` s from now
void ThrowHold(int c)
{
    g_tc = c;
    g_tcStart = 1e300;
}
void ThrowPlay(float release)
{
    if (g_tc < 0)
        return;
    g_tcStart = NowMs() + (release - g_throws[g_tc].release) * 1000.0;
    ++g_tcPlayed;
    if (g_probe)
        fprintf(g_probe, "fpthrow\t%u\t%.1f\t%s\t%.3f\n", g_frame + 1, NowMs(), g_throws[g_tc].name.c_str(),
                g_throws[g_tc].release);
}
void ThrowStop() { g_tc = -1; }
bool ThrowPlaying() { return g_tc >= 0; }
// the clip's own release and when the gun is free, seconds after the key's release; the old times without them
float ThrowRelease(int c, float old) { return c >= 0 && g_throws[c].free > 0.f ? g_throws[c].release : old; }
float ThrowFree(int c, float old) { return c >= 0 && g_throws[c].free > 0.f ? g_throws[c].free : old; }

// A turned toward B by the fraction u along the shorter way (row major), as Havok's sampler blends two frames. The throw's
// whip turns the hand up to 177 degrees between two of its frames: blended number by number (until 25 Dec) the matrix in
// between is flat, which squashed the hand and its sleeve.
void TurnBlend(const float* A, const float* B, float u, float* o)
{
    float D[9];  // B A^T: the turn from A to B
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            D[i * 3 + j] = B[i * 3] * A[j * 3] + B[i * 3 + 1] * A[j * 3 + 1] + B[i * 3 + 2] * A[j * 3 + 2];
    float ax[3] = {D[7] - D[5], D[2] - D[6], D[3] - D[1]};
    float s2 = sqrtf(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]);
    float ang = atan2f(s2, D[0] + D[4] + D[8] - 1.f);
    if (s2 < 1e-4f)
    {
        memcpy(o, ang > 1.5f || u >= 0.5f ? B : A, 9 * sizeof(float));  // no turn, or exactly half a one: no way is shorter
        return;
    }
    float x = ax[0] / s2, y = ax[1] / s2, z = ax[2] / s2, c = cosf(ang * u), s = sinf(ang * u), t = 1.f - c;
    float R[9] = {t * x * x + c, t * x * y - s * z, t * x * z + s * y, t * x * y + s * z, t * y * y + c,
                  t * y * z - s * x, t * x * z - s * y, t * y * z + s * x, t * z * z + c};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            o[i * 3 + j] = R[i * 3] * A[j] + R[i * 3 + 1] * A[3 + j] + R[i * 3 + 2] * A[6 + j];
}

// this frame's sample (camera.h's LagFrame, before the gun pose)
void ThrowSample()
{
    g_tcHave = false;
    memset(&g_tcCur, 0, sizeof g_tcCur);
    if (g_tc < 0)
        return;
    const ThrowClip& c = g_throws[g_tc];
    double now = NowMs();
    float t = now < g_tcStart ? 0.f : (float)((now - g_tcStart) / 1000.0);
    if (t >= c.duration || c.f.size() < 2)
    {
        g_tc = -1;
        return;
    }
    float x = t * 30.f;
    int k = (int)x;
    if (k > (int)c.f.size() - 2)
        k = (int)c.f.size() - 2;
    float u = x - k;
    u = u > 1.f ? 1.f : u;
    const float* a = (const float*)&c.f[k];
    const float* b = (const float*)&c.f[k + 1];
    float* o = (float*)&g_tcCur;
    for (int i = 0; i < (int)(sizeof(ThrowFrame) / sizeof(float)); ++i)
        o[i] = a[i] + (b[i] - a[i]) * u;
    TurnBlend(c.f[k].hR, c.f[k + 1].hR, u, g_tcCur.hR);
    g_tcHave = true;
    float wi = t / 0.15f, wo = (g_throwFadeAtLow ? (c.out + 0.2f - t) / 0.2f : (c.duration - t) / 0.25f);
    g_tcW = wi < wo ? wi : wo;
    g_tcW = g_tcW > 1.f ? 1.f : g_tcW < 0.f ? 0.f : g_tcW;
}

void ThrowGunPose(float* dp)
{
    if (!g_tcHave)
        return;
    for (int i = 0; i < 3; ++i)
    {
        dp[i] += g_tcCur.a[i];
        dp[3 + i] += g_tcCur.g[i];
    }
}

// a world rotation turning direction u onto v (both unit), row major
void Swing(const float* u, const float* v, float* R)
{
    float ax[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
    float c = u[0] * v[0] + u[1] * v[1] + u[2] * v[2];
    float s = sqrtf(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]);
    if (s < 1e-6f)
    {
        float I[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
        memcpy(R, I, sizeof I);
        return;
    }
    for (int i = 0; i < 3; ++i)
        ax[i] /= s;
    float t = 1.f - c, x = ax[0], y = ax[1], z = ax[2];
    float m[9] = {t * x * x + c, t * x * y - s * z, t * x * z + s * y, t * x * y + s * z, t * y * y + c,
                  t * y * z - s * x, t * x * z - s * y, t * y * z + s * x, t * z * z + c};
    memcpy(R, m, sizeof m);
}
void Mul3(const float* A, const float* B, float* o)
{
    float r[9];
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            r[i * 3 + j] = A[i * 3] * B[j] + A[i * 3 + 1] * B[3 + j] + A[i * 3 + 2] * B[6 + j];
    memcpy(o, r, sizeof r);
}
// a node's world rotation set to W: its local = parent world^T W (NiAVObject: world = parent world x local), then
// the node's update (NiAVObject::Update 0x00a59c60) carries it to its children
void SetWorldRot(void* node, const float* W)
{
    void* par = *(void**)((char*)node + 0x18);
    if (!par)
        return;
    const float* P = (const float*)((char*)par + 0x68);
    float* L = (float*)((char*)node + 0x34);
    float o[9];
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            o[i * 3 + j] = P[0 * 3 + i] * W[0 * 3 + j] + P[1 * 3 + i] * W[1 * 3 + j] + P[2 * 3 + i] * W[2 * 3 + j];
    memcpy(L, o, sizeof o);
    UInt32 upd[4] = {0, 0, 0, 0};
    ((void(__thiscall*)(void*, void*))0x00a59c60)(node, upd);
}
inline void Norm(float* v)
{
    float n = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (n > 1e-6f)
        for (int i = 0; i < 3; ++i)
            v[i] /= n;
}

// camera.h's LagFrame, after the gun pose's update: the left arm onto F4's hand path. camR: the camera root's world
// rotation (row major; its columns are the view's axes right, forward, up); ua, fa, hand: Bip01 L UpperArm, L Forearm,
// L Hand
// the left clavicle's local position as the animation left it, and what ThrowArm wrote (the animation may not key it
// every frame: what's there is then ours)
float g_clavBase[3] = {}, g_clavWrote[3] = {};
bool g_clavHave = false;
float g_shRest[3] = {};      // New Vegas's left shoulder in the view before the throw moves anything
bool g_shRestHave = false;
float g_handRest[9] = {};    // New Vegas's left hand's turn in the view's axes before the throw moves anything

const float* ThrowClavBase() { return g_clavHave ? g_clavBase : nullptr; }  // the left collarbone's own place while ThrowArm has it (camera.h)

void ThrowArm(const float* camR, const float* camP, void* clav, void* ua, void* fa, void* hand)
{
    g_ikErr = 0;
    if (!g_tcHave || !ua || !fa || !hand)
    {
        g_clavHave = false;
        g_shRestHave = false;
        return;
    }
    auto toWorld = [&](const float* v, float* o) {
        for (int i = 0; i < 3; ++i)
            o[i] = camR[i * 3 + 0] * v[0] + camR[i * 3 + 1] * v[1] + camR[i * 3 + 2] * v[2];
    };
    // the shoulder first: F4's throws swing the left shoulder forward (up to 23 units, its torso turning). New Vegas's
    // left shoulder goes to where it rested in the view plus F4's shoulder shift: camera.h's gun pose turns the whole
    // of Bip01 Rotate, left shoulder too, about the gun (up to 57 deg in a throw), and F4's gun moves in the right
    // hand only
    const float* S0 = (const float*)((char*)ua + 0x8C);
    // a frame the animation didn't key the collarbone in has ours from the last one: back to its own first (26 Dec: the shoulder was
    // measured from ours and set from its own, which dropped the arm 20 units back for a frame as the grenade left)
    if (clav && g_clavHave && !memcmp((char*)clav + 0x58, g_clavWrote, sizeof g_clavWrote))
    {
        memcpy((char*)clav + 0x58, g_clavBase, sizeof g_clavBase);
        UInt32 upd[4] = {0, 0, 0, 0};
        ((void(__thiscall*)(void*, void*))0x00a59c60)(clav, upd);
    }
    {
        float d0[3] = {S0[0] - camP[0], S0[1] - camP[1], S0[2] - camP[2]};
        if (!g_shRestHave || g_tcW < 0.01f)
        {
            for (int j = 0; j < 3; ++j)
                g_shRest[j] = camR[0 * 3 + j] * d0[0] + camR[1 * 3 + j] * d0[1] + camR[2 * 3 + j] * d0[2];
            const float* H = (const float*)((char*)hand + 0x68);
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 3; ++j)
                    g_handRest[i * 3 + j] = camR[0 * 3 + i] * H[0 * 3 + j] + camR[1 * 3 + i] * H[1 * 3 + j] + camR[2 * 3 + i] * H[2 * 3 + j];
            g_shRestHave = true;
        }
    }
    if (clav)
    {
        float* L = (float*)((char*)clav + 0x58);
        if (!g_clavHave || memcmp(L, g_clavWrote, sizeof g_clavWrote))
            memcpy(g_clavBase, L, sizeof g_clavBase);
        const ThrowFrame& f0 = g_throws[g_tc].f[0];
        float sv[3], sw[3], dw[3];
        for (int j = 0; j < 3; ++j)
            sv[j] = g_shRest[j] + (g_tcCur.s[j] - f0.s[j]);
        toWorld(sv, sw);
        // the upper arm's head now (from the animation's clavicle) to the target, by the weight
        for (int j = 0; j < 3; ++j)
            dw[j] = (camP[j] + sw[j] - S0[j]) * g_tcW;
        void* par = *(void**)((char*)clav + 0x18);
        if (par)
        {
            const float* P = (const float*)((char*)par + 0x68);
            float ps = *(float*)((char*)par + 0x98);  // the parent's world scale
            ps = ps > 0.01f ? ps : 1.f;
            for (int i = 0; i < 3; ++i)
                L[i] = g_clavBase[i] + (P[0 * 3 + i] * dw[0] + P[1 * 3 + i] * dw[1] + P[2 * 3 + i] * dw[2]) / ps;
            memcpy(g_clavWrote, L, sizeof g_clavWrote);
            g_clavHave = true;
            UInt32 upd[4] = {0, 0, 0, 0};
            ((void(__thiscall*)(void*, void*))0x00a59c60)(clav, upd);
        }
    }
    const float* S = (const float*)((char*)ua + 0x8C);
    float E0[3], H0[3];
    memcpy(E0, (char*)fa + 0x8C, sizeof E0);
    memcpy(H0, (char*)hand + 0x8C, sizeof H0);
    float hw[3], ew[3];
    toWorld(g_tcCur.h, hw);
    toWorld(g_tcCur.e, ew);
    // F4's hand and elbow taken from F4's shoulder to New Vegas's, scaled by the arms' lengths (New Vegas's shoulder
    // sits elsewhere against the view, and the arm is shorter: unscaled, the hand fell 30 units short of F4's reach)
    float a = 0, b = 0;
    for (int i = 0; i < 3; ++i)
    {
        a += (E0[i] - S[i]) * (E0[i] - S[i]);
        b += (H0[i] - E0[i]) * (H0[i] - E0[i]);
    }
    a = sqrtf(a), b = sqrtf(b);
    float k = g_throws[g_tc].armLen > 1.f ? (a + b) / g_throws[g_tc].armLen : 1.f;
    {
        float d0[3] = {S[0] - camP[0], S[1] - camP[1], S[2] - camP[2]};
        for (int j = 0; j < 3; ++j)
        {
            g_ikDbg[j] = camR[0 * 3 + j] * d0[0] + camR[1 * 3 + j] * d0[1] + camR[2 * 3 + j] * d0[2];
            g_ikDbg[3 + j] = g_tcCur.s[j];
        }
        g_ikDbg[6] = k;
        g_ikDbg[7] = a + b;
    }
    float hs[3], es[3], hw2[3], ew2[3];
    for (int i = 0; i < 3; ++i)
    {
        hs[i] = (g_tcCur.h[i] - g_tcCur.s[i]) * k;
        es[i] = (g_tcCur.e[i] - g_tcCur.s[i]) * k;
    }
    toWorld(hs, hw2);
    toWorld(es, ew2);
    (void)hw, (void)ew, (void)camP;
    float T[3], Ep[3];
    for (int i = 0; i < 3; ++i)
    {
        T[i] = H0[i] + (S[i] + hw2[i] - H0[i]) * g_tcW;
        Ep[i] = E0[i] + (S[i] + ew2[i] - E0[i]) * g_tcW;
    }
    float d = 0;
    for (int i = 0; i < 3; ++i)
        d += (T[i] - S[i]) * (T[i] - S[i]);
    d = sqrtf(d);
    if (a < 1.f || b < 1.f || d < 1e-3f)
        return;
    float u[3] = {(T[0] - S[0]) / d, (T[1] - S[1]) / d, (T[2] - S[2]) / d};
    float dc = d < fabsf(a - b) + 0.5f ? fabsf(a - b) + 0.5f : d > a + b - 0.05f ? a + b - 0.05f : d;
    float pl[3] = {Ep[0] - S[0], Ep[1] - S[1], Ep[2] - S[2]};
    float pd = pl[0] * u[0] + pl[1] * u[1] + pl[2] * u[2];
    for (int i = 0; i < 3; ++i)
        pl[i] -= pd * u[i];
    Norm(pl);
    float x = (a * a - b * b + dc * dc) / (2.f * dc);
    float h = sqrtf(a * a - x * x > 0.f ? a * a - x * x : 0.f);
    float E[3], Tc[3];
    for (int i = 0; i < 3; ++i)
    {
        E[i] = S[i] + u[i] * x + pl[i] * h;
        Tc[i] = S[i] + u[i] * dc;
    }
    // the upper arm swings its elbow onto E
    float d0[3] = {E0[0] - S[0], E0[1] - S[1], E0[2] - S[2]}, d1[3] = {E[0] - S[0], E[1] - S[1], E[2] - S[2]};
    Norm(d0), Norm(d1);
    float R[9], W[9];
    Swing(d0, d1, R);
    Mul3(R, (const float*)((char*)ua + 0x68), W);
    SetWorldRot(ua, W);
    // the forearm swings the hand onto the target
    const float* E1 = (const float*)((char*)fa + 0x8C);
    const float* H1 = (const float*)((char*)hand + 0x8C);
    float f0[3] = {H1[0] - E1[0], H1[1] - E1[1], H1[2] - E1[2]}, f1[3] = {Tc[0] - E1[0], Tc[1] - E1[1], Tc[2] - E1[2]};
    Norm(f0), Norm(f1);
    Swing(f0, f1, R);
    Mul3(R, (const float*)((char*)fa + 0x68), W);
    SetWorldRot(fa, W);
    // the hand: F4's turn from its first frame, in the view's axes, applied to the hand's turn in the view when the
    // throw began (camR hR handRest), not to its turn now: the forearm's swing above leaves the hand a twist about
    // the forearm that changes direction from frame to frame, and on top of it the hand spun about the wrist (the
    // creator's slowed video, 14 Dec); then blended with the animation's hand by the weight
    float Ht[9], A[9], HT[9], D[9], Dw[9];
    Mul3(camR, g_tcCur.hR, A);
    Mul3(A, g_handRest, Ht);
    const float* Hn = (const float*)((char*)hand + 0x68);
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            HT[i * 3 + j] = Hn[j * 3 + i];
    Mul3(Ht, HT, D);
    ScaleRot(D, g_tcW, Dw);
    Mul3(Dw, Hn, W);
    if (g_tcW > 0.999f)  // (ScaleRot's axis is unreliable near a half turn)
        memcpy(W, Ht, sizeof W);
    SetWorldRot(hand, W);
    const float* H2 = (const float*)((char*)hand + 0x8C);
    g_ikErr = sqrtf((H2[0] - T[0]) * (H2[0] - T[0]) + (H2[1] - T[1]) * (H2[1] - T[1]) + (H2[2] - T[2]) * (H2[2] - T[2]));
}

#ifdef NC_TESTBUS
// nc fpanim [on|off]            the gun-out stagger's switch and state
// nc fpanim play NAME           play a clip now (as a hit would)
// nc fpanim view S / arms S     the scales
int Verb(const std::vector<std::string>& t)
{
    if (t[1] != "fpanim")
        return 0;
    Load();
    if (t.size() >= 3 && (t[2] == "on" || t[2] == "off"))
        g_on = t[2] == "on";
    else if (t.size() >= 4 && t[2] == "play")
    {
        int c = Find(t[3].c_str());
        if (c >= 0)
        {
            g_clip = c;
            g_startMs = NowMs();
            ++g_started;
            if (g_probe)
                fprintf(g_probe, "fpstagger\t%u\t%.1f\t%d\t%s\t%d\n", g_frame + 1, g_startMs, 0, t[3].c_str(), 1);
        }
    }
    else if (t.size() >= 4 && t[2] == "throw")  // nc fpanim throw pistol|rifle|minigun [mine]: play one now
    {
        int c = FindThrow(0, t[3] == "pistol" ? 3 : t[3] == "rifle" ? 5 : 8, t.size() >= 5 && t[4] == "mine");
        if (c >= 0)
        {
            ThrowHold(c);
            ThrowPlay(g_throws[c].release);
        }
    }
    else if (t.size() >= 4 && t[2] == "fadelow")
        g_throwFadeAtLow = t[3] == "1";
    else if (t.size() >= 4 && t[2] == "throwon")
        g_throwOn = t[3] == "1";
    else if (t.size() >= 4 && t[2] == "view")
        g_viewScale = (float)atof(t[3].c_str());
    else if (t.size() >= 4 && t[2] == "move")
        g_viewMove = (float)atof(t[3].c_str());
    else if (t.size() >= 4 && t[2] == "arms")
        g_armsScale = (float)atof(t[3].c_str());
    else if (t.size() >= 4 && t[2] == "exact")
        g_armsExact = t[3] == "1";
    modlab::Out("fpanim %s: %u clips, %u started, %u blocked (staggered), playing %s; view x%.2f arms x%.2f; arms now %.2f %.2f %.2f / %.1f %.1f "
                "%.1f",
                g_on ? "on" : "off", (unsigned)g_clips.size(), g_started, g_blocked,
                g_clip >= 0 ? g_clips[g_clip].name.c_str() : "-", g_viewScale, g_armsScale, g_cur[0], g_cur[1],
                g_cur[2], g_cur[3], g_cur[4], g_cur[5]);
    LoadThrow();
    modlab::Out("fpanim throw %s: %u clips, %u played, playing %s, ik err %.2f", g_throwOn ? "on" : "off",
                (unsigned)g_throws.size(), g_tcPlayed, g_tc >= 0 ? g_throws[g_tc].name.c_str() : "-", g_ikErr);
    modlab::Out("fpanim ik: NV shoulder %.1f %.1f %.1f, F4 shoulder %.1f %.1f %.1f, scale %.2f, NV arm %.1f", g_ikDbg[0],
                g_ikDbg[1], g_ikDbg[2], g_ikDbg[3], g_ikDbg[4], g_ikDbg[5], g_ikDbg[6], g_ikDbg[7]);
    return 1;
}
#else
int Verb(const std::vector<std::string>&) { return 0; }
#endif
}  // namespace fpa
