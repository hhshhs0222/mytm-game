// 桌面平台（Windows / macOS / Linux）系统能力实现
#include "platform/desktop_platform.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#include <io.h>
#else
#include <unistd.h>
#endif

namespace mytm {
namespace desktop {

namespace {

std::string shQuote(const std::string& s) {
    // 用于 sh / cmd 双引号包裹：转义内部双引号与常见元字符
    std::string r;
    for (char c : s) {
        if (c == '"' || c == '\\' || c == '$' || c == '`') r += '\\';
        r += c;
    }
    return r;
}

}  // namespace

bool openInBrowser(const std::string& url) {
#ifdef _WIN32
    HINSTANCE h = ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return (INT_PTR)h > 32;
#elif defined(__APPLE__)
    std::string cmd = "open \"" + shQuote(url) + "\" >/dev/null 2>&1 &";
    int rc = std::system(cmd.c_str());
    return rc == 0;
#else
    std::string cmd = "xdg-open \"" + shQuote(url) + "\" >/dev/null 2>&1 &";
    int rc = std::system(cmd.c_str());
    return rc == 0;
#endif
}

std::string httpRequest(const std::string& method, const std::string& url,
                        const std::string& headers, const std::string& body) {
    static int seq = 0;
    ++seq;
    std::string bodyPath;
    bool hasBody = !body.empty();
    if (hasBody) {
#ifdef _WIN32
        char tmpDir[MAX_PATH] = {0};
        GetTempPathA(MAX_PATH, tmpDir);
        bodyPath = std::string(tmpDir) + "mytm_olkm_body_" + std::to_string((long long)_getpid()) +
                   "_" + std::to_string(seq) + ".json";
#else
        bodyPath = "/tmp/mytm_olkm_body_" + std::to_string((long long)getpid()) + "_" +
                   std::to_string(seq) + ".json";
#endif
        std::ofstream out(bodyPath, std::ios::binary | std::ios::trunc);
        if (!out) return std::string();
        out.write(body.data(), (std::streamsize)body.size());
        out.close();
    }

    std::string m = method;
    for (char& c : m) c = (char)std::toupper((unsigned char)c);
    if (m != "GET" && m != "POST" && m != "PUT" && m != "PATCH") return std::string();

    std::string cmd = "curl -sS -L --max-time 25 -X " + m;
    if (!headers.empty()) {
        size_t pos = 0;
        while (pos <= headers.size()) {
            size_t nl = headers.find('\n', pos);
            std::string line = headers.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!line.empty()) cmd += " -H \"" + shQuote(line) + "\"";
            if (nl == std::string::npos) break;
            pos = nl + 1;
        }
    }
    if (hasBody) cmd += " --data-binary @\"" + shQuote(bodyPath) + "\"";
    cmd += " \"" + shQuote(url) + "\"";
#ifdef _WIN32
    cmd += " 2>NUL";
    FILE* f = _popen(cmd.c_str(), "rb");
#else
    cmd += " 2>/dev/null";
    FILE* f = popen(cmd.c_str(), "r");
#endif
    std::string out;
    if (f) {
        char buf[4096];
        size_t n;
        while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
#ifdef _WIN32
        _pclose(f);
#else
        pclose(f);
#endif
    }
    if (hasBody) std::remove(bodyPath.c_str());
    return out;
}

}  // namespace desktop
}  // namespace mytm