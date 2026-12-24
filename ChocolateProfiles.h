#pragma once
// Profils CubeSuite (.fcp) du pédalier Chocolate : dossier, liste, nom des ports (sans la partie MIDI de JUCE).
#include <juce_core/juce_core.h>
#include "NineHandsFolder.h"

namespace Chocolate
{
    inline juce::File profileFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile (nhd::folderName()).getChildFile ("Octopus").getChildFile ("Chocolate");
    }
    inline juce::Array<juce::File> profiles()
    {
        auto list = profileFolder().findChildFiles (juce::File::findFiles, false, "*.fcp");
        struct ByName { static int compareElements (const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural (b.getFileName()); } };
        ByName cmp; list.sort (cmp);
        return list;
    }
    constexpr int kFileSize = 23646;            // taille d'un export FootCtrlPlus de CubeSuite

    inline bool looksLikePedal (const juce::String& name)
    {
        for (auto* k : { "footctrl", "chocolate", "m-vave", "mvave", "m vave", "cuvave", "cube" })
            if (name.containsIgnoreCase (k)) return true;
        return false;
    }
}
