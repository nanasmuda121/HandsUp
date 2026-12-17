#!/usr/bin/env python3
"""Pack all GLB vehicles (with wheel/siren pivots & LOD1), urban buildings, warehouses, roads, props, and weapons -> handsup_world.hupk."""
import hashlib
import io
import json
import os
import struct
import zlib
import numpy as np
from PIL import Image

from pack_anims import load_asset, read_acc, compute_world_pose
from pack_chars import compute_tangents

RAW = "/root/HandsUp/raw_assets"
OUT = "/root/HandsUp/android/app/src/main/assets/handsup_world.hupk"

# Roles for vehicle/animated sub-parts
ROLE_BODY = 0
ROLE_WHEEL_FL = 1
ROLE_WHEEL_FR = 2
ROLE_WHEEL_RL = 3
ROLE_WHEEL_RR = 4
ROLE_SIREN_0 = 5
ROLE_SIREN_1 = 6
ROLE_ROTOR = 7

# Material flags
MF_ALPHA_BLEND = 1 << 0
MF_DOUBLE_SIDED = 1 << 1
MF_HEADLIGHT = 1 << 2
MF_BRAKELIGHT = 1 << 3
MF_SIREN_R = 1 << 4
MF_SIREN_B = 1 << 5
MF_WINDOW_LIT = 1 << 6
MF_EMISSIVE = 1 << 7


def node_role(name):
    n = name.lower()
    if "wheel_fl" in n:
        return ROLE_WHEEL_FL
    if "wheel_fr" in n:
        return ROLE_WHEEL_FR
    if "wheel_rl" in n:
        return ROLE_WHEEL_RL
    if "wheel_rr" in n:
        return ROLE_WHEEL_RR
    if "siren_0" in n:
        return ROLE_SIREN_0
    if "siren_1" in n:
        return ROLE_SIREN_1
    if "rotor" in n:
        return ROLE_ROTOR
    return ROLE_BODY


def classify_mat_flags(mat_def):
    flags = 0
    if mat_def.get("alphaMode") == "BLEND":
        flags |= MF_ALPHA_BLEND
    if mat_def.get("doubleSided", False):
        flags |= MF_DOUBLE_SIDED
    n = mat_def.get("name", "").lower()
    if "head" in n and "light" in n:
        flags |= MF_HEADLIGHT | MF_EMISSIVE
    elif "tail" in n or "brake" in n or "indicator" in n:
        flags |= MF_BRAKELIGHT | MF_EMISSIVE
    elif "siren_red" in n:
        flags |= MF_SIREN_R | MF_EMISSIVE
    elif "siren" in n:
        flags |= MF_SIREN_B | MF_EMISSIVE
    elif "windowlit" in n or "lit" in n:
        flags |= MF_WINDOW_LIT | MF_EMISSIVE
    elif any(k > 0.05 for k in mat_def.get("emissiveFactor", [0, 0, 0])) or "emissiveTexture" in mat_def:
        flags |= MF_EMISSIVE
    return flags


def decimate_static(pos, nrm, tan, uv, idx, grid_m):
    q = np.round(pos / grid_m).astype(np.int32)
    uniq = {}
    vmap = np.zeros(len(pos), np.int32)
    keep = []
    for vi in range(len(pos)):
        key = (int(q[vi, 0]), int(q[vi, 1]), int(q[vi, 2]))
        if key not in uniq:
            uniq[key] = len(keep)
            keep.append(vi)
        vmap[vi] = uniq[key]
    keep = np.array(keep, dtype=np.int32)
    tris = vmap[idx.reshape(-1, 3)]
    valid = (tris[:, 0] != tris[:, 1]) & (tris[:, 1] != tris[:, 2]) & (tris[:, 0] != tris[:, 2])
    tris = tris[valid]
    if len(tris) == 0:
        return pos, nrm, tan, uv, idx
    return pos[keep], nrm[keep], tan[keep], uv[keep], tris.reshape(-1).astype(np.uint32)


class TexturePool:
    def __init__(self):
        self.items = []  # (key, w, h, ch, comp)
        self.by_hash = {}

    def add_image(self, key, pil_img, max_sz, want_rgba=False, tag="col"):
        im = pil_img.convert("RGBA" if want_rgba else "RGB")
        if max(im.size) > max_sz:
            im = im.resize((max_sz, max_sz), Image.Resampling.LANCZOS)
        w, h = im.size
        ch = 4 if want_rgba else 3
        raw = im.tobytes()
        digest = hashlib.md5(f"{w}x{h}x{ch}:{tag}:".encode() + raw).hexdigest()
        if digest in self.by_hash:
            return self.by_hash[digest]
        comp = zlib.compress(raw, level=6)
        idx = len(self.items)
        self.items.append((key, w, h, ch, comp))
        self.by_hash[digest] = idx
        return idx

    def add_glb_image(self, gltf, buf, tex_info, max_sz, want_rgba=False, tag="col", tint_fn=None):
        if not tex_info:
            return -1
        t_idx = tex_info.get("index")
        if t_idx is None or t_idx >= len(gltf.get("textures", [])):
            return -1
        src_img = gltf["textures"][t_idx].get("source")
        if src_img is None or src_img >= len(gltf.get("images", [])):
            return -1
        im_def = gltf["images"][src_img]
        if "bufferView" in im_def:
            bv = gltf["bufferViews"][im_def["bufferView"]]
            raw = buf[bv.get("byteOffset", 0) : bv.get("byteOffset", 0) + bv["byteLength"]]
            pil = Image.open(io.BytesIO(raw))
        elif "uri" in im_def:
            # External fallback if any
            return -1
        else:
            return -1
        if tint_fn is not None:
            pil = tint_fn(pil)
        return self.add_image(f"img_{len(self.items)}", pil, max_sz, want_rgba, tag)


def extract_model(path, tex_pool, scale=1.0, target_height=None, center_xz=False, ground_y=True,
                  max_tex_sz=256, is_vehicle=False, make_lod1_grid=None, ext_tex=None, tint_atlas_fn=None):
    gltf, buf = load_asset(path)
    nodes = gltf["nodes"]
    locs = {i: np.array(n.get("translation", [0, 0, 0]), np.float64) for i, n in enumerate(nodes)}
    rots = {i: np.array(n.get("rotation", [0, 0, 0, 1]), np.float64) for i, n in enumerate(nodes)}
    scls = {i: np.array(n.get("scale", [1, 1, 1]), np.float64) for i, n in enumerate(nodes)}
    W = compute_world_pose(gltf, locs, rots, scls)

    # First collect all raw primitives in world space
    raw_parts = []
    mats = gltf.get("materials", [])
    ext_tex_idx = -1
    if ext_tex and os.path.isfile(ext_tex):
        ext_tex_idx = tex_pool.add_image(os.path.basename(ext_tex), Image.open(ext_tex), max_tex_sz, False, "ext")

    mat_cache = {}
    def get_mat(mi):
        if mi in mat_cache and tint_atlas_fn is None:
            return mat_cache[mi]
        mdef = mats[mi] if mi < len(mats) else {}
        pbr = mdef.get("pbrMetallicRoughness", {})
        bc = list(pbr.get("baseColorFactor", [1.0, 1.0, 1.0, 1.0]))
        em = list(mdef.get("emissiveFactor", [0.0, 0.0, 0.0]))
        met = float(pbr.get("metallicFactor", 0.0))
        rgh = float(pbr.get("roughnessFactor", 0.72))
        flags = classify_mat_flags(mdef)
        mname = mdef.get("name", "")
        tfn = tint_atlas_fn if ("car_atlas" in mname.lower()) else None
        tb = tex_pool.add_glb_image(gltf, buf, pbr.get("baseColorTexture"), max_tex_sz, (flags & MF_ALPHA_BLEND) != 0, "base", tfn)
        if tb < 0 and ext_tex_idx >= 0:
            tb = ext_tex_idx
        tn = tex_pool.add_glb_image(gltf, buf, mdef.get("normalTexture"), min(256, max_tex_sz), False, "nrm")
        ta = tex_pool.add_glb_image(gltf, buf, pbr.get("metallicRoughnessTexture"), min(256, max_tex_sz), False, "arm")
        te = tex_pool.add_glb_image(gltf, buf, mdef.get("emissiveTexture"), min(256, max_tex_sz), False, "emit")
        rec = (bc, em, met, rgh, flags, tb, tn, ta, te)
        mat_cache[mi] = rec
        return rec

    for ni, node in enumerate(nodes):
        if "mesh" not in node:
            continue
        M = W[ni]
        M3 = M[:3, :3]
        try:
            N3 = np.linalg.inv(M3).T
        except np.linalg.LinAlgError:
            N3 = np.eye(3)
        nname = node.get("name", "")
        role = node_role(nname) if is_vehicle else ROLE_BODY
        mesh = gltf["meshes"][node["mesh"]]
        for prim in mesh.get("primitives", []):
            attrs = prim["attributes"]
            if "POSITION" not in attrs:
                continue
            pos = read_acc(gltf, buf, attrs["POSITION"]).astype(np.float64)
            pos = (M @ np.hstack([pos, np.ones((len(pos), 1))]).T).T[:, :3]
            if "NORMAL" in attrs:
                nrm = read_acc(gltf, buf, attrs["NORMAL"]).astype(np.float64)
                nrm = (N3 @ nrm.T).T
                nrm /= np.maximum(1e-8, np.linalg.norm(nrm, axis=1, keepdims=True))
            else:
                nrm = np.tile([0.0, 1.0, 0.0], (len(pos), 1))
            uv = read_acc(gltf, buf, attrs["TEXCOORD_0"]).astype(np.float32) if "TEXCOORD_0" in attrs else np.zeros((len(pos), 2), np.float32)
            idx = read_acc(gltf, buf, prim["indices"]).astype(np.uint32).reshape(-1) if "indices" in prim else np.arange(len(pos), dtype=np.uint32)
            col = read_acc(gltf, buf, attrs["COLOR_0"]).astype(np.float32) if "COLOR_0" in attrs else np.ones((len(pos), 4), np.float32)
            if col.shape[1] == 3:
                col = np.hstack([col, np.ones((len(col), 1), np.float32)])
            mat = get_mat(prim.get("material", 0))
            raw_parts.append({
                "role": role,
                "mat": mat,
                "pos": pos,
                "nrm": nrm,
                "uv": uv,
                "col": col,
                "idx": idx,
            })

    if not raw_parts:
        return None

    all_pos = np.vstack([p["pos"] for p in raw_parts])
    gmin = np.min(all_pos, axis=0)
    gmax = np.max(all_pos, axis=0)
    cur_h = max(1e-5, float(gmax[1] - gmin[1]))
    s = (target_height / cur_h) if target_height is not None else scale

    cx = 0.5 * (gmin[0] + gmax[0]) if center_xz else 0.0
    cz = 0.5 * (gmin[2] + gmax[2]) if center_xz else 0.0
    cy = gmin[1] if ground_y else 0.5 * (gmin[1] + gmax[1])

    def finalize_part(p, grid_m=None):
        pos = (p["pos"] - np.array([cx, cy, cz])) * s
        nrm = p["nrm"]
        uv = p["uv"]
        idx = p["idx"]
        col = p["col"]
        tan = compute_tangents(pos, nrm, uv, idx)
        if grid_m is not None and len(idx) // 3 > 120:
            pos, nrm, tan, uv, idx = decimate_static(pos, nrm, tan, uv, idx, grid_m)
            # Re-match col length
            col = np.ones((len(pos), 4), np.float32)
        pivot = np.mean(pos, axis=0).astype(np.float32) if p["role"] != ROLE_BODY else np.zeros(3, np.float32)
        return {
            "role": p["role"],
            "pivot": pivot,
            "mat": p["mat"],
            "pos": pos.astype(np.float32),
            "nrm": nrm.astype(np.float32),
            "tan": tan.astype(np.float32),
            "uv": uv.astype(np.float32),
            "col": col.astype(np.float32),
            "idx": idx.astype(np.uint32),
        }

    lod0 = [finalize_part(p) for p in raw_parts]
    lod1 = [finalize_part(p, make_lod1_grid) for p in raw_parts] if make_lod1_grid else []

    fpos = np.vstack([p["pos"] for p in lod0])
    bmin = np.min(fpos, axis=0).astype(np.float32)
    bmax = np.max(fpos, axis=0).astype(np.float32)
    return {"bmin": bmin, "bmax": bmax, "lod0": lod0, "lod1": lod1}


def tint_car_fn(target_rgb):
    def _fn(im):
        arr = np.array(im.convert("RGB"), dtype=np.float32)
        # Shift painted car body pixels (skip dark tire/window grey/black/white)
        mx = np.max(arr, axis=2)
        mn = np.min(arr, axis=2)
        sat = (mx - mn) / np.maximum(1.0, mx)
        paint = (sat > 0.25) & (mx > 40)
        lum = np.mean(arr, axis=2, keepdims=True) / 255.0
        t = np.array(target_rgb, np.float32)[None, None, :]
        arr[paint] = np.clip((lum[paint] * 0.75 + 0.25) * t, 0, 255)
        return Image.fromarray(arr.astype(np.uint8))
    return _fn


def main():
    tex_pool = TexturePool()
    mat_list = []
    mat_map = {}

    def intern_mat(m):
        key = (tuple(round(x, 3) for x in m[0]), tuple(round(x, 3) for x in m[1]),
               round(m[2], 3), round(m[3], 3), m[4], m[5], m[6], m[7], m[8])
        if key in mat_map:
            return mat_map[key]
        idx = len(mat_list)
        mat_list.append(m)
        mat_map[key] = idx
        return idx

    models = {}

    # 1. Vehicles (real scale 20.0, LOD0 + real _lod1.glb, wheel & siren sub-nodes)
    veh_names = [
        "police", "suv_black", "suv_grey", "coupe_navy", "coupe_yellow",
        "sedan_red", "sedan_blue", "sedan_silver", "sedan_white",
        "hatchback_red", "taxi", "van_white", "ambulance",
    ]
    for vn in veh_names:
        m0 = extract_model(f"{RAW}/vehicles/{vn}.glb", tex_pool, scale=20.0, center_xz=True, ground_y=True, max_tex_sz=512, is_vehicle=True)
        m1 = extract_model(f"{RAW}/vehicles/{vn}_lod1.glb", tex_pool, scale=20.0, center_xz=True, ground_y=True, max_tex_sz=256, is_vehicle=True)
        if m0:
            m0["lod1"] = m1["lod0"] if m1 else []
            models[f"veh_{vn}"] = m0

    # Custom Los O'conners Crimson Muscle Coupe & Rival Cobalt Coupe variants
    m_loc = extract_model(f"{RAW}/vehicles/coupe_navy.glb", tex_pool, scale=20.0, center_xz=True, ground_y=True, max_tex_sz=512, is_vehicle=True, tint_atlas_fn=tint_car_fn([178, 26, 34]))
    m_loc1 = extract_model(f"{RAW}/vehicles/coupe_navy_lod1.glb", tex_pool, scale=20.0, center_xz=True, ground_y=True, max_tex_sz=256, is_vehicle=True, tint_atlas_fn=tint_car_fn([178, 26, 34]))
    if m_loc:
        m_loc["lod1"] = m_loc1["lod0"] if m_loc1 else []
        models["veh_coupe_crimson"] = m_loc

    # Helicopter (for 6-star pursuit)
    m_heli = extract_model(f"{RAW}/vehicles/helicopter.glb", tex_pool, scale=20.0, center_xz=True, ground_y=True, max_tex_sz=256, is_vehicle=True, make_lod1_grid=0.35)
    if m_heli:
        models["veh_helicopter"] = m_heli

    # 2. Urban Buildings, Warehouses, Hideouts (scale=20.0 -> 18.8m lot footprint, deduplicated 256px textures, LOD1 decimation!)
    bldg_specs = [
        ("bldg_police_station", "buildings/police_station.glb"),
        ("bldg_city_hall", "buildings/city_hall.glb"),
        ("bldg_hospital", "buildings/hospital.glb"),
        ("bldg_park", "buildings/park.glb"),
        ("bldg_bank", "zones/c1/bank.glb"),
        ("bldg_cafe", "zones/c1/cafe.glb"),
        ("bldg_corner_store", "zones/c1/corner_store.glb"),
        ("bldg_mini_mart", "zones/c1/mini_mart.glb"),
        ("bldg_shop_row", "zones/c1/shop_row.glb"),
        ("bldg_office_glass", "zones/c2/office_glass.glb"),
        ("bldg_office_loft", "zones/c2/office_loft.glb"),
        ("bldg_sky_deco", "zones/c3/sky_deco.glb"),
        ("bldg_sky_glass", "zones/c3/sky_glass.glb"),
        ("bldg_warehouse", "zones/i1/warehouse_steel.glb"),
        ("bldg_depot", "zones/i1/depot_cladded.glb"),
        ("bldg_storage_yard", "zones/i1/storage_yard.glb"),
        ("bldg_workshop", "zones/i1/workshop_sawtooth.glb"),
        ("bldg_factory", "zones/i2/factory_brick.glb"),
        ("bldg_house_bungalow", "zones/r1/house_bungalow.glb"),
        ("bldg_house_modern", "zones/r1/house_modern.glb"),
        ("bldg_walkup_brick", "zones/r2/walkup_brick.glb"),
        ("bldg_walkup_yellow", "zones/r2/walkup_yellow.glb"),
        ("bldg_townhouse", "zones/r2/townhouse_row.glb"),
        ("bldg_tower_brick", "zones/r3/tower_brick_point.glb"),
    ]
    for mid, rel in bldg_specs:
        m = extract_model(f"{RAW}/{rel}", tex_pool, scale=20.0, center_xz=True, ground_y=True, max_tex_sz=256, make_lod1_grid=0.55)
        if m:
            models[mid] = m

    # 3. Roads (exact 20m x 20m city grid tiles)
    for rname in ["road_straight", "road_straight_lights", "road_corner", "road_cross", "road_tee"]:
        m = extract_model(f"{RAW}/roads/{rname}.glb", tex_pool, scale=20.0, center_xz=True, ground_y=True, max_tex_sz=256)
        if m:
            models[rname] = m

    # 4. Street Props & Urban Decorations
    prop_specs = [
        ("prop_hydrant", "props/hydrant.glb", 20.0, None, None),
        ("prop_lamp_classic", "props/lamp_classic.glb", 20.0, None, None),
        ("prop_lamp_double", "props/lamp_double.glb", 20.0, None, None),
        ("prop_bench", "props/bench_modern.glb", 20.0, None, None),
        ("prop_billboard", "props/billboard.glb", 20.0, None, None),
        ("prop_bus_stop", "props/bus_stop.glb", 20.0, None, None),
        ("prop_bus_shelter", "street/bus_shelter.glb", 20.0, None, None),
        ("prop_bollard", "props/bollard.glb", 20.0, None, None),
        ("prop_cone", "props/cone.glb", 20.0, None, None),
        ("prop_trash_bin", "props/trash_bin.glb", 1.0, 1.05, None),
        ("prop_tree_oak", "props/tree_oak.glb", 20.0, None, None),
        ("prop_tree_tall", "props/tree_tall.glb", 20.0, None, f"{RAW}/props/tree_tall_colormap.png"),
        ("prop_traffic_light", "props/TrafficLight.glb", 1.0, 4.6, None),
        ("prop_sign_stop", "props/Sign_Stop.glb", 1.0, 2.3, None),
        ("prop_fence", "props/Fence.glb", 1.0, 1.5, None),
        ("prop_ac", "props/AC.glb", 1.0, 0.75, None),
        ("prop_tv", "props/TV_1.glb", 1.0, 0.85, None),
        ("prop_trashcan", "props/Trashcan.glb", 1.0, 1.0, None),
        ("prop_phone", "props/Phone.glb", 1.0, 0.17, None),
        ("prop_radio", "props/Radio.glb", 1.0, 0.24, None),
        ("prop_medkit", "props/FirstAidKit.glb", 1.0, 0.35, None),
        ("prop_gascan", "props/GasCan.glb", 1.0, 0.45, None),
    ]
    for pid, rel, sc, th, etex in prop_specs:
        m = extract_model(f"{RAW}/{rel}", tex_pool, scale=sc, target_height=th, center_xz=True, ground_y=True, max_tex_sz=256, ext_tex=etex)
        if m:
            models[pid] = m

    # 5. Weapons Props (realistic scale normalized to pistol/rifle sizes)
    weapon_specs = [
        ("wpn_pistol", "weapons/pistol.glb", 0.20),
        ("wpn_revolver", "weapons/revolver.glb", 0.22),
        ("wpn_uzi", "weapons/machine_pistol.glb", 0.22),
        ("wpn_smg", "weapons/smg.glb", 0.24),
        ("wpn_shotgun", "weapons/shotgun.glb", 0.23),
        ("wpn_carbine", "weapons/carbine.glb", 0.25),
        ("wpn_knife", "weapons/knife_sharp.glb", 0.34),
        ("wpn_axe", "weapons/Axe.glb", 0.26),
    ]
    for wid, rel, th in weapon_specs:
        m = extract_model(f"{RAW}/{rel}", tex_pool, scale=1.0, target_height=th, center_xz=True, ground_y=False, max_tex_sz=128)
        if m:
            models[wid] = m

    # Resolve material indices & print summary
    total_lod0_tris = 0
    for k, m in models.items():
        for p in m["lod0"] + m["lod1"]:
            p["mat_idx"] = intern_mat(p["mat"])
        t0 = sum(len(p["idx"]) // 3 for p in m["lod0"])
        t1 = sum(len(p["idx"]) // 3 for p in m["lod1"])
        total_lod0_tris += t0
        sz = m["bmax"] - m["bmin"]
        print(f"  {k:22s} LOD0={t0:5d} tris LOD1={t1:5d} size=({sz[0]:.2f},{sz[1]:.2f},{sz[2]:.2f})")

    # Write HUPK binary pack
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "wb") as f:
        f.write(b"HUPK")
        f.write(struct.pack("<IIII", 1, len(tex_pool.items), len(mat_list), len(models)))
        for key, w, h, ch, comp in tex_pool.items:
            kb = key.encode("utf-8")
            f.write(struct.pack("<H H H B I", len(kb), w, h, ch, len(comp)))
            f.write(kb)
            f.write(comp)
        for bc, em, met, rgh, flags, tb, tn, ta, te in mat_list:
            f.write(struct.pack(
                "<4f 3f ff I iiii",
                bc[0], bc[1], bc[2], bc[3],
                em[0], em[1], em[2],
                met, rgh, flags, tb, tn, ta, te
            ))
        for k, m in models.items():
            kb = k.encode("utf-8")
            f.write(struct.pack("<H 3f 3f H H", len(kb), m["bmin"][0], m["bmin"][1], m["bmin"][2],
                                m["bmax"][0], m["bmax"][1], m["bmax"][2], len(m["lod0"]), len(m["lod1"])))
            f.write(kb)
            for p in m["lod0"] + m["lod1"]:
                nv = len(p["pos"])
                ni = len(p["idx"])
                f.write(struct.pack("<B 3f I I I", p["role"], p["pivot"][0], p["pivot"][1], p["pivot"][2],
                                    p["mat_idx"], nv, ni))
                dt = np.dtype([
                    ("pos", "<3f4"), ("nrm", "<3f4"), ("tan", "<4f4"),
                    ("uv", "<2f4"), ("col", "<4f4"),
                ])
                arr = np.empty(nv, dtype=dt)
                arr["pos"] = p["pos"]
                arr["nrm"] = p["nrm"]
                arr["tan"] = p["tan"]
                arr["uv"] = p["uv"]
                arr["col"] = p["col"]
                f.write(arr.tobytes())
                f.write(p["idx"].astype("<u4").tobytes())

    print(f"Wrote {len(models)} models ({total_lod0_tris} LOD0 tris), {len(mat_list)} mats, {len(tex_pool.items)} unique textures -> {OUT} ({os.path.getsize(OUT)/1024/1024:.2f} MB)")


if __name__ == "__main__":
    main()
