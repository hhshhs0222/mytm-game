// iOS 平台能力：打开登录授权窗（ASWebAuthenticationSession）、同步 HTTP 请求
#pragma once
#include <functional>
#include <string>

namespace mytm {
namespace iosplat {
void startOAuth(const std::string& url, std::function<void(const std::string&)> onCallback);
}
}  // namespace mytm