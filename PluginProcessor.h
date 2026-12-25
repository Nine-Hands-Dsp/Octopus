#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "OctopusEngine.h"
#include "TunerEngine.h"
#include "Tunings.h"
#include "TuningLibrary.h"
#include "PitchShifter.h"
#include "SemitonesPresets.h"

// accordeur : réglages de CHROMA lus dans REAPER (paramètres + état du plugin)
struct ChromaState
{
    bool on = false;              // l'accordeur est affiché (bloc CHROMA allumé, ou accordeur intégré)
    bool internal = false;        // accordeur intégré d'Octopus (B+C), sans bloc CHROMA
    int index = -1;               // indice REAPER du bloc CHROMA (-1 : accordeur intégré)
    int mode = 0;                 // 0 MONO, 1 POLY, 2 STROBE
    int ref = 440;                // La de référence
    bool muted = false;
    juce::String tuningName, tuningKey;
    std::vector<int> notes;       // accordage choisi dans CHROMA (grave -> aigu)
    int muteParam = -1, modeParam = -1, refParam = -1;
};

class ReaperBridge;

// OCTOPUS (NINE HANDS | DSP) : contrôleur de la chaîne d'effets de la piste REAPER qui l'héberge.
// Le son traverse Octopus sans modification (sauf la transposition de Semitones, en entrée) ; tout le travail se fait sur le thread de messages (timer à 30 Hz),
// via l'API de REAPER, même fenêtre fermée.
class OctopusProcessor : public juce::AudioProcessor,
                         public juce::VST3ClientExtensions,
                         private juce::Timer,
                         private juce::AsyncUpdater
{
public:
    explicit OctopusProcessor (bool demoChain = false);
    ~OctopusProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Octopus"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }      // le MIDI continue vers les effets suivants
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // VST3 : REAPER se fait reconnaître ici (IReaperHostApplication)
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return this; }
    void setIHostApplication (Steinberg::FUnknown*) override;

    OctopusEngine& getEngine() noexcept { return *engine; }
    const ChromaState& chroma() const noexcept { return chromaState; }
    tuna::Snapshot tunerSnapshot() const { return tuner.getSnapshot(); }
    void chromaSetMute (bool mute);
    void chromaNextMode();
    void chromaExit();
    void refreshChroma (bool readTuning);     // relit les réglages de CHROMA (thread de messages)
    // presets d'accordage : bibliothèque de CHROMA (usine + accordages perso + favoris, fichier commun à CHROMA)
    TuningLibrary& tuningLibrary() noexcept { return library; }
    void chromaSelectTuning (int libraryIndex);
    void toggleInternalTuner();
    void chromaSetReference (int hz);     // -1 : revenir à l'accordage de CHROMA
    bool tuningOverridden() const { return overrideKey.isNotEmpty(); }
    // mini CHROMA de l'en-tête : l'accordeur écoute tant qu'une fenêtre d'Octopus est ouverte
    bool backupBanks (const juce::String& why);      // copie datée des presets dans Backups
    void setMiniTuner (bool on) { miniTunerUsers += on ? 1 : -1; }
    // Semitones : transposition en entrée (globale, rappelée par les presets qui en gardent une)
    int  semitonesPreset() const noexcept { return semiIdx.load(); }
    void setSemitonesPreset (int i);
   #if OCTOPUS_DEMO_ONLY
    static inline std::function<std::unique_ptr<ChainHost>()> testHost;      // outil de rendu : autre chaîne simulée
   #endif
    juce::AudioProcessorValueTreeState apvts;
    std::atomic<int> uiWidth { 0 };         // v1.18.95 : largeur libre (coin bas droit tiré), 0 = taille du menu
    std::shared_ptr<void> sharedUi;         // v1.18.145 : images et polices des fenêtres, gardées fenêtre fermée
    std::atomic<int> uiScaleIdx { -1 };     // -1 = taille par défaut (réglage commun) ; 0..3 = 50 / 60 / 75 / 100 %

    static constexpr const char* kTokenId = "octoid";
    static const char* const kTargetIds[OctopusEngine::numTargets];

private:
    std::unique_ptr<ChainHost> host;
    bool midiButtonDone = false;            // v1.18.139
    int midiButtonTick = 0;
    ReaperBridge* bridge = nullptr;         // = host quand on tourne pour de vrai
    std::unique_ptr<OctopusEngine> engine;
    std::atomic<float>* tokenParam = nullptr;
    std::atomic<float>* targetParam[OctopusEngine::numTargets] {};

    // MIDI reçu par le thread audio -> file sans verrou -> thread de messages (jamais d'appel à l'hôte en audio)
    struct MidiEv { juce::uint8 type, channel, number, value; double atMs; };     // type 0 = CC, 1 = Program Change ; atMs = heure d'arrivée
    juce::AbstractFifo midiFifo { 512 };
    // v1.18.110 : MIDI destiné à Octopus (Program Change des presets, CC appris par ses footswitches) : il s'arrête ici.
    // Avant, il continuait vers les pédales : un Program Change faisait charger un preset d'usine à Wharry (qui se
    // rallumait) ou à Eight Echo, d'où un pitch / un delay entendus sans rien avoir activé.
    std::atomic<bool> eatPc { true }, eatAllCc { false };
    std::array<std::atomic<bool>, 128> eatCc {};
    juce::MidiBuffer passMidi;
    // v1.19.0 : enregistrement de la guitare pour égaliser les presets
    juce::AudioBuffer<float> diBuf;
    std::atomic<int> diMode { 0 }, diLen { 0 };
    std::atomic<bool> diRestart { false }, diBusy { false };
    bool diArmed = false; int diPos = 0, diBack = 0;                 // thread audio
    void processDi (juce::AudioBuffer<float>&);
    // CC envoyés aux effets suivants par les doubles appuis (thread de messages -> thread audio, sans verrou)
    juce::AbstractFifo outFifo { 64 };
    std::array<juce::uint8, 64> outCc {};
    std::array<MidiEv, 512> midiBuf {};

    // état sauvé avec le projet : copie tenue à jour sur le thread de messages, lue par getStateInformation
    juce::CriticalSection stateLock;        // jamais pris par le thread audio
    juce::ValueTree engineState;
    // v1.18.100 : état déjà compressé, rendu tel quel tant que rien n'a changé. REAPER le demande à chaque lecture
    // de la piste et à chaque point d'annulation : recompresser les 96 presets (chaînes complètes) à chaque fois
    // ralentissait chaque changement de preset
    int engineGen = 0;
    juce::MemoryBlock stateBlob;
    juce::String stateKey;
    juce::ValueTree pendingEngineState;     // reçu par setStateInformation hors du thread de messages

    // accordeur (moteur de CHROMA) : le thread audio copie le son dans une file sans verrou, un thread d'analyse
    // le traite ; seulement quand un bloc CHROMA est allumé
    struct AnalysisThread : public juce::Thread
    {
        explicit AnalysisThread (OctopusProcessor& o) : juce::Thread ("Octopus tuner"), owner (o) {}
        void run() override;
        OctopusProcessor& owner;
    };
    tuna::TunerEngine tuner;
    juce::AbstractFifo tunerFifo { 1 << 16 };
    std::vector<float> tunerBuf;
    std::atomic<bool> tunerOn { false };
    // accordeur intégré (B+C) : ses propres réglages, gardés avec le projet
    std::atomic<bool> innerOn { false }, innerMute { false };
    int innerMode = 0, innerRef = 440;
    double sampleRate = 48000.0;
    std::atomic<int> miniTunerUsers { 0 };
    void syncTunerThread();
    int tunerDetail() const;                            // v1.18.145 : précision de l'accordeur selon ce qui est affiché
    // Semitones (thread audio : atomiques seulement)
    std::atomic<int> semiIdx { 0 };
    sw::PitchShifter shifter;
    juce::AudioBuffer<float> semiDry, semiWet;
    int semiLast = 9999;
    float gPass = 1.0f, gMixOn = 0.0f, mixSm = 0.5f;
    AnalysisThread analysis { *this };
    ChromaState chromaState;
    TuningLibrary library;
    // accordage choisi dans Octopus : prioritaire tant que l'accordage n'est pas changé dans CHROMA
    juce::String overrideKey, overrideName, lastChromaKey;
    std::vector<int> overrideNotes;
    juce::String chromaGuid;
    int chromaTick = 0;
    void updateChroma();

    void timerCallback() override;
    void handleAsyncUpdate() override { readMidi(); }   // v1.18.112 : MIDI traité dès son arrivée (plus d'attente du timer)
    void readMidi();
    void newToken();
    void storeEngineState();

    // v1.18.102 : presets et banks communs à tous les Octopus : fichier banks.octobank du dossier de l'utilisateur,
    // écrit dès qu'un preset change (nom, chaîne, couleur...) et relu quand un autre Octopus l'a modifié
    static juce::File libraryFile();
    void syncLibrary();
    bool banksDirty = false, libInit = false;
    int libRev = 0;
    int libTick = 0;
    juce::MemoryBlock libBin;                           // v1.18.112 : contenu de la bibliothèque (binaire)
    std::atomic<bool> quietWant { false };              // v1.18.113 : fondu pendant un changement de preset
    std::atomic<float> quietGain { 1.0f };
    std::atomic<double> lastBlockMs { 0.0 };
    float quietGainSm = 1.0f;
    int quietHold = 0;
    std::atomic<bool> libWriting { false };
    std::shared_ptr<bool> libAlive = std::make_shared<bool> (true);
    juce::ThreadPool libPool { 1 };
    juce::Time libSeen;
    int libUnreadable = 0;                              // v1.18.145 : bibliothèque présente mais illisible (occupée, abîmée)
    juce::String libBackupDay;                          // jour de la dernière copie automatique de la bibliothèque
    void takeState (const juce::ValueTree& engineTree); // état reçu de REAPER (ouverture, annulation...)
    void saveLibrary (const juce::File& f, juce::MemoryBlock bin);

    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OctopusProcessor)
};
