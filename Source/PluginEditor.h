#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

struct MOFonts
{
    juce::Typeface::Ptr title, titleItalic, ui, uiSemi;
    MOFonts();
    juce::Font make (const juce::Typeface::Ptr& tf, float h, float kern = 0.0f) const;
};

//==============================================================================
class OrchestraKnob : public juce::Slider
{
public:
    OrchestraKnob (const juce::Image& knobImage, bool big);
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    float ledAlpha = 1.0f;
private:
    juce::Image img; bool large;
};

//==============================================================================
class MorePanel : public juce::Component
{
public:
    explicit MorePanel (const MOFonts& f);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    std::function<void()> onClose;
private:
    const MOFonts& fonts;
    struct Card { const char* name; const char* desc; juce::Image img; juce::Rectangle<float> r; };
    std::vector<Card> cards;
    juce::Rectangle<float> panel, closeBtn;
    int hover = -1;
};

//==============================================================================
// Édition d'essai : ce que fait l'essai, et comment avoir la version complète
class TrialPanel : public juce::Component
{
public:
    TrialPanel (const MOFonts& f, MyOrchestraProcessor& p);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    std::function<void()> onClose;
private:
    const MOFonts& fonts; MyOrchestraProcessor& proc;
    juce::Rectangle<float> panel { 250.0f, 160.0f, 620.0f, 360.0f }, closeBtn, buyBtn;
};

struct Realism { float score = 100.0f; juce::String tip; };
Realism computeRealism (const juce::AudioProcessorValueTreeState&);

//==============================================================================
class MyOrchestraEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MyOrchestraEditor (MyOrchestraProcessor&);
    ~MyOrchestraEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;

    // tests
    void advanceForTests (float seconds, bool live);
    void tickForTests (float dt, bool live);
    void showMoreForTests() { more.setVisible (true); more.toFront (false); }
    void showTrialForTests() { trialPanel.setVisible (true); trialPanel.toFront (false); }
    void setPage (int p);

private:
    void timerCallback() override;
    void step (float dt);
    void drawStage (juce::Graphics&);
    void drawLabels (juce::Graphics&);
    juce::String stageLabel() const;

    MyOrchestraProcessor& proc;
    MOFonts fonts;
    juce::Image chassis, stage, knobImg, legatoImg;
    std::vector<std::unique_ptr<OrchestraKnob>> knobs, pageKnobs;
    int page = 0;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> attachments;
    MorePanel more;
    TrialPanel trialPanel;

    float anim = 0.0f;          // 0 = à l'arrêt, 1 = en lecture (fondu)
    double t = 0.0;             // horloge des animations
    double lastTick = 0.0;
    float meter[16] {};
    bool forcedLive = false, testMode = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MyOrchestraEditor)
};
