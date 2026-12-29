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

    SkiffUsb() {
        for (auto* b : {&connect, &test, &capture, &cancel}) addAndMakeVisible(*b);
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
            inputs = Fm1Link::inputs();
            outputs = Fm1Link::outputs();
            populate(input, inputs);
            populate(output, outputs);
            resetTest();
            connect.setButtonText("Refresh ports");
        };
        input.onChange = output.onChange = [this] { resetTest(); };
        test.onClick = [this] { start(false); };
        capture.onClick = [this] { start(true); };
        cancel.onClick = [this] { abort(); };
        updateControls();
    }

    ~SkiffUsb() override {
        stopTimer();
        cancelled = true;
        if (worker.joinable()) worker.join();
    }

    void abort() {
        if (!worker.joinable()) return;
        cancelled = true;
        cancel.setEnabled(false);
        setStatus("Cancelling after the current MIDI request...");
    }

    void resized() override {
        auto r = getLocalBounds();
        auto row = r.removeFromTop(36);
        connect.setBounds(row.removeFromLeft(135).reduced(3));
        test.setBounds(row.removeFromRight(150).reduced(3));
        input.setBounds(row.removeFromLeft(row.getWidth()/2).reduced(3));
        output.setBounds(row.reduced(3));
        status.setBounds(r.removeFromTop(30));
        warning.setBounds(r.removeFromTop(46));
        row = r.removeFromTop(38);
        capture.setBounds(row.removeFromLeft(220).reduced(3));
        cancel.setBounds(row.removeFromRight(100).reduced(3));
        bar.setBounds(row.reduced(8, 8));
    }

private:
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

    void resetTest() {
        verified.clear();
        displayProgress = 0;
        setStatus(inputs.isEmpty() || outputs.isEmpty()
                    ? "Missing MIDI ports. Check USB, then refresh."
                    : "Choose the two FM-1 ports and test the connection before importing.");
        updateControls();
    }

    void updateControls() {
        const bool busy = worker.joinable();
        connect.setEnabled(!busy);
        input.setEnabled(!busy);
        output.setEnabled(!busy);
        test.setEnabled(!busy && input.getSelectedId() && output.getSelectedId());
        capture.setEnabled(test.isEnabled() && verified.isNotEmpty());
        cancel.setEnabled(busy);
        if (busyChanged) busyChanged(busy);
    }

    void start(bool importing) {
        if (worker.joinable() || !test.isEnabled() || (importing && verified.isEmpty())) return;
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
                        // Pinned firmware/src/editor.c exposes bounded backup
                        // (B v1) and SKIFF project commands (W v1) in INFO.
                        // Reject other six-track devices before sending LIST.
                        if (cmd == 1 && reply) {
                            auto hasCapability = [&](uint8_t code) {
                                for (size_t i = 0; i + 2 < reply->size(); ++i)
                                    if ((*reply)[i] == code && (*reply)[i+1] == 1 && ((*reply)[i+2] & 1))
                                        return true;
                                return false;
                            };
                            if (!hasCapability(0x42) || !hasCapability(0x57))
                                throw std::runtime_error("Device did not advertise SKIFF backup and transport.");
                        }
                        return reply;
                    };
                    // SKIFF 2.8 identifies itself as FELUCCA v2.8. The six-track
                    // INFO response is a candidate; LIST confirms the object map.
                    version = juce::String(skiff::identify(ask).version);
                    if (!version.startsWith("FELUCCA ") && !version.startsWithIgnoreCase("SKIFF "))
                        throw std::runtime_error("Unexpected firmware. Select the FM-1 running SKIFF.");
                    if (importing) {
                        if (version != expected) throw std::runtime_error("Firmware changed. Test the connection again.");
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
            startTimerHz(20);
        } catch (const std::exception& e) {
            setStatus("Cannot start MIDI worker: " + juce::String(e.what()));
        }
        updateControls();
    }

    void timerCallback() override {
        displayProgress = progress.load();
        if (!done) return;
        stopTimer();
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
