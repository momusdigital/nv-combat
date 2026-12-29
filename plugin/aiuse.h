// aiuse.h: Fallout 4's leaves for fighting from cover (25 Dec 2026; v2/PLAN.md C8). Part of ai.h, main thread. The addresses are the
// functions each one follows; the poses are lean.h's, the places aicover.h's.
#pragma once

struct Support;
struct Supporter  // a leaf of someone behind cover who can be asked for covering fire
{
    virtual void Asked(Fight& f, const Support& s) = 0;
};
inline const f4::CombatSettings& CS() { return g_f.S; }

// ---- the context: which place he holds
bool Fight::CanUseCover()  // Actor::CanUseCover: clips for his grip (F4 asks the race and the gun)
{
    std::string g = stg::Grip(a);
    if (g != covGrip)
    {
        covGrip = g;
        std::string d = "characters\\_male\\nvcombat\\cover\\" + g + "\\";
        covClips = dn::Have((d + "rk_Peek.kf").c_str());
        covOver = dn::Have((d + "ok_Peek.kf").c_str());
        covLeft = lean::Can(a, "lk") && lean::Can(a, "ls");
    }
    return covClips;
}
f4::Range Fight::CoverRanges(f4::Range& most, bool narrow) const  // the ranges 0x1411BC8A0 looks in
{
    float above = to[2] - Pos(a)[2];
    f4::Range best = g_f.CoverRange(me, reach, above);
    most.lo = best.lo, most.hi = std::max(std::min(reach.maximum, dist), best.hi);
    auto limit = [](f4::Range& r, float x) { r.hi = std::min(r.hi, x), r.lo = std::min(r.lo, r.hi); };
    if (narrow)
    {
        float optimal = CS().fCombatCoverRangeOptimalRangeOffset + reach.optimalMax;
        if (dist < optimal)
            limit(best, optimal), limit(most, optimal);
        if (dist < best.hi - CS().fCombatCoverRangeTargetDistanceMin)
        {
            float far_ = dist + (const_cast<Fight*>(this)->AskSupport(to, true) ? CS().fCombatCoverRangeTargetDistanceMax : CS().fCombatCoverRangeTargetDistanceMin);
            limit(best, far_), limit(most, far_);
        }
    }
    return best;
}
bool Fight::StillGood(const aicover::Spot& s) const  // 0x1411BA740, 0x141011200
{
    if (!target)
        return true;
    f4::Range r = g_f.ActiveCoverRange(me, reach, to[2] - Pos(a)[2]);
    float d = Dist(s.at, to);
    if (d < r.lo || d > r.hi)
        return false;
    if ((to[0] - s.at[0]) * s.wall[0] + (to[1] - s.at[1]) * s.wall[1] < 0.f)
        return false;
    return aicover::Shields(s, s.hide, to, s.kind == aicover::kHigh ? 120.f : 64.f);
}
void Fight::TakePlace(const aicover::Spot& s)  // EnteredCoverLocation 0x1411BA960
{
    cov = s;
    hasCov = true;
    covAt = Clock();
    covAttacked = -FLT_MAX;
    covFailed = 0;
    covExposed = covThreat = false;
    lean::Enter(a, s.st->set, s.hide);
    if (g_probe)
        fprintf(g_probe, "aicover\t%u\t%.1f\t%08X\t%s\t%.1f\t%.1f\t%.1f\t%.3f\t%.3f\t%.1f\t%.1f\t%.1f\n", g_frame, NowMs(), id, s.st->set, s.at[0], s.at[1], s.at[2],
                s.wall[0], s.wall[1], to[0], to[1], dist);
}
void Fight::LeavePlace()  // LeaveCoverLocation 0x1411BA900
{
    if (hasCov)
        lean::Leave(a);
    hasCov = false;
    supports.reset();
}
void Started(Support& s);  // aigroup.h
bool Fight::Lean(bool out)  // StartAttackFromCover 0x1411BBC10, StopAttackFromCover 0x1411BBDC0
{
    if (!lean::Holds(a))
        return false;
    lean::Move(a, out);
    if (hasCov)
        lean::Step(a, out ? cov.at : cov.hide, out);
    if (out && supports)
        Started(*supports);
    return true;
}
void Fight::LookAtWall(bool on)
{
    if (!ctl)
        return;
    on = on && hasCov && (fabsf(cov.at[0] - cov.hide[0]) > .01f || fabsf(cov.at[1] - cov.hide[1]) > .01f);
    if (on)
    {
        float* p = &At<float>(ctl, 0x128);
        for (int i = 0; i < 2; ++i)
            p[i] = cov.at[i] + cov.wall[i] * CS().fCombatCoverWaitLookOffsetDistance;
        p[2] = cov.at[2] + cov.st->head;
    }
    At<UInt8>(ctl, 0x140) = on ? 5 : 0;
}
void Fight::CoverEnter(f4::Thread& t)  // 0x1411B9CB0
{
    if (!covDelay.Over())
        return Fail(t);
    if (!CanUseCover())
    {
        covDelay.Set(CS().fCombatCoverSearchFailedDelayMax);
        if (g_probe)
            fprintf(g_probe, "aisearch\t%u\t%.1f\t%08X\tno clips for %s\n", g_frame, NowMs(), id, covGrip.c_str());
        return Fail(t);
    }
    covCheck.Set(CS().fCombatCoverUpdateTime);
}
void Fight::CoverUpdate(f4::Thread& t)  // 0x1411B9EB0; the shuffle to keep the gun past the edge is lean.h's own step to its place
{
    if (!covCheck.Over())
        return;
    covCheck.Set(CS().fCombatCoverUpdateTime);
    if (hasCov && !StillGood(cov))
    {
        Note("cover no good");
        t.Abort();
    }
}
void Fight::CoverExit()  // 0x1411BA4E0
{
    LeavePlace();
    if (covDelay.Over() && target && RandRange(0.f, 1.f) <= CS().fCombatCoverSearchTargetNearDelayChance && dist < CS().fCombatCoverSearchTargetNearDelayDistance)
        covDelay.Set(CS().fCombatCoverSearchTargetNearDelay);
}

// ---- what the cover trees ask
float Fight::Cover_UpdateCoverLocationData()  // 0x1411BB8B0
{
    covExposed = covThreat = false;
    if (hasCov && target)
    {
        covExposed = !aicover::Angle(cov, to, -CS().fCombatCoverAttackLocationInvalidAngleOffset);
        float g[3], *q = Pos(target);
        aicover::GunAt(cov, to, g);
        float want = atan2f(g[0] - q[0], g[1] - q[1]);  // F4 asks it of targets with a gun
        void* w = shot::HeldWeapon(target);
        covThreat = w && melee::IsGun(w) && WeaponDrawnNC(target) &&
                    fabsf(remainderf(want - Rot(target)[2], 6.2831853f)) < CS().fCombatCoverAttackLocationThreatenedAimAngle * .5f / kRad2DegF;
    }
    return 1.f;
}
float Fight::Cover_CalcBlindFireChance()  // 0x1411BB320, 0x1411BB680
{
    if (covFailed > 0 && !covThreat)
        return 0.f;
    if (!CanBlindFire() || !target || !TargetAims(30.f))
        return 0.f;
    float c = g_f.CoverBlindFireChance(me, Clock() - hitAt);
    return covThreat ? f4::Lerp(CS().fCombatCoverBlindFireThreatenedBonus, c, 1.f) : c;
}
bool Fight::CanBlindFire() const
{
    return hasCov && lean::Holds(a) && shot::ClipCount(a) >= 1 && gun.shotsPerSecond >= CS().fCombatCoverBlindFireMinRateOfFire && clip >= 5;  // iCombatCoverBlindFireMinClipCount
}
float Fight::Cover_CalcChangeStanceChance()  // 0x1411BAB60
{
    if (!hasCov || covFailed > 0)
        return 0.f;
    float c = g_f.CoverChangeStanceChance();
    return covThreat || covExposed ? f4::Lerp(CS().fCombatCoverChangeStanceThreatenedInvalidBonus, c, 1.f) : c;
}
float Fight::Cover_CalcChangePositionChance()  // 0x1411BABD0 (a narrow cover's other side: with the left-hand clips)
{
    if (!hasCov)
        return 0.f;
    float c = g_f.CoverChangePositionChance();
    if (covExposed || covFailed > 0)
        return f4::Lerp(CS().fCombatCoverChangePositionInvalidAttackFailedBonus, c, 1.f);
    return covThreat ? f4::Lerp(CS().fCombatCoverChangePositionThreatenedBonus, c, 1.f) : c;
}
float Fight::Cover_CalcChangeCoverChance()  // 0x1411BB150
{
    if (!hasCov)
        return 0.f;
    float c = g_f.CoverChangeCoverChance();
    return covExposed || covFailed > 0 ? f4::Lerp(CS().fCombatCoverChangeCoverInvalidAttackFailedBonus, c, 1.f) : c;
}
float Fight::Cover_CalcCoverAdvanceChance()  // 0x1411BADF0
{
    if (!hasCov)
        return 0.f;
    float c = g_f.CoverAdvanceChance(me);
    if (dist > reach.maximum)
        c = 1.f;
    else
    {
        f4::Range o = g_f.OptimalRange(me, reach, to[2] - Pos(a)[2]);
        float k = f4::Remap(dist / std::max(std::min(o.hi, reach.maximum), 1.f), CS().fCombatCoverAdvanceOptimalRangeMultMin, CS().fCombatCoverAdvanceOptimalRangeMultMax,
                            CS().fCombatCoverAdvanceOptimalRangeChanceMin, CS().fCombatCoverAdvanceOptimalRangeChanceMax);
        c *= k;
    }
    if (covExposed || covFailed > 0)
        return f4::Lerp(CS().fCombatCoverAdvanceInvalidAttackFailedBonus, c, 1.f);
    return covThreat ? f4::Lerp(CS().fCombatCoverAdvanceThreatenedBonus, c, 1.f) : c;
}

// ---- finding it and getting there
struct FindCover : f4::Behavior  // 0x1411BC8A0, 0x1411BCF40, 0x1411BD3B0
{
    aicover::Search look;
    float radius;
    int state = 0;  // 0 looking, 1 on the way, 2 waiting for someone's covering fire
    Tick check;
    explicit FindCover(float radius) : radius(radius) {}
    virtual bool Ask(Fight& f, aicover::Want& w)
    {
        w.best = f.CoverRanges(w.most, true);
        w.radius = radius > 0.f ? radius : g_f.CoverSearchDistance(f.me);
        w.path = w.radius * CS().fCombatCoverSearchDistanceMult;
        return true;
    }
    virtual void Found(Fight&) {}
    void Run(Fight& f)
    {
        f.LeavePlace();
        f.Go(look.found.hide, kRun);
        f.Note(Name());
        state = 1;
        check.Set(CS().fCombatCoverCheckCoverLocationInitialTime);
    }
    virtual const char* Name() { return radius > 0.f ? "another cover" : "to cover"; }
    void Enter(f4::Thread& t) override
    {
        Fight& f = *g_now;
        aicover::Want w;
        w.self = f.a;
        memcpy(w.target, f.to, 12);
        f.Eyes(w.eye, f.target, f.to);
        memcpy(w.look, w.eye, 12);
        w.eye[2] -= 25.f;
        w.over = f.covOver, w.left = f.covLeft;
        Others(w);
        if (!f.target || !Ask(f, w) || w.best.hi - w.best.lo < CS().fCombatCoverMinimumRangeSize)
        {
            if (g_probe)
                fprintf(g_probe, "aisearch\t%u\t%.1f\t%08X\t%s: not asked\t%.0f\t%.0f\n", g_frame, NowMs(), f.id, Name(), w.best.lo, w.best.hi);
            if (radius <= 0.f)
                f.covDelay.Set(CS().fCombatCoverSearchFailedDelayMin);
            return Fail(t);
        }
        look.Start(w, Pos(f.a));
    }
    void Update(f4::Thread& t) override
    {
        Fight& f = *g_now;
        if (state == 0)
        {
            // a place is held from the moment someone finds it: asked anew each frame, as F4's own search asks the reservations
            look.w.taken.clear();
            Others(look.w);
            if (!look.Go(96))
                return;
            if (g_probe)
                fprintf(g_probe, "aisearch\t%u\t%.1f\t%08X\t%s\t%d\t%u\t%.0f\t%.0f\t%.0f\t%.0f\t%.0f\t%u\t%u\t%u\t%u\t%u\t%u\t%u\n", g_frame, NowMs(), f.id, Name(), look.ok, look.tried,
                        look.w.radius, look.w.best.lo, look.w.best.hi, look.w.most.lo, look.w.most.hi, aicover::g_why[0], aicover::g_why[1], aicover::g_why[2],
                        aicover::g_why[3], aicover::g_why[4], aicover::g_why[5], aicover::g_why[6]);
            memset(aicover::g_why, 0, sizeof aicover::g_why);
            if (!look.ok)
            {
                if (!f.hasCov)
                    f.covDelay.Set(CS().fCombatCoverSearchFailedDelayMax);
                return Fail(t);
            }
            f.going = look.found, f.isGoing = true;
            Found(f);
            if (f.AskSupport(look.found.hide, false) && !f.SupportReady())
            {
                state = 2;
                f.Note("waits for covering fire");
                return;
            }
            return Run(f);
        }
        if (state == 2)
        {
            if (f.SupportReady())
                Run(f);
            return;
        }
        if (f.walkState == 3)
            return Fail(t);
        float *p = Pos(f.a), dx = p[0] - look.found.hide[0], dy = p[1] - look.found.hide[1];
        if (f.walkState != 1 || dx * dx + dy * dy < 24.f * 24.f)
        {
            if (dx * dx + dy * dy > CS().fCombatCoverEnterDistance * CS().fCombatCoverEnterDistance)
                return Fail(t);
            f.Stop();
            f.TakePlace(look.found);
            return t.Ascend();
        }
        if (!check.Over())
            return;
        check.Set(CS().fCombatCoverCheckCoverLocationUpdateTime);
        if (!f.StillGood(look.found))
            return Fail(t);
        if (f.dist < CS().fCombatCoverCheckTargetDistance)  // running at him
        {
            float turn = remainderf(atan2f(-dx, -dy) - atan2f(f.to[0] - p[0], f.to[1] - p[1]), 6.2831853f);
            if (fabsf(turn) < CS().fCombatCoverCheckTargetAngle / kRad2DegF)
                Fail(t);
        }
    }
    void Abort(f4::Thread& t) override { t.Ascend(); }
    void Exit(f4::Thread&) override
    {
        g_now->isGoing = false;
        g_now->covered.reset();
        g_now->Stop();
    }
    static void Others(aicover::Want& w);  // the places held
};
struct AdvanceCover : FindCover  // 0x1411BDA40
{
    AdvanceCover() : FindCover(0.f) {}
    const char* Name() override { return "advance to cover"; }
    bool Ask(Fight& f, aicover::Want& w) override
    {
        f4::Range o = f.Optimal();
        bool in = f.dist < f.reach.maximum;
        if (f.dist < f4::Lerp(CS().fCombatCoverAdvanceOptimalRangeMult, o.lo, o.hi))
            return false;
        float to = std::max(0.f, f.dist - (in ? CS().fCombatCoverAdvanceMinAdvanceDistanceMin : CS().fCombatCoverAdvanceMinAdvanceDistanceMax));
        f4::Range none;
        w.best = f.CoverRanges(none, false);
        w.best.hi = std::min(w.best.hi, to), w.best.lo = std::min(w.best.lo, w.best.hi);
        w.most = {w.best.lo, std::min(f.reach.maximum, to)};
        w.radius = f.dist + CS().fCombatCoverAdvanceSearchRadiusOffset;
        w.path = f.dist + CS().fCombatCoverAdvanceSearchDistanceOffset;
        float* p = Pos(f.a);
        for (int i = 0; i < 3; ++i)
            w.ball[i] = (p[i] + f.to[i]) * .5f;
        w.ball[3] = f.dist * .5f + CS().fCombatCoverAdvanceSearchCenterOffset;
        // out of where he aims
        float h = Rot(f.target)[2], d = remainderf(atan2f(p[0] - f.to[0], p[1] - f.to[1]) - h, 6.2831853f), aim = CS().fCombatCoverAdvanceTargetAimAngle / kRad2DegF;
        if (fabsf(d) > aim && fabsf(d) < 1.5707963f)
        {
            float n = (aim + 1.5707963f) * (d < 0.f ? -1.f : 1.f) + h + 3.1415927f;
            w.away[0] = sinf(n), w.away[1] = cosf(n);
        }
        return true;
    }
};
// APPROX(cover-connected): F4 walks the cover edges joined to this one, 512 units along them each way (0x1411BFB20), and takes one at
// random; here any good place within 512 but this one
struct ChangePosition : FindCover
{
    ChangePosition() : FindCover(CS().fCombatCoverChangePositionRadius) {}
    const char* Name() override { return "another place in cover"; }
    bool Ask(Fight& f, aicover::Want& w) override
    {
        if (!f.hasCov)
            return false;
        w.best = f.CoverRanges(w.most, false);
        if (f.seen)
            w.best.hi = std::min(w.best.hi, 1e9f);
        else
            w.best.hi = std::min(w.best.hi, f.dist), w.most.hi = std::min(w.most.hi, f.dist);
        w.radius = CS().fCombatCoverChangePositionRadius;
        w.path = w.radius * CS().fCombatCoverChangePositionSearchDistanceMult;
        w.taken.push_back(&f.cov);
        return true;
    }
};
struct ChangeStance : f4::Behavior  // 0x1411C2150: crouched to standing and back, at an edge high enough for both
{
    Tick given;
    void Enter(f4::Thread& t) override
    {
        Fight& f = *g_now;
        aicover::Spot s = f.cov;
        if (!f.hasCov || s.kind == aicover::kLow || !s.high || !aicover::Angle(s, f.to, 0.f))
            return Fail(t);
        s.kind = s.kind == aicover::kMid ? aicover::kHigh : aicover::kMid;
        s.st = s.Left() ? (s.kind == aicover::kMid ? &aicover::kCrouchedLeft : &aicover::kStandingLeft)
                        : (s.kind == aicover::kMid ? &aicover::kCrouched : &aicover::kStanding);
        float g[3], e[3];
        aicover::GunAt(s, f.to, g);
        f.Eyes(e, f.target, f.to);
        e[2] -= 25.f;
        if (!Sees(f.a, g, e))
            return Fail(t);
        f.Lean(false);
        f.cov = s;
        f.covThreat = false;
        f.covAttacked = -FLT_MAX;
        lean::Enter(f.a, s.st->set, s.hide);
        f.Note(s.kind == aicover::kMid ? "crouches in cover" : "stands in cover");
        given.Set(.5f);
    }
    void Update(f4::Thread& t) override
    {
        if (given.Over())
            t.Ascend();
    }
};
struct ChangeDirection : f4::Behavior  // 0x1411C25B0, 0x1411C2860: over a low wall, the other hand once the target is on that side
{
    Tick given;
    void Enter(f4::Thread& t) override
    {
        Fight& f = *g_now;
        if (!f.hasCov || !f.target || f.cov.kind != aicover::kLow || !lean::Can(f.a, "ol"))
            return Fail(t);
        aicover::Spot& s = f.cov;
        float d = aicover::Delta(aicover::Turn(f.to[0] - s.at[0], f.to[1] - s.at[1]), aicover::Turn(s.wall[0], s.wall[1])) * kRad2DegF;
        if (g_probe)
            fprintf(g_probe, "aiside\t%u\t%.1f\t%08X\t%s\t%.0f\n", g_frame, NowMs(), f.id, s.st->set, d);
        if ((s.Left() ? d : -d) <= CS().fCombatCoverChangeDirectionAngle && !g_wishSide)
            return Fail(t);
        f.Lean(false);  // StopAttackFromCover, in ChangeCoverStance 0x1411BA9D0
        s.st = s.Left() ? &aicover::kOver : &aicover::kOverLeft;
        lean::Enter(f.a, s.st->set, s.hide);
        f.Note("other side");
        given.Set(CS().fCombatCoverChangeDirectionWaitTime);
    }
    void Update(f4::Thread& t) override
    {
        if (given.Over() && lean::Phase(g_now->a) == 0)
            t.Ascend();
    }
};
struct RushFromCover : Move  // 0x1411BE920, 0x1411BEE00
{
    float limit = 0.f;
    bool waits = false;
    void Run(Fight& f)
    {
        waits = false;
        f.LeavePlace();
        f.Go(f.to, kRun);
        f.Note("rush");
    }
    void Exit(f4::Thread& t) override
    {
        g_now->covered.reset();
        Move::Exit(t);
    }
    bool Start(Fight& f) override
    {
        limit = std::min(f.Optimal().hi * CS().fCombatCoverRushOptimalRangeMult, f.reach.maximum);
        if (!f.target || (f.dist <= limit && !g_wishPair))
            return false;
        waits = f.AskSupport(f.to, false) && !f.SupportReady();
        if (!waits)
            Run(f);
        every = CS().fCombatCoverRushUpdateTime;
        return true;
    }
    bool Enough(Fight& f) override { return f.seen && f.dist < f.Optimal().hi; }
    void Update(f4::Thread& t) override
    {
        Fight& f = *g_now;
        if (waits)
        {
            if (f.SupportReady())
                Run(f);
            return;
        }
        if (f.walkState == 3)
            return Fail(t);
        if (f.walkState == 1 && look.Over())
        {
            look.Set(every);
            if (Enough(f))
                f.Stop();
        }
        if (f.walkState != 1)
        {
            f.covDelay.Set(CS().fCombatCoverRushCoverSearchDelayTime);
            t.Abort();
        }
    }
};

// ---- fighting from it
struct WaitBehindCover : f4::Behavior, Supporter  // 0x1411C19A0, 0x1411C1D00, asked for covering fire 0x1411C1F20
{
    Tick wait;
    float given;  // the tree's own time, or -1
    explicit WaitBehindCover(float given) : given(given) {}
    void Enter(f4::Thread&) override
    {
        Fight& f = *g_now;
        f.Lean(false);
        f.LookAtWall(true);
        wait.Set(given >= 0.f                                                  ? given
                 : Clock() - f.covAt < CS().fCombatCoverEnteredCoverRecentlyTime ? CS().fCombatCoverWaitTimeShort
                 : f.covFailed > 0                                            ? CS().fCombatCoverWaitTimeAttackFailed
                                                                              : g_f.CoverWaitTime(f.me));
        f.Note("behind cover");
        f.supporter = this;
        if (!f.Reloading() && shot::ClipCount(f.a) < f.clip && g_f.TimeUntilReload(f.me, f.gun, shot::ClipCount(f.a)) < CS().fCombatCoverWaitReloadTimeThreshold)
            ((void(__thiscall*)(void*))0x008a8840)(f.a);
    }
    void Update(f4::Thread& t) override
    {
        Fight& f = *g_now;
        f.LookAtWall(true);
        float s = wait.Since(), k = CS().fCombatCoverWaitCheckLOSTime;
        if (!wait.Over() && !(s >= k && Clock() - f.seenAt < s - k))
            return;
        if (f.Reloading())
            wait.length = CS().fCombatCoverWaitRetryTime + s;
        else
            t.Ascend();
    }
    void Asked(Fight& f, const Support& s) override;
    void Exit(f4::Thread&) override { g_now->supporter = nullptr, g_now->LookAtWall(false); }
};
struct AttackFromCover : f4::Behavior, Supporter  // 0x1411C0B20, 0x1411C0D30, a hit 0x1411C13B0, asked for covering fire 0x1411C1290
{
    Tick wait, attack;
    float hitSeen = 0.f;
    void Enter(f4::Thread& t) override
    {
        Fight& f = *g_now;
        wait.Set(f.covFailed > 0 ? CS().fCombatCoverAttackFailedMaxWaitTime : CS().fCombatCoverAttackMaxWaitTime);
        hitSeen = f.hitAt;
        f.supporter = this;
        f.Note(f.supports ? "leans out to cover him" : "leans out");
        if (!f.Lean(true))
            Fail(t);
    }
    void Update(f4::Thread& t) override
    {
        Fight& f = *g_now;
        if (f.hitAt != hitSeen)
        {
            hitSeen = f.hitAt;
            Hit(f);
        }
        if (attack.On())
        {
            if (!attack.Over())
            {
                // gun state 4: reloading (the same number CheckShouldReload 0x14088FB00 asks for), or pulled back in: IsHidingBehindCover
                if (f.Reloading() || lean::Phase(f.a) == 0)
                    t.Ascend();
                return;
            }
            attack.length = CS().fCombatCoverAttackUpdateTime + attack.Since();
            if (f.Firing())
                return;
            if (Clock() - f.lastShot >= CS().fCombatCoverAttackMaxWaitTime)
                return t.Ascend();
            if (f.dist > CS().fCombatCoverAttackStopTargetMinDistance && (Clock() - f.hitAt < CS().fCombatCoverAttackStopAttackedTime || f.TargetAims(30.f)  // 0x145ADA214
                                                                          ))
                t.Ascend();
            return;
        }
        if (wait.Over())
            return t.Ascend();
        if (Clock() - f.lastShot <= wait.Since())  // his first round from here
            attack.Set(g_f.CoverAttackTime(f.me));
    }
    void Hit(Fight& f)
    {
        if (!attack.On() && wait.Since() / wait.length <= CS().fCombatCoverAttackStopWaitTimePercent)
            return;
        if (RandRange(0.f, 1.f) > g_f.CoverAttackStopChance(f.me, f.HurtShare()))
            return;
        float c = f4::Lerp(attack.On() ? attack.Since() / std::max(attack.length, .01f) : 0.f, CS().fCombatCoverAttackStopBlindFireChanceMax, CS().fCombatCoverAttackStopBlindFireChanceMin);
        if (RandRange(0.f, 1.f) <= c && f.CanBlindFire())
        {
            f.Lean(false);
            f.blindSoon = true;
            attack.start = attack.On() ? attack.start : Clock();
            attack.length = RandRange(CS().fCombatCoverAttackStopBlindFireTimeMin, CS().fCombatCoverAttackStopBlindFireTimeMax) + Clock() - attack.start;
            f.Note("hit: fires blind");
        }
        else
            (attack.On() ? attack : wait).length = 0.f, f.Note("hit: back behind");
    }
    void Asked(Fight& f, const Support& s) override;
    void Exit(f4::Thread&) override
    {
        g_now->supporter = nullptr;
        g_now->CoverResult(attack.On());
    }
};
struct BlindFire : f4::Behavior  // 0x1411C1690, 0x1411C1780
{
    Tick wait, fire;
    void Enter(f4::Thread& t) override
    {
        Fight& f = *g_now;
        if (!f.Lean(false))
            return Fail(t);
        f.blindSoon = true;
        wait.Set(CS().fCombatCoverBlindFireMaxWaitTime);
        f.Note("blind fire");
    }
    void Update(f4::Thread& t) override
    {
        Fight& f = *g_now;
        if (fire.On())
        {
            if (fire.Over() || f.Reloading() || (!f.Firing() && Clock() - f.lastShot > 1.f))
                t.Ascend();
        }
        else if (wait.Over())
            t.Ascend();
        else if (Clock() - f.lastShot <= wait.Since())
            fire.Set(g_f.CoverBlindFireTime());
    }
    void Exit(f4::Thread&) override
    {
        g_now->BlindOff();
        g_now->CoverResult(fire.On());
    }
};
void Fight::CoverResult(bool shot)  // 0x1411BBE90
{
    covFailed = shot ? 0 : covFailed + 1;
    covAttacked = Clock();
    supports.reset();
    BlindOff();
}
void FindCover::Others(aicover::Want& w)
{
    // his own too: F4's reservations don't ask whose they are (ReserveCover 0x141004670, FindClosestFreeSegment 0x141004CA0)
    for (auto& p : g_fights)
    {
        if (p.second->hasCov)
            w.taken.push_back(&p.second->cov);
        if (p.second->isGoing)
            w.taken.push_back(&p.second->going);
    }
}
