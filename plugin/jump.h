// jump.h: Fallout 4's jump and landing feel in New Vegas, beyond movement.h's jump height and landing dip
// (11 Dec 2026). Notes and takes: jump/NOTES.md. Included by nvcombat.cpp after thirdperson.h; the core calls
// Frame and Value.
//
// Hook sites taken: none. The landing kick rides on camera.h's weapon lean: Frame sets cam::g_kick, which camera.h's
// LagFrame adds to Bip01 Rotate's turn about the gun.
//
// The landing kick (jump/NOTES.md, F4 take f4jump1): Fallout 4's first-person gun on every landing it measured
// (standing, running, a 250-unit drop, all alike) is 1-3 deg barrel-up as it lands, tips barrel-down 6.4-7.6 deg from
// its rest at 0.25-0.35 s and is back by 0.7 s, dropping ~1.3 units at the low point; in the air it tips barrel-down
// 2-3.7 deg rising and barrel-up falling. New Vegas's own: barrel-up 3 deg and 4.5 units down after a standing jump
// (its JumpLand animation), within 2 deg otherwise. The kick adds the difference, per kind of landing.
// APPROX(f4-land-kick): F4's motion is its first-person jump and landing animations, measured, not read from code;
// here it plays after any 0.3 s or more in the air (F4 played it after every jump and drop taken).
#pragma once

namespace jf
{
struct Settings
{
    bool loaded = false;
    bool landKick = true;  // [Jump] bLandKick
    float kickScale = 1.f; // [Jump] fLandKickScale
} JS;

void LoadSettings()
{
    JS.landKick = IniBool("Jump", "bLandKick", true);
    JS.kickScale = (float)atof(IniStr("Jump", "fLandKickScale", "1.0").c_str());
    JS.loaded = true;
}

// F4's gun against New Vegas's, from the landing (the first frame on the ground) every 0.05 s for 1.1 s: what is
// added to New Vegas's own (pitch deg, + barrel up; height units, + up; in the camera's frame). F4: f4jump1, New
// Vegas without the kick: nvjump2, both against the gun's rest before the take-off, so the tables cancel New Vegas's own
// landing (JumpLand: barrel-up 3 deg and 4.5 units down after a standing jump, little after a running one, nothing
// after a drop). Three landings: a standing jump, a moving jump (fwdjump and airD), a drop (no jump). The first
// 0.15 s of F4's height in the moving landings is the watch's read lag (zeroed). The tails ease to 0 from 0.8 s.
// (jump/kick_tables.py prints them.)
// Stand: F4 pitch +3.2 +2.5 -0.5 -3.7 -5.7 -6.4 -6.3 -5.7 -4.8 -3.7 -2.4 -1.3 -0.4 +0.3 +0.6 +0.7 +0.7 +0.6 +0.5 +0.5 +0.5 +0.2 -0.3
//   NV pitch +1.0 +1.2 +2.1 +2.8 +3.0 +3.0 +3.0 +2.9 +2.8 +2.6 +2.5 +2.3 +2.1 +1.9 +1.6 +1.4 +1.2 +0.9 +0.9 +0.8 +0.8 +0.8 +0.8
const float kKickStandP[23] = {2.2f, 1.3f, -2.6f, -6.4f, -8.8f, -9.4f, -9.2f, -8.6f, -7.5f, -6.3f, -4.9f, -3.6f, -2.4f, -1.6f, -1.0f, -0.7f, -0.4f, -0.2f, -0.2f, -0.1f, -0.1f, -0.1f, -0.0f};
const float kKickStandZ[23] = {0.0f, -1.8f, -0.9f, 0.6f, 1.2f, 2.1f, 3.0f, 3.5f, 3.3f, 2.9f, 2.5f, 1.9f, 1.2f, 0.6f, 0.0f, -0.2f, -0.2f, -0.2f, -0.2f, -0.2f, -0.1f, -0.1f, -0.0f};
// Move: F4 pitch +1.5 +1.5 +0.3 -1.5 -3.7 -5.7 -6.9 -6.8 -6.3 -5.7 -5.0 -4.3 -3.4 -2.3 -1.3 -0.4 -0.1 -0.1 -0.2 -0.5 -0.7 -0.9 -1.1
//   NV pitch -1.7 -1.4 -0.9 +0.9 +2.1 +0.9 -0.4 -0.8 -0.7 -0.8 -1.3 -1.5 -1.1 -0.6 -0.6 -0.9 -1.0 -0.8 -0.7 -0.7 -0.7 -0.7 -0.7
const float kKickMoveP[23] = {3.2f, 3.0f, 1.2f, -2.3f, -5.8f, -6.6f, -6.4f, -6.0f, -5.6f, -4.9f, -3.7f, -2.8f, -2.3f, -1.7f, -0.6f, 0.5f, 0.7f, 0.5f, 0.3f, 0.1f, 0.0f, -0.0f, -0.0f};
const float kKickMoveZ[23] = {0.0f, 0.0f, 0.0f, 0.2f, 0.4f, -0.7f, -1.3f, -1.4f, -0.9f, -0.5f, -0.5f, -0.5f, -0.1f, 0.6f, 0.6f, 0.3f, 0.0f, -0.2f, -0.3f, -0.3f, -0.2f, -0.1f, -0.0f};
// Drop: F4 pitch +2.0 +2.9 +3.3 +0.8 -3.0 -5.6 -6.6 -6.6 -6.2 -5.4 -4.3 -3.2 -2.0 -1.0 -0.3 +0.2 +0.3 +0.4 +0.4 +0.2 +0.0 -0.1 -0.1
//   NV pitch +0.1 +0.2 +0.3 +0.4 +0.5 +0.6 +0.7 +0.7 +0.8 +0.8 +0.8 +0.8 +0.8 +0.8 +0.8 +0.8 +0.8 +0.8 +0.8 +0.8 +0.8 +0.8 +0.8
const float kKickDropP[23] = {1.9f, 2.7f, 3.0f, 0.4f, -3.5f, -6.2f, -7.3f, -7.4f, -7.0f, -6.2f, -5.1f, -4.0f, -2.8f, -1.9f, -1.1f, -0.6f, -0.4f, -0.3f, -0.3f, -0.3f, -0.2f, -0.1f, -0.0f};
const float kKickDropZ[23] = {0.0f, -0.0f, 1.0f, 1.1f, -1.7f, -1.9f, -1.6f, -1.4f, -1.1f, -0.9f, -0.6f, -0.3f, -0.0f, 0.2f, 0.3f, 0.4f, 0.3f, 0.1f, 0.0f, -0.0f, -0.0f, -0.0f, -0.0f};
const int kKickN = 23;
const float kKickStep = 0.05f;
const double kMinAir = 0.3;  // seconds in the air before a landing kicks (a step off a kerb doesn't)
// In the air F4's gun tips barrel-down 2-3.7 deg while rising and 1-3 deg barrel-up by the landing (f4jump1); New
// Vegas's stays within 1.5 deg. Added here: kAirUp while rising, kAirDown while falling, eased with kAirTau.
const float kAirUp = -2.0f, kAirDown = 2.5f, kAirTau = 0.12f;

enum Landing { kStand, kMove, kDrop };
bool g_wasAir = false;
double g_airStart = 0, g_landMs = -1e9, g_lastMs = 0;
float g_startZ = 0, g_maxZ = 0, g_lastPos[3] = {}, g_vz = 0, g_hspeed = 0, g_air = 0, g_airAtLand = 0;
int g_landing = kStand;
UInt32 g_landings = 0;

float Table(const float* t, float time)
{
    float f = time / kKickStep;
    int i = (int)f;
    if (i < 0 || i >= kKickN - 1)
        return 0.f;
    float u = f - i;
    u = u * u * (3.f - 2.f * u);
    return t[i] + (t[i + 1] - t[i]) * u;
}

void Kick(float t, float& pitch, float& z)
{
    pitch = z = 0.f;
    if (t < 0.f || t >= kKickStep * (kKickN - 1))
        return;
    const float* P = g_landing == kStand ? kKickStandP : g_landing == kMove ? kKickMoveP : kKickDropP;
    const float* Z = g_landing == kStand ? kKickStandZ : g_landing == kMove ? kKickMoveZ : kKickDropZ;
    pitch = Table(P, t) + (g_airAtLand - P[0]) * std::max(0.f, 1.f - t / 0.15f);  // from where the air left it
    z = Table(Z, t);
}

// once a frame, main thread, in the world (the core's frame loop, after cam::Frame)
void Frame(void* p)
{
    if (!JS.loaded)
        LoadSettings();
    double now = NowMs();
    float dt = (float)((now - g_lastMs) / 1000.0);
    g_lastMs = now;
    bool air = p && mv::g_airborne;
    const float* pos = p ? (const float*)((char*)p + 0x30) : g_lastPos;
    if (dt > 0.002f && dt < 0.1f)
    {
        // the player's vertical speed and horizontal speed, lightly smoothed (from the reference's position)
        float k = std::min(1.f, dt / 0.05f);
        g_vz += ((pos[2] - g_lastPos[2]) / dt - g_vz) * k;
        g_hspeed += (sqrtf((pos[0] - g_lastPos[0]) * (pos[0] - g_lastPos[0]) +
                           (pos[1] - g_lastPos[1]) * (pos[1] - g_lastPos[1])) / dt - g_hspeed) * k;
    }
    else
        dt = 0.f;
    memcpy(g_lastPos, pos, sizeof g_lastPos);
    if (air && !g_wasAir)
    {
        g_airStart = now;
        g_startZ = g_maxZ = pos[2];
    }
    if (air)
    {
        g_maxZ = std::max(g_maxZ, pos[2]);
        float target = g_vz > 0.f ? kAirUp : kAirDown;
        if (dt > 0.f)
            g_air += (target - g_air) * std::min(1.f, dt / kAirTau);
    }
    if (!air && g_wasAir)
    {
        if (now - g_airStart >= kMinAir * 1000.0)
        {
            g_landMs = now;
            ++g_landings;
            g_landing = g_maxZ - g_startZ < 15.f ? kDrop : g_hspeed > 100.f ? kMove : kStand;
            g_airAtLand = g_air;
        }
        g_air = 0.f;
    }
    if (!air && now - g_landMs > 1200.0)
        g_air = 0.f;
    g_wasAir = air;
    float pitch = 0.f, z = 0.f;
    float t = (float)((now - g_landMs) / 1000.0);
    // a moment off the ground (a bump on a slope after the landing) doesn't stop the landing's kick: the air's tilt
    // takes over after 0.15 s in the air
    if (air && now - g_airStart >= 150.0)
        pitch = g_air;
    else
        Kick(t, pitch, z);
    if (!JS.landKick || !p || fpp::Poses())  // Fallout 4's own jump clips play (fppose.h)
        pitch = z = 0.f;
    cam::g_kick[1] = pitch * JS.kickScale;
    cam::g_kick[5] = z * JS.kickScale;
    if (g_probe)
        fprintf(g_probe, "jf\t%u\t%.1f\t%d\t%.1f\t%.1f\t%.2f\t%.2f\t%.2f\t%d\t%u\n", g_frame + 1, now, air ? 1 : 0, g_vz,
                g_hspeed, g_air, cam::g_kick[1], cam::g_kick[5], g_landing, g_landings);
}

#ifdef NC_TESTBUS
// get player ap | air (the player's action points; 1 while the character controller has air time)
bool Value(void* a, const std::string& prop, float& v)
{
    if (prop == "ap")
        v = a ? mv::AV(a, mv::kAV_ActionPoints) : -1.f;
    else if (prop == "air")
        v = mv::g_airborne ? 1.f : 0.f;
    else if (prop == "landings")
        v = (float)g_landings;
    else if (prop == "landing")
        v = (float)g_landing;
    else if (prop == "kickpitch")
        v = cam::g_kick[1];
    else
        return false;
    return true;
}
#endif
}  // namespace jf
