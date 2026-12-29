#include "../firmwares/skiff/SkiffPull.h"
#include <iostream>
using namespace skiff;
int main() {
    int mode=0, calls=0;
    Objects source; for(auto id:ids()) source[id]={};
    source[0]=Bytes(513,0xab); source[1]={1}; source[16]={2,128}; source[32]=Bytes(800,0xfe);
    Ask mock=[&](int cmd,const Bytes& q,int)->std::optional<Bytes>{
        ++calls;
        if(cmd==1) return Bytes{'F','E','L','U','C','C','A',0,1,0,0,0,0,'A',0,6};
        if(cmd==65) {
            Bytes m{1,0,uint8_t(source.size())};
            for(auto& [id,b]:source) { m.push_back(uint8_t(id)); appendNumber(m,uint32_t(b.size())); appendNumber(m,crc(b)); }
            if(mode==1) m[3]=9;
            return m;
        }
        if(cmd!=66) throw std::runtime_error("unexpected command");
        auto off=number(q,1); unsigned n=q.at(6)|(unsigned(q.at(7))<<7);
        auto& b=source.at(q.at(0)); Bytes r{q[0],0}; appendNumber(r,off); r.push_back(q[6]); r.push_back(q[7]);
        for(unsigned p=0;p<n;) {
            unsigned k=std::min(7u,n-p); uint8_t mask=0;
            for(unsigned i=0;i<k;++i) mask|=uint8_t((b.at(off+p+i)>>7)<<i);
            r.push_back(mask); for(unsigned i=0;i<k;++i) r.push_back(b.at(off+p+i)&127); p+=k;
        }
        if(mode==2) r[9]^=1;
        if(mode==3) r[2]^=1;
        if(mode==4) return std::nullopt;
        return r;
    };
    if(identify(mock).tracks!=6 || pull(mock)!=source) return 1;
    for(mode=1;mode<=4;++mode) {
        bool rejected=false; try { pull(mock); } catch(const std::runtime_error&) { rejected=true; }
        if(!rejected) return 2;
    }
    mode=0; bool cancelled=false;
    try { pull(mock,[](size_t,size_t){return false;}); } catch(const std::runtime_error&) { cancelled=true; }
    if(!cancelled) return 3;
    std::cout<<"SKIFF mock: snapshot, manifest, CRC, offset, timeout and cancellation passed; "<<calls<<" requests\n";
}
