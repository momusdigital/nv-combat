// NV Combat: shot to hit (PLAN.md P5). Included by nvcombat.cpp after movement.h.
//
// Measured (move/RESULTS.md): Fallout 4 fires in the frame the button is read (0-2 frames), New Vegas 3-5 frames
// later; F4's bullets are hitscan beams, New Vegas's fly; F4's enemies react to every hit.
//
// Hook sites taken here (HookCall: the call at SITE, to FUNCTION):
//   0x0087c4da 0x0089a738 0x008b91e1 0x009b0503 0x009c1e96 0x009cbde8  -> Actor::HitMe 0x0089a760 (probe, reactions)
//   0x0089390e 0x008ba7bf 0x00949cf1  -> Actor::StartAttack 0x00893a40 (probe; fire on press: the press's attack)
//   0x008bade9  -> TESObjectWEAP::Fire 0x00523150 (in HandlePostAnimationActions; fire on press: the late shot skipped)
//   0x0095de16  -> Actor::DecreaseClipAmmo 0x008a89a0 (in PlayerCharacter vfunc +0x3F0; fire on press: held to the
//                  animation's fire key)
//   0x0089c258  -> Actor::DoWeaponKillForce 0x008ae000 (in HitMe; kill force: remembers the hit)
//   0x008ae461  -> the ragdoll's kill velocity 0x0062b660 (in DoWeaponKillForce; kill force: F4's force)

namespace lean  // lean.h: F4's cover poses
{
void Frame();
void Hold(void* actor, float dt, float* v);
void OnLaunch(void* shooter, void* proj);
bool Holds(void* a);
}
namespace kb  // hitreact.h: Fallout 4's hit knockback push
{
float OwnSpeed(void* actor);
void OnHit(void* actor, void* hit);
void Status();
extern bool g_on;
extern UInt32 g_pushes;
}
namespace hr  // hitreact.h (F4's flinches; nvcombat.cpp includes it after camera.h)
{
bool Queue(void* actor, void* hit, bool play, int forceMag = -1, bool limb = false);
int Part(int limb);
void Frame();
void Status();
extern float g_blendOut;
extern float g_blendLead;
extern bool g_flinchMoves, g_melee;
void QueueClip(void* actor, const char* kf);
}

namespace ap  // aimpose.h: enemies' aim turns the body as F4 does (nvcombat.cpp includes it after dodge.h)
{
void Apply(void* actor);
void Undo(void* actor);
void Frame();
bool Install();
void Status();
extern bool g_on, g_watch;
}

namespace ga  // gunalert.h
{
void Frame();
void Status();
extern bool g_on;
}
namespace aimray  // shotaim.h
{
extern bool g_on;
extern float g_point[3];
}
namespace tw  // hittwist.h: F4's hit twist (nvcombat.cpp includes it after hitreact.h)
{
void OnHit(void* actor, void* hit);
void Frame();
bool Install();
void Status();
extern bool g_on, g_torso;
extern float g_scale;
}

namespace dn  // downed.h: F4's both legs crippled
{
bool Install();
bool IsDown(void* a);
void Hold(void* a, float* v);
struct Crippled { void* actor; UInt32 frame; int av; };
extern Crippled g_crippled;
bool Person(void* a);  // a person: a reference to an NPC_, not the player
void OnHit(void* actor);
void Frame();
void Status();
extern bool g_on;
}
namespace dg  // dodge.h: F4's dodge clips when New Vegas's combat AI dodges
{
void Frame();
bool Install();
void Status();
extern bool g_on;
extern bool g_own;
}
namespace es  // enemyspeed.h: F4's walk and run speeds for New Vegas's armed people
{
bool Install();
void Watch();
void Status();
extern bool g_on;
}

namespace sm  // smooth.h: the shown pose crossed over into the next clip
{
void Frame();
void Fade(void* a, float sec);
void Undo(void* a);
void Apply(void* a);
extern bool g_on;
}
namespace da  // deathanim.h: F4's death animations (nvcombat.cpp includes it after hitreact.h)
{
bool IsDying(void* actor);
void Frame();
bool Install();
void Status();
extern bool g_on;
extern UInt32 g_settleFrames, g_carryFrames;
extern float g_push;
extern bool g_hud, g_lift, g_walls;
extern std::string g_only;
}

namespace xp  // explosion.h: F4's cripple stagger, explosion stagger and explosion knockdowns
{
bool Install();
void Load();
void Pre(void* actor, void* hit);
bool Post(void* actor, void* hit, bool play);
}

namespace fpp  // fppose.h
{
bool ViewOn();
bool Wobble(float t, float& yaw, float& pitch);
}
namespace shot
{
struct ShotSettings
{
    bool fireOnPress = true;   // the shot leaves on the press's StartAttack, the animation catches up (PreFire)
    bool hitscan = true;
    bool hitReactions = false;  // F4's flinches, converted from the player's F4 (hitreact.h); off by default
    float painDelay = 1.5f;  // F4's fPainDelay: an actor reacts to a hit at most this often (s)
    float hitscanMinSpeed = 5000.f;
    // an automatic weapon's held burst carries on through a jump's landing (a stopgap: Stewie's Tweaks'
    // bAllowFiringWhileLanding fixes it at the root, no silence; off since 9 Dec, the creator's call)
    bool keepBurst = false;
    bool killForce = true;  // the killing hit throws the body with Fallout 4's force (KillForce below)
    float killForceScale = 1.f;  // [Shot] fKillForceScale: x F4's force (1 = F4's code; the creator's tuning knob, 13 Dec)
    bool killHeadOnly = true;  // ... and F4's x 1.5 on the head alone (lab switch: nc killforce limb on|off)
    // F4 throws only the deaths that skip a death animation (KillDeathAnim below; the audit's gap K1, the creator's
    // pick 13 Dec: "Roll F4's choice per kill"). [Shot] bKillDeathAnims; what an animated death gets instead:
    // [Shot] iKillAnimForce 0 none (F4's code), 1 New Vegas's own throw
    bool killDeathAnims = true;
    bool deathAnims = true;  // deathanim.h: play F4's death clip on the deaths it animates (needs the clips)
    int killAnimForce = 0;
} SS;

// Hitscan (F4: the ballistic guns' projectiles are BeamProjectiles, the hit lands the next frame at any range, no
// drop; New Vegas's bullets are MissileProjectiles at 7,000-40,000 units/s with drop: at 3,000 units the 10mm hits 5
// frames after the shot). BGSProjectile's record data at +0x60: flags (UInt16; 0x1 Hitscan, 0x2 Explosion), type
// (UInt16; 1 missile), gravity, speed, range. MissileProjectile::Initialize (0x009b7cc0) reads the Hitscan flag, but the
// 10mm's bullet already has it (flags 0x8D) and still flies (9 Dec, nv_hit_time.py: hits 2 frames after the shot at
// 1,500 units, 5 at 3,000; with this, 0 at both). So bullets (fast
// missiles without an explosion: speed at least hitscanMinSpeed) get a speed that covers their whole range in under
// a frame: the projectile's per-frame cast reaches the target in the launch frame, for everyone, as in Fallout 4.
// Rockets, grenades, darts and flames keep flying.
const UInt8 kFormType_Projectile = 0x33;
struct ProjData
{
    UInt16 flags, type;
    float gravity, speed, range;
};
inline ProjData* Proj(void* form) { return (ProjData*)((char*)form + 0x60); }
struct HitscanDone
{
    void* form;
    float speed;
};
std::vector<HitscanDone> g_hitscanDone;  // the forms changed, their original speeds
const float kHitscanFrames = 0.010f;     // the range covered in 10 ms

template <class F> void ForEachForm(F f)
{
    void* map = *(void**)0x011C54C0;  // TESForm::ms_pFormIDMap, a NiTPointerMap<UInt32, TESForm*>
    if (!map)
        return;
    UInt32 buckets = *(UInt32*)((char*)map + 4);
    void** table = *(void***)((char*)map + 8);
    for (UInt32 b = 0; table && b < buckets; ++b)
        for (void* it = table[b]; it; it = *(void**)it)
            if (void* form = *(void**)((char*)it + 8))
                f(form);
}

void ApplyHitscan(bool on)
{
    for (auto& d : g_hitscanDone)
        Proj(d.form)->speed = d.speed;
    g_hitscanDone.clear();
    if (!on)
        return;
    // NV Ballistics flies real bullets from the record speeds (its game_flight.h): with it loaded its flight leads
    // (agreed for both mods, 12 Dec), so the records stay as they are (its three-mod install also writes bHitscan=0)
    if (GetModuleHandleA("NVBallistics.dll"))
    {
        Log("hitscan: off, NVBallistics.dll is loaded (its bullet flight leads)");
        return;
    }
    UInt32 seen = 0;
    ForEachForm([&](void* form) {
        if (FormType(form) != kFormType_Projectile)
            return;
        ++seen;
        ProjData* d = Proj(form);
        if (d->type == 1 && !(d->flags & 0x2) && d->speed >= SS.hitscanMinSpeed && d->range > 0.f)
        {
            g_hitscanDone.push_back({form, d->speed});
            d->speed = d->range / kHitscanFrames;
        }
    });
    Log("hitscan: %u of %u projectiles (missiles of %.0f units/s or more, no explosion)",
        (unsigned)g_hitscanDone.size(), seen, SS.hitscanMinSpeed);
}

// Fire on press. New Vegas fires a gun when the player's attack animation reaches its HIT key: the first-person
// attack group's key times (TESAnimGroup +0x18, `times`; +0x14 their count; ATTACK groups' keys are start, HIT,
// eject, switch, stop) put it 33 ms in for the 10mm (0, 0.033, 0.033, 0.400, 0.500), and Actor::StartAttack
// (0x00893a40) starts the animation the frame after the press. Actor::PickAnimations (0x00895110) sets the process's
// fire flag when the attack's current key (Animation slot 4) reaches 2 (1 for the other attack action), and
// HandlePostAnimationActions fires on that flag. Fallout 4 fires in the press's frame and its animation catches up.
// Moving the group's keys 1 and 2 to 0 did not move the shot (9 Dec, measured; taken out 25 Dec): it is fired from here instead, below.
UInt32 g_startCalls[3] = {0, 0, 0}, g_startPlayer = 0;

// Fire on press, second try (10 Dec, plan item 8): the shot itself moves, the animation doesn't. The gun fires from
// HandlePostAnimationActions (0x008ba600), which calls TESObjectWEAP::Fire (0x00523150, thiscall(weapon, actor)) at
// 0x008bade9 once the attack animation passes its fire key; the weapon is the one the process holds (vfunc +0x148, an
// inventory entry; 0x0044ddc0 its form) and 0x004c0c30 says it is a gun (else the melee branch). So right after the
// player's own StartAttack from CheckUserInputAttacks (0x00949cf1, the press's next frame) succeeds (it returns a
// bool) with a gun in hand, we run that Fire ourselves, and when the animation reaches the fire key the next call at
// 0x008bade9 for the player is skipped (once, within a second). The animation plays as it always did; the shot and
// its muzzle flash leave two frames earlier (press to shot 3 frames -> 1), the ammo keeps the animation's time (below).
UInt32 g_hpaFireNext = 0x00523150;
double g_preFiredMs = -1;
UInt32 g_preFiredFrame = 0;  // the frame of the last pre-fire (an automatic's tap starts two attacks, 4 frames apart)
int g_preFireRepeats = 0;
void* g_preFiredWeapon = nullptr;
UInt32 g_preFires = 0, g_fireSkips = 0, g_fireLate = 0;

void* HeldWeapon(void* actor)
{
    void* proc = *(void**)((char*)actor + 0x68);
    void* entry = proc ? ((void*(__thiscall*)(void*))(*(UInt32**)proc)[0x148 / 4])(proc) : nullptr;
    return entry ? ((void*(__thiscall*)(void*))0x0044ddc0)(entry) : nullptr;
}

// the rounds in the clip: the process's ammo info (vfunc +0x14C) +0x04 (0x00726070); -1 without
int* ClipPtr(void* actor)
{
    void* proc = actor ? *(void**)((char*)actor + 0x68) : nullptr;
    void* ai = proc ? ((void*(__thiscall*)(void*))(*(UInt32**)proc)[0x14C / 4])(proc) : nullptr;
    return ai ? (int*)((char*)ai + 4) : nullptr;
}
int ClipCount(void* actor)
{
    int* c = ClipPtr(actor);
    return c ? *c : -1;
}

// Ammo stays where the animation is. Fire spends the round through PlayerCharacter's vfunc +0x3F0 (0x0095ddc0), which
// calls Actor::DecreaseClipAmmo (0x008a89a0, thiscall(actor, count) -> rounds left) at 0x0095de16: the clip goes
// down, the rounds leave the inventory, and on an empty clip the reload is asked for (0x0088c790). Run on the press,
// the last round's reload turned into an instant refill under the attack animation still to play (no reload
// animation, 12 rounds two frames later; lab 10 Dec, fop4-fop6, also with only the reload call held). So during the
// shot on the press that call is held, and made at the animation's own fire moment (the skipped call), where New
// Vegas always makes it: the HUD's count drops two frames after the shot, and the reload starts where it always did.
UInt32 g_decClipNext = 0x008a89a0;
bool g_inPreFire = false;
void* g_heldDecActor = nullptr;
int g_heldDecCount = 0;
int __fastcall DecreaseClipHook(void* actor, void* /*edx*/, int count)
{
    if (g_inPreFire && actor == Player())
    {
        g_heldDecActor = actor;
        g_heldDecCount += count;
        return ClipCount(actor);
    }
    return ((int(__thiscall*)(void*, int))g_decClipNext)(actor, count);
}
void ReleaseAmmo()
{
    if (!g_heldDecActor)
        return;
    void* a = g_heldDecActor;
    int n = g_heldDecCount;
    g_heldDecActor = nullptr;
    g_heldDecCount = 0;
    if (a != Player())
        return;
    int left = ((int(__thiscall*)(void*, int))g_decClipNext)(a, n);
    if (g_probe)
        fprintf(g_probe, "ammo\t%u\t%.1f\t%d\t%d\n", g_frame + 1, NowMs(), n, left);
}

void PreFire(void* p)
{
    // Guns only: weapon types 3-9 (pistols, rifles, handles such as the minigun, launchers). The game's own ranged
    // test 0x004c0c30 also takes 10-13 (grenades, mines, thrown), whose attack must keep the animation's own release
    // time (melee.h's quick throw times it; fire on press threw a grenade 48-104 ms after the release)
    void* weap = HeldWeapon(p);
    if (!weap || FormType(weap) != kFormType_Weapon || *((UInt8*)weap + 0xF4) < 3 || *((UInt8*)weap + 0xF4) > 9)
        return;
    // An automatic's tap succeeds StartAttack twice (on the press and again on the release, 4 frames later) and New
    // Vegas fires once, at the second. While this press's shot is still waiting for its animation, the second attack
    // is the same shot: don't fire it again (its late Fire is skipped as usual)
    if (g_preFiredMs >= 0 && weap == g_preFiredWeapon && g_frame - g_preFiredFrame <= 10)
    {
        ++g_preFireRepeats;
        if (g_probe)
            fprintf(g_probe, "prerepeat\t%u\t%.1f\t%u\n", g_frame + 1, NowMs(), g_frame - g_preFiredFrame);
        return;
    }
    if (g_probe)
        fprintf(g_probe, "prefire\t%u\t%.1f\t%08X\t%d\n", g_frame + 1, NowMs(), FormID(weap), ClipCount(p));
    g_inPreFire = true;
    ((void(__thiscall*)(void*, void*))g_hpaFireNext)(weap, p);
    g_inPreFire = false;
    if (g_probe)
        fprintf(g_probe, "prefired\t%u\t%.1f\t%d\n", g_frame + 1, NowMs(), ClipCount(p));
    g_preFiredMs = NowMs();
    g_preFiredFrame = g_frame;
    g_preFiredWeapon = weap;
    ++g_preFires;
}

void __fastcall HpaFireHook(void* weap, void* /*edx*/, void* actor)
{
    if (actor == Player() && g_preFiredMs >= 0)
    {
        double age = NowMs() - g_preFiredMs;
        g_preFiredMs = -1;
        if (age < 1000.0 && weap == g_preFiredWeapon)
        {
            ReleaseAmmo();
            ++g_fireSkips;
            if (g_probe)
                fprintf(g_probe, "fireskip\t%u\t%.1f\t%.0f\t%d\n", g_frame + 1, NowMs(), age, ClipCount(actor));
            return;
        }
        ++g_fireLate;
    }
    ReleaseAmmo();
    bool pl = actor == Player();
    if (pl && g_probe)
        fprintf(g_probe, "hpafire\t%u\t%.1f\t%d\n", g_frame + 1, NowMs(), ClipCount(actor));
    ((void(__thiscall*)(void*, void*))g_hpaFireNext)(weap, actor);
    if (pl && g_probe)
        fprintf(g_probe, "hpafired\t%u\t%.1f\t%d\n", g_frame + 1, NowMs(), ClipCount(actor));
}

UInt32 g_startAttackNext[3] = {0x00893a40, 0x00893a40, 0x00893a40};
template <int K>
UInt32 __fastcall StartAttackHook(void* actor, void* /*edx*/, UInt32 arg)
{
    UInt32 r = ((UInt32(__thiscall*)(void*, UInt32))g_startAttackNext[K])(actor, arg);
    ++g_startCalls[K];
    if (actor == Player())
    {
        ++g_startPlayer;
        if (g_probe)
            fprintf(g_probe, "attack\t%u\t%.1f\t%d\t%u\t%u\t%d\n", g_frame + 1, NowMs(), K, arg, r & 0xFF, ClipCount(actor));
        if (SS.fireOnPress && K == 2 && (r & 0xFF))
            PreFire(actor);
    }
    return r;
}

// Third-person groups can be shared with NPCs that use the same animation files: the HIT keys go back as soon as the
// player's shot leaves (or after 0.3 s), so only the player's attack sees them moved
double g_shotMs = -1, g_prevShotMs = -1;  // the player's last two shots (NowMs)
void OnPlayerFire()
{
    g_prevShotMs = g_shotMs;
    g_shotMs = NowMs();
}

// A held burst through a landing. New Vegas stops an automatic weapon's attack when a jump lands (the landing takes
// the attack over) and starts it again only on a new press: with the trigger held the gun goes quiet (the creator, 9
// Dec play session; lab 9 Dec, carb3: 15 shots, then nothing for the last 600 ms of an 1,800 ms hold, with or without
// P4's movement; sights in and out, sneaking and stopping mid-burst don't do it). Fallout 4 keeps firing. So when
// the burst of the trigger held now stops within 2 s of being airborne, the game sees the trigger up for
// one input poll, then down again: a new press, the attack starts over. The landing's animation takes no new attack
// for about a second (lab 9 Dec, carb7: a real release and press fires again at the earliest 1,050 ms after the
// burst stopped, whenever it is pressed; in sights the landing doesn't stop the burst at all), so the re-press is
// tried every 150 ms for up to 2 s after the landing, at most 14 times a landing. Automatic weapons only (the WEAP
// record's flags at +0x100: 0x2 Automatic). The second of silence stays: APPROX-free but partial, the full fix keeps
// the landing animation off the gun (STATUS.md).
double g_holdMs = -1, g_airMs = -1e9, g_repressMs = -1e9;
UInt32 g_represses = 0;
int g_landingRepresses = 0;
bool AutomaticWeapon(void* p)
{
    void* entry = p ? EquippedWeaponEntry(p) : nullptr;
    void* weap = entry ? *(void**)((char*)entry + 8) : nullptr;
    return weap && (*(UInt8*)((char*)weap + 0x100) & 0x2);
}
#include "scope.h"  // Fallout 4's scope sway and hold breath (sc::, the scope session)
void OnPoll(void* input)
{
    sc::OnPoll(input);  // first: the Steady key while scoped, before melee.h sees it
    if (!SS.keepBurst || !input || !life::CanAct(life::kFight))
        return;
    double now = NowMs();
    if (mv::g_airborne)
    {
        g_airMs = now;
        g_landingRepresses = 0;
    }
    // the Attack control's binding (input globals: keyboard binds at +0x1B94, mouse binds at +0x1BB0; control 4)
    UInt8 mb = *((UInt8*)input + 0x1BB0 + 4), kb = *((UInt8*)input + 0x1B94 + 4);
    UInt8* state = mb < 8 ? &MouseButtons(input)[mb] : kb != 0xFF ? &KeyStates(input)[kb] : nullptr;
    if (!state || !(*state & 0x80))
    {
        g_holdMs = -1;
        return;
    }
    if (g_holdMs < 0)
        g_holdMs = now;
    if (g_shotMs < g_holdMs)  // no shot yet in this hold
        return;
    double interval = g_prevShotMs >= g_holdMs ? g_shotMs - g_prevShotMs : 150.0;
    double gap = std::min(500.0, std::max(150.0, 2.0 * interval));
    if (now - g_shotMs > gap && now - g_airMs < 2000.0 && now - g_repressMs > 150.0 && g_landingRepresses < 14 &&
        AutomaticWeapon(Player()))
    {
        *state = 0;
        g_repressMs = now;
        ++g_landingRepresses;
        ++g_represses;
        if (g_probe)
            fprintf(g_probe, "repress\t%u\t%.1f\t%.0f\t%.0f\n", g_frame + 1, now, now - g_shotMs, now - g_airMs);
    }
}
void TrackBody();
void Frame()
{
    TrackBody();
    hr::Frame();
    da::Frame();
    dn::Frame();
    lean::Frame();
    ap::Frame();
    ga::Frame();
    sm::Frame();
    tw::Frame();
    dg::Frame();
    es::Watch();
    sc::Frame(Player());
    if (g_heldDecActor && (g_preFiredMs < 0 || NowMs() - g_preFiredMs > 1000.0))
        ReleaseAmmo();  // the attack never reached its fire key
}

void LoadSettings()
{
    SS.fireOnPress = IniBool("Shot", "bFireOnPress", true);
    SS.hitscan = IniBool("Shot", "bHitscan", true);
    SS.hitReactions = IniBool("Shot", "bHitReactions", true);
    tw::g_on = IniBool("Shot", "bHitTwist", true);
    ap::g_on = IniBool("Shot", "bEnemyAimPose", true);
    ga::g_on = IniBool("Shot", "bGunAlert", true);
    sm::g_on = IniBool("Shot", "bPoseFade", true);
    tw::g_torso = IniBool("Shot", "bTwistTorso", true);
    hr::g_flinchMoves = IniBool("Shot", "bFlinchMoves", false);
    hr::g_melee = IniBool("Shot", "bMeleeStaggers", true);
    dn::g_on = IniBool("Shot", "bLegsDown", true);
    dg::g_on = IniBool("Shot", "bEnemyDodges", true);
    dg::g_own = IniBool("Shot", "bClipOwnsMove", true);
    es::g_on = IniBool("Shot", "bEnemyF4Speeds", true);
    hr::g_blendOut = (float)atof(IniStr("Shot", "fHitReactBlendOut", "0.5").c_str());
    hr::g_blendLead = (float)atof(IniStr("Shot", "fHitReactBlendLead", "0.3").c_str());
    SS.keepBurst = IniBool("Shot", "bKeepBurstOnLanding", false);
    SS.killForce = IniBool("Shot", "bKillForce", true);
    SS.killForceScale = (float)atof(IniStr("Shot", "fKillForceScale", "1").c_str());
    SS.killDeathAnims = IniBool("Shot", "bKillDeathAnims", true);
    SS.killAnimForce = atoi(IniStr("Shot", "iKillAnimForce", "0").c_str());
    SS.deathAnims = IniBool("Shot", "bDeathAnimations", true);
}

// Actor::HitMe (0x0089a760, thiscall(hit data, mode)): where a hit lands on an actor. The probe logs it
// (`hitme FRAME MS SITE TARGET`) so a take times shot to hit from the game's own state. Its six callers: 0x87c4da,
// 0x89a738, 0x8b91e1, 0x9b0503, 0x9c1e96, 0x9cbde8 (the last three in the projectile code).
const UInt32 kHitMeSites[6] = {0x0087c4da, 0x0089a738, 0x008b91e1, 0x009b0503, 0x009c1e96, 0x009cbde8};
UInt32 g_hitMeNext[6] = {0x0089a760, 0x0089a760, 0x0089a760, 0x0089a760, 0x0089a760, 0x0089a760};
// Hit reactions. Fallout 4 runs Actor::DoTriggerPain (0x140db4cf0) on a hit: at most once per fPainDelay (1.5 s) an
// actor's hit-reaction timer is set and its animation graph plays a flinch picked by body part and direction.
// New Vegas has the flinches too (FalloutNV.esm's HitReactionIdles: 3rdPHitTorso, Head, ArmLeft, ArmRight, LegLeft,
// LegRight by GetHitLocation, and the creatures' own), but each needs the hit limb to be crippled (GetActorValue of
// its condition <= 0): Actor::HitMe picks one only on a crippling hit (limbReaction). Its other set,
// 3rdPersonHitReactionsForce, has the same flinches by hit location under GetForceHitReaction == 1, the actor's byte
// at +0x1B1, which HitMe raises only for a forced hit (mode 1). So after a gun's hit on someone who lives, at F4's
// rate, we run HitMe's own last step with that byte raised: the idle manager (*0x011cb6a0) picks the idle for the
// actor and the hit's projectile (0x00600950), and unless it already plays (Animation 0x00498d30) the actor's process
// gets it (vtable +0x71C) with flag 0x10 (+0x614). Forcing mode 1 instead would also run HitMe's disarm on arm hits.
// Measured 9 Dec: for humans the pick finds nothing. The 3rdPHit*Force leaves name the folder Characters\_Male\IdleAnims
// and no file, so FindIdleFormForObject (0x00600950) drops them: New Vegas never had third-person flinches for people.
// Six animations at those idles would make this play by body part (Part 2's question, the creator's call); creatures'
// flinches have files but their idles want a crippled limb and have no Force set. Off by default.
std::map<void*, double> g_lastReact;
UInt32 g_reactions = 0, g_reactNoIdle = 0;

// 10 Dec: with F4's own flinches installed (anim/tp_build_hits.sh), hitreact.h plays them instead (hr::Queue).
void HitReaction(void* actor, void* hit)
{
    void* source = *(void**)((char*)hit + 0x08);  // the projectile
    void* weapon = *(void**)((char*)hit + 0x30);
    if (actor == Player())
        return;
    if (stg::Blow(hit))  // a melee weapon, bare hands, a gun's butt: F4 staggers by the weapon and the attack; New Vegas has nothing
    {                    // of its own here but the idles of a crippled limb
        if (hr::g_melee && mv::AV(actor, 16) > 0.f)
            hr::Queue(actor, hit, SS.hitReactions);
        return;
    }
    if (!source || !weapon)
        return;
    UInt8 wtype = *(UInt8*)((char*)weapon + 0xF4);  // TESObjectWEAP's type: 3-9 guns (pistols to launchers)
    if (wtype < 3 || wtype > 9 || mv::AV(actor, 16) <= 0.f)
        return;
    if (hr::Queue(actor, hit, SS.hitReactions) || !SS.hitReactions)
        return;
    double now = NowMs();
    auto it = g_lastReact.find(actor);
    if (it != g_lastReact.end() && now - it->second < SS.painDelay * 1000.0)
        return;
    void* idles = *(void**)0x011cb6a0;
    void* process = *(void**)((char*)actor + 0x68);
    if (!idles || !process)
        return;
    UInt8& force = *(UInt8*)((char*)actor + 0x1B1);
    UInt8 was = force;
    force = 1;
    void* idle = ((void*(__thiscall*)(void*, void*, void*))0x00600950)(idles, actor, source);
    force = was;
    if (!idle)
    {
        // no flinch for this skeleton (New Vegas's humans: the 3rdPHit*Force idles name a folder, no animation; its
        // Recoil group through Actor 0x00894e90 was tried 9 Dec and does not play on a gun holder)
        ++g_reactNoIdle;
        return;
    }
    void* anim = ((void*(__thiscall*)(void*))(*(UInt32**)actor)[0x1E4 / 4])(actor);
    if (anim && ((bool(__thiscall*)(void*, void*))0x00498d30)(anim, idle))
        return;
    if (g_lastReact.size() > 64)
        life::EraseIf(g_lastReact, [&](auto& x) { return now - x.second > 60000.0; });
    g_lastReact[actor] = now;
    ((void(__thiscall*)(void*, void*))(*(UInt32**)process)[0x71C / 4])(process, idle);
    ((void(__thiscall*)(void*, UInt32))(*(UInt32**)process)[0x614 / 4])(process, 0x10);
    ++g_reactions;
    if (g_probe)
        fprintf(g_probe, "react\t%u\t%.1f\t%08X\t%08X\n", g_frame + 1, now, FormID(actor), FormID(idle));
}

void* g_hitNow = nullptr;  // the hit Actor::HitMe is handling (deathanim.h reads it when the hit kills)
void* g_rollTarget = nullptr;  // deathanim.h rolled F4's death choice for this actor's kill: KillVelocityHook uses it
const char* g_rollAnim = nullptr;
template <int K>
void __fastcall HitMeHook(void* actor, void* /*edx*/, void* hit, int mode)
{
    // a body-contact hit (a car, a thrown prop) arrives on a worker: HitMe only queues itself there (0x008C7AA0), and runs
    // again on the main thread through another of these sites, where everything below belongs
    if (((bool(__cdecl*)())0x008C7AA0)())
    {
        ((void(__thiscall*)(void*, void*, int))g_hitMeNext[K])(actor, hit, mode);
        return;
    }
    if (g_probe && actor)
        fprintf(g_probe, "hitme\t%u\t%.1f\t%d\t%08X\n", g_frame + 1, NowMs(), K, FormID(actor));
    if (actor && hit)
        xp::Pre(actor, hit);  // explosion.h: the limbs' condition before the hit
    void* hitWas = g_hitNow;
    g_hitNow = stg::g_hit = hit;
    ((void(__thiscall*)(void*, void*, int))g_hitMeNext[K])(actor, hit, mode);
    g_hitNow = stg::g_hit = hitWas;
    if (actor && da::IsDying(actor))
        return;  // playing F4's death animation (deathanim.h): no push, flinch or stagger on top
    if (actor && hit)
        tw::OnHit(actor, hit);  // F4's hit twist (hittwist.h), every hit on a person, as DoHitMe
    if (actor && hit)
        dn::OnHit(actor);  // F4's both legs crippled (downed.h): the fall
    if (actor && hit)
        ai::OnHit(actor, *(float*)((char*)hit + 0x14)), kb::OnHit(actor, hit);  // ai.h: under fire; F4's knockback push (hitreact.h), for every hit: explosions and melee push
    // explosion.h: a crippling hit staggers at 4, an explosion by its own stagger; then no flinch for this hit
    bool staggered = actor && hit && xp::Post(actor, hit, SS.hitReactions);
    if (!staggered && (SS.hitReactions || g_probe) && actor && hit)  // a probe logs the pick with the switch off too
        HitReaction(actor, hit);
}

// Kill force (PLAN.md item 6). Both games throw the body on the killing hit the same way, and only the force differs:
// - Fallout 4: Actor::DoWeaponKillForce (0x140e073d0 -> 0x140e074f0) takes force = CombatFormulas::GetDeathForce
//   (0x140660850; the killing hit's health damage, ranged or not) x 1.0 / (Mass x fDeathForceMassMult +
//   fDeathForceMassBase) and TESHavokUtilities::AddExplosionImpulse (0x14063bf40, its lambda 0x14063e170) adds to
//   every ragdoll body's velocity force x pfExplosionMult[body part], pointing away from a point 2048 units back
//   along the shot from where it hit (1024 for melee); the head's part x 1.5 when the hit's limb (HitData +0xD0) is
//   the head. Velocity in Havok units: 69.99 game units each (fBS2HkScale, 1 / the exe's 69.99125).
// - New Vegas: Actor::HitMe (0x0089a760) calls 0x008ae000 on the attacker with the hit at 0x0089c258. It has the
//   same GetDeathForce (0x006466e0, unused settings: the result is overwritten), then force = the weapon's kill
//   impulse (TESObjectWEAP +0x1A8, 0x008ae480) x 2.5, cut for a ranged hit beyond the weapon's impulse distance
//   (+0x1B8) down to x 0.1, and 0x0062b660 adds force x the part's multiplier (the same 32-entry table as F4's) to
//   each body's velocity, away from a point 2048 back along the shot; x 1.5 on the parts of whichever limb was hit.
//   Havok units of 1 / *(float*)0x011C582C game units (7 by default).
// So at the last call (0x008ae461) the force becomes F4's, in New Vegas's Havok units, and the x 1.5 goes to the
// head alone, as in F4 (New Vegas's hit location +0x10: 1 and 2 head; it picks part 1 for those, F4's head part).
// Fallout4.esm's settings: ranged damage 1-50 -> 15-24, melee 1-40 -> 4-12; the mass ones the exe's (3, 0.15).
// APPROX(nv-actor-mass): New Vegas has no Mass actor value; F4's races give 1.0 (37 of 45, every humanoid; its
// seven flyers and turrets 0), so every actor here counts as 1.0.
const float kF4DeathForce[2][4] = {{1.f, 40.f, 4.f, 12.f}, {1.f, 50.f, 15.f, 24.f}};  // melee, ranged: dmg min/max, force min/max
const float kF4MassBase = 3.f, kF4MassMult = 0.15f, kF4Mass = 1.f;  // APPROX(nv-actor-mass)
const float kF4UnitsPerHk = 69.99125f;

// CombatFormulas::GetDeathForce (F4 0x140660850)
float F4DeathForce(float damage, bool ranged)
{
    const float* s = kF4DeathForce[ranged ? 1 : 0];
    float t = (fabsf(damage) - s[0]) / (s[1] - s[0]);
    t = std::min(1.f, std::max(t, 0.f));
    return (s[3] - s[2]) * t + s[2];
}

// Fallout 4's force for a hit, in game units a second (what each body's velocity gains, before the part multiplier)
float F4KillSpeed(float damage, bool ranged)
{
    return F4DeathForce(damage, ranged) * 1.0f / (kF4Mass * kF4MassMult + kF4MassBase) * kF4UnitsPerHk;
}

// Which kills F4 throws (13 Dec, the audit's gap K1; AUDIT.md "Kill force: which deaths F4 throws"). F4's
// DoWeaponKillForce returns before any force unless AIProcess::GetAllowDeathForce (middle-high process +0x580): the
// human graph clears it on entering AnimateToRagdoll (the state holding every death animation; AddRagdollHandler
// 0x140f6d3c0) and sets it on reaching Fully Ragdoll (RagdollStartHandler 0x140f6d970), 0.7-1.8 s into the clip.
// Actor::KillImpl (0x140db27b0) runs the death action on an actor not already ragdolled; Fallout4.esm's idle tree
// RaiderDeathWait > NonPairedDeathRoot (not sitting, sleeping or paired) picks, first match, each roll its own
// GetRandomPercent (0-99):
//   minigun list 08424C <= 60; power fist list 1624AD <= 60; melee list 021AD2 <= 70; moving forward faster than
//   150 <= 85; synth race <= 85; shotgun 021F66 and GetRelativeAngle 90-270 <= 85; GetRelativeAngle 90-270 < 35;
//   not a synth, cHitReactionBodyPart 0 (torso) or 1 (head) <= 90; else DeathRagdoll: no animation, thrown.
// Here, from New Vegas's state at the kill:
// F4's weapon lists: plugin/NVCombatStagger.tsv's death_list column (weapons/make_stagger.py) names New Vegas's miniguns and
//   power fists; every other hand-to-hand or melee weapon, bare fists too, is in F4's melee list.
// The two GetRelativeAngle rows never fire in F4: Fallout4.esm gives them no reference, and
//   GetRelativeAngleConditionFunction (0x1404c7a10) returns without a value then; its caller 0x14072c530 starts it at 0.
// Moving forward = GetMovementFlags (0x008846e0) & 1, the speed the actor's own animated step (kb::OwnSpeed, hitreact.h: what
//   F4's condition reads); no synths in New Vegas; paired = not read (kill cams).
// Not animated as in F4: an actor sitting or sleeping (furniture deaths have their own idles) or already knocked down.
int g_killRoll = 0;
int Roll100() { g_killRoll = rand() % 100; return g_killRoll; }
const char* KillDeathAnim(void* target, void* hit)
{
    g_killRoll = -1;  // (the probe's roll column: -1 when this kill rolled nothing)
    char* h = (char*)hit;
    void* proc = target ? *(void**)((char*)target + 0x68) : nullptr;
    UInt32* vt = proc ? *(UInt32**)proc : nullptr;
    if (!vt || !dn::Person(target))  // the human graph's tree: creatures have their own deaths, New Vegas's
        return nullptr;
    if (((UInt8(__thiscall*)(void*))vt[0x103])(proc) != 0)  // knocked down: already in ragdoll, F4 throws it
        return nullptr;
    if (((UInt32(__thiscall*)(void*))vt[0x12F])(proc) != 0)  // sitting or sleeping
        return nullptr;
    if (dn::IsDown(target))  // both legs crippled: that knocked down state in F4 (7), kept without New Vegas's (downed.h). The clips begin standing:
        return nullptr;      // two men in play stood up in one frame to die (26 Dec)
    void* weap = *(void**)(h + 0x30);
    int wt = weap && FormType(weap) == kFormType_Weapon ? *((UInt8*)weap + 0xF4) : -1;
    auto li = wt >= 0 ? stg::g_deathList.find(FormID(weap)) : stg::g_deathList.end();
    int list = li != stg::g_deathList.end() ? li->second : 0;
    if (list == 1 && Roll100() <= 60)
        return "minigun";
    if (list == 2 && Roll100() <= 60)
        return "powerfist";
    if (list != 2 && wt >= 0 && wt <= 2 && Roll100() <= 70)
        return "melee";
    UInt32 mflags = ((UInt32(__thiscall*)(void*))0x008846E0)(target);
    {
        float speed = kb::OwnSpeed(target);
        if (g_probe)  // what F4's moving-forward row reads at the kill
            fprintf(g_probe, "killmove\t%u\t%.1f\t%08X\t%X\t%.1f\n", g_frame + 1, NowMs(), FormID(target), mflags, speed);
        if ((mflags & 1) && speed > 150.f && Roll100() <= 85)
            return "moving";
    }
    int part = hr::Part(*(SInt32*)(h + 0x10));
    if ((part == 0 || part == 1) && Roll100() <= 90)
        return part ? "head" : "chest";
    return nullptr;
}
UInt32 g_killAnimated = 0;

UInt32 g_killForceNext = 0x008ae000, g_killVelNext = 0x0062b660;
void* g_killHit = nullptr;
UInt32 g_kills = 0;
struct KillLog
{
    float damage, nvForce, f4Force, hkScale;
    bool ranged;
} g_lastKill = {};
// the body after a kill, for the probe: the target and when (`body` rows for 1.5 s)
void* g_trackActor = nullptr;
double g_trackFrom = -1;
double g_trackMs = 1500.0;  // how long the body rows run

void __fastcall KillForceHook(void* attacker, void* /*edx*/, void* hit)
{
    void* was = g_killHit;
    g_killHit = hit;
    ((void(__thiscall*)(void*, void*))g_killForceNext)(attacker, hit);
    g_killHit = was;
}

void __cdecl KillVelocityHook(void* root, void* center, float force, void* hit)
{
    typedef void(__cdecl * Fn)(void*, void*, float, void*);
    if (!hit || hit != g_killHit)
    {
        ((Fn)g_killVelNext)(root, center, force, hit);
        return;
    }
    char* h = (char*)hit;
    void* target = *(void**)(h + 0x04);
    void* proj = *(void**)(h + 0x08);
    float damage = *(float*)(h + 0x14);
    // ranged as New Vegas's 0x008ae000 decides it: the hit has a projectile and its vfunc +0x224 says so
    bool ranged = proj && ((bool(__thiscall*)(void*))(*(UInt32**)proj)[0x224 / 4])(proj);
    float hkScale = *(float*)0x011C582C;  // game units to Havok's
    float f4 = F4KillSpeed(damage, ranged) * hkScale * SS.killForceScale;
    SInt32& limb = *(SInt32*)(h + 0x10);
    SInt32 limbWas = limb;
    const char* anim = nullptr;
    if (life::g_knvse && SS.killDeathAnims && SS.deathAnims)
        anim = target && target == g_rollTarget ? g_rollAnim : KillDeathAnim(target, hit);  // one roll per kill
    g_rollTarget = nullptr;
    if (anim)
    {
        ++g_killAnimated;  // F4 plays a death animation here: no kill force (or New Vegas's own, iKillAnimForce 1)
        ((Fn)g_killVelNext)(root, center, SS.killAnimForce == 1 ? force : 0.f, hit);
    }
    else if (SS.killForce)
    {
        if (SS.killHeadOnly && limb != 1 && limb != 2)
            limb = -1;  // F4: x 1.5 for the head only
        ((Fn)g_killVelNext)(root, center, f4, hit);
        limb = limbWas;
    }
    else
        ((Fn)g_killVelNext)(root, center, force, hit);
    ++g_kills;
    g_lastKill = {damage, force, f4, hkScale, ranged};
    if (g_probe)
    {
        fprintf(g_probe, "killforce\t%u\t%.1f\t%08X\t%.2f\t%d\t%d\t%.3f\t%.3f\t%.5f\t%d\t%s\t%d\n", g_frame + 1, NowMs(),
                target ? FormID(target) : 0, damage, (int)ranged, (int)limbWas, force, f4, hkScale, (int)SS.killForce,
                anim ? anim : "thrown", g_killRoll);
        g_trackActor = target;
        g_trackFrom = NowMs();
        g_trackMs = 1500.0;
    }
}

// a node under root by name (the mod lab harness's FindNodeIn: NiNode +0xA0 children, +0xA6 count, vtable +0x0C
// IsNode, +0x08 name)
char* FindNodeIn(char* node, const char* name, int depth = 0)
{
    if (!node || depth > 60)
        return nullptr;
    char** kids = *(char***)(node + 0xA0);
    UInt16 count = *(UInt16*)(node + 0xA6);
    for (UInt16 i = 0; kids && i < count; ++i)
    {
        char* c = kids[i];
        if (!c || !((void*(__thiscall*)(void*))(*(UInt32**)c)[0x0C / 4])(c))
            continue;
        const char* n = *(const char**)(c + 0x08);
        if (n && !strcmp(n, name))
            return c;
        if (char* r = FindNodeIn(c, name, depth + 1))
            return r;
    }
    return nullptr;
}

// probe: the killed body's pelvis and head (world translate, NiAVObject +0x8C) every frame for 1.5 s after the kill
void TrackBody()
{
    if (!g_trackActor || !g_probe)
        return;
    double now = NowMs();
    if (now - g_trackFrom > g_trackMs)
    {
        g_trackActor = nullptr;
        return;
    }
    void* rs = *(void**)((char*)g_trackActor + 0x64);
    char* root = rs ? *(char**)((char*)rs + 0x14) : nullptr;
    char* pelvis = FindNodeIn(root, "Bip01 Pelvis");
    char* head = FindNodeIn(root, "Bip01 Head");
    if (!pelvis)
        return;
    float* p = (float*)(pelvis + 0x8C);
    float* q = head ? (float*)(head + 0x8C) : p;
    fprintf(g_probe, "body\t%u\t%.1f\t%08X\t%.2f\t%.2f\t%.2f\t%.2f\t%.2f\t%.2f\n", g_frame + 1, now,
            FormID(g_trackActor), p[0], p[1], p[2], q[0], q[1], q[2]);
}

bool Install()
{
    LoadSettings();
    bool kf = HookCall(0x0089c258, 0x008ae000, (void*)&KillForceHook, &g_killForceNext) &&
              HookCall(0x008ae461, 0x0062b660, (void*)&KillVelocityHook, &g_killVelNext);
    if (!kf)
        Log("kill force: hooks not taken");
    if (!da::Install())
        Log("death animations: Actor::Kill hooks not taken");
    if (!xp::Install())
        Log("explosions: the knockdown formula's call not taken; New Vegas's formula stays");
    if (!dn::Install())
        Log("legs crippled: the damage hook not taken");
    if (!ap::Install())
        Log("enemies' aim: the aim turn's slot not taken");
    if (!tw::Install())
        Log("hit twist: the animation update hook not taken");
    if (!dg::Install())
        Log("dodges: the engage-target StartPath hooks not taken");
    if (!es::Install())
        Log("enemy speeds: some walk/run speed call sites not taken");
    HookCall(kHitMeSites[0], 0x0089a760, (void*)&HitMeHook<0>, &g_hitMeNext[0]);
    HookCall(kHitMeSites[1], 0x0089a760, (void*)&HitMeHook<1>, &g_hitMeNext[1]);
    HookCall(kHitMeSites[2], 0x0089a760, (void*)&HitMeHook<2>, &g_hitMeNext[2]);
    HookCall(kHitMeSites[3], 0x0089a760, (void*)&HitMeHook<3>, &g_hitMeNext[3]);
    HookCall(kHitMeSites[4], 0x0089a760, (void*)&HitMeHook<4>, &g_hitMeNext[4]);
    HookCall(kHitMeSites[5], 0x0089a760, (void*)&HitMeHook<5>, &g_hitMeNext[5]);
    // Actor::StartAttack's callers: QueueAttack, HandlePostAnimationActions (a queued attack), and
    // PlayerCharacter::CheckUserInputAttacks
    bool a = HookCall(0x0089390e, 0x00893a40, (void*)&StartAttackHook<0>, &g_startAttackNext[0]);
    bool b = HookCall(0x008ba7bf, 0x00893a40, (void*)&StartAttackHook<1>, &g_startAttackNext[1]);
    bool c = HookCall(0x00949cf1, 0x00893a40, (void*)&StartAttackHook<2>, &g_startAttackNext[2]);
    // HandlePostAnimationActions' TESObjectWEAP::Fire (fire on press)
    bool f = HookCall(0x008bade9, 0x00523150, (void*)&HpaFireHook, &g_hpaFireNext);
    // PlayerCharacter's Actor::DecreaseClipAmmo (fire on press: the ammo waits for the animation's fire key)
    bool rl = HookCall(0x0095de16, 0x008a89a0, (void*)&DecreaseClipHook, &g_decClipNext);
    return a && b && c && f && rl;
}
#ifdef NC_TESTBUS
// test bus: the shot verbs ("nc shot" stays in the core); 1 if handled
int Verb(const std::vector<std::string>& t)
{
    if (int r = sc::Verb(t))
        return r;
    // nc hitreact [on|off | blend SECONDS | lead SECONDS | play REF KF]: F4's flinches (hitreact.h): played, skipped and the last clip
    if (t[1] == "hitreact")
    {
        if (t.size() >= 5 && t[2] == "play")  // test: nc hitreact play REF characters\_male\nvcombat\hit\...kf
        {
            if (void* a = modlab::Target(t[3]))
                hr::QueueClip(a, t[4].c_str());
        }
        else if (t.size() >= 4 && t[2] == "lead")
            hr::g_blendLead = (float)atof(t[3].c_str());
        else if (t.size() >= 4 && t[2] == "blend")
            hr::g_blendOut = (float)atof(t[3].c_str());
        else if (t.size() >= 3)
            SS.hitReactions = t[2] == "on";
        hr::Status();
        return 1;
    }
    // nc deathanim [on|off]: F4's death animations (deathanim.h)
    if (t[1] == "deathanim")
    {
        if (t.size() >= 4 && t[2] == "settle")
            da::g_settleFrames = (UInt32)atoi(t[3].c_str()), da::g_carryFrames = 0;
        else if (t.size() >= 4 && t[2] == "carry")
            da::g_carryFrames = (UInt32)atoi(t[3].c_str());
        else if (t.size() >= 4 && t[2] == "push")
            da::g_push = (float)atof(t[3].c_str());
        else if (t.size() >= 4 && t[2] == "lift")
            da::g_lift = t[3] == "on";
        else if (t.size() >= 4 && t[2] == "hud")
            da::g_hud = t[3] == "on";
        else if (t.size() >= 4 && t[2] == "walls")
            da::g_walls = t[3] == "on";
        else if (t.size() >= 4 && t[2] == "clip")
            da::g_only = t[3] == "any" ? "" : t[3];
        else if (t.size() >= 3)
            da::g_on = t[2] == "on";
        da::Status();
        return 1;
    }
    // nc enemyspeed [on|off]: F4's walk and run speeds for armed people (enemyspeed.h)
    if (t[1] == "enemyspeed")
    {
        if (t.size() >= 3)
            es::g_on = t[2] == "on";
        es::Status();
        return 1;
    }
    // nc dodge [on|off | own on|off]: F4's dodge clips on New Vegas's dodges (dodge.h); own: the carried clip (dodge, hit
    // reaction, stagger) replaces New Vegas's own step instead of adding to it
    if (t[1] == "dodge")
    {
        if (t.size() >= 4 && t[2] == "own")
            dg::g_own = t[3] == "on";
        else if (t.size() >= 3)
            dg::g_on = t[2] == "on";
        dg::Status();
        return 1;
    }
    // nc aimpose REF: an actor's aim as drawn this frame, from its skeleton's world transforms: barrel (Weapon node +x)
    // pitch and yaw against the actor's heading, torso lean (pelvis -> Neck1) and head lean (Bip01 Head's +x), + forward
    // or up, degrees (13 Dec: checking aim up/down against New Vegas, anim/aimcheck2.py measures the same on the KFs)
    if (t[1] == "aimpose" && t.size() >= 3 && t[2] != "on" && t[2] != "off" && t[2] != "watch")
    {
        void* a = modlab::Target(t[2]);
        void* rs = a ? *(void**)((char*)a + 0x64) : nullptr;
        char* root = rs ? *(char**)((char*)rs + 0x14) : nullptr;
        auto node = [&](const char* n) { return root ? FindNodeIn(root, n) : nullptr; };
        char *wp = node("Weapon"), *pe = node("Bip01 Pelvis"), *nk = node("Bip01 Neck1"), *hd = node("Bip01 Head");
        if (!wp || !pe || !nk || !hd)
        {
            modlab::Out("aimpose %s: no skeleton", t[2].c_str());
            return 1;
        }
        const float z = Rot(a)[2], fx = sinf(z), fy = cosf(z);  // the actor's forward (New Vegas: +y at heading 0)
        auto col = [](char* n, int i, float* v) { float* m = (float*)(n + 0x68); v[0] = m[i]; v[1] = m[3 + i]; v[2] = m[6 + i]; };
        auto deg = [](float r) { return r * 57.29578f; };
        float b[3], h[3];
        col(wp, 0, b);
        col(hd, 0, h);
        float* p0 = (float*)(pe + 0x8C);
        float* p1 = (float*)(nk + 0x8C);
        float tv[3] = {p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]};
        auto fwd = [&](float* v) { return v[0] * fx + v[1] * fy; };
        auto side = [&](float* v) { return v[0] * fy - v[1] * fx; };
        float bl = sqrtf(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);
        modlab::Out("aimpose %s: barrel pitch %.1f yaw %.1f, torso lean %.1f, head lean %.1f", t[2].c_str(),
                    deg(asinf(b[2] / bl)), deg(atan2f(side(b), fwd(b))), deg(atan2f(fwd(tv), tv[2])), deg(atan2f(fwd(h), h[2])));
        return 1;
    }
    if (t[1] == "gunalert")
    {
        if (t.size() >= 3)
            ga::g_on = t[2] == "on";
        ga::Status();
        return true;
    }
    // nc legsdown [on|off]: F4's both legs crippled (downed.h)
    if (t[1] == "legsdown")
    {
        if (t.size() >= 3)
            dn::g_on = t[2] == "on";
        dn::Status();
        return 1;
    }
    if (t[1] == "shotaim")  // nc shotaim [on|off]: F4's rule for the player's shots (shotaim.h)
    {
        if (t.size() >= 3)
            aimray::g_on = t[2] == "on";
        modlab::Out("shotaim %s", aimray::g_on ? "on" : "off");
        return 1;
    }
    if (t[1] == "seqs" && t.size() >= 3)  // the clips an actor plays now, by slot, with state and weight
    {
        void* a = modlab::Target(t[2]);
        void* ad = a ? ((void*(__thiscall*)(void*))0x008b70d0)(a) : nullptr;
        std::string o;
        for (int i = 0; ad && i < 8; ++i)
            if (void* q = *(void**)((char*)ad + 0xE0 + 4 * i))
            {
                char b[200];
                float ease = *(float*)((char*)q + 0x50) - *(float*)((char*)q + 0x4C);  // the blend in or out under way (states 2, 3, 5)
                snprintf(b, sizeof b, " %d:%s/%d/%.2f/%.3f/x%.3f/%.3f", i, *(const char**)((char*)q + 8), *(int*)((char*)q + 0x44), *(float*)((char*)q + 0x1C), ease > -100.f && ease < 100.f ? ease : -1.f, *(float*)((char*)q + 0x28), *(float*)((char*)q + 0x30));  // its speed and its end key
                o += b;
            }
        modlab::Out("seqs %s:%s", t[2].c_str(), o.c_str());
        return 1;
    }
    // nc aimpose [on|off|watch]: enemies' aim turns the body as F4 does (aimpose.h)
    if (t[1] == "aimpose")
    {
        if (t.size() >= 3)
            ap::g_on = t[2] == "on", ap::g_watch = t[2] == "watch";
        ap::Status();
        return 1;
    }
    // nc hittwist [on|off | scale X]: F4's hit twist (hittwist.h)
    if (t[1] == "hittwist")
    {
        if (t.size() >= 4 && t[2] == "scale")
            tw::g_scale = (float)atof(t[3].c_str());
        else if (t.size() >= 3)
            tw::g_on = t[2] == "on";
        tw::Status();
        return 1;
    }
    // nc knockback [on|off]: F4's hit push (hitreact.h): pushes and skips
    if (t[1] == "knockback")
    {
        if (t.size() >= 3)
            kb::g_on = t[2] == "on";
        kb::Status();
        return 1;
    }
    // nc killforce [on|off]: item 6's kill force; prints the last kill's numbers
    if (t[1] == "killforce")
    {
        if (t.size() >= 4 && t[2] == "limb")
            SS.killHeadOnly = t[3] == "on";
        else if (t.size() >= 4 && t[2] == "anims")
            SS.killDeathAnims = t[3] == "on";
        else if (t.size() >= 4 && t[2] == "animforce")
            SS.killAnimForce = atoi(t[3].c_str());
        else if (t.size() >= 3)
            SS.killForce = t[2] == "on";
        modlab::Out("killforce %s (head-only x 1.5 %s; F4's death-animation roll %s, %u of the kills animated, force then %s): %u kills; last damage %.2f ranged %d, New Vegas's force %.3f, F4's %.3f (Havok "
                    "units; game to Havok x %.5f): %.0f against %.0f game units/s",
                    SS.killForce ? "on" : "off", SS.killHeadOnly ? "on" : "off", SS.killDeathAnims ? "on" : "off", g_killAnimated,
                    SS.killAnimForce == 1 ? "New Vegas's" : "none", g_kills, g_lastKill.damage, (int)g_lastKill.ranged,
                    g_lastKill.nvForce, g_lastKill.f4Force, g_lastKill.hkScale,
                    g_lastKill.hkScale > 0 ? g_lastKill.nvForce / g_lastKill.hkScale : 0.f,
                    g_lastKill.hkScale > 0 ? g_lastKill.f4Force / g_lastKill.hkScale : 0.f);
        return 1;
    }
    // nc stance [on|off] [bob on|off] [delay S]: the crouch (stance.h, called from movement.h; the
    // verb sits here because shot.h is included after movement.h)
    if (t[1] == "stance")
    {
        if (!mv::st::g_loaded)
            mv::st::LoadSettings();
        for (size_t i = 2; i < t.size(); ++i)
        {
            if (t[i] == "on" || t[i] == "off")
                mv::st::SS.enabled = t[i] == "on";
            else if (t[i] == "bob" && i + 1 < t.size())
                mv::st::SS.bob = t[++i] == "on";
            else if (t[i] == "delay" && i + 1 < t.size())
                mv::st::SS.startDelay = (float)atof(t[++i].c_str());
        }
        modlab::Out("stance %s (bob %s, delay %.3f s): %u crouches, %u stands; New Vegas's rest eye %.2f standing, %.2f "
                    "crouched", mv::st::SS.enabled ? "on" : "off", mv::st::SS.bob ? "on" : "off", mv::st::SS.startDelay,
                    mv::st::g_crouches, mv::st::g_stands, mv::st::g_restStand, mv::st::g_restCrouch);
        return 1;
    }
    // nc fireonpress [on|off]: item 8; prints its counters
    if (t[1] == "fireonpress")
    {
        if (t.size() >= 3)
            SS.fireOnPress = t[2] == "on";
        modlab::Out("fireonpress %s: %u shots on the press, %u late shots skipped, %u late shots let through, %d repeat attacks",
                    SS.fireOnPress ? "on" : "off", g_preFires, g_fireSkips, g_fireLate, g_preFireRepeats);
        return 1;
    }
    return 0;
}
// test bus values; true if handled
bool Value(void* /*actor*/, const std::string& /*prop*/, float& /*v*/) { return false; }
#endif
}  // namespace shot

void shot_OnPlayerFire() { shot::OnPlayerFire(); }
