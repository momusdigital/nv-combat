#!/usr/bin/env python3
"""claw_skin.py : every New Vegas deathclaw mesh on a retargeted clip: do all its bones exist in skeleton.nif, and how much
do the triangles' edges stretch beside the same mesh on New Vegas's own run (skinning is linear, as the game's)."""
import sys, os, numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from nvskel import load, nm
from pyffi.formats.nif import NifFormat as N
def m44(r, t, s=1.0):
    M = np.eye(4); M[:3, :3] = np.array([[r.m_11, r.m_12, r.m_13], [r.m_21, r.m_22, r.m_23], [r.m_31, r.m_32, r.m_33]]).T * s; M[:3, 3] = (t.x, t.y, t.z); return M
def shapes(p):
    for b in load(p).blocks:
        if isinstance(b, (N.NiTriShape, N.NiTriStrips)) and b.skin_instance:
            sk = b.skin_instance; sd = sk.data; V = np.array([(v.x, v.y, v.z, 1) for v in b.data.vertices]); T = np.array(b.data.get_triangles())
            bones = [nm(x) for x in sk.bones]; bt = [m44(x.skin_transform.rotation, x.skin_transform.translation, x.skin_transform.scale) for x in sd.bone_list]
            w = [[(e.index, e.weight) for e in x.vertex_weights] for x in sd.bone_list]
            tex = [t.decode("latin1") for q in b.bs_properties if q for t in q.texture_set.textures if t] if hasattr(b, "bs_properties") else []
            if not tex:
                for q in b.properties:
                    if q is not None and hasattr(q, "texture_set") and q.texture_set: tex = [t.decode("latin1") if isinstance(t, bytes) else str(t) for t in q.texture_set.textures if t]
            yield nm(b), type(sk).__name__, V, T, bones, bt, w, tex
def pose(s, W):
    _, _, V, T, bones, bt, w, _ = s; P = np.zeros((len(V), 3)); S = np.zeros(len(V))
    for b, B, ws in zip(bones, bt, w):
        if not ws: continue
        i = np.array([x[0] for x in ws]); u = np.array([x[1] for x in ws]); M = W[b] @ B; P[i] += u[:, None] * (V[i] @ M.T)[:, :3]; S[i] += u
    return P / np.maximum(S, 1e-6)[:, None]
def edges(P, T): return np.linalg.norm(P[T] - P[T[:, [1, 2, 0]]], axis=2).ravel()
if __name__ == "__main__":
    from claw_retarget import Claw, Kf, NV, OUT
    cl = Claw("DeathClaw_RunForward"); clips = [("NV run", Kf(NV + "locomotion/mtfastforward.kf", cl)), ("NV power attack", Kf(NV + "h2hattackforwardpower.kf", cl))] + [(n, Kf(OUT + n + ".kf", cl)) for n in sys.argv[1:] or ["DeathClaw_RunForward", "DeathClaw_EvadeForwardLeft", "DeathClaw_AttackLeft", "DeathClaw_StaggerLarge"]]
    for f in ("deathclaw", "deathclaw_alphamale", "deathclaw_am_g", "deathclaw_baby", "deathclaw_mother", "enclaveaddon"):
        for s in shapes(NV + f + ".nif"):
            miss = [b for b in s[4] if b not in cl.rest]; r = edges(pose(s, cl.rest), s[3])
            print("%s / %s: %s, %d vertices, %d triangles, %d bones, not in skeleton.nif: %s, %s" % (f, s[0], s[1], len(s[2]), len(s[3]), len(s[4]), miss, s[7][:2]))
            if miss: continue
            for n, k in clips:
                e = np.concatenate([edges(pose(s, k.pose(u * k.T, root=False)), s[3]) / np.maximum(r, .05) for u in np.linspace(0, 1, 9)]); big = np.tile(r, 9) > 1
                e = e[big]; print("    %-30s edge length over rest: 1%% %.2f  50%% %.2f  99%% %.2f  99.9%% %.2f; edges stretched past 2x: %.2f %%" % (n, *np.percentile(e, (1, 50, 99, 99.9)), 100 * (e > 2).mean()))
    s = max(shapes(NV + "deathclaw.nif"), key=lambda x: len(x[2]))
    for n, k in clips:
        P = [pose(s, k.pose(u * k.T, root=False))[:, 2] for u in np.linspace(0, 1, 61)]; lo = np.array([p.min() for p in P])
        print("deathclaw.nif, lowest vertex over %-28s %.1f units, median over the frames %.1f; frames deeper than 3 units: %d of 61" % (n, lo.min(), np.median(lo), (lo < -3).sum()))
    # shaded sheet
    from PIL import Image, ImageDraw
    s = max(shapes(NV + "deathclaw.nif"), key=lambda x: len(x[2])); im = Image.new("RGB", (6 * 330, len(clips) * 300), "white"); d = ImageDraw.Draw(im); L = np.array([.5, .4, .77])
    for r, (n, k) in enumerate(clips):
        for c in range(6):
            P = pose(s, k.pose(c / 6 * k.T, root=False)); T = s[3]; A = P[T]; nn = np.cross(A[:, 1] - A[:, 0], A[:, 2] - A[:, 0]); nn /= np.linalg.norm(nn, axis=1)[:, None] + 1e-9
            view = np.array([.94, .34, 0]); o = np.argsort((A.mean(1) @ view)); sh = (90 + 150 * np.clip(nn @ L, 0, 1)).astype(int)
            X = 330 * c + 170 + (P[:, 1] * .94 - P[:, 0] * .34) * 1.0; Y = 300 * r + 280 - P[:, 2]
            for t in o:
                if nn[t] @ view > 0: g = int(sh[t]); d.polygon([(X[i], Y[i]) for i in T[t]], fill=(g, int(g * .9), int(g * .75)))
            d.line((330 * c, 300 * r + 280, 330 * c + 330, 300 * r + 280), fill="#888")
        d.text((6, 300 * r + 6), n, fill="black")
    im.save(OUT + "skin.png")
