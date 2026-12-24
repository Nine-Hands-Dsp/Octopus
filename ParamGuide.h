#pragma once
// v1.18.141 : réglages d'un effet (panneau des curseurs), triés et rendus lisibles.
//  - paramètres sans intérêt ici retirés : CC MIDI émulés par le format VST3 (2080 par plugin), liste de presets (bouton
//    PRESETS), Delta de REAPER, étalonnages internes, réglages d'affichage, réglages sans effet dans l'état actuel ;
//  - chaque réglage a un nom et une ligne d'explication ; chaque bypass dit lequel il est (pédale, plugin, REAPER) ;
//  - interrupteurs et sélecteurs : exactement leur nombre de positions, avec le nom de chacune ;
//  - potards : pas logiques dans l'unité affichée (1 %, 0.1 sur 0 - 10, 0.5 dB, 1 Hz / 5 Hz / 50 Hz...).
#include <juce_core/juce_core.h>
#include <map>
#include <vector>
#include <cmath>
#include <limits>
#include "ChainHost.h"
#include "FxCategory.h"
#include "ParamTexts.h"

namespace ParamGuide
{
    using juce::String;
    using juce::StringArray;

    enum class Kind { knob, choice, push };

    // ---------------------------------------------------------------- textes des plugins
    // nombre en tête d'un texte de valeur, ramené à une unité de base (Hz, ms) : "4.47 kHz" -> 4470, "1.50 s" -> 1500
    struct Num { bool ok = false; double v = 0.0, res = 1.0; int dec = 0; String unit; };

    inline Num parseNum (const String& t)
    {
        Num n;
        const int len = t.length();
        int i = 0;
        while (i < len && ! juce::CharacterFunctions::isDigit (t[i])) ++i;
        if (i >= len) return n;
        const auto before = i > 0 ? t[i - 1] : (juce::juce_wchar) ' ';
        if (juce::CharacterFunctions::isLetter (before) && before != 'x' && before != 'X') return n;       // C4, A2...
        if (before == '#') return n;
        const bool neg = before == '-' || before == (juce::juce_wchar) 0x2212;
        const int start = i;
        while (i < len && juce::CharacterFunctions::isDigit (t[i])) ++i;
        if (i < len - 1 && t[i] == '.' && juce::CharacterFunctions::isDigit (t[i + 1]))
        {
            const int dot = i++;
            while (i < len && juce::CharacterFunctions::isDigit (t[i])) ++i;
            n.dec = i - dot - 1;
        }
        if (i < len && (t[i] == '/' || t[i] == ':')) return n;                                             // 1/16, 4:1
        n.v = t.substring (start, i).getDoubleValue();
        if (neg) n.v = -n.v;
        while (i < len && t[i] == ' ') ++i;
        int e = i;
        while (e < len && t[e] != ' ' && t[e] != '(' && t[e] != '/') ++e;
        n.unit = t.substring (i, e);
        double mult = 1.0;
        if (n.unit.equalsIgnoreCase ("kHz")) { mult = 1000.0; n.unit = "Hz"; }
        else if (n.unit == "s") { mult = 1000.0; n.unit = "ms"; }
        else if (n.unit == "us" || n.unit == String (juce::CharPointer_UTF8 ("\xc2\xb5s"))) { mult = 0.001; n.unit = "ms"; }
        n.v *= mult;
        n.res = std::pow (10.0, -n.dec) * mult;
        n.ok = true;
        return n;
    }

    // texte tel que le plugin le donne -> texte lisible (unité en double, décimales inutiles, accents mal codés)
    inline String clean (const String& raw)
    {
        String t = raw.trim();
        if (t.containsChar ((juce::juce_wchar) 0xc2))                                                      // UTF-8 codé deux fois : "7Â½"
        {
            String o;
            for (int i = 0; i < t.length(); ++i)
                if (! (t[i] == (juce::juce_wchar) 0xc2 && i + 1 < t.length() && t[i + 1] >= 0xa0 && t[i + 1] <= 0xbf)) o << String::charToString (t[i]);
            t = o;
        }
        auto tok = StringArray::fromTokens (t, " ", "");
        if (tok.size() >= 3 && tok[tok.size() - 1] == tok[tok.size() - 2] && ! juce::CharacterFunctions::isDigit (tok[tok.size() - 1][0]))
        {
            tok.remove (tok.size() - 1);                                                                   // "-60.0 dB dB"
            t = tok.joinIntoString (" ");
        }
        if (tok.size() == 2 && tok[0].equalsIgnoreCase ("off") && (tok[1] == "Hz" || tok[1] == "dB" || tok[1] == "%")) return "Off";
        // décimales : jamais plus de 3 chiffres utiles
        int i = 0;
        while (i < t.length() && ! juce::CharacterFunctions::isDigit (t[i])) ++i;
        const int start = i;
        while (i < t.length() && juce::CharacterFunctions::isDigit (t[i])) ++i;
        if (i > start && i < t.length() - 1 && t[i] == '.' && juce::CharacterFunctions::isDigit (t[i + 1]))
        {
            const int dot = i++;
            while (i < t.length() && juce::CharacterFunctions::isDigit (t[i])) ++i;
            const int dec = i - dot - 1;
            String tail = t.substring (i);
            String num = t.substring (start, i);
            double v = num.getDoubleValue();
            if (dec >= 3 && tail.trim() == "s" && v < 1.0) { v *= 1000.0; tail = " ms"; }                  // "0.0800000 s" -> "80 ms"
            if (dec >= 3 && ! (start > 0 && (t[start - 1] == 'x' || t[start - 1] == 'X')))
            {
                num = v >= 100.0 ? String (juce::roundToInt (v)) : String (v, v >= 10.0 ? 1 : (v >= 1.0 ? 2 : 3));      // String (v, 0) n'arrondit pas
                if (num.containsChar ('.')) num = num.trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
            }
            else if (tail.trim() == "%" && num.fromLastOccurrenceOf (".", false, false).containsOnly ("0")) num = num.upToFirstOccurrenceOf (".", false, false);
            String head = t.substring (0, start);
            if (v == 0.0 && head.endsWithChar ('-')) head = head.dropLastCharacters (1);                   // "-0.0 dB"
            if (v == 0.0 && head.endsWithChar ('+')) head = head.dropLastCharacters (1);
            t = head + num + tail;
        }
        return t;
    }

    // majuscule à chaque mot : « Bypass - BOW Footswitch » ; noms tout en capitales (REAPER), unités et « 4x » gardés
    inline String title (const String& t)
    {
        static const StringArray always { "ms", "us", "dB", "dBu", "dB/oct", "kHz", "inf" };              // unités, partout
        static const StringArray after { "s", "hz", "st", "oct", "mm", "cm", "bit", "bits", "cents", "semitones", "ips" };   // seulement après un nombre
        auto words = StringArray::fromTokens (t, " ", "");
        for (int w = 0; w < words.size(); ++w)
        {
            auto& word = words.getReference (w);
            int i = 0;
            while (i < word.length() && ! juce::CharacterFunctions::isLetterOrDigit (word[i])) ++i;       // « (nominal) »
            if (i >= word.length() || ! juce::CharacterFunctions::isLowerCase (word[i]) || always.contains (word.substring (i))
                || word.containsAnyOf ("0123456789") || (after.contains (word.substring (i)) && w > 0 && words[w - 1].containsAnyOf ("0123456789"))) continue;
            word = word.substring (0, i) + String::charToString (juce::CharacterFunctions::toUpperCase (word[i])) + word.substring (i + 1);
        }
        return words.joinIntoString (" ");
    }

    // ---------------------------------------------------------------- échelle d'un potard
    struct Scale
    {
        static constexpr int N = 128;
        bool numeric = false, rising = true, skewed = false;
        bool unit01 = false, unitSigned = false, pan = false;           // 0..1 sans unité -> %, -1..1 -> -100..+100 %, L / R
        bool time = false, percent = false, isDb = false;
        double lo = 0.0, hi = 1.0, vLo = 0.0, vHi = 1.0, step = 0.01;
        double zero = -1.0;                                              // position du zéro (réglage de part et d'autre d'un centre)
        std::vector<double> tv;                                          // valeurs lues tous les 1/128
        double parts() const { return zero == 0.5 ? 200.0 : 100.0; }     // textes sans nombre suivi : 1 % de la course (de chaque côté du centre)
    };

    struct Item
    {
        int param = 0;
        String raw, name, hint;
        Kind kind = Kind::knob;
        int order = 0;                                                   // 0 : réglages ; 1 et + : bypass et mix de REAPER, à la fin
        bool midi = false, bypass = false, flat = false;
        bool ready = false;                                              // positions / échelle calculées (à l'affichage)
        std::vector<double> pos; StringArray labels;                     // sélecteur : valeur et nom de chaque position
        Scale sc;
        String left, right;                                              // valeurs aux deux bouts du potard
    };

    class Guide
    {
    public:
        std::vector<Item> items;
        std::vector<int> main, midi;                                     // rangs dans items, dans l'ordre d'affichage

        // usedSwitch : paramètre ON / OFF dont Octopus se sert pour ce bloc (-1 : bypass de REAPER)
        void build (ChainHost& h, int fx, const String& plugin, int usedSwitch)
        {
            items.clear(); main.clear(); midi.clear(); flats.clear(); all.clear();
            name = FxCat::shortName (plugin).toLowerCase();
            used = usedSwitch;
            const int n = h.numParams (fx);
            const bool idents = n > 0 && h.paramIdent (fx, n - 1).isNotEmpty();
            for (int p = 0; p < n; ++p)
            {
                const auto raw = h.paramName (fx, p);
                if (isEmulatedCc (raw)) continue;                        // "MIDI CC 0|0" ... "MIDI CC 15|129"
                const auto id = idents ? h.paramIdent (fx, p) : String();
                all[raw.toLowerCase()] = p;
                const bool last3 = ! idents && p >= n - 3 && n >= 3 && h.paramName (fx, n - 3) == "Bypass" && h.paramName (fx, n - 1) == "Delta";
                const bool rBypass = id.endsWith (":bypass") || (last3 && p == n - 3);
                const bool rWet    = id.endsWith (":wet")    || (last3 && p == n - 2);
                const bool rDelta  = id.endsWith (":delta")  || (last3 && p == n - 1);
                Item it;
                it.param = p; it.raw = raw;
                if (rDelta)
                {
                    if (h.getParam (fx, p) < 0.5) continue;               // écoute de contrôle de REAPER : montrée seulement si elle est restée allumée
                    it.name = dotted ("Delta", "REAPER"); it.hint = "You only hear what the effect changes: leave it OFF";
                    toggle (it, false, "Off", "On"); it.order = 5;
                }
                else if (rBypass)
                {
                    it.name = dotted ("Bypass", "REAPER"); it.hint = "REAPER switches the effect off, it stops using the CPU" + usedNote (used < 0);
                    toggle (it, false, "Active", "Bypassed"); it.order = 3; it.bypass = true;
                }
                else if (rWet)
                {
                    it.name = dotted ("Wet", "REAPER"); it.hint = "REAPER's own dry / wet for this effect, 100 % = as the plug-in sounds"; it.order = 4;
                }
                else if (id.endsWith (":1652125811"))                     // paramètre de bypass que le format VST3 ajoute
                {
                    it.name = dotted ("Bypass", "plug-in (VST3)"); it.hint = "The plug-in keeps running and lets the dry sound through" + usedNote (used == p);
                    toggle (it, false, "Active", "Bypassed"); it.order = 2; it.bypass = true;
                }
                else if (id.endsWith (":1886548852")) continue;           // "Program" : la liste de presets, déjà dans PRESETS
                else if (! describe (h, fx, it)) continue;
                items.push_back (it);
            }
            for (auto& it : items) it.name = title (it.name);
            arrange (h, fx);
            // même nom deux fois après nettoyage : on garde les noms complets
            for (size_t a = 0; a < main.size(); ++a)
                for (size_t b = a + 1; b < main.size(); ++b)
                {
                    auto &x = items[(size_t) main[a]], &y = items[(size_t) main[b]];
                    if (x.name == y.name && ! x.raw.equalsIgnoreCase (y.raw)) { x.name = title (x.raw); y.name = title (y.raw); }
                }
        }

        // à appeler à chaque lecture : vrai si un réglage a apparu ou disparu (mode changé dans le plugin...)
        bool refresh (ChainHost& h, int fx)
        {
            const auto m = main, d = midi;
            arrange (h, fx);
            return m != main || d != midi;
        }

        // positions ou échelle d'un réglage, calculées la première fois qu'il est affiché
        void ensure (ChainHost& h, int fx, Item& it)
        {
            if (it.ready) return;
            it.ready = true;
            if (it.kind == Kind::choice)
            {
                if (it.labels.isEmpty() && ! it.pos.empty() && it.pos.size() <= 512)
                {
                    for (auto v : it.pos) it.labels.add (label (textAt (h, fx, it.param, v)));
                    mergeSame (it);
                }
                return;
            }
            if (it.kind != Kind::knob) return;
            makeScale (h, fx, it);
            // peu de valeurs possibles (0 à 9...) : un sélecteur
            const auto& s = it.sc;
            const int c = s.numeric && ! s.skewed && s.vLo == 0.0 && s.vHi == 1.0 ? juce::roundToInt ((s.hi - s.lo) / s.step) + 1 : 0;
            if (c >= 2 && c <= 12 && std::abs ((c - 1) * s.step - (s.hi - s.lo)) < 1.0e-6)
            {
                it.kind = Kind::choice;
                for (int k = 0; k < c; ++k) { it.pos.push_back ((double) k / (c - 1)); it.labels.add (text1 (h, fx, it, it.pos.back())); }
            }
        }

        static String text1 (ChainHost& h, int fx, const Item& it, double v) { return shown (it.sc, textAt (h, fx, it.param, v)); }

        // ------------------------------------------------------------ valeurs
        static int current (const Item& it, double v)                     // position la plus proche
        {
            int best = 0; double bd = 1.0e9;
            for (size_t k = 0; k < it.pos.size(); ++k) if (std::abs (it.pos[k] - v) < bd) { bd = std::abs (it.pos[k] - v); best = (int) k; }
            return best;
        }

        String text (ChainHost& h, int fx, const Item& it, double v) const
        {
            if (it.kind == Kind::choice)
            {
                const int k = current (it, v);
                if (juce::isPositiveAndBelow (k, it.labels.size()) && it.labels[k].isNotEmpty()) return it.labels[k];
                return clean (h.paramText (fx, it.param));
            }
            auto t = textAt (h, fx, it.param, v);
            if (t.isEmpty()) t = clean (h.paramText (fx, it.param));
            return shown (it.sc, t);
        }

        double snap (ChainHost& h, int fx, const Item& it, double v) const
        {
            v = juce::jlimit (0.0, 1.0, v);
            const auto& s = it.sc;
            if (! s.numeric) return std::round (v * s.parts()) / s.parts();
            if (v <= 0.004) return 0.0;
            if (v >= 0.996) return 1.0;
            const auto n = num (h, fx, it.param, v);
            if (! n.ok) return v < 0.5 ? 0.0 : 1.0;                       // zone « Off » / « Infinite »
            const double st = stepAt (s, n);
            return find (h, fx, it, juce::jlimit (s.lo, s.hi, std::round (n.v / st) * st));
        }

        double nudge (ChainHost& h, int fx, const Item& it, double v, int dir) const     // un pas à droite (+1) ou à gauche (-1)
        {
            const auto& s = it.sc;
            if (it.kind == Kind::choice) return it.pos.empty() ? v : it.pos[(size_t) juce::jlimit (0, (int) it.pos.size() - 1, current (it, v) + dir)];
            if (! s.numeric) return juce::jlimit (0.0, 1.0, std::round (v * s.parts() + dir) / s.parts());
            auto n = num (h, fx, it.param, v);
            if (! n.ok) return dir > 0 ? (v < 0.5 ? s.vLo : v) : (v > 0.5 ? s.vHi : v);  // on quitte le bout « Off »
            const int up = s.rising ? dir : -dir;
            for (int tries = 0; tries < 4; ++tries)
            {
                Num m = n; if ((up > 0) != (n.v >= 0.0)) m.v *= 1.0 - 1.0e-6;             // vers zéro : pas de la décade du dessous
                const double st = stepAt (s, m);
                const double r = up > 0 ? (std::floor (n.v / st + 1.0e-4) + 1.0) * st : (std::ceil (n.v / st - 1.0e-4) - 1.0) * st;
                if (r > s.hi + 1.0e-9 || r < s.lo - 1.0e-9) return dir > 0 ? 1.0 : 0.0;
                const double w = find (h, fx, it, r);
                if ((w - v) * dir > 1.0e-7) return w;
                n.v = r;                                                                  // le texte arrondi n'a pas bougé : pas suivant
            }
            return juce::jlimit (0.0, 1.0, v + dir * 0.01);
        }

        static bool isEmulatedCc (const String& n) { return n.startsWith ("MIDI CC ") && n.containsChar ('|'); }

    private:
        String name;
        int used = -1;
        std::map<String, int> all;                                       // nom -> numéro du paramètre
        std::vector<std::pair<int, String>> flats;                       // réglages au texte constant : le plugin n'en a pas l'usage pour l'instant

        static String dotted (const String& a, const String& b) { return a + " - " + b; }
        static String usedNote (bool on) { return on ? String (" - Used by Octopus") : String(); }

        static void toggle (Item& it, bool inverted, const String& a, const String& b)     // deux positions, a à gauche
        {
            it.kind = Kind::choice;
            it.pos = inverted ? std::vector<double> { 1.0, 0.0 } : std::vector<double> { 0.0, 1.0 };
            it.labels = StringArray { a, b };
        }

        static void mergeSame (Item& it)                                 // crans voisins de même nom : une seule position
        {
            std::vector<double> pos; StringArray names;
            const int n = it.labels.size();
            for (int a = 0; a < n;)
            {
                int b = a;
                while (b + 1 < n && it.labels[b + 1] == it.labels[a] && it.labels[a].isNotEmpty()) ++b;
                pos.push_back (it.pos[(size_t) (a == 0 ? 0 : (b == n - 1 ? n - 1 : (a + b) / 2))]);
                names.add (it.labels[a]);
                a = b + 1;
            }
            if (pos.size() >= 2) { it.pos = pos; it.labels = names; }
        }

        static String textAt (ChainHost& h, int fx, int p, double v) { return clean (h.paramTextAt (fx, p, v)); }
        static Num num (ChainHost& h, int fx, int p, double v) { return parseNum (h.paramTextAt (fx, p, v)); }

        static String label (const String& t)                            // nom d'une position
        {
            if (t.equalsIgnoreCase ("false")) return "Off";
            if (t.equalsIgnoreCase ("true")) return "On";
            return title (t);
        }

        // nom, explication, sorte de commande ; false : paramètre retiré du panneau
        bool describe (ChainHost& h, int fx, Item& it)
        {
            const auto e = ParamTexts::find (name, it.raw);
            if (e.name == "-") return false;
            it.hint = e.hint;
            it.midi = it.raw.containsIgnoreCase ("MIDI") || it.raw.containsWholeWord ("CC");

            // « Expression Pedal (toe up 0 % / toe down 100 %) » : la parenthèse devient l'explication
            it.name = it.raw.trim();
            const int open = it.name.indexOf (" (");
            if (e.name.isEmpty() && open > 0 && it.name.endsWithChar (')'))
            {
                const auto in = it.name.substring (open + 2, it.name.length() - 1).trim();
                it.name = it.name.substring (0, open).trim();
                if (it.hint.isEmpty() && in != "selector" && in != "switch") it.hint = in.substring (0, 1).toUpperCase() + in.substring (1);
            }

            const int steps = h.paramSteps (fx, it.param);
            if (steps > 16 && countsUp (h, fx, it.param)) {}             // -24 ... +24, canaux MIDI, tempo : un potard à pas entiers
            else if (steps >= 2)
            {
                it.kind = Kind::choice;
                for (int k = 0; k < steps; ++k) it.pos.push_back ((double) k / (double) (steps - 1));
                if (steps == 2) it.labels = StringArray { label (textAt (h, fx, it.param, 0.0)), label (textAt (h, fx, it.param, 1.0)) };
            }
            else findPositions (h, fx, it);

            if (e.name.startsWithChar ('!')) { it.kind = Kind::push; it.name = e.name.substring (1); return true; }
            if (e.name.startsWithChar ('@'))                             // interrupteur propre au plugin
            {
                it.name = dotted ("Bypass", e.name.substring (1));
                it.order = 1; it.bypass = true;
            }
            else if (e.name.isNotEmpty()) it.name = e.name;

            // tout interrupteur de bypass se lit pareil : Active à gauche, Bypassed à droite
            const bool saysBypass = it.raw.containsIgnoreCase ("bypass");
            if ((it.bypass || saysBypass) && it.pos.size() == 2 && it.labels.size() == 2)
            {
                const auto a = it.labels[0].toLowerCase(), b = it.labels[1].toLowerCase();
                const bool onOff = (a == "off" && b == "on") || (a == "on" && b == "off");
                if (onOff)
                {
                    const bool effectOnWhenOn = ! saysBypass || it.raw.containsIgnoreCase ("effect on") || it.raw.containsIgnoreCase ("bypass when off");
                    const int onPos = a == "on" ? 0 : 1;                  // position dont le texte est « On »
                    const int active = effectOnWhenOn ? onPos : 1 - onPos;
                    toggle (it, active == 1, "Active", "Bypassed");
                }
            }
            if (it.bypass) it.hint = (it.hint.isNotEmpty() ? it.hint : String ("The plug-in's own ON / OFF switch")) + usedNote (used == it.param);
            return true;
        }

        bool countsUp (ChainHost& h, int fx, int p) const                // nombres qui montent (ou descendent) d'un bout à l'autre
        {
            int up = 0, down = 0; Num last;
            for (int k = 1; k <= 9; ++k)
            {
                const auto n = num (h, fx, p, k / 10.0);
                if (! n.ok) return false;
                if (k > 1) { up += n.v > last.v; down += n.v < last.v; }
                last = n;
            }
            return (up > 0) != (down > 0);
        }

        // le plugin n'annonce pas de crans : ses textes les montrent (réglages entiers, vrai / faux, notes...)
        void findPositions (ChainHost& h, int fx, Item& it)
        {
            StringArray nine;
            for (int k = 0; k <= 8; ++k) nine.add (textAt (h, fx, it.param, k / 8.0));
            if (nine[0].isEmpty()) return;                               // pas de lecture à distance (vieux REAPER) : potard simple
            auto u = nine; u.removeDuplicates (false);
            if (u.size() == 1)
            {
                it.flat = true;                                          // même texte partout : réglage absent de la capture chargée, etc.
                flats.push_back ({ it.param, nine[0] });
                return;
            }
            const bool n0 = parseNum (nine[1]).ok && parseNum (nine[4]).ok;
            if (u.size() == 9 && n0) return;                             // continu
            struct G { String t; double a, b; };
            std::vector<G> g;
            int numbers = 0;
            constexpr int M = 256;
            for (int k = 0; k <= M; ++k)
            {
                const double v = (double) k / M;
                const auto t = textAt (h, fx, it.param, v);
                if (g.empty() || g.back().t != t) { g.push_back ({ t, v, v }); if (parseNum (t).ok) ++numbers; } else g.back().b = v;
                if (g.size() > 100) return;
            }
            const int c = (int) g.size();
            if (c < 2 || c > (numbers * 2 > c ? 12 : 100)) return;       // chiffres : au-delà de 12 positions, un potard à pas entiers
            bool even = true;
            for (int k = 0; even && k < c; ++k) even = textAt (h, fx, it.param, (double) k / (c - 1)) == g[(size_t) k].t;
            it.kind = Kind::choice;
            for (int k = 0; k < c; ++k)
            {
                it.pos.push_back (even ? (double) k / (c - 1) : (k == 0 ? 0.0 : (k == c - 1 ? 1.0 : 0.5 * (g[(size_t) k].a + g[(size_t) k].b))));
                it.labels.add (label (g[(size_t) k].t));
            }
            if (c == 2 && it.labels[0] == "0" && it.labels[1] == "1") it.labels = StringArray { "Off", "On" };
        }

        // ------------------------------------------------------------ réglages visibles dans l'état actuel du plugin
        double val (ChainHost& h, int fx, const String& pn, double def = 0.0) const
        {
            const auto i = all.find (pn.toLowerCase());
            return i == all.end() ? def : h.getParam (fx, i->second);
        }
        bool has (const String& pn) const { return all.count (pn.toLowerCase()) > 0; }

        bool visible (ChainHost& h, int fx, const Item& it) const
        {
            const auto n = it.raw.toLowerCase();
            const auto on = [&] (const char* p) { return val (h, fx, p) >= 0.5; };
            if (name == "darkbass")
            {
                const bool vdu = on ("Model"), unlinked = vdu && on ("EQ Mode");
                if (n == "eq mode") return vdu;
                if (n.endsWith (" unlinked")) return unlinked;
                for (auto* l : { "bass", "low mids", "high mids", "treble", "low mid switch", "high mid switch" }) if (n == l) return ! unlinked;
                if (n.startsWith ("cab ") || n.startsWith ("tweeter "))
                {
                    if (! on ("Active Cab")) return false;
                    if (n == "cab 1 active" || n == "cab 2 active") return true;
                    return n.contains ("1") ? on ("Cab 1 Active") : on ("Cab 2 Active");
                }
            }
            if (name == "echoflex")
            {
                const int src = juce::roundToInt (val (h, fx, "Time Source") * 2.0);
                if (n == "tap time") return src == 1;
                if (n == "sync division") return src == 2;
            }
            if (name == "space sonar 209")
            {
                const int in = juce::roundToInt (val (h, fx, "Input", 1.0) * 2.0);
                if (n == "mic volume") return in == 0;
                if (n == "from p.a. volume") return in == 1;
                if (n == "instrument volume") return in == 2;
            }
            if (name == "compmix" || name == "lmix" || name == "509")
                for (auto* pre : { "", "compmix ", "lmix " })
                    if (n.startsWith (pre) && has (String (pre) + "Multiband"))
                    {
                        const auto r = n.substring (String (pre).length());
                        if (r.startsWith ("crossover") || (! n.startsWith ("lmix ") && name != "lmix" && ! n.startsWith ("premix ") && (r.startsWith ("low ") || r.startsWith ("high "))))
                            return val (h, fx, String (pre) + "Multiband") >= 0.5;
                    }
            if (name == "qmix" || name == "509")
            {
                const String pre = name == "509" ? "qmix band " : "band ";
                if (n.startsWith (pre))
                {
                    const int b = n.substring (pre.length()).getIntValue();
                    const String mine = pre + String (b);
                    if (val (h, fx, mine + " used") >= 0.5) return true;
                    if (n != mine + " used") return false;
                    for (int k = 1; k < b; ++k) if (val (h, fx, pre + String (k) + " used") < 0.5) return false;   // une seule bande libre proposée
                    return true;
                }
            }
            return true;
        }

        void arrange (ChainHost& h, int fx)
        {
            for (auto& f : flats)                                        // capture changée : le réglage a maintenant une vraie valeur
                if (f.second.isNotEmpty() && textAt (h, fx, f.first, 0.0) != textAt (h, fx, f.first, 1.0))
                {
                    f.second.clear();
                    for (auto& it : items) if (it.param == f.first) { it.flat = false; it.ready = false; it.pos.clear(); it.labels.clear(); it.kind = Kind::knob; findPositionsAgain (h, fx, it); }
                }
            main.clear(); midi.clear();
            for (int o = 0; o <= 5; ++o)
                for (size_t k = 0; k < items.size(); ++k)
                    if (items[k].order == o && ! items[k].flat && visible (h, fx, items[k])) (items[k].midi ? midi : main).push_back ((int) k);
        }
        void findPositionsAgain (ChainHost& h, int fx, Item& it) { const auto keep = flats; findPositions (h, fx, it); flats = keep; }

        // ------------------------------------------------------------ échelle
        void makeScale (ChainHost& h, int fx, Item& it)
        {
            auto& s = it.sc;
            s.tv.assign ((size_t) Scale::N + 1, std::numeric_limits<double>::quiet_NaN());
            int ok = 0, first = -1, last = -1;
            double finest = 1.0e9;
            StringArray units;
            for (int k = 0; k <= Scale::N; ++k)
            {
                const auto n = num (h, fx, it.param, (double) k / Scale::N);
                if (! n.ok) continue;
                s.tv[(size_t) k] = n.v; ++ok; if (first < 0) first = k; last = k;
                finest = juce::jmin (finest, n.res);
                units.addIfNotAlreadyThere (n.unit);
            }
            const auto t0 = textAt (h, fx, it.param, 0.0), t1 = textAt (h, fx, it.param, 1.0);
            it.left = shown (s, t0); it.right = shown (s, t1);
            if (ok >= Scale::N * 6 / 10 && last > first && units.size() <= 2)
            {
                int up = 0, down = 0;
                double prev = s.tv[(size_t) first];
                for (int k = first; k <= last; ++k)
                    if (! std::isnan (s.tv[(size_t) k])) { up += s.tv[(size_t) k] > prev; down += s.tv[(size_t) k] < prev; prev = s.tv[(size_t) k]; }
                s.numeric = (up == 0) != (down == 0);
                s.rising = up > 0;
            }
            if (! s.numeric)
            {
                // « Dry 100 % ... Wet 100 % », « L 100 ... C ... R 100 » : réglage autour du centre
                const auto a = parseNum (t0), b = parseNum (t1);
                if (a.ok && b.ok && std::abs (a.v - b.v) < 1.0e-9 && t0 != t1) s.zero = 0.5;
                return;
            }
            const double a = s.tv[(size_t) first], b = s.tv[(size_t) last];
            s.lo = juce::jmin (a, b); s.hi = juce::jmax (a, b);
            s.vLo = (double) first / Scale::N; s.vHi = (double) last / Scale::N;
            const double span = s.hi - s.lo;
            const auto unit = units.size() > 0 ? units[units.size() - 1] : String();
            s.time = units.contains ("ms"); s.percent = unit == "%"; s.isDb = unit.startsWithIgnoreCase ("db");
            const double mid = s.tv[(size_t) ((first + last) / 2)];
            s.skewed = ! std::isnan (mid) && std::abs (mid - 0.5 * (s.lo + s.hi)) > 0.12 * span;
            if (unit.isEmpty() && s.lo == 0.0 && std::abs (s.hi - 1.0) < 1.0e-6) { s.unit01 = true; s.step = 0.01; }
            else if (unit.isEmpty() && finest <= 0.011 && std::abs (s.lo + 1.0) < 1.0e-6 && std::abs (s.hi - 1.0) < 1.0e-6)
            {
                s.unitSigned = true; s.step = 0.01;
                s.pan = it.raw.containsWholeWordIgnoreCase ("pan") || it.raw.containsIgnoreCase ("balance");
            }
            else
            {
                // le plus petit pas « rond » que le texte peut montrer, sans dépasser 300 pas sur la course
                const double least = s.isDb ? (span <= 15.0 ? 0.1 : (span <= 130.0 ? 0.5 : 1.0)) : (span >= 50.0 ? 1.0 : 0.0);
                s.step = finest;
                for (double c : { 0.01, 0.1, 0.5, 1.0, 5.0, 10.0, 50.0, 100.0, 500.0, 1000.0 })
                    if (c >= finest * 0.999) { s.step = c; if (c >= least && span / c <= 300.0) break; }
            }
            if (s.lo < 0.0 && s.hi > 0.0)
            {
                const double z = findRaw (h, fx, it, 0.0);
                if (z > 0.3 && z < 0.7) s.zero = z;
            }
            if (s.unit01 || s.unitSigned) { it.left = shown (s, t0); it.right = shown (s, t1); }
        }

        static double stepAt (const Scale& s, const Num& n)
        {
            if (! s.skewed || s.isDb || s.percent || s.unit01) return s.step;
            const double m = std::abs (n.v);
            const double st = m < 1.0 ? (s.time ? 0.1 : 0.01) : (m < 10.0 ? 0.1 : (m < 100.0 ? 1.0 : (m < 1000.0 ? 5.0 : (m < 10000.0 ? 50.0 : 500.0))));
            return juce::jmax (st, n.res);
        }

        double find (ChainHost& h, int fx, const Item& it, double r) const
        {
            if (std::abs (r - it.sc.lo) < 1.0e-9 && (it.sc.rising ? it.sc.vLo == 0.0 : it.sc.vHi == 1.0)) return it.sc.rising ? 0.0 : 1.0;
            if (std::abs (r - it.sc.hi) < 1.0e-9 && (it.sc.rising ? it.sc.vHi == 1.0 : it.sc.vLo == 0.0)) return it.sc.rising ? 1.0 : 0.0;
            return findRaw (h, fx, it, r);
        }
        double findRaw (ChainHost& h, int fx, const Item& it, double r) const              // position dont le texte affiche r
        {
            const auto& s = it.sc;
            if (! s.skewed)
            {
                double f = (r - s.lo) / (s.hi - s.lo); if (! s.rising) f = 1.0 - f;
                const double v = s.vLo + (s.vHi - s.vLo) * f;
                const auto n = num (h, fx, it.param, v);
                if (n.ok && std::abs (n.v - r) <= n.res * 0.5 + 1.0e-9) return v;
            }
            const auto side = [&] (double v, double lim) { const auto n = num (h, fx, it.param, v); return n.ok && (s.rising ? n.v >= lim : n.v <= lim); };
            const auto edge = [&] (double lim)                                             // premier v où le texte atteint lim
            {
                double a = s.vLo, b = s.vHi;
                for (int k = 1; k <= Scale::N; ++k)
                    if (! std::isnan (s.tv[(size_t) k]) && (s.rising ? s.tv[(size_t) k] >= lim : s.tv[(size_t) k] <= lim)) { b = (double) k / Scale::N; a = juce::jmax (s.vLo, (double) (k - 1) / Scale::N); break; }
                for (int k = 0; k < 18; ++k) { const double m = 0.5 * (a + b); (side (m, lim) ? b : a) = m; }
                return b;
            };
            const auto n = num (h, fx, it.param, edge (r));
            const double tiny = juce::jmax (1.0e-9, (n.ok ? n.res : 0.01) * 0.5) * (s.rising ? 1.0 : -1.0);
            const double e1 = edge (r - tiny * 0.2), e2 = edge (r + tiny);
            return juce::jlimit (0.0, 1.0, e2 - e1 < 0.05 ? 0.5 * (e1 + e2) : e1);
        }

        static String shown (const Scale& s, const String& t)                              // 0..1 sans unité -> pourcentage
        {
            if (! s.unit01 && ! s.unitSigned) return t.containsAnyOf ("0123456789") ? t : title (t);      // « Off The String », « Infinite »
            const auto n = parseNum (t);
            if (! n.ok) return t;
            const int p = juce::roundToInt (n.v * 100.0);
            if (s.pan) return p == 0 ? String ("C") : (p < 0 ? "L " : "R ") + String (std::abs (p));
            return (s.unitSigned && p > 0 ? "+" : "") + String (p) + " %";
        }
    };
}
