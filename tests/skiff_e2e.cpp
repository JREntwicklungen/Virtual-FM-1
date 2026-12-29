// SPDX-License-Identifier: GPL-3.0-only
// Test-only archive between fresh native simulator processes. Not user format.
#include "../firmwares/skiff/SkiffPull.h"
#include <fstream>
#include <iostream>
#include <array>
extern "C" {
int skiff_test_fixture(const char*,const char*);
int skiff_test_ask(int,const uint8_t*,uint32_t,uint8_t*,uint32_t);
int skiff_test_reference(const char*);
void skiff_test_begin_restore();
int skiff_test_restore(int,const uint8_t*,uint32_t);
int skiff_test_flash(const char*);
int skiff_test_render(const char*,const char*);
}
using namespace skiff;
static void require(bool ok,const std::string& msg) { if(!ok) throw std::runtime_error(msg); }
static void check(int rc,const std::string& what) { require(rc==0,what+" rc="+std::to_string(rc)); }
static void put32(std::ostream& f,uint32_t n) {
    for(unsigned i=0;i<4;i++) f.put(char((n>>(8*i))&255));
}
static uint32_t get32(std::istream& f) {
    uint32_t n=0;
    for(unsigned i=0;i<4;i++) { int c=f.get(); require(c>=0,"short archive"); n|=uint32_t(c)<<(8*i); }
    return n;
}
int main(int argc,char** argv) {
    try {
        require(argc>=2,"missing mode");
        std::string mode=argv[1];
        if(mode=="capture" && argc==6) {
            check(skiff_test_fixture(argv[2],argv[3]),"fixture");
            auto objects=pull([](int cmd,const Bytes& a,int)->std::optional<Bytes>{
                std::array<uint8_t,4096> out{};
                int n=skiff_test_ask(cmd,a.data(),uint32_t(a.size()),out.data(),uint32_t(out.size()));
                if(n<0) return {};
                return Bytes(out.begin(),out.begin()+n);
            });
            require(objects.size()==29 && !objects.at(2).empty() && !objects.at(32).empty()
                && objects.at(33).empty() && objects.at(34).empty(),"missing expected objects");
            std::ofstream f(argv[4],std::ios::binary);
            f.write("SKFTEST1",8);
            for(auto& [id,b]:objects) {
                put32(f,uint32_t(id)); put32(f,uint32_t(b.size())); put32(f,crc(b));
                if(!b.empty()) f.write(reinterpret_cast<const char*>(b.data()),b.size());
            }
            f.close(); require(bool(f),"archive write failed");
            check(skiff_test_reference(argv[5]),"reference flash");
            std::cout<<"Pulled "<<objects.size()<<" real firmware backup objects, sample "<<objects.at(32).size()<<" bytes\n";
        } else if(mode=="restore" && argc==4) {
            std::ifstream f(argv[2],std::ios::binary);
            char magic[8]{}; f.read(magic,8);
            require(f && std::string(magic,8)=="SKFTEST1","bad archive magic");
            Objects objects;
            for(int id:ids()) {
                require(get32(f)==uint32_t(id),"bad ID");
                auto n=get32(f),c=get32(f);
                require(n<=(id>=32?81920u:3840u),"oversize");
                Bytes b(n);
                if(n) f.read(reinterpret_cast<char*>(b.data()),n);
                require(f && crc(b)==c,"archive CRC");
                objects.emplace(id,std::move(b));
            }
            require(f.peek()==EOF && !objects.at(0).empty() && !objects.at(1).empty(),"invalid archive");
            skiff_test_begin_restore();
            // The live project is restored last, after its dependent objects.
            for(auto& [id,b]:objects) if(id!=0)
                check(skiff_test_restore(id,b.data(),uint32_t(b.size())),"restore "+std::to_string(id));
            auto& live=objects.at(0);
            check(skiff_test_restore(0,live.data(),uint32_t(live.size())),"restore live");
            check(skiff_test_flash(argv[3]),"destination flash");
        } else if(mode=="render" && argc==4) {
            check(skiff_test_render(argv[2],argv[3]),"render and restored state");
        } else throw std::runtime_error("usage: capture HDR DATA ARCHIVE FLASH | restore ARCHIVE FLASH | render FLASH AUDIO");
        return 0;
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
