// 桌面平台（Windows / macOS / Linux）系统能力：打开默认浏览器 + 通过系统 curl 发起 HTTPS 请求
#pragma once
#include <string>

namespace mytm {
namespace desktop {

bool openInBrowser(const std::string& url);

// method: "GET" / "POST"；headers: 形如 "Content-Type: application/json"（多行用 \n 分隔）
// 返回响应正文；失败返回空串
std::string httpRequest(const std::string& method, const std::string& url,
                        const std::string& headers, const std::string& body);

}  // namespace desktop
}  // namespace mytm