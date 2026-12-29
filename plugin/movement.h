#include "core/f4_move.h"
// NV Combat: Fallout 4's movement for the player (PLAN.md P4). Included by nvcombat.cpp after the probe.
//
// New Vegas's player reaches full speed on the first frame of a key press and stops on the first frame after release.
// Fallout 4 has a speed table per kind of weapon, slowed by the weapon's weight, builds the speed up at 1,480 units/s^2
// and takes it off at 7,400, and sprints. Its functions are ported in core/f4_move.h and proven beside F4's own
// (v2/proof/prove_move.py: 20,000 cases each, no difference); its tables are read from Fallout4.esm and checked live.
//
// Where: every frame the game hands the player's movement for the frame to Actor::Move (0x008a62b0; the player's
// vtable entry at 0x0108AC8C, so NPCs never come through here): (this, float seconds, NiPoint3* delta, UInt32 flags),
// the delta in the player's own frame (+Y forward, +X right) and already times the frame's seconds (logged 9 Dec:
// 4.94 = 309 x 0.016 walking forward; Z stays 0, the controller adds gravity). We change its horizontal part.

namespace cover
{
void MoveAdd(void* p, float dt, float* v);  // the cover peek (cover.h): the peek's step into the move
void TapSneak();                             // press the Sneak control once
}
namespace kb
{
void Apply(void* actor, float dt, float* v);  // hitreact.h: F4's knockback push, added to the move
}
namespace claw
{
void HoldPlayer(void* p, float dt, float* v);  // claw.h: a deathclaw's head and neck are solid
}
namespace melee
{
bool Busy();  // melee.h: a bash or a throw under way
}

namespace fpp  // fppose.h
{
bool ViewOn();  // the clips give the view its bob
}
namespace mv
{
const UInt32 kPlayerMoveSlot = 0x0108AC8C;  // PlayerCharacter's vtable: Actor::Move
const UInt32 kActorMove = 0x008a62b0;
UInt32 g_moveNext = kActorMove;

struct MoveSettings
{
    bool enabled = true;
    bool speeds = true;
    float pace = 0.f;  // [Movement] fPace: 1 Fallout 4's speeds as they are; 0: scaled to the game's own run (Pace)
    // F4's fPlayerFirstAccelerationDampenTime / fPlayerFirstDecelerationDampenTime:Controls (getini in F4, 9 Dec)
    float accelTime = 0.25f, decelTime = 0.05f;
    // F4's sprint costs AP by GamePlayFormulas::CalcSprintingActionPoints (0x140664980), called by
    // Actor::UpdateSprinting (0x140dc2c40) with the carried weight, the frame time and Endurance. Its settings:
    // fSprintActionPointsDrainMult 12, fSprintActionPointsEndBase 1.05, fSprintActionPointsEndMult -0.05 (Fallout4.esm);
    // fSprintActionPointsWeightBase 1 and fSprintActionPointsWeightMult 0 (the exe's own values)
    bool sprint = true;
    bool sprintHold = false;  // [Movement] bSprintHold: sprint only while the key is held (F4: a press switches it)
    float sprintDrain = 12.f, sprintEndBase = 1.05f, sprintEndMult = -0.05f;
    float sprintWeightBase = 1.f, sprintWeightMult = 0.f;
    float outOfBreath = 2.0f;                  // fOutOfBreathActionPointsRegenDelay: no AP back after running out
    float sprintStop = 33.f * 0.017453293f;    // fSprintStopDirectionThresholdDegrees:Controls, off straight ahead
    bool jump = true;
    bool spring = true;  // F4's first-person position spring (SpringFrame)
    // F4's jump asks for fJumpHeightMin 90 (New Vegas's own 64), with the same take-off speed sqrt(2 g h) and the same
    // gravity (686.6 units/s^2), then falls under fInAirFallingCharGravityMult:Havok 1.85 times it (JumpFrame)
    float jumpHeightMult = 90.f / 64.f, gravityFallMult = 1.85f;
    // Head bob and roll in first person (move/RESULTS.md, F4's camera against the feet on flat ground, peak to peak):
    // running 0.8 units at about 4 Hz and 0.26 deg of roll, sprinting 2.0 at 7 Hz and 0.65 deg; New Vegas has 0.37 at
    // 2 Hz and no roll. Added on top of New Vegas's own (amplitudes here: a sine's half range, less New Vegas's share),
    // scaled by ground speed against F4's run (352); the roll swings once per two steps (one step left, one right).
    bool bob = true;
    // Landing: New Vegas's first-person camera dips 4.9-6.3 units under the eye's rest height over 0.4 s and is back at
    // 0.75 s; held off here, so F4's (the camera spring's own, SpringFrame) stands alone.
    bool landing = true;
    float bobRun = 0.32f, bobRunHz = 4.f, bobSprint = 1.06f, bobSprintHz = 7.f;
    float rollRunDeg = 0.13f, rollSprintDeg = 0.325f;  // half F4's peak-to-peak range
    float runRef = 352.f;
} MS;

// New Vegas's character controller (MobileObject::GetCharacterController 0x009306d0 on the actor): +0x4F8 its vertical
// velocity in Havok units (7 game units each; 98 per second per second under New Vegas's gravity, read 9 Dec), +0x548
// the time in the air
inline void* CharController(void* actor) { return ((void*(__thiscall*)(void*))0x009306d0)(actor); }
const float kHavokGravity = 98.0f;
// Actor values: ActorValueOwner at +0xA4 (vtable +0x0C: the current value), Actor's vtable +0x3AC changes the current
// value (what DamageActorValue calls, 0x005bdf20)
enum { kAV_Endurance = 7, kAV_ActionPoints = 12 };
inline float AV(void* actor, int av)
{
    void* owner = (char*)actor + 0xA4;
    return ((float(__thiscall*)(void*, int))(*(UInt32**)owner)[3])(owner, av);
}
inline void ModAV(void* actor, int av, float amount)
{
    ((void(__thiscall*)(void*, int, float, void*))(*(UInt32**)actor)[0x3AC / 4])(actor, av, amount, nullptr);
}

// The Run control's key (New Vegas's input globals: keyboard binds at +0x1B94, control 9 Run): sprint in F4. Read
// after the game's poll, then taken away from New Vegas so it no longer flips run and walk (Caps Lock, always run,
// still does). Only while the player can act: in a menu or a text field the key stays the game's.
bool g_runHeld = false;
bool g_runPressed = false;   // the Run key went down since the last movement frame (taken there)
double g_standPress = -1e9;  // a press while sneaking: F4 stands the player up and sprints
bool g_sprintLatch = false;  // F4's "sprint toggled"
bool g_sprinting = false;
bool g_airborne = false;  // the player's controller's air time > 0, from the last movement frame
double g_lastMoveMs = 0;  // when the player's Move last ran
float g_command = 0.f;    // the speed the keys ask for then: Fallout 4's graph variable Speed (thirdperson.h)
float g_apDebt = 0;
float g_lastAP = -1.f;    // AP after the last frame that gives none back (-1: New Vegas's regeneration runs)
double g_breathUntil = -1e9;  // out of breath until then
void OnPoll(void* input)
{
    bool was = g_runHeld;
    g_runHeld = false;
    if (!MS.enabled || !MS.sprint || !input || !life::CanAct())
        return;
    UInt8 key = *((UInt8*)input + 0x1B94 + 9);
    if (key == 0xFF)
        return;
    g_runHeld = (KeyStates(input)[key] & 0x80) != 0;
    if (g_runHeld && !was)
        g_runPressed = true;
    KeyStates(input)[key] = 0;
}

// GamePlayFormulas::CalcSprintingActionPoints (F4 0x140664980): the AP a sprinting frame costs
float CalcSprintingActionPoints(float weight, float elapsed, float endurance)
{
    float a = (MS.sprintWeightMult * weight + MS.sprintWeightBase) * elapsed;
    float b = MS.sprintEndMult * endurance + MS.sprintEndBase;
    return a * b * MS.sprintDrain;
}

// Jump. MobileObject::Jump (0x00930640) hands bhkCharacterController::Jump (0x00c6d4b0) the height (fJumpHeightMin
// times the actor's scale); that stores it (in Havok units) at +0x540 and raises the request at +0x520. We take the
// call for the player's controller. Gravity: the Havok character proxy (bhkCharacterController's object at +0x08) keeps
// its velocity at +0x10 (Havok units); in the air we add the extra pull to it each frame.
UInt32 g_jumpNext = 0x00c6d4b0;
void __fastcall JumpHook(void* cc, void* /*edx*/, float height)
{
    if (MS.enabled && MS.jump && Player() && cc == CharController(Player()))
        height *= MS.jumpHeightMult;
    ((void(__thiscall*)(void*, float))g_jumpNext)(cc, height);
}

// F4's bhkCharacterStateInAir (0x141e14e40, 0x141e155b0, 0x141e15890): the controller keeps the height its fall is
// counted from (fFallStartHeight), set at the take-off or the ledge. A step that finds the player above it moves it up and
// pulls with plain gravity; a step that doesn't pulls with 1.85 times it. So the whole way down, and the first step off
// the ground, take the stronger pull.
float g_fallStart = 0.f;
void JumpFrame(void* p, float dt)
{
    void* cc = CharController(p);
    void* hk = cc ? *(void**)((char*)cc + 0x08) : nullptr;
    if (!hk)
        return;
    bool was = g_airborne;
    g_airborne = *(float*)((char*)cc + 0x548) > 0.f;
    float z = Pos(p)[2];
    if (!g_airborne || !was)
        g_fallStart = z;
    if (!g_airborne || !MS.jump)
        return;
    if (z > g_fallStart)
        g_fallStart = z;
    else
        ((float*)((char*)hk + 0x10))[2] -= (MS.gravityFallMult - 1.f) * kHavokGravity * dt;
}

// The velocity we hand on (units per second, the player's frame), kept from frame to frame, and what the last frame
// asked
float g_vel[2] = {0, 0};
float g_lastWant[2] = {0, 0}, g_lastOut[2] = {0, 0};
UInt32 g_moveCalls = 0;

inline float Len2(float x, float y) { return sqrtf(x * x + y * y); }

// Fallout 4's movement types (Fallout4.esm, MOVT SPED; data): units a second, rows left, right, forward, back, columns
// standing, walk, run, sprint. The player's graph names one by what is in hand (seen live in F4 24 Dec, f4/watch_speeds.ini,
// v2/takes/f4_speeds_take*.py: pistol 352.4 against 352.35 with its weight, sights 195.2 / 196, minigun 264, launcher 263.9).
#define NC_MOVT(w, r, b, s) {{{0, w, r, s}, {0, w, r, s}, {0, w, r, s}, {0, w, b, s}}}
const f4::MaxSpeeds kGun = NC_MOVT(100.760002f, 359.540009f, 270.f, 500.f);       // Player_Pistol_MT, NPC_Gun_MT
const f4::MaxSpeeds kBigGun = NC_MOVT(100.760002f, 300.f, 270.f, 500.f);          // Player_BigGuns_MT
const f4::MaxSpeeds kShoulder = NC_MOVT(100.760002f, 330.f, 270.f, 500.f);        // Player_ShoulderMounted_MT
const f4::MaxSpeeds kMelee = NC_MOVT(90.f, 350.869995f, 235.710007f, 500.f);      // Player_Melee / 1HM / 2HM_MT
const f4::MaxSpeeds kHolstered = NC_MOVT(92.5500031f, 372.980011f, 372.980011f, 500.f);  // Player_Default_MT
const f4::MaxSpeeds kSighted = NC_MOVT(100.760002f, 200.f, 200.f, 350.f);         // NPC_Sighted_MT
const f4::MaxSpeeds kSneaking = NC_MOVT(90.f, 205.f, 205.f, 388.5f);              // NPC_Sneaking
// The run the acceleration is reckoned from: the race's base movement type's. The human race names none (seen live: null),
// so the default object's (Fallout4.esm DOBJ DMWL), NPC_Default_MT.
const float kBaseRun = 370.f;

inline int WeaponKind(void* w) { return *(UInt8*)((char*)w + 0xF4); }
inline float WeaponWeight(void* w) { return *(float*)((char*)w + 0x90); }  // TESWeightForm +0x8C, its float +4

// New Vegas's own terms on the player's speed (0x00647d10, 0x00885bf0) that F4 has too or knows nothing of: SpeedMult
// (F4: the same actor value), the armor class's penalty and the movement perks (entry point 0x2a). Left out: its weapon
// class penalty (F4 goes by the weapon's weight), its crippled legs (F4's own rule, below).
float NvFactor(void* p)
{
    float f = AV(p, 21) * 0.01f;
    void* item = ((void*(__thiscall*)(void*, int))0x00891b90)(p, 2);  // the body slot's item (a copy of the entry)
    if (item)
    {
        void* form = ((void*(__thiscall*)(void*))0x0044ddc0)(item);
        int kind = form && FormType(form) == 0x18 ? ((UInt8(__thiscall*)(void*))0x00514410)(form) : 0;
        if (kind == 1)
            f *= 1.f - *(float*)(0x011d0eac + 4);  // fMoveHeavyArmorPenalty
        else if (kind == 2)
            f *= 1.f - *(float*)(0x011d0024 + 4);  // fMoveMediumArmorPenalty
        ((void(__thiscall*)(void*, int))0x004459e0)(item, 1);
    }
    ((void(__cdecl*)(int, void*, float*))0x005e58f0)(0x2a, p, &f);
    return f > 0.f ? f : 0.f;
}

// what the player moves by now
struct Limits
{
    f4::MaxSpeeds m;
    const char* type = "";
    float weight = 0.f, k = 1.f, nv = 1.f;
    int legs = 0;       // crippled legs
    bool over = false;  // over-encumbered: no running (F4 and New Vegas)
} g_lim;
double g_limAt = -1e9;
UInt32 g_limWeap = 0;

// How fast Fallout 4's speeds go here (26 Dec: Fallout 4's own are too fast for New Vegas's places).
// With fPace 0 all of them, everyone's, are scaled so that the fastest run, nothing in hand (372.98), is this game's own:
// fMoveBaseSpeed x fMoveRunMult, 308 as it ships, or what another mod has set. The ways between them stay Fallout 4's.
float Pace()
{
    if (MS.pace > 0.f)
        return MS.pace;
    const float run = *(float*)(0x011d0448 + 4) * *(float*)(0x011d0898 + 4);
    return run > 50.f && run < 2000.f ? run / kHolstered.s[f4::kForward][f4::kRun] : 1.f;
}

void* EquippedWeapon(void* p)
{
    void* e = EquippedWeaponEntry(p);
    return e ? *(void**)((char*)e + 8) : nullptr;
}

const Limits& SpeedLimits(void* p)
{
    static float nv = 1.f;
    static bool over = false;
    static int legs = 0;
    void* w = WeaponDrawnNC(p) ? EquippedWeapon(p) : nullptr;
    double now = NowMs();
    if (now - g_limAt > 250.0 || now < g_limAt || (w ? FormID(w) : 0) != g_limWeap)
    {
        g_limAt = now;
        g_limWeap = w ? FormID(w) : 0;
        nv = NvFactor(p);
        over = ((bool(__thiscall*)(void*))(*(UInt32**)p)[0x358 / 4])(p);  // IsOverencumbered
        legs = AV(p, 72) != 0.f ? 0 : (AV(p, 29) <= 0.f) + (AV(p, 30) <= 0.f);
    }
    Limits& L = g_lim;
    bool out = WeaponDrawnNC(p);
    int kind = w ? WeaponKind(w) : 0;
    const f4::MaxSpeeds* t = &kHolstered;
    L.type = "holstered";
    if (IronSights(p))
        t = &kSighted, L.type = "sighted";
    else if (Sneaking(p))
        t = &kSneaking, L.type = "sneaking";
    else if (out && kind <= 2)
        t = &kMelee, L.type = "melee";
    else if (out && kind <= 7)
        t = &kGun, L.type = "gun";
    else if (out && kind == 8)
        t = &kBigGun, L.type = "biggun";
    else if (out && kind == 9)
        t = &kShoulder, L.type = "shoulder";
    L.m = *t;
    // GamePlayFormulas 0x140663bc0: 1 - 0.4 x clamp(weight, 0, 60) / 60 on the runs (fMoveWeightMin 0, Max 60, fMoveWeight
    // Factor 0.6), never under the walk; the sprint isn't slowed
    L.weight = w ? WeaponWeight(w) : 0.f;
    L.k = 1.f - 0.4f * std::min(std::max(L.weight, 0.f), 60.f) / 60.f;
    L.nv = nv;
    const float pace = Pace();
    L.over = over;
    L.legs = legs;
    for (auto& row : L.m.s)
    {
        row[f4::kRun] = std::max(row[f4::kRun] * L.k, row[f4::kWalk]);
        if (L.over)
            row[f4::kRun] = row[f4::kSprint] = row[f4::kWalk];
        for (float& s : row)
            s *= nv * pace;
    }
    return L;
}

inline bool CanRun(void* p, const Limits& L) { return !L.over && !L.legs; }

// New Vegas's frame time is coarse: it comes from a float clock (the system's uptime in seconds as a float32), which
// after a day of uptime resolves only 7.8 ms, so at a steady 60 fps the frames are handed 8, 16 or 24 ms. F4 moves the
// player by its real frame time. The step takes our clock between the player's frames (life.h: game time, so slow motion
// slows the player too), the game's own dt after a hitch the two see apart (> 30 ms) or a second call within a frame. New
// Vegas's own vertical move (v[2]: gravity, jumps) keeps its dt. (10 Dec: the weapon jittering in
// place was the coarse step against a steady gun.)
double g_moveClock = -1;
float MoveStep(float dt)
{
    double now = NowMs();
    float t = g_moveClock >= 0 ? (float)((now - g_moveClock) / 1000.0) : dt;
    g_moveClock = now;
    if (t < 0.004f * (float)life::g_rate || t <= 0.f || fabsf(t - dt) > 0.03f || t > 0.1f)
        return dt;
    return t;
}

// AP: a frame that costs some, and what New Vegas gave back meanwhile when F4 gives none (sprinting; out of breath)
void DrainAP(void* p, float cost)
{
    g_apDebt += cost;
    float ap = AV(p, kAV_ActionPoints);
    if (g_lastAP >= 0.f && ap > g_lastAP)
        g_apDebt += ap - g_lastAP;
    if (g_apDebt >= 0.5f || (g_apDebt > 0.f && g_apDebt >= ap))
    {
        ModAV(p, kAV_ActionPoints, -std::min(g_apDebt, std::max(ap, 0.f)));
        g_apDebt = 0;
    }
    g_lastAP = AV(p, kAV_ActionPoints);
}

// Sprint (F4 0x140f4a200 the press, 0x140f4cbb0, 0x140ec07c0 and 0x140ec1110 each frame, 0x140dc2c40 the AP; seen live
// 24 Dec, v2/takes/f4_speeds_take2.py). A press switches it on, if the player can run and is moving, or off. It ends for good
// when the player stops, turns 33 degrees off straight ahead, sneaks, attacks, enters sights, is over-encumbered, can't run
// or has no AP; falling only pauses it. A press while sneaking stands the player up and sprints.
// Input here is on the keys, so |input| > 0.5 is "moving".
void SprintFrame(void* p, const float want[2], const Limits& L, float dt)
{
    double now = NowMs();
    float len = Len2(want[0], want[1]);
    bool moving = len > 1.f;
    bool attack = (g_input && life::CanAct(life::kFight) && (MouseButtons(g_input)[0] & 0x80)) || melee::Busy();
    bool pressed = g_runPressed;
    g_runPressed = false;
    if (pressed && !g_sprintLatch && Sneaking(p) && moving && CanRun(p, L))
    {
        cover::TapSneak();
        g_standPress = now;
        pressed = false;
    }
    if (g_standPress > 0 && !Sneaking(p))
    {
        pressed = now - g_standPress < 500.0;
        g_standPress = -1e9;
    }
    if (pressed)
        g_sprintLatch = !g_sprintLatch && CanRun(p, L) && moving;
    if (!MS.sprint || !moving || !CanRun(p, L) || fabsf(atan2f(want[0], want[1])) >= MS.sprintStop || Sneaking(p) || attack ||
        IronSights(p) || AV(p, kAV_ActionPoints) <= 0.f || (MS.sprintHold && !g_runHeld))
        g_sprintLatch = false;
    g_sprinting = g_sprintLatch;
    if (g_sprinting && !g_airborne)
    {
        // the weight term's multiplier is 0 in F4, so the carried weight never counts
        DrainAP(p, CalcSprintingActionPoints(0.f, dt, AV(p, kAV_Endurance)));
        if (AV(p, kAV_ActionPoints) <= 0.f)
        {
            g_breathUntil = now + 1000.0 * MS.outOfBreath;
            g_sprintLatch = g_sprinting = false;
        }
    }
    else if (now < g_breathUntil || g_sprinting)
        DrainAP(p, 0.f);
    else
        g_lastAP = -1.f;
}

void Reset()
{
    g_runPressed = g_sprintLatch = g_sprinting = g_airborne = false;
    g_standPress = g_breathUntil = g_limAt = -1e9;
    g_apDebt = 0.f;
    g_lastAP = -1.f;
    g_vel[0] = g_vel[1] = 0.f;
    g_moveClock = -1;
}

int __fastcall MoveHook(void* self, void* /*edx*/, float dt, float* v, UInt32 flags)
{
    ++g_moveCalls;
    if (self == Player())
        g_lastMoveMs = NowMs();
    if (MS.enabled && v && self == Player() && dt > 1e-4f && dt < 0.5f)
    {
        float ask[2] = {v[0] / dt, v[1] / dt};  // New Vegas's, units per second
        g_lastWant[0] = ask[0];
        g_lastWant[1] = ask[1];
        const Limits& L = SpeedLimits(self);
        float len = Len2(ask[0], ask[1]);
        float want[2] = {ask[0], ask[1]};
        if (MS.jump)
            JumpFrame(self, dt);
        float sdt = MoveStep(dt);
        SprintFrame(self, ask, L, sdt);
        if (MS.speeds && len > 1.f)
        {
            // F4's stick: 1 full, 0.5 for the walk (New Vegas's walk toggle asks for a quarter of its run). New Vegas always
            // walks in sights, so there the toggle can't be seen and the player moves at full stick.
            // Crippled legs weaken the input (0x140f44b50): x 0.5 with one, x 0.4 with both.
            float full = RunSpeed(self);
            float in = !IronSights(self) && full > 1.f && len < 0.45f * full ? 0.5f : 1.f;
            if (L.legs)
                in *= L.legs > 1 ? 0.4f : 0.5f;
            float speed = f4::DenormalizeSpeed(2.f * in, L.m, g_sprinting);
            float x = ask[0] / len, y = ask[1] / len;
            if (!g_sprinting)
                speed = f4::SpeedForDirection(x, y, speed, L.m);
            want[0] = x * speed;
            want[1] = y * speed;
        }
        g_command = Len2(want[0], want[1]) / (MS.speeds ? Pace() : 1.f);  // in Fallout 4's own terms: its graph's walk and run are by its speeds
        float cur = Len2(g_vel[0], g_vel[1]), up, down, out[2];
        f4::DampenRates(kBaseRun * Pace(), cur, MS.accelTime, MS.decelTime, up, down);
        f4::DampenMovementVector(g_vel, cur, want, Len2(want[0], want[1]), up, down, sdt, out);
        f4::MinSpeed(out);
        g_vel[0] = out[0];
        g_vel[1] = out[1];
        v[0] = g_vel[0] * sdt;
        v[1] = g_vel[1] * sdt;
        g_lastOut[0] = g_vel[0];
        g_lastOut[1] = g_vel[1];
        if (g_probe)
        {
            void* cc = CharController(self);
            fprintf(g_probe, "mv\t%u\t%.1f\t%.4f\t%.2f\t%.2f\t%.2f\t%.2f\t%.2f\t%08X\t%d\t%.2f\t%.3f\t%.1f\t%s\t%.4f\n",
                    g_frame + 1, NowMs(), dt, g_lastWant[0], g_lastWant[1], v[2] / dt, g_vel[0], g_vel[1], flags,
                    g_sprinting ? 1 : 0, cc ? *(float*)((char*)cc + 0x4F8) : 0.f, cc ? *(float*)((char*)cc + 0x548) : 0.f,
                    AV(self, kAV_ActionPoints), L.type, sdt);
        }
    }
    if (v && self == Player())
        cover::MoveAdd(self, dt, v);  // the cover peek's move (cover.h), after F4's speeds: its own, whole
    if (v && self == Player())
        kb::Apply(self, dt, v), claw::HoldPlayer(self, dt, v);
    return ((int(__thiscall*)(void*, float, float*, UInt32))g_moveNext)(self, dt, v, flags);
}

bool HookVtable(UInt32 slot, UInt32 expect, void* to, UInt32* next)
{
    UInt32* p = (UInt32*)slot;
    if (*p != expect)
        Log("note: vtable slot %08X already points to %08X in %s (not %08X); chained", slot, *p, ModuleOf(*p).c_str(),
            expect);
    g_sites[slot] = slot != g_blockSite;
    if (slot == g_blockSite)
        return false;
    *next = *p;
    DWORD old;
    VirtualProtect(p, 4, PAGE_EXECUTE_READWRITE, &old);
    *p = (UInt32)to;
    VirtualProtect(p, 4, old, &old);
    return true;
}

// The first-person camera: PlayerCharacter::UpdateCamera (0x0094ae40) ends by setting the scene graph's camera root's
// translate (NiAVObject::SetTranslate at 0x0094bdc2) and rotate (0x0094bdd5, after its camera shake), then updates it.
// We add the bob to the first and the roll to the second, in first person only (PlayerCharacter +0x64C third person).
UInt32 g_setTranslateNext = 0x00440460, g_setRotateNext = 0x0043fa80;
double g_bobLastMs = 0;
float g_bobPhase = 0, g_bobZ = 0, g_rollRad = 0, g_bobDt = 0;

void BobFrame()
{
    double now = NowMs();
    float dt = g_bobLastMs > 0 ? (float)((now - g_bobLastMs) / 1000.0) : 0.f;
    g_bobLastMs = now;
    if (dt <= 0.f || dt > 0.1f)
        dt = 0.f;
    g_bobDt = dt;
    void* p = Player();
    bool first = p && *(UInt8*)((char*)p + 0x64C) == 0;
    bool air = g_airborne;
    // only while the player's movement runs (not in menus, loading or a cell change)
    float speed = now - g_lastMoveMs < 100.0 ? Len2(g_vel[0], g_vel[1]) / (MS.speeds ? Pace() : 1.f) : 0.f;
    float k = (!MS.bob || !MS.enabled || !first || air || fpp::ViewOn()) ? 0.f : (speed / MS.runRef > 1.f ? 1.f : speed / MS.runRef);
    float amp = g_sprinting ? MS.bobSprint : MS.bobRun, hz = g_sprinting ? MS.bobSprintHz : MS.bobRunHz;
    float roll = (g_sprinting ? MS.rollSprintDeg : MS.rollRunDeg) * 0.017453293f;
    g_bobPhase += 6.2831853f * hz * dt;
    if (g_bobPhase > 12.566371f)
        g_bobPhase -= 12.566371f;
    // ease in and out over about a tenth of a second so a stop doesn't snap the camera
    static float s_k = 0;
    s_k += (k - s_k) * (dt * 10.f > 1.f ? 1.f : dt * 10.f);
    g_bobZ = s_k * amp * sinf(g_bobPhase);
    g_rollRad = s_k * roll * sinf(g_bobPhase * 0.5f);
}

// New Vegas's landing dip, held off: for as long as it lasts the eye stays at the height it had at the take-off, and
// F4's camera spring (SpringFrame) makes the landing by itself: it trails the feet through the jump and overshoots
// under the eye as they stop. Only after 0.3 s in the air: a step down plays no landing in New Vegas.
double g_airStartMs = -1, g_landMs = -1e9;
bool g_prevAir = false;
float g_eyeGround = -1.f, g_eyeTakeoff = -1.f, g_landW = 0.f;

// the camera root's height for this frame, New Vegas's landing dip taken out
float LandingZ(float z)
{
    void* p = Player();
    bool first = p && *(UInt8*)((char*)p + 0x64C) == 0;
    double now = NowMs();
    bool air = g_airborne;
    if (air && !g_prevAir)
    {
        g_airStartMs = now;
        g_eyeTakeoff = g_eyeGround;
    }
    if (!air && g_prevAir && g_airStartMs >= 0 && now - g_airStartMs >= 300.0)  // a jump or a fall, not a step down
        g_landMs = now;
    g_prevAir = air;
    if (!p)
        return z;
    float feet = Pos(p)[2];
    float t = (float)((now - g_landMs) / 1000.0);
    g_landW = 0.f;
    if (MS.landing && MS.enabled && first && !air && g_eyeTakeoff > 0.f && t >= 0.f && t < 0.9f)
    {
        g_landW = t < 0.8f ? 1.f : (0.9f - t) / 0.1f;  // in full until New Vegas's dip is over (0.79 s)
        z = z + (feet + g_eyeTakeoff - z) * g_landW;
    }
    else if (!air && t >= 0.9f)
        g_eyeGround = z - feet;  // the eye's rest height (the stance's), for the next take-off
    return z;
}

// Fallout 4's first-person position spring: FirstPersonState::Update (0x141243220, disassembled +0x17c..+0x4a0). Each
// frame, with d the camera's last place less the player's (FirstPersonState +0x28 against PlayerCharacter +0xd0):
//   d over 300 units: the camera jumps to the player (a teleport), no spring this frame;
//   the weight (+0x7c) rises 1.5 a second to 1 while the player isn't on a moving object or a mount, the camera's
//   speed (+0x34) is at most 500 units/s, no camera override (+0x80) and the player's movement controller drives its
//   controls (MovementControllerNPC +0x1a1); else it falls 1.5 a second to 0;
//   offset = (d x f1stHorzDampeningSpringConstant^dt + velocity x f1stHorzDampeningVelocityDampening x dt) x weight
//   (0.0001 and 0.4 live; vertical f1stVertDampeningSpringConstant 0.001, VelocityDampening 0.6), the camera = the
//   player + offset, velocity = (offset - d) / dt, the camera's own.
// So the view trails a moving player: about 0.065 s of its speed at a steady run (23 units at New Vegas's run), which
// f4move3 measured as 0.05 s (10.7 units sneak-walking, move/STANCE.md), and catches up when it stops.
// Here in first person, both axes. No moving object, mount or camera override gates (New Vegas has no mounts; a moving
// platform gets the spring). [Movement] bCameraSpring=0 turns it off.
struct Spring { bool have = false; float px = 0, py = 0, pz = 0, vx = 0, vy = 0, vz = 0, w = 0; } g_spring;
float g_springOff[3] = {0, 0, 0};  // this frame's offset (world units), for camera.h to carry the arms along
int g_springRuns = 0;            // SpringFrame calls since camera.h's last LagFrame (the order check)

// The spring runs on the player's place (PlayerCharacter +0xd0 in F4; TESObjectREFR +0x30 here), as F4's does, and
// its offset moves the camera. (12 Dec: it ran on the camera node's own place, which New Vegas swings a few units
// round the eye as the view pitches; the spring trailed that swing and the gun, which didn't get the offset, jumped
// against the view and eased back: the creator's up / down jitter, the lab takes jt5 / jt6.)
void SpringFrame(float* q)
{
    void* p = Player();
    bool first = p && *(UInt8*)((char*)p + 0x64C) == 0;
    Spring& s = g_spring;
    g_springOff[0] = g_springOff[1] = g_springOff[2] = 0.f;
    ++g_springRuns;
    if (!MS.spring || !MS.enabled || !first)
    {
        s.have = false;
        return;
    }
    const float* P = (const float*)((char*)p + 0x30);
    float dt = g_bobDt;
    float dx = s.px - P[0], dy = s.py - P[1], dz = s.pz - P[2];
    if (!s.have || dx * dx + dy * dy + dz * dz > 300.f * 300.f)
    {
        s = Spring{true, P[0], P[1], P[2], 0.f, 0.f, 0.f, s.have ? s.w : 0.f};
        return;
    }
    if (s.vx * s.vx + s.vy * s.vy + s.vz * s.vz <= 500.f * 500.f)
        s.w = std::min(1.f, s.w + 1.5f * dt);
    else
        s.w = std::max(0.f, s.w - 1.5f * dt);
    float k = powf(0.0001f, dt);  // f1stHorzDampeningSpringConstant ^ dt
    float ox = (dx * k + s.vx * 0.4f * dt) * s.w, oy = (dy * k + s.vy * 0.4f * dt) * s.w;
    // f1stVertDampeningSpringConstant 0.001, f1stVertDampeningVelocityDampening 0.6
    float oz = (dz * powf(0.001f, dt) + s.vz * 0.6f * dt) * s.w;
    if (dt > 0.f)
    {
        s.vx = (ox - dx) / dt;
        s.vy = (oy - dy) / dt;
        s.vz = (oz - dz) / dt;
    }
    q[0] += ox;
    q[1] += oy;
    q[2] += oz;
    g_springOff[0] = ox;
    g_springOff[1] = oy;
    g_springOff[2] = oz;
    if (g_probe)
        fprintf(g_probe, "spring\t%u\t%.1f\t%.2f\t%.2f\t%.3f\t%.4f\t%.2f\n", g_frame + 1, NowMs(), ox, oy, s.w, dt, oz);
    s.px = P[0] + ox;
    s.py = P[1] + oy;
    s.pz = P[2] + oz;
}

#include "stance.h"  // Fallout 4's crouch and sneak bob (st::Apply below; the stance session)
void __fastcall SetTranslateHook(void* node, void* /*edx*/, float* pos)
{
    BobFrame();
    float q[3] = {pos[0], pos[1], LandingZ(pos[2]) + g_bobZ};
    st::Apply(q, g_bobZ, g_rollRad);
    SpringFrame(q);
    ((void(__thiscall*)(void*, float*))g_setTranslateNext)(node, q);
}

void __fastcall SetRotateHook(void* node, void* /*edx*/, float* m)
{
    if (g_rollRad == 0.f)
        return ((void(__thiscall*)(void*, float*))g_setRotateNext)(node, m);
    // the camera root is in the game's axes (Y forward, Z up, X right; the NiCamera under it looks down its own X):
    // roll about the root's Y, in its own frame (M x Ry). Rolling about X was a pitch (measured 9 Dec).
    float c = cosf(g_rollRad), sn = sinf(g_rollRad), r[9];
    for (int i = 0; i < 3; ++i)
    {
        r[i * 3 + 0] = m[i * 3 + 0] * c - m[i * 3 + 2] * sn;
        r[i * 3 + 1] = m[i * 3 + 1];
        r[i * 3 + 2] = m[i * 3 + 0] * sn + m[i * 3 + 2] * c;
    }
    ((void(__thiscall*)(void*, float*))g_setRotateNext)(node, r);
}

void LoadSettings()
{
    MS.bob = IniBool("Movement", "bHeadBob", true);
    MS.landing = IniBool("Movement", "bLanding", true);
    MS.enabled = IniBool("Movement", "bEnabled", true);
    MS.speeds = IniBool("Movement", "bSpeeds", true);
    MS.pace = (float)atof(IniStr("Movement", "fPace", "0").c_str());
    MS.sprint = IniBool("Movement", "bSprint", true);
    MS.sprintHold = IniBool("Movement", "bSprintHold", false);
    MS.jump = IniBool("Movement", "bJump", true);
    MS.spring = IniBool("Movement", "bCameraSpring", true);
}

bool Install()
{
    LoadSettings();
    bool a = HookVtable(kPlayerMoveSlot, kActorMove, (void*)&MoveHook, &g_moveNext);
    bool b = HookCall(0x0093069f, 0x00c6d4b0, (void*)&JumpHook, &g_jumpNext);
    bool c = HookCall(0x0094bdc2, 0x00440460, (void*)&SetTranslateHook, &g_setTranslateNext);
    bool d = HookCall(0x0094bdd5, 0x0043fa80, (void*)&SetRotateHook, &g_setRotateNext);
    return a && b && c && d;
}
}  // namespace mv

bool mv_Sprinting() { return mv::g_sprinting; }
float mv_ActionPoints(void* p) { return mv::AV(p, mv::kAV_ActionPoints); }
// for the recorder: 1 the Run (sprint) key held, 2 the sprint latched, 4 sprinting
int mv_SprintKeys() { return (mv::g_runHeld ? 1 : 0) | (mv::g_sprintLatch ? 2 : 0) | (mv::g_sprinting ? 4 : 0); }
// F4's speeds the player moves by now, for the aim model (IMovementState::NormalizeSpeed measures against the same table)
void mv_WalkRun(void* p, float& walk, float& run)
{
    if (!mv::MS.enabled || !mv::MS.speeds)
    {
        run = RunSpeed(p);
        walk = run * 0.25f;
        return;
    }
    const mv::Limits& L = mv::SpeedLimits(p);
    walk = L.m.s[f4::kForward][f4::kWalk];
    run = L.m.s[f4::kForward][f4::kRun];
}
