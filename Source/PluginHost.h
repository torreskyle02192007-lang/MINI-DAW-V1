#pragma once
#include "Common.h"
#include <mutex>

namespace daw
{
/**
    VST3 host service. Audio effects are hosted on mixer inserts; zero-input VST3
    instruments are hosted on the Bass channel and receive sequencer MIDI.

    Plugin instances are prepared and created on the message thread. The audio
    callback uses try-locks only, so plugin scanning/loading can never block audio.
*/
class PluginHost
{
public:
    static constexpr int numEffectSlots = kNumInserts; // one VST3 effect slot for every mixer insert, including Master

    PluginHost()
    {
        formats.addDefaultFormats();
    }

    bool scanVST3 (juce::String& report)
    {
        const juce::ScopedLock lock (descriptionLock);
        int before = knownPlugins.getNumTypes();
        for (int i = 0; i < formats.getNumFormats(); ++i)
        {
            auto* format = formats.getFormat (i);
            if (format == nullptr || ! format->getName().containsIgnoreCase ("VST3"))
                continue;

            auto paths = format->getDefaultLocationsToSearch();
           #if JUCE_WINDOWS
            paths.add (juce::File ("C:/Program Files/Common Files/VST3"));
            paths.add (juce::File ("C:/Program Files (x86)/Common Files/VST3"));
           #endif
            auto dataFolder = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("MiniDAW");
            dataFolder.createDirectory();
            juce::PluginDirectoryScanner scanner (knownPlugins, *format, paths, true,
                                                   dataFolder.getChildFile ("deadMansPedal.txt"), true);
            juce::String name;
            while (scanner.scanNextFile (false, name)) {}
        }
        const int after = knownPlugins.getNumTypes();
        report = "VST3 scan complete. " + juce::String (after - before)
               + " new plugin(s), " + juce::String (after) + " available.";
        return after > 0;
    }

    bool scanVST3Folder (const juce::File& folder, juce::String& report)
    {
        if (! folder.exists()) { report = "The dropped VST3 path does not exist."; return false; }
        const juce::ScopedLock lock (descriptionLock);
        const int before = knownPlugins.getNumTypes();
        for (int i = 0; i < formats.getNumFormats(); ++i)
        {
            auto* format = formats.getFormat (i);
            if (format == nullptr || ! format->getName().containsIgnoreCase ("VST3")) continue;
            juce::FileSearchPath paths;
            paths.add (folder.hasFileExtension ("vst3") ? folder.getParentDirectory() : (folder.isDirectory() ? folder : folder.getParentDirectory()));
            auto dataFolder = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("MiniDAW");
            dataFolder.createDirectory();
            juce::PluginDirectoryScanner scanner (knownPlugins, *format, paths, true,
                dataFolder.getChildFile ("deadMansPedal.txt"), true);
            juce::String name; while (scanner.scanNextFile (false, name)) {}
        }
        const int added = knownPlugins.getNumTypes() - before;
        report = "Dropped VST3 scan: " + juce::String (added) + " new plugin(s).";
        return added > 0;
    }

    bool savePreset (int mixerInsert, const juce::File& file) const
    {
        const Slot& slot = mixerInsert < 0 ? instrument : effects[(size_t) juce::jlimit (0, numEffectSlots - 1, mixerInsert)];
        const std::lock_guard<std::mutex> lock (slot.mutex);
        if (slot.processor == nullptr) return false;
        juce::XmlElement root ("MiniDAWPluginPreset");
        root.setAttribute ("plugin", slot.name);
        juce::MemoryBlock state; slot.processor->getStateInformation (state);
        if (state.getSize() > 0) root.createNewChildElement ("StateData")->addTextElement (state.toBase64Encoding());
        auto params = slot.processor->getParameters();
        for (int i = 0; i < params.size(); ++i)
        {
            auto* p = root.createNewChildElement ("Parameter");
            p->setAttribute ("index", i); p->setAttribute ("value", (double) params.getUnchecked (i)->getValue());
        }
        return file.replaceWithText (root.toString());
    }

    bool loadPreset (int mixerInsert, const juce::File& file, juce::String& error)
    {
        auto xml = juce::XmlDocument::parse (file);
        if (xml == nullptr || ! xml->hasTagName ("MiniDAWPluginPreset")) { error = "Invalid MiniDAW plugin preset."; return false; }
        Slot& slot = mixerInsert < 0 ? instrument : effects[(size_t) juce::jlimit (0, numEffectSlots - 1, mixerInsert)];
        const std::lock_guard<std::mutex> lock (slot.mutex);
        if (slot.processor == nullptr) { error = "Load the matching plugin before applying its preset."; return false; }
        if (slot.name != xml->getStringAttribute ("plugin")) { error = "This preset belongs to " + xml->getStringAttribute ("plugin") + "."; return false; }
        if (auto* blob = xml->getChildByName ("StateData"))
        {
            juce::MemoryBlock state;
            if (state.fromBase64Encoding (blob->getAllSubText()))
                slot.processor->setStateInformation (state.getData(), (int) state.getSize());
        }
        else
        {
            auto params = slot.processor->getParameters();
            for (auto* value : xml->getChildWithTagNameIterator ("Parameter"))
            {
                const int index = value->getIntAttribute ("index", -1);
                if (juce::isPositiveAndBelow (index, params.size()))
                    params.getUnchecked (index)->setValueNotifyingHost ((float) juce::jlimit (0.0, 1.0, value->getDoubleAttribute ("value")));
            }
        }
        return true;
    }

    juce::Array<juce::PluginDescription> getDescriptions() const
    {
        const juce::ScopedLock lock (descriptionLock);
        return knownPlugins.getTypes();
    }

    bool load (const juce::PluginDescription& description, int mixerInsert,
               double sampleRate, int blockSize, juce::String& error)
    {
        auto instance = formats.createPluginInstance (description, sampleRate, blockSize, error);
        if (instance == nullptr) return false;

        const int inputs = instance->getTotalNumInputChannels();
        const int outputs = instance->getTotalNumOutputChannels();
        instance->setRateAndBufferSizeDetails (sampleRate, blockSize);
        instance->prepareToPlay (sampleRate, blockSize);

        if (inputs == 0 && outputs >= 1 && outputs <= 2)
        {
            const std::lock_guard<std::mutex> lock (instrument.mutex);
            instrument.processor = std::move (instance);
            instrument.channelCount = outputs;
            instrument.scratch.setSize (outputs, blockSize);
            instrument.name = description.name;
            instrument.enabled = true;
            return true;
        }

        if (inputs > 0 && inputs == outputs && inputs <= 2)
        {
            auto& slot = effects[(size_t) juce::jlimit (0, numEffectSlots - 1, mixerInsert)];
            const std::lock_guard<std::mutex> lock (slot.mutex);
            slot.processor = std::move (instance);
            slot.channelCount = outputs;
            slot.scratch.setSize (outputs, blockSize);
            slot.midi.ensureSize (1024);
            slot.name = description.name;
            slot.enabled = true;
            return true;
        }

        error = "Unsupported VST3 bus layout. This host currently supports mono/stereo instruments and matching mono/stereo effects.";
        return false;
    }

    void unload (int mixerInsert)
    {
        if (mixerInsert < 0)
        {
            const std::lock_guard<std::mutex> lock (instrument.mutex);
            instrument.processor.reset(); instrument.name.clear(); instrument.enabled = false;
            return;
        }
        auto& slot = effects[(size_t) juce::jlimit (0, numEffectSlots - 1, mixerInsert)];
        const std::lock_guard<std::mutex> lock (slot.mutex);
        slot.processor.reset(); slot.name.clear(); slot.enabled = false;
    }

    juce::String getLoadedName (int mixerInsert) const
    {
        if (mixerInsert < 0)
        {
            const std::lock_guard<std::mutex> lock (instrument.mutex);
            return instrument.name;
        }
        const auto& slot = effects[(size_t) juce::jlimit (0, numEffectSlots - 1, mixerInsert)];
        const std::lock_guard<std::mutex> lock (slot.mutex);
        return slot.name;
    }


    juce::AudioProcessorEditor* createEditor (int mixerInsert)
    {
        if (mixerInsert < 0)
        {
            const std::lock_guard<std::mutex> lock (instrument.mutex);
            return instrument.processor != nullptr ? instrument.processor->createEditorIfNeeded() : nullptr;
        }
        auto& slot = effects[(size_t) juce::jlimit (0, numEffectSlots - 1, mixerInsert)];
        const std::lock_guard<std::mutex> lock (slot.mutex);
        return slot.processor != nullptr ? slot.processor->createEditorIfNeeded() : nullptr;
    }

    int getParameterCount (int mixerInsert) const noexcept
    {
        const Slot& slot = mixerInsert < 0 ? instrument : effects[(size_t) juce::jlimit (0, numEffectSlots - 1, mixerInsert)];
        std::unique_lock<std::mutex> lock (slot.mutex, std::try_to_lock);
        return lock.owns_lock() && slot.processor != nullptr ? slot.processor->getParameters().size() : 0;
    }

    bool setParameterValue (int mixerInsert, int parameterIndex, float normalized) noexcept
    {
        Slot& slot = mixerInsert < 0 ? instrument : effects[(size_t) juce::jlimit (0, numEffectSlots - 1, mixerInsert)];
        std::unique_lock<std::mutex> lock (slot.mutex, std::try_to_lock);
        if (! lock.owns_lock() || slot.processor == nullptr) return false;
        auto params = slot.processor->getParameters();
        if (! juce::isPositiveAndBelow (parameterIndex, params.size())) return false;
        params.getUnchecked (parameterIndex)->setValue (juce::jlimit (0.0f, 1.0f, normalized));
        return true;
    }

    int getLatencySamples (int mixerInsert) const noexcept
    {
        const Slot& slot = effects[(size_t) juce::jlimit (0, numEffectSlots - 1, mixerInsert)];
        std::unique_lock<std::mutex> lock (slot.mutex, std::try_to_lock);
        return lock.owns_lock() && slot.processor != nullptr ? juce::jmax (0, slot.processor->getLatencySamples()) : 0;
    }

    void prepare (double sampleRate, int blockSize)
    {
        for (auto& slot : effects) prepareSlot (slot, sampleRate, blockSize);
        prepareSlot (instrument, sampleRate, blockSize);
    }

    void processEffect (int mixerInsert, float* left, float* right, int samples) noexcept
    {
        auto& slot = effects[(size_t) juce::jlimit (0, numEffectSlots - 1, mixerInsert)];
        std::unique_lock<std::mutex> lock (slot.mutex, std::try_to_lock);
        if (! lock.owns_lock() || ! slot.enabled || slot.processor == nullptr) return;
        auto& buffer = slot.scratch;
        if (buffer.getNumSamples() < samples || buffer.getNumChannels() < slot.channelCount) return;
        slot.midi.clear();
        if (slot.channelCount == 1)
        {
            for (int i = 0; i < samples; ++i) buffer.setSample (0, i, 0.5f * (left[i] + right[i]));
            try { slot.processor->processBlock (buffer, slot.midi); } catch (...) { slot.enabled = false; return; }
            juce::FloatVectorOperations::copy (left, buffer.getReadPointer (0), samples);
            juce::FloatVectorOperations::copy (right, buffer.getReadPointer (0), samples);
        }
        else
        {
            juce::FloatVectorOperations::copy (buffer.getWritePointer (0), left, samples);
            juce::FloatVectorOperations::copy (buffer.getWritePointer (1), right, samples);
            try { slot.processor->processBlock (buffer, slot.midi); } catch (...) { slot.enabled = false; return; }
            juce::FloatVectorOperations::copy (left, buffer.getReadPointer (0), samples);
            juce::FloatVectorOperations::copy (right, buffer.getReadPointer (1), samples);
        }
    }

    void processInstrument (float* left, float* right, int samples, juce::MidiBuffer& midi) noexcept
    {
        std::unique_lock<std::mutex> lock (instrument.mutex, std::try_to_lock);
        if (! lock.owns_lock() || ! instrument.enabled || instrument.processor == nullptr) return;
        auto& buffer = instrument.scratch;
        if (buffer.getNumSamples() < samples || buffer.getNumChannels() < instrument.channelCount) return;
        buffer.clear();
        try { instrument.processor->processBlock (buffer, midi); } catch (...) { instrument.enabled = false; return; }
        juce::FloatVectorOperations::add (left, buffer.getReadPointer (0), samples);
        juce::FloatVectorOperations::add (right, buffer.getReadPointer (instrument.channelCount > 1 ? 1 : 0), samples);
    }

    void appendParameterState (juce::XmlElement& root) const
    {
        auto saveSlot = [&root] (const Slot& slot, int index)
        {
            const std::lock_guard<std::mutex> lock (slot.mutex);
            if (slot.processor == nullptr) return;
            auto* node = root.createNewChildElement ("PluginParameters");
            node->setAttribute ("insert", index);
            node->setAttribute ("plugin", slot.name);
            auto parameters = slot.processor->getParameters();
            for (int p = 0; p < parameters.size(); ++p)
            {
                auto* value = node->createNewChildElement ("Parameter");
                value->setAttribute ("index", p);
                value->setAttribute ("value", (double) parameters.getUnchecked (p)->getValue());
            }

            // Store the processor's opaque state blob as well as generic parameter values.
            // This preserves plug-in-specific state such as wavetable selection, envelopes,
            // modulation matrices and other data not exposed through AudioProcessorParameter.
            juce::MemoryBlock state;
            slot.processor->getStateInformation (state);
            if (state.getSize() > 0)
            {
                auto* blob = node->createNewChildElement ("StateData");
                blob->addTextElement (state.toBase64Encoding());
            }
        };
        saveSlot (instrument, -1);
        for (int i = 0; i < (int) effects.size(); ++i) saveSlot (effects[(size_t) i], i);
    }

    void restoreParameterState (const juce::XmlElement& root)
    {
        for (auto* node : root.getChildWithTagNameIterator ("PluginParameters"))
        {
            const int index = node->getIntAttribute ("insert", -2);
            Slot* slot = index < 0 ? &instrument
                                   : (juce::isPositiveAndBelow (index, (int) effects.size()) ? &effects[(size_t) index] : nullptr);
            if (slot == nullptr) continue;
            const std::lock_guard<std::mutex> lock (slot->mutex);
            if (slot->processor == nullptr || slot->name != node->getStringAttribute ("plugin")) continue;
            // Prefer the complete plug-in state when available. Legacy projects only contain
            // Parameter children, so retain the normalized-parameter fallback for compatibility.
            if (auto* blob = node->getChildByName ("StateData"))
            {
                juce::MemoryBlock state;
                if (state.fromBase64Encoding (blob->getAllSubText()))
                    slot->processor->setStateInformation (state.getData(), (int) state.getSize());
            }
            else
            {
                auto parameters = slot->processor->getParameters();
                for (auto* value : node->getChildWithTagNameIterator ("Parameter"))
                {
                    const int p = value->getIntAttribute ("index", -1);
                    if (juce::isPositiveAndBelow (p, parameters.size()))
                        parameters.getUnchecked (p)->setValueNotifyingHost ((float) juce::jlimit (0.0, 1.0, value->getDoubleAttribute ("value")));
                }
            }
        }
    }

private:
    struct Slot
    {
        mutable std::mutex mutex;
        std::unique_ptr<juce::AudioPluginInstance> processor;
        juce::AudioBuffer<float> scratch;
        juce::MidiBuffer midi;
        juce::String name;
        bool enabled = false;
        int channelCount = 2;
    };

    static void prepareSlot (Slot& slot, double sampleRate, int blockSize)
    {
        const std::lock_guard<std::mutex> lock (slot.mutex);
        if (slot.processor != nullptr)
        {
            slot.processor->releaseResources();
            slot.channelCount = juce::jmax (1, slot.processor->getTotalNumOutputChannels());
            slot.scratch.setSize (slot.channelCount, blockSize);
            slot.midi.ensureSize (1024);
            slot.processor->setRateAndBufferSizeDetails (sampleRate, blockSize);
            slot.processor->prepareToPlay (sampleRate, blockSize);
        }
    }

    juce::AudioPluginFormatManager formats;
    juce::KnownPluginList knownPlugins;
    mutable juce::CriticalSection descriptionLock;
    std::array<Slot, numEffectSlots> effects;
    Slot instrument;
};
} // namespace daw
