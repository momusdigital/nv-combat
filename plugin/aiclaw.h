// aiclaw.h: deathclaws that decide as Fallout 4's (25 Dec 2026; v2/design/DEATHCLAWS.md 4, v2/PLAN.md E4 to E6).
//
// Fallout 4's own trees on ai.h's runner, like its people: the melee tree for the swings, the avoid-threat tree for the evades, and its
// charging tree in place of the close one (csDeathclaw's flag, UpdateCurrentCombatStyle 0x14089ea60). What acts is New Vegas's: its
// move procedure, its attack groups (Pawn::TryAttack 0x008935F0), its hits and damage. What it shares with people who fight close is aiclose.h.
//
// Never run with Fallout 4's own data, so not here: charging past, side-swipe runs (their chances are 0) and the area attack (its idle
// never passes). Not here for want of the parts: throwing cars, the paired kills.
//
// Hook sites taken: 0x0089C2E0 (a hit's twitch); aiclose.h's 0x008991E2. NV Destruction's are 0x008997BC, 0x008997E4 and 0x009CC307.
#pragma once

namespace claw
{
using ai::Clock;
using ai::Tick;
bool g_fight = true, g_evade = true, g_roar = true, g_react = true, g_deaths = true, g_tail = false;  // [Deathclaw] bBehaviour, bEvade, bRoar, bReactions, bDeaths, bTailCombo

using cq::Swing;
using cq::Bearing;
using cq::ScaleOf;
using cq::Turn;
// DeathclawRace's attack data (ATKD, Fallout4.esm); attacks.tsv, beside the clips, has the lengths, hit times and ways. The last flag: it turns
// to him while it swings (DeathclawEverything.hkx: bAllowRotation in the three power attacks; the side swipes aren't driven by their clip)
std::vector<Swing> g_swings = {
    {"AttackLeft", "", "", "AttackLeft", 1.f, 0.f, 35.f, 2.f, -1, 0, 0, 0, 0, 0, 0},
    {"AttackRight", "", "", "AttackRight", 1.f, 0.f, 35.f, 1.f, -1, 0, 0, 0, 0, 0, 0},
    {"AttackPowerForward", "", "", "AttackForwardPower", 1.f, 0.f, 35.f, 10.f, -1, 0, 0, 0, 0, 0, 0, false, true},
    {"AttackPowerHornRam", "", "", "AttackLeftPower", 1.f, 0.f, 50.f, 10.f, -1, 0, 0, 0, 0, 0, 0, false, true},
    {"AttackPowerComboTail", "", "", "AttackRightPower", 1.f, 0.f, 35.f, 10.f, -1, 0, 0, 0, 0, 0, 0, false, true},
    {"AttackLeftSideSwipe", "", "", "AttackLeft", 1.f, -85.f, 110.f, 1.f, -1, 0, 0, 0, 0, 0, 0, true, true},
    {"AttackRightSideSwipe", "", "", "AttackRight", 1.f, 85.f, 110.f, 1.f, -1, 0, 0, 0, 0, 0, 0, true, true},
};
const int kTail = 4;  // the claws and tail in turn: Fallout 4's own table has no hit time for it, so its deathclaw never picks it (read in game, f4_claw_attacks.py)
bool g_swingsRead = false;
void LoadSwings()
{
    FILE* f = fopen("Data\\meshes\\creatures\\deathclaw\\nvcombat\\attacks.tsv", "r");
    char clip[64], dir[32], group[64];
    float v[6];
    size_t n = 0;
    while (f && fscanf(f, "%63s %31s %63s %f %f %f %f %f %f", clip, dir, group, v, v + 1, v + 2, v + 3, v + 4, v + 5) == 9)
        for (Swing& s : g_swings)
            if (s.name == clip)
                s.length = v[0], s.hit = v[1], s.hx = v[2], s.hy = v[3], s.x = v[4], s.y = v[5], ++n;
    if (f)
        fclose(f);
    for (Swing& s : g_swings)
        s.id = cq::GroupId(s.group.c_str()), n -= s.id < 0;
    g_swingsRead = n == g_swings.size();
    Log("deathclaws: %s", g_swingsRead ? "attack data read" : "no attacks.tsv, New Vegas decides their fights");
}

struct Beast : cq::Closer
{
    Tick disengage;
    float nearAt = -FLT_MAX;
    bool roared = false, playing = false;

    Beast(void* a, void* ctl) : cq::Closer(a, ctl)
    {
        size = ScaleOf(a);
        recover.resize(g_swings.size());
        me.style = ai::StyleNamed("csDeathclaw");
        // Fallout 4's deathclaw is 92 wide and 85 long in front and reaches 141 (its bound and claws); ours is .78 of it. A person is 42 wide
        wide = 72.f * size, extents = 66.f * size + 24.f, reachOut = 110.f * size;
        eye = 130.f * size;
        disengage.Set(5.f);
    }
    ~Beast() override { Gone(); }
    float Radius() const override { return 36.f * size; }
    // its snout is 150 ahead of where it stands (claw.h, InBar): with the player it stops there, short of its reach (200)
    float Ahead() const override { return g_solid && target == ::nc::Player() ? 150.f * size + 16.f : 0.f; }
    float Keep() const override { return std::max(cq::Closer::Keep(), Ahead()); }
    bool Fits() override { return FitsClaw(a) && !Taken(a); }
    bool Wanted() override { return g_on && g_fight; }
    const char* StyleText() const override { return "csDeathclaw"; }
    static bool FitsClaw(void* a)
    {
        if (!IsClaw(a) || mv::AV(a, 16) <= 0.f || (hr::LifeState(a) != 0 && hr::LifeState(a) != 5))
            return false;
        void* c = ai::ControllerOf(a);
        return c && At<void*>(c, 0xC0) && At<void*>(c, 0x9C) && At<void*>(c, 0xBC) == a && !ai::Flees(At<void*>(c, 0x9C));
    }

    // ---- what New Vegas's body does
    const std::vector<Swing>& Table() const override { return g_swings; }
    float Chance(int i) const override { return i == kTail && !g_tail ? 0.f : g_swings[i].chance; }
    bool Limb(const Swing& s) const override { return mv::AV(a, s.angle < 0.f || s.name == "AttackLeft" ? 27 : 28) <= 0.f && s.name != "AttackPowerHornRam"; }
    float TheirWidth() const override { return IsClaw(target) ? 72.f * ScaleOf(target) : 42.f; }
    bool Driven() const override { return playing || cq::Closer::Driven(); }
    void SetSprint(bool on) override
    {
        Set(a, "sprint", on);
        lean::Replay(a);
    }
    void Ready(int i) override
    {
        if (g_swings[i].legs)
            Set(a, "swipe", true), swipes = true;
    }
    void Unready() override
    {
        if (swipes)
            Set(a, "swipe", false);
        swipes = false;
    }
    bool swipes = false;
    void Began() override
    {
        Root(!Turning());
        LookAt(Turning());
    }
    void Gone()
    {
        EnterCriticalSection(&g_cs);
        g_rooted.erase(a);
        LeaveCriticalSection(&g_cs);
        Leave();
    }
    void Root(bool on)  // its own turning stops while a clip drives it, as Fallout 4's animation-driven movement
    {
        if (rooted == on)
            return;
        rooted = on;
        EnterCriticalSection(&g_cs);
        if (on)
            g_rooted[a] = id;
        else
            g_rooted.erase(a);
        LeaveCriticalSection(&g_cs);
    }
    bool rooted = false;
    void Sense() override
    {
        ai::Fight::Sense();
        me.style = ai::StyleNamed("csDeathclaw");
        SenseClose();
        float now = Clock();
        if (dist < Widths() * 1.4142f + 50.f)  // CalcRelentDistance 0x14123C6E0
            nearAt = nearAt < 0.f ? now : nearAt;
        else
            nearAt = -FLT_MAX;
        if (playing && clipEnd <= now)
            playing = false;
        Root(Driven() && !Turning());
        LookAt(Turning() || (!Driven() && Tracks()));
        // New Vegas's path follower (0x009E2AA0) walks for half the walk clip's length before every run; Fallout 4's gathers speed at once
        void *m = At<void*>(a, 0x190), *h = m ? At<void*>(m, 0x24) : nullptr;
        if (!cq::g_hasty && h && At<UInt32>(h, 0) == 0x010923ec && At<int>(h, 0xCC) == 1 && (At<UInt32>(m, 0x34) & 0x200))
            At<float>(h, 0x90) = 0.f;
    }
    void Still()  // whatever moves its legs: a walk of New Vegas's own from before the fight goes on otherwise
    {
        Halt();
        ((void(__thiscall*)(void*))0x008b3ab0)(a);  // Actor::StopMoving
    }
    float clipEnd = 0.f;
    bool Play(const char* name)
    {
        std::string kf = std::string(kDir) + "special\\" + name + ".kf";
        const dg::Track* tr = dn::Have(kf.c_str()) ? dg::LoadTrack(kf.c_str()) : nullptr;
        if (!tr || !g_console)
            return false;
        Still();
        g_console->RunScriptLine2(("PlayAnimationPath \"" + kf + "\" 0").c_str(), (TESObjectREFR*)a, true);
        dg::Carry(a, kf.c_str());
        playing = true, clipEnd = Clock() + tr->t.back();
        Note(name);
        return true;
    }

    // ---- what the trees ask
    float WantsToDraw() override { return 0.f; }  // the claws are always out
    float CanMove() override { return 1.f; }
    int Link(int root) override { return root == f4::tree_CloseMovement ? f4::tree_ChargingMovement : root; }
    float Health() const { return health > 0.f ? mv::AV(a, 16) / health : 1.f; }
    float ChargingMovement_CalcInitialStompRoarChance() override { return g_roar && !roared && Health() >= .2f && dist > Reach(); }  // 0x140847EF0
    float InitialFlourishBlackboardFlag() override { return 0.f; }
    float GoCloseChance() override  // 0x1408480F0: near it for 6 s without a hit
    {
        return Clock() - struckAt > ai::CS().fCombatChargingGoCloseIfNotHittingTime && dist < Widths() + ai::CS().fCombatChargingGoCloseIfNotHittingDistance;
    }
    float ClearTimer() override { return struckAt = Clock(), 0.f; }
    float ChargingMovement_CheckDisengage() override { return disengage.Over() && RandRange(0.f, 1.f) <= .2f; }  // 0x140847DE0, csDeathclaw's .2
    float DelayDisengage() override { return disengage.Set(ai::CS().fCombatChargingAllowDisengageDelay), 0.f; }
    float ChargingMovement_CalcRelentChance(float) override  // 0x1408474A0: close for 5 s with no way round it on either side
    {
        if (!target || nearAt < 0.f || Clock() - nearAt < ai::CS().fCombatChargingRelentTime)
            return 0.f;
        float *p = Pos(a), k = Bearing(p, to), d = wide * 1.4142f + theirs, s = sinf(k) * d, c = cosf(k) * d, ahead[3] = {p[0] + s, p[1] + c, p[2]};
        for (float side : {1.f, -1.f})
        {
            float q[3] = {p[0] + c * side, p[1] - s * side, p[2]}, e[3] = {ahead[0], ahead[1], ahead[2]};
            if (nav::Straight(a, q, e, theirs, d * 1.4f, 0.f))
                return 0.f;
        }
        return 1.f;
    }
    // ---- the evade's clips (aithreat.h)
    bool EvadeEnds(bool right, float* at, float& secs) override
    {
        if (!g_evade || walkState != 1 || Driven())
            return false;
        evade[right] = RandRange(0.f, 1.f) < 1.f / 3.f ? "EvadeForward" : right ? "EvadeForwardRight" : "EvadeForwardLeft";
        const dg::Track* tr = dg::LoadTrack((std::string(kDir) + "special\\" + evade[right] + ".kf").c_str());
        if (!tr)
            return false;
        float h = Rot(a)[2], x = tr->x.back() * size, y = tr->y.back() * size, *p = Pos(a);
        at[0] = p[0] + x * cosf(h) + y * sinf(h), at[1] = p[1] - x * sinf(h) + y * cosf(h);
        secs = tr->t.back();
        return true;
    }
    const char* evade[2] = {"", ""};
    void EvadePlay(bool right) override { Play(evade[right]); }

    f4::Behavior* Leaf(int leaf, const f4::Node& n) override;
    void ContextEnter(int, f4::Thread&) override {}
    void ContextExit(int, f4::Thread&) override {}
};
Beast& Now() { return *static_cast<Beast*>(ai::g_now); }  // ours alone run these leaves

// ---- its leaves ----------------------------------------------------------------------------------------------------------------------
struct Animate : f4::Behavior  // 0x14084B590, 0x14084B830: stops, turns to within the cone, plays
{
    bool big, started = false;
    Tick given;
    explicit Animate(bool big) : big(big) {}
    void Enter(f4::Thread& t) override
    {
        Beast& b = Now();
        if (!g_roar || b.Driven() || b.Health() < .2f)
            return ai::Fail(t);
        b.Still();
        given.Set(4.f);
    }
    void Update(f4::Thread& t) override
    {
        Beast& b = Now();
        if (started)
        {
            if (!b.playing)
                t.Ascend();
            return;
        }
        if (given.Over())
            return ai::Fail(t);
        if (b.Driven() || b.me.speed > 5.f || fabsf(Turn(Rot(b.a)[2], Bearing(Pos(b.a), b.to))) * kRad2DegF > 25.f)
            return;
        float r = RandRange(0.f, 1.f);  // IdleTauntBig's three (ActionIntimidate): conditions 10 and 50 per cent, else the last
        started = b.Play(!big ? "IdleTaunt" : r <= .1f ? "IdleTauntStomp" : r <= .5f ? "IdleTauntStompShorter" : "IdleTauntRoar");
        if (!started)
            ai::Fail(t);
    }
    void Abort(f4::Thread& t) override { t.Ascend(); }
};
struct Roared : f4::Behavior
{
    void Enter(f4::Thread& t) override { Now().roared = true, t.Ascend(); }
};
struct Past : cq::Walks  // CombatBehaviorChargePast 0x14084A910, 0x14084A500: from far off a sprint aimed at a point behind him
{
    float saw[2];
    bool Aim(cq::Closer& b)
    {
        float k = Bearing(Pos(b.a), b.to), d = b.Widths();
        saw[0] = b.to[0], saw[1] = b.to[1];
        for (float turn : {0.f, .7f, -.7f})
        {
            float p[3] = {b.to[0] + sinf(k + turn) * d, b.to[1] + cosf(k + turn) * d, b.to[2]};
            if (!nav::Straight(b.a, b.to, p, b.Radius() * .5f, d * .8f, 0.f))
                continue;
            memcpy(goal, p, 12);
            return true;
        }
        // no ground to stand on behind him (a ledge, a wall): Fallout 4's path to it ends as near as it can get (CombatPathUtilities::CreatePath).
        // Kept to the old spot instead, it ran on for three seconds beside a player who crossed in front of it (26 Dec 2026)
        if (cq::g_hasty)
            return false;
        memcpy(goal, b.to, 12);
        return true;
    }
    bool Start(cq::Closer& b) override
    {
        if (b.dist < b.Reach() * ai::CS().fCombatChargingChargePastSprintRangeMult || !Aim(b))
            return false;
        b.past = true;
        atHim = true;
        b.To(goal, how, true, true);
        b.Note("sprint back into range");
        return true;
    }
    bool Enough(cq::Closer& b) override
    {
        if (Now().GoCloseChance() != 0.f)
            return true;
        if (b.sprints && b.dist < b.Reach() * ai::CS().fCombatChargingChargePastRunRangeMult)
            b.Sprint(false);
        float dx = b.to[0] - saw[0], dy = b.to[1] - saw[1];
        if (dx * dx + dy * dy > b.Widths() * b.Widths() * ai::CS().fCombatChargingTargetMovedRepathScale && Aim(b))
            b.To(goal, how, b.sprints, true);
        return false;
    }
};
struct Withdraw : cq::Walks  // 0x1408494E0: away from him, 256 to 1024 by csDeathclaw's .3 (CalcChargeDistance)
{
    bool Start(cq::Closer& b) override
    {
        const auto& S = ai::CS();
        float d = f4::Lerp(.3f, S.fCombatChargingDistanceMin, S.fCombatChargingDistanceMax), w = Bearing(b.to, Pos(b.a)), *p = Pos(b.a);
        for (float turn : {0.f, .5f, -.5f, 1.f, -1.f, 1.5f, -1.5f})
        {
            float g[3] = {p[0] + sinf(w + turn) * d, p[1] + cosf(w + turn) * d, p[2]};
            if (!nav::Straight(b.a, p, g, b.Radius(), S.fCombatChargingWithdrawMinDistance))
                continue;
            memcpy(goal, g, 12);
            b.past = true;
            b.To(goal, how);
            b.Note("relent");
            return true;
        }
        return false;
    }
};
f4::Behavior* Beast::Leaf(int l, const f4::Node& n)
{
    using namespace f4;
    leaf = l;
    switch (l)
    {
    case leaf_EquipObject: return new ai::Done;
    case leaf_Attack: return new cq::Attack;
    case leaf_Animate: return new Animate(n.expr2 == 4);  // 4 the big roar, 13 the small one
    case leaf_SetBlackboardFlag: return new Roared;
    case leaf_Advance: return new cq::Advance;
    case leaf_ChargePast: return new Past;
    case leaf_Surround: return new cq::Surround;
    case leaf_Reposition: return new cq::Reposition;
    case leaf_Fallback: return new cq::FallBack;
    case leaf_Circle: return new cq::Circle;
    case leaf_Backoff: return new cq::Backoff;
    case leaf_Withdraw: return new Withdraw;
    case leaf_EvadeThreat: return new ai::EvadeThreat;
    case leaf_AvoidThreat: return new ai::AvoidThreat;
    case leaf_CheckUnreachableTarget: case leaf_Pause: return new ai::Waits;
    }
    ai::g_missing[std::string("[") + n.name + "]"]++;
    return new ai::Fails;
}

#ifdef NC_TESTBUS
// nc claw nav STEP N: the navmesh's flags round the player, a grid of N by N points, to runs/navgrid.tsv
void NavGrid(float step, int n)
{
    void* you = ::nc::Player();
    float* at = Pos(you);
    std::vector<void*> ms;
    nav::Meshes(you, at, step * n, ms);
    int hits = 0;
    if (g_probe)
        for (int i = -n / 2; i <= n / 2; ++i)
            for (int j = -n / 2; j <= n / 2; ++j)
            {
                float p[2] = {at[0] + i * step, at[1] + j * step}, z = 0.f;
                for (void* m : ms)
                    for (int t = 0, c = nav::Count(m); t < c; ++t)
                        if (nav::HeightAt(m, t, p[0], p[1], z) && fabsf(z - at[2]) < 1200.f)
                            fprintf(g_probe, "nav\t%.0f\t%.0f\t%.0f\t%08X\t%d\t%08X\n", p[0], p[1], z, FormID(m), t, nav::Flags(m, t)), ++hits;
            }
    // where straight lines from here end, and why: the edge met, its neighbour, its link
    nav::Tri here;
    if (g_probe && nav::Find(ms, at, here))
        for (int k = 0; k < 48; ++k)
        {
            float end[3], dx = sinf(k * .1309f), dy = cosf(k * .1309f), s = nav::Walk(here, at, at[0] + dx * 1500.f, at[1] + dy * 1500.f, end);
            float p[3] = {end[0] - dx * 2.f, end[1] - dy * 2.f, end[2]};
            nav::Tri t = {nullptr, -1};
            nav::Find(ms, p, t);
            fprintf(g_probe, "ray\t%d\t%.0f\t%.0f\t%.0f\t%08X\t%d", k, s * 1500.f, end[0], end[1], t.mesh ? FormID(t.mesh) : 0, t.t);
            for (int e = 0; t.mesh && e < 3; ++e)
            {
                void* m2 = nullptr;
                UInt16 t2 = 0xFFFF;
                UInt32 pad[2] = {0, 0};
                bool ok = ((bool(__thiscall*)(void*, UInt32, UInt32, void**, UInt16*, UInt32*))0x0068f460)(t.mesh, t.t, e, &m2, &t2, pad);
                const float *a = nav::Vert(t.mesh, nav::TriOf(t.mesh, t.t)[e]);
                fprintf(g_probe, "\t%.0f,%.0f n%d ok%d %08X:%d", a[0], a[1], (short)nav::TriOf(t.mesh, t.t)[3 + e], ok, m2 ? FormID(m2) : 0, (short)t2);
            }
            fprintf(g_probe, "\t%08X\n", t.mesh ? nav::Flags(t.mesh, t.t) : 0);
        }
    modlab::Out("nav: %d meshes, %d points", (int)ms.size(), hits);
}
#endif
void More(void* a)
{
    auto it = ai::g_fights.find(a);
    auto* b = it == ai::g_fights.end() ? nullptr : static_cast<Beast*>(it->second->Close_());
    if (!b)
        return;
    fprintf(g_probe, "\t%08X\t%d\t%d\t%d\t%.1f\t%.1f\t%d\t%d\t%d\t%X\t%d", b->target ? FormID(b->target) : 0, b->walkState, b->walk ? At<int>(b->walk, 0x10) : -1, b->leaf, b->walkTo[0], b->walkTo[1],
            b->swing, b->playing, b->sprints, ((UInt32(__thiscall*)(void*))0x008846e0)(a), b->Action());
    // the path follower: a path looked for, its flags, where it looks, the walk before a run, its next point; the player's crippled arms of it
    void *m = At<void*>(a, 0x190), *h = m ? At<void*>(m, 0x24) : nullptr;
    if (h && At<UInt32>(h, 0) == 0x010923ec)
        fprintf(g_probe, "\t%d\t%X\t%d\t%d\t%.2f\t%.1f\t%.1f\t%.0f", At<UInt8>(m, 0x74), At<UInt32>(h, 0x60), At<UInt8>(m, 0x73), At<int>(h, 0xCC), At<float>(h, 0x90), At<float>(h, 0x34), At<float>(h, 0x38),
                ((float(__thiscall*)(void*))g_turnNext)(a));
    else
        fprintf(g_probe, "\t0\t0\t0\t0\t0\t0\t0\t0");
    float end[3] = {b->to[0], b->to[1], b->to[2]};
    bool clear = b->dist > 300.f && nav::Straight(a, Pos(a), end, b->Radius(), b->dist - 200.f, 0.f);
    fprintf(g_probe, "\t%d\t%.0f", clear, ai::Dist(Pos(a), end));
    for (int s = 0x7C; b->ctl && s <= 0x90; s += 4)  // the controller's procedures
    {
        void* q = At<void*>(b->ctl, s);
        fprintf(g_probe, "\t%X:%X", s, q && (UInt32)q > 0x10000 && !IsBadReadPtr(q, 4) ? At<UInt32>(q, 0) : (UInt32)q);
    }
}
ai::Fight* Make(void* a, void* ctl)
{
    if (!g_on || !g_fight || !g_clips || !g_swingsRead || !g_body.count(a) || Taken(a) || !Beast::FitsClaw(a))
        return nullptr;
    return new Beast(a, ctl);
}
// ---- hits and deaths ------------------------------------------------------------------------------------------------------------------
std::string Special(const char* name) { return std::string(kDir) + "special\\" + name + ".kf"; }
bool Ours(void* a)
{
    auto it = g_body.find(a);
    return g_on && it != g_body.end() && it->second.ours && it->second.id == FormID(a);
}
UInt32 g_reactions = 0;
// HitMe's own pick of a hit idle (0x0089C2E0): New Vegas's one-second twitches, which took the place of the clip a breaking limb had just begun
UInt32 g_idleNext = 0;
void* __fastcall HitIdleHook(void* idles, void*, void* a, void* source)
{
    if (g_react && a && Ours(a) && !Taken(a))
        return nullptr;
    return ((void*(__thiscall*)(void*, void*, void*))g_idleNext)(idles, a, source);
}
bool PlaySpecial(void* a, const char* name)  // over whatever it does: its swing no longer strikes
{
    std::string kf = Special(name);
    const dg::Track* tr = dn::Have(kf.c_str()) ? dg::LoadTrack(kf.c_str()) : nullptr;
    if (!tr || !g_console)
        return false;
    EnterCriticalSection(&cq::g_cs);
    if (auto it = cq::g_strikes.find(a); it != cq::g_strikes.end())
        it->second.target = nullptr;
    LeaveCriticalSection(&cq::g_cs);
    g_console->RunScriptLine2(("PlayAnimationPath \"" + kf + "\" 0").c_str(), (TESObjectREFR*)a, true);
    dg::Carry(a, kf.c_str());
    hr::g_busyUntil[a] = NowMs() + 1000.0 * std::min(tr->t.back(), 3.f);
    ++g_reactions;
    if (g_probe)
        fprintf(g_probe, "ai\t%u\t%.1f\t%08X\t%s\t%.0f\t-1\t%.1f\t%.1f\n", g_frame, NowMs(), FormID(a), name, ai::Dist(Pos(a), Pos(::nc::Player())), Pos(a)[0], Pos(a)[1]);
    return true;
}
// Fallout4.esm's idles for the race: DeathclawStaggerRoot 00030597 and DeathclawCritialHits 00032935 (no leg condition, as people's have).
// An ordinary hit does nothing (its ActionFlinchStart is only the spine's twist)
bool React(void* a, void* hit, bool play, int forceMag, bool limb)
{
    if (!g_react)
        return false;
    void* by = *(void**)hit;
    int mag = forceMag >= 0 ? forceMag : by && !stg::g_lastGun ? cam::CalcStagger(by, a, stg::AttackerStagger(by, 0)) : 0;
    if (mag <= 0 || !play || Taken(a) || ai::Busy(a) || hr::LifeState(a) != 0 || mv::AV(a, 16) <= 0.f || da::IsDying(a))
        return true;
    void* proc = At<void*>(a, 0x68);
    if (!proc || ((UInt8(__thiscall*)(void*))(*(UInt32**)proc)[0x103])(proc) != 0)
        return true;  // knocked down
    static const char* const kCrit[6] = {"CritHitChest", "CritHitFace", "CritHitLeftArm", "CritHitRightArm", "CritHitLeftLeg", "CritHitRightLeg"};
    double way = by ? hr::DirF(a, by) : 0.0;
    PlaySpecial(a, limb ? kCrit[hr::Part(*(SInt32*)((char*)hit + 0x10))] : way > .33 && way < .66 ? "StaggerForwardSmall" : mag >= 3 ? "StaggerLarge" : "StaggerSmall");
    return true;
}
// DeathclawLegsCritical 00054A25, DeathclawLegsHeal 0003DB00: with both legs broken it falls, and gets up again to fight on them
void Legs(void* a, Body& b)
{
    int n = (mv::AV(a, 29) <= 0.f) + (mv::AV(a, 30) <= 0.f), was = b.legs;
    b.legs = n;
    if (was < 0 || !g_react || Taken(a) || hr::LifeState(a) != 0 || mv::AV(a, 16) <= 0.f || da::IsDying(a))
        return;
    if (n == 2 && was < 2)
        PlaySpecial(a, "InjuredBothLegsStart");
    else if (was == 2 && n < 2)
        PlaySpecial(a, "InjuredBothLegsExit");
}
const char* DeathClip(void* a)  // DeathclawDeathAnim 00020375: both legs whole; else it drops
{
    static std::string kf[2];
    if (!g_deaths || !Ours(a) || Taken(a) || mv::AV(a, 29) <= 0.f || mv::AV(a, 30) <= 0.f)
        return nullptr;
    int i = rand() % 2;
    kf[i] = Special(i ? "DeathAnimationB" : "DeathAnimationA");
    return dn::Have(kf[i].c_str()) && dg::LoadTrack(kf[i].c_str()) ? kf[i].c_str() : nullptr;
}
#ifdef NC_TESTBUS
void Status() { modlab::Out("  fight %d (attack data %d): swings %u, refused %u, struck %u, evaded %u, reactions %u", g_fight, g_swingsRead, cq::g_swung, cq::g_refused, cq::g_struck, ai::g_evaded, g_reactions); }
#endif
void InstallFight()
{
    g_react = IniBool("Deathclaw", "bReactions", true);
    g_deaths = IniBool("Deathclaw", "bDeaths", true);
    g_fight = IniBool("Deathclaw", "bBehaviour", true);
    g_evade = IniBool("Deathclaw", "bEvade", true);
    g_roar = IniBool("Deathclaw", "bRoar", true);
    g_tail = IniBool("Deathclaw", "bTailCombo", false);
    if (!cq::g_hooked)
        return;  // NV Ballistics decides how they fight, or the hooks failed: Fallout 4's clips alone
    HookCall(0x0089c2e0, 0x00600950, (void*)&HitIdleHook, &g_idleNext);
    ai::g_makers.push_back(Make);
}
}  // namespace claw
