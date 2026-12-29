// aicover.h: cover for New Vegas's people, found as Fallout 4 finds it (25 Dec 2026; v2/design/ENEMY_BEHAVIOUR.md 3, v2/PLAN.md C7). Not cover.h: that is the player's own peeking.
// Main thread only.
//
// Fallout 4's navmeshes carry cover edges; New Vegas's have few (a third of its meshes). Nearly all of them lie on the mesh's border, so
// the border is where we look: rays outward from it find the wall, how high it is in F4's classes, and where it ends (Walls). From there on
// it is F4's code: the kinds of segment (0x14100F050), where a person stands (0x14100E1D0, 0x14100D3D0), what makes a place good
// (0x14100C530) and the search, whose goal is any good place, cheapest first (0x1411BC8A0, 0x14101B890, 0x141012140).
#pragma once

namespace ai
{
float Clear(void* self, const float* a, const float* b, UInt32 layer = 6);  // ai.h: a ray
bool Sees(void* self, const float* a, const float* b);
inline float Clock();
}

namespace aicover
{
UInt32 g_rays = 0, g_searches = 0, g_found = 0, g_edges = 0;
UInt32 g_why[7];  // why places were turned down: no floor, not shielded, angle, range, taken, body seen, gun blocked
inline bool No(int why)
{
    ++g_why[why];
    return false;
}

// F4's kinds, by its numbers (0x141009B70)
enum Kind { kLow = 4, kMid = 5, kHigh = 6 };
const unsigned kRank[7] = {0, 1, 1, 5, 4, 2, 3};  // 0x142D5A290
// What a wall must have, in units above the ground. APPROX(cover-heights): F4 takes them from the race's own stance heights
const float kLowUp = 62.f, kMidUp = 78.f, kHighUp = 118.f;
const float kRadius = 21.f, kStep = 16.f, kReach = 88.f, kPast = 80.f;
struct Stance
{
    const char* set;     // lean.h's clips
    float right, up;     // the gun, leaned out (v2/proof/lean_lab.py, the round's own start)
    float out;           // how far from the wall: fCombatCoverEdgeOffsetDistance 12, crouched 24
    float chest, head;   // waiting behind it: how high they are
    float side;          // and how far to the right of his feet the head is (ai_lab.py, his bones in the lab)
};
const Stance kCrouched = {"rk", 61.f, 42.f, 24.f, 46.f, 63.f, 28.f}, kStanding = {"rs", 61.f, 68.f, 12.f, 80.f, 100.f, 18.f}, kOver = {"ok", 7.f, 86.f, 24.f, 46.f, 63.f, 28.f};
// the same at a wall's left end (F4's stance "mirrored": right for left, the gun in the left hand)
const Stance kCrouchedLeft = {"lk", -61.f, 42.f, 24.f, 46.f, 63.f, -28.f}, kStandingLeft = {"ls", -61.f, 68.f, 12.f, 80.f, 100.f, -18.f}, kOverLeft = {"ol", -7.f, 86.f, 24.f, 46.f, 63.f, -28.f};

struct Wall  // one stretch of cover; r is right as a person facing it has it, n is towards it
{
    float o[3], r[2], n[2];  // o + r * t: the wall's face at the ground
    float a, b, z1, z2;      // from t = a to b; the ground's height at both
    int least, end, first;   // class (1 low, 2 mid, 3 high): the lowest part, the part by the right end, by the left end
    bool open, openA;        // nothing beyond b, beyond a
};
struct Spot
{
    float at[3], wall[2];    // where he shoots from (F4's AttackLocation); towards the wall
    float hide[3];           // where he waits (CoverLocation): up to a radius along the wall from it
    float o[3], r[2], a, b;  // its stretch
    float t;
    const Stance* st;
    int kind;
    bool high;               // both a crouched and a standing edge
    bool both, fits;         // the wall is open at both ends; and the target is on this end's side
    bool Left() const { return st->right < 0.f; }
};
struct Key
{
    void* m;
    int t, e;
    bool operator<(const Key& k) const { return m != k.m ? m < k.m : t != k.t ? t < k.t : e < k.e; }
};
struct Known
{
    float when;
    std::vector<Wall> walls;
};
std::map<Key, Known> g_known;
inline float Hits(void* self, const float* p, float dx, float dy, float up, float len)  // distance to the first thing, or len
{
    float a[3] = {p[0], p[1], p[2] + up}, b[3] = {p[0] + dx * len, p[1] + dy * len, p[2] + up};
    ++g_rays;
    return ai::Clear(self, a, b) * len;
}
// the walls behind one border edge
const std::vector<Wall>& Walls(void* self, void* m, int t, int e)
{
    Known& k = g_known[{m, t, e}];
    if (k.when > 0.f && ai::Clock() - k.when < 30.f)  // things move: looked at again after a while
        return k.walls;
    k.when = std::max(ai::Clock(), .001f);
    k.walls.clear();
    ++g_edges;
    const UInt16* v = nav::TriOf(m, t);
    const float *p = nav::Vert(m, v[e]), *q = nav::Vert(m, v[(e + 1) % 3]), *w = nav::Vert(m, v[(e + 2) % 3]);
    float dx = q[0] - p[0], dy = q[1] - p[1], len = sqrtf(dx * dx + dy * dy);
    if (len < 8.f)
        return k.walls;
    dx /= len, dy /= len;
    float nx = dy, ny = -dx;  // away from the third corner
    if ((w[0] - p[0]) * nx + (w[1] - p[1]) * ny > 0.f)
        nx = -nx, ny = -ny;
    float rx = ny, ry = -nx;  // right of someone facing it
    const float* s = rx * dx + ry * dy > 0.f ? p : q, *u = s == p ? q : p;
    float mid[3] = {(p[0] + q[0]) * .5f, (p[1] + q[1]) * .5f, (p[2] + q[2]) * .5f};
    if (Hits(self, mid, nx, ny, kLowUp, kReach) >= kReach - 1.f)
        return k.walls;
    struct S
    {
        float t, face;
        int c;  // 0 open, 1 low, 2 mid, 3 high, -1 not reachable
    };
    std::vector<S> row;
    auto sample = [&](float x) {
        float c = std::max(0.f, std::min(x, len)) / len;
        float g[3] = {s[0] + rx * x, s[1] + ry * x, s[2] + (u[2] - s[2]) * c};
        S o = {x, kReach, 0};
        if (x < 0.f || x > len)  // past the edge: something in between means an inner corner
        {
            const float* f = x < 0.f ? s : u;
            float over = x < 0.f ? -x : x - len, sg = x < 0.f ? -1.f : 1.f;
            if (Hits(self, f, rx * sg, ry * sg, kLowUp, over + 8.f) < over + 7.f)
            {
                o.c = -1;
                return o;
            }
        }
        o.face = Hits(self, g, nx, ny, kLowUp, kReach);
        if (o.face < kReach - 1.f)
            o.c = Hits(self, g, nx, ny, kMidUp, kReach) >= std::min(o.face + 24.f, kReach - 1.f) ? 1
                  : Hits(self, g, nx, ny, kHighUp, kReach) >= std::min(o.face + 24.f, kReach - 1.f) ? 2 : 3;
        return o;
    };
    for (float x = -kPast; x <= len + kPast; x += kStep)
        row.push_back(sample(x));
    for (size_t i = 0; i < row.size();)
    {
        if (row[i].c < 1)
        {
            ++i;
            continue;
        }
        size_t j = i;
        while (j + 1 < row.size() && row[j + 1].c >= 1 && fabsf(row[j + 1].face - row[j].face) < 20.f)
            ++j;
        Wall o;
        float face = 0.f;
        o.least = 3;
        for (size_t n = i; n <= j; ++n)
            face = std::max(face, kReach - row[n].face), o.least = std::min(o.least, row[n].c);  // the part nearest to us
        face = kReach - face;
        o.a = row[i].t - (i ? kStep * .5f : 0.f), o.b = row[j].t;
        o.end = 3;
        for (size_t n = j + 1; n-- > i && row[j].t - row[n].t < 2.f * kRadius;)
            o.end = std::min(o.end, row[n].c);
        o.open = j + 1 < row.size() && (row[j + 1].c == 0 || (row[j + 1].c > 0 && row[j + 1].face > row[j].face + 20.f));
        if (o.open)  // the corner itself, to 2 units
        {
            float lo = row[j].t, hi = row[j + 1].t;
            for (int n = 0; n < 3; ++n)
            {
                S c = sample((lo + hi) * .5f);
                (c.c >= 1 && c.face < row[j].face + 20.f ? lo : hi) = c.t;
            }
            o.b = hi;
        }
        o.first = 3;
        for (size_t n = i; n <= j && row[n].t - row[i].t < 2.f * kRadius; ++n)
            o.first = std::min(o.first, row[n].c);
        o.openA = i > 0 && (row[i - 1].c == 0 || (row[i - 1].c > 0 && row[i - 1].face > row[i].face + 20.f));
        if (o.openA)
        {
            float lo = row[i - 1].t, hi = row[i].t;
            for (int n = 0; n < 3; ++n)
            {
                S c = sample((lo + hi) * .5f);
                (c.c >= 1 && c.face < row[i].face + 20.f ? hi : lo) = c.t;
            }
            o.a = lo;
        }
        o.o[0] = s[0] + nx * face, o.o[1] = s[1] + ny * face, o.o[2] = s[2];
        o.r[0] = rx, o.r[1] = ry, o.n[0] = nx, o.n[1] = ny;
        o.z1 = s[2], o.z2 = u[2];
        if (o.b - o.a >= kRadius)
            k.walls.push_back(o);
        i = j + 1;
    }
    return k.walls;
}

inline float Turn(float x, float y) { return atan2f(x, y); }  // the game's headings: clockwise from north
inline float Delta(float a, float b) { return remainderf(a - b, 6.2831853f); }
const float kDeg = .01745329252f;

struct Want  // what is looked for
{
    void* self = nullptr;
    float target[3] = {0, 0, 0}, eye[3] = {0, 0, 0}, look[3] = {0, 0, 0};  // his feet; the point to shoot at; his eye
    f4::Range best = {0, 0}, most = {0, 0};           // coverRange, maximumCoverRange
    float radius = 0.f, path = 0.f;                   // of the search; the longest way there
    float ball[4] = {0, 0, 0, 0}, away[2] = {0, 0};  // only inside this ball; not on the side of the target this points to
    float heading = 0.f, outside = 0.f;                    // the place itself: more than this far off his heading, seen from him
    bool over = false, left = false;  // clips for shooting over something; for the left-hand side
    std::vector<const Spot*> taken;
};
inline bool In(const f4::Range& r, float d) { return d >= r.lo && d <= r.hi; }

// CheckCover 0x14100DB40: the line from the place to the threat goes through the wall, and the wall is high enough
bool Shields(const Spot& s, const float* at, const float* threat, float height)
{
    float nx = s.wall[0], ny = s.wall[1];
    float d0 = (s.o[0] - at[0]) * nx + (s.o[1] - at[1]) * ny, d1 = (threat[0] - at[0]) * nx + (threat[1] - at[1]) * ny;
    if (d1 <= d0 || d1 <= 0.f)
        return false;
    float k = d0 / d1, x = at[0] + (threat[0] - at[0]) * k, y = at[1] + (threat[1] - at[1]) * k, z = at[2] + (threat[2] - at[2]) * k;
    float t = (x - s.o[0]) * s.r[0] + (y - s.o[1]) * s.r[1];
    return t >= s.a && t <= s.b && at[2] + std::max(height, 64.f) > z + 32.f;  // fCombatCoverCheckCoverHeightMin, ...HeightOffset
}
// CheckCoverAngle 0x14100CB20: at a side 60 degrees outward and 30 inward, over the top 65 each way
bool Angle(const Spot& s, const float* threat, float off)
{
    float d = Delta(Turn(threat[0] - s.at[0], threat[1] - s.at[1]), Turn(s.wall[0], s.wall[1])) / kDeg;
    if (s.Left())
        d = -d;
    return s.kind == kLow ? fabsf(d) <= 65.f - off : d >= off - 30.f && d <= 60.f - off;
}
// the gun, leaned out there and turned to the target
void GunAt(const Spot& s, const float* to, float* g)
{
    float h = Turn(to[0] - s.at[0], to[1] - s.at[1]);
    g[0] = s.at[0] + cosf(h) * s.st->right + sinf(h) * 24.f;
    g[1] = s.at[1] - sinf(h) * s.st->right + cosf(h) * 24.f;
    g[2] = s.at[2] + s.st->up;
}
// where one stands behind a stretch of wall (0x14100E1D0, 0x14100D3D0)
bool Stand(const Wall& w, int kind, const Stance& st, const float* threat, Spot& s)
{
    s.kind = kind, s.st = &st;
    memcpy(s.o, w.o, 12);
    s.r[0] = w.r[0], s.r[1] = w.r[1], s.wall[0] = w.n[0], s.wall[1] = w.n[1];
    s.a = w.a, s.b = w.b;
    s.high = (st.right < 0.f ? w.first : w.end) == 3;
    s.both = w.open && w.openA;
    float back = st.out + kRadius, lo = w.a + kRadius, hi = w.b - kRadius;
    auto put = [&](float t) {
        s.t = t;
        s.at[0] = w.o[0] + w.r[0] * t - w.n[0] * back;
        s.at[1] = w.o[1] + w.r[1] * t - w.n[1] * back;
        s.at[2] = w.o[2];
    };
    if (kind == kLow)
    {
        if (hi < lo)
            return false;
        // abreast of the target
        float t = (threat[0] - w.o[0]) * w.r[0] + (threat[1] - w.o[1]) * w.r[1];
        put(std::max(lo, std::min(t, hi)));
        memcpy(s.hide, s.at, 12);
        s.fits = true;
        return true;
    }
    float t = st.right < 0.f ? w.a - 4.f - st.right : w.b + 4.f - st.right;
    if (w.b - w.a < 2.f * kRadius)
        t = (w.a + w.b) * .5f;
    else
        t = std::max(lo, std::min(t, hi));
    put(t);
    memcpy(s.hide, s.at, 12);
    float g[2] = {s.at[0] + w.r[0] * st.right, s.at[1] + w.r[1] * st.right};
    float d = Delta(Turn(threat[0] - g[0], threat[1] - g[1]), Turn(w.n[0], w.n[1])) / kDeg;
    float most = (d > 0.f) == (st.right > 0.f) ? 45.f : 30.f;  // fCombatCoverAttackOffsetOuterAngle, ...InnerAngle
    put(t - std::min(fabsf(d) / most, 1.f) * kRadius * (d > 0.f ? 1.f : -1.f));
    s.fits = ((threat[0] - s.at[0]) * w.r[0] + (threat[1] - s.at[1]) * w.r[1] >= 0.f) == (st.right > 0.f);  // CalculateCoverDirection 0x141005930
    return true;
}
unsigned Rank(const Spot& s) { return std::min(6u, kRank[s.kind] + (s.kind >= kMid && (!s.both || s.fits) ? 3u : 0u)); }  // 0x14100B060
// over the top of something: the side of the target, seen from there (a new place is taken with F4's own direction for its spot)
const Stance& Over(const Wall& w, const float* threat)
{
    return Delta(Turn(threat[0] - w.o[0] - w.r[0] * (w.a + w.b) * .5f, threat[1] - w.o[1] - w.r[1] * (w.a + w.b) * .5f), Turn(w.n[0], w.n[1])) < 0.f ? kOverLeft : kOver;
}

class Search
{
public:
    Want w;
    bool done = false, ok = false;
    Spot found;
    UInt32 tried = 0;

    void Start(const Want& want, const float* from)
    {
        w = want;
        memcpy(start, from, 12);
        ++g_searches;
        nav::Meshes(w.self, start, w.radius, meshes);
        nav::Tri t;
        if (!nav::Find(meshes, start, t))
        {
            done = true;
            return;
        }
        Push({0.f, 0.f, {start[0], start[1], start[2]}, t, -1});
    }
    // some of it, up to so many rays; true when finished
    bool Go(UInt32 rays)
    {
        UInt32 stop = g_rays + rays;
        int pops = 0;
        while (!done && g_rays < stop && ++pops < 600)
        {
            if (q.empty())
            {
                done = true;
                break;
            }
            Node n = q.top();
            q.pop();
            if (n.spot >= 0)
            {
                ++tried;
                if (Good(spots[n.spot]))
                {
                    found = spots[n.spot];
                    done = ok = true;
                    ++g_found;
                }
                continue;
            }
            if (!seen.insert({n.t.mesh, n.t.t, 0}).second)
                continue;
            Visit(n);
        }
        return done;
    }

private:
    struct Node
    {
        float f, g, p[3];
        nav::Tri t;
        int spot;
        bool operator<(const Node& o) const { return f > o.f; }
    };
    float start[3];
    std::vector<void*> meshes;
    std::priority_queue<Node> q;
    std::set<Key> seen;
    std::vector<Spot> spots;

    void Push(const Node& n) { q.push(n); }
    bool Allowed(const float* p) const
    {
        float dx = w.target[0] - start[0], dy = w.target[1] - start[1];
        if ((w.target[0] - p[0]) * dx + (w.target[1] - p[1]) * dy <= 0.f)  // his side of the target
            return false;
        if (w.ball[3] > 0.f && ai_Dist(p, w.ball) > w.ball[3])
            return false;
        if ((p[0] - w.target[0]) * w.away[0] + (p[1] - w.target[1]) * w.away[1] > 0.f)
            return false;
        float a = ai_Dist(p, w.target), b = ai_Dist(start, w.target);
        return a >= 512.f || a >= b;  // fCombatCoverAvoidTargetRadius
    }
    static float ai_Dist(const float* a, const float* b) { return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])); }
    void Visit(const Node& n)
    {
        const UInt16* v = nav::TriOf(n.t.mesh, n.t.t);
        for (int e = 0; e < 3; ++e)
        {
            const float *a = nav::Vert(n.t.mesh, v[e]), *b = nav::Vert(n.t.mesh, v[(e + 1) % 3]);
            void* m2 = nullptr;
            UInt16 t2 = 0xFFFF;
            UInt32 pad[2] = {0, 0};
            bool on = ((bool(__thiscall*)(void*, UInt32, UInt32, void**, UInt16*, UInt32*))0x0068f460)(n.t.mesh, n.t.t, e, &m2, &t2, pad) && m2 && t2 != 0xFFFF;
            // the nearest point of the edge
            float ex = b[0] - a[0], ey = b[1] - a[1], l2 = ex * ex + ey * ey, k = l2 > 1.f ? ((n.p[0] - a[0]) * ex + (n.p[1] - a[1]) * ey) / l2 : 0.f;
            k = std::max(.1f, std::min(k, .9f));
            float p[3] = {a[0] + ex * k, a[1] + ey * k, a[2] + (b[2] - a[2]) * k}, g = n.g + ai_Dist(p, n.p);
            if (on)
            {
                if (g <= w.path && ai_Dist(p, start) <= w.radius && !(nav::Flags(m2, t2) & nav::kClosedDoor) && Allowed(p) && !seen.count({m2, (int)t2, 0}))
                    Push({g, g, {p[0], p[1], p[2]}, {m2, (int)t2}, -1});
                continue;
            }
            // a border: cover, if it faces him (CheckCoverEdge 0x14100E430)
            float mid[3] = {(a[0] + b[0]) * .5f, (a[1] + b[1]) * .5f, (a[2] + b[2]) * .5f}, d = ai_Dist(mid, w.target);
            if (d < w.most.lo || d > w.most.hi + 256.f)
                continue;
            const float* c = nav::Vert(n.t.mesh, v[(e + 2) % 3]);
            float nx = ey, ny = -ex;
            if ((c[0] - a[0]) * nx + (c[1] - a[1]) * ny > 0.f)
                nx = -nx, ny = -ny;
            if (fabsf(Delta(Turn(w.target[0] - mid[0], w.target[1] - mid[1]), Turn(nx, ny))) > 75.f * kDeg)
                continue;
            for (const Wall& o : Walls(w.self, n.t.mesh, n.t.t, e))
            {
                Spot s;
                if (o.open && Stand(o, kMid, kCrouched, w.target, s))
                    Add(s, n);
                if (o.open && o.end == 3 && Stand(o, kHigh, kStanding, w.target, s))
                    Add(s, n);
                if (o.openA && w.left && Stand(o, kMid, kCrouchedLeft, w.target, s))
                    Add(s, n);
                if (o.openA && w.left && o.first == 3 && Stand(o, kHigh, kStandingLeft, w.target, s))
                    Add(s, n);
                if (w.over && o.least == 1 && Stand(o, kLow, w.left ? Over(o, w.target) : kOver, w.target, s))
                    Add(s, n);
            }
        }
    }
    void Add(const Spot& s, const Node& n)
    {
        for (const Spot& o : spots)
            if (o.st == s.st && ai_Dist(o.at, s.at) < 24.f)
                return;
        float d = ai_Dist(s.at, w.target), out = d < w.best.lo ? w.best.lo - d : d > w.best.hi ? d - w.best.hi : 0.f;
        float g = n.g + ai_Dist(s.at, n.p);
        // fCombatCoverGoalHeuristicOutsideRangeMult, ...Penalty, ...CoverRankMult
        float f = g + (out > 0.f ? out * 2.f + 1024.f : 0.f) + (6 - Rank(s)) * 32.f;
        spots.push_back(s);
        Push({f, g, {s.at[0], s.at[1], s.at[2]}, n.t, (int)spots.size() - 1});
    }
    bool Good(Spot& s)  // CheckCoverLocation 0x14100C530
    {
        nav::Tri t;
        if (!nav::Find(meshes, s.hide, t) || (nav::Flags(t.mesh, t.t) & nav::kClosedDoor))
        {
            // New Vegas's meshes keep farther from walls than F4's: step back to where he can stand
            bool on = false;
            for (float b = 8.f; b <= 40.f && !on; b += 8.f)
            {
                float p[3] = {s.hide[0] - s.wall[0] * b, s.hide[1] - s.wall[1] * b, s.hide[2]};
                if ((on = nav::Find(meshes, p, t)))
                {
                    memcpy(s.hide, p, 12);
                    s.at[0] -= s.wall[0] * b, s.at[1] -= s.wall[1] * b;
                }
            }
            if (!on)
                return No(0);
        }
        nav::HeightAt(t.mesh, t.t, s.hide[0], s.hide[1], s.hide[2]);
        if (!nav::Find(meshes, s.at, t))
            return No(0);
        nav::HeightAt(t.mesh, t.t, s.at[0], s.at[1], s.at[2]);
        float d = ai_Dist(s.hide, w.target);
        if (!Shields(s, s.hide, w.target, s.kind == kHigh ? 120.f : 64.f))
            return No(1);
        if (!Angle(s, w.target, 5.f))
            return No(2);
        if (!In(w.most, d) || !Allowed(s.hide))
            return No(3);
        if (w.outside > 0.f && fabsf(Delta(Turn(s.hide[0] - w.target[0], s.hide[1] - w.target[1]), w.heading)) <= w.outside)
            return No(3);  // a flank: CombatPathingGoalPolicyFindFlankCover::CheckAngle 0x1411C4730
        for (const Spot* o : w.taken)
            if (ai_Dist(o->hide, s.hide) < 48.f)  // fCombatCoverReservationRadius, both sides
                return No(4);
        // hidden behind it, and a clear line for the gun leaned out (CheckAim 0x14100A0F0)
        // APPROX(cover-hidden): F4 trusts the marks on its navmesh; here his chest and his head must be out of the target's sight
        float body[3] = {s.hide[0], s.hide[1], s.hide[2] + s.st->chest}, g[3], h = Turn(s.wall[0], s.wall[1]);
        float head[3] = {s.hide[0] + cosf(h) * s.st->side, s.hide[1] - sinf(h) * s.st->side, s.hide[2] + s.st->head};
        g_rays += 4;
        if (ai::Clear(w.self, w.look, body) >= .99f || ai::Clear(w.self, w.look, head) >= .99f)
            return No(5);
        GunAt(s, w.target, g);
        float up[3] = {s.at[0], s.at[1], g[2]};
        return (ai::Clear(w.self, up, g) >= .99f && ai::Sees(w.self, g, w.eye)) || No(6);
    }
};
}  // namespace aicover
