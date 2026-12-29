// useitem.h: Fallout 4's stimpak and Stealth Boy, used by hand (26 Dec 2026). [UseItem] bEnabled. Included after melee.h.
//
// Fallout 4 (1.10.163): ActorEquipManager::EquipObject 0x140e1bcd0 -> UseObject 0x140e1d100. An item with the keyword PlayAnimOnItemUse
// plays its idle, and its effect comes at the clip's own event (UseStimpak 0.733 s, UseStealthBoy 1.267 s); if the idle can't play, at
// once. The gun is gone from the first frame and comes back with the weapon's WPNEquipFast. With the Pip-Boy open a stimpak heals at once
// and the clip plays once as it closes. Only these two have clips: food, Med-X, Jet and the rest have none in Fallout 4 either.
//
// Here: the gun, the view and the draw play through the pose layer (fppose.h; the clips are in NVCombatFPPose.tsv), the arms, the fingers
// and the thing in the hand from NVCombatFPUse.tsv (anim/use_build.py; both made on the player's machine from their own Fallout 4). The
// thing is the item's own New Vegas model. camera.h's BodyBehind places the arms, against Camera1st.
// From outside the body plays Fallout 4's own third-person clips (nvcombat\use, the arms, chest and head only; kNVSE), the same thing in its
// left hand; a change of view during a clip gives the effect at once and ends it.
// Hook sites taken (HookCall, all to Actor's EquipItem 0x0088c650): 0x0070207f a hotkey, 0x00780f2c the Pip-Boy's items, 0x007db513 the
// Pip-Boy's stimpak button.
// APPROX(use-stealthboy-menu): Fallout 4 closes the Pip-Boy for a Stealth Boy and starts it at the clip's event; here it starts at once.
// APPROX(use-no-gun): with a blade, fists or nothing in hand the right arm goes under the view for the clip, as Fallout 4's own pose for
// the stimpak has it.
#pragma once

namespace useit
{
struct Clip
{
    std::string name;
    float dur = 0, use = 0;
    int arms = 1, n = 0;            // 1 left, 2 both; floats a row
    std::string kf;                 // the body's clip, seen from outside; "" not installed
    std::vector<float> f;           // rows of t, the arms, the thing (use_build.py)
};
std::vector<Clip> g_clips;
float g_grip[15][4];                // a launcher's right hand (use_build.py, "grip"): New Vegas's own fist from its shot
bool g_haveGrip = false;
bool g_on = true, g_loaded = false;
const int kArm = 78;                // hand 3 + 4, elbow 3, forearm 4, upper arm 4, 15 joints x 4

struct State
{
    const Clip* clip = nullptr;     // under way: the clip, then the gun's draw
    double t0 = 0;
    void* form = nullptr;
    void* xl = nullptr;
    bool due = false;               // its effect still to come
    float draw = 0;                 // the draw's length, seconds
    bool third = false;             // seen from outside: the body plays the clip (nvcombat\\use, kNVSE), the gun stays as it is
} g_st;
void* g_after = nullptr;            // used in the Pip-Boy: its clip when that closes
double g_afterMs = 0;
UInt32 g_plays = 0, g_uses = 0, g_atOnce = 0;
double g_usedAt = -1;               // seconds into the clip (the test bus)
UInt32 g_next[3] = {0x0088c650, 0x0088c650, 0x0088c650};

void Load()
{
    if (g_loaded)
        return;
    g_loaded = true;
    g_on = IniBool("UseItem", "bEnabled", true);
    FILE* f = fopen((g_dir + "Data\\NVSE\\Plugins\\NVCombatFPUse.tsv").c_str(), "r");
    static char line[8192];
    while (f && fgets(line, sizeof line, f))
    {
        char nm[64], arms[8];
        Clip c;
        if (sscanf(line, "clip\t%63s\t%f\t%*d\t%f\t%7s", nm, &c.dur, &c.use, arms) == 4)
        {
            c.name = nm, c.arms = arms[1] == 'R' ? 2 : 1, c.n = 1 + kArm * c.arms + 7;
            g_clips.push_back(c);
        }
        else if (!strncmp(line, "grip\t9\t", 7))
        {
            int got = 0;
            for (char *s = line + 7, *e; got < 60; s = e, ++got)
                if (g_grip[got / 4][got % 4] = strtof(s, &e), e == s)
                    break;
            g_haveGrip = got == 60;
        }
        else if (line[0] == 'f' && !g_clips.empty())
        {
            Clip& k = g_clips.back();
            size_t had = k.f.size();
            for (char *s = line + 2, *e;; s = e)
            {
                float v = strtof(s, &e);
                if (e == s)
                    break;
                k.f.push_back(v);
            }
            if (k.f.size() - had != (size_t)k.n)
                k.f.resize(had);
        }
    }
    if (f)
        fclose(f);
    for (size_t i = g_clips.size(); i-- > 0;)
        if (g_clips[i].f.size() < 2 * (size_t)g_clips[i].n)
            g_clips.erase(g_clips.begin() + i);
    UInt32 body = 0;
    for (Clip& c : g_clips)
    {
        std::string kf = "characters\\_male\\nvcombat\\use\\" + c.name + ".kf";
        if (GetFileAttributesA((g_dir + "Data\\meshes\\" + kf).c_str()) != INVALID_FILE_ATTRIBUTES)
            c.kf = kf, ++body;
    }
    Log("useitem: %u clips, %u for the body%s", (unsigned)g_clips.size(), body, g_clips.empty() ? " (the converter's table is missing: items work as New Vegas's)" : "");
}

// the clip for an item: by its model, so a mod's stimpak that uses the game's has it too
const char* ModelPath(void* form)
{
    if (!form || FormType(form) != 0x2F)  // AlchemyItem; its TESModel +0x4C
        return nullptr;
    void* m = (char*)form + 0x4C;
    return ((const char*(__thiscall*)(void*))(*(void***)m)[5])(m);
}
const Clip* ClipOf(void* form)
{
    const char* path = ModelPath(form);
    if (!path)
        return nullptr;
    std::string s = path;
    for (char& c : s)
        c = (char)tolower(c);
    const char* want = s.find("stimpak") != std::string::npos ? "UseStimpakOnSelf" : s.find("stealthboy") != std::string::npos ? "UseStealthBoy" : "";
    for (const Clip& c : g_clips)
        if (c.name == want)
            return &c;
    return nullptr;
}

// ---- the thing in the hand: the item's own model, loaded ahead (Frame), one clone each, on the left hand while its clip plays
std::map<void*, void*> g_models;
void *g_held = nullptr, *g_heldOn = nullptr;
void StripCollision(void* o, int depth = 0)  // it is a picture here: no body for the world to push
{
    if (!o || depth > 12)
        return;
    void** co = (void**)((char*)o + 0x1C);
    if (void* c = *co)
    {
        *co = nullptr;
        *(void**)((char*)c + 0x08) = nullptr;
        if (InterlockedDecrement((volatile LONG*)((char*)c + 4)) == 0)
            ((void(__thiscall*)(void*, int))(*(void***)c)[0])(c, 1);
    }
    if (void* n = cam::AsNode(o))
        for (UInt16 i = 0; i < *(UInt16*)((char*)n + 0xA6); ++i)
            StripCollision((*(void***)((char*)n + 0xA0))[i], depth + 1);
}
void* Model(void* form)
{
    auto it = g_models.find(form);
    if (it != g_models.end())
        return it->second;
    const char* path = ModelPath(form);
    void* o = path && *path ? ((void*(__cdecl*)(const char*))0x0081e460)(path) : nullptr;
    if (o)
    {
        InterlockedIncrement((volatile LONG*)((char*)o + 4));
        StripCollision(o);
    }
    Log("useitem: model %s (%s)", path ? path : "-", o ? "ok" : "not found");
    return g_models[form] = o;
}
void Drop()
{
    if (g_held && g_heldOn && *(void**)((char*)g_held + 0x18) == g_heldOn)
    {
        void* out = nullptr;  // NiNode::DetachChild (+0xE4) hands the child back in a smart pointer
        ((void(__thiscall*)(void*, void*, void**))(*(void***)g_heldOn)[0xE4 / 4])(g_heldOn, g_held, &out);
        if (out)
            InterlockedDecrement((volatile LONG*)((char*)out + 4));  // (ours is still on it)
    }
    if (g_heldOn && InterlockedDecrement((volatile LONG*)((char*)g_heldOn + 4)) == 0)
        ((void(__thiscall*)(void*, int))(*(void***)g_heldOn)[0])(g_heldOn, 1);
    g_held = g_heldOn = nullptr;
}
void Hold(void* form, void* hand)
{
    void* m = hand ? Model(form) : nullptr;
    if (m == g_held && hand == g_heldOn)
        return;
    Drop();
    if (!m)
        return;
    ((void(__thiscall*)(void*, void*, int))(*(void***)hand)[0xDC / 4])(hand, m, 1);  // NiNode::AttachChild
    InterlockedIncrement((volatile LONG*)((char*)hand + 4));
    g_held = m, g_heldOn = hand;
}

// ---- the clip
float T() { return (float)((NowMs() - g_st.t0) / 1000.0); }
bool Playing() { return g_st.clip && T() < g_st.clip->dur; }
bool Busy() { return g_st.clip != nullptr; }
// fppose.h: the clip the gun and the view play now, and how far in it is (past its end: the draw)
const char* PoseClip(float& t)
{
    const bool on = g_st.clip && !g_st.third;
    t = on ? T() : 0.f;
    return on ? g_st.clip->name.c_str() : nullptr;
}
bool HideGun() { return Playing() && !g_st.third && (g_st.clip->arms == 2 ? T() < 1.867f : !fpp::Poses()); }  // Fallout 4's CullWeapons .. UncullWeapons
bool DropRight() { return Playing() && !g_st.third && g_st.clip->arms == 1 && !fpp::Poses(); }

bool Third(void* p) { return *(UInt8*)((char*)p + 0x64C) != 0; }
bool HandsFree(void* p)
{
    int act = ((int(__thiscall*)(void*))0x008a7570)(p);
    return life::CanAct(life::kMove | life::kFight) && !melee::Busy() && !g_st.clip && (act == -1 || act == 12) &&
           !((bool(__thiscall*)(void*))0x00933840)(p);
}
bool Start(void* p, void* form, void* xl, bool due)
{
    Load();
    const Clip* c = g_on && form ? ClipOf(form) : nullptr;
    if (!c || !HandsFree(p))
        return false;
    const bool third = Third(p);
    if (third)
    {
        if (!life::g_knvse || c->kf.empty())
            return false;
        g_console->RunScriptLine2(("PlayAnimationPath \"" + c->kf + "\" 0").c_str(), (TESObjectREFR*)p, true);
    }
    else if (!cam::CS.enabled)
        return false;
    g_st.clip = c, g_st.t0 = NowMs(), g_st.form = form, g_st.xl = xl, g_st.due = due;
    g_st.third = third;
    g_st.draw = third ? 0.f : fpp::DrawTime();
    g_usedAt = -1;
    ++g_plays;
    return true;
}
void Effect(void* p)
{
    if (!g_st.due)
        return;
    g_st.due = false;
    void* e = melee::FindEntry(p, g_st.form);
    if (!e || melee::EntryCount(e) < 1)
        return;
    void* xl = nullptr;
    for (melee::ListNode* n = *(melee::ListNode**)e; n; n = n->next)
        if (n->item == g_st.xl)
            xl = g_st.xl;
    ((void(__thiscall*)(void*, void*, int, void*, int, int, int))g_next[0])(p, g_st.form, 1, xl, 0, 0, 1);
    g_usedAt = T();
    ++g_uses;
}
void* g_gun3 = nullptr;             // the gun on the body, hidden for the Stealth Boy
void Gun3(void* gun)
{
    if (gun == g_gun3)
        return;
    if (g_gun3)
        *(UInt32*)((char*)g_gun3 + 0x30) &= ~1u;
    if ((g_gun3 = gun))
        *(UInt32*)((char*)gun + 0x30) |= 1;
}
void Put(void* hand);
void Stop()
{
    Gun3(nullptr);
    g_st = State();
    Drop();
}
void Reset()  // a load, the main menu: the item is still carried
{
    Stop();
    g_after = nullptr;
}
// every frame, in the world or not
void Frame(void* p)
{
    Load();
    if (!p || g_clips.empty())
        return;
    static double scan = 0;
    if (g_on && WallMs() > scan && life::CanAct())
    {
        scan = WallMs() + 2000;
        for (melee::ListNode* n = melee::InventoryEntries(p); n; n = n->next)
            if (n->item && melee::EntryCount(n->item) > 0 && ClipOf(melee::EntryForm(n->item)))
                Model(melee::EntryForm(n->item));
    }
    if (g_after && !life::Menu())
    {
        if (NowMs() - g_afterMs > 1500.0 || Start(p, g_after, nullptr, false))
            g_after = nullptr;
    }
    else if (g_after)
        g_afterMs = NowMs();
    if (!g_st.clip || life::Menu())
        return;
    if (*(UInt32*)((char*)p + 0x108) != 0)  // dead
        return Stop();
    float t = T();
    if (t >= g_st.clip->use)
        Effect(p);
    if (g_st.third)  // the body's own hand and gun
    {
        void* root = hr::Root3D(p);
        Put(root ? cam::FindNode(root, "Bip01 L Hand") : nullptr);
        Gun3(root && Playing() && g_st.clip->arms == 2 && t < 1.867f ? cam::FindNode(root, "Weapon") : nullptr);
    }
    if (!life::CanAct() || melee::Busy() || g_st.third != Third(p))  // VATS, knocked down, sat down, the view changed: what was asked for still happens
    {
        Effect(p);
        return Stop();
    }
    if (t >= g_st.clip->dur)
        Drop();
    if (t >= g_st.clip->dur + g_st.draw)
        Stop();
}
void OnPoll(void* input)
{
    melee::g_itemBusy = Busy();
    if (input && Busy())  // no shot and no sights until the gun is back
        MouseButtons(input)[0] = MouseButtons(input)[1] = 0;
}

template <int K> void __fastcall EquipHook(void* self, void*, void* form, int count, void* xl, int a, int b, int c)
{
    if (K == 0 && self == Player() && Start(self, form, xl, true))
        return;
    ((void(__thiscall*)(void*, void*, int, void*, int, int, int))g_next[K])(self, form, count, xl, a, b, c);
    if (self != Player() || !g_on || !form || !ClipOf(form))
        return;
    ++g_atOnce;
    if (K)
        g_after = form, g_afterMs = NowMs();
}
bool Install()
{
    bool a = HookCall(0x0070207f, 0x0088c650, (void*)&EquipHook<0>, &g_next[0]);
    bool b = HookCall(0x00780f2c, 0x0088c650, (void*)&EquipHook<1>, &g_next[1]);
    bool c = HookCall(0x007db513, 0x0088c650, (void*)&EquipHook<2>, &g_next[2]);
    return a && b && c;
}

// ---- the arms (camera.h, BodyBehind)
void Rot3(const float* q, float* m)
{
    float x = q[0], y = q[1], z = q[2], w = q[3];
    float r[9] = {1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), 2 * (x * y + z * w), 1 - 2 * (x * x + z * z),
                  2 * (y * z - x * w), 2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)};
    memcpy(m, r, sizeof r);
}
void Q(const float* a, const float* b, float u, float* o)
{
    float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3], n = 0;
    for (int i = 0; i < 4; ++i)
        o[i] = a[i] * (1 - u) + (d < 0 ? -b[i] : b[i]) * u, n += o[i] * o[i];
    n = 1 / sqrtf(n);
    for (int i = 0; i < 4; ++i)
        o[i] *= n;
}
bool Row(int at, const float** a, const float** b, float& u)
{
    if (!Playing())
        return false;
    const Clip& c = *g_st.clip;
    int rows = (int)(c.f.size() / c.n);
    float x = std::max(0.f, T()) * 30.f;
    int k = std::min((int)x, rows - 2);
    u = std::min(1.f, x - k);
    *a = &c.f[k * c.n + at], *b = *a + c.n;
    return true;
}
bool Arm(int k) { return Playing() && !g_st.third && k < g_st.clip->arms; }
// the arm's hand, elbow and upper arm in the world: rotate 9, translate 3 each. C, E: the view's axes (columns right, ahead, up) and eye
bool ArmPose(int k, const float* C, const float* E, float* U, float* F, float* H)
{
    const float *a, *b;
    float u, q[4], m[9];
    if (!Arm(k) || !Row(1 + kArm * k, &a, &b, u))
        return false;
    auto place = [&](int i, float* o) {
        for (int j = 0; j < 3; ++j)
        {
            o[j] = E[j];
            for (int l = 0; l < 3; ++l)
                o[j] += C[j * 3 + l] * (a[i + l] + (b[i + l] - a[i + l]) * u);
        }
    };
    auto turn = [&](int i, float* o) { Q(a + i, b + i, u, q), Rot3(q, m), fpa::Mul3(C, m, o); };
    place(0, H + 9), turn(3, H), place(7, F + 9), turn(10, F), turn(14, U);
    return true;
}
bool Finger(int k, int j, float* m)
{
    const float *a, *b;
    float u, q[4];
    if (!Arm(k) || !Row(1 + kArm * k + 18 + 4 * j, &a, &b, u))
        return false;
    Q(a, b, u, q), Rot3(q, m);
    return true;
}
// a launcher in hand and no clip of New Vegas's own that moves the fingers (they all have the fist but the aim): 2hlaim leaves them flat
bool Grip(void* p)
{
    if (!g_haveGrip || !p || Arm(1))
        return false;
    void* w = melee::WeaponFormInHand(p);
    int act = ((int(__thiscall*)(void*))0x008a7570)(p);
    return w && *(UInt8*)((char*)w + 0xF4) == 9 && act == -1;
}
void GripFinger(int j, float* m) { Rot3(g_grip[j], m); }
// the thing on the left hand (its node), as Fallout 4's AnimObjectL1 lies in it. New Vegas's models lie otherwise than Fallout 4's (measured
// on both meshes): the stimpak's needle is along -z there, -y here; the Stealth Boy, a
// disc 10 across to the box's 12.5 by 11, has its top at the box's panel and its rim at the fingers and the thumb
void Put(void* hand)
{
    const float *a, *b;
    float u, q[4], m[9];
    if (!Playing() || (g_st.clip->arms == 2 && T() > 2.1f) || !Row(1 + kArm * g_st.clip->arms, &a, &b, u))
        return Drop();
    Hold(g_st.form, hand);
    if (!g_held)
        return;
    Q(a + 3, b + 3, u, q), Rot3(q, m);
    static const float kStim[12] = {1, 0, 0, 0, 0, 1, 0, -1, 0, 0, 0, 0}, kBoy[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 1.2f, -1.8f, 11.6f};
    const float* M = g_st.clip->arms == 2 ? kBoy : kStim;
    float* L = (float*)((char*)g_held + 0x34);
    fpa::Mul3(m, M, L);
    for (int i = 0; i < 3; ++i)
        L[9 + i] = a[i] + (b[i] - a[i]) * u + m[i * 3] * M[9] + m[i * 3 + 1] * M[10] + m[i * 3 + 2] * M[11];
}

void Thing(void* hand)  // camera.h: the first-person arms' hand
{
    if (!g_st.third)
        Put(hand);
}

#ifdef NC_TESTBUS
// nc use            the state
// nc use ahead N    how far ahead launchers are held in a bash and a sprint (fppose.h)
// nc use FORM       as the hotkey does (0x0070207f's call)
int Verb(const std::vector<std::string>& t)
{
    if (t.size() < 2 || t[1] != "use")
        return 0;
    void* p = Player();
    if (t.size() == 3 && p)
        if (void* f = LookupForm(strtoul(t[2].c_str(), nullptr, 16)))
            EquipHook<0>(p, nullptr, f, 1, nullptr, 0, 0, 1);
    if (t.size() == 4 && t[2] == "ahead")
        fpp::SetAhead((float)atof(t[3].c_str()));
    float s = g_st.clip ? T() : -1.f;
    modlab::Out("use %s: %u clips, playing %s at %.3f, due %d, used at %.3f, plays %u uses %u at once %u, draw %.2f, held %p on %p", g_on ? "on" : "off",
                (unsigned)g_clips.size(), g_st.clip ? g_st.clip->name.c_str() : "-", s, g_st.due, g_usedAt, g_plays, g_uses, g_atOnce, g_st.draw,
                g_held, g_heldOn);
    return 1;
}
#endif
}  // namespace useit
