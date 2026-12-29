// aimelee.h: people with a melee weapon or bare hands who fight as Fallout 4's (25 Dec 2026; v2/PLAN.md "Left to do" 3).
//
// Fallout 4's Melee tree in the first of their two hands and its Block tree in the second (the parry: a person without a shield), its
// CloseMovement tree for the legs, over ai.h's threats and dodges. The swings are the race's own (HumanRace's ATKD, as its running game holds
// them: f4/f4_claw_attacks.py), each with its clip and what the clip gives (nvcombat\blow\attacks.tsv, anim/enemy_set.py). New Vegas has no
// attack group for a swing taken forward, back or to a side, so each swing's clip is a folder given to him for as long as it lasts. New Vegas
// keeps the weapon's reach, the hits, the damage and what a block does.
//
// He turns to his target all through a swing, unlike a deathclaw (seen in Fallout 4's lab, runs mai1 to mai3; none of these clips has BeginMeleeAttack).
//
// Not here: the paired kills (special attack), charges (no style of theirs has them), FlankingMovement (nothing in Fallout 4 links to it). One
// who carries a gun as well stays New Vegas's while he has the blade out: APPROX(melee-two-weapons), Fallout 4 weighs the two against each other.
#pragma once

namespace blade
{
using cq::At;
using cq::Clock;
using cq::Swing;
bool g_on = true, g_parry = true, g_sprint = true;  // [AI] bMelee, bParry (under bF4Behaviour); nc blade on | off
const char* const kBlow = "characters\\_male\\nvcombat\\blow\\";

// HumanRace's attacks that a person on his feet can make. Two of Fallout 4's entries give the forward power swing, so it comes up twice as often
struct Attack4
{
    const char* event;
    int times;
    float angle, recover, in;  // in: how long the graph takes to blend into it (MeleeBaseStateMachine's transitions)
};
const Attack4 kAttacks[] = {
    {"Start", 1, 0.f, 3.f, .133f}, {"ForwardStart", 1, 0.f, 0.f, .067f}, {"BackStart", 1, 0.f, 0.f, .133f}, {"LeftStart", 1, 0.f, 0.f, .133f},
    {"RightStart", 1, 0.f, 0.f, .133f}, {"BehindStart", 1, -180.f, 0.f, .133f}, {"PowerStart", 1, 0.f, 0.f, .25f}, {"PowerForwardStart", 2, 0.f, 0.f, .067f},
    {"PowerBackStart", 1, 0.f, 0.f, .067f}, {"PowerLeftStart", 1, 0.f, 0.f, .067f}, {"PowerRightStart", 1, 0.f, 0.f, .067f},
};
const float kMeet = 63.f;  // where a lunge ends, centre to centre: their bodies meet there in Fallout 4 (its lab, run mai2: 61 to 64); New Vegas's let them to 39
const float kHalf = 35.f, kParryTime = 1.f;  // half the cone they strike in; Block.hkx until its blockStop, the same for both kinds of weapon
std::vector<Swing> g_tables[4];             // by New Vegas's weapon type: bare hands, one hand, two hands; and two hands on a bat (stg::Grip)
bool g_read = false;
UInt32 g_parries = 0;

void Load()
{
    for (auto& t : g_tables)
        t.clear();
    g_read = false;
    FILE* f = fopen("Data\\meshes\\characters\\_male\\nvcombat\\blow\\attacks.tsv", "r");
    char p[8], ev[32], group[32], clip[64], second[64];
    float v[6];
    while (f && fscanf(f, "%7s %31s %31s %63s %63s %f %f %f %f %f %f", p, ev, group, clip, second, v, v + 1, v + 2, v + 3, v + 4, v + 5) == 11)
        for (const Attack4& k : kAttacks)
            if (!strcmp(k.event, ev))
                for (int i = 0; i < k.times; ++i)
                    if (int id = cq::GroupId(group); id >= 0)
                        g_tables[!strcmp(p, "h2h") ? 0 : !strcmp(p, "1hm") ? 1 : !strcmp(p, "bat") ? 3 : 2].push_back({ev, clip, second, group, 1.f, k.angle, kHalf, k.recover, id, v[0], v[1], v[2], v[3], v[4], v[5]});
    if (f)
        fclose(f);
    g_read = !g_tables[0].empty() && !g_tables[1].empty() && !g_tables[2].empty();
    std::vector<std::string> kfs;
    dg::Files("characters\\_male\\nvcombat\\blow", ".kf", kfs);
    for (auto& n : kfs)
        dn::g_have[n] = true;
    Log("melee people: %s", g_read ? "Fallout 4's swings read" : "no swings, New Vegas decides their fights");
}
int Kind(void* a)  // an index of g_tables, or -1: not a melee weapon we have the swings of
{
    void* w = shot::HeldWeapon(a);
    if (!w)
        return 0;
    int t = At<UInt8>(w, 0xF4);
    if (t == 2 && !g_tables[3].empty() && !strcmp(stg::Grip(a), "2HM"))
        return 3;
    return t <= 2 && !shot::AutomaticWeapon(a) ? t : -1;  // a chainsaw or a ripper runs in a loop: New Vegas's
}
bool HasGun(void* a)
{
    for (melee::ListNode* n = melee::InventoryEntries(a); n; n = n->next)
        if (void* f = n->item && melee::EntryCount(n->item) > 0 ? melee::EntryForm(n->item) : nullptr; f && FormType(f) == 0x28 && melee::IsGun(f))
            return true;
    return false;
}
void Folder(void* a, const std::string& dir, bool on)
{
    if (g_console)
        g_console->RunScriptLine2(("SetActorAnimationPath 0 " + std::string(on ? "1" : "0") + " \"" + kBlow + dir + "\"").c_str(), (TESObjectREFR*)a, true);
}
bool FitsBlade(void* a)
{
    if (!dn::Person(a) || !dn::Standing(a) || dn::IsDown(a) || Kind(a) < 0)
        return false;
    void* c = ai::ControllerOf(a);
    return c && At<void*>(c, 0xC0) && At<void*>(c, 0x9C) && At<void*>(c, 0xBC) == a && !ai::Flees(At<void*>(c, 0x9C));
}

struct Blade : cq::Closer
{
    int kind;
    bool guns = false;
    ai::Tick gunLook;
    std::string folder;              // the swing's, in use
    float parryUntil = -FLT_MAX, foeAt = -FLT_MAX;  // the parry under way; when the target's own swing began
    bool parrying = false;

    Blade(void* a, void* ctl) : cq::Closer(a, ctl), kind(Kind(a))
    {
        me.style = ai::MeleeStyleOf(a);
        size = cq::ScaleOf(a);
        wide = 42.f * size;
        recover.resize(Table().size());
        Reaches();
    }
    ~Blade() override
    {
        if (ctl)
            Guard(false);
        es::Gait(a, 0);
        Leave();
    }
    bool Fits() override
    {
        if (gunLook.Over())
            gunLook.Set(2.f), guns = HasGun(a);
        return FitsBlade(a) && Kind(a) == kind && !guns;
    }
    bool Wanted() override { return (ai::g_on || ai::g_test) && g_on; }
    const std::vector<Swing>& Table() const override { return g_tables[kind]; }
    float Quick() const override  // the weapon's animation attack multiplier
    {
        void* w = weapon;
        return w ? std::max(At<float>(w, 0x130), .1f) : 1.f;
    }
    bool Chains() const override { return true; }
    float TheirWidth() const override { return claw::IsClaw(target) ? 72.f * cq::ScaleOf(target) : 42.f; }
    static float ReachOf(void* who)
    {
        void* w = shot::HeldWeapon(who);
        return ((float(__cdecl*)(void*, void*))0x009a69c0)(who, w);  // GetActorReach: what New Vegas's own hits use (0x008990F0)
    }
    float TheirReach() const override
    {
        void* w = target ? shot::HeldWeapon(target) : nullptr;
        return !target || (w && At<UInt8>(w, 0xF4) > 2) ? FLT_MAX : extents + ReachOf(target);
    }
    void Reaches()
    {
        reachOut = ReachOf(a);
        if (target)
            extents = ((float(__cdecl*)(void*, void*))0x009a6770)(a, target);  // the bodies, as New Vegas's hit takes them off the distance (0x009A64D0)
    }
    void SetSprint(bool on) override
    {
        if (!g_sprint)
            return;
        Folder(a, kind == 3 ? "bat_sprint" : "sprint", on);
        lean::Replay(a);
    }
    void Ready(int i) override
    {
        Guard(false);
        Unready();
        // the same again while the last still rings: its second clip (the graph's attackWinStart to attackWinEnd)
        folder = i == lastSwing && Clock() - drivenEnd < .5f ? Table()[i].second : Table()[i].clip;
        Folder(a, folder, true);
    }
    void Began() override
    {
        // the clip's own way: New Vegas's mover holds him at the spot for up to 0.65 s while the path he came by winds down
        const Swing& s = Table()[swing];
        const char* p = kind == 0 ? "\\h2h" : kind == 1 ? "\\1hm" : "\\2hm";
        float in = .133f;
        for (const Attack4& k : kAttacks)
            if (s.name == k.event)
                in = k.in;
        dg::Carry(a, (kBlow + folder + p + s.group + ".kf").c_str(), Quick(), in);
    }
    void Unready() override
    {
        if (!folder.empty())
            Folder(a, folder, false);
        folder.clear();
    }
    void Guard(bool on)
    {
        if (parrying == on)
            return;
        parrying = on;
        Folder(a, kind == 3 ? "bat_parry" : "parry", on);
        ((bool(__thiscall*)(void*, bool))0x00894cc0)(a, on);
    }
    void Sense() override
    {
        ai::Fight::Sense();
        if (!ai::g_styleForced)
            me.style = ai::MeleeStyleOf(a);
        Reaches();
        SenseClose();
        bool foe = FoeSwings();
        foeAt = !foe ? -FLT_MAX : foeAt == -FLT_MAX ? Clock() : foeAt;
        if (parrying && (Clock() > parryUntil || ai::Busy(a)))
            Guard(false);
        es::Gait(a, sprints && walkState == 1 ? 2 : walkState == 1 && pace == cq::kFast ? 1 : 0);
        if (auto it = dg::g_slide.find(a); swing >= 0 && target && it != dg::g_slide.end())
            it->second.stop = kMeet * size, it->second.foe[0] = Pos(target)[0], it->second.foe[1] = Pos(target)[1];
        LookAt(Tracks() && (swing >= 0 || !dg::Sliding(a)));
        if (g_probe)
        {
            const float *p = Pos(a), *q = target ? Pos(target) : p;
            void* ad = ((void*(__thiscall*)(void*))0x008b70d0)(a);
            void* sq = ad ? *(void**)((char*)ad + 0xE0 + 16) : nullptr;  // the weapon section's clip
            fprintf(g_probe, "blade\t%u\t%.1f\t%08X\t%.1f\t%.1f\t%.1f\t%.4f\t%d\t%d\t%d\t%.1f\t%.1f\t%.1f\t%.1f\t%d\t%.2f\t%d\t%.3f\t%.1f\t%.3f\t%d\t%d\t%.1f\t%.1f\n", g_frame, NowMs(), id, p[0], p[1], p[2], Rot(a)[2], Action(), swing, parrying,
                    q[0], q[1], extents, reachOut, FoeSwings(), Quick(), sq ? *(int*)((char*)sq + 0x44) : 0, sq ? *(float*)((char*)sq + 0x3C) : 0.f, Close(), hasPlace ? place : 9.f, AtPlace(1.f), walkState, walkTo[0], walkTo[1]);
        }
    }

    // ---- his target's own swing
    bool FoeSwings() const  // before it hits: Fallout 4's attack state 2 (its state bits 0x4000000)
    {
        void* w = target ? shot::HeldWeapon(target) : nullptr;
        return target && !(w && At<UInt8>(w, 0xF4) > 2) && ((int(__thiscall*)(void*))0x008a7570)(target) == 2;
    }
    bool Coming() const  // CalculateAnticipatedMeleeAttackResult 0x1410AE6B0, his target the one who swings
    {
        const auto& S = ai::CS();
        if (!FoeSwings())
            return false;
        float *p = Pos(a), *q = Pos(target);
        if (fabsf(cq::Turn(Rot(target)[2], cq::Bearing(q, p))) * kRad2DegF > kHalf * S.fCombatAnticipateAttackStrikeAngleMult)
            return false;
        float r = extents + ReachOf(target) * S.fCombatAnticipateAttackReachMult, t = S.fCombatAnticipateTime;
        float ahead[3] = {q[0] + (tvel[0] - vel[0]) * t, q[1] + (tvel[1] - vel[1]) * t, q[2]};
        return ai::Dist(p, q) < r || ai::Dist(p, ahead) < r;
    }
    float TheirHit() const override  // no swing slower than a blow that would knock him out of it (StartAttack 0x141164E50)
    {
        if (!Coming() || cam::CalcStagger(target, a, stg::AttackerStagger(target, 0)) <= 0)
            return FLT_MAX;
        return std::max(0.f, .5f - (Clock() - foeAt));  // APPROX(melee-their-hit): Fallout 4 reads it off the target's clip; half a second is its own one-handed blow's
    }

    // ---- what the trees ask
    float EquipSlotCount() override { return kind ? 2.f : 1.f; }               // the second hand parries; bare hands have none (0x14104E580)
    float GetEquipmentType() override { return kind && Slot() ? 3.f : 1.f; }   // "shield", melee
    float NoShield() override { return 1.f; }
    float CalcParryChance() override
    {
        if (!g_parry)
            return 0.f;
        const auto& S = ai::CS();
        float c = f4::Lerp(me.style->defensive, S.fCombatParryChanceMin, S.fCombatParryChanceMax);
        return Clock() - ai::Fight::hitAt < 1.f ? c * ai::ParryMult(me.style) : c;
    }
    float CalcCircleDistantChance() override
    {
        const auto& S = ai::CS();
        return f4::Lerp(me.style->circle, S.fCombatCircleDistantChanceMin, S.fCombatCircleDistantChanceMax);
    }
    float CloseMovement_CheckShouldFallbackToRanged() override { return 0.f; }  // he has no gun

    f4::Behavior* Leaf(int leaf, const f4::Node& n) override;
};
Blade& Now() { return *static_cast<Blade*>(ai::g_now); }

struct Parry : f4::Behavior  // 0x1410F2F30; over when he no longer blocks
{
    void Enter(f4::Thread& t) override
    {
        Blade& b = Now();
        // CanParry 0x140E01060: not in his own swing, not staggered
        if (b.Driven() || !b.seen || !b.Coming() || fabsf(cq::Turn(Rot(b.a)[2], cq::Bearing(Pos(b.a), Pos(b.target)))) * kRad2DegF > kHalf * ai::CS().fCombatBlockStrikeAngleMult)
            return ai::Fail(t);
        b.Guard(true);
        b.parryUntil = Clock() + kParryTime;
        b.Note("parry");
        ++g_parries;
    }
    void Update(f4::Thread& t) override
    {
        if (!Now().parrying)
            t.Ascend();
    }
    void Abort(f4::Thread& t) override { t.Ascend(); }
    void Exit(f4::Thread&) override { Now().Guard(false); }
};

f4::Behavior* Blade::Leaf(int l, const f4::Node& n)
{
    using namespace f4;
    leaf = l;
    switch (l)
    {
    case leaf_EquipObject: return new ai::Done;
    case leaf_Attack: return new cq::Attack;
    case leaf_Advance: return new cq::Advance;
    case leaf_Surround: return new cq::Surround;
    case leaf_Reposition: return new cq::Reposition;
    case leaf_Fallback: return new cq::FallBack;
    case leaf_Circle: return new cq::Circle;
    case leaf_CircleDistant: return new cq::Circle(true);
    case leaf_Backoff: return new cq::Backoff;
    case leaf_Parry: return new Parry;
    }
    return ai::Fight::Leaf(l, n);
}
ai::Fight* Make(void* a, void* ctl)
{
    if (!(ai::g_on || ai::g_test) || !g_on || !g_read || !life::g_knvse || !FitsBlade(a) || HasGun(a) || (ai::g_test && !ai::g_on && FormID(a) != ai::g_hand))
        return nullptr;
    return new Blade(a, ctl);
}
void Install()  // after cq::Install
{
    g_on = IniBool("AI", "bMelee", true);
    g_parry = IniBool("AI", "bParry", true);
    if (cq::g_hooked)
        ai::g_makers.push_back(Make);
}
#ifdef NC_TESTBUS
int Verb(const std::vector<std::string>& t)  // nc blade [on | off]
{
    if (t[1] != "blade")
        return 0;
    if (t.size() >= 3 && (t[2] == "on" || t[2] == "off"))
        g_on = t[2] == "on";
    modlab::Out("blade: %s, swings read %d; swings %u, refused %u, struck %u, parries %u", g_on ? "on" : "off", g_read, cq::g_swung, cq::g_refused, cq::g_struck, g_parries);
    return 1;
}
#endif
}  // namespace blade
