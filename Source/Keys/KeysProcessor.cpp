// My Orchestra KEYS — à mettre dans le slot MIDI FX de la piste de cordes.
// Il laisse passer les notes sans rien changer, et les montre à My Orchestra (même piste).
#include <juce_audio_utils/juce_audio_utils.h>
#include "../KeysLink.h"

class KeysProcessor : public juce::AudioProcessor
{
public:
    KeysProcessor()
        : AudioProcessor (BusesProperties()),
          apvts (*this, nullptr, "MYORCHKEYS", { std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "link", 1 }, "Link",
                                                   juce::StringArray { "A", "B", "C", "D" }, 0) })
    {
        linkParam = apvts.getRawParameterValue ("link");
    }

    const juce::String getName() const override { return "My Orchestra KEYS"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return true; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override { return true; }

    void prepareToPlay (double, int) override { link.open (juce::roundToInt (linkParam->load())); }
    void releaseResources() override {}

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        buffer.clear();
        link.open (juce::roundToInt (linkParam->load()));
        for (const auto meta : midi)
        {
            const auto m = meta.getMessage();
            if (m.isNoteOn()) link.push (meta.samplePosition, m.getNoteNumber(), m.getVelocity(), true);
            else if (m.isNoteOff()) link.push (meta.samplePosition, m.getNoteNumber(), 0, false);
            else if (m.isAllNotesOff() || m.isAllSoundOff()) for (int n = 0; n < 128; ++n) link.push (meta.samplePosition, n, 0, false);
        }
        link.beat();   // les notes continuent vers l'instrument, sans changement
    }

    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override { return new juce::GenericAudioProcessorEditor (*this); }

    void getStateInformation (juce::MemoryBlock& d) override { if (auto x = apvts.copyState().createXml()) copyXmlToBinary (*x, d); }
    void setStateInformation (const void* data, int size) override
    {
        if (auto x = getXmlFromBinary (data, size)) if (x->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*x));
    }

private:
    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float>* linkParam = nullptr;
    mokeys::Link link;
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KeysProcessor(); }
