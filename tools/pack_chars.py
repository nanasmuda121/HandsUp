#!/usr/bin/env python3
"""Pack, customize streetwear/police PBR textures, transfer LOD1 skinning, and verify character assets -> handsup_chars.hupk."""
import json
import math
import os
import struct
import zlib
import numpy as np
from PIL import Image

from pack_anims import (
    CANON_BONES, BONE_INDEX, MAP_RB, MAP_SWAT, MAP_UAL_STD,
    load_asset, read_acc, extract_rest_data, compute_canon_alignment,
    compute_world_pose, q_norm, m_to_q, q_to_m
)

RAW = "/root/HandsUp/raw_assets"
OUT = "/root/HandsUp/android/app/src/main/assets/handsup_chars.hupk"

# (char_id, src_glb, tex_prefix, parts, outfit_style)
CHAR_ROSTER = [
    ("pablo", "Male_Adult_06", "Male_Adult_06", ["body", "head", "opacity"], "pablo_street"),
    ("tatang", "Male_Adult_08", "Male_Adult_08", ["body", "head", "opacity"], "tatang_drill"),
    ("loc_1", "Male_Adult_01", "Male_Adult_01", ["body", "head", "opacity"], "gang_loc"),
    ("loc_2", "Male_Adult_12", "Male_Adult_12", ["body", "head"], "gang_loc_dark"),
    ("loc_f", "Female_Adult_04", "Female_Adult_04", ["body", "head", "opacity"], "gang_loc"),
    ("rival_1", "Male_Adult_03", "Male_Adult_03", ["body", "head", "opacity"], "gang_rival"),
    ("rival_2", "Male_Adult_15", "Male_Adult_15", ["body", "head"], "gang_rival"),
    ("rival_3", "Male_Adult_18", "Male_Adult_18", ["body", "head"], "gang_rival_dark"),
    ("morrison", "Business_Male_01", "Business_Male_01", ["body", "head", "opacity"], "detective"),
    ("wallace", "Police_Male_05", "Police_Male_05", ["body", "head"], "commissioner"),
    ("salazar", "Business_Male_07", "Business_Male_07", ["body", "head"], "crime_boss"),
    ("police_patrol", "Police_Male_01", "Police_Male_01", ["body", "head", "equipment"], "police_std"),
    ("police_tactical", "Security_Female_01", "Security_Female_01", ["body", "head", "hat"], "police_tac"),
    ("swat", "Swat", None, [], "swat"),
    ("civ_m1", "Male_Adult_02", "Male_Adult_02", ["body", "head", "opacity"], "civ"),
    ("civ_m2", "Business_Male_02", "Business_Male_02", ["body", "head", "opacity"], "civ"),
    ("civ_f1", "Female_Adult_01", "Female_Adult_01", ["body", "head", "opacity"], "civ"),
    ("civ_f2", "Female_Adult_06", "Female_Adult_06", ["body", "head", "opacity"], "civ"),
    ("civ_worker", "Delivery_Male_01", "Delivery_Male_01", ["body", "head"], "civ"),
]


def build_bone_collapse(joint_names, bone_map):
    """Map every source joint index -> one of 0..23 canonical bones."""
    name_to_canon = {}
    for cname, sname in bone_map.items():
        name_to_canon[sname] = BONE_INDEX[cname]

    # Exact fallback rules for fingers, face, nubs
    out = []
    for jn in joint_names:
        if jn in name_to_canon:
            out.append(name_to_canon[jn])
        elif "L Finger" in jn or ".L" in jn and any(k in jn for k in ("Index", "Middle", "Ring", "Pinky", "Thumb")):
            out.append(BONE_INDEX["HandL"])
        elif "R Finger" in jn or ".R" in jn and any(k in jn for k in ("Index", "Middle", "Ring", "Pinky", "Thumb")):
            out.append(BONE_INDEX["HandR"])
        elif any(k in jn for k in ("Eye", "Jaw", "Lip", "Mouth", "Cheek", "Nose", "Eyebrow", "Tongue", "Caninus", "Masseter")):
            out.append(BONE_INDEX["Head"])
        elif "Toe" in jn and "L" in jn:
            out.append(BONE_INDEX["ToeL"])
        elif "Toe" in jn and "R" in jn:
            out.append(BONE_INDEX["ToeR"])
        else:
            out.append(BONE_INDEX["Pelvis"])
    return np.array(out, dtype=np.int32)


def compute_tangents(pos, nrm, uv, idx):
    nv = len(pos)
    tan1 = np.zeros((nv, 3), np.float64)
    tan2 = np.zeros((nv, 3), np.float64)
    tris = idx.reshape(-1, 3)
    i0, i1, i2 = tris[:, 0], tris[:, 1], tris[:, 2]
    p0, p1, p2 = pos[i0], pos[i1], pos[i2]
    u0, u1, u2 = uv[i0], uv[i1], uv[i2]
    e1 = p1 - p0
    e2 = p2 - p0
    du1 = u1[:, 0] - u0[:, 0]
    dv1 = u1[:, 1] - u0[:, 1]
    du2 = u2[:, 0] - u0[:, 0]
    dv2 = u2[:, 1] - u0[:, 1]
    denom = du1 * dv2 - du2 * dv1
    r = np.where(np.abs(denom) > 1e-8, 1.0 / np.where(np.abs(denom) > 1e-8, denom, 1.0), 0.0)
    sdir = (e1 * dv2[:, None] - e2 * dv1[:, None]) * r[:, None]
    tdir = (e2 * du1[:, None] - e1 * du2[:, None]) * r[:, None]
    np.add.at(tan1, i0, sdir)
    np.add.at(tan1, i1, sdir)
    np.add.at(tan1, i2, sdir)
    np.add.at(tan2, i0, tdir)
    np.add.at(tan2, i1, tdir)
    np.add.at(tan2, i2, tdir)
    out = np.zeros((nv, 4), np.float32)
    for i in range(nv):
        n = nrm[i]
        t = tan1[i]
        t = t - n * np.dot(n, t)
        ln = np.linalg.norm(t)
        if ln > 1e-6:
            t /= ln
        else:
            up = np.array([0.0, 1.0, 0.0]) if abs(n[0]) > 0.9 else np.array([1.0, 0.0, 0.0])
            t = np.cross(up, n)
            t /= (np.linalg.norm(t) or 1.0)
        w = -1.0 if np.dot(np.cross(n, t), tan2[i]) < 0.0 else 1.0
        out[i] = [t[0], t[1], t[2], w]
    return out


def extract_skinned_parts(path, bone_map):
    gltf, buf = load_asset(path)
    nodes = gltf["nodes"]
    locs = {i: np.array(n.get("translation", [0, 0, 0]), np.float64) for i, n in enumerate(nodes)}
    rots = {i: np.array(n.get("rotation", [0, 0, 0, 1]), np.float64) for i, n in enumerate(nodes)}
    scls = {i: np.array(n.get("scale", [1, 1, 1]), np.float64) for i, n in enumerate(nodes)}
    W = compute_world_pose(gltf, locs, rots, scls)

    skins = gltf.get("skins", [])
    collapse = None
    if skins:
        jnames = [nodes[j].get("name", "") for j in skins[0]["joints"]]
        collapse = build_bone_collapse(jnames, bone_map)

    parts = []
    mats = gltf.get("materials", [])
    for ni, node in enumerate(nodes):
        if "mesh" not in node:
            continue
        mesh = gltf["meshes"][node["mesh"]]
        M = W[ni] if "skin" not in node else np.eye(4)
        # For Swat.glb, meshes are skinned children of RootNode with scale=1 while armature has scale=100;
        # Check if vertex bounds are tiny (~0.018): if so apply Armature root scale!
        for prim in mesh.get("primitives", []):
            attrs = prim["attributes"]
            pos = read_acc(gltf, buf, attrs["POSITION"]).astype(np.float64)
            # Detect centimeter-authored Swat mesh where Armature scales by 100
            if np.max(pos[:, 1]) - np.min(pos[:, 1]) < 0.1:
                # Apply Armature world matrix
                arm_idx = next((k for k, nd in enumerate(nodes) if nd.get("name") == "CharacterArmature"), None)
                if arm_idx is not None:
                    M = W[arm_idx]
            pos_h = np.hstack([pos, np.ones((len(pos), 1))])
            pos = (M @ pos_h.T).T[:, :3]

            nrm = read_acc(gltf, buf, attrs["NORMAL"]).astype(np.float64)
            M3 = M[:3, :3]
            # Normal matrix
            try:
                N3 = np.linalg.inv(M3).T
            except np.linalg.LinAlgError:
                N3 = np.eye(3)
            nrm = (N3 @ nrm.T).T
            nrm /= np.maximum(1e-8, np.linalg.norm(nrm, axis=1, keepdims=True))

            uv = read_acc(gltf, buf, attrs["TEXCOORD_0"]).astype(np.float32) if "TEXCOORD_0" in attrs else np.zeros((len(pos), 2), np.float32)
            idx = read_acc(gltf, buf, prim["indices"]).astype(np.uint32).reshape(-1) if "indices" in prim else np.arange(len(pos), dtype=np.uint32)
            tan = compute_tangents(pos, nrm, uv, idx)

            nv = len(pos)
            joints_out = np.zeros((nv, 4), np.uint8)
            weights_out = np.zeros((nv, 4), np.uint8)
            if collapse is not None and "JOINTS_0" in attrs and "WEIGHTS_0" in attrs:
                src_j = read_acc(gltf, buf, attrs["JOINTS_0"]).astype(np.int32)
                src_w = read_acc(gltf, buf, attrs["WEIGHTS_0"]).astype(np.float64)
                for vi in range(nv):
                    accum = {}
                    for k in range(4):
                        w = src_w[vi, k]
                        if w <= 1e-5:
                            continue
                        cb = int(collapse[min(src_j[vi, k], len(collapse) - 1)])
                        accum[cb] = accum.get(cb, 0.0) + w
                    if not accum:
                        accum[BONE_INDEX["Pelvis"]] = 1.0
                    top4 = sorted(accum.items(), key=lambda kv: -kv[1])[:4]
                    tot = sum(w for _, w in top4) or 1.0
                    ws = [int(round(255.0 * w / tot)) for _, w in top4]
                    ws[0] += 255 - sum(ws)
                    for k, (cb, _) in enumerate(top4):
                        joints_out[vi, k] = cb
                        weights_out[vi, k] = max(0, min(255, ws[k]))
            else:
                weights_out[:, 0] = 255

            mi = prim.get("material", 0)
            mdef = mats[mi] if mi < len(mats) else {}
            mname = mdef.get("name", f"mat_{mi}")
            pbr = mdef.get("pbrMetallicRoughness", {})
            bc = pbr.get("baseColorFactor", [1.0, 1.0, 1.0, 1.0])
            rough = float(pbr.get("roughnessFactor", 0.78))
            metal = float(pbr.get("metallicFactor", 0.0))
            parts.append({
                "mat_name": mname,
                "base_color": [float(x) for x in bc],
                "roughness": rough,
                "metallic": metal,
                "alpha_blend": mdef.get("alphaMode") == "BLEND",
                "pos": pos.astype(np.float32),
                "nrm": nrm.astype(np.float32),
                "tan": tan,
                "uv": uv,
                "joints": joints_out,
                "weights": weights_out,
                "idx": idx,
            })
    return parts


def transfer_weights_nn(lod1_parts, lod0_parts):
    """Transfer bone skinning from LOD0 vertices to LOD1 vertices via nearest-neighbor position."""
    all_p0 = np.vstack([p["pos"] for p in lod0_parts])
    all_j0 = np.vstack([p["joints"] for p in lod0_parts])
    all_w0 = np.vstack([p["weights"] for p in lod0_parts])
    for p1 in lod1_parts:
        pos1 = p1["pos"]
        # Vectorized chunked nearest neighbor
        nv = len(pos1)
        j1 = np.zeros((nv, 4), np.uint8)
        w1 = np.zeros((nv, 4), np.uint8)
        for s in range(0, nv, 256):
            e = min(nv, s + 256)
            diff = pos1[s:e, None, :] - all_p0[None, :, :]
            d2 = np.sum(diff * diff, axis=2)
            nn = np.argmin(d2, axis=1)
            j1[s:e] = all_j0[nn]
            w1[s:e] = all_w0[nn]
        p1["joints"] = j1
        p1["weights"] = w1


def decimate_swat_lod1(parts):
    """Create a clean grid-welded ~1500-tri LOD1 mesh for Swat.glb while keeping skinning."""
    out = []
    for p in parts:
        pos = p["pos"]
        idx = p["idx"]
        # Quantize vertices to 5.5cm grid for LOD1
        q = np.round(pos / 0.055).astype(np.int32)
        uniq = {}
        vmap = np.zeros(len(pos), np.int32)
        keep_idx = []
        for vi in range(len(pos)):
            key = (int(q[vi, 0]), int(q[vi, 1]), int(q[vi, 2]))
            if key not in uniq:
                uniq[key] = len(keep_idx)
                keep_idx.append(vi)
            vmap[vi] = uniq[key]
        keep = np.array(keep_idx, dtype=np.int32)
        tris = vmap[idx.reshape(-1, 3)]
        valid = (tris[:, 0] != tris[:, 1]) & (tris[:, 1] != tris[:, 2]) & (tris[:, 0] != tris[:, 2])
        tris = tris[valid]
        if len(tris) == 0:
            continue
        out.append({
            **p,
            "pos": p["pos"][keep],
            "nrm": p["nrm"][keep],
            "tan": p["tan"][keep],
            "uv": p["uv"][keep],
            "joints": p["joints"][keep],
            "weights": p["weights"][keep],
            "idx": tris.reshape(-1).astype(np.uint32),
        })
    return out


def build_uv_zone_masks(body_part, size):
    """Rasterize bone zones onto UV space to distinguish torso/jacket, pants, shoes, and skin!"""
    # Zones: 0=other/skin, 1=torso/arms(jacket), 2=legs(pants), 3=feet(shoes)
    mask = np.zeros((size, size), np.uint8)
    uv = body_part["uv"]
    dom = np.array([body_part["joints"][i, 0] for i in range(len(uv))])
    torso_bones = {BONE_INDEX[b] for b in ["Spine", "Chest", "UpperChest", "ClavicleL", "UpperArmL", "ForearmL", "ClavicleR", "UpperArmR", "ForearmR"]}
    leg_bones = {BONE_INDEX[b] for b in ["Pelvis", "ThighL", "CalfL", "ThighR", "CalfR"]}
    foot_bones = {BONE_INDEX[b] for b in ["FootL", "ToeL", "FootR", "ToeR"]}

    tris = body_part["idx"].reshape(-1, 3)
    for t in tris:
        b = int(dom[t[0]])
        z = 1 if b in torso_bones else (2 if b in leg_bones else (3 if b in foot_bones else 0))
        if z == 0:
            continue
        pts = uv[t] * size
        x0 = max(0, int(np.floor(np.min(pts[:, 0]))) - 1)
        x1 = min(size - 1, int(np.ceil(np.max(pts[:, 0]))) + 1)
        y0 = max(0, int(np.floor(np.min(pts[:, 1]))) - 1)
        y1 = min(size - 1, int(np.ceil(np.max(pts[:, 1]))) + 1)
        if x1 >= x0 and y1 >= y0:
            mask[y0 : y1 + 1, x0 : x1 + 1] = z
    return mask


def style_body_texture(img, style, mask):
    """Apply crisp streetwear / drill / gang / detective / police styling while preserving fabric shading and bare skin."""
    if style == "civ" or style == "police_std" or style == "police_tac" or style == "commissioner":
        # Preserve authentic police/civilian uniform details, boost contrast slightly
        arr = np.array(img, dtype=np.float32)
        if style == "police_std":
            # Deepen LAPD 2004 navy contrast
            torso = mask == 1
            arr[torso] = arr[torso] * np.array([0.82, 0.88, 1.05])
        elif style == "commissioner":
            torso = mask == 1
            arr[torso] = arr[torso] * np.array([0.75, 0.80, 0.96])
        return Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8))

    arr = np.array(img, dtype=np.float32)
    lum = (0.299 * arr[:, :, 0] + 0.587 * arr[:, :, 1] + 0.114 * arr[:, :, 2]) / 255.0
    # Detect skin-like pixels on forearms/neck so hands stay natural skin!
    r, g, b = arr[:, :, 0], arr[:, :, 1], arr[:, :, 2]
    is_skin = (r > g + 12) & (g > b + 6) & (r > 95) & (mask != 2) & (mask != 3)

    def tint(zone_mask, target_rgb, keep_luma=0.82, blend=0.88):
        sel = zone_mask & (~is_skin)
        shaded = (lum[..., None] * 0.72 + 0.24) * np.array(target_rgb, np.float32)[None, None, :]
        arr[sel] = arr[sel] * (1.0 - blend) + shaded[sel] * blend

    if style == "pablo_street":
        # Dark obsidian oversized streetwear jacket + dark indigo jeans + crisp black/white sneakers
        tint(mask == 1, [34, 36, 44], blend=0.90)
        tint(mask == 2, [28, 32, 46], blend=0.88)
        tint(mask == 3, [235, 232, 224], blend=0.72)
    elif style == "tatang_drill":
        # Drill dark-emerald/charcoal puffer jacket + black cargo joggers + crisp crimson/white sneakers
        tint(mask == 1, [26, 58, 44], blend=0.92)
        tint(mask == 2, [24, 26, 30], blend=0.92)
        tint(mask == 3, [215, 48, 52], blend=0.78)
    elif style == "gang_loc":
        # Los O'conners signature deep crimson streetwear + dark charcoal denim
        tint(mask == 1, [168, 32, 38], blend=0.88)
        tint(mask == 2, [28, 30, 36], blend=0.86)
        tint(mask == 3, [225, 225, 225], blend=0.65)
    elif style == "gang_loc_dark":
        tint(mask == 1, [48, 22, 26], blend=0.90)
        tint(mask == 2, [26, 26, 32], blend=0.88)
        tint(mask == 3, [195, 42, 45], blend=0.70)
    elif style == "gang_rival":
        # Rival Eastside Syndicate: unmistakable Cobalt Blue & Gold streetwear
        tint(mask == 1, [32, 86, 198], blend=0.90)
        tint(mask == 2, [34, 38, 52], blend=0.86)
        tint(mask == 3, [228, 184, 54], blend=0.75)
    elif style == "gang_rival_dark":
        tint(mask == 1, [26, 48, 118], blend=0.92)
        tint(mask == 2, [22, 24, 32], blend=0.88)
        tint(mask == 3, [232, 190, 58], blend=0.75)
    elif style == "detective":
        # Hardboiled 2004 tan-charcoal detective trench/suit
        tint(mask == 1, [146, 128, 102], blend=0.72)
        tint(mask == 2, [42, 42, 48], blend=0.85)
    elif style == "crime_boss":
        # Victor Salazar: sleek obsidian executive suit
        tint(mask == 1, [32, 30, 38], blend=0.85)
        tint(mask == 2, [30, 28, 36], blend=0.88)
    return Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8))


def load_tex_bytes(path, max_sz, rgba=False):
    im = Image.open(path)
    im = im.convert("RGBA" if rgba else "RGB")
    if max(im.size) > max_sz:
        im = im.resize((max_sz, max_sz), Image.Resampling.LANCZOS)
    w, h = im.size
    ch = 4 if rgba else 3
    raw = im.tobytes()
    comp = zlib.compress(raw, level=6)
    return w, h, ch, comp


def main():
    tpose_pos, _ = extract_rest_data(f"{RAW}/anim/UAL_Standard.gltf", MAP_UAL_STD)
    rb_pos, _ = extract_rest_data(f"{RAW}/anim/rb_m.glb", MAP_RB)
    swat_pos, _ = extract_rest_data(f"{RAW}/characters/Swat.glb", MAP_SWAT)

    q_t_from_rb = compute_canon_alignment(rb_pos, tpose_pos).astype(np.float32)
    q_t_from_swat = compute_canon_alignment(swat_pos, tpose_pos).astype(np.float32)

    textures = []
    tex_map = {}

    def add_tex_img(key, im, max_sz, rgba=False):
        if key in tex_map:
            return tex_map[key]
        im = im.convert("RGBA" if rgba else "RGB")
        if max(im.size) > max_sz:
            im = im.resize((max_sz, max_sz), Image.Resampling.LANCZOS)
        w, h = im.size
        ch = 4 if rgba else 3
        comp = zlib.compress(im.tobytes(), level=6)
        idx = len(textures)
        textures.append((key, w, h, ch, comp))
        tex_map[key] = idx
        return idx

    def add_tex_file(key, path, max_sz, rgba=False):
        if key in tex_map:
            return tex_map[key]
        if not os.path.isfile(path):
            return -1
        return add_tex_img(key, Image.open(path), max_sz, rgba)

    char_records = []
    for cid, src_glb, tex_pfx, parts_list, style in CHAR_ROSTER:
        is_swat = (cid == "swat")
        bmap = MAP_SWAT if is_swat else MAP_RB
        p0_path = f"{RAW}/characters/{src_glb}.glb"
        lod0 = extract_skinned_parts(p0_path, bmap)

        if is_swat:
            lod1 = decimate_swat_lod1(lod0)
            rpos = swat_pos.astype(np.float32)
            q_align = q_t_from_swat
        else:
            p1_path = f"{RAW}/characters/{src_glb}_lod1.glb"
            lod1 = extract_skinned_parts(p1_path, bmap)
            transfer_weights_nn(lod1, lod0)
            cpos, _ = extract_rest_data(p0_path, bmap)
            rpos = cpos.astype(np.float32)
            q_align = compute_canon_alignment(cpos, tpose_pos).astype(np.float32)

        # Build styled textures for this character
        is_hero = cid in ("pablo", "tatang", "morrison", "wallace", "salazar", "police_patrol")
        tex_sz = 512 if is_hero else 384
        lod_sz = 256

        if not is_swat:
            body_p = next((p for p in lod0 if "body" in p["mat_name"].lower()), lod0[0])
            body_img_path = f"{RAW}/characters/tex/{tex_pfx}_body_color.jpg"
            body_im = Image.open(body_img_path).convert("RGB")
            if max(body_im.size) > tex_sz:
                body_im = body_im.resize((tex_sz, tex_sz), Image.Resampling.LANCZOS)
            uv_mask = build_uv_zone_masks(body_p, body_im.size[0])
            styled_body = style_body_texture(body_im, style, uv_mask)
            t_body = add_tex_img(f"{cid}_body_c", styled_body, tex_sz, False)
            t_body_n = add_tex_file(f"{tex_pfx}_body_n", f"{RAW}/characters/tex/{tex_pfx}_body_normal.jpg", tex_sz, False)
            t_head = add_tex_file(f"{tex_pfx}_head_c", f"{RAW}/characters/tex/{tex_pfx}_head_color.jpg", tex_sz, False)
            t_head_n = add_tex_file(f"{tex_pfx}_head_n", f"{RAW}/characters/tex/{tex_pfx}_head_normal.jpg", tex_sz, False)
            t_opac = add_tex_file(f"{tex_pfx}_opac", f"{RAW}/characters/tex/{tex_pfx}_opacity_color.png", tex_sz, True)
            t_eq = add_tex_file(f"{tex_pfx}_eq_c", f"{RAW}/characters/tex/{tex_pfx}_equipment_color.jpg", tex_sz, False)
            t_eq_n = add_tex_file(f"{tex_pfx}_eq_n", f"{RAW}/characters/tex/{tex_pfx}_equipment_normal.jpg", tex_sz, False)
            t_hat = add_tex_file(f"{tex_pfx}_hat_c", f"{RAW}/characters/tex/{tex_pfx}_hat_color.jpg", tex_sz, False)
            t_hat_n = add_tex_file(f"{tex_pfx}_hat_n", f"{RAW}/characters/tex/{tex_pfx}_hat_normal.jpg", tex_sz, False)
            # LOD1 styled body texture
            t_lod_b = add_tex_img(f"{cid}_lod_b", styled_body, lod_sz, False)
            t_lod_h = add_tex_file(f"{tex_pfx}_lod_h", f"{RAW}/characters/tex/{tex_pfx}_lod_head.jpg", lod_sz, False)
            if t_lod_h < 0:
                t_lod_h = t_head

            for p in lod0:
                mn = p["mat_name"].lower()
                if "head" in mn:
                    p["tex_c"], p["tex_n"] = t_head, t_head_n
                elif "opacity" in mn:
                    p["tex_c"], p["tex_n"] = t_opac, -1
                elif "equipment" in mn:
                    p["tex_c"], p["tex_n"] = t_eq, t_eq_n
                elif "hat" in mn:
                    p["tex_c"], p["tex_n"] = t_hat, t_hat_n
                else:
                    p["tex_c"], p["tex_n"] = t_body, t_body_n
                if style == "tatang_drill" and "body" in mn:
                    p["roughness"] = 0.36
                elif style in ("pablo_street", "gang_loc", "gang_rival"):
                    p["roughness"] = 0.68
                p["base_color"] = [1.0, 1.0, 1.0, 1.0]
            for p in lod1:
                mn = p["mat_name"].lower()
                if "head" in mn:
                    p["tex_c"], p["tex_n"] = t_lod_h, -1
                else:
                    p["tex_c"], p["tex_n"] = t_lod_b, -1
                p["base_color"] = [1.0, 1.0, 1.0, 1.0]
        else:
            for p in lod0 + lod1:
                p["tex_c"], p["tex_n"] = -1, -1

        height_m = float(max(1.65, max(float(np.max(p["pos"][:, 1])) for p in lod0)))
        t0 = sum(len(p["idx"]) // 3 for p in lod0)
        t1 = sum(len(p["idx"]) // 3 for p in lod1)
        print(f"  {cid:16s}: LOD0={t0:4d} tris ({len(lod0)} parts), LOD1={t1:4d} tris, height={height_m:.2f}m")
        char_records.append((cid, height_m, rpos, q_align, lod0, lod1))

    # Write HUCH binary pack
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "wb") as f:
        f.write(b"HUCH")
        f.write(struct.pack("<III", 1, len(textures), len(char_records)))
        for key, w, h, ch, comp in textures:
            kb = key.encode("utf-8")
            f.write(struct.pack("<H H H B I", len(kb), w, h, ch, len(comp)))
            f.write(kb)
            f.write(comp)
        for cid, hm, rpos, q_align, lod0, lod1 in char_records:
            cb = cid.encode("utf-8")
            f.write(struct.pack("<H f B B", len(cb), hm, len(lod0), len(lod1)))
            f.write(cb)
            f.write(rpos.tobytes())
            f.write(q_align.tobytes())
            for p in lod0 + lod1:
                nv = len(p["pos"])
                ni = len(p["idx"])
                flags = 1 if p["alpha_blend"] else 0
                f.write(struct.pack(
                    "<ii B 4f ff II",
                    p["tex_c"], p["tex_n"], flags,
                    p["base_color"][0], p["base_color"][1], p["base_color"][2], p["base_color"][3],
                    p["metallic"], p["roughness"], nv, ni
                ))
                # Interleaved 56B SkinnedVert: pos(3f), nrm(3f), tan(4f), uv(2f), joints(4B), weights(4B)
                dt = np.dtype([
                    ("pos", "<3f4"), ("nrm", "<3f4"), ("tan", "<4f4"),
                    ("uv", "<2f4"), ("j", "4u1"), ("w", "4u1"),
                ])
                arr = np.empty(nv, dtype=dt)
                arr["pos"] = p["pos"]
                arr["nrm"] = p["nrm"]
                arr["tan"] = p["tan"]
                arr["uv"] = p["uv"]
                arr["j"] = p["joints"]
                arr["w"] = p["weights"]
                f.write(arr.tobytes())
                f.write(p["idx"].astype("<u4").tobytes())

    print(f"Wrote {len(char_records)} characters & {len(textures)} textures -> {OUT} ({os.path.getsize(OUT)/1024/1024:.2f} MB)")


if __name__ == "__main__":
    main()
