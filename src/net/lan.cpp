// MyTM 局域网联机实现（Windows winsock2 / POSIX BSD socket）
#include "net/lan.h"
#include "core/brand.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#define MYTM_SEND_FLAGS 0
#else
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
using SOCKET = int;
#define MYTM_SEND_FLAGS MSG_NOSIGNAL
#endif

namespace {

bool netInit() {
#ifdef _WIN32
    static bool inited = [] {
        WSADATA wsa;
        return WSAStartup(MAKEWORD(2, 2), &wsa) == 0;
    }();
    return inited;
#else
    return true;
#endif
}

bool validSock(intptr_t s) {
#ifdef _WIN32
    return s != static_cast<intptr_t>(INVALID_SOCKET);
#else
    return s >= 0;
#endif
}

void setTimeouts(intptr_t s, int ms) {
#ifdef _WIN32
    DWORD t = (DWORD)ms;
    setsockopt((SOCKET)s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&t, sizeof(t));
    setsockopt((SOCKET)s, SOL_SOCKET, SO_SNDTIMEO, (const char*)&t, sizeof(t));
#else
    struct timeval t;
    t.tv_sec = ms / 1000;
    t.tv_usec = (ms % 1000) * 1000;
    setsockopt((int)s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof(t));
    setsockopt((int)s, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof(t));
#endif
}

void setNoDelay(intptr_t s) {
    int on = 1;
#ifdef _WIN32
    setsockopt((SOCKET)s, IPPROTO_TCP, TCP_NODELAY, (const char*)&on, sizeof(on));
#else
    setsockopt((int)s, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
#endif
}

void shutdownAndClose(intptr_t s) {
    if (!validSock(s)) return;
#ifdef _WIN32
    shutdown((SOCKET)s, SD_BOTH);
    closesocket((SOCKET)s);
#else
    shutdown((int)s, SHUT_RDWR);
    ::close((int)s);
#endif
}

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    size_t start = 0;
    while (start <= s.size()) {
        size_t p = s.find(sep, start);
        if (p == std::string::npos) { out.push_back(s.substr(start)); break; }
        out.push_back(s.substr(start, p - start));
        start = p + 1;
    }
    return out;
}

bool recvLine(intptr_t s, std::string& out) {
    out.clear();
    for (int i = 0; i < 16384; ++i) {
        char c = 0;
#ifdef _WIN32
        int n = recv((SOCKET)s, &c, 1, 0);
#else
        ssize_t n = recv((int)s, &c, 1, 0);
#endif
        if (n <= 0) return false;
        if (c == '\n') return true;
        if (c != '\r') out.push_back(c);
    }
    return false;
}

const char* kB64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
std::string b64Encode(const uint8_t* data, size_t len) {
    std::string out;
    out.reserve((len + 2) / 3 * 4);
    for (size_t i = 0; i < len; i += 3) {
        uint32_t v = (uint32_t)data[i] << 16;
        if (i + 1 < len) v |= (uint32_t)data[i + 1] << 8;
        if (i + 2 < len) v |= (uint32_t)data[i + 2];
        out.push_back(kB64[(v >> 18) & 63]);
        out.push_back(kB64[(v >> 12) & 63]);
        out.push_back(i + 1 < len ? kB64[(v >> 6) & 63] : '=');
        out.push_back(i + 2 < len ? kB64[v & 63] : '=');
    }
    return out;
}

std::vector<uint8_t> b64Decode(const std::string& s) {
    std::vector<uint8_t> out;
    auto val = [](char c) -> int {
        const char* p = std::strchr(kB64, c);
        return p ? (int)(p - kB64) : -1;
    };
    uint32_t acc = 0;
    int bits = 0;
    for (char c : s) {
        if (c == '=') break;
        int v = val(c);
        if (v < 0) continue;
        acc = (acc << 6) | (uint32_t)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back((uint8_t)((acc >> bits) & 0xff));
        }
    }
    return out;
}

std::string escapeBar(std::string s) {
    for (char& c : s) if (c == '|' || c == '\n' || c == '\r') c = ' ';
    return s;
}

}  // namespace

double LanSession::nowSec() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

void LanSession::closeSock(Sock& s) {
    shutdownAndClose(s);
    s = -1;
}

bool LanSession::sendLine(Sock sock, const std::string& line) {
    if (!validSock(sock)) return false;
    std::string data = line + "\n";
    size_t sent = 0;
    while (sent < data.size()) {
#ifdef _WIN32
        int n = send((SOCKET)sock, data.data() + sent, (int)(data.size() - sent), MYTM_SEND_FLAGS);
#else
        ssize_t n = send((int)sock, data.data() + sent, data.size() - sent, MYTM_SEND_FLAGS);
#endif
        if (n <= 0) return false;
        sent += (size_t)n;
    }
    return true;
}

void LanSession::forwardLine(const std::string& line, Sock except) {
    std::lock_guard<std::mutex> lk(mu_);
    for (Sock c : clients_)
        if (c != except) sendLine(c, line);
}

bool LanSession::host(const std::string& name) {
    stop();
    if (!netInit()) return false;
    localName_ = name.empty() ? "PLAYER" : name;

    listenSock_ = (Sock)::socket(AF_INET, SOCK_STREAM, 0);
    if (!validSock(listenSock_)) return false;
    int reuse = 1;
#ifdef _WIN32
    setsockopt((SOCKET)listenSock_, SOL_SOCKET, SO_REUSEADDR, (const char*)&reuse, sizeof(reuse));
#else
    setsockopt((int)listenSock_, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
#endif
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(kTcpPort);
    if (::bind((SOCKET)listenSock_, (sockaddr*)&addr, sizeof(addr)) < 0 ||
        ::listen((SOCKET)listenSock_, kMaxClients) < 0) {
        closeSock(listenSock_);
        return false;
    }
    setTimeouts(listenSock_, 300);

    udpSock_ = (Sock)::socket(AF_INET, SOCK_DGRAM, 0);
    if (!validSock(udpSock_)) { closeSock(listenSock_); return false; }
#ifdef _WIN32
    setsockopt((SOCKET)udpSock_, SOL_SOCKET, SO_REUSEADDR, (const char*)&reuse, sizeof(reuse));
#else
    setsockopt((int)udpSock_, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
#endif
    sockaddr_in uaddr{};
    uaddr.sin_family = AF_INET;
    uaddr.sin_addr.s_addr = htonl(INADDR_ANY);
    uaddr.sin_port = htons(kDiscoverPort);
    if (::bind((SOCKET)udpSock_, (sockaddr*)&uaddr, sizeof(uaddr)) < 0) {
        closeSock(udpSock_);
        closeSock(listenSock_);
        return false;
    }
    setTimeouts(udpSock_, 300);

    mode_ = Mode::Host;
    running_ = true;
    connected_ = true;
    udpThread_ = std::thread(&LanSession::udpLoop, this);
    acceptThread_ = std::thread(&LanSession::acceptLoop, this);
    return true;
}

bool LanSession::scan() {
    stop();
    if (!netInit()) return false;
    udpSock_ = (Sock)::socket(AF_INET, SOCK_DGRAM, 0);
    if (!validSock(udpSock_)) return false;
    int on = 1;
#ifdef _WIN32
    setsockopt((SOCKET)udpSock_, SOL_SOCKET, SO_BROADCAST, (const char*)&on, sizeof(on));
#else
    setsockopt((int)udpSock_, SOL_SOCKET, SO_BROADCAST, &on, sizeof(on));
#endif
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = 0;
    if (::bind((SOCKET)udpSock_, (sockaddr*)&addr, sizeof(addr)) < 0) {
        closeSock(udpSock_);
        return false;
    }
    setTimeouts(udpSock_, 250);
    mode_ = Mode::Scan;
    running_ = true;
    udpThread_ = std::thread(&LanSession::udpLoop, this);
    return true;
}

bool LanSession::join(const std::string& addr, uint16_t port, const std::string& name) {
    stop();
    if (!netInit()) return false;
    localName_ = name.empty() ? "PLAYER" : name;
    serverSock_ = (Sock)::socket(AF_INET, SOCK_STREAM, 0);
    if (!validSock(serverSock_)) return false;
    setNoDelay(serverSock_);
    setTimeouts(serverSock_, 4000);
    sockaddr_in remote{};
    remote.sin_family = AF_INET;
    remote.sin_port = htons(port ? port : kTcpPort);
    if (inet_pton(AF_INET, addr.c_str(), &remote.sin_addr) != 1 ||
        ::connect((SOCKET)serverSock_, (sockaddr*)&remote, sizeof(remote)) < 0) {
        closeSock(serverSock_);
        return false;
    }
    setTimeouts(serverSock_, 500);
    mode_ = Mode::Client;
    running_ = true;
    connected_ = true;
    sendLine(serverSock_, std::string("HELLO|") + localName_);
    readers_.emplace_back(&LanSession::clientLoop, this, serverSock_, 0, false);
    return true;
}

void LanSession::udpLoop() {
    std::string payload = std::string(mytm::kLanMagicDiscover) + "\n";
    double nextBroadcast = 0.0;
    char buf[512];
    while (running_) {
        if (mode_ == Mode::Scan) {
            double t = nowSec();
            if (t >= nextBroadcast) {
                sockaddr_in dst{};
                dst.sin_family = AF_INET;
                dst.sin_addr.s_addr = htonl(INADDR_BROADCAST);
                dst.sin_port = htons(kDiscoverPort);
                int on = 1;
#ifdef _WIN32
                setsockopt((SOCKET)udpSock_, SOL_SOCKET, SO_BROADCAST, (const char*)&on, sizeof(on));
                sendto((SOCKET)udpSock_, payload.data(), (int)payload.size(), 0,
                       (sockaddr*)&dst, sizeof(dst));
#else
                setsockopt((int)udpSock_, SOL_SOCKET, SO_BROADCAST, &on, sizeof(on));
                sendto((int)udpSock_, payload.data(), payload.size(), 0,
                       (sockaddr*)&dst, sizeof(dst));
#endif
                nextBroadcast = t + 1.0;
            }
        }
        sockaddr_in from{};
        socklen_t flen = sizeof(from);
#ifdef _WIN32
        int n = recvfrom((SOCKET)udpSock_, buf, sizeof(buf), 0, (sockaddr*)&from, &flen);
#else
        ssize_t n = recvfrom((int)udpSock_, buf, sizeof(buf), 0, (sockaddr*)&from, &flen);
#endif
        if (n <= 0) continue;
        std::string msg(buf, (size_t)n);
        char ip[64] = "127.0.0.1";
        inet_ntop(AF_INET, &from.sin_addr, ip, sizeof(ip));
        std::lock_guard<std::mutex> lk(mu_);
        if (mode_ == Mode::Host && msg.find(mytm::kLanMagicDiscover) != std::string::npos) {
            char reply[256];
            std::snprintf(reply, sizeof(reply), "%s|%s|%u\n",
                          mytm::kLanMagicAck, localName_.c_str(), (unsigned)kTcpPort);
#ifdef _WIN32
            sendto((SOCKET)udpSock_, reply, (int)std::strlen(reply), 0, (sockaddr*)&from, sizeof(from));
#else
            sendto((int)udpSock_, reply, std::strlen(reply), 0, (sockaddr*)&from, sizeof(from));
#endif
        } else if (mode_ == Mode::Scan && msg.find(mytm::kLanMagicAck) != std::string::npos) {
            auto parts = split(msg, '|');
            if (parts.size() >= 3) {
                LanPeer p;
                p.name = parts[1];
                p.addr = ip;
                p.port = (uint16_t)std::atoi(parts[2].c_str());
                p.lastSeen = nowSec();
                bool found = false;
                for (auto& e : peers_) {
                    if (e.addr == p.addr && e.port == p.port) { e = p; found = true; break; }
                }
                if (!found) peers_.push_back(p);
            }
        }
    }
}

void LanSession::acceptLoop() {
    while (running_) {
        fd_set fds;
        FD_ZERO(&fds);
#ifdef _WIN32
        FD_SET((SOCKET)listenSock_, &fds);
        timeval tv{0, 300000};
        int r = select(0, &fds, nullptr, nullptr, &tv);
#else
        FD_SET((int)listenSock_, &fds);
        timeval tv{0, 300000};
        int r = select((int)listenSock_ + 1, &fds, nullptr, nullptr, &tv);
#endif
        if (r <= 0) continue;
        sockaddr_in cli{};
        socklen_t clen = sizeof(cli);
#ifdef _WIN32
        Sock c = (Sock)accept((SOCKET)listenSock_, (sockaddr*)&cli, &clen);
#else
        Sock c = (Sock)accept((int)listenSock_, (sockaddr*)&cli, &clen);
#endif
        if (!validSock(c)) continue;
        setNoDelay(c);
        setTimeouts(c, 500);
        int slot = 0;
        {
            std::lock_guard<std::mutex> lk(mu_);
            if ((int)clients_.size() >= kMaxClients) {
                shutdownAndClose(c);
                continue;
            }
            slot = nextSlot_++;
            clients_.push_back(c);
            clientSlots_[c] = slot;
            RemotePlayer rp;
            rp.slot = slot;
            rp.name = "PLAYER";
            rp.lastSeen = nowSec();
            players_[slot] = rp;
        }
        readers_.emplace_back(&LanSession::clientLoop, this, c, slot, true);
    }
}

void LanSession::clientLoop(Sock sock, int slot, bool isHostSide) {
    std::string line;
    while (running_ && recvLine(sock, line)) {
        auto parts = split(line, '|');
        if (parts.empty()) continue;
        const std::string& tag = parts[0];
        if (tag == "HELLO" && isHostSide && parts.size() >= 2) {
            std::lock_guard<std::mutex> lk(mu_);
            auto it = players_.find(slot);
            if (it != players_.end()) it->second.name = parts[1];
        } else if (tag == "P" && parts.size() >= 8) {
            RemotePlayer rp;
            rp.slot = slot;
            rp.name = parts[1];
            rp.x = (float)std::atof(parts[2].c_str());
            rp.y = (float)std::atof(parts[3].c_str());
            rp.z = (float)std::atof(parts[4].c_str());
            rp.yaw = (float)std::atof(parts[5].c_str());
            rp.pitch = (float)std::atof(parts[6].c_str());
            rp.skin = parts[7];
            rp.lastSeen = nowSec();
            {
                std::lock_guard<std::mutex> lk(mu_);
                players_[slot] = rp;
            }
            if (isHostSide) forwardLine(line, sock);
        } else if (tag == "B" && parts.size() >= 5) {
            BlockEdit e;
            e.x = std::atoi(parts[1].c_str());
            e.y = std::atoi(parts[2].c_str());
            e.z = std::atoi(parts[3].c_str());
            e.block = (uint8_t)std::atoi(parts[4].c_str());
            {
                std::lock_guard<std::mutex> lk(mu_);
                pendingEdits_.push_back(e);
            }
            if (isHostSide) forwardLine(line, sock);
        } else if (tag == "CHAT" && parts.size() >= 3) {
            ChatMessage msg;
            msg.name = parts[1];
            msg.text = parts[2];
            msg.time = nowSec();
            {
                std::lock_guard<std::mutex> lk(mu_);
                pendingChats_.push_back(msg);
            }
            if (isHostSide) forwardLine(line, sock);
        } else if (tag == "VOICE" && parts.size() >= 4) {
            VoicePacket vp;
            vp.name = parts[1];
            vp.rate = std::atoi(parts[2].c_str());
            auto bytes = b64Decode(parts[3]);
            size_t frames = bytes.size() / 2;
            vp.pcm.resize(frames);
            if (frames) std::memcpy(vp.pcm.data(), bytes.data(), frames * 2);
            vp.time = nowSec();
            {
                std::lock_guard<std::mutex> lk(mu_);
                pendingVoices_.push_back(vp);
            }
            if (isHostSide) forwardLine(line, sock);
        }
    }
    dropClient(sock);
}

void LanSession::dropClient(Sock sock) {
    {
        std::lock_guard<std::mutex> lk(mu_);
        auto it = clientSlots_.find(sock);
        if (it != clientSlots_.end()) {
            players_.erase(it->second);
            clientSlots_.erase(it);
        }
        clients_.erase(std::remove(clients_.begin(), clients_.end(), sock), clients_.end());
    }
    if (sock == serverSock_) {
        connected_ = false;
        closeSock(serverSock_);
    } else {
        shutdownAndClose(sock);
    }
}

int LanSession::connectedCount() const {
    std::lock_guard<std::mutex> lk(mu_);
    return (mode_ == Mode::Host ? 1 : 0) + (int)clients_.size();
}

std::vector<LanPeer> LanSession::peers() const {
    std::lock_guard<std::mutex> lk(mu_);
    std::vector<LanPeer> out;
    double t = nowSec();
    for (const auto& p : peers_)
        if (t - p.lastSeen < 6.0) out.push_back(p);
    return out;
}

std::vector<RemotePlayer> LanSession::remotePlayers() const {
    std::lock_guard<std::mutex> lk(mu_);
    std::vector<RemotePlayer> out;
    double t = nowSec();
    for (const auto& kv : players_)
        if (t - kv.second.lastSeen < 10.0) out.push_back(kv.second);
    return out;
}

void LanSession::sendPlayer(float x, float y, float z, float yaw, float pitch,
                            const std::string& skin) {
    if (!isActive()) return;
    char line[512];
    std::snprintf(line, sizeof(line), "P|%s|%.3f|%.3f|%.3f|%.3f|%.3f|%s",
                  localName_.c_str(), x, y, z, yaw, pitch, skin.c_str());
    if (isHost())
        forwardLine(line, -1);
    else if (connected_)
        sendLine(serverSock_, line);
}

void LanSession::sendBlock(int x, int y, int z, uint8_t block) {
    if (!isActive()) return;
    char line[128];
    std::snprintf(line, sizeof(line), "B|%d|%d|%d|%u", x, y, z, (unsigned)block);
    if (isHost())
        forwardLine(line, -1);
    else if (connected_)
        sendLine(serverSock_, line);
}

void LanSession::sendChat(const std::string& text) {
    if (!isActive() || text.empty()) return;
    std::string line = std::string("CHAT|") + escapeBar(localName_) + "|" + escapeBar(text.substr(0, 140));
    if (isHost()) {
        ChatMessage self{localName_, text.substr(0, 140), nowSec()};
        {
            std::lock_guard<std::mutex> lk(mu_);
            pendingChats_.push_back(self);
        }
        forwardLine(line, -1);
    } else if (connected_) {
        sendLine(serverSock_, line);
    }
}

void LanSession::sendVoice(const int16_t* pcm, size_t frames, int rate) {
    if (!isActive() || !pcm || !frames) return;
    std::string b64 = b64Encode((const uint8_t*)pcm, frames * sizeof(int16_t));
    char head[96];
    std::snprintf(head, sizeof(head), "VOICE|%s|%d|", escapeBar(localName_).c_str(), rate);
    std::string line = std::string(head) + b64;
    if (isHost()) forwardLine(line, -1);
    else if (connected_) sendLine(serverSock_, line);
}

void LanSession::poll(std::vector<BlockEdit>& edits) {
    std::lock_guard<std::mutex> lk(mu_);
    edits.insert(edits.end(), pendingEdits_.begin(), pendingEdits_.end());
    pendingEdits_.clear();
}

void LanSession::pollChat(std::vector<ChatMessage>& out) {
    std::lock_guard<std::mutex> lk(mu_);
    out.insert(out.end(), pendingChats_.begin(), pendingChats_.end());
    pendingChats_.clear();
}

void LanSession::pollVoice(std::vector<VoicePacket>& out) {
    std::lock_guard<std::mutex> lk(mu_);
    out.insert(out.end(), pendingVoices_.begin(), pendingVoices_.end());
    pendingVoices_.clear();
}

void LanSession::stop() {
    running_ = false;
    connected_ = false;
    std::vector<Sock> all;
    {
        std::lock_guard<std::mutex> lk(mu_);
        all = clients_;
        all.push_back(listenSock_);
        all.push_back(udpSock_);
        all.push_back(serverSock_);
        clients_.clear();
        clientSlots_.clear();
        players_.clear();
        peers_.clear();
        pendingEdits_.clear();
        pendingChats_.clear();
        pendingVoices_.clear();
    }
    for (Sock s : all) shutdownAndClose(s);
    if (udpThread_.joinable()) udpThread_.join();
    if (acceptThread_.joinable()) acceptThread_.join();
    for (auto& t : readers_) if (t.joinable()) t.join();
    readers_.clear();
    listenSock_ = udpSock_ = serverSock_ = -1;
    mode_ = Mode::Off;
}
