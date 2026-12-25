#pragma once
#include <array>
#include <map>
#include <juce_core/juce_core.h>
#include "ChainChunk.h"

// Accès à la chaîne d'effets de la piste qui héberge Octopus.
// Les indices sont ceux de REAPER (Octopus compris). Toutes les méthodes s'appellent sur le thread de messages
// (jamais depuis le thread audio).
struct FxInfo
{
    juce::String name;        // nom affiché par REAPER (renommage de l'utilisateur compris)
    juce::String original;    // nom d'origine "VST3: Holyverb (NINE HANDS | DSP)"
    juce::String guid;        // identifiant unique et stable de l'instance dans le projet
    bool enabled = true;
    bool offline = false;
    bool open = false;        // fenêtre flottante ouverte
    bool isSelf = false;      // c'est cette instance d'Octopus
    int parallel = 0;         // 1 = traité en parallèle avec l'effet précédent (REAPER 7)

    bool sameAs (const FxInfo& o) const
    {
        return name == o.name && original == o.original && guid == o.guid && enabled == o.enabled
            && offline == o.offline && open == o.open && isSelf == o.isSelf && parallel == o.parallel;
    }
};

struct InstalledFx
{
    juce::String name;        // "VST3: Holyverb (NINE HANDS | DSP)" : c'est ce nom qu'on passe pour l'ajouter
    juce::String ident;
};

struct EntryInsert
{
    juce::String entry;       // effet au format texte de REAPER (ChainChunk)
    int at = 0;               // position finale dans la chaîne (indices REAPER, Octopus compris)
};

// presets d'un plugin (ceux de la liste de presets de REAPER : usine + utilisateur)
struct PluginPresets
{
    juce::StringArray names;      // dans l'ordre de REAPER (index de TrackFX_SetPresetByIndex)
    juce::Array<bool> user;       // preset utilisateur (fichier .ini de REAPER) ou d'usine
    int current = -1;             // preset actif (-1 = réglages modifiés / aucun)
    int count = 0;
    bool byName = false;          // noms sans index fiables : charger par le nom
};

class ChainHost
{
public:
    virtual ~ChainHost() = default;

    // false hors de REAPER ou si la piste n'est pas (encore) connue ; statusText dit pourquoi
    virtual bool ready() = 0;
    virtual juce::String statusText() = 0;
    virtual juce::String trackName() = 0;
    virtual bool isInputChain() = 0;         // Octopus est dans les effets d'entrée (enregistrement) de la piste
    virtual bool tokenClash() { return false; }
    // piste d'Octopus : 0 = non armée, 1 = armée (enregistrement prêt), 2 = armée et REAPER enregistre
    virtual int recState() { return 0; }
    // voies parallèles : dossier où écrire les effets JS de routage (Effects de REAPER), nombre de canaux de la piste
    virtual juce::File routingFolder() { return {}; }
    virtual void ensureChannels (int) {}

    // lecture de la chaîne (celle où se trouve Octopus)
    virtual int count() = 0;
    virtual FxInfo info (int index) = 0;

    // actions
    virtual void setEnabled (int index, bool on) = 0;
    virtual void setOffline (int index, bool off) = 0;
    virtual void setParallel (int index, int mode) = 0;
    virtual int  add (const juce::String& fxName, int insertAt) = 0;   // renvoie le nouvel indice ou -1
    virtual bool remove (int index) = 0;
    virtual void move (int from, int to) = 0;                          // to = indice final voulu
    virtual void showWindow (int index, bool show) = 0;
    virtual void focusWindow (int index) { showWindow (index, true); }   // fenêtre du plugin au premier plan (ouverte si fermée)
    virtual void beginUndo() = 0;
    virtual void endUndo (const juce::String& what) = 0;
    virtual void markDirty() {}                                         // v1.18.102 : le projet a changé (presets)
    virtual void muteUndo (bool) {}                                    // v1.18.100 : rappel de preset sans point d'annulation

    // paramètres d'un effet (panneau à l'écran)
    virtual int numParams (int index) = 0;
    virtual juce::String paramName (int index, int p) = 0;
    virtual juce::String paramText (int index, int p) = 0;
    virtual double getParam (int index, int p) = 0;
    virtual void setParam (int index, int p, double v) = 0;
    virtual int paramSteps (int index, int p) = 0;      // 0 = continu, 2 = interrupteur, n = n positions (modes...)
    // v1.18.141 : texte du paramètre pour une valeur quelconque, sans le régler ; identifiant REAPER (":bypass", ":wet", ":delta"
    // pour les siens, numéro du plugin pour les autres). Vides : non disponibles.
    virtual juce::String paramTextAt (int, int, double) { return {}; }
    virtual juce::String paramIdent (int, int) { return {}; }
    // v1.18.103 : valeur réelle du paramètre (curseurs JS : dB, pan...), sans passer par la valeur normalisée ; false si indisponible
    virtual bool getParamReal (int, int, double&) { return false; }
    virtual bool setParamReal (int, int, double) { return false; }

    // presets : état complet de la chaîne au format texte de REAPER (sans Octopus)
    //   capture : effets dans l'ordre, et position d'Octopus parmi eux (0 = Octopus en premier)
    virtual bool capture (juce::StringArray& entries, int& selfPos, juce::String& error) = 0;
    //   insère des effets complets (réglages compris) aux positions données (triées par position croissante)
    virtual bool insertEntries (const juce::Array<EntryInsert>& items, juce::String& error) = 0;

    // v1.18.120 : la réserve de plugins (1.18.112) est remplacée par les presets pré-chargés ; sa piste cachée, si un
    // projet en a encore une, est supprimée
    virtual void dropLegacyCache() {}
    virtual void tidyWindowTitles() {}                                  // v1.18.127 : fenêtres des effets titrées du seul nom de l'effet

    // v1.18.118 : presets pré-chargés. Chaque preset de la bank est chargé sur sa propre piste cachée (« emplacement »),
    // qui reçoit le son de la piste d'Octopus par un envoi. L'emplacement actif est celui qu'on entend ET celui que
    // pilote Octopus (toutes les autres fonctions de ChainHost agissent alors sur sa chaîne). Un petit effet JS
    // « Nine Hands Slot » y tient la place d'Octopus (isSelf), à la position d'Octopus dans le preset.
    virtual bool slotsAvailable() { return false; }
    virtual bool slotBuild (int /*slot*/, const juce::String& /*label*/, const juce::StringArray& /*entries*/, int /*selfPos*/, juce::String& error) { error = "not available"; return false; }
    virtual bool slotActivate (int /*slot*/) { return false; }              // envoi ouvert vers cet emplacement, les autres fermés
    virtual void slotProcessing (int /*slot*/, bool /*on*/) {}             // effets de l'emplacement calculés ou non (queues finies)
    virtual void slotsDrop() {}                                             // emplacements supprimés, retour à la piste d'Octopus
    virtual int  slotsPresent() { return 0; }                               // emplacements existants (bit k = emplacement k)
    virtual int  slotActive() const { return -1; }
    virtual bool slotSwap (int /*a*/, int /*b*/) { return false; }          // v1.19.0 : deux presets échangent leur place
    virtual void slotSyncMix() {}                                           // v1.18.119 : fader / pan / mute de la piste d'Octopus recopiés

    // v1.19.0 : niveau de sortie d'un preset : petit effet JS en fin de chaîne, jamais compté ni montré par les autres
    // fonctions. slot = emplacement d'un preset pré-chargé, -1 = la chaîne en cours. Créé seulement s'il sert (≠ 0 dB).
    virtual bool setLevel (int /*slot*/, double /*dB*/) { return false; }
    virtual void dropHomeLevel() {}                                         // retiré de la piste d'Octopus (presets pré-chargés)
    virtual bool meter (int /*session*/) { return false; }                  // sonie de la chaîne en cours : numéro nouveau = repart de zéro, 0 = arrêt
    virtual bool loudness (double& /*lufs*/, double& /*seconds*/) { return false; }
    // v1.19.0 : dernier réglage touché à la main dans REAPER, s'il est dans la chaîne en cours
    virtual bool lastTouched (int& /*index*/, int& /*param*/) { return false; }
    // v1.19.0 : tempo de REAPER (tap tempo)
    virtual double tempo() { return 0.0; }
    virtual bool setTempo (double /*bpm*/, bool /*undoPoint*/) { return false; }
    virtual bool recording() { return false; }                              // REAPER enregistre (toutes pistes)

    // v1.18.134 : piste cachée qui reçoit le contrôleur MIDI choisi (pédalier) et l'envoie à la piste d'Octopus.
    // device vide : la piste est supprimée. Renvoie un avertissement à afficher, vide si tout va bien.
    virtual juce::StringArray midiInputs() { return {}; }
    // v1.18.137 : piste enfant de la piste d'Octopus (dossier replié) ; elle enregistre les appuis du pédalier quand la
    // piste d'Octopus est armée, et les rejoue à la relecture
    virtual juce::String midiTrack (const juce::String& /*device*/) { return {}; }
    // v1.18.139 : noms des CC (numéro -> nom) écrits sur la piste MIDI ; force = remplace aussi un nom tapé dans REAPER
    virtual void midiNames (const std::map<int, juce::String>& /*names*/, int /*force*/ = -1) {}
    // v1.18.139 : fenêtre MIDI ouverte sur un objet de la piste MIDI -> seules les lignes CC du pédalier sont affichées
    virtual void midiEditorSync() {}
    // v1.18.139 / v1.19.2 : scripts et boutons Batterie / Piano / CC de la fenêtre MIDI, installés une fois par REAPER ;
    // message à afficher ou vide. scripts : nom du fichier -> texte ; icons : nom -> images 100, 150, 200 %
    struct MidiButton { std::map<juce::String, juce::String> scripts; std::map<juce::String, std::array<juce::MemoryBlock, 3>> icons; };
    virtual juce::String installMidiButton (const MidiButton&) { return {}; }
    virtual void cleanOrphans() {}                                          // v1.18.135 : pistes cachées d'un Octopus disparu

    // presets du plugin : probe = lire aussi les noms (REAPER ne donne que le nombre : chaque preset est chargé
    // un instant puis l'état exact du plugin est rétabli)
    virtual PluginPresets presets (int index, bool probe) = 0;
    virtual juce::String presetName (int index) = 0;
    virtual bool loadPreset (int index, int presetIndex, const juce::String& name) = 0;
    virtual bool stepPreset (int index, int dir) = 0;

    // état complet d'un plugin (presets utilisateur enregistrés par Octopus) : clé "vst_chunk" / "clap_chunk"
    // (état du plugin, base64) ou "params" (valeurs de tous les paramètres)
    virtual bool getFxState (int index, juce::String& key, juce::String& data) = 0;
    virtual bool setFxState (int index, const juce::String& key, const juce::String& data) = 0;

    // état d'un seul effet au format texte de REAPER (ChainChunk)
    virtual juce::String fxChunk (int index) = 0;

    // effets installés (liste de REAPER)
    virtual juce::Array<InstalledFx> installed() = 0;
};

// Chaîne simulée : sert à l'outil de rendu sous Linux et aux tests (aucun REAPER). Elle produit et relit le même
// format texte que REAPER, pour tester la logique des presets.
class DemoChainHost : public ChainHost
{
public:
    DemoChainHost()
    {
        chain.add (make ("VST3: Octopus (Nine Hands DSP)", true, true));
        for (auto* n : { "VST3: CHROMA (Nine Hands DSP)", "VST3: Ngate (Nine Hands DSP)", "VST3: Crycat (Nine Hands DSP)",
                         "VST3: Doorn (Nine Hands DSP)", "VST3: Wharry (Nine Hands DSP)", "VST3: Small Tone (Nine Hands DSP)",
                         "VST3: Ampire (Nine Hands DSP)", "VST3: ReaEQ (Cockos)",
                         "VST3: Echoflex (Nine Hands DSP)", "VST3: Holyverb (Nine Hands DSP)" })
            chain.add (make (n, true, false));
        chain.getReference (1).enabled = false;
        chain.getReference (3).enabled = false;
        chain.getReference (6).enabled = false;
        chain.getReference (10).enabled = false;
    }

    bool ready() override                { return true; }
    juce::String statusText() override   { return "REAPER (demo)"; }
    juce::String trackName() override    { return "Guitare 7 cordes"; }
    bool isInputChain() override         { return false; }
    int count() override                 { return chain.size(); }
    FxInfo info (int i) override         { return juce::isPositiveAndBelow (i, chain.size()) ? chain[i] : FxInfo(); }
    void setEnabled (int i, bool on) override { if (ok (i)) chain.getReference (i).enabled = on; }
    void setOffline (int i, bool off) override { if (ok (i)) chain.getReference (i).offline = off; }
    void setParallel (int i, int m) override  { if (ok (i)) chain.getReference (i).parallel = m; }

    int add (const juce::String& n, int at) override
    {
        at = juce::jlimit (0, chain.size(), at);
        chain.insert (at, make (n, true, false));
        return at;
    }
    bool remove (int i) override
    {
        if (! ok (i) || chain[i].isSelf) return false;
        chain.remove (i);
        return true;
    }
    void move (int from, int to) override
    {
        if (! ok (from)) return;
        chain.move (from, juce::jlimit (0, chain.size() - 1, to));
    }
    void showWindow (int i, bool show) override { if (ok (i)) chain.getReference (i).open = show; }
    void beginUndo() override {}
    void endUndo (const juce::String&) override {}

    // v1.19.0 (simulation) : niveau, sonie, tempo, dernier réglage touché
    std::map<int, double> levels; int meterOn = 0; double meterMs = 0.0, bpm = 120.0; bool rec = false; int touchIdx = -1, touchParam = -1;
    std::function<double()> demoLoudness;
    bool setLevel (int slot, double dB) override { levels[slot] = dB; return true; }
    bool meter (int ses) override { meterOn = ses; meterMs = juce::Time::getMillisecondCounterHiRes(); return true; }
    bool loudness (double& l, double& s) override { if (meterOn == 0) return false; s = (juce::Time::getMillisecondCounterHiRes() - meterMs) * 0.02; l = demoLoudness ? demoLoudness() : -20.0; return true; }
    bool lastTouched (int& i, int& p) override { i = touchIdx; p = touchParam; return touchIdx >= 0; }
    double tempo() override { return bpm; }
    bool setTempo (double b, bool) override { bpm = b; return true; }
    bool recording() override { return rec; }

    int channels = 2;
    void ensureChannels (int n) override { channels = juce::jmax (channels, n); }
    bool isChroma (int i) const { return ok (i) && chain[i].original.containsIgnoreCase ("CHROMA"); }
    static constexpr int kDemoParams = 16;
    int numParams (int i) override { return ok (i) ? (isChroma (i) ? 3 : kDemoParams) : 0; }
    juce::String paramName (int i, int p) override
    {
        if (isChroma (i)) { static const char* c[] = { "Mute", "Mode", "Reference A4" }; return c[juce::jlimit (0, 2, p)]; }
        static const char* n[kDemoParams] = { "Level", "Tone", "Gain", "Mix", "Time", "Feedback", "Mode", "Tempo Sync", "Rate", "Footswitch (On)",
                                              "MIDI Channel", "MIDI Pedal Invert", "MIDI CC 0|0", "Bypass", "Wet", "Delta" };
        return n[juce::jlimit (0, kDemoParams - 1, p)];
    }
    int paramSteps (int i, int p) override
    {
        if (isChroma (i)) return p == 0 ? 2 : (p == 1 ? 3 : 21);
        return p == 6 ? 4 : (p == 7 || p == 9 || p == 11 || p == 13 ? 2 : (p == 10 ? 17 : 0));
    }
    juce::String paramText (int i, int p) override { return paramTextAt (i, p, getParam (i, p)); }
    juce::String paramIdent (int i, int p) override
    {
        if (isChroma (i)) return juce::String (p) + ":0";
        return juce::String (p) + (p == 13 ? ":bypass" : (p == 14 ? ":wet" : (p == 15 ? ":delta" : ":" + juce::String (1000 + p))));
    }
    juce::String paramTextAt (int i, int p, double v) override
    {
        const int st = paramSteps (i, p);
        if (st >= 2)
        {
            const int k = juce::roundToInt (v * (st - 1));
            if (! isChroma (i) && p == 6) { static const char* m[4] = { "Digital", "Analog", "Tape", "Reverse" }; return m[k]; }
            if (st == 2) return k ? "On" : "Off";
            return p == 10 ? (k == 0 ? juce::String ("Omni") : juce::String (k)) : juce::String (k + 1);
        }
        return juce::String (juce::roundToInt (v * 100.0)) + " %";
    }
    double getParam (int i, int p) override
    {
        auto k = chain[i].guid + "/" + juce::String (p);
        double v = values.contains (k) ? (double) values[k] : (p == 9 ? 1.0 : 0.25 + 0.06 * (double) ((p * 7 + i * 3) % 10));
        const int st = chain[i].original.contains ("nh_") ? 0 : paramSteps (i, p);     // effets JS de routage : valeurs continues
        if (st >= 2) v = std::round (v * (st - 1)) / (st - 1);
        return v;
    }
    void setParam (int i, int p, double v) override { values.set (chain[i].guid + "/" + juce::String (p), v); }

    bool capture (juce::StringArray& entries, int& selfPos, juce::String&) override
    {
        entries.clear(); selfPos = 0;
        for (auto& f : chain)
        {
            if (f.isSelf) { selfPos = entries.size(); continue; }
            juce::String e;
            e << "BYPASS " << (f.enabled ? 0 : 1) << " " << (f.offline ? 1 : 0) << " 0\n"
              << "<VST \"" << f.original << "\" demo.vst3 0 \"\" 0<00> \"\"\n"
              << juce::Base64::toBase64 (f.original + "|" + settingsOf (f.guid)) << "\n>\n"
              << "FLOATPOS 0 0 0 0\nFXID " << f.guid << "\nWAK 0 0\n";
            entries.add (e);
        }
        return true;
    }

    bool insertEntries (const juce::Array<EntryInsert>& items, juce::String&) override
    {
        for (auto& it : items)
        {
            auto f = make (ChainChunk::displayName (it.entry), ! ChainChunk::bypassed (it.entry), false);
            f.offline = ChainChunk::offline (it.entry);
            chain.insert (juce::jlimit (0, chain.size(), it.at), f);
        }
        return true;
    }

    PluginPresets presets (int i, bool probe) override
    {
        PluginPresets p;
        if (! ok (i) || isChroma (i)) return p;
        static const char* f[] = { "Default", "Clean Ambient", "Crunch", "Lead Boost", "Doom", "Wide Stereo", "Vintage", "Subtle" };
        p.count = 10; p.current = presetIdx.contains (chain[i].guid) ? (int) presetIdx[chain[i].guid] : 0;
        if (probe)
        {
            for (auto* n : f) { p.names.add (n); p.user.add (false); }
            p.names.add ("My live sound"); p.user.add (true);
            p.names.add ("Studio 2026"); p.user.add (true);
        }
        return p;
    }
    juce::String presetName (int i) override
    {
        const auto p = presets (i, true);
        return juce::isPositiveAndBelow (p.current, p.names.size()) ? p.names[p.current] : juce::String();
    }
    bool loadPreset (int i, int idx, const juce::String&) override
    {
        if (! ok (i)) return false;
        presetIdx.set (chain[i].guid, idx);
        for (int k = 0; k < 6; ++k) values.set (chain[i].guid + "/" + juce::String (k), std::fmod (0.17 * (idx + 1) + 0.09 * k, 1.0));
        return true;
    }
    bool stepPreset (int i, int dir) override
    {
        if (! ok (i)) return false;
        const auto p = presets (i, false);
        return loadPreset (i, (p.current + dir + p.count) % p.count, {});
    }
    bool getFxState (int i, juce::String& key, juce::String& data) override
    {
        if (! ok (i)) return false;
        juce::StringArray v;
        for (int p = 0; p < numParams (i); ++p) v.add (juce::String (getParam (i, p), 6));
        key = "params"; data = v.joinIntoString (",");
        return true;
    }
    bool setFxState (int i, const juce::String& key, const juce::String& data) override
    {
        if (! ok (i) || key != "params") return false;
        auto v = juce::StringArray::fromTokens (data, ",", "");
        for (int p = 0; p < juce::jmin (v.size(), numParams (i)); ++p) setParam (i, p, v[p].getDoubleValue());
        return true;
    }
    juce::String fxChunk (int i) override
    {
        if (! ok (i)) return {};
        juce::String xml = "<?xml version=\"1.0\"?><TunaState tuningKey=\"factory|GUITARE 7 CORDES|Sol standard (7)\" "
                           "tuningNotes=\"G1 D2 G2 C3 F3 A3 D4\" tuningName=\"G standard (7)\"><PARAM id=\"mode\" value=\"0.0\"/></TunaState>";
        return "BYPASS 0 0 0\n<VST \"" + chain[i].original + "\" demo.vst3 0 \"\" 0<00> \"\"\n"
               + juce::Base64::toBase64 ("VC2!" + xml) + "\n>\nFLOATPOS 0 0 0 0\nWAK 0 0\n";
    }

    juce::Array<InstalledFx> installed() override
    {
        juce::Array<InstalledFx> a;
        for (auto* n : { "VST3: Holyverb (NINE HANDS | DSP)", "VST3: Echoflex (NINE HANDS | DSP)", "VST3: Eight Echo (NINE HANDS | DSP)",
                         "VST3: Doorn (NINE HANDS | DSP)", "VST3: Peachy (NINE HANDS | DSP)", "VST3: Wharry (NINE HANDS | DSP)",
                         "VST3: Fog Z (NINE HANDS | DSP)", "VST3: Ring Think (NINE HANDS | DSP)", "VST3: Textural (NINE HANDS | DSP)",
                         "VST3: Pipeline (NINE HANDS | DSP)", "VST3: Small Tone (NINE HANDS | DSP)", "VST3: CHROMA (NINE HANDS | DSP)",
                         "VST3: Crycat (NINE HANDS | DSP)", "VST3: Ngate (NINE HANDS | DSP)", "VST3: Fantomine (NINE HANDS | DSP)", "VST3: Synthetika (NINE HANDS | DSP)", "VST3: Omi (NINE HANDS | DSP)", "VST3: Coilmines (NINE HANDS | DSP)", "VSTi: FM-9 (NINE HANDS | DSP)", "VST3: Anode (NINE HANDS | DSP)",
                         "VST3: Ampire (NINE HANDS | DSP)", "VST3: Impulse (NINE HANDS | DSP)", "VST3: ReaEQ (Cockos)", "VST3: ReaComp (Cockos)",
                         "VST3: ReaDelay (Cockos)", "VST3: ReaVerbate (Cockos)", "VST3: ReaGate (Cockos)",
                         "VST: ReaPitch (Cockos)", "JS: 3-Band EQ", "JS: Chorus", "JS: Volume Adjustment",
                         "CLAP: Surge XT Effects (Surge Synth Team)" })
            a.add ({ n, n });
        return a;
    }

protected:
    juce::Array<FxInfo> chain;
    juce::NamedValueSet values, presetIdx;
    int nextId = 1;

    bool ok (int i) const { return juce::isPositiveAndBelow (i, chain.size()); }
    juce::String settingsOf (const juce::String& guid)
    {
        juce::String s;
        for (int p = 0; p < kDemoParams; ++p) { auto k = guid + "/" + juce::String (p); if (values.contains (k)) s << p << "=" << values[k].toString() << ";"; }
        return s;
    }

    FxInfo make (const juce::String& n, bool on, bool self)
    {
        FxInfo f;
        f.name = n; f.original = n; f.enabled = on; f.isSelf = self;
        f.guid = "{DEMO-" + juce::String (nextId++) + "}";
        return f;
    }
};
