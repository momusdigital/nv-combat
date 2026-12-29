// claw.h: deathclaws that move and fight as Fallout 4's (25 Dec 2026; v2/design/DEATHCLAWS.md, v2/PLAN.md E). The body stays New Vegas's.
//
// The clips are the player's own Fallout 4's on New Vegas's skeleton (v2/design/claw/claw_set.py), in
// Data\meshes\creatures\deathclaw\nvcombat\. base\ holds group overrides (walk, run, strafes, turns, idle, attacks), given to each
// deathclaw with kNVSE's SetActorAnimationPath; special\ holds clips played by path (evades, staggers, taunts), their root motion beside
// them for dodge.h's carry.
//
// NV Destruction takes a deathclaw's mover over while it breaks through something (its manual byte, mover +0x71): we do nothing then.
//
// Hook sites taken: Creature's vtable +0x354 (GetTurnSpeed). Creature's Actor::Move is hitreact.h's.
#pragma once

namespace cq
{
float ScaleOf(void* a);  // aiclose.h
bool g_hasty = false;  // nc claw hasty on: the walks as they were before 26 Dec, for the proof (aiclose.h)
}
namespace claw
{
extern bool g_fight;
struct Body;
void Status();
void Legs(void* a, Body& b);
void More(void* a);
void NavGrid(float step, int n);  // aiclaw.h: what it means to do, for the probe
bool g_on = false;      // [Deathclaw] bF4Deathclaws
bool g_clips = true, g_turn = true;
const char* const kDir = "creatures\\deathclaw\\nvcombat\\";
UInt32 g_turnNext = 0;

template <class T> inline T& At(void* p, int off) { return *(T*)((char*)p + off); }
// the path it was given, each new one: the follower's solution (+0x0C), its nodes (+0x20, 0x3C bytes each, the point at +8)
void Path(void* a, UInt32 id, double now)
{
    static void* was = nullptr;
    static UInt32 count = 0;
    void *m = At<void*>(a, 0x190), *h = m ? At<void*>(m, 0x24) : nullptr, *s = h && At<UInt32>(h, 0) == 0x010923ec ? At<void*>(h, 0x0C) : nullptr;
    if (!s || (s == was && count == At<UInt32>(s, 0x28)))
        return;
    was = s, count = At<UInt32>(s, 0x28);
    fprintf(g_probe, "clawpath\t%u\t%.1f\t%08X\t%u", g_frame, now, id, count);
    for (UInt32 i = 0; i < count && i < 24; ++i)
    {
        const float* p = (const float*)(At<char*>(s, 0x24) + 0x3C * i + 8);
        fprintf(g_probe, "\t%.0f,%.0f", p[0], p[1]);
    }
    fprintf(g_probe, "\n");
}

// by the model it wears, as NV Destruction finds them (its plugin/game_claws.h): spawned ones have temporary base forms with an empty
// model, so up the template chain. Asked each time: the game uses those forms again for something else
bool IsClaw(void* a)
{
    void* b = a && FormType(a) == kFormType_Creature ? At<void*>(a, 0x20) : nullptr;
    for (int i = 0; i < 6 && b && FormType(b) == 0x2B; ++i, b = At<void*>(b, 0x54))
        if (const char* m = At<const char*>(b, 0xE0))
        {
            std::string s(m);
            for (char& c : s)
                c = (char)tolower(c);
            if (!s.empty())
                return s.find("deathclaw") != std::string::npos;
        }
    return false;
}

struct Body
{
    UInt32 id;
    std::string dir;  // the running legs' set over base\ (a banked run, the sprint), or ""
    float was = 0.f, turn = 0.f;  // heading last frame; degrees a second, smoothed
    double at = 0;
    bool ours = true;
    int legs = -1;                // broken ones
};
std::map<void*, Body> g_body;                 // main thread
CRITICAL_SECTION g_cs;
std::map<void*, UInt32> g_ours;               // for the turn hook, which runs on the AI's thread
std::map<void*, UInt32> g_rooted;             // a clip drives these: they don't turn (aiclaw.h)

bool Taken(void* a)  // by NV Destruction, or anyone else who drives the mover by hand
{
    void* mover = At<void*>(a, 0x190);
    return mover && At<UInt8>(mover, 0x71);
}
void Set(void* a, const std::string& dir, bool on)
{
    if (g_console)
        g_console->RunScriptLine2(("SetActorAnimationPath 0 " + std::string(on ? "1" : "0") + " \"" + kDir + dir + "\"").c_str(), (TESObjectREFR*)a, true);
}
bool Installed() { return dn::Have("creatures\\deathclaw\\nvcombat\\base\\mtfastforward.kf"); }

float __fastcall TurnHook(void* a, void* /*edx*/)
{
    float v = ((float(__thiscall*)(void*))g_turnNext)(a);
    if (!g_on || !g_turn)
        return v;
    EnterCriticalSection(&g_cs);
    bool ours = g_ours.count(a) != 0, rooted = g_rooted.count(a) != 0;
    LeaveCriticalSection(&g_cs);
    if (!ours || Taken(a))
        return v;
    if (rooted)
        return 0.f;
    // Fallout 4's Deathclaw race (MOVT): 180 degrees a second in place, 270 in a hard turn. New Vegas multiplies what it asks for here by a
    // setting when it faces something (0x009E16E0, 0x009E7D70: fCreature[Combat]TurnSpeedScale) and by 3 along a path (0x009E4800)
    UInt32 from = (UInt32)__builtin_return_address(0);
    if (from > 0x009e4800 && from < 0x009e4c60)
    {
        // APPROX(claw-hard-turn): Fallout 4 takes the hard turn's rate by how sharp the corner is. New Vegas also slows the turn by the angle
        // left to the path's next point over 90 degrees, down to a fortieth: taken out again here
        void *m = At<void*>(a, 0x190), *h = m ? At<void*>(m, 0x24) : nullptr;
        const float *p = Pos(a), *q = h ? &At<float>(h, 0x34) : p;
        float sharp = cq::g_hasty ? 1.f : std::min(1.f, fabsf(remainderf(atan2f(q[0] - p[0], q[1] - p[1]) - Rot(a)[2], 6.2831853f)) / 1.5707963f);
        return (180.f + 90.f * sharp) / 3.f / std::max(sharp, .15f);
    }
    bool fight = At<void*>(a, 0x68) && ai::ControllerOf(a);
    float scale = *(float*)(fight ? 0x011f2b14 : 0x011f2c14);
    return 180.f / (scale > 0.f ? scale : 1.25f);
}

// Its head and neck are solid to the player. Fallout 4's deathclaw goes on all fours: its snout is 150 units ahead of where it stands, New
// Vegas's own 56 (standing) to 121 (running), and only a narrow upright capsule collides. Up close the player's eye was in its neck and looked
// into the hollow model (the creator, 27 Dec). A bar from the chest to the snout, on the ground plan: neither walks into it; where a swing
// brings the head down on him, the body gives way.
bool g_solid = true;
const float kSnout = 40.f, kNeck = 34.f, kEye = 22.f, kGive = 900.f;  // the snout past the head's joint, half the head's width (deathclaw.nif); from the eye to the camera's near side and a frame's lag; units a second
// how the player at `you` stands to the bar of `a` once it has moved by `by`: out[2] the shortest way out for him (world); false when outside
bool InBar(void* a, const float* by, const float* you, float* out)
{
    void *root = hr::Root3D(a), *head = root ? cam::FindNode(root, "Bip01 Head") : nullptr, *chest = root ? cam::FindNode(root, "Bip01 Spine1") : nullptr;
    if (!head || !chest)
        return false;
    const float size = cq::ScaleOf(a), r = kNeck * size + kEye;
    float h[3], c[3];
    for (int i = 0; i < 3; ++i)
        h[i] = At<float>(head, 0x8C + 4 * i), c[i] = At<float>(chest, 0x8C + 4 * i);
    if (h[2] > you[2] + 230.f * size || h[2] < you[2] - 40.f)  // over his head, or below his feet
        return false;
    float dx = h[0] - c[0], dy = h[1] - c[1], len = sqrtf(dx * dx + dy * dy);
    const float z = Rot(a)[2];
    if (len < 1.f)
        dx = sinf(z), dy = cosf(z);
    else
        dx /= len, dy /= len;
    const float full = len + kSnout * size - kNeck * size * .5f, x = you[0] - c[0] - by[0], y = you[1] - c[1] - by[1];
    const float along = std::max(0.f, std::min(full, x * dx + y * dy)), ex = x - dx * along, ey = y - dy * along, d = sqrtf(ex * ex + ey * ey);
    if (d >= r)
        return false;
    if (d < 1.f)
        out[0] = dx * r, out[1] = dy * r;
    else
        out[0] = ex / d * (r - d), out[1] = ey / d * (r - d);
    return true;
}
bool Meets(void* a) { return g_solid && a && mv::AV(a, 16) > 0.f && hr::LifeState(a) == 0; }
// a deathclaw of ours about to move by v (its own frame: right, forward)
void HoldOff(void* a, float dt, float* v)
{
    void* p = ::nc::Player();
    if (!v || dt <= 0.f || !Meets(p) || !Meets(a))
        return;
    EnterCriticalSection(&g_cs);
    const bool ours = g_ours.count(a) != 0;
    LeaveCriticalSection(&g_cs);
    if (!ours || fabsf(Pos(a)[0] - Pos(p)[0]) + fabsf(Pos(a)[1] - Pos(p)[1]) > 600.f)
        return;
    const float z = Rot(a)[2], s = sinf(z), c = cosf(z), by[2] = {v[0] * c + v[1] * s, v[1] * c - v[0] * s};
    float out[2];
    if (!InBar(a, by, Pos(p), out))
        return;
    // It turns 180 degrees a second with its head 100 units out: the head stays by him and the body swings round it, at up to kGive
    const float need = sqrtf(out[0] * out[0] + out[1] * out[1]), n[2] = {out[0] / need, out[1] / need}, step = std::max(0.f, by[0] * n[0] + by[1] * n[1]);
    const float take = std::min(need, step + kGive * dt), w[2] = {by[0] - n[0] * take, by[1] - n[1] * take};
    v[0] = w[0] * c - w[1] * s, v[1] = w[0] * s + w[1] * c;
}
// the player about to move by v: along it, not into it
void HoldPlayer(void* p, float dt, float* v)
{
    if (!v || dt <= 0.f || !Meets(p))
        return;
    void* close[8];
    int n = 0;
    EnterCriticalSection(&g_cs);
    for (auto& e : g_ours)
        if (n < 8)
            close[n++] = e.first;
    LeaveCriticalSection(&g_cs);
    const float z = Rot(p)[2], s = sinf(z), c = cosf(z), none[2] = {0.f, 0.f};
    for (int i = 0; i < n; ++i)
    {
        const float w[2] = {v[0] * c + v[1] * s, v[1] * c - v[0] * s}, to[3] = {Pos(p)[0] + w[0], Pos(p)[1] + w[1], Pos(p)[2]};
        float out[2];
        if (!Meets(close[i]) || fabsf(Pos(close[i])[0] - to[0]) + fabsf(Pos(close[i])[1] - to[1]) > 600.f || !InBar(close[i], none, to, out))
            continue;
        const float d = sqrtf(out[0] * out[0] + out[1] * out[1]), nx = out[0] / d, ny = out[1] / d, in = -(w[0] * nx + w[1] * ny);
        if (in <= 0.f)
            continue;
        const float k = std::min(in, d), q[2] = {w[0] + nx * k, w[1] + ny * k};
        v[0] = q[0] * c - q[1] * s, v[1] = q[0] * s + q[1] * c;
    }
}
void Drop(void* a, Body& b)
{
    if (!b.dir.empty())
        Set(a, b.dir, false);
    Set(a, "base", false);
}
void Frame()
{
    static double look = 0;
    double now = NowMs();
    if (now >= look)
    {
        look = now + 250.0;
        if ((g_on && g_clips && Installed()) || g_probe)
            dn::ForHigh([](void* a) {
                if (g_body.count(a) || !IsClaw(a) || !hr::Root3D(a))
                    return;
                bool ours = g_on && g_clips && Installed();
                g_body[a] = {FormID(a), "", Rot(a)[2], 0.f, 0, ours};
                if (!ours)  // only watched, for the probe
                    return;
                Set(a, "base", true);
                lean::Replay(a);  // what already plays: a standing one keeps New Vegas's idle until its next group
                EnterCriticalSection(&g_cs);
                g_ours[a] = FormID(a);
                LeaveCriticalSection(&g_cs);
            });
    }
    for (auto it = g_body.begin(); it != g_body.end();)
    {
        void* a = it->first;
        Body& b = it->second;
        bool same = LookupForm(b.id) == a;
        if (!same || (b.ours ? !g_on || !g_clips : (g_on && g_clips) || !g_probe))
        {
            if (same && b.ours)
                Drop(a, b);
            EnterCriticalSection(&g_cs);
            g_ours.erase(a);
            LeaveCriticalSection(&g_cs);
            it = g_body.erase(it);
            continue;
        }
        float dt = b.at > 0 ? (float)(now - b.at) / 1000.f : 0.f;
        if (dt > 0.f)
            b.turn = remainderf(Rot(a)[2] - b.was, 6.2831853f) * kRad2DegF / dt;
        b.was = Rot(a)[2], b.at = now;
        if (b.ours)
            Legs(a, b);
        if (g_probe)
        {
            float* p = Pos(a);
            void* ad = ((void*(__thiscall*)(void*))0x008b70d0)(a);
            fprintf(g_probe, "claw\t%u\t%.1f\t%08X\t%.1f\t%.1f\t%.1f\t%.4f\t%.0f\t%d", g_frame, now, b.id, p[0], p[1], p[2], Rot(a)[2], mv::AV(a, 16), Taken(a));
            for (int i = 0; ad && i < 8; ++i)
                if (char* seq = At<char*>(ad, 0xE0 + 4 * i))
                    fprintf(g_probe, "\t%d:%s:%d:%.2f", i, At<char*>(seq, 8) ? At<char*>(seq, 8) : "?", At<int>(seq, 0x44), At<float>(seq, 0x1C));
            fprintf(g_probe, "\n");
            const float* you = Pos(::nc::Player());
            fprintf(g_probe, "clawvs\t%u\t%.1f\t%08X\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f", g_frame, now, b.id, p[0], p[1], you[0], you[1], Rot(a)[2]);
            More(a);
            fprintf(g_probe, "\n");
            Path(a, b.id, now);
            if (void* root = hr::Root3D(a))
            {
                fprintf(g_probe, "clawfoot\t%u\t%.1f\t%08X", g_frame, now, b.id);
                for (const char* n : {"Bip01 L Toe0", "Bip01 L Toe1", "Bip01 L Toe2", "Bip01 R Toe0", "Bip01 R Toe1", "Bip01 R Toe2", "Bip01 Head", "Bip01 L Finger21", "Bip01 R Finger21"})
                    if (void* m = cam::FindNode(root, n))
                        fprintf(g_probe, "\t%.2f\t%.2f\t%.2f", At<float>(m, 0x8C), At<float>(m, 0x90), At<float>(m, 0x94));
                for (const char* n : {"Bip01 L Toe0", "Bip01 L Toe1", "Bip01 L Toe2", "Bip01 R Toe0", "Bip01 R Toe1", "Bip01 R Toe2", "Bip01 Head", "Bip01 L Finger21", "Bip01 R Finger21"})
                {
                    void* m = cam::FindNode(root, n);
                    float z = 0.f;
                    const bool land = m && da::Land(&At<float>(m, 0x8C), z);
                    fprintf(g_probe, "\t%.2f", land ? z : -99999.f);  // the land's height under each
                }
                void* c = mv::CharController(a);
                fprintf(g_probe, "\t%.4f\t%.4f\t%08X\n", c ? At<float>(c, 0x550) : 0.f, c ? At<float>(c, 0x554) : 0.f, c ? At<UInt32>(c, 0x414) : 0);
            }
        }
        ++it;
    }
}
void Reset()
{
    g_body.clear();
    EnterCriticalSection(&g_cs);
    g_ours.clear();
    g_rooted.clear();
    LeaveCriticalSection(&g_cs);
}
void LoadSwings();
void InstallFight();
void Load()
{
    std::vector<std::string> v;
    dg::Files("creatures\\deathclaw\\nvcombat", ".kf", v);
    for (auto& n : v)
        dn::g_have[n] = true;
    v.clear();
    dg::Files("creatures\\deathclaw\\nvcombat\\special", ".tsv", v);
    for (auto& n : v)
        dg::LoadTrack((n.substr(0, n.size() - 3) + "kf").c_str());
    LoadSwings();
}
void Install()
{
    InitializeCriticalSection(&g_cs);
    g_on = IniBool("Deathclaw", "bF4Deathclaws", true);
    g_clips = IniBool("Deathclaw", "bClips", true);
    g_turn = IniBool("Deathclaw", "bTurn", true);
    life::OnReset(Reset);
    bool t = mv::HookVtable(0x010870AC + 0x354, 0x008d47f0, (void*)&TurnHook, &g_turnNext);
    InstallFight();
    Log("hooks: Fallout 4's deathclaws %s (%s)", t ? "ok" : "FAILED", g_on ? "on" : "off");
}

#ifdef NC_TESTBUS
// what New Vegas's path builder does with the straight way (0x006CC5E0): not looked at for avoid nodes, not clear, clear
volatile long g_ways[3] = {0, 0, 0};
float g_wayRadius = 0.f;
UInt32 g_avoidNext = 0, g_straightNext = 0;
void* __fastcall AvoidWatch(void* request, void*)
{
    void* v = ((void*(__thiscall*)(void*))g_avoidNext)(request);
    if (v)
        InterlockedIncrement(&g_ways[0]);
    if (v && g_probe)
    {
        EnterCriticalSection(&g_cs);
        fprintf(g_probe, "avoid\t%u\t%.1f\t%u", g_frame, NowMs(), At<UInt32>(v, 8));
        for (UInt32 i = 0; i < At<UInt32>(v, 8) && i < 6; ++i)
        {
            const float* f = (const float*)(At<char*>(v, 4) + 0x24 * i);
            fprintf(g_probe, "\t%.0f,%.0f,%.0f,%.1f,%.1f,%.1f,%.1f,%.1f,%X", f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7], *(const UInt32*)(f + 8));
        }
        fprintf(g_probe, "\n");
        LeaveCriticalSection(&g_cs);
    }
    return v;
}
bool __fastcall StraightWatch(void* builder, void*, void* from, void* to)
{
    bool r = ((bool(__thiscall*)(void*, void*, void*))g_straightNext)(builder, from, to);
    g_wayRadius = At<float>(At<void*>(builder, 0), 0x68);
    InterlockedIncrement(&g_ways[r ? 2 : 1]);
    return r;
}
int Verb(const std::vector<std::string>& t)
{
    if (t[1] != "claw")
        return 0;
    if (t.size() >= 3 && (t[2] == "on" || t[2] == "off"))
        g_on = t[2] == "on";
    else if (t.size() >= 4 && (t[2] == "clips" || t[2] == "turn" || t[2] == "fight" || t[2] == "solid"))
        (t[2] == "clips" ? g_clips : t[2] == "turn" ? g_turn : t[2] == "solid" ? g_solid : g_fight) = t[3] == "on";
    else if (t.size() >= 3 && t[2] == "ways")
    {
        if (!g_avoidNext)
            HookCall(0x006cc627, 0x0069e390, (void*)&AvoidWatch, &g_avoidNext), HookCall(0x006cc666, 0x006cd1f0, (void*)&StraightWatch, &g_straightNext);
        modlab::Out("ways: %ld with things to avoid, %ld not clear, %ld clear; radius %.0f", g_ways[0], g_ways[1], g_ways[2], g_wayRadius);
    }
    else if (t.size() >= 5 && t[2] == "nav")
        NavGrid((float)atof(t[3].c_str()), atoi(t[4].c_str()));
    else if (t.size() >= 4 && t[2] == "hasty")
        cq::g_hasty = t[3] == "on";
    else if (t.size() >= 5 && t[3] == "play")  // nc claw SEL play NAME: a special clip, carried
    {
        if (void* a = modlab::Target(t[2]))
        {
            std::string kf = std::string(kDir) + "special\\" + t[4] + ".kf";
            g_console->RunScriptLine2(("PlayAnimationPath \"" + kf + "\" 0").c_str(), (TESObjectREFR*)a, true);
            dg::Carry(a, kf.c_str());
        }
    }
    modlab::Out("claw: %s, clips %d (installed %d), turn %d, %u bodies", g_on ? "on" : "off", g_clips, Installed(), g_turn, (unsigned)g_body.size());
    Status();
    return 1;
}
#endif
}  // namespace claw
