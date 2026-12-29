// deathanim.h: Fallout 4's death animations on New Vegas's people (13 Dec 2026). anim/DEATHS.md has the reading and the takes.
//
// Fallout 4 (audit/AUDIT.md "Kill force: which deaths F4 throws"; RaiderRootBehavior.hkx read with anim/hit_behavior.py
// and audit/graph_events.py): Actor::KillImpl runs the death action; Fallout4.esm's idle tree picks a death animation
// for most torso and head kills (shot.h KillDeathAnim rolls it); the graph's AnimateToRagdoll state plays the clip with
// the body still animated and sends "Ragdoll" part-way through (the clip's trigger), which hands the body to the
// ragdoll (Fully Ragdoll). The clip is picked by selectors: DeathHitLocationAnimMSG by the hit's body part (1 head:
// DeathHead01 / 02; every other part the chest set), then, in each set, by the hit direction (cHitReactionDir):
// 0 Front the set's own clips, 1 Left DeathChest04, 2 Back DeathBack01, 3 Right DeathBack02.
//
// New Vegas has a Death animation group (0xE0), which Actor::Kill (0x0089d900) plays only for actors without a
// ragdoll; a person goes straight to ragdoll, and a clip played on a body already in ragdoll throws it about (the lab,
// 13 Dec: the console's kill, then the clip, sent the ganger 300 units up). So here the death waits: the killing hit's
// call into Actor::Kill (HealthActor 0x00898650 at 0x008987e4, and the task queue's at 0x0087c334) returns without
// killing when F4 would animate. The body plays F4's clip (kNVSE's PlayAnimationPath, the third-person body), held
// still (SetRestrained: no AI, no moving, no attacks; New Vegas's hits on it don't flinch, its health is below 1), and
// at the clip's own Ragdoll time Actor::Kill runs with the killer and the damage it had: the ragdoll takes the body
// from the clip's pose (the clip keeps playing: stopped first, the pose snapped back to standing), and the kill counts
// for the killer then (experience, karma, crime, as New Vegas does). As in Fallout 4, the clip's own motion goes on into the
// ragdoll (Snapshot, Carry): each body starts with the speed its bone had in the clip's last frames. For g_carryFrames frames no body
// may exceed that, or the settling cap, whichever is more: New Vegas's first physics steps throw some at 100-590 (APPROX(death-nv-eject): they began in the floor; see LiftOut).
// No kill force for these deaths, as F4 (shot.h). Another killing hit in the meantime changes nothing (F4: the clip
// runs to its trigger).
// People only (a reference to an NPC_ base), the clips retargeted onto the human skeleton (ghouls share it; super mutants
// get it as is); creatures have their own graphs in F4 and die New Vegas's way here. A kill with no hit behind it (poison,
// a script) has no clip in F4's tree either: straight to the ragdoll.
//
// Hook sites taken here: 0x008987e4 and 0x0087c334 -> Actor::Kill 0x0089d900.
// Game functions called: Actor::Kill 0x0089d900; LookupFormByID 0x004839c0.

namespace ai  // ai.h: a ray, how far along it is clear, and what it met
{
struct Met
{
    void* node;  // none: a living person's capsule
    void* ref;   // whose it is (0x0056f930, as the game's sight checks ask); none: the land
    float up;    // how level the face is there (the normal's z)
};
float Clear(void* self, const float* a, const float* b, UInt32 layer);
float Clear(void* self, const float* a, const float* b, UInt32 layer, Met* met);
}
namespace da
{
struct Clip
{
    const char* name;
    float ragdoll;  // F4's Ragdoll time (s): the graph's trigger on the clip, or the mark inside it (* below)
};
// Fallout 4's death state machines (RaiderRootBehavior.hkx DeathAnim*; v2/review/ENEMY.md D1). Each picks evenly among
// its clips; only the chest set looks at the side the hit came from.
const Clip kFront[] = {{"DeathChest01", 0.900f}, {"DeathChest02", 1.433f}, {"DeathChest03", 1.800f},
                       {"Death1", 1.967f}, {"Death2", 2.167f}, {"Death3", 1.867f}, {"Death4", 2.100f},   // *
                       {"Death5", 2.133f}, {"Death6", 3.667f}, {"Death7", 1.867f}, {"Death8", 2.133f}};  // *
const Clip kHead[] = {{"DeathHead01", 3.033f}, {"DeathHead02", 2.033f}};
const Clip kMelee[] = {{"DeathMelee01", 0.600f}, {"DeathMelee02", 1.133f}, {"DeathMelee03", 1.467f}};
const Clip kMoving[] = {{"DeathMovingForward01", 1.167f}, {"DeathMovingForward02", 0.800f}};
const Clip kMinigun[] = {{"DeathMiniGun01", 0.833f}};            // *
const Clip kPowerFist[] = {{"DeathAnimShotgunChest", 2.067f}};  // no mark: its end
const Clip kSide[4] = {{nullptr, 0.f}, {"DeathChest04", 1.567f}, {"DeathBack01", 1.600f}, {"DeathBack02", 3.500f}};

struct Dying
{
    UInt32 id;
    void* actor;
    void* killer;
    UInt32 killerId;
    float damage;
    double start, handoff;
    std::string clip;
    std::map<std::string, std::array<float, 3>> at;  // where the trunk's parts were a frame ago (Walled)
    bool started;      // the clip and the hold are put on in Frame, the frame after the hit (as hitreact.h's)
};
std::vector<Dying> g_dying;
bool g_on = true;
UInt32 g_killNext[2] = {0x0089d900, 0x0089d900};
UInt32 g_deferred = 0, g_handed = 0, g_dropped = 0, g_ignored = 0;
std::string g_last;

bool IsDying(void* actor)
{
    for (auto& d : g_dying)
        if (d.actor == actor)
            return true;
    return false;
}

template <size_t N>
const Clip& Pick(const Clip (&set)[N])
{
    return set[rand() % N];
}

// the clip for F4's category (shot.h KillDeathAnim) and the hit's direction
const Clip* Choose(const char* cat, int dir)
{
    if (!strcmp(cat, "head"))
        return &Pick(kHead);
    if (!strcmp(cat, "melee"))
        return &Pick(kMelee);
    if (!strcmp(cat, "powerfist"))
        return &Pick(kPowerFist);
    if (!strcmp(cat, "moving"))
        return &Pick(kMoving);
    if (!strcmp(cat, "minigun"))
        return &Pick(kMinigun);
    return dir ? &kSide[dir] : &Pick(kFront);
}

// While his clip plays the person is not dead to New Vegas yet: the HUD showed his bar with one tick left and his mark on the compass, as
// if he were still in the fight (the creator, 26 Dec). Both follow the player's list of who is around (+0xD48; the compass, the bar in
// HUDMainMenu's update 0x00770430): his entry there (0x00967090) is marked as one to leave out (+5, which both skip), the detection update
// that would clear the mark is kept off him (0x00966f20), and the crosshair on him finds nobody (UpdateTargetHealthHUD 0x00772d10).
bool g_hud = true;
void* volatile g_gone[16];  // the dying, for the AI's threads too
UInt32 g_listNext[4], g_barNext[2];
bool Gone(void* a)
{
    if (a && g_hud)
        for (void* volatile& g : g_gone)
            if (g == a)
                return true;
    return false;
}
void GoneFrame()
{
    for (size_t i = 0; i < 16; ++i)
    {
        g_gone[i] = i < g_dying.size() ? g_dying[i].actor : nullptr;
        if (g_hud && g_gone[i] && Player())
            if (char* e = ((char*(__thiscall*)(void*, void*))0x00967090)(Player(), g_gone[i]))
                e[5] = 1;
    }
}
template <int K> void __fastcall ListHook(void* player, void* /*edx*/, void* a, UInt32 b, UInt32 c)
{
    if (!Gone(a))
        ((void(__thiscall*)(void*, void*, UInt32, UInt32))g_listNext[K])(player, a, b, c);
}
template <int K> void __cdecl BarHook(void* target, UInt32 on)
{
    ((void(__cdecl*)(void*, UInt32))g_barNext[K])(Gone(target) ? nullptr : target, on);
}

std::string g_only;  // nc deathanim clip NAME: this one of the front's, for the walls' test (fix_lab.py)
// true: the death waits for the clip (Actor::Kill not called now)
bool Defer(void* actor, void* killer, float damage)
{
    if (IsDying(actor))
    {
        ++g_ignored;
        return true;  // already playing its death: its own Kill comes at the trigger
    }
    void* hit = shot::g_hitNow;
    if (!g_on || !life::g_knvse || !shot::SS.killDeathAnims || !shot::SS.deathAnims || !hit || !actor ||
        actor == Player() || *(void**)((char*)hit + 0x04) != actor)
        return false;
    void* base = BaseForm(actor);
    const char* beast = claw::DeathClip(actor);
    if (!beast && (FormType(actor) != kFormType_Character || !base || FormType(base) != 0x2A))  // a person (NPC_)
        return false;
    if (!beast && !hr::Have("characters\\_male\\nvcombat\\death\\DeathChest01.kf"))
        return false;
    // essential, or a teammate outside hardcore: Actor::Kill's own test (0x0087F3D0) turns this death into a knockout
    if (((bool(__thiscall*)(void*))0x0087F3D0)(actor))
        return false;
    const char* cat = beast ? "deathclaw" : shot::KillDeathAnim(actor, hit);
    shot::g_rollTarget = actor;  // KillVelocityHook uses this roll, not a second one
    shot::g_rollAnim = cat;
    if (!cat)
        return false;
    void* attacker = *(void**)hit;
    int dir = attacker ? hr::Dir(hr::DirF(actor, attacker)) : 0;
    const Clip own = {beast, 60.f}, *c = beast ? &own : Choose(cat, dir);
#ifdef NC_TESTBUS
    for (const Clip& f : kFront)
        if (!beast && g_only == f.name)
            c = &f;
#endif
    std::string kf = beast ? beast : std::string("characters\\_male\\nvcombat\\death\\") + c->name + ".kf";
    if (!beast && !hr::Have(kf))
        return false;
    const dg::Track* tr = beast ? dg::LoadTrack(beast) : nullptr;
    float len = tr ? tr->t.back() : hr::ClipSec(kf);
    float at = std::min(c->ragdoll, len);  // APPROX(claw-death-contact): F4 lets a deathclaw's body go when a bone touches something; here at the clip's end
    double now = NowMs();
    g_dying.push_back({FormID(actor), actor, killer, killer ? FormID(killer) : 0, damage, now, now + 1000.0 * at, kf, {}, false});
    ++g_deferred;
    GoneFrame();
    g_last = std::string(c->name) + " (" + cat + ", dir " + std::to_string(dir) + ")";
    if (g_probe)
        fprintf(g_probe, "deathanim\t%u\t%.1f\t%08X\t%s\t%s\t%d\t%.3f\t%d\n", g_frame + 1, now, FormID(actor), c->name,
                cat, dir, at, shot::g_killRoll);
    return true;
}

template <int K>
void __fastcall KillHook(void* actor, void* /*edx*/, void* killer, float damage)
{
    if (Defer(actor, killer, damage))
        return;
    ((void(__thiscall*)(void*, void*, float))g_killNext[K])(actor, killer, damage);
}

// After the kill the ragdoll's bodies rise: up to 110 units, at 500-800 units a second (in the lab, 13 Dec; plain kills 0-1).
// The first frame after the kill some body moves up at ~470-570 Havok units a second (3,300-4,000 game units) and
// others sideways at up to 118 (likely: the ragdoll's bodies were not following the clip and are pulled to its pose in
// one step). For the first frames after Actor::Kill each body's upward velocity is cut to zero and its sideways speed
// capped (TESHavokUtilities 0x0062b660's
// calls: bhkCollisionObject::GetFromNiAVObject 0x0043b610, its rigid body 0x006fa820, the hkpRigidBody 0x00620b80,
// linear velocity 0x00560dc0, set 0x005616d0).
UInt32 g_settleFrames = 12;  // nc deathanim settle N (0: off); only with carry 0
float g_settleSide = 25.f;    // and the horizontal speed cap meanwhile, Havok units a second (25: 175 game units)
struct Settle { UInt32 id; void* actor; UInt32 left; float maxUp; int bodies; float maxSide; };
std::vector<Settle> g_settle;

struct HkVec { float x, y, z, w; };  // hkVector4: Havok needs it 16-byte aligned
// a 16-byte-aligned place on the stack: MinGW drops alignas on stack variables (32-bit Windows guarantees the stack
// only 4 bytes), so an alignas(16) local can land unaligned and Havok's SSE loads fault (a play-test
// with NV Ballistics, 14 Dec: NVAC caught one in hkpMotion::setLinearVelocity 0x00C864B0 from SettleNode)
#define NC_ALIGNED16(T, name) \
    char name##_raw[sizeof(T) + 15]; \
    T* name = (T*)(((uintptr_t)name##_raw + 15) & ~(uintptr_t)15)

void SettleNode(char* node, Settle& st, int depth = 0)
{
    if (!node || depth > 60)
        return;
    void* coll = ((void*(__cdecl*)(void*))0x0043b610)(node);
    if (coll)
    {
        void* rb = ((void*(__thiscall*)(void*))0x006fa820)(coll);
        void* hk = rb ? ((void*(__thiscall*)(void*))0x00620b80)(rb) : nullptr;
        if (hk)
        {
            const float* v = ((const float*(__thiscall*)(void*))0x00560dc0)(hk);
            ++st.bodies;
            if (v)
                st.maxSide = std::max(st.maxSide, sqrtf(v[0] * v[0] + v[1] * v[1]));
            if (v)
            {
                float side = sqrtf(v[0] * v[0] + v[1] * v[1]);
                float k = side > g_settleSide ? g_settleSide / side : 1.f;
                if (v[2] > 0.f || k < 1.f)
                {
                    st.maxUp = std::max(st.maxUp, v[2]);
                    NC_ALIGNED16(HkVec, n);
                    *n = {v[0] * k, v[1] * k, std::min(v[2], 0.f), 0.f};
                    ((void(__thiscall*)(void*, HkVec*))0x005616d0)(hk, n);
                }
            }
        }
    }
    if (!((void*(__thiscall*)(void*))(*(UInt32**)node)[0x0C / 4])(node))  // IsNode
        return;
    char** kids = *(char***)(node + 0xA0);
    UInt16 count = *(UInt16*)(node + 0xA6);
    for (UInt16 i = 0; kids && i < count; ++i)
        SettleNode(kids[i], st, depth + 1);
}

// F4's bodies follow the clip and are in the world before the ragdoll takes over (AddRagdollHandler 0x140f6d3c0 near the clip's
// start, RagdollStartHandler 0x140f6d970 at its Ragdoll time), so they go on with the clip's own motion. New Vegas makes them at
// the kill and pulls them to the pose in one step. So the bones' places are kept for the clip's last two frames, and each body
// gets its bone's motion between them: the turn R1 R0^T / dt, and the speed of its centre of mass, v + w x (centre - bone).
// Until 25 Dec their speed was only held down for 12 frames (`nc deathanim settle 12`: that again, for comparison).
struct BonePose { float t[3], r[9]; };
struct Motion { std::map<void*, BonePose> was, now; double wasMs = 0, nowMs = 0; };
std::map<UInt32, Motion> g_motion;  // by the dying one's id
//
// New Vegas's bodies have the clip's speed at the kill (25.4 against the clip's 24.9 Havok units a second, the lab, 25 Dec), but its next
// physics step throws them up at 100-590: APPROX(death-nv-eject), the solver pushing the parts that lie in the ground out of it
// in one step. For the frames after the kill no body goes faster than the clip had it, upwards, nor sideways than that or
// g_settleSide; what it does within that, falling and turning, is the ragdoll's own.
UInt32 g_carryFrames = 12;          // the frames it is held so; nc deathanim carry N (0: off, the old settling)
struct Speed { float up, side; };
struct Place { float at[3]; };
struct Carried { UInt32 id; void* actor; UInt32 frame; Motion m; int bodies; float up, side, maxUp, maxSide; std::map<void*, Speed> gave; double since; std::map<void*, Place> last; UInt32 stopped; };
std::vector<Carried> g_carried;
float g_push = 0.f;  // ... but upwards at least so fast, Havok units a second: out of the floor; nc deathanim push V
const float kHavok = 6.9991255f;  // game units in one of Havok's

inline void* BodyOf(void* node)
{
    void* coll = ((void*(__cdecl*)(void*))0x0043b610)(node);
    void* rb = coll ? ((void*(__thiscall*)(void*))0x006fa820)(coll) : nullptr;
    return rb ? ((void*(__thiscall*)(void*))0x00620b80)(rb) : nullptr;
}
template <class F> void EachBody(char* node, F f, int depth = 0)
{
    if (!node || depth > 60)
        return;
    if (void* hk = BodyOf(node))
        f(node, hk);
    if (!((void*(__thiscall*)(void*))(*(UInt32**)node)[0x0C / 4])(node))  // IsNode
        return;
    char** kids = *(char***)(node + 0xA0);
    UInt16 count = *(UInt16*)(node + 0xA6);
    for (UInt16 i = 0; kids && i < count; ++i)
        EachBody(kids[i], f, depth + 1);
}
void Snapshot(UInt32 id, void* a)
{
    Motion& m = g_motion[id];
    m.was.swap(m.now);
    m.wasMs = m.nowMs;
    m.now.clear();
    m.nowMs = NowMs();
    EachBody((char*)hr::Root3D(a), [&](char* node, void*) {
        BonePose& b = m.now[node];
        memcpy(b.t, cam::WorldPos(node), sizeof b.t);
        memcpy(b.r, cam::WorldRot(node), sizeof b.r);
    });
}
void GiveMotion(Carried& c, void* a)
{
    float dt = (float)((c.m.nowMs - c.m.wasMs) / 1000.0);
    c.bodies = 0;
    c.up = c.side = c.maxUp = c.maxSide = 0.f;
    if (dt <= 0.f || dt > 0.25f)
        return;
    EachBody((char*)hr::Root3D(a), [&](char* node, void* hk) {
        auto n = c.m.now.find(node), w = c.m.was.find(node);
        if (n == c.m.now.end() || w == c.m.was.end())
            return;
        char* motion = (char*)((void*(__thiscall*)(void*))0x009d9f40)(hk);
        const float* had = (const float*)(motion + 0xD0);
        c.maxUp = std::max(c.maxUp, had[2]), c.maxSide = std::max(c.maxSide, sqrtf(had[0] * had[0] + had[1] * had[1]));
        const float *R1 = n->second.r, *R0 = w->second.r;
        float D[9], T[9];
        tw::Tr(R0, T);
        tw::Mul(R1, T, D);
        float cs = std::min(1.f, std::max(-1.f, (D[0] + D[4] + D[8] - 1.f) * 0.5f)), ang = acosf(cs), sn = sinf(ang);
        float k = sn > 1e-5f ? ang / (2.f * sn) / dt : 0.5f / dt;
        const float om[3] = {(D[7] - D[5]) * k, (D[2] - D[6]) * k, (D[3] - D[1]) * k};
        const float* com = (const float*)(motion + 0x60);
        float rel[3], v[3];
        for (int i = 0; i < 3; ++i)
            rel[i] = com[i] * kHavok - n->second.t[i], v[i] = (n->second.t[i] - w->second.t[i]) / dt;
        v[0] += om[1] * rel[2] - om[2] * rel[1];
        v[1] += om[2] * rel[0] - om[0] * rel[2];
        v[2] += om[0] * rel[1] - om[1] * rel[0];
        NC_ALIGNED16(HkVec, lin);
        NC_ALIGNED16(HkVec, rot);
        *lin = {v[0] / kHavok, v[1] / kHavok, v[2] / kHavok, 0.f};
        *rot = {om[0], om[1], om[2], 0.f};
        ((void(__thiscall*)(void*, HkVec*))(*(UInt32**)motion)[0x40 / 4])(motion, lin);
        ((void(__thiscall*)(void*, HkVec*))(*(UInt32**)motion)[0x44 / 4])(motion, rot);
        ++c.bodies;
        c.gave[node] = {std::max(0.f, lin->z), std::max(g_settleSide, sqrtf(lin->x * lin->x + lin->y * lin->y))};
        c.up = std::max(c.up, lin->z), c.side = std::max(c.side, sqrtf(lin->x * lin->x + lin->y * lin->y));
    });
    if (g_probe)
        fprintf(g_probe, "deathcarry\t%u\t%.1f\t%08X\t%u\t%d\t%.2f\t%.2f\t%.2f\t%.2f\t%.4f\n", g_frame + 1, NowMs(), c.id, c.frame, c.bodies, c.maxUp, c.maxSide, c.up, c.side, dt);
}
// Out of the floor: the clips lay hands and feet up to 15 units into it, more where the ground rises, and New Vegas's bodies begin there.
// The solver threw such a body out at 300-600 units a second (death-nv-eject), HoldMotion cut that throw, and what stayed in the floor
// went through it: a man in play sank and came back (26 Dec), 5 of 8 in floor_lab.py. Two things now (nc deathanim lift on|off):
// LiftOut, before the first step: each body that reaches under what lies below it is set on it (hkpShape::getAabb, slot 7;
// hkpRigidBody::setPosition 0x00ca8800). What lies below: the first thing a dead body collides with (layer 29) down from 20 units over its
// middle (from higher up that may be a fence or a car beside him), or the land (TES::GetLandHeightAt 0x004572e0) where he stood on it.
// Guard, the next three seconds: no body's middle passes through a surface. The way it went since the last frame is swept with a ray, and
// one that went through is set back to where it met the surface, at rest.
bool g_lift = true;
const UInt32 kDeadBody = 29;
const float kGuardMs = 3000.f;
bool Land(const float* at, float& z)
{
    void* tes = *(void**)0x011DEA10;
    return tes && ((bool(__thiscall*)(void*, const float*, float*))0x004572e0)(tes, at, &z);
}
inline char* MotionOf(void* hk) { return (char*)((void*(__thiscall*)(void*))0x009d9f40)(hk); }
inline void Middle(void* hk, float* at)
{
    const float* com = (const float*)(MotionOf(hk) + 0x60);
    for (int i = 0; i < 3; ++i)
        at[i] = com[i] * kHavok;
}
void MoveBody(void* hk, const float* by)  // game units
{
    const float* tr = (const float*)(MotionOf(hk) + 0x40);
    NC_ALIGNED16(HkVec, p);
    *p = {tr[0] + by[0] / kHavok, tr[1] + by[1] / kHavok, tr[2] + by[2] / kHavok, 0.f};
    ((void(__thiscall*)(void*, HkVec*))0x00ca8800)(hk, p);
}
void LiftOut(void* a)
{
    int n = 0;
    float most = 0.f, land = 0.f;
    const bool onLand = Land(Pos(a), land) && Pos(a)[2] > land - 30.f;
    EachBody((char*)hr::Root3D(a), [&](char*, void* hk) {
        void* shape = *(void**)((char*)hk + 0x10);
        if (!shape)
            return;
        struct Box { HkVec lo, hi; };
        NC_ALIGNED16(Box, box);
        ((void(__thiscall*)(void*, const void*, float, Box*))(*(UInt32**)shape)[7])(shape, MotionOf(hk) + 0x10, 0.f, box);
        float at[3], z = 0.f;
        Middle(hk, at);
        const float lo = box->lo.z * kHavok, from[3] = {at[0], at[1], at[2] + 20.f}, to[3] = {at[0], at[1], at[2] - 30.f};
        const float f = ai::Clear(a, from, to, kDeadBody);
        float up = f > 0.01f && f < 1.f ? from[2] - f * 50.f + 0.5f - lo : 0.f;  // f 0: it began inside something
        if (up > 30.f)
            up = 0.f;
        if (onLand && Land(at, z) && z - lo < 80.f)
            up = std::max(up, z + 0.5f - lo);
        if (!(up > 0.f))
            return;
        const float by[3] = {0.f, 0.f, up};
        MoveBody(hk, by);
        ++n, most = std::max(most, up);
    });
    if (g_probe)
        fprintf(g_probe, "deathlift\t%u\t%.1f\t%08X\t%d\t%.2f\n", g_frame + 1, NowMs(), FormID(a), n, most);
}
void Guard(Carried& c, void* a)
{
    EachBody((char*)hr::Root3D(a), [&](char* node, void* hk) {
        Place now;
        Middle(hk, now.at);
        auto was = c.last.find(node);
        if (was == c.last.end())
        {
            c.last[node] = now;
            return;
        }
        const float* w = was->second.at;
        const float d[3] = {now.at[0] - w[0], now.at[1] - w[1], now.at[2] - w[2]}, len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (len > 0.05f && len < 150.f)  // further: moved by something else
        {
            const float f = ai::Clear(a, w, now.at, kDeadBody);
            if (f < 1.f)
            {
                const float back = std::max(0.f, f - 1.f / len) - 1.f, by[3] = {d[0] * back, d[1] * back, d[2] * back};  // a unit short of it
                MoveBody(hk, by);
                NC_ALIGNED16(HkVec, zero);
                *zero = {0.f, 0.f, 0.f, 0.f};
                char* motion = MotionOf(hk);
                ((void(__thiscall*)(void*, HkVec*))(*(UInt32**)motion)[0x40 / 4])(motion, zero);
                ((void(__thiscall*)(void*, HkVec*))(*(UInt32**)motion)[0x44 / 4])(motion, zero);
                for (int i = 0; i < 3; ++i)
                    now.at[i] += by[i];
                ++c.stopped;
            }
        }
        was->second = now;
    });
}
void HoldMotion(Carried& c, void* a)
{
    c.bodies = 0;
    c.maxUp = c.maxSide = 0.f;
    EachBody((char*)hr::Root3D(a), [&](char* node, void* hk) {
        auto g = c.gave.find(node);
        if (g == c.gave.end())
            return;
        char* motion = (char*)((void*(__thiscall*)(void*))0x009d9f40)(hk);
        const float* had = (const float*)(motion + 0xD0);
        float side = sqrtf(had[0] * had[0] + had[1] * had[1]), k = side > g->second.side ? g->second.side / side : 1.f;
        c.maxUp = std::max(c.maxUp, had[2]), c.maxSide = std::max(c.maxSide, side);
        const float up = std::max(g->second.up, g_push);
        if (had[2] <= up && k == 1.f)
            return;
        NC_ALIGNED16(HkVec, lin);
        *lin = {had[0] * k, had[1] * k, std::min(had[2], up), 0.f};
        ((void(__thiscall*)(void*, HkVec*))(*(UInt32**)motion)[0x40 / 4])(motion, lin);
        ++c.bodies;
    });
    if (g_probe)
        fprintf(g_probe, "deathcarry\t%u\t%.1f\t%08X\t%u\t%d\t%.2f\t%.2f\t%.2f\t%.2f\t0\n", g_frame + 1, NowMs(), c.id, c.frame, c.bodies, c.maxUp, c.maxSide, c.up, c.side);
}
void CarryFrame()
{
    for (size_t i = 0; i < g_carried.size();)
    {
        Carried& c = g_carried[i];
        void* a = LookupForm(c.id);
        bool there = a == c.actor && hr::Root3D(a);
        if (there && life::g_rate == 0)  // a menu: the bodies stand still, the frames don't count
        {
            ++i;
            continue;
        }
        if (there && ++c.frame <= g_carryFrames)
            HoldMotion(c, a);
        const bool guard = there && g_lift && NowMs() - c.since < kGuardMs;
        if (guard)
            Guard(c, a);
        if (there && (c.frame < g_carryFrames || guard))
            ++i;
        else
        {
            if (g_probe)
                fprintf(g_probe, "deathguard\t%u\t%.1f\t%08X\t%u\n", g_frame + 1, NowMs(), c.id, c.stopped);
            g_carried.erase(g_carried.begin() + i);
        }
    }
}

void SettleFrame()
{
    for (size_t i = 0; i < g_settle.size();)
    {
        Settle& st = g_settle[i];
        void* a = LookupForm(st.id);
        char* root = a == st.actor ? (char*)hr::Root3D(a) : nullptr;
        if (root && st.left)
        {
            st.maxUp = 0.f;
            st.bodies = 0;
            st.maxSide = 0.f;
            SettleNode(root, st);
            if (g_probe)
                fprintf(g_probe, "deathsettle\t%u\t%.1f\t%08X\t%d\t%.3f\t%.3f\n", g_frame + 1, NowMs(), st.id, st.bodies,
                        st.maxUp, st.maxSide);
            --st.left;
        }
        if (!root || !st.left)
        {
            g_settle.erase(g_settle.begin() + i);
            continue;
        }
        ++i;
    }
}

// the kill itself, with the killer and the damage the hit had (experience, karma and crime count for them)
void HandOver(Dying& d, void* a)
{
    void* k = d.killerId ? LookupForm(d.killerId) : nullptr;
    ((void(__thiscall*)(void*, void*, float))0x0089d900)(a, k == d.killer ? k : nullptr, d.damage);
    ++g_handed;
    if (g_probe)
        fprintf(g_probe, "deathhand\t%u\t%.1f\t%08X\t%.0f\n", g_frame + 1, NowMs(), d.id, NowMs() - d.start);
}

// The clips carry a body up to 150 units off, and nothing holds it back: a man in play went through a wall that way (26 Dec).
// Fallout 4's body is in the world while its clip plays. APPROX(death-wall): when the hips, the chest or the head are about to pass into
// something upright the ragdoll takes over there, with the speed the clip had. The way each one goes is swept level, at least 20 units up.
// Only what stands: other people (their capsules, bodies and guns) and things lying about don't stop him, nor does rising ground (26 Dec
// 2026: 11 of 104 deaths in the open ended early, on the player with the machete, the one who shot him, a corpse).
float WallAt(void* a, const float* from, const float* to)  // how far along the way it is clear of walls (1: all of it)
{
    ai::Met m = {};
    const float f = ai::Clear(a, from, to, kDeadBody, &m);
    if (f >= 1.f || !m.node || fabsf(m.up) > .7f)
        return 1.f;
    if (void* base = m.ref ? *(void**)((char*)m.ref + 0x20) : nullptr)
    {
        const UInt8 t = *(UInt8*)((char*)base + 4);  // activators 0x15 to furniture 0x27, less armor, books, clothes, ingredients and misc items
        if (t < 0x15 || t > 0x27 || (t >= 0x18 && t <= 0x1A) || t == 0x1D || t == 0x1F)
            return 1.f;
    }
    if (g_probe)
        fprintf(g_probe, "deathmet\t%u\t%.1f\t%08X\t%s\t%08X\t%.2f\n", g_frame + 1, NowMs(), FormID(a), *(const char**)((char*)m.node + 8) ? *(const char**)((char*)m.node + 8) : "-",
                m.ref ? FormID(m.ref) : 0, m.up);
    return f;
}
UInt32 g_walled = 0;
bool g_walls = true;  // nc deathanim walls on|off
bool Walled(Dying& d, void* a)
{
    bool hit = false;
    for (const char* n : {"Bip01 Pelvis", "Bip01 Spine2", "Bip01 Head"})
    {
        void* node = cam::FindNode(hr::Root3D(a), n);
        if (!node)
            continue;
        const float* w = cam::WorldPos(node);
        auto was = d.at.find(n);
        if (was != d.at.end())
        {
            const float dx = w[0] - was->second[0], dy = w[1] - was->second[1], l = sqrtf(dx * dx + dy * dy), z = std::max(w[2], Pos(a)[2] + 20.f);
            if (l > .2f && l < 60.f)
            {
                const float k = 1.f + 8.f / l;  // the head's and the hips' own thickness
                const float from[3] = {was->second[0], was->second[1], z}, to[3] = {from[0] + dx * k, from[1] + dy * k, z};
                hit |= WallAt(a, from, to) < 1.f;
            }
        }
        d.at[n] = {w[0], w[1], w[2]};
    }
    return hit;
}
// before the first step: a part on the far side of something from the hips is brought back in front of it
void PullIn(void* a)
{
    void *root = hr::Root3D(a), *hips = cam::FindNode(root, "Bip01 Pelvis"), *body = hips ? BodyOf(hips) : nullptr;
    if (!body)
        return;
    float from[3];
    Middle(body, from);
    from[2] = std::max(from[2], Pos(a)[2] + 10.f);
    int n = 0;
    EachBody((char*)root, [&](char*, void* hk) {
        float at[3];
        Middle(hk, at);
        const float to[3] = {at[0], at[1], std::max(at[2], Pos(a)[2] + 10.f)}, d[3] = {to[0] - from[0], to[1] - from[1], to[2] - from[2]}, l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        const float f = hk == body || l < 1.f ? 1.f : WallAt(a, from, to);
        if (f >= 1.f)
            return;
        const float back = std::max(0.f, f - 3.f / l) - 1.f, by[3] = {d[0] * back, d[1] * back, d[2] * back};
        MoveBody(hk, by);
        ++n;
    });
    if (g_probe && n)
        fprintf(g_probe, "deathpull\t%u\t%.1f\t%08X\t%d\n", g_frame + 1, NowMs(), FormID(a), n);
}

// each frame: hand the bodies whose clip reached its Ragdoll time to Actor::Kill
void Frame()
{
    double now = NowMs();
    SettleFrame();
    CarryFrame();
#ifdef NC_TESTBUS
    if (g_probe)
        if (char* hud = *(char**)0x011d96c0)  // the target's bar as the HUD has it: shown, whose, his health and state, the red crosshair, on the player's list
        {
            void* t = *(void**)(hud + 0x21C);
            const bool shown = ((float(__thiscall*)(void*, int))0x00a011b0)(*(void**)(hud + 0x28 + 4 * 22), 4003) != 0.f;
            if (shown || !g_dying.empty())
                fprintf(g_probe, "hudbar\t%u\t%.1f\t%d\t%08X\t%.1f\t%u\t%d\t%d\t%d\n", g_frame, now, shown ? 1 : 0, t ? FormID(t) : 0, t ? mv::AV(t, 16) : 0.f,
                        t ? *(UInt32*)((char*)t + 0x108) : 0, *(UInt8*)0x011d96ba, t && ((void*(__thiscall*)(void*, void*))0x00967090)(Player(), t) ? 1 : 0, t && IsDying(t) ? 1 : 0);
        }
    if (g_probe && shot::g_trackActor && hr::Root3D(shot::g_trackActor))  // the lowest and highest body's middle, game units
    {
        float lo = 1e9f, hi = -1e9f, deep = 1e9f;  // deep: the least height of a body's middle over the land
        const char* who = "";
        EachBody((char*)hr::Root3D(shot::g_trackActor), [&](char* node, void* hk) {
            const float* m = (const float*)((char*)((void*(__thiscall*)(void*))0x009d9f40)(hk) + 0x60);
            const float z = m[2] * kHavok, from[3] = {m[0] * kHavok, m[1] * kHavok, z};
            if (z < lo)
                lo = z, who = *(const char**)(node + 8);
            hi = std::max(hi, z);
            float at[3] = {from[0], from[1], z}, land;
            if (Land(at, land))
                deep = std::min(deep, z - land);
        });
        fprintf(g_probe, "bodies\t%u\t%.1f\t%08X\t%.2f\t%.2f\t%s\t%.2f\n", g_frame + 1, now, FormID(shot::g_trackActor), lo, hi, who ? who : "", deep);
    }
#endif
    for (size_t i = 0; i < g_dying.size();)
    {
        Dying& d = g_dying[i];
        void* a = LookupForm(d.id);
        // dying or dead by now (life state +0x108: 1 dying, 2 dead; restrained, 5, is ours), or the reference is gone
        UInt32 state = a == d.actor ? *(UInt32*)((char*)a + 0x108) : 2;
        if (state == 1 || state == 2)
        {
            ++g_dropped;
            g_motion.erase(d.id);
            g_dying.erase(g_dying.begin() + i);
            continue;
        }
        bool shown = hr::Root3D(a) != nullptr;
        if (shown && !d.started)
        {
            char line[256];
            snprintf(line, sizeof line, "PlayAnimationPath \"%s\" 0", d.clip.c_str());
            g_console->RunScriptLine2("SetRestrained 1", (TESObjectREFR*)a, true);
            g_console->RunScriptLine2(line, (TESObjectREFR*)a, true);
            dg::Carry(a, d.clip.c_str());
            d.started = true;
            shot::g_trackActor = a;  // the probe's body rows (shot.h TrackBody): the pelvis through the clip and fall
            shot::g_trackFrom = now;
            shot::g_trackMs = d.handoff - d.start + 2500.0;
            d.handoff += now - d.start;
            d.start = now;
        }
#ifdef NC_TESTBUS
        if (g_probe && d.started && now > d.start && now - d.start < 250.0)  // how long the clip takes to come in (Fallout 4: 0.5 s)
            if (void* ad = ((void*(__thiscall*)(void*))0x008b70d0)(a))
                for (int k = 0; k < 8; ++k)
                    if (char* q = *(char**)((char*)ad + 0xE0 + 4 * k))
                        if (*(const char**)(q + 8) && (strstr(*(const char**)(q + 8), "\\death\\") || strstr(*(const char**)(q + 8), "SpecialIdle_nvcDeath")))
                            fprintf(g_probe, "deathblend\t%u\t%.1f\t%08X\t%d\t%.3f\n", g_frame, now, d.id, *(int*)(q + 0x44), *(float*)(q + 0x50) - *(float*)(q + 0x4C));
#endif
        if (shown && g_carryFrames)
            Snapshot(d.id, a);
        if (g_walls && shown && d.started && now < d.handoff && Walled(d, a))
        {
            ++g_walled;
            d.handoff = now;
            if (g_probe)
                fprintf(g_probe, "deathwall\t%u\t%.1f\t%08X\t%.0f\n", g_frame + 1, now, d.id, now - d.start);
        }
        if (shown && now < d.handoff)
        {
            ++i;
            continue;
        }
        // the clip's Ragdoll time, or the body went out of sight (a cell change): the death it already had
        HandOver(d, a);
        if (shown && g_carryFrames)
        {
            Carried c = {d.id, a, 0, g_motion[d.id], 0, 0.f, 0.f, 0.f, 0.f, {}, now, {}, 0};
            if (g_walls)
                PullIn(a);
            if (g_lift)
                LiftOut(a);
            GiveMotion(c, a);
            if (g_lift)
                Guard(c, a);
            g_carried.push_back(c);
        }
        g_motion.erase(d.id);
        if (shown && g_settleFrames && !g_carryFrames)
            g_settle.push_back({d.id, a, g_settleFrames, 0.f, 0, 0.f});
        g_dying.erase(g_dying.begin() + i);
    }
    GoneFrame();
}

// just before a save (life.h): a person at 0 health, held still, must not be written into it alive
void FinishAll()
{
    // at rest: New Vegas loads a severed part held by the animation, with the speed it was saved with, so one shot off in this
    // very frame went on rising after the load for good (save_lab.py `dying`, 41 units a second, 25 Dec)
    auto still = [](void* a) {
        if (void* root = hr::Root3D(a))
            EachBody((char*)root, [](char*, void* hk) {
                char* motion = (char*)((void*(__thiscall*)(void*))0x009d9f40)(hk);
                NC_ALIGNED16(HkVec, zero);
                *zero = {0.f, 0.f, 0.f, 0.f};
                ((void(__thiscall*)(void*, HkVec*))(*(UInt32**)motion)[0x40 / 4])(motion, zero);
                ((void(__thiscall*)(void*, HkVec*))(*(UInt32**)motion)[0x44 / 4])(motion, zero);
            });
    };
    for (auto& d : g_dying)
    {
        void* a = LookupForm(d.id);
        UInt32 state = a == d.actor ? *(UInt32*)((char*)a + 0x108) : 2;
        if (state == 1 || state == 2)
            continue;
        HandOver(d, a);
        still(a);
    }
    for (auto& c : g_carried)  // handed over a moment ago
        if (void* a = LookupForm(c.id); a == c.actor)
            still(a);
    g_dying.clear();
    GoneFrame();
}

bool Install()
{
    srand((unsigned)GetTickCount());  // F4's rolls (shot.h KillDeathAnim) and the clip picks differ per session
    bool a = HookCall(0x008987e4, 0x0089d900, (void*)&KillHook<0>, &g_killNext[0]);
    bool b = HookCall(0x0087c334, 0x0089d900, (void*)&KillHook<1>, &g_killNext[1]);
    HookCall(0x0096c697, 0x00966f20, (void*)&ListHook<0>, &g_listNext[0]);
    HookCall(0x0096c6bf, 0x00966f20, (void*)&ListHook<1>, &g_listNext[1]);
    HookCall(0x008c8793, 0x00966f20, (void*)&ListHook<2>, &g_listNext[2]);
    HookCall(0x008c87bb, 0x00966f20, (void*)&ListHook<3>, &g_listNext[3]);
    HookCall(0x0070388b, 0x00772d10, (void*)&BarHook<0>, &g_barNext[0]);
    HookCall(0x0093edba, 0x00772d10, (void*)&BarHook<1>, &g_barNext[1]);
    return a && b;
}

#ifdef NC_TESTBUS
void Status()
{
    modlab::Out("deathanim %s (bDeathAnimations %s; clips %s): %u deaths animated, %u handed to the ragdoll, %u gone first, "
                "%u killing hits while dying; %u dying now; last %s",
                g_on ? "on" : "off", shot::SS.deathAnims ? "on" : "off",
                hr::Have("characters\\_male\\nvcombat\\death\\DeathChest01.kf") ? "installed" : "missing", g_deferred,
                g_handed, g_dropped, g_ignored, (unsigned)g_dying.size(), g_last.c_str());
}
#else
void Status() {}
#endif
}  // namespace da
