// SPDX-License-Identifier: GPL-3.0-only
// Exercise the relocated core with the exact transferred sample/project fixture.
#include <cstdint>
#include <cstdlib>
#include <cmath>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <vector>
#include <thread>
extern "C" {
uint64_t skf_state_size();
int skf_state_init(void*);
void skf_bind(void*);
uint32_t skf_flash_size();
int skf_boot_flash(const uint8_t*,uint32_t);
void skf_render(float*,float*,uint32_t);
uint32_t skf_playing();
void skf_test_play_button(int);
int skf_test_imported_project();
}
static void check(bool b,const char* s) {if(!b) throw std::runtime_error(s);}
struct Engine {
    std::unique_ptr<void,decltype(&std::free)> state{nullptr,&std::free};
    explicit Engine(const std::vector<uint8_t>& flash) {
        auto n=skf_state_size();
        check(n && n%16==0 && n<64*1024*1024,"state size");
        state.reset(std::aligned_alloc(16,size_t(n)));
        check(bool(state)&&skf_state_init(state.get()),"init");
        bind();
        check(flash.size()==skf_flash_size(),"flash size");
        check(skf_boot_flash(flash.data(),uint32_t(flash.size())),"boot");
    }
    void bind(){skf_bind(state.get());}
    void advance(uint32_t ms) {
        bind();
        float l[128],r[128];
        for(uint32_t n=ms*441u/10u;n;) {
            uint32_t k=n>128?128:n;
            skf_render(l,r,k);n-=k;
        }
    }
    void start() {
        advance(600);bind();
        check(skf_test_imported_project(),"imported project/sample state");
        skf_test_play_button(1);advance(60);
        bind();skf_test_play_button(0);advance(60);
        bind();check(skf_playing(),"transport not playing");
    }
    std::vector<float> render() {
        bind();std::vector<float> out;out.reserve(176400);
        float l[128],r[128];
        for(uint32_t n=88200;n;) {
            uint32_t k=n>128?128:n;
            skf_render(l,r,k);
            for(uint32_t i=0;i<k;++i){out.push_back(l[i]);out.push_back(r[i]);}
            n-=k;
        }
        return out;
    }
};
int main(int argc,char** argv) {
    try {
        check(argc==3,"usage: test imported.flash reference.f32");
        std::ifstream f(argv[1],std::ios::binary);
        std::vector<uint8_t> flash((std::istreambuf_iterator<char>(f)),{});
        check(!flash.empty(),"missing flash fixture");
        std::ifstream ref(argv[2],std::ios::binary);
        std::vector<float> expected(176400);
        check(bool(ref.read(reinterpret_cast<char*>(expected.data()),expected.size()*sizeof(float))) && ref.peek()==EOF,"reference audio size");
        Engine a(flash),b(flash);a.start();b.start();
        std::vector<float> x,y;
        std::thread ta([&]{x=a.render();}),tb([&]{y=b.render();});
        ta.join();tb.join();
        check(x==y,"concurrent musical render mismatch");
        check(x.size()==expected.size(),"output size");
        double peak=0,maxerr=0,sum=0;
        for(size_t i=0;i<x.size();++i){
            check(std::isfinite(x[i]),"nonfinite output");
            peak=std::max(peak,std::abs(double(x[i])));
            double e=double(x[i])-expected[i];maxerr=std::max(maxerr,std::abs(e));sum+=e*e;
        }
        std::cout<<"relocated musical render peak="<<peak<<" max reference error="<<maxerr<<" RMS error="<<std::sqrt(sum/x.size())<<std::endl;
        check(peak>0.0001,"silent");
        // GCC reference vs Clang relocation: report numerical differences, require tight agreement.
        check(maxerr<=0.00001,"relocated render differs from reference");
        return 0;
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
