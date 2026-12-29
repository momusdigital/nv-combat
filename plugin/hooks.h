// hooks.h: every place the plugin hooks, and which feature needs which (24 Dec 2026; v2/review/FAULTS.md F15, F16). A feature
// runs only if all its sites were taken: half a feature is worse than none (a shot fired on the press whose later copy isn't
// skipped fires twice). Checked when the plugin loads and once more at the main menu, when every other plugin has hooked too.
// Included last (it names every feature's switch). HookCall and HookVtable (nvcombat.cpp, movement.h) write g_sites.
#pragma once

namespace hk
{
struct Feature
{
    const char* name;
    bool* on;
    std::vector<UInt32> sites;
};
std::vector<Feature>& Features()
{
    static std::vector<Feature> f = {
        {"cone of fire", &S.aimModel, {0x00523A11, 0x00523A75}},
        {"pellets", &S.pellets, {0x00523A75, 0x00524468, 0x00524486, 0x005245bd}},
        {"straight shots", &S.straightShots, {0x005245bd}},
        {"sights", &S.sights, {0x0094375e, 0x00944847}},
        {"third person camera", &tp::TPS.enabled, {0x0094375e, 0x00944847, 0x0094b7d2, 0x0094bbc9}},
        {"player movement", &mv::MS.enabled, {0x0108AC8C}},
        {"sprint", &mv::MS.sprint, {0x0108AC8C, 0x0086F39E}},
        {"jump", &mv::MS.jump, {0x0093069f, 0x0108AC8C}},
        {"first-person camera spring", &mv::MS.spring, {0x0094bdc2, 0x0094bdd5}},
        {"kill force", &shot::SS.killForce, {0x0089c258, 0x008ae461}},
        {"death animations", &shot::SS.deathAnims, {0x008987e4, 0x0087c334, 0x0089c258}},
        {"the dying off the HUD", &da::g_hud, {0x0096c697, 0x0096c6bf, 0x008c8793, 0x008c87bb, 0x0070388b, 0x0093edba}},
        {"knockdowns by explosions", &xp::g_knock, {0x009b0820}},
        {"both legs crippled", &dn::g_on, {0x01086E18, 0x01086CBC, 0x010878A8}},
        {"hit twist", &tw::g_on, {0x00493b81}},
        {"enemies' aim", &ap::g_on, {0x01087C8C, 0x00493b81}},
        {"dodges", &dg::g_on, {0x009d424b, 0x009d470b, 0x01086CBC}},
        {"enemy speeds", &es::g_on, {0x00896544, 0x00896bfd, 0x00896c6e, 0x00896f8a, 0x009e29a9, 0x009e495a, 0x008a0bcd,
                                           0x008a0c05, 0x00896c0d, 0x00896f7a, 0x009e2999, 0x009e494a, 0x008a0b88, 0x008a0bf8}},
        {"hit reactions", &shot::SS.hitReactions, {0x0087c4da, 0x0089a738, 0x008b91e1, 0x009b0503, 0x009c1e96, 0x009cbde8}},
        {"fire on press", &shot::SS.fireOnPress, {0x0089390e, 0x008ba7bf, 0x00949cf1, 0x008bade9, 0x0095de16}},
        {"knockback", &kb::g_on, {0x01086CBC, 0x010872FC}},
        {"quick throw", &melee::MES.quickThrow, {0x0088cb71, 0x0088dac2, 0x0086F39E}},
        {"items used by hand", &useit::g_on, {0x0070207f, 0x00780f2c, 0x007db513}},
        {"the player's melee damage", &pa::g_damage, {0x009b5575}},
        {"no foot placement on the floor", &fi::g_on, {0x008bd342}},
        {"the player's legs at the player's speed", &pa::g_stride, {0x0095098d, 0x009e9f16, 0x009e9f2f}},
        {"bash damage", &melee::MES.f4BashDamage, {0x009b532b}},
        {"Fallout 4's behaviour", &ai::g_on, {0x0097DFA0, 0x0097E06B}},
        {"Fallout 4's deathclaws, turning", &claw::g_turn, {0x01087400}},
        {"Fallout 4's deathclaws, fighting", &claw::g_fight, {0x0097DFA0, 0x0097E06B, 0x008991E2, 0x0089C2E0}},
        {"Fallout 4's behaviour, melee", &blade::g_on, {0x0097DFA0, 0x0097E06B, 0x008991E2}},
        {"player staggers", &cam::CS.staggers, {0x0108AD74}},
        {"hit shake", &cam::CS.hitShake, {0x0108AD74, 0x0094BCDC}},
        {"first-person clips", &cam::CS.enabled, {0x0094BE00}},
        {"explosion shake", &cam::CS.explosionShake, {0x009AD2F6, 0x0094BCDC}},
    };
    return f;
}

bool Ours(UInt32 target)
{
    HMODULE a = nullptr, b = nullptr;
    const DWORD fl = GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT;
    return GetModuleHandleExA(fl, (LPCSTR)target, &a) && GetModuleHandleExA(fl, (LPCSTR)&Features, &b) && a == b;
}

// late: at the main menu. A site that now leads into another plugin was hooked after us: fine if it calls what it found, which can't
// be told from outside, so it is written to the log. Only fire on press breaks the game if it isn't: the two
// sites that skip the animation's own shot and round. Gone from under us: off.
void Check(bool late)
{
    unsigned off = 0, wrapped = 0;
    for (Feature& f : Features())
    {
        std::string bad;
        for (UInt32 s : f.sites)
        {
            auto it = g_sites.find(s);
            char b[96];
            if (it == g_sites.end() || !it->second)
            {
                snprintf(b, sizeof b, " %08X", s);
                bad += b;
                continue;
            }
            if (!late)
                continue;
            bool call = s < 0x01000000;
            UInt32 to = call ? s + 5 + *(SInt32*)(s + 1) : *(UInt32*)s;
            if ((call && *(UInt8*)s != 0xE8) || !Ours(to))
            {
                ++wrapped;
                Log("note: %s: %08X was hooked again after us by %s", f.name, s, ModuleOf(to).c_str());
                if (f.on == &shot::SS.fireOnPress && (s == 0x008bade9 || s == 0x0095de16))
                {
                    snprintf(b, sizeof b, " %08X", s);
                    bad += b;
                }
            }
        }
        if (!bad.empty() && *f.on)
        {
            *f.on = false;
            ++off;
            Log("OFF: %s: hook not in place at%s", f.name, bad.c_str());
        }
    }
    Log("hooks: %u sites, %u features, %u turned off%s", (unsigned)g_sites.size(), (unsigned)Features().size(), off,
        late ? (wrapped ? ", some hooked again by others" : ", none hooked again by others") : "");
}
}  // namespace hk
