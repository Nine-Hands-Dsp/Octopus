#pragma once
// v1.18.139 : noms des CC du pédalier affichés sur les lignes de la fenêtre MIDI.
// Ordre : nom tapé dans Octopus (réglage commun), fonction apprise dans Octopus, footswitch du profil CubeSuite.
#include <map>
#include "OctoSettings.h"
#include "ChocolateProfiles.h"

namespace PedalCc
{
    using Names = std::map<int, juce::String>;

    inline Names custom()
    {
        Names m;
        for (auto& t : juce::StringArray::fromLines (OctoSettings::text ("ccNames")))
        {
            const int cc = t.upToFirstOccurrenceOf ("=", false, false).trim().getIntValue();
            const auto n = t.fromFirstOccurrenceOf ("=", false, false).trim();
            if (t.containsChar ('=') && juce::isPositiveAndBelow (cc, 120) && n.isNotEmpty()) m[cc] = n;
        }
        return m;
    }
    inline void setCustom (int cc, const juce::String& name)            // nom vide : retour au nom automatique
    {
        auto m = custom();
        const auto n = name.trim().removeCharacters ("\r\n").substring (0, 40);
        if (n.isEmpty()) m.erase (cc); else m[cc] = n;
        juce::StringArray t;
        for (auto& [c, v] : m) t.add (juce::String (c) + "=" + v);
        OctoSettings::setText ("ccNames", t.joinIntoString ("\n"));
    }

    // Réglages d'un footswitch dans l'export FootCtrlPlus (1re page) : octet de mode (4 = appui court / long,
    // 2 = appui / relâchement), puis deux listes d'actions de 5 octets (active, canal, 1 = CC, numéro, valeur).
    inline void fromProfile (const void* data, size_t size, Names& m)
    {
        constexpr int kFirst = 93, kStride = 417, kSecondList = 81, kActions = 16;
        if (size != (size_t) Chocolate::kFileSize) return;
        auto* d = static_cast<const juce::uint8*> (data);
        for (int f = 0; f < 4; ++f)
        {
            const int base = kFirst + f * kStride, mode = d[base];
            const auto sw = juce::String::charToString ((juce::juce_wchar) ('A' + f));
            for (int list = 0; list < 2; ++list)
                for (int a = 0; a < kActions; ++a)
                {
                    const auto* p = d + base + (list == 0 ? 1 : kSecondList) + a * 5;
                    if (p[0] != 1 || p[2] != 1 || p[3] >= 120) continue;
                    const auto what = mode == 2 ? " held" : mode == 4 ? (list == 0 ? " short" : " long") : "";
                    m.insert ({ (int) p[3], sw + what });            // premier trouvé gardé
                }
        }
    }
    // profil chargé d'abord, puis les autres du dossier (pédalier réglé directement dans CubeSuite)
    inline Names fromProfiles()
    {
        Names m;
        auto add = [&m] (const juce::File& f) { juce::MemoryBlock b; if (f.loadFileAsData (b)) fromProfile (b.getData(), b.getSize(), m); };
        const auto last = OctoSettings::text ("chocolateProfile");
        const auto all = Chocolate::profiles();
        for (auto& f : all) if (f.getFileName() == last) add (f);
        for (auto& f : all) if (f.getFileName() != last) add (f);
        return m;
    }
}
