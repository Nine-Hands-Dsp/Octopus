#pragma once
// v1.18.139 : lignes CC affichées par la fenêtre MIDI de REAPER, lues et écrites dans l'état texte d'un objet MIDI
// (lignes « VELLANE <ligne> <hauteur> ... » du bloc <SOURCE MIDI). Aucune extension de REAPER n'est nécessaire.
#include <juce_core/juce_core.h>
#include <map>
#include <vector>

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
    inline const char* normalLane() { return "VELLANE -1 100 0 0 1"; }      // vue notes : une ligne de vélocité en bas

    inline juce::StringArray linesOf (const juce::String& chunk)
    {
        juce::StringArray l; l.addLines (chunk);
        while (l.size() > 0 && l[l.size() - 1].trim().isEmpty()) l.remove (l.size() - 1);
        return l;
    }

    inline juce::StringArray lanesOf (const juce::StringArray& l, juce::Range<int> src)
    {
        juce::StringArray r;
        for (int i = src.getStart(); i < src.getEnd(); ++i) if (l[i].trimStart().startsWith ("VELLANE ")) r.add (l[i].trim());
        return r;
    }

    inline void setLanes (juce::StringArray& l, juce::Range<int> src, const juce::StringArray& lanes)
    {
        int at = -1, end = src.getEnd();
        for (int i = end; --i > src.getStart();)
            if (l[i].trimStart().startsWith ("VELLANE ")) { l.remove (i); at = i; --end; }
        if (at < 0)
        {
            at = end;
            for (int i = src.getStart() + 1; i < end; ++i)
                if (l[i].trimStart().startsWith ("CFGEDIT")) { at = i; break; }
        }
        for (int k = lanes.size(); --k >= 0;) l.insert (at, lanes[k]);
    }

    inline juce::SortedSet<int> usedCcs (const juce::String& chunk)
    {
        const auto l = linesOf (chunk);
        juce::SortedSet<int> r;
        for (auto& s : sources (l)) r.addSet (contentOf (l, s).ccs);
        return r;
    }

    // Vue CC : n'affiche que les CC présents dans l'objet, en se partageant toute la place. viewHeight = hauteur utile de la
    // fenêtre (0 = celle notée dans l'objet). Lignes déjà bonnes : rien n'est changé (hauteurs réglées à la main gardées).
    // Renvoie vrai si le texte a changé.
    inline bool showUsed (juce::String& chunk, int viewHeight)
    {
        auto l = linesOf (chunk);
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
            const int h = juce::jmax (40, ((view > 0 ? view : 700) - 150) / c.ccs.size());
            juce::StringArray lanes;
            for (int k = 0; k < c.ccs.size(); ++k) lanes.add ("VELLANE " + juce::String (c.ccs[k]) + " " + juce::String (h) + " 0 0 1");
            setLanes (l, src[s], lanes);
            changed = true;
        }
        if (changed) chunk = l.joinIntoString ("\n") + "\n";
        return changed;
    }

    // v1.19.2 : vue notes d'un objet MIDI ordinaire (batterie, clavier...). REAPER réutilise les dernières lignes affichées
    // pour l'objet suivant : après la piste « Octopus MIDI », il gardait les lignes du pédalier en grand, sans les notes.
    //   pedal  : CC du pédalier ; une ligne de ces CC, absents de l'objet, est retirée (ainsi que toute ligne sans contenu
    //            qui ne laisse plus de place aux notes)
    //   normal : lignes à mettre s'il n'en reste aucune ; back : lignes d'avant la vue CC (objet laissé dans cette vue)
    // fixed = des lignes d'un autre objet ont été retirées. Renvoie vrai si le texte a changé.
    inline bool showNotes (juce::String& chunk, int viewHeight, const juce::SortedSet<int>& pedal, const juce::StringArray& normal,
                           bool ccView, const juce::StringArray& back, bool& fixed)
    {
        auto l = linesOf (chunk);
        const auto src = sources (l);
        bool changed = false;
        fixed = false;
        for (int s = src.size(); --s >= 0;)
        {
            const auto lanes = lanesOf (l, src[s]);
            juce::StringArray want;
            if (ccView) want = back;
            else
            {
                const auto c = contentOf (l, src[s]);
                const int v0 = viewHeight > 0 ? viewHeight : windowHeight (l, src[s]), room = (v0 > 0 ? v0 : 700) - 150;
                auto num = [] (const juce::String& t, int k) { return juce::StringArray::fromTokens (t, " ", "")[k].getIntValue(); };
                int sum = 0;
                for (auto& t : lanes) sum += num (t, 2);
                bool bad = false;
                for (auto& t : lanes)
                {
                    const int cc = num (t, 1);
                    if (juce::isPositiveAndBelow (cc, 120) && ! c.ccs.contains (cc) && (pedal.contains (cc) || sum > room * 3 / 5)) bad = true;
                    else want.add (t);
                }
                if (bad)                                                       // une ligne étirée avec les autres : ramenée à une hauteur normale
                    for (auto& t : want)
                        if (num (t, 2) > room / 2) t = "VELLANE " + juce::String (num (t, 1)) + " 100 0 0 1";
                fixed = fixed || bad;
            }
            if (want.isEmpty()) want = normal;
            if (want.isEmpty()) want.add (normalLane());
            if (want == lanes) continue;
            setLanes (l, src[s], want);
            changed = true;
        }
        if (changed) chunk = l.joinIntoString ("\n") + "\n";
        return changed;
    }

    // reaper.ini, [midiedit] « laneN=hauteur ligne x » : la ligne affichée est-elle un CC du pédalier ?
    inline bool iniLaneIsPedal (const juce::String& value, const juce::SortedSet<int>& pedal)
    {
        const auto k = juce::StringArray::fromTokens (value.trim(), " ", "");
        return k.size() >= 2 && pedal.contains (k[1].getIntValue());
    }

    // ------------------------------------------------------------------ v1.19.2 : les trois boutons de la barre d'outils MIDI
    struct Buttons { juce::String cc, drum, piano; };             // commandes « _RS... »

    // actions personnelles (reaper-kb.ini) qui font exactement la même chose que les boutons Batterie / Piano : elles sont
    // remplacées à leur place (elles ne peuvent pas refermer la vue CC). kind : 0 aucune, 1 batterie, 2 piano
    inline int sameAs (const juce::String& kb, const juce::String& id)
    {
        if (! id.startsWithChar ('_')) return 0;
        for (auto& l : juce::StringArray::fromLines (kb))
        {
            if (! l.startsWith ("ACT ") || ! l.contains ("\"" + id.substring (1) + "\"")) continue;
            juce::StringArray c = juce::StringArray::fromTokens (l.fromLastOccurrenceOf ("\"", false, false).trim(), " ", "");
            c.sort (false);
            const auto t = c.joinIntoString (" ");
            return t == "40043 40450 40454" ? 1 : t == "40042 40449 40452" ? 2 : 0;
        }
        return 0;
    }

    // Boutons ajoutés à la fin de la barre d'outils MIDI (reaper-menu.ini). Barre jamais personnalisée : REAPER ne l'écrit pas
    // dans ce fichier, ses 17 boutons d'origine sont donc recopiés avant. first = première installation ; sinon (mise à jour)
    // rien n'est fait si le bouton CC a été retiré par l'utilisateur. Renvoie faux si rien n'a changé.
    inline bool addToolbarButtons (juce::String& ini, const Buttons& b, const juce::String& kb, bool first)
    {
        static const char* const kHeader = "[MIDI piano roll toolbar]";
        static const char* const kDefault[] = {
            "1005 Save (.mid source only)", "1013 Revert (.mid source only)", "40042 Piano roll", "40043 Named notes", "40056 Event list",
            "40954 Musical notation", "40449 Rectangular notes (normal mode)", "40448 Triangular notes (drum mode)", "40450 Diamond notes (drum mode)",
            "40471 Filter", "40818 Track List", "40009 Quantize", "1215 CC selection follows note selection", "1017 Show grid", "1014 Snap to grid",
            "40481 Step sequencing: use all MIDI inputs for step recording", "40018 Dock editor" };
        const juce::String nl = ini.contains ("\r\n") || ini.isEmpty() ? "\r\n" : "\n";
        const juce::String labelCc = b.cc + " CC : afficher les lignes CC en grand, ou les notes",
                           labelDrum = b.drum + juce::String (juce::CharPointer_UTF8 (" Batterie : notes nomm\xc3\xa9" "es")),
                           labelPiano = b.piano + " Piano roll : toutes les notes";

        // section lue : lignes générales, puis pour chaque bouton ses lignes « cle_N=valeur »
        struct Item { juce::String action; std::vector<std::pair<juce::String, juce::String>> more; };
        auto l = juce::StringArray::fromLines (ini);
        int start = -1, end = 0;
        for (int i = 0; i < l.size() && start < 0; ++i) if (l[i].trim().equalsIgnoreCase (kHeader)) start = i;
        juce::StringArray general;
        std::map<int, Item> read;
        if (start >= 0)
        {
            for (end = start + 1; end < l.size() && ! l[end].trimStart().startsWithChar ('['); ++end)
            {
                const auto t = l[end].trimEnd();
                if (t.isEmpty()) continue;
                const auto key = t.upToFirstOccurrenceOf ("=", false, false), num = key.fromLastOccurrenceOf ("_", false, false);
                if (key.containsChar ('_') && num.isNotEmpty() && num.containsOnly ("0123456789"))
                {
                    auto& it = read[num.getIntValue()];
                    const auto name = key.upToLastOccurrenceOf ("_", false, false), v = t.fromFirstOccurrenceOf ("=", false, false);
                    if (name == "item") it.action = v; else it.more.push_back ({ name, v });
                }
                else general.add (t);
            }
        }
        std::vector<Item> items;
        for (auto& [n, it] : read) if (it.action.isNotEmpty()) items.push_back (it);
        if (items.empty() && ! general.contains ("customized=1")) for (auto* d : kDefault) items.push_back ({ d, {} });

        auto idOf = [] (const Item& i) { return i.action.upToFirstOccurrenceOf (" ", false, false); };
        auto find = [&] (const juce::String& id) { for (size_t i = 0; i < items.size(); ++i) if (idOf (items[i]) == id) return (int) i; return -1; };
        if (! first && find (b.cc) < 0) return false;                  // bouton retiré par l'utilisateur : rien ne revient
        bool changed = false;
        if (find (b.cc) < 0) { items.push_back ({ labelCc, { { "icon", "nh_pedales_cc.png" } } }); changed = true; }
        auto put = [&] (const juce::String& id, const juce::String& label, const char* icon, int kind)
        {
            if (id.isEmpty() || find (id) >= 0) return;
            changed = true;
            for (auto& i : items) if (sameAs (kb, idOf (i)) == kind) { i.action = label; return; }       // même place, même icône
            items.insert (items.begin() + find (b.cc), { label, { { "icon", icon } } });
        };
        put (b.drum, labelDrum, "nh_mode_drum.png", 1);
        put (b.piano, labelPiano, "nh_mode_piano.png", 2);
        if (! changed) return false;

        juce::StringArray out (general);
        juce::StringArray kinds { "icon", "item" };
        for (auto& i : items) for (auto& m : i.more) kinds.addIfNotAlreadyThere (m.first);
        for (auto& k : kinds)
            for (size_t i = 0; i < items.size(); ++i)
            {
                if (k == "item") { out.add ("item_" + juce::String ((int) i) + "=" + items[i].action); continue; }
                for (auto& m : items[i].more) if (m.first == k) out.add (k + "_" + juce::String ((int) i) + "=" + m.second);
            }
        if (start < 0)
        {
            while (l.size() > 0 && l[l.size() - 1].trim().isEmpty()) l.remove (l.size() - 1);
            if (l.size() > 0) l.add ({});
            l.add (kHeader); l.addArray (out); l.add ({});
        }
        else
        {
            int blanks = 0;
            for (int i = end; --i > start && l[i].trim().isEmpty();) ++blanks;
            l.removeRange (start + 1, end - blanks - start - 1);
            for (int i = 0; i < out.size(); ++i) l.insert (start + 1 + i, out[i]);
        }
        ini = l.joinIntoString (nl);
        return true;
    }
}
