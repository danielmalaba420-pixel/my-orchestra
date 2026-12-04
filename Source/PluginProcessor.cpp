#include "PluginProcessor.h"
#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;

namespace
{
const char* const kIds[11] = { "section", "breath", "vibrato", "hall", "tone", "bow", "mix", "ensemble", "legato", "preset", "swell" };

struct Preset { const char* name; float section, breath, vibrato, hall, tone, bow; int ensemble; };
const Preset kPresets[] = {
    { "CINEMATIC HALL", 0.70f, 0.55f, 0.40f, 0.65f, 0.50f, 0.25f, 2 },
    { "WARM CHAMBER",   0.50f, 0.45f, 0.35f, 0.40f, 0.35f, 0.20f, 1 },
    { "EPIC SCORE",     0.90f, 0.40f, 0.45f, 0.80f, 0.60f, 0.35f, 2 },
    { "INTIMATE ROOM",  0.30f, 0.60f, 0.30f, 0.25f, 0.45f, 0.30f, 0 },
};
}

const juce::StringArray& MyOrchestraProcessor::presetNames()
{
    static const juce::StringArray names { "CINEMATIC HALL", "WARM CHAMBER", "EPIC SCORE", "INTIMATE ROOM" };
    return names;
}

APVTS::ParameterLayout MyOrchestraProcessor::createLayout()
{
    APVTS::ParameterLayout layout;
    auto pct = juce::AudioParameterFloatAttributes().withStringFromValueFunction (
        [] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; });
    auto add = [&] (const char* id, const char* name, float def)
    { layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (0.0f, 1.0f), def, pct)); };
    add ("section", "Section", 0.70f);
    add ("breath", "Breath", 0.55f);
    add ("vibrato", "Vibrato", 0.40f);
    add ("hall", "Hall", 0.65f);
    add ("tone", "Tone", 0.50f);
    add ("bow", "Bow", 0.25f);
    add ("mix", "Mix", 1.0f);
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "ensemble", 1 }, "Ensemble",
                                                              juce::StringArray { "Quartet 4", "Chamber 12", "Symphonic 30" }, 2));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "legato", 2 }, "Legato", juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f, pct));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "swell", 2 }, "Swell", false));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "preset", 1 }, "Preset", presetNames(), 0));
    return layout;
}

MyOrchestraProcessor::MyOrchestraProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MYORCHESTRA", createLayout())
{
    for (int i = 0; i < 11; ++i) p[i] = apvts.getRawParameterValue (kIds[i]);
}

bool MyOrchestraProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo()) return false;
    return in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono();
}

mo::Params MyOrchestraProcessor::readParams() const
{
    mo::Params r;
    r.section = p[0]->load(); r.breath = p[1]->load(); r.vibrato = p[2]->load();
    r.hall = p[3]->load(); r.tone = p[4]->load(); r.bow = p[5]->load(); r.mix = p[6]->load();
    r.ensemble = juce::jlimit (0, 2, juce::roundToInt (p[7]->load()));
    r.legato = p[8]->load();
    r.swell = p[10]->load() > 0.5f;
    return r;
}

void MyOrchestraProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    midiEvents.reserve (512);
    engine.prepare (sampleRate, juce::jmax (samplesPerBlock, 512));
    engine.setParams (readParams(), true);
    lastLatency = engine.latency();
    setLatencySamples (lastLatency);
}

void MyOrchestraProcessor::setParam (const char* id, float value)
{
    if (auto* prm = apvts.getParameter (id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (value));
        prm->endChangeGesture();
    }
}

void MyOrchestraProcessor::applyPreset (int index)
{
    index = juce::jlimit (0, (int) std::size (kPresets) - 1, index);
    const auto& pr = kPresets[index];
    setParam ("preset", (float) index);
    setParam ("section", pr.section); setParam ("breath", pr.breath); setParam ("vibrato", pr.vibrato);
    setParam ("hall", pr.hall); setParam ("tone", pr.tone); setParam ("bow", pr.bow);
    setParam ("ensemble", (float) pr.ensemble);
}

void MyOrchestraProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || n == 0) return;
    if (getMainBusNumInputChannels() == 1) buffer.copyFrom (1, 0, buffer, 0, 0, n);

    // le son entre-t-il ? (pour animer l'orchestre aussi quand on joue en direct)
    const float inMag = buffer.getMagnitude (0, n);
    quietSamples = inMag > 1.0e-3f ? 0 : juce::jmin (quietSamples + n, 1 << 30);

    engine.setParams (readParams());
    const int lat = engine.latency();
    if (lat != lastLatency) { lastLatency = lat; setLatencySamples (lat); }
    // les touches jouées (note exacte + force de frappe), quand Logic envoie le MIDI au plugin
    midiEvents.clear();
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn()) midiEvents.push_back ({ meta.samplePosition, m.getNoteNumber(), m.getVelocity(), true });
        else if (m.isNoteOff()) midiEvents.push_back ({ meta.samplePosition, m.getNoteNumber(), 0, false });
    }
    engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n, midiEvents);

    bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition()) playing = pos->getIsPlaying();
    animating = playing || quietSamples < (int) (getSampleRate() * 0.6);

    const float out = juce::jmax (buffer.getMagnitude (0, 0, n), buffer.getMagnitude (1, 0, n));
    const float prev = level.load();
    level = out > prev ? out : prev * 0.92f;
}

void MyOrchestraProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, destData);
}

void MyOrchestraProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* MyOrchestraProcessor::createEditor() { return new MyOrchestraEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MyOrchestraProcessor(); }
