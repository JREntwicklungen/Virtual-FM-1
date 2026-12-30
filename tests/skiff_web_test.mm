// SPDX-License-Identifier: GPL-3.0-only
#import <WebKit/WebKit.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginEditor.h"

static void spin(double seconds){
    [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:seconds]];
}
static NSString* js(WKWebView* web,NSString* script){
    __block NSString* value=nil;
    [web evaluateJavaScript:script completionHandler:^(id obj,NSError* err){
        if(err) NSLog(@"JS error %@",err.userInfo);
        value=err ? @"error" : ([obj description] ?: @"undefined");
    }];
    for(int n=0;n<200 && !value;++n) spin(.01);
    return value;
}
static bool waitFor(WKWebView* web,NSString* expression){
    for(int i=0;i<100;++i){
        spin(.1);
        if([js(web,expression) isEqualToString:@"1"]) return true;
    }
    NSLog(@"Timeout %@: %@",expression,js(web,@"document.body.innerText.slice(0,400)"));
    return false;
}
int main(){
    @autoreleasepool {
        [NSApplication sharedApplication];
        juce::ScopedJuceInitialiser_GUI gui;
        auto p=std::make_unique<FM1Processor>();
        p->setFirmware("skiff");
        p->prepareToPlay(48000,256);
        std::unique_ptr<juce::AudioProcessorEditor> editor(p->createEditor());
        juce::TextButton* toggle=nullptr;
        for(auto* c:editor->getChildren()) if(auto* b=dynamic_cast<juce::TextButton*>(c))
            if(b->getButtonText()=="Open SKIFF Editor") toggle=b;
        if(!toggle || !toggle->isVisible()) return 2;
        toggle->onClick();
        WKWebView* web=nil;
        for(auto* c:editor->getChildren()) if(auto* v=dynamic_cast<juce::NSViewComponent*>(c))
            web=(__bridge WKWebView*)v->getView();
        if(!web || !waitFor(web,@"document.querySelectorAll('#trackbtns button').length===6 && !document.getElementById('connect').disabled && document.querySelectorAll('#preset option').length>0")) return 3;
        NSLog(@"Ready %@",js(web,@"document.getElementById('status').textContent"));
        js(web,@"document.querySelectorAll('#trackbtns button')[4].click();true");
        if(!waitFor(web,@"document.querySelectorAll('#trackbtns button')[4].getAttribute('aria-pressed')==='true'") || p->currentSkiff()->selected()!=4) return 4;
        if(![js(web,@"(()=>{const bpm=document.querySelector('input[title=BPM]');if(!bpm)return false;bpm.value=153;bpm.dispatchEvent(new Event('input'));return true})()") isEqualToString:@"1"]) return 5;
        spin(.25);
        for(NSString* name in @[@"tracks",@"sequencer",@"song",@"fm6",@"samples",@"library",@"projects",@"settings",@"sound"]){
            NSString* script=[NSString stringWithFormat:@"document.querySelector('#tabs button[data-tab=%@]').click(); !document.getElementById('p-%@').hidden",name,name];
            if(![js(web,script) isEqualToString:@"1"]) { NSLog(@"Failed tab %@",name); return 6; }
            spin(.3);
            NSLog(@"Tab %@ OK",name);
        }
        toggle->onClick();
        juce::MemoryBlock state;
        p->getStateInformation(state);
        auto q=std::make_unique<FM1Processor>();
        q->setStateInformation(state.getData(),int(state.getSize()));
        auto response=q->currentSkiff()->editor({240,125,70,76,2,1,0,247});
        if(response!=skiff::Bytes{240,125,70,76,2,1,0,25,65,247}) return 7;
        std::puts("WebKit to native editor and processor state roundtrip OK");
    }
}
