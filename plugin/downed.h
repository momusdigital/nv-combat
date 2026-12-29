// downed.h: Fallout 4's "both legs crippled" on New Vegas's people (13 Dec 2026; audit/AUDIT.md "Four enemy animation
// ports", section 2).
//
// F4: `anonymous namespace'::MobilityConditionModified 0x140df9ae0 (the leg condition's actor value callback) counts the
// crippled legs before and after. Not the player. Going to two: unless knocked out or already down, ClearPath, knock
// state 7 (IsKnockedDown, +0x130 bits 21..24) and the graph bool ActorMobilityNotFullyCrippled false; DoHitMe (+0x8be,
// +0xb75) performs ActionLegsCritical on that hit: RifleHitLegsCritical (RifleCritBothLegsFallDown) then WPNOnGround
// (on-ground ready idles, turns and fire). Back below two: the knock state cleared, the bool true, ActionLegsHeal
// (EssentialDownExit). Then HandleDefaultAnimationsSwitch / ForceUpdateCachedMovementType.
//
// Here: the leg conditions are watched where they change (the actor value damage virtual, vtable +0x3AC: New Vegas's own
// hits and NV Ballistics' both go through it), and a scan of the high actors catches what changes them another way (a
// script, a stimpak). Both at or below 0 with IgnoreCrippledLimbs 0 (as Actor::IsCrippled): down. A hit that did it plays the
// fall (anim/enemy_set.py's characters\_male\nvcombat\down\<grip>\Fall.kf, kNVSE PlayAnimationPath), as DoHitMe does; anything
// else gives the state without a fall, as in F4. While down kNVSE plays the set down\set, given to that person here (Give): F4's
// on-ground idle, aim, fire and turns. A leg healed: GetUp.kf.
// Held in place without F4's knock state (New Vegas's knocked down state stops attacks too): their own step in Actor::Move is
// zeroed (Hold) and the speed the AI is told is 0 (enemyspeed.h). Nothing of the actor's own is changed, so nothing reaches a
// save. Until 24 Dec the mod took their SpeedMult away and a save kept it: Repair gives it back.
//
// Hook sites taken: Character's vtable +0x3AC (0x01086E18).
#pragma once

namespace lean { void Replay(void* a); }  // lean.h: the idle, the legs and the weapon pose asked for again
namespace dn
{
bool g_on = true;  // [Shot] bLegsDown; nc legsdown on|off
UInt32 g_downs = 0, g_ups = 0, g_noClip = 0, g_repaired = 0;
enum { kAV_SpeedMult = 21, kAV_LeftMobility = 29, kAV_RightMobility = 30, kAV_IgnoreCrippled = 72 };

struct Down
{
    UInt32 id;
    UInt32 frame;  // when it began
    bool fell;     // the fall clip played
};
std::map<void*, Down> g_down;

bool BothCrippled(void* a)
{
    return mv::AV(a, kAV_IgnoreCrippled) == 0.f && mv::AV(a, kAV_LeftMobility) <= 0.f && mv::AV(a, kAV_RightMobility) <= 0.f;
}

bool Person(void* a)
{
    void* base = BaseForm(a);
    return a && a != Player() && FormType(a) == kFormType_Character && base && FormType(base) == 0x2A;
}

std::map<std::string, bool> g_have;
bool Have(const char* kf)
{
    auto it = g_have.find(kf);
    if (it != g_have.end())
        return it->second;
    bool ok = GetFileAttributesA((std::string("Data\\meshes\\") + kf).c_str()) != INVALID_FILE_ATTRIBUTES;
    return g_have[kf] = ok;
}

void Load();  // dodge.h: Files is there
void Play(void* a, const char* what)
{
    char kf[160], line[220];
    snprintf(kf, sizeof kf, "characters\\_male\\nvcombat\\down\\%s\\%s.kf", stg::Grip(a, WeaponDrawnNC(a)), what);
    if (!g_console || !life::g_knvse || !Have(kf))
    {
        ++g_noClip;
        return;
    }
    snprintf(line, sizeof line, "PlayAnimationPath \"%s\" 0", kf);
    sm::Fade(a, .25f);  // F4 enters the fall at once, from a stance its clip begins in; here he may be leaning, walking or flinching
    g_console->RunScriptLine2(line, (TESObjectREFR*)a, true);
    if (g_probe)
        fprintf(g_probe, "legsdown\t%u\t%.1f\t%08X\t%s\t%s\n", g_frame, NowMs(), FormID(a), what, kf);
}

// the on-ground set for this person, or back to their own clips
double g_giveMs = 0;  // the slowest
std::vector<std::pair<void*, UInt32>> g_replay;  // given or taken back this frame: what they play is asked for again from Frame, not amid a hit
void Give(void* a, bool on)
{
    if (!g_console || !life::g_knvse || !Have("characters\\_male\\nvcombat\\down\\set\\1hpaim.kf"))
        return;
    double t0 = NowMs();
    g_console->RunScriptLine2(on ? "SetActorAnimationPath 0 1 \"characters\\_male\\nvcombat\\down\\set\"" : "SetActorAnimationPath 0 0 \"characters\\_male\\nvcombat\\down\\set\"",
                              (TESObjectREFR*)a, true);
    g_giveMs = std::max(g_giveMs, NowMs() - t0);
    g_replay.push_back({a, FormID(a)});
}

// alive and able to be floored
bool Standing(void* a)
{
    UInt32 life = hr::LifeState(a);
    return (life == 0 || life == 5) && mv::AV(a, 16) > 0.f && !da::IsDying(a);
}

// a leg's condition changed, or the scan found it so
void Check(void* a)
{
    if (!g_on || !life::g_knvse || !Person(a) || g_down.count(a) || !BothCrippled(a) || !Standing(a))
        return;
    g_down[a] = {FormID(a), g_frame, false};
    ++g_downs;
    Give(a, true);
}

// after Actor::HitMe (shot.h HitMeHook): the hit that took the second leg plays the fall
void OnHit(void* a)
{
    Check(a);
    auto it = g_down.find(a);
    if (it == g_down.end() || it->second.fell || it->second.frame != g_frame)
        return;
    it->second.fell = true;
    Play(a, "Fall");
}

bool IsDown(void* a) { return !g_down.empty() && g_down.count(a); }

// the actor's own step for this frame (hitreact.h CharMoveHook, before a push is added: F4 still pushes the downed)
void Hold(void* a, float* v)
{
    if (v && IsDown(a))
        v[0] = v[1] = 0.f;
}

// Actor::DamageActorValue (vtable +0x3AC): any limb going from working to crippled is noted for the hit under way
// (explosion.h: NV Ballistics applies a blast's limb damage before Actor::HitMe starts, so a before / after look there misses it)
enum { kAV_FirstLimb = 25, kAV_LastLimb = 31 };  // PerceptionCondition .. BrainCondition
Crippled g_crippled = {nullptr, 0, -1};
UInt32 g_damageNext = 0;
void __fastcall DamageHook(void* a, void* /*edx*/, int av, float amount, void* attacker)
{
    bool limb = av >= kAV_FirstLimb && av <= kAV_LastLimb;
    float before = limb ? mv::AV(a, av) : 0.f;
    ((void(__thiscall*)(void*, int, float, void*))g_damageNext)(a, av, amount, attacker);
    if (!limb || !(before > 0.f) || mv::AV(a, av) > 0.f)
        return;
    g_crippled = {a, g_frame, av};
    if (av == kAV_LeftMobility || av == kAV_RightMobility)
        Check(a);
}

// HighProcess::StartIdleAnimation 0x008dab40 (vtable +0x44): New Vegas's idles (the look around, the alert scan) are standing clips
// over the whole body and would stand the downed up; Fallout 4's graph has no way into them from its InjuredDown states
UInt32 g_idleNext = 0, g_idleRefused = 0;
bool __fastcall IdleHook(void* proc, void* /*edx*/, void* a, void* idle, int how, UInt32 start, UInt32 force, UInt32 check)
{
    if (g_on && IsDown(a))
        return ++g_idleRefused, false;
    return ((bool(__thiscall*)(void*, void*, void*, int, UInt32, UInt32, UInt32))g_idleNext)(proc, a, idle, how, start, force, check);
}

bool Install()
{
    UInt32* slot = (UInt32*)0x01086E18;
    return mv::HookVtable((UInt32)slot, *slot, (void*)&DamageHook, &g_damageNext) & mv::HookVtable(0x010878A8, 0x008dab40, (void*)&IdleHook, &g_idleNext);
}

// New Vegas's ProcessManager (0x011E0E80): an NiTArray of the processed objects at +0x04 (data +0x08, capacity
// +0x0C, count +0x10, UInt16s), the high band's first and end indices at +0x14 / +0x24 (JIP LN's layout; checked in
// game 13 Dec: the high band held the player's neighbours). F4 reacts to the leg values changing however they change;
// this scan (every 0.05 s) is how a crippling from a script, a fall or a stimpak reaches the rule here.
UInt32 g_scanned = 0;
double g_lastScan = 0;
template <class F> void ForHigh(F f)
{
    char* pm = (char*)0x011E0E80;
    void** data = *(void***)(pm + 0x08);
    UInt16 cap = *(UInt16*)(pm + 0x0C), cnt = *(UInt16*)(pm + 0x10);
    UInt32 b = *(UInt32*)(pm + 0x14), e = *(UInt32*)(pm + 0x24);
    if (!data || cnt > cap || e > cnt || b > e || e - b > 512)
        return;
    for (UInt32 i = b; i < e; ++i)
        if (data[i] && (((UInt8*)data[i])[4] == 0x3B || ((UInt8*)data[i])[4] == 0x3C))  // 0x3B people, 0x3C creatures: grenades in flight are in the list too
            f(data[i]);
}

// versions before 24 Dec 2026 left SpeedMult at 0 on people floored when a game was saved
void Repair(void* a)
{
    if (mv::AV(a, kAV_SpeedMult) > 0.f || !BothCrippled(a) || !Standing(a))
        return;
    mv::ModAV(a, kAV_SpeedMult, 100.f);
    ++g_repaired;
    Log("downed: %08X had no speed left by an older version; given back (now %.0f)", FormID(a), mv::AV(a, kAV_SpeedMult));
}

void Frame()
{
    double now = NowMs();
    for (auto& r : g_replay)
        if (LookupForm(r.second) == r.first && hr::Root3D(r.first))
        {
            if (auto d = g_down.find(r.first); d != g_down.end() && !d->second.fell)  // floored without a hit: an idle under way ends
                if (void* ad = ((void*(__thiscall*)(void*))0x008b70d0)(r.first))
                    ((void(__thiscall*)(void*, bool, bool))0x00498910)(ad, true, false);
            lean::Replay(r.first);
        }
    g_replay.clear();
    if (g_on && now - g_lastScan > 100.0)
    {
        g_lastScan = now;
        ForHigh([](void* a) {
            ++g_scanned;
            if (!Person(a))
                return;
            Repair(a);
            Check(a);
        });
    }
    for (auto it = g_down.begin(); it != g_down.end();)
    {
        void* a = it->first;
        bool same = LookupForm(it->second.id) == a;
        if (same && g_on && Standing(a) && BothCrippled(a) && hr::Root3D(a))
        {
            ++it;
            continue;
        }
        if (same)
            Give(a, false);
        if (same && g_on && Standing(a) && !BothCrippled(a) && hr::Root3D(a))  // healed, not dead or gone
        {
            Play(a, "GetUp");
            ++g_ups;
        }
        it = g_down.erase(it);
    }
}

// before a load or a new game: kNVSE keeps what it was given by reference, and the same person may be standing in the other save
void Reset()
{
    for (auto& d : g_down)
        if (LookupForm(d.second.id) == d.first)
            Give(d.first, false);
    g_down.clear();
}

#ifdef NC_TESTBUS
void Status()
{
    modlab::Out("  set given in at most %.2f ms, %u idles refused", g_giveMs, g_idleRefused);
    modlab::Out("legsdown %s: %u downs, %u get-ups, %u missing clips, %u down now, %u actors scanned, %u speeds repaired", g_on ? "on" : "off",
                g_downs, g_ups, g_noClip, (unsigned)g_down.size(), g_scanned, g_repaired);
    ForHigh([](void* a) { modlab::Out("  high %08X %s", FormID(a), Person(a) ? "person" : ""); });
}
#endif
}  // namespace dn
