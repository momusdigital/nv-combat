// NV Combat: Fallout 4's combat in Fallout: New Vegas (xNVSE plugin).
//
// What it does (each part has its own switch in NVCombat.ini):
// - [Probe] (phase 0, test builds): a per-frame TSV of the player's look, sights, FOV and attack button, and a line per
//   projectile: the spread the game asked for and where the projectile really went against the look direction.
// - [AimModel] F4's cone of fire for the player (grows per shot, recovers, smaller in sights), in place of the spread
//   New Vegas reads when the player fires (PLAN.md P1).
// - [Recoil] F4's spring recoil on the player's look (PLAN.md P2).
//
// Game facts are from FalloutNV.exe 1.4.0.525 (read from the running-code copy of the exe and the FNV decomp); F4's
// logic is ported from the F4 decomp (1.10.163). Stand-ins for F4 functions not decompiled yet carry APPROX(id) and a row
// in v2/STANDINS.md. No code from xNVSE, JIP or other mods is used; only the plugin ABI's layout.

#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <cmath>
#include <atomic>
#include <string>
#include <functional>
#include <vector>
#include <algorithm>
#include <map>
#include <memory>
#include <set>
#include <queue>
#include "aimmodel.h"  // Fallout 4's aim model, ported from the F4 decomp
#include "core/f4_pellets.h"
#ifdef NC_TESTBUS
#include "harness/modlab.h"  // the shared test harness (not public), test builds only
#endif

typedef uint8_t UInt8;
typedef uint16_t UInt16;
typedef uint32_t UInt32;
typedef int32_t SInt32;
struct TESObjectREFR;

// ---------------------------------------------------------------------------------------------------
// xNVSE plugin ABI (the subset we use; layouts match xNVSE 6.x PluginAPI.h)

struct PluginInfo
{
    UInt32 infoVersion;
    const char* name;
    UInt32 version;
};

struct NVSEInterface
{
    UInt32 nvseVersion;
    UInt32 runtimeVersion;
    UInt32 editorVersion;
    UInt32 isEditor;
    bool (*RegisterCommand)(void* info);
    void (*SetOpcodeBase)(UInt32 opcode);
    void* (*QueryInterface)(UInt32 id);
    UInt32 (*GetPluginHandle)();
    bool (*RegisterTypedCommand)(void* info, int retnType);
    const char* (*GetRuntimeDirectory)();
    UInt32 isNogore;
};

struct NVSEMessage
{
    const char* sender;
    UInt32 type;
    UInt32 dataLen;
    void* data;
};

struct NVSEMessagingInterface
{
    UInt32 version;
    bool (*RegisterListener)(UInt32 listener, const char* sender, void (*handler)(NVSEMessage*));
    bool (*Dispatch)(UInt32 sender, UInt32 type, void* data, UInt32 len, const char* receiver);
};

struct NVSEConsoleInterface
{
    UInt32 version;
    bool (*RunScriptLine)(const char* buf, TESObjectREFR* object);
    bool (*RunScriptLine2)(const char* buf, TESObjectREFR* callingRefr, bool suppressOutput);
};

enum
{
    kInterface_Console = 1,
    kInterface_Messaging = 2,
};

enum
{
    kMessage_PostLoad = 0,
    kMessage_ExitToMainMenu = 2,
    kMessage_PreLoadGame = 6,
    kMessage_NewGame = 14,
    kMessage_DeferredInit = 18,
    kMessage_MainGameLoop = 20,
    kMessage_OnRefSet3D = 26,
};

namespace nc
{
const char* kVersionText = "0.1.0 pre-beta";

// ---------------------------------------------------------------------------------------------------
// Game facts (FalloutNV.exe 1.4.0.525)

namespace game
{
inline UInt8 FormType(const void* form) { return *((const UInt8*)form + 0x04); }
inline UInt32 FormID(const void* form) { return *(const UInt32*)((const char*)form + 0x0C); }
enum : UInt8
{
    kFormType_Weapon = 0x28,
    kFormType_Character = 0x3B,
    kFormType_Creature = 0x3C,
};
// TESObjectREFR: base form +0x20, rotation (radians) +0x24 x (pitch, positive looks down) / +0x28 y / +0x2C z (heading),
// position +0x30, parent cell +0x40
inline void* BaseForm(const void* ref) { return *(void* const*)((const char*)ref + 0x20); }
const float kRad2DegF = 57.29578f;
inline float* Rot(void* ref) { return (float*)((char*)ref + 0x24); }
inline float* Pos(void* ref) { return (float*)((char*)ref + 0x30); }
inline void* ParentCell(const void* ref) { return *(void* const*)((const char*)ref + 0x40); }
inline void* Player() { return *(void**)0x011DEA3C; }
// bool Actor::GetIronSights() 0x008bbc10 (what TESObjectWEAP::Fire and Actor::GetSpread ask)
inline bool IronSights(void* actor) { return ((bool(__thiscall*)(void*))0x008bbc10)(actor); }
inline bool WeaponDrawnNC(void* actor)  // Actor::IsWeaponOut, which asks the process without looking whether there is one (a person just disabled has none)
{
    return actor && *(void**)((char*)actor + 0x68) && ((bool(__thiscall*)(void*))0x008a6970)(actor);
}
// Actor::IsSneaking 0x004997b0, Actor::GetRunSpeed 0x00884eb0 (thiscall)
inline bool Sneaking(void* actor) { return ((bool(__thiscall*)(void*))0x004997b0)(actor); }
inline float RunSpeed(void* actor) { return ((float(__thiscall*)(void*))0x00884eb0)(actor); }
// TESObjectWEAP's spread in degrees, as Fire asks (0x00524b80 min, 0x00524be0 spread; thiscall, the "spread mod
// attached" flag on the stack: the mod's value comes off, floored at 0). Fields +0x104 / +0x108.
inline float WeaponSpreadDeg(void* weap, UInt32 modded)
{
    return ((float(__thiscall*)(void*, UInt32))0x00524be0)(weap, modded);
}
// The weapon in hand: Actor::GetEquippedWeapon? The base process's weapon info: we read it through the game's own
// helper only when the harness asks; the probe logs the projectile's base instead.
// The scene camera: SceneGraph (0x011deb7c) +0xAC is its NiCamera; NiCamera's frustum (left, right, top, bottom,
// near, far, ortho) follows the 4x4 world-to-camera matrix at +0x9C, so it starts at +0xDC. The frustum is the view's
// tangents at unit distance: horizontal FOV = 2 atan(right).
inline void* SceneCamera()
{
    void* sg = *(void**)0x011DEB7C;
    return sg ? *(void**)((char*)sg + 0xAC) : nullptr;
}
inline float* Frustum(void* cam) { return (float*)((char*)cam + 0xDC); }
// GMST read by TESObjectWEAP::Fire to scale GetSpread(2) into the shot's angle (0x00524024: Setting at 0x011ce034,
// value at +4). Named in the log once read (its name pointer at +8).
inline float FireSpreadScale() { return *(float*)(0x011CE034 + 4); }
inline const char* FireSpreadScaleName() { return *(const char**)(0x011CE034 + 8); }
}  // namespace game
using namespace game;

// ---------------------------------------------------------------------------------------------------
// Log and settings

std::string g_dir;
// [Probe] sOutDir: where the probe and the first-person recorder write (default the game folder). Their files are
// written a row a frame from the game's own thread; on a busy disk each write waited on the file system's journal
// (13 Dec, a play copy: 0.1-0.9 s stalls every few seconds, traced to write() -> jbd2), so a play copy points it
// at a RAM folder (play.sh: a RAM disk)
std::string g_outDir;
FILE* g_log = nullptr;

void Log(const char* fmt, ...)
{
    if (!g_log)
        return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    fprintf(g_log, "%02d:%02d:%02d.%03d ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list a;
    va_start(a, fmt);
    vfprintf(g_log, fmt, a);
    va_end(a);
    fputc('\n', g_log);
    fflush(g_log);
}

struct Settings
{
    bool log = true;
    bool probe = false;
    std::string probeFile = "NVCombatProbe.tsv";
    bool testRun = false, testBus = false;
    bool pipboyRepair = true;  // RepairPipboyScreen
    std::string testFile;
    bool aimModel = true;
    bool straightShots = true;
    bool pellets = true;  // F4 keeps a shot's pellets apart (core/f4_pellets.h)
    bool recoil = true;
    bool recoilPull = true;  // [Recoil] bCountsPull
    bool sights = true;
    bool f4ScopeZoom = false;  // [Sights] bF4ScopeZoom
    std::string aimTable = "NVCombatAimModels.tsv";
} S;

std::string IniPath() { return g_dir + "Data\\NVSE\\Plugins\\NVCombat.ini"; }

bool IniBool(const char* sec, const char* key, bool def)
{
    return GetPrivateProfileIntA(sec, key, def ? 1 : 0, IniPath().c_str()) != 0;
}
std::string IniStr(const char* sec, const char* key, const char* def)
{
    char buf[MAX_PATH];
    GetPrivateProfileStringA(sec, key, def, buf, sizeof buf, IniPath().c_str());
    return buf;
}

extern f4::AimSettings g_aimSettings;
void LoadSettings()
{
    S.log = IniBool("General", "bLog", true);
    S.pipboyRepair = IniBool("General", "bPipboyScreenRepair", true);
    S.probe = IniBool("Probe", "bEnabled", false);
    S.probeFile = IniStr("Probe", "sFile", "NVCombatProbe.tsv");
    g_outDir = IniStr("Probe", "sOutDir", "");
    if (g_outDir.empty())
        g_outDir = g_dir;
    else if (g_outDir.back() != '\\' && g_outDir.back() != '/')
        g_outDir += '\\';
    S.testRun = IniBool("Test", "bRun", false);
    S.testBus = IniBool("Test", "bBus", false);
    S.testFile = IniStr("Test", "sFile", "");
    S.aimModel = IniBool("AimModel", "bEnabled", true);
    S.aimTable = IniStr("AimModel", "sTable", "NVCombatAimModels.tsv");
    S.straightShots = IniBool("AimModel", "bStraightShots", true);
    S.pellets = IniBool("AimModel", "bPelletsApart", true);
    S.recoil = IniBool("Recoil", "bEnabled", true);
    S.recoilPull = IniBool("Recoil", "bCountsPull", true);
    g_aimSettings.crippledCone = IniBool("AimModel", "bCrippledCone", true);
    S.sights = IniBool("Sights", "bEnabled", true);
    S.f4ScopeZoom = IniBool("Sights", "bF4ScopeZoom", false);
}

// ---------------------------------------------------------------------------------------------------
// Hooks. A call site another plugin already redirected is followed, not refused: we call whatever it calls now, so
// both mods' changes apply (Lost Limbs hooks the spread formula's callers; ours sit in TESObjectWEAP::Fire). The log
// names the other DLL.

std::string ModuleOf(UInt32 addr)
{
    char mod[MAX_PATH] = "the game";
    HMODULE h = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)addr, &h) && h && h != GetModuleHandleA(nullptr))
        GetModuleFileNameA(h, mod, sizeof mod);
    return mod;
}

std::map<UInt32, bool> g_sites;  // every site asked for, and whether it was taken (hooks.h)
UInt32 g_blockSite = 0;  // [Test] sBlockSite: a site to refuse, to see that its features go off (test builds)

// Redirects the call at `site` (expected: a call to `from`) to `to`; *next gets what it called (from, or another
// plugin's hook). False if the site is not a call at all.
bool HookCall(UInt32 site, UInt32 from, void* to, UInt32* next)
{
    UInt8* p = (UInt8*)site;
    if (p[0] != 0xE8 || site == g_blockSite)
    {
        Log("ERROR: %08X is not a call (byte %02X); not hooked", site, p[0]);
        g_sites[site] = false;
        return false;
    }
    g_sites[site] = true;
    UInt32 cur = site + 5 + *(SInt32*)(p + 1);
    if (cur != from)
        Log("note: the call at %08X already goes to %08X in %s (not %08X); chained", site, cur, ModuleOf(cur).c_str(),
            from);
    *next = cur;
    DWORD old;
    VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old);
    *(SInt32*)(p + 1) = (SInt32)((UInt32)to - (site + 5));
    VirtualProtect(p, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
    return true;
}

#include "life.h"  // the game's time, whether the player can act, loads and saves, what is missing
inline double NowMs() { return life::Now(); }
inline double WallMs() { return life::WallMsNow(); }

// ---------------------------------------------------------------------------------------------------
// Aim model (PLAN.md P1): the player's cone is Fallout 4's for the weapons in NVCombatAimModels.tsv (New Vegas form
// file and local id, then BGSAimModel::Data's 16 values; weapons/make_table.py builds it for every playable gun from
// both games' data, weapons/README.md). Guns not in it, and every NPC, keep New Vegas's spread.

std::map<UInt32, f4::AimData> g_aimTable;
struct SightsData
{
    float fovAdd;         // iron sights: added to the field of view, degrees (the sighted clip's Camera Control node)
    float transitionS;    // the eased transition's length, in and out (the gun's record with its mods)
    float scopeTanRatio;  // a scope's zoom, 1 / its ZOOM record's (0x14034ca00: 2 atan(tan(F / 2) / zoom))
    float scopeS;         // a scope's transition, linear in degrees, in and out
    float scopeStability; // the aim model's base stability with that scope on (scope.h's sway)
};
std::map<UInt32, SightsData> g_sightsTable;
std::map<UInt32, std::string> g_weaponClass;  // the table's last column: whose first-person clips it takes (fppose.h)
f4::AimModel g_aim;
f4::AimSettings g_aimSettings;
f4::AimInputs g_aimIn;
UInt32 g_aimWeapon = 0;    // the form the model was set up for (0: none yet)
bool g_aimActive = false;  // the player's last shot used it
float g_aimForce = -1.f;   // test builds (nc aim force DEG): every player shot gets this cone; < 0 off
UInt32 g_rng = 0x9E3779B9u;

// BSRandom::Float(lo, hi) (0x141b12e50) is a uniform draw; any uniform generator does the same job
float RandRange(float lo, float hi)
{
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 17;
    g_rng ^= g_rng << 5;
    return lo + (hi - lo) * (float)(g_rng >> 8) * (1.0f / 16777216.0f);
}

// A table key: a load-order form id in hex (the first tables), or "File.esm:local id" (the all-weapons table,
// weapons/make_table.py), which works in any load order. A file's load index is found from the game itself: the first
// form with that local id under each index whose defining file (TESForm +0x10, the source-file list's first entry;
// TESFile's name at +0x20) is the file named. Indices found are kept per file.
std::map<std::string, int> g_fileIndex;
UInt32 ResolveTableKey(const std::string& key)
{
    size_t c = key.rfind(':');
    if (c == std::string::npos)
        return strtoul(key.c_str(), nullptr, 16);
    std::string file = key.substr(0, c);
    for (auto& ch : file)
        ch = (char)tolower((unsigned char)ch);
    UInt32 lid = strtoul(key.c_str() + c + 1, nullptr, 16) & 0xFFFFFF;
    auto it = g_fileIndex.find(file);
    if (it != g_fileIndex.end())
        return it->second < 0 ? 0 : ((UInt32)it->second << 24) | lid;
    for (int i = 0; i < 0xFF; ++i)
    {
        void* form = ((void*(__cdecl*)(UInt32))0x004839c0)(((UInt32)i << 24) | lid);
        const char* src = form ? *(const char**)((char*)form + 0x10) : nullptr;  // the list's first TESFile*
        if (src && _stricmp(src + 0x20, file.c_str()) == 0)
        {
            g_fileIndex[file] = i;
            return ((UInt32)i << 24) | lid;
        }
    }
    return 0;  // the file isn't loaded, or the form isn't in it: the row is skipped (the next row tries again)
}

void LoadAimTable()
{
    std::string path = g_dir + "Data\\NVSE\\Plugins\\" + S.aimTable;
    FILE* f = fopen(path.c_str(), "r");
    if (!f)
    {
        Log("aim model: no table at %s; New Vegas's spread stays", path.c_str());
        return;
    }
    char line[2048];
    int skipped = 0;
    while (fgets(line, sizeof line, f))
    {
        if (line[0] == '#' || line[0] == 'n')
            continue;
        // tab-separated: the key (file names hold spaces), then the values
        std::vector<std::string> col;
        for (char *p = line, *q; ; p = q + 1)
        {
            q = strchr(p, '\t');
            if (!q)
            {
                col.emplace_back(p);
                break;
            }
            col.emplace_back(p, q);
        }
        if (col.size() < 17)
            continue;
        UInt32 id = ResolveTableKey(col[0]);
        if (!id)
        {
            ++skipped;
            continue;
        }
        float v[21];
        int n = 1;
        for (int k = 0; k < 21 && k + 1 < (int)col.size(); ++k, ++n)
        {
            char* end = nullptr;
            v[k] = strtof(col[k + 1].c_str(), &end);
            if (end == col[k + 1].c_str())
                break;
        }
        if (n < 17)
            continue;
        if (col.size() >= 24)
        {
            std::string c = col[23];
            while (!c.empty() && (c.back() == '\n' || c.back() == '\r'))
                c.pop_back();
            g_weaponClass[id] = c;
        }
        if (n == 22)
            g_sightsTable[id] = {v[16], v[17], v[18], v[19], v[20]};
        f4::AimData d;
        d.coneMinDeg = v[0];
        d.coneMaxDeg = v[1];
        d.coneIncreasePerShot = v[2];
        d.coneDecreasePerSec = v[3];
        d.coneDecreaseDelayMs = (uint32_t)v[4];
        d.coneSneakMult = v[5];
        d.recoilDiminishSpringForce = v[6];
        d.recoilDiminishSightsMult = v[7];
        d.recoilMaxDegPerShot = v[8];
        d.recoilMinDegPerShot = v[9];
        d.recoilHipMult = v[10];
        d.recoilRunawayShots = (uint32_t)v[11];
        d.recoilArcDeg = v[12];
        d.recoilArcRotateDeg = v[13];
        d.coneSightsMult = v[14];
        d.baseStability = v[15];
        g_aimTable[id] = d;
    }
    fclose(f);
    Log("aim model: %u weapons from %s (%d rows not in this load order)", (unsigned)g_aimTable.size(), path.c_str(),
        skipped);
    for (auto& fi : g_fileIndex)
        Log("aim model: %s is load index %02X", fi.first.c_str(), fi.second);
}

// PLAN.md P2: the aim model's current recoil (its recoil spring, F4's CurrentRecoilRad) on the player's view. Fallout 4
// moves the view by it (phase 0's watch: the pitch goes up by the current recoil's pitch, the heading right by its yaw,
// both radians, a frame after AimModel::Update); here the change since the last frame goes onto the player's rotation,
// so the mouse keeps adding on top and the view comes back as the spring does.
f4::NiPoint2 g_recoilApplied;
bool g_recoilRebase = false;  // a new AimModel (weapon change): its zero is the view as it is
// AimModel::ApplyAimAdjust (0x140842f90): while the recoil comes back, what the player has pulled down already is taken off
// what is still to come back, so the view ends on the place they aimed at before the first shot, not below it. The place is
// kept while no recoil is owed. (Recoil to the left isn't given back at all: F4's own.)
f4::NiPoint2 g_preShot = {0.f, 0.f};
void RecoilPull(void* p)
{
    auto& c = g_aim.current;
    auto& t = g_aim.target;
    float cc = c.x * c.x + c.y * c.y, tt = t.x * t.x + t.y * t.y;
    const float* r = Rot(p);
    float heading = r[2], pitch = -r[0];
    if (cc < 0.0001f && tt < 0.0001f)
    {
        g_preShot.x = heading;
        g_preShot.y = pitch;
        return;
    }
    if (!(tt < cc))
        return;
    float dx = heading - g_preShot.x, dy = pitch - g_preShot.y;
    const float kPi = 3.14159265f;
    dx = dx > kPi ? dx - 2.f * kPi : dx < -kPi ? dx + 2.f * kPi : dx;  // F4 has no wrap; a burst across north would break
    float kx = t.x > 0.f ? std::min(1.f, std::max(0.f, dx / t.x)) : 0.f;
    float ky = t.y > 0.f ? std::min(1.f, std::max(0.f, dy / t.y)) : 0.f;
    t.x *= kx, c.x *= kx;
    t.y *= ky, c.y *= ky;
}

void RecoilFrame(void* p)
{
    if (g_recoilRebase)
    {
        g_recoilRebase = false;
        g_recoilApplied = g_aim.current;
    }
    float dx = g_aim.current.x - g_recoilApplied.x, dy = g_aim.current.y - g_recoilApplied.y;
    if (S.recoilPull)
        RecoilPull(p);
    g_recoilApplied = g_aim.current;
    // VATS (its mode, 0x011F2250 + 8, non-zero): the springs run on but the view is VATS's; nothing is owed after
    bool vats = *(UInt32*)(0x011F2250 + 8) != 0;
    if (!S.recoil || !S.aimModel || vats || (dx == 0.f && dy == 0.f))
        return;
    float* r = Rot(p);
    r[0] -= dy;  // pitch: positive looks down
    r[2] += dx;  // heading: positive turns right
    const float kTwoPi = 6.2831853f;
    if (r[2] < 0.f)
        r[2] += kTwoPi;
    else if (r[2] >= kTwoPi)
        r[2] -= kTwoPi;
}

// Once a frame, main thread: what the player is doing, then F4's AimModel::Update.
double g_aimLastMs = 0;
float g_aimLastPos[2] = {0, 0};
bool g_aimHavePos = false;
bool mv_Sprinting();     // movement.h
void mv_WalkRun(void* p, float& walk, float& run);  // movement.h
float mv_ActionPoints(void* p);  // movement.h
int mv_SprintKeys();             // movement.h

// MovementUtils::NormalizeSpeed (F4 0x1424eb0e0, decompiled), as IMovementState::NormalizeSpeed (0x1424cbbc0) calls
// it with the actor's movement type's speeds: 0..1 up to the forward walk, 1..2 from walk to run, 1 + speed / run
// past the run
float NormalizeSpeed(float speed, float walkSpeed, float runSpeed)
{
    if (!(speed > walkSpeed))
        return walkSpeed > 0.0f ? speed / walkSpeed : 0.0f;
    if (!(speed < runSpeed))
        return runSpeed > 0.0f ? 1.0f + speed / runSpeed : 0.0f;
    runSpeed -= walkSpeed;
    return runSpeed > 0.0f ? 1.0f + (speed - walkSpeed) / runSpeed : walkSpeed;
}
void shot_OnPlayerFire();  // shot.h

// Actor::IsCrippled-style count of the actor's crippled arms: F4's AimModel input (FUN_140661790, decompiled) counts
// the body parts whose condition actor value is leftAttackCondition, rightAttackCondition or the creatures'
// attackConditionAlt1/2 and is crippled (Actor::IsCrippled 0x140df7870: the value at or below 0 and
// IgnoreCrippledLimbs 0). New Vegas has the same values: LeftAttackCondition 27, RightAttackCondition 28,
// IgnoreCrippledLimbs 72 (ActorValueOwner at +0xA4, vtable +0x0C the current value).
unsigned CrippledArms(void* actor)
{
    void* owner = (char*)actor + 0xA4;
    auto get = [&](int av) { return ((float(__thiscall*)(void*, int))(*(UInt32**)owner)[3])(owner, av); };
    if (get(72) != 0.f)
        return 0;
    return (get(27) > 0.f ? 0u : 1u) + (get(28) > 0.f ? 0u : 1u);
}

bool CrippledHead(void* actor)
{
    void* owner = (char*)actor + 0xA4;
    auto get = [&](int av) { return ((float(__thiscall*)(void*, int))(*(UInt32**)owner)[3])(owner, av); };
    return get(72) == 0.f && get(25) <= 0.f;  // PerceptionCondition
}

void* EquippedWeaponEntry(void* p);
bool g_aimHeld = false;  // the weapon in hand has an aim model (mapped)

void AimFrame(void* p)
{
    // F4 makes the AimModel when the weapon is equipped: set it up from the weapon in hand, not at its first shot
    {
        void* entry = EquippedWeaponEntry(p);
        void* weap = entry ? *(void**)((char*)entry + 8) : nullptr;
        UInt32 id = weap ? FormID(weap) : 0;
        auto it = id ? g_aimTable.find(id) : g_aimTable.end();
        g_aimHeld = S.aimModel && it != g_aimTable.end();
        if (g_aimHeld && id != g_aimWeapon)
        {
            g_aim.Reset(it->second);
            g_recoilRebase = true;
            g_aimWeapon = id;
        }
    }
    double now = NowMs();
    float dt = g_aimLastMs > 0 ? (float)((now - g_aimLastMs) / 1000.0) : 0.f;
    g_aimLastMs = now;
    if (dt > 0.25f)
        dt = 0.25f;  // loading screens, pauses
    g_aimIn.sighted = IronSights(p);
    g_aimIn.sneaking = Sneaking(p);
    g_aimIn.sprinting = mv_Sprinting();  // P4's sprint
    g_aimIn.thirdPerson = *(UInt8*)((char*)p + 0x64C) != 0;  // PlayerCharacter::bThirdPerson
    g_aimIn.crippledLimbs = CrippledArms(p);
    g_aimIn.crippledHead = CrippledHead(p);
    // IMovementState::NormalizeSpeed(GetMovementSpeed()): the speed is the player's horizontal speed over the last
    // frame (New Vegas's GetCurrentSpeed gives the speed the actor would move at, standing still too, 9 Dec). The
    // speeds it's measured against are the movement type's the player moves by now (movement.h SpeedLimits)
    float* pos = Pos(p);
    float speed = 0.f;
    if (g_aimHavePos && dt > 0)
    {
        float dx = pos[0] - g_aimLastPos[0], dy = pos[1] - g_aimLastPos[1];
        speed = sqrtf(dx * dx + dy * dy) / dt;
    }
    g_aimLastPos[0] = pos[0];
    g_aimLastPos[1] = pos[1];
    g_aimHavePos = true;
    float walk, run;
    mv_WalkRun(p, walk, run);
    g_aimIn.moveNorm = NormalizeSpeed(speed, walk, run);
    // the view takes the recoil as it stood after the last frame's update: Fallout 4's view follows its AimModel a
    // frame late (phase 0's watch), and so the view's curve lines up frame for frame
    RecoilFrame(p);
    if (g_aimWeapon && dt > 0)
        g_aim.Update(dt, g_aimIn, g_aimSettings);
}

// ---------------------------------------------------------------------------------------------------
// Sights (PLAN.md P3). New Vegas's PlayerCharacter::UpdateScopeZoom (0x0095de30, thiscall, the frame's seconds)
// moves the world FOV (player +0x670) and the first-person FOV (+0x674) in a straight line toward the weapon's sight
// FOV (TESObjectWEAP +0x110, less a scope mod's effect 14) at elapsed x 30 / fIronSightsFOVTimeChange per call, and
// back to the INI's (settings 0x0120315c and 0x01203168) out of sights. Fallout 4's iron sights add the sighted clip's own degrees to
// the field of view (its first-person Camera Control node, FirstPersonState::Update 0x141243220: -5.486 for most guns) as
// the graph blends into it, 3t^2 - 2t^3 over the gun's sighted transition seconds (its record and mods; the same out). A
// scope (weapon flag 0x4 unless its scope comes from a mod not fitted, or a mod with effect 14) is PlayerCamera::
// SetFOVAdjust instead: linear in degrees over the same record's time to its ZOOM record's zoom. weapons/make_table.py
// reads all of it from the player's game's data; the takes of 10 Dec (data/f4_sights.tsv) check it.
// After New Vegas's own update, the plugin puts F4's curve in for a mapped weapon, first person, no VATS; the
// first-person FOV (the weapon's camera, which the probe's FOV column reads) takes the same zoom. While New Vegas holds
// a scope's view (0x011e07b8 with the zoom reached, 0x011a3b31) it keeps the FOV it has, and so does F4's curve.
LARGE_INTEGER g_qpf;
#ifdef NC_TESTBUS
extern FILE* g_probe;
#else
constexpr FILE* g_probe = nullptr;  // the players' build records nothing: every `if (g_probe)` compiles away (FAULTS.md F28)
#endif
extern UInt32 g_frame;
UInt32 g_zoomNextA = 0x0095de30, g_zoomNextB = 0x0095de30;
float g_sightsU = 0.f;     // 0 out of sights .. 1 in, along F4's transition
bool g_sightsScope = false;  // the transition under way is a scope's
bool g_sightsOn = false;   // the last frame put F4's FOV in
LARGE_INTEGER g_sightsLastQpc = {};
inline float SettingF(UInt32 setting) { return *(float*)(setting + 4); }  // Setting::GetFloat (0x00403e20): +4

// The equipped weapon as New Vegas's zoom code finds it: the process's weapon entry (vtable +0x148), its form at +8
void* EquippedWeaponEntry(void* p)
{
    void* proc = *(void**)((char*)p + 0x68);
    if (!proc)
        return nullptr;
    typedef void*(__thiscall * GetEntry)(void*);
    return ((GetEntry)(*(void***)proc)[0x148 / 4])(proc);
}

namespace fpp  // fppose.h: the clips' own field of view
{
void FovTake(void* p);
void FovGive(void* p);
float AddFov(float f, float add);
}
namespace cam  // camera.h: the arms' field of view out of sights and in them
{
bool ArmsFov(void* p, float& rest, float& sights);
}
float g_armsRest = 0.f;  // the arms' FOV out of sights, as it last stood
void SightsAfterZoom(void* p, float elapsed)
{
    bool was = g_sightsOn;
    g_sightsOn = false;
    if (!S.sights || !p || elapsed <= 0.f)
        return;
    bool sighted = IronSights(p);
    void* entry = EquippedWeaponEntry(p);
    void* weap = entry ? *(void**)((char*)entry + 8) : nullptr;
    auto it = weap ? g_sightsTable.find(FormID(weap)) : g_sightsTable.end();
    bool ok = it != g_sightsTable.end();
    if (ok && *(UInt8*)0x011e07b8 && *(UInt8*)0x011a3b31)
    {
        g_sightsOn = was;  // New Vegas holds the scope's view: the curve stays where it is
        return;
    }
    // what New Vegas's own function would skip or do another way: its switch off (0x011e097c), the state at 0x00967ae0,
    // VATS, third person
    if (ok && (!*(UInt8*)(0x011e097c + 4) || ((bool(__thiscall*)(void*))0x00967ae0)(p) ||
               *(UInt32*)(0x011F2250 + 8) != 0 || *(UInt8*)((char*)p + 0x64C)))
        ok = false;
    if (!ok)
    {
        g_sightsU = sighted ? 1.f : 0.f;  // New Vegas has the FOV; pick up from where it is when F4's comes back
        g_armsRest = sighted ? 0.f : *(float*)((char*)p + 0x674);
        return;
    }
    // New Vegas's frame time (the elapsed it passes) jitters 10..25 ms at a steady 60 fps (its timer is coarse), which
    // would step the ease unevenly: the curve runs on the wall clock between calls (a call with no game time, paused,
    // doesn't move it; a hitch, the clocks over 30 ms apart, takes the game's time, as F4's animation would; at most
    // 100 ms a step)
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    float wall = g_sightsLastQpc.QuadPart ? float(now.QuadPart - g_sightsLastQpc.QuadPart) / float(g_qpf.QuadPart) : elapsed;
    g_sightsLastQpc = now;
    if (fabsf(wall - elapsed) > 0.03f)  // a hitch the two clocks see apart: the game's time, clamped
        wall = elapsed;
    if (wall > 0.1f)
        wall = 0.1f;
    if (g_sightsU <= 0.f)  // a transition starts from rest: a scope's or iron sights'
    {
        float zoom = 0.f;
        // New Vegas's own test (decomp tesobjectrefr.cpp, the first-person scope model): a weapon flagged "has scope" (0x4)
        // whose scope comes from a mod (flags2 +0x12C 0x2000, 0x004ad030; the hunting rifle) has one only with that
        // mod fitted (an entry with effect 14); 10 Dec: the bare hunting rifle took the 1/6 zoom on its iron sights
        bool modZoom = ((bool(__thiscall*)(void*, UInt32, float*))0x004bd8d0)(entry, 14, &zoom);
        bool hasScope = (*(UInt8*)((char*)weap + 0x100) & 0x4) != 0;
        bool scopeFromMod = (*(UInt32*)((char*)weap + 0x12C) & 0x2000) != 0;
        g_sightsScope = (hasScope && (!scopeFromMod || modZoom)) || modZoom;
    }
    const SightsData& sd = it->second;
    // A scope's zoom is the gun's own, New Vegas's (its sight FOV less a scope mod's effect 14, as UpdateScopeZoom reads it): Fallout 4
    // has one scope for all of ours, 6x, far closer than most of these were made for (the marksman carbine's: 30 degrees against 19)
    float scopeFov = 0.f;
    if (g_sightsScope && !S.f4ScopeZoom)
    {
        float less = 0.f;
        scopeFov = fabsf(((float(__thiscall*)(void*))0x00508070)(weap));
        if (((bool(__thiscall*)(void*, UInt32, float*))0x004bd8d0)(entry, 14, &less))
            scopeFov -= less;
    }
    float T = g_sightsScope ? sd.scopeS : sd.transitionS;
    if (T < 0.01f)
        T = 0.2f;
    float step = wall / T;
    g_sightsU = sighted ? std::min(1.f, g_sightsU + step) : std::max(0.f, g_sightsU - step);
    if (g_sightsU <= 0.f && !sighted && !was)
    {
        g_armsRest = *(float*)((char*)p + 0x674);
        return;  // at rest out of sights: New Vegas's own FOV stands
    }
    // The arms have a FOV of their own out of sights and in them (ApplyFov1st). Until 27 Dec it changed over at once and only the zoom
    // was eased: the gun jumped by 10 degrees in one frame, aiming in and out
    float arms = SettingF(0x01203168), rest = 0.f, sights = 0.f;
    if (cam::ArmsFov(p, rest, sights))
    {
        if (g_armsRest <= 1.f)
            g_armsRest = rest;
        const float by = fabsf(rest - sights) * step + 1e-4f;  // a reload changes what it goes back to
        if (rest == sights)
            g_armsRest = std::max(g_armsRest - 60.f * wall, std::min(g_armsRest + 60.f * wall, rest));
        else
            g_armsRest = std::max(g_armsRest - by, std::min(g_armsRest + by, rest));
        const float in = g_sightsScope ? g_sightsU : g_sightsU * g_sightsU * (3.f - 2.f * g_sightsU);
        arms = g_armsRest + (sights - g_armsRest) * in;
    }
    for (int i = 0; i < 2; ++i)  // the world's, the arms'
    {
        const float f = i ? arms : SettingF(0x0120315c);
        float& to = *(float*)((char*)p + 0x670 + 4 * i);
        if (scopeFov > 5.f)  // New Vegas's own: the arms' FOV takes the world's ratio
            to = f + (scopeFov * f / SettingF(0x0120315c) - f) * g_sightsU;
        else if (g_sightsScope)
            to = f + (2.f * atanf(sd.scopeTanRatio * tanf(f * 0.5f / kRad2DegF)) * kRad2DegF - f) * g_sightsU;
        else  // the clip's own degrees, by the blend's curve (hkbBlendCurveUtils 0x14172a880)
            to = fpp::AddFov(f, sd.fovAdd * g_sightsU * g_sightsU * (3.f - 2.f * g_sightsU));
    }
    *(UInt8*)0x011a3b31 = (g_sightsU <= 0.f || g_sightsU >= 1.f) ? 1 : 0;  // New Vegas's "zoom reached" flag
    g_sightsOn = g_sightsU > 0.f;
#ifdef NC_TESTBUS
    if (g_probe)
        fprintf(g_probe, "sights\t%u\t%.5f\t%.4f\t%d\t%.3f\t%.3f\n", g_frame, elapsed, g_sightsU, sighted ? 1 : 0,
                *(float*)((char*)p + 0x670), *(float*)((char*)p + 0x674));
#endif
}

void __fastcall ZoomHookA(void* self, void*, float elapsed)
{
    bool me = self == Player();
    if (me)
        fpp::FovTake(self);
    ((void(__thiscall*)(void*, float))g_zoomNextA)(self, elapsed);
    if (me)
    {
        SightsAfterZoom(self, elapsed);
        fpp::FovGive(self);
    }
}
void __fastcall ZoomHookB(void* self, void*, float elapsed)
{
    bool me = self == Player();
    if (me)
        fpp::FovTake(self);
    ((void(__thiscall*)(void*, float))g_zoomNextB)(self, elapsed);
    if (me)
    {
        SightsAfterZoom(self, elapsed);
        fpp::FovGive(self);
    }
}

// ---------------------------------------------------------------------------------------------------
// Shots. TESObjectWEAP::Fire (0x00523150) scatters a shot by a cone (0x00523a11..0x00523a9f):
//   degrees = GetMinSpreadDegrees(0x00524b80) + GetSpreadDegrees(0x00524be0) * Actor::GetSpread(1) (0x008b0dd0 at
//   0x00523a11, thiscall; the skill, condition, sneak and sights formula), then the perk entry point "calculate
//   weapon spread" (0x0059a030, 3), into radians at [ebp-0x1c].
// The shooter's flag at [ebp-0x2d] then skips the NPC aim (0x00523b1c -> 0x00524072), so GetSpread(2) at 0x00524019
// is NPC-only. Each projectile is launched with Projectile::Launch (0x009bca60, cdecl, 16 stack dwords) at
// 0x005245bd. Both hooks run on whichever thread fires (NPCs may fire from the AI threads): what the main
// thread needs goes through a small lock-free ring.

UInt32 g_spreadNext = 0x008b0dd0, g_launchNext = 0x009bca60, g_minSpreadNext = 0x00524b80;
DWORD g_mainThread = 0;

namespace lean  // lean.h
{
void OnLaunch(void* shooter, void* proj);
}
namespace ai
{
void OnHit(void* actor, float damage);
void OnLaunch(void* shooter, void* proj, void* base, void* weap, const float* at, float yaw, float pitch);
}
struct ShotEvent
{
    UInt32 tick;       // QPC ms
    float spreadAsked; // New Vegas's own cone for the shot, degrees
    float spreadUsed;  // the cone the shot got, degrees (the same while the aim model is off or the weapon unmapped)
    float projPitch, projHeading;  // the projectile's rotation as launched
    float lookPitch, lookHeading;  // the player's at that moment
    UInt32 projBase;               // the projectile's base form id
    UInt32 shotIndex;
    float argPitch, argHeading;    // the direction Fire asked CreateProjectile for (args 8, 7: the look + the cone)
    UInt32 projRef;                // the projectile's ref id, to follow its flight (ProbeTravel)
    float projPos[3];              // where it was created
};
const int kRing = 256;
ShotEvent g_ring[kRing];
std::atomic<UInt32> g_ringHead{0};
UInt32 g_ringTail = 0;
UInt32 g_shotCount = 0;

// The probe follows each player projectile for a few frames: its direction of flight (from where it was created to
// where it is a frame later) against the look at the shot, the direction it really took. Refs are looked up by id
// every frame (LookupFormByID 0x004839c0), so a projectile that is gone is never read.
struct Travel
{
    UInt32 ref, shot, frames;
    float pos[3], lookPitch, lookHeading;
};
std::vector<Travel> g_travel;
inline void* LookupForm(UInt32 id) { return ((void*(__cdecl*)(UInt32))0x004839c0)(id); }
float g_lastSpreadAsked = 0.f, g_lastSpreadUsed = 0.f;  // the player's last shot: New Vegas's cone, the cone used (deg)
float g_lastSpreadV = 0.f;                              // what GetSpread(1) gave Fire for the player
DWORD g_playerFireTid = 0;                              // set by SpreadHook for the player's Fire, used by MinSpreadHook

// Milliseconds since the plugin loaded. The game's Direct3D 9 device puts the x87 FPU in single precision (24-bit
// mantissa), so a double here is rounded like a float: counted from the machine's start (QPC: 88 million ms after a
// day) it came out in 8 ms steps, and every timer built on it (head bob, gait, landing, rates) stepped 8, 16 or 24 ms
// at a steady 60 fps (10 Dec: the gun jittering in place while running). Counted from the plugin's start in whole
// microseconds (integer arithmetic), it keeps 0.25 ms for the first hour of play and 1 ms up to four hours.
LARGE_INTEGER g_qpc0 = {};
double life::WallMsNow()
{
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    if (!g_qpc0.QuadPart)
        g_qpc0 = c;
    long long us = (c.QuadPart - g_qpc0.QuadPart) * 1000000LL / g_qpf.QuadPart;
    return (double)(us / 1000) + (double)(us % 1000) / 1000.0;
}

std::atomic<UInt32> g_spreadCalls{0}, g_spreadPlayerCalls{0};
void* g_spreadLastActor = nullptr;

float __fastcall SpreadHook(void* actor, void* /*edx*/, int mode)
{
    ++g_spreadCalls;
    g_spreadLastActor = actor;
    if (actor && actor == Player())
        ++g_spreadPlayerCalls;
    float v = ((float(__thiscall*)(void*, int))g_spreadNext)(actor, mode);
    if (actor && actor == Player())
    {
        g_lastSpreadV = v;  // Fire keeps it at [ebp-0x38] and multiplies the weapon's spread degrees by it
        g_playerFireTid = GetCurrentThreadId();
    }
    return v;
}

// The pellets of the player's shot (RadiusHook, AngleHook)
UInt32 g_radiusNext = 0x00476b70, g_angleNext = 0x00476b70;
DWORD g_pelletTid = 0;     // the thread of the player's Fire, from MinSpreadHook to its last pellet
bool g_pelletPlan = false; // the plan for this Fire is made
void* g_pelletWeap = nullptr;
size_t g_pelletAt = 0;
float g_pelletAngle = 0.f;
std::vector<f4::Pellet> g_pellets;
UInt32 g_pelletShots = 0;  // shots whose pellets were placed (nc probe)

// The call to GetMinSpreadDegrees in Fire (0x00523a75): Fire adds GetSpreadDegrees x GetSpread(1) to what this
// returns. For the player with a mapped weapon it returns F4's cone radius minus that term, so the sum is F4's cone;
// New Vegas's spread perk entry (0x0059a030) still applies after. Then F4's ApplyShotRecoil runs for the shot (once
// per Fire: the projectile loop 0x0052441e..0x0052467a is after the cone).
float __fastcall MinSpreadHook(void* weap, void* /*edx*/, UInt32 modded)
{
    float base = ((float(__thiscall*)(void*, UInt32))g_minSpreadNext)(weap, modded);
    if (g_pelletTid == GetCurrentThreadId())
        g_pelletTid = 0;  // another Fire on this thread: the player's is over
    if (g_playerFireTid != GetCurrentThreadId())
        return base;
    g_playerFireTid = 0;
    float sd = weap ? WeaponSpreadDeg(weap, modded) : 0.f;
    float nvCone = base + sd * g_lastSpreadV;
    g_lastSpreadAsked = nvCone;
    g_lastSpreadUsed = nvCone;
    g_aimActive = false;
    if (g_aimForce >= 0.f)
    {
        g_aimActive = true;
        g_lastSpreadUsed = g_aimForce;
        return g_aimForce - sd * g_lastSpreadV;
    }
    if (!S.aimModel || !weap)
        return base;
    UInt32 id = FormID(weap);
    auto it = g_aimTable.find(id);
    if (it == g_aimTable.end())
        return base;
    if (id != g_aimWeapon)
    {
        g_aim.Reset(it->second);  // F4 makes a new AimModel per equipped weapon
        g_recoilRebase = true;
        g_aimWeapon = id;
    }
    float cone = g_aim.ConeRadius(g_aimIn, g_aimSettings) * kRad2DegF;
    g_aim.ApplyShotRecoil(g_aimIn, g_aimSettings, RandRange);
    g_aimActive = true;
    g_lastSpreadUsed = cone;
    if (S.pellets)
        g_pelletWeap = weap, g_pelletPlan = false, g_pelletTid = GetCurrentThreadId();
    return cone - sd * g_lastSpreadV;
}

// Fire draws each projectile's radius and angle with two calls to RandomFloat (0x00476b70; 0x00524468, 0x00524486). For the player's
// shots under F4's cone the pellets come from F4's rule instead: they keep apart (core/f4_pellets.h). The first draw of a Fire
// brings the cone as it ends up, the ammo's and perks' share in it. Fire puts the offsets as pitch += sin(angle) x radius,
// yaw += cos(angle) x radius, and F4 counts the angle from straight down, so it gets a quarter turn less the angle.
float __cdecl RadiusHook(float lo, float hi)
{
    if (!g_pelletTid || g_pelletTid != GetCurrentThreadId())
        return ((float(__cdecl*)(float, float))g_radiusNext)(lo, hi);
    if (!g_pelletPlan)
    {
        // the projectiles of one shot: TESObjectWEAP 0x00525b20 (weapon, with a split beam, ignore the ammo, who)
        unsigned n = ((UInt8(__thiscall*)(void*, bool, bool, void*))0x00525b20)(g_pelletWeap, false, false, Player());
        f4::SpreadPellets(hi, n, RandRange, g_pellets);
        g_pelletPlan = true;
        g_pelletAt = 0;
        ++g_pelletShots;
    }
    f4::Pellet s;
    if (g_pelletAt < g_pellets.size())
        s = g_pellets[g_pelletAt++];
    else
        s.angle = RandRange(0.f, 6.28318548f), s.radius = RandRange(0.f, hi);
    g_pelletAngle = 1.57079633f - s.angle;
    return s.radius;
}
float __cdecl AngleHook(float lo, float hi)
{
    if (!g_pelletTid || g_pelletTid != GetCurrentThreadId())
        return ((float(__cdecl*)(float, float))g_angleNext)(lo, hi);
    return g_pelletAngle;
}

namespace fpa  // fpanim.h: the shot goes along the drawn view
{
bool ShotWithView(void* p, float& yaw, float& pitch);
}
namespace aimray  // shotaim.h: at the point under the crosshair
{
bool Aim(void* p, void* weap, const float* from, float& yaw, float& pitch);
bool Camera(float* at, float* fwd);
extern float g_point[3];
}
UInt32 __cdecl LaunchHook(UInt32 a0, UInt32 a1, UInt32 a2, UInt32 a3, UInt32 a4, UInt32 a5, UInt32 a6, UInt32 a7,
                          UInt32 a8, UInt32 a9, UInt32 a10, UInt32 a11, UInt32 a12, UInt32 a13, UInt32 a14, UInt32 a15)
{
    bool aimed = false;
    if ((void*)a1 == Player() && Player())
    {
        float yaw, pitch, dy, dp, from[3];
        memcpy(&yaw, &a7, 4), memcpy(&pitch, &a8, 4), memcpy(&dy, &a13, 4), memcpy(&dp, &a14, 4);
        memcpy(from, &a4, 4), memcpy(from + 1, &a5, 4), memcpy(from + 2, &a6, 4);
        if (S.straightShots && g_aimActive && aimray::Aim(Player(), (void*)a3, from, yaw, pitch))
        {
            // the cone laid round it (Fire's offsets: New Vegas adds them to yaw and pitch as they are, narrower looking up or down)
            f4::PelletAim(yaw, pitch, {atan2f(dy, dp), sqrtf(dy * dy + dp * dp)}, yaw, pitch);
            memcpy(&a7, &yaw, 4), memcpy(&a8, &pitch, 4);
            aimed = true;
        }
        else if (fpa::ShotWithView(Player(), yaw, pitch))
            memcpy(&a7, &yaw, 4), memcpy(&a8, &pitch, 4);
    }
    if (!aimed && g_pelletTid && g_pelletTid == GetCurrentThreadId() && (void*)a1 == Player())
    {
        // New Vegas adds the offsets to yaw and pitch as they are, which narrows the cone when looking up or down
        float yaw, pitch, dy, dp;
        memcpy(&yaw, &a7, 4), memcpy(&pitch, &a8, 4), memcpy(&dy, &a13, 4), memcpy(&dp, &a14, 4);
        f4::Pellet s = {atan2f(dy, dp), sqrtf(dy * dy + dp * dp)};
        f4::PelletAim(yaw - dy, pitch - dp, s, yaw, pitch);
        memcpy(&a7, &yaw, 4), memcpy(&a8, &pitch, 4);
    }
    typedef UInt32(__cdecl * LaunchFn)(UInt32, UInt32, UInt32, UInt32, UInt32, UInt32, UInt32, UInt32, UInt32, UInt32,
                                       UInt32, UInt32, UInt32, UInt32, UInt32, UInt32);
    UInt32 proj = ((LaunchFn)g_launchNext)(a0, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12, a13, a14, a15);
    if (proj)
    {
        lean::OnLaunch((void*)a1, (void*)proj);
        {
            float at[3], yaw, pitch;
            memcpy(at, &a4, 4), memcpy(at + 1, &a5, 4), memcpy(at + 2, &a6, 4), memcpy(&yaw, &a7, 4), memcpy(&pitch, &a8, 4);
            ai::OnLaunch((void*)a1, (void*)proj, (void*)a0, (void*)a3, at, yaw, pitch);
        }
    }
    void* p = Player();
    // the shooter is one of the arguments (Fire passes its `this` ref, [ebp+8]); a player shot is one that names the
    // player
    bool player = false;
    UInt32 args[16] = {a0, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12, a13, a14, a15};
    for (UInt32 a : args)
        if (p && a == (UInt32)p)
            player = true;
    if (player)
        shot_OnPlayerFire();
    if (player && proj)
    {
        UInt32 h = g_ringHead.load();
        ShotEvent& e = g_ring[h % kRing];
        e.tick = (UInt32)NowMs();
        e.spreadAsked = g_lastSpreadAsked;
        e.spreadUsed = g_lastSpreadUsed;
        float* r = Rot((void*)proj);
        e.projPitch = r[0];
        e.projHeading = r[2];
        float* pr = Rot(p);
        e.lookPitch = pr[0];
        e.lookHeading = pr[2];
        void* b = BaseForm((void*)proj);
        e.projBase = b ? FormID(b) : 0;
        // CreateProjectile(base, ref, target, weap, pos.x, pos.y, pos.z, yaw, pitch, node, aimTarget, aimed, special,
        // yawOffset, pitchOffset, 0) (decomp/src/fallout_shared/tesobjectweap.cpp, TESObjectWEAP::Fire)
        memcpy(&e.argHeading, &a7, 4);
        memcpy(&e.argPitch, &a8, 4);
        // New Vegas turns a player projectile off the direction Fire asked for while creating it (about 1.1 deg rms
        // at the hip, 0.4 in sights, with no cone at all; p1/RESULTS.md). Fallout 4 scatters the player's shots
        // inside the aim model's cone only: with the aim model on, the projectile keeps Fire's direction (the look
        // plus the F4 cone). APPROX(nv-cone-in-fire)
        if (S.straightShots && g_aimActive)
        {
            float* rr = Rot((void*)proj);
            rr[0] = e.argPitch;
            rr[2] = e.argHeading;
        }
        e.projRef = FormID((void*)proj);
        float* pp = Pos((void*)proj);
        e.projPos[0] = pp[0];
        e.projPos[1] = pp[1];
        e.projPos[2] = pp[2];
        e.shotIndex = ++g_shotCount;
        g_ringHead.store(h + 1);
    }
    return proj;
}

// ---------------------------------------------------------------------------------------------------
// The game's input state. The input poll (0x00A23010, thiscall on the input globals, called once a frame from the
// main loop at 0x0086F39E) reads DirectInput into the keyboard state at +0x18F8 (256 bytes, DIK order; last frame's at
// +0x19F8) and the mouse (DIMOUSESTATE2) at +0x1B24: lX, lY, lZ, then rgbButtons[8] at +0x1B30 (0 left, 1 right).
// Test builds write held buttons and keys there after the poll: xdotool never reaches gameplay on a lab's Xvfb display
// (harness README), and xNVSE's HoldKey/TapKey did nothing in the lab (9 Dec).

#ifdef NC_TESTBUS
FILE* g_probe = nullptr;
#endif
UInt32 g_pollNext = 0x00A23010;
void* g_input = nullptr;
inline UInt8* MouseButtons(void* in) { return (UInt8*)in + 0x1B30; }
inline UInt8* KeyStates(void* in) { return (UInt8*)in + 0x18F8; }

// A series of presses: n presses of `ms` each, `gap` ms apart, from `start` (NowMs). Main thread only.
struct Series
{
    int code;  // 0..255 a DIK key, 256 + n mouse button n
    double ms, gap;
    int n;
    double start;
    bool down = false;
};
std::vector<Series> g_series;
extern UInt32 g_frame;
void ProbePress(int code, bool down);
void PollSeries(void* input);

namespace mv
{
void OnPoll(void* input);
}
namespace cam
{
void OnPoll(void* input);
}
namespace useit
{
void OnPoll(void* input);
}
namespace melee
{
void OnPoll(void* input);
}
namespace shot
{
void OnPoll(void* input);
}

// After the game's input poll: the test build's presses go in, then P4 reads (and takes) the sprint key. Installed
// in both builds since P4 (the sprint key).
void __fastcall PollHook(void* input, void* /*edx*/)
{
    ((void(__thiscall*)(void*))g_pollNext)(input);
    g_input = input;
#ifdef NC_TESTBUS
    // "gamepad in use" (set by the poll when XInput answers; Proton shows Steam's virtual pad): every control is then
    // read from the pad alone. The lab plays with mouse and keyboard.
    *(UInt8*)0x011F35C8 = 0;
#endif
    PollSeries(input);
    mv::OnPoll(input);
    shot::OnPoll(input);
    cam::OnPoll(input);
    useit::OnPoll(input);  // (first: a bash can't start over an item)
    melee::OnPoll(input);
}

void PollSeries(void* input)
{
    if (g_series.empty())
        return;
    double now = WallMs();
    for (size_t i = 0; i < g_series.size();)
    {
        Series& h = g_series[i];
        double t = now - h.start, period = h.ms + h.gap;
        int k = (int)(t / period);
        bool down = k < h.n && t - k * period < h.ms;
        if (down != h.down)
            ProbePress(h.code, down);
        h.down = down;
        if (down)
        {
            if (h.code >= 256)
                MouseButtons(input)[(h.code - 256) & 7] = 0x80;
            else
                KeyStates(input)[h.code & 255] = 0x80;
        }
        if (k >= h.n)
        {
            g_series.erase(g_series.begin() + i);
            continue;
        }
        ++i;
    }
}

// ---------------------------------------------------------------------------------------------------
// Probe (phase 0): one row per frame and one per projectile, into a TSV in the game folder.

UInt32 g_frame = 0;
double g_lastFrameMs = 0;

void ProbeOpen(const std::string& name)
{
#ifndef NC_TESTBUS
    (void)name;
    Log("the probe is in the test build only");
#else
    if (g_probe)
        fclose(g_probe);
    std::string path = g_outDir + name;
    g_probe = fopen(path.c_str(), "w");
    if (!g_probe)
    {
        Log("ERROR: cannot write %s", path.c_str());
        return;
    }
    setvbuf(g_probe, nullptr, _IOFBF, 1 << 16);
    fprintf(g_probe, "# NVCombat probe %s; fire spread GMST %s = %.4f\n", kVersionText,
            FireSpreadScaleName() ? FireSpreadScaleName() : "?", FireSpreadScale());
    fprintf(g_probe, "kind\tframe\tms\tdt\tpitch\theading\tfov\tsights\tlmb\trmb\tshot\tspread_asked\tspread_used\t"
                     "proj_pitch\tproj_heading\tdev_pitch_deg\tdev_heading_deg\tproj_base\tspread0\tspread2\tspread3\t"
                     "aim_cone\taim_radius_deg\taim_shots\targ_dev_pitch_deg\targ_dev_heading_deg\t"
                     "aim_tgt_pitch_deg\taim_cur_pitch_deg\taim_cur_yaw_deg\t"
                     "pos_x\tpos_y\tpos_z\tcam_x\tcam_y\tcam_z\tcam_up_z\tcam_right_z\n");
    Log("probe -> %s", path.c_str());
#endif
}

void ProbePress(int code, bool down)
{
    if (g_probe)
        fprintf(g_probe, "%s\t%u\t%.1f\t%d\n", down ? "press" : "release", g_frame + 1, NowMs(), code);
}

void ProbeClose()
{
#ifdef NC_TESTBUS
    if (g_probe)
    {
        fclose(g_probe);
        g_probe = nullptr;
        Log("probe closed");
    }
#endif
}

const float kRad2Deg = 57.29578f;

float WrapPi(float a)
{
    while (a > 3.14159265f)
        a -= 6.2831853f;
    while (a < -3.14159265f)
        a += 6.2831853f;
    return a;
}

void ProbeFrame(void* p)
{
    double now = NowMs();
    double dt = g_lastFrameMs > 0 ? now - g_lastFrameMs : 0;
    g_lastFrameMs = now;
    ++g_frame;
    // projectiles launched in earlier frames: their direction of flight
    for (size_t i = 0; i < g_travel.size();)
    {
        Travel& t = g_travel[i];
        void* ref = LookupForm(t.ref);
        float* pp = ref ? Pos(ref) : 0;
        float dx = pp ? pp[0] - t.pos[0] : 0, dy = pp ? pp[1] - t.pos[1] : 0, dz = pp ? pp[2] - t.pos[2] : 0;
        float len = sqrtf(dx * dx + dy * dy + dz * dz);
        ++t.frames;
        if (pp && len > 1.f)
        {
            float pitch = -asinf(dz / len), heading = atan2f(dx, dy);
            if (g_probe)
                fprintf(g_probe, "travel\t%u\t%u\t%u\t%.4f\t%.4f\t%.1f\n", g_frame, t.shot, t.frames,
                        (pitch - t.lookPitch) * kRad2Deg, WrapPi(heading - t.lookHeading) * kRad2Deg, len);
            g_travel.erase(g_travel.begin() + i);
        }
        else if (!pp || t.frames > 5)
        {
            if (g_probe)
                fprintf(g_probe, "travel\t%u\t%u\t%u\tgone\n", g_frame, t.shot, t.frames);
            g_travel.erase(g_travel.begin() + i);
        }
        else
            ++i;
    }
    // shots first (they happened during the frame that just ended)
    UInt32 head = g_ringHead.load();
    if (head - g_ringTail > (UInt32)kRing)
        g_ringTail = head - kRing;
    for (; g_ringTail != head; ++g_ringTail)
    {
        ShotEvent& e = g_ring[g_ringTail % kRing];
        if (g_probe)
            fprintf(g_probe, "shot\t%u\t%u\t\t%.5f\t%.5f\t\t\t\t\t%u\t%.4f\t%.4f\t%.5f\t%.5f\t%.4f\t%.4f\t%08X\t\t\t\t\t\t\t%.4f\t%.4f\t%.2f\t%.2f\t%.2f\n",
                    g_frame, e.tick, e.lookPitch, e.lookHeading, e.shotIndex, e.spreadAsked, e.spreadUsed, e.projPitch,
                    e.projHeading, (e.projPitch - e.lookPitch) * kRad2Deg, WrapPi(e.projHeading - e.lookHeading) * kRad2Deg,
                    e.projBase, (e.argPitch - e.lookPitch) * kRad2Deg, WrapPi(e.argHeading - e.lookHeading) * kRad2Deg, e.projPos[0], e.projPos[1], e.projPos[2]);
        float cam[3], fwd[3];
        if (g_probe && aimray::Camera(cam, fwd))
            fprintf(g_probe, "aimray\t%.3f\t%.3f\t%.3f\t%.6f\t%.6f\t%.6f\t%.2f\t%.2f\t%.2f\n", cam[0], cam[1], cam[2], fwd[0], fwd[1], fwd[2],
                    aimray::g_point[0], aimray::g_point[1], aimray::g_point[2]);
        if (g_probe && e.projRef && g_travel.size() < 64)
            g_travel.push_back({e.projRef, e.shotIndex, 0, {e.projPos[0], e.projPos[1], e.projPos[2]}, e.lookPitch,
                                e.lookHeading});
    }
    if (!g_probe)
        return;
    // the buttons as the game read them this frame (after any test-build injection)
    bool lmb = g_input && (MouseButtons(g_input)[0] & 0x80);
    bool rmb = g_input && (MouseButtons(g_input)[1] & 0x80);
    float fov = 0;
    if (void* cam = SceneCamera())
        fov = 2.f * atanf(Frustum(cam)[1]) * kRad2Deg;
    float* r = Rot(p);
    // Actor::GetSpread's per-actor caches (0x008b0dd0): mode 0 at +0x17C, 2 at +0x180, 3 at +0x184 (-1: not asked yet
    // this frame)
    const float* sc = (const float*)((char*)p + 0x17C);
    float aimR = g_aimWeapon ? g_aim.ConeRadius(g_aimIn, g_aimSettings) * kRad2Deg : 0.f;
    // movement (9 Dec, after the creator's play): the player's position, and the first-person camera's world position
    // and its up and right axes' height (NiAVObject's world transform at +0x68: rotation, then translation at +0x8C;
    // a NiCamera looks down its X axis, Y up, Z right): head bob and roll
    float* pos = Pos(p);
    float cm[12] = {};
    if (void* cam = SceneCamera())
        memcpy(cm, (char*)cam + 0x68, sizeof cm);
    fprintf(g_probe, "frame\t%u\t%.1f\t%.2f\t%.5f\t%.5f\t%.2f\t%d\t%d\t%d\t%u\t\t\t\t\t\t\t\t%.4f\t%.4f\t%.4f\t%.4f\t%.4f\t%u\t\t\t%.4f\t%.4f\t%.4f"
                     "\t%.2f\t%.2f\t%.2f\t%.2f\t%.2f\t%.2f\t%.4f\t%.4f\n",
            g_frame, now, dt, r[0], r[2], fov, IronSights(p) ? 1 : 0, lmb ? 1 : 0, rmb ? 1 : 0, g_shotCount, sc[0], sc[1],
            sc[2], g_aim.cone, aimR, g_aim.shots, g_aim.target.y * kRad2Deg, g_aim.current.y * kRad2Deg,
            g_aim.current.x * kRad2Deg, pos[0], pos[1], pos[2], cm[9], cm[10], cm[11], cm[7], cm[8]);
}

#include "movement.h"  // P4: Fallout 4's movement for the player
#include "stagger.h"   // every weapon's F4 stagger, bash damage and death list
#include "shot.h"      // P5: shot to hit
#include "fpanim.h"       // F4's first-person animations for camera.h
#include "camera.h"    // P6: camera shake on hits, weapon sway and lag
#include "hitreact.h"  // enemy hit reactions with F4's own flinches, F4's hit knockback
#include "hittwist.h"  // F4's hit twist on New Vegas's people (13 Dec)
#include "downed.h"    // F4's both legs crippled (13 Dec)
#include "lean.h"      // F4's cover poses on one person (25 Dec, plan C1)
#include "smooth.h"    // from the pose they are seen in into the next clip (26 Dec)
#include "dodge.h"     // F4's dodge clips on New Vegas's dodges (13 Dec)
#include "aimpose.h"   // F4's aiming turn of the spine for enemies (25 Dec, plan B7)
#include "gunalert.h"  // a gun with nothing in front of it is held in (25 Dec, plan D1)
#include "enemyspeed.h"  // F4's walk and run speeds for New Vegas's armed people (13 Dec)
#include "deathanim.h"  // F4's death animations on New Vegas's people (13 Dec)
#include "explosion.h"  // F4's cripple stagger, explosion stagger and explosion knockdowns (12 Dec)
#include "melee.h"     // P6: bash and quick throw
#include "useitem.h"   // stimpaks and Stealth Boys used by hand (26 Dec)
#include "thirdperson.h"  // P6: F4's third-person camera
#include "jump.h"         // P4: F4's jump and landing
#include "arc.h"          // P6: F4's grenade arc
#include "playeranim.h"  // the player's own body and blows with F4's clips (26 Dec)
#include "fpclip.h"    // test builds: the first-person meshes as drawn (26 Dec)
#include "crosshair.h" // P6: the crosshair shows the cone (lead)
#ifdef NC_TESTBUS
#include "crashnote.h"
#endif
#include "ai.h"        // F4's combat behaviour for people with guns (25 Dec, plan C2)
#include "shotaim.h"   // F4's shots at the point under the crosshair
#include "claw.h"      // F4's deathclaws (25 Dec, plan E)
#include "aiclose.h"   // what F4's close fighters share
#include "aiclaw.h"    // how they fight
#include "aimelee.h"   // people with a blade or bare hands (25 Dec)
#include "hooks.h"     // which feature needs which hooks
#include "reset.h"     // what each feature forgets on a load, and finishes before a save

// ---------------------------------------------------------------------------------------------------
// Test build: our verbs and values for the harness

#ifdef NC_TESTBUS
namespace nctest
{
int Verb(const std::vector<std::string>& t, const std::string& line, void* a, DWORD now)
{
    if (t[0] != "nc" || t.size() < 2)
        return 0;
    if (int r = shot::Verb(t))
        return r;
    if (int r = cam::Verb(t))
        return r;
    if (int r = useit::Verb(t))
        return r;
    if (int r = melee::Verb(t))
        return r;
    if (int r = tp::Verb(t))  //
        return r;
    if (int r = arc::Verb(t))  // F4's grenade arc
        return r;
    if (int r = stg::Verb(t))  // F4's weapon stagger
        return r;
    if (int r = fpp::Verb(t))
        return r;
    if (int r = fpa::Verb(t))  // F4's first-person animations
        return r;
    if (int r = xh::Verb(t))
        return r;
    if (int r = xp::Verb(t))  // explosion.h
        return r;
    if (fpclip::Command(t))
        return 1;
    if (int r = pa::Verb(t))
        return r;
    if (int r = lean::Verb(t))
        return r;
    if (int r = sm::Verb(t))
        return r;
    if (int r = claw::Verb(t))
        return r;
    if (int r = blade::Verb(t))
        return r;
    if (int r = ai::Verb(t))
        return r;
    if (t[1] == "probe" && t.size() >= 3)
    {
        // nc probe on [FILE] | off
        if (t[2] == "on")
        {
            ProbeOpen(t.size() > 3 ? t[3] : S.probeFile);
            modlab::Out("probe on (%s)", t.size() > 3 ? t[3].c_str() : S.probeFile.c_str());
        }
        else
        {
            ProbeClose();
            modlab::Out("probe off");
        }
        return 1;
    }
    if (t[1] == "mark" && t.size() >= 3)
    {
        // nc mark TEXT: a line in the probe (where a take's parts start)
        if (g_probe)
            fprintf(g_probe, "mark\t%u\t%.1f\t%s\n", g_frame, NowMs(), line.substr(line.find(t[2])).c_str());
        modlab::Out("mark %s", t[2].c_str());
        return 1;
    }
    if ((t[1] == "hold" || t[1] == "tap") && t.size() >= 3)
    {
        // nc hold lmb|rmb|DIK MS [N GAP_MS] [nowait]: the game sees the button or key down for MS ms (N times, GAP_MS
        // apart; the script waits for the whole series unless `nowait`). nc tap X = 60 ms.
        bool nowait = t.back() == "nowait";
        std::vector<std::string> u(t.begin(), nowait ? t.end() - 1 : t.end());
        int code = u[2] == "lmb" ? 256 : u[2] == "rmb" ? 257 : atoi(u[2].c_str());
        double ms = u[1] == "tap" ? 60 : (u.size() > 3 ? atof(u[3].c_str()) : 60);
        int n = u.size() > 4 ? atoi(u[4].c_str()) : 1;
        double gap = u.size() > 5 ? atof(u[5].c_str()) : 300;
        Series ser;
        ser.code = code;
        ser.ms = ms;
        ser.gap = gap;
        ser.n = n;
        ser.start = WallMs();
        g_series.push_back(ser);
        modlab::Out("%s %s %.0f ms x%d", t[1].c_str(), t[2].c_str(), ms, n);
        if (nowait)
            return 1;
        modlab::Wait((DWORD)(n * (ms + gap)));
        return 2;
    }
    if (t[1] == "aim")
    {
        // nc aim on|off: the aim model for the player's next shots
        // nc aim force DEG: every player shot gets a cone of DEG (a test of what isn't the cone); nc aim force off
        if (t.size() >= 4 && t[2] == "recoil")
            S.recoil = t[3] == "on";
        else if (t.size() >= 4 && t[2] == "straight")
            S.straightShots = t[3] == "on";
        else if (t.size() >= 4 && t[2] == "pellets")
            S.pellets = t[3] == "on";
        else if (t.size() >= 4 && t[2] == "force")
            g_aimForce = t[3] == "off" ? -1.f : (float)atof(t[3].c_str());
        else if (t.size() >= 3)
            S.aimModel = t[2] == "on";
        modlab::Out("aim model %s (straight shots %s, recoil %s): weapon %08X, crippled arms %u, AP %.2f, move %.2f, cone %.3f (radius %.3f deg), shots %u, table %u weapons",
                    S.aimModel ? "on" : "off", S.straightShots ? "on" : "off", S.recoil ? "on" : "off", g_aimWeapon, g_aimIn.crippledLimbs, Player() ? mv_ActionPoints(Player()) : -1.f, g_aimIn.moveNorm, g_aim.cone,
                    g_aimWeapon ? g_aim.ConeRadius(g_aimIn, g_aimSettings) * kRad2Deg : 0.f, g_aim.shots,
                    (unsigned)g_aimTable.size());
        return 1;
    }
    // nc npcpose FORMID: a person's pelvis and head height above its place, its weapon's height, and the sequence files
    // in its AnimData's 8 slots (down_reload.py's check: a person down on both legs reloading stays on the ground)
    if (t[1] == "bodies" && t.size() >= 3)  // a ragdoll's bodies: motion kinds, the fastest, which way
    {
        void* a = modlab::Target(t[2]);
        void* root = a ? nc::hr::Root3D(a) : nullptr;
        std::map<int, int> kinds;
        float up = -1e9f, down = 1e9f, side = 0.f;
        std::string held;
        nc::da::EachBody((char*)root, [&](char* node, void* hk) {
            char* m = (char*)((void*(__thiscall*)(void*))0x009d9f40)(hk);
            const float* v = (const float*)(m + 0xD0);
            ++kinds[*(UInt8*)(m + 8)];
            if (*(UInt8*)(m + 8) == 4 && held.size() < 200)
                held += std::string(held.empty() ? "" : ", ") + (*(char**)(node + 8) ? *(char**)(node + 8) : "?");
            up = std::max(up, v[2]), down = std::min(down, v[2]), side = std::max(side, sqrtf(v[0] * v[0] + v[1] * v[1]));
        });
        std::string k;
        for (auto& p : kinds)
            k += " " + std::to_string(p.second) + " of kind " + std::to_string(p.first);
        modlab::Out("bodies %s:%s; up %.2f, down %.2f, sideways %.2f Havok units a second; animation holds %s", t[2].c_str(), k.c_str(), up, down, side, kinds.size() > 1 ? held.c_str() : kinds.count(4) ? "all" : "none");
        return 1;
    }
    if (t[1] == "npcpose" && t.size() >= 3)
    {
        void* a = modlab::Target(t[2]);
        void* root = a ? nc::hr::Root3D(a) : nullptr;
        void* pel = root ? nc::cam::FindNode(root, "Bip01 Pelvis") : nullptr;
        void* head = root ? nc::cam::FindNode(root, "Bip01 Head") : nullptr;
        void* wpn = root ? nc::cam::FindNode(root, "Weapon") : nullptr;
        if (!a || !pel || !head)
        {
            modlab::Out("npcpose %s: no actor or bones", t[2].c_str());
            return 1;
        }
        float z = Pos(a)[2];
        std::string o;
        void* ad = ((void*(__thiscall*)(void*))0x008b70d0)(a);
        for (int i = 0; ad && i < 8; ++i)
        {
            void* seq = *(void**)((char*)ad + 0xE0 + 4 * i);
            const char* nm = seq ? *(const char**)((char*)seq + 0x08) : nullptr;
            const char* b = nm ? nm : "-";
            for (const char* q = b; nm && *q; ++q)
                if (*q == '\\' || *q == '/')
                    b = q + 1;
            o += i ? "|" : "";
            o += b;
        }
        // both hands in the Weapon node's frame (the gun's own axes): where the grip and the support hand sit on the gun
        float hl[3] = {NAN, NAN, NAN}, hr[3] = {NAN, NAN, NAN};
        void* lh = nc::cam::FindNode(root, "Bip01 L Hand");
        void* rh = nc::cam::FindNode(root, "Bip01 R Hand");
        // the palm: halfway from the hand bone (the wrist) to the middle finger's knuckle (Finger2)
        auto palm = [&](void* h, const char* knuckle, float* out) {
            float k[3];
            void* f = nc::cam::FindNode(root, knuckle);
            if (!wpn || !h || !nc::cam::InFrame(h, wpn, out, -1, nullptr))
                return;
            if (f && nc::cam::InFrame(f, wpn, k, -1, nullptr))
                for (int j = 0; j < 3; ++j)
                    out[j] = 0.5f * (out[j] + k[j]);
        };
        palm(lh, "Bip01 L Finger2", hl);
        palm(rh, "Bip01 R Finger2", hr);
        void* we = EquippedWeaponEntry(a);
        void* wf = we ? *(void**)((char*)we + 8) : nullptr;
        modlab::Out("npcpose %08X: gun %08X pelvis %.1f head %.1f weapon %.1f lhand %.1f %.1f %.1f rhand %.1f %.1f %.1f | %s", FormID(a), wf ? FormID(wf) : 0u,
                    nc::cam::WorldPos(pel)[2] - z, nc::cam::WorldPos(head)[2] - z, wpn ? nc::cam::WorldPos(wpn)[2] - z : -999.f,
                    hl[0], hl[1], hl[2], hr[0], hr[1], hr[2], o.c_str());
        return 1;
    }
    if (t[1] == "anim")
    {
        // nc anim: the first-person AnimData's sequences (+0xE0, 8 slots): group type, key count, key times
        void* ad = Player() ? *(void**)((char*)Player() + 0x690) : nullptr;
        std::string o;
        char b[96];
        for (int i = 0; ad && i < 8; ++i)
        {
            void* seq = *(void**)((char*)ad + 0xE0 + 4 * i);
            void* grp = seq ? *(void**)((char*)seq + 0x74) : nullptr;
            if (!grp)
                continue;
            UInt16 type = *(UInt16*)((char*)grp + 0x10);
            UInt32 n = *(UInt32*)((char*)grp + 0x14);
            float* tm = *(float**)((char*)grp + 0x18);
            snprintf(b, sizeof b, "[%d %p g%p %04X n%u:", i, seq, grp, type, n);
            o += b;
            {
                // NiControllerSequence: +0x08 name, +0x0C interpolator count, +0x14 the interpolator array (0x10 a
                // slot, the interpolator first): its vtable tells a ported clip (NiTransformInterpolator) from New
                // Vegas's own (B-spline)
                const char* nm = *(const char**)((char*)seq + 0x08);
                UInt32 cnt = *(UInt32*)((char*)seq + 0x0C);
                char* arr = *(char**)((char*)seq + 0x14);
                void* ip0 = arr && cnt ? *(void**)arr : nullptr;
                snprintf(b, sizeof b, " '%s' c%u vt%p", nm ? nm : "", cnt, ip0 ? *(void**)ip0 : nullptr);
                o += b;
            }
            for (UInt32 k = 0; tm && k < n && k < 12; ++k)
            {
                snprintf(b, sizeof b, " %.3f", tm[k]);
                o += b;
            }
            o += "] ";
        }
        modlab::Out("anim %p: %s", ad, o.c_str());
        return 1;
    }
    if (t[1] == "ccset" && t.size() >= 4)
    {
        // nc ccset OFF VALUE: write a float into the player's character controller (finding its fields)
        void* cc = Player() ? mv::CharController(Player()) : nullptr;
        if (cc)
            *(float*)((char*)cc + strtoul(t[2].c_str(), 0, 16)) = (float)atof(t[3].c_str());
        modlab::Out("cc %p +%s = %s", cc, t[2].c_str(), t[3].c_str());
        return 1;
    }
    if (t[1] == "cc")
    {
        // nc cc [FROM TO]: the player's character controller's non-zero floats (finding its fields)
        void* cc = Player() ? ((void*(__thiscall*)(void*))0x009306d0)(Player()) : nullptr;
        UInt32 from = t.size() > 3 ? strtoul(t[2].c_str(), 0, 16) : 0x380, to = t.size() > 3 ? strtoul(t[3].c_str(), 0, 16) : 0x600;
        std::string o;
        char b[64];
        for (UInt32 off = from; cc && off < to; off += 4)
        {
            float f = *(float*)((char*)cc + off);
            UInt32 u = *(UInt32*)((char*)cc + off);
            if (u && fabsf(f) > 1e-4f && fabsf(f) < 1e6f)
            {
                snprintf(b, sizeof b, "%X=%.4g ", off, f);
                o += b;
            }
        }
        modlab::Out("cc %p: %s", cc, o.c_str());
        return 1;
    }
    if (t[1] == "projs")
    {
        // nc projs: every projectile form: id flags type speed (into the log)
        shot::ForEachForm([&](void* f) {
            if (FormType(f) == shot::kFormType_Projectile)
            {
                shot::ProjData* d = shot::Proj(f);
                Log("proj %08X flags %04X type %u gravity %.2f speed %.0f range %.0f", FormID(f), d->flags, d->type,
                    d->gravity, d->speed, d->range);
            }
        });
        modlab::Out("projectiles listed in the log");
        return 1;
    }
    if (t[1] == "form" && t.size() >= 3)
    {
        // nc form ID: a form's type, and a projectile's data
        void* f = LookupForm(strtoul(t[2].c_str(), 0, 16));
        if (f && FormType(f) == shot::kFormType_Projectile)
        {
            shot::ProjData* d = shot::Proj(f);
            modlab::Out("form %s: projectile flags %04X type %u gravity %.3f speed %.0f range %.0f", t[2].c_str(),
                        d->flags, d->type, d->gravity, d->speed, d->range);
        }
        else
            modlab::Out("form %s: %p type %02X", t[2].c_str(), f, f ? FormType(f) : 0);
        return 1;
    }
    if (t[1] == "shot")
    {
        // nc shot press on|off: P5's fire on press; nc shot hitscan on|off
        if (t.size() >= 4 && t[2] == "react")
            shot::SS.hitReactions = t[3] == "on";
        if (t.size() >= 4 && t[2] == "hitscan")
        {
            shot::SS.hitscan = t[3] == "on";
            shot::ApplyHitscan(shot::SS.hitscan);
        }
        if (t.size() >= 4 && t[2] == "press")
        {
            shot::SS.fireOnPress = t[3] == "on";
        }
        // fire on press's own counts: nc fireonpress (shot.h)
        modlab::Out("shot: reactions %s (%u, %u without an idle); hitscan %s (%u projectiles); fire on press %s; StartAttack calls %u/%u/%u, player %u; burst re-presses %u", shot::SS.hitReactions ? "on" : "off", shot::g_reactions, shot::g_reactNoIdle, shot::SS.hitscan ? "on" : "off", (unsigned)shot::g_hitscanDone.size(),
                    shot::SS.fireOnPress ? "on" : "off", shot::g_startCalls[0], shot::g_startCalls[1],
                    shot::g_startCalls[2], shot::g_startPlayer, shot::g_represses);
        return 1;
    }
    if (t[1] == "move")
    {
        // nc move on|off | speeds on|off | accel S | decel S | wall on|off: P4's movement
        if (t.size() >= 4 && t[2] == "speeds")
            mv::MS.speeds = t[3] == "on";
        else if (t.size() >= 4 && t[2] == "pace")
            mv::MS.pace = (float)atof(t[3].c_str()), mv::g_limAt = -1e9;
        else if (t.size() >= 4 && t[2] == "accel")
            mv::MS.accelTime = (float)atof(t[3].c_str());
        else if (t.size() >= 4 && t[2] == "decel")
            mv::MS.decelTime = (float)atof(t[3].c_str());
        else if (t.size() >= 4 && t[2] == "hold")
            mv::MS.sprintHold = t[3] == "on";
        else if (t.size() >= 4 && t[2] == "bob")
            mv::MS.bob = t[3] == "on";
        else if (t.size() >= 4 && t[2] == "spring")
            mv::MS.spring = t[3] == "on";
        else if (t.size() >= 3)
            mv::MS.enabled = t[2] == "on";
        modlab::Out("movement %s (speeds %s, accel %.3f s, decel %.3f s, sprint %s), Move calls %u", mv::MS.enabled ? "on" : "off",
                    mv::MS.speeds ? "on" : "off", mv::MS.accelTime, mv::MS.decelTime, mv::MS.sprintHold ? "held" : "toggled",
                    mv::g_moveCalls);
        if (void* p = Player())
        {
            const mv::Limits& L = mv::SpeedLimits(p);
            modlab::Out("  type %s: walk %.2f run %.2f back %.2f sprint %.2f; weapon weight %.2f (x%.4f), New Vegas's own x%.4f, "
                        "crippled legs %d, over-encumbered %d",
                        L.type, L.m.s[2][1], L.m.s[2][2], L.m.s[3][2], L.m.s[2][3], L.weight, L.k, L.nv, L.legs, L.over);
        }
        life::Status();
        return 1;
    }
    // nc hands [show]: the first-person hand and Pip-Boy pieces (name, app-cull flag, world position) and the Pip-Boy
    // screen's setup (FOPipboyManager +0x28 set up, +0xD8 the screen); "show" clears the cull flag on the hands
    if (t[1] == "hands")
    {
        void* root = cam::FirstPersonRoot(Player());
        bool show = t.size() >= 3 && t[2] == "show";
        bool all = t.size() >= 3 && t[2] == "all";  // every node of the first-person tree, shapes too (13 Dec)
        // test: "nc hands hide NAME [NAME...]" culls those nodes (APP_CULLED), "nc hands unhide NAME..." clears it
        bool hide = t.size() >= 4 && (t[2] == "hide" || t[2] == "unhide");
        int n = 0;
        std::function<void(char*, int)> walk = [&](char* o, int depth) {
            if (!o || depth > 60)
                return;
            const char* nm = *(const char**)(o + 0x08);
            if (nm && hide)
            {
                for (size_t i = 3; i < t.size(); ++i)
                    if (!_stricmp(nm, t[i].c_str()))
                    {
                        UInt32& fl = *(UInt32*)(o + 0x30);
                        fl = t[2] == "hide" ? (fl | 1u) : (fl & ~1u);
                        modlab::Out("%s %s flags %08X", t[2].c_str(), nm, fl);
                        ++n;
                    }
            }
            else if (nm && all && n < 400)
            {
                float* w = (float*)(o + 0x8C);
                modlab::Out("%-36s d%d flags %08X world (%.1f, %.1f, %.1f) scale %.3f", nm, depth, *(UInt32*)(o + 0x30), w[0],
                            w[1], w[2], *(float*)(o + 0x64));
                ++n;
            }
            else if (nm && (strstr(nm, "Hand") || strstr(nm, "PipBoy") || strstr(nm, "pipboy") || strstr(nm, "Arm") ||
                       strstr(nm, "ForeTwist") || !strcmp(nm, "Weapon") || !strcmp(nm, "Camera1st") || !strcmp(nm, "Bip01") ||
                       !strcmp(nm, "Bip01 NonAccum") || !strcmp(nm, "Bip01 Looking") || !strcmp(nm, "Bip01 Translate") ||
                       !strcmp(nm, "Bip01 Rotate") || !strcmp(nm, "Bip") || !strcmp(nm, "Bip01 Spine2")) && n < 60)
            {
                UInt32& fl = *(UInt32*)(o + 0x30);
                float* w = (float*)(o + 0x8C);  // world translate
                float* r = (float*)(o + 0x68);  // world rotate (rows)
                modlab::Out("%-28s flags %08X%s world (%.1f, %.1f, %.1f) scale %.2f rot %.3f %.3f %.3f | %.3f %.3f %.3f | "
                            "%.3f %.3f %.3f",
                            nm, fl, fl & 1 ? " CULLED" : "", w[0], w[1], w[2], *(float*)(o + 0x64), r[0], r[1], r[2], r[3],
                            r[4], r[5], r[6], r[7], r[8]);
                if (show && (strstr(nm, "Hand") || strstr(nm, "Arm")))
                    fl &= ~1u;
                ++n;
            }
            if (cam::AsNode(o))
            {
                char** kids = *(char***)(o + 0xA0);
                UInt16 count = *(UInt16*)(o + 0xA6);
                for (UInt16 i = 0; kids && i < count; ++i)
                    walk(kids[i], depth + 1);
            }
        };
        walk((char*)root, 0);
        char* im = *(char**)0x011d8a80;
        char* pm = im ? *(char**)(im + 0x174) : nullptr;
        modlab::Out("first-person root %p, %d pieces; Pip-Boy manager %p set up %d screen %p; bUsePipboyMode %d", root, n,
                    pm, pm ? *(UInt8*)(pm + 0x28) : -1, pm ? *(void**)(pm + 0xD8) : nullptr, *(UInt8*)0x011DB2D0);
        return 1;
    }
    // nc fade SEL: how far away the game still draws him: its fade node (range, type, alpha now), the draw distance setting and his bone level (0x00B4E030, 0x008E5730)
    // nc fade set ACTORS OBJECTS ITEMS: the three settings now, as the game's own video menu sets them (0x007D1BB0, 0x004506B0)
    if (t[1] == "fade" && t.size() >= 3)
    {
        float* table = (float*)0x011ad7b8;
        if (t[2] == "set" && t.size() >= 6)
        {
            float v[3] = {(float)atof(t[3].c_str()), (float)atof(t[4].c_str()), (float)atof(t[5].c_str())};
            *(float*)(0x011c3ec0 + 4) = table[3] = v[0];
            *(float*)(0x011c3d78 + 4) = v[1];
            for (int i : {0, 1, 4, 5, 8, 10})
                table[i] = v[1];
            *(float*)(0x011c3d0c + 4) = table[2] = v[2];
        }
        void* a = t[2] == "set" || t[2] == "all" ? nullptr : modlab::Target(t[2]);
        void* rs = a ? *(void**)((char*)a + 0x64) : nullptr;
        char* root = rs ? *(char**)((char*)rs + 0x14) : nullptr;
        char* proc = a ? *(char**)((char*)a + 0x68) : nullptr;
        if (t[2] == "all")  // everyone processed near the player: distance, how drawn he is (0 to 1), hidden by a flag, bone level
        {
            float* me = Pos(Player());
            dn::ForHigh([&](void* who) {
                float* w = Pos(who);
                char* r3 = (char*)hr::Root3D(who);
                char* pr = *(char**)((char*)who + 0x68);
                modlab::Out("near %08X base %08X dist %.0f alpha %.2f hidden %d parent %d bones %d", FormID(who), FormID(*(void**)((char*)who + 0x20)),
                            sqrtf((w[0] - me[0]) * (w[0] - me[0]) + (w[1] - me[1]) * (w[1] - me[1]) + (w[2] - me[2]) * (w[2] - me[2])), r3 ? *(float*)(r3 + 0xB8) : -1.f,
                            r3 ? *(UInt32*)(r3 + 0x30) & 1 : -1, r3 && *(void**)(r3 + 0x18) ? 1 : 0, pr ? *(int*)(pr + 0x2E8) : -9);
            });
        }
        void* cam3 = ((void*(__cdecl*)())0x0045c670)();
        void* camera = cam3 ? ((void*(__thiscall*)(void*))0x006629f0)(cam3) : nullptr;
        modlab::Out("zoom: LOD adjust %.3f, world FOV %.1f", camera ? *(float*)((char*)camera + 0x110) : 0.f, *(float*)((char*)Player() + 0x670));
        modlab::Out("fade: actors %.2f objects %.2f items %.2f; body %s range %.0f to %.0f type %d alpha %.2f %.2f %.2f; bones %d (mult %d); frame %u at %u ms", table[3], table[0], table[2], root ? "loaded" : "none",
                    root ? *(float*)(root + 0xAC) : 0.f, root ? *(float*)(root + 0xB0) : 0.f, root ? *(int*)(root + 0xC4) : -1, root ? *(float*)(root + 0xB4) : 0.f, root ? *(float*)(root + 0xB8) : 0.f, root ? *(float*)(root + 0xBC) : 0.f,
                    root && proc ? *(int*)(proc + 0x2E8) : -9, *(int*)(0x011ccf88 + 4), g_frame, GetTickCount());
        return 1;
    }
    // nc limbs [restore]: the player's lost limbs (ExtraDismemberedLimbs, saved with the game) and the dismember
    // sections hidden on the first- and third-person bodies. A save made under Lost Limbs keeps a lost arm's record
    // when that mod is off, and the game keeps its hand hidden in first person (10 Dec, the play copy: no left hand on any
    // rifle). "restore" removes the record and shows every section again (Lost Limbs' Regrow), test use.
    if (t[1] == "limbs")
    {
        void* pl = Player();
        bool restore = t.size() >= 3 && t[2] == "restore";
        std::string miss;
        UInt16 lost = 0;
        for (int l = 0; l < 15; ++l)
            if (((bool(__thiscall*)(void*, int))0x00573090)(pl, l))
            {
                miss += " " + std::to_string(l);
                lost |= 1 << l;
            }
        // a lost limb takes the parts below it on that arm, leg or head (BGSBodyPartData: 1-2 head, 3-4 left arm,
        // 5-6 right arm, 7-9 left leg, 10-12 right leg)
        auto regrown = [&](int part) {
            for (int l = 1; l <= 12; ++l)
                if ((lost >> l) & 1)
                {
                    int last = l <= 2 ? 2 : l <= 4 ? 4 : l <= 6 ? 6 : l <= 9 ? 9 : 12;
                    if (part >= l && part <= last)
                        return true;
                }
            return false;
        };
        modlab::Out("missing limbs (BGSBodyPartData index):%s", miss.empty() ? " none" : miss.c_str());
        modlab::Out("health %.1f, limbs: head %.1f body %.1f left arm %.1f right arm %.1f left leg %.1f right leg %.1f", mv::AV(pl, 16), mv::AV(pl, 25), mv::AV(pl, 26), mv::AV(pl, 27), mv::AV(pl, 28), mv::AV(pl, 29), mv::AV(pl, 30));
        if (restore && lost)
            ((void(__thiscall*)(void*, UInt32))0x00410140)((char*)pl + 0x44, 0x5F);
        void* rs = *(void**)((char*)pl + 0x64);
        char* roots[2] = {(char*)cam::FirstPersonRoot(pl), rs ? *(char**)((char*)rs + 0x14) : nullptr};
        for (int r = 0; r < 2; ++r)
        {
            int hidden = 0, total = 0;
            std::string parts;
            std::function<void(char*, int)> walk = [&](char* o, int depth) {
                if (!o || depth > 60)
                    return;
                if (cam::AsNode(o))
                {
                    char** kids = *(char***)(o + 0xA0);
                    UInt16 count = *(UInt16*)(o + 0xA6);
                    for (UInt16 i = 0; kids && i < count; ++i)
                        walk(kids[i], depth + 1);
                    return;
                }
                if (!((void*(__thiscall*)(void*))(*(UInt32**)o)[6])(o))  // not geometry
                    return;
                void* skin = ((void*(__thiscall*)(void*))0x0043fad0)(o);
                char* dsk = skin ? (char*)((void*(__cdecl*)(void*, void*))0x00653270)((void*)0x011f49d8, skin) : nullptr;
                UInt32 n = dsk ? *(UInt32*)(dsk + 0x34) : 0;
                UInt8* e = dsk ? *(UInt8**)(dsk + 0x38) : nullptr;
                if (!e)
                    return;
                const char* nm = *(const char**)(o + 0x08);
                for (UInt32 i = 0; i < n; ++i)
                {
                    int part = *(UInt16*)(e + 4 * i + 2);
                    ++total;
                    if (part < 200 && !e[4 * i])
                    {
                        ++hidden;
                        parts += std::string(" ") + (nm ? nm : "?") + "/" + std::to_string(part);
                    }
                    if (restore && regrown(part))
                        e[4 * i] = 1;
                    else if (restore && part >= 200 && regrown(part - 200))
                        e[4 * i] = 0;
                }
                if (restore)
                {
                    UInt8 any = 0;
                    for (UInt32 i = 0; i < n; ++i)
                        any |= e[4 * i];
                    *(UInt32*)(dsk + 0x3C) = any;
                }
            };
            walk(roots[r], 0);
            modlab::Out("%s body: %d of %d sections hidden%s%s", r ? "third-person" : "first-person", hidden, total,
                        parts.c_str(), restore ? " (before; the lost limbs' sections shown now)" : "");
        }
        return 1;
    }
    if (t[1] == "info")
    {
        modlab::Out("NVCombat %s: shots %u, frame %u, fire spread GMST %s = %.4f; spread hook calls %u (player %u, last "
                    "actor %p, player %p), last asked %.4f", kVersionText, g_shotCount, g_frame,
                    FireSpreadScaleName() ? FireSpreadScaleName() : "?", FireSpreadScale(), g_spreadCalls.load(),
                    g_spreadPlayerCalls.load(), g_spreadLastActor, Player(), g_lastSpreadAsked);
        return 1;
    }
    return 0;
}

bool Value(void* a, const std::string& prop, float& v)
{
    if (shot::Value(a, prop, v) || cam::Value(a, prop, v) || melee::Value(a, prop, v) || tp::Value(a, prop, v) || jf::Value(a, prop, v) || arc::Value(a, prop, v))  // tp::Value, jf::Value, arc::Value
        return true;
    if (prop == "life" || prop == "speedmult" || prop == "legs" || prop == "headup" || prop == "driven" || prop == "fight")  // save_lab.py
    {
        if (!a)
            return false;
        void *mover = *(void**)((char*)a + 0x190), *root = hr::Root3D(a), *head = root ? cam::FindNode(root, "Bip01 Head") : nullptr;
        v = prop == "life" ? (float)hr::LifeState(a) : prop == "speedmult" ? mv::AV(a, 21)
            : prop == "legs" ? (mv::AV(a, 29) > 0.f) + (mv::AV(a, 30) > 0.f)
            : prop == "headup" ? (head ? *(float*)((char*)head + 0x94) - Pos(a)[2] : -1.f)
            : prop == "driven" ? (mover ? *((UInt8*)mover + 0x71) : -1.f) : (float)ai::g_fights.count(a);
    }
    else if (prop == "shots")
        v = (float)g_shotCount;
    else if (prop == "fov")
    {
        void* cam = SceneCamera();
        v = cam ? 2.f * atanf(Frustum(cam)[1]) * kRad2Deg : -1.f;
    }
    else if (prop == "pitch")
        v = Player() ? Rot(Player())[0] * kRad2Deg : 0.f;
    else if (prop == "sights")
        v = Player() && IronSights(Player()) ? 1.f : 0.f;
    else if (prop == "gamepad")
        v = *(UInt8*)0x011F35C8;
    else if (prop == "spread")
        v = g_lastSpreadAsked;
    else if (prop == "cone")
        v = g_lastSpreadUsed;
    else if (prop == "aimcone")
        v = g_aim.cone;
    else
        return false;
    return true;
}

void Init(NVSEConsoleInterface* console)
{
    modlab::Hooks h;
    h.testLog = "NVCombatTest.log";
    h.log = [](const char* line) { Log("%s", line); };
    h.verb = Verb;
    h.value = Value;
    modlab::Init(g_dir, (modlab::RunLineFn)console->RunScriptLine2, h);
}
}  // namespace nctest
#endif

// ---------------------------------------------------------------------------------------------------
// xNVSE messages

NVSEConsoleInterface* g_console = nullptr;
// A blank Pip-Boy (the creator, 10 Dec, on the play copy: the device rises with no screen). The game sets the Pip-Boy
// screen up while loading (FOPipboyManager 0x007f8ba0, a virtual, from the InterfaceManager +0x174); when the
// first-person skeleton is being rebuilt at that moment it finds no "pipboyscreen" node and still marks the manager set
// up (+0x28) with nothing to draw on (+0xD8 null), and opening the Pip-Boy never sets it up again. `nc hands` on the play copy
// read exactly that: set up 1, screen null, the node present. Once the node is there and the Pip-Boy is put away
// (InterfaceManager +0x4BC 0), the flag is cleared and the setup run again; checked twice a second. Found and fixed
// first in Lost Limbs (RepairPipboyScreen), where a lost left arm caused it.
void RepairPipboyScreen(void* p)
{
    static double next = 0;
    double now = NowMs();
    if (now < next)
        return;
    next = now + 500.0;
    char* im = *(char**)0x011d8a80;  // InterfaceManager
    char* pm = im ? *(char**)(im + 0x174) : nullptr;
    if (!pm || !*(UInt8*)(pm + 0x28) || *(void**)(pm + 0xD8) || *(int*)(im + 0x4BC) != 0)
        return;
    if (!*(UInt8*)0x011DB2D0)
        return;  // bUsePipboyMode 0 (the flat Pip-Boy): no device screen
    void* fp = cam::FirstPersonRoot(p);
    if (!fp || !cam::FindNode(fp, "pipboyscreen"))
        return;
    *(UInt8*)(pm + 0x28) = 0;
    ((void(__thiscall*)(void*))0x007f8ba0)(pm);
    Log("Pip-Boy screen set up again (the load left it blank): %s", *(void**)(pm + 0xD8) ? "done" : "still not found");
}

NVSEMessagingInterface* g_messaging = nullptr;
UInt32 g_handle = 0;

void OnMessage(NVSEMessage* msg)
{
    switch (msg->type)
    {
    case kMessage_DeferredInit:
        Log("fire spread GMST at 011CE034: %s = %.4f", FireSpreadScaleName() ? FireSpreadScaleName() : "?",
            FireSpreadScale());
        life::FindKnvse();
        life::g_anims = life::Animations();
        if ((!life::g_knvse || !life::g_anims) && (ai::g_on || claw::g_on))
        {
            ai::g_on = claw::g_on = false;
            Log("Fallout 4's behaviour and deathclaws stay off: they need kNVSE and the animations");
        }
        if (int bones = GetPrivateProfileIntA("General", "iFarBones", 2500, IniPath().c_str()); bones > 0)  // iBoneLODDistMult (0x011CCF88): arms of far people stand still by distance (0x008E5730)
            *(int*)(0x011ccf88 + 4) = bones;
        hk::Check(true);
        LoadAimTable();
        shot::ApplyHitscan(shot::SS.hitscan);
        // the tables and clips read here, at the main menu, not on first use: under Proton each first read held a
        // frame in the world (12 Dec, the play copy's watchdog: the gun-out stagger table on the first hit, 614 ms)
        {
            double t0 = WallMs();
            fpa::Load();
            fpa::LoadThrow();
            fpp::Load();
            dg::Load();
            dn::Load();
            claw::Load();
            blade::Load();
            stg::Load();
            xp::Load();
            if (!hr::g_warm)
                hr::Warm();
            Log("tables and clips read at the menu in %.0f ms", WallMs() - t0);
        }
        if (S.probe)
            ProbeOpen(S.probeFile);
#ifdef NC_TESTBUS
        if (S.testRun)
            modlab::Start(S.testFile, S.testBus);
#endif
        break;
    case kMessage_OnRefSet3D:
#ifdef NC_TESTBUS
        if (S.testRun && msg->data && msg->dataLen >= 4)
        {
            void* ref = ((void**)msg->data)[0];
            if (ref && (FormType(ref) == kFormType_Character || FormType(ref) == kFormType_Creature))
                modlab::SeeActor(FormID(ref));
        }
#endif
        break;
    case kMessage_PreLoadGame:
        life::Reset("load");
        break;
    case kMessage_NewGame:
        life::Reset("new game");
        break;
    case kMessage_ExitToMainMenu:
        life::Reset("main menu");
        break;
    case kMessage_MainGameLoop:
    {
        life::Tick();
        void* p = Player();
        bool inWorld = p && ParentCell(p);
        life::Notice(inWorld);
        if (inWorld && S.pipboyRepair)
            RepairPipboyScreen(p);
#ifdef NC_TESTBUS
        if (S.testRun)
            modlab::Frame(inWorld);
#endif
        if (inWorld)
        {
            AimFrame(p);
            ProbeFrame(p);
            shot::Frame();
            ai::Frame();
            claw::Frame();
            cam::Frame(p);
            melee::Frame(p);
            useit::Frame(p);
            pa::Frame(p);
            tp::Frame(p);  //
            jf::Frame(p);  // F4's landing kick
            arc::Frame(p);  // F4's grenade arc
            {
                void* camr = SceneCamera();
                xh::Frame(p, g_aimHeld && WeaponDrawnNC(p) && !IronSights(p), g_aim.ConeRadius(g_aimIn, g_aimSettings),
                          camr ? Frustum(camr)[1] : 0.f);
            }
        }
        break;
    }
    default:
        break;
    }
}
}  // namespace nc

using namespace nc;

extern "C" {
__declspec(dllexport) bool NVSEPlugin_Query(const NVSEInterface* nvse, PluginInfo* info)
{
    info->infoVersion = 1;
    info->name = "NVCombat";
    info->version = 10;  // 0.1.0
    return !nvse->isEditor && nvse->runtimeVersion == 0x040020D0;  // 1.4.0.525
}

__declspec(dllexport) bool NVSEPlugin_Load(const NVSEInterface* nvse)
{
    QueryPerformanceFrequency(&g_qpf);
    g_mainThread = GetCurrentThreadId();
    g_handle = nvse->GetPluginHandle();
    g_dir = nvse->GetRuntimeDirectory ? nvse->GetRuntimeDirectory() : "";
    LoadSettings();
    if (S.log)
        g_log = fopen((g_dir + "NVCombat.log").c_str(), "w");
    g_console = (NVSEConsoleInterface*)nvse->QueryInterface(kInterface_Console);
    g_messaging = (NVSEMessagingInterface*)nvse->QueryInterface(kInterface_Messaging);
    Log("NVCombat %s loaded (xNVSE %08X)", kVersionText, nvse->nvseVersion);
    if (!g_console || !g_messaging)
        return false;
    if (nvse->nvseVersion < 0x06030000)
    {
        Log("NOT LOADED: xNVSE 6.3 or newer is needed; this one may not tell the plugin about loads");
        return false;
    }
#ifdef NC_TESTBUS
    crashnote::Start(g_dir + "NVCombatCrash.log");
    g_blockSite = strtoul(IniStr("Test", "sBlockSite", "0").c_str(), nullptr, 16);
#endif
    g_messaging->RegisterListener(g_handle, "NVSE", OnMessage);
    bool a = HookCall(0x00523A11, 0x008b0dd0, (void*)&SpreadHook, &g_spreadNext);
    bool b = HookCall(0x005245bd, 0x009bca60, (void*)&LaunchHook, &g_launchNext);
    bool m = HookCall(0x00523A75, 0x00524b80, (void*)&MinSpreadHook, &g_minSpreadNext);
    HookCall(0x00524468, 0x00476b70, (void*)&RadiusHook, &g_radiusNext);
    HookCall(0x00524486, 0x00476b70, (void*)&AngleHook, &g_angleNext);
    bool za = HookCall(0x0094375e, 0x0095de30, (void*)&ZoomHookA, &g_zoomNextA);
    bool zb = HookCall(0x00944847, 0x0095de30, (void*)&ZoomHookB, &g_zoomNextB);
    // the harness's presses (nc hold, test builds) and the sprint key (P4)
    bool c = HookCall(0x0086F39E, 0x00A23010, (void*)&PollHook, &g_pollNext);
    Log("hooks: sights zoom %s/%s", za ? "ok" : "FAILED", zb ? "ok" : "FAILED");
    life::InstallResets();
    bool lfok = life::Install();
    Log("hooks: before a save %s", lfok ? "ok" : "FAILED");
    bool mvok = mv::Install();
    bool shok = shot::Install();
    bool camok = cam::Install();
    bool meok = melee::Install();
    Log("hooks: items used by hand %s", useit::Install() ? "ok" : "FAILED");
    Log("hooks: the player's melee damage %s", pa::Install() ? "ok" : "FAILED");
    Log("hooks: third person %s", tp::Install() ? "ok" : "FAILED");  //
    xh::Install();
    Log("hooks: knockback %s", kb::Install() ? "ok" : "FAILED");  // F4's hit push (hitreact.h, audit gap 2)
    Log("hooks: camera %s, melee %s", camok ? "ok" : "FAILED", meok ? "ok" : "FAILED");
    Log("hooks: shot to hit %s", shok ? "ok" : "FAILED");
    Log("hooks: player movement %s (%s)", mvok ? "ok" : "FAILED", mv::MS.enabled ? "on" : "off");
    Log("hooks: fire spread %s, min spread %s, projectile launch %s, input poll %s", a ? "ok" : "FAILED",
        m ? "ok" : "FAILED", b ? "ok" : "FAILED", c ? "ok" : "FAILED");
    ai::Install();
    cq::Install();
    claw::Install();
    blade::Install();
    hk::Check(false);
#ifdef NC_TESTBUS
    nctest::Init(g_console);
#endif
    return true;
}
}
