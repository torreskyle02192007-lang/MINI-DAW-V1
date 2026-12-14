#pragma once
#include "Common.h"
#include <vector>
#include <algorithm>
#include <array>
#include <atomic>
#include <utility>

namespace daw
{
/** Non-destructive arrangement/editor state. Advanced clips publish to a fixed-capacity
    lock-free runtime snapshot consumed by the audio callback. */
struct ArrangementClip
{
    int id = 0, track = 0, pattern = -1, sourceSlot = -1;
    double startBeat = 0.0, lengthBeats = 4.0, sourceOffsetBeats = 0.0;
    bool audio = false;
    juce::String name;
    float gain = 1.0f, pitch = 0.0f, stretch = 1.0f, fadeIn = 0.0f, fadeOut = 0.0f;   // fades in beats
    bool loop = true;
    std::array<float, 4> env { 1.0f, 1.0f, 1.0f, 1.0f };                              // clip volume automation
};
struct SongMarker { double beat = 0.0; juce::String name; };
struct ArrangementTrack { juce::String name = "Track"; bool muted = false, solo = false; };

struct MixerBus
{
    juce::String name = "Bus";
    int inputInsert = 1;
    int output = 2;
    float gain = 1.0f;
    bool routingEnabled = false;
    bool sidechainEnabled = false;
    int sidechainSource = -1;
    float sidechainAmount = 0.5f;
    float thresholdDb = -24.0f, ratio = 4.0f, attackMs = 3.0f, releaseMs = 120.0f, kneeDb = 6.0f;
};
struct ChordDefinition { juce::String name; std::vector<int> intervals; };

class AdvancedWorkflowState
{
public:
    std::vector<ArrangementTrack> tracks = std::vector<ArrangementTrack> (8);
    std::vector<ArrangementClip> clips;
    std::vector<SongMarker> markers;
    void checkpoint() { pushUndo(); }
    std::vector<MixerBus> buses;
    int nextClipId = 1;
    int pianoOctaveLow = 0, pianoOctaveHigh = 8;
    int gridDivision = 4; // beats per bar / snap subdivisions: 1,2,4,8,16,32
    juce::String scale = "Chromatic";
    // Lock-free playback snapshot. UI edits publish into this fixed-capacity table;
    // the audio callback never traverses the editor's std::vectors.
    static constexpr int runtimeClipCapacity = 1024;
    struct RuntimeClip
    {
        std::atomic<bool> active { false };
        std::atomic<int> id { 0 }, track { 0 }, pattern { -1 }, sourceSlot { -1 };
        std::atomic<double> startBeat { 0.0 }, lengthBeats { 4.0 }, sourceOffsetBeats { 0.0 };
        std::atomic<bool> audio { false }, loop { true };
        std::atomic<float> gain { 1.0f }, pitch { 0.0f }, stretch { 1.0f }, fadeIn { 0.0f }, fadeOut { 0.0f };
        std::array<std::atomic<float>, 4> env;
    };
    std::array<RuntimeClip, runtimeClipCapacity> runtimeClips;
    std::atomic<int> runtimeClipCount { 0 };
    static constexpr int runtimeTrackCapacity = 1024;
    std::array<std::atomic<bool>, runtimeTrackCapacity> runtimeTrackMuted, runtimeTrackSolo;
    std::atomic<int> runtimeTrackCount { 0 };
    std::atomic<bool> runtimeAnyTrackSolo { false };
    std::array<std::atomic<int>, 64> runtimeBusInput, runtimeBusOutput, runtimeBusSource;
    std::array<std::atomic<float>, 64> runtimeBusAmount, runtimeBusGain;
    std::array<std::atomic<float>, 64> runtimeBusThreshold, runtimeBusRatio, runtimeBusAttack, runtimeBusRelease, runtimeBusKnee;
    std::array<std::atomic<bool>, 64> runtimeBusEnabled, runtimeBusRouteEnabled;
    std::atomic<int> runtimeBusCount { 0 };

    std::vector<ChordDefinition> chords {
        { "Major", {0,4,7} }, { "Minor", {0,3,7} }, { "Diminished", {0,3,6} },
        { "Augmented", {0,4,8} }, { "Sus2", {0,2,7} }, { "Sus4", {0,5,7} },
        { "Major 7", {0,4,7,11} }, { "Minor 7", {0,3,7,10} },
        { "Diminished 7", {0,3,6,9} }
    };

    AdvancedWorkflowState& operator= (AdvancedWorkflowState&& other) noexcept
    {
        if (this == &other) return *this;
        tracks = std::move (other.tracks);
        clips = std::move (other.clips);
        markers = std::move (other.markers);
        buses = std::move (other.buses);
        nextClipId = other.nextClipId;
        pianoOctaveLow = other.pianoOctaveLow; pianoOctaveHigh = other.pianoOctaveHigh;
        gridDivision = other.gridDivision; scale = std::move (other.scale);
        chords = std::move (other.chords);
        undoStack.clear(); redoStack.clear();
        publishRuntime();
        return *this;
    }

    void publishRuntime() noexcept
    {
        const int trackCount = juce::jmin ((int) tracks.size(), runtimeTrackCapacity);
        bool anySolo = false;
        for (int i = 0; i < trackCount; ++i)
        {
            runtimeTrackMuted[(size_t) i].store (tracks[(size_t) i].muted, std::memory_order_relaxed);
            runtimeTrackSolo[(size_t) i].store (tracks[(size_t) i].solo, std::memory_order_relaxed);
            anySolo = anySolo || tracks[(size_t) i].solo;
        }
        runtimeAnyTrackSolo.store (anySolo, std::memory_order_relaxed);
        runtimeTrackCount.store (trackCount, std::memory_order_release);
        const int count = juce::jmin ((int) clips.size(), runtimeClipCapacity);
        for (int i = 0; i < count; ++i)
        {
            const auto& c = clips[(size_t) i]; auto& r = runtimeClips[(size_t) i];
            r.active.store (false, std::memory_order_release);
            r.id.store (c.id); r.track.store (c.track); r.pattern.store (c.pattern);
            r.sourceSlot.store (c.sourceSlot); r.startBeat.store (c.startBeat);
            r.lengthBeats.store (c.lengthBeats); r.sourceOffsetBeats.store (c.sourceOffsetBeats);
            r.audio.store (c.audio);
            r.loop = c.loop; r.gain = c.gain; r.pitch = c.pitch; r.stretch = c.stretch; r.fadeIn = c.fadeIn; r.fadeOut = c.fadeOut;
            for (size_t k = 0; k < 4; ++k) r.env[k] = c.env[k];
            r.active.store (true, std::memory_order_release);
        }
        for (int i = count; i < runtimeClipCount.load(); ++i)
            runtimeClips[(size_t) i].active.store (false, std::memory_order_release);
        runtimeClipCount.store (count, std::memory_order_release);

        const int busCount = juce::jmin ((int) buses.size(), 64);
        for (int i = 0; i < busCount; ++i)
        {
            const auto& b = buses[(size_t) i];
            runtimeBusEnabled[(size_t) i].store (b.sidechainEnabled, std::memory_order_relaxed);
            runtimeBusRouteEnabled[(size_t) i].store (b.routingEnabled, std::memory_order_relaxed);
            runtimeBusInput[(size_t) i].store (juce::jlimit (1, 11, b.inputInsert), std::memory_order_relaxed);
            runtimeBusOutput[(size_t) i].store (juce::jlimit (0, 11, b.output), std::memory_order_relaxed);
            runtimeBusSource[(size_t) i].store (juce::jlimit (1, 11, b.sidechainSource + 1), std::memory_order_relaxed);
            runtimeBusAmount[(size_t) i].store (juce::jlimit (0.0f, 1.0f, b.sidechainAmount), std::memory_order_relaxed);
            runtimeBusGain[(size_t) i].store (juce::jlimit (0.0f, 2.0f, b.gain), std::memory_order_relaxed);
            runtimeBusThreshold[(size_t) i].store (juce::jlimit (-60.0f, 0.0f, b.thresholdDb), std::memory_order_relaxed);
            runtimeBusRatio[(size_t) i].store (juce::jlimit (1.0f, 20.0f, b.ratio), std::memory_order_relaxed);
            runtimeBusAttack[(size_t) i].store (juce::jlimit (0.1f, 100.0f, b.attackMs), std::memory_order_relaxed);
            runtimeBusRelease[(size_t) i].store (juce::jlimit (5.0f, 2000.0f, b.releaseMs), std::memory_order_relaxed);
            runtimeBusKnee[(size_t) i].store (juce::jlimit (0.0f, 24.0f, b.kneeDb), std::memory_order_relaxed);
        }
        runtimeBusCount.store (busCount, std::memory_order_release);
    }

    bool isRuntimeTrackAudible (int track) const noexcept
    {
        const int count = runtimeTrackCount.load (std::memory_order_acquire);
        if (! juce::isPositiveAndBelow (track, count)) return true;
        if (runtimeAnyTrackSolo.load (std::memory_order_relaxed))
            return runtimeTrackSolo[(size_t) track].load (std::memory_order_relaxed);
        return ! runtimeTrackMuted[(size_t) track].load (std::memory_order_relaxed);
    }

    void addTrack (const juce::String& name = {})
    {
        ArrangementTrack t; t.name = name.isEmpty() ? "Track " + juce::String (tracks.size()+1) : name;
        pushUndo(); tracks.push_back (t); publishRuntime();
    }
    int addClip (int track, double startBeat, double lengthBeats, bool audio, int pattern = -1, int sourceSlot = -1)
    {
        pushUndo(); track = juce::jlimit (0, (int) tracks.size()-1, track);
        ArrangementClip c; c.id = nextClipId++; c.track = track; c.startBeat = juce::jmax (0.0,startBeat);
        c.lengthBeats = juce::jmax (0.0625,lengthBeats); c.audio = audio; c.pattern = pattern; c.sourceSlot = sourceSlot;
        c.name = audio ? "Audio clip" : "Pattern clip"; clips.push_back (c); publishRuntime(); return c.id;
    }
    bool splitClip (int id, double beat)
    {
        auto it = findClip (id); if (it == clips.end() || beat <= it->startBeat + 0.001 || beat >= it->startBeat + it->lengthBeats) return false;
        pushUndo(); it = findClip (id); auto right = *it; const double leftLen = beat-it->startBeat;
        right.id = nextClipId++; right.sourceOffsetBeats += leftLen; right.startBeat = beat; right.lengthBeats -= leftLen;
        it->lengthBeats = leftLen; clips.push_back (right); if (! right.audio) {} else right.sourceOffsetBeats -= leftLen - leftLen / right.stretch; right.fadeIn = 0.0f; findClip (id)->fadeOut = 0.0f; for (auto& c : clips) if (c.id == right.id) c = right; publishRuntime(); return true;
    }
    bool resizeClip (int id, double newLength)
    {
        auto it = findClip(id); if (it == clips.end()) return false; pushUndo(); it=findClip(id);
        it->lengthBeats = juce::jmax (0.0625,newLength); publishRuntime(); return true;
    }
    bool moveClip (int id, int track, double startBeat)
    {
        auto it=findClip(id); if(it==clips.end()) return false; pushUndo(); it=findClip(id);
        it->track=juce::jlimit(0,(int)tracks.size()-1,track); it->startBeat=juce::jmax(0.0,startBeat); publishRuntime(); return true;
    }
    bool deleteClip (int id)
    {
        auto it=findClip(id); if(it==clips.end()) return false; pushUndo(); it=findClip(id); clips.erase(it); publishRuntime(); return true;
    }
    void setGridDivision (int d) { if (d==1||d==2||d==4||d==8||d==16||d==32) { pushUndo(); gridDivision=d; } }
    double snapBeat (double beat) const { const double q=4.0/(double)juce::jmax(1,gridDivision); return std::round(beat/q)*q; }
    bool addCustomChord (const juce::String& name, const juce::String& intervalCsv)
    {
        auto tokens = juce::StringArray::fromTokens (intervalCsv, ",", "");
        ChordDefinition c; c.name = name.trim();
        if (c.name.isEmpty() || tokens.size() < 2 || tokens.size() > 8) return false;
        for (auto token : tokens) { const int n=token.trim().getIntValue(); if (n < 0 || n > 24) return false; c.intervals.push_back(n); }
        pushUndo(); chords.push_back(c); return true;
    }
    void addBus (const juce::String& name = {})
    {
        pushUndo(); MixerBus b; b.name=name.isEmpty()?"Bus "+juce::String(buses.size()+1):name; b.output = juce::jlimit(1, 11, (int)buses.size()+1); buses.push_back(b); publishRuntime();
    }
    bool setBusRoute (int bus, int inputInsert, int outputInsert)
    {
        if (!juce::isPositiveAndBelow(bus,(int)buses.size()) || inputInsert == outputInsert) return false;
        pushUndo(); auto& b=buses[(size_t)bus];
        b.inputInsert=juce::jlimit(1,11,inputInsert); b.output=juce::jlimit(0,11,outputInsert);
        b.routingEnabled=true; publishRuntime(); return true;
    }
    bool setSidechain (int bus, int source, float amount)
    {
        if (!juce::isPositiveAndBelow(bus,(int)buses.size()) || source==bus) return false;
        pushUndo(); auto& b=buses[(size_t)bus]; b.sidechainEnabled=true; b.sidechainSource=source;
        b.sidechainAmount=juce::jlimit(0.0f,1.0f,amount); publishRuntime(); return true;
    }
    // fromXml() clears both stacks, so take them out first and put them back afterwards.
    bool undo()
    {
        if (undoStack.empty()) return false;
        auto u = std::move (undoStack); auto r = std::move (redoStack);
        const juce::String target = u.back(); u.pop_back(); r.push_back (snapshot());
        restore (target);
        undoStack = std::move (u); redoStack = std::move (r);
        return true;
    }
    bool redo()
    {
        if (redoStack.empty()) return false;
        auto u = std::move (undoStack); auto r = std::move (redoStack);
        const juce::String target = r.back(); r.pop_back(); u.push_back (snapshot());
        restore (target);
        undoStack = std::move (u); redoStack = std::move (r);
        return true;
    }
    juce::XmlElement toXml() const
    {
        juce::XmlElement root("AdvancedWorkflow");
        root.setAttribute("nextClipId",nextClipId); root.setAttribute("octaveLow",pianoOctaveLow);
        root.setAttribute("octaveHigh",pianoOctaveHigh); root.setAttribute("grid",gridDivision); root.setAttribute("scale",scale);
        for (const auto& t:tracks) { auto* e=root.createNewChildElement("Track"); e->setAttribute("name",t.name); e->setAttribute("mute",t.muted); e->setAttribute("solo",t.solo); }
        for (const auto& c:clips) { auto* e=root.createNewChildElement("Clip"); e->setAttribute("id",c.id); e->setAttribute("gain",c.gain); e->setAttribute("pitch",c.pitch); e->setAttribute("stretch",c.stretch); e->setAttribute("fadeIn",c.fadeIn); e->setAttribute("fadeOut",c.fadeOut); e->setAttribute("loop",c.loop); for(int k=0;k<4;++k) e->setAttribute("env"+juce::String(k),c.env[(size_t)k]); e->setAttribute("track",c.track); e->setAttribute("pattern",c.pattern); e->setAttribute("sourceSlot",c.sourceSlot); e->setAttribute("start",c.startBeat); e->setAttribute("length",c.lengthBeats); e->setAttribute("offset",c.sourceOffsetBeats); e->setAttribute("audio",c.audio); e->setAttribute("name",c.name); }
        for (const auto& m:markers) { auto* e=root.createNewChildElement("Marker"); e->setAttribute("beat",m.beat); e->setAttribute("name",m.name); }
        for (const auto& b:buses) { auto* e=root.createNewChildElement("Bus"); e->setAttribute("name",b.name); e->setAttribute("input",b.inputInsert); e->setAttribute("output",b.output); e->setAttribute("gain",b.gain); e->setAttribute("routeEnabled",b.routingEnabled); e->setAttribute("sidechain",b.sidechainEnabled); e->setAttribute("source",b.sidechainSource); e->setAttribute("amount",b.sidechainAmount); e->setAttribute("threshold",b.thresholdDb); e->setAttribute("ratio",b.ratio); e->setAttribute("attack",b.attackMs); e->setAttribute("release",b.releaseMs); e->setAttribute("knee",b.kneeDb); }
        for (const auto& c:chords) { auto* e=root.createNewChildElement("Chord"); e->setAttribute("name",c.name); juce::String v; for(auto n:c.intervals){if(v.isNotEmpty())v<<",";v<<n;} e->setAttribute("intervals",v); }
        return root;
    }
    void fromXml (const juce::XmlElement& root)
    {
        tracks.clear(); clips.clear(); buses.clear();
        nextClipId=root.getIntAttribute("nextClipId",1); pianoOctaveLow=juce::jlimit(0,8,root.getIntAttribute("octaveLow",0));
        pianoOctaveHigh=juce::jlimit(pianoOctaveLow+1,10,root.getIntAttribute("octaveHigh",8));
        gridDivision=root.getIntAttribute("grid",4); scale=root.getStringAttribute("scale","Chromatic");
        for(auto* e:root.getChildWithTagNameIterator("Track")){ArrangementTrack t;t.name=e->getStringAttribute("name","Track");t.muted=e->getBoolAttribute("mute",false);t.solo=e->getBoolAttribute("solo",false);tracks.push_back(t);}
        markers.clear(); for(auto* e:root.getChildWithTagNameIterator("Marker")) markers.push_back({e->getDoubleAttribute("beat"),e->getStringAttribute("name")});
        for(auto* e:root.getChildWithTagNameIterator("Clip")){ArrangementClip c;c.id=e->getIntAttribute("id"); c.gain=(float)e->getDoubleAttribute("gain",1.0); c.pitch=(float)e->getDoubleAttribute("pitch"); c.stretch=juce::jlimit(0.25f,4.0f,(float)e->getDoubleAttribute("stretch",1.0)); c.fadeIn=(float)e->getDoubleAttribute("fadeIn"); c.fadeOut=(float)e->getDoubleAttribute("fadeOut"); c.loop=e->getBoolAttribute("loop",true); for(int k=0;k<4;++k) c.env[(size_t)k]=(float)e->getDoubleAttribute("env"+juce::String(k),1.0);c.track=e->getIntAttribute("track");c.pattern=e->getIntAttribute("pattern",-1);c.sourceSlot=e->getIntAttribute("sourceSlot",-1);c.startBeat=e->getDoubleAttribute("start");c.lengthBeats=juce::jmax(0.0625,e->getDoubleAttribute("length",4));c.sourceOffsetBeats=e->getDoubleAttribute("offset");c.audio=e->getBoolAttribute("audio");c.name=e->getStringAttribute("name");clips.push_back(c);}
        for(auto* e:root.getChildWithTagNameIterator("Bus")){MixerBus b;b.name=e->getStringAttribute("name");b.inputInsert=juce::jlimit(1,11,e->getIntAttribute("input",1));b.output=juce::jlimit(0,11,e->getIntAttribute("output",(int)buses.size()+2));b.gain=(float)e->getDoubleAttribute("gain",1);b.routingEnabled=e->getBoolAttribute("routeEnabled",false);b.sidechainEnabled=e->getBoolAttribute("sidechain");b.sidechainSource=e->getIntAttribute("source",-1);b.sidechainAmount=(float)e->getDoubleAttribute("amount",0.5);b.thresholdDb=(float)e->getDoubleAttribute("threshold",-24);b.ratio=(float)e->getDoubleAttribute("ratio",4);b.attackMs=(float)e->getDoubleAttribute("attack",3);b.releaseMs=(float)e->getDoubleAttribute("release",120);b.kneeDb=(float)e->getDoubleAttribute("knee",6);buses.push_back(b);}
        chords.clear(); for(auto* e:root.getChildWithTagNameIterator("Chord")){ChordDefinition c;c.name=e->getStringAttribute("name");auto a=juce::StringArray::fromTokens(e->getStringAttribute("intervals"),",","");for(auto s:a)c.intervals.push_back(s.getIntValue());if(!c.intervals.empty())chords.push_back(c);}
        if(tracks.empty()) tracks.resize(8); if(chords.empty()) chords={{"Major",{0,4,7}},{"Minor",{0,3,7}},{"Diminished",{0,3,6}}};
        undoStack.clear();redoStack.clear(); publishRuntime();
    }
private:
    std::vector<ArrangementClip>::iterator findClip(int id) { return std::find_if(clips.begin(),clips.end(),[id](const auto& c){return c.id==id;}); }
    juce::String snapshot() const { auto x=toXml(); return x.toString(); }
    void restore(const juce::String& s) { auto x=juce::XmlDocument::parse(s); if(x) fromXml(*x); }
    void pushUndo() { undoStack.push_back(snapshot()); if(undoStack.size()>256)undoStack.erase(undoStack.begin()); redoStack.clear(); }
    std::vector<juce::String> undoStack,redoStack;
};
} // namespace daw
