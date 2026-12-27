// MyTM 音效与麦克风（跨平台：Linux ALSA / Windows winmm / 其他平台优雅降级）
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace mytm {

enum class Sfx {
    Click,          // UI 点击
    Back,           // UI 返回
    StepGrass,      // 草地脚步
    StepStone,      // 石面脚步
    Dig,            // 挖掘
    Place,          // 放置
    Jump,           // 跳跃
    Land,           // 落地
    Hurt,           // 受伤
    MobCry,         // 生物叫声
    Chat,           // 收到聊天消息
    VoiceOn,        // 开始说话
    VoiceOff,       // 结束说话
    Success,        // 成功提示
    Error,          // 失败提示
    Attack,         // 挥击
    MobHurt,        // 生物受击
    MobDie,         // 生物被击倒
    Eat,            // 进食
    Pickup,         // 采集获得物品
    Empty,          // 无物品 / 无法放置
};

class AudioEngine {
public:
    AudioEngine() = default;
    ~AudioEngine() { shutdown(); }
    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    bool init();
    void shutdown();
    bool available() const { return ready_; }
    void setVolume(float v);
    float volume() const { return volume_; }
    void play(Sfx s);
    void playPcm(const int16_t* data, size_t frames, int rate);
    void setPcmGain(float g) { pcmGain_ = g; }   // 实验性语音增益
    // 移动端（Android / iOS）注入原生 PCM 播放回调：设置后优先于 ALSA / winmm 输出
    using PcmSink = std::function<void(const int16_t* data, size_t frames, int rate)>;
    void setPcmSink(PcmSink sink);

private:
    bool ready_ = false;
    float volume_ = 0.7f;
    float pcmGain_ = 1.0f;
    int lastRate_ = 0;
    void* handle_ = nullptr;   // ALSA snd_pcm_t* / winmm 句柄
    PcmSink pcmSink_;          // 移动端原生输出（可为空）
    void outputPcm(const int16_t* data, size_t frames, int rate);
};

// 麦克风采集（16 kHz 单声道 S16LE，按 V 按住说话）
class MicCapture {
public:
    MicCapture() = default;
    ~MicCapture() { stop(); }
    MicCapture(const MicCapture&) = delete;
    MicCapture& operator=(const MicCapture&) = delete;

    bool start();
    void stop();
    bool active() const { return active_; }
    // 读取一帧（约 40ms = 640 采样），无新数据时返回空
    std::vector<int16_t> read();
    static constexpr int kRate = 16000;
    static constexpr int kFrames = 640;

private:
    bool active_ = false;
    void* handle_ = nullptr;
};

// 生成程序化音效 PCM（便于单测与跨平台复用）
std::vector<int16_t> synthSfx(Sfx s, int rate = 22050);

}  // namespace mytm
