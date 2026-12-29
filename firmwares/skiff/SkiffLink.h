// Explicitly selected hardware, independent of the existing firmware session.
#pragma once
#include "SkiffPull.h"
#include "Fm1Link.h"
#include <cstdio>

namespace skiff {
inline Ask midiAsk(Fm1Link& link) {
    return [&link](int cmd,const Bytes& args,int timeout)->std::optional<Bytes> {
        const bool trackQuery=cmd==27 && args.empty();
        const bool dumpQuery=cmd==29 && args.size()==1 && args[0]<6;
        const bool fm6Query=cmd==68 && args.size()==2 && args[0]==0 && args[1]<6;
        if(!trackQuery && !dumpQuery && !fm6Query && cmd!=1 && cmd!=65 && cmd!=66) throw std::runtime_error("hardware command forbidden");
        Bytes frame{0xf0,0x7d,0x46,0x4c,uint8_t(cmd)};
        frame.insert(frame.end(),args.begin(),args.end()); frame.push_back(0xf7);
        return link.ask<Bytes>(frame,[cmd,args](const Bytes& f)->std::optional<Bytes>{
            if(f.size()<6 || f[0]!=0xf0 || f[1]!=0x7d || f[2]!=0x46 || f[3]!=0x4c || f[4]!=cmd || f.back()!=0xf7) return std::nullopt;
            Bytes b(f.begin()+5,f.end()-1);
            if(cmd==68 && (b.size()<3 || b[0]!=0 || b[1]!=args[1])) return std::nullopt;
            if(cmd==29 && (b.empty() || b[0]!=args[0])) return std::nullopt;
            // Reject stale GET replies; let the parser report device errors.
            if(cmd==66 && b.size()>=2 && b[1]==0) {
                if(b.size()<9 || args.size()!=8 || b[0]!=args[0] ||
                   !std::equal(args.begin()+1,args.end(),b.begin()+2)) return std::nullopt;
            }
            return b;
        },timeout,1);
    };
}
inline Identity verifySkiff(const Ask& ask) {
    auto info=identify([&](int cmd,const Bytes& args,int timeout) {
        auto reply=ask(cmd,args,timeout);
        if(reply){
            auto has=[&](uint8_t code){
                for(size_t i=0;i+2<reply->size();++i)
                    if((*reply)[i]==code && (*reply)[i+1]==1 && ((*reply)[i+2]&1)) return true;
                return false;
            };
            if(!has(0x42) || !has(0x57)) throw std::runtime_error("Missing SKIFF backup or transport capability.");
        }
        return reply;
    });
    if(info.version.find("FELUCCA ")!=0 && info.version.find("SKIFF ")!=0)
        throw std::runtime_error("Unexpected firmware.");
    return info;
}

inline Bytes readTrackSound(const Ask& ask,uint8_t k) {
    auto sound=ask(29,{k},350);
    if(!sound || sound->size()!=299 || (*sound)[0]!=k)
        throw std::runtime_error("Expected a SKIFF 2.8 sound dump.");
    if((*sound)[1]==12){
        auto patch=ask(68,{0,k},350);
        if(!patch || patch->size()!=131 || (*patch)[2]!=0)
            throw std::runtime_error("FM6 patch unavailable.");
        sound->insert(sound->end(),patch->begin()+3,patch->end());
    }
    return *sound;
}
// ED_TRACK without a payload is read-only. Supplying even one byte would
// select a track on the device. Retry the next poll if the user moved on.
inline Bytes readSelectedSound(const Ask& ask) {
    auto tracks=ask(27,{},350);
    if(!tracks || tracks->size()!=38 || (*tracks)[1]!=6 || (*tracks)[0]>=6)
        throw std::runtime_error("FM-1 track query failed.");
    auto k=(*tracks)[0];
    auto sound=readTrackSound(ask,k);
    if(sound[1]!=(*tracks)[2+6*k] || sound[2]!=(*tracks)[3+6*k]) return {};
    return sound;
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
