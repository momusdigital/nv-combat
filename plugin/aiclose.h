// aiclose.h: what Fallout 4's close fighters share (25 Dec 2026; v2/PLAN.md): the deathclaw (aiclaw.h) and people with a melee weapon or bare
// hands (aimelee.h). Included in nvcombat.cpp, main thread.
//
// Fallout 4's own Melee and CloseMovement trees on ai.h's runner. What acts is New Vegas's: its move procedure, its attack groups
// (Pawn::TryAttack 0x008935F0), its hits and damage.
//
// Hook sites taken: 0x008991E2 (whom a swing strikes, inside 0x008990F0); 0x009E5C76, 0x009E723F (whom a walker steers round, 0x009E5690);
// 0x009D83FA (whom a combat path keeps off, 0x009892A0).
#pragma once

namespace cq
{
using claw::At;
using ai::Clock;
using ai::Tick;
enum { kFast = 1 };  // Fallout 4's fast walk (fCombatPathingSpeedValueFastWalk): New Vegas's movement mode 1

// one of the race's attacks (ATKD, Fallout4.esm): chance, the way it strikes and half its width in degrees, seconds until the next one; and
// from the clip itself: its length, when it hits, how far it has gone by then and in all (right, forward)
struct Swing
{
    std::string name, clip, second, group;
    float chance, angle, half, recover;
    int id;
    float length, hit, hx, hy, x, y;
    bool legs = false;  // taken on the run, moved by the legs (Fallout 4's negative distance)
    bool turns = false;  // it still turns to its target in this one (Fallout 4's graph: bAllowRotation, or not driven by the clip at all)
};
int GroupId(const char* name)
{
    for (int i = 0; i < 245; ++i)
        if (const char* m = *(const char**)(0x011977D8 + 0x24 * i); m && !_stricmp(m, name))
            return i;
    return -1;
}
float ScaleOf(void* a) { return ((float(__thiscall*)(void*))0x00567400)(a); }
float Turn(float from, float to) { return remainderf(to - from, 6.2831853f); }
float Bearing(const float* from, const float* to) { return atan2f(to[0] - from[0], to[1] - from[1]); }

// whom the swing under way may strike, for the hook on the thread that runs the animation
struct Strike
{
    float angle, half, until;
    void* target;
    volatile float hitAt;
};
CRITICAL_SECTION g_cs;
std::map<void*, Strike> g_strikes;  // under g_cs
std::map<void*, void*> g_heading;    // who walks at whom; under g_cs
UInt32 g_avoidNext[2] = {0, 0};
UInt32 g_off = 0, g_offProc = 0;     // New Vegas's attack procedures taken off, the last one's table
volatile long g_let = 0;             // times the one he walks at was no obstacle
UInt32 g_strikeNext = 0, g_struck = 0, g_swung = 0, g_refused = 0;

struct Closer : ai::Fight
{
    float size = 1.f, wide = 42.f, theirs = 42.f, extents = 42.f, reachOut = 100.f;  // both widths, F4's; the bodies' share of a swing's reach and the weapon's
    std::vector<Tick> recover;
    int swing = -1, lastSwing = -1;  // under way; the one before
    float swingAt = -FLT_MAX, swungAt = -FLT_MAX, drivenEnd = -FLT_MAX, struckAt = Clock();
    bool sprints = false;
    float tvel[2] = {0.f, 0.f}, twas[2] = {0.f, 0.f}, tAt = 0.f;
    void* tref = nullptr;
    bool hasPlace = false;
    float place = 0.f;               // the way from the target to where it means to stand
    bool past = false;               // charging back into range: looks where it runs

    Closer(void* a, void* ctl) : ai::Fight(a, ctl) {}
    Closer* Close_() override { return this; }
    float Widths() const { return wide + theirs; }
    // no nearer than this of its own will: F4's three quarters of both widths, or its body's own length ahead (aiclaw.h)
    virtual float Ahead() const { return 0.f; }
    virtual float Keep() const { return Widths() * .75f; }
    float Reach() const { return extents + reachOut; }  // CombatInventory's optimal minimum: the bodies and the weapon's reach
    // ---- what differs
    virtual const std::vector<Swing>& Table() const = 0;
    virtual float Chance(int i) const { return Table()[i].chance; }
    virtual bool Limb(const Swing&) const { return false; }  // the one it needs is broken
    virtual float Quick() const { return 1.f; }              // how much faster than the clip the weapon swings
    virtual void Ready(int /*i*/) {}                         // its clip in place of New Vegas's; and out again
    virtual void Unready() {}
    virtual void Began() {}
    virtual void SetSprint(bool /*on*/) {}
    virtual bool Chains() const { return false; }            // he may swing again the moment the clip is over
    virtual float TheirWidth() const { return 42.f; }
    virtual float TheirReach() const { return FLT_MAX; }
    virtual float TheirHit() const { return FLT_MAX; }       // seconds until the target's own blow gets here, if it staggers
    virtual bool Driven() const { return swing >= 0 || dg::Sliding(a) || ai::Busy(a); }
    // New Vegas's own attack procedure (CombatProcedureAttackMelee) is still on when he is taken over. It asked for paths of its own beside ours,
    // round the player by 512 (0x009CE5B0, fMovementNearTargetAvoidRadius): the deathclaw kept off and ran wide (26 Dec 2026)
    void Hands() override
    {
        if (void* p = ctl && !g_hasty ? ai::At<void*>(ctl, ai::kGunProc) : nullptr)
        {
            g_offProc = ai::At<UInt32>(p, 0), ++g_off;
            ai::PutOn(ctl, ai::kGunProc, nullptr);
        }
    }

    bool Swinging() const { return swing >= 0; }
    bool Turning() const { return Swinging() && Table()[swing].turns && !g_hasty; }
    virtual float TurnRate() const { return 3.1415927f; }  // radians a second, in place
    void LookAt(bool on)  // the controller's look-at slot of the attack procedure (0x00996E60, read by 0x00981740)
    {
        if (!ctl)
            return;
        float* p = &At<float>(ctl, 0x128 + 12);
        memcpy(p, to, 12);
        p[2] += 90.f;
        At<UInt8>(ctl, 0x141) = on ? 4 : 0;
    }
    void Sprint(bool on)
    {
        if (sprints == on)
            return;
        sprints = on;
        SetSprint(on);
    }
    void Leave()  // from the last class's own destructor: the leaves still need it whole
    {
        ai::Fight* was = ai::g_now;
        ai::g_now = this;
        trees.Stop();
        ai::g_now = was;
        EnterCriticalSection(&g_cs);
        g_strikes.erase(a), g_heading.erase(a);
        LeaveCriticalSection(&g_cs);
        if (!ctl)
            return;
        LookAt(false);
        Sprint(false);
        Unready();
    }
    // walk towards p, or turn the walk under way to it: New Vegas starts a new path when its state is put back (MoveProcedure 0x009D6CA0).
    // It finds paths on another thread and drops the one it looks for when asked for a new one, running on along the old one meanwhile: asked
    // again before each was found, a deathclaw ran straight on for two and a half seconds while the player crossed in front (26 Dec 2026)
    void To(const float* p, int how, bool sprint = false, bool atHim = false)
    {
        looseAt = -1.f;
        Heading(atHim ? target : nullptr);
        Sprint(sprint);
        if (walk && walkState == 1 && ai::At<void*>(ctl, ai::kMoveProc) == walk)
        {
            memcpy(walkTo, p, 12);
            if (pace != how)
                pace = how, paced = false;
            turnTo = true;
            Turned();
            return;
        }
        turnTo = false;
        Go(p, how);
        askedAt = Clock();
    }
    // Fallout 4 builds a combat path to somebody with him left out of whom it steers round (CombatPathDestinationRef::SetupRequest 0x1411DD8D0).
    // New Vegas leaves out only the one a follower follows (0x009E55E0): in a fight it laid the path in a wide bend round the player it charged
    void Heading(void* at)
    {
        EnterCriticalSection(&g_cs);
        if (at)
            g_heading[a] = at;
        else
            g_heading.erase(a);
        LeaveCriticalSection(&g_cs);
    }
    bool Seeking() const  // the mover's +0x74: a path asked for and not found yet
    {
        void* m = At<void*>(a, 0x190);
        return (walk && !At<int>(walk, 0x10)) || (m && At<UInt8>(m, 0x74));
    }
    void Turned()
    {
        if (!turnTo || (!g_hasty && Seeking() && Clock() - askedAt < 1.f))
            return;
        memcpy(&At<float>(walk, 0x14), walkTo, 12);
        At<int>(walk, 0x10) = 0;
        paced = false;  // it asks for a run again
        askedAt = Clock(), turnTo = false;
    }
    bool turnTo = false;  // walkTo has moved since the path was asked for
    float askedAt = -FLT_MAX, looseAt = -1.f;
    bool Walking() const { return walkState == 1 && looseAt < 0.f; }
    // A walk whose leaf is over goes on for a moment, so the next leaf turns it: stopped and begun again, he lost a second at each change
    void Loosen()
    {
        if (walkState == 1 && !g_hasty)
            looseAt = Clock();
        else
            Halt();
    }
    void Halt()
    {
        looseAt = -1.f;
        Heading(nullptr);
        Stop();
        Sprint(false);
        past = false;
    }
    void SenseClose()  // after Fight::Sense and the reaches
    {
        float now = Clock();
        if (looseAt >= 0.f && now - looseAt > .1f)
            Halt();
        if (walk && walkState == 1)
            Turned();
        else if (turnTo && walkState == 2)  // there, but he has moved on
            turnTo = false, Go(walkTo, pace), askedAt = now;
        if (target != tref || !target)
            tref = target, tvel[0] = tvel[1] = 0.f, tAt = 0.f, hasPlace = false;
        if (target)
        {
            float* p = Pos(target), dt = now - tAt;
            if (tAt > 0.f && dt > 0.f && dt < .5f)
                for (int i = 0; i < 2; ++i)
                    tvel[i] += ((p[i] - twas[i]) / dt - tvel[i]) * std::min(1.f, dt / .1f);
            twas[0] = p[0], twas[1] = p[1], tAt = now;
            theirs = TheirWidth();
        }
        reach.extents = extents, reach.minimum = reach.currentMax = reach.optimalMax = Reach();  // under 1024: the close tree
        reach.maximum = Reach(), reach.limit = 8192.f;
        me.group = std::max(me.group, .01f);
        EnterCriticalSection(&g_cs);
        if (auto it = g_strikes.find(a); it != g_strikes.end() && it->second.hitAt > struckAt)
            struckAt = it->second.hitAt;
        LeaveCriticalSection(&g_cs);
        if (swing >= 0)
        {
            int k = Action();
            float t = now - swingAt;
            if (Chains() && t >= Table()[swing].length / Quick() - .035f && k >= 2 && k <= 6)
            {
                // the clip is over: Fallout 4 lets him swing again from its attackWinStart. New Vegas holds him for the quarter second the idle blends in
                ((void(__thiscall*)(void*, int, void*))0x008a73e0)(a, -1, nullptr);  // Actor::SetAnimAction
                dg::g_slide.erase(a);
                EndSwing();
            }
            else if (ai::Busy(a) || t > Table()[swing].length / Quick() + .5f || (t > .25f && (k < 2 || k > 6)))
                EndSwing();
        }
    }
    // tracks its target within 512 while it comes in and always when it stands (fCombatMeleeTrackTargetDistanceMax)
    bool Tracks() const { return !past && (walkState != 1 || dist < ai::CS().fCombatMeleeTrackTargetDistanceMax); }

    // ---- what the trees ask
    float EquipSlotCount() override { return 1.f; }
    float GetEquipmentType() override { return 1.f; }  // melee
    float CheckShouldReload() override { return 0.f; }
    float CalcSpecialAttackChance() override { return 0.f; }        // the paired kill: not here
    float CalcMeleeRetargetAttackChance() override { return 0.f; }  // on another beside him, races with the flag (the deathclaw's): not here
    f4::Range Advance() const  // CalcAdvanceRanges 0x14123C080
    {
        const auto& S = ai::CS();
        float m = me.style->defensive * (target && ai::Busy(target) ? S.fCombatAdvanceRadiusStaggerMult : 1.f) - ai::g_f.Off(me);
        f4::Range mid = {S.fCombatAdvanceInnerRadiusMid, S.fCombatAdvanceOuterRadiusMid};
        f4::Range r = {f4::Lerp3(m, S.fCombatAdvanceInnerRadiusMin, mid.lo, S.fCombatAdvanceInnerRadiusMax), f4::Lerp3(m, S.fCombatAdvanceOuterRadiusMin, mid.hi, S.fCombatAdvanceOuterRadiusMax)};
        // one who defends waits a step back for his chance, but only from another who has to come as close, and only while the other keeps at it
        if (float theirReach = m > 0.f ? TheirReach() : 0.f; m > 0.f && (theirReach > r.lo + Reach() || Reach() > r.lo + theirReach || Clock() - ai::Fight::hitAt > S.fCombatAdvanceLastAttackedThreshold))
            return mid;
        return r;
    }
    float Close() const { return Advance().lo + Reach(); }
    float CloseMovement_CheckOutOfRange() override  // 0x1410F7450: where he will be half a second from now
    {
        if (AtPlace(1.f) && dist < Close())
            return false;
        float *p = Pos(a), q[3] = {to[0] + tvel[0] * .5f, to[1] + tvel[1] * .5f, to[2]};
        return ai::Dist(p, q) > Close();
    }
    // a place round the target: APPROX(close-places): Fallout 4 reserves them on a map round each target (CombatTargetMapUtilities); here
    // the way from the target it came, a body's width beside those already taken
    bool Free(float way) const
    {
        for (auto& f : ai::g_fights)
            if (f.second != this && f.second->target == target)
                if (const Closer* b = f.second->Close_(); b && b->hasPlace && fabsf(Turn(way, b->place)) < std::min(1.f, (wide + b->wide) * .5f / Reach()))
                    return false;
        return true;
    }
    bool Reserve(bool here)
    {
        float now = Bearing(to, Pos(a));
        if (here)
            return Free(now) ? (place = now, hasPlace = true) : false;
        for (int i = 0; i < 7; ++i)
        {
            float w = now + (i + 1) / 2 * (i & 1 ? .5f : -.5f);
            if (Free(w))
                return place = w, hasPlace = true;
        }
        return hasPlace = false;
    }
    bool AtPlace(float mult = ai::CS().fCombatTargetLocationRepositionAngleMult) const { return hasPlace && fabsf(Turn(Bearing(to, Pos(a)), place)) < std::min(1.f, wide / Reach()) * mult; }
    float CloseMovement_CheckOutOfPosition() override { return !AtPlace(); }  // 0x1410F76E0
    float CalcFallbackChance() override { return ai::g_f.FallbackChance(me); }
    float CalcCircleChance() override { return ai::g_f.CircleChance(me); }
    float BackoffChance() override { return ai::CS().fCombatBackoffChance; }
    // Straight from one swing into the next, as Fallout 4's graph goes: New Vegas's gate (0x008943F0) lets only a light swing be cut into. What
    // AttackActor 0x00893A40 does past it: the group, its clip, action 2, the actor's slot +0x4B0. Its speed stays the last one's
    bool Chain(int id)
    {
        void* ad = ((void*(__thiscall*)(void*))0x008b70d0)(a);
        void* was = ad ? At<void*>(ad, 0xE0 + 16) : nullptr;
        auto attack = [](UInt16 g) { return ((bool(__cdecl*)(UInt16))0x005f2540)(g); };
        if (!was || !attack(At<UInt16>(ad, 0x4C + 8)))
            return false;
        UInt16 g = ((UInt16(__thiscall*)(void*, int, int, int, int))0x00897910)(a, id, 0, 0, 0);
        if (!attack(g))
            return false;
        if (((bool(__cdecl*)(UInt16))0x005f2670)(g))
            ((void*(__thiscall*)(void*, UInt16, int, int, int))0x00494740)(ad, g, 1, -1, -1);
        else  // the light ones, with their up and down clips
            ((void(__thiscall*)(void*, int, void*))0x008b28c0)(a, id, ad);
        void* now = At<void*>(ad, 0xE0 + 16);
        if (!now)
            return false;
        ((void(__thiscall*)(void*, int, void*))0x008a73e0)(a, 2, now);
        ((void(__thiscall*)(void*, int, int))(*(void***)a)[0x4B0 / 4])(a, At<UInt16>(ad, 0x4C + 8), 1);
        return true;
    }
    // AttackActor 0x00893A40 drops a swing while the clip of the weapon's section or of its aim still comes in
    bool Settled() const
    {
        void* ad = ((void*(__thiscall*)(void*))0x008b70d0)(a);
        for (int i = 4; ad && i < 7; ++i)
            if (void* q = At<void*>(ad, 0xE0 + 4 * i); q && At<int>(q, 0x44) != 1)
                return false;
        return true;
    }
    float CanMeleeAttack() override { return !Driven() && !ai::Busy(a) && (Action() < 2 || Action() > 6) && Settled(); }  // a group asked for while the last still plays out is lost
    float CalcMeleeAttackChance() override  // 0x14123DFC0
    {
        const auto& S = ai::CS();
        float c = f4::Lerp(ai::g_f.Off(me), S.fCombatAttackChanceMin, S.fCombatAttackChanceMax);
        if (target && ((int(__thiscall*)(void*))0x008a7570)(target) == 7)  // he blocks
            c *= f4::Lerp(me.style->defensive, S.fCombatAttackChanceBlockingMultMax, S.fCombatAttackChanceBlockingMultMin);
        if (me.crippledAttack)
            c *= me.crippledAttack > 1 ? S.fCombatAttackChanceCrippledMultipleMult : S.fCombatAttackChanceCrippledSingleMult;
        float b = S.fCombatAttackChanceLastAttackBonusTime;
        return c * f4::Remap(std::min(Clock() - swungAt, b), 0.f, b, 1.f, S.fCombatAttackChanceLastAttackBonus);
    }
    // CheckAttack 0x1411656B0: where both will be when it hits
    bool Lands(const Swing& s)
    {
        const auto& S = ai::CS();
        float hit = s.hit / Quick(), h = Rot(a)[2], sn = sinf(h), cs = cosf(h), *p = Pos(a), gone = sqrtf(s.hx * s.hx + s.hy * s.hy) * size, from[3], at[3], leg[2] = {0.f, 0.f};
        auto me = nav::g_bodies.find(a);
        if (s.legs)  // F4 takes these for the legs' own movement (distance -1): as far as it runs already, and no look at the way
        {
            if (me != nav::g_bodies.end())
                leg[0] = me->second.v[0] * hit, leg[1] = me->second.v[1] * hit;
            gone = sqrtf(leg[0] * leg[0] + leg[1] * leg[1]);
            if (!g_hasty)
            {
                // Fallout 4 follows its path on at the path's speed while it swipes, no farther than the way goes (0x1410B9200 -> 0x142505F20).
                // Ours is carried by the swipe's own clip at a run, turning to him as it goes, as far as him: APPROX(claw-swipe-way)
                const float q[3] = {to[0] + tvel[0] * hit, to[1] + tvel[1] * hit, to[2]}, dx = q[0] - p[0], dy = q[1] - p[1];
                const float w = h + std::max(-TurnRate() * hit * .5f, std::min(TurnRate() * hit * .5f, Turn(h, Bearing(p, q))));
                gone = std::min(sqrtf(s.hx * s.hx + s.hy * s.hy) * size, std::max(0.f, sqrtf(dx * dx + dy * dy) - (Ahead() > 0.f ? Ahead() : Widths() * .5f)));
                leg[0] = sinf(w) * gone, leg[1] = cosf(w) * gone;
            }
        }
        bool moves = gone > S.fCombatAttackMovingAttackDistance;
        for (int i = 0; i < 3; ++i)
            from[i] = p[i];
        if (!s.legs)
            from[0] += (s.hx * cs + s.hy * sn) * size, from[1] += (s.hy * cs - s.hx * sn) * size;
        else
        {
            from[0] += leg[0], from[1] += leg[1];
            if (s.turns && !g_hasty)  // and it goes on turning to him (0x1410B27A0)
                h += std::max(-TurnRate() * hit, std::min(TurnRate() * hit, Turn(h, Bearing(from, to))));
        }
        // the player is looked half as far ahead unless they are getting away (IsActorMovingAway 0x1410B72C0)
        bool leaves = tvel[0] * (p[0] - to[0]) + tvel[1] * (p[1] - to[1]) < 0.f;
        if (g_hasty)
            leaves = fabsf(Turn(Rot(target)[2], Bearing(to, p))) <= 1.5708f;
        float k = target == ::nc::Player() && !leaves ? S.fCombatAttackPlayerAnticipateMult : 1.f;
        for (int i = 0; i < 2; ++i)
            at[i] = to[i] + tvel[i] * hit * k;
        at[2] = to[2];
        float r = extents * (moves ? S.fCombatAttackMovingAttackReachMult : 1.f) + reachOut;
        if (moves && !s.legs)  // the way must be free, him included, for most of the lunge; what is left of it ends where they meet
        {
            float end[3] = {from[0], from[1], from[2]}, over = S.fCombatAttackAllowedOverrunDistance, low = S.fCombatAttackMovingAttackDistance;
            float least = gone > over * 2.f ? gone - over : over * std::min(1.f, std::max(0.f, (gone - low) / (over * 2.f - low)));  // its standing swings go nowhere: fMinAttackDistance 0
            if (!nav::Straight(a, p, end, Radius(), least, gone / hit))
                return strcpy(whyNot, ":blocked"), false;
            memcpy(from, end, 12);
            moves = sqrtf((from[0] - p[0]) * (from[0] - p[0]) + (from[1] - p[1]) * (from[1] - p[1])) > low;
            r = extents * (moves ? S.fCombatAttackMovingAttackReachMult : 1.f) + reachOut;
        }
        float dx = at[0] - from[0], dy = at[1] - from[1], d = sqrtf(dx * dx + dy * dy);
        if (d > r || fabsf(at[2] - p[2]) > 150.f * size)
            return sprintf(whyNot, ":far%.0f/%.0f+%.0f", d, r, gone), false;
        float mult = s.angle != 0.f ? S.fCombatAttackDirectionalStrikeAngleMult : moves ? S.fCombatAttackMovingStrikeAngleMult : 1.f;
        float off = fabsf(remainderf(Bearing(from, at) - h - s.angle / kRad2DegF, 6.2831853f)) * kRad2DegF;
        if (!seen || off >= s.half * mult)
            return sprintf(whyNot, seen ? ":aside%.0f/%.0f" : ":unseen", off, s.half * mult), false;
        return true;
    }
    char whyNot[48] = "";
    bool StartAttack()  // 0x141164E50
    {
        const auto& S = ai::CS();
        if (!target || CanMeleeAttack() == 0.f)
            return false;
        float most = 0.f;
        for (const Swing& s : Table())
            most = std::max(most, sqrtf(s.hx * s.hx + s.hy * s.hy) * size);
        if (dist > Reach() + most + S.fCombatAttackCheckTargetRangeDistance || (Walking() && Clock() - drivenEnd < S.fCombatAttackAnimationDrivenDelayTime))
            return false;  // within 1.5 s of its last one only from a stand
        std::vector<int> can;
        float sum = 0.f;
        std::string why;
        float before = TheirHit();
        for (int i = 0; i < (int)Table().size(); ++i)
            if (recover[i].Over() && Chance(i) > 0.f && Table()[i].hit / Quick() < before)
                can.push_back(i), sum += Chance(i);
        while (!can.empty())
        {
            float r = RandRange(0.f, sum);
            size_t n = 0;
            while (n + 1 < can.size() && (r -= Chance(can[n])) >= 0.f)
                ++n;
            int i = can[n];
            const Swing& s = Table()[i];
            // Fallout 4 asks for its bearing here only when the swing has no direction of its own
            bool faces = s.angle != 0.f || fabsf(Turn(Rot(a)[2], Bearing(Pos(a), to))) * kRad2DegF < s.half * S.fCombatAttackStrikeAngleMult;
            const bool limb = Limb(s), lands = !limb && faces && Lands(s);
            if (RandRange(0.f, 1.f) <= Chance(i) && lands && Swings(i))
                return true;
            why += " " + s.name + (limb ? ":limb" : !faces ? ":way" : !lands ? whyNot : ":refused");
            sum -= Chance(i);
            can.erase(can.begin() + n);
        }
        if (g_probe)
            fprintf(g_probe, "noswing\t%u\t%.1f\t%08X\t%.0f\t%s\n", g_frame, NowMs(), id, dist, why.c_str());
        return false;
    }
    bool Swings(int i)
    {
        const Swing& s = Table()[i];
        Ready(i);
        Halt();
        bool ok = (Chains() && Chain(s.id)) || ((bool(__thiscall*)(void*, int))0x008935f0)(a, s.id);
        if (!ok)
        {
            ++g_refused;
            Unready();
            return false;
        }
        swing = i, swingAt = swungAt = Clock();
        recover[i].Set(s.recover);
        EnterCriticalSection(&g_cs);
        g_strikes[a] = {s.angle / kRad2DegF, s.half / kRad2DegF, Clock() + s.length / Quick(), target, struckAt};
        LeaveCriticalSection(&g_cs);
        Began();
        ++g_swung;
        did[0] = 0;  // the same again is another one
        Note(s.name.c_str());
        return true;
    }
    void EndSwing()
    {
        lastSwing = swing, swing = -1;
        drivenEnd = Clock();
        Unready();
    }
};
Closer& Now() { return *ai::g_now->Close_(); }

// ---- the leaves -----------------------------------------------------------------------------------------------------------------------
struct Attack : f4::Behavior  // 0x141167B00: over when the swing is
{
    void Enter(f4::Thread& t) override
    {
        if (!Now().StartAttack())
            ai::Fail(t);
    }
    void Update(f4::Thread& t) override
    {
        if (!Now().Swinging())
            t.Ascend();
    }
};
struct Walks : f4::Behavior  // like ai.h's Move, its path bent as the target moves
{
    Tick look;
    float goal[3] = {0.f, 0.f, 0.f};
    int how = ai::kRun;
    bool atHim = false;  // the path goes to the target himself
    virtual bool Start(Closer&) = 0;
    virtual bool Enough(Closer&) { return false; }
    virtual float Every(Closer&) { return .1f; }
    void Enter(f4::Thread& t) override
    {
        if (Now().Driven() || !Now().target || !Start(Now()))
            ai::Fail(t);
    }
    void Update(f4::Thread& t) override
    {
        Closer& b = Now();
        if (b.Driven())
            return;  // a swing carries it: the path starts again after
        if (b.walkState == 3)
            return ai::Fail(t);
        if (b.walkState == 0 && !Enough(b))
            b.To(goal, how, b.sprints, atHim);
        else if (b.walkState != 1)
            return t.Ascend();
        if (look.Over())
        {
            look.Set(Every(b));
            if (Enough(b))
                t.Ascend();
        }
    }
    void Abort(f4::Thread& t) override { t.Ascend(); }
    void Exit(f4::Thread&) override
    {
        Now().Loosen();
    }
};
bool Beyond(const float* p, const float* q, float d) { return ai::Dist(p, q) > d; }
struct Advance : Walks  // 0x1410F7BE0, 0x1410F8180
{
    Advance() { atHim = true; }
    void Aim(Closer& b)
    {
        // Fallout 4 gives its path a radius and stops on the way; ours goes to a point inside it, and never one so near that New Vegas's
        // walker takes him to be there already
        // It goes to where he will be in half a second (CombatPathDestinationActor 0x1411DE4B0): to where he is, it hopped along behind him
        const float T = g_hasty ? 0.f : ai::CS().fCombatAnticipateTime, *p = Pos(b.a), at[3] = {b.to[0] + b.tvel[0] * T, b.to[1] + b.tvel[1] * T, b.to[2]};
        const float from = !g_hasty && b.AtPlace() ? Bearing(at, p) : b.place;  // the side it comes from is its own: straight at him
        float d = std::min(b.Close() * .8f, std::max(b.Keep(), (g_hasty ? b.dist : ai::Dist(p, at)) - 64.f));
        if (!g_hasty && b.tvel[0] * b.tvel[0] + b.tvel[1] * b.tvel[1] > 3600.f)  // he goes on: no steps of 64 units after him
            d = std::min(d, b.Keep());
        goal[0] = at[0] + sinf(from) * d, goal[1] = at[1] + cosf(from) * d, goal[2] = at[2];
    }
    bool Start(Closer& b) override
    {
        if (!b.Reserve(false))
            return false;
        Aim(b);
        Run(b);  // however short: a failure here sends him off to surround
        b.Note("advance");
        return true;
    }
    void Run(Closer& b)
    {
        // CombatApproachTargetPathController 0x1408AF7E0: sprints from 768, until 640, unless he comes to it
        float away = 0.f, w = Bearing(Pos(b.a), b.to), v = sqrtf(b.tvel[0] * b.tvel[0] + b.tvel[1] * b.tvel[1]);
        if (v > 1.f)
            away = (sinf(w) * b.tvel[0] + cosf(w) * b.tvel[1]) / v;
        bool sprint = b.dist > ai::CS().fCombatApproachTargetSprintStopRange - (b.sprints ? ai::CS().fCombatApproachTargetSprintBufferDistance : 0.f) && (v < 60.f || away > -.5f);
        b.To(goal, ai::kRun, sprint, true);
    }
    float Every(Closer& b) override { return b.dist < ai::CS().fCombatApproachTargetSprintStopRange ? ai::CS().fCombatApproachTargetSlowdownUpdateTime : ai::CS().fCombatApproachTargetUpdateTime; }
    bool Enough(Closer& b) override
    {
        if (b.dist <= b.Close() && sqrtf(b.tvel[0] * b.tvel[0] + b.tvel[1] * b.tvel[1]) < 30.f)
            return b.AtPlace() || b.Reserve(true);
        float old[3] = {goal[0], goal[1], goal[2]};
        // his side of him, kept while he circles, would have it run round him: it takes the side it comes from, if nobody has it
        if (b.dist > b.Close() * 2.f)
            b.Reserve(false);
        else if (!g_hasty && !b.AtPlace())
            b.Reserve(true);
        Aim(b);
        if (Beyond(old, goal, std::max(24.f, b.dist * .1f)))
            Run(b);
        else
            memcpy(goal, old, 12);
        return false;
    }
};
struct Surround : Walks  // 0x1410F8750
{
    bool Start(Closer& b) override
    {
        float lo = b.Close() + ai::CS().fCombatSurroundDistanceMin, hi = b.Close() + ai::CS().fCombatSurroundDistanceMax, k = Bearing(b.to, Pos(b.a)), d = (lo + hi) * .5f;
        if (b.dist <= hi && b.dist >= lo)
            return false;
        goal[0] = b.to[0] + sinf(k) * d, goal[1] = b.to[1] + cosf(k) * d, goal[2] = b.to[2];
        b.To(goal, how);
        b.Note("surround");
        return true;
    }
};
struct Reposition : Advance  // 0x1410F8580: where it stands, if nobody has it
{
    void Enter(f4::Thread& t) override
    {
        if (Now().Reserve(true))
            t.Ascend();
        else
            Advance::Enter(t);
    }
};
struct FallBack : Walks  // 0x1410F8D50, 0x1410F90F0
{
    FallBack() { how = kFast; }
    Tick wait;
    bool Start(Closer& b) override
    {
        const auto& S = ai::CS();
        float w = Bearing(b.to, Pos(b.a)), v = b.tvel[0] * sinf(w) + b.tvel[1] * cosf(w);
        if (fabsf(Turn(Rot(b.target)[2], w)) > 1.0472f || v < -60.f)  // in front of him, and he isn't leaving
            return false;
        float d = f4::Lerp(b.me.style->fallback, S.fCombatFallbackDistanceMin, S.fCombatFallbackDistanceMax) + b.Reach() - b.dist;
        if (d < S.fCombatFallbackMinMovementDistance)
            return false;
        float* p = Pos(b.a), g[3] = {p[0] + sinf(w) * d, p[1] + cosf(w) * d, p[2]};
        if (!nav::Straight(b.a, p, g, b.Radius(), S.fCombatFallbackMinMovementDistance))
            return false;
        memcpy(goal, g, 12);
        b.To(goal, how);
        b.Note("fall back");
        return true;
    }
    void Update(f4::Thread& t) override
    {
        Closer& b = Now();
        if (wait.On())
        {
            if (wait.Over())
                t.Ascend();
        }
        else if (!b.Driven() && b.walkState == 2)
            wait.Set(ai::g_f.FallbackWaitTime(b.me));
        else
            Walks::Update(t);
    }
};
struct Circle : Walks  // 0x1410F9CC0, 0x1410FA340, its angle 0x14123C2E0
{
    bool distant;  // from out of range: 0x1410FAE00
    explicit Circle(bool distant = false) : distant(distant) { how = kFast; }
    bool Start(Closer& b) override
    {
        const auto& S = ai::CS();
        float w = Bearing(b.to, Pos(b.a));
        if (!distant && fabsf(Turn(Rot(b.target)[2], w)) * kRad2DegF > S.fCombatCircleViewConeAngle * .5f)
            return false;
        float most = S.fCombatCircleAngleMax, r = RandRange(S.fCombatCircleAngleMin, most) * (b.target == ::nc::Player() ? S.fCombatCircleAnglePlayerMult : 1.f);
        r = std::min(most, std::max(r, std::max(b.wide * S.fCombatCircleMinDistanceWidthMult, S.fCombatCircleMinDistance) / std::max(b.dist, 1.f) * kRad2DegF)) / kRad2DegF;
        bool left = RandRange(0.f, 1.f) < .5f;
        for (int i = 0; i < 2; ++i, left = !left)
        {
            float k = w + (left ? r : -r), d = distant ? b.dist : std::max(b.dist, b.Reach()), g[3] = {b.to[0] + sinf(k) * d, b.to[1] + cosf(k) * d, Pos(b.a)[2]};
            if ((!distant && !b.Free(k)) || !nav::Straight(b.a, Pos(b.a), g, b.Radius(), S.fCombatCircleMinMovementDistance))
                continue;
            memcpy(goal, g, 12);
            if (!distant)
                b.place = Bearing(b.to, goal), b.hasPlace = true;
            b.To(goal, how);
            b.Note(distant ? "circle, far" : left ? "circle left" : "circle right");
            return true;
        }
        return false;
    }
    bool Enough(Closer& b) override { return !distant && (b.dist > ai::CS().fCombatCircleDistanceMax + b.Reach() || ai::Dist(goal, b.to) < ai::CS().fCombatCircleMinDistanceMult * b.Reach()); }
};
struct Backoff : Walks  // 0x1410FA710
{
    Backoff() { how = kFast; }
    bool Start(Closer& b) override
    {
        float w = Bearing(b.to, Pos(b.a)), v = b.tvel[0] * sinf(w) + b.tvel[1] * cosf(w), d = b.Close() - b.dist;
        if (v < -60.f || b.dist > ai::CS().fCombatBackoffMinDistanceMult * b.Close())
            return false;
        float* p = Pos(b.a), g[3] = {p[0] + sinf(w) * d, p[1] + cosf(w) * d, p[2]};
        if (d < 32.f || !nav::Straight(b.a, p, g, b.Radius(), 32.f))
            return false;
        memcpy(goal, g, 12);
        b.To(goal, how);
        b.Note("back off");
        return true;
    }
};
// whom a swing strikes (0x009A60E0: its combat target when he stands in front of it). A side swipe reaches past that cone, so for a
// swing of ours the swing's own width decides (Fallout 4's strike angle)
void* __cdecl StrikeHook(void* a, float reach)
{
    void* hit = nullptr;
    bool ours = false;
    EnterCriticalSection(&g_cs);
    auto it = g_strikes.find(a);
    if (it != g_strikes.end() && Clock() < it->second.until + .2f)
    {
        ours = true;
        Strike& s = it->second;
        void* t = s.target;
        if (t && fabsf(remainderf(Bearing(Pos(a), Pos(t)) - Rot(a)[2] - s.angle, 6.2831853f)) < s.half && ((float(__cdecl*)(void*, void*, int))0x009a64d0)(a, t, 1) <= reach)
            hit = t, s.hitAt = Clock(), ++g_struck;
        if (g_probe)
            fprintf(g_probe, "strike\t%u\t%.1f\t%08X\t%d\t%.0f\t%.0f\t%.0f\n", g_frame, NowMs(), FormID(a), hit != nullptr, t ? ai::Dist(Pos(a), Pos(t)) : -1.f,
                    t ? remainderf(Bearing(Pos(a), Pos(t)) - Rot(a)[2], 6.2831853f) * kRad2DegF : 0.f, reach);
    }
    LeaveCriticalSection(&g_cs);
    return ours ? hit : ((void*(__cdecl*)(void*, float))g_strikeNext)(a, reach);
}
// New Vegas's list of those in the way (0x009E5690: actor, request, movement flags, direction, handler, list of {actor, how much})
template <int N> void __cdecl InTheWay(void* a, void* request, UInt32 flags, void* dir, void* handler, void* list)
{
    ((void(__cdecl*)(void*, void*, UInt32, void*, void*, void*))g_avoidNext[N])(a, request, flags, dir, handler, list);
    if (!At<UInt32>(list, 8))
        return;
    void* at = nullptr;
    EnterCriticalSection(&g_cs);
    if (g_probe)
        for (UInt32 i = 0; i < At<UInt32>(list, 8); ++i)
        {
            void* w = At<void**>(list, 4)[i * 2];
            fprintf(g_probe, "inway\t%u\t%.1f\t%08X\t%d\t%08X\t%.0f\t%d\t%d\n", g_frame, NowMs(), FormID(a), N, FormID(w), ai::Dist(Pos(a), Pos(w)), (int)At<UInt32>(w, 0x108),
                    (int)(g_heading.count(a) && g_heading[a] == w));
        }
    if (auto it = g_heading.find(a); it != g_heading.end())
        at = it->second;
    LeaveCriticalSection(&g_cs);
    if (!at || g_hasty)
        return;
    struct Entry { void* who; float weight; };
    Entry* e = At<Entry*>(list, 4);
    UInt32 n = 0, all = At<UInt32>(list, 8);
    for (UInt32 i = 0; i < all; ++i)
        if (e[i].who != at)
            e[n++] = e[i];
    if (n != all)
        At<UInt32>(list, 8) = n, InterlockedIncrement(&g_let);
}
// New Vegas's combat path keeps 512 off every target half way along it (CombatGroup 0x009892A0, fMovementTargetAvoidRadius, cost 25), all but the
// one its own charges go to (move modes 0 and 1, 0x009D82E0). Ours are plain walks (mode 12), which leave out nobody
UInt32 g_keepOffNext = 0;
void* __fastcall KeepOff(void* group, void*, void* a, const float* at, float r, void* list, void* but)
{
    if (!but && !g_hasty)
    {
        EnterCriticalSection(&g_cs);
        if (auto it = g_heading.find(a); it != g_heading.end())
            but = it->second, InterlockedIncrement(&g_let);
        LeaveCriticalSection(&g_cs);
    }
    return ((void*(__thiscall*)(void*, void*, const float*, float, void*, void*))g_keepOffNext)(group, a, at, r, list, but);
}
#ifdef NC_TESTBUS
void Status() { modlab::Out("  close: swings %u, refused %u, struck %u; no obstacle %ld times; %u procedures of New Vegas's off (last %08X)", g_swung, g_refused, g_struck, g_let, g_off, g_offProc); }
#endif
bool g_hooked = false;
void Install()  // after ai::Install
{
    InitializeCriticalSection(&g_cs);
    g_hooked = ai::g_hooked && HookCall(0x008991e2, 0x009a60e0, (void*)&StrikeHook, &g_strikeNext);
    if (g_hooked)
        HookCall(0x009e5c76, 0x009e5690, (void*)&InTheWay<0>, &g_avoidNext[0]), HookCall(0x009e723f, 0x009e5690, (void*)&InTheWay<1>, &g_avoidNext[1]), HookCall(0x009d83fa, 0x009892a0, (void*)&KeepOff, &g_keepOffNext);
}
}  // namespace cq
