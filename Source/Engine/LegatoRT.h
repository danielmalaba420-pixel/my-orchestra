// LEGATO temps réel, SANS LATENCE (v1.1)
// Dès qu'une nouvelle note attaque, on garde la note précédente qui continue de chanter
// (sa fin est relue en boucle douce), on mesure la hauteur de la nouvelle note (~30 ms),
// puis on fait glisser la note tenue jusqu'à la nouvelle hauteur et on fond dans la vraie note.
// L'attaque de la nouvelle note est ainsi remplacée par une liaison, sans aucun retard ajouté.
#pragma once
// (inclus à l'intérieur du namespace mo, après Biquad)
class LegatoRT
{
public:
    int dbgOnsets = 0, dbgLinked = 0, dbgReleased = 0, dbgPitchTrig = 0;

    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        ringSize = 1; while (ringSize < (int) (1.5 * sampleRate)) ringSize <<= 1;
        for (auto& r : ring) r.assign ((size_t) ringSize, 0.0f);
        mono.assign ((size_t) ringSize, 0.0f);
        frame = sampleRate > 60000 ? 2048 : 1024;
        hop = frame / 4;
        yinBuf.assign ((size_t) frame, 0.0f);
        scratch.assign ((size_t) frame, 0.0f);
        lp.set (3, sampleRate, 2600.0, 0.0);
        reset();
    }

    void reset()
    {
        for (auto& r : ring) std::fill (r.begin(), r.end(), 0.0f);
        std::fill (mono.begin(), mono.end(), 0.0f);
        n = 0; envFast = envSlow = 0; lastOnset = -1000000; hopCount = 0;
        curPitch = 0; curPitchSince = 0; lastGood = -1000000; cand = 0; candCount = 0;
        state = Idle; lp.reset();
        dbgOnsets = dbgLinked = dbgReleased = dbgPitchTrig = 0;
    }

    void process (float* L, float* R, int num, float amount)
    {
        pendingAmount = amount;
        for (int i = 0; i < num; ++i)
        {
            const int wi = (int) (n & (ringSize - 1));
            ring[0][(size_t) wi] = L[i]; ring[1][(size_t) wi] = R[i];
            const float m = 0.5f * (L[i] + R[i]);
            mono[(size_t) wi] = m;

            // 1) attaque rapide : on réagit en quelques millisecondes
            const float a = std::abs (m);
            envFast += (a > envFast ? 0.06f : 0.0015f) * (a - envFast);
            envSlow += (a > envSlow ? 0.0012f : 0.00015f) * (a - envSlow);
            const bool onset = envFast > 1.8f * envSlow + 2.0e-4f && n - lastOnset > (long long) (0.12f * sr);
            if (onset)
            {
                lastOnset = n; ++dbgOnsets;
                // seulement si la note précédente était une note seule, nette et tenue
                if (state == Idle && curPitch > 0 && n - curPitchSince > (long long) (0.10f * sr) && n - lastGood < (long long) (0.03f * sr))
                {
#ifdef MO_DEBUG_LEGATO
                    std::fprintf (stderr, "TRIG %f onset 0 %f\n", (double) n / sr, (double) curPitch);
#endif
                    beginHold (amount, 0.012f);
                }
            }

            // 2) suivi de hauteur (YIN), une mesure toutes les ~6 ms
            if (++hopCount >= hop) { hopCount = 0; trackPitch(); }

            // 3) rendu
            float oL = L[i], oR = R[i];
            if (state != Idle) render (oL, oR);
            L[i] = oL; R[i] = oR;
            ++n;
        }
    }

private:
    enum State { Idle, Hold, Glide };
    State state = Idle;
    float sr = 48000; int ringSize = 1 << 16, frame = 1024, hop = 256;
    std::vector<float> ring[2], mono, yinBuf, scratch;
    long long n = 0, lastOnset = -1000000, curPitchSince = 0, lastGood = -1000000;
    float envFast = 0, envSlow = 0, curPitch = 0, cand = 0; int candCount = 0, hopCount = 0;
    Biquad lp;
    std::mt19937 rng { 3 };

    // la transition en cours
    long long tStart = 0, srcStart = 0, srcEnd = 0, holdDeadline = 0, glideStart = 0, xfStart = 0;
    double pos = 0;
    float oldPitch = 0, semis = 0, over = 0, shape = 2, depth = 0.18f, amt = 0.7f;
    int G = 1, X = 1, fadeIn = 1;
    bool releasing = false; long long relStart = 0; int relLen = 1;

    float holdCand = 0, pendingAmount = 0; int unvoicedRun = 0; float movedPrev = 0;
    float uni (float a, float b) { return std::uniform_real_distribution<float> (a, b) (rng); }
    inline float sample (int ch, long long t) const { return ring[(size_t) ch][(size_t) (t & (ringSize - 1))]; }

    void beginHold (float amount, float back)
    {
        state = Hold; amt = amount; releasing = false;
        tStart = n;
        oldPitch = curPitch;
        srcEnd = n - (long long) (back * sr);                    // juste avant la nouvelle note
        srcStart = srcEnd - (long long) (0.22f * sr);
        pos = (double) (srcEnd - srcStart);                      // on repart de la fin, puis aller-retour
        holdDeadline = n + (long long) (0.075f * sr);           // si pas de hauteur à temps : on lâche
        fadeIn = juce::jmax (1, (int) (0.004f * sr));
        depth = uni (0.12f, 0.22f);
        holdCand = 0;
    }

    void startGlide (float newPitch)
    {
        semis = std::round (12.0f * std::log2 (newPitch / oldPitch));
        if (std::abs (semis) > 12.0f || semis == 0.0f) { release(); return; }
        const float ab = std::abs (semis);
        float gl;
        if (ab == 0) gl = 0.0f;
        else if (ab <= 2) gl = uni (0.03f, 0.05f);
        else { gl = (0.04f + 0.02f * ab) * uni (0.8f, 1.2f); if (uni (0, 1) < 0.35f) gl *= 0.6f; }
        gl = juce::jmin (0.14f, gl * (0.4f + 0.9f * amt));
        G = juce::jmax (1, (int) (gl * sr));
        shape = uni (1.5f, 2.3f);
        over = (semis == 0 ? 0.0f : (semis > 0 ? 1.0f : -1.0f)) * uni (0.06f, 0.14f);
        X = (int) (uni (0.06f, 0.09f) * sr);
        glideStart = n;
        xfStart = n + G + (long long) (0.02f * sr);
        state = Glide;
        ++dbgLinked;
    }

    void release()
    {
#ifdef MO_DEBUG_LEGATO
        std::fprintf (stderr, "REL %f %f\n", (double) n / sr, (double) semis);
#endif
        releasing = true; relStart = n; relLen = juce::jmax (1, (int) (0.012f * sr)); ++dbgReleased;
    }

    void trackPitch()
    {
        const float p = yin();
        unvoicedRun = p > 0 ? 0 : unvoicedRun + 1;

        // 2e déclencheur : la hauteur bouge alors que le son continue (attaque douce, archet lié)
        if (state == Idle && pendingAmount > 0 && curPitch > 0 && n - curPitchSince > (long long) (0.10f * sr)
            && n - lastOnset > (long long) (0.08f * sr) && envFast > 0.35f * envSlow)
        {
            // la nouvelle hauteur doit être confirmée deux fois de suite, et ne pas être une simple harmonique
            const float dv = p > 0 ? 12.0f * std::log2 (p / curPitch) : 0.0f;
            const bool harmonic = std::abs (dv - 12.0f) < 0.4f || std::abs (dv + 12.0f) < 0.4f || std::abs (dv - 19.02f) < 0.4f;
            bool moved = false;
            if (p > 0 && std::abs (dv) > 0.7f && std::abs (dv) <= 12.5f && ! harmonic)
            {
                moved = movedPrev > 0 && std::abs (12.0f * std::log2 (p / movedPrev)) < 0.4f;
                movedPrev = p;
            }
            else movedPrev = 0;
            if (moved)
            {
                ++dbgPitchTrig; lastOnset = n;
#ifdef MO_DEBUG_LEGATO
                std::fprintf (stderr, "TRIG %f %s %f %f\n", (double) n / sr, moved ? "moved" : "unv", (double) p, (double) curPitch);
#endif
                beginHold (pendingAmount, 0.035f);
            }
        }

        if (p > 0)
        {
            lastGood = n;
            if (curPitch <= 0) { curPitch = p; curPitchSince = n; candCount = 0; }
            else if (std::abs (12.0f * std::log2 (p / curPitch)) > 0.6f)
            {
                if (cand > 0 && std::abs (12.0f * std::log2 (p / cand)) < 0.5f) ++candCount; else { cand = p; candCount = 1; }
                if (candCount >= 2) { curPitch = p; curPitchSince = n; candCount = 0; }
            }
            else candCount = 0;
        }
        else if (n - lastGood > (long long) (0.12f * sr)) { curPitch = 0; curPitchSince = n; }


        if (state == Hold && ! releasing)
        {
            // la fenêtre d'analyse doit être entièrement dans la nouvelle note
            if (n - tStart >= frame && p > 0)
            {
                if (holdCand > 0 && std::abs (12.0f * std::log2 (p / holdCand)) < 0.5f) { startGlide (0.5f * (p + holdCand)); return; }
                holdCand = p;
            }
            if (n >= holdDeadline) release();
        }
    }

    // YIN : renvoie 0 si ce n'est pas une note seule et nette
    float yin()
    {
        const int W = frame / 2;
        const long long base = n - frame;
        if (base < 0) return 0;
        float energy = 0;
        for (int i = 0; i < frame; ++i) { const float v = mono[(size_t) ((base + i) & (ringSize - 1))]; yinBuf[(size_t) i] = v; energy += v * v; }
        if (energy / (float) frame < 1.0e-6f) return 0;
        const int tauMin = (int) (sr / 1500.0f), tauMax = juce::jmin (W - 2, (int) (sr / 175.0f));
        auto& d = scratch;
        float run = 0;
        for (int tau = 1; tau <= tauMax + 1; ++tau)
        {
            float s = 0;
            for (int j = 0; j < W; ++j) { const float df = yinBuf[(size_t) j] - yinBuf[(size_t) (j + tau)]; s += df * df; }
            run += s;
            d[(size_t) tau] = run > 0 ? s * (float) tau / run : 1.0f;
        }
        int best = -1;
        for (int tau = tauMin; tau <= tauMax; ++tau)
            if (d[(size_t) tau] < 0.3f) { while (tau + 1 <= tauMax && d[(size_t) (tau + 1)] < d[(size_t) tau]) ++tau; best = tau; break; }
        if (best < 1) return 0;
        const float a0 = d[(size_t) (best - 1)], a1 = d[(size_t) best], a2 = d[(size_t) (best + 1)];
        const float den = a0 - 2 * a1 + a2;
        return sr / ((float) best + (std::abs (den) > 1e-9f ? 0.5f * (a0 - a2) / den : 0.0f));
    }

    float srcAt (int ch, double p) const
    {
        const double len = (double) (srcEnd - srcStart);
        double q = std::fmod (p, 2.0 * len); if (q < 0) q += 2.0 * len;
        if (q > len) q = 2.0 * len - q;
        const double ab = (double) srcStart + q;
        const long long i = (long long) std::floor (ab); const float f = (float) (ab - (double) i);
        return sample (ch, i) * (1.0f - f) + sample (ch, i + 1) * f;
    }

    void render (float& oL, float& oR)
    {
        float semi = 0;
        if (state == Glide)
        {
            const long long k = n - glideStart;
            if (k < G) semi = (semis + over) * std::pow ((float) k / (float) G, shape);
            else semi = semis + over * std::exp (-(float) (k - G) / (0.03f * sr));
        }
        const float rate = std::pow (2.0f, semi / 12.0f);
        float sL = srcAt (0, pos), sR = srcAt (1, pos);
        pos += rate;

        // changement d'archet : un peu plus doux et plus sombre au moment de la liaison
        float win = 0.0f;
        if (state == Glide)
        {
            const float life = ((float) (n - glideStart) + 0.03f * sr) / (0.12f * sr);
            win = life > 0.0f && life < 1.0f ? std::sin (kPi * life) : 0.0f;
        }
        const float dL = lp.tick (sL, 0), dR = lp.tick (sR, 1);
        sL = (sL * (1 - 0.6f * win) + dL * 0.6f * win) * (1 - depth * win);
        sR = (sR * (1 - 0.6f * win) + dR * 0.6f * win) * (1 - depth * win);

        float w = 1.0f;                                       // part de la note tenue
        const long long k0 = n - tStart;
        if (k0 < fadeIn) w = (float) k0 / (float) fadeIn;
        if (state == Glide && n >= xfStart)
        {
            const float x = (float) (n - xfStart) / (float) X;
            if (x >= 1.0f) { state = Idle; return; }
            const float c = std::cos (0.5f * kPi * x); w *= c * c;
        }
        if (releasing)
        {
            const float x = (float) (n - relStart) / (float) relLen;
            if (x >= 1.0f) { state = Idle; releasing = false; return; }
            w *= 1.0f - x;
        }
        oL = sL * w + oL * (1 - w);
        oR = sR * w + oR * (1 - w);
    }
};
