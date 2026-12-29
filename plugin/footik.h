// footik.h: no foot placement for people on the floor (26 Dec 2026, the creator's play: a man with both legs broken sat with his feet
// through the floor of the NCRCF).
//
// New Vegas puts the feet of everyone who stands still on the ground under them (bFootIK:RagdollAnim; Havok's foot placement,
// 0x00C76350): it moves the hips, up to 17.5 units down here, and bends the legs. It is made for standing people. One who sits with his
// legs before him has his ankles up at the height of his hips' ground, and the solver pulls him down after them: hips from 7 to -10.5,
// soles to -26, and to -231 for some frames when it starts again. The clips are right: their hips are at +7 and their soles on the floor.
// The game leaves it out itself for who jumps, swims or sits (Actor's update 0x008BCDF0, the call at 0x008BD342 that sets
// controller+0x220): the people on our floor are one more of those. It lets go over the engine's own frames (iNumFramesFootEaseOut).
//
// Who: the downed (downed.h) from the hit on and until they stand again (the GetUp clip, after a leg is healed), and the dying
// (deathanim.h), whose clips end on the ground too.
#pragma once

namespace fi
{
bool g_on = true;  // [Shot] bFloorFeet
UInt32 g_allowNext = 0, g_refused = 0;
void* volatile g_ctl[48];  // their RagdollAnimControllers, ended by a null: written once a frame, read on the AI's threads

void __fastcall AllowHook(void* ctl, void* /*edx*/, int on)
{
    if (on && g_on)
        for (void* volatile& c : g_ctl)
        {
            void* x = c;
            if (!x)
                break;
            if (x == ctl)
            {
                on = 0, ++g_refused;
                break;
            }
        }
    ((void(__thiscall*)(void*, int))g_allowNext)(ctl, on);
}

const double kGetUpMs = 2700.0;    // the longest GetUp clip (downed.h plays it; kNVSE keeps it outside AnimData's slots)
std::map<UInt32, double> g_till;  // by form: until when

// An idle of New Vegas's under way as he goes down (a raider's relaxed stance, SIRelaxed) lay over the seat from the fall's end until it
// was over: he stood up straight on two broken legs for two seconds and dropped back. It ends with the fall's start, and none starts
// while he is down. The mod's own clips (nvcombat, SpecialIdle_nvc...) stay.
UInt32 g_idles = 0;
void EndIdle(void* a)
{
    void* ad = melee::LogicAnim(a);
    char* q = ad ? (char*)melee::SlotSeq(ad, 7) : nullptr;  // a special idle's section
    const char* n = q ? *(char**)(q + 8) : nullptr;
    if (!n || strstr(n, "nvc") || strstr(n, "NVC"))
        return;
    ++g_idles;
    ((void(__thiscall*)(void*, bool, bool))0x00498910)(ad, true, false);  // Animation::SpecialIdleFree, as downed.h
}

void Frame()
{
    int n = 0;
    const int most = sizeof g_ctl / sizeof *g_ctl - 1;
    const double now = NowMs();
    if (g_on)
        dn::ForHigh([&](void* a) {
            void* ctl = *(void**)((char*)a + 0xAC);
            if (!ctl || ((UInt8*)a)[4] != 0x3B || !hr::Root3D(a))
                return;
            if (dn::IsDown(a) || da::IsDying(a))
                g_till[FormID(a)] = now + kGetUpMs, EndIdle(a);
            else if (auto t = g_till.find(FormID(a)); t == g_till.end() || t->second < now)
                return;
            if (n < most)
                g_ctl[n++] = ctl;
        });
    g_ctl[n] = nullptr;
    for (auto t = g_till.begin(); t != g_till.end();)
        t = t->second < now ? g_till.erase(t) : std::next(t);
}

bool Install() { return HookCall(0x008bd342, 0x005ba130, (void*)&AllowHook, &g_allowNext); }
}  // namespace fi
