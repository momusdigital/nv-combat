// aithreat.h: Fallout 4's threat map and what its people do about it (25 Dec 2026; v2/PLAN.md C9). Included in ai.h, main thread.
//
// CombatThreatMap (0x1410a7a60 on): one threat per reference. A fast shot (hitscan, or over 2,500 units a second) is a line of fire of its
// shooter for 0.25 s (CombatThreatLOF 0x1410a78c0), a slower projectile is itself the threat, a bomb with a fuse is its blast
// (0x1410a7e90), a swing is the reach it covers (0x1410a84d0). A fighter looks 1 s ahead 4 to 8 times a second
// (CombatState::UpdateAnticipatedThreats 0x14108db50), notices what lies within 60 degrees of his view (CheckDetection 0x1410a75d0), and a
// new one wakes the AvoidThreat tree (0x1410e3e10): evade while running, dodge while standing, get away from a blast.
//
// Blasts come from New Vegas's own map (CombatManager *0x011F1958, its getter 0x00825C00; entries 0x009A4690: reference, radius, start, end, damage), which holds nothing else.
#pragma once

std::map<UInt32, Threat> g_threats;  // main thread
struct Shot  // LaunchHook, any thread
{
    UInt32 shooter, proj;
    float at[3], yaw, pitch, range, speed, damage;
    UInt16 flags;
};
std::vector<Shot> g_shotsNew;  // under g_cs
UInt32 g_dodged = 0, g_evaded = 0, g_fled = 0, g_noticed = 0;

// the flat distance between segments a..a+u and b..b+v, and where along the first it is nearest
inline float Between(const float* a, const float* u, const float* b, const float* v, float& s)
{
    float w[2] = {a[0] - b[0], a[1] - b[1]}, A = u[0] * u[0] + u[1] * u[1], B = u[0] * v[0] + u[1] * v[1], C = v[0] * v[0] + v[1] * v[1];
    float D = u[0] * w[0] + u[1] * w[1], E = v[0] * w[0] + v[1] * w[1], det = A * C - B * B, t;
    auto one = [](float x) { return std::max(0.f, std::min(x, 1.f)); };
    s = det > 1e-3f ? one((B * E - C * D) / det) : 0.f;
    t = C > 1e-3f ? one((B * s + E) / C) : 0.f;
    s = A > 1e-3f ? one((B * t - D) / A) : 0.f;
    float x = w[0] + u[0] * s - v[0] * t, y = w[1] + u[1] * s - v[1] * t;
    return sqrtf(x * x + y * y);
}
// CombatThreat::CreateCollisionShape 0x1410a6a90 against the person's capsule moved by `mv`: t0 to t1 seconds from now
bool Strikes(const Threat& h, const float* p, const float* mv, float body, float t0, float t1)
{
    float from = h.start - Clock(), to = h.end - Clock();
    t0 = std::min(std::max(t0, from), to);
    float dur = std::min(t1 - t0, to), lead = h.speed > 0.f ? std::min(std::min(h.radius / h.speed, dur), g_f.S.fCombatThreatCollisionMaximumMoveTime) : 0.f;
    if (dur < 0.f)
        dur = 0.f;
    float a[3], u[3], s;
    for (int i = 0; i < 3; ++i)
    {
        a[i] = h.at[i] + (h.length > 0.f ? 0.f : h.way[i] * h.speed * (lead + t0));
        u[i] = h.way[i] * (h.length > 0.f ? h.length : h.speed * std::max(dur - lead, 0.f));
    }
    if (Between(a, u, p, mv, s) > h.radius + body)
        return false;
    float z = a[2] + u[2] * s;
    return z > p[2] - h.radius && z < p[2] + 128.f + h.radius;
}
// 0x1410a8f90 and its siblings: the damage that would strike there, against his health
float ThreatScore(void* a, const float* p, const float* mv, float body, float t0, float t1, UInt32 ignore = 0)
{
    float sum = 0.f;
    for (auto& t : g_threats)
        if (t.first != ignore && t.second.owner != FormID(a) && Strikes(t.second, p, mv, body, t0, t1))
            sum += t.second.damage;
    return sum / std::max(mv::AV(a, 16), 1.f);
}
inline float ThreatScore(void* a, const float* p, float body, float t0, float t1, UInt32 ignore = 0)
{
    float none[3] = {0.f, 0.f, 0.f};
    return ThreatScore(a, p, none, body, t0, t1, ignore);
}
bool Notices(void* a, const Threat& h)  // CheckDetection 0x1410a75d0, a blast's 0x1410a7740
{
    float dx = h.at[0] - Pos(a)[0], dy = h.at[1] - Pos(a)[1];
    if (h.kind == Threat::kBlast)
    {
        if (Clock() < h.start)
            return false;
        if (Dist(h.at, Pos(a)) <= g_f.S.fCombatThreatExplosionDetectionDistance)
            return true;
    }
    return fabsf(remainderf(atan2f(dx, dy) - Rot(a)[2], 6.2831853f)) < g_f.S.fCombatThreatViewCone * .5f / kRad2DegF;
}

void ThreatFrame()  // CombatThreatMap::UpdateThreats 0x1410a7ae0 and AddThreat 0x1410a7e90
{
    std::vector<Shot> shots;
    EnterCriticalSection(&g_cs);
    shots.swap(g_shotsNew);
    LeaveCriticalSection(&g_cs);
    float now = Clock();
    static float before = 0.f;
    float dt = now - before;
    before = now;
    for (const Shot& s : shots)
    {
        bool fast = (s.flags & 1) || s.speed > g_f.S.fCombatThreatLOFSpeedThreshold, fuse = (s.flags & 6) == 6;
        if (fuse || s.damage <= 0.f)
            continue;  // New Vegas's map has it
        Threat h = {};
        h.kind = fast ? Threat::kFire : Threat::kProjectile;
        h.key = fast ? s.shooter : s.proj, h.owner = s.shooter;
        memcpy(h.at, s.at, 12);
        h.way[0] = sinf(s.yaw) * cosf(s.pitch), h.way[1] = cosf(s.yaw) * cosf(s.pitch), h.way[2] = -sinf(s.pitch);
        h.radius = g_f.S.fCombatThreatBufferRadius;  // and the projectile's own, which New Vegas's have none of
        h.damage = s.damage, h.start = now;
        h.still = fast;
        h.length = fast ? std::min(s.range, g_f.S.fCombatThreatLOFMaxLength) : 0.f;
        h.speed = fast ? 0.f : s.speed;
        h.end = now + (fast ? g_f.S.fCombatThreatLOFExpireTime : g_f.S.fCombatThreatProjectileMaxDistance / std::max(s.speed, 1.f));
        g_threats[h.key] = h;
    }
    if (char* cm = *(char**)0x011F1958; char* m = cm ? ((char*(__thiscall*)(void*))0x00825c00)(cm) : nullptr)
    {
        ((void(__thiscall*)(void*))0x00aa5ff0)(m + 0x10);
        struct Item
        {
            Item* next;
            UInt32 key;
            char* t;
        };
        Item** table = At<Item**>(m, 8);
        for (UInt32 i = 0, n = At<UInt32>(m, 0xC) && table ? At<UInt32>(m, 4) : 0; i < n; ++i)
            for (Item* e = table[i]; e; e = e->next)
            {
                void* ref = At<void*>(e->t, 0);
                if (!ref || LookupForm(e->key) != ref)
                    continue;
                auto it = g_threats.find(e->key);
                bool old = it != g_threats.end();
                Threat h = old ? it->second : Threat();
                float* p = Pos(ref);
                if (old && dt > 0.f && dt < 1.f)
                {
                    float v[3] = {(p[0] - h.at[0]) / dt, (p[1] - h.at[1]) / dt, (p[2] - h.at[2]) / dt};
                    h.speed = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
                    for (int k = 0; k < 3; ++k)
                        h.way[k] = h.speed > 1.f ? v[k] / h.speed : 0.f;
                    if (h.speed < 1.f)
                        h.speed = 0.f;
                }
                h.kind = Threat::kBlast, h.key = e->key;
                int ft = FormType(ref);
                void* who = ft >= 0x3D && ft <= 0x40 ? At<void*>(ref, 0xFC) : nullptr;  // a projectile's shooter (set in 0x009bbef0)
                h.owner = who ? FormID(who) : 0;
                memcpy(h.at, p, 12);
                h.start = At<float>(e->t, 8), h.end = At<float>(e->t, 0xC), h.damage = At<float>(e->t, 0x10);
                // how far it reaches: New Vegas asks where its damage has fallen to 10 (0x009A52F0), Fallout 4 to 20 (0x1410a97d0); both lose
                // it with the square of the distance (0x006479A0, 0x140660b60)
                float nv = 1.f - *(float*)(0x011CF3F0 + 4) / std::max(h.damage, 1.f), f4 = 1.f - g_f.S.fCombatThreatExplosionMinimumDamage / std::max(h.damage, 1.f);
                h.radius = f4 > 0.f && nv > .01f ? At<float>(e->t, 4) * sqrtf(f4 / nv) : 0.f;
                if (h.radius <= g_f.S.fCombatThreatExplosionMinimumRadius)
                    continue;
                h.radius += g_f.S.fCombatThreatBufferRadius;
                h.length = 0.f, h.still = false;
                g_threats[e->key] = h;
            }
        ((void(__thiscall*)(void*))0x00aa62c0)(m + 0x10);
    }
    for (auto it = g_threats.begin(); it != g_threats.end();)
    {
        Threat& h = it->second;
        void* ref = LookupForm(h.key);
        if (h.kind == Threat::kProjectile && ref)
            memcpy(h.at, Pos(ref), 12);
        bool done = now > h.end || (h.kind != Threat::kFire && h.kind != Threat::kSwing && !ref);
        if (done && g_probe && h.kind == Threat::kBlast)
            for (auto& f : g_fights)
                fprintf(g_probe, "blast\t%u\t%.1f\t%08X\t%08X\t%.0f\t%.0f\t%08X\n", g_frame, NowMs(), f.second->id, h.key, Dist(h.at, Pos(f.first)), h.radius, h.owner);
        it = done ? g_threats.erase(it) : std::next(it);
    }
}

void Fight::Threats()  // UpdateAnticipatedThreats 0x14108db50
{
    // the target swings: CombatThreatMap::AddThreat 0x1410a84d0 from Actor::StartMeleeAttack
    void* w = target ? shot::HeldWeapon(target) : nullptr;
    int k = target && !(w && melee::IsGun(w)) ? ((int(__thiscall*)(void*))0x008a7570)(target) : 0;
    bool swing = k >= 2 && k <= 6;
    if (swing && !swinging)
    {
        Threat h = {};
        h.kind = Threat::kSwing, h.key = h.owner = FormID(target);
        memcpy(h.at, Pos(target), 12);
        h.at[2] += 64.f;
        h.way[0] = sinf(Rot(target)[2]), h.way[1] = cosf(Rot(target)[2]);
        h.length = 128.f + Radius(), h.radius = Radius();  // APPROX(threat-swing): F4 has a cone of the attack's own angle and reach
        h.damage = w ? At<UInt16>(w, 0xA0) : 10.f;
        h.start = h.end = Clock() + CS().fCombatThreatMeleeExpireTime;
        g_threats[h.key] = h;
    }
    swinging = swing;
    if (!threatLook.Over())
        return;
    float last = threatLook.start;
    threatLook.Set(RandRange(CS().fCombatThreatUpdateTimeMin, CS().fCombatThreatUpdateTimeMax));
    if (g_threats.empty())
    {
        ahead.clear();
        return;
    }
    float ahd = CS().fCombatThreatAnticipateTime, mv[3] = {vel[0] * ahd, vel[1] * ahd, 0.f}, sum = 0.f;
    std::vector<Threat> now;
    for (auto& t : g_threats)
        if (t.second.owner != id && Notices(a, t.second) && Strikes(t.second, Pos(a), mv, Radius(), 0.f, ahd))
            now.push_back(t.second), sum += t.second.damage;
    std::sort(now.begin(), now.end(), [](const Threat& x, const Threat& y) { return x.damage > y.damage; });
    threatScore = sum / std::max(mv::AV(a, 16), 1.f);
    bool fresh = now.size() > ahead.size();
    for (size_t i = 0; i < now.size() && !fresh; ++i)
        fresh = now[i].start > last || std::none_of(ahead.begin(), ahead.end(), [&](const Threat& x) { return x.key == now[i].key; });
    ahead.swap(now);
    if (fresh)
    {
        ++g_noticed;
        if (g_probe)
            fprintf(g_probe, "threat\t%u\t%.1f\t%08X\t%d\t%08X\t%.2f\t%.0f\t%.0f\n", g_frame, NowMs(), id, ahead[0].kind, ahead[0].key, threatScore, Dist(ahead[0].at, Pos(a)),
                    ahead[0].damage);
        trees.Fire(f4::event_CombatNewThreatEvent);
    }
}
float Fight::ProcessThreats()  // 0x1410e0000, 0x1410e4c40: the worst one, a blast he already runs from left out
{
    hasDanger = false;
    if (CanMove() == 0.f)
        return 0.f;
    for (const Threat& h : ahead)
    {
        if (h.kind == Threat::kBlast && walkState == 1 && h.start <= fledAt)
            continue;
        danger = h;
        hasDanger = true;
        break;
    }
    return hasDanger;
}
float Fight::CheckShouldEvade()  // 0x1410e0190
{
    return RandRange(0.f, 1.f) <= g_f.EvadeChance(me) && (danger.kind == Threat::kProjectile || danger.kind == Threat::kFire) && walkState == 1 && !lean::Holds(a);
}
float Fight::CheckShouldDodge()  // 0x1410e0360: not in cover; a line of fire only standing still; a swing only with a clip for it
{
    if (RandRange(0.f, 1.f) > g_f.DodgeChance(me) || hasCov)
        return 0.f;
    return danger.kind == Threat::kProjectile || (danger.kind == Threat::kFire && walkState != 1) || (danger.kind == Threat::kSwing && CanDodge());
}
float Fight::CheckShouldAvoid()  // 0x1410e0590
{
    if (danger.kind != Threat::kBlast)
        return 0.f;
    bool go = g_f.AvoidThreatChance(me) >= RandRange(0.f, 1.f);
    if (g_probe)
        fprintf(g_probe, "avoid\t%u\t%.1f\t%08X\t%s\t%.0f\t%.0f\n", g_frame, NowMs(), id, go ? "yes" : "no", Dist(danger.at, Pos(a)), danger.radius);
    return go;
}
float Fight::CheckShouldUseCover()  // 0x1410e06d0: behind a low wall
{
    return (danger.kind == Threat::kProjectile || danger.kind == Threat::kBlast) && lean::Holds(a) && hasCov && cov.kind == aicover::kLow;
}
bool Fight::CanDodge() const { return mv::AV(a, 29) > 0.f && mv::AV(a, 30) > 0.f && dg::Has(a, "left", false); }

struct EvadeThreat : Move  // 0x1410e0b20, 0x1410e15f0: a run that leads along the line of fire bends 20 degrees out of it
{
    bool clip = false;
    static bool Not(Fight& f, const char* why)
    {
        if (g_probe)
            fprintf(g_probe, "noevade\t%u\t%.1f\t%08X\t%s\n", g_frame, NowMs(), f.id, why);
        return false;
    }
    bool Start(Fight& f) override
    {
        const Threat& h = f.danger;
        float v = sqrtf(f.vel[0] * f.vel[0] + f.vel[1] * f.vel[1]), *a = Pos(f.a);
        if (f.walkState != 1 || Dist(a, f.walkTo) <= CS().fCombatEvadeMinPathDistance || v < 1.f)
            return Not(f, f.walkState != 1 ? "not walking" : v < 1.f ? "standing" : "nearly there");
        float m[2] = {f.vel[0] / v, f.vel[1] / v}, flat = sqrtf(h.way[0] * h.way[0] + h.way[1] * h.way[1]);
        if (flat < .01f || fabsf(h.way[0] * m[0] + h.way[1] * m[1]) / flat <= cosf(CS().fCombatEvadeThreatAngle / kRad2DegF))
            return Not(f, "not along the line");
        float none[3] = {0.f, 0.f, 0.f}, wait = CS().fCombatEvadeReactionTime;
        if (!h.still && h.start - Clock() <= wait && h.end >= Clock() && Strikes(h, a, none, f.Radius(), 0.f, wait))
            return Not(f, "too late");
        bool legs = mv::AV(f.a, 29) > 0.f && mv::AV(f.a, 30) > 0.f, into = h.way[0] * m[0] + h.way[1] * m[1] < 0.f;  // running at the shooter
        int side = h.way[1] * (a[0] - h.at[0]) - h.way[0] * (a[1] - h.at[1]) > 0.f, best = -1, blocked = 0, struck = 0;
        float lowest = FLT_MAX, to[2][3];
        for (int n = 0; n < 2; ++n)
        {
            int i = n ? !side : side;
            float k = (i ? 1.f : -1.f) * CS().fCombatEvadeThreatAngle / kRad2DegF, s = sinf(k), c = cosf(k), d = CS().fCombatEvadeDistance;
            float secs = 0.f, least = d * CS().fCombatEvadeMinDistanceMult;
            to[i][0] = a[0] + (m[0] * c + m[1] * s) * d, to[i][1] = a[1] + (m[1] * c - m[0] * s) * d, to[i][2] = a[2];
            bool anim = legs && into && f.EvadeEnds(i != 0, to[i], secs);
            if (anim)
                least = sqrtf((to[i][0] - a[0]) * (to[i][0] - a[0]) + (to[i][1] - a[1]) * (to[i][1] - a[1])) - 1.f;
            if (!nav::Straight(f.a, a, to[i], f.Radius(), least))
            {
                ++blocked;
                continue;
            }
            if (Strikes(h, to[i], none, f.Radius(), 0.f, CS().fCombatEvadeAnticipateThreatTime))
            {
                ++struck;
                continue;
            }
            float go[3] = {to[i][0] - a[0], to[i][1] - a[1], 0.f};
            float score = ThreatScore(f.a, a, go, f.Radius(), 0.f, anim ? secs : Dist(to[i], a) / 360.f, h.still ? h.key : 0);
            if (score < lowest && score <= CS().fCombatEvadeAcceptableThreatScoreMult * f.threatScore)
                lowest = score, best = i, clip = anim;
            if (best >= 0 && lowest <= 0.f)
                break;
        }
        if (best < 0)
            return Not(f, blocked ? "no way" : struck ? "struck there too" : "no better");
        every = 0.f;
        if (clip)
        {
            f.Stop();
            f.EvadePlay(best != 0);
        }
        else
            f.Go(to[best], kRun);
        f.Note(clip ? best ? "evade right" : "evade left" : "evade");
        ++g_evaded;
        return true;
    }
    void Update(f4::Thread& t) override
    {
        if (!clip)
            Move::Update(t);
        else if (!dg::Sliding(g_now->a))
            t.Ascend();
    }
    bool Enough(Fight& f) override { return Dist(Pos(f.a), f.walkTo) < CS().fCombatEvadeRestartPathDistance; }  // the tree picks his way up again
};
struct DodgeThreat : f4::Behavior  // 0x1410e1810, 0x1410e25d0
{
    Tick wait, check;
    bool going = false, clip = false;
    bool Start(Fight& f)
    {
        const Threat& h = f.danger;
        float *a = Pos(f.a), none[3] = {0.f, 0.f, 0.f}, body = f.Radius(), ahead = CS().fCombatDodgeAnticipateThreatTime;
        if (f.walkState == 1 && ThreatScore(f.a, a, body, 0.f, ahead) <= 0.f)  // it's the running that leads into it
        {
            f.Stop();
            f.Note("dodge: stop");
            return true;
        }
        float react = f.walkState == 1 ? CS().fCombatDodgeMovingReactionTime : CS().fCombatDodgeReactionTime;
        if (!h.still && h.start - Clock() <= react && h.end >= Clock() && Strikes(h, a, none, body, 0.f, react))
            return false;  // too late
        float flat = sqrtf(h.way[0] * h.way[0] + h.way[1] * h.way[1]);
        if (flat < .01f)
            return false;
        float hx = h.way[0] / flat, hy = h.way[1] / flat, side[2] = {hy, -hx};
        float off = (a[0] - h.at[0]) * side[0] + (a[1] - h.at[1]) * side[1];  // how far to that side of the line he stands
        int first = fabsf(off) <= body ? RandRange(0.f, 1.f) < .5f : off > 0.f;  // APPROX(ai-direction)
        float best = FLT_MAX, to[2][3], z = Rot(f.a)[2];
        int pick = -1;
        bool pickClip = false, pickRight = false;
        for (int n = 0; n < 2; ++n)
        {
            int i = n ? !first : first;
            float sg = i ? 1.f : -1.f, least = std::max(h.radius - sg * off + body * 2.f, body), x = 0.f, y = 0.f, secs = 0.f;
            bool right = sg * (side[0] * cosf(z) - side[1] * sinf(z)) > 0.f, anim = f.CanDodge() && dg::Ends(f.a, right ? "right" : "left", h.still, x, y, secs);
            if (anim)
                to[i][0] = a[0] + x * cosf(z) + y * sinf(z), to[i][1] = a[1] - x * sinf(z) + y * cosf(z);
            else
            {
                float d = least + CS().fCombatDodgeBufferDistance;
                to[i][0] = a[0] + side[0] * sg * d, to[i][1] = a[1] + side[1] * sg * d;
            }
            to[i][2] = a[2];
            float whole = sqrtf((to[i][0] - a[0]) * (to[i][0] - a[0]) + (to[i][1] - a[1]) * (to[i][1] - a[1]));
            if (!nav::Straight(f.a, a, to[i], body, anim ? whole - 1.f : least) || Strikes(h, to[i], none, body, 0.f, ahead))
                continue;
            float go[3] = {to[i][0] - a[0], to[i][1] - a[1], 0.f}, t = anim ? secs : Dist(to[i], a) / 360.f;
            float score = ThreatScore(f.a, a, go, body, 0.f, t, h.still ? h.key : 0), most = CS().fCombatDodgeAcceptableThreatScoreMult * f.threatScore;
            if (score <= most && t < ahead)
                score += ThreatScore(f.a, to[i], body, 0.f, ahead);
            if (score < best && score <= most)
                best = score, pick = i, pickClip = anim, pickRight = right;
            if (best <= 0.f)
                break;
        }
        if (pick < 0)
            return false;
        going = true;
        f.Stop();
        if ((clip = pickClip))
            going = dg::Play(f.a, pickRight ? "right" : "left", h.still);
        else
            f.Go(to[pick], kRun);
        f.Note(clip ? pickRight ? "dodge right" : "dodge left" : "sidestep out of it");
        ++g_dodged;
        return going;
    }
    void Enter(f4::Thread& t) override
    {
        wait.Set(CS().fCombatDodgeWaitTime);
        if (!g_now->hasDanger || !Start(*g_now))
            Fail(t);
    }
    void Update(f4::Thread& t) override
    {
        Fight& f = *g_now;
        if (going)
        {
            if (!clip && f.walkState == 3)
                return Fail(t);
            if (clip ? dg::Sliding(f.a) : f.walkState == 1)
                return;
            going = false;
            check.Set(CS().fCombatDodgeCheckThreatTime);
        }
        else if (wait.Over())
            t.Ascend();
        else if (check.Over())
        {
            const Threat& h = f.danger;
            if ((Pos(f.a)[0] - h.at[0]) * h.way[0] * h.speed + (Pos(f.a)[1] - h.at[1]) * h.way[1] * h.speed < 0.f)  // it's past him
                return t.Ascend();
            check.Set(CS().fCombatDodgeCheckThreatTime);
        }
    }
    void Exit(f4::Thread&) override
    {
        if (!clip)
            g_now->Stop();
    }
};
struct AvoidThreat : f4::Behavior  // 0x1410e2900, 0x1410e30d0: out of a blast's reach, and wait there for it
{
    Tick wait, check;
    float score = 0.f;
    // where it'll be nearest to him within 2 s; away from there, out of its reach
    bool Straight(Fight& f, float* p) const
    {
        const Threat& h = f.danger;
        float *a = Pos(f.a), v = h.speed * CS().fCombatAvoidThreatCalculateThreatScoreTime, k = 0.f, d[2];
        if (v > 1.f)
            for (int i = 0; i < 3; ++i)
                k += (a[i] - h.at[i]) * h.way[i] / v;
        k = std::max(0.f, std::min(k, 1.f)) * v;
        for (int i = 0; i < 2; ++i)
            d[i] = a[i] - h.at[i] - h.way[i] * k;
        float len = sqrtf(d[0] * d[0] + d[1] * d[1]);
        if (len < .01f)
            return false;
        float clear = std::max(h.radius - len, CS().fCombatAvoidThreatStraightPathMinimumDistance), all = f.Radius() + clear + CS().fCombatAvoidThreatStraightPathBufferDistance;
        p[0] = a[0] + d[0] / len * all, p[1] = a[1] + d[1] / len * all, p[2] = a[2];
        return nav::Straight(f.a, a, p, f.Radius(), clear) && Score(f, p, h.key) < CS().fCombatAvoidThreatThreatScorePercentage * score;
    }
    static float Score(Fight& f, const float* p, UInt32 ignore = 0) { return ThreatScore(f.a, p, f.Radius(), 0.f, CS().fCombatAvoidThreatCalculateThreatScoreTime, ignore); }
    // APPROX(avoid-path): F4's path search takes the way with the least threat along it (CombatPathingGoalPolicyAvoidThreat); this takes the
    // nearest triangle of the navmesh within the same 1,536 units that is safe enough, and the game's own way there
    bool Search(Fight& f, float* p) const
    {
        std::vector<void*> ms;
        float *a = Pos(f.a), best = CS().fCombatAvoidThreatSearchDistance;
        nav::Meshes(f.a, a, best, ms);
        bool found = false;
        for (void* m : ms)
            for (int k = 0; k < nav::Count(m); ++k)
            {
                const UInt16* v = nav::TriOf(m, k);
                float c[3] = {0.f, 0.f, 0.f};
                for (int i = 0; i < 3; ++i)
                    for (int x = 0; x < 3; ++x)
                        c[x] += nav::Vert(m, v[i])[x] / 3.f;
                float d = Dist(c, a);
                if (d < best && fabsf(c[2] - a[2]) < d + 64.f && Score(f, c) < CS().fCombatAvoidThreatThreatScorePercentage * score)
                    best = d, memcpy(p, c, 12), found = true;
            }
        return found;
    }
    bool Path(Fight& f)
    {
        float p[3];
        bool straight = Straight(f, p);
        if (!straight && !Search(f, p))
            return false;
        f.fledAt = Clock();
        f.Go(p, kRun);
        f.Note(straight ? "run from the blast" : "run round the blast");
        check.Set(CS().fCombatAvoidThreatCheckThreatInitialTime);
        wait.Clear();
        return true;
    }
    void Enter(f4::Thread& t) override
    {
        Fight& f = *g_now;
        if (!f.hasDanger)
            return Fail(t);
        score = f.threatScore;
        if (f.walkState == 1)
        {
            float *a = Pos(f.a), sec = CS().fCombatAvoidThreatPathingAnticipateTime, left = Dist(a, f.walkTo), v = sqrtf(f.vel[0] * f.vel[0] + f.vel[1] * f.vel[1]);
            float k = v > 1.f ? std::min(sec, left / v) : 0.f, p[3] = {a[0] + f.vel[0] * k, a[1] + f.vel[1] * k, a[2]}, body = f.Radius();
            if ((f.target && Dist(f.walkTo, Pos(f.target)) <= CS().fCombatAvoidThreatPathingTargetDistance) || ThreatScore(f.a, p, body, 0.f, sec) <= 0.f)
                return Fail(t);  // where he goes is as good
            if (ThreatScore(f.a, a, body, 0.f, sec) <= 0.f)
            {
                f.Stop();
                f.Note("stop short of the blast");
                return t.Ascend();
            }
        }
        if (!Path(f))
        {
            if (g_probe)
                fprintf(g_probe, "avoidno\t%u\t%.1f\t%08X\t%.0f\t%.0f\t%.4f\n", g_frame, NowMs(), f.id, Dist(f.danger.at, Pos(f.a)), f.danger.speed, score);
            return Fail(t);
        }
        ++g_fled;
    }
    void Update(f4::Thread& t) override
    {
        Fight& f = *g_now;
        float enough = CS().fCombatAvoidThreatThreatScorePercentage * score;
        if (wait.On())
        {
            if (!wait.Over() && !check.Over())
                return;
            if (Score(f, Pos(f.a)) >= std::max(enough, 1e-9f))
            {
                if (!Path(f))
                    return t.Ascend();
            }
            else if (wait.Over())
                return t.Ascend();
            check.Set(CS().fCombatAvoidThreatCheckThreatTime);
            return;
        }
        if (f.walkState == 3)
            return Fail(t);
        if (f.walkState != 1)
        {
            wait.Set(CS().fCombatAvoidThreatWaitTime);
            check.Set(CS().fCombatAvoidThreatCheckThreatTime);
            return;
        }
        if (!check.Over())
            return;
        if (Score(f, Pos(f.a)) <= 0.f)
            f.Stop(), wait.Set(CS().fCombatAvoidThreatWaitTime);  // out of it
        else if (Score(f, f.walkTo) >= enough)
            Path(f);
        check.Set(CS().fCombatAvoidThreatCheckThreatTime);
    }
    void Abort(f4::Thread& t) override { t.Ascend(); }
    void Exit(f4::Thread&) override { g_now->Stop(); }
};
struct AvoidThreatCover : f4::Behavior  // 0x1410e3900: stay down behind the low wall when the blast is on its other side
{
    Tick wait;
    void Enter(f4::Thread& t) override
    {
        Fight& f = *g_now;
        const Threat& h = f.danger;
        // APPROX(avoid-cover-trajectory): F4 works out where the throw comes down
        if (!f.hasCov || !lean::Holds(f.a) || (h.at[0] - f.cov.o[0]) * f.cov.wall[0] + (h.at[1] - f.cov.o[1]) * f.cov.wall[1] <= 0.f)
            return Fail(t);
        bool down = lean::Phase(f.a) == 0;
        f.Lean(false);
        wait.Set(down ? CS().fCombatAvoidThreatCoverHideWaitTime : CS().fCombatAvoidThreatCoverWaitTime);
        f.Note("stay down");
    }
    void Update(f4::Thread& t) override
    {
        if (wait.Over())
            t.Ascend();
    }
};
