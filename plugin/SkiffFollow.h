// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "SkiffEngine.h"
#include "SkiffLink.h"
#include <thread>
#include <atomic>

// Processor ownership allows explicit background follow after editor close.
// Never reopen hardware as part of project restore.
class SkiffFollow {
    inline static std::atomic<SkiffFollow*> owner{nullptr};
    std::thread worker;
    juce::WaitableEvent wake;
    mutable std::mutex guard;
    juce::String message;
    void report(juce::String text) {
        std::lock_guard<std::mutex> l(guard);
        message=std::move(text);
    }
    void release(){
        auto* expected=this;
        owner.compare_exchange_strong(expected,nullptr);
    }
public:
    std::atomic<bool> keepFollowing{false};
    void editorClosed(){
        if(!keepFollowing.load()) stop();
    }
    ~SkiffFollow(){stop();}
    bool active() const { return owner.load()==this; }
    juce::String status() const {
        std::lock_guard<std::mutex> l(guard);
        return message;
    }
    void stop(){
        keepFollowing=false;
        release();
        wake.signal();
        if(worker.joinable()) worker.join();
    }
    void start(juce::String in,juce::String out,std::shared_ptr<skiff::Engine> engine){
        const bool keep=keepFollowing.load();
        stop();
        keepFollowing=keep;
        if(!engine) return;
        SkiffFollow* empty=nullptr;
        if(!owner.compare_exchange_strong(empty,this)){
            report("Turn Follow Hardware off in the other instance first.");
            return;
        }
        wake.reset();
        report("Checking FM-1...");
        try {
            worker=std::thread([this,in,out,engine]{
                try {
                    Fm1Link link;
                    if(!link.open(in,out)) throw std::runtime_error("Could not open FM-1 ports.");
                    auto ask=skiff::midiAsk(link);
                    skiff::verifySkiff(ask);
                    std::array<skiff::Bytes,6> last;
                    // Capture all six baselines before following the selected part.
                    for(uint8_t k=0;k<6 && active();++k) last[k]=skiff::readTrackSound(ask,k);
                    while(active()){
                        auto data=skiff::readSelectedSound(ask);
                        if(!data.empty() && active()){
                            auto& prev=last[data[0]];
                            // Selection by itself never replaces a local sound.
                            if(!prev.empty() && prev!=data && engine->followSound(data,prev)<0)
                                throw std::runtime_error("Incompatible SKIFF sound format.");
                            prev=std::move(data);
                            report("Following track "+juce::String(int(prev[0])+1)+"  /  Turn PRESETS on the FM-1");
                        }
                        if(wake.wait(120)) break;
                    }
                } catch(const std::exception& e){ report("Follow stopped: "+juce::String(e.what())); }
                release();
            });
        } catch(...) {release(); report("Cannot start hardware worker.");}
    }
};
