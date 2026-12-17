#pragma once
#include "hu_math.hpp"
#include "hu_shaders.hpp"
#include "hu_world.hpp"
#include "hu_story.hpp"
#include "hu_entities.hpp"
#include <GLES3/gl3.h>
#include <vector>
#include <string>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <algorithm>

namespace hu {

struct UIVert {
    float x, y, u, v;
    float r, g, b, a;
};

struct TouchButtonRect {
    float x0, y0, x1, y1;
    bool Hit(float px, float py) const {
        return px >= x0 && px <= x1 && py >= y0 && py <= y1;
    }
};

struct TouchInputState {
    bool moveActive = false;
    int movePtr = -1;
    Vec2 moveOrigin{}, moveCur{}, moveAxis{};
    bool lookActive = false;
    int lookPtr = -1;
    Vec2 lookLast{}, lookDelta{};

    // Edge-triggered & held actions
    bool fireHeld = false;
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
    std::vector<UIVert> verts;
    float scrW = 1280.0f, scrH = 720.0f;
    float safeL = 0, safeT = 0, safeR = 0, safeB = 0;

    bool showPhoneMenu = false;
    int phoneTab = 0; // 0=Misi/Empire, 1=Properti, 2=Polisi/Suap, 3=Kontrol/Grafik
    bool showPauseMenu = false;
    bool inMainMenu = true;
    int graphicsQuality = 1; // 0=Perform, 1=High PBR+Shadow
    float timeOfDay = 17.6f;   // 2004 Golden Sunset default!
    std::string toastMsg;
    float toastTimer = 0.0f;

    // Interactive HUD rects computed per frame
    TouchButtonRect btnFire{}, btnEnterCar{}, btnHandsUp{}, btnJump{}, btnWeapon{}, btnPhone{}, btnSprint{}, btnPause{};
    TouchButtonRect btnStartNew{}, btnStartFree{};
    TouchButtonRect btnCutsceneNext{};
    TouchButtonRect btnEndingChoice[4]{};
    TouchButtonRect btnPhoneTab[4]{};
    TouchButtonRect btnPhoneAction[8]{};
    TouchButtonRect btnCloseMenu{};

    void Init(GLuint ftex, const float* metrics, const std::string& chars) {
        fontTex = ftex;
        glyphChars = chars;
        std::memcpy(glyphMetrics, metrics, std::min<size_t>(sizeof(glyphMetrics), chars.size() * 6 * sizeof(float)));
        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &vbo);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, 65536, nullptr, GL_DYNAMIC_DRAW);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(UIVert), (void*)offsetof(UIVert, x));
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(UIVert), (void*)offsetof(UIVert, u));
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(UIVert), (void*)offsetof(UIVert, r));
        glBindVertexArray(0);
    }

    void Destroy() {
        if (vbo) { glDeleteBuffers(1, &vbo); vbo = 0; }
        if (vao) { glDeleteVertexArrays(1, &vao); vao = 0; }
        if (fontTex) { glDeleteTextures(1, &fontTex); fontTex = 0; }
    }

    void ShowToast(const std::string& m, float dur = 3.2f) {
        toastMsg = m;
        toastTimer = dur;
    }

    void Begin(float w, float h, float sL, float sT, float sR, float sB) {
        scrW = w; scrH = h;
        safeL = sL; safeT = sT; safeR = sR; safeB = sB;
        verts.clear();
    }

    void PushQuad(float x0, float y0, float x1, float y1, Vec4 c, float u0 = 0, float v0 = 0, float u1 = 0, float v1 = 0) {
        UIVert q[6] = {
            {x0, y0, u0, v0, c.x, c.y, c.z, c.w},
            {x1, y0, u1, v0, c.x, c.y, c.z, c.w},
            {x1, y1, u1, v1, c.x, c.y, c.z, c.w},
            {x0, y0, u0, v0, c.x, c.y, c.z, c.w},
            {x1, y1, u1, v1, c.x, c.y, c.z, c.w},
            {x0, y1, u0, v1, c.x, c.y, c.z, c.w},
        };
        verts.insert(verts.end(), q, q + 6);
    }

    void PushOutline(float x0, float y0, float x1, float y1, float t, Vec4 c) {
        PushQuad(x0, y0, x1, y0 + t, c);
        PushQuad(x0, y1 - t, x1, y1, c);
        PushQuad(x0, y0, x0 + t, y1, c);
        PushQuad(x1 - t, y0, x1, y1, c);
    }

    void PushCircle(float cx, float cy, float r, Vec4 c, int segs = 20) {
        for (int i = 0; i < segs; ++i) {
            float a0 = (float(i) / segs) * kPi * 2.0f;
            float a1 = (float(i + 1) / segs) * kPi * 2.0f;
            verts.push_back({cx, cy, 0, 0, c.x, c.y, c.z, c.w});
            verts.push_back({cx + std::cos(a0) * r, cy + std::sin(a0) * r, 0, 0, c.x, c.y, c.z, c.w});
            verts.push_back({cx + std::cos(a1) * r, cy + std::sin(a1) * r, 0, 0, c.x, c.y, c.z, c.w});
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
        // ASCII fast lookup + simple UTF-8 star check
        for (size_t i = 0; i < glyphChars.size(); ++i) {
            if (static_cast<unsigned char>(glyphChars[i]) == cp) return int(i);
        }
        return -1;
    }

    void Flush(const GLShader& sh, bool useFont) {
        if (verts.empty()) return;
        sh.SetI1("u_useTex", useFont ? 1 : 0);
        if (useFont && fontTex) {
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, fontTex);
            sh.SetI1("u_tex", 0);
        }
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(UIVert), verts.data(), GL_DYNAMIC_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(verts.size()));
        verts.clear();
    }

    void DrawText(const GLShader& sh, const std::string& text, float x, float y, float pxH, Vec4 col, bool shadow = true) {
        // Flush any queued solid quads before drawing textured font quads
        Flush(sh, false);
        if (shadow) {
            float off = std::max(1.0f, pxH * 0.07f);
            DrawTextRun(text, x + off, y + off, pxH, {0, 0, 0, col.w * 0.78f});
        }
        DrawTextRun(text, x, y, pxH, col);
        Flush(sh, true);
    }

    void DrawButton(const GLShader& sh, const TouchButtonRect& rc, const std::string& label, Vec4 bg, Vec4 border, Vec4 txtCol, float txtSz = 18.0f) {
        PushQuad(rc.x0, rc.y0, rc.x1, rc.y1, bg);
        PushOutline(rc.x0, rc.y0, rc.x1, rc.y1, 2.0f, border);
        float tw = TextWidth(label, txtSz);
        float tx = (rc.x0 + rc.x1 - tw) * 0.5f;
        float ty = (rc.y0 + rc.y1 - txtSz) * 0.5f;
        DrawText(sh, label, tx, ty, txtSz, txtCol);
    }

    void RenderMainMenu(const GLShader& sh, float t) {
        // Cinematic dark vignette overlay over live 3D San Veyra street flyover
        PushQuad(0, 0, scrW, scrH, {0.03f, 0.04f, 0.06f, 0.55f});
        float lx = 48.0f + safeL;
        float ty = 48.0f + safeT;

        // 2004 Crime Drama Header
        PushQuad(lx, ty, lx + 460.0f, ty + 6.0f, {0.82f, 0.14f, 0.16f, 1.0f});
        DrawText(sh, "HANDS UP", lx, ty + 16.0f, 54.0f, {0.98f, 0.96f, 0.92f, 1.0f});
        DrawText(sh, "NO ONE IS UNTOUCHABLE  |  SAN VEYRA 2004", lx, ty + 82.0f, 18.0f, {0.95f, 0.76f, 0.24f, 1.0f});
        DrawText(sh, "Pablo O'conner & Lil Tatang vs Detective Richard Morrison", lx, ty + 112.0f, 16.0f, {0.82f, 0.85f, 0.90f, 0.95f});

        btnStartNew = {lx, scrH - 210.0f - safeB, lx + 310.0f, scrH - 150.0f - safeB};
        btnStartFree = {lx, scrH - 135.0f - safeB, lx + 310.0f, scrH - 75.0f - safeB};
        DrawButton(sh, btnStartNew, "MULAI CERITA (CHAPTER 1-6)", {0.72f, 0.12f, 0.14f, 0.92f}, {0.96f, 0.78f, 0.26f, 1.0f}, {1, 1, 1, 1}, 17.0f);
        DrawButton(sh, btnStartFree, "FREE ROAM SAN VEYRA", {0.10f, 0.14f, 0.22f, 0.90f}, {0.42f, 0.62f, 0.95f, 1.0f}, {1, 1, 1, 1}, 17.0f);
        float pulse = 0.6f + 0.4f * std::sin(t * 2.5f);
        DrawText(sh, "6 Chapters  |  4 Endings  |  Wanted 1-6  |  Open World PBR", lx, scrH - 52.0f - safeB, 14.0f, {0.78f, 0.82f, 0.88f, pulse});
        Flush(sh, false);
    }

    void RenderHUD(const GLShader& sh, const GameStoryState& story, const EntityManager& ents,
                   const SanVeyraWorld& world, const TouchInputState& touch, float t) {
        const Actor* pl = ents.Player();
        if (!pl) return;

        // 1. Live Channel 4 Breaking News Ticker (bottom-center strip)
        float tickH = 26.0f;
        PushQuad(0, scrH - tickH, scrW, scrH, {0.04f, 0.05f, 0.08f, 0.86f});
        PushQuad(0, scrH - tickH, 130.0f, scrH, {0.75f, 0.10f, 0.12f, 0.95f});
        DrawText(sh, "CH 4 NEWS", 14.0f + safeL * 0.3f, scrH - tickH + 4.0f, 15.0f, {1, 1, 1, 1});
        DrawText(sh, story.newsHeadline, 142.0f, scrH - tickH + 5.0f, 14.0f, {0.94f, 0.94f, 0.96f, 0.95f});

        // 2. Top-Right Crime HUD: Cash, Respect, Weapon, Wanted Stars (1-6)
        float rx = scrW - 260.0f - safeR;
        float ty = 14.0f + safeT;
        PushQuad(rx, ty, rx + 244.0f, ty + 114.0f, {0.05f, 0.06f, 0.09f, 0.72f});
        PushOutline(rx, ty, rx + 244.0f, ty + 114.0f, 1.5f, {0.92f, 0.72f, 0.22f, 0.65f});

        char buf[128];
        std::snprintf(buf, sizeof(buf), "$%d   REP %d", story.cash, story.respect);
        DrawText(sh, buf, rx + 12.0f, ty + 8.0f, 19.0f, {0.38f, 0.92f, 0.48f, 1.0f});

        // Health & Armor bars
        float hpRatio = ClampF(pl->hp / pl->maxHp, 0.0f, 1.0f);
        float armRatio = ClampF(pl->armor / 100.0f, 0.0f, 1.0f);
        PushQuad(rx + 12.0f, ty + 34.0f, rx + 232.0f, ty + 44.0f, {0.2f, 0.05f, 0.05f, 0.9f});
        PushQuad(rx + 12.0f, ty + 34.0f, rx + 12.0f + 220.0f * hpRatio, ty + 44.0f, {0.86f, 0.18f, 0.20f, 1.0f});
        PushQuad(rx + 12.0f, ty + 48.0f, rx + 232.0f, ty + 55.0f, {0.08f, 0.12f, 0.20f, 0.9f});
        PushQuad(rx + 12.0f, ty + 48.0f, rx + 12.0f + 220.0f * armRatio, ty + 55.0f, {0.28f, 0.66f, 0.96f, 1.0f});

        // Wanted Stars (1..6) flashing red/blue when pursued!
        for (int s = 0; s < 6; ++s) {
            float sx = rx + 22.0f + s * 35.0f;
            float sy = ty + 73.0f;
            bool lit = s < story.wantedStars;
            bool flashBlue = lit && (std::fmod(t * 5.0f, 2.0f) > 1.0f);
            Vec4 sc = lit ? (flashBlue ? Vec4{0.22f, 0.52f, 1.0f, 1.0f} : Vec4{0.98f, 0.24f, 0.22f, 1.0f})
                          : Vec4{0.25f, 0.27f, 0.32f, 0.55f};
            PushCircle(sx, sy, 10.0f, sc, 10);
        }
        // Weapon & Ammo label
        const WeaponSpec& ws = kWeapons[int(pl->weapon)];
        if (ws.isMelee) std::snprintf(buf, sizeof(buf), "%s", ws.name);
        else std::snprintf(buf, sizeof(buf), "%s [%d]", ws.name, story.ammo[int(pl->weapon)]);
        DrawText(sh, buf, rx + 12.0f, ty + 88.0f, 15.0f, {0.95f, 0.85f, 0.45f, 1.0f});

        // 3. Top-Left Minimap Radar + District + Investigation Meter
        float mx = 16.0f + safeL;
        float my = 14.0f + safeT;
        float mSz = 128.0f;
        PushQuad(mx, my, mx + mSz, my + mSz, {0.04f, 0.06f, 0.08f, 0.78f});
        PushOutline(mx, my, mx + mSz, my + mSz, 2.0f, {0.92f, 0.76f, 0.26f, 0.80f});

        // Plot nearby buildings/roads & actors relative to Pablo
        float radarRange = 95.0f;
        auto toRadar = [&](Vec3 wp) -> Vec2 {
            float dx = (wp.x - pl->pos.x) / radarRange;
            float dz = (wp.z - pl->pos.z) / radarRange;
            return { mx + mSz * 0.5f + ClampF(dx, -0.92f, 0.92f) * (mSz * 0.46f),
                     my + mSz * 0.5f + ClampF(dz, -0.92f, 0.92f) * (mSz * 0.46f) };
        };
        for (const auto& a : ents.actors) {
            if (!a.alive || a.role == ActorRole::PLAYER) continue;
            Vec2 rp = toRadar(a.pos);
            Vec4 dc{0.7f, 0.7f, 0.7f, 0.5f};
            if (a.role == ActorRole::ALLY_TATANG || a.role == ActorRole::ALLY_GANG) dc = {0.25f, 0.90f, 0.35f, 0.95f};
            else if (a.role == ActorRole::RIVAL_GANG) dc = {0.95f, 0.65f, 0.15f, 0.95f};
            else if (a.role == ActorRole::POLICE_PATROL || a.role == ActorRole::POLICE_TACTICAL ||
                     a.role == ActorRole::SWAT || a.role == ActorRole::DETECTIVE_MORRISON) {
                dc = (std::fmod(t * 4.0f, 2.0f) > 1.0f) ? Vec4{0.2f, 0.5f, 1.0f, 1.0f} : Vec4{1.0f, 0.2f, 0.2f, 1.0f};
            }
            PushCircle(rp.x, rp.y, (a.isMissionTarget || a.role == ActorRole::DETECTIVE_MORRISON) ? 4.2f : 2.6f, dc, 8);
        }
        if (const MissionDef* m = story.CurrentMission()) {
            Vec2 mp = toRadar(m->targetPos);
            PushCircle(mp.x, mp.y, 5.5f, {0.98f, 0.84f, 0.18f, 1.0f}, 12);
        }
        PushCircle(mx + mSz * 0.5f, my + mSz * 0.5f, 4.2f, {1.0f, 1.0f, 1.0f, 1.0f}, 10);

        DistrictId d = world.GetDistrict(pl->pos.x, pl->pos.z);
        DrawText(sh, world.DistrictName(d), mx, my + mSz + 6.0f, 14.0f, {0.95f, 0.86f, 0.56f, 1.0f});
        std::snprintf(buf, sizeof(buf), "Bukti Morrison: %.0f%%", story.evidenceMeter);
        DrawText(sh, buf, mx, my + mSz + 24.0f, 13.0f, {0.72f, 0.82f, 0.98f, 0.95f});

        // 4. Active Mission Objective Banner (top center)
        if (const MissionDef* m = story.CurrentMission()) {
            if (!story.allMissionsFinished) {
                float cx = scrW * 0.5f;
                PushQuad(cx - 210.0f, ty, cx + 210.0f, ty + 54.0f, {0.04f, 0.05f, 0.08f, 0.72f});
                DrawText(sh, m->chapterTitle, cx - TextWidth(m->chapterTitle, 13.0f) * 0.5f, ty + 4.0f, 13.0f, {0.96f, 0.78f, 0.25f, 1.0f});
                std::string obj = story.missionActive
                    ? (std::string(m->title) + " (" + std::to_string(story.missionKills) + "/" + std::to_string(m->targetKills) + ")")
                    : (std::string("SIAP MISI: ") + m->title + " (Buka HP)");
                DrawText(sh, obj, cx - TextWidth(obj, 15.0f) * 0.5f, ty + 23.0f, 15.0f, {1, 1, 1, 1});
            }
        }

        // 5. Police Radio Feed (upper left beside radar)
        float rfx = mx + mSz + 16.0f;
        float rfy = my + 4.0f;
        for (size_t i = 0; i < std::min<size_t>(2, story.radioFeed.size()); ++i) {
            const auto& rm = story.radioFeed[story.radioFeed.size() - 1 - i];
            PushQuad(rfx, rfy + i * 24.0f, rfx + 350.0f, rfy + i * 24.0f + 20.0f, {0.05f, 0.09f, 0.14f, 0.70f});
            DrawText(sh, rm.text, rfx + 6.0f, rfy + i * 24.0f + 3.0f, 12.0f, {0.58f, 0.85f, 1.0f, 1.0f});
        }

        // 6. Cutscene Overlay / Dialogue Box
        if (story.inCutscene && story.cutsceneCursor < story.cutsceneLines.size()) {
            const auto& dl = story.cutsceneLines[story.cutsceneCursor];
            float bx0 = 80.0f + safeL, bx1 = scrW - 80.0f - safeR;
            float by0 = scrH - 165.0f - safeB, by1 = scrH - 36.0f - safeB;
            PushQuad(bx0, by0, bx1, by1, {0.04f, 0.04f, 0.06f, 0.90f});
            PushOutline(bx0, by0, bx1, by1, 2.0f, {0.95f, 0.76f, 0.24f, 0.95f});
            DrawText(sh, dl.speaker, bx0 + 20.0f, by0 + 14.0f, 20.0f, {0.96f, 0.78f, 0.26f, 1.0f});
            DrawText(sh, dl.text, bx0 + 20.0f, by0 + 48.0f, 17.0f, {0.96f, 0.96f, 0.98f, 1.0f});
            btnCutsceneNext = {bx1 - 155.0f, by1 - 44.0f, bx1 - 14.0f, by1 - 10.0f};
            DrawButton(sh, btnCutsceneNext, "LANJUT >>", {0.72f, 0.12f, 0.14f, 0.95f}, {0.98f, 0.82f, 0.30f, 1.0f}, {1, 1, 1, 1}, 15.0f);
            Flush(sh, false);
            return;
        }

        // 7. Final Chapter 6 Ending Choice Overlay (4 Endings!)
        if (story.awaitingFinalChoice) {
            float cx = scrW * 0.5f, cy = scrH * 0.5f;
            PushQuad(cx - 330.0f, cy - 175.0f, cx + 330.0f, cy + 175.0f, {0.04f, 0.04f, 0.07f, 0.94f});
            PushOutline(cx - 330.0f, cy - 175.0f, cx + 330.0f, cy + 175.0f, 2.5f, {0.95f, 0.24f, 0.24f, 1.0f});
            DrawText(sh, "CHAPTER 6 - HANDS UP: PILIH TAKDIRMU", cx - 210.0f, cy - 155.0f, 20.0f, {0.98f, 0.82f, 0.28f, 1.0f});
            const char* labels[4] = {
                "THE KING: Rebut tahta kriminal San Veyra sendirian",
                "BROTHERS: Tinggalkan kejahatan bersama Lil Tatang",
                "BEHIND BARS: Angkat tangan & menyerah ke Morrison",
                "NO MERCY: Bakar kota tanpa belas kasihan"
            };
            Vec4 cols[4] = {
                {0.68f, 0.45f, 0.10f, 0.92f},
                {0.14f, 0.52f, 0.30f, 0.92f},
                {0.16f, 0.38f, 0.72f, 0.92f},
                {0.72f, 0.12f, 0.14f, 0.92f},
            };
            for (int i = 0; i < 4; ++i) {
                btnEndingChoice[i] = {cx - 290.0f, cy - 105.0f + i * 64.0f, cx + 290.0f, cy - 52.0f + i * 64.0f};
                DrawButton(sh, btnEndingChoice[i], labels[i], cols[i], {1, 1, 1, 0.6f}, {1, 1, 1, 1}, 16.0f);
            }
            Flush(sh, false);
            return;
        }

        // Ending Banner after finishing
        if (story.activeEnding != EndingId::NONE) {
            float cx = scrW * 0.5f;
            const char* etitle = "ENDING";
            if (story.activeEnding == EndingId::THE_KING) etitle = "ENDING: THE KING - PENGUASA SAN VEYRA";
            else if (story.activeEnding == EndingId::BROTHERS) etitle = "ENDING: BROTHERS - KELUAR BERSAMA";
            else if (story.activeEnding == EndingId::BEHIND_BARS) etitle = "ENDING: BEHIND BARS - HANDS UP!";
            else if (story.activeEnding == EndingId::NO_MERCY) etitle = "ENDING: NO MERCY - KOTA KEBAKARAN";
            PushQuad(cx - 240.0f, 82.0f + safeT, cx + 240.0f, 120.0f + safeT, {0.06f, 0.06f, 0.10f, 0.88f});
            DrawText(sh, etitle, cx - TextWidth(etitle, 16.0f) * 0.5f, 92.0f + safeT, 16.0f, {0.98f, 0.82f, 0.25f, 1.0f});
        }

        // 8. Phone / Empire Management Overlay
        if (showPhoneMenu) {
            RenderPhoneMenu(sh, story, world, pl);
            Flush(sh, false);
            return;
        }

        // 9. Touch Controls (Left Analog Pad + Right Action Buttons)
        float padCx = 108.0f + safeL;
        float padCy = scrH - 125.0f - safeB;
        PushCircle(padCx, padCy, 56.0f, {0.08f, 0.10f, 0.14f, 0.48f}, 24);
        Vec2 knob = touch.moveActive ? (Vec2{padCx, padCy} + touch.moveAxis * 34.0f) : Vec2{padCx, padCy};
        PushCircle(knob.x, knob.y, 24.0f, {0.95f, 0.76f, 0.24f, 0.80f}, 18);

        float rEdge = scrW - 26.0f - safeR;
        float bEdge = scrH - 46.0f - safeB;
        btnFire = {rEdge - 92.0f, bEdge - 92.0f, rEdge, bEdge};
        btnEnterCar = {rEdge - 180.0f, bEdge - 84.0f, rEdge - 102.0f, bEdge - 20.0f};
        btnJump = {rEdge - 92.0f, bEdge - 172.0f, rEdge - 8.0f, bEdge - 106.0f};
        btnSprint = {rEdge - 180.0f, bEdge - 166.0f, rEdge - 102.0f, bEdge - 104.0f};
        btnWeapon = {rEdge - 180.0f, bEdge - 236.0f, rEdge - 8.0f, bEdge - 184.0f};
        btnPhone = {mx, my + mSz + 50.0f, mx + 126.0f, my + mSz + 92.0f};
        btnPause = {rx - 66.0f, ty, rx - 10.0f, ty + 42.0f};

        DrawButton(sh, btnFire, (pl->vehicleIdx >= 0) ? "GAS/REM" : (ws.isMelee ? "PUKUL" : "TEMBAK"),
                   touch.fireHeld ? Vec4{0.92f, 0.22f, 0.22f, 0.90f} : Vec4{0.68f, 0.14f, 0.16f, 0.80f},
                   {0.98f, 0.78f, 0.26f, 0.95f}, {1, 1, 1, 1}, 16.0f);
        DrawButton(sh, btnEnterCar, (pl->vehicleIdx >= 0) ? "KELUAR" : "MOBIL",
                   {0.12f, 0.24f, 0.42f, 0.80f}, {0.45f, 0.72f, 0.98f, 0.9f}, {1, 1, 1, 1}, 14.0f);
        DrawButton(sh, btnJump, (pl->vehicleIdx >= 0) ? "REM" : "LOMPAT",
                   {0.14f, 0.16f, 0.22f, 0.75f}, {0.72f, 0.76f, 0.84f, 0.8f}, {1, 1, 1, 1}, 14.0f);
        DrawButton(sh, btnSprint, "LARI",
                   touch.sprintHeld ? Vec4{0.85f, 0.65f, 0.18f, 0.9f} : Vec4{0.14f, 0.16f, 0.22f, 0.75f},
                   {0.92f, 0.74f, 0.26f, 0.8f}, {1, 1, 1, 1}, 14.0f);
        DrawButton(sh, btnWeapon, "SENJATA >>", {0.14f, 0.14f, 0.18f, 0.78f}, {0.92f, 0.74f, 0.26f, 0.8f}, {1, 1, 1, 1}, 13.0f);
        DrawButton(sh, btnPhone, "HP / MISI", {0.12f, 0.44f, 0.24f, 0.85f}, {0.45f, 0.94f, 0.60f, 0.9f}, {1, 1, 1, 1}, 14.0f);
        DrawButton(sh, btnPause, "OPT", {0.10f, 0.12f, 0.16f, 0.80f}, {0.7f, 0.7f, 0.75f, 0.7f}, {1, 1, 1, 1}, 14.0f);

        // Arrest / Hands Up button when pursued at close range
        if (story.arrestPromptActive || story.wantedStars >= 1) {
            btnHandsUp = {scrW * 0.5f - 95.0f, scrH - 96.0f - safeB, scrW * 0.5f + 95.0f, scrH - 52.0f - safeB};
            Vec4 hCol = story.arrestPromptActive ? Vec4{0.86f, 0.22f, 0.18f, 0.94f} : Vec4{0.18f, 0.20f, 0.26f, 0.75f};
            DrawButton(sh, btnHandsUp, "HANDS UP (MENYERAH)", hCol, {0.98f, 0.82f, 0.28f, 1.0f}, {1, 1, 1, 1}, 14.0f);
        } else {
            btnHandsUp = {0, 0, 0, 0};
        }

        if (toastTimer > 0.0f && !toastMsg.empty()) {
            float tw = TextWidth(toastMsg, 17.0f);
            float tx = (scrW - tw) * 0.5f;
            PushQuad(tx - 16.0f, scrH * 0.22f, tx + tw + 16.0f, scrH * 0.22f + 34.0f, {0.04f, 0.05f, 0.08f, 0.86f});
            DrawText(sh, toastMsg, tx, scrH * 0.22f + 8.0f, 17.0f, {0.98f, 0.85f, 0.30f, 1.0f});
        }
        Flush(sh, false);
    }

private:
    void RenderPhoneMenu(const GLShader& sh, const GameStoryState& story, const SanVeyraWorld& world, const Actor* pl) {
        float px0 = scrW * 0.14f, px1 = scrW * 0.86f;
        float py0 = scrH * 0.10f, py1 = scrH * 0.88f;
        PushQuad(px0, py0, px1, py1, {0.05f, 0.06f, 0.09f, 0.95f});
        PushOutline(px0, py0, px1, py1, 2.5f, {0.94f, 0.76f, 0.26f, 1.0f});
        DrawText(sh, "LOS O'CONNERS NETWORK  |  2004 SAN VEYRA", px0 + 22.0f, py0 + 14.0f, 19.0f, {0.98f, 0.82f, 0.28f, 1.0f});

        btnCloseMenu = {px1 - 95.0f, py0 + 10.0f, px1 - 14.0f, py0 + 44.0f};
        DrawButton(sh, btnCloseMenu, "TUTUP", {0.72f, 0.14f, 0.16f, 0.95f}, {1, 1, 1, 0.5f}, {1, 1, 1, 1}, 14.0f);

        const char* tabs[4] = {"MISI & CERITA", "PROPERTI & GENG", "POLISI & SUAP", "GRAFIK & WAKTU"};
        float tabW = (px1 - px0 - 44.0f) / 4.0f;
        for (int i = 0; i < 4; ++i) {
            btnPhoneTab[i] = {px0 + 16.0f + i * tabW, py0 + 52.0f, px0 + 10.0f + (i + 1) * tabW, py0 + 88.0f};
            Vec4 tc = (phoneTab == i) ? Vec4{0.78f, 0.16f, 0.18f, 0.95f} : Vec4{0.12f, 0.14f, 0.20f, 0.90f};
            DrawButton(sh, btnPhoneTab[i], tabs[i], tc, {0.92f, 0.74f, 0.24f, 0.8f}, {1, 1, 1, 1}, 14.0f);
        }

        for (int i = 0; i < 8; ++i) btnPhoneAction[i] = {0, 0, 0, 0};

        float cy = py0 + 108.0f;
        if (phoneTab == 0) {
            if (const MissionDef* m = story.CurrentMission()) {
                DrawText(sh, m->chapterTitle, px0 + 24.0f, cy, 19.0f, {0.96f, 0.78f, 0.25f, 1.0f});
                DrawText(sh, std::string("Misi: ") + m->title, px0 + 24.0f, cy + 28.0f, 17.0f, {1, 1, 1, 1});
                DrawText(sh, m->objectiveText, px0 + 24.0f, cy + 56.0f, 15.0f, {0.82f, 0.86f, 0.92f, 1.0f});
                btnPhoneAction[0] = {px0 + 24.0f, cy + 96.0f, px0 + 280.0f, cy + 140.0f};
                DrawButton(sh, btnPhoneAction[0], story.missionActive ? "ULANGI BRIEFING MISI" : "MULAI MISI SEKARANG",
                           {0.16f, 0.56f, 0.28f, 0.95f}, {0.5f, 1.0f, 0.65f, 1.0f}, {1, 1, 1, 1}, 15.0f);
            }
            char st[160];
            std::snprintf(st, sizeof(st), "Loyalitas Tatang: %d%%   |   Korupsi: %d%%   |   Anggota Geng: %d",
                          story.tatangBond, story.corruption, story.gangRecruits);
            DrawText(sh, st, px0 + 24.0f, cy + 165.0f, 15.0f, {0.72f, 0.92f, 0.80f, 1.0f});
        } else if (phoneTab == 1) {
            for (size_t i = 0; i < std::min<size_t>(6, world.properties.size()); ++i) {
                const auto& pr = world.properties[i];
                float ry = cy + i * 44.0f;
                std::string stTag = pr.owned
                    ? (pr.isHideout ? ("Tier " + std::to_string(pr.tier)) : std::string("DIMILIKI"))
                    : ("$" + std::to_string(pr.price));
                char line[160];
                std::snprintf(line, sizeof(line), "%s  (%s | +$%d/mnt)", pr.name.c_str(),
                              stTag.c_str(), pr.incomePerMin);
                DrawText(sh, line, px0 + 24.0f, ry + 8.0f, 14.0f, pr.owned ? Vec4{0.4f, 0.95f, 0.55f, 1.0f} : Vec4{0.92f, 0.92f, 0.95f, 1.0f});
                btnPhoneAction[i] = {px1 - 210.0f, ry + 2.0f, px1 - 24.0f, ry + 36.0f};
                DrawButton(sh, btnPhoneAction[i], pr.owned ? (pr.isHideout ? "UPGRADE ($1200)" : "MILIKMU") : "BELI PROPERTI",
                           pr.owned ? Vec4{0.18f, 0.28f, 0.42f, 0.9f} : Vec4{0.72f, 0.50f, 0.12f, 0.92f},
                           {0.98f, 0.82f, 0.28f, 0.8f}, {1, 1, 1, 1}, 13.0f);
            }
            btnPhoneAction[6] = {px0 + 24.0f, py1 - 56.0f, px0 + 290.0f, py1 - 14.0f};
            DrawButton(sh, btnPhoneAction[6], "REKRUT HOMIE LOS O'CONNERS ($500)",
                       {0.68f, 0.16f, 0.18f, 0.95f}, {0.98f, 0.82f, 0.28f, 1.0f}, {1, 1, 1, 1}, 14.0f);
        } else if (phoneTab == 2) {
            char pbuf[160];
            std::snprintf(pbuf, sizeof(pbuf), "Wanted Level: %d Bintang   |   Bukti Detektif Morrison: %.0f%%", story.wantedStars, story.evidenceMeter);
            DrawText(sh, pbuf, px0 + 24.0f, cy, 17.0f, {0.98f, 0.48f, 0.48f, 1.0f});
            DrawText(sh, "Polisi Korup Wallace menerima suap untuk menghapus jejak radio & wanted star.", px0 + 24.0f, cy + 32.0f, 14.0f, {0.82f, 0.85f, 0.92f, 1.0f});
            int bCost = 400 + story.wantedStars * 350;
            btnPhoneAction[0] = {px0 + 24.0f, cy + 72.0f, px0 + 340.0f, cy + 116.0f};
            DrawButton(sh, btnPhoneAction[0], "SUAP OKNUM POLISI ($" + std::to_string(bCost) + ")",
                       {0.18f, 0.32f, 0.62f, 0.92f}, {0.5f, 0.8f, 1.0f, 1.0f}, {1, 1, 1, 1}, 15.0f);
            btnPhoneAction[1] = {px0 + 24.0f, cy + 132.0f, px0 + 340.0f, cy + 176.0f};
            DrawButton(sh, btnPhoneAction[1], "BELI KEVLAR ARMOR + AMMO ($600)",
                       {0.20f, 0.45f, 0.28f, 0.92f}, {0.5f, 1.0f, 0.65f, 1.0f}, {1, 1, 1, 1}, 15.0f);
        } else if (phoneTab == 3) {
            btnPhoneAction[0] = {px0 + 24.0f, cy + 12.0f, px0 + 330.0f, cy + 56.0f};
            DrawButton(sh, btnPhoneAction[0], graphicsQuality ? "GRAFIK: HIGH PBR + SHADOW" : "GRAFIK: PERFORMANCE",
                       {0.18f, 0.24f, 0.34f, 0.95f}, {0.94f, 0.76f, 0.26f, 1.0f}, {1, 1, 1, 1}, 15.0f);
            btnPhoneAction[1] = {px0 + 24.0f, cy + 74.0f, px0 + 330.0f, cy + 118.0f};
            DrawButton(sh, btnPhoneAction[1], "WAKTU: GOLDEN SUNSET 2004 (17:30)",
                       {0.58f, 0.32f, 0.14f, 0.95f}, {0.98f, 0.76f, 0.30f, 1.0f}, {1, 1, 1, 1}, 14.0f);
            btnPhoneAction[2] = {px0 + 24.0f, cy + 136.0f, px0 + 330.0f, cy + 180.0f};
            DrawButton(sh, btnPhoneAction[2], "WAKTU: MIDNIGHT NEON PURSUIT (23:00)",
                       {0.10f, 0.14f, 0.32f, 0.95f}, {0.42f, 0.66f, 1.0f, 1.0f}, {1, 1, 1, 1}, 14.0f);
            btnPhoneAction[3] = {px0 + 24.0f, cy + 198.0f, px0 + 330.0f, cy + 242.0f};
            DrawButton(sh, btnPhoneAction[3], "KEMBALI KE MAIN MENU",
                       {0.64f, 0.14f, 0.16f, 0.95f}, {1, 1, 1, 0.5f}, {1, 1, 1, 1}, 15.0f);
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
                PushQuad(cx, y, cx + gw, y + pxH, col, u0, v0, u1, v1);
            }
            cx += adv;
        }
    }
};

} // namespace hu
