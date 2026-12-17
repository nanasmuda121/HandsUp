#include <android_native_app_glue.h>
#include <android/native_window.h>
#include <android/asset_manager.h>
#include <android/log.h>
#include <jni.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>

#include "hu_math.hpp"
#include "hu_gltf.hpp"
#include "hu_assets.hpp"
#include "hu_shaders.hpp"
#include "hu_audio.hpp"
#include "hu_world.hpp"
#include "hu_story.hpp"
#include "hu_entities.hpp"
#include "hu_city_batch.hpp"
#include "hu_ui.hpp"

#include <chrono>
#include <mutex>
#include <queue>
#include <vector>
#include <string>
#include <cmath>
#include <algorithm>

using namespace hu;

namespace {
    struct TextMsg { int tag; std::string val; };
    std::mutex g_msgMtx;
    std::queue<TextMsg> g_msgQueue;

    struct SimpleMesh {
        GLuint vao = 0, vbo = 0, ebo = 0;
        GLsizei count = 0;
        void Destroy() {
            if (ebo) { glDeleteBuffers(1, &ebo); ebo = 0; }
            if (vbo) { glDeleteBuffers(1, &vbo); vbo = 0; }
            if (vao) { glDeleteVertexArrays(1, &vao); vao = 0; }
            count = 0;
        }
        void Upload(const std::vector<StaticVert>& v, const std::vector<uint32_t>& idx) {
            Destroy();
            if (v.empty() || idx.empty()) return;
            glGenVertexArrays(1, &vao);
            glGenBuffers(1, &vbo);
            glGenBuffers(1, &ebo);
            glBindVertexArray(vao);
            glBindBuffer(GL_ARRAY_BUFFER, vbo);
            glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(StaticVert), v.data(), GL_STATIC_DRAW);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * sizeof(uint32_t), idx.data(), GL_STATIC_DRAW);
            glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(StaticVert), (void*)offsetof(StaticVert, pos));
            glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(StaticVert), (void*)offsetof(StaticVert, nrm));
            glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(StaticVert), (void*)offsetof(StaticVert, tan));
            glEnableVertexAttribArray(3); glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(StaticVert), (void*)offsetof(StaticVert, uv));
            glEnableVertexAttribArray(4); glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(StaticVert), (void*)offsetof(StaticVert, col));
            glBindVertexArray(0);
            count = static_cast<GLsizei>(idx.size());
        }
        void Draw() const {
            if (!vao || count <= 0) return;
            glBindVertexArray(vao);
            glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_INT, nullptr);
        }
    };

    void AppendBox(std::vector<StaticVert>& v, std::vector<uint32_t>& idx, Vec3 c, Vec3 h, Vec4 col) {
        uint32_t base = uint32_t(v.size());
        const Vec3 norms[6] = {{0,0,1},{0,0,-1},{1,0,0},{-1,0,0},{0,1,0},{0,-1,0}};
        const Vec3 signs[6][4] = {
            {{-1,-1, 1},{ 1,-1, 1},{ 1, 1, 1},{-1, 1, 1}},
            {{ 1,-1,-1},{-1,-1,-1},{-1, 1,-1},{ 1, 1,-1}},
            {{ 1,-1, 1},{ 1,-1,-1},{ 1, 1,-1},{ 1, 1, 1}},
            {{-1,-1,-1},{-1,-1, 1},{-1, 1, 1},{-1, 1,-1}},
            {{-1, 1, 1},{ 1, 1, 1},{ 1, 1,-1},{-1, 1,-1}},
            {{-1,-1,-1},{ 1,-1,-1},{ 1,-1, 1},{-1,-1, 1}},
        };
        for (int f = 0; f < 6; ++f) {
            uint32_t b = base + uint32_t(f * 4);
            for (int k = 0; k < 4; ++k) {
                Vec3 p{c.x + signs[f][k].x * h.x, c.y + signs[f][k].y * h.y, c.z + signs[f][k].z * h.z};
                v.push_back({p, norms[f], {1, 0, 0, 1}, {float(k == 1 || k == 2), float(k >= 2)}, col});
            }
            idx.push_back(b); idx.push_back(b + 1); idx.push_back(b + 2);
            idx.push_back(b); idx.push_back(b + 2); idx.push_back(b + 3);
        }
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_nanasmuda_handsup_HandsUpActivity_nativeOnTextResult(JNIEnv* env, jclass, jint tag, jstring val) {
    if (!val) return;
    const char* s = env->GetStringUTFChars(val, nullptr);
    std::string str = s ? s : "";
    if (s) env->ReleaseStringUTFChars(val, s);
    std::lock_guard<std::mutex> lk(g_msgMtx);
    g_msgQueue.push({tag, str});
}

class HandsUpApp {
public:
    android_app* app = nullptr;
    JNIEnv* env = nullptr;
    jmethodID midVib = nullptr, midSafe = nullptr, midAtlas = nullptr, midQuit = nullptr, midDensity = nullptr;

    EGLDisplay display = EGL_NO_DISPLAY;
    EGLSurface surface = EGL_NO_SURFACE;
    EGLContext context = EGL_NO_CONTEXT;
    int winW = 1280, winH = 720;
    float displayDensity = 2.0f;

    GLuint shadowFbo = 0, shadowTex = 0;
    bool hasShadowFbo = false;
    static constexpr int kShadowSize = 768;

    GLuint sceneFbo = 0, sceneTex = 0, sceneDepthRbo = 0;
    int sceneW = 0, sceneH = 0;

    GLuint skyVao = 0, skyVbo = 0;
    GLuint fxVao = 0, fxVbo = 0;

    // Signature character accessories & street base ground
    SimpleMesh groundMesh, shadesMesh, chainMesh, beanieMesh, badgeMesh, capMesh, bandanaMesh, beaconMesh;

    ShaderBank shaders;
    WorldAssetBank worldBank;
    CharAssetBank charBank;
    CityBatchSystem cityBatch;
    AudioEngine audio;
    SanVeyraWorld world;
    GameStoryState story;
    EntityManager entities;
    GameUI ui;
    TouchInputState touch;

    float camYaw = 0.0f;
    float camPitch = 0.28f;
    Vec3 camPos{0, 5, -10};
    Vec3 camTarget{0, 1.5f, 0};
    float globalTime = 0.0f;
    float lastFrameDt = 0.016f;
    float incomeTimer = 0.0f;
    bool assetsLoaded = false;

    void AttachJNI() {
        if (!app || !app->activity || !app->activity->vm) return;
        app->activity->vm->AttachCurrentThread(&env, nullptr);
        jobject obj = app->activity->clazz;
        jclass cls = env->GetObjectClass(obj);
        midVib = env->GetMethodID(cls, "vibrateMs", "(I)V");
        midSafe = env->GetMethodID(cls, "getSafeInsets", "()[I");
        midQuit = env->GetMethodID(cls, "quitApp", "()V");
        midAtlas = env->GetMethodID(cls, "buildFontAtlas", "([F)[B");
        midDensity = env->GetMethodID(cls, "getDisplayDensity", "()F");
        env->DeleteLocalRef(cls);
    }

    void Vibrate(int ms) {
        if (env && app && app->activity && midVib) env->CallVoidMethod(app->activity->clazz, midVib, ms);
    }

    void RefreshDisplayMetrics() {
        if (!env || !app || !app->activity) return;
        if (midSafe) {
            jintArray arr = (jintArray)env->CallObjectMethod(app->activity->clazz, midSafe);
            if (arr) {
                jint* p = env->GetIntArrayElements(arr, nullptr);
                if (p) {
                    ui.safeL = float(p[0]); ui.safeT = float(p[1]);
                    ui.safeR = float(p[2]); ui.safeB = float(p[3]);
                    env->ReleaseIntArrayElements(arr, p, JNI_ABORT);
                }
                env->DeleteLocalRef(arr);
            }
        }
        if (midDensity) {
            float d = env->CallFloatMethod(app->activity->clazz, midDensity);
            if (d > 0.5f && d < 8.0f) displayDensity = d;
        }
        if (display != EGL_NO_DISPLAY && surface != EGL_NO_SURFACE) {
            eglQuerySurface(display, surface, EGL_WIDTH, &winW);
            eglQuerySurface(display, surface, EGL_HEIGHT, &winH);
        }
    }

    void DestroySceneFbo() {
        if (sceneFbo) { glDeleteFramebuffers(1, &sceneFbo); sceneFbo = 0; }
        if (sceneTex) { glDeleteTextures(1, &sceneTex); sceneTex = 0; }
        if (sceneDepthRbo) { glDeleteRenderbuffers(1, &sceneDepthRbo); sceneDepthRbo = 0; }
        sceneW = 0; sceneH = 0;
    }

    bool EnsureSceneFbo(float scale) {
        int wantW = std::max(320, int(winW * scale + 0.5f));
        int wantH = std::max(240, int(winH * scale + 0.5f));
        if (sceneFbo && sceneW == wantW && sceneH == wantH) return true;
        DestroySceneFbo();
        sceneW = wantW;
        sceneH = wantH;
        glGenFramebuffers(1, &sceneFbo);
        glGenTextures(1, &sceneTex);
        glBindTexture(GL_TEXTURE_2D, sceneTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, sceneW, sceneH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        glGenRenderbuffers(1, &sceneDepthRbo);
        glBindRenderbuffer(GL_RENDERBUFFER, sceneDepthRbo);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, sceneW, sceneH);

        glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sceneTex, 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, sceneDepthRbo);
        bool ok = (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        if (!ok) DestroySceneFbo();
        return ok;
    }

    bool LoadAssetBytes(const char* name, std::vector<uint8_t>& out) {
        if (!app || !app->activity || !app->activity->assetManager) return false;
        AAsset* a = AAssetManager_open(app->activity->assetManager, name, AASSET_MODE_BUFFER);
        if (!a) return false;
        size_t sz = size_t(AAsset_getLength(a));
        out.resize(sz);
        int rd = AAsset_read(a, out.data(), sz);
        AAsset_close(a);
        return rd == int(sz);
    }

    bool InitEGL() {
        display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (display == EGL_NO_DISPLAY || !eglInitialize(display, nullptr, nullptr)) return false;
        const EGLint cfgAttribs[] = {
            EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
            EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
            EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
            EGL_DEPTH_SIZE, 24,
            EGL_NONE
        };
        EGLConfig cfg = nullptr;
        EGLint nCfg = 0;
        if (!eglChooseConfig(display, cfgAttribs, &cfg, 1, &nCfg) || nCfg == 0) return false;
        surface = eglCreateWindowSurface(display, cfg, app->window, nullptr);
        const EGLint ctxAttribs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
        context = eglCreateContext(display, cfg, EGL_NO_CONTEXT, ctxAttribs);
        if (surface == EGL_NO_SURFACE || context == EGL_NO_CONTEXT) return false;
        if (!eglMakeCurrent(display, surface, surface, context)) return false;
        eglQuerySurface(display, surface, EGL_WIDTH, &winW);
        eglQuerySurface(display, surface, EGL_HEIGHT, &winH);
        eglSwapInterval(display, 1);
        return true;
    }

    void TermEGL() {
        if (display != EGL_NO_DISPLAY) {
            eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            if (context != EGL_NO_CONTEXT) eglDestroyContext(display, context);
            if (surface != EGL_NO_SURFACE) eglDestroySurface(display, surface);
            eglTerminate(display);
        }
        display = EGL_NO_DISPLAY; surface = EGL_NO_SURFACE; context = EGL_NO_CONTEXT;
    }

    void InitGLResources() {
        shaders.CompileAll();

        // Shadow Map (768x768 mobile balanced crispness)
        glGenFramebuffers(1, &shadowFbo);
        glGenTextures(1, &shadowTex);
        glBindTexture(GL_TEXTURE_2D, shadowTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, kShadowSize, kShadowSize, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowTex, 0);
        hasShadowFbo = (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);

        // Sky fullscreen quad
        const float skyQ[] = {-1,-1, 1,-1, 1,1, -1,-1, 1,1, -1,1};
        glGenVertexArrays(1, &skyVao);
        glGenBuffers(1, &skyVbo);
        glBindVertexArray(skyVao);
        glBindBuffer(GL_ARRAY_BUFFER, skyVbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(skyQ), skyQ, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8, (void*)0);
        glBindVertexArray(0);

        // FX dynamic buffer
        glGenVertexArrays(1, &fxVao);
        glGenBuffers(1, &fxVbo);
        glBindVertexArray(fxVao);
        glBindBuffer(GL_ARRAY_BUFFER, fxVbo);
        glBufferData(GL_ARRAY_BUFFER, 32768, nullptr, GL_DYNAMIC_DRAW);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 36, (void*)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 36, (void*)12);
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 36, (void*)20);
        glBindVertexArray(0);

        // Font Atlas 2048x1024 from Android Java Paint (razor-sharp HD text at any DPI)
        if (env && midAtlas) {
            jfloatArray jMet = env->NewFloatArray(128 * 6);
            jbyteArray jBmp = (jbyteArray)env->CallObjectMethod(app->activity->clazz, midAtlas, jMet);
            if (jBmp && jMet) {
                float metrics[128 * 6]{};
                env->GetFloatArrayRegion(jMet, 0, 128 * 6, metrics);
                std::vector<uint8_t> px(2048 * 1024 * 4);
                env->GetByteArrayRegion(jBmp, 0, jsize(px.size()), reinterpret_cast<jbyte*>(px.data()));
                GLuint ftex = UploadGLTex(2048, 1024, 4, px.data(), false);
                ui.Init(ftex, metrics,
                        " !\"#$%&'()*+,-./0123456789:;<=>?@"
                        "ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`"
                        "abcdefghijklmnopqrstuvwxyz{|}~");
            }
            if (jMet) env->DeleteLocalRef(jMet);
            if (jBmp) env->DeleteLocalRef(jBmp);
        }

        // Ground asphalt base plate under San Veyra
        {
            std::vector<StaticVert> v;
            std::vector<uint32_t> idx;
            AppendBox(v, idx, {0, -0.25f, 0}, {190.0f, 0.24f, 190.0f}, {0.13f, 0.14f, 0.16f, 1.0f});
            groundMesh.Upload(v, idx);
        }
        // Character signature accessories (bone-attached!)
        {
            std::vector<StaticVert> v; std::vector<uint32_t> idx;
            AppendBox(v, idx, {0, 0.03f, 0.105f}, {0.068f, 0.018f, 0.015f}, {0.05f, 0.05f, 0.07f, 1.0f});
            shadesMesh.Upload(v, idx);
        }
        {
            std::vector<StaticVert> v; std::vector<uint32_t> idx;
            AppendBox(v, idx, {0, 0.06f, 0.085f}, {0.085f, 0.016f, 0.025f}, {0.95f, 0.78f, 0.22f, 1.0f});
            chainMesh.Upload(v, idx);
        }
        {
            std::vector<StaticVert> v; std::vector<uint32_t> idx;
            AppendBox(v, idx, {0, 0.13f, -0.01f}, {0.102f, 0.055f, 0.115f}, {0.10f, 0.14f, 0.12f, 1.0f});
            beanieMesh.Upload(v, idx);
        }
        {
            std::vector<StaticVert> v; std::vector<uint32_t> idx;
            AppendBox(v, idx, {0.08f, 0.04f, 0.115f}, {0.025f, 0.032f, 0.010f}, {0.94f, 0.80f, 0.24f, 1.0f});
            badgeMesh.Upload(v, idx);
        }
        {
            std::vector<StaticVert> v; std::vector<uint32_t> idx;
            AppendBox(v, idx, {0, 0.13f, 0.01f}, {0.108f, 0.040f, 0.125f}, {0.08f, 0.12f, 0.24f, 1.0f});
            AppendBox(v, idx, {0, 0.105f, 0.11f}, {0.095f, 0.008f, 0.045f}, {0.05f, 0.05f, 0.06f, 1.0f});
            capMesh.Upload(v, idx);
        }
        {
            std::vector<StaticVert> v; std::vector<uint32_t> idx;
            AppendBox(v, idx, {0, 0.115f, 0.0f}, {0.102f, 0.032f, 0.112f}, {0.12f, 0.34f, 0.85f, 1.0f});
            bandanaMesh.Upload(v, idx);
        }
        {
            std::vector<StaticVert> v; std::vector<uint32_t> idx;
            AppendBox(v, idx, {0, 1.5f, 0}, {0.35f, 1.5f, 0.35f}, {0.98f, 0.78f, 0.20f, 0.85f});
            beaconMesh.Upload(v, idx);
        }

        if (!assetsLoaded) {
            std::vector<uint8_t> buf;
            if (LoadAssetBytes("handsup_world.hupk", buf)) worldBank.LoadFromMemory(buf.data(), buf.size(), true);
            if (LoadAssetBytes("handsup_chars.hupk", buf)) charBank.LoadCharsFromMemory(buf.data(), buf.size());
            if (LoadAssetBytes("handsup_anims.huan", buf)) charBank.LoadAnimsFromMemory(buf.data(), buf.size());
            audio.Init();
            if (LoadAssetBytes("handsup_audio.huau", buf)) audio.LoadPack(buf.data(), buf.size());

            world.Build(&worldBank);
            cityBatch.Build(world, worldBank);
            worldBank.ReleaseStaticCpuAndBatchedGpu();

            story.Init(world);
            entities.ResetWorld(world, story);
            assetsLoaded = true;
            __android_log_print(ANDROID_LOG_INFO, "HandsUp", "Loaded %zu models, %zu city chunks, %zu chars, %zu clips",
                                worldBank.models.size(), cityBatch.chunks.size(), charBank.chars.size(), charBank.clips.size());
        }
        RefreshDisplayMetrics();
        ui.Begin(float(winW), float(winH), displayDensity, ui.safeL, ui.safeT, ui.safeR, ui.safeB);
        ui.ComputeMainMenuLayout();
    }

    void DestroyGLResources() {
        groundMesh.Destroy(); shadesMesh.Destroy(); chainMesh.Destroy();
        beanieMesh.Destroy(); badgeMesh.Destroy(); capMesh.Destroy();
        bandanaMesh.Destroy(); beaconMesh.Destroy();
        DestroySceneFbo();
        if (shadowFbo) { glDeleteFramebuffers(1, &shadowFbo); shadowFbo = 0; }
        if (shadowTex) { glDeleteTextures(1, &shadowTex); shadowTex = 0; }
        if (skyVao) { glDeleteVertexArrays(1, &skyVao); skyVao = 0; }
        if (skyVbo) { glDeleteBuffers(1, &skyVbo); skyVbo = 0; }
        if (fxVao) { glDeleteVertexArrays(1, &fxVao); fxVao = 0; }
        if (fxVbo) { glDeleteBuffers(1, &fxVbo); fxVbo = 0; }
        ui.Destroy();
        cityBatch.Destroy();
        worldBank.Destroy();
        charBank.Destroy();
        shaders.DestroyAll();
        audio.Destroy();
        assetsLoaded = false;
    }

    void HandleTouchEvent(AInputEvent* ev) {
        if (AInputEvent_getType(ev) != AINPUT_EVENT_TYPE_MOTION) return;
        int action = AMotionEvent_getAction(ev);
        int masked = action & AMOTION_EVENT_ACTION_MASK;
        int pIdx = (action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;
        int ptrId = AMotionEvent_getPointerId(ev, pIdx);
        float px = AMotionEvent_getX(ev, pIdx);
        float py = AMotionEvent_getY(ev, pIdx);
        float pad = 6.0f * ui.dp;

        if (masked == AMOTION_EVENT_ACTION_DOWN || masked == AMOTION_EVENT_ACTION_POINTER_DOWN) {
            if (ui.inMainMenu) {
                if (ui.btnStartNew.Hit(px, py, pad)) {
                    ui.inMainMenu = false;
                    story.Init(world);
                    entities.ResetWorld(world, story);
                    story.StartMission(0);
                    audio.Play("radio", 0.7f);
                    Vibrate(25);
                } else if (ui.btnStartFree.Hit(px, py, pad)) {
                    ui.inMainMenu = false;
                    story.Init(world);
                    entities.ResetWorld(world, story);
                    ui.ShowToast("San Veyra Free Roam - Buka HP untuk mulai Misi!");
                }
                return;
            }
            if (story.inCutscene) {
                if (ui.btnCutsceneSkip.Hit(px, py, pad)) {
                    story.inCutscene = false;
                    story.cutsceneCursor = story.cutsceneLines.size();
                    if (const MissionDef* m = story.CurrentMission()) entities.SpawnMissionSquad(*m);
                    Vibrate(15);
                } else if (ui.btnCutsceneNext.Hit(px, py, pad)) {
                    story.AdvanceCutscene();
                    if (!story.inCutscene) {
                        if (const MissionDef* m = story.CurrentMission()) entities.SpawnMissionSquad(*m);
                    }
                }
                return;
            }
            if (story.awaitingFinalChoice) {
                if (ui.btnEndingChoice[0].Hit(px, py, pad)) { story.TriggerEnding(EndingId::THE_KING); audio.Play("mission_pass"); }
                else if (ui.btnEndingChoice[1].Hit(px, py, pad)) { story.TriggerEnding(EndingId::BROTHERS); audio.Play("mission_pass"); }
                else if (ui.btnEndingChoice[2].Hit(px, py, pad)) { story.TriggerEnding(EndingId::BEHIND_BARS); audio.Play("cuff_arrest"); }
                else if (ui.btnEndingChoice[3].Hit(px, py, pad)) { story.TriggerEnding(EndingId::NO_MERCY); audio.Play("wanted_up"); }
                return;
            }
            if (ui.showPhoneMenu) {
                HandlePhoneTouch(px, py);
                return;
            }

            if (ui.btnPhone.Hit(px, py, pad)) { ui.showPhoneMenu = true; audio.Play("radio", 0.4f); Vibrate(10); return; }
            if (ui.btnPause.Hit(px, py, pad)) { ui.showPhoneMenu = true; ui.phoneTab = 3; Vibrate(10); return; }
            if (ui.btnWeapon.Hit(px, py, pad)) { touch.nextWeaponPressed = true; Vibrate(10); return; }
            if (ui.btnEnterCar.Hit(px, py, pad)) { touch.enterCarPressed = true; Vibrate(15); return; }
            if (ui.btnHandsUp.Hit(px, py, pad)) { touch.handsUpPressed = true; Vibrate(15); return; }

            Actor* pl = entities.Player();
            bool inCar = (pl && pl->vehicleIdx >= 0);

            if (ui.btnFire.Hit(px, py, pad * 1.35f)) {
                touch.fireHeld = true;
                touch.firePtr = ptrId;
                touch.fireLast = {px, py};
                Vibrate(10);
                return;
            }
            if (ui.btnAim.Hit(px, py, pad * 1.25f)) {
                touch.aimHeld = true;
                touch.aimPtr = ptrId;
                touch.aimLast = {px, py};
                Vibrate(10);
                return;
            }
            if (ui.btnJump.Hit(px, py, pad)) {
                if (inCar) {
                    touch.brakeHeld = true;
                    touch.brakePtr = ptrId;
                } else {
                    touch.jumpPressed = true;
                }
                Vibrate(10);
                return;
            }
            if (ui.btnSprint.Hit(px, py, pad)) {
                if (inCar) {
                    Vehicle& v = entities.vehicles[pl->vehicleIdx];
                    if (v.isPolice) {
                        v.sirenOn = !v.sirenOn;
                        audio.Play("radio", 0.5f);
                    }
                } else {
                    touch.sprintHeld = !touch.sprintHeld;
                }
                Vibrate(10);
                return;
            }

            if (px < float(winW) * 0.42f) {
                touch.moveActive = true;
                touch.movePtr = ptrId;
                float dDef = (Vec2{px, py} - ui.padDefaultCenter).Len();
                touch.moveOrigin = (dDef <= ui.padRadius * 1.45f) ? ui.padDefaultCenter : Vec2{px, py};
                touch.moveCur = {px, py};
                UpdateMoveAxis();
            } else {
                touch.lookActive = true;
                touch.lookPtr = ptrId;
                touch.lookLast = {px, py};
            }
        } else if (masked == AMOTION_EVENT_ACTION_MOVE) {
            size_t cnt = AMotionEvent_getPointerCount(ev);
            for (size_t i = 0; i < cnt; ++i) {
                int pid = AMotionEvent_getPointerId(ev, i);
                float mx = AMotionEvent_getX(ev, i);
                float my = AMotionEvent_getY(ev, i);
                if (touch.moveActive && pid == touch.movePtr) {
                    touch.moveCur = {mx, my};
                    UpdateMoveAxis();
                } else if (touch.lookActive && pid == touch.lookPtr) {
                    touch.lookDelta.x += (mx - touch.lookLast.x);
                    touch.lookDelta.y += (my - touch.lookLast.y);
                    touch.lookLast = {mx, my};
                } else if (touch.fireHeld && pid == touch.firePtr) {
                    // Mobile TPS Aim-While-Firing!
                    Actor* pl = entities.Player();
                    if (!pl || pl->vehicleIdx < 0) {
                        touch.lookDelta.x += (mx - touch.fireLast.x);
                        touch.lookDelta.y += (my - touch.fireLast.y);
                    }
                    touch.fireLast = {mx, my};
                } else if (touch.aimHeld && pid == touch.aimPtr) {
                    touch.lookDelta.x += (mx - touch.aimLast.x);
                    touch.lookDelta.y += (my - touch.aimLast.y);
                    touch.aimLast = {mx, my};
                }
            }
        } else if (masked == AMOTION_EVENT_ACTION_UP || masked == AMOTION_EVENT_ACTION_POINTER_UP || masked == AMOTION_EVENT_ACTION_CANCEL) {
            if (masked == AMOTION_EVENT_ACTION_CANCEL) {
                touch.moveActive = false; touch.movePtr = -1; touch.moveAxis = {0, 0};
                touch.lookActive = false; touch.lookPtr = -1;
                touch.fireHeld = false; touch.firePtr = -1;
                touch.aimHeld = false; touch.aimPtr = -1;
                touch.brakeHeld = false; touch.brakePtr = -1;
            } else {
                if (touch.moveActive && ptrId == touch.movePtr) {
                    touch.moveActive = false; touch.movePtr = -1; touch.moveAxis = {0, 0};
                }
                if (touch.lookActive && ptrId == touch.lookPtr) {
                    touch.lookActive = false; touch.lookPtr = -1;
                }
                if (touch.fireHeld && ptrId == touch.firePtr) {
                    touch.fireHeld = false; touch.firePtr = -1;
                }
                if (touch.aimHeld && ptrId == touch.aimPtr) {
                    touch.aimHeld = false; touch.aimPtr = -1;
                }
                if (touch.brakeHeld && ptrId == touch.brakePtr) {
                    touch.brakeHeld = false; touch.brakePtr = -1;
                }
            }
        }
    }

    void UpdateMoveAxis() {
        float r = std::max(32.0f, ui.padDragRadius);
        Vec2 d = touch.moveCur - touch.moveOrigin;
        float l = d.Len();
        if (l > r) d = d * (r / l);
        touch.moveAxis = d * (1.0f / r);
    }

    void HandlePhoneTouch(float px, float py) {
        float pad = 5.0f * ui.dp;
        if (ui.btnCloseMenu.Hit(px, py, pad)) { ui.showPhoneMenu = false; return; }
        for (int i = 0; i < 4; ++i) {
            if (ui.btnPhoneTab[i].Hit(px, py, pad)) { ui.phoneTab = i; return; }
        }
        if (ui.phoneTab == 0 && ui.btnPhoneAction[0].Hit(px, py, pad)) {
            story.StartMission(story.missionIdx);
            ui.showPhoneMenu = false;
            return;
        }
        if (ui.phoneTab == 1) {
            for (size_t i = 0; i < std::min<size_t>(6, world.properties.size()); ++i) {
                if (ui.btnPhoneAction[i].Hit(px, py, pad)) {
                    auto& pr = world.properties[i];
                    if (!pr.owned && story.cash >= pr.price) {
                        story.cash -= pr.price;
                        pr.owned = true;
                        story.respect += 15;
                        audio.Play("cash", 0.9f);
                        ui.ShowToast("Properti dibeli: " + pr.name);
                    } else if (pr.owned && pr.isHideout && pr.tier < 3 && story.cash >= 1200) {
                        story.cash -= 1200;
                        pr.tier++;
                        pr.incomePerMin += 250;
                        audio.Play("cash", 0.9f);
                        ui.ShowToast("Markas Los O'conners di-upgrade ke Tier " + std::to_string(pr.tier));
                    } else {
                        ui.ShowToast("Uang tidak cukup!");
                    }
                    return;
                }
            }
            if (ui.btnPhoneAction[6].Hit(px, py, pad)) {
                if (story.cash >= 500 && story.gangRecruits < 10) {
                    story.cash -= 500;
                    story.gangRecruits++;
                    Actor* pl = entities.Player();
                    if (pl) {
                        Actor g;
                        g.id = entities.nextId++;
                        g.role = ActorRole::ALLY_GANG;
                        g.charId = (story.gangRecruits % 2) ? "loc_1" : "loc_2";
                        g.name = "Los O'conners Homie";
                        g.pos = pl->pos + Vec3{2.5f, 0, 2.5f};
                        g.homePos = g.pos;
                        g.hp = g.maxHp = 120.0f;
                        g.weapon = WeaponId::UZI;
                        entities.actors.push_back(g);
                    }
                    audio.Play("cash", 0.8f);
                    ui.ShowToast("Anggota baru Los O'conners direkrut!");
                }
                return;
            }
        }
        if (ui.phoneTab == 2) {
            if (ui.btnPhoneAction[0].Hit(px, py, pad)) {
                if (story.TryBribeCorruptPolice()) {
                    audio.Play("radio", 0.9f);
                    ui.ShowToast("Polisi korup menghapus buronanmu!");
                } else {
                    ui.ShowToast("Gagal suap (perlu bintang aktif & uang cukup).");
                }
            } else if (ui.btnPhoneAction[1].Hit(px, py, pad)) {
                if (story.cash >= 600 && entities.Player()) {
                    story.cash -= 600;
                    entities.Player()->armor = 100.0f;
                    entities.Player()->hp = entities.Player()->maxHp;
                    for (int w = 2; w < int(WeaponId::COUNT); ++w) {
                        if (story.unlockedWeapons[w]) story.ammo[w] = std::min(kWeapons[w].maxAmmo, story.ammo[w] + 60);
                    }
                    audio.Play("cash", 0.8f);
                    ui.ShowToast("Kevlar & Amunisi penuh!");
                }
            }
        }
        if (ui.phoneTab == 3) {
            if (ui.btnPhoneAction[0].Hit(px, py, pad)) {
                ui.graphicsQuality = 1 - ui.graphicsQuality;
                ui.ShowToast(ui.graphicsQuality ? "Grafik: HIGH PBR" : "Grafik: SMOOTH 60 FPS", 1.8f);
            } else if (ui.btnPhoneAction[1].Hit(px, py, pad)) {
                ui.camSensIdx = (ui.camSensIdx + 1) % 3;
            } else if (ui.btnPhoneAction[2].Hit(px, py, pad)) {
                ui.timeOfDay = 17.6f;
            } else if (ui.btnPhoneAction[3].Hit(px, py, pad)) {
                ui.timeOfDay = 23.0f;
            } else if (ui.btnPhoneAction[4].Hit(px, py, pad)) {
                ui.showFps = !ui.showFps;
            } else if (ui.btnPhoneAction[5].Hit(px, py, pad)) {
                ui.showPhoneMenu = false; ui.inMainMenu = true;
            }
        }
    }

    int FindBestAimTarget(const Actor& pl, const Vec3& cPos, const Vec3& cFwd) const {
        int best = -1;
        float bestScore = 0.92f; // ~23 deg magnetic aim cone
        for (size_t i = 1; i < entities.actors.size(); ++i) {
            const Actor& a = entities.actors[i];
            if (!a.alive || a.role == ActorRole::ALLY_TATANG || a.role == ActorRole::ALLY_GANG) continue;
            if (a.role == ActorRole::CIVILIAN && !a.hostile) continue;
            Vec3 toP = a.pos - pl.pos;
            if (toP.LenSq() > 42.0f * 42.0f) continue;
            Vec3 toCam = (a.pos + Vec3{0, 1.15f, 0} - cPos).Normalized();
            float dp = toCam.Dot(cFwd);
            if (dp > bestScore) {
                bestScore = dp;
                best = int(i);
            }
        }
        return best;
    }

    void StepSimulation(float dt) {
        globalTime += dt;
        lastFrameDt = dt;
        if (dt > 0.0005f) {
            ui.currentFps = LerpF(ui.currentFps, 1.0f / dt, ClampF(dt * 4.0f, 0.01f, 0.25f));
        }
        if (ui.toastTimer > 0.0f) ui.toastTimer -= dt;

        // Camera orbit from touch drag (with adjustable sensitivity!)
        if (std::abs(touch.lookDelta.x) > 0.01f || std::abs(touch.lookDelta.y) > 0.01f) {
            float sens = ui.CamSensitivity();
            camYaw -= touch.lookDelta.x * sens;
            camPitch = ClampF(camPitch + touch.lookDelta.y * (sens * 0.82f), -0.15f, 0.78f);
            touch.lookDelta = {0, 0};
        }

        if (ui.inMainMenu) {
            // Cinematic orbit around downtown San Veyra / El Barrio
            camYaw += dt * 0.14f;
            camTarget = {-20.0f, 4.0f, 20.0f};
            camPos = camTarget + Vec3{std::sin(camYaw) * 52.0f, 18.0f, std::cos(camYaw) * 52.0f};
            audio.SetContinuous(0.0f, 1.0f, 0.0f, 0.45f);
            return;
        }

        if (story.inCutscene || story.awaitingFinalChoice || ui.showPhoneMenu) {
            UpdateCutsceneActors(dt);
            audio.SetContinuous(0.0f, 1.0f, 0.0f, 0.30f);
            return;
        }

        Actor* pl = entities.Player();
        if (!pl) return;

        // Passive business income every 15s
        incomeTimer += dt;
        if (incomeTimer >= 15.0f) {
            incomeTimer = 0.0f;
            int tot = 0;
            for (const auto& pr : world.properties) if (pr.owned) tot += pr.incomePerMin / 4;
            if (tot > 0) story.cash += tot;
        }

        // Cycle weapons
        if (touch.nextWeaponPressed) {
            touch.nextWeaponPressed = false;
            int cur = int(pl->weapon);
            for (int k = 1; k <= int(WeaponId::COUNT); ++k) {
                int nxt = (cur + k) % int(WeaponId::COUNT);
                if (story.unlockedWeapons[nxt]) {
                    pl->weapon = static_cast<WeaponId>(nxt);
                    story.currentWeapon = pl->weapon;
                    ui.ShowToast(std::string("Senjata: ") + kWeapons[nxt].name, 1.8f);
                    break;
                }
            }
        }

        // Enter / Exit nearest vehicle
        if (touch.enterCarPressed) {
            touch.enterCarPressed = false;
            if (pl->vehicleIdx >= 0) {
                Vehicle& v = entities.vehicles[pl->vehicleIdx];
                v.driverActorIdx = -1;
                v.sirenOn = false;
                pl->pos = world.ResolveCollision(v.pos + Vec3{-std::cos(v.yaw) * 2.1f, 0, std::sin(v.yaw) * 2.1f}, 0.55f);
                pl->vehicleIdx = -1;
                pl->SetClip("idle");
                touch.fireHeld = false; touch.brakeHeld = false; touch.aimHeld = false;
                touch.firePtr = -1; touch.brakePtr = -1; touch.aimPtr = -1;
                audio.Play("door_slam", 0.8f);
            } else {
                int best = -1; float bestD = 4.6f;
                for (size_t i = 0; i < entities.vehicles.size(); ++i) {
                    float d = (entities.vehicles[i].pos - pl->pos).Len();
                    if (d < bestD) { bestD = d; best = int(i); }
                }
                if (best >= 0) {
                    Vehicle& v = entities.vehicles[best];
                    v.driverActorIdx = 0;
                    pl->vehicleIdx = best;
                    pl->SetClip("drive");
                    touch.fireHeld = false; touch.brakeHeld = false; touch.aimHeld = false;
                    touch.firePtr = -1; touch.brakePtr = -1; touch.aimPtr = -1;
                    audio.Play("door_slam", 0.8f);
                    if (v.isPolice) {
                        v.sirenOn = true;
                        story.AddCrimeHeat(2, 6.0f, "DISPATCH: Suspect stole a San Veyra PD cruiser!");
                    }
                }
            }
        }

        // Surrender / Hands Up!
        if (touch.handsUpPressed) {
            touch.handsUpPressed = false;
            if (pl->vehicleIdx < 0 && story.wantedStars > 0) {
                pl->surrendering = true;
                pl->TriggerAction("hands_up", 1.8f);
                audio.Play("cuff_arrest", 0.85f);
                ui.ShowToast("HANDS UP! Menahan diri...", 2.0f);
            }
        }

        // Player Movement & Driving
        ui.nearCarPrompt = false;
        ui.aimTargetLocked = false;
        if (pl->vehicleIdx >= 0) {
            Vehicle& v = entities.vehicles[pl->vehicleIdx];
            float accel = 0.0f;
            if (touch.fireHeld || touch.moveAxis.y < -0.35f) accel = 24.0f;
            if (touch.brakeHeld || touch.moveAxis.y > 0.45f) {
                if (v.speed > 1.8f) {
                    v.speed = std::max(0.0f, v.speed - 28.0f * dt);
                    accel = 0.0f;
                } else {
                    accel = -15.0f;
                }
                v.braking = true;
            } else {
                v.braking = false;
            }

            v.speed += accel * dt;
            v.speed *= std::pow(0.45f, dt);
            v.speed = ClampF(v.speed, -13.0f, 32.0f);
            float steerIn = -touch.moveAxis.x;
            v.steer = LerpF(v.steer, steerIn * 0.56f, ClampF(dt * 9.0f, 0.0f, 1.0f));
            if (std::abs(v.speed) > 0.4f) {
                float dirSign = (v.speed >= 0.0f) ? 1.0f : -1.0f;
                v.yaw += v.steer * dirSign * std::min(1.0f, std::abs(v.speed) / 9.0f) * dt * 2.5f;
            }
            v.wheelSpin += v.speed * dt * 2.2f;
            Vec3 nextP = v.pos + Vec3{std::sin(v.yaw), 0, std::cos(v.yaw)} * v.speed * dt;
            Vec3 resP = world.ResolveCollision(nextP, 1.55f);
            if ((resP - nextP).Len() > 0.05f && std::abs(v.speed) > 7.0f) {
                audio.Play("crash", 0.7f);
                v.speed *= -0.25f;
            }
            v.pos = resP;
            pl->pos = v.pos;
            pl->yaw = v.yaw;
            pl->SetClip("drive");
            audio.SetContinuous(0.85f, 0.9f + std::abs(v.speed) * 0.04f, v.sirenOn ? 0.65f : 0.0f, 0.30f);
        } else {
            // Check nearby enterable car for UI badge + aim lock check
            for (const auto& v : entities.vehicles) {
                if ((v.pos - pl->pos).LenSq() < 4.6f * 4.6f) { ui.nearCarPrompt = true; break; }
            }
            Vec3 aimFwd = (camTarget - camPos).Normalized();
            int lockIdx = FindBestAimTarget(*pl, camPos, aimFwd);
            ui.aimTargetLocked = (lockIdx >= 0);

            const WeaponSpec& ws = kWeapons[int(pl->weapon)];
            bool isAiming = (touch.aimHeld || touch.fireHeld) && !pl->surrendering;

            // On-foot movement (fwd x up = (-cos, 0, +sin) so analog right moves to screen RIGHT!)
            Vec3 fwd{std::sin(camYaw), 0.0f, std::cos(camYaw)};
            Vec3 right{-std::cos(camYaw), 0.0f, std::sin(camYaw)};
            Vec3 moveDir = fwd * (-touch.moveAxis.y) + right * touch.moveAxis.x;
            float mag = moveDir.Len();
            if (mag > 0.12f) {
                pl->surrendering = false;
                moveDir = moveDir * (1.0f / mag);
                float spd = isAiming ? 3.2f : (touch.sprintHeld ? 6.8f : 3.8f);
                pl->pos = world.ResolveCollision(pl->pos + moveDir * spd * dt, 0.52f);
                if (!isAiming) {
                    float targetYaw = std::atan2(moveDir.x, moveDir.z);
                    float diff = std::atan2(std::sin(targetYaw - pl->yaw), std::cos(targetYaw - pl->yaw));
                    pl->yaw += diff * ClampF(dt * 12.0f, 0.0f, 1.0f);
                }
                pl->SetClip((touch.sprintHeld && !isAiming) ? "run" : "walk");
                if (int(globalTime * 4.5f) != int((globalTime - dt) * 4.5f)) audio.Play("footstep", 0.28f);
            } else if (!pl->surrendering) {
                // GTA SA style: relaxed idle until Aiming or Firing!
                pl->SetClip((isAiming && !ws.isMelee) ? "pistol_idle" : "idle");
            }
            if (touch.jumpPressed) {
                touch.jumpPressed = false;
                pl->TriggerAction("jump_start", 0.55f);
            }
            audio.SetContinuous(0.0f, 1.0f, story.wantedStars >= 2 ? 0.45f : 0.0f, 0.42f);

            // GTA SA Aim-First Rotation & Weapon Firing
            if (pl->fireCooldown > 0.0f) pl->fireCooldown -= dt;
            if (isAiming) {
                float wantYaw = camYaw;
                if (lockIdx >= 0) {
                    Vec3 dT = entities.actors[lockIdx].pos - pl->pos;
                    wantYaw = std::atan2(dT.x, dT.z);
                }
                float ydiff = std::atan2(std::sin(wantYaw - pl->yaw), std::cos(wantYaw - pl->yaw));
                pl->yaw += ydiff * ClampF(dt * 20.0f, 0.0f, 1.0f);
                if (touch.fireHeld && pl->fireCooldown <= 0.0f) {
                    FireActorWeapon(*pl, true);
                }
            }
        }

        // Pickups check
        for (auto& pk : entities.pickups) {
            if (!pk.active) continue;
            pk.bobT += dt;
            if ((pk.pos - pl->pos).Len() < 1.8f) {
                pk.active = false;
                if (pk.cashAmt > 0) { story.cash += pk.cashAmt; audio.Play("cash", 0.7f); }
                if (pk.healAmt > 0) { pl->hp = std::min(pl->maxHp, pl->hp + pk.healAmt); }
                if (pk.weapon != WeaponId::FISTS) {
                    story.unlockedWeapons[int(pk.weapon)] = true;
                    story.ammo[int(pk.weapon)] += pk.ammoAmt;
                    pl->weapon = pk.weapon;
                    ui.ShowToast(std::string("Dapat senjata: ") + kWeapons[int(pk.weapon)].name);
                }
            }
        }

        // Update NPCs, Allies, Rivals, Police, Detective Morrison & SWAT
        UpdateAllActors(dt);
        UpdateTrafficAndPoliceVehicles(dt);
        UpdateHeliAndVFX(dt);

        // Story & Arrest checks
        bool hidden = IsPlayerHiddenFromCops();
        story.Step(dt, hidden);
        if (story.wantedStars >= 1 && !hidden) {
            entities.SpawnReinforcements(world, story.wantedStars, pl->pos);
        }
        if (story.CheckMissionCompletion(pl->pos)) {
            audio.Play("mission_pass", 0.9f);
            ui.ShowToast("MISI SELESAI! Buka HP untuk lanjut Chapter!");
        }

        // GTA SA Smooth Camera + Over-the-Right-Shoulder Aim Zoom
        float distBack = (pl->vehicleIdx >= 0) ? 7.4f : (touch.aimHeld ? 2.55f : 4.2f);
        float heightUp = (pl->vehicleIdx >= 0) ? 2.55f : (touch.aimHeld ? 1.56f : 1.72f);
        Vec3 camRight{-std::cos(camYaw), 0.0f, std::sin(camYaw)};
        float shOff = (pl->vehicleIdx >= 0) ? 0.0f : (touch.aimHeld ? 0.48f : 0.14f);
        Vec3 wantTarget = pl->pos + Vec3{0, heightUp, 0} + camRight * shOff;
        Vec3 wantCam = wantTarget - Vec3{std::sin(camYaw) * std::cos(camPitch), -std::sin(camPitch), std::cos(camYaw) * std::cos(camPitch)} * distBack;
        wantCam.y = std::max(0.65f, wantCam.y);
        camTarget = Vec3::Lerp(camTarget, wantTarget, ClampF(dt * 13.0f, 0.0f, 1.0f));
        camPos = Vec3::Lerp(camPos, wantCam, ClampF(dt * 11.0f, 0.0f, 1.0f));
    }

    bool IsPlayerHiddenFromCops() const {
        const Actor* pl = entities.Player();
        if (!pl) return true;
        for (const auto& a : entities.actors) {
            if (!a.alive) continue;
            if (a.role == ActorRole::POLICE_PATROL || a.role == ActorRole::POLICE_TACTICAL ||
                a.role == ActorRole::SWAT || a.role == ActorRole::DETECTIVE_MORRISON) {
                if ((a.pos - pl->pos).Len() < 34.0f) return false;
            }
        }
        return true;
    }

    void FireActorWeapon(Actor& shooter, bool isPlayer) {
        const WeaponSpec& ws = kWeapons[int(shooter.weapon)];
        shooter.fireCooldown = ws.cooldown;
        if (isPlayer && !ws.isMelee) {
            if (story.ammo[int(shooter.weapon)] <= 0) {
                shooter.weapon = WeaponId::FISTS;
                return;
            }
            story.ammo[int(shooter.weapon)]--;
        }

        if (ws.isMelee) {
            shooter.TriggerAction(ws.id == WeaponId::KNIFE ? "swing_melee" : "punch_cross", 0.42f);
        } else {
            shooter.TriggerAction("pistol_shoot", 0.25f);
        }
        audio.Play(ws.soundId, isPlayer ? 0.85f : 0.45f);
        if (isPlayer) {
            Vibrate(14);
            if (!ws.isMelee) story.AddCrimeHeat(1, 2.5f, "DISPATCH: Shots fired in San Veyra!");
        }

        Vec3 dir{std::sin(shooter.yaw), 0.0f, std::cos(shooter.yaw)};
        Vec3 charR{std::cos(shooter.yaw), 0.0f, -std::sin(shooter.yaw)}; // slight hand offset from chest centerline
        Vec3 muzzle = shooter.pos + Vec3{0, 1.42f, 0} + charR * (-0.10f) + dir * 0.56f;
        if (isPlayer) {
            Vec3 camFwd = (camTarget - camPos).Normalized();
            int tgtIdx = FindBestAimTarget(shooter, camPos, camFwd);
            if (tgtIdx >= 0) {
                Vec3 aimP = entities.actors[tgtIdx].pos + Vec3{0, 1.08f, 0};
                Vec3 toT = (aimP - muzzle).Normalized();
                // Verify target is actually visible (not behind a solid wall)
                float dToT = (aimP - muzzle).Len();
                if (world.RaycastColliders(muzzle, toT, dToT) >= dToT - 0.6f) {
                    dir = toT;
                    shooter.yaw = std::atan2(dir.x, dir.z);
                } else {
                    shooter.yaw = camYaw;
                    dir = Vec3{std::sin(camYaw), ClampF(camFwd.y, -0.45f, 0.45f), std::cos(camYaw)}.Normalized();
                }
            } else {
                shooter.yaw = camYaw;
                dir = Vec3{std::sin(camYaw), ClampF(camFwd.y, -0.45f, 0.45f), std::cos(camYaw)}.Normalized();
            }
            // GTA SA recoil kick + melee forward step impulse
            if (ws.isMelee) {
                shooter.pos = world.ResolveCollision(shooter.pos + Vec3{std::sin(shooter.yaw), 0, std::cos(shooter.yaw)} * 0.28f, 0.52f);
            } else {
                camPitch = ClampF(camPitch - ws.recoil, -0.22f, 0.78f);
            }
        }

        // Fire 1..6 pellets (shotgun fires true spread cone; walls block bullets!)
        int nPellets = std::max(1, ws.pellets);
        Vec3 shotRight = dir.Cross({0, 1, 0}).Normalized();
        Vec3 shotUp = shotRight.Cross(dir).Normalized();
        for (int pel = 0; pel < nPellets; ++pel) {
            float hashA = std::fmod(globalTime * 137.5f + float(pel * 73 + shooter.id * 19), 6.28318f);
            float spreadScale = ws.spread * (isPlayer && !touch.aimHeld ? 1.45f : 1.0f);
            Vec3 pDir = (dir + shotRight * (std::cos(hashA) * spreadScale * (0.4f + 0.6f * ((pel & 1) ? 1.0f : 0.5f)))
                             + shotUp * (std::sin(hashA) * spreadScale * 0.6f)).Normalized();
            float wallT = world.RaycastColliders(muzzle, pDir, ws.range);
            float bestT = wallT;
            int hitIdx = -1;
            for (size_t i = 0; i < entities.actors.size(); ++i) {
                Actor& trg = entities.actors[i];
                if (!trg.alive || trg.id == shooter.id) continue;
                if (isPlayer && (trg.role == ActorRole::ALLY_TATANG || trg.role == ActorRole::ALLY_GANG)) continue;
                if (!isPlayer && trg.role != ActorRole::PLAYER && trg.role != ActorRole::ALLY_TATANG && trg.role != ActorRole::ALLY_GANG) continue;
                Vec3 toT = (trg.pos + Vec3{0, 1.05f, 0}) - muzzle;
                float proj = toT.Dot(pDir);
                if (proj < 0.0f || proj > bestT) continue;
                Vec3 perp = toT - pDir * proj;
                if (perp.LenSq() < 0.52f * 0.52f) {
                    bestT = proj;
                    hitIdx = int(i);
                }
            }

            Vec3 endPt = muzzle + pDir * bestT;
            if (hitIdx >= 0) {
                Actor& trg = entities.actors[hitIdx];
                float dmg = ws.damage;
                if (trg.armor > 0.0f) {
                    float abs = std::min(trg.armor, dmg * 0.65f);
                    trg.armor -= abs;
                    dmg -= abs;
                }
                trg.hp -= dmg;
                trg.hitFlash = 0.2f;
                // Physical GTA-style knockback + hit stagger interrupting enemy return fire
                Vec3 pushXZ{pDir.x, 0.0f, pDir.z};
                if (pushXZ.LenSq() > 1e-4f) {
                    trg.pos = world.ResolveCollision(trg.pos + pushXZ.Normalized() * ws.knockback, 0.5f);
                }
                trg.stunTimer = std::max(trg.stunTimer, ws.isMelee ? 0.36f : 0.24f);

                if (isPlayer && (trg.role == ActorRole::POLICE_PATROL || trg.role == ActorRole::POLICE_TACTICAL ||
                                 trg.role == ActorRole::SWAT || trg.role == ActorRole::DETECTIVE_MORRISON)) {
                    trg.hostile = true;
                    story.AddCrimeHeat(2, 9.0f, "OFFICER DOWN! Priority pursuit authorized!");
                } else if (isPlayer && trg.role == ActorRole::RIVAL_GANG) {
                    trg.hostile = true;
                } else if (isPlayer && trg.role == ActorRole::CIVILIAN) {
                    story.AddCrimeHeat(1, 5.0f, "DISPATCH: Assault reported by witnesses.");
                }
                if (trg.hp <= 0.0f) {
                    trg.alive = false;
                    trg.deadTimer = 0.0f;
                    trg.TriggerAction("death", 2.4f);
                    if (isPlayer) {
                        if (trg.isMissionTarget || trg.role == ActorRole::RIVAL_GANG) story.missionKills++;
                        story.cash += 65;
                        story.respect += 3;
                        entities.pickups.push_back({trg.pos + Vec3{0, 0.35f, 0}, "prop_medkit", 85, 20.0f, WeaponId::FISTS, 0, 0.0f, true});
                    } else if (trg.role == ActorRole::PLAYER) {
                        HandlePlayerWasted();
                    }
                } else {
                    trg.TriggerAction("hit_chest", 0.30f);
                }
            }
            if (!ws.isMelee) entities.AddTrace(muzzle, endPt, isPlayer ? Vec4{1.0f, 0.85f, 0.32f, 1.0f} : Vec4{1.0f, 0.35f, 0.25f, 1.0f});
        }
    }

    void HandlePlayerBusted() {
        Actor* pl = entities.Player();
        if (!pl) return;
        audio.Play("cuff_arrest", 0.9f);
        if (story.chapter == 6 && story.missionActive) {
            story.TriggerEnding(EndingId::BEHIND_BARS);
            return;
        }
        int bail = std::min(story.cash, 350);
        story.cash -= bail;
        story.wantedStars = 0;
        story.heatTimer = 0.0f;
        story.arrestPromptActive = false;
        story.arrestTimer = 0.0f;
        pl->surrendering = false;
        pl->vehicleIdx = -1;
        pl->pos = world.PoliceHQPos() + Vec3{-10.0f, 0, 12.0f};
        pl->hp = pl->maxHp;
        ui.ShowToast("BUSTED! Dibebaskan dengan jaminan $" + std::to_string(bail), 3.5f);
        story.UpdateNews();
    }

    void HandlePlayerWasted() {
        Actor* pl = entities.Player();
        if (!pl) return;
        pl->alive = true;
        pl->hp = pl->maxHp;
        pl->armor = 25.0f;
        pl->vehicleIdx = -1;
        pl->pos = world.HospitalPos() + Vec3{-10.0f, 0, 12.0f};
        story.wantedStars = 0;
        story.cash = std::max(0, story.cash - 200);
        ui.ShowToast("WASTED! Dirawat di San Veyra Hospital (-$200)", 3.5f);
    }

    void UpdateCutsceneActors(float dt) {
        if (!story.inCutscene || story.cutsceneCursor >= story.cutsceneLines.size()) return;
        const auto& dl = story.cutsceneLines[story.cutsceneCursor];
        Actor* target = entities.Player();
        for (auto& a : entities.actors) {
            if (a.charId == dl.speakerModelId && a.alive) {
                target = &a;
                break;
            }
        }
        if (target) {
            target->SetClip(dl.animClip);
            camTarget = target->pos + Vec3{0, 1.48f, 0};
            camPos = target->pos + Vec3{std::sin(target->yaw + 0.35f) * 2.5f, 1.62f, std::cos(target->yaw + 0.35f) * 2.5f};
        }
        (void)dt;
    }

    void UpdateAllActors(float dt) {
        Actor* pl = entities.Player();
        if (!pl) return;
        bool copCloseForArrest = false;

        for (size_t i = 1; i < entities.actors.size(); ++i) {
            Actor& a = entities.actors[i];
            if (!a.alive) {
                a.deadTimer += dt;
                continue;
            }
            if (a.fireCooldown > 0.0f) a.fireCooldown -= dt;
            if (a.hitFlash > 0.0f) a.hitFlash -= dt;
            if (a.stunTimer > 0.0f) { a.stunTimer -= dt; continue; }

            Vec3 toPl = pl->pos - a.pos;
            float distPl = toPl.Len();

            if (a.role == ActorRole::ALLY_TATANG || a.role == ActorRole::ALLY_GANG) {
                // Follow Pablo & engage nearby hostiles!
                Actor* enemy = nullptr; float eDist = 28.0f;
                for (auto& o : entities.actors) {
                    if (o.alive && o.hostile) {
                        float d = (o.pos - a.pos).Len();
                        if (d < eDist) { eDist = d; enemy = &o; }
                    }
                }
                if (enemy) {
                    Vec3 dir = (enemy->pos - a.pos).Normalized();
                    a.yaw = std::atan2(dir.x, dir.z);
                    a.SetClip("pistol_idle");
                    if (a.fireCooldown <= 0.0f) {
                        a.fireCooldown = 0.55f;
                        enemy->hp -= 16.0f;
                        entities.AddTrace(a.pos + Vec3{0, 1.35f, 0}, enemy->pos + Vec3{0, 1.1f, 0}, {1, 0.9f, 0.4f, 1});
                        if (enemy->hp <= 0.0f) {
                            enemy->alive = false;
                            enemy->TriggerAction("death", 2.4f);
                            if (enemy->isMissionTarget || enemy->role == ActorRole::RIVAL_GANG) story.missionKills++;
                        }
                    }
                } else if (pl->vehicleIdx < 0 && distPl > 4.2f && (a.role == ActorRole::ALLY_TATANG || distPl < 32.0f)) {
                    Vec3 dir = toPl.Normalized();
                    a.pos = world.ResolveCollision(a.pos + dir * 4.2f * dt, 0.5f);
                    a.yaw = std::atan2(dir.x, dir.z);
                    a.SetClip(distPl > 8.0f ? "run" : "walk");
                } else {
                    a.SetClip(a.role == ActorRole::ALLY_TATANG ? "fold_arms" : "idle_look");
                }
            } else if (a.role == ActorRole::POLICE_PATROL || a.role == ActorRole::POLICE_TACTICAL ||
                       a.role == ActorRole::SWAT || a.role == ActorRole::DETECTIVE_MORRISON ||
                       a.role == ActorRole::RIVAL_GANG) {
                bool isCop = (a.role != ActorRole::RIVAL_GANG);
                bool shouldAggro = a.hostile || (isCop && story.wantedStars >= 1 && distPl < 45.0f) ||
                                   (!isCop && distPl < 18.0f && story.missionActive);
                if (shouldAggro && distPl < 52.0f) {
                    Vec3 dir = toPl.Normalized();
                    a.yaw = std::atan2(dir.x, dir.z);
                    // Arrest behavior at low stars / close range!
                    if (isCop && story.wantedStars <= 2 && distPl < 3.6f && pl->vehicleIdx < 0) {
                        copCloseForArrest = true;
                        a.SetClip("police_arrest");
                    } else if (distPl > 13.0f) {
                        float spd = (a.role == ActorRole::SWAT || a.role == ActorRole::DETECTIVE_MORRISON) ? 4.8f : 4.0f;
                        a.pos = world.ResolveCollision(a.pos + dir * spd * dt, 0.5f);
                        a.SetClip("run");
                    } else {
                        a.SetClip(isCop && story.wantedStars <= 1 ? "police_arrest" : "pistol_idle");
                        if (a.fireCooldown <= 0.0f && (!isCop || story.wantedStars >= 1)) {
                            Vec3 muzzle = a.pos + Vec3{0, 1.38f, 0};
                            Vec3 aimPl = (pl->pos + Vec3{0, 1.1f, 0} - muzzle).Normalized();
                            if (world.RaycastColliders(muzzle, aimPl, distPl) >= distPl - 0.6f) {
                                FireActorWeapon(a, false);
                            }
                            a.fireCooldown = 1.15f;
                        }
                    }
                } else {
                    a.SetClip("idle_look");
                }
            } else if (a.role == ActorRole::CIVILIAN) {
                // Flee if gunfire/high wanted, otherwise stroll sidewalk
                if (story.wantedStars >= 2 && distPl < 16.0f) {
                    Vec3 away = (a.pos - pl->pos).Normalized();
                    a.pos = world.ResolveCollision(a.pos + away * 4.5f * dt, 0.45f);
                    a.yaw = std::atan2(away.x, away.z);
                    a.SetClip("run");
                } else {
                    Vec3 d = a.patrolTarget - a.pos;
                    if (d.Len() < 1.2f) std::swap(a.homePos, a.patrolTarget);
                    Vec3 dir = d.Normalized();
                    a.pos = world.ResolveCollision(a.pos + dir * 1.35f * dt, 0.45f);
                    a.yaw = std::atan2(dir.x, dir.z);
                    a.SetClip("walk");
                }
            }
        }

        story.arrestPromptActive = copCloseForArrest || pl->surrendering;
        if ((copCloseForArrest && pl->vel.LenSq() < 0.05f && touch.moveAxis.LenSq() < 0.04f) || pl->surrendering) {
            story.arrestTimer += dt;
            if (story.arrestTimer >= 2.2f) {
                HandlePlayerBusted();
            }
        } else {
            story.arrestTimer = std::max(0.0f, story.arrestTimer - dt * 2.0f);
        }
    }

    void UpdateTrafficAndPoliceVehicles(float dt) {
        Actor* pl = entities.Player();
        if (!pl) return;
        entities.sirenPhase += dt * 7.5f;
        entities.nearestSirenPos = {0, -100.0f, 0};
        entities.nearestSirenCol = {0, 0, 0};
        float bestSirenDist = 42.0f;
        auto updateSirenLight = [&](const Vehicle& v) {
            if (!v.sirenOn) return;
            float d = (v.pos - pl->pos).Len();
            if (d < bestSirenDist) {
                bestSirenDist = d;
                entities.nearestSirenPos = v.pos + Vec3{0, 1.9f, 0};
                entities.nearestSirenCol = (std::fmod(entities.sirenPhase, 2.0f) < 1.0f)
                    ? Vec3{1.0f, 0.14f, 0.14f}
                    : Vec3{0.16f, 0.45f, 1.0f};
            }
        };

        for (size_t i = 0; i < entities.vehicles.size(); ++i) {
            Vehicle& v = entities.vehicles[i];
            if (v.driverActorIdx == 0) {
                updateSirenLight(v);
                continue;
            }
            if (v.playerOwned) continue;

            if (v.isPolice && story.wantedStars >= 2) {
                v.sirenOn = true;
                Vec3 toPl = pl->pos - v.pos;
                float d = toPl.Len();
                if (d > 9.0f && d < 95.0f) {
                    float wantY = std::atan2(toPl.x, toPl.z);
                    float diff = std::atan2(std::sin(wantY - v.yaw), std::cos(wantY - v.yaw));
                    v.yaw += ClampF(diff, -1.8f * dt, 1.8f * dt);
                    v.speed = LerpF(v.speed, 13.5f, dt * 2.5f);
                } else {
                    v.speed = LerpF(v.speed, 0.0f, dt * 4.0f);
                }
            } else {
                v.sirenOn = false;
                v.speed = 6.2f;
                v.aiTurnTimer += dt;
            }

            v.wheelSpin += v.speed * dt * 2.2f;
            Vec3 nxt = v.pos + Vec3{std::sin(v.yaw), 0, std::cos(v.yaw)} * v.speed * dt;
            Vec3 res = world.ResolveCollision(nxt, 1.55f);
            if ((res - nxt).Len() > 0.05f || std::abs(res.x) > SanVeyraWorld::kHalf - 5.0f || std::abs(res.z) > SanVeyraWorld::kHalf - 5.0f) {
                v.yaw += kPi * 0.5f;
            } else {
                v.pos = res;
            }
            updateSirenLight(v);
        }
    }

    void UpdateHeliAndVFX(float dt) {
        if (entities.muzzleFlashPow > 0.0f) entities.muzzleFlashPow = std::max(0.0f, entities.muzzleFlashPow - dt * 10.0f);
        for (size_t i = 0; i < entities.traces.size();) {
            entities.traces[i].life -= dt;
            if (entities.traces[i].life <= 0.0f) entities.traces.erase(entities.traces.begin() + i);
            else ++i;
        }
        if (entities.heliActive && entities.Player()) {
            entities.heliRotorAngle += dt * 18.0f;
            entities.heliYaw += dt * 0.45f;
            Vec3 target = entities.Player()->pos + Vec3{std::cos(entities.heliYaw) * 26.0f, 28.0f, std::sin(entities.heliYaw) * 26.0f};
            entities.heliPos = Vec3::Lerp(entities.heliPos, target, ClampF(dt * 1.5f, 0.0f, 1.0f));
        }
    }

    void RenderFrame() {
        if (!assetsLoaded) return;

        // Atmosphere palette driven by timeOfDay (17.6 = 2004 Golden Sunset; 23.0 = Neon Night!)
        float nightF = (ui.timeOfDay > 20.0f || ui.timeOfDay < 5.5f) ? 0.92f : 0.10f;
        Vec3 sunDir = (nightF > 0.5f) ? Vec3{-0.4f, 0.65f, -0.5f}.Normalized() : Vec3{0.72f, 0.34f, -0.60f}.Normalized();
        Vec3 sunCol = (nightF > 0.5f) ? Vec3{0.35f, 0.44f, 0.65f} : Vec3{1.45f, 1.02f, 0.68f};
        Vec3 skyCol = (nightF > 0.5f) ? Vec3{0.12f, 0.16f, 0.28f} : Vec3{0.58f, 0.66f, 0.85f};
        Vec3 groundCol = (nightF > 0.5f) ? Vec3{0.08f, 0.09f, 0.12f} : Vec3{0.32f, 0.26f, 0.22f};
        Vec3 zenithCol = (nightF > 0.5f) ? Vec3{0.03f, 0.05f, 0.12f} : Vec3{0.20f, 0.36f, 0.64f};
        Vec3 horizonCol = (nightF > 0.5f) ? Vec3{0.12f, 0.15f, 0.26f} : Vec3{0.96f, 0.62f, 0.36f};
        Vec3 fogCol = horizonCol;

        bool highQ = (ui.graphicsQuality > 0);
        float shRadius = highQ ? 65.0f : 48.0f;
        Mat4 lightVP = Mat4::Ortho(-shRadius, shRadius, -shRadius, shRadius, -80, 120) *
                       Mat4::LookAt(camTarget + sunDir * 45.0f, camTarget, {0, 1, 0});

        // 1. Fast Chunked Shadow Pass (~3-5 chunk draw calls total!)
        if (hasShadowFbo) {
            glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo);
            glViewport(0, 0, kShadowSize, kShadowSize);
            glClear(GL_DEPTH_BUFFER_BIT);
            glEnable(GL_DEPTH_TEST);
            glEnable(GL_CULL_FACE);
            glUseProgram(shaders.shadow.prog);
            shaders.shadow.SetM4("u_mvp", lightVP);
            for (const auto& ch : cityBatch.chunks) {
                if (!ch.shadowVao || ch.shadowIdxCount <= 0) continue;
                float d = (ch.center - camTarget).Len();
                if (d - ch.radius > shRadius) continue;
                glBindVertexArray(ch.shadowVao);
                glDrawElements(GL_TRIANGLES, ch.shadowIdxCount, GL_UNSIGNED_INT, nullptr);
            }
            for (const auto& v : entities.vehicles) {
                if ((v.pos - camTarget).LenSq() > 42.0f * 42.0f) continue;
                if (const WorldModel* wm = worldBank.Get(v.modelId)) {
                    Mat4 M = Mat4::Translate(v.pos) * Mat4::RotateY(v.yaw);
                    shaders.shadow.SetM4("u_mvp", lightVP * M);
                    const auto& parts = wm->lod1.empty() ? wm->lod0 : wm->lod1;
                    for (const auto& p : parts) {
                        glBindVertexArray(p.vao);
                        glDrawElements(GL_TRIANGLES, p.indexCount, GL_UNSIGNED_INT, nullptr);
                    }
                }
            }
        }

        // 2. Bind Scaled 3D Offscreen FBO (keeps 3D silky 60FPS while HUD renders razor sharp at winW x winH!)
        float renderScale = highQ ? 0.88f : 0.68f;
        bool useOffscreen = EnsureSceneFbo(renderScale);
        if (useOffscreen) {
            glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo);
            glViewport(0, 0, sceneW, sceneH);
        } else {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, winW, winH);
        }
        glClearColor(horizonCol.x, horizonCol.y, horizonCol.z, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        float aspect = float(winW) / std::max(1, winH);
        float maxCityDist = highQ ? 175.0f : 142.0f;
        Mat4 proj = Mat4::Perspective(Rad(56.0f), aspect, 0.25f, maxCityDist + 85.0f);
        Mat4 view = Mat4::LookAt(camPos, camTarget, {0, 1, 0});
        Mat4 vp = proj * view;
        Vec3 camFwd = (camTarget - camPos).Normalized();

        // Sky Dome
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glUseProgram(shaders.sky.prog);
        Mat4 camRot = Mat4::LookAt({0,0,0}, camFwd, {0,1,0});
        Mat4 invR = Mat4::Identity();
        for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) invR.m[c * 4 + r] = camRot.m[r * 4 + c];
        float f = std::tan(Rad(56.0f) * 0.5f);
        Mat4 invP = Mat4::Identity();
        invP.m[0] = f * aspect; invP.m[5] = f; invP.m[10] = 0.0f; invP.m[14] = -1.0f; invP.m[11] = 0.0f; invP.m[15] = 1.0f;
        shaders.sky.SetM4("u_invViewProj", invR * invP);
        shaders.sky.SetV3("u_sunDir", sunDir);
        shaders.sky.SetV3("u_zenithCol", zenithCol);
        shaders.sky.SetV3("u_horizonCol", horizonCol);
        shaders.sky.SetV3("u_sunCol", sunCol);
        shaders.sky.SetF1("u_nightFactor", nightF);
        shaders.sky.SetF1("u_time", globalTime);
        glBindVertexArray(skyVao);
        glDrawArrays(GL_TRIANGLES, 0, 6);

        glEnable(GL_DEPTH_TEST);
        glEnable(GL_CULL_FACE);

        auto bindCommonLight = [&](const GLShader& sh) {
            sh.SetV3("u_camPos", camPos);
            sh.SetV3("u_sunDir", sunDir);
            sh.SetV3("u_sunCol", sunCol);
            sh.SetV3("u_skyCol", skyCol);
            sh.SetV3("u_groundCol", groundCol);
            sh.SetV3("u_fogCol", fogCol);
            sh.SetF1("u_fogDensity", nightF > 0.5f ? 0.0046f : 0.0036f);
            sh.SetF1("u_nightFactor", nightF);
            sh.SetV3("u_sirenPos", entities.nearestSirenPos);
            sh.SetV3("u_sirenCol", entities.nearestSirenCol);
            sh.SetV3("u_muzzlePos", entities.muzzleFlashPos);
            sh.SetF1("u_muzzlePow", entities.muzzleFlashPow);
            sh.SetM4("u_lightVP", lightVP);
            sh.SetI1("u_hasShadow", hasShadowFbo ? (highQ ? 2 : 1) : 0);
            sh.SetF1("u_shadowInv", 1.0f / float(kShadowSize));
            if (hasShadowFbo) {
                glActiveTexture(GL_TEXTURE4);
                glBindTexture(GL_TEXTURE_2D, shadowTex);
                sh.SetI1("u_shadowMap", 4);
            }
        };

        // Per-frame GL material & texture state cache for worldPbr
        int32_t lastTex[4] = {-99, -99, -99, -99};
        int lastHas[4] = {-1, -1, -1, -1};
        int lastAlpha = -1;
        int lastDouble = -1;
        auto applyTexState = [&](int32_t t0, int32_t t1, int32_t t2, int32_t t3, bool dbl, bool alphaB) {
            int d = dbl ? 1 : 0;
            if (d != lastDouble) {
                lastDouble = d;
                if (dbl) glDisable(GL_CULL_FACE); else glEnable(GL_CULL_FACE);
            }
            int ab = alphaB ? 1 : 0;
            if (ab != lastAlpha) {
                lastAlpha = ab;
                shaders.worldPbr.SetI1("u_alphaBlend", ab);
            }
            const int32_t tids[4] = {t0, t1, t2, t3};
            static const char* kHasNames[4] = {"u_hasBase", "u_hasNorm", "u_hasArm", "u_hasEmit"};
            static const char* kSamNames[4] = {"u_texBase", "u_texNorm", "u_texArm", "u_texEmit"};
            for (int slot = 0; slot < 4; ++slot) {
                int32_t tid = tids[slot];
                bool ok = (tid >= 0 && tid < int32_t(worldBank.textures.size()) && worldBank.textures[tid] != 0);
                int hv = ok ? 1 : 0;
                if (hv != lastHas[slot]) {
                    lastHas[slot] = hv;
                    shaders.worldPbr.SetI1(kHasNames[slot], hv);
                }
                if (ok && tid != lastTex[slot]) {
                    lastTex[slot] = tid;
                    glActiveTexture(GL_TEXTURE0 + slot);
                    glBindTexture(GL_TEXTURE_2D, worldBank.textures[tid]);
                    shaders.worldPbr.SetI1(kSamNames[slot], slot);
                }
            }
        };

        auto drawStaticModel = [&](const WorldModel& wm, const Mat4& M, bool useLod1, bool sirenOn = false, bool braking = false, float wheelSpin = 0.0f, float steer = 0.0f, float rotor = 0.0f) {
            const auto& parts = (useLod1 && !wm.lod1.empty()) ? wm.lod1 : wm.lod0;
            for (const auto& p : parts) {
                Mat4 partM = M;
                if (p.role >= ROLE_WHEEL_FL && p.role <= ROLE_WHEEL_RR) {
                    float st = (p.role == ROLE_WHEEL_FL || p.role == ROLE_WHEEL_FR) ? steer : 0.0f;
                    partM = M * Mat4::Translate(p.pivot) * Mat4::RotateY(st) * Mat4::RotateX(wheelSpin) * Mat4::Translate(-p.pivot);
                } else if (p.role == ROLE_ROTOR) {
                    partM = M * Mat4::Translate(p.pivot) * Mat4::RotateY(rotor) * Mat4::Translate(-p.pivot);
                }
                shaders.worldPbr.SetM4("u_model", partM);
                shaders.worldPbr.SetM4("u_mvp", vp * partM);

                const StaticMaterial& mat = worldBank.materials[p.matIdx];
                shaders.worldPbr.SetV4("u_baseColor", {mat.baseColor[0], mat.baseColor[1], mat.baseColor[2], mat.baseColor[3]});
                Vec3 em{mat.emissive[0], mat.emissive[1], mat.emissive[2]};
                if (mat.flags & MF_HEADLIGHT) em = {1.2f, 1.15f, 0.95f};
                else if (mat.flags & MF_BRAKELIGHT) em = braking ? Vec3{1.8f, 0.1f, 0.08f} : Vec3{0.4f, 0.03f, 0.03f};
                else if ((mat.flags & MF_WINDOW_LIT) && nightF < 0.4f) em = em * 0.18f;
                if (sirenOn && (p.role == ROLE_SIREN_0 || p.role == ROLE_SIREN_1)) {
                    bool phase0 = std::fmod(entities.sirenPhase, 2.0f) < 1.0f;
                    if (p.role == ROLE_SIREN_0) em = phase0 ? Vec3{2.4f, 0.15f, 0.15f} : Vec3{0.05f, 0.05f, 0.15f};
                    else em = (!phase0) ? Vec3{0.18f, 0.48f, 2.4f} : Vec3{0.15f, 0.05f, 0.05f};
                }
                shaders.worldPbr.SetV3("u_emissive", em);
                shaders.worldPbr.SetF1("u_metallic", mat.metallic);
                shaders.worldPbr.SetF1("u_roughness", mat.roughness);
                applyTexState(mat.texBase, mat.texNorm, mat.texArm, mat.texEmit, (mat.flags & MF_DOUBLE_SIDED) != 0, (mat.flags & MF_ALPHA_BLEND) != 0);
                glBindVertexArray(p.vao);
                glDrawElements(GL_TRIANGLES, p.indexCount, GL_UNSIGNED_INT, nullptr);
            }
        };

        // 3. Batched Static World Pass (Ground + Spatial 60m City Chunks)
        glUseProgram(shaders.worldPbr.prog);
        bindCommonLight(shaders.worldPbr);

        shaders.worldPbr.SetM4("u_model", Mat4::Identity());
        shaders.worldPbr.SetM4("u_mvp", vp);
        shaders.worldPbr.SetV4("u_baseColor", {1, 1, 1, 1});
        shaders.worldPbr.SetV3("u_emissive", {0, 0, 0});
        shaders.worldPbr.SetF1("u_metallic", 0.0f);
        shaders.worldPbr.SetF1("u_roughness", 0.85f);
        applyTexState(-1, -1, -1, -1, false, false);
        groundMesh.Draw();

        float lod1CityDist = highQ ? 80.0f : 60.0f;
        for (const auto& ch : cityBatch.chunks) {
            Vec3 dc = ch.center - camPos;
            float dist = dc.Len();
            if (dist - ch.radius > maxCityDist) continue;
            if (dist > ch.radius + 14.0f && (dc.Dot(camFwd) + ch.radius) < -0.25f * dist) continue;

            const auto& batches = (dist > lod1CityDist && !ch.lod1Batches.empty()) ? ch.lod1Batches : ch.lod0Batches;
            for (const auto& b : batches) {
                Vec3 em = b.emissive;
                if ((b.flags & MF_WINDOW_LIT) && nightF < 0.4f) em = em * 0.18f;
                shaders.worldPbr.SetV3("u_emissive", em);
                shaders.worldPbr.SetF1("u_metallic", b.metallic);
                shaders.worldPbr.SetF1("u_roughness", b.roughness);
                applyTexState(b.texBase, b.texNorm, b.texArm, b.texEmit, (b.flags & MF_DOUBLE_SIDED) != 0, (b.flags & MF_ALPHA_BLEND) != 0);
                glBindVertexArray(b.vao);
                glDrawElements(GL_TRIANGLES, b.indexCount, GL_UNSIGNED_INT, nullptr);
            }
        }

        // Vehicles (with wheel spin, steering & flashing sirens!)
        float maxVehDistSq = (highQ ? 140.0f : 108.0f); maxVehDistSq *= maxVehDistSq;
        float vehLod1Sq = (highQ ? 50.0f : 34.0f); vehLod1Sq *= vehLod1Sq;
        for (const auto& v : entities.vehicles) {
            Vec3 d = v.pos - camPos;
            float distSq = d.LenSq();
            if (distSq > maxVehDistSq) continue;
            if (distSq > 20.0f * 20.0f && d.Normalized().Dot(camFwd) < -0.20f) continue;
            if (const WorldModel* wm = worldBank.Get(v.modelId)) {
                Mat4 M = Mat4::Translate(v.pos) * Mat4::RotateY(v.yaw);
                drawStaticModel(*wm, M, distSq > vehLod1Sq, v.sirenOn, v.braking, v.wheelSpin, v.steer, 0.0f);
            }
        }
        if (entities.heliActive) {
            if (const WorldModel* wm = worldBank.Get("veh_helicopter")) {
                Mat4 M = Mat4::Translate(entities.heliPos) * Mat4::RotateY(entities.heliYaw);
                drawStaticModel(*wm, M, false, true, false, 0.0f, 0.0f, entities.heliRotorAngle);
            }
        }

        // Pickups & Mission Zone Beacon
        for (const auto& pk : entities.pickups) {
            if (!pk.active) continue;
            if ((pk.pos - camPos).LenSq() > 75.0f * 75.0f) continue;
            if (const WorldModel* wm = worldBank.Get(pk.modelId)) {
                Mat4 M = Mat4::Translate(pk.pos + Vec3{0, 0.15f * std::sin(pk.bobT * 3.0f), 0}) * Mat4::RotateY(pk.bobT * 1.8f) * Mat4::Scale({1.8f, 1.8f, 1.8f});
                drawStaticModel(*wm, M, false);
            }
        }
        if (const MissionDef* m = story.CurrentMission()) {
            if (story.missionActive && !story.missionZoneReached) {
                Mat4 M = Mat4::Translate(m->targetPos) * Mat4::RotateY(globalTime * 2.0f);
                shaders.worldPbr.SetM4("u_model", M);
                shaders.worldPbr.SetM4("u_mvp", vp * M);
                shaders.worldPbr.SetV4("u_baseColor", {1, 0.8f, 0.2f, 0.7f});
                shaders.worldPbr.SetV3("u_emissive", {0.95f, 0.72f, 0.14f});
                applyTexState(-1, -1, -1, -1, false, false);
                beaconMesh.Draw();
            }
        }

        // 4. Skinned Characters Pass + Bone-Attached Weapons & Streetwear Accessories
        CharSkeletonEval skelEval;
        struct BoneAttachment { Mat4 worldM; std::string modelId; AccessoryKind acc; };
        std::vector<BoneAttachment> attachments;
        attachments.reserve(32);

        glUseProgram(shaders.skinnedPbr.prog);
        bindCommonLight(shaders.skinnedPbr);
        shaders.skinnedPbr.SetI1("u_hasArm", 0);
        shaders.skinnedPbr.SetI1("u_hasEmit", 0);
        shaders.skinnedPbr.SetV3("u_emissive", {0, 0, 0});

        float maxActorDistSq = highQ ? 90.0f * 90.0f : 68.0f * 68.0f;
        float actorLod1Sq = highQ ? 32.0f * 32.0f : 20.0f * 20.0f;
        int32_t lastChBase = -99, lastChNorm = -99;
        int lastChBlend = -1;

        for (size_t i = 0; i < entities.actors.size(); ++i) {
            Actor& a = entities.actors[i];
            if (!a.alive && a.deadTimer > 8.0f) continue;
            Vec3 d = a.pos - camPos;
            float distSq = d.LenSq();
            if (distSq > maxActorDistSq) continue;
            if (i > 0 && distSq > 16.0f * 16.0f && d.Normalized().Dot(camFwd) < -0.20f) continue;
            const CharModel* cm = charBank.GetChar(a.charId);
            if (!cm) continue;

            a.StepAnim(lastFrameDt, charBank, *cm, skelEval);
            Mat4 M = Mat4::Translate(a.pos) * Mat4::RotateY(a.yaw);
            if (a.vehicleIdx >= 0) {
                M = Mat4::Translate(a.pos + Vec3{-0.35f * std::cos(a.yaw), 0.16f, 0.35f * std::sin(a.yaw)}) * Mat4::RotateY(a.yaw);
            }

            shaders.skinnedPbr.SetM4("u_model", M);
            shaders.skinnedPbr.SetM4("u_mvp", vp * M);
            shaders.skinnedPbr.SetM4Array("u_bones", skelEval.skinMats, kBoneCount);

            bool useLod1 = (distSq > actorLod1Sq) && !cm->lod1.empty();
            const auto& parts = useLod1 ? cm->lod1 : cm->lod0;
            for (const auto& p : parts) {
                int blend = (p.flags & 1) ? 1 : 0;
                if (blend != lastChBlend) {
                    lastChBlend = blend;
                    if (blend) glDisable(GL_CULL_FACE); else glEnable(GL_CULL_FACE);
                    shaders.skinnedPbr.SetI1("u_alphaBlend", blend);
                }
                Vec4 bc{p.baseColor[0], p.baseColor[1], p.baseColor[2], p.baseColor[3]};
                if (a.hitFlash > 0.0f) { bc.x = 1.4f; bc.y = 0.4f; bc.z = 0.4f; }
                shaders.skinnedPbr.SetV4("u_baseColor", bc);
                shaders.skinnedPbr.SetF1("u_metallic", p.metallic);
                shaders.skinnedPbr.SetF1("u_roughness", p.roughness);

                int32_t hb = (p.texBase >= 0 && p.texBase < int32_t(charBank.textures.size())) ? p.texBase : -1;
                int32_t hn = (p.texNorm >= 0 && p.texNorm < int32_t(charBank.textures.size())) ? p.texNorm : -1;
                if (hb != lastChBase) {
                    lastChBase = hb;
                    shaders.skinnedPbr.SetI1("u_hasBase", hb >= 0 ? 1 : 0);
                    if (hb >= 0) {
                        glActiveTexture(GL_TEXTURE0);
                        glBindTexture(GL_TEXTURE_2D, charBank.textures[hb]);
                        shaders.skinnedPbr.SetI1("u_texBase", 0);
                    }
                }
                if (hn != lastChNorm) {
                    lastChNorm = hn;
                    shaders.skinnedPbr.SetI1("u_hasNorm", hn >= 0 ? 1 : 0);
                    if (hn >= 0) {
                        glActiveTexture(GL_TEXTURE1);
                        glBindTexture(GL_TEXTURE_2D, charBank.textures[hn]);
                        shaders.skinnedPbr.SetI1("u_texNorm", 1);
                    }
                }
                glBindVertexArray(p.vao);
                glDrawElements(GL_TRIANGLES, p.indexCount, GL_UNSIGNED_INT, nullptr);
            }

            if (a.alive && a.vehicleIdx < 0 && distSq < 38.0f * 38.0f) {
                const WeaponSpec& wSpec = kWeapons[int(a.weapon)];
                if (wSpec.modelId && wSpec.modelId[0]) {
                    bool isAiming = (a.curClip == "pistol_idle" || a.curClip == "pistol_shoot" ||
                                     a.lockedClip == "pistol_shoot" || (i == 0 && (touch.aimHeld || touch.fireHeld)));
                    float aPitch = (i == 0 && isAiming) ? ClampF(-camPitch, -0.42f, 0.42f) : 0.0f;
                    Mat4 handW = M * BuildWeaponAttachmentMatrix(skelEval, wSpec, isAiming, aPitch);
                    attachments.push_back({handW, wSpec.modelId, AccessoryKind::NONE});
                }
                if (a.acc != AccessoryKind::NONE) {
                    int bone = (a.acc == AccessoryKind::DETECTIVE_BADGE) ? B_UPPER_CHEST : B_HEAD;
                    Mat4 accW = M * Mat4::Translate(skelEval.worldPos[bone]) * Mat4::FromQuat(skelEval.worldDelta[bone]);
                    attachments.push_back({accW, "", a.acc});
                    if (a.acc == AccessoryKind::SHADES_CHAIN || a.acc == AccessoryKind::DRILL_BEANIE) {
                        Mat4 chW = M * Mat4::Translate(skelEval.worldPos[B_UPPER_CHEST]) * Mat4::FromQuat(skelEval.worldDelta[B_UPPER_CHEST]);
                        attachments.push_back({chW, "_chain", AccessoryKind::NONE});
                    }
                }
            }
        }

        // Draw bone-attached weapons & streetwear accessories
        if (!attachments.empty()) {
            glUseProgram(shaders.worldPbr.prog);
            bindCommonLight(shaders.worldPbr);
            for (int k = 0; k < 4; ++k) { lastTex[k] = -99; lastHas[k] = -1; }
            lastAlpha = -1; lastDouble = -1;
            for (const auto& att : attachments) {
                if (!att.modelId.empty() && att.modelId != "_chain") {
                    if (const WorldModel* wm = worldBank.Get(att.modelId)) {
                        drawStaticModel(*wm, att.worldM, false);
                    }
                } else {
                    shaders.worldPbr.SetM4("u_model", att.worldM);
                    shaders.worldPbr.SetM4("u_mvp", vp * att.worldM);
                    shaders.worldPbr.SetV4("u_baseColor", {1, 1, 1, 1});
                    shaders.worldPbr.SetV3("u_emissive", {0, 0, 0});
                    shaders.worldPbr.SetF1("u_metallic", att.modelId == "_chain" || att.acc == AccessoryKind::DETECTIVE_BADGE ? 0.85f : 0.05f);
                    shaders.worldPbr.SetF1("u_roughness", att.modelId == "_chain" ? 0.20f : 0.55f);
                    applyTexState(-1, -1, -1, -1, false, false);
                    if (att.modelId == "_chain") chainMesh.Draw();
                    else if (att.acc == AccessoryKind::SHADES_CHAIN) shadesMesh.Draw();
                    else if (att.acc == AccessoryKind::DRILL_BEANIE) beanieMesh.Draw();
                    else if (att.acc == AccessoryKind::DETECTIVE_BADGE) badgeMesh.Draw();
                    else if (att.acc == AccessoryKind::COMMANDER_CAP) capMesh.Draw();
                    else if (att.acc == AccessoryKind::RIVAL_BANDANA) bandanaMesh.Draw();
                }
            }
        }

        // 5. Bullet Tracers
        if (!entities.traces.empty()) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE);
            glUseProgram(shaders.fx.prog);
            shaders.fx.SetM4("u_vp", vp);
            struct FxV { float x, y, z, u, v, r, g, b, a; };
            std::vector<FxV> fv;
            for (const auto& tr : entities.traces) {
                Vec3 side = (tr.end - tr.start).Cross(camPos - tr.start).Normalized() * 0.03f;
                float a = ClampF(tr.life / 0.14f, 0.0f, 1.0f);
                Vec4 c{tr.color.x, tr.color.y, tr.color.z, a};
                Vec3 p0 = tr.start - side, p1 = tr.start + side, p2 = tr.end + side, p3 = tr.end - side;
                fv.push_back({p0.x, p0.y, p0.z, 0.5f, 0.5f, c.x, c.y, c.z, c.w});
                fv.push_back({p1.x, p1.y, p1.z, 0.5f, 0.5f, c.x, c.y, c.z, c.w});
                fv.push_back({p2.x, p2.y, p2.z, 0.5f, 0.5f, c.x, c.y, c.z, c.w});
                fv.push_back({p0.x, p0.y, p0.z, 0.5f, 0.5f, c.x, c.y, c.z, c.w});
                fv.push_back({p2.x, p2.y, p2.z, 0.5f, 0.5f, c.x, c.y, c.z, c.w});
                fv.push_back({p3.x, p3.y, p3.z, 0.5f, 0.5f, c.x, c.y, c.z, c.w});
            }
            glBindVertexArray(fxVao);
            glBindBuffer(GL_ARRAY_BUFFER, fxVbo);
            glBufferData(GL_ARRAY_BUFFER, fv.size() * sizeof(FxV), fv.data(), GL_DYNAMIC_DRAW);
            glDrawArrays(GL_TRIANGLES, 0, GLsizei(fv.size()));
            glDisable(GL_BLEND);
        }

        // 6. Blit Scaled 3D Scene FBO to Full-Resolution Native Window
        if (useOffscreen) {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, winW, winH);
            glDisable(GL_DEPTH_TEST);
            glDisable(GL_CULL_FACE);
            glDisable(GL_BLEND);
            glUseProgram(shaders.blit.prog);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, sceneTex);
            shaders.blit.SetI1("u_tex", 0);
            glBindVertexArray(skyVao);
            glDrawArrays(GL_TRIANGLES, 0, 6);
        }

        // 7. Crisp Native-Res 2D UI & Controls (2 draw calls total, zero per-frame JNI calls!)
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glUseProgram(shaders.ui.prog);
        shaders.ui.SetV2("u_screen", float(winW), float(winH));

        ui.Begin(float(winW), float(winH), displayDensity, ui.safeL, ui.safeT, ui.safeR, ui.safeB);
        ui.hasLockRing = false;
        if (!ui.inMainMenu && (touch.aimHeld || touch.fireHeld)) {
            if (const Actor* pl = entities.Player()) {
                if (pl->vehicleIdx < 0) {
                    int lockIdx = FindBestAimTarget(*pl, camPos, camFwd);
                    if (lockIdx >= 0) {
                        const Actor& tgt = entities.actors[lockIdx];
                        Vec3 wp = tgt.pos + Vec3{0, 1.15f, 0};
                        float clipX = vp.m[0]*wp.x + vp.m[4]*wp.y + vp.m[8]*wp.z  + vp.m[12];
                        float clipY = vp.m[1]*wp.x + vp.m[5]*wp.y + vp.m[9]*wp.z  + vp.m[13];
                        float clipW = vp.m[3]*wp.x + vp.m[7]*wp.y + vp.m[11]*wp.z + vp.m[15];
                        if (clipW > 0.25f) {
                            float distT = (wp - camPos).Len();
                            if (world.RaycastColliders(camPos, (wp - camPos).Normalized(), distT) >= distT - 0.6f) {
                                ui.hasLockRing = true;
                                ui.lockScreenPos = {(clipX / clipW * 0.5f + 0.5f) * winW, (0.5f - clipY / clipW * 0.5f) * winH};
                                ui.lockHpRatio = ClampF(tgt.hp / std::max(1.0f, tgt.maxHp), 0.0f, 1.0f);
                                ui.lockRingRad = ClampF((110.0f / std::max(2.5f, clipW)) * ui.dp, 18.0f * ui.dp, 42.0f * ui.dp);
                            }
                        }
                    }
                }
            }
        }
        if (ui.inMainMenu) ui.RenderMainMenu(shaders.ui, globalTime);
        else ui.RenderHUD(shaders.ui, story, entities, world, touch, globalTime);
        glDisable(GL_BLEND);

        eglSwapBuffers(display, surface);
    }
};

static int32_t OnInput(android_app* app, AInputEvent* ev) {
    HandsUpApp* game = static_cast<HandsUpApp*>(app->userData);
    if (!game) return 0;
    game->HandleTouchEvent(ev);
    return 1;
}

static void OnAppCmd(android_app* app, int32_t cmd) {
    HandsUpApp* game = static_cast<HandsUpApp*>(app->userData);
    if (!game) return;
    switch (cmd) {
        case APP_CMD_INIT_WINDOW:
            if (app->window && game->InitEGL()) game->InitGLResources();
            break;
        case APP_CMD_WINDOW_RESIZED:
        case APP_CMD_CONFIG_CHANGED:
            game->RefreshDisplayMetrics();
            break;
        case APP_CMD_TERM_WINDOW:
            game->DestroyGLResources();
            game->TermEGL();
            break;
        case APP_CMD_GAINED_FOCUS:
            game->audio.SetMute(false);
            break;
        case APP_CMD_LOST_FOCUS:
            game->audio.SetMute(true);
            break;
        default:
            break;
    }
}

void android_main(android_app* app) {
    HandsUpApp game;
    game.app = app;
    app->userData = &game;
    app->onAppCmd = OnAppCmd;
    app->onInputEvent = OnInput;
    game.AttachJNI();

    auto last = std::chrono::steady_clock::now();
    while (true) {
        int events = 0;
        android_poll_source* source = nullptr;
        while (ALooper_pollOnce(game.display != EGL_NO_DISPLAY ? 0 : -1, nullptr, &events, (void**)&source) >= 0) {
            if (source) source->process(app, source);
            if (app->destroyRequested) {
                game.DestroyGLResources();
                game.TermEGL();
                return;
            }
        }
        auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - last).count();
        last = now;
        dt = ClampF(dt, 0.001f, 0.05f);

        if (game.display != EGL_NO_DISPLAY && game.surface != EGL_NO_SURFACE) {
            game.StepSimulation(dt);
            game.RenderFrame();
        }
    }
}
