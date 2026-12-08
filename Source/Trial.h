// My Orchestra — édition d'essai (4 jours).
// La date du premier lancement est gardée à deux endroits et signée avec le code de cet ordinateur :
// effacer ou modifier un fichier ne remet pas l'essai à zéro, et reculer l'horloge termine l'essai.
#pragma once
#include <juce_core/juce_core.h>
#include <juce_cryptography/juce_cryptography.h>

namespace mo
{
class Trial
{
public:
    static constexpr double kDays = 4.0;

    void load()
    {
        const juce::int64 now = juce::Time::currentTimeMillis();
        juce::int64 first = 0, last = 0; bool any = false, tampered = false;
        for (auto& f : files())
        {
            if (! f.existsAsFile()) continue;
            juce::int64 a = 0, b = 0;
            if (read (f, a, b)) { first = any ? juce::jmin (first, a) : a; last = juce::jmax (last, b); any = true; }
            else tampered = true;                                       // un fichier existe mais sa signature est fausse
        }
        if (! any) { first = now; last = now; }
        const bool rolledBack = tampered || now < last - 2 * 3600 * 1000LL;   // horloge reculée de plus de 2 h
        if (rolledBack) first = 0;                                      // tricher termine l'essai pour de bon
        firstMs = first;
        write (first, juce::jmax (last, now));
    }
    double daysLeft() const
    {
        const double used = (double) (juce::Time::currentTimeMillis() - firstMs) / 86400000.0;
        return juce::jlimit (0.0, kDays, kDays - used);
    }
    bool expired() const { return daysLeft() <= 0.0; }

private:
    juce::int64 firstMs = 0;

    static juce::Array<juce::File> files()
    {
        auto app = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
       #if JUCE_MAC
        return { app.getChildFile ("Application Support/Danova/My Orchestra/.session"),
                 app.getChildFile ("Preferences/com.danova.myorchestra.cache") };
       #else
        return { app.getChildFile ("Danova/My Orchestra/.session"),
                 juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (".myorchestra") };
       #endif
    }
    static juce::String tag (juce::int64 a, juce::int64 b)
    {
        const juce::String msg = "Mo!rch-3x7|" + juce::SystemStats::getUniqueDeviceID() + juce::SystemStats::getLogonName()
                               + "|" + juce::String (a) + "|" + juce::String (b) + "|myorchestra-trial|q9Fz";
        return juce::SHA256 (msg.toUTF8()).toHexString().substring (0, 32);
    }
    static bool read (const juce::File& f, juce::int64& a, juce::int64& b)
    {
        auto parts = juce::StringArray::fromTokens (f.loadFileAsString().trim(), ":", "");
        if (parts.size() != 3) return false;
        a = parts[0].getLargeIntValue(); b = parts[1].getLargeIntValue();
        return parts[2] == tag (a, b);
    }
    static void write (juce::int64 a, juce::int64 b)
    {
        for (auto& f : files())
        {
            f.getParentDirectory().createDirectory();
            f.replaceWithText (juce::String (a) + ":" + juce::String (b) + ":" + tag (a, b));
        }
    }
};
} // namespace mo
