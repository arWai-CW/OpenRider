#pragma once

#include "Core/Rider.h"
#include "ReaperWriter.h"

class OpenRiderProcessor final : public juce::AudioProcessor,
                                 public juce::VST3ClientExtensions,
                                 private juce::Timer
{
public:
    using State = juce::AudioProcessorValueTreeState;
    enum Automation { off, read, write };

    OpenRiderProcessor();
    ~OpenRiderProcessor() override;

    const juce::String getName() const override { return "OpenRider"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void prepareToPlay(double, int) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    using AudioProcessor::processBlock;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;
    void setIHostApplication(Steinberg::FUnknown*) override;

    bool hasReaperWriter() const { return reaper.available(); }
    bool isReaperArmed() const { return reaper.armed(); }
    juce::String reaperStatus() const { return reaper.status(); }
    void toggleReaperCapture();
    float vocalMeter() const { return vocalDb.load(); }
    float backingMeter() const { return backingDb.load(); }
    float gainMeter() const { return gainDb.load(); }
    bool hasBackingSignal() const { return backingSignal.load(); }
    bool usesNativeGain() const;

    State state;

private:
    static State::ParameterLayout makeParameters();
    void timerCallback() override;
    void finishGesture();
    void setNativeGain(bool enabled);
    void restoreNativeAfterEmptyCapture();
    int desiredLatencySamples() const;

    struct Parameters
    {
        std::atomic<float>& target;
        std::atomic<float>& offset;
        std::atomic<float>& range;
        std::atomic<float>& attack;
        std::atomic<float>& release;
        std::atomic<float>& lookahead;
        std::atomic<float>& gate;
        std::atomic<float>& mode;
        std::atomic<float>& trim;
        std::atomic<float>& automation;
        std::atomic<float>& gain;
        std::atomic<float>& native;
        std::atomic<float>& envelope;
    } params;
    juce::RangedAudioParameter& riderGain;
    ReaperWriter reaper;
    openrider::Rider rider;
    openrider::DelayLine delayLine;
    std::atomic<float> vocalDb { openrider::silence }, backingDb { openrider::silence }, gainDb { 0.0f };
    std::atomic<bool> backingSignal { false }, automationPlaying { false };
    std::atomic<unsigned> audioUpdates { 0 };
    unsigned lastUpdate = 0;
    int staleTicks = 0;
    float lastNotified = 0.0f;
    bool gestureActive = false;
    bool nativeEnabledForCapture = false;
    bool wasNative = false;
    std::atomic<double> rate { 48000.0 };
    float previousGain = 1.0f;
};
