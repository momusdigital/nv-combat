// P6 crosshair (plan item 3): Fallout 4's, four bars whose inner ends sit on the cone of fire's edge on screen.
// F4 measured on f4c (10 Dec, 1280x720, assault rifle): inner ends 64.5 px from the centre standing (cone radius 4 deg)
// and 96.5 running (6 deg): tan(radius) / tan(70 deg / 2) x 640 = 64.0 and 96.1, so the bars mark the cone's edge at
// the world FOV. Bars 17.8 px long and 1.5 thick at 720 lines (HUDMenu.swf), in the HUD's colour; none in sights.
// New Vegas's HUD has one reticle image (ReticleCenter, glow_crosshair.dds) and never sizes it, so the bars are new
// tiles: NVCombatCrosshair.xml, injected into HUDMainMenu with JIP LN's InjectUIXML (no JIP: New Vegas's reticle
// stays). The bars replace the reticle while a mapped weapon is drawn; elsewhere New Vegas's reticle is back.
// Hooks: none (the core's frame).
#pragma once

extern NVSEConsoleInterface* g_console;  // the core's

namespace xh
{
struct Settings
{
    bool enabled = true;
    float length = 17.8f / 720.f, thick = 1.5f / 720.f;  // of the screen's height: F4's HUDMenu.swf, CrosshairTicks_mc (6 x 6 at 2.9667 by 0.25)
};
Settings XS;

// Tile traits (Tile::GetFloat 0x00a011b0, Tile::SetFloat 0x00a012d0)
enum : UInt32
{
    kX = 0xFA1, kY = 0xFA2, kHeight = 0xFB0, kWidth = 0xFB1, kAlpha = 0xFA9,  // alpha: found in the lab (nc xhair scan, 10 Dec)
    kUser5 = 0x1009, kUser6 = 0x100A,
};
inline float TGet(void* t, UInt32 id) { return ((float(__thiscall*)(void*, UInt32))0x00a011b0)(t, id); }
inline void TSet(void* t, UInt32 id, float v) { ((void(__thiscall*)(void*, UInt32, float, bool))0x00a012d0)(t, id, v, true); }
inline void* MenuTile(UInt32 id)
{
    void** tiles = *(void***)0x011F350C;  // the menus' root tiles, by id - 1001
    return tiles ? tiles[id - 1001] : nullptr;
}
inline const char* TileName(void* t) { const char* s = *(const char**)((char*)t + 0x20); return s ? s : ""; }
void* Child(void* t, const char* name)
{
    if (!t)
        return nullptr;
    int n = 0;
    for (void** e = *(void***)((char*)t + 0x04); e && n < 400; e = (void**)e[0], ++n)  // {next, prev, tile}
        if (e[2] && !strcmp(TileName(e[2]), name))
            return e[2];
    return nullptr;
}

void* g_root = nullptr;
void* g_bar[4] = {};
int g_injects = 0;
bool g_shown = false, g_reticleHidden = false;
float g_reticleAlpha = 255.f;
float g_lastGap = 0.f;

void LoadSettings() { XS.enabled = IniBool("Crosshair", "bEnabled", true); }
bool Install()
{
    LoadSettings();
    return true;
}

// New Vegas's reticle image (ReticleCenter / reticle_center, glow_crosshair.dds): hidden while the bars show, put back
// with the alpha it had. Hidden again every frame: the HUD may set it.
void ShowReticle(void* hud, bool show)
{
    void* img = Child(Child(hud, "ReticleCenter"), "reticle_center");
    if (!img)
        return;
    if (!show)
    {
        if (!g_reticleHidden)
            g_reticleAlpha = TGet(img, kAlpha);
        if (TGet(img, kAlpha) != 0.f)
            TSet(img, kAlpha, 0.f);
        g_reticleHidden = true;
    }
    else if (g_reticleHidden)
    {
        TSet(img, kAlpha, g_reticleAlpha > 0.f ? g_reticleAlpha : 255.f);
        g_reticleHidden = false;
    }
}

bool Find(void* hud)
{
    g_root = Child(hud, "NVCombatCrosshair");
    static const char* names[4] = {"l", "r", "t", "b"};
    for (int i = 0; i < 4; ++i)
        g_bar[i] = Child(g_root, names[i]);
    return g_root && g_bar[0] && g_bar[1] && g_bar[2] && g_bar[3];
}

// once a frame, main thread, in the world. radiusRad: the cone's radius now; want: a mapped weapon drawn, not in sights
void Frame(void* /*player*/, bool want, float radiusRad, float tanHalfFov)
{
    void* hud = MenuTile(1004);
    if (!hud)
        return;
    if (!g_root || Child(hud, "NVCombatCrosshair") != g_root)
    {
        g_root = nullptr;
        if (!XS.enabled || !Find(hud))
        {
            if (XS.enabled && g_injects < 3 && g_console)
            {
                std::string line = "InjectUIXML \"HUDMainMenu\" \"Data\\NVSE\\Plugins\\NVCombatCrosshair.xml\"";
                g_console->RunScriptLine2(line.c_str(), nullptr, true);
                if (Find(hud))
                    Log("crosshair: injected (%s)", line.c_str());
                else if (++g_injects == 3)  // failures: a HUD rebuilt gets a new one each time
                    Log("crosshair: InjectUIXML failed 3 times (is JIP LN installed?): New Vegas's reticle stays");
            }
            if (!g_root)
                return;
            g_shown = false;  // new bars, not lit yet
        }
    }
    bool show = XS.enabled && want && tanHalfFov > 0.f;
    if (show != g_shown)
    {
        for (void* b : g_bar)
            TSet(b, kAlpha, show ? 255.f : 0.f);
        ShowReticle(hud, !show);
        g_shown = show;
    }
    if (!show)
        return;
    ShowReticle(hud, false);
    float W = TGet(g_root, kUser5), H = TGet(g_root, kUser6);
    float cx = W * 0.5f, cy = H * 0.5f;
    float gap = tanf(radiusRad) / tanHalfFov * cx;  // the cone's edge, in the menu's units
    float len = XS.length * H, th = XS.thick * H;
    g_lastGap = gap;
    float xywh[4][4] = {
        {cx - gap - len, cy - th * 0.5f, len, th},  // left
        {cx + gap, cy - th * 0.5f, len, th},        // right
        {cx - th * 0.5f, cy - gap - len, th, len},  // top
        {cx - th * 0.5f, cy + gap, th, len},        // bottom
    };
    for (int i = 0; i < 4; ++i)
    {
        TSet(g_bar[i], kX, xywh[i][0]);
        TSet(g_bar[i], kY, xywh[i][1]);
        TSet(g_bar[i], kWidth, xywh[i][2]);
        TSet(g_bar[i], kHeight, xywh[i][3]);
    }
}

#ifdef NC_TESTBUS
int Verb(const std::vector<std::string>& t)
{
    if (t[1] != "xhair")
        return 0;
    if (t.size() >= 3 && t[2] == "scan")
    {
        // which trait ids hold VALUE on bar "b" (give it a known alpha in the XML to find the alpha trait)
        float want = t.size() >= 4 ? (float)atof(t[3].c_str()) : 77.f;
        std::string hits;
        for (UInt32 id = 0xFA0; id < 0x1020; ++id)
            if (g_bar[3] && TGet(g_bar[3], id) == want)
            {
                char b[16];
                sprintf(b, " %X", id);
                hits += b;
            }
        modlab::Out("crosshair scan %.1f:%s", want, hits.c_str());
        return 1;
    }
    if (t.size() >= 3)
        XS.enabled = t[2] == "on";
    float W = g_root ? TGet(g_root, kUser5) : 0.f, H = g_root ? TGet(g_root, kUser6) : 0.f;
    modlab::Out("crosshair %s: tiles %s, injects %d, shown %d, screen %.0fx%.0f units, gap %.2f units, reticle hidden %d",
                XS.enabled ? "on" : "off", g_root ? "found" : "none", g_injects, g_shown, W, H, g_lastGap,
                g_reticleHidden);
    return 1;
}
#endif
}  // namespace xh
