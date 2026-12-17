#!/usr/bin/env python3
"""Compile and mathematically validate unified 24-bone canonical animations for HANDS UP."""
import json
import math
import os
import struct
import numpy as np

CANON_BONES = [
    "Root", "Hips", "Pelvis", "Spine", "Chest", "UpperChest", "Neck", "Head",
    "ClavicleL", "UpperArmL", "ForearmL", "HandL",
    "ClavicleR", "UpperArmR", "ForearmR", "HandR",
    "ThighL", "CalfL", "FootL", "ToeL",
    "ThighR", "CalfR", "FootR", "ToeR",
]
BONE_INDEX = {b: i for i, b in enumerate(CANON_BONES)}
BONE_PARENT = [
    -1, 0, 1, 2, 3, 4, 5, 6,
    5, 8, 9, 10,
    5, 12, 13, 14,
    2, 16, 17, 18,
    2, 20, 21, 22,
]

MAP_RB = {
    "Root": "Root", "Hips": "Bip01", "Pelvis": "Bip01 Pelvis",
    "Spine": "Bip01 Spine", "Chest": "Bip01 Spine1", "UpperChest": "Bip01 Spine2",
    "Neck": "Bip01 Neck", "Head": "Bip01 Head",
    "ClavicleL": "Bip01 L Clavicle", "UpperArmL": "Bip01 L UpperArm", "ForearmL": "Bip01 L Forearm", "HandL": "Bip01 L Hand",
    "ClavicleR": "Bip01 R Clavicle", "UpperArmR": "Bip01 R UpperArm", "ForearmR": "Bip01 R Forearm", "HandR": "Bip01 R Hand",
    "ThighL": "Bip01 L Thigh", "CalfL": "Bip01 L Calf", "FootL": "Bip01 L Foot", "ToeL": "Bip01 L Toe0",
    "ThighR": "Bip01 R Thigh", "CalfR": "Bip01 R Calf", "FootR": "Bip01 R Foot", "ToeR": "Bip01 R Toe0",
}

MAP_UAL = {
    "Root": "root", "Hips": "pelvis", "Pelvis": "pelvis",
    "Spine": "spine_01", "Chest": "spine_02", "UpperChest": "spine_03",
    "Neck": "neck_01", "Head": "Head",
    "ClavicleL": "clavicle_l", "UpperArmL": "upperarm_l", "ForearmL": "lowerarm_l", "HandL": "hand_l",
    "ClavicleR": "clavicle_r", "UpperArmR": "upperarm_r", "ForearmR": "lowerarm_r", "HandR": "hand_r",
    "ThighL": "thigh_l", "CalfL": "calf_l", "FootL": "foot_l", "ToeL": "ball_l",
    "ThighR": "thigh_r", "CalfR": "calf_r", "FootR": "foot_r", "ToeR": "ball_r",
}

MAP_UAL_STD = {
    "Root": "root", "Hips": "DEF-hips", "Pelvis": "DEF-hips",
    "Spine": "DEF-spine.001", "Chest": "DEF-spine.002", "UpperChest": "DEF-spine.003",
    "Neck": "DEF-neck", "Head": "DEF-head",
    "ClavicleL": "DEF-shoulder.L", "UpperArmL": "DEF-upper_arm.L", "ForearmL": "DEF-forearm.L", "HandL": "DEF-hand.L",
    "ClavicleR": "DEF-shoulder.R", "UpperArmR": "DEF-upper_arm.R", "ForearmR": "DEF-forearm.R", "HandR": "DEF-hand.R",
    "ThighL": "DEF-thigh.L", "CalfL": "DEF-shin.L", "FootL": "DEF-foot.L", "ToeL": "DEF-toe.L",
    "ThighR": "DEF-thigh.R", "CalfR": "DEF-shin.R", "FootR": "DEF-foot.R", "ToeR": "DEF-toe.R",
}

MAP_SWAT = {
    "Root": "Root", "Hips": "Hips", "Pelvis": "Hips",
    "Spine": "Abdomen", "Chest": "Torso", "UpperChest": "Chest",
    "Neck": "Neck", "Head": "Head",
    "ClavicleL": "Shoulder.L", "UpperArmL": "UpperArm.L", "ForearmL": "LowerArm.L", "HandL": "Hand.L",
    "ClavicleR": "Shoulder.R", "UpperArmR": "UpperArm.R", "ForearmR": "LowerArm.R", "HandR": "Hand.R",
    "ThighL": "UpperLeg.L", "CalfL": "LowerLeg.L", "FootL": "Foot.L", "ToeL": "Foot.L",
    "ThighR": "UpperLeg.R", "CalfR": "LowerLeg.R", "FootR": "Foot.R", "ToeR": "Foot.R",
}


def load_asset(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] == b"glTF":
        l, = struct.unpack_from("<I", data, 12)
        gltf = json.loads(data[20 : 20 + l].decode("utf-8"))
        off = 20 + l
        bl, _ = struct.unpack_from("<II", data, off)
        buf = data[off + 8 : off + 8 + bl]
        return gltf, buf
    gltf = json.loads(data.decode("utf-8"))
    bin_path = os.path.join(os.path.dirname(path), gltf["buffers"][0]["uri"])
    with open(bin_path, "rb") as bf:
        buf = bf.read()
    return gltf, buf


def read_acc(gltf, buf, idx):
    acc = gltf["accessors"][idx]
    bv = gltf["bufferViews"][acc["bufferView"]]
    off = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    dt = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[acc["type"]]
    ct_map = {5126: np.float32, 5123: np.uint16, 5125: np.uint32, 5121: np.uint8, 5122: np.int16, 5120: np.int8}
    ct = ct_map[acc["componentType"]]
    esize = dt * np.dtype(ct).itemsize
    stride = bv.get("byteStride", esize)
    if stride == esize:
        arr = np.frombuffer(buf, dtype=ct, count=acc["count"] * dt, offset=off).reshape(acc["count"], dt).astype(np.float64)
    else:
        raw = np.frombuffer(buf, dtype=np.uint8, count=acc["count"] * stride, offset=off).reshape(acc["count"], stride)
        arr = np.frombuffer(raw[:, :esize].tobytes(), dtype=ct).reshape(acc["count"], dt).astype(np.float64)
    if acc.get("normalized", False):
        if acc["componentType"] == 5122:
            arr = np.maximum(arr / 32767.0, -1.0)
        elif acc["componentType"] == 5120:
            arr = np.maximum(arr / 127.0, -1.0)
        elif acc["componentType"] == 5123:
            arr /= 65535.0
        elif acc["componentType"] == 5121:
            arr /= 255.0
    return arr


def q_norm(q):
    n = np.linalg.norm(q)
    return q / n if n > 1e-12 else np.array([0.0, 0.0, 0.0, 1.0])


def q_mul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return np.array([
        aw * bx + ax * bw + ay * bz - az * by,
        aw * by - ax * bz + ay * bw + az * bx,
        aw * bz + ax * by - ay * bx + az * bw,
        aw * bw - ax * bx - ay * by - az * bz,
    ], dtype=np.float64)


def q_inv(q):
    return np.array([-q[0], -q[1], -q[2], q[3]], dtype=np.float64)


def q_slerp(a, b, t):
    a = q_norm(a)
    b = q_norm(b)
    dot = np.dot(a, b)
    if dot < 0.0:
        b = -b
        dot = -dot
    if dot > 0.9995:
        return q_norm(a + t * (b - a))
    th = math.acos(min(1.0, max(-1.0, dot)))
    sn = math.sin(th)
    return q_norm((math.sin((1.0 - t) * th) * a + math.sin(t * th) * b) / sn)


def q_from_axis_angle(axis, deg):
    a = np.array(axis, dtype=np.float64)
    a /= np.linalg.norm(a)
    r = math.radians(deg) * 0.5
    s = math.sin(r)
    return np.array([a[0] * s, a[1] * s, a[2] * s, math.cos(r)], dtype=np.float64)


def q_from_two_vecs(u, v):
    u = u / (np.linalg.norm(u) or 1.0)
    v = v / (np.linalg.norm(v) or 1.0)
    d = float(np.dot(u, v))
    if d >= 0.999999:
        return np.array([0.0, 0.0, 0.0, 1.0])
    if d <= -0.999999:
        axis = np.cross(np.array([1.0, 0.0, 0.0]), u)
        if np.linalg.norm(axis) < 1e-4:
            axis = np.cross(np.array([0.0, 1.0, 0.0]), u)
        axis /= np.linalg.norm(axis)
        return np.array([axis[0], axis[1], axis[2], 0.0])
    c = np.cross(u, v)
    return q_norm(np.array([c[0], c[1], c[2], 1.0 + d]))


def q_rot_vec(q, v):
    qv = np.array([v[0], v[1], v[2], 0.0])
    r = q_mul(q_mul(q, qv), q_inv(q))
    return r[:3]


def m_to_q(M):
    m = M[:3, :3]
    tr = m[0, 0] + m[1, 1] + m[2, 2]
    if tr > 0:
        s = math.sqrt(tr + 1.0) * 2.0
        w = 0.25 * s
        x = (m[2, 1] - m[1, 2]) / s
        y = (m[0, 2] - m[2, 0]) / s
        z = (m[1, 0] - m[0, 1]) / s
    elif m[0, 0] > m[1, 1] and m[0, 0] > m[2, 2]:
        s = math.sqrt(1.0 + m[0, 0] - m[1, 1] - m[2, 2]) * 2.0
        w = (m[2, 1] - m[1, 2]) / s
        x = 0.25 * s
        y = (m[0, 1] + m[1, 0]) / s
        z = (m[0, 2] + m[2, 0]) / s
    elif m[1, 1] > m[2, 2]:
        s = math.sqrt(1.0 + m[1, 1] - m[0, 0] - m[2, 2]) * 2.0
        w = (m[0, 2] - m[2, 0]) / s
        x = (m[0, 1] + m[1, 0]) / s
        y = 0.25 * s
        z = (m[1, 2] + m[2, 1]) / s
    else:
        s = math.sqrt(1.0 + m[2, 2] - m[0, 0] - m[1, 1]) * 2.0
        w = (m[1, 0] - m[0, 1]) / s
        x = (m[0, 2] + m[2, 0]) / s
        y = (m[1, 2] + m[2, 1]) / s
        z = 0.25 * s
    return q_norm(np.array([x, y, z, w]))


def q_to_m(q):
    x, y, z, w = q_norm(q)
    return np.array([
        [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), 0],
        [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), 0],
        [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y), 0],
        [0, 0, 0, 1],
    ], dtype=np.float64)


def compute_world_pose(gltf, node_locs, node_rots, node_scls):
    nodes = gltf["nodes"]
    parent = {}
    for i, n in enumerate(nodes):
        for c in n.get("children", []):
            parent[c] = i
    W = {}

    def gw(i):
        if i in W:
            return W[i]
        T = np.eye(4)
        T[:3, 3] = node_locs[i]
        S = np.diag([node_scls[i][0], node_scls[i][1], node_scls[i][2], 1.0])
        L = T @ q_to_m(node_rots[i]) @ S
        W[i] = gw(parent[i]) @ L if i in parent else L
        return W[i]

    for i in range(len(nodes)):
        gw(i)
    return W


def extract_rest_data(path, bone_map):
    gltf, _ = load_asset(path)
    nodes = gltf["nodes"]
    locs = {i: np.array(n.get("translation", [0, 0, 0]), np.float64) for i, n in enumerate(nodes)}
    rots = {i: np.array(n.get("rotation", [0, 0, 0, 1]), np.float64) for i, n in enumerate(nodes)}
    scls = {i: np.array(n.get("scale", [1, 1, 1]), np.float64) for i, n in enumerate(nodes)}
    W = compute_world_pose(gltf, locs, rots, scls)
    name_to_idx = {n.get("name", ""): i for i, n in enumerate(nodes)}
    pos = np.zeros((24, 3), np.float64)
    rot_q = np.zeros((24, 4), np.float64)
    for b_idx, cname in enumerate(CANON_BONES):
        ni = name_to_idx[bone_map[cname]]
        pos[b_idx] = W[ni][:3, 3]
        # Extract pure rotation without uniform scale
        M = W[ni][:3, :3].copy()
        for c in range(3):
            col_n = np.linalg.norm(M[:, c])
            if col_n > 1e-8:
                M[:, c] /= col_n
        rot_q[b_idx] = m_to_q(M)
    return pos, rot_q


def compute_canon_alignment(src_pos, tpose_pos):
    """For each bone with a clear child direction, find shortest-arc rotation from src rest to T-pose rest."""
    child_map = {
        "ClavicleL": "UpperArmL",
        "UpperArmL": "ForearmL",
        "ForearmL": "HandL",
        "ClavicleR": "UpperArmR",
        "UpperArmR": "ForearmR",
        "ForearmR": "HandR",
        "ThighL": "CalfL",
        "CalfL": "FootL",
        "ThighR": "CalfR",
        "CalfR": "FootR",
    }
    q_t_from_src = np.tile(np.array([0.0, 0.0, 0.0, 1.0]), (24, 1))
    for bname, chname in child_map.items():
        bi = BONE_INDEX[bname]
        ci = BONE_INDEX[chname]
        vs = src_pos[ci] - src_pos[bi]
        vt = tpose_pos[ci] - tpose_pos[bi]
        if np.linalg.norm(vs) > 1e-5 and np.linalg.norm(vt) > 1e-5:
            q_t_from_src[bi] = q_from_two_vecs(vs, vt)
    # Propagate Hand alignment from Forearm alignment so hand follows forearm cleanly
    q_t_from_src[BONE_INDEX["HandL"]] = q_t_from_src[BONE_INDEX["ForearmL"]]
    q_t_from_src[BONE_INDEX["HandR"]] = q_t_from_src[BONE_INDEX["ForearmR"]]
    q_t_from_src[BONE_INDEX["FootL"]] = q_t_from_src[BONE_INDEX["CalfL"]]
    q_t_from_src[BONE_INDEX["FootR"]] = q_t_from_src[BONE_INDEX["CalfR"]]
    return q_t_from_src


def sample_channel(times, vals, t, is_rot):
    if len(times) == 0:
        return vals[0]
    if t <= times[0]:
        return vals[0]
    if t >= times[-1]:
        return vals[-1]
    idx = int(np.searchsorted(times, t, side="right")) - 1
    idx = max(0, min(len(times) - 2, idx))
    t0, t1 = times[idx], times[idx + 1]
    u = (t - t0) / max(1e-6, t1 - t0)
    if is_rot:
        return q_slerp(vals[idx], vals[idx + 1], u)
    return vals[idx] * (1.0 - u) + vals[idx + 1] * u


def extract_clip(gltf, buf, anim_name, bone_map, rest_pos, rest_rot_q, q_t_from_src, loop, strip_xz_motion=True, max_dur=12.0, fps=30.0):
    nodes = gltf["nodes"]
    base_locs = {i: np.array(n.get("translation", [0, 0, 0]), np.float64) for i, n in enumerate(nodes)}
    base_rots = {i: np.array(n.get("rotation", [0, 0, 0, 1]), np.float64) for i, n in enumerate(nodes)}
    base_scls = {i: np.array(n.get("scale", [1, 1, 1]), np.float64) for i, n in enumerate(nodes)}
    name_to_idx = {n.get("name", ""): i for i, n in enumerate(nodes)}

    anim = next(a for a in gltf["animations"] if a.get("name") == anim_name)
    samplers = anim["samplers"]
    ch_data = []
    dur = 0.0
    for ch in anim["channels"]:
        ni = ch["target"].get("node")
        if ni is None:
            continue
        path = ch["target"]["path"]
        samp = samplers[ch["sampler"]]
        ts = read_acc(gltf, buf, samp["input"]).reshape(-1)
        vs = read_acc(gltf, buf, samp["output"])
        if len(ts) > 0:
            dur = max(dur, float(ts[-1]))
        ch_data.append((ni, path, ts, vs))

    dur = min(dur, max_dur) if dur > 1e-4 else 1.0
    n_frames = max(2, int(round(dur * fps)) + 1)
    hips_pos = np.zeros((n_frames, 3), np.float32)
    delta_rot_t = np.zeros((n_frames, 24, 4), np.float32)

    q_src_from_t = np.array([q_inv(q) for q in q_t_from_src])
    hips_node = name_to_idx[bone_map["Hips"]]
    pelvis_node = name_to_idx[bone_map["Pelvis"]]

    for fi in range(n_frames):
        t = (fi / max(1, n_frames - 1)) * dur
        locs = dict(base_locs)
        rots = dict(base_rots)
        for ni, path, ts, vs in ch_data:
            if path == "translation":
                locs[ni] = sample_channel(ts, vs, t, False)
            elif path == "rotation":
                rots[ni] = sample_channel(ts, vs, t, True)
        W = compute_world_pose(gltf, locs, rots, base_scls)
        hp = W[pelvis_node][:3, 3].copy()
        hips_pos[fi] = hp.astype(np.float32)

        for bi, cname in enumerate(CANON_BONES):
            ni = name_to_idx[bone_map[cname]]
            M = W[ni][:3, :3].copy()
            for c in range(3):
                cn = np.linalg.norm(M[:, c])
                if cn > 1e-8:
                    M[:, c] /= cn
            r_anim = m_to_q(M)
            # World rotation delta from source rest: D_src = r_anim * inv(r_rest)
            d_src = q_mul(r_anim, q_inv(rest_rot_q[bi]))
            # Convert into canonical T-pose frame: D_T = D_src * inv(q_t_from_src)
            d_t = q_mul(d_src, q_src_from_t[bi])
            delta_rot_t[fi, bi] = q_norm(d_t).astype(np.float32)

    if strip_xz_motion:
        # Center root XZ around frame 0 (or remove linear walk drift) so character runs cleanly in place
        p0 = hips_pos[0].copy()
        p_end = hips_pos[-1].copy()
        for fi in range(n_frames):
            u = fi / max(1, n_frames - 1)
            drift = p0 + u * (p_end - p0)
            hips_pos[fi, 0] -= drift[0]
            hips_pos[fi, 2] -= drift[2]
    else:
        hips_pos[:, 0] -= hips_pos[0, 0]
        hips_pos[:, 2] -= hips_pos[0, 2]

    return {
        "duration": float(dur),
        "loop": bool(loop),
        "hips_pos": hips_pos,
        "delta_rot_t": delta_rot_t,
    }


def make_custom_clip(name, n_frames, dur, loop, fn_pose):
    hips_pos = np.zeros((n_frames, 3), np.float32)
    delta_rot_t = np.zeros((n_frames, 24, 4), np.float32)
    for fi in range(n_frames):
        delta_rot_t[fi] = np.array([0.0, 0.0, 0.0, 1.0], np.float32)
        u = fi / max(1, n_frames - 1)
        hp, rots = fn_pose(u)
        hips_pos[fi] = hp
        for bname, q in rots.items():
            delta_rot_t[fi, BONE_INDEX[bname]] = q_norm(q).astype(np.float32)
    return {"duration": float(dur), "loop": bool(loop), "hips_pos": hips_pos, "delta_rot_t": delta_rot_t}


def pose_hands_up(u):
    ang = u * math.pi * 2.0
    sway = math.sin(ang) * 3.0
    head_look = math.sin(ang * 0.5) * 18.0
    # In T-pose, Left arm extends along +X, Right arm extends along -X.
    # Rotate UpperArmL up by +50 deg around Z and forward +20 deg around Y -> hands high above shoulders!
    # Rotate ForearmL up/inward so hands flank head in classic "HANDS UP!" surrender posture!
    q_ua_l = q_mul(q_from_axis_angle([0, 1, 0], 22.0), q_from_axis_angle([0, 0, 1], 36.0 + sway))
    q_fa_l = q_mul(q_from_axis_angle([0, 1, 0], 28.0), q_from_axis_angle([0, 0, 1], 76.0))
    q_ua_r = q_mul(q_from_axis_angle([0, 1, 0], -22.0), q_from_axis_angle([0, 0, 1], -36.0 - sway))
    q_fa_r = q_mul(q_from_axis_angle([0, 1, 0], -28.0), q_from_axis_angle([0, 0, 1], -76.0))
    return np.array([0.0, 0.90 + 0.01 * math.sin(ang), 0.0], np.float32), {
        "Spine": q_from_axis_angle([1, 0, 0], -4.0),
        "Head": q_from_axis_angle([0, 1, 0], head_look),
        "UpperArmL": q_ua_l,
        "ForearmL": q_fa_l,
        "HandL": q_fa_l,
        "UpperArmR": q_ua_r,
        "ForearmR": q_fa_r,
        "HandR": q_fa_r,
    }


def pose_police_arrest(u):
    ang = u * math.pi * 2.0
    reach = math.sin(ang) * 0.5 + 0.5
    # Right arm aims service pistol straight forward (+Z): from -X, rotate -90 around Y -> +Z!
    q_ua_r = q_mul(q_from_axis_angle([0, 1, 0], 88.0), q_from_axis_angle([1, 0, 0], -6.0))
    q_fa_r = q_ua_r
    # Left arm commands "FREEZE / HANDS UP!" / reaches with handcuffs (+X -> +Z is rotate -85 around Y)
    q_ua_l = q_mul(q_from_axis_angle([0, 1, 0], -75.0 - 10.0 * reach), q_from_axis_angle([0, 0, 1], 12.0))
    q_fa_l = q_mul(q_from_axis_angle([0, 1, 0], -85.0 - 10.0 * reach), q_from_axis_angle([0, 0, 1], 18.0))
    return np.array([0.0, 0.87, 0.0], np.float32), {
        "Pelvis": q_from_axis_angle([0, 1, 0], -18.0),
        "Chest": q_from_axis_angle([0, 1, 0], 14.0),
        "UpperArmR": q_ua_r,
        "ForearmR": q_fa_r,
        "HandR": q_fa_r,
        "UpperArmL": q_ua_l,
        "ForearmL": q_fa_l,
        "HandL": q_fa_l,
        "ThighL": q_from_axis_angle([1, 0, 0], -16.0),
        "CalfL": q_from_axis_angle([1, 0, 0], 18.0),
        "ThighR": q_from_axis_angle([1, 0, 0], 14.0),
        "CalfR": q_from_axis_angle([1, 0, 0], 18.0),
    }


def eval_fk(rest_pos, q_t_from_mesh, hips_pos, delta_rot_t):
    """Exact runtime FK algorithm (matches C++ HUCharInstance::EvaluatePose)."""
    W_pos = np.zeros((24, 3), np.float64)
    D_mesh = np.zeros((24, 4), np.float64)
    for b in range(24):
        D_mesh[b] = q_mul(delta_rot_t[b], q_t_from_mesh[b])
        p = BONE_PARENT[b]
        if p < 0:
            W_pos[b] = rest_pos[b]
        elif b == 1 or b == 2:
            W_pos[b] = np.array([hips_pos[0], hips_pos[1], hips_pos[2]])
        else:
            offset = rest_pos[b] - rest_pos[p]
            W_pos[b] = W_pos[p] + q_rot_vec(D_mesh[p], offset)
    return W_pos


def main():
    raw = "/root/HandsUp/raw_assets"
    # Reference T-pose from UAL_Standard.gltf
    tpose_pos, tpose_rot = extract_rest_data(f"{raw}/anim/UAL_Standard.gltf", MAP_UAL_STD)
    rb_pos, rb_rot = extract_rest_data(f"{raw}/anim/rb_m.glb", MAP_RB)
    ual_pos, ual_rot = extract_rest_data(f"{raw}/anim/ual.glb", MAP_UAL)
    swat_pos, swat_rot = extract_rest_data(f"{raw}/characters/Swat.glb", MAP_SWAT)

    q_t_from_rb = compute_canon_alignment(rb_pos, tpose_pos)
    q_t_from_ual = compute_canon_alignment(ual_pos, tpose_pos)
    q_t_from_std = compute_canon_alignment(tpose_pos, tpose_pos)
    q_t_from_swat = compute_canon_alignment(swat_pos, tpose_pos)

    rb_gltf, rb_buf = load_asset(f"{raw}/anim/rb_m.glb")
    ual_gltf, ual_buf = load_asset(f"{raw}/anim/ual.glb")
    std_gltf, std_buf = load_asset(f"{raw}/anim/UAL_Standard.gltf")

    clips = {}
    rb_wanted = [
        ("idle", "idle-loop", True, True, 4.0),
        ("idle_look", "idle_look-loop", True, True, 4.6),
        ("idle_wait", "idle_wait-loop", True, True, 4.5),
        ("walk", "walk-loop", True, True, 2.0),
        ("walk_fast", "walk_fast-loop", True, True, 2.0),
        ("run", "run-loop", True, True, 1.5),
        ("run_fast", "run_fast-loop", True, True, 1.5),
        ("talk", "talk-loop", True, True, 4.0),
        ("talk_2", "talk_2-loop", True, True, 4.0),
        ("phone", "phone-loop", True, True, 4.0),
        ("wave", "wave", False, True, 2.8),
        ("sit", "sit-loop", True, True, 3.0),
        ("sit_down", "sit_down", False, False, 2.9),
        ("stand_up", "stand_up", False, False, 2.5),
    ]
    for cname, src_name, loop, strip, md in rb_wanted:
        clips[cname] = extract_clip(rb_gltf, rb_buf, src_name, MAP_RB, rb_pos, rb_rot, q_t_from_rb, loop, strip, md)

    ual_wanted = [
        ("fold_arms", "fold_arms-loop", True, True, 2.5),
        ("drive", "drive-loop", True, True, 1.7),
        ("crouch_idle", "crouch_idle-loop", True, True, 2.9),
        ("crouch_walk", "crouch_walk-loop", True, True, 2.0),
        ("punch_jab", "punch_jab", False, True, 1.0),
        ("punch_cross", "punch_cross", False, True, 1.0),
        ("punch_hook", "punch_hook", False, True, 0.8),
        ("swing_melee", "swing_a", False, True, 0.8),
        ("hit_chest", "hit_chest", False, True, 0.5),
        ("hit_head", "hit_head", False, True, 0.5),
        ("knockback", "knockback", False, True, 1.0),
        ("roll", "roll", False, True, 1.5),
        ("jump_start", "jump_start", False, True, 1.3),
        ("fall", "fall-loop", True, True, 2.5),
        ("land", "land", False, True, 1.25),
        ("interact", "interact", False, True, 2.0),
        ("pickup", "pickup", False, True, 1.0),
        ("shout", "shout-loop", True, True, 2.5),
        ("yes", "yes", False, True, 2.0),
        ("no", "no-loop", True, True, 2.5),
    ]
    for cname, src_name, loop, strip, md in ual_wanted:
        clips[cname] = extract_clip(ual_gltf, ual_buf, src_name, MAP_UAL, ual_pos, ual_rot, q_t_from_ual, loop, strip, md)

    std_wanted = [
        ("pistol_idle", "Pistol_Idle_Loop", True, True, 2.5),
        ("pistol_aim", "Pistol_Aim_Neutral", True, True, 1.0),
        ("pistol_shoot", "Pistol_Shoot", False, True, 0.6),
        ("pistol_reload", "Pistol_Reload", False, True, 2.0),
        ("death", "Death01", False, False, 2.5),
        ("sit_talk", "Sitting_Talking_Loop", True, True, 3.0),
    ]
    for cname, src_name, loop, strip, md in std_wanted:
        clips[cname] = extract_clip(std_gltf, std_buf, src_name, MAP_UAL_STD, tpose_pos, tpose_rot, q_t_from_std, loop, strip, md)

    clips["hands_up"] = make_custom_clip("hands_up", 45, 1.5, True, pose_hands_up)
    clips["police_arrest"] = make_custom_clip("police_arrest", 45, 1.5, True, pose_police_arrest)

    # ---- Numerical Pose Validation across BOTH Rocketbox & Swat skeletons ----
    for rig_name, rpos, q_align in [("Rocketbox", rb_pos, q_t_from_rb), ("Swat", swat_pos, q_t_from_swat)]:
        # 1. Idle: hands must hang down (below shoulders!)
        p_idle = eval_fk(rpos, q_align, clips["idle"]["hips_pos"][0], clips["idle"]["delta_rot_t"][0])
        assert p_idle[BONE_INDEX["HandR"]][1] < p_idle[BONE_INDEX["UpperArmR"]][1] - 0.35, f"{rig_name} idle hand too high: {p_idle[BONE_INDEX['HandR']]}"
        # 2. Pistol Idle: HandR must reach forward (+Z) in front of chest!
        p_pis = eval_fk(rpos, q_align, clips["pistol_idle"]["hips_pos"][0], clips["pistol_idle"]["delta_rot_t"][0])
        assert p_pis[BONE_INDEX["HandR"]][2] > p_pis[BONE_INDEX["UpperChest"]][2] + 0.20, f"{rig_name} pistol hand not forward: {p_pis[BONE_INDEX['HandR']]} vs chest {p_pis[BONE_INDEX['UpperChest']]}"
        # 3. Hands Up: BOTH hands must be raised above Neck/Head!
        p_hu = eval_fk(rpos, q_align, clips["hands_up"]["hips_pos"][0], clips["hands_up"]["delta_rot_t"][0])
        assert p_hu[BONE_INDEX["HandL"]][1] > p_hu[BONE_INDEX["Head"]][1] - 0.05 and p_hu[BONE_INDEX["HandR"]][1] > p_hu[BONE_INDEX["Head"]][1] - 0.05, f"{rig_name} hands_up too low: {p_hu[BONE_INDEX['HandL']]}, {p_hu[BONE_INDEX['HandR']]}"
        # 4. Walk: feet stay near ground across cycle
        min_foot_y = min(eval_fk(rpos, q_align, clips["walk"]["hips_pos"][i], clips["walk"]["delta_rot_t"][i])[BONE_INDEX["FootL"]][1] for i in range(len(clips["walk"]["hips_pos"])))
        assert -0.15 < min_foot_y < 0.25, f"{rig_name} walk foot y out of range: {min_foot_y}"
        print(f"[PASS] {rig_name:10s} pose check: idle_hand_y={p_idle[BONE_INDEX['HandR']][1]:.2f}, pistol_hand_z={p_pis[BONE_INDEX['HandR']][2]:.2f}, handsup_y={p_hu[BONE_INDEX['HandR']][1]:.2f}, walk_foot_min_y={min_foot_y:.2f}")

    # Write binary HUAN pack
    out_path = "/root/HandsUp/android/app/src/main/assets/handsup_anims.huan"
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(b"HUAN")
        f.write(struct.pack("<II", 1, len(clips)))
        for name, c in clips.items():
            nb = name.encode("utf-8")
            nf = len(c["hips_pos"])
            f.write(struct.pack("<H f B I", len(nb), c["duration"], 1 if c["loop"] else 0, nf))
            f.write(nb)
            f.write(c["hips_pos"].tobytes())
            f.write(c["delta_rot_t"].tobytes())
    print(f"Wrote {len(clips)} verified clips -> {out_path} ({os.path.getsize(out_path)/1024:.1f} KB)")


if __name__ == "__main__":
    main()
