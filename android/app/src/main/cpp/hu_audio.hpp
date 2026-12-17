#pragma once
#include "hu_math.hpp"
#include <SLES/OpenSLES.h>
#include <SLES/OpenSLES_Android.h>
#include <unordered_map>
#include <vector>
#include <string>
#include <mutex>
#include <cstring>
#include <algorithm>
#include <cmath>

namespace hu {

class AudioEngine {
public:
    static constexpr int kRate = 22050;
    static constexpr int kFramesPerBuf = 1024;

    bool Init() {
        if (slCreateEngine(&engineObj, 0, nullptr, 0, nullptr, nullptr) != SL_RESULT_SUCCESS) return false;
        if ((*engineObj)->Realize(engineObj, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) return false;
        if ((*engineObj)->GetInterface(engineObj, SL_IID_ENGINE, &engineItf) != SL_RESULT_SUCCESS) return false;
        if ((*engineItf)->CreateOutputMix(engineItf, &mixObj, 0, nullptr, nullptr) != SL_RESULT_SUCCESS) return false;
        if ((*mixObj)->Realize(mixObj, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) return false;

        SLDataLocator_AndroidSimpleBufferQueue locBq = {SL_DATALOCATOR_ANDROIDSIMPLEBUFFERQUEUE, 2};
        SLDataFormat_PCM fmt = {
            SL_DATAFORMAT_PCM, 2, SL_SAMPLINGRATE_22_05,
            SL_PCMSAMPLEFORMAT_FIXED_16, SL_PCMSAMPLEFORMAT_FIXED_16,
            SL_SPEAKER_FRONT_LEFT | SL_SPEAKER_FRONT_RIGHT, SL_BYTEORDER_LITTLEENDIAN
        };
        SLDataSource src = {&locBq, &fmt};
        SLDataLocator_OutputMix locMix = {SL_DATALOCATOR_OUTPUTMIX, mixObj};
        SLDataSink sink = {&locMix, nullptr};
        const SLInterfaceID ids[] = {SL_IID_BUFFERQUEUE};
        const SLboolean req[] = {SL_BOOLEAN_TRUE};

        if ((*engineItf)->CreateAudioPlayer(engineItf, &playerObj, &src, &sink, 1, ids, req) != SL_RESULT_SUCCESS) return false;
        if ((*playerObj)->Realize(playerObj, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) return false;
        (*playerObj)->GetInterface(playerObj, SL_IID_PLAY, &playItf);
        (*playerObj)->GetInterface(playerObj, SL_IID_ANDROIDSIMPLEBUFFERQUEUE, &bqItf);
        (*bqItf)->RegisterCallback(bqItf, BufferCallback, this);
        (*playItf)->SetPlayState(playItf, SL_PLAYSTATE_PLAYING);

        for (int b = 0; b < 2; ++b) {
            std::memset(outBuf[b], 0, sizeof(outBuf[b]));
            (*bqItf)->Enqueue(bqItf, outBuf[b], sizeof(outBuf[b]));
        }
        active = true;
        return true;
    }

    bool LoadPack(const uint8_t* data, size_t size) {
        if (!data || size < 12 || std::memcmp(data, "HUAU", 4) != 0) return false;
        size_t off = 4;
        auto rd = [&](void* dst, size_t len) -> bool {
            if (off + len > size) return false;
            std::memcpy(dst, data + off, len);
            off += len;
            return true;
        };
        uint32_t rate = 0, count = 0;
        if (!rd(&rate, 4) || !rd(&count, 4) || rate == 0 || count == 0 || count > 256) return false;

        std::unordered_map<std::string, std::vector<float>> loaded;
        std::vector<int16_t> pcm;
        for (uint32_t i = 0; i < count; ++i) {
            uint16_t nlen = 0;
            uint32_t sc = 0;
            if (!rd(&nlen, 2) || nlen == 0 || nlen > 128) return false;
            std::string name(nlen, '\0');
            if (!rd(&name[0], nlen) || !rd(&sc, 4) || sc > 2000000) return false;
            pcm.resize(sc);
            if (!rd(pcm.data(), sc * sizeof(int16_t))) return false;
            std::vector<float> fl(sc);
            for (uint32_t s = 0; s < sc; ++s) fl[s] = float(pcm[s]) / 32767.0f;
            loaded[name] = std::move(fl);
        }

        std::lock_guard<std::mutex> lk(mtx);
        clips = std::move(loaded);
        ambClip = clips.count("ambience") ? &clips["ambience"] : nullptr;
        sirenClip = clips.count("siren") ? &clips["siren"] : nullptr;
        engClip = clips.count("engine") ? &clips["engine"] : nullptr;
        return true;
    }

    void Play(const std::string& id, float vol = 0.8f, float pan = 0.0f) {
        if (!active || muted) return;
        std::lock_guard<std::mutex> lk(mtx);
        auto it = clips.find(id);
        if (it == clips.end() || it->second.empty()) return;
        if (voices.size() > 24) voices.erase(voices.begin());
        voices.push_back({&it->second, 0.0f, 1.0f, vol * sfxVol, ClampF(pan, -0.8f, 0.8f)});
    }

    void SetContinuous(float engGain, float engPitch, float sirenGain, float ambGain) {
        std::lock_guard<std::mutex> lk(mtx);
        targetEngGain = ClampF(engGain, 0.0f, 1.0f);
        targetEngPitch = ClampF(engPitch, 0.7f, 2.2f);
        targetSirenGain = ClampF(sirenGain, 0.0f, 1.0f);
        targetAmbGain = ClampF(ambGain, 0.0f, 1.0f);
    }

    void SetMute(bool m) { muted = m; }
    void SetMaster(float m) { masterVol = ClampF(m, 0.0f, 1.0f); }

    void Destroy() {
        active = false;
        if (playerObj) { (*playerObj)->Destroy(playerObj); playerObj = nullptr; }
        if (mixObj) { (*mixObj)->Destroy(mixObj); mixObj = nullptr; }
        if (engineObj) { (*engineObj)->Destroy(engineObj); engineObj = nullptr; }
    }

private:
    struct Voice {
        const std::vector<float>* data = nullptr;
        float pos = 0.0f;
        float rate = 1.0f;
        float vol = 0.8f;
        float pan = 0.0f;
    };

    SLObjectItf engineObj = nullptr, mixObj = nullptr, playerObj = nullptr;
    SLEngineItf engineItf = nullptr;
    SLPlayItf playItf = nullptr;
    SLAndroidSimpleBufferQueueItf bqItf = nullptr;

    int16_t outBuf[2][kFramesPerBuf * 2]{};
    int curBuf = 0;
    bool active = false, muted = false;
    float masterVol = 0.9f, sfxVol = 0.85f;

    std::mutex mtx;
    std::unordered_map<std::string, std::vector<float>> clips;
    std::vector<Voice> voices;
    const std::vector<float>* ambClip = nullptr;
    const std::vector<float>* sirenClip = nullptr;
    const std::vector<float>* engClip = nullptr;

    float ambPhase = 0.0f, sirenPhase = 0.0f, engPhase = 0.0f;
    float curEngGain = 0, targetEngGain = 0, targetEngPitch = 1.0f;
    float curSirenGain = 0, targetSirenGain = 0;
    float curAmbGain = 0.35f, targetAmbGain = 0.35f;

    static void BufferCallback(SLAndroidSimpleBufferQueueItf, void* ctx) {
        static_cast<AudioEngine*>(ctx)->FillAndEnqueue();
    }

    static float SampleLoop(const std::vector<float>* c, float& phase, float inc) {
        if (!c || c->empty()) return 0.0f;
        size_t n = c->size();
        size_t i0 = size_t(phase) % n;
        size_t i1 = (i0 + 1) % n;
        float frac = phase - std::floor(phase);
        phase += inc;
        if (phase >= float(n)) phase -= float(n);
        return (*c)[i0] * (1.0f - frac) + (*c)[i1] * frac;
    }

    void FillAndEnqueue() {
        if (!active) return;
        int16_t* dst = outBuf[curBuf];
        curBuf = 1 - curBuf;
        {
            std::lock_guard<std::mutex> lk(mtx);
            for (int f = 0; f < kFramesPerBuf; ++f) {
                float l = 0.0f, r = 0.0f;
                if (!muted) {
                    curAmbGain = LerpF(curAmbGain, targetAmbGain, 0.002f);
                    curEngGain = LerpF(curEngGain, targetEngGain, 0.005f);
                    curSirenGain = LerpF(curSirenGain, targetSirenGain, 0.005f);

                    float a = SampleLoop(ambClip, ambPhase, 1.0f) * curAmbGain * 0.45f;
                    float e = SampleLoop(engClip, engPhase, targetEngPitch) * curEngGain * 0.55f;
                    float s = SampleLoop(sirenClip, sirenPhase, 1.0f) * curSirenGain * 0.48f;
                    l += a + e + s * 0.92f;
                    r += a + e + s * 1.05f;

                    for (size_t vi = 0; vi < voices.size();) {
                        Voice& v = voices[vi];
                        size_t idx = size_t(v.pos);
                        if (!v.data || idx >= v.data->size()) {
                            voices[vi] = voices.back();
                            voices.pop_back();
                            continue;
                        }
                        float smp = (*v.data)[idx] * v.vol;
                        l += smp * (1.0f - std::max(0.0f, v.pan));
                        r += smp * (1.0f + std::min(0.0f, v.pan));
                        v.pos += v.rate;
                        ++vi;
                    }
                    l = std::tanh(l * masterVol);
                    r = std::tanh(r * masterVol);
                }
                dst[f * 2 + 0] = static_cast<int16_t>(ClampF(l, -1.0f, 1.0f) * 32767.0f);
                dst[f * 2 + 1] = static_cast<int16_t>(ClampF(r, -1.0f, 1.0f) * 32767.0f);
            }
        }
        (*bqItf)->Enqueue(bqItf, dst, sizeof(outBuf[0]));
    }
};

} // namespace hu
