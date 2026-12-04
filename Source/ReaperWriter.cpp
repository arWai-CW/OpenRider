#include "ReaperWriter.h"

#include <pluginterfaces/base/funknown.h>
#include <pluginterfaces/base/ftypes.h>

namespace Steinberg
{
#include <reaper_vst3_interfaces.h>
}

class ReaProject;
class MediaTrack;
class TrackEnvelope;

struct ReaperWriter::Impl
{
    template<typename T>
    T getApi(const char* name) const
    {
        return reinterpret_cast<T>(host->getReaperApi(name));
    }

    void resolve()
    {
        if (host == nullptr || project != nullptr)
            return;

        project = static_cast<ReaProject*>(host->getReaperParent(3));
        track = static_cast<MediaTrack*>(host->getReaperParent(1));
        if (project == nullptr || track == nullptr || host->getReaperParent(2) != nullptr)
        {
            project = nullptr;
            return;
        }

        byChunk = getApi<decltype(byChunk)>("GetTrackEnvelopeByChunkName");
        byName = getApi<decltype(byName)>("GetTrackEnvelopeByName");
        validate = getApi<decltype(validate)>("ValidatePtr2");
        playState = getApi<decltype(playState)>("GetPlayStateEx");
        numPoints = getApi<decltype(numPoints)>("CountEnvelopePoints");
        numItems = getApi<decltype(numItems)>("CountAutomationItems");
        getPoint = getApi<decltype(getPoint)>("GetEnvelopePoint");
        scaleMode = getApi<decltype(scaleMode)>("GetEnvelopeScalingMode");
        toScaled = getApi<decltype(toScaled)>("ScaleToEnvelopeMode");
        insert = getApi<decltype(insert)>("InsertEnvelopePoint");
        sort = getApi<decltype(sort)>("Envelope_SortPoints");
        arrange = getApi<decltype(arrange)>("UpdateArrange");
        undo = getApi<decltype(undo)>("Undo_OnStateChangeEx2");
        ready.store(byName && validate && playState && numPoints && numItems && getPoint &&
                    scaleMode && toScaled && insert && sort && arrange && undo);
    }

    bool stillValid() const
    {
        return ready.load() && envelope && validate(project, track, "MediaTrack*") &&
               validate(project, envelope, "TrackEnvelope*");
    }

    bool addPoint(double time, double gain)
    {
        bool noSort = true;
        return insert(envelope, time, toScaled(scaling, gain), 0, 0.0, false, &noSort);
    }

    bool isBlank(TrackEnvelope* env, int mode) const
    {
        if (numItems(env) != 0)
            return false;
        const auto count = numPoints(env);
        if (count == 0)
            return true;
        double time = 0.0, value = 0.0, tension = 0.0;
        int shape = 0;
        bool selected = false;
        return count == 1 && getPoint(env, 0, &time, &value, &shape, &tension, &selected) &&
               std::abs(time) <= 0.000001 && std::abs(value - toScaled(mode, 1.0)) <= 0.000001;
    }

    void finish(const juce::String& reason)
    {
        activeGeneration.store(0);
        if (wrote && stillValid())
        {
            const auto endTime = std::max(lastTime, previousSampleTime);
            if (endTime > lastTime)
                addPoint(endTime, juce::Decibels::decibelsToGain(static_cast<double>(lastGain)));
            addPoint(endTime + 0.01, 1.0);
            sort(envelope);
            arrange();
            undo(project, "OpenRider: write track volume envelope", 1, -1);
        }
        sawPlayback = false;
        envelope = nullptr;
        message = reason;
    }

    struct Point { double time; float gainDb; unsigned generation; };
    static constexpr int capacity = 512;
    juce::AbstractFifo fifo { capacity };
    std::array<Point, capacity> points {};
    std::atomic<unsigned> activeGeneration { 0 };
    std::atomic<bool> ready { false };
    unsigned generation = 0;
    juce::CriticalSection connection;
    Steinberg::IReaperHostApplication* host = nullptr;
    ReaProject* project = nullptr;
    MediaTrack* track = nullptr;
    TrackEnvelope* envelope = nullptr;
    juce::String message { "Enable a blank track envelope, then arm a pass." };
    int scaling = 0;
    double lastTime = 0.0, previousSampleTime = 0.0;
    float lastGain = 0.0f;
    bool wrote = false, sawPlayback = false;

    TrackEnvelope* (*byChunk)(MediaTrack*, const char*) = nullptr;
    TrackEnvelope* (*byName)(MediaTrack*, const char*) = nullptr;
    bool (*validate)(ReaProject*, void*, const char*) = nullptr;
    int (*playState)(ReaProject*) = nullptr;
    int (*numPoints)(TrackEnvelope*) = nullptr;
    int (*numItems)(TrackEnvelope*) = nullptr;
    bool (*getPoint)(TrackEnvelope*, int, double*, double*, int*, double*, bool*) = nullptr;
    int (*scaleMode)(TrackEnvelope*) = nullptr;
    double (*toScaled)(int, double) = nullptr;
    bool (*insert)(TrackEnvelope*, double, double, int, double, bool, bool*) = nullptr;
    bool (*sort)(TrackEnvelope*) = nullptr;
    void (*arrange)() = nullptr;
    void (*undo)(ReaProject*, const char*, int, int) = nullptr;
};

ReaperWriter::ReaperWriter() : impl(std::make_unique<Impl>()) {}

ReaperWriter::~ReaperWriter()
{
    if (const auto* messages = juce::MessageManager::getInstanceWithoutCreating();
        armed() && messages != nullptr && messages->isThisTheMessageThread())
    {
        flush();
        stop();
    }

    if (impl->host != nullptr)
        impl->host->release();
}

void ReaperWriter::setHost(Steinberg::FUnknown* context)
{
    const juce::ScopedLock lock(impl->connection);
    void* result = nullptr;
    if (context != nullptr)
        context->queryInterface(Steinberg::IReaperHostApplication_iid, &result);
    auto* next = static_cast<Steinberg::IReaperHostApplication*>(result);
    if (next != impl->host)
    {
        impl->activeGeneration.store(0);
        impl->ready.store(false);
        impl->envelope = nullptr;
        impl->wrote = impl->sawPlayback = false;
        impl->project = nullptr;
        if (impl->host != nullptr)
            impl->host->release();
        impl->host = next;
    }
    else if (next != nullptr)
    {
        next->release();
    }
}

void ReaperWriter::refresh()
{
    const juce::ScopedLock lock(impl->connection);
    impl->resolve();
}

bool ReaperWriter::available() const noexcept { return impl->ready.load(); }
bool ReaperWriter::armed() const noexcept { return impl->activeGeneration.load() != 0; }

bool ReaperWriter::captured() const
{
    const juce::ScopedLock lock(impl->connection);
    return impl->wrote;
}

bool ReaperWriter::start(bool trim)
{
    const juce::ScopedLock lock(impl->connection);
    auto& s = *impl;
    if (!available() || armed() || !s.validate(s.project, s.track, "MediaTrack*"))
        return false;

    if ((s.playState(s.project) & 1) != 0)
    {
        s.message = "Stop playback before arming a new pass.";
        return false;
    }

    auto* env = s.byChunk ? s.byChunk(s.track, trim ? "<VOLENV3" : "<VOLENV2") : nullptr;
    if (!env)
        env = s.byName(s.track, trim ? "Trim Volume" : "Volume");
    if (!env)
    {
        s.message = trim ? "Enable Trim Volume in the track envelopes first."
                         : "Enable Volume in the track envelopes first.";
        return false;
    }

    const auto scaling = s.scaleMode(env);
    if (!s.isBlank(env, scaling))
    {
        s.message = "Use a blank envelope. Existing automation was left intact.";
        return false;
    }

    s.envelope = env;
    s.scaling = scaling;
    s.wrote = s.sawPlayback = false;
    s.previousSampleTime = -1.0;
    if (++s.generation == 0)
        ++s.generation;
    s.activeGeneration.store(s.generation);
    s.message = "Armed. Press Play in REAPER.";
    return true;
}

void ReaperWriter::stop()
{
    const juce::ScopedLock lock(impl->connection);
    if (armed())
        impl->finish(impl->wrote ? "Pass saved to the track envelope." : "Pass cancelled.");
}

void ReaperWriter::enqueue(double time, float gainDb) noexcept
{
    const auto generation = impl->activeGeneration.load();
    if (generation == 0)
        return;

    const auto scope = impl->fifo.write(1);
    if (scope.blockSize1 != 0)
        impl->points[static_cast<std::size_t>(scope.startIndex1)] = { time, gainDb, generation };
}

void ReaperWriter::flush()
{
    const juce::ScopedLock lock(impl->connection);
    auto& s = *impl;
    const auto scope = s.fifo.read(s.fifo.getNumReady());
    if (!armed())
        return;
    if (!s.stillValid())
    {
        s.finish("The track or envelope was removed. Pass stopped.");
        return;
    }

    const auto playing = (s.playState(s.project) & 1) != 0;
    s.sawPlayback = s.sawPlayback || playing;
    bool dirty = false;
    scope.forEach([&](int index)
    {
        const auto& point = s.points[static_cast<std::size_t>(index)];
        if (!armed() || point.generation != s.generation || !std::isfinite(point.time) ||
            !std::isfinite(point.gainDb) || point.time <= 0.0)
            return;
        if (point.time < s.previousSampleTime - 0.001)
        {
            s.finish("Transport jumped back. Pass saved before the jump.");
            return;
        }
        s.previousSampleTime = point.time;
        const auto elapsed = point.time - s.lastTime;
        if (s.wrote && (elapsed < 0.05 || (elapsed < 0.5 && std::abs(point.gainDb - s.lastGain) < 0.15f)))
            return;
        if (!s.wrote)
        {
            s.scaling = s.scaleMode(s.envelope);
            if (!s.isBlank(s.envelope, s.scaling))
            {
                s.finish("Envelope changed after arming. Existing automation was left intact.");
                return;
            }
            if (point.time > 0.02)
                dirty = s.addPoint(point.time - 0.01, 1.0) || dirty;
        }
        if (!s.addPoint(point.time, juce::Decibels::decibelsToGain(static_cast<double>(point.gainDb))))
        {
            s.finish("REAPER rejected an envelope point. Pass stopped.");
            return;
        }
        s.wrote = dirty = true;
        s.sawPlayback = true;
        s.lastTime = point.time;
        s.lastGain = point.gainDb;
        s.message = "Writing... stop playback to save.";
    });
    if (dirty && s.stillValid())
    {
        s.sort(s.envelope);
        s.arrange();
    }
    if (!playing && armed() && s.sawPlayback)
        s.finish(s.wrote ? "Pass saved to the track envelope." : "No audio was captured.");
}

juce::String ReaperWriter::status() const
{
    const juce::ScopedLock lock(impl->connection);
    return impl->message;
}
