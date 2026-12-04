#include "PluginEditor.h"
#include <BinaryData.h>

namespace
{
const juce::Colour kGold (0xfff3c873), kIvory (0xfff6ead2), kSand (0xffe6c9a0), kAmber (0xffffb347),
                   kLedA (0xffffcf5a), kLedB (0xffff7a2f), kLedC (0xffff2f6d), kDim (0xff8a7462);
const juce::Rectangle<float> kWindow (236.0f, 84.0f, 648.0f, 436.0f);
const juce::Rectangle<float> kMoreBtn (410.0f, 18.0f, 196.0f, 28.0f);
const juce::Rectangle<float> kLcd (796.0f, 13.0f, 262.0f, 38.0f);
const juce::Rectangle<float> kPrev (802.0f, 17.0f, 30.0f, 30.0f), kNext (1022.0f, 17.0f, 30.0f, 30.0f);
const juce::Rectangle<float> kMeter (544.0f, 590.0f, 150.0f, 46.0f);
const juce::Rectangle<float> kSwell (940.0f, 562.0f, 100.0f, 100.0f);
const char* const kTikTok = "https://www.tiktok.com/@danielmalaba420";

struct KnobDef { const char* id; const char* label; float cx, cy; bool big; };
const KnobDef kKnobs[8] = {
    { "section", "SECTION", 134, 150, true }, { "breath", "BREATH", 134, 290, true }, { "vibrato", "VIBRATO", 134, 430, true },
    { "hall", "HALL", 986, 150, true },       { "tone", "TONE", 986, 290, true },     { "bow", "BOW", 986, 430, true },
    { "mix", "MIX", 752, 612, false }, { "legato", "LEGATO", 858, 612, false } };

juce::Rectangle<float> pillRect (int i) { return { 84.0f + (float) i * 142.0f, 588.0f, 132.0f, 46.0f }; }

juce::Image loadImg (const void* data, int size) { return juce::ImageCache::getFromMemory (data, size); }

void drawTracked (juce::Graphics& g, const juce::String& s, juce::Font f, juce::Rectangle<float> r, juce::Justification j)
{
    g.setFont (f);
    g.drawText (s, r, j, false);
}
}

//==============================================================================
MOFonts::MOFonts()
{
    title = juce::Typeface::createSystemTypefaceFor (BinaryData::CormorantGaramondBold_ttf, BinaryData::CormorantGaramondBold_ttfSize);
    titleItalic = juce::Typeface::createSystemTypefaceFor (BinaryData::CormorantGaramondSemiBoldItalic_ttf, BinaryData::CormorantGaramondSemiBoldItalic_ttfSize);
    ui = juce::Typeface::createSystemTypefaceFor (BinaryData::InterBold_ttf, BinaryData::InterBold_ttfSize);
    uiSemi = juce::Typeface::createSystemTypefaceFor (BinaryData::InterSemiBold_ttf, BinaryData::InterSemiBold_ttfSize);
}

juce::Font MOFonts::make (const juce::Typeface::Ptr& tf, float h, float kern) const
{
    return juce::Font (juce::FontOptions (tf).withHeight (h)).withExtraKerningFactor (kern);
}

//==============================================================================
OrchestraKnob::OrchestraKnob (const juce::Image& knobImage, bool big) : img (knobImage), large (big)
{
    setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    setMouseDragSensitivity (220);
    setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    setWantsKeyboardFocus (false);
}

bool OrchestraKnob::hitTest (int x, int y)
{
    return getLocalBounds().toFloat().getCentre().getDistanceFrom ({ (float) x, (float) y }) <= getWidth() * 0.45f;
}

void OrchestraKnob::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const auto c = b.getCentre();
    const float box = b.getWidth();
    const float r = large ? 52.0f * box / 112.0f : 42.0f * box / 92.0f;
    const float imgSize = large ? 88.0f * box / 112.0f : 68.0f * box / 92.0f;
    const float v = (float) valueToProportionOfLength (getValue());
    const float a0 = juce::MathConstants<float>::pi * 1.25f, span = juce::MathConstants<float>::pi * 1.5f;

    // piste éteinte
    juce::Path track; track.addCentredArc (c.x, c.y, r, r, 0.0f, a0 - juce::MathConstants<float>::twoPi, a0 - juce::MathConstants<float>::twoPi + span, true);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.strokePath (track, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // anneau LED jaune → orange → rose
    if (v > 0.002f)
    {
        juce::Path arc; arc.addCentredArc (c.x, c.y, r, r, 0.0f, a0 - juce::MathConstants<float>::twoPi, a0 - juce::MathConstants<float>::twoPi + span * v, true);
        juce::ColourGradient grad (kLedA, c.x - r, c.y + r, kLedC, c.x + r, c.y - r, false);
        grad.addColour (0.55, kLedB);
        for (int k = 3; k >= 1; --k)   // halo
        {
            g.setGradientFill (grad);
            g.setOpacity (ledAlpha * 0.12f);
            g.strokePath (arc, juce::PathStrokeType (4.0f + 3.0f * (float) k, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setGradientFill (grad);
        g.setOpacity (ledAlpha);
        g.strokePath (arc, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setOpacity (1.0f);
    }

    // bouton 3D (rendu Blender), avec son ombre
    const auto ir = juce::Rectangle<float> (imgSize, imgSize).withCentre (c);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillEllipse (ir.reduced (imgSize * 0.08f).translated (2.0f, 5.0f));
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (img, ir);

    // repère
    const float ang = a0 + span * v;
    const juce::Point<float> dir (std::sin (ang), -std::cos (ang));
    const float s = imgSize / 88.0f;
    g.setColour (juce::Colour (0xff2a1206));
    g.drawLine (juce::Line<float> (c + dir * (14.0f * s), c + dir * (26.0f * s)), 3.4f * s);
    g.setColour (juce::Colour (0xffffd27a));
    g.fillEllipse (juce::Rectangle<float> (4.8f * s, 4.8f * s).withCentre (c + dir * (31.0f * s)));
}

//==============================================================================
MorePanel::MorePanel (const MOFonts& f) : fonts (f)
{
    cards = {
        { "D-SYNTH", "Synth leads, pads and keys built for keyboard players on stage.", loadImg (BinaryData::prod_dsynth_jpg, BinaryData::prod_dsynth_jpgSize), {} },
        { "DFX", "Risers, impacts, whooshes and more, drag-and-drop and in tempo.", loadImg (BinaryData::prod_dfx_jpg, BinaryData::prod_dfx_jpgSize), {} },
        { "D-GTRACK", "Live guide-track cues for your band, in four languages.", loadImg (BinaryData::prod_dgtrack_jpg, BinaryData::prod_dgtrack_jpgSize), {} },
        { "D-GUITAR", "Clean, worship, acoustic and slide guitars from real recordings.", loadImg (BinaryData::prod_dguitar_jpg, BinaryData::prod_dguitar_jpgSize), {} } };
    panel = { 220.0f, 70.0f, 680.0f, 560.0f };
    closeBtn = { panel.getRight() - 26.0f - 34.0f, panel.getY() + 22.0f, 34.0f, 34.0f };
    const float cw = (680.0f - 52.0f - 12.0f) / 2.0f, ch = 212.0f;
    for (int i = 0; i < 4; ++i)
        cards[(size_t) i].r = { panel.getX() + 26.0f + (float) (i % 2) * (cw + 12.0f), panel.getY() + 92.0f + (float) (i / 2) * (ch + 12.0f), cw, ch };
    setInterceptsMouseClicks (true, false);
}

void MorePanel::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xb8080302));
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (panel.translated (0, 14).expanded (6), 20.0f);
    g.setColour (juce::Colour (0xff1a0b09));
    g.fillRoundedRectangle (panel, 16.0f);
    g.setColour (juce::Colour (0xff8a6a3a));
    g.drawRoundedRectangle (panel, 16.0f, 1.0f);

    g.setColour (kGold);
    drawTracked (g, "MORE FROM DANOVA", fonts.make (fonts.title, 26.0f, 0.12f), { panel.getX() + 26, panel.getY() + 20, 420, 28 }, juce::Justification::centredLeft);
    g.setColour (juce::Colour (0xffc9ad88));
    drawTracked (g, "Other instruments and tools by the maker of My Orchestra", fonts.make (fonts.uiSemi, 12.0f), { panel.getX() + 26, panel.getY() + 50, 500, 18 }, juce::Justification::centredLeft);

    g.setColour (juce::Colour (0xff0e0605)); g.fillEllipse (closeBtn);
    g.setColour (juce::Colour (0xff5a4030)); g.drawEllipse (closeBtn, 1.0f);
    g.setColour (kIvory);
    const auto cc = closeBtn.getCentre();
    g.drawLine (cc.x - 6, cc.y - 6, cc.x + 6, cc.y + 6, 1.6f); g.drawLine (cc.x + 6, cc.y - 6, cc.x - 6, cc.y + 6, 1.6f);

    for (int i = 0; i < (int) cards.size(); ++i)
    {
        const auto& c = cards[(size_t) i];
        juce::Path clip; clip.addRoundedRectangle (c.r, 12.0f);
        g.setColour (juce::Colour (0xff0e0605)); g.fillPath (clip);
        g.saveState(); g.reduceClipRegion (clip);
        const auto ir = c.r.withHeight (118.0f);
        g.reduceClipRegion (ir.toNearestInt());
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (c.img, ir, juce::RectanglePlacement::fillDestination);
        g.restoreState();
        g.setColour (i == hover ? kGold : juce::Colour (0xff3d2a20)); g.strokePath (clip, juce::PathStrokeType (1.0f));
        g.setColour (kAmber);
        drawTracked (g, c.name, fonts.make (fonts.ui, 14.0f, 0.14f), { c.r.getX() + 14, c.r.getY() + 126, c.r.getWidth() - 28, 18 }, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xffd9c6aa));
        g.setFont (fonts.make (fonts.uiSemi, 12.0f));
        g.drawFittedText (c.desc, juce::Rectangle<float> (c.r.getX() + 14, c.r.getY() + 148, c.r.getWidth() - 28, 34).toNearestInt(), juce::Justification::topLeft, 2, 1.0f);
        g.setColour (kGold);
        drawTracked (g, juce::String::fromUTF8 ("DISCOVER \xe2\x96\xb8"), fonts.make (fonts.ui, 10.0f, 0.18f), { c.r.getX() + 14, c.r.getBottom() - 24, 200, 14 }, juce::Justification::centredLeft);
    }
}

void MorePanel::mouseMove (const juce::MouseEvent& e)
{
    int h = -1;
    for (int i = 0; i < (int) cards.size(); ++i) if (cards[(size_t) i].r.contains (e.position)) h = i;
    if (h != hover) { hover = h; repaint(); }
    setMouseCursor (h >= 0 || closeBtn.contains (e.position) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void MorePanel::mouseUp (const juce::MouseEvent& e)
{
    for (auto& c : cards)
        if (c.r.contains (e.position)) { juce::URL (kTikTok).launchInDefaultBrowser(); return; }
    if (closeBtn.contains (e.position) || ! panel.contains (e.position))
        if (onClose) onClose();
}

//==============================================================================
MyOrchestraEditor::MyOrchestraEditor (MyOrchestraProcessor& p)
    : AudioProcessorEditor (p), proc (p), more (fonts)
{
    chassis = loadImg (BinaryData::chassis_png, BinaryData::chassis_pngSize);
    stage = loadImg (BinaryData::stage_jpg, BinaryData::stage_jpgSize);
    knobImg = loadImg (BinaryData::knob_png, BinaryData::knob_pngSize);
    legatoImg = loadImg (BinaryData::legato_button_png, BinaryData::legato_button_pngSize);

    for (const auto& d : kKnobs)
    {
        auto k = std::make_unique<OrchestraKnob> (knobImg, d.big);
        const float box = d.big ? 112.0f : 92.0f;
        k->setBounds (juce::Rectangle<float> (box, box).withCentre ({ d.cx, d.cy }).toNearestInt());
        k->setDoubleClickReturnValue (true, (double) proc.apvts.getParameterRange (d.id).convertFrom0to1 (proc.apvts.getParameter (d.id)->getDefaultValue()));
        addAndMakeVisible (*k);
        attachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, d.id, *k));
        k->onValueChange = [this] { repaint(); };
        knobs.push_back (std::move (k));
    }

    addChildComponent (more);
    more.onClose = [this] { more.setVisible (false); };
    setSize (1120, 700);
    lastTick = juce::Time::getMillisecondCounterHiRes();
    startTimerHz (30);
}

MyOrchestraEditor::~MyOrchestraEditor() { stopTimer(); }

void MyOrchestraEditor::resized() { more.setBounds (getLocalBounds()); }

void MyOrchestraEditor::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    const float dt = (float) juce::jlimit (0.0, 0.1, (now - lastTick) / 1000.0);
    lastTick = now;
    const bool live = forcedLive || proc.isAnimating();
    anim += (live ? 1.0f : -1.0f) * dt / 1.2f;   // fondu de 1,2 s
    anim = juce::jlimit (0.0f, 1.0f, anim);
    if (anim > 0.0f) t += dt;
    const float lvl = juce::jlimit (0.0f, 1.0f, proc.getLevel() * 1.6f);
    for (int i = 0; i < 16; ++i)
    {
        const float wob = 0.55f + 0.45f * std::sin ((float) t * (7.0f + (float) i * 0.9f) + (float) i * 1.3f);
        const float target = anim * juce::jmax (lvl, 0.25f * anim) * wob;
        meter[i] += 0.35f * (target - meter[i]);
    }
    repaint();
}

void MyOrchestraEditor::advanceForTests (float seconds, bool live)
{
    testMode = true; forcedLive = live; anim = live ? 1.0f : 0.0f; t = seconds;
    for (int i = 0; i < 16; ++i) meter[i] = live ? 0.35f + 0.5f * std::abs (std::sin ((float) i * 1.7f + seconds)) : 0.0f;
}

juce::String MyOrchestraEditor::stageLabel() const
{
    const int e = juce::roundToInt (proc.apvts.getRawParameterValue ("ensemble")->load());
    const char* names[3] = { "QUARTET", "CHAMBER", "SYMPHONIC" };
    const int count[3] = { 4, 12, 30 };
    if (anim > 0.5f) return juce::String ("LIVE") + juce::String::fromUTF8 ("  \xc2\xb7  ") + names[e] + juce::String::fromUTF8 ("  \xc2\xb7  ") + juce::String (count[e]) + " MUSICIANS";
    return juce::String ("STANDBY") + juce::String::fromUTF8 ("  \xc2\xb7  ") + names[e] + juce::String::fromUTF8 ("  \xc2\xb7  ") + juce::String (count[e]);
}

void MyOrchestraEditor::drawStage (juce::Graphics& g)
{
    g.saveState();
    g.reduceClipRegion (kWindow.toNearestInt());
    g.fillAll (juce::Colour (0xff140806));

    // lent zoom dans la salle (seulement en lecture)
    const float kb = 0.5f - 0.5f * std::cos ((float) t * juce::MathConstants<float>::twoPi / 32.0f);
    const float sc = 1.0f + 0.06f * kb;
    auto dst = kWindow.withSizeKeepingCentre (kWindow.getWidth() * sc, kWindow.getHeight() * sc).translated (-8.0f * kb, -6.0f * kb);
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (stage, dst, juce::RectanglePlacement::fillDestination);

    if (anim > 0.001f)
    {
        // faisceaux de lumière chauds
        struct Beam { float x; juce::Colour c; float a; float d; };
        const Beam beams[5] = { { 20, juce::Colour (0xffffc46e), -18, 0.0f }, { 150, juce::Colour (0xffff7896), -8, 1.5f },
                                { 270, juce::Colour (0xffffd68c), 0, 0.7f }, { 400, juce::Colour (0xffff9650), 9, 2.2f },
                                { 520, juce::Colour (0xffffc46e), 18, 1.1f } };
        for (const auto& b : beams)
        {
            const float ph = 0.5f - 0.5f * std::cos (((float) t + b.d) * juce::MathConstants<float>::twoPi / 14.0f);
            const float ang = juce::degreesToRadians (b.a - 4.0f + 8.0f * ph);
            const float op = anim * (0.5f + 0.5f * ph);
            const float top = kWindow.getY() - 20.0f, cx = kWindow.getX() + b.x + 55.0f;
            for (int k = 0; k < 3; ++k)
            {
                const float wTop = 30.0f + 18.0f * (float) k, wBot = 110.0f + 40.0f * (float) k, len = 520.0f * (0.92f + 0.13f * ph);
                juce::Path pth;
                pth.startNewSubPath (cx - wTop * 0.5f, top); pth.lineTo (cx + wTop * 0.5f, top);
                pth.lineTo (cx + wBot * 0.5f, top + len); pth.lineTo (cx - wBot * 0.5f, top + len); pth.closeSubPath();
                pth.applyTransform (juce::AffineTransform::rotation (ang, cx, top));
                juce::ColourGradient gr (b.c.withAlpha (0.16f * op / (1.0f + (float) k)), cx, top, b.c.withAlpha (0.0f), cx, top + len * 0.85f, false);
                g.setGradientFill (gr);
                g.fillPath (pth);
            }
        }
        // particules dorées qui montent
        for (int i = 0; i < 16; ++i)
        {
            const float period = 8.0f, d = std::fmod ((float) i * 0.53f, period);
            const float ph = std::fmod ((float) t + d, period) / period;
            const float alpha = (ph < 0.15f ? ph / 0.15f : 1.0f - (ph - 0.15f) / 0.85f) * anim;
            const float x = kWindow.getX() + 30.0f + (float) ((i * 97) % 590);
            const float y = kWindow.getBottom() - (20.0f + (float) ((i * 37) % 120)) - ph * 380.0f;
            const float s = 2.0f + (float) (i % 3);
            g.setColour (juce::Colour (0xffffb347).withAlpha (0.25f * alpha));
            g.fillEllipse (x - s * 2.0f, y - s * 2.0f, s * 4.0f + s, s * 4.0f + s);
            g.setColour (juce::Colour (0xffffd58a).withAlpha (alpha));
            g.fillEllipse (x, y, s, s);
        }
    }

    // pastille LIVE / STANDBY
    const auto label = stageLabel();
    auto f = fonts.make (fonts.ui, 11.0f, 0.16f);
    juce::GlyphArrangement ga; ga.addLineOfText (f, label, 0, 0);
    const float tw = ga.getBoundingBox (0, -1, true).getWidth();
    const juce::Rectangle<float> chip (kWindow.getX() + 14.0f, kWindow.getY() + 12.0f, tw + 42.0f, 26.0f);
    g.setColour (juce::Colour (0x9e0a0403)); g.fillRoundedRectangle (chip, 13.0f);
    const float pulse = anim > 0.5f ? 0.55f + 0.45f * (0.5f + 0.5f * std::sin ((float) t * juce::MathConstants<float>::twoPi / 2.4f)) : 1.0f;
    const auto dotC = anim > 0.5f ? juce::Colour (0xffff3b5c) : juce::Colour (0xff6b5a50);
    g.setColour (dotC.withAlpha (pulse)); g.fillEllipse (chip.getX() + 12.0f, chip.getCentreY() - 4.0f, 8.0f, 8.0f);
    g.setColour (kIvory);
    drawTracked (g, label, f, chip.withTrimmedLeft (28.0f), juce::Justification::centredLeft);
    g.restoreState();
}

void MyOrchestraEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black);
    drawStage (g);
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (chassis, getLocalBounds().toFloat());
    drawLabels (g);
}

void MyOrchestraEditor::drawLabels (juce::Graphics& g)
{
    // titre + signature
    g.setColour (juce::Colour (0x665a1a12));
    drawTracked (g, "MY ORCHESTRA", fonts.make (fonts.title, 30.0f, 0.16f), { 60, 9, 400, 32 }, juce::Justification::centredLeft);
    g.setColour (kGold);
    drawTracked (g, "MY ORCHESTRA", fonts.make (fonts.title, 30.0f, 0.16f), { 60, 8, 400, 32 }, juce::Justification::centredLeft);
    g.setColour (kSand);
    drawTracked (g, "by Danova", fonts.make (fonts.titleItalic, 11.5f, 0.14f), { 63, 38, 200, 16 }, juce::Justification::centredLeft);

    // bouton MORE FROM DANOVA
    g.setColour (juce::Colour (0x590a0403)); g.fillRoundedRectangle (kMoreBtn, 14.0f);
    g.setColour (kGold.withAlpha (0.45f)); g.drawRoundedRectangle (kMoreBtn, 14.0f, 1.0f);
    g.setColour (kGold);
    drawTracked (g, juce::String::fromUTF8 ("MORE FROM DANOVA  \xe2\x96\xb8"), fonts.make (fonts.ui, 10.0f, 0.2f), kMoreBtn, juce::Justification::centred);

    // écran des presets
    g.setColour (juce::Colour (0xff070302)); g.fillRoundedRectangle (kLcd, 8.0f);
    g.setColour (juce::Colour (0x40ffd296)); g.drawLine (kLcd.getX() + 8, kLcd.getBottom() + 0.5f, kLcd.getRight() - 8, kLcd.getBottom() + 0.5f, 1.0f);
    const int pi = juce::roundToInt (proc.apvts.getRawParameterValue ("preset")->load());
    g.setColour (kAmber.withAlpha (0.25f));
    drawTracked (g, MyOrchestraProcessor::presetNames()[pi], fonts.make (fonts.ui, 12.5f, 0.18f), kLcd.expanded (0, 1).translated (0, 0.6f), juce::Justification::centred);
    g.setColour (kAmber);
    drawTracked (g, MyOrchestraProcessor::presetNames()[pi], fonts.make (fonts.ui, 12.0f, 0.18f), kLcd, juce::Justification::centred);
    auto tri = [&g] (juce::Rectangle<float> r, bool left)
    {
        juce::Path p; const auto c = r.getCentre();
        if (left) p.addTriangle (c.x + 4, c.y - 6, c.x + 4, c.y + 6, c.x - 6, c.y);
        else p.addTriangle (c.x - 4, c.y - 6, c.x - 4, c.y + 6, c.x + 6, c.y);
        g.setColour (kAmber); g.fillPath (p);
    };
    tri (kPrev, true); tri (kNext, false);

    // libellés des boutons
    for (int i = 0; i < 8; ++i)
    {
        const auto& d = kKnobs[i];
        const int v = juce::roundToInt (proc.apvts.getRawParameterValue (d.id)->load() * 100.0f);
        const float y = d.big ? d.cy + 50.0f : d.cy + 44.0f;
        const float fs = d.big ? 11.0f : 9.0f;
        auto fN = fonts.make (fonts.ui, fs, 0.2f);
        const bool off = juce::String (d.id) == "legato" && v == 0;
        const juce::String name (d.label), val (off ? juce::String ("OFF") : juce::String (v) + "%");
        juce::GlyphArrangement a1, a2; a1.addLineOfText (fN, name + " ", 0, 0); a2.addLineOfText (fN, val, 0, 0);
        const float w1 = a1.getBoundingBox (0, -1, true).getWidth() + fs * 0.4f, w2 = a2.getBoundingBox (0, -1, true).getWidth();
        const float x0 = d.cx - (w1 + w2) * 0.5f;
        g.setColour (kIvory); drawTracked (g, name, fN, { x0, y, w1 + 4, fs + 6 }, juce::Justification::centredLeft);
        g.setColour (off ? kDim : kAmber); drawTracked (g, val, fN, { x0 + w1, y, w2 + 8, fs + 6 }, juce::Justification::centredLeft);
    }

    // ENSEMBLE
    g.setColour (kSand);
    drawTracked (g, "ENSEMBLE", fonts.make (fonts.ui, 10.0f, 0.24f), { 84, 562, 200, 14 }, juce::Justification::centredLeft);
    const int ens = juce::roundToInt (proc.apvts.getRawParameterValue ("ensemble")->load());
    const char* pills[3] = { "QUARTET  \xc2\xb7  4", "CHAMBER  \xc2\xb7  12", "SYMPHONIC  \xc2\xb7  30" };
    for (int i = 0; i < 3; ++i)
    {
        const auto r = pillRect (i);
        const bool on = i == ens;
        if (on)
        {
            for (int k = 3; k >= 1; --k) { g.setColour (juce::Colour (0xffff9632).withAlpha (0.08f)); g.fillRoundedRectangle (r.expanded ((float) k * 3.0f), 10.0f + (float) k * 3.0f); }
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xffffc457), r.getX(), r.getY(), juce::Colour (0xffe8832a), r.getX(), r.getBottom(), false));
        }
        else
        {
            g.setColour (juce::Colour (0xff0a0605)); g.fillRoundedRectangle (r.translated (0, 3), 10.0f);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3230), r.getX(), r.getY(), juce::Colour (0xff1c1615), r.getX(), r.getBottom(), false));
        }
        g.fillRoundedRectangle (r, 10.0f);
        g.setColour (on ? juce::Colour (0xffffd27a) : juce::Colour (0xff4a3a34)); g.drawRoundedRectangle (r, 10.0f, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (on ? 0.5f : 0.12f)); g.drawLine (r.getX() + 10, r.getY() + 1.0f, r.getRight() - 10, r.getY() + 1.0f, 1.0f);
        g.setColour (on ? juce::Colour (0xff2a0c04) : kIvory);
        drawTracked (g, juce::String::fromUTF8 (pills[i]), fonts.make (fonts.ui, 11.0f, 0.12f), r, juce::Justification::centred);
    }

    // VU-mètre
    g.setColour (juce::Colour (0xff060302)); g.fillRoundedRectangle (kMeter, 8.0f);
    g.setColour (juce::Colour (0x2effd296)); g.drawLine (kMeter.getX() + 8, kMeter.getBottom() + 0.5f, kMeter.getRight() - 8, kMeter.getBottom() + 0.5f, 1.0f);
    g.setColour (juce::Colour (0xffb99a74));
    drawTracked (g, "LEVEL", fonts.make (fonts.ui, 8.0f, 0.2f), { kMeter.getX() + 10, kMeter.getY() + 6, 80, 10 }, juce::Justification::centredLeft);
    drawTracked (g, juce::String::fromUTF8 ("L \xc2\xb7 R"), fonts.make (fonts.ui, 8.0f, 0.2f), { kMeter.getRight() - 90, kMeter.getY() + 6, 80, 10 }, juce::Justification::centredRight);
    {
        const float bx = kMeter.getX() + 10.0f, by = kMeter.getBottom() - 7.0f, bh = 22.0f, gap = 2.0f;
        const float bw = (kMeter.getWidth() - 20.0f - gap * 15.0f) / 16.0f;
        for (int i = 0; i < 16; ++i)
        {
            const auto col = i > 12 ? kLedC : (i > 9 ? kLedB : kLedA);
            const float h = juce::jmax (2.0f, bh * meter[i]);
            g.setColour (col.withAlpha (0.12f)); g.fillRoundedRectangle (bx + (float) i * (bw + gap), by - bh, bw, bh, 2.0f);
            g.setColour (col); g.fillRoundedRectangle (bx + (float) i * (bw + gap), by - h, bw, h, 2.0f);
        }
    }

    // SWELL (bouton rouge)
    const bool leg = proc.apvts.getRawParameterValue ("swell")->load() > 0.5f;
    const auto lc = kSwell.getCentre();
    if (leg)
    {
        const float pulse = 0.55f + 0.45f * (0.5f + 0.5f * std::sin ((float) t * juce::MathConstants<float>::twoPi / 2.4f));
        for (int k = 3; k >= 1; --k) { g.setColour (kAmber.withAlpha (0.1f * pulse)); g.drawEllipse (juce::Rectangle<float> (94.0f, 94.0f).withCentre (lc), 3.0f + 3.0f * (float) k); }
        g.setColour (kAmber.withAlpha (pulse)); g.drawEllipse (juce::Rectangle<float> (94.0f, 94.0f).withCentre (lc), 3.0f);
    }
    else { g.setColour (juce::Colour (0xff3a2a22)); g.drawEllipse (juce::Rectangle<float> (94.0f, 94.0f).withCentre (lc), 3.0f); }
    {
        const auto ir = juce::Rectangle<float> (84.0f, 84.0f).withCentre (lc);
        g.setColour (juce::Colours::black.withAlpha (0.35f)); g.fillEllipse (ir.reduced (6).translated (2, 5));
        if (leg) g.drawImage (legatoImg, ir);
        else
        {
            // bouton éteint : couleurs ternes
            juce::Image grey = legatoImg.createCopy();
            grey.desaturate();
            g.setOpacity (0.85f); g.drawImage (grey, ir); g.setOpacity (1.0f);
        }
        // signe de crescendo (soufflet « < »)
        juce::Path hp;
        hp.startNewSubPath (lc.x + 15, lc.y - 9); hp.lineTo (lc.x - 15, lc.y); hp.lineTo (lc.x + 15, lc.y + 9);
        g.setColour (juce::Colour (0xfffff3e0));
        g.strokePath (hp, juce::PathStrokeType (2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    {
        auto fN = fonts.make (fonts.ui, 9.0f, 0.2f);
        const juce::String a ("SWELL "), b (leg ? "ON" : "OFF");
        juce::GlyphArrangement a1, a2; a1.addLineOfText (fN, a, 0, 0); a2.addLineOfText (fN, b, 0, 0);
        const float w1 = a1.getBoundingBox (0, -1, true).getWidth() + 3.6f, w2 = a2.getBoundingBox (0, -1, true).getWidth();
        const float x0 = lc.x - (w1 + w2) * 0.5f;
        g.setColour (kIvory); drawTracked (g, "SWELL", fN, { x0, 656, w1 + 4, 15 }, juce::Justification::centredLeft);
        g.setColour (leg ? kAmber : kDim); drawTracked (g, b, fN, { x0 + w1, 656, w2 + 8, 15 }, juce::Justification::centredLeft);
    }

    for (auto& k : knobs) k->ledAlpha = 1.0f;
}

void MyOrchestraEditor::paintOverChildren (juce::Graphics&) {}

void MyOrchestraEditor::mouseUp (const juce::MouseEvent& e)
{
    const auto pos = e.position;
    if (kMoreBtn.contains (pos)) { more.setVisible (true); more.toFront (false); return; }
    const int pi = juce::roundToInt (proc.apvts.getRawParameterValue ("preset")->load());
    const int np = MyOrchestraProcessor::presetNames().size();
    if (kPrev.contains (pos)) { proc.applyPreset ((pi + np - 1) % np); repaint(); return; }
    if (kNext.contains (pos)) { proc.applyPreset ((pi + 1) % np); repaint(); return; }
    for (int i = 0; i < 3; ++i) if (pillRect (i).contains (pos)) { proc.setParam ("ensemble", (float) i); repaint(); return; }
    if (kSwell.getCentre().getDistanceFrom (pos) <= 48.0f)
    {
        const bool sw = proc.apvts.getRawParameterValue ("swell")->load() > 0.5f;
        proc.setParam ("swell", sw ? 0.0f : 1.0f);
        repaint();
    }
}
