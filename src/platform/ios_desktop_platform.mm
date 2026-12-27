// iOS 平台能力实现：ASWebAuthenticationSession 登录授权、同步 NSURLSession HTTP、openInBrowser
#include "platform/ios_desktop_platform.h"
#include "platform/desktop_platform.h"

#import <UIKit/UIKit.h>
#import <AuthenticationServices/AuthenticationServices.h>
#import <Foundation/Foundation.h>

#include <string>
#include <mutex>

@interface MyTMOAuthPresenter : NSObject <ASWebAuthenticationPresentationContextProviding>
@property (nonatomic, weak) UIWindow* window;
@end
@implementation MyTMOAuthPresenter
- (ASPresentationAnchor)presentationAnchorForWebAuthenticationSession:(ASWebAuthenticationSession*)session {
    if (self.window) return self.window;
    for (UIWindow* w in UIApplication.sharedApplication.windows)
        if (w.isKeyWindow) return w;
    return UIApplication.sharedApplication.windows.firstObject;
}
@end

static ASWebAuthenticationSession* g_authSession = nil;
static MyTMOAuthPresenter* g_authPresenter = nil;
static std::function<void(const std::string&)> g_authCb;

namespace mytm {
namespace iosplat {

void startOAuth(const std::string& urlStr, std::function<void(const std::string&)> onCallback) {
    NSString* str = [NSString stringWithUTF8String:urlStr.c_str()];
    NSURL* url = str ? [NSURL URLWithString:str] : nil;
    if (!url) return;
    g_authCb = std::move(onCallback);
    dispatch_async(dispatch_get_main_queue(), ^{
        if (!g_authPresenter) g_authPresenter = [MyTMOAuthPresenter new];
        UIWindow* keyWin = nil;
        for (UIScene* sc in UIApplication.sharedApplication.connectedScenes) {
            if (sc.activationState == UISceneActivationStateForegroundActive &&
                [sc isKindOfClass:[UIWindowScene class]]) {
                for (UIWindow* w in ((UIWindowScene*)sc).windows) {
                    if (w.isKeyWindow) { keyWin = w; break; }
                }
            }
        }
        if (!keyWin) keyWin = UIApplication.sharedApplication.windows.firstObject;
        g_authPresenter.window = keyWin;
        if (g_authSession) { [g_authSession cancel]; g_authSession = nil; }
        g_authSession = [[ASWebAuthenticationSession alloc]
            initWithURL:url
            callbackURLScheme:@"mytm"
            completionHandler:^(NSURL* _Nullable callbackURL, NSError* _Nullable error) {
                std::string u;
                if (callbackURL && callbackURL.absoluteString) u = callbackURL.absoluteString.UTF8String;
                auto cb = g_authCb;
                if (cb && !u.empty()) cb(u);
                g_authSession = nil;
            }];
        g_authSession.presentationContextProvider = g_authPresenter;
        if (@available(iOS 13.0, *)) g_authSession.prefersEphemeralWebBrowserSession = NO;
        [g_authSession start];
    });
}

}  // namespace iosplat
}  // namespace mytm

namespace mytm {
namespace desktop {

bool openInBrowser(const std::string& url) {
    NSString* s = [NSString stringWithUTF8String:url.c_str()];
    NSURL* u = s ? [NSURL URLWithString:s] : nil;
    if (!u) return false;
    dispatch_async(dispatch_get_main_queue(), ^{
        [UIApplication.sharedApplication openURL:u options:@{} completionHandler:nil];
    });
    return true;
}

std::string httpRequest(const std::string& method, const std::string& url,
                        const std::string& headers, const std::string& body) {
    NSString* us = [NSString stringWithUTF8String:url.c_str()];
    NSURL* u = us ? [NSURL URLWithString:us] : nil;
    if (!u) return std::string();
    NSMutableURLRequest* req = [NSMutableURLRequest requestWithURL:u
                                                       cachePolicy:NSURLRequestReloadIgnoringLocalCacheData
                                                   timeoutInterval:25.0];
    req.HTTPMethod = [NSString stringWithUTF8String:method.c_str()];
    if (!headers.empty()) {
        NSString* hs = [NSString stringWithUTF8String:headers.c_str()];
        for (NSString* line in [hs componentsSeparatedByString:@"\n"]) {
            NSRange r = [line rangeOfString:@":"];
            if (r.location != NSNotFound) {
                NSString* k = [[line substringToIndex:r.location]
                    stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
                NSString* v = [[line substringFromIndex:r.location + 1]
                    stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
                [req setValue:v forHTTPHeaderField:k];
            }
        }
    }
    if (!body.empty()) req.HTTPBody = [NSData dataWithBytes:body.data() length:body.size()];

    __block std::string result;
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    NSOperationQueue* q = [[NSOperationQueue alloc] init];
    NSURLSession* session = [NSURLSession
        sessionWithConfiguration:[NSURLSessionConfiguration ephemeralSessionConfiguration]
                        delegate:nil
                   delegateQueue:q];
    [[session dataTaskWithRequest:req completionHandler:^(NSData* data, NSURLResponse* resp, NSError* err) {
        if (data && !err) result.assign((const char*)data.bytes, data.length);
        dispatch_semaphore_signal(sem);
    }] resume];
    dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, (int64_t)(25 * NSEC_PER_SEC)));
    [session finishTasksAndInvalidate];
    return result;
}

}  // namespace desktop
}  // namespace mytm