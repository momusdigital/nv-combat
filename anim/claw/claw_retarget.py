#!/usr/bin/env python3
"""claw_retarget.py [CLIP ...] : a Fallout 4 deathclaw clip on New Vegas's deathclaw skeleton, offline, with numbers.

Reads the player's own files (extracted into the work folder, never in git): skeleton.nif, F4 clips as .hkx + .glb.
Writes OUT/<clip>.kf (from the template h2h clip), reads the .kf back, and measures the file it wrote:
  slide   how far a planted foot drifts over the ground during a contact (units), F4's own clip beside ours
  head, claw   the joint's path against F4's path x the hip ratio (rms, units), as is and with the constant offset out
  low     the lowest toe, finger and tail joint against its own rest height
Method (as anim/tp_build.py for people): the turn away from F4's reference pose put on the NV bind pose, then a swing
so the bone points where F4's bone points. New here: the deathclaw's bone map, a leg IK that puts the ball of the foot on
F4's path x scale, so the contacts hold when the root motion has the same scale. The arms keep F4's own angles: New Vegas's are
longer beside the hips (1.2 to 1.3 times), so a claw that would go into the ground is lifted clear, the elbow bending.
(Until 26 Dec 2026 the claws were put on F4's path x scale altogether: the elbows folded in under the chest, 50 apart in the
run beside New Vegas's own 106 and F4's 96, and the creator saw a slim deathclaw with pinched shoulders. CLAW_PINCH=1 has it back.)
F4's claw tips (the farthest vertex each last finger joint of Deathclaw.nif carries) come from f4tips.json (v2/design/claw/f4tips.py).
Env: CLAW (work folder)."""
import glob, json, math, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from nvskel import skel, load, nm
from kfsample import Channel, block_name
from build_crawl import make_interp
from fk import m_to_q
from tp_glbclip import Clip
import tp_hkxref as X
B = os.environ.get("CLAW", os.path.expanduser("~/nvc2/work/claw"))
NV = B + "/nv/Fallout_-_Meshes/meshes/creatures/deathclaw/"
F4 = B + "/f4/Meshes/Actors/Deathclaw/Animations/"
OUT = B + "/out/"
PINCH = os.environ.get("CLAW_PINCH") == "1"
OLDHAND = os.environ.get("CLAW_OLDHAND") == "1"  # until 27 Dec 2026 the claws followed F4's second finger joint and stood straight out
# NV bone: (F4 bone that turns it, F4 joint it points at, NV joint that points)
MAP = {"NonAccum": ("COM", None, None), "Pelvis": ("Pelvis", None, None),
       "Spine": ("SpineRoot", "Spine01", "Spine1"), "Spine1": ("Spine01", "Spine02", "Spine2"),
       "Spine2": ("Spine02", "SpineControl", "Neck"), "Neck": ("NeckRoot", "Neck01", "Neck1"),
       "Neck1": ("Neck01", "Head", "Head"), "Head": ("Head", None, None), "Ponytail1": ("LBrow", None, None),
       "Ponytail2": ("RBrow", None, None), "Ponytail3": ("Jaw", None, None)}
for i in range(6):
    MAP["Tail" + (str(i) if i else "")] = ("Tail%d" % (i + 1), "Tail%d" % (i + 2), "Tail%d" % (i + 1) if i < 5 else None)
for s in "LR":
    MAP.update({s + " Clavicle": (s + "ArmClavicle", None, None),
                s + " UpperArm": (s + "ArmUpperArm", s + "ArmForeArm", s + " Forearm"),
                s + " Forearm": (s + "ArmForeArm", s + "ArmHand", s + " Hand"),
                s + " Hand": (s + "ArmHand", s + "ArmMiddle1", s + " Finger2"),
                s + " Thigh": (s + "Thigh", s + "Calf", s + " Calf"), s + " Calf": (s + "Calf", s + "Foot", s + " Foot"),
                s + " Foot": (s + "Foot", s + "Toe1", s + " Toe1")})
    for k, f in enumerate(("Thumb", "Index", "Middle", "Ring", "Pinky")):
        # F4's fingers have a joint more: its claw is on the third (the thumb's on the second)
        last = "2" if f == "Thumb" else "3"
        MAP[s + " Finger%d" % k] = (s + "Arm%s1" % f, s + "Arm%s%s" % (f, last), s + " Finger%d1" % k)
        MAP[s + " Finger%d1" % k] = (s + "Arm%s%s" % (f, last), None, None)
    for a, b in ((0, 4), (1, 3), (2, 2)):  # NV Toe0 is the outer toe, F4 LToe4 is
        MAP[s + " Toe%d" % a] = (s + "Toe1", s + "Toe%d" % b, s + " Toe%d1" % a)
        MAP[s + " Toe%d1" % a] = (s + "Toe%d" % b, None, None)
MAP = {"Bip01 " + k: (a, b, "Bip01 " + c if c else None) for k, (a, b, c) in MAP.items()}


def unit(v): return v / (np.linalg.norm(v) + 1e-12)
def swing(a, b):
    a, b = unit(a), unit(b); v = np.cross(a, b); c = float(a @ b)
    if c < -0.9999: raise ValueError("opposite")
    K = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]]); return np.eye(3) + K + K @ K / (1 + c)


def claw_tips(rest):
    """the claws reach past the last joint: for each last finger, toe and tail joint, the farthest vertex of deathclaw.nif it
    carries (weight over .5), in the joint's own frame"""
    from claw_skin import shapes
    s = max(shapes(NV + "deathclaw.nif"), key=lambda x: len(x[2])); out = {}
    for b, B, ws in zip(s[4], s[5], s[6]):
        if any(k in b for k in ("Finger", "Toe", "Tail5")) and (b[-1] == "1" and b[-2].isdigit() or b.endswith("Tail5")):
            i = [e[0] for e in ws if e[1] > .5]
            if i: P = (s[2][i] @ B.T); out[b] = P[np.argmax(np.linalg.norm(P[:, :3], axis=1))]
    return out


def skin_of(names):
    """each bone's own share of deathclaw.nif's skin (weight over .5), in the bone's frame"""
    global SKIN
    if SKIN is None:
        from claw_skin import shapes
        s = max(shapes(NV + "deathclaw.nif"), key=lambda x: len(x[2])); SKIN = {}
        for b, B, ws in zip(s[4], s[5], s[6]):
            i = [e[0] for e in ws if e[1] > .5]
            if i: SKIN[b] = s[2][i] @ B.T
    return {n: SKIN[n] for n in names if n in SKIN}
SKIN = None


class Claw:
    def __init__(self, clip, scale=None):
        self.order, self.par, self.loc, self.rest, _ = skel(NV + "skeleton.nif")
        self.c = Clip(F4 + clip + ".glb"); self.ref = X.samples(F4 + clip + ".hkx")
        self.r4 = self.c.world(0, rest=True); self.T = float(self.c.duration)
        self.s = scale or self.rest["Bip01 Pelvis"][2, 3] / self.r4["Pelvis"][2, 3]
        self.tip = claw_tips(self.rest); self.short = 0.0; self.maxik = 0.0; self.shortarm = 0.0; self.maxarm = 0.0
        self.skin = skin_of(self.order)
        self.tip4 = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "f4tips.json")))
    def root(self, t):
        return X.at(self.ref, t) if self.ref and len(self.ref[2]) > 1 else np.zeros(4)
    def children(self, n): return [k for k in self.order if self.par[k] == n]
    def ball(self, W, s): return np.mean([W["Bip01 %s Toe%d" % (s, k)][:3, 3] for k in range(3)], 0)
    def sub(self, W, n, M):
        """W[n] becomes M; everything under it is carried along"""
        D = M @ np.linalg.inv(W[n]); st = [n]
        while st:
            k = st.pop(); W[k] = D @ W[k]; st += self.children(k)
    def pose(self, t, ik=True, lift=True):
        f = self.c.world(t); W = {}
        for n in self.order:
            M = (W[self.par[n]] if self.par[n] else np.eye(4)) @ self.loc[n]
            if n in MAP:
                a, b, cn = MAP[n]; D = f[a][:3, :3] @ self.r4[a][:3, :3].T; R = D @ self.rest[n][:3, :3]
                if b and cn:
                    d4 = f[b][:3, 3] - f[a][:3, 3]; d0 = D @ (self.rest[cn][:3, 3] - self.rest[n][:3, 3]); R = swing(d0, d4) @ R
                if not OLDHAND and n.endswith("Hand"): R = self.palm(f, n, R)
                if not OLDHAND and " Finger" in n: R = self.finger(W, f, n, M)
                M = M.copy(); M[:3, :3] = R
                if n.endswith("Clavicle") and not PINCH: self.shoulder(W, f, n, M)
            if n == "Bip01 NonAccum":
                M[:3, 3] = self.rest[n][:3, 3] + (f["COM"][:3, 3] - self.r4["COM"][:3, 3]) * self.s
            W[n] = M
        if ik:
            for s in "LR": self.leg(W, f, s, lift)
            if self.tip4 and (lift or PINCH):
                for s in "LR": self.arm(W, f, s)
            if lift: self.floor(W)
        return W, f
    def poses(self, ts, loop=False, wide=1.6):
        """the poses at ts, evenly apart. What keeps skin out of the ground comes and goes within a frame, and the claws twitched: each
        bone's turn from the pose without it is eased over a few frames"""
        A = [self.pose(t, lift=False)[0] for t in ts]; B = [self.pose(t)[0] for t in ts]
        for _ in range(4):  # what easing left under the ground is taken out again, and eased
            A = self.ease(A, B, loop, wide); B = [{k: v.copy() for k, v in W.items()} for W in A]
            for W in B: self.floor(W)
        return A
    def ease(self, A, B, loop, wide):
        n = len(A); r = int(4 * wide) + 1
        k = np.exp(-.5 * (np.arange(-r, r + 1) / wide) ** 2); k /= k.sum(); L = lambda W, b: np.linalg.inv(W[self.par[b]]) @ W[b]
        ix = [[(i + j) % (n - 1) if loop else min(max(i + j, 0), n - 1) for j in range(-r, r + 1)] for i in range(n)]; fix = {}
        for b in self.order:
            if b not in MAP or self.par[b] is None: continue
            C = np.array([(L(y, b) @ np.linalg.inv(L(x, b)))[:3, :3] for x, y in zip(A, B)])
            if np.abs(C - np.eye(3)).max() < 1e-5: continue
            q = np.array([m_to_q(c) for c in C]); q *= np.where(q[:, :1] < 0, -1, 1)
            h = 3; q = np.array([q[min(i[r - h:r + h + 1], key=lambda j: q[j, 0])] for i in ix])  # the most it takes within three frames, so that easing leaves enough
            m = np.array([(q[i] * k[:, None]).sum(0) for i in ix]); fix[b] = m / np.linalg.norm(m, axis=1)[:, None]
        out = []
        for i, x in enumerate(A):
            W = {}
            for b in self.order:
                if self.par[b] is None: W[b] = x[b].copy(); continue
                M = L(x, b)
                if b in fix:
                    w, u, v, z = fix[b][i]; M[:3, :3] = np.array([[1-2*(v*v+z*z), 2*(u*v-z*w), 2*(u*z+v*w)], [2*(u*v+z*w), 1-2*(u*u+z*z), 2*(v*z-u*w)], [2*(u*z-v*w), 2*(v*z+u*w), 1-2*(u*u+v*v)]]) @ M[:3, :3]
                W[b] = W[self.par[b]] @ M
            out.append(W)
        return out
    def palm(self, f, n, R):
        """the hand's line is F4's; the palm rolled about it until the knuckles lie as F4's do (the two bind poses hold it 28 degrees apart)"""
        s = n.split()[1]; o = lambda k: R @ self.rest[n][:3, :3].T @ (self.rest["Bip01 %s Finger%d" % (s, k)][:3, 3] - self.rest[n][:3, 3])
        r = lambda k: f[s + "Arm" + k][:3, 3]; x = unit(r("Middle1") - r("Hand")); a, b = o(4) - o(1), r("Pinky1") - r("Index1")
        return swing(a - x * (a @ x), b - x * (b @ x)) @ R
    def finger(self, W, f, n, M):
        """held as the bone before it holds it at rest, then bent the shortest way until it, or its claw, points where F4's does"""
        a, b, cn = MAP[n]; p = self.par[n]; R = W[p][:3, :3] @ self.rest[p][:3, :3].T @ self.rest[n][:3, :3]
        if cn: return swing(R @ self.rest[n][:3, :3].T @ (self.rest[cn][:3, 3] - self.rest[n][:3, 3]), f[b][:3, 3] - f[a][:3, 3]) @ R
        return swing(R @ self.tip[n][:3], f[a][:3, :3] @ np.array(self.tip4[a])[:3]) @ R
    def shoulder(self, W, f, n, M):
        """the collarbone (New Vegas's is half as long) turned until the shoulder stands where F4's does beside its own chest, x the ratio
        of the shoulders' widths"""
        s = n.split()[1]; c4, c0, a4, a0 = "Spine02", "Bip01 Spine2", s + "ArmUpperArm", "Bip01 %s UpperArm" % s; r = lambda X, b: X[b][:3, 3]
        k = np.linalg.norm(r(self.rest, "Bip01 L UpperArm") - r(self.rest, "Bip01 R UpperArm")) / np.linalg.norm(r(self.r4, "LArmUpperArm") - r(self.r4, "RArmUpperArm"))
        D = f[c4][:3, :3] @ self.r4[c4][:3, :3].T; d = D.T @ (r(f, a4) - r(f, c4)) - (r(self.r4, a4) - r(self.r4, c4))
        Dn = W[c0][:3, :3] @ self.rest[c0][:3, :3].T; want = r(W, c0) + Dn @ (r(self.rest, a0) - r(self.rest, c0) + d * k)
        M[:3, :3] = swing((M @ self.loc[a0])[:3, 3] - M[:3, 3], want - M[:3, 3]) @ M[:3, :3]
    def floor(self, W, passes=6):
        """New Vegas's arms, toes and tail are longer beside the hips than F4's: where that puts a joint under the
        ground, the chain is turned up about its first joint just enough"""
        for x in "LR":
            self.sole(W, x)
            for k in range(3): self.up(W, "Bip01 %s Toe%d" % (x, k), ["Bip01 %s Toe%d" % (x, k), "Bip01 %s Toe%d1" % (x, k)], -1., passes)
            fingers = ["Bip01 %s Finger%d1" % (x, k) for k in range(5)]
            if self.tip4:  # the arm IK has the middle claw where F4 has it: each finger that is still under bends up alone
                for k in range(5): self.up(W, "Bip01 %s Finger%d" % (x, k), [fingers[k]], -1., passes)
            self.up(W, "Bip01 %s Hand" % x, ["Bip01 %s Finger%d" % (x, k) for k in range(5)] + fingers, -2., passes)
            self.up(W, "Bip01 %s Forearm" % x, ["Bip01 %s Hand" % x, "Bip01 %s Finger0" % x] + fingers, -2., passes)
            self.up(W, "Bip01 %s UpperArm" % x, ["Bip01 %s %s" % (x, k) for k in ("Forearm", "ForeTwist", "Hand")] + fingers, -2. if self.tip4 else 0., passes)
        self.up(W, "Bip01 Tail", ["Bip01 Tail%d" % k for k in range(1, 6)], 2., passes)
    def lowest(self, W, k):
        if k not in self.skin: return W[k][:3, 3]
        P = self.skin[k] @ W[k].T; return P[np.argmin(P[:, 2]), :3]
    def up(self, W, n, tips, z, passes):
        for _ in range(passes):
            at = lambda k: self.lowest(W, k)
            q = min((at(k) for k in tips), key=lambda v: v[2]); d = q - W[n][:3, 3]; h = np.linalg.norm(d[:2]); dz = z - q[2]
            if dz <= 0.01 or h < 1e-3: return
            L = np.linalg.norm(d); a = math.asin(max(-1, min(1, (d[2] + dz) / L))) - math.asin(max(-1, min(1, d[2] / L)))
            ax = np.array([d[1], -d[0], 0]) / h; c, si = math.cos(a), math.sin(a); K = np.array([[0, -ax[2], ax[1]], [ax[2], 0, -ax[0]], [-ax[1], ax[0], 0]])
            M = W[n].copy(); M[:3, :3] = (np.eye(3) + si * K + (1 - c) * K @ K) @ M[:3, :3]; self.sub(W, n, M); self.maxup = max(getattr(self, "maxup", 0), math.degrees(abs(a)))
    def leg(self, W, f, s, lift=True):
        H, K, A = ("Bip01 %s %s" % (s, k) for k in ("Thigh", "Calf", "Foot"))
        want = self.ball(self.rest, s) + (f[s + "Toe1"][:3, 3] - self.r4[s + "Toe1"][:3, 3]) * self.s
        a = want - (self.ball(W, s) - W[A][:3, 3])
        self.maxik = max(self.maxik, float(np.linalg.norm(a - W[A][:3, 3]))); self.short = max(self.short, self.reach(W, H, K, A, a))
        if lift: self.sole(W, s)
    def sole(self, W, s):
        H, K, A = ("Bip01 %s %s" % (s, k) for k in ("Thigh", "Calf", "Foot"))
        under = -1.5 - min(self.lowest(W, "Bip01 %s %s" % (s, k))[2] for k in ("Foot", "Toe0", "Toe1", "Toe2"))
        if under > 0: self.reach(W, H, K, A, W[A][:3, 3] + np.array([0, 0, min(under, 14.)]))  # the sole, not its joint, stays on the ground
    def claw4(self, f, s):
        """F4's middle claw tip in the root's frame, x scale"""
        b = s + "ArmMiddle3"; t = np.array(self.tip4[b]); return (f[b][:3, 3] + f[b][:3, :3] @ t) * self.s
    def claw(self, W, s):
        b = "Bip01 %s Finger21" % s; return (W[b] @ self.tip[b])[:3]
    def arm(self, W, f, s):
        H, K, A = ("Bip01 %s %s" % (s, k) for k in ("UpperArm", "Forearm", "Hand"))
        at, a4 = self.claw(W, s), self.claw4(f, s); a = a4 - (at - W[A][:3, 3])
        if not PINCH:
            z = min(a4[2], 6.0)  # clear of the ground, or as low as F4's own
            if at[2] >= z: return
            a = W[A][:3, 3] + np.array([0, 0, z - at[2]])
        self.maxarm = max(self.maxarm, float(np.linalg.norm(a - W[A][:3, 3]))); self.shortarm = max(self.shortarm, self.reach(W, H, K, A, a))
    def reach(self, W, H, K, A, a):
        """two-bone IK: joint A goes to a, its own turn kept, the middle joint in the plane it is in. Returns what is missing"""
        end = W[A][:3, :3].copy(); h, k, a0 = W[H][:3, 3], W[K][:3, 3], W[A][:3, 3]
        l1, l2 = np.linalg.norm(k - h), np.linalg.norm(a0 - k); d = np.linalg.norm(a - h); dm = max(min(d, (l1 + l2) * .999), abs(l1 - l2) * 1.001)
        u = unit(a - h); x = (l1 * l1 - l2 * l2 + dm * dm) / (2 * dm); y = math.sqrt(max(l1 * l1 - x * x, 0))
        u0 = unit(a0 - h); p = (k - h) - u0 * ((k - h) @ u0)
        if np.linalg.norm(p) < 1e-3: p = np.array([0, -1., 0])
        p = swing(u0, u) @ p if u0 @ u > -.99 else p; p = p - u * (p @ u); k2 = h + u * x + unit(p) * y; a2 = h + u * dm
        M = W[H].copy(); M[:3, :3] = swing(k - h, k2 - h) @ M[:3, :3]; self.sub(W, H, M)
        M = W[K].copy(); M[:3, :3] = swing(W[A][:3, 3] - W[K][:3, 3], a2 - W[K][:3, 3]) @ M[:3, :3]; self.sub(W, K, M)
        M = W[A].copy(); M[:3, :3] = end; self.sub(W, A, M); return abs(d - dm)


def write_kf(cl, name, out, fps=30):
    d = load(NV + "h2hattackforwardpower.kf"); q = d.roots[0]; n = max(2, round(cl.T * fps) + 1); ts = [cl.T * i / (n - 1) for i in range(n)]
    P = [cl.pose(t)[0] for t in ts]; done = set()
    for cb in q.controlled_blocks:
        b = block_name(cb); done.add(b)
        if b not in cl.rest: continue
        if b == "Bip01":
            tr = [(cl.root(t)[0] * cl.s, cl.root(t)[1] * cl.s, 0.0) for t in ts]; ro = []
            for t in ts:
                y = cl.root(t)[3]; Rz = np.array([[math.cos(y), -math.sin(y), 0], [math.sin(y), math.cos(y), 0], [0, 0, 1]])
                ro.append(m_to_q(Rz))
        else:
            # New Vegas's way: Bip01 carries the travel alone (flat, unturned), Bip01 NonAccum the hips' height and the quarter turn
            L = [W[b] if b == "Bip01 NonAccum" else np.linalg.inv(W[cl.par[b]]) @ W[b] for W in P]; tr = [tuple(M[:3, 3]) for M in L]; ro = [m_to_q(M[:3, :3]) for M in L]
        for i in range(1, len(ro)):
            if sum(x * y for x, y in zip(ro[i - 1], ro[i])) < 0: ro[i] = tuple(-x for x in ro[i])
        cb.interpolator = make_interp(ts, tr, ro, 1.0)
    q.start_time, q.stop_time = 0.0, cl.T; tk = q.text_keys; tk.num_text_keys = 2; tk.text_keys.update_size()
    for k, (t, v) in zip(tk.text_keys, ((0.0, b"start"), (cl.T, b"end"))): k.time, k.value = t, v
    with open(out, "wb") as f: d.write(f)
    return [b for b in cl.order if b in MAP and b not in done]


class Kf:
    """a written (or vanilla) kf posed on the skeleton"""
    def __init__(self, path, cl):
        self.cl = cl; self.q = load(path).roots[0]; self.ch = {block_name(cb): Channel(cb.interpolator) for cb in self.q.controlled_blocks if type(cb.interpolator).__name__ in ("NiTransformInterpolator", "NiBSplineCompTransformInterpolator", "NiBSplineTransformInterpolator")}
        self.T = self.q.stop_time - self.q.start_time
    def pose(self, t, root=True):
        W = {}
        for n in self.cl.order:
            M = self.cl.loc[n].copy(); c = self.ch.get(n)
            if c:
                p, r = c.translation(t), c.rotation(t)
                if r is not None:
                    w, x, y, z = r; M[:3, :3] = [[1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)], [2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)], [2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)]]
                if p is not None and abs(p[0]) < 1e30: M[:3, 3] = p
                if n == "Bip01" and not root: M[:2, 3] = 0
            W[n] = (W[self.cl.par[n]] if self.cl.par[n] else np.eye(4)) @ M
        return W


def contacts(z, v, h, vmax):
    out = []; run = []
    for i in range(len(z)):
        if z[i] < h and v[i] < vmax: run.append(i)
        else:
            if len(run) > 2: out.append(run)
            run = []
    if len(run) > 2: out.append(run)
    return out


def measure(name, n=121):
    cl = Claw(name); os.makedirs(OUT, exist_ok=True); miss = write_kf(cl, name, OUT + name + ".kf"); k = Kf(OUT + name + ".kf", cl); s = cl.s
    ts = np.linspace(0, cl.T, n); dt = ts[1]; F = [cl.c.world(t) for t in ts]; K = [k.pose(t) for t in ts]; Q = [cl.pose(t, ik=False)[0] for t in ts]
    Rt = np.array([cl.root(t) for t in ts])
    def rz(y): return np.array([[math.cos(y), -math.sin(y), 0], [math.sin(y), math.cos(y), 0], [0, 0, 1]])
    def w4(p, i): return rz(Rt[i, 3]) @ p + Rt[i, :3]
    print("%s  %.3f s, root (%.1f, %.1f) x %.3f, bones without a track in the template: %s" % (name, cl.T, Rt[-1, 0], Rt[-1, 1], s, miss))
    for side in "LR":
        a = np.array([w4(F[i][side + "Toe1"][:3, 3], i) for i in range(n)]); b = np.array([cl.ball(K[i], side) for i in range(n)])
        q = np.array([rz(Rt[i, 3]) @ cl.ball(Q[i], side) + Rt[i, :3] * s for i in range(n)])
        v = np.r_[0, np.linalg.norm(np.diff(a[:, :2], axis=0), axis=1)] / dt; v[0] = v[1]
        cs = contacts(a[:, 2], v, a[:, 2].min() + 4, max(60, .25 * np.linalg.norm(Rt[-1, :2]) / cl.T))
        sl = lambda p, c: float(np.max(np.linalg.norm(p[c, :2] - p[c[0], :2], axis=1)))
        print("  %s foot: contacts %s  drift F4 %s (x scale %s)  ours %s  without the leg IK %s | ball height in contact F4x%.2f %.1f  ours %.1f (rest %.1f)" % (
            side, [(round(float(ts[c[0]]), 2), round(float(ts[c[-1]]), 2)) for c in cs], [round(sl(a, c), 1) for c in cs], [round(float(sl(a, c) * s), 1) for c in cs],
            [round(sl(b, c), 1) for c in cs], [round(sl(q, c), 1) for c in cs], s, a[:, 2].min() * s, b[:, 2].min(), cl.ball(cl.rest, side)[2]))
    for lab, f4, nv in (("head", "Head", "Head"), ("L claw", "LArmMiddle2", "L Finger21"), ("R claw", "RArmMiddle2", "R Finger21"), ("tail end", "Tail6", "Tail5"), ("hips", "COM", "NonAccum")):
        a = np.array([w4(F[i][f4][:3, 3], i) for i in range(n)]) * s; b = np.array([K[i]["Bip01 " + nv][:3, 3] for i in range(n)]); e = b - a
        # shape: in the body's frame, offset out; and how big the swing is beside F4's
        ab = np.array([F[i][f4][:3, 3] for i in range(n)]) * s; ex = lambda p: np.linalg.norm(p.max(0) - p.min(0))
        bb = np.array([rz(Rt[i, 3]).T @ (b[i] - Rt[i, :3] * s) for i in range(n)])
        print("  %-8s error rms %5.1f max %5.1f, offset out: rms %4.1f max %4.1f; swing in the body's frame F4x%.2f %.1f ours %.1f" % (
            lab, np.sqrt((e**2).sum(1).mean()), np.linalg.norm(e, axis=1).max(), np.sqrt(((e - e.mean(0))**2).sum(1).mean()), np.linalg.norm(e - e.mean(0), axis=1).max(), s, ex(ab), ex(bb)))
    if cl.tip4:
        for side in "LR":
            a = np.array([w4(cl.claw4(F[i], side) / s, i) for i in range(n)]) * s; b = np.array([cl.claw(K[i], side) for i in range(n)]); e = np.linalg.norm(b - a, axis=1)
            ab = np.array([cl.claw4(F[i], side) for i in range(n)]); bb = np.array([rz(Rt[i, 3]).T @ (b[i] - Rt[i, :3] * s) for i in range(n)]); ex = lambda p: np.linalg.norm(p.max(0) - p.min(0))
            print("  %s claw tip error rms %.1f max %.1f; swing in the body's frame F4x%.2f %.1f ours %.1f; lowest F4 %.1f ours %.1f" % (side, np.sqrt((e**2).mean()), e.max(), s, ex(ab), ex(bb), ab[:, 2].min(), bb[:, 2].min()))
        print("  arm IK moved a wrist %.1f at most, arm out of reach by %.2f at most" % (cl.maxarm, cl.shortarm))
    lo = {}
    for lab, keys in (("toes", ["%s Toe%d1" % (x, y) for x in "LR" for y in range(3)]), ("fingers", ["%s Finger%d1" % (x, y) for x in "LR" for y in range(5)]), ("tail", ["Tail%d" % y for y in range(1, 6)])):
        lo[lab] = min(K[i]["Bip01 " + x][2, 3] for i in range(n) for x in keys)
    f4lo = min(F[i][x + "Toe%d" % y][2, 3] for i in range(n) for x in "LR" for y in (2, 3, 4)) * s
    lof = min(F[i][x + "Arm%s3" % y][2, 3] for i in range(n) for x in "LR" for y in ("Index", "Middle", "Ring", "Pinky")) * s; lot = min(F[i]["Tail%d" % y][2, 3] for i in range(n) for y in range(2, 8)) * s
    print("  F4 x scale, lowest: fingers %.1f, tail %.1f; ground fix turned a chain %.1f degrees at most" % (lof, lot, getattr(cl, "maxup", 0)))
    print("  lowest joint: toe tips %.1f (rest 0.6, F4's toe joints x scale %.1f), fingers %.1f, tail %.1f; leg IK moved an ankle %.1f at most, leg too short by %.2f" % (lo["toes"], f4lo, lo["fingers"], lo["tail"], cl.maxik, cl.short))
    return cl, k


BONES4 = [("COM", "SpineRoot"), ("SpineRoot", "Spine01"), ("Spine01", "Spine02"), ("Spine02", "NeckRoot"), ("NeckRoot", "Neck01"), ("Neck01", "Head"), ("Head", "Nose"), ("COM", "Tail1")] + \
    [("Tail%d" % i, "Tail%d" % (i + 1)) for i in range(1, 7)] + [(s + a, s + b) for s in "LR" for a, b in (("Thigh", "Calf"), ("Calf", "Foot"), ("Foot", "Toe1"), ("Toe1", "Toe2"), ("Toe1", "Toe3"), ("Toe1", "Toe4"), ("ArmClavicle", "ArmUpperArm"), ("ArmUpperArm", "ArmForeArm"), ("ArmForeArm", "ArmHand"), ("ArmHand", "ArmMiddle1"), ("ArmMiddle1", "ArmMiddle3"), ("ArmHand", "ArmThumb2"))]


def sheet(name, cl, k, vanilla=None, cols=8):
    from PIL import Image, ImageDraw
    w, h = 300, 300; rows = [("F4 x %.2f" % cl.s, 0), ("ours (.kf read back)", 1)] + ([("New Vegas %s" % vanilla, 2)] if vanilla else [])
    im = Image.new("RGB", (w * cols, h * len(rows) + 20), "white"); d = ImageDraw.Draw(im); van = Kf(NV + vanilla, cl) if vanilla else None
    nvb = [(cl.par[n], n) for n in cl.order if n.startswith("Bip01 ") and cl.par[n] not in (None, "Scene Root", "Bip01") and "wist" not in n and "Footsteps" not in n]
    for r, (lab, kind) in enumerate(rows):
        for c in range(cols):
            u = c / cols; ox, oy = w * c + w * .55, 20 + h * r + h - 30; z = 1.05
            if kind == 0: P = {a: b[:3, 3] * cl.s for a, b in cl.c.world(u * cl.T).items()}; bs = BONES4
            else: kk = k if kind == 1 else van; P = {a: b[:3, 3] for a, b in kk.pose(u * kk.T, root=False).items()}; bs = nvb
            d.line((w * c, oy, w * c + w, oy), fill="#bbb")
            for a, b in bs:
                left = any(x in b for x in (" L ",)) or b[0] == "L"; right = " R " in b or b[0] == "R"
                col = "#c33" if left else "#36c" if right else "#222"; p, q = P[a], P[b]
                pr = lambda v: (ox + (v[1] - .35 * v[0]) * z, oy - (v[2] + .12 * v[0]) * z)
                d.line((*pr(p), *pr(q)), fill=col, width=3)
        d.text((6, 22 + h * r), name + "  " + lab, fill="black")
    im.save(OUT + name + ".png")


if __name__ == "__main__":
    V = {"DeathClaw_RunForward": "locomotion/mtfastforward.kf", "DeathClaw_WalkForward": "locomotion/mtfoward.kf", "DeathClaw_SprintForward": "locomotion/mtfastforward.kf"}
    for n in sys.argv[1:] or ["DeathClaw_WalkForward", "DeathClaw_RunForward", "DeathClaw_EvadeForwardLeft"]:
        cl, k = measure(n); v = V.get(n); sheet(n, cl, k, v if v and os.path.exists(NV + v) else None)
