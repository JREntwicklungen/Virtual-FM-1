// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "SkiffCore.h"
#include "SkiffPull.h"
#include <cstdlib>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <mutex>
namespace skiff {
// All control calls serialized with the render path. Never import into a
// live engine: construct a new engine off the audio thread, then swap.
class Engine {
    struct Free { void operator()(void* p) const { std::free(p); } };
    std::unique_ptr<void,Free> state_;
    mutable std::mutex lock_;
    bool daw_ = false;
    void bind() const { skf_bind(state_.get()); }
    void advance(unsigned ms) {
        float l[128],r[128];
        for(unsigned n=ms*441u/10u;n;){
            unsigned k=n>128?128:n;skf_render(l,r,k);n-=k;
        }
    }
public:
    explicit Engine(const Bytes& flash={}) {
        auto n=skf_state_size();
        if(!n || n%16 || n>64*1024*1024) throw std::runtime_error("invalid SKIFF state size");
        state_.reset(std::aligned_alloc(16,size_t(n)));
        if(!state_ || !skf_state_init(state_.get())) throw std::runtime_error("SKIFF state initialization failed");
        bind();
        if(flash.empty()) skf_boot_empty();
        else if(flash.size()!=skf_flash_size() || !skf_boot_flash(flash.data(),uint32_t(flash.size())))
            throw std::runtime_error("invalid SKIFF flash");
        advance(600);
    }
    void render(float* l,float* r,unsigned n) {
        std::lock_guard<std::mutex> g(lock_);bind();skf_render(l,r,n);
    }
    void renderStems(float* l,float* r,float** stems,unsigned n) {
        std::lock_guard<std::mutex> g(lock_);bind();skf_render_stems(l,r,stems,n);
    }
    void midi(const uint8_t* p,int n) {
        if(n<1 || n>3 || !p || p[0]==0xf0 || p[0]==0xf7) return;
        std::lock_guard<std::mutex> g(lock_);bind();
        skf_midi(p[0],n>1?p[1]:0,n>2?p[2]:0);
    }
    int followSound(const Bytes& data, const Bytes& previous) {
        std::lock_guard<std::mutex> g(lock_);
        bind();
        return skf_follow_sound(data.data(),uint32_t(data.size()),
            previous.size()==data.size() ? previous.data() : nullptr);
    }
    int selected() const {
        std::lock_guard<std::mutex> g(lock_);
        bind();
        return int(skf_selected());
    }
    Bytes editor(const Bytes& frame) {
        if(frame.size()>1024) return {};
        Bytes reply(4096);
        std::lock_guard<std::mutex> g(lock_);
        bind();
        reply.resize(skf_editor(frame.data(),uint32_t(frame.size()),reply.data(),uint32_t(reply.size())));
        return reply;
    }
    void dawMode(bool enabled) {
        std::lock_guard<std::mutex> g(lock_);
        if (daw_ == enabled) return;
        bind();
        skf_daw_mode(enabled);
        daw_ = enabled;
    }
    void stop() {
        std::lock_guard<std::mutex> g(lock_);bind();skf_stop();
    }
    void playButton(bool down) {
        std::lock_guard<std::mutex> g(lock_);bind();if(!daw_)skf_test_play_button(down?1:0);
    }
    Bytes flash(bool live = true) const {
        // A relocated instance contains self-pointers. Save and roll back at
        // the original address, including pending pattern writes and transport.
        Bytes backup(live ? size_t(skf_state_size()) : 0);
        Bytes b(skf_flash_size());
        std::lock_guard<std::mutex> g(lock_);bind();
        if(live) {
            std::memcpy(backup.data(), state_.get(), backup.size());
            if(daw_) skf_daw_mode(0); else skf_stop(); // keep_all needs stopped transport
            if(!skf_capture_live()) {
                std::memcpy(state_.get(), backup.data(), backup.size());
                throw std::runtime_error("SKIFF live project capture failed");
            }
        }
        bool copied = skf_copy_flash(b.data(),uint32_t(b.size())) != 0;
        if(live) std::memcpy(state_.get(), backup.data(), backup.size());
        if(!copied) throw std::runtime_error("SKIFF flash copy failed");
        return b;
    }
    static std::shared_ptr<Engine> fromObjects(const Objects& objects) {
        auto expected=ids();
        if(objects.size()!=expected.size()) throw std::runtime_error("incomplete SKIFF snapshot");
        Engine staging;
        staging.bind();
        auto restore=[&](int id){
            const auto& b=objects.at(id);
            if(b.size()>(id>=32?81920u:3840u) || ((id==0||id==1)&&b.empty()))
                throw std::runtime_error("invalid SKIFF snapshot object");
            if(skf_restore_object(uint32_t(id),b.data(),uint32_t(b.size())))
                throw std::runtime_error("SKIFF restore rejected object "+std::to_string(id));
        };
        for(auto id:expected) if(id) restore(id);
        restore(0);
        return std::make_shared<Engine>(staging.flash(false));
    }
};
}
