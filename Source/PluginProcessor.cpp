#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
std::unique_ptr<juce::AudioParameterFloat> scalar(const char* id, const char* name, float low, float high,
                                                   float step, float initial, const char* unit, float skew = 1.0f)
{
    return std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> { low, high, step, skew }, initial,
        juce::AudioParameterFloatAttributes().withLabel(unit));
}
}

OpenRiderProcessor::State::ParameterLayout OpenRiderProcessor::makeParameters()
{
    State::ParameterLayout layout;
    layout.add(scalar("target", "Absolute Target", -60.0f, -6.0f, 0.1f, -24.0f, "LUFS"),
               scalar("offset", "Backing Offset", -24.0f, 24.0f, 0.1f, 0.0f, "dB"),
               scalar("range", "Range", 0.0f, openrider::maxRange, 0.1f, 8.0f, "dB"),
               scalar("attack", "Attack", 10.0f, 1000.0f, 1.0f, 90.0f, "ms", 0.45f),
               scalar("release", "Release", 20.0f, 2000.0f, 1.0f, 360.0f, "ms", 0.5f),
               scalar("lookahead", "Lookahead", 0.0f, openrider::maxLookaheadMs, 1.0f, 15.0f, "ms"),
               scalar("gate", "Vocal Gate", -80.0f, -12.0f, 0.1f, -48.0f, "LUFS"),
               scalar("trim", "Output Trim", -18.0f, 18.0f, 0.1f, 0.0f, "dB"),
               scalar("riderGain", "Rider Gain", -openrider::maxRange, openrider::maxRange, 0.01f, 0.0f, "dB"),
               std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { "mode", 1 }, "Target Mode",
                   juce::StringArray { "Absolute", "Follow backing" }, 0),
               std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { "automation", 1 }, "Automation Mode",
                   juce::StringArray { "Off", "Read", "Write" }, off,
                   juce::AudioParameterChoiceAttributes().withAutomatable(false)),
               std::make_unique<juce::AudioParameterBool>(juce::ParameterID { "native", 1 }, "Use REAPER Envelope", false,
                   juce::AudioParameterBoolAttributes().withAutomatable(false)),
               std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { "envelope", 1 }, "REAPER Envelope",
                   juce::StringArray { "Trim Volume", "Volume" }, 0,
                   juce::AudioParameterChoiceAttributes().withAutomatable(false)));
    return layout;
}

OpenRiderProcessor::OpenRiderProcessor()
    : AudioProcessor(BusesProperties().withInput("Vocal", juce::AudioChannelSet::stereo(), true)
                                      .withOutput("Output", juce::AudioChannelSet::stereo(), true)
                                      .withInput("Backing", juce::AudioChannelSet::stereo(), false)),
      state(*this, nullptr, "OpenRider", makeParameters()),
      params { *state.getRawParameterValue("target"), *state.getRawParameterValue("offset"),
               *state.getRawParameterValue("range"), *state.getRawParameterValue("attack"),
               *state.getRawParameterValue("release"), *state.getRawParameterValue("lookahead"),
               *state.getRawParameterValue("gate"), *state.getRawParameterValue("mode"),
               *state.getRawParameterValue("trim"), *state.getRawParameterValue("automation"),
               *state.getRawParameterValue("riderGain"), *state.getRawParameterValue("native"),
               *state.getRawParameterValue("envelope") },
      riderGain(*state.getParameter("riderGain"))
{
    startTimerHz(30);
}

OpenRiderProcessor::~OpenRiderProcessor()
{
    stopTimer();
    finishGesture();
}

void OpenRiderProcessor::prepareToPlay(double sampleRate, int)
{
    rate.store(sampleRate, std::memory_order_relaxed);
    rider.prepare(sampleRate);
    delayLine.prepare(sampleRate, std::max(2, getTotalNumOutputChannels()));
    wasNative = usesNativeGain();
    previousGain = 1.0f;
    setLatencySamples(desiredLatencySamples());
}

void OpenRiderProcessor::releaseResources()
{
    automationPlaying.store(false);
}

bool OpenRiderProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto input = layouts.getMainInputChannelSet();
    const auto backing = layouts.getChannelSet(true, 1);
    return input == layouts.getMainOutputChannelSet() &&
           (input == juce::AudioChannelSet::mono() || input == juce::AudioChannelSet::stereo()) &&
           (backing.isDisabled() || backing == juce::AudioChannelSet::mono() || backing == juce::AudioChannelSet::stereo());
}

void OpenRiderProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const auto vocal = getBusBuffer(buffer, true, 0);
    const auto backing = getBusBuffer(buffer, true, 1);
    const auto samples = buffer.getNumSamples();
    if (samples == 0)
        return;

    rider.measure(vocal.getArrayOfReadPointers(), vocal.getNumChannels(),
                  backing.getArrayOfReadPointers(), backing.getNumChannels(), samples);
    const openrider::Settings settings { params.target.load(), params.offset.load(), params.range.load(),
                                       params.gate.load(), params.attack.load(), params.release.load(),
                                       params.mode.load() > 0.5f };
    const auto native = usesNativeGain();
    const auto lookaheadMs = params.lookahead.load();
    const auto currentRate = rate.load(std::memory_order_relaxed);
    const auto automation = static_cast<int>(params.automation.load());
    const auto rideDb = !native && automation == read ? params.gain.load() : rider.ride(settings, samples);

    const auto* transport = getPlayHead();
    const auto position = transport != nullptr ? transport->getPosition() : juce::Optional<juce::AudioPlayHead::PositionInfo>();
    const auto rolling = position && position->getIsPlaying() && !isNonRealtime();
    if (native && rolling && reaper.armed())
        if (const auto time = position->getTimeInSeconds())
        {
            const auto pointTime = std::max(0.0, *time + samples / currentRate - static_cast<double>(lookaheadMs) * 0.001);
            reaper.enqueue(pointTime, rideDb);
        }

    vocalDb.store(rider.vocalLevel);
    backingDb.store(rider.backingLevel);
    backingSignal.store(rider.hasBacking);
    gainDb.store(rideDb);
    automationPlaying.store(!native && automation == write && rolling);
    audioUpdates.fetch_add(1, std::memory_order_relaxed);

    auto output = getBusBuffer(buffer, false, 0);
    if (native)
    {
        wasNative = true;
        previousGain = 1.0f;
        return;
    }

    if (wasNative)
    {
        delayLine.reset();
        wasNative = false;
    }

    const auto lookaheadSamples = std::clamp(
        static_cast<int>(std::lround(static_cast<double>(lookaheadMs) * currentRate * 0.001)),
        0, delayLine.maxDelay());
    delayLine.process(output.getArrayOfWritePointers(), output.getNumChannels(), samples, lookaheadSamples);

    const auto gain = juce::Decibels::decibelsToGain(rideDb + params.trim.load());
    for (int ch = 0; ch < output.getNumChannels(); ++ch)
        output.applyGainRamp(ch, 0, samples, previousGain, gain);
    previousGain = gain;
}

int OpenRiderProcessor::desiredLatencySamples() const
{
    if (usesNativeGain())
        return 0;
    const auto currentRate = rate.load(std::memory_order_relaxed);
    const auto lookaheadMs = std::clamp(params.lookahead.load(), 0.0f, openrider::maxLookaheadMs);
    return std::max(0, static_cast<int>(std::lround(static_cast<double>(lookaheadMs) * currentRate * 0.001)));
}

bool OpenRiderProcessor::usesNativeGain() const
{
    return reaper.available() && params.native.load() > 0.5f;
}

void OpenRiderProcessor::setIHostApplication(Steinberg::FUnknown* context)
{
    reaper.setHost(context);
}

void OpenRiderProcessor::toggleReaperCapture()
{
    if (reaper.armed())
    {
        reaper.flush();
        reaper.stop();
        restoreNativeAfterEmptyCapture();
    }
    else if (reaper.start(params.envelope.load() < 0.5f))
    {
        nativeEnabledForCapture = !usesNativeGain();
        if (nativeEnabledForCapture)
            setNativeGain(true);
    }
}

void OpenRiderProcessor::setNativeGain(bool enabled)
{
    if ((params.native.load() > 0.5f) == enabled)
        return;
    auto* native = state.getParameter("native");
    native->beginChangeGesture();
    native->setValueNotifyingHost(enabled ? 1.0f : 0.0f);
    native->endChangeGesture();
}

void OpenRiderProcessor::restoreNativeAfterEmptyCapture()
{
    if (nativeEnabledForCapture && !reaper.armed())
    {
        nativeEnabledForCapture = false;
        if (!reaper.captured())
            setNativeGain(false);
    }
}

void OpenRiderProcessor::finishGesture()
{
    if (gestureActive)
    {
        riderGain.endChangeGesture();
        gestureActive = false;
    }
}

void OpenRiderProcessor::timerCallback()
{
    reaper.refresh();
    reaper.flush();
    if (!usesNativeGain())
        reaper.stop();
    restoreNativeAfterEmptyCapture();

    const auto targetLatency = desiredLatencySamples();
    if (getLatencySamples() != targetLatency)
        setLatencySamples(targetLatency);

    const auto update = audioUpdates.load(std::memory_order_relaxed);
    staleTicks = update == lastUpdate ? staleTicks + (staleTicks < 4 ? 1 : 0) : 0;
    lastUpdate = update;
    if (usesNativeGain() || static_cast<int>(params.automation.load()) != write ||
        !automationPlaying.load() || staleTicks >= 4)
    {
        finishGesture();
        return;
    }

    const auto current = gainDb.load();
    if (!gestureActive)
    {
        riderGain.beginChangeGesture();
        gestureActive = true;
    }
    else if (std::abs(current - lastNotified) < 0.05f)
    {
        return;
    }
    lastNotified = current;
    riderGain.setValueNotifyingHost(riderGain.convertTo0to1(current));
}

juce::AudioProcessorEditor* OpenRiderProcessor::createEditor()
{
    return new OpenRiderEditor(*this);
}

void OpenRiderProcessor::getStateInformation(juce::MemoryBlock& data)
{
    if (const auto xml = state.copyState().createXml())
        copyXmlToBinary(*xml, data);
}

void OpenRiderProcessor::setStateInformation(const void* data, int size)
{
    if (const auto xml = getXmlFromBinary(data, size); xml && xml->hasTagName(state.state.getType()))
        state.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new OpenRiderProcessor();
}
