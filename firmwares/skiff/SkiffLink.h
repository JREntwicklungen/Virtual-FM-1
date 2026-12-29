// Explicitly selected hardware, independent of the existing firmware session.
#pragma once
#include "SkiffPull.h"
#include "Fm1Link.h"
#include <cstdio>

namespace skiff {
inline Ask midiAsk(Fm1Link& link) {
    return [&link](int cmd,const Bytes& args,int timeout)->std::optional<Bytes> {
        if(cmd!=1 && cmd!=65 && cmd!=66) throw std::runtime_error("hardware command forbidden");
        Bytes frame{0xf0,0x7d,0x46,0x4c,uint8_t(cmd)};
        frame.insert(frame.end(),args.begin(),args.end()); frame.push_back(0xf7);
        return link.ask<Bytes>(frame,[cmd,args](const Bytes& f)->std::optional<Bytes>{
            if(f.size()<6 || f[0]!=0xf0 || f[1]!=0x7d || f[2]!=0x46 || f[3]!=0x4c || f[4]!=cmd || f.back()!=0xf7) return std::nullopt;
            Bytes b(f.begin()+5,f.end()-1);
            // Reject stale GET replies; let the parser report device errors.
            if(cmd==66 && b.size()>=2 && b[1]==0) {
                if(b.size()<9 || args.size()!=8 || b[0]!=args[0] ||
                   !std::equal(args.begin()+1,args.end(),b.begin()+2)) return std::nullopt;
            }
            return b;
        },timeout,1);
    };
}
inline juce::String archiveJson(const Objects& objects,const Identity& identity) {
    auto root=std::make_unique<juce::DynamicObject>();
    root->setProperty("format","felucca-backup");
    root->setProperty("version",1);
    root->setProperty("firmware",juce::String(identity.version));
    root->setProperty("created",juce::Time::getCurrentTime().toISO8601(true));
    juce::Array<juce::var> entries;
    for(const auto& [id,data]:objects) {
        auto e=std::make_unique<juce::DynamicObject>();
        e->setProperty("id",id);
        e->setProperty("size",int(data.size()));
        e->setProperty("crc",juce::int64(crc(data)));
        e->setProperty("data",data.empty()?juce::String():juce::Base64::toBase64(data.data(),data.size()));
        entries.add(juce::var(e.release()));
    }
    root->setProperty("objects",entries);
    return juce::JSON::toString(juce::var(root.release()));
}
inline int probe(const juce::String& cmd,int argc,char** argv) {
    try {
        bool capture=cmd=="skiff-pull";
        if((capture && (argc!=6 || juce::String(argv[5])!="--allow-capture")) || (!capture && argc!=4)) {
            std::fprintf(stderr,"Usage: fm1_probe skiff-info INPUT_ID OUTPUT_ID\n       fm1_probe skiff-pull INPUT_ID OUTPUT_ID FILE.json --allow-capture\nCapture stops playback and may persist pending patterns.\n");
            for(auto& d:Fm1Link::inputs()) std::printf("IN  %s  %s\n",d.identifier.toRawUTF8(),d.name.toRawUTF8());
            for(auto& d:Fm1Link::outputs()) std::printf("OUT %s  %s\n",d.identifier.toRawUTF8(),d.name.toRawUTF8());
            return 2;
        }
        Fm1Link link;
        if(!link.open(argv[2],argv[3])) throw std::runtime_error("cannot open selected MIDI ports");
        auto ask=midiAsk(link); auto id=identify(ask);
        std::printf("INFO: %s; tracks: %u (candidate only)\n",id.version.c_str(),id.tracks);
        if(!capture) return 0;
        auto file=juce::File::getCurrentWorkingDirectory().getChildFile(argv[4]);
        if(file.exists()) throw std::runtime_error("output already exists");
        auto objects=pull(ask,[](size_t done,size_t total){
            std::printf("\r%zu/%zu bytes",done,total); std::fflush(stdout); return true;
        });
        juce::TemporaryFile temp(file);
        if(!temp.getFile().replaceWithText(archiveJson(objects,id)) || file.exists() || !temp.overwriteTargetFileWithTemporary())
            throw std::runtime_error("cannot save snapshot");
        std::printf("\nOK: %zu objects, CRC verified; %s\n",objects.size(),file.getFullPathName().toRawUTF8());
        return 0;
    } catch(const std::exception& e) { std::fprintf(stderr,"SKIFF: %s\n",e.what()); return 1; }
}
}
