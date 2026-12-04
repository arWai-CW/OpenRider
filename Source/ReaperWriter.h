#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

class ReaperWriter
{
public:
    ReaperWriter();
    ~ReaperWriter();

    void setHost(Steinberg::FUnknown*);
    void refresh();
    bool available() const noexcept;
    bool armed() const noexcept;
    bool captured() const;
    bool start(bool trim);
    void stop();
    void enqueue(double time, float gainDb) noexcept;
    void flush();
    juce::String status() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
