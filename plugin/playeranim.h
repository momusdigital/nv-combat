// playeranim.h: the player's own body and blows with Fallout 4's clips (26 Dec 2026).
//
// First person: melee weapons and fists swing with Fallout 4's first-person clips, view included (anim/fp_melee.py; the folders under
// characters\_1stperson\nvcombat\melee). From outside: the stance, aim, shots, walks, runs, sneaking, limps, sprint and the same swings
// (anim/player_set.py; characters\_male\nvcombat\player). kNVSE's SetActorAnimationPath gives the player the folders that fit the moment;
// the last one given is looked at first. New Vegas's own stay: reloads, drawing, holstering and switching (the creator's word), its special
// moves and directional power attacks, blocking, and weapons that run in a loop (chainsaw, ripper).
//
// Fallout 4 swings slower than New Vegas: the next blow comes at the clip's attackWinStart. Each blow is worth as much more as it takes
// longer (g_ratio, from the two games' marks in NVCombatMelee.tsv), so a second of swinging does the damage it did: ScaleHook, in New
// Vegas's own InitHitData before armor. Not in VATS (action points count the blows there), not for New Vegas's own moves.
//
// The gun is lowered (relaxed) when it has been ready or held in for fGunPlayerRelaxedWaitTime, 6 s, in a fight or not
// (AIProcess::UpdateGunState 0x140e49790: everyone else 2.5 s and only out of a fight; ChangeGunState(1)), if the player isn't sneaking
// and no limb of GunRelaxedRoot's (IDLE 0003B249) is crippled. What starts the wait again: APPROX(player-relaxed-timer).
//
// Staggers: the same hits as with a gun (camera.h PlayerStagger). First person, a melee weapon or fists out: Fallout 4's whole-body clip for
// the grip (it has no additive one for them); nothing drawn: the guns' additive one, which turns the view. From outside: the
// enemies' clips. A hard landing from outside: JumpLandRoot (IDLE 00017C6C), JumpLandImpact below -750 units/s, its ToRun above 150 along
// the ground. In first person Fallout 4 has one only in power armor.
//
// Outside, the legs go as fast as the player does (LegsHook). New Vegas plays a walk at its own idea of the speed over the forward
// clip's (PickActor 0x00895110: GetWalkSpeed or GetRunSpeed / 0x00494300 -> AnimData +0x10C), and the player moves at Fallout 4's
// (movement.h): in the play of 26 Dec a limp went 83 units a second on legs going 238, a sprint 413 on 277, a walk in sights 157 on 70.
// The rate is ours only while the body outside is moved on (AnimData::Update 0x00491180, at 0x00491b4b). The game also asks for the
// player's own movement by how far that clip went (PlayerMover::Update, MovementAnimation::GetMovement 0x00494390), and movement.h tells a
// walk from a run by what it asks: AskHook gives it New Vegas's own.
//
// Hook sites: 0x009b5575 (InitHitData's TESObjectREFR::GetScale: the attacker's size, times his damage); 0x0095098d (the player's
// update: the third-person AnimData's; the first-person one's is the next call, 0x009509bc, and is left alone), 0x009e9f16 and
// 0x009e9f2f (PlayerMover::Update's GetMovement).
#pragma once

#include "footik.h"

namespace pa
{
bool g_melee = true;    // [Player] bMelee: the swings, in both views, and their damage
bool g_body = true;     // [Player] bBody: from outside
bool g_stagger = true;  // [Player] bStaggers: melee, fists, nothing drawn, and from outside
bool g_land = true;     // [Player] bHardLanding
bool g_damage = true;   // [Player] bMeleeDamage
bool g_stride = true;   // [Player] bStride: the legs at the player's own speed, from outside
const char* kFirst = "characters\\_1stperson\\nvcombat\\";
const char* kThird = "characters\\_male\\nvcombat\\player\\";

struct Row { float hit, next, nvHit, nvNext; int n; };
std::map<std::string, Row> g_rows;     // "1hm attackright" (its variants averaged)
std::map<UInt32, std::string> g_kind;  // weapon form -> short, fist, claw (NVCombatStagger.tsv's Fallout 4 weapon)
bool g_loaded = false;
UInt32 g_gives = 0, g_staggers = 0, g_landings = 0, g_scaled = 0;
float g_lastRatio = 1.f;

bool HaveDir(const std::string& d)
{
    static std::map<std::string, bool> known;
    auto it = known.find(d);
    if (it != known.end())
        return it->second;
    DWORD a = GetFileAttributesA((g_dir + "Data\\meshes\\" + d).c_str());
    return known[d] = a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

void Load()
{
    if (g_loaded)
        return;
    g_loaded = true;
    g_melee = IniBool("Player", "bMelee", true), g_body = IniBool("Player", "bBody", true);
    g_stagger = IniBool("Player", "bStaggers", true), g_land = IniBool("Player", "bHardLanding", true);
    g_damage = IniBool("Player", "bMeleeDamage", true), g_stride = IniBool("Player", "bStride", true), fi::g_on = IniBool("Shot", "bFloorFeet", true);
    char line[512], k[32], g[64];
    if (FILE* f = fopen((g_dir + "Data\\NVSE\\Plugins\\NVCombatMelee.tsv").c_str(), "r"))
    {
        Row r;
        while (fgets(line, sizeof line, f))
            if (line[0] != '#' && sscanf(line, "%31s %63s %f %f %f %f", k, g, &r.hit, &r.next, &r.nvHit, &r.nvNext) == 6)
            {
                std::string name = g;
                if (name.size() > 2 && name[name.size() - 2] == '_')
                    name.resize(name.size() - 2);
                Row& t = g_rows[std::string(k) + " " + name];
                t.n = t.n ? t.n : 0;
                t = {r.hit, r.next, r.nvHit, (t.nvNext * t.n + r.nvNext) / (t.n + 1), t.n + 1};
            }
        fclose(f);
    }
    if (FILE* f = fopen((g_dir + "Data\\NVSE\\Plugins\\NVCombatStagger.tsv").c_str(), "r"))
    {
        while (fgets(line, sizeof line, f))
        {
            const char* kind = strstr(line, "\tKnife\t") ? "short" : strstr(line, "\tpowerfist\t") ? "fist" : strstr(line, "\tDeathclawGauntlet\t") ? "claw" : nullptr;
            char* t = strchr(line, '\t');
            if (UInt32 id = kind && t ? ResolveTableKey(std::string(line, t)) : 0)
                g_kind[id] = kind;
        }
        fclose(f);
    }
    Log("player: %u blows, %u weapons with a hold of their own; first-person clips %s, body clips %s", (unsigned)g_rows.size(),
        (unsigned)g_kind.size(), HaveDir(std::string(kFirst) + "melee") ? "in" : "missing", HaveDir(std::string(kThird) + "body") ? "in" : "missing");
}

void* Held(void* p)
{
    void* e = p ? EquippedWeaponEntry(p) : nullptr;
    void* w = e ? *(void**)((char*)e + 8) : nullptr;
    return w && FormType(w) == kFormType_Weapon ? w : nullptr;
}

// how the player swings what is in hand: a folder of anim/fp_melee.py, or null (a gun, a thrown weapon, one that runs in a loop)
const char* Kind(void* w)
{
    if (!w)
        return "h2h";
    int t = *((UInt8*)w + 0xF4);
    if (t > 2 || shot::AutomaticWeapon(Player()))
        return nullptr;
    auto it = g_kind.find(*(UInt32*)((char*)w + 0x0C));
    if (it != g_kind.end() && (t == 1) == (it->second == "short") && t < 2)
        return it->second.c_str();
    return t == 0 ? "h2h" : t == 1 ? "1hm" : stg::g_bats.count(*(UInt32*)((char*)w + 0x0C)) ? "bat" : "2hm";
}

// ---- the folders: [1] first person, [0] outside
std::vector<std::string> g_given[2];
void Path(int view, const std::string& dir, bool on)
{
    g_console->RunScriptLine2(("SetActorAnimationPath " + std::string(view ? "1 " : "0 ") + (on ? "1 \"" : "0 \"") + dir + "\"").c_str(),
                              (TESObjectREFR*)Player(), true);
    ++g_gives;
}
bool Give(int view, const std::vector<std::string>& want)
{
    auto& have = g_given[view];
    if (have == want)
        return false;
    size_t same = 0;
    while (same < have.size() && same < want.size() && have[same] == want[same])
        ++same;
    for (size_t i = have.size(); i-- > same;)
        Path(view, have[i], false);
    for (size_t i = same; i < want.size(); ++i)
        Path(view, want[i], true);
    have = want;
#ifdef NC_TESTBUS
    if (g_probe)
    {
        fprintf(g_probe, "pafolders\t%u\t%.1f\t%d", g_frame, NowMs(), view);
        for (auto& d : want)
            fprintf(g_probe, "\t%s", d.c_str());
        fputc('\n', g_probe);
    }
#endif
    return true;
}
// what plays now, started again from the new folders (a blow, a shot, a reload and a switch are left to end)
void Replay(void* ad)
{
    if (!ad)
        return;
    for (int i : {0, 1, 4})
    {
        void* seq = *(void**)((char*)ad + 0xE0 + 4 * i);
        UInt16 g = *(UInt16*)((char*)ad + 0x4C + 2 * i);
        if (seq && g != 0xFF && (g & 0xFF) <= 0x16)
            ((void*(__thiscall*)(void*, UInt16, int, int, int))0x00494740)(ad, g, 1, -1, -1);
    }
}

bool Third(void* p) { return *(UInt8*)((char*)p + 0x64C) != 0; }
int Action(void* p) { return ((int(__thiscall*)(void*))0x008a7570)(p); }

double g_readySince = 0, g_sprintAt = -1e9;
bool g_relaxed = false;
int g_forceRelaxed = -1;

bool Whole(void* p)  // GunRelaxedRoot's conditions
{
    for (int av : {27, 28, 29, 30})  // the arms and the legs
        if (mv::AV(p, av) <= 0.f)
            return false;
    return !Sneaking(p);
}

void Folders(void* p)
{
    std::vector<std::string> first, third;
    void* w = Held(p);
    const char* kind = Kind(w);
    const std::string k = kind ? kind : "";
    const int type = w ? *((UInt8*)w + 0xF4) : 0;
    const bool drawn = WeaponDrawnNC(p), gun = type >= 3 && type <= 9, bat = k == "bat";
    const double now = NowMs();
    if (mv::g_sprinting)
        g_sprintAt = now;
    const bool sprint = now - g_sprintAt < 300.0;  // the press that swings ends the sprint
    const bool busy = Action(p) != -1 || IronSights(p) || !drawn || melee::Busy() || useit::g_st.clip;
    if (busy || now < g_readySince)
        g_readySince = now;
    g_relaxed = g_forceRelaxed >= 0 ? g_forceRelaxed != 0 : gun && now - g_readySince > 6000.0 && Whole(p);
    if (g_melee && kind && HaveDir(std::string(kFirst) + "melee\\" + k))
    {
        first.push_back(std::string(kFirst) + "melee\\" + k);
        if (sprint)
            first.push_back(std::string(kFirst) + "melee\\" + k + "_sprint");
    }
    if (g_body && (gun || type <= 2) && HaveDir(std::string(kThird) + "body"))
    {
        const std::string t = kThird, own = bat ? "bat_" : "";
        third.push_back(t + "body");
        if (bat)
            third.push_back(t + "bat");
        if (drawn && mv::AV(p, 72) == 0.f)
        {
            const bool l = mv::AV(p, 29) <= 0.f, r = mv::AV(p, 30) <= 0.f;
            if (l || r)
                third.push_back(t + own + (l ? "limp_left" : "limp_right"));
        }
        if (g_relaxed)
            third.push_back(t + "relaxed");
        if (gun && drawn && IronSights(p) && !Sneaking(p))
            third.push_back(t + "sights");
        if (sprint)
            third.push_back(t + own + "sprint");
    }
    if (g_melee && kind && HaveDir(std::string(kThird) + "melee\\" + k))
    {
        third.push_back(std::string(kThird) + "melee\\" + k);
        if (sprint)
            third.push_back(std::string(kThird) + "melee\\" + k + "_sprint");
    }
    const bool a = Give(1, first), b = Give(0, third);
    if (Action(p) == 0 || Action(p) == 1 || (!a && !b) || !hr::Root3D(p))
        return;  // a weapon coming out: its aim starts by itself, from the new folder
    if (a)
        Replay(melee::FirstPersonAnim(p));
    if (b)
        Replay(((void*(__thiscall*)(void*, bool))0x00950a60)(p, false));
}

// ---- the damage
const char* GroupName(int g)
{
    static const char* kNames[] = {"attackleft", "attackright", "attack3", "attack4", "attack5", "attack6", "attack7", "attack8"};
    return g >= 26 && g < 74 ? kNames[(g - 26) / 6] : g == 92 ? "attackpower" : nullptr;
}
float Ratio(void* p, int group)
{
    const char* kind = Kind(Held(p));
    const char* name = GroupName(group);
    if (!g_melee || !g_damage || !kind || !name || life::Vats() || g_given[Third(p) ? 0 : 1].empty())
        return 1.f;
    const std::string& last = g_given[Third(p) ? 0 : 1].back();
    if (last.find("melee\\") == std::string::npos)
        return 1.f;
    auto it = g_rows.find(last.substr(last.find("melee\\") + 6) + " " + name);
    return it != g_rows.end() && it->second.nvNext > 0.05f ? it->second.next / it->second.nvNext : 1.f;
}
UInt32 g_scaleNext = 0x00598040;
float __fastcall ScaleHook(void* actor, void*)
{
    float s = ((float(__thiscall*)(void*))g_scaleNext)(actor);
    if (actor != Player() || melee::g_inBash)
        return s;
    int group = melee::SlotGroup(melee::LogicAnim(actor), 4) & 0xFF;
    g_lastRatio = Ratio(actor, group);
    if (g_lastRatio != 1.f)
        ++g_scaled;
    if (g_probe)
        fprintf(g_probe, "pahit\t%u\t%.1f\t%d\t%.4f\t%.3f\n", g_frame, NowMs(), group, g_lastRatio, s);
    return s * g_lastRatio;
}

// ---- the legs' speed
float ClipSpeed(void* seq)  // TESAnimGroup::GetAnimationSpeed 0x005f4c70: the root's own way over the clip, units a second
{
    void* g = melee::SeqGroup(seq);
    const float* v = g ? (const float*)((char*)g + 0x1C) : nullptr;
    return v ? sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]) : 0.f;
}
float g_nvRate = 0.f, g_ourRate = 0.f;  // the last frame's, New Vegas's and what the legs went at
UInt32 g_legsNext = 0;
void __fastcall LegsHook(void* ad, void*, void* p, float dt, float one)
{
    float* rate = (float*)((char*)ad + 0x10C);
    const float nv = *rate;
    g_nvRate = g_ourRate = nv;
    const int g = melee::SlotGroup(ad, 1) & 0xFF;  // 3 to 14: the walks and runs, their fast ones too
    const float own = g >= 3 && g <= 14 ? ClipSpeed(melee::SlotSeq(ad, 1)) : 0.f;
    if (g_stride && g_body && mv::MS.enabled && mv::MS.speeds && own > 1.f && NowMs() - mv::g_lastMoveMs < 100.0)
        *rate = g_ourRate = std::clamp(mv::Len2(mv::g_vel[0], mv::g_vel[1]) / own, .02f, 4.f);  // not 0: AskHook divides by it
    ((void(__thiscall*)(void*, void*, float, float))g_legsNext)(ad, p, dt, one);
    if (*rate == g_ourRate)  // not asked for anew meanwhile
        *rate = nv;
}

// PlayerMover::Update asks how far the clip went this frame (the AnimData's +0x10): as New Vegas's own rate would have had it
UInt32 g_askNext[2] = {0, 0};
template <int K> int __fastcall AskHook(void* ad, void*, void* out, void* actor, int a, int b)
{
    float* m = (float*)((char*)ad + 0x10);
    const float k = ad == melee::LogicAnim(Player()) && g_ourRate > 0.f ? g_nvRate / g_ourRate : 1.f, had[3] = {m[0], m[1], m[2]};
    for (int i = 0; i < 3; ++i)
        m[i] *= k;
    const int r = ((int(__thiscall*)(void*, void*, void*, int, int))g_askNext[K])(ad, out, actor, a, b);
    for (int i = 0; i < 3; ++i)
        m[i] = had[i];
    return r;
}

// ---- staggers and the hard landing
double g_busyUntil = -1e9;
bool Play(const std::string& kf, int view)
{
    if (!g_console || !life::g_knvse || !dn::Have(kf.c_str()))
        return false;
    g_console->RunScriptLine2(("PlayAnimationPath \"" + kf + "\" " + (view ? "1" : "0")).c_str(), (TESObjectREFR*)Player(), true);
    if (g_probe)
        fprintf(g_probe, "paplay\t%u\t%.1f\t%d\t%s\n", g_frame, NowMs(), view, kf.c_str());
    return true;
}
// camera.h's PlayerStagger, what the guns' clips don't cover; true when it is dealt with
bool Stagger(int mag, void* attacker)
{
    void* p = Player();
    Load();
    if (!g_stagger || !p)
        return false;
    const bool drawn = WeaponDrawnNC(p), third = Third(p);
    void* w = Held(p);
    const char* kind = drawn ? Kind(w) : nullptr;
    if (!third && !drawn)
        return fpa::Start(mag, attacker);
    if (!third && !kind)
        return false;  // a chainsaw: the shake
    const double now = NowMs();
    if (now < g_busyUntil)
        return true;  // staggered already: F4 plays on
    double dir = attacker ? hr::DirF(p, attacker) : 0.0;
    std::string kf;
    if (third)
        kf = std::string("characters\\_male\\nvcombat\\hit\\") + stg::Grip(p, drawn) + "\\" + hr::StaggerClip(mag, dir, drawn && stg::Melee(p) && Action(p) == 8) + ".kf";
    else
        kf = std::string(kFirst) + "stagger\\" + kind + "\\" + (mag == 1 ? "StaggerSmall" : mag == 2 ? "StaggerMedium" : "StaggerLarge") + ".kf";
    if (!Play(kf, third ? 0 : 1))
        return false;
    g_busyUntil = now + 1000.0 * (mag == 1 ? 0.5 : hr::BusySec(kf));
    ++g_staggers;
    return true;
}

float g_fall = 0.f, g_fastest = 0.f, g_lastZ = 0.f;
double g_lastT = 0;
void Landing(void* p)
{
    const double now = NowMs();
    const float z = Pos(p)[2], dt = (float)((now - g_lastT) / 1000.0);
    if (dt > 0.f && dt < 0.1f && mv::g_airborne)
        g_fall = g_fall * 0.5f + 0.5f * (z - g_lastZ) / dt, g_fastest = std::min(g_fastest, g_fall);
    g_lastZ = z, g_lastT = now;
    if (mv::g_airborne)
        return;
    const float v = g_fastest;
    g_fall = g_fastest = 0.f;
    if (v > -750.f || !g_land || !Third(p) || hr::LifeState(p) != 0)
        return;
    const bool run = mv::Len2(mv::g_vel[0], mv::g_vel[1]) > 150.f;
    if (Play(std::string(kThird) + "land\\" + stg::Grip(p) + (run ? "\\JumpRunImpactLand.kf" : "\\JumpImpactLand.kf"), 0))
        ++g_landings;
    if (g_probe)
        fprintf(g_probe, "paland\t%u\t%.1f\t%.1f\t%d\n", g_frame, now, v, run);
}

#ifdef NC_TESTBUS
void PoseRow();
#endif
void Frame(void* p)
{
    Load();
    fi::Frame();
#ifdef NC_TESTBUS
    PoseRow();
#endif
    if (!g_console || !life::g_knvse || !p)
        return;
    Folders(p);
    Landing(p);
#ifdef NC_TESTBUS
    // each clip the weapon section and the legs start, in both views: group, its clip's length, how fast it plays
    static void* was[2][3];
    static int wasG[2][3];
    static float wasT[2][3];
    if (g_probe)
        for (int v : {0, 1})
            for (int j : {0, 1, 2})  // the arms, the weapon, the legs
            {
                const int slot = j == 0 ? 1 : j == 1 ? 4 : 0;
                void* ad = v ? melee::FirstPersonAnim(p) : melee::LogicAnim(p);
                char* q = ad ? (char*)melee::SlotSeq(ad, slot) : nullptr;
                const int g = ad ? melee::SlotGroup(ad, slot) : -1;
                const float at = q ? *(float*)(q + 0x3C) : 0.f;  // back at its start: the same clip again
                const bool same = q == was[v][j] && g == wasG[v][j] && (j != 1 || at >= wasT[v][j] - 0.2f);
                wasT[v][j] = at;
                if (same)
                    continue;
                was[v][j] = q, wasG[v][j] = g;
                fprintf(g_probe, "paseq\t%u\t%.1f\t%d\t%d\t%X\t%.3f\t%.3f\t%d\t%s\n", g_frame, NowMs(), v, slot, g, q ? *(float*)(q + 0x34) : 0.f,
                        q ? *(float*)(q + 0x28) : 0.f, Action(p), q && *(char**)(q + 8) ? *(char**)(q + 8) : "-");
            }
#endif
}

// a load, a new game: kNVSE keeps what it was given by reference, and the player is the same one
void Reset()
{
    for (int v : {0, 1})
        if (!g_given[v].empty() && g_console && Player())
            Give(v, {});
    g_readySince = 0, g_sprintAt = g_busyUntil = -1e9, g_fall = g_fastest = 0.f;
}

bool Install()
{
    const bool legs = HookCall(0x009e9f16, 0x00494390, (void*)&AskHook<0>, &g_askNext[0]) && HookCall(0x009e9f2f, 0x00494390, (void*)&AskHook<1>, &g_askNext[1]) &&
                      HookCall(0x0095098d, 0x00491180, (void*)&LegsHook, &g_legsNext);
    fi::Install();
    return HookCall(0x009b5575, 0x00598040, (void*)&ScaleHook, &g_scaleNext) && legs;
}

#ifdef NC_TESTBUS
// the probe's "pose" rows for one person (nc pose SEL | off): how the legs play and where the feet and hands are. The soles are the bind
// pose's points on the ground (heel, ball, toe tip), carried by the foot and toe bones; the hands are in the Weapon node's frame
UInt32 g_watch = 0;
void PoseRow()
{
    void* a = g_watch ? LookupForm(g_watch) : nullptr;
    void* root = a ? hr::Root3D(a) : nullptr;
    void* ad = root ? melee::LogicAnim(a) : nullptr;
    if (!ad || !g_probe)
        return;
    const float* at = Pos(a);
    const float h = Rot(a)[2];
    fprintf(g_probe, "pose\t%u\t%.1f\t%08X\t%.2f\t%.2f\t%.2f\t%.4f\t%.4f\t%.2f\t%.1f", g_frame, NowMs(), g_watch, at[0], at[1], at[2], h,
            a == Player() ? g_ourRate : *(float*)((char*)ad + 0x10C), ClipSpeed(melee::SlotSeq(ad, 1)), a == Player() ? mv::Len2(mv::g_vel[0], mv::g_vel[1]) : 0.f);
    auto turned = [&](void* n, float x, float y, float z) {  // a point of a bone in the person's own frame: right, forward, up over the ground
        float w[3] = {0, 0, -999.f};
        if (n)
        {
            const float *r = cam::WorldRot(n), *t = cam::WorldPos(n);
            float g[3];
            for (int i = 0; i < 3; ++i)
                g[i] = r[i * 3] * x + r[i * 3 + 1] * y + r[i * 3 + 2] * z + t[i] - at[i];
            w[0] = g[0] * cosf(h) - g[1] * sinf(h), w[1] = g[0] * sinf(h) + g[1] * cosf(h), w[2] = g[2];
        }
        fprintf(g_probe, "\t%.2f %.2f %.2f", w[0], w[1], w[2]);
    };
    turned(cam::FindNode(root, "Bip01 Pelvis"), 0, 0, 0);
    turned(cam::FindNode(root, "Bip01 Head"), 0, 0, 0);
    for (const char* s : {"L", "R"})
    {
        const std::string b = std::string("Bip01 ") + s;
        void *f = cam::FindNode(root, (b + " Foot").c_str()), *t = cam::FindNode(root, (b + " Toe0").c_str());
        turned(f, 7.07f, -4.f, 0), turned(f, 7.07f, 11.74f, 0), turned(t, 5.f, -1.19f, 0);
    }
    void* gun = cam::FindNode(root, "Weapon");
    for (const char* n : {"Bip01 L Hand", "Bip01 L Finger1", "Bip01 L Finger21", "Bip01 L Finger4", "Bip01 L Thumb1", "Bip01 R Hand", "Bip01 R Finger21"})
    {
        float v[3] = {NAN, NAN, NAN};
        void* o = cam::FindNode(root, n);
        if (o && gun)
            cam::InFrame(o, gun, v, -1, nullptr);
        fprintf(g_probe, "\t%.2f %.2f %.2f", v[0], v[1], v[2]);
    }
    if (gun)
        fprintf(g_probe, "\t%.3f %.3f %.3f", cam::WorldRot(gun)[0], cam::WorldRot(gun)[3], cam::WorldRot(gun)[6]);
    for (int i : {0, 1, 4, 5, 7})
    {
        void* q = melee::SlotSeq(ad, i);
        fprintf(g_probe, "\t%s", q && *(char**)((char*)q + 8) ? *(char**)((char*)q + 8) : "-");
    }
    const UInt8* ctl = *(UInt8**)((char*)a + 0xAC);  // New Vegas's foot placement: allowed, on, easing out (footik.h)
    fprintf(g_probe, "\t%d%d%d", ctl ? ctl[0x220] : 9, ctl ? ctl[0x222] : 9, ctl ? ctl[0x223] : 9);
    char* proc = *(char**)((char*)a + 0x68);  // the game's bone level for him (0x008E5730): -1, out of view, no limb moves
    fprintf(g_probe, "\t%d", proc && a != Player() ? *(int*)(proc + 0x2E8) : 0);
    fputc('\n', g_probe);
}

// nc blend SEL BONE: what holds a bone: its blend interpolator's entries, and the sequence each comes from
void Blend(void* a, const char* bone)
{
    void* ad = a ? melee::LogicAnim(a) : nullptr;
    char *seq = nullptr, *mix = nullptr;
    auto block = [&](char* q, auto f) {
        char *b = *(char**)(q + 0x14), *tag = *(char**)(q + 0x18);
        for (UInt32 i = 0; b && tag && i < *(UInt32*)(q + 0x0C) && i < 400; ++i)
            if (const char* n = *(const char**)(tag + 0x14 * i); n && !_stricmp(n, bone))
                f(b + 0x10 * i);
    };
    for (int i = 0; ad && i < 8; ++i)
        if (char* q = (char*)melee::SlotSeq(ad, i))
            seq = seq ? seq : q, block(q, [&](char* b) { mix = mix ? mix : *(char**)(b + 8); });
    if (void* root = a ? hr::Root3D(a) : nullptr)  // from the bone up to the body: each one's own height in its parent and in the world
    {
        std::string up;
        for (char* n = (char*)cam::FindNode(root, bone); n; n = n == root ? nullptr : *(char**)(n + 0x18))
        {
            char b[160];
            snprintf(b, sizeof b, " < %s %.1f (%.1f)", *(char**)(n + 8) ? *(char**)(n + 8) : "?", ((float*)(n + 0x58))[2], cam::WorldPos(n)[2] - Pos(a)[2]);
            up += b;
        }
        modlab::Out("place %.1f %.1f %.1f%s", Pos(a)[0], Pos(a)[1], Pos(a)[2], up.c_str());
    }
    if (!mix)
        return (void)modlab::Out("blend %s: nothing (%u blocks)", bone, seq ? *(UInt32*)(seq + 0x0C) : 0u);
    char* man = *(char**)(seq + 0x40);
    modlab::Out("blend %s: %u entries, high %d next %d", bone, *(UInt8*)(mix + 0x0E), *(signed char*)(mix + 0x10), *(signed char*)(mix + 0x11));
    char* it = *(char**)(mix + 0x14);
    for (int i = 0; it && i < *(UInt8*)(mix + 0x0D); ++i, it += 0x18)
    {
        void* ip = *(void**)it;
        if (!ip)
            continue;
        std::string who;
        void** data = *(void***)(man + 0x38);
        for (int k = 0; data && k < *(UInt16*)(man + 0x3E); ++k)
            if (char* q = (char*)data[k])
                block(q, [&](char* b) {
                    if (*(void**)b == ip)
                        who += std::string(" ") + *(char**)(q + 8) + " (state " + std::to_string(*(int*)(q + 0x44)) + ")";
                });
        modlab::Out("  weight %.2f of %.2f, priority %d, ease %.2f:%s", *(float*)(it + 4), *(float*)(it + 8), *(signed char*)(it + 0xC), *(float*)(it + 0x10), who.c_str());
    }
}

// nc player [melee|body|staggers|land|damage on|off] [relax 0|1|-1] [stagger MAG]: what the player has now
int Verb(const std::vector<std::string>& t)
{
    if (t[1] == "blend" && t.size() > 3)
    {
        std::string b = t[3];
        for (size_t i = 4; i < t.size(); ++i)
            b += " " + t[i];
        Blend(modlab::Target(t[2]), b.c_str());
        return 1;
    }
    if (t[1] == "pose" && t.size() > 2)
    {
        void* a = t[2] == "off" ? nullptr : modlab::Target(t[2]);
        g_watch = a ? FormID(a) : 0;
        modlab::Out("pose: %08X", g_watch);
        return 1;
    }
    if (t[1] == "floor" && t.size() > 3)  // nc floor SEL Fall | GetUp: the downed's clips without a hit or a stimpak
    {
        if (void* a = modlab::Target(t[2]))
            dn::Play(a, t[3].c_str());
        return 1;
    }
    if (t[1] != "player")
        return 0;
    Load();
    if (t.size() > 3)
    {
        const bool on = t[3] == "on";
        if (t[2] == "melee") g_melee = on;
        if (t[2] == "body") g_body = on;
        if (t[2] == "staggers") g_stagger = on;
        if (t[2] == "land") g_land = on;
        if (t[2] == "damage") g_damage = on;
        if (t[2] == "stride") g_stride = on;
        if (t[2] == "floorfeet") fi::g_on = on;
        if (t[2] == "relax") g_forceRelaxed = atoi(t[3].c_str());
        if (t[2] == "stagger") cam::PlayerStagger(atoi(t[3].c_str()), nullptr);
    }
    void* p = Player();
    const char* k = Kind(Held(p));
    modlab::Out("player: %s, view %d, action %d, relaxed %d; %u staggers, %u landings, %u blows scaled (last x%.3f); folders given %u times", k ? k : "gun",
                Third(p), Action(p), g_relaxed, g_staggers, g_landings, g_scaled, g_lastRatio, g_gives);
    for (int v : {1, 0})
        for (auto& d : g_given[v])
            modlab::Out("  %s %s", v ? "first" : "outside", d.c_str());
    return 1;
}
#endif
}  // namespace pa
