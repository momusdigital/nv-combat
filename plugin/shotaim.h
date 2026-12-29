// shotaim.h: where the player's shots go, by Fallout 4's rule, in both views (25 Dec 2026).
//
// Fallout 4 (Projectile::SetOriginAndDirection 0x140fcada0): a shot leaves the gun's fire node for the point under the crosshair
// (PlayerCharacter BulletAutoAim, +0x720), if that point is ahead of the muzzle along the camera; otherwise along the camera. The
// point (PlayerCharacter::UpdateAutoAimActor 0x140efd420): a ray from the camera along its forward, fAutoAimMaxDistance 4000 long
// (the exe's 2500, Fallout4.esm's 4000), where it first hits, else its far end. The cone is laid round that direction.
// New Vegas's ancestor of it, 0x00964260, casts the same ray (layer 0x25, 1800 long) for its own turn of the projectile. That turn
// bStraightShots takes out, with New Vegas's extra scatter; until this file, a third-person shot then kept the drawn barrel's
// direction, up to 17 degrees off the crosshair (take tpl2). Throws keep New Vegas's own way, and so does VATS.
//
// APPROX(f4-beam-origin): F4 also starts a beam abreast of the player rather than at the muzzle; New Vegas's beams keep the muzzle.
#pragma once

namespace aimray
{
bool g_on = true;  // test builds: nc shotaim on|off
const float kReach = 4000.f;
float g_point[3];  // the last shot's point under the crosshair

// the scene camera's place and forward (it looks down its own X)
bool Camera(float* at, float* fwd)
{
    void* sg = *(void**)0x011DEB7C;
    void* c = sg ? *(void**)((char*)sg + 0xAC) : nullptr;
    if (!c)
        return false;
    const float *m = (const float*)((char*)c + 0x68), *t = (const float*)((char*)c + 0x8C);
    for (int i = 0; i < 3; ++i)
        at[i] = t[i], fwd[i] = m[i * 3];
    return true;
}

// a shot from `from` by the player: its heading and pitch (down +), the cone aside
bool Aim(void* p, void* weap, const float* from, float& yaw, float& pitch)
{
    float at[3], fwd[3], end[3];
    if (!g_on || !p || !weap || *(UInt32*)(0x011F2250 + 8) != 0 || !Camera(at, fwd))
        return false;
    const int type = *(UInt8*)((char*)weap + 0xF4);
    if (type >= 10)  // grenades, mines, thrown
        return false;
    for (int i = 0; i < 3; ++i)
        end[i] = at[i] + fwd[i] * kReach;
    const float f = ai::Clear(p, at, end, 0x25);
    float d[3], dot = 0.f;
    for (int i = 0; i < 3; ++i)
        g_point[i] = at[i] + fwd[i] * kReach * f, d[i] = g_point[i] - from[i], dot += d[i] * fwd[i];
    const float* w = dot > 0.f ? d : fwd;
    yaw = atan2f(w[0], w[1]);
    pitch = -atan2f(w[2], sqrtf(w[0] * w[0] + w[1] * w[1]));
    return true;
}
}  // namespace aimray
