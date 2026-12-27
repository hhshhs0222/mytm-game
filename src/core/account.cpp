// MyTM · OLKM 账号登录（OAuth 2.0 授权码模式）与游客试玩限时实现
#include "core/account.h"
#include "mod/mod.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET mytm_sock_t;
#define MYTM_INVALID_SOCK INVALID_SOCKET
#define MYTM_CLOSE_SOCK closesocket
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
typedef int mytm_sock_t;
#define MYTM_INVALID_SOCK (-1)
#define MYTM_CLOSE_SOCK ::close
#endif

namespace mytm {

namespace {

double steadyNow() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

std::string decodeObf(const unsigned char* data, size_t n, unsigned char key = 0x5A) {
    std::string s;
    s.resize(n);
    for (size_t i = 0; i < n; ++i) s[i] = (char)(data[i] ^ key);
    return s;
}

std::string randomState() {
    static const char* hex = "0123456789abcdef";
    std::random_device rd;
    std::mt19937_64 gen(((uint64_t)rd() << 32) ^ (uint64_t)rd());
    std::string s;
    for (int i = 0; i < 32; ++i) s += hex[gen() & 15];
    return s;
}

bool extractJsonString(const std::string& s, const std::string& key, std::string& out) {
    std::string pat = "\"" + key + "\"";
    size_t p = s.find(pat);
    if (p == std::string::npos) return false;
    p = s.find(':', p + pat.size());
    if (p == std::string::npos) return false;
    p = s.find('"', p + 1);
    if (p == std::string::npos) return false;
    std::string r;
    for (size_t i = p + 1; i < s.size(); ++i) {
        char c = s[i];
        if (c == '"') break;
        if (c == '\\' && i + 1 < s.size()) {
            ++i;
            char e = s[i];
            if (e == 'n') r += '\n';
            else if (e == 't') r += '\t';
            else if (e == 'r') r += '\r';
            else r += e;
        } else {
            r += c;
        }
    }
    out = r;
    return true;
}

std::string sanitizeLine(const std::string& s) {
    std::string r = s;
    for (char& c : r) {
        if (c == '\n' || c == '\r') c = ' ';
        if (c == '|') c = '/';
    }
    return r;
}

}  // namespace

Account::Account() = default;

std::string Account::issuerBase() {
    const char* env = std::getenv("MYTM_OLKM_BASE");
    if (env && *env) {
        std::string e = env;
        while (!e.empty() && e.back() == '/') e.pop_back();
        return e;
    }
    return "https://dcn1ow9br67n.doubaoapps.com/app/app_17kt59rsmc4";
}

std::string Account::clientId() {
    // OLKM 开发者应用 MyTM 的 client_id（异或混淆，避免被 strings 直接扫出）
    static const unsigned char enc[] = {
        0x35,0x36,0x31,0x37,0x05,0x6a,0x63,0x6b,0x62,0x69,0x3c,0x6c,0x3b,0x39,0x3c,0x3e,
        0x6d,0x39,0x3f,0x63,0x69,0x6f,0x3c,0x6c,0x3b,0x62,0x6a,0x62,0x3e
    };
    static const std::string s = decodeObf(enc, sizeof(enc));
    return s;
}

namespace {
std::string clientSecret() {
    static const unsigned char enc[] = {
        0x35,0x36,0x31,0x37,0x05,0x29,0x31,0x05,0x3c,0x69,0x6d,0x38,0x3e,0x6d,0x38,0x62,
        0x68,0x6a,0x6f,0x62,0x6f,0x69,0x6b,0x6c,0x6d,0x3f,0x6d,0x3f,0x6a,0x3f,0x6b,0x69,
        0x6a,0x3e,0x6f,0x3e,0x6e,0x6b,0x68,0x6d,0x69,0x6a,0x6f,0x6a,0x68,0x6d,0x68,0x6f,
        0x63,0x6e,0x6d,0x3f,0x6c,0x69,0x38,0x63,0x3b,0x6b,0x3e,0x62,0x6e,0x62,0x6b,0x38
    };
    static const std::string s = decodeObf(enc, sizeof(enc));
    return s;
}
}  // namespace

// ---------- 持久化 ----------

static std::string accountPath() {
    namespace fs = std::filesystem;
    std::string dir = ModManager::dataDir() + "/config";
    std::error_code ec;
    fs::create_directories(dir, ec);
    return dir + "/account.ini";
}

void Account::load() {
    loggedIn_ = false;
    accessToken_.clear();
    userId_.clear();
    username_.clear();
    nickname_.clear();
    expiresAt_ = 0.0;
    guestUsed_ = 0.0;
    std::ifstream in(accountPath());
    if (!in) return;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        if (k == "logged_in") loggedIn_ = (v == "1");
        else if (k == "access_token") accessToken_ = v;
        else if (k == "user_id") userId_ = v;
        else if (k == "username") username_ = v;
        else if (k == "nickname") nickname_ = v;
        else if (k == "expires_at") expiresAt_ = std::atof(v.c_str());
        else if (k == "guest_used_ms") guestUsed_ = std::atof(v.c_str());
    }
    guestUsed_ = std::max(0.0, std::min(guestUsed_, kGuestLimitMs));
    if (loggedIn_ && username_.empty()) loggedIn_ = false;
}

void Account::save() const {
    std::ofstream out(accountPath(), std::ios::trunc);
    if (!out) return;
    out << "logged_in=" << (loggedIn_ ? 1 : 0) << "\n";
    out << "access_token=" << sanitizeLine(accessToken_) << "\n";
    out << "user_id=" << sanitizeLine(userId_) << "\n";
    out << "username=" << sanitizeLine(username_) << "\n";
    out << "nickname=" << sanitizeLine(nickname_) << "\n";
    out << "expires_at=" << (long long)expiresAt_ << "\n";
    out << "guest_used_ms=" << (long long)guestUsed_ << "\n";
}

void Account::logout() {
    loggedIn_ = false;
    accessToken_.clear();
    userId_.clear();
    username_.clear();
    nickname_.clear();
    expiresAt_ = 0.0;
    save();
}

// ---------- 游客试玩 ----------

double Account::guestRemainMs() const {
    return std::max(0.0, kGuestLimitMs - guestUsed_);
}

void Account::setGuestUsedMs(double ms) {
    guestUsed_ = std::max(0.0, std::min(ms, kGuestLimitMs));
    save();
}

void Account::addGuestMs(double ms) {
    if (ms <= 0.0) return;
    guestUsed_ = std::min(kGuestLimitMs, guestUsed_ + ms);
    save();
}

std::string Account::fmtRemain(double ms) {
    int sec = (int)std::ceil(std::max(0.0, ms) / 1000.0);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%d:%02d", sec / 60, sec % 60);
    return buf;
}

// ---------- OAuth ----------

std::string Account::urlDecode(const std::string& s) {
    std::string r;
    for (size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        if (c == '+') r += ' ';
        else if (c == '%' && i + 2 < s.size()) {
            auto hv = [](char ch) -> int {
                if (ch >= '0' && ch <= '9') return ch - '0';
                if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
                if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
                return -1;
            };
            int a = hv(s[i + 1]), b = hv(s[i + 2]);
            if (a >= 0 && b >= 0) {
                r += (char)((a << 4) | b);
                i += 2;
            } else {
                r += c;
            }
        } else {
            r += c;
        }
    }
    return r;
}

std::string Account::queryParam(const std::string& q, const std::string& key) {
    size_t pos = 0;
    while (pos <= q.size()) {
        size_t amp = q.find('&', pos);
        std::string kv = q.substr(pos, amp == std::string::npos ? std::string::npos : amp - pos);
        size_t eq = kv.find('=');
        if (eq != std::string::npos && kv.substr(0, eq) == key) return urlDecode(kv.substr(eq + 1));
        if (amp == std::string::npos) break;
        pos = amp + 1;
    }
    return std::string();
}

void Account::fail(const std::string& msg) {
    loginState_ = 4;
    loginError_ = msg;
    stopLoopbackServer();
}

void Account::startLogin(bool useLoopback) {
    stopLoopbackServer();
    loginError_.clear();
    pendingState_ = randomState();
    pendingRedirect_ = useLoopback ? redirectLoopback() : redirectScheme();
    pendingAuthUrl_ = issuerBase() + "/oauth/authorize?client_id=" + clientId() +
                      "&redirect_uri=" + pendingRedirect_ +
                      "&response_type=code&scope=profile&state=" + pendingState_;
    loginState_ = 1;
    loginDeadline_ = steadyNow() + 300.0;
    if (useLoopback) {
        if (!startLoopbackServer()) {
            // 端口被占用等：仍然打开浏览器，但提示用户
            loginError_.clear();
        }
    }
    if (openUrl) openUrl(pendingAuthUrl_);
}

void Account::cancelLogin() {
    stopLoopbackServer();
    if (loginState_ == 1 || loginState_ == 2) loginState_ = 0;
}

void Account::submitCallbackUrl(const std::string& url) {
    if (loginState_ != 1) return;
    parseAndFinish(url);
}

void Account::poll() {
    if (loginState_ == 1) {
        if (srvSock_) pollLoopback();
        if (loginState_ == 1 && steadyNow() > loginDeadline_) fail("登录超时，请重试");
    }
}

void Account::parseAndFinish(const std::string& callbackUrl) {
    size_t q = callbackUrl.find('?');
    if (q == std::string::npos) {
        fail("OLKM 回调地址缺少参数");
        return;
    }
    std::string query = callbackUrl.substr(q + 1);
    size_t hash = query.find('#');
    if (hash != std::string::npos) query = query.substr(0, hash);
    std::string state = queryParam(query, "state");
    std::string err = queryParam(query, "error");
    std::string code = queryParam(query, "code");
    if (state != pendingState_) {
        fail("state 校验失败，已拒绝这次登录");
        return;
    }
    if (!err.empty()) {
        fail(err == "access_denied" ? "你在 OLKM 授权页拒绝了授权" : ("授权失败：" + err));
        return;
    }
    if (code.empty()) {
        fail("OLKM 没有返回授权码");
        return;
    }
    loginState_ = 2;
    stopLoopbackServer();
    exchangeCode(code, pendingRedirect_);
}

void Account::exchangeCode(const std::string& code, const std::string& redirectUri) {
    if (!http) {
        fail("当前平台未提供网络请求能力");
        return;
    }
    std::string body = "{\"grant_type\":\"authorization_code\",\"client_id\":\"" + clientId() +
                       "\",\"client_secret\":\"" + clientSecret() + "\",\"code\":\"" + code +
                       "\",\"redirect_uri\":\"" + redirectUri + "\"}";
    std::string resp = http("POST", issuerBase() + "/api/oauth/token",
                            "Content-Type: application/json", body);
    if (resp.empty()) {
        fail("无法连接 OLKM 服务器，请检查网络后重试");
        return;
    }
    std::string accessToken, errDesc, errCode;
    extractJsonString(resp, "access_token", accessToken);
    if (accessToken.empty()) {
        extractJsonString(resp, "error_description", errDesc);
        extractJsonString(resp, "error", errCode);
        if (errDesc.empty()) errDesc = errCode.empty() ? "OLKM 登录失败，请稍后重试" : errCode;
        fail(errDesc);
        return;
    }
    // 解析 user 对象（先定位 "user" 再在其中抽取，避免和顶层字段混淆）
    size_t up = resp.find("\"user\"");
    std::string userPart = up != std::string::npos ? resp.substr(up) : resp;
    std::string id, uname, nick;
    extractJsonString(userPart, "id", id);
    extractJsonString(userPart, "username", uname);
    extractJsonString(userPart, "nickname", nick);
    double expSec = 3600.0;
    {
        std::string es;
        extractJsonString(resp, "expires_in", es);
        if (!es.empty()) expSec = std::atof(es.c_str());
    }
    accessToken_ = accessToken;
    userId_ = id;
    username_ = uname.empty() ? "olkm_user" : uname;
    nickname_ = nick.empty() ? username_ : nick;
    expiresAt_ = (double)std::chrono::duration_cast<std::chrono::seconds>(
                     std::chrono::system_clock::now().time_since_epoch()).count() + expSec;
    loggedIn_ = true;
    save();
    loginState_ = 3;
}

// ---------- 本地回环回调服务器（127.0.0.1:28962） ----------

bool Account::startLoopbackServer() {
#ifdef _WIN32
    static bool wsaInit = false;
    if (!wsaInit) {
        WSADATA d;
        WSAStartup(MAKEWORD(2, 2), &d);
        wsaInit = true;
    }
#endif
    mytm_sock_t s = socket(AF_INET, SOCK_STREAM, 0);
    if (s == MYTM_INVALID_SOCK) return false;
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char*)&one, sizeof(one));
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons((uint16_t)kLoopbackPort);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(s, (sockaddr*)&a, sizeof(a)) != 0) {
        MYTM_CLOSE_SOCK(s);
        return false;
    }
    if (listen(s, 4) != 0) {
        MYTM_CLOSE_SOCK(s);
        return false;
    }
#ifdef _WIN32
    u_long nb = 1;
    ioctlsocket(s, FIONBIO, &nb);
#else
    int fl = fcntl(s, F_GETFL, 0);
    fcntl(s, F_SETFL, fl | O_NONBLOCK);
#endif
    srvSock_ = (void*)(intptr_t)s;
    return true;
}

void Account::stopLoopbackServer() {
    if (srvSock_) {
        MYTM_CLOSE_SOCK((mytm_sock_t)(intptr_t)srvSock_);
        srvSock_ = nullptr;
    }
}

void Account::pollLoopback() {
    if (!srvSock_) return;
    mytm_sock_t ls = (mytm_sock_t)(intptr_t)srvSock_;
    fd_set rfds;
    FD_ZERO(&rfds);
    FD_SET(ls, &rfds);
    timeval tv{0, 0};
    int sel = select((int)ls + 1, &rfds, nullptr, nullptr, &tv);
    if (sel <= 0 || !FD_ISSET(ls, &rfds)) return;

    sockaddr_in cl{};
#ifdef _WIN32
    int cll = sizeof(cl);
#else
    socklen_t cll = sizeof(cl);
#endif
    mytm_sock_t c = accept(ls, (sockaddr*)&cl, &cll);
    if (c == MYTM_INVALID_SOCK) return;

    // 等请求数据最多 0.5 秒
    fd_set cr;
    FD_ZERO(&cr);
    FD_SET(c, &cr);
    timeval tv2{0, 500000};
    std::string req;
    if (select((int)c + 1, &cr, nullptr, nullptr, &tv2) > 0) {
        char buf[2048];
        int n = recv(c, buf, sizeof(buf) - 1, 0);
        if (n > 0) {
            buf[n] = 0;
            req.assign(buf, (size_t)n);
        }
    }

    std::string target;
    bool ok = true;
    size_t sp1 = req.find(' '), sp2 = req.find(' ', sp1 == std::string::npos ? 0 : sp1 + 1);
    if (sp1 != std::string::npos && sp2 != std::string::npos) {
        target = req.substr(sp1 + 1, sp2 - sp1 - 1);
    } else {
        ok = false;
    }

    std::string htmlBody;
    if (ok && target.rfind("/callback", 0) == 0) {
        htmlBody = "<!doctype html><html><head><meta charset=\"utf-8\"><meta name=\"viewport\" "
                   "content=\"width=device-width,initial-scale=1\"><title>MyTM</title></head>"
                   "<body style=\"background:#0f1210;color:#e8f5e9;font-family:sans-serif;text-align:center;padding:64px 16px\">"
                   "<h2 style=\"color:#7bd94a\">OLKM 登录已返回 MyTM</h2>"
                   "<p>请关闭此页面，回到 MyTM 游戏继续游玩。</p></body></html>";
    } else {
        htmlBody = "<!doctype html><html><head><meta charset=\"utf-8\"><title>MyTM</title></head>"
                   "<body style=\"background:#0f1210;color:#e8f5e9;font-family:sans-serif;text-align:center;padding:64px 16px\">"
                   "<h2>MyTM</h2><p>请从 MyTM 游戏内点击「OLKM 账号登录」。</p></body></html>";
    }
    std::ostringstream os;
    os << "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: "
       << htmlBody.size() << "\r\nConnection: close\r\n\r\n" << htmlBody;
    std::string resp = os.str();
    send(c, resp.c_str(), (int)resp.size(), 0);
    MYTM_CLOSE_SOCK(c);

    if (ok && target.rfind("/callback", 0) == 0) {
        std::string url = "http://127.0.0.1:" + std::to_string(kLoopbackPort) + target;
        parseAndFinish(url);
    }
}

}  // namespace mytm