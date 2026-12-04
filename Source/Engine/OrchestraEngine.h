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
    bool legato = false;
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
// LEGATO : relie les notes d'une ligne mélodique directement dans l'audio.
// Le signal est retardé de kLook ; l'analyse regarde en avance, repère chaque nouvelle
// note et sa hauteur, puis remplace son attaque par un glissé humain depuis la note précédente.
class Legato
{
public:
    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        look = (int) std::round (0.38 * sampleRate);
        ringSize = 1; while (ringSize < (int) (2.5 * sampleRate)) ringSize <<= 1;
        ring[0].assign ((size_t) ringSize, 0.0f); ring[1].assign ((size_t) ringSize, 0.0f);
        mono.assign ((size_t) ringSize, 0.0f);
        frame = 2048; hop = 256;
        yinBuf.assign ((size_t) frame, 0.0f);
        lp.set (3, sampleRate, 2600.0, 0.0);
        reset();
    }
    void reset()
    {
        std::fill (ring[0].begin(), ring[0].end(), 0.0f); std::fill (ring[1].begin(), ring[1].end(), 0.0f);
        std::fill (mono.begin(), mono.end(), 0.0f);
        n = 0; envFast = envSlow = 0; lastOnset = -1000000; hopCount = 0;
        curPitch = 0; curPitchSince = 0; pendingOnset = -1; active = false; lp.reset();
        planned.clear();
        dbgYinOk = dbgYinAll = dbgOnsets = dbgPitched = dbgNotes = dbgStarted = dbgLate = 0;
    }
    int latency() const { return look; }
    int dbgYinOk = 0, dbgYinAll = 0, dbgOnsets = 0, dbgPitched = 0, dbgNotes = 0, dbgStarted = 0, dbgLate = 0;

    // traite un bloc en place ; amount 0..1 (réglage interne fixe à 0.7 pour la v1)
    void process (float* L, float* R, int num, float amount)
    {
        for (int i = 0; i < num; ++i)
        {
            const int wi = (int) (n & (ringSize - 1));
            ring[0][(size_t) wi] = L[i]; ring[1][(size_t) wi] = R[i];
            const float m = 0.5f * (L[i] + R[i]);
            mono[(size_t) wi] = m;
            analyse (m, amount);

            // sortie retardée
            const long long t = n - look;
            float oL = 0, oR = 0;
            if (t >= 0) { oL = sample (0, t); oR = sample (1, t); }
            if (active && t >= tr.start && t < tr.end) renderTransition (t, oL, oR);
            else if (active && t >= tr.end) active = false;
            if (! active) startNextIfDue (t);
            L[i] = oL; R[i] = oR;
            ++n;
        }
    }

private:
    struct Transition
    {
        long long start = 0, gEnd = 0, end = 0, srcStart = 0, srcEnd = 0;
        int G = 1, X = 1;
        float semis = 0, over = 0, shape = 2, depth = 0.18f;
        double pos = 0;
    };
    struct Pending { long long onset; float semis; float amount; };

    float sr = 48000; int look = 16800, ringSize = 1 << 17, frame = 2048, hop = 256;
    std::vector<float> ring[2], mono, yinBuf;
    long long n = 0;
    float envFast = 0, envSlow = 0; long long lastOnset = -1000000;
    int hopCount = 0;
    float curPitch = 0, candPitch = 0; int candCount = 0; long long curPitchSince = 0, lastGoodTime = -1000000, lastPitchChange = -1000000;
    std::vector<float> newNotePitches;
    long long pendingOnset = -1; float prevPitchAtOnset = 0;
    std::vector<Transition> planned;
    Transition tr; bool active = false;
    Biquad lp;
    std::mt19937 rng { 3 };

    inline float sample (int ch, long long t) const { return ring[(size_t) ch][(size_t) (t & (ringSize - 1))]; }

    float uni (float a, float b) { return std::uniform_real_distribution<float> (a, b) (rng); }

    void analyse (float m, float amount)
    {
        const float a = std::abs (m);
        envFast += (a > envFast ? 0.02f : 0.0012f) * (a - envFast);
        envSlow += (a > envSlow ? 0.0007f : 0.00008f) * (a - envSlow);
        if (envFast > 1.7f * envSlow + 1.0e-4f && n - lastOnset > (long long) (0.2f * sr))
        {
            lastOnset = n; ++dbgOnsets;
            pendingOnset = n;                 // la hauteur de la nouvelle note sera mesurée 70 ms plus tard
            prevPitchAtOnset = (curPitch > 0 && n - curPitchSince > (long long) (0.12f * sr)) ? curPitch : 0.0f;
            newNotePitches.clear();
        }
        if (++hopCount >= hop)
        {
            hopCount = 0;
            const float p = yin();
            ++dbgYinAll; if (p > 0) ++dbgYinOk;
            if (p > 0)
            {
                lastGoodTime = n;
                if (curPitch <= 0) { curPitch = p; curPitchSince = n; candPitch = 0; }
                else if (std::abs (12.0f * std::log2 (p / curPitch)) > 0.6f)
                {
                    // nouvelle hauteur : confirmée sur deux mesures de suite
                    if (candPitch > 0 && std::abs (12.0f * std::log2 (p / candPitch)) < 0.5f) ++candCount; else { candPitch = p; candCount = 1; }
                    if (candCount >= 3)
                    {
                        const float semis = std::round (12.0f * std::log2 (p / curPitch));
                        const bool stablePrev = n - curPitchSince > (long long) (0.12f * sr);
                        if (stablePrev && std::abs (semis) >= 1.0f && std::abs (semis) <= 12.0f)
                        {
                            planned.push_back (plan ({ n - (long long) (frame / 2 + 3 * hop), semis, amount }));
                            ++dbgNotes;
                            lastPitchChange = n;
                        }
                        curPitch = p; curPitchSince = n; candPitch = 0; candCount = 0;
                    }
                }
                else { candPitch = 0; candCount = 0; }
            }
            else if (n - lastGoodTime > (long long) (0.15f * sr)) { curPitch = 0; curPitchSince = n; }

            if (pendingOnset >= 0)
            {
                const long long since = n - pendingOnset;
                if (since >= (long long) (0.03f * sr) && p > 0) newNotePitches.push_back (p);
                if (since >= (long long) (0.085f * sr))
                {
                    if (! newNotePitches.empty()) ++dbgPitched;
                    if (! newNotePitches.empty() && prevPitchAtOnset > 0)
                    {
                        std::sort (newNotePitches.begin(), newNotePitches.end());
                        const float pn = newNotePitches[newNotePitches.size() / 2];
                        const float semis = std::round (12.0f * std::log2 (pn / prevPitchAtOnset));
                        // note répétée (même hauteur) : simple changement d'archet relié
                        if (semis == 0.0f && n - lastPitchChange > (long long) (0.2f * sr)) { planned.push_back (plan ({ pendingOnset, 0.0f, amount })); ++dbgNotes; }
                    }
                    pendingOnset = -1;
                    newNotePitches.clear();
                }
            }
        }
    }

    // YIN monophonique : renvoie 0 si le son n'est pas une note seule et nette (accord, bruit, silence)
    float yin()
    {
        const int W = frame / 2;
        const long long base = n - frame;
        if (base < 0) return 0;
        float energy = 0;
        for (int i = 0; i < frame; ++i) { yinBuf[(size_t) i] = mono[(size_t) ((base + i) & (ringSize - 1))]; energy += yinBuf[(size_t) i] * yinBuf[(size_t) i]; }
        if (energy / (float) frame < 1.0e-6f) return 0;
        const int tauMin = (int) (sr / 1400.0f), tauMax = juce::jmin (W - 2, (int) (sr / 160.0f));
        float run = 0; int best = -1; float bestVal = 1;
        std::vector<float>& d = scratch; d.assign ((size_t) tauMax + 2, 0.0f);
        for (int tau = 1; tau <= tauMax + 1; ++tau)
        {
            float s = 0;
            for (int j = 0; j < W; j += 2) { const float df = yinBuf[(size_t) j] - yinBuf[(size_t) (j + tau)]; s += df * df; }
            run += s;
            d[(size_t) tau] = run > 0 ? s * (float) tau / run : 1.0f;
        }
        for (int tau = tauMin; tau <= tauMax; ++tau)
            if (d[(size_t) tau] < 0.32f) { while (tau + 1 <= tauMax && d[(size_t) (tau + 1)] < d[(size_t) tau]) ++tau; best = tau; bestVal = d[(size_t) tau]; break; }
        if (best < 0 || bestVal > 0.32f) return 0;
        const float a0 = d[(size_t) (best - 1)], a1 = d[(size_t) best], a2 = d[(size_t) (best + 1)];
        const float den = a0 - 2 * a1 + a2;
        const float t = best + (std::abs (den) > 1e-9f ? 0.5f * (a0 - a2) / den : 0.0f);
        return sr / t;
    }
    std::vector<float> scratch;

    Transition plan (const Pending& p)
    {
        const float a = p.amount;
        const float ab = std::abs (p.semis);
        float gl;
        if (ab == 0) gl = 0;
        else if (ab <= 2) gl = uni (0.035f, 0.06f);
        else { gl = (0.05f + 0.028f * ab) * uni (0.8f, 1.2f); if (uni (0, 1) < 0.35f) gl *= 0.55f; }
        gl = juce::jmin (0.16f, gl * (0.4f + 0.9f * a));
        Transition x;
        x.G = juce::jmax (1, (int) (gl * sr));
        x.shape = uni (1.5f, 2.4f);
        x.over = (p.semis == 0 ? 0.0f : (p.semis > 0 ? 1.0f : -1.0f)) * uni (0.08f, 0.16f);
        x.semis = p.semis;
        x.X = (int) (uni (0.07f, 0.1f) * sr);
        x.depth = uni (0.12f, 0.25f);
        x.gEnd = p.onset + (long long) (uni (-0.03f, 0.01f) * sr);
        const int H = (int) (0.035f * sr);
        x.start = x.gEnd - x.G - (long long) (0.05f * sr);
        x.end = x.gEnd + H + x.X;
        x.srcStart = p.onset - (long long) (0.45f * sr);
        x.srcEnd = p.onset - (long long) (0.02f * sr);
        x.pos = (double) (x.start - x.srcStart);
        return x;
    }

    void startNextIfDue (long long t)
    {
        while (! planned.empty())
        {
            std::sort (planned.begin(), planned.end(), [] (const Transition& a, const Transition& b) { return a.start < b.start; });
            const Transition& x = planned.front();
            if (x.start < t) { planned.erase (planned.begin()); ++dbgLate; continue; }   // trop tard : la note reste telle quelle
            if (x.start > t) return;                                                      // pas encore
            tr = x; active = true; ++dbgStarted;
            planned.erase (planned.begin());
            return;
        }
    }

    // lecture « ping-pong » de la fin de la note précédente
    float srcAt (int ch, double pos) const
    {
        const double len = (double) (tr.srcEnd - tr.srcStart);
        double p = std::fmod (pos, 2.0 * len); if (p < 0) p += 2.0 * len;
        if (p > len) p = 2.0 * len - p;
        const double abs = (double) tr.srcStart + p;
        const long long i = (long long) std::floor (abs); const float f = (float) (abs - (double) i);
        return sample (ch, i) * (1.0f - f) + sample (ch, i + 1) * f;
    }

    void renderTransition (long long t, float& oL, float& oR)
    {
        const long long k = t - tr.start;
        const long long g0 = tr.gEnd - tr.G - tr.start;
        float semi;
        if (k < g0) semi = 0;
        else if (k < g0 + tr.G) semi = (tr.semis + tr.over) * std::pow ((float) (k - g0) / (float) tr.G, tr.shape);
        else semi = tr.semis + tr.over * std::exp (-(float) (k - g0 - tr.G) / (0.03f * sr));
        const float rate = std::pow (2.0f, semi / 12.0f);
        float sL = srcAt (0, tr.pos), sR = srcAt (1, tr.pos);
        tr.pos += rate;

        // changement d'archet : un peu plus doux et plus sombre autour de la liaison
        const long long span = juce::jmax ((long long) tr.G, (long long) (0.06f * sr));
        const long long c0 = (tr.gEnd - tr.start) - span, c1 = (tr.gEnd - tr.start) + (long long) (0.035f * sr);
        float win = 0;
        if (k >= c0 && k < c1) win = std::sin (kPi * (float) (k - c0) / (float) (c1 - c0));
        const float dL = lp.tick (sL, 0), dR = lp.tick (sR, 1);
        sL = (sL * (1 - 0.6f * win) + dL * 0.6f * win) * (1 - tr.depth * win);
        sR = (sR * (1 - 0.6f * win) + dR * 0.6f * win) * (1 - tr.depth * win);

        const long long L = tr.end - tr.start;
        const int fin = (int) (0.012f * sr);
        float w = 1;
        if (k < fin) w = (float) k / (float) fin;
        if (k >= L - tr.X) { const float c = std::cos (0.5f * kPi * (float) (k - (L - tr.X)) / (float) tr.X); w *= c * c; }
        oL = sL * w + oL * (1 - w);
        oR = sR * w + oR * (1 - w);
    }
};

//==============================================================================
class Engine
{
public:
    void prepare (double sampleRate, int maxBlock)
    {
        sr = sampleRate;
        for (auto& d : dly) d.prepare ((int) (0.08 * sr) + 8);
        vib.prepare ((int) (0.02 * sr) + 8);
        legato.prepare (sampleRate);
        for (int v = 0; v < kVoices; ++v) { drift[(size_t) v] = SmoothNoise ((unsigned) (100 + v)); drift[(size_t) v].setRate (0.25f + 0.08f * (float) v, (float) sr); }
        vibNoise = SmoothNoise (7); vibNoise.setRate (0.7f, (float) sr);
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
        vib.reset(); legato.reset();
        for (auto* b : { &lowS, &midP, &highS, &bowBand, &hallLow }) b->reset();
        envFast = envSlow = 0; gain = 1; vibPhase = 0;
        conv.reset();
    }

    void setParams (const Params& p, bool force = false)
    {
        const bool toneChanged = force || p.tone != params.tone;
        params = p;
        if (toneChanged)
        {
            // TONE 0 = sombre et chaud, 0.5 = réglage de la démo, 1 = clair et aérien
            const double t = (double) p.tone - 0.5;
            lowS.set (1, sr, 220.0, 2.0 - 3.0 * t);
            midP.set (0, sr, 3200.0, -2.5 - 3.0 * t, 1.0);
            highS.set (2, sr, 10000.0, 2.5 + 7.0 * t);
        }
        hallLow.set (1, sr, 300.0, -2.0);
    }
    const Params& getParams() const { return params; }
    int latency() const { return params.legato ? legato.latency() : 0; }

    void process (float* L, float* R, int num)
    {
        if (num > (int) tmpL.size()) { tmpL.resize ((size_t) num); tmpR.resize ((size_t) num); wetBufL.resize ((size_t) num); wetBufR.resize ((size_t) num); }
        const Params& p = params;

        if (p.legato) legato.process (L, R, num, 0.7f);

        const int nv = p.ensemble == 0 ? 2 : (p.ensemble == 1 ? 4 : 6);
        const float secGain = 0.10f + 0.20f * p.section;
        const float spread = 0.35f + 0.6f * p.section;
        const float minGain = 1.0f - 0.45f * p.breath;
        const float swellLen = (0.25f + 0.35f * p.breath) * (float) sr;
        const float vibDepth = p.vibrato * 0.00018f * (float) sr;    // jusqu'à ~±12 cents
        const float vibInc = 2.0f * kPi * 5.2f / (float) sr;

        for (int i = 0; i < num; ++i)
        {
            float xl = L[i], xr = R[i];
            // TONE
            xl = highS.tick (midP.tick (lowS.tick (xl, 0), 0), 0);
            xr = highS.tick (midP.tick (lowS.tick (xr, 1), 1), 1);

            // BREATH : chaque nouvelle attaque est adoucie puis gonfle comme un archet
            const float a = 0.5f * (std::abs (xl) + std::abs (xr));
            envFast += (a > envFast ? 0.02f : 0.001f) * (a - envFast);
            envSlow += (a > envSlow ? 0.0008f : 0.0001f) * (a - envSlow);
            if (envFast > 1.6f * envSlow + 1.0e-4f && sinceOnset > 0.25f * (float) sr) sinceOnset = 0;
            float target = 1.0f;
            if (sinceOnset < swellLen) target = minGain + (1 - minGain) * (0.5f - 0.5f * std::cos (kPi * sinceOnset / swellLen));
            sinceOnset += 1.0f;
            gain += 0.004f * (target - gain);
            xl *= gain; xr *= gain;

            // BOW : un peu de mordant d'archet sur les attaques (sans bruit ajouté)
            const float bite = juce::jmax (0.0f, envFast - envSlow) / (envSlow + 1.0e-3f);
            const float bw = p.bow * 0.9f * juce::jmin (1.0f, bite);
            xl += bw * bowBand.tick (xl, 0);
            xr += bw * bowBand.tick (xr, 1);

            // VIBRATO : léger, irrégulier (pas une sinusoïde parfaite)
            const float m = 0.5f * (xl + xr);
            vib.push (m);
            vibPhase += vibInc * (1.0f + 0.15f * vibNoise.next());
            if (vibPhase > 2 * kPi) vibPhase -= 2 * kPi;
            const float vd = 4.0f + vibDepth * (1.0f + std::sin (vibPhase));
            const float vibOut = vib.read (vd) - vib.read (4.0f + vibDepth);   // composante modulée seule
            xl += vibOut * p.vibrato; xr += vibOut * p.vibrato;

            // SECTION : plusieurs musiciens, chacun un peu décalé et un peu moins juste
            float sl = 0, sr2 = 0;
            const float mm = 0.5f * (xl + xr);
            for (int v = 0; v < nv; ++v)
            {
                auto& d = dly[(size_t) v];
                d.push (mm);
                const float base = (14.0f + 6.0f * (float) v + 2.0f * std::sin ((float) v * 1.7f)) * 0.001f * (float) sr;
                const float mod = drift[(size_t) v].next() * 0.0006f * (float) sr;
                const float y = d.read (base + mod);
                const float pan = (nv == 1 ? 0.0f : -1.0f + 2.0f * (float) v / (float) (nv - 1)) * spread;
                const float ang = (pan + 1.0f) * kPi * 0.25f;
                sl += y * std::cos (ang); sr2 += y * std::sin (ang);
            }
            const float norm = secGain * std::sqrt (4.0f / (float) nv);
            tmpL[(size_t) i] = xl + sl * norm;
            tmpR[(size_t) i] = xr + sr2 * norm;
        }

        // HALL : salle de concert (convolution stéréo)
        for (int i = 0; i < num; ++i) { wetBufL[(size_t) i] = 0.5f * (tmpL[(size_t) i] + 0.5f * (tmpL[(size_t) i] + tmpR[(size_t) i])); wetBufR[(size_t) i] = 0.5f * (tmpR[(size_t) i] + 0.5f * (tmpL[(size_t) i] + tmpR[(size_t) i])); }
        float* chans[2] = { wetBufL.data(), wetBufR.data() };
        juce::dsp::AudioBlock<float> blk (chans, 2, (size_t) num);
        juce::dsp::ProcessContextReplacing<float> ctx (blk);
        conv.process (ctx);
        const float wet = 1.35f * p.hall, dryG = 1.0f - 0.25f * p.hall;
        for (int i = 0; i < num; ++i)
        {
            const float hl = hallLow.tick (wetBufL[(size_t) i], 0), hr = hallLow.tick (wetBufR[(size_t) i], 1);
            const float yl = tmpL[(size_t) i] * dryG + hl * wet;
            const float yr = tmpR[(size_t) i] * dryG + hr * wet;
            // MIX + gain de compensation doux
            L[i] = (1 - p.mix) * L[i] + p.mix * yl * 0.82f;
            R[i] = (1 - p.mix) * R[i] + p.mix * yr * 0.82f;
        }
    }

    double getSampleRate() const { return sr; }
    const Legato& getLegato() const { return legato; }

private:
    static constexpr int kVoices = 6;
    double sr = 48000;
    Params params;
    std::array<DelayLine, kVoices> dly; DelayLine vib;
    std::array<SmoothNoise, kVoices> drift; SmoothNoise vibNoise;
    Biquad lowS, midP, highS, bowBand, hallLow;
    float envFast = 0, envSlow = 0, gain = 1, sinceOnset = 1.0e9f, vibPhase = 0;
    std::vector<float> tmpL, tmpR, wetBufL, wetBufR;
    juce::dsp::Convolution conv { juce::dsp::Convolution::NonUniform { 512 } };
    Legato legato;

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
