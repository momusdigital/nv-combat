// P6 melee: bash and quick throw (plan item 9). Its own notes.
// Included by nvcombat.cpp after movement.h and shot.h; the core calls each function below. INI section [Melee] in NVCombat.ini. Notes and takes:
// melee/NOTES.md.
//
// Hook sites taken (HookCall):
//   0x0088cb71, 0x0088dac2   the two equip paths, on Actor's equip speed update 0x008c1940: a quick throw's equips get
//                            their own speed (EquipSpeedHook)
//   0x009b532b               the melee hit data's weapon damage (InitHitData 0x009b5170, on the inventory entry's
//                            damage 0x004bdf00): during the bash's hit, Fallout 4's gun bash damage (BashDamageHook)
// Everything else goes through the core: the key is read and cleared in OnPoll (the core's PollHook, after the game's
// poll), and the feature calls the game: Actor's EquipObject 0x0088c830, the target finder 0x009a60e0 and the melee
// hit 0x00899cb0. It writes the AnimData attack rate (+0x110) while the throw plays. With the converter's throw table
// (fpanim.h) the throw is F4's own instead: no equip, CreateProjectile 0x009bca60 from the left hand and the
// inventory's RemoveItem (TESObjectREFR vtable 0x5F) at F4's release.
//
// Fallout 4 (1.10.163): one control, "Melee" (Left Alt on PC, its ControlMap). MeleeThrowHandler::HandleEvent
// (0x140f498d0, decompiled): a press shorter than fThrowDelay:Controls (0.3 s) bashes on release; held that long the
// equipped grenade comes into the hand (with no grenade, a power bash). Measured in the running F4 (move/RESULTS.md 2c)
// from the key's release: the bash hits at 0.5 s and the gun fires again from 1.38 s; the grenade stays in hand while
// the key is down, leaves 0.7 s after the release (a mine 0.5 s), and the gun fires again from 1.27 s.
//
// New Vegas has no gun bash animation (power attacks exist for melee and unarmed only), so the bash is the game's own
// melee hit at F4's time with F4's measured view motion: APPROX(nv-bash-anim). It has first-person grenade throws: the
// quick throw equips the grenade, holds it, throws it and equips the gun again through the game's own animations, sped
// up onto F4's clock: APPROX(nv-quick-throw-anims).
#pragma once
#include "stagger.h"  // the guns' F4 bash damage (the core includes it before camera.h too: melee/g_core.patch)

namespace melee
{
struct Settings
{
    bool enabled = true;
    bool bash = true;
    bool quickThrow = true;
    int key = 0x38;           // DIK_LMENU: F4's Melee key (New Vegas binds it to Block, whose mouse button still aims)
    float throwDelay = 0.3f;  // F4's fThrowDelay:Controls
    // Times from the key's release, measured in the running F4 (move/RESULTS.md 2c, takes f4mel1/f4mel2, 10mm):
    // the bash's hit 0.501-0.503 s, the gun firing again 1.369-1.385 s; a grenade held in hand while the key is down
    // and away 0.683-0.703 s after the release (a mine 0.501-0.502 s), the gun firing again 1.265-1.284 s
    float bashHit = 0.5f, bashFree = 1.38f;
    bool f4BashDamage = true;  // [Melee] bF4BashDamage: the bash's damage is F4's gun bash (0: New Vegas's gun hit)
    float bashReach = 141.f;   // F4's fCombatBashReach: 141 in Fallout4.esm (the exe's default is 128)
    float bashView = 1.f;      // the bash's view motion (F4's, measured), scaled
    float throwRelease = 0.7f, mineRelease = 0.5f, throwFree = 1.27f;
    bool preloadThrown = true;  // load the thrown weapons' models (and their projectiles') once, after a load
    bool preloadQueue = true;   // ... queued on the game's background loader first, kept 2 s later
    float equipFast = 0.1f;    // New Vegas's grenade equip (1.09 s) shortened to this; F4 has none (the throw draws it)
    float equipBack = 2.0f;    // the gun's equip after the throw, sped up this much to be back by throwFree
    UInt32 grenade = 0;       // the thrown weapon to use (0: the last one thrown, else the first grenade carried)
};
Settings MES;

void LoadSettings()
{
    MES.enabled = IniBool("Melee", "bEnabled", true);
    MES.bash = IniBool("Melee", "bBash", true);
    MES.quickThrow = IniBool("Melee", "bQuickThrow", true);
    MES.preloadThrown = IniBool("Melee", "bPreloadThrown", true);
    MES.preloadQueue = IniBool("Melee", "bPreloadQueue", true);
    MES.f4BashDamage = IniBool("Melee", "bF4BashDamage", true);
    MES.key = (int)strtol(IniStr("Melee", "iKey", "56").c_str(), nullptr, 0);
    MES.grenade = strtoul(IniStr("Melee", "sGrenade", "0").c_str(), nullptr, 16);
}

// ---------------------------------------------------------------------------------------------------
// Game facts (FalloutNV.exe 1.4.0.525)

// The player's first-person AnimData (PlayerCharacter +0x690) and the one whose keys drive the game (Actor::
// GetAnimData 0x008b70d0, as shot.h). Each has 8 sequence slots at +0xE0; a slot's BSAnimGroupSequence keeps its
// TESAnimGroup at +0x74 (type at +0x10: group in the low byte, the weapon's animation type above) and, as every
// NiControllerSequence, its frequency at +0x28 (the staging decomp's layout: weight +0x1C, frequency +0x28, last time
// +0x34). Slot 4 is the weapon's: equip, attack, throw. (The frequency speeds up the pose only: the game's logic,
// the equip's end and the throw's release, follows the unscaled time; speeds go through AnimData's multipliers.)
inline void* FirstPersonAnim(void* p) { return p ? *(void**)((char*)p + 0x690) : nullptr; }
inline void* LogicAnim(void* p) { return p ? ((void*(__thiscall*)(void*))0x008b70d0)(p) : nullptr; }
inline void* SlotSeq(void* ad, int slot) { return ad ? *(void**)((char*)ad + 0xE0 + 4 * slot) : nullptr; }
inline void* SeqGroup(void* seq) { return seq ? *(void**)((char*)seq + 0x74) : nullptr; }
inline int SlotGroup(void* ad, int slot)
{
    void* grp = SeqGroup(SlotSeq(ad, slot));
    return grp ? *(UInt16*)((char*)grp + 0x10) : -1;
}
// A group's key times (TESAnimGroup +0x14 count, +0x18 times; ATTACK groups: start, hit, eject, switch, stop)
inline float GroupKey(void* grp, UInt32 k)
{
    UInt32 n = grp ? *(UInt32*)((char*)grp + 0x14) : 0;
    float* t = grp ? *(float**)((char*)grp + 0x18) : nullptr;
    return t && k < n ? t[k] : -1.f;
}
enum
{
    kGroup_Aim = 0x11,
    kGroup_Equip = 0x18,
    kGroup_Unequip = 0x19,
};
// the throw groups (AttackThrow..AttackThrow8, with their Up/Down/IS variants; action 7 in the group table)
inline bool IsThrowGroup(int type)
{
    return type >= 0 && ((type & 0xFF) == 0x66 || *(UInt32*)(0x011977e4 + 36 * (type & 0xFF)) == 7);  // + PlaceMine
}

// The weapon in hand: the process's weapon entry (EquippedWeaponEntry, the core's), its form at +8
inline void* WeaponFormInHand(void* p)
{
    void* e = EquippedWeaponEntry(p);
    return e ? *(void**)((char*)e + 8) : nullptr;
}
inline UInt32 WeaponInHand(void* p)
{
    void* f = WeaponFormInHand(p);
    return f ? FormID(f) : 0;
}
// TESObjectWEAP's type (+0xF4): 0-2 melee, 3-9 guns and launchers, 10 grenade, 11-12 mines, 13 thrown
const UInt8 kFormType_Weapon = 0x28;
inline int WeaponType(void* weap) { return weap && FormType(weap) == kFormType_Weapon ? *((UInt8*)weap + 0xF4) : -1; }
inline bool IsGun(void* weap)
{
    int t = WeaponType(weap);
    return t >= 3 && t <= 9;
}
inline bool IsThrown(void* weap)
{
    int t = WeaponType(weap);
    return t >= 10 && t <= 13;
}
// F4's two bash lengths: pistols (one-handed) 1.6 s, everything else 1.667 s
inline bool OneHanded(void* weap) { return WeaponType(weap) == 3 || WeaponType(weap) == 4; }

// The inventory: the reference's BaseExtraList (+0x44: its first BSExtraData at +4; each has its type at +4 and the
// next at +8; presence bits at +8) holds ExtraContainerChanges (0x15), whose data (+0xC) starts with the entry list
// (nodes {item, next}); an entry is {extra lists, count, form}. A worn item's extra list has ExtraWorn (0x16).
struct ListNode
{
    void* item;
    ListNode* next;
};
inline bool XHas(void* xl, UInt8 type) { return xl && ((((UInt8*)xl + 8)[type >> 3] >> (type & 7)) & 1); }
inline ListNode* InventoryEntries(void* ref)
{
    for (char* x = ref ? *(char**)((char*)ref + 0x44 + 4) : nullptr; x; x = *(char**)(x + 8))
        if (*(UInt8*)(x + 4) == 0x15)
        {
            void* data = *(void**)(x + 0xC);
            return data ? *(ListNode**)data : nullptr;
        }
    return nullptr;
}
inline void* EntryForm(void* e) { return *(void**)((char*)e + 8); }
inline int EntryCount(void* e) { return *(SInt32*)((char*)e + 4); }
void* FindEntry(void* ref, void* form)
{
    for (ListNode* n = InventoryEntries(ref); n; n = n->next)
        if (n->item && EntryForm(n->item) == form)
            return n->item;
    return nullptr;
}
int ItemCount(void* ref, void* form)
{
    void* e = FindEntry(ref, form);
    return e ? EntryCount(e) : 0;
}
// the extra list of the worn copy of `form` (null if it has none)
void* WornExtra(void* ref, void* form)
{
    void* e = FindEntry(ref, form);
    for (ListNode* n = e ? *(ListNode**)e : nullptr; n; n = n->next)
        if (XHas(n->item, 0x16))
            return n->item;
    return nullptr;
}
// The grenade to throw: the setting, else the last one thrown, else the first carried (grenades before mines)
UInt32 g_lastThrown = 0;
void* PickGrenade(void* p)
{
    for (UInt32 id : {MES.grenade, g_lastThrown})
        if (id)
            if (void* f = LookupForm(id))
                if (IsThrown(f) && ItemCount(p, f) > 0)
                    return f;
    void* best = nullptr;
    for (ListNode* n = InventoryEntries(p); n; n = n->next)
        if (n->item && EntryCount(n->item) > 0 && IsThrown(EntryForm(n->item)))
        {
            void* f = EntryForm(n->item);
            if (!best || (WeaponType(f) == 10 && WeaponType(best) != 10))
                best = f;
        }
    return best;
}

// The first throw of a grenade or mine type stalled its frame about 1 s at the launch (in the lab, 10 Dec: frame 62861,
// 1044 ms, inside LaunchGrenade; the first mine the same; the switched-off equip throw 942 ms at the grenade's
// equip): CreateProjectile loads the projectile's model and textures on first use, from the BSA. So each thrown
// weapon the player carries gets its own model, its projectile's and its explosion's loaded once, through the game's own loader
// (LoadAndCloneModel 0x0081e460: ModelLoader::LoadFile, then a clone; the path from TESModel's vtable +0x14, as
// 0x0081e440 does), the clone kept so the model stays loaded: on the first frames in the world after a load (behind
// the fade-in) and when a new type enters the inventory.
std::vector<void*> g_preloaded;  // forms done
std::vector<void*> g_preKeep;    // the clones kept (one reference each)
double g_preloadMs = 0, g_preloadNext = 0;
unsigned g_preloadCount = 0;
void PreloadModel(void* form, UInt32 modelOffset)
{
    void* m = (char*)form + modelOffset;
    const char* path = ((const char*(__thiscall*)(void*))(*(void***)m)[5])(m);
    if (!path || !*path)
        return;
    void* o = ((void*(__cdecl*)(const char*))0x0081e460)(path);
    if (o)
    {
        InterlockedIncrement((volatile LONG*)((char*)o + 4));
        g_preKeep.push_back(o);
        ++g_preloadCount;
    }
    Log("melee: preloaded %s (%s)", path, o ? "ok" : "not found");
}
// `[Melee] bPreloadQueue` (on): a new thrown type's three models are first queued on New Vegas's own background loader
// (ModelLoader::ProcessModelRequest 0x00443d30 on *(ModelLoader**)0x011C3B3C, as BGSExplosion's and BGSBodyPart's
// preloads call it from the main thread; no parent QueuedFile), and kept (LoadAndCloneModel) at the next scan, 2 s
// later, from the loaded-model cache. A worker thread calling LoadFile crashed the game (11 Dec, JOURNAL).
void QueueModel(void* form, UInt32 modelOffset)
{
    void* ml = *(void**)0x011C3B3C;
    if (!ml)
        return;
    ((void(__thiscall*)(void*, void*, int, void*, int, bool, bool, bool))0x00443d30)(ml, (char*)form + modelOffset, 5,
                                                                                   nullptr, 0, true, false, false);
}
void ThrownModels(void* f, void (*fn)(void*, UInt32))
{
    fn(f, 0x3C);  // TESObjectWEAP's TESModelTextureSwap
    if (void* proj = *(void**)((char*)f + 0x118))
    {
        fn(proj, 0x3C);  // BGSProjectile's TESModel
        // its explosion (ProjectileProperties at +0x60, the BGSExplosion at +0x24): the first grenade's
        // blast stalled 844 ms with only the two above loaded (in the lab, 10 Dec)
        void* ex = *(void**)((char*)proj + 0x84);
        UInt32 vt = ex ? *(UInt32*)ex : 0;
        if (vt >= 0x00400000 && vt < 0x01200000)
            fn(ex, 0x3C);  // BGSExplosion's TESModel
    }
}
std::vector<void*> g_preQueued;  // forms queued, kept at the next scan
void PreloadThrown(void* p)
{
    double now = NowMs();
    if (now < g_preloadNext)
        return;
    g_preloadNext = now + 2000.0;
    double t0 = WallMs();
    for (void* f : g_preQueued)  // queued 2 s ago: keep them (from the cache, if the queue has loaded them)
    {
        g_preloaded.push_back(f);
        ThrownModels(f, PreloadModel);
    }
    g_preQueued.clear();
    for (ListNode* n = InventoryEntries(p); n; n = n->next)
        if (n->item && EntryCount(n->item) > 0 && IsThrown(EntryForm(n->item)))
        {
            void* f = EntryForm(n->item);
            if (std::find(g_preloaded.begin(), g_preloaded.end(), f) != g_preloaded.end() ||
                std::find(g_preQueued.begin(), g_preQueued.end(), f) != g_preQueued.end())
                continue;
            if (MES.preloadQueue)
            {
                g_preQueued.push_back(f);
                ThrownModels(f, QueueModel);
                Log("melee: queued the models of %08X", *(UInt32*)((char*)f + 0x0C));
            }
            else
            {
                g_preloaded.push_back(f);
                ThrownModels(f, PreloadModel);
            }
        }
    g_preloadMs += WallMs() - t0;
}

// The F4 throw's launch: New Vegas's CreateProjectile (Projectile::Launch 0x009bca60, cdecl: projectile, shooter,
// target, weapon, position, yaw, pitch, node, aim target, aimed, special, yaw and pitch offsets, extra; the call
// TESObjectWEAP::Fire makes) with the grenade's own projectile (TESObjectWEAP +0x118) and the grenade as the weapon,
// from the left hand along the look; the grenade then leaves the inventory (TESObjectREFR::RemoveItem, vtable slot
// 0x5F). Fire itself isn't called: with the gun equipped it would take the shot from the gun's clip.
void* LaunchGrenade(void* p, void* gren)
{
    void* proj = gren ? *(void**)((char*)gren + 0x118) : nullptr;
    if (!p || !proj || ItemCount(p, gren) < 1)  // sold, dropped or thrown by something else since the button
        return nullptr;
    float pos[3] = {Pos(p)[0], Pos(p)[1], Pos(p)[2] + 100.f};
    if (cam::FindNodes(p) && cam::g_nodes.lhand)
        memcpy(pos, cam::WorldPos(cam::g_nodes.lhand), sizeof pos);
    void* r = ((void*(__cdecl*)(void*, void*, void*, void*, float, float, float, float, float, void*, int, int, int,
                                 float, float, void*))0x009bca60)(proj, p, nullptr, gren, pos[0], pos[1], pos[2],
                                                                  Rot(p)[2], Rot(p)[0], nullptr, 0, 0, 0, 0.f, 0.f,
                                                                  nullptr);
    ((void*(__thiscall*)(void*, void*, void*, UInt32, UInt32, UInt32, void*, UInt32, UInt32, UInt32, UInt32))(
        (*(void***)p)[0x5F]))(p, gren, nullptr, 1, 0, 0, nullptr, 0, 0, 1, 0);
    if (g_probe)
        fprintf(g_probe, "melee_ev\t%u\t%.1f\tfplaunch\t%.1f\t%08X\t%.1f\t%.1f\t%.1f\t%d\n", g_frame, NowMs(), 0.0,
                r ? FormID(r) : 0, pos[0], pos[1], pos[2], ItemCount(p, gren));
    return r;
}

// Actor's EquipObject (0x0088c830, thiscall: object, count, extra list, now, lock, sounds): the equip at once.
// Actor::EquipItem (0x0088c650) with the same arguments queues it through the process instead, which held the
// player's swap about 1 s (read 10 Dec)
inline void Equip(void* actor, void* form, void* xl)
{
    ((void(__thiscall*)(void*, void*, int, void*, bool, bool, bool))0x0088c830)(actor, form, 1, xl, true, false, false);
}
// The bash's hit. New Vegas's own melee swing (0x00899200) finds no target for the player with a gun in hand (its
// reach comes from the weapon, and its ray from the view missed a ganger 90 units ahead, read 10 Dec), so the bash
// asks the game's target finder directly with F4's reach and lands the hit as a melee swing does:
//   0x009a60e0  cdecl(actor, max distance): the nearest valid actor in the actor's attack cone within it
//   0x00899cb0  thiscall(target, bool, source projectile, attack type): the melee hit; hit data from the weapon in
//               hand, then Actor::HitMe (its call at 0x0089a738 is one of the probe's hitme sites)
inline void* BashTarget(void* actor, float reach)
{
    return ((void*(__cdecl*)(void*, float))0x009a60e0)(actor, reach);
}
inline void* MeleeHit(void* actor, float reach)
{
    void* target = BashTarget(actor, reach);
    if (target)
        ((void(__thiscall*)(void*, void*, bool, void*, UInt32))0x00899cb0)(actor, target, false, nullptr, 0);
    return target;
}

// AnimData's speed multipliers (both of the player's): +0x10C movement, +0x110 attack rate, +0x114 turbo, +0x118
// reload, +0x11C equip (read 10 Dec: all 1.0 at rest; the equip one is set at each equip by 0x008c1940 from the
// perk entry 0x26, Quick Draw's, and its setter 0x008c1aa0 writes +0x11C)
enum
{
    kAD_AttackRate = 0x110,
    kAD_Equip = 0x11C,
};
inline void SetAnimMult(void* p, UInt32 off, float v)
{
    for (void* a : {FirstPersonAnim(p), LogicAnim(p)})
        if (a)
            *(float*)((char*)a + off) = v;
}

// ---------------------------------------------------------------------------------------------------
// State

enum Phase
{
    kIdle,
    kBash,         // bashing: hit at bashHit, busy until bashLen
    kThrowEquip,   // the grenade is being equipped
    kThrowHold,    // the grenade is in hand and the key still down (F4 holds it until the release)
    kThrowAttack,  // the key is up: the attack goes in, the throw plays
    kThrowBack,    // the grenade is away: the gun is being equipped again
    kFpThrow,      // Fallout 4's own throw (fpanim.h's table): the gun stays in hand, the left hand throws
};
Phase g_phase = kIdle;
bool g_itemBusy = false;  // useitem.h: an item is being used
bool Busy() { return g_phase != kIdle; }
double g_t0 = 0;              // when the phase's action started (bash: the key's release; throw: fThrowDelay held)
double g_tUp = -1;            // a throw: the key's release (-1: still down); F4 times the throw from it
double g_keyDownMs = -1;      // the key's press (-1: up)
bool g_keyHeld = false, g_keyUsed = false;
void* g_gun = nullptr;        // the gun to equip again after a throw, and its extra list
void* g_gunXl = nullptr;
void* g_grenadeForm = nullptr;
UInt32 g_shotsAtThrow = 0;    // the core's count of the player's projectiles when the throw began
int g_attackPolls = 0;        // input polls left with the attack button put down
UInt32 g_pulse = 0;
float g_attackRate = 1.f;     // the throw's attack rate (AnimData +0x110) while it plays
float g_equipMult = 1.f;      // the equip speed's factor for the quick throw's equips (EquipSpeedHook)
bool g_hitDone = false;
float g_viewApplied[2] = {};  // the bash's view motion now added to the player's pitch and heading (radians)
// measured (the probe's `melee` rows, the test bus): when things happened, ms after g_t0
double g_tHit = -1, g_tRelease = -1, g_tReady = -1;
UInt32 g_bashes = 0, g_throws = 0, g_hits = 0;

inline double Since() { return NowMs() - g_t0; }
// a throw's time since the key's release (s; negative while it is down)
inline float SinceUp() { return g_tUp < 0 ? -1.f : (float)((NowMs() - g_tUp) / 1000.0); }

void Event(const char* what)
{
    if (g_probe)
        fprintf(g_probe, "melee_ev\t%u\t%.1f\t%s\t%.1f\t%08X\n", g_frame, NowMs(), what, Since(), WeaponInHand(Player()));
}

// Fallout 4's times for what is under way, from the gun's own clips when the converter's tables have them (fppose.h, fpanim.h)
float g_hitAt = 0.5f, g_relAt = 0.7f, g_freeAt = 1.38f;
void StartBash(void* p)
{
    g_phase = kBash;
    if (!fpp::Bash(g_hitAt, g_freeAt))
        g_hitAt = MES.bashHit, g_freeAt = MES.bashFree;
    g_t0 = NowMs();
    g_hitDone = false;
    g_tHit = g_tReady = -1;
    ++g_bashes;
    Event("bash");
}

// the gun the throw took away, if it is still carried (sold or dropped in the Pip-Boy meanwhile: nothing); the copy it was, if that
// is still there
void GunBack(void* p)
{
    void* e = FindEntry(p, g_gun);
    if (!e || EntryCount(e) < 1)
        return;
    bool there = false;
    for (ListNode* n = *(ListNode**)e; n; n = n->next)
        there = there || n->item == g_gunXl;
    Equip(p, g_gun, there ? g_gunXl : nullptr);
}

bool StartThrow(void* p)
{
    void* gun = WeaponFormInHand(p);
    void* gren = PickGrenade(p);
    if (!gren)
        return false;
    g_gun = gun;
    g_gunXl = WornExtra(p, gun);
    g_grenadeForm = gren;
    g_shotsAtThrow = g_shotCount;
    g_lastThrown = FormID(gren);
    // F4's own clip when the converter's table is installed: no equip, the gun stays in the right hand
    int wt = WeaponType(gun);
    int clip = wt >= 3 && wt <= 9 ? fpa::FindThrow(FormID(gun), wt, WeaponType(gren) != 10) : -1;
    if (clip >= 0)
    {
        g_phase = kFpThrow;
        g_relAt = fpa::ThrowRelease(clip, WeaponType(gren) != 10 ? MES.mineRelease : MES.throwRelease);
        g_freeAt = fpa::ThrowFree(clip, MES.throwFree);
        g_t0 = NowMs();
        g_tUp = -1;
        g_tRelease = g_tReady = -1;
        ++g_throws;
        fpa::ThrowHold(clip);
        Event("fpthrow");
        return true;
    }
    g_phase = kThrowEquip;
    g_t0 = NowMs();
    g_tUp = -1;
    g_tRelease = g_tReady = -1;
    g_attackPolls = 0;
    ++g_throws;
    g_attackRate = 1.f;
    g_equipMult = 1.09f / MES.equipFast;
    Equip(p, gren, nullptr);
    Event("throw");
    return true;
}

void EndAction()
{
    g_equipMult = 1.f;
    if (void* p = Player())
        SetAnimMult(p, kAD_AttackRate, 1.f);
    g_phase = kIdle;
    Event("end");
}

// Actor's equip speed update (0x008c1940, thiscall(actor); sets both of the player's AnimData +0x11C from 1.0 and the
// Quick Draw entry), called by the two equip paths at 0x0088cb71 and 0x0088dac2: after it, a quick throw's equips
// get their own speed (the grenade's: from New Vegas's 1.09 s to equipFast; the gun's: equipBack, to be back in the
// hand by F4's throwFree)
UInt32 g_equipSpeedNext[2] = {0x008c1940, 0x008c1940};
template <int K> void __fastcall EquipSpeedHook(void* actor, void* /*edx*/)
{
    ((void(__thiscall*)(void*))g_equipSpeedNext[K])(actor);
    if (actor == Player() && g_equipMult != 1.f && (g_phase == kThrowEquip || g_phase == kThrowBack))
        for (void* a : {FirstPersonAnim(actor), LogicAnim(actor)})
            if (a)
                *(float*)((char*)a + kAD_Equip) *= g_equipMult;
}

// The bash's damage: Fallout 4's, read from its code and checked in the running game (f4c, 10 Dec: F4Trace on
// CalcResistedPercentage's damage in). The gun bash is a melee hit with the gun as the weapon: HitData::
// InitializeHitData (0x140fbe300) takes CombatFormulas::CalcWeaponDamage (0x14065f030) with no ammo, so
// GetObjectBaseAndInstanceMagnitude (0x14034d070) gives a gun (type 9) its bash damage (InstanceData +0xE4: the
// record's "Damage - Secondary" with its mods) and CalcWeaponDamage multiplies it by 1 + MeleeDamage (AiFormulas::
// AVDeriveMeleeDamage: Strength x fAVDMeleeDamageMult, 0.1) x fDamageWeaponMult (1.0); then the attack data's
// fDamageMult (HumanRace "meleeAttackGun": 1.0). Measured: the 10mm (bash 9) 13.5 at Strength 5 and 18 at 10, the
// combat rifle (bash 8) 12 and 16. CombatFormulas::CalcBashDamage (0x14065fcf0; Actor::MeleeAttack 0x140e01410
// only queues the hit) is not on this path: F4 calls it only for an actor in its bashing state (a shield's or a weaponless bash); the
// gun bash never reached it in the trace. Here: the gun's bash damage is its F4 counterpart's (stagger.h's table, by
// the aim table's gun classes) x (1 + New Vegas's Strength x 0.1). What follows in New Vegas's hit (critical, DT,
// sneak, difficulty) is New Vegas's, as F4's own steps after it are F4's. APPROX(nv-bash-rest): F4's perk entry
// points on the hit (26 and 35) are not applied (New Vegas has no perk for a gun bash), and a gun not in the table
// keeps New Vegas's own hit damage.
const float kAVDMeleeDamageMult = 0.1f, kDamageWeaponMult = 1.0f, kGunBashDamageMult = 1.0f;
inline float F4BashDamage(void* actor, void* weap)
{
    float bash = stg::BashDamage(weap);
    if (bash < 0.f)
        return -1.f;
    return bash * kDamageWeaponMult * (1.f + mv::AV(actor, 5 /*Strength*/) * kAVDMeleeDamageMult) * kGunBashDamageMult;
}
bool g_inBash = false;                           // MeleeHit for the bash is running
float g_bashNV = -1.f, g_bashF4 = -1.f;          // the last bash's two damages (New Vegas's own, F4's)
UInt32 g_bashDamageNext = 0x004bdf00;
// InitHitData's call (0x009b532b) of the inventory entry's damage (0x004bdf00: thiscall(entry, actor values, mult,
// flag) -> float; the entry's form at +8): New Vegas's own value, or F4's during the bash
float __fastcall BashDamageHook(void* entry, void* /*edx*/, void* avOwner, float mult, int flag)
{
    float nv = ((float(__thiscall*)(void*, void*, float, int))g_bashDamageNext)(entry, avOwner, mult, flag);
    if (!g_inBash)
        return nv;
    void* weap = entry ? *(void**)((char*)entry + 8) : nullptr;
    g_bashNV = nv;
    g_bashF4 = F4BashDamage(Player(), weap);
    return MES.f4BashDamage && g_bashF4 >= 0.f ? g_bashF4 : nv;
}

// once, at plugin load: hooks (HookCall); false if one failed
bool Install()
{
    LoadSettings();
    bool a = HookCall(0x0088cb71, 0x008c1940, (void*)&EquipSpeedHook<0>, &g_equipSpeedNext[0]);
    bool b = HookCall(0x0088dac2, 0x008c1940, (void*)&EquipSpeedHook<1>, &g_equipSpeedNext[1]);
    bool c = HookCall(0x009b532b, 0x004bdf00, (void*)&BashDamageHook, &g_bashDamageNext);
    return a && b && c;
}

// The bash's view motion: F4's, measured in the running game (move/RESULTS.md 2c: the camera root against the look,
// from the key's release): up 0.7 deg and right 1 deg by 0.33 s (the wind-up), down 2.7 and left 1.3 just after the
// hit (0.53 s), up 0.8 past rest at 0.83 s, still by 1.1 s. Eased between those points; added to the player's pitch
// (+ down) and heading (+ right) as a change each frame, so the mouse and the recoil spring keep adding on top. (In
// F4 the camera moves and the aim doesn't; here both do, while the gun can't fire anyway.)
void BashView(float t, float& pitch, float& yaw)
{
    static const float k[][3] = {{0.f, 0.f, 0.f}, {0.33f, -0.7f, 1.f}, {0.53f, 2.7f, -1.3f}, {0.83f, -0.8f, 0.f},
                                 {1.1f, 0.f, 0.f}};
    pitch = yaw = 0.f;
    if (t <= 0.f || t >= 1.1f)
        return;
    int i = 0;
    while (t > k[i + 1][0])
        ++i;
    float u = (t - k[i][0]) / (k[i + 1][0] - k[i][0]);
    u = u * u * (3.f - 2.f * u);
    float d = MES.bashView * 0.017453293f;
    pitch = d * (k[i][1] + (k[i + 1][1] - k[i][1]) * u);
    yaw = d * (k[i][2] + (k[i + 1][2] - k[i][2]) * u);
}

// once a frame, main thread, in the world
UInt32 g_lastWeap = 0;
int g_lastGroups[8] = {};
void Frame(void* p)
{
    if (!p)
        return;
    if (MES.preloadThrown)
        PreloadThrown(p);
    void* ad = FirstPersonAnim(p);
    // the probe's `melee` row: the weapon in hand and the first-person groups, when one changed
    if (g_probe)
    {
        UInt32 w = WeaponInHand(p);
        int g[8];
        bool changed = w != g_lastWeap;
        for (int i = 0; i < 8; ++i)
        {
            g[i] = SlotGroup(ad, i);
            changed |= g[i] != g_lastGroups[i];
            g_lastGroups[i] = g[i];
        }
        g_lastWeap = w;
        if (changed)
            fprintf(g_probe, "melee\t%u\t%.1f\t%08X\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\n", g_frame, NowMs(), w, g[0],
                    g[1], g[2], g[3], g[4], g[5], g[6], g[7], (int)g_phase);
    }
    // the bash's view motion follows its curve; anything else takes what it added back out
    float vp = 0.f, vy = 0.f;
    if (g_phase == kBash && !(fpp::Bashing() && fpp::ViewOn()))  // Fallout 4's clip turns the view itself
        BashView((float)(Since() / 1000.0), vp, vy);
    if (vp != g_viewApplied[0] || vy != g_viewApplied[1])
    {
        Rot(p)[0] += vp - g_viewApplied[0];
        Rot(p)[2] += vy - g_viewApplied[1];
        g_viewApplied[0] = vp;
        g_viewApplied[1] = vy;
    }
    if (g_phase == kIdle)
        return;
    if (g_probe)
        for (void* a : {ad, LogicAnim(p)})
        {
            char* s = (char*)SlotSeq(a, 4);
            if (s)
                fprintf(g_probe, "mseq\t%u\t%.1f\t%p\t%d\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%d\n", g_frame,
                        NowMs(), s, SlotGroup(a, 4), *(float*)(s + 0x28), *(float*)(s + 0x34), *(float*)(s + 0x38),
                        *(float*)(s + 0x3C), *(float*)(s + 0x48), *(float*)(s + 0x4C), *(float*)(s + 0x50),
                        *(float*)(s + 0x1C), *(int*)(s + 0x44));
        }
    float t = (float)(Since() / 1000.0);
    int g4 = SlotGroup(ad, 4);
    switch (g_phase)
    {
    case kBash:
        if (!g_hitDone && t >= g_hitAt)
        {
            g_hitDone = true;
            g_tHit = Since();
            g_bashNV = g_bashF4 = -1.f;
            g_inBash = true;
            void* who = MeleeHit(p, MES.bashReach);  // the damage: F4's gun bash (BashDamageHook)
            g_inBash = false;
            Event("bash_hit");
            if (g_probe)
                fprintf(g_probe, "melee_ev\t%u\t%.1f\tbash_target\t%.1f\t%08X\t%.3f\t%.3f\t%.0f\t%d\n", g_frame,
                        NowMs(), Since(), who ? FormID(who) : 0, g_bashNV, g_bashF4, mv::AV(p, 5),
                        (int)MES.f4BashDamage);
        }
        if (t >= g_freeAt)
        {
            g_tReady = Since();
            EndAction();
        }
        break;
    case kThrowEquip:
        // the grenade's equip, sped up to equipFast; once it rests in the hand (its Aim group) it waits for the key
        if (WeaponFormInHand(p) == g_grenadeForm && (g4 & 0xFF) == kGroup_Aim &&
            (SlotGroup(LogicAnim(p), 4) & 0xFF) == kGroup_Aim)
        {
            g_phase = kThrowHold;
            g_equipMult = 1.f;
            Event("grenade_ready");
        }
        else if (t > 3.f)
        {
            Event("equip_timeout");
            g_phase = kThrowBack;  // (first: EquipObject runs the equip, and EquipSpeedHook, at once)
            GunBack(p);
        }
        break;
    case kThrowHold:
        // F4 keeps the grenade in hand while the key is down; at its release the attack goes in
        if (g_tUp >= 0)
        {
            g_phase = kThrowAttack;
            g_attackPolls = 2;
            Event("attack");
        }
        break;
    case kThrowAttack:
        // the attack button stays down until the throw starts
        if (!IsThrowGroup(SlotGroup(LogicAnim(p), 4)) && g_tRelease < 0 && g_attackPolls == 0 && ++g_pulse % 2 == 0)
            g_attackPolls = 2;
        // the throw's speed, every frame: the clip left to its release (the group's key 2: the 1st-person throw's keys
        // are 0, 0.567, 0.867 release, 1.533, 1.700, read 10 Dec) over the time left to F4's release (0.7 s after the
        // key's release; a mine's 0.5 s: PlaceMine's keys are 0, 0.8 release, 1.3, 2.0), through AnimData's attack
        // rate
        if (g_tRelease < 0)
        {
            void* la = LogicAnim(p);
            char* seq = (char*)SlotSeq(la, 4);
            if (seq && IsThrowGroup(SlotGroup(la, 4)))
            {
                bool mine = (SlotGroup(la, 4) & 0xFF) == 0x66;
                float rel = GroupKey(SeqGroup(seq), mine ? 1 : 2);
                if (rel <= 0.f)
                    rel = mine ? 0.8f : 0.867f;
                if (g_attackRate == 1.f)
                {
                    if (g_probe)
                    {
                        void* grp = SeqGroup(seq);
                        fprintf(g_probe, "melee_ev\t%u\t%.1f\tthrow_anim\t%.1f\t%.3f", g_frame, NowMs(), Since(), rel);
                        for (UInt32 k = 0; grp && k < *(UInt32*)((char*)grp + 0x14) && k < 12; ++k)
                            fprintf(g_probe, "\t%.3f", GroupKey(grp, k));
                        fprintf(g_probe, "\n");
                    }
                }
                // (aimed 40 ms early: the launch lands that much after the key, the clip's blend-in and a frame)
                float want = mine ? MES.mineRelease : MES.throwRelease;
                float left = want - 0.04f - SinceUp();
                float r = (rel - *(float*)(seq + 0x34)) / (left > 0.05f ? left : 0.05f);
                g_attackRate = r < 1.01f ? 1.01f : r > 6.f ? 6.f : r;
                SetAnimMult(p, kAD_AttackRate, g_attackRate);
            }
        }
        if (g_shotCount != g_shotsAtThrow)
        {
            g_tRelease = Since();
            Event("released");
            // the gun comes back, its equip sped up, and is held busy until F4's throwFree
            SetAnimMult(p, kAD_AttackRate, 1.f);
            g_equipMult = MES.equipBack;
            g_phase = kThrowBack;  // (first: EquipObject runs the equip, and EquipSpeedHook, at once)
            GunBack(p);
        }
        else if (SinceUp() > 3.f)
        {
            Event("throw_timeout");
            g_phase = kThrowBack;  // (first: EquipObject runs the equip, and EquipSpeedHook, at once)
            GunBack(p);
        }
        break;
    case kFpThrow:
        // F4's clip holds its first pose while the key is down; from the release the grenade leaves at F4's time and
        // the gun is free again at throwFree
        if (g_tUp >= 0)
        {
            if (g_tRelease < 0 && SinceUp() >= g_relAt)
            {
                g_tRelease = Since();
                LaunchGrenade(p, g_grenadeForm);
                Event("released");
            }
            if (SinceUp() >= g_freeAt)
            {
                g_tReady = Since();
                EndAction();
            }
        }
        if (WeaponFormInHand(p) != g_gun || *(UInt8*)((char*)p + 0x64C) != 0)
        {
            fpa::ThrowStop();
            Event("fpthrow_cut");
            EndAction();
        }
        break;
    case kThrowBack:
        if (WeaponFormInHand(p) == g_gun && (g4 & 0xFF) == kGroup_Aim && SinceUp() >= MES.throwFree)
        {
            g_tReady = Since();
            EndAction();
        }
        else if (SinceUp() > 6.f || t > 12.f)
        {
            Event("back_timeout");
            EndAction();
        }
        break;
    default:
        break;
    }
}

// false: another program's window is in front
bool InFront()
{
    DWORD pid = 0;
    HWND w = GetForegroundWindow();
    return !w || !GetWindowThreadProcessId(w, &pid) || pid == GetCurrentProcessId();
}

// every input poll, after the game's (PollHook): the key (taken away from New Vegas), the attack button held off
// while busy, the throw's attack put in
void OnPoll(void* input)
{
    if (!input)
        return;
    // only while the player can fight: in a menu or a text field the key and the mouse button stay the game's
    if (!life::CanAct(life::kMove | life::kFight))
        return;
    bool down = false;
    if (MES.enabled && MES.key > 0 && MES.key < 256)
    {
        down = (KeyStates(input)[MES.key] & 0x80) != 0;
        KeyStates(input)[MES.key] = 0;
    }
    void* p = Player();
    double now = NowMs();
    if (down && !g_keyHeld)
    {
        g_keyDownMs = now;
        g_keyUsed = false;
    }
    if (down && (KeyStates(input)[0x0F] & 0x80 || !InFront()))  // Alt+Tab: leaving the game is no bash and no throw
        g_keyUsed = true;
    void* weap = p ? WeaponFormInHand(p) : nullptr;
    bool ready = p && g_phase == kIdle && IsGun(weap) && !g_itemBusy;
    // F4 (MeleeThrowHandler::HandleEvent 0x140f498d0): with the gun put away the bash key draws it. New Vegas draws on the attack
    // button's press
    auto bash = [&] {
        if (WeaponDrawnNC(p))
            StartBash(p);
        else
            g_attackPolls = 2;
    };
    // held past F4's fThrowDelay: the quick throw (no grenade: the bash)
    if (down && !g_keyUsed && now - g_keyDownMs >= MES.throwDelay * 1000.0)
    {
        g_keyUsed = true;
        if (ready && !(MES.quickThrow && StartThrow(p)) && MES.bash)
            bash();
    }
    // a throw's key comes up: F4 throws on the release
    if (!down && g_keyHeld && g_tUp < 0 && (g_phase == kThrowEquip || g_phase == kThrowHold || g_phase == kFpThrow))
    {
        g_tUp = now;
        if (g_phase == kFpThrow)
            fpa::ThrowPlay(g_relAt);
        Event("key_up");
    }
    // a tap: the bash on release
    if (!down && g_keyHeld && !g_keyUsed)
    {
        g_keyUsed = true;
        if (ready && MES.bash)
            bash();
    }
    g_keyHeld = down;
    // busy: the gun doesn't fire (the attack button is up for the game) unless the throw puts its attack in
    if (g_phase != kIdle)
        MouseButtons(input)[0] = 0;
    if (g_attackPolls > 0)
    {
        MouseButtons(input)[0] = 0x80;
        --g_attackPolls;
    }
}

#ifdef NC_TESTBUS
// test bus: "nc melee ..." (t[0] == "nc"); 1 if handled
//   nc melee [on|off]            the switch, and the state
//   nc melee bash | throw        start one now (as the key would)
//   nc melee f4bash on|off       the bash's damage: F4's gun bash, or New Vegas's gun hit (the stand-in)
//   nc melee fire FORMID         TESObjectWEAP::Fire (0x00523150) of that weapon from the player (a test)
//   nc melee inv                 the player's thrown weapons and counts, the gun's worn extra list
int Verb(const std::vector<std::string>& t)
{
    if (t[1] != "melee")
        return 0;
    void* p = Player();
    if (t.size() >= 3 && t[2] == "bash")
    {
        if (p && g_phase == kIdle)
            StartBash(p);
    }
    else if (t.size() >= 3 && t[2] == "preload")  // nc melee preload: the thrown models loaded so far
        modlab::Out("melee preload %s: %u forms, %u models kept, %.0f ms", MES.preloadThrown ? "on" : "off",
                    (unsigned)g_preloaded.size(), g_preloadCount, g_preloadMs);
    else if (t.size() >= 3 && t[2] == "throw")
    {
        if (p && g_phase == kIdle && !StartThrow(p))
            modlab::Out("melee throw: no grenade");
        else
        {
            g_tUp = NowMs();  // as a key released at once
            if (g_phase == kFpThrow)
                fpa::ThrowPlay(g_relAt);
        }
    }
    else if (t.size() >= 4 && t[2] == "ai")
    {
        // nc melee ai SEL: one line of the actor's AI: position, package (form, type), the combat controller's
        // (Actor vfunc +0x428) action and movement procedures (+0x84, +0x88) by RTTI class, the weapon in hand
        void* a = modlab::Target(t[3]);
        if (!a)
        {
            modlab::Out("ai %s: no such actor", t[3].c_str());
            return 1;
        }
        auto cls = [](void* o) -> std::string {
            if (!o || IsBadReadPtr(o, 4))
                return "-";
            UInt32* vt = *(UInt32**)o;
            if (IsBadReadPtr(vt - 1, 4))
                return "?";
            char* col = (char*)vt[-1];
            char* td = !IsBadReadPtr(col + 0x0C, 4) ? *(char**)(col + 0x0C) : nullptr;
            if (!td || IsBadReadPtr(td + 8, 8))
                return "?";
            std::string n = td + 8;  // ".?AVName@@"
            if (n.size() > 6)
                n = n.substr(4, n.size() - 6);
            return n;
        };
        void* proc = *(void**)((char*)a + 0x68);
        void* pk = proc ? ((void*(__thiscall*)(void*))(*(UInt32**)proc)[0x22C / 4])(proc) : nullptr;
        void* cc = ((void*(__thiscall*)(void*))(*(UInt32**)a)[0x428 / 4])(a);
        float* pos = (float*)((char*)a + 0x30);
        modlab::Out("AI %s %.1f %.1f %.1f pkg %08X type %d action %s move %s weapon %08X", t[3].c_str(), pos[0], pos[1],
                    pos[2], pk ? FormID(pk) : 0, pk ? *(signed char*)((char*)pk + 0x20) : -1,
                    cc ? cls(*(void**)((char*)cc + 0x84)).c_str() : "nocc", cc ? cls(*(void**)((char*)cc + 0x88)).c_str() : "nocc",
                    WeaponInHand(a));
        return 1;
    }
    else if (t.size() >= 4 && t[2] == "disarm")
    {
        // nc melee disarm SEL: Actor::HitMe's disarm (0x0089f580, thiscall(actor); called from HitMe on a crippling
        // or forced arm hit): the weapon in hand drops to the ground at the hand (disarm bug, 11 Dec)
        void* a = modlab::Target(t[3]);
        UInt32 w = a ? WeaponInHand(a) : 0;
        if (a)
            ((void(__thiscall*)(void*))0x0089f580)(a);
        modlab::Out("melee disarm %s: %s, weapon %08X -> %08X", t[3].c_str(), a ? "done" : "no such actor", w,
                    a ? WeaponInHand(a) : 0);
        return 1;
    }
    else if (t.size() >= 4 && t[2] == "fire")
    {
        void* w = LookupForm(strtoul(t[3].c_str(), 0, 16));
        if (w && p)
            ((void(__thiscall*)(void*, void*))0x00523150)(w, p);
    }
    else if (t.size() >= 3 && t[2] == "ad")
    {
        // nc melee ad [FROM TO]: both AnimDatas' floats (finding fields)
        UInt32 from = t.size() > 4 ? strtoul(t[3].c_str(), 0, 16) : 0x100, to = t.size() > 4 ? strtoul(t[4].c_str(), 0, 16) : 0x140;
        for (void* a : {FirstPersonAnim(p), LogicAnim(p)})
        {
            std::string o;
            char b[48];
            for (UInt32 off = from; a && off < to; off += 4)
            {
                snprintf(b, sizeof b, "%X=%.4g/%08X ", off, *(float*)((char*)a + off), *(UInt32*)((char*)a + off));
                o += b;
            }
            modlab::Out("ad %p: %s", a, o.c_str());
        }
        return 1;
    }
    else if (t.size() >= 5 && t[2] == "adset")
    {
        // nc melee adset OFF VALUE: a float in both AnimDatas
        for (void* a : {FirstPersonAnim(p), LogicAnim(p)})
            if (a)
                *(float*)((char*)a + strtoul(t[3].c_str(), 0, 16)) = (float)atof(t[4].c_str());
        modlab::Out("adset %s = %s", t[3].c_str(), t[4].c_str());
        return 1;
    }
    else if (t.size() >= 3 && t[2] == "inv")
    {
        std::string o;
        char b[64];
        for (ListNode* n = InventoryEntries(p); n; n = n->next)
            if (n->item && FormType(EntryForm(n->item)) == kFormType_Weapon)
            {
                snprintf(b, sizeof b, "%08X:t%d:x%d ", FormID(EntryForm(n->item)), WeaponType(EntryForm(n->item)),
                         EntryCount(n->item));
                o += b;
            }
        void* g = PickGrenade(p);
        modlab::Out("melee inv: %s; pick %08X; worn extra of the gun %p", o.c_str(), g ? FormID(g) : 0,
                    WornExtra(p, WeaponFormInHand(p)));
        return 1;
    }
    else if (t.size() >= 4 && t[2] == "f4bash")
        MES.f4BashDamage = t[3] == "on";
    else if (t.size() >= 3 && (t[2] == "on" || t[2] == "off"))
        MES.enabled = t[2] == "on";
    void* ad = FirstPersonAnim(p);
    void* gun = WeaponFormInHand(p);
    modlab::Out("melee bash damage: %s; gun's F4 bash %.1f, Strength %.0f -> F4 %.3f; last bash New Vegas %.3f F4 %.3f",
                MES.f4BashDamage ? "F4" : "New Vegas", stg::BashDamage(gun), mv::AV(p, 5), F4BashDamage(p, gun),
                g_bashNV, g_bashF4);
    modlab::Out("melee %s: phase %d, weapon %08X (type %d), groups %d %d %d %d %d %d %d %d; bashes %u throws %u; last "
                "hit %.0f release %.0f ready %.0f ms",
                MES.enabled ? "on" : "off", (int)g_phase, WeaponInHand(p), WeaponType(WeaponFormInHand(p)),
                SlotGroup(ad, 0), SlotGroup(ad, 1), SlotGroup(ad, 2), SlotGroup(ad, 3), SlotGroup(ad, 4),
                SlotGroup(ad, 5), SlotGroup(ad, 6), SlotGroup(ad, 7), g_bashes, g_throws, g_tHit, g_tRelease, g_tReady);
    return 1;
}
// test bus values ("get player PROP"); true if handled
bool Value(void* actor, const std::string& prop, float& v)
{
    if (prop == "weapon")
        v = (float)WeaponInHand(actor);
    else if (prop == "pkg" || prop == "pkgtype")
    {
        // the actor's current AI package (its process's vfunc +0x22C, GetCurrentPackage) and the package's type (TESPackage +0x20)
        void* proc = actor ? *(void**)((char*)actor + 0x68) : nullptr;
        void* pk = proc ? ((void*(__thiscall*)(void*))(*(UInt32**)proc)[0x22C / 4])(proc) : nullptr;
        v = !pk ? -1.f : prop == "pkg" ? (float)(FormID(pk) & 0xFFFFFF) : (float)*(signed char*)((char*)pk + 0x20);
    }
    else if (prop == "meleephase")
        v = (float)g_phase;
    else if (prop == "bashhit")
        v = (float)g_tHit;
    else if (prop == "throwrelease")
        v = (float)g_tRelease;
    else if (prop == "meleeready")
        v = (float)g_tReady;
    else
        return false;
    return true;
}
#endif
}  // namespace melee
