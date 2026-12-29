// f4_fppose.h: Fallout 4's first-person gun poses, as its behaviour graph blends them (GunBehavior.hkx, 1.10.163; read
// with audit/graph_transitions.py, graph_vars.py and graph_tree.py). No game code: plugin/fppose.h drives it in New Vegas,
// v2/proof/fppose_run.cpp feeds it Fallout 4's own recorded takes.
//
// A pose is three rigid pieces, for the skeleton is that simple: Camera and COM hang from Root, arms and gun from COM.
// Plain clips are blended piece by piece; an additive clip's differences go on by the rule it was made with (hint 2: base
// x difference, 1: difference x base). The gun in the view is inverse(cam) x com x gun, given against the weapon
// class's ready pose (or its sighted pose), so it goes on top of New Vegas's own.
//
// The graph, inside out:
//   IdleOrLocomotion   ready pose <-> run clip (0.25 s in, 0.5 out; the clip's speed 0.2 / 0.5 / 1 at 0 / 50 / 200 units/s,
//                      in step), gun up <-> gun down (0.25), the lowered gun's own idle <-> run (0.5; 0.5 / 1 at 0 / 100)
//   LookOffsetBlend    the turn clips at +-800 of TurnDeltaSmoothedDamped, PitchOffsetBlend the look clips at +-800
//   DefaultOrSprinting <-> the sprint clip (0.25 both ways; an attack leaves it at once)
//   JumpSprintDefault  + the jump's clips: start 0.25, start to fall 1.0, anything to fall 0.5, land 0.1, back 0.25 at 0.8 s
//   DynamicJiggle      + the turn jiggle: |turn rate| / 400 of its clip, a state that stays after the turn
//   Sighted            the same with its own clips and dampers: turn +-300, look -280 / +400
// hkbDampingModifier (0x141fcb1d0) runs once a graph update: e = raw - out, sum += e, out += kI sum + kP e + kD (e - last).
// Its raw is the mouse's counts this frame / fMouseHeadingNormalizeMax 20, at most 1 (PlayerControls::ProcessLookInput
// 0x140f437f0), x 100 (0x140f63f90). Fallout 4's lean so changes with the frame rate; here it runs at 60 a second always.
// Not here: ReactiveJiggle (after a shot, a crouch), the constant-motion clip (the gun's idle breathing: New Vegas's idle
// has its own).
#pragma once
#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace f4fp
{
struct Tf
{
    float T[3] = {0, 0, 0}, q[4] = {0, 0, 0, 1};  // place, turn (x y z w)
};
inline void QMul(const float* a, const float* b, float* o)
{
    float r[4] = {a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
                  a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]};
    memcpy(o, r, sizeof r);
}
inline void QRot(const float* q, const float* v, float* o)
{
    float t[3] = {2 * (q[1] * v[2] - q[2] * v[1]), 2 * (q[2] * v[0] - q[0] * v[2]), 2 * (q[0] * v[1] - q[1] * v[0])};
    float r[3] = {v[0] + q[3] * t[0] + q[1] * t[2] - q[2] * t[1], v[1] + q[3] * t[1] + q[2] * t[0] - q[0] * t[2],
                  v[2] + q[3] * t[2] + q[0] * t[1] - q[1] * t[0]};
    memcpy(o, r, sizeof r);
}
inline Tf Mul(const Tf& a, const Tf& b)
{
    Tf o;
    QRot(a.q, b.T, o.T);
    for (int i = 0; i < 3; ++i)
        o.T[i] += a.T[i];
    QMul(a.q, b.q, o.q);
    return o;
}
inline Tf Inv(const Tf& a)
{
    Tf o;
    o.q[0] = -a.q[0], o.q[1] = -a.q[1], o.q[2] = -a.q[2], o.q[3] = a.q[3];
    float n[3] = {-a.T[0], -a.T[1], -a.T[2]};
    QRot(o.q, n, o.T);
    return o;
}
inline Tf Lerp(const Tf& a, const Tf& b, float w)
{
    Tf o;
    float d = 0, n = 0;
    for (int i = 0; i < 4; ++i)
        d += a.q[i] * b.q[i];
    for (int i = 0; i < 4; ++i)
    {
        o.q[i] = a.q[i] * (1 - w) + (d < 0 ? -b.q[i] : b.q[i]) * w;
        n += o.q[i] * o.q[i];
    }
    n = n > 0 ? 1 / sqrtf(n) : 1;
    for (int i = 0; i < 4; ++i)
        o.q[i] *= n;
    for (int i = 0; i < 3; ++i)
        o.T[i] = a.T[i] + (b.T[i] - a.T[i]) * w;
    return o;
}
inline float Smooth(float u)
{
    u = u < 0 ? 0 : u > 1 ? 1 : u;
    return u * u * (3 - 2 * u);
}

struct Frame
{
    Tf cam, com, gun;
    float fov = 0;
};
inline Frame Lerp(const Frame& a, const Frame& b, float w)
{
    if (w <= 0)
        return a;
    if (w >= 1)
        return b;
    Frame o;
    o.cam = Lerp(a.cam, b.cam, w), o.com = Lerp(a.com, b.com, w), o.gun = Lerp(a.gun, b.gun, w);
    o.fov = a.fov + (b.fov - a.fov) * w;
    return o;
}

struct Clip
{
    int hint = 0;
    float dur = 0;
    std::vector<Frame> f;  // 30 a second; a tail that holds still is left out
    Frame At(float t) const
    {
        float x = t < 0 ? 0 : t * 30.f;
        size_t i = (size_t)x;
        if (i + 1 >= f.size())
            return f.back();
        return Lerp(f[i], f[i + 1], x - i);
    }
    Frame Loop(float t) const { return At(dur > 0 ? fmodf(t, dur) : 0); }
};

enum ClipId
{
    kIdle, kIdleS, kDown, kRun, kRunDown, kWalkS, kSprint, kMelee,
    kTurnL, kTurnR, kLookU, kLookD, kTurnLS, kTurnRS, kLookUS, kLookDS, kJigL, kJigR,
    kJumpStart, kJumpFall, kJumpLand, kWobble, kClips
};
const char* const kNames[kClips] = {
    "IdleReady", "IdleSighted", "IdleGunDown", "RunForwardReady", "RunGunDown", "WalkForwardSighted", "Sprint", "Melee",
    "TurnLeftReadyAdd", "TurnRightReadyAdd", "PitchUpReadyAdd", "PitchDownReadyAdd", "TurnLeftSightedAdd",
    "TurnRightSightedAdd", "PitchUpSightedAdd", "PitchDownSightedAdd", "TurnLeftJiggleAdd", "TurnRightJiggleAdd",
    "JumpStartAdd", "JumpFallAdd", "JumpLandAdd", "IdleSightedWobble"
};

struct Family
{
    Clip c[kClips];
    float bashHit = 0, bashFree = 0;    // seconds into the bash: its hit, and when the gun may fire again (0: no clip)
    std::map<std::string, Clip> other;  // the staggers and what else the table holds
    bool Ok() const { return !c[kIdle].f.empty() && !c[kIdleS].f.empty(); }
};

struct Table
{
    std::map<std::string, Family> fam;
    std::map<std::string, std::string> cls;  // weapon class -> family
    int clips = 0;
    bool Load(const char* path)
    {
        FILE* f = fopen(path, "r");
        if (!f)
            return false;
        char line[1024];
        Clip* cur = nullptr;
        while (fgets(line, sizeof line, f))
        {
            line[strcspn(line, "\r\n")] = 0;
            if (line[0] == 'f' && line[1] == '\t' && cur)
            {
                float v[22];
                int n = 0;
                for (char *s = line + 2, *e; n < 22; s = e, ++n)
                {
                    v[n] = strtof(s, &e);
                    if (e == s)
                        break;
                }
                if (n < 22)
                    continue;
                Frame r;
                Tf* p[3] = {&r.cam, &r.com, &r.gun};
                for (int k = 0; k < 3; ++k)
                    memcpy(p[k]->T, v + 7 * k, 12), memcpy(p[k]->q, v + 7 * k + 3, 16);
                r.fov = v[21];
                cur->f.push_back(r);
                continue;
            }
            std::vector<std::string> w;
            for (char* s = line;;)
            {
                char* t = strchr(s, '\t');
                w.emplace_back(s, t ? t - s : strlen(s));
                if (!t)
                    break;
                s = t + 1;
            }
            if (w[0] == "class" && w.size() >= 3)
                cls[w[1]] = w[2];
            else if (w[0] == "bash" && w.size() >= 4)
                fam[w[1]].bashHit = (float)atof(w[2].c_str()), fam[w[1]].bashFree = (float)atof(w[3].c_str());
            else if (w[0] == "clip" && w.size() >= 6)
            {
                Family& a = fam[w[1]];
                cur = nullptr;
                for (int i = 0; i < kClips; ++i)
                    if (w[2] == kNames[i])
                        cur = &a.c[i];
                if (!cur)
                    cur = &a.other[w[2]];
                *cur = Clip();
                cur->hint = atoi(w[3].c_str());
                cur->dur = (float)atof(w[4].c_str());
                ++clips;
            }
        }
        fclose(f);
        return clips > 0;
    }
    const Family* Of(const std::string& weaponClass) const
    {
        auto c = cls.find(weaponClass);
        auto f = c == cls.end() ? fam.end() : fam.find(c->second);
        return f == fam.end() || !f->second.Ok() ? nullptr : &f->second;
    }
};

inline void AddTo(Tf& b, const Tf& d, int hint, float w)
{
    const Tf none;
    Tf x = Lerp(none, d, w);
    b = hint == 1 ? Mul(x, b) : Mul(b, x);
}
// an additive clip's frame on a pose
inline void Add(Frame& p, const Clip& c, const Frame& d, float w)
{
    if (w <= 0 || c.f.empty())
        return;
    AddTo(p.cam, d.cam, c.hint, w);
    AddTo(p.com, d.com, c.hint, w);
    AddTo(p.gun, d.gun, 2, w);
}

struct Damper
{
    float kP, kI, kD, out = 0, sum = 0, last = 0;
    Damper(float p, float i, float d) : kP(p), kI(i), kD(d) {}
    void Step(float raw)
    {
        float e = raw - out;
        sum += e;
        out += kI * sum + kP * e + kD * (e - last);
        last = e;
    }
};
// a two-state transition: from where the weight is, over the new state's time
struct Fade
{
    float w = 0, from = 0, t = 9;
    bool on = false;
    void Step(float dt, bool to, float in, float out)
    {
        if (to != on)
            on = to, from = w, t = 0;
        t += dt;
        float d = on ? in : out;
        w = from + ((on ? 1.f : 0.f) - from) * (d > 0 ? Smooth(t / d) : 1.f);
    }
};

struct Input
{
    float turn = 0, look = 0;     // the view's turn (right +) and look (up +), degrees a second
    float speed = 0;              // on the ground, units a second
    float vz = 0;                 // up +
    float sights = 0;             // 0 .. 1, the sights' own transition
    bool moving = false, sprint = false, gunDown = false, air = false, jumped = false, attack = false;
    bool bob = true;              // the view gets the stride's and the sprint's motion
    bool jumpView = false;        // the view turned by the jump and landing clips too, as Fallout 4's camera is
    float wobble = 0;             // the crippled arms' sway, 0 .. 1 (AimCrippleWobble; the scope's own is scope.h's)
    bool sway = true;             // the lean, the jiggle and the stride (off: only the held poses and the jump)
};
struct Output
{
    float R[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};  // the gun's turn in the view (x right, y forward, z up), about the gun
    float T[3] = {0, 0, 0};                    // and its move, units
    float fov = 0;                             // added to the field of view, degrees
    // the view's own motion in the clips (their Camera bone): the stride, a sprint, a bash. Row major, x right, y forward, z up
    float vR[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}, vT[3] = {0, 0, 0};
    float stride = 0;                          // how much of the arms' own bob is Fallout 4's now (0 .. 1)
};

const float kCountsPerDegree = 8.82f;  // the mouse at Fallout 4's default sensitivity: 0.1134 degrees a count (measured)

inline Tf GunInView(const Frame& f) { return Mul(Inv(f.cam), Mul(f.com, f.gun)); }
inline void ToView(const float* q, float* m)  // a turn in the node's axes (x right, y down... z back) -> the view's 3x3
{
    float x = q[0], y = -q[2], z = q[1], w = q[3];
    float r[9] = {1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w),
                  2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w),
                  2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)};
    memcpy(m, r, sizeof r);
}

struct Layer
{
    const Family* fam = nullptr;
    Damper turn{.1f, .005f, -.01f}, look{.1f, .005f, -.02f}, turnS{.2f, .015f, -.1f}, lookS{.2f, .015f, -.1f};
    float acc = 0, since = 0, turned = 0, looked = 0;  // to the dampers' next step
    float tTurn[2] = {-1, -1}, tLook[2] = {-1, -1};  // the clips' time since they got weight ([right, left], [up, down])
    int jig = 0;                                     // the jiggle's side: 0 none yet, 1 right, -1 left
    bool jigFromOther = false;
    float jigT = -1, jigIn = 9;
    Fade loco, locoDown, locoS, down, sprint;
    float phase = 0, phaseDown = 0, phaseS = 0, tSprint = 0;
    enum Jump { kNone, kStart, kFall, kLand };
    int jump = kNone;
    // the jump's transitions, newest first: one that starts while another runs blends from it, still running (Havok nests)
    struct Trans
    {
        int to;
        float dur, t;
    } jq[4] = {};
    int jn = 0;
    float jw[4] = {1, 0, 0, 0}, jt[4] = {0, 0, 0, 0};
    bool wasAir = false;
    float airVz = 0;
    // a stagger playing, and how far in (fpanim.h starts it and keeps its time)
    const Clip* stag = nullptr;
    float stagT = 0;
    float tBash = -1;  // seconds into the bash clip, -1 none
    Fade bash;
    float tWobble = 0;  // the sway's loop
    // an item used by hand (useitem.h keeps its time): its clip, then the weapon's quick draw, both whole and from their first frame, as
    // the behaviour graph's EquipBehavior goes there and on (transitions of 0 s)
    const Clip *use = nullptr, *draw = nullptr;
    float useT = 0;
    static constexpr float kDrawOut = .1f;  // the draw ends in the ready pose: only what else plays comes back over this
    float UseW() const { return !use || (useT >= use->dur && !draw) ? 0 : draw ? fminf(1, fmaxf(0, (use->dur + draw->dur - useT) / kDrawOut)) : 1; }
    Frame UseAt() const { return useT < use->dur ? use->At(useT) : draw->At(useT - use->dur); }

    void Bash()
    {
        if (fam && !fam->c[kMelee].f.empty())
            tBash = 0, bash.on = false;  // a bash after a bash blends in again
    }
    void Use(const Family* f)
    {
        if (f == fam)
            return;
        *this = Layer();
        fam = f;
    }
    void Go(int to, float dur)
    {
        if (jump == to)
            return;
        memmove(jq + 1, jq, 3 * sizeof jq[0]);
        jq[0] = {to, dur, 0};
        jn = jn < 4 ? jn + 1 : 4;
        jump = to;
        jt[to] = 0;
    }
    const Clip* Other(const char* name) const
    {
        if (!fam)
            return nullptr;
        auto i = fam->other.find(name);
        return i != fam->other.end() && !i->second.f.empty() ? &i->second : nullptr;
    }
    // what a stagger clip does to the view itself at T seconds: its turn (row major, x right, y forward, z up) and move
    void View(const Clip& s, float t, bool sights, float* R, float* T) const
    {
        const Tf b = fam->c[sights ? kIdleS : kIdle].f[0].cam;
        Tf a = b;
        AddTo(a, s.At(t).cam, s.hint, 1);
        Tf v = Mul(Inv(b), a);
        ToView(v.q, R);
        T[0] = v.T[0], T[1] = -v.T[2], T[2] = v.T[1];
    }

    // the sighted wobble's turn of the view T seconds into its loop, at weight 1 (scope.h)
    bool Wobble(float t, float* R) const
    {
        if (!fam || fam->c[kWobble].f.empty())
            return false;
        const Clip& s = fam->c[kWobble];
        Tf a = fam->c[kIdleS].f[0].cam;
        AddTo(a, s.Loop(t).cam, s.hint, 1);
        ToView(Mul(Inv(fam->c[kIdleS].f[0].cam), a).q, R);
        return true;
    }

    void Offsets(Frame& p, float turnV, float lookV, float tw, float lu, float ld, int tl, int tr, int up, int dn) const
    {
        const Clip *a = &fam->c[turnV > 0 ? tr : tl], *b = &fam->c[lookV > 0 ? up : dn];
        if (!a->f.empty())
            Add(p, *a, a->At(tTurn[turnV > 0 ? 0 : 1]), fminf(1.f, fabsf(turnV) / tw));
        if (!b->f.empty())
            Add(p, *b, b->At(tLook[lookV > 0 ? 0 : 1]), fminf(1.f, fabsf(lookV) / (lookV > 0 ? lu : ld)));
    }

    Output Step(float dt, const Input& in)
    {
        Output o;
        if (!fam)
            return o;
        const Clip* c = fam->c;
        // the dampers, 60 a second, on what the view turned since their last step
        since += dt, turned += in.turn * dt, looked += in.look * dt;
        int n = (int)(acc += dt * 60);
        if (n > 0)
        {
            acc -= n;
            float raw[2] = {turned / since / 60 * kCountsPerDegree / 20, looked / since / 60 * kCountsPerDegree / 20};
            since = turned = looked = 0;
            for (float& r : raw)
                r = 100 * (in.sway ? r < -1 ? -1 : r > 1 ? 1 : r : 0);
            for (; n > 0; --n)
            {
                turn.Step(raw[0]), look.Step(raw[1]);
                turnS.Step(raw[0]), lookS.Step(raw[1]);
            }
        }
        const float eps = 1e-3f;
        for (int s = 0; s < 2; ++s)
        {
            float v = s ? -turn.out : turn.out, u = s ? -look.out : look.out;
            float before = tTurn[s];
            tTurn[s] = v > eps ? before < 0 ? 0 : before + dt : -1;
            tLook[s] = u > eps ? tLook[s] < 0 ? 0 : tLook[s] + dt : -1;
            // the turn clips' own triggers start the jiggle: the right one 0.034 s in, the left one 0.033 s before its end
            float trig = s ? c[kTurnL].dur - .033f : .034f;
            int side = s ? -1 : 1;
            if (before >= 0 && before < trig && tTurn[s] >= trig && jig != side)
                jigFromOther = jig != 0, jig = side, jigT = 0, jigIn = 0;
        }
        // what the player does
        loco.Step(dt, in.moving && !in.air, .25f, .5f);
        locoDown.Step(dt, in.moving && !in.air, .5f, .5f);
        locoS.Step(dt, in.moving && !in.air, .25f, .25f);
        down.Step(dt, in.gunDown, .25f, .25f);
        // the bash: 0.167 s in, back over 0.25 s from AttackEnd (0.2 s before the clip's end); a shot ends it at once
        if (tBash >= 0)
        {
            if (tBash > 0)
                tBash += dt;
            else
                tBash = 1e-4f;
            if (in.attack || tBash > c[kMelee].dur + .1f)
                tBash = -1, bash = Fade();
        }
        bash.Step(dt, tBash >= 0 && tBash < c[kMelee].dur - .2f, .167f, .25f);
        const bool bashing = bash.on;
        if (in.attack && sprint.on)
            sprint.w = 0, sprint.on = false, sprint.t = 9;
        const bool run = in.sprint && !in.attack && !bashing;
        if (run && !sprint.on && sprint.w <= 0)
            tSprint = 0;
        sprint.Step(dt, run, .25f, .25f);
        tSprint += dt;
        // the run clip plays at 0.2 / 0.5 / 1 of its speed at 0 / 50 / 200 units a second: three in step, so the cycle's
        // length is what is blended
        auto rate = [](float v, float v0, float v1, float r0, float r1) {
            float w = (v - v0) / (v1 - v0);
            w = w < 0 ? 0 : w > 1 ? 1 : w;
            return 1 / ((1 - w) / r0 + w / r1);
        };
        if (!in.air)
        {
            phase += dt * (in.speed < 50 ? rate(in.speed, 0, 50, .2f, .5f) : rate(in.speed, 50, 200, .5f, 1));
            phaseDown += dt * rate(in.speed, 0, 100, .5f, 1);
            phaseS += dt * rate(in.speed, 0, 150, .5f, 1);
        }
        // the jump: IDLE records' gates (falling -350, landing -200; v2/review/PLAYER.md D4). A drop with no jump falls and
        // lands the same (Fallout 4's own take f4jump1, its 250-unit drop)
        if (in.air && !wasAir && in.jumped)
            Go(kStart, .25f), Go(kFall, 1.f);  // the start clip's own trigger at its first frame is "jumpFall"
        if (in.air && in.vz < -350 && !in.attack)
            Go(kFall, .5f);
        if (in.air)
            airVz = in.vz < airVz ? in.vz : airVz;
        if (!in.air && wasAir)
        {
            if (airVz <= -200)
                Go(kLand, .1f);
            else
                Go(kNone, .25f);
            airVz = 0;
        }
        if (jump == kLand && jt[kLand] >= .8f)
            Go(kNone, .25f);
        wasAir = in.air;
        float left = 1;
        memset(jw, 0, sizeof jw);
        for (int i = 0; i < jn; ++i)
        {
            jq[i].t += dt;
            float w = Smooth(jq[i].t / jq[i].dur);
            jw[jq[i].to] += left * w;
            left *= 1 - w;
            if (w >= 1)
                jn = i + 1;
        }
        jw[kNone] += left;
        for (float& x : jt)
            x += dt;
        // the jiggle's weight and time (its clip plays once from when it gets weight, then holds)
        float jigW = 0;
        if (jig && in.sway)
        {
            jigW = jig * in.turn / 400;
            jigW = jigW < 0 ? 0 : jigW > 1 ? 1 : jigW;
            jigIn += dt;
            jigT = jigW <= 0 && jigIn > .25f ? -1 : jigT < 0 ? 0 : jigT + dt;
            jigW *= Smooth(jigIn / (jigFromOther ? .5f : .25f));
        }
        tWobble = in.wobble > 0 ? tWobble + dt : 0;
        auto over = [&](Frame& p, bool view) {
            // GunCombatRootCrippledBlend: the sighted wobble's clip over whatever the gun does
            if (in.wobble > 0 && !c[kWobble].f.empty())
                Add(p, c[kWobble], c[kWobble].Loop(tWobble), in.wobble);
            if (view && !in.jumpView)
                return;
            if (jw[kStart] > 0 && !c[kJumpStart].f.empty())
                Add(p, c[kJumpStart], c[kJumpStart].Loop(jt[kStart]), jw[kStart]);
            if (jw[kFall] > 0 && !c[kJumpFall].f.empty())
                Add(p, c[kJumpFall], c[kJumpFall].At(jt[kFall]), jw[kFall]);
            if (jw[kLand] > 0 && !c[kJumpLand].f.empty())
                Add(p, c[kJumpLand], c[kJumpLand].At(jt[kLand]), jw[kLand]);
            if (stag && !view)  // the view's share of a stagger: View
                Add(p, *stag, stag->At(stagT), 1);
            const Clip& j = c[jig > 0 ? kJigR : kJigL];
            if (jigW > 0 && !j.f.empty())
                Add(p, j, j.At(jigT), jigW);
        };
        auto held = [&](int id, int instead) -> const Clip& { return c[id].f.empty() ? c[instead] : c[id]; };
        auto pose = [&](Frame p, const Frame& rest, float* q, float* t) {
            Tf g = GunInView(p), g0 = GunInView(rest);
            float i0[4] = {-g0.q[0], -g0.q[1], -g0.q[2], g0.q[3]};
            QMul(g.q, i0, q);
            for (int i = 0; i < 3; ++i)
                t[i] = g.T[i] - g0.T[i];
        };
        const Frame &r0 = c[kIdle].f[0], &rS = c[kIdleS].f[0];
        // VIEW: the frame the view's own motion is read from: the stride counts there with the lean and the jiggle off, too
        auto ready = [&](bool view) {
            const float k = (view ? in.bob : in.sway) ? 1.f : 0.f, run = view && !in.bob ? 0.f : sprint.w;
            Frame p = Lerp(r0, held(kRun, kIdle).Loop(phase), loco.w * k);
            Frame d = Lerp(held(kDown, kIdle).f[0], held(kRunDown, c[kDown].f.empty() ? kIdle : kDown).Loop(phaseDown), locoDown.w * k);
            p = Lerp(p, d, down.w);
            Offsets(p, turn.out, look.out, 800, 800, 800, kTurnL, kTurnR, kLookU, kLookD);
            if (run > 0 && !c[kSprint].f.empty())
                p = Lerp(p, c[kSprint].Loop(tSprint), run);
            if (bash.w > 0 && tBash >= 0)
                p = Lerp(p, c[kMelee].At(tBash), bash.w);
            if (UseW() > 0)
                p = Lerp(p, UseAt(), UseW());
            over(p, view);
            return p;
        };
        auto aimed = [&](bool view) {
            Frame p = Lerp(rS, held(kWalkS, kIdleS).Loop(phaseS), (view ? in.bob : in.sway) ? locoS.w : 0.f);
            Offsets(p, turnS.out, lookS.out, 300, 400, 280, kTurnLS, kTurnRS, kLookUS, kLookDS);
            if (bash.w > 0 && tBash >= 0)
                p = Lerp(p, c[kMelee].At(tBash), bash.w);
            if (UseW() > 0)
                p = Lerp(p, UseAt(), UseW());
            over(p, view);
            return p;
        };
        Tf hip, sight, vh, vs;
        if (in.sights < 1)
        {
            Frame p = ready(false);
            o.fov = p.fov * (1 - in.sights);
            pose(p, r0, hip.q, hip.T);
            vh = Mul(Inv(r0.cam), ready(true).cam);
        }
        if (in.sights > 0)
        {
            pose(aimed(false), rS, sight.q, sight.T);
            vs = Mul(Inv(rS.cam), aimed(true).cam);
        }
        auto mix = [&](const Tf& a, const Tf& b) { return in.sights <= 0 ? a : in.sights >= 1 ? b : Lerp(a, b, in.sights); };
        Tf g = mix(hip, sight), v = mix(vh, vs);
        ToView(g.q, o.R);
        o.T[0] = g.T[0], o.T[1] = -g.T[2], o.T[2] = g.T[1];
        ToView(v.q, o.vR);
        o.vT[0] = v.T[0], o.vT[1] = -v.T[2], o.vT[2] = v.T[1];
        o.stride = (in.sway ? loco.w : 0.f) * (1 - sprint.w) + sprint.w;
        return o;
    }
};
}  // namespace f4fp
