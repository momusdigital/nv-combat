// P6 camera feel: camera shake on taking hits (plan item 4), weapon sway (item 7) and the sprint pose. Notes and measurements: cam/NOTES.md.
// Included by nvcombat.cpp after movement.h and shot.h; the core calls each function below. INI section [Camera] in NVCombat.ini.
//
// Hook sites taken here (nothing else in NV Combat uses them; checked 10 Dec against movement.h, shot.h, melee.h and
// the core):
//   0x0108AD74  PlayerCharacter's vtable +0x338: Actor's damage step (0x0089d6f0, thiscall(damage, limb damage,
//               attacker)), which Actor::HitMe calls on every hit that does damage. Only the player's vtable: NPCs never
//               come here. (shot.h owns HitMe's six callers; this is one level down.)
//   0x009AD2F6  Explosion (0x009acd60) -> New Vegas's ShakeCamera (0x008d1960, "UpdateDistanceFade" in the decomp)
//   0x0094BCDC  PlayerCharacter::UpdateCamera (0x0094ae40) -> UpdateCameraShake (0x008d1b30): the shake's rotation,
//               for the shakes NV Combat starts, from our F4-sized curve instead of New Vegas's CameraShake.nif
//   0x0094BE00  PlayerCharacter::UpdateCamera -> NiAVObject::Update (0x00a59c60) on the camera root, its last update:
//               the first-person skeleton is animated by then and the frame is drawn after it.
// Cover peeking (cover.h, task c) takes no hook of its own: its move goes into movement.h's Actor::Move hook (the
// core calls cover::MoveAdd), the sights and the crouch go through the input poll (cam::OnPoll below).
// The sprint pose takes no hook of its own: it reads movement.h's mv_Sprinting() in the 0x0094BE00 step.
// The first-person FOV takes no hook either: the same step writes the setting fDefault1stPersonFOV (0x01203168), which
// New Vegas's UpdateScopeZoom and the core's sights ease read (ApplyFov1st).
// Not taken: 0x0094BDC2 / 0x0094BDD5 (the camera root's SetTranslate / SetRotate: movement.h's head bob and roll;
// JohnnyGuitar hooks the same two and NV Combat chains to it). New Vegas's UpdateCamera applies its camera shake state
// (0x011DFED4 strength, 0x011DFED8 time left; UpdateCameraShake 0x008d1b30) exactly as Fallout 4's
// PlayerCamera::ApplyCameraShake does, so we write F4's numbers into it; only the curve is swapped.
#pragma once

namespace cover
{
void LoadSettings();  // cover.h, included below
}

namespace cam
{
// ---------------------------------------------------------------------------------------------------
// Settings

struct Settings
{
    bool enabled = true;
    // Camera shake on hits (item 4): Fallout 4 shakes the camera through ShakeCamera (0x14082dbe0) from four callers
    // only (the exe, 10 Dec): explosions, the CameraShake animation event, the console and Papyrus. A bullet hit
    // shakes the player's camera only when it staggers the player: the first-person stagger animations carry
    // "CameraShake.0.9,0.35" (strength 0.9 for 0.35 s).
    bool staggers = true;  // [Camera] bPlayerStaggers
    bool hitShake = true;
    bool explosionShake = true;
    float staggerShake = 0.9f, staggerShakeS = 0.35f;
    int weaponStagger = 1;  // the stagger for a weapon not in stagger.h's table (F4's UnarmedDefault: 1, Small)
    // Fallout 4's camera shake settings (the exe's defaults; Fallout4.esm sets none of them)
    float explosionDistMult = 0.001f;  // fCameraShakeExplosionDistMult
    float shakeTime = 1.25f;           // fCameraShakeTime
    float fadeTime = 0.25f;            // fCameraShakeFadeTime
    float distMin = 300.f, distFadeStart = 2000.f, distFadeDelta = 2500.f;  // fCameraShakeDist*
    float multMin = 0.f;                                                    // fCameraShakeMultMin
    // APPROX(f4-shake-curve): Fallout 4's CameraShake.nif can't ship (game data), and New Vegas's is another shape
    // (per unit of strength 9x the turn, on two axes; scaled down to F4's rms its peaks fall 37% short). Our curve is
    // generated with F4's statistics (ShakeCurve); cam/shake_model.py: a 0.9 / 0.35 s shake turns the view 0.708 deg
    // rms and 1.53 peak against F4's 0.719 and 1.57 (cam/NOTES.md, "The two shake curves").
    bool f4Curve = true;
    // Weapon sway (item 7). APPROX(f4-weapon-lean): F4's first-person gun leans into a turn (its animation graph: a
    // smoothed turn rate, ActorTurnDeltaSmoothedChannel, into additive animations; data, not code). The lean's shape
    // is fitted to the F4 take f4cam1 (cam/lean_fit.py; table kLean below); leanScale scales it.
    bool sway = true;
    float leanScale = 1.f;
    // The sprint pose: while sprinting (movement.h's F4 sprint) F4 drops the gun and turns it in, and swings it with the
    // sprint's stride. Fitted to take f4sprint1 (cam/sprint_fit.py; table kSprint below); sprintScale scales it.
    bool sprintPose = true;
    float sprintScale = 1.f;
    // The shoulders' keep-out (APPROX(f4-sprint-pose)): how far in front of the eye (units, camera frame; negative:
    // behind) the sprint pose may bring a shoulder joint at eye height (ShoulderBack); 100 turns it off
    float shoulderY = -2.f;
    bool bodyBehind = true;  // [Camera] bBodyBehindEye: the body and shoulders behind the eye, the arms where they are (BodyBehind)
    // First-person framing (APPROX(f4-first-person-fov)): the first-person FOV in Fallout 4's terms (its
    // fDefault1stPersonFOV, 80: the width of the screen), turned into New Vegas's fDefault1stPersonFOV for the screen's
    // shape (64.4 on 16:9 for 80; New Vegas's own is 55); 0 leaves the game's (ApplyFov1st).
    float fov1st = 80.f;
    bool fov1stReloadGame = true;  // [Camera] bReloadGameFOV: the game's FOV while reloading
    bool fov1stSightsGame = true;  // in sights the game's own first-person FOV (bSightsGameFOV)
    // [Probe] bFirstPerson: the recorder (Record) from the game's start, into NVCombatFP_<date-time>.tsv in the game's
    // folder: the creator's own play logged frame by frame (13 Dec: the gun's glitches come in play, not in scripted
    // takes). Its first line ("#sync") gives the wall clock in ms against the rows' ms, to line them up with a recording
    bool recIni = false;
} CS;

// [Camera] bLockRotateTranslate (default 1; test "nc cam set locktrans 0|1"): Bip01 Rotate's base translate is the
// skeleton's own, read once when the first-person skeleton is found, never re-read from the node (which holds our
// offsets). The animation's translate there was 0 in every frame of the creator's play and the fuzz takes (13 Dec:
// only mtturnleft / mtturnright key it, to 0); the re-read took a blend of ours and the clip's as the base and
// stacked it (0 -> 4.2 -> 8.3 units, the gun 9-20 units forward).
bool g_lockTranslate = true;
bool g_baseTLocked = false;  // the base translate read for this skeleton
float g_atPoll[3] = {NAN, NAN, NAN};  // the gun against Camera1st at the input poll: as the last frame was drawn
void LoadSettings()
{
    CS.enabled = IniBool("Camera", "bEnabled", true);
    CS.hitShake = IniBool("Camera", "bHitShake", true);
    CS.staggers = IniBool("Camera", "bPlayerStaggers", true);
    CS.explosionShake = IniBool("Camera", "bExplosionShake", true);
    if (!CS.enabled)  // the section's switch covers all of it
        CS.hitShake = CS.staggers = CS.explosionShake = false;
    CS.sway = IniBool("Camera", "bWeaponSway", true);
    CS.sprintPose = IniBool("Camera", "bSprintPose", true);
    g_lockTranslate = IniBool("Camera", "bLockRotateTranslate", true);
    CS.fov1st = (float)atof(IniStr("Camera", "fFirstPersonFOV", "80").c_str());
    CS.fov1stSightsGame = IniBool("Camera", "bSightsGameFOV", true);
    CS.fov1stReloadGame = IniBool("Camera", "bReloadGameFOV", true);
    CS.recIni = IniBool("Probe", "bFirstPerson", false);
    CS.shoulderY = (float)atof(IniStr("Camera", "fShoulderKeepOut", "-2").c_str());
    CS.bodyBehind = IniBool("Camera", "bBodyBehindEye", true);
    cover::LoadSettings();
}

// The first-person FOV: New Vegas draws the first-person pass with its own FOV (PlayerCharacter +0x674; the world's is
// +0x670), from the setting fDefault1stPersonFOV (0x01203168, value at +4), which UpdateScopeZoom (0x0095de30) eases
// +0x674 back to out of sights and the sights ease starts from. The console's `fov W F` (0x005c5840) sets both. Both
// passes size the frustum alike (0x00c52020): half-width tan(fov / 2) x 0.75 / (height / width), half-height
// tan(fov / 2) x 0.75: the FOV is a 4:3 horizontal one, whatever the screen (measured: FirstPersonFrustum).
// Fallout 4's FOV is the screen's width (f4c, take f4fr1, 1280x720: its PlayerCamera reads 80, and 10 deg of yaw
// moved the scenery 137 px, 8 deg of pitch 107 px: half-tangents 0.824 x 0.473, tan 40 deg = 0.839 across). Its
// gun and hands sit where New Vegas's do (the 10mm's gun node 20.5 deg under the eye in F4, 21.4 in New Vegas; the
// right hand 33.6 in both), so the frame's height decides what shows: F4's is tan 40 / aspect = 0.472 on 16:9, New
// Vegas's 0.75 tan 27.5 = 0.390, which cuts the hands off. APPROX(f4-first-person-fov): F4's frame, New Vegas's arms
// and animations.
const UInt32 kFov1stSetting = 0x01203168;
float g_fov1stGame = -1.f;   // the setting as the game had it, before ours
float g_fov1stWrote = -1.f;  // what we last wrote (written again only when it changes: `fov W F` stays the user's)
float Fov1stTarget()
{
    void* cam = SceneCamera();
    float aspect = cam && Frustum(cam)[2] > 0.f ? Frustum(cam)[1] / Frustum(cam)[2] : 16.f / 9.f;
    if (aspect < 0.5f || aspect > 5.f)
        aspect = 16.f / 9.f;
    return 2.f * atanf(tanf(CS.fov1st * 0.5f / kRad2DegF) / aspect / 0.75f) * kRad2DegF;
}
// The player's current animation action: the 16-bit field at its process (Actor +0x68) +0x2EC, -1 when none, 9 while
// reloading (12 Dec, the lab: a dump of the process at idle and mid-reload, `nc cam dumpproc`, differed in this field
// alone among stable ones). BaseProcess's virtual +0x5D8 (decomp: GetCurrentAnimAction) reads +0x3AC on the player's
// HighProcess (0x00900e60), which stayed -1 through shots and reloads.
int AnimAction(void* p)
{
    void* proc = p ? *(void**)((char*)p + 0x68) : nullptr;
    return proc ? *(short*)((char*)proc + 0x2EC) : -1;
}
int g_reloadAction = 9;  // the reload action's value (logged on each change for the check: nc cam set reloadAction N)

// The arms' FOV out of sights (the game's while reloading) and in them, for the sights' ease (SightsAfterZoom); false: the game's own
bool ArmsFov(void* p, float& rest, float& sights)
{
    if (!CS.enabled || CS.fov1st <= 0.f || g_fov1stGame < 0.f)
        return false;
    rest = CS.fov1stReloadGame && AnimAction(p) == g_reloadAction ? g_fov1stGame : Fov1stTarget();
    sights = CS.fov1stSightsGame ? g_fov1stGame : Fov1stTarget();
    return true;
}
void ApplyFov1st()
{
    float& set = *(float*)(kFov1stSetting + 4);
    if (CS.enabled && CS.fov1st > 0.f)
    {
        if (g_fov1stGame < 0.f)
            g_fov1stGame = set;
        // In sights the game's own width: the sights' FOV is the setting x the zoom (55 -> 50.5 in sights, ours
        // 64.4 -> 59.4), and the wider frame showed what New Vegas's sight poses keep below its frame (the creator,
        // 12 Dec: the hunting shotgun's hollow butt under the sights). UpdateScopeZoom eases +0x674 toward the
        // setting's value either way, so the change in and out of sights is eased.
        void* p = Player();
        bool sights = p && IronSights(p);
        // Reloads too (12 Dec, the creator: the 10mm's and shotgun's reloads clipped): the reload lifts the gun and
        // forearm, and the wider frame showed the arm mesh's open end (in the lab, red band at the frame's edge with the
        // camera on, none with it off).
        int act = AnimAction(p);
        static int lastAct = -2, actLogs = 0;
        if (act != lastAct && actLogs < 40)
        {
            ++actLogs;
            Log("camera: anim action %d", act);
        }
        lastAct = act;
        bool reload = CS.fov1stReloadGame && act == g_reloadAction;
        float f = (sights && CS.fov1stSightsGame) || reload ? g_fov1stGame : Fov1stTarget();
        if (fabsf(f - g_fov1stWrote) > 0.01f)
        {
            bool first = g_fov1stWrote < 0.f;
            set = f;
            g_fov1stWrote = f;
            if (p && first && !sights)
                *(float*)((char*)p + 0x674) = f;  // the first time, out of sights; after that the ease moves it
            if (first)
                Log("camera: first-person FOV %.2f for F4's %.1f (the game's %.2f; in sights the game's: %d)", f,
                    CS.fov1st, g_fov1stGame, (int)CS.fov1stSightsGame);
        }
    }
    else if (g_fov1stGame > 0.f)
    {
        set = g_fov1stGame;
        if (void* p = Player())
            *(float*)((char*)p + 0x674) = g_fov1stGame;
        g_fov1stGame = g_fov1stWrote = -1.f;
    }
}

// ---------------------------------------------------------------------------------------------------
// New Vegas's camera shake state (camerashake.cpp in the decomp): the loaded Meshes\Characters\CameraShake.nif, the
// strength and the time left. UpdateCameraShake samples the nif's rotation at the game time against its first key,
// scales its Euler angles by the strength (linearly down over the last fade time), and UpdateCamera turns the camera
// root by it. Fallout 4's code is the same (0x14082dd50, 0x14124c100); only the nif and the settings differ.
inline void* ShakeNif() { return *(void**)0x011DFECC; }
inline float& ShakeStrength() { return *(float*)0x011DFED4; }
inline float& ShakeTime() { return *(float*)0x011DFED8; }
life::Lent g_lendFade;
const UInt32 kFadeTimeSetting = 0x011D08B0;  // fCameraShakeFadeTime (UpdateCameraShake's fade), value at +4

// The camera root: the scene camera's parent (SceneGraph +0xAC NiCamera). NiAVObject: parent +0x18, local rotate +0x34,
// local translate +0x58, world rotate +0x68 (row major), world translate +0x8C.
inline void* CameraRoot()
{
    void* c = SceneCamera();
    return c ? *(void**)((char*)c + 0x18) : nullptr;
}
inline float* WorldRot(void* o) { return (float*)((char*)o + 0x68); }
inline float* WorldPos(void* o) { return (float*)((char*)o + 0x8C); }
inline float* LocalRot(void* o) { return (float*)((char*)o + 0x34); }
inline float* LocalPos(void* o) { return (float*)((char*)o + 0x58); }

// Fallout 4's ShakeCamera (0x14082dbe0, decompiled): the strength fades with the camera's distance from the shake,
// clamped to [fCameraShakeMultMin, 1], for afDuration seconds (fCameraShakeTime when 0). Into New Vegas's state, the
// strength as it is (our curve is F4-sized: UpdateCameraShakeHook).
UInt32 g_shakes = 0;
float g_lastShake = 0, g_lastShakeS = 0;
float g_ourShake = 0;  // the strength of the shake we started (0: New Vegas's own, or none)

// The shake's keys: Fallout 4's (Read). Without the converted file, a stand-in of the same size, APPROX(f4-shake-curve)
// (keep cam/shake_model.py's synth_axes the same): per axis (x pitch, y roll, z yaw) a key
// every 1/30 s over 3.33 s, looping; every fifth key 0, the others Gaussian with Fallout 4's key rms per axis (0.763,
// 0.793, 0.874 deg; clipped at 2.7 sd); tangents 0.85 x the central difference; Gamebryo's quadratic (Hermite) keys.
struct ShakeCurve
{
    float v[3][100], tan[3][100];
    bool built = false, own = false;
    // Fallout 4's own keys, the player's CameraShake.nif converted at install (anim/shake_keys.py)
    bool Read()
    {
        FILE* f = fopen((g_dir + "Data\\NVSE\\Plugins\\NVCombatShake.tsv").c_str(), "r");
        if (!f)
            return false;
        char line[160], axis;
        int n[3] = {0, 0, 0};
        float t, value, fwd, bwd;
        while (fgets(line, sizeof line, f))
            if (sscanf(line, "%c\t%f\t%f\t%f\t%f", &axis, &t, &value, &fwd, &bwd) == 5 && axis >= 'x' && axis <= 'z')
            {
                int a = axis - 'x', k = n[a]++;
                if (k < 100)  // the 101st key is the first again; the two tangents of a key are the same
                    v[a][k] = value, tan[a][k] = fwd;
            }
        fclose(f);
        return n[0] == 101 && n[1] == 101 && n[2] == 101;
    }
    void Build()
    {
        if (Read())
        {
            built = own = true;
            Log("camera shake: Fallout 4's own keys");
            return;
        }
        const double sd[3] = {0.763, 0.793, 0.874};
        UInt32 x = 0x2545F491u;
        auto next = [&x]() {
            x ^= x << 13;
            x ^= x >> 17;
            x ^= x << 5;
            return (double)(x >> 8) / 16777216.0;
        };
        for (int a = 0; a < 3; ++a)
        {
            for (int k = 0; k < 100; ++k)
            {
                double u1 = next(), u2 = next();
                if (u1 < 1e-7)
                    u1 = 1e-7;
                double g = sqrt(-2.0 * log(u1)) * cos(6.283185307179586 * u2);
                g = g > 2.7 ? 2.7 : g < -2.7 ? -2.7 : g;
                v[a][k] = k % 5 == 0 ? 0.f : (float)(sd[a] * g * 0.017453292519943295);
            }
            for (int k = 0; k < 100; ++k)
                tan[a][k] = 0.85f * (v[a][(k + 1) % 100] - v[a][(k + 99) % 100]) * 0.5f;
        }
        built = true;
    }
    float Sample(int a, float t) const
    {
        float u = fmodf(t, 100.f / 30.f) * 30.f;
        if (u < 0.f)
            u += 100.f;
        int i = (int)u;
        float f = u - (float)i;
        i %= 100;
        int j = (i + 1) % 100;
        float p0 = v[a][i], p1 = v[a][j], f0 = tan[a][i], b1 = tan[a][j];
        float A = 2.f * (p0 - p1) + f0 + b1, B = 3.f * (p1 - p0) - 2.f * f0 - b1;
        return ((A * f + B) * f + f0) * f + p0;
    }
} g_curve;
void ShakeCamera(float afMult, const float* arPos, float afDuration, float afDistanceMult)
{
    void* root = CameraRoot();
    if (!ShakeNif() || !root || afMult <= 0.f)
        return;
    const float* cp = WorldPos(root);
    float dx = cp[0] - arPos[0], dy = cp[1] - arPos[1], dz = cp[2] - arPos[2];
    float fDistance = sqrtf(dx * dx + dy * dy + dz * dz);
    float fFadeStart = CS.distFadeStart * afMult, fFadeDelta = CS.distFadeDelta * afMult;
    if (fFadeStart < CS.distMin)
        fFadeStart = CS.distMin;
    if (afDistanceMult != 1.f)
    {
        fFadeStart *= afDistanceMult;
        fFadeDelta *= afDistanceMult;
    }
    if (fDistance >= fFadeDelta + fFadeStart)
        return;
    if (fDistance > fFadeStart)
        afMult *= 1.f - (fDistance - fFadeStart) / fFadeDelta;
    if (afMult > 1.f)
        afMult = 1.f;
    else if (afMult < CS.multMin)
        afMult = CS.multMin;
    float t = afDuration > 0.f ? afDuration : CS.shakeTime;
    ShakeStrength() = afMult;
    ShakeTime() = t;
    g_ourShake = afMult;
    g_lendFade.Write((float*)(kFadeTimeSetting + 4), CS.fadeTime);
    ++g_shakes;
    g_lastShake = afMult;
    g_lastShakeS = t;
    if (g_probe)
        fprintf(g_probe, "camshake\t%u\t%.1f\t%.4f\t%.3f\t%.1f\n", g_frame + 1, NowMs(), afMult, t, fDistance);
}

// ---------------------------------------------------------------------------------------------------
// Hits on the player. Fallout 4: HitData::CalculateStagger (0x140fbf8f0) -> CombatFormulas::CalcAttackStagger
// (0x140660010): the attacking weapon's stagger (WeaponInstanceData +0x108, else TESObjectWEAP +0x2a0) plus the
// attack's (attack data +0x34), into CombatFormulas::CalcStagger (0x140660220, decompiled): plus the attacker's level,
// minus the target's, then the perk entry points ModStaggerAttacker / ModStaggerTarget, clamped 0..4. A stagger plays
// the first-person stagger animation, whose CameraShake event shakes 0.9 for 0.35 s (melee and unarmed stances; with
// a gun drawn F4's stagger is an additive animation without the event: APPROX(f4-gun-stagger-camera), the same shake
// until it is measured). New Vegas has no stagger on the player and no stagger perks.
inline UInt16 Level(void* actor) { return ((UInt16(__thiscall*)(void*))0x0087f9f0)(actor); }
int CalcStagger(void* attacker, void* target, int magnitude)
{
    magnitude += (attacker ? Level(attacker) : 1) - (target ? Level(target) : 1);
    return magnitude > 4 ? 4 : magnitude < 0 ? 0 : magnitude;
}

}  // namespace cam
namespace pa  // playeranim.h
{
bool Stagger(int mag, void* attacker);
bool Third(void* p);
}
namespace cam
{
int CamWeaponType(void* p);  // (below) for DamageHook's gun-out stagger
UInt32 g_damageNext = 0x0089d6f0;
UInt32 g_hits = 0, g_staggers = 0;
int g_lastStagger = -1;
// explosion.h: while Actor::HitMe runs on the player (xp::Pre to xp::Post), the hit's stagger waits here, so a
// crippling hit (magnitude 4) or an explosion's own stagger can take its place; xp::Post plays one of them
bool g_deferStagger = false;
int g_deferred = -1;
void* g_deferredBy = nullptr;

// a stagger on the player: F4's gun-out stagger clip with a gun drawn (fpanim.h), else the shake stand-in
void PlayerStagger(int mag, void* attacker)
{
    if (mag <= 0)
        return;
    void* p = Player();
    ++g_staggers;
    int wt = CamWeaponType(p);
    const bool gun = wt >= 3 && wt <= 9 && WeaponDrawnNC(p) && !pa::Third(p);
    if (!(gun ? fpa::Start(mag, attacker) : pa::Stagger(mag, attacker)) && CS.enabled && CS.hitShake)
        ShakeCamera(CS.staggerShake, Pos(p), CS.staggerShakeS, 1.f);
}
bool __fastcall DamageHook(void* actor, void* /*edx*/, float damage, float limbDamage, void* attacker)
{
    bool r = ((bool(__thiscall*)(void*, float, float, void*))g_damageNext)(actor, damage, limbDamage, attacker);
    if (CS.staggers && actor == Player() && attacker && attacker != actor)
    {
        ++g_hits;
        // CalcAttackStagger's magnitude: the attacker's weapon's F4 stagger (stagger.h)
        void* blow = stg::g_hit && *(void**)stg::g_hit == attacker ? stg::g_hit : nullptr;
        g_lastStagger = CalcStagger(attacker, actor, stg::AttackerStagger(attacker, CS.weaponStagger, blow));
        if (blow)
            g_lastStagger = stg::Blocked(g_lastStagger, attacker, actor, blow);
        if (stg::g_lastGun)
            g_lastStagger = 0;  // F4: a gun's hit carries flag 14, no stagger (stagger.h g_lastGun)
        if (g_deferStagger)
        {
            g_deferred = g_lastStagger;  // explosion.h's Post decides (a cripple or an explosion may replace it)
            g_deferredBy = attacker;
        }
        else
            PlayerStagger(g_lastStagger, attacker);  // F4's gun-out stagger clip (fpanim.h), else the shake
        if (g_probe)
            fprintf(g_probe, "camhit\t%u\t%.1f\t%08X\t%.2f\t%d\t%u\t%u\t%08X\t%d\n", g_frame + 1, NowMs(), FormID(attacker),
                    damage, g_lastStagger, (unsigned)Level(attacker), (unsigned)Level(actor), stg::g_lastWeapon,
                    stg::g_lastMagnitude);  // + the attacker's weapon and its F4 stagger (stagger.h)
    }
    return r;
}

// The shake's rotation. UpdateCameraShake(time, NiMatrix3* out) returns the amount (the strength, faded) and leaves in
// out the nif's rotation at the game time against its first key; UpdateCamera then scales out's Euler angles by the
// amount. For our shakes we put our curve's angles there (its first key is 0 on every axis), through New Vegas's own
// NiMatrix3::FromEulerAnglesXYZ (0x00a59540), so the Euler angles UpdateCamera reads back are ours.
UInt32 g_shakeNext = 0x008d1b30;
float __cdecl UpdateCameraShakeHook(float time, float* out)
{
    float amount = ((float(__cdecl*)(float, float*))g_shakeNext)(time, out);
    if (ShakeStrength() != g_ourShake)
        g_ourShake = 0;  // New Vegas started its own (or it ended)
    if (amount > 0.f && g_ourShake > 0.f && CS.f4Curve && out)
    {
        if (!g_curve.built)
            g_curve.Build();
        ((void(__thiscall*)(float*, float, float, float))0x00a59540)(out, g_curve.Sample(0, time),
                                                                     g_curve.Sample(1, time), g_curve.Sample(2, time));
    }
    return amount;
}

// Explosions. New Vegas: Explosion (0x009acd60) calls its ShakeCamera with radius x fCameraShakeExplosionDistMult
// (its own setting); Fallout 4's Explosion::CheckInit3D (0x140fb0a60, decompiled) calls ShakeCamera(0.001 x outer
// radius, position, 0 (fCameraShakeTime), 1). We keep New Vegas's call (its controller rumble) and then put F4's
// shake in place of New Vegas's.
UInt32 g_explNext = 0x008d1960;
void __cdecl ExplosionShakeHook(float afMult, const float* arPos)
{
    float s = ShakeStrength(), t = ShakeTime();
    ((void(__cdecl*)(float, const float*))g_explNext)(afMult, arPos);
    if (!CS.enabled || !CS.explosionShake)
        return;
    ShakeStrength() = s;
    ShakeTime() = t;
    // New Vegas's afMult is radius x its setting; F4 asks 0.001 x the radius
    float nvMult = *(float*)(0x011D0280 + 4);
    float radius = nvMult > 0.f ? afMult / nvMult : 0.f;
    ShakeCamera(CS.explosionDistMult * radius, arPos, 0.f, 1.f);
}

// ---------------------------------------------------------------------------------------------------
// Weapon sway and lag (item 7). New Vegas's first-person skeleton (meshes\characters\_1stperson\skeleton.nif, the
// player's +0x694): under "Bip01 Looking" (the eye's pivot, 118 units up) sit "Camera1st", which the camera follows
// (UpdateCamera reads its world position), and "Bip01 Translate" -> "Bip01 Rotate" -> "Bip" -> spine, arms, the
// "Weapon" bone. So turning and shifting "Bip01 Rotate" moves the arms and the gun against the view and leaves the
// camera where it is. We do it after UpdateCamera's last update of the camera root (the skeleton is animated by then),
// on top of whatever the animation set this frame, and update that branch.
struct Nodes
{
    void* root = nullptr;  // the first-person root these were found under
    void* rotate = nullptr;
    void* weapon = nullptr;
    void* cam1st = nullptr;
    void* rhand = nullptr, *lhand = nullptr;
    void* ruarm = nullptr, *rfarm = nullptr;  // Bip01 R UpperArm, R Forearm (the recorder's throw columns)
    void* shoulder[3] = {nullptr, nullptr, nullptr};  // Bip01 L Clavicle, R Clavicle, Neck (ShoulderBack)
} g_nodes;
void* Camera1st() { return g_nodes.cam1st; }

inline void* AsNode(void* o) { return ((void*(__thiscall*)(void*))(*(UInt32**)o)[3])(o); }
void* FindNode(void* o, const char* name, int depth = 0)
{
    if (!o || depth > 40)
        return nullptr;
    const char* n = *(const char**)((char*)o + 0x08);
    if (n && !_stricmp(n, name))
        return o;
    void* node = AsNode(o);
    if (!node)
        return nullptr;
    void** kids = *(void***)((char*)node + 0xA0);
    UInt16 count = *(UInt16*)((char*)node + 0xA6);
    for (UInt16 i = 0; kids && i < count; ++i)
        if (void* f = FindNode(kids[i], name, depth + 1))
            return f;
    return nullptr;
}

void* FirstPersonRoot(void* p) { return p ? *(void**)((char*)p + 0x694) : nullptr; }
bool FindNodes(void* p)
{
    void* root = FirstPersonRoot(p);
    if (!root)
        return false;
    if (root != g_nodes.root)
    {
        g_nodes = Nodes();
        g_nodes.root = root;
        g_nodes.rotate = FindNode(root, "Bip01 Rotate");
        g_baseTLocked = false;
        g_nodes.weapon = FindNode(root, "Weapon");
        g_nodes.cam1st = FindNode(root, "Camera1st");
        g_nodes.rhand = FindNode(root, "Bip01 R Hand");
        g_nodes.shoulder[0] = FindNode(root, "Bip01 L Clavicle");
        g_nodes.shoulder[1] = FindNode(root, "Bip01 R Clavicle");
        g_nodes.shoulder[2] = FindNode(root, "Bip01 Neck");
        g_nodes.lhand = FindNode(root, "Bip01 L Hand");
        g_nodes.ruarm = FindNode(root, "Bip01 R UpperArm");
        g_nodes.rfarm = FindNode(root, "Bip01 R Forearm");
        const char* rn = *(const char**)((char*)root + 0x08);
        Log("camera: first-person root %p (%s): Bip01 Rotate %p, Weapon %p, Camera1st %p, hands %p %p", root,
            rn ? rn : "?", g_nodes.rotate, g_nodes.weapon, g_nodes.cam1st, g_nodes.rhand, g_nodes.lhand);
    }
    return g_nodes.rotate != nullptr;
}

void MatMul(const float* a, const float* b, float* o)
{
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            o[i * 3 + j] = a[i * 3 + 0] * b[0 * 3 + j] + a[i * 3 + 1] * b[1 * 3 + j] + a[i * 3 + 2] * b[2 * 3 + j];
}
// The gun's turn in the skeleton's (and the camera's) axes, X right, Y forward, Z up: yaw + takes the barrel right,
// pitch + up, roll + the gun's right side up (cam_stats.py's gun_angles reads them back the same way).
void LeanMatrix(float yawDeg, float pitchDeg, float rollDeg, float* m)
{
    float a = -yawDeg * 0.017453293f, b = pitchDeg * 0.017453293f, c = -rollDeg * 0.017453293f;
    float z[9] = {cosf(a), -sinf(a), 0, sinf(a), cosf(a), 0, 0, 0, 1};
    float x[9] = {1, 0, 0, 0, cosf(b), -sinf(b), 0, sinf(b), cosf(b)};
    float y[9] = {cosf(c), 0, sinf(c), 0, 1, 0, -sinf(c), 0, cosf(c)};
    float zx[9];
    MatMul(z, x, zx);
    MatMul(zx, y, m);
}

// F4's gun on a turn (take f4cam1, 10 Dec; fitted by cam/lean_fit.py, the turn's rate over the last 50 ms):
// per channel, u = tanh(rate / r) split into its right (+) and left (-) halves, each lowpassed fast (tf) and slow (ts);
// the channel is aR F+ + aL F- + bR S+ + bL S- (the slow part, of the other sign, eases the lean back while the turn
// holds and swings the gun past its rest after the stop). F4's lean isn't symmetric: a right turn rolls the gun three
// times as much as a left one and shifts it three times as far.
// Fit against F4 (steady over the turn's last 0.3 s): right 89 deg/s yaw +2.45 (F4 +2.41), roll -1.55 (-1.36), x +0.93
// (+0.93); left 98 deg/s yaw -2.07 (-2.03), roll +0.45 (+0.53), x -0.32 (-0.32), y +0.52 (+0.51); right 177 deg/s yaw
// +2.96 (+3.15), roll -2.41 (-2.49), x +1.27 (+1.17); back within 10% 0.20-0.23 s after the stop (F4 the same).
struct LeanCh
{
    float r, tf, ts, aR, aL, bR, bL;
};
const LeanCh kLean[6] = {
    // r deg/s, fast s, slow s, fast right, fast left, slow right, slow left
    {80.f, 0.20f, 0.60f, 4.976f, 4.757f, -2.485f, -2.818f},   // yaw, deg
    {20.f, 0.12f, 0.20f, -1.643f, -2.251f, 2.637f, 2.851f},   // pitch, deg
    {150.f, 0.06f, 0.20f, -2.998f, -0.748f, 0.113f, -0.094f}, // roll, deg
    {110.f, 0.15f, 0.30f, 1.960f, 0.469f, -0.615f, 0.014f},   // x (right), units
    {400.f, 0.08f, 0.20f, 0.899f, -0.852f, -0.248f, -1.543f}, // y (forward), units
    {60.f, 0.20f, 0.60f, 0.248f, 0.001f, -0.212f, -0.268f},   // z (up), units
};
// Looking up and down (f4cam1's pitchU / pitchD, 25 deg/s for 0.6 s, one rate each, so linear and clamped at 60 deg/s:
// APPROX(f4-weapon-lean)): looking down F4 tips the barrel down 1.1 deg, looking up it lifts the gun 0.29 units.
// Per deg/s of looking up (+) or down (-), lowpassed 0.13 s.
const float kLookTau = 0.13f, kLookMax = 60.f;
// New Vegas holds the gun still against the frame drawn at every look pitch, as Fallout 4 does (13 Dec, cam/pitch_drawn_take.py): nothing
// to correct here. The turn that did (12 Dec) was measured against the wrong camera and is gone.
const float kLookPitchUp = 0.f, kLookPitchDown = 0.043f, kLookZUp = 0.0114f, kLookZDown = -0.0024f;

// Moving (f4cam1's run and strafe): F4's gun pitches 1.7 deg and rolls 0.8 per step (peak to peak of a sine of the same
// rms), following its bob against the camera about 0.08-0.1 s later (correlation 0.7: pitch with the bob, roll against
// it). In New Vegas the gun bobs against the camera by 1.0 units (the camera's head bob: the gun's own place in the
// skeleton doesn't move) but hardly pitches or rolls (0.1-0.3 deg). So the gun's height in the camera root's frame (a
// 0.3 s running mean taken out), 0.1 s late, drives the pitch and roll, scaled to F4's size against New Vegas's bob,
// faded in from 50 to 200 units/s. APPROX(f4-weapon-gait).
const float kGaitPitchPerUnit = 1.8f, kGaitRollPerUnit = -0.9f, kGaitDelayS = 0.1f, kGaitMeanS = 0.3f;

// Sprinting (take f4sprint1, QASmoke, the 10mm: three sprints from a run, cam/f4_sprint_take.py): F4's gun leaves
// the run's place for a sprint pose: barrel 13.4 deg left and 22.9 down, rolled 1.3 left, 3.1 units left, 3.9 back,
// 3.4 down, swinging on a 0.6 s loop (two strides) by 3.1 / 10.8 / 3.3 deg (yaw, pitch, roll) and 3.3 / 1.1 / 4.0
// units peak to peak. It blends in over 0.31 s from the sprint's start and out over 0.33 s from its end (a smoothstep:
// 10-90% in ~0.2 s each way); the takes repeat to 0.1 deg. Per channel {mean, a1, b1, a2, b2, a3, b3}: the pose is
// w (mean + sum a_h cos(2 pi h tc / T) + b_h sin(2 pi h tc / T)), tc from the sprint's start; fit residual 0.04-0.27
// rms. APPROX(f4-sprint-pose): F4's sprint animation's numbers on top of New Vegas's run animation; the loop runs on
// its own clock (F4's, 0.6 s), not New Vegas's steps or movement.h's head bob.
const float kSprintT = 0.6f, kSprintIn = 0.307f, kSprintOut = 0.330f;
const float kSprint[6][7] = {
    {-13.421f, -0.119f, -0.506f, 1.121f, -0.418f, -0.003f, -0.003f},  // yaw, deg
    {-22.902f, 1.413f, 0.946f, -3.082f, -2.245f, 0.232f, 0.303f},     // pitch, deg
    {-1.265f, -0.408f, -0.095f, 1.096f, 0.497f, -0.088f, -0.063f},    // roll, deg
    {-3.096f, -1.540f, -0.295f, -0.045f, -0.181f, 0.092f, -0.087f},   // x (right), units
    {-3.880f, -0.141f, -0.142f, 0.291f, 0.246f, -0.010f, -0.011f},    // y (forward), units
    {-3.400f, 0.062f, -0.012f, -0.616f, 0.567f, 0.045f, 0.111f},      // z (up), units
};
// Two-handed guns (take f4sprhr, the hunting rifle, the same schedule, two sprints): F4 carries a long gun across the
// body instead: barrel 58.9 deg left, 7.6 down, rolled 3.1 right, 4.3 units right, 1.0 forward, 3.3 down, on the same
// 0.6 s loop (5.6 / 4.8 deg pitch / roll, 5.4 units side to side peak to peak), eased 0.25 s each way (residual
// 0.03-0.32 rms). The pistol's pose on a rifle tipped it out of the frame. APPROX(f4-sprint-pose) as above.
const float kSprintRifleIn = 0.25f, kSprintRifleOut = 0.25f;
const float kSprintRifle[6][7] = {
    {-58.947f, 0.100f, 0.034f, -0.118f, -0.314f, 0.055f, 0.011f},  // yaw, deg
    {-7.607f, 0.891f, 0.082f, -2.103f, -0.077f, 0.211f, 0.001f},   // pitch, deg
    {3.077f, 0.701f, 0.424f, -1.442f, -0.107f, 0.151f, 0.025f},    // roll, deg
    {4.311f, -2.572f, 0.154f, 0.082f, -0.164f, 0.029f, -0.268f},   // x (right), units
    {0.995f, -0.144f, -0.068f, 0.258f, 0.106f, -0.029f, -0.004f},  // y (forward), units
    {-3.264f, -0.112f, -0.012f, 0.073f, 0.691f, 0.051f, 0.120f},   // z (up), units
};
// Two-handed automatics (take f4sprar, F4's assault rifle 0000463F, the same schedule, two sprints): F4 swings them
// further across, to the middle of the body: barrel 70.2 deg left, 9.0 down, rolled 2.7 right, 8.1 units left, 1.4
// back, 4.6 down, on the same 0.6 s loop (4.0 / 5.7 deg pitch / roll, 5.6 units side to side peak to peak), eased
// 0.25 s in, 0.235 s out (residual 0.02-0.27 rms). New Vegas's assault carbine on the hunting rifle's carry sat at
// the right edge where F4's sits in the middle (take nvfrfin3 against f4frar). APPROX(f4-sprint-pose) as above.
const float kSprintAutoIn = 0.25f, kSprintAutoOut = 0.235f;
const float kSprintAuto[6][7] = {
    {-70.164f, 0.180f, 0.082f, -0.300f, -0.319f, 0.073f, 0.015f},  // yaw, deg
    {-9.047f, 0.620f, 0.009f, -1.551f, -0.011f, 0.153f, 0.007f},   // pitch, deg
    {2.705f, 0.834f, 0.429f, -1.785f, -0.182f, 0.189f, 0.038f},    // roll, deg
    {-8.135f, -2.629f, 0.141f, 0.201f, -0.176f, 0.029f, -0.276f},  // x (right), units
    {-1.421f, -0.032f, -0.030f, 0.031f, 0.037f, 0.003f, -0.001f},  // y (forward), units
    {-4.603f, 0.034f, -0.008f, -0.282f, 0.711f, 0.052f, 0.108f},   // z (up), units
};
// the gun in hand's type (TESObjectWEAP +0xF4): 6 (two-handed automatic) takes the automatic's pose, 5 and 7-9 (other
// two-handed guns and launchers) the rifle's, the rest the pistol's
int CamWeaponType(void* p)
{
    void* e = p ? EquippedWeaponEntry(p) : nullptr;
    void* w = e ? *(void**)((char*)e + 8) : nullptr;
    return w && FormType(w) == kFormType_Weapon ? *((UInt8*)w + 0xF4) : -1;
}
int g_sprTable = 0;  // the table in use, 0 pistol, 1 rifle, 2 automatic (chosen as a sprint starts from rest)
float g_sprU = 0, g_sprW = 0, g_sprTc = 0;  // ease (linear), its smoothstep, the loop's clock
float g_spr[6];                             // applied: yaw pitch roll deg, x y z units
int g_sprForce = -1;                        // test: -1 follow the sprint, 0 / 1 as if not sprinting / sprinting

void StepSprint(float dt, bool sprinting)
{
    if (g_sprU <= 0.f && sprinting)
    {
        g_sprTc = 0.f;  // F4's loop starts with the sprint
        int t = CamWeaponType(Player());
        g_sprTable = t == 6 ? 2 : t >= 5 && t <= 9 ? 1 : 0;
    }
    const float ein[3] = {kSprintIn, kSprintRifleIn, kSprintAutoIn}, eout[3] = {kSprintOut, kSprintRifleOut, kSprintAutoOut};
    g_sprU += sprinting ? dt / ein[g_sprTable] : -dt / eout[g_sprTable];
    g_sprU = g_sprU < 0.f ? 0.f : g_sprU > 1.f ? 1.f : g_sprU;
    g_sprW = g_sprU * g_sprU * (3.f - 2.f * g_sprU);
    if (g_sprW <= 0.f)
    {
        memset(g_spr, 0, sizeof g_spr);
        return;
    }
    g_sprTc += dt;
    if (g_sprTc > 60.f)
        g_sprTc = fmodf(g_sprTc, kSprintT);
    float ph = 6.2831853f * g_sprTc / kSprintT;
    for (int c = 0; c < 6; ++c)
    {
        const float* k = g_sprTable == 2 ? kSprintAuto[c] : g_sprTable == 1 ? kSprintRifle[c] : kSprint[c];
        float v = k[0];
        for (int h = 1; h <= 3; ++h)
            v += k[2 * h - 1] * cosf(h * ph) + k[2 * h] * sinf(h * ph);
        g_spr[c] = g_sprW * v * CS.sprintScale;
    }
}

double g_lagLastMs = 0;
float g_gaitMean = 0;           // the bob's running mean
bool g_gaitHave = false;
struct GaitSample
{
    double ms;
    float bob;
};
GaitSample g_gaitBuf[64];
int g_gaitN = 0;
float g_speed = 0;              // the player's horizontal speed, smoothed, units/s
float g_lastPos[2] = {0, 0};
float g_gait[2] = {0, 0};       // applied: pitch, roll deg
float g_gaitDbg[5] = {};        // test: the gait's last input bob, mean, delayed bob, fade, samples (the recorder)
struct RateSample
{
    double ms;
    float heading, pitch;
};
RateSample g_rateBuf[32];
int g_rateN = 0;
float g_rateYaw = 0, g_ratePitch = 0;  // over the last 50 ms, deg/s (pitch: + looking down, Bethesda's)
float g_leanF[2][6], g_leanS[2][6];    // [right, left][channel]
float g_lookF[2];                      // [up, down]
float g_lean[6];                       // applied: yaw pitch roll deg, x y z units
bool g_leanForce = false;              // test: hold g_lean at the values given
float g_kick[6] = {};                  // other features' gun motion (jump.h's landing kick): yaw pitch roll deg, x y z
float g_wrote[12];                     // Bip01 Rotate's local rotate + translate as we last wrote them
float g_base[12];                      // and what was under it
bool g_haveWrote = false;
float g_turnYaw = 0, g_turnPitch = 0;  // test turns (deg/s), until g_turnEnd
double g_turnEnd = 0;
FILE* g_rec = nullptr;

inline float WrapDeg(float d)
{
    while (d > 180.f)
        d -= 360.f;
    while (d < -180.f)
        d += 360.f;
    return d;
}

void ResetLean()
{
    memset(g_leanF, 0, sizeof g_leanF);
    memset(g_leanS, 0, sizeof g_leanS);
    memset(g_lookF, 0, sizeof g_lookF);
    if (!g_leanForce)
        memset(g_lean, 0, sizeof g_lean);
    g_rateN = 0;
    g_rateYaw = g_ratePitch = 0;
    g_gaitN = 0;
    g_gaitHave = false;
    g_speed = 0;
    g_gait[0] = g_gait[1] = 0;
    g_sprU = g_sprW = g_sprTc = 0;
    memset(g_spr, 0, sizeof g_spr);
}

// A first-person clip ported from Fallout 4 is playing (port10mm/: loaded from AnimGroupOverride\NVCombatF4_*). The
// first-person AnimData (Actor +0x690) holds 8 sequence slots at +0xE0; a sequence's name (+0x08) is its file. (Their
// first interpolator's vtable doesn't tell them apart: both kinds read 0x01097314, the lab 13 Dec.)
bool PortedClipsPlaying(void* p)
{
    void* ad = p ? *(void**)((char*)p + 0x690) : nullptr;
    for (int i = 0; ad && i < 8; ++i)
    {
        void* seq = *(void**)((char*)ad + 0xE0 + 4 * i);
        const char* nm = seq ? *(const char**)((char*)seq + 0x08) : nullptr;
        if (nm && (strstr(nm, "nvcombatf4_") || strstr(nm, "NVCombatF4_")))
            return true;
    }
    return false;
}

// the gait's pitch and roll from the gun's bob against the camera (its z in the camera root's frame)
void StepGait(double now, float dt, float bobZ, const float* pos, bool on)
{
    if (!g_gaitHave)
    {
        g_gaitMean = bobZ;
        g_lastPos[0] = pos[0];
        g_lastPos[1] = pos[1];
        g_gaitHave = true;
    }
    float v = sqrtf((pos[0] - g_lastPos[0]) * (pos[0] - g_lastPos[0]) + (pos[1] - g_lastPos[1]) * (pos[1] - g_lastPos[1])) / dt;
    g_lastPos[0] = pos[0];
    g_lastPos[1] = pos[1];
    g_speed += (v - g_speed) * (1.f - expf(-dt / 0.15f));
    g_gaitMean += (bobZ - g_gaitMean) * (1.f - expf(-dt / kGaitMeanS));
    if (g_gaitN == 64)
    {
        memmove(g_gaitBuf, g_gaitBuf + 1, 63 * sizeof(GaitSample));
        g_gaitN = 63;
    }
    g_gaitBuf[g_gaitN++] = {now, bobZ - g_gaitMean};
    float late = 0.f;  // the bob kGaitDelayS ago
    for (int i = g_gaitN - 1; i >= 0; --i)
        if (now - g_gaitBuf[i].ms >= kGaitDelayS * 1000.0)
        {
            late = g_gaitBuf[i].bob;
            break;
        }
    float fade = (g_speed - 50.f) / 150.f;
    fade = !on ? 0.f : fade < 0.f ? 0.f : fade > 1.f ? 1.f : fade;
    g_gaitDbg[0] = bobZ; g_gaitDbg[1] = g_gaitMean; g_gaitDbg[2] = late; g_gaitDbg[3] = fade; g_gaitDbg[4] = (float)g_gaitN;
    g_gait[0] = kGaitPitchPerUnit * late * fade * CS.leanScale;
    g_gait[1] = kGaitRollPerUnit * late * fade * CS.leanScale;
}

// the turn's rate over the last 50 ms (a frame's own rate flickers when a frame repeats the heading)
void UpdateRates(double now, float heading, float pitch)
{
    if (g_rateN == 32)
    {
        memmove(g_rateBuf, g_rateBuf + 1, 31 * sizeof(RateSample));
        g_rateN = 31;
    }
    g_rateBuf[g_rateN++] = {now, heading, pitch};
    int j = g_rateN - 1;
    while (j > 0 && now - g_rateBuf[j - 1].ms <= 50.0)
        --j;
    double span = (now - g_rateBuf[j].ms) / 1000.0;
    if (span > 0)
    {
        g_rateYaw = WrapDeg(heading - g_rateBuf[j].heading) / (float)span;
        g_ratePitch = WrapDeg(pitch - g_rateBuf[j].pitch) / (float)span;
    }
    else
        g_rateYaw = g_ratePitch = 0;
}

void StepLean(float dt, bool on)
{
    for (int c = 0; c < 6; ++c)
    {
        const LeanCh& L = kLean[c];
        float u = on ? tanhf(g_rateYaw / L.r) : 0.f;
        float half[2] = {u > 0 ? u : 0.f, u < 0 ? u : 0.f};
        float kf = 1.f - expf(-dt / L.tf), ks = 1.f - expf(-dt / L.ts);
        for (int h = 0; h < 2; ++h)
        {
            g_leanF[h][c] += (half[h] - g_leanF[h][c]) * kf;
            g_leanS[h][c] += (half[h] - g_leanS[h][c]) * ks;
        }
        g_lean[c] = (L.aR * g_leanF[0][c] + L.aL * g_leanF[1][c] + L.bR * g_leanS[0][c] + L.bL * g_leanS[1][c]) *
                    CS.leanScale;
    }
    float look = on ? -g_ratePitch : 0.f;  // + looking up
    look = look > kLookMax ? kLookMax : look < -kLookMax ? -kLookMax : look;
    float lh[2] = {look > 0 ? look : 0.f, look < 0 ? look : 0.f};
    float kl = 1.f - expf(-dt / kLookTau);
    for (int h = 0; h < 2; ++h)
        g_lookF[h] += (lh[h] - g_lookF[h]) * kl;
    g_lean[1] += (kLookPitchUp * g_lookF[0] + kLookPitchDown * g_lookF[1]) * CS.leanScale;
    g_lean[5] += (kLookZUp * g_lookF[0] + kLookZDown * g_lookF[1]) * CS.leanScale;
}

void Record(void* p);
void CamFrameOffsets(void* p, float* wpn, float* camOff);
// The shoulders' keep-out. Turning Bip01 Rotate about the gun moves the whole first-person body with it, and pitching
// the barrel down lifts what sits behind the gun: the shoulders, ~27 units back, ~0.47 units per degree. After a run,
// New Vegas's animation leaves the clavicles beside the eye (y 0..2) instead of behind it (y -1.4..-1.7 in a fresh
// game), and at the sprint loop's pitch peaks the pose lifted them from below -4 to +2..3: the body's arm mesh under
// the sleeves ("Arms:0", its shoulder end, flat grey: no texture is meant to show there) came into the top of the
// frame twice a loop (in the lab, takes fl3, fl6: dark pixels in the sky in 13-28% of the frames; none with the pose off or
// that mesh hidden; movement.h's bob made no difference). Lowering the pose to keep them below the eye only moved the
// slab into the middle of the picture (take nvfrfin2): the mesh shows whenever the shoulders are beside the eye at
// eye height, wherever the gun is. Behind the eye it doesn't (the fresh game's clavicles at y -1.5, z +3). So after our
// write, a shoulder joint (both clavicles and the neck) above kShoulderZLow (weight smoothstep from there over 2
// units) and in front of CS.shoulderY sets how far the whole pose moves back, by the sprint pose's weight. Returns
// the shift (units, back). Part of APPROX(f4-sprint-pose).
const float kShoulderZLow = -4.f;
float g_shBack = 0.f;
float g_baseTol = 0.f;  // test (nc cam set baseTol): rotate entries; translate in units x 0.05. 0: exact
int g_recap = 0;          // this frame took the node as the animation's pose
float g_recapDiff = 0.f;  // its largest difference from our last write (as g_baseTol)
}  // namespace cam
#include "cover.h"  // Fallout 4's cover peeking (task c)
#include "fppose.h"  // Fallout 4's first-person poses from its clips (25 Dec)
namespace cam
{
int g_camWt = -1;      // the weapon in hand's type, this frame (LagFrame)
bool g_handFix = true;  // test: "nc cam set handPivot 0" restores the old pivot, bob and carry for non-guns
bool g_shNeck = true;  // test: the neck among the joints
bool InCamFrame(void* node, float* out);
// The quick throw (fpanim.h): F4's left hand path, put on New Vegas's arm by the IK, brings the hand past the face,
// and New Vegas's outfits carry the whole sleeve and shoulder there (F4's arms mesh ends above the elbow): the sleeve,
// open at the shoulder, seen from inside across the lower left of the view for most of the clip, and flat shards in
// its first ~0.25 s (in the lab, takes qt_*, qth_*, 13 Dec, no outfit: New Vegas's untextured body arm "Arms:0", grey; ot_*,
// 7 outfits: the jumpsuit's blue sleeve, the leather and ranger coats' black ones). Not the gun pose's body turn: with
// the gun's move on the right arm alone the sleeve was still there (ra_*), and folding the upper arm's bones by their
// world scale changed nothing drawn (sh_*). Each outfit names its meshes its own way (Arms, Arms:0, arms, Arms01,
// Armor:0, body:0 ...; 80 of the game's outfits read with `nc cam geo`), so [FPAnim] sThrowHide names nodes: "NAME/"
// culls every mesh below a node whose name starts with NAME ("UpperBody/": the outfit's first-person body), "!NAME"
// keeps the meshes whose names start with NAME ("!PipBoyOn": the forearm piece under the Pip-Boy, in most outfits),
// a plain NAME culls the meshes so named. The Pip-Boy, its glove and the right hand hang elsewhere and stay; an outfit
// without a PipBoyOn piece shows the Pip-Boy glove without a forearm. Culled (NiAVObject +0x30 bit 0) while a throw
// plays. Off by default since 14 Dec (sThrowHide empty): the creator found the culled sleeves worse than the sleeve;
// the spin of the hand that came with it was fpanim.h's (APPROX throw-hand-turn-repair). APPROX(throw-arm-mesh-cull).
bool g_throwHideOn = true;  // nc cam set throwHide 0|1
bool g_throwHid = false;
std::vector<std::string> g_throwHideNames;
std::vector<void*> g_throwHidObjs;  // the objects we culled (not ones already culled)
void ThrowHide(void* p, bool hide)
{
    static bool loaded = false;
    if (!loaded)
    {
        loaded = true;
        std::string v = IniStr("FPAnim", "sThrowHide", "");
        size_t a = 0;
        while (a <= v.size())
        {
            size_t b = v.find(',', a);
            if (b == std::string::npos)
                b = v.size();
            if (b > a)
                g_throwHideNames.push_back(v.substr(a, b - a));
            a = b + 1;
        }
    }
    // (object, below a node named in a "NAME/" entry)
    std::vector<std::pair<void*, bool>> st{{FirstPersonRoot(p), false}};
    std::vector<void*> found;
    while (!st.empty())
    {
        void* o = st.back().first;
        bool under = st.back().second;
        st.pop_back();
        if (!o)
            continue;
        const char* nm = *(const char**)((char*)o + 0x08);
        void* node = AsNode(o);
        bool keep = false;
        if (nm)
            for (const std::string& h : g_throwHideNames)
            {
                if (h.size() > 1 && h.back() == '/')
                    under = under || (node && !_strnicmp(nm, h.c_str(), h.size() - 1));
                else if (h.size() > 1 && h[0] == '!')
                    keep = keep || !_strnicmp(nm, h.c_str() + 1, h.size() - 1);
                else if (!_stricmp(nm, h.c_str()))
                    found.push_back(o);
            }
        if (keep)
            continue;
        if (node)
        {
            void** kids = *(void***)((char*)node + 0xA0);
            UInt16 count = *(UInt16*)((char*)node + 0xA6);
            for (UInt16 i = 0; kids && i < count; ++i)
                st.push_back({kids[i], under});
        }
        else if (under)
            found.push_back(o);
    }
    for (void* o : found)
    {
        UInt32& fl = *(UInt32*)((char*)o + 0x30);
        if (hide && !(fl & 1u))
        {
            fl |= 1u;
            g_throwHidObjs.push_back(o);
        }
        else if (!hide && std::find(g_throwHidObjs.begin(), g_throwHidObjs.end(), o) != g_throwHidObjs.end())
            fl &= ~1u;
    }
    if (!hide)
        g_throwHidObjs.clear();
    g_throwHid = hide;
}

float ShoulderBack()
{
    float back = 0.f;
    for (int ji = 0; ji < 3; ++ji)
    {
        void* j = g_nodes.shoulder[ji];
        if (ji == 2 && !g_shNeck)
            continue;
        float c[3];
        if (!j || !InCamFrame(j, c))
            continue;
        float u = (c[2] - kShoulderZLow) / 2.f;
        u = u < 0.f ? 0.f : u > 1.f ? 1.f : u;
        float need = u * u * (3.f - 2.f * u) * (c[1] - CS.shoulderY) * g_sprW;
        if (need > back)
            back = need;
    }
    return back;
}

// ---------------------------------------------------------------------------------------------------
// The body stays, the arms go with the gun (26 Dec). New Vegas's first-person arms come with the whole upper body, legs and all, and its
// collarbones lie 3-4 units ahead of the eye, 4 under it. Two things came of that, measured with v2/proof/fpclip_lab.py (every mesh as drawn):
//   the near plane (fNearDistance, 5) cuts the shirt at the collarbones, and as soon as the arms rise a little what is left of it comes into
//   the view as a loose piece: in every jump and quick throw (New Vegas's own too), and with our poses when looking up;
//   our poses turn all of Bip01 Rotate about the gun, body too: a pistol's bash (over 90 degrees) swept the headless body through the view.
// So after the pose, on the bones only: the body goes back to where New Vegas's animation had it, then straight back until the collarbones are
// kBodyY from the eye. The right forearm, hand and gun stay as posed, the left ones too when that hand is at the gun (kNear, kFar from the
// right one); a left arm that isn't stays with the body. Each upper arm turns about its elbow to the body's shoulder; where the pose took the
// shoulder far (kFew to kMany units) the elbow bends towards it too, the hand left alone. The bones' own transforms come back at our next step,
// before anything else: the game animates (0x0094AE40), then we write, then it polls the input, and only then it draws, with the player moved to
// the world's origin and every bone worked out again from its own transform (fpclip.h's order log, 26 Dec). Put back at the poll, nothing shows. (F4's arms are a mesh of their own without a body: nothing of this to port.)
}
namespace useit  // useitem.h: the arms while an item is used by hand
{
bool Arm(int k);
bool ArmPose(int k, const float* C, const float* E, float* U, float* F, float* H);
bool Grip(void* p);
void GripFinger(int j, float* m);
bool Finger(int k, int j, float* m);
void Thing(void* hand);
bool HideGun();
bool DropRight();
}
namespace cam
{
const float kBodyY = -2.f, kArmY = 0.f, kNear = 34.f, kFar = 46.f, kFew = 8.f, kMany = 20.f;
#ifdef NC_TESTBUS
void (*g_fpclipAtLag)() = nullptr;
#endif
struct Guard
{
    void *root = nullptr, *pelvis = nullptr, *ua[2] = {}, *fa[2] = {}, *ha[2] = {}, *fin[2][15] = {};
    struct Saved { void* n; float was[12], wrote[12]; } saved[40];  // 7, and an item's fingers
    int n = 0;
    float back = 0.f, turn[2] = {};  // units, degrees (the test bus)
} g_guard;
float* LocalOf(void* n) { return (float*)((char*)n + 0x34); }  // rotate 9 (+0x34), translate 3 (+0x58)
void GuardSave(void* n)
{
    Guard::Saved& s = g_guard.saved[g_guard.n++];
    s.n = n;
    memcpy(s.was, LocalOf(n), sizeof s.was);
}
void GuardWrote(bool update = true)
{
    Guard::Saved& s = g_guard.saved[g_guard.n - 1];
    memcpy(s.wrote, LocalOf(s.n), sizeof s.wrote);
    if (!update)
        return;
    UInt32 upd[4] = {0, 0, 0, 0};
    ((void(__thiscall*)(void*, void*))0x00a59c60)(s.n, upd);
}
void GuardRestore()  // at the next step; a transform someone else wrote since stays
{
    if (g_guard.root && g_guard.root == FirstPersonRoot(Player()))
        for (int i = g_guard.n; i-- > 0;)
            if (!memcmp(LocalOf(g_guard.saved[i].n), g_guard.saved[i].wrote, sizeof g_guard.saved[i].wrote))
                memcpy(LocalOf(g_guard.saved[i].n), g_guard.saved[i].was, sizeof g_guard.saved[i].was);
    g_guard.n = 0;
}
// a node's local transform so that its world one is W (rotate 9, translate 3)
bool GuardPlace(void* n, const float* W)
{
    void* par = *(void**)((char*)n + 0x18);
    if (!par)
        return false;
    const float *P = WorldRot(par), *PT = WorldPos(par);
    float ps = *(float*)((char*)par + 0x98);
    ps = ps > 0.01f ? ps : 1.f;
    GuardSave(n);
    float* L = LocalOf(n);
    for (int i = 0; i < 3; ++i)
    {
        for (int j = 0; j < 3; ++j)
            L[i * 3 + j] = P[i] * W[j] + P[3 + i] * W[3 + j] + P[6 + i] * W[6 + j];
        L[9 + i] = (P[i] * (W[9] - PT[0]) + P[3 + i] * (W[10] - PT[1]) + P[6 + i] * (W[11] - PT[2])) / ps;
    }
    GuardWrote();
    return true;
}
float Smooth(float v, float a, float b)
{
    v = (v - a) / (b - a);
    v = v < 0.f ? 0.f : v > 1.f ? 1.f : v;
    return v * v * (3.f - 2.f * v);
}
void BodyBehind()
{
    Guard& g = g_guard;
    g.back = g.turn[0] = g.turn[1] = 0.f;
    if (g.root != g_nodes.root)
    {
        void* root = g_nodes.root;
        g.root = root;
        g.pelvis = FindNode(root, "Bip01 Pelvis");
        g.ua[0] = FindNode(root, "Bip01 L UpperArm"), g.ua[1] = FindNode(root, "Bip01 R UpperArm");
        g.fa[0] = FindNode(root, "Bip01 L Forearm"), g.fa[1] = FindNode(root, "Bip01 R Forearm");
        g.ha[0] = g_nodes.lhand, g.ha[1] = g_nodes.rhand;
        static const char* const kFin[5] = {"Thumb1", "Finger1", "Finger2", "Finger3", "Finger4"};
        for (int i = 0; i < 30; ++i)
        {
            char b[32];
            snprintf(b, sizeof b, "Bip01 %c %s%s", i < 15 ? 'L' : 'R', kFin[i % 15 / 3], i % 3 == 0 ? "" : i % 3 == 1 ? "1" : "2");
            g.fin[i / 15][i % 15] = FindNode(root, b);
        }
    }
    void* rot = g_nodes.rotate;
    void* par = rot ? *(void**)((char*)rot + 0x18) : nullptr;
    const bool use[2] = {useit::Arm(0), useit::Arm(1)};
    if ((!CS.bodyBehind && !use[0]) || !par || !g.pelvis || !g.ua[0] || !g.ua[1] || !g.fa[0] || !g.fa[1] || !g.ha[0] || !g.ha[1] || !g_nodes.cam1st ||
        !g_nodes.shoulder[0] || !g_nodes.shoulder[1])
        return;
    const float *C = WorldRot(g_nodes.cam1st), *E = WorldPos(g_nodes.cam1st);
    const float fw[3] = {C[1], C[4], C[7]}, eye[3] = {E[0], E[1], E[2]};
    auto ahead = [&](const float* p) { return fw[0] * (p[0] - eye[0]) + fw[1] * (p[1] - eye[1]) + fw[2] * (p[2] - eye[2]); };
    // X: from where the pose has the skeleton to where the animation alone had it (Bip01 Rotate's base, g_base)
    float X[9], from[3], to[3];
    {
        const float *P = WorldRot(par), *PT = WorldPos(par), *R = WorldRot(rot), *T = WorldPos(rot);
        float ps = *(float*)((char*)par + 0x98), R0[9];
        MatMul(P, g_base, R0);
        for (int i = 0; i < 3; ++i)
        {
            for (int j = 0; j < 3; ++j)
                X[i * 3 + j] = R0[i * 3] * R[j * 3] + R0[i * 3 + 1] * R[j * 3 + 1] + R0[i * 3 + 2] * R[j * 3 + 2];
            from[i] = T[i];
            to[i] = PT[i] + ps * (P[i * 3] * g_base[9] + P[i * 3 + 1] * g_base[10] + P[i * 3 + 2] * g_base[11]);
        }
    }
    auto home = [&](const float* p, float* o) {
        float d[3] = {p[0] - from[0], p[1] - from[1], p[2] - from[2]};
        for (int i = 0; i < 3; ++i)
            o[i] = to[i] + X[i * 3] * d[0] + X[i * 3 + 1] * d[1] + X[i * 3 + 2] * d[2];
    };
    auto dist = [](const float* a, const float* b) {
        return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
    };
    bool throwing = fpa::ThrowPlaying();  // its own hand path for the left arm (fpanim.h)
    float loose = throwing || use[0] ? 0.f : Smooth(dist(WorldPos(g.ha[0]), WorldPos(g.ha[1])), kNear, kFar);
    float U[2][12], F[2][12], H[2][12];
    bool bent[2] = {};
    for (int k = 0; k < 2; ++k)
    {
        memcpy(U[k], WorldRot(g.ua[k]), 36), memcpy(U[k] + 9, WorldPos(g.ua[k]), 12);
        memcpy(F[k], WorldRot(g.fa[k]), 36), memcpy(F[k] + 9, WorldPos(g.fa[k]), 12);
        memcpy(H[k], WorldRot(g.ha[k]), 36), memcpy(H[k] + 9, WorldPos(g.ha[k]), 12);
        float S[3];  // the shoulder of the body
        home(U[k] + 9, S);
        const float la = dist(U[k] + 9, F[k] + 9), lb = dist(F[k] + 9, H[k] + 9);
        if (use[k])
        {
            useit::ArmPose(k, C, eye, U[k], F[k], H[k]);
            const float* e = LocalOf(g.fa[k]) + 9;  // the elbow in the upper arm
            for (int j = 0; j < 3; ++j)
                U[k][9 + j] = F[k][9 + j] - (U[k][j * 3] * e[0] + U[k][j * 3 + 1] * e[1] + U[k][j * 3 + 2] * e[2]);
        }
        else if (k == 1 && useit::DropRight())
            for (float* B : {U[1], F[1], H[1]})
                for (int j = 0; j < 3; ++j)
                    B[9 + j] -= 45.f * C[j * 3 + 2];
        if (k == 0 && loose > 0.f)  // the arm with the body: turned back about its shoulder, all of it
        {
            float Q[9], s0[3];
            if (loose < 1.f)
                fpa::ScaleRot(X, loose, Q);
            else
                memcpy(Q, X, sizeof Q);
            memcpy(s0, U[0] + 9, sizeof s0);
            for (float* B : {U[0], F[0], H[0]})
            {
                float R[9], d[3] = {B[9] - s0[0], B[10] - s0[1], B[11] - s0[2]};
                MatMul(Q, B, R);
                memcpy(B, R, sizeof R);
                for (int i = 0; i < 3; ++i)
                    B[9 + i] = s0[i] + (S[i] - s0[i]) * loose + Q[i * 3] * d[0] + Q[i * 3 + 1] * d[1] + Q[i * 3 + 2] * d[2];
            }
        }
        if (k == 0 && throwing)
            memcpy(S, U[0] + 9, sizeof S);
        float d = ahead(S) - kArmY;
        for (int j = 0; j < 3 && d > 0.f; ++j)
            S[j] -= d * fw[j];
        float a = la, b = lb, off = dist(S, U[k] + 9);
        if (a < 1.f || b < 1.f || off < 0.01f)
            continue;
        float e0[3], e1[3], R[9], Q[9], E1[3];
        memcpy(E1, F[k] + 9, sizeof E1);
        float w = use[k] ? 1.f : throwing && k == 0 ? 0.f : Smooth(off, kFew, kMany);
        if (w > 0.f)  // the elbow, between the body's shoulder and the hand, on the side it was
        {
            const float* T = H[k] + 9;
            float l = dist(S, T), u[3], pl[3], pd = 0.f;
            if (l > 1.f)
            {
                float lc = l > a + b - 0.05f ? a + b - 0.05f : l < fabsf(a - b) + 0.5f ? fabsf(a - b) + 0.5f : l;
                for (int j = 0; j < 3; ++j)
                    u[j] = (S[j] - T[j]) / l, pl[j] = E1[j] - T[j], pd += pl[j] * u[j];
                for (int j = 0; j < 3; ++j)
                    pl[j] -= pd * u[j];
                fpa::Norm(pl);
                float x = (b * b - a * a + lc * lc) / (2.f * lc), h = sqrtf(std::max(0.f, b * b - x * x));
                for (int j = 0; j < 3; ++j)
                    e0[j] = E1[j] - T[j], e1[j] = e0[j] + (u[j] * x + pl[j] * h - e0[j]) * w;
                fpa::Norm(e0), fpa::Norm(e1);
                fpa::Swing(e0, e1, Q);
                MatMul(Q, F[k], R);
                memcpy(F[k], R, sizeof R);
                for (int j = 0; j < 3; ++j)
                    F[k][9 + j] = T[j] + b * e1[j];
                bent[k] = true;
            }
        }
        for (int j = 0; j < 3; ++j)
            e0[j] = U[k][9 + j] - E1[j], e1[j] = S[j] - F[k][9 + j];
        fpa::Norm(e0), fpa::Norm(e1);
        fpa::Swing(e0, e1, Q);
        MatMul(Q, U[k], R);
        memcpy(U[k], R, sizeof R);
        for (int j = 0; j < 3; ++j)
            U[k][9 + j] = F[k][9 + j] + a * e1[j];
        float c = e0[0] * e1[0] + e0[1] * e1[1] + e0[2] * e1[2];
        g.turn[k] = acosf(c > 1.f ? 1.f : c < -1.f ? -1.f : c) * kRad2DegF;
    }
    // the body
    float B[12], c0[3], c1[3];
    MatMul(X, WorldRot(g.pelvis), B);
    home(WorldPos(g.pelvis), B + 9);
    // a throw pulls the left collarbone up to 25 units ahead to give the arm F4's reach (ThrowArm); that is the arm's, the body's stays
    const float* clav = throwing ? fpa::ThrowClavBase() : nullptr;
    float l0[3];
    memcpy(l0, WorldPos(g_nodes.shoulder[0]), sizeof l0);
    if (void* cp = clav ? *(void**)((char*)g_nodes.shoulder[0] + 0x18) : nullptr)
        for (int i = 0; i < 3; ++i)
            l0[i] = WorldPos(cp)[i] + *(float*)((char*)cp + 0x98) * (WorldRot(cp)[i * 3] * clav[0] + WorldRot(cp)[i * 3 + 1] * clav[1] + WorldRot(cp)[i * 3 + 2] * clav[2]);
    home(l0, c0), home(WorldPos(g_nodes.shoulder[1]), c1);
    g.back = std::max(0.f, std::max(ahead(c0), ahead(c1)) - kBodyY);
    for (int i = 0; i < 3; ++i)
        B[9 + i] -= g.back * fw[i];
    if (!GuardPlace(g.pelvis, B))
        return;
    if (clav)
    {
        GuardSave(g_nodes.shoulder[0]);
        memcpy(LocalOf(g_nodes.shoulder[0]) + 9, clav, 12);
        GuardWrote();
    }
    for (int k = 0; k < 2; ++k)
    {
        GuardPlace(g.ua[k], U[k]);
        GuardPlace(g.fa[k], F[k]);
        if (bent[k] || use[k])
        {
            for (int j = 0; j < 15 && use[k]; ++j)
                if (g.fin[k][j])
                {
                    GuardSave(g.fin[k][j]);
                    useit::Finger(k, j, LocalOf(g.fin[k][j]));
                    GuardWrote(false);  // the hand's update carries them
                }
            GuardPlace(g.ha[k], H[k]);
        }
    }
    if (useit::Grip(Player()))
        for (int j = 14; j >= 0; --j)
            if (g.fin[1][j])
            {
                GuardSave(g.fin[1][j]);
                useit::GripFinger(j, LocalOf(g.fin[1][j]));
                GuardWrote(j % 3 == 0);  // the knuckle's update carries its finger
            }
}

void LagFrame()
{
    ApplyFov1st();
    GuardRestore();
#ifdef NC_TESTBUS
    if (g_fpclipAtLag)
        g_fpclipAtLag();  // fpclip.h: what the last frame was drawn with
#endif
    void* p = Player();
    double now = NowMs();
    float dt = g_lagLastMs > 0 ? (float)((now - g_lagLastMs) / 1000.0) : 0.f;
    g_lagLastMs = now;
    bool first = p && *(UInt8*)((char*)p + 0x64C) == 0;
    if (!p || !first || !FindNodes(p) || !g_nodes.weapon)
    {
        g_haveWrote = false;
        ResetLean();
        return;
    }
    float heading = Rot(p)[2] * kRad2DegF, pitch = Rot(p)[0] * kRad2DegF;
    if (dt <= 0.f || dt >= 0.1f)
        ResetLean();  // a pause, a load: start over
    UpdateRates(now, heading, pitch);
#ifdef NC_TESTBUS
    bool on = CS.enabled && CS.sway && !modlab::CameraOn();  // the harness's fly camera frames something
#else
    bool on = CS.enabled && CS.sway;
#endif
    bool clean = dt > 0.f && dt < 0.1f;
    g_camWt = CamWeaponType(p);
    {
        bool sprint = CS.sprintPose && (g_sprForce >= 0 ? g_sprForce == 1 : mv_Sprinting());
#ifdef NC_TESTBUS
        bool frames = modlab::CameraOn();
#else
        bool frames = false;
#endif
        fpp::Step(p, clean ? dt : 0.f, CS.enabled && !frames && g_camWt >= 3 && g_camWt <= 9, sprint,
                  cover::CV.gunDownPose && cover::g_cd.gunDown && cover::CanUseCover(p));
    }
    on = on && !fpp::Sway();  // Fallout 4's lean and stride come from its clips instead (fppose.h)
    if (!g_leanForce && dt > 0.f && dt < 0.1f)
        StepLean(dt, on);
    bool stepGait = !g_leanForce && dt > 0.f && dt < 0.1f;
    // Anything but a gun (fists, melee, grenades, mines, thrown: types other than 3-9) has its Weapon node in the
    // hand, which a throw or a punch swings out to arm's length and up by tens of units. Three things took that for
    // the gun (the creator's grenade throw, 10 Dec: the right sleeve filled the screen; the lab takes th3-th7):
    //  - the gait read the hand's rise as a bob and pitched the body up to 76 deg (StepGait is fed the right
    //    clavicle's height instead, which bobs with the body);
    //  - the lean and the sprint pose turned the body about the hand (they turn about the right clavicle instead);
    //  - the sprint pose's pistol carry lifted the right upper arm beside the eye before a throw. F4 never holds a
    //    grenade as a weapon (its throw is a key, the gun stays in hand), so thrown weapons (10-13) get no carry.
    bool thrown = g_handFix && (g_camWt < 3 || g_camWt > 9);  // the hand pivot and the clavicle's bob
    bool noCarry = g_handFix && g_camWt >= 10 && g_camWt <= 13;
    static bool lastThrown = false;
    if (thrown != lastThrown)
    {
        g_gaitHave = false;  // the gait's source changes (hand or clavicle): start its mean over, no false bob
        g_gaitN = 0;
        lastThrown = thrown;
    }
    if (dt > 0.f && dt < 0.1f)
        StepSprint(dt, CS.enabled && CS.sprintPose && !noCarry && !fpp::Poses() &&
                           (g_sprForce >= 0 ? g_sprForce == 1 : mv_Sprinting()));

    if (fpp::Poses())
    {
        g_sprU = g_sprW = fpp::SprintW();  // the shoulders' keep-out and the gait go by it
        memset(g_spr, 0, sizeof g_spr);
    }

    void* n = g_nodes.rotate;
    float* lr = LocalRot(n);
    float* lt = LocalPos(n);
    // the animation rewrites the node each frame it keys it; when it didn't, what's there is ours from last frame.
    // (12 Dec: the creator's up / down jitter looked like this compare taking our pose for the animation's: the gun
    // stepped and the steps stacked. They were the gun-out flinch of the gangers' hits on him; with no enemies the
    // gun follows the view with no step, ab2 takes on the play copy. g_baseTol, a test switch, stays exact: a tolerance would
    // drop animation motion smaller than it per frame.)
    // Each channel on its own: a clip that keys the rotate only (New Vegas's own clips; the ported F4 10mm's since 13
    // Dec) leaves the translate as we wrote it, spring and lean offsets in it. Taken back as the base with the rotate,
    // those offsets stacked every frame and the arms drifted away (8,000 units in a few seconds, the lab fix_walk).
    g_recap = 0;
    g_recapDiff = 0.f;
    float rotDiff = 0.f, posDiff = 0.f;
    if (g_haveWrote)
        for (int i = 0; i < 12; ++i)
        {
            float e = fabsf((i < 9 ? lr[i] : lt[i - 9]) - g_wrote[i]) * (i < 9 ? 1.f : 0.05f);
            (i < 9 ? rotDiff : posDiff) = std::max(i < 9 ? rotDiff : posDiff, e);
        }
    g_recapDiff = std::max(rotDiff, posDiff);
    if (!g_haveWrote || rotDiff > g_baseTol)
    {
        memcpy(g_base, lr, 9 * sizeof(float));
        g_recap |= 1;
    }
    if (g_lockTranslate ? !g_baseTLocked : (!g_haveWrote || posDiff > g_baseTol))
    {
        memcpy(g_base + 9, lt, 3 * sizeof(float));
        g_baseTLocked = true;
        g_recap |= 2;
    }
    // the gun turns about itself: its position in Bip01 Rotate's frame (from the world transforms, which only the
    // animation below Rotate decides), then in Rotate's parent's (Bip01 Translate: the camera's axes) under the base.
    // (a thrown weapon turns about the right clavicle: see above)
    void* pivot = thrown && g_nodes.shoulder[1] ? g_nodes.shoulder[1] : g_nodes.weapon;
    const float* RW = WorldRot(n);
    const float* TW = WorldPos(n);
    const float* GW = WorldPos(pivot);
    float dw[3] = {GW[0] - TW[0], GW[1] - TW[1], GW[2] - TW[2]};
    float wr[3], pv[3];
    for (int j = 0; j < 3; ++j)
        wr[j] = RW[0 * 3 + j] * dw[0] + RW[1 * 3 + j] * dw[1] + RW[2 * 3 + j] * dw[2];
    for (int i = 0; i < 3; ++i)
        pv[i] = g_base[i * 3 + 0] * wr[0] + g_base[i * 3 + 1] * wr[1] + g_base[i * 3 + 2] * wr[2] + g_base[9 + i];
    if (stepGait)
    {
        float w[3], co[3];
        CamFrameOffsets(p, w, co);
        float cl[3];
        if (thrown && g_nodes.shoulder[1] && InCamFrame(g_nodes.shoulder[1], cl))
            w[2] = cl[2];  // (see above: the clavicle's bob, not the throwing hand's)
        // a jump no stride makes (a teleport: with a grenade in hand the first-person body stays at the old place
        // until the player moves, then snaps 1000 units, and the gait read the snap as a bob, 285 deg; the lab th7)
        static float lastBob = 0.f;
        if (fabsf(w[2] - lastBob) > 20.f)
        {
            g_gaitHave = false;
            g_gaitN = 0;
        }
        lastBob = w[2];
        // Not under Fallout 4's own clips: the gait stands in for F4's stride motion on New Vegas's clips, and a
        // ported clip carries F4's stride itself (the arms bob ~10 units in its run). Read as a bob, that pitched the
        // gun +-9-15 deg on top of F4's motion (a bob after each sprint, 13 Dec).
        // Not while F4's gun-out stagger turns the view (fpanim.h): the gun's height against the turned camera root swings
        // with the turn (5-48 units over a clip, the lab ex_* takes, 13 Dec), which the gait read as a bob and pitched the gun
        // by up to 1.8 deg a unit while walking. The gait holds its last pitch and roll through the clip and starts its
        // mean over after it. APPROX(f4-stagger-gait-hold): F4's stride motion under its stagger clips isn't carried.
        static bool wasStagger = false;
        bool stagger = fpa::g_clip >= 0;
        if (stagger)
            wasStagger = true;
        else
        {
            if (wasStagger)
            {
                g_gaitHave = false;
                g_gaitN = 0;
                wasStagger = false;
            }
            StepGait(now, dt, w[2], Pos(p), on && !PortedClipsPlaying(p));
        }
    }
    // Fallout 4's own poses (fppose.h): where New Vegas's animation alone has the gun in the view, its own motion off
    float ownR[9], ownT[3];
    {
        // against Camera1st, the view the arms are drawn from: the camera root is elsewhere at this point of a frame (17
        // units ahead at a run, 20 off in a jump; take fl1, 25 Dec)
        void* par = *(void**)((char*)n + 0x18);
        void* cr = g_nodes.cam1st;
        float vr[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}, vt[3] = {0, 0, 0};
        if (fpp::g_on && par && cr && !thrown)
        {
            const float *GR = WorldRot(g_nodes.weapon), *P = WorldRot(par), *C = WorldRot(cr), *PT = WorldPos(par), *CT = WorldPos(cr);
            float a[9], b[9], cp[9];
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 3; ++j)
                {
                    a[i * 3 + j] = RW[0 * 3 + i] * GR[0 * 3 + j] + RW[1 * 3 + i] * GR[1 * 3 + j] + RW[2 * 3 + i] * GR[2 * 3 + j];
                    cp[i * 3 + j] = C[0 * 3 + i] * P[0 * 3 + j] + C[1 * 3 + i] * P[1 * 3 + j] + C[2 * 3 + i] * P[2 * 3 + j];
                }
            MatMul(g_base, a, b);
            MatMul(cp, b, vr);
            float dc[3] = {PT[0] - CT[0], PT[1] - CT[1], PT[2] - CT[2]};
            for (int i = 0; i < 3; ++i)
                vt[i] = C[0 * 3 + i] * dc[0] + C[1 * 3 + i] * dc[1] + C[2 * 3 + i] * dc[2] + cp[i * 3 + 0] * pv[0] +
                        cp[i * 3 + 1] * pv[1] + cp[i * 3 + 2] * pv[2];
        }
        if (fpp::g_on && fpa::g_viewHave)  // as the view was before ApplyView turned it: the arms don't hang from it
        {
            float a[9], b[3];
            MatMul(fpa::g_viewR, vr, a);
            memcpy(vr, a, sizeof vr);
            for (int i = 0; i < 3; ++i)
                b[i] = fpa::g_viewR[i * 3] * vt[0] + fpa::g_viewR[i * 3 + 1] * vt[1] + fpa::g_viewR[i * 3 + 2] * vt[2] + fpa::g_viewT[i];
            memcpy(vt, b, sizeof vt);
        }
        fpp::OwnMotion(p, clean && !thrown ? dt : 0.f, vr, vt, ownR, ownT);
    }
    float m[9], r[9];
    float dp[6];
    if (fpp::Poses())
        memset(dp, 0, sizeof dp);
    else
        cover::DownPose(dp);  // the gun lowered against a wall (cover.h)
    {
        float gw[3], gco[3];  // F4's gun-out stagger on the arms (fpanim.h), about the gun
        CamFrameOffsets(p, gw, gco);
        fpa::ArmsPose(gw, dp);
        fpa::ThrowSample();  // F4's quick throw: the gun's move (fpanim.h)
        fpa::ThrowGunPose(dp);
    }
    {
        bool want = g_throwHideOn && fpa::ThrowPlaying();
        if (want != g_throwHid)
            ThrowHide(p, want);
    }
    for (int i = 0; i < 6; ++i)
        g_kick[i] += dp[i];
    // the sprint pose's loop carries F4's own stride motion: the gait's pitch and roll fade out under it
    float gk = (1.f - g_sprW) * (1.f - fpp::g_ownW);
    LeanMatrix(g_lean[0] + g_spr[0] + g_kick[0], g_lean[1] + g_gait[0] * gk + g_spr[1] + g_kick[1],  // + g_kick
               g_lean[2] + g_gait[1] * gk + g_spr[2] + g_kick[2], m);
    if (fpp::g_on)
    {
        float a[9], b[9];
        MatMul(fpp::g_out.R, m, a);
        MatMul(a, ownR, b);
        memcpy(m, b, sizeof m);
    }
    MatMul(m, g_base, r);
    float d[3] = {g_base[9] - pv[0], g_base[10] - pv[1], g_base[11] - pv[2]};
    float t[3];
    for (int i = 0; i < 3; ++i)
        t[i] = m[i * 3 + 0] * d[0] + m[i * 3 + 1] * d[1] + m[i * 3 + 2] * d[2] + pv[i] + g_lean[3 + i] + g_spr[3 + i] +
               g_kick[3 + i] + (fpp::g_on ? fpp::g_out.T[i] + ownT[i] : 0.f);  // + g_kick
    for (int i = 0; i < 6; ++i)
        g_kick[i] -= dp[i];
    // F4's gun-out stagger turns the view (fpanim.h ApplyView, on the camera root's local transform before its update):
    // the arms turned with it, about the eye, by the same rotation in the arms' parent's axes (fpanim.h ArmsTurn)
    {
        float Rv[9], Tv[3];
        void* par = *(void**)((char*)n + 0x18);
        void* cr = CameraRoot();
        if (par && cr && fpa::ArmsTurn(Rv, Tv))
        {
            const float* WP = WorldRot(par);
            const float* WR = WorldRot(cr);  // already turned: W0 Rv
            float W0[9], M[9], tmp[9], Rp[9];
            for (int i = 0; i < 3; ++i)  // W0 = WR Rv^T
                for (int j = 0; j < 3; ++j)
                    W0[i * 3 + j] = WR[i * 3 + 0] * Rv[j * 3 + 0] + WR[i * 3 + 1] * Rv[j * 3 + 1] + WR[i * 3 + 2] * Rv[j * 3 + 2];
            for (int i = 0; i < 3; ++i)  // M = WP^T W0: the camera root's axes into the parent's
                for (int j = 0; j < 3; ++j)
                    M[i * 3 + j] = WP[0 * 3 + i] * W0[0 * 3 + j] + WP[1 * 3 + i] * W0[1 * 3 + j] + WP[2 * 3 + i] * W0[2 * 3 + j];
            MatMul(M, Rv, tmp);  // Rp = M Rv M^T
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 3; ++j)
                    Rp[i * 3 + j] = tmp[i * 3 + 0] * M[j * 3 + 0] + tmp[i * 3 + 1] * M[j * 3 + 1] + tmp[i * 3 + 2] * M[j * 3 + 2];
            const float* TP = WorldPos(par);
            const float* E = WorldPos(cr);
            float de[3] = {E[0] - TP[0], E[1] - TP[1], E[2] - TP[2]}, e[3];
            for (int j = 0; j < 3; ++j)
                e[j] = WP[0 * 3 + j] * de[0] + WP[1 * 3 + j] * de[1] + WP[2 * 3 + j] * de[2];
            // the eye has moved by Tv already: turned about where it was, set down at where it is
            float sv[3];
            for (int i = 0; i < 3; ++i)
                sv[i] = M[i * 3 + 0] * Tv[0] + M[i * 3 + 1] * Tv[1] + M[i * 3 + 2] * Tv[2];
            float r2[9], d2[3] = {t[0] - e[0] + sv[0], t[1] - e[1] + sv[1], t[2] - e[2] + sv[2]};
            MatMul(Rp, r, r2);
            memcpy(r, r2, sizeof r);
            for (int i = 0; i < 3; ++i)
                t[i] = Rp[i * 3 + 0] * d2[0] + Rp[i * 3 + 1] * d2[1] + Rp[i * 3 + 2] * d2[2] + e[i];
        }
    }
    // the order check: F4's first-person spring (movement.h) moved the camera, and the arms ride with it, once a frame
    {
        static int seen = 0, before = 0;
        if (seen < 600)
        {
            ++seen;
            before += mv::g_springRuns == 1;
            if (seen == 600)
                Log("camera: the spring ran once before the arms in %d of 600 frames", before);
        }
        mv::g_springRuns = 0;
    }
    memcpy(lr, r, sizeof r);
    memcpy(lt, t, sizeof t);
    UInt32 upd[4] = {0, 0, 0, 0};
    ((void(__thiscall*)(void*, void*))0x00a59c60)(n, upd);
    g_shBack = ShoulderBack();
    if (g_shBack > 0.001f)
    {
        t[1] -= g_shBack;
        memcpy(lt, t, sizeof t);
        ((void(__thiscall*)(void*, void*))0x00a59c60)(n, upd);
    }
    if (fpa::ThrowPlaying())  // F4's quick throw: the left arm onto F4's hand path (fpanim.h)
    {
        static void *lroot = nullptr, *lua = nullptr, *lfa = nullptr;
        if (lroot != g_nodes.root)
        {
            lroot = g_nodes.root;
            lua = FindNode(lroot, "Bip01 L UpperArm");
            lfa = FindNode(lroot, "Bip01 L Forearm");
        }
        if (void* cr = CameraRoot())
            fpa::ThrowArm(WorldRot(cr), WorldPos(cr), g_nodes.shoulder[0], lua, lfa, g_nodes.lhand);
    }
    useit::Thing(g_nodes.lhand);
    {
        static void* hid = nullptr;  // the gun out of sight for an item (Fallout 4's CullWeapons)
        bool want = useit::HideGun();
        if (want)
            *(UInt32*)((char*)(hid = g_nodes.weapon) + 0x30) |= 1;
        else if (hid && hid == g_nodes.weapon)
            *(UInt32*)((char*)hid + 0x30) &= ~1u;
        if (!want)
            hid = nullptr;
    }
    BodyBehind();
    memcpy(g_wrote, r, sizeof r);
    memcpy(g_wrote + 9, t, sizeof t);
    g_haveWrote = true;
    Record(p);
}

// the recorder's poll_*: the gun against Camera1st at the input poll (0x0086F390), which the main loop 0x0086E650
// runs after the last frame's draw and before the game's update: the gun as it was drawn (drawn_*, read in the
// camera hook, comes after the next frame's animation and differs from it whenever a clip keys Bip01 Rotate)
bool InFrame(void* node, void* ref, float* out, int k, float* ax);  // (below)
#ifdef NC_TESTBUS
void (*g_fpclipAtPoll)() = nullptr;
#endif
void ReadAtPoll()
{
    void* p = Player();
    if (g_rec && p && FirstPersonRoot(p) == g_nodes.root && g_nodes.weapon && g_nodes.cam1st)
        InFrame(g_nodes.weapon, g_nodes.cam1st, g_atPoll, -1, nullptr);
}

UInt32 g_rootUpdateNext = 0x00a59c60;
bool InFrame(void* node, void* ref, float* out, int k, float* ax);  // (below)
float g_drawn[3] = {NAN, NAN, NAN};  // the gun against Camera1st as last frame left it, read before this frame's update
void __fastcall RootUpdateHook(void* node, void* /*edx*/, void* upd)
{
    if (g_rec && g_nodes.weapon && g_nodes.cam1st)
        InFrame(g_nodes.weapon, g_nodes.cam1st, g_drawn, -1, nullptr);
    fpa::ApplyView(node);  // F4's gun-out stagger moves the view (fpanim.h), before the root's update
    ((void(__thiscall*)(void*, void*))g_rootUpdateNext)(node, upd);
    LagFrame();
}

// ---------------------------------------------------------------------------------------------------
// Measurement (test builds' "nc cam rec on FILE"): a row a frame after the lag is applied, everything from the game's
// state: the weapon bone in the camera root's frame (x right, y forward, z up), the camera's turn away from the
// player's own heading and pitch (the shake, plus the head roll while moving), the shake state, the lag.
// a node's world position in the camera root's frame (x right, y forward, z up); false without one
bool InCamFrame(void* node, float* out)
{
    out[0] = out[1] = out[2] = 0;
    void* root = CameraRoot();
    if (!root || !node)
        return false;
    const float* R = WorldRot(root);
    const float* C = WorldPos(root);
    const float* w = WorldPos(node);
    float d[3] = {w[0] - C[0], w[1] - C[1], w[2] - C[2]};
    for (int j = 0; j < 3; ++j)
        out[j] = R[0 * 3 + j] * d[0] + R[1 * 3 + j] * d[1] + R[2 * 3 + j] * d[2];
    return true;
}

// the first-person pass's frustum half-width and half-height (tangents): half-height 0.75 tan(fov / 2), half-width
// that times the screen's aspect (ApplyFov1st's note). Checked on the lab (1280x720, world FOV 75) by turning the view:
// 10 deg of yaw moved the scenery 112 px (this gives 110), 8 deg of pitch 88 px (88). The scene camera's frustum as
// read between frames doesn't follow the FOV (it read the same at world FOV 75 and 90): only its aspect is used.
void FirstPersonFrustum(void* p, float& hw, float& hh)
{
    hw = hh = 0.f;
    void* cam = SceneCamera();
    if (!cam || !p || Frustum(cam)[2] <= 0.f)
        return;
    float f1 = *(float*)((char*)p + 0x674);
    hh = 0.75f * tanf(f1 * 0.5f / kRad2DegF);
    hw = hh * Frustum(cam)[1] / Frustum(cam)[2];
}

void CamFrameOffsets(void* p, float* wpn, float* camOff)
{
    wpn[0] = wpn[1] = wpn[2] = 0;
    camOff[0] = camOff[1] = camOff[2] = 0;
    void* root = CameraRoot();
    if (!root)
        return;
    const float* R = WorldRot(root);
    const float* C = WorldPos(root);
    if (g_nodes.weapon)
    {
        const float* w = WorldPos(g_nodes.weapon);
        float d[3] = {w[0] - C[0], w[1] - C[1], w[2] - C[2]};
        // columns of the world rotate are the root's axes in the world
        for (int j = 0; j < 3; ++j)
            wpn[j] = R[0 * 3 + j] * d[0] + R[1 * 3 + j] * d[1] + R[2 * 3 + j] * d[2];
    }
    // the camera root's forward (its Y column) against the player's look; its right (X column) tilt for roll
    float fx = R[1], fy = R[4], fz = R[7];
    float h = Rot(p)[2], pt = Rot(p)[0];
    float yaw = atan2f(fx, fy) - h;
    while (yaw > 3.14159265f)
        yaw -= 6.2831853f;
    while (yaw < -3.14159265f)
        yaw += 6.2831853f;
    camOff[0] = yaw * kRad2DegF;
    camOff[1] = (-asinf(fz > 1.f ? 1.f : fz < -1.f ? -1.f : fz) - pt) * kRad2DegF;
    camOff[2] = asinf(R[6] > 1.f ? 1.f : R[6] < -1.f ? -1.f : R[6]) * kRad2DegF;
}

// a node's world position (out) and its local axis k (ax, may be null) in another node's frame
bool InFrame(void* node, void* ref, float* out, int k = -1, float* ax = nullptr)
{
    out[0] = out[1] = out[2] = NAN;
    if (ax)
        ax[0] = ax[1] = ax[2] = NAN;
    if (!node || !ref)
        return false;
    const float* R = WorldRot(ref);
    const float* C = WorldPos(ref);
    const float* w = WorldPos(node);
    float d[3] = {w[0] - C[0], w[1] - C[1], w[2] - C[2]};
    for (int j = 0; j < 3; ++j)
        out[j] = R[0 * 3 + j] * d[0] + R[1 * 3 + j] * d[1] + R[2 * 3 + j] * d[2];
    if (ax && k >= 0)
    {
        const float* W = WorldRot(node);
        for (int j = 0; j < 3; ++j)
            ax[j] = R[0 * 3 + j] * W[0 * 3 + k] + R[1 * 3 + j] * W[1 * 3 + k] + R[2 * 3 + j] * W[2 * 3 + k];
    }
    return true;
}

void RecHeader()
{
    fprintf(g_rec, "frame\tms\theading\tpitch\twpn_x\twpn_y\twpn_z\tcam_yaw\tcam_pitch\tcam_roll\tshake\tshake_t\tlag_yaw\tlag_pitch\trate_yaw\trate_pitch\tpos_x\tpos_y\tpos_z\tspare"
                               "\tg00\tg01\tg02\tg10\tg11\tg12\tg20\tg21\tg22"
                               "\trh_x\trh_y\trh_z\tlh_x\tlh_y\tlh_z\tfov1\tfovw\tfp_hw\tfp_hh\tsh_back\tua_x\tua_y\tua_z\tfa_x\tfa_y\tfa_z"
                               "\tcov_state\tcov_blocked\tcov_down\tcov_peek_t\tcov_down_w\tsights\tsneaking\tcam_x\tcam_y\tcam_z\trecap\trecap_diff\tg_bob\tg_mean\tg_late\tg_fade\tg_n\tg_speed"
                   "\tv1_x\tv1_y\tv1_z\tv1_fx\tv1_fy\tv1_fz\tmflags\tspr_w\tfp_root\twpn_node"
                   "\tc1r_x\tc1r_y\tc1r_z\twr_x\twr_y\twr_z\tdrawn_x\tdrawn_y\tdrawn_z\trot_x\trot_y\trot_z\twrot_x\twrot_y\twrot_z\tbase_x\tbase_y\tbase_z\tpoll_x\tpoll_y\tpoll_z\tap\trunkey\tfpp_yaw\tfpp_pitch\tfpp_roll\tfpp_x\tfpp_y\tfpp_z\tfpp_own\tfpp_fov\tfppv_yaw\tfppv_pitch\tfppv_roll\tfppv_x\tfppv_y\tfppv_z\tfpp_bash\tview_yaw\tview_pitch\tview_roll\tseqs\n");
}

void Record(void* p)
{
    static bool tried = false;
    static unsigned rows = 0;
    if (!g_rec && CS.recIni && !tried)
    {
        tried = true;
        SYSTEMTIME st;
        GetLocalTime(&st);
        char name[64];
        snprintf(name, sizeof name, "NVCombatFP_%04d%02d%02d-%02d%02d%02d.tsv", st.wYear, st.wMonth, st.wDay, st.wHour,
                 st.wMinute, st.wSecond);
        g_rec = fopen((g_outDir + name).c_str(), "w");
        if (g_rec)
        {
            FILETIME ft;
            GetSystemTimeAsFileTime(&ft);
            ULONGLONG t = ((ULONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
            fprintf(g_rec, "#sync\t%.0f\t%.2f\n", (double)(t - 116444736000000000ULL) / 10000.0, NowMs());
            RecHeader();
            Log("camera: recording first person to %s", name);
        }
    }
    if (!g_rec)
        return;
    float w[3], c[3];
    CamFrameOffsets(p, w, c);
    // the gun's axes in the camera's frame: g[i][k] = axis k's component i (columns of the world rotate are axes)
    float g[9] = {0, 0, 0, 0, 0, 0, 0, 0, 0};
    void* root = CameraRoot();
    if (root && g_nodes.weapon)
    {
        const float* R = WorldRot(root);
        const float* W = WorldRot(g_nodes.weapon);
        for (int i = 0; i < 3; ++i)
            for (int k = 0; k < 3; ++k)
                g[i * 3 + k] = R[0 * 3 + i] * W[0 * 3 + k] + R[1 * 3 + i] * W[1 * 3 + k] + R[2 * 3 + i] * W[2 * 3 + k];
    }
    float rh[3], lh[3], hw, hh;
    InCamFrame(g_nodes.rhand, rh);
    InCamFrame(g_nodes.lhand, lh);
    float ua[3] = {NAN, NAN, NAN}, fa[3] = {NAN, NAN, NAN};
    InCamFrame(g_nodes.ruarm, ua);
    InCamFrame(g_nodes.rfarm, fa);
    FirstPersonFrustum(p, hw, hh);
    fprintf(g_rec, "%u\t%.2f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.4f\t%.4f\t%.4f\t%.4f\t%.4f\t%.4f\t%.4f\t%.3f\t%.3f\t%.1f\t%.1f\t%.1f\t%.1f"
                   "\t%.6f\t%.6f\t%.6f\t%.6f\t%.6f\t%.6f\t%.6f\t%.6f\t%.6f"
                   "\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.5f\t%.5f\t%.3f"
                   "\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f"
                   "\t%d\t%d\t%d\t%.4f\t%.3f\t%d\t%d\t%.2f\t%.2f\t%.2f\t%d\t%.6f\t%.3f\t%.3f\t%.3f\t%.3f\t%.0f\t%.1f",
            g_frame, NowMs(), Rot(p)[2] * kRad2DegF, Rot(p)[0] * kRad2DegF, w[0], w[1], w[2], c[0], c[1], c[2],
            ShakeStrength(), ShakeTime(), g_lean[0] + g_spr[0], g_lean[1] + g_gait[0] * (1.f - g_sprW) + g_spr[1],
            g_rateYaw, g_ratePitch, Pos(p)[0], Pos(p)[1], Pos(p)[2], g_lean[2] + g_gait[1] * (1.f - g_sprW) + g_spr[2], g[0],
            g[1], g[2], g[3], g[4], g[5], g[6], g[7], g[8], rh[0], rh[1], rh[2], lh[0], lh[1], lh[2],
            *(float*)((char*)p + 0x674), *(float*)((char*)p + 0x670), hw, hh, g_shBack, ua[0], ua[1], ua[2], fa[0], fa[1], fa[2],
            cover::g_cd.state, (int)cover::g_cd.blocked, (int)cover::g_cd.gunDown,
            cover::g_cd.peekTimer < 0.f ? -1.f : cover::g_cd.peekTimer, cover::g_downW, (int)IronSights(p), (int)Sneaking(p),
            root ? WorldPos(root)[0] : 0.f, root ? WorldPos(root)[1] : 0.f, root ? WorldPos(root)[2] : 0.f, g_recap, g_recapDiff, g_gaitDbg[0], g_gaitDbg[1], g_gaitDbg[2],
            g_gaitDbg[3], g_gaitDbg[4], g_speed);
    // the gun against the view the first-person pass draws (Camera1st: x right, y forward, z up; its Y axis, the
    // barrel's line in New Vegas's gun frame), the movement flags (GetMovementFlags: 1 fwd 2 back 4 left 8 right,
    // 0x200 running), the sprint pose's weight, the first-person root and Weapon node (0 when gone)
    float v1[3], vf[3];
    InFrame(g_nodes.weapon, g_nodes.cam1st, v1, 1, vf);
    fprintf(g_rec, "\t%.3f\t%.3f\t%.3f\t%.4f\t%.4f\t%.4f\t%u\t%.3f\t%p\t%p", v1[0], v1[1], v1[2], vf[0], vf[1], vf[2],
            ((UInt32(__thiscall*)(void*))0x008846e0)(p), g_sprW, g_nodes.root, g_nodes.weapon);
    // Camera1st and the Weapon node in the first-person root's frame (which of the two moved), and the first-person
    // AnimData's 8 sequence slots (player +0x690, AnimData +0xE0: idle, movement, left arm, left hand, weapon, weapon
    // up, weapon down, special idle), each the file's base name or '-'
    float c1r[3] = {}, wr[3] = {};
    InFrame(g_nodes.cam1st, g_nodes.root, c1r);
    InFrame(g_nodes.weapon, g_nodes.root, wr);
    // drawn_*: the gun against Camera1st at the start of this frame's hook, before the update: what the previous
    // frame drew (compare with the previous row's v1)
    fprintf(g_rec, "\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t", c1r[0], c1r[1], c1r[2], wr[0], wr[1], wr[2],
            g_drawn[0], g_drawn[1], g_drawn[2]);
    // Bip01 Rotate in the rig root's frame, the Weapon node in Bip01 Rotate's frame (the animated chain below ours), and
    // the base translate we keep for Bip01 Rotate (the animation's, g_base)
    float rr[3] = {}, wro[3] = {};
    InFrame(g_nodes.rotate, g_nodes.root, rr);
    InFrame(g_nodes.weapon, g_nodes.rotate, wro);
    fprintf(g_rec, "%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t", rr[0], rr[1], rr[2], wro[0], wro[1], wro[2], g_base[9],
            g_base[10], g_base[11]);
    // poll_*: the gun against Camera1st at this frame's input poll, before the game's update: what the last frame drew
    // ap: the player's action points (F4's sprint drains them and ends at 0: the creator's sprints were 0.1-1.2 s, 13 Dec)
    fprintf(g_rec, "%.3f\t%.3f\t%.3f\t%.1f\t%d\t", g_atPoll[0], g_atPoll[1], g_atPoll[2], mv_ActionPoints(p), mv_SprintKeys());
    for (const char* k : {"fppyaw", "fpppitch", "fpproll", "fppx", "fppy", "fppz", "fppown", "fppfov", "fppvyaw", "fppvpitch", "fppvroll", "fppvx", "fppvy", "fppvz", "fppbash"})
    {
        float v = 0.f;
        if (fpp::g_on)
            fpp::Value(k, v);
        fprintf(g_rec, "%.3f\t", v);
    }
    {
        // the view as drawn against the look (heading, pitch): what turns it besides the mouse
        float a[3] = {0, 0, 0};
        if (root)
        {
            float h = Rot(p)[2], q = Rot(p)[0], ch = cosf(h), sh = sinf(h), cq = cosf(q), sq = sinf(q);
            const float L[9] = {ch, sh * cq, sh * sq, -sh, ch * cq, ch * sq, 0.f, -sq, cq};  // the look: right, ahead, up as columns
            const float* R = WorldRot(root);
            float m[9];
            for (int i = 0; i < 3; ++i)
                for (int k = 0; k < 3; ++k)
                    m[i * 3 + k] = L[i] * R[k] + L[3 + i] * R[3 + k] + L[6 + i] * R[6 + k];
            a[0] = -atan2f(-m[1], m[4]) * kRad2DegF, a[1] = asinf(m[7] > 1.f ? 1.f : m[7] < -1.f ? -1.f : m[7]) * kRad2DegF,
            a[2] = -atan2f(-m[6], m[8]) * kRad2DegF;
        }
        fprintf(g_rec, "%.3f\t%.3f\t%.3f\t", a[0], a[1], a[2]);
    }
    void* ad = *(void**)((char*)p + 0x690);
    for (int i = 0; i < 8; ++i)
    {
        void* seq = ad ? *(void**)((char*)ad + 0xE0 + 4 * i) : nullptr;
        const char* nm = seq ? *(const char**)((char*)seq + 0x08) : nullptr;
        const char* b = nm ? nm : "-";
        for (const char* q = b; nm && *q; ++q)
            if (*q == '\\' || *q == '/')
                b = q + 1;
        fprintf(g_rec, i ? "|%s" : "%s", b);
    }
    fputc('\n', g_rec);
    if (++rows % 60 == 0)
        fflush(g_rec);
}

// ---------------------------------------------------------------------------------------------------

// once, at plugin load: hooks (HookCall); false if one failed
bool Install()
{
    LoadSettings();
    bool a = mv::HookVtable(0x0108AD74, 0x0089d6f0, (void*)&DamageHook, &g_damageNext);
    bool b = HookCall(0x009AD2F6, 0x008d1960, (void*)&ExplosionShakeHook, &g_explNext);
    bool c = HookCall(0x0094BE00, 0x00a59c60, (void*)&RootUpdateHook, &g_rootUpdateNext);
    bool d = HookCall(0x0094BCDC, 0x008d1b30, (void*)&UpdateCameraShakeHook, &g_shakeNext);
    g_curve.Build();
    Log("camera: hit shake %s, explosion shake %s, weapon sway %s (hooks %d%d%d%d)", CS.hitShake ? "on" : "off",
        CS.explosionShake ? "on" : "off", CS.sway ? "on" : "off", a, b, c, d);
    return a && b && c && d;
}

// once a frame, main thread, in the world: the test turns
void Frame(void* p)
{
    if (p)
        cover::Frame(p);
    if (!p || g_turnEnd <= 0)
        return;
    static double last = 0;
    double now = NowMs();
    float dt = last > 0 ? (float)((now - last) / 1000.0) : 0.f;
    last = now;
    if (now >= g_turnEnd)
    {
        g_turnEnd = 0;
        last = 0;
        return;
    }
    if (dt <= 0.f || dt > 0.1f)
        return;
    Rot(p)[2] += g_turnYaw * dt * 0.017453293f;
    Rot(p)[0] -= g_turnPitch * dt * 0.017453293f;
}

// every input poll, after the game's (PollHook)
void OnPoll(void* input)
{
    ReadAtPoll();
#ifdef NC_TESTBUS
    if (g_fpclipAtPoll)
        g_fpclipAtPoll();  // fpclip.h
#endif
    cover::OnPoll(input);
}

#ifdef NC_TESTBUS
// test bus: "nc cam ..." (t[0] == "nc"); 1 if handled
//   nc cam on|off                       the whole camera feature
//   nc cam sway|lag|hit|expl|sprint on|off     one part (lag: the old name of sway; sprint: the sprint pose)
//   nc cam sprintpose on|off|auto       hold the sprint pose on or off whatever the movement (auto: follow it)
//   nc cam lean YAW PITCH ROLL X Y Z | off   hold the gun's lean at these (deg, units) to check the axes
//   nc cam shake STRENGTH [SECONDS]     F4's ShakeCamera at the player (as a stagger does: 0.9 0.35)
//   nc cam turn YAW_DPS PITCH_DPS MS    turn the view at a steady rate (positive: right, up) for MS ms
//   nc cam rec on FILE | off            a row a frame (Record)
//   nc cam set KEY VALUE                leanScale sprintScale f4Curve weaponStagger fov1st shoulderY (100: off) handPivot (0: test) throwHide (0: the throw shows the outfit's arms)
//   nc cam geo | hide NAME 1|0          the first-person meshes; app-cull one by name (a test)
//   nc cam nodes [MINZ]                 the first-person objects above MINZ (default -6) in the camera's frame
//   nc cam frame                        the gun and hands on screen: camera frame and the first-person pass's
//                                       normalised screen position (-1..1 edge to edge, y + up)
int Verb(const std::vector<std::string>& t)
{
    if (t[1] != "cam")
        return 0;
    if (t.size() >= 3 && t[2] == "cover")
        return cover::Verb(t);
    if (t.size() >= 3 && (t[2] == "on" || t[2] == "off"))
        CS.enabled = t[2] == "on";
    else if (t.size() >= 4 && (t[2] == "sway" || t[2] == "lag"))
        CS.sway = t[3] == "on";
    else if (t.size() >= 4 && t[2] == "lean")
    {
        g_leanForce = t.size() >= 9;
        for (int i = 0; i < 6; ++i)
            g_lean[i] = g_leanForce ? (float)atof(t[3 + i].c_str()) : 0.f;
    }
    else if (t.size() >= 3 && (t[2] == "geo" || t[2] == "hide"))
    {
        // geo: the first-person tree's leaves (the meshes: name, flags, parent); hide NAME 1|0: set or clear the
        // app-cull flag (+0x30 bit 0) of every object named NAME (a test, to find what shows)
        bool hide = t[2] == "hide" && t.size() >= 5;
        int n = 0;
        std::vector<std::pair<void*, void*>> st{{FirstPersonRoot(Player()), nullptr}};
        while (!st.empty())
        {
            void* o = st.back().first;
            void* par = st.back().second;
            st.pop_back();
            if (!o)
                continue;
            const char* nm = *(const char**)((char*)o + 0x08);
            UInt32& fl = *(UInt32*)((char*)o + 0x30);
            void* node = AsNode(o);
            if (hide && nm && !_stricmp(nm, t[3].c_str()))
            {
                fl = t[4] == "1" ? (fl | 1u) : (fl & ~1u);
                ++n;
            }
            if (!hide && !node && n < 80)
            {
                const char* pn = par ? *(const char**)((char*)par + 0x08) : nullptr;
                modlab::Out("geo %-34s flags %08X under %s", nm ? nm : "?", fl, pn ? pn : "?");
                ++n;
            }
            if (node)
            {
                void** kids = *(void***)((char*)node + 0xA0);
                UInt16 count = *(UInt16*)((char*)node + 0xA6);
                for (UInt16 i = 0; kids && i < count; ++i)
                    st.push_back({kids[i], o});
            }
        }
        if (hide)
            modlab::Out("hide %s %s: %d objects", t[3].c_str(), t[4].c_str(), n);
        return 1;
    }
    else if (t.size() >= 3 && t[2] == "nodes")
    {
        // every named object under the first-person root above MINZ units (default -6) in the camera's frame, highest
        // first: what the pose lifts toward the top of the view
        float minz = t.size() >= 4 ? (float)atof(t[3].c_str()) : -6.f;
        struct Row { float c[3]; const char* n; };
        std::vector<Row> rows;
        std::vector<std::pair<void*, int>> st{{FirstPersonRoot(Player()), 0}};
        while (!st.empty())
        {
            void* o = st.back().first;
            int d = st.back().second;
            st.pop_back();
            if (!o || d > 40)
                continue;
            const char* n = *(const char**)((char*)o + 0x08);
            Row r;
            if (InCamFrame(o, r.c) && r.c[2] > minz)
            {
                r.n = n ? n : "?";
                rows.push_back(r);
            }
            if (void* node = AsNode(o))
            {
                void** kids = *(void***)((char*)node + 0xA0);
                UInt16 count = *(UInt16*)((char*)node + 0xA6);
                for (UInt16 i = 0; kids && i < count; ++i)
                    st.push_back({kids[i], d + 1});
            }
        }
        std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.c[2] > b.c[2]; });
        float hw, hh;
        FirstPersonFrustum(Player(), hw, hh);
        for (size_t i = 0; i < rows.size() && i < 40; ++i)
            modlab::Out("node %-28s (%6.1f, %6.1f, %6.1f)  top-edge margin %6.1f", rows[i].n, rows[i].c[0], rows[i].c[1],
                        rows[i].c[2], rows[i].c[1] * hh - rows[i].c[2]);
        return 1;
    }
    else if (t.size() >= 3 && t[2] == "frame")
    {
        void* p = Player();
        float hw, hh;
        FirstPersonFrustum(p, hw, hh);
        modlab::Out("frame: first-person FOV %.2f (setting %.2f), world %.2f; first-person half-tangents %.4f x %.4f "
                    "(%.1f x %.1f deg)", p ? *(float*)((char*)p + 0x674) : 0.f, *(float*)(kFov1stSetting + 4),
                    p ? *(float*)((char*)p + 0x670) : 0.f, hw, hh, 2.f * atanf(hw) * kRad2DegF, 2.f * atanf(hh) * kRad2DegF);
        const char* names[3] = {"Weapon", "R Hand", "L Hand"};
        void* nodes[3] = {g_nodes.weapon, g_nodes.rhand, g_nodes.lhand};
        for (int i = 0; i < 3; ++i)
        {
            float c[3];
            if (!InCamFrame(nodes[i], c) || c[1] <= 0.f || hw <= 0.f)
            {
                modlab::Out("frame: %s missing", names[i]);
                continue;
            }
            float sx = c[0] / c[1] / hw, sy = c[2] / c[1] / hh;
            modlab::Out("frame: %-6s (%.1f, %.1f, %.1f) screen %.3f %.3f%s", names[i], c[0], c[1], c[2], sx, sy,
                        fabsf(sx) <= 1.f && fabsf(sy) <= 1.f ? "" : " OFF SCREEN");
        }
        return 1;
    }
    else if (t.size() >= 4 && t[2] == "sprint")
        CS.sprintPose = t[3] == "on";
    else if (t.size() >= 4 && t[2] == "sprintpose")
        g_sprForce = t[3] == "on" ? 1 : t[3] == "off" ? 0 : -1;
    else if (t.size() >= 4 && t[2] == "hit")
        CS.hitShake = t[3] == "on";
    else if (t.size() >= 4 && t[2] == "expl")
        CS.explosionShake = t[3] == "on";
    else if (t.size() >= 4 && t[2] == "shake")
    {
        void* p = Player();
        if (p)
            ShakeCamera((float)atof(t[3].c_str()), Pos(p), t.size() > 4 ? (float)atof(t[4].c_str()) : 0.f, 1.f);
    }
    else if (t.size() >= 6 && t[2] == "turn")
    {
        g_turnYaw = (float)atof(t[3].c_str());
        g_turnPitch = (float)atof(t[4].c_str());
        g_turnEnd = NowMs() + atof(t[5].c_str());
    }
    else if (t.size() >= 4 && t[2] == "rec")
    {
        if (g_rec)
            fclose(g_rec);
        g_rec = nullptr;
        if (t[3] == "on" && t.size() >= 5)
        {
            g_rec = fopen((g_dir + t[4]).c_str(), "w");
            if (g_rec)
                RecHeader();
        }
    }
    else if (t.size() >= 4 && t[2] == "dumpproc")
    {
        // test: the player's process (Actor +0x68), 0x800 bytes, to a file (finding the reload state, 12 Dec)
        void* p = Player();
        void* proc = p ? *(void**)((char*)p + 0x68) : nullptr;
        FILE* f = proc ? fopen(t[3].c_str(), "wb") : nullptr;
        if (f)
        {
            fwrite(proc, 1, 0x800, f);
            fclose(f);
        }
        modlab::Out("dumpproc %s", f ? "ok" : "failed");
    }
    else if (t.size() >= 5 && t[2] == "set")
    {
        float v = (float)atof(t[4].c_str());
        if (t[3] == "leanScale")
            CS.leanScale = v;
        else if (t[3] == "shoulderY")
            CS.shoulderY = v;
        else if (t[3] == "handPivot")
            g_handFix = v != 0.f;
        else if (t[3] == "bodyBehind")
            CS.bodyBehind = v != 0.f;
        else if (t[3] == "shoulderNeck")
            g_shNeck = v != 0.f;
        else if (t[3] == "sprintScale")
            CS.sprintScale = v;
        else if (t[3] == "sightsGameFov")
            CS.fov1stSightsGame = v != 0.f;
        else if (t[3] == "reloadGameFov")
            CS.fov1stReloadGame = v != 0.f;
        else if (t[3] == "reloadAction")
            g_reloadAction = (int)v;
        else if (t[3] == "throwHide")
            g_throwHideOn = v != 0.f;
        else if (t[3] == "locktrans")
            g_lockTranslate = v != 0.f, g_baseTLocked = false;
        else if (t[3] == "baseTol")
            g_baseTol = v;
        else if (t[3] == "fov1st")
        {
            CS.fov1st = v;
            ApplyFov1st();
        }
        else if (t[3] == "f4Curve")
            CS.f4Curve = v != 0.f;
        else if (t[3] == "weaponStagger")
            CS.weaponStagger = (int)v;
    }
    modlab::Out("cam %s (hit shake %s, explosion %s, sway %s): nif %p, shake %.4f for %.3f s, fade setting %.3f, hits %u, "
                "staggers %u (last %d), shakes %u (last %.3f for %.2f s), lean %.2f/%.2f/%.2f deg %.2f/%.2f/%.2f%s, "
                "sprint pose %s w %.2f (%.1f/%.1f/%.1f deg %.1f/%.1f/%.1f), nodes %p/%p/%p, rec %s",
                CS.enabled ? "on" : "off", CS.hitShake ? "on" : "off", CS.explosionShake ? "on" : "off",
                CS.sway ? "on" : "off", ShakeNif(), ShakeStrength(), ShakeTime(), *(float*)(kFadeTimeSetting + 4), g_hits,
                g_staggers, g_lastStagger, g_shakes, g_lastShake, g_lastShakeS, g_lean[0], g_lean[1], g_lean[2],
                g_lean[3], g_lean[4], g_lean[5], g_leanForce ? " (held)" : "",
                g_sprForce < 0 ? (CS.sprintPose ? "on" : "off") : g_sprForce ? "held on" : "held off", g_sprW, g_spr[0],
                g_spr[1], g_spr[2], g_spr[3], g_spr[4], g_spr[5], g_nodes.rotate, g_nodes.weapon,
                g_nodes.cam1st, g_rec ? "on" : "off");
    return 1;
}
// test bus values ("get player PROP"): camshake, camshaket, leanyaw, leanpitch, leanroll, sprintw, sprintpitch,
// sprinting, wpnx/y/z, camx/y/z, level
bool Value(void* actor, const std::string& prop, float& v)
{
    if (cover::Value(prop, v) || fpp::Value(prop, v))
        return true;
    if (prop == "camshake")
        v = ShakeStrength();
    else if (prop == "camshaket")
        v = ShakeTime();
    else if (prop == "leanyaw")
        v = g_lean[0];
    else if (prop == "leanpitch")
        v = g_lean[1];
    else if (prop == "leanroll")
        v = g_lean[2];
    else if (prop == "sprintw")
        v = g_sprW;
    else if (prop == "shoulderback")
        v = g_shBack;
    else if (prop == "bodyback")
        v = g_guard.back;
    else if (prop == "armturnl" || prop == "armturnr")
        v = g_guard.turn[prop == "armturnr"];
    else if (prop == "weapontype")
        v = (float)g_camWt;
    else if (prop == "sprintpitch")
        v = g_spr[1];
    else if (prop == "sprinting")
        v = mv_Sprinting() ? 1.f : 0.f;
    else if (prop == "gaitpitch")
        v = g_gait[0];
    else if (prop == "gaitspeed")
        v = g_speed;
    else if (prop == "level")
        v = actor ? (float)Level(actor) : 0.f;
    else if (prop.size() == 4 && (prop.compare(0, 3, "wpn") == 0 || prop.compare(0, 3, "cam") == 0) && Player())
    {
        float w[3], c[3];
        CamFrameOffsets(Player(), w, c);
        int i = prop[3] - 'x';
        if (i < 0 || i > 2)
            return false;
        v = prop[0] == 'w' ? w[i] : c[i];
    }
    else
        return false;
    return true;
}
#endif
}  // namespace cam
