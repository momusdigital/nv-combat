// smooth.h: people go from one animation into the next from the pose they are seen in (26 Dec 2026, the creator: people shot while they
// lean and fire "instantly snap out of that animation ... there was no transition").
//
// Fallout 4 blends states from the pose the body has (hkbBlendingTransitionEffect), however a transition is cut short by another. New
// Vegas blends sequence against sequence: one started while another still blends in, or a clip that ends where nothing under it is
// ready, moves the body in one frame. In the creator's second session: 23 to 38 units at the head as people left their lean, 55 and
// 69 as a legs-down fall ended.
//
// So each person's bones are remembered as shown. When the animation's own pose jumps (Jumped), or something here starts a clip that
// should be blended longer (Fade), the shown pose is kept and crossed over to the live one in an S curve. It runs after the animation and the aim turn,
// before the hits' turn (hittwist.h, which has the hook), and is taken off again before the next animation update, as those are.
// APPROX(pose-fade): the time for a jump (g_jumpSec) and what counts as one (Jumped) are this mod's, not read from Fallout 4.
//
// Hook sites taken: none. Not for the player, nor for a body in ragdoll.
#pragma once

namespace sm
{
bool g_on = true;       // [Shot] bPoseFade; nc fade on|off
float g_jumpSec = .25f;  // a jump nobody announced
UInt32 g_jumps = 0, g_fades = 0;
UInt32 g_watch = 0;  // nc fade watch SEL: whose hips and head the probe has every frame

struct Quat { float w, x, y, z; };
Quat FromMat(const float* m)
{
    Quat q;
    const float t = m[0] + m[4] + m[8];
    if (t > 0.f)
    {
        float s = sqrtf(t + 1.f) * 2.f;
        q = {.25f * s, (m[7] - m[5]) / s, (m[2] - m[6]) / s, (m[3] - m[1]) / s};
    }
    else if (m[0] > m[4] && m[0] > m[8])
    {
        float s = sqrtf(std::max(0.f, 1.f + m[0] - m[4] - m[8])) * 2.f;
        q = {(m[7] - m[5]) / s, .25f * s, (m[1] + m[3]) / s, (m[2] + m[6]) / s};
    }
    else if (m[4] > m[8])
    {
        float s = sqrtf(std::max(0.f, 1.f + m[4] - m[0] - m[8])) * 2.f;
        q = {(m[2] - m[6]) / s, (m[1] + m[3]) / s, .25f * s, (m[5] + m[7]) / s};
    }
    else
    {
        float s = sqrtf(std::max(0.f, 1.f + m[8] - m[0] - m[4])) * 2.f;
        q = {(m[3] - m[1]) / s, (m[2] + m[6]) / s, (m[5] + m[7]) / s, .25f * s};
    }
    return q;
}
void ToMat(const Quat& q, float* m)
{
    const float x = q.x, y = q.y, z = q.z, w = q.w;
    m[0] = 1 - 2 * (y * y + z * z), m[1] = 2 * (x * y - w * z), m[2] = 2 * (x * z + w * y);
    m[3] = 2 * (x * y + w * z), m[4] = 1 - 2 * (x * x + z * z), m[5] = 2 * (y * z - w * x);
    m[6] = 2 * (x * z - w * y), m[7] = 2 * (y * z + w * x), m[8] = 1 - 2 * (x * x + y * y);
}
float Cos(const Quat& a, const Quat& b) { return a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z; }
float Between(const Quat& a, const Quat& b) { return 2.f * acosf(std::min(1.f, fabsf(Cos(a, b)))) * 57.29578f; }
Quat Cross(const Quat& a, const Quat& b, float u)  // from a to b
{
    float c = Cos(a, b), sg = c < 0.f ? -1.f : 1.f, ka = 1.f - u, kb = u;
    c = std::min(1.f, fabsf(c));
    if (c < .9995f)
    {
        const float th = acosf(c), s = sinf(th);
        ka = sinf((1.f - u) * th) / s, kb = sinf(u * th) / s;
    }
    kb *= sg;
    Quat q = {a.w * ka + b.w * kb, a.x * ka + b.x * kb, a.y * ka + b.y * kb, a.z * ka + b.z * kb};
    const float l = sqrtf(Cos(q, q));
    if (l > 1e-6f)
        q.w /= l, q.x /= l, q.y /= l, q.z /= l;
    return q;
}

inline float* LocalPos(void* o) { return (float*)((char*)o + 0x58); }
// what has to move for a jump: the trunk and the legs (a gun's kick and a blow turn the arms this fast)
const char* const kTrunk[] = {"Bip01 NonAccum", "Bip01 Pelvis", "Bip01 Spine", "Bip01 Spine1", "Bip01 Spine2", "Bip01 L Thigh", "Bip01 R Thigh", "Bip01 L Calf", "Bip01 R Calf"};

struct Bone
{
    char* node;
    bool trunk;
    Quat live, shown, from;            // the animation's own last frame, as shown, and what a fade leaves
    float liveT[3], shownT[3], fromT[3];
    float base[12], wrote[12];         // the bone as the animation left it, and as written over it
    float turned;                      // degrees, the frame before
};
struct St
{
    UInt32 id = 0;
    void* root = nullptr;
    std::vector<Bone> b;
    bool primed = false, wrote = false, dead = false;
    double last = 0, start = 0;
    float sec = 0.f;                   // the fade under way, or 0
    float want = 0.f;                  // asked for by Fade: starts at the next update
    int jumped = -1;                   // for the probe's row, written on the main thread
    float by = 0.f, moved = 0.f;
};
std::map<void*, St> g_st;  // entries come and go on the main thread only (Frame), as hittwist.h's

void Gather(char* node, St& s, int depth = 0)
{
    if (!node || depth > 40)
        return;
    const char* n = *(const char**)(node + 8);
    if (n && strcmp(n, "Bip01") && (!strncmp(n, "Bip01", 5) || !strcmp(n, "Weapon")))
    {
        Bone b = {};
        b.node = node;
        for (const char* t : kTrunk)
            b.trunk |= !strcmp(n, t);
        s.b.push_back(b);
    }
    if (n && !strcmp(n, "Weapon"))
        return;
    if (!((void*(__thiscall*)(void*))(*(UInt32**)node)[0x0C / 4])(node))  // IsNode
        return;
    char** kids = *(char***)(node + 0xA0);
    const UInt16 count = *(UInt16*)(node + 0xA6);
    for (UInt16 i = 0; kids && i < count; ++i)
        Gather(kids[i], s, depth + 1);
}

// the pose now is kept and crossed over in `sec` seconds (main thread, before the clip starts)
void Fade(void* a, float sec)
{
    if (!g_on)
        return;
    auto it = g_st.find(a);
    if (it != g_st.end())
        it->second.want = std::max(it->second.want, sec);
}

void Undo(void* a)
{
    auto it = g_st.find(a);
    if (it == g_st.end() || !it->second.wrote || it->second.dead || hr::Root3D(a) != it->second.root)
        return;
    St& s = it->second;
    s.wrote = false;
    for (Bone& b : s.b)
    {
        float *R = cam::LocalRot(b.node), *T = LocalPos(b.node), d = 0.f;
        for (int i = 0; i < 9; ++i)
            d = std::max(d, fabsf(R[i] - b.wrote[i]));
        if (d < .03f)  // nobody else wrote it since
            memcpy(R, b.base, 36);
        if (fabsf(T[0] - b.wrote[9]) + fabsf(T[1] - b.wrote[10]) + fabsf(T[2] - b.wrote[11]) < .05f)
            memcpy(T, b.base + 9, 12);
    }
}

void Apply(void* a)  // on New Vegas's animation workers
{
    auto it = g_st.find(a);
    if (it == g_st.end() || it->second.dead)
        return;
    St& s = it->second;
    if (hr::Root3D(a) != s.root)
    {
        s.dead = true;
        return;
    }
    const UInt32 life = hr::LifeState(a);
    if (!g_on || life == 1 || life == 2)
    {
        s.primed = false, s.sec = 0.f;
        return;
    }
    const double now = NowMs();
    const float dt = (float)((now - s.last) / 1000.0);
    if (dt <= 0.f)  // a menu
        return;
    s.last = now;
    if (!s.primed || dt > .15f)  // unseen until now, or not updated for a while
        s.primed = false, s.sec = s.want = 0.f;
    // the animation's pose, and how far each part of the trunk turned since the last frame
    float by = 0.f, moved = 0.f;
    int who = -1;
    const float least = std::max(14.f, 840.f * dt);
    for (size_t i = 0; i < s.b.size(); ++i)
    {
        Bone& b = s.b[i];
        const Quat q = FromMat(cam::LocalRot(b.node));
        const float* T = LocalPos(b.node);
        if (s.primed && b.trunk)
        {
            const float turn = Between(q, b.live), way = sqrtf((T[0] - b.liveT[0]) * (T[0] - b.liveT[0]) + (T[1] - b.liveT[1]) * (T[1] - b.liveT[1]) + (T[2] - b.liveT[2]) * (T[2] - b.liveT[2]));
            // a jump comes from nothing; what an animation turns fast it turned nearly as fast the frame before
            if (turn > least && turn > 3.f * b.turned && turn > by)
                by = turn, who = (int)i;
            if (way > std::max(6.f, 360.f * dt) && way > moved)
                moved = way, who = who < 0 ? (int)i : who;
            b.turned = turn;
        }
        b.live = q;
        memcpy(b.liveT, T, 12);
    }
    float start = s.want;
    s.want = 0.f;
    if (who >= 0 && s.primed)
    {
        ++g_jumps;
        s.jumped = who, s.by = by, s.moved = moved;
        const float left = s.sec > 0.f ? s.sec - (float)((now - s.start) / 1000.0) : 0.f;
        start = std::max({start, g_jumpSec, left});
    }
    if (start > 0.f && s.primed)
    {
        ++g_fades;
        for (Bone& b : s.b)
            b.from = b.shown, memcpy(b.fromT, b.shownT, 12);
        s.sec = start, s.start = now - dt * 1000.0;  // this frame is already on its way
    }
    float u = s.sec > 0.f ? (float)((now - s.start) / 1000.0) / s.sec : 1.f;
    if (u >= 1.f)
        s.sec = 0.f, u = 1.f;
    u = u * u * (3.f - 2.f * u);
    for (Bone& b : s.b)
    {
        if (s.sec <= 0.f)
        {
            b.shown = b.live, memcpy(b.shownT, b.liveT, 12);
            continue;
        }
        float *R = cam::LocalRot(b.node), *T = LocalPos(b.node);
        memcpy(b.base, R, 36), memcpy(b.base + 9, T, 12);
        b.shown = Cross(b.from, b.live, u);
        ToMat(b.shown, R);
        for (int i = 0; i < 3; ++i)
            T[i] = b.shownT[i] = b.fromT[i] + (b.liveT[i] - b.fromT[i]) * u;
        memcpy(b.wrote, R, 36), memcpy(b.wrote + 9, T, 12);
        s.wrote = true;
    }
    s.primed = true;
}

// once a frame on the main thread, no worker running: everyone near gets an entry
void Frame()
{
#ifdef NC_TESTBUS
    if (void* a = g_probe && g_watch ? LookupForm(g_watch) : nullptr; a && hr::Root3D(a))  // the hips and the head as drawn, about where he stands (fix_lab.py)
    {
        const float* at = Pos(a);
        fprintf(g_probe, "shown\t%u\t%.1f\t%08X\t%.2f\t%.2f\t%.2f", g_frame, NowMs(), g_watch, at[0], at[1], at[2]);
        for (const char* n : {"Bip01 Pelvis", "Bip01 Head"})
            if (void* o = cam::FindNode(hr::Root3D(a), n))
                fprintf(g_probe, "\t%.2f %.2f %.2f", cam::WorldPos(o)[0] - at[0], cam::WorldPos(o)[1] - at[1], cam::WorldPos(o)[2] - at[2]);
        fprintf(g_probe, "\n");
    }
#endif
    for (auto it = g_st.begin(); it != g_st.end();)
    {
        St& s = it->second;
        void* a = it->first;
        const bool same = !s.dead && LookupForm(s.id) == a && hr::Root3D(a) == s.root;
#ifdef NC_TESTBUS
        if (same && s.jumped >= 0 && g_probe)  // which bone, how far, and what every section plays
        {
            fprintf(g_probe, "jump\t%u\t%.1f\t%08X\t%s\t%.1f\t%.1f", g_frame, NowMs(), s.id, *(const char**)(s.b[s.jumped].node + 8), s.by, s.moved);
            if (void* ad = ((void*(__thiscall*)(void*))0x008b70d0)(a))
                for (int i = 0; i < 8; ++i)
                    if (char* seq = *(char**)((char*)ad + 0xE0 + 4 * i))
                    {
                        const char *n = *(char**)(seq + 8) ? *(char**)(seq + 8) : "?", *base = strrchr(n, '\\');
                        fprintf(g_probe, "\t%d:%s:%d:%.2f", i, base ? base + 1 : n, *(int*)(seq + 0x44), *(float*)(seq + 0x1C));
                    }
            fprintf(g_probe, "\n");
        }
#endif
        s.jumped = -1;
        if (!same || !g_on || hr::LifeState(a) == 2)
        {
            if (same && hr::LifeState(a) != 2)
                Undo(a);
            it = g_st.erase(it);
        }
        else
            ++it;
    }
    if (!g_on)
        return;
    dn::ForHigh([](void* a) {
        void* root = dn::Person(a) && hr::LifeState(a) != 1 && hr::LifeState(a) != 2 ? hr::Root3D(a) : nullptr;
        if (!root || g_st.count(a) || !cam::FindNode(root, "Bip01 Spine2"))
            return;
        St s;
        s.id = FormID(a), s.root = root;
        Gather((char*)root, s);
        g_st[a] = std::move(s);
    });
}
void Reset() { g_st.clear(); }

#ifdef NC_TESTBUS
int Verb(const std::vector<std::string>& t)  // nc fade on|off | nc fade sec S
{
    if (t[1] != "fade")
        return 0;
    if (t.size() > 2 && (t[2] == "on" || t[2] == "off"))
        g_on = t[2] == "on";
    if (t.size() > 3 && t[2] == "watch")
        g_watch = modlab::Target(t[3]) ? FormID(modlab::Target(t[3])) : 0;
    if (t.size() > 3 && t[2] == "sec")
        g_jumpSec = (float)atof(t[3].c_str());
    modlab::Out("fade %s (%.2f s): %u jumps, %u fades, %u people", g_on ? "on" : "off", g_jumpSec, g_jumps, g_fades, (unsigned)g_st.size());
    return 1;
}
#endif
}  // namespace sm
