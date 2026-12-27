// MyTM 音效与麦克风实现：程序化合成 + ALSA / winmm 输出
#include "audio/audio.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#if defined(MYTM_GLES) && defined(__APPLE__)
extern "C" void iosAudioInit();
extern "C" void iosAudioPush(const int16_t* data, size_t frames, int rate);
#endif

#ifdef MYTM_HAS_ALSA
#include <alsa/asoundlib.h>
#endif
#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#endif

namespace mytm {
namespace {

float frand(unsigned& s) {
    s = s * 1664525u + 1013904223u;
    return (float)((s >> 8) & 0xffffu) / 65535.0f * 2.0f - 1.0f;
}

int16_t sat(float v) {
    v = std::max(-1.0f, std::min(1.0f, v));
    return (int16_t)(v * 32000.0f);
}

}  // namespace

std::vector<int16_t> synthSfx(Sfx s, int rate) {
    std::vector<int16_t> out;
    unsigned seed = 9001u + (unsigned)s * 37u;
    auto addNoise = [&](float amp, float decay, float lp) {
        float prev = 0.0f;
        for (int i = 0; i < (int)out.size(); ++i) {
            float t = (float)i / (float)out.size();
            float n = frand(seed);
            prev = prev + lp * (n - prev);   // 一阶低通：草地闷、石头脆
            out[i] = sat(out[i] + prev * amp * std::pow(1.0f - t, decay));
        }
    };
    auto addTone = [&](float f0, float f1, float amp, float decay) {
        float ph = 0.0f;
        for (int i = 0; i < (int)out.size(); ++i) {
            float t = (float)i / (float)out.size();
            float f = f0 + (f1 - f0) * t;
            ph += 2.0f * 3.14159265f * f / (float)rate;
            out[i] = sat(out[i] + std::sin(ph) * amp * std::pow(1.0f - t, decay));
        }
    };

    switch (s) {
        case Sfx::Click:
            out.assign(rate * 45 / 1000, 0);
            addTone(660, 880, 0.22f, 3.0f);
            break;
        case Sfx::Back:
            out.assign(rate * 50 / 1000, 0);
            addTone(520, 320, 0.20f, 3.0f);
            break;
        case Sfx::StepGrass:
            out.assign(rate * 75 / 1000, 0);
            addNoise(0.22f, 3.2f, 0.32f);
            addTone(110, 70, 0.08f, 4.0f);
            break;
        case Sfx::StepStone:
            out.assign(rate * 60 / 1000, 0);
            addNoise(0.24f, 4.0f, 0.72f);
            addTone(240, 140, 0.10f, 5.0f);
            break;
        case Sfx::Dig:
            out.assign(rate * 140 / 1000, 0);
            addNoise(0.30f, 2.4f, 0.55f);
            addTone(180, 90, 0.16f, 2.6f);
            break;
        case Sfx::Place:
            out.assign(rate * 110 / 1000, 0);
            addNoise(0.22f, 3.0f, 0.45f);
            addTone(150, 230, 0.18f, 3.2f);
            break;
        case Sfx::Jump:
            out.assign(rate * 130 / 1000, 0);
            addTone(240, 520, 0.20f, 1.6f);
            break;
        case Sfx::Land:
            out.assign(rate * 100 / 1000, 0);
            addNoise(0.18f, 3.4f, 0.28f);
            addTone(130, 55, 0.20f, 3.0f);
            break;
        case Sfx::Hurt:
            out.assign(rate * 220 / 1000, 0);
            addTone(300, 120, 0.26f, 1.8f);
            addNoise(0.14f, 2.2f, 0.60f);
            break;
        case Sfx::MobCry:
            out.assign(rate * 320 / 1000, 0);
            addTone(420, 560, 0.16f, 1.0f);
            addTone(560, 380, 0.13f, 1.8f);
            break;
        case Sfx::Chat:
            out.assign(rate * 120 / 1000, 0);
            addTone(780, 1040, 0.16f, 2.4f);
            break;
        case Sfx::VoiceOn:
            out.assign(rate * 90 / 1000, 0);
            addTone(540, 720, 0.18f, 2.6f);
            break;
        case Sfx::VoiceOff:
            out.assign(rate * 90 / 1000, 0);
            addTone(720, 480, 0.16f, 2.6f);
            break;
        case Sfx::Success:
            out.assign(rate * 260 / 1000, 0);
            addTone(520, 520, 0.16f, 1.4f);
            for (int i = rate * 90 / 1000; i < (int)out.size(); ++i) {
                float ph = 2.0f * 3.14159265f * 780.0f * (float)(i - rate * 90 / 1000) / (float)rate;
                out[i] = sat(out[i] + std::sin(ph) * 0.17f *
                             std::pow(1.0f - (float)(i - rate * 90 / 1000) / (float)(out.size() - rate * 90 / 1000), 1.8f));
            }
            break;
        case Sfx::Error:
            out.assign(rate * 200 / 1000, 0);
            addTone(260, 190, 0.22f, 1.6f);
            break;
        case Sfx::Attack:
            out.assign(rate * 90 / 1000, 0);
            addNoise(0.20f, 5.0f, 0.85f);
            addTone(520, 240, 0.12f, 3.5f);
            break;
        case Sfx::MobHurt:
            out.assign(rate * 180 / 1000, 0);
            addTone(560, 320, 0.22f, 2.2f);
            addNoise(0.10f, 3.0f, 0.50f);
            break;
        case Sfx::MobDie:
            out.assign(rate * 260 / 1000, 0);
            addTone(520, 140, 0.22f, 1.8f);
            addTone(260, 90, 0.14f, 2.4f);
            break;
        case Sfx::Eat:
            out.assign(rate * 170 / 1000, 0);
            addNoise(0.26f, 2.2f, 0.30f);
            addTone(210, 150, 0.10f, 3.2f);
            break;
        case Sfx::Pickup:
            out.assign(rate * 110 / 1000, 0);
            addTone(760, 1180, 0.18f, 2.8f);
            break;
        case Sfx::Empty:
            out.assign(rate * 120 / 1000, 0);
            addTone(180, 140, 0.18f, 2.6f);
            break;
    }
    return out;
}

void AudioEngine::setPcmSink(PcmSink sink) {
    pcmSink_ = std::move(sink);
    if (pcmSink_) ready_ = true;   // 由平台原生音频输出接管，无需 ALSA / winmm
}

bool AudioEngine::init() {
    if (ready_) return true;
    if (pcmSink_) { ready_ = true; return true; }
#ifdef MYTM_HAS_ALSA
    snd_pcm_t* pcm = nullptr;
    if (snd_pcm_open(&pcm, "default", SND_PCM_STREAM_PLAYBACK, SND_PCM_NONBLOCK) == 0) {
        snd_pcm_set_params(pcm, SND_PCM_FORMAT_S16_LE, SND_PCM_ACCESS_RW_INTERLEAVED,
                           1, 22050, 1, 80000);
        handle_ = pcm;
        ready_ = true;
    } else {
        std::printf("[audio] ALSA 播放设备不可用，已静音降级\n");
    }
#elif defined(_WIN32)
    ready_ = true;
#elif defined(MYTM_GLES) && defined(__APPLE__)
    iosAudioInit();
    ready_ = true;
#endif
    return ready_;
}

void AudioEngine::shutdown() {
#ifdef MYTM_HAS_ALSA
    if (handle_) {
        snd_pcm_close((snd_pcm_t*)handle_);
        handle_ = nullptr;
    }
#endif
    ready_ = false;
}

void AudioEngine::setVolume(float v) { volume_ = std::max(0.0f, std::min(1.0f, v)); }

void AudioEngine::outputPcm(const int16_t* data, size_t frames, int rate) {
    if (!ready_ || !data || !frames || volume_ <= 0.001f) return;
    std::vector<int16_t> buf(data, data + frames);
    float gain = volume_ * pcmGain_;
    if (gain > 2.0f) gain = 2.0f;
    if (gain < 0.999f || gain > 1.001f) {
        for (auto& v : buf) {
            float x = v * gain;
            if (x > 32767.0f) x = 32767.0f;
            if (x < -32768.0f) x = -32768.0f;
            v = (int16_t)x;
        }
    }
    if (pcmSink_) {
        pcmSink_(buf.data(), buf.size(), rate);
        return;
    }
#if defined(MYTM_GLES) && defined(__APPLE__)
    iosAudioPush(buf.data(), buf.size(), rate);
    return;
#endif
#ifdef MYTM_HAS_ALSA
    snd_pcm_t* pcm = (snd_pcm_t*)handle_;
    if (lastRate_ != rate) {
        snd_pcm_set_params(pcm, SND_PCM_FORMAT_S16_LE, SND_PCM_ACCESS_RW_INTERLEAVED,
                           1, rate, 1, 80000);
        lastRate_ = rate;
    }
    snd_pcm_writei(pcm, buf.data(), frames);
#elif defined(_WIN32)
    WAVEFORMATEX wf{};
    wf.wFormatTag = WAVE_FORMAT_PCM;
    wf.nChannels = 1;
    wf.nSamplesPerSec = (DWORD)rate;
    wf.wBitsPerSample = 16;
    wf.nBlockAlign = 2;
    wf.nAvgBytesPerSec = (DWORD)(rate * 2);
    HWAVEOUT hwo = nullptr;
    if (waveOutOpen(&hwo, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL) == MMSYSERR_NOERROR) {
        WAVEHDR hdr{};
        hdr.lpData = (LPSTR)buf.data();
        hdr.dwBufferLength = (DWORD)(buf.size() * sizeof(int16_t));
        if (waveOutPrepareHeader(hwo, &hdr, sizeof(hdr)) == MMSYSERR_NOERROR) {
            waveOutWrite(hwo, &hdr, sizeof(hdr));
            while (!(hdr.dwFlags & WHDR_DONE)) Sleep(1);
            waveOutUnprepareHeader(hwo, &hdr, sizeof(hdr));
        }
        waveOutClose(hwo);
    }
#else
    (void)rate;
#endif
}

void AudioEngine::play(Sfx s) {
    if (!ready_ || volume_ <= 0.001f) return;
    auto pcm = synthSfx(s);
    outputPcm(pcm.data(), pcm.size(), 22050);
}

void AudioEngine::playPcm(const int16_t* data, size_t frames, int rate) {
    outputPcm(data, frames, rate > 0 ? rate : MicCapture::kRate);
}

bool MicCapture::start() {
    if (active_) return true;
#ifdef MYTM_HAS_ALSA
    snd_pcm_t* pcm = nullptr;
    if (snd_pcm_open(&pcm, "default", SND_PCM_STREAM_CAPTURE, SND_PCM_NONBLOCK) != 0) {
        std::printf("[audio] 麦克风设备不可用\n");
        return false;
    }
    if (snd_pcm_set_params(pcm, SND_PCM_FORMAT_S16_LE, SND_PCM_ACCESS_RW_INTERLEAVED,
                           1, kRate, 1, 60000) < 0) {
        snd_pcm_close(pcm);
        return false;
    }
    handle_ = pcm;
    active_ = true;
    return true;
#else
    return false;
#endif
}

void MicCapture::stop() {
#ifdef MYTM_HAS_ALSA
    if (handle_) {
        snd_pcm_close((snd_pcm_t*)handle_);
        handle_ = nullptr;
    }
#endif
    active_ = false;
}

std::vector<int16_t> MicCapture::read() {
    std::vector<int16_t> out;
    if (!active_) return out;
#ifdef MYTM_HAS_ALSA
    std::vector<int16_t> buf(kFrames);
    snd_pcm_sframes_t n = snd_pcm_readi((snd_pcm_t*)handle_, buf.data(), kFrames);
    if (n > 0) out.assign(buf.begin(), buf.begin() + n);
    else if (n == -EPIPE) snd_pcm_prepare((snd_pcm_t*)handle_);
#endif
    return out;
}

}  // namespace mytm
