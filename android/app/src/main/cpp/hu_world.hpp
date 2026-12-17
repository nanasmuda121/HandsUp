#pragma once
#include "hu_math.hpp"
#include "hu_assets.hpp"
#include <vector>
#include <string>
#include <cmath>

namespace hu {

enum class DistrictId : int {
    EL_BARRIO = 0,     // Los O'conners Turf (SW)
    DOWNTOWN = 1,      // Financial / City Hall / Police HQ (Center/North)
    INDUSTRIAL = 2,    // Docks & Abandoned Warehouses (SE)
    EASTSIDE = 3,      // Rival Gang Eastside Syndicate (NE)
    SALAZAR_HILL = 4,  // Luxury Estates / Salazar (NW)
};

struct WorldPlacement {
    std::string modelId;
    Vec3 pos;
    float yaw = 0.0f;
    float scale = 1.0f;
    bool hasCollider = false;
    Vec3 colMin{}, colMax{}; // world-space AABB
    bool isRoad = false;
    int district = 0;
};

struct PropertyLot {
    int id = 0;
    std::string name;
    std::string desc;
    std::string modelId;
    Vec3 markerPos;
    int price = 0;
    int incomePerMin = 0;
    bool isHideout = false;
    bool owned = false;
    int tier = 1; // Hideout tier 1..3
};

struct SpawnNode {
    Vec3 pos;
    float yaw = 0.0f;
    int district = 0;
    std::string tag;
};

class SanVeyraWorld {
public:
    static constexpr float kTile = 20.0f;
    static constexpr int kGrid = 15; // 15x15 tiles -> 300m x 300m (-150..+150)
    static constexpr float kHalf = (kGrid * kTile) * 0.5f;

    std::vector<WorldPlacement> placements;
    std::vector<WorldPlacement*> colliders;
    std::vector<PropertyLot> properties;
    std::vector<SpawnNode> carSpawns;
    std::vector<SpawnNode> policeSpawns;
    std::vector<SpawnNode> gangSpawns;
    std::vector<SpawnNode> rivalSpawns;
    std::vector<SpawnNode> civSpawns;
    std::vector<Vec3> lampPositions;

    DistrictId GetDistrict(float x, float z) const {
        if (x < -30.0f && z > 20.0f) return DistrictId::EL_BARRIO;
        if (x < -30.0f && z < -30.0f) return DistrictId::SALAZAR_HILL;
        if (x > 30.0f && z > 20.0f) return DistrictId::INDUSTRIAL;
        if (x > 30.0f && z < -30.0f) return DistrictId::EASTSIDE;
        return DistrictId::DOWNTOWN;
    }

    const char* DistrictName(DistrictId d) const {
        switch (d) {
            case DistrictId::EL_BARRIO: return "El Barrio (Los O'conners)";
            case DistrictId::DOWNTOWN: return "Downtown San Veyra";
            case DistrictId::INDUSTRIAL: return "Dock & Warehouse District";
            case DistrictId::EASTSIDE: return "Eastside Syndicate Turf";
            case DistrictId::SALAZAR_HILL: return "Salazar Heights";
        }
        return "San Veyra";
    }

    bool IsRoadCoord(int gx, int gz) const {
        return (gx % 3 == 0) || (gz % 3 == 0);
    }

    void Build(const WorldAssetBank* bank) {
        placements.clear();
        colliders.clear();
        properties.clear();
        carSpawns.clear();
        policeSpawns.clear();
        gangSpawns.clear();
        rivalSpawns.clear();
        civSpawns.clear();
        lampPositions.clear();

        auto addModel = [&](const std::string& id, Vec3 pos, float yaw, bool solid, bool road, int dist, float sc = 1.0f) {
            WorldPlacement wp;
            wp.modelId = id;
            wp.pos = pos;
            wp.yaw = yaw;
            wp.scale = sc;
            wp.isRoad = road;
            wp.district = dist;
            if (solid && bank) {
                if (const WorldModel* wm = bank->Get(id)) {
                    // Rotate XZ bounds around Y by yaw
                    float c = std::abs(std::cos(yaw)), s = std::abs(std::sin(yaw));
                    float hx = ((wm->bmax.x - wm->bmin.x) * 0.5f) * sc;
                    float hz = ((wm->bmax.z - wm->bmin.z) * 0.5f) * sc;
                    float rx = hx * c + hz * s;
                    float rz = hx * s + hz * c;
                    wp.hasCollider = true;
                    wp.colMin = {pos.x - rx * 0.92f, pos.y, pos.z - rz * 0.92f};
                    wp.colMax = {pos.x + rx * 0.92f, pos.y + wm->bmax.y * sc, pos.z + rz * 0.92f};
                }
            }
            placements.push_back(std::move(wp));
        };

        auto tileCenter = [&](int gx, int gz) -> Vec3 {
            return { -kHalf + (gx + 0.5f) * kTile, 0.0f, -kHalf + (gz + 0.5f) * kTile };
        };

        for (int gz = 0; gz < kGrid; ++gz) {
            for (int gx = 0; gx < kGrid; ++gx) {
                Vec3 p = tileCenter(gx, gz);
                int dist = int(GetDistrict(p.x, p.z));
                bool rx = (gx % 3 == 0);
                bool rz = (gz % 3 == 0);

                if (rx || rz) {
                    std::string rModel = "road_straight";
                    float yaw = 0.0f;
                    if (rx && rz) {
                        rModel = "road_cross";
                        if (gx > 0 && gz > 0 && gx < kGrid - 1 && gz < kGrid - 1) {
                            addModel("prop_traffic_light", {p.x + 8.5f, 0.0f, p.z + 8.5f}, 0.0f, false, false, dist);
                        }
                    } else if (rx) {
                        rModel = (gz % 2 == 1) ? "road_straight_lights" : "road_straight";
                        yaw = 0.0f;
                        if (gz % 2 == 1) lampPositions.push_back({p.x + 7.5f, 6.5f, p.z});
                    } else {
                        rModel = (gx % 2 == 1) ? "road_straight_lights" : "road_straight";
                        yaw = kPi * 0.5f;
                        if (gx % 2 == 1) lampPositions.push_back({p.x, 6.5f, p.z + 7.5f});
                    }
                    addModel(rModel, p, yaw, false, true, dist);

                    // Road traffic & patrol spawn nodes
                    if (rx && !rz && (gz % 2 == 1)) {
                        carSpawns.push_back({{p.x - 3.6f, 0.02f, p.z}, 0.0f, dist, "traffic"});
                        if ((gx + gz) % 4 == 1) policeSpawns.push_back({{p.x + 3.6f, 0.02f, p.z}, kPi, dist, "patrol"});
                    }
                    if (!rx && rz && (gx % 2 == 1)) {
                        civSpawns.push_back({{p.x, 0.02f, p.z + 8.2f}, kPi * 0.5f, dist, "sidewalk"});
                    }
                    continue;
                }

                // Building lot selection by San Veyra district + landmark coordinates
                std::string bModel = "bldg_corner_store";
                float yaw = ((gx + gz) % 4) * (kPi * 0.5f);
                bool solid = true;

                // Fixed Story Landmarks!
                if (gx == 7 && gz == 7) { bModel = "bldg_city_hall"; yaw = 0.0f; }
                else if (gx == 8 && gz == 7) { bModel = "bldg_park"; yaw = 0.0f; solid = false; }
                else if (gx == 10 && gz == 7) { bModel = "bldg_police_station"; yaw = kPi; }
                else if (gx == 10 && gz == 8) { bModel = "bldg_hospital"; yaw = kPi; }
                else if (gx == 2 && gz == 11) { bModel = "bldg_walkup_brick"; yaw = 0.0f; } // Los O'conners Hideout!
                else if (gx == 11 && gz == 11) { bModel = "bldg_warehouse"; yaw = kPi; }  // Dock Warehouse Score
                else if (gx == 13 && gz == 11) { bModel = "bldg_depot"; yaw = kPi; }      // Dirty Badges Dock 4
                else if (gx == 11 && gz == 13) { bModel = "bldg_factory"; yaw = 0.0f; }   // Betrayal Factory
                else if (gx == 2 && gz == 2) { bModel = "bldg_house_modern"; yaw = 0.0f; } // Salazar Mansion
                else {
                    switch (static_cast<DistrictId>(dist)) {
                        case DistrictId::EL_BARRIO: {
                            const char* pool[] = {"bldg_walkup_brick", "bldg_walkup_yellow", "bldg_corner_store", "bldg_cafe", "bldg_house_bungalow"};
                            bModel = pool[(gx * 7 + gz * 3) % 5];
                            break;
                        }
                        case DistrictId::DOWNTOWN: {
                            const char* pool[] = {"bldg_sky_deco", "bldg_sky_glass", "bldg_office_glass", "bldg_office_loft", "bldg_bank"};
                            bModel = pool[(gx * 5 + gz * 11) % 5];
                            break;
                        }
                        case DistrictId::INDUSTRIAL: {
                            const char* pool[] = {"bldg_warehouse", "bldg_depot", "bldg_storage_yard", "bldg_workshop", "bldg_factory"};
                            bModel = pool[(gx * 3 + gz * 5) % 5];
                            if (bModel == "bldg_storage_yard") solid = false;
                            break;
                        }
                        case DistrictId::EASTSIDE: {
                            const char* pool[] = {"bldg_shop_row", "bldg_mini_mart", "bldg_townhouse", "bldg_walkup_yellow", "bldg_cafe"};
                            bModel = pool[(gx * 9 + gz * 2) % 5];
                            break;
                        }
                        case DistrictId::SALAZAR_HILL: {
                            const char* pool[] = {"bldg_house_modern", "bldg_house_bungalow", "bldg_tower_brick", "bldg_park"};
                            bModel = pool[(gx * 4 + gz * 7) % 4];
                            if (bModel == "bldg_park") solid = false;
                            break;
                        }
                    }
                }

                addModel(bModel, p, yaw, solid, false, dist);

                // Sidewalk urban props & trees around block edges
                if ((gx + gz) % 2 == 0) {
                    addModel("prop_hydrant", {p.x + 8.8f, 0.0f, p.z - 6.5f}, 0.0f, false, false, dist);
                    addModel("prop_trash_bin", {p.x - 8.6f, 0.0f, p.z + 6.5f}, yaw, false, false, dist);
                } else {
                    addModel("prop_bench", {p.x + 8.4f, 0.0f, p.z + 4.0f}, kPi * 0.5f, false, false, dist);
                    addModel("prop_tree_oak", {p.x - 8.5f, 0.0f, p.z - 6.5f}, 0.0f, false, false, dist);
                }
                if (dist == int(DistrictId::DOWNTOWN) && (gx + gz) % 3 == 0) {
                    addModel("prop_bus_shelter", {p.x + 8.8f, 0.0f, p.z}, kPi * 0.5f, false, false, dist);
                    addModel("prop_billboard", {p.x - 8.5f, 0.0f, p.z}, 0.0f, false, false, dist);
                }
                if (dist == int(DistrictId::INDUSTRIAL)) {
                    addModel("prop_fence", {p.x + 8.5f, 0.0f, p.z + 7.0f}, 0.0f, false, false, dist);
                    addModel("prop_cone", {p.x - 8.5f, 0.0f, p.z + 8.2f}, 0.0f, false, false, dist);
                }

                // Gang & Civilian district anchors
                if (dist == int(DistrictId::EL_BARRIO)) {
                    gangSpawns.push_back({{p.x + 8.5f, 0.02f, p.z + 8.2f}, yaw, dist, "loc"});
                } else if (dist == int(DistrictId::EASTSIDE)) {
                    rivalSpawns.push_back({{p.x + 8.5f, 0.02f, p.z + 8.2f}, yaw, dist, "rival"});
                }
            }
        }

        // Index colliders after vector finishes reallocating
        for (auto& wp : placements) {
            if (wp.hasCollider) colliders.push_back(&wp);
        }

        // Purchasable Properties & Legal Cover Businesses + Los O'conners Hideout!
        properties = {
            {0, "Markas Los O'conners", "Markas utama Pablo & Tatang di El Barrio (upgrade armor/senjata/rekrut).", "bldg_walkup_brick", {-80.0f, 0.0f, 80.0f}, 0, 250, true, true, 1},
            {1, "El Barrio Cafe (Kedok)", "Kafe depan untuk mencuci uang jalanan & menurunkan panas polisi.", "bldg_cafe", {-60.0f, 0.0f, 40.0f}, 1800, 420, false, false, 1},
            {2, "Bodega Corner Store", "Toko kelontong distribusi & pemasukan harian stabil.", "bldg_corner_store", {-80.0f, 0.0f, 40.0f}, 3000, 680, false, false, 1},
            {3, "Dockside Auto Workshop", "Bengkel modifikasi pelat & kendaraan buronan di distrik industri.", "bldg_workshop", {40.0f, 0.0f, 60.0f}, 5200, 1100, false, false, 1},
            {4, "Downtown Glass Loft", "Apartemen mewah pusat kota dekat City Hall untuk operasi VIP.", "bldg_office_loft", {-20.0f, 0.0f, -20.0f}, 8500, 1650, false, false, 1},
            {5, "Salazar Heights Villa", "Rumah mewah dengan garasi rahasia di bukit elit San Veyra.", "bldg_house_modern", {-80.0f, 0.0f, -100.0f}, 14000, 2800, false, false, 1},
        };
    }

    // Clamp & slide circle against building AABBs
    Vec3 ResolveCollision(Vec3 pos, float radius) const {
        pos.x = ClampF(pos.x, -kHalf + 2.0f, kHalf - 2.0f);
        pos.z = ClampF(pos.z, -kHalf + 2.0f, kHalf - 2.0f);
        for (const WorldPlacement* c : colliders) {
            float cx = ClampF(pos.x, c->colMin.x, c->colMax.x);
            float cz = ClampF(pos.z, c->colMin.z, c->colMax.z);
            float dx = pos.x - cx;
            float dz = pos.z - cz;
            float d2 = dx * dx + dz * dz;
            if (d2 < radius * radius) {
                float d = std::sqrt(d2);
                if (d > 1e-4f) {
                    float push = radius - d;
                    pos.x += (dx / d) * push;
                    pos.z += (dz / d) * push;
                } else {
                    // Inside box center fallback: push to nearest edge
                    float dl = std::abs(pos.x - c->colMin.x);
                    float dr = std::abs(c->colMax.x - pos.x);
                    float dt = std::abs(pos.z - c->colMin.z);
                    float db = std::abs(c->colMax.z - pos.z);
                    float mn = std::min({dl, dr, dt, db});
                    if (mn == dl) pos.x = c->colMin.x - radius;
                    else if (mn == dr) pos.x = c->colMax.x + radius;
                    else if (mn == dt) pos.z = c->colMin.z - radius;
                    else pos.z = c->colMax.z + radius;
                }
            }
        }
        return pos;
    }

    // Raycast against building AABBs & ground plane so bullets stop at solid walls
    float RaycastColliders(Vec3 origin, Vec3 dir, float maxDist) const {
        float best = maxDist;
        if (dir.y < -0.01f && origin.y > 0.0f) {
            float tg = -origin.y / dir.y;
            if (tg > 0.0f && tg < best) best = tg;
        }
        float invX = (std::abs(dir.x) > 1e-6f) ? (1.0f / dir.x) : 1e6f;
        float invY = (std::abs(dir.y) > 1e-6f) ? (1.0f / dir.y) : 1e6f;
        float invZ = (std::abs(dir.z) > 1e-6f) ? (1.0f / dir.z) : 1e6f;
        for (const WorldPlacement* c : colliders) {
            float tx1 = (c->colMin.x - origin.x) * invX, tx2 = (c->colMax.x - origin.x) * invX;
            float ty1 = (c->colMin.y - origin.y) * invY, ty2 = (c->colMax.y - origin.y) * invY;
            float tz1 = (c->colMin.z - origin.z) * invZ, tz2 = (c->colMax.z - origin.z) * invZ;
            float tmin = std::max({std::min(tx1, tx2), std::min(ty1, ty2), std::min(tz1, tz2)});
            float tmax = std::min({std::max(tx1, tx2), std::max(ty1, ty2), std::max(tz1, tz2)});
            if (tmax >= std::max(0.0f, tmin) && tmin < best) {
                best = std::max(0.0f, tmin);
            }
        }
        return best;
    }

    // Key landmark world positions (aligned to San Veyra road avenues: -140, -80, -20, +40, +100!)
    Vec3 HideoutPos() const { return {-80.0f, 0.0f, 80.0f}; }
    Vec3 PoliceHQPos() const { return {40.0f, 0.0f, 0.0f}; }
    Vec3 PoliceHQCenter() const { return {60.0f, 0.0f, 0.0f}; }
    Vec3 WarehouseScorePos() const { return {100.0f, 0.0f, 80.0f}; }
    Vec3 Dock4Pos() const { return {120.0f, 0.0f, 100.0f}; }
    Vec3 FactoryBetrayalPos() const { return {80.0f, 0.0f, 100.0f}; }
    Vec3 CityHallPos() const { return {20.0f, 0.0f, 0.0f}; }
    Vec3 EastsideTurfPos() const { return {40.0f, 0.0f, -80.0f}; }
    Vec3 SalazarEstatePos() const { return {-80.0f, 0.0f, -100.0f}; }
    Vec3 HospitalPos() const { return {40.0f, 0.0f, 20.0f}; }
};

} // namespace hu
