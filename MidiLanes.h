#pragma once
// v1.18.139 : lignes CC affichées par la fenêtre MIDI de REAPER, lues et écrites dans l'état texte d'un objet MIDI
// (lignes « VELLANE <ligne> <hauteur> ... » du bloc <SOURCE MIDI). Aucune extension de REAPER n'est nécessaire.
#include <juce_core/juce_core.h>

namespace MidiLanes
{
    // blocs <SOURCE MIDI : indices de la première et de la dernière ligne (le « > » de fin)
    inline juce::Array<juce::Range<int>> sources (const juce::StringArray& l)
    {
        juce::Array<juce::Range<int>> r;
        for (int i = 0; i < l.size(); ++i)
        {
            if (! l[i].trimStart().startsWith ("<SOURCE MIDI")) continue;
            int depth = 0, j = i;
            for (; j < l.size(); ++j)
            {
                const auto t = l[j].trimStart();
                if (t.startsWithChar ('<')) ++depth;
                else if (t.trimEnd() == ">" && --depth == 0) break;
            }
            if (j < l.size()) { r.add ({ i, j }); i = j; }
        }
        return r;
    }

    struct Content { juce::SortedSet<int> ccs; bool notes = false; };

    // CC et notes d'un bloc (CC 120-127 : messages de service, « All Notes Off » ajouté par REAPER en fin de prise)
    inline Content contentOf (const juce::StringArray& l, juce::Range<int> src)
    {
        Content c;
        for (int i = src.getStart() + 1, depth = 0; i < src.getEnd(); ++i)
        {
            const auto t = l[i].trim();
            if (t.startsWithChar ('<')) { ++depth; continue; }
            if (t == ">") { --depth; continue; }
            if (depth != 0 || ! (t.startsWithChar ('E') || t.startsWithChar ('e'))) continue;
            const auto k = juce::StringArray::fromTokens (t, " ", "");
            if (k.size() < 5 || (k[0] != "E" && k[0] != "e" && k[0] != "Em" && k[0] != "em")) continue;
            const int status = k[2].getHexValue32() & 0xf0, d1 = k[3].getHexValue32(), d2 = k[4].getHexValue32();
            if (status == 0xb0 && d1 < 120) c.ccs.add (d1);
            if (status == 0x90 && d2 > 0) c.notes = true;
        }
        return c;
    }

    // lignes affichées : numéro -> hauteur
    inline juce::Array<std::pair<int, int>> shown (const juce::StringArray& l, juce::Range<int> src)
    {
        juce::Array<std::pair<int, int>> r;
        for (int i = src.getStart(); i < src.getEnd(); ++i)
            if (l[i].trimStart().startsWith ("VELLANE "))
            {
                const auto k = juce::StringArray::fromTokens (l[i].trim(), " ", "");
                r.add ({ k[1].getIntValue(), k[2].getIntValue() });
            }
        return r;
    }

    // hauteur de la fenêtre MIDI enregistrée par REAPER (CFGEDIT ... gauche haut droite bas), 0 si inconnue
    inline int windowHeight (const juce::StringArray& l, juce::Range<int> src)
    {
        for (int i = src.getStart(); i < src.getEnd(); ++i)
            if (l[i].trimStart().startsWith ("CFGEDIT "))
            {
                const auto k = juce::StringArray::fromTokens (l[i].trim(), " ", "");
                const int h = std::abs (k[16].getIntValue() - k[14].getIntValue());
                return h >= 200 && h <= 4000 ? h : 0;
            }
        return 0;
    }

    constexpr int kMinHeight = 24;                // en dessous, une ligne est considérée comme fermée

    // N'affiche que les CC présents dans l'objet, en se partageant la place. viewHeight = hauteur utile de la fenêtre
    // (0 = celle notée dans l'objet). Lignes déjà bonnes : rien n'est changé (hauteurs réglées à la main gardées).
    // Renvoie vrai si le texte a changé.
    inline bool showUsed (juce::String& chunk, int viewHeight)
    {
        juce::StringArray l; l.addLines (chunk);
        while (l.size() > 0 && l[l.size() - 1].trim().isEmpty()) l.remove (l.size() - 1);
        const auto src = sources (l);
        bool changed = false;
        for (int s = src.size(); --s >= 0;)
        {
            const auto c = contentOf (l, src[s]);
            if (c.ccs.isEmpty()) continue;
            const auto now = shown (l, src[s]);
            bool good = now.size() == c.ccs.size();
            for (auto& v : now) good = good && c.ccs.contains (v.first) && v.second >= kMinHeight;
            if (good) continue;
            const int view = viewHeight > 0 ? viewHeight : windowHeight (l, src[s]);
            int room = (view > 0 ? view : 700) - 150;
            if (c.notes) room /= 2;
            const int h = juce::jmax (40, room / c.ccs.size());
            int at = -1, end = src[s].getEnd();
            for (int i = end; --i > src[s].getStart();)
                if (l[i].trimStart().startsWith ("VELLANE ")) { l.remove (i); at = i; --end; }
            if (at < 0)
            {
                at = end;
                for (int i = src[s].getStart() + 1; i < end; ++i)
                    if (l[i].trimStart().startsWith ("CFGEDIT")) { at = i; break; }
            }
            for (int k = c.ccs.size(); --k >= 0;)
                l.insert (at, "VELLANE " + juce::String (c.ccs[k]) + " " + juce::String (h) + " 0 0 1");
            changed = true;
        }
        if (changed) chunk = l.joinIntoString ("\n") + "\n";
        return changed;
    }

    // Ajoute le bouton à la fin de la barre d'outils MIDI (reaper-menu.ini). Barre jamais personnalisée : REAPER ne
    // l'écrit pas dans ce fichier, ses 17 boutons d'origine sont donc recopiés avant. Faux si le bouton y est déjà.
    inline bool addToolbarButton (juce::String& ini, const juce::String& command)
    {
        static const char* const kHeader = "[MIDI piano roll toolbar]";
        static const char* const kDefault[] = {
            "1005 Save (.mid source only)", "1013 Revert (.mid source only)", "40042 Piano roll", "40043 Named notes", "40056 Event list",
            "40954 Musical notation", "40449 Rectangular notes (normal mode)", "40448 Triangular notes (drum mode)", "40450 Diamond notes (drum mode)",
            "40471 Filter", "40818 Track List", "40009 Quantize", "1215 CC selection follows note selection", "1017 Show grid", "1014 Snap to grid",
            "40481 Step sequencing: use all MIDI inputs for step recording", "40018 Dock editor" };
        const juce::String nl = ini.contains ("\r\n") || ini.isEmpty() ? "\r\n" : "\n";
        const juce::String label (juce::CharPointer_UTF8 (" P\xc3\xa9" "dales : afficher les CC du p\xc3\xa9" "dalier"));
        auto l = juce::StringArray::fromLines (ini);
        int start = -1;
        for (int i = 0; i < l.size() && start < 0; ++i) if (l[i].trim().equalsIgnoreCase (kHeader)) start = i;
        if (start < 0)
        {
            while (l.size() > 0 && l[l.size() - 1].trim().isEmpty()) l.remove (l.size() - 1);
            if (l.size() > 0) l.add ({});
            l.add (kHeader);
            int n = 0;
            const int count = (int) std::size (kDefault);
            l.add ("icon_" + juce::String (count) + "=nh_pedales_cc.png");
            for (auto* d : kDefault) l.add ("item_" + juce::String (n++) + "=" + d);
            l.add ("item_" + juce::String (n) + "=" + command + label);
            l.add ({});
        }
        else
        {
            int end = start + 1, last = -1, lastItem = start, lastIcon = -1;
            for (; end < l.size() && ! l[end].trimStart().startsWithChar ('['); ++end)
            {
                if (l[end].contains (command)) return false;
                if (l[end].startsWith ("item_")) { last = juce::jmax (last, l[end].fromFirstOccurrenceOf ("item_", false, false).getIntValue()); lastItem = end; }
                if (l[end].startsWith ("icon_")) lastIcon = end;
                if (l[end].trim().isNotEmpty() && last < 0) lastItem = end;
            }
            l.insert (lastItem + 1, "item_" + juce::String (last + 1) + "=" + command + label);
            l.insert ((lastIcon >= 0 ? lastIcon : start) + 1, "icon_" + juce::String (last + 1) + "=nh_pedales_cc.png");
        }
        ini = l.joinIntoString (nl);
        return true;
    }
}
