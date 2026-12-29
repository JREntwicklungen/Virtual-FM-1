// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "SkiffLink.h"
#include "SkiffEngine.h"
#include <atomic>
#include <thread>

// One transaction per request. No open MIDI ports remain after capture.
// Results are consumed on the message thread, only after joining the worker.
class SkiffUsb final : public juce::Component, private juce::Timer {
public:
    std::function<bool(std::shared_ptr<skiff::Engine>)> install;
    std::function<void(bool)> busyChanged;

    explicit SkiffUsb(FM1Processor& processor):proc(processor) {
        addAndMakeVisible(follow);
        addAndMakeVisible(keep);
        keep.setToggleState(proc.skiffFollow.keepFollowing.load(),juce::dontSendNotification);
        keep.onClick=[this]{ proc.skiffFollow.keepFollowing=keep.getToggleState(); };
        follow.onClick=[this]{
            if(proc.skiffFollow.active()){
                proc.skiffFollow.stop();
                setStatus("Follow off. The last sound stays in this instance.");
            }else if(input.getSelectedId() && output.getSelectedId()){
                proc.skiffFollow.start(inputs[input.getSelectedItemIndex()].identifier,
                    outputs[output.getSelectedItemIndex()].identifier,proc.currentSkiff());
                setStatus(proc.skiffFollow.status());
            }
            updateControls();
        };
        for (auto* b : {&connect, &test, &capture, &cancel}) addAndMakeVisible(*b);
        addAndMakeVisible(device);
        addAndMakeVisible(input);
        addAndMakeVisible(output);
        addAndMakeVisible(status);
        addAndMakeVisible(warning);
        addAndMakeVisible(bar);
        input.setTextWhenNothingSelected("Select MIDI input");
        output.setTextWhenNothingSelected("Select MIDI output");
        warning.setText("Import replaces this instance, stops hardware playback and may save pending edits on the FM-1. "
                        "Manual sample slices and mixes may be missing.", juce::dontSendNotification);
        warning.setColour(juce::Label::textColourId, juce::Colour(0xffffcc83));
        setStatus("Connect the FM-1 via USB, then select its input and output.");
        connect.onClick = [this] {
            manual=!manual;
            scan();
        };
        startTimerHz(5);
        input.onChange = output.onChange = [this] { resetTest(); };
        test.onClick = [this] { start(false); };
        capture.onClick = [this] { start(true); };
        cancel.onClick = [this] { abort(); };
        updateControls();
    }

    ~SkiffUsb() override {
        stopTimer();
        proc.skiffFollow.editorClosed();
        cancelled = true;
        if (worker.joinable()) worker.join();
    }

    void abort() {
        if (!worker.joinable()) return;
        cancelled = true;
        cancel.setEnabled(false);
        setStatus("Cancelling after the current MIDI request...");
    }

    void visibilityChanged() override {
        if(!isVisible()) proc.skiffFollow.editorClosed();
        else if(!worker.joinable()) scan();
    }

    void resized() override {
        auto r = getLocalBounds();
        auto row = r.removeFromTop(36);
        connect.setBounds(row.removeFromLeft(135).reduced(3));
        test.setBounds(row.removeFromRight(150).reduced(3));
        device.setBounds(row.reduced(3));
        input.setBounds(row.removeFromLeft(row.getWidth()/2).reduced(3));
        output.setBounds(row.reduced(3));
        status.setBounds(r.removeFromTop(30));
        warning.setBounds(r.removeFromTop(46));
        row = r.removeFromTop(38);
        follow.setBounds(row.removeFromLeft(195).reduced(3));
        keep.setBounds(row.removeFromLeft(265).reduced(3));
        capture.setBounds(row.removeFromLeft(220).reduced(3));
        cancel.setBounds(row.removeFromRight(100).reduced(3));
        bar.setBounds(row.reduced(8, 8));
    }

private:
    FM1Processor& proc;
    juce::ToggleButton keep{"Keep following when closed"};
    juce::TextButton follow{"Follow Hardware"};
    int ticks=0;
    bool following=false, manual=false;
    juce::Label device;
    using Ports = juce::Array<juce::MidiDeviceInfo>;
    Ports inputs, outputs;
    juce::ComboBox input, output;
    juce::TextButton connect{"Connect FM-1"}, test{"Test connection"},
                     capture{"Import Project from FM-1"}, cancel{"Cancel"};
    juce::Label status, warning;
    double displayProgress = 0;
    juce::ProgressBar bar{displayProgress};
    std::thread worker;
    std::atomic<bool> cancelled{false}, done{false};
    std::atomic<double> progress{0};
    juce::String verified, version, error;
    std::shared_ptr<skiff::Engine> staging;

    static void populate(juce::ComboBox& box, const Ports& ports) {
        box.clear(juce::dontSendNotification);
        int i = 0;
        for (const auto& p : ports) box.addItem(p.name + " (" + p.identifier + ")", ++i);
    }

    void setStatus(const juce::String& s) { status.setText(s, juce::dontSendNotification); }

    void scan(){
        inputs=Fm1Link::inputs();
        outputs=Fm1Link::outputs();
        populate(input,inputs);
        populate(output,outputs);
        int a=0,b=0,matches=0;
        for(int i=0;i<inputs.size();++i){
            auto name=inputs[i].name.toLowerCase();
            if(name.contains("update") || (!name.contains("fm-1") && !name.contains("fm1") &&
               !name.contains("felucca") && !name.contains("skiff"))) continue;
            for(int j=0;j<outputs.size();++j) if(outputs[j].name.equalsIgnoreCase(name)){
                ++matches; a=i+1; b=j+1;
            }
        }
        if(matches==1){
            input.setSelectedId(a,juce::dontSendNotification);
            output.setSelectedId(b,juce::dontSendNotification);
        }
        resetTest();
        if(matches==1) setStatus(inputs[a-1].name+" detected. Follow changes or import a project.");
        bool automatic=matches==1 && !manual;
        device.setVisible(automatic);
        if(automatic) device.setText(inputs[a-1].name+"   /   Auto",juce::dontSendNotification);
        input.setVisible(!automatic);
        output.setVisible(!automatic);
        connect.setButtonText(automatic ? "MIDI ports..." : manual ? "Auto detect" : "Choose ports");
    }

    void resetTest() {
        verified.clear();
        displayProgress = 0;
        setStatus(inputs.isEmpty() || outputs.isEmpty()
                    ? "Missing MIDI ports. Check USB, then refresh."
                    : "Select the matching FM-1 input and output.");
        updateControls();
    }

    void updateControls() {
        following=proc.skiffFollow.active();
        const bool busy = worker.joinable() || following;
        keep.setToggleState(proc.skiffFollow.keepFollowing.load(),juce::dontSendNotification);
        keep.setEnabled(!worker.joinable());
        follow.setButtonText(following ? "Stop Following" : "Follow Hardware");
        follow.setEnabled(following || (!busy && input.getSelectedId() && output.getSelectedId()));
        connect.setEnabled(!busy);
        input.setEnabled(!busy);
        output.setEnabled(!busy);
        test.setEnabled(!busy && input.getSelectedId() && output.getSelectedId());
        capture.setEnabled(test.isEnabled());
        cancel.setEnabled(worker.joinable());
        if (busyChanged) busyChanged(worker.joinable());
    }

    void start(bool importing) {
        if (worker.joinable() || !test.isEnabled()) return;
        auto in = inputs[input.getSelectedItemIndex()].identifier;
        auto out = outputs[output.getSelectedItemIndex()].identifier;
        cancelled = false;
        done = false;
        progress = -1;
        error.clear();
        version.clear();
        staging.reset();
        setStatus(importing ? "Checking device and reading the SKIFF backup..." : "Checking firmware and track count...");
        try {
            worker = std::thread([this, in, out, importing, expected = verified] {
                try {
                    Fm1Link link;
                    if (!link.open(in, out)) throw std::runtime_error("Cannot open MIDI ports. Refresh and reselect both ports.");
                    auto ask = [this, send = skiff::midiAsk(link)](int cmd, const skiff::Bytes& args, int timeout) {
                        if (cancelled) throw std::runtime_error("Cancelled");
                        auto reply = send(cmd, args, timeout);
                        return reply;
                    };
                    // SKIFF 2.8 identifies itself as FELUCCA v2.8. The six-track
                    // INFO response is a candidate; LIST confirms the object map.
                    version = juce::String(skiff::verifySkiff(ask).version);
                    if (!version.startsWith("FELUCCA ") && !version.startsWithIgnoreCase("SKIFF "))
                        throw std::runtime_error("Unexpected firmware. Select the FM-1 running SKIFF.");
                    if (importing) {
                        if (expected.isNotEmpty() && version != expected) throw std::runtime_error("Firmware changed. Test the connection again.");
                        auto objects = skiff::pull(ask, [this](size_t n, size_t total) {
                            progress = 0.95 * double(n) / double(total);
                            return !cancelled;
                        });
                        link.close();
                        if (!cancelled) staging = skiff::Engine::fromObjects(objects);
                    }
                } catch (const std::exception& e) { error = e.what(); }
                done = true;
            });

        } catch (const std::exception& e) {
            setStatus("Cannot start MIDI worker: " + juce::String(e.what()));
        }
        updateControls();
    }

    void timerCallback() override {
        if(!worker.joinable()){
            if(!isShowing()) return;
            if(following || proc.skiffFollow.active()){
                setStatus(proc.skiffFollow.status());
                updateControls();
            }else if(++ticks%10==0 && (inputs!=Fm1Link::inputs() || outputs!=Fm1Link::outputs())) scan();
            return;
        }
        displayProgress = progress.load();
        if (!done) return;
        worker.join();
        displayProgress = 0;
        verified.clear();
        if (cancelled) setStatus("Cancelled. The plugin project is unchanged.");
        else if (error.isNotEmpty()) setStatus("FM-1: " + error + "  Check the selected ports and SKIFF firmware.");
        else if (!staging) {
            verified = version;
            setStatus(version + " / six tracks. Import will check the SKIFF backup format.");
        } else if (install && install(std::move(staging))) {
            verified = version;
            displayProgress = 1;
            setStatus("SKIFF project loaded. All 29 objects verified. You can disconnect the FM-1.");
        } else setStatus("Could not activate the project. Check the selected firmware.");
        staging.reset();
        updateControls();
    }
};
