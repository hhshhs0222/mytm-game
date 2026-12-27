// MyTM 局域网联机：UDP 房间发现 + TCP 玩家/方块同步（跨平台）
#pragma once
#include <atomic>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct LanPeer {
    std::string name;
    std::string addr;
    uint16_t port = 0;
    double lastSeen = 0.0;
};

struct RemotePlayer {
    int slot = 0;
    std::string name;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float yaw = 0.0f, pitch = 0.0f;
    std::string skin;
    double lastSeen = 0.0;
};

struct BlockEdit {
    int x = 0, y = 0, z = 0;
    uint8_t block = 0;
};

struct ChatMessage {
    std::string name;
    std::string text;
    double time = 0.0;
};

struct VoicePacket {
    std::string name;
    std::vector<int16_t> pcm;
    int rate = 16000;
    double time = 0.0;
};

class LanSession {
public:
    static constexpr uint16_t kDiscoverPort = 28960;
    static constexpr uint16_t kTcpPort = 28961;
    static constexpr int kMaxClients = 8;

    LanSession() = default;
    ~LanSession() { stop(); }
    LanSession(const LanSession&) = delete;
    LanSession& operator=(const LanSession&) = delete;

    bool host(const std::string& name);
    bool scan();
    bool join(const std::string& addr, uint16_t port, const std::string& name);
    void stop();

    bool isHost() const { return mode_ == Mode::Host; }
    bool isClient() const { return mode_ == Mode::Client; }
    bool isActive() const { return mode_ != Mode::Off && mode_ != Mode::Scan; }
    bool isConnected() const { return connected_; }
    int connectedCount() const;
    void setName(const std::string& n) { if (!n.empty()) localName_ = n; }
    const std::string& name() const { return localName_; }

    std::vector<LanPeer> peers() const;
    std::vector<RemotePlayer> remotePlayers() const;

    void sendPlayer(float x, float y, float z, float yaw, float pitch,
                    const std::string& skin);
    void sendBlock(int x, int y, int z, uint8_t block);
    void sendChat(const std::string& text);
    void sendVoice(const int16_t* pcm, size_t frames, int rate);
    void poll(std::vector<BlockEdit>& edits);
    void pollChat(std::vector<ChatMessage>& out);
    void pollVoice(std::vector<VoicePacket>& out);

private:
    enum class Mode { Off, Host, Client, Scan };
    using Sock = intptr_t;

    Mode mode_ = Mode::Off;
    std::atomic<bool> running_{false};
    std::atomic<bool> connected_{false};
    std::string localName_ = "PLAYER";
    Sock listenSock_ = -1;
    Sock udpSock_ = -1;
    Sock serverSock_ = -1;
    std::thread udpThread_;
    std::thread acceptThread_;
    std::vector<std::thread> readers_;

    mutable std::mutex mu_;
    std::map<Sock, int> clientSlots_;
    std::vector<Sock> clients_;
    std::map<int, RemotePlayer> players_;
    std::vector<LanPeer> peers_;
    std::vector<BlockEdit> pendingEdits_;
    std::vector<ChatMessage> pendingChats_;
    std::vector<VoicePacket> pendingVoices_;
    std::string chatName_ = "PLAYER";
    int nextSlot_ = 1;

    void udpLoop();
    void acceptLoop();
    void clientLoop(Sock sock, int slot, bool isHostSide);
    bool sendLine(Sock sock, const std::string& line);
    void forwardLine(const std::string& line, Sock except);
    void dropClient(Sock sock);
    void closeSock(Sock& s);
    static double nowSec();
};
