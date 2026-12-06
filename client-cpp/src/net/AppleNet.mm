#import <Foundation/Foundation.h>

#include "net/AppleNet.hpp"
#include "net/WebSocketClient.hpp"

#include <mutex>

@interface MorganaWsDelegate : NSObject <NSURLSessionWebSocketDelegate>
@property (nonatomic, assign) morgana::net::WebSocketClient* owner;
@end

@implementation MorganaWsDelegate
- (void)URLSession:(NSURLSession*)session
      webSocketTask:(NSURLSessionWebSocketTask*)webSocketTask
didOpenWithProtocol:(NSString*)protocol {
    if (self.owner) self.owner->handleAsyncOpen();
}

- (void)URLSession:(NSURLSession*)session
      webSocketTask:(NSURLSessionWebSocketTask*)webSocketTask
   didCloseWithCode:(NSURLSessionWebSocketCloseCode)closeCode
             reason:(NSData*)reason {
    if (self.owner) self.owner->handleAsyncClose("WebSocket closed");
}

- (void)URLSession:(NSURLSession*)session
               task:(NSURLSessionTask*)task
didCompleteWithError:(NSError*)error {
    if (error && self.owner) {
        self.owner->handleAsyncClose(error.localizedDescription.UTF8String);
    }
}
@end

namespace morgana::net {

namespace {
struct AppleWsBox {
    NSURLSession* session = nil;
    NSURLSessionWebSocketTask* task = nil;
    MorganaWsDelegate* delegate = nil;
    WebSocketClient* owner = nullptr;
    std::atomic<bool> closed{false};
};

void scheduleReceive(AppleWsBox* box) {
    if (!box || box->closed.load()) return;
    [box->task receiveMessageWithCompletionHandler:^(NSURLSessionWebSocketMessage* message, NSError* error) {
        if (box->closed.load()) return;
        if (error) {
            if (box->owner) box->owner->handleAsyncClose(error.localizedDescription.UTF8String);
            return;
        }
        if (message.type == NSURLSessionWebSocketMessageTypeString && message.string) {
            const char* utf8 = message.string.UTF8String;
            if (utf8 && box->owner) {
                box->owner->handleAsyncMessage(utf8, std::strlen(utf8), true);
            }
        }
        scheduleReceive(box);
    }];
}
} // namespace

void* appleWsConnect(const std::string& url, WebSocketClient* owner) {
    @autoreleasepool {
        NSURL* nsUrl = [NSURL URLWithString:[NSString stringWithUTF8String:url.c_str()]];
        if (!nsUrl) return nullptr;
        auto* box = new AppleWsBox();
        box->owner = owner;
        box->delegate = [[MorganaWsDelegate alloc] init];
        box->delegate.owner = owner;
        NSURLSessionConfiguration* cfg = [NSURLSessionConfiguration defaultSessionConfiguration];
        box->session = [NSURLSession sessionWithConfiguration:cfg delegate:box->delegate delegateQueue:nil];
        box->task = [box->session webSocketTaskWithURL:nsUrl];
        [box->task resume];
        scheduleReceive(box);
        return box;
    }
}

void appleWsSendText(void* handle, const std::string& text) {
    auto* box = static_cast<AppleWsBox*>(handle);
    if (!box || box->closed.load()) return;
    @autoreleasepool {
        NSString* str = [[NSString alloc] initWithBytes:text.data() length:text.size() encoding:NSUTF8StringEncoding];
        if (!str) return;
        NSURLSessionWebSocketMessage* msg = [[NSURLSessionWebSocketMessage alloc] initWithString:str];
        [box->task sendMessage:msg completionHandler:^(NSError* error) {
            (void)error;
        }];
    }
}

void appleWsClose(void* handle) {
    auto* box = static_cast<AppleWsBox*>(handle);
    if (!box) return;
    box->closed.store(true);
    box->owner = nullptr;
    if (box->delegate) box->delegate.owner = nullptr;
    @autoreleasepool {
        [box->task cancelWithCloseCode:NSURLSessionWebSocketCloseCodeNormalClosure reason:nil];
        [box->session invalidateAndCancel];
        box->task = nil;
        box->session = nil;
        box->delegate = nil;
    }
    delete box;
}

void appleHttpGet(const std::string& url, std::size_t maxBytes, std::function<void(bool ok, std::string body)> done) {
    @autoreleasepool {
        NSURL* nsUrl = [NSURL URLWithString:[NSString stringWithUTF8String:url.c_str()]];
        if (!nsUrl) {
            done(false, {});
            return;
        }
        NSURLSessionDataTask* task = [[NSURLSession sharedSession]
            dataTaskWithURL:nsUrl
            completionHandler:^(NSData* data, NSURLResponse* response, NSError* error) {
                (void)response;
                if (error || !data || data.length > maxBytes) {
                    done(false, {});
                    return;
                }
                std::string body(static_cast<const char*>(data.bytes), static_cast<std::size_t>(data.length));
                done(true, std::move(body));
            }];
        [task resume];
    }
}

} // namespace morgana::net
