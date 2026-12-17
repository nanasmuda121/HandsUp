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
};

struct TouchInputState {
    bool moveActive = false;
    int movePtr = -1;
    Vec2 moveOrigin{}, moveCur{}, moveAxis{};

    bool lookActive = false;
    int lookPtr = -1;
    Vec2 lookLast{}, lookDelta{};

    // Multi-touch tracked weapon/gas & brake/jump pointers (enables drag-to-aim while firing!)
    int firePtr = -1;
    int brakePtr = -1;
    Vec2 fireLast{};

    bool fireHeld = false;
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

    // Separate solid and font batches -> entire HUD draws in just 2 GL draw calls!
    std::vector<UIVert> solidVerts;
    std::vector<UIVert> textVerts;

    float scrW = 1280.0f, scrH = 720.0f;
    float rawDensity = 2.0f;
    float dp = 2.0f;
    float safeL = 0, safeT = 0, safeR = 0, safeB = 0;

    // Ergonomic virtual analog metrics (shared between renderer & touch handler!)
    Vec2 padDefaultCenter{180.0f, 540.0f};
    float padRadius = 116.0f;
    float padDragRadius = 104.0f;

    bool showPhoneMenu = false;
    int phoneTab = 0; // 0=Misi/Empire, 1=Properti, 2=Polisi/Suap, 3=Grafik/Kontrol
    bool showPauseMenu = false;
    bool inMainMenu = true;
    int graphicsQuality = 0; // 0=Smooth 60FPS (0.68x 3D + 1-tap shadow), 1=High PBR (0.88x + 4-tap PCF)
    int camSensIdx = 1;      // 0=Rendah, 1=Sedang, 2=Cepat
    bool showFps = true;
    float currentFps = 60.0f;
    float timeOfDay = 17.6f; // 2004 Golden Sunset default
    bool nearCarPrompt = false;
    bool aimTargetLocked = false;

    std::string toastMsg;
    float toastTimer = 0.0f;

    // Interactive HUD rects computed cleanly in dp
    TouchButtonRect btnFire{}, btnEnterCar{}, btnHandsUp{}, btnJump{}, btnWeapon{}, btnPhone{}, btnSprint{}, btnPause{};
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
        // Clamp virtual canvas height in landscape to ~340..420dp and width >= 640dp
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

    void ShowToast(const std::string& m, float dur = 3.0f) {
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
        padRadius = 56.0f * dp;
        padDragRadius = 50.0f * dp;
        padDefaultCenter = {safeL + 84.0f * dp, scrH - safeB - 80.0f * dp};
    }

    // Pure geometry layout computation (callable without GL for tests & hit sync)
    void ComputeControlsLayout(const GameStoryState& story, const Actor* pl) {
        float lx = 14.0f * dp + safeL;
        float ty = 10.0f * dp + safeT;
        float mSz = 96.0f * dp;

        btnPhone = {lx, ty + mSz + 36.0f * dp, lx + 120.0f * dp, ty + mSz + 74.0f * dp};

        float rx = scrW - 196.0f * dp - safeR;
        btnPause = {rx + 124.0f * dp, ty + 88.0f * dp, rx + 186.0f * dp, ty + 124.0f * dp};
        btnWeapon = {rx - 4.0f * dp, ty + 88.0f * dp, rx + 118.0f * dp, ty + 124.0f * dp};

        bool inCar = (pl && pl->vehicleIdx >= 0);
        float rEdge = scrW - 18.0f * dp - safeR;
        float bEdge = scrH - 18.0f * dp - safeB;

        if (inCar) {
            // Driving Pedals Layout (Big Green GAS, Wide Red REM/MUNDUR, Prominent KELUAR)
            btnFire = {rEdge - 92.0f * dp, bEdge - 86.0f * dp, rEdge, bEdge};
            btnJump = {rEdge - 186.0f * dp, bEdge - 78.0f * dp, rEdge - 102.0f * dp, bEdge};
            btnEnterCar = {rEdge - 92.0f * dp, bEdge - 148.0f * dp, rEdge, bEdge - 98.0f * dp};
            btnSprint = {rEdge - 186.0f * dp, bEdge - 140.0f * dp, rEdge - 102.0f * dp, bEdge - 90.0f * dp};
        } else {
            // Ergonomic TPS Thumb Arc (Big TEMBAK, flanked cleanly by LARI, LOMPAT & NAIK MOBIL)
            btnFire = {rEdge - 88.0f * dp, bEdge - 88.0f * dp, rEdge, bEdge};
            btnSprint = {rEdge - 166.0f * dp, bEdge - 66.0f * dp, rEdge - 98.0f * dp, bEdge - 6.0f * dp};
            btnJump = {rEdge - 80.0f * dp, bEdge - 160.0f * dp, rEdge - 6.0f * dp, bEdge - 100.0f * dp};
            btnEnterCar = {rEdge - 184.0f * dp, bEdge - 134.0f * dp, rEdge - 96.0f * dp, bEdge - 80.0f * dp};
        }

        if (story.arrestPromptActive || (!inCar && story.wantedStars >= 1)) {
            float hw = 148.0f * dp;
            float cx = scrW * 0.5f;
            btnHandsUp = {cx - hw * 0.5f, bEdge - 58.0f * dp, cx + hw * 0.5f, bEdge - 18.0f * dp};
        } else {
            btnHandsUp = {};
        }
    }

    void ComputeMainMenuLayout() {
        float lx = 36.0f * dp + safeL;
        float btm = scrH - safeB;
        float bw = std::min(290.0f * dp, scrW * 0.48f);
        btnStartNew = {lx, btm - 146.0f * dp, lx + bw, btm - 94.0f * dp};
        btnStartFree = {lx, btm - 84.0f * dp, lx + bw, btm - 32.0f * dp};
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

    void PushCircle(float cx, float cy, float r, Vec4 c, int segs = 24) {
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
            float off = std::max(1.2f, pxH * 0.08f);
            DrawTextRun(text, x + off, y + off, pxH, {0, 0, 0, col.w * 0.85f});
        }
        DrawTextRun(text, x, y, pxH, col);
    }

    void DrawButton(const TouchButtonRect& rc, const std::string& label, Vec4 bg, Vec4 border, Vec4 txtCol,
                    float txtDp = 13.0f, bool highlighted = false) {
        Vec4 fill = highlighted ? Vec4{std::min(1.0f, bg.x + 0.18f), std::min(1.0f, bg.y + 0.18f), std::min(1.0f, bg.z + 0.18f), 0.96f} : bg;
        PushQuad(rc.x0, rc.y0, rc.x1, rc.y1, fill);
        PushOutline(rc.x0, rc.y0, rc.x1, rc.y1, std::max(2.0f, 1.8f * dp), highlighted ? Vec4{1.0f, 0.95f, 0.45f, 1.0f} : border);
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

    void RenderMainMenu(const GLShader& sh, float t) {
        PushQuad(0, 0, scrW, scrH, {0.03f, 0.04f, 0.06f, 0.48f});
        float lx = 36.0f * dp + safeL;
        float ty = 32.0f * dp + safeT;

        PushQuad(lx, ty, lx + 280.0f * dp, ty + 4.5f * dp, {0.86f, 0.14f, 0.16f, 1.0f});
        DrawText("HANDS UP", lx, ty + 10.0f * dp, 44.0f * dp, {0.98f, 0.96f, 0.92f, 1.0f});
        DrawText("NO ONE IS UNTOUCHABLE  |  SAN VEYRA 2004", lx, ty + 62.0f * dp, 14.0f * dp, {0.96f, 0.78f, 0.25f, 1.0f});
        DrawText("Pablo O'conner & Lil Tatang vs Detective Morrison", lx, ty + 84.0f * dp, 12.0f * dp, {0.86f, 0.89f, 0.94f, 0.95f});

        ComputeMainMenuLayout();
        DrawButton(btnStartNew, "MULAI CERITA (CHAPTER 1-6)", {0.74f, 0.12f, 0.14f, 0.94f}, {0.98f, 0.80f, 0.28f, 1.0f}, {1, 1, 1, 1}, 14.0f);
        DrawButton(btnStartFree, "FREE ROAM SAN VEYRA", {0.10f, 0.16f, 0.26f, 0.92f}, {0.42f, 0.68f, 0.98f, 1.0f}, {1, 1, 1, 1}, 14.0f);

        float pulse = 0.65f + 0.35f * std::sin(t * 2.5f);
        DrawText("6 Chapters | 4 Endings | Wanted 1-6 | PBR 3D", lx, scrH - safeB - 22.0f * dp, 11.0f * dp, {0.82f, 0.86f, 0.92f, pulse});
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

        // 1. Top-Left Minimap Radar + District + Morrison Meter
        float lx = 14.0f * dp + safeL;
        float ty = 10.0f * dp + safeT;
        float mSz = 96.0f * dp;
        PushQuad(lx, ty, lx + mSz, ty + mSz, {0.04f, 0.06f, 0.09f, 0.80f});
        PushOutline(lx, ty, lx + mSz, ty + mSz, 1.8f * dp, {0.94f, 0.76f, 0.26f, 0.88f});

        float radarRange = 95.0f;
        auto toRadar = [&](Vec3 wp) -> Vec2 {
            float dx = (wp.x - pl->pos.x) / radarRange;
            float dz = (wp.z - pl->pos.z) / radarRange;
            return { lx + mSz * 0.5f + ClampF(dx, -0.90f, 0.90f) * (mSz * 0.45f),
                     ty + mSz * 0.5f + ClampF(dz, -0.90f, 0.90f) * (mSz * 0.45f) };
        };
        for (const auto& a : ents.actors) {
            if (!a.alive || a.role == ActorRole::PLAYER) continue;
            Vec2 rp = toRadar(a.pos);
            Vec4 dc{0.7f, 0.7f, 0.7f, 0.5f};
            if (a.role == ActorRole::ALLY_TATANG || a.role == ActorRole::ALLY_GANG) dc = {0.25f, 0.90f, 0.35f, 0.95f};
            else if (a.role == ActorRole::RIVAL_GANG) dc = {0.98f, 0.62f, 0.14f, 0.95f};
            else if (a.role == ActorRole::POLICE_PATROL || a.role == ActorRole::POLICE_TACTICAL ||
                     a.role == ActorRole::SWAT || a.role == ActorRole::DETECTIVE_MORRISON) {
                dc = (std::fmod(t * 4.5f, 2.0f) > 1.0f) ? Vec4{0.2f, 0.55f, 1.0f, 1.0f} : Vec4{1.0f, 0.22f, 0.22f, 1.0f};
            }
            PushCircle(rp.x, rp.y, ((a.isMissionTarget || a.role == ActorRole::DETECTIVE_MORRISON) ? 3.5f : 2.2f) * dp, dc, 8);
        }
        if (const MissionDef* m = story.CurrentMission()) {
            Vec2 mp = toRadar(m->targetPos);
            PushCircle(mp.x, mp.y, 4.4f * dp, {0.98f, 0.86f, 0.16f, 1.0f}, 12);
        }
        PushCircle(lx + mSz * 0.5f, ty + mSz * 0.5f, 3.6f * dp, {1.0f, 1.0f, 1.0f, 1.0f}, 10);

        DistrictId d = world.GetDistrict(pl->pos.x, pl->pos.z);
        DrawText(world.DistrictName(d), lx, ty + mSz + 4.0f * dp, 11.5f * dp, {0.96f, 0.86f, 0.54f, 1.0f});
        char buf[128];
        std::snprintf(buf, sizeof(buf), "Bukti Morrison: %.0f%%", story.evidenceMeter);
        DrawText(buf, lx, ty + mSz + 19.0f * dp, 10.5f * dp, {0.74f, 0.85f, 1.0f, 0.95f});

        // 2. Top-Right Cash, Respect, HP, Armor, Wanted Stars (1-6)
        float rx = scrW - 196.0f * dp - safeR;
        float rw = 190.0f * dp;
        float rh = 82.0f * dp;
        PushQuad(rx, ty, rx + rw, ty + rh, {0.05f, 0.06f, 0.10f, 0.78f});
        PushOutline(rx, ty, rx + rw, ty + rh, 1.5f * dp, {0.94f, 0.74f, 0.24f, 0.75f});

        std::snprintf(buf, sizeof(buf), "$%d   REP %d", story.cash, story.respect);
        DrawText(buf, rx + 8.0f * dp, ty + 5.0f * dp, 15.0f * dp, {0.40f, 0.95f, 0.50f, 1.0f});

        float hpRatio = ClampF(pl->hp / pl->maxHp, 0.0f, 1.0f);
        float armRatio = ClampF(pl->armor / 100.0f, 0.0f, 1.0f);
        float bx0 = rx + 8.0f * dp, bx1 = rx + rw - 8.0f * dp;
        float bw = bx1 - bx0;
        PushQuad(bx0, ty + 27.0f * dp, bx1, ty + 36.0f * dp, {0.22f, 0.06f, 0.06f, 0.92f});
        PushQuad(bx0, ty + 27.0f * dp, bx0 + bw * hpRatio, ty + 36.0f * dp, {0.90f, 0.20f, 0.22f, 1.0f});
        PushQuad(bx0, ty + 40.0f * dp, bx1, ty + 47.0f * dp, {0.08f, 0.12f, 0.22f, 0.92f});
        PushQuad(bx0, ty + 40.0f * dp, bx0 + bw * armRatio, ty + 47.0f * dp, {0.28f, 0.68f, 0.98f, 1.0f});

        for (int s = 0; s < 6; ++s) {
            float sx = rx + 18.0f * dp + s * 29.0f * dp;
            float sy = ty + 64.0f * dp;
            bool lit = s < story.wantedStars;
            bool flashBlue = lit && (std::fmod(t * 5.0f, 2.0f) > 1.0f);
            Vec4 sc = lit ? (flashBlue ? Vec4{0.24f, 0.55f, 1.0f, 1.0f} : Vec4{0.98f, 0.24f, 0.22f, 1.0f})
                          : Vec4{0.24f, 0.26f, 0.32f, 0.55f};
            PushCircle(sx, sy, 8.5f * dp, sc, 10);
        }

        if (showFps) {
            std::snprintf(buf, sizeof(buf), "%.0f FPS", currentFps);
            DrawText(buf, rx - 56.0f * dp, ty + 4.0f * dp, 12.0f * dp, {0.42f, 0.96f, 0.52f, 0.92f});
        }

        // 3. Top-Center Active Mission Strip (fitted safely between Radar & Cash HUD)
        float midL = lx + mSz + 10.0f * dp;
        float midR = rx - 62.0f * dp;
        if (const MissionDef* m = story.CurrentMission()) {
            if (!story.allMissionsFinished && midR - midL > 140.0f * dp) {
                float cx = (midL + midR) * 0.5f;
                float mw = std::min(270.0f * dp, midR - midL);
                PushQuad(cx - mw * 0.5f, ty, cx + mw * 0.5f, ty + 42.0f * dp, {0.04f, 0.05f, 0.09f, 0.78f});
                DrawText(m->chapterTitle, cx - TextWidth(m->chapterTitle, 10.5f * dp) * 0.5f, ty + 4.0f * dp, 10.5f * dp, {0.98f, 0.80f, 0.26f, 1.0f});
                std::string obj = story.missionActive
                    ? (std::string(m->title) + " (" + std::to_string(story.missionKills) + "/" + std::to_string(m->targetKills) + ")")
                    : (std::string("MISI: ") + m->title + " (HP)");
                float oh = 12.0f * dp;
                float ow = TextWidth(obj, oh);
                if (ow > mw - 12.0f * dp && ow > 1.0f) { oh *= ((mw - 12.0f * dp) / ow); ow = mw - 12.0f * dp; }
                DrawText(obj, cx - ow * 0.5f, ty + 20.0f * dp, oh, {1, 1, 1, 1});
            }
        }

        // Police Radio Feed (upper center below Mission Strip)
        if (!story.radioFeed.empty() && midR - midL > 160.0f * dp) {
            const auto& rm = story.radioFeed.back();
            float rW = std::min(300.0f * dp, midR - midL);
            float cx = (midL + midR) * 0.5f;
            PushQuad(cx - rW * 0.5f, ty + 46.0f * dp, cx + rW * 0.5f, ty + 66.0f * dp, {0.05f, 0.10f, 0.18f, 0.78f});
            float rh2 = 10.0f * dp;
            float rw2 = TextWidth(rm.text, rh2);
            if (rw2 > rW - 10.0f * dp && rw2 > 1.0f) { rh2 *= ((rW - 10.0f * dp) / rw2); rw2 = rW - 10.0f * dp; }
            DrawText(rm.text, cx - rw2 * 0.5f, ty + 50.0f * dp, rh2, {0.58f, 0.88f, 1.0f, 1.0f});
        }

        // 4. Cutscene Overlay
        if (story.inCutscene && story.cutsceneCursor < story.cutsceneLines.size()) {
            const auto& dl = story.cutsceneLines[story.cutsceneCursor];
            float bx0 = safeL + 24.0f * dp, bx1 = scrW - safeR - 24.0f * dp;
            float by0 = scrH - safeB - 124.0f * dp, by1 = scrH - safeB - 16.0f * dp;
            PushQuad(bx0, by0, bx1, by1, {0.04f, 0.04f, 0.07f, 0.92f});
            PushOutline(bx0, by0, bx1, by1, 2.0f * dp, {0.96f, 0.78f, 0.26f, 0.95f});
            DrawText(dl.speaker, bx0 + 16.0f * dp, by0 + 12.0f * dp, 16.0f * dp, {0.98f, 0.80f, 0.28f, 1.0f});
            DrawText(dl.text, bx0 + 16.0f * dp, by0 + 38.0f * dp, 13.5f * dp, {0.96f, 0.96f, 0.98f, 1.0f});
            btnCutsceneNext = {bx1 - 134.0f * dp, by1 - 44.0f * dp, bx1 - 12.0f * dp, by1 - 8.0f * dp};
            btnCutsceneSkip = {bx1 - 224.0f * dp, by1 - 44.0f * dp, bx1 - 142.0f * dp, by1 - 8.0f * dp};
            DrawButton(btnCutsceneSkip, "SKIP", {0.22f, 0.24f, 0.30f, 0.92f}, {0.7f, 0.75f, 0.82f, 0.8f}, {1, 1, 1, 1}, 12.0f);
            DrawButton(btnCutsceneNext, "LANJUT >>", {0.74f, 0.14f, 0.16f, 0.96f}, {0.98f, 0.82f, 0.30f, 1.0f}, {1, 1, 1, 1}, 13.0f);
            FlushAll(sh);
            return;
        }

        // 5. Final Chapter 6 Ending Choice Overlay
        if (story.awaitingFinalChoice) {
            float cx = scrW * 0.5f, cy = scrH * 0.5f;
            float mw = std::min(500.0f * dp, scrW * 0.84f);
            float mh = std::min(300.0f * dp, scrH * 0.82f);
            PushQuad(cx - mw * 0.5f, cy - mh * 0.5f, cx + mw * 0.5f, cy + mh * 0.5f, {0.04f, 0.04f, 0.07f, 0.95f});
            PushOutline(cx - mw * 0.5f, cy - mh * 0.5f, cx + mw * 0.5f, cy + mh * 0.5f, 2.2f * dp, {0.96f, 0.26f, 0.26f, 1.0f});
            const char* hdr = "CHAPTER 6 - HANDS UP: PILIH TAKDIRMU";
            DrawText(hdr, cx - TextWidth(hdr, 15.0f * dp) * 0.5f, cy - mh * 0.5f + 14.0f * dp, 15.0f * dp, {0.98f, 0.82f, 0.28f, 1.0f});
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
                DrawButton(btnEndingChoice[i], labels[i], cols[i], {1, 1, 1, 0.65f}, {1, 1, 1, 1}, 12.5f);
            }
            FlushAll(sh);
            return;
        }

        // Ending Banner
        if (story.activeEnding != EndingId::NONE) {
            float cx = scrW * 0.5f;
            const char* etitle = "ENDING";
            if (story.activeEnding == EndingId::THE_KING) etitle = "ENDING: THE KING - PENGUASA SAN VEYRA";
            else if (story.activeEnding == EndingId::BROTHERS) etitle = "ENDING: BROTHERS - KELUAR BERSAMA";
            else if (story.activeEnding == EndingId::BEHIND_BARS) etitle = "ENDING: BEHIND BARS - HANDS UP!";
            else if (story.activeEnding == EndingId::NO_MERCY) etitle = "ENDING: NO MERCY - KOTA KEBAKARAN";
            float bw = 320.0f * dp;
            PushQuad(cx - bw * 0.5f, ty + 70.0f * dp, cx + bw * 0.5f, ty + 98.0f * dp, {0.06f, 0.06f, 0.10f, 0.90f});
            DrawText(etitle, cx - TextWidth(etitle, 12.5f * dp) * 0.5f, ty + 77.0f * dp, 12.5f * dp, {0.98f, 0.82f, 0.25f, 1.0f});
        }

        // 6. Phone / Empire Management / Options Menu
        if (showPhoneMenu) {
            RenderPhoneMenu(story, world, pl);
            FlushAll(sh);
            return;
        }

        // 7. Centered TPS Crosshair when On-Foot
        if (pl->vehicleIdx < 0) {
            float ax = scrW * 0.5f;
            float ay = scrH * 0.43f;
            float arm = 7.0f * dp;
            float gap = 3.5f * dp;
            float th = 1.6f * dp;
            Vec4 cc = aimTargetLocked ? Vec4{1.0f, 0.20f, 0.20f, 0.95f} : Vec4{1.0f, 0.98f, 0.92f, 0.82f};
            PushQuad(ax - arm, ay - th * 0.5f, ax - gap, ay + th * 0.5f, cc);
            PushQuad(ax + gap, ay - th * 0.5f, ax + arm, ay + th * 0.5f, cc);
            PushQuad(ax - th * 0.5f, ay - arm, ax + th * 0.5f, ay - gap, cc);
            PushQuad(ax - th * 0.5f, ay + gap, ax + th * 0.5f, ay + arm, cc);
            PushCircle(ax, ay, 1.6f * dp, cc, 8);
        }

        // 8. Bottom-Center Channel 4 News Strip (positioned clear of thumb controls!)
        float newsX0 = safeL + 165.0f * dp;
        float newsX1 = scrW - safeR - 205.0f * dp;
        if (newsX1 - newsX0 > 120.0f * dp) {
            float ny1 = scrH - safeB - 4.0f * dp;
            float ny0 = ny1 - 20.0f * dp;
            PushQuad(newsX0, ny0, newsX1, ny1, {0.04f, 0.05f, 0.09f, 0.82f});
            PushQuad(newsX0, ny0, newsX0 + 68.0f * dp, ny1, {0.78f, 0.12f, 0.14f, 0.95f});
            DrawText("CH4 NEWS", newsX0 + 6.0f * dp, ny0 + 4.0f * dp, 10.5f * dp, {1, 1, 1, 1});
            float th2 = 10.0f * dp;
            float tw2 = TextWidth(story.newsHeadline, th2);
            float avail = (newsX1 - newsX0) - 78.0f * dp;
            if (tw2 > avail && tw2 > 1.0f) th2 *= (avail / tw2);
            DrawText(story.newsHeadline, newsX0 + 74.0f * dp, ny0 + 4.5f * dp, th2, {0.95f, 0.95f, 0.98f, 0.95f});
        }

        // 9. Virtual Left Joystick (Floats cleanly under finger if pressed!)
        Vec2 padC = touch.moveActive ? touch.moveOrigin : padDefaultCenter;
        PushCircle(padC.x, padC.y, padRadius, {0.06f, 0.08f, 0.13f, touch.moveActive ? 0.56f : 0.40f}, 28);
        PushRing(padC.x, padC.y, padRadius - 2.6f * dp, padRadius, touch.moveActive ? Vec4{0.96f, 0.78f, 0.28f, 0.92f} : Vec4{0.85f, 0.88f, 0.94f, 0.48f}, 28);
        Vec2 knob = touch.moveActive ? (padC + touch.moveAxis * padDragRadius) : padC;
        PushCircle(knob.x, knob.y, 24.0f * dp, touch.moveActive ? Vec4{0.98f, 0.80f, 0.24f, 0.92f} : Vec4{0.92f, 0.76f, 0.28f, 0.76f}, 20);
        const char* padLbl = (pl->vehicleIdx >= 0) ? "< BELOK >" : "GERAK";
        DrawText(padLbl, padC.x - TextWidth(padLbl, 10.5f * dp) * 0.5f, padC.y + padRadius - 14.0f * dp, 10.5f * dp, {0.96f, 0.96f, 0.98f, 0.85f});

        // 10. Right Thumb Action Buttons + Top Utility Buttons
        const WeaponSpec& ws = kWeapons[int(pl->weapon)];
        bool inCar = (pl->vehicleIdx >= 0);
        if (inCar) {
            bool isCopCar = ents.vehicles[pl->vehicleIdx].isPolice;
            bool sirenOn = ents.vehicles[pl->vehicleIdx].sirenOn;
            DrawButton(btnFire, "GAS >>", {0.14f, 0.60f, 0.26f, 0.88f}, {0.50f, 0.96f, 0.62f, 1.0f}, {1, 1, 1, 1}, 16.0f, touch.fireHeld);
            DrawButton(btnJump, "REM / MUNDUR", {0.74f, 0.22f, 0.16f, 0.88f}, {0.98f, 0.74f, 0.28f, 0.95f}, {1, 1, 1, 1}, 12.0f, touch.brakeHeld);
            DrawButton(btnEnterCar, "KELUAR MOBIL", {0.18f, 0.30f, 0.55f, 0.88f}, {0.55f, 0.80f, 1.0f, 0.95f}, {1, 1, 1, 1}, 12.0f);
            if (isCopCar) {
                DrawButton(btnSprint, sirenOn ? "SIRINE: ON" : "SIRINE: OFF",
                           sirenOn ? Vec4{0.18f, 0.38f, 0.85f, 0.92f} : Vec4{0.14f, 0.16f, 0.24f, 0.82f},
                           {0.96f, 0.32f, 0.32f, 0.95f}, {1, 1, 1, 1}, 11.5f, sirenOn);
            }
        } else {
            DrawButton(btnFire, ws.isMelee ? "PUKUL" : "TEMBAK",
                       {0.76f, 0.14f, 0.16f, 0.88f}, {0.98f, 0.80f, 0.28f, 0.98f}, {1, 1, 1, 1}, 15.0f, touch.fireHeld);
            DrawButton(btnJump, "LOMPAT", {0.16f, 0.22f, 0.34f, 0.84f}, {0.62f, 0.78f, 0.96f, 0.90f}, {1, 1, 1, 1}, 12.5f);
            DrawButton(btnSprint, touch.sprintHeld ? "LARI [ON]" : "LARI",
                       touch.sprintHeld ? Vec4{0.84f, 0.60f, 0.14f, 0.94f} : Vec4{0.16f, 0.18f, 0.26f, 0.82f},
                       {0.96f, 0.78f, 0.28f, 0.92f}, {1, 1, 1, 1}, 12.5f, touch.sprintHeld);
            DrawButton(btnEnterCar, nearCarPrompt ? "NAIK MOBIL!" : "MOBIL",
                       nearCarPrompt ? Vec4{0.12f, 0.54f, 0.44f, 0.92f} : Vec4{0.14f, 0.22f, 0.34f, 0.70f},
                       nearCarPrompt ? Vec4{0.46f, 0.98f, 0.72f, 1.0f} : Vec4{0.45f, 0.68f, 0.92f, 0.75f}, {1, 1, 1, 1}, 12.0f, nearCarPrompt);
        }

        if (ws.isMelee) std::snprintf(buf, sizeof(buf), "%s >>", ws.name);
        else std::snprintf(buf, sizeof(buf), "%s [%d] >>", ws.name, story.ammo[int(pl->weapon)]);
        DrawButton(btnWeapon, buf, {0.12f, 0.14f, 0.20f, 0.86f}, {0.94f, 0.76f, 0.26f, 0.90f}, {0.98f, 0.88f, 0.45f, 1.0f}, 11.5f);
        DrawButton(btnPhone, "HP / MISI", {0.12f, 0.48f, 0.26f, 0.90f}, {0.48f, 0.96f, 0.64f, 0.95f}, {1, 1, 1, 1}, 13.0f);
        DrawButton(btnPause, "OPT", {0.12f, 0.14f, 0.20f, 0.88f}, {0.75f, 0.78f, 0.86f, 0.82f}, {1, 1, 1, 1}, 13.0f);

        if (btnHandsUp.Valid()) {
            Vec4 hCol = story.arrestPromptActive ? Vec4{0.88f, 0.20f, 0.16f, 0.95f} : Vec4{0.20f, 0.22f, 0.30f, 0.82f};
            DrawButton(btnHandsUp, "HANDS UP (MENYERAH)", hCol, {0.98f, 0.82f, 0.28f, 1.0f}, {1, 1, 1, 1}, 12.0f, story.arrestPromptActive);
        }

        if (toastTimer > 0.0f && !toastMsg.empty()) {
            float th2 = 13.5f * dp;
            float tw = TextWidth(toastMsg, th2);
            float tx = (scrW - tw) * 0.5f;
            float ty2 = scrH * 0.22f;
            PushQuad(tx - 14.0f * dp, ty2 - 6.0f * dp, tx + tw + 14.0f * dp, ty2 + th2 + 8.0f * dp, {0.04f, 0.05f, 0.09f, 0.88f});
            PushOutline(tx - 14.0f * dp, ty2 - 6.0f * dp, tx + tw + 14.0f * dp, ty2 + th2 + 8.0f * dp, 1.5f * dp, {0.96f, 0.80f, 0.28f, 0.9f});
            DrawText(toastMsg, tx, ty2, th2, {0.98f, 0.86f, 0.30f, 1.0f});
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
