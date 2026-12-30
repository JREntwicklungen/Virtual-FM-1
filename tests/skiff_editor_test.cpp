// SPDX-License-Identifier: GPL-3.0-only
#include "../engines/skiff/SkiffEngine.h"
#include <iostream>

using skiff::Engine;
using skiff::Bytes;
static void check(bool b, const char* text) {
    if(!b) throw std::runtime_error(text);
}
static Bytes ask(Engine& e, uint8_t cmd, Bytes args={}) {
    Bytes f{0xf0,0x7d,0x46,0x4c,cmd};
    f.insert(f.end(),args.begin(),args.end());
    f.push_back(0xf7);
    auto r=e.editor(f);
    if(r.size()<6 || !std::equal(f.begin(),f.begin()+5,r.begin()) || r.back()!=0xf7)
        throw std::runtime_error("invalid response to "+std::to_string(cmd));
    return {r.begin()+5,r.end()-1};
}
static void render(Engine& e) {
    float l[128], r[128];
    for(int i=0;i<32;++i) e.render(l,r,128);
}
extern "C" void skf_test_tempo(uint32_t);
int main() {
    try {
        Engine a,b;
        check(a.editor({0xf0,0x7d,0x46,0x4c,1}).empty(),"unterminated frame");
        check(a.editor({0xf0,0x7d,0x46,0x4c,67,0xf7}).empty(),"backup restore not allowed");
        check(a.editor({0xf0,0x7d,0x46,0x4c,3,1,0,0x80,65,0xf7}).empty(),"non MIDI byte");
        check(a.editor({0xf0,0,0x46,0x4c,1,0xf7}).empty(),"wrong protocol");
        check(ask(a,1).size()>50,"INFO");
        check(ask(a,27).size()==38,"tracks");
        for(uint8_t k=0;k<6;++k) {
            check(ask(a,27,{k})[0]==k && a.selected()==k,"track select");
            check(ask(a,29,{k}).size()==299,"part dump");
            check(ask(a,4).size()>299,"selected dump");
        }
        check(ask(a,27,{0})[0]==0,"track 1");
        auto before=ask(b,2,{1,0});
        check(ask(a,3,{1,0,25,65})==Bytes({1,0,25,65}),"SET tempo");
        check(ask(b,2,{1,0})==before,"isolation");
        check(ask(a,28,{0,91,64,0})==Bytes({0,91,64,0}),"mix");
        check(ask(a,8,{4,0})==Bytes({4,0}),"sample preset");
        check(ask(a,7,{0,1,60,0,0,0,3,0,110})[0]==0,"step write");
        auto step=ask(a,6,{0});
        check(step[1]==1 && step[2]==60,"step read");
        check(ask(a,82,{6,1})[2]==1,"song mode");
        check(ask(a,68,{0,0}).size()==131,"FM6");
        check(ask(a,15).size()>=3,"sample info");
        Engine saved(a.flash());
        check(ask(saved,2,{1,0})==Bytes({1,0,25,65}),"tempo restore");
        check(ask(saved,28,{0})==Bytes({0,91,64,0}),"mix restore");
        check(ask(saved,6,{0})==step,"step restore");
        check(ask(a,22,{3})==Bytes{3},"watch");
        skf_test_tempo(119);
        render(a);
        auto pushes=a.editor({});
        check(pushes.size()>=6 && pushes.front()==0xf0 && pushes.back()==0xf7,"watch pushes");
        ask(a,76,{1}); render(a);
        check(skf_playing(),"transport");
        check(ask(a,9,{1,0})[2]==1 && !skf_playing(),"save while playing");
        a.dawMode(true); ask(a,76,{1}); render(a);
        check(!skf_playing(),"DAW mode");
        check(ask(a,3,{1,14,1,64})==Bytes({1,14,0,64}),"DAW route ack");
        check(ask(a,2,{1,14})==Bytes({1,14,0,64}),"DAW route guard");
        std::cout<<"Native editor: frames, six parts, sounds, project, song, save/restore, pushes, DAW mode OK\n";
    } catch (const std::exception& e){ std::cerr<<e.what()<<'\n'; return 1; }
}
