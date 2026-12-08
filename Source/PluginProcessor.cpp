#include "PluginProcessor.h"
#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;

namespace
{
struct PageParam { const char* id; const char* name; float def; };
const PageParam kPage[15] = {
    { "glide", "Glide Speed", 0.5f }, { "swelldepth", "Swell Depth", 0.6f }, { "swelltime", "Swell Time", 0.5f },
    { "vibdelay", "Vibrato Delay", 0.5f }, { "vibspeed", "Vibrato Speed", 0.45f }, { "dynamics", "Dynamics", 0.5f },
    { "position", "Position", 0.5f }, { "depth", "Depth", 0.35f }, { "width", "Width", 0.7f },
    { "humanize", "Humanize", 0.5f }, { "life", "Life", 0.5f },
    { "body", "Body", 0.3f }, { "warmth", "Warmth", 0.5f }, { "air", "Air", 0.4f }, { "smooth", "Smooth", 0.35f } };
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
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "keyslink", 3 }, "Keys Link", juce::StringArray { "A", "B", "C", "D" }, 0));
    for (const auto& x : kPage)
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { x.id, 3 }, x.name, juce::NormalisableRange<float> (0.0f, 1.0f), x.def, pct));
    return layout;
}

MyOrchestraProcessor::MyOrchestraProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MYORCHESTRA", createLayout())
{
    for (int i = 0; i < 11; ++i) p[i] = apvts.getRawParameterValue (kIds[i]);
    for (int i = 0; i < 15; ++i) q[i] = apvts.getRawParameterValue (kPage[i].id);
    if (isTrial) { trial.load(); refreshDemo(); }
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
    float* dst[15] = { &r.glide, &r.swellDepth, &r.swellTime, &r.vibDelay, &r.vibSpeed, &r.dynamics,
                       &r.position, &r.depth, &r.width, &r.humanize, &r.life, &r.body, &r.warmth, &r.air, &r.smooth };
    for (int i = 0; i < 15; ++i) *dst[i] = q[i]->load();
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
    // ... ou envoyées par My Orchestra KEYS (slot MIDI FX de la même piste dans Logic)
    keys.open (juce::roundToInt (apvts.getRawParameterValue ("keyslink")->load()));
    keys.pull ([this, n] (const mokeys::Event& e)
    {
        midiEvents.push_back ({ juce::jlimit (0, n - 1, (int) e.offset), (int) e.note, (int) e.vel, e.on != 0 });
    });
    const auto hb = keys.heartbeat();
    beatQuiet = hb != lastBeat ? 0 : juce::jmin (beatQuiet + n, 1 << 30); lastBeat = hb;
    std::stable_sort (midiEvents.begin(), midiEvents.end(), [] (const mo::MidiNote& a, const mo::MidiNote& b) { return a.pos < b.pos; });
    engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n, midiEvents);

    // édition d'essai : silence après 4 jours ; avant, le son se coupe 3 s toutes les 45 s (avec un petit fondu)
    if (isTrial)
    {
        const double sr = juce::jmax (8000.0, getSampleRate());
        if ((demoCheck += n) > (int) (sr * 5.0)) { demoCheck = 0; refreshDemo(); }
        if (demoExpired.load()) buffer.clear();
        else
        {
            const double period = 45.0, gap = 3.0, ramp = 0.04;
            const float stepG = (float) (1.0 / (ramp * sr));
            auto* l = buffer.getWritePointer (0); auto* r = buffer.getWritePointer (1);
            for (int i = 0; i < n; ++i)
            {
                const float target = std::fmod (demoClock, period) > period - gap ? 0.0f : 1.0f;
                demoGain += target > demoGain ? juce::jmin (stepG, target - demoGain) : -juce::jmin (stepG, demoGain - target);
                l[i] *= demoGain; r[i] *= demoGain;
                demoClock += 1.0 / sr;
            }
        }
    }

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
