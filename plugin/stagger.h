// stagger.h: each New Vegas weapon's Fallout 4 counterpart's numbers (10 Dec 2026): its stagger,
// for camera.h's port of CombatFormulas::CalcStagger, and a gun's bash damage, for melee.h's bash. Included by
// nvcombat.cpp before camera.h; camera.h's DamageHook asks AttackerStagger for the magnitude it passes to CalcStagger.
// The table: plugin/NVCombatStagger.tsv (weapons/make_stagger.py), next to the INI.
//
// Hook sites taken: none. Game functions called: none of its own (the weapon in hand is the core's
// EquippedWeaponEntry; table keys resolve through the core's ResolveTableKey).
//
// Fallout 4 (1.10.163, decompiled): HitData::CalculateStagger (0x140fbf8f0) calls CombatFormulas::CalcAttackStagger
// (0x140660010) with the aggressor, the target and the weapon (a bashing aggressor's shield instead, when it has one):
//   magnitude = the weapon's stagger (WeaponInstanceData +0x108, else TESObjectWEAP +0x2a0: the WEAP record's DNAM
//               uint32 at +124) + the aggressor's current attack data's (BGSAttackData +0x34)
// and passes it to CombatFormulas::CalcStagger (0x140660220; camera.h: + attacker level - target level, clamped 0-4).
// No object mod in Fallout4.esm changes a weapon's stagger (property 82, esStaggerValue, is used by none), so the
// record's value is the instance's. An aggressor with no weapon fights with its unarmed weapon, else F4's default one
// (HitData::InitializeHitData 0x140fbe300; UnarmedDefault 000001F4, stagger 1).
//
// Here: each New Vegas weapon takes the stagger of its Fallout 4 counterpart (a gun its aim class's F4 gun, everything
// else by data/stagger_rules.tsv); nothing in hand, or a weapon not in the table, takes 1 (UnarmedDefault's).
// The attack data's part: HumanRace's power attacks have 1, every other attack 0 (RACE ATKD +40; a bash too, so a gun's bash
// staggers by the gun's own number). A blocked hit staggers only when it is more than the blocker's weapon's + 2
// (Blocked below). New Vegas's creatures fight with no weapon: Beast below.
#pragma once

namespace stg
{
std::map<UInt32, int> g_table;  // weapon form id -> F4 stagger
std::map<UInt32, float> g_bash; // gun form id -> its F4 counterpart's bash damage (melee.h)
std::map<UInt32, int> g_deathList;  // weapon form id -> 1 F4's minigun list, 2 its power fist list (shot.h KillDeathAnim)
bool g_loaded = false;
int g_rows = 0, g_skipped = 0;
bool g_on = true;               // test builds: nc stagger off puts the stand-in back (every weapon: the fallback, 1)
int g_lastMagnitude = -1;       // the last AttackerStagger answer (test builds)
void* g_hit = nullptr;          // the hit Actor::HitMe is handling (shot.h)
std::set<UInt32> g_bats;        // the two-hand melee weapons F4 holds as a bat (keyword Anims2hmWeapon); the rest as sledges
UInt32 g_lastWeapon = 0;
// F4 (1.10.163): HitData::CalculateStagger returns none when hit flag 14 is set, and a gun's hit has it. On f4c
// (11 Dec, f4/probes_pstagger.txt): a raider's 52 hits on the player and the player's 21 hits on a raider each entered
// CalculateStagger and never reached CalcAttackStagger; the only Actor::Stagger calls were the player's hits'
// magnitude-0 flinches (as the 103 of the per-weapon takes: 10mm, rifle, minigun). So a gun's hit staggers no one in
// F4. Explosions do stagger: a missile on a raider (f4c, 11 Dec) went HitData::InitializeExplosionData ->
// CalcStagger (the missile explosion's own stagger, 1; run b). The magnitude-4 Actor::Stagger seen with it from
// DoHitMe+0x12c5 is the cripple stagger (a limb broken by the hit; run d, 12 Dec): explosion.h. g_lastGun: AttackerStagger's weapon is a gun
// that fires bullets or beams (New Vegas types 3-8; launchers, 9, hit by their explosion and keep their stagger);
// the callers then take magnitude 0. For a New Vegas explosion in plugin/NVCombatExplosions.tsv, explosion.h replaces
// this with the F4 explosion's own stagger (EXPL DATA +60: frag, mines, missile 1; Fat Man, plasma 2) + the levels;
// other explosions keep the launcher's or grenade's F4 stagger here: APPROX(f4-explosion-stagger).
// `[Shot] bGunStaggers=1` puts back the staggers by magnitude for guns (not F4's).
bool g_lastGun = false;
bool g_gunStaggers = false;

// loaded on first use, after the game's data is in (the table's keys resolve against the loaded files); the file is
// read again while some rows failed to resolve (a load order not settled yet)
void Load()
{
    if (g_loaded)
        return;
    g_loaded = true;
    g_gunStaggers = IniBool("Shot", "bGunStaggers", false);
    std::string path = g_dir + "Data\\NVSE\\Plugins\\NVCombatStagger.tsv";
    FILE* f = fopen(path.c_str(), "r");
    if (!f)
    {
        Log("stagger: no table at %s; every weapon takes 1", path.c_str());
        return;
    }
    char line[512];
    g_rows = g_skipped = 0;
    while (fgets(line, sizeof line, f))
    {
        if (line[0] == '#' || line[0] == 'n')
            continue;
        char* t1 = strchr(line, '\t');
        if (!t1)
            continue;
        UInt32 id = ResolveTableKey(std::string(line, t1));
        if (!id)
        {
            ++g_skipped;
            continue;
        }
        g_table[id] = atoi(t1 + 1);
        char* t2 = strchr(t1 + 1, '\t');
        if (t2 && atof(t2 + 1) >= 0.f)
            g_bash[id] = (float)atof(t2 + 1);
        if (strstr(line, "\tBaseballBat\t"))
            g_bats.insert(id);
        char* t3 = t2 ? strchr(t2 + 1, '\t') : nullptr;
        if (t3 && t3[1] != '-')
            g_deathList[id] = t3[1] == 'm' ? 1 : t3[1] == 'p' ? 2 : 0;
        ++g_rows;
    }
    fclose(f);
    Log("stagger: %d weapons from %s (%d not loaded)", g_rows, path.c_str(), g_skipped);
}

// The person's grip in F4's folders (HumanRaceSubGraphData, by weapon keyword), as anim/build_all.py and enemy_set.py name them.
// New Vegas's gun types are its own ways of holding, which the enemies' clips follow: rifles (5, 7) straight, automatics (6) F4's
// pistol-gripped shared set. drawn: false for a weapon still away, whatever it is
const char* Grip(void* a, bool drawn = true)
{
    if (!drawn)
        return "MT";
    Load();
    void* e = a ? EquippedWeaponEntry(a) : nullptr;
    void* w = e ? *(void**)((char*)e + 8) : nullptr;
    switch (w ? *((UInt8*)w + 0xF4) : 0)
    {
    case 0: return "H2H";
    case 1: return "1HM";
    case 2: return g_bats.count(*(UInt32*)((char*)w + 0x0C)) ? "2HM" : "2HMWide";
    case 3: case 4: return "Pistol";
    case 5: case 7: return "GripRifleStraight";
    case 8: return "GripHeavy";
    case 9: return "GripShoulderFired";
    }
    return "root";
}

bool Melee(void* a)  // a melee weapon in hand, or none
{
    void* e = a ? EquippedWeaponEntry(a) : nullptr;
    void* w = e ? *(void**)((char*)e + 8) : nullptr;
    return !w || *((UInt8*)w + 0xF4) <= 2;
}

// a blow (no projectile, no explosion): a melee weapon, bare hands, a gun's butt
bool Blow(void* hit) { return hit && !*(void**)((char*)hit + 0x08); }

// the attacker is in a power attack: the group its attack plays, read as Actor::HitMe reads it (0x0089a760)
bool PowerAttack(void* a)
{
    void* proc = *(void**)((char*)a + 0x68);
    void* seq = proc ? ((void*(__thiscall*)(void*))(*(UInt32**)proc)[0x3E8 / 4])(proc) : nullptr;
    void* group = seq ? ((void*(__thiscall*)(void*))0x0048f7f0)(seq) : nullptr;
    int g = group ? ((int(__thiscall*)(void*))0x005f2420)(group) : 0;
    return (g >= 0x5C && g <= 0x65) || g == 0xA8;
}

// HitData::CalculateStagger's last part (0x140fbf8f0): a blocked hit staggers only above the blocker's weapon's own stagger +
// iStaggerBlockOffset 2; the player's blow on someone blocking and fighting the player always moves them, by 1
int Blocked(int mag, void* attacker, void* target, void* hit)
{
    if (!Blow(hit) || !(*(UInt32*)((char*)hit + 0x58) & 1))
        return mag;
    void* e = EquippedWeaponEntry(target);
    void* w = e ? *(void**)((char*)e + 8) : nullptr;
    auto it = w ? g_table.find(*(UInt32*)((char*)w + 0x0C)) : g_table.end();
    int resist = it != g_table.end() ? it->second : 1;
    if (mag > 0 && resist + 2 >= mag)
        mag = 0;
    if (mag == 0 && attacker == Player() && ((void*(__thiscall*)(void*))(*(UInt32**)target)[0x428 / 4])(target))
    {
        void* foe = ((void*(__thiscall*)(void*))(*(UInt32**)target)[0x42C / 4])(target);
        mag = foe == attacker ? 1 : 0;
    }
    return mag;
}

// A creature's kind (TESCreature +0x12C: 0 animal ... 5 feral ghoul, 6 robot, 7 giant), or -1. Fallout 4's races (Fallout4.esm RACE UNWP
// and ATKD +40): every creature's unarmed weapon staggers by 1, a feral ghoul's by 0, a behemoth's by 2; their power attacks add 1 (the
// deathclaw's leap, horn ram and charge among them), a behemoth's none.
int Beast(void* a)
{
    void* b = a ? *(void**)((char*)a + 0x20) : nullptr;
    return b && *((UInt8*)b + 4) == 0x2B ? *((UInt8*)b + 0x12C) : -1;
}

// CalcAttackStagger's magnitude for this attacker: its weapon's F4 stagger + the attack's. hit: a blow is never a gun's shot
int AttackerStagger(void* attacker, int fallback, void* hit = nullptr)
{
    Load();
    void* e = attacker ? EquippedWeaponEntry(attacker) : nullptr;
    void* w = e ? *(void**)((char*)e + 8) : nullptr;
    g_lastWeapon = w ? *(UInt32*)((char*)w + 0x0C) : 0;
    int type = w ? *((UInt8*)w + 0xF4) : -1;  // TESObjectWEAP's type (melee.h WeaponType)
    g_lastGun = !g_gunStaggers && type >= 3 && type <= 8 && !Blow(hit);
    auto it = w && g_on ? g_table.find(g_lastWeapon) : g_table.end();
    int beast = Beast(attacker);
    g_lastMagnitude = it != g_table.end() ? it->second : !w && beast >= 0 && Blow(hit) ? (beast == 5 ? 0 : beast == 7 ? 2 : 1) : fallback;
    if (Blow(hit) && beast != 7 && PowerAttack(attacker))
        ++g_lastMagnitude;
    return g_lastMagnitude;
}

// the F4 counterpart's bash damage of this gun (weapons/f4_weapons.py bash: its "Damage - Secondary" with its object
// template's mods); -1 for a weapon with none (not a gun)
float BashDamage(void* weap)
{
    Load();
    if (!weap)
        return -1.f;
    auto it = g_bash.find(*(UInt32*)((char*)weap + 0x0C));
    return it != g_bash.end() ? it->second : -1.f;
}

#ifdef NC_TESTBUS
// test bus: "nc stagger [on|off|SEL]": the switch (off: every weapon takes the fallback, the old stand-in), the table,
// and the magnitude an actor gets (default: the last attacker asked)
int Verb(const std::vector<std::string>& t)
{
    if (t[1] != "stagger")
        return 0;
    Load();
    if (t.size() >= 3 && (t[2] == "on" || t[2] == "off"))
        g_on = t[2] == "on";
    else if (t.size() >= 3)
    {
        void* a = modlab::Target(t[2]);
        int m = a ? AttackerStagger(a, 1) : -1;
        modlab::Out("stagger %s: weapon %08X -> %d (table %d rows, %d not loaded)", t[2].c_str(), g_lastWeapon, m,
                    g_rows, g_skipped);
        return 1;
    }
    modlab::Out("stagger %s: table %d rows (%d not loaded); last: weapon %08X -> %d", g_on ? "on" : "off", g_rows, g_skipped,
                g_lastWeapon,
                g_lastMagnitude);
    return 1;
}
#endif
}  // namespace stg
