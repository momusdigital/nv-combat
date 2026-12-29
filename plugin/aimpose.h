// aimpose.h: enemies aim their guns with Fallout 4's own turn of the body (25 Dec 2026; v2/PLAN.md B7, v2/review/ENEMY.md P9).
//
// F4: BSDirectAtModifier RifleReady_DirectAt (WeaponBehavior.hkx; modifyInternal 0x1420073c0) turns three spine bones after the
// animation so that the gun points at the point the person looks at:
//   the wanted yaw and pitch: from the Weapon bone's own way in the pose to the target seen from that bone (0x142007c40),
//     each within 60 degrees (AimHeadingMax*, AimPitchMax*);
//   gain += (0.2' - gain) x 0.05', offset += (wanted - offset) x gain; off: 1 and 1, at once (0x142008080, 0x142008140;
//     x' = x * dt * 30, at most 1: 0x142008b00); once both are within 0.01 rad the gain starts again from 0 (0x142008190);
//   each bone turns by a third of it, the pitch about the character's own right, the yaw about up, from the root out
//     (0x142008250): the bones Spine1, Spine2, Chest -> Bip01 Spine, Spine1, Spine2.
// F4 reads the bone off its ready clip (BSDirectAtCapturePoseModifier), whatever the legs or a shot do: its upper body doesn't hang
// on the legs' clip. New Vegas's does (its backpedal turns an aiming rifle 43 degrees aside, measured), so here it is read off the
// whole pose: APPROX(aim-ready-capture). The slow gain keeps the body from chasing a shot's kick.
// Off while: the legs' fall and heal, a throw, a gun bash, a sprint, panic fire
// (DisableAimEnabled_IsActive) and every state outside RifleDrawnState (staggers, hits).
//
// New Vegas pitches by blending three clips, aim, aimup and aimdown (AimProcess::UpdateAimTurn 0x009295c0, HighProcess
// vfunc +0x428): for a person this turns, the level one alone plays. The target: the point New Vegas's own ranged attack
// shoots at (0x009d1c90, what FireWeapon asks for through 0x009807f0), so the barrel points where the shots go; with no
// attack under way, the target where he last knew it (F4's CombatAimController at its lowest priority, TrackTarget), at the
// height New Vegas aims at (0x009a8600).
//
// Hook sites taken: HighProcess vtable +0x428 (0x01087C8C); hittwist.h's animation hook calls Apply.
// Game functions called: 0x009d1c90 (the procedure's aim point), 0x009a8600, 0x00495480 (a sequence's weight), 0x008b70d0, 0x008a7570.
#pragma once

namespace ap
{
bool g_on = true;  // [Shot] bEnemyAimPose; nc aimpose on|off
UInt32 g_turnNext = 0x009295c0;
bool g_watch = false;  // nc aimpose watch: off, but the probe tells how far off the target New Vegas's own aim is
UInt32 g_flat = 0, g_applied = 0, g_foreign = 0;

const float kLimit = 60.f * 0.0174532925f;
const char* const kSpine[3] = {"Bip01 Spine", "Bip01 Spine1", "Bip01 Spine2"};

struct St
{
    UInt32 id = 0;
    void* root = nullptr;
    void* bones[3] = {};
    void* gun = nullptr;
    // Frame writes these, the animation workers read them
    bool on = false;    // F4 has him aim now
    bool have = false;  // ... at this point
    int group = 0;      // what his arms play (the probe)
    float target[3] = {};
    bool ready = false;  // the ready clip plays (the probe)
    bool alert = false;  // gunalert.h: the gun is held in
    // the workers' own
    float gain = 0.f, yaw = 0.f, pitch = 0.f;
    float base[3][9] = {}, last[3][9] = {};  // the animation's rotation and what was left on the bone
    bool wrote = false, dead = false;
    double lastMs = 0;
    float off[2] = {}, want[2] = {};  // the barrel's way off the target after the turn; the turn wanted
};
std::map<void*, St> g_st;

void* Proc(void* ctl)  // New Vegas's ranged attack, or ours (it is New Vegas's class)
{
    void* p = ctl ? *(void**)((char*)ctl + 0x84) : nullptr;
    return p && *(UInt32*)p == 0x01090ED4 ? p : nullptr;
}

bool Bones(St& s, void* root)
{
    s.root = root;
    for (int i = 0; i < 3; ++i)
        if (!(s.bones[i] = cam::FindNode(root, kSpine[i])))
            return false;
    return (s.gun = cam::FindNode(root, "Weapon")) != nullptr;
}

struct X  // a rotation and a place
{
    float r[9], t[3];
};
void Under(const X& p, void* o, X& out)  // out = p x o's local
{
    const float *R = cam::LocalRot(o), *T = cam::LocalPos(o);
    X q;
    tw::Mul(p.r, R, q.r);
    for (int i = 0; i < 3; ++i)
        q.t[i] = p.t[i] + p.r[i * 3] * T[0] + p.r[i * 3 + 1] * T[1] + p.r[i * 3 + 2] * T[2];
    out = q;
}
bool FromRoot(void* o, void* root, X& out)  // o's place in the character's space (the root's), from this frame's locals
{
    void* chain[24];
    int n = 0;
    for (; o && o != root && n < 24; o = *(void**)((char*)o + 0x18))
        chain[n++] = o;
    if (o != root)
        return false;
    memcpy(out.r, tw::kIdentity, sizeof out.r);
    out.t[0] = out.t[1] = out.t[2] = 0.f;
    while (n)
        Under(out, chain[--n], out);
    return true;
}

inline float Adjusted(float g, float dt) { return g == 1.f ? g : std::min(1.f, std::max(0.f, g * dt * 30.f)); }
inline float Wrap(float a) { return a > 3.14159265f ? a - 6.2831853f : a < -3.14159265f ? a + 6.2831853f : a; }
inline float Heading(const float* d) { return atan2f(d[0], d[1]); }  // clockwise from the character's front (+y)
inline float Rise(const float* d) { return atan2f(d[2], sqrtf(d[0] * d[0] + d[1] * d[1])); }

// before the hit twist, on the animation workers: no entry is added or removed here
void Apply(void* actor)
{
    auto it = g_st.find(actor);
    if (it == g_st.end() || it->second.dead)
        return;
    St& s = it->second;
    if (hr::Root3D(actor) != s.root)
    {
        s.dead = true;
        return;
    }
    double now = NowMs();
    float dt = s.lastMs > 0 ? std::min(0.2f, (float)((now - s.lastMs) / 1000.0)) : 0.f;
    s.lastMs = now;
    for (int i = 0; i < 3; ++i)
        memcpy(s.base[i], cam::LocalRot(s.bones[i]), sizeof s.base[i]);
    if (!s.on)
        return;  // the state is left: the turn ends with it, and goes on from where it was (AimPitchCurrent)
    X g;
    if (!FromRoot(s.gun, s.root, g))
        return;
    // the target in the character's space
    const float *RR = cam::LocalRot(s.root), *RT = cam::LocalPos(s.root);
    float w[3] = {s.target[0] - RT[0], s.target[1] - RT[1], s.target[2] - RT[2]}, t[3], to[3];
    for (int i = 0; i < 3; ++i)
        t[i] = RR[i] * w[0] + RR[3 + i] * w[1] + RR[6 + i] * w[2];
    float yaw = 0.f, pitch = 0.f;
    if (s.have)
    {
        for (int i = 0; i < 3; ++i)
            to[i] = t[i] - g.t[i];
        const float barrel[3] = {s.alert ? 0.f : g.r[0], s.alert ? 1.f : g.r[3], s.alert ? 0.f : g.r[6]};  // New Vegas's Weapon node: the
        // barrel is its x; held in, the turn is the ready pose's (F4 reads it off that clip), whose gun points ahead
        yaw = std::min(kLimit, std::max(-kLimit, Wrap(Heading(to) - Heading(barrel))));
        pitch = std::min(kLimit, std::max(-kLimit, Rise(to) - Rise(barrel)));
    }
    s.want[0] = yaw, s.want[1] = pitch;
    float gain = Adjusted(s.have ? 0.2f : 1.f, dt), lead = Adjusted(s.have ? 0.05f : 1.f, dt);
    s.gain += (gain - s.gain) * lead;
    s.yaw += (yaw - s.yaw) * s.gain;
    s.pitch += (pitch - s.pitch) * s.gain;
    if (!s.have)
    {
        if (fabsf(s.yaw) < 0.01f)
            s.yaw = 0.f;
        if (fabsf(s.pitch) < 0.01f)
            s.pitch = 0.f;
    }
    if (fabsf(yaw - s.yaw) < 0.01f && fabsf(pitch - s.pitch) < 0.01f)
        s.gain = 0.f;
    auto miss = [&](const X& at) {
        const float d[3] = {at.r[0], at.r[3], at.r[6]}, v[3] = {t[0] - at.t[0], t[1] - at.t[1], t[2] - at.t[2]};
        s.off[0] = Wrap(Heading(v) - Heading(d)), s.off[1] = Rise(v) - Rise(d);
    };
    if (s.have)
        miss(g);
    if (!g_on || (s.yaw == 0.f && s.pitch == 0.f))
        return;
    X p;
    if (!FromRoot(*(void**)((char*)s.bones[0] + 0x18), s.root, p))
        return;
    const float up[3] = {0.f, 0.f, 1.f}, right[3] = {1.f, 0.f, 0.f};
    float Y[9], P[9], Q[9];
    tw::AxisAngle(up, -s.yaw / 3.f * 57.2957795f, Y);     // the heading grows clockwise
    tw::AxisAngle(right, s.pitch / 3.f * 57.2957795f, P);
    tw::Mul(Y, P, Q);
    for (int i = 0; i < 3; ++i)
    {
        // the turn about the character's axes in the parent's present frame: L' = P^T Q P L
        float PT[9], a[9], b[9];
        float* L = cam::LocalRot(s.bones[i]);
        tw::Tr(p.r, PT);
        tw::Mul(Q, p.r, a);
        tw::Mul(PT, a, b);
        tw::Mul(b, L, a);
        memcpy(L, a, sizeof a);
        memcpy(s.last[i], a, sizeof a);
        if (i < 2)
        {
            // the three are each other's parents on New Vegas's skeleton
            Under(p, s.bones[i], p);
        }
    }
    s.wrote = true;
    ++g_applied;
    if (s.have && FromRoot(s.gun, s.root, g))
        miss(g);
}
// before the next animation update: it finds its own pose on the bones, not the turned one
void Undo(void* actor)
{
    auto it = g_st.find(actor);
    if (it == g_st.end() || !it->second.wrote || it->second.dead || hr::Root3D(actor) != it->second.root)
        return;
    St& s = it->second;
    s.wrote = false;
    for (int i = 0; i < 3; ++i)
    {
        float *L = cam::LocalRot(s.bones[i]), diff = 0.f;
        for (int j = 0; j < 9; ++j)
            diff = std::max(diff, fabsf(L[j] - s.last[i][j]));
        if (diff < 0.03f)  // nobody else wrote it since
            memcpy(L, s.base[i], sizeof s.base[i]);
        else
            ++g_foreign;
    }
}

void Weight(void* seq, float w)
{
    if (seq)
        ((void(__thiscall*)(void*, float))0x00495480)(seq, w);
}
void __fastcall TurnHook(void* proc, void* /*edx*/, void* actor)
{
    ((void(__thiscall*)(void*, void*))g_turnNext)(proc, actor);
    if (!g_on)
        return;
    auto it = g_st.find(actor);
    if (it == g_st.end() || !it->second.on)
        return;
    void** seq = (void**)((char*)proc + 0x1C4);
    Weight(seq[0], 1.f), Weight(seq[1], 0.f), Weight(seq[2], 0.f);
    ++g_flat;
}

bool Aims(void* a, bool& ready, int& group)  // F4's bAimEnabled in RifleDrawnState
{
    void* ad = ((void*(__thiscall*)(void*))0x008b70d0)(a);
    if (!ad || *(void**)((char*)ad + 0xE0 + 4 * 7))  // a special idle: a stagger, a flinch, a fall, a dodge, a throw
        return false;
    int act = ((int(__thiscall*)(void*))0x008a7570)(a);
    if (act == 0 || act == 1 || act == 5 || act == 6 || act == 10 || act == 11)  // equipping, a throw, a stagger, a dodge
        return false;
    if (lean::Holds(a) && lean::Phase(a) == 0)  // behind his cover, the gun up
        return false;
    UInt32 g = *(UInt16*)((char*)ad + 0x4C + 2 * 4) & 0xFF;
    group = (int)g;
    ready = g >= 0x11 && g <= 0x16;  // aim, aimup, aimdown and the sighted three
    return true;
}

// for the probe: the sequences of the walk, the gun and the three aims: name, state (NiControllerSequence +0x44), weight (+0x1C)
const char* Plays(void* a, void* ctl)
{
    static char out[400];
    int n = 0;
    void* ad = ((void*(__thiscall*)(void*))0x008b70d0)(a);
    void* proc = *(void**)((char*)a + 0x68);
    void* q[6] = {ad ? *(void**)((char*)ad + 0xE0 + 4) : nullptr, ad ? *(void**)((char*)ad + 0xE0 + 16) : nullptr, nullptr, nullptr, nullptr, nullptr};
    for (int i = 0; i < 3; ++i)
        q[2 + i] = proc ? *(void**)((char*)proc + 0x1C4 + i * 4) : nullptr;
    out[0] = 0;
    for (int i = 0; i < 5; ++i)
        n += snprintf(out + n, sizeof out - n, "%s%s/%d/%.2f", i ? " " : "", q[i] ? *(const char**)((char*)q[i] + 8) : "-", q[i] ? *(int*)((char*)q[i] + 0x44) : 0, q[i] ? *(float*)((char*)q[i] + 0x1C) : 0.f);
    return out;
}

// once a frame on the main thread, no worker running
void Frame()
{
    for (auto it = g_st.begin(); it != g_st.end();)
    {
        void* a = it->first;
        const bool same = !it->second.dead && LookupForm(it->second.id) == a && hr::Root3D(a) == it->second.root;
        const UInt32 life = same ? hr::LifeState(a) : 2;
        if (!same || life == 1 || life == 2 || !(g_on || g_watch))  // gone, a body, or switched off
        {
            if (same && life != 1 && life != 2)
                Undo(a);
            it = g_st.erase(it);
        }
        else
            it->second.on = it->second.have = false, ++it;
    }
    if (!g_on && !g_watch)
        return;
    dn::ForHigh([](void* a) {
        if (!dn::Person(a) || !WeaponDrawnNC(a) || !dg::Gun(a) || da::IsDying(a) || hr::LifeState(a) != 0)
            return;
        void* ctl = ((void*(__thiscall*)(void*))(*(UInt32**)a)[0x428 / 4])(a);
        if (!ctl)
            return;
        void* root = hr::Root3D(a);
        bool ready = false;
        int group = 0;
        if (!root || !Aims(a, ready, group))
            return;
        St& s = g_st[a];
        if (s.id != FormID(a) || s.root != root)
        {
            s = St();
            s.id = FormID(a);
            if (!Bones(s, root))
            {
                g_st.erase(a);
                return;
            }
        }
        s.on = true;
        s.ready = ready, s.group = group;
        if (void* p = Proc(ctl))
        {
            const float* muzzle = cam::WorldPos(s.gun);
            float v[3];
            ((void*(__thiscall*)(void*, float*, const float*))0x009d1c90)(p, v, muzzle);
            if (v[0] != 0.f || v[1] != 0.f)
                memcpy(s.target, v, sizeof v), s.have = true;
        }
        void* foe = s.have ? nullptr : ((void*(__thiscall*)(void*))(*(UInt32**)a)[0x42C / 4])(a);
        void* state = foe ? *(void**)((char*)ctl + 0x9C) : nullptr;
        if (state)
        {
            const float* known = (const float*)((char*)state + 0x84);
            float v[3];
            ((void*(__cdecl*)(float*, void*, int))0x009a8600)(v, foe, 1);
            if (known[0] != 0.f || known[1] != 0.f)
            {
                s.target[0] = known[0], s.target[1] = known[1], s.target[2] = known[2] + v[2] - Pos(foe)[2];
                s.have = true;
            }
        }
        if (g_probe)
            fprintf(g_probe, "aimpose\t%u\t%.1f\t%08X\t%d\t%d\t%.2f\t%.2f\t%.2f\t%.2f\t%.2f\t%.2f\t%.3f\t%.0f\t%.0f\t%.0f\t%.0f\t%.0f\t%.0f\t%.1f\t%d\t%s\n", g_frame, NowMs(), s.id, s.have ? 1 : 0, ready ? 1 : 0,
                    s.want[0] * 57.29578f, s.want[1] * 57.29578f, s.yaw * 57.29578f, s.pitch * 57.29578f, s.off[0] * 57.29578f, s.off[1] * 57.29578f, s.gain,
                    s.target[0] - Pos(a)[0], s.target[1] - Pos(a)[1], s.target[2] - Pos(a)[2], cam::WorldPos(s.gun)[0] - Pos(a)[0], cam::WorldPos(s.gun)[1] - Pos(a)[1], cam::WorldPos(s.gun)[2] - Pos(a)[2],
                    Rot(a)[2] * 57.29578f, s.group, Plays(a, ctl));
    });
}

bool Install() { return mv::HookVtable(0x01087C8C, 0x009295c0, (void*)&TurnHook, &g_turnNext); }

#ifdef NC_TESTBUS
void Status()
{
    modlab::Out("aimpose %s: %u people, %u level aims, %u turns, %u bones written by others", g_on ? "on" : "off", (unsigned)g_st.size(), g_flat, g_applied, g_foreign);
    for (auto& e : g_st)
        modlab::Out("  %08X %s%s wants yaw %.1f pitch %.1f, has %.1f %.1f, gain %.3f", e.second.id, e.second.on ? "aims" : "not now", e.second.have ? " at a target" : "",
                    e.second.want[0] * 57.3f, e.second.want[1] * 57.3f, e.second.yaw * 57.3f, e.second.pitch * 57.3f, e.second.gain);
}
#endif
}  // namespace ap
