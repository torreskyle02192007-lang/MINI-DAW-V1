// Headless logic tests for MiniDAW (no audio device, no windows).
// Built as the MiniDAWTests target and run in CI on every push.
#include "../Source/SequencerModel.h"
#include "../Source/ProjectIO.h"
#include <cstdio>

static int failures = 0;
#define CHECK(cond) do { if (! (cond)) { std::printf ("FAIL  %s  (line %d)\n", #cond, __LINE__); ++failures; } } while (0)

static void testArrangementUndoRedo()
{
    daw::AdvancedWorkflowState s;
    CHECK (s.tracks.size() == 8);
    const int id = s.addClip (0, 0.0, 16.0, false, 0);
    CHECK (s.clips.size() == 1);
    CHECK (s.splitClip (id, 8.0));
    CHECK (s.clips.size() == 2);
    CHECK (s.undo());                 // back to one clip
    CHECK (s.clips.size() == 1);
    CHECK (s.redo());                 // split again
    CHECK (s.clips.size() == 2);
    CHECK (s.undo());
    CHECK (s.undo());                 // before addClip
    CHECK (s.clips.empty());
    CHECK (! s.undo());               // nothing left, must not crash
    CHECK (s.redo());
    CHECK (s.clips.size() == 1);
}

static void testArrangementXmlRoundTrip()
{
    daw::AdvancedWorkflowState a;
    a.addTrack ("Vocals");
    const int id = a.addClip (2, 4.0, 8.0, true, -1, 3);
    CHECK (id > 0);
    a.addBus ("Drums");
    a.buses[0].thresholdDb = -18.0f; a.buses[0].ratio = 6.0f; a.buses[0].attackMs = 5.0f;
    a.buses[0].releaseMs = 200.0f; a.buses[0].kneeDb = 3.0f;
    a.setSidechain (0, 1, 0.75f);
    auto xml = a.toXml();

    daw::AdvancedWorkflowState b;
    b.fromXml (xml);
    CHECK (b.tracks.size() == 9);
    CHECK (b.tracks.back().name == "Vocals");
    CHECK (b.clips.size() == 1);
    CHECK (b.clips[0].audio && b.clips[0].sourceSlot == 3 && b.clips[0].track == 2);
    CHECK (b.buses.size() == 1);
    CHECK (std::abs (b.buses[0].thresholdDb + 18.0f) < 0.01f);
    CHECK (std::abs (b.buses[0].ratio - 6.0f) < 0.01f);
    CHECK (b.buses[0].sidechainEnabled && b.buses[0].sidechainSource == 1);
    CHECK (b.runtimeClipCount.load() == 1);
    CHECK (b.runtimeBusCount.load() == 1);
}

static void testProjectRoundTrip()
{
    auto a = std::make_unique<daw::SequencerModel>();   // large: keep it off the stack
    a->masterRatio.store (3.5f);
    a->advanced.addClip (1, 0.0, 4.0, false, 0);
    auto xml = daw::ProjectIO::toXml (*a);
    CHECK (xml != nullptr);
    if (xml == nullptr) return;

    // Survive a trip through text, like a real .xml project file.
    auto reparsed = juce::XmlDocument::parse (xml->toString());
    CHECK (reparsed != nullptr);
    if (reparsed == nullptr) return;

    auto b = std::make_unique<daw::SequencerModel>();
    CHECK (daw::ProjectIO::fromXml (*b, *reparsed));
    CHECK (std::abs (b->masterRatio.load() - 3.5f) < 0.001f);
    CHECK (b->advanced.clips.size() == 1);
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    testArrangementUndoRedo();
    testArrangementXmlRoundTrip();
    testProjectRoundTrip();
    std::printf (failures == 0 ? "ALL TESTS PASSED\n" : "%d TEST(S) FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
