// SPDX-License-Identifier: GPL-3.0-only
#include <initializer_list>
#import <Cocoa/Cocoa.h>
#include <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#include <dlfcn.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>

static void check(int status, int line) {
    if (status) { fprintf(stderr, "line %d: %d\n", line, status); exit(1); }
}
#define CHECK(x) check((x), __LINE__)

static void checkEditor(AudioUnit au) {
    @autoreleasepool {
        AudioUnitCocoaViewInfo info{};
        UInt32 size=sizeof info;
        CHECK(AudioUnitGetProperty(au,kAudioUnitProperty_CocoaUI,kAudioUnitScope_Global,0,&info,&size));
        Class cls=NSClassFromString((NSString*)info.mCocoaAUViewClass[0]);
        CHECK(!cls);
        id<AUCocoaUIBase> factory=[[cls alloc] init];
        NSView* view=[factory uiViewForAudioUnit:au withSize:NSMakeSize(900,600)];
        CHECK(!view || view.frame.size.width<200 || view.frame.size.height<120);
        printf("Cocoa editor %.0f x %.0f OK\n",view.frame.size.width,view.frame.size.height);
        [(id)factory release];
        CFRelease(info.mCocoaAUViewClass[0]);
        CFRelease(info.mCocoaAUViewBundleLocation);
    }
}

int main(int argc, char** argv) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        CHECK(argc>3);
        const bool tones = argc == 3;
        AudioComponent component{};
        if(argc==1){
            AudioComponentDescription desc{'aumu','Fm1c','Jscn',0,0};
            component=AudioComponentFindNext(nullptr,&desc);
            CHECK(!component);
            UInt32 version=0;
            CHECK(AudioComponentGetVersion(component,&version));
            printf("Registered Fm1c version 0x%x\n",version);
        }else{
            auto lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
            if (!lib) { fprintf(stderr, "%s\n", dlerror()); return 1; }
            auto factory = (AudioComponentFactoryFunction)dlsym(lib, "Virtual_FM_1AUFactory");
            CHECK(!factory);
            AudioComponentDescription desc{'aumu', 'SkT8', 'Jscn', 0, 0};
            component = AudioComponentRegister(&desc, CFSTR("Jscn: SKIFF routing test"), 1, factory);
        }
        CHECK(!component);
        AudioUnit au{};
        CHECK(AudioComponentInstanceNew(component, &au));
        constexpr auto out = kAudioUnitScope_Output;
        constexpr auto count = kAudioUnitProperty_ElementCount;
        UInt32 size = 0;
        Boolean writable = false;
        CHECK(AudioUnitGetPropertyInfo(au, count, out, 0, &size, &writable));
        CHECK(writable);
        for (UInt32 unsupported : {16u,25u})
            CHECK(AudioUnitSetProperty(au,count,out,0,&unsupported,sizeof unsupported)==noErr);
        constexpr UInt32 buses=8;
        for (double rate : {44100.0,48000.0,96000.0}) {
            UInt32 actual = 0;
            size = sizeof actual;
            CHECK(AudioUnitGetProperty(au, count, out, 0, &actual, &size));
            CHECK(actual != buses);
            for(UInt32 b=0;b<buses;++b){
                AudioStreamBasicDescription fmt{};
                size=sizeof fmt;
                CHECK(AudioUnitGetProperty(au,kAudioUnitProperty_StreamFormat,out,b,&fmt,&size));
                CHECK(fmt.mChannelsPerFrame!=2 || fmt.mBytesPerFrame!=sizeof(float));
                fmt.mSampleRate = rate;
                CHECK(AudioUnitSetProperty(au,kAudioUnitProperty_StreamFormat,out,b,&fmt,size));
            }
            CHECK(AudioUnitInitialize(au));
            if(!tones && rate==44100) checkEditor(au);
            int sample=0;
            for (int block = 0; block < 4; ++block) {
                constexpr int sizes[]={31,128,256,512};
                const int n=sizes[block];
                AudioTimeStamp time{};
                time.mFlags = kAudioTimeStampSampleTimeValid;
                time.mSampleTime = sample;
                sample+=n;
                // Include a host that only pulls the stereo master.
                for (UInt32 b = block==0 ? 1u : buses; b-- > 0;) {
                    float data[2][512]{};
                    struct { UInt32 count; AudioBuffer buffers[2]; } list{2, {
                        {1, UInt32(n*sizeof(float)), data[0]}, {1, UInt32(n*sizeof(float)), data[1]}}};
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
                                if ((!std::getenv("FM1_TEST_MASTER") ? t+1 : 0) == b)
                                    expected += 0.02 * sin(2 * M_PI * (2*t+c+1)*i/256);
                            if (fabs(samples[i]-expected) > 1e-5) {
                                fprintf(stderr,"bus %u ch %d frame %d: %g expected %g\n",b,c,i,samples[i],expected);
                                return 1;
                            }
                        }
                    }
                }
            }
            CHECK(AudioUnitUninitialize(au));
            printf("%u stereo buses at %.0f Hz OK%s\n", buses, rate, tones ? " (tones)" : "");
        }
        CHECK(AudioComponentInstanceDispose(au));
    }
}
