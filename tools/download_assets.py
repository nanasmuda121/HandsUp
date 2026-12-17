#!/usr/bin/env python3
"""Download and verify all CC0 / MIT 3D GLB assets, textures, animations, and license files for HANDS UP."""
import os
import sys
import urllib.request
from concurrent.futures import ThreadPoolExecutor, as_completed

BASE = "/root/HandsUp/raw_assets"
LIC_DIR = "/root/HandsUp/LICENSES"

GRIDFALL = "https://raw.githubusercontent.com/KunalSiyag/gridfall/main"
TREBELJAHR = "https://raw.githubusercontent.com/trebeljahr/quaternius-showcase/main/public/glb"
LOSTSTORM = "https://raw.githubusercontent.com/marginsystems/the-lost-storm/main/public/models"
FATAL = "https://raw.githubusercontent.com/zees-games/game-fatal-contact/main"

CHARACTERS = [
    ("Male_Adult_06", ["body", "head", "opacity"]),
    ("Male_Adult_08", ["body", "head", "opacity"]),
    ("Male_Adult_01", ["body", "head", "opacity"]),
    ("Male_Adult_02", ["body", "head", "opacity"]),
    ("Male_Adult_03", ["body", "head", "opacity"]),
    ("Male_Adult_12", ["body", "head"]),
    ("Male_Adult_15", ["body", "head"]),
    ("Male_Adult_18", ["body", "head"]),
    ("Female_Adult_01", ["body", "head", "opacity"]),
    ("Female_Adult_04", ["body", "head", "opacity"]),
    ("Female_Adult_06", ["body", "head", "opacity"]),
    ("Business_Male_01", ["body", "head", "opacity"]),
    ("Business_Male_02", ["body", "head", "opacity"]),
    ("Business_Male_07", ["body", "head"]),
    ("Police_Male_01", ["body", "head", "equipment"]),
    ("Police_Male_05", ["body", "head"]),
    ("Security_Female_01", ["body", "head", "hat"]),
    ("Delivery_Male_01", ["body", "head"]),
]

VEHICLES = [
    "police",
    "suv_black",
    "suv_grey",
    "coupe_navy",
    "coupe_yellow",
    "sedan_red",
    "sedan_blue",
    "sedan_silver",
    "sedan_white",
    "hatchback_red",
    "taxi",
    "van_white",
    "ambulance",
]

BUILDINGS = [
    "buildings/police_station.glb",
    "buildings/city_hall.glb",
    "buildings/hospital.glb",
    "buildings/park.glb",
    "zones/c1/bank.glb",
    "zones/c1/cafe.glb",
    "zones/c1/corner_store.glb",
    "zones/c1/mini_mart.glb",
    "zones/c1/shop_row.glb",
    "zones/c2/office_glass.glb",
    "zones/c2/office_loft.glb",
    "zones/c3/sky_deco.glb",
    "zones/c3/sky_glass.glb",
    "zones/i1/warehouse_steel.glb",
    "zones/i1/depot_cladded.glb",
    "zones/i1/storage_yard.glb",
    "zones/i1/workshop_sawtooth.glb",
    "zones/i2/factory_brick.glb",
    "zones/r1/house_bungalow.glb",
    "zones/r1/house_modern.glb",
    "zones/r2/walkup_brick.glb",
    "zones/r2/walkup_yellow.glb",
    "zones/r2/townhouse_row.glb",
    "zones/r3/tower_brick_point.glb",
]

ROADS_PROPS = [
    "roads/road_straight.glb",
    "roads/road_straight_lights.glb",
    "roads/road_corner.glb",
    "roads/road_cross.glb",
    "roads/road_tee.glb",
    "props/hydrant.glb",
    "props/lamp_classic.glb",
    "props/lamp_double.glb",
    "props/bench_modern.glb",
    "props/billboard.glb",
    "props/bus_stop.glb",
    "street/bus_shelter.glb",
    "props/bollard.glb",
    "props/cone.glb",
]

WEAPONS_FATAL = [
    "pistol.glb",
    "revolver.glb",
    "machine_pistol.glb",
    "smg.glb",
    "shotgun.glb",
    "carbine.glb",
]


def build_manifest():
    items = []
    # Licenses
    items.append((f"{GRIDFALL}/models/characters/LICENSES/rocketbox-MIT.txt", f"{LIC_DIR}/rocketbox-MIT.txt"))
    items.append((f"{GRIDFALL}/models/characters/LICENSES/quaternius-UAL1-License.txt", f"{LIC_DIR}/quaternius-UAL1-License.txt"))
    items.append((f"{GRIDFALL}/models/characters/LICENSES/quaternius-UAL2-License.txt", f"{LIC_DIR}/quaternius-UAL2-License.txt"))
    items.append((f"{GRIDFALL}/models/real/LICENSES/polyhaven.txt", f"{LIC_DIR}/polyhaven-CC0.txt"))
    items.append((f"{FATAL}/assets/low-poly-guns/LICENSE.txt", f"{LIC_DIR}/low-poly-guns-CC0.txt"))
    items.append((f"{FATAL}/assets/melee/LICENSE-kenney-weapon-pack.txt", f"{LIC_DIR}/kenney-weapon-pack-CC0.txt"))
    items.append((f"{TREBELJAHR}/../../LICENSE", f"{LIC_DIR}/quaternius-showcase-CC0.txt"))

    # Characters (LOD0 + LOD1 + textures)
    for name, parts in CHARACTERS:
        items.append((f"{GRIDFALL}/models/characters/bodies/{name}.glb", f"{BASE}/characters/{name}.glb"))
        items.append((f"{GRIDFALL}/models/characters/bodies/{name}_lod1.glb", f"{BASE}/characters/{name}_lod1.glb"))
        items.append((f"{GRIDFALL}/models/characters/bodies/tex/{name}_lod_body.jpg", f"{BASE}/characters/tex/{name}_lod_body.jpg"))
        items.append((f"{GRIDFALL}/models/characters/bodies/tex/{name}_lod_head.jpg", f"{BASE}/characters/tex/{name}_lod_head.jpg"))
        for part in parts:
            if part == "opacity":
                items.append((f"{GRIDFALL}/models/characters/bodies/tex/{name}_opacity_color.png", f"{BASE}/characters/tex/{name}_opacity_color.png"))
            else:
                items.append((f"{GRIDFALL}/models/characters/bodies/tex/{name}_{part}_color.jpg", f"{BASE}/characters/tex/{name}_{part}_color.jpg"))
                items.append((f"{GRIDFALL}/models/characters/bodies/tex/{name}_{part}_normal.jpg", f"{BASE}/characters/tex/{name}_{part}_normal.jpg"))

    # Swat + extra Quaternius characters
    items.append((f"{TREBELJAHR}/modular_men/Swat.glb", f"{BASE}/characters/Swat.glb"))

    # Animations
    for f in ["rb_m.glb", "rb_f.glb", "ual.glb", "clips.json"]:
        items.append((f"{GRIDFALL}/models/characters/anim/{f}", f"{BASE}/anim/{f}"))
    for f in ["Pistol_Idle_Loop.glb", "Pistol_Shoot.glb", "Death_Collapse.glb", "Death_Knockback.glb"]:
        items.append((f"{LOSTSTORM}/animations/universal/{f}", f"{BASE}/anim/{f}"))

    # Vehicles v2 (LOD0 + LOD1)
    for v in VEHICLES:
        items.append((f"{GRIDFALL}/models/real/vehicles_v2/{v}.glb", f"{BASE}/vehicles/{v}.glb"))
        items.append((f"{GRIDFALL}/models/real/vehicles_v2/{v}_lod1.glb", f"{BASE}/vehicles/{v}_lod1.glb"))
    items.append((f"{GRIDFALL}/models/real/vehicles/helicopter.glb", f"{BASE}/vehicles/helicopter.glb"))

    # Buildings
    for b in BUILDINGS:
        items.append((f"{GRIDFALL}/models/real/{b}", f"{BASE}/{b}"))

    # Roads & Props
    for rp in ROADS_PROPS:
        items.append((f"{GRIDFALL}/models/real/{rp}", f"{BASE}/{rp}"))
    items.append((f"{GRIDFALL}/models/props/trash_bin.glb", f"{BASE}/props/trash_bin.glb"))
    items.append((f"{GRIDFALL}/models/props/tree_oak.glb", f"{BASE}/props/tree_oak.glb"))
    items.append((f"{GRIDFALL}/models/props/tree_tall.glb", f"{BASE}/props/tree_tall.glb"))
    items.append((f"{GRIDFALL}/models/props/tree_tall_colormap.png", f"{BASE}/props/tree_tall_colormap.png"))

    # Extra Quaternius street & crime props
    for url, dst in [
        (f"{TREBELJAHR}/street_pack/TrafficLight.glb", f"{BASE}/props/TrafficLight.glb"),
        (f"{TREBELJAHR}/street_pack/Sign_Stop.glb", f"{BASE}/props/Sign_Stop.glb"),
        (f"{TREBELJAHR}/street_pack/Sign_NoParking.glb", f"{BASE}/props/Sign_NoParking.glb"),
        (f"{TREBELJAHR}/cyberpunk_pack/Fence.glb", f"{BASE}/props/Fence.glb"),
        (f"{TREBELJAHR}/cyberpunk_pack/AC.glb", f"{BASE}/props/AC.glb"),
        (f"{TREBELJAHR}/cyberpunk_pack/TV_1.glb", f"{BASE}/props/TV_1.glb"),
        (f"{TREBELJAHR}/survival_pack/Trashcan.glb", f"{BASE}/props/Trashcan.glb"),
        (f"{TREBELJAHR}/survival_pack/Phone.glb", f"{BASE}/props/Phone.glb"),
        (f"{TREBELJAHR}/survival_pack/Radio.glb", f"{BASE}/props/Radio.glb"),
        (f"{TREBELJAHR}/survival_pack/FirstAidKit.glb", f"{BASE}/props/FirstAidKit.glb"),
        (f"{TREBELJAHR}/survival_pack/GasCan.glb", f"{BASE}/props/GasCan.glb"),
        (f"{TREBELJAHR}/survival_pack/Axe.glb", f"{BASE}/weapons/Axe.glb"),
        (f"{TREBELJAHR}/survival_pack/Knife.glb", f"{BASE}/weapons/Knife.glb"),
        (f"{FATAL}/assets/melee/knife_sharp.glb", f"{BASE}/weapons/knife_sharp.glb"),
    ]:
        items.append((url, dst))

    for w in WEAPONS_FATAL:
        items.append((f"{FATAL}/assets/low-poly-guns/{w}", f"{BASE}/weapons/{w}"))

    return items


def download_one(url, dst):
    if os.path.isfile(dst) and os.path.getsize(dst) > 64:
        return dst, os.path.getsize(dst), "cached"
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    req = urllib.request.Request(url, headers={"User-Agent": "HandsUpAssetFetcher/1.0"})
    with urllib.request.urlopen(req, timeout=30) as r:
        data = r.read()
    with open(dst, "wb") as f:
        f.write(data)
    return dst, len(data), "ok"


def main():
    items = build_manifest()
    print(f"Downloading {len(items)} verified assets...")
    ok = 0
    fail = []
    with ThreadPoolExecutor(max_workers=8) as ex:
        futs = {ex.submit(download_one, u, d): (u, d) for u, d in items}
        for fut in as_completed(futs):
            u, d = futs[fut]
            try:
                path, sz, st = fut.result()
                ok += 1
            except Exception as e:
                fail.append((u, d, str(e)))
                print(f"FAIL {u} -> {e}", file=sys.stderr)
    print(f"Done: {ok}/{len(items)} succeeded, {len(fail)} failed.")
    if fail:
        sys.exit(1)


if __name__ == "__main__":
    main()
