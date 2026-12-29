// dodge.h: Fallout 4's dodge animations on New Vegas's people when New Vegas's combat AI dodges (13 Dec 2026; the
// creator's go-ahead for the hook; audit/AUDIT.md "Four enemy animation ports", section 4).
//
// New Vegas never plays a dodge animation for an armed NPC: CombatProcedureEngageTarget's update (0x009d3b80,
// fallout/ai/combat/combatprocedureengagetarget.cpp) picks a side point (CombatController FindDodge 0x0099e190) and walks
// there with its normal movement (Actor StartPath 0x008b3630, thiscall(actor, PathingRequest*) -> bool), at two places:
// 0x009d424b (the dodge when the target is too far or too close, m_iFadeIndex 6) and 0x009d470b (the timed dodge,
// m_iFadeIndex 7). Both calls are hooked: when the path starts for a person holding a gun, F4's WPNDodgeLeft / Right
// of the grip (anim/enemy_set.py's characters\_male\nvcombat\dodge\<grip>\) plays, the side picked from the path it is about
// to run, as F4's CombatBehaviorDodgeThreat::Enter (0x1410e1810) does. F4's tree never reaches the _var1 clips.
// F4 decides dodges itself (CombatBehaviorDodgeThreat, enemy AI: out of scope since 10 Dec); here New Vegas decides.
// The clip plays in place (its root motion stripped at build) and the actor is carried along that root motion instead:
// anim/enemy_set.py writes it next to the clip (<clip>.tsv: t, right, forward in New Vegas units) and Apply adds it to
// the actor's movement in Actor::Move (hitreact.h's knockback hook), in the actor's own frame
// (without it the dodge moves nobody, 13 Dec: kNVSE's clip holds New Vegas's walk still).
//
// The carry owns the actor's ground movement while it runs (13 Dec; audit/AUDIT.md "Movement amounts", gap M3): New
// Vegas moves an NPC by the playing animation's root delta (MovementAnimation::GetMovement 0x00494390, then Actor::Move
// from Actor 0x00886cb0), and in a fight its walk keeps playing under our clip, so its root motion mixed in (3 of 10
// hits and staggers came out 30-55% off, and the dodge's own side-step path added on top). F4 drives the controller by
// the clip's root motion alone while the state is animation-driven (MovementHandlerAgentAnimationDriven::
// UpdateSmallDelta 0x140280e20: root delta x scale, nothing else). So Apply drops New Vegas's horizontal step and moves
// the actor by the track only (vertical kept: gravity, slopes). Hit reactions and staggers are carried too: Carry() from
// hitreact.h with anim/clip_tracks.py's <clip>.tsv. [Shot] bClipOwnsMove=0 / nc dodge own off adds on top instead.
//
// Hook sites taken: 0x009d424b, 0x009d470b (calls of 0x008b3630).
#pragma once

namespace dg
{
bool g_on = true;  // [Shot] bEnemyDodges; nc dodge on|off
UInt32 g_starts = 0, g_played = 0, g_skipped = 0;
UInt32 g_next[2] = {0x008b3630, 0x008b3630};
float g_cooldown = 1.5f;

struct Pending
{
    UInt32 id;
    float side, dist;  // the way to the path's goal: + right of the heading, and how far
};
std::map<void*, Pending> g_pending;

// the dodge's root motion, read once per clip
struct Track
{
    std::vector<float> t, x, y, turn;  // turn: radians to the left, a creature's turning clip (else empty)
};
std::map<std::string, Track> g_tracks;
struct Slide
{
    const Track* tr;
    double start;
    float heading, lx, ly;  // the heading at the start; the last place along the track (local)
    float sx, sy, ax, ay;   // the actor's place at the start; what was added (world), for the dodgeend row
    float turn = 0.f;       // how far it has turned it
    UInt32 id = 0;
    float stop = 0.f, foe[2] = {0.f, 0.f};  // no nearer to him than this (a swing's lunge, aimelee.h)
    float rate = 1.f, in = .25f;  // how fast its clip runs; how long the clip takes to come in
};
std::map<void*, Slide> g_slide;
UInt32 g_slides = 0, g_carries = 0;
bool g_own = true;  // [Shot] bClipOwnsMove; nc dodge own on|off

// the names of the files under Data\\meshes\\<dir> that end so, for reading them at the menu (FAULTS.md F26)
void Files(const std::string& dir, const char* end, std::vector<std::string>& out)
{
    WIN32_FIND_DATAA d;
    HANDLE h = FindFirstFileA(("Data\\meshes\\" + dir + "\\*").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE)
        return;
    do
    {
        std::string n = d.cFileName;
        if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        {
            if (n != "." && n != "..")
                Files(dir + "\\" + n, end, out);
        }
        else if (n.size() > strlen(end) && !_stricmp(n.c_str() + n.size() - strlen(end), end))
            out.push_back(dir + "\\" + n);
    } while (FindNextFileA(h, &d));
    FindClose(h);
}

const Track* LoadTrack(const char* kf)
{
    std::string key(kf);
    auto it = g_tracks.find(key);
    if (it != g_tracks.end())
        return it->second.t.empty() ? nullptr : &it->second;
    Track& tr = g_tracks[key];
    std::string p = "Data\\meshes\\" + key;
    p = p.substr(0, p.size() - 3) + ".tsv";
    if (FILE* f = fopen(p.c_str(), "r"))
    {
        char line[160];
        bool turns = false;
        while (fgets(line, sizeof line, f))
        {
            float a, b, c, d = 0.f;
            if (sscanf(line, "%f %f %f %f", &a, &b, &c, &d) < 3)
                continue;
            tr.t.push_back(a), tr.x.push_back(b), tr.y.push_back(c), tr.turn.push_back(d);
            turns |= fabsf(d) > .01f;
        }
        if (!turns)
            tr.turn.clear();
        fclose(f);
    }
    return tr.t.empty() ? nullptr : &tr;
}

void Load()
{
    std::vector<std::string> v;
    Files("characters\\_male\\nvcombat", ".tsv", v);
    for (auto& n : v)
        LoadTrack((n.substr(0, n.size() - 3) + "kf").c_str());
    Log("dodge: %u tracks", (unsigned)g_tracks.size());
}

// Actor::Move (hitreact.h kb::CharMoveHook): v is this frame's displacement
void Apply(void* actor, float dt, float* v)
{
    if (g_slide.empty() || !v)
        return;
    auto it = g_slide.find(actor);
    if (it == g_slide.end())
        return;
    Slide& s = it->second;
    const Track& tr = *s.tr;
    float t = (float)((NowMs() - s.start) / 1000.0);
    // MovementAgentAnimationDriven's GetDeltaTransform (0x140800740): each playing clip's step by its weight. The clip comes in
    // over 0.25 s, the walk it takes over from has the rest
    float w = std::min(1.f, t / s.in);
    t *= s.rate;
    if (g_own)
    {
        v[0] *= 1.f - w;
        v[1] *= 1.f - w;
    }
    else
        w = 1.f;
    size_t n = tr.t.size();
    float x = tr.x[n - 1], y = tr.y[n - 1], turn = tr.turn.empty() ? 0.f : tr.turn[n - 1];
    if (t < tr.t[n - 1])
    {
        size_t i = 1;
        while (i < n - 1 && tr.t[i] < t)
            ++i;
        float u = (t - tr.t[i - 1]) / std::max(1e-4f, tr.t[i] - tr.t[i - 1]);
        u = std::min(1.f, std::max(0.f, u));
        x = tr.x[i - 1] + (tr.x[i] - tr.x[i - 1]) * u;
        y = tr.y[i - 1] + (tr.y[i] - tr.y[i - 1]) * u;
        if (!tr.turn.empty())
            turn = tr.turn[i - 1] + (tr.turn[i] - tr.turn[i - 1]) * u;
    }
    float dx = (x - s.lx) * w, dy = (y - s.ly) * w;
    if (!tr.turn.empty())  // the track is in the frame it started in; the actor has turned with it since
    {
        float c = cosf(s.turn), sn = sinf(s.turn), px = dx;
        dx = px * c + dy * sn, dy = dy * c - px * sn;
        ((void(__thiscall*)(void*, float))(*(void***)actor)[0x2C4 / 4])(actor, *(float*)((char*)actor + 0x2C) - (turn - s.turn));
        s.turn = turn;
    }
    s.lx = x;
    s.ly = y;
    // v is the actor's own frame (x right, y forward): MobileObject::Move (0x0092f260) turns it by the current heading,
    // as F4 turns root motion by the controller's (UpdateSmallDelta's GetCCRotation). So the track goes in as it is.
    // Until 13 Dec it was turned to world first and then turned again by the engine: dodges and the first carried hits
    // went out at twice the heading (the lab: a stagger forward came out 35-66 deg to the side)
    float z = *(float*)((char*)actor + 0x2C), c = cosf(z), sn = sinf(z);
    if (s.stop > 0.f && dy > 0.f)
    {
        float* q = Pos(actor);
        float ex = s.foe[0] - q[0], ey = s.foe[1] - q[1], side = ex * c - ey * sn - dx, ahead = ex * sn + ey * c;
        if (ahead > 0.f && fabsf(side) < s.stop)
            dy = std::min(dy, std::max(0.f, ahead - sqrtf(s.stop * s.stop - side * side)));
    }
    v[0] += dx;
    v[1] += dy;
    s.ax += dx * c + dy * sn;   // the world step, for the dodgeend row: right (cos z, -sin z), forward (sin z, cos z)
    s.ay += -dx * sn + dy * c;
    if (t >= tr.t[n - 1])
    {
        if (g_probe)
        {
            float* q = Pos(actor);
            fprintf(g_probe, "dodgeend\t%u\t%.1f\t%08X\t%.1f\t%.1f\t%.1f\t%.1f\n", g_frame + 1, NowMs(), FormID(actor),
                    q[0] - s.sx, q[1] - s.sy, s.ax, s.ay);  // moved (x, y) against added (x, y)
        }
        g_slide.erase(it);
    }
}
std::map<void*, double> g_last;

bool Gun(void* a)
{
    void* e = EquippedWeaponEntry(a);
    void* w = e ? *(void**)((char*)e + 8) : nullptr;
    int t = w ? *(UInt8*)((char*)w + 0xF4) : -1;
    return t >= 3 && t <= 9;
}

void OnStart(void* a, void* req)
{
    ++g_starts;
    if (!g_on || !life::g_knvse || !dn::Person(a) || !WeaponDrawnNC(a) || dn::g_down.count(a) || da::IsDying(a))
    {
        ++g_skipped;
        return;
    }
    UInt32 life = hr::LifeState(a);
    double now = NowMs();
    auto l = g_last.find(a);
    if ((life != 0 && life != 5) || (l != g_last.end() && now - l->second < g_cooldown * 1000.0))
    {
        ++g_skipped;
        return;
    }
    g_last[a] = now;
    if (g_last.size() > 64)
        life::EraseIf(g_last, [&](auto& x) { return now - x.second > 60000.0; });
    // PathingRequest: the start's place at +0x10, the goal's at +0x38 (PathingLocation: its table, then the point)
    const float* goal = (const float*)((char*)req + 0x38);
    float dx = goal[0] - Pos(a)[0], dy = goal[1] - Pos(a)[1], z = Rot(a)[2];
    g_pending[a] = {FormID(a), dx * cosf(z) - dy * sinf(z), sqrtf(dx * dx + dy * dy)};
}

template <int K> bool __fastcall StartPathHook(void* actor, void* /*edx*/, void* req)
{
    bool ok = ((bool(__thiscall*)(void*, void*))g_next[K])(actor, req);
    if (ok && actor)
        OnStart(actor, req);
    return ok;
}

void Frame()
{
    double now = NowMs();
    // gone, dead or long over (Actor::Move, which ends a track, no longer comes): not left for the next one at that address
    life::EraseIf(g_slide, [&](auto& x) {
        const UInt32 state = LookupForm(x.second.id) == x.first ? hr::LifeState(x.first) : 2;
        return state == 1 || state == 2 || !hr::Root3D(x.first) || now - x.second.start > x.second.tr->t.back() * 1000.0 + 1000.0;
    });
    for (auto it = g_pending.begin(); it != g_pending.end();)
    {
        void* a = it->first;
        Pending p = it->second;
        it = g_pending.erase(it);
        if (LookupForm(p.id) != a)
            continue;
        // a crippled leg: the idle tree has no dodge then, the path runs without a clip
        if (!(p.dist < 2000.f) || mv::AV(a, 29) <= 0.f || mv::AV(a, 30) <= 0.f)
            continue;
        float z = *(float*)((char*)a + 0x2C);  // TESObjectREFR rotation z (heading; forward = (sin z, cos z))
        bool right = p.side > 0.f;
        char kf[160], line[220];
        snprintf(kf, sizeof kf, "characters\\_male\\nvcombat\\dodge\\%s\\wpndodge%s.kf", stg::Grip(a), right ? "right" : "left");
        if (!g_console || !dn::Have(kf))
            continue;
        snprintf(line, sizeof line, "PlayAnimationPath \"%s\" 0", kf);
        g_console->RunScriptLine2(line, (TESObjectREFR*)a, true);
        ++g_played;
        if (const Track* tr = LoadTrack(kf))
        {
            float* q = Pos(a);
            g_slide[a] = {tr, NowMs(), z, 0.f, 0.f, q[0], q[1], 0.f, 0.f, 0.f, FormID(a)};
            ++g_slides;
        }
        if (g_probe)
            fprintf(g_probe, "dodge\t%u\t%.1f\t%08X\t%.1f\t%.1f\t%s\n", g_frame, now, FormID(a), p.side, p.dist, kf);
    }
}

// F4's own decision (aithreat.h). `fire`: out of a line of fire, F4's "avoid" clips (IDLE RaiderDodgeAvoidRoot 000993EB)
std::string Clip(void* a, const char* side, bool fire)
{
    return std::string("characters\\_male\\nvcombat\\dodge\\") + stg::Grip(a) + "\\wpndodge" + (fire ? "avoid" : "") + side + ".kf";
}
bool Has(void* a, const char* side, bool fire) { return g_console && (Gun(a) || stg::Melee(a)) && dn::Have(Clip(a, side, fire).c_str()); }
bool Ends(void* a, const char* side, bool fire, float& x, float& y, float& secs)  // where it leads (his right, forward) and how long it takes
{
    const Track* tr = Has(a, side, fire) ? LoadTrack(Clip(a, side, fire).c_str()) : nullptr;
    if (!tr)
        return false;
    x = tr->x.back(), y = tr->y.back(), secs = tr->t.back();
    return true;
}
bool Sliding(void* a) { return g_slide.count(a) != 0; }
bool Play(void* a, const char* side, bool fire)
{
    std::string kf = Clip(a, side, fire);
    const Track* tr = LoadTrack(kf.c_str());
    if (!tr)
        return false;
    g_console->RunScriptLine2(("PlayAnimationPath \"" + kf + "\" 0").c_str(), (TESObjectREFR*)a, true);
    float* q = Pos(a);
    g_slide[a] = {tr, NowMs(), Rot(a)[2], 0.f, 0.f, q[0], q[1], 0.f, 0.f, 0.f, FormID(a)};
    ++g_played;
    if (g_probe)
        fprintf(g_probe, "dodge\t%u\t%.1f\t%08X\t%.1f\t%.1f\t%s\n", g_frame, NowMs(), FormID(a), tr->x.back(), tr->y.back(), kf.c_str());
    return true;
}

// hitreact.h: a hit reaction or stagger just played on a: carry the actor along the clip's root motion
void Carry(void* a, const char* kf, float rate, float in)  // its defaults 1 and .25: hitreact.h
{
    if (const Track* tr = LoadTrack(kf))
    {
        float z = *(float*)((char*)a + 0x2C);
        float* q = Pos(a);
        g_slide[a] = {tr, NowMs(), z, 0.f, 0.f, q[0], q[1], 0.f, 0.f, 0.f, FormID(a)};
        g_slide[a].rate = rate, g_slide[a].in = in;
        ++g_carries;
    }
    else
        g_slide.erase(a);  // a clip without root motion (hits from behind): the last carry ends
}

bool Install()
{
    return HookCall(0x009d424b, 0x008b3630, (void*)&StartPathHook<0>, &g_next[0]) &&
           HookCall(0x009d470b, 0x008b3630, (void*)&StartPathHook<1>, &g_next[1]);
}

#ifdef NC_TESTBUS
void Status()
{
    modlab::Out("dodge %s: %u dodge paths, %u played (%u carried along the clip's root motion), %u skipped; hits and "
                "staggers carried %u; the clip owns the move: %s",
                g_on ? "on" : "off", g_starts, g_played, g_slides, g_skipped, g_carries, g_own ? "yes" : "no");
}
#endif
}  // namespace dg

namespace dn
{
void Load()
{
    std::vector<std::string> v;
    dg::Files("characters\\_male\\nvcombat\\down", ".kf", v);
    for (auto& n : v)
        g_have[n] = true;
}
}  // namespace dn
