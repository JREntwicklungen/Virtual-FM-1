// SPDX-License-Identifier: GPL-3.0-only
#include "SkiffFollow.h"
#include <iostream>

int main(int argc,char** argv){
    juce::ScopedJuceInitialiser_GUI gui;
    if(argc!=3) return 2;
    Fm1Link link;
    if(!link.open(argv[1],argv[2])) return 3;
    auto ask=skiff::midiAsk(link);
    auto info=skiff::verifySkiff(ask);
    auto sound=skiff::readSelectedSound(ask);
    if(sound.empty()) return 4;
    std::cout<<info.version<<" selected "<<int(sound[0])+1<<" engine "<<int(sound[1])
             <<" preset "<<int(sound[2])<<" bytes "<<sound.size()<<std::endl;
    skiff::Engine a,b;
    auto original=b.flash();
    if(a.followSound(sound,{})!=1 || a.followSound(sound,sound)!=0) return 5;
    auto bad=sound;bad.pop_back();
    if(a.followSound(bad,sound)!=-1) return 6;
    if(b.flash()!=original) return 7;
    for(uint8_t k=0;k<6;++k){
        auto part=skiff::readTrackSound(ask,k);
        if(a.followSound(part,{})!=1) return 10+k;
        auto mixer=part;
        mixer[3]^=1;
        if(a.followSound(mixer,part)!=0) return 20+k;
    }
    std::cout<<"Six parts applied, mixer-only changes ignored"<<std::endl;
    link.close();
    auto e=std::make_shared<skiff::Engine>();
    SkiffFollow first,second;
    first.start(argv[1],argv[2],e);
    second.start(argv[1],argv[2],std::make_shared<skiff::Engine>());
    juce::Thread::sleep(1100);
    std::cout<<first.status()<<" / "<<second.status()<<std::endl;
    if(!first.active() || second.active() || !first.status().startsWith("Following track")) return 8;
    first.editorClosed();
    if(first.active()) return 9;
    first.keepFollowing=true;
    first.start(argv[1],argv[2],e);
    juce::Thread::sleep(600);
    first.editorClosed();
    if(!first.active()) return 30;
    first.stop();
    if(first.active() || first.keepFollowing) return 31;
    std::cout<<"Close stops by default, explicit background follow survives, stop clears opt-in"<<std::endl;
    return 0;
}
