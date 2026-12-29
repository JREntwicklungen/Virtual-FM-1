// SPDX-License-Identifier: GPL-3.0-only
#include "../engines/skiff/SkiffMidiExport.h"
#include <cassert>
#include <cstdio>
extern "C" void skf_test_song();
extern "C" void skf_test_tempo(uint32_t);

int main() {
    skiff::Engine isolated;
    skf_test_song();
    skf_test_tempo(120);
    const auto b = skiff::smf::capture(1);
    assert(b.at(9)==1 && b.at(11)==7 && b.at(12)==3 && b.at(13)==192);
    size_t pos=14;
    auto next = [&](){return b.at(pos++);};
    for (int track=0; track<=6; ++track) {
        assert(next()=='M' && next()=='T' && next()=='r' && next()=='k');
        unsigned len=0;
        for(int j=0;j<4;++j) len=256*len+next();
        const auto end=pos+len;
        unsigned tick=0, notes=0;
        int held[128]{};
        while(pos<end) {
            unsigned dt=0, v;
            do {v=next();dt=128*dt+(v&127);} while(v&128);
            tick+=dt;
            v=next();
            if(v==255) {
                unsigned type=next(), n=next();
                if(type==0x51) assert(track==0 && n==3 && next()==7 && next()==161 && next()==32);
                else pos+=n;
                if(type==0x2f) assert(pos==end && tick==3840);
            } else {
                assert(int(v&15)==track-1);
                const auto k=next(), velocity=next();
                assert(k<128 && velocity<128);
                if((v&240)==144 && velocity) {assert(!held[k]);held[k]=1;++notes;}
                else if((v&240)!=176) {assert(held[k]);held[k]=0;}
            }
        }
        printf("track %d: %u notes, %u ticks\n",track,notes,tick);
        assert(pos==end && (track==0 || notes));
        for(auto h:held) assert(!h);
    }
    assert(pos==b.size());
    auto flash=isolated.flash();
    const auto a=skiff::exportSongMidi(flash,1);
    assert(a==skiff::exportSongMidi(flash,1));
    assert(flash==isolated.flash());
}
