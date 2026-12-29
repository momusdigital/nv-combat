// gunalert.h: in a fight, a gun with nothing in front of it is lowered and held in (25 Dec 2026).
//
// F4: CombatBehaviorContextGun::Update 0x14088e990 asks GetDesiredGunState 0x14088f050 every fCombatRangedGunUpdateGunStateTime
// (0.1 s), not in cover, with the gun blocked or in a reload, and gives the answer to Actor::ChangeGunState 0x140e05100:
//   alert (3) with nobody to look at, or while the way he aims (Actor::GetAimHeading 0x140db6ec0: where he faces and the turn of his
//   spine) is further off the target than fCombatRangedGunReadyHeadingAngleMax, 45 degrees; once alert, back to ready (5) only
//   within ...AngleMin, 30, and then by the gun's own way too, whichever is nearer (GetActualAimHeading 0x140db7530).
//   Alert is ActionGunAlert, the graph's AlertState: the ready state with one more clip on it, WPNIdleAlertAdd, in 0.25 s either way
//   (played once and held: a pistol 21 units lower and 12 nearer, a rifle 8 and 5, nothing for the heavy guns, whose clip is empty).
//   The turn of the spine goes on, by the ready pose (aimpose.h).
// Sighted (6), the third answer, is ai.h's.
//
// Here: characters\_male\nvcombat\alert has the ready clips with that one on them (anim/enemy_set.py), given to him with kNVSE.
#pragma once

namespace ga
{
bool g_on = true;  // [Shot] bGunAlert; nc gunalert on|off
struct St
{
    UInt32 id;
    bool alert;
    double next;
};
std::map<void*, St> g_st;
UInt32 g_in = 0, g_out = 0;

void Set(void* a, St& s, bool on)
{
    if (s.alert == on || !g_console || !life::g_knvse || !dn::Have("characters\\_male\\nvcombat\\alert\\1hpaim.kf"))
        return;
    s.alert = on;
    ++(on ? g_in : g_out);
    g_console->RunScriptLine2(on ? "SetActorAnimationPath 0 1 \"characters\\_male\\nvcombat\\alert\"" : "SetActorAnimationPath 0 0 \"characters\\_male\\nvcombat\\alert\"",
                              (TESObjectREFR*)a, true);
    if (hr::Root3D(a))
        lean::Replay(a);
    if (auto p = ap::g_st.find(a); p != ap::g_st.end())
        p->second.alert = on;
    if (g_probe)
        fprintf(g_probe, "gunalert\t%u\t%.1f\t%08X\t%d\n", g_frame, NowMs(), s.id, on ? 1 : 0);
}

bool Alert(void* a)
{
    auto it = g_st.find(a);
    return it != g_st.end() && it->second.alert;
}

// after ap::Frame
void Frame()
{
    double now = NowMs();
    for (auto it = g_st.begin(); it != g_st.end();)
    {
        void* a = it->first;
        bool same = LookupForm(it->second.id) == a;
        auto p = same ? ap::g_st.find(a) : ap::g_st.end();
        void* ctl = same && hr::Root3D(a) ? ((void*(__thiscall*)(void*))(*(UInt32**)a)[0x428 / 4])(a) : nullptr;
        if (g_on && ctl && p != ap::g_st.end() && !dn::IsDown(a) && !lean::Holds(a) && hr::LifeState(a) == 0 && WeaponDrawnNC(a) && dg::Gun(a))
        {
            ++it;
            continue;
        }
        if (same)
            Set(a, it->second, false);
        it = g_st.erase(it);
    }
    if (!g_on || !ap::g_on)
        return;
    for (auto& e : ap::g_st)
    {
        void* a = e.first;
        ap::St& p = e.second;
        if (!p.on || p.dead || lean::Holds(a) || dn::IsDown(a) || ((bool(__thiscall*)(void*))0x008a8870)(a))  // not while he reloads
            continue;
        auto it = g_st.emplace(a, St{p.id, false, 0}).first;
        St& s = it->second;
        if (now < s.next)
            continue;
        s.next = now + 100.0;
        float off = 1e9f;
        if (p.have)
        {
            float to = ap::Wrap(atan2f(p.target[0] - Pos(a)[0], p.target[1] - Pos(a)[1]) - Rot(a)[2]);
            off = fabsf(ap::Wrap(to - p.yaw));
            if (s.alert)
                off = std::min(off, fabsf(p.off[0]));
        }
        Set(a, s, off > (s.alert ? 30.f : 45.f) * 0.0174532925f);
        p.alert = s.alert;
    }
}

void Reset()
{
    for (auto& e : g_st)
        if (LookupForm(e.second.id) == e.first)
            Set(e.first, e.second, false);
    g_st.clear();
}

#ifdef NC_TESTBUS
void Status()
{
    UInt32 n = 0;
    for (auto& e : g_st)
        n += e.second.alert;
    modlab::Out("gunalert %s: %u in fights with a gun, %u held in now; %u times in, %u out", g_on ? "on" : "off", (unsigned)g_st.size(), n, g_in, g_out);
}
#endif
}  // namespace ga
