// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "SkiffEngine.h"
#include <array>

extern "C" {
uint32_t skf_export_begin();
int skf_export_half(uint32_t*, uint32_t*, uint32_t);
uint32_t skf_rate();
}

namespace skiff {
namespace smf {
constexpr unsigned ppq = 960;
inline void vlq(Bytes& b, unsigned v) {
    for (int shift = 21; shift; shift -= 7)
        if (v >> shift) b.push_back(uint8_t(128 | ((v >> shift) & 127)));
    b.push_back(uint8_t(v & 127));
}
struct Track {
    Bytes data;
    unsigned last = 0;
    std::array<bool,128> held{};
    void name(const std::string& s) {
        data = {0, 0xff, 3, uint8_t(s.size())};
        data.insert(data.end(), s.begin(), s.end());
    }
    void event(unsigned tick, uint8_t status, uint8_t key, uint8_t value) {
        if (tick < last || key > 127 || value > 127)
            throw std::runtime_error("Invalid SKIFF MIDI event");
        vlq(data, tick-last);
        data.insert(data.end(), {status,key,value});
        last = tick;
        if ((status & 0xf0) != 0xb0) held[key] = (status & 0xf0) == 0x90 && value;
    }
    void finish(Bytes& file, unsigned tick) {
        vlq(data, tick-last);
        data.insert(data.end(), {0xff,0x2f,0});
        const auto n = data.size();
        file.insert(file.end(), {'M','T','r','k',uint8_t(n>>24),uint8_t(n>>16),uint8_t(n>>8),uint8_t(n)});
        file.insert(file.end(), data.begin(), data.end());
    }
};

// The caller owns a private bound engine on this thread. Never use a live instance.
inline Bytes capture(unsigned maxBars) {
    if (!maxBars || maxBars > 1024) throw std::runtime_error("Select 1–1024 bars");
    const unsigned bpm = skf_export_begin();
    if (bpm < 4 || bpm > 999) throw std::runtime_error("Invalid SKIFF transport or tempo");
    const auto micros = (60000000u + bpm/2) / bpm;
    Track conductor;
    conductor.name("SKIFF");
    conductor.data.insert(conductor.data.end(), {0,0xff,0x51,3,uint8_t(micros>>16),uint8_t(micros>>8),uint8_t(micros)});
    std::array<Track,6> tracks;
    for (unsigned i=0; i<6; ++i) tracks[i].name("SKIFF Track " + std::to_string(i+1));
    const unsigned rate = skf_rate(), limit = maxBars * 4 * ppq;
    if (!rate) throw std::runtime_error("Invalid sample rate");
    int64_t start = -1;
    unsigned end = limit;
    bool stopped = false;
    auto ticks = [&](int64_t sample) {
        return unsigned(((sample-start)*bpm*ppq + 30*rate)/(60*rate));
    };
    for (int64_t base = 0; !stopped; base += 128) {
        if (start >= 0 && ticks(base) >= limit) break;
        if (start < 0 && base > 10*rate) throw std::runtime_error("SKIFF transport did not start");
        uint32_t packets[128], offsets[128];
        const int n = skf_export_half(packets, offsets, 128);
        if (n < 0) throw std::runtime_error("SKIFF MIDI OUT overflow or invalid timestamp");
        for (int i=0; i<n; ++i) {
            const auto pkt = packets[i];
            const uint8_t status = uint8_t(pkt);
            const int64_t sample = base + offsets[i];
            if (status == 0xfa && start < 0) start = sample;
            if (start < 0) continue;
            const auto tick = ticks(sample);
            if (tick >= limit) { stopped = true; break; }
            if (status == 0xfc) { end = tick; stopped = true; break; }
            const auto ch = status & 15u, kind = status & 0xf0u;
            if (ch < 6 && (kind == 0x80 || kind == 0x90 || kind == 0xb0))
                tracks[ch].event(tick, status, uint8_t(pkt>>8), uint8_t(pkt>>16));
        }
    }
    Bytes file{'M','T','h','d',0,0,0,6,0,1,0,7,uint8_t(ppq>>8),uint8_t(ppq)};
    conductor.finish(file,end);
    for (unsigned ch=0; ch<6; ++ch) {
        auto& t = tracks[ch];
        for (unsigned key=0; key<128; ++key)
            if (t.held[key]) t.event(end,uint8_t(0x80|ch),uint8_t(key),0);
        t.finish(file,end);
    }
    return file;
}
} // namespace smf

// Worker thread only. The firmware runs SONG ONCE from the top; maxBars
// also bounds projects with empty lists that loop their current patterns.
inline Bytes exportSongMidi(const Bytes& flash, unsigned maxBars=256) {
    if (flash.empty()) throw std::runtime_error("Missing SKIFF project");
    Engine isolated(flash);
    return smf::capture(maxBars);
}
} // namespace skiff
