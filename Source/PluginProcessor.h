#pragma once
#include "KeysLink.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include "Engine/OrchestraEngine.h"
#include "Trial.h"

#ifndef MO_TRIAL
 #define MO_TRIAL 0
#endif

class MyOrchestraProcessor : public juce::AudioProcessor
{
public:
    MyOrchestraProcessor();
    ~MyOrchestraProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "My Orchestra"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static const juce::StringArray& presetNames();
    void applyPreset (int index);
    void setParam (const char* id, float value);

    // pour l'interface
    bool isAnimating() const { return animating.load(); }
    float getLevel() const { return level.load(); }

    // Édition d'essai (compilée avec MO_TRIAL=1) : le son se coupe 3 s toutes les 45 s, et se tait après 4 jours
    static constexpr bool isTrial = MO_TRIAL != 0;
    std::atomic<bool> demoExpired { false };
    std::atomic<float> demoDaysLeft { 4.0f };
    void refreshDemo() { if (! isTrial) return; demoDaysLeft = (float) trial.daysLeft(); demoExpired = trial.expired(); }

    juce::AudioProcessorValueTreeState apvts;
    const mo::Engine& getEngine() const { return engine; }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    mo::Params readParams() const;

    mo::Engine engine;
    std::atomic<float>* p[11] {};
    std::atomic<float>* q[15] {};
    std::vector<mo::MidiNote> midiEvents;
    mokeys::Link keys;
    uint64_t lastBeat = 0; int beatQuiet = 1 << 30;
public:
    bool keysConnected() const { return beatQuiet < 96000; }
private:
    std::atomic<bool> animating { false };
    std::atomic<float> level { 0.0f };
    int quietSamples = 1 << 30;
    int lastLatency = -1;
    mo::Trial trial;
    double demoClock = 0.0; float demoGain = 1.0f; int demoCheck = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MyOrchestraProcessor)
};
