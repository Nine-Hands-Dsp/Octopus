// Contrôle du panneau des réglages (ParamGuide) sur un relevé de paramètres fait dans REAPER : guide <relevé.txt> [plugin]
#include "../render/TableHost.h"
using namespace juce;
static int failures = 0, controls = 0, hidden = 0, noHint = 0;
static void fail (const String& what) { std::printf ("FAIL %s\n", what.toRawUTF8()); ++failures; }

int main (int argc, char** argv)
{
    const File table { String { argv[1] } };
    TableHost h (table);
    const String want = argc > 2 ? argv[2] : "";
    const bool verbose = argc > 2;
    for (auto& plug : h.names)
    {
        if (want.isNotEmpty() && want != "all" && ! plug.containsIgnoreCase (want)) continue;
        h.only (plug);
        ParamGuide::Guide g;
        g.build (h, 1, plug, -1);
        const int total = h.numParams (1);
        if (verbose) std::printf ("\n== %s : %d -> %d (+ %d MIDI)\n", FxCat::shortName (plug).toRawUTF8(), total, (int) g.main.size(), (int) g.midi.size());
        hidden += total - (int) g.main.size() - (int) g.midi.size();
        StringArray seen;
        for (int pass = 0; pass < 2; ++pass)
            for (int idx : pass == 0 ? g.main : g.midi)
            {
                auto& it = g.items[(size_t) idx];
                g.ensure (h, 1, it);
                ++controls;
                const String id = FxCat::shortName (plug) + " / " + it.name;
                if (seen.contains (it.name + it.raw)) std::printf ("note %s : meme nom deux fois dans le plugin lui-meme\n", id.toRawUTF8());
                else if (seen.contains (it.name)) fail (id + " : nom en double");
                seen.add (it.name); seen.add (it.name + it.raw);
                if (it.hint.isEmpty()) ++noHint;
                String extra;
                double v = h.getParam (1, it.param);
                if (it.kind == ParamGuide::Kind::choice)
                {
                    const int n = (int) it.pos.size();
                    if (it.labels.size() != n) fail (id + " : noms des positions manquants");
                    // de bout en bout : exactement n positions, chacune avec son texte
                    double w = it.pos[0]; StringArray l; l.add (g.text (h, 1, it, w));
                    for (int k = 1; k < n; ++k) { w = g.nudge (h, 1, it, w, 1); l.add (g.text (h, 1, it, w)); if (std::abs (w - it.pos[(size_t) k]) > 1e-9) fail (id + " : position sautée"); }
                    if (g.nudge (h, 1, it, w, 1) != w) fail (id + " : dépasse la dernière position");
                    extra = String (n) + " pos [" + it.labels.joinIntoString (" | ").substring (0, 90) + "]";
                }
                else if (it.kind == ParamGuide::Kind::knob)
                {
                    // de gauche à droite pas à pas : toujours en avant, textes tous différents, bouts atteints
                    double w = 0.0; int steps = 0; StringArray l; l.add (g.text (h, 1, it, 0.0));
                    while (w < 1.0 && steps < 1500) { const double x = g.nudge (h, 1, it, w, 1); if (x <= w) { fail (id + " : bloqué à " + String (w)); break; } w = x; ++steps; const auto t = g.text (h, 1, it, w); if (t == l[l.size() - 1] && w < 1.0) fail (id + " : deux pas de même texte " + t); l.add (t); }
                    double b = 1.0; int back = 0;
                    while (b > 0.0 && back < 1500) { const double x = g.nudge (h, 1, it, b, -1); if (x >= b) { fail (id + " : bloqué (retour) à " + String (b)); break; } b = x; ++back; }
                    if (w != 1.0 || b != 0.0) fail (id + " : un bout n'est pas atteint");
                    if (std::abs (steps - back) > 2 + steps / 8) fail (id + " : " + String (steps) + " pas à l'aller, " + String (back) + " au retour");
                    // à la souris : toute position donne une valeur ronde
                    String bad;
                    for (int k = 0; k <= 400; ++k) { const double s = g.snap (h, 1, it, k / 400.0); if (! l.contains (g.text (h, 1, it, s))) bad = g.text (h, 1, it, s); }
                    if (bad.isNotEmpty() && it.sc.numeric) extra << " (souris : " << bad << ")";
                    StringArray s; for (int k : { 1, 2, l.size() / 2, l.size() / 2 + 1, l.size() - 2 }) s.add (l[jlimit (0, l.size() - 1, k)]);
                    extra << String (steps) << " pas " << it.left << " > " << s.joinIntoString (", ") << " > " << it.right << (it.sc.zero >= 0 ? " zero " + String (it.sc.zero, 2) : String()) << (it.sc.numeric ? "" : " (simple)");
                }
                else extra = "push";
                if (verbose) std::printf ("%s%-28s = %-14s %s\n      %s\n", pass ? "M " : "  ", it.name.toRawUTF8(), g.text (h, 1, it, v).toRawUTF8(), extra.toRawUTF8(), it.hint.toRawUTF8());
                if (it.name.length() > 34) fail (id + " : nom trop long");
                if (it.hint.length() > 74) fail (id + " : explication trop longue (" + String (it.hint.length()) + ") " + it.hint);
            }
    }
    std::printf ("%d reglages controles, %d retires, %d sans explication, %d erreurs\n", controls, hidden, noHint, failures);
    return failures;
}
