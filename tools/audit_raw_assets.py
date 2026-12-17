#!/usr/bin/env python3
"""Audit bounding boxes, scales, tris, materials, textures, and bone hierarchies across all downloaded GLBs."""
import glob
import json
import os
import struct
import numpy as np


def load_glb(path):
    with open(path, "rb") as f:
        data = f.read()
    magic, ver, length = struct.unpack_from("<III", data, 0)
    assert magic == 0x46546C67, f"Not GLB: {path}"
    off = 12
    gltf = None
    buf = b""
    while off < length:
        clen, ctype = struct.unpack_from("<II", data, off)
        off += 8
        payload = data[off : off + clen]
        off += clen
        if ctype == 0x4E4F534A:
            gltf = json.loads(payload.decode("utf-8"))
        elif ctype == 0x004E4942:
            buf = payload
    return gltf, buf


def get_accessor_stats(gltf, acc_idx):
    acc = gltf["accessors"][acc_idx]
    return acc.get("min"), acc.get("max"), acc["count"]


def inspect_bounds(path):
    gltf, _ = load_glb(path)
    mins, maxs = [], []
    tris = 0
    for m in gltf.get("meshes", []):
        for p in m.get("primitives", []):
            pos_idx = p["attributes"].get("POSITION")
            if pos_idx is not None:
                mn, mx, cnt = get_accessor_stats(gltf, pos_idx)
                if mn and mx:
                    mins.append(mn)
                    maxs.append(mx)
            if "indices" in p:
                tris += gltf["accessors"][p["indices"]]["count"] // 3
    if mins:
        gmin = np.min(mins, axis=0)
        gmax = np.max(maxs, axis=0)
        sz = gmax - gmin
    else:
        gmin = gmax = sz = np.zeros(3)
    return tris, gmin, gmax, sz, len(gltf.get("images", [])), len(gltf.get("materials", []))


def main():
    base = "/root/HandsUp/raw_assets"
    for cat in ["vehicles", "buildings", "zones/c1", "zones/c2", "zones/c3", "zones/i1", "zones/i2", "zones/r1", "zones/r2", "zones/r3", "roads", "props", "street", "weapons"]:
        p = os.path.join(base, cat)
        files = sorted(glob.glob(os.path.join(p, "*.glb")))
        if not files:
            continue
        print(f"\n=== {cat.upper()} ({len(files)} glbs) ===")
        for f in files:
            if f.endswith("_lod1.glb"):
                continue
            tris, mn, mx, sz, nimg, nmat = inspect_bounds(f)
            print(f"  {os.path.basename(f):26s} tris={tris:6d} imgs={nimg:2d} mats={nmat:2d} size=({sz[0]:.2f}, {sz[1]:.2f}, {sz[2]:.2f}) minY={mn[1]:.2f}")

    print("\n=== CHARACTERS ===")
    for f in sorted(glob.glob(os.path.join(base, "characters/*.glb"))):
        if f.endswith("_lod1.glb"):
            continue
        tris, mn, mx, sz, nimg, nmat = inspect_bounds(f)
        gltf, _ = load_glb(f)
        skins = gltf.get("skins", [])
        nj = len(skins[0]["joints"]) if skins else 0
        print(f"  {os.path.basename(f):26s} tris={tris:6d} joints={nj:2d} mats={nmat:2d} size=({sz[0]:.2f}, {sz[1]:.2f}, {sz[2]:.2f}) minY={mn[1]:.3f}")

    print("\n=== ANIMATION CLIPS ===")
    for f in sorted(glob.glob(os.path.join(base, "anim/*.glb"))):
        gltf, _ = load_glb(f)
        anims = gltf.get("animations", [])
        skins = gltf.get("skins", [])
        nj = len(skins[0]["joints"]) if skins else 0
        print(f"  {os.path.basename(f):26s} joints={nj:2d} anims={len(anims)}")
        for a in anims[:8]:
            print(f"     - {a.get('name','')}: {len(a.get('channels',[]))} channels")


if __name__ == "__main__":
    main()
