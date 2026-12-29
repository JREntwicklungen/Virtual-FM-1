// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "SkiffMidiExport.h"
#include <thread>
#include <mutex>

#include "SkiffWav.h"

class SkiffOptions final : public juce::Component, private juce::Timer {
    FM1Processor& proc;
    juce::ComboBox mode, output, bars, rate, bits, tail;
    juce::TextButton midi{"Export Song to DAW..."}, wav{"Export WAV stems..."};
    juce::Label message, info, routing;
    std::unique_ptr<juce::FileChooser> chooser;
    std::thread worker;
    std::mutex guard;
    juce::String result;
    void timerCallback() override {
        mode.setSelectedId(proc.skiffDaw ? 2 : 1,juce::dontSendNotification);
        output.setSelectedId(proc.skiffSplit ? 2 : 1,juce::dontSendNotification);
        bool ready=proc.getBusCount(false)==8;
        for(int i=1;ready && i<8;++i) ready=proc.getChannelCountOfBus(false,i)==2;
        routing.setText(!proc.skiffSplit ? "Original processed master on 1-2. Stem outputs silent." :
            ready ? "Master muted. Tracks 1-6 on 3-14, wet FX on 15-16. Add seven stereo auxes in Logic." :
            "Stereo fallback. Select the 8 x stereo instrument for separate tracks.",juce::dontSendNotification);
        juce::String text;
        {std::lock_guard<std::mutex> l(guard); text.swapWith(result);}
        if(text.isNotEmpty()){
            worker.join();
            message.setText(text,juce::dontSendNotification);
            midi.setEnabled(true); wav.setEnabled(true);
        }
    }
    void choose(bool audio){
        using F=juce::FileBrowserComponent;
        chooser=std::make_unique<juce::FileChooser>(audio?"Choose parent folder for a new SKIFF stem folder":"Save six MIDI tracks",
            juce::File{},audio?"*":"*.mid");
        chooser->launchAsync(audio ? (F::openMode|F::canSelectDirectories) :
            (F::saveMode|F::canSelectFiles|F::warnAboutOverwriting),
            [safe=juce::Component::SafePointer<SkiffOptions>(this),audio](const juce::FileChooser& fc){
                auto file=fc.getResult();
                if(!safe || file==juce::File{}) return;
                if(audio) file=file.getNonexistentChildFile("SKIFF stems","",true);
                else if(file.getFileExtension().isEmpty()) file=file.withFileExtension("mid").getNonexistentSibling();
                safe->startExport(audio,file);
            });
    }
    void startExport(bool audio,juce::File file){
        auto engine=proc.currentSkiff();
        if(!engine || worker.joinable()) return;
        midi.setEnabled(false); wav.setEnabled(false);
        message.setText("Rendering an isolated project copy...",juce::dontSendNotification);
        worker=std::thread([this,engine,audio,file,n=unsigned(bars.getSelectedId()),hz=rate.getSelectedId(),
                            depth=bits.getSelectedId(),seconds=unsigned(tail.getSelectedId()-1)]{
            juce::String text;
            try {
                auto flash=engine->flash();
                if(audio) exportSkiffWav(flash,file,n,hz,depth,seconds);
                else {
                    auto data=skiff::exportSongMidi(flash,n);
                    if(!file.replaceWithData(data.data(),data.size())) throw std::runtime_error("MIDI write failed");
                }
                text="Saved " + file.getFullPathName();
            } catch(const std::exception& e){text="Export failed: "+juce::String(e.what());}
            std::lock_guard<std::mutex> l(guard); result=text;
        });
    }
public:
    explicit SkiffOptions(FM1Processor& p):proc(p){
        for(auto* c:{&mode,&output,&bars,&rate,&bits,&tail}) addAndMakeVisible(*c);
        for(auto* c:{&message,&info,&routing}) addAndMakeVisible(*c);
        addAndMakeVisible(midi);addAndMakeVisible(wav);
        mode.addItem("Internal Sequencer",1);mode.addItem("DAW MIDI  /  Ch 1-6",2);
        output.addItem("Stereo Master",1);output.addItem("Separate Tracks + FX",2);
        for(int i:{1,4,8,16,32,64,128,256,512,1024}) bars.addItem(juce::String(i)+" bars",i);
        for(int i:{44100,48000,88200,96000}) rate.addItem(juce::String(i)+" Hz",i);
        for(int i:{16,24,32}) bits.addItem(juce::String(i)+" bit",i);
        for(int i:{0,2,5,10,30}) tail.addItem("Tail "+juce::String(i)+" s",i+1);
        bars.setSelectedId(64);rate.setSelectedId(44100);bits.setSelectedId(32);tail.setSelectedId(3);
        auto changed=[this]{
            proc.skiffDaw=mode.getSelectedId()==2; proc.skiffSplit=output.getSelectedId()==2;
            proc.updateHostDisplay(juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged(true));
        };
        mode.onChange=output.onChange=changed;
        midi.onClick=[this]{choose(false);};wav.onClick=[this]{choose(true);};
        info.setText("Song export  /  4/4 bar limit. Keep the SKIFF project for sounds, locks and automation.",juce::dontSendNotification);
        timerCallback();startTimerHz(4);
    }
    ~SkiffOptions() override {stopTimer(); if(worker.joinable())worker.join();}
    void resized() override {
        auto area=getLocalBounds().reduced(6);
        auto row=area.removeFromTop(38);
        mode.setBounds(row.removeFromLeft(230).reduced(3));
        output.setBounds(row.removeFromLeft(230).reduced(3));
        routing.setBounds(area.removeFromTop(34));
        info.setBounds(area.removeFromTop(34));
        row=area.removeFromTop(40);
        bars.setBounds(row.removeFromLeft(145).reduced(3));
        midi.setBounds(row.removeFromLeft(205).reduced(3));
        row=area.removeFromTop(40);
        for(auto* c:{&rate,&bits,&tail}) c->setBounds(row.removeFromLeft(145).reduced(3));
        wav.setBounds(row.removeFromLeft(205).reduced(3));
        message.setBounds(area.removeFromTop(46));
    }
};
