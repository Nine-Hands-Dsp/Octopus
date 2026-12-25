#pragma once
#include <set>
#include <map>
#include <functional>
#include "ChainHost.h"

namespace Steinberg { class FUnknown; }

// Pont vers REAPER : REAPER donne aux plugins VST3 une interface spéciale (IReaperHostApplication, SDK officiel de
// REAPER, reaper_vst3_interfaces.h) qui donne la piste qui héberge le plugin et toute l'API de REAPER (les fonctions
// des scripts ReaScript). Toutes les méthodes s'appellent sur le thread de messages.
class ReaperBridge : public ChainHost
{
public:
    // token : valeur actuelle du paramètre interne "instance" de CETTE instance d'Octopus (sert à se reconnaître
    // dans la chaîne, même s'il y a plusieurs Octopus sur la piste)
    explicit ReaperBridge (std::function<double()> token);
    ~ReaperBridge() override;

    // appelé par l'enveloppe VST3 de JUCE (VST3ClientExtensions::setIHostApplication)
    void attach (Steinberg::FUnknown* hostApplication);
    bool isReaper() const noexcept { return reaper != nullptr; }
    juce::String reaperVersion();

    bool ready() override;
    juce::String statusText() override { return status; }
    juce::String trackName() override;
    bool isInputChain() override { return chainFlag != 0; }
    bool tokenClash() override { return clash; }
    int recState() override;
    juce::File routingFolder() override;
    void ensureChannels (int n) override;
    int count() override;
    FxInfo info (int index) override;
    void setEnabled (int index, bool on) override;
    void setOffline (int index, bool off) override;
    void setParallel (int index, int mode) override;
    int  add (const juce::String& fxName, int insertAt) override;
    bool remove (int index) override;
    void move (int from, int to) override;
    void showWindow (int index, bool show) override;
    void focusWindow (int index) override;
    void beginUndo() override;
    void endUndo (const juce::String& what) override;
    void muteUndo (bool m) override;
    void markDirty() override;
    int numParams (int index) override;
    juce::String paramName (int index, int p) override;
    juce::String paramText (int index, int p) override;
    double getParam (int index, int p) override;
    void setParam (int index, int p, double v) override;
    int paramSteps (int index, int p) override;
    juce::String paramTextAt (int index, int p, double v) override;
    juce::String paramIdent (int index, int p) override;
    bool getParamReal (int index, int p, double& v) override;
    bool setParamReal (int index, int p, double v) override;
    bool capture (juce::StringArray& entries, int& selfPos, juce::String& error) override;
    bool insertEntries (const juce::Array<EntryInsert>& items, juce::String& error) override;
    PluginPresets presets (int index, bool probe) override;
    juce::String presetName (int index) override;
    bool loadPreset (int index, int presetIndex, const juce::String& name) override;
    bool stepPreset (int index, int dir) override;
    juce::String fxChunk (int index) override;
    bool getFxState (int index, juce::String& key, juce::String& data) override;
    bool setFxState (int index, const juce::String& key, const juce::String& data) override;
    juce::Array<InstalledFx> installed() override;
    void dropLegacyCache() override;
    void tidyWindowTitles() override;
    bool slotsAvailable() override;
    bool slotBuild (int slot, const juce::String& label, const juce::StringArray& entries, int selfPos, juce::String& error) override;
    bool slotActivate (int slot) override;
    void slotProcessing (int slot, bool on) override;
    void slotsDrop() override;
    int  slotsPresent() override;
    int  slotActive() const override { return slotWanted; }
    bool slotSwap (int a, int b) override;
    void slotSyncMix() override;
    bool setLevel (int slot, double dB) override;
    void dropHomeLevel() override;
    bool meter (int session) override;
    bool loudness (double& lufs, double& seconds) override;
    bool lastTouched (int& index, int& param) override;
    double tempo() override;
    bool setTempo (double bpm, bool undoPoint) override;
    bool recording() override;
    juce::StringArray midiInputs() override;
    juce::String midiTrack (const juce::String& device) override;
    void cleanOrphans() override;
    void midiNames (const std::map<int, juce::String>& names, int force = -1) override;
    void midiEditorSync() override;
    juce::String installMidiButton (const MidiButton& b) override;

private:
    struct Api;                               // pointeurs vers les fonctions de l'API de REAPER
    std::unique_ptr<Api> api;
    void* reaper = nullptr;                   // IReaperHostApplication* (référence tenue)
    std::function<double()> tokenFn;
    void* track = nullptr;                    // MediaTrack*
    void* project = nullptr;                  // ReaProject*
    int chainFlag = 0;                        // 0 = chaîne normale, 0x1000000 = effets d'entrée
    int selfRaw = -1;                         // position d'Octopus dans sa chaîne (-1 = pas trouvé)
    int undoDepth = 0;
    bool undoTouchedTracks = false;           // une piste temporaire a été créée : point d'annulation complet
    bool clash = false;
    juce::String status { "Octopus works inside REAPER only" };

    void resolve();
    bool locateSelf();
    bool looksLikeOctopus (int raw);
    int rawCount (bool rec);
    bool validIndex (int i);
    bool trackChunk (void* tr, juce::String& out);
    int lastChunkSize = 0;
    bool undoMuted = false;
    bool namedBig (int raw, const char* key, juce::String& out);
    int lastStateSize = 0;
    void* cacheTrack();                                 // piste cachée de l'ancienne réserve de plugins (1.18.112)
    juce::String guidOf (void* tr, int raw);
    int findGuid (void* tr, const juce::String& guid);
    // v1.18.118 : presets pré-chargés
    void* home = nullptr;                               // piste d'Octopus (track = piste de l'emplacement actif)
    juce::String selfGuid;                              // identifiant de cet Octopus (noms des pistes cachées)
    int slotWanted = -1;                                // emplacement piloté, -1 = la piste d'Octopus
    void* slotCache[8] {};
    juce::String slotName (int k) const;
    juce::String trackExt (void* tr, const char* key);
    void setTrackExt (void* tr, const char* key, const juce::String& v);
    void setTrackName (void* tr, const juce::String& name);
    int  slotIndexOf (void* tr);                        // emplacement de cet Octopus porté par la piste, -1 sinon
    bool isOwnTrack (void* tr);                         // piste cachée de cet Octopus (emplacement ou MIDI)
    void* insertOwnTrack();
    void deleteOwnTrack (void* tr);
    void* midiCache = nullptr;
    void* midiTrackPtr();
    // v1.19.2 : fenêtre MIDI de REAPER, une seule pour tous les Octopus du projet (thread de l'interface)
    struct MidiView
    {
        juce::String item;                              // objet déjà traité depuis son ouverture
        void* take = nullptr;
        int kind = 0;                                   // 0 fermée, 1 vue CC, 2 vue notes
        juce::SortedSet<int> pedal;                     // CC du pédalier déjà vus
        juce::StringArray normal;                       // lignes du dernier objet ordinaire
        int cmd[3] {};                                  // boutons CC, batterie, piano (section fenêtre MIDI)
        int lit = -1;                                   // état des boutons (3 bits), -1 = à écrire
        double polled = 0.0, cleanAt = 0.0;
        int height = 0;                                 // hauteur utile de la fenêtre, donnée aux boutons
    };
    static MidiView& midiView() { static MidiView v; return v; }
    juce::String itemExt (void* item, const char* key);
    void setItemExt (void* item, const char* key, const juce::String& v);
    void midiButtons (void* item, void* editor);
    int midiEditorHeight (void* editor);
    void cleanMidiDefaults();
    bool midiFolderOnly();
    bool repairMidiFolder (void* tr);
    juce::String ownerOf (void* tr);                    // v1.18.135 : Octopus propriétaire d'une piste cachée
    std::set<juce::String> orphanSeen;
    void* slotTrack (int k);
    int  markerIndex (void* tr);
    int  sendIndex (void* dest);
    // v1.18.145 : beaucoup moins de questions à REAPER au repos. Ce qui a été trouvé est gardé et seulement vérifié ;
    // les parcours complets (toutes les pistes, tous les effets) ne se font qu'après un changement, ou de temps en temps
    static double nowMs() { return juce::Time::getMillisecondCounterHiRes(); }
    struct SelfMemo { void* track = nullptr; int count = -1, raw = -1, flag = 0; juce::String guid; double ms = -1.0e9; } selfMemo;
    std::map<juce::String, juce::String> fxNames;       // nom d'origine d'un effet, par identifiant
    double fxNamesMs = -1.0e9;
    struct ScanMemo { int count = -1; double ms = -1.0e9; } slotScan, midiScan;
    bool scanFresh (const ScanMemo& m, int count) const { return m.count == count && nowMs() - m.ms < 1000.0; }
    double mixSeen[7] {}; int mixSlot = -2; double mixMs = -1.0e9;
    struct FolderMemo { double home = 0, midi = 0, ms = -1.0e9; int count = -1; } folderSeen;
    // v1.19.0 : effet de niveau en fin de chaîne (piste -> position), caché aux autres fonctions
    struct LevelMemo { int count = -1, raw = -1; juce::String guid; double ms = -1.0e9; };
    std::map<void*, LevelMemo> levelMemo;
    double levelWant[8] {};
    int  levelIndex (void* tr, int count = -1);         // toujours la dernière place, -1 si absent
    int  addLevel (void* tr);
    void relocate();                                    // retrouve « soi » (Octopus ou le repère) après un changement de chaîne
    void setSlotOpen (void* tr, bool open);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReaperBridge)
};
