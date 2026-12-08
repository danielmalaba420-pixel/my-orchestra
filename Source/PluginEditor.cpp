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
const juce::Rectangle<float> kTrialBadge (622.0f, 18.0f, 158.0f, 28.0f);
const char* const kTikTok = "https://www.tiktok.com/@danielmalaba420";

struct KnobDef { const char* id; const char* label; float cx, cy; bool big; };
// pages 2-4 : réglages avancés, affichés dans la fenêtre de la scène
struct PageKnob { const char* id; const char* label; float cx, cy; int page; };
const PageKnob kPageKnobs[15] = {
    { "glide", "GLIDE SPEED", 344, 206, 1 }, { "swelldepth", "SWELL DEPTH", 560, 206, 1 }, { "swelltime", "SWELL TIME", 776, 206, 1 },
    { "vibdelay", "VIB DELAY", 344, 336, 1 }, { "vibspeed", "VIB SPEED", 560, 336, 1 },  { "dynamics", "DYNAMICS", 776, 336, 1 },
    { "position", "POSITION", 344, 206, 2 },  { "depth", "DEPTH", 560, 206, 2 },          { "width", "WIDTH", 776, 206, 2 },
    { "humanize", "HUMANIZE", 452, 336, 2 },  { "life", "LIFE", 668, 336, 2 },
    { "body", "BODY", 344, 206, 3 },          { "warmth", "WARMTH", 560, 206, 3 },        { "air", "AIR", 776, 206, 3 },
    { "smooth", "SMOOTH", 560, 336, 3 } };
const char* const kPageNames[4] = { "ORCHESTRE", "JEU", "SC\xc3\x88NE", "TIMBRE" };
const juce::Rectangle<float> kLinkPill (790.0f, 126.0f, 76.0f, 22.0f);
juce::Rectangle<float> tabRect (int i) { return { 532.0f + (float) i * 86.0f, 96.0f, 80.0f, 24.0f }; }
const KnobDef kKnobs[8] = {
    { "section", "SECTION", 134, 150, true }, { "breath", "BREATH", 134, 290, true }, { "vibrato", "VIBRATO", 134, 430, true },
    { "hall", "HALL", 986, 150, true },       { "tone", "TONE", 986, 290, true },     { "bow", "BOW", 986, 430, true },
    { "mix", "MIX", 770, 612, false }, { "legato", "LEGATO", 880, 612, false } };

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
TrialPanel::TrialPanel (const MOFonts& f, MyOrchestraProcessor& p) : fonts (f), proc (p)
{
    closeBtn = { panel.getRight() - 26.0f - 34.0f, panel.getY() + 22.0f, 34.0f, 34.0f };
    buyBtn = { panel.getX() + 40.0f, panel.getBottom() - 86.0f, 300.0f, 48.0f };
    setInterceptsMouseClicks (true, false);
}

void TrialPanel::paint (juce::Graphics& g)
{
    const bool expired = proc.demoExpired.load();
    auto u8 = [] (const char* t) { return juce::String::fromUTF8 (t); };
    g.fillAll (juce::Colour (expired ? 0xd8080302 : 0xb8080302));
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (panel.translated (0, 14).expanded (6), 20.0f);
    g.setColour (juce::Colour (0xff1a0b09)); g.fillRoundedRectangle (panel, 16.0f);
    g.setColour (juce::Colour (0xff8a6a3a)); g.drawRoundedRectangle (panel, 16.0f, 1.0f);

    const float x = panel.getX() + 40.0f, w = panel.getWidth() - 80.0f;
    g.setColour (kGold);
    drawTracked (g, expired ? u8 ("ESSAI TERMIN\xc3\x89") : u8 ("VERSION D\xe2\x80\x99" "ESSAI"),
                 fonts.make (fonts.title, 28.0f, 0.12f), { x, panel.getY() + 30, w - 60, 34 }, juce::Justification::centredLeft);
    g.setColour (kSand);
    const int d = juce::jmax (1, (int) std::ceil (proc.demoDaysLeft.load()));
    drawTracked (g, expired ? u8 ("Les 4 jours d\xe2\x80\x99" "essai sont \xc3\xa9" "coul\xc3\xa9s")
                            : (u8 ("Il te reste ") + juce::String (d) + (d > 1 ? " jours" : " jour") + u8 (" d\xe2\x80\x99" "essai")),
                 fonts.make (fonts.titleItalic, 15.0f, 0.06f), { x, panel.getY() + 70, w, 20 }, juce::Justification::centredLeft);

    g.setColour (juce::Colour (0xffd9c6aa));
    g.setFont (fonts.make (fonts.uiSemi, 14.5f));
    const juce::String body = expired
        ? u8 ("Merci d\xe2\x80\x99" "avoir essay\xc3\xa9 My Orchestra ! Le plugin est maintenant muet.\n\n"
              "Passe \xc3\xa0 la version compl\xc3\xa8te pour garder tes cordes vivantes : sans coupure, sans limite de temps, "
              "et tes projets gardent leurs r\xc3\xa9glages.")
        : u8 ("Cette version contient tout My Orchestra : LEGATO, SWELL, les 15 r\xc3\xa9glages avanc\xc3\xa9s et la barre de r\xc3\xa9" "alisme.\n\n"
              "Pendant l\xe2\x80\x99" "essai, le son se coupe 3 secondes toutes les 45 secondes. Apr\xc3\xa8s 4 jours, le plugin devient muet.\n\n"
              "La version compl\xc3\xa8te s\xe2\x80\x99installe par-dessus : tes projets gardent leurs r\xc3\xa9glages.");
    g.drawFittedText (body, juce::Rectangle<float> (x, panel.getY() + 108, w, 170).toNearestInt(), juce::Justification::topLeft, 10, 1.0f);

    // bouton d'achat
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffffc457), buyBtn.getX(), buyBtn.getY(), juce::Colour (0xffe8832a), buyBtn.getX(), buyBtn.getBottom(), false));
    g.fillRoundedRectangle (buyBtn, 12.0f);
    g.setColour (juce::Colour (0xffffd27a)); g.drawRoundedRectangle (buyBtn, 12.0f, 1.0f);
    g.setColour (juce::Colour (0xff1a0c08));
    drawTracked (g, u8 ("OBTENIR LA VERSION COMPL\xc3\x88TE"), fonts.make (fonts.ui, 12.0f, 0.12f), buyBtn, juce::Justification::centred);
    g.setColour (kSand);
    const juce::Rectangle<float> ct (buyBtn.getRight() + 24, buyBtn.getY() + 4, panel.getRight() - buyBtn.getRight() - 60, 20);
    drawTracked (g, "WhatsApp  +243 818 092 492", fonts.make (fonts.uiSemi, 12.0f, 0.04f), ct, juce::Justification::centredLeft);
    drawTracked (g, "TikTok  @danielmalaba420", fonts.make (fonts.uiSemi, 12.0f, 0.04f), ct.translated (0, 20), juce::Justification::centredLeft);

    if (! expired)
    {
        g.setColour (juce::Colour (0xff0e0605)); g.fillEllipse (closeBtn);
        g.setColour (juce::Colour (0xff5a4030)); g.drawEllipse (closeBtn, 1.0f);
        g.setColour (kIvory);
        const auto cc = closeBtn.getCentre();
        g.drawLine (cc.x - 6, cc.y - 6, cc.x + 6, cc.y + 6, 1.6f); g.drawLine (cc.x + 6, cc.y - 6, cc.x - 6, cc.y + 6, 1.6f);
    }
}

void TrialPanel::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (buyBtn.contains (e.position) || closeBtn.contains (e.position) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void TrialPanel::mouseUp (const juce::MouseEvent& e)
{
    if (buyBtn.contains (e.position)) { juce::URL (kTikTok).launchInDefaultBrowser(); return; }
    if (proc.demoExpired.load()) return;                      // essai terminé : le panneau reste
    if ((closeBtn.contains (e.position) || ! panel.contains (e.position)) && onClose) onClose();
}

//==============================================================================
// Barre de réalisme : compare les réglages à ce que fait un vrai orchestre, et donne le conseil le plus utile
Realism computeRealism (const juce::AudioProcessorValueTreeState& s)
{
    auto v = [&s] (const char* id) { return s.getRawParameterValue (id)->load(); };
    const int ens = juce::roundToInt (v ("ensemble"));
    float score = 100.0f, worst = 0.0f; juce::String tip;
    auto pen = [&] (bool cond, float amount, const char* why)
    {
        if (! cond || amount <= 0) return;
        score -= amount;
        if (amount > worst) { worst = amount; tip = juce::String::fromUTF8 (why); }
    };
    pen (v ("vibrato") > 0.70f, (v ("vibrato") - 0.70f) * 90.0f, "Vibrato trop fort : un vrai pupitre vibre peu. Baissez VIBRATO.");
    pen (v ("vibrato") > 0.3f && v ("vibdelay") < 0.2f, 10.0f, "Le vibrato arrive d\xc3\xa8s l'attaque : montez VIB DELAY (page JEU).");
    pen (v ("vibspeed") > 0.8f, (v ("vibspeed") - 0.8f) * 70.0f, "Vibrato trop rapide : \xc3\xa7" "a sonne nerveux. Baissez VIB SPEED.");
    pen (ens == 0 && v ("section") > 0.6f, (v ("section") - 0.6f) * 60.0f, "Trop de musiciens pour un quatuor : baissez SECTION ou choisissez CHAMBER.");
    pen (ens == 2 && v ("section") < 0.35f, (0.35f - v ("section")) * 50.0f, "Un orchestre symphonique sonne large : montez SECTION.");
    pen (v ("hall") > 0.85f, (v ("hall") - 0.85f) * 110.0f, "Trop de salle : le son devient flou. Baissez HALL.");
    pen (ens == 2 && v ("hall") < 0.30f, (0.30f - v ("hall")) * 50.0f, "Un grand orchestre a besoin de salle : montez HALL.");
    pen (v ("depth") > 0.8f, (v ("depth") - 0.8f) * 70.0f, "Orchestre trop loin : baissez DEPTH (page SC\xc3\x88NE).");
    pen (v ("bow") > 0.6f, (v ("bow") - 0.6f) * 70.0f, "Attaques trop dures : baissez BOW.");
    pen (v ("breath") < 0.2f, (0.2f - v ("breath")) * 60.0f, "Attaques trop m\xc3\xa9" "caniques : montez BREATH.");
    pen (v ("legato") > 0.85f, (v ("legato") - 0.85f) * 80.0f, "Trop de glissandos : un violoniste glisse rarement. Baissez LEGATO.");
    pen (v ("glide") > 0.85f, (v ("glide") - 0.85f) * 50.0f, "Glissando trop rapide : baissez GLIDE SPEED.");
    pen (v ("swell") > 0.5f && v ("swelldepth") > 0.85f, (v ("swelldepth") - 0.85f) * 60.0f, "Swell trop creus\xc3\xa9 : baissez SWELL DEPTH.");
    pen (v ("tone") < 0.15f || v ("tone") > 0.85f, 9.0f, "TONE trop extr\xc3\xaame : revenez vers le milieu.");
    pen (v ("air") > 0.75f, (v ("air") - 0.75f) * 60.0f, "Trop d'AIR : le son devient synth\xc3\xa9tique.");
    pen (v ("body") > 0.75f, (v ("body") - 0.75f) * 50.0f, "R\xc3\xa9sonance du bois trop marqu\xc3\xa9" "e : baissez BODY.");
    pen (v ("smooth") < 0.15f, (0.15f - v ("smooth")) * 70.0f, "Les cordes de samples sont souvent dures vers 3 kHz : montez SMOOTH.");
    pen (v ("smooth") > 0.85f, (v ("smooth") - 0.85f) * 60.0f, "Trop de SMOOTH : le son devient terne.");
    pen (v ("warmth") > 0.85f || v ("warmth") < 0.15f, 8.0f, "WARMTH trop extr\xc3\xaame : revenez vers le milieu.");
    pen (ens == 0 && v ("width") > 0.85f, (v ("width") - 0.85f) * 60.0f, "Un quatuor n'est pas si large : baissez WIDTH.");
    pen (v ("mix") < 0.5f, (0.5f - v ("mix")) * 40.0f, "Le son d'origine domine : montez MIX.");
    pen (v ("life") < 0.15f, (0.15f - v ("life")) * 60.0f, "Notes tenues fig\xc3\xa9" "es comme une boucle : montez LIFE.");
    pen (v ("humanize") > 0.85f, (v ("humanize") - 0.85f) * 60.0f, "Musiciens trop d\xc3\xa9" "cal\xc3\xa9s : baissez HUMANIZE.");
    pen (v ("humanize") < 0.15f, (0.15f - v ("humanize")) * 50.0f, "Musiciens trop parfaits (son de machine) : montez HUMANIZE.");
    pen (v ("dynamics") < 0.2f, (0.2f - v ("dynamics")) * 50.0f, "Le timbre ne suit pas la force du jeu : montez DYNAMICS.");
    Realism r; r.score = juce::jlimit (0.0f, 100.0f, score);
    r.tip = tip.isEmpty() ? juce::String::fromUTF8 ("Tr\xc3\xa8s r\xc3\xa9" "aliste. Vos r\xc3\xa9glages sonnent comme un vrai orchestre.") : tip;
    return r;
}

//==============================================================================
MyOrchestraEditor::MyOrchestraEditor (MyOrchestraProcessor& p)
    : AudioProcessorEditor (p), proc (p), more (fonts), trialPanel (fonts, p)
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

    for (const auto& d : kPageKnobs)
    {
        auto k = std::make_unique<OrchestraKnob> (knobImg, false);
        k->setBounds (juce::Rectangle<float> (80.0f, 80.0f).withCentre ({ d.cx, d.cy }).toNearestInt());
        k->setDoubleClickReturnValue (true, (double) proc.apvts.getParameter (d.id)->getDefaultValue());
        addChildComponent (*k);
        attachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, d.id, *k));
        k->onValueChange = [this] { repaint(); };
        pageKnobs.push_back (std::move (k));
    }

    addChildComponent (more);
    more.onClose = [this] { more.setVisible (false); };
    addChildComponent (trialPanel);
    trialPanel.onClose = [this] { trialPanel.setVisible (false); };
    if (MyOrchestraProcessor::isTrial && proc.demoExpired.load()) trialPanel.setVisible (true);
    setSize (1120, 700);
    lastTick = juce::Time::getMillisecondCounterHiRes();
    startTimerHz (30);
}

MyOrchestraEditor::~MyOrchestraEditor() { stopTimer(); }

void MyOrchestraEditor::setPage (int p)
{
    page = juce::jlimit (0, 3, p);
    for (size_t i = 0; i < pageKnobs.size(); ++i) pageKnobs[i]->setVisible (kPageKnobs[i].page == page);
    repaint();
}

void MyOrchestraEditor::resized() { more.setBounds (getLocalBounds()); trialPanel.setBounds (getLocalBounds()); }

void MyOrchestraEditor::timerCallback()
{
    if (testMode) return;
    const double now = juce::Time::getMillisecondCounterHiRes();
    const float dt = (float) juce::jlimit (0.0, 0.1, (now - lastTick) / 1000.0);
    lastTick = now;
    step (dt);
}

void MyOrchestraEditor::tickForTests (float dt, bool live)
{
    testMode = true; forcedLive = live;
    if (! live) anim = 0.0f;
    step (dt);
}

void MyOrchestraEditor::step (float dt)
{
    if (MyOrchestraProcessor::isTrial && proc.demoExpired.load() && ! trialPanel.isVisible())
    { trialPanel.setVisible (true); trialPanel.toFront (false); }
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
    if (page == 0)
    {
    g.setColour (juce::Colour (0x9e0a0403)); g.fillRoundedRectangle (chip, 13.0f);
    const float pulse = anim > 0.5f ? 0.55f + 0.45f * (0.5f + 0.5f * std::sin ((float) t * juce::MathConstants<float>::twoPi / 2.4f)) : 1.0f;
    const auto dotC = anim > 0.5f ? juce::Colour (0xffff3b5c) : juce::Colour (0xff6b5a50);
    g.setColour (dotC.withAlpha (pulse)); g.fillEllipse (chip.getX() + 12.0f, chip.getCentreY() - 4.0f, 8.0f, 8.0f);
    g.setColour (kIvory);
    drawTracked (g, label, f, chip.withTrimmedLeft (28.0f), juce::Justification::centredLeft);
    }

    // pages avancées : panneau sombre par-dessus la salle
    if (page > 0)
    {
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xe8120705), kWindow.getX(), kWindow.getY(), juce::Colour (0xf20a0403), kWindow.getX(), kWindow.getBottom(), false));
        g.fillRect (kWindow);
        g.setColour (kGold.withAlpha (0.18f)); g.drawRect (kWindow.reduced (4.0f), 1.0f);
        static const char* subtitles[4] = { "", "le jeu des musiciens", "la place de l'orchestre", "la couleur du son" };
        g.setColour (kGold);
        drawTracked (g, juce::String::fromUTF8 (kPageNames[page]), fonts.make (fonts.title, 24.0f, 0.12f), { kWindow.getX() + 26.0f, kWindow.getY() + 10.0f, 260.0f, 28.0f }, juce::Justification::centredLeft);
        g.setColour (kSand.withAlpha (0.8f));
        drawTracked (g, juce::String::fromUTF8 (subtitles[page]), fonts.make (fonts.titleItalic, 13.0f, 0.06f), { kWindow.getX() + 28.0f, kWindow.getY() + 38.0f, 260.0f, 18.0f }, juce::Justification::centredLeft);

        // KEYS : le plugin voit-il les touches ?
        if (page == 1)
        {
            const bool on = proc.keysConnected();
            const juce::Rectangle<float> st (kWindow.getRight() - 350.0f, kWindow.getY() + 44.0f, 250.0f, 18.0f);
            g.setColour (on ? juce::Colour (0xff6fd36b) : kDim);
            g.fillEllipse (st.getX(), st.getCentreY() - 4.0f, 8.0f, 8.0f);
            g.setColour (on ? kIvory : kDim);
            drawTracked (g, on ? juce::String::fromUTF8 ("KEYS CONNECT\xc3\x89 \xe2\x80\x94 LEGATO PR\xc3\x89" "CIS")
                               : juce::String::fromUTF8 ("KEYS NON BRANCH\xc3\x89 (voir le guide)"),
                         fonts.make (fonts.ui, 9.0f, 0.14f), st.withTrimmedLeft (14.0f), juce::Justification::centredLeft);
            const int li = juce::roundToInt (proc.apvts.getRawParameterValue ("keyslink")->load());
            g.setColour (juce::Colour (0x9e0a0403)); g.fillRoundedRectangle (kLinkPill, 11.0f);
            g.setColour (kGold.withAlpha (0.5f)); g.drawRoundedRectangle (kLinkPill, 11.0f, 1.0f);
            g.setColour (kAmber);
            drawTracked (g, juce::String ("LIEN ") + juce::String::charToString ((juce::juce_wchar) ('A' + li)), fonts.make (fonts.ui, 9.0f, 0.18f), kLinkPill, juce::Justification::centred);
        }

        // barre de réalisme
        const auto rz = computeRealism (proc.apvts);
        const juce::Rectangle<float> bar (kWindow.getX() + 40.0f, kWindow.getBottom() - 74.0f, kWindow.getWidth() - 80.0f, 12.0f);
        g.setColour (kIvory);
        drawTracked (g, juce::String::fromUTF8 ("R\xc3\x89" "ALISME"), fonts.make (fonts.ui, 10.0f, 0.24f), { bar.getX(), bar.getY() - 22.0f, 200.0f, 16.0f }, juce::Justification::centredLeft);
        const auto col = rz.score >= 80.0f ? juce::Colour (0xff6fd36b) : (rz.score >= 55.0f ? kAmber : juce::Colour (0xffff4f5e));
        g.setColour (col);
        drawTracked (g, juce::String (juce::roundToInt (rz.score)) + " %", fonts.make (fonts.ui, 12.0f, 0.16f), { bar.getRight() - 120.0f, bar.getY() - 23.0f, 120.0f, 18.0f }, juce::Justification::centredRight);
        g.setColour (juce::Colour (0xff1c100b)); g.fillRoundedRectangle (bar, 6.0f);
        g.setColour (juce::Colour (0x40ffd296)); g.drawRoundedRectangle (bar, 6.0f, 1.0f);
        auto fillR = bar.reduced (2.0f); fillR.setWidth (fillR.getWidth() * rz.score / 100.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffff4f5e), bar.getX(), 0, juce::Colour (0xff6fd36b), bar.getRight(), 0, false));
        g.fillRoundedRectangle (fillR, 5.0f);
        g.setColour (kSand);
        g.setFont (fonts.make (fonts.uiSemi, 12.0f, 0.02f));
        g.drawFittedText (rz.tip, bar.translated (0, 18.0f).withHeight (34.0f).toNearestInt(), juce::Justification::centredLeft, 2);
    }

    // onglets des pages
    for (int i = 0; i < 4; ++i)
    {
        const auto r = tabRect (i);
        const bool on = i == page;
        g.setColour (on ? kGold.withAlpha (0.92f) : juce::Colour (0x9e0a0403)); g.fillRoundedRectangle (r, 12.0f);
        g.setColour (kGold.withAlpha (on ? 1.0f : 0.4f)); g.drawRoundedRectangle (r, 12.0f, 1.0f);
        g.setColour (on ? juce::Colour (0xff1a0c08) : kIvory);
        drawTracked (g, juce::String::fromUTF8 (kPageNames[i]), fonts.make (fonts.ui, 9.0f, 0.16f), r, juce::Justification::centred);
    }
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

    // badge de l'essai
    if (MyOrchestraProcessor::isTrial)
    {
        const bool expired = proc.demoExpired.load();
        const int d = juce::jmax (1, (int) std::ceil (proc.demoDaysLeft.load()));
        g.setColour (juce::Colour (0x590a0403)); g.fillRoundedRectangle (kTrialBadge, 14.0f);
        g.setColour (kAmber.withAlpha (0.85f)); g.drawRoundedRectangle (kTrialBadge, 14.0f, 1.0f);
        g.setColour (kAmber);
        drawTracked (g, expired ? juce::String::fromUTF8 ("ESSAI TERMIN\xc3\x89")
                                : juce::String::fromUTF8 ("ESSAI  \xc2\xb7  ") + juce::String (d) + (d > 1 ? " JOURS" : " JOUR"),
                     fonts.make (fonts.ui, 10.0f, 0.2f), kTrialBadge, juce::Justification::centred);
    }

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

    // libellés des réglages de la page affichée
    for (size_t i = 0; i < pageKnobs.size() && page > 0; ++i)
    {
        const auto& d = kPageKnobs[i];
        if (d.page != page) continue;
        const int v = juce::roundToInt (proc.apvts.getRawParameterValue (d.id)->load() * 100.0f);
        auto fN = fonts.make (fonts.ui, 9.5f, 0.2f);
        g.setColour (kIvory); drawTracked (g, d.label, fN, { d.cx - 80.0f, d.cy + 44.0f, 160.0f, 14.0f }, juce::Justification::centred);
        g.setColour (kAmber); drawTracked (g, juce::String (v) + "%", fN, { d.cx - 80.0f, d.cy + 58.0f, 160.0f, 14.0f }, juce::Justification::centred);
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
    if (MyOrchestraProcessor::isTrial && kTrialBadge.contains (pos)) { trialPanel.setVisible (true); trialPanel.toFront (false); return; }
    for (int i = 0; i < 4; ++i) if (tabRect (i).contains (pos)) { setPage (i); return; }
    if (page == 1 && kLinkPill.contains (pos))
    {
        const int li = juce::roundToInt (proc.apvts.getRawParameterValue ("keyslink")->load());
        proc.setParam ("keyslink", (float) ((li + 1) % 4)); repaint(); return;
    }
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
