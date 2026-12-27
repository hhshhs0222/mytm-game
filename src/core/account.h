// MyTM · OLKM 账号登录（OAuth 2.0 授权码模式）与游客试玩限时
// 纯 C++17，无第三方依赖；网络请求与打开系统浏览器由平台壳注入：
//   desktop  : curl 子进程 + 系统默认浏览器 + 127.0.0.1 回环回调
//   Android  : JNI HttpURLConnection + 系统浏览器 Intent + 127.0.0.1 回环回调
//   iOS/macOS: NSURLSession + ASWebAuthenticationSession（mytm://oauth/callback）
#pragma once
#include <functional>
#include <string>

namespace mytm {

class Account {
public:
    static constexpr double kGuestLimitMs = 300000.0;   // 游客试玩上限：5 分钟（累计，重启不清零）

    Account();

    // 读取 / 保存 mytm_data/config/account.ini（登录状态 + 游客已用时长）
    void load();
    void save() const;

    // ---------- 登录状态（登录一次即永久有效，令牌过期也不会被踢出） ----------
    bool loggedIn() const { return loggedIn_; }
    const std::string& username() const { return username_; }
    const std::string& nickname() const { return nickname_; }
    const std::string& accessToken() const { return accessToken_; }
    const std::string& userId() const { return userId_; }
    void logout();   // 清除登录（保留游客已用时长）

    // ---------- 游客试玩 ----------
    double guestUsedMs() const { return guestUsed_; }
    double guestRemainMs() const;           // 剩余毫秒（>= 0）
    bool guestExhausted() const { return guestRemainMs() <= 0.0; }
    void setGuestUsedMs(double ms);         // 测试 / 恢复用
    void addGuestMs(double ms);             // 累计游玩时长并写盘
    static std::string fmtRemain(double ms); // "m:ss"

    // ---------- OAuth 登录流程 ----------
    // useLoopback=true : 桌面 / Android，打开浏览器 + 本地 127.0.0.1:28962 回调
    // useLoopback=false: iOS，平台壳用 ASWebAuthenticationSession 拿到 mytm://oauth/callback 后调用 submitCallbackUrl
    void startLogin(bool useLoopback);
    void submitCallbackUrl(const std::string& url);   // 解析 code / error 并校验 state
    void cancelLogin();
    void poll();                                      // 每帧调用：处理回环回调 / 超时

    // loginState: 0 空闲 / 1 等待浏览器授权 / 2 正在登录 / 3 成功 / 4 失败
    int loginState() const { return loginState_; }
    const std::string& loginError() const { return loginError_; }
    const std::string& lastAuthorizeUrl() const { return pendingAuthUrl_; }

    // ---------- 平台钩子（由平台壳注入） ----------
    std::function<void(const std::string& url)> openUrl;
    std::function<std::string(const std::string& method, const std::string& url,
                              const std::string& headers, const std::string& body)> http;

    // ---------- 常量 ----------
    static std::string issuerBase();
    static std::string clientId();
    static std::string redirectLoopback() { return "http://127.0.0.1:28962/callback"; }
    static std::string redirectScheme() { return "mytm://oauth/callback"; }
    static constexpr int kLoopbackPort = 28962;

private:
    void fail(const std::string& msg);
    void exchangeCode(const std::string& code, const std::string& redirectUri);
    void parseAndFinish(const std::string& callbackUrl);
    bool startLoopbackServer();
    void stopLoopbackServer();
    void pollLoopback();
    static std::string urlDecode(const std::string& s);
    static std::string queryParam(const std::string& q, const std::string& key);

    // 持久化
    bool loggedIn_ = false;
    std::string accessToken_, userId_, username_, nickname_;
    double expiresAt_ = 0.0;
    double guestUsed_ = 0.0;

    // 登录流程
    int loginState_ = 0;
    std::string pendingState_, pendingAuthUrl_, pendingRedirect_;
    std::string loginError_;
    double loginDeadline_ = 0.0;
    void* srvSock_ = nullptr;   // sock_t
};

}  // namespace mytm