// life.h: the one place that knows the game's time, whether the player can act, when a game is loaded or left, and what
// the mod needs that may be missing (24 Dec 2026; v2/review/FAULTS.md F4, F6-F10, F13-F16). Included by nvcombat.cpp
// before every feature.
//
//   NowMs()    the clock every feature times itself with: milliseconds of GAME time. Stops while a menu is up (the
//              Pip-Boy, the console, a message box, loading), follows the game's time multiplier (VATS playback, Turbo,
//              sgtm), and never takes a step longer than the game itself would (0.1 s) after a hitch. Finer than a frame:
//              between two frames it runs on from the last one.
//   WallMs()   the real clock, for the harness and for measuring our own cost only.
//   CanAct()   the player can start an action: in the world, no menu, alive, not in VATS, controls not taken away.
//   OnReset()  a feature registers how it forgets everything; run before a load, a new game and the main menu.
//   OnSave()   run just before the game writes a save: nothing of ours may be left half done in it.
//
// Game facts (read in the New Vegas decomp): InterfaceManager::IsMenuMode 0x00702360 (its byte at +0x7c); the global time
// multiplier 0x011AC3A0 (BSTimer 0x00aa4db0); the player's controls taken away: PlayerCharacter +0x680 (0x0095f530 asks,
// 0x0095f590 sets: 1 movement, 2 looking, 4 Pip-Boy, 8 fighting, 0x10 view, 0x20 rollover, 0x40 sneaking); a save is written
// by one call, 0x00847850 from 0x008505bb, whatever asked for it (menu, quicksave, autosave, script).
#pragma once

namespace life
{
std::vector<void (*)()> g_resets, g_saves;
void OnReset(void (*f)()) { g_resets.push_back(f); }
void OnSave(void (*f)()) { g_saves.push_back(f); }

template <class M, class F> void EraseIf(M& m, F f)
{
    for (auto it = m.begin(); it != m.end();)
        it = f(*it) ? m.erase(it) : std::next(it);
}

// A game setting borrowed while a feature runs. The game's own value is whatever stands there that isn't what we wrote last
// (the ESM's, another mod's, the console's), and comes back when the feature stops (FAULTS.md F18).
struct Lent
{
    float base = 0.f, wrote = 0.f;
    bool on = false;
    float Own(const float* v)
    {
        if (!on || *v != wrote)
            base = *v;
        return base;
    }
    void Write(float* v, float f)
    {
        Own(v);
        *v = wrote = f;
        on = true;
    }
    void Back(float* v)
    {
        if (on && *v == wrote)
            *v = base;
        on = false;
    }
};

double WallMsNow();
double g_game = 0;       // game time at the last frame
double g_wall = 0;       // and the real time then
volatile double g_rate = 0;  // game ms per real ms since then: 0 in a menu
UInt32 g_resetCount = 0, g_saveCount = 0;
const double kMaxStep = 100.0;

inline bool Menu() { return ((bool(__cdecl*)())0x00702360)(); }
inline float TimeMult() { return *(float*)0x011AC3A0; }
inline bool Vats() { return *(UInt32*)(0x011F2250 + 8) != 0; }

double Now()
{
    double d = WallMsNow() - g_wall;
    return g_game + (d < 0 ? 0 : d > kMaxStep ? kMaxStep : d) * g_rate;
}

// first thing in every pass of the main loop, menus included
void Tick()
{
    double now = Now();  // what readers saw last: the clock never goes back
    g_game = now;
    g_wall = WallMsNow();
    void* p = Player();
    bool runs = p && ParentCell(p) && !Menu();
    float m = TimeMult();
    g_rate = runs ? (m >= 0.f && m <= 10.f ? m : 1.f) : 0.0;
}

// what: the control flags that must not be taken away
enum { kMove = 1, kLook = 2, kFight = 8, kSneak = 0x40 };
bool CanAct(int what = kMove)
{
    void* p = Player();
    if (!p || !ParentCell(p) || Menu() || Vats())
        return false;
    if (*(UInt8*)((char*)p + 0x680) & what)
        return false;
    if (*(UInt32*)((char*)p + 0x108) != 0)  // the life state: 0 alive
        return false;
    void* proc = *(void**)((char*)p + 0x68);
    UInt32* vt = proc ? *(UInt32**)proc : nullptr;
    if (!vt || ((UInt8(__thiscall*)(void*))vt[0x103])(proc) != 0)  // knocked down
        return false;
    return ((UInt32(__thiscall*)(void*))vt[0x12F])(proc) == 0;  // sitting or lying
}

void Reset(const char* why)
{
    ++g_resetCount;
    for (auto f : g_resets)
        f();
    Log("reset (%s): %u features", why, (unsigned)g_resets.size());
}

UInt32 g_saveNext = 0x00847850;
int __fastcall SaveHook(void* self, void* /*edx*/, void* file)
{
    ++g_saveCount;
    for (auto f : g_saves)
        f();
    return ((int(__thiscall*)(void*, void*))g_saveNext)(self, file);
}

// kNVSE plays every enemy clip (PlayAnimationPath). Without it those features would hold a dying or downed person still
// with no animation: they stay off.
bool g_knvse = false;
void FindKnvse()
{
    g_knvse = GetModuleHandleA("kNVSE.dll") != nullptr;
    if (!g_knvse)
        Log("kNVSE is not installed: Fallout 4's enemy flinches, staggers, dodges, deaths and downed poses are off");
}

// what the converter makes from the player's own Fallout 4 is there (one file of each kind stands for the rest)
bool Animations()
{
    for (const char* f : {"Data\\meshes\\characters\\_male\\nvcombat\\hit\\root\\HitChestFront.kf", "Data\\meshes\\AnimGroupOverride\\NVCombatF4Enemy.json",
                          "Data\\meshes\\creatures\\deathclaw\\nvcombat\\base\\mtfastforward.kf", "Data\\NVSE\\Plugins\\NVCombatFPPose.tsv"})
        if (GetFileAttributesA(f) == INVALID_FILE_ATTRIBUTES)
        {
            Log("not there: %s", f);
            return false;
        }
    return true;
}
bool g_anims = false;

// Once a start, in the corner, a few seconds into the first save: that this is a pre-beta, or what is missing for it to work whole (most
// people never open the log). [General] bNotice
void Notice(bool inWorld)
{
    static double since = -1;
    static bool done = false;
    if (done || !inWorld || Menu())
    {
        since = -1;
        return;
    }
    if (since < 0)
        since = WallMsNow();
    if (WallMsNow() - since < 3000)
        return;
    done = true;
    std::string text = std::string("NV Combat ") + kVersionText + ": ";
    if (!g_knvse)
        text += "kNVSE is missing. Most of the mod needs it: see the README.";
    else if (!g_anims)
        text += "the animations are missing. Run the Animation Builder: see the README.";
    else if (!GetModuleHandleA("jip_nvse.dll"))
        text += "JIP LN NVSE is missing. The crosshair needs it: see the README.";
    else
        text += "unfinished, expect faults. Keep a save from before it.";
    Log("notice: %s", text.c_str());
    if (IniBool("General", "bNotice", true))
        ((bool(__cdecl*)(const char*, int, const char*, const char*, float, bool))0x007052f0)(text.c_str(), 0, nullptr, nullptr, 8.f, false);
}

bool Install() { return HookCall(0x008505bb, 0x00847850, (void*)&SaveHook, &g_saveNext); }

#ifdef NC_TESTBUS
void Status()
{
    void* p = Player();
    modlab::Out("life: game %.1f ms at x%.2f, menu %d, vats %d, can act %d (controls away %02X), kNVSE %d, resets %u, saves %u",
                Now(), (double)g_rate, Menu(), Vats(), CanAct(), p ? *(UInt8*)((char*)p + 0x680) : 0, g_knvse, g_resetCount,
                g_saveCount);
}
#endif
}  // namespace life
