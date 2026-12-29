// SPDX-License-Identifier: GPL-3.0-only
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <vector>
#include <thread>
extern "C" {
uint64_t skf_state_size();
int skf_state_init(void*);
void skf_bind(void*);
void skf_boot_empty();
uint32_t skf_flash_size();
int skf_boot_flash(const uint8_t*,uint32_t);
int skf_copy_flash(uint8_t*,uint32_t);
uint32_t skf_rate();
void skf_render(float*,float*,uint32_t);
uint32_t skf_now();
void skf_test_song();
void skf_test_tempo(uint32_t);
uint32_t skf_test_get_tempo();
void skf_test_flash_byte(uint32_t);
uint32_t skf_test_get_flash_byte();
}
static void require(bool ok,const char* why) { if(!ok) throw std::runtime_error(why); }
struct Instance {
    std::unique_ptr<void,decltype(&std::free)> state{nullptr,&std::free};
    Instance() {
        auto n=skf_state_size();
        require(n>0 && n%16==0 && n<64*1024*1024,"state size");
        state.reset(std::aligned_alloc(16,size_t(n)));
        require(bool(state) && skf_state_init(state.get()),"state initialization");
        bind(); skf_boot_empty();
    }
    void bind() { skf_bind(state.get()); }
    void render(std::vector<float>& l,std::vector<float>& r) {
        bind(); skf_render(l.data(),r.data(),uint32_t(l.size()));
    }
};
int main() {
    try {
        Instance a,b;
        a.bind(); require(skf_rate()==44100,"native rate");
        skf_test_tempo(123); skf_test_flash_byte(42);
        skf_test_song();
        b.bind(); skf_test_tempo(99); skf_test_flash_byte(17);
        require(skf_test_get_tempo()==99 && skf_test_get_flash_byte()==17,"instance B");
        a.bind(); require(skf_test_get_tempo()==123 && skf_test_get_flash_byte()==42,"instance A");
        std::vector<float> al(44100),ar(44100),bl(44100),br(44100);
        a.render(al,ar);
        a.bind(); auto at=skf_now();
        b.render(bl,br);
        b.bind(); auto bt=skf_now();
        a.bind(); require(skf_now()==at,"B advanced A clock");
        a.render(al,ar);
        b.bind(); require(skf_now()==bt && skf_test_get_tempo()==99 && skf_test_get_flash_byte()==17,"A modified B");
        // Fresh identical engines rendered in interleaved calls and distinct threads.
        Instance c,d;
        std::vector<float> cl(44100),cr(44100),dl(44100),dr(44100);
        auto play=[](Instance& i) {
            i.bind(); skf_test_song(); skf_test_tempo(120);
            // MIDI start uses the firmware MIDI parser; do not assume panel bit layout.
        };
        play(c); play(d);
        std::thread t1([&]{c.render(cl,cr);}),t2([&]{d.render(dl,dr);});
        t1.join();t2.join();
        require(cl==dl && cr==dr,"parallel render mismatch");
        require(std::all_of(cl.begin(),cl.end(),[](float v){return std::isfinite(v);}),"nonfinite output");
        std::cout<<"SKIFF isolated state "<<skf_state_size()<<" bytes per instance; independent tempo, NOR and clock\n";
        return 0;
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
