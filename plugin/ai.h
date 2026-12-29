// ai.h: Fallout 4's combat trees on New Vegas people with guns (25 Dec 2026; v2/design/ENEMY_BEHAVIOUR.md 7, v2/PLAN.md C2, C6, C8).
//
// What decides: core/f4_tree.h (F4's runner), core/f4_trees.h (its trees), core/f4_combat.h (its formulas). What acts: New Vegas's own
// move and attack procedures. Everything here runs on the main thread, once a frame, before the AI threads start; so line tests, the
// navmesh and kNVSE are safe to use. On the AI thread there are two hooks, both only for a fighter we own:
//   A 0x0097DFA0  the planner (0x00994BD0): no plan
//   C 0x0097E06B  what New Vegas does without one, dropping both procedures (0x00980250): only the first time
// Give a fighter back and New Vegas plans again on its next update.
//
// The gun: New Vegas's ranged attack procedure (0x009D0A30) aims, watches for friends in the line and pulls the trigger. We hold its shot
// timer (+0x38) shut and open it for one round, or for one burst of F4's length (+0x28), when F4's node says fire.
#pragma once
#include "core/f4_trees.h"
#include "core/f4_combat.h"
#include "core/f4_styles.h"
#include "navwalk.h"
#include "aicover.h"

namespace cq
{
struct Closer;
}
namespace ai
{
bool g_on = false;       // [AI] bF4Behaviour
bool g_test = false;     // nc ai only: fighters named by hand
UInt32 g_took = 0, g_gave = 0, g_shots = 0, g_plans = 0;
bool g_oldGun = false;
UInt32 g_gunGone = 0;  // times a fighter's gun procedure was already freed when we meant to write to it

// ---- New Vegas's side ------------------------------------------------------------------------------------------------------------
inline float Clock() { return *(float*)0x011F1BF0; }  // what its combat timers read (0x00435DD0)
struct NvTimer
{
    float start, length;
};
inline void SetNv(void* p, int off, float s) { *(NvTimer*)((char*)p + off) = {Clock(), s}; }
inline void ClearNv(void* p, int off) { *(NvTimer*)((char*)p + off) = {0.f, 0.f}; }
template <class T> inline T& At(void* p, int off) { return *(T*)((char*)p + off); }
inline void* ControllerOf(void* a) { return ((void*(__thiscall*)(void*))(*(UInt32**)a)[0x428 / 4])(a); }
struct Spot
{
    float x, y, z;
    void* space;  // the cell or worldspace, as New Vegas's own locations carry it
};
inline float* LastKnown(void* ctl) { return &At<float>(At<void*>(ctl, 0x9C), 0x84); }  // combat state: where the target was last

enum { kMoveProc = 0x88, kGunProc = 0x84 };
void PutOn(void* ctl, int slot, void* p) { ((void(__thiscall*)(void*, void*))(slot == kMoveProc ? 0x009801b0 : 0x00980110))(ctl, p); }
void* NewWalk(const Spot& to)  // mode 12: a plain walk to the very point
{
    struct Order  // 0x0097EE20
    {
        Spot at;
        void* ref;    // a target to follow
        int n;
        float f;
        UInt32 bits;  // 2: the radius the other way round
    } o = {to, nullptr, -1, 0.f, 0};
    void* p = ((void*(__cdecl*)(UInt32))0x00401000)(0x7C);
    return ((void*(__thiscall*)(void*, const Order*, float, UInt32))0x009d69f0)(p, &o, 0.f, 12);
}
void* NewGun()
{
    void* p = ((void*(__cdecl*)(UInt32))0x00401000)(0x48);
    return ((void*(__thiscall*)(void*))0x009d0890)(p);
}
enum Pace { kWalk = 0, kRun = 3, kSneak = 2 };

// a ray: how far along it is clear (1: all the way), past `self`'s own body; layer 6 projectiles, 0x25 New Vegas's crosshair ray
float Clear(void* self, const float* a, const float* b, UInt32 layer, Met* met)
{
    void* tes = *(void**)0x011DEA10;
    if (!tes)
        return 1.f;
    char raw[0xC0 + 32 + 15] = {};
    char* pick = (char*)(((uintptr_t)raw + 15) & ~(uintptr_t)15);  // MinGW forgets alignas on the stack
    float* pts = (float*)(pick + 0xC0);
    for (int i = 0; i < 3; ++i)
        pts[i] = a[i], pts[4 + i] = b[i];
    ((void(__thiscall*)(void*))0x004a3c20)(pick);
    UInt32 own = 0;
    ((UInt32*(__thiscall*)(void*, UInt32*))0x00931ed0)(self, &own);
    At<UInt32>(pick, 0x24) = (own & 0xFFFF0000u) | layer;  // our own group: the ray passes through our body
    ((void(__thiscall*)(void*, const float*))0x004a3da0)(pick, pts);
    ((void(__thiscall*)(void*, const float*))0x004a3eb0)(pick, pts + 4);
    void* node = ((void*(__thiscall*)(void*, void*))0x00458420)(tes, pick);
    float f = At<float>(pick, 0x40);
    if (met)
        *met = {node, node ? ((void*(__cdecl*)(void*))0x0056f930)(node) : nullptr, At<float>(pick, 0x38)};
    return At<void*>(pick, 0x80) && f >= 0.f && f <= 1.f ? f : 1.f;
}
float Clear(void* self, const float* a, const float* b, UInt32 layer) { return Clear(self, a, b, layer, nullptr); }
// nothing between them but the target himself: his layer counts as clear when the ray gets within a body of the point
bool Sees(void* self, const float* a, const float* b)
{
    float d = sqrtf((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1]) + (b[2] - a[2]) * (b[2] - a[2]));
    return Clear(self, a, b) * d > d - 40.f;
}

// ---- one fighter -----------------------------------------------------------------------------------------------------------------
#include "aistyle.h"  // who gets which of Fallout 4's combat styles
f4::CombatFormulas g_f(RandRange);
struct Tick
{
    float start = -FLT_MAX, length = -1.f;
    void Set(float s) { start = Clock(), length = s; }
    void Clear() { length = -1.f; }
    bool On() const { return length >= 0.f; }
    bool Over() const { return !On() || Clock() - start >= length; }
    float Since() const { return Clock() - start; }
};
inline float Dist(const float* a, const float* b)
{
    float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return sqrtf(x * x + y * y + z * z);
}

std::map<std::string, UInt32> g_missing;
#ifdef NC_TESTBUS
bool g_wishSide = false;  // nc ai wish side: over a low wall, the other hand every time it is asked
bool g_wishPair = false;  // nc ai wish pair: whoever is in cover with a mate near rushes with him, from anywhere (group_lab.py)
#else
const bool g_wishPair = false, g_wishSide = false;
#endif
bool Busy(void* a)  // in a stagger or a flinch (hitreact.h)
{
    auto it = hr::g_busyUntil.find(a);
    return it != hr::g_busyUntil.end() && NowMs() < it->second;
}

struct Threat
{
    enum Kind { kFire, kProjectile, kBlast, kSwing } kind;
    UInt32 key, owner;         // the reference it goes by; who did it
    float at[3], way[3];       // where; which way (a unit vector)
    float speed, radius, damage, length;
    float start, end;
    bool still;                // F4's flag 1: a line of fire, no time to outrun
};
struct Fight : f4::Mind, f4::Host
{
    void* a;
    UInt32 id;
    void* ctl;
    float born = Clock();
    bool ready = false;    // hook C has run: both slots are ours
    f4::Controller trees;
    // the target as he stands this frame
    void* target = nullptr;
    float to[3], dist = 0.f;     // where he is, or was last; how far
    bool seen = false;           // in view now (New Vegas noticed him and a line to him is clear)
    float seenAt = -FLT_MAX, hiddenAt = -FLT_MAX;  // last in view; last out of it
    Tick look;
    // the gun
    void* gunProc = nullptr, *weapon = nullptr;
    int clip = 0;                // the most rounds seen in it
    bool open = false;           // the trigger is ours to pull now
    volatile LONG fired = 0;     // rounds launched (any thread)
    LONG firedSeen = 0;
    float burst = 0.f;           // seconds this burst is to last
    float lastShot = -FLT_MAX;
    Tick gunRetry;
    f4::Fighter me;
    f4::Gun gun;
    f4::Reach reach;
    // moving
    void* walk = nullptr;
    int pace = kRun;
    bool paced = false;
    int walkState = 0;           // 0 none, 1 going, 2 there, 3 failed
    Tick moveDelay, crouchDelay, strafeDelay, adjustDelay;
    float lateralFailed = -FLT_MAX;
    bool sneaking = false;
    // cover (aiuse.h)
    aicover::Spot cov, going;    // the place he holds, the one he runs to
    bool hasCov = false, isGoing = false;
    float covAt = -FLT_MAX, covAttacked = -FLT_MAX;  // taken; last fought from
    int covFailed = 0;           // attacks from it without a shot, in a row
    bool covExposed = false, covThreat = false;      // the target is past the edge; aims at where the gun comes out
    Tick covDelay, covCheck;
    std::string covGrip;
    bool covClips = false, covOver = false, covLeft = false;
    bool blindSoon = false;
    // being hit (OnHit, main thread)
    float hitAt = -FLT_MAX, hurt = 0.f, health = 0.f;
    // what is coming at him (aithreat.h)
    std::vector<Threat> ahead;   // struck within the second, the worst first
    Threat danger;               // the one the tree deals with
    bool hasDanger = false, swinging = false;
    float threatScore = 0.f, fledAt = -FLT_MAX;
    Tick threatLook;
    float was[2] = {0.f, 0.f}, lastFrame = 0.f, vel[2] = {0.f, 0.f}, walkTo[3];
    // the others (aigroup.h)
    std::shared_ptr<struct Support> supports, covered;  // the covering fire he gives, the one he gets
    struct Supporter* supporter = nullptr;               // his leaf that can be asked for it
    struct Beside
    {
        UInt32 leader = 0;
        float until = -FLT_MAX;
        bool over = true;
    } beside;  // asked to run with someone
    void* Group() const;
    bool AskSupport(const float* dest, bool ask);
    bool SupportReady() const;
    void GroupFrame();
    float Visible() const;
    // grenades (aithrow.h)
    std::map<unsigned, int> slots;
    float lastThrow = -FLT_MAX, began = Clock();
    bool throwing = false;
    int leaf = -1;               // for the log
    char did[64] = "";

    Fight(void* a, void* ctl) : a(a), id(FormID(a)), ctl(ctl), trees(f4::kTrees, *this, 2)
    {
        to[0] = to[1] = to[2] = 0.f;
        me = {StyleOf(a), 1.f, FLT_MAX, 0.f, 0, false, false};
        memset(&gun, 0, sizeof gun);
        memset(&reach, 0, sizeof reach);
    }
    virtual ~Fight();
    // what one who fights close does otherwise (aiclose.h)
    virtual cq::Closer* Close_() { return nullptr; }
    virtual bool Fits();
    virtual bool Wanted();
    virtual void Hands() { WatchGun(); }
    virtual bool EvadeEnds(bool /*right*/, float* /*at*/, float& /*secs*/) { return false; }  // a clip for it: where it leads
    virtual void EvadePlay(bool /*right*/) {}
    virtual const char* StyleText() const;

    void Note(const char* what)
    {
        if (g_probe && strcmp(did, what))
            fprintf(g_probe, "ai\t%u\t%.1f\t%08X\t%s\t%.0f\t%d\t%.1f\t%.1f\n", g_frame, NowMs(), id, what, dist, seen, Pos(a)[0], Pos(a)[1]);
        snprintf(did, sizeof did, "%s", what);
    }
    virtual float Radius() const { return 21.f; }  // APPROX(ai-radius): the person's own collision radius
    float eye = 0.f;  // how high its eyes are, not a person
    void Eyes(float* o, void* who, const float* at) const
    {
        memcpy(o, at, 12);
        o[2] += eye > 0.f && who == a ? eye : Sneaking(who) ? 70.f : 110.f;  // APPROX(ai-eyes): F4 asks the weapon's height for the stance
    }

    // ---- moving
    void Go(const float* p, int how)
    {
        if (StanceIsCover())  // out of the cover pose before he can walk: F4 drops the stance and lets the path go on (0x1410e30d0, 0x14089ed60)
            LeavePlace();
        Stop();
        Spot s = {0, 0, 0, nullptr};
        ((void*(__thiscall*)(void*, Spot*))0x00575650)(a, &s);  // his own place, for its cell (the last-known one has none)
        s.x = p[0], s.y = p[1], s.z = p[2];
        if (!s.space)
        {
            walkState = 3;
            return;
        }
        walk = NewWalk(s);
        PutOn(ctl, kMoveProc, walk);
        memcpy(walkTo, p, 12);
        pace = how;
        paced = false;
        walkState = 1;
    }
    void Stop()
    {
        if (ctl && At<void*>(ctl, kMoveProc))
            PutOn(ctl, kMoveProc, nullptr);
        walk = nullptr;
        walkState = 0;
    }
    void WatchWalk()
    {
        if (!walk)
            return;
        void* p = At<void*>(ctl, kMoveProc);
        if (p != walk || At<UInt8>(p, 8))
        {
            // finished with a reason: failed; without: there
            walkState = p == walk && At<const char*>(p, 0xC) ? 3 : 2;
            if (p == walk)
                PutOn(ctl, kMoveProc, nullptr);
            walk = nullptr;
        }
        else if (!paced && At<int>(p, 0x10))
        {
            paced = true;  // it asks for a run when it starts
            if (pace != kRun)
                ((void(__thiscall*)(void*, UInt32))0x00981570)(ctl, pace);
        }
    }
    void Sneak(bool on)
    {
        if (sneaking == on)
            return;
        sneaking = on;
        if (ctl)
            At<UInt8>(ctl, 0xC7) = on;  // the controller's own "stay down"
    }

    // ---- shooting
    // Is our gun procedure still there to write to? New Vegas frees it whenever it drops the slot (combat over, he is disabled, the gun is
    // away), between two of our frames. Handing him back runs Hold() on the way out: it wrote its timer into freed memory, by then a
    // texture's (+0x3C, 1e6), and the next load died freeing that texture (26 Dec 2026, the play copy)
    bool Gun()
    {
        void* p = gunProc && ctl ? At<void*>(ctl, kGunProc) : nullptr;
        if (p && p == gunProc && At<UInt32>(p, 0) == 0x01090ED4)  // CombatProcedureAttackRanged
            return true;
        if (gunProc && ctl)
        {
            ++g_gunGone;
#ifdef NC_TESTBUS
            if (g_oldGun)  // nc ai oldgun: write to it all the same, as before the fix
                return true;
#endif
        }
        gunProc = nullptr;
        return false;
    }
    void Hold()
    {
        open = false;
        if (!Gun())
            return;
        SetNv(gunProc, 0x38, 1e6f);
        if (gun.automatic && At<int>(gunProc, 0x10) != 0)
        {
            if (At<int>(gunProc, 0x10) != 2)
                ((void(__thiscall*)(void*))0x009d1c30)(gunProc);  // let go
            At<int>(gunProc, 0x10) = 2;
            SetNv(gunProc, 0x30, 1e6f);
        }
    }
    void Open(float seconds)
    {
        open = true;
        burst = seconds;
        firedSeen = fired;
        if (!Gun())
            return;
        ClearNv(gunProc, 0x38);
        ClearNv(gunProc, 0x30);
        ClearNv(gunProc, 0x28);
    }
    // at where he was last seen: New Vegas's own state 3 (0x009D0A30), which fires while nothing stands in the first half of the way
    // (Fallout 4's fCombatAimProjectileSuppressiveFireHitFraction, the same .5)
    void OpenBlind(float seconds, float left)
    {
        Open(seconds);
        if (!gunProc)
            return;
        At<int>(gunProc, 0x10) = 0;
        SetNv(gunProc, 0x40, left);
    }
    float SuppressTime() const { return std::max(0.f, g_f.S.fCombatRangedGunSuppressiveFireLastSeenTime - (Clock() - seenAt)); }  // 0x140890320
    void WatchGun()
    {
        void* p = At<void*>(ctl, kGunProc);
        if (p && (p != gunProc || At<UInt8>(p, 8)))
        {
            PutOn(ctl, kGunProc, nullptr);
            p = nullptr;
        }
        if (!p)
        {
            gunProc = nullptr;
            if (gunRetry.Over() && weapon && WeaponDrawnNC(a))
            {
                gunProc = NewGun();
                PutOn(ctl, kGunProc, gunProc);
                gunRetry.Set(.5f);
                if (open)
                    Open(burst);
                else
                    Hold();
            }
            return;
        }
        if (open && burst > 0.f && At<NvTimer>(p, 0x28).length > 0.f)
            At<NvTimer>(p, 0x28).length = burst;  // New Vegas gives every burst one second
        if (!open && At<NvTimer>(p, 0x38).length < 1e5f)
            Hold();
    }
    int Action() const { return ((int(__thiscall*)(void*))0x008a7570)(a); }               // GetAnimAction: 2 to 4 a shot, 9 a reload
    bool Firing() const { int k = Action(); return k >= 2 && k <= 4; }
    bool Reloading() const { return ((bool(__thiscall*)(void*))0x008a8870)(a); }  // 9, or 15 to 17: round by round
    float ClipShare() const { return clip > 0 ? (float)shot::ClipCount(a) / clip : 1.f; }

    // ---- what F4's nodes ask
    float Eval(int e) override { return Ask(e); }
    double Now() override { return Clock(); }
    float Random() override { return RandRange(0.f, 1.f); }
    unsigned RandomBelow(unsigned n) override { return n ? (unsigned)(RandRange(0.f, 1.f) * n) % n : 0; }
    f4::Behavior* Leaf(int leaf, const f4::Node& n) override;
    void ContextEnter(int what, f4::Thread& t) override;
    void ContextUpdate(int what, f4::Thread& t) override
    {
        if (what == f4::context_Cover)
            CoverUpdate(t);
    }
    void ContextExit(int what, f4::Thread&) override
    {
        if (what == f4::context_Cover)
            CoverExit();
    }
    float TimeNow() override { return Clock(); }
    float Missing(const char* name) override
    {
#ifdef NC_TESTBUS
        g_missing[name]++;  // nc ai shows them: questions the trees ask that nobody answers yet
#endif
        return 0.f;
    }
    float RandomBoolChance(float c) override { return Random() <= c ? 1.f : 0.f; }
    // grenades (aithrow.h)
    void* Grenade() const;
    int Slot() const;
    float ThrowRange() const;
    float EquipSlotCount() override;
    float Grenade_CalcThrowChance() override;
    float TargetBeyondThrowRange() override;
    float CanEquip() override { return 1.f; }
    float GetEquipmentType() override { return 2.f; }  // ranged
    float GetWeaponType(float) override;
    float WantsToDraw() override { return WeaponDrawnNC(a) ? 0.f : 1.f; }
    float CanMove() override { return mv::AV(a, dn::kAV_SpeedMult) > 0.f; }
    float CheckCombatArea() override { return 1.f; }
    float OptimalRange() override { return reach.optimalMax; }
    float GetAttackType() override { return gun.automatic ? 1.f : 0.f; }
    float CalcRangedGunAttackChance() override { return g_f.GunAttackChance(me); }
    float CalcRangedGunReloadBehindCoverChance() override { return g_f.ReloadBehindCoverChance(me); }
    float CheckShouldReload() override  // 0x14088FB00
    {
        if (Firing() || Reloading() || throwing)
            return 0.f;
        float share = ClipShare();
        return share <= 0.f || (share < .67f && !lean::Holds(a) && Clock() - seenAt > 1.f);  // fCombatRangedGunReloadClipPercent, ...TargetLastSeenTime
    }
    f4::Range Optimal() const { return g_f.OptimalRange(me, reach, to[2] - Pos(a)[2]); }
    float RangedMovement_CheckOutOfRange() override  // 0x14118B300
    {
        if (!seen && Clock() - seenAt > 15.f)
            return 1.f;
        f4::Range r = g_f.ActiveOptimalRange(me, reach, to[2] - Pos(a)[2]);
        return dist < r.lo || dist > r.hi;
    }
    bool TargetAims(float deg) const  // we're in a cone of so many degrees round his gun (Actor::IsPointInAimCone)
    {
        if (!target)
            return false;
        float* p = Pos(a), *q = Pos(target), h = Rot(target)[2], want = atan2f(p[0] - q[0], p[1] - q[1]);
        return fabsf(remainderf(want - h, 6.2831853f)) < deg * .5f / kRad2DegF;  // the cone's whole angle
    }
    float CheckShouldHide() override { return 0.f; }  // 0x14108E4D0: only for one whose weapons can't reach his target; those stay New Vegas's
    float CalcStrafeChance() override { return strafeDelay.Over() ? g_f.StrafeChance(me, TargetAims(2.5f)) : 0.f; }
    float CalcAdjustRangeChance() override { return adjustDelay.Over() ? g_f.AdjustRangeChance(me) : 0.f; }
    float CalcCrouchChance() override { return crouchDelay.Over() ? g_f.CrouchChance(me, Sneaking(a)) : 0.f; }
    float CalcRangedMovementWaitTime() override { return g_f.MovementWaitTime(me); }

    // cover (aiuse.h)
    bool CanUseCover();
    f4::Range CoverRanges(f4::Range& most, bool narrow) const;
    bool StillGood(const aicover::Spot& s) const;
    void TakePlace(const aicover::Spot& s);
    void LeavePlace();
    bool Lean(bool out);
    // F4 looks past the wall's edge from the place he will shoot from, 32 units on, while he waits in another (an aim controller above
    // the one for the target, 0x1411C19A0); New Vegas's own look slot of the movement procedure, above the attack's (read by 0x00981740)
    void LookAtWall(bool on);
    bool CanBlindFire() const;
    void BlindOff()
    {
        blindSoon = false;
        lean::Blind(a, false);
    }
    void CoverResult(bool shot);
    void CoverEnter(f4::Thread& t);
    void CoverUpdate(f4::Thread& t);
    void CoverExit();
    float HurtShare() const { return Clock() - hitAt < 1.f && health > 0.f ? hurt / health : 0.f; }  // GetContinuousDamageTaken 0x14108E370
    float HasCoverLocation() override { return hasCov; }
    float SecondsInCover() override { return Clock() - covAt; }
    float StanceIsCover() override { return lean::Holds(a); }
    float CoverShouldFail() override { return covFailed > 1 || (covFailed && !seen && Clock() - seenAt > 10.f); }
    float Cover_ShouldMoveInCover() override { return covAttacked > -FLT_MAX && !Reloading(); }  // 0x1411BB7A0
    float Cover_UpdateCoverLocationData() override;
    float Cover_CalcBlindFireChance() override;
    float Cover_CalcChangeStanceChance() override;
    float Cover_CalcChangePositionChance() override;
    float Cover_CalcChangeCoverChance() override;
    float Cover_CalcCoverAdvanceChance() override;
    float Cover_CalcCoverFlankChance() override;
    float Cover_CalcCoverPairedRushChance() override;
    float CombatBlackboardDisableMovementRequestFlag() override { return 0.f; }

    // threats (aithreat.h)
    void Threats();
    bool CanDodge() const;
    float ProcessThreats() override;
    float CheckShouldEvade() override;
    float CheckShouldDodge() override;
    float CheckShouldAvoid() override;
    float CheckShouldUseCover() override;

    virtual void Sense();
    virtual void Frame();
};
Fight* g_now = nullptr;  // whose trees run
Fight::~Fight()
{
    Fight* was = g_now;
    g_now = this;
    trees.Stop();
    g_now = was;
}

std::map<void*, Fight*> g_fights;                 // by actor; main thread
CRITICAL_SECTION g_cs;                            // over g_owned: read on the AI thread
std::map<void*, int> g_owned;                     // controllers: 1 taken, 2 its slots are clear
bool Owned(void* ctl, bool clear)
{
    bool r = false;
    EnterCriticalSection(&g_cs);
    auto it = g_owned.find(ctl);
    if (it != g_owned.end())
    {
        r = clear ? it->second == 2 : true;
        if (clear)
            it->second = 2;
    }
    LeaveCriticalSection(&g_cs);
    return r;
}

// ---- F4's leaves -------------------------------------------------------------------------------------------------------------------
struct Fails : f4::Behavior
{
    void Enter(f4::Thread& t) override
    {
        t.SetFailed(true);
        t.Ascend();
    }
};
struct Done : f4::Behavior
{
    void Enter(f4::Thread& t) override { t.Ascend(); }
};
struct Waits : f4::Behavior  // for something nobody sends yet
{
    void Enter(f4::Thread& t) override { t.Pause(); }
};
inline void Fail(f4::Thread& t)
{
    t.SetFailed(true);
    t.Ascend();
}

// CheckDetection 0x14088F7E0, CheckAim 0x14088F9D0: in view for a reaction's time, in range, gun pointing within 30 degrees
bool CanFire(Fight& f)
{
    bool fresh = Clock() - f.lastShot < .5f;  // fCombatRangedGunTargetVisibleAttackThreshold
    float react = fresh || (lean::Holds(f.a) && !lean::IsOut(f.a)) ? 0.f : RandRange(.33f, .67f);
    return f.weapon && WeaponDrawnNC(f.a) && f.seen && Clock() - f.hiddenAt >= react && f.dist < f.reach.maximum && f.ClipShare() > 0.f &&
           f.gunProc && !f.throwing && !Busy(f.a) && (!lean::Holds(f.a) || lean::Phase(f.a) == 1 || lean::Phase(f.a) == 2);  // APPROX(cover-fire-swing): not while he swings out or back
}
// ShouldStartSuppression 0x14088FD90: he has gone out of sight within the last 4 s, and the gun points at where to within 45 degrees
bool CanSuppress(Fight& f)
{
    float face = remainderf(atan2f(f.to[0] - Pos(f.a)[0], f.to[1] - Pos(f.a)[1]) - Rot(f.a)[2], 6.2831853f);
    return f.weapon && WeaponDrawnNC(f.a) && !f.seen && f.target && f.SuppressTime() > 0.f && f.dist < f.reach.maximum && f.ClipShare() > 0.f && f.gunProc &&
           !f.throwing && !Busy(f.a) && fabsf(face) * kRad2DegF < g_f.S.fCombatRangedGunSuppressionFiringArc &&
           (!lean::Holds(f.a) || lean::Phase(f.a) == 1);
}
struct GunFire : f4::Behavior  // 0x140890C40, 0x140890DA0; at where he hid 0x140891030
{
    Tick wait, given;
    bool blind;
    explicit GunFire(bool blind) : blind(blind) {}
    void Enter(f4::Thread& t) override
    {
        Fight& f = *g_now;
        if (blind ? !CanSuppress(f) : !CanFire(f))
            return Fail(t);
        if (blind)
            f.OpenBlind(0.f, f.SuppressTime());
        else
            f.Open(0.f);
        given.Set(1.5f);
        f.Note(blind ? "fire where he hid" : "fire");
    }
    void Update(f4::Thread& t) override
    {
        Fight& f = *g_now;
        if (blind && (f.seen || f.SuppressTime() <= 0.f))
            return Fail(t);
        if (!wait.On())
        {
            if (f.fired != f.firedSeen)
            {
                f.Hold();
                f.lastShot = Clock();
                if (!f.Firing())
                    wait.Set(f.ClipShare() > 0.f ? g_f.GunFireWaitTime(f.me, f.gun, blind) : 0.f);
            }
            else if (given.Over() || f.seen == blind)  // New Vegas wouldn't: a friend in the line, or turning
                Fail(t);
        }
        else if (wait.Over())
            t.Restart();
    }
    void Exit(f4::Thread&) override { g_now->Hold(); }
};
struct GunBurst : f4::Behavior  // 0x1408905C0, 0x140890760; at where he hid 0x140890AA0
{
    Tick fire, cool, given;
    bool blind;
    explicit GunBurst(bool blind) : blind(blind) {}
    void Enter(f4::Thread& t) override
    {
        Fight& f = *g_now;
        if (blind ? !CanSuppress(f) : !CanFire(f))
            return Fail(t);
        float secs = g_f.GunBurstFireTime(f.me, f.gun, f.dist * f.dist, blind);
        if (blind)
            f.OpenBlind(secs, f.SuppressTime());
        else
            f.Open(secs);
        given.Set(1.5f);
        f.Note(blind ? "burst where he hid" : "burst");
    }
    void Update(f4::Thread& t) override
    {
        Fight& f = *g_now;
        if (cool.On())
        {
            if (cool.Over())
                t.Restart();
            return;
        }
        if (!fire.On())
        {
            if (f.fired != f.firedSeen)
                fire.Set(f.burst);
            else if (given.Over() || f.seen == blind)
                Fail(t);
            return;
        }
        f.lastShot = Clock();
        if (fire.Over() || f.ClipShare() <= 0.f)
        {
            f.Hold();
            fire.Clear();
            cool.Set(g_f.GunCooldownTime(f.me, f.gun));
            if (blind ? !CanSuppress(f) : !CanFire(f))
                Fail(t);
        }
        else if (blind ? f.seen || f.SuppressTime() <= 0.f : !f.seen && Clock() - f.seenAt > .25f)
            Fail(t);
    }
    void Exit(f4::Thread&) override { g_now->Hold(); }
};
struct GunReload : f4::Behavior  // 0x140891690, 0x140891790
{
    Tick given;
    int had = 0;
    void Enter(f4::Thread& t) override
    {
        Fight& f = *g_now;
        had = shot::ClipCount(f.a);
        ((void(__thiscall*)(void*))0x008a8840)(f.a);
        given.Set(8.f);
        f.Note("reload");
    }
    void Update(f4::Thread& t) override
    {
        if (shot::ClipCount(g_now->a) > had || given.Over())
            t.Ascend();
    }
};

struct Move : f4::Behavior  // a leaf that walks
{
    virtual bool Start(Fight& f) = 0;
    virtual bool Enough(Fight&) { return false; }
    Tick look;
    float every = .5f;
    void Enter(f4::Thread& t) override
    {
        if (!Start(*g_now))
            Fail(t);
        else
            look.Set(1.f);
    }
    void Update(f4::Thread& t) override
    {
        Fight& f = *g_now;
        if (f.walkState == 3)
            return Fail(t);
        if (f.walkState != 1)
            return t.Ascend();
        if (look.Over())
        {
            look.Set(every);
            if (Enough(f))
            {
                f.Stop();
                t.Ascend();
            }
        }
    }
    void Abort(f4::Thread& t) override { t.Ascend(); }
    void Exit(f4::Thread&) override { g_now->Stop(); }
};
// from the target back to us, flat
float Away(Fight& f, float* v)
{
    float* p = Pos(f.a);
    v[0] = p[0] - f.to[0], v[1] = p[1] - f.to[1];
    float l = sqrtf(v[0] * v[0] + v[1] * v[1]);
    if (l > 1.f)
        v[0] /= l, v[1] /= l;
    return l;
}
// can he be shot at from there: a line from the gun's height to his chest
bool SeesFrom(Fight& f, const float* p)
{
    if (!f.target)
        return false;
    float a[3], b[3];
    f.Eyes(a, f.a, p);
    f.Eyes(b, f.target, f.to);
    b[2] -= 25.f;
    return Sees(f.a, a, b);
}
struct ReloadBehindCover : GunReload  // 0x140891990, 0x140892070: a step aside out of his sight for the reload, and back
{
    float from[3];
    bool out = false;
    void Enter(f4::Thread& t) override
    {
        Fight& f = *g_now;
        const auto& S = g_f.S;
        // APPROX(reload-resource): F4 takes the movement over when nothing that matters more has it; here, when he isn't walking or in cover
        if (!f.seen || f.hasCov || f.walkState == 1 || f.CanMove() == 0.f)
            return Fail(t);
        float v[2], w = f.Radius() * 2.f;
        Away(f, v);
        memcpy(from, Pos(f.a), 12);
        bool side = RandRange(0.f, 1.f) < .5f;  // APPROX(ai-direction)
        for (int n = 0; n < 2 && !out; ++n, side = !side)
        {
            float k = w * S.fCombatRangedGunReloadBehindCoverWidthMultMax * (side ? 1.f : -1.f), p[3] = {from[0] - v[1] * k, from[1] + v[0] * k, from[2]};
            if (!nav::Straight(f.a, from, p, f.Radius(), w * S.fCombatRangedGunReloadBehindCoverWidthMultMin) || SeesFrom(f, p))
                continue;
            f.Go(p, kRun);
            out = true;
        }
        if (!out)
            return Fail(t);
        GunReload::Enter(t);
        f.Note("reload out of sight");
    }
    void Exit(f4::Thread&) override
    {
        Fight& f = *g_now;
        if (!out || Dist(Pos(f.a), from) > 256.f)
            return;
        float p[3] = {from[0], from[1], from[2]};
        if (nav::Straight(f.a, Pos(f.a), p, f.Radius(), 1.f))
            f.Go(p, kRun);
    }
};
struct Strafe : Move  // 0x14118B5A0
{
    bool Start(Fight& f) override
    {
        if (!f.strafeDelay.Over() || !f.target)
            return false;
        float v[2], d = Away(f, v);
        float angle = std::min(g_f.StrafeDistance(f.Radius()) / std::max(d, 1.f), .785398f);
        float spread = angle * d * .25f;
        f4::Range o = f.Optimal();
        auto in = [&](float x) { return std::max(o.lo, std::min(x, o.hi)); };
        float lo = d >= o.lo ? in(d - spread) : d, hi = d <= o.hi ? in(d + spread) : d;
        bool side = RandRange(0.f, 1.f) < .5f;  // APPROX(ai-direction): F4 weighs both ways by the threats there (0x1408A2120)
        for (int n = 0; n < 2; ++n, side = !side)
        {
            float r = RandRange(std::min(lo, hi), std::max(lo, hi)), k = side ? angle : -angle, s = sinf(k), c = cosf(k);
            float p[3] = {f.to[0] + (v[0] * c + v[1] * s) * r, f.to[1] + (v[1] * c - v[0] * s) * r, Pos(f.a)[2]};
            if (!nav::Straight(f.a, Pos(f.a), p, f.Radius(), std::min(f.Radius() * 2.f, 64.f)) || (f.seen && !SeesFrom(f, p)))
                continue;
            f.Go(p, kRun);
            f.Note(side ? "strafe left" : "strafe right");
            return true;
        }
        return false;
    }
    void Exit(f4::Thread& t) override
    {
        Move::Exit(t);
        g_now->strafeDelay.Set(g_f.StrafeDelayTime(g_now->me));
    }
};
struct AdjustRange : Move  // 0x14118E490
{
    bool Start(Fight& f) override
    {
        if (!f.adjustDelay.Over() || !f.target)
            return false;
        float v[2], d = Away(f, v);
        f4::Range o = f.Optimal();
        float dir = f4::Remap3(d, o.lo, (o.lo + o.hi) * .5f, o.hi, .1f, .5f, .9f);
        bool in = RandRange(0.f, 1.f) < dir;
        if (RandRange(0.f, 1.f) <= (f.TargetAims(2.5f) ? .75f : .5f))
        {
            float k = RandRange(30.f, 45.f) / kRad2DegF * (RandRange(0.f, 1.f) < .5f ? 1.f : -1.f), s = sinf(k), c = cosf(k), x = v[0];
            v[0] = x * c + v[1] * s, v[1] = v[1] * c - x * s;
        }
        for (int i = 0; i < 2; ++i, in = !in)
        {
            float room = (in ? d - o.lo : o.hi - d) - 64.f, r = f.Radius();
            if (room <= 4.f * r)
                continue;
            float go = std::min(RandRange(4.f, 8.f) * r, room) * (in ? -1.f : 1.f);
            float* a = Pos(f.a), p[3] = {a[0] + v[0] * go, a[1] + v[1] * go, a[2]};
            if (!nav::Straight(f.a, a, p, r, r * 2.f) || (f.seen && !SeesFrom(f, p)))
                continue;
            f.Go(p, kRun);
            f.Note(in ? "closer" : "back off");
            return true;
        }
        return false;
    }
    void Exit(f4::Thread& t) override
    {
        Move::Exit(t);
        g_now->adjustDelay.Set(g_f.AdjustRangeDelayTime(g_now->me));
    }
};
struct MaintainOptimalRange : Move  // 0x14118CD50, 0x14118C740; the arc shared out between fighters (CalculateUnreservedArc) is not here yet
{
    bool forward = false;
    bool Start(Fight& f) override
    {
        if (Clock() - f.seenAt > 15.f)
            return false;
        float v[2], d = Away(f, v);
        f4::Range o = f.Optimal();
        forward = d > o.hi;
        float want = forward ? std::min(o.hi, d - 512.f) : std::max(o.lo, d + 64.f);
        if (want < 0.f || want >= std::min(f.reach.maximum, f.reach.limit))
            return false;
        float at = atan2f(v[0], v[1]), wide = f.Radius() * 2.f / std::max(want, 1.f), sign = -1.f;
        for (int i = 1; i <= 5; ++i, sign = -sign)
        {
            float k = at + (i / 2) * sign * wide * 2.f;
            float p[3] = {f.to[0] + sinf(k) * want, f.to[1] + cosf(k) * want, Pos(f.a)[2]};
            if (!nav::Straight(f.a, Pos(f.a), p, f.Radius(), std::max(f.Radius() * 2.f, 64.f)) || !SeesFrom(f, p))
                continue;
            f.Go(p, kRun);
            f.Note(forward ? "to range" : "back to range");
            return true;
        }
        return false;
    }
    bool Enough(Fight& f) override
    {
        f4::Range o = f.Optimal();
        float stop = (o.hi - o.lo) * (forward ? .75f : .25f) + o.lo;
        return forward ? f.dist < stop : f.dist > stop;
    }
};
struct AcquireOptimalRange : Move  // 0x14118DB80, 0x14118E1E0: a path to where he was, left once in range with him in view
{
    bool Start(Fight& f) override
    {
        if (!f.target)
            return false;
        float v[2], d = Away(f, v), p[3] = {f.to[0], f.to[1], f.to[2]};
        f4::Range o = f.Optimal();
        if (d < o.lo)
            return false;
        f.Go(p, kRun);
        f.Note("path to range");
        return true;
    }
    bool Enough(Fight& f) override { return f.seen && f.dist <= f.Optimal().hi; }
};
struct FindLateral : Move  // 0x141107A40: a step aside to see past whatever is in the way
{
    bool Start(Fight& f) override
    {
        float v[2];
        Away(f, v);
        bool left = RandRange(0.f, 1.f) < .5f;
        every = .25f;
        for (int i = 0; i < 2; ++i, left = !left)
        {
            float s = left ? 512.f : -512.f, *a = Pos(f.a), p[3] = {a[0] - v[1] * s, a[1] + v[0] * s, a[2]};
            if (!nav::Straight(f.a, a, p, f.Radius(), 64.f))
                continue;
            f.Go(p, kRun);
            f.Note("sidestep to see him");
            return true;
        }
        return false;
    }
    bool Enough(Fight& f) override { return f.seen; }
};
struct FindAttackLocation : Move  // 0x141108670: along the path to him until he is in view and in range
{
    bool Start(Fight& f) override
    {
        every = .25f;
        f.Go(f.to, kRun);
        f.Note("path to see him");
        return true;
    }
    bool Enough(Fight& f) override { return f.seen && f.dist < f.reach.maximum; }
};
struct Stands : f4::Behavior  // MovementIdle 0x14116CD80 or Crouch 0x14118C030, each with CheckRangedTarget 0x14118C450
{
    bool crouch;
    Tick wait, check;
    explicit Stands(bool crouch) : crouch(crouch) {}
    void Enter(f4::Thread& t) override
    {
        Fight& f = *g_now;
        if (crouch)
        {
            float low[3];
            memcpy(low, Pos(f.a), 12);
            low[2] -= Sneaking(f.a) ? 0.f : 40.f;  // seen from down there too
            if (!f.seen || f.dist <= 256.f || !SeesFrom(f, low))
                return Fail(t);
            f.Sneak(true);
            wait.Set(g_f.CrouchTime(f.me));
            f.Note("crouch");
        }
        else
        {
            wait.Set(f4::Number(t));
            f.Note("stand");
        }
        check.Set(.25f);
    }
    void Update(f4::Thread& t) override
    {
        Fight& f = *g_now;
        if (wait.Over())
            return t.Ascend();
        if (!check.Over())
            return;
        check.Set(.25f);
        if (Clock() - f.seenAt > 3.f || f.RangedMovement_CheckOutOfRange() != 0.f || (!f.seen && f.dist < 512.f))
            t.Ascend();
    }
    void Exit(f4::Thread&) override
    {
        if (crouch)
        {
            g_now->Sneak(false);
            g_now->crouchDelay.Set(5.f);
        }
    }
};

#include "aiuse.h"     // fighting from cover
#include "aigroup.h"   // covering fire, flanking, rushing in pairs
#include "aithrow.h"   // grenades
#include "aithreat.h"  // out of the way of shots, swings and blasts

void Fight::ContextEnter(int what, f4::Thread& t)
{
    if (what == f4::context_EquipContext && !slots.count(t.id))  // the first of the parallel's threads has the gun, the second the grenade
        slots[t.id] = t.parent ? (int)(std::find(t.parent->kids.begin(), t.parent->kids.end(), &t) - t.parent->kids.begin()) : 0;
    if (what == f4::context_Cover)
        CoverEnter(t);
    if (what == f4::context_FindAttackLocation)  // 0x141107740: only when he can't be shot at from here
    {
        if (Clock() - lateralFailed < 5.f || seen || !target)
            Fail(t);
    }
}
f4::Behavior* Fight::Leaf(int l, const f4::Node& n)
{
    using namespace f4;
    leaf = l;
    switch (l)
    {
    case leaf_EquipRangedWeapon: return new Done;
    case leaf_FindCover: return new FindCover(n.expr >= 0 ? Ask(n.expr) : 0.f);
    case leaf_WaitBehindCover: return new WaitBehindCover(n.expr >= 0 ? Ask(n.expr) : -1.f);
    case leaf_AttackFromCover: return new AttackFromCover;
    case leaf_BlindFireFromCover: return new BlindFire;
    case leaf_ChangeCoverStance: return new ChangeStance;
    case leaf_ChangeCoverDirection: return new ChangeDirection;
    case leaf_ChangeCoverPosition: return new ChangePosition;
    case leaf_CoverAdvance: return new AdvanceCover;
    case leaf_CoverRush: return new RushFromCover;
    case leaf_CoverFlank: return new FlankCover;
    case leaf_CoverPairedRush: return new PairedRush;
    case leaf_MovementRequest: return new RunBeside;
    case leaf_EvadeThreat: return new EvadeThreat;
    case leaf_DodgeThreat: return new DodgeThreat;
    case leaf_AvoidThreat: return new AvoidThreat;
    case leaf_AvoidThreatCover: return new AvoidThreatCover;
    case leaf_GrenadeThrow: return new ThrowGrenade(false);
    case leaf_GrenadeFlushTarget: return new ThrowGrenade(true);
    case leaf_GrenadeThrowAtGroup: return new ThrowGrenade(false, true);
    case leaf_GunFire: return new GunFire(false);
    case leaf_GunSuppressiveFire: return new GunFire(true);
    case leaf_GunBurstFire: return new GunBurst(false);
    case leaf_GunSuppressiveBurstFire: return new GunBurst(true);
    case leaf_GunReload: return new GunReload;
    case leaf_GunReloadBehindCover: return new ReloadBehindCover;
    case leaf_Strafe: return new Strafe;
    case leaf_AdjustRange: return new AdjustRange;
    case leaf_MaintainOptimalRange: return new MaintainOptimalRange;
    case leaf_AcquireOptimalRange: return new AcquireOptimalRange;
    case leaf_FindLateralAttackLocation: return new FindLateral;
    case leaf_FindAttackLocation: return new FindAttackLocation;
    case leaf_Composite_Crouch_CheckRangedTarget: return new Stands(true);
    case leaf_Composite_MovementIdle_CheckRangedTarget: return new Stands(false);
    case leaf_Composite_MovementIdle_TrackTarget: return new Waits;
    case leaf_SetBlackboardData: lateralFailed = Clock(); return new Done;
    case leaf_CheckUnreachableTarget: case leaf_Pause: return new Waits;
    }
    g_missing[std::string("[") + n.name + "]"]++;  // a leaf nobody has yet: nc ai names it
    return new Fails;
}

// ---- each frame ---------------------------------------------------------------------------------------------------------------------
void Fight::Sense()
{
    void* t = At<void*>(ctl, 0xC0);
    if (t != target)
    {
        target = t;
        seen = false;
        look.Clear();
    }
    void* state = At<void*>(ctl, 0x9C);
    if (target && look.Over())  // a line four times a second (F4's line of sight has its own pace)
    {
        look.Set(.25f);
        float e[3], b[3];
        Eyes(e, a, Pos(a));
        Eyes(b, target, Pos(target));
        void* root = lean::Holds(a) ? hr::Root3D(a) : nullptr;  // in cover: from the gun as it is held now
        if (void* m = root ? lean::Muzzle(root) : nullptr)
            memcpy(e, (float*)((char*)m + 0x8C), 12);
        bool was = seen;
        seen = state && At<UInt8>(state, 0x71) && (Sees(a, e, b) || (b[2] -= 40.f, Sees(a, e, b)));
        if (was && !seen)
            hiddenAt = Clock();
    }
    if (seen)
        seenAt = Clock(), memcpy(to, Pos(target), 12);
    else
    {
        hiddenAt = Clock();
        memcpy(to, LastKnown(ctl), 12);
    }
    dist = Dist(Pos(a), to);

    weapon = shot::HeldWeapon(a);
    clip = std::max(clip, shot::ClipCount(a));
    int crip = (int)CrippledArms(a);
    if (g_styleForced)
        me.style = g_styleForced;
    GroupFrame();
    me.crippledAttack = crip;
    me.closest = dist;
    me.speed = kb::OwnSpeed(a);
    if (!weapon || !melee::IsGun(weapon))
        return;
    float lo = 0.f, mid = 0.f, hi = 0.f;
    ((void(__cdecl*)(void*, void*, float*, float*, float*))0x009a9180)(ctl, weapon, &lo, &mid, &hi);
    auto it = g_aimTable.find(FormID(weapon));
    gun.automatic = shot::AutomaticWeapon(a);
    gun.speed = 1.f;
    gun.maxRange = hi;
    gun.capacity = clip;
    gun.projectiles = 1;
    float rate = At<float>(weapon, 0x14C);  // shots a second
    gun.shotsPerSecond = rate > 0.f ? rate : 1.f;
    gun.fireSeconds = 1.f / gun.shotsPerSecond;
    gun.speed = std::max(At<float>(weapon, 0x130), .1f);  // attack multiplier: F4's weapon speed
    gun.aimModel = it != g_aimTable.end();
    if (gun.aimModel)
    {
        const auto& d = it->second;
        gun.recoilPerShot = d.recoilMaxDegPerShot, gun.recoilHipMult = d.recoilHipMult;
        gun.minCone = d.coneMinDeg, gun.sightedConeMult = d.coneSightsMult;
    }
    // CombatInventory's ranges: half way between the gun's own two, at most 3072 (fCombatInventoryOptimalRangePercent, ...WeaponRangeMax)
    // DetermineEquipment 0x14104436B: the two bodies' extents and the gun's range; its optimal range (half way between the gun's own
    // two, at most 3072: the item's constructor 0x14104E660); and the same for what he has for close by, here his fists
    reach.extents = reach.minimum = Radius() * 2.f;  // APPROX(ai-extents): F4 has one for reach and one for collision
    reach.maximum = reach.extents + hi;
    float item = std::min((hi - lo) * .5f + lo, 3072.f), least = reach.minimum + 1.f;  // fCombatInventoryOptimalRangePercent, ...WeaponRangeMax, ...CollisionOffset
    reach.optimalMax = std::min(std::max(reach.extents + item, least), g_f.S.fCombatMaximumOptimalRange);
    reach.currentMax = std::min(std::max(reach.extents + 64.f, least), reach.optimalMax);
    reach.limit = 8192.f - 96.f;
}
void Fight::Frame()
{
    float* p = Pos(a), dt = lastFrame > 0.f ? Clock() - lastFrame : 0.f;
    vel[0] = dt > 0.f ? (p[0] - was[0]) / dt : 0.f, vel[1] = dt > 0.f ? (p[1] - was[1]) / dt : 0.f;
    was[0] = p[0], was[1] = p[1], lastFrame = Clock();
    Sense();
    if (!trees.Running())
    {
        g_now = this;
        trees.Start(f4::tree_Combat);
    }
    health = std::max(health, mv::AV(a, 16));
    if (blindSoon)
        lean::Blind(a, true);  // takes when he is all the way behind
    WatchWalk();
    Hands();
    if (!WeaponDrawnNC(a))
        ((void(__thiscall*)(void*, bool))0x008a6840)(a, true);
    g_now = this;
    Threats();
    trees.Update();
    g_now = nullptr;
    if (trees.spun >= 0)
    {
        std::string path;
        for (int n = trees.spun; n >= 0; n = f4::kTrees[n].parent)
            path += std::string(" < ") + (f4::kTrees[n].name ? f4::kTrees[n].name : "?") + "(" + std::to_string(n) + ")";
        Log("AI: the trees went round in one frame at%s", path.c_str());
        trees.spun = -1;
    }
    if (g_probe)
        fprintf(g_probe, "aipos\t%u\t%.1f\t%08X\t%.1f\t%.1f\t%.1f\t%.3f\t%d\t%d\t%.0f\t%d\t%d\n", g_frame, NowMs(), id, Pos(a)[0], Pos(a)[1], Pos(a)[2],
                Rot(a)[2], walkState, seen, dist, shot::ClipCount(a), Sneaking(a));
#ifdef NC_TESTBUS
    // what the target's eye sees of him while he is in cover: head, chest, hips, gun
    void* root = g_probe && hasCov && target && g_frame % 6 == 0 ? hr::Root3D(a) : nullptr;
    if (root)
    {
        float e[3];
        Eyes(e, target, Pos(target));
        fprintf(g_probe, "aihid\t%u\t%.1f\t%08X\t%d\t%s\t%.0f", g_frame, NowMs(), id, lean::Holds(a) ? lean::Phase(a) : 4, lean::Holds(a) ? cov.st->set : "-", Dist(Pos(a), lean::Holds(a) && lean::Phase(a) == 1 ? cov.at : cov.hide));
        for (const char* n : {"Bip01 Head", "Bip01 Spine2", "Bip01 Pelvis", "Bip01 R Hand"})
        {
            void* b = cam::FindNode(root, n);
            float* w = b ? (float*)((char*)b + 0x8C) : nullptr;
            float c = w ? Clear(target, e, w) : -1.f, dx = w ? w[0] - cov.o[0] : 0.f, dy = w ? w[1] - cov.o[1] : 0.f;
            fprintf(g_probe, "\t%d", w ? (int)(c >= .99f) : -1);
            // along the wall, in front of it (+: his side), over his feet; where the look stopped
            if (n[6] == 'H' || n[6] == 'P')
                fprintf(g_probe, "\t%.0f,%.0f,%.0f,%.2f", dx * cov.r[0] + dy * cov.r[1], -(dx * cov.wall[0] + dy * cov.wall[1]), w ? w[2] - Pos(a)[2] : 0.f, c);
        }
        fprintf(g_probe, "\ta %.0f b %.0f turn %.0f eye %.0f", cov.a, cov.b, remainderf(Rot(a)[2] - atan2f(cov.wall[0], cov.wall[1]), 6.2831853f) * kRad2DegF, e[2] - Pos(a)[2]);
        fprintf(g_probe, "\n");
    }
#endif
}

// CombatState::CheckShouldFlee 0x14108E3A0: the threat ratio (their strength against his side's) past what his confidence bears. New Vegas
// has the same function on its own ratio, 0x009A1380 (+0x08 the ratio, +0xC9 the confidence, +0xCC the modifier), and plans its flight by it
bool Flees(void* state) { return ((bool(__thiscall*)(void*))0x009a1380)(state); }
bool Fit(void* a)  // whose fights are ours (ENEMY_BEHAVIOUR.md 7.2)
{
    if (!dn::Person(a) || !dn::Standing(a) || dn::IsDown(a))
        return false;
    void* c = ControllerOf(a), *w = shot::HeldWeapon(a);
    if (c && At<void*>(c, 0x9C) && Flees(At<void*>(c, 0x9C)))
        return false;  // New Vegas runs him: its own flight goal
    return c && At<void*>(c, 0xC0) && At<void*>(c, 0x9C) && At<void*>(c, 0xBC) == a && w && melee::IsGun(w);
}
bool Fight::Fits() { return Fit(a); }
bool Fight::Wanted() { return g_on || g_test; }
const char* Fight::StyleText() const { return StyleName(me.style); }
std::vector<Fight* (*)(void* a, void* ctl)> g_makers;  // aiclaw.h, aimelee.h: one of their own, or none
Fight* Make(void* a, void* ctl)
{
    for (auto m : g_makers)
        if (Fight* f = m(a, ctl))
            return f;
    return nullptr;
}
void Take(void* a, Fight* f)
{
    void* c = f->ctl;
    EnterCriticalSection(&g_cs);
    g_fights[a] = f;
    g_owned[c] = 1;
    LeaveCriticalSection(&g_cs);
    At<NvTimer>(c, 0xB4) = {0.f, 0.f};  // plan now: hook A says none
    ++g_took;
}
void Free(Fight* f, bool alive)
{
    EnterCriticalSection(&g_cs);
    g_owned.erase(f->ctl);
    LeaveCriticalSection(&g_cs);
    if (alive)
    {
        g_now = f;
        f->trees.Stop();
        g_now = nullptr;
        f->Sneak(false);
        f->Stop();
        if (At<void*>(f->ctl, kGunProc) && f->ready)
            PutOn(f->ctl, kGunProc, nullptr);
        At<NvTimer>(f->ctl, 0xB4) = {0.f, 0.f};
    }
    else
        f->ctl = nullptr;
    delete f;
    ++g_gave;
}
UInt32 g_hand = 0;  // nc ai SEL on: only this one
UInt32 g_face = 0;  // nc ai SEL face: the player keeps his view on him (tests)
float g_ms = 0.f, g_msWorst = 0.f;  // what a frame of ours costs
UInt32 g_msFrames = 0;
void FrameBody();
void Frame()
{
    double t0 = NowMs();
    FrameBody();
    if (g_fights.empty())
        return;
    float ms = (float)(NowMs() - t0);
    g_ms += ms, ++g_msFrames;
    g_msWorst = std::max(g_msWorst, ms);
}
void FrameBody()
{
    if (void* a = g_face ? LookupForm(g_face) : nullptr)
        if (Player())
        {
            float *p = Pos(a), *e = (float*)((char*)SceneCamera() + 0x8C), dx = p[0] - e[0], dy = p[1] - e[1], dz = p[2] + 60.f - e[2];
            Rot(Player())[2] = atan2f(dx, dy);
            Rot(Player())[0] = -atan2f(dz, sqrtf(dx * dx + dy * dy));
        }
    if (g_fights.empty() && !g_on && !g_test && g_makers.empty())
        return;
    nav::BodiesFrame();
    ThreatFrame();
    for (auto it = g_fights.begin(); it != g_fights.end();)
    {
        Fight* f = it->second;
        void* a = it->first;
        bool same = LookupForm(f->id) == a, alive = same && ControllerOf(a) == f->ctl;
        bool lost = alive && f->ready && !f->hasCov && Clock() - std::max(f->seenAt, f->born) > 10.f;  // New Vegas searches for him (fCombatDetectionLostTimeLimit)
        if (!alive || !f->Fits() || lost || !f->Wanted())
        {
            EnterCriticalSection(&g_cs);
            it = g_fights.erase(it);
            LeaveCriticalSection(&g_cs);
            Free(f, alive);
            continue;
        }
        EnterCriticalSection(&g_cs);
        f->ready = g_owned[f->ctl] == 2;
        LeaveCriticalSection(&g_cs);
        if (f->ready && !Busy(a))
            f->Frame();
        ++it;
    }
    if (g_on || g_test || !g_makers.empty())
        dn::ForHigh([](void* a) {
            void* c = g_fights.count(a) ? nullptr : ControllerOf(a), *st = c ? At<void*>(c, 0x9C) : nullptr;
            if (!st || !At<UInt8>(st, 0x71))  // he hasn't noticed him
                return;
            if (Fight* f = Make(a, c))
                Take(a, f);
            else if ((g_on || g_test) && Fit(a) && !(g_test && !g_on && FormID(a) != g_hand))
                Take(a, new Fight(a, c));
        });
}
void Reset()
{
    std::vector<Fight*> old;
    EnterCriticalSection(&g_cs);
    for (auto& p : g_fights)
        old.push_back(p.second);
    g_fights.clear();
    g_groupThrow.clear();
    g_groupFlank.clear();
    g_owned.clear();
    LeaveCriticalSection(&g_cs);
    for (Fight* f : old)
    {
        f->ctl = nullptr;  // the game has thrown its fighters away
        delete f;
    }
}
// a hit handled (HitMeHook, main thread)
void OnHit(void* actor, float damage)
{
    auto it = g_fights.find(actor);
    if (it == g_fights.end())
        return;
    Fight& f = *it->second;
    f.hurt = Clock() - f.hitAt < 1.f ? f.hurt + damage : damage;
    f.hitAt = Clock();
}
// a round made (LaunchHook, any thread)
void OnLaunch(void* shooter, void* proj, void* base, void* weap, const float* at, float yaw, float pitch)
{
    EnterCriticalSection(&g_cs);
    if (!g_fights.empty() && shooter && base && g_shotsNew.size() < 256)
    {
        Shot s = {FormID(shooter), FormID(proj), {at[0], at[1], at[2]}, yaw, pitch, At<float>(base, 0x6C), At<float>(base, 0x68),
                  weap ? (float)At<UInt16>(weap, 0xA0) : 1.f, At<UInt16>(base, 0x60)};
        g_shotsNew.push_back(s);
    }
    auto it = g_fights.find(shooter);
    if (it != g_fights.end())
    {
        InterlockedIncrement(&it->second->fired);
        ++g_shots;
    }
    LeaveCriticalSection(&g_cs);
}

// ---- hooks -------------------------------------------------------------------------------------------------------------------------
UInt32 g_planNext = 0, g_dropNext = 0;
bool g_hooked = false;
void* __fastcall PlanHook(void* self, void* /*edx*/, void* ctl, UInt32 b)
{
    if (Owned(ctl, false))
        return nullptr;
    ++g_plans;
    return ((void*(__thiscall*)(void*, void*, UInt32))g_planNext)(self, ctl, b);
}
void __fastcall DropHook(void* ctl, void* /*edx*/)
{
    if (!Owned(ctl, true))
        ((void(__thiscall*)(void*))g_dropNext)(ctl);
}
void Install()
{
    InitializeCriticalSection(&g_cs);
    g_on = IniBool("AI", "bF4Behaviour", true);
    if (GetModuleHandleA("NVBallistics.dll"))
    {
        g_on = false;
        Log("AI: NV Ballistics is loaded and decides how people fight; Fallout 4's behaviour stays off");
        return;
    }
    bool a = HookCall(0x0097DFA0, 0x00994bd0, (void*)&PlanHook, &g_planNext);
    bool c = HookCall(0x0097E06B, 0x00980250, (void*)&DropHook, &g_dropNext);
    lean::Install();
    g_hooked = a && c;
    life::OnReset(Reset);
    Log("hooks: Fallout 4's behaviour %s (%s)", a && c ? "ok" : "FAILED", g_on ? "on" : "off");
}

#ifdef NC_TESTBUS
// nc ai on | off | status      nc ai SEL take: this one only      nc ai SEL go X Y Z
int Verb(const std::vector<std::string>& t)
{
    if (t[1] != "ai")
        return 0;
    if (t.size() >= 3 && t[2] == "on")
        g_on = true;
    else if (t.size() >= 3 && t[2] == "off")
        g_on = g_test = false, g_hand = 0;
    else if (t.size() >= 3 && t[2] == "oldgun")
        g_oldGun = true;
    else if (t.size() >= 4 && t[2] == "style")  // nc ai style NAME | auto
        g_styleForced = StyleNamed(t[3].c_str());
    else if (t.size() >= 4 && t[2] == "wish")  // nc ai wish pair | none
        g_wishPair = t[3] == "pair", g_wishSide = t[3] == "side";
    else if (t.size() >= 4 && t[3] == "take")
    {
        void* a = modlab::Target(t[2]);
        g_test = true;
        g_hand = a ? FormID(a) : 0;
    }
    else if (t.size() >= 4 && t[3] == "face")
    {
        void* a = modlab::Target(t[2]);
        g_face = a && (t.size() < 5 || t[4] != "0") ? FormID(a) : 0;
    }
    else if (t.size() >= 4 && t[3] == "why")  // is he one of ours, and if not why
    {
        void* a = modlab::Target(t[2]), *c = a ? ControllerOf(a) : nullptr, *st = c ? At<void*>(c, 0x9C) : nullptr;
        if (a)
            modlab::Out("why: person %d standing %d down %d, at %.0f %.0f %.0f, %.0f from the player, health %.0f, controller %p target %p noticed %d, gun %d drawn %d, style %s", dn::Person(a),
                        dn::Standing(a), dn::IsDown(a), Pos(a)[0], Pos(a)[1], Pos(a)[2], Dist(Pos(a), Pos(Player())), mv::AV(a, 16), c, c ? At<void*>(c, 0xC0) : nullptr,
                        st ? At<UInt8>(st, 0x71) : -1, shot::HeldWeapon(a) && melee::IsGun(shot::HeldWeapon(a)), WeaponDrawnNC(a), StyleName(StyleOf(a)));
        return 1;
    }
    else if (t.size() >= 4 && t[3] == "map")  // nc ai SEL map [radius [dx dy]]: the walls round him, by class; then his search against the player
    {
        void* a = modlab::Target(t[2]);
        float r = t.size() >= 5 ? (float)atof(t[4].c_str()) : 1500.f;
        if (!a)
            return 1;
        double t0 = NowMs();
        std::vector<void*> ms;
        nav::Meshes(a, Pos(a), r, ms);
        UInt32 rays = aicover::g_rays, borders = 0, n[4] = {0, 0, 0, 0}, open = 0, openA = 0;
        float* p = Pos(a);
        for (void* m : ms)
            for (int k = 0; k < nav::Count(m); ++k)
            {
                const UInt16* v = nav::TriOf(m, k);
                if (Dist(nav::Vert(m, v[0]), p) > r)
                    continue;
                for (int e = 0; e < 3; ++e)
                {
                    void* m2 = nullptr;
                    UInt16 t2 = 0xFFFF;
                    UInt32 pad[2] = {0, 0};
                    if (((bool(__thiscall*)(void*, UInt32, UInt32, void**, UInt16*, UInt32*))0x0068f460)(m, k, e, &m2, &t2, pad) && m2 && t2 != 0xFFFF)
                        continue;
                    ++borders;
                    for (const aicover::Wall& w : aicover::Walls(a, m, k, e))
                    {
                        ++n[w.least], open += w.open, openA += w.openA;
                        if (g_probe)
                            fprintf(g_probe, "wall\t%d\t%d\t%d\t%.1f\t%.1f\t%.1f\t%.3f\t%.3f\t%.1f\t%.1f\n", w.least, w.end, w.open, w.o[0], w.o[1], w.o[2], w.r[0],
                                    w.r[1], w.a, w.b);
                    }
                }
            }
        modlab::Out("walls: %u meshes, %u border edges, low %u, mid %u, high %u, open right ends %u, left %u; %u rays, %.0f ms", (unsigned)ms.size(), borders, n[1], n[2],
                    n[3], open, openA, aicover::g_rays - rays, NowMs() - t0);
        aicover::Want w;
        w.self = a;
        memcpy(w.target, Pos(Player()), 12);
        if (t.size() >= 7)  // or a target this far from him
            w.target[0] = p[0] + (float)atof(t[5].c_str()), w.target[1] = p[1] + (float)atof(t[6].c_str()), w.target[2] = p[2];
        memcpy(w.eye, w.target, 12);
        memcpy(w.look, w.target, 12);
        w.eye[2] += 85.f;
        w.best = {512.f, 2432.f}, w.most = {512.f, 3072.f};
        w.radius = r, w.path = r * 1.5f, w.over = w.left = true;
        aicover::Search s;
        t0 = NowMs(), rays = aicover::g_rays;
        s.Start(w, Pos(a));
        int turns = 1;
        while (!s.Go(96) && turns < 2000)
            ++turns;
        modlab::Out("search: %s after %d turns, %u rays, %.0f ms, %u places tried; no floor %u, not shielded %u, angle %u, range %u, taken %u, body seen %u, gun blocked %u",
                    s.ok ? "found" : "none", turns, aicover::g_rays - rays, NowMs() - t0, s.tried, aicover::g_why[0], aicover::g_why[1], aicover::g_why[2],
                    aicover::g_why[3], aicover::g_why[4], aicover::g_why[5], aicover::g_why[6]);
        memset(aicover::g_why, 0, sizeof aicover::g_why);
        if (s.ok)
            modlab::Out("  %s at %.0f %.0f %.0f, %.0f from him, %.0f from the target, wall %.2f %.2f, stretch %.0f to %.0f, along %.0f", s.found.st->set, s.found.at[0],
                        s.found.at[1], s.found.at[2], Dist(s.found.at, p), Dist(s.found.at, w.target), s.found.wall[0], s.found.wall[1], s.found.a, s.found.b, s.found.t);
        return 1;
    }
    modlab::Out("ai: %s, %u fighters, took %u, gave back %u, %u rounds, %u plans by New Vegas, gun gone %u", g_on ? "on" : "off", (unsigned)g_fights.size(), g_took, g_gave,
                g_shots, g_plans, g_gunGone);
    modlab::Out("  ours: %.3f ms a frame over %u frames, worst %.2f ms", g_ms / std::max(g_msFrames, 1u), g_msFrames, g_msWorst);
    modlab::Out("  threats %u now, noticed %u, dodged %u, evaded %u, ran from a blast %u; grenades thrown %u; covering fire %u, flanks %u, paired rushes %u", (unsigned)g_threats.size(), g_noticed, g_dodged, g_evaded, g_fled, g_thrown,
                g_covered, g_flanks, g_rushes);
    g_ms = g_msWorst = 0.f, g_msFrames = 0;
    std::string q;
    for (auto& m : g_missing)
        q += " " + m.first + " x" + std::to_string(m.second);
    if (!q.empty())
        modlab::Out("  unanswered:%s", q.substr(0, 400).c_str());
    for (auto& p : g_fights)
    {
        Fight& f = *p.second;
        f4::Range o = f.Optimal();
        modlab::Out("  %08X ready %d: %s; target %.0f away, seen %d, range %.0f to %.0f of %.0f, clip %d of %d, auto %d; aimed at %d, in cover %d, blind chance %.2f; %s", f.id, f.ready, f.did, f.dist, f.seen, o.lo, o.hi,
                    f.reach.maximum, shot::ClipCount(f.a), f.clip, f.gun.automatic, f.TargetAims(30.f), f.hasCov, f.Cover_CalcBlindFireChance(), f.StyleText());
    }
    return 1;
}
#endif
}  // namespace ai
