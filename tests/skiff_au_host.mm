// SPDX-License-Identifier: GPL-3.0-only
#include <initializer_list>
#import <Cocoa/Cocoa.h>
#include <AudioToolbox/AudioToolbox.h>
#include <dlfcn.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>

static void check(int status, int line) {
    if (status) { fprintf(stderr, "line %d: %d\n", line, status); exit(1); }
}
#define CHECK(x) check((x), __LINE__)

int main(int argc, char** argv) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        CHECK(argc != 2 && argc != 3);
        const bool tones = argc == 3;
        auto lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
        if (!lib) { fprintf(stderr, "%s\n", dlerror()); return 1; }
        auto factory = (AudioComponentFactoryFunction)dlsym(lib, "Virtual_FM_1AUFactory");
        CHECK(!factory);
        AudioComponentDescription desc{'aumu', 'SkT7', 'Jscn', 0, 0};
        auto component = AudioComponentRegister(&desc, CFSTR("Jscn: SKIFF routing test"), 1, factory);
        CHECK(!component);
        AudioUnit au{};
        CHECK(AudioComponentInstanceNew(component, &au));
        constexpr auto out = kAudioUnitScope_Output;
        constexpr auto count = kAudioUnitProperty_ElementCount;
        UInt32 size = 0;
        Boolean writable = false;
        CHECK(AudioUnitGetPropertyInfo(au, count, out, 0, &size, &writable));
        CHECK(!writable);
        for (UInt32 buses : {7u, 1u, 3u, 7u}) {
            CHECK(AudioUnitSetProperty(au, count, out, 0, &buses, sizeof buses));
            UInt32 actual = 0;
            size = sizeof actual;
            CHECK(AudioUnitGetProperty(au, count, out, 0, &actual, &size));
            CHECK(actual != buses);
            CHECK(AudioUnitInitialize(au));
            constexpr int n = 256;
            for (int block = 0; block < 4; ++block) {
                AudioTimeStamp time{};
                time.mFlags = kAudioTimeStampSampleTimeValid;
                time.mSampleTime = block * n;
                for (UInt32 b = buses; b-- > 0;) {
                    float data[2][n]{};
                    struct { UInt32 count; AudioBuffer buffers[2]; } list{2, {
                        {1, sizeof data[0], data[0]}, {1, sizeof data[1], data[1]}}};
                    AudioUnitRenderActionFlags flags = 0;
                    CHECK(AudioUnitRender(au, &flags, &time, b, n, (AudioBufferList*)&list));
                    for (int c = 0; c < 2; ++c) {
                        auto samples = (float*)list.buffers[c].mData;
                        CHECK(!samples);
                        for (int i = 0; i < n; ++i) {
                            CHECK(!std::isfinite(samples[i]));
                            if (!tones) continue;
                            double expected = 0;
                            for (UInt32 t = 0; t < 7; ++t)
                                if ((t < buses ? t : 0) == b)
                                    expected += 0.02 * sin(2 * M_PI * (2*t+c+1)*i/n);
                            if (fabs(samples[i]-expected) > 1e-5) {
                                fprintf(stderr,"bus %u ch %d frame %d: %g expected %g\n",b,c,i,samples[i],expected);
                                return 1;
                            }
                        }
                    }
                }
            }
            CHECK(AudioUnitUninitialize(au));
            printf("%u stereo buses OK%s\n", buses, tones ? " (tones)" : "");
        }
        CHECK(AudioComponentInstanceDispose(au));
    }
}
