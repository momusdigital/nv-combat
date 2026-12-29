// NV Combat: enemy hit reactions with Fallout 4's own flinches (10 Dec 2026). Included by
// nvcombat.cpp after camera.h (CalcStagger) and stagger.h (AttackerStagger); shot.h's HitReaction calls Queue, and
// shot::Frame calls Frame.
//
// Fallout 4 (decompiled + Actor::DoHitMe 0x140e01630's disassembly, measured on f4c 10 Dec: anim/hit_stats_f4.py):
// - DoHitMe sets the hit actor's graph variables cHitReactionDir (SetHitDirection 0x140e011c0: dir = fmod(heading -
//   angle to the attacker, 2 pi) / 2 pi, (int)(dir * 4 + 0.5) % 4: 0 Front, 1 Left, 2 Back, 3 Right) and
//   cHitReactionBodyPart (SetBodyPartHitGraphVariable 0x140da6c90: the hit BGSBodyPart's limb type), then, alive and
//   not knocked down: hit flag 16 -> Recoil; stagger magnitude > 0 -> Stagger (StaggerBehavior's big staggers);
//   else the player's hit (iStaggerAttackChance 100) -> Actor::Stagger(0, the directional hit action), which plays
//   HitReactionBehavior.hkx's flinch. NPCs hitting NPCs without a magnitude get none. Every hit, no delay (fPainDelay
//   is DoTriggerPain's pain line and timer, not the flinch): two shots 0.35 s apart flinched twice.
// - HitReactionBehavior.hkx (anim/hit_behavior.py): HitReactionStandingMSG picks by body part (0 Chest, 1 Head,
//   6 LeftArm, 8 RightArm, 10/23 LeftLeg, 13/24 RightLeg, else Chest), then by dir; the legs have one clip each.
//   Clips per grip folder (the hit actor's weapon): Weapon\Pistol, GripRifleStraight, GripShoulderFired, GripHeavy
//   (Front only, the rest the root's), and the Animations\ root.
// Here: the converted clips (anim/tp_build_hits.sh, built from the player's own F4 at install) under
// Data\meshes\characters\_male\nvcombat\hit\<grip>\Hit<Part><Dir>.kf, played on the hit actor by kNVSE's
// PlayAnimationPath (third-person body) the frame after the hit. Without the files the old New Vegas idle path runs.
// Staggers (magnitude > 0, any attacker): F4's Actor::Stagger sets staggerMagnitude and staggerDirection (SetHitDirection's
// 0-1 dir) and ActionStagger runs Fallout4.esm's idle tree CharacterWeaponStaggerRoot, whose first match sends the
// event StaggerBehavior.hkx turns into a clip (Animations\Stagger*.hkt):
//   dir in (0.33, 0.66) (hit from behind) and magnitude >= 2 -> StaggerForwardMedium; dir in (0.33, 0.66) ->
//   StaggerForwardSmall; magnitude >= 3 -> StaggerBackLarge; >= 2 -> StaggerBackMedium; else StaggerBackSmall.
// Blows (melee weapons, bare hands, a gun's butt) go the same way, [Shot] bMeleeStaggers.
//   APPROX(hit-twist): DoHitMe's procedural spine/head twist (HitReactionData, fHitReactionTimer 0.2) isn't ported.
//   APPROX(hit-scripted): "in a scripted animation" = furniture (sit/sleep state); idles don't stop it (F4's Stagger
//     checks none), and mods' kNVSE animations on the actor aren't seen.
// Actor::Stagger's gates (0x140da6a40) and the graph's (WeaponBehavior.hkx's wildcards; v2/review/ENEMY.md P5, P6). F4 plays
// the reaction only if
//   1. the actor isn't already staggering (actor+0x134 bit 0x200, set when one starts, cleared at the clip's end or after
//      fStaggerMaxDuration 3.0 s): here until the clip's end;
//   2. it is alive and not restrained (life state), standing (not in furniture, not knocked down);
//   3. the graph takes the event: a stagger from any state standing or sneaking, firing and reloading included; the limb
//      flinch from any state with the weapon drawn;
//   4. for a stagger, both legs work: every entry of both of Fallout4.esm's stagger trees asks for them, so a person with
//      one crippled leg is never staggered; for the limb flinch, at least one leg does.
// An ordinary bullet has magnitude 0 and plays nothing (Queue below). Live in F4 (12 Dec, the creator shooting a fighting
// raider): of 85 hits 2 flinched. [Shot] bFlinchGates=0 turns the gates off (every hit reacts).
// Movement: a stagger is animation-driven (StaggerState sets bAnimationDriven): its clip moves the body. A flinch isn't: the
// person keeps walking under it, the clip's own steps are thrown away ([Shot] bFlinchMoves=1 plays them, as until 24 Dec).

extern NVSEConsoleInterface* g_console;

namespace claw  // aiclaw.h: Fallout 4's deathclaws have their own reactions and deaths
{
bool Ours(void* a);
bool React(void* a, void* hit, bool play, int mag, bool limb);
const char* DeathClip(void* a);
}
namespace dg  // dodge.h: carries a hit reaction's or stagger's root motion (Frame below)
{
void Carry(void* a, const char* kf, float rate = 1.f, float in = .25f);
}
namespace hr
{
const char* kParts[6] = {"Chest", "Head", "LeftArm", "RightArm", "LeftLeg", "RightLeg"};
const char* kDirs[4] = {"Front", "Left", "Back", "Right"};

// New Vegas's hit location (ActorHitData +0x10: -1 none, 0 torso, 1-2 head, 3-4 left arm, 5-6 right arm, 7-9 left
// leg, 10-12 right leg, 13 brain, 14 weapon) to F4's part
int Part(int limb)
{
    if (limb == 1 || limb == 2 || limb == 13) return 1;
    if (limb == 3 || limb == 4) return 2;
    if (limb == 5 || limb == 6) return 3;
    if (limb >= 7 && limb <= 9) return 4;
    if (limb >= 10 && limb <= 12) return 5;
    return 0;
}

// F4's SetHitDirection: staggerDirection 0-1 (0 the attacker ahead, 0.5 behind), and cHitReactionDir from it:
// 0 Front, 1 Left, 2 Back, 3 Right (angles clockwise from +y in both games)
double DirF(void* target, void* attacker)
{
    float* tp = Pos(target), *ap = Pos(attacker);
    double to = atan2((double)ap[0] - tp[0], (double)ap[1] - tp[1]);
    double d = fmod((double)Rot(target)[2] - to, 6.283185307179586);
    if (d < 0) d += 6.283185307179586;
    return d / 6.283185307179586;
}
int Dir(double dirf) { return (int)(dirf * 4.0 + 0.5) % 4; }

// CharacterWeaponStaggerRoot's pick (Fallout4.esm IDLE conditions, first match in tree order)
// CharacterMeleeStaggerRoot (a melee weapon or bare hands out): the same, and a person recoiling from a block goes back Medium,
// Large from 2 on. CharacterMTStaggerRoot (nothing drawn): the first again, with the relaxed stance's clips
const char* StaggerClip(int mag, double dirf, bool recoiling)
{
    bool behind = dirf > 0.33 && dirf < 0.66;
    if (behind)
        return mag >= 2 ? "StaggerForwardMedium" : "StaggerForwardSmall";
    if (recoiling)
        return mag >= 2 ? "StaggerBackLarge" : "StaggerBackMedium";
    return mag >= 3 ? "StaggerBackLarge" : mag >= 2 ? "StaggerBackMedium" : "StaggerBackSmall";
}

struct Pending { void* actor; std::string kf; int part, dir, mag; UInt32 id; };
std::vector<Pending> g_queue;
void QueueClip(void* actor, const char* kf) { g_queue.push_back({actor, kf, -1, -1, -1, FormID(actor)}); }  // nc hitreact play
// APPROX(hit-blend-out): a flinch eases out into New Vegas's own pose over the last g_blendOut seconds of the clip
// (kNVSE DeactivateAnim with that ease-out time). F4 plays each hit clip to its end (HitReactionBehavior.hkx: its only
// clip triggers, stumbleStop and ReevaluateGraphState, sit at the clip's end) and blends back to RifleDrawnDefault_SM in
// 0.1 s, a stance its clips end in (v2/review/ENEMY.md: in fact it cuts, 0 s; the ease is the creator's choice). New Vegas's pose isn't F4's: played to the end with kNVSE's default ease, the body
// held F4's bent-knee pose and then jumped back (13 Dec, audit/COMBAT_ANIMS.md). Staggers end as before.
struct Ending { UInt32 id; void* actor; std::string kf; double at, ease; };
std::vector<Ending> g_ending;
float g_blendOut = 0.5f;  // [Shot] fHitReactBlendOut, seconds; 0 = the clip plays to its end (kNVSE's default ease)
UInt32 g_blendedOut = 0;
// The ease ends this long before the clip's end ([Shot] fHitReactBlendLead; nc hitreact lead S): an ease that ended on
// the clip's last frame jumped back to F4's end pose for a frame and blended out again (16 u at the head, the lab 13 Dec).
float g_blendLead = 0.3f;
std::map<void*, double> g_track;  // actors whose head the probe follows (until the time here)
std::map<std::string, bool> g_have;
// not the player's hit, dead, knocked, furniture, idle (unused), and Stagger's gates: already reacting, moving, busy
UInt32 g_played = 0, g_skipped[10] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
std::map<void*, double> g_busyUntil;      // gate 1: the time (ms) the actor's last reaction ends
std::map<std::string, float> g_clipSec;   // the clips' lengths
int g_gates = -1;

// the clip caches' key: the path lowercased (FindFirstFile's case and the code's names differ)
std::string ClipKey(const std::string& kf)
{
    std::string k = kf;
    for (char& c : k)
        c = (char)tolower((unsigned char)c);
    return k;
}
bool g_scanned = false;  // Warm listed every installed clip: a name not in g_have isn't there (no disk call in play)

// A converted clip's length: its NiControllerSequence's stop - start time (NIF 20.2.0.7, Bethesda version 34; the
// layout checked against pyffi on all 95 installed clips, 12 Dec). F4's 3.0 s timer if the file can't be read.
float ClipSec(const std::string& kf)
{
    auto it = g_clipSec.find(ClipKey(kf));
    if (it != g_clipSec.end())
        return it->second;
    float sec = 3.0f;
    if (g_scanned)
        return sec;  // not installed (Warm read every clip there is)
    std::vector<unsigned char> b;
    if (FILE* f = fopen(("Data\\meshes\\" + kf).c_str(), "rb"))
    {
        unsigned char tmp[16384];
        size_t n;
        while ((n = fread(tmp, 1, sizeof tmp, f)) > 0 && b.size() < (1u << 24))
            b.insert(b.end(), tmp, tmp + n);
        fclose(f);
    }
    size_t o = 0, z = b.size();
    auto u32 = [&](size_t at) { UInt32 v = 0; if (at + 4 <= z) memcpy(&v, &b[at], 4); return v; };
    bool ok = false;
    while (o < z && b[o] != '\n') ++o;
    ++o;
    if (o + 17 <= z && u32(o) == 0x14020007)
    {
        UInt32 nb = u32(o + 9);
        o += 17;                               // version, endian, user version, blocks, Bethesda version
        for (int i = 0; i < 3 && o < z; ++i)   // export info: three short strings
            o += 1 + b[o];
        UInt16 nt = o + 2 <= z ? (UInt16)(b[o] | (b[o + 1] << 8)) : 0;
        o += 2;
        std::vector<std::string> types;
        for (UInt16 i = 0; i < nt && o + 4 <= z; ++i)
        {
            UInt32 l = u32(o);
            if (o + 4 + l > z) break;
            types.push_back(std::string((char*)&b[o + 4], l));
            o += 4 + l;
        }
        size_t idx = o, sizes = o + 2 * nb;
        o = sizes + 4 * nb;
        UInt32 ns = u32(o);
        o += 8;
        for (UInt32 i = 0; i < ns && o + 4 <= z; ++i)
            o += 4 + u32(o);
        o += 4 + 4 * u32(o);                   // groups
        for (UInt32 i = 0; i < nb && o < z && idx + 2 * i + 2 <= z; ++i)
        {
            UInt16 t = (UInt16)(b[idx + 2 * i] | (b[idx + 2 * i + 1] << 8));
            if (t < types.size() && types[t] == "NiControllerSequence")
            {
                size_t q = o + 4;              // name
                UInt32 n = u32(q);
                q += 8 + 29 * (size_t)n + 16;  // count, grow-by, controlled blocks, weight, text keys, cycle, freq
                if (q + 8 <= z)
                {
                    float st, sp;
                    memcpy(&st, &b[q], 4);
                    memcpy(&sp, &b[q + 4], 4);
                    if (sp > st && sp - st < 30.f)
                        sec = sp - st, ok = true;
                }
                break;
            }
            o += u32(sizes + 4 * i);
        }
    }
    if (g_probe)
        fprintf(g_probe, "hitclip\t%s\t%.3f\t%d\n", kf.c_str(), sec, ok ? 1 : 0);
    g_clipSec[ClipKey(kf)] = sec;
    return sec;
}
std::string g_last;

// Gate 1's length: the clip's, at the speed F4 plays it (anim/build_all.py builds the flinches at HitReactionBehavior's
// 1.5), at most fStaggerMaxDuration 3.0. F4 live (12 Dec): magnitude 1 0.39-0.63 s (StaggerBackSmall 0.6), a crippled limb
// 1.63-1.73 s (the leg flinches run 1.73 and 1.77 at speed 1).
float BusySec(const std::string& kf) { return std::min(ClipSec(kf), 3.0f); }
bool g_flinchMoves = false;  // [Shot] bFlinchMoves
bool g_melee = true;         // [Shot] bMeleeStaggers

bool Have(const std::string& kf)
{
    auto it = g_have.find(ClipKey(kf));
    if (it != g_have.end())
        return it->second;
    if (g_scanned)
        return false;  // Warm listed every installed clip
    std::string p = "Data\\meshes\\" + kf;
    bool ok = GetFileAttributesA(p.c_str()) != INVALID_FILE_ATTRIBUTES;
    g_have[ClipKey(kf)] = ok;
    return ok;
}

// Actor +0x108: 0 alive, 1 dying, 2 dead, 3 unconscious, 5 restrained
UInt32 LifeState(void* actor) { return *(UInt32*)((char*)actor + 0x108); }

void* Root3D(void* ref)
{
    void* rs = *(void**)((char*)ref + 0x64);
    return rs ? *(void**)((char*)rs + 0x14) : nullptr;
}

// From shot.h's HitReaction (a gun's hit on a living NPC): true when F4's clips are installed (then the old New Vegas
// idle path is skipped). play false (bHitReactions off, a probe running): the choice is logged, nothing plays.
// What F4 plays on a person hit by a gun (re-audited 13 Dec, when people flinched all the time:
// Fallout4.esm's idle tree and WeaponBehavior.hkx read, audit/AUDIT.md "Flinches, re-audited"):
// - an ordinary hit (magnitude 0) runs ActionStumbleStart (0003F219). Its one human idle, RaiderStumbleStart
//   (0003F21B), wants GetMovementSpeed > 60 and not SynthGen1Race, sends no graph event (no ENAM) and has no children;
//   Stagger's gate 2 refuses it anyway while movement is animation-driven (F4's locomotion). So no flinch: the hit
//   twist (hittwist.h) is what shows. F4 live: 2 of 85 hits reacted. APPROX(hit-stumble);
// - a hit that cripples a limb (DoHitMe+0x12c5) runs Actor::Stagger(4, ActionLimbCritical): default object 151
//   (+0x4d8), idle RaiderLimbCritical (0002CBA5: RightMobilityCondition != 0 OR LeftMobilityCondition != 0) sends
//   hitReactionStart, a local wildcard of WeaponBehavior's RifleSprintSM (any gun-drawn state) to HitReaction:
//   HitReactionBehavior's clip by body part and direction (our flinch clips), not a stagger clip. Gate 2 skipped
//   (magnitude > 0), gate 3 = that wildcard (no New Vegas action check); gate 1 (still reacting) stands.
// limb: this is that crippling hit (explosion.h).
bool Queue(void* actor, void* hit, bool play, int forceMag, bool limb)
{
    if (life::g_knvse && claw::Ours(actor))
        return claw::React(actor, hit, play, forceMag, limb);
    if (!life::g_knvse || !dn::Person(actor))
        return false;  // creatures keep New Vegas's own reactions
    std::string probe = "characters\\_male\\nvcombat\\hit\\root\\HitChestFront.kf";
    if (!Have(probe))
        return false;
    void* attacker = *(void**)hit;
    bool blow = stg::Blow(hit);
    int mag = attacker ? cam::CalcStagger(attacker, actor, stg::AttackerStagger(attacker, blow ? 1 : 0, hit)) : 0;
    if (attacker && blow)
        mag = stg::Blocked(mag, attacker, actor, hit);
    if (attacker && stg::g_lastGun)
        mag = 0;  // F4: a gun's hit carries flag 14, no stagger; the player's hit still flinches (stagger.h g_lastGun)
    if (forceMag >= 0)
        mag = forceMag;  // explosion.h: a crippling hit's magnitude 4, or an explosion's own stagger
    int why = -1;
    if (!attacker || (attacker != Player() && mag <= 0))
        why = 0;  // F4: only the player's hit flinches without a magnitude; a magnitude staggers for anyone
    else if ((LifeState(actor) != 0 && !(S.testRun && LifeState(actor) == 5)) || mv::AV(actor, 16) <= 0.f || da::IsDying(actor))
        why = 1;  // dying, dead, unconscious or restrained (5; the lab's targets are held that way, a test run takes them)
    else
    {
        void* proc = *(void**)((char*)actor + 0x68);
        UInt32* vt = proc ? *(UInt32**)proc : nullptr;
        if (!vt)
            why = 1;
        else if (((UInt8(__thiscall*)(void*))vt[0x103])(proc) != 0)  // knock state (BaseProcess slot 0x103)
            why = 2;
        else if (((UInt32(__thiscall*)(void*))vt[0x12F])(proc) != 0)  // sit/sleep state (slot 0x12F)
            why = 3;
        // an idle playing (slot 0xE3) does not stop it: F4's Stagger checks none, and New Vegas's people stand in
        // ambient idles (in the lab, 10 Dec: a take skipped every hit for this); logged in the hitpick row
    }
    if (g_gates < 0)
        g_gates = IniBool("Shot", "bFlinchGates", true) ? 1 : 0;
    double nowg = NowMs();
    if (why < 0 && g_gates)
    {
        auto bu = g_busyUntil.find(actor);
        if (bu != g_busyUntil.end() && nowg < bu->second)
            why = 5;  // gate 1: still in its last reaction
        else if (mag <= 0)
            why = 8;  // an ordinary gun hit: F4's ActionStumbleStart plays nothing on a person (above)
        else if (limb && mv::AV(actor, 29) <= 0.f && mv::AV(actor, 30) <= 0.f)
            why = 9;  // RaiderLimbCritical's condition: both legs crippled (downed.h's fall instead)
        else if (!limb && (mv::AV(actor, 29) <= 0.f || mv::AV(actor, 30) <= 0.f))
            why = 7;  // the stagger trees' condition: a crippled leg
    }
    double dirf = attacker ? DirF(actor, attacker) : 0.0;
    int part = Part(*(SInt32*)((char*)hit + 0x10)), dir = Dir(dirf);
    char kf[160];
    bool drawn = WeaponDrawnNC(actor);
    const char* grip = stg::Grip(actor, drawn);
    if (mag > 0 && !limb)
        snprintf(kf, sizeof kf, "characters\\_male\\nvcombat\\hit\\%s\\%s.kf", grip,
                 StaggerClip(mag, dirf, drawn && stg::Melee(actor) && ((int(__thiscall*)(void*))0x008a7570)(actor) == 8));  // 8: recoil
    else  // the flinch
        snprintf(kf, sizeof kf, "characters\\_male\\nvcombat\\hit\\%s\\Hit%s%s.kf", grip, kParts[part],
                 part >= 4 ? "Front" : kDirs[dir]);
    double now = NowMs();
    if (g_probe)
    {
        void* proc = *(void**)((char*)actor + 0x68);
        void* idle = proc && *(UInt32**)proc ? ((void*(__thiscall*)(void*))(*(UInt32**)proc)[0xE3])(proc) : nullptr;
        fprintf(g_probe, "hitpick\t%u\t%.1f\t%08X\t%d\t%d\t%d\t%d\t%s\t%d\t%08X\t%.3f\t%d\t%d\n", g_frame + 1, now, FormID(actor),
                *(SInt32*)((char*)hit + 0x10), part, dir, mag, kf + 30, why, idle ? FormID(idle) : 0, dirf, attacker ? (int)cam::Level(attacker) : -1,
                (int)cam::Level(actor));
        g_track[actor] = now + 2600.0;
    }
    if (attacker == Player() && play)
    {
        // every 10th hit of the player's: the running tally in NVCombat.log, in every build (the creator's play,
        // 12 Dec: "it felt like i was constantly causing enemies to flinch or staggered"; the log says how often)
        static UInt32 n = 0, played = 0, skip[10] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        ++n;
        if (why < 0)
            ++played;
        else if (why < 10)
            ++skip[why];
        if (n % 10 == 0)
            Log("hits by the player: %u, flinches played %u; skipped: %u dead, %u knocked, %u sitting, %u still reacting, "
                "%u moving, %u in another action, %u ordinary hits (F4: no flinch), %u both legs down; knockback pushes %u",
                n, played, skip[1], skip[2], skip[3], skip[5], skip[6], skip[7], skip[8], skip[9], kb::g_pushes);
    }
    if (why >= 0)
    {
        ++g_skipped[why];
        return true;
    }
    if (play)
    {
        g_queue.push_back({actor, kf, part, dir, mag, FormID(actor)});
        if (g_busyUntil.size() > 64)
            life::EraseIf(g_busyUntil, [&](auto& x) { return x.second < nowg; });
        g_busyUntil[actor] = nowg + 1000.0 * BusySec(kf);
    }
    return true;
}

// The first play of a clip stalled its frame on the lab (10 Dec: 120 and 860 ms while kNVSE opened the loose .kf);
// once in the world every installed clip is read through once, so the file system has them before the first hit.
bool g_warm = false;
double g_warmMs = 0;
void Warm()
{
    g_warm = true;
    double t0 = WallMs();
    WIN32_FIND_DATAA gd, fd;
    // deathanim.h's clips (F4's death animations, 13 Dec) in the same caches
    HANDLE dh = FindFirstFileA("Data\\meshes\\characters\\_male\\nvcombat\\death\\*.kf", &fd);
    if (dh != INVALID_HANDLE_VALUE)
    {
        do
        {
            std::string rel = std::string("characters\\_male\\nvcombat\\death\\") + fd.cFileName;
            g_have[ClipKey(rel)] = true;
            ClipSec(rel);
        } while (FindNextFileA(dh, &fd));
        FindClose(dh);
    }
    HANDLE g = FindFirstFileA("Data\\meshes\\characters\\_male\\nvcombat\\hit\\*", &gd);
    if (g == INVALID_HANDLE_VALUE)
    {
        g_scanned = true;
        g_warmMs = WallMs() - t0;
        return;
    }
    do
    {
        if (!(gd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || gd.cFileName[0] == '.')
            continue;
        std::string dir = std::string("Data\\meshes\\characters\\_male\\nvcombat\\hit\\") + gd.cFileName + "\\";
        HANDLE f = FindFirstFileA((dir + "*.kf").c_str(), &fd);
        if (f == INVALID_HANDLE_VALUE)
            continue;
        do
        {
            // its length and presence cached too: no file call for a clip in play (12 Dec: under Proton one open
            // held a frame 490 ms on the play copy)
            std::string rel = std::string("characters\\_male\\nvcombat\\hit\\") + gd.cFileName + "\\" + fd.cFileName;
            g_have[ClipKey(rel)] = true;
            ClipSec(rel);
        } while (FindNextFileA(f, &fd));
        FindClose(f);
    } while (FindNextFileA(g, &gd));
    FindClose(g);
    g_scanned = true;
    g_warmMs = WallMs() - t0;
}

void Frame()
{
    xp::Load();  // explosion.h: the table and the knockdown flags, once the data is in
    if (!g_warm)
        Warm();
    for (auto& q : g_queue)
    {
        if (!g_console || !Have(q.kf) || LookupForm(q.id) != q.actor)
            continue;
        char line[256];
        snprintf(line, sizeof line, "PlayAnimationPath \"%s\" 0", q.kf.c_str());  // 0: the third-person body
        if (lean::Holds(q.actor))  // from a lean to the standing clip in 0.2 s looked cut (the creator, 26 Dec); standing people keep it
            sm::Fade(q.actor, .35f);
        g_console->RunScriptLine2(line, (TESObjectREFR*)q.actor, true);
        bool flinch = q.kf.find("\\Stagger") == std::string::npos;
        if (!flinch || g_flinchMoves)
            dg::Carry(q.actor, q.kf.c_str());  // the clip's root motion moves the actor, New Vegas's walk doesn't (dodge.h)
        g_ending.erase(std::remove_if(g_ending.begin(), g_ending.end(), [&](const Ending& e) { return e.actor == q.actor; }),
                       g_ending.end());  // a new play restarts the clip
        if (g_blendOut > 0.f && flinch)
        {
            // the creator's ease was set on clips playing at two thirds of F4's speed (about 1.55 s): in proportion now
            double len = ClipSec(q.kf), part = std::min(1.0, len / 1.55);
            double ease = std::min(g_blendOut * part, len * 0.5);
            g_ending.push_back({FormID(q.actor), q.actor, q.kf, NowMs() + 1000.0 * std::max(0.0, len - ease - g_blendLead * part), ease});
        }
        ++g_played;
        g_last = q.kf.substr(30);
        if (g_probe)
            fprintf(g_probe, "react\t%u\t%.1f\t%08X\t%s\t%d\t%d\t%d\n", g_frame, NowMs(), FormID(q.actor),
                    g_last.c_str(), q.part, q.dir, q.mag);
    }
    g_queue.clear();
    if (!g_ending.empty())
    {
        double now = NowMs();
        for (auto it = g_ending.begin(); it != g_ending.end();)
        {
            if (now < it->at)
            {
                ++it;
                continue;
            }
            void* a = LookupForm(it->id);
            UInt32 life = a == it->actor ? LifeState(a) : 1;
            if (g_console && (life == 0 || life == 5))  // alive (5: restrained); a dying body keeps its pose
            {
                char line[256];
                snprintf(line, sizeof line, "DeactivateAnim \"%s\" %.3f", it->kf.c_str(), it->ease);
                g_console->RunScriptLine2(line, (TESObjectREFR*)a, true);
                ++g_blendedOut;
                if (g_probe)
                    fprintf(g_probe, "reactout\t%u\t%.1f\t%08X\t%s\n", g_frame, now, it->id, it->kf.substr(30).c_str());
            }
            it = g_ending.erase(it);
        }
    }
    if (!g_probe || g_track.empty())
        return;
    double now = NowMs();
    for (auto it = g_track.begin(); it != g_track.end();)
    {
        void* a = it->first;
        void* root = now < it->second ? Root3D(a) : nullptr;
        void* head = root ? cam::FindNode(root, "Bip01 Head") : nullptr;
        if (!head)
        {
            it = g_track.erase(it);
            continue;
        }
        float* h = (float*)((char*)head + 0x8C);  // world translation
        float* p = Pos(a);
        fprintf(g_probe, "hbone\t%u\t%.1f\t%08X\t%.2f\t%.2f\t%.2f\t%.2f\t%.2f\t%.2f\t%.4f\n", g_frame, now, FormID(a),
                h[0], h[1], h[2], p[0], p[1], p[2], Rot(a)[2]);
        ++it;
    }
}
#ifdef NC_TESTBUS
void Status()
{
    modlab::Out("hitreact %s (blend out %.2f s, %u blended): F4 clips %s; %u played (last %s); skipped: %u not the player's hit, %u dead, %u knocked, "
                "%u furniture, %u idle; gates %s: %u still reacting, %u moving, %u staggers with a crippled leg, %u ordinary hits, %u both legs down; clips read in %.0f ms", shot::SS.hitReactions ? "on" : "off", g_blendOut, g_blendedOut,
                Have("characters\\_male\\nvcombat\\hit\\root\\HitChestFront.kf") ? "installed" : "missing", g_played,
                g_last.c_str(), g_skipped[0], g_skipped[1], g_skipped[2], g_skipped[3], g_skipped[4], g_gates == 0 ? "off" : "on",
                g_skipped[5], g_skipped[6], g_skipped[7], g_skipped[8], g_skipped[9], g_warmMs);
}
#else
void Status() {}
#endif
}  // namespace hr

// Fallout 4's hit knockback (audit gap 2, read 12 Dec from the plain exe's Actor::DoHitMe 0x140e01630+0x1458..0x15b4,
// CombatFormulas::GetKnockbackSpeed 0x140660660, bhkCharacterController::SetVelocityModifier 0x141d9a6c0,
// ApplyVelocityMod 0x141d9a750 and IntegrateStep 0x141d9dd50). After the damage, a hit that wasn't blocked
// (HitData fPercentBlocked +0xa0 <= 0) pushes the target unless:
//   - the hit came from a projectile (the HitData's source reference IsProjectile, vtable +0x5b0): bullets, arrows,
//     missiles and grenades in flight never push; explosions and melee do (f4c 12 Dec: 3 pushes for a grenade's 3 hits,
//     none for 11 bullet hits; the lab: the punch pushed 5.7 units, F4's numbers give 5.5);
//   - its race is flagged not pushable (bit 0x400), or it's in a
//     synchronized scene (paired killmove), or actor+0x43c bit 14 (APPROX(kb-actor-flag): not read; here not checked).
// Speed: the hit's fPushBack (+0xb8) if > 0, else (fKnockbackDamageBase 50 + fKnockbackDamageMult 5 x the hit's total
// damage) x (fKnockbackAgilBase 1 + fKnockbackAgilMult -0.008 x 50: a constant, the target's Agility isn't read),
// capped at fKnockbackForceMax 128 (perk entry point 0x68 can change it: none here), along the attacker-to-target line
// (the hit point without an attacker). SetVelocityModifier keeps it for fKnockbackTime 0.3 s; each physics step adds
// speed x time left / 0.3 to the controller's velocity, so the push fades from full to nothing over 0.3 s (about
// 19 units at 128), on the ground or swimming (the in-air state doesn't apply it). It only replaces a smaller push.
// Here: New Vegas's ActorHitData (+0x00 attacker, +0x08 projectile or explosion, +0x14 health damage, +0x58 flags,
// 1 = blocked); the push is added to Actor::Move's step (every character's, Character / Creature vtables +0x250, and
// the player's in movement.h) while not in the air. [Combat] bKnockback=0 turns it off.
namespace dg  // dodge.h: the dodge's root motion, added in the same Actor::Move hook
{
void Apply(void* actor, float dt, float* v);
void Carry(void* a, const char* kf, float rate, float in);
}
namespace kb
{
struct Push { float vx, vy, left, total, sx, sy, ax, ay; UInt32 id; };  // + start place and what was added (the kbend row)
std::map<void*, Push> g_push;
UInt32 g_charMoveNext = mv::kActorMove, g_creaMoveNext = mv::kActorMove;
UInt32 g_pushes = 0, g_skipProj = 0, g_skipBlocked = 0;
bool g_on = true;
float g_time = 0.3f, g_max = 128.f, g_base = 50.f, g_mult = 5.f, g_agil = 1.f - 0.008f * 50.f;

// New Vegas refs: a projectile reference's form type (TESForm +0x04) is 0x3D-0x40 (missile, grenade, beam, flame);
// the lab 12 Dec (audit/gates_nv_take.py, the hitkb row's vtable named by the exe's RTTI): a 10mm bullet's source read
// 0x3D, class MissileProjectile; a frag grenade's explosion 0x3A, class Explosion; a punch has no source
bool IsProjectileRef(void* ref)
{
    if (!ref)
        return false;
    UInt8 t = *(UInt8*)((char*)ref + 0x04);
    return t >= 0x3D && t <= 0x40;
}

void OnHit(void* actor, void* hit)
{
    if (!g_on || mv::AV(actor, 16) <= 0.f)
        return;
    void* attacker = *(void**)hit;
    void* source = *(void**)((char*)hit + 0x08);
    UInt32 flags = *(UInt32*)((char*)hit + 0x58);
    float dmg = *(float*)((char*)hit + 0x14);
    bool proj = IsProjectileRef(source);
    if (g_probe)
        fprintf(g_probe, "hitkb\t%u\t%.1f\t%08X\t%08X\t%02X\t%X\t%.2f\t%08X\n", g_frame + 1, NowMs(), FormID(actor),
                source ? FormID(source) : 0, source ? *(UInt8*)((char*)source + 0x04) : 0, flags, dmg,
                source ? *(UInt32*)source : 0);  // + the source's vtable (its class)
    if (proj)
    {
        ++g_skipProj;
        return;
    }
    if (flags & 1)
    {
        ++g_skipBlocked;
        return;
    }
    float* tp = Pos(actor);
    const float* from = attacker ? Pos(attacker) : (const float*)((char*)hit + 0x38);  // else the hit point
    float dx = tp[0] - from[0], dy = tp[1] - from[1], dz = tp[2] - from[2];
    float len = sqrtf(dx * dx + dy * dy + dz * dz);
    if (len < 1e-3f)
        return;
    float speed = std::min(g_max, (g_base + g_mult * (float)(int)dmg) * g_agil);  // F4 cuts the damage to whole
    float vx = dx / len * speed, vy = dy / len * speed;
    auto it = g_push.find(actor);
    if (it != g_push.end() && it->second.left > 0.f)
    {
        float cur = (it->second.vx * it->second.vx + it->second.vy * it->second.vy);
        if (vx * vx + vy * vy <= cur)
            return;  // SetVelocityModifier keeps the bigger push
    }
    g_push[actor] = {vx, vy, g_time, g_time, tp[0], tp[1], 0.f, 0.f, FormID(actor)};
    ++g_pushes;
}

void Apply(void* actor, float dt, float* v)
{
    if (g_push.empty() || !v || dt <= 0.f || dt > 0.5f)
        return;
    auto it = g_push.find(actor);
    if (it == g_push.end())
        return;
    Push& p = it->second;
    void* cc = mv::CharController(actor);
    bool air = cc && *(float*)((char*)cc + 0x548) > 0.f;
    if (!air)
    {
        // v is the actor's own frame (x right, y forward): MobileObject::Move (0x0092f260) turns it by the heading
        // itself, so the world push is turned into it (13 Dec; before, the push went out turned by the heading twice)
        float k = p.left / p.total;
        float wx = p.vx * k * dt, wy = p.vy * k * dt;
        float z = *(float*)((char*)actor + 0x2C), c = cosf(z), sn = sinf(z);
        v[0] += wx * c - wy * sn;
        v[1] += wx * sn + wy * c;
        p.ax += wx;
        p.ay += wy;
    }
    p.left -= dt;
    if (p.left <= 0.f)
    {
        if (g_probe)
        {
            float* q = Pos(actor);
            fprintf(g_probe, "kbend\t%u\t%.1f\t%08X\t%.2f\t%.2f\t%.2f\t%.2f\n", g_frame + 1, NowMs(), FormID(actor),
                    q[0] - p.sx, q[1] - p.sy, p.ax, p.ay);  // moved (x, y) against pushed (x, y)
        }
        g_push.erase(it);
    }
}

// How fast each person's own animated step carries it (units/s across the ground), noted as New Vegas hands the step over
// and before anything of ours changes it: what F4's GetMovementSpeed reads (Actor::DoGetMovementSpeed 0x140dc3160 ->
// AIProcess::GetAnimationSpeed 0x140e73970). A fixed table: the moves may run on the AI's thread. (The controller's velocity, +0x4F0,
// was read before 25 Dec: New Vegas fills it only in some of its states, and it held 2.9e15 once.)
struct Step
{
    void* actor;
    UInt32 frame;
    float speed;
};
Step g_steps[256];
Step& StepSlot(void* a) { return g_steps[(UInt32(a) >> 4) * 2654435761u >> 24]; }
float OwnSpeed(void* a)
{
    Step& s = StepSlot(a);
    return s.actor == a && g_frame - s.frame <= 3 ? s.speed : 0.f;
}

int __fastcall CharMoveHook(void* self, void* /*edx*/, float dt, float* v, UInt32 flags)
{
    if (v && dt > 0.f)
        StepSlot(self) = {self, g_frame, sqrtf(v[0] * v[0] + v[1] * v[1]) / dt};
    dn::Hold(self, v);       // floored with both legs crippled: no step of its own (downed.h); a push still moves it
    lean::Hold(self, dt, v);  // in cover: only to his place (lean.h)
    dg::Apply(self, dt, v);  // then: a carried clip replaces New Vegas's step, the knockback push then adds on top
    Apply(self, dt, v);
    return ((int(__thiscall*)(void*, float, float*, UInt32))g_charMoveNext)(self, dt, v, flags);
}
}  // namespace kb
namespace claw
{
void HoldOff(void* a, float dt, float* v);
}
namespace kb
{
int __fastcall CreaMoveHook(void* self, void* /*edx*/, float dt, float* v, UInt32 flags)
{
    if (v && dt > 0.f)
        StepSlot(self) = {self, g_frame, sqrtf(v[0] * v[0] + v[1] * v[1]) / dt};
    dg::Apply(self, dt, v);  // a carried clip (claw.h)
    Apply(self, dt, v);
    claw::HoldOff(self, dt, v);  // its head stays out of the player's eyes (claw.h)
    return ((int(__thiscall*)(void*, float, float*, UInt32))g_creaMoveNext)(self, dt, v, flags);
}

bool Install()
{
    g_on = IniBool("Combat", "bKnockback", true);
    bool a = mv::HookVtable(0x01086CBC, mv::kActorMove, (void*)&CharMoveHook, &g_charMoveNext);  // Character
    bool b = mv::HookVtable(0x010872FC, mv::kActorMove, (void*)&CreaMoveHook, &g_creaMoveNext);  // Creature
    return a && b;
}

#ifdef NC_TESTBUS
void Status()
{
    modlab::Out("knockback %s: %u pushes, %u projectile hits skipped, %u blocked; %u pushing now", g_on ? "on" : "off",
                g_pushes, g_skipProj, g_skipBlocked, (unsigned)g_push.size());
}
#else
void Status() {}
#endif
}  // namespace kb
