// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "SkiffEngine.h"
#include "RateConverter.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <array>
#include <filesystem>

extern "C" uint32_t skf_wav_begin();

// Worker thread only. Render the six dry tracks, wet return and processed
// master together. The master includes nonlinear processing and is an
// alternative mix, never added to the seven stems.
inline void exportSkiffWav(const skiff::Bytes& flash, juce::File directory, unsigned bars,
                           int rate, int bits, unsigned tailSeconds) {
    if (flash.empty() || !bars || bars > 4096 || tailSeconds > 60 ||
        (rate != 44100 && rate != 48000 && rate != 88200 && rate != 96000) ||
        (bits != 16 && bits != 24 && bits != 32))
        throw std::runtime_error("Invalid SKIFF WAV export settings or missing project.");

    skiff::Engine offline(flash); // Binds this thread to a private, freshly booted core.
    const auto bpm = skf_wav_begin();
    if (!bpm) throw std::runtime_error("Cannot start SKIFF song.");
    const auto limit = std::llround(240.0 * bars * rate / bpm);
    const auto tail = static_cast<int64_t>(tailSeconds) * rate;
    const bool convert = rate != 44100;
    constexpr int block = 128;
    std::array<RateConverter, 16> converters;
    if (convert)
        for (auto& converter : converters) converter.prepare(44100, rate, block);
    const int latency = convert ? int(std::llround(converters.front().latencyOut())) : 0;
    int skip = latency;
    juce::AudioBuffer<float> native(16, block + 2), converted(16, block);
    float* channels[16];
    for (int c = 0; c < 16; ++c) channels[c] = native.getWritePointer(c);
    juce::WavAudioFormat wav;
    using Options = juce::AudioFormatWriterOptions;
    const auto options = Options{}.withSampleRate(rate).withBitsPerSample(bits).withNumChannels(2)
        .withSampleFormat(bits == 32 ? Options::SampleFormat::floatingPoint : Options::SampleFormat::integral);
    std::error_code ec;
    if (!std::filesystem::create_directory(directory.getFullPathName().toStdString(), ec))
        throw std::runtime_error("Choose a new, writable folder. Existing folders are never overwritten.");

    std::array<std::unique_ptr<juce::AudioFormatWriter>, 8> writers;
    std::array<juce::File, 8> files;
    try {
        for (size_t i = 0; i < files.size(); ++i) {
            const juce::String name = i < 6 ? "Track " + juce::String(int(i + 1))
                                           : juce::String(i == 6 ? "FX Return" : "Master");
            files[i] = directory.getChildFile(name + ".wav");
            std::unique_ptr<juce::OutputStream> stream = files[i].createOutputStream();
            if (!stream || !(writers[i] = wav.createWriterFor(stream, options)))
                throw std::runtime_error("Cannot create SKIFF WAV files.");
        }

        int64_t written = 0, end = limit;
        bool stopped = false;
        while (written < end) {
            const int count = int(std::min<int64_t>(block, end - written + skip));
            const int need = convert ? converters.front().inputNeeded(count) : count;
            offline.renderStems(channels[14], channels[15], channels, unsigned(need));
            if (convert)
                for (int c = 0; c < 16; ++c)
                    converters[size_t(c)].process(channels[c], need, converted.getWritePointer(c), count);
            auto& audio = convert ? converted : native;
            const int first = std::min(skip, count);
            skip -= first;
            for (size_t i = 0; i < writers.size(); ++i) {
                juce::AudioBuffer<float> pair(audio.getArrayOfWritePointers() + 2*i, 2, count);
                if (!writers[i]->writeFromAudioSampleBuffer(pair, first, count - first))
                    throw std::runtime_error("WAV write failed. Check free disk space.");
            }
            written += count - first;
            if (!stopped && (written == limit || !skf_playing())) {
                if (written == limit) offline.stop();
                stopped = true;
                // Flush delayed samples after natural song end, up to the bar limit.
                end = std::min<int64_t>(limit, written + latency) + tail;
            }
        }
        for (size_t i = 0; i < writers.size(); ++i) {
            if (!writers[i]->flush()) throw std::runtime_error("Cannot finalize WAV header.");
            writers[i].reset();
            auto input = files[i].createInputStream();
            if (!input) throw std::runtime_error("Cannot reopen WAV for verification.");
            auto reader = std::unique_ptr<juce::AudioFormatReader>(wav.createReaderFor(input.release(), true));
            if (!reader || reader->lengthInSamples != written || reader->numChannels != 2 ||
                reader->bitsPerSample != unsigned(bits) || std::llround(reader->sampleRate) != rate ||
                files[i].getSize() < written * 2 * (bits / 8))
                throw std::runtime_error("Incomplete SKIFF WAV file.");
        }
    } catch (...) {
        for (auto& writer : writers) writer.reset();
        for (const auto& file : files) if (file != juce::File{}) file.deleteFile();
        directory.deleteFile(); // Only removes an empty directory.
        throw;
    }
}
