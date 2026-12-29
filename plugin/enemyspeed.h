// enemyspeed.h: Fallout 4's walk and run speeds for New Vegas's armed people (13 Dec 2026: if the player moves
// faster, so do they; audit/AUDIT.md "Movement amounts", gaps M1, M2).
//
// Fallout 4: an NPC with a gun out moves by its movement type NPC_Gun_MT (Fallout4.esm MOVT, SPED; the raider graph's
// iState_NPCGun): walk 100.8 units/s every way, run 359.5 forward, left and right, 270 backpedalling, sprint 500; with a melee
// weapon or bare hands NPC_Melee_MT: 82.4, 350.9, 235.7. Its clips
// are speed-matched to that (animationspeedinfo).
// New Vegas: the AI's target speed is the walk speed (0x00884dc0: the process's cached value, else Actor slot +0x458,
// GetMovementSpeed 0x00885a50 = fMoveBaseSpeed 77 x SpeedMult/100 x armor, weapon and crippled-leg penalties x the combat
// controller's factor) or the run speed (0x00884eb0, slot +0x45c: walk x fMoveRunMult 4 = 308). The animation then plays
// at target / the clip's own root speed (PickActor 0x00895110: SetMoveSpeed), and the actor moves by the clip's root
// motion (MovementAnimation::GetMovement 0x00494390). So the target alone sets how fast an NPC goes: the clips' speed only
// sets how fast the legs play (anim/enemy_set.py builds them at F4's speeds, so at F4's targets they play at 1x).
//
// Here the target is made anew for a person (not the player, not a creature) with a weapon out (New Vegas weapon types 0-9, the
// groups anim/enemy_set.py overrides), as Fallout 4 has it: its movement type's walk, run or backpedalling (moving back, not
// sideways), sneaking NPC_Sneaking's 90 and 205, times SpeedMult (Actor::GetSpeedMult 0x140d7a5d0). Of New Vegas's own terms two
// stay, as for the player (movement.h NvFactor): its armor classes' penalty and its crippled legs (Fallout 4's limps have no
// movement type of their own: APPROX(enemy-limp-speed)). Two went on 25 Dec, which had people walking at up to 1.5 times
// Fallout 4's speed or a tenth under it: the weapon's penalty, and the combat controller's factor (+0xD8, 1.5 in its movement
// mode 1, 0x00981570). A SpeedMult of 0 roots a person in New Vegas, which mods use; Fallout 4 reads it as 1 (kept New Vegas's).
// 26 Dec: all of it at New Vegas's pace unless [Movement] fPace says otherwise (movement.h Pace).
// Hooked at the AI's callers: the animation's move speed (PickActor), the path follower (0x009e2900, 0x009e4800)
// and Actor 0x008a0b10 (the current speed). Not hooked: the condition function (GetWalkSpeed, 0x0059c860), melee
// reactions (0x009cd5e0), the player's (0x0093cdf0) and the turn groups (0x00894f90). F4's sprint (500) has no New
// Vegas state to hang on: APPROX(enemy-move-speed).
#pragma once

namespace es
{
bool g_on = true;  // [Shot] bEnemyF4Speeds; nc enemyspeed on|off
struct Moves { float walk, run, back; };
const Moves kGun = {100.8f, 359.5f, 270.0f}, kMelee = {82.4f, 350.9f, 235.7f}, kSneaking = {90.f, 205.f, 205.f};  // Fallout4.esm MOVT NPC_Gun_MT, NPC_Melee_MT, NPC_Sneaking
UInt32 g_walkNext[8], g_runNext[6];
UInt32 g_scaled = 0, g_calls = 0;
float g_lastIn = 0.f, g_lastOut = 0.f;

float Setting(UInt32 s, float dflt)  // a game setting's value (Setting: +4)
{
    float v = *(float*)(s + 4);
    return v > 0.f && v < 10000.f ? v : dflt;
}

// how one of Fallout 4's close fighters goes (aimelee.h): 1 its fast walk, 2 its sprint. Read on the AI's threads
struct Gaits
{
    CRITICAL_SECTION cs;
    std::map<void*, int> of;
    Gaits() { InitializeCriticalSection(&cs); }
} g_gaits;
void Gait(void* a, int g)
{
    EnterCriticalSection(&g_gaits.cs);
    if (g)
        g_gaits.of[a] = g;
    else
        g_gaits.of.erase(a);
    LeaveCriticalSection(&g_gaits.cs);
}
int GaitOf(void* a)
{
    EnterCriticalSection(&g_gaits.cs);
    auto it = g_gaits.of.find(a);
    int g = it != g_gaits.of.end() ? it->second : 0;
    LeaveCriticalSection(&g_gaits.cs);
    return g;
}
const float kSprint = 500.f, kFastWalk = 1.167f;  // NPC_Melee_MT's; fCombatPathingSpeedValueFastWalk, between the walk (1) and the run (2): CombatPath::CalculateSpeed 0x1411DAC30

const Moves* Type(void* a)  // which movement type the person moves by; none with nothing drawn or a thrown weapon in hand
{
    if (!a || a == Player() || !dn::Person(a) || !WeaponDrawnNC(a))
        return nullptr;
    return dg::Gun(a) ? &kGun : stg::Melee(a) ? &kMelee : nullptr;
}

float Scale(void* a, float base, bool run)
{
    ++g_calls;
    if (dn::IsDown(a))
        return 0.f;  // floored: held in place (downed.h)
    const Moves* m = g_on && base > 0.f ? Type(a) : nullptr;
    if (!m)
        return base;
    // New Vegas's (0x00647d10): fMoveBaseSpeed x SpeedMult x legs x (1 - armor's penalty - weapon's) x sneaking x the controller's
    const float mult = mv::AV(a, 21) * 0.01f;
    const int gone = mv::AV(a, 72) != 0.f ? 0 : (mv::AV(a, 29) <= 0.f) + (mv::AV(a, 30) <= 0.f);
    const float legs = gone == 2 ? Setting(0x011d0268, 1.f) : gone == 1 ? Setting(0x011d11b8, 1.f) : 1.f;
    const bool sneak = Sneaking(a);
    void* ctl = ((void*(__thiscall*)(void*))(*(UInt32**)a)[0x428 / 4])(a);
    float rest = Setting(0x011d0448, 77.f) * mult * legs;
    if (run)
        rest *= Setting(0x011d0898, 4.f);  // fMoveRunMult
    if (sneak)
        rest *= Setting(0x011cfff4, 1.f);  // fMoveSneakMult
    if (ctl)
        rest *= *(float*)((char*)ctl + 0xD8);
    void* w = mv::EquippedWeapon(a);
    const int kind = w ? mv::WeaponKind(w) : 0;
    const float weapon = sneak ? 0.f : kind == 8 || kind == 9 ? Setting(0x011d09ac, 0.f) : kind == 5 || kind == 6 ? Setting(0x011d08bc, 0.f) : 0.f;  // fMove2HBigPenalty, fMove2HRPenalty
    const float left = rest > 0.f ? 1.f - weapon - base / rest : 0.f, heavy = Setting(0x011d0eac, 0.f), medium = Setting(0x011d0024, 0.f);
    const float armor = left > 0.5f * (heavy + medium) ? heavy : left > 0.5f * medium ? medium : 0.f;  // which class it was
    if (sneak)
        m = &kSneaking;
    float k = m->walk;
    const int gait = sneak ? 0 : GaitOf(a);
    if (run && gait == 2)
        k = kSprint;
    else if (run || gait == 1)
        k = (((UInt32(__thiscall*)(void*))0x008846e0)(a) & 0xF) == 2 ? m->back : m->run;  // Actor::GetMovementFlags: 1 fwd 2 back 4 left 8 right
    if (!run && gait == 1)
        k = m->walk + (k - m->walk) * (kFastWalk - 1.f);
    // At New Vegas's pace (movement.h Pace) its own slowdown for a rifle or a heavy gun counts too, as it does without the mod
    const float pace = mv::Pace();
    k *= mult * legs * pace * (1.f - armor - (mv::MS.pace > 0.f ? 0.f : weapon));
    ++g_scaled;
    g_lastIn = base;
    g_lastOut = k;
    return k;
}

template <int K> float __fastcall WalkHook(void* a, void* /*edx*/)
{
    return Scale(a, ((float(__thiscall*)(void*))g_walkNext[K])(a), false);
}
template <int K> float __fastcall RunHook(void* a, void* /*edx*/)
{
    return Scale(a, ((float(__thiscall*)(void*))g_runNext[K])(a), true);
}

bool Install()
{
    const UInt32 walk[8] = {0x00896544, 0x00896bfd, 0x00896c6e, 0x00896f8a, 0x009e29a9, 0x009e495a, 0x008a0bcd, 0x008a0c05};
    const UInt32 run[6] = {0x00896c0d, 0x00896f7a, 0x009e2999, 0x009e494a, 0x008a0b88, 0x008a0bf8};
    void* wh[8] = {(void*)&WalkHook<0>, (void*)&WalkHook<1>, (void*)&WalkHook<2>, (void*)&WalkHook<3>,
                   (void*)&WalkHook<4>, (void*)&WalkHook<5>, (void*)&WalkHook<6>, (void*)&WalkHook<7>};
    void* rh[6] = {(void*)&RunHook<0>, (void*)&RunHook<1>, (void*)&RunHook<2>, (void*)&RunHook<3>, (void*)&RunHook<4>,
                   (void*)&RunHook<5>};
    bool ok = true;
    for (int i = 0; i < 8; ++i)
        ok = HookCall(walk[i], 0x00884dc0, wh[i], &g_walkNext[i]) && ok;
    for (int i = 0; i < 6; ++i)
        ok = HookCall(run[i], 0x00884eb0, rh[i], &g_runNext[i]) && ok;
    return ok;
}

// The probe's "npc" rows (13 Dec, the creator's play: a ganger got up and stood still, a downed one stood up to
// reload): every 0.2 s, each person in the high band within 4,000 units of the player: place, heading, life state
// (+0x108: 0 alive, 1 dying, 2 dead, 3 unconscious, 5 restrained), health, both mobility conditions, SpeedMult, the
// weapon out, the movement flags (GetMovementFlags: 1 fwd 2 back 4 left 8 right, 0x200 running), held down here
// (downed.h), hit clips queued.
double g_lastWatch = 0;
void Watch()
{
    if (!g_probe)
        return;
    double now = NowMs();
    if (now - g_lastWatch < 200.0)
        return;
    g_lastWatch = now;
    void* pl = Player();
    if (!pl)
        return;
    const float* pp = Pos(pl);
    dn::ForHigh([&](void* a) {
        if (!dn::Person(a))
            return;
        const float* q = Pos(a);
        float dx = q[0] - pp[0], dy = q[1] - pp[1], dz = q[2] - pp[2];
        if (dx * dx + dy * dy + dz * dz > 4000.f * 4000.f)
            return;
        fprintf(g_probe, "npc\t%u\t%.1f\t%08X\t%.1f\t%.1f\t%.1f\t%.1f\t%u\t%.1f\t%.1f\t%.1f\t%.1f\t%d\t%u\t%d\n", g_frame, now,
                FormID(a), q[0], q[1], q[2], Rot(a)[2] * 57.29578f, hr::LifeState(a), mv::AV(a, 16),
                mv::AV(a, dn::kAV_LeftMobility), mv::AV(a, dn::kAV_RightMobility), mv::AV(a, dn::kAV_SpeedMult),
                (int)WeaponDrawnNC(a), ((UInt32(__thiscall*)(void*))0x008846e0)(a), (int)dn::g_down.count(a));
    });
}

#ifdef NC_TESTBUS
void Status()
{
    modlab::Out("enemyspeed %s: F4 with a gun: walk %.1f, run %.1f, backpedal %.1f (New Vegas: walk %.0f, run x%.1f); %u of %u speed "
                "asks scaled, last %.1f -> %.1f",
                g_on ? "on" : "off", kGun.walk, kGun.run, kGun.back, Setting(0x011d0448, 77.f), Setting(0x011d0898, 4.f), g_scaled,
                g_calls, g_lastIn, g_lastOut);
}
#endif
}  // namespace es
