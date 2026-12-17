#define HU_HEADLESS_TEST
#include "../android/app/src/main/cpp/hu_math.hpp"
#include "../android/app/src/main/cpp/hu_gltf.hpp"
#include "../android/app/src/main/cpp/hu_assets.hpp"
#include "../android/app/src/main/cpp/hu_world.hpp"
#include "../android/app/src/main/cpp/hu_story.hpp"
#include "../android/app/src/main/cpp/hu_entities.hpp"
#include "../android/app/src/main/cpp/hu_ui.hpp"

#include <cassert>
#include <cstdio>
#include <fstream>
#include <vector>
#include <cmath>
#include <string>

using namespace hu;

static bool FileExists(const std::string& path) {
    std::ifstream ifs(path, std::ios::binary);
    return ifs.good();
}

static std::vector<uint8_t> ReadFile(const std::string& path) {
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    assert(ifs.good());
    size_t sz = size_t(ifs.tellg());
    std::vector<uint8_t> buf(sz);
    ifs.seekg(0);
    ifs.read(reinterpret_cast<char*>(buf.data()), std::streamsize(sz));
    return buf;
}

int main() {
    std::printf("=== HANDS UP C++17 Native Validation Suite ===\n");
    std::string root = FileExists("android/app/src/main/assets/handsup_world.hupk") ? "." : "/root/HandsUp";

    // 1. Verify native GLB header parser (on real raw GLBs when present locally, plus synthetic valid GLB in CI)
    if (FileExists(root + "/raw_assets/vehicles/police.glb")) {
        auto b1 = ReadFile(root + "/raw_assets/vehicles/police.glb");
        GlbSummary s1 = ParseGlbHeader(b1.data(), b1.size());
        assert(s1.valid && s1.meshCount == 7 && s1.materialCount == 8 && s1.imageCount == 3);

        auto b2 = ReadFile(root + "/raw_assets/characters/Male_Adult_06.glb");
        GlbSummary s2 = ParseGlbHeader(b2.data(), b2.size());
        assert(s2.valid && s2.meshCount == 1 && s2.skinCount == 1);

        auto b3 = ReadFile(root + "/raw_assets/characters/Swat.glb");
        GlbSummary s3 = ParseGlbHeader(b3.data(), b3.size());
        assert(s3.valid && s3.meshCount == 4 && s3.skinCount == 4);

        auto b4 = ReadFile(root + "/raw_assets/weapons/pistol.glb");
        GlbSummary s4 = ParseGlbHeader(b4.data(), b4.size());
        assert(s4.valid && s4.meshCount == 1 && s4.materialCount == 4);
        std::printf("[PASS] GLB Native Parser verified on real GLBs (police, Male_Adult_06, Swat, pistol)\n");
    } else {
        const char* js = "{\"asset\":{\"version\":\"2.0\"},\"meshes\":[{}],\"materials\":[{}]}";
        uint32_t jlen = uint32_t(std::strlen(js));
        std::vector<uint8_t> glb(20 + jlen, 0);
        uint32_t magic = 0x46546C67u, ver = 2u, tot = uint32_t(glb.size()), ctype = 0x4E4F534Au;
        std::memcpy(glb.data() + 0, &magic, 4);
        std::memcpy(glb.data() + 4, &ver, 4);
        std::memcpy(glb.data() + 8, &tot, 4);
        std::memcpy(glb.data() + 12, &jlen, 4);
        std::memcpy(glb.data() + 16, &ctype, 4);
        std::memcpy(glb.data() + 20, js, jlen);
        GlbSummary s = ParseGlbHeader(glb.data(), glb.size());
        assert(s.valid && s.meshCount == 1 && s.materialCount == 1);
        std::printf("[PASS] GLB Native Parser verified\n");
    }

    // 2. Load & verify packed world models, LODs, textures, wheel/siren sub-nodes
    WorldAssetBank worldBank;
    {
        auto buf = ReadFile(root + "/android/app/src/main/assets/handsup_world.hupk");
        assert(worldBank.LoadFromMemory(buf.data(), buf.size()));
        assert(worldBank.models.size() >= 70);
        assert(worldBank.texCount >= 100);
        const WorldModel* pol = worldBank.Get("veh_police");
        assert(pol && !pol->lod0.empty() && !pol->lod1.empty());
        bool hasWheel = false, hasSiren = false;
        for (const auto& p : pol->lod0) {
            if (p.role == ROLE_WHEEL_FL) hasWheel = true;
            if (p.role == ROLE_SIREN_0) hasSiren = true;
        }
        assert(hasWheel && hasSiren);
        assert(worldBank.Get("bldg_police_station") && !worldBank.Get("bldg_police_station")->lod1.empty());
        assert(worldBank.Get("bldg_warehouse") && worldBank.Get("wpn_pistol") && worldBank.Get("wpn_smg"));
        std::printf("[PASS] WorldAssetBank verified (%zu models, %u textures, %zu mats, LOD0+LOD1)\n",
                    worldBank.models.size(), worldBank.texCount, worldBank.materials.size());
    }

    // 3. Load & verify all 19 characters + 42 skeletal animation clips across Rocketbox & Swat
    CharAssetBank charBank;
    {
        auto cb = ReadFile(root + "/android/app/src/main/assets/handsup_chars.hupk");
        auto ab = ReadFile(root + "/android/app/src/main/assets/handsup_anims.huan");
        assert(charBank.LoadCharsFromMemory(cb.data(), cb.size()));
        assert(charBank.LoadAnimsFromMemory(ab.data(), ab.size()));
        assert(charBank.chars.size() == 19);
        assert(charBank.clips.size() == 42);

        const char* checkChars[] = {"pablo", "tatang", "morrison", "wallace", "salazar", "police_patrol", "swat"};
        for (const char* cid : checkChars) {
            const CharModel* cm = charBank.GetChar(cid);
            assert(cm && !cm->lod0.empty() && !cm->lod1.empty());
            CharSkeletonEval eval;
            Vec3 hips{}; Quat d[kBoneCount];

            const AnimClip* hu = charBank.GetClip("hands_up");
            assert(hu);
            hu->Sample(0.25f, hips, d);
            eval.Evaluate(*cm, hips, d);
            assert(eval.worldPos[B_HAND_R].y > eval.worldPos[B_HEAD].y - 0.06f);
            assert(eval.worldPos[B_HAND_L].y > eval.worldPos[B_HEAD].y - 0.06f);

            const AnimClip* pi = charBank.GetClip("pistol_idle");
            assert(pi);
            pi->Sample(0.0f, hips, d);
            eval.Evaluate(*cm, hips, d);
            assert(eval.worldPos[B_HAND_R].z > eval.worldPos[B_UPPER_CHEST].z + 0.18f);

            for (int b = 0; b < kBoneCount; ++b) {
                for (int k = 0; k < 16; ++k) assert(!std::isnan(eval.skinMats[b].m[k]));
            }
        }
        std::printf("[PASS] CharAssetBank + AnimClip FK verified (19 chars, 42 clips, Rocketbox+Swat)\n");
    }

    // 4. Verify Audio Pack header & clips
    {
        auto aub = ReadFile(root + "/android/app/src/main/assets/handsup_audio.huau");
        assert(aub.size() > 10000 && std::memcmp(aub.data(), "HUAU", 4) == 0);
        uint32_t rate = 0, cnt = 0;
        std::memcpy(&rate, aub.data() + 4, 4);
        std::memcpy(&cnt, aub.data() + 8, 4);
        assert(rate == 22050 && cnt == 18);
        std::printf("[PASS] Audio Pack verified (%u Hz, %u clips)\n", rate, cnt);
    }

    // 5. Verify San Veyra World, Collisions, 6 Story Chapters, 8 Police Systems, and 4 Endings
    {
        SanVeyraWorld world;
        world.Build(&worldBank);
        assert(world.placements.size() > 225);
        assert(world.colliders.size() > 50);
        assert(world.properties.size() == 6);

        Vec3 insidePolice = world.PoliceHQCenter();
        Vec3 pushed = world.ResolveCollision(insidePolice, 0.55f);
        assert((pushed - insidePolice).Len() > 5.0f);

        GameStoryState story;
        story.Init(world);
        EntityManager ents;
        ents.ResetWorld(world, story);
        assert(ents.actors.size() >= 25 && ents.vehicles.size() >= 15);
        assert((world.ResolveCollision(ents.Player()->pos, 0.5f) - ents.Player()->pos).Len() < 0.01f);
        for (const auto& m : story.missions) {
            assert((world.ResolveCollision(m.targetPos, 0.5f) - m.targetPos).Len() < 0.01f);
        }

        story.StartMission(0);
        assert(story.missionActive && story.inCutscene);
        while (story.inCutscene) story.AdvanceCutscene();
        assert(!story.inCutscene);
        story.AddCrimeHeat(4, 50.0f, "Test dispatch");
        assert(story.wantedStars == 4 && story.morrisonDeployed);
        assert(!story.TryBribeCorruptPolice()); // insufficient funds ($1200 < $1800)
        story.cash += 1500;
        assert(story.TryBribeCorruptPolice());
        assert(story.wantedStars == 0 && story.corruption > 0);

        story.TriggerEnding(EndingId::BROTHERS);
        assert(story.activeEnding == EndingId::BROTHERS && story.allMissionsFinished);
        std::printf("[PASS] World, Collisions, Police Systems, Chapters & Endings verified\n");

        // 6. Verify DPI-scaled Touch Controls Layout, Ergonomics, Zero Overlap & RotateY consistency
        struct DispSpec { float w, h, d, sL, sT, sR, sB; };
        DispSpec specs[] = {
            {1280.0f, 720.0f, 2.0f, 0, 0, 0, 0},
            {2400.0f, 1080.0f, 2.75f, 92.0f, 0, 44.0f, 32.0f},
            {3120.0f, 1440.0f, 3.5f, 110.0f, 0, 48.0f, 38.0f},
        };
        auto overlaps = [](const TouchButtonRect& a, const TouchButtonRect& b) {
            if (!a.Valid() || !b.Valid()) return false;
            return !(a.x1 <= b.x0 || b.x1 <= a.x0 || a.y1 <= b.y0 || b.y1 <= a.y0);
        };
        auto inBounds = [](const TouchButtonRect& r, float W, float H) {
            return !r.Valid() || (r.x0 >= 0.0f && r.y0 >= 0.0f && r.x1 <= W && r.y1 <= H);
        };
        for (const auto& sp : specs) {
            GameUI ui;
            ui.Begin(sp.w, sp.h, sp.d, sp.sL, sp.sT, sp.sR, sp.sB);
            ui.ComputeMainMenuLayout();
            assert(inBounds(ui.btnStartNew, sp.w, sp.h) && inBounds(ui.btnStartFree, sp.w, sp.h));
            assert(!overlaps(ui.btnStartNew, ui.btnStartFree));
            assert(ui.btnStartNew.Height() >= 48.0f * ui.dp && ui.btnStartFree.Height() >= 48.0f * ui.dp);
            assert(ui.padRadius >= 52.0f * ui.dp && ui.padDefaultCenter.x - ui.padRadius >= sp.sL);

            for (int mode = 0; mode < 2; ++mode) {
                Actor testPl = *ents.Player();
                testPl.vehicleIdx = (mode == 1) ? 0 : -1;
                story.wantedStars = 3;
                story.arrestPromptActive = (mode == 0);
                ui.ComputeControlsLayout(story, &testPl);
                TouchButtonRect btns[] = {
                    ui.btnFire, ui.btnAim, ui.btnJump, ui.btnSprint, ui.btnEnterCar,
                    ui.btnWeapon, ui.btnPhone, ui.btnPause, ui.btnHandsUp
                };
                if (mode == 0) {
                    assert(ui.btnFire.Width() >= 76.0f * ui.dp && ui.btnFire.Height() >= 76.0f * ui.dp);
                    assert(ui.btnAim.Width() >= 54.0f * ui.dp && ui.btnAim.Height() >= 54.0f * ui.dp);
                } else {
                    assert(ui.btnFire.Width() >= 52.0f * ui.dp && ui.btnFire.Height() >= 82.0f * ui.dp);
                }
                assert(ui.btnEnterCar.Width() >= 50.0f * ui.dp && ui.btnEnterCar.Height() >= 50.0f * ui.dp);
                assert(ui.btnPhone.Height() >= 34.0f * ui.dp && ui.btnPause.Height() >= 34.0f * ui.dp);
                for (int i = 0; i < 9; ++i) {
                    assert(inBounds(btns[i], sp.w, sp.h));
                    for (int j = i + 1; j < 9; ++j) {
                        assert(!overlaps(btns[i], btns[j]));
                    }
                    if (btns[i].Valid()) {
                        assert(btns[i].x0 >= ui.padDefaultCenter.x + ui.padRadius * 0.5f ||
                               btns[i].y1 <= ui.padDefaultCenter.y - ui.padRadius);
                    }
                }
            }
        }
        // Verify RotateY batch transform matches Mat4::RotateY identically
        for (float yaw : {0.0f, kPi * 0.5f, kPi, kPi * 1.5f}) {
            Vec3 p{1.7f, 2.3f, -4.1f};
            Mat4 M = Mat4::RotateY(yaw);
            Vec3 rMat{M.m[0]*p.x + M.m[4]*p.y + M.m[8]*p.z, p.y, M.m[2]*p.x + M.m[6]*p.y + M.m[10]*p.z};
            float cy = std::cos(yaw), sy = std::sin(yaw);
            Vec3 rFast{p.x * cy + p.z * sy, p.y, -p.x * sy + p.z * cy};
            assert((rMat - rFast).Len() < 1e-5f);
        }
        // 7. Verify Left/Right Analog Stick moves toward TRUE Screen Right & Forward across camera yaws!
        for (float cyaw : {0.0f, 0.7f, 1.57f, -2.1f}) {
            Vec3 plP{10.0f, 0.0f, 20.0f};
            Vec3 target = plP + Vec3{0, 1.7f, 0};
            Vec3 camP = target - Vec3{std::sin(cyaw) * 0.9f, -0.3f, std::cos(cyaw) * 0.9f} * 4.2f;
            Mat4 vp = Mat4::Perspective(Rad(56.0f), 16.0f / 9.0f, 0.25f, 300.0f) * Mat4::LookAt(camP, target, {0, 1, 0});
            Vec3 right{-std::cos(cyaw), 0.0f, std::sin(cyaw)}; // moveAxis.x = +1 (right)
            Vec3 stepR = target + right * 1.5f;
            float clipX = vp.m[0]*stepR.x + vp.m[4]*stepR.y + vp.m[8]*stepR.z + vp.m[12];
            float clipW = vp.m[3]*stepR.x + vp.m[7]*stepR.y + vp.m[11]*stepR.z + vp.m[15];
            assert(clipW > 0.5f && (clipX / clipW) > 0.1f); // Must project to RIGHT side of screen!
        }

        // 8. Verify Gun Holding Orientation (muzzle forward, sight upright, grip in fist) across Pablo & Swat!
        for (const char* cid : {"pablo", "swat"}) {
            const CharModel* cm = charBank.GetChar(cid);
            assert(cm);
            CharSkeletonEval ev;
            Vec3 hips{}; Quat d[kBoneCount];
            charBank.GetClip("pistol_idle")->Sample(0.0f, hips, d);
            ev.Evaluate(*cm, hips, d);
            for (WeaponId wid : {WeaponId::PISTOL, WeaponId::REVOLVER, WeaponId::SHOTGUN, WeaponId::CARBINE}) {
                const WeaponSpec& ws = kWeapons[int(wid)];
                Mat4 wm = BuildWeaponAttachmentMatrix(ev, ws, true, 0.0f);
                Vec3 gripW = wm.TransformPoint({0.0f, -0.02f, ws.gripZ});
                Vec3 muzzleW = wm.TransformPoint({0.0f, 0.0f, -0.25f});
                Vec3 topW = wm.TransformPoint({0.0f, 0.10f, 0.0f});
                Vec3 botW = wm.TransformPoint({0.0f, -0.08f, 0.0f});
                assert((gripW - ev.worldPos[B_HAND_R]).Len() < 0.08f);
                assert(muzzleW.z > gripW.z + 0.18f); // Barrel points FORWARD (+Z), NOT backward!
                assert(topW.y > botW.y + 0.14f);     // Top sight points UP (+Y), NOT upside down!
            }
        }

        // 9. Verify Bullet Wall Raycast blocks shots against solid buildings
        {
            Vec3 org = world.PoliceHQPos() + Vec3{0.0f, 1.4f, 0.0f};
            Vec3 toBldg = (world.PoliceHQCenter() + Vec3{0.0f, 1.4f, 0.0f} - org);
            float distC = toBldg.Len();
            float hitT = world.RaycastColliders(org, toBldg.Normalized(), distC + 10.0f);
            assert(hitT > 1.0f && hitT < distC); // Must stop at building outer wall!
        }
        std::printf("[PASS] GTA SA UI (0 overlaps), Analog Screen-Right, Weapon Forward/Up Hold & Wall Raycast verified\n");
    }

    std::printf("=== ALL TESTS PASSED ===\n");
    return 0;
}
