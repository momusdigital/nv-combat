// explosion.h: what Fallout 4 does after a hit that New Vegas does differently (12 Dec 2026, from the creator's F4 run d
// and the code; JOURNAL 12 Dec, audit/AUDIT.md gaps 6 and 10). Included by nvcombat.cpp after hitreact.h; shot.h's
// HitMeHook calls Pre before Actor::HitMe and Post after it, and hr::Frame calls Load.
//
// 1. The cripple reaction. Fallout 4's Actor::DoHitMe (0x140e01630): when the hit takes a limb from working to crippled and
//    the actor can move, it remembers it; the hit's own stagger (step 5: an explosion's, a melee weapon's) goes first, and
//    only after it Actor::Stagger(actor, 4, ActionLimbCritical, hit), which a stagger already begun refuses. Gun hits
//    included. Here the same order: on an NPC the body part flinch (hitreact.h), on the player the large stagger. The
//    crossing is noted where the limb's condition changes (downed.h DamageHook), so NV Ballistics' blasts, which apply it
//    before Actor::HitMe starts, count too. [Combat] bCrippleStagger=0 turns it off.
// 2. Explosion stagger. Fallout 4: HitData::InitializeExplosionData -> CombatFormulas::CalcExplosionStagger: an
//    explosion staggers whoever it hits when its power there is over fCombatExplosionStaggerPowerThreshold 0.25, at
//    the explosion's own stagger (EXPL DATA +60) through CalcStagger with no attacker (level 1 whoever threw it: +1 -
//    target level, 0-4; so a magnitude 1 explosion staggers nobody over level 1), played as
//    a StaggerEffect (seen on f4c run b: a missile staggered the player and a raider at 1). Here: the hit's source is an
//    explosion reference (form type 0x3A, its base a BGSExplosion, type 0x51) in plugin/NVCombatExplosions.tsv
//    (weapons/make_explosions.py: each New Vegas weapon explosion's Fallout 4 counterpart, e.g. frag 1, plasma 2,
//    Fat Man 2): magnitude = CalcStagger(nobody, target, its F4 stagger) when the power is over 0.25. [Combat]
//    bExplosionStaggerLevels=1 counts the thrower's level instead (this mod's rule until 24 Dec).
//    The power is F4's CalcExplosionPower (0x140660af0): 1 inside the inner radius, falling as 1 - t^2 to the outer one; the inner
//    radius is the F4 counterpart's share of New Vegas's own radius (a fifth to two fifths; 25 Dec). The damage falls off as
//    New Vegas has it (1 - (distance / radius)^2, Explosion::ProcessHits 0x009b00a0). Explosions not in the table
//    (cars, barrels, creatures, scripted) keep the old path. [Combat] bExplosionStagger=0 turns it off.
// 3. Explosion knockdowns. New Vegas: Explosion::ProcessHits knocks a living actor down when its explosion's flags have
//    0x4 (always) or 0x8 (by formula: 0x00646400, the hit doesn't kill and takes over fKnockdownBaseHealthThreshold 75%
//    of base health, or over fKnockdownCurrentHealthThreshold 50% of current health and wins a roll of 0.3 x damage /
//    (10 x Agility), at most fKnockdownChance 0.25). Fallout 4: Explosion::ProcessTargets (0x140fad9b0) reads the
//    same two bits (BGSExplosion +0x134); its frag grenades, mines, missiles and Fat Man have neither (never), and run d
//    saw no knockdown in 33 explosion hits. Here: at load each table row's explosion (BGSExplosion +0x74 data, flags
//    +0x88) is set to ask the formula, and the formula's one call is ours (KnockHook): F4's mode 1 always, 2 its
//    CheckKnockdown (0x140660500: New Vegas's with a constant 50 where that has 10 x Agility), 3 everyone but the player
//    (the Nuka grenade), and only when the power there is over 0.15. [Combat] bF4ExplosionKnockdown=0: New Vegas's own.
//
// Hook sites taken: 0x009b0820 (Explosion::ProcessHits' call of the knockdown formula 0x00646400). Game functions called: LookupFormByID 0x004839c0.
#pragma once

namespace xp
{
struct Row { int knockdown, stagger; float inner; };  // inner: the radius of full power, of the outer one
// CombatFormulas::CalcExplosionPower 0x140660af0
inline float Power(float inner, float outer, float d)
{
    if (inner >= d)
        return 1.f;
    if (outer < d)
        return 0.f;
    const float t = (d - inner) / (outer - inner);
    return 1.f - t * t;
}
std::map<UInt32, Row> g_table;  // BGSExplosion form id -> F4 knockdown mode and stagger
std::vector<std::pair<std::string, Row>> g_pending;  // rows whose file isn't resolved yet
bool g_read = false, g_cripple = true, g_stagger = true, g_knock = true, g_levels = false;
UInt32 g_rows = 0, g_flagsSet = 0, g_cripples = 0, g_explStaggers = 0;
float g_before[6];  // the hit actor's limb conditions before HitMe
void* g_preActor = nullptr;
bool g_hooked = false;
UInt32 g_knockNext = 0x00646400, g_knocks = 0;
// the table explosion whose hit an actor just took (Post), for the knockdown formula that comes right after it
struct { void* actor; UInt32 frame; int mode; float power; } g_blast = {nullptr, 0, 0, 0.f};

void ApplyFlags(UInt32 id, const Row& r)
{
    void* form = ((void*(__cdecl*)(UInt32))0x004839c0)(id);
    if (!form || *(UInt8*)((char*)form + 0x04) != 0x51)
        return;
    if (g_knock && (g_hooked || r.knockdown != 3))
    {
        UInt32& flags = *(UInt32*)((char*)form + 0x88);  // BGSExplosion Data (+0x74) iFlags (+0x14)
        flags = (flags & ~0xCu) | (!r.knockdown ? 0u : g_hooked || r.knockdown == 2 ? 0x8u : 0x4u);
        ++g_flagsSet;
    }
}

// once the game's data is in (hr::Frame, each frame until every row resolved): the table, and the knockdown bits
void Load()
{
    if (!g_read)
    {
        g_read = true;
        g_cripple = IniBool("Combat", "bCrippleStagger", true);
        g_stagger = IniBool("Combat", "bExplosionStagger", true);
        g_knock = IniBool("Combat", "bF4ExplosionKnockdown", true);
        g_levels = IniBool("Combat", "bExplosionStaggerLevels", false);
        std::string path = g_dir + "Data\\NVSE\\Plugins\\NVCombatExplosions.tsv";
        FILE* f = fopen(path.c_str(), "r");
        if (!f)
        {
            Log("explosions: no table at %s; New Vegas's explosions stay", path.c_str());
            return;
        }
        char line[512];
        while (fgets(line, sizeof line, f))
        {
            if (line[0] == '#' || line[0] == 'n')
                continue;
            char* t1 = strchr(line, '\t');
            char* t2 = t1 ? strchr(t1 + 1, '\t') : nullptr;
            if (!t2)
                continue;
            const char* t7 = t2;  // the last of eight columns
            for (int i = 2; i < 7 && t7; ++i)
                t7 = strchr(t7 + 1, '\t');
            g_pending.push_back({std::string(line, t1), {atoi(t1 + 1), atoi(t2 + 1), t7 ? (float)atof(t7 + 1) : 0.f}});
        }
        fclose(f);
    }
    if (g_pending.empty())
        return;
    std::vector<std::pair<std::string, Row>> left;
    for (auto& p : g_pending)
    {
        UInt32 id = ResolveTableKey(p.first);
        if (!id)
        {
            left.push_back(p);
            continue;
        }
        g_table[id] = p.second;
        ApplyFlags(id, p.second);
        ++g_rows;
    }
    bool done = left.empty() || left.size() == g_pending.size();
    g_pending.swap(left);
    if (done)
    {
        Log("explosions: %u rows, knockdown flags set on %u (%s), %u not loaded; cripple stagger %s, explosion stagger %s",
            g_rows, g_flagsSet, g_knock ? "F4's" : "off", (unsigned)g_pending.size(), g_cripple ? "on" : "off",
            g_stagger ? "on" : "off");
        g_pending.clear();  // files not in the load order: their rows stay out
    }
}

// CombatFormulas::CheckKnockdown (F4 0x140660500), its settings New Vegas's own: fKnockdownBaseHealthThreshold,
// fKnockdownCurrentHealthThreshold, fKnockdownDamageMult 0.3 and Base 0, fKnockdownChance 0.25
bool CheckKnockdown(void* actor, int damage)
{
    float now = mv::AV(actor, 16);
    if (!(now > 0.f) || !(now - damage > 0.f))
        return false;
    void* owner = (char*)actor + 0xA4;
    float base = ((float(__thiscall*)(void*, int))(*(UInt32**)owner)[1])(owner, 16);
    if (base > 0.f && damage / base * 100.f > 75.f)
        return true;
    if (!(damage / now * 100.f > 50.f))
        return false;
    return rand() % 1000 < (int)(std::min(0.25f, 0.3f * damage / 50.f) * 1000.f);
}
bool __cdecl KnockHook(void* owner, int damage)
{
    void* actor = owner ? (char*)owner - 0xA4 : nullptr;
    if (!actor || g_blast.actor != actor || g_blast.frame != g_frame)
        return ((bool(__cdecl*)(void*, int))g_knockNext)(owner, damage);
    int mode = g_blast.mode;
    g_blast.actor = nullptr;
    bool down = g_blast.power > 0.15f && (mode == 1 || (mode == 3 && actor != Player()) || (mode == 2 && CheckKnockdown(actor, damage)));
    g_knocks += down;
    return down;
}
bool Install()
{
    g_hooked = HookCall(0x009b0820, 0x00646400, (void*)&KnockHook, &g_knockNext);
    return g_hooked;
}

float Cond(void* actor, int av)
{
    void* owner = (char*)actor + 0xA4;  // ActorValueOwner, vtable +0x0C the current value
    return ((float(__thiscall*)(void*, int))(*(UInt32**)owner)[3])(owner, av);
}

void Pre(void* actor, void* hit)
{
    g_preActor = actor;
    for (int i = 0; i < 6; ++i)
        g_before[i] = Cond(actor, 25 + i);
    if (actor == Player())
    {
        cam::g_deferStagger = true;
        cam::g_deferred = -1;
        cam::g_deferredBy = nullptr;
    }
}

// the explosion reference that made this hit, if any (its base a BGSExplosion)
void* ExplosionOf(void* hit)
{
    void* src = *(void**)((char*)hit + 0x08);
    if (!src || *(UInt8*)((char*)src + 0x04) != 0x3A)
        return nullptr;
    void* base = *(void**)((char*)src + 0x20);
    return base && *(UInt8*)((char*)base + 0x04) == 0x51 ? src : nullptr;
}

// after HitMe: true when this hit got its stagger here (then shot.h plays no flinch for it)
bool Post(void* actor, void* hit, bool play)
{
    bool player = actor == Player();
    int deferred = player ? cam::g_deferred : -1;
    void* deferredBy = player ? cam::g_deferredBy : nullptr;
    if (player)
        cam::g_deferStagger = false;
    bool same = g_preActor == actor;
    g_preActor = nullptr;
    void* attacker = *(void**)hit;
    bool alive = mv::AV(actor, 16) > 0.f;
    // the limb this hit crippled (step 3 of DoHitMe): before against after, or noted earlier in this very frame
    bool limb = false;
    if (alive && g_cripple)
    {
        for (int i = 0; i < 6 && same; ++i)
            limb = limb || (g_before[i] > 0.f && Cond(actor, 25 + i) <= 0.f);
        limb = limb || (dn::g_crippled.actor == actor && dn::g_crippled.frame == g_frame);
    }
    if (dn::g_crippled.actor == actor)
        dn::g_crippled.actor = nullptr;
    int mag = -1;
    void* ex = g_stagger && alive ? ExplosionOf(hit) : nullptr;
    if (ex)
    {
        void* base = *(void**)((char*)ex + 0x20);
        auto it = g_table.find(FormID(base));
        if (it != g_table.end())
        {
            float r = *(float*)((char*)base + 0x7C);  // Data.fRadius
            float* a = Pos(actor), *e = Pos(ex);
            float dx = a[0] - e[0], dy = a[1] - e[1], dz = a[2] - e[2];
            float d = sqrtf(dx * dx + dy * dy + dz * dz);
            float power = r > 0.f ? Power(it->second.inner * r, r, d) : 0.f;
            g_blast = {actor, g_frame, it->second.knockdown, power};
            mag = power > 0.25f ? cam::CalcStagger(g_levels ? attacker : nullptr, actor, it->second.stagger) : 0;
            if (mag > 0)
                ++g_explStaggers;
            if (g_probe)
                fprintf(g_probe, "explstagger\t%u\t%.1f\t%08X\t%08X\t%.3f\t%d\n", g_frame + 1, NowMs(), FormID(actor),
                        FormID(base), power, mag);
        }
    }
    if (player)
    {
        if (limb)
            ++g_cripples;
        int own = mag >= 0 ? mag : deferred;
        if (limb && own <= 0)
            own = 4;
        cam::PlayerStagger(own, mag >= 0 || limb ? attacker : deferredBy);
        return own > 0;
    }
    if (g_probe && (mag > 0 || limb))
        fprintf(g_probe, "xpstagger\t%u\t%.1f\t%08X\t%d\t%d\n", g_frame + 1, NowMs(), FormID(actor), mag, limb);
    if (mag > 0 && hr::Queue(actor, hit, play, mag, false))
        return true;
    if (limb)
    {
        ++g_cripples;
        hr::Queue(actor, hit, play, 4, true);
    }
    return mag > 0 || limb;
}

#ifdef NC_TESTBUS
// test bus: "nc explosions": the table and the counts
int Verb(const std::vector<std::string>& t)
{
    if (t[1] != "explosions")
        return 0;
    void* frag = ((void*(__cdecl*)(UInt32))0x004839c0)(0x000179DA);  // GrenadeFragExplosion
    modlab::Out("explosions: %u rows, flags set %u (%s); cripple staggers %u (%s), explosion staggers %u (%s); frag "
                "explosion flags %X", g_rows, g_flagsSet, g_knock ? "F4's" : "off", g_cripples, g_cripple ? "on" : "off",
                g_explStaggers, g_stagger ? "on" : "off", frag ? *(UInt32*)((char*)frag + 0x88) : 0xFFFFFFFF);
    return 1;
}
#endif
}  // namespace xp
