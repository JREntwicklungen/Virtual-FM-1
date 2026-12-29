// SPDX-License-Identifier: GPL-3.0-only
#include "../engines/skiff/SkiffCore.h"
#include <array>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <vector>
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
struct Instance {
    std::unique_ptr<void,decltype(&std::free)> state{nullptr,&std::free};
    Instance(const std::vector<uint8_t>& flash){
        state.reset(std::aligned_alloc(16,size_t(skf_state_size())));
        check(bool(state)&&skf_state_init(state.get()),"init");
        bind();check(skf_boot_flash(flash.data(),uint32_t(flash.size())),"boot");
    }
    void bind(){skf_bind(state.get());}
    void advance(unsigned n){
        bind();float l[128],r[128];
        while(n){unsigned k=n>128?128:n;skf_render(l,r,k);n-=k;}
    }
    void start(){
        advance(26460);skf_test_play_button(1);advance(2646);
        skf_test_play_button(0);advance(2646);check(skf_playing(),"transport");
    }
};
int main(int argc,char** argv){
    try{
        check(argc==2,"flash path");
        std::ifstream f(argv[1],std::ios::binary);
        std::vector<uint8_t> flash((std::istreambuf_iterator<char>(f)),{});
        Instance a(flash),b(flash);a.start();b.start();
        std::array<std::array<float,137>,14> stems{};
        std::array<float*,14> ptr{};
        for(unsigned c=0;c<14;++c)ptr[c]=stems[c].data();
        float l[137],r[137],ml[137],mr[137];
        std::array<double,14> peak{};
        for(unsigned block=0;block<1300;++block){
            unsigned n=1+(block*37)%137;
            a.bind();skf_render_stems(l,r,ptr.data(),n);
            b.bind();skf_render(ml,mr,n);
            for(unsigned i=0;i<n;++i){
                check(l[i]==ml[i]&&r[i]==mr[i],"master changed");
                for(unsigned c=0;c<14;++c){
                    check(std::isfinite(stems[c][i]),"nonfinite stem");
                    peak[c]=std::max(peak[c],std::abs(double(stems[c][i])));
                }
            }
        }
        for(unsigned bidx=0;bidx<7;++bidx){
            std::cout<<"bus "<<bidx+1<<" peaks "<<peak[2*bidx]<<" "<<peak[2*bidx+1]<<'\n';
            check(peak[2*bidx]+peak[2*bidx+1]>0.00001,"silent fixture bus");
        }
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
