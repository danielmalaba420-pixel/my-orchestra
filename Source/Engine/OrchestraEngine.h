// My Orchestra — moteur audio (Studio Danova)
// TONE, BREATH, VIBRATO, SECTION, BOW, HALL, MIX + LEGATO (mode mélodie, avec anticipation)
#pragma once

#include <cmath>
#include <vector>
#include <array>
#include <random>
#include <algorithm>
#include <juce_dsp/juce_dsp.h>

namespace mo
{
static constexpr float kPi = 3.14159265358979f;

struct Params
{
    float section = 0.7f, breath = 0.55f, vibrato = 0.4f;
    float hall = 0.65f, tone = 0.5f, bow = 0.25f, mix = 1.0f;
    int ensemble = 2;      // 0 = quatuor, 1 = chambre, 2 = symphonique
    float legato = 0.0f;   // 0 = éteint, 1 = maximum
    float glide = 0.5f;    // vitesse du glissé
    bool swell = false;
    // page JEU
    float swellDepth = 0.6f, swellTime = 0.5f, vibDelay = 0.5f, vibSpeed = 0.45f, dynamics = 0.5f;
    // page SCÈNE
    float position = 0.5f, depth = 0.35f, width = 0.7f, humanize = 0.5f, life = 0.5f;
    // page TIMBRE
    float body = 0.3f, warmth = 0.5f, air = 0.4f, smooth = 0.35f;
};

//==============================================================================
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float z1[2] { 0, 0 }, z2[2] { 0, 0 };
    void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0; }
    void set (int kind, double sr, double f0, double gainDb, double q = 0.707)
    {
        const double A = std::pow (10.0, gainDb / 40.0), w = 2.0 * 3.14159265358979 * f0 / sr;
        const double c = std::cos (w), s = std::sin (w), al = s / (2.0 * q);
        double B0, B1, B2, A0, A1, A2;
        if (kind == 0)       // peak
        { B0 = 1 + al * A; B1 = -2 * c; B2 = 1 - al * A; A0 = 1 + al / A; A1 = -2 * c; A2 = 1 - al / A; }
        else if (kind == 1)  // low shelf
        { const double sq = 2 * std::sqrt (A) * al;
          B0 = A * ((A + 1) - (A - 1) * c + sq); B1 = 2 * A * ((A - 1) - (A + 1) * c); B2 = A * ((A + 1) - (A - 1) * c - sq);
          A0 = (A + 1) + (A - 1) * c + sq; A1 = -2 * ((A - 1) + (A + 1) * c); A2 = (A + 1) + (A - 1) * c - sq; }
        else if (kind == 2)  // high shelf
        { const double sq = 2 * std::sqrt (A) * al;
          B0 = A * ((A + 1) + (A - 1) * c + sq); B1 = -2 * A * ((A - 1) + (A + 1) * c); B2 = A * ((A + 1) + (A - 1) * c - sq);
          A0 = (A + 1) - (A - 1) * c + sq; A1 = 2 * ((A - 1) - (A + 1) * c); A2 = (A + 1) - (A - 1) * c - sq; }
        else if (kind == 3)  // low pass
        { B0 = (1 - c) / 2; B1 = 1 - c; B2 = (1 - c) / 2; A0 = 1 + al; A1 = -2 * c; A2 = 1 - al; }
        else                 // band pass (gain 0 dB au centre)
        { B0 = al; B1 = 0; B2 = -al; A0 = 1 + al; A1 = -2 * c; A2 = 1 - al; }
        b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0); a1 = (float) (A1 / A0); a2 = (float) (A2 / A0);
    }
    inline float tick (float x, int ch)
    {
        const float y = b0 * x + z1[ch];
        z1[ch] = b1 * x - a1 * y + z2[ch];
        z2[ch] = b2 * x - a2 * y;
        return y;
    }
};

// bruit lissé (aléatoire lent) pour les dérives des musiciens
struct SmoothNoise
{
    std::mt19937 rng;
    float a = 0, b = 0, phase = 1, inc = 0.0001f;
    explicit SmoothNoise (unsigned seed = 1) : rng (seed) {}
    void setRate (float hz, float sr) { inc = hz / sr; }
    inline float next()
    {
        phase += inc;
        if (phase >= 1.0f) { phase -= 1.0f; a = b; b = std::uniform_real_distribution<float> (-1.0f, 1.0f) (rng); }
        const float t = phase * phase * (3.0f - 2.0f * phase);
        return a + (b - a) * t;
    }
};

// ligne à retard circulaire, lecture avec interpolation cubique
struct DelayLine
{
    std::vector<float> buf; int mask = 0, w = 0;
    void prepare (int minSize) { int n = 1; while (n < minSize) n <<= 1; buf.assign ((size_t) n, 0.0f); mask = n - 1; w = 0; }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); w = 0; }
    inline void push (float x) { buf[(size_t) w] = x; w = (w + 1) & mask; }
    inline float at (int back) const { return buf[(size_t) ((w - 1 - back) & mask)]; }
    inline float read (float delay) const   // delay en échantillons (>= 1)
    {
        const int i = (int) delay; const float f = delay - (float) i;
        const float p0 = at (i - 1), p1 = at (i), p2 = at (i + 1), p3 = at (i + 2);
        return p1 + 0.5f * f * (p2 - p0 + f * (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3 + f * (3.0f * (p1 - p2) + p3 - p0)));
    }
};

//==============================================================================
// Queue de relâchement : quand une note s'arrête net (fin de note MIDI), l'archet
// ne s'arrête jamais net dans la réalité. On prolonge la fin en douceur.
class ReleaseTail
{
public:
    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        size = 1; while (size < (int) (0.5 * sampleRate)) size <<= 1;
        for (auto& r : ring) r.assign ((size_t) size, 0.0f);
        reset();
    }
    void reset() { for (auto& r : ring) std::fill (r.begin(), r.end(), 0.0f); n = 0; env = peak = 0; active = false; lp.reset(); }
    int dbgTails = 0;

    inline void tick (float& l, float& r, float amount)
    {
        ring[0][(size_t) (n & (size - 1))] = l; ring[1][(size_t) (n & (size - 1))] = r;
        const float a = 0.5f * (std::abs (l) + std::abs (r));
        env += (a > env ? 0.05f : 0.004f) * (a - env);          // suit vite les chutes
        peak += (env > peak ? 0.01f : 0.00025f) * (env - peak);  // mémoire du niveau tenu
        if (! active && amount > 0.0f && peak > 0.004f && env < 0.22f * peak && n - lastTail > (long long) (0.15f * sr))
        {
            active = true; stopping = false; t0 = n; lastTail = n; ++dbgTails;
            srcEnd = n - (long long) (0.03f * sr); srcStart = srcEnd - (long long) (0.12f * sr);
            pos = (double) (srcEnd - srcStart); level = peak * 0.0f + 1.0f;
            decay = std::exp (-1.0f / ((0.25f + 0.45f * amount) * sr));
            gain = 0.55f * amount;
        }
        if (active)
        {
            const double len = (double) (srcEnd - srcStart);
            double q = std::fmod (pos, 2.0 * len); if (q > len) q = 2.0 * len - q;
            const long long i = srcStart + (long long) q;
            float tl = ring[0][(size_t) (i & (size - 1))], tr = ring[1][(size_t) (i & (size - 1))];
            pos += 1.0;
            // le son qui s'éteint s'assombrit un peu, comme un archet qui quitte la corde
            tl = lp.tick (tl, 0); tr = lp.tick (tr, 1);
            const float k = (float) (n - t0);
            const float fade = juce::jmin (1.0f, k / (0.01f * sr));
            level *= decay;
            l += tl * gain * level * fade; r += tr * gain * level * fade;
            if (env > 0.6f * peak && ! stopping) { stopping = true; decay = std::exp (-1.0f / (0.012f * sr)); }   // une nouvelle note joue : on s'efface en douceur
            if (level < 0.0005f) { active = false; stopping = false; }
        }
        ++n;
    }
    void setDamping (double sampleRate) { lp.set (3, sampleRate, 3500.0, 0.0); }

private:
    float sr = 48000; int size = 1 << 15;
    std::vector<float> ring[2];
    long long n = 0, t0 = 0, lastTail = -1000000, srcStart = 0, srcEnd = 0;
    double pos = 0;
    float env = 0, peak = 0, level = 0, decay = 0.999f, gain = 0;
    bool active = false, stopping = false;
    Biquad lp;
};

#include "LegatoRT.h"
#include "LegatoMidi.h"

// passe-tout du 1er ordre : change la phase sans changer le timbre (décorrèle les musiciens)
struct Allpass1 { float g = 0.5f, z = 0; inline float tick (float x) { const float y = -g * x + z; z = x + g * y; return y; } };

//==============================================================================
class Engine
{
public:
    void prepare (double sampleRate, int maxBlock)
    {
        sr = sampleRate;
        for (auto& d : dly) d.prepare ((int) (0.08 * sr) + 8);
        vib.prepare ((int) (0.02 * sr) + 8); vibL.prepare ((int) (0.02 * sr) + 8);
        legato.prepare (sampleRate); legMidi.prepare (sampleRate);
        tail.prepare (sampleRate); tail.setDamping (sampleRate);
        for (int v = 0; v < kVoices; ++v)
        {
            drift[(size_t) v] = SmoothNoise ((unsigned) (100 + v)); drift[(size_t) v].setRate (0.18f + 0.07f * (float) v, (float) sr);
            ap[(size_t) v][0].g = 0.35f + 0.08f * (float) v; ap[(size_t) v][1].g = -0.25f - 0.06f * (float) v;
            voiceLp[(size_t) v] = 1.0f - std::exp (-2.0f * kPi * (float) (5200.0 + 900.0 * ((v * 7) % 5)) / (float) sr);
        }
        vibNoise = SmoothNoise (7); vibNoise.setRate (0.7f, (float) sr);
        lifeNoise = SmoothNoise (11); lifeNoise.setRate (0.6f, (float) sr);
        lifeNoise2 = SmoothNoise (13); lifeNoise2.setRate (0.35f, (float) sr);
        bowBand.set (4, sr, 3200.0, 0.0, 0.9);
        tmpL.assign ((size_t) maxBlock, 0.0f); tmpR.assign ((size_t) maxBlock, 0.0f);
        wetBufL.assign ((size_t) maxBlock, 0.0f); wetBufR.assign ((size_t) maxBlock, 0.0f);
        buildHall();
        reset();
        setParams (params, true);
    }

    void reset()
    {
        for (auto& d : dly) d.reset();
        vib.reset(); vibL.reset(); legato.reset(); legMidi.reset(); tail.reset(); midiAge = 1LL << 40;
        for (auto* b : { &lowS, &midP, &highS, &bowBand, &hallLow, &dynShelf, &bodyA, &bodyB, &bodyC, &bodyD, &warmS, &airS, &smoothP, &depthLp }) b->reset();
        for (auto& c : itd) for (auto& x : c) x = 0;
        for (auto& v : ap) for (auto& x : v) x.z = 0;
        for (auto& s : voiceState) s = 0;
        envFast = envSlow = longAvg = 0; gain = 1; swellGain = swellTarget = 1; vibPhase = 0; dynCount = 0;
        conv.reset();
    }

    void setParams (const Params& p, bool force = false)
    {
        const bool toneChanged = force || p.tone != params.tone;
        params = p;
        if (toneChanged)
        {
            // TONE 0 = sombre et chaud, 0.5 = équilibré, 1 = clair et aérien
            const double t = (double) p.tone - 0.5;
            lowS.set (1, sr, 220.0, 2.0 - 3.0 * t);
            midP.set (0, sr, 3200.0, -2.5 - 3.0 * t, 1.0);
            highS.set (2, sr, 10000.0, 2.5 + 7.0 * t);
        }
        hallLow.set (1, sr, 300.0, -2.0);
        if (force || timbreKey != p.body + 3.1f * p.warmth + 7.3f * p.air + 13.7f * p.smooth + 29.3f * p.depth)
        {
            timbreKey = p.body + 3.1f * p.warmth + 7.3f * p.air + 13.7f * p.smooth + 29.3f * p.depth;
            // BODY : résonances du bois (modes du corps d'un violon + « colline du chevalet »)
            bodyA.set (0, sr, 280.0, 5.0 * p.body, 3.0);
            bodyB.set (0, sr, 470.0, 3.5 * p.body, 4.0);
            bodyC.set (0, sr, 1050.0, -2.5 * p.body, 1.5);
            bodyD.set (0, sr, 2700.0, 3.0 * p.body, 1.2);
            // WARMTH : rondeur dans le bas-médium
            warmS.set (1, sr, 190.0, (p.warmth - 0.5) * 8.0);
            // AIR : brillance tout en haut (au-delà de 11 kHz)
            airS.set (2, sr, 11500.0, (p.air - 0.4) * 10.0);
            // SMOOTH : enlève la dureté « synthé » vers 3-4 kHz typique des samples
            smoothP.set (0, sr, 3400.0, -9.0 * p.smooth, 1.6);
            // DEPTH : plus on recule dans la salle, plus les aigus directs s'atténuent
            depthLp.set (3, sr, 19000.0 - 13000.0 * p.depth, 0.0, 0.6);
        }
    }
    const Params& getParams() const { return params; }
    int latency() const { return 0; }    // v1.1 : plus aucune latence, même avec LEGATO

    void process (float* L, float* R, int num, const std::vector<MidiNote>& midi = {})
    {
        if (num > (int) tmpL.size()) { tmpL.resize ((size_t) num); tmpR.resize ((size_t) num); wetBufL.resize ((size_t) num); wetBufR.resize ((size_t) num); }
        const Params& p = params;

        // LEGATO : avec les touches (MIDI) si Logic les envoie, sinon il devine à l'oreille
        if (! midi.empty()) midiAge = 0; else midiAge += num;
        const bool useMidi = midiAge < (long long) (30.0 * sr);
        if (useMidi) legMidi.process (L, R, num, midi, p.legato, p.glide);
        else if (p.legato > 0.001f) legato.process (L, R, num, p.legato);

        const int nv = p.ensemble == 0 ? 2 : (p.ensemble == 1 ? 4 : 6);
        const float secGainT = 0.12f + 0.24f * p.section;
        const float spread = 0.35f + 0.6f * p.section;
        const float minGain = 1.0f - 0.45f * p.breath;
        const float swellLen = (0.25f + 0.35f * p.breath) * (float) sr;
        const float vibDepth = p.vibrato * 0.00016f * (float) sr;    // jusqu'à ~±11 cents
        const float vibInc = 2.0f * kPi * (4.6f + 2.0f * p.vibSpeed) / (float) sr;
        const float tailAmt = 0.35f * p.breath + 0.35f * p.hall;

        for (int i = 0; i < num; ++i)
        {
            float xl = L[i], xr = R[i];
            // TONE
            xl = highS.tick (midP.tick (lowS.tick (xl, 0), 0), 0);
            xr = highS.tick (midP.tick (lowS.tick (xr, 1), 1), 1);
            // TIMBRE (page 4)
            xl = smoothP.tick (airS.tick (warmS.tick (bodyD.tick (bodyC.tick (bodyB.tick (bodyA.tick (xl, 0), 0), 0), 0), 0), 0), 0);
            xr = smoothP.tick (airS.tick (warmS.tick (bodyD.tick (bodyC.tick (bodyB.tick (bodyA.tick (xr, 1), 1), 1), 1), 1), 1), 1);

            // BREATH : chaque nouvelle attaque est adoucie puis gonfle comme un archet
            const float a = 0.5f * (std::abs (xl) + std::abs (xr));
            envFast += (a > envFast ? 0.02f : 0.001f) * (a - envFast);
            envSlow += (a > envSlow ? 0.0008f : 0.0001f) * (a - envSlow);
            longAvg += 0.00002f * (envSlow - longAvg);
            if (envFast > 1.6f * envSlow + 1.0e-4f && sinceOnset > 0.25f * (float) sr)
            {
                sinceOnset = 0;
                // nouveauté de l'attaque : 1 = on part du silence, ~0 = une note s'ajoute à un accord déjà tenu
                novelty = juce::jlimit (0.0f, 1.0f, (envFast / (envSlow + 1.0e-4f) - 1.6f) / 4.0f);
                novelty = juce::jmax (novelty, envSlow < 0.15f * longAvg ? 1.0f : 0.0f);
            }
            float target = 1.0f;
            if (sinceOnset < swellLen)
            {
                const float mg = 1.0f - (1.0f - minGain) * novelty;
                target = mg + (1 - mg) * (0.5f - 0.5f * std::cos (kPi * sinceOnset / swellLen));
            }
            sinceOnset += 1.0f;
            gain += 0.004f * (target - gain);
            const float life = 1.0f + 0.10f * p.life * lifeNoise.next();   // LIFE : le son tenu bouge doucement, comme un vrai archet (pas une boucle figée)
            xl *= gain * life; xr *= gain * life;

            // SWELL : chaque note tenue part un peu en retrait, gonfle jusqu'à un sommet,
            // se pose, puis respire lentement (comme les cordes d'une musique de film)
            if (p.swell)
            {
                if (sinceOnset == 0.0f) swellNov = juce::jmax (0.7f, novelty);
                const float ts = sinceOnset / (float) sr;
                float sg;
                const float rise = 0.5f + 2.2f * p.swellTime, settle = rise + 1.5f;
                const float dip = (0.25f + 0.6f * p.swellDepth) * swellNov;
                if (ts < rise) { const float u = ts / rise; const float s0 = 1.0f - dip; sg = s0 + (1.22f - s0) * u * u * (3 - 2 * u); }
                else if (ts < settle) { const float u = (ts - rise) / 1.5f; sg = 1.22f - 0.16f * u * u * (3 - 2 * u); }
                else sg = 1.06f + 0.10f * std::sin (2 * kPi * 0.17f * (ts - settle)) * juce::jmin (1.0f, (ts - settle) / 2.0f);
                swellTarget = sg;
            }
            else swellTarget = 1.0f;
            swellGain += 0.0015f * (swellTarget - swellGain);
            xl *= swellGain; xr *= swellGain;

            // TIMBRE VIVANT : comme de vraies cordes, le son s'éclaircit quand le jeu monte
            // et s'adoucit quand il baisse (pas seulement plus fort / moins fort)
            if (++dynCount >= 32)
            {
                dynCount = 0;
                const float ratio = (envSlow + 1.0e-4f) / (longAvg + 1.0e-4f);
                const float db = juce::jlimit (-6.0f, 6.0f, 10.0f * std::log10 (ratio) * (0.3f + 1.7f * p.dynamics)) * (0.5f + 0.6f * p.breath)
                               + 1.5f * p.life * lifeNoise2.next();
                const float swDb = 14.0f * std::log10 (juce::jmax (0.3f, swellGain));   // le crescendo éclaircit aussi le son

                dynShelf.set (2, sr, 4500.0, db + swDb, 0.6);
            }
            xl = dynShelf.tick (xl, 0); xr = dynShelf.tick (xr, 1);

            // BOW : un peu de mordant d'archet sur les attaques (sans bruit ajouté)
            const float bite = juce::jmax (0.0f, envFast - envSlow) / (envSlow + 1.0e-3f);
            const float bw = p.bow * 0.9f * juce::jmin (1.0f, bite);
            xl += bw * bowBand.tick (xl, 0);
            xr += bw * bowBand.tick (xr, 1);

            // VIBRATO : vraie modulation de hauteur, irrégulière (moins de 0,5 ms de retard)
            {
                vibPhase += vibInc * (1.0f + 0.15f * vibNoise.next());
                if (vibPhase > 2 * kPi) vibPhase -= 2 * kPi;
                const float tsv = sinceOnset / (float) sr;
                const float u = juce::jlimit (0.0f, 1.0f, (tsv - (0.03f + 0.35f * p.vibDelay)) / (0.2f + 0.8f * p.vibDelay));
                const float rampT = 1.0f - novelty * (1.0f - u * u * (3 - 2 * u));
                vibRamp += 0.002f * (rampT - vibRamp);
                const float vd = 2.0f + vibDepth * vibRamp * (1.0f + std::sin (vibPhase));
                vibL.push (xl); vib.push (xr);
                xl = vibL.read (vd); xr = vib.read (vd);
            }

            // QUEUES DE RELÂCHEMENT : la fin des notes s'éteint comme un archet qui quitte la corde
            tail.tick (xl, xr, tailAmt);

            // SECTION : plusieurs musiciens, chacun un peu décalé, un peu moins juste,
            // et avec son propre instrument (phase et timbre différents : pas d'effet chorus)
            float sl = 0, sr2 = 0;
            const float mm = 0.5f * (xl + xr);
            for (int v = 0; v < nv; ++v)
            {
                auto& d = dly[(size_t) v];
                d.push (mm);
                const float hum = 0.35f + 1.3f * p.humanize;
                const float base = (8.0f + (3.0f + 5.5f * (float) v + 2.0f * std::sin ((float) v * 1.7f)) * hum) * 0.001f * (float) sr;
                vPh[(size_t) v] += 2.0f * kPi * (4.7f + 0.37f * (float) v) / (float) sr;
                if (vPh[(size_t) v] > 2 * kPi) vPh[(size_t) v] -= 2 * kPi;
                const float mod = drift[(size_t) v].next() * 0.00045f * hum * (float) sr
                                + p.vibrato * vibRamp * (0.00007f * (float) sr) * (1.0f + std::sin (vPh[(size_t) v]));
                float y = d.read (base + mod);
                y = ap[(size_t) v][1].tick (ap[(size_t) v][0].tick (y));
                voiceState[(size_t) v] += voiceLp[(size_t) v] * (y - voiceState[(size_t) v]);
                y = voiceState[(size_t) v];
                const float pan = (nv == 1 ? 0.0f : -1.0f + 2.0f * (float) v / (float) (nv - 1)) * spread;
                const float ang = (pan + 1.0f) * kPi * 0.25f;
                sl += y * std::cos (ang); sr2 += y * std::sin (ang);
            }
            sSec += 0.002f * (secGainT - sSec);
            const float norm = sSec * std::sqrt (4.0f / (float) nv);
            float ol = xl + sl * norm, orr = xr + sr2 * norm;
            // DEPTH : on recule dans la salle (moins de son direct, moins d'aigus)
            ol = depthLp.tick (ol, 0); orr = depthLp.tick (orr, 1);
            // POSITION : place du pupitre sur scène (gauche = violons, droite = violoncelles)
            // balance à puissance constante + léger retard de l'oreille la plus loin (effet de précédence)
            const float pos = 2.0f * p.position - 1.0f;
            const float gl = std::sqrt (juce::jlimit (0.0f, 1.0f, 0.5f - 0.5f * pos)) * 1.4142f, gr = std::sqrt (juce::jlimit (0.0f, 1.0f, 0.5f + 0.5f * pos)) * 1.4142f;
            itd[0][(size_t) (itdW & 127)] = ol; itd[1][(size_t) (itdW & 127)] = orr;
            const int dd = (int) (std::abs (pos) * 0.0006f * (float) sr);
            if (pos > 0) ol = itd[0][(size_t) ((itdW - dd) & 127)]; else if (pos < 0) orr = itd[1][(size_t) ((itdW - dd) & 127)];
            ++itdW;
            const float pl = (pos > 0 ? ol * (1.0f - 0.5f * pos) : ol + (-pos) * 0.5f * orr) * 0.5f * (gl + 1.0f);
            const float pr = (pos < 0 ? orr * (1.0f + 0.5f * pos) : orr + pos * 0.5f * ol) * 0.5f * (gr + 1.0f);
            const float dist = 1.0f - 0.45f * p.depth;
            tmpL[(size_t) i] = pl * dist;
            tmpR[(size_t) i] = pr * dist;
        }

        // HALL : salle de concert (convolution stéréo)
        for (int i = 0; i < num; ++i) { const float m = 0.5f * (tmpL[(size_t) i] + tmpR[(size_t) i]); wetBufL[(size_t) i] = 0.5f * (tmpL[(size_t) i] + m); wetBufR[(size_t) i] = 0.5f * (tmpR[(size_t) i] + m); }
        float* chans[2] = { wetBufL.data(), wetBufR.data() };
        juce::dsp::AudioBlock<float> blk (chans, 2, (size_t) num);
        juce::dsp::ProcessContextReplacing<float> ctx (blk);
        conv.process (ctx);
        const float wetT = 1.35f * p.hall * (0.85f + 0.6f * p.depth), dryT = 1.0f - 0.25f * p.hall;
        const float sideG = 0.25f + 1.05f * p.width;
        for (int i = 0; i < num; ++i)
        {
            sWet += 0.002f * (wetT - sWet); sDry += 0.002f * (dryT - sDry); sMix += 0.002f * (p.mix - sMix);
            const float wet = sWet, dryG = sDry;
            const float hl = hallLow.tick (wetBufL[(size_t) i], 0), hr = hallLow.tick (wetBufR[(size_t) i], 1);
            float yl = tmpL[(size_t) i] * dryG + hl * wet;
            float yr = tmpR[(size_t) i] * dryG + hr * wet;
            // WIDTH : largeur stéréo
            const float mid = 0.5f * (yl + yr), side = 0.5f * (yl - yr) * sideG;
            yl = mid + side; yr = mid - side;
            L[i] = (1 - sMix) * L[i] + sMix * yl * 0.80f;
            R[i] = (1 - sMix) * R[i] + sMix * yr * 0.80f;
        }
    }

    double getSampleRate() const { return sr; }
    const LegatoRT& getLegato() const { return legato; }
    const LegatoMidi& getLegatoMidi() const { return legMidi; }
    const ReleaseTail& getTail() const { return tail; }

private:
    static constexpr int kVoices = 6;
    double sr = 48000;
    Params params;
    std::array<DelayLine, kVoices> dly; DelayLine vib, vibL;
    std::array<SmoothNoise, kVoices> drift; std::array<float, kVoices> vPh { 0.0f, 1.1f, 2.3f, 3.7f, 4.4f, 5.6f }; SmoothNoise vibNoise;
    std::array<std::array<Allpass1, 2>, kVoices> ap; std::array<float, kVoices> voiceLp {}, voiceState {};
    Biquad lowS, midP, highS, bowBand, hallLow, dynShelf;
    Biquad bodyA, bodyB, bodyC, bodyD, warmS, airS, smoothP, depthLp;
    float timbreKey = -1.0f;
    float itd[2][128] {}; int itdW = 0;
    SmoothNoise lifeNoise2 { 13 };
    float swellGain = 1, swellTarget = 1, swellNov = 1, novelty = 1;
    float sMix = 1, sSec = 0.3f, sWet = 0.8f, sDry = 0.85f, vibRamp = 1;
    SmoothNoise lifeNoise { 11 };
    float envFast = 0, envSlow = 0, longAvg = 0, gain = 1, sinceOnset = 1.0e9f, vibPhase = 0;
    int dynCount = 0;
    std::vector<float> tmpL, tmpR, wetBufL, wetBufR;
    juce::dsp::Convolution conv { juce::dsp::Convolution::NonUniform { 512 } };
    LegatoRT legato;
    LegatoMidi legMidi;
    long long midiAge = 1LL << 40;
    ReleaseTail tail;

    void buildHall()
    {
        // salle synthétique : réflexions précoces + queue en 3 bandes (graves plus longs, aigus plus courts)
        const double rt = 2.6, length = 3.6, pre = 0.024;
        const int N = (int) (length * sr);
        juce::AudioBuffer<float> ir (2, N);
        ir.clear();
        juce::dsp::ProcessSpec spec { sr, (juce::uint32) N, 1 };
        for (int ch = 0; ch < 2; ++ch)
        {
            std::mt19937 r ((unsigned) (50 + ch));
            std::normal_distribution<float> nd (0.0f, 1.0f);
            std::uniform_real_distribution<float> ud (0.0f, 1.0f);
            std::vector<float> late ((size_t) N, 0.0f);
            const double bands[3][3] = { { 0, 600, rt * 1.15 }, { 600, 4000, rt }, { 4000, 0, rt * 0.55 } };
            for (auto& b : bands)
            {
                Biquad f1, f2;
                if (b[0] == 0) { f1.set (3, sr, b[1], 0); f2.set (3, sr, b[1], 0); }
                else if (b[1] == 0) { f1.set (2, sr, b[0], -60); f2.set (2, sr, b[0], -60); }
                else { f1.set (4, sr, std::sqrt (b[0] * b[1]), 0, 0.6); f2 = f1; }
                if (b[1] == 0)  // passe-haut simple : bruit moins sa version passe-bas
                {
                    Biquad lpb; lpb.set (3, sr, b[0], 0);
                    for (int i = 0; i < N; ++i) { const float w = nd (r); late[(size_t) i] += (w - lpb.tick (w, 0)) * (float) std::exp (-6.91 * (i / sr) / b[2]); }
                    continue;
                }
                for (int i = 0; i < N; ++i)
                {
                    const float w = f2.tick (f1.tick (nd (r), 0), 0);
                    late[(size_t) i] += w * (float) std::exp (-6.91 * (i / sr) / b[2]);
                }
            }
            float* d = ir.getWritePointer (ch);
            for (int i = 0; i < N; ++i)
            {
                const double t = i / sr;
                const double fadeIn = juce::jlimit (0.0, 1.0, (t - pre - 0.03) / 0.05);
                d[i] = late[(size_t) i] * 0.06f * (float) fadeIn;
            }
            for (int k = 0; k < 14; ++k)
            {
                const double dd = pre + 0.004 + ud (r) * 0.081;
                const float gk = (float) (0.55 * std::exp (-dd * 18.0)) * (ud (r) < 0.5f ? -1.0f : 1.0f);
                d[(int) (dd * sr)] += gk;
            }
        }
        // niveau : énergie de la salle comparable au son direct
        float e = 0; for (int ch = 0; ch < 2; ++ch) { const float* d = ir.getReadPointer (ch); for (int i = 0; i < N; ++i) e += d[i] * d[i]; }
        ir.applyGain (1.0f / std::sqrt (juce::jmax (1.0e-9f, e / 2.0f)) * 0.35f);
        juce::dsp::ProcessSpec cs { sr, (juce::uint32) juce::jmax (512, (int) tmpL.size()), 2 };
        conv.prepare (cs);
        conv.loadImpulseResponse (std::move (ir), sr, juce::dsp::Convolution::Stereo::yes,
                                  juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
    }
};
} // namespace mo
