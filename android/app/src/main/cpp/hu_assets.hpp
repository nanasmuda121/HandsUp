#pragma once
#include "hu_math.hpp"
#include <zlib.h>
#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#ifndef HU_HEADLESS_TEST
#include <GLES3/gl3.h>
#endif

namespace hu {

constexpr int kBoneCount = 24;

inline constexpr int kBoneParent[kBoneCount] = {
    -1, 0, 1, 2, 3, 4, 5, 6,
    5, 8, 9, 10,
    5, 12, 13, 14,
    2, 16, 17, 18,
    2, 20, 21, 22
};

enum BoneIdx {
    B_ROOT = 0, B_HIPS, B_PELVIS, B_SPINE, B_CHEST, B_UPPER_CHEST, B_NECK, B_HEAD,
    B_CLAV_L, B_UARM_L, B_FARM_L, B_HAND_L,
    B_CLAV_R, B_UARM_R, B_FARM_R, B_HAND_R,
    B_THIGH_L, B_CALF_L, B_FOOT_L, B_TOE_L,
    B_THIGH_R, B_CALF_R, B_FOOT_R, B_TOE_R
};

enum PartRole : uint8_t {
    ROLE_BODY = 0,
    ROLE_WHEEL_FL = 1,
    ROLE_WHEEL_FR = 2,
    ROLE_WHEEL_RL = 3,
    ROLE_WHEEL_RR = 4,
    ROLE_SIREN_0 = 5,
    ROLE_SIREN_1 = 6,
    ROLE_ROTOR = 7,
};

enum MatFlags : uint32_t {
    MF_ALPHA_BLEND = 1u << 0,
    MF_DOUBLE_SIDED = 1u << 1,
    MF_HEADLIGHT = 1u << 2,
    MF_BRAKELIGHT = 1u << 3,
    MF_SIREN_R = 1u << 4,
    MF_SIREN_B = 1u << 5,
    MF_WINDOW_LIT = 1u << 6,
    MF_EMISSIVE = 1u << 7,
};

#pragma pack(push, 1)
struct StaticVert {
    Vec3 pos;
    Vec3 nrm;
    Vec4 tan;
    Vec2 uv;
    Vec4 col;
};
struct SkinnedVert {
    Vec3 pos;
    Vec3 nrm;
    Vec4 tan;
    Vec2 uv;
    uint8_t j[4];
    uint8_t w[4];
};
#pragma pack(pop)
static_assert(sizeof(StaticVert) == 64, "StaticVert must be 64B");
static_assert(sizeof(SkinnedVert) == 56, "SkinnedVert must be 56B");

struct StaticMaterial {
    float baseColor[4]{1, 1, 1, 1};
    float emissive[3]{0, 0, 0};
    float metallic = 0.0f;
    float roughness = 0.72f;
    uint32_t flags = 0;
    int32_t texBase = -1;
    int32_t texNorm = -1;
    int32_t texArm = -1;
    int32_t texEmit = -1;
};

struct WorldPart {
    uint8_t role = 0;
    Vec3 pivot{};
    uint32_t matIdx = 0;
    uint32_t vertCount = 0;
    uint32_t indexCount = 0;
#ifndef HU_HEADLESS_TEST
    GLuint vao = 0, vbo = 0, ebo = 0;
    std::vector<StaticVert> cpuVerts;
    std::vector<uint32_t> cpuIdx;
#endif
    void DestroyCpu() {
#ifndef HU_HEADLESS_TEST
        std::vector<StaticVert>().swap(cpuVerts);
        std::vector<uint32_t>().swap(cpuIdx);
#endif
    }
    void Destroy() {
        DestroyCpu();
#ifndef HU_HEADLESS_TEST
        if (ebo) { glDeleteBuffers(1, &ebo); ebo = 0; }
        if (vbo) { glDeleteBuffers(1, &vbo); vbo = 0; }
        if (vao) { glDeleteVertexArrays(1, &vao); vao = 0; }
#endif
    }
};

struct WorldModel {
    Vec3 bmin{}, bmax{};
    std::vector<WorldPart> lod0;
    std::vector<WorldPart> lod1;
    void Destroy() {
        for (auto& p : lod0) p.Destroy();
        for (auto& p : lod1) p.Destroy();
        lod0.clear();
        lod1.clear();
    }
};

struct CharPart {
    int32_t texBase = -1;
    int32_t texNorm = -1;
    uint8_t flags = 0;
    float baseColor[4]{1, 1, 1, 1};
    float metallic = 0.0f;
    float roughness = 0.72f;
    uint32_t vertCount = 0;
    uint32_t indexCount = 0;
#ifndef HU_HEADLESS_TEST
    GLuint vao = 0, vbo = 0, ebo = 0;
    std::vector<StaticVert> cpuVerts;
    std::vector<uint32_t> cpuIdx;
#endif
    void DestroyCpu() {
#ifndef HU_HEADLESS_TEST
        std::vector<StaticVert>().swap(cpuVerts);
        std::vector<uint32_t>().swap(cpuIdx);
#endif
    }
    void Destroy() {
        DestroyCpu();
#ifndef HU_HEADLESS_TEST
        if (ebo) { glDeleteBuffers(1, &ebo); ebo = 0; }
        if (vbo) { glDeleteBuffers(1, &vbo); vbo = 0; }
        if (vao) { glDeleteVertexArrays(1, &vao); vao = 0; }
#endif
    }
};

struct CharModel {
    float heightM = 1.8f;
    Vec3 restPos[kBoneCount]{};
    Quat restToCanon[kBoneCount]{};
    std::vector<CharPart> lod0;
    std::vector<CharPart> lod1;
    void Destroy() {
        for (auto& p : lod0) p.Destroy();
        for (auto& p : lod1) p.Destroy();
        lod0.clear();
        lod1.clear();
    }
};

struct AnimClip {
    std::string name;
    float duration = 1.0f;
    bool loop = true;
    uint32_t nFrames = 0;
    std::vector<Vec3> hipsPos;
    std::vector<Quat> deltaRotT; // nFrames * 24

    void Sample(float time, Vec3& outHips, Quat outDelta[kBoneCount]) const {
        if (nFrames == 0) {
            outHips = {0, 0.90f, 0};
            for (int b = 0; b < kBoneCount; ++b) outDelta[b] = Quat::Identity();
            return;
        }
        float t = time;
        if (duration > 1e-4f) {
            if (loop) {
                t = std::fmod(t, duration);
                if (t < 0.0f) t += duration;
            } else {
                t = ClampF(t, 0.0f, duration);
            }
        } else {
            t = 0.0f;
        }
        float f = (duration > 1e-4f) ? (t / duration) * float(nFrames - 1) : 0.0f;
        uint32_t i0 = std::min<uint32_t>(nFrames - 1, uint32_t(f));
        uint32_t i1 = std::min<uint32_t>(nFrames - 1, i0 + 1);
        float u = f - float(i0);
        outHips = Vec3::Lerp(hipsPos[i0], hipsPos[i1], u);
        const Quat* q0 = &deltaRotT[i0 * kBoneCount];
        const Quat* q1 = &deltaRotT[i1 * kBoneCount];
        for (int b = 0; b < kBoneCount; ++b) {
            outDelta[b] = Quat::Slerp(q0[b], q1[b], u);
        }
    }
};

class ByteReader {
public:
    const uint8_t* ptr = nullptr;
    size_t sz = 0, off = 0;
    ByteReader(const uint8_t* p, size_t s) : ptr(p), sz(s) {}
    bool Read(void* dst, size_t len) {
        if (off + len > sz) return false;
        if (len > 0) std::memcpy(dst, ptr + off, len);
        off += len;
        return true;
    }
    template <typename T>
    bool ReadVal(T& v) { return Read(&v, sizeof(T)); }
    bool ReadStr(std::string& s, uint16_t len) {
        s.resize(len);
        return len == 0 || Read(&s[0], len);
    }
};

inline bool DecompressZlib(const uint8_t* src, size_t srcLen, uint32_t w, uint32_t h, uint8_t ch, std::vector<uint8_t>& out) {
    uLongf dstLen = uLongf(w) * uLongf(h) * uLongf(ch);
    out.resize(dstLen);
    int rc = uncompress(out.data(), &dstLen, src, static_cast<uLong>(srcLen));
    return rc == Z_OK && dstLen == size_t(w) * size_t(h) * size_t(ch);
}

#ifndef HU_HEADLESS_TEST
inline GLuint UploadGLTex(uint16_t w, uint16_t h, uint8_t ch, const uint8_t* px, bool repeat = true) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    GLenum fmt = (ch == 4) ? GL_RGBA : GL_RGB;
    glTexImage2D(GL_TEXTURE_2D, 0, fmt, w, h, 0, fmt, GL_UNSIGNED_BYTE, px);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    return t;
}
#endif

class WorldAssetBank {
public:
#ifndef HU_HEADLESS_TEST
    std::vector<GLuint> textures;
#endif
    uint32_t texCount = 0;
    std::vector<StaticMaterial> materials;
    std::unordered_map<std::string, WorldModel> models;

    void Destroy() {
        for (auto& kv : models) kv.second.Destroy();
        models.clear();
        materials.clear();
#ifndef HU_HEADLESS_TEST
        if (!textures.empty()) {
            glDeleteTextures(static_cast<GLsizei>(textures.size()), textures.data());
            textures.clear();
        }
#endif
        texCount = 0;
    }

    const WorldModel* Get(const std::string& id) const {
        auto it = models.find(id);
        return it != models.end() ? &it->second : nullptr;
    }

    void ReleaseStaticCpuAndBatchedGpu() {
        for (auto& kv : models) {
            bool keepGpu = kv.first.rfind("veh_", 0) == 0 || kv.first.rfind("wpn_", 0) == 0 || kv.first == "prop_medkit";
            for (auto& p : kv.second.lod0) {
                p.DestroyCpu();
                if (!keepGpu) p.Destroy();
            }
            for (auto& p : kv.second.lod1) {
                p.DestroyCpu();
                if (!keepGpu) p.Destroy();
            }
        }
    }

    bool LoadFromMemory(const uint8_t* data, size_t size, bool retainCpu = false) {
        Destroy();
        if (!data || size < 20 || std::memcmp(data, "HUPK", 4) != 0) return false;
        ByteReader br(data + 4, size - 4);
        uint32_t ver = 0, nTex = 0, nMat = 0, nMod = 0;
        if (!br.ReadVal(ver) || !br.ReadVal(nTex) || !br.ReadVal(nMat) || !br.ReadVal(nMod)) return false;
        if (ver != 1) return false;

        texCount = nTex;
#ifndef HU_HEADLESS_TEST
        textures.resize(nTex, 0);
#endif
        std::vector<uint8_t> comp, raw;
        for (uint32_t i = 0; i < nTex; ++i) {
            uint16_t klen = 0, w = 0, h = 0;
            uint8_t ch = 0;
            uint32_t clen = 0;
            std::string key;
            if (!br.ReadVal(klen) || !br.ReadVal(w) || !br.ReadVal(h) || !br.ReadVal(ch) || !br.ReadVal(clen)) return false;
            if (!br.ReadStr(key, klen)) return false;
            comp.resize(clen);
            if (!br.Read(comp.data(), clen)) return false;
            if (!DecompressZlib(comp.data(), clen, w, h, ch, raw)) return false;
#ifndef HU_HEADLESS_TEST
            textures[i] = UploadGLTex(w, h, ch, raw.data(), true);
#endif
        }

        materials.resize(nMat);
        for (uint32_t i = 0; i < nMat; ++i) {
            StaticMaterial& m = materials[i];
            if (!br.Read(m.baseColor, 16) || !br.Read(m.emissive, 12) ||
                !br.ReadVal(m.metallic) || !br.ReadVal(m.roughness) || !br.ReadVal(m.flags) ||
                !br.ReadVal(m.texBase) || !br.ReadVal(m.texNorm) || !br.ReadVal(m.texArm) || !br.ReadVal(m.texEmit))
                return false;
        }

        std::vector<StaticVert> verts;
        std::vector<uint32_t> idx;
        for (uint32_t mi = 0; mi < nMod; ++mi) {
            uint16_t klen = 0, nL0 = 0, nL1 = 0;
            Vec3 bmin{}, bmax{};
            std::string key;
            if (!br.ReadVal(klen) || !br.ReadVal(bmin) || !br.ReadVal(bmax) || !br.ReadVal(nL0) || !br.ReadVal(nL1)) return false;
            if (!br.ReadStr(key, klen)) return false;
            WorldModel& wm = models[key];
            wm.bmin = bmin;
            wm.bmax = bmax;
            wm.lod0.resize(nL0);
            wm.lod1.resize(nL1);
            auto readPart = [&](WorldPart& wp) -> bool {
                if (!br.ReadVal(wp.role) || !br.ReadVal(wp.pivot) || !br.ReadVal(wp.matIdx) ||
                    !br.ReadVal(wp.vertCount) || !br.ReadVal(wp.indexCount)) return false;
                verts.resize(wp.vertCount);
                idx.resize(wp.indexCount);
                if (!br.Read(verts.data(), verts.size() * sizeof(StaticVert))) return false;
                if (!br.Read(idx.data(), idx.size() * sizeof(uint32_t))) return false;
#ifndef HU_HEADLESS_TEST
                if (retainCpu) {
                    wp.cpuVerts = verts;
                    wp.cpuIdx = idx;
                }
                bool isDynamic = key.rfind("veh_", 0) == 0 || key.rfind("wpn_", 0) == 0 || key == "prop_medkit" || !retainCpu;
                if (isDynamic && wp.vertCount > 0 && wp.indexCount > 0) {
                    glGenVertexArrays(1, &wp.vao);
                    glGenBuffers(1, &wp.vbo);
                    glGenBuffers(1, &wp.ebo);
                    glBindVertexArray(wp.vao);
                    glBindBuffer(GL_ARRAY_BUFFER, wp.vbo);
                    glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(StaticVert), verts.data(), GL_STATIC_DRAW);
                    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, wp.ebo);
                    glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * sizeof(uint32_t), idx.data(), GL_STATIC_DRAW);
                    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(StaticVert), (void*)offsetof(StaticVert, pos));
                    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(StaticVert), (void*)offsetof(StaticVert, nrm));
                    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(StaticVert), (void*)offsetof(StaticVert, tan));
                    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(StaticVert), (void*)offsetof(StaticVert, uv));
                    glEnableVertexAttribArray(4); glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(StaticVert), (void*)offsetof(StaticVert, col));
                    glBindVertexArray(0);
                }
#else
                (void)retainCpu;
#endif
                return true;
            };
            for (uint16_t j = 0; j < nL0; ++j) if (!readPart(wm.lod0[j])) return false;
            for (uint16_t j = 0; j < nL1; ++j) if (!readPart(wm.lod1[j])) return false;
        }
        return true;
    }
};

class CharAssetBank {
public:
#ifndef HU_HEADLESS_TEST
    std::vector<GLuint> textures;
#endif
    uint32_t texCount = 0;
    std::unordered_map<std::string, CharModel> chars;
    std::unordered_map<std::string, AnimClip> clips;

    void Destroy() {
        for (auto& kv : chars) kv.second.Destroy();
        chars.clear();
        clips.clear();
#ifndef HU_HEADLESS_TEST
        if (!textures.empty()) {
            glDeleteTextures(static_cast<GLsizei>(textures.size()), textures.data());
            textures.clear();
        }
#endif
        texCount = 0;
    }

    const CharModel* GetChar(const std::string& id) const {
        auto it = chars.find(id);
        return it != chars.end() ? &it->second : nullptr;
    }

    const AnimClip* GetClip(const std::string& id) const {
        auto it = clips.find(id);
        return it != clips.end() ? &it->second : nullptr;
    }

    bool LoadCharsFromMemory(const uint8_t* data, size_t size) {
        if (!data || size < 16 || std::memcmp(data, "HUCH", 4) != 0) return false;
        ByteReader br(data + 4, size - 4);
        uint32_t ver = 0, nTex = 0, nChars = 0;
        if (!br.ReadVal(ver) || !br.ReadVal(nTex) || !br.ReadVal(nChars) || ver != 1) return false;

        texCount = nTex;
#ifndef HU_HEADLESS_TEST
        textures.resize(nTex, 0);
#endif
        std::vector<uint8_t> comp, raw;
        for (uint32_t i = 0; i < nTex; ++i) {
            uint16_t klen = 0, w = 0, h = 0;
            uint8_t ch = 0;
            uint32_t clen = 0;
            std::string key;
            if (!br.ReadVal(klen) || !br.ReadVal(w) || !br.ReadVal(h) || !br.ReadVal(ch) || !br.ReadVal(clen)) return false;
            if (!br.ReadStr(key, klen)) return false;
            comp.resize(clen);
            if (!br.Read(comp.data(), clen)) return false;
            if (!DecompressZlib(comp.data(), clen, w, h, ch, raw)) return false;
#ifndef HU_HEADLESS_TEST
            textures[i] = UploadGLTex(w, h, ch, raw.data(), false);
#endif
        }

        std::vector<SkinnedVert> verts;
        std::vector<uint32_t> idx;
        for (uint32_t ci = 0; ci < nChars; ++ci) {
            uint16_t clen = 0;
            float hm = 1.8f;
            uint8_t nL0 = 0, nL1 = 0;
            std::string cid;
            if (!br.ReadVal(clen) || !br.ReadVal(hm) || !br.ReadVal(nL0) || !br.ReadVal(nL1)) return false;
            if (!br.ReadStr(cid, clen)) return false;
            CharModel& cm = chars[cid];
            cm.heightM = hm;
            if (!br.Read(cm.restPos, sizeof(cm.restPos)) || !br.Read(cm.restToCanon, sizeof(cm.restToCanon))) return false;
            cm.lod0.resize(nL0);
            cm.lod1.resize(nL1);
            auto readPart = [&](CharPart& cp) -> bool {
                if (!br.ReadVal(cp.texBase) || !br.ReadVal(cp.texNorm) || !br.ReadVal(cp.flags) ||
                    !br.Read(cp.baseColor, 16) || !br.ReadVal(cp.metallic) || !br.ReadVal(cp.roughness) ||
                    !br.ReadVal(cp.vertCount) || !br.ReadVal(cp.indexCount)) return false;
                verts.resize(cp.vertCount);
                idx.resize(cp.indexCount);
                if (!br.Read(verts.data(), verts.size() * sizeof(SkinnedVert))) return false;
                if (!br.Read(idx.data(), idx.size() * sizeof(uint32_t))) return false;
#ifndef HU_HEADLESS_TEST
                if (cp.vertCount > 0 && cp.indexCount > 0) {
                    glGenVertexArrays(1, &cp.vao);
                    glGenBuffers(1, &cp.vbo);
                    glGenBuffers(1, &cp.ebo);
                    glBindVertexArray(cp.vao);
                    glBindBuffer(GL_ARRAY_BUFFER, cp.vbo);
                    glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(SkinnedVert), verts.data(), GL_STATIC_DRAW);
                    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, cp.ebo);
                    glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * sizeof(uint32_t), idx.data(), GL_STATIC_DRAW);
                    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(SkinnedVert), (void*)offsetof(SkinnedVert, pos));
                    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(SkinnedVert), (void*)offsetof(SkinnedVert, nrm));
                    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(SkinnedVert), (void*)offsetof(SkinnedVert, tan));
                    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(SkinnedVert), (void*)offsetof(SkinnedVert, uv));
                    glEnableVertexAttribArray(4); glVertexAttribPointer(4, 4, GL_UNSIGNED_BYTE, GL_FALSE, sizeof(SkinnedVert), (void*)offsetof(SkinnedVert, j));
                    glEnableVertexAttribArray(5); glVertexAttribPointer(5, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(SkinnedVert), (void*)offsetof(SkinnedVert, w));
                    glBindVertexArray(0);
                }
#endif
                return true;
            };
            for (uint8_t j = 0; j < nL0; ++j) if (!readPart(cm.lod0[j])) return false;
            for (uint8_t j = 0; j < nL1; ++j) if (!readPart(cm.lod1[j])) return false;
        }
        return true;
    }

    bool LoadAnimsFromMemory(const uint8_t* data, size_t size) {
        if (!data || size < 12 || std::memcmp(data, "HUAN", 4) != 0) return false;
        ByteReader br(data + 4, size - 4);
        uint32_t ver = 0, nClips = 0;
        if (!br.ReadVal(ver) || !br.ReadVal(nClips) || ver != 1) return false;
        for (uint32_t i = 0; i < nClips; ++i) {
            uint16_t nlen = 0;
            float dur = 1.0f;
            uint8_t loop = 1;
            uint32_t nf = 0;
            if (!br.ReadVal(nlen) || !br.ReadVal(dur) || !br.ReadVal(loop) || !br.ReadVal(nf)) return false;
            std::string name;
            if (!br.ReadStr(name, nlen)) return false;
            AnimClip& ac = clips[name];
            ac.name = name;
            ac.duration = dur;
            ac.loop = (loop != 0);
            ac.nFrames = nf;
            ac.hipsPos.resize(nf);
            ac.deltaRotT.resize(size_t(nf) * kBoneCount);
            if (!br.Read(ac.hipsPos.data(), ac.hipsPos.size() * sizeof(Vec3))) return false;
            if (!br.Read(ac.deltaRotT.data(), ac.deltaRotT.size() * sizeof(Quat))) return false;
        }
        return true;
    }
};

// Evaluates exact 24-bone skinning matrices and world-space bone poses for prop attachments!
struct CharSkeletonEval {
    Mat4 skinMats[kBoneCount]{};
    Vec3 worldPos[kBoneCount]{};
    Quat worldDelta[kBoneCount]{};

    void Evaluate(const CharModel& cm, const Vec3& hipsPos, const Quat deltaT[kBoneCount],
                  float extraUpperPitch = 0.0f) {
        for (int b = 0; b < kBoneCount; ++b) {
            Quat dT = deltaT[b];
            if (extraUpperPitch != 0.0f && (b == B_SPINE || b == B_CHEST || b == B_UPPER_CHEST)) {
                dT = Quat::FromAxisAngle({1, 0, 0}, extraUpperPitch * 0.35f) * dT;
            }
            Quat dm = (dT * cm.restToCanon[b]).Normalized();
            worldDelta[b] = dm;
            int p = kBoneParent[b];
            if (p < 0) {
                worldPos[b] = cm.restPos[b];
            } else if (b == B_HIPS || b == B_PELVIS) {
                worldPos[b] = hipsPos;
            } else {
                Vec3 offset = cm.restPos[b] - cm.restPos[p];
                worldPos[b] = worldPos[p] + worldDelta[p].Rotate(offset);
            }
            skinMats[b] = Mat4::Translate(worldPos[b]) * Mat4::FromQuat(dm) * Mat4::Translate(-cm.restPos[b]);
        }
    }
};

} // namespace hu
