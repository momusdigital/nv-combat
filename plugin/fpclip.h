// fpclip.h (test builds): the first-person meshes as they were drawn, frame by frame, to find what the near plane cuts and which open ends
// of the arms show (v2/proof/fpclip_lab.py). "nc fpclip on FILE" | "nc fpclip off" | "nc fpclip mark NAME".
// Written at the input poll, after the last frame's draw and before this frame's update. Records, little-endian:
//   'M' id, name, path, vertices, triangles, bones (name, skin to bone, vertex weights)      once for each mesh seen
//   'K' ms, name                                                                              a mark
//   'F' ms, Camera1st (rotate 9, place 3), scene camera (12), half-tangents, action, meshes (id, world 13, bones' world 13 each)
#pragma once
#ifdef NC_TESTBUS
#include <unordered_map>
#include <map>
#include <string>
#include <vector>
namespace fpclip {
FILE* g_f = nullptr;
std::map<std::pair<void*, void*>, UInt32> g_ids;  // by object and its geometry data
UInt32 g_frames = 0;

template <class T> void W(const T& v) { fwrite(&v, sizeof v, 1, g_f); }
void WStr(const std::string& s) { W((UInt16)s.size()); fwrite(s.data(), 1, s.size(), g_f); }
inline std::string Name(void* o) { const char* n = o ? *(const char**)((char*)o + 8) : nullptr; return n ? n : "?"; }
inline void* Skin(char* g) { return *(void**)(g + 0xBC); }
inline void WWorld(void* o) { fwrite((char*)o + 0x68, 4, 13, g_f); }  // rotate, translate, scale

UInt32 Define(char* g, char* data, const std::string& path)
{
    auto key = std::make_pair((void*)g, (void*)data);
    auto it = g_ids.find(key);
    if (it != g_ids.end())
        return it->second;
    UInt32 id = (UInt32)g_ids.size();
    g_ids[key] = id;
    UInt16 nv = *(UInt16*)(data + 8);
    float* v = *(float**)(data + 0x20);
    std::vector<UInt16> tri;
    void* rtti = ((void*(__thiscall*)(void*))(*(UInt32**)data)[2])(data);
    std::string kind = rtti ? *(const char**)rtti : "?";
    if (kind == "NiTriShapeData")
    {
        UInt32 n = *(UInt32*)(data + 0x44);
        UInt16* t = *(UInt16**)(data + 0x48);
        if (t)
            tri.assign(t, t + n);
    }
    else if (kind == "NiTriStripsData")
    {
        UInt16 ns = *(UInt16*)(data + 0x44);
        UInt16 *len = *(UInt16**)(data + 0x48), *l = *(UInt16**)(data + 0x4C);
        for (UInt16 s = 0; len && l && s < ns; l += len[s], ++s)
            for (int i = 0; i + 2 < len[s]; ++i)
                if (l[i] != l[i + 1] && l[i + 1] != l[i + 2] && l[i] != l[i + 2])
                {
                    tri.push_back(l[i]);
                    tri.push_back(l[i + 1 + (i & 1)]);
                    tri.push_back(l[i + 2 - (i & 1)]);
                }
    }
    fputc('M', g_f);
    W(id);
    WStr(Name(g));
    WStr(path + " [" + kind + "]");
    W((UInt16)(v ? nv : 0));
    if (v)
        fwrite(v, 12, nv, g_f);
    W((UInt32)(tri.size() / 3));
    fwrite(tri.data(), 2, tri.size() / 3 * 3, g_f);
    char* sk = (char*)Skin(g);
    char* sd = sk ? *(char**)(sk + 8) : nullptr;
    UInt32 nb = sd ? *(UInt32*)(sd + 0x44) : 0;
    char* bd = sd ? *(char**)(sd + 0x40) : nullptr;
    void** bones = sk ? *(void***)(sk + 0x14) : nullptr;
    if (!bd || !bones || nb > 300)
        nb = 0;
    W(nb);
    for (UInt32 i = 0; i < nb; ++i)
    {
        char* b = bd + 0x4C * i;
        WStr(Name(bones[i]));
        fwrite(b, 4, 13, g_f);
        char* w = *(char**)(b + 0x44);
        UInt16 nw = w ? *(UInt16*)(b + 0x48) : 0;
        W(nw);
        if (nw)
            fwrite(w, 8, nw, g_f);
    }
    return id;
}

// What the renderer drew with, taken at the draw: every call of 0x00E6FE30 (builds a skin's bone matrices once a frame: +0x18 the frame) is
// hooked, and the matrices are copied for the first-person skins. The bones at the input poll or the next step are not it (26 Dec: they
// said the arms were behind the eye while the film showed them).
struct Drawn
{
    std::vector<float> pal;
    float o[3];
    int calls = 0;
};
std::unordered_map<void*, Drawn> g_drawn;
std::string g_order;  // a few frames: L our camera step, P the input poll, a..f a skin drawn from that call site (A..F: built there and then)
void* g_orderSkin = nullptr;
bool g_hooked = false;
UInt32 g_next[6] = {};
void Order(char c)
{
    if (g_order.size() < 90)
        g_order += c;
}
template <int N> void __fastcall SkinHook(void* self, void*, char* sk, void* parent, int transpose, UInt32 rows, int skip)
{
    auto d = g_drawn.find(sk);
    UInt32 was = *(UInt32*)(sk + 0x18);
    ((void(__thiscall*)(void*, void*, void*, int, UInt32, int))g_next[N])(self, sk, parent, transpose, rows, skip);
    if (d == g_drawn.end())
        return;
    if (sk == g_orderSkin)
        Order((was != *(UInt32*)(sk + 0x18) ? 'A' : 'a') + N);
    float* pal = *(float**)(sk + 0x28);
    UInt32 nb = *(UInt32*)(sk + 0x1C);
    if (rows != 3 || !pal || nb > 300)
        return;
    ++d->second.calls;
    d->second.pal.assign(pal, pal + 12 * nb);
    memcpy(d->second.o, (void*)0x011f474c, 12);
}
bool HookDraws()
{
    static const UInt32 at[6] = {0x00B7A307, 0x00BBD04C, 0x00BC8F43, 0x00BCB496, 0x00E807F7, 0x00E8D286};
    void* h[6] = {(void*)&SkinHook<0>, (void*)&SkinHook<1>, (void*)&SkinHook<2>, (void*)&SkinHook<3>, (void*)&SkinHook<4>, (void*)&SkinHook<5>};
    bool ok = true;
    for (int i = 0; i < 6; ++i)
        ok = HookCall(at[i], 0x00E6FE30, h[i], &g_next[i]) && ok;
    return ok;
}
// A frame of the recording: at the input poll the camera, the gun and the bones as our step left them, then the draw's matrices, written out at
// the next step before the bones change (order: step, poll, draw).
struct Part
{
    std::string bytes;
    void* sk;
    UInt32 nb;
};
std::vector<Part> g_parts;
void AtPoll()
{
    Order('P');
    g_parts.clear();
    void* p = Player();
    if (!g_f || !p || *(UInt8*)((char*)p + 0x64C) || cam::FirstPersonRoot(p) != cam::g_nodes.root || !cam::g_nodes.cam1st || !SceneCamera())
        return;
    struct G { UInt32 id; char* g; char* sk; UInt32 nb; };
    std::vector<G> gs;
    std::vector<std::pair<char*, std::string>> st{{(char*)cam::FirstPersonRoot(p), ""}};
    bool root = true;
    while (!st.empty())
    {
        char* o = st.back().first;
        std::string path = st.back().second;
        st.pop_back();
        if (!o || (!root && (*(UInt32*)(o + 0x30) & 1)))  // hidden, with all under it (the root itself is hidden between draws)
            continue;
        root = false;
        if (void* n = cam::AsNode(o))
        {
            void** kids = *(void***)((char*)n + 0xA0);
            UInt16 count = *(UInt16*)((char*)n + 0xA6);
            for (UInt16 i = 0; kids && i < count; ++i)
                st.push_back({(char*)kids[i], path + "/" + Name(o)});
        }
        else if (((void*(__thiscall*)(void*))(*(UInt32**)o)[6])(o))  // a mesh of triangles
            if (char* d = *(char**)(o + 0xB8))
            {
                char* sk = (char*)Skin(o);
                char* sd = sk ? *(char**)(sk + 8) : nullptr;
                UInt32 nb = sd && *(void**)(sd + 0x40) && *(void**)(sk + 0x14) ? *(UInt32*)(sd + 0x44) : 0;
                gs.push_back({Define(o, d, path), o, sk, nb > 300 ? 0 : nb});
            }
    }
    float hw, hh;
    cam::FirstPersonFrustum(p, hw, hh);
    std::string o;
    auto put = [&o](const void* d, size_t n) { o.append((const char*)d, n); };
    auto world = [&put](const void* n) { put((const char*)n + 0x68, 52); };
    double now = NowMs();
    int act = (int)cam::AnimAction(p);
    UInt32 count = gs.size();
    o = 'F';
    put(&now, 8), put((char*)cam::g_nodes.cam1st + 0x68, 48), put((char*)SceneCamera() + 0x68, 48), put(&hw, 4), put(&hh, 4), put(&act, 4), put(&count, 4);
    g_parts.push_back({o, nullptr, 0});
    static const float none[13] = {};
    for (G& g : gs)
    {
        o.clear();
        put(&g.id, 4), world(g.g), put(&g.nb, 4);
        void** b = g.nb ? *(void***)(g.sk + 0x14) : nullptr;
        for (UInt32 i = 0; i < g.nb; ++i)
            b[i] ? world(b[i]) : put(none, 52);
        g_parts.push_back({o, g.nb ? g.sk : nullptr, g.nb});
        if (g.nb)
            g_drawn[g.sk].calls = 0;
        if (g.nb && !strcmp(Name(g.g).c_str(), "Arms:0"))
            g_orderSkin = g.sk;
    }
}

void AtLag()
{
    Order('L');
    if (!g_f || g_parts.empty())
        return;
    for (Part& t : g_parts)
    {
        fwrite(t.bytes.data(), 1, t.bytes.size(), g_f);
        if (!t.sk)
            continue;
        Drawn& d = g_drawn[t.sk];  // 0: not drawn this frame (out of view); 1: the matrices it was drawn with, three rows a bone, and their origin
        UInt32 have = d.calls && d.pal.size() == 12 * t.nb;
        W(have);
        if (have)
            fwrite(d.pal.data(), 48, t.nb, g_f), fwrite(d.o, 4, 3, g_f);
    }
    g_parts.clear();
    ++g_frames;
}

bool Command(const std::vector<std::string>& t)
{
    if (t.size() < 3 || t[1] != "fpclip")
        return false;
    if (!g_hooked)
        g_hooked = HookDraws();
    if (t[2] == "order")
    {
        g_order.clear();
        return true;
    }
    if (t[2] == "mark" && g_f && t.size() >= 4)
    {
        fputc('K', g_f);
        W(NowMs());
        WStr(t[3]);
    }
    else
    {
        if (g_f)
            fclose(g_f), g_f = nullptr;
        if (t[2] == "on" && t.size() >= 4)
            g_ids.clear(), g_frames = 0, g_f = fopen(t[3].c_str(), "wb"), cam::g_fpclipAtLag = AtLag, cam::g_fpclipAtPoll = AtPoll, g_parts.clear();
        modlab::Out("fpclip %s, %u frames, %u meshes; hooks %d; order %s", g_f ? "on" : "off", g_frames, (unsigned)g_ids.size(), g_hooked, g_order.c_str());
    }
    return true;
}
}  // namespace fpclip
#endif
