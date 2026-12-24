#pragma once
// Chaîne simulée dont les paramètres viennent d'un relevé fait dans REAPER (fichier texte hors dépôt) : pour tester le
// panneau des réglages sur les vrais noms, crans et textes de tous les plugins installés.
#include "ChainHost.h"
#include "ParamGuide.h"
#include <map>

class TableHost : public DemoChainHost
{
public:
    struct P { int index = 0, steps = 0; juce::String name, ident, now; double value = 0.0; juce::StringArray t; };
    std::map<juce::String, std::vector<P>> table;                        // nom court du plugin -> paramètres
    juce::StringArray names;

    explicit TableHost (const juce::File& f)
    {
        std::vector<P>* cur = nullptr;
        for (auto& l : juce::StringArray::fromLines (f.loadFileAsString()))
        {
            const auto c = juce::StringArray::fromTokens (l, "\t", "");
            if (c.size() >= 2 && c[0] == "#FX") { const auto n = FxCat::shortName ("VST3: " + c[1]); names.add ("VST3: " + c[1]); cur = &table[n]; continue; }
            if (cur == nullptr || c.size() < 15 || l.startsWithChar ('#')) continue;
            P p; p.index = c[0].getIntValue(); p.name = c[1]; p.ident = c[2];
            const double st = c[4].getDoubleValue();
            p.steps = c[7] == "true" ? 2 : (st > 0.0 ? juce::roundToInt (1.0 / st) + 1 : 0);
            p.value = c[12].getDoubleValue(); p.now = c[13]; p.t = juce::StringArray::fromTokens (c[14], "|", "");
            cur->push_back (p);
        }
    }
    void only (const juce::String& plugin) { chain.clearQuick(); add ("VST3: Octopus (Nine Hands DSP)", 0); add (plugin, 1); chain.getReference (0).isSelf = true; }

    std::vector<P>* of (int i) { const auto k = table.find (FxCat::shortName (info (i).original)); return k == table.end() ? nullptr : &k->second; }
    const P* at (int i, int p) { auto* v = of (i); return v != nullptr && juce::isPositiveAndBelow (p, (int) v->size()) ? &(*v)[(size_t) p] : nullptr; }

    int numParams (int i) override { auto* v = of (i); return v != nullptr ? (int) v->size() : DemoChainHost::numParams (i); }
    juce::String paramName (int i, int p) override { auto* q = at (i, p); return q != nullptr ? q->name : DemoChainHost::paramName (i, p); }
    juce::String paramIdent (int i, int p) override { auto* q = at (i, p); return q != nullptr ? q->ident : DemoChainHost::paramIdent (i, p); }
    int paramSteps (int i, int p) override { auto* q = at (i, p); return q != nullptr ? q->steps : DemoChainHost::paramSteps (i, p); }
    double getParam (int i, int p) override
    {
        auto* q = at (i, p);
        if (q == nullptr) return DemoChainHost::getParam (i, p);
        const auto k = info (i).guid + "/" + juce::String (p);
        const double v = values.contains (k) ? (double) values[k] : q->value;
        return q->steps >= 2 ? std::round (v * (q->steps - 1)) / (q->steps - 1) : v;
    }
    juce::String paramText (int i, int p) override { return at (i, p) != nullptr ? paramTextAt (i, p, getParam (i, p)) : DemoChainHost::paramText (i, p); }

    juce::String paramTextAt (int i, int p, double v) override
    {
        auto* q = at (i, p);
        if (q == nullptr) return DemoChainHost::paramTextAt (i, p, v);
        const auto& t = q->t;
        if (q->steps >= 2)
        {
            v = std::round (v * (q->steps - 1)) / (q->steps - 1);
            auto u = t; u.removeDuplicates (false);
            if (u.size() == q->steps) return u[juce::roundToInt (v * (q->steps - 1))];                   // tous les noms sont dans le relevé
            for (int k = 0; k <= 8; ++k) if (std::abs (std::floor (k / 8.0 * (q->steps - 1) + 0.5) / (q->steps - 1) - v) < 1.0e-9 && (q->steps <= 9 || ! ParamGuide::parseNum (t[4]).ok)) return t[k];
            if (! ParamGuide::parseNum (t[4]).ok || ! ParamGuide::parseNum (t[6]).ok) return "Choice " + juce::String (juce::roundToInt (v * (q->steps - 1)) + 1);
        }
        if (v <= 0.0) return t[0];
        if (v >= 1.0) return t[8];
        const int k = juce::jlimit (0, 7, (int) std::floor (v * 8.0));
        const double f = v * 8.0 - k;
        auto a = ParamGuide::parseNum (t[k]), b = ParamGuide::parseNum (t[k + 1]);
        if (! a.ok && ! b.ok) return t[juce::roundToInt (v * 8.0)];
        if (! a.ok) { a = b; const auto c = ParamGuide::parseNum (t[juce::jmin (8, k + 2)]); if (f < 0.06) return t[k]; if (c.ok) a.v = b.v > 0 && c.v > 0 && c.v / b.v > 1.6 ? b.v * b.v / c.v : 2 * b.v - c.v; }
        if (! b.ok) { b = a; const auto c = ParamGuide::parseNum (t[juce::jmax (0, k - 1)]); if (f > 0.94) return t[k + 1]; if (c.ok) b.v = a.v > 0 && c.v > 0 && a.v / c.v > 1.6 ? a.v * a.v / c.v : 2 * a.v - c.v; }
        double x = a.unit != "%" && ! t[0].startsWith ("L ") && a.v > 0 && b.v > 0 && juce::jmax (a.v / b.v, b.v / a.v) > 1.5 ? a.v * std::pow (b.v / a.v, f) : a.v + (b.v - a.v) * f;
        // course droite d'un bout à l'autre : les 9 textes sont des arrondis, on repart des deux bouts
        {
            const auto z0 = ParamGuide::parseNum (t[0]), z8 = ParamGuide::parseNum (t[8]);
            bool straight = z0.ok && z8.ok;
            for (int j = 1; straight && j < 8; ++j) { const auto m = ParamGuide::parseNum (t[j]); straight = m.ok && std::abs (m.v - (z0.v + (z8.v - z0.v) * j / 8.0)) <= juce::jmax (m.res, z0.res) * 1.01; }
            if (straight) x = z0.v + (z8.v - z0.v) * v;
        }
        // écrit comme le voisin dont l'unité convient
        const auto& like = f < 0.5 && ParamGuide::parseNum (t[k]).ok ? t[k] : (ParamGuide::parseNum (t[k + 1]).ok ? t[k + 1] : t[k]);
        auto n = ParamGuide::parseNum (like);
        const int fine = juce::jmax (a.dec, b.dec);                      // "0", "0.5", "1"
        int s = 0; while (s < like.length() && ! juce::CharacterFunctions::isDigit (like[s])) ++s;
        int e = s; while (e < like.length() && (juce::CharacterFunctions::isDigit (like[e]) || like[e] == '.')) ++e;
        const double mult = n.res * std::pow (10.0, n.dec);
        auto head = like.substring (0, s);
        while (head.endsWithChar ('-') || head.endsWithChar ('+')) head = head.dropLastCharacters (1);
        const bool plus = t.joinIntoString ("|").containsChar ('+');
        return head + (x < 0 ? "-" : (plus && x > 0 ? "+" : "")) + (fine > 0 ? juce::String (std::abs (x) / mult, n.unit == (f < 0.5 ? b : a).unit ? fine : juce::jmax (1, n.dec)) : juce::String (juce::roundToInt (std::abs (x) / mult))) + like.substring (e);
    }
};
