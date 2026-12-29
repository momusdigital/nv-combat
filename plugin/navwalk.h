// navwalk.h: the ground as New Vegas's navmesh has it, for straight moves (24 Dec 2026; v2/PLAN.md C7). Main thread only.
//
// Read with the game's own functions: PathingLocation 0x006DCE10 (point, reference), the navmeshes round it 0x006D8A20,
// the triangle over an edge, the next mesh's too, 0x0068F460. NavMesh: vertices +0x28 (data +0x2C), triangles +0x38 (data
// +0x3C, count +0x40, 16 bytes: three vertices, three neighbours, flags +0x0C).
#pragma once

namespace nav
{
struct Tri
{
    void* mesh;
    int t;
};
inline const float* Vert(void* m, int i) { return *(float**)((char*)m + 0x2C) + 3 * i; }
inline const UInt16* TriOf(void* m, int t) { return *(UInt16**)((char*)m + 0x3C) + 8 * t; }
inline UInt32 Flags(void* m, int t) { return *(const UInt32*)(TriOf(m, t) + 6); }
inline int Count(void* m) { return *(int*)((char*)m + 0x40); }

// the loaded navmeshes within r of a point near `ref`
void Meshes(void* ref, const float* p, float r, std::vector<void*>& out)
{
    char loc[0x40] = {}, arr[0x20] = {};
    ((void*(__thiscall*)(void*, const float*, void*))0x006dce10)(loc, p, ref);
    ((void*(__thiscall*)(void*))0x0042f800)(arr);
    ((bool(__cdecl*)(void*, float, void*))0x006d8a20)(loc, r, arr);
    UInt32 n = ((UInt32(__thiscall*)(void*))0x0044ddc0)(arr);
    for (UInt32 i = 0; i < n && i < 64; ++i)
        if (void** e = ((void**(__thiscall*)(void*, UInt32))0x00877a30)(arr, i))
            if (*e && std::find(out.begin(), out.end(), *e) == out.end())
                out.push_back(*e);
    ((void(__thiscall*)(void*))0x0042f830)(arr);
}

// the ground's height at x, y on a triangle; false outside it
bool HeightAt(void* m, int t, float x, float y, float& z)
{
    const UInt16* v = TriOf(m, t);
    const float *a = Vert(m, v[0]), *b = Vert(m, v[1]), *c = Vert(m, v[2]);
    float d = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1]);
    if (fabsf(d) < 1e-6f)
        return false;
    float u = ((b[1] - c[1]) * (x - c[0]) + (c[0] - b[0]) * (y - c[1])) / d;
    float w = ((c[1] - a[1]) * (x - c[0]) + (a[0] - c[0]) * (y - c[1])) / d;
    if (u < -1e-4f || w < -1e-4f || u + w > 1.0001f)
        return false;
    z = u * a[2] + w * b[2] + (1.f - u - w) * c[2];
    return true;
}
bool Find(const std::vector<void*>& ms, const float* p, Tri& out)
{
    float best = 96.f;
    bool ok = false;
    for (void* m : ms)
        for (int t = 0, n = Count(m); t < n; ++t)
        {
            float z;
            if (!HeightAt(m, t, p[0], p[1], z) || fabsf(z - p[2]) >= best)
                continue;
            best = fabsf(z - p[2]);
            out = {m, t};
            ok = true;
        }
    return ok;
}
const UInt32 kClosedDoor = 0x1000;  // a triangle under a door (0x00691140's bit in the closest-point search)
// from triangle `at` straight to x, y: how far along (0 to 1) the ground goes on; `end` its last point
float Walk(Tri at, const float* from, float x, float y, float* end)
{
    float dx = x - from[0], dy = y - from[1], s = 0.f;
    end[0] = from[0], end[1] = from[1], end[2] = from[2];
    for (int step = 0; step < 256; ++step)
    {
        float z;
        if (HeightAt(at.mesh, at.t, x, y, z))
        {
            end[0] = x, end[1] = y, end[2] = z;
            return 1.f;
        }
        const UInt16* v = TriOf(at.mesh, at.t);
        const float* p[3] = {Vert(at.mesh, v[0]), Vert(at.mesh, v[1]), Vert(at.mesh, v[2])};
        float area = (p[1][0] - p[0][0]) * (p[2][1] - p[0][1]) - (p[1][1] - p[0][1]) * (p[2][0] - p[0][0]);
        float sign = area >= 0.f ? 1.f : -1.f, leave = 2.f;
        int edge = -1;
        for (int e = 0; e < 3; ++e)  // the edge the line leaves by: the nearest of those it goes out through
        {
            const float *a = p[e], *b = p[(e + 1) % 3];
            float nx = (b[1] - a[1]) * sign, ny = -(b[0] - a[0]) * sign, out = dx * nx + dy * ny;
            if (out <= 1e-6f)
                continue;
            float k = ((a[0] - from[0]) * nx + (a[1] - from[1]) * ny) / out;
            if (k < leave)
                leave = k, edge = e;
        }
        if (edge < 0)
            return s;
        s = std::max(s, std::min(leave, 1.f));
        HeightAt(at.mesh, at.t, from[0] + dx * s, from[1] + dy * s, end[2]);
        end[0] = from[0] + dx * s, end[1] = from[1] + dy * s;
        void* m2 = nullptr;
        UInt16 t2 = 0xFFFF, e2 = 0;
        UInt32 pad[2] = {0, 0};  // the game writes the edge as an int
        if (!((bool(__thiscall*)(void*, UInt32, UInt32, void**, UInt16*, UInt32*))0x0068f460)(at.mesh, at.t, edge, &m2, &t2, pad) || !m2 || t2 == 0xFFFF)
            return s;
        (void)e2;
        if (Flags(m2, t2) & kClosedDoor)
            return s;
        at = {m2, (int)t2};
    }
    return s;
}
// Everyone near in motion: F4 counts others as in the way, by where they will be (CheckStraightPathObstacles 0x1410B6080)
struct Body
{
    float at[3], v[2], when;
    bool here;  // on New Vegas's list this very frame
};
std::unordered_map<void*, Body> g_bodies;
// Only those on the list now: kept a second longer, as they were, a load left freed people in here (26 Dec 2026, the first frames of a save)
void BodiesFrame()
{
    for (auto& b : g_bodies)
        b.second.here = false;
    float now = *(float*)0x011F1BF0;  // the combat timers' clock
    auto one = [now](void* a) {
        float* p = Pos(a);
        auto r = g_bodies.emplace(a, Body{{p[0], p[1], p[2]}, {0.f, 0.f}, now, true});
        Body& b = r.first->second;
        b.here = true;
        float dt = now - b.when;
        if (r.second || dt <= 0.f)
            return;
        for (int i = 0; i < 2; ++i)
            b.v[i] = dt < .5f ? b.v[i] + ((p[i] - b.at[i]) / dt - b.v[i]) * std::min(1.f, dt / .1f) : 0.f;
        memcpy(b.at, p, 12);
        b.when = now;
    };
    dn::ForHigh(one);
    if (Player())
        one(Player());
    for (auto it = g_bodies.begin(); it != g_bodies.end();)
        it = !it->second.here || now < it->second.when ? g_bodies.erase(it) : std::next(it);
}
// `to` is brought back to where the first of them would be met; false when that is nearer than `least`. APPROX(body-radius): F4 has each
// one's bound; here a person is 42 wide and any other as wide as his own box
float RadiusOf(void* a)
{
    void* base = *(void**)((char*)a + 0x20);
    if (!base || dn::Person(a))
        return 21.f;
    const short* b = (const short*)((char*)base + 0x24);  // TESBoundObject's box: x, y, z low, x, y, z high
    int w = 16;
    for (int i : {0, 1, 3, 4})
        w = std::max(w, abs((int)b[i]));
    return std::min(w, 90) * ((float(__thiscall*)(void*))0x00567400)(a);
}
bool Others(void* ref, const float* from, float* to, float body, float speed, float least)
{
    float d[3] = {to[0] - from[0], to[1] - from[1], to[2] - from[2]}, len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), first = 1.f;
    float secs = std::min(len / std::max(speed, 1.f), 10.f), *me = Pos(ref);
    for (auto& b : g_bodies)
    {
        void* o = b.first;
        const float* q = b.second.at;
        if (o == ref || hr::LifeState(o) == 1 || hr::LifeState(o) == 2 || (q[0] - me[0]) * d[0] + (q[1] - me[1]) * d[1] + (q[2] - me[2]) * d[2] <= 0.f)
            continue;
        float c[3] = {q[0] - from[0], q[1] - from[1], q[2] - from[2]}, m[3] = {b.second.v[0] * secs - d[0], b.second.v[1] * secs - d[1], -d[2]};
        float r = body + RadiusOf(o), A = m[0] * m[0] + m[1] * m[1] + m[2] * m[2], B = c[0] * m[0] + c[1] * m[1] + c[2] * m[2];
        float C = c[0] * c[0] + c[1] * c[1] + c[2] * c[2] - r * r, D = B * B - A * C, t = C <= 0.f ? 0.f : A > 1e-6f && D >= 0.f && B < 0.f ? (-B - sqrtf(D)) / A : 2.f;
        if (t > 1.f)
            continue;
        first = std::min(first, t);
        if (t * len < least)
            return false;
    }
    for (int i = 0; i < 3 && first < 1.f; ++i)
        to[i] = from[i] + d[i] * first;
    return true;
}
// F4's CheckStraightPath 0x1408A1450, 0x1410B4950: walk straight towards `to` with room for the body on both sides; `to` becomes the farthest point
// reached, false when that is nearer than `least`. `speed` is his own, for where the others will be by then; 0 leaves them out.
// APPROX(path-speed): 300, a run, where the caller doesn't say
bool Straight(void* ref, const float* from, float* to, float body, float least, float speed = 300.f)
{
    float dx = to[0] - from[0], dy = to[1] - from[1], len = sqrtf(dx * dx + dy * dy);
    if (len < 1.f)
        return false;
    std::vector<void*> ms;
    Meshes(ref, from, len + 64.f, ms);
    float share = 1.f, end[3], keep[3] = {from[2], 0.f, 0.f};
    for (int side = 0; side < 3; ++side)
    {
        float o = side == 0 ? 0.f : side == 1 ? body : -body, a[3] = {from[0] - dy / len * o, from[1] + dx / len * o, from[2]};
        Tri t;
        if (!Find(ms, a, t))
        {
            if (!side)
                return false;
            continue;  // already against a wall on that side
        }
        float s = Walk(t, a, a[0] + dx, a[1] + dy, end);
        if (!side)
            keep[0] = end[2];
        share = std::min(share, s);
    }
    float got = share < 1.f ? len * share - body : len;
    if (got < least)
        return false;
    to[0] = from[0] + dx / len * got;
    to[1] = from[1] + dy / len * got;
    float z;
    Tri t;
    float probe[3] = {to[0], to[1], from[2] + (keep[0] - from[2]) * got / len};
    if (Find(ms, probe, t) && HeightAt(t.mesh, t.t, to[0], to[1], z))
        to[2] = z;
    return speed <= 0.f || Others(ref, from, to, body, speed, least);
}
}  // namespace nav
