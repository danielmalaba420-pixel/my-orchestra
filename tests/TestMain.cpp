// Tests hors ligne : traitement d'un fichier WAV (avant/après), contrôles de sécurité, captures de l'interface.
// usage : MyOrchestraTests <dossier de sortie> [entree.wav] [melodie.wav]
#include "PluginProcessor.h"
#include "PluginEditor.h"

static void setP (MyOrchestraProcessor& p, const char* id, float v) { p.setParam (id, v); }

static bool snapshot (MyOrchestraProcessor& proc, float tsec, bool live, bool morePanel, const juce::File& out, int page = 0, float scale = 1.0f)
{
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    auto* me = dynamic_cast<MyOrchestraEditor*> (ed.get());
    if (me == nullptr) return false;
    me->advanceForTests (tsec, live);
    if (morePanel) me->showMoreForTests();
    if (page > 0) me->setPage (page);
    auto img = me->createComponentSnapshot (me->getLocalBounds(), true, scale);
    juce::PNGImageFormat png;
    out.deleteFile();
    juce::FileOutputStream os (out);
    return os.openedOk() && png.writeImageToStream (img, os);
}

static bool processFile (MyOrchestraProcessor& proc, const juce::File& in, const juce::File& out, float& peak, bool& finite)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (in));
    if (! r) return false;
    const int len = (int) r->lengthInSamples, sr = (int) r->sampleRate;
    const int lat0 = 21000, tail = sr * 4;
    juce::AudioBuffer<float> src (2, len); r->read (&src, 0, len, 0, true, true);
    proc.setPlayConfigDetails (2, 2, sr, 512);
    proc.prepareToPlay (sr, 512);
    juce::Thread::sleep (400);   // la salle (convolution) se charge en arrière-plan
    juce::MidiBuffer midi;
    // amorce : quelques blocs de silence pour que la salle soit chargée
    for (int b = 0; b < 40; ++b) { juce::AudioBuffer<float> z (2, 512); z.clear(); proc.processBlock (z, midi); juce::Thread::sleep (2); }
    const int lat = proc.getLatencySamples();
    juce::AudioBuffer<float> outBuf (2, len + tail + lat0);
    outBuf.clear();
    peak = 0; finite = true;
    for (int pos = 0; pos < len + tail + lat; pos += 512)
    {
        juce::AudioBuffer<float> b (2, 512); b.clear();
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 512; ++i) if (pos + i < len) b.setSample (c, i, src.getSample (c, pos + i));
        proc.processBlock (b, midi);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 512; ++i)
            {
                const int o = pos + i - lat;
                const float v = b.getSample (c, i);
                if (! std::isfinite (v)) finite = false;
                peak = juce::jmax (peak, std::abs (v));
                if (o >= 0 && o < outBuf.getNumSamples()) outBuf.setSample (c, o, v);
            }
    }
    out.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (out), sr, 2, 24, {}, 0));
    return w && w->writeFromAudioSampleBuffer (outBuf, 0, len + tail);
}

// rendu d'un vrai enregistrement + ses notes MIDI (comme dans Logic quand le plugin voit les touches)
static int renderWithMidi (const char* wavPath, const char* jsonPath, const char* outPath, float legato, float mix, double secPerBeat)
{
    MyOrchestraProcessor proc;
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (juce::String (wavPath))));
    if (! r) return 1;
    const int len = (int) r->lengthInSamples, sr = (int) r->sampleRate;
    juce::AudioBuffer<float> src (2, len); r->read (&src, 0, len, 0, true, true);
    auto json = juce::JSON::parse (juce::File (juce::String (jsonPath)));
    struct E { int pos, note, vel; bool on; };
    std::vector<E> ev;
    for (auto& e : *json.getArray())
    {
        const double s = e[0], d = e[1]; const int note = e[2], vel = e[3];
        ev.push_back ({ (int) (s * secPerBeat * sr), note, vel, true });
        ev.push_back ({ (int) ((s + d) * secPerBeat * sr), note, 0, false });
    }
    std::sort (ev.begin(), ev.end(), [] (const E& a, const E& b) { return a.pos != b.pos ? a.pos < b.pos : (! a.on && b.on); });
    proc.applyPreset (0);
    auto setP = [&] (const char* id, float v) { auto* prm = proc.apvts.getParameter (id); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); };
    setP ("legato", legato); setP ("mix", mix);
    if (const char* extra = std::getenv ("MO_PARAMS"))   // ex. "swell=1,position=0.3"
        for (auto& kv : juce::StringArray::fromTokens (juce::String (extra), ",", ""))
            setP (kv.upToFirstOccurrenceOf ("=", false, false).toRawUTF8(), kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
    proc.setPlayConfigDetails (2, 2, sr, 512); proc.prepareToPlay (sr, 512);
    juce::Thread::sleep (400);
    juce::AudioBuffer<float> out (2, len);
    size_t k = 0;
    for (int pos = 0; pos < len; pos += 512)
    {
        const int nb = juce::jmin (512, len - pos);
        juce::AudioBuffer<float> b (2, nb);
        for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, src, c, pos, nb);
        juce::MidiBuffer mb;
        static const bool viaKeys = std::getenv ("MO_VIA_KEYS") != nullptr;
        static mokeys::Link keysSim; if (viaKeys) keysSim.open (0);
        while (k < ev.size() && ev[k].pos < pos + nb)
        {
            const auto& e = ev[k++];
            if (viaKeys) keysSim.push (juce::jmax (0, e.pos - pos), e.note, e.vel, e.on);   // comme le plugin KEYS dans le slot MIDI FX
            else mb.addEvent (e.on ? juce::MidiMessage::noteOn (1, e.note, (juce::uint8) e.vel) : juce::MidiMessage::noteOff (1, e.note), juce::jmax (0, e.pos - pos));
        }
        if (viaKeys) keysSim.beat();
        proc.processBlock (b, mb);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, b, c, 0, nb);
    }
    const auto& lm = proc.getEngine().getLegatoMidi();
    std::printf ("MIDI : notes=%d glissandos=%d\n", lm.dbgNotes, lm.dbgGlides);
    const juce::File o { juce::String (outPath) }; o.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (o), sr, 2, 24, {}, 0));
    return w && w->writeFromAudioSampleBuffer (out, 0, len) ? 0 : 1;
}

// images de l'interface pour la pub : l'éditeur dessine ses vraies animations, nourri par la vraie musique
static int renderUiFrames (const char* outDirPath, const char* scenario, int nFrames, const char* audioPath, double audioStart)
{
    MyOrchestraProcessor proc;
    proc.applyPreset (0);
    auto setP = [&] (const char* id, float v) { auto* prm = proc.apvts.getParameter (id); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); };
    const juce::String sc (scenario);
    juce::AudioBuffer<float> audio; int sr = 48000;
    if (audioPath != nullptr && juce::String (audioPath) != "-")
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (juce::String (audioPath))));
        if (r) { sr = (int) r->sampleRate; audio.setSize (2, (int) r->lengthInSamples); r->read (&audio, 0, (int) r->lengthInSamples, 0, true, true); }
    }
    proc.setPlayConfigDetails (2, 2, sr, 1600); proc.prepareToPlay (sr, 1600);
    const bool live = sc != "standby";
    setP ("ensemble", 2.0f);
    if (sc == "standby") { setP ("legato", 0.0f); setP ("swell", 0.0f); }
    else { setP ("legato", 0.55f); setP ("swell", 1.0f); }
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    auto* me = dynamic_cast<MyOrchestraEditor*> (ed.get());
    for (int w = 0; w < 45 && live; ++w) me->tickForTests (1.0f / 30.0f, true);   // l'orchestre est déjà allumé
    const juce::File outDir { juce::String (outDirPath) }; outDir.createDirectory();
    juce::JPEGImageFormat jpg; jpg.setQuality (0.93f);
    const int hop = sr / 30;
    for (int f = 0; f < nFrames; ++f)
    {
        const float u = nFrames > 1 ? (float) f / (float) (nFrames - 1) : 0.0f;
        const float e = u * u * (3 - 2 * u);
        if (sc == "jeu") { me->setPage (1); setP ("legato", 0.55f * juce::jmin (1.0f, e * 1.6f)); setP ("glide", 0.4f); }
        if (sc == "knobs")   // les boutons de la première page bougent doucement, comme un ingénieur qui règle
        {
            setP ("section", 0.45f + 0.30f * e); setP ("breath", 0.35f + 0.25f * e); setP ("vibrato", 0.25f + 0.2f * e); setP ("hall", 0.4f + 0.3f * e);
        }
        if (sc == "realism") // un débutant a tout poussé à fond ; la barre remonte quand on corrige
        {
            me->setPage (u < 0.5f ? 2 : 3);
            const float k = juce::jlimit (0.0f, 1.0f, u * 1.3f);
            setP ("vibrato", 1.0f - 0.6f * k); setP ("hall", 1.0f - 0.35f * k); setP ("bow", 0.9f - 0.65f * k); setP ("air", 0.95f - 0.55f * k);
        }
        if (audio.getNumSamples() > 0)   // la vraie musique passe dans le plugin : le VU-mètre et la salle réagissent
        {
            const int st = (int) (audioStart * sr) + f * hop;
            juce::AudioBuffer<float> b (2, hop); b.clear();
            for (int c = 0; c < 2; ++c) if (st + hop <= audio.getNumSamples()) b.copyFrom (c, 0, audio, c, st, hop);
            juce::MidiBuffer mb; proc.processBlock (b, mb);
        }
        me->tickForTests (1.0f / 30.0f, live);
        auto img = me->createComponentSnapshot (me->getLocalBounds(), true, 2.0f);
        const auto file = outDir.getChildFile (juce::String::formatted ("u%04d.jpg", f));
        file.deleteFile(); juce::FileOutputStream os (file); jpg.writeImageToStream (img, os);
    }
    std::printf ("%d images %s\n", nFrames, scenario);
    return 0;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc > 1 && juce::String (argv[1]) == "--ui" && argc >= 7)
        return renderUiFrames (argv[2], argv[3], std::atoi (argv[4]), argv[5], std::atof (argv[6]));
    if (argc > 1 && juce::String (argv[1]) == "--midi" && argc >= 8)
        return renderWithMidi (argv[2], argv[3], argv[4], (float) std::atof (argv[5]), (float) std::atof (argv[6]), std::atof (argv[7]));
    const juce::File outDir (argc > 1 ? juce::String (argv[1]) : juce::String ("."));
    outDir.createDirectory();
    int failures = 0;
    MyOrchestraProcessor proc;

    // 1) chaque preset : un signal test, la sortie reste finie et raisonnable
    for (int pr = 0; pr < 4; ++pr)
    {
        proc.applyPreset (pr);
        proc.setPlayConfigDetails (2, 2, 48000.0, 512);
        proc.prepareToPlay (48000.0, 512);
        juce::Thread::sleep (300);
        juce::MidiBuffer midi; float peak = 0; bool finite = true;
        for (int b = 0; b < 400; ++b)
        {
            juce::AudioBuffer<float> buf (2, 512);
            for (int i = 0; i < 512; ++i)
            {
                const float x = (b < 200) ? 0.3f * std::sin ((float) (b * 512 + i) * 0.0367f) : 0.0f;
                buf.setSample (0, i, x); buf.setSample (1, i, x);
            }
            proc.processBlock (buf, midi);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) { const float v = buf.getSample (c, i); if (! std::isfinite (v)) finite = false; peak = juce::jmax (peak, std::abs (v)); }
        }
        const bool ok = finite && peak > 0.01f && peak < 1.5f;
        std::printf ("preset %-15s finite=%d peak=%.3f %s\n", MyOrchestraProcessor::presetNames()[pr].toRawUTF8(), (int) finite, peak, ok ? "OK" : "FAIL");
        if (! ok) ++failures;
    }

    // 2) latence : 0 sans LEGATO, 0,35 s avec
    {
        setP (proc, "legato", 0.0f); proc.prepareToPlay (48000.0, 512);
        const int l0 = proc.getLatencySamples();
        setP (proc, "legato", 1.0f);
        juce::MidiBuffer m; juce::AudioBuffer<float> b (2, 512); b.clear(); proc.processBlock (b, m);
        const int l1 = proc.getLatencySamples();
        const bool ok = l0 == 0 && l1 == 0;
        std::printf ("latence sans/avec LEGATO (doit etre 0) : %d / %d %s\n", l0, l1, ok ? "OK" : "FAIL");
        if (! ok) ++failures;
        setP (proc, "legato", 0.0f);
    }

    // 3) état sauvegardé / rechargé
    {
        proc.applyPreset (2); setP (proc, "legato", 1.0f);
        juce::MemoryBlock mb; proc.getStateInformation (mb);
        proc.applyPreset (0); setP (proc, "legato", 0.0f);
        proc.setStateInformation (mb.getData(), (int) mb.getSize());
        const bool ok = juce::roundToInt (proc.apvts.getRawParameterValue ("preset")->load()) == 2 && proc.apvts.getRawParameterValue ("legato")->load() > 0.99f;
        std::printf ("etat sauvegarde : %s\n", ok ? "OK" : "FAIL");
        if (! ok) ++failures;
        proc.applyPreset (0); setP (proc, "legato", 0.0f);
    }

    // 4) fichiers audio de démonstration
    if (argc > 2)
    {
        float peak; bool finite;
        proc.applyPreset (0); setP (proc, "legato", 0.0f);
        bool ok = processFile (proc, juce::File (juce::String (argv[2])), outDir.getChildFile ("apres.wav"), peak, finite);
        std::printf ("rendu complet : %s peak=%.3f finite=%d\n", ok ? "OK" : "FAIL", peak, (int) finite);
        if (! ok || ! finite) ++failures;
        setP (proc, "legato", 1.0f); setP (proc, "swell", 1.0f);
        ok = processFile (proc, juce::File (juce::String (argv[2])), outDir.getChildFile ("apres_legato.wav"), peak, finite);
        std::printf ("rendu avec LEGATO + SWELL : %s peak=%.3f finite=%d\n", ok ? "OK" : "FAIL", peak, (int) finite);
        if (! ok || ! finite) ++failures;
        if (argc > 3)
        {
            // LEGATO seul (MIX à 0 = son direct) sur la mélodie
            setP (proc, "mix", 0.0f);
            ok = processFile (proc, juce::File (juce::String (argv[3])), outDir.getChildFile ("melodie_legato.wav"), peak, finite);
            const auto& lg = proc.getEngine().getLegato();
            std::printf ("melodie LEGATO seul : %s attaques=%d fortes=%d liees=%d lachees=%d\n", ok ? "OK" : "FAIL", lg.dbgOnsets, lg.dbgStrong, lg.dbgLinked, lg.dbgReleased);
            setP (proc, "mix", 1.0f);
        }
        setP (proc, "legato", 0.0f); setP (proc, "swell", 0.0f);
    }

    // 5) captures de l'interface
    proc.applyPreset (0);
    if (! snapshot (proc, 0.0f, false, false, outDir.getChildFile ("ui-standby.png"))) ++failures;
    if (! snapshot (proc, 5.3f, true, false, outDir.getChildFile ("ui-live.png"))) ++failures;
    setP (proc, "legato", 0.6f); setP (proc, "swell", 1.0f); setP (proc, "ensemble", 0.0f);
    if (! snapshot (proc, 9.1f, true, false, outDir.getChildFile ("ui-legato-quartet.png"))) ++failures;
    if (! snapshot (proc, 2.0f, true, true, outDir.getChildFile ("ui-more.png"))) ++failures;
    snapshot (proc, 2.0f, true, false, outDir.getChildFile ("ui-live-2x.png"), 0, 2.0f);
    for (int pg = 1; pg <= 3; ++pg)
        if (! snapshot (proc, 2.0f, true, false, outDir.getChildFile ("ui-page" + juce::String (pg) + ".png"), pg)) ++failures;
    { // un débutant qui pousse tout à fond : la barre doit descendre et donner un conseil
        setP (proc, "vibrato", 1.0f); setP (proc, "hall", 1.0f);
        const auto rz = computeRealism (proc.apvts);
        std::printf ("realisme reglages extremes : %.0f %% conseil=%s\n", rz.score, rz.tip.toRawUTF8());
        if (! snapshot (proc, 2.0f, true, false, outDir.getChildFile ("ui-page1-mauvais.png"), 1)) ++failures;
        proc.applyPreset (0);
        std::printf ("realisme preset CINEMATIC HALL : %.0f %%\n", computeRealism (proc.apvts).score);
    }

    if (MyOrchestraProcessor::isTrial)
    {
        // l'essai : 50 s de signal continu, le son doit se couper entre 42 s et 45 s puis revenir
        MyOrchestraProcessor tp;
        const int sr = 48000; tp.setPlayConfigDetails (2, 2, sr, 512); tp.prepareToPlay (sr, 512);
        setP (tp, "mix", 0.0f); setP (tp, "legato", 0.0f);
        juce::MidiBuffer mb; float rmsGap = 0, rmsOn = 0; int nGap = 0, nOn = 0;
        const int lat = tp.getLatencySamples();
        for (int pos = 0; pos < sr * 50; pos += 512)
        {
            juce::AudioBuffer<float> b (2, 512);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) b.setSample (c, i, 0.3f * std::sin (6.2831853f * 220.0f * (float) (pos + i) / sr));
            tp.processBlock (b, mb);
            const double tsec = (double) pos / sr;
            const float m = b.getRMSLevel (0, 0, 512);
            if (tsec > 42.3 && tsec < 44.7) { rmsGap += m; ++nGap; }
            if ((tsec > 10.0 && tsec < 40.0) || (tsec > 46.0 && pos > lat)) { rmsOn += m; ++nOn; }
        }
        rmsGap /= juce::jmax (1, nGap); rmsOn /= juce::jmax (1, nOn);
        std::printf ("essai : jours restants=%.2f expire=%d  niveau pendant la coupure=%.4f  niveau normal=%.4f\n",
                     tp.demoDaysLeft.load(), (int) tp.demoExpired.load(), rmsGap, rmsOn);
        if (rmsGap > 0.001f || rmsOn < 0.05f) ++failures;
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        if (auto* me = dynamic_cast<MyOrchestraEditor*> (ed.get()))
        {
            me->advanceForTests (2.0f, true);
            auto img = me->createComponentSnapshot (me->getLocalBounds(), true, 1.0f);
            juce::PNGImageFormat png; auto f1 = outDir.getChildFile ("ui-essai-badge.png"); f1.deleteFile();
            { juce::FileOutputStream os (f1); png.writeImageToStream (img, os); }
            me->showTrialForTests();
            img = me->createComponentSnapshot (me->getLocalBounds(), true, 1.0f);
            auto f2 = outDir.getChildFile ("ui-essai-panneau.png"); f2.deleteFile();
            { juce::FileOutputStream os (f2); png.writeImageToStream (img, os); }
            proc.demoExpired = true;
            img = me->createComponentSnapshot (me->getLocalBounds(), true, 1.0f);
            auto f3 = outDir.getChildFile ("ui-essai-termine.png"); f3.deleteFile();
            { juce::FileOutputStream os (f3); png.writeImageToStream (img, os); }
            proc.demoExpired = false;
        }
    }

    std::printf (failures == 0 ? "TOUT EST OK\n" : "%d ECHEC(S)\n", failures);
    return failures == 0 ? 0 : 1;
}
