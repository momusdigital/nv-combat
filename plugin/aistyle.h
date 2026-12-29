// aistyle.h: which Fallout 4 combat style a New Vegas fighter gets (25 Dec 2026; v2/PLAN.md C11). Included in ai.h, main thread.
//
// The styles' numbers are Fallout 4's own (core/f4_styles.h, made by v2/tools/gen_styles.py from the player's Fallout4.esm). Which faction
// gets which is a choice (ENEMY_BEHAVIOUR.md 8, C1), not a port: both games' factions are different people. First match wins; no match is
// Fallout 4's default style. APPROX(ai-style)
#pragma once

const f4::CombatStyle* StyleNamed(const char* name)
{
    for (auto& s : f4::kStyles)
        if (!_stricmp(s.name, name))
            return &s.s;
    return nullptr;
}
const char* StyleName(const f4::CombatStyle* st)
{
    for (auto& s : f4::kStyles)
        if (&s.s == st)
            return s.name;
    return "?";
}
struct FactionStyle
{
    UInt32 faction;  // FalloutNV.esm
    const char* style;
};
const FactionStyle kFactionStyles[] = {
    {0x0013F8B7, "csSynthGen2Ranged"},  // NCR rangers: press harder, dodge more, crouch more
    {0x000E5439, "csSynthGen2Ranged"},  // Brotherhood paladins
    {0x000A46E7, "csGunnerRanged"},     // NCR
    {0x0013ABD8, "csGunnerRanged"},     // NCR troopers
    {0x0001D3FE, "csGunnerRanged"},     // Brotherhood of Steel
    {0x00030512, "csGunnerRanged"},
    {0x0001D3FD, "csGunnerRanged"},     // Enclave
    {0x000EE68A, "csGunnerRanged"},     // Caesar's Legion
    {0x000FED3F, "csGunnerRanged"},     // Boomers
    {0x000E6050, "csGunnerRanged"},     // Gun Runners
    {0x00118368, "csGunnerRanged"},     // Van Graffs
    {0x00021476, "csRaiderRanged"},     // raiders
    {0x000B87B3, "csRaiderRanged"},
    {0x000EF323, "csRaiderRanged"},     // Fiends
    {0x00101F42, "csRaiderRanged"},     // Powder Gangers
    {0x0008D395, "csRaiderRanged"},
    {0x00104C7E, "csRaiderRanged"},
    {0x00173507, "csRaiderRanged"},
    {0x00168992, "csRaiderRanged"},     // Jackals
    {0x0015F16E, "csRaiderRanged"},     // Vipers
    {0x000F7A4E, "csRaiderRanged"},     // Scorpions
    {0x000E78C5, "csRaiderRanged"},     // Great Khans
    {0x00110FE9, "csRaiderRanged"},
};
const FactionStyle kFactionMelee[] = {  // with a melee weapon or bare hands
    {0x000E5439, "csPowerArmorMelee"},         // Brotherhood paladins
    {0x000EE68A, "csRaider01AllOffenseMelee"},  // Caesar's Legion: they run at you
    {0x000EF323, "csRaider01AllOffenseMelee"},  // Fiends
    {0x00021476, "csRaider01Melee"},            // raiders
    {0x000B87B3, "csRaider01Melee"},
    {0x00101F42, "csRaider01Melee"},            // Powder Gangers
    {0x0008D395, "csRaider01Melee"},
    {0x00104C7E, "csRaider01Melee"},
    {0x00173507, "csRaider01Melee"},
    {0x00168992, "csRaider01Melee"},            // Jackals
    {0x0015F16E, "csRaider01Melee"},            // Vipers
    {0x000F7A4E, "csRaider01Melee"},            // Scorpions
    {0x000E78C5, "csRaider01Melee"},            // Great Khans
    {0x00110FE9, "csRaider01Melee"},
};
const f4::CombatStyle* g_styleForced = nullptr;  // nc ai style NAME (tests)
template <int N> const f4::CombatStyle* StyleBy(void* a, const FactionStyle (&list)[N])
{
    void* base = At<void*>(a, 0x20);
    for (const FactionStyle& f : list)
        if (void* faction = base ? LookupForm(f.faction) : nullptr; faction && FormType(faction) == 0x08 &&
                ((int(__thiscall*)(void*, void*, UInt32))0x0047d680)((char*)base + 0x30, faction, 0) >= 0)  // GetFactionRank
            return StyleNamed(f.style);
    return &f4::kStyles[0].s;
}
const f4::CombatStyle* StyleOf(void* a) { return StyleBy(a, kFactionStyles); }
const f4::CombatStyle* MeleeStyleOf(void* a) { return StyleBy(a, kFactionMelee); }
float ParryMult(const f4::CombatStyle* st)  // CSME's ninth, after he has been hit (TESCombatStyle +0x70)
{
    for (auto& s : f4::kStyles)
        if (&s.s == st)
            return s.parry;
    return 1.f;
}
