#pragma once
#include "hu_math.hpp"
#include "hu_world.hpp"
#include "hu_story.hpp"
#include "hu_entities.hpp"
#ifndef HU_HEADLESS_TEST
#include "hu_shaders.hpp"
#include <GLES3/gl3.h>
#endif
#include <vector>
#include <string>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <algorithm>

namespace hu {

#ifdef HU_HEADLESS_TEST
struct GLShader {
    void SetI1(const char*, int) const {}
};
using GLuint = unsigned int;
#endif

struct UIVert {
    float x, y, u, v;
    float r, g, b, a;
};

struct TouchButtonRect {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool Valid() const { return x1 > x0 + 1.0f && y1 > y0 + 1.0f; }
    bool Hit(float px, float py, float pad = 0.0f) const {
        if (!Valid()) return false;
        return px >= (x0 - pad) && px <= (x1 + pad) && py >= (y0 - pad) && py <= (y1 + pad);
    }
    float Width() const { return std::max(0.0f, x1 - x0); }
    float Height() const { return std::max(0.0f, y1 - y0); }
    float Cx() const { return (x0 + x1) * 0.5f; }
    float Cy() const { return (y0 + y1) * 0.5f; }
};

struct TouchInputState {
    bool moveActive = false;
    int movePtr = -1;
    Vec2 moveOrigin{}, moveCur{}, moveAxis{};

    bool lookActive = false;
    int lookPtr = -1;
    Vec2 lookLast{}, lookDelta{};

    // Multi-touch tracked weapon/gas, aim/lock-on & brake pointers
    int firePtr = -1;
    int aimPtr = -1;
    int brakePtr = -1;
    Vec2 fireLast{}, aimLast{};

    bool fireHeld = false;
    bool aimHeld = false;
    bool brakeHeld = false;
    bool sprintHeld = false;
    bool crouchHeld = false;
    bool enterCarPressed = false;
    bool jumpPressed = false;
    bool handsUpPressed = false;
    bool nextWeaponPressed = false;
    bool phonePressed = false;
    bool interactPressed = false;
    bool pausePressed = false;
};

class GameUI {
public:
    GLuint fontTex = 0;
    float glyphMetrics[128 * 6]{};
    std::string glyphChars;
    GLuint vao = 0, vbo = 0;
    size_t vboCapBytes = 0;

    std::vector<UIVert> solidVerts;
    std::vector<UIVert> textVerts;

    float scrW = 1280.0f, scrH = 720.0f;
    float rawDensity = 2.0f;
    float dp = 2.0f;
    float safeL = 0, safeT = 0, safeR = 0, safeB = 0;

    // Ergonomic GTA SA mobile virtual joystick geometry
    Vec2 padDefaultCenter{160.0f, 560.0f};
    float padRadius = 104.0f;
    float padDragRadius = 92.0f;

    bool showPhoneMenu = false;
    int phoneTab = 0;
    bool showPauseMenu = false;
    bool inMainMenu = true;
    int graphicsQuality = 0; // 0=Smooth 60FPS, 1=High PBR
    int camSensIdx = 1;      // 0=Rendah, 1=Sedang, 2=Cepat
    bool showFps = true;
    float currentFps = 60.0f;
    float timeOfDay = 17.6f;
    bool nearCarPrompt = false;
    bool aimTargetLocked = false;

    // 3D->2D projected GTA SA target lock-on ring
    bool hasLockRing = false;
    Vec2 lockScreenPos{};
    float lockHpRatio = 1.0f;
    float lockRingRad = 32.0f;

    std::string toastMsg;
    float toastTimer = 0.0f;

    // Interactive HUD rects (GTA San Andreas circular pads & weapon box)
    TouchButtonRect btnFire{}, btnAim{}, btnEnterCar{}, btnHandsUp{}, btnJump{}, btnWeapon{}, btnPhone{}, btnSprint{}, btnPause{};
    TouchButtonRect btnStartNew{}, btnStartFree{};
    TouchButtonRect btnCutsceneNext{}, btnCutsceneSkip{};
    TouchButtonRect btnEndingChoice[4]{};
    TouchButtonRect btnPhoneTab[4]{};
    TouchButtonRect btnPhoneAction[8]{};
    TouchButtonRect btnCloseMenu{};

    static float ComputeDp(float w, float h, float density) {
        float minDim = std::min(w, h);
        float maxDim = std::max(w, h);
        float d = (density > 0.5f) ? density : (minDim / 390.0f);
        float dpMin = minDim / 420.0f;
        float dpMax = std::min(minDim / 335.0f, maxDim / 640.0f);
        if (dpMax < dpMin) dpMax = dpMin;
        return ClampF(d, dpMin, dpMax);
    }

    float CamSensitivity() const {
        if (camSensIdx == 0) return 0.0028f;
        if (camSensIdx == 2) return 0.0062f;
        return 0.0044f;
    }

    void Init(GLuint ftex, const float* metrics, const std::string& chars) {
        fontTex = ftex;
        glyphChars = chars;
        if (metrics) {
            std::memcpy(glyphMetrics, metrics, std::min<size_t>(sizeof(glyphMetrics), chars.size() * 6 * sizeof(float)));
        }
#ifndef HU_HEADLESS_TEST
        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &vbo);
        vboCapBytes = 131072;
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, vboCapBytes, nullptr, GL_STREAM_DRAW);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(UIVert), (void*)offsetof(UIVert, x));
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(UIVert), (void*)offsetof(UIVert, u));
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(UIVert), (void*)offsetof(UIVert, r));
        glBindVertexArray(0);
#endif
    }

    void Destroy() {
#ifndef HU_HEADLESS_TEST
        if (vbo) { glDeleteBuffers(1, &vbo); vbo = 0; vboCapBytes = 0; }
        if (vao) { glDeleteVertexArrays(1, &vao); vao = 0; }
        if (fontTex) { glDeleteTextures(1, &fontTex); fontTex = 0; }
#endif
    }

    void ShowToast(const std::string& m, float dur = 2.8f) {
        toastMsg = m;
        toastTimer = dur;
    }

    void Begin(float w, float h, float density, float sL, float sT, float sR, float sB) {
        scrW = w; scrH = h;
        rawDensity = density;
        dp = ComputeDp(w, h, density);
        safeL = sL; safeT = sT; safeR = sR; safeB = sB;
        solidVerts.clear();
        textVerts.clear();
        padRadius = 52.0f * dp;
        padDragRadius = 46.0f * dp;
        padDefaultCenter = {safeL + 78.0f * dp, scrH - safeB - 74.0f * dp};
    }

    // GTA San Andreas Mobile layout (tested zero-overlap across phones/tablets)
    void ComputeControlsLayout(const GameStoryState& story, const Actor* pl) {
        float lx = 14.0f * dp + safeL;
        float ty = 10.0f * dp + safeT;
        float mSz = 84.0f * dp;

        // Compact circular Menu & Phone buttons beside Minimap
        btnPause = {lx + mSz + 8.0f * dp, ty, lx + mSz + 44.0f * dp, ty + 36.0f * dp};
        btnPhone = {lx + mSz + 8.0f * dp, ty + 44.0f * dp, lx + mSz + 44.0f * dp, ty + 80.0f * dp};

        // Iconic GTA SA Top-Right Weapon Box
        float rTop = scrW - 14.0f * dp - safeR;
        btnWeapon = {rTop - 64.0f * dp, ty, rTop, ty + 58.0f * dp};

        bool inCar = (pl && pl->vehicleIdx >= 0);
        float rEdge = scrW - 16.0f * dp - safeR;
        float bEdge = scrH - 16.0f * dp - safeB;

        if (inCar) {
            // GTA SA Mobile Driving Pedals: GAS (tall green right), BRAKE/REV (wide red left), EXIT CAR, SIREN/HBK
            btnFire = {rEdge - 58.0f * dp, bEdge - 88.0f * dp, rEdge - 2.0f * dp, bEdge - 2.0f * dp};
            btnJump = {rEdge - 126.0f * dp, bEdge - 76.0f * dp, rEdge - 70.0f * dp, bEdge - 2.0f * dp};
            btnEnterCar = {rEdge - 56.0f * dp, bEdge - 150.0f * dp, rEdge - 4.0f * dp, bEdge - 98.0f * dp};
            btnSprint = {rEdge - 122.0f * dp, bEdge - 138.0f * dp, rEdge - 74.0f * dp, bEdge - 90.0f * dp};
            btnAim = {};
        } else {
            // GTA SA Mobile On-Foot Circular Cluster:
            // Big FIRE (r=39dp), AIM Lock-On (r=28dp), RUN (r=26dp), JUMP (r=26dp), CAR/ENTER (r=26dp)
            auto circleRect = [&](float cx, float cy, float r) -> TouchButtonRect {
                return {cx - r, cy - r, cx + r, cy + r};
            };
            btnFire = circleRect(rEdge - 42.0f * dp, bEdge - 42.0f * dp, 39.0f * dp);
            btnSprint = circleRect(rEdge - 118.0f * dp, bEdge - 32.0f * dp, 26.0f * dp);
            btnAim = circleRect(rEdge - 114.0f * dp, bEdge - 98.0f * dp, 28.0f * dp);
            btnJump = circleRect(rEdge - 36.0f * dp, bEdge - 122.0f * dp, 26.0f * dp);
            btnEnterCar = circleRect(rEdge - 180.0f * dp, bEdge - 102.0f * dp, 26.0f * dp);
        }

        if (story.arrestPromptActive || (!inCar && story.wantedStars >= 1)) {
            float hw = 142.0f * dp;
            float cx = scrW * 0.5f;
            btnHandsUp = {cx - hw * 0.5f, bEdge - 44.0f * dp, cx + hw * 0.5f, bEdge - 8.0f * dp};
        } else {
            btnHandsUp = {};
        }
    }

    void ComputeMainMenuLayout() {
        float lx = 36.0f * dp + safeL;
        float btm = scrH - safeB;
        float bw = std::min(280.0f * dp, scrW * 0.46f);
        btnStartNew = {lx, btm - 142.0f * dp, lx + bw, btm - 92.0f * dp};
        btnStartFree = {lx, btm - 80.0f * dp, lx + bw, btm - 30.0f * dp};
    }

    void PushQuad(float x0, float y0, float x1, float y1, Vec4 c, float u0 = 0, float v0 = 0, float u1 = 0, float v1 = 0, bool isText = false) {
        UIVert q[6] = {
            {x0, y0, u0, v0, c.x, c.y, c.z, c.w},
            {x1, y0, u1, v0, c.x, c.y, c.z, c.w},
            {x1, y1, u1, v1, c.x, c.y, c.z, c.w},
            {x0, y0, u0, v0, c.x, c.y, c.z, c.w},
            {x1, y1, u1, v1, c.x, c.y, c.z, c.w},
            {x0, y1, u0, v1, c.x, c.y, c.z, c.w},
        };
        auto& dst = isText ? textVerts : solidVerts;
        dst.insert(dst.end(), q, q + 6);
    }

    void PushOutline(float x0, float y0, float x1, float y1, float t, Vec4 c) {
        PushQuad(x0, y0, x1, y0 + t, c);
        PushQuad(x0, y1 - t, x1, y1, c);
        PushQuad(x0, y0, x0 + t, y1, c);
        PushQuad(x1 - t, y0, x1, y1, c);
    }

    void PushTri(Vec2 a, Vec2 b, Vec2 c, Vec4 col) {
        solidVerts.push_back({a.x, a.y, 0, 0, col.x, col.y, col.z, col.w});
        solidVerts.push_back({b.x, b.y, 0, 0, col.x, col.y, col.z, col.w});
        solidVerts.push_back({c.x, c.y, 0, 0, col.x, col.y, col.z, col.w});
    }

    void PushCircle(float cx, float cy, float r, Vec4 c, int segs = 28) {
        for (int i = 0; i < segs; ++i) {
            float a0 = (float(i) / segs) * kPi * 2.0f;
            float a1 = (float(i + 1) / segs) * kPi * 2.0f;
            solidVerts.push_back({cx, cy, 0, 0, c.x, c.y, c.z, c.w});
            solidVerts.push_back({cx + std::cos(a0) * r, cy + std::sin(a0) * r, 0, 0, c.x, c.y, c.z, c.w});
            solidVerts.push_back({cx + std::cos(a1) * r, cy + std::sin(a1) * r, 0, 0, c.x, c.y, c.z, c.w});
        }
    }

    void PushRing(float cx, float cy, float rIn, float rOut, Vec4 c, int segs = 28) {
        for (int i = 0; i < segs; ++i) {
            float a0 = (float(i) / segs) * kPi * 2.0f;
            float a1 = (float(i + 1) / segs) * kPi * 2.0f;
            float c0 = std::cos(a0), s0 = std::sin(a0);
            float c1 = std::cos(a1), s1 = std::sin(a1);
            UIVert v[6] = {
                {cx + c0 * rIn,  cy + s0 * rIn,  0, 0, c.x, c.y, c.z, c.w},
                {cx + c0 * rOut, cy + s0 * rOut, 0, 0, c.x, c.y, c.z, c.w},
                {cx + c1 * rOut, cy + s1 * rOut, 0, 0, c.x, c.y, c.z, c.w},
                {cx + c0 * rIn,  cy + s0 * rIn,  0, 0, c.x, c.y, c.z, c.w},
                {cx + c1 * rOut, cy + s1 * rOut, 0, 0, c.x, c.y, c.z, c.w},
                {cx + c1 * rIn,  cy + s1 * rIn,  0, 0, c.x, c.y, c.z, c.w},
            };
            solidVerts.insert(solidVerts.end(), v, v + 6);
        }
    }

    // Crisp 5-point GTA Wanted Star drawn from 5 triangles
    void PushStar(float cx, float cy, float rOut, float rIn, Vec4 col) {
        Vec2 pts[10];
        for (int i = 0; i < 10; ++i) {
            float ang = -kPi * 0.5f + float(i) * (kPi / 5.0f);
            float r = (i % 2 == 0) ? rOut : rIn;
            pts[i] = {cx + std::cos(ang) * r, cy + std::sin(ang) * r};
        }
        for (int i = 0; i < 10; ++i) {
            PushTri({cx, cy}, pts[i], pts[(i + 1) % 10], col);
        }
    }

    float TextWidth(const std::string& s, float pxH) const {
        float w = 0.0f;
        for (unsigned char ch : s) {
            int idx = FindGlyph(ch);
            float adv = (idx >= 0) ? glyphMetrics[idx * 6 + 4] : 0.45f;
            w += adv * pxH;
        }
        return w;
    }

    int FindGlyph(uint32_t cp) const {
        for (size_t i = 0; i < glyphChars.size(); ++i) {
            if (static_cast<unsigned char>(glyphChars[i]) == cp) return int(i);
        }
        return -1;
    }

    void FlushLayer(const GLShader& sh, std::vector<UIVert>& buf, bool useFont) {
        if (buf.empty()) return;
#ifndef HU_HEADLESS_TEST
        sh.SetI1("u_useTex", useFont ? 1 : 0);
        if (useFont && fontTex) {
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, fontTex);
            sh.SetI1("u_tex", 0);
        }
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        size_t need = buf.size() * sizeof(UIVert);
        if (need > vboCapBytes) {
            vboCapBytes = need + 16384;
            glBufferData(GL_ARRAY_BUFFER, vboCapBytes, nullptr, GL_STREAM_DRAW);
        }
        glBufferSubData(GL_ARRAY_BUFFER, 0, need, buf.data());
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(buf.size()));
#else
        (void)sh; (void)useFont;
#endif
        buf.clear();
    }

    void FlushAll(const GLShader& sh) {
        FlushLayer(sh, solidVerts, false);
        FlushLayer(sh, textVerts, true);
    }

    void DrawText(const std::string& text, float x, float y, float pxH, Vec4 col, bool shadow = true) {
        if (shadow) {
            float off = std::max(1.4f, pxH * 0.09f);
            DrawTextRun(text, x + off, y + off, pxH, {0, 0, 0, col.w * 0.90f});
        }
        DrawTextRun(text, x, y, pxH, col);
    }

    void DrawButton(const TouchButtonRect& rc, const std::string& label, Vec4 bg, Vec4 border, Vec4 txtCol,
                    float txtDp = 13.0f, bool highlighted = false) {
        Vec4 fill = highlighted ? Vec4{std::min(1.0f, bg.x + 0.16f), std::min(1.0f, bg.y + 0.16f), std::min(1.0f, bg.z + 0.16f), 0.95f} : bg;
        PushQuad(rc.x0, rc.y0, rc.x1, rc.y1, fill);
        PushOutline(rc.x0, rc.y0, rc.x1, rc.y1, 1.6f * dp, highlighted ? Vec4{1.0f, 0.92f, 0.42f, 1.0f} : border);
        float pxH = txtDp * dp;
        float tw = TextWidth(label, pxH);
        float maxW = rc.Width() - 8.0f * dp;
        if (tw > maxW && tw > 1.0f) {
            pxH *= (maxW / tw);
            tw = maxW;
        }
        float tx = (rc.x0 + rc.x1 - tw) * 0.5f;
        float ty = (rc.y0 + rc.y1 - pxH) * 0.5f;
        DrawText(label, tx, ty, pxH, txtCol);
    }

    // GTA SA Sleek Circular Glass Pad + Ring
    void DrawCirclePad(const TouchButtonRect& rc, Vec4 bg, Vec4 rim, bool active = false, float alphaMul = 1.0f) {
        float cx = rc.Cx(), cy = rc.Cy(), r = rc.Width() * 0.5f;
        Vec4 f = active ? Vec4{std::min(1.0f, bg.x + 0.25f), std::min(1.0f, bg.y + 0.12f), std::min(1.0f, bg.z + 0.12f), bg.w * alphaMul}
                        : Vec4{bg.x, bg.y, bg.z, bg.w * alphaMul};
        PushCircle(cx, cy, r, f, 30);
        Vec4 rr = active ? Vec4{1.0f, 0.86f, 0.30f, 0.95f * alphaMul} : Vec4{rim.x, rim.y, rim.z, rim.w * alphaMul};
        PushRing(cx, cy, r - 1.9f * dp, r, rr, 30);
    }

    // Crisp vector icons matching GTA San Andreas Mobile style
    void DrawWeaponSilhouette(float cx, float cy, float s, WeaponId wid, Vec4 col) {
        if (wid == WeaponId::FISTS) {
            PushQuad(cx - 8*s, cy - 5*s, cx + 8*s, cy + 5*s, col);
            PushQuad(cx - 6*s, cy - 8*s, cx - 3*s, cy - 4*s, col);
            PushQuad(cx - 2*s, cy - 9*s, cx + 1*s, cy - 4*s, col);
            PushQuad(cx + 2*s, cy - 8*s, cx + 5*s, cy - 4*s, col);
            PushQuad(cx - 10*s, cy - 1*s, cx - 6*s, cy + 4*s, col);
        } else if (wid == WeaponId::KNIFE) {
            PushTri({cx - 12*s, cy + 6*s}, {cx + 12*s, cy - 9*s}, {cx + 6*s, cy + 2*s}, col);
            PushQuad(cx - 14*s, cy + 3*s, cx - 6*s, cy + 9*s, {col.x*0.7f, col.y*0.6f, col.z*0.5f, col.w});
        } else if (wid == WeaponId::PISTOL || wid == WeaponId::REVOLVER) {
            PushQuad(cx - 12*s, cy - 6*s, cx + 12*s, cy - 1*s, col);
            PushQuad(cx - 12*s, cy - 1*s, cx - 5*s, cy + 10*s, col);
            if (wid == WeaponId::REVOLVER) PushCircle(cx - 2*s, cy - 1*s, 3.5f*s, col, 10);
        } else if (wid == WeaponId::UZI || wid == WeaponId::SMG) {
            PushQuad(cx - 13*s, cy - 6*s, cx + 13*s, cy, col);
            PushQuad(cx - 2*s, cy, cx + 2*s, cy + 11*s, col); // long magazine
            PushQuad(cx - 12*s, cy, cx - 7*s, cy + 8*s, col);
        } else {
            // Shotgun / Carbine long silhouette
            PushQuad(cx - 18*s, cy - 5*s, cx + 18*s, cy - 1*s, col);
            PushQuad(cx - 18*s, cy - 1*s, cx - 10*s, cy + 5*s, col);
            PushQuad(cx + 1*s, cy - 1*s, cx + 5*s, cy + 7*s, col);
        }
    }

    void DrawCrosshairIcon(float cx, float cy, float r, Vec4 col) {
        PushRing(cx, cy, r * 0.56f, r * 0.72f, col, 20);
        float t = std::max(1.5f, 1.4f * dp);
        PushQuad(cx - r * 0.92f, cy - t * 0.5f, cx - r * 0.35f, cy + t * 0.5f, col);
        PushQuad(cx + r * 0.35f, cy - t * 0.5f, cx + r * 0.92f, cy + t * 0.5f, col);
        PushQuad(cx - t * 0.5f, cy - r * 0.92f, cx + t * 0.5f, cy - r * 0.35f, col);
        PushQuad(cx - t * 0.5f, cy + r * 0.35f, cx + t * 0.5f, cy + r * 0.92f, col);
        PushCircle(cx, cy, 2.0f * dp, col, 8);
    }

    void DrawCarIcon(float cx, float cy, float s, Vec4 col) {
        PushQuad(cx - 10*s, cy - 5*s, cx + 10*s, cy + 1*s, col);
        PushQuad(cx - 13*s, cy, cx + 13*s, cy + 6*s, col);
        PushCircle(cx - 7*s, cy + 7*s, 3.0f*s, {0.1f, 0.1f, 0.12f, col.w}, 10);
        PushCircle(cx + 7*s, cy + 7*s, 3.0f*s, {0.1f, 0.1f, 0.12f, col.w}, 10);
    }

    void DrawRunIcon(float cx, float cy, float s, Vec4 col) {
        PushCircle(cx + 2*s, cy - 8*s, 3.2f*s, col, 10);
        PushQuad(cx - 1*s, cy - 4*s, cx + 3*s, cy + 3*s, col);
        PushTri({cx - 1*s, cy + 2*s}, {cx + 2*s, cy + 2*s}, {cx - 7*s, cy + 10*s}, col);
        PushTri({cx + 1*s, cy + 2*s}, {cx + 4*s, cy + 2*s}, {cx + 8*s, cy + 9*s}, col);
    }

    void DrawJumpIcon(float cx, float cy, float s, Vec4 col) {
        PushTri({cx, cy - 10*s}, {cx - 9*s, cy}, {cx + 9*s, cy}, col);
        PushQuad(cx - 3.5f*s, cy, cx + 3.5f*s, cy + 9*s, col);
    }

    void RenderMainMenu(const GLShader& sh, float t) {
        PushQuad(0, 0, scrW, scrH, {0.03f, 0.04f, 0.06f, 0.45f});
        float lx = 36.0f * dp + safeL;
        float ty = 32.0f * dp + safeT;

        PushQuad(lx, ty, lx + 280.0f * dp, ty + 4.0f * dp, {0.86f, 0.14f, 0.16f, 1.0f});
        DrawText("HANDS UP", lx, ty + 10.0f * dp, 44.0f * dp, {0.98f, 0.96f, 0.92f, 1.0f});
        DrawText("NO ONE IS UNTOUCHABLE  |  SAN VEYRA 2004", lx, ty + 62.0f * dp, 13.5f * dp, {0.96f, 0.78f, 0.25f, 1.0f});
        DrawText("Pablo O'conner & Lil Tatang vs Detective Morrison", lx, ty + 84.0f * dp, 11.5f * dp, {0.86f, 0.89f, 0.94f, 0.95f});

        ComputeMainMenuLayout();
        DrawButton(btnStartNew, "MULAI CERITA (CHAPTER 1-6)", {0.72f, 0.12f, 0.14f, 0.92f}, {0.98f, 0.80f, 0.28f, 1.0f}, {1, 1, 1, 1}, 13.5f);
        DrawButton(btnStartFree, "FREE ROAM SAN VEYRA", {0.10f, 0.15f, 0.24f, 0.90f}, {0.75f, 0.80f, 0.88f, 0.75f}, {1, 1, 1, 1}, 13.5f);

        float pulse = 0.65f + 0.35f * std::sin(t * 2.5f);
        DrawText("6 Chapters | 4 Endings | Wanted 1-6 | San Veyra Open World", lx, scrH - safeB - 20.0f * dp, 10.5f * dp, {0.82f, 0.86f, 0.92f, pulse});
        if (showFps) {
            char fpsBuf[32];
            std::snprintf(fpsBuf, sizeof(fpsBuf), "%.0f FPS", currentFps);
            DrawText(fpsBuf, scrW - safeR - 64.0f * dp, ty, 12.0f * dp, {0.45f, 0.95f, 0.55f, 0.95f});
        }
        FlushAll(sh);
    }

    void RenderHUD(const GLShader& sh, const GameStoryState& story, const EntityManager& ents,
                   const SanVeyraWorld& world, const TouchInputState& touch, float t) {
        const Actor* pl = ents.Player();
        if (!pl) return;

        ComputeControlsLayout(story, pl);

        // 1. GTA SA Corner Radar (Top-Left)
        float lx = 14.0f * dp + safeL;
        float ty = 10.0f * dp + safeT;
        float mSz = 84.0f * dp;
        PushQuad(lx, ty, lx + mSz, ty + mSz, {0.06f, 0.08f, 0.11f, 0.82f});
        PushOutline(lx, ty, lx + mSz, ty + mSz, 2.0f * dp, {0.82f, 0.85f, 0.90f, 0.78f});

        float radarRange = 95.0f;
        auto toRadar = [&](Vec3 wp) -> Vec2 {
            float dx = (wp.x - pl->pos.x) / radarRange;
            float dz = (wp.z - pl->pos.z) / radarRange;
            return { lx + mSz * 0.5f + ClampF(dx, -0.88f, 0.88f) * (mSz * 0.44f),
                     ty + mSz * 0.5f + ClampF(dz, -0.88f, 0.88f) * (mSz * 0.44f) };
        };
        for (const auto& a : ents.actors) {
            if (!a.alive || a.role == ActorRole::PLAYER) continue;
            Vec2 rp = toRadar(a.pos);
            Vec4 dc{0.7f, 0.7f, 0.7f, 0.45f};
            if (a.role == ActorRole::ALLY_TATANG || a.role == ActorRole::ALLY_GANG) dc = {0.22f, 0.88f, 0.36f, 0.95f};
            else if (a.role == ActorRole::RIVAL_GANG) dc = {0.95f, 0.62f, 0.16f, 0.95f};
            else if (a.role == ActorRole::POLICE_PATROL || a.role == ActorRole::POLICE_TACTICAL ||
                     a.role == ActorRole::SWAT || a.role == ActorRole::DETECTIVE_MORRISON) {
                dc = (std::fmod(t * 5.0f, 2.0f) > 1.0f) ? Vec4{0.2f, 0.52f, 1.0f, 1.0f} : Vec4{1.0f, 0.22f, 0.22f, 1.0f};
            }
            PushCircle(rp.x, rp.y, ((a.isMissionTarget || a.role == ActorRole::DETECTIVE_MORRISON) ? 3.2f : 2.0f) * dp, dc, 8);
        }
        if (const MissionDef* m = story.CurrentMission()) {
            Vec2 mp = toRadar(m->targetPos);
            PushQuad(mp.x - 3.6f*dp, mp.y - 3.6f*dp, mp.x + 3.6f*dp, mp.y + 3.6f*dp, {0.98f, 0.84f, 0.14f, 1.0f});
        }
        // Player arrow at radar center
        Vec2 pc{lx + mSz * 0.5f, ty + mSz * 0.5f};
        Vec2 pf{-std::sin(pl->yaw), std::cos(pl->yaw)}; // Wait: -X right matching screen-aligned radar
        Vec2 pr{pf.y, -pf.x};
        PushTri(pc + Vec2{std::sin(pl->yaw), std::cos(pl->yaw)} * (5.2f*dp),
                pc + Vec2{-std::cos(pl->yaw)*3.2f - std::sin(pl->yaw)*2.5f, std::sin(pl->yaw)*3.2f - std::cos(pl->yaw)*2.5f} * dp,
                pc + Vec2{ std::cos(pl->yaw)*3.2f - std::sin(pl->yaw)*2.5f,-std::sin(pl->yaw)*3.2f - std::cos(pl->yaw)*2.5f} * dp,
                {1.0f, 1.0f, 1.0f, 1.0f});
        (void)pr;

        DistrictId d = world.GetDistrict(pl->pos.x, pl->pos.z);
        DrawText(world.DistrictName(d), lx, ty + mSz + 4.0f * dp, 10.5f * dp, {0.96f, 0.90f, 0.65f, 1.0f});

        // Clean circular Menu/Pause (||) and Phone (HP) icons beside Radar
        DrawCirclePad(btnPause, {0.08f, 0.10f, 0.14f, 0.72f}, {0.82f, 0.85f, 0.90f, 0.65f});
        PushQuad(btnPause.Cx() - 4.5f*dp, btnPause.Cy() - 6.0f*dp, btnPause.Cx() - 1.5f*dp, btnPause.Cy() + 6.0f*dp, {1,1,1,0.92f});
        PushQuad(btnPause.Cx() + 1.5f*dp, btnPause.Cy() - 6.0f*dp, btnPause.Cx() + 4.5f*dp, btnPause.Cy() + 6.0f*dp, {1,1,1,0.92f});

        DrawCirclePad(btnPhone, {0.10f, 0.36f, 0.22f, 0.78f}, {0.48f, 0.94f, 0.62f, 0.80f});
        DrawText("HP", btnPhone.Cx() - TextWidth("HP", 11.0f*dp)*0.5f, btnPhone.Cy() - 5.5f*dp, 11.0f*dp, {1,1,1,0.96f});

        // 2. Iconic GTA SA Upper-Right Cluster: Weapon Box + Cash + Health/Armor + 6 Wanted Stars
        PushQuad(btnWeapon.x0, btnWeapon.y0, btnWeapon.x1, btnWeapon.y1, {0.06f, 0.08f, 0.12f, 0.74f});
        PushOutline(btnWeapon.x0, btnWeapon.y0, btnWeapon.x1, btnWeapon.y1, 1.6f * dp, {0.85f, 0.88f, 0.94f, 0.72f});
        const WeaponSpec& ws = kWeapons[int(pl->weapon)];
        DrawWeaponSilhouette(btnWeapon.Cx(), btnWeapon.Cy() - 5.0f * dp, dp * 1.15f, pl->weapon, {0.96f, 0.96f, 0.98f, 0.95f});
        char buf[128];
        if (ws.isMelee) std::snprintf(buf, sizeof(buf), "%s", pl->weapon == WeaponId::FISTS ? "FIST" : "KNIFE");
        else std::snprintf(buf, sizeof(buf), "%d", story.ammo[int(pl->weapon)]);
        DrawText(buf, btnWeapon.Cx() - TextWidth(buf, 11.0f * dp) * 0.5f, btnWeapon.y1 - 16.0f * dp, 11.0f * dp, {0.96f, 0.84f, 0.36f, 1.0f});

        // GTA Cash + Health Bar + Armor Bar + 5-Point Stars cleanly floating to the left of Weapon Box
        float rx1 = btnWeapon.x0 - 12.0f * dp;
        float rx0 = rx1 - 134.0f * dp;
        std::snprintf(buf, sizeof(buf), "$%07d", story.cash);
        float cw = TextWidth(buf, 16.5f * dp);
        DrawText(buf, rx1 - cw, ty - 1.0f * dp, 16.5f * dp, {0.24f, 0.86f, 0.38f, 1.0f});

        float hpRatio = ClampF(pl->hp / pl->maxHp, 0.0f, 1.0f);
        float armRatio = ClampF(pl->armor / 100.0f, 0.0f, 1.0f);
        PushQuad(rx0 - 1.5f*dp, ty + 20.0f*dp, rx1 + 1.5f*dp, ty + 30.5f*dp, {0.0f, 0.0f, 0.0f, 0.85f});
        PushQuad(rx0, ty + 21.5f*dp, rx1, ty + 29.0f*dp, {0.35f, 0.08f, 0.08f, 0.85f});
        PushQuad(rx0, ty + 21.5f*dp, rx0 + (rx1 - rx0) * hpRatio, ty + 29.0f*dp, {0.82f, 0.16f, 0.18f, 1.0f});

        if (pl->armor > 0.5f) {
            PushQuad(rx0 - 1.5f*dp, ty + 33.0f*dp, rx1 + 1.5f*dp, ty + 41.0f*dp, {0.0f, 0.0f, 0.0f, 0.85f});
            PushQuad(rx0, ty + 34.5f*dp, rx1, ty + 39.5f*dp, {0.20f, 0.22f, 0.26f, 0.80f});
            PushQuad(rx0, ty + 34.5f*dp, rx0 + (rx1 - rx0) * armRatio, ty + 39.5f*dp, {0.86f, 0.90f, 0.96f, 0.95f});
        }

        // 6 Wanted Stars (real 5-point stars!)
        for (int s = 0; s < 6; ++s) {
            float sx = rx1 - 9.0f * dp - (5 - s) * 22.0f * dp;
            float sy = ty + 54.0f * dp;
            bool lit = s < story.wantedStars;
            bool flashBlue = lit && (std::fmod(t * 5.0f, 2.0f) > 1.0f);
            Vec4 sc = lit ? (flashBlue ? Vec4{0.96f, 0.84f, 0.28f, 1.0f} : Vec4{0.98f, 0.92f, 0.55f, 1.0f})
                          : Vec4{0.08f, 0.08f, 0.10f, 0.42f};
            PushStar(sx, sy, 9.2f * dp, 4.0f * dp, {0, 0, 0, lit ? 0.88f : 0.25f});
            PushStar(sx, sy, 7.6f * dp, 3.2f * dp, sc);
        }

        if (showFps) {
            std::snprintf(buf, sizeof(buf), "%.0f FPS", currentFps);
            DrawText(buf, btnWeapon.x1 - TextWidth(buf, 10.5f * dp), btnWeapon.y1 + 5.0f * dp, 10.5f * dp, {0.48f, 0.96f, 0.56f, 0.90f});
        }

        // Subtle Center Mission Objective (compact text only, zero bulky banner)
        float midL = lx + mSz + 52.0f * dp;
        float midR = rx0 - 12.0f * dp;
        if (const MissionDef* m = story.CurrentMission()) {
            if (!story.allMissionsFinished && midR - midL > 120.0f * dp) {
                float cx = (midL + midR) * 0.5f;
                std::string obj = story.missionActive
                    ? (std::string(m->title) + " (" + std::to_string(story.missionKills) + "/" + std::to_string(m->targetKills) + ")")
                    : (std::string("MISI: ") + m->title + " [HP]");
                float oh = 11.0f * dp;
                float ow = TextWidth(obj, oh);
                float maxW = midR - midL;
                if (ow > maxW && ow > 1.0f) { oh *= (maxW / ow); ow = maxW; }
                DrawText(obj, cx - ow * 0.5f, ty + 2.0f * dp, oh, {0.98f, 0.86f, 0.36f, 0.96f});
            }
        }
        if (!story.radioFeed.empty() && story.wantedStars >= 1 && midR - midL > 140.0f * dp) {
            const auto& rm = story.radioFeed.back();
            float cx = (midL + midR) * 0.5f;
            float rh2 = 9.5f * dp;
            float rw2 = TextWidth(rm.text, rh2);
            if (rw2 > midR - midL && rw2 > 1.0f) { rh2 *= ((midR - midL) / rw2); rw2 = midR - midL; }
            DrawText(rm.text, cx - rw2 * 0.5f, ty + 18.0f * dp, rh2, {0.62f, 0.88f, 1.0f, 0.92f});
        }

        // 3. Cutscene Overlay
        if (story.inCutscene && story.cutsceneCursor < story.cutsceneLines.size()) {
            const auto& dl = story.cutsceneLines[story.cutsceneCursor];
            float bx0 = safeL + 24.0f * dp, bx1 = scrW - safeR - 24.0f * dp;
            float by0 = scrH - safeB - 118.0f * dp, by1 = scrH - safeB - 14.0f * dp;
            PushQuad(bx0, by0, bx1, by1, {0.04f, 0.04f, 0.07f, 0.90f});
            PushOutline(bx0, by0, bx1, by1, 1.8f * dp, {0.96f, 0.78f, 0.26f, 0.95f});
            DrawText(dl.speaker, bx0 + 16.0f * dp, by0 + 12.0f * dp, 15.5f * dp, {0.98f, 0.80f, 0.28f, 1.0f});
            DrawText(dl.text, bx0 + 16.0f * dp, by0 + 36.0f * dp, 13.0f * dp, {0.96f, 0.96f, 0.98f, 1.0f});
            btnCutsceneNext = {bx1 - 134.0f * dp, by1 - 42.0f * dp, bx1 - 12.0f * dp, by1 - 8.0f * dp};
            btnCutsceneSkip = {bx1 - 222.0f * dp, by1 - 42.0f * dp, bx1 - 142.0f * dp, by1 - 8.0f * dp};
            DrawButton(btnCutsceneSkip, "SKIP", {0.20f, 0.22f, 0.28f, 0.92f}, {0.7f, 0.75f, 0.82f, 0.8f}, {1, 1, 1, 1}, 12.0f);
            DrawButton(btnCutsceneNext, "LANJUT >>", {0.74f, 0.14f, 0.16f, 0.96f}, {0.98f, 0.82f, 0.30f, 1.0f}, {1, 1, 1, 1}, 12.5f);
            FlushAll(sh);
            return;
        }

        // 4. Final Chapter 6 Ending Choice Overlay
        if (story.awaitingFinalChoice) {
            float cx = scrW * 0.5f, cy = scrH * 0.5f;
            float mw = std::min(500.0f * dp, scrW * 0.84f);
            float mh = std::min(300.0f * dp, scrH * 0.82f);
            PushQuad(cx - mw * 0.5f, cy - mh * 0.5f, cx + mw * 0.5f, cy + mh * 0.5f, {0.04f, 0.04f, 0.07f, 0.95f});
            PushOutline(cx - mw * 0.5f, cy - mh * 0.5f, cx + mw * 0.5f, cy + mh * 0.5f, 2.0f * dp, {0.96f, 0.26f, 0.26f, 1.0f});
            const char* hdr = "CHAPTER 6 - HANDS UP: PILIH TAKDIRMU";
            DrawText(hdr, cx - TextWidth(hdr, 14.5f * dp) * 0.5f, cy - mh * 0.5f + 14.0f * dp, 14.5f * dp, {0.98f, 0.82f, 0.28f, 1.0f});
            const char* labels[4] = {
                "THE KING: Rebut tahta kriminal San Veyra sendirian",
                "BROTHERS: Tinggalkan kejahatan bersama Lil Tatang",
                "BEHIND BARS: Angkat tangan & menyerah ke Morrison",
                "NO MERCY: Bakar kota tanpa belas kasihan"
            };
            Vec4 cols[4] = {
                {0.68f, 0.45f, 0.10f, 0.94f},
                {0.14f, 0.52f, 0.30f, 0.94f},
                {0.16f, 0.38f, 0.72f, 0.94f},
                {0.72f, 0.12f, 0.14f, 0.94f},
            };
            float rowY = cy - mh * 0.5f + 50.0f * dp;
            float rowH = (mh - 64.0f * dp) / 4.0f;
            for (int i = 0; i < 4; ++i) {
                btnEndingChoice[i] = {cx - mw * 0.44f, rowY + i * rowH, cx + mw * 0.44f, rowY + (i + 1) * rowH - 8.0f * dp};
                DrawButton(btnEndingChoice[i], labels[i], cols[i], {1, 1, 1, 0.65f}, {1, 1, 1, 1}, 12.0f);
            }
            FlushAll(sh);
            return;
        }

        if (story.activeEnding != EndingId::NONE) {
            float cx = scrW * 0.5f;
            const char* etitle = "ENDING";
            if (story.activeEnding == EndingId::THE_KING) etitle = "ENDING: THE KING - PENGUASA SAN VEYRA";
            else if (story.activeEnding == EndingId::BROTHERS) etitle = "ENDING: BROTHERS - KELUAR BERSAMA";
            else if (story.activeEnding == EndingId::BEHIND_BARS) etitle = "ENDING: BEHIND BARS - HANDS UP!";
            else if (story.activeEnding == EndingId::NO_MERCY) etitle = "ENDING: NO MERCY - KOTA KEBAKARAN";
            DrawText(etitle, cx - TextWidth(etitle, 13.0f * dp) * 0.5f, ty + 38.0f * dp, 13.0f * dp, {0.98f, 0.82f, 0.25f, 1.0f});
        }

        if (showPhoneMenu) {
            RenderPhoneMenu(story, world, pl);
            FlushAll(sh);
            return;
        }

        // 5. GTA San Andreas Lock-On Health Ring OR Center Aim Crosshair
        bool inCar = (pl->vehicleIdx >= 0);
        if (!inCar) {
            if (hasLockRing && (touch.aimHeld || touch.fireHeld)) {
                Vec4 ringCol = (lockHpRatio > 0.6f) ? Vec4{0.22f, 0.88f, 0.34f, 0.94f}
                             : (lockHpRatio > 0.3f ? Vec4{0.96f, 0.72f, 0.14f, 0.95f} : Vec4{0.95f, 0.18f, 0.18f, 0.98f});
                float rIn = std::max(14.0f * dp, lockRingRad - 3.2f * dp);
                float rOut = rIn + 3.2f * dp;
                PushRing(lockScreenPos.x, lockScreenPos.y, rIn, rOut, ringCol, 24);
                PushCircle(lockScreenPos.x, lockScreenPos.y, 2.2f * dp, ringCol, 8);
            } else if (touch.aimHeld || !ws.isMelee) {
                float ax = scrW * 0.5f;
                float ay = scrH * 0.44f;
                float arm = (touch.aimHeld ? 8.5f : 6.0f) * dp;
                float gap = 3.0f * dp;
                float th = 1.5f * dp;
                Vec4 cc = aimTargetLocked ? Vec4{0.96f, 0.24f, 0.24f, 0.95f}
                        : (touch.aimHeld ? Vec4{1.0f, 1.0f, 1.0f, 0.90f} : Vec4{1.0f, 1.0f, 1.0f, 0.48f});
                PushQuad(ax - arm, ay - th * 0.5f, ax - gap, ay + th * 0.5f, cc);
                PushQuad(ax + gap, ay - th * 0.5f, ax + arm, ay + th * 0.5f, cc);
                PushQuad(ax - th * 0.5f, ay - arm, ax + th * 0.5f, ay - gap, cc);
                PushQuad(ax - th * 0.5f, ay + gap, ax + th * 0.5f, ay + arm, cc);
                PushCircle(ax, ay, 1.4f * dp, cc, 8);
            }
        }

        // 6. GTA SA Left Virtual Joystick (Crisp Translucent Ring + Directional Arrows when Driving)
        Vec2 padC = touch.moveActive ? touch.moveOrigin : padDefaultCenter;
        PushCircle(padC.x, padC.y, padRadius, {0.06f, 0.08f, 0.11f, touch.moveActive ? 0.46f : 0.28f}, 30);
        PushRing(padC.x, padC.y, padRadius - 1.8f * dp, padRadius, touch.moveActive ? Vec4{1.0f, 1.0f, 1.0f, 0.72f} : Vec4{1.0f, 1.0f, 1.0f, 0.36f}, 30);
        if (inCar) {
            // Subtle GTA driving arrows (< >) inside steering ring
            PushTri({padC.x - 36*dp, padC.y}, {padC.x - 24*dp, padC.y - 8*dp}, {padC.x - 24*dp, padC.y + 8*dp}, {1,1,1,0.55f});
            PushTri({padC.x + 36*dp, padC.y}, {padC.x + 24*dp, padC.y - 8*dp}, {padC.x + 24*dp, padC.y + 8*dp}, {1,1,1,0.55f});
        }
        Vec2 knob = touch.moveActive ? (padC + touch.moveAxis * padDragRadius) : padC;
        PushCircle(knob.x, knob.y, 20.0f * dp, {0.10f, 0.12f, 0.16f, 0.72f}, 20);
        PushRing(knob.x, knob.y, 18.0f * dp, 20.0f * dp, {1.0f, 1.0f, 1.0f, 0.85f}, 20);

        // 7. GTA San Andreas Mobile Right Action Cluster
        if (inCar) {
            bool isCopCar = ents.vehicles[pl->vehicleIdx].isPolice;
            bool sirenOn = ents.vehicles[pl->vehicleIdx].sirenOn;

            // Sleek Pedals (GAS + BRAKE)
            auto drawPedal = [&](const TouchButtonRect& rc, Vec4 accent, const char* lbl, bool down) {
                Vec4 bg = down ? Vec4{accent.x*0.35f, accent.y*0.35f, accent.z*0.35f, 0.88f} : Vec4{0.06f, 0.08f, 0.11f, 0.68f};
                PushQuad(rc.x0, rc.y0, rc.x1, rc.y1, bg);
                PushOutline(rc.x0, rc.y0, rc.x1, rc.y1, 1.8f * dp, down ? Vec4{1,1,1,0.95f} : accent);
                for (int k = 0; k < 3; ++k) {
                    float py = rc.y0 + (12.0f + k * 14.0f) * dp;
                    if (py + 5.0f * dp < rc.y1 - 16.0f * dp) {
                        PushQuad(rc.x0 + 9.0f * dp, py, rc.x1 - 9.0f * dp, py + 4.0f * dp, accent);
                    }
                }
                DrawText(lbl, rc.Cx() - TextWidth(lbl, 10.5f * dp) * 0.5f, rc.y1 - 16.0f * dp, 10.5f * dp, {1,1,1,0.92f});
            };
            drawPedal(btnFire, {0.26f, 0.88f, 0.42f, 0.90f}, "GAS", touch.fireHeld);
            drawPedal(btnJump, {0.92f, 0.28f, 0.26f, 0.90f}, "REM", touch.brakeHeld);

            DrawCirclePad(btnEnterCar, {0.10f, 0.14f, 0.20f, 0.72f}, {0.48f, 0.80f, 1.0f, 0.88f});
            DrawCarIcon(btnEnterCar.Cx(), btnEnterCar.Cy() - 2*dp, dp * 0.95f, {1,1,1,0.95f});

            if (isCopCar) {
                DrawCirclePad(btnSprint, {0.12f, 0.18f, 0.34f, 0.75f}, {0.95f, 0.32f, 0.32f, 0.90f}, sirenOn);
                DrawText("SIR", btnSprint.Cx() - TextWidth("SIR", 10.5f*dp)*0.5f, btnSprint.Cy() - 5.5f*dp, 10.5f*dp, {1,1,1,0.95f});
            }
        } else {
            // Circular GTA SA Action Icons
            DrawCirclePad(btnFire, {0.10f, 0.10f, 0.14f, 0.64f},
                          touch.fireHeld ? Vec4{1.0f, 0.30f, 0.26f, 0.95f} : Vec4{0.92f, 0.94f, 0.96f, 0.58f}, touch.fireHeld);
            if (ws.isMelee) DrawWeaponSilhouette(btnFire.Cx(), btnFire.Cy(), dp * 1.45f, pl->weapon, {1,1,1,0.95f});
            else DrawCrosshairIcon(btnFire.Cx(), btnFire.Cy(), 21.0f * dp, touch.fireHeld ? Vec4{1.0f, 0.88f, 0.35f, 1.0f} : Vec4{1, 1, 1, 0.92f});

            // Dedicated GTA SA Lock-On AIM Circle!
            DrawCirclePad(btnAim, {0.08f, 0.10f, 0.14f, 0.62f},
                          touch.aimHeld ? Vec4{1.0f, 0.82f, 0.22f, 0.98f} : Vec4{0.90f, 0.92f, 0.96f, 0.55f}, touch.aimHeld);
            DrawCrosshairIcon(btnAim.Cx(), btnAim.Cy() - 2*dp, 14.0f * dp, touch.aimHeld ? Vec4{1.0f, 0.32f, 0.28f, 1.0f} : Vec4{0.96f, 0.96f, 0.98f, 0.90f});
            DrawText("AIM", btnAim.Cx() - TextWidth("AIM", 8.5f*dp)*0.5f, btnAim.Cy() + 11.0f*dp, 8.5f*dp, {1,1,1,0.88f});

            // RUN / SPRINT Circle
            DrawCirclePad(btnSprint, {0.08f, 0.10f, 0.14f, 0.60f},
                          touch.sprintHeld ? Vec4{0.98f, 0.78f, 0.24f, 0.95f} : Vec4{0.90f, 0.92f, 0.96f, 0.50f}, touch.sprintHeld);
            DrawRunIcon(btnSprint.Cx(), btnSprint.Cy(), dp * 1.1f, touch.sprintHeld ? Vec4{1.0f, 0.86f, 0.32f, 1.0f} : Vec4{1,1,1,0.92f});

            // JUMP Circle
            DrawCirclePad(btnJump, {0.08f, 0.10f, 0.14f, 0.60f}, {0.90f, 0.92f, 0.96f, 0.50f});
            DrawJumpIcon(btnJump.Cx(), btnJump.Cy(), dp * 1.1f, {1,1,1,0.92f});

            // Contextual CAR Circle (subtle when away, bright cyan when near a vehicle like GTA SA!)
            float carAlpha = nearCarPrompt ? 1.0f : 0.34f;
            DrawCirclePad(btnEnterCar, {0.08f, 0.12f, 0.18f, 0.68f},
                          nearCarPrompt ? Vec4{0.35f, 0.95f, 0.78f, 0.96f} : Vec4{0.85f, 0.90f, 0.96f, 0.45f},
                          false, carAlpha);
            DrawCarIcon(btnEnterCar.Cx(), btnEnterCar.Cy(), dp * 1.0f, {1, 1, 1, 0.92f * carAlpha});
        }

        if (btnHandsUp.Valid()) {
            Vec4 hCol = story.arrestPromptActive ? Vec4{0.86f, 0.18f, 0.16f, 0.92f} : Vec4{0.14f, 0.16f, 0.22f, 0.76f};
            DrawButton(btnHandsUp, "HANDS UP (MENYERAH)", hCol, {0.98f, 0.82f, 0.28f, 0.95f}, {1, 1, 1, 1}, 11.5f, story.arrestPromptActive);
        }

        if (toastTimer > 0.0f && !toastMsg.empty()) {
            float th2 = 13.0f * dp;
            float tw = TextWidth(toastMsg, th2);
            float tx = (scrW - tw) * 0.5f;
            float ty2 = scrH * 0.82f - safeB;
            PushQuad(tx - 12.0f * dp, ty2 - 5.0f * dp, tx + tw + 12.0f * dp, ty2 + th2 + 6.0f * dp, {0.04f, 0.05f, 0.08f, 0.84f});
            DrawText(toastMsg, tx, ty2, th2, {0.98f, 0.88f, 0.34f, 1.0f});
        }
        FlushAll(sh);
    }

private:
    void RenderPhoneMenu(const GameStoryState& story, const SanVeyraWorld& world, const Actor* pl) {
        float px0 = safeL + scrW * 0.08f, px1 = scrW - safeR - scrW * 0.08f;
        float py0 = safeT + 14.0f * dp, py1 = scrH - safeB - 14.0f * dp;
        PushQuad(px0, py0, px1, py1, {0.05f, 0.06f, 0.10f, 0.96f});
        PushOutline(px0, py0, px1, py1, 2.0f * dp, {0.95f, 0.78f, 0.26f, 1.0f});
        DrawText("LOS O'CONNERS NETWORK  |  SAN VEYRA 2004", px0 + 16.0f * dp, py0 + 12.0f * dp, 14.5f * dp, {0.98f, 0.82f, 0.28f, 1.0f});

        btnCloseMenu = {px1 - 88.0f * dp, py0 + 8.0f * dp, px1 - 10.0f * dp, py0 + 40.0f * dp};
        DrawButton(btnCloseMenu, "TUTUP X", {0.74f, 0.14f, 0.16f, 0.96f}, {1, 1, 1, 0.65f}, {1, 1, 1, 1}, 12.5f);

        const char* tabs[4] = {"MISI", "PROPERTI", "POLISI/SUAP", "GRAFIK/OPT"};
        float tabW = (px1 - px0 - 28.0f * dp) / 4.0f;
        for (int i = 0; i < 4; ++i) {
            btnPhoneTab[i] = {px0 + 14.0f * dp + i * tabW, py0 + 46.0f * dp, px0 + 8.0f * dp + (i + 1) * tabW, py0 + 80.0f * dp};
            Vec4 tc = (phoneTab == i) ? Vec4{0.78f, 0.16f, 0.18f, 0.96f} : Vec4{0.12f, 0.15f, 0.22f, 0.92f};
            DrawButton(btnPhoneTab[i], tabs[i], tc, {0.94f, 0.76f, 0.26f, 0.88f}, {1, 1, 1, 1}, 12.5f, phoneTab == i);
        }

        for (int i = 0; i < 8; ++i) btnPhoneAction[i] = {};

        float cy = py0 + 92.0f * dp;
        if (phoneTab == 0) {
            if (const MissionDef* m = story.CurrentMission()) {
                DrawText(m->chapterTitle, px0 + 18.0f * dp, cy, 15.0f * dp, {0.98f, 0.80f, 0.26f, 1.0f});
                DrawText(std::string("Misi: ") + m->title, px0 + 18.0f * dp, cy + 24.0f * dp, 14.0f * dp, {1, 1, 1, 1});
                DrawText(m->objectiveText, px0 + 18.0f * dp, cy + 48.0f * dp, 12.0f * dp, {0.84f, 0.88f, 0.94f, 1.0f});
                btnPhoneAction[0] = {px0 + 18.0f * dp, cy + 78.0f * dp, px0 + 250.0f * dp, cy + 120.0f * dp};
                DrawButton(btnPhoneAction[0], story.missionActive ? "ULANGI BRIEFING" : "MULAI MISI SEKARANG",
                           {0.16f, 0.56f, 0.28f, 0.96f}, {0.5f, 1.0f, 0.65f, 1.0f}, {1, 1, 1, 1}, 13.0f);
            }
            char st[160];
            std::snprintf(st, sizeof(st), "Loyalitas Tatang: %d%%  |  Korupsi: %d%%  |  Geng: %d",
                          story.tatangBond, story.corruption, story.gangRecruits);
            DrawText(st, px0 + 18.0f * dp, cy + 138.0f * dp, 12.5f * dp, {0.72f, 0.94f, 0.80f, 1.0f});
        } else if (phoneTab == 1) {
            float listH = std::max(150.0f * dp, py1 - cy - 54.0f * dp);
            float rowH = listH / 6.0f;
            for (size_t i = 0; i < std::min<size_t>(6, world.properties.size()); ++i) {
                const auto& pr = world.properties[i];
                float ry = cy + i * rowH;
                std::string stTag = pr.owned
                    ? (pr.isHideout ? ("Tier " + std::to_string(pr.tier)) : std::string("DIMILIKI"))
                    : ("$" + std::to_string(pr.price));
                char line[160];
                std::snprintf(line, sizeof(line), "%s (%s | +$%d/mnt)", pr.name.c_str(), stTag.c_str(), pr.incomePerMin);
                DrawText(line, px0 + 16.0f * dp, ry + 6.0f * dp, 11.5f * dp, pr.owned ? Vec4{0.4f, 0.95f, 0.55f, 1.0f} : Vec4{0.92f, 0.92f, 0.95f, 1.0f});
                btnPhoneAction[i] = {px1 - 160.0f * dp, ry + 1.0f * dp, px1 - 16.0f * dp, ry + rowH - 5.0f * dp};
                DrawButton(btnPhoneAction[i], pr.owned ? (pr.isHideout ? "UPGRADE ($1200)" : "MILIKMU") : "BELI",
                           pr.owned ? Vec4{0.18f, 0.28f, 0.42f, 0.92f} : Vec4{0.72f, 0.50f, 0.12f, 0.94f},
                           {0.98f, 0.82f, 0.28f, 0.85f}, {1, 1, 1, 1}, 11.5f);
            }
            btnPhoneAction[6] = {px0 + 16.0f * dp, py1 - 44.0f * dp, px0 + 270.0f * dp, py1 - 8.0f * dp};
            DrawButton(btnPhoneAction[6], "REKRUT HOMIE LOS O'CONNERS ($500)",
                       {0.68f, 0.16f, 0.18f, 0.96f}, {0.98f, 0.82f, 0.28f, 1.0f}, {1, 1, 1, 1}, 12.0f);
        } else if (phoneTab == 2) {
            char pbuf[160];
            std::snprintf(pbuf, sizeof(pbuf), "Wanted Level: %d Bintang  |  Bukti Morrison: %.0f%%", story.wantedStars, story.evidenceMeter);
            DrawText(pbuf, px0 + 18.0f * dp, cy, 14.0f * dp, {0.98f, 0.48f, 0.48f, 1.0f});
            DrawText("Suap oknum polisi Wallace untuk menghapus buronan & radio.", px0 + 18.0f * dp, cy + 24.0f * dp, 12.0f * dp, {0.82f, 0.86f, 0.94f, 1.0f});
            int bCost = 400 + story.wantedStars * 350;
            btnPhoneAction[0] = {px0 + 18.0f * dp, cy + 56.0f * dp, px0 + 290.0f * dp, cy + 98.0f * dp};
            DrawButton(btnPhoneAction[0], "SUAP POLISI ($" + std::to_string(bCost) + ")",
                       {0.18f, 0.34f, 0.65f, 0.95f}, {0.5f, 0.82f, 1.0f, 1.0f}, {1, 1, 1, 1}, 13.0f);
            btnPhoneAction[1] = {px0 + 18.0f * dp, cy + 110.0f * dp, px0 + 290.0f * dp, cy + 152.0f * dp};
            DrawButton(btnPhoneAction[1], "KEVLAR ARMOR + AMMO ($600)",
                       {0.18f, 0.48f, 0.28f, 0.95f}, {0.5f, 1.0f, 0.65f, 1.0f}, {1, 1, 1, 1}, 13.0f);
        } else if (phoneTab == 3) {
            float colW = (px1 - px0 - 50.0f * dp) * 0.5f;
            btnPhoneAction[0] = {px0 + 18.0f * dp, cy + 6.0f * dp, px0 + 18.0f * dp + colW, cy + 48.0f * dp};
            DrawButton(btnPhoneAction[0], graphicsQuality ? "GRAFIK: HIGH PBR (TAJAM)" : "GRAFIK: SMOOTH 60 FPS",
                       {0.18f, 0.26f, 0.38f, 0.95f}, {0.95f, 0.78f, 0.28f, 1.0f}, {1, 1, 1, 1}, 12.5f);
            const char* sensLbl = (camSensIdx == 0) ? "KAMERA: RENDAH" : (camSensIdx == 2 ? "KAMERA: CEPAT" : "KAMERA: SEDANG");
            btnPhoneAction[1] = {px0 + 30.0f * dp + colW, cy + 6.0f * dp, px1 - 18.0f * dp, cy + 48.0f * dp};
            DrawButton(btnPhoneAction[1], sensLbl, {0.16f, 0.28f, 0.42f, 0.95f}, {0.48f, 0.78f, 1.0f, 1.0f}, {1, 1, 1, 1}, 12.5f);

            btnPhoneAction[2] = {px0 + 18.0f * dp, cy + 60.0f * dp, px0 + 18.0f * dp + colW, cy + 102.0f * dp};
            DrawButton(btnPhoneAction[2], "WAKTU: GOLDEN SUNSET 2004", {0.58f, 0.32f, 0.14f, 0.95f}, {0.98f, 0.76f, 0.30f, 1.0f}, {1, 1, 1, 1}, 12.0f);
            btnPhoneAction[3] = {px0 + 30.0f * dp + colW, cy + 60.0f * dp, px1 - 18.0f * dp, cy + 102.0f * dp};
            DrawButton(btnPhoneAction[3], "WAKTU: MIDNIGHT NEON PURSUIT", {0.10f, 0.14f, 0.34f, 0.95f}, {0.42f, 0.66f, 1.0f, 1.0f}, {1, 1, 1, 1}, 12.0f);

            btnPhoneAction[4] = {px0 + 18.0f * dp, cy + 114.0f * dp, px0 + 18.0f * dp + colW, cy + 156.0f * dp};
            DrawButton(btnPhoneAction[4], showFps ? "FPS METER: ON" : "FPS METER: OFF", {0.14f, 0.36f, 0.24f, 0.95f}, {0.48f, 0.94f, 0.60f, 1.0f}, {1, 1, 1, 1}, 12.5f);
            btnPhoneAction[5] = {px0 + 30.0f * dp + colW, cy + 114.0f * dp, px1 - 18.0f * dp, cy + 156.0f * dp};
            DrawButton(btnPhoneAction[5], "KEMBALI KE MAIN MENU", {0.66f, 0.14f, 0.16f, 0.95f}, {1, 1, 1, 0.6f}, {1, 1, 1, 1}, 12.5f);
        }
        (void)pl;
    }

    void DrawTextRun(const std::string& text, float x, float y, float pxH, Vec4 col) {
        float cx = x;
        for (unsigned char ch : text) {
            int idx = FindGlyph(ch);
            if (idx < 0 || idx >= 128) { cx += pxH * 0.42f; continue; }
            float u0 = glyphMetrics[idx * 6 + 0];
            float v0 = glyphMetrics[idx * 6 + 1];
            float u1 = glyphMetrics[idx * 6 + 2];
            float v1 = glyphMetrics[idx * 6 + 3];
            float adv = glyphMetrics[idx * 6 + 4] * pxH;
            float aspect = glyphMetrics[idx * 6 + 5];
            float gw = pxH * aspect;
            if (ch != ' ') {
                PushQuad(cx, y, cx + gw, y + pxH, col, u0, v0, u1, v1, true);
            }
            cx += adv;
        }
    }
};

} // namespace hu
