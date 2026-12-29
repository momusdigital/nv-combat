// aigroup.h: what Fallout 4's fighters do for one another (25 Dec 2026; v2/PLAN.md C10). Included in ai.h, main thread.
//
// Covering fire: whoever leaves for a new place asks his group (CombatTacticalUtilities::RequestSuppressiveFireBehavior 0x1409b5c40); each one
// behind cover answers with how well he could do it (CombatSuppressiveFireRequest::CalculateSuppressorScore 0x1409b5830), the best takes it and
// leans out, and the runner waits for him if he stands in cover himself. Flanking 0x1411BE240, the paired rush 0x1411BF350, holding back while
// others attack the player (CalcGroupOffensiveMult 0x14123b8e0). A group is New Vegas's own combat group (controller +0x80).
#pragma once

UInt32 g_covered = 0, g_flanks = 0, g_rushes = 0;
std::map<void*, float> g_groupFlank;  // F4's group blackboard: when anyone of the group last went to flank

struct Support  // CombatSuppressiveFireBehavior: held by the one who fires and the one who runs, over when either lets go
{
    UInt32 by, runner;
    bool atOnce;  // the runner doesn't wait
    float started = -FLT_MAX;
};
void Started(Support& s)  // StartedSuppression 0x1409B50A0
{
    if (s.started < 0.f)
        s.started = Clock();
}
void WaitBehindCover::Asked(Fight&, const Support& s)  // out soon: at once for one who is running already
{
    wait.Set(s.atOnce ? 0.f : CS().fCombatCoverSuppressiveFireSuppressorWaitTimeMax);
}
void AttackFromCover::Asked(Fight& f, const Support&)
{
    if (f.supports)
        Started(*f.supports);
    if (attack.On())
        attack.Set(CS().fCombatCoverSuppressiveFireAttackTime);
    else
        wait.Set(CS().fCombatCoverSuppressiveFireAttackTime);
}
void* Fight::Group() const { return At<void*>(ctl, 0x80); }
std::vector<Fight*> Mates(const Fight& f)
{
    std::vector<Fight*> v;
    if (f.Group())
        for (auto& p : g_fights)
            if (p.second != &f && p.second->ready && p.second->Group() == f.Group())
                v.push_back(p.second);
    return v;
}
int GroupSize(const Fight& f) { return (int)Mates(f).size() + 1; }  // those of ours: the others can't be asked
// does he point his gun there: within half of the cone's angle (Actor::IsPointInAimCone 0x140dab700)
bool AimsAt(void* who, const float* p, float cone)
{
    float *q = Pos(who);
    return fabsf(remainderf(atan2f(p[0] - q[0], p[1] - q[1]) - Rot(who)[2], 6.2831853f)) < cone * .5f / kRad2DegF;
}
float SupportScore(Fight& by, Fight& f, bool atOnce)  // 0x1411BC330 over 0x1409b5830
{
    const auto& S = CS();
    if (!by.hasCov || !by.supporter || by.target != f.target || !lean::Holds(by.a))
        return 0.f;
    float *p = Pos(f.a), *q = Pos(by.a), d = Dist(p, q);
    if (d >= S.fCombatCoverSuppressiveFireSuppressorDistance || Dist(by.to, f.to) >= S.fCombatSuppressiveFireThreatDistance)
        return 0.f;
    float turn = fabsf(remainderf(atan2f(p[0] - f.to[0], p[1] - f.to[1]) - atan2f(q[0] - f.to[0], q[1] - f.to[1]), 6.2831853f)) * kRad2DegF;
    if (turn >= S.fCombatCoverSuppressiveFireSuppressorAngle)
        return 0.f;
    float left = by.Reloading() ? 0.f : g_f.TimeUntilReload(by.me, by.gun, shot::ClipCount(by.a));
    if (left <= S.fCombatSuppressiveFireReloadCheckCoverTime && lean::Phase(by.a) != 0)
        return 0.f;
    float s = std::min(S.fCombatSuppressiveFireScoreDistance * S.fCombatSuppressiveFireScoreDistance / std::max(d * d, 1.f), S.fCombatSuppressiveFireScoreDistanceMax);
    s *= std::min(S.fCombatSuppressiveFireScoreAngle / std::max(turn, .01f), S.fCombatSuppressiveFireScoreAngleMax);
    if (left < S.fCombatSuppressiveFireReloadCheckTime)
        s *= atOnce ? S.fCombatSuppressiveFireReloadImmediateScoreMult : S.fCombatSuppressiveFireReloadScoreMult;
    if (!aicover::Angle(by.cov, f.to, 0.f) || !by.StillGood(by.cov))
        return 0.f;
    return by.supports ? s * S.fCombatCoverSuppressiveFireSuppressingScoreMult : s;
}
// RequestSuppressiveFire 0x1411BC0D0: false when nobody can. `ask`: only whether (CheckSuppressiveFireAvailable 0x1411BBF50)
bool Fight::AskSupport(const float* dest, bool ask)
{
    bool once = !hasCov || Clock() - covAttacked < CS().fCombatCoverAttackedFromCoverRecently;
    if (!ask && Dist(Pos(a), dest) <= CS().fCombatCoverSuppressiveFireMinTravelDistance)
        return false;
    Fight* best = nullptr;
    float most = 0.f;
    for (Fight* p : Mates(*this))
        if (float s = SupportScore(*p, *this, once); s > most)
            most = s, best = p;
    if (ask || !best)
        return best != nullptr;
    if (!best->supports)
    {
        best->supports = std::make_shared<Support>(Support{best->id, id, once});
        Fight* was = g_now;
        g_now = best;
        best->supporter->Asked(*best, *best->supports);
        g_now = was;
    }
    covered = best->supports;
    ++g_covered;
    if (g_probe)
        fprintf(g_probe, "support\t%u\t%.1f\t%08X\t%08X\t%d\t%.2f\t%.0f\n", g_frame, NowMs(), id, best->id, once, most, Dist(Pos(a), dest));
    return true;
}
bool Fight::SupportReady() const  // CheckReady 0x1409B4FC0
{
    return !covered || covered->atOnce || covered.use_count() < 2 || (covered->started >= 0.f && Clock() - covered->started >= CS().fCombatSuppressiveFirePathingWaitTime);
}
void Fight::GroupFrame()  // CalcGroupOffensiveMult: a fighter the player isn't looking at holds back while others attack
{
    int n = 0;
    if (target == ::nc::Player())
        for (auto& p : g_fights)
            n += p.second->target == target;
    // APPROX(group-free): F4 also asks that he stand in the place it reserved for him in front of the player
    me.group = g_f.Group(*me.style, n, n > 1 && AimsAt(target, Pos(a), CS().fCombatGroupOffensiveMultMinimumAngle * 2.f));
}
float Fight::Cover_CalcCoverFlankChance()  // 0x1411BB010
{
    if (!hasCov)
        return 0.f;
    float c = g_f.CoverFlankChance(me);
    if (c <= 0.f)
        return 0.f;
    if (covExposed || covFailed > 0)
        return f4::Lerp(CS().fCombatCoverFlankInvalidAttackFailedBonus, c, 1.f);
    return covThreat ? f4::Lerp(CS().fCombatCoverFlankThreatenedBonus, c, 1.f) : c;
}
float Fight::Visible() const  // how much of him the target can see, 0 to 1. APPROX(attacker-visibility): three points of the body, F4 five
{
    if (!target)
        return 0.f;
    float e[3], p[3], n = 0.f;
    Eyes(e, target, Pos(target));
    memcpy(p, Pos(a), 12);
    float top = Sneaking(a) ? 70.f : 115.f;
    for (float k : {.25f, .6f, 1.f})
        p[2] = Pos(a)[2] + top * k, n += Clear(target, e, p) >= .99f || Sees(target, e, p);
    return n / 3.f;
}
float Fight::Cover_CalcCoverPairedRushChance()  // 0x1411BB1B0: only out of the target's sight
{
    if (!hasCov || GroupSize(*this) < 2)
        return 0.f;
    if (g_wishPair)
        return 1.f;
    float c = g_f.CoverPairedRushChance(me);
    return c <= 0.f ? 0.f
                    : c * f4::Remap(Visible(), CS().fCombatCoverPairedRushVisibilityMin, CS().fCombatCoverPairedRushVisibilityMax, CS().fCombatCoverPairedRushVisibilityMultMax,
                                    CS().fCombatCoverPairedRushVisibilityMultMin);
}

struct FlankCover : FindCover  // 0x1411BE240, 0x1411BE890: while he aims at two of us or more, to a cover out of his aim
{
    FlankCover() : FindCover(0.f) {}
    const char* Name() override { return "flank"; }
    bool Ask(Fight& f, aicover::Want& w) override
    {
        const auto& S = CS();
        if (!AimsAt(f.target, Pos(f.a), S.fCombatCoverFlankTargetAimCone))
            return false;
        auto it = g_groupFlank.find(f.Group());
        if (GroupSize(f) < 2 || (it != g_groupFlank.end() && Clock() - it->second < S.fCombatCoverFlankRestrictionTime))
            return false;
        int aimed = 1;
        for (Fight* p : Mates(f))
            aimed += p->target == f.target && AimsAt(f.target, Pos(p->a), S.fCombatCoverFlankTargetAimCone);
        if (aimed < 2)  // iCombatCoverFlankMemberCount
            return false;
        w.best = g_f.CoverRange(f.me, f.reach, f.to[2] - Pos(f.a)[2]);
        w.most = {w.best.lo, std::max(std::min(f.reach.maximum, f.dist), w.best.hi)};
        w.radius = S.fCombatCoverFlankSearchRadius;
        w.path = S.fCombatCoverFlankSearchDistance;
        float h = Rot(f.target)[2], d = remainderf(atan2f(Pos(f.a)[0] - f.to[0], Pos(f.a)[1] - f.to[1]) - h, 6.2831853f), turn = fabsf(d);
        w.heading = h, w.outside = S.fCombatCoverFlankTargetAimAngle / kRad2DegF;
        if (turn > S.fCombatCoverFlankTargetAimDelta / kRad2DegF)  // and not across his line of fire
        {
            float n = (turn - 1.5707963f - S.fCombatCoverFlankTargetAimConeOffset / kRad2DegF) * (d < 0.f ? -1.f : 1.f) + h;
            w.away[0] = sinf(n), w.away[1] = cosf(n);
        }
        return true;
    }
    void Found(Fight& f) override
    {
        g_groupFlank[f.Group()] = Clock();
        ++g_flanks;
    }
};
struct PairedRush : RushFromCover  // 0x1411BF350, 0x1411BF540
{
    Fight* mate = nullptr;
    UInt32 mateId = 0;
    bool Start(Fight& f) override
    {
        float near_ = CS().fCombatCoverPairedRushFindPartnerDistance;
        for (Fight* p : Mates(f))
        {
            // APPROX(partner-pick): F4 scores them by distance too, over what each is doing (0x1409B5E40)
            float d = Dist(Pos(p->a), Pos(f.a));
            if (d < near_ && p->target == f.target && p->beside.over && !p->isGoing && !p->Reloading() && !p->throwing && p->CanMove() != 0.f)
                near_ = d, mate = p;
        }
        if (!mate || !RushFromCover::Start(f))
            return false;
        mateId = mate->id;
        mate->beside = {f.id, Clock() + 20.f, false};
        mate->trees.Fire(f4::event_WaitForMovementRequest);
        f.Note("rush in a pair");
        every = CS().fCombatCoverPairedRushUpdateTime;
        look.Set(CS().fCombatCoverPairedRushInitialUpdateTime);
        ++g_rushes;
        if (g_probe)
            fprintf(g_probe, "pair\t%u\t%.1f\t%08X\t%08X\t%.0f\n", g_frame, NowMs(), f.id, mateId, near_);
        return true;
    }
    void Exit(f4::Thread& t) override
    {
        for (auto& p : g_fights)
            if (mateId && p.second->id == mateId && p.second->beside.leader == g_now->id)
            {
                p.second->beside.over = true;
                p.second->covDelay.Set(CS().fCombatCoverPairedRushCoverSearchDelayTime);
            }
        if (mateId)
            g_now->covDelay.Set(CS().fCombatCoverPairedRushCoverSearchDelayTime);
        RushFromCover::Exit(t);
    }
};
struct RunBeside : f4::Behavior  // CombatBehaviorMovementRequest 0x1408826A0, CombatMovementRequestFollowActor 0x140882B10
{
    Tick look;
    Fight* Leader(Fight& f) const
    {
        for (auto& p : g_fights)
            if (p.second->id == f.beside.leader)
                return p.second;
        return nullptr;
    }
    // APPROX(paired-path): F4 plans the pair's two ways together; here he heads for where the leader does, his own side of the way,
    // F4's 64 units from him
    bool Step(Fight& f)
    {
        Fight* l = Leader(f);
        if (!l || l->walkState != 1)
            return false;
        float *p = Pos(l->a), x = l->walkTo[0] - p[0], y = l->walkTo[1] - p[1], len = std::max(sqrtf(x * x + y * y), 1.f), *q = Pos(f.a);
        float side = (q[0] - p[0]) * y - (q[1] - p[1]) * x > 0.f ? 1.f : -1.f, off = CS().fCombatSharedPathPartnerFollowDistance + f.Radius() * 2.f;
        float to[3] = {l->walkTo[0] + y / len * off * side, l->walkTo[1] - x / len * off * side, l->walkTo[2]};
        f.Go(to, kRun);
        return true;
    }
    void Enter(f4::Thread& t) override
    {
        Fight& f = *g_now;
        if (f.beside.over)
            return Fail(t);
        f.LeavePlace();
        if (!Step(f))
        {
            f.beside.over = true;
            return Fail(t);
        }
        f.Note("runs with him");
        look.Set(2.f);
    }
    void Update(f4::Thread& t) override
    {
        Fight& f = *g_now;
        Fight* l = Leader(f);
        if (f.beside.over || !l || Clock() > f.beside.until || f.walkState != 1)
            return t.Ascend();
        if (look.Over())
        {
            look.Set(2.f);
            if (Dist(l->walkTo, f.walkTo) > 256.f)
                Step(f);
        }
    }
    void Abort(f4::Thread& t) override { t.Ascend(); }
    void Exit(f4::Thread&) override
    {
        g_now->beside.over = true;
        g_now->Stop();
    }
};
