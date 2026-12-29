// aithrow.h: Fallout 4's people throw their grenades with the gun still in the hand (25 Dec 2026; v2/PLAN.md C9). Included in ai.h, main
// thread. The Grenade tree (0x140888760) runs in the second of the two equipment slots, next to the gun's:
//   every 0.5 s, on CalcThrowChance (0x140887680), a throw (0x140887ca0); at a target who has gone out of sight, a flush (0x140887fb0);
//   else at several of his enemies who stand close together (0x1408881D0)
// New Vegas's own throwers put the gun away and take the grenade out; here nothing is equipped: F4's clip (WPNGrenadeThrow, its own times
// for the hand and the release), and New Vegas's projectile from the left hand (melee.h's way for the player).
#pragma once

struct ThrowClip
{
    float hand = 0.f, away = 0.f, over = 0.f;  // seconds into the clip: weaponAttach.2, weaponFire.2, the end
    std::string kf;
};
const ThrowClip* ClipOfThrow(void* a)
{
    static std::map<std::string, ThrowClip> clips;
    std::string g = stg::Grip(a);
    auto it = clips.find(g);
    if (it == clips.end())
    {
        ThrowClip c;
        c.kf = "characters\\_male\\nvcombat\\throw\\" + g + "\\wpngrenadethrow.kf";
        if (FILE* f = dn::Have(c.kf.c_str()) ? fopen(("Data\\meshes\\" + c.kf.substr(0, c.kf.size() - 3) + ".tsv").c_str(), "r") : nullptr)
        {
            if (fscanf(f, "%f %f %f", &c.hand, &c.away, &c.over) != 3)
                c.over = 0.f;
            fclose(f);
        }
        it = clips.emplace(g, c).first;
    }
    return it->second.over > 0.f ? &it->second : nullptr;
}
std::map<void*, float> g_groupThrow;  // F4's group blackboard: when anyone of the group last threw
UInt32 g_thrown = 0;

void* Fight::Grenade() const  // a thrown weapon that explodes; F4's CombatInventory takes the best, New Vegas's people carry one kind
{
    for (melee::ListNode* n = melee::InventoryEntries(a); n; n = n->next)
    {
        void* f = n->item && melee::EntryCount(n->item) > 0 ? melee::EntryForm(n->item) : nullptr;
        if (!f || !melee::IsThrown(f) || melee::WeaponType(f) != 10)
            continue;
        void* proj = At<void*>(f, 0x118);
        if (proj && At<void*>(proj, 0x84))
            return f;
    }
    return nullptr;
}
float Fight::EquipSlotCount() { return Grenade() && ClipOfThrow(a) ? 2.f : 1.f; }
int Fight::Slot() const  // which of the two this thread runs in: the parallel's own children, in order
{
    for (const f4::Thread* t = trees.now; t; t = t->parent)
        if (auto it = slots.find(t->id); it != slots.end())
            return it->second;
    return 0;
}
float Fight::GetWeaponType(float) { return Slot() ? 3.f : 2.f; }  // a grenade; a gun
float Fight::Grenade_CalcThrowChance()  // 0x140887680
{
    const auto& S = CS();
    bool first = lastThrow == -FLT_MAX;
    float past = first ? Clock() - began : Clock() - lastThrow, lo = S.fCombatRangedGrenadeThrowChanceMultTimeMin, hi = S.fCombatRangedGrenadeThrowChanceMultTimeMax;
    float from = first ? S.fCombatRangedGrenadeThrowChanceMultInitial : S.fCombatRangedGrenadeThrowChanceMultMin;
    float k = std::max(0.f, std::min((past - lo) / (hi - lo), 1.f));
    float c = (S.fCombatRangedGrenadeThrowChanceMin + (S.fCombatRangedGrenadeThrowChanceMax - S.fCombatRangedGrenadeThrowChanceMin) * g_f.Off(me)) *
              (from + (S.fCombatRangedGrenadeThrowChanceMultMax - from) * k);
    if (lean::Holds(a))
        c *= S.fCombatRangedGrenadeThrowChanceMultCover;
    return c * S.fCombatRangedGrenadeThrowChanceMultLimited;  // he uses up what he carries, as New Vegas's people do
}
float Fight::TargetBeyondThrowRange() { return dist > ThrowRange(); }
float Fight::ThrowRange() const
{
    void* g = Grenade();
    void* proj = g ? At<void*>(g, 0x118) : nullptr;
    return proj ? ((float(__cdecl*)(void*, float))0x009a7f00)(proj, 0.f) : 0.f;  // speed squared over gravity
}

struct ThrowGrenade : f4::Behavior  // 0x140887ca0, 0x140887e30; the flush 0x140887fb0; at a group 0x1408881D0
{
    bool flush, many, away = false;
    double began = 0.;
    const ThrowClip* clip = nullptr;
    void* gren = nullptr;
    float to[3];
    explicit ThrowGrenade(bool flush, bool many = false) : flush(flush), many(many) {}

    // CombatBehaviorGrenadeThrowAtGroup 0x1408881D0: enemies his group knows of, all in the blast, and nothing between it and them. Three
    // against the player or anyone who fights from beyond 512, two against one with a blade
    bool Group(Fight& f, void* gren) const
    {
        enum { kMin = 2, kMax = 3 };  // iCombatRangedGrenadeThrowAtGroupTargetCountMin, ...Max
        const auto& S = CS();
        void *all = f.Group(), *proj = At<void*>(gren, 0x118), *w = shot::HeldWeapon(f.target);
        if (!all)
            return false;
        // CalcExplosionPowerDistance 0x140660B30, by New Vegas's fall-off (1 - (d / radius)^2: no inner radius; its DATA is read to +0x74, 0x004FB302)
        float r = At<float>(At<void*>(proj, 0x84), 0x7C) * sqrtf(1.f - S.fCombatRangedGrenadeExplosionRadiusPower);
        unsigned n = ((UInt32(__thiscall*)(void*))0x005a4320)(all), others = (f.target == ::nc::Player() || (w && At<UInt8>(w, 0xF4) > 2) ? kMax : kMin) - 1, hit = 0;
        if (g_probe)
            fprintf(g_probe, "aigroupthrow\t%u\t%.1f\t%08X\t%u\t%u\t%.0f\n", g_frame, NowMs(), f.id, n, others + 1, r);
        if (n <= others || r <= S.fCombatRangedGrenadeThrowAtGroupMinExplosionRadius)
            return false;
        float when = clip->away + f.dist / std::max(At<float>(proj, 0x68), 1.f), from[3] = {f.to[0], f.to[1], f.to[2] + 10.f};
        for (unsigned i = 0; i < n && hit < others; ++i)
        {
            void* who = *((void**(__thiscall*)(void*, UInt32))0x009871c0)(all, i);
            if (!who || who == f.target)
                continue;
            float* p = Pos(who);
            auto b = nav::g_bodies.find(who);
            float at[3] = {p[0], p[1], p[2]};
            if (b != nav::g_bodies.end())
                at[0] += b->second.v[0] * when, at[1] += b->second.v[1] * when;
            if (Dist(at, f.to) >= r)
                continue;
            at[2] += 64.f;  // the middle of the body
            hit += Sees(who, from, at);
        }
        return hit >= others;
    }

    static void Hand(void* a, float* p)
    {
        memcpy(p, Pos(a), 12);
        p[2] += 100.f;
        void* r = hr::Root3D(a);
        if (void* n = r ? cam::FindNode(r, "Bip01 L Hand") : nullptr)
            memcpy(p, cam::WorldPos(n), 12);
    }
    // a throw that gets there: New Vegas's own solver (0x009a7670, cdecl: thrower, target, projectile, from, at, the target's way, high arc
    // in/out, where to aim out, farthest). The high arc is a slower throw in New Vegas and not used: APPROX(grenade-high-arc)
    bool Aim(Fight& f, float* aim)
    {
        struct P
        {
            float x, y, z;
        };
        float h[3], *v = Pos(f.a);
        Hand(f.a, h);
        if (!away)
            h[0] = v[0], h[1] = v[1], h[2] = v[2] + 110.f;  // where the hand will be: up at the head
        UInt8 high = 0;
        P out = {0.f, 0.f, 0.f};
        bool ok = ((bool(__cdecl*)(void*, void*, void*, P, P, P, UInt8*, P*, float))0x009a7670)(
            f.a, f.target, At<void*>(gren, 0x118), P{h[0], h[1], h[2]}, P{to[0], to[1], to[2] + 40.f}, P{0.f, 0.f, 0.f}, &high, &out, 8192.f);
        aim[0] = atan2f(out.x - h[0], out.y - h[1]);
        aim[1] = -atan2f(out.z - h[2], sqrtf((out.x - h[0]) * (out.x - h[0]) + (out.y - h[1]) * (out.y - h[1])));
        return ok && !high;
    }
    void Enter(f4::Thread& t) override
    {
        Fight& f = *g_now;
        const auto& S = CS();
        float sinceMe = Clock() - f.lastThrow, wait = S.fCombatRangedGrenadeThrowDelay, group = Clock(), aim[2];
        if (auto it = g_groupThrow.find(At<void*>(f.ctl, 0x80)); it != g_groupThrow.end())
            group -= it->second;
        else
            group = FLT_MAX;
        gren = f.Grenade(), clip = ClipOfThrow(f.a);
        if (!gren || !clip || !f.target || !WeaponDrawnNC(f.a) || Busy(f.a) || f.Firing() || f.Reloading() || lean::Holds(f.a) || dg::Sliding(f.a))
            return Fail(t);  // APPROX(grenade-cover): in cover F4 has clips for each edge
        memcpy(to, f.to, 12);
        if (flush)
        {
            if (f.seen || sinceMe <= S.fCombatRangedGrenadeFlushTargetDelay || Clock() - f.seenAt >= S.fCombatRangedGrenadeFlushTargetLastSeenTime ||
                f.seenAt <= f.lastThrow || group < S.fCombatRangedGrenadeFlushTargetGroupDelay)
                return Fail(t);
        }
        else if (sinceMe < wait || group < std::min(wait, S.fCombatRangedGrenadeThrowGroupDelay) || !f.seen || (many && !Group(f, gren)))
            return Fail(t);
        float face = remainderf(atan2f(to[0] - Pos(f.a)[0], to[1] - Pos(f.a)[1]) - Rot(f.a)[2], 6.2831853f);
        if (f.dist < S.fCombatRangedGrenadeThrowMinimumRange + f.Radius() || f.dist > f.ThrowRange() + f.Radius() ||
            fabsf(face) * kRad2DegF > S.fCombatRangedGrenadeProjectileFiringArc || !Aim(f, aim))
            return Fail(t);
        f.Hold();
        f.throwing = true;
        f.lastThrow = g_groupThrow[At<void*>(f.ctl, 0x80)] = Clock();
        began = NowMs();
        g_console->RunScriptLine2(("PlayAnimationPath \"" + clip->kf + "\" 0").c_str(), (TESObjectREFR*)f.a, true);
        f.Note(flush ? "flush him out" : many ? "throw at a group" : "throw");
    }
    void Update(f4::Thread& t) override
    {
        Fight& f = *g_now;
        float now = (float)((NowMs() - began) / 1000.0);
        if (Busy(f.a) && !away)
            return Fail(t);  // hit out of it
        if (!away && now >= clip->away)
        {
            away = true;
            float aim[2], h[3];
            if (f.seen)
                memcpy(to, f.to, 12);
            Aim(f, aim);  // from the hand as it is
            Hand(f.a, h);
            void* p = ((void*(__cdecl*)(void*, void*, void*, void*, float, float, float, float, float, void*, int, int, int, float, float, void*))0x009bca60)(
                At<void*>(gren, 0x118), f.a, nullptr, gren, h[0], h[1], h[2], aim[0], aim[1], nullptr, 0, 0, 0, 0.f, 0.f, nullptr);
            ((void*(__thiscall*)(void*, void*, void*, UInt32, UInt32, UInt32, void*, UInt32, UInt32, UInt32, UInt32))((*(void***)f.a)[0x5F]))(
                f.a, gren, nullptr, 1, 0, 0, nullptr, 0, 0, 1, 0);
            ++g_thrown;
            if (g_probe)
                fprintf(g_probe, "aithrow\t%u\t%.1f\t%08X\t%08X\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\t%.0f\n", g_frame, NowMs(), f.id, p ? FormID(p) : 0, h[0], h[1], h[2], to[0],
                        to[1], to[2], f.dist);
        }
        if (now >= clip->over)
            t.Ascend();
    }
    void Exit(f4::Thread&) override { g_now->throwing = false; }
};
