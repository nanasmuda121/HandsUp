#pragma once
#include "hu_math.hpp"
#include "hu_assets.hpp"
#include "hu_world.hpp"
#include "hu_story.hpp"
#include <vector>
#include <string>
#include <cmath>
#include <algorithm>

namespace hu {

enum class ActorRole : int {
    PLAYER = 0,
    ALLY_TATANG = 1,
    ALLY_GANG = 2,
    RIVAL_GANG = 3,
    POLICE_PATROL = 4,
    POLICE_TACTICAL = 5,
    SWAT = 6,
    DETECTIVE_MORRISON = 7,
    COMMISSIONER_WALLACE = 8,
    VICTOR_SALAZAR = 9,
    CIVILIAN = 10,
};

enum class AccessoryKind : uint8_t {
    NONE = 0,
    SHADES_CHAIN = 1,  // Pablo
    DRILL_BEANIE = 2,  // Tatang
    DETECTIVE_BADGE = 3, // Morrison
    COMMANDER_CAP = 4, // Wallace
    RIVAL_BANDANA = 5, // Eastside Syndicate
};

struct Actor {
    int id = 0;
    ActorRole role = ActorRole::CIVILIAN;
    std::string charId = "civ_m1";
    std::string name;
    AccessoryKind acc = AccessoryKind::NONE;

    Vec3 pos{};
    Vec3 vel{};
    float yaw = 0.0f;
    float hp = 100.0f;
    float maxHp = 100.0f;
    float armor = 0.0f;
    bool alive = true;
    float deadTimer = 0.0f;

    WeaponId weapon = WeaponId::FISTS;
    float fireCooldown = 0.0f;
    float hitFlash = 0.0f;
    float stunTimer = 0.0f;
    int vehicleIdx = -1; // >=0 when seated inside vehicle

    // Smooth dual-clip skeletal animator
    std::string curClip = "idle";
    std::string prevClip = "idle";
    float animT = 0.0f;
    float prevAnimT = 0.0f;
    float blend = 1.0f; // 0..1 from prevClip -> curClip
    float actionLockTimer = 0.0f;
    std::string lockedClip;

    // AI state
    Vec3 homePos{};
    Vec3 patrolTarget{};
    float aiTimer = 0.0f;
    bool hostile = false;
    bool surrendering = false;
    bool isMissionTarget = false;

    void SetClip(const std::string& next, bool restart = false) {
        if (actionLockTimer > 0.0f && next != lockedClip && next != "death") return;
        if (curClip == next && !restart) return;
        prevClip = curClip;
        prevAnimT = animT;
        curClip = next;
        animT = 0.0f;
        blend = 0.0f;
    }

    void TriggerAction(const std::string& clip, float lockDur) {
        lockedClip = clip;
        actionLockTimer = lockDur;
        prevClip = curClip;
        prevAnimT = animT;
        curClip = clip;
        animT = 0.0f;
        blend = 0.15f;
    }

    void StepAnim(float dt, const CharAssetBank& bank, const CharModel& cm, CharSkeletonEval& outSkel, float aimPitch = 0.0f) {
        animT += dt;
        prevAnimT += dt;
        blend = std::min(1.0f, blend + dt * 8.0f);
        if (actionLockTimer > 0.0f) {
            actionLockTimer -= dt;
            if (actionLockTimer <= 0.0f) lockedClip.clear();
        }

        Vec3 hipsA{0, 0.9f, 0}, hipsB{0, 0.9f, 0};
        Quat rotA[kBoneCount], rotB[kBoneCount];
        const AnimClip* cA = bank.GetClip(curClip);
        if (!cA) cA = bank.GetClip("idle");
        if (cA) cA->Sample(animT, hipsA, rotA);

        if (blend < 0.999f) {
            const AnimClip* cB = bank.GetClip(prevClip);
            if (!cB) cB = cA;
            if (cB) cB->Sample(prevAnimT, hipsB, rotB);
            hipsA = Vec3::Lerp(hipsB, hipsA, blend);
            for (int b = 0; b < kBoneCount; ++b) {
                rotA[b] = Quat::Slerp(rotB[b], rotA[b], blend);
            }
        }
        outSkel.Evaluate(cm, hipsA, rotA, aimPitch);
    }
};

struct Vehicle {
    int id = 0;
    std::string modelId = "veh_sedan_red";
    Vec3 pos{};
    float yaw = 0.0f;
    float speed = 0.0f;
    float steer = 0.0f;
    float wheelSpin = 0.0f;
    float hp = 260.0f;
    bool isPolice = false;
    bool isSwat = false;
    bool isDetective = false;
    bool sirenOn = false;
    bool braking = false;
    int driverActorIdx = -1;
    Vec3 spawnPos{};
    float spawnYaw = 0.0f;
    float aiTurnTimer = 0.0f;
    bool playerOwned = false;
};

struct BulletTrace {
    Vec3 start, end;
    float life = 0.0f;
    Vec4 color{1.0f, 0.85f, 0.35f, 1.0f};
};

struct PickupDrop {
    Vec3 pos;
    std::string modelId;
    int cashAmt = 0;
    float healAmt = 0.0f;
    WeaponId weapon = WeaponId::FISTS;
    int ammoAmt = 0;
    float bobT = 0.0f;
    bool active = true;
};

class EntityManager {
public:
    std::vector<Actor> actors;
    std::vector<Vehicle> vehicles;
    std::vector<BulletTrace> traces;
    std::vector<PickupDrop> pickups;

    // Helicopter state for 5-6 stars
    bool heliActive = false;
    Vec3 heliPos{0, 42.0f, 0};
    float heliYaw = 0.0f;
    float heliRotorAngle = 0.0f;
    float heliFireTimer = 0.0f;

    float muzzleFlashPow = 0.0f;
    Vec3 muzzleFlashPos{};
    float sirenPhase = 0.0f;
    Vec3 nearestSirenPos{0, -100.0f, 0};
    Vec3 nearestSirenCol{0, 0, 0};

    int nextId = 1;

    Actor* Player() { return actors.empty() ? nullptr : &actors[0]; }
    const Actor* Player() const { return actors.empty() ? nullptr : &actors[0]; }

    void ResetWorld(const SanVeyraWorld& world, const GameStoryState& story) {
        actors.clear();
        vehicles.clear();
        traces.clear();
        pickups.clear();
        heliActive = false;

        // 0: Pablo O'conner (Main Protagonist)
        Actor pablo;
        pablo.id = nextId++;
        pablo.role = ActorRole::PLAYER;
        pablo.charId = "pablo";
        pablo.name = "Pablo O'conner";
        pablo.acc = AccessoryKind::SHADES_CHAIN;
        pablo.pos = world.ResolveCollision(world.HideoutPos() + Vec3{0.0f, 0.0f, 2.0f}, 0.6f);
        pablo.homePos = pablo.pos;
        pablo.hp = pablo.maxHp = 150.0f;
        pablo.armor = 50.0f;
        pablo.weapon = story.currentWeapon;
        actors.push_back(pablo);

        // 1: Lil Tatang (Underboss & Loyal Partner)
        Actor tatang;
        tatang.id = nextId++;
        tatang.role = ActorRole::ALLY_TATANG;
        tatang.charId = "tatang";
        tatang.name = "Lil Tatang";
        tatang.acc = AccessoryKind::DRILL_BEANIE;
        tatang.pos = world.ResolveCollision(world.HideoutPos() + Vec3{2.5f, 0.0f, 2.0f}, 0.6f);
        tatang.homePos = tatang.pos;
        tatang.hp = tatang.maxHp = 180.0f;
        tatang.weapon = WeaponId::UZI;
        tatang.curClip = "fold_arms";
        actors.push_back(tatang);

        // Pablo's signature Crimson Muscle Coupe parked outside Los O'conners Hideout!
        SpawnVehicle("veh_coupe_crimson", world.ResolveCollision(world.HideoutPos() + Vec3{4.0f, 0.0f, -4.0f}, 1.6f), 0.0f, false, false, false, true);

        // Los O'conners crew around El Barrio
        const char* locModels[] = {"loc_1", "loc_2", "loc_f"};
        for (size_t i = 0; i < std::min<size_t>(6, world.gangSpawns.size()); ++i) {
            Actor g;
            g.id = nextId++;
            g.role = ActorRole::ALLY_GANG;
            g.charId = locModels[i % 3];
            g.name = "Los O'conners";
            g.pos = world.gangSpawns[i].pos;
            g.homePos = g.pos;
            g.yaw = world.gangSpawns[i].yaw;
            g.hp = g.maxHp = 100.0f;
            g.weapon = (i % 2 == 0) ? WeaponId::PISTOL : WeaponId::UZI;
            g.curClip = (i % 2 == 0) ? "idle_look" : "fold_arms";
            actors.push_back(g);
        }

        // Rival Eastside Syndicate crew
        const char* rivalModels[] = {"rival_1", "rival_2", "rival_3"};
        for (size_t i = 0; i < std::min<size_t>(8, world.rivalSpawns.size()); ++i) {
            Actor r;
            r.id = nextId++;
            r.role = ActorRole::RIVAL_GANG;
            r.charId = rivalModels[i % 3];
            r.name = "Eastside Syndicate";
            r.acc = AccessoryKind::RIVAL_BANDANA;
            r.pos = world.rivalSpawns[i].pos;
            r.homePos = r.pos;
            r.yaw = world.rivalSpawns[i].yaw;
            r.hp = r.maxHp = 95.0f;
            r.weapon = (i % 3 == 0) ? WeaponId::UZI : WeaponId::PISTOL;
            r.curClip = "idle_wait";
            actors.push_back(r);
        }

        // Commissioner Wallace & Victor Salazar story NPCs at City Hall / Salazar Heights
        Actor wallace;
        wallace.id = nextId++;
        wallace.role = ActorRole::COMMISSIONER_WALLACE;
        wallace.charId = "wallace";
        wallace.name = "Commissioner Wallace";
        wallace.acc = AccessoryKind::COMMANDER_CAP;
        wallace.pos = world.ResolveCollision(world.PoliceHQPos() + Vec3{-1.0f, 0.0f, 3.0f}, 0.6f);
        wallace.homePos = wallace.pos;
        wallace.hp = wallace.maxHp = 150.0f;
        wallace.curClip = "idle_look";
        actors.push_back(wallace);

        Actor salazar;
        salazar.id = nextId++;
        salazar.role = ActorRole::VICTOR_SALAZAR;
        salazar.charId = "salazar";
        salazar.name = "Victor Salazar";
        salazar.pos = world.ResolveCollision(world.SalazarEstatePos() + Vec3{0.0f, 0.0f, 4.0f}, 0.6f);
        salazar.homePos = salazar.pos;
        salazar.hp = salazar.maxHp = 220.0f;
        salazar.weapon = WeaponId::REVOLVER;
        salazar.curClip = "fold_arms";
        actors.push_back(salazar);

        // Civilians along sidewalks
        const char* civModels[] = {"civ_m1", "civ_m2", "civ_f1", "civ_f2", "civ_worker"};
        for (size_t i = 0; i < std::min<size_t>(14, world.civSpawns.size()); ++i) {
            Actor c;
            c.id = nextId++;
            c.role = ActorRole::CIVILIAN;
            c.charId = civModels[i % 5];
            c.name = "Citizen";
            c.pos = world.civSpawns[i].pos;
            c.homePos = c.pos;
            c.patrolTarget = c.pos + Vec3{((i % 2) ? 14.0f : -14.0f), 0.0f, 0.0f};
            c.yaw = world.civSpawns[i].yaw;
            c.hp = c.maxHp = 55.0f;
            actors.push_back(c);
        }

        // Traffic vehicles + Parked cars
        const char* civCars[] = {
            "veh_sedan_red", "veh_sedan_blue", "veh_sedan_silver", "veh_sedan_white",
            "veh_coupe_yellow", "veh_hatchback_red", "veh_taxi", "veh_van_white", "veh_coupe_navy"
        };
        for (size_t i = 0; i < std::min<size_t>(11, world.carSpawns.size()); ++i) {
            SpawnVehicle(civCars[i % 9], world.carSpawns[i].pos, world.carSpawns[i].yaw, false, false, false, false);
        }

        // Police Patrol Cruisers & Foot Officers
        for (size_t i = 0; i < std::min<size_t>(5, world.policeSpawns.size()); ++i) {
            SpawnVehicle("veh_police", world.policeSpawns[i].pos, world.policeSpawns[i].yaw, true, false, false, false);
            Actor cop;
            cop.id = nextId++;
            cop.role = ActorRole::POLICE_PATROL;
            cop.charId = (i % 3 == 2) ? "police_tactical" : "police_patrol";
            cop.name = "San Veyra PD";
            cop.pos = world.policeSpawns[i].pos + Vec3{2.8f, 0.0f, 2.0f};
            cop.homePos = cop.pos;
            cop.hp = cop.maxHp = 110.0f;
            cop.weapon = WeaponId::PISTOL;
            actors.push_back(cop);
        }
        // Extra cruisers parked on avenue outside Police HQ & Hospital
        SpawnVehicle("veh_police", world.ResolveCollision(world.PoliceHQPos() + Vec3{-2.0f, 0.0f, -5.0f}, 1.6f), 0.0f, true, false, false, false);
        SpawnVehicle("veh_suv_black", world.ResolveCollision(world.PoliceHQPos() + Vec3{-2.0f, 0.0f, 5.0f}, 1.6f), 0.0f, true, true, false, false);
        SpawnVehicle("veh_ambulance", world.ResolveCollision(world.HospitalPos() + Vec3{-2.0f, 0.0f, 0.0f}, 1.6f), 0.0f, false, false, false, false);

        // World street pickups (Medkits & Cash stashes in alleys/docks)
        pickups.push_back({world.HideoutPos() + Vec3{-3.0f, 0.4f, 6.0f}, "prop_medkit", 0, 60.0f, WeaponId::FISTS, 0, 0.0f, true});
        pickups.push_back({world.WarehouseScorePos() + Vec3{5.0f, 0.4f, -8.0f}, "wpn_uzi", 400, 0.0f, WeaponId::UZI, 60, 0.0f, true});
        pickups.push_back({world.Dock4Pos() + Vec3{-6.0f, 0.4f, 6.0f}, "wpn_shotgun", 500, 0.0f, WeaponId::SHOTGUN, 16, 0.0f, true});
    }

    int SpawnVehicle(const std::string& modelId, Vec3 pos, float yaw, bool police, bool swat, bool det, bool owned) {
        Vehicle v;
        v.id = nextId++;
        v.modelId = modelId;
        v.pos = pos;
        v.spawnPos = pos;
        v.yaw = v.spawnYaw = yaw;
        v.isPolice = police;
        v.isSwat = swat;
        v.isDetective = det;
        v.playerOwned = owned;
        vehicles.push_back(v);
        return int(vehicles.size()) - 1;
    }

    void SpawnMissionSquad(const MissionDef& m) {
        // Clear stale mission targets
        for (auto& a : actors) a.isMissionTarget = false;
        int nSpawn = std::max(3, m.targetKills);
        bool vsPolice = (m.chapter == 2 || m.chapter == 3 || m.chapter == 4);
        bool vsSwat = (m.chapter >= 5);
        for (int i = 0; i < nSpawn; ++i) {
            float ang = (float(i) / nSpawn) * kPi * 2.0f;
            Vec3 p = m.targetPos + Vec3{std::cos(ang) * 10.0f, 0.0f, std::sin(ang) * 10.0f};
            Actor e;
            e.id = nextId++;
            e.pos = p;
            e.homePos = p;
            e.yaw = ang + kPi;
            e.isMissionTarget = true;
            e.hostile = true;
            if (vsSwat && i % 2 == 0) {
                e.role = ActorRole::SWAT;
                e.charId = "swat";
                e.name = "SWAT Officer";
                e.hp = e.maxHp = 150.0f;
                e.weapon = WeaponId::SMG;
            } else if (vsPolice && i % 2 == 1) {
                e.role = ActorRole::POLICE_TACTICAL;
                e.charId = "police_tactical";
                e.name = "Dirty Tactical Unit";
                e.hp = e.maxHp = 120.0f;
                e.weapon = WeaponId::PISTOL;
            } else {
                const char* rv[] = {"rival_1", "rival_2", "rival_3"};
                e.role = ActorRole::RIVAL_GANG;
                e.charId = rv[i % 3];
                e.name = (m.chapter >= 5) ? "Salazar Enforcer" : "Eastside Syndicate";
                e.acc = AccessoryKind::RIVAL_BANDANA;
                e.hp = e.maxHp = 110.0f + m.chapter * 12.0f;
                e.weapon = (i % 3 == 0) ? WeaponId::SHOTGUN : WeaponId::UZI;
            }
            actors.push_back(e);
        }
        if (m.chapter == 6) {
            // Ensure Detective Morrison is near final showdown
            EnsureDetectiveMorrison(m.targetPos + Vec3{-14.0f, 0.0f, 12.0f});
        }
    }

    void EnsureDetectiveMorrison(Vec3 around) {
        for (auto& a : actors) {
            if (a.role == ActorRole::DETECTIVE_MORRISON && a.alive) return;
        }
        Actor det;
        det.id = nextId++;
        det.role = ActorRole::DETECTIVE_MORRISON;
        det.charId = "morrison";
        det.name = "Detective Morrison";
        det.acc = AccessoryKind::DETECTIVE_BADGE;
        det.pos = around;
        det.homePos = around;
        det.hp = det.maxHp = 240.0f;
        det.weapon = WeaponId::REVOLVER;
        det.hostile = true;
        actors.push_back(det);
        SpawnVehicle("veh_suv_grey", around + Vec3{4.0f, 0.0f, 4.0f}, 0.0f, true, false, true, false);
    }

    void SpawnReinforcements(const SanVeyraWorld& world, int stars, const Vec3& playerPos) {
        int activeCops = 0;
        for (const auto& a : actors) {
            if (a.alive && (a.role == ActorRole::POLICE_PATROL || a.role == ActorRole::POLICE_TACTICAL ||
                            a.role == ActorRole::SWAT || a.role == ActorRole::DETECTIVE_MORRISON)) {
                activeCops++;
            }
        }
        int desired = std::min(12, 1 + stars * 2);
        if (activeCops >= desired) return;

        float ang = float((nextId * 73) % 360) * kPi / 180.0f;
        Vec3 sp = world.ResolveCollision(playerPos + Vec3{std::cos(ang) * 38.0f, 0.0f, std::sin(ang) * 38.0f}, 0.8f);
        Actor c;
        c.id = nextId++;
        c.pos = sp;
        c.homePos = sp;
        c.hostile = true;
        if (stars >= 5) {
            c.role = ActorRole::SWAT;
            c.charId = "swat";
            c.name = "SWAT Tactical";
            c.hp = c.maxHp = 160.0f;
            c.weapon = (stars >= 6) ? WeaponId::CARBINE : WeaponId::SMG;
        } else if (stars >= 3) {
            c.role = ActorRole::POLICE_TACTICAL;
            c.charId = "police_tactical";
            c.name = "Tactical Police";
            c.hp = c.maxHp = 125.0f;
            c.weapon = WeaponId::SHOTGUN;
        } else {
            c.role = ActorRole::POLICE_PATROL;
            c.charId = "police_patrol";
            c.name = "San Veyra PD";
            c.hp = c.maxHp = 100.0f;
            c.weapon = WeaponId::PISTOL;
        }
        actors.push_back(c);

        if (stars >= 4) {
            EnsureDetectiveMorrison(sp + Vec3{3.0f, 0.0f, 0.0f});
        }
        heliActive = (stars >= 5);
    }

    int CountAliveHostiles() const {
        int n = 0;
        for (const auto& a : actors) if (a.alive && a.hostile) n++;
        return n;
    }

    void AddTrace(Vec3 s, Vec3 e, Vec4 col) {
        traces.push_back({s, e, 0.14f, col});
        muzzleFlashPos = s;
        muzzleFlashPow = 1.0f;
    }
};

// Computes character-local weapon transform aligned directly from forearm->hand axis
// (immune to per-rig B_HAND_R rest Euler roll; aligns firearm -Z barrel & +Y top sight cleanly).
inline Mat4 BuildWeaponAttachmentMatrix(const CharSkeletonEval& skel, const WeaponSpec& ws, bool isAiming, float aimPitch = 0.0f) {
    Vec3 handP = skel.worldPos[B_HAND_R];
    Vec3 fore = handP - skel.worldPos[B_FARM_R];
    Vec3 foreDir = (fore.LenSq() > 1e-6f) ? fore.Normalized() : Vec3{0.0f, -0.5f, 0.86f};

    Vec3 wX, wY, wZ, origin;
    if (!ws.isMelee) {
        Vec3 barrel = isAiming
            ? Vec3{0.05f, std::sin(ClampF(aimPitch, -0.5f, 0.5f)), std::cos(ClampF(aimPitch, -0.5f, 0.5f))}.Normalized()
            : foreDir;
        wZ = barrel * -1.0f; // Firearm GLBs have muzzle along local -Z
        Vec3 upRef = (std::abs(wZ.y) > 0.90f) ? Vec3{0.0f, 0.0f, -1.0f} : Vec3{0.0f, 1.0f, 0.0f};
        wX = upRef.Cross(wZ).Normalized();
        wY = wZ.Cross(wX).Normalized();
        origin = handP + wY * 0.025f - wZ * ws.gripZ;
    } else {
        wY = isAiming ? Vec3{0.0f, 0.35f, 0.94f}.Normalized()
                      : Vec3{foreDir.x, foreDir.y * 0.4f, std::max(0.25f, foreDir.z)}.Normalized();
        Vec3 ref = (std::abs(wY.z) > 0.90f) ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{0.0f, 0.0f, 1.0f};
        wX = wY.Cross(ref).Normalized();
        wZ = wX.Cross(wY).Normalized();
        origin = handP + wY * 0.07f;
    }

    Mat4 M = Mat4::Identity();
    M.m[0] = wX.x; M.m[1] = wX.y; M.m[2] = wX.z;
    M.m[4] = wY.x; M.m[5] = wY.y; M.m[6] = wY.z;
    M.m[8] = wZ.x; M.m[9] = wZ.y; M.m[10] = wZ.z;
    M.m[12] = origin.x; M.m[13] = origin.y; M.m[14] = origin.z;
    return M;
}

} // namespace hu
