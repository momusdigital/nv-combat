// NV Combat: Fallout 4's sneak (crouch) stance for the player in first person (the stance session, 10 Dec; notes and
// takes in move/STANCE.md). Included by movement.h inside namespace mv, just before its SetTranslateHook, which calls
// st::Apply on the camera root's translate each frame (after the landing and before the bob is added). [Movement]
// bStance in NVCombat.ini; the test bus's `nc stance [on|off]` (in shot.h's Verb) switches it and prints the counts.
//
// Hook sites taken here: none (movement.h's SetTranslateHook at 0x0094bdc2 calls in).
//
// Measured, the camera root against the player's feet (move/stance_stats.py):
// - Fallout 4 (f4move3, its sneak part): the eye drops 40.0 units (120.49 -> 80.49) over 15 frames (0.25 s) on a
//   smoothstep (3t^2 - 2t^3: every frame within 0.3 units of it), and rises the same way. Its Sneak key handler
//   (SneakHandler::HandleEvent 0x140f4a130, decompiled) only calls PlayerControls::DoAction(Sneak): the ease is the
//   behaviour graph's transition, data rather than code, so it's measured here: APPROX(f4-crouch-ease).
// - New Vegas: the same 40 units (118 -> 78), but over 12 frames (0.2 s) on its own curve (slow start, then straight,
//   then a sudden stop), starting 2 frames after the key's press.
// - Sneak-walking, Fallout 4's eye rides 0-0.62 units over its crouched rest, a rectified sine: a sharp dip at each
//   step, 3 steps a second; the camera sways 0.38 units to the stepping side and rolls 0.1 deg, once per two steps.
//   APPROX(f4-sneak-bob): from the camera's track, the walk animation's own (Part 2's ground).
//
// What this does, in first person only:
// - The crouch and the stand: when the player's sneak state changes, the eye follows F4's smoothstep from where it is
//   to New Vegas's own stance height (the same 40-unit drop as F4) over 0.25 s, starting kStartDelay after the change.
//   Only the difference to New Vegas's own eye is added, and it fades out over 0.1 s once the ease is done (New Vegas
//   is there by then), so jumps, landings and steps keep New Vegas's (and P4's) height.
// - Sneak-walking: the run bob that movement.h adds (scaled down by speed) gives way to F4's sneak bob, by the crouch's
//   own weight, so the two cross over with the crouch; New Vegas's own crouched bob (0.39 units at 2 Hz) is held flat
//   (on the ground, past any landing).

namespace st
{
struct StanceSettings
{
    bool enabled = true;
    float easeTime = 0.25f;  // F4: 15 frames at 60 fps
    // the start of the ease after the frame the sneak state changes. APPROX(f4-crouch-start): New Vegas starts its own
    // 1 frame after the change (2 after the press). With 0 the ease starts 0.7-1.2 frames after the press, F4's
    // 0.6-1.0 (take f4st2, move/STANCE.md)
    float startDelay = 0.f;
    // F4's sneak bob (f4move3, sneak-walking at 189-214 units/s)
    bool bob = true;
    float bobZ = 0.62f;       // the rectified sine's height
    float bobStepHz = 3.f;    // steps a second (dips)
    float swaySide = 0.38f;   // units to the stepping side, once per two steps
    float rollDeg = 0.10f;    // the same, in degrees of roll
    float sneakRef = 189.f;   // F4's sneak speed: full bob at it, less below
} SS;

bool g_loaded = false;
void LoadSettings()
{
    g_loaded = true;
    SS.enabled = IniBool("Movement", "bEnabled", true) && IniBool("Movement", "bStance", true);
}

// the state
bool g_prevSneak = false;
bool g_haveState = false;
double g_changeMs = -1e9;       // when the sneak state last changed
float g_from = 0.f;             // the eye (over the feet) when the ease began
float g_shown = 0.f;            // the eye shown last frame
float g_restStand = 118.f, g_restCrouch = 78.f;  // New Vegas's own rest heights, learned (defaults: measured)
double g_lastApplyMs = 0;
float g_crouchW = 0.f;          // 0 standing .. 1 crouched, F4's ease (the bob's crossover)
float g_bobPhase = 0.f, g_bobK = 0.f;
UInt32 g_crouches = 0, g_stands = 0;

inline float Smooth(float t) { return t <= 0.f ? 0.f : t >= 1.f ? 1.f : t * t * (3.f - 2.f * t); }

// the camera root's translate for this frame (world; in and out, movement.h's bob already added); bobZ/rollRad:
// movement.h's bob for this frame, which the sneak bob takes over from as the crouch goes in
void Apply(float* q, float& bobZ, float& rollRad)
{
    if (!g_loaded)
        LoadSettings();
    void* p = Player();
    double now = NowMs();
    float dt = g_lastApplyMs > 0 ? (float)((now - g_lastApplyMs) / 1000.0) : 0.f;
    g_lastApplyMs = now;
    if (dt <= 0.f || dt > 0.1f)
        dt = 0.f;
    if (!p)
        return;
    bool first = *(UInt8*)((char*)p + 0x64C) == 0;
    bool sneak = Sneaking(p);
    float feet = Pos(p)[2];
    float nvEye = q[2] - bobZ - feet;
    if (!g_haveState)
    {
        g_haveState = true;
        g_prevSneak = sneak;
        g_shown = nvEye;
    }
    if (sneak != g_prevSneak)
    {
        g_prevSneak = sneak;
        g_changeMs = now;
        g_from = g_shown;
        ++(sneak ? g_crouches : g_stands);
    }
    float t = (float)((now - g_changeMs) / 1000.0) - SS.startDelay;
    float target = sneak ? g_restCrouch : g_restStand;
    float speed = now - g_lastMoveMs < 100.0 ? Len2(g_vel[0], g_vel[1]) / (MS.speeds ? Pace() : 1.f) : 0.f;
    // New Vegas's own rest heights, once its eye has been still a while after a change (standing still, on the ground,
    // past any landing)
    if (t > 0.6f && speed < 1.f && !g_airborne && now - g_landMs > 1000.0 && fabsf(nvEye - target) < 6.f)
        (sneak ? g_restCrouch : g_restStand) += (nvEye - target) * (dt * 4.f > 1.f ? 1.f : dt * 4.f);
    // another body or camera mod's height, further off than that: taken once the eye has stood still at it for a second, not sitting
    static float still = 0.f;
    static double since = 0;
    if (fabsf(nvEye - still) > 0.5f || !first || speed >= 1.f || g_airborne || t < 1.f)
        still = nvEye, since = now;
    void* proc = *(void**)((char*)p + 0x68);
    if (now - since > 1000.0 && fabsf(nvEye - target) >= 6.f && nvEye > 20.f && proc && ((UInt32(__thiscall*)(void*))(*(UInt32**)proc)[0x12F])(proc) == 0)
    {
        // the other one with it, until it is seen for itself: a taller body is taller crouched too
        float &seen = sneak ? g_restCrouch : g_restStand, &other = sneak ? g_restStand : g_restCrouch;
        other *= nvEye / seen;
        seen = nvEye;
        since = now;
    }
    float s = Smooth(t / SS.easeTime);
    g_crouchW = sneak ? s + (1.f - s) * (g_from - g_restStand) / (g_restCrouch - g_restStand)
                      : (1.f - s) * (g_from - g_restStand) / (g_restCrouch - g_restStand);
    g_crouchW = g_crouchW < 0.f ? 0.f : g_crouchW > 1.f ? 1.f : g_crouchW;
    // crouched on the ground (past any landing), New Vegas's own eye is held at its crouched rest: its 2 Hz bob
    // (0.39 units) gives way to F4's step bob below
    bool flat = SS.enabled && SS.bob && first && sneak && !g_airborne && now - g_landMs > 900.0;
    float base = flat ? g_restCrouch : nvEye;
    float eye = base;
    if (SS.enabled && first && t < SS.easeTime + 0.1f)
    {
        float f4Eye = t < 0.f ? g_from : g_from + (target - g_from) * s;
        float w = t < SS.easeTime ? 1.f : 1.f - (t - SS.easeTime) / 0.1f;  // hand back to New Vegas
        eye = base + (f4Eye - base) * w;
    }
    g_shown = eye;

    // the sneak bob, crossing over from movement.h's by the crouch's weight
    float k = (!SS.enabled || !SS.bob || !first || g_airborne || !sneak || fpp::ViewOn()) ? 0.f
            : (speed / SS.sneakRef > 1.f ? 1.f : speed / SS.sneakRef);
    g_bobK += (k - g_bobK) * (dt * 6.f > 1.f ? 1.f : dt * 6.f);  // F4 settles in about 0.4 s after a stop
    g_bobPhase += 3.14159265f * SS.bobStepHz * dt;               // half a turn per step
    if (g_bobPhase > 6.2831853f)
        g_bobPhase -= 6.2831853f;
    float w = SS.enabled && SS.bob ? g_crouchW : 0.f;
    if (w > 0.f)
    {
        float sn = sinf(g_bobPhase);
        float z = g_bobK * SS.bobZ * fabsf(sn);
        float side = g_bobK * SS.swaySide * sn;
        float roll = g_bobK * SS.rollDeg * 0.017453293f * sn;
        bobZ = bobZ * (1.f - w) + z * w;
        rollRad = rollRad * (1.f - w) + roll * w;
        // sideways: the player's right, from its heading (+Y forward, +X right)
        float h = *(float*)((char*)p + 0x2C);
        q[0] += side * w * cosf(h);
        q[1] -= side * w * sinf(h);
    }
    q[2] = feet + eye + bobZ;
    if (g_probe)
        fprintf(g_probe, "stance\t%u\t%.1f\t%d\t%d\t%.3f\t%.3f\t%.3f\t%.3f\t%.2f\t%.3f\n", g_frame + 1, now, sneak ? 1 : 0,
                first ? 1 : 0, nvEye, eye, bobZ, g_crouchW, speed, t);
}
}  // namespace st
