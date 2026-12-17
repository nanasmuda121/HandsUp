#!/usr/bin/env python3
"""Inspect glTF 2.0 / GLB structure: meshes, tris, materials, textures, skins, and animations."""
import json
import os
import struct
import sys


def read_glb_json(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] == b"glTF":
        magic, version, length = struct.unpack_from("<III", data, 0)
        off = 12
        gltf = None
        bin_chunk = b""
        while off < length:
            clen, ctype = struct.unpack_from("<II", data, off)
            off += 8
            payload = data[off : off + clen]
            off += clen
            if ctype == 0x4E4F534A:
                gltf = json.loads(payload.decode("utf-8"))
            elif ctype == 0x004E4942:
                bin_chunk = payload
        return gltf, bin_chunk
    return json.loads(data.decode("utf-8")), b""


def main():
    for p in sys.argv[1:]:
        print(f"=== {os.path.basename(p)} ({os.path.getsize(p)/1024:.1f} KB) ===")
        gltf, _ = read_glb_json(p)
        accessors = gltf.get("accessors", [])
        meshes = gltf.get("meshes", [])
        total_verts = 0
        total_tris = 0
        attrs_seen = set()
        for m in meshes:
            for prim in m.get("primitives", []):
                attrs = prim.get("attributes", {})
                attrs_seen.update(attrs.keys())
                if "POSITION" in attrs:
                    total_verts += accessors[attrs["POSITION"]]["count"]
                if "indices" in prim:
                    total_tris += accessors[prim["indices"]]["count"] // 3
                elif "POSITION" in attrs:
                    total_tris += accessors[attrs["POSITION"]]["count"] // 3
        print(f"  meshes={len(meshes)} verts={total_verts} tris={total_tris} attrs={sorted(attrs_seen)}")
        imgs = gltf.get("images", [])
        print(f"  images={len(imgs)} -> {[(im.get('uri','<embedded>'), im.get('mimeType','')) for im in imgs[:6]]}")
        mats = gltf.get("materials", [])
        print(f"  materials={len(mats)} -> {[m.get('name','') for m in mats[:6]]}")
        skins = gltf.get("skins", [])
        nodes = gltf.get("nodes", [])
        for si, s in enumerate(skins):
            jnames = [nodes[j].get("name", f"node_{j}") for j in s.get("joints", [])]
            print(f"  skin[{si}] joints={len(jnames)} first10={jnames[:10]}")
        anims = gltf.get("animations", [])
        if anims:
            print(f"  animations={len(anims)} -> {[a.get('name','') for a in anims[:15]]}")


if __name__ == "__main__":
    main()
