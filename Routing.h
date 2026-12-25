#pragma once
#include <juce_core/juce_core.h>
#include "ChainHost.h"

// Voies parallèles (split / merge) : quatre petits effets JS de NINE HANDS | DSP, écrits par Octopus dans le dossier
// Effects de REAPER (Effects/NINE HANDS/Routing), placés dans la chaîne autour des blocs :
//     Split  [voie A ...]  Path B  [voie B ...]  (Path C  [voie C ...])  Merge
// Tous les plugins restent sur les canaux 1/2 (aucun routage de broches) : Split copie l'entrée sur 3/4, 5/6 (voies B, C)
// et 7/8 (signal sec, pour couper le groupe) ; Path B échange 1/2 et 3/4 (la voie A est rangée, la voie B arrive sur 1/2),
// Path C échange 1/2 et 5/6 ; Merge mélange les voies (niveau, pan, phase, mute) sur 1/2 et vide les autres canaux.
// La piste passe à 8 canaux. Les voies sont donc simplement les tronçons de la chaîne entre ces repères : déplacer un bloc
// d'une voie à l'autre, c'est le déplacer dans la chaîne, et les presets d'Octopus les gardent sans rien de plus.
namespace Routing
{
    enum Role { none = 0, split, pathB, pathC, merge };
    constexpr int kMaxLanes = 3, kChannels = 8;

    inline const char* fileName (int r)
    {
        switch (r) { case split: return "nh_split.jsfx"; case pathB: return "nh_path_b.jsfx"; case pathC: return "nh_path_c.jsfx"; case merge: return "nh_merge.jsfx"; default: return ""; }
    }
    inline juce::String addName (int r) { return juce::String ("JS:NINE HANDS/Routing/") + fileName (r); }

    inline int roleOf (const FxInfo& f)
    {
        const auto s = (f.original + "|" + f.name).toLowerCase();
        if (s.contains ("nh_split") || s.contains ("nine hands split")) return split;
        if (s.contains ("nh_path_b") || s.contains ("nine hands path b")) return pathB;
        if (s.contains ("nh_path_c") || s.contains ("nine hands path c")) return pathC;
        if (s.contains ("nh_merge") || s.contains ("nine hands merge")) return merge;
        return none;
    }
    inline int markerRole (int lane) { return lane == 1 ? pathB : pathC; }

    // paramètres de Merge (curseurs du JS, dans l'ordre)
    enum MixParam { mixLevel = 0, mixPan, mixPhase, mixMute, mixPresent, kMixPerLane };
    constexpr int pPaths = 0, pGroupOn = 1, pLane0 = 2;
    inline int laneParam (int lane, int what) { return pLane0 + lane * kMixPerLane + what; }
    // valeurs réelles <-> valeurs normalisées de REAPER (0..1 sur l'étendue du curseur)
    inline double toNorm (int what, double v)
    {
        switch (what)
        {
            case mixLevel: return juce::jlimit (0.0, 1.0, (v + 60.0) / 72.0);       // -60 .. +12 dB
            case mixPan:   return juce::jlimit (0.0, 1.0, (v + 100.0) / 200.0);     // -100 (L) .. +100 (R)
            default:       return v >= 0.5 ? 1.0 : 0.0;
        }
    }
    inline double fromNorm (int what, double n)
    {
        switch (what)
        {
            case mixLevel: return std::round ((n * 72.0 - 60.0) * 10.0) / 10.0;
            case mixPan:   return std::round (n * 200.0 - 100.0);
            default:       return n >= 0.5 ? 1.0 : 0.0;
        }
    }
    inline double pathsNorm (int lanes) { return lanes >= 3 ? 1.0 : 0.0; }        // curseur 2..3

    inline juce::String source (int r)
    {
        juce::String pins;
        for (int c = 1; c <= kChannels; ++c) pins << "in_pin:" << c << "\n";
        for (int c = 1; c <= kChannels; ++c) pins << "out_pin:" << c << "\n";
        switch (r)
        {
            case split:
                return "desc:Nine Hands Split\n// Octopus (NINE HANDS | DSP) : début de voies parallèles. Copie l'entrée pour les voies B, C et le signal sec.\n"
                       "//tags: utility routing\n" + pins + "options:no_meter\n@sample\n"
                       "spl2 = spl4 = spl6 = spl0;\nspl3 = spl5 = spl7 = spl1;\n";
            case pathB:
                return "desc:Nine Hands Path B\n// Octopus (NINE HANDS | DSP) : fin de la voie A, début de la voie B.\n"
                       "//tags: utility routing\n" + pins + "options:no_meter\n@sample\n"
                       "t = spl0; spl0 = spl2; spl2 = t;\nt = spl1; spl1 = spl3; spl3 = t;\n";
            case pathC:
                return "desc:Nine Hands Path C\n// Octopus (NINE HANDS | DSP) : fin de la voie B, début de la voie C.\n"
                       "//tags: utility routing\n" + pins + "options:no_meter\n@sample\n"
                       "t = spl0; spl0 = spl4; spl4 = t;\nt = spl1; spl1 = spl5; spl5 = t;\n";
            case merge:
            {
                juce::String s = "desc:Nine Hands Merge\n// Octopus (NINE HANDS | DSP) : mélange des voies parallèles.\n//tags: utility routing\n"
                                 "slider1:2<2,3,1>Paths\nslider2:1<0,1,1{Off (dry),On}>Group\n";
                int n = 3;
                for (auto L : { "A", "B", "C" })
                {
                    s << "slider" << n++ << ":0<-60,12,0.1>" << L << " level (dB)\n";
                    s << "slider" << n++ << ":0<-100,100,1>" << L << " pan\n";
                    s << "slider" << n++ << ":0<0,1,1{Normal,Inverted}>" << L << " phase\n";
                    s << "slider" << n++ << ":0<0,1,1{Off,On}>" << L << " mute\n";
                    s << "slider" << n++ << ":1<0,1,1{No,Yes}>" << L << " present\n";
                }
                s << pins << "options:no_meter\n"
                     "@init\nga = gb = gc = 0; gg = 1;\n"
                     "function lv (db, ph, mu, pr) ( (mu || ! pr) ? 0 : (db <= -59.9 ? 0 : 10 ^ (db / 20)) * (ph ? -1 : 1) );\n"
                     "@slider\n"
                     "ta = lv (slider3, slider5, slider6, slider7);   pla = min (1, 1 - slider4 / 100);  pra = min (1, 1 + slider4 / 100);\n"
                     "tb = lv (slider8, slider10, slider11, slider12); plb = min (1, 1 - slider9 / 100);  prb = min (1, 1 + slider9 / 100);\n"
                     "tc = slider1 >= 2.5 ? lv (slider13, slider15, slider16, slider17) : 0; plc = min (1, 1 - slider14 / 100); prc = min (1, 1 + slider14 / 100);\n"
                     "tg = slider2 >= 0.5 ? 1 : 0;\n"
                     "k = 1 - exp (-1 / (0.01 * srate));\n"
                     "@sample\n"
                     "ga += (ta - ga) * k; gb += (tb - gb) * k; gc += (tc - gc) * k; gg += (tg - gg) * k;\n"
                     "slider1 >= 2.5 ? ( bl = spl4; br = spl5; cl = spl0; cr = spl1; ) : ( bl = spl0; br = spl1; cl = cr = 0; );\n"
                     "wl = ga * pla * spl2 + gb * plb * bl + gc * plc * cl;\n"
                     "wr = ga * pra * spl3 + gb * prb * br + gc * prc * cr;\n"
                     "spl0 = wl * gg + spl6 * (1 - gg);\nspl1 = wr * gg + spl7 * (1 - gg);\n"
                     "spl2 = spl3 = spl4 = spl5 = spl6 = spl7 = 0;\n";
                return s;
            }
            default: return {};
        }
    }

    // v1.18.118 : repère d'un preset pré-chargé (piste cachée) : tient la place d'Octopus dans la chaîne et ouvre / ferme
    // le son en douceur (rampe de ~4 ms : aucun clic au changement de preset, les queues de l'ancien preset continuent)
    inline const char* slotFile() { return "nh_slot.jsfx"; }
    inline juce::String slotSource()
    {
        juce::String pins;
        for (int c = 1; c <= kChannels; ++c) pins << "in_pin:" << c << "\n";
        for (int c = 1; c <= kChannels; ++c) pins << "out_pin:" << c << "\n";
        return "desc:Nine Hands Slot\n// Octopus (NINE HANDS | DSP) : place d'Octopus dans un preset pré-chargé, ouvre / ferme le son en douceur.\n"
               "//tags: utility routing\nslider1:0<0,1,1{Closed,Open}>Open\n" + pins + "options:no_meter\n"
               "@init\ng = slider1; k = 1 - exp (-1 / (0.004 * srate));\n"
               "@slider\nk = 1 - exp (-1 / (0.004 * srate));\n"
               "@sample\ng += (slider1 - g) * k;\nspl0 *= g; spl1 *= g;\n";
    }
    // entrée de chaîne (format de REAPER) du repère, fermé
    inline juce::String slotEntry()
    {
        juce::String v ("0");
        for (int i = 1; i < 64; ++i) v << " -";
        return "BYPASS 0 0 0\n<JS \"NINE HANDS/Routing/" + juce::String (slotFile()) + "\" \"\"\n" + v + "\n>\nFLOATPOS 0 0 0 0\nWAK 0 0\n";
    }
    inline bool isSlotMarker (const juce::String& name) { const auto n = name.toLowerCase(); return n.contains ("nine hands slot") || n.contains ("nh_slot"); }

    // v1.19.0 : niveau de sortie d'un preset, dernier effet de la chaîne (jamais affiché par Octopus). Il mesure aussi la
    // sonie (ITU-R BS.1770 : filtre K, blocs de 400 ms, seuils -70 LUFS et -10 LU) pour égaliser les presets : la mesure
    // se fait avant le niveau, elle ne dépend donc pas du réglage en cours.
    inline const char* levelFile() { return "nh_level.jsfx"; }
    enum LevelParam { lvGain = 0, lvSession, lvLoudness, lvSeconds };
    inline bool isLevel (const juce::String& name) { const auto n = name.toLowerCase(); return n.contains ("nine hands level") || n.contains ("nh_level"); }
    inline juce::String levelSource()
    {
        juce::String pins;
        for (int c = 1; c <= kChannels; ++c) pins << "in_pin:" << c << "\n";
        for (int c = 1; c <= kChannels; ++c) pins << "out_pin:" << c << "\n";
        return "desc:Nine Hands Level\n// Octopus (NINE HANDS | DSP) : niveau de sortie d'un preset, et mesure de sa sonie.\n"
               "//tags: utility gain\n"
               "slider1:0<-24,24,0.1>Level (dB)\n"
               "slider2:0<0,100000,1>Measure (0 = off, new number = restart)\n"
               "slider3:-120<-120,20,0.01>Loudness (LUFS)\n"
               "slider4:0<0,600,0.01>Measured (s)\n" + pins + "options:no_meter\n"
               "@init\n"
               "g = 10 ^ (slider1 / 20); tg = g; ses = 0; nb = 0; tot = 0; cnt = 0;\n"
               "function coef() local(K, V, W, a)\n(\n"
               "  K = tan ($pi * 1681.974450955533 / srate); V = 10 ^ (3.999843853973347 / 20); W = V ^ 0.4996667741545416;\n"
               "  a = 1 + K / 0.7071752369554196 + K * K;\n"
               "  b0 = (V + W * K / 0.7071752369554196 + K * K) / a; b1 = 2 * (K * K - V) / a; b2 = (V - W * K / 0.7071752369554196 + K * K) / a;\n"
               "  a1 = 2 * (K * K - 1) / a; a2 = (1 - K / 0.7071752369554196 + K * K) / a;\n"
               "  K = tan ($pi * 38.13547087602444 / srate); a = 1 + K / 0.5003270373238773 + K * K;\n"
               "  c1 = 2 * (K * K - 1) / a; c2 = (1 - K / 0.5003270373238773 + K * K) / a;\n);\n"
               "function kf (x) instance(x1, x2, y1, y2, z1, z2) local(y, z)\n(\n"
               "  y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = x;\n"
               "  z = y - 2 * y1 + y2 - c1 * z1 - c2 * z2; y2 = y1; y1 = y; z2 = z1; z1 = z; z;\n);\n"
               "function clearf() instance(x1, x2, y1, y2, z1, z2) ( x1 = x2 = y1 = y2 = z1 = z2 = 0; );\n"
               "coef();\n"
               "@slider\n"
               "tg = 10 ^ (slider1 / 20); k = 1 - exp (-1 / (0.010 * srate));\n"
               "slider2 != ses ? ( ses = slider2; nb = 0; tot = 0; cnt = 0; acc = 0; L.clearf(); R.clearf(); slider3 = -120; slider4 = 0; );\n"
               "@block\n"
               "k = 1 - exp (-1 / (0.010 * srate)); hop = floor (srate * 0.1);\n"
               "ses > 0 && fresh ? (\n"
               "  fresh = 0; i = 3; s = 0; n = 0;\n"
               "  while (i < nb) ( e = (0[i] + 0[i - 1] + 0[i - 2] + 0[i - 3]) * 0.25; e > 0.00000011724653 ? ( s += e; n += 1; ); i += 1; );\n"
               "  n > 0 ? (\n"
               "    th = s / n * 0.1; i = 3; s = 0; n = 0;\n"
               "    while (i < nb) ( e = (0[i] + 0[i - 1] + 0[i - 2] + 0[i - 3]) * 0.25; e > 0.00000011724653 && e > th ? ( s += e; n += 1; ); i += 1; );\n"
               "  );\n"
               "  slider3 = n > 0 ? -0.691 + 10 * log10 (s / n) : -120; slider4 = tot / srate;\n"
               "  sliderchange (slider3); sliderchange (slider4);\n);\n"
               "@sample\n"
               "ses > 0 && nb < 6000 ? (\n"
               "  p = L.kf (spl0); q = R.kf (spl1); acc += p * p + q * q; cnt += 1; tot += 1;\n"
               "  cnt >= hop ? ( 0[nb] = acc / cnt; nb += 1; acc = 0; cnt = 0; fresh = 1; );\n);\n"
               "g += (tg - g) * k; spl0 *= g; spl1 *= g;\n";
    }
    inline juce::String levelEntry (double dB)
    {
        juce::String v = juce::String (dB, 2) + " 0 -120 0";
        for (int i = 4; i < 64; ++i) v << " -";
        return "BYPASS 0 0 0\n<JS \"NINE HANDS/Routing/" + juce::String (levelFile()) + "\" \"\"\n" + v + "\n>\nFLOATPOS 0 0 0 0\nWAK 0 0\n";
    }

    // écrit (ou met à jour) les effets JS dans le dossier donné ; false si impossible
    inline bool install (const juce::File& folder)
    {
        if (folder == juce::File()) return false;
        if (! folder.isDirectory() && ! folder.createDirectory()) return false;
        bool ok = true;
        for (int r = split; r <= merge + 2; ++r)
        {
            const auto f = folder.getChildFile (r <= merge ? juce::String (fileName (r)) : juce::String (r == merge + 1 ? slotFile() : levelFile()));
            const auto src = r <= merge ? source (r) : (r == merge + 1 ? slotSource() : levelSource());
            if (! f.existsAsFile() || f.loadFileAsString() != src) ok = f.replaceWithText (src, false, false, "\n") && ok;
        }
        return ok;
    }
}
