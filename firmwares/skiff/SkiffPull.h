// SKIFF snapshot reader. No hardware writes or engine restore.
#pragma once
#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <stdexcept>
#include <vector>
#include <string>

namespace skiff {
using Bytes = std::vector<uint8_t>;
using Objects = std::map<int, Bytes>;
// Transport must return the payload of a matching editor reply, or nullopt.
using Ask = std::function<std::optional<Bytes>(int, const Bytes&, int)>;
inline Bytes ids() {
    Bytes out{0,1,2,3,4,5,6,7,8,9};
    for (int i=16;i<=34;++i) out.push_back(uint8_t(i));
    return out;
}
inline uint32_t crc(const Bytes& b) {
    uint32_t c=0xffffffffu;
    for (auto v:b) { c^=v; for(int i=0;i<8;++i) c=(c>>1)^((c&1)?0xedb88320u:0u); }
    return ~c;
}
inline uint32_t number(const Bytes& b, size_t p) {
    if(p+5>b.size() || b[p+4]>15) throw std::runtime_error("invalid u32");
    uint32_t n=0;
    for(unsigned i=0;i<5;++i) { if(b[p+i]>127) throw std::runtime_error("invalid MIDI byte"); n|=uint32_t(b[p+i])<<(7*i); }
    return n;
}
inline void appendNumber(Bytes& b,uint32_t n) {
    for(unsigned i=0;i<5;++i) b.push_back(uint8_t((n>>(7*i))&127));
}
inline Bytes unpack(const Bytes& b,size_t p,size_t n) {
    Bytes out;
    while(out.size()<n) {
        size_t k=std::min<size_t>(7,n-out.size());
        if(p+1+k>b.size()) throw std::runtime_error("short chunk");
        auto mask=b[p++];
        if(mask>>k) throw std::runtime_error("invalid mask");
        for(size_t i=0;i<k;++i) { auto v=b[p++]; if(v>127) throw std::runtime_error("invalid MIDI byte"); out.push_back(uint8_t(v|(((mask>>i)&1)<<7))); }
    }
    if(p!=b.size()) throw std::runtime_error("trailing chunk");
    return out;
}
inline Bytes request(const Ask& ask,int cmd,const Bytes& args,int timeout) {
    if(cmd!=1 && cmd!=65 && cmd!=66) throw std::runtime_error("command not allowed");
    auto r=ask(cmd,args,timeout);
    if(!r || std::any_of(r->begin(),r->end(),[](auto b){return b>127;})) throw std::runtime_error("missing or invalid reply");
    return *r;
}
struct Identity { std::string version; unsigned tracks; };
inline Identity identify(const Ask& ask) {
    auto b=request(ask,1,{},1500);
    size_t p=0;
    auto str=[&](){auto start=p; while(p<b.size() && b[p]) ++p; if(p==b.size()) throw std::runtime_error("invalid INFO string"); std::string s(b.begin()+start,b.begin()+p); ++p; return s;};
    auto version=str();
    if(p+5>b.size()) throw std::runtime_error("short INFO");
    unsigned engines=b[p]; p+=5;
    for(unsigned i=0;i<engines;++i) str();
    if(p>=b.size() || b[p]!=6) throw std::runtime_error("not a six-track device");
    return {version,b[p]};
}
inline Objects pull(const Ask& ask, const std::function<bool(size_t,size_t)>& progress={}) {
    // Caller must explicitly authorize capture: firmware LIST stops playback and may flush patterns.
    auto m=request(ask,65,{},4000);
    auto expected=ids();
    if(m.size()!=3+11*expected.size() || m[0]!=1 || m[1]!=0 || m[2]!=expected.size())
        throw std::runtime_error("unsupported SKIFF manifest or capture failed");
    struct Entry { int id; uint32_t size, crc; };
    std::vector<Entry> entries;
    size_t total=0,done=0;
    for(size_t i=0;i<expected.size();++i) {
        size_t p=3+11*i;
        auto n=number(m,p+1), c=number(m,p+6);
        if(m[p]!=expected[i] || n>(m[p]>=32?81920u:3840u) || (!n && c) || (i<2 && !n))
            throw std::runtime_error("invalid SKIFF manifest object");
        entries.push_back({m[p],n,c}); total+=n;
    }
    Objects out;
    for(auto e:entries) {
        Bytes data;
        while(data.size()<e.size) {
            uint32_t off=uint32_t(data.size()), n=std::min<uint32_t>(256,e.size-off);
            Bytes q{uint8_t(e.id)}; appendNumber(q,off); q.push_back(uint8_t(n&127)); q.push_back(uint8_t(n>>7));
            auto r=request(ask,66,q,1500);
            if(r.size()<9 || r[0]!=e.id || r[1]!=0 || number(r,2)!=off || (unsigned(r[7])|(unsigned(r[8])<<7))!=n)
                throw std::runtime_error("unexpected backup chunk");
            auto chunk=unpack(r,9,n); data.insert(data.end(),chunk.begin(),chunk.end());
            done+=n; if(progress && !progress(done,total)) throw std::runtime_error("cancelled");
        }
        if(crc(data)!=e.crc) throw std::runtime_error("backup CRC mismatch");
        out.emplace(e.id,std::move(data));
    }
    return out;
}
}
