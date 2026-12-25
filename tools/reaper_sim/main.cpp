// Test du pont REAPER d'Octopus contre une simulation de l'API de REAPER (hors plugin, Linux).
// La simulation reproduit le comportement documenté des fonctions utilisées (reaper_plugin_functions.h) et produit /
// relit l'état des pistes au format RPPXML (<TRACK ... <FXCHAIN ... BYPASS / <VST ... > / FXID / WAK ...).
#include <juce_core/juce_core.h>
#include <pluginterfaces/base/funknown.h>
#include "ReaperBridge.h"
#include "OctopusEngine.h"
#include "FxCategory.h"
#include "OctoSettings.h"
#include "Routing.h"
#include "PedalCc.h"
#include <map>

using juce::String;

// ------------------------------------------------------------------ monde simulé
struct FakeFx
{
    String name, renamed, guid, state;
    bool enabled = true, offline = false, open = false;
    int parallel = 0;
    std::vector<double> params { 0.5, 0.5, 0.5 };
    juce::StringArray paramNames;             // noms réels des paramètres (sinon « Param n »)
    std::vector<int> paramStepCount;          // 2 = interrupteur, 0 = continu (si paramNames est rempli)
    const double* token = nullptr;            // != nullptr : c'est un Octopus (paramètre 0 = jeton)
    int serial = 0;                           // identité de l'instance (pour vérifier qu'elle n'est pas recréée)
    int presetIdx = -1;                       // preset affiché par REAPER (-1 = réglages modifiés)
    bool juceXml = false;                     // v1.18.114 : état au format des plugins JUCE (XML avec <PARAM id value/>)
};
// presets de chaque plugin : usine (programmes) puis utilisateur (fichier .ini)
static const juce::StringArray kFactoryPresets { "Default", "Bright", "Dark" };
static const juce::StringArray kUserPresets { "My lead" };
static juce::File gUserIni;
struct FakeTrack;
struct FakeSend { FakeTrack* dest = nullptr; std::map<String, double> v; };
struct FakeTrack { String name; std::vector<FakeFx> fx, rec; int recArm = 0, nchan = 2; std::map<String, double> info; std::vector<FakeSend> sends; std::map<String, String> ext; int items = 0; };
static juce::File gResource;              // dossier de ressources de REAPER simulé (effets JS de routage)
static int gPlayState = 0;
static bool gRealParams = false;          // v1.19.0 : fonctions ajoutées avec les niveaux, le tap tempo et EDITED
static double gBpm = 120.0;
static int gTouchTrack = -1, gTouchFx = -1, gTouchParam = -1;
struct FakeItem { FakeTrack* track = nullptr; String chunk, guid { "{ITEM-1}" }; int sets = 0, takeNo = 0; char takes[8] {}; std::map<String, String> ext; };
static FakeItem gItem, gDrum;                   // objet de la piste MIDI, objet ordinaire (batterie)
static std::map<int, int> gBtn, gNative { { 40042, 1 }, { 40043, 0 } };   // boutons allumés, mode de la fenêtre MIDI
static void* gEdTake = nullptr; static int gEdOpen = 0, gToggle = -1, gNameSets = 0;
static std::vector<int> gEdCmds;
static juce::StringArray gMidiInputs { "FootCtrlPlus-bt", "Arturia KeyStep 37", "FootCtrlPlus" };
static std::map<FakeTrack*, std::map<int, String>> gCcNames;
static std::map<String, String> gExt;

static std::vector<std::unique_ptr<FakeTrack>> gTracks;
static FakeTrack* gParent = nullptr;
static int gSerial = 1, gUndoOpen = 0, gUndoBlocks = 0, gRefresh = 0;
static int gStateSets = 0, gSlowStateMs = 0;     // v1.18.112 : états appliqués (vst_chunk) et lenteur simulée d'un plugin lourd
static juce::StringArray gInstalled { "VST3: CHROMA (NINE HANDS | DSP)", "VST3: Doorn (NINE HANDS | DSP)", "VST3: Holyverb (NINE HANDS | DSP)",
                                      "VST3: Pipeline (NINE HANDS | DSP)", "VST3: ReaEQ (Cockos)", "VST3i: Surge XT (Surge Synth Team)",
                                      "VST3: Octopus (NINE HANDS | DSP)" };

static String newGuid() { return "{" + juce::Uuid().toString().toUpperCase() + "}"; }
static FakeFx makeFx (const String& n) { FakeFx f; f.name = n; f.guid = newGuid(); f.state = "state-of-" + n.replace ("|", "/"); f.serial = gSerial++; f.juceXml = n.contains ("Pipeline") || n.contains ("Doorn"); return f; }
static int gChunkReads = 0, gStateReads = 0;               // v1.18.114 : lectures de toute la piste (lentes dans REAPER)   // "|" sert de separateur dans le chunk simule
static FakeTrack* T (void* t) { return static_cast<FakeTrack*> (t); }
// v1.18.114 : comme REAPER, un JS est nommé par sa description (« JS: Nine Hands Split »), pas par son fichier
static String shownName (const String& n)
{
    if (! n.startsWith ("JS:")) return n;
    const auto f = gResource.getChildFile ("Effects").getChildFile (n.fromFirstOccurrenceOf ("JS:", false, false).trim());
    const auto d = f.loadFileAsString().upToFirstOccurrenceOf ("\n", false, false);
    return d.startsWith ("desc:") ? "JS: " + d.fromFirstOccurrenceOf ("desc:", false, false).trim() : n;
}
static std::vector<FakeFx>& chainOf (void* t, int& fx) { const bool rec = (fx & 0x1000000) != 0; fx &= 0xffffff; return rec ? T (t)->rec : T (t)->fx; }
static FakeFx* fxAt (void* t, int fx) { auto& c = chainOf (t, fx); return fx >= 0 && fx < (int) c.size() ? &c[(size_t) fx] : nullptr; }
static void copyOut (const String& s, char* buf, int sz) { if (sz <= 0) return; auto u = s.toStdString(); std::strncpy (buf, u.c_str(), (size_t) sz - 1); buf[sz - 1] = 0; }

static String fxChunk (const FakeFx& f)
{
    String p;
    for (auto v : f.params) p << String (v, 6) << ",";
    String e;
    e << "BYPASS " << (f.enabled ? 0 : 1) << " " << (f.offline ? 1 : 0) << " 0\n"
      << "<VST \"" << f.name << "\" " << f.name.retainCharacters ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ") << ".vst3 0 \"\" 1234{ABCD} \"\"\n"
      << "  " << juce::Base64::toBase64 (f.state + "|" + p) << "\n"
      << ">\n";
    if (f.renamed.isNotEmpty()) e << "RENAME \"" << f.renamed << "\"\n";
    e << (f.open ? "FLOAT 2851 199 338 525" : "FLOATPOS 0 0 0 0") << "\nFXID " << f.guid << "\nWAK 0 0\n";   // comme REAPER : FLOAT = fenêtre ouverte
    return e;
}

static String trackChunk (const FakeTrack& t)
{
    String c;
    c << "<TRACK {TRACKGUID}\nNAME \"" << t.name << "\"\nPEAKCOL 16576\nVOLPAN 1 0 -1 -1 1\n";
    if (! t.fx.empty())
    {
        c << "<FXCHAIN\nWNDRECT 24 52 655 408\nSHOW 0\nLASTSEL 0\nDOCKED 0\n";
        for (auto& f : t.fx) c << fxChunk (f);
        c << ">\n";
    }
    if (! t.rec.empty())
    {
        c << "<FXCHAIN_REC\nSHOW 0\nLASTSEL 0\nDOCKED 0\n";
        for (auto& f : t.rec) c << fxChunk (f);
        c << ">\n";
    }
    c << ">\n";
    return c;
}

// relit un effet écrit au format texte (comme REAPER au chargement)
static FakeFx parseFx (const String& e)
{
    FakeFx f;
    f.name = ChainChunk::displayName (e);
    if (ChainChunk::typeLine (e).startsWith ("<JS"))                // vrai format de REAPER : curseurs sur la ligne suivante
    {
        f.name = "JS:" + f.name;
        f.enabled = ! ChainChunk::bypassed (e);
        f.params.clear();
        for (auto& v : ChainChunk::jsSliders (e)) if (v != "-") f.params.push_back (v.getDoubleValue());
        juce::StringArray l; l.addLines (e);
        for (auto& raw : l) if (raw.trim().startsWith ("FXID ")) f.guid = raw.trim().fromFirstOccurrenceOf ("FXID ", false, false).trim();
        if (f.guid.isEmpty()) f.guid = newGuid();
        f.serial = gSerial++;
        return f;
    }
    f.enabled = ! ChainChunk::bypassed (e);
    f.offline = ChainChunk::offline (e);
    juce::StringArray l; l.addLines (e);
    for (auto& raw : l) if (raw.trim().startsWith ("FLOAT ")) f.open = true;     // REAPER ouvre la fenêtre
    bool inBlock = false;
    for (auto& raw : l)
    {
        auto t = raw.trim();
        if (t.startsWith ("<VST")) { inBlock = true; continue; }
        if (inBlock && t == ">") { inBlock = false; continue; }
        if (inBlock && t.isNotEmpty())
        {
            juce::MemoryOutputStream mo;
            juce::Base64::convertFromBase64 (mo, t);
            auto dec = mo.toString();
            f.state = dec.upToFirstOccurrenceOf ("|", false, false);
            f.params.clear();
            for (auto& v : juce::StringArray::fromTokens (dec.fromFirstOccurrenceOf ("|", false, false), ",", "")) if (v.isNotEmpty()) f.params.push_back (v.getDoubleValue());
        }
        if (t.startsWith ("FXID ")) f.guid = t.fromFirstOccurrenceOf ("FXID ", false, false).trim();
        if (t.startsWith ("RENAME ")) f.renamed = t.fromFirstOccurrenceOf ("RENAME ", false, false).unquoted();
    }
    if (f.guid.isEmpty()) f.guid = newGuid();       // REAPER crée un identifiant neuf
    f.serial = gSerial++;
    return f;
}

// ------------------------------------------------------------------ API simulée
namespace api
{
    int TrackFX_GetCount (void* t) { return (int) T (t)->fx.size(); }
    int TrackFX_GetRecCount (void* t) { return (int) T (t)->rec.size(); }
    bool TrackFX_GetFXName (void* t, int fx, char* b, int sz) { auto* f = fxAt (t, fx); if (! f) return false; copyOut (f->renamed.isNotEmpty() ? f->renamed : shownName (f->name), b, sz); return true; }
    bool TrackFX_GetNamedConfigParm (void* t, int fx, const char* p, char* b, int sz)
    {
        auto* f = fxAt (t, fx); if (! f) return false;
        const String k (p);
        if (k == "fx_name") { copyOut (shownName (f->name), b, sz); return true; }
        if (k == "fx_ident") { copyOut ("/plugins/" + f->name.retainCharacters ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ") + ".vst3", b, sz); return true; }
        if (k == "parallel") { copyOut (String (f->parallel), b, sz); return true; }
        return false;
    }
    bool TrackFX_SetNamedConfigParm (void* t, int fx, const char* p, const char* v) { auto* f = fxAt (t, fx); if (! f || String (p) != "parallel") return false; f->parallel = String (v).getIntValue(); return true; }
    bool TrackFX_GetEnabled (void* t, int fx) { auto* f = fxAt (t, fx); return f && f->enabled; }
    void TrackFX_SetEnabled (void* t, int fx, bool e) { if (auto* f = fxAt (t, fx)) f->enabled = e; }
    bool TrackFX_GetOffline (void* t, int fx) { auto* f = fxAt (t, fx); return f && f->offline; }
    void TrackFX_SetOffline (void* t, int fx, bool o) { if (auto* f = fxAt (t, fx)) f->offline = o; }
    bool TrackFX_GetOpen (void* t, int fx) { auto* f = fxAt (t, fx); return f && f->open; }
    void* TrackFX_GetFXGUID (void* t, int fx) { auto* f = fxAt (t, fx); return f ? (void*) &f->guid : nullptr; }
    void guidToString (const void* g, char* dest) { copyOut (*static_cast<const String*> (g), dest, 64); }
    int TrackFX_GetNumParams (void* t, int fx) { auto* f = fxAt (t, fx); return f ? (f->token ? 8 : (int) f->params.size()) : 0; }
    bool TrackFX_GetParamName (void* t, int fx, int p, char* b, int sz)
    {
        auto* f = fxAt (t, fx); if (! f) return false;
        copyOut (f->token ? (p == 0 ? String ("Octopus ID") : "Footswitch " + String (p))
                          : (p < f->paramNames.size() ? f->paramNames[p] : "Param " + String (p)), b, sz);
        return true;
    }
    bool TrackFX_GetFormattedParamValue (void* t, int fx, int p, char* b, int sz)
    {
        auto* f = fxAt (t, fx); if (! f || f->token || p >= (int) f->params.size()) return false;
        copyOut (String (f->params[(size_t) p] * 10.0, 1) + " dB", b, sz); return true;
    }
    double TrackFX_GetParamNormalized (void* t, int fx, int p)
    {
        auto* f = fxAt (t, fx); if (! f) return 0.0;
        if (f->token) return p == 0 ? *f->token : 0.0;
        return p < (int) f->params.size() ? f->params[(size_t) p] : 0.0;
    }
    bool TrackFX_SetParamNormalized (void* t, int fx, int p, double v) { auto* f = fxAt (t, fx); if (! f || f->token || p >= (int) f->params.size()) return false; f->params[(size_t) p] = v; return true; }
    int TrackFX_AddByName (void* t, const char* n, bool rec, int inst)
    {
        const String name (n);
        const bool js = name.startsWith ("JS:NINE HANDS/Routing/") && gResource.getChildFile ("Effects").getChildFile (name.fromFirstOccurrenceOf ("JS:", false, false)).existsAsFile();
        if (! js && ! gInstalled.contains (name)) return -1;
        auto& c = rec ? T (t)->rec : T (t)->fx;
        const int at = inst <= -1000 ? juce::jlimit (0, (int) c.size(), -inst - 1000) : (int) c.size();
        auto f = makeFx (n);
        if (name.contains ("nh_merge"))      // curseurs du JS Merge (valeurs normalisées par défaut)
        {
            f.params = { 0.0, 1.0 };
            for (int l = 0; l < 3; ++l) for (double v : { 60.0 / 72.0, 0.5, 0.0, 0.0, 1.0 }) f.params.push_back (v);
        }
        else if (name.contains ("nh_level")) f.params = { 0.0, 0.0, -120.0, 0.0 };
        else if (js) f.params.clear();
        c.insert (c.begin() + at, f);
        return at;
    }
    bool TrackFX_Delete (void* t, int fx) { auto& c = chainOf (t, fx); if (fx < 0 || fx >= (int) c.size()) return false; c.erase (c.begin() + fx); return true; }
    // comportement de REAPER : l'effet est retiré puis inséré à dest_fx (borné à la taille de la chaîne)
    void TrackFX_CopyToTrack (void* s, int sfx, void* d, int dfx, bool move)
    {
        auto& sc = chainOf (s, sfx);
        if (sfx < 0 || sfx >= (int) sc.size()) return;
        FakeFx f = sc[(size_t) sfx];
        if (move) sc.erase (sc.begin() + sfx); else { f.guid = newGuid(); f.serial = gSerial++; }
        auto& dc = chainOf (d, dfx);
        dfx = juce::jlimit (0, (int) dc.size(), dfx);
        dc.insert (dc.begin() + dfx, f);
    }
    void TrackFX_Show (void* t, int fx, int flag) { if (auto* f = fxAt (t, fx)) f->open = flag == 3; }
    double GetMediaTrackInfo_Value (void* t, const char* p)
    {
        const String k (p);
        if (k == "I_RECARM") return (double) T (t)->recArm;
        if (k == "I_NCHAN") return (double) T (t)->nchan;
        if (k == "IP_TRACKNUMBER") { for (size_t i = 0; i < gTracks.size(); ++i) if (gTracks[i].get() == t) return (double) i + 1; return 0.0; }
        auto it = T (t)->info.find (k);
        if (it != T (t)->info.end()) return it->second;
        return (k == "I_FXEN" || k == "B_MAINSEND" || k == "B_SHOWINTCP" || k == "B_SHOWINMIXER" || k == "D_VOL" || k == "D_WIDTH") ? 1.0 : 0.0;
    }
    // v1.18.118 : envois entre pistes
    int CreateTrackSend (void* t, void* d) { T (t)->sends.push_back ({ T (d), {} }); return (int) T (t)->sends.size() - 1; }
    bool RemoveTrackSend (void* t, int cat, int i)
    {
        if (cat < 0)                                                   // réception i : l'envoi de la piste source
        {
            int k = 0;
            for (auto& x : gTracks) for (size_t j = 0; j < x->sends.size(); ++j) if (x->sends[j].dest == t) { if (k++ == i) { x->sends.erase (x->sends.begin() + (long) j); return true; } }
            return false;
        }
        auto& v = T (t)->sends; if (i < 0 || i >= (int) v.size()) return false; v.erase (v.begin() + i); return true;
    }
    static std::vector<FakeTrack*> receivers (void* t) { std::vector<FakeTrack*> r; for (auto& x : gTracks) for (auto& sd : x->sends) if (sd.dest == t) r.push_back (x.get()); return r; }
    int GetTrackNumSends (void* t, int cat) { return cat == 0 ? (int) T (t)->sends.size() : (cat < 0 ? (int) receivers (t).size() : 0); }
    void* GetSetTrackSendInfo (void* t, int cat, int i, const char* p, void*)
    {
        if (cat < 0) { auto r = receivers (t); return i >= 0 && i < (int) r.size() && String (p) == "P_SRCTRACK" ? (void*) r[(size_t) i] : nullptr; }
        auto& v = T (t)->sends; return i >= 0 && i < (int) v.size() && String (p) == "P_DESTTRACK" ? (void*) v[(size_t) i].dest : nullptr;
    }
    bool SetTrackSendInfo_Value (void* t, int, int i, const char* p, double x) { auto& v = T (t)->sends; if (i < 0 || i >= (int) v.size()) return false; v[(size_t) i].v[String (p)] = x; return true; }
    bool SetMediaTrackInfo_Value (void* t, const char* p, double v) { if (String (p) == "I_NCHAN") { T (t)->nchan = (int) v; return true; } if (String (p) == "I_RECARM") { T (t)->recArm = (int) v; return true; } T (t)->info[String (p)] = v; return true; }
    // v1.18.134 : entrées MIDI de REAPER, réceptions (catégorie -1)
    int GetNumMIDIInputs() { return gMidiInputs.size(); }
    // v1.18.137 : objets des pistes (seulement leur nombre), valeurs des envois
    int CountTrackMediaItems (void* t) { return T (t)->items; }
    void* GetTrackMediaItem (void* t, int i) { return i >= 0 && i < T (t)->items ? (void*) ((char*) t + 1 + i) : nullptr; }
    bool DeleteTrackMediaItem (void* t, void* it) { if (it == nullptr || T (t)->items <= 0) return false; --T (t)->items; return true; }
    void UpdateArrange() {}
    void TrackList_AdjustWindows (bool) {}
    double GetTrackSendInfo_Value (void* t, int cat, int i, const char* p)
    {
        if (cat != 0) return 0.0;
        auto& v = T (t)->sends; if (i < 0 || i >= (int) v.size()) return 0.0;
        auto it = v[(size_t) i].v.find (String (p)); return it != v[(size_t) i].v.end() ? it->second : 0.0;
    }
    bool GetMIDIInputName (int d, char* b, int sz) { if (d < 0 || d >= gMidiInputs.size()) return false; copyOut (gMidiInputs[d], b, sz); return true; }
    bool GetSetMediaTrackInfo_String (void* t, const char* p, char* s, bool set)
    {
        const String k (p);
        if (k.startsWith ("P_EXT:"))                                   // v1.18.134 : données de piste
        {
            auto& e = T (t)->ext[k.substring (6)];
            if (set) e = String::fromUTF8 (s); else copyOut (e, s, 256);
            return true;
        }
        if (k != "P_NAME") return false;
        if (set) T (t)->name = String::fromUTF8 (s); else copyOut (T (t)->name, s, 256);
        return true;
    }
    // v1.18.139 : fenêtre MIDI, noms de CC, bouton
    void* MIDIEditor_GetActive() { return gEdTake != nullptr ? (void*) &gEdOpen : nullptr; }
    void* MIDIEditor_GetTake (void*) { return gEdTake; }
    bool MIDIEditor_OnCommand (void*, int cmd) { gEdCmds.push_back (cmd); return true; }
    FakeItem* itemOf (void* t) { auto* c = (char*) t; return c >= gItem.takes && c < gItem.takes + 8 ? &gItem : c >= gDrum.takes && c < gDrum.takes + 8 ? &gDrum : nullptr; }
    void* GetMediaItemTake_Item (void* t) { return t == gEdTake ? itemOf (t) : nullptr; }
    void* GetMediaItem_Track (void* i) { return ((FakeItem*) i)->track; }
    bool GetSetMediaItemInfo_String (void* i, const char* p, char* b, bool set)
    {
        auto& it = *(FakeItem*) i; const String k (p);
        if (k == "GUID") { if (set) return false; copyOut (it.guid, b, 128); return true; }
        if (! k.startsWith ("P_EXT:")) return false;
        if (set) { it.ext[k] = String::fromUTF8 (b); return true; }
        const auto f = it.ext.find (k); if (f == it.ext.end()) return false;
        copyOut (f->second, b, 2048); return true;
    }
    bool GetItemStateChunk (void* i, char* b, int sz, bool) { copyOut (((FakeItem*) i)->chunk, b, sz); return true; }
    bool SetItemStateChunk (void* i, const char* t, bool)                                             // la prise change d'adresse
    {
        auto& it = *(FakeItem*) i; const bool cur = itemOf (gEdTake) == &it;
        it.chunk = String::fromUTF8 (t); ++it.sets; ++it.takeNo; if (cur) gEdTake = it.takes + (it.takeNo % 8); return true;
    }
    int GetToggleCommandStateEx (int, int c) { return gNative.count (c) ? gNative[c] : gBtn[c]; }
    const char* GetTrackMIDINoteNameEx (void*, void* t, int p, int) { static std::string s; auto& m = gCcNames[T (t)]; auto it = m.find (p); if (it == m.end()) return nullptr; s = it->second.toStdString(); return s.c_str(); }
    bool SetTrackMIDINoteNameEx (void*, void* t, int p, int, const char* n) { ++gNameSets; auto& m = gCcNames[T (t)]; const auto v = String::fromUTF8 (n); if (v.isEmpty()) m.erase (p); else m[p] = v; return true; }
    int AddRemoveReaScript (bool, int section, const char* fn, bool) { const juce::File f (String::fromUTF8 (fn)); return section == 32060 && f.existsAsFile() ? (f.getFileName().contains ("Drum") ? 66212 : f.getFileName().contains ("Piano") ? 66213 : 66211) : 0; }
    const char* ReverseNamedCommandLookup (int c) { return c == 66211 ? "RS7d3c_test" : c == 66212 ? "RS7d3c_drum" : c == 66213 ? "RS7d3c_piano" : nullptr; }
    const char* GetExtState (const char* s, const char* k) { static std::string v; v = gExt[String (s) + "/" + k].toStdString(); return v.c_str(); }
    void SetExtState (const char* s, const char* k, const char* v, bool) { gExt[String (s) + "/" + k] = v; }
    bool SetToggleCommandState (int, int c, int st) { gToggle = st; gBtn[c] = st; return true; }
    void RefreshToolbar2 (int, int) {}
    const char* GetResourcePath() { static std::string s; s = gResource.getFullPathName().toStdString(); return s.c_str(); }
    int GetPlayStateEx (void*) { return gPlayState; }
    bool GetTrackName (void* t, char* b, int sz) { copyOut (T (t)->name, b, sz); return true; }
    bool ValidatePtr2 (void*, void* p, const char*) { if (p != nullptr && p == gEdTake) return true; for (auto& tr : gTracks) if (tr.get() == p) return true; return false; }
    void Undo_BeginBlock2 (void*) { ++gUndoOpen; }
    void Undo_EndBlock2 (void*, const char*, int) { --gUndoOpen; ++gUndoBlocks; }
    void PreventUIRefresh (int c) { gRefresh += c; }
    bool GetTrackStateChunk (void* t, char* b, int sz, bool) { ++gChunkReads; copyOut (trackChunk (*T (t)), b, sz); return true; }
    bool SetTrackStateChunk (void* t, const char* str, bool)
    {
        juce::StringArray e;
        auto* tr = T (t);
        tr->fx.clear();
        if (ChainChunk::extract (String (juce::CharPointer_UTF8 (str)), false, e))
            for (auto& x : e)
            {
                auto f = parseFx (x);
                const bool js = f.name.startsWith ("JS:NINE HANDS/Routing/") && gResource.getChildFile ("Effects").getChildFile (f.name.fromFirstOccurrenceOf ("JS:", false, false)).existsAsFile();
                if (js || gInstalled.contains (f.name)) tr->fx.push_back (f);      // plugin absent : REAPER ne le charge pas
            }
        return true;
    }
    void InsertTrackInProject (void*, int idx, int) { auto t = std::make_unique<FakeTrack>(); t->name = "Track " + String (idx + 1); gTracks.insert (gTracks.begin() + juce::jlimit (0, (int) gTracks.size(), idx), std::move (t)); }
    void DeleteTrack (void* t)
    {
        for (auto& o : gTracks) { auto& v = o->sends; v.erase (std::remove_if (v.begin(), v.end(), [t] (const FakeSend& x) { return x.dest == t; }), v.end()); }
        for (size_t i = 0; i < gTracks.size(); ++i) if (gTracks[i].get() == t) { gTracks.erase (gTracks.begin() + (long) i); return; }
    }
    void* GetTrack (void*, int i) { return i >= 0 && i < (int) gTracks.size() ? gTracks[(size_t) i].get() : nullptr; }
    int CountTracks (void*) { return (int) gTracks.size(); }
    bool EnumInstalledFX (int i, const char** n, const char** id)
    {
        static std::vector<std::string> keep;
        if (i >= gInstalled.size()) return false;
        keep.push_back (gInstalled[i].toStdString()); *n = keep.back().c_str();
        keep.push_back ("/plugins/x.vst3"); *id = keep.back().c_str();
        return true;
    }
    const char* GetAppVersion() { return "7.42/linux-x86_64"; }

    // ---- presets
    static double presetValue (int idx, int p) { return 0.1 + 0.2 * idx + 0.05 * p; }
    int TrackFX_GetPresetIndex (void* t, int fx, int* n) { auto* f = fxAt (t, fx); if (n) *n = f && ! f->token ? kFactoryPresets.size() + kUserPresets.size() : 0; return f ? f->presetIdx : -1; }
    bool TrackFX_SetPresetByIndex (void* t, int fx, int idx)
    {
        auto* f = fxAt (t, fx);
        if (! f || f->token || idx < 0 || idx >= kFactoryPresets.size() + kUserPresets.size()) return false;
        f->presetIdx = idx;
        for (size_t p = 0; p < f->params.size(); ++p) f->params[p] = presetValue (idx, (int) p);
        return true;
    }
    static String nameOf (int idx) { return idx < kFactoryPresets.size() ? kFactoryPresets[idx] : kUserPresets[idx - kFactoryPresets.size()]; }
    bool TrackFX_GetPreset (void* t, int fx, char* b, int sz) { auto* f = fxAt (t, fx); if (! f) return false; copyOut (f->presetIdx >= 0 ? nameOf (f->presetIdx) : String(), b, sz); return f->presetIdx >= 0; }
    bool TrackFX_SetPreset (void* t, int fx, const char* name)
    {
        for (int k = 0; k < kFactoryPresets.size() + kUserPresets.size(); ++k) if (nameOf (k) == String (name)) return TrackFX_SetPresetByIndex (t, fx, k);
        return false;
    }
    bool TrackFX_NavigatePresets (void* t, int fx, int move)
    {
        auto* f = fxAt (t, fx); const int n = kFactoryPresets.size() + kUserPresets.size();
        return f && TrackFX_SetPresetByIndex (t, fx, ((f->presetIdx < 0 ? 0 : f->presetIdx) + move + n) % n);
    }
    void TrackFX_GetUserPresetFilename (void*, int, char* b, int sz) { copyOut (gUserIni.getFullPathName(), b, sz); }
    // paramètre 1 : 4 positions (0..3 par pas de 1) ; paramètre 2 : interrupteur ; paramètre 0 : continu
    bool TrackFX_GetParameterStepSizes (void* t, int fx, int p, double* st, double* sm, double* lg, bool* tog)
    {
        *st = *sm = *lg = 0.0; *tog = false;
        if (auto* f = fxAt (t, fx); f != nullptr && f->paramNames.size() > 0)
        {
            if (p < (int) f->paramStepCount.size() && f->paramStepCount[(size_t) p] == 2) { *tog = true; return true; }
            return false;
        }
        if (p == 1) { *st = 1.0; return true; }
        if (p == 2) { *tog = true; return true; }
        return false;
    }
    // v1.19.0 : valeurs réelles (niveau d'un preset). La sonie « mesurée » dépend du premier effet de la chaîne.
    double TrackFX_GetParam (void* t, int fx, int p, double* mn, double* mx)
    {
        *mn = 0.0; *mx = 1.0;
        auto* f = fxAt (t, fx); if (f == nullptr || p >= (int) f->params.size()) return 0.0;
        if (f->name.contains ("nh_level") && f->params[1] > 0.5)
        {
            for (auto& o : T (t)->fx) if (! o.token && ! o.name.startsWith ("JS:")) { f->params[2] = -30.0 + 20.0 * o.params[0]; break; }
            f->params[3] = 4.0;
        }
        return f->params[(size_t) p];
    }
    bool TrackFX_SetParam (void* t, int fx, int p, double v) { auto* f = fxAt (t, fx); if (f == nullptr || f->token || p >= (int) f->params.size()) return false; f->params[(size_t) p] = v; return true; }
    bool GetLastTouchedFX (int* tr, int* fx, int* pa) { if (gTouchTrack < 0) return false; *tr = gTouchTrack; *fx = gTouchFx; *pa = gTouchParam; return true; }
    double Master_GetTempo() { return gBpm; }
    void SetCurrentBPM (void*, double b, bool) { gBpm = b; }
    double TrackFX_GetParamEx (void* t, int fx, int p, double* mn, double* mx, double* md)
    {
        *mn = 0.0; *mx = p == 1 ? 3.0 : 1.0; *md = *mx * 0.5;
        auto* f = fxAt (t, fx);
        return f && p < (int) f->params.size() ? f->params[(size_t) p] : 0.0;
    }
    // état exact d'un plugin (vst_chunk) : réglages + preset affiché
    String chunkOf (const FakeFx& f)
    {
        String p; for (auto v : f.params) p << String (v, 9) << ",";
        String x;
        if (f.juceXml)                        // comme un plugin JUCE : en-tête, XML, données privées
        {
            x << "VC2!hdr<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<PLUG version=\"1.0." << String (f.serial % 3) << "\" model=\"" << f.state << "\">";
            for (size_t k = 0; k < f.params.size(); ++k) x << "<PARAM id=\"p" << (int) k << "\" value=\"" << String (f.params[k] * 10.0, 6) << "\"/>";
            x << "</PLUG>JUCEPrivateData#SIM#";
        }
        return juce::Base64::toBase64 (x + f.state + "|" + p + "|" + String (f.presetIdx));
    }
}

namespace api
{
    bool TrackFX_GetNamedConfigParm2 (void* t, int fx, const char* p, char* b, int sz)
    {
        auto* f = fxAt (t, fx); if (! f) return false;
        if (String (p) == "vst_chunk")
        {
            ++gStateReads;
            const auto c = chunkOf (*f);
            if ((int) c.getNumBytesAsUTF8() + 1 > sz) return false;     // comme REAPER : tampon trop petit -> faux
            copyOut (c, b, sz); return true;
        }
        return TrackFX_GetNamedConfigParm (t, fx, p, b, sz);
    }
    bool TrackFX_SetNamedConfigParm2 (void* t, int fx, const char* p, const char* v)
    {
        auto* f = fxAt (t, fx); if (! f) return false;
        if (String (p) == "vst_chunk")
        {
            ++gStateSets;
            if (gSlowStateMs > 0) juce::Thread::sleep (gSlowStateMs);   // plugin lourd (capture NAM à recharger)
            juce::MemoryOutputStream mo; juce::Base64::convertFromBase64 (mo, String (v));
            auto parts = juce::StringArray::fromTokens (mo.toString().fromLastOccurrenceOf ("#SIM#", false, false), "|", "");
            f->state = parts[0];
            f->params.clear();
            for (auto& x : juce::StringArray::fromTokens (parts[1], ",", "")) if (x.isNotEmpty()) f->params.push_back (x.getDoubleValue());
            f->presetIdx = parts[2].getIntValue();
            return true;
        }
        return TrackFX_SetNamedConfigParm (t, fx, p, v);
    }
}

// ------------------------------------------------------------------ IReaperHostApplication simulée (même disposition que le SDK)
class FakeHost : public Steinberg::FUnknown
{
public:
    virtual void* PLUGIN_API getReaperApi (Steinberg::CStringA name)
    {
        static std::map<std::string, void*> m {
            #define F(x) { #x, (void*) &api::x }
            { "TrackFX_GetNamedConfigParm", (void*) &api::TrackFX_GetNamedConfigParm2 }, { "TrackFX_SetNamedConfigParm", (void*) &api::TrackFX_SetNamedConfigParm2 },
            F(TrackFX_GetParameterStepSizes), F(TrackFX_GetParamEx), F(TrackFX_GetPresetIndex), F(TrackFX_SetPresetByIndex), F(TrackFX_GetPreset), F(TrackFX_SetPreset), F(TrackFX_NavigatePresets), F(TrackFX_GetUserPresetFilename),
            F(TrackFX_GetCount), F(TrackFX_GetRecCount), F(TrackFX_GetFXName),
            F(TrackFX_GetEnabled), F(TrackFX_SetEnabled), F(TrackFX_GetOffline), F(TrackFX_SetOffline), F(TrackFX_GetOpen), F(TrackFX_GetFXGUID),
            F(guidToString), F(TrackFX_GetNumParams), F(TrackFX_GetParamName), F(TrackFX_GetFormattedParamValue), F(TrackFX_GetParamNormalized),
            F(TrackFX_SetParamNormalized), F(TrackFX_AddByName), F(TrackFX_Delete), F(TrackFX_CopyToTrack), F(TrackFX_Show), F(GetTrackName),
            F(ValidatePtr2), F(Undo_BeginBlock2), F(Undo_EndBlock2), F(PreventUIRefresh), F(GetTrackStateChunk), F(SetTrackStateChunk),
            F(InsertTrackInProject), F(DeleteTrack), F(GetTrack), F(CountTracks), F(EnumInstalledFX), F(GetAppVersion), F(GetMediaTrackInfo_Value), F(GetPlayStateEx), F(SetMediaTrackInfo_Value), F(GetResourcePath), F(GetSetMediaTrackInfo_String),
            F(CreateTrackSend), F(RemoveTrackSend), F(GetTrackNumSends), F(GetSetTrackSendInfo), F(SetTrackSendInfo_Value), F(GetNumMIDIInputs), F(GetMIDIInputName), F(CountTrackMediaItems), F(GetTrackMediaItem), F(DeleteTrackMediaItem), F(UpdateArrange), F(TrackList_AdjustWindows), F(GetTrackSendInfo_Value),
            F(MIDIEditor_GetActive), F(MIDIEditor_GetTake), F(MIDIEditor_OnCommand), F(GetMediaItemTake_Item), F(GetMediaItem_Track), F(GetSetMediaItemInfo_String), F(GetItemStateChunk), F(SetItemStateChunk),
            F(GetTrackMIDINoteNameEx), F(SetTrackMIDINoteNameEx), F(AddRemoveReaScript), F(ReverseNamedCommandLookup), F(GetExtState), F(SetExtState), F(SetToggleCommandState), F(GetToggleCommandStateEx), F(RefreshToolbar2)
            #undef F
        };
        if (gRealParams)
        {
            const String n (name);
            if (n == "TrackFX_GetParam") return (void*) &api::TrackFX_GetParam;
            if (n == "TrackFX_SetParam") return (void*) &api::TrackFX_SetParam;
            if (n == "GetLastTouchedFX") return (void*) &api::GetLastTouchedFX;
            if (n == "Master_GetTempo") return (void*) &api::Master_GetTempo;
            if (n == "SetCurrentBPM") return (void*) &api::SetCurrentBPM;
        }
        auto it = m.find (name);
        return it != m.end() ? it->second : nullptr;
    }
    virtual void* PLUGIN_API getReaperParent (Steinberg::uint32 w) { return w == 1 ? (void*) gParent : (w == 3 ? (void*) &gTracks : nullptr); }
    virtual void* PLUGIN_API reaperExtended (Steinberg::uint32, void*, void*, void*) { return nullptr; }

    Steinberg::tresult PLUGIN_API queryInterface (const Steinberg::TUID iid, void** obj) override
    {
        const Steinberg::TUID mine = INLINE_UID (0x79655E36, 0x77EE4267, 0xA573FEF7, 0x4912C27C);
        if (std::memcmp (iid, mine, sizeof (Steinberg::TUID)) == 0) { *obj = this; ++refs; return Steinberg::kResultOk; }
        *obj = nullptr; return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return (Steinberg::uint32) ++refs; }
    Steinberg::uint32 PLUGIN_API release() override { return (Steinberg::uint32) --refs; }
    int refs = 1;
};

class NotReaper : public Steinberg::FUnknown
{
public:
    Steinberg::tresult PLUGIN_API queryInterface (const Steinberg::TUID, void** obj) override { *obj = nullptr; return Steinberg::kNoInterface; }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }
};

// ------------------------------------------------------------------ tests
static int failures = 0;
static void check (bool ok, const String& what) { std::printf ("%s %s\n", ok ? "  OK  " : "  FAIL", what.toRawUTF8()); if (! ok) ++failures; }
static String rnames (const FakeTrack& t)      // chaîne avec les repères de voies : < = Split, |B |C, > = Merge
{
    juce::StringArray s;
    for (auto& f : t.fx)
    {
        FxInfo fi; fi.name = fi.original = f.name;
        const int r = Routing::roleOf (fi);
        s.add (f.token ? String ("[OCTO]") : r == Routing::split ? String ("<") : r == Routing::pathB ? String ("|B") : r == Routing::pathC ? String ("|C")
               : r == Routing::merge ? String (">") : FxCat::shortName (f.name) + (f.enabled ? "" : "(off)"));
    }
    return s.joinIntoString (" ");
}

static String names (const FakeTrack& t)
{
    juce::StringArray s;
    for (auto& f : t.fx) s.add ((f.token ? String ("[OCTO]") : FxCat::shortName (f.name)) + (f.enabled ? "" : "(off)"));
    return s.joinIntoString (" > ");
}

int main()
{
    // projet : piste 1 "Guitare" = CHROMA > Octopus > Doorn > Holyverb ; piste 2 = ReaEQ
    double token = 0.4242, token2 = 0.7311;
    OctoSettings::setText ("midiInput", {});
    for (auto* n : { "Guitare", "Basse" }) { auto t = std::make_unique<FakeTrack>(); t->name = n; gTracks.push_back (std::move (t)); }
    auto& tr = *gTracks[0];
    tr.fx.push_back (makeFx ("VST3: CHROMA (NINE HANDS | DSP)"));
    auto octo = makeFx ("VST3: Octopus (NINE HANDS | DSP)"); octo.token = &token; octo.renamed = "Mon pedalier"; tr.fx.push_back (octo);
    tr.fx.push_back (makeFx ("VST3: Doorn (NINE HANDS | DSP)"));
    tr.fx.push_back (makeFx ("VST3: Holyverb (NINE HANDS | DSP)"));
    gTracks[1]->fx.push_back (makeFx ("VST3: ReaEQ (Cockos)"));
    gParent = &tr;
    const int octoSerial = tr.fx[1].serial;

    std::printf ("Pont REAPER (API simulée)\n");
    {
        ReaperBridge notReaper ([] { return 0.0; });
        NotReaper nr;
        notReaper.attach (&nr);
        check (! notReaper.ready() && notReaper.statusText().contains ("REAPER"), "hors REAPER : inactif (" + notReaper.statusText() + ")");
    }

    FakeHost host;
    ReaperBridge bridge ([&] { return token; });
    bridge.attach (&host);
    OctopusEngine eng (bridge);
    eng.setDefaultMode (false);                 // v1.18.121 : tests du mode classique (STUDIO) ; le pré-chargé est testé à part
    bool clash = false;
    eng.onTokenClash = [&] { clash = true; };
    eng.refreshNow();
    check (eng.isReady(), "REAPER reconnu, piste trouvée (" + eng.trackName() + ")");
    check (eng.blocks().size() == 3 && eng.chain().getReference (1).isSelf, "Octopus (renommé « Mon pedalier ») retrouvé en 2e position, 3 blocs affichés");
    check (eng.chain().getReference (0).name == "VST3: CHROMA (NINE HANDS | DSP)", "noms lus");

    eng.toggle (eng.blocks()[1]);
    check (! tr.fx[2].enabled && gUndoOpen == 0, "ON/OFF de Doorn (point d'annulation fermé)");
    eng.remove (1);
    check (tr.fx.size() == 4 && tr.fx[1].serial == octoSerial, "Octopus refuse de se supprimer lui-même");

    eng.save (0);
    check (eng.preset (0).entries.size() == 3 && eng.preset (0).selfPos == 1, "1A : 3 effets, Octopus en position 1");

    // réglage modifié + effet rallumé -> 1B
    bridge.setParam (eng.blocks()[2], 0, 0.9);
    eng.toggle (eng.blocks()[1]);
    eng.save (1);
    const int holySerialB = tr.fx[3].serial;
    const int chromaSerial = tr.fx[0].serial;

    eng.load (0);
    check (names (tr) == "CHROMA > [OCTO] > Doorn(off) > Holyverb", "rappel 1A : " + names (tr));
    check (std::abs (tr.fx[3].params[0] - 0.5) < 1e-6, "réglage de Holyverb rendu (0.5)");
    // depuis 1.18.108 : un plugin deja charge mais regle autrement est garde et recoit l'etat du preset (pas de rechargement)
    check (tr.fx[3].serial == holySerialB && tr.fx[0].serial == chromaSerial && tr.fx[2].serial != 0, "Holyverb remis a son reglage sans rechargement ; CHROMA intact");
    check (tr.fx[1].serial == octoSerial && tr.fx[1].renamed == "Mon pedalier", "Octopus jamais recréé ni déplacé");
    check (gTracks.size() == 2 && gRefresh == 0 && gUndoOpen == 0, "piste temporaire supprimée, rafraîchissement et annulation équilibrés");

    eng.load (1);
    check (names (tr) == "CHROMA > [OCTO] > Doorn > Holyverb" && std::abs (tr.fx[3].params[0] - 0.9) < 1e-6, "rappel 1B : " + names (tr));

    // structure différente : on vide et on reconstruit
    eng.remove (eng.blocks()[0]);
    eng.addFx ({ "VST3: Pipeline (NINE HANDS | DSP)", "" }, 99);
    eng.addFx ({ "VST3: ReaEQ (Cockos)", "" }, 0);
    check (names (tr) == "[OCTO] > ReaEQ > Doorn > Holyverb > Pipeline", "ajout devant le 1er bloc / à la fin : " + names (tr));
    eng.moveBlock (eng.blocks()[3], 1);
    check (names (tr) == "[OCTO] > ReaEQ > Pipeline > Doorn > Holyverb", "déplacement de Pipeline en 2e bloc : " + names (tr));
    eng.moveBlock (eng.blocks()[0], 2);
    check (names (tr) == "[OCTO] > Pipeline > Doorn > ReaEQ > Holyverb", "déplacement de ReaEQ après Doorn : " + names (tr));
    eng.moveBlock (eng.blocks()[0], 99);
    check (names (tr) == "[OCTO] > Doorn > ReaEQ > Holyverb > Pipeline", "déplacement de Pipeline à la fin : " + names (tr));
    // piste armée : seulement celle d'Octopus compte
    {
        eng.refreshNow(); const bool idle = eng.recState() == 0;
        gTracks.back()->recArm = gTracks.back().get() != &tr ? 1 : 0; gPlayState = 5; eng.refreshNow();
        const bool other = eng.recState() == 0;
        tr.recArm = 1; gPlayState = 1; eng.refreshNow(); const bool armed = eng.recState() == 1;
        gPlayState = 5; eng.refreshNow(); const bool recording = eng.recState() == 2;
        tr.recArm = 0; gPlayState = 0; for (auto& t : gTracks) t->recArm = 0; eng.refreshNow();
        check (idle && other && armed && recording && eng.recState() == 0, "piste armée (clignote) / en enregistrement (fixe), autres pistes ignorées");
    }
    eng.addFx ({ "VST3: Inexistant (X)", "" }, 0);
    check (eng.message().contains ("could not"), "plugin introuvable signalé : " + eng.message());

    eng.load (0);
    check (names (tr) == "CHROMA > [OCTO] > Doorn(off) > Holyverb" && tr.fx[1].serial == octoSerial, "rappel 1A après changement de structure : " + names (tr));

    // preset contenant un plugin désinstallé
    gInstalled.removeString ("VST3: Doorn (NINE HANDS | DSP)");
    eng.remove (eng.blocks()[1]);                               // Doorn retiré de la piste : le preset doit le recharger (1.18.108 garde les plugins déjà présents)
    eng.load (1);
    check (names (tr) == "CHROMA > [OCTO] > Holyverb" && eng.message().contains ("Doorn"), "plugin manquant : les autres à leur place, message : " + eng.message());
    gInstalled.add ("VST3: Doorn (NINE HANDS | DSP)");

    // parallèle, fenêtre, paramètres
    eng.load (1);
    eng.setParallel (eng.blocks()[2], true);
    check (tr.fx[3].parallel == 1, "Holyverb en parallèle");
    eng.openWindow (eng.blocks()[0], true);
    check (tr.fx[0].open && eng.chain().getReference (0).open, "fenêtre de CHROMA ouverte");
    check (bridge.paramText (eng.blocks()[1], 0) == "5.0 dB" && bridge.paramName (eng.blocks()[1], 1) == "Param 1", "paramètres lus (nom, valeur affichée)");

    // effets installés : instruments listés (filtrés à l'écran), Octopus exclu
    const auto& inst = eng.installedList();
    bool hasOcto = false; for (auto& f : inst) hasOcto = hasOcto || f.name.contains ("Octopus");
    check (inst.size() == 6 && ! hasOcto, "liste des plugins installés (Octopus exclu)");

    // piste dupliquée : deux Octopus avec le même jeton
    auto twin = tr.fx[1]; twin.serial = gSerial++; twin.guid = newGuid();
    tr.fx.push_back (twin);
    eng.refreshNow();
    check (clash, "deux Octopus au même jeton : détecté (nouveau jeton demandé)");
    tr.fx.back().token = &token2;
    clash = false; eng.refreshNow();
    check (! clash && eng.chain().getReference (1).isSelf && ! eng.chain().getReference (4).isSelf, "jetons différents : chaque Octopus se reconnaît");
    tr.fx.pop_back();

    // Octopus dans les effets d'entrée (enregistrement)
    {
        auto o = tr.fx[1];
        tr.fx.erase (tr.fx.begin() + 1);
        tr.rec.push_back (makeFx ("VST3: CHROMA (NINE HANDS | DSP)"));
        tr.rec.push_back (o);
        eng.refreshNow();
        check (eng.isReady() && bridge.isInputChain() && eng.blocks().size() == 1, "Octopus dans les effets d'entrée : pilote cette chaîne-là");
        eng.save (5);
        eng.toggle (eng.blocks()[0]);
        eng.load (5);
        check (tr.rec.size() == 2 && tr.rec[0].enabled && tr.rec[1].token != nullptr && tr.fx.size() == 3, "preset dans les effets d'entrée (chaîne normale intacte)");
    }

    // ---- presets d'un plugin (liste usine + utilisateur, état exact rétabli après la lecture des noms)
    {
        tr.fx.clear(); tr.rec.clear();
        auto o = makeFx ("VST3: Octopus (NINE HANDS | DSP)"); o.token = &token; tr.fx.push_back (o);
        gInstalled.addIfNotAlreadyThere ("VST3: Holyverb (NINE HANDS | DSP)");
        eng.refreshNow();
        juce::Array<InstalledFx> several;
        for (auto* n : { "VST3: Holyverb (NINE HANDS | DSP)", "VST3: Inexistant (X)", "VST3: ReaEQ (Cockos)", "VST3: Doorn (NINE HANDS | DSP)" }) several.add ({ n, "" });
        eng.addFxList (several, 0);
        check (names (tr) == "[OCTO] > Holyverb > ReaEQ > Doorn" && gUndoOpen == 0, "ajout de plusieurs effets d'un coup, dans l'ordre (le plugin absent est signalé) : " + names (tr));
        gUserIni = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("vst3-Holyverb.ini");
        gUserIni.replaceWithText ("[General]\nNbPresets=1\n\n[Preset0]\nData=00\nName=My lead\nLen=1\n");
        auto& holy = tr.fx[1];
        holy.params = { 0.33, 0.44, 0.55 }; holy.presetIdx = -1;                 // réglages modifiés à la main
        const auto pr = bridge.presets (eng.blocks()[0], true);
        check (pr.names.joinIntoString (",") == "Default,Bright,Dark,My lead" && ! pr.user[0] && pr.user[3], "noms des presets lus (usine + utilisateur) : " + pr.names.joinIntoString (", "));
        check (std::abs (holy.params[0] - 0.33) < 1e-9 && std::abs (holy.params[2] - 0.55) < 1e-9 && holy.presetIdx == -1, "réglages du plugin rétablis exactement après la lecture des noms");
        bridge.loadPreset (eng.blocks()[0], 2, "Dark");
        check (holy.presetIdx == 2 && std::abs (holy.params[0] - api::presetValue (2, 0)) < 1e-9 && bridge.presetName (eng.blocks()[0]) == "Dark", "preset « Dark » chargé");
        bridge.stepPreset (eng.blocks()[0], 1);
        check (bridge.presetName (eng.blocks()[0]) == "My lead", "preset suivant : My lead");
        gUserIni.deleteFile();
        const int hb = eng.blocks()[0];
        check (bridge.paramSteps (hb, 0) == 0 && bridge.paramSteps (hb, 1) == 4 && bridge.paramSteps (hb, 2) == 2,
               "paramètres à crans : continu / 4 positions / interrupteur");
        // preset utilisateur d'Octopus : état exact du plugin lu puis rétabli
        holy.params = { 0.12, 0.34, 0.56 }; holy.presetIdx = -1;
        String key, data;
        const bool got = bridge.getFxState (hb, key, data);
        holy.params = { 0.9, 0.9, 0.9 }; holy.presetIdx = 1;
        const bool set = bridge.setFxState (hb, key, data);
        check (got && set && key == "vst_chunk" && std::abs (holy.params[0] - 0.12) < 1e-9 && std::abs (holy.params[2] - 0.56) < 1e-9 && holy.presetIdx == -1,
               "preset utilisateur d'Octopus : état du plugin lu (" + key + ") puis rétabli");
        // v1.18.112 : état plus gros que le premier tampon (capture NAM d'Ampire : plusieurs centaines de Ko)
        const auto oldState = holy.state;
        holy.state = String::repeatedString ("NAM-capture-", 40000);
        String k2, d2;
        const bool big = bridge.getFxState (hb, k2, d2);
        check (big && k2 == "vst_chunk" && d2.length() > 400000, "état de plugin de " + String (d2.length() / 1024) + " Ko lu en entier (tampon agrandi)");
        holy.state = oldState;
    }

    // ---- Eight Echo en STOMP : le footswitch coupe la pédale avec son propre interrupteur « Effect On »
    //      (les répétitions continuent grâce au Carryover), jamais avec le bypass de REAPER (queue coupée net)
    {
        tr.fx.clear(); tr.rec.clear();
        auto o = makeFx ("VST3: Octopus (NINE HANDS | DSP)"); o.token = &token; tr.fx.push_back (o);
        auto ee = makeFx ("VST3: Eight Echo (NINE HANDS | DSP)");
        // liste réelle vue par l'hôte (Eight Echo 1.8.3), puis les paramètres ajoutés par REAPER
        ee.paramNames = { "E.Level", "Mix", "Feedback", "Time", "Mode", "Effect On", "Footswitch (hold)", "Tap / Loop Stop",
                          "Twist / Loop Clear", "Carryover", "Stereo Mode", "Tap Division", "Long Delay (x2)", "Direct Mute",
                          "Host Sync", "Expression", "Exp > E.Level", "Exp > Feedback", "Exp > Time", "Bypass", "Program",
                          "Bypass", "Wet", "Delta" };
        ee.paramStepCount = { 0, 0, 0, 0, 11, 2, 2, 2, 2, 2, 3, 7, 2, 2, 2, 0, 2, 2, 2, 2, 26, 2, 0, 2 };
        ee.params.assign ((size_t) ee.paramNames.size(), 0.0);
        ee.params[5] = 1.0; ee.params[9] = 1.0;                    // Effect On, Carryover
        tr.fx.push_back (ee);
        auto hv = makeFx ("VST3: Holyverb (NINE HANDS | DSP)"); tr.fx.push_back (hv);   // reverb ajoutée après le delay
        eng.refreshNow();
        const int eb = eng.blocks()[0];
        bool inv = true;
        check (eng.pedalBypassParam (eb, inv) == 5 && ! inv && eng.usesPedalBypass (eb), "Eight Echo : interrupteur de la pédale trouvé (Effect On)");
        eng.setMode (OctopusEngine::stompMode);
        eng.toggleAssign (0, tr.fx[1].guid);
        eng.press (0);
        check (tr.fx[1].enabled && tr.fx[1].params[5] < 0.5, "STOMP A : Eight Echo coupé par son interrupteur (REAPER le laisse tourner : la queue continue)");
        eng.refreshNow();
        check (! eng.fsLit (0), "STOMP A éteint à l'écran");
        eng.press (0);
        check (tr.fx[1].enabled && tr.fx[1].params[5] > 0.5, "STOMP A : Eight Echo rallumé");
        eng.refreshNow();
        check (eng.fsLit (0), "STOMP A allumé à l'écran");
        eng.setMode (OctopusEngine::presetMode);

        // Freeze Shimmer : son interrupteur s'appelle « Engage » ; ancien projet où le bypass du format VST3 est resté allumé
        auto fz = makeFx ("VST3: Freeze Shimmer (Nine Hands DSP)");
        fz.paramNames = { "DRY", "EFFECT", "Freeze (footswitch)", "Engage", "MIDI Channel", "Bypass", "Program", "Bypass", "Wet", "Delta" };
        fz.paramStepCount = { 0, 0, 2, 2, 17, 2, 6, 2, 0, 2 };
        fz.params = { 0.5, 0.5, 0.0, 1.0, 0.0, 1.0, 0.0, 0.0, 1.0, 0.0 };
        tr.fx.push_back (fz);
        eng.refreshNow();
        const int fi = eng.blocks()[eng.blocks().size() - 1];
        auto& q = tr.fx.back().params;
        bool in2 = true;
        check (eng.pedalBypassParam (fi, in2) == 3 && ! in2 && eng.usesPedalBypass (fi), "Freeze Shimmer : interrupteur de la pédale trouvé (Engage)");
        check (! eng.chain().getReference (fi).enabled, "Freeze Shimmer : bypass VST3 resté allumé, bloc affiché OFF");
        eng.toggle (fi);
        check (q[3] > 0.5 && q[5] < 0.5 && eng.chain().getReference (fi).enabled, "Freeze Shimmer rallumé : bypass VST3 remis à zéro, bloc affiché ON");
        eng.toggle (fi);
        check (q[3] < 0.5 && q[5] < 0.5 && tr.fx.back().enabled && ! eng.chain().getReference (fi).enabled, "Freeze Shimmer coupé par Engage : REAPER le laisse tourner, la reverb s'éteint seule");
        eng.toggle (fi);
    }

    // la piste disparaît (supprimée) : plus prêt, pas de plantage
    gParent = nullptr;
    eng.refreshNow();
    check (! eng.isReady(), "piste absente : " + eng.statusText());

    // voies parallèles (split / merge)
    {
        gResource = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("octo_sim_reaper");
        gResource.deleteRecursively(); gResource.createDirectory();
        gParent = &tr;
        eng.setMode (OctopusEngine::presetMode);
        tr.fx.clear(); tr.rec.clear(); tr.nchan = 2;
        auto o = makeFx ("VST3: Octopus (NINE HANDS | DSP)"); o.token = &token; tr.fx.push_back (o);
        for (auto* n : { "VST3: Doorn (NINE HANDS | DSP)", "VST3: Pipeline (NINE HANDS | DSP)", "VST3: Holyverb (NINE HANDS | DSP)" }) tr.fx.push_back (makeFx (n));
        eng.refreshNow();
        const bool okSplit = eng.split (eng.blocks()[0]);
        check (okSplit && rnames (tr) == "[OCTO] < Doorn |B > Pipeline Holyverb" && tr.nchan == 8
               && gResource.getChildFile ("Effects/NINE HANDS/Routing/nh_merge.jsfx").existsAsFile(),
               "split : Doorn en voie A, voie B vide, piste à 8 canaux, effets JS écrits : " + rnames (tr));
        check (eng.groups().size() == 1 && eng.groups()[0].lanes.size() == 2 && eng.groups()[0].lanes[1].isEmpty()
               && tr.fx[4].params[(size_t) Routing::laneParam (1, Routing::mixPresent)] < 0.5, "groupe lu : 2 voies, voie B vide et muette");
        eng.addFx ({ "VST3: Holyverb (NINE HANDS | DSP)", "" }, eng.laneEndBlock (0, 1));
        check (rnames (tr) == "[OCTO] < Doorn |B Holyverb > Pipeline Holyverb" && eng.laneAt (4) == 1
               && tr.fx[5].params[(size_t) Routing::laneParam (1, Routing::mixPresent)] > 0.5, "ajout au bout de la voie B (la voie n'est plus muette) : " + rnames (tr));
        eng.setMix (0, 1, Routing::mixLevel, -6.0);
        eng.setMix (0, 0, Routing::mixPan, -30.0);
        check (std::abs (eng.mixValue (0, 1, Routing::mixLevel) + 6.0) < 0.05 && std::abs (eng.mixValue (0, 0, Routing::mixPan) + 30.0) < 0.5, "mixeur : niveau B -6 dB, pan A L30");
        eng.toggle (eng.groups()[0].split);
        check (! eng.groups()[0].on && tr.fx[5].params[(size_t) Routing::pGroupOn] < 0.5 && tr.fx[2].enabled, "groupe coupé : signal sec (curseur Group), les blocs gardent leur état");
        eng.toggle (eng.groups()[0].split);
        check (eng.groups()[0].on, "groupe rallumé");
        eng.addPath (0, eng.blocks()[eng.blocks().size() - 2]);      // Pipeline glissé sous la voie B -> voie C
        check (rnames (tr) == "[OCTO] < Doorn |B Holyverb |C Pipeline > Holyverb" && eng.groups()[0].lanes.size() == 3
               && tr.fx[7].params[(size_t) Routing::pPaths] > 0.5, "voie C avec Pipeline : " + rnames (tr));
        eng.moveBlock (eng.groups()[0].lanes[2][0], eng.blocks().indexOf (eng.groups()[0].lanes[1][0]));
        check (rnames (tr) == "[OCTO] < Doorn |B Pipeline Holyverb |C > Holyverb", "Pipeline déplacé dans la voie B : " + rnames (tr));
        eng.toggleAssign (1, eng.swapKeyOf (0));
        eng.setMode (OctopusEngine::stompMode);
        eng.press (1);
        const bool soloA = eng.soloLane (0) == 0;
        eng.press (1);
        const bool soloB = eng.soloLane (0) == 1;
        eng.press (1);
        check (soloA && soloB && eng.soloLane (0) == 0, "footswitch B : A -> B -> A (voie C vide sautée, voies coupées dans Merge)");
        eng.selectLane (0, 1);
        const bool selB = eng.soloLane (0) == 1;
        eng.selectLane (0, 2);                                           // voie C vide : ignorée
        check (selB && eng.soloLane (0) == 1, "lettre B cliquée : voie B seule (voie vide ignorée)");
        eng.selectLane (0, 0);
        eng.setMode (OctopusEngine::presetMode);
        eng.save (20);
        eng.unsplit (0);
        check (rnames (tr) == "[OCTO] Doorn Pipeline Holyverb Holyverb" && eng.groups().empty(), "voies remises en série : " + rnames (tr));
        eng.load (20);
        check (rnames (tr) == "[OCTO] < Doorn |B Pipeline Holyverb |C > Holyverb" && eng.groups().size() == 1 && eng.groups()[0].lanes.size() == 3,
               "preset rappelé : groupe à 3 voies rétabli : " + rnames (tr));
        check (eng.isAssigned (1, eng.swapKeyOf (0)) && eng.soloLane (0) == 0, "preset rappelé : footswitch A/B et voie choisie gardés");
        eng.toggleAssign (1, eng.swapKeyOf (0));
        eng.removePath (0, 0);
        check (rnames (tr) == "[OCTO] < Pipeline Holyverb |B > Holyverb" && eng.groups()[0].lanes.size() == 2 && eng.groups()[0].lanes[1].isEmpty(),
               "voie A retirée : B devient A, C (vide) devient B : " + rnames (tr));
        eng.removePath (0, 1);
        check (rnames (tr) == "[OCTO] Pipeline Holyverb Holyverb" && eng.groups().empty(), "dernière voie retirée : le groupe disparaît : " + rnames (tr));
        eng.split (eng.blocks()[2], eng.blocks()[0]);                  // Pipeline glissé sous le 2e Holyverb
        check (rnames (tr) == "[OCTO] Holyverb < Holyverb |B Pipeline >", "glisser un bloc sous un autre : split avec ce bloc en voie B : " + rnames (tr));
        eng.toggleFold (0);
        check (eng.isFolded (0) && eng.blockName (eng.groups()[0].split) == "Holyverb || Pipeline", "groupe replié : " + eng.blockName (eng.groups()[0].split));
        gParent = nullptr;
    }

    // ---- rappels entre chaînes différentes (v1.18.120 : sans réserve de plugins)
    {
        gParent = &tr;
        tr.fx.clear(); tr.rec.clear();
        auto o = makeFx ("VST3: Octopus (NINE HANDS | DSP)"); o.token = &token; tr.fx.push_back (o);
        // aléatoire : 4 presets de chaînes très différentes, 300 rappels : chaîne et ON / OFF toujours exacts
        {
            const char* pool[] = { "VST3: Doorn (NINE HANDS | DSP)", "VST3: Holyverb (NINE HANDS | DSP)", "VST3: Pipeline (NINE HANDS | DSP)",
                                   "VST3: ReaEQ (Cockos)", "VST3: CHROMA (NINE HANDS | DSP)" };
            juce::Random rnd (42);
            std::vector<String> want (4);
            for (int k = 0; k < 4; ++k)
            {
                tr.fx.erase (tr.fx.begin() + 1, tr.fx.end());
                const int n = 1 + rnd.nextInt (4);
                for (int m = 0; m < n; ++m)
                {
                    auto f = makeFx (pool[rnd.nextInt (5)]);
                    f.params = { rnd.nextInt (3) * 0.3, 0.5, 0.5 };
                    f.enabled = rnd.nextBool();
                    tr.fx.push_back (f);
                }
                eng.refreshNow(); eng.save (20 + k);
                want[(size_t) k] = names (tr);
                for (auto& f : tr.fx) want[(size_t) k] << "|" << String (f.params[0], 2);
            }
            int bad = 0, loads = 0; size_t maxTracks = gTracks.size();
            for (int step = 0; step < 300; ++step)
            {
                const int k = rnd.nextInt (4);
                eng.load (20 + k); ++loads;
                String got = names (tr);
                for (auto& f : tr.fx) got << "|" << String (f.params[0], 2);
                if (got != want[(size_t) k]) { if (++bad < 4) std::printf ("    attendu %s\n    obtenu  %s\n", want[(size_t) k].toRawUTF8(), got.toRawUTF8()); }
                maxTracks = std::max (maxTracks, gTracks.size());
            }
            check (bad == 0 && maxTracks == gTracks.size(), "300 rappels au hasard entre 4 chaînes différentes : " + String (bad) + " écart");
        }
        gParent = nullptr;
    }

    // ---- v1.18.113 : son baissé seulement quand le changement touche aux plugins (pas pour un simple ON / OFF)
    {
        gParent = &tr;
        tr.fx.clear(); tr.rec.clear();
        auto o = makeFx ("VST3: Octopus (NINE HANDS | DSP)"); o.token = &token; tr.fx.push_back (o);
        tr.fx.push_back (makeFx ("VST3: Doorn (NINE HANDS | DSP)"));
        tr.fx.push_back (makeFx ("VST3: Pipeline (NINE HANDS | DSP)"));
        eng.refreshNow(); eng.save (30);
        tr.fx[1].enabled = false; eng.refreshNow(); eng.save (31);
        tr.fx[2].params = { 0.7, 0.5, 0.5 }; eng.refreshNow(); eng.save (32);
        tr.fx[2].state = "otherCapture"; eng.refreshNow(); eng.save (33);
        int quietOn = 0, quietOff = 0;
        eng.onQuiet = [&] (bool on) { (on ? quietOn : quietOff)++; };
        eng.load (30);
        quietOn = quietOff = 0;
        eng.load (31);                                              // 30 -> 31 : Doorn coupé, rien d'autre
        const bool silentSwitch = quietOn == 0;
        eng.load (32);                                              // 31 -> 32 : potards seulement (v1.18.114 : tournés, sans fondu)
        const bool silentKnobs = quietOn == 0;
        eng.load (33);                                              // autre capture : état complet
        check (silentSwitch && silentKnobs && quietOn == 1 && quietOff == 1, "son baissé seulement quand un plugin reçoit un état complet ou est chargé (ON / OFF, potards : jamais)");
        eng.onQuiet = nullptr;
        gParent = nullptr;
    }

    // ---- v1.18.143 : presets enregistrés quand Octopus coupait Freeze Shimmer par le bypass du format VST3
    {
        gParent = &tr;
        tr.fx.clear(); tr.rec.clear();
        auto o = makeFx ("VST3: Octopus (Nine Hands DSP)"); o.token = &token; tr.fx.push_back (o);
        tr.fx.push_back (makeFx ("VST3: Doorn (Nine Hands DSP)"));
        auto fz = makeFx ("VST3: Freeze Shimmer (Nine Hands DSP)");
        fz.paramNames = { "DRY", "EFFECT", "Freeze (footswitch)", "Engage", "MIDI Channel", "Bypass", "Program", "Bypass", "Wet", "Delta" };
        fz.paramStepCount = { 0, 0, 2, 2, 17, 2, 6, 2, 0, 2 };
        fz.params = { 0.5, 0.5, 0.0, 1.0, 0.0, 0.0, 0.0 };
        fz.juceXml = true;
        tr.fx.push_back (fz);
        eng.refreshNow(); eng.save (34);                            // allumé
        tr.fx[2].params = { 0.5, 0.7, 0.0, 1.0, 0.0, 1.0, 0.0 };   // éteint à l'ancienne (Bypass du format VST3), autre dosage
        eng.refreshNow(); eng.save (35);
        String got;
        for (int k : { 34, 35, 34, 35, 34 })
        {
            eng.load (k); eng.refreshNow();
            const auto& q = tr.fx[2].params;
            const bool on = k == 34, ok = tr.fx[2].enabled && (q[3] > 0.5) == on && q[5] < 0.5 && eng.chain().getReference (2).enabled == on
                                          && std::abs (q[1] - (on ? 0.5 : 0.7)) < 1e-6;
            got << (ok ? "" : " [" + String (k) + " : Engage " + String (q[3]) + " Bypass " + String (q[5]) + " Effect " + String (q[1]) + "]");
        }
        check (got.isEmpty(), "anciens presets de Freeze Shimmer : ON / OFF par Engage, bypass VST3 toujours à zéro" + got);
        gParent = nullptr;
    }

    // ---- v1.18.114 : voies parallèles (REAPER nomme les JS par leur description) et potards tournés au lieu de recharger
    {
        gParent = &tr;
        eng.setMode (OctopusEngine::presetMode);
        tr.fx.clear(); tr.rec.clear(); tr.nchan = 2;
        auto o = makeFx ("VST3: Octopus (NINE HANDS | DSP)"); o.token = &token; tr.fx.push_back (o);
        for (auto* n : { "VST3: Doorn (NINE HANDS | DSP)", "VST3: ReaEQ (Cockos)", "VST3: Pipeline (NINE HANDS | DSP)", "VST3: Holyverb (NINE HANDS | DSP)" }) tr.fx.push_back (makeFx (n));
        tr.fx[3].state = "capA";
        eng.refreshNow();
        eng.split (eng.blocks()[1]);                                   // ReaEQ en voie A
        eng.addFx ({ "VST3: Pipeline (NINE HANDS | DSP)", "" }, eng.laneEndBlock (0, 0));   // Pipeline après ReaEQ, voie A
        eng.addFx ({ "VST3: Pipeline (NINE HANDS | DSP)", "" }, eng.laneEndBlock (0, 1));   // Pipeline en voie B
        // l'ancien Pipeline (hors voies) est retiré : chaîne type « 1A » de l'utilisateur
        for (size_t k = 0; k < tr.fx.size(); ++k) if (tr.fx[k].name.contains ("Pipeline") && tr.fx[k].state == "capA") { tr.fx.erase (tr.fx.begin() + (long) k); break; }
        eng.refreshNow();
        String js; for (auto& f : eng.chain()) if (f.original.startsWith ("JS")) js << f.original << ";";
        check (js.contains ("JS: Nine Hands Split") && rnames (tr) == "[OCTO] Doorn < ReaEQ Pipeline |B Pipeline > Holyverb",
               "chaîne à voies, JS nommés comme dans REAPER (" + js + ") : " + rnames (tr));
        // états de la taille de ceux d'Ampire (capture NAM intégrée, ~240 Ko par bloc)
        const String capA = "capA" + String::repeatedString ("Zq9+", 45000), capB = "capB" + String::repeatedString ("Wk3/", 45000),
                     capZ = "capZ" + String::repeatedString ("Pm7x", 45000);
        auto pipes = [&] { juce::Array<int> r; for (int k = 0; k < (int) tr.fx.size(); ++k) if (tr.fx[(size_t) k].name.contains ("Pipeline")) r.add (k); return r; };
        tr.fx[(size_t) pipes()[0]].state = capA; tr.fx[(size_t) pipes()[0]].params = { 0.66, 0.5, 0.5 };
        tr.fx[(size_t) pipes()[1]].state = capB; tr.fx[(size_t) pipes()[1]].params = { 0.4, 0.5, 0.5 };
        eng.refreshNow(); eng.save (40);                               // « 1A »
        // « 1B » : sans ReaEQ, autres potards (Bass 6.6 -> 5.0...) sur les deux Pipeline et sur Doorn, mêmes captures
        for (size_t k = 0; k < tr.fx.size(); ++k) if (tr.fx[k].name.contains ("ReaEQ")) { tr.fx.erase (tr.fx.begin() + (long) k); break; }
        tr.fx[(size_t) pipes()[0]].params = { 0.5, 0.2, 0.5 };
        tr.fx[(size_t) pipes()[1]].params = { 0.1, 0.5, 0.9 };
        tr.fx[1].params = { 0.5, 0.8, 0.5 };
        eng.refreshNow(); eng.save (41);
        // « 1C » : même chaîne que 1B, autre capture sur la voie A (état complet obligatoire)
        tr.fx[(size_t) pipes()[0]].state = capZ;
        eng.refreshNow(); eng.save (42);
        auto look = [&] { String s = rnames (tr); for (auto& f : tr.fx) if (! f.token && ! f.name.startsWith ("JS")) s << "|" << f.state << ":" << String (f.params[0], 2) << "," << String (f.params[1], 2) << "," << String (f.params[2], 2); return s; };
        eng.load (40); const auto want40 = look();
        eng.load (41); const auto want41 = look();
        eng.load (40);
        std::vector<int> serials; for (auto& f : tr.fx) serials.push_back (f.serial);
        gStateSets = 0; gChunkReads = 0; gStateReads = 0;
        eng.load (41);
        const int stateReads41 = gStateReads;
        const bool fast41 = gStateSets == 0 && look() == want41;
        const int reads41 = gChunkReads; const auto msg41 = eng.message();
        gStateSets = 0; gChunkReads = 0;
        eng.load (40);
        bool sameInst = true; for (auto& f : tr.fx) { bool found = false; for (auto s : serials) found |= s == f.serial; sameInst &= found || f.name.contains ("ReaEQ"); }
        check (fast41 && gStateSets == 0 && look() == want40 && sameInst && ! msg41.contains ("state") && ! eng.message().contains ("state"),
               "1A <-> 1B (voies, une pédale en plus) : potards tournés, aucun état rechargé, mêmes exemplaires (" + msg41 + ")");
        {
            double worst = 0.0;
            const int keepReads = gChunkReads;
            for (int k = 0; k < 6; ++k)
            {
                const double t0 = juce::Time::getMillisecondCounterHiRes();
                eng.load (k % 2 == 0 ? 41 : 40);
                worst = std::max (worst, juce::Time::getMillisecondCounterHiRes() - t0);
            }
            gChunkReads = keepReads;
            check (worst < 25.0, "1A <-> 1B avec des blocs de 240 Ko : " + String (worst, 1) + " ms au pire (" + eng.message() + ")");
        }
        check (reads41 == 0 && gChunkReads <= 1, "chaîne à voies : la piste n'est plus relue en entier (" + String (reads41) + " / " + String (gChunkReads) + ")");
        check (stateReads41 == 0, "1.18.115 : capture déjà connue, aucun état de plugin relu avant de tourner les potards (" + String (stateReads41) + ")");
        check (msg41.contains ("knobs") || msg41.contains (" ms"), "ligne d'état avec le détail du temps : " + msg41);
        // fenêtre du plugin ouverte : son état n'est plus considéré comme connu (on a pu y changer de capture)
        for (auto& f : tr.fx) if (f.name.contains ("Pipeline")) f.open = true;
        eng.refreshNow();
        for (auto& f : tr.fx) f.open = false;
        eng.refreshNow();
        gStateReads = 0; eng.load (41);
        const int readsAfterOpen = gStateReads;
        eng.load (40);
        check (readsAfterOpen >= 2 && look() == want40, "après ouverture de leur fenêtre : états relus avant de tourner les potards (" + String (readsAfterOpen) + ")");
        gStateSets = 0;
        eng.load (42);
        eng.load (41);
        check (gStateSets >= 2 && look() == want41, "autre capture : état complet appliqué (" + String (gStateSets) + "), retour exact : " + eng.message());
        // v1.18.116 : 1D = 1B avec les captures échangées entre les voies : chaque exemplaire qui a déjà la bonne capture
        // est déplacé d'une voie à l'autre, seuls ses potards changent (aucun réglage complet)
        eng.load (41);
        {
            auto pp = pipes();
            for (auto k : pp) tr.fx[(size_t) k].open = true;
            eng.refreshNow();
            for (auto k : pp) tr.fx[(size_t) k].open = false;
            tr.fx[(size_t) pp[0]].state = capB; tr.fx[(size_t) pp[0]].params = { 0.31, 0.5, 0.5 };
            tr.fx[(size_t) pp[1]].state = capA; tr.fx[(size_t) pp[1]].params = { 0.77, 0.5, 0.5 };
            eng.refreshNow(); eng.save (43);
        }
        const auto want43 = look();
        eng.load (40); eng.load (43); eng.load (40);
        gStateSets = 0;
        eng.load (43);
        const bool swap43 = gStateSets == 0 && look() == want43;
        const auto msg43 = eng.message();
        eng.load (40);
        check (swap43 && gStateSets == 0 && look() == want40, "captures échangées entre les voies : exemplaires déplacés, potards seulement (" + msg43 + ")");

        // même chaîne (1B / 1D), captures échangées : chemin général, exemplaires déplacés
        eng.load (41); eng.load (43); eng.load (41);
        gStateSets = 0;
        eng.load (43);
        const bool same43 = gStateSets == 0 && look() == want43;
        eng.load (41);
        check (same43 && gStateSets == 0 && look() == want41, "même chaîne, captures échangées entre les voies : potards seulement (" + String (gStateSets) + ")");

        // bibliothèque relue (redémarrage) : potards et états gardés avec les presets
        const auto bt = eng.banksTree();
        bool hasParams = false; for (auto pr : bt) for (auto f : pr) hasParams |= f.hasProperty ("params");
        check (hasParams, "potards enregistrés dans la bibliothèque des presets");
        // bibliothèque d'avant la 1.18.114 (sans potards) : le 1er passage règle par l'état complet, puis tout est mémorisé
        auto old = bt.createCopy();
        for (auto pr : old) for (auto f : pr) f.removeProperty ("params", nullptr);
        eng.replacePresets (old);
        auto settle = [&] { juce::Thread::sleep (1600); eng.tick(); };
        eng.load (40); settle();
        eng.load (41); settle();
        gStateSets = 0;
        eng.load (40); eng.load (41); eng.load (40);
        check (gStateSets == 0 && look() == want40, "ancienne bibliothèque : après un passage sur chaque preset, plus aucun état rechargé (" + String (gStateSets) + ")");
        gParent = nullptr;
    }

    // ---- v1.18.118 : presets pré-chargés (chaque preset de la bank sur sa piste cachée)
    {
        gParent = &tr;
        eng.setMode (OctopusEngine::presetMode);
        tr.fx.clear(); tr.rec.clear(); tr.sends.clear(); tr.info.clear();
        auto o = makeFx ("VST3: Octopus (NINE HANDS | DSP)"); o.token = &token; tr.fx.push_back (o);
        tr.fx.push_back (makeFx ("VST3: Doorn (NINE HANDS | DSP)"));
        tr.fx.push_back (makeFx ("VST3: Pipeline (NINE HANDS | DSP)"));
        eng.refreshNow(); eng.save (48);                                // 9A
        tr.fx.erase (tr.fx.begin() + 1, tr.fx.end());
        for (auto* n : { "VST3: CHROMA (NINE HANDS | DSP)", "VST3: ReaEQ (Cockos)", "VST3: Holyverb (NINE HANDS | DSP)" }) tr.fx.push_back (makeFx (n));
        tr.fx[2].enabled = false;
        eng.refreshNow(); eng.save (49);                                // 9B
        eng.clear (50);                                                 // 9C vide
        eng.load (48);
        auto slotOf = [&] (int k) -> FakeTrack* { for (auto& t : gTracks) if (t->name == "Octopus preset " + String (k + 1)) return t.get(); return nullptr; };
        auto sendTo = [&] (FakeTrack* d) -> FakeSend* { for (auto& sd : tr.sends) if (sd.dest == d) return &sd; return nullptr; };
        auto on = [] (FakeTrack* t, const char* k) { auto it = t->info.find (k); return it == t->info.end() || it->second > 0.5; };
        // ce qu'on entend : la piste d'Octopus ne sort plus directement ; un seul envoi ouvert vers une piste calculée
        // dont le repère est ouvert
        auto heard = [&]() -> String
        {
            if (on (&tr, "B_MAINSEND")) return "home";
            String r; int open = 0;
            for (auto& sd : tr.sends)
            {
                auto mu = sd.v.find ("B_MUTE");
                if ((mu != sd.v.end() && mu->second > 0.5) || ! on (sd.dest, "I_FXEN")) continue;
                bool mo = false; juce::StringArray n;
                for (auto& f : sd.dest->fx)
                    if (f.name.contains ("nh_slot")) mo = ! f.params.empty() && f.params[0] > 0.5;
                    else n.add (FxCat::shortName (f.name) + (f.enabled ? "" : "(off)"));
                if (mo) { ++open; r = n.joinIntoString (" "); }
            }
            return open == 1 ? r : "open=" + String (open);
        };
        const bool okOn = eng.setPreload (true);
        check (okOn && tr.fx.size() == 1 && tr.fx[0].token != nullptr && slotOf (0) != nullptr && slotOf (0)->info["B_SHOWINTCP"] == 0.0
               && slotOf (0)->nchan == 8 && heard() == "Doorn Pipeline" && eng.blocks().size() == 2 && eng.preloadOn(),
               "presets pré-chargés : 9A sur sa piste cachée, Octopus seul sur la sienne, on entend : " + heard());
        // v1.18.119 : envoi avant le fader ; fader / pan / mute de la piste d'Octopus recopiés sur la piste du preset
        tr.info["D_VOL"] = 1.8; tr.info["D_PAN"] = -0.25; tr.info["B_MUTE"] = 0.0;
        for (int t = 0; t < 6; ++t) eng.tick();
        {
            auto* s0 = sendTo (slotOf (0));
            check (s0 != nullptr && s0->v["I_SENDMODE"] == 3.0 && slotOf (0)->info["D_VOL"] == 1.8 && slotOf (0)->info["D_PAN"] == -0.25,
                   "fader et pan de la piste d'Octopus appliqués après la chaîne (piste du preset), envoi avant le fader");
        }
        for (int t = 0; t < 200; ++t) eng.tick();
        int built = 0; for (int k = 0; k < 6; ++k) built += slotOf (k) != nullptr ? 1 : 0;
        check (built == 6 && slotOf (1)->fx.size() == 4 && slotOf (2)->fx.size() == 1 && ! on (slotOf (1), "I_FXEN"),
               "les 6 presets de la bank chargés en arrière-plan, non calculés (" + String (built) + ")");
        auto serials = [&] { String r; for (int k = 0; k < 6; ++k) if (auto* t = slotOf (k)) for (auto& f : t->fx) r << f.serial << ","; return r; };
        const auto before = serials(); const auto nTracks = gTracks.size();
        gStateSets = 0; gStateReads = 0;
        eng.load (49);
        const auto msg = eng.message();
        juce::Thread::sleep (1700); eng.tick();
        check (gStateReads == 0, "v1.18.120 : presets pré-chargés, aucun réglage de plugin relu après un changement (" + String (gStateReads) + ")");
        check (slotOf (1)->info["D_VOL"] == 1.8 && sendTo (slotOf (1))->v["I_SENDMODE"] == 3.0, "9B : même fader / pan que la piste d'Octopus");
        tr.info.erase ("D_VOL"); tr.info.erase ("D_PAN");
        check (heard() == "CHROMA ReaEQ(off) Holyverb" && gStateSets == 0 && gTracks.size() == nTracks && serials() == before && msg.contains ("preloaded"),
               "9A -> 9B : aucun plugin chargé ni réglé, on entend " + heard() + " (" + msg + ")");
        auto* a = slotOf (0);
        auto* sa = sendTo (a);
        check (on (a, "I_FXEN") && sa != nullptr && sa->v["B_MUTE"] < 0.5 && a->fx[0].params[0] < 0.5,
               "9A : repère fermé, encore calculé (ses queues continuent)");
        check (eng.blocks().size() == 3 && eng.chain().getReference (eng.blocks()[1]).original.contains ("ReaEQ") && ! eng.chain().getReference (eng.blocks()[1]).enabled,
               "Octopus affiche et pilote la chaîne de 9B");
        eng.toggle (eng.blocks()[1]);
        check (slotOf (1)->fx[2].enabled && heard() == "CHROMA ReaEQ Holyverb", "ReaEQ allumé depuis Octopus : sur la piste de 9B");
        eng.load (48);
        check (heard() == "Doorn Pipeline", "retour à 9A : " + heard());
        eng.load (49);
        check (heard() == "CHROMA ReaEQ Holyverb", "9B garde son réglage non enregistré tant que la bank est chargée");
        eng.load (48);
        juce::Thread::sleep (6200);
        eng.tick();
        auto* sb = sendTo (slotOf (1));
        check (! on (slotOf (1), "I_FXEN") && sb != nullptr && sb->v["B_MUTE"] > 0.5 && heard() == "Doorn Pipeline",
               "6 s après : 9B n'est plus calculé et ne reçoit plus le son");
        eng.load (50);
        check (heard().isEmpty() && eng.blocks().isEmpty(), "9C vide : rien n'est entendu, écran vide");
        eng.addFx ({ "VST3: Doorn (NINE HANDS | DSP)", "" }, 0);
        check (slotOf (2)->fx.size() == 2 && heard() == "Doorn", "effet ajouté dans 9C : sur sa piste");
        const auto dS = slotOf (2)->fx[1].serial;
        eng.save (50);
        for (int t = 0; t < 40; ++t) eng.tick();
        check (slotOf (2)->fx.size() == 2 && slotOf (2)->fx[1].serial == dS && heard() == "Doorn", "9C enregistré à sa place : rien n'est rechargé");
        eng.toggle (eng.blocks()[0]);                                   // Doorn coupé, puis enregistré en 9D
        eng.save (51);
        for (int t = 0; t < 60; ++t) eng.tick();
        check (heard() == "Doorn(off)" && slotOf (3)->fx.size() == 2 && slotOf (2)->fx[1].enabled && eng.current() == 51,
               "enregistré en 9D : 9D a sa piste et joue, 9C revient à son preset enregistré");
        // projet rouvert : pistes cachées reprises telles quelles
        const auto snap = serials(); const auto nt = gTracks.size();
        eng.fromTree (eng.toTree());
        for (int t = 0; t < 40; ++t) eng.tick();
        check (eng.preloadOn() && serials() == snap && gTracks.size() == nt && heard() == "Doorn(off)", "projet rouvert : presets pré-chargés repris sans rien recharger");
        // bibliothèque relue à l'identique (autre Octopus, redémarrage) : rien n'est reconstruit
        {
            const auto sn = serials();
            eng.replacePresets (eng.banksTree());
            for (int t = 0; t < 60; ++t) eng.tick();
            check (serials() == sn, "bibliothèque relue à l'identique : aucune piste reconstruite");
        }
        // preset en cours effacé : sa piste est reconstruite (vide)
        eng.clear (51);
        for (int t = 0; t < 5; ++t) eng.tick();
        check (heard() == "Doorn(off)" && eng.current() == -1, "preset en cours effacé : la chaîne reste jouée, plus de preset en cours (comme sans pré-chargement)");
        eng.load (50);
        // changement de bank : bank 7 (presets à voies parallèles 7E / 7F = 40 / 41 du test précédent)
        eng.load (40);
        for (int t = 0; t < 200; ++t) eng.tick();
        String lanes; for (auto& f : slotOf (4)->fx) lanes << FxCat::shortName (f.name) << " ";
        const auto bLanes = serials();
        eng.load (41); eng.load (40); eng.load (41);
        check (eng.current() == 41 && serials() == bLanes && slotOf (4)->nchan == 8 && heard().contains ("Pipeline") && eng.groups().size() == 1,
               "autre bank (voies parallèles) : presets rechargés une fois, puis 7E <-> 7F sans rien charger : " + heard());
        eng.load (48);
        for (int t = 0; t < 200; ++t) eng.tick();
        eng.load (49);

        // retour au mode normal : la chaîne jouée revient sur la piste d'Octopus
        eng.setPreload (false);
        bool any = false; for (int k = 0; k < 6; ++k) any |= slotOf (k) != nullptr;
        check (! any && on (&tr, "B_MAINSEND") && tr.sends.empty() && names (tr) == "[OCTO] > CHROMA > ReaEQ(off) > Holyverb" && ! eng.preloadOn(),
               "presets pré-chargés OFF : pistes cachées supprimées, chaîne revenue : " + names (tr));
        // piste d'Octopus en fin de dossier : la fin de dossier passe à la dernière piste cachée, et revient ensuite
        tr.info["I_FOLDERDEPTH"] = -1.0;
        eng.setPreload (true);
        for (int t = 0; t < 200; ++t) eng.tick();
        double depthSum = 0.0; FakeTrack* last = nullptr; int inFolder = 0;
        for (size_t i = 0; i < gTracks.size(); ++i)
            if (gTracks[i].get() == &tr || gTracks[i]->name.startsWith ("Octopus preset ")) { depthSum += gTracks[i]->info["I_FOLDERDEPTH"]; last = gTracks[i].get(); ++inFolder; }
        check (inFolder == 7 && depthSum == -1.0 && last != nullptr && last->info["I_FOLDERDEPTH"] == -1.0 && tr.info["I_FOLDERDEPTH"] == 0.0,
               "piste d'Octopus en fin de dossier : les 6 pistes cachées restent dans le dossier");
        eng.setPreload (false);
        check (tr.info["I_FOLDERDEPTH"] == -1.0 && names (tr) == "[OCTO] > CHROMA > ReaEQ(off) > Holyverb", "fin de dossier rendue à la piste d'Octopus");
        tr.info.erase ("I_FOLDERDEPTH");
        gParent = nullptr;
    }

    // ---- v1.18.120 : piste cachée de l'ancienne réserve de plugins (projets 1.18.112-1.18.119) supprimée à l'ouverture
    {
        gParent = &tr;
        tr.fx.clear(); tr.rec.clear(); tr.sends.clear(); tr.info.clear();
        auto o = makeFx ("VST3: Octopus (NINE HANDS | DSP)"); o.token = &token; tr.fx.push_back (o);
        auto old = std::make_unique<FakeTrack>();
        old->name = "Octopus cache " + tr.fx[0].guid;
        old->fx.push_back (makeFx ("VST3: Doorn (NINE HANDS | DSP)"));
        auto other = std::make_unique<FakeTrack>(); other->name = "Octopus cache {AUTRE-OCTOPUS}";
        gTracks.push_back (std::move (old)); gTracks.push_back (std::move (other));
        ReaperBridge b2 ([&] { return token; });
        b2.attach (&host);
        OctopusEngine e2 (b2);
        e2.refreshNow(); e2.tick();
        bool mine = false, theirs = false;
        for (auto& t : gTracks) { mine |= t->name == "Octopus cache " + tr.fx[0].guid; theirs |= t->name == "Octopus cache {AUTRE-OCTOPUS}"; }
        check (! mine && theirs, "ancienne réserve : sa piste cachée est supprimée (celle d'un autre Octopus reste)");
        for (size_t i = 0; i < gTracks.size(); ++i) if (gTracks[i]->name.startsWith ("Octopus cache")) { gTracks.erase (gTracks.begin() + (long) i); break; }
        gParent = nullptr;
    }

    // ---- v1.18.134 : noms courts des pistes cachées (projets précédents renommés), piste MIDI cachée
    {
        gParent = &tr;
        tr.fx.clear(); tr.rec.clear(); tr.sends.clear(); tr.info.clear(); tr.recArm = 1;
        auto o = makeFx ("VST3: Octopus (NINE HANDS | DSP)"); o.token = &token; tr.fx.push_back (o);
        auto legacy = std::make_unique<FakeTrack>(); legacy->name = "Octopus preset 3 " + o.guid;
        auto* lg = legacy.get(); gTracks.push_back (std::move (legacy));
        ReaperBridge b4 ([&] { return token; });
        b4.attach (&host);
        b4.ready();
        const int present = b4.slotsPresent();
        check ((present & 4) != 0 && lg->name == "Octopus preset 3" && lg->ext["nh_octopus_slot"] == o.guid + " 2",
               "piste d'un projet précédent : reconnue, marquée, renommée « Octopus preset 3 » (sans l'identifiant)");
        auto midiOf = [&] { for (auto& t : gTracks) if (t->ext["nh_octopus_midi"] == o.guid) return t.get(); return (FakeTrack*) nullptr; };
        const auto w = b4.midiTrack ("FootCtrlPlus-bt");
        auto* mt = midiOf();
        bool sendOk = false;
        if (mt != nullptr) for (auto& sd : mt->sends) sendOk |= sd.dest == &tr && sd.v["I_SRCCHAN"] == -1.0 && sd.v["I_MIDIFLAGS"] == 0.0;
        check (w.isEmpty() && mt != nullptr && mt->name == "Octopus MIDI" && mt->info["B_SHOWINMIXER"] == 0.0
               && mt->info["I_RECINPUT"] == 4096.0 && mt->info["I_RECMODE"] == (tr.recArm ? 0.0 : 2.0) && mt->info["I_RECMON"] == 1.0 && mt->recArm == 1
               && mt->info["B_MAINSEND"] == 0.0 && sendOk,
               "piste MIDI : entrée FootCtrlPlus-bt, armée (écoute seule tant que la piste d'Octopus n'est pas armée), MIDI seul envoyé à Octopus");
        const size_t nTracks = gTracks.size();
        b4.midiTrack ("FootCtrlPlus-bt");
        check (gTracks.size() == nTracks && midiOf() == mt && mt->sends.size() == 1, "piste MIDI : rien n'est recréé au contrôle suivant");
        b4.midiTrack ("Arturia KeyStep 37");
        check (midiOf() == mt && mt->info["I_RECINPUT"] == 4096.0 + 32.0, "autre contrôleur : même piste, entrée changée");
        auto u = std::make_unique<FakeTrack>(); u->name = "Track 8"; u->info["I_RECINPUT"] = 4096.0 + 32.0; u->sends.push_back ({ &tr, {} });
        auto* up = u.get(); gTracks.push_back (std::move (u));
        const auto w2 = b4.midiTrack ("Arturia KeyStep 37");
        check (w2.contains ("also sends") && w2.contains ("twice"), "piste MIDI faite à la main qui envoie le même contrôleur : signalée : " + w2);
        for (size_t i = 0; i < gTracks.size(); ++i) if (gTracks[i].get() == up) { gTracks.erase (gTracks.begin() + (long) i); break; }
        const auto w3 = b4.midiTrack ("Pédalier absent");
        check (w3.contains ("not found") && midiOf() == mt, "contrôleur absent : signalé, piste gardée");
        b4.midiTrack ({});
        check (midiOf() == nullptr && gTracks.size() == nTracks - 1, "aucun contrôleur : piste MIDI supprimée");
        // le moteur applique le réglage commun (fichier de réglages d'Octopus)
        OctoSettings::setText ("midiInput", "FootCtrlPlus");
        {
            OctopusEngine e4 (b4);
            e4.refreshNow();
            e4.syncMidiTrack (true);
            check (midiOf() != nullptr && midiOf()->info["I_RECINPUT"] == 4096.0 + 64.0 && e4.message().contains ("FootCtrlPlus"),
                   "réglage « MIDI controller » : la piste est créée au lancement d'Octopus");
        }
        OctoSettings::setText ("midiInput", {});
        b4.midiTrack ({});
        for (size_t i = 0; i < gTracks.size(); ++i) if (gTracks[i].get() == lg) { gTracks.erase (gTracks.begin() + (long) i); break; }
        tr.recArm = 0;
        gParent = nullptr;
    }

    // ---- v1.18.135 : Octopus relancé sur une piste vide avec « 1A » comme preset en cours : 1A est chargé depuis la
    //      bibliothèque (avant : la chaîne vide de la piste partait sur la piste cachée de 1A et passait pour lui)
    {
        gParent = &tr;
        tr.fx.clear(); tr.rec.clear(); tr.sends.clear(); tr.info.clear();
        auto o1 = makeFx ("VST3: Octopus (NINE HANDS | DSP)"); o1.token = &token; tr.fx.push_back (o1);
        tr.fx.push_back (makeFx ("VST3: Doorn (NINE HANDS | DSP)"));
        tr.fx.push_back (makeFx ("VST3: Pipeline (NINE HANDS | DSP)"));
        tr.fx.back().open = true;                                       // fenêtre ouverte au moment d'enregistrer
        juce::ValueTree lib, st;
        {
            ReaperBridge b1 ([&] { return token; });
            b1.attach (&host);
            OctopusEngine e1 (b1);
            e1.setPreload (false);
            e1.refreshNow(); e1.save (0);
            lib = e1.banksTree(); st = e1.toTree();
        }
        tr.fx.clear(); tr.sends.clear(); tr.info.clear();
        auto o2 = makeFx ("VST3: Octopus (NINE HANDS | DSP)"); o2.token = &token; tr.fx.push_back (o2);
        ReaperBridge b2 ([&] { return token; });
        b2.attach (&host);
        OctopusEngine e2 (b2);
        st.setProperty ("current", 0, nullptr); st.removeProperty ("studio", nullptr);
        e2.fromTree (st); e2.replacePresets (lib);
        e2.refreshNow();
        for (int t = 0; t < 30; ++t) e2.tick();
        FakeTrack* s1 = nullptr;
        for (auto& t : gTracks) if (t->ext["nh_octopus_slot"] == o2.guid + " 0") s1 = t.get();
        String got; if (s1 != nullptr) for (auto& f : s1->fx) if (! f.name.contains ("nh_slot")) got << FxCat::shortName (f.name) << " ";
        check (e2.current() == 0 && got.trim() == "Doorn Pipeline", "Octopus relancé sur une piste vide : preset 1A chargé depuis la bibliothèque : " + got);
        bool anyOpen = false; if (s1 != nullptr) for (auto& f : s1->fx) anyOpen |= f.open;
        check (s1 != nullptr && ! anyOpen, "effet enregistré fenêtre ouverte : le preset se construit fenêtre fermée");
        for (size_t i = gTracks.size(); i-- > 0;) if (gTracks[i]->ext["nh_octopus_slot"].isNotEmpty()) gTracks.erase (gTracks.begin() + (long) i);
        tr.fx.clear(); tr.sends.clear(); tr.info.clear();
        gParent = nullptr;
    }

    // ---- v1.18.135 : Octopus retiré puis remis sur la même piste : les pistes cachées de l'ancien sont supprimées
    {
        gParent = &tr;
        tr.fx.clear(); tr.rec.clear(); tr.sends.clear(); tr.info.clear();
        auto oa = makeFx ("VST3: Octopus (NINE HANDS | DSP)"); oa.token = &token; tr.fx.push_back (oa);
        tr.fx.push_back (makeFx ("VST3: Doorn (NINE HANDS | DSP)"));
        const size_t before = gTracks.size();
        {
            ReaperBridge ba ([&] { return token; });
            ba.attach (&host);
            OctopusEngine ea (ba);
            ea.refreshNow();
            for (int t = 0; t < 30; ++t) ea.tick();                    // nouvelle instance : presets pré-chargés, chaîne sur sa piste
        }
        int aTracks = 0; for (auto& t : gTracks) aTracks += t->ext["nh_octopus_slot"].startsWith (oa.guid) ? 1 : 0;
        const bool aHasSend = ! tr.sends.empty();
        // Octopus A retiré de la piste, Octopus B ajouté à sa place
        tr.fx.clear();
        auto ob = makeFx ("VST3: Octopus (NINE HANDS | DSP)"); ob.token = &token; tr.fx.push_back (ob);
        ReaperBridge bb ([&] { return token; });
        bb.attach (&host);
        OctopusEngine eb (bb);
        eb.refreshNow();
        for (int t = 0; t < 420; ++t) eb.tick();
        int left = 0, mine = 0;
        for (auto& t : gTracks) { left += t->ext["nh_octopus_slot"].startsWith (oa.guid) ? 1 : 0; mine += t->ext["nh_octopus_slot"].startsWith (ob.guid) ? 1 : 0; }
        bool sendsOnlyB = true;
        for (auto& sd : tr.sends) sendsOnlyB &= sd.dest != nullptr && sd.dest->ext["nh_octopus_slot"].startsWith (ob.guid);
        check (aTracks >= 1 && aHasSend && left == 0 && mine >= 1 && sendsOnlyB,
               "Octopus retiré puis remis : pistes cachées de l'ancien supprimées (" + String (aTracks) + " -> " + String (left) + "), envois vers les seules pistes du nouveau");
        // B retiré à son tour, sans autre Octopus dans le projet : rien ne nettoie (B n'existe plus) ; un Octopus d'une autre
        // piste le fait, et la piste ressort normalement
        tr.fx.clear();
        auto other = std::make_unique<FakeTrack>(); other->name = "Guitare 2";
        auto oc = makeFx ("VST3: Octopus (NINE HANDS | DSP)"); oc.token = &token; other->fx.push_back (oc);
        auto* op = other.get(); gTracks.push_back (std::move (other));
        gParent = op;
        {
            ReaperBridge bc ([&] { return token; });
            bc.attach (&host);
            OctopusEngine ec (bc);
            ec.setPreload (false);
            ec.refreshNow();
            for (int t = 0; t < 420; ++t) ec.tick();
        }
        int leftB = 0; for (auto& t : gTracks) leftB += t->ext["nh_octopus_slot"].startsWith (ob.guid) ? 1 : 0;
        auto ms = tr.info.find ("B_MAINSEND");
        check (leftB == 0 && tr.sends.empty() && (ms == tr.info.end() || ms->second > 0.5),
               "Octopus supprimé : un autre Octopus du projet retire ses pistes cachées, la piste ressort normalement");
        for (auto& t : gTracks) for (auto& sd : t->sends) juce::ignoreUnused (sd);
        for (size_t i = gTracks.size(); i-- > 0;) if (gTracks[i].get() == op || gTracks[i]->ext["nh_octopus_slot"].isNotEmpty()) gTracks.erase (gTracks.begin() + (long) i);
        juce::ignoreUnused (before);
        tr.fx.clear(); tr.sends.clear(); tr.info.clear();
        gParent = nullptr;
    }

    // ---- v1.18.137 : piste MIDI enfant de la piste d'Octopus (dossier replié), appuis enregistrés avec la prise
    {
        gParent = &tr;
        tr.fx.clear(); tr.rec.clear(); tr.sends.clear(); tr.info.clear(); tr.recArm = 0;
        auto o = makeFx ("VST3: Octopus (NINE HANDS | DSP)"); o.token = &token; tr.fx.push_back (o);
        tr.fx.push_back (makeFx ("VST3: Doorn (NINE HANDS | DSP)"));
        auto idxOf = [&] (FakeTrack* t) { for (size_t i = 0; i < gTracks.size(); ++i) if (gTracks[i].get() == t) return (int) i; return -1; };
        // piste d'une version précédente : cachée, placée plus loin
        auto old = std::make_unique<FakeTrack>(); old->ext["nh_octopus_midi"] = o.guid; old->name = "Octopus MIDI";
        gTracks.push_back (std::move (old));
        ReaperBridge b5 ([&] { return token; });
        b5.attach (&host);
        b5.ready();
        auto find = [&] { for (auto& t : gTracks) if (t->ext["nh_octopus_midi"] == o.guid) return t.get(); return (FakeTrack*) nullptr; };
        b5.midiTrack ("FootCtrlPlus-bt");
        auto* mt = find();
        check (mt != nullptr && idxOf (mt) == idxOf (&tr) + 1 && tr.info["I_FOLDERDEPTH"] == 1.0 && mt->info["I_FOLDERDEPTH"] == -1.0
               && tr.info["I_FOLDERCOMPACT"] == 2.0 && mt->info["B_SHOWINTCP"] == 1.0 && mt->info["I_RECMODE"] == 2.0,
               "piste MIDI : enfant de la piste d'Octopus (dossier replié), juste sous elle ; ancienne piste refaite à sa place");
        tr.info["I_FOLDERCOMPACT"] = 0.0;                                  // l'utilisateur déplie le dossier
        tr.recArm = 1;
        b5.midiTrack ("FootCtrlPlus-bt");
        check (mt->info["I_RECMODE"] == 0.0 && mt->recArm == 1 && tr.info["I_FOLDERCOMPACT"] == 0.0,
               "piste d'Octopus armée : les appuis sont enregistrés ; dossier laissé déplié");
        tr.recArm = 0;
        b5.midiTrack ("FootCtrlPlus-bt");
        check (mt->info["I_RECMODE"] == 2.0, "piste d'Octopus désarmée : écoute seule");
        // presets pré-chargés : leurs pistes viennent après la piste MIDI, hors du dossier
        OctoSettings::setText ("midiInput", "FootCtrlPlus-bt");
        {
            OctopusEngine e5 (b5);
            e5.refreshNow();
            for (int t = 0; t < 30; ++t) e5.tick();
        }
        bool outside = true; int nSlots = 0;
        for (auto& t : gTracks) if (t->ext["nh_octopus_slot"].startsWith (o.guid)) { ++nSlots; outside &= idxOf (t.get()) > idxOf (mt); }
        double depthAfter = 0; for (int i = idxOf (&tr); i <= idxOf (mt); ++i) depthAfter += gTracks[(size_t) i]->info["I_FOLDERDEPTH"];
        check (nSlots >= 1 && outside && mt->info["I_FOLDERDEPTH"] == -1.0 && depthAfter == 0.0,
               "presets pré-chargés : pistes après la piste MIDI, hors du dossier (leur son ne va pas à la piste d'Octopus)");
        // v1.18.138 : clic sur le bouton dossier de REAPER -> fin de dossier perdue, tout passait dans la piste d'Octopus
        mt->info["I_FOLDERDEPTH"] = 0.0;
        b5.midiTrack ("FootCtrlPlus-bt");
        double total = 0; for (auto& t : gTracks) total += t->info["I_FOLDERDEPTH"];
        check (tr.info["I_FOLDERDEPTH"] == 1.0 && mt->info["I_FOLDERDEPTH"] == -1.0 && total == 0.0,
               "fin de dossier perdue (bouton dossier de REAPER) : la piste MIDI referme le dossier, rien d'autre dedans");
        tr.info["I_FOLDERDEPTH"] = 0.0;                                    // piste d'Octopus n'est plus un dossier
        b5.midiTrack ("FootCtrlPlus-bt");
        total = 0; for (auto& t : gTracks) total += t->info["I_FOLDERDEPTH"];
        check (tr.info["I_FOLDERDEPTH"] == 1.0 && mt->info["I_FOLDERDEPTH"] == -1.0 && total == 0.0,
               "piste d'Octopus sortie du dossier : la piste MIDI redevient son enfant");
        mt->info["I_FOLDERDEPTH"] = 0.0; mt->items = 1;
        b5.midiTrack ({});
        check (mt->info["I_FOLDERDEPTH"] == -1.0, "sans contrôleur, piste gardée pour ses appuis : dossier réparé aussi");
        mt->items = 0;
        OctoSettings::setText ("midiInput", {});
        mt->items = 1;
        b5.midiTrack ({});
        check (find() == mt && mt->recArm == 0, "aucun contrôleur mais des appuis enregistrés : piste gardée, désarmée");
        mt->items = 0;
        b5.midiTrack ({});
        check (find() == nullptr && tr.info["I_FOLDERDEPTH"] == 0.0, "aucun contrôleur, aucun appui : piste supprimée, dossier défait");
        for (size_t i = gTracks.size(); i-- > 0;) if (gTracks[i]->ext["nh_octopus_slot"].isNotEmpty()) gTracks.erase (gTracks.begin() + (long) i);
        tr.fx.clear(); tr.sends.clear(); tr.info.clear(); tr.recArm = 0;
        gParent = nullptr;
    }

    // ---- v1.18.139 : fenêtre MIDI sur les seules lignes CC, noms des CC, bouton « Pédales », pédalier pris d'office
    {
        gParent = &tr;
        tr.fx.clear(); tr.rec.clear(); tr.sends.clear(); tr.info.clear(); tr.recArm = 0;
        auto o = makeFx ("VST3: Octopus (NINE HANDS | DSP)"); o.token = &token; tr.fx.push_back (o);
        ReaperBridge b6 ([&] { return token; });
        b6.attach (&host);
        b6.ready();
        b6.midiTrack ("FootCtrlPlus-bt");
        FakeTrack* mt = nullptr;
        for (auto& t : gTracks) if (t->ext["nh_octopus_midi"] == o.guid) mt = t.get();
        check (mt != nullptr, "fenêtre MIDI : piste MIDI en place");
        const String ev ("E 1680 b0 1e 7f\nE 2031 b0 1e 00\nE 1917 b0 1f 7f\ne 1979 b0 1f 00\nE 11184 b0 7b 00\n");
        const String head ("<ITEM\nPOSITION 0\nIGUID {ITEM-1}\n<SOURCE MIDI\nHASDATA 1 960 QN\n"), tail (">\n>\n");
        const String cfg ("CFGEDITVIEW 0 0.024272 56 12 0 -1 0 0 0 0.5\nKEYSNAP 0\nCFGEDIT 1 1 0 1 0 0 1 1 1 1 1 0.25 2266 142 3692 949 0 0\n");
        auto lanes = [] { juce::StringArray r; for (auto& l : juce::StringArray::fromLines (gItem.chunk)) if (l.startsWith ("VELLANE")) r.add (l); return r.joinIntoString ("|"); };
        gItem = {}; gItem.track = mt; gItem.chunk = head + ev + tail;        // tout juste enregistré : jamais ouvert
        gEdTake = gItem.takes; gEdCmds.clear();
        b6.midiEditorSync();
        check (lanes() == "VELLANE 30 275 0 0 1|VELLANE 31 275 0 0 1" && gItem.sets == 1 && gEdCmds == std::vector<int> { 40466 } && gItem.chunk.endsWith ("0 0 1\n>\n>\n"),
               "objet neuf ouvert : lignes CC 30 et 31 seulement (pas la 123) : " + lanes());
        gItem.chunk = gItem.chunk.replace ("VELLANE 30 275 0 0 1\nVELLANE 31 275 0 0 1", "VELLANE -1 0 0 0 1"); gEdTake = gItem.takes + 5;   // fermées par le bouton
        for (int i = 0; i < 5; ++i) b6.midiEditorSync();
        check (gItem.sets == 1 && lanes() == "VELLANE -1 0 0 0 1", "lignes fermées par le bouton : Octopus ne les rouvre pas");
        gEdTake = nullptr; b6.midiEditorSync();
        gEdTake = gItem.takes; b6.midiEditorSync();
        check (gItem.sets == 2 && lanes().startsWith ("VELLANE 30 "), "fenêtre MIDI rouverte : de nouveau les lignes CC");
        gItem.chunk = head + ev + "VELLANE 30 90 0 0 1\nVELLANE 31 300 0 0 1\n" + cfg + tail; gEdTake = nullptr; b6.midiEditorSync(); gEdTake = gItem.takes; b6.midiEditorSync();
        check (gItem.sets == 2, "hauteurs réglées à la main : gardées");
        gItem.chunk = head + ev + "VELLANE -1 9 0 0 1\nVELLANE 7 40 0 0 1\n" + cfg + tail; gEdTake = nullptr; b6.midiEditorSync(); gEdTake = gItem.takes; b6.midiEditorSync();
        check (lanes() == "VELLANE 30 328 0 0 1|VELLANE 31 328 0 0 1" && gItem.chunk.contains (cfg), "hauteur de la fenêtre lue dans l'objet, autres réglages intacts : " + lanes());
        const int sets = gItem.sets;
        gPlayState = 5; gItem.chunk = head + ev + tail; gEdTake = nullptr; b6.midiEditorSync(); gEdTake = gItem.takes; b6.midiEditorSync();
        check (gItem.sets == sets, "enregistrement en cours : objet jamais touché");
        gPlayState = 0;
        gEdTake = nullptr; b6.midiEditorSync();
        // v1.19.2 : objet MIDI ordinaire (batterie) : toujours sur ses notes
        {
            gItem.track = mt; gItem.guid = "{ITEM-1}"; gItem.ext.clear(); gDrum = {}; gDrum.track = &tr; gDrum.guid = "{DRUM-1}";
            const String notes ("E 0 90 24 7f\nE 240 80 24 00\nE 240 90 26 60\nE 240 80 26 00\nE 9000 b0 7b 00\n"), dcfg ("CFGEDITVIEW -6901.98 0.005651 0 12 0 -1 0 0 0 0.5\nKEYSNAP 0\nCFGEDIT 1 1 0 1 0 17 1 1 1 1 1 0.25 2266 142 3692 949 0 2\n");
            const String dhead ("<ITEM\nPOSITION 0\nIGUID {DRUM-1}\n<SOURCE MIDI\nHASDATA 1 960 QN\n");
            auto dl = [] { juce::StringArray r; for (auto& l : juce::StringArray::fromLines (gDrum.chunk)) if (l.startsWith ("VELLANE")) r.add (l); return r.joinIntoString ("|"); };
            auto open = [&] (FakeItem* i) { gEdTake = i == nullptr ? nullptr : i->takes; gEdCmds.clear(); for (int k = 0; k < 3; ++k) { juce::Thread::sleep (35); b6.midiEditorSync(); } };
            // cas réel du 25/12 : batterie enregistrée avec les lignes du pédalier
            gItem.chunk = head + ev + tail; gDrum.chunk = dhead + notes + "VELLANE 30 94 0 0 1\nVELLANE 31 727 0 0 1\n" + dcfg + tail;
            open (&gItem); check (lanes().startsWith ("VELLANE 30 ") && gItem.ext["P_EXT:nh_cc_view"] == "1", "piste Octopus MIDI : vue CC");
            open (&gDrum); check (dl() == "VELLANE -1 100 0 0 1" && gDrum.chunk == dhead + notes + "VELLANE -1 100 0 0 1\n" + dcfg + tail && gEdCmds == std::vector<int> { 40466 } && gDrum.sets == 1,
                                  "batterie abîmée par les lignes du pédalier : réparée, notes visibles : " + dl());
            open (&gItem); open (&gDrum); check (dl() == "VELLANE -1 100 0 0 1" && gDrum.sets == 2 && gEdCmds.empty(), "retour du pédalier à la batterie dans la même fenêtre : vue notes reposée, zoom gardé");
            open (nullptr); open (&gDrum); check (gDrum.sets == 2, "batterie ouverte seule, déjà bonne : pas touchée");
            // jamais ouverte (aucune ligne notée)
            gDrum.guid = "{DRUM-2}"; gDrum.chunk = dhead + notes + tail; open (&gItem); open (&gDrum);
            check (dl() == "VELLANE -1 100 0 0 1" && gDrum.chunk.contains (notes), "batterie jamais ouverte : vue notes, notes intactes");
            // lignes choisies par l'utilisateur
            open (nullptr); gDrum.guid = "{DRUM-3}"; gDrum.chunk = dhead + notes + "E 10 b0 04 40\nVELLANE -1 60 0 0 1\nVELLANE 4 90 0 0 1\nVELLANE 31 700 0 0 1\n" + dcfg + tail; open (&gDrum);
            check (dl() == "VELLANE -1 60 0 0 1|VELLANE 4 90 0 0 1", "ses propres lignes (vélocité, CC 4) gardées, seule celle du pédalier est retirée : " + dl());
            open (nullptr); gDrum.guid = "{DRUM-4}"; gDrum.chunk = dhead + notes + "VELLANE 11 80 0 0 1\n" + dcfg + tail; int ds = gDrum.sets; open (&gDrum);
            check (gDrum.sets == ds && dl() == "VELLANE 11 80 0 0 1", "petite ligne CC encore vide (l'utilisateur va y dessiner) : gardée");
            // vue CC du bouton sur un objet ordinaire : fermée à la prochaine ouverture, lignes d'avant remises
            open (nullptr); gDrum.guid = "{DRUM-5}"; gDrum.chunk = dhead + notes + "E 10 b0 01 40\nVELLANE 1 900 0 0 1\n" + dcfg + tail; gDrum.ext["P_EXT:nh_cc_view"] = "1"; gDrum.ext["P_EXT:nh_lanes"] = "VELLANE -1 70 0 0 1|VELLANE 1 50 0 0 1"; open (&gDrum);
            check (dl() == "VELLANE -1 70 0 0 1|VELLANE 1 50 0 0 1" && gDrum.ext["P_EXT:nh_cc_view"] == "0", "objet laissé en vue CC : rouvert sur ses notes, avec ses lignes d'avant");
            // enregistrement en cours
            gDrum.guid = "{DRUM-6}"; gDrum.chunk = dhead + notes + "VELLANE 30 800 0 0 1\n" + dcfg + tail; gPlayState = 5; ds = gDrum.sets; open (nullptr); open (&gDrum); const bool still = gDrum.sets == ds; gPlayState = 0; open (&gDrum);
            check (still && dl() == "VELLANE -1 70 0 0 1|VELLANE 1 50 0 0 1", "pendant une prise : rien ; juste après : réparée");
            // deux Octopus dans le projet : l'objet n'est écrit qu'une fois
            {
                FakeTrack other; auto o2 = makeFx ("VST3: Octopus (NINE HANDS | DSP)"); const double tok7 = 0.1357; o2.token = &tok7; other.fx.push_back (o2); gTracks.push_back (std::make_unique<FakeTrack> (other));
                auto* oldParent = gParent; gParent = gTracks.back().get(); ReaperBridge b7 ([&] { return tok7; }); b7.attach (&host); b7.ready(); gParent = oldParent;
                open (nullptr); gDrum.guid = "{DRUM-7}"; gDrum.chunk = dhead + notes + "VELLANE 30 800 0 0 1\n" + dcfg + tail; ds = gDrum.sets; gEdTake = gDrum.takes;
                for (int k = 0; k < 4; ++k) { b6.midiEditorSync(); b7.midiEditorSync(); }
                check (gDrum.sets == ds + 1, "deux Octopus : objet écrit une seule fois (" + String (gDrum.sets - ds) + ")");
                gItem.ext.clear(); gItem.chunk = head + ev + tail; gEdTake = nullptr; b7.midiEditorSync(); gEdTake = gItem.takes; b7.midiEditorSync(); const bool left = ! lanes().contains ("VELLANE 30"); b6.midiEditorSync();
                check (left && lanes().startsWith ("VELLANE 30 "), "piste MIDI de l'autre Octopus : c'est lui qui s'en charge");
                gEdTake = nullptr; b6.midiEditorSync();
                gTracks.pop_back();
            }
        }
        gEdTake = nullptr; b6.midiEditorSync();

        // noms
        auto name = [&] (int cc) { auto& m = gCcNames[mt]; auto it = m.find (128 + cc); return it == m.end() ? String() : it->second; };
        b6.midiNames ({ { 21, "Footswitch B" }, { 30, "C held" } });
        check (name (21) == "Footswitch B" && name (30) == "C held", "noms des CC écrits sur la piste");
        const int ns = gNameSets; b6.midiNames ({ { 21, "Footswitch B" }, { 30, "C held" } });
        check (gNameSets == ns, "noms déjà bons : rien n'est réécrit");
        b6.midiNames ({ { 21, "Bank up" }, { 30, "C held" } });
        check (name (21) == "Bank up", "assignation changée : le nom suit");
        gCcNames[mt][158] = "mon nom"; b6.midiNames ({ { 21, "Bank up" }, { 30, "C held" } });
        check (name (30) == "mon nom", "nom tapé dans REAPER : gardé");
        b6.midiNames ({ { 30, String::fromUTF8 ("C tenu \xc2\xb7 NOIZE") } }, 30);
        check (name (30) == String::fromUTF8 ("C tenu \xc2\xb7 NOIZE") && name (21).isEmpty(), "nom tapé dans Octopus : remplace ; CC libéré : nom retiré");

        // profils CubeSuite : positions relevées dans les vrais exports
        {
            juce::HeapBlock<juce::uint8> d ((size_t) Chocolate::kFileSize, true);
            auto put = [&] (int at, std::initializer_list<int> v) { for (int x : v) d[at++] = (juce::uint8) x; };
            put (93, { 4, 1, 0, 1, 0x14, 0x7f, 1, 0, 1, 0x14, 0 }); put (93 + 81, { 1, 0, 1, 0x18, 0x7f });
            put (927, { 2, 1, 0, 1, 0x1e, 0x7f });                   put (1008, { 1, 0, 1, 0x1e, 0 });
            PedalCc::Names n; PedalCc::fromProfile (d.get(), (size_t) Chocolate::kFileSize, n);
            check (n.size() == 3 && n[20] == "A short" && n[24] == "A long" && n[30] == "C held", "profil CubeSuite : A short / A long / C held");
            if (const auto real = juce::SystemStats::getEnvironmentVariable ("OCTO_FCP", {}); real.isNotEmpty())
                for (auto& f : juce::StringArray::fromTokens (real, ";", ""))
                {
                    juce::MemoryBlock mb; juce::File (f).loadFileAsData (mb); PedalCc::Names r; PedalCc::fromProfile (mb.getData(), mb.getSize(), r);
                    String t; for (auto& [c, v] : r) t << c << "=" << v << " ";
                    std::printf ("  profil %s : %s\n", juce::File (f).getFileName().toRawUTF8(), t.toRawUTF8());
                }
        }

        // bouton
        const auto oldRes = gResource;
        gResource = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("octo-reaper", {});
        gResource.createDirectory();
        const auto ini = gResource.getChildFile ("reaper-menu.ini"), lua = gResource.getChildFile ("Scripts/NINE HANDS/NH_Pedales_CC.lua");
        ChainHost::MidiButton btn;
        for (auto* n : { "NH_Midi_Vue.lua", "NH_Pedales_CC.lua", "NH_Mode_Drum.lua", "NH_Mode_Piano.lua" }) btn.scripts[n] = "-- test";
        for (auto* n : { "nh_pedales_cc.png", "nh_mode_drum.png", "nh_mode_piano.png" }) for (auto& m : btn.icons[n]) m.append ("x", 1);
        const auto m1 = b6.installMidiButton (btn);
        auto t1 = ini.loadFileAsString();
        check (m1.contains ("restart REAPER") && lua.existsAsFile() && gResource.getChildFile ("Scripts/NINE HANDS/NH_Midi_Vue.lua").existsAsFile() && gResource.getChildFile ("Data/toolbar_icons/200/nh_mode_drum.png").existsAsFile()
               && t1.contains ("[MIDI piano roll toolbar]\r\nicon_17=nh_mode_drum.png\r\nicon_18=nh_mode_piano.png\r\nicon_19=nh_pedales_cc.png\r\nitem_0=1005 ")
               && t1.contains ("item_16=40018 Dock editor\r\nitem_17=_RS7d3c_drum ") && t1.contains ("\r\nitem_18=_RS7d3c_piano ") && t1.contains ("\r\nitem_19=_RS7d3c_test ")
               && gExt["NH_Octopus/cmds"] == "_RS7d3c_test|_RS7d3c_drum|_RS7d3c_piano",
               "nouvel ordinateur, REAPER jamais personnalisé : boutons d'origine + batterie, piano et CC");
        ini.deleteFile();
        check (b6.installMidiButton (btn).isEmpty() && ! ini.existsAsFile(), "boutons retirés par l'utilisateur : pas remis");
        gExt.clear();
        const String mine ("[Main toolbar]\nitem_0=1 a\n\n[MIDI piano roll toolbar]\ndefault=ab\nicon_1=drum.png\nitem_0=1005 Save\nitem_1=_abc Custom\ntbf_1=1\n\n[Track control panel context]\nitem_0=-1\n");
        ini.replaceWithText (mine, false, false, "\n");
        b6.installMidiButton (btn);
        t1 = ini.loadFileAsString();
        check (t1.contains ("default=ab\nicon_1=drum.png\nicon_2=nh_mode_drum.png\nicon_3=nh_mode_piano.png\nicon_4=nh_pedales_cc.png\nitem_0=1005 Save\nitem_1=_abc Custom\nitem_2=_RS7d3c_drum ") && t1.contains ("\ntbf_1=1\n\n[Track control panel context]\nitem_0=-1\n")
               && t1.startsWith ("[Main toolbar]\nitem_0=1 a\n\n") && gResource.getChildFile ("reaper-menu.ini.before-octopus").loadFileAsString() == mine,
               "barre personnalisée : boutons ajoutés à la fin, le reste intact, copie gardée");
        gExt.clear();
        check (b6.installMidiButton (btn).isEmpty() && ini.loadFileAsString() == t1, "boutons déjà là : pas de doublon");
        // sa barre d'outils : actions personnelles DRUM MODE / PIANO MODE + bouton CC de la 1.18.139
        const String his ("[Main toolbar]\r\nitem_0=1 a\r\n\r\n[MIDI piano roll toolbar]\r\ndefault=a168483efc9dfd1f\r\nicon_1=toolbar_misc_drum.png\r\nicon_2=toolbar_midi_mode_piano_roll.png\r\nicon_3=nh_pedales_cc.png\r\nitem_0=40018 Dock editor\r\n"
                          "item_1=_7147b3e3aec01d4a9c8d26256bd7ffd5 Custom: DRUM MODE\r\nitem_2=_751ee5c89c89ad4fbb0ebf7803273502 Custom: PIANO MODE\r\nitem_3=_RS7d3c_test P\xc3\xa9" "dales : afficher\r\n\r\n[Track control panel context]\r\nitem_0=-1\r\n");
        const String hisU = String::fromUTF8 (his.toRawUTF8());
        gResource.getChildFile ("reaper-kb.ini").replaceWithText ("ACT 0 32060 \"7147b3e3aec01d4a9c8d26256bd7ffd5\" \"Custom: DRUM MODE\" 40450 40043 40454\nACT 0 32060 \"751ee5c89c89ad4fbb0ebf7803273502\" \"Custom: PIANO MODE\" 40449 40042 40452\n");
        gExt["NH_Octopus/pedales"] = "2"; ini.replaceWithText (hisU, false, false, nullptr);
        const auto m2 = b6.installMidiButton (btn); t1 = ini.loadFileAsString();
        check (m2.contains ("restart REAPER") && t1.contains ("icon_1=toolbar_misc_drum.png\r\nicon_2=toolbar_midi_mode_piano_roll.png\r\nicon_3=nh_pedales_cc.png\r\nitem_0=40018 Dock editor\r\nitem_1=_RS7d3c_drum ")
               && t1.contains ("\r\nitem_2=_RS7d3c_piano ") && t1.contains ("\r\nitem_3=_RS7d3c_test ") && ! t1.contains ("item_4") && t1.endsWith ("\r\n\r\n[Track control panel context]\r\nitem_0=-1\r\n")
               && gResource.getChildFile ("reaper-menu.ini.before-octopus-3").loadFileAsString() == hisU, "mise à jour : ses boutons DRUM et PIANO remplacés à leur place, icônes gardées, pas de doublon");
        gExt["NH_Octopus/pedales"] = "2"; ini.replaceWithText (hisU.replace ("item_3=_RS7d3c_test", "item_3=40009"), false, false, nullptr); const auto before3 = ini.loadFileAsString();
        check (b6.installMidiButton (btn).isEmpty() && ini.loadFileAsString() == before3 && gExt["NH_Octopus/pedales"] == "3", "mise à jour, bouton CC retiré auparavant : barre d'outils pas touchée");
        // boutons : un seul allumé
        {
            gItem.ext.clear(); gItem.chunk = head + ev + tail; gItem.track = mt; gEdTake = gItem.takes; gBtn.clear();
            for (int k = 0; k < 3; ++k) { juce::Thread::sleep (35); b6.midiEditorSync(); }
            const bool cc = gBtn[66211] == 1 && gBtn[66212] == 0 && gBtn[66213] == 0;
            gItem.ext["P_EXT:nh_cc_view"] = "0"; juce::Thread::sleep (100); b6.midiEditorSync(); const bool pia = gBtn[66211] == 0 && gBtn[66212] == 0 && gBtn[66213] == 1;
            gNative[40042] = 0; gNative[40043] = 1; juce::Thread::sleep (100); b6.midiEditorSync(); const bool dru = gBtn[66211] == 0 && gBtn[66212] == 1 && gBtn[66213] == 0;
            gNative[40042] = 1; gNative[40043] = 0; gEdTake = nullptr; b6.midiEditorSync();
            check (cc && pia && dru, "boutons CC, piano, batterie : un seul allumé, d'après la fenêtre");
        }
        gResource.deleteRecursively(); gResource = oldRes;

        // pédalier pris d'office : trois entrées « FootCtrl » ici -> aucun choix à sa place
        {
            const auto f = OctoSettings::file(); const bool ex = f.existsAsFile(); const auto before2 = f.loadFileAsString();
            OctoSettings::commit (juce::XmlElement ("OctopusSettings"));      // utilisateur neuf : aucun réglage
            OctopusEngine e6 (b6); e6.refreshNow(); e6.syncMidiTrack (false);
            check (! OctoSettings::hasText ("midiInput"), "plusieurs entrées du pédalier : Octopus ne choisit pas");
            gMidiInputs = { "Arturia KeyStep 37", "FootCtrlPlus" };
            OctopusEngine e7 (b6); e7.refreshNow(); e7.syncMidiTrack (false);
            check (OctoSettings::text ("midiInput") == "FootCtrlPlus", "un seul pédalier branché, rien choisi : pris d'office");
            OctoSettings::setText ("midiInput", {});
            OctopusEngine e8 (b6); e8.refreshNow(); e8.syncMidiTrack (false);
            check (OctoSettings::text ("midiInput").isEmpty(), "« None » choisi au menu : respecté");
            PedalCc::setCustom (30, "Noize"); PedalCc::setCustom (31, " a=b ");
            auto c = PedalCc::custom();
            const bool okC = c.size() == 2 && c[30] == "Noize" && c[31] == "a=b";
            PedalCc::setCustom (31, "");
            check (okC && PedalCc::custom().size() == 1, "noms tapés : enregistrés dans les réglages communs, vide = effacé");
            OctoSettings::commit (juce::XmlElement ("OctopusSettings"));
            if (ex) f.replaceWithText (before2); else f.deleteFile();
            gMidiInputs = { "FootCtrlPlus-bt", "Arturia KeyStep 37", "FootCtrlPlus" };
        }
        b6.midiTrack ({});
        for (size_t i = gTracks.size(); i-- > 0;) if (gTracks[i]->ext["nh_octopus_slot"].isNotEmpty() || gTracks[i]->ext["nh_octopus_midi"].isNotEmpty()) gTracks.erase (gTracks.begin() + (long) i);
        tr.fx.clear(); tr.sends.clear(); tr.info.clear();
        gParent = nullptr;
    }

    // ---- v1.18.121 : nouvelle instance d'Octopus = presets pré-chargés par défaut ; la chaîne en place reste jouée, sans preset
    {
        gParent = &tr;
        tr.fx.clear(); tr.rec.clear(); tr.sends.clear(); tr.info.clear();
        auto o = makeFx ("VST3: Octopus (NINE HANDS | DSP)"); o.token = &token; tr.fx.push_back (o);
        tr.fx.push_back (makeFx ("VST3: Doorn (NINE HANDS | DSP)"));
        ReaperBridge b3 ([&] { return token; });
        b3.attach (&host);
        OctopusEngine e3 (b3);
        e3.refreshNow();
        for (int t = 0; t < 20; ++t) e3.tick();
        FakeTrack* s0 = nullptr;
        for (auto& t : gTracks) if (t->name == "Octopus preset 1") s0 = t.get();
        check (e3.preloadOn() && tr.fx.size() == 1 && s0 != nullptr && s0->fx.size() == 2 && e3.current() == -1 && e3.blocks().size() == 1,
               "nouvelle instance : presets pré-chargés d'office, la chaîne en place jouée sur sa piste cachée, aucun preset en cours");
        e3.setPreload (false);                                         // STUDIO
        check (! e3.preloadOn() && names (tr) == "[OCTO] > Doorn", "STUDIO : retour au changement classique, chaîne revenue : " + names (tr));
        // v1.18.122 : état sans le choix STUDIO (autre version, état par défaut de REAPER) -> pré-chargés ; STUDIO enregistré -> gardé
        {
            const auto classic = e3.toTree();
            check (classic.hasProperty ("studio") && (bool) classic["studio"], "STUDIO allumé : écrit dans l'état du projet");
            auto bare = classic.createCopy(); bare.removeProperty ("studio", nullptr); bare.removeProperty ("preload", nullptr);
            e3.fromTree (bare);
            const bool fromBare = e3.preloadOn();
            e3.fromTree (classic);
            check (fromBare && ! e3.preloadOn(), "état sans choix STUDIO : presets pré-chargés ; STUDIO enregistré : changement classique");
        }
        gParent = nullptr;
    }

    // ---- v1.19.0 : niveaux, EDITED sur les réglages, annulation, noms des banks, expression, tap tempo, scènes
    {
        const auto fSet = OctoSettings::file();
        const bool hadSet = fSet.existsAsFile(); const auto setBefore = fSet.loadFileAsString();
        gRealParams = true; gParent = &tr; gPlayState = 0;
        for (const bool pre : { false, true })
        {
            const String tag = pre ? "[pré-chargés] " : "[STUDIO] ";
            gTouchTrack = -1;
            tr.fx.clear(); tr.rec.clear(); tr.sends.clear(); tr.info.clear(); tr.ext.clear();
            auto o = makeFx ("VST3: Octopus (NINE HANDS | DSP)"); o.token = &token; tr.fx.push_back (o);
            for (auto* n : { "VST3: Doorn (NINE HANDS | DSP)", "VST3: Pipeline (NINE HANDS | DSP)", "VST3: Holyverb (NINE HANDS | DSP)" }) tr.fx.push_back (makeFx (n));
            ReaperBridge br ([&] { return token; });
            br.attach (&host);
            OctopusEngine e (br);
            e.setDefaultMode (false);
            e.refreshNow();
            auto ticks = [&] (int n) { for (int t = 0; t < n; ++t) e.tick(); };
            auto quiet = [&] { juce::Thread::sleep (430); ticks (2); };                 // fin du silence qui suit un rappel
            // piste entendue : celle d'Octopus, ou la piste cachée du preset en cours
            auto live = [&]() -> FakeTrack*
            {
                if (! e.preloadOn()) return &tr;
                const auto want = "Octopus preset " + String (e.current() % 6 + 1);
                for (auto& t : gTracks) if (t->name == want) return t.get();
                return nullptr;
            };
            auto num = [&] (FakeTrack* t) { for (size_t i = 0; i < gTracks.size(); ++i) if (gTracks[i].get() == t) return (int) i + 1; return 0; };
            auto fxOf = [&] (const char* n) -> FakeFx* { if (auto* t = live()) for (auto& f : t->fx) if (f.name.contains (n)) return &f; return nullptr; };
            auto raw = [&] (const char* n) { auto* t = live(); for (size_t i = 0; t != nullptr && i < t->fx.size(); ++i) if (t->fx[i].name.contains (n)) return (int) i; return -1; };
            auto lvl = [&] { auto* f = fxOf ("nh_level"); return f != nullptr ? f->params[0] : 0.0; };
            auto touch = [&] (const char* n, int p, double v) { fxOf (n)->params[(size_t) p] = v; gTouchTrack = num (live()); gTouchFx = raw (n); gTouchParam = p; ticks (4); };
            auto blk = [&] (const char* n) { for (int c : e.blocks()) if (e.chain().getReference (c).original.contains (n)) return c; return -1; };
            const int A = 84, B = 85, C = 86, D = 87, X = 90;                              // bank 15 (et 16A)
            for (int i = 84; i < 96; ++i) e.clear (i);
            e.save (A);
            fxOf ("Doorn")->params[0] = 0.8; e.refreshNow(); e.save (B);
            fxOf ("Doorn")->params[0] = 0.2; e.refreshNow(); e.save (C);
            e.load (A);
            if (pre) { e.setPreload (true); ticks (200); }
            check (e.preloadOn() == pre && std::abs (fxOf ("Doorn")->params[0] - 0.5) < 1e-6, tag + "3 presets prêts");

            // niveau par preset
            e.setLevel (A, -3.0);
            check (std::abs (lvl() + 3.0) < 1e-6 && live()->fx.back().name.contains ("nh_level") && e.blocks().size() == 3 && ! e.modified(),
                   tag + "niveau de 15A à -3 dB : dernier effet de la chaîne, jamais montré comme un bloc");
            e.setLevel (B, 2.0);
            e.load (B); const double lb = lvl(); e.load (C); const double lc = lvl(); e.load (A);
            check (std::abs (lb - 2.0) < 1e-6 && std::abs (lc) < 1e-6 && std::abs (lvl() + 3.0) < 1e-6, tag + "niveau rappelé avec chaque preset (B +2, C 0, A -3)");
            e.save (A);
            check (e.preset (A).entries.size() == 3 && std::abs (e.level (A) + 3.0) < 1e-6, tag + "SAVE : l'effet de niveau n'entre pas dans le preset");
            e.addFx ({ "VST3: ReaEQ (Cockos)", "" }, 99);
            check (e.blocks().size() == 4 && live()->fx.back().name.contains ("nh_level"), tag + "effet ajouté : le niveau reste au bout de la chaîne");
            e.remove (blk ("ReaEQ"));
            check (e.blocks().size() == 3, tag + "effet retiré");

            // égalisation automatique (la sonie simulée dépend du premier effet : 0,5 -> -20, 0,8 -> -14, 0,2 -> -26 LUFS)
            {
                int di = 0; e.onDi = [&] (int m) { di = m; }; e.diSeconds = [] { return 4.0; };
                e.startMatch();
                for (int t = 0; t < 400 && e.matching(); ++t) { juce::Thread::sleep (15); e.tick(); }
                check (! e.matching() && di == 0 && e.current() == A && std::abs (e.level (A) + 3.0) < 1e-6 && std::abs (e.level (B) + 9.0) < 0.06 && std::abs (e.level (C) - 3.0) < 0.06,
                       tag + "MATCH LEVELS : " + e.message());
                e.undoPresets();
                check (std::abs (e.level (B) - 2.0) < 1e-6 && std::abs (e.level (C)) < 1e-6, tag + "UNDO de MATCH LEVELS");
                if (pre) ticks (60);
            }

            // EDITED sur un réglage
            e.load (B); e.load (A); quiet();
            check (! e.modified(), tag + "preset rappelé : pas EDITED");
            touch ("Doorn", 0, 0.65);
            const bool ed1 = e.modified();
            touch ("Doorn", 0, 0.5);
            check (ed1 && ! e.modified(), tag + "potard tourné dans la fenêtre du plugin : EDITED ; remis à sa valeur : plus EDITED");
            touch ("Holyverb", 1, 0.9);
            const bool ed2 = e.modified();
            e.load (A, true);
            check (ed2 && ! e.modified() && std::abs (fxOf ("Holyverb")->params[1] - 0.5) < 1e-6, tag + "LOAD sur le preset en cours : retour au son enregistré");
            // réglage laissé modifié : ne passe pas dans le preset suivant
            quiet(); touch ("Holyverb", 1, 0.9);
            e.load (B);
            check (std::abs (fxOf ("Holyverb")->params[1] - 0.5) < 1e-6 && ! e.modified() && (pre || e.message().contains ("not saved")),
                   tag + "Holyverb tourné dans 15A sans SAVE : 15B garde le sien (" + e.message() + ")");
            e.load (A, true);
            if (pre) e.load (A, true);

            // annuler / refaire
            e.rename (B, "Refrain"); e.clear (C);
            const bool cl = ! e.preset (C).saved;
            e.undoPresets(); const bool back = e.preset (C).saved; e.redoPresets(); const bool again = ! e.preset (C).saved; e.undoPresets();
            check (cl && back && again && e.preset (C).saved && e.displayName (B) == "Refrain", tag + "CLEAR : UNDO, REDO, UNDO");
            e.copy (B); e.paste (D); const bool pd = e.preset (D).saved; e.undoPresets();
            check (pd && ! e.preset (D).saved, tag + "PASTE annulé");
            e.setBankName (14, "Concert"); e.undoPresets(); const bool nn = e.bankName (14).isEmpty(); e.redoPresets();
            check (nn && e.bankName (14) == "Concert", tag + "nom de la bank : UNDO, REDO");
            const auto sA = fxOf ("Doorn")->serial;
            e.swapPresets (A, B); if (pre) ticks (30);
            check (e.current() == B && e.displayName (A) == "Refrain" && std::abs (fxOf ("Doorn")->params[0] - 0.5) < 1e-6 && fxOf ("Doorn")->serial == sA && std::abs (lvl() + 3.0) < 1e-6,
                   tag + "15A échangé avec 15B : le son en cours ne bouge pas, rien n'est rechargé");
            e.load (A); const bool swB = std::abs (fxOf ("Doorn")->params[0] - 0.8) < 1e-6 && std::abs (lvl() - 2.0) < 1e-6; e.load (B);
            e.undoPresets(); if (pre) ticks (30);
            check (swB && e.current() == A && e.displayName (B) == "Refrain" && std::abs (fxOf ("Doorn")->params[0] - 0.5) < 1e-6, tag + "échange annulé");
            {
                const auto t = e.toTree();
                e.fromTree (t); ticks (30);
                check (e.bankName (14) == "Concert" && std::abs (e.level (A) + 3.0) < 1e-6 && e.current() == A && ! e.modified(), tag + "projet rouvert : nom de la bank et niveaux gardés, pas EDITED");
            }

            // tap tempo
            {
                e.setMode (OctopusEngine::stompMode); e.clearAssign (3); e.toggleAssign (3, "tap");
                gBpm = 120.0;
                for (double ms : { 1000.0, 1400.0, 1800.0, 2200.0 }) { e.eventMs = ms; e.press (3); }
                const double b1 = gBpm;
                gPlayState = 5; for (double ms : { 5000.0, 5300.0, 5600.0 }) { e.eventMs = ms; e.press (3); }
                const double b2 = gBpm;
                gPlayState = 0; e.eventMs = -1.0;
                check (std::abs (b1 - 150.0) < 0.6 && b2 == b1, tag + "tap tempo au footswitch D : " + String (b1, 1) + " BPM ; ignoré pendant un enregistrement");
                e.save (A); e.load (B); e.load (A);
                check (e.isAssigned (3, "tap"), tag + "tap tempo gardé avec le preset");
                e.clearAssign (3); e.save (A); e.setMode (OctopusEngine::presetMode);
            }
            check (OctopusEngine::presetOfProgram (0) == 0 && OctopusEngine::presetOfProgram (5) == 7 && OctopusEngine::presetOfProgram (64) == 4 && OctopusEngine::presetOfProgram (65) == 5
                   && OctopusEngine::presetOfProgram (95) == 95 && OctopusEngine::presetOfProgram (96) == -1, tag + "Program Change : 1-64 = A-D, 65-96 = E-F");

            // pédale d'expression
            {
                e.setExpInverted (false);
                e.learnExp (blk ("Holyverb"), 0);
                for (int v : { 4, 20, 60, 90, 110, 118 }) e.midiCc (1, 11, v);
                const auto g = e.chain().getReference (blk ("Holyverb")).guid;
                const auto* l = e.expOf (g, 0);
                const bool learned = l != nullptr && l->cc == 11;
                e.setExpRange (g, 0, 0.2f, 0.7f);
                e.midiCc (1, 11, 118); const double hi = fxOf ("Holyverb")->params[0];
                e.midiCc (1, 11, 4);   const double lo = fxOf ("Holyverb")->params[0];
                e.setExpInverted (true);
                e.midiCc (1, 11, 118); const double hi2 = fxOf ("Holyverb")->params[0];
                check (learned && std::abs (hi - 0.7) < 0.01 && std::abs (lo - 0.2) < 0.01 && std::abs (hi2 - 0.2) < 0.01, tag + "pédale d'expression sur Holyverb : 0,2 à 0,7, puis sens inversé");
                quiet();
                check (OctoSettings::expInvert() == 1 && ! e.knobsModified (A), tag + "sens de la pédale gardé dans les réglages communs ; un réglage au pied n'est pas EDITED");
                e.save (A); e.load (B); const bool none = e.expOf (e.chain().getReference (blk ("Holyverb")).guid, 0) == nullptr; e.load (A);
                const auto* l2 = e.expOf (e.chain().getReference (blk ("Holyverb")).guid, 0);
                check (none && l2 != nullptr && l2->cc == 11 && std::abs (l2->lo - 0.2f) < 1e-4f && std::abs (l2->hi - 0.7f) < 1e-4f, tag + "réglage au pied gardé avec le preset 15A seulement");
                e.clearExp (e.chain().getReference (blk ("Holyverb")).guid, 0); e.save (A);
            }

            // scènes
            {
                e.setMode (OctopusEngine::sceneMode);
                fxOf ("Holyverb")->params[0] = 0.5; e.refreshNow(); e.save (A); quiet();
                const auto serials = [&] { String r; for (auto& f : live()->fx) r << f.serial << ","; return r; };
                e.press (1);
                check (e.scene() == 0 && e.message().contains ("empty"), tag + "scène vide : " + e.message());
                e.toggle (blk ("Pipeline")); touch ("Doorn", 1, 0.9); touch ("Holyverb", 2, 0.8);
                e.saveScene (1); e.renameScene (1, "Refrain");
                check (e.scene() == 1 && ! e.modified() && e.sceneCount (A) == 2 && e.sceneName (1) == "Refrain" && e.preset (A).scenes[1].vals.size() == 2 && e.preset (A).onStates[1] == "1",
                       tag + "scène B enregistrée : Pipeline coupé et 2 réglages, le preset n'a pas changé");
                const auto ser = serials(); gStateSets = 0; gStateReads = 0;
                e.press (0);
                const bool sA0 = fxOf ("Pipeline")->enabled && std::abs (fxOf ("Doorn")->params[1] - 0.5) < 1e-6 && std::abs (fxOf ("Holyverb")->params[2] - 0.5) < 1e-6 && ! e.modified() && e.scene() == 0;
                e.press (1);
                const bool sB0 = ! fxOf ("Pipeline")->enabled && std::abs (fxOf ("Doorn")->params[1] - 0.9) < 1e-6 && std::abs (fxOf ("Holyverb")->params[2] - 0.8) < 1e-6 && ! e.modified() && e.fsLit (1) && ! e.fsLit (0);
                check (sA0 && sB0 && serials() == ser && gStateSets == 0 && gStateReads == 0, tag + "A puis B au pied : blocs et réglages en place, aucun plugin rechargé ni relu");
                // niveau de la scène
                e.setSceneLevel (1, 4.0); const double l1 = lvl(); e.press (0); const double l0 = lvl(); e.press (1);
                check (std::abs (l1 - 1.0) < 1e-6 && std::abs (l0 + 3.0) < 1e-6 && std::abs (lvl() - 1.0) < 1e-6, tag + "niveau de la scène B : +4 dB par rapport au preset");
                // réglage tourné sans SAVE dans une scène
                quiet(); touch ("Doorn", 2, 0.7);
                const bool edB = e.modified();
                e.press (0);
                check (edB && ! e.modified() && std::abs (fxOf ("Doorn")->params[2] - 0.5) < 1e-6 && e.message().contains ("not saved"), tag + "réglage non enregistré : signalé, et la scène A revient comme enregistrée (" + e.message() + ")");
                // corrigé dans A : suit dans B, sauf ce que B a de différent
                quiet(); touch ("Doorn", 2, 0.35); touch ("Doorn", 1, 0.4);
                e.save (A);
                e.press (1);
                check (std::abs (fxOf ("Doorn")->params[2] - 0.35) < 1e-6 && std::abs (fxOf ("Doorn")->params[1] - 0.9) < 1e-6 && ! e.modified(), tag + "réglage corrigé dans A : suivi par B, qui garde ses différences");
                // SAVE dans une scène, scène C à partir de B
                quiet(); touch ("Holyverb", 1, 0.95); e.save (A);
                check (e.scene() == 1 && ! e.modified() && e.preset (A).scenes[1].vals.size() == 3, tag + "SAVE dans la scène B : c'est la scène qui est enregistrée");
                e.copyScene (1, 2); quiet(); touch ("Doorn", 0, 0.1); e.save (A); e.press (0); e.press (2);
                check (e.scene() == 2 && std::abs (fxOf ("Doorn")->params[0] - 0.1) < 1e-6 && std::abs (fxOf ("Holyverb")->params[1] - 0.95) < 1e-6 && std::abs (lvl() - 1.0) < 1e-6, tag + "scène C partie de B");
                e.press (1);
                check (std::abs (fxOf ("Doorn")->params[0] - 0.5) < 1e-6 && std::abs (fxOf ("Holyverb")->params[1] - 0.95) < 1e-6, tag + "C puis B : B n'a pas pris le réglage de C");
                // autre preset puis retour : le preset revient à son propre son
                e.load (B); const bool other = e.scene() == 0 && std::abs (fxOf ("Doorn")->params[0] - 0.8) < 1e-6 && std::abs (fxOf ("Doorn")->params[1] - 0.5) < 1e-6 && fxOf ("Pipeline")->enabled && std::abs (lvl() - 2.0) < 1e-6;
                e.load (A);
                check (other && e.scene() == 0 && fxOf ("Pipeline")->enabled && std::abs (fxOf ("Doorn")->params[1] - 0.4) < 1e-6 && std::abs (fxOf ("Holyverb")->params[1] - 0.5) < 1e-6 && std::abs (lvl() + 3.0) < 1e-6 && ! e.modified(),
                       tag + "15A (scène B) -> 15B -> 15A : 15B intact, 15A revient sur la scène A");
                // projet rouvert dans une scène
                e.press (1);
                {
                    const auto t = e.toTree(), lib = e.banksTree(); e.fromTree (t); if (pre) e.replacePresets (lib); ticks (100);       // STUDIO : sans la bibliothèque des presets
                    const bool kept = e.scene() == 1 && e.mode() == OctopusEngine::sceneMode && ! e.modified() && ! fxOf ("Pipeline")->enabled;
                    e.press (0);
                    check (kept && fxOf ("Pipeline")->enabled && std::abs (fxOf ("Holyverb")->params[1] - 0.5) < 1e-6 && ! e.modified(), tag + "projet rouvert sur la scène B : rien ne bouge, A revient d'un appui");
                }
                // effet ajouté et ordre changé pendant une scène
                if (! pre) e.save (A);                                          // réglages relus (projet ouvert sans la bibliothèque)
                e.press (1); e.refreshNow();
                e.addFx ({ "VST3: ReaEQ (Cockos)", "" }, 0);
                const bool st = e.chainModified();
                e.save (A);
                check (st && e.scene() == 1 && ! e.modified() && e.preset (A).entries.size() == 4 && std::abs (fxOf ("Doorn")->params[1] - 0.9) < 1e-6 && ! fxOf ("Pipeline")->enabled,
                       tag + "effet ajouté dans la scène B puis SAVE : tout est enregistré");
                e.press (0); const bool a1 = fxOf ("Pipeline")->enabled && std::abs (fxOf ("Doorn")->params[1] - 0.4) < 1e-6 && ! e.modified();
                e.moveBlock (blk ("Holyverb"), 0); e.save (A); e.press (2);
                check (a1 && names (*live()).contains ("Holyverb > ReaEQ > Doorn") && std::abs (fxOf ("Doorn")->params[0] - 0.1) < 1e-6 && std::abs (fxOf ("Holyverb")->params[1] - 0.95) < 1e-6 && ! fxOf ("Pipeline")->enabled,
                       tag + "blocs déplacés : les scènes suivent leurs effets");
                // capture (ou IR) changée dans un plugin pendant une scène : enregistrée avec le preset
                {
                    e.press (1); e.refreshNow();
                    fxOf ("Pipeline")->state = "autre-capture"; quiet(); touch ("Doorn", 2, 0.6);
                    e.save (A);
                    const bool sc1 = e.scene() == 1 && ! e.modified() && std::abs (fxOf ("Doorn")->params[2] - 0.6) < 1e-6 && ! fxOf ("Pipeline")->enabled;
                    e.load (B); e.load (A);
                    check (sc1 && fxOf ("Pipeline")->state == "autre-capture" && std::abs (fxOf ("Doorn")->params[2] - 0.35) < 1e-6 && fxOf ("Pipeline")->enabled, tag + "capture changée dans la scène B : gardée avec le preset, le reste de A n'a pas bougé");
                }
                // preset choisi dans la fenêtre d'un plugin (tous ses réglages changent, REAPER ne signale que le dernier)
                {
                    e.press (0); quiet();
                    fxOf ("Doorn")->params = { 0.91, 0.92, 0.93 }; touch ("Doorn", 2, 0.94);
                    e.press (1); e.press (0);
                    check (std::abs (fxOf ("Doorn")->params[0] - 0.5) < 1e-6 && std::abs (fxOf ("Doorn")->params[1] - 0.4) < 1e-6 && std::abs (fxOf ("Doorn")->params[2] - 0.35) < 1e-6 && ! e.modified(),
                           tag + "preset du plugin changé sans SAVE : la scène rappelée est celle enregistrée");
                }
                // copie, annulation, effacement
                e.press (0); e.save (D);
                check (e.current() == D && e.sceneCount (D) == 3 && e.scene() == 0, tag + "preset enregistré en 15D : avec ses scènes");
                e.load (A); e.press (2); e.save (X);
                check (e.current() == X && e.sceneCount (X) == 0 && std::abs (fxOf ("Doorn")->params[0] - 0.1) < 1e-6 && std::abs (e.level (X) - 1.0) < 1e-6 && std::abs (lvl() - 1.0) < 1e-6 && e.sceneCount (A) == 3,
                       tag + "scène C enregistrée en 16A : un preset à part, avec le son et le niveau entendus");
                e.load (A); e.press (2); e.clearScene (2);
                const bool gone = e.scene() == 0 && e.sceneCount (A) == 2 && ! e.modified();
                e.undoPresets(); ticks (3);
                check (gone && e.sceneCount (A) == 3, tag + "scène effacée puis UNDO");
                e.press (2); e.setMode (OctopusEngine::presetMode); e.press (0);
                check (e.current() == A && e.scene() == 0 && std::abs (fxOf ("Doorn")->params[0] - 0.5) < 1e-6, tag + "mode PRESET, appui sur le preset en cours : retour à son propre son");
                // « Save the current sound in scene A » depuis C
                e.setMode (OctopusEngine::sceneMode); e.press (2); e.saveScene (0);
                check (e.scene() == 0 && std::abs (fxOf ("Doorn")->params[0] - 0.1) < 1e-6 && ! e.modified() && std::abs (lvl() - 1.0) < 1e-6, tag + "son de C enregistré dans A");
                e.setMode (OctopusEngine::presetMode);
                // import : les scènes sont dans le fichier des banks
                const auto bt = e.banksTree(); e.clear (A); e.replacePresets (bt);
                check (e.sceneCount (A) == 3 && e.preset (A).scenes[1].name == "Refrain" && e.preset (A).scenes[1].vals.size() == 4, tag + "scènes écrites et relues dans le fichier des banks");
                {   // v1.19.1 : mode du dernier SAVE (couleur des carrés de BANKS), gardé dans le fichier ; anciens presets : d'après leur contenu
                    using E = OctopusEngine; const bool sceneOk = e.savedMode (A) == E::sceneMode;
                    const auto keep = e.banksTree(); const auto was = e.mode(); const int F2 = 15 * E::kSlots + 5;
                    e.setMode (E::stompMode); e.save (F2); const bool st = e.savedMode (F2) == E::stompMode;
                    e.replacePresets (e.banksTree()); const bool kept = e.savedMode (F2) == E::stompMode && e.savedMode (A) == E::sceneMode;
                    e.setMode (E::presetMode); e.save (F2); const bool pr = e.savedMode (F2) == E::presetMode;
                    auto old = e.banksTree(); std::function<void (juce::ValueTree)> strip = [&] (juce::ValueTree v) { v.removeProperty ("savedMode", nullptr); for (auto c : v) strip (c); };
                    strip (old); e.replacePresets (old);
                    const bool guess = e.savedMode (A) == E::sceneMode && e.savedMode (F2) == (e.sceneCount (F2) > 0 ? E::sceneMode : ! e.preset (F2).stomp[0].isEmpty() || ! e.preset (F2).stomp[1].isEmpty() || ! e.preset (F2).stomp[2].isEmpty() || ! e.preset (F2).stomp[3].isEmpty() || ! e.preset (F2).stomp[4].isEmpty() || ! e.preset (F2).stomp[5].isEmpty() ? E::stompMode : E::presetMode);
                    e.replacePresets (keep); e.setMode (was); ticks (10); e.load (A); ticks (100);
                    check (sceneOk && st && kept && pr && guess, tag + "mode d'enregistrement : SCENE, STOMP, PRESET, relu dans le fichier, déduit pour un ancien preset (" + String ((int) sceneOk) + String ((int) st) + String ((int) kept) + String ((int) pr) + String ((int) guess) + ")");
                }
            }
            if (pre) { e.setPreload (false); }
            check (names (tr).startsWith ("[OCTO] > ") && gUndoOpen == 0 && gRefresh == 0, tag + "fin : " + names (tr));
            for (size_t i = gTracks.size(); i-- > 0;) if (gTracks[i]->ext["nh_octopus_slot"].isNotEmpty()) gTracks.erase (gTracks.begin() + (long) i);
        }
        gRealParams = false; gParent = nullptr; gTouchTrack = -1;
        OctoSettings::commit (juce::XmlElement ("OctopusSettings"));
        if (hadSet) fSet.replaceWithText (setBefore); else fSet.deleteFile();
    }

    // nuancier : les réglages de couleur / glow ne sont écrits sur le disque qu'une fois, à la fermeture
    {
        const auto f = OctoSettings::file();
        const bool existed = f.existsAsFile(); const auto before = f.loadFileAsString();
        for (int pc = 0; pc <= 200; pc += 10) OctoSettings::setGlowOf ("simTest", pc);     // curseur qu'on fait glisser
        const bool untouched = f.loadFileAsString() == before && OctoSettings::glowOf ("simTest") == 200;
        OctoSettings::flush();
        const bool written = f.loadFileAsString().contains ("simTestGlow=\"200\"");
        if (existed) f.replaceWithText (before); else f.deleteFile();
        check (untouched && written, "nuancier : glow gardé en mémoire pendant le glissement, écrit une fois à la fermeture");
    }

    std::printf ("%s\n", failures == 0 ? "TOUS LES TESTS OK" : (String (failures) + " ECHEC(S)").toRawUTF8());
    return failures == 0 ? 0 : 1;
}
