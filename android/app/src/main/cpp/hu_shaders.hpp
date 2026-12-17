#pragma once
#include "hu_math.hpp"
#include <GLES3/gl3.h>
#include <android/log.h>
#include <string>
#include <vector>

namespace hu {

struct GLShader {
    GLuint prog = 0;
    struct UniformSlot {
        const char* lit = nullptr;
        std::string name;
        GLint loc = -1;
    };
    mutable std::vector<UniformSlot> cache;

    void Destroy() {
        cache.clear();
        if (prog) { glDeleteProgram(prog); prog = 0; }
    }

    bool Compile(const char* vsSrc, const char* fsSrc, const char* tag) {
        Destroy();
        GLuint vs = CompileOne(GL_VERTEX_SHADER, vsSrc, tag);
        GLuint fs = CompileOne(GL_FRAGMENT_SHADER, fsSrc, tag);
        if (!vs || !fs) {
            if (vs) glDeleteShader(vs);
            if (fs) glDeleteShader(fs);
            return false;
        }
        prog = glCreateProgram();
        glAttachShader(prog, vs);
        glAttachShader(prog, fs);
        glLinkProgram(prog);
        GLint ok = 0;
        glGetProgramiv(prog, GL_LINK_STATUS, &ok);
        if (!ok) {
            char log[512]{};
            glGetProgramInfoLog(prog, sizeof(log), nullptr, log);
            __android_log_print(ANDROID_LOG_ERROR, "HandsUp", "Link fail %s: %s", tag, log);
            Destroy();
        }
        glDeleteShader(vs);
        glDeleteShader(fs);
        cache.reserve(40);
        return prog != 0;
    }

    GLint Loc(const char* n) const {
        if (!prog || !n) return -1;
        for (const auto& s : cache) if (s.lit == n) return s.loc;
        for (const auto& s : cache) if (s.name == n) return s.loc;
        GLint loc = glGetUniformLocation(prog, n);
        cache.push_back({n, n, loc});
        return loc;
    }

    void SetM4(const char* n, const Mat4& m) const { GLint l = Loc(n); if (l >= 0) glUniformMatrix4fv(l, 1, GL_FALSE, m.m); }
    void SetM4Array(const char* n, const Mat4* m, int cnt) const { GLint l = Loc(n); if (l >= 0 && cnt > 0) glUniformMatrix4fv(l, cnt, GL_FALSE, m[0].m); }
    void SetF1(const char* n, float v) const { GLint l = Loc(n); if (l >= 0) glUniform1f(l, v); }
    void SetI1(const char* n, int v) const { GLint l = Loc(n); if (l >= 0) glUniform1i(l, v); }
    void SetV2(const char* n, float x, float y) const { GLint l = Loc(n); if (l >= 0) glUniform2f(l, x, y); }
    void SetV3(const char* n, const Vec3& v) const { GLint l = Loc(n); if (l >= 0) glUniform3f(l, v.x, v.y, v.z); }
    void SetV4(const char* n, const Vec4& v) const { GLint l = Loc(n); if (l >= 0) glUniform4f(l, v.x, v.y, v.z, v.w); }

private:
    static GLuint CompileOne(GLenum type, const char* src, const char* tag) {
        GLuint sh = glCreateShader(type);
        glShaderSource(sh, 1, &src, nullptr);
        glCompileShader(sh);
        GLint ok = 0;
        glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[512]{};
            glGetShaderInfoLog(sh, sizeof(log), nullptr, log);
            __android_log_print(ANDROID_LOG_ERROR, "HandsUp", "Shader %s err: %s", tag, log);
            glDeleteShader(sh);
            return 0;
        }
        return sh;
    }
};

class ShaderBank {
public:
    GLShader shadow, skinnedShadow, worldPbr, skinnedPbr, sky, blit, ui, fx;

    bool CompileAll() {
        bool ok = true;
        ok &= shadow.Compile(kShadowVS, kShadowFS, "Shadow");
        ok &= skinnedShadow.Compile(kSkinnedShadowVS, kShadowFS, "SkinnedShadow");
        ok &= worldPbr.Compile(kWorldVS, kPbrFS, "WorldPBR");
        ok &= skinnedPbr.Compile(kSkinnedVS, kPbrFS, "SkinnedPBR");
        ok &= sky.Compile(kSkyVS, kSkyFS, "Sky");
        ok &= blit.Compile(kSkyVS, kBlitFS, "Blit");
        ok &= ui.Compile(kUIVS, kUIFS, "UI");
        ok &= fx.Compile(kFxVS, kFxFS, "FX");
        return ok;
    }

    void DestroyAll() {
        shadow.Destroy(); skinnedShadow.Destroy();
        worldPbr.Destroy(); skinnedPbr.Destroy();
        sky.Destroy(); blit.Destroy(); ui.Destroy(); fx.Destroy();
    }

private:
    static constexpr const char* kShadowVS = R"(#version 300 es
precision highp float;
layout(location=0) in vec3 a_pos;
uniform mat4 u_mvp;
void main() { gl_Position = u_mvp * vec4(a_pos, 1.0); }
)";

    static constexpr const char* kSkinnedShadowVS = R"(#version 300 es
precision highp float;
layout(location=0) in vec3 a_pos;
layout(location=4) in vec4 a_joints;
layout(location=5) in vec4 a_weights;
uniform mat4 u_mvp;
uniform mat4 u_bones[24];
void main() {
    ivec4 j = clamp(ivec4(a_joints + 0.5), ivec4(0), ivec4(23));
    mat4 sk = u_bones[j.x] * a_weights.x
            + u_bones[j.y] * a_weights.y
            + u_bones[j.z] * a_weights.z
            + u_bones[j.w] * a_weights.w;
    gl_Position = u_mvp * (sk * vec4(a_pos, 1.0));
}
)";

    static constexpr const char* kShadowFS = R"(#version 300 es
precision highp float;
out vec4 fragColor;
void main() { fragColor = vec4(1.0); }
)";

    static constexpr const char* kWorldVS = R"(#version 300 es
precision highp float;
layout(location=0) in vec3 a_pos;
layout(location=1) in vec3 a_nrm;
layout(location=2) in vec4 a_tan;
layout(location=3) in vec2 a_uv;
layout(location=4) in vec4 a_col;

uniform mat4 u_model;
uniform mat4 u_mvp;
uniform mat4 u_lightVP;

out vec3 v_worldPos;
out vec3 v_nrm;
out vec4 v_tan;
out vec2 v_uv;
out vec4 v_col;
out vec4 v_lightPos;

void main() {
    vec4 wp = u_model * vec4(a_pos, 1.0);
    v_worldPos = wp.xyz;
    mat3 nm = mat3(u_model);
    v_nrm = normalize(nm * a_nrm);
    v_tan = vec4(normalize(nm * a_tan.xyz), a_tan.w);
    v_uv = a_uv;
    v_col = a_col;
    v_lightPos = u_lightVP * wp;
    gl_Position = u_mvp * vec4(a_pos, 1.0);
}
)";

    static constexpr const char* kSkinnedVS = R"(#version 300 es
precision highp float;
layout(location=0) in vec3 a_pos;
layout(location=1) in vec3 a_nrm;
layout(location=2) in vec4 a_tan;
layout(location=3) in vec2 a_uv;
layout(location=4) in vec4 a_joints;
layout(location=5) in vec4 a_weights;

uniform mat4 u_model;
uniform mat4 u_mvp;
uniform mat4 u_lightVP;
uniform mat4 u_bones[24];

out vec3 v_worldPos;
out vec3 v_nrm;
out vec4 v_tan;
out vec2 v_uv;
out vec4 v_col;
out vec4 v_lightPos;

void main() {
    ivec4 j = clamp(ivec4(a_joints + 0.5), ivec4(0), ivec4(23));
    mat4 sk = u_bones[j.x] * a_weights.x
            + u_bones[j.y] * a_weights.y
            + u_bones[j.z] * a_weights.z
            + u_bones[j.w] * a_weights.w;
    vec4 lp = sk * vec4(a_pos, 1.0);
    vec3 ln = mat3(sk) * a_nrm;
    vec3 lt = mat3(sk) * a_tan.xyz;
    vec4 wp = u_model * lp;
    mat3 nm = mat3(u_model);
    v_worldPos = wp.xyz;
    v_nrm = normalize(nm * ln);
    v_tan = vec4(normalize(nm * lt), a_tan.w);
    v_uv = a_uv;
    v_col = vec4(1.0);
    v_lightPos = u_lightVP * wp;
    gl_Position = u_mvp * lp;
}
)";

    // Shared PBR Fragment Shader: Tangent-space normal mapping, ARM (AO/Roughness/Metal),
    // PCF 3x3 shadow mapping, GTA SA golden-sunset / neon-night atmospheric haze,
    // dynamic police red/blue siren point light, wet-road specular, ACES Filmic tone mapping.
    static constexpr const char* kPbrFS = R"(#version 300 es
precision highp float;

in vec3 v_worldPos;
in vec3 v_nrm;
in vec4 v_tan;
in vec2 v_uv;
in vec4 v_col;
in vec4 v_lightPos;

uniform sampler2D u_texBase;
uniform sampler2D u_texNorm;
uniform sampler2D u_texArm;
uniform sampler2D u_texEmit;
uniform sampler2D u_shadowMap;

uniform vec4 u_baseColor;
uniform vec3 u_emissive;
uniform float u_metallic;
uniform float u_roughness;
uniform int u_hasBase;
uniform int u_hasNorm;
uniform int u_hasArm;
uniform int u_hasEmit;
uniform int u_hasShadow;
uniform int u_alphaBlend;

uniform vec3 u_camPos;
uniform vec3 u_sunDir;
uniform vec3 u_sunCol;
uniform vec3 u_skyCol;
uniform vec3 u_groundCol;
uniform vec3 u_fogCol;
uniform float u_fogDensity;
uniform float u_nightFactor;
uniform float u_shadowInv;

// Dynamic police siren / muzzle / streetlamp light
uniform vec3 u_sirenPos;
uniform vec3 u_sirenCol;
uniform vec3 u_muzzlePos;
uniform float u_muzzlePow;

out vec4 fragColor;

float ShadowPCF(vec4 lp, vec3 N, vec3 L) {
    if (u_hasShadow <= 0) return 1.0;
    vec3 proj = lp.xyz / max(0.001, lp.w) * 0.5 + 0.5;
    if (proj.x < 0.0 || proj.x > 1.0 || proj.y < 0.0 || proj.y > 1.0 || proj.z > 1.0) return 1.0;
    float bias = max(0.0018, 0.0045 * (1.0 - max(0.0, dot(N, L))));
    if (u_hasShadow == 1) {
        float d = texture(u_shadowMap, proj.xy).r;
        return (proj.z - bias <= d) ? 1.0 : 0.0;
    }
    vec2 texel = vec2(max(u_shadowInv, 0.0009)) * 0.75;
    float vis = 0.0;
    vis += (proj.z - bias <= texture(u_shadowMap, proj.xy + vec2(-texel.x, -texel.y)).r) ? 0.25 : 0.0;
    vis += (proj.z - bias <= texture(u_shadowMap, proj.xy + vec2( texel.x, -texel.y)).r) ? 0.25 : 0.0;
    vis += (proj.z - bias <= texture(u_shadowMap, proj.xy + vec2(-texel.x,  texel.y)).r) ? 0.25 : 0.0;
    vis += (proj.z - bias <= texture(u_shadowMap, proj.xy + vec2( texel.x,  texel.y)).r) ? 0.25 : 0.0;
    return vis;
}

vec3 ACESFilmic(vec3 x) {
    float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main() {
    vec4 texC = (u_hasBase != 0) ? texture(u_texBase, v_uv) : vec4(1.0);
    if (u_alphaBlend != 0 && texC.a < 0.18) discard;
    vec3 albedo = pow(texC.rgb * u_baseColor.rgb * v_col.rgb, vec3(2.2));
    float alpha = texC.a * u_baseColor.a;

    float ao = 1.0;
    float rough = u_roughness;
    float metal = u_metallic;
    if (u_hasArm != 0) {
        vec3 arm = texture(u_texArm, v_uv).rgb;
        ao = mix(1.0, arm.r, 0.85);
        rough = clamp(arm.g * max(0.35, u_roughness), 0.06, 1.0);
        metal = clamp(arm.b, 0.0, 1.0);
    }

    vec3 N = normalize(v_nrm);
    if (u_hasNorm != 0) {
        vec3 T = normalize(v_tan.xyz);
        vec3 B = normalize(cross(N, T)) * v_tan.w;
        vec3 tn = texture(u_texNorm, v_uv).xyz * 2.0 - 1.0;
        N = normalize(T * tn.x + B * tn.y + N * tn.z);
    }

    vec3 V = normalize(u_camPos - v_worldPos);
    vec3 L = normalize(u_sunDir);
    vec3 H = normalize(L + V);

    float NdotL = max(dot(N, L), 0.0);
    float NdotV = max(dot(N, V), 0.001);
    float NdotH = max(dot(N, H), 0.0);

    // Simplified GGX PBR Specular + Diffuse
    vec3 F0 = mix(vec3(0.04), albedo, metal);
    vec3 F = F0 + (1.0 - F0) * pow(1.0 - max(dot(H, V), 0.0), 5.0);
    float a2 = rough * rough;
    float dDen = (NdotH * NdotH * (a2 - 1.0) + 1.0);
    float D = a2 / max(0.001, 3.14159 * dDen * dDen);
    float k = (rough + 1.0) * (rough + 1.0) * 0.125;
    float G = (NdotV / (NdotV * (1.0 - k) + k)) * (NdotL / (NdotL * (1.0 - k) + k + 0.001));
    vec3 spec = (D * G * F) / max(0.05, 4.0 * NdotV * NdotL + 0.05);

    float shad = ShadowPCF(v_lightPos, N, L);
    vec3 kD = (1.0 - F) * (1.0 - metal);
    vec3 sunLit = (kD * albedo / 3.14159 + spec * 0.65) * u_sunCol * NdotL * mix(0.28, 1.0, shad);

    // Hemisphere ambient + rim Fresnel (makes characters & cars pop like 2004 GTA crime art!)
    vec3 hemi = mix(u_groundCol, u_skyCol, N.y * 0.5 + 0.5);
    vec3 ambient = hemi * albedo * ao * 0.72;
    float rim = pow(1.0 - NdotV, 3.5) * (0.22 + 0.35 * u_nightFactor);
    vec3 rimCol = mix(u_sunCol, vec3(0.35, 0.62, 1.0), u_nightFactor) * rim * (1.0 - rough * 0.5);

    // Dynamic Police Siren Point Light (Red/Blue flashing wash across streets & buildings!)
    vec3 sVec = u_sirenPos - v_worldPos;
    float sDist = length(sVec);
    vec3 sirenLit = vec3(0.0);
    if (sDist < 26.0) {
        vec3 sL = sVec / max(0.01, sDist);
        float att = pow(1.0 - sDist / 26.0, 2.0);
        float sDiff = max(dot(N, sL), 0.15);
        sirenLit = u_sirenCol * (albedo * sDiff + vec3(0.18) * (1.0 - rough)) * att * 2.4;
    }

    // Muzzle Flash Point Light
    vec3 muzzleLit = vec3(0.0);
    if (u_muzzlePow > 0.01) {
        float mDist = length(u_muzzlePos - v_worldPos);
        if (mDist < 12.0) {
            float matt = pow(1.0 - mDist / 12.0, 2.0);
            muzzleLit = vec3(1.0, 0.72, 0.32) * albedo * matt * u_muzzlePow * 3.0;
        }
    }

    // Emissives (headlights, brakelights, neon, window lights)
    vec3 emitTex = (u_hasEmit != 0) ? pow(texture(u_texEmit, v_uv).rgb, vec3(2.2)) : vec3(1.0);
    vec3 emit = u_emissive * emitTex;

    vec3 col = ambient + sunLit + rimCol + sirenLit + muzzleLit + emit;

    // Distance atmospheric perspective (2004 West Coast smog/sunset haze)
    float dist = length(u_camPos - v_worldPos);
    float fogF = 1.0 - exp(-dist * u_fogDensity);
    col = mix(col, pow(u_fogCol, vec3(2.2)), clamp(fogF, 0.0, 0.92));

    col = ACESFilmic(col * 1.15);
    col = pow(col, vec3(1.0 / 2.2));
    fragColor = vec4(col, alpha);
}
)";

    static constexpr const char* kSkyVS = R"(#version 300 es
precision highp float;
layout(location=0) in vec2 a_pos;
out vec2 v_ndc;
void main() {
    v_ndc = a_pos;
    gl_Position = vec4(a_pos, 0.9999, 1.0);
}
)";

    static constexpr const char* kSkyFS = R"(#version 300 es
precision highp float;
in vec2 v_ndc;
uniform mat4 u_invViewProj;
uniform vec3 u_sunDir;
uniform vec3 u_zenithCol;
uniform vec3 u_horizonCol;
uniform vec3 u_sunCol;
uniform float u_nightFactor;
uniform float u_time;
out vec4 fragColor;

float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }

void main() {
    vec4 wp = u_invViewProj * vec4(v_ndc, 1.0, 1.0);
    vec3 dir = normalize(wp.xyz / wp.w);
    float h = clamp(dir.y, -0.1, 1.0);
    float t = pow(clamp(h, 0.0, 1.0), 0.55);
    vec3 col = mix(u_horizonCol, u_zenithCol, t);

    // Sun glow + GTA SA golden horizon bloom
    float sDot = max(dot(dir, normalize(u_sunDir)), 0.0);
    col += u_sunCol * pow(sDot, 12.0) * 0.45 * (1.0 - 0.7 * u_nightFactor);
    col += u_sunCol * smoothstep(0.9985, 0.9996, sDot) * 2.0 * (1.0 - u_nightFactor);

    // Subtle procedural stars at night
    if (u_nightFactor > 0.25 && h > 0.12) {
        vec2 suv = floor(dir.xz / max(0.2, dir.y) * 140.0);
        float st = step(0.994, hash(suv));
        col += vec3(0.85, 0.9, 1.0) * st * (u_nightFactor - 0.25) * 1.1;
    }

    // Subtle drifting cloud bands
    if (h > 0.04) {
        vec2 cuv = dir.xz / (h + 0.18) * 1.8 + vec2(u_time * 0.012, u_time * 0.005);
        float n = sin(cuv.x * 2.3 + sin(cuv.y * 1.9)) * 0.5 + 0.5;
        float cl = smoothstep(0.55, 0.92, n) * smoothstep(0.04, 0.35, h) * 0.22;
        col = mix(col, mix(u_horizonCol * 1.15, vec3(0.18, 0.2, 0.28), u_nightFactor), cl);
    }

    fragColor = vec4(col, 1.0);
}
)";

    static constexpr const char* kBlitFS = R"(#version 300 es
precision mediump float;
in vec2 v_ndc;
uniform sampler2D u_tex;
out vec4 fragColor;
void main() {
    fragColor = texture(u_tex, v_ndc * 0.5 + 0.5);
}
)";

    static constexpr const char* kUIVS = R"(#version 300 es
precision highp float;
layout(location=0) in vec2 a_pos;
layout(location=1) in vec2 a_uv;
layout(location=2) in vec4 a_col;
uniform vec2 u_screen;
out vec2 v_uv;
out vec4 v_col;
void main() {
    v_uv = a_uv;
    v_col = a_col;
    vec2 ndc = (a_pos / u_screen) * 2.0 - 1.0;
    gl_Position = vec4(ndc.x, -ndc.y, 0.0, 1.0);
}
)";

    static constexpr const char* kUIFS = R"(#version 300 es
precision mediump float;
in vec2 v_uv;
in vec4 v_col;
uniform sampler2D u_tex;
uniform int u_useTex;
out vec4 fragColor;
void main() {
    vec4 c = v_col;
    if (u_useTex != 0) c *= texture(u_tex, v_uv);
    fragColor = c;
}
)";

    static constexpr const char* kFxVS = R"(#version 300 es
precision highp float;
layout(location=0) in vec3 a_pos;
layout(location=1) in vec2 a_uv;
layout(location=2) in vec4 a_col;
uniform mat4 u_vp;
out vec2 v_uv;
out vec4 v_col;
void main() {
    v_uv = a_uv;
    v_col = a_col;
    gl_Position = u_vp * vec4(a_pos, 1.0);
}
)";

    static constexpr const char* kFxFS = R"(#version 300 es
precision mediump float;
in vec2 v_uv;
in vec4 v_col;
out vec4 fragColor;
void main() {
    float r = length(v_uv * 2.0 - 1.0);
    float a = smoothstep(1.0, 0.2, r) * v_col.a;
    fragColor = vec4(v_col.rgb, a);
}
)";
};

} // namespace hu
