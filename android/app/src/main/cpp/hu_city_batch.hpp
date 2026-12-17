#pragma once
#include "hu_math.hpp"
#include "hu_assets.hpp"
#include "hu_world.hpp"
#include <GLES3/gl3.h>
#include <vector>
#include <unordered_map>
#include <cmath>
#include <cstdint>

namespace hu {

struct CityDrawBatch {
    int32_t texBase = -1, texNorm = -1, texArm = -1, texEmit = -1;
    uint32_t flags = 0;
    float metallic = 0.0f;
    float roughness = 0.72f;
    Vec3 emissive{};
    GLuint vao = 0, vbo = 0, ebo = 0;
    GLsizei indexCount = 0;

    void Destroy() {
        if (ebo) { glDeleteBuffers(1, &ebo); ebo = 0; }
        if (vbo) { glDeleteBuffers(1, &vbo); vbo = 0; }
        if (vao) { glDeleteVertexArrays(1, &vao); vao = 0; }
        indexCount = 0;
    }
};

struct CityChunk {
    Vec3 center{};
    float radius = 45.0f;
    std::vector<CityDrawBatch> lod0Batches;
    std::vector<CityDrawBatch> lod1Batches;
    GLuint shadowVao = 0, shadowVbo = 0, shadowEbo = 0;
    GLsizei shadowIdxCount = 0;

    void Destroy() {
        for (auto& b : lod0Batches) b.Destroy();
        for (auto& b : lod1Batches) b.Destroy();
        lod0Batches.clear();
        lod1Batches.clear();
        if (shadowEbo) { glDeleteBuffers(1, &shadowEbo); shadowEbo = 0; }
        if (shadowVbo) { glDeleteBuffers(1, &shadowVbo); shadowVbo = 0; }
        if (shadowVao) { glDeleteVertexArrays(1, &shadowVao); shadowVao = 0; }
        shadowIdxCount = 0;
    }
};

class CityBatchSystem {
public:
    static constexpr int kChunksPerSide = 5; // 5x5 chunks = 25 chunks of 60m x 60m
    static constexpr float kChunkSize = 60.0f;
    std::vector<CityChunk> chunks;

    void Destroy() {
        for (auto& c : chunks) c.Destroy();
        chunks.clear();
    }

    bool Build(const SanVeyraWorld& world, const WorldAssetBank& bank) {
        Destroy();
        chunks.resize(kChunksPerSide * kChunksPerSide);
        for (int cz = 0; cz < kChunksPerSide; ++cz) {
            for (int cx = 0; cx < kChunksPerSide; ++cx) {
                CityChunk& ch = chunks[cz * kChunksPerSide + cx];
                ch.center = {
                    -SanVeyraWorld::kHalf + (cx + 0.5f) * kChunkSize,
                    6.0f,
                    -SanVeyraWorld::kHalf + (cz + 0.5f) * kChunkSize
                };
                ch.radius = 48.0f;
            }
        }

        struct BatchAcc {
            int32_t texBase = -1, texNorm = -1, texArm = -1, texEmit = -1;
            uint32_t flags = 0;
            float metallic = 0.0f;
            float roughness = 0.72f;
            Vec3 emissive{};
            std::vector<StaticVert> verts;
            std::vector<uint32_t> idx;
        };
        struct ChunkAccum {
            std::unordered_map<uint64_t, BatchAcc> lod0Map;
            std::unordered_map<uint64_t, BatchAcc> lod1Map;
            std::vector<Vec3> shVerts;
            std::vector<uint32_t> shIdx;
        };
        std::vector<ChunkAccum> acc(kChunksPerSide * kChunksPerSide);

        auto hashMatKey = [](const StaticMaterial& m, uint64_t& outKey) {
            uint64_t k = 14695981039346656037ULL;
            auto mix = [&](uint64_t v) { k ^= v; k *= 1099511628211ULL; };
            mix(uint32_t(m.texBase + 2));
            mix(uint32_t(m.texNorm + 2));
            mix(uint32_t(m.texArm + 2));
            mix(uint32_t(m.texEmit + 2));
            mix(m.flags & (MF_ALPHA_BLEND | MF_DOUBLE_SIDED | MF_WINDOW_LIT | MF_EMISSIVE));
            mix(uint32_t(ClampF(m.metallic, 0.0f, 1.0f) * 8.0f + 0.5f));
            mix(uint32_t(ClampF(m.roughness, 0.0f, 1.0f) * 8.0f + 0.5f));
            mix(uint32_t(ClampF(m.emissive[0], 0.0f, 4.0f) * 16.0f + 0.5f));
            mix(uint32_t(ClampF(m.emissive[1], 0.0f, 4.0f) * 16.0f + 0.5f));
            mix(uint32_t(ClampF(m.emissive[2], 0.0f, 4.0f) * 16.0f + 0.5f));
            outKey = k;
        };

        auto isMinorClutter = [](const std::string& id) {
            return id == "prop_hydrant" || id == "prop_trash_bin" || id == "prop_bench" ||
                   id == "prop_cone" || id == "prop_fence" || id == "prop_bollard";
        };

        auto appendPart = [&](std::unordered_map<uint64_t, BatchAcc>& bmap, const WorldPart& p,
                              const StaticMaterial& mat, float cy, float sy, Vec3 pos, float sc) {
            if (p.cpuVerts.empty() || p.cpuIdx.empty()) return;
            uint64_t k = 0;
            hashMatKey(mat, k);
            BatchAcc& ba = bmap[k];
            if (ba.verts.empty()) {
                ba.texBase = mat.texBase;
                ba.texNorm = mat.texNorm;
                ba.texArm = mat.texArm;
                ba.texEmit = mat.texEmit;
                ba.flags = mat.flags;
                ba.metallic = mat.metallic;
                ba.roughness = mat.roughness;
                ba.emissive = {mat.emissive[0], mat.emissive[1], mat.emissive[2]};
            }
            uint32_t baseV = uint32_t(ba.verts.size());
            ba.verts.reserve(ba.verts.size() + p.cpuVerts.size());
            ba.idx.reserve(ba.idx.size() + p.cpuIdx.size());

            for (const StaticVert& sv : p.cpuVerts) {
                StaticVert ov = sv;
                // RotateY(yaw) + Scale + Translate (matches Mat4::Translate * RotateY * Scale)
                float sx = sv.pos.x * sc, syp = sv.pos.y * sc, sz = sv.pos.z * sc;
                ov.pos = {sx * cy + sz * sy + pos.x, syp + pos.y, -sx * sy + sz * cy + pos.z};
                ov.nrm = {sv.nrm.x * cy + sv.nrm.z * sy, sv.nrm.y, -sv.nrm.x * sy + sv.nrm.z * cy};
                ov.tan = {sv.tan.x * cy + sv.tan.z * sy, sv.tan.y, -sv.tan.x * sy + sv.tan.z * cy, sv.tan.w};
                ov.col = {sv.col.x * mat.baseColor[0], sv.col.y * mat.baseColor[1],
                          sv.col.z * mat.baseColor[2], sv.col.w * mat.baseColor[3]};
                ba.verts.push_back(ov);
            }
            for (uint32_t idxVal : p.cpuIdx) {
                ba.idx.push_back(baseV + idxVal);
            }
        };

        for (const auto& wp : world.placements) {
            const WorldModel* wm = bank.Get(wp.modelId);
            if (!wm) continue;
            int cx = std::max(0, std::min(kChunksPerSide - 1, int((wp.pos.x + SanVeyraWorld::kHalf) / kChunkSize)));
            int cz = std::max(0, std::min(kChunksPerSide - 1, int((wp.pos.z + SanVeyraWorld::kHalf) / kChunkSize)));
            ChunkAccum& ca = acc[cz * kChunksPerSide + cx];

            float cy = std::cos(wp.yaw), sy = std::sin(wp.yaw);
            for (const auto& p : wm->lod0) {
                if (p.matIdx < bank.materials.size()) {
                    appendPart(ca.lod0Map, p, bank.materials[p.matIdx], cy, sy, wp.pos, wp.scale);
                }
            }
            if (!isMinorClutter(wp.modelId)) {
                const auto& srcLod1 = wm->lod1.empty() ? wm->lod0 : wm->lod1;
                for (const auto& p : srcLod1) {
                    if (p.matIdx < bank.materials.size()) {
                        appendPart(ca.lod1Map, p, bank.materials[p.matIdx], cy, sy, wp.pos, wp.scale);
                    }
                }
            }
            // Only cast shadows from major solid structures (not flat roads or small clutter)
            if (!wp.isRoad && wp.hasCollider) {
                const auto& srcSh = wm->lod1.empty() ? wm->lod0 : wm->lod1;
                for (const auto& p : srcSh) {
                    if (p.cpuVerts.empty() || p.cpuIdx.empty()) continue;
                    uint32_t baseV = uint32_t(ca.shVerts.size());
                    ca.shVerts.reserve(ca.shVerts.size() + p.cpuVerts.size());
                    ca.shIdx.reserve(ca.shIdx.size() + p.cpuIdx.size());
                    for (const StaticVert& sv : p.cpuVerts) {
                        float sx = sv.pos.x * wp.scale, syp = sv.pos.y * wp.scale, sz = sv.pos.z * wp.scale;
                        ca.shVerts.push_back({sx * cy + sz * sy + wp.pos.x, syp + wp.pos.y, -sx * sy + sz * cy + wp.pos.z});
                    }
                    for (uint32_t idxVal : p.cpuIdx) {
                        ca.shIdx.push_back(baseV + idxVal);
                    }
                }
            }
        }

        auto uploadBatches = [](std::unordered_map<uint64_t, BatchAcc>& bmap, std::vector<CityDrawBatch>& out) {
            out.reserve(bmap.size());
            for (auto& kv : bmap) {
                BatchAcc& ba = kv.second;
                if (ba.verts.empty() || ba.idx.empty()) continue;
                CityDrawBatch cb;
                cb.texBase = ba.texBase;
                cb.texNorm = ba.texNorm;
                cb.texArm = ba.texArm;
                cb.texEmit = ba.texEmit;
                cb.flags = ba.flags;
                cb.metallic = ba.metallic;
                cb.roughness = ba.roughness;
                cb.emissive = ba.emissive;
                cb.indexCount = GLsizei(ba.idx.size());

                glGenVertexArrays(1, &cb.vao);
                glGenBuffers(1, &cb.vbo);
                glGenBuffers(1, &cb.ebo);
                glBindVertexArray(cb.vao);
                glBindBuffer(GL_ARRAY_BUFFER, cb.vbo);
                glBufferData(GL_ARRAY_BUFFER, ba.verts.size() * sizeof(StaticVert), ba.verts.data(), GL_STATIC_DRAW);
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, cb.ebo);
                glBufferData(GL_ELEMENT_ARRAY_BUFFER, ba.idx.size() * sizeof(uint32_t), ba.idx.data(), GL_STATIC_DRAW);
                glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(StaticVert), (void*)offsetof(StaticVert, pos));
                glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(StaticVert), (void*)offsetof(StaticVert, nrm));
                glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(StaticVert), (void*)offsetof(StaticVert, tan));
                glEnableVertexAttribArray(3); glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(StaticVert), (void*)offsetof(StaticVert, uv));
                glEnableVertexAttribArray(4); glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(StaticVert), (void*)offsetof(StaticVert, col));
                glBindVertexArray(0);

                std::vector<StaticVert>().swap(ba.verts);
                std::vector<uint32_t>().swap(ba.idx);
                out.push_back(cb);
            }
            bmap.clear();
        };

        for (size_t i = 0; i < chunks.size(); ++i) {
            uploadBatches(acc[i].lod0Map, chunks[i].lod0Batches);
            uploadBatches(acc[i].lod1Map, chunks[i].lod1Batches);
            if (!acc[i].shVerts.empty() && !acc[i].shIdx.empty()) {
                CityChunk& ch = chunks[i];
                ch.shadowIdxCount = GLsizei(acc[i].shIdx.size());
                glGenVertexArrays(1, &ch.shadowVao);
                glGenBuffers(1, &ch.shadowVbo);
                glGenBuffers(1, &ch.shadowEbo);
                glBindVertexArray(ch.shadowVao);
                glBindBuffer(GL_ARRAY_BUFFER, ch.shadowVbo);
                glBufferData(GL_ARRAY_BUFFER, acc[i].shVerts.size() * sizeof(Vec3), acc[i].shVerts.data(), GL_STATIC_DRAW);
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ch.shadowEbo);
                glBufferData(GL_ELEMENT_ARRAY_BUFFER, acc[i].shIdx.size() * sizeof(uint32_t), acc[i].shIdx.data(), GL_STATIC_DRAW);
                glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vec3), (void*)0);
                glBindVertexArray(0);
            }
            std::vector<Vec3>().swap(acc[i].shVerts);
            std::vector<uint32_t>().swap(acc[i].shIdx);
        }
        return true;
    }
};

} // namespace hu
