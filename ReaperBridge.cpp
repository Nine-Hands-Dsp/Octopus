#include "ReaperBridge.h"
#include <set>
#include "Routing.h"
#include "ChainChunk.h"
#include "MidiLanes.h"
#include "WindowMinSize.h"
#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
#endif

#if defined (__clang__) || defined (__GNUC__)
 #pragma GCC diagnostic push
 #pragma GCC diagnostic ignored "-Wshadow"
#endif
#include <pluginterfaces/base/funknown.h>       // SDK VST3 fourni avec JUCE
#if defined (__clang__) || defined (__GNUC__)
 #pragma GCC diagnostic pop
#endif

// ------------------------------------------------------------------ interface REAPER (SDK officiel : reaper_vst3_interfaces.h)
// Déclarée ici à l'identique (même ordre des fonctions virtuelles, même identifiant) pour ne dépendre que de funknown.h.
// IMPORTANT : jamais dans un espace de noms anonyme. Aucune classe de ce fichier n'en dérive (l'objet vient de REAPER) :
// déclarée « interne », le compilateur pourrait en conclure que ses fonctions ne sont jamais appelées et remplacer les
// appels par un arrêt (« pure virtual method called »), ce que l'API simulée de tools/reaper_sim a montré avec GCC.
namespace OctopusReaperSdk
{
    class IReaperHostApplication : public Steinberg::FUnknown    // disponible depuis IHostApplication (REAPER 5.02+)
    {
    public:
        virtual void* PLUGIN_API getReaperApi (Steinberg::CStringA funcname) = 0;
        virtual void* PLUGIN_API getReaperParent (Steinberg::uint32 w) = 0;   // piste(=1), prise(=2), projet(=3), fxdsp(=4), trackchan(=5)
        virtual void* PLUGIN_API reaperExtended (Steinberg::uint32 call, void* p1, void* p2, void* p3) = 0;
    };
}

namespace
{
    using OctopusReaperSdk::IReaperHostApplication;

    // DECLARE_CLASS_IID (IReaperHostApplication, 0x79655E36, 0x77EE4267, 0xA573FEF7, 0x4912C27C)
    const Steinberg::TUID kReaperHostIID = INLINE_UID (0x79655E36, 0x77EE4267, 0xA573FEF7, 0x4912C27C);

    IReaperHostApplication* rh (void* p) { return static_cast<IReaperHostApplication*> (p); }

    constexpr int kRecFlag = 0x1000000;
    constexpr int kUndoStateFx = 2;            // UNDO_STATE_FX (reaper_plugin.h)
    constexpr int kUndoStateAll = -1;          // UNDO_STATE_ALL

    juce::String utf8 (const char* s) { return s != nullptr ? juce::String (juce::CharPointer_UTF8 (s)) : juce::String(); }
}

// signatures copiées de reaper_plugin_functions.h ; MediaTrack*, ReaProject* et GUID* sont passés comme void*
// (pointeurs opaques : même représentation)
struct ReaperBridge::Api
{
    int   (*TrackFX_GetCount) (void* track) = nullptr;
    int   (*TrackFX_GetRecCount) (void* track) = nullptr;
    bool  (*TrackFX_GetFXName) (void* track, int fx, char* buf, int sz) = nullptr;
    bool  (*TrackFX_GetNamedConfigParm) (void* track, int fx, const char* parm, char* buf, int sz) = nullptr;
    bool  (*TrackFX_SetNamedConfigParm) (void* track, int fx, const char* parm, const char* value) = nullptr;
    bool  (*TrackFX_GetEnabled) (void* track, int fx) = nullptr;
    void  (*TrackFX_SetEnabled) (void* track, int fx, bool enabled) = nullptr;
    bool  (*TrackFX_GetOffline) (void* track, int fx) = nullptr;
    void  (*TrackFX_SetOffline) (void* track, int fx, bool offline) = nullptr;
    bool  (*TrackFX_GetOpen) (void* track, int fx) = nullptr;
    void* (*TrackFX_GetFXGUID) (void* track, int fx) = nullptr;
    int   (*TrackFX_GetNumParams) (void* track, int fx) = nullptr;
    bool  (*TrackFX_GetParamName) (void* track, int fx, int param, char* buf, int sz) = nullptr;
    bool  (*TrackFX_GetFormattedParamValue) (void* track, int fx, int param, char* buf, int sz) = nullptr;
    double (*TrackFX_GetParamNormalized) (void* track, int fx, int param) = nullptr;
    bool  (*TrackFX_SetParamNormalized) (void* track, int fx, int param, double value) = nullptr;
    double (*TrackFX_GetParam) (void* track, int fx, int param, double* minval, double* maxval) = nullptr;
    bool  (*TrackFX_SetParam) (void* track, int fx, int param, double value) = nullptr;
    int   (*TrackFX_AddByName) (void* track, const char* name, bool recFX, int instantiate) = nullptr;
    bool  (*TrackFX_Delete) (void* track, int fx) = nullptr;
    void  (*TrackFX_CopyToTrack) (void* src, int srcFx, void* dest, int destFx, bool isMove) = nullptr;
    void  (*TrackFX_Show) (void* track, int index, int showFlag) = nullptr;
    void* (*TrackFX_GetFloatingWindow) (void* track, int index) = nullptr;
    void  (*guidToString) (const void* guid, char* destNeed64) = nullptr;
    bool  (*GetTrackName) (void* track, char* buf, int sz) = nullptr;
    bool  (*ValidatePtr2) (void* proj, void* ptr, const char* type) = nullptr;
    void  (*Undo_BeginBlock2) (void* proj) = nullptr;
    void  (*Undo_EndBlock2) (void* proj, const char* desc, int flags) = nullptr;
    void  (*MarkProjectDirty) (void* proj) = nullptr;
    void  (*PreventUIRefresh) (int count) = nullptr;
    bool  (*GetTrackStateChunk) (void* track, char* buf, int sz, bool isUndo) = nullptr;
    bool  (*SetTrackStateChunk) (void* track, const char* str, bool isUndo) = nullptr;
    void  (*InsertTrackInProject) (void* proj, int idx, int flags) = nullptr;     // REAPER 7
    void  (*InsertTrackAtIndex) (int idx, bool wantDefaults) = nullptr;            // plus ancien (projet actif)
    void  (*DeleteTrack) (void* track) = nullptr;
    void* (*GetTrack) (void* proj, int idx) = nullptr;
    int   (*CountTracks) (void* proj) = nullptr;
    bool  (*TrackFX_GetParameterStepSizes) (void* track, int fx, int param, double* step, double* small, double* large, bool* isToggle) = nullptr;
    bool  (*TrackFX_FormatParamValueNormalized) (void* track, int fx, int param, double value, char* buf, int sz) = nullptr;
    bool  (*TrackFX_GetParamIdent) (void* track, int fx, int param, char* buf, int sz) = nullptr;
    double (*TrackFX_GetParamEx) (void* track, int fx, int param, double* minv, double* maxv, double* midv) = nullptr;
    int   (*TrackFX_GetPresetIndex) (void* track, int fx, int* numberOfPresetsOut) = nullptr;
    bool  (*TrackFX_GetPreset) (void* track, int fx, char* buf, int sz) = nullptr;
    bool  (*TrackFX_SetPresetByIndex) (void* track, int fx, int idx) = nullptr;
    bool  (*TrackFX_SetPreset) (void* track, int fx, const char* name) = nullptr;
    bool  (*TrackFX_NavigatePresets) (void* track, int fx, int move) = nullptr;
    void  (*TrackFX_GetUserPresetFilename) (void* track, int fx, char* buf, int sz) = nullptr;
    bool  (*EnumInstalledFX) (int index, const char** nameOut, const char** identOut) = nullptr;
    const char* (*GetAppVersion)() = nullptr;
    double (*GetMediaTrackInfo_Value) (void* track, const char* parm) = nullptr;
    int   (*GetPlayStateEx) (void* proj) = nullptr;
    bool  (*SetMediaTrackInfo_Value) (void* track, const char* parm, double v) = nullptr;
    const char* (*GetResourcePath)() = nullptr;
    bool  (*GetSetMediaTrackInfo_String) (void* track, const char* parm, char* str, bool set) = nullptr;
    int   (*CreateTrackSend) (void* track, void* dest) = nullptr;                                   // v1.18.118
    bool  (*RemoveTrackSend) (void* track, int category, int idx) = nullptr;
    int   (*GetTrackNumSends) (void* track, int category) = nullptr;
    void* (*GetSetTrackSendInfo) (void* track, int category, int idx, const char* parm, void* set) = nullptr;
    bool  (*SetTrackSendInfo_Value) (void* track, int category, int idx, const char* parm, double v) = nullptr;
    double (*GetTrackSendInfo_Value) (void* track, int category, int idx, const char* parm) = nullptr;   // v1.18.145
    void  (*TrackList_AdjustWindows) (bool isMinor) = nullptr;                                     // v1.18.136
    int   (*CountTrackMediaItems) (void* track) = nullptr;                                          // v1.18.137
    // v1.18.139 : fenêtre MIDI, noms des CC, bouton « Pédales »
    void* (*MIDIEditor_GetActive)() = nullptr;
    void* (*MIDIEditor_GetTake) (void* editor) = nullptr;
    bool  (*MIDIEditor_OnCommand) (void* editor, int cmd) = nullptr;
    void* (*GetMediaItemTake_Item) (void* take) = nullptr;
    void* (*GetMediaItem_Track) (void* item) = nullptr;
    bool  (*GetSetMediaItemInfo_String) (void* item, const char* parm, char* str, bool set) = nullptr;
    bool  (*GetItemStateChunk) (void* item, char* buf, int sz, bool isUndo) = nullptr;
    bool  (*SetItemStateChunk) (void* item, const char* str, bool isUndo) = nullptr;
    const char* (*GetTrackMIDINoteNameEx) (void* proj, void* track, int pitch, int chan) = nullptr;
    bool  (*SetTrackMIDINoteNameEx) (void* proj, void* track, int pitch, int chan, const char* name) = nullptr;
    int   (*GetThemeColor) (const char* key, int flags) = nullptr;
    int   (*SetThemeColor) (const char* key, int col, int flags) = nullptr;
    void  (*ColorFromNative) (int col, int* r, int* g, int* b) = nullptr;
    int   (*ColorToNative) (int r, int g, int b) = nullptr;
    int   (*AddRemoveReaScript) (bool add, int section, const char* fn, bool commit) = nullptr;
    const char* (*ReverseNamedCommandLookup) (int cmd) = nullptr;
    const char* (*GetExtState) (const char* section, const char* key) = nullptr;
    void  (*SetExtState) (const char* section, const char* key, const char* value, bool persist) = nullptr;
    bool  (*SetToggleCommandState) (int section, int cmd, int state) = nullptr;
    int   (*GetToggleCommandStateEx) (int section, int cmd) = nullptr;                              // v1.19.2
    const char* (*get_ini_file)() = nullptr;
    void  (*RefreshToolbar2) (int section, int cmd) = nullptr;
    int   (*GetNumMIDIInputs)() = nullptr;                                                       // v1.18.134
    bool  (*GetLastTouchedFX) (int* tracknumber, int* fxnumber, int* paramnumber) = nullptr;      // v1.19.0
    double (*Master_GetTempo)() = nullptr;
    void  (*SetCurrentBPM) (void* proj, double bpm, bool wantUndo) = nullptr;
    bool  (*GetMIDIInputName) (int dev, char* nameOut, int sz) = nullptr;

    bool core() const
    {
        return TrackFX_GetCount != nullptr && TrackFX_GetFXName != nullptr && TrackFX_GetEnabled != nullptr
            && TrackFX_SetEnabled != nullptr && TrackFX_AddByName != nullptr && TrackFX_Delete != nullptr
            && TrackFX_CopyToTrack != nullptr && TrackFX_Show != nullptr && TrackFX_GetParamNormalized != nullptr
            && TrackFX_GetFXGUID != nullptr && guidToString != nullptr;
    }
    bool presets() const
    {
        return GetTrackStateChunk != nullptr && SetTrackStateChunk != nullptr
            && (InsertTrackInProject != nullptr || InsertTrackAtIndex != nullptr)
            && DeleteTrack != nullptr && GetTrack != nullptr && CountTracks != nullptr;
    }
};

ReaperBridge::ReaperBridge (std::function<double()> token) : api (std::make_unique<Api>()), tokenFn (std::move (token)) {}

ReaperBridge::~ReaperBridge()
{
    if (reaper != nullptr) rh (reaper)->release();
}

void ReaperBridge::attach (Steinberg::FUnknown* host)
{
    if (host == nullptr) return;
    void* obj = nullptr;
    if (host->queryInterface (kReaperHostIID, &obj) != Steinberg::kResultOk || obj == nullptr)
        return;                                // pas REAPER : Octopus reste inactif
    if (reaper != nullptr) rh (reaper)->release();
    reaper = obj;                              // queryInterface a déjà ajouté une référence
    resolve();
}

template <typename Fn>
static void getApi (void* host, Fn& fn, const char* name)
{
    void* p = rh (host)->getReaperApi (name);
    fn = reinterpret_cast<Fn> (p);
}

void ReaperBridge::resolve()
{
    auto& a = *api;
    getApi (reaper, a.TrackFX_GetCount, "TrackFX_GetCount");
    getApi (reaper, a.TrackFX_GetRecCount, "TrackFX_GetRecCount");
    getApi (reaper, a.TrackFX_GetFXName, "TrackFX_GetFXName");
    getApi (reaper, a.TrackFX_GetNamedConfigParm, "TrackFX_GetNamedConfigParm");
    getApi (reaper, a.TrackFX_SetNamedConfigParm, "TrackFX_SetNamedConfigParm");
    getApi (reaper, a.TrackFX_GetEnabled, "TrackFX_GetEnabled");
    getApi (reaper, a.TrackFX_SetEnabled, "TrackFX_SetEnabled");
    getApi (reaper, a.TrackFX_GetOffline, "TrackFX_GetOffline");
    getApi (reaper, a.TrackFX_SetOffline, "TrackFX_SetOffline");
    getApi (reaper, a.TrackFX_GetOpen, "TrackFX_GetOpen");
    getApi (reaper, a.TrackFX_GetFXGUID, "TrackFX_GetFXGUID");
    getApi (reaper, a.TrackFX_GetNumParams, "TrackFX_GetNumParams");
    getApi (reaper, a.TrackFX_GetParamName, "TrackFX_GetParamName");
    getApi (reaper, a.TrackFX_GetFormattedParamValue, "TrackFX_GetFormattedParamValue");
    getApi (reaper, a.TrackFX_GetParamNormalized, "TrackFX_GetParamNormalized");
    getApi (reaper, a.TrackFX_SetParamNormalized, "TrackFX_SetParamNormalized");
    getApi (reaper, a.TrackFX_GetParam, "TrackFX_GetParam");
    getApi (reaper, a.TrackFX_SetParam, "TrackFX_SetParam");
    getApi (reaper, a.TrackFX_AddByName, "TrackFX_AddByName");
    getApi (reaper, a.TrackFX_Delete, "TrackFX_Delete");
    getApi (reaper, a.TrackFX_CopyToTrack, "TrackFX_CopyToTrack");
    getApi (reaper, a.TrackFX_Show, "TrackFX_Show");
    getApi (reaper, a.TrackFX_GetFloatingWindow, "TrackFX_GetFloatingWindow");   // facultatif (premier plan)
    getApi (reaper, a.guidToString, "guidToString");
    getApi (reaper, a.GetTrackName, "GetTrackName");
    getApi (reaper, a.ValidatePtr2, "ValidatePtr2");
    getApi (reaper, a.Undo_BeginBlock2, "Undo_BeginBlock2");
    getApi (reaper, a.Undo_EndBlock2, "Undo_EndBlock2");
    getApi (reaper, a.MarkProjectDirty, "MarkProjectDirty");
    getApi (reaper, a.PreventUIRefresh, "PreventUIRefresh");
    getApi (reaper, a.GetTrackStateChunk, "GetTrackStateChunk");
    getApi (reaper, a.SetTrackStateChunk, "SetTrackStateChunk");
    getApi (reaper, a.InsertTrackInProject, "InsertTrackInProject");
    getApi (reaper, a.InsertTrackAtIndex, "InsertTrackAtIndex");
    getApi (reaper, a.DeleteTrack, "DeleteTrack");
    getApi (reaper, a.GetTrack, "GetTrack");
    getApi (reaper, a.CountTracks, "CountTracks");
    getApi (reaper, a.TrackFX_GetParameterStepSizes, "TrackFX_GetParameterStepSizes");
    getApi (reaper, a.TrackFX_FormatParamValueNormalized, "TrackFX_FormatParamValueNormalized");
    getApi (reaper, a.TrackFX_GetParamIdent, "TrackFX_GetParamIdent");
    getApi (reaper, a.TrackFX_GetParamEx, "TrackFX_GetParamEx");
    getApi (reaper, a.TrackFX_GetPresetIndex, "TrackFX_GetPresetIndex");
    getApi (reaper, a.TrackFX_GetPreset, "TrackFX_GetPreset");
    getApi (reaper, a.TrackFX_SetPresetByIndex, "TrackFX_SetPresetByIndex");
    getApi (reaper, a.TrackFX_SetPreset, "TrackFX_SetPreset");
    getApi (reaper, a.TrackFX_NavigatePresets, "TrackFX_NavigatePresets");
    getApi (reaper, a.TrackFX_GetUserPresetFilename, "TrackFX_GetUserPresetFilename");
    getApi (reaper, a.EnumInstalledFX, "EnumInstalledFX");
    getApi (reaper, a.GetAppVersion, "GetAppVersion");
    getApi (reaper, a.GetMediaTrackInfo_Value, "GetMediaTrackInfo_Value");
    getApi (reaper, a.GetPlayStateEx, "GetPlayStateEx");
    getApi (reaper, a.SetMediaTrackInfo_Value, "SetMediaTrackInfo_Value");
    getApi (reaper, a.GetResourcePath, "GetResourcePath");
    getApi (reaper, a.GetSetMediaTrackInfo_String, "GetSetMediaTrackInfo_String");
    getApi (reaper, a.CreateTrackSend, "CreateTrackSend");
    getApi (reaper, a.RemoveTrackSend, "RemoveTrackSend");
    getApi (reaper, a.GetTrackNumSends, "GetTrackNumSends");
    getApi (reaper, a.GetSetTrackSendInfo, "GetSetTrackSendInfo");
    getApi (reaper, a.SetTrackSendInfo_Value, "SetTrackSendInfo_Value");
    getApi (reaper, a.GetTrackSendInfo_Value, "GetTrackSendInfo_Value");
    getApi (reaper, a.TrackList_AdjustWindows, "TrackList_AdjustWindows");
    getApi (reaper, a.CountTrackMediaItems, "CountTrackMediaItems");
    getApi (reaper, a.GetNumMIDIInputs, "GetNumMIDIInputs");
    getApi (reaper, a.MIDIEditor_GetActive, "MIDIEditor_GetActive");
    getApi (reaper, a.MIDIEditor_GetTake, "MIDIEditor_GetTake");
    getApi (reaper, a.MIDIEditor_OnCommand, "MIDIEditor_OnCommand");
    getApi (reaper, a.GetMediaItemTake_Item, "GetMediaItemTake_Item");
    getApi (reaper, a.GetMediaItem_Track, "GetMediaItem_Track");
    getApi (reaper, a.GetSetMediaItemInfo_String, "GetSetMediaItemInfo_String");
    getApi (reaper, a.GetItemStateChunk, "GetItemStateChunk");
    getApi (reaper, a.SetItemStateChunk, "SetItemStateChunk");
    getApi (reaper, a.GetTrackMIDINoteNameEx, "GetTrackMIDINoteNameEx");
    getApi (reaper, a.SetTrackMIDINoteNameEx, "SetTrackMIDINoteNameEx");
    getApi (reaper, a.GetThemeColor, "GetThemeColor");
    getApi (reaper, a.SetThemeColor, "SetThemeColor");
    getApi (reaper, a.ColorFromNative, "ColorFromNative");
    getApi (reaper, a.ColorToNative, "ColorToNative");
    getApi (reaper, a.AddRemoveReaScript, "AddRemoveReaScript");
    getApi (reaper, a.ReverseNamedCommandLookup, "ReverseNamedCommandLookup");
    getApi (reaper, a.GetExtState, "GetExtState");
    getApi (reaper, a.SetExtState, "SetExtState");
    getApi (reaper, a.SetToggleCommandState, "SetToggleCommandState");
    getApi (reaper, a.GetToggleCommandStateEx, "GetToggleCommandStateEx");
    getApi (reaper, a.get_ini_file, "get_ini_file");
    getApi (reaper, a.RefreshToolbar2, "RefreshToolbar2");
    getApi (reaper, a.GetMIDIInputName, "GetMIDIInputName");
    getApi (reaper, a.GetLastTouchedFX, "GetLastTouchedFX");
    getApi (reaper, a.Master_GetTempo, "Master_GetTempo");
    getApi (reaper, a.SetCurrentBPM, "SetCurrentBPM");
}

// la piste qui héberge CETTE instance (pas les autres pistes du projet) : armée ? REAPER enregistre-t-il ?
int ReaperBridge::recState()
{
    void* t = home != nullptr ? home : track;                     // v1.18.118 : la piste d'Octopus, pas l'emplacement
    if (t == nullptr || api->GetMediaTrackInfo_Value == nullptr) return 0;
    if (api->GetMediaTrackInfo_Value (t, "I_RECARM") < 0.5) return 0;
    const int ps = api->GetPlayStateEx != nullptr ? api->GetPlayStateEx (project) : 0;   // &4 : enregistrement
    return (ps & 4) != 0 ? 2 : 1;
}

juce::File ReaperBridge::routingFolder()
{
    if (api->GetResourcePath == nullptr) return {};
    const auto p = utf8 (api->GetResourcePath());
    if (p.isEmpty()) return {};
    return juce::File (p).getChildFile ("Effects").getChildFile ("NINE HANDS").getChildFile ("Routing");
}

// voies parallèles : la piste doit avoir assez de canaux (jamais réduits)
void ReaperBridge::ensureChannels (int n)
{
    if (track == nullptr || api->GetMediaTrackInfo_Value == nullptr || api->SetMediaTrackInfo_Value == nullptr) return;
    if (api->GetMediaTrackInfo_Value (track, "I_NCHAN") < (double) n - 0.5) api->SetMediaTrackInfo_Value (track, "I_NCHAN", (double) n);
}

juce::String ReaperBridge::reaperVersion()
{
    return api->GetAppVersion != nullptr ? utf8 (api->GetAppVersion()) : juce::String();
}

int ReaperBridge::rawCount (bool rec)
{
    if (track == nullptr) return 0;
    if (rec) return api->TrackFX_GetRecCount != nullptr ? api->TrackFX_GetRecCount (track) : 0;
    return api->TrackFX_GetCount (track);
}

bool ReaperBridge::validIndex (int i)
{
    return track != nullptr && i >= 0 && i < count();
}

bool ReaperBridge::looksLikeOctopus (int raw)
{
    char buf[1024] = {};
    auto has = [&] { return utf8 (buf).containsIgnoreCase ("Octopus"); };
    if (api->TrackFX_GetNamedConfigParm != nullptr && api->TrackFX_GetNamedConfigParm (track, raw, "fx_name", buf, (int) sizeof (buf)) && has())
        return true;
    buf[0] = 0;
    if (api->TrackFX_GetNamedConfigParm != nullptr && api->TrackFX_GetNamedConfigParm (track, raw, "fx_ident", buf, (int) sizeof (buf)) && has())
        return true;
    buf[0] = 0;
    return api->TrackFX_GetFXName (track, raw, buf, (int) sizeof (buf)) && has();
}

// Retrouve CETTE instance dans la chaîne : son paramètre 0 ("instance") vaut un jeton aléatoire propre à l'instance.
bool ReaperBridge::locateSelf()
{
    // v1.18.145 : même piste, même nombre d'effets, même identifiant à la même place : c'est toujours cette instance.
    // La recherche complète (qui voit aussi une copie d'Octopus portant le même jeton) est refaite 1 à 2 fois par seconde
    auto& mm = selfMemo;
    if (mm.raw >= 0 && mm.track == track && nowMs() - mm.ms < 700.0 && rawCount (mm.flag != 0) == mm.count
        && guidOf (track, mm.raw | mm.flag) == mm.guid)
    {
        selfRaw = mm.raw; chainFlag = mm.flag; clash = false;
        return true;
    }
    mm.raw = -1;
    selfRaw = -1; chainFlag = 0; clash = false;
    const double mine = tokenFn ? tokenFn() : -1.0;
    for (int pass = 0; pass < 2 && selfRaw < 0; ++pass)
    {
        const int flag = pass == 0 ? 0 : kRecFlag;
        const int n = rawCount (pass == 1);
        int matches = 0, best = -1;
        double bestErr = 1.0;
        for (int i = 0; i < n; ++i)
        {
            if (! looksLikeOctopus (i | flag)) continue;
            // paramètre "Octopus ID" : le premier du plugin (vérifié par son nom si REAPER donne les noms)
            int idParam = 0;
            if (api->TrackFX_GetParamName != nullptr && api->TrackFX_GetNumParams != nullptr)
            {
                const int np = juce::jmin (16, api->TrackFX_GetNumParams (track, i | flag));
                for (int p = 0; p < np; ++p)
                {
                    char pn[128] = {};
                    if (api->TrackFX_GetParamName (track, i | flag, p, pn, (int) sizeof (pn)) && juce::String (pn) == "Octopus ID") { idParam = p; break; }
                }
            }
            const double err = std::abs (api->TrackFX_GetParamNormalized (track, i | flag, idParam) - mine);
            if (err < 2.0e-6) { ++matches; if (err < bestErr) { bestErr = err; best = i; } }
        }
        if (best >= 0) { selfRaw = best; chainFlag = flag; clash = matches > 1; }
    }
    if (selfRaw >= 0 && ! clash)
    {
        mm.track = track; mm.raw = selfRaw; mm.flag = chainFlag; mm.count = rawCount (chainFlag != 0);
        mm.guid = guidOf (track, selfRaw | chainFlag); mm.ms = nowMs();
        if (mm.guid.isEmpty()) mm.raw = -1;
    }
    return selfRaw >= 0;
}

bool ReaperBridge::ready()
{
    if (reaper == nullptr) { status = "Octopus works inside REAPER only"; track = nullptr; return false; }
    if (! api->core())
    {
        status = "REAPER 6.37 or newer is needed";
        track = nullptr; return false;
    }
    auto* r = rh (reaper);
    if (r->getReaperParent (2) != nullptr)
    {
        status = "Octopus drives track FX (not take FX)";
        track = nullptr; return false;
    }
    project = r->getReaperParent (3);
    track = r->getReaperParent (1);
    if (track != nullptr && api->ValidatePtr2 != nullptr && ! api->ValidatePtr2 (project, track, "MediaTrack*"))
        track = nullptr;
    if (track == nullptr) { status = "Waiting for the track..."; return false; }

    home = track;
    if (! locateSelf())
    {
        // pas encore visible dans la chaîne (insertion en cours) : on attend plutôt que de risquer une erreur d'indice
        status = "Looking for Octopus in the FX chain...";
        return false;
    }
    status = chainFlag != 0 ? "REAPER - input FX" : "REAPER";
    if (selfGuid.isEmpty()) selfGuid = guidOf (track, selfRaw | chainFlag);
    // v1.18.118 : preset pré-chargé actif -> Octopus pilote la chaîne de sa piste cachée (le repère y tient sa place)
    if (slotWanted >= 0 && chainFlag == 0)
    {
        if (auto* st = slotTrack (slotWanted))
        {
            const int m = markerIndex (st);
            if (m >= 0) { track = st; selfRaw = m; status = "REAPER - preloaded"; }
        }
    }
    return true;
}

juce::String ReaperBridge::trackName()
{
    void* t = home != nullptr ? home : track;
    if (t == nullptr || api->GetTrackName == nullptr) return {};
    char buf[512] = {};
    api->GetTrackName (t, buf, (int) sizeof (buf));
    return utf8 (buf);
}

int ReaperBridge::count()
{
    const int n = rawCount (chainFlag != 0);
    return chainFlag == 0 && track != nullptr && levelIndex (track, n) >= 0 ? n - 1 : n;          // v1.19.0 : l'effet de niveau ne se voit pas
}

// ------------------------------------------------------------------ v1.19.0 : niveau de sortie d'un preset
int ReaperBridge::levelIndex (void* tr, int n)
{
    if (tr == nullptr) return -1;
    if (n < 0) n = api->TrackFX_GetCount (tr);
    auto& m = levelMemo[tr];
    // appelé à chaque lecture de la chaîne : tant que le nombre d'effets ne change pas, la réponse est gardée 0,3 s
    if (m.count == n && nowMs() - m.ms < (m.raw < 0 ? 3000.0 : 300.0)) return m.raw;
    if (m.count == n && m.raw >= 0 && guidOf (tr, m.raw) == m.guid) { m.ms = nowMs(); return m.raw; }
    if (levelMemo.size() > 64) { levelMemo.clear(); return levelIndex (tr); }
    int at = -1;
    for (int i = n; --i >= 0 && at < 0;)
    {
        char buf[1024] = {};
        if (! (api->TrackFX_GetNamedConfigParm != nullptr && api->TrackFX_GetNamedConfigParm (tr, i, "fx_name", buf, (int) sizeof (buf))))
            api->TrackFX_GetFXName (tr, i, buf, (int) sizeof (buf));
        if (Routing::isLevel (utf8 (buf))) at = i;
    }
    if (at >= 0 && at < n - 1) { api->TrackFX_CopyToTrack (tr, at, tr, n - 1, true); at = n - 1; }      // un effet ajouté après lui : il repasse au bout
    m.count = n; m.raw = at; m.ms = nowMs();
    m.guid = at >= 0 ? guidOf (tr, at) : juce::String();
    return at;
}

int ReaperBridge::addLevel (void* tr)
{
    if (tr == nullptr || ! Routing::install (routingFolder())) return -1;
    const int pos = api->TrackFX_AddByName (tr, ("JS:NINE HANDS/Routing/" + juce::String (Routing::levelFile())).toRawUTF8(), false, -1);
    levelMemo.erase (tr);
    selfMemo.raw = -1;
    if (pos < 0) return -1;
    if (api->TrackFX_GetOpen != nullptr && api->TrackFX_GetOpen (tr, pos)) api->TrackFX_Show (tr, pos, 2);      // REAPER peut ouvrir la fenêtre d'un effet ajouté
    return levelIndex (tr);
}

bool ReaperBridge::setLevel (int slot, double dB)
{
    if (juce::isPositiveAndBelow (slot, 8)) levelWant[slot] = dB;
    if (! ready() || chainFlag != 0 || api->TrackFX_SetParam == nullptr || api->TrackFX_GetParam == nullptr) return false;
    void* tr = slot < 0 ? track : slotTrack (slot);
    if (tr == nullptr) return false;
    int r = levelIndex (tr);
    if (r < 0)
    {
        if (std::abs (dB) < 0.05) return true;                                 // 0 dB : aucun effet à ajouter
        r = addLevel (tr);
        if (r < 0) return false;
    }
    double mn = 0, mx = 0;
    if (std::abs (api->TrackFX_GetParam (tr, r, Routing::lvGain, &mn, &mx) - dB) > 0.001) api->TrackFX_SetParam (tr, r, Routing::lvGain, dB);
    if (api->TrackFX_GetEnabled != nullptr && ! api->TrackFX_GetEnabled (tr, r)) api->TrackFX_SetEnabled (tr, r, true);
    return true;
}

// presets pré-chargés : la piste d'Octopus envoie le son de la guitare aux presets, elle ne doit rien y changer
void ReaperBridge::dropHomeLevel()
{
    if (! ready() || home == nullptr || chainFlag != 0) return;
    if (const int r = levelIndex (home); r >= 0) { api->TrackFX_Delete (home, r); levelMemo.erase (home); selfMemo.raw = -1; ready(); }
}

bool ReaperBridge::meter (int session)
{
    if (! ready() || chainFlag != 0 || api->TrackFX_SetParam == nullptr) return false;
    int r = levelIndex (track);
    if (r < 0) { if (session == 0) return true; r = addLevel (track); }
    return r >= 0 && api->TrackFX_SetParam (track, r, Routing::lvSession, (double) session);
}

bool ReaperBridge::loudness (double& lufs, double& seconds)
{
    if (track == nullptr || api->TrackFX_GetParam == nullptr) return false;
    const int r = levelIndex (track);
    if (r < 0) return false;
    double mn = 0, mx = 0;
    lufs = api->TrackFX_GetParam (track, r, Routing::lvLoudness, &mn, &mx);
    seconds = api->TrackFX_GetParam (track, r, Routing::lvSeconds, &mn, &mx);
    return true;
}

// ------------------------------------------------------------------ v1.19.0 : dernier réglage touché, tempo
bool ReaperBridge::lastTouched (int& index, int& param)
{
    if (track == nullptr || api->GetLastTouchedFX == nullptr || api->GetMediaTrackInfo_Value == nullptr) return false;
    int tn = -1, fn = -1, pn = -1;
    if (! api->GetLastTouchedFX (&tn, &fn, &pn) || (tn >> 16) != 0 || fn < 0 || pn < 0) return false;       // mot haut : effet d'un objet
    if ((fn & ~0xffffff) != chainFlag || tn != (int) api->GetMediaTrackInfo_Value (track, "IP_TRACKNUMBER")) return false;
    fn &= 0xffffff;
    if (fn >= count() || fn == selfRaw) return false;
    index = fn; param = pn;
    return true;
}

double ReaperBridge::tempo() { return api != nullptr && api->Master_GetTempo != nullptr ? api->Master_GetTempo() : 0.0; }

bool ReaperBridge::setTempo (double bpm, bool undoPoint)
{
    if (api == nullptr || api->SetCurrentBPM == nullptr) return false;
    api->SetCurrentBPM (project, bpm, undoPoint);
    return true;
}

bool ReaperBridge::recording() { return api != nullptr && api->GetPlayStateEx != nullptr && (api->GetPlayStateEx (project) & 4) != 0; }

FxInfo ReaperBridge::info (int i)
{
    FxInfo f;
    if (! validIndex (i)) return f;
    auto& a = *api;
    const int raw = i | chainFlag;
    char buf[1024] = {};
    if (a.TrackFX_GetFXName (track, raw, buf, (int) sizeof (buf))) f.name = utf8 (buf);
    f.guid = guidOf (track, raw);
    // nom d'origine : il ne change pas pour un effet donné (relu toutes les 10 s au cas où)
    if (nowMs() - fxNamesMs > 10000.0) { fxNames.clear(); fxNamesMs = nowMs(); }
    if (const auto it = fxNames.find (f.guid); it != fxNames.end() && f.guid.isNotEmpty()) f.original = it->second;
    else
    {
        buf[0] = 0;
        if (a.TrackFX_GetNamedConfigParm != nullptr && a.TrackFX_GetNamedConfigParm (track, raw, "fx_name", buf, (int) sizeof (buf)))
            f.original = utf8 (buf);
        if (f.original.isNotEmpty() && f.guid.isNotEmpty()) fxNames[f.guid] = f.original;
    }
    if (f.original.isEmpty()) f.original = f.name;
    buf[0] = 0;
    if (a.TrackFX_GetNamedConfigParm != nullptr && a.TrackFX_GetNamedConfigParm (track, raw, "parallel", buf, (int) sizeof (buf)))
        f.parallel = juce::String (buf).getIntValue();
    f.enabled = a.TrackFX_GetEnabled (track, raw);
    f.offline = a.TrackFX_GetOffline != nullptr && a.TrackFX_GetOffline (track, raw);
    f.open = a.TrackFX_GetOpen != nullptr && a.TrackFX_GetOpen (track, raw);
    f.isSelf = (i == selfRaw);
    return f;
}

void ReaperBridge::setEnabled (int i, bool on)
{
    if (validIndex (i) && i != selfRaw) api->TrackFX_SetEnabled (track, i | chainFlag, on);
}

void ReaperBridge::setOffline (int i, bool off)
{
    if (validIndex (i) && i != selfRaw && api->TrackFX_SetOffline != nullptr) api->TrackFX_SetOffline (track, i | chainFlag, off);
}

void ReaperBridge::setParallel (int i, int mode)
{
    if (validIndex (i) && api->TrackFX_SetNamedConfigParm != nullptr)
        api->TrackFX_SetNamedConfigParm (track, i | chainFlag, "parallel", juce::String (mode).toRawUTF8());
}

int ReaperBridge::add (const juce::String& fxName, int insertAt)
{
    if (track == nullptr) return -1;
    // instantiate <= -1000 : position d'insertion (-1000 = premier de la chaîne, -1001 = deuxième...)
    const int at = juce::jlimit (0, count(), insertAt);
    const int pos = api->TrackFX_AddByName (track, fxName.toRawUTF8(), chainFlag != 0, -1000 - at);
    return pos < 0 ? -1 : (pos & 0xffffff);
}

bool ReaperBridge::remove (int i)
{
    if (! validIndex (i) || selfRaw < 0 || i == selfRaw) return false;      // jamais Octopus lui-même
    const bool ok = api->TrackFX_Delete (track, i | chainFlag);
    if (ok && i < selfRaw) --selfRaw;
    return ok;
}

void ReaperBridge::move (int from, int to)
{
    if (! validIndex (from) || to < 0 || from == to) return;
    to = juce::jmin (to, count() - 1);
    api->TrackFX_CopyToTrack (track, from | chainFlag, track, to | chainFlag, true);
    relocate();
}

void ReaperBridge::showWindow (int i, bool show)
{
    if (validIndex (i)) api->TrackFX_Show (track, i | chainFlag, show ? 3 : 2);
}

// fenêtre du plugin au premier plan : ouverte (flottante) si besoin, puis ramenée devant les autres fenêtres
void ReaperBridge::focusWindow (int i)
{
    if (! validIndex (i)) return;
    void* w = api->TrackFX_GetFloatingWindow != nullptr ? api->TrackFX_GetFloatingWindow (track, i | chainFlag) : nullptr;
   #if JUCE_WINDOWS
    if (w == nullptr) { api->TrackFX_Show (track, i | chainFlag, 3); w = api->TrackFX_GetFloatingWindow != nullptr ? api->TrackFX_GetFloatingWindow (track, i | chainFlag) : nullptr; }
    if (auto h = (HWND) w)
    {
        if (IsIconic (h)) ShowWindow (h, SW_RESTORE);
        SetWindowPos (h, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        SetForegroundWindow (h);
        BringWindowToTop (h);
    }
   #else
    if (w != nullptr) api->TrackFX_Show (track, i | chainFlag, 2);   // macOS : refermer puis rouvrir la ramène devant
    api->TrackFX_Show (track, i | chainFlag, 3);
   #endif
}

void ReaperBridge::muteUndo (bool m) { undoMuted = m; }
void ReaperBridge::markDirty() { if (api != nullptr && api->MarkProjectDirty != nullptr) api->MarkProjectDirty (project); }

void ReaperBridge::beginUndo()
{
    if (undoMuted) return;
    if (undoDepth++ == 0)
    {
        undoTouchedTracks = false;
        if (api->Undo_BeginBlock2 != nullptr) api->Undo_BeginBlock2 (project);
    }
}

void ReaperBridge::endUndo (const juce::String& what)
{
    if (undoMuted || undoDepth <= 0) return;
    if (--undoDepth == 0 && api->Undo_EndBlock2 != nullptr)
        api->Undo_EndBlock2 (project, ("Octopus: " + what).toRawUTF8(), undoTouchedTracks ? kUndoStateAll : kUndoStateFx);
}

// ------------------------------------------------------------------ paramètres
int ReaperBridge::numParams (int i)
{
    return validIndex (i) && api->TrackFX_GetNumParams != nullptr ? api->TrackFX_GetNumParams (track, i | chainFlag) : 0;
}

juce::String ReaperBridge::paramName (int i, int p)
{
    char buf[256] = {};
    if (validIndex (i) && api->TrackFX_GetParamName != nullptr) api->TrackFX_GetParamName (track, i | chainFlag, p, buf, (int) sizeof (buf));
    return utf8 (buf);
}

juce::String ReaperBridge::paramText (int i, int p)
{
    char buf[256] = {};
    if (validIndex (i) && api->TrackFX_GetFormattedParamValue != nullptr
        && api->TrackFX_GetFormattedParamValue (track, i | chainFlag, p, buf, (int) sizeof (buf)) && buf[0] != 0)
        return utf8 (buf);
    return juce::String (juce::roundToInt (getParam (i, p) * 100.0)) + " %";
}

double ReaperBridge::getParam (int i, int p)
{
    return validIndex (i) ? api->TrackFX_GetParamNormalized (track, i | chainFlag, p) : 0.0;
}

void ReaperBridge::setParam (int i, int p, double v)
{
    if (validIndex (i) && i != selfRaw && api->TrackFX_SetParamNormalized != nullptr)
        api->TrackFX_SetParamNormalized (track, i | chainFlag, p, juce::jlimit (0.0, 1.0, v));
}

bool ReaperBridge::getParamReal (int i, int p, double& v)
{
    if (! validIndex (i) || api->TrackFX_GetParam == nullptr) return false;
    double mn = 0, mx = 0;
    v = api->TrackFX_GetParam (track, i | chainFlag, p, &mn, &mx);
    return true;
}

bool ReaperBridge::setParamReal (int i, int p, double v)
{
    if (! validIndex (i) || i == selfRaw || api->TrackFX_SetParam == nullptr) return false;
    return api->TrackFX_SetParam (track, i | chainFlag, p, v);
}

// paramètre à crans (modes, interrupteurs...) : nombre de positions d'après les pas annoncés par le plugin
int ReaperBridge::paramSteps (int i, int p)
{
    if (! validIndex (i) || api->TrackFX_GetParameterStepSizes == nullptr) return 0;
    double step = 0, small = 0, large = 0;
    bool toggle = false;
    if (! api->TrackFX_GetParameterStepSizes (track, i | chainFlag, p, &step, &small, &large, &toggle)) return 0;
    if (toggle) return 2;
    if (step <= 0.0) return 0;
    double mn = 0.0, mx = 1.0, md = 0.0;
    if (api->TrackFX_GetParamEx != nullptr) api->TrackFX_GetParamEx (track, i | chainFlag, p, &mn, &mx, &md);
    const double n = (mx - mn) / step;
    if (! (n >= 1.0) || n > 2048.0) return 0;                // trop de crans : traité comme continu
    return (int) std::lround (n) + 1;
}

juce::String ReaperBridge::paramTextAt (int i, int p, double v)
{
    char buf[256] = {};
    if (validIndex (i) && api->TrackFX_FormatParamValueNormalized != nullptr
        && api->TrackFX_FormatParamValueNormalized (track, i | chainFlag, p, juce::jlimit (0.0, 1.0, v), buf, (int) sizeof (buf)))
        return utf8 (buf);
    return {};
}

juce::String ReaperBridge::paramIdent (int i, int p)
{
    char buf[256] = {};
    if (validIndex (i) && api->TrackFX_GetParamIdent != nullptr) api->TrackFX_GetParamIdent (track, i | chainFlag, p, buf, (int) sizeof (buf));
    return utf8 (buf);
}

// ------------------------------------------------------------------ presets (état complet de la chaîne)
bool ReaperBridge::trackChunk (void* tr, juce::String& out)
{
    // l'état peut être gros (plugins avec échantillons / IR) : tampon agrandi jusqu'à ce qu'il ne soit pas plein
    // v1.18.100 : commence à la taille de la dernière lecture (une seule lecture au lieu de 2 ou 3 : chaque lecture
    // demande leur état à tous les plugins de la piste)
    const int start = juce::jlimit (1 << 20, 1 << 28, juce::nextPowerOfTwo (lastChunkSize + lastChunkSize / 4 + 4096));
    for (int size = start; size <= (1 << 28); size <<= 2)
    {
        juce::HeapBlock<char> buf ((size_t) size, true);
        if (! api->GetTrackStateChunk (tr, buf.get(), size, false)) return false;
        const auto len = strnlen (buf.get(), (size_t) size);
        if ((int) len < size - 1)
        {
            if (tr == track) lastChunkSize = (int) len;
            out = juce::String (juce::CharPointer_UTF8 (buf.get()), len);
            return true;
        }
    }
    return false;
}

bool ReaperBridge::capture (juce::StringArray& entries, int& selfPos, juce::String& error)
{
    entries.clear(); selfPos = 0;
    if (! ready()) { error = status; return false; }
    if (! api->presets()) { error = "REAPER 6.37 or newer is needed for presets"; return false; }

    juce::String chunk;
    if (! trackChunk (track, chunk)) { error = "Could not read the track state"; return false; }
    juce::StringArray all;
    ChainChunk::extract (chunk, chainFlag != 0, all);
    if (all.size() != rawCount (chainFlag != 0))
    {
        error = "FX chain not readable (" + juce::String (all.size()) + " / " + juce::String (rawCount (chainFlag != 0)) + ")";
        return false;
    }
    if (all.size() == count() + 1) all.remove (all.size() - 1);          // v1.19.0 : le niveau est un réglage du preset, pas un effet
    for (int i = 0; i < all.size(); ++i)
    {
        if (i == selfRaw) { selfPos = entries.size(); continue; }
        entries.add (all[i]);
    }
    return true;
}

// Les effets d'un preset sont recréés avec REAPER lui-même (aucune conversion maison des réglages) :
//   1. une piste temporaire reçoit ces effets dans son état (SetTrackStateChunk) ;
//   2. chaque effet est déplacé vers sa position dans la chaîne d'Octopus (TrackFX_CopyToTrack) ;
//   3. la piste temporaire est supprimée.
// Octopus n'est jamais recréé ni déplacé (son état et ses presets restent en place).
bool ReaperBridge::insertEntries (const juce::Array<EntryInsert>& items, juce::String& error)
{
    if (items.isEmpty()) return true;
    if (! ready()) { error = status; return false; }
    if (! api->presets()) { error = "REAPER 6.37 or newer is needed for presets"; return false; }

    juce::StringArray entries;
    for (auto& it : items) entries.add (it.entry);

    if (api->PreventUIRefresh != nullptr) api->PreventUIRefresh (1);
    undoTouchedTracks = true;
    const int idx = api->CountTracks (project);
    if (api->InsertTrackInProject != nullptr) api->InsertTrackInProject (project, idx, 0);   // sans effets ni enveloppes par défaut
    else api->InsertTrackAtIndex (idx, false);
    void* temp = api->GetTrack (project, idx);
    bool ok = false;
    if (temp == nullptr || temp == track) error = "Could not create the temporary track";
    else
    {
        juce::String tc;
        if (! trackChunk (temp, tc)) error = "Could not read the temporary track";
        else if (ChainChunk::hasChain (tc, false)) error = "Temporary track is not empty";
        else if (! api->SetTrackStateChunk (temp, ChainChunk::withChain (tc, entries).toRawUTF8(), false))
            error = "REAPER refused the preset";
        else
        {
            const int n = api->TrackFX_GetCount (temp);
            // Plugin absent (désinstallé) : REAPER ne charge pas cet effet. On retrouve alors quel effet du preset
            // correspond à chaque effet chargé (par son nom) pour placer les autres au bon endroit.
            std::vector<int> entryOf ((size_t) n);
            for (int j = 0; j < n; ++j) entryOf[(size_t) j] = j;
            juce::StringArray missing;
            if (n != entries.size())
            {
                auto core = [] (juce::String x)
                {
                    x = x.trim();
                    const int colon = x.indexOfChar (':');
                    if (colon > 0 && colon < 7) x = x.substring (colon + 1).trim();
                    if (x.endsWithChar (')') && x.lastIndexOfChar ('(') > 0) x = x.substring (0, x.lastIndexOfChar ('(')).trim();
                    return x.toLowerCase();
                };
                bool mapped = true;
                int k = 0;
                for (int j = 0; j < n && mapped; ++j)
                {
                    char buf[1024] = {};
                    if (! (api->TrackFX_GetNamedConfigParm != nullptr && api->TrackFX_GetNamedConfigParm (temp, j, "fx_name", buf, (int) sizeof (buf))))
                        api->TrackFX_GetFXName (temp, j, buf, (int) sizeof (buf));
                    const auto name = core (utf8 (buf));
                    while (k < entries.size() && core (ChainChunk::displayName (entries[k])) != name)
                        missing.add (ChainChunk::displayName (entries[k++]));
                    if (k >= entries.size()) mapped = false;
                    else entryOf[(size_t) j] = k++;
                }
                while (mapped && k < entries.size()) missing.add (ChainChunk::displayName (entries[k++]));
                if (! mapped)                                   // noms non comparables : ordre conservé
                {
                    missing.clear();
                    for (int j = 0; j < n; ++j) entryOf[(size_t) j] = j;
                }
                error = missing.isEmpty() ? "Some plug-ins of the preset are missing (" + juce::String (n) + " / " + juce::String (entries.size()) + ")"
                                          : "Missing plug-in : " + missing.joinIntoString (", ");
            }
            // positions finales : un effet absent ne prend pas sa place, les suivants remontent d'autant
            int skipped = 0, prev = -1;
            for (int j = 0; j < n; ++j)
            {
                const int e = entryOf[(size_t) j];
                skipped += e - prev - 1;
                prev = e;
                const int at = juce::jlimit (0, count(), items[e].at - skipped);
                api->TrackFX_CopyToTrack (temp, 0, track, at | chainFlag, true);
                if (at <= selfRaw) ++selfRaw;
            }
            ok = n == entries.size();
        }
        api->DeleteTrack (temp);
    }
    if (api->PreventUIRefresh != nullptr) api->PreventUIRefresh (-1);
    relocate();
    return ok;
}

// ------------------------------------------------------------------ presets d'un plugin
bool ReaperBridge::namedBig (int raw, const char* key, juce::String& out)
{
    if (api->TrackFX_GetNamedConfigParm == nullptr) return false;
    // v1.18.112 : REAPER répond « faux » quand le tampon est trop petit pour l'état (au lieu de le tronquer) : on
    // agrandit donc aussi dans ce cas. Avant, l'arrêt au premier « faux » (64 Ko) faisait qu'Ampire et ses captures
    // NAM (plusieurs centaines de Ko) n'avaient jamais leur état gardé : il était rechargé à chaque changement de preset.
    // Départ à la taille de la dernière lecture réussie, tampon non effacé (seul le zéro final compte).
    const int start = juce::jlimit (1 << 16, 1 << 26, juce::nextPowerOfTwo (lastStateSize + lastStateSize / 4 + 1024));
    for (int size = start; size <= (1 << 26); size <<= 2)
    {
        juce::HeapBlock<char> buf ((size_t) size);
        buf[0] = 0; buf[size - 1] = 0;
        const bool ok = api->TrackFX_GetNamedConfigParm (track, raw, key, buf.get(), size);
        const auto len = strnlen (buf.get(), (size_t) size);
        if (ok && (int) len < size - 1)
        {
            out = juce::String (juce::CharPointer_UTF8 (buf.get()), len);
            if (out.isNotEmpty()) lastStateSize = juce::jmax (lastStateSize / 2, (int) len);
            return out.isNotEmpty();
        }
    }
    return false;
}

static juce::String cleanPresetName (juce::String n)
{
    n = n.trim();
    if (n.containsChar ('/') || n.containsChar ('\\'))                      // preset d'usine VST3 : chemin du fichier .vstpreset
        n = n.fromLastOccurrenceOf ("/", false, false).fromLastOccurrenceOf ("\\", false, false).upToLastOccurrenceOf (".", false, false);
    return n;
}

// REAPER donne le nombre de presets et charge un preset par son index, mais pas la liste des noms.
// Pour l'afficher, chaque preset est chargé un instant pour lire son nom, puis l'état exact du plugin
// (vst_chunk / clap_chunk) et le preset affiché sont rétablis. Fait seulement à l'ouverture de la liste.
PluginPresets ReaperBridge::presets (int i, bool probe)
{
    PluginPresets out;
    if (! validIndex (i) || i == selfRaw || api->TrackFX_GetPresetIndex == nullptr) return out;
    const int raw = i | chainFlag;
    int n = 0;
    out.current = api->TrackFX_GetPresetIndex (track, raw, &n);
    out.count = juce::jmax (0, n);
    if (! probe || out.count == 0) return out;

    juce::StringArray userNames;                                            // presets utilisateur : fichier .ini de REAPER
    if (api->TrackFX_GetUserPresetFilename != nullptr)
    {
        char fn[4096] = {};
        api->TrackFX_GetUserPresetFilename (track, raw, fn, (int) sizeof (fn));
        const juce::File f (utf8 (fn));
        if (fn[0] != 0 && f.existsAsFile())
            for (auto& l : juce::StringArray::fromLines (f.loadFileAsString()))
                if (l.trim().startsWithIgnoreCase ("Name="))
                    userNames.add (l.fromFirstOccurrenceOf ("=", false, false).trim());
    }

    juce::String saved, key;
    for (auto* k : { "vst_chunk", "clap_chunk" })
        if (namedBig (raw, k, saved)) { key = k; break; }
    const bool canRestore = key.isNotEmpty() && api->TrackFX_SetNamedConfigParm != nullptr;
    if (! canRestore || api->TrackFX_SetPresetByIndex == nullptr || api->TrackFX_GetPreset == nullptr)
    {
        // sans moyen de rétablir l'état exact (JS...) : seulement les presets utilisateur, chargés par leur nom
        out.byName = true;
        for (auto& u : userNames) { out.names.add (u); out.user.add (true); }
        return out;
    }

    if (api->PreventUIRefresh != nullptr) api->PreventUIRefresh (1);
    const int maxN = juce::jmin (out.count, 512);
    for (int k = 0; k < maxN; ++k)
    {
        api->TrackFX_SetPresetByIndex (track, raw, k);
        char nm[2048] = {};
        api->TrackFX_GetPreset (track, raw, nm, (int) sizeof (nm));
        auto name = cleanPresetName (utf8 (nm));
        if (name.isEmpty()) name = "Preset " + juce::String (k + 1);
        out.names.add (name);
        out.user.add (userNames.contains (name));
    }
    if (out.current >= 0) api->TrackFX_SetPresetByIndex (track, raw, out.current);
    api->TrackFX_SetNamedConfigParm (track, raw, key.toRawUTF8(), saved.toRawUTF8());
    if (api->PreventUIRefresh != nullptr) api->PreventUIRefresh (-1);
    return out;
}

juce::String ReaperBridge::presetName (int i)
{
    if (! validIndex (i) || api->TrackFX_GetPreset == nullptr) return {};
    char nm[2048] = {};
    api->TrackFX_GetPreset (track, i | chainFlag, nm, (int) sizeof (nm));
    return cleanPresetName (utf8 (nm));
}

bool ReaperBridge::loadPreset (int i, int idx, const juce::String& name)
{
    if (! validIndex (i) || i == selfRaw) return false;
    if (idx >= 0 && api->TrackFX_SetPresetByIndex != nullptr) return api->TrackFX_SetPresetByIndex (track, i | chainFlag, idx);
    if (name.isNotEmpty() && api->TrackFX_SetPreset != nullptr) return api->TrackFX_SetPreset (track, i | chainFlag, name.toRawUTF8());
    return false;
}

bool ReaperBridge::stepPreset (int i, int dir)
{
    if (! validIndex (i) || i == selfRaw || api->TrackFX_NavigatePresets == nullptr) return false;
    return api->TrackFX_NavigatePresets (track, i | chainFlag, dir);
}

bool ReaperBridge::getFxState (int i, juce::String& key, juce::String& data)
{
    if (! validIndex (i) || i == selfRaw) return false;
    const int raw = i | chainFlag;
    // v1.18.112 : seulement la clé qui correspond au format du plugin (un JS n'a pas d'état binaire : on ne fait pas
    // grossir le tampon pour rien)
    char nm[256] = {};
    if (api->TrackFX_GetNamedConfigParm == nullptr || ! api->TrackFX_GetNamedConfigParm (track, raw, "fx_name", nm, (int) sizeof (nm)))
        api->TrackFX_GetFXName (track, raw, nm, (int) sizeof (nm));
    const auto type = juce::String (nm).upToFirstOccurrenceOf (":", false, false).trim().toUpperCase();
    const char* k = type.startsWith ("CLAP") ? "clap_chunk" : (type.startsWith ("VST") || type == "AU" || type == "DX") ? "vst_chunk" : nullptr;
    if (k != nullptr && namedBig (raw, k, data)) { key = k; return true; }
    // sinon (JS...) : valeurs de tous les paramètres
    juce::StringArray v;
    for (int p = 0; p < numParams (i); ++p) v.add (juce::String (api->TrackFX_GetParamNormalized (track, raw, p), 9));
    key = "params"; data = v.joinIntoString (",");
    return v.size() > 0;
}

bool ReaperBridge::setFxState (int i, const juce::String& key, const juce::String& data)
{
    if (! validIndex (i) || i == selfRaw || data.isEmpty()) return false;
    const int raw = i | chainFlag;
    if (key == "params")
    {
        auto v = juce::StringArray::fromTokens (data, ",", "");
        for (int p = 0; p < juce::jmin (v.size(), numParams (i)); ++p)
            if (api->TrackFX_SetParamNormalized != nullptr) api->TrackFX_SetParamNormalized (track, raw, p, v[p].getDoubleValue());
        return true;
    }
    return api->TrackFX_SetNamedConfigParm != nullptr && api->TrackFX_SetNamedConfigParm (track, raw, key.toRawUTF8(), data.toRawUTF8());
}

juce::String ReaperBridge::fxChunk (int i)
{
    juce::StringArray entries; int sp = 0; juce::String err;
    if (! validIndex (i) || ! capture (entries, sp, err)) return {};
    const int e = i < sp ? i : i - 1;                     // capture() saute Octopus
    if (i == selfRaw || ! juce::isPositiveAndBelow (e, entries.size())) return {};
    return entries[e];
}

// ------------------------------------------------------------------ effets installés
juce::Array<InstalledFx> ReaperBridge::installed()
{
    juce::Array<InstalledFx> list;
    if (reaper == nullptr || api->EnumInstalledFX == nullptr) return list;
    for (int i = 0; i < 100000; ++i)
    {
        const char* name = nullptr; const char* ident = nullptr;
        if (! api->EnumInstalledFX (i, &name, &ident)) break;
        if (name == nullptr || *name == 0) continue;
        InstalledFx f;
        f.name = utf8 (name);
        f.ident = utf8 (ident);
        if (f.name.containsIgnoreCase ("Octopus") && f.name.containsIgnoreCase ("NINE HANDS | DSP")) continue;   // pas d'Octopus dans Octopus
        list.add (f);
    }
    return list;
}


// ------------------------------------------------------------------ v1.18.112 : réserve de plugins
juce::String ReaperBridge::guidOf (void* tr, int raw)
{
    if (auto* g = api->TrackFX_GetFXGUID (tr, raw)) { char gs[64] = {}; api->guidToString (g, gs); return utf8 (gs); }
    return {};
}

int ReaperBridge::findGuid (void* tr, const juce::String& guid)
{
    if (tr == nullptr || guid.isEmpty()) return -1;
    const int n = api->TrackFX_GetCount (tr);
    for (int k = 0; k < n; ++k) if (guidOf (tr, k) == guid) return k;
    return -1;
}

// v1.18.120 : piste cachée de l'ancienne réserve de plugins (1.18.112-1.18.119), une par Octopus
void* ReaperBridge::cacheTrack()
{
    if (! ready() || ! api->presets() || api->GetSetMediaTrackInfo_String == nullptr || selfGuid.isEmpty()) return nullptr;
    const auto name = "Octopus cache " + selfGuid;
    const int n = api->CountTracks (project);
    for (int t = 0; t < n; ++t)
    {
        auto* tr = api->GetTrack (project, t);
        char buf[256] = {};
        if (tr != nullptr && tr != home && api->GetSetMediaTrackInfo_String (tr, "P_NAME", buf, false) && name == utf8 (buf)) return tr;
    }
    return nullptr;
}

// v1.18.127 : les fenêtres flottantes des effets ne montrent que le nom de l'effet. REAPER y ajoute la piste et la
// position (« Track 2 "Octopus preset 1 {GUID}" [5/15] ») : la piste cachée d'un preset pré-chargé n'a rien à y faire.
// Fenêtres des effets de la piste d'Octopus et de ses emplacements, vérifiées quelques fois par seconde.
void ReaperBridge::tidyWindowTitles()
{
    if (api == nullptr || api->TrackFX_GetFloatingWindow == nullptr || api->CountTracks == nullptr || api->GetTrack == nullptr) return;
    auto tidy = [this] (void* tr, int flag)
    {
        const int n = flag != 0 && api->TrackFX_GetRecCount != nullptr ? api->TrackFX_GetRecCount (tr) : api->TrackFX_GetCount (tr);
        for (int i = 0; i < n; ++i)
            if (tr == home && i == selfRaw) continue;                   // la fenêtre d'Octopus lui-même garde son titre REAPER
            else if (void* w = api->TrackFX_GetFloatingWindow (tr, i | flag))
            {
                char buf[1024] = {};
                if (api->TrackFX_GetFXName (tr, i | flag, buf, (int) sizeof (buf)) && buf[0] != 0)
                    wiga::setNativeWindowTitle (w, buf);
            }
    };
    if (home != nullptr) tidy (home, chainFlag);
    for (int k = 0; k < 8; ++k) if (auto* tr = slotTrack (k)) tidy (tr, 0);
}

void ReaperBridge::dropLegacyCache()
{
    if (auto* c = cacheTrack())
    {
        if (api->PreventUIRefresh != nullptr) api->PreventUIRefresh (1);
        api->DeleteTrack (c);
        if (api->PreventUIRefresh != nullptr) api->PreventUIRefresh (-1);
    }
}


// ------------------------------------------------------------------ v1.18.118 : presets pré-chargés
void ReaperBridge::relocate()
{
    if (home != nullptr && track != home) { selfRaw = markerIndex (track); return; }
    locateSelf();
}

// v1.18.134 : les pistes cachées portent un nom court (« Octopus preset 1 ») ; elles sont reconnues par une donnée de
// piste (P_EXT) qui contient l'identifiant de leur Octopus. Les envois de la piste d'Octopus (fenêtre de routage de
// REAPER) n'affichent donc plus « Octopus preset 1 {B8C4F949-...} ».
juce::String ReaperBridge::slotName (int k) const
{
    return "Octopus preset " + juce::String (k + 1);
}

juce::String ReaperBridge::trackExt (void* tr, const char* key)
{
    if (tr == nullptr || api->GetSetMediaTrackInfo_String == nullptr) return {};
    char buf[512] = {};
    const juce::String k = juce::String ("P_EXT:") + key;
    return api->GetSetMediaTrackInfo_String (tr, k.toRawUTF8(), buf, false) ? utf8 (buf) : juce::String();
}

void ReaperBridge::setTrackExt (void* tr, const char* key, const juce::String& v)
{
    if (tr == nullptr || api->GetSetMediaTrackInfo_String == nullptr) return;
    const juce::String k = juce::String ("P_EXT:") + key;
    juce::HeapBlock<char> b ((size_t) v.getNumBytesAsUTF8() + 1);
    std::strcpy (b.get(), v.toRawUTF8());
    api->GetSetMediaTrackInfo_String (tr, k.toRawUTF8(), b.get(), true);
}

void ReaperBridge::setTrackName (void* tr, const juce::String& name)
{
    juce::HeapBlock<char> nb ((size_t) name.getNumBytesAsUTF8() + 1);
    std::strcpy (nb.get(), name.toRawUTF8());
    api->GetSetMediaTrackInfo_String (tr, "P_NAME", nb.get(), true);
}

int ReaperBridge::slotIndexOf (void* tr)
{
    if (tr == nullptr || tr == home || selfGuid.isEmpty() || api->GetSetMediaTrackInfo_String == nullptr) return -1;
    const auto ext = trackExt (tr, "nh_octopus_slot");
    if (ext.startsWith (selfGuid + " "))
    {
        const int k = ext.fromLastOccurrenceOf (" ", false, false).getIntValue();
        return juce::isPositiveAndBelow (k, 8) ? k : -1;
    }
    if (ext.isNotEmpty()) return -1;
    // piste d'une version précédente (nom long avec l'identifiant) : marquée et renommée au passage
    char buf[256] = {};
    if (! api->GetSetMediaTrackInfo_String (tr, "P_NAME", buf, false)) return -1;
    const auto nm = utf8 (buf);
    if (! nm.startsWith ("Octopus preset ") || ! nm.endsWith (" " + selfGuid)) return -1;
    const int k = nm.fromFirstOccurrenceOf ("Octopus preset ", false, false).getIntValue() - 1;
    if (! juce::isPositiveAndBelow (k, 8)) return -1;
    setTrackExt (tr, "nh_octopus_slot", selfGuid + " " + juce::String (k));
    setTrackName (tr, slotName (k));
    return k;
}

bool ReaperBridge::isOwnTrack (void* tr)
{
    return slotIndexOf (tr) >= 0 || (tr != nullptr && selfGuid.isNotEmpty() && trackExt (tr, "nh_octopus_midi") == selfGuid);
}

int ReaperBridge::markerIndex (void* tr)
{
    if (tr == nullptr) return -1;
    const int n = api->TrackFX_GetCount (tr);
    for (int i = 0; i < n; ++i)
    {
        char buf[1024] = {};
        if (! (api->TrackFX_GetNamedConfigParm != nullptr && api->TrackFX_GetNamedConfigParm (tr, i, "fx_name", buf, (int) sizeof (buf))))
            api->TrackFX_GetFXName (tr, i, buf, (int) sizeof (buf));
        if (Routing::isSlotMarker (utf8 (buf))) return i;
    }
    return -1;
}

void* ReaperBridge::slotTrack (int k)
{
    if (! juce::isPositiveAndBelow (k, 8) || selfGuid.isEmpty() || api->GetSetMediaTrackInfo_String == nullptr || api->CountTracks == nullptr) return nullptr;
    auto named = [&] (void* tr) { return tr != nullptr && slotIndexOf (tr) == k; };
    if (auto* c = slotCache[k]; c != nullptr && (api->ValidatePtr2 == nullptr || api->ValidatePtr2 (project, c, "MediaTrack*")) && named (c)) return c;
    if (slotCache[k] != nullptr) slotScan = {};             // piste connue disparue (annulation...) : cherchée tout de suite
    slotCache[k] = nullptr;
    // v1.18.145 : un seul parcours des pistes pour tous les presets ; « pas trouvé » est retenu 1 s (tant que le nombre de
    // pistes ne change pas). Avant, chaque preset absent faisait relire toutes les pistes, dix fois par seconde
    const int n = api->CountTracks (project);
    if (scanFresh (slotScan, n)) return nullptr;
    slotScan = { n, nowMs() };
    for (int t = 0; t < n; ++t)
        if (auto* tr = api->GetTrack (project, t); tr != nullptr && tr != home)
            if (const int j = slotIndexOf (tr); j >= 0 && slotCache[j] == nullptr) slotCache[j] = tr;
    return slotCache[k];
}

int ReaperBridge::sendIndex (void* dest)
{
    if (home == nullptr || dest == nullptr || api->GetTrackNumSends == nullptr || api->GetSetTrackSendInfo == nullptr) return -1;
    const int n = api->GetTrackNumSends (home, 0);
    for (int i = 0; i < n; ++i)
        if (api->GetSetTrackSendInfo (home, 0, i, "P_DESTTRACK", nullptr) == dest) return i;
    return -1;
}

void ReaperBridge::setSlotOpen (void* tr, bool open)
{
    const int m = markerIndex (tr);
    if (m >= 0 && api->TrackFX_SetParamNormalized != nullptr) api->TrackFX_SetParamNormalized (tr, m, 0, open ? 1.0 : 0.0);
}

bool ReaperBridge::slotsAvailable()
{
    return ready() && chainFlag == 0 && api->presets() && api->CreateTrackSend != nullptr && api->GetTrackNumSends != nullptr
        && api->GetSetTrackSendInfo != nullptr && api->SetTrackSendInfo_Value != nullptr && api->SetMediaTrackInfo_Value != nullptr
        && api->GetMediaTrackInfo_Value != nullptr && api->GetSetMediaTrackInfo_String != nullptr && selfGuid.isNotEmpty();
}

int ReaperBridge::slotsPresent()
{
    if (! ready()) return 0;
    int mask = 0;
    for (int k = 0; k < 8; ++k) if (slotTrack (k) != nullptr) mask |= 1 << k;
    return mask;
}

// nouvelle piste juste après la piste d'Octopus et ses autres pistes cachées (même dossier)
void* ReaperBridge::insertOwnTrack()
{
    int at = (int) api->GetMediaTrackInfo_Value (home, "IP_TRACKNUMBER");          // 1-based : indice 0-based de la suivante
    while (auto* nx = api->GetTrack (project, at)) { if (! isOwnTrack (nx)) break; ++at; }
    auto* before = api->GetTrack (project, at - 1);
    if (api->InsertTrackInProject != nullptr) api->InsertTrackInProject (project, at, 0);
    else api->InsertTrackAtIndex (at, false);
    auto* tr = api->GetTrack (project, at);
    if (tr == nullptr || tr == home) return nullptr;
    // fin de dossier : portée par la dernière piste de l'ensemble
    if (before != nullptr)
    {
        const double d = api->GetMediaTrackInfo_Value (before, "I_FOLDERDEPTH");
        // v1.18.137 : la piste MIDI enfant ferme le dossier de la piste d'Octopus : elle garde cette fermeture (sinon les
        // presets entreraient dans le dossier et leur son irait à la piste d'Octopus)
        const bool midiChild = before != home && trackExt (before, "nh_octopus_midi") == selfGuid
                               && api->GetMediaTrackInfo_Value (home, "I_FOLDERDEPTH") > 0.5
                               && (int) api->GetMediaTrackInfo_Value (before, "IP_TRACKNUMBER") == (int) api->GetMediaTrackInfo_Value (home, "IP_TRACKNUMBER") + 1;
        const double keep = midiChild ? -1.0 : 0.0;
        if (d < keep - 0.5) { api->SetMediaTrackInfo_Value (before, "I_FOLDERDEPTH", keep); api->SetMediaTrackInfo_Value (tr, "I_FOLDERDEPTH", d - keep); }
    }
    return tr;
}

void ReaperBridge::deleteOwnTrack (void* tr)
{
    const double d = api->GetMediaTrackInfo_Value (tr, "I_FOLDERDEPTH");
    const int oi = (int) api->GetMediaTrackInfo_Value (tr, "IP_TRACKNUMBER") - 1;
    if (d < -0.5 && oi > 0) if (auto* prev = api->GetTrack (project, oi - 1)) api->SetMediaTrackInfo_Value (prev, "I_FOLDERDEPTH", api->GetMediaTrackInfo_Value (prev, "I_FOLDERDEPTH") + d);
    api->DeleteTrack (tr);
}

// ------------------------------------------------------------------ v1.18.135 : pistes cachées orphelines
// Octopus retiré d'une piste (ou supprimé avec sa piste) : ses pistes cachées restaient, et la piste gardait ses envois
// vers elles (l'ancien preset continuait de jouer, en plus de celui d'un nouvel Octopus). Le propriétaire d'une piste
// cachée est l'identifiant (GUID) de l'effet Octopus qui l'a créée : s'il n'existe plus dans le projet, la piste est
// supprimée. Une piste n'est supprimée qu'après deux contrôles de suite (les effets d'un projet en cours d'ouverture
// n'existent pas tous encore).
juce::String ReaperBridge::ownerOf (void* tr)
{
    if (tr == nullptr) return {};
    const auto slot = trackExt (tr, "nh_octopus_slot");
    if (slot.isNotEmpty()) return slot.upToFirstOccurrenceOf (" ", false, false);
    const auto midi = trackExt (tr, "nh_octopus_midi");
    if (midi.isNotEmpty()) return midi;
    char buf[256] = {};
    if (! api->GetSetMediaTrackInfo_String (tr, "P_NAME", buf, false)) return {};
    const auto nm = utf8 (buf);                                         // pistes d'avant la 1.18.134
    if (nm.startsWith ("Octopus preset ") && nm.endsWith ("}") && nm.contains (" {")) return nm.fromLastOccurrenceOf (" ", false, false);
    return {};
}

void ReaperBridge::cleanOrphans()
{
    if (! ready() || home == nullptr || selfGuid.isEmpty() || ! api->presets() || api->GetSetMediaTrackInfo_String == nullptr
        || api->GetTrackNumSends == nullptr || api->GetSetTrackSendInfo == nullptr || api->RemoveTrackSend == nullptr) return;
    const int n = api->CountTracks (project);
    juce::StringArray owners;
    juce::Array<void*> hidden;
    for (int t = 0; t < n; ++t)
        if (auto* tr = api->GetTrack (project, t))
        {
            const auto o = ownerOf (tr);
            if (o.isNotEmpty() && o != selfGuid) { hidden.add (tr); owners.add (o); }
        }
    if (hidden.isEmpty()) { orphanSeen.clear(); return; }
    // tous les effets du projet (chaînes et effets d'entrée) : identifiants des Octopus vivants
    std::set<juce::String> alive;
    for (int t = 0; t < n; ++t)
        if (auto* tr = api->GetTrack (project, t))
        {
            for (int i = 0, c = api->TrackFX_GetCount (tr); i < c; ++i) alive.insert (guidOf (tr, i));
            if (api->TrackFX_GetRecCount != nullptr)
                for (int i = 0, c = api->TrackFX_GetRecCount (tr); i < c; ++i) alive.insert (guidOf (tr, i | 0x1000000));
        }
    std::set<juce::String> now;
    juce::Array<void*> drop;
    for (int i = 0; i < hidden.size(); ++i)
        if (alive.count (owners[i]) == 0)
        {
            now.insert (owners[i]);
            if (orphanSeen.count (owners[i]) != 0) drop.add (hidden[i]);
        }
    orphanSeen = now;
    if (drop.isEmpty()) return;
    if (api->PreventUIRefresh != nullptr) api->PreventUIRefresh (1);
    for (auto* tr : drop)
    {
        // pistes qui lui envoyaient le son (piste de l'ancien Octopus) : envoi retiré ; plus aucun envoi vers une piste
        // de preset -> la piste ressort normalement
        juce::Array<void*> sources;
        for (int i = api->GetTrackNumSends (tr, -1); --i >= 0;)
        {
            if (auto* src = api->GetSetTrackSendInfo (tr, -1, i, "P_SRCTRACK", nullptr)) sources.addIfNotAlreadyThere (src);
            api->RemoveTrackSend (tr, -1, i);
        }
        const bool isSlot = trackExt (tr, "nh_octopus_midi").isEmpty();
        deleteOwnTrack (tr);
        if (isSlot)
            for (auto* src : sources)
            {
                bool feedsSlot = false;
                for (int i = 0, c = api->GetTrackNumSends (src, 0); i < c && ! feedsSlot; ++i)
                    if (auto* d = api->GetSetTrackSendInfo (src, 0, i, "P_DESTTRACK", nullptr))
                        feedsSlot = trackExt (d, "nh_octopus_slot").isNotEmpty() || ownerOf (d).isNotEmpty();
                if (! feedsSlot && (src != home || slotWanted < 0)) api->SetMediaTrackInfo_Value (src, "B_MAINSEND", 1.0);
            }
    }
    for (auto& c : slotCache) c = nullptr;
    midiCache = nullptr;
    if (api->PreventUIRefresh != nullptr) api->PreventUIRefresh (-1);
    ready();
}

// ------------------------------------------------------------------ v1.18.134 : piste de contrôle MIDI cachée
juce::StringArray ReaperBridge::midiInputs()
{
    juce::StringArray r;
    if (api == nullptr || api->GetNumMIDIInputs == nullptr || api->GetMIDIInputName == nullptr) return r;
    const int n = api->GetNumMIDIInputs();
    for (int i = 0; i < n; ++i)
    {
        char buf[256] = {};
        if (api->GetMIDIInputName (i, buf, (int) sizeof (buf)) && buf[0] != 0) r.add (utf8 (buf));
    }
    return r;
}

void* ReaperBridge::midiTrackPtr()
{
    if (selfGuid.isEmpty() || api->CountTracks == nullptr) return nullptr;
    if (midiCache != nullptr && (api->ValidatePtr2 == nullptr || api->ValidatePtr2 (project, midiCache, "MediaTrack*"))
        && trackExt (midiCache, "nh_octopus_midi") == selfGuid) return midiCache;
    if (midiCache != nullptr) midiScan = {};
    midiCache = nullptr;
    const int n = api->CountTracks (project);
    if (scanFresh (midiScan, n)) return nullptr;
    midiScan = { n, nowMs() };
    for (int t = 0; t < n; ++t)
        if (auto* tr = api->GetTrack (project, t); tr != nullptr && tr != home && trackExt (tr, "nh_octopus_midi") == selfGuid) return midiCache = tr;
    return nullptr;
}

// La piste reçoit le contrôleur choisi (enregistrement armé, écoute active, mode « aucun enregistrement » : rien n'est
// jamais enregistré dessus) et n'envoie que son MIDI à la piste d'Octopus. Cachée de l'arrangement et du mixer.
juce::String ReaperBridge::midiTrack (const juce::String& device)
{
    if (! ready() || home == nullptr || selfGuid.isEmpty() || ! api->presets() || api->CreateTrackSend == nullptr
        || api->SetMediaTrackInfo_Value == nullptr || api->GetMediaTrackInfo_Value == nullptr || api->GetSetMediaTrackInfo_String == nullptr
        || api->GetTrackNumSends == nullptr || api->GetSetTrackSendInfo == nullptr || api->SetTrackSendInfo_Value == nullptr) return {};
    auto* tr = midiTrackPtr();
    if (device.isEmpty())
    {
        if (tr != nullptr)
        {
            // v1.18.137 : mouvements du pédalier enregistrés dessus -> la piste reste (désarmée, sans entrée) pour les rejouer
            if (api->CountTrackMediaItems != nullptr && api->CountTrackMediaItems (tr) > 0)
            {
                if (api->GetMediaTrackInfo_Value (tr, "I_RECARM") > 0.5) api->SetMediaTrackInfo_Value (tr, "I_RECARM", 0.0);
                if (repairMidiFolder (tr) && api->TrackList_AdjustWindows != nullptr) api->TrackList_AdjustWindows (false);
                return {};
            }
            if (api->PreventUIRefresh != nullptr) api->PreventUIRefresh (1);
            deleteOwnTrack (tr);
            midiCache = nullptr;
            if (api->PreventUIRefresh != nullptr) api->PreventUIRefresh (-1);
            ready();
        }
        return {};
    }
    int dev = -1;
    if (api->GetNumMIDIInputs != nullptr && api->GetMIDIInputName != nullptr)
        for (int i = 0, n = api->GetNumMIDIInputs(); i < n && dev < 0; ++i)
        {
            char buf[256] = {};
            if (api->GetMIDIInputName (i, buf, (int) sizeof (buf)) && utf8 (buf) == device) dev = i;
        }
    if (dev < 0) return "MIDI controller " + device + " not found (unplugged or turned off in REAPER's MIDI devices)";

    // v1.18.145 : appelé 3 fois par seconde. Tant que tout est en place, rien n'est écrit et l'affichage de REAPER n'est pas
    // suspendu (il l'était à chaque passage, et les réglages de l'envoi étaient réécrits)
    bool changedSomething = false, held = false;
    auto hold = [&] { if (! held && api->PreventUIRefresh != nullptr) { api->PreventUIRefresh (1); held = true; } };
    auto setV = [&] (void* t, const char* prm, double v)
    {
        if (std::abs (api->GetMediaTrackInfo_Value (t, prm) - v) > 1e-9) { hold(); api->SetMediaTrackInfo_Value (t, prm, v); changedSomething = true; }
    };
    // v1.18.137 : la piste est l'enfant de la piste d'Octopus (dossier replié à sa création), juste sous elle. Piste d'une
    // version précédente (cachée, après les presets) sans objet : refaite à sa place.
    const int homeIdx = (int) api->GetMediaTrackInfo_Value (home, "IP_TRACKNUMBER") - 1;
    if (tr != nullptr && (int) api->GetMediaTrackInfo_Value (tr, "IP_TRACKNUMBER") - 1 != homeIdx + 1
        && (api->CountTrackMediaItems == nullptr || api->CountTrackMediaItems (tr) == 0))
    {
        hold();
        deleteOwnTrack (tr);
        midiCache = tr = nullptr;
        changedSomething = true;
    }
    if (tr == nullptr)
    {
        hold();
        const double h = api->GetMediaTrackInfo_Value (home, "I_FOLDERDEPTH");
        if (api->InsertTrackInProject != nullptr) api->InsertTrackInProject (project, homeIdx + 1, 0);
        else api->InsertTrackAtIndex (homeIdx + 1, false);
        tr = api->GetTrack (project, homeIdx + 1);
        if (tr == home) tr = nullptr;
        if (tr != nullptr)
        {
            setTrackName (tr, "Octopus MIDI");
            setTrackExt (tr, "nh_octopus_midi", selfGuid);
            if (h > 0.5) api->SetMediaTrackInfo_Value (tr, "I_FOLDERDEPTH", 0.0);   // piste d'Octopus déjà dossier : 1er enfant
            else
            {
                api->SetMediaTrackInfo_Value (home, "I_FOLDERDEPTH", 1.0);
                api->SetMediaTrackInfo_Value (tr, "I_FOLDERDEPTH", h - 1.0);           // ferme ce dossier (+ ceux que fermait la piste)
                api->SetMediaTrackInfo_Value (home, "I_FOLDERCOMPACT", 2.0);         // replié : piste MIDI masquée par défaut
            }
            api->SetMediaTrackInfo_Value (tr, "B_SHOWINTCP", 1.0);
            api->SetMediaTrackInfo_Value (tr, "B_SHOWINMIXER", 0.0);
            midiCache = tr;
            changedSomething = true;
        }
    }
    juce::String warn;
    if (tr == nullptr) warn = "Could not create Octopus's MIDI track";
    else
    {
        if (repairMidiFolder (tr)) changedSomething = true;
        setV (tr, "B_MAINSEND", 0.0);
        setV (tr, "I_RECINPUT", 4096.0 + dev * 32.0);                          // MIDI, cet appareil, tous les canaux
        // v1.18.137 : piste guitare (celle d'Octopus) armée -> les appuis du pédalier sont enregistrés avec la prise et
        // rejoués à la relecture (effets tenus au pied, changements de preset) ; sinon écoute seule, rien n'est enregistré
        const bool homeArmed = api->GetMediaTrackInfo_Value (home, "I_RECARM") > 0.5;
        setV (tr, "I_RECMODE", homeArmed ? 0.0 : 2.0);
        setV (tr, "I_RECMON", 1.0);
        setV (tr, "I_RECARM", 1.0);
        int si = -1;
        for (int i = 0, n = api->GetTrackNumSends (tr, 0); i < n && si < 0; ++i)
            if (api->GetSetTrackSendInfo (tr, 0, i, "P_DESTTRACK", nullptr) == home) si = i;
        if (si < 0) { hold(); si = api->CreateTrackSend (tr, home); changedSomething = true; }
        if (si >= 0)
        {
            auto setS = [&] (const char* prm, double v)
            {
                if (api->GetTrackSendInfo_Value == nullptr || std::abs (api->GetTrackSendInfo_Value (tr, 0, si, prm) - v) > 1e-9)
                    api->SetTrackSendInfo_Value (tr, 0, si, prm, v);
            };
            setS ("I_SRCCHAN", -1.0);                                          // pas de son, seulement le MIDI
            setS ("I_MIDIFLAGS", 0.0);
            setS ("B_MUTE", 0.0);
        }
        // une autre piste qui envoie déjà ce contrôleur à Octopus : chaque appui arriverait deux fois
        const double in = 4096.0 + dev * 32.0;
        auto sameInput = [&] (void* t) { const double v = api->GetMediaTrackInfo_Value (t, "I_RECINPUT"); return v >= 4096.0 && ((int) v & ~31) == ((int) in & ~31); };
        for (int i = 0, n = api->GetTrackNumSends (home, -1); i < n && warn.isEmpty(); ++i)
            if (auto* src = api->GetSetTrackSendInfo (home, -1, i, "P_SRCTRACK", nullptr); src != nullptr && src != tr && sameInput (src))
            {
                char buf[256] = {};
                const int num = (int) api->GetMediaTrackInfo_Value (src, "IP_TRACKNUMBER");
                juce::String nm = api->GetTrackName != nullptr && api->GetTrackName (src, buf, (int) sizeof (buf)) ? utf8 (buf) : juce::String();
                warn = "Track " + juce::String (num) + (nm.isNotEmpty() && ! nm.startsWith ("Track ") ? " (" + nm + ")" : juce::String())
                     + " also sends " + device + " to Octopus : delete it, each press arrives twice";
            }
        if (warn.isEmpty() && api->GetMediaTrackInfo_Value (home, "I_RECARM") > 0.5 && sameInput (home))
            warn = "Octopus's track already listens to " + device + " : set its input back to your guitar";
    }
    if (held) api->PreventUIRefresh (-1);
    // v1.18.136 : piste re-masquée (affichée à la main par le Track Manager...) : REAPER ne redessine la liste des pistes
    // qu'à la demande
    if (changedSomething && api->TrackList_AdjustWindows != nullptr) api->TrackList_AdjustWindows (false);
    if (changedSomething) ready();
    return warn;
}


// ------------------------------------------------------------------ v1.18.139 : lignes CC de la fenêtre MIDI
// Noms des CC sur la piste MIDI (REAPER : « note » 128 + numéro du CC). Les noms écrits par Octopus sont retenus sur la
// piste : ils suivent les changements d'assignation, un nom tapé dans REAPER n'est jamais remplacé (sauf force).
void ReaperBridge::midiNames (const std::map<int, juce::String>& names, int force)
{
    if (api->SetTrackMIDINoteNameEx == nullptr || api->GetTrackMIDINoteNameEx == nullptr || ! ready()) return;
    auto* tr = midiTrackPtr();
    if (tr == nullptr) return;
    std::map<int, juce::String> mine;
    const auto ext = trackExt (tr, "nh_octopus_cc");
    for (auto& t : juce::StringArray::fromTokens (ext, "|", ""))
        if (t.containsChar ('=')) mine[t.upToFirstOccurrenceOf ("=", false, false).getIntValue()] = t.fromFirstOccurrenceOf ("=", false, false);
    // empreinte courte plutôt que le nom (données de piste limitées)
    auto mark = [] (const juce::String& s) { return juce::String::toHexString (s.hashCode()); };
    for (int cc = 0; cc < 120; ++cc)
    {
        const auto w = names.find (cc);
        const auto had = mine.find (cc);
        if (w == names.end() && had == mine.end() && cc != force) continue;
        const auto cur = utf8 (api->GetTrackMIDINoteNameEx (project, tr, 128 + cc, 0));
        const auto want = w != names.end() ? w->second : juce::String();
        if (cur == want) { if (want.isNotEmpty()) mine[cc] = mark (want); else mine.erase (cc); continue; }
        const bool ours = cur.isEmpty() || (had != mine.end() && had->second == mark (cur));
        if (! ours && cc != force) { mine.erase (cc); continue; }
        api->SetTrackMIDINoteNameEx (project, tr, 128 + cc, -1, want.toRawUTF8());
        if (want.isNotEmpty()) mine[cc] = mark (want); else mine.erase (cc);
    }
    juce::StringArray t;
    for (auto& [cc, m] : mine) t.add (juce::String (cc) + "=" + m);
    const auto now = t.joinIntoString ("|");
    if (now != ext) setTrackExt (tr, "nh_octopus_cc", now);
}

juce::String ReaperBridge::itemExt (void* item, const char* key)
{
    if (api->GetSetMediaItemInfo_String == nullptr || item == nullptr) return {};
    char buf[2048] = {};
    return api->GetSetMediaItemInfo_String (item, (juce::String ("P_EXT:") + key).toRawUTF8(), buf, false) ? utf8 (buf) : juce::String();
}

void ReaperBridge::setItemExt (void* item, const char* key, const juce::String& v)
{
    if (api->GetSetMediaItemInfo_String == nullptr || item == nullptr) return;
    juce::HeapBlock<char> buf ((size_t) v.getNumBytesAsUTF8() + 1, true);
    v.copyToUTF8 (buf.get(), (size_t) v.getNumBytesAsUTF8() + 1);
    api->GetSetMediaItemInfo_String (item, (juce::String ("P_EXT:") + key).toRawUTF8(), buf.get(), true);
}

// Boutons CC / batterie / piano : un seul allumé à la fois, d'après ce que montre la fenêtre (elle peut aussi être changée
// par les menus de REAPER). Lecture légère, dix fois par seconde au plus pour tous les Octopus.
int ReaperBridge::midiEditorHeight (void* editor)
{
   #if JUCE_WINDOWS
    RECT rc {};
    if (editor != nullptr && ::GetClientRect (static_cast<HWND> (editor), &rc) != 0) return (int) (rc.bottom - rc.top);
   #else
    juce::ignoreUnused (editor);
   #endif
    return 0;
}

void ReaperBridge::midiButtons (void* item, void* editor)
{
    auto& mv = midiView();
    const double now = nowMs();
    if (mv.lit >= 0 && now - mv.polled < 90.0) return;
    mv.polled = now;
    const bool cc = item != nullptr && itemExt (item, "nh_cc_view") == "1";
    if (item != nullptr) mv.kind = cc ? 1 : 2;
    if (const int h = midiEditorHeight (editor); h > 0 && h != mv.height && api->SetExtState != nullptr)
    {
        mv.height = h;
        api->SetExtState ("NH_Octopus", "view", juce::String (h).toRawUTF8(), false);
    }
    if (api->SetToggleCommandState == nullptr || mv.cmd[0] == 0) return;
    auto on = [&] (int c) { return item != nullptr && ! cc && api->GetToggleCommandStateEx != nullptr && api->GetToggleCommandStateEx (32060, c) == 1; };
    const int lit = (cc ? 1 : 0) | (on (40043) ? 2 : 0) | (on (40042) ? 4 : 0);
    if (lit == mv.lit) return;
    mv.lit = lit;
    for (int i = 0; i < 3; ++i)
        if (mv.cmd[i] != 0)
        {
            api->SetToggleCommandState (32060, mv.cmd[i], (lit >> i) & 1);
            if (api->RefreshToolbar2 != nullptr) api->RefreshToolbar2 (32060, mv.cmd[i]);
        }
}

// Fenêtre MIDI fermée sur la vue CC : REAPER note ces lignes comme réglage de départ du prochain objet MIDI, y compris dans
// un projet sans Octopus. On y remet la ligne de vélocité.
void ReaperBridge::cleanMidiDefaults()
{
   #if JUCE_WINDOWS
    if (api->get_ini_file == nullptr) return;
    const juce::File ini (utf8 (api->get_ini_file()));
    if (! ini.existsAsFile()) return;
    const auto path = ini.getFullPathName();
    const wchar_t* f = path.toWideCharPointer();
    const int n = juce::jlimit (0, 32, (int) ::GetPrivateProfileIntW (L"midiedit", L"numlanes", 0, f));
    bool pedal = false;
    for (int i = 0; i < n && ! pedal; ++i)
    {
        wchar_t v[128] = {};
        ::GetPrivateProfileStringW (L"midiedit", ("lane" + juce::String (i)).toWideCharPointer(), L"", v, 127, f);
        pedal = MidiLanes::iniLaneIsPedal (juce::String (v), midiView().pedal);
    }
    if (! pedal) return;
    ::WritePrivateProfileStringW (L"midiedit", L"numlanes", L"1", f);
    ::WritePrivateProfileStringW (L"midiedit", L"lane0", L"100 -1 0", f);
   #endif
}

// Appelé souvent (presque rien à faire tant que la fenêtre MIDI ne change pas d'objet).
//   objet de la piste « Octopus MIDI » : vue CC, seulement les lignes des CC enregistrés, en grand ;
//   tout autre objet MIDI              : vue notes (piano roll ou batterie), jamais avec les lignes du pédalier.
// Ensuite l'utilisateur fait ce qu'il veut de la fenêtre (boutons CC, batterie, piano).
void ReaperBridge::midiEditorSync()
{
    if (api->MIDIEditor_GetActive == nullptr || api->MIDIEditor_GetTake == nullptr || api->GetMediaItemTake_Item == nullptr
        || api->GetMediaItem_Track == nullptr || api->GetItemStateChunk == nullptr || api->SetItemStateChunk == nullptr) return;
    auto& mv = midiView();
    auto* ed = api->MIDIEditor_GetActive();
    auto* take = ed != nullptr ? api->MIDIEditor_GetTake (ed) : nullptr;
    if (take == nullptr)
    {
        if (mv.kind == 1) mv.cleanAt = nowMs() + 700.0;                                            // REAPER écrit ses réglages en fermant
        mv.item = {}; mv.take = nullptr; mv.kind = 0;
        if (mv.cleanAt > 0.0 && nowMs() > mv.cleanAt) { mv.cleanAt = 0.0; cleanMidiDefaults(); }
        return;
    }
    if (take == mv.take) { midiButtons (api->GetMediaItemTake_Item (take), ed); return; }
    if (! ready() || selfGuid.isEmpty()) return;
    if (api->GetPlayStateEx != nullptr && (api->GetPlayStateEx (project) & 4) != 0) return;     // jamais pendant une prise
    if (api->ValidatePtr2 != nullptr && ! api->ValidatePtr2 (project, take, "MediaItem_Take*")) return;
    auto* item = api->GetMediaItemTake_Item (take);
    auto* tr = item != nullptr ? api->GetMediaItem_Track (item) : nullptr;
    if (tr == nullptr) return;
    const auto owner = trackExt (tr, "nh_octopus_midi");
    const bool octo = owner.isNotEmpty();
    if (octo && owner != selfGuid) return;                                                          // piste d'un autre Octopus : il s'en charge
    // même objet, prise recréée par REAPER (état de l'objet réécrit par un bouton, annulation...) : ne rien refaire,
    // sinon les lignes que l'utilisateur vient de fermer se rouvriraient aussitôt
    juce::String id;
    if (api->GetSetMediaItemInfo_String != nullptr) { char buf[128] = {}; if (api->GetSetMediaItemInfo_String (item, "GUID", buf, false)) id = utf8 (buf); }
    if (id.isNotEmpty() && id == mv.item) { mv.take = take; mv.lit = -1; midiButtons (item, ed); return; }
    const int before = mv.item.isNotEmpty() ? mv.kind : 0;                                       // objet quitté dans la même fenêtre
    mv.take = take; mv.item = id; mv.lit = -1;

    juce::String chunk;
    for (int size = 1 << 18; size <= (1 << 26) && chunk.isEmpty(); size <<= 2)
    {
        juce::HeapBlock<char> buf ((size_t) size, true);
        if (! api->GetItemStateChunk (item, buf.get(), size, false)) return;
        if (const auto len = strnlen (buf.get(), (size_t) size); (int) len < size - 1)
            chunk = juce::String (juce::CharPointer_UTF8 (buf.get()), len);
    }
    if (chunk.isEmpty() || ! chunk.contains ("<SOURCE MIDI")) { midiButtons (item, ed); return; }
    const int view = midiEditorHeight (ed);
    bool zoom = false, write = false;
    if (octo)
    {
        const auto used = MidiLanes::usedCcs (chunk);
        if (used.isEmpty()) { midiButtons (item, ed); return; }
        mv.pedal.addSet (used);
        // noms des lignes illisibles avec certains thèmes (gris foncé sur gris foncé) : éclaircis, en mémoire seulement
        if (api->GetThemeColor != nullptr && api->SetThemeColor != nullptr && api->ColorFromNative != nullptr && api->ColorToNative != nullptr)
        {
            auto luma = [this] (const char* k) { int r = 0, g = 0, b = 0; api->ColorFromNative (api->GetThemeColor (k, 0), &r, &g, &b); return 0.3 * r + 0.59 * g + 0.11 * b; };
            const double bg = luma ("midi_ccbut");
            if (bg < 128.0 && std::abs (luma ("midi_ccbut_text") - bg) < 60.0)
                for (auto* k : { "midi_ccbut_text", "midi_ccbut_arrow" }) api->SetThemeColor (k, api->ColorToNative (236, 238, 242), 0);
        }
        zoom = MidiLanes::showUsed (chunk, view);
        write = zoom || before == 2;                       // fenêtre restée ouverte : REAPER peut garder les lignes de l'objet quitté
    }
    else
    {
        for (int i = 0, n = api->CountTracks (project); i < n; ++i)                              // CC nommés de tous les Octopus du projet
            if (auto* t = api->GetTrack (project, i); t != nullptr && trackExt (t, "nh_octopus_midi").isNotEmpty())
                for (auto& c : juce::StringArray::fromTokens (trackExt (t, "nh_octopus_cc"), "|", ""))
                    if (c.containsChar ('=')) mv.pedal.add (c.getIntValue());
        const bool ccView = itemExt (item, "nh_cc_view") == "1";
        juce::StringArray back = juce::StringArray::fromTokens (ccView ? itemExt (item, "nh_lanes") : juce::String(), "|", "");
        back.removeEmptyStrings();
        bool fixed = false;
        const bool changed = MidiLanes::showNotes (chunk, view, mv.pedal, mv.normal, ccView, back, fixed);
        write = changed || before == 1;
        zoom = fixed || (changed && before == 1);
        if (const auto l = MidiLanes::linesOf (chunk); true)
            if (const auto src = MidiLanes::sources (l); ! src.isEmpty()) mv.normal = MidiLanes::lanesOf (l, src.getFirst());
    }
    if (write) api->SetItemStateChunk (item, chunk.toRawUTF8(), false);
    if (const bool marked = itemExt (item, "nh_cc_view") == "1"; marked != octo) setItemExt (item, "nh_cc_view", octo ? "1" : "0");
    if (zoom && api->MIDIEditor_OnCommand != nullptr) api->MIDIEditor_OnCommand (ed, 40466);       // View: Zoom to content
    mv.take = api->MIDIEditor_GetTake (ed);                                                         // la prise a pu être recréée
    midiButtons (item, ed);
}

// Scripts + icônes copiés dans le dossier de REAPER, actions enregistrées, trois boutons (batterie, piano, CC) dans la barre
// d'outils MIDI. Une seule fois par installation de REAPER (retenu dans ses propres réglages) : un bouton retiré ne revient pas.
juce::String ReaperBridge::installMidiButton (const MidiButton& b)
{
    static const char* const kSection = "NH_Octopus";
    static const char* const kVersion = "3";                          // à augmenter quand un script change
    static const char* const kEntry[3] = { "NH_Pedales_CC.lua", "NH_Mode_Drum.lua", "NH_Mode_Piano.lua" };
    if (api->GetResourcePath == nullptr || api->AddRemoveReaScript == nullptr || api->ReverseNamedCommandLookup == nullptr
        || api->GetExtState == nullptr || api->SetExtState == nullptr || b.scripts.empty()) return {};
    const juce::File root (utf8 (api->GetResourcePath()));
    if (! root.isDirectory()) return {};
    const auto dir = root.getChildFile ("Scripts").getChildFile ("NINE HANDS");
    const auto had = utf8 (api->GetExtState (kSection, "pedales"));
    bool missing = false;
    for (auto& [n, t] : b.scripts) missing = missing || ! dir.getChildFile (n).existsAsFile();
    if (had != kVersion || missing)
    {
        dir.createDirectory();
        for (auto& [n, t] : b.scripts) if (! dir.getChildFile (n).replaceWithData (t.toRawUTF8(), t.getNumBytesAsUTF8())) return {};
        static const char* const kSub[3] = { "", "150", "200" };
        for (auto& [n, sizes] : b.icons)
            for (int k = 0; k < 3; ++k)
            {
                auto d = root.getChildFile ("Data").getChildFile ("toolbar_icons");
                if (k > 0) d = d.getChildFile (kSub[k]);
                d.createDirectory();
                d.getChildFile (n).replaceWithData (sizes[(size_t) k].getData(), sizes[(size_t) k].getSize());
            }
    }
    // l'enregistrement d'une action déjà connue rend simplement son numéro
    auto& mv = midiView();
    juce::StringArray cmds;
    for (int i = 0; i < 3; ++i)
    {
        mv.cmd[i] = api->AddRemoveReaScript (true, 32060, dir.getChildFile (kEntry[i]).getFullPathName().toRawUTF8(), i == 2);
        const auto c = mv.cmd[i] != 0 ? utf8 (api->ReverseNamedCommandLookup (mv.cmd[i])) : juce::String();
        if (c.isEmpty()) { mv.cmd[i] = 0; return {}; }
        cmds.add ("_" + c);
    }
    mv.lit = -1;
    if (const auto t = cmds.joinIntoString ("|"); utf8 (api->GetExtState (kSection, "cmds")) != t) api->SetExtState (kSection, "cmds", t.toRawUTF8(), true);
    if (had == kVersion) return {};
    juce::String msg;
    const auto ini = root.getChildFile ("reaper-menu.ini");
    juce::MemoryBlock raw;
    ini.loadFileAsData (raw);
    juce::String txt (juce::CharPointer_UTF8 (static_cast<const char*> (raw.getData())), raw.getSize());
    if ((raw.isEmpty() || juce::CharPointer_UTF8::isValidString (static_cast<const char*> (raw.getData()), (int) raw.getSize()))
        && MidiLanes::addToolbarButtons (txt, { cmds[0], cmds[1], cmds[2] }, root.getChildFile ("reaper-kb.ini").loadFileAsString(), had.isEmpty()))
    {
        if (! raw.isEmpty())                                          // l'ancienne barre d'outils est gardée à côté
            if (const auto bak = root.getChildFile (had.isEmpty() ? "reaper-menu.ini.before-octopus" : "reaper-menu.ini.before-octopus-3"); ! bak.existsAsFile()) bak.replaceWithData (raw.getData(), raw.getSize());
        if (ini.replaceWithData (txt.toRawUTF8(), txt.getNumBytesAsUTF8()))
            msg = "MIDI editor : Drum, Piano and CC buttons installed, restart REAPER once to see them";
        else return {};                                                // nouvel essai au prochain lancement
    }
    api->SetExtState (kSection, "pedales", kVersion, true);
    return msg;
}

// v1.18.138 : dossier de la piste MIDI réparé. Un clic sur le bouton dossier de REAPER (« Toggle track folder ») sur
// la piste d'Octopus ou sur sa piste MIDI peut retirer la fin du dossier : toutes les pistes suivantes passent alors
// dans le dossier d'Octopus, dont la sortie Master est coupée (presets pré-chargés) -> plus aucun son. La piste MIDI
// redevient l'enfant de la piste d'Octopus et referme le dossier ; somme des profondeurs du projet ramenée à 0.
bool ReaperBridge::repairMidiFolder (void* tr)
{
    if (home == nullptr || tr == nullptr) return false;
    const int homeIdx = (int) api->GetMediaTrackInfo_Value (home, "IP_TRACKNUMBER") - 1;
    if ((int) api->GetMediaTrackInfo_Value (tr, "IP_TRACKNUMBER") - 1 != homeIdx + 1) return false;
    const double hd0 = api->GetMediaTrackInfo_Value (home, "I_FOLDERDEPTH");
    const double md0 = api->GetMediaTrackInfo_Value (tr, "I_FOLDERDEPTH");
    // v1.18.145 : déjà vérifié avec ces valeurs il y a moins d'une seconde : pas de nouveau parcours de toutes les pistes
    const int total0 = api->CountTracks (project);
    if (folderSeen.home == hd0 && folderSeen.midi == md0 && folderSeen.count == total0 && nowMs() - folderSeen.ms < 1000.0) return false;
    double hd = hd0, md = md0;
    if (hd < 0.5) { md = hd + md - 1.0; hd = 1.0; }                 // plus de dossier : la piste MIDI redevient enfant
    double total = 0.0;
    for (int i = 0, n = api->CountTracks (project); i < n; ++i)
        if (auto* t = api->GetTrack (project, i))
            total += t == home ? hd : t == tr ? md : api->GetMediaTrackInfo_Value (t, "I_FOLDERDEPTH");
    const double s = hd + md;                                         // > 0 : le dossier d'Octopus ne se ferme pas ici
    if (total > 0.5 && s > 0.5) md -= std::min (total, s);
    else if (total < -0.5 && s < -0.5) md += std::min (-total, -s);
    bool changed = false;
    if (std::abs (hd - hd0) > 1e-9) { api->SetMediaTrackInfo_Value (home, "I_FOLDERDEPTH", hd); changed = true; }
    if (std::abs (md - md0) > 1e-9) { api->SetMediaTrackInfo_Value (tr, "I_FOLDERDEPTH", md); changed = true; }
    folderSeen = { hd, md, nowMs(), total0 };
    return changed;
}

// v1.18.137 : piste d'Octopus en dossier qui ne contient que sa piste MIDI (créée par Octopus) : les presets pré-chargés
// restent possibles, leurs pistes viennent après ce dossier
bool ReaperBridge::midiFolderOnly()
{
    if (home == nullptr || api->GetMediaTrackInfo_Value (home, "I_FOLDERDEPTH") < 0.5) return false;
    auto* nx = api->GetTrack (project, (int) api->GetMediaTrackInfo_Value (home, "IP_TRACKNUMBER"));
    return nx != nullptr && trackExt (nx, "nh_octopus_midi") == selfGuid && api->GetMediaTrackInfo_Value (nx, "I_FOLDERDEPTH") < -0.5;
}

bool ReaperBridge::slotBuild (int k, const juce::String& label, const juce::StringArray& entries, int selfPos, juce::String& error)
{
    juce::ignoreUnused (label);
    if (! slotsAvailable() || home == nullptr) { error = "Pre-loaded presets need REAPER 6.37 or newer (track FX)"; return false; }
    if (api->GetMediaTrackInfo_Value (home, "I_FOLDERDEPTH") > 0.5 && ! midiFolderOnly())
    { error = "Pre-loaded presets : Octopus's track must not be a folder"; return false; }
    if (api->PreventUIRefresh != nullptr) api->PreventUIRefresh (1);
    undoTouchedTracks = true;
    // ancienne piste de cet emplacement : retirée (avec son envoi), la fin de dossier éventuelle revient à la piste d'avant
    if (auto* old = slotTrack (k))
    {
        const int si = sendIndex (old);
        if (si >= 0 && api->RemoveTrackSend != nullptr) api->RemoveTrackSend (home, 0, si);
        deleteOwnTrack (old);
        slotCache[k] = nullptr;
    }
    auto* tr = insertOwnTrack();
    bool ok = false;
    if (tr == nullptr || tr == home) error = "Could not create the preset track";
    else
    {
        juce::StringArray chain (entries);
        chain.insert (juce::jlimit (0, chain.size(), selfPos), Routing::slotEntry());
        if (std::abs (levelWant[k]) >= 0.05) chain.add (Routing::levelEntry (levelWant[k]));             // v1.19.0
        levelMemo.clear();
        juce::String tc;
        if (! trackChunk (tr, tc)) error = "Could not read the preset track";
        else if (! api->SetTrackStateChunk (tr, ChainChunk::withChain (tc, chain).toRawUTF8(), false)) error = "REAPER refused the preset";
        else
        {
            setTrackName (tr, slotName (k));
            setTrackExt (tr, "nh_octopus_slot", selfGuid + " " + juce::String (k));
            api->SetMediaTrackInfo_Value (tr, "B_SHOWINTCP", 0.0);
            api->SetMediaTrackInfo_Value (tr, "B_SHOWINMIXER", 0.0);
            api->SetMediaTrackInfo_Value (tr, "B_MAINSEND", 1.0);
            api->SetMediaTrackInfo_Value (tr, "I_NCHAN", (double) Routing::kChannels);
            api->SetMediaTrackInfo_Value (tr, "I_FXEN", 0.0);                         // rien n'est calculé tant qu'il n'est pas joué
            const int si = api->CreateTrackSend (home, tr);
            if (si >= 0)
            {
                api->SetTrackSendInfo_Value (home, 0, si, "B_MUTE", 1.0);
                // v1.18.119 : avant le fader (après les effets) : la chaîne reçoit la sortie d'Octopus telle quelle ; le fader,
                // le pan et le mute de la piste d'Octopus sont recopiés sur la piste du preset (slotSyncMix) et agissent donc
                // après la chaîne, une seule fois, comme sans pré-chargement. (Après le fader, ils agissaient AVANT la chaîne :
                // un fader au-dessus de 0 dB poussait l'entrée d'Ampire, et le pan était appliqué deux fois.)
                api->SetTrackSendInfo_Value (home, 0, si, "I_SENDMODE", 3.0);
                api->SetTrackSendInfo_Value (home, 0, si, "I_SRCCHAN", 0.0);
                api->SetTrackSendInfo_Value (home, 0, si, "I_DSTCHAN", 0.0);
                api->SetTrackSendInfo_Value (home, 0, si, "D_VOL", 1.0);
                api->SetTrackSendInfo_Value (home, 0, si, "I_MIDIFLAGS", 0.0);   // v1.18.131 : MIDI de tous les canaux, quels que soient les réglages d'envoi de REAPER
            }
            slotCache[k] = tr;
            for (auto* prm : { "D_VOL", "D_PAN", "D_WIDTH", "B_MUTE", "I_PANMODE", "D_DUALPANL", "D_DUALPANR" })
                api->SetMediaTrackInfo_Value (tr, prm, api->GetMediaTrackInfo_Value (home, prm));
            const int got = api->TrackFX_GetCount (tr);
            ok = got == chain.size() && si >= 0;
            if (! ok && error.isEmpty()) error = got != chain.size() ? "Some plug-ins of the preset are missing (" + juce::String (juce::jmax (0, got - 1 - (chain.size() - 1 - entries.size()))) + " / " + juce::String (entries.size()) + ")"
                                                                     : "Could not route Octopus's track to the preset track";
            if (k == slotWanted) { api->SetMediaTrackInfo_Value (tr, "I_FXEN", 1.0); if (si >= 0) api->SetTrackSendInfo_Value (home, 0, si, "B_MUTE", 0.0); setSlotOpen (tr, true); }
        }
    }
    if (api->PreventUIRefresh != nullptr) api->PreventUIRefresh (-1);
    ready();
    return ok;
}

bool ReaperBridge::slotActivate (int k)
{
    if (! slotsAvailable() || home == nullptr) return false;
    auto* tr = slotTrack (k);
    if (tr == nullptr) return false;
    // nouveau preset : calculé, envoi ouvert, repère ouvert (rampe de 4 ms) ; les autres : repère fermé (leurs queues
    // continuent, l'envoi est coupé quand Octopus arrête de les calculer, voir slotProcessing)
    api->SetMediaTrackInfo_Value (tr, "I_FXEN", 1.0);
    if (const int si = sendIndex (tr); si >= 0)
    {
        api->SetTrackSendInfo_Value (home, 0, si, "B_MUTE", 0.0);
        api->SetTrackSendInfo_Value (home, 0, si, "I_SENDMODE", 3.0);   // v1.18.119 : avant le fader (pistes de la 1.18.118 comprises)
        api->SetTrackSendInfo_Value (home, 0, si, "I_MIDIFLAGS", 0.0);  // v1.18.131 : le MIDI suit le son (pistes déjà créées comprises)
    }
    for (int j = 0; j < 8; ++j)
        if (j != k) if (auto* o = slotTrack (j)) setSlotOpen (o, false);
    setSlotOpen (tr, true);
    api->SetMediaTrackInfo_Value (home, "B_MAINSEND", 0.0);                    // la piste d'Octopus ne sort plus directement
    slotWanted = k;
    slotSyncMix();
    return ready() && track == tr;
}

bool ReaperBridge::slotSwap (int a, int b)
{
    if (! slotsAvailable() || home == nullptr || a == b) return false;
    auto* ta = slotTrack (a); auto* tb = slotTrack (b);
    if (ta == nullptr || tb == nullptr) return false;
    for (auto [tr, k] : { std::make_pair (ta, b), std::make_pair (tb, a) }) { setTrackName (tr, slotName (k)); setTrackExt (tr, "nh_octopus_slot", selfGuid + " " + juce::String (k)); }
    slotCache[a] = tb; slotCache[b] = ta;
    std::swap (levelWant[a], levelWant[b]);
    if (slotWanted == a) slotWanted = b; else if (slotWanted == b) slotWanted = a;
    return ready();
}

void ReaperBridge::slotProcessing (int k, bool on)
{
    if (k == slotWanted && ! on) return;
    auto* tr = slotTrack (k);
    if (tr == nullptr || home == nullptr) return;
    // coupé : envoi fermé d'abord (sinon REAPER laisserait passer le son sec), puis plus aucun calcul
    if (const int si = sendIndex (tr); si >= 0) api->SetTrackSendInfo_Value (home, 0, si, "B_MUTE", on ? 0.0 : 1.0);
    api->SetMediaTrackInfo_Value (tr, "I_FXEN", on ? 1.0 : 0.0);
}

void ReaperBridge::slotsDrop()
{
    if (! ready() || home == nullptr) return;
    if (api->PreventUIRefresh != nullptr) api->PreventUIRefresh (1);
    undoTouchedTracks = true;
    for (int k = 0; k < 8; ++k)
        if (auto* tr = slotTrack (k))
        {
            const int si = sendIndex (tr);
            if (si >= 0 && api->RemoveTrackSend != nullptr) api->RemoveTrackSend (home, 0, si);
            deleteOwnTrack (tr);
            slotCache[k] = nullptr;
        }
    levelMemo.clear();
    api->SetMediaTrackInfo_Value (home, "B_MAINSEND", 1.0);
    slotWanted = -1;
    if (api->PreventUIRefresh != nullptr) api->PreventUIRefresh (-1);
    ready();
}

void ReaperBridge::slotSyncMix()
{
    if (home == nullptr || slotWanted < 0 || api->GetMediaTrackInfo_Value == nullptr || api->SetMediaTrackInfo_Value == nullptr) return;
    static const char* const prm[] = { "D_VOL", "D_PAN", "D_WIDTH", "B_MUTE", "I_PANMODE", "D_DUALPANL", "D_DUALPANR" };
    double v[7];
    for (int i = 0; i < 7; ++i) v[i] = api->GetMediaTrackInfo_Value (home, prm[i]);
    // v1.18.145 : rien n'a bougé depuis la dernière fois : pistes des presets revérifiées une fois par seconde seulement
    if (mixSlot == slotWanted && nowMs() - mixMs < 1000.0 && std::equal (v, v + 7, mixSeen)) return;
    std::copy (v, v + 7, mixSeen); mixSlot = slotWanted; mixMs = nowMs();
    bool shown = false;
    for (int k = 0; k < 8; ++k)
        if (auto* tr = slotTrack (k))
        {
            for (int i = 0; i < 7; ++i)
                if (std::abs (api->GetMediaTrackInfo_Value (tr, prm[i]) - v[i]) > 1e-9) api->SetMediaTrackInfo_Value (tr, prm[i], v[i]);
            // v1.18.136 : piste de preset ré-affichée (Track Manager...) : de nouveau cachée
            for (auto* vis : { "B_SHOWINTCP", "B_SHOWINMIXER" })
                if (api->GetMediaTrackInfo_Value (tr, vis) > 0.5) { api->SetMediaTrackInfo_Value (tr, vis, 0.0); shown = true; }
        }
    if (shown && api->TrackList_AdjustWindows != nullptr) api->TrackList_AdjustWindows (false);
}
