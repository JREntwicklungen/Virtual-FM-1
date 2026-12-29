// SPDX-License-Identifier: GPL-3.0-only
#include "../engines/skiff/SkiffEngine.h"
#include <array>
#include <cmath>
#include <iostream>

extern "C" void skf_test_tempo(uint32_t);
extern "C" uint32_t skf_test_get_tempo();
extern "C" uint32_t skf_test_midi_owners(unsigned);
extern "C" void skf_test_remap();
extern "C" int skf_test_remapped();
static void check(bool b, const char* message) {
    if (!b) throw std::runtime_error(message);
}

using Peaks = std::array<double,6>;
static Peaks advance(skiff::Engine& e, unsigned count=36) {
    float l[137], r[137], data[14][137], *stems[14];
    for (unsigned c=0;c<14;++c) stems[c]=data[c];
    Peaks peaks{};
    for (unsigned i=0;i<count;++i) {
        const auto n=1+(i*79u)%137;
        e.renderStems(l,r,stems,n);
        for(unsigned c=0;c<12;++c)
            for(unsigned k=0;k<n;++k) {
                check(std::isfinite(data[c][k]),"non-finite sample");
                peaks[c/2]=std::max(peaks[c/2],std::abs(double(data[c][k])));
            }
    }
    return peaks;
}

static void send(skiff::Engine& e, int s, int a, int b) {
    const uint8_t bytes[]={uint8_t(s),uint8_t(a),uint8_t(b)};
    e.midi(bytes,3);
}

int main() {
    try {
        for(int ch=0;ch<7;++ch) {
            skiff::Engine e;
            skf_test_remap(); // Imported AUTO + SEL + nonstandard channels
            e.dawMode(true);
            e.playButton(true);
            advance(e,60);
            e.playButton(false);
            advance(e,60);
            check(!skf_playing(),"internal play in DAW mode");
            send(e,0x90+ch,60,101);
            auto peaks=advance(e);
            std::cout<<"Channel "<<ch+1;
            for(auto p:peaks) std::cout<<" "<<p;
            std::cout<<std::endl;
            for(int t=0;t<6;++t)
                check((peaks[t]>1e-6)==(t==ch),"wrong dry stem");
            send(e,0x80+ch,60,0);
            advance(e);
            if(ch<6) {
                check(!skf_test_midi_owners(ch),"note off");
                send(e,0x90+ch,64,100);
                send(e,0x90+ch,64,90);
                send(e,0x90+ch,67,80);
                advance(e);
                check(skf_test_midi_owners(ch)==2,"retrigger or chord ownership");
                send(e,0xb0+ch,123,0);
                advance(e);
                check(!skf_test_midi_owners(ch),"all notes off");
                send(e,0x90+ch,60,90);
                send(e,0xb0+ch,64,127);
                send(e,0x90+ch,60,0);
                advance(e);
                if(ch==0) check(skf_test_midi_owners(ch)==1,"pedal hold");
                send(e,0xb0+ch,64,0);
                advance(e);
                check(!skf_test_midi_owners(ch),"pedal up");
                send(e,0x90+ch,62,110);
                advance(e);
            }
            e.stop();
            advance(e);
            check(!skf_playing(),"stop");
            for(unsigned k=0;k<6;++k) check(!skf_test_midi_owners(k),"stuck note");
            e.dawMode(false);
            check(skf_test_remapped(),"original routing lost");
        }
        skiff::Engine a;
        skf_test_tempo(153);
        a.dawMode(true);
        const auto raw=a.flash(false);
        const auto saved=a.flash();
        check(a.flash(false)==raw,"save changed running flash");
        check(skf_test_get_tempo()==153,"save changed running tempo");
        skiff::Engine restored(saved);
        check(skf_test_get_tempo()==153,"unsaved tempo not restored");
        skf_test_tempo(133);
        advance(a);
        check(skf_test_get_tempo()==153,"instance leak");
        std::cout<<"Live snapshot restored and isolated\n";
        return 0;
    } catch (const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
