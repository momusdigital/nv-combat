// scope.h: Fallout 4's scope sway and hold breath in New Vegas (10 Dec). Included by shot.h inside
// namespace shot; shot::OnPoll and shot::Frame call it (no core wiring). Write-up: move/SCOPE.md.
//
// Fallout 4 (1.10.163, decompiled):
// - PlayerCharacter::UpdateAnimation (0x140ea5ab0): while the gun is sighted (fire or reload sighted) the behaviour
//   graph gets the wobble, CombatFormulas::CalculateAimModelWobble (0x140661430), when the scope has an overlay (0
//   otherwise), and a wobble speed that falls toward 0 while the player steadies the weapon and rises back toward 1
//   when not, both at fAimStabilityHoldBreathSpeed (1.33) a second. In the graph they are the weight and the playback speed
//   of WPNIdleSightedWobble, an added clip of 11.667 s, one for every gun: it turns the view (Camera bone) and the body
//   under the arms alike. It is played from the player's own Fallout 4 (fppose.h Wobble); without the converter's table,
//   from 16 harmonics of it. (Until 25 Dec a fit of F4's camera: yaw mirrored and pitch a third small, for F4's matrices
//   had been read by columns; the clip against that take: correlation 0.999 and 0.993.)
//     - the weight 0 a healthy player should have with an unscoped gun's stability is 0.13 in a scope: the scope's mod takes
//       the aim model's base stability to 0.87 (data/f4_weapons.tsv);
//     - the loop starts as the gun comes up into the sights, so it has run for the transition's time when the scope opens.
// - CalculateAimModelWobble: 1 - the weapon's aim model base stability x the
//   actor's AimStability, x fAimStabilityCrouchedScopeMult (Fallout4.esm 1.05) for the player sneaking, through perk
//   entry 0x66; clamped to 0..1. The AimStability actor value: its base (the player's is 1.0: F4's console) +
//   fAimStabilityCrippledArmPenalty (-0.2) per crippled arm, clamped to 0..1 (CalculateActorAimStability 0x140661380).
// - The crippled arms' own sway (CalculateAimCrippleWobble 0x140661530) is the weight of the same clip over the whole gun
//   graph (GunCombatRootCrippledBlend, fCrippledWobbleWeight), at the hip too: fppose.h plays it on the view and the gun,
//   and shots follow the view (fpanim.h ShotWithView).
// - ScopeMenu::AdvanceMovie (0x140bb76f0): while steadying, AP drains by CalcScopeSteadyActionPointDrain (0x140661be0):
//   fScopeSteadyAPDrainPerSec (10) x perk entry 0x8e (1 without perks) x the frame's time (measured: 80 -> 59.8 in
//   2.0 s; 80 AP lasts 8.0 s; no regeneration while steadying); at 0 AP the player breathes out (Actor::HeavyBreath,
//   which also sounds when steadying starts and ends) and stops steadying, the key still held; steadying again needs a
//   new press. No AP comes back for fDamagedAPRegenDelay (1 s, the exe's; not in Fallout4.esm) after the last drain:
//   Actor::HandleActorValueModified (0x140df7350) raises the AP regen delay to it on any AP damage, the drain's included
//   (so none comes back while steadying either). fOutOfBreathActionPointsRegenDelay (2 s) is sprinting's alone.
// - The Steady button (ScopeMenu::HandleEvent 0x140bb77b0): its press (fHeldDownSecs 0) breathes in (Actor::HeavyBreath
//   0x140d94090, dialogue subtype 0x6a) and sets steadying, whatever the AP (with none, the next AdvanceMovie breathes
//   out and stops it); any other event (let go, or held) breathes out (0x6b) if steadying and clears it. So a key held
//   into the scope, or held on past the breath, never steadies. HeavyBreath plays the subtype as the actor's voice
//   (sets actor flag 0x1000000, then the say call, kind 7): breath sounds New Vegas doesn't have.
//   APPROX(f4-scope-breath-sound): the events are F4's (probe `breath` rows), no sound
// - The control: "Steady", Left Alt (Fallout4.exe's ControlMap: `Steady 0xa4`; the gamepad's left stick click).
//   Left Alt is also F4's Melee, out of the scope: melee.h has it in New Vegas, so while scoped this file takes the key
//   first (shot::OnPoll runs before melee::OnPoll) and melee never sees it.
//
// New Vegas has a scope sway of its own (0x00962de0: the ScopeWobble.nif animation sampled each frame, x the actor's
// wobble from the Guns skill, x fGunWobbleMultScope, added to the player's pitch and heading through 0x00931e50 and
// 0x00931d30). While this is on, fGunWobbleMultScope (setting 0x011CF718) is 0, so the two don't stack; off puts New
// Vegas's value back. This one turns the player the same way, so the shot goes where the scope points, as in both games.
//
// [Scope] bEnabled (default 1), iSteadyKey (DirectInput, 56 Left Alt), and F4's numbers below.

namespace sc
{

struct ScopeSettings
{
    bool enabled = true;
    int key = 0x38;              // DIK_LMENU: F4's Steady
    float drainPerSec = 10.f;    // fScopeSteadyAPDrainPerSec
    float breathSpeed = 1.33f;   // fAimStabilityHoldBreathSpeed: the wobble speed's change a second
    float regenDelay = 1.f;      // fDamagedAPRegenDelay (Actor::HandleActorValueModified on the drain's AP damage)
    float crouchMult = 1.05f;    // fAimStabilityCrouchedScopeMult (Fallout4.esm)
    float armPenalty = -0.2f;    // fAimStabilityCrippledArmPenalty
    float stability = 1.f;       // the player's AimStability (F4's player: 1.0)
    float size = 1.f;            // the whole sway x this (1 = F4's)
    bool crippleWobble = true;   // F4's crippled-arm aim wobble (CalculateAimCrippleWobble)
} SC;

// the wobble clip as harmonics of its 11.667 s (sin, cos), degrees of view (yaw right, pitch up), and its mean: within 0.04 and
// 0.07 degrees rms of it. For a player without the converter's NVCombatFPPose.tsv
const float kLoopSec = 11.6667f, kYawMean = 0.0115f, kPitchMean = -0.6264f;
const float kYaw[16][2] = {
    {-0.2670f, -0.2897f}, {-0.0478f, -0.3293f}, {0.4743f, -0.5823f}, {-0.4235f, -0.8202f},
    {-0.1715f, 0.0331f}, {-0.5863f, 0.7559f}, {0.3495f, 0.6070f}, {-0.1469f, 0.1748f},
    {-0.3487f, 0.2024f}, {0.0059f, 0.0307f}, {-0.0601f, -0.0290f}, {-0.0101f, 0.0967f},
    {-0.0178f, 0.0490f}, {-0.0002f, 0.1010f}, {0.0627f, 0.0386f}, {0.0518f, -0.0243f}};
const float kPitch[16][2] = {
    {-0.1188f, -0.3539f}, {0.0354f, -0.7997f}, {0.5914f, 0.2686f}, {0.1465f, -0.0598f},
    {0.9942f, 0.2089f}, {0.1505f, 0.3407f}, {0.8523f, -0.2374f}, {-0.6645f, 0.3787f},
    {-0.3603f, 0.7586f}, {0.1717f, 0.2188f}, {0.1264f, -0.1733f}, {-0.0334f, 0.0048f},
    {-0.1291f, -0.0169f}, {0.0524f, 0.1198f}, {0.0383f, -0.0873f}, {-0.0162f, -0.0362f}};

const UInt32 kNVScopeWobbleMult = 0x011CF718;  // Setting fGunWobbleMultScope; its float at +4
life::Lent g_nvWobble;                          // New Vegas's own value, kept while ours is on
bool g_loaded = false;
bool g_keyDown = false;    // the Steady key, read this poll (before melee.h)
bool g_keyTaken = false;   // the key went down in the scope: it stays ours until it comes up
bool g_rawDown = false;    // the key as the last poll read it
bool g_pressed = false, g_released = false;  // F4's Steady button events since the last frame
bool g_steadying = false;
float g_speed = 1.f;       // F4's wobble speed (1 swaying .. 0 steady)
float g_animT = 0.f;       // the loop's time
float g_lastYaw = 0.f, g_lastPitch = 0.f;  // the offset put in (deg)
bool g_inScope = false;
float g_cripT = 0.f;  // the crippled arms' own loop
float g_ironT = 0.f, g_ironYaw = 0.f, g_ironPitch = 0.f;  // the iron sights' cripple wobble
float g_lastAP = -1.f;
double g_lastDrainMs = -1e9;
double g_lastFrameMs = -1;
UInt32 g_breaths = 0, g_steadies = 0, g_breathsIn = 0, g_breathsOut = 0;

void LoadSettings()
{
    g_loaded = true;
    SC.enabled = IniBool("Scope", "bEnabled", true);
    SC.key = (int)strtol(IniStr("Scope", "iSteadyKey", "56").c_str(), nullptr, 0);
    SC.drainPerSec = (float)atof(IniStr("Scope", "fAPDrainPerSec", "10").c_str());
    SC.stability = (float)atof(IniStr("Scope", "fAimStability", "1.0").c_str());
    SC.size = (float)atof(IniStr("Scope", "fSwayScale", "1.0").c_str());
    SC.crippleWobble = IniBool("Scope", "bCrippleWobble", true);
}

// New Vegas's own scope wobble off while ours is on, back when it's off
void ApplyNVWobble()
{
    float& v = *(float*)(kNVScopeWobbleMult + 4);
    if (SC.enabled)
        g_nvWobble.Write(&v, 0.f);
    else
        g_nvWobble.Back(&v);
}

// F4's CalculateAimModelWobble for the player: BASE, the weapon's aim model's base stability with its scope
float Wobble(void* p)
{
    void* e = EquippedWeaponEntry(p);
    void* weap = e ? *(void**)((char*)e + 8) : nullptr;
    auto it = weap ? g_sightsTable.find(FormID(weap)) : g_sightsTable.end();
    const float base = it != g_sightsTable.end() ? it->second.scopeStability : 0.87f;
    float stab = SC.stability + float(CrippledArms(p)) * SC.armPenalty;  // CalculateActorAimStability
    stab = std::min(1.f, std::max(0.f, stab));
    if (Sneaking(p))
        stab *= SC.crouchMult;
    float w = 1.f - base * stab;
    return std::min(1.f, std::max(0.f, w));
}

// F4's CombatFormulas::CalculateAimCrippleWobble (0x140661530, disassembled): crippled arms (the body parts on
// left / rightAttackCondition at or below 0) 1: fAimCrippleWobbleSingleLimb 0.5, 2: fAimCrippleWobbleMultipleLimbs
// 1.0; x fAimCrippleWobbleScopeMult 0.1 with a scope, fAimCrippleWobbleIronSightMult 0.1 in iron sights,
// fAimCrippleWobbleHipMult 1.0 otherwise. [Scope] bCrippleWobble=0 turns it off.
float CrippleWobble(void* p, bool sights)
{
    unsigned n = SC.crippleWobble ? CrippledArms(p) : 0;
    return (n > 1 ? 1.0f : n == 1 ? 0.5f : 0.f) * (sights ? 0.1f : 1.f);
}

// the wobble clip's turn of the view T seconds in, at weight 1, degrees (yaw right, pitch up)
void Sway(float t, float& yaw, float& pitch)
{
    if (fpp::Wobble(t, yaw, pitch))
        return;
    yaw = kYawMean, pitch = kPitchMean;
    for (int k = 0; k < 16; ++k)
    {
        float a = 6.2831853f * t / kLoopSec * (k + 1), s = sinf(a), c = cosf(a);
        yaw += kYaw[k][0] * s + kYaw[k][1] * c, pitch += kPitch[k][0] * s + kPitch[k][1] * c;
    }
}

// New Vegas's own scope test (0x00962de0, its scope wobble): in sights with a weapon that has a scope (flag 0x4, unless
// the scope comes from a mod not fitted; or a mod with effect 14), as SightsAfterZoom tells them apart; and the zoom
// done (F4's curve at its end, or New Vegas's "zoom reached" for a weapon without one): F4's sway starts with its
// ScopeMenu, the overlay, once the zoom is in. First person, out of VATS.
bool Scoped(void* p)
{
    if (!p || *(UInt8*)((char*)p + 0x64C) || *(UInt32*)(0x011F2250 + 8) != 0 || !IronSights(p))
        return false;
    void* entry = EquippedWeaponEntry(p);
    void* weap = entry ? *(void**)((char*)entry + 8) : nullptr;
    if (!weap)
        return false;
    float zoom = 0.f;
    bool modZoom = ((bool(__thiscall*)(void*, UInt32, float*))0x004bd8d0)(entry, 14, &zoom);
    bool hasScope = (*(UInt8*)((char*)weap + 0x100) & 0x4) != 0;
    bool scopeFromMod = (*(UInt32*)((char*)weap + 0x12C) & 0x2000) != 0;
    if (!((hasScope && (!scopeFromMod || modZoom)) || modZoom))
        return false;
    return g_sightsOn ? g_sightsU >= 1.f : *(UInt8*)0x011a3b31 != 0;
}

// the crippled arms' sway for the pose clips to play on the view and the gun (fppose.h): everywhere but in a scope
float CrippleView(void* p)
{
    if (!g_loaded || !SC.enabled || !p || *(UInt8*)((char*)p + 0x64C) || *(UInt32*)(0x011F2250 + 8) != 0 || Scoped(p))
        return 0.f;
    return SC.size * CrippleWobble(p, IronSights(p));
}

// every input poll, before melee.h's: the Steady key while scoped is ours
void OnPoll(void* input)
{
    if (!g_loaded)
        LoadSettings();
    g_keyDown = false;
    if (!SC.enabled || !input || SC.key <= 0 || SC.key >= 256)
    {
        g_keyTaken = false;
        return;
    }
    bool down = (KeyStates(input)[SC.key] & 0x80) != 0;
    bool press = down && !g_rawDown;
    g_rawDown = down;
    if (press && life::CanAct() && Scoped(Player()))  // F4's ScopeMenu gets the press only in the scope: a key held into it is melee's
    {
        g_keyTaken = true;
        g_pressed = true;
    }
    if (!down && g_keyTaken)
    {
        g_keyTaken = false;
        g_released = true;
    }
    if (g_keyTaken)
    {
        g_keyDown = true;
        KeyStates(input)[SC.key] = 0;  // melee.h and New Vegas don't see it
    }
}

// Actor::HeavyBreath (0x140d94090) for the player: F4 says the dialogue subtype (0x6a breath in, 0x6b breath out) in
// the player's voice. APPROX(f4-scope-breath-sound): New Vegas has no such sound; the event goes to the probe
void HeavyBreath(UInt32 subtype)
{
    (subtype == 0x6a ? g_breathsIn : g_breathsOut)++;
    if (g_probe)
        fprintf(g_probe, "breath\t%u\t%.1f\t0x%x\n", g_frame + 1, NowMs(), subtype);
}

// pitch (up) and heading (right) changed by degrees, the way New Vegas's own scope wobble does it
void Turn(void* p, float dPitchDeg, float dYawDeg)
{
    const float k = 0.0174532925f;
    if (dPitchDeg != 0.f)
        ((void(__thiscall*)(void*, float))0x00931e50)(p, -dPitchDeg * k);  // New Vegas's pitch is down-positive
    if (dYawDeg != 0.f)
        ((void(__thiscall*)(void*, float))0x00931d30)(p, dYawDeg * k);
}

void Frame(void* p)
{
    if (!g_loaded)
        LoadSettings();
    ApplyNVWobble();
    double now = NowMs();
    float wall = g_lastFrameMs < 0 ? 0.f : float(now - g_lastFrameMs) / 1000.f;
    g_lastFrameMs = now;
    // the game's own seconds this frame (0 paused: menus, the console), as its animation blends read them; it jitters
    // (New Vegas's coarse timer), so the loop steps on the wall clock, as SightsAfterZoom does: the game's time for a
    // hitch the two clocks see apart
    float game = ((float(__thiscall*)(void*))0x0084d030)((void*)0x011f6394);
    if (!p || !(game > 0.f))
        return;
    float dt = (wall <= 0.f || fabsf(wall - game) > 0.03f) ? game : wall;
    if (dt > 0.1f)
        dt = 0.1f;
    bool scoped = SC.enabled && Scoped(p);
    // iron sights: the crippled arms' sway alone, here only when the pose clips don't have the view (CrippleView)
    bool iron = SC.enabled && !scoped && !fpp::ViewOn() && !*(UInt8*)((char*)p + 0x64C) && *(UInt32*)(0x011F2250 + 8) == 0 && IronSights(p);
    float icw = iron ? CrippleWobble(p, true) : 0.f;
    if (icw > 0.f)
    {
        float yaw, pitch;
        Sway(g_ironT += dt, yaw, pitch);
        yaw *= SC.size * icw, pitch *= SC.size * icw;
        Turn(p, pitch - g_ironPitch, yaw - g_ironYaw);
        g_ironYaw = yaw;
        g_ironPitch = pitch;
    }
    else if (g_ironYaw != 0.f || g_ironPitch != 0.f)
    {
        Turn(p, -g_ironPitch, -g_ironYaw);  // out of sights or healed: the aim comes back
        g_ironYaw = g_ironPitch = g_ironT = 0.f;
    }
    if (!scoped)
        g_animT = g_cripT = IronSights(p) ? g_animT + dt : 0.f;  // the sighted state's clip runs from the state's start
    if (!scoped)
    {
        if (g_inScope && (g_lastYaw != 0.f || g_lastPitch != 0.f))
            Turn(p, -g_lastPitch, -g_lastYaw);  // F4's sway is the sighted graph's: the aim comes back with the scope
        g_inScope = g_steadying = false;
        g_pressed = g_released = false;
        g_lastYaw = g_lastPitch = 0.f;
        g_speed = 1.f;
        g_lastAP = -1.f;
        return;
    }
    float ap = mv::AV(p, mv::kAV_ActionPoints);
    // F4 gets back no AP for 1 s after the drain's last AP damage (so none while steadying): what New Vegas restores
    // in that time goes again
    bool noRegen = now - g_lastDrainMs < SC.regenDelay * 1000.0;
    if (noRegen && g_lastAP >= 0.f && ap > g_lastAP)
    {
        mv::ModAV(p, mv::kAV_ActionPoints, -(ap - g_lastAP));
        ap = mv::AV(p, mv::kAV_ActionPoints);
    }
    // ScopeMenu::HandleEvent on the Steady button
    if (g_pressed)
    {
        HeavyBreath(0x6a);
        g_steadying = true;
        ++g_steadies;
    }
    else if (g_released)
    {
        if (g_steadying)
            HeavyBreath(0x6b);
        g_steadying = false;
    }
    g_pressed = g_released = false;
    // ScopeMenu::AdvanceMovie
    if (g_steadying)
    {
        mv::ModAV(p, mv::kAV_ActionPoints, -std::min(SC.drainPerSec * dt, ap));  // CalcScopeSteadyActionPointDrain
        g_lastDrainMs = now;
        ap = mv::AV(p, mv::kAV_ActionPoints);
        if (ap <= 0.f)  // DST_MISC_BREATH_EXIT_BOW_ZOOM_SOUND, SetSteadyingWeapon(false)
        {
            HeavyBreath(0x6b);
            g_steadying = false;
            ++g_breaths;
        }
    }
    g_lastAP = ap;
    // F4's wobble speed (UpdateAnimation)
    g_speed = g_steadying ? std::max(0.f, g_speed - SC.breathSpeed * dt) : std::min(1.f, g_speed + SC.breathSpeed * dt);
    if (!g_inScope)  // the scope opens
    {
        g_inScope = true;
        g_lastYaw = g_lastPitch = 0.f;
    }
    float w = Wobble(p);
    g_animT += dt * g_speed;  // the speed plays the loop slower: at 0 the view stays where it is
    float yaw, pitch, cy, cp, cw = CrippleWobble(p, true);
    Sway(g_animT, yaw, pitch);
    Sway(g_cripT += dt, cy, cp);  // the crippled arms' clip is another generator: steadying doesn't slow it
    yaw = SC.size * (w * yaw + cw * cy), pitch = SC.size * (w * pitch + cw * cp);
    Turn(p, pitch - g_lastPitch, yaw - g_lastYaw);
    g_lastYaw = yaw;
    g_lastPitch = pitch;
    if (g_probe)
    {
        float* r = Rot(p);
        fprintf(g_probe, "scope\t%u\t%.1f\t%.2f\t%d\t%.3f\t%.3f\t%.4f\t%.4f\t%d\t%.4f\t%.4f\t%.4f\t%.4f\n", g_frame + 1, now,
                ap, g_steadying ? 1 : 0, g_speed, w, yaw, pitch, g_keyDown ? 1 : 0, r[0] * kRad2DegF, r[2] * kRad2DegF,
                dt, wall);
    }
}

#ifdef NC_TESTBUS
// nc scope [on|off] [stab S] [size X]: the switch, the player's AimStability (F4's console setav), and the counts
int Verb(const std::vector<std::string>& t)
{
    if (t[1] != "scope")
        return 0;
    if (!g_loaded)
        LoadSettings();
    for (size_t i = 2; i < t.size(); ++i)
    {
        if (t[i] == "on" || t[i] == "off")
            SC.enabled = t[i] == "on";
        else if (t[i] == "stab" && i + 1 < t.size())
            SC.stability = (float)atof(t[++i].c_str());
        else if (t[i] == "size" && i + 1 < t.size())
            SC.size = (float)atof(t[++i].c_str());
    }
    ApplyNVWobble();
    void* p = Player();
    modlab::Out("scope parts: scoped %d (sights curve %d at %.2f, zoom reached %d) third %d vats %u; game seconds %.4f",
                p ? Scoped(p) : 0, g_sightsOn, g_sightsU, *(UInt8*)0x011a3b31, p ? *(UInt8*)((char*)p + 0x64C) : -1, *(UInt32*)(0x011F2250 + 8),
                ((float(__thiscall*)(void*))0x0084d030)((void*)0x011f6394));
    modlab::Out("scope %s: stability %.2f, size %.2f; %u steadies, %u out of breath (breaths in %u, out %u); wobble speed %.2f; New Vegas's "
                "fGunWobbleMultScope %.2f (its own %.2f)",
                SC.enabled ? "on" : "off", SC.stability, SC.size, g_steadies, g_breaths, g_breathsIn, g_breathsOut, g_speed,
                *(float*)(kNVScopeWobbleMult + 4), g_nvWobble.base);
    return 1;
}
#endif
}  // namespace sc
