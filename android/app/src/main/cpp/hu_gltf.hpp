#pragma once
#include "hu_math.hpp"
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace hu {

// Lightweight, zero-exception C++17 glTF 2.0 Binary (.glb) inspector & mesh loader.
struct GlbSummary {
    bool valid = false;
    uint32_t version = 0;
    uint32_t totalLength = 0;
    size_t jsonSize = 0;
    size_t binSize = 0;
    int meshCount = 0;
    int materialCount = 0;
    int skinCount = 0;
    int animationCount = 0;
    int imageCount = 0;
};

inline GlbSummary ParseGlbHeader(const uint8_t* data, size_t size) {
    GlbSummary out;
    if (!data || size < 20) return out;
    uint32_t magic = 0, ver = 0, len = 0;
    std::memcpy(&magic, data + 0, 4);
    std::memcpy(&ver, data + 4, 4);
    std::memcpy(&len, data + 8, 4);
    if (magic != 0x46546C67u || ver != 2u || len > size) return out;

    size_t off = 12;
    std::string json;
    while (off + 8 <= len) {
        uint32_t clen = 0, ctype = 0;
        std::memcpy(&clen, data + off, 4);
        std::memcpy(&ctype, data + off + 4, 4);
        off += 8;
        if (off + clen > len) return out;
        if (ctype == 0x4E4F534Au) {
            json.assign(reinterpret_cast<const char*>(data + off), clen);
            out.jsonSize = clen;
        } else if (ctype == 0x004E4942u) {
            out.binSize = clen;
        }
        off += clen;
    }
    if (json.empty()) return out;

    auto countArrayElems = [&](const char* key) -> int {
        std::string needle = std::string("\"") + key + "\":[";
        size_t pos = json.find(needle);
        if (pos == std::string::npos) {
            needle = std::string("\"") + key + "\": [";
            pos = json.find(needle);
        }
        if (pos == std::string::npos) return 0;
        size_t p = json.find('[', pos);
        int depth = 0, count = 0;
        bool inStr = false;
        for (size_t i = p; i < json.size(); ++i) {
            char c = json[i];
            if (c == '"' && (i == 0 || json[i - 1] != '\\')) inStr = !inStr;
            if (inStr) continue;
            if (c == '[' || c == '{') {
                if (depth == 1 && c == '{') count++;
                depth++;
            } else if (c == ']' || c == '}') {
                depth--;
                if (depth == 0) break;
            }
        }
        return count;
    };

    out.valid = true;
    out.version = ver;
    out.totalLength = len;
    out.meshCount = countArrayElems("meshes");
    out.materialCount = countArrayElems("materials");
    out.skinCount = countArrayElems("skins");
    out.animationCount = countArrayElems("animations");
    out.imageCount = countArrayElems("images");
    return out;
}

} // namespace hu
