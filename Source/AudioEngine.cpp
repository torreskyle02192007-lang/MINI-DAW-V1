#include "AudioEngine.h"

namespace daw
{
void AudioEngine::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    prepare (device->getCurrentSampleRate());
    latencyComp = juce::jmax (0, device->getInputLatencyInSamples() + device->getOutputLatencyInSamples());
}

void AudioEngine::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& message)
{
    // Keep live MIDI-thru independent from the editor's capture queue.
    externalMidiCollector.addMessageToQueue (message);

    CapturedMidiEvent event;
    event.channel = message.getChannel();
    event.timeSeconds = juce::Time::getMillisecondCounterHiRes() * 0.001;
    if (message.isNoteOn())
    {
        event.type = CapturedMidiEvent::Type::noteOn;
        event.data1 = message.getNoteNumber();
        event.data2 = juce::jlimit (1, 127, (int) std::lround (message.getFloatVelocity() * 127.0f));
    }
    else if (message.isNoteOff())
    {
        event.type = CapturedMidiEvent::Type::noteOff;
        event.data1 = message.getNoteNumber();
        event.data2 = 0;
    }
    else if (message.isController())
    {
        event.type = CapturedMidiEvent::Type::controller;
        event.data1 = message.getControllerNumber();
        event.data2 = message.getControllerValue();
    }
    else if (message.isProgramChange())
    {
        event.type = CapturedMidiEvent::Type::programChange;
        event.data1 = message.getProgramChangeNumber();
        event.data2 = 0;
    }
    else return;

    const juce::ScopedLock lock (midiCaptureLock);
    const int next = (midiCaptureWrite + 1) % midiCaptureCapacity;
    if (next == midiCaptureRead) // bounded queue: discard oldest when the UI is not polling
        midiCaptureRead = (midiCaptureRead + 1) % midiCaptureCapacity;
    midiCaptureQueue[(size_t) midiCaptureWrite] = event;
    midiCaptureWrite = next;
}

void AudioEngine::drainCapturedMidiEvents (std::vector<CapturedMidiEvent>& out)
{
    const juce::ScopedLock lock (midiCaptureLock);
    out.clear();
    while (midiCaptureRead != midiCaptureWrite)
    {
        out.push_back (midiCaptureQueue[(size_t) midiCaptureRead]);
        midiCaptureRead = (midiCaptureRead + 1) % midiCaptureCapacity;
    }
}

void AudioEngine::prepare (double sr)
{
    sampleRate = sr;
    externalMidiCollector.reset (sr);
    model.sampleRate.store (sr);

    kick.prepare (sr); snare.prepare (sr); hat.prepare (sr);
    for (auto& voice : polyBass) voice.prepare (sr);
    plugins.prepare (sr, kChunk);
    sampler.setOutputSampleRate (sr);

    trackBuf.setSize (kNumTracks, kChunk);
    takeOut.setSize (1, kChunk);
    stereoBassOut.setSize (2, kChunk);
    instrumentMidi.ensureSize (8192);
    for (auto& b : insertBuf) b.setSize (2, kChunk);

    // Pre-allocate the take. A device/sample-rate change that alters the size discards the old take.
    const int cap = (int) (sr * kMaxTakeSeconds);
    if (takeBuf.getNumSamples() != cap)
    {
        takeBuf.setSize (1, cap);
        takeBuf.clear();
        model.takeLength.store (0);
    }
    takeCapacity = cap;
    bucketSize   = juce::jmax (1, cap / kWaveBuckets);
    model.takeCapacity.store (cap);
    recordingActive = false;
    model.recording.store (false);

    for (size_t t = 0; t < (size_t) kNumTracks; ++t)
    {
        trackGain[t].reset (sr, 0.02);
        trackGain[t].setCurrentAndTargetValue (model.tracks[t].gain.load());
    }
    for (size_t i = 0; i < (size_t) kNumInserts; ++i)
    {
        insertGain[i].reset (sr, 0.02);
        insertGain[i].setCurrentAndTargetValue (model.inserts[i].gain.load());
    }
    takeGainSmoothed.reset (sr, 0.02);
    takeGainSmoothed.setCurrentAndTargetValue (model.takeGain.load());

    for (auto& row : fx)
        for (auto& unit : row)
            unit.prepare (sr, kChunk);

    wasPlaying = false;
    stepIndex = 0;
    barIndex = 0;
    samplesUntilStep = 0.0;
    transportSamples = 0;
    masterEnvelopeL = masterEnvelopeR = 0.0f;
}

int AudioEngine::songLength() const noexcept
{
    int last = -1;
    for (size_t lane = 0; lane < (size_t) kPlaylistLanes; ++lane)
        for (size_t bar = 0; bar < (size_t) kPlaylistBars; ++bar)
            if (model.playlist[lane][bar].load (std::memory_order_relaxed) >= 0)
                last = juce::jmax (last, (int) bar);
    const int clipCount = model.advanced.runtimeClipCount.load (std::memory_order_acquire);
    for (int i = 0; i < clipCount; ++i)
    {
        const auto& clip = model.advanced.runtimeClips[(size_t) i];
        if (! clip.active.load (std::memory_order_acquire)) continue;
        const double endBeat = clip.startBeat.load() + clip.lengthBeats.load();
        last = juce::jmax (last, (int) std::ceil (endBeat / 4.0) - 1);
    }
    return juce::jmax (1, last + 1);
}

void AudioEngine::triggerStep (int step, int bar, bool song, double samplesPerStep, int sampleOffset, int blockSize) noexcept
{
    bool hit[kNumDrums] = { false, false, false };
    int legacyBassNote = -1, legacyBassLen = 1, shown = -1;
    struct NoteEvent { int pitch, length, velocity; };
    NoteEvent notes[128];
    int noteCount = 0;

    auto accumulate = [&] (int pat, int patternStep)
    {
        if (pat < 0 || pat >= kNumPatterns) return;
        const auto& P = model.patterns[(size_t) pat];
        for (size_t d = 0; d < (size_t) kNumDrums; ++d)
            if (P.drums[d][(size_t) patternStep].load (std::memory_order_relaxed)) hit[d] = true;

        for (const auto& note : P.polyNotes)
        {
            if (noteCount >= 128) break;
            if (note.active.load (std::memory_order_relaxed)
                && note.startStep.load (std::memory_order_relaxed) == patternStep)
            {
                notes[noteCount++] = { note.pitch.load (std::memory_order_relaxed),
                                       note.length.load (std::memory_order_relaxed),
                                       note.velocity.load (std::memory_order_relaxed) };
            }
        }
        if (legacyBassNote < 0)
        {
            const int n = P.bassNote[(size_t) patternStep].load (std::memory_order_relaxed);
            if (n >= 0) { legacyBassNote = n; legacyBassLen = P.bassLen[(size_t) patternStep].load (std::memory_order_relaxed); }
        }
        if (shown < 0) shown = pat;
    };

    if (song)
        for (size_t lane = 0; lane < (size_t) kPlaylistLanes; ++lane)
            accumulate (model.playlist[lane][(size_t) bar].load (std::memory_order_relaxed), step);
    else
        accumulate (model.currentPattern.load (std::memory_order_relaxed), step);

    // Advanced MIDI clips are scheduled from the lock-free arrangement snapshot.
    if (song)
    {
        const double beat = (double) bar * 4.0 + (double) step * 0.25;
        const int count = model.advanced.runtimeClipCount.load (std::memory_order_acquire);
        for (int i = 0; i < count; ++i)
        {
            const auto& clip = model.advanced.runtimeClips[(size_t) i];
            if (! clip.active.load (std::memory_order_acquire) || clip.audio.load()
                || ! model.advanced.isRuntimeTrackAudible (clip.track.load())) continue;
            const double start = clip.startBeat.load(), length = clip.lengthBeats.load();
            if (beat + 1.0e-6 < start || beat >= start + length) continue;
            const int pat = clip.pattern.load();
            const double sourceBeat = beat - start + clip.sourceOffsetBeats.load();
            const int localStep = juce::jlimit (0, kNumSteps - 1,
                (int) std::floor (sourceBeat * 4.0 + 1.0e-5) % kNumSteps);
            accumulate (pat, localStep);
        }
    }

    model.playingPattern.store (shown, std::memory_order_relaxed);
    if (hit[0]) kick.trigger();
    if (hit[1]) snare.trigger();
    if (hit[2]) hat.trigger();

    if (noteCount == 0 && legacyBassNote >= 0)
        notes[noteCount++] = { legacyBassNote, legacyBassLen, 100 };

    for (int i = 0; i < noteCount; ++i)
    {
        const auto& note = notes[i];
        const float hz = 440.0f * std::pow (2.0f, (float) (note.pitch - 69) / 12.0f);
        const int duration = (int) ((double) note.length * samplesPerStep);
        const float velocity = (float) note.velocity / 127.0f;
        sampler.trigger (note.pitch, note.velocity, sampleOffset);
        polyBass[(size_t) nextPolyVoice].trigger (
            hz, duration, velocity,
            model.synthWaveform.load (std::memory_order_relaxed),
            model.synthAttack.load (std::memory_order_relaxed),
            model.synthDecay.load (std::memory_order_relaxed),
            model.synthSustain.load (std::memory_order_relaxed),
            model.synthRelease.load (std::memory_order_relaxed),
            model.synthCutoff.load (std::memory_order_relaxed));
        nextPolyVoice = (nextPolyVoice + 1) % (int) polyBass.size();

        instrumentMidi.addEvent (juce::MidiMessage::noteOn (1, note.pitch, (juce::uint8) note.velocity), sampleOffset);
        const int offAt = sampleOffset + juce::jmax (1, duration);
        if (offAt < blockSize)
            instrumentMidi.addEvent (juce::MidiMessage::noteOff (1, note.pitch), offAt);
        else
        {
            for (auto& pending : pendingNoteOffs)
                if (! pending.active)
                {
                    pending.note = note.pitch;
                    pending.samplesRemaining = offAt - blockSize;
                    pending.active = true;
                    break;
                }
        }
    }
}

void AudioEngine::finishRecording() noexcept
{
    recordingActive = false;
    model.takeLength.store (takeWritePos, std::memory_order_relaxed);
    model.recording.store (false);
    model.recordArmed.store (false);        // one take per arm, so a second Play never overwrites it
}

void AudioEngine::runSlots (int i, float* L, float* R, int n) noexcept
{
    auto& ins = model.inserts[(size_t) i];
    for (size_t s = 0; s < (size_t) kSlotsPerInsert; ++s)
    {
        auto& slot = ins.slots[s];
        fx[(size_t) i][s].process (L, R, n,
                                   slot.type.load (std::memory_order_relaxed),
                                   slot.p1.load   (std::memory_order_relaxed),
                                   slot.p2.load   (std::memory_order_relaxed),
                                   slot.mix.load  (std::memory_order_relaxed));
    }
}

void AudioEngine::audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                                    float* const* outputChannelData, int numOutputChannels,
                                                    int numSamples, const juce::AudioIODeviceCallbackContext&)
{
    juce::ScopedNoDenormals noDenormals;

    const float* in0 = (numInputChannels > 0 && inputChannelData != nullptr) ? inputChannelData[0] : nullptr;
    int done = 0;

    while (done < numSamples)
    {
        const int n = juce::jmin (kChunk, numSamples - done);
        renderChunk (n, in0 != nullptr ? in0 + done : nullptr);

        for (int ch = 0; ch < numOutputChannels; ++ch)
        {
            if (outputChannelData[ch] == nullptr) continue;
            if (ch < 2) juce::FloatVectorOperations::copy  (outputChannelData[ch] + done, insertBuf[0].getReadPointer (ch), n);
            else        juce::FloatVectorOperations::clear (outputChannelData[ch] + done, n);
        }
        done += n;
    }
}

void AudioEngine::renderChunk (int n, const float* in) noexcept
{
    // ---- transport edges (and record start/stop, which ride on them) ------------
    const bool playing = model.playing.load (std::memory_order_relaxed);
    const bool song    = model.songMode.load (std::memory_order_relaxed);

    if (playing && ! wasPlaying)
    {
        stepIndex = 0;
        barIndex = 0;
        samplesUntilStep = 0.0;        // fire step 0 on the first sample
        transportSamples = 0;

        if (model.recordArmed.load() && takeCapacity > 0)
        {
            recordingActive = true;
            takeWritePos = 0;
            curBucket = -1;
            bucketMax = 0.0f;
            model.takeLength.store (0);
            model.recording.store (true);
        }
    }
    if (! playing && wasPlaying)
    {
        model.currentStep.store (-1, std::memory_order_relaxed);
        model.currentBar.store (-1, std::memory_order_relaxed);
        model.playingPattern.store (-1, std::memory_order_relaxed);
        if (recordingActive) finishRecording();
    }
    wasPlaying = playing;

    if (! recordingActive && model.clearTake.exchange (false))
        model.takeLength.store (0);

    // ---- record input channel 0 into the pre-allocated take ------------------------
    float* takeData = takeBuf.getWritePointer (0);
    if (recordingActive)
    {
        const float ig = model.inputGain.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i)
        {
            if (takeWritePos >= takeCapacity) { finishRecording(); break; }

            const float s = (in != nullptr ? in[i] : 0.0f) * ig;
            takeData[takeWritePos] = s;

            const int b = takeWritePos / bucketSize;
            if (b < kWaveBuckets)
            {
                if (b != curBucket) { curBucket = b; bucketMax = 0.0f; }
                bucketMax = juce::jmax (bucketMax, std::abs (s));
                model.wave[(size_t) b].store (bucketMax, std::memory_order_relaxed);
            }
            ++takeWritePos;
        }
        if (recordingActive) model.takeLength.store (takeWritePos, std::memory_order_relaxed);
    }

    const int takeLen = model.takeLength.load (std::memory_order_relaxed);
    const bool playTake = playing && ! recordingActive && takeLen > 0;
    const std::int64_t comp = (std::int64_t) latencyComp
                       + (std::int64_t) ((double) model.latencyTrimMs.load (std::memory_order_relaxed) * 0.001 * sampleRate);

    // 16th-note steps: 4 steps per beat
    const double bpm = juce::jlimit (30.0, 300.0, (double) model.bpm.load (std::memory_order_relaxed));
    const double samplesPerStep = (60.0 / bpm) * sampleRate * 0.25;

    float* tb[kNumTracks];
    for (int t = 0; t < kNumTracks; ++t) tb[t] = trackBuf.getWritePointer (t);
    float* to = takeOut.getWritePointer (0);
    const std::int64_t chunkTransportStart = transportSamples;
    int stepForSample[kChunk] = {};
    instrumentMidi.clear();
    externalMidiCollector.removeNextBlockOfMessages (instrumentMidi, n);
    for (auto& pending : pendingNoteOffs)
    {
        if (! pending.active) continue;
        if (pending.samplesRemaining < n)
        {
            instrumentMidi.addEvent (juce::MidiMessage::noteOff (1, pending.note), juce::jmax (0, pending.samplesRemaining));
            pending.active = false;
        }
        else pending.samplesRemaining -= n;
    }

    // ---- per-sample: sequencer clock + voices + take playback ----------------------
    for (int i = 0; i < n; ++i)
    {
        float takeSample = 0.0f;
        if (playing)
        {
            if (samplesUntilStep <= 0.0)
            {
                triggerStep (stepIndex, barIndex, song, samplesPerStep, i, n);
                model.currentStep.store (stepIndex, std::memory_order_relaxed);
                model.currentBar.store (song ? barIndex : -1, std::memory_order_relaxed);

                if (++stepIndex >= kNumSteps)
                {
                    stepIndex = 0;
                    barIndex = song ? (barIndex + 1) % songLength() : 0;
                }
                samplesUntilStep += samplesPerStep;    // keep the fraction: no drift
            }
            samplesUntilStep -= 1.0;
            stepForSample[i] = model.currentStep.load (std::memory_order_relaxed) < 0 ? stepIndex
                                                                                     : model.currentStep.load (std::memory_order_relaxed);

            if (playTake)
            {
                const std::int64_t idx = transportSamples + comp;
                if (idx >= 0 && idx < takeLen) takeSample = takeData[idx];
            }
            ++transportSamples;
        }
        to[i]    = takeSample;
        tb[0][i] = kick.next();
        tb[1][i] = snare.next();
        tb[2][i] = hat.next();
        float bassSample = 0.0f;
        for (auto& voice : polyBass) bassSample += voice.next();
        tb[3][i] = bassSample;
    }
    // Stereo sample and VST3 instrument layers use the same Bass-channel fader/routing as the internal synth.
    stereoBassOut.clear (0, 0, n);
    stereoBassOut.clear (1, 0, n);
    plugins.processInstrument (stereoBassOut.getWritePointer (0), stereoBassOut.getWritePointer (1), n, instrumentMidi);
    sampler.mixInto (stereoBassOut.getWritePointer (0), stereoBassOut.getWritePointer (1), n);

    // ---- mixer: channels -> routed inserts ---------------------------------------------
    for (auto& b : insertBuf)
    {
        juce::FloatVectorOperations::clear (b.getWritePointer (0), n);
        juce::FloatVectorOperations::clear (b.getWritePointer (1), n);
    }
    if (playing)
    {
        std::array<bool, AudioClipStore::numClips> advancedSlots {};
        const int clipCount = song ? model.advanced.runtimeClipCount.load (std::memory_order_acquire) : 0;
        for (int ci = 0; ci < clipCount; ++ci)
        {
            const auto& clip = model.advanced.runtimeClips[(size_t) ci];
            const int slot = clip.sourceSlot.load();
            if (clip.active.load (std::memory_order_acquire) && clip.audio.load()
                && model.advanced.isRuntimeTrackAudible (clip.track.load())
                && juce::isPositiveAndBelow (slot, AudioClipStore::numClips))
                advancedSlots[(size_t) slot] = true;
        }
        clipStore.mixInto (insertBuf, chunkTransportStart, n, samplesPerStep * (double) kNumSteps,
                           sampleRate, &advancedSlots);
        const double samplesPerBeat = samplesPerStep * 4.0;
        for (int ci = 0; ci < clipCount; ++ci)
        {
            const auto& clip = model.advanced.runtimeClips[(size_t) ci];
            if (! clip.active.load (std::memory_order_acquire) || ! clip.audio.load()
                || ! model.advanced.isRuntimeTrackAudible (clip.track.load())) continue;
            clipStore.mixClipRange (clip.sourceSlot.load(), insertBuf, chunkTransportStart, n,
                                    samplesPerBeat, clip.startBeat.load(), clip.lengthBeats.load(),
                                    clip.sourceOffsetBeats.load(), sampleRate);
        }
    }

    const bool anySolo = model.anySolo();
    for (size_t t = 0; t < (size_t) kNumTracks; ++t)
    {
        auto& ts = model.tracks[t];
        const bool audible = anySolo ? ts.solo.load (std::memory_order_relaxed)
                                     : ! ts.mute.load (std::memory_order_relaxed);
        trackGain[t].setTargetValue (audible ? ts.gain.load (std::memory_order_relaxed) : 0.0f);

        const int dest = juce::jlimit (0, kNumInserts - 1, ts.insert.load (std::memory_order_relaxed));
        const int sendDest = juce::jlimit (0, kNumInserts - 1, ts.sendDest.load (std::memory_order_relaxed));
        float* L = insertBuf[(size_t) dest].getWritePointer (0);
        float* R = insertBuf[(size_t) dest].getWritePointer (1);
        float* sendL = insertBuf[(size_t) sendDest].getWritePointer (0);
        float* sendR = insertBuf[(size_t) sendDest].getWritePointer (1);
        const float send = ts.sendGain.load (std::memory_order_relaxed);

        float pk = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            float automationGain = 1.0f;
            const int step = juce::jlimit (0, kNumSteps - 1, stepForSample[i]);
            for (auto& lane : model.automation)
                if (lane.enabled.load (std::memory_order_relaxed)
                    && lane.targetTrack.load (std::memory_order_relaxed) == (int) t)
                    automationGain *= lane.values[(size_t) step].load (std::memory_order_relaxed);

            const float trackFader = trackGain[t].getNextValue();
            const float mono = tb[t][i] * trackFader * automationGain;
            const float stereoL = t == 3 ? stereoBassOut.getReadPointer (0)[i] * trackFader * automationGain : 0.0f;
            const float stereoR = t == 3 ? stereoBassOut.getReadPointer (1)[i] * trackFader * automationGain : 0.0f;
            const float outL = mono + stereoL;
            const float outR = mono + stereoR;
            pk = juce::jmax (pk, std::abs (outL), std::abs (outR));
            L[i] += outL;
            R[i] += outR;
            if (send > 0.0001f && sendDest != dest)
            {
                sendL[i] += outL * send;
                sendR[i] += outR * send;
            }
        }
        ts.peak.store (juce::jmax (pk, ts.peak.load (std::memory_order_relaxed) * 0.9f), std::memory_order_relaxed);
    }

    // recorded take + input metering / optional live monitoring -> the take's insert
    {
        const int dest = juce::jlimit (0, kNumInserts - 1, model.takeInsert.load (std::memory_order_relaxed));
        float* L = insertBuf[(size_t) dest].getWritePointer (0);
        float* R = insertBuf[(size_t) dest].getWritePointer (1);

        takeGainSmoothed.setTargetValue (model.takeMute.load (std::memory_order_relaxed) ? 0.0f
                                                                                         : model.takeGain.load (std::memory_order_relaxed));
        const bool  monitor = model.monitor.load (std::memory_order_relaxed);
        const float ig      = model.inputGain.load (std::memory_order_relaxed);
        float ipk = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float t = to[i] * takeGainSmoothed.getNextValue();
            L[i] += t;
            R[i] += t;

            if (in != nullptr)
            {
                const float x = in[i] * ig;
                ipk = juce::jmax (ipk, std::abs (x));
                if (monitor) { L[i] += x; R[i] += x; }
            }
        }
        model.inputPeak.store (juce::jmax (ipk, model.inputPeak.load (std::memory_order_relaxed) * 0.9f), std::memory_order_relaxed);
    }

    // ---- bus routing: move selected insert feeds to their destination bus insert ----------
    const int routeCount = model.advanced.runtimeBusCount.load (std::memory_order_acquire);
    for (int bi = 0; bi < routeCount; ++bi)
    {
        if (! model.advanced.runtimeBusRouteEnabled[(size_t) bi].load (std::memory_order_relaxed)) continue;
        const int source = model.advanced.runtimeBusInput[(size_t) bi].load (std::memory_order_relaxed);
        const int destination = model.advanced.runtimeBusOutput[(size_t) bi].load (std::memory_order_relaxed);
        if (source <= 0 || source >= kNumInserts || destination < 0 || destination >= kNumInserts || source == destination) continue;
        const float gain = model.advanced.runtimeBusGain[(size_t) bi].load (std::memory_order_relaxed);
        auto* srcL = insertBuf[(size_t) source].getWritePointer (0);
        auto* srcR = insertBuf[(size_t) source].getWritePointer (1);
        auto* dstL = insertBuf[(size_t) destination].getWritePointer (0);
        auto* dstR = insertBuf[(size_t) destination].getWritePointer (1);
        for (int i = 0; i < n; ++i) { dstL[i] += srcL[i] * gain; dstR[i] += srcR[i] * gain; }
        juce::FloatVectorOperations::clear (srcL, n);
        juce::FloatVectorOperations::clear (srcR, n);
    }

    // ---- inserts 1..11: bus/insert effects -> fader -> Master --------------------------------
    float* ML = insertBuf[0].getWritePointer (0);
    float* MR = insertBuf[0].getWritePointer (1);

    for (int ins = 1; ins < kNumInserts; ++ins)
    {
        auto& st = model.inserts[(size_t) ins];
        float* L = insertBuf[(size_t) ins].getWritePointer (0);
        float* R = insertBuf[(size_t) ins].getWritePointer (1);

        // Bus sidechain ducking: source insert's pre-fader signal drives an envelope follower.
        // All configuration is published atomically by AdvancedWorkflowState.
        const int busCount = model.advanced.runtimeBusCount.load (std::memory_order_acquire);
        for (int bi = 0; bi < busCount; ++bi)
        {
            if (! model.advanced.runtimeBusEnabled[(size_t) bi].load (std::memory_order_relaxed)
                || model.advanced.runtimeBusOutput[(size_t) bi].load (std::memory_order_relaxed) != ins)
                continue;
            const int source = model.advanced.runtimeBusSource[(size_t) bi].load (std::memory_order_relaxed);
            if (source <= 0 || source >= kNumInserts || source == ins) continue;
            const float amount = model.advanced.runtimeBusAmount[(size_t) bi].load (std::memory_order_relaxed);
            const float* keyL = insertBuf[(size_t) source].getReadPointer (0);
            const float* keyR = insertBuf[(size_t) source].getReadPointer (1);
            float& envelope = sidechainEnvelope[(size_t) bi];
            const float attackMs = model.advanced.runtimeBusAttack[(size_t) bi].load (std::memory_order_relaxed);
            const float releaseMs = model.advanced.runtimeBusRelease[(size_t) bi].load (std::memory_order_relaxed);
            const float attackCoeff = std::exp (-1.0f / (juce::jmax (0.1f, attackMs) * 0.001f * (float) sampleRate));
            const float releaseCoeff = std::exp (-1.0f / (juce::jmax (5.0f, releaseMs) * 0.001f * (float) sampleRate));
            const float thresholdDb = model.advanced.runtimeBusThreshold[(size_t) bi].load (std::memory_order_relaxed);
            const float ratio = model.advanced.runtimeBusRatio[(size_t) bi].load (std::memory_order_relaxed);
            const float kneeDb = model.advanced.runtimeBusKnee[(size_t) bi].load (std::memory_order_relaxed);
            for (int i = 0; i < n; ++i)
            {
                const float detector = juce::jmax (std::abs (keyL[i]), std::abs (keyR[i]));
                envelope = detector > envelope ? attackCoeff * envelope + (1.0f - attackCoeff) * detector
                                                : releaseCoeff * envelope + (1.0f - releaseCoeff) * detector;
                const float levelDb = juce::Decibels::gainToDecibels (juce::jmax (1.0e-6f, envelope));
                const float over = levelDb - thresholdDb;
                float compressedDb = 0.0f;
                if (kneeDb > 0.0f && over > -0.5f * kneeDb && over < 0.5f * kneeDb)
                {
                    const float x = over + 0.5f * kneeDb;
                    compressedDb = (1.0f / juce::jmax (1.0f, ratio) - 1.0f) * x * x / (2.0f * kneeDb);
                }
                else if (over >= 0.5f * kneeDb)
                    compressedDb = (1.0f / juce::jmax (1.0f, ratio) - 1.0f) * over;
                const float amountDb = compressedDb * amount;
                const float reduction = juce::Decibels::decibelsToGain (amountDb);
                L[i] *= reduction; R[i] *= reduction;
            }
        }

        runSlots (ins, L, R, n);
        plugins.processEffect (ins, L, R, n);

        insertGain[(size_t) ins].setTargetValue (st.mute.load (std::memory_order_relaxed) ? 0.0f
                                                                                         : st.gain.load (std::memory_order_relaxed));
        float pk = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float g = insertGain[(size_t) ins].getNextValue();
            L[i] *= g;  R[i] *= g;
            pk = juce::jmax (pk, std::abs (L[i]), std::abs (R[i]));
            ML[i] += L[i];
            MR[i] += R[i];
        }
        st.peak.store (juce::jmax (pk, st.peak.load (std::memory_order_relaxed) * 0.9f), std::memory_order_relaxed);
    }

    // ---- Master: effect slots -> fader -> soft clip -----------------------------------------
    runSlots (0, ML, MR, n);
    plugins.processEffect (0, ML, MR, n);

    auto& master = model.inserts[0];
    insertGain[0].setTargetValue (master.mute.load (std::memory_order_relaxed) ? 0.0f
                                                                              : master.gain.load (std::memory_order_relaxed));
    const float threshold = juce::Decibels::decibelsToGain (model.masterThresholdDb.load (std::memory_order_relaxed));
    const float ceiling = juce::Decibels::decibelsToGain (model.masterCeilingDb.load (std::memory_order_relaxed));
    const float ratio = juce::jlimit (1.0f, 20.0f, model.masterRatio.load (std::memory_order_relaxed));
    const float drive = juce::jlimit (0.25f, 8.0f, model.masterSaturation.load (std::memory_order_relaxed));
    const float attack = std::exp (-1.0f / (0.010f * (float) sampleRate));
    const float release = std::exp (-1.0f / (0.120f * (float) sampleRate));
    float mpk = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float g = insertGain[0].getNextValue();
        float l = ML[i] * g, r = MR[i] * g;
        const float al = std::abs (l), ar = std::abs (r);
        masterEnvelopeL = al > masterEnvelopeL ? attack * masterEnvelopeL + (1.0f - attack) * al
                                                 : release * masterEnvelopeL + (1.0f - release) * al;
        masterEnvelopeR = ar > masterEnvelopeR ? attack * masterEnvelopeR + (1.0f - attack) * ar
                                                 : release * masterEnvelopeR + (1.0f - release) * ar;
        auto compressorGain = [threshold, ratio] (float env)
        {
            if (env <= threshold || env < 1.0e-6f) return 1.0f;
            const float compressed = threshold + (env - threshold) / ratio;
            return compressed / env;
        };
        l *= compressorGain (masterEnvelopeL);
        r *= compressorGain (masterEnvelopeR);
        l = std::tanh (l * drive) / drive;
        r = std::tanh (r * drive) / drive;
        ML[i] = juce::jlimit (-ceiling, ceiling, l);
        MR[i] = juce::jlimit (-ceiling, ceiling, r);
        mpk = juce::jmax (mpk, std::abs (ML[i]), std::abs (MR[i]));
    }
    master.peak.store (juce::jmax (mpk, master.peak.load (std::memory_order_relaxed) * 0.9f), std::memory_order_relaxed);
}

bool AudioEngine::saveTake (const juce::File& file) const
{
    const int len = model.takeLength.load();
    if (len <= 0 || model.recording.load()) return false;

    // Select the writer from the extension so the same recorded take can be
    // delivered as WAV, AIFF, FLAC or Ogg Vorbis when the JUCE format is enabled.
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    auto* format = formats.findFormatForFileExtension (file.getFileExtension());
    if (format == nullptr) return false;

    file.deleteFile();
    std::unique_ptr<juce::FileOutputStream> stream (file.createOutputStream());
    if (stream == nullptr || ! stream->openedOk()) return false;

    std::unique_ptr<juce::AudioFormatWriter> writer (
        format->createWriterFor (stream.get(), model.sampleRate.load(), 1, 24, {}, 0));
    if (writer == nullptr) return false;

    stream.release(); // writer owns the stream after successful construction
    return writer->writeFromAudioSampleBuffer (takeBuf, 0, len);
}
} // namespace daw
