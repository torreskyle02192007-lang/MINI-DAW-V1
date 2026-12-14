#pragma once
#include "Common.h"
#include "SequencerModel.h"

// Project save/load as XML (.mdaw). Message thread only: it reads and writes the model's atomics.
namespace daw::ProjectIO
{
inline std::unique_ptr<juce::XmlElement> toXml (const SequencerModel& m)
{
    auto root = std::make_unique<juce::XmlElement> ("MiniDawProject");
    auto advancedXml = m.advanced.toXml();
    root->addChildElement (new juce::XmlElement (advancedXml));
    root->setAttribute ("version", 3);
    root->setAttribute ("masterThresholdDb", (double) m.masterThresholdDb.load());
    root->setAttribute ("masterRatio", (double) m.masterRatio.load());
    root->setAttribute ("masterCeilingDb", (double) m.masterCeilingDb.load());
    root->setAttribute ("masterSaturation", (double) m.masterSaturation.load());
    root->setAttribute ("synthWaveform", m.synthWaveform.load());
    root->setAttribute ("synthAttack", (double) m.synthAttack.load());
    root->setAttribute ("synthDecay", (double) m.synthDecay.load());
    root->setAttribute ("synthSustain", (double) m.synthSustain.load());
    root->setAttribute ("synthRelease", (double) m.synthRelease.load());
    root->setAttribute ("synthCutoff", (double) m.synthCutoff.load());
    root->setAttribute ("bpm", (double) m.bpm.load());
    root->setAttribute ("songMode", m.songMode.load() ? 1 : 0);
    root->setAttribute ("currentPattern", m.currentPattern.load());
    root->setAttribute ("takeGain", (double) m.takeGain.load());
    root->setAttribute ("takeMute", m.takeMute.load() ? 1 : 0);
    root->setAttribute ("takeInsert", m.takeInsert.load());

    for (size_t p = 0; p < (size_t) kNumPatterns; ++p)
    {
        auto* e = root->createNewChildElement ("Pattern");
        e->setAttribute ("index", (int) p);
        e->setAttribute ("lengthSteps", m.patterns[p].lengthSteps.load());
        for (size_t d = 0; d < (size_t) kNumDrums; ++d)
        {
            juce::String bits;
            for (size_t s = 0; s < (size_t) kNumSteps; ++s)
                bits << (m.patterns[p].drums[d][s].load() ? '1' : '0');
            e->setAttribute ("drum" + juce::String ((int) d), bits);
        }
        juce::StringArray notes, lens;
        for (size_t s = 0; s < (size_t) kNumSteps; ++s)
        {
            notes.add (juce::String (m.patterns[p].bassNote[s].load()));
            lens.add  (juce::String (m.patterns[p].bassLen[s].load()));
        }
        e->setAttribute ("bassNotes", notes.joinIntoString (","));
        e->setAttribute ("bassLens",  lens.joinIntoString (","));
        for (const auto& note : m.patterns[p].polyNotes)
        {
            if (! note.active.load()) continue;
            auto* ne = e->createNewChildElement ("Note");
            ne->setAttribute ("step", note.startStep.load());
            ne->setAttribute ("pitch", note.pitch.load());
            ne->setAttribute ("length", note.length.load());
            ne->setAttribute ("velocity", note.velocity.load());
            ne->setAttribute ("modulation", note.modulation.load());
        }
    }

    for (size_t lane = 0; lane < (size_t) kPlaylistLanes; ++lane)
    {
        juce::StringArray bars;
        for (size_t b = 0; b < (size_t) kPlaylistBars; ++b) bars.add (juce::String (m.playlist[lane][b].load()));
        auto* e = root->createNewChildElement ("Lane");
        e->setAttribute ("index", (int) lane);
        e->setAttribute ("bars", bars.joinIntoString (","));
    }

    for (size_t t = 0; t < (size_t) kNumTracks; ++t)
    {
        auto* e = root->createNewChildElement ("Channel");
        e->setAttribute ("index", (int) t);
        e->setAttribute ("gain", (double) m.tracks[t].gain.load());
        e->setAttribute ("mute", m.tracks[t].mute.load() ? 1 : 0);
        e->setAttribute ("solo", m.tracks[t].solo.load() ? 1 : 0);
        e->setAttribute ("insert", m.tracks[t].insert.load());
        e->setAttribute ("sendDest", m.tracks[t].sendDest.load());
        e->setAttribute ("sendGain", (double) m.tracks[t].sendGain.load());
    }

    for (size_t lane = 0; lane < (size_t) kAutomationLanes; ++lane)
    {
        auto* e = root->createNewChildElement ("Automation");
        e->setAttribute ("index", (int) lane);
        e->setAttribute ("enabled", m.automation[lane].enabled.load() ? 1 : 0);
        e->setAttribute ("targetTrack", m.automation[lane].targetTrack.load());
        juce::StringArray values;
        for (const auto& value : m.automation[lane].values) values.add (juce::String ((double) value.load(), 5));
        e->setAttribute ("values", values.joinIntoString (","));
    }

    for (int i = 0; i < kCurveLanes; ++i)
    {
        const auto& c = m.curves[(size_t) i];
        auto* e = root->createNewChildElement ("Curve");
        e->setAttribute ("index", i); e->setAttribute ("enabled", c.enabled ? 1 : 0);
        e->setAttribute ("type", c.type.load()); e->setAttribute ("target", c.target.load());
        e->setAttribute ("parameter", c.parameter.load()); e->setAttribute ("points", c.encode());
    }

    for (size_t lane = 0; lane < m.pluginAutomation.size(); ++lane)
    {
        const auto& a = m.pluginAutomation[lane];
        auto* e = root->createNewChildElement ("PluginAutomation");
        e->setAttribute ("index", (int) lane); e->setAttribute ("enabled", a.enabled.load());
        e->setAttribute ("insert", a.insert.load()); e->setAttribute ("parameter", a.parameter.load());
        juce::StringArray values; for (const auto& v : a.values) values.add (juce::String ((double) v.load(), 6));
        e->setAttribute ("values", values.joinIntoString (","));
    }

    for (size_t i = 0; i < (size_t) kNumInserts; ++i)
    {
        auto* e = root->createNewChildElement ("Insert");
        e->setAttribute ("index", (int) i);
        e->setAttribute ("gain", (double) m.inserts[i].gain.load());
        e->setAttribute ("mute", m.inserts[i].mute.load() ? 1 : 0);
        e->setAttribute ("width", (double) m.inserts[i].width.load()); e->setAttribute ("sendAmount", (double) m.inserts[i].sendAmount.load());
        e->setAttribute ("sidechain", m.inserts[i].sidechain.load()); e->setAttribute ("sendTo", m.inserts[i].sendTo.load());
        for (size_t s = 0; s < (size_t) kSlotsPerInsert; ++s)
        {
            const auto& slot = m.inserts[i].slots[s];
            auto* se = e->createNewChildElement ("Slot");
            se->setAttribute ("index", (int) s);
            se->setAttribute ("type", slot.type.load());
            se->setAttribute ("p1", (double) slot.p1.load());
            se->setAttribute ("p2", (double) slot.p2.load());
            se->setAttribute ("p3", (double) slot.p3.load());
            se->setAttribute ("mix", (double) slot.mix.load());
        }
    }
    return root;
}

inline bool writeMidi (const SequencerModel& model, const juce::File& file)
{
    constexpr int ticksPerQuarter = 960;
    constexpr int ticksPerStep = ticksPerQuarter / 4;
    const bool songMode = model.songMode.load();
    int bars = 1;
    if (songMode)
    {
        int last = -1;
        for (int lane = 0; lane < kPlaylistLanes; ++lane)
            for (int bar = 0; bar < kPlaylistBars; ++bar)
                if (model.playlist[(size_t) lane][(size_t) bar].load() >= 0) last = juce::jmax (last, bar);
        bars = juce::jmax (1, last + 1);
    }
    else
        bars = juce::jlimit (1, kMaxPatternSteps / kNumSteps, (model.patterns[(size_t) juce::jlimit (0, kNumPatterns - 1, model.currentPattern.load())].lengthSteps.load() + kNumSteps - 1) / kNumSteps);

    juce::MidiFile midi;
    midi.setTicksPerQuarterNote (ticksPerQuarter);
    juce::MidiMessageSequence conductor;
    const int bpm = juce::jlimit (30, 300, (int) std::lround (model.bpm.load()));
    conductor.addEvent (juce::MidiMessage::tempoMetaEvent (60000000 / bpm), 0.0);
    conductor.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0.0);
    midi.addTrack (conductor);

    juce::MidiMessageSequence drums[kNumDrums];
    juce::MidiMessageSequence bass;
    const int drumNotes[kNumDrums] = { 36, 38, 42 };

    for (int bar = 0; bar < bars; ++bar)
    {
        for (int lane = 0; lane < (songMode ? kPlaylistLanes : 1); ++lane)
        {
            const int patternIndex = songMode ? model.playlist[(size_t) lane][(size_t) bar].load()
                                              : model.currentPattern.load();
            if (! juce::isPositiveAndBelow (patternIndex, kNumPatterns)) continue;
            const auto& pattern = model.patterns[(size_t) patternIndex];
            for (int step = 0; step < kNumSteps; ++step)
            {
                const double tick = (double) (bar * kNumSteps + step) * ticksPerStep;
                for (int d = 0; d < kNumDrums; ++d)
                    if (pattern.drums[(size_t) d][(size_t) step].load())
                    {
                        drums[d].addEvent (juce::MidiMessage::noteOn (10, drumNotes[d], (juce::uint8) 100), tick);
                        drums[d].addEvent (juce::MidiMessage::noteOff (10, drumNotes[d]), tick + ticksPerStep / 2);
                    }

                bool hasPoly = false;
                for (const auto& note : pattern.polyNotes)
                {
                    if (! note.active.load() || note.startStep.load() != (songMode ? step : bar * kNumSteps + step)) continue;
                    hasPoly = true;
                    const int pitch = juce::jlimit (0, 127, note.pitch.load());
                    const int velocity = juce::jlimit (1, 127, note.velocity.load());
                    const int length = juce::jlimit (1, kMaxPatternSteps, note.length.load());
                    bass.addEvent (juce::MidiMessage::noteOn (1, pitch, (juce::uint8) velocity), tick);
                    bass.addEvent (juce::MidiMessage::noteOff (1, pitch), tick + (double) length * ticksPerStep);
                }
                if (! hasPoly && (songMode || bar == 0))
                {
                    const int pitch = pattern.bassNote[(size_t) step].load();
                    if (pitch >= 0)
                    {
                        const int length = juce::jlimit (1, kNumSteps, pattern.bassLen[(size_t) step].load());
                        bass.addEvent (juce::MidiMessage::noteOn (1, pitch, (juce::uint8) 100), tick);
                        bass.addEvent (juce::MidiMessage::noteOff (1, pitch), tick + (double) length * ticksPerStep);
                    }
                }
            }
        }
    }

    for (auto& sequence : drums) { sequence.updateMatchedPairs(); midi.addTrack (sequence); }
    bass.updateMatchedPairs(); midi.addTrack (bass);
    file.deleteFile();
    std::unique_ptr<juce::FileOutputStream> stream (file.createOutputStream());
    if (stream == nullptr || ! stream->openedOk()) return false;
    return midi.writeTo (*stream, 1);
}

inline bool fromXml (SequencerModel& m, const juce::XmlElement& root)
{
    if (! root.hasTagName ("MiniDawProject")) return false;

    m.resetProject (false);
    m.setBpm ((float) root.getDoubleAttribute ("bpm", 120.0));
    m.songMode.store (root.getBoolAttribute ("songMode", false));
    m.currentPattern.store (juce::jlimit (0, kNumPatterns - 1, root.getIntAttribute ("currentPattern", 0)));
    m.takeGain.store ((float) root.getDoubleAttribute ("takeGain", 0.9));
    m.takeMute.store (root.getBoolAttribute ("takeMute", false));
    m.takeInsert.store (juce::jlimit (0, kNumInserts - 1, root.getIntAttribute ("takeInsert", 5)));
    m.masterThresholdDb.store ((float) root.getDoubleAttribute ("masterThresholdDb", -9.0));
    m.masterRatio.store ((float) root.getDoubleAttribute ("masterRatio", 2.0));
    m.masterCeilingDb.store ((float) root.getDoubleAttribute ("masterCeilingDb", -1.0));
    m.masterSaturation.store ((float) root.getDoubleAttribute ("masterSaturation", 1.0));
    m.synthWaveform.store (juce::jlimit (0, 3, root.getIntAttribute ("synthWaveform", 1)));
    m.synthAttack.store ((float) juce::jlimit (0.001, 5.0, root.getDoubleAttribute ("synthAttack", 0.005)));
    m.synthDecay.store ((float) juce::jlimit (0.001, 5.0, root.getDoubleAttribute ("synthDecay", 0.12)));
    m.synthSustain.store ((float) juce::jlimit (0.0, 1.0, root.getDoubleAttribute ("synthSustain", 0.70)));
    m.synthRelease.store ((float) juce::jlimit (0.005, 10.0, root.getDoubleAttribute ("synthRelease", 0.18)));
    m.synthCutoff.store ((float) juce::jlimit (30.0, 20000.0, root.getDoubleAttribute ("synthCutoff", 12000.0)));

    for (auto* e : root.getChildWithTagNameIterator ("Pattern"))
    {
        const int p = e->getIntAttribute ("index", -1);
        if (p < 0 || p >= kNumPatterns) continue;
        auto& pat = m.patterns[(size_t) p];
        pat.lengthSteps.store (juce::jlimit (kNumSteps, kMaxPatternSteps, e->getIntAttribute ("lengthSteps", kNumSteps)));

        for (int d = 0; d < kNumDrums; ++d)
        {
            const auto bits = e->getStringAttribute ("drum" + juce::String (d));
            for (int s = 0; s < kNumSteps && s < bits.length(); ++s)
                pat.drums[(size_t) d][(size_t) s].store (bits[s] == '1');
        }
        const auto notes = juce::StringArray::fromTokens (e->getStringAttribute ("bassNotes"), ",", "");
        const auto lens  = juce::StringArray::fromTokens (e->getStringAttribute ("bassLens"),  ",", "");
        for (int s = 0; s < kNumSteps; ++s)
        {
            if (s < notes.size())
            {
                const int n = notes[s].getIntValue();
                pat.bassNote[(size_t) s].store ((n >= kBassLow && n <= kBassHigh) ? n : -1);
            }
            if (s < lens.size())
                pat.bassLen[(size_t) s].store (juce::jlimit (1, kNumSteps, lens[s].getIntValue()));
        }
        for (auto* ne : e->getChildWithTagNameIterator ("Note"))
            { const int idx = pat.addPolyNote (ne->getIntAttribute ("step", 0), ne->getIntAttribute ("pitch", kDefaultBassNote),
                             ne->getIntAttribute ("length", 1), ne->getIntAttribute ("velocity", 100));
              if (idx >= 0) pat.polyNotes[(size_t) idx].modulation.store (juce::jlimit (0, 127, ne->getIntAttribute ("modulation", 0))); }
        pat.migrateLegacyNotes();
    }

    for (auto* e : root.getChildWithTagNameIterator ("Lane"))
    {
        const int lane = e->getIntAttribute ("index", -1);
        if (lane < 0 || lane >= kPlaylistLanes) continue;
        const auto bars = juce::StringArray::fromTokens (e->getStringAttribute ("bars"), ",", "");
        for (int b = 0; b < kPlaylistBars && b < bars.size(); ++b)
        {
            const int v = bars[b].getIntValue();
            m.playlist[(size_t) lane][(size_t) b].store ((v >= 0 && v < kNumPatterns) ? v : -1);
        }
    }

    for (auto* e : root.getChildWithTagNameIterator ("Channel"))
    {
        const int t = e->getIntAttribute ("index", -1);
        if (t < 0 || t >= kNumTracks) continue;
        auto& ts = m.tracks[(size_t) t];
        ts.gain.store ((float) e->getDoubleAttribute ("gain", 0.8));
        ts.mute.store (e->getBoolAttribute ("mute", false));
        ts.solo.store (e->getBoolAttribute ("solo", false));
        ts.insert.store (juce::jlimit (0, kNumInserts - 1, e->getIntAttribute ("insert", t + 1)));
        ts.sendDest.store (juce::jlimit (0, kNumInserts - 1, e->getIntAttribute ("sendDest", 0)));
        ts.sendGain.store ((float) juce::jlimit (0.0, 1.0, e->getDoubleAttribute ("sendGain", 0.0)));
    }

    for (auto* e : root.getChildWithTagNameIterator ("Automation"))
    {
        const int laneIndex = e->getIntAttribute ("index", -1);
        if (laneIndex < 0 || laneIndex >= kAutomationLanes) continue;
        auto& lane = m.automation[(size_t) laneIndex];
        lane.enabled.store (e->getBoolAttribute ("enabled", false));
        lane.targetTrack.store (juce::jlimit (0, kNumTracks - 1, e->getIntAttribute ("targetTrack", 0)));
        const auto values = juce::StringArray::fromTokens (e->getStringAttribute ("values"), ",", "");
        for (int i = 0; i < kNumSteps && i < values.size(); ++i)
            lane.values[(size_t) i].store ((float) juce::jlimit (0.0, 1.0, values[i].getDoubleValue()));
    }

    for (auto* e : root.getChildWithTagNameIterator ("Curve"))
    {
        const int i = e->getIntAttribute ("index", -1);
        if (i < 0 || i >= kCurveLanes) continue;
        auto& c = m.curves[(size_t) i];
        c.type = juce::jlimit (0, (int) curveMixPan, e->getIntAttribute ("type"));
        c.target = juce::jlimit (0, (c.type <= curveFilter ? kNumTracks : kNumInserts) - 1, e->getIntAttribute ("target"));
        c.parameter = juce::jmax (0, e->getIntAttribute ("parameter"));
        c.decode (e->getStringAttribute ("points"));
        c.enabled = e->getBoolAttribute ("enabled");
    }

    for (auto* e : root.getChildWithTagNameIterator ("PluginAutomation"))
    {
        const int index = e->getIntAttribute ("index", -1);
        if (! juce::isPositiveAndBelow (index, (int) m.pluginAutomation.size())) continue;
        auto& a = m.pluginAutomation[(size_t) index];
        a.enabled.store (e->getBoolAttribute ("enabled", false));
        a.insert.store (juce::jlimit (0, kNumInserts - 1, e->getIntAttribute ("insert", 1)));
        a.parameter.store (juce::jmax (0, e->getIntAttribute ("parameter", 0)));
        const auto values = juce::StringArray::fromTokens (e->getStringAttribute ("values"), ",", "");
        for (int i = 0; i < kNumSteps && i < values.size(); ++i)
            a.values[(size_t) i].store ((float) juce::jlimit (0.0, 1.0, values[i].getDoubleValue()));
    }

    for (auto* e : root.getChildWithTagNameIterator ("Insert"))
    {
        const int i = e->getIntAttribute ("index", -1);
        if (i < 0 || i >= kNumInserts) continue;
        auto& ins = m.inserts[(size_t) i];
        ins.width = (float) juce::jlimit (0.0, 2.0, e->getDoubleAttribute ("width", 1.0));
        ins.sendAmount = (float) juce::jlimit (0.0, 1.0, e->getDoubleAttribute ("sendAmount", 0.0));
        ins.sidechain = juce::jlimit (0, kNumInserts - 1, e->getIntAttribute ("sidechain", 0));
        ins.sendTo = juce::jlimit (0, kNumInserts - 1, e->getIntAttribute ("sendTo", 0));
        ins.gain.store ((float) e->getDoubleAttribute ("gain", 0.8));
        ins.mute.store (e->getBoolAttribute ("mute", false));

        for (auto* se : e->getChildWithTagNameIterator ("Slot"))
        {
            const int s = se->getIntAttribute ("index", -1);
            if (s < 0 || s >= kSlotsPerInsert) continue;
            auto& slot = ins.slots[(size_t) s];
            slot.p1.store  ((float) se->getDoubleAttribute ("p1", 0.0));
            slot.p2.store  ((float) se->getDoubleAttribute ("p2", 0.0));
            slot.p3.store ((float) se->getDoubleAttribute ("p3", 0.0));
            slot.mix.store ((float) se->getDoubleAttribute ("mix", 1.0));
            slot.type.store (juce::jlimit (0, kNumFxTypes - 1, se->getIntAttribute ("type", 0)));
        }
    }

    if (auto* advanced = root.getChildByName ("AdvancedWorkflow")) m.advanced.fromXml (*advanced);

    m.revision.fetch_add (1);
    return true;
}
} // namespace daw::ProjectIO
