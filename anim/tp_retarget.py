# From our Fallout 4 power armor mod's converter.
"""retarget: moves geometry bound to the Fallout 4 power armor skeleton onto the New Vegas skeleton.

Each F4 bone b is a segment from its joint p4 to its child's joint. Its New Vegas bone has a joint pn and a child joint.
A vertex weighted to b moves with that segment: v' = pn + R_b * S_b * (v - p4), where R_b turns the F4 segment's
direction onto the New Vegas one (the smallest rotation) and S_b stretches by the length ratio along the segment and by
`girth` across it. Helper bones (armour plates, twist bones, pauldrons) move with their host bone. Weights go to the
New Vegas bone each F4 bone maps to.

The two bind poses differ (F4's arms hang ~60 degrees down, New Vegas's ~30; F4's legs are longer for the torso), and
this is what fits the F4 pieces onto a New Vegas body without moving any single plate off its limb.
"""
import numpy as np


def _side(name_l):
    return [name_l, name_l.replace("LArm", "RArm").replace("LLeg", "RLeg").replace("L_", "R_")]


# F4 deform bone -> (New Vegas bone, F4 child joint, New Vegas child joint)
CHAIN = {
    "Pelvis": ("Bip01 Pelvis", "SPINE1", "Bip01 Spine"),
    "SPINE1": ("Bip01 Spine", "SPINE2", "Bip01 Spine1"),
    "SPINE2": ("Bip01 Spine1", "Chest", "Bip01 Spine2"),
    "Chest": ("Bip01 Spine2", "Neck", "Bip01 Neck1"),
    "Neck": ("Bip01 Neck1", "HEAD", "Bip01 Head"),
    "HEAD": ("Bip01 Head", None, None),
}
for s in "LR":
    CHAIN.update({
        "%sArm_Collarbone" % s: ("Bip01 %s Clavicle" % s, "%sArm_UpperArm" % s, "Bip01 %s UpperArm" % s),
        "%sArm_UpperArm" % s: ("Bip01 %s UpperArm" % s, "%sArm_ForeArm1" % s, "Bip01 %s Forearm" % s),
        "%sArm_ForeArm1" % s: ("Bip01 %s Forearm" % s, "%sArm_Hand" % s, "Bip01 %s Hand" % s),
        "%sArm_Hand" % s: ("Bip01 %s Hand" % s, None, None),
        "%sLeg_Thigh" % s: ("Bip01 %s Thigh" % s, "%sLeg_Calf" % s, "Bip01 %s Calf" % s),
        "%sLeg_Calf" % s: ("Bip01 %s Calf" % s, "%sLeg_Foot" % s, "Bip01 %s Foot" % s),
        "%sLeg_Foot" % s: ("Bip01 %s Foot" % s, "%sLeg_Toe1" % s, "Bip01 %s Toe0" % s),
        "%sLeg_Toe1" % s: ("Bip01 %s Toe0" % s, None, None),
    })

# the fingers, joint by joint: F4 LArm_Finger<f><j> (thumb f=1, joints 1-3) -> New Vegas Bip01 L Finger<f-1>[<j-1>].
# Moved with the hand as one block, the gauntlets' finger plates sat where F4's hand pose has its fingers while being
# skinned to New Vegas's finger bones elsewhere: the first curl of an animation swung them off the hand (6 Dec).
for s in "LR":
    for f in range(1, 6):
        for j in range(1, 4):
            f4 = "%sArm_Finger%d%d" % (s, f, j)
            nv = "Bip01 %s Finger%d%s" % (s, f - 1, "" if j == 1 else str(j - 1))
            c4 = "%sArm_Finger%d%d" % (s, f, j + 1) if j < 3 else None
            cn = "Bip01 %s Finger%d%s" % (s, f - 1, str(j)) if j < 3 else None
            CHAIN[f4] = (nv, c4, cn)

# helper bone -> the deform bone it moves with
HOST = {"Tank_Armor": "Chest", "Wheel": "Chest", "FusionCore": "Chest", "Back_Armor": "Chest", "Pauldron_Armor": "Chest", "Pelvis_Armor": "Pelvis",
        "Helmet_Armor": "HEAD", "COM": "Pelvis", "Root": "Pelvis"}
for s in "LR":
    HOST.update({
        "%s_Pauldron" % s: "%sArm_UpperArm" % s,
        "%sArm_UpperTwist1" % s: "%sArm_UpperArm" % s, "%sArm_UpperTwist2" % s: "%sArm_UpperArm" % s,
        "%sArm_UpperArm_Armor" % s: "%sArm_UpperArm" % s,
        "%sArm_ForeArm2" % s: "%sArm_ForeArm1" % s, "%sArm_ForeArm3" % s: "%sArm_ForeArm1" % s,
        "%sArm_ForeArm_Armor" % s: "%sArm_ForeArm1" % s,
        "%sLeg_Thigh_Armor" % s: "%sLeg_Thigh" % s,
        "%sLeg_Calf_Armor1" % s: "%sLeg_Calf" % s, "%sLeg_Calf_Armor2" % s: "%sLeg_Calf" % s,
    })
    for f in range(1, 6):
        for j in range(1, 4):
            HOST["%sArm_Finger%d%d" % (s, f, j)] = "%sArm_Hand" % s

# New Vegas body part (BSDismemberSkinInstance) by New Vegas bone
BODY_PART = {"Bip01 Head": 1, "Bip01 Neck1": 0}
for s, arm, leg in (("L", 3, 7), ("R", 5, 10)):
    for b in ("UpperArm", "Forearm", "Hand", "ForeTwist", "UpArmTwistBone"):
        BODY_PART["Bip01 %s %s" % (s, b)] = arm
    BODY_PART["Bip01 %sUpArmTwistBone" % s] = arm
    for b in ("Thigh", "Calf", "Foot", "Toe0"):
        BODY_PART["Bip01 %s %s" % (s, b)] = leg


def is_fore(bone):
    """From the elbow down: what Fallout 4 draws of the suit in first person."""
    return any(k in bone for k in ("Forearm", "ForeTwist", " Hand", "Finger", "Thumb"))


def finger_bone(f4name):
    """LArm_Finger23 -> Bip01 L Finger11 (F4 counts the thumb as 1 and joints from 1; New Vegas from 0, joint 1 has
    no digit)."""
    s, rest = f4name[0], f4name.split("Finger")[1]
    f, j = int(rest[0]) - 1, int(rest[1]) - 1
    return "Bip01 %s Finger%d%s" % (s, f, "" if j == 0 else str(j))


def nv_bone(f4bone, nv_nodes):
    if "Finger" in f4bone:
        n = finger_bone(f4bone)
        if n in nv_nodes:
            return n
    host = HOST.get(f4bone, f4bone)
    if host not in CHAIN:
        raise KeyError("no New Vegas bone for F4 bone %s" % f4bone)
    return CHAIN[host][0]


def _turn(a, b):
    """The smallest rotation taking direction a onto direction b."""
    a, b = a / np.linalg.norm(a), b / np.linalg.norm(b)
    v, c = np.cross(a, b), float(np.dot(a, b))
    if c < -0.9999:
        return -np.eye(3)
    k = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]])
    return np.eye(3) + k + k @ k / (1 + c)


class Retarget:
    def __init__(self, f4_nodes, nv_pos, girth=0.95, spine_block=True, spine_girth=0.95, arm_girth=0.88):
        """f4_nodes: {name: f4nif.Xf} (model space); nv_pos: {name: (x, y, z)} (model space)."""
        self.f4 = {k: v.t for k, v in f4_nodes.items()}
        self.nv = {k: np.asarray(v, float) for k, v in nv_pos.items()}
        self.girth = girth
        self.seg = {}
        for b, (nb, c4, cn) in CHAIN.items():
            if b not in self.f4 or nb not in self.nv:
                continue
            # the arms keep New Vegas's lengths (a third shorter forearm than F4's suit: its weapon holds), so they are
            # a little slimmer than the rest
            girth = arm_girth if "Arm_" in b else self.girth
            if c4 and c4 in self.f4 and cn in self.nv:
                d4, dn = self.f4[c4] - self.f4[b], self.nv[cn] - self.nv[nb]
                R = _turn(d4, dn)
                along = np.linalg.norm(dn) / np.linalg.norm(d4)
                u = dn / np.linalg.norm(dn)
                S = girth * np.eye(3) + (along - girth) * np.outer(u, u)  # in New Vegas space, after the turn
                self.seg[b] = (self.f4[b], self.nv[nb], S @ R)
        # the spine as one block: per-bone ratios differ along it, which pulls apart plates that span a joint (the
        # chest plate and the pelvis plate opened a gap over the belly). One turn and one scale, pelvis to neck.
        spine = [b for b in ("Pelvis", "SPINE1", "SPINE2", "Chest", "Neck") if b in self.f4]
        if spine_block and "Pelvis" in self.f4 and "Neck" in self.f4 and "Bip01 Neck1" in self.nv:
            d4 = self.f4["Neck"] - self.f4["Pelvis"]
            dn = self.nv["Bip01 Neck1"] - self.nv["Bip01 Pelvis"]
            R = _turn(d4, dn)
            along = np.linalg.norm(dn) / np.linalg.norm(d4)
            u = dn / np.linalg.norm(dn)
            M = (spine_girth * np.eye(3) + (along - spine_girth) * np.outer(u, u)) @ R
            for b in spine:
                self.seg[b] = (self.f4["Pelvis"], self.nv["Bip01 Pelvis"], M)
            if "HEAD" in self.f4:
                # the helmet rides on the same block, so it sits on the torso's collar; but it keeps its own shape: one
                # scale every way (the block's volume-keeping mean) about the head joint. The block's own (0.85 across,
                # 0.98 up) made the T-45's helmet tall and narrow (7 Dec)
                U, _sv, Vt = np.linalg.svd(M)
                Rm = U @ Vt
                k = float(abs(np.linalg.det(M))) ** (1.0 / 3.0)
                pn = (self.f4["HEAD"] - self.f4["Pelvis"]) @ M.T + self.nv["Bip01 Pelvis"]
                self.seg["HEAD"] = (self.f4["HEAD"], pn, k * Rm)
                self.head_scale = k
            self.spine_scale = (along, spine_girth)
        for b in CHAIN:  # end bones (head, hands, toes) turn and scale with their parent
            if b in self.seg or b not in self.f4 or CHAIN[b][0] not in self.nv:
                continue
            parent = next((p for p, (_, c, _c) in CHAIN.items() if c == b and p in self.seg), None)
            M = self.seg[parent][2] if parent else girth * np.eye(3)
            self.seg[b] = (self.f4[b], self.nv[CHAIN[b][0]], M)

    def move(self, V, weights):
        """V: (n,3) F4 model space; weights {F4 bone: (n,)}. Returns New Vegas positions."""
        out = np.zeros_like(V)
        tot = np.zeros(len(V))
        for b, w in weights.items():
            host = b if b in self.seg else HOST.get(b, b)
            if host not in self.seg:
                raise KeyError("no segment for F4 bone %s (host %s)" % (b, host))
            p4, pn, M = self.seg[host]
            out += w[:, None] * ((V - p4) @ M.T + pn)
            tot += w
        return out / np.maximum(tot, 1e-9)[:, None]

    def turn_normals(self, N, weights):
        out = np.zeros_like(N)
        for b, w in weights.items():
            M = self.seg[b if b in self.seg else HOST.get(b, b)][2]
            out += w[:, None] * (N @ np.linalg.inv(M))  # normals take the inverse transpose
        return out / np.maximum(np.linalg.norm(out, axis=1, keepdims=True), 1e-9)
