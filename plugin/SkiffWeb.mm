// SPDX-License-Identifier: GPL-3.0-only
#import <WebKit/WebKit.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"
#include "SkiffWebData.h"

// The web page has no access to the physical MIDI link. Every request is
// addressed to the engine that supplied the currently displayed project.
@interface FM1SkiffWebDelegate : NSObject<WKScriptMessageHandler, WKNavigationDelegate, WKUIDelegate>
@property(nonatomic,copy) void (^receive)(NSArray*);
@end
@implementation FM1SkiffWebDelegate
- (void)userContentController:(WKUserContentController*)controller didReceiveScriptMessage:(WKScriptMessage*)message {
    if (message.frameInfo.mainFrame && self.receive && [message.body isKindOfClass:NSArray.class])
        self.receive(message.body);
}
- (void)webView:(WKWebView*)view decidePolicyForNavigationAction:(WKNavigationAction*)action
      decisionHandler:(void (^)(WKNavigationActionPolicy))reply {
    reply(action.targetFrame.mainFrame && [action.request.URL.scheme isEqualToString:@"about"]
          ? WKNavigationActionPolicyAllow : WKNavigationActionPolicyCancel);
}
- (void)webView:(WKWebView*)view runJavaScriptConfirmPanelWithMessage:(NSString*)message
      initiatedByFrame:(WKFrameInfo*)frame completionHandler:(void (^)(BOOL))reply {
    NSWindow* window=view.window;
    if(!window) {reply(NO); return;}
    NSAlert* alert=[NSAlert new];
    alert.messageText=@"Virtual FM-1 — SKIFF";
    alert.informativeText=message;
    [alert addButtonWithTitle:@"OK"];
    [alert addButtonWithTitle:@"Cancel"];
    [alert beginSheetModalForWindow:window completionHandler:^(NSModalResponse result){
        reply(result==NSAlertFirstButtonReturn);
    }];
}
- (void)webView:(WKWebView*)view runJavaScriptTextInputPanelWithPrompt:(NSString*)prompt
    defaultText:(NSString*)text initiatedByFrame:(WKFrameInfo*)frame completionHandler:(void (^)(NSString*))reply {
    NSWindow* window=view.window;
    if(!window) {reply(nil); return;}
    NSAlert* alert=[NSAlert new];
    alert.messageText=prompt;
    NSTextField* input=[[NSTextField alloc] initWithFrame:NSMakeRect(0,0,320,25)];
    input.stringValue=text ?: @"";
    alert.accessoryView=input;
    [alert addButtonWithTitle:@"OK"];
    [alert addButtonWithTitle:@"Cancel"];
    alert.window.initialFirstResponder=input;
    [alert beginSheetModalForWindow:window completionHandler:^(NSModalResponse result){
        reply(result==NSAlertFirstButtonReturn ? input.stringValue : nil);
    }];
}
- (void)webView:(WKWebView*)view runOpenPanelWithParameters:(WKOpenPanelParameters*)params
      initiatedByFrame:(WKFrameInfo*)frame completionHandler:(void (^)(NSArray<NSURL*>*))reply {
    NSWindow* window=view.window;
    if(!window) {reply(nil); return;}
    NSOpenPanel* panel=[NSOpenPanel openPanel];
    panel.canChooseDirectories=NO;
    panel.allowsMultipleSelection=params.allowsMultipleSelection;
    [panel beginSheetModalForWindow:window completionHandler:^(NSModalResponse result){
        reply(result==NSModalResponseOK ? panel.URLs : nil);
    }];
}
@end

namespace {
class SkiffWeb final : public juce::NSViewComponent, private juce::Timer {
    FM1Processor& proc;
    std::shared_ptr<skiff::Engine> engine;
    WKWebView* web=nil;
    FM1SkiffWebDelegate* delegate=nil;
    bool dirty=false;

    void deliver(const skiff::Bytes& frames) {
        size_t first=0;
        for(size_t i=0;i<frames.size();++i){
            if(frames[i]!=0xf7) continue;
            if(frames[first]!=0xf0 || i-first<5) return;
            NSMutableString* js=[NSMutableString stringWithString:@"window.skiffReceive(["];
            for(size_t k=first;k<=i;++k)
                [js appendFormat:@"%s%u", k==first ? "" : ",", unsigned(frames[k])];
            [js appendString:@"])"];
            [web evaluateJavaScript:js completionHandler:nil];
            first=i+1;
        }
    }

    void request(NSArray* values) {
        if(!engine || engine!=proc.currentSkiff() || values.count<6 || values.count>1024) return;
        skiff::Bytes frame;
        frame.reserve(values.count);
        for(id value in values){
            if(![value isKindOfClass:NSNumber.class]) return;
            auto number=[(NSNumber*)value intValue];
            if(number<0 || number>255 || [(NSNumber*)value doubleValue]!=number) return;
            frame.push_back(uint8_t(number));
        }
        auto response=engine->editor(frame);
        if(response.empty()) return;
        deliver(response);
        const auto n=frame.size()-6;
        switch(frame[4]){
            case 3: case 7: case 8: case 11: case 12: case 13: case 14:
            case 18: case 19: case 20: case 21: case 35: case 38: case 69:
            case 73: case 75: dirty=true; break;
            case 9: dirty |= frame[5]!=2; break;
            case 27: case 76: dirty |= n>0; break;
            case 28: case 31: dirty |= n==4; break;
            case 64: case 77: case 78: case 79: case 80: case 81: case 82:
                dirty |= n>1; break;
            default: break;
        }
    }
    void load(){
        engine=proc.currentSkiff();
        NSString* html=[[NSString alloc] initWithBytes:SkiffWebData::SkiffEditor_html
            length:SkiffWebData::SkiffEditor_htmlSize encoding:NSUTF8StringEncoding];
        [web loadHTMLString:html baseURL:nil];
    }
    void notifyHost(){
        if(dirty){
            dirty=false;
            proc.updateHostDisplay(juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged(true));
        }
    }
    void timerCallback() override {
        notifyHost();
        if(engine!=proc.currentSkiff()) { load(); return; }
        if(engine && !web.loading) deliver(engine->editor({}));
    }
public:
    explicit SkiffWeb(FM1Processor& p):proc(p){
        delegate=[FM1SkiffWebDelegate new];
        delegate.receive=^(NSArray* message){ request(message); };
        WKWebViewConfiguration* config=[WKWebViewConfiguration new];
        config.websiteDataStore=WKWebsiteDataStore.nonPersistentDataStore;
        [config.userContentController addScriptMessageHandler:delegate name:@"skiff"];
        web=[[WKWebView alloc] initWithFrame:NSMakeRect(0,0,1100,700) configuration:config];
        web.navigationDelegate=delegate;
        web.UIDelegate=delegate;
        setView((__bridge void*)web);
        load();
        startTimerHz(20);
    }
    ~SkiffWeb() override {
        stopTimer();
        delegate.receive=nil;
        [web.configuration.userContentController removeScriptMessageHandlerForName:@"skiff"];
        web.navigationDelegate=nil;
        web.UIDelegate=nil;
        [web stopLoading];
        setView(nullptr);
        notifyHost();
    }
};
}
std::unique_ptr<juce::Component> makeSkiffWeb(FM1Processor& proc){
    return std::make_unique<SkiffWeb>(proc);
}
