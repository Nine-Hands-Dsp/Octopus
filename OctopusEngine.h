#pragma once
#include <set>
#include <unordered_map>
#include <map>
#include <juce_data_structures/juce_data_structures.h>
#include "ChainHost.h"
#include "ChainChunk.h"

// Cerveau d'Octopus (thread de messages uniquement) : image de la chaîne de la piste, actions sur les blocs,
// banks / presets, mode PRESET / STOMP des footswitchs, MIDI learn. Fonctionne aussi fenêtre fermée
// (piloté par le timer du processeur).
class OctopusEngine
{
public:
    static constexpr int kBanks = 16, kSlots = 6, kPresets = kBanks * kSlots, kFs = 6, kKeys = kFs;   // A B C D E F (E = A+B, F = C+D) ; 6 presets par bank
    enum Mode { presetMode = 0, stompMode = 1, sceneMode = 2 };

    // commandes pilotables en MIDI (CC appris) ou par les paramètres du plugin
    enum Target { fsA, fsB, fsC, fsD, bankDown, bankUp, modeToggle, tunerToggle, fsE, fsF, tapTarget, sceneTarget, numTargets };
    static juce::String targetName (int t);

    struct Preset
    {
        juce::String name;
        juce::StringArray entries;          // effets au format texte de REAPER (sans Octopus, sans FXID)
        int selfPos = 0;                    // position d'Octopus parmi eux
        juce::Array<int> stomp[kKeys];      // blocs (positions dans entries) commandés par chaque footswitch (A-D en STOMP, E / F)
        bool saved = false;
        juce::uint32 colour = 0;            // couleur du preset (0 = celle de son footswitch)
        juce::StringArray onStates;         // "1" / "0" par effet : ON / OFF tel qu'enregistré (bypass de la pédale compris)
        int semi = -1;                      // Semitones enregistré avec ce preset (indice du preset Semitones), -1 = transposition globale
        // v1.18.108 : état de chaque plugin tel que REAPER le donne ("vst_chunk\n<base64>" / "clap_chunk\n..."), vide si
        // inconnu : permet de régler un plugin déjà chargé sur ce preset sans le recharger (ni relire la piste)
        juce::StringArray states;
        // v1.18.114 : position des potards de chaque plugin (valeurs normalisées de REAPER, « v0,v1,... »), vide si inconnue :
        // même plugin, même capture / IR / mode, potards différents -> les potards sont tournés, rien n'est rechargé
        juce::StringArray params;
        double level = 0.0;                 // v1.19.0 : niveau de sortie du preset, en dB (gardé tout de suite, sans SAVE)
        // v1.19.0 : réglages commandés par la pédale d'expression (position de l'effet, numéro et nom du paramètre)
        struct Exp { int block = 0, param = 0, cc = -1, ch = 0; juce::String name; float lo = 0.0f, hi = 1.0f; };
        std::vector<Exp> exp;
        // v1.19.0 : scènes : A est le son du preset ; B à F en sont des variantes (blocs allumés, réglages différents, niveau)
        struct SceneVal { int block = 0, param = 0; double v = 0.0; };
        struct Scene { juce::String name; bool saved = false; juce::StringArray on; std::vector<SceneVal> vals; double level = 0.0; };
        std::array<Scene, kKeys> scenes;
        std::vector<SceneVal> sceneBase;    // projet ouvert sans la bibliothèque des presets : valeurs du preset pour les réglages des scènes
        int mode = -1;                      // v1.19.1 : mode en cours au dernier SAVE (PRESET, STOMP, SCENE), -1 = enregistré avant la 1.19.1
        juce::StringArray loose;            // réglages des plugins dont l'état ne donne pas les potards (params vide)
    };

    explicit OctopusEngine (ChainHost& host);

    void tick();                            // 30 Hz
    void refreshNow();
    int generation() const noexcept { return gen; }

    // ---- chaîne
    bool isReady() const noexcept { return ready; }
    juce::String statusText() const { return status; }
    juce::String trackName() const { return track; }
    int recState() const noexcept { return recSt; }      // 0 = piste non armée, 1 = armée, 2 = en enregistrement
    const juce::Array<FxInfo>& chain() const noexcept { return fx; }
    const juce::Array<int>& blocks() const noexcept { return blk; }      // indices (chaîne REAPER) des blocs affichés, Octopus exclu
    int blockOf (const juce::String& guid) const;                         // position de bloc, -1 si absent
    ChainHost& chainHost() noexcept { return host; }

    void toggle (int chainIndex);

    // ---- bypass : celui de la pédale (son propre interrupteur, les queues de delay / reverb continuent) ou celui de REAPER
    enum BypassPref { bypassAuto = 0, bypassPedal = 1, bypassReaper = 2 };
    int  pedalBypassParam (int chainIndex, bool& invert);           // -1 : le plugin n'a pas d'interrupteur à lui
    bool usesPedalBypass (int chainIndex);
    int  bypassPref (const juce::String& plugin) const;
    void setBypassPref (const juce::String& plugin, int pref);
    void setEnabled (int chainIndex, bool on);
    void remove (int chainIndex);
    void moveBlock (int chainIndex, int toBlockPos);                      // toBlockPos : position voulue parmi les blocs
    bool addFx (const InstalledFx& f, int blockPos);                       // blockPos >= nombre de blocs : à la fin
    int  addFxList (const juce::Array<InstalledFx>& list, int blockPos);   // plusieurs effets à la suite (un seul point d'annulation)
    int  chromaIndex() const;                                               // bloc CHROMA allumé (accordeur), -1 sinon
    static bool isChroma (const FxInfo& f);
    void openWindow (int chainIndex, bool show);
    void focusWindow (int chainIndex);                       // fenêtre du plugin au premier plan
    void setParallel (int chainIndex, bool on);

    // ---- voies parallèles (split / merge, voir Routing.h) : les voies sont les tronçons de la chaîne entre les repères
    struct Group
    {
        juce::String guid;                       // guid du Split : identifie le groupe
        int split = -1, merge = -1;              // indices REAPER
        juce::Array<int> markers;                // Path B, Path C
        std::vector<juce::Array<int>> lanes;     // indices REAPER des effets de chaque voie (A, B, C)
        bool on = true;                          // groupe actif (sinon signal sec)
    };
    const std::vector<Group>& groups() const noexcept { return grp; }
    int roleAt (int chainIndex) const;            // Routing::Role
    int groupAt (int chainIndex) const;           // groupe dont cet effet (ou repère) fait partie, -1 sinon
    int laneAt (int chainIndex) const;            // voie (0 = A) d'un effet d'un groupe, -1 sinon
    int laneEndBlock (int g, int lane) const;     // position de bloc où insérer pour être à la fin de cette voie
    juce::String blockName (int chainIndex) const;   // nom court (un groupe : « Ampire || Anode »)
    int blockKind (int chainIndex) const;            // famille (un groupe : celle du premier bloc de la voie A)
    bool split (int chainIndex, int moving = -1);    // crée un groupe : ce bloc en voie A, voie B vide (ou le bloc 'moving')
    bool addPath (int g, int moving = -1);           // voie C (vide ou avec le bloc 'moving')
    bool removePath (int g, int lane);               // retire la voie et ses effets (2 voies : le groupe disparaît)
    bool unsplit (int g);                            // voies remises en série
    double mixValue (int g, int lane, int what) const;   // Routing::MixParam, valeurs réelles (dB, pan -100..100, 0 / 1)
    void setMix (int g, int lane, int what, double value);
    double mixGet (int fxIndex, int lane, int what) const;
    void mixPut (int fxIndex, int lane, int what, double v);
    bool isFolded (int g) const;
    // footswitch « A <-> B » d'un groupe : chaque appui ne laisse entendre qu'une voie (A, puis B, puis C...) ; les autres
    // sont coupées dans le mixeur (fondu de 10 ms, sans clic). Assignation : toggleAssign (fs, swapKey (g)).
    static juce::String swapKey (const juce::String& splitGuid) { return "ab:" + splitGuid; }
    juce::String swapKeyOf (int g) const;
    int soloLane (int g) const;                       // la seule voie qui sonne, -1 si plusieurs (ou aucune)
    void nextLane (int g);
    void selectLane (int g, int lane);                // cette voie seule (comme le footswitch A <-> B qui y arrive)
    void toggleFold (int g);

    const juce::Array<InstalledFx>& installedList (bool reload = false);

    // ---- footswitchs
    Mode mode() const noexcept { return md; }
    void setMode (Mode m);
    void press (int fs);                    // action immédiate d'un footswitch
    // appui sur un footswitch (pied, MIDI, souris) : B et C attendent un court instant pour reconnaître B+C
    void pressFs (int fs);
    double eventMs = -1.0;                  // heure d'arrivée du message MIDI en cours (-1 : maintenant)
    void toggleTuner();                     // accordeur intégré d'Octopus (un bloc CHROMA allumé est éteint)

    // ---- doubles appuis : A+B, B+C, C+D (deux footswitchs voisins à moins de kComboMs)
    enum ComboAction { comboNone = 0, comboTuner, comboBankDown, comboBankUp, comboMode, comboCc, comboStomp, comboKey, numComboActions };   // comboKey : footswitch E / F
    static constexpr int kCombos = 3;                    // 0 = A+B, 1 = B+C, 2 = C+D
    static juce::String comboName (int k);               // "A+B"
    static juce::String comboActionName (int a);
    int  comboAction (int k) const { return k == 1 ? comboAct[1] : (int) comboKey; }     // A+B = E, C+D = F : toujours des footswitchs
    int  comboCcNumber (int k) const { return comboCcNum[(size_t) juce::jlimit (0, kCombos - 1, k)]; }
    void setCombo (int k, int action, int ccNumber = -1);
    juce::String comboLabel (int k) const;               // texte sérigraphié entre les deux footswitchs : E, CHROMA, F
    juce::String comboTitle (int k) const;               // "E (A+B) : CC 26"
    void triggerCombo (int k);
    static int keyOfCombo (int k) { return k == 0 ? 4 : k == 2 ? 5 : -1; }     // E = 4, F = 5
    static int comboOfKey (int f) { return f == 4 ? 0 : f == 5 ? 2 : -1; }
    bool tunerOn() const { return chromaIndex() >= 0 || (isInternalTunerOn && isInternalTunerOn()); }
    std::function<bool()> isInternalTunerOn;
    std::function<void (int cc)> onSendCc;               // le processeur envoie CC (127 puis 0) aux effets suivants
    // v1.18.113 : changement de preset qui touche aux plugins (rechargés, réglés, déplacés) : le processeur baisse le son
    // en sortie d'Octopus le temps du changement (fondu court) pour masquer les bruits de transition
    std::function<void (bool)> onQuiet;
    std::function<void()> onInternalTuner;  // le processeur allume / éteint son accordeur intégré
    static constexpr double kComboMs = 250.0;                    // 0,25 s : laisse le temps aux deux pieds (ou au pédalier MIDI)
    juce::String fsTitle (int fs) const;    // "1A" / "DRIVE"
    juce::String fsText (int fs) const;     // nom du preset / des blocs commandés
    bool fsLit (int fs) const;
    int fsKind (int fs) const;              // famille du premier bloc commandé (couleur), -1 = aucun

    // couleur de chaque footswitch (lettre lumineuse et case de l'écran en mode PRESET)
    juce::uint32 fsColour (int fs) const { return fsCol[(size_t) juce::jlimit (0, kFs - 1, fs)]; }
    void setFsColour (int fs, juce::uint32 c);              // v1.18.104 : vaut pour toutes les banks (couleur propre des presets de cette lettre retirée)
    void readFsColours (const juce::ValueTree& banks);
    // couleur d'un preset : la sienne si elle a été choisie, sinon celle de son footswitch
    juce::uint32 presetColour (int idx) const
    {
        idx = juce::jlimit (0, kPresets - 1, idx);
        const auto c = presets[(size_t) idx].colour;
        return c != 0 ? c : fsColour (idx % kSlots);
    }
    bool hasOwnColour (int idx) const { return presets[(size_t) juce::jlimit (0, kPresets - 1, idx)].colour != 0; }
    void setPresetColour (int idx, juce::uint32 c) { presets[(size_t) juce::jlimit (0, kPresets - 1, idx)].colour = c; presetsChanged(); }
    static constexpr juce::uint32 kDefaultFsColour = 0xff6fc8ff;

    const juce::StringArray& stompKeys (int fs) const { static const juce::StringArray none; return juce::isPositiveAndBelow (fs, kKeys) ? stompGuids[fs] : none; }
    bool isAssigned (int fs, const juce::String& guid) const { return juce::isPositiveAndBelow (fs, kKeys) && stompGuids[fs].contains (guid); }
    void toggleAssign (int fs, const juce::String& guid);
    void clearAssign (int fs);

    // ---- banks / presets
    int bank() const noexcept { return viewBank; }
    void bankStep (int delta);
    void setBank (int b);
    int current() const noexcept { return cur; }
    bool chainModified() const { return cur >= 0 && sigLoaded.isNotEmpty() && sigLoaded != signature(); }       // effets ajoutés, déplacés, allumés...
    bool modified() const { return chainModified() || knobsModified (cur); }                                     // v1.19.0 : ou un potard bougé
    bool knobsModified (int idx) const { const auto it = edits.find (idx); return it != edits.end() && ! it->second.empty(); }
    void setParamByHand (int chainIndex, int param, double v);         // réglage changé depuis l'écran d'Octopus
    void noteParam (int chainIndex, int param, bool byHand = true);    // ce réglage diffère-t-il du preset enregistré ?
    void markEdited (int chainIndex);                                  // plusieurs réglages changés d'un coup (preset du plugin)
    const Preset& preset (int idx) const { return presets[(size_t) juce::jlimit (0, kPresets - 1, idx)]; }
    static juce::String label (int idx);    // 0 -> "1A"
    juce::String displayName (int idx) const;
    bool load (int idx, bool revert = false);        // revert : preset déjà en cours et modifié -> retour au son enregistré
    // v1.18.118 : presets pré-chargés (chaque preset de la bank sur sa piste cachée, changement instantané)
    bool preloadOn() const noexcept { return preload; }
    bool setPreload (bool on);
    void setDefaultMode (bool preloaded) { if (! preloadInit) { preload = preloaded; preloadInit = ! preloaded; } }   // tests
    void forgetState (int chainIndex) { if (juce::isPositiveAndBelow (chainIndex, fx.size())) knownCore.erase (fx.getReference (chainIndex).guid); }   // v1.18.115
    bool save (int idx);
    void rename (int idx, const juce::String& name);
    void clear (int idx);
    void copy (int idx)  { clip = preset (idx); hasClip = clip.saved; }
    bool canPaste() const { return hasClip; }
    void paste (int idx);
    void swapPresets (int a, int b);
    // v1.19.0 : annuler / refaire dans BANKS (SAVE, PASTE, CLEAR, déplacer, renommer, importer, égaliser)
    bool canUndo() const { return ! undoList.empty(); }
    bool canRedo() const { return ! redoList.empty(); }
    juce::String undoName() const { return undoList.empty() ? juce::String() : undoList.back().what; }
    juce::String redoName() const { return redoList.empty() ? juce::String() : redoList.back().what; }
    bool undoPresets() { return history (undoList, redoList, "Undo : "); }
    bool redoPresets() { return history (redoList, undoList, "Redo : "); }
    // v1.19.0 : nom des banks
    juce::String bankName (int b) const { return bankNames[(size_t) juce::jlimit (0, kBanks - 1, b)]; }
    void setBankName (int b, const juce::String& name);
    // v1.19.0 : niveau de sortie d'un preset, et égalisation de ceux de la bank affichée
    double level (int idx) const { return preset (idx).level; }
    void setLevel (int idx, double dB);
    static constexpr double kMaxLevel = 24.0;
    void startMatch();                                  // on joue quelques secondes, puis Octopus rejoue ce son dans chaque preset
    void cancelMatch (const juce::String& why = {});
    bool matching() const noexcept { return match.phase != 0; }
    int  matchPreset() const { return match.phase >= 3 && match.at < match.list.size() ? match.list[match.at] : -1; }
    std::function<void (int)> onDi;                     // 0 = son normal, 1 = enregistre la guitare, 2 = rejoue l'enregistrement depuis le début
    std::function<double()> diSeconds;                  // secondes enregistrées
    static constexpr double kMatchSeconds = 4.0;

    // v1.19.0 : scènes du preset en cours (footswitchs A-F en mode SCENE)
    int  scene() const noexcept { return sc; }
    bool sceneSaved (int f) const { return cur >= 0 && juce::isPositiveAndBelow (f, kKeys) && (f == 0 ? preset (cur).saved : preset (cur).scenes[(size_t) f].saved); }
    juce::String sceneName (int f) const;               // nom à l'écran (« - » : vide)
    juce::String sceneOwnName (int f) const { return cur >= 0 && juce::isPositiveAndBelow (f, kKeys) ? preset (cur).scenes[(size_t) f].name : juce::String(); }
    Mode savedMode (int idx) const;                     // v1.19.1 : mode dans lequel le preset a été enregistré (couleur des carrés dans BANKS)
    int  sceneCount (int idx) const;                    // 0 = aucune, sinon A comprise
    bool applyScene (int f);
    bool saveScene (int f);
    void renameScene (int f, const juce::String& name);
    void copyScene (int from, int to);
    void clearScene (int f);
    double sceneLevel (int f) const { return cur >= 0 && juce::isPositiveAndBelow (f, kKeys) ? preset (cur).scenes[(size_t) f].level : 0.0; }
    void setSceneLevel (int f, double dB);

    // v1.19.0 : tap tempo (tempo de REAPER)
    void tapTempo();
    bool tapFlash() const { return juce::Time::getMillisecondCounterHiRes() < tapLitUntil; }
    static bool isTap (const juce::String& key) { return key == "tap"; }

    // v1.19.0 : pédale d'expression sur un réglage de l'écran (gardée avec le preset)
    struct ExpLink { juce::String guid, name; int param = 0, cc = -1, ch = 0; float lo = 0.0f, hi = 1.0f; };
    const ExpLink* expOf (const juce::String& guid, int param) const;
    void learnExp (int chainIndex, int param);          // attend que la pédale bouge
    void cancelExpLearn() { expLearn = {}; }
    bool learningExp (const juce::String& guid, int param) const { return expLearn.guid.isNotEmpty() && expLearn.guid == guid && expLearn.param == param; }
    void setExpRange (const juce::String& guid, int param, float lo, float hi);
    void clearExp (const juce::String& guid, int param);
    bool expInverted() const noexcept { return expInv != 0; }
    void setExpInverted (bool on);                      // commun à toutes les sessions et à toutes les pédales

    // Semitones : globale, mais un preset peut garder la sienne (rappelée à son chargement)
    int  presetSemi (int idx) const { return presets[(size_t) juce::jlimit (0, kPresets - 1, idx)].semi; }
    void setPresetSemi (int idx, int semi) { presets[(size_t) juce::jlimit (0, kPresets - 1, idx)].semi = semi; presetsChanged(); }
    std::function<int()> semiNow;                       // preset Semitones en cours (processeur)
    std::function<void (int)> semiApply;                // le processeur change de preset Semitones

    juce::ValueTree banksTree (bool withStates = true) const;                  // export d'un fichier de banks
    int presetsRevision() const { return banksRev; }    // v1.18.112 : change seulement quand les presets changent
    // v1.18.112 : réserve de plugins (plugins retirés par un changement de preset gardés chargés, coupés, sur une piste
    // cachée, pour revenir sans rechargement)
    bool importBanks (const juce::ValueTree& t);
    static bool isBanksTree (const juce::ValueTree& t) { return t.hasType ("OCTOPUS_BANKS") || t.hasType ("OCTOPUS"); }
    void replacePresets (const juce::ValueTree& t);    // v1.18.102 : bibliothèque commune à tous les Octopus

    // ---- MIDI
    void midiCc (int channel, int cc, int value);      // depuis la file du processeur (thread de messages)
    void midiProgram (int channel, int program);
    static int presetOfProgram (int program);           // 0-95 -> preset, -1 sinon
    static constexpr int kTapCode = 20000;              // tap tempo parmi les blocs d'un footswitch STOMP
    void paramInput (int target, float value);         // paramètre du plugin (automation / MIDI learn de REAPER)
    int learnTarget = -1;                               // en attente d'un CC
    void syncMidiTrack (bool announce);                 // v1.18.134 : piste cachée du contrôleur MIDI
    void syncMidiNames (int force = -1);                // v1.18.139 : noms des lignes CC de la fenêtre MIDI
    int namesAge = 0, profilesAge = 0;
    std::map<int, juce::String> profileNames;           // footswitchs des profils CubeSuite (relus de temps en temps)
    std::set<int> seenCc;
    juce::String midiWarn, midiDev;
    int settingsAge = 0;
    bool showMidi = false;                              // v1.18.131 : MIDI reçu affiché sur la ligne d'état (non enregistré)
    int ccOf (int t) const { return cc[(size_t) t]; }
    bool latching (int t) const { return latch[(size_t) t]; }
    void setLatching (int t, bool on) { latch[(size_t) t] = on; changed(); }
    void clearCc (int t) { cc[(size_t) t] = -1; ccCh[(size_t) t] = 0; if (learnTarget == t) learnTarget = -1; say (targetName (t) + " : MIDI cleared"); changed(); }
    // v1.18.139 : nom d'un CC (tapé > fonction apprise > footswitch du profil CubeSuite), CC connus ou reçus
    std::map<int, juce::String> ccNames() const;
    juce::Array<int> knownCcs() const;
    void nameCc (int number, const juce::String& name);
    int lastCc = -1;                                    // dernier CC reçu
    bool programChange = true;                          // Program Change 1..64 = presets 1A..16D
    void setProgramChange (bool on) { programChange = on; changed(); }
    void resetMidi();

    // ---- message de la ligne d'état
    void say (const juce::String& m, double ms = 2500.0);
    juce::String message() const;

    // ---- état (sauvé avec le projet)
    juce::ValueTree toTree() const;
    void fromTree (const juce::ValueTree& t);
    std::function<void()> onStateChanged;               // le processeur garde une copie de l'état à jour
    std::function<void()> onTokenClash;                 // deux Octopus se reconnaissent pareil (piste dupliquée)

private:
    ChainHost& host;
    juce::Array<FxInfo> fx;
    juce::Array<int> blk;
    std::vector<Group> grp;
    juce::Array<int> roleOf, groupOf, laneOf;            // par indice REAPER
    juce::StringArray folded;                            // groupes repliés (guid du Split)
    static std::vector<Group> parseGroups (const juce::Array<FxInfo>& chain, juce::Array<int>& roles);
    bool installRouting();
    bool routingChecked = false;
    int  addRouting (int role, int at);
    int  indexOfGuid (const juce::String& guid) const;
    void moveBefore (const juce::String& moving, const juce::String& target);   // place 'moving' juste devant 'target'
    void syncGroups();
    bool ready = false;
    int recSt = 0;
    juce::String status, track;
    int gen = 1, tickCount = 0;

    std::array<Preset, kPresets> presets;
    std::array<juce::String, kBanks> bankNames;
    // v1.19.0 : réglages changés depuis que le preset est enregistré (par preset : un preset pré-chargé garde les siens)
    struct Edit { juce::String guid; int param = -1; double base = 0.0; bool hasBase = false; };
    struct History { juce::String what; std::vector<std::pair<int, Preset>> presets; std::array<juce::String, kBanks> banks; int cur = -1; juce::String sig; std::vector<Edit> edits; };
    std::vector<History> undoList, redoList;
    void remember (const juce::String& what, const std::vector<int>& idx);
    bool history (std::vector<History>& from, std::vector<History>& to, const juce::String& word);
    void applyLevel (int idx);
    int sc = 0;                                          // scène en cours (0 = le preset lui-même)
    int slotScene[kSlots] {};                            // scène laissée sur la piste de chaque preset pré-chargé
    juce::StringArray boundGuids;                        // effet (identifiant) de chaque bloc du preset en cours
    bool bound = false;
    void bindGuids();
    int  boundIndex (int block) const;                   // bloc du preset -> indice REAPER, -1 si l'effet n'est plus là
    struct LiveVal { juce::String guid; int param; double v; };
    struct Live { std::map<juce::String, bool> on; std::vector<LiveVal> vals; };
    Live captureLive();
    Preset::Scene sceneFrom (const Live& l, const juce::StringArray& guids, const Preset::Scene& keep) const;
    void setScene (int f, bool quietly, bool dropEdits = false);
    static bool baseAt (const Preset& p, int block, int param, double& v);
    double valueOf (int chainIndex, int param) const;
    void setValue (int chainIndex, int param, double v);
    juce::String readLoose (int chainIndex);
    void ensureBase();
    double baseAtMs = 0.0;
    void recheckEdits();
    bool store (int idx, int keepScene);
    void swapSlots (int a, int b);
    double levelNow (int idx) const { return preset (idx).saved ? preset (idx).level + (idx == cur && sc > 0 ? preset (idx).scenes[(size_t) sc].level : 0.0) : 0.0; }
    struct Match { bool busy = false; int phase = 0, home = -1, session = 0; std::vector<int> list; size_t at = 0; double t0 = 0.0; std::map<int, double> lufs; } match;
    void matchTick();
    std::vector<double> taps; double tapLitUntil = 0.0; bool tapShown = false;
    std::map<int, std::vector<Edit>> edits;
    std::set<juce::String> performed;                   // réglages que la pédale fait bouger (jamais « EDITED »)
    juce::String touchKey; double touchVal = 0.0, quietTouchUntil = 0.0, lastFxCcMs = 0.0; bool touchInit = false;
    int auditIn = 90;                                   // contrôle unique à l'ouverture du projet (~3 s)
    void pollTouched();
    void auditEdits();
    bool baseOf (int chainIndex, int param, double& v) const;
    bool ignoredParam (int chainIndex, int param);
    bool fxEdited (int chainIndex) const;
    bool revertEdits();
    juce::String unsaved() const;                        // presets quittés avec des réglages non enregistrés
    juce::String slotChain[kSlots];                     // chaîne enregistrée de chaque preset pré-chargé (EDITED au retour)
    // v1.19.0 : pédale d'expression
    std::vector<ExpLink> expLinks;
    struct ExpLearn { juce::String guid, name; int param = -1; std::map<int, std::set<int>> seen; } expLearn;
    std::map<int, int> expPos;                          // dernière position reçue, par CC
    std::map<int, std::pair<int, int>> expCal;          // course réelle de la pédale, par CC
    bool calDirty = false, calLoaded = false; double calSavedMs = 0.0;
    int expInv = 1; bool expInvChosen = false; int expInvAge = 0;
    std::map<juce::String, int> invParam;               // « MIDI Pedal Invert » de chaque effet, -1 si absent
    std::map<juce::String, bool> invSeen;
    void syncPedalDirection();
    void readExpSettings();
    void saveCalibration();
    double expX (int cc, int value) const;
    void applyExp (const ExpLink& l, double x);
    void applyExpAll();
    void expsChanged();
    void mapExps (const Preset& p);
    std::vector<Preset::Exp> expPositions() const;
    Preset clip; bool hasClip = false;
    int cur = -1, viewBank = 0;
    Mode md = presetMode;
    juce::StringArray stompGuids[kKeys];
    void switchGroup (int f);                            // bascule les blocs commandés par ce footswitch
    std::array<double, kCombos> comboFlash {};           // E / F s'allument un instant quand ils envoient leur CC
    juce::String sigLoaded;
    bool sigPending = false;
    juce::Array<InstalledFx> installedCache;
    bool installedLoaded = false;

    std::array<juce::uint32, kFs> fsCol { kDefaultFsColour, kDefaultFsColour, kDefaultFsColour, kDefaultFsColour, kDefaultFsColour, kDefaultFsColour };
    std::array<int, numTargets> cc;
    std::array<int, numTargets> ccCh;                    // v1.18.111 : canal MIDI appris avec le CC (0 = tous, anciens projets)
    std::array<bool, numTargets> latch;
    std::array<bool, numTargets> ccPrev, paramPrev;
    std::array<float, numTargets> paramLast;

    juce::String msg;
    double msgUntil = 0.0;
    int pendingFs = -1; double pendingAt = 0.0;          // dernier footswitch appuyé (son voisin peut encore en faire un double appui)
    // un appui agit tout de suite ; si le voisin arrive à temps, ce premier appui est annulé avant l'action du double appui
    int provPrevCur = -1; bool provRestorable = false;
    std::vector<std::pair<juce::String, bool>> provStates;  // STOMP : état des blocs avant le premier appui
    void revertProvisional (int comboK);
    int tunerReturn = -1, nextTunerReturn = -1;            // preset à rappeler en fermant l'accordeur (B+C = « G »)
    double swallowUntil = 0.0;                            // l'accordeur vient d'être fermé par un footswitch : son voisin ne fait rien
    std::array<int, kCombos> comboAct { comboCc, comboNone, comboCc };       // B+C : plus de double appui (accordeur par MIDI learn)
    std::array<int, kCombos> comboCcNum { 26, 27, 28 };
    bool inCombo (int f) const;                          // ce footswitch fait partie d'un double appui actif

    struct BypassInfo { int param = -1; bool invert = false; int vst = -1; bool retry = false; };      // vst : bypass que le format VST3 ajoute à côté
    std::map<juce::String, BypassInfo> bypassCache;      // par instance (guid)
    // v1.18.109 : dernier état vu (case REAPER, interrupteur de la pédale) des blocs coupés par REAPER, pour que le
    // bouton de la pédale garde sa fonction : on suit ses changements au lieu de le remettre sur ON
    struct SwSeen { bool enabled = true, sw = true; };
    std::map<juce::String, SwSeen> swSeen;
    int banksRev = 0;
    bool inLoad = false;
    bool quietOn = false;
    void quiet() { if (! quietOn) { quietOn = true; Prof pf (prof[pfFade]); if (onQuiet) onQuiet (true); } }
    void endQuiet() { if (quietOn) { quietOn = false; if (onQuiet) onQuiet (false); } }
    void finishOnStates (const Preset& p);
    std::map<juce::String, int> bypassPrefs;              // par plugin (nom d'origine)
    void setOn (int chainIndex, bool on);
    static bool keepsTrails (const juce::String& plugin);      // delays / reverbs : pédale par défaut (queues)
    bool usesPedalBypassFor (const FxInfo& f, int chainIndex, bool& invert);                 // ON / OFF selon le mode de bypass du bloc (sans point d'annulation)

    juce::String signature() const;
    bool fastSwitch (int idx, juce::Array<int>& reload);   // v1.18.101 : changement sans lecture de la piste
    // v1.18.108 : la piste a toujours la chaîne du preset en cours (mêmes effets, même ordre) : on peut s'y fier sans la relire
    bool trustCurrent() const;
    juce::Array<int> stompPositions (int f) const;
    void stompsChanged();
    static juce::String stateCore (const juce::String& state, int& numParams);   // v1.18.114 : état sans les valeurs des potards
    static bool hasState (const Preset& p, int i) { return juce::isPositiveAndBelow (i, p.states.size()) && p.states[i].containsChar ('\n'); }
    bool applyState (int chainIndex, const Preset& p, int i);
    bool retune (int chainIndex, const Preset& p, int i);                 // v1.18.114 : potards si possible, sinon état complet
    juce::String readParams (int chainIndex, const juce::String& state);
    std::set<int> refreshed;                                               // v1.18.114 : presets dont l'état a été relu cette session
    juce::StringArray loadRetuned;                                         // plugins réglés par leur état complet (ligne d'état)
    bool needsFill (int idx);
    // v1.18.118 : presets pré-chargés
    bool preload = true, preloadInit = false;           // v1.18.121 : mode par défaut de toute nouvelle instance
    int slotBank = -1, preloadWait = 0, buildTick = 0, preloadTries = 0;
    juce::String slotSig[kSlots];                       // preset de chaque piste cachée au moment de sa construction
    double slotLeft[kSlots] {};                         // quand elle a cessé d'être jouée (queues en cours), 0 = rien à faire
    static constexpr double kSpillMs = 6000.0;          // durée laissée aux queues de l'ancien preset
    juce::String presetSig (int idx);
    bool buildSlot (int k, int idx, juce::String& err);
    bool loadPreloaded (int idx, bool revert = false);
    void preloadTick();
    void mapStomps (const Preset& p);
    bool crossBetter (const juce::StringArray& now, int nowSelf, const Preset* nowPreset, const Preset& p);   // v1.18.116
    // v1.18.116 : type et réglages de chaque bloc enregistré calculés une seule fois (Ampire : ~240 Ko de texte à
    // découper à chaque comparaison, ~70 ms rien que pour apparier 1A et 1B). La copie gardée (juce::String partagé)
    // garantit que l'adresse ne désigne qu'un seul contenu tant qu'elle est dans le cache.
    struct Memo { juce::String keep, type, set; bool byp = false, off = false; juce::int64 hash = 0; };
    std::unordered_map<const void*, Memo> memo;
    size_t memoBytes = 0;
    Memo memoOf (const juce::String& entry);                               // copie (chaînes partagées) : sûr même si le cache est vidé
    juce::String typeOf (const juce::String& e) { return memoOf (e).type; }
    juce::String setOf (const juce::String& e)  { return memoOf (e).set; }
    bool bypOf (const juce::String& e) { return memoOf (e).byp; }
    bool offOf (const juce::String& e) { return memoOf (e).off; }
    // v1.18.115 : cœur d'état connu de chaque plugin de la piste (par identifiant) : plus besoin de relire son état
    // (Ampire : ~180 Ko) avant de tourner ses potards. Oublié dès que sa fenêtre s'ouvre ou qu'un preset du plugin est chargé.
    std::map<juce::String, juce::String> knownCore;
    struct CoreEntry { juce::String keep, core; int params = 0; };
    std::unordered_map<const void*, CoreEntry> coreCache;                  // cœurs des états des presets (décodés une fois)
    juce::String coreOf (const juce::String& state, int& numParams);
    // v1.18.115 : détail du temps d'un changement de preset (ligne d'état)
    enum { pfRead, pfKnobs, pfState, pfRemove, pfInsert, pfMove, pfRefresh, pfOnOff, pfFade, pfCapture, pfCount };
    double prof[pfCount] {};
    struct Prof { double& acc; double t0; Prof (double& a) : acc (a), t0 (juce::Time::getMillisecondCounterHiRes()) {} ~Prof() { acc += juce::Time::getMillisecondCounterHiRes() - t0; } };
    juce::String readState (int chainIndex);
    void fillStates (int idx);              // états des plugins du preset chargé, lus quand tout est calme
    int fillIdx = -1; double fillAt = 0.0;
    void removeFx (int chainIndex);                     // effet retiré par un changement de preset (son baissé, mesuré)
    bool legacyCacheChecked = false;                    // v1.18.120 : piste de l'ancienne réserve (1.18.112) supprimée
    void changed();                                     // l'état sauvé a changé
    void presetsChanged() { ++banksRev; changed(); }    // v1.18.112 : les presets eux-mêmes ont changé (bibliothèque à écrire)
    void trigger (int target);
    int chainIndexForBlock (int blockPos) const;        // indice REAPER où insérer pour être à cette position de bloc
    void input (int target, bool on, std::array<bool, numTargets>& prev, bool first);
    static juce::ValueTree presetToTree (const Preset& p, int idx, bool withStates = true);
    static Preset presetFromTree (const juce::ValueTree& t);
    static int presetIndexFromTree (const juce::ValueTree& c, int version);   // version 1 : 4 presets par bank
};
