// LEGATO piloté par les touches (MIDI) — v2
// Le plugin voit la note exacte et la force de frappe. Quand une note forte arrive alors que la
// précédente est encore tenue, on prend le son de la note précédente et on le fait glisser
// jusqu'à la nouvelle hauteur avec une transposition PSOLA (grains synchronisés sur la période) :
// le timbre du violon est gardé (pas d'effet « chipmunk »), et l'audio n'est jamais lu à l'envers.
// Puis on fond dans la vraie nouvelle note quand elle a pris sa place. Aucune latence.
#pragma once
// (inclus à l'intérieur du namespace mo)

struct MidiNote { int pos; int note; int vel; bool on; };

class LegatoMidi
{
public:
    int dbgNotes = 0, dbgGlides = 0;

    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        ringSize = 1; while (ringSize < (int) (1.0 * sampleRate)) ringSize <<= 1;
        for (auto& r : ring) r.assign ((size_t) ringSize, 0.0f);
        srcLen = (int) (0.30f * sr);
        for (auto& s : src) s.assign ((size_t) srcLen, 0.0f);
        olaSize = 1; while (olaSize < (int) (0.08 * sampleRate)) olaSize <<= 1;
        for (auto& o : ola) o.assign ((size_t) olaSize, 0.0f);
        reset();
    }

    void reset()
    {
        for (auto& r : ring) std::fill (r.begin(), r.end(), 0.0f);
        for (auto& o : ola) std::fill (o.begin(), o.end(), 0.0f);
        n = 0; held.clear(); state = Idle; env = 0; lastNoteOff = -1000000; lastOffNote = -1;
        dbgNotes = dbgGlides = 0;
    }

    // amount : molette LEGATO (0..1). speed : vitesse du glissé (0 = lent, 1 = rapide)
    void process (float* L, float* R, int num, const std::vector<MidiNote>& ev, float amount, float speed)
    {
        size_t e = 0;
        for (int i = 0; i < num; ++i)
        {
            while (e < ev.size() && ev[e].pos <= i) handle (ev[e++], amount, speed);

            const int wi = (int) (n & (ringSize - 1));
            ring[0][(size_t) wi] = L[i]; ring[1][(size_t) wi] = R[i];
            const float a = 0.5f * (std::abs (L[i]) + std::abs (R[i]));
            env += (a > env ? 0.01f : 0.0005f) * (a - env);

            if (state != Idle)
            {
                float gl, gr; renderGlide (gl, gr);
                const float w = mixWeight();
                L[i] = gl * w + L[i] * (1.0f - w);
                R[i] = gr * w + R[i] * (1.0f - w);
            }
            ++n;
        }
        while (e < ev.size()) handle (ev[e++], amount, speed);
    }

    bool isGliding() const { return state != Idle; }

private:
    enum State { Idle, Glide };
    State state = Idle;
    float sr = 48000;
    int ringSize = 1 << 16, srcLen = 1, olaSize = 4096;
    std::vector<float> ring[2], src[2], ola[2];
    long long n = 0, lastNoteOff = -1000000; int lastOffNote = -1;
    std::vector<int> held;
    float env = 0;
    std::mt19937 rng { 7 };
    float uni (float a, float b) { return std::uniform_real_distribution<float> (a, b) (rng); }

    // transition en cours
    long long t0 = 0; float P0 = 100, semis = 0, over = 0, shape = 1.8f, oldLevel = 0, power = 0.5f;
    int G = 1, X = 1; long long xfStart = -1; long long nextMark = 0; double srcTime = 0, markOrigin = 0; int srcDir = 1;
    int fadeIn = 1;

    void handle (const MidiNote& m, float amount, float speed)
    {
        if (! m.on)
        {
            held.erase (std::remove (held.begin(), held.end(), m.note), held.end());
            lastNoteOff = n; lastOffNote = m.note;
            return;
        }
        ++dbgNotes;
        // note précédente : encore tenue (jeu lié), ou lâchée il y a moins de 40 ms (les doigts se croisent)
        int prev = -1;
        if (held.size() == 1) prev = held[0];
        else if (held.empty() && n - lastNoteOff < (long long) (0.04f * sr)) prev = lastOffNote;
        held.push_back (m.note);

        if (amount <= 0.001f || prev < 0 || prev == m.note || state != Idle) return;
        // seulement les frappes fortes : plus la molette est haute, moins il faut frapper fort
        const int need = (int) std::round (118.0f - 60.0f * amount);
        if (m.vel < need) return;
        const float d = (float) (m.note - prev);
        if (std::abs (d) > 12.0f) return;
        power = juce::jlimit (0.0f, 1.0f, (float) (m.vel - need) / (float) juce::jmax (1, 127 - need));
        startGlide (prev, d, speed);
    }

    void startGlide (int prevNote, float d, float speed)
    {
        const float f0 = 440.0f * std::pow (2.0f, ((float) prevNote - 69.0f) / 12.0f);
        P0 = sr / f0;
        // copie du son de la note précédente juste avant la nouvelle touche
        const long long end = n - 1, start = end - srcLen + 1;
        for (int k = 0; k < srcLen; ++k)
            for (int c = 0; c < 2; ++c) src[(size_t) c][(size_t) k] = ring[(size_t) c][(size_t) ((start + k) & (ringSize - 1))];
        for (auto& o : ola) std::fill (o.begin(), o.end(), 0.0f);
        P0 = refinePeriod (P0);
        semis = d;
        const float ab = std::abs (d);
        // durée du glissé : plus long pour les grands intervalles, un peu humain (jamais deux fois pareil)
        float g = (0.10f + 0.022f * ab) * uni (0.85f, 1.15f) * (1.35f - 0.7f * speed) * (1.1f - 0.25f * power);
        G = juce::jmax (1, (int) (juce::jlimit (0.06f, 0.45f, g) * sr));
        shape = uni (1.6f, 2.4f);
        over = (d > 0 ? 1.0f : -1.0f) * uni (0.04f, 0.10f) * (0.5f + power);
        oldLevel = env;
        t0 = n; xfStart = -1; X = (int) (uni (0.09f, 0.14f) * sr);
        fadeIn = juce::jmax (1, (int) (0.003f * sr));
        srcTime = (double) srcLen - 2.0 * P0 - 1.0; srcDir = -1;   // on part de la fin (le plus récent)
        markOrigin = srcTime;
        nextMark = n;
        state = Glide; ++dbgGlides;
    }

    // période exacte de la note source (autocorrélation autour de la valeur attendue)
    float refinePeriod (float expect) const
    {
        const int W = juce::jmin (srcLen / 2, (int) (0.08f * sr));
        const int base = srcLen - W - (int) (expect * 1.1f) - 2;
        if (base < 0) return expect;
        double best = -1e30; float bestP = expect;
        for (float pp = expect * 0.96f; pp <= expect * 1.04f; pp += 0.25f)
        {
            const int ip = (int) pp; const float fr = pp - (float) ip;
            double s = 0, e1 = 0, e2 = 0;
            for (int j = 0; j < W; ++j)
            {
                const float a = src[0][(size_t) (base + j)] + src[1][(size_t) (base + j)];
                const float b0 = src[0][(size_t) (base + j + ip)] + src[1][(size_t) (base + j + ip)];
                const float b1 = src[0][(size_t) (base + j + ip + 1)] + src[1][(size_t) (base + j + ip + 1)];
                const float b = b0 * (1 - fr) + b1 * fr;
                s += a * b; e1 += a * a; e2 += b * b;
            }
            const double c = s / std::sqrt (e1 * e2 + 1e-12);
            if (c > best) { best = c; bestP = pp; }
        }
        return bestP;
    }

    float semiAt (long long k) const
    {
        if (k < G) { const float u = (float) k / (float) G; const float s = u * u * (3 - 2 * u); return (semis + over) * std::pow (s, shape * 0.6f); }
        return semis + over * std::exp (-(float) (k - G) / (0.04f * sr));
    }

    // PSOLA : un grain (2 périodes, fenêtre de Hann) est posé à chaque nouvelle période de sortie
    void renderGlide (float& outL, float& outR)
    {
        const int P = (int) std::round (P0);
        while (nextMark <= n + P)
        {
            const float ratio = std::pow (2.0f, semiAt (nextMark - t0) / 12.0f);
            const float Pout = P0 / ratio;
            const float norm = juce::jlimit (0.3f, 1.2f, Pout / P0);
            // le grain est toujours centré sur une marque de période de la note source (même phase à chaque grain)
            const int c = (int) std::lround (markOrigin + std::round ((srcTime - markOrigin) / (double) P0) * (double) P0);
            for (int j = -P; j < P; ++j)
            {
                const int si = c + j; if (si < 0 || si >= srcLen) continue;
                const float w = 0.5f - 0.5f * std::cos (kPi * (float) (j + P) / (float) P);
                const long long oi = nextMark + j; if (oi < n) continue;
                const size_t o = (size_t) (oi & (olaSize - 1));
                ola[0][o] += src[0][(size_t) si] * w * norm;
                ola[1][o] += src[1][(size_t) si] * w * norm;
            }
            nextMark += juce::jmax (8, (int) std::round (Pout));
            // on avance dans la note source à vitesse réelle, en aller-retour de grain en grain (jamais à l'envers)
            // une période source par grain : jamais de grain répété ni sauté (sinon on entend un bourdonnement)
            srcTime += (double) srcDir * (double) P0;
            const double lo = (double) P + P0 + 1.0, hi = (double) srcLen - (double) P - P0 - 1.0;
            if (srcTime < lo) { srcTime = lo + (lo - srcTime); srcDir = 1; }
            if (srcTime > hi) { srcTime = hi - (srcTime - hi); srcDir = -1; }
        }
        const size_t o = (size_t) (n & (olaSize - 1));
        outL = ola[0][o]; outR = ola[1][o];
        ola[0][o] = 0; ola[1][o] = 0;
    }

    // part du glissé dans le son : 1 pendant le glissé, puis fondu vers la vraie note quand elle a pris sa place
    float mixWeight()
    {
        const long long k = n - t0;
        float w = k < fadeIn ? (float) k / (float) fadeIn : 1.0f;
        if (xfStart < 0)
        {
            const bool newNoteReady = env >= 0.55f * oldLevel;
            if (k >= (long long) G + (long long) (0.03f * sr) && ((k >= (long long) (0.22f * sr) && newNoteReady) || k >= (long long) (0.60f * sr)))
                xfStart = n;
        }
        if (xfStart >= 0)
        {
            const float x = (float) (n - xfStart) / (float) X;
            if (x >= 1.0f) { state = Idle; return 0.0f; }
            const float c = std::cos (0.5f * kPi * x); w *= c * c;
        }
        return w;
    }
};
