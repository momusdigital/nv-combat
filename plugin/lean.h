// lean.h: Fallout 4's cover poses on one New Vegas person (25 Dec 2026; v2/design/ENEMY_BEHAVIOUR.md 7.4, plan C1).
//
// The clips are anim/cover_set.py's (from the player's own Fallout 4): per grip and stance a set for "behind" and one for
// "leaned out", and the two moves between them. A person gets a set with kNVSE's SetActorAnimationPath (that reference only, in
// memory only); a move plays as a special idle over everything, and half way through it the set under it changes, so the move
// ends in the pose it leads to. The root never moves (Hold), so the feet stay and the lean is all in the bones; New Vegas starts a round at
// the gun's own fire node, so it leaves from the leaned gun.
//
// Game functions called: Actor::GetAnimData 0x008b70d0, Animation::PlayGroup 0x00494740.
#pragma once

namespace lean
{
struct State
{
    UInt32 id;
    std::string grip, stance;
    bool out;                  // the set on now
    bool blind;                // behind, the gun held out: F4's blind fire
    bool want;                 // the set the move leads to
    double moveAt, moveEnd;    // a move under way (ms), or -1
    float home[3];             // where he stands
    float pace = 160.f;        // how fast he is brought there: 16 units in 0.1 s
    bool held;                 // slide there and stay
};
std::map<void*, State> g_on;
UInt32 g_moves = 0, g_missing = 0;

bool Holds(void* a) { return !g_on.empty() && g_on.count(a); }  // main thread
bool IsOut(void* a)
{
    auto it = g_on.find(a);
    return it != g_on.end() && it->second.out && it->second.moveEnd < 0;
}

// 0 behind the wall, 1 out, 2 blind, 3 on the way
int Phase(void* a)
{
    auto it = g_on.find(a);
    return it == g_on.end() || it->second.moveEnd >= 0 ? 3 : it->second.out ? 1 : it->second.blind ? 2 : 0;
}

std::string Dir(const State& s) { return "characters\\_male\\nvcombat\\cover\\" + s.grip + "\\"; }
void Console(void* a, const std::string& line)
{
    if (g_console)
        g_console->RunScriptLine2(line.c_str(), (TESObjectREFR*)a, true);
}
void Set(void* a, const State& s, bool out, bool enable)
{
    Console(a, std::string("SetActorAnimationPath 0 ") + (enable ? "1" : "0") + " \"" + Dir(s) + s.stance + (out ? "_out\"" : s.blind ? "_blind\"" : "_in\""));
}
// the groups playing now, started again so the new set's clips are picked (attacks, reloads and equips are left to end)
void Replay(void* a)
{
    const UInt32 life = hr::LifeState(a);
    if (life == 1 || life == 2 || da::IsDying(a))
        return;  // a body: a clip on it throws it about (deathanim.h)
    void* ad = ((void*(__thiscall*)(void*))0x008b70d0)(a);
    if (!ad)
        return;
    for (int i : {0, 1, 4})  // the idle, the legs (he may be walking on the spot) and the weapon section
    {
        void* seq = *(void**)((char*)ad + 0xE0 + 4 * i);
        UInt16 g = *(UInt16*)((char*)ad + 0x4C + 2 * i);
        UInt32 low = g & 0xFF;
        bool pose = low <= 0x19;  // idle; walk, run and turn; aim, aimup, aimdown, aimis ... (17-22)
        if (seq && g != 0xFF && pose)
            ((void*(__thiscall*)(void*, UInt16, int, int, int))0x00494740)(ad, g, 1, -1, -1);
    }
}

bool Can(void* a, const char* stance)  // has his gun's grip clips for it
{
    return dn::Have((std::string("characters\\_male\\nvcombat\\cover\\") + stg::Grip(a) + "\\" + stance + "_Peek.kf").c_str());
}
void Enter(void* a, const char* stance, const float* home = nullptr)
{
    State s = {FormID(a), stg::Grip(a), stance, false, false, false, -1, -1, {0, 0, 0}, 160.f, home != nullptr};
    if (home)
        memcpy(s.home, home, 12);
    if (!dn::Have((Dir(s) + stance + "_Peek.kf").c_str()))
    {
        ++g_missing;
        return;
    }
    auto it = g_on.find(a);
    if (it != g_on.end())  // from another stance
    {
        Set(a, it->second, false, false);
        Set(a, it->second, true, false);
    }
    g_on[a] = s;
    Set(a, s, false, true);
    Replay(a);
}
// F4's blind fire has no way out and back of its own: the pose is blended in and out
void Blind(void* a, bool on)
{
    auto it = g_on.find(a);
    if (it == g_on.end() || it->second.out || it->second.want || it->second.moveEnd >= 0 || it->second.blind == on)
        return;
    Set(a, it->second, false, false);
    it->second.blind = on;
    Set(a, it->second, false, true);
    Replay(a);
}
double MoveMs(const State& s, bool out);
// from the place he hides to the one he shoots from, and back. APPROX(cover-step): F4 walks him there (CreatePath in 0x1411C0B20 and
// 0x1411C19A0, 21 units at most) while the clip plays; here he gets there with the clip
void Step(void* a, const float* to, bool out)
{
    auto it = g_on.find(a);
    if (it == g_on.end() || !it->second.held)
        return;
    State& s = it->second;
    float dx = to[0] - s.home[0], dy = to[1] - s.home[1], d = sqrtf(dx * dx + dy * dy);
    if (d < .5f)
        return;
    memcpy(s.home, to, 12);
    s.pace = std::max(20.f, d / (float)(MoveMs(s, out) / 1000.0));
}
void Move(void* a, bool out)
{
    Blind(a, false);
    auto it = g_on.find(a);
    if (it == g_on.end() || it->second.want == out)
        return;
    State& s = it->second;
    Console(a, "PlayAnimationPath \"" + Dir(s) + s.stance + (out ? "_Peek.kf\" 0" : "_Back.kf\" 0"));
    s.want = out;
    double ms = MoveMs(s, out);  // the set changes half way
    s.moveAt = NowMs() + ms / 2;
    s.moveEnd = NowMs() + ms;
    ++g_moves;
}
// the sets off him, nothing played again: a load, a knockout, a death
void Drop(void* a, const State& s)
{
    Set(a, s, false, false);
    Set(a, s, true, false);
}
void Reset()
{
    for (auto& e : g_on)
        if (LookupForm(e.second.id) == e.first)
            Drop(e.first, e.second);
    g_on.clear();
}
void Leave(void* a)
{
    auto it = g_on.find(a);
    if (it == g_on.end())
        return;
    Set(a, it->second, false, false);
    Set(a, it->second, true, false);
    g_on.erase(it);
    Replay(a);
}

// a move takes its clip's own time (F4's: 0.70 to 1.00 s by stance; cover\moves.tsv, written with the clips)
double MoveMs(const State& s, bool out)
{
    static std::map<std::string, double> t;
    static bool read = false;
    if (!read)
    {
        read = true;
        if (FILE* f = fopen("Data\\meshes\\characters\\_male\\nvcombat\\cover\\moves.tsv", "r"))
        {
            char g[64], st[16], m[16];
            float sec;
            while (fscanf(f, "%63s %15s %15s %f", g, st, m, &sec) == 4)
                t[std::string(g) + "/" + st + "/" + m] = sec * 1000.0;
            fclose(f);
        }
    }
    auto it = t.find(s.grip + "/" + s.stance + (out ? "/Peek" : "/Back"));
    return it != t.end() ? it->second : 700.0;
}

// the actor's own step (hitreact.h CharMoveHook): none while in cover, but what brings him to his place (F4 slides him the last bit in
// 0.1 s, fCombatCoverEnterTweenTime, and shuffles 2 to 16 units at a time later). It runs on the AI's threads: only a small table is read
struct Home
{
    void* volatile a;
    float x, y, pace;
    bool go;
};
Home g_home[64];
void Homes()  // each frame, main thread
{
    int n = 0;
    for (auto& p : g_on)
        if (n < 64)
        {
            Home& h = g_home[n++];
            h.x = p.second.home[0], h.y = p.second.home[1], h.pace = p.second.pace, h.go = p.second.held;
            h.a = p.first;
        }
    for (; n < 64; ++n)
        g_home[n].a = nullptr;
}
void Hold(void* a, float dt, float* v)
{
    if (!v)
        return;
    for (const Home& h : g_home)
    {
        if (!h.a)
            return;
        if (h.a != a)
            continue;
        v[0] = v[1] = 0.f;
        if (!h.go || dt <= 0.f)
            return;
        float dx = h.x - Pos(a)[0], dy = h.y - Pos(a)[1], d = sqrtf(dx * dx + dy * dy), z = Rot(a)[2], c = cosf(z), s = sinf(z);
        if (d < .5f)
            return;
        float k = std::min(1.f, h.pace * dt / d);
        v[0] = (dx * c - dy * s) * k, v[1] = (dx * s + dy * c) * k;
        return;
    }
}

// New Vegas stops moving bones on people who are far off or not drawn (HighProcess 0x008E5730: a level from distance and zoom, or -1).
// Measured: from level 5 on the arms stand still, at 6 the spine too, at -1 everything, while the hips still move. One who leans out like
// that fires from where his gun was before it. Fallout 4's rounds leave the leaned gun, near or far, seen or not: in the cover pose he
// gets level 3 at the coarsest. On the AI's threads: the small table again.
UInt32 g_bonesNext = 0x008e5730;
void __fastcall BonesHook(char* proc, void*, void* a)
{
    ((void(__thiscall*)(void*, void*))g_bonesNext)(proc, a);
    int level = *(int*)(proc + 0x2E8);
    if (level >= 0 && level <= 3)
        return;
    for (const Home& h : g_home)
    {
        if (!h.a)
            return;
        if (h.a != a)
            continue;
        void* lod = *(void**)(proc + 0x2E4);
        if (lod && *(UInt32*)((char*)lod + 0x38) > 3)
        {
            ((void(__thiscall*)(void*, int))0x00c52960)(lod, 3);  // no fingers, everything else moves
            *(int*)(proc + 0x2E8) = 3;
        }
        return;
    }
}
void Install()
{
    HookCall(0x008ef21d, 0x008e5730, (void*)&BonesHook, &g_bonesNext);
}

// a bone's place against the actor's own: right, forward, up
void Place(void* a, void* node, float* o)
{
    float* w = (float*)((char*)node + 0x8C), *p = Pos(a);
    float dx = w[0] - p[0], dy = w[1] - p[1], h = Rot(a)[2], s = sinf(h), c = cosf(h);
    o[0] = dx * c - dy * s;
    o[1] = dx * s + dy * c;
    o[2] = w[2] - p[2];
}
void* Muzzle(void* root)
{
    void* w = cam::FindNode(root, "Weapon");
    void* n = w ? cam::FindNode(w, "##ProjectileNode") : nullptr;
    return n ? n : w ? cam::FindNode(w, "ProjectileNode") : nullptr;
}
void Frame()
{
    double now = NowMs();
    Homes();
    for (auto it = g_on.begin(); it != g_on.end();)
    {
        void* a = it->first;
        State& s = it->second;
        const bool same = LookupForm(s.id) == a;
        if (!same || !dn::Standing(a))
        {
            if (same)
                Drop(a, s);
            it = g_on.erase(it);
            continue;
        }
        if (s.moveAt >= 0 && now >= s.moveAt)
        {
            Set(a, s, s.out, false);
            s.out = s.want;
            Set(a, s, s.out, true);
            Replay(a);
            s.moveAt = -1;
        }
        if (s.moveEnd >= 0 && now >= s.moveEnd)
            s.moveEnd = -1;
        void* root = g_probe ? hr::Root3D(a) : nullptr;
        if (root)
        {
            fprintf(g_probe, "lean\t%u\t%.1f\t%08X\t%d\t%d", g_frame, now, s.id, s.blind ? 2 : s.out, s.moveEnd >= 0);
            for (const char* n : {"Bip01 Pelvis", "Bip01 Spine2", "Bip01 Head", "Bip01 R Hand", "Bip01 L Foot", "Bip01 R Foot", ""})
            {
                void* node = *n ? cam::FindNode(root, n) : Muzzle(root);
                float o[3] = {0, 0, 0};
                if (node)
                    Place(a, node, o);
                fprintf(g_probe, "\t%.2f\t%.2f\t%.2f", o[0], o[1], o[2]);
            }
            void* ad = ((void*(__thiscall*)(void*))0x008b70d0)(a);  // and what the weapon section plays: a shot, or the pose
            fprintf(g_probe, "\t%.4f\t%.1f\t%.1f\t%X", Rot(a)[2], Pos(a)[0], Pos(a)[1], ad ? *(UInt16*)((char*)ad + 0x4C + 8) : 0xFFFF);
            for (int i = 0; ad && i < 8; ++i)  // every section: its clip's file, state and weight
                if (char* seq = *(char**)((char*)ad + 0xE0 + 4 * i))
                    fprintf(g_probe, "\t%d:%s:%d:%.2f", i, *(char**)(seq + 8) ? *(char**)(seq + 8) : "?", *(int*)(seq + 0x44), *(float*)(seq + 0x1C));
            fprintf(g_probe, "\n");
            // the game's own bone level for him (0x008E5730: -1, no limb moves: out of view or far) and which bones it lets move
            char* proc = *(char**)((char*)a + 0x68);
            char* lod = proc ? *(char**)(proc + 0x2E4) : nullptr;
            fprintf(g_probe, "bones\t%u\t%.1f\t%08X\t%d\t%d\t%d", g_frame, now, s.id, proc ? *(int*)(proc + 0x2E8) : -9, lod ? *(int*)(lod + 0x34) : -9, lod ? *(int*)(lod + 0x38) : -9);
            for (const char* n : {"Bip01", "Bip01 Pelvis", "Bip01 Spine2", "Bip01 Head", "Bip01 L Thigh", "Bip01 L Foot", "Bip01 R Foot", "Bip01 R Hand"})
            {
                char* node = (char*)cam::FindNode(root, n);
                float* q = node ? (float*)(node + 0x34) : nullptr;
                fprintf(g_probe, "\t%X:%.3f", node ? *(UInt32*)(node + 0x30) & 0xFFFF : 0, q ? q[0] + q[4] * 3.f + q[8] * 7.f : 0.f);
            }
            fprintf(g_probe, "\n");
        }
        ++it;
    }
}
// a round just made by a leaned person (LaunchHook, any thread): where it starts against the actor
void OnLaunch(void* shooter, void* proj)
{
    if (!g_probe || !Holds(shooter))
        return;
    float* w = Pos(proj), *p = Pos(shooter), h = Rot(shooter)[2], s = sinf(h), c = cosf(h);
    float dx = w[0] - p[0], dy = w[1] - p[1];
    void* root = hr::Root3D(shooter);
    void* m = root ? Muzzle(root) : nullptr;
    float o[3] = {0, 0, 0};
    if (m)
        Place(shooter, m, o);
    fprintf(g_probe, "leanshot\t%u\t%.1f\t%08X\t%d\t%.2f\t%.2f\t%.2f\t%.2f\t%.2f\t%.2f\n", g_frame, NowMs(), FormID(shooter), Phase(shooter),
            dx * c - dy * s, dx * s + dy * c, w[2] - p[2], o[0], o[1], o[2]);
}

#ifdef NC_TESTBUS
// nc lean SEL in [rk|rs|ok] | peek | back | blind [0] | off      nc lean SEL look R F U: turn the player's view to that place in SEL's frame
int Verb(const std::vector<std::string>& t)
{
    if (t[1] != "lean")
        return 0;
    void* a = t.size() >= 4 ? modlab::Target(t[2]) : nullptr;
    if (a && t[3] == "in")
        Enter(a, t.size() >= 5 ? t[4].c_str() : "rk");
    else if (a && (t[3] == "peek" || t[3] == "back"))
        Move(a, t[3] == "peek");
    else if (a && t[3] == "blind")
        Blind(a, t.size() < 5 || t[4] != "0");
    else if (a && t[3] == "off")
        Leave(a);
    else if (a && t[3] == "look" && t.size() >= 7 && Player())
    {
        float r = (float)atof(t[4].c_str()), f = (float)atof(t[5].c_str()), u = (float)atof(t[6].c_str());
        float h = Rot(a)[2], s = sinf(h), c = cosf(h), *p = Pos(a), *e = (float*)((char*)SceneCamera() + 0x8C);
        float dx = p[0] + r * c + f * s - e[0], dy = p[1] - r * s + f * c - e[1], dz = p[2] + u - e[2];
        Rot(Player())[2] = atan2f(dx, dy);
        Rot(Player())[0] = -atan2f(dz, sqrtf(dx * dx + dy * dy));
    }
    modlab::Out("lean: %u in cover, %u moves, %u without clips", (unsigned)g_on.size(), g_moves, g_missing);
    for (auto& p : g_on)
        modlab::Out("  %08X %s %s %s", p.second.id, p.second.grip.c_str(), p.second.stance.c_str(), p.second.out ? "out" : p.second.blind ? "blind" : "behind");
    return 1;
}
#endif
}  // namespace lean
