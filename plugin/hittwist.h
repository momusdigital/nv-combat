// hittwist.h: Fallout 4's hit twist on New Vegas's people (13 Dec 2026; audit/AUDIT.md "Four enemy animation ports").
//
// F4 (Actor::DoHitMe 0x140e01630 +0x15d0..+0x1c2c): on a hit of a non-player whose hit-reaction timer has run out
// (AIProcess::GetHitReactionTimer < 0; SetHitReactionTimer(fHitReactionTimer 0.2) after each twist), for each body-part
// chain of the race's BPTD whose start node is the hit bone or one of its ancestors (HumanBodyPartData 0x17ad4: Neck ->
// Head "Head", SPINE1 -> Chest "Spine"), it writes three graph floats from the hit:
//   t = clamp(dot(unit(hitPos - start), chain), 0, 1); X, Y = the hit direction on two axes across the chain, Z = the
//   hit point's offset from the chain against the hit direction; each x -90 x t (degrees).
// The graph (RaiderRootBehavior HitReaction_EDM) decays them every frame, v -= v * clamp(0.2 * dt * 30, 0, 1), clamps
// the spine's to +-20 and the head's to +-15, and twists the bones additively (spine SPINE1..Head, head Neck..Head).
//
// Here: the same gates, chains, t, scale, clamps and decay, on New Vegas's bones (F4 SPINE1 -> Bip01 Spine, Chest ->
// Bip01 Spine2, Neck -> Bip01 Neck1), applied after each actor's animation update (Animation 0x004939d0's last call,
// 0x00493b81, before the scene's world update) as a world-space rotation spread evenly over the chain's bones.
// APPROX(hit-twist-axes): F4's angles are about its bones' own axes (frames from the bones' rotations); New Vegas's
// bones have other axes, so the same physics in world space: the chain bends toward the hit direction (axis chain x
// dir, 90 x t x the direction's part across the chain) and twists about itself by the off-centre hit's turn
// (90 x t x dot(unit(offset) x dir, chain)), each clamped to F4's limit. APPROX(hit-twist-modifier): even spread along
// the chain stands in for hkbTwistModifier's (not read).
// APPROX(hit-twist-race): F4's race flag gate -> New Vegas characters with Bip01 Spine/Spine2/Neck1/Head.
//
// Hook sites taken: 0x00493b81 (call 0x00493860 at the end of Animation::UpdateMovementNoWorldUpdate 0x004939d0).
// Game functions called: 0x00493860 (the original), LookupFormByID 0x004839c0.
#pragma once

namespace tw
{
bool g_on = true;  // [Shot] bHitTwist; nc hittwist on|off
float g_scale = 1.f;  // nc hittwist scale X (test)
UInt32 g_hits = 0, g_twists = 0, g_skipTimer = 0, g_applied = 0, g_undo = 0, g_fresh = 0;
UInt32 g_animNext = 0x00493860;

struct Chain
{
    const char* start;
    const char* end;
    const char* bones[5];
    int n;
    float limit;
};
// spine: F4 SPINE1..Head (5 bones, twist modifier bones 9..13); head: Neck..Head (12..13)
const Chain kChains[2] = {{"Bip01 Spine", "Bip01 Spine2", {"Bip01 Spine", "Bip01 Spine1", "Bip01 Spine2", "Bip01 Neck1", "Bip01 Head"}, 5, 20.f},
                          {"Bip01 Neck1", "Bip01 Head", {"Bip01 Neck1", "Bip01 Head"}, 2, 15.f}};

struct St
{
    UInt32 id = 0;
    void* root = nullptr;
    void* bones[2][5] = {};
    // per chain: three world axes (across the chain, the other way across, along it) and the turn about each, degrees
    float axis[2][3][3] = {};
    float ang[2][3] = {};
    bool dead = false;  // the 3D this was built from is gone (set by Apply on a worker thread; Frame removes it)
    // per bone (chain, index): the local rotation this code last wrote and the turn it put on it (local frame), so a
    // frame whose animation didn't rewrite the bone takes last frame's turn off before putting this frame's on
    float wrote[5][9] = {};  // index: kBones
    float turn[5][9] = {};
    bool has[5] = {};
    double last = 0, nextOk = 0;
    bool live = false;
};
std::map<void*, St> g_st;

inline float Dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline void Cross(const float* a, const float* b, float* o)
{
    o[0] = a[1] * b[2] - a[2] * b[1];
    o[1] = a[2] * b[0] - a[0] * b[2];
    o[2] = a[0] * b[1] - a[1] * b[0];
}
inline float Unit(float* a)
{
    float l = sqrtf(Dot(a, a));
    if (l > 1e-6f)
        a[0] /= l, a[1] /= l, a[2] /= l;
    return l;
}

// New Vegas's hit location -> which chains start at or above the hit bone (F4's ancestor test): 0 torso, 1-2 head,
// 3-6 arms, 13 brain, 14 weapon, -1 none (F4: the closest biped node; here the torso) twist the spine; 1, 2, 13 the
// head too; legs (7-12) neither. F4's torso part hangs on the COM bone, below the spine chain's start, so a torso hit twists
// nothing there ([Shot] bTwistTorso=0). This mod has twisted on them since 13 Dec, and the creator kept that look: on.
bool g_torso = true;
void Chains(int limb, bool out[2])
{
    out[0] = limb <= 6 || limb == 13 || limb == 14;
    if (!g_torso && (limb <= 0 || limb == 14))
        out[0] = false;
    out[1] = limb == 1 || limb == 2 || limb == 13;
}

bool Bones(St& s, void* root)
{
    s.root = root;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < kChains[c].n; ++i)
            if (!(s.bones[c][i] = cam::FindNode(root, kChains[c].bones[i])))
                return false;
    return true;
}

void OnHit(void* actor, void* hit)
{
    if (!g_on || !actor || !hit || actor == Player())
        return;
    if (*(UInt32*)((char*)hit + 0x58) & 1)  // blocked: F4 goes to BlockHit and never gets here
        return;
    UInt32 life = hr::LifeState(actor);
    if ((life != 0 && life != 5) || da::IsDying(actor))
        return;
    void* root = hr::Root3D(actor);
    if (!root)
        return;
    ++g_hits;
    double now = NowMs();
    St& s = g_st[actor];
    if (s.id != FormID(actor) || s.root != root)
    {
        s = St();
        s.id = FormID(actor);
        if (!Bones(s, root))
        {
            g_st.erase(actor);
            return;  // not a human skeleton (APPROX(hit-twist-race))
        }
    }
    if (now < s.nextOk)
    {
        ++g_skipTimer;
        return;
    }
    const float* pos = (const float*)((char*)hit + 0x38);  // ActorHitData impactPos
    float dir[3] = {((float*)((char*)hit + 0x44))[0], ((float*)((char*)hit + 0x44))[1], ((float*)((char*)hit + 0x44))[2]};
    float dlen = Unit(dir);
    void* attacker = *(void**)hit;
    if (dlen < 0.5f && attacker)  // no impact direction: from the attacker
    {
        const float* a = Pos(attacker);
        const float* b = Pos(actor);
        dir[0] = b[0] - a[0], dir[1] = b[1] - a[1], dir[2] = 0.f;
        Unit(dir);
    }
    int limb = *(SInt32*)((char*)hit + 0x10);
    bool use[2];
    Chains(limb, use);
    bool any = false;
    for (int c = 0; c < 2; ++c)
    {
        if (!use[c])
            continue;
        const float* st = cam::WorldPos(s.bones[c][0]);
        void* endNode = cam::FindNode(root, kChains[c].end);
        if (!endNode)
            continue;
        const float* en = cam::WorldPos(endNode);
        float raw[3] = {en[0] - st[0], en[1] - st[1], en[2] - st[2]};
        float ch[3] = {raw[0], raw[1], raw[2]};
        if (Unit(ch) < 1e-3f)
            continue;
        float hp[3] = {pos[0] - st[0], pos[1] - st[1], pos[2] - st[2]};
        Unit(hp);
        float t = std::min(1.f, std::max(0.f, Dot(hp, ch)));
        // the bend toward the hit direction, as F4 splits it: about two axes across the chain, each its own angle (and
        // limit); then the off-centre hit's turn about the chain. DoHitMe writes the angles whole: the limit comes after
        // the first frame's decay (Apply)
        const float* H = Rot(actor);
        float right[3] = {cosf(H[2]), -sinf(H[2]), 0.f};
        float (*ax)[3] = s.axis[c];
        Cross(ch, right, ax[0]);
        if (Unit(ax[0]) < 1e-3f)
            continue;
        Cross(ch, ax[0], ax[1]);
        memcpy(ax[2], ch, sizeof ch);
        float turn[3];
        Cross(ch, dir, turn);  // the axis that takes the chain toward the hit direction, as long as its part across
        float onc[3] = {st[0] + t * raw[0], st[1] + t * raw[1], st[2] + t * raw[2]};
        float off[3] = {pos[0] - onc[0], pos[1] - onc[1], pos[2] - onc[2]};
        Unit(off);
        float tq[3];
        Cross(off, dir, tq);
        s.ang[c][0] = 90.f * t * Dot(turn, ax[0]) * g_scale;
        s.ang[c][1] = 90.f * t * Dot(turn, ax[1]) * g_scale;
        s.ang[c][2] = 90.f * t * Dot(tq, ch) * g_scale;
        any = true;
        if (g_probe)
            fprintf(g_probe, "twist\t%u\t%.1f\t%08X\t%d\t%d\t%.3f\t%.2f\t%.2f\t%.2f\t%.3f\n", g_frame, now, s.id, limb, c, t,
                    s.ang[c][0], s.ang[c][1], s.ang[c][2], dlen);
    }
    if (any)
    {
        s.live = true;
        s.last = now;
        s.nextOk = now + 200.0;  // fHitReactionTimer 0.2
        ++g_twists;
    }
}

const float kIdentity[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};

// Rodrigues: rotation matrix (row major, v' = R v) for a world axis-angle (degrees)
void AxisAngle(const float* v, float deg, float* R)
{
    float a[3] = {v[0], v[1], v[2]};
    Unit(a);
    float r = deg * 0.0174532925f, c = cosf(r), s = sinf(r), C = 1.f - c;
    R[0] = c + a[0] * a[0] * C, R[1] = a[0] * a[1] * C - a[2] * s, R[2] = a[0] * a[2] * C + a[1] * s;
    R[3] = a[1] * a[0] * C + a[2] * s, R[4] = c + a[1] * a[1] * C, R[5] = a[1] * a[2] * C - a[0] * s;
    R[6] = a[2] * a[0] * C - a[1] * s, R[7] = a[2] * a[1] * C + a[0] * s, R[8] = c + a[2] * a[2] * C;
}
inline void Mul(const float* A, const float* B, float* O)
{
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            O[i * 3 + j] = A[i * 3] * B[j] + A[i * 3 + 1] * B[3 + j] + A[i * 3 + 2] * B[6 + j];
}
inline void Tr(const float* A, float* O)
{
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            O[i * 3 + j] = A[j * 3 + i];
}

// The five bones the two chains turn (the spine chain all five, the head chain Neck1 and Head) and each chain's
// members' indices into it
const char* const kBones[5] = {"Bip01 Spine", "Bip01 Spine1", "Bip01 Spine2", "Bip01 Neck1", "Bip01 Head"};
const int kMember[2][5] = {{0, 1, 2, 3, 4}, {3, 4, -1, -1, -1}};

// After the actor's animation set the bones' local transforms: each chain's turn on its bones as F4's two twist modifiers
// share it out (hkbTwistModifierUtils 0x141fd4690): the spine's five a fifth each, the head's ramped, all of it on the
// neck and two thirds on the head. L' = P^T Q P L with P the parent's world rotation (last frame's: the world update
// comes after this). 13 Dec (heads rolled back to the sky in a fight): a held pose (aim) doesn't rewrite
// the bones every frame, and the turn piled up frame on frame (about 10x F4's limit, never undone: measured head lean
// -55, -136, then past 180 over a few hits). So the turn is taken off again just before the next animation update (Undo): it finds
// its own pose on the bones, whether it writes them, keeps them or blends on from them.
void Apply(void* actor)
{
    auto it = g_st.find(actor);
    if (it == g_st.end() || !it->second.live)
        return;
    St& s = it->second;
    // This runs on New Vegas's animation workers, several at once: no entry is added or removed here
    if (s.dead)
        return;
    if (hr::Root3D(actor) != s.root)
    {
        s.dead = true;
        return;
    }
    double now = NowMs();
    float dt = (float)((now - s.last) / 1000.0);
    s.last = now;
    float k = std::min(1.f, std::max(0.f, 0.2f * dt * 30.f));
    bool left = false;
    float Qb[5][9];
    for (int i = 0; i < 5; ++i)
        memcpy(Qb[i], kIdentity, sizeof kIdentity);
    for (int c = 0; c < 2; ++c)
    {
        float* ang = s.ang[c];
        float v[3] = {0.f, 0.f, 0.f};
        for (int j = 0; j < 3; ++j)  // HitReaction_EDM: the decay, then the limit
        {
            ang[j] -= ang[j] * k;
            ang[j] = std::min(kChains[c].limit, std::max(-kChains[c].limit, ang[j]));
            for (int x = 0; x < 3; ++x)
                v[x] += s.axis[c][j][x] * ang[j];
        }
        float deg = sqrtf(Dot(v, v));
        if (deg < 0.05f)
        {
            ang[0] = ang[1] = ang[2] = 0.f;
            continue;
        }
        left = true;
        float Q[9], t[9];
        for (int m = 0; m < kChains[c].n; ++m)
        {
            AxisAngle(v, c ? (m ? deg * (2.f / 3.f) : deg) : deg / kChains[c].n, Q);
            int i = kMember[c][m];
            Mul(Q, Qb[i], t);
            memcpy(Qb[i], t, sizeof t);
        }
        ++g_applied;
    }
    for (int i = 0; i < 5; ++i)
    {
        void* b = s.bones[0][i];
        void* p = b ? *(void**)((char*)b + 0x18) : nullptr;  // NiAVObject parent
        if (!p)
            continue;
        float P[9], PT[9], t1[9], t2[9], L[9];
        memcpy(L, cam::LocalRot(b), sizeof L);
        memcpy(P, cam::WorldRot(p), sizeof P);
        Tr(P, PT);
        Mul(Qb[i], P, t1);  // Q P
        Mul(PT, t1, t2);    // P^T Q P: the turn in the parent's frame
        memcpy(s.turn[i], t2, sizeof t2);
        Mul(t2, L, t1);     // ... L
        memcpy(cam::LocalRot(b), t1, sizeof t1);
        memcpy(s.wrote[i], t1, sizeof t1);
        s.has[i] = left;
    }
    s.live = left;
}

void Undo(void* actor)  // the head tracking's nudges on Neck1 and Head (within 0.03, 2 degrees) stay; a bone something else wrote is left
{
    auto it = g_st.find(actor);
    if (it == g_st.end() || it->second.dead || hr::Root3D(actor) != it->second.root)
        return;
    St& s = it->second;
    for (int i = 0; i < 5; ++i)
    {
        if (!s.has[i] || !s.bones[0][i])
            continue;
        s.has[i] = false;
        float *L = cam::LocalRot(s.bones[0][i]), diff = 0.f, T[9], O[9];
        for (int j = 0; j < 9; ++j)
            diff = std::max(diff, fabsf(L[j] - s.wrote[i][j]));
        if (diff > 0.03f)
        {
            ++g_fresh;
            continue;
        }
        ++g_undo;
        Tr(s.turn[i], T);
        Mul(T, L, O);
        memcpy(L, O, sizeof O);
    }
}

// The aim turn (aimpose.h) and the hits' turn go on after the animation, in that order, and come off before the next one in the other
void __fastcall AnimUpdateHook(void* anim, void* /*edx*/, bool f)
{
    void* actor = anim ? *(void**)((char*)anim + 0x04) : nullptr;  // AnimData +0x04: the actor
    if (actor)
    {
        Undo(actor);
        sm::Undo(actor);
        ap::Undo(actor);
    }
    ((void(__thiscall*)(void*, bool))g_animNext)(anim, f);
    if (!actor)
        return;
    ap::Apply(actor);
    sm::Apply(actor);
    if (g_on && !g_st.empty())
        Apply(actor);
}

// once a frame on the main thread, no worker running: entries whose actor's 3D is gone, or long settled
void Frame()
{
    double now = NowMs();
    for (auto it = g_st.begin(); it != g_st.end();)
        if (it->second.dead || (!it->second.live && now - it->second.last > 5000.0))
            it = g_st.erase(it);
        else
            ++it;
}

bool Install()
{
    return HookCall(0x00493b81, 0x00493860, (void*)&AnimUpdateHook, &g_animNext);
}

#ifdef NC_TESTBUS
void Status()
{
    size_t live = 0;
    for (auto& e : g_st)
        live += e.second.live;
    modlab::Out("hittwist %s (scale %.2f): %u hits, %u twists, %u within 0.2 s, %u chain updates, %u actors twisting; "
                "bones held from last frame %u (turn undone), freshly animated %u",
                g_on ? "on" : "off", g_scale, g_hits, g_twists, g_skipTimer, g_applied, (unsigned)live, g_undo, g_fresh);
}
#endif
}  // namespace tw
