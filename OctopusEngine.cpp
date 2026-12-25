#include "OctopusEngine.h"
#include "OctoSettings.h"
#include "PedalCc.h"
#include "FxCategory.h"
#include "Routing.h"

OctopusEngine::OctopusEngine (ChainHost& h) : host (h)
{
    cc.fill (-1);
    ccCh.fill (0);
    latch.fill (false);
    ccPrev.fill (false);
    paramPrev.fill (false);
    paramLast.fill (-1.0f);
}

juce::String OctopusEngine::targetName (int t)
{
    static const char* n[numTargets] = { "Footswitch A", "Footswitch B", "Footswitch C", "Footswitch D", "Bank down", "Bank up", "PRESET / STOMP mode", "Tuner on / off", "Footswitch E (A+B)", "Footswitch F (C+D)" };
    return n[juce::jlimit (0, numTargets - 1, t)];
}

juce::String OctopusEngine::label (int idx)
{
    idx = juce::jlimit (0, kPresets - 1, idx);
    return juce::String (idx / kSlots + 1) + juce::String::charToString ((juce::juce_wchar) ('A' + idx % kSlots));
}

juce::String OctopusEngine::displayName (int idx) const
{
    const auto& p = preset (idx);
    if (! p.saved) return "(empty)";
    return p.name.isNotEmpty() ? p.name : "Preset " + label (idx);
}

void OctopusEngine::say (const juce::String& m, double ms)
{
    msg = m;
    msgUntil = juce::Time::getMillisecondCounterHiRes() + ms;
    ++gen;
}

juce::String OctopusEngine::message() const
{
    return juce::Time::getMillisecondCounterHiRes() < msgUntil ? msg : juce::String();
}

void OctopusEngine::changed()
{
    ++gen;
    if (onStateChanged) onStateChanged();
}

// ------------------------------------------------------------------ image de la chaîne
void OctopusEngine::tick()
{
    // relecture de la chaîne ~7 fois par seconde : ce que l'utilisateur fait directement dans REAPER apparaît aussi
    if (++tickCount % 4 == 0) refreshNow();
    if (pendingFs >= 0 && juce::Time::getMillisecondCounterHiRes() - pendingAt >= kComboMs) pendingFs = -1;   // plus de double appui possible
    if (fillIdx >= 0 && juce::Time::getMillisecondCounterHiRes() >= fillAt) { const int f = fillIdx; fillIdx = -1; fillStates (f); }
    preloadTick();                                                             // v1.18.118
    if (tickCount % 8 == 3) host.tidyWindowTitles();                          // v1.18.127 : titres des fenêtres d'effets
    if (tickCount % 10 == 7) syncMidiTrack (false);                           // v1.18.134 / 137 : pistes MIDI et Print (~3 fois par seconde)
    if (tickCount % 3 == 1) host.midiEditorSync();                             // v1.18.139 : fenêtre MIDI sur les lignes CC du pédalier
    if (tickCount % 60 == 41) syncMidiNames();                                 // v1.18.139 : noms de ces lignes (~2 s)
    if (tickCount > 240 && tickCount % 90 == 47) host.cleanOrphans();          // v1.18.135 : pistes d'un Octopus retiré (~3 s)
    if (! msg.isEmpty() && juce::Time::getMillisecondCounterHiRes() >= msgUntil) { msg = {}; ++gen; }
}

// v1.18.134 : contrôleur MIDI choisi dans le menu (réglage commun à tous les Octopus) -> piste cachée « Octopus MIDI »
void OctopusEngine::syncMidiTrack (bool announce)
{
    if (! host.ready()) return;
    // réglages communs relus toutes les ~2 s (ou tout de suite après un choix au menu) ; l'armement de la piste guitare
    // est suivi ~3 fois par seconde pour que les pistes MIDI et Print soient prêtes quand on lance l'enregistrement
    if (announce || settingsAge-- <= 0)
    {
        settingsAge = 6;
        midiDev = OctoSettings::text ("midiInput");
        // v1.18.139 : rien n'a jamais été choisi (premier lancement) et un seul pédalier connu est branché -> il est pris.
        // « None » choisi au menu est un choix : il est gardé.
        if (midiDev.isEmpty() && ! OctoSettings::hasText ("midiInput"))
        {
            juce::StringArray pedals;
            for (auto& n : host.midiInputs()) if (Chocolate::looksLikePedal (n)) pedals.add (n);
            if (pedals.size() == 1) { midiDev = pedals[0]; OctoSettings::setText ("midiInput", midiDev); announce = true; }
        }
    }
    const auto dev = midiDev;
    const auto w = host.midiTrack (dev);
    if (w != midiWarn || announce)
    {
        midiWarn = w;
        if (w.isNotEmpty()) say (w, 9000.0);
        else if (announce) say (dev.isEmpty() ? juce::String ("MIDI controller : none (hidden MIDI track removed)")
                                              : "MIDI controller : " + dev, 5000.0);
    }
}

// ------------------------------------------------------------------ v1.18.139 : noms des CC du pédalier
std::map<int, juce::String> OctopusEngine::ccNames() const
{
    auto m = PedalCc::custom();                             // insert ne remplace jamais un nom déjà là
    for (int t = 0; t < fsE; ++t) if (const int c = cc[(size_t) t]; juce::isPositiveAndBelow (c, 120)) m.insert ({ c, targetName (t) });
    for (auto& [c, n] : profileNames) m.insert ({ c, n });
    return m;
}

juce::Array<int> OctopusEngine::knownCcs() const
{
    std::set<int> s = seenCc;
    for (auto& [c, n] : ccNames()) { juce::ignoreUnused (n); s.insert (c); }
    juce::Array<int> r;
    for (int c : s) r.add (c);
    return r;
}

void OctopusEngine::syncMidiNames (int force)
{
    if (! host.ready()) return;
    if (profilesAge-- <= 0) { profilesAge = 10; profileNames = PedalCc::fromProfiles(); }      // fichiers relus toutes les ~20 s
    host.midiNames (ccNames(), force);
}

void OctopusEngine::nameCc (int number, const juce::String& name)
{
    if (! juce::isPositiveAndBelow (number, 120)) return;
    PedalCc::setCustom (number, name);
    syncMidiNames (number);
    const auto m = ccNames();
    const auto it = m.find (number);
    say ("CC " + juce::String (number) + " : " + (it != m.end() ? it->second : juce::String ("no name")), 4000.0);
}

void OctopusEngine::refreshNow()
{
    Prof pf (prof[pfRefresh]);
    const bool r = host.ready();
    juce::Array<FxInfo> now;
    if (r)
    {
        const int n = host.count();
        for (int i = 0; i < n; ++i) now.add (host.info (i));
        // bypass de la pédale : un bloc dont l'interrupteur est coupé est affiché OFF
        for (int i = 0; i < n; ++i)
        {
            auto& f = now.getReference (i);
            if (f.isSelf || Routing::roleOf (f) != Routing::none) continue;
            bool inv = false;
            const bool pedal = usesPedalBypassFor (f, i, inv);
            const int p = bypassCache[f.guid].param, vst = bypassCache[f.guid].vst;
            if (pedal) { if (f.enabled) { const bool v = host.getParam (i, p) >= 0.5; f.enabled = (inv ? ! v : v) && (vst < 0 || host.getParam (i, vst) < 0.5); } continue; }
            if (p < 0) continue;                                 // pas d'interrupteur : case REAPER seule
            if (inLoad) { if (f.enabled) f.enabled = (host.getParam (i, p) >= 0.5) != inv; continue; }   // preset en cours de rappel
            // v1.18.109 : bloc coupé par REAPER. L'interrupteur de la pédale et la case REAPER vont ensemble (OFF = pédale
            // éteinte ET plus aucun calcul), et le bouton de la pédale garde sa fonction dans les deux sens :
            //   bouton coupé dans la pédale           -> la case REAPER se décoche (plus de calcul) ;
            //   bouton rallumé dans la pédale         -> la case se recoche ;
            //   case recochée dans REAPER             -> l'interrupteur de la pédale se rallume ;
            //   case décochée dans REAPER             -> l'interrupteur s'éteint (la pédale affiche OFF).
            // (1.18.106 remettait l'interrupteur sur ON à chaque coupure : le bouton de la pédale ne rallumait plus rien)
            const bool sw = (host.getParam (i, p) >= 0.5) != inv;
            bool en = f.enabled, nsw = sw;
            auto seen = swSeen.find (f.guid);
            const bool wasOff = seen != swSeen.end() && ! seen->second.enabled && ! seen->second.sw;
            if (en && ! sw)
            {
                if (wasOff) nsw = true;                          // recoché dans REAPER : on rallume la pédale
                else en = false;                                 // coupé dans la pédale : REAPER ne calcule plus
            }
            else if (! en && sw)
            {
                if (wasOff) en = true;                           // rallumé dans la pédale
                else nsw = false;                                // décoché dans REAPER : la pédale affiche OFF
            }
            if (en != f.enabled || nsw != sw)
            {
                host.beginUndo();
                if (nsw != sw) host.setParam (i, p, nsw != inv ? 1.0 : 0.0);
                if (en != f.enabled) host.setEnabled (i, en);
                host.endUndo (juce::String (en && nsw ? "enable " : "bypass ") + FxCat::shortName (f.name));
            }
            f.enabled = en && nsw;
            swSeen[f.guid] = { en, nsw };
        }
    }
    const int rs = r ? host.recState() : 0;
    if (rs != recSt) { recSt = rs; ++gen; }
    // voies parallèles : le Split affiche l'état du groupe (curseur Group du Merge)
    juce::Array<int> roles;
    auto gs = parseGroups (now, roles);
    for (auto& g : gs)
    {
        g.on = now.getReference (g.merge).enabled && host.getParam (g.merge, Routing::pGroupOn) >= 0.5;
        now.getReference (g.split).enabled = g.on;
    }
    const auto st = host.statusText();
    const auto tn = r ? host.trackName() : juce::String();
    // v1.18.115 : fenêtre d'un plugin ouverte -> on peut y changer de capture / IR : son état n'est plus « connu »
    if (! knownCore.empty()) for (auto& f : now) if (f.open) knownCore.erase (f.guid);

    bool diff = r != ready || st != status || tn != track || now.size() != fx.size();
    for (int i = 0; ! diff && i < now.size(); ++i) diff = ! now.getReference (i).sameAs (fx.getReference (i));
    if (diff)
    {
        ready = r; status = st; track = tn;
        fx = now;
        blk.clearQuick();
        for (int i = 0; i < fx.size(); ++i) if (! fx.getReference (i).isSelf) blk.add (i);
        ++gen;
    }
    grp = std::move (gs);
    roleOf = roles;
    groupOf.clearQuick(); laneOf.clearQuick();
    for (int i = 0; i < fx.size(); ++i) { groupOf.add (-1); laneOf.add (-1); }
    for (int k = 0; k < (int) grp.size(); ++k)
    {
        const auto& g = grp[(size_t) k];
        groupOf.set (g.split, k); groupOf.set (g.merge, k);
        for (auto m : g.markers) groupOf.set (m, k);
        for (int l = 0; l < (int) g.lanes.size(); ++l) for (auto i : g.lanes[(size_t) l]) { groupOf.set (i, k); laneOf.set (i, l); }
    }
    if (r && ! grp.empty()) syncGroups();
    if (r && host.tokenClash() && onTokenClash) onTokenClash();
    if (r && sigPending) { sigPending = false; sigLoaded = signature(); ++gen; }
}

juce::String OctopusEngine::signature() const
{
    juce::String s;
    for (auto i : blk) { const auto& f = fx.getReference (i); s << f.original << (f.enabled ? "+" : "-") << (f.offline ? "o" : "") << f.parallel << "|"; }
    return s;
}

int OctopusEngine::blockOf (const juce::String& guid) const
{
    const auto gd = guid.startsWith ("ab:") ? guid.substring (3) : guid;     // footswitch A <-> B : le Split du groupe
    for (int k = 0; k < blk.size(); ++k) if (fx.getReference (blk[k]).guid == gd) return k;
    return -1;
}

int OctopusEngine::chainIndexForBlock (int blockPos) const
{
    if (blockPos < 0) blockPos = 0;
    if (blockPos >= blk.size()) return fx.size();          // à la fin de la chaîne
    return blk[blockPos];                                    // juste avant ce bloc
}

// ------------------------------------------------------------------ actions sur les blocs
// ------------------------------------------------------------------ bypass de la pédale / de REAPER
static bool isOnSwitchName (const juce::String& raw, bool& invert)
{
    const auto n = raw.trim().toLowerCase();
    if (n == "bypass" || n.startsWith ("bypass ") || n == "bypassed") { invert = true; return true; }
    invert = false;
    static const char* on[] = { "on", "on/off", "on / off", "effect on", "fx on", "enable", "enabled", "active", "power", "footswitch", "effect", "engage" };
    for (auto* o : on) if (n == o) return true;
    return n.startsWith ("footswitch") || n.startsWith ("effect on") || n.startsWith ("on/off");
}

bool OctopusEngine::usesPedalBypassFor (const FxInfo& f, int i, bool& invert)
{
    auto it = bypassCache.find (f.guid);
    // v1.18.145 : plugin hors ligne au moment de la recherche (aucun réglage lisible) : cherché de nouveau quand il revient
    if (it != bypassCache.end() && it->second.retry && ! f.offline) { bypassCache.erase (it); it = bypassCache.end(); }
    if (it == bypassCache.end())
    {
        BypassInfo b;
        const int n = host.numParams (i);
        b.retry = f.offline;
        // REAPER ajoute « Bypass », « Wet », « Delta » à la fin de chaque effet : c'est son propre bypass, on l'ignore
        int lim = n;
        if (n >= 3 && host.paramName (i, n - 3) == "Bypass" && host.paramName (i, n - 2) == "Wet" && host.paramName (i, n - 1) == "Delta") lim = n - 3;
        for (int p = 0; p < lim; ++p)
        {
            bool inv = false;
            if (isOnSwitchName (host.paramName (i, p), inv) && host.paramSteps (i, p) == 2) { b.param = p; b.invert = inv; break; }
        }
        // v1.18.143 : la pédale a son interrupteur ET le bypass du format VST3 (« Bypass », plus loin dans la liste). Resté
        // allumé dans un ancien projet ou preset, il laisserait l'effet muet : Octopus en tient compte et le remet à zéro
        for (int p = lim - 1; b.param >= 0 && p > b.param; --p)
            if (host.paramName (i, p) == "Bypass" && host.paramSteps (i, p) == 2) { b.vst = p; break; }
        it = bypassCache.emplace (f.guid, b).first;
    }
    invert = it->second.invert;
    if (it->second.param < 0) return false;
    const int pref = bypassPref (f.original);
    if (pref != bypassAuto) return pref == bypassPedal;
    return keepsTrails (f.original);
}

// mode automatique : seuls les effets à queue (delays, reverbs, freeze) gardent l'interrupteur de la pédale,
// pour que répétitions et reverb s'éteignent naturellement ; tous les autres sont coupés par REAPER (plus aucun calcul)
bool OctopusEngine::keepsTrails (const juce::String& plugin)
{
    static std::map<juce::String, bool> known;                  // v1.18.145 : réponse gardée (demandée 7 fois par seconde par effet)
    if (const auto it = known.find (plugin); it != known.end()) return it->second;
    const int k = FxCat::classify (plugin);
    const auto n = FxCat::shortName (plugin).toLowerCase();
    return known[plugin] = k == FxCat::delay || k == FxCat::reverb
                           || n.contains ("freeze") || n.contains ("shimmer") || n.contains ("textur") || n.contains ("backdraft");
}

int OctopusEngine::pedalBypassParam (int i, bool& invert)
{
    if (! juce::isPositiveAndBelow (i, fx.size())) return -1;
    usesPedalBypassFor (fx.getReference (i), i, invert);
    return bypassCache[fx.getReference (i).guid].param;
}

bool OctopusEngine::usesPedalBypass (int i)
{
    bool inv = false;
    return juce::isPositiveAndBelow (i, fx.size()) && usesPedalBypassFor (fx.getReference (i), i, inv);
}

int OctopusEngine::bypassPref (const juce::String& plugin) const
{
    auto it = bypassPrefs.find (plugin);
    return it == bypassPrefs.end() ? bypassAuto : it->second;
}

void OctopusEngine::setBypassPref (const juce::String& plugin, int pref)
{
    // en changeant de mode, l'effet garde l'état affiché : on remet l'autre interrupteur sur ON
    juce::Array<std::pair<int, bool>> states;
    for (auto i : blk) if (FxCat::sameFxName (fx.getReference (i).original, plugin)) states.add ({ i, fx.getReference (i).enabled });
    if (pref == bypassAuto) bypassPrefs.erase (plugin); else bypassPrefs[plugin] = pref;
    host.beginUndo();
    for (auto& s : states)
    {
        bool inv = false;
        const int p = pedalBypassParam (s.first, inv);
        if (p >= 0) host.setParam (s.first, p, (inv ? 0.0 : 1.0));           // interrupteur de la pédale sur ON
        host.setEnabled (s.first, true);
        setOn (s.first, s.second);
    }
    host.endUndo ("bypass mode " + FxCat::shortName (plugin));
    refreshNow();
    changed();
}

void OctopusEngine::setOn (int i, bool on)
{
    if (roleAt (i) == Routing::split)          // un groupe : son curseur Group (sinon le signal passe sec)
    {
        const int g = groupAt (i);
        if (g >= 0) host.setParam (grp[(size_t) g].merge, Routing::pGroupOn, on ? 1.0 : 0.0);
        return;
    }
    if (roleAt (i) != Routing::none) return;
    bool inv = false;
    if (usesPedalBypass (i))
    {
        const int p = pedalBypassParam (i, inv);
        if (! host.info (i).enabled) host.setEnabled (i, true);
        host.setParam (i, p, (on != inv) ? 1.0 : 0.0);
        const int vst = bypassCache[fx.getReference (i).guid].vst;
        if (vst >= 0 && host.getParam (i, vst) >= 0.5) host.setParam (i, vst, 0.0);       // une seule façon d'éteindre : la pédale
    }
    else
    {
        // v1.18.109 : interrupteur de la pédale et case REAPER ensemble, pour que le bouton de la pédale reste utilisable
        const int p = pedalBypassParam (i, inv);
        if (p >= 0) host.setParam (i, p, (on != inv) ? 1.0 : 0.0);
        host.setEnabled (i, on);
        if (p >= 0) swSeen[fx.getReference (i).guid] = { on, on };
    }
}

void OctopusEngine::setEnabled (int i, bool on)
{
    if (! ready || ! juce::isPositiveAndBelow (i, fx.size()) || fx.getReference (i).isSelf) return;
    host.beginUndo();
    setOn (i, on);
    host.endUndo (juce::String (on ? "enable " : "bypass ") + FxCat::shortName (fx.getReference (i).name));
    refreshNow();
}

void OctopusEngine::toggle (int i)
{
    if (juce::isPositiveAndBelow (i, fx.size())) setEnabled (i, ! fx.getReference (i).enabled);
}

void OctopusEngine::remove (int i)
{
    if (! ready || ! juce::isPositiveAndBelow (i, fx.size()) || fx.getReference (i).isSelf) return;
    const auto guid = fx.getReference (i).guid;
    const auto name = FxCat::shortName (fx.getReference (i).name);
    host.beginUndo();
    const bool ok = host.remove (i);
    host.endUndo ("remove " + name);
    if (ok)
    {
        for (auto& s : stompGuids) s.removeString (guid);
        say ("Removed " + name);
        changed();
    }
    refreshNow();
}

void OctopusEngine::moveBlock (int i, int toBlockPos)
{
    if (! ready || ! juce::isPositiveAndBelow (i, fx.size()) || fx.getReference (i).isSelf) return;
    // ordre final de la chaîne complète : on retire l'effet, puis on le replace devant le bloc visé
    juce::Array<int> rest;
    for (int k = 0; k < fx.size(); ++k) if (k != i) rest.add (k);
    juce::Array<int> restBlocks;
    for (auto k : rest) if (! fx.getReference (k).isSelf) restBlocks.add (k);
    int finalIndex = rest.size();
    if (juce::isPositiveAndBelow (toBlockPos, restBlocks.size())) finalIndex = rest.indexOf (restBlocks[toBlockPos]);
    if (finalIndex == i) return;
    host.beginUndo();
    host.move (i, finalIndex);
    host.endUndo ("move " + FxCat::shortName (fx.getReference (i).name));
    refreshNow();
}

bool OctopusEngine::addFx (const InstalledFx& f, int blockPos)
{
    if (! ready) { say (status); return false; }
    const int at = chainIndexForBlock (blockPos);
    host.beginUndo();
    int pos = host.add (f.name, at);
    if (pos < 0 && f.name.startsWith ("JS") && f.ident.isNotEmpty())    // JS : par son chemin
        pos = host.add ("JS:" + f.ident, at);
    host.endUndo ("add " + FxCat::shortName (f.name));
    refreshNow();
    if (pos < 0) { say ("REAPER could not load " + FxCat::shortName (f.name)); return false; }
    say ("Added " + FxCat::shortName (f.name));
    return true;
}

int OctopusEngine::addFxList (const juce::Array<InstalledFx>& list, int blockPos)
{
    if (! ready) { say (status); return 0; }
    if (list.size() == 1) return addFx (list.getReference (0), blockPos) ? 1 : 0;
    int at = chainIndexForBlock (blockPos), added = 0;
    juce::StringArray failed;
    host.beginUndo();
    for (auto& f : list)
    {
        int pos = host.add (f.name, at);
        if (pos < 0 && f.name.startsWith ("JS") && f.ident.isNotEmpty()) pos = host.add ("JS:" + f.ident, at);
        if (pos < 0) { failed.add (FxCat::shortName (f.name)); continue; }
        at = pos + 1;                                             // le suivant juste après, dans l'ordre choisi
        ++added;
    }
    host.endUndo ("add " + juce::String (added) + " effects");
    refreshNow();
    if (failed.isEmpty()) say ("Added " + juce::String (added) + " effects");
    else say ("Added " + juce::String (added) + ", REAPER could not load " + failed.joinIntoString (", "), 4500.0);
    return added;
}

bool OctopusEngine::isChroma (const FxInfo& f)
{
    static std::map<juce::String, bool> known;                  // v1.18.145 : réponse gardée (demandée 30 fois par seconde par effet)
    const auto& n = f.original.isNotEmpty() ? f.original : f.name;
    if (const auto it = known.find (n); it != known.end()) return it->second;
    return known[n] = (n.containsIgnoreCase ("CHROMA") || n.containsIgnoreCase ("Tuna")) && (n.containsIgnoreCase ("NINE HANDS") || n.containsIgnoreCase ("Studio Wiga"));
}

int OctopusEngine::chromaIndex() const
{
    if (! ready) return -1;
    for (int i = 0; i < fx.size(); ++i)
    {
        const auto& f = fx.getReference (i);
        if (! f.isSelf && f.enabled && ! f.offline && isChroma (f)) return i;
    }
    return -1;
}

void OctopusEngine::openWindow (int i, bool show)
{
    if (ready && juce::isPositiveAndBelow (i, fx.size())) { host.showWindow (i, show); refreshNow(); }
}

void OctopusEngine::focusWindow (int i)
{
    if (ready && juce::isPositiveAndBelow (i, fx.size())) { host.focusWindow (i); refreshNow(); }
}

void OctopusEngine::setParallel (int i, bool on)
{
    if (! ready || ! juce::isPositiveAndBelow (i, fx.size())) return;
    host.beginUndo();
    host.setParallel (i, on ? 1 : 0);
    host.endUndo ("parallel");
    refreshNow();
}

// ------------------------------------------------------------------ voies parallèles (split / merge)
std::vector<OctopusEngine::Group> OctopusEngine::parseGroups (const juce::Array<FxInfo>& chain, juce::Array<int>& roles)
{
    roles.clearQuick();
    for (auto& f : chain) roles.add (f.isSelf ? Routing::none : Routing::roleOf (f));
    std::vector<Group> out;
    for (int i = 0; i < chain.size(); ++i)
    {
        if (roles[i] != Routing::split) continue;
        Group g; g.split = i; g.guid = chain.getReference (i).guid; g.lanes.emplace_back();
        int j = i + 1;
        for (; j < chain.size(); ++j)
        {
            const int r = roles[j];
            if (r == Routing::split) break;                                  // Split sans Merge : pas un groupe
            if (r == Routing::merge) { g.merge = j; break; }
            if (r == Routing::pathB || r == Routing::pathC)
            {
                if ((int) g.lanes.size() >= Routing::kMaxLanes) break;
                g.markers.add (j); g.lanes.emplace_back(); continue;
            }
            if (! chain.getReference (j).isSelf) g.lanes.back().add (j);
        }
        if (g.merge < 0) continue;                                           // repères orphelins : affichés comme des blocs
        out.push_back (g);
        i = g.merge;
    }
    // les repères qui n'appartiennent à aucun groupe redeviennent des blocs ordinaires (on peut les supprimer)
    juce::Array<int> used;
    for (auto& g : out) { used.add (g.split); used.add (g.merge); used.addArray (g.markers); }
    for (int i = 0; i < roles.size(); ++i) if (roles[i] != Routing::none && ! used.contains (i)) roles.set (i, Routing::none);
    return out;
}

int OctopusEngine::roleAt (int i) const  { return juce::isPositiveAndBelow (i, roleOf.size()) ? roleOf[i] : Routing::none; }
int OctopusEngine::groupAt (int i) const { return juce::isPositiveAndBelow (i, groupOf.size()) ? groupOf[i] : -1; }
int OctopusEngine::laneAt (int i) const  { return juce::isPositiveAndBelow (i, laneOf.size()) ? laneOf[i] : -1; }

int OctopusEngine::laneEndBlock (int g, int lane) const
{
    if (! juce::isPositiveAndBelow (g, (int) grp.size())) return blk.size();
    const auto& G = grp[(size_t) g];
    const int end = lane + 1 < (int) G.lanes.size() ? G.markers[lane] : G.merge;   // repère qui ferme cette voie
    return blk.indexOf (end);
}

juce::String OctopusEngine::blockName (int i) const
{
    if (! juce::isPositiveAndBelow (i, fx.size())) return {};
    if (roleAt (i) == Routing::split && groupAt (i) >= 0)
    {
        juce::StringArray n;
        for (auto& l : grp[(size_t) groupAt (i)].lanes) n.add (l.isEmpty() ? juce::String ("-") : FxCat::shortName (fx.getReference (l[0]).name));
        return n.joinIntoString (" || ");
    }
    return FxCat::shortName (fx.getReference (i).name);
}

int OctopusEngine::blockKind (int i) const
{
    if (! juce::isPositiveAndBelow (i, fx.size())) return -1;
    if (roleAt (i) == Routing::split && groupAt (i) >= 0)
    {
        for (auto& l : grp[(size_t) groupAt (i)].lanes) if (! l.isEmpty()) return FxCat::classify (fx.getReference (l[0]).original);
        return FxCat::utility;
    }
    return FxCat::classify (fx.getReference (i).original);
}

bool OctopusEngine::installRouting()
{
    const auto folder = host.routingFolder();
    if (folder == juce::File()) return true;                 // hôte de démonstration : rien à écrire
    return Routing::install (folder);
}

int OctopusEngine::addRouting (int role, int at) { return host.add (Routing::addName (role), at); }

int OctopusEngine::indexOfGuid (const juce::String& guid) const
{
    const int n = host.count();
    for (int i = 0; i < n; ++i) if (host.info (i).guid == guid) return i;
    return -1;
}

void OctopusEngine::moveBefore (const juce::String& moving, const juce::String& target)
{
    const int from = indexOfGuid (moving), t = indexOfGuid (target);
    if (from < 0 || t < 0 || from == t) return;
    host.move (from, from < t ? t - 1 : t);
}

// Merge suit la forme du groupe : nombre de voies, voies vides muettes ; la piste garde ses 8 canaux
void OctopusEngine::syncGroups()
{
    host.ensureChannels (Routing::kChannels);
    for (auto& g : grp)
    {
        const int n = (int) g.lanes.size();
        auto put = [this, &g] (int p, double v) { if (std::abs (host.getParam (g.merge, p) - v) > 1.0e-4) host.setParam (g.merge, p, v); };
        put (Routing::pPaths, Routing::pathsNorm (n));
        // réparation des splits faits avant 1.18.103 : les trois voies à +8,0 dB exactement = 0 dB mal écrit
        {
            bool bug = true;
            for (int l = 0; l < Routing::kMaxLanes && bug; ++l) bug = std::abs (mixGet (g.merge, l, Routing::mixLevel) - 8.0) < 0.05;
            if (bug) for (int l = 0; l < Routing::kMaxLanes; ++l) mixPut (g.merge, l, Routing::mixLevel, 0.0);
        }
        for (int l = 0; l < Routing::kMaxLanes; ++l)
            put (Routing::laneParam (l, Routing::mixPresent), l < n && ! g.lanes[(size_t) l].isEmpty() ? 1.0 : 0.0);
    }
}

bool OctopusEngine::split (int i, int moving)
{
    if (! ready || ! juce::isPositiveAndBelow (i, fx.size()) || fx.getReference (i).isSelf || roleAt (i) != Routing::none || groupAt (i) >= 0) return false;
    if (moving >= 0 && (! juce::isPositiveAndBelow (moving, fx.size()) || roleAt (moving) != Routing::none || moving == i || fx.getReference (moving).isSelf)) return false;
    if (! installRouting()) { say ("Split : could not write the routing effects in REAPER's Effects folder", 5000.0); return false; }
    const auto target = fx.getReference (i).guid;
    const auto mov = moving >= 0 ? fx.getReference (moving).guid : juce::String();
    const auto name = FxCat::shortName (fx.getReference (i).name);
    host.beginUndo();
    host.ensureChannels (Routing::kChannels);
    juce::StringArray added;
    bool ok = true;
    for (int role : { (int) Routing::merge, (int) Routing::pathB, (int) Routing::split })   // -> Split, bloc, Path B, Merge
    {
        const int t = indexOfGuid (target);
        const int at = addRouting (role, role == Routing::split ? t : t + 1);
        if (at < 0) { ok = false; break; }
        added.add (host.info (at).guid);
    }
    if (! ok)
    {
        for (auto& gd : added) { const int k = indexOfGuid (gd); if (k >= 0) host.remove (k); }
        host.endUndo ("split");
        refreshNow();
        say ("Split : REAPER could not load the routing effects (REAPER 6 or newer, JS effects)", 5000.0);
        return false;
    }
    if (mov.isNotEmpty()) moveBefore (mov, added[0]);          // le bloc glissé : en voie B
    {
        // réglages de départ du mélange : groupe actif, voies à 0 dB, au centre, phase normale
        const int mi = indexOfGuid (added[0]);
        host.setParam (mi, Routing::pGroupOn, 1.0);
        for (int l = 0; l < Routing::kMaxLanes; ++l)
        {
            mixPut (mi, l, Routing::mixLevel, 0.0);
            mixPut (mi, l, Routing::mixPan, 0.0);
            host.setParam (mi, Routing::laneParam (l, Routing::mixPhase), 0.0);
            host.setParam (mi, Routing::laneParam (l, Routing::mixMute), 0.0);
        }
    }
    host.endUndo ("split " + name);
    refreshNow();
    say (mov.isNotEmpty() ? "Split : " + name + " || " + FxCat::shortName (fx.getReference (indexOfGuid (mov)).name)
                          : "Split : " + name + " on path A, path B is empty (click its +)");
    changed();
    return true;
}

bool OctopusEngine::addPath (int g, int moving)
{
    if (! ready || ! juce::isPositiveAndBelow (g, (int) grp.size())) return false;
    const auto G = grp[(size_t) g];
    if ((int) G.lanes.size() >= Routing::kMaxLanes) { say ("A group has 3 paths at most"); return false; }
    if (moving >= 0 && (roleAt (moving) != Routing::none || fx.getReference (moving).isSelf)) return false;
    if (! installRouting()) { say ("Could not write the routing effects", 4000.0); return false; }
    const auto mergeGuid = fx.getReference (G.merge).guid;
    const auto mov = moving >= 0 ? fx.getReference (moving).guid : juce::String();
    host.beginUndo();
    const int at = addRouting (Routing::markerRole ((int) G.lanes.size()), indexOfGuid (mergeGuid));
    if (at >= 0 && mov.isNotEmpty()) moveBefore (mov, mergeGuid);
    host.endUndo ("add path");
    refreshNow();
    if (at < 0) { say ("REAPER could not load the routing effect", 4000.0); return false; }
    say ("Path " + juce::String::charToString ((juce::juce_wchar) ('A' + (int) G.lanes.size())) + " added");
    changed();
    return true;
}

bool OctopusEngine::unsplit (int g)
{
    if (! ready || ! juce::isPositiveAndBelow (g, (int) grp.size())) return false;
    const auto G = grp[(size_t) g];
    juce::Array<int> idx { G.split, G.merge };
    idx.addArray (G.markers);
    idx.sort();
    host.beginUndo();
    for (int k = idx.size(); --k >= 0;) host.remove (idx[k]);
    host.endUndo ("merge paths in series");
    for (auto& s : stompGuids) { s.removeString (G.guid); s.removeString (swapKey (G.guid)); }
    folded.removeString (G.guid);
    refreshNow();
    say ("Paths merged in series");
    changed();
    return true;
}

bool OctopusEngine::removePath (int g, int lane)
{
    if (! ready || ! juce::isPositiveAndBelow (g, (int) grp.size())) return false;
    const auto G = grp[(size_t) g];
    if (! juce::isPositiveAndBelow (lane, (int) G.lanes.size())) return false;
    juce::StringArray gone;
    for (auto i : G.lanes[(size_t) lane]) gone.add (fx.getReference (i).guid);
    if ((int) G.lanes.size() <= 2)
    {
        // il ne reste qu'une voie : le groupe disparaît, l'autre voie reste en série
        juce::Array<int> idx { G.split, G.merge };
        idx.addArray (G.markers);
        idx.addArray (G.lanes[(size_t) lane]);
        idx.sort();
        host.beginUndo();
        for (int k = idx.size(); --k >= 0;) host.remove (idx[k]);
        host.endUndo ("remove path");
        for (auto& s : stompGuids) { s.removeString (G.guid); s.removeString (swapKey (G.guid)); for (auto& gd : gone) s.removeString (gd); }
        folded.removeString (G.guid);
    }
    else
    {
        // 3 voies -> 2 : on retire les effets de la voie et les repères, puis on remet Path B à la nouvelle frontière
        juce::Array<int> idx;
        idx.addArray (G.markers);
        idx.addArray (G.lanes[(size_t) lane]);
        idx.sort();
        int firstLen = 0;
        for (int l = 0; l < (int) G.lanes.size(); ++l) if (l != lane) { firstLen = G.lanes[(size_t) l].size(); break; }
        const auto splitGuid = G.guid;
        host.beginUndo();
        for (int k = idx.size(); --k >= 0;) host.remove (idx[k]);
        addRouting (Routing::pathB, indexOfGuid (splitGuid) + 1 + firstLen);
        host.endUndo ("remove path");
        for (auto& s : stompGuids) for (auto& gd : gone) s.removeString (gd);
    }
    refreshNow();
    say ("Path " + juce::String::charToString ((juce::juce_wchar) ('A' + lane)) + " removed");
    changed();
    return true;
}

double OctopusEngine::mixValue (int g, int lane, int what) const
{
    if (! ready || ! juce::isPositiveAndBelow (g, (int) grp.size())) return 0.0;
    return mixGet (grp[(size_t) g].merge, lane, what);
}

// v1.18.103 : niveau et pan du Merge en valeurs réelles (dB, -100..100) ; la valeur normalisée de REAPER ne tombait pas
// juste sur les curseurs JS (0 dB demandé -> +8 dB dans le Merge, d'où le gain en trop en split)
double OctopusEngine::mixGet (int fxIndex, int lane, int what) const
{
    const int p = Routing::laneParam (lane, what);
    double v = 0.0;
    if ((what == Routing::mixLevel || what == Routing::mixPan) && host.getParamReal (fxIndex, p, v)) return v;
    return Routing::fromNorm (what, host.getParam (fxIndex, p));
}

void OctopusEngine::mixPut (int fxIndex, int lane, int what, double v)
{
    const int p = Routing::laneParam (lane, what);
    if ((what == Routing::mixLevel || what == Routing::mixPan) && host.setParamReal (fxIndex, p, v)) return;
    host.setParam (fxIndex, p, Routing::toNorm (what, v));
}

void OctopusEngine::setMix (int g, int lane, int what, double v)
{
    if (! ready || ! juce::isPositiveAndBelow (g, (int) grp.size())) return;
    mixPut (grp[(size_t) g].merge, lane, what, v);
    ++gen;
}

juce::String OctopusEngine::swapKeyOf (int g) const
{
    return juce::isPositiveAndBelow (g, (int) grp.size()) ? swapKey (grp[(size_t) g].guid) : juce::String();
}

int OctopusEngine::soloLane (int g) const
{
    if (! ready || ! juce::isPositiveAndBelow (g, (int) grp.size())) return -1;
    const auto& G = grp[(size_t) g];
    int one = -1, n = 0;
    for (int l = 0; l < (int) G.lanes.size(); ++l)
        if (! G.lanes[(size_t) l].isEmpty() && host.getParam (G.merge, Routing::laneParam (l, Routing::mixMute)) < 0.5) { one = l; ++n; }
    return n == 1 ? one : -1;
}

void OctopusEngine::nextLane (int g)
{
    if (! ready || ! juce::isPositiveAndBelow (g, (int) grp.size())) return;
    const auto G = grp[(size_t) g];
    juce::Array<int> playable;
    for (int l = 0; l < (int) G.lanes.size(); ++l) if (! G.lanes[(size_t) l].isEmpty()) playable.add (l);
    if (playable.isEmpty()) return;
    const int cur = soloLane (g);
    const int next = cur < 0 ? playable[0] : playable[(playable.indexOf (cur) + 1) % playable.size()];   // plusieurs voies : d'abord A
    for (int l = 0; l < (int) G.lanes.size(); ++l)
        host.setParam (G.merge, Routing::laneParam (l, Routing::mixMute), l == next ? 0.0 : 1.0);
    if (! G.on) host.setParam (G.merge, Routing::pGroupOn, 1.0);
    ++gen;
    say ("Path " + juce::String::charToString ((juce::juce_wchar) ('A' + next)) + " : "
         + FxCat::shortName (fx.getReference (G.lanes[(size_t) next][0]).name));
    refreshNow();
}

void OctopusEngine::selectLane (int g, int lane)
{
    if (! ready || ! juce::isPositiveAndBelow (g, (int) grp.size())) return;
    const auto G = grp[(size_t) g];
    if (! juce::isPositiveAndBelow (lane, (int) G.lanes.size()) || G.lanes[(size_t) lane].isEmpty()) return;
    for (int l = 0; l < (int) G.lanes.size(); ++l)
        host.setParam (G.merge, Routing::laneParam (l, Routing::mixMute), l == lane ? 0.0 : 1.0);
    if (! G.on) host.setParam (G.merge, Routing::pGroupOn, 1.0);
    ++gen;
    say ("Path " + juce::String::charToString ((juce::juce_wchar) ('A' + lane)) + " : "
         + FxCat::shortName (fx.getReference (G.lanes[(size_t) lane][0]).name));
    refreshNow();
}

bool OctopusEngine::isFolded (int g) const { return juce::isPositiveAndBelow (g, (int) grp.size()) && folded.contains (grp[(size_t) g].guid); }

void OctopusEngine::toggleFold (int g)
{
    if (! juce::isPositiveAndBelow (g, (int) grp.size())) return;
    const auto& gd = grp[(size_t) g].guid;
    if (folded.contains (gd)) folded.removeString (gd); else folded.add (gd);
    ++gen;
    changed();
}

const juce::Array<InstalledFx>& OctopusEngine::installedList (bool reload)
{
    if (reload || ! installedLoaded)
    {
        installedCache = host.installed();
        installedLoaded = installedCache.size() > 0;
        std::sort (installedCache.begin(), installedCache.end(), [] (const InstalledFx& a, const InstalledFx& b)
                   { return FxCat::shortName (a.name).compareNatural (FxCat::shortName (b.name)) < 0; });
    }
    return installedCache;
}

// ------------------------------------------------------------------ footswitchs
void OctopusEngine::setMode (Mode m)
{
    if (m == md) return;
    md = m;
    say (m == presetMode ? "PRESET mode : footswitches recall presets" : "STOMP mode : footswitches switch blocks");
    changed();
}

juce::String OctopusEngine::comboName (int k)
{
    static const char* n[kCombos] = { "A+B", "B+C", "C+D" };
    return n[juce::jlimit (0, kCombos - 1, k)];
}

juce::String OctopusEngine::comboActionName (int a)
{
    static const char* n[numComboActions] = { "Nothing", "Tuner (CHROMA)", "Bank down", "Bank up", "PRESET / STOMP mode", "Send a MIDI CC", "Switch effects", "Footswitch" };
    return n[juce::jlimit (0, numComboActions - 1, a)];
}

void OctopusEngine::setCombo (int k, int action, int ccNumber)
{
    k = juce::jlimit (0, kCombos - 1, k);
    comboAct[(size_t) k] = juce::jlimit (0, numComboActions - 1, action);
    if (ccNumber >= 0) comboCcNum[(size_t) k] = juce::jlimit (0, 127, ccNumber);
    changed();
}

juce::String OctopusEngine::comboTitle (int k) const
{
    const juce::String key = k == 0 ? "E (A+B)" : k == 2 ? "F (C+D)" : "B+C";
    const int a = comboAction (k);
    if (k != 1) return juce::String (k == 0 ? "E" : "F") + " (" + comboName (k) + ") : " + fsTitle (keyOfCombo (k)) + "  " + fsText (keyOfCombo (k));
    if (k == 1) return "Tuner" + (cc[(size_t) tunerToggle] >= 0 ? "  (CC " + juce::String (cc[(size_t) tunerToggle]) + ")" : juce::String ("  (MIDI learn : right-click)"));
    return key + " : " + (a == comboCc ? "CC " + juce::String (comboCcNumber (k)) : comboActionName (a));
}

juce::String OctopusEngine::comboLabel (int k) const
{
    if (k == 0) return "E";                               // footswitchs virtuels E et F, comme sur le pédalier
    if (k == 2) return "F";
    switch (comboAction (k))
    {
        case comboTuner:    return "CHROMA";
        case comboBankDown: return juce::String::fromUTF8 ("BANK \xe2\x88\x92");
        case comboBankUp:   return "BANK +";
        case comboMode:     return "MODE";
        case comboCc:       return "CC " + juce::String (comboCcNumber (k));
        case comboStomp:    return "FX";
        default:            return {};
    }
}

bool OctopusEngine::inCombo (int f) const
{
    return (f >= 1 && comboAction (f - 1) != comboNone) || (f <= 2 && comboAction (f) != comboNone);
}

void OctopusEngine::triggerCombo (int k)
{
    switch (comboAction (k))
    {
        case comboTuner:    toggleTuner(); break;
        case comboBankDown: bankStep (-1); break;
        case comboBankUp:   bankStep (1); break;
        case comboMode:     setMode (md == presetMode ? stompMode : presetMode); break;
        case comboCc:
            if (onSendCc) onSendCc (comboCcNumber (k));
            comboFlash[(size_t) juce::jlimit (0, kCombos - 1, k)] = juce::Time::getMillisecondCounterHiRes() + 260.0;
            say (comboTitle (k) + " sent");
            break;
        case comboStomp:
        case comboKey:
            if (keyOfCombo (k) >= 0) press (keyOfCombo (k));     // E / F : comme A-D (preset en mode PRESET, effets en STOMP)
            break;
        default: break;
    }
}

// appui sur un footswitch : il agit tout de suite (aucune attente) ; si son voisin arrive dans les kComboMs,
// le premier appui est annulé et c'est l'action du double appui qui est faite (E, F, accordeur...)
void OctopusEngine::pressFs (int f)
{
    if (! juce::isPositiveAndBelow (f, 4)) return;          // footswitchs physiques A-D (E / F : leurs doubles appuis)
    const double now = eventMs > 0.0 ? eventMs : juce::Time::getMillisecondCounterHiRes();
    // accordeur ouvert : un footswitch (ou un double appui) le ferme, sans changer de preset ni de bloc
    if (juce::Time::getMillisecondCounterHiRes() < swallowUntil) return;
    if (tunerOn())
    {
        pendingFs = -1;
        toggleTuner();
        swallowUntil = juce::Time::getMillisecondCounterHiRes() + kComboMs;
        return;
    }
    if (pendingFs >= 0 && std::abs (pendingFs - f) == 1 && now - pendingAt < kComboMs)
    {
        const int k = juce::jmin (pendingFs, f);
        if (comboAction (k) != comboNone)
        {
            pendingFs = -1;
            revertProvisional (k);
            triggerCombo (k);
            return;
        }
    }
    // mémorise ce qu'il faudrait défaire si ce premier appui devient un double appui
    provPrevCur = cur;
    provRestorable = cur >= 0 && ! modified() && presets[(size_t) cur].saved;
    provStates.clear();
    if (md == stompMode)
        for (auto& g : stompGuids[f])
            for (auto& x : fx) if (x.guid == g) provStates.push_back ({ g, x.enabled });
    press (f);
    pendingFs = inCombo (f) ? f : -1;
    // le délai du double appui part de la FIN du premier appui : un preset long à charger (B = 1B...) ne mange pas
    // le temps laissé au voisin (sinon B+C, dont le premier appui charge souvent une autre chaîne, était manqué)
    pendingAt = juce::Time::getMillisecondCounterHiRes();
    juce::ignoreUnused (now);
}

void OctopusEngine::revertProvisional (int comboK)
{
    if (md == stompMode)
    {
        if (provStates.empty()) return;
        host.beginUndo();
        for (auto& [g, on] : provStates)
            for (int i = 0; i < fx.size(); ++i)
                if (fx.getReference (i).guid == g && fx.getReference (i).enabled != on) setOn (i, on);
        host.endUndo ("double press");
        refreshNow();
        return;
    }
    // PRESET : E / F chargent leur propre preset juste après. B+C (« G », l'accordeur) agit tout de suite, comme E / F :
    // le preset d'avant n'est rappelé qu'en fermant l'accordeur (pas de second chargement au moment du double appui)
    if (keyOfCombo (comboK) >= 0) return;
    if (comboAction (comboK) == comboTuner)
    {
        nextTunerReturn = provRestorable && provPrevCur >= 0 && provPrevCur != cur ? provPrevCur : -1;
        return;
    }
    if (provRestorable && provPrevCur >= 0 && provPrevCur != cur) load (provPrevCur);
}

void OctopusEngine::toggleTuner()
{
    if (! ready) { say (status); return; }
    const bool closing = tunerOn();
    if (! closing) { tunerReturn = nextTunerReturn; nextTunerReturn = -1; }
    // un bloc CHROMA allumé dans la chaîne : B+C l'éteint (retour à la chaîne)
    const int ci = chromaIndex();
    if (ci >= 0)
    {
        host.beginUndo();
        host.setEnabled (ci, false);
        host.endUndo ("tuner off");
        refreshNow();
        say ("Tuner off");
    }
    // sinon : l'accordeur intégré d'Octopus (moteur de CHROMA), sans plugin CHROMA dans la chaîne
    else if (onInternalTuner) onInternalTuner();
    // accordeur ouvert par B+C depuis un autre preset : en le fermant, ce preset revient
    if (closing && tunerReturn >= 0)
    {
        const int r = tunerReturn;
        tunerReturn = -1;
        if (r != cur) load (r);
    }
    else if (closing) tunerReturn = -1;
}

void OctopusEngine::press (int f)
{
    if (! juce::isPositiveAndBelow (f, kFs)) return;
    if (md == presetMode)
    {
        const int idx = viewBank * kSlots + f;
        if (idx == cur && ! modified()) { say (label (idx) + " already loaded"); return; }
        load (idx);
        return;
    }
    switchGroup (f);
}

// bascule le groupe de blocs commandés (tous OFF si l'un est ON, sinon tous ON) : A-D en STOMP, E / F dans les deux modes
void OctopusEngine::switchGroup (int f)
{
    if (! juce::isPositiveAndBelow (f, kKeys)) return;
    juce::Array<int> idx, swaps;
    bool anyOn = false;
    for (auto& g : stompGuids[f])
    {
        if (g.startsWith ("ab:"))
        {
            for (int k = 0; k < (int) grp.size(); ++k) if (grp[(size_t) k].guid == g.substring (3)) swaps.add (k);
            continue;
        }
        for (int i = 0; i < fx.size(); ++i)
            if (fx.getReference (i).guid == g) { idx.add (i); anyOn = anyOn || fx.getReference (i).enabled; }
    }
    if (! swaps.isEmpty())
    {
        for (auto k : swaps) nextLane (k);
        if (idx.isEmpty()) return;
    }
    if (idx.isEmpty()) { say ("Footswitch " + juce::String::charToString ((juce::juce_wchar) ('A' + f)) + " : no effect assigned (right-click its box on the screen)"); return; }
    host.beginUndo();
    for (auto i : idx) setOn (i, ! anyOn);
    host.endUndo ("footswitch " + juce::String::charToString ((juce::juce_wchar) ('A' + f)));
    refreshNow();
}

juce::String OctopusEngine::fsTitle (int f) const
{
    if (md == presetMode) return label (viewBank * kSlots + f);
    if (stompGuids[f].isEmpty()) return "STOMP " + juce::String::charToString ((juce::juce_wchar) ('A' + f));
    const int k = fsKind (f);
    return juce::String (FxCat::label (k)).toUpperCase();
}

juce::String OctopusEngine::fsText (int f) const
{
    if (md == presetMode) return displayName (viewBank * kSlots + f);
    juce::StringArray names;
    for (auto& g : stompGuids[f])
    {
        const int b = blockOf (g);
        if (b < 0) continue;
        if (g.startsWith ("ab:"))                    // A <-> B : la voie qui sonne
        {
            const int k = groupAt (blk[b]);
            const int l = k >= 0 ? soloLane (k) : -1;
            const auto& G = grp[(size_t) juce::jmax (0, k)];
            names.add (l >= 0 ? juce::String::charToString ((juce::juce_wchar) ('A' + l)) + " : "
                                  + (G.lanes[(size_t) l].isEmpty() ? juce::String ("-") : FxCat::shortName (fx.getReference (G.lanes[(size_t) l][0]).name))
                              : "A / B : " + blockName (blk[b]));
        }
        else names.add (blockName (blk[b]));
    }
    return names.isEmpty() ? juce::String ("-") : names.joinIntoString (" + ");
}

bool OctopusEngine::fsLit (int f) const
{
    if (md == presetMode) return cur == viewBank * kSlots + f;
    for (auto& g : stompGuids[f])
    {
        const int b = blockOf (g);
        if (b >= 0 && g.startsWith ("ab:")) { const int k = groupAt (blk[b]); if (k >= 0 && soloLane (k) > 0) return true; continue; }   // allumé sur B (ou C)
        if (b >= 0 && fx.getReference (blk[b]).enabled) return true;
    }
    return false;
}

int OctopusEngine::fsKind (int f) const
{
    for (auto& g : stompGuids[f])
    {
        const int b = blockOf (g);
        if (b >= 0) return blockKind (blk[b]);
    }
    return -1;
}

void OctopusEngine::toggleAssign (int f, const juce::String& guid)
{
    if (! juce::isPositiveAndBelow (f, kKeys) || guid.isEmpty()) return;
    if (stompGuids[f].contains (guid)) stompGuids[f].removeString (guid);
    else
    {
        stompGuids[f].add (guid);
    }
    stompsChanged();
}

// blocs commandés par un footswitch en mode STOMP : positions gardées avec le preset (A <-> B d'un groupe : + 10000)
juce::Array<int> OctopusEngine::stompPositions (int f) const
{
    juce::Array<int> r;
    for (auto& g : stompGuids[f]) { const int b = blockOf (g); if (b >= 0) r.add (g.startsWith ("ab:") ? b + 10000 : b); }
    return r;
}

// v1.18.145 : attribution d'un footswitch STOMP gardée tout de suite dans le preset en cours (tant que la piste a bien sa
// chaîne). Avant, elle était perdue au premier changement de preset si on ne pensait pas à SAVE, sans rien pour le dire.
void OctopusEngine::stompsChanged()
{
    bool diff = false;
    if (trustCurrent())
    {
        auto& p = presets[(size_t) cur];
        for (int f = 0; f < kKeys; ++f)
            if (const auto now = stompPositions (f); now != p.stomp[f]) { p.stomp[f] = now; diff = true; }
    }
    if (diff) presetsChanged(); else changed();
}

void OctopusEngine::clearAssign (int f)
{
    if (juce::isPositiveAndBelow (f, kKeys)) { stompGuids[f].clear(); stompsChanged(); }
}

// ------------------------------------------------------------------ banks / presets
void OctopusEngine::setBank (int b)
{
    b = (b % kBanks + kBanks) % kBanks;
    if (b == viewBank) return;
    viewBank = b;
    say ("BANK " + juce::String (b + 1));
    changed();
}

void OctopusEngine::bankStep (int d) { setBank (viewBank + d); }

bool OctopusEngine::save (int idx)
{
    idx = juce::jlimit (0, kPresets - 1, idx);
    juce::StringArray entries; int selfPos = 0; juce::String err;
    refreshNow();
    if (! host.capture (entries, selfPos, err)) { say ("Save failed : " + err, 4000.0); return false; }
    auto& p = presets[(size_t) idx];
    p.entries.clear();
    for (auto& e : entries) p.entries.add (ChainChunk::forPreset (e));
    p.selfPos = selfPos;
    p.states.clear();
    for (int i = 0; i < p.entries.size(); ++i) p.states.add (readState (i < selfPos ? i : i + 1));   // v1.18.108
    p.params.clear();
    for (int i = 0; i < p.entries.size(); ++i) p.params.add (readParams (i < selfPos ? i : i + 1, p.states[i]));   // v1.18.114
    refreshed.insert (idx);
    p.onStates.clear();
    for (auto i : blk) p.onStates.add (fx.getReference (i).enabled ? "1" : "0");
    if (p.onStates.size() != p.entries.size()) p.onStates.clear();
    for (int f = 0; f < kKeys; ++f) p.stomp[f] = stompPositions (f);
    p.saved = true;
    if (p.semi >= 0 && semiNow) p.semi = semiNow();                     // preset lié à Semitones : garde la transposition du moment
    if (p.name.isEmpty()) p.name = "Preset " + label (idx);
    cur = idx;
    viewBank = idx / kSlots;
    swSeen.clear();                     // v1.18.109 : états posés par le preset, pas par un clic dans une pédale
    sigLoaded = signature();
    say ("Saved " + label (idx) + "  " + p.name);
    presetsChanged();
    // v1.18.118 : presets pré-chargés. Enregistré à sa place : sa piste est à jour. Enregistré ailleurs : ce preset
    // reçoit sa propre piste (et devient celui qu'on entend), la piste qu'on modifiait revient à son preset.
    if (preload && preloadInit)
    {
        const int act = host.slotActive();
        if (idx / kSlots == slotBank && idx % kSlots == act) slotSig[act] = presetSig (idx);
        else
        {
            if (act >= 0) slotSig[act].clear();
            loadPreloaded (idx);
        }
    }
    return true;
}

static bool onlySwitchDiffers (const juce::String& a, const juce::String& b);

// v1.18.114 : effet de la piste == effet enregistré ? Pour un JS, REAPER donne son nom de description (« JS: Nine Hands
// Split ») alors que le preset garde le chemin du fichier (« NINE HANDS/Routing/nh_split.jsfx ») : les deux ne se
// ressemblaient jamais, et toute chaîne avec des voies parallèles était relue en entier à chaque changement de preset
// (pas de passage rapide, pas de mémorisation des réglages des plugins).
static bool fxMatches (const FxInfo& f, const juce::String& entry)
{
    const auto dn = ChainChunk::displayName (entry);
    if (FxCat::sameFxName (f.original, dn)) return true;                     // v1.18.128 : ancien / nouveau nom de fabricant
    FxInfo look; look.original = look.name = dn;
    const int role = Routing::roleOf (look);
    if (role != Routing::none) return Routing::roleOf (f) == role;
    if (! ChainChunk::typeLine (entry).startsWith ("<JS") || ! f.original.startsWithIgnoreCase ("JS")) return false;
    const auto stem = dn.fromLastOccurrenceOf ("/", false, false).upToLastOccurrenceOf (".", false, false);
    return stem.isNotEmpty() && (f.original.containsIgnoreCase (stem) || f.name.containsIgnoreCase (stem));
}

// Rappel d'un preset sans recréer ce qui n'a pas changé :
//   - même suite d'effets (mêmes plugins, même ordre) : seuls les blocs dont les réglages diffèrent sont rechargés,
//     les autres reçoivent juste leur état ON / OFF -> passage quasi instantané entre presets d'une même chaîne ;
//   - sinon la chaîne est entièrement remplacée (Octopus reste en place).
bool OctopusEngine::load (int idx)
{
    idx = juce::jlimit (0, kPresets - 1, idx);
    const auto& p = presets[(size_t) idx];
    if (! ready) { say (status); return false; }
    if (preload && preloadInit) return loadPreloaded (idx);                  // v1.18.118 : preset déjà chargé sur sa piste
                                                                             // (v1.18.121 : pas avant sa mise en place)
    // v1.18.100 : pas de point d'annulation pour un rappel de preset. Pour l'annulation, REAPER photographiait l'état de
    // tous les plugins (et de tout le projet quand des effets sont rechargés) : c'était la plus grosse part du temps.
    struct UndoMute { ChainHost& h; UndoMute (ChainHost& x) : h (x) { h.muteUndo (true); } ~UndoMute() { h.muteUndo (false); } } undoMute (host);
    struct Loading { bool& b; Loading (bool& x) : b (x) { b = true; } ~Loading() { b = false; } } loadingFlag (inLoad);   // v1.18.109
    struct QuietEnd { OctopusEngine& e; ~QuietEnd() { e.endQuiet(); } } quietEnd { *this };                            // v1.18.113
    if (! p.saved)
    {
        // preset vide : écran vide comme au démarrage (tous les effets retirés, sauf Octopus), prêt à être construit puis enregistré
        host.beginUndo();
        for (int i = host.count(); --i >= 0;)
            if (! host.info (i).isSelf) host.remove (i);
        host.endUndo ("empty preset " + label (idx));
        refreshNow();
        for (auto& g : stompGuids) g.clear();
        cur = idx;
        viewBank = idx / kSlots;
        sigLoaded = signature();
        sigPending = true;
        say (label (idx) + "  empty preset : add effects, then SAVE");
        changed();
        return true;
    }

    // v1.18.117 : fichiers des JS de routage vérifiés une fois par session (avant : relus sur le disque à chaque preset)
    for (auto& e : p.entries) if (typeOf (e).contains ("nh_split")) { if (! routingChecked) routingChecked = installRouting(); host.ensureChannels (Routing::kChannels); break; }
    juce::String err;
    loadRetuned.clear();
    for (auto& x : prof) x = 0.0;
    const double loadStart = juce::Time::getMillisecondCounterHiRes();
    const int target = juce::jlimit (0, p.entries.size(), p.selfPos);
    auto chainIdx = [target] (int i) { return i < target ? i : i + 1; };
    juce::Array<int> reload;
    juce::Array<EntryInsert> ins;
    // v1.18.101 : même chaîne que le preset en cours -> aucune lecture de la piste (elle demande leur état à tous les
    // plugins, Ampire et ses captures compris) : on compare les deux presets enregistrés, on allume / coupe, et on ne
    // recharge que les blocs dont les réglages enregistrés diffèrent
    const bool fast = fastSwitch (idx, reload);
    if (! fast)
    {
    juce::StringArray now; int nowSelf = 0;
    // v1.18.108 : la piste a encore la chaîne du preset en cours -> pas de relecture (c'était souvent la moitié du temps)
    refreshNow();
    const bool trusted = cur != idx && trustCurrent();
    if (trusted) { now = presets[(size_t) cur].entries; nowSelf = juce::jlimit (0, now.size(), presets[(size_t) cur].selfPos); }
    else { Prof pf (prof[pfCapture]); if (! host.capture (now, nowSelf, err)) { say ("Load failed : " + err, 4000.0); return false; } }
    auto onOf = [this] (const Preset& q, int i) { return q.onStates.size() == q.entries.size() ? q.onStates[i] == "1" : ! bypOf (q.entries[i]); };

    bool sameShape = now.size() == p.entries.size() && nowSelf == target;
    for (int i = 0; sameShape && i < now.size(); ++i)
        sameShape = typeOf (now[i]) == typeOf (p.entries[i]);

    if (sameShape && crossBetter (now, nowSelf, trusted ? &presets[(size_t) cur] : nullptr, p)) sameShape = false;   // v1.18.116
    host.beginUndo();
    if (sameShape)
    {
        // blocs au bypass de la pédale : on règle d'abord leur interrupteur sur l'état du preset, puis on compare
        // les réglages (l'interrupteur fait partie de l'état du plugin) : s'ils sont égaux, pas de rechargement,
        // et les queues de delay / reverb continuent
        bool anyPedal = false;
        for (int i = 0; i < now.size(); ++i)
        {
            const int ci = chainIdx (i);
            if (! usesPedalBypass (ci)) continue;
            const bool on = p.onStates.size() == p.entries.size() ? p.onStates[i] == "1" : ! bypOf (p.entries[i]);
            if (setOf (now[i]) == setOf (p.entries[i])) continue;   // déjà identique : rien à relire
            setOn (ci, on);
            anyPedal = true;
        }
        if (anyPedal) { int s2 = 0; juce::StringArray again; if (host.capture (again, s2, err) && again.size() == now.size()) now = again; }
        for (int i = 0; i < now.size(); ++i)
        {
            if (setOf (now[i]) != setOf (p.entries[i]))
            {
                // v1.18.107 : Split / Path / Merge : curseurs réglés directement (pas de rechargement de la piste)
                const auto vp = ChainChunk::jsSliders (p.entries[i]);
                bool done = roleAt (chainIdx (i)) != Routing::none && ChainChunk::sameJsExceptSliders (now[i], p.entries[i]);
                for (int k = 0; done && k < vp.size(); ++k)
                    if (vp[k] != "-") done = host.setParamReal (chainIdx (i), k, vp[k].getDoubleValue());
                // v1.18.108 : même plugin, autres réglages : état du preset appliqué sans rechargement
                if (! done && roleAt (chainIdx (i)) == Routing::none && retune (chainIdx (i), p, i)) done = true;
                if (! done) { reload.add (i); continue; }
            }
            const bool on = ! bypOf (p.entries[i]), off = offOf (p.entries[i]);
            if (bypOf (now[i]) == on) host.setEnabled (chainIdx (i), on);
            if (offOf (now[i]) != off) host.setOffline (chainIdx (i), off);
        }
        for (int k = reload.size(); --k >= 0;)                   // retirés (rechargés plus bas)
            removeFx (chainIdx (reload[k]));
    }
    else
    {
        // v1.18.98 : chaîne d'une autre forme. Avant, tout était retiré puis rechargé (chaque plugin réinstancié :
        // captures NAM, IR... c'était lent). Maintenant les effets déjà chargés dont les réglages sont identiques à ceux
        // du preset sont gardés tels quels et seulement déplacés ; seuls les autres sont retirés / rechargés.
        const int nowN = now.size(), presN = p.entries.size();
        auto nowChain = [nowSelf] (int j) { return j < nowSelf ? j : j + 1; };
        std::vector<int> keepOf ((size_t) presN, -1), keptBy ((size_t) nowN, -1);
        auto pair = [&] (int i, int j) { keepOf[(size_t) i] = j; keptBy[(size_t) j] = i; };
        for (int i = 0; i < presN; ++i)
            for (int j = 0; j < nowN; ++j)
                if (keptBy[(size_t) j] < 0 && typeOf (now[j]) == typeOf (p.entries[i])
                    && setOf (now[j]) == setOf (p.entries[i])) { pair (i, j); break; }
        // blocs au bypass de la pédale : l'interrupteur fait partie de l'état ; on le règle sur celui du preset, puis on compare
        if (trusted)                                             // sans relire la piste : même réglage à l'interrupteur près
        {
            const auto& a = presets[(size_t) cur];
            for (int i = 0; i < presN; ++i)
                for (int j = 0; keepOf[(size_t) i] < 0 && ! hasState (p, i) && j < nowN; ++j)    // avec l'état connu : réglage exact plus bas
                    if (keptBy[(size_t) j] < 0 && typeOf (now[j]) == typeOf (p.entries[i])
                        && onOf (a, j) != onOf (p, i)
                        && roleAt (nowChain (j)) == Routing::none && usesPedalBypass (nowChain (j))
                        && onlySwitchDiffers (setOf (now[j]), setOf (p.entries[i]))) pair (i, j);
        }
        else
        {
            std::vector<std::pair<int, int>> cand;
            for (int i = 0; i < presN; ++i)
            {
                if (keepOf[(size_t) i] >= 0) continue;
                for (int j = 0; j < nowN; ++j)
                {
                    if (keptBy[(size_t) j] >= 0 || typeOf (now[j]) != typeOf (p.entries[i])) continue;
                    bool taken = false; for (auto& c : cand) taken |= c.second == j;
                    if (taken || ! usesPedalBypass (nowChain (j))) continue;
                    const bool on = p.onStates.size() == presN ? p.onStates[i] == "1" : ! bypOf (p.entries[i]);
                    setOn (nowChain (j), on);
                    cand.push_back ({ i, j });
                    break;
                }
            }
            if (! cand.empty())
            {
                int s2 = 0; juce::StringArray again;
                if (host.capture (again, s2, err) && again.size() == nowN)
                {
                    now = again;
                    for (auto& [i, j] : cand)
                        if (setOf (now[j]) == setOf (p.entries[i])) pair (i, j);
                }
            }
        }
        // v1.18.108 : même plugin autrement réglé -> gardé et réglé (état du preset) ; Split / Path / Merge -> curseurs
        std::vector<char> retune ((size_t) presN, 0);           // 1 = état du plugin, 2 = curseurs JS
        // v1.18.116 : d'abord l'exemplaire qui a déjà la bonne capture / IR (seuls ses potards changent, il est juste
        // déplacé, par ex. d'une voie à l'autre), ensuite n'importe quel exemplaire du même plugin (réglage complet)
        auto nowCore = [&] (int j) -> juce::String
        {
            const int c = nowChain (j);
            if (juce::isPositiveAndBelow (c, fx.size())) { auto it = knownCore.find (fx.getReference (c).guid); if (it != knownCore.end()) return it->second; }
            int m = 0;
            return trusted && hasState (presets[(size_t) cur], j) ? coreOf (presets[(size_t) cur].states[j], m) : juce::String();
        };
        for (int pass = 0; pass < 2; ++pass)
            for (int i = 0; i < presN; ++i)
            {
                if (keepOf[(size_t) i] >= 0) continue;
                FxInfo look; look.original = look.name = ChainChunk::displayName (p.entries[i]);
                const bool routing = Routing::roleOf (look) != Routing::none;
                if (! routing && ! hasState (p, i)) continue;
                int m = 0;
                const auto want = routing || pass > 0 ? juce::String() : coreOf (p.states[i], m);
                if (pass == 0 && ! routing && want.isEmpty()) continue;
                for (int j = 0; j < nowN; ++j)
                {
                    if (keptBy[(size_t) j] >= 0 || typeOf (now[j]) != typeOf (p.entries[i])) continue;
                    if (routing && ! ChainChunk::sameJsExceptSliders (now[j], p.entries[i])) continue;
                    if (pass == 0 && ! routing && nowCore (j) != want) continue;
                    pair (i, j); retune[(size_t) i] = routing ? 2 : 1;
                    break;
                }
            }
        // retire ce qui ne sert plus (de la fin vers le début : les indices du début ne bougent pas)
        std::vector<int> order;                                  // contenu de la chaîne : -1 = Octopus, sinon effet du preset
        for (int c = nowN; c >= 0; --c)
        {
            if (c == nowSelf) continue;
            const int j = c < nowSelf ? c : c - 1;
            if (keptBy[(size_t) j] < 0) removeFx (nowChain (j));
        }
        for (int c = 0; c <= nowN; ++c)
        {
            if (c == nowSelf) { order.push_back (-1); continue; }
            const int j = c < nowSelf ? c : c - 1;
            if (keptBy[(size_t) j] >= 0) order.push_back (keptBy[(size_t) j]);
        }
        // ordre voulu (sans les effets à recharger) ; Octopus n'est jamais déplacé : ce sont les autres qui passent autour
        std::vector<int> want;
        for (int i = 0; i <= presN; ++i)
        {
            if (i == target) want.push_back (-1);
            if (i < presN && keepOf[(size_t) i] >= 0) want.push_back (i);
        }
        auto posOf = [&order] (int v) { for (int k = 0; k < (int) order.size(); ++k) if (order[(size_t) k] == v) return k; return -1; };
        for (int k = 0; k < (int) want.size() && k < (int) order.size(); ++k)
        {
            int guard = 0;
            while (order[(size_t) k] != want[(size_t) k] && guard++ < 256)
            {
                if (want[(size_t) k] != -1)
                {
                    const int from = posOf (want[(size_t) k]);
                    { Prof pf (prof[pfMove]); host.move (from, k); }
                    const int v = order[(size_t) from]; order.erase (order.begin() + from); order.insert (order.begin() + k, v);
                }
                else                                             // Octopus doit être ici : l'effet en trop passe juste après lui
                {
                    const int s = posOf (-1);
                    { Prof pf (prof[pfMove]); host.move (k, s); }
                    const int v = order[(size_t) k]; order.erase (order.begin() + k); order.insert (order.begin() + s, v);
                }
            }
        }
        // effets gardés : réglages (v1.18.108), interrupteur et mode hors ligne du preset
        refreshNow();                                            // indices de la chaîne après les déplacements
        for (int k = (int) order.size(); --k >= 0;)              // de la fin : un effet retiré ne décale pas ceux à traiter
        {
            const int i = order[(size_t) k]; if (i < 0) continue;
            const int j = keepOf[(size_t) i];
            if (retune[(size_t) i] == 1 && ! this->retune (k, p, i)) { host.remove (k); keepOf[(size_t) i] = -1; continue; }   // rechargé plus bas
            if (retune[(size_t) i] == 2)
            {
                const auto vp = ChainChunk::jsSliders (p.entries[i]);
                for (int s = 0; s < vp.size(); ++s)
                    if (vp[s] != "-" && ! host.setParamReal (k, s, vp[s].getDoubleValue())) host.setParam (k, s, vp[s].getDoubleValue() >= 0.5 ? 1.0 : 0.0);
            }
            const bool on = ! bypOf (p.entries[i]), off = offOf (p.entries[i]);
            if (juce::isPositiveAndBelow (k, fx.size()) && roleAt (k) == Routing::none && usesPedalBypass (k)) setOn (k, onOf (p, i));
            else if (trusted || retune[(size_t) i] != 0) { if (! juce::isPositiveAndBelow (k, fx.size()) || fx.getReference (k).enabled != on) host.setEnabled (k, on); }
            else if (bypOf (now[j]) == on) host.setEnabled (k, on);
            if (trusted || retune[(size_t) i] != 0) { if (! juce::isPositiveAndBelow (k, fx.size()) || fx.getReference (k).offline != off) host.setOffline (k, off); }
            else if (offOf (now[j]) != off) host.setOffline (k, off);
        }
        for (int i = 0; i < presN; ++i) if (keepOf[(size_t) i] < 0) reload.add (i);
    }
    }   // ! fast

    // effets à charger, dans l'ordre de la chaîne
    reload.sort();
    for (auto i : reload) ins.add ({ p.entries[i], chainIdx (i) });
    if (! ins.isEmpty()) quiet();                                // v1.18.113
    bool ok = true;
    { Prof pf (prof[pfInsert]); ok = host.insertEntries (ins, err); }
    host.endUndo ("preset " + label (idx));

    refreshNow();
    mapStomps (p);
    { Prof pf (prof[pfOnOff]); finishOnStates (p); }   // v1.18.110 : état ON / OFF exact de chaque bloc, quel que soit le chemin suivi
    cur = idx;
    viewBank = idx / kSlots;
    swSeen.clear();                     // v1.18.109 : états posés par le preset, pas par un clic dans une pédale
    sigLoaded = signature();
    sigPending = true;
    // v1.18.108 : états des plugins pas encore connus pour ce preset -> lus dans 1,5 s (le prochain passage sera direct)
    // v1.18.114 : et les potards ; état relu une fois par session (plugin mis à jour depuis l'enregistrement)
    if (needsFill (idx)) { fillIdx = idx; fillAt = juce::Time::getMillisecondCounterHiRes() + 1500.0; }
    if (p.semi >= 0 && semiApply) semiApply (p.semi);                    // transposition enregistrée avec ce preset
    if (! ok) say (label (idx) + " : " + err, 5000.0);
    else
    {
        // temps du changement sur la ligne d'état, et les blocs rechargés (ce sont eux qui prennent du temps)
        juce::StringArray rl;
        for (auto i : reload) rl.addIfNotAlreadyThere (FxCat::shortName (ChainChunk::displayName (p.entries[i])));
        const int ms = (int) std::lround (juce::Time::getMillisecondCounterHiRes() - loadStart);
        juce::StringArray rt;
        for (auto& n : loadRetuned) rt.addIfNotAlreadyThere (FxCat::shortName (n));
        // v1.18.115 : détail des étapes de plus de 2 ms
        static const char* pfName[] = { "read", "knobs", "state", "remove", "load", "move", "scan", "on/off", "fade", "track" };
        juce::StringArray dt;
        double sum = 0.0;
        for (int k = 0; k < pfCount; ++k) { if (k != pfRefresh && k != pfFade) sum += prof[k]; if (prof[k] >= 2.0) dt.add (juce::String (pfName[k]) + " " + juce::String ((int) std::lround (prof[k]))); }
        if (ms - sum - prof[pfRefresh] >= 2.0) dt.add ("octo " + juce::String ((int) std::lround (ms - sum - prof[pfRefresh])));
        say (label (idx) + "  " + juce::String (ms) + " ms"                    // v1.18.117 : l'essentiel d'abord (la ligne est coupée)
             + (rl.isEmpty() ? juce::String() : "  reloaded : " + rl.joinIntoString (", "))
             + (rt.isEmpty() ? juce::String() : "  state : " + rt.joinIntoString (", "))
             + (dt.isEmpty() ? juce::String() : "  [" + dt.joinIntoString (" · ") + "]"), 8000.0);
    }
    changed();
    return ok;
}

// v1.18.101 : seuls deux réglages enregistrés diffèrent par l'interrupteur d'une pédale (quelques caractères base64,
// même longueur) : c'est le même réglage, allumé ou coupé
static bool onlySwitchDiffers (const juce::String& a, const juce::String& b)
{
    if (a.length() != b.length()) return false;
    int diff = 0;
    auto pa = a.getCharPointer(), pb = b.getCharPointer();
    while (! pa.isEmpty()) { if (*pa != *pb && ++diff > 24) return false; ++pa; ++pb; }
    return true;
}

bool OctopusEngine::fastSwitch (int idx, juce::Array<int>& reload)
{
    if (cur < 0 || cur == idx) return false;
    const auto& a = presets[(size_t) cur];
    const auto& p = presets[(size_t) idx];
    const int n = p.entries.size();
    if (! a.saved || ! p.saved || a.entries.size() != n || a.selfPos != p.selfPos) return false;
    for (int i = 0; i < n; ++i)
        if (typeOf (a.entries[i]) != typeOf (p.entries[i])) return false;
    refreshNow();
    const int target = juce::jlimit (0, n, p.selfPos);
    auto ci = [target] (int i) { return i < target ? i : i + 1; };
    if (fx.size() != n + 1 || ! fx.getReference (target).isSelf) return false;
    for (int i = 0; i < n; ++i)                                  // la piste a toujours la chaîne du preset en cours
        if (! fxMatches (fx.getReference (ci (i)), a.entries[i])) return false;
    if (crossBetter (a.entries, a.selfPos, &a, p)) return false;   // v1.18.116 : captures à échanger -> chemin général
    auto onOf = [this] (const Preset& q, int i) { return q.onStates.size() == q.entries.size() ? q.onStates[i] == "1" : ! bypOf (q.entries[i]); };
    juce::Array<int> keep, sliders;
    for (int i = 0; i < n; ++i)
    {
        const auto sa = setOf (a.entries[i]), sp = setOf (p.entries[i]);
        if (sa == sp) keep.add (i);
        // (v1.18.143 : potards du preset connus -> réglage exact plus bas ; un potard un peu différent passait inaperçu)
        else if (roleAt (ci (i)) == Routing::none && usesPedalBypass (ci (i)) && onOf (a, i) != onOf (p, i)
                 && ! (hasState (p, i) && juce::isPositiveAndBelow (i, p.params.size()) && p.params[i].isNotEmpty())
                 && onlySwitchDiffers (sa, sp)) keep.add (i);
        // v1.18.107 : Split / Path / Merge (JS d'Octopus) qui ne diffèrent que par leurs curseurs (mute, niveau, pan...) :
        // on règle les curseurs au lieu de recharger l'effet. Recharger un seul effet fait relire toute la piste à REAPER
        // (Ampire et ses captures compris) : c'était ~1 s pour passer d'une voie à l'autre.
        else if (roleAt (ci (i)) != Routing::none && ChainChunk::sameJsExceptSliders (sa, sp)) { keep.add (i); sliders.add (i); }
        // v1.18.108 : même plugin, autres réglages : il reçoit l'état du preset sans être rechargé
        else if (roleAt (ci (i)) == Routing::none && hasState (p, i))
        {
            if (retune (ci (i), p, i)) keep.add (i);
            else reload.add (i);
        }
        else reload.add (i);
    }
    reload.sort();
    for (auto i : sliders)
    {
        const auto vp = ChainChunk::jsSliders (p.entries[i]);        // toutes les valeurs : la piste a pu être réglée depuis
        for (int k = 0; k < vp.size(); ++k)
            if (vp[k] != "-" && ! host.setParamReal (ci (i), k, vp[k].getDoubleValue()))
                host.setParam (ci (i), k, vp[k].getDoubleValue() >= 0.5 ? 1.0 : 0.0);   // sans l'API réelle : interrupteurs seulement
    }
    for (auto i : keep)
    {
        const int c = ci (i);
        const bool off = offOf (p.entries[i]);
        if (roleAt (c) == Routing::none && usesPedalBypass (c)) setOn (c, onOf (p, i));      // interrupteur de la pédale (rapide)
        else
        {
            const bool on = ! bypOf (p.entries[i]);                              // bypass de REAPER
            if (fx.getReference (c).enabled != on) host.setEnabled (c, on);
        }
        if (fx.getReference (c).offline != off) host.setOffline (c, off);
    }
    for (int k = reload.size(); --k >= 0;)                       // retirés (rechargés ensuite)
    {
        const int r = reload[k];
        removeFx (ci (r));
    }
    return true;
}

void OctopusEngine::rename (int idx, const juce::String& n)
{
    auto& p = presets[(size_t) juce::jlimit (0, kPresets - 1, idx)];
    p.name = n.trim().substring (0, 40);
    presetsChanged();
}

void OctopusEngine::clear (int idx)
{
    idx = juce::jlimit (0, kPresets - 1, idx);
    presets[(size_t) idx] = Preset();
    if (cur == idx) { cur = -1; sigLoaded = {}; }
    say ("Cleared " + label (idx));
    presetsChanged();                    // v1.18.145 : effacé aussi dans la bibliothèque commune (il revenait à la session suivante)
}

void OctopusEngine::paste (int idx)
{
    if (! hasClip) return;
    idx = juce::jlimit (0, kPresets - 1, idx);
    presets[(size_t) idx] = clip;
    say ("Pasted into " + label (idx));
    presetsChanged();
}

void OctopusEngine::swapPresets (int a, int b)
{
    a = juce::jlimit (0, kPresets - 1, a); b = juce::jlimit (0, kPresets - 1, b);
    if (a == b) return;
    std::swap (presets[(size_t) a], presets[(size_t) b]);
    if (cur == a) cur = b; else if (cur == b) cur = a;
    presetsChanged();
}

// ------------------------------------------------------------------ MIDI
void OctopusEngine::resetMidi()
{
    cc.fill (-1);
    ccCh.fill (0);
    latch.fill (false);
    learnTarget = -1;
    programChange = true;
    changed();
}

void OctopusEngine::trigger (int t)
{
    if (t >= fsA && t <= fsD) pressFs (t - fsA);
    else if (t == fsE) triggerCombo (0);
    else if (t == fsF) triggerCombo (2);
    else if (t == tunerToggle) toggleTuner();
    else if (t == bankDown) bankStep (-1);
    else if (t == bankUp) bankStep (1);
    else if (t == modeToggle) setMode (md == presetMode ? stompMode : presetMode);
}

// momentané : chaque appui envoie ON puis OFF -> action au passage à ON ;
// à accrochage : chaque appui inverse l'état -> action à chaque changement
void OctopusEngine::input (int t, bool on, std::array<bool, numTargets>& prev, bool first)
{
    const bool was = prev[(size_t) t];
    prev[(size_t) t] = on;
    if (first) return;
    if (latch[(size_t) t] ? (on != was) : (on && ! was)) trigger (t);
}

void OctopusEngine::midiCc (int channel, int number, int value)
{
    // v1.18.111 : un CC ne repond que sur le canal ou il a ete appris (0 = tous les canaux : projets d'avant)
    if (juce::isPositiveAndBelow (number, 120)) { seenCc.insert (number); lastCc = number; }
    auto same = [&] (int t) { return cc[(size_t) t] == number && (ccCh[(size_t) t] == 0 || ccCh[(size_t) t] == channel); };
    if (learnTarget == fsE || learnTarget == fsF)          // E / F n'ont pas de CC à eux : CC de A+B / C+D (ce CC n'agit pas)
    {
        say (juce::String (learnTarget == fsE ? "E = CC of A + CC of B together" : "F = CC of C + CC of D together") + " : learn A, B, C, D", 5000.0);
        learnTarget = -1;
        return;
    }
    if (learnTarget == tunerToggle)                        // B+C = CC de B + CC de C : ne pas prendre le CC d'un footswitch
        for (int f = fsA; f <= fsD; ++f)
            if (same (f))
            {
                say ("CC " + juce::String (number) + " is footswitch " + juce::String::charToString ((juce::juce_wchar) ('A' + f))
                     + " : B+C already opens the tuner (CC of B + CC of C together)", 5000.0);
                learnTarget = -1;
                return;
            }
    if (learnTarget >= 0)
    {
        for (int t = 0; t < numTargets; ++t) if (same (t)) { cc[(size_t) t] = -1; ccCh[(size_t) t] = 0; }   // un CC (sur un canal) ne commande qu'une chose
        cc[(size_t) learnTarget] = number;
        ccCh[(size_t) learnTarget] = channel;
        say (targetName (learnTarget) + " = CC " + juce::String (number));
        ccPrev[(size_t) learnTarget] = value >= 64;
        learnTarget = -1;
        changed();
        return;
    }
    if (showMidi)                                          // v1.18.131 : ce qui arrive, et qui le garde
    {
        juce::String who;
        for (int t = 0; t < numTargets && who.isEmpty(); ++t) if (same (t)) who = targetName (t);
        const juce::String dot (juce::CharPointer_UTF8 (" \xc2\xb7 "));
        say ("CC " + juce::String (number) + " = " + juce::String (value) + dot + "ch " + juce::String (channel) + dot
             + (who.isNotEmpty() ? who + " (Octopus)" : juce::String ("to the effects")), 4000.0);
    }
    for (int t = 0; t < numTargets; ++t)
        if (same (t)) input (t, value >= 64, ccPrev, false);
}

void OctopusEngine::midiProgram (int channel, int program)
{
    if (showMidi)
    {
        const juce::String dot (juce::CharPointer_UTF8 (" \xc2\xb7 "));
        const bool used = programChange && juce::isPositiveAndBelow (program, kBanks * 4);
        say ("PC " + juce::String (program + 1) + dot + "ch " + juce::String (channel) + dot
             + (used ? "preset " + label ((program / 4) * kSlots + program % 4) : juce::String ("to the effects")), 4000.0);
    }
    if (! programChange || ! juce::isPositiveAndBelow (program, kBanks * 4)) return;
    load ((program / 4) * kSlots + program % 4);             // PC 1-64 = 1A-1D ... 16A-16D, comme un pédalier de 4 commutateurs
}

void OctopusEngine::paramInput (int t, float v)
{
    if (! juce::isPositiveAndBelow (t, (int) numTargets)) return;
    const bool first = paramLast[(size_t) t] < 0.0f;
    if (! first && std::abs (v - paramLast[(size_t) t]) < 1.0e-4f) return;
    paramLast[(size_t) t] = v;
    input (t, v >= 0.5f, paramPrev, first);
}

// ------------------------------------------------------------------ état
juce::ValueTree OctopusEngine::presetToTree (const Preset& p, int idx, bool withStates)
{
    juce::ValueTree t ("PRESET");
    t.setProperty ("idx", idx, nullptr);
    t.setProperty ("name", p.name, nullptr);
    t.setProperty ("self", p.selfPos, nullptr);
    if (! p.saved) t.setProperty ("empty", true, nullptr);
    if (! p.onStates.isEmpty()) t.setProperty ("on", p.onStates.joinIntoString (""), nullptr);          // emplacement vide qui a seulement une couleur
    if (p.colour != 0) t.setProperty ("colour", juce::String::toHexString ((int) p.colour), nullptr);
    if (p.semi >= 0) t.setProperty ("semi", p.semi, nullptr);
    for (int f = 0; f < kKeys; ++f)
    {
        juce::StringArray s;
        for (auto b : p.stomp[f]) s.add (juce::String (b));
        t.setProperty ("stomp" + juce::String (f), s.joinIntoString (","), nullptr);
    }
    for (int i = 0; i < p.entries.size(); ++i)
    {
        juce::ValueTree fxT ("FX");
        fxT.setProperty ("chunk", p.entries[i], nullptr);
        if (withStates && hasState (p, i)) fxT.setProperty ("state", p.states[i], nullptr);
        if (withStates && juce::isPositiveAndBelow (i, p.params.size()) && p.params[i].isNotEmpty()) fxT.setProperty ("params", p.params[i], nullptr);
        t.appendChild (fxT, nullptr);
    }
    return t;
}

OctopusEngine::Preset OctopusEngine::presetFromTree (const juce::ValueTree& t)
{
    Preset p;
    p.saved = ! (bool) t["empty"];
    for (auto c : t["on"].toString()) p.onStates.add (juce::String::charToString (c));
    p.name = t["name"].toString();
    p.selfPos = (int) t["self"];
    if (t.hasProperty ("colour")) p.colour = (juce::uint32) t["colour"].toString().getHexValue64();
    p.semi = t.hasProperty ("semi") ? juce::jmax (-1, (int) t["semi"]) : -1;
    for (int f = 0; f < kKeys; ++f)
    {
        auto s = juce::StringArray::fromTokens (t["stomp" + juce::String (f)].toString(), ",", "");
        for (auto& x : s) if (x.isNotEmpty()) p.stomp[f].add (x.getIntValue());
    }
    for (auto c : t)
        if (c.hasType ("FX")) { p.entries.add (c["chunk"].toString()); p.states.add (c["state"].toString()); p.params.add (c["params"].toString()); }
    return p;
}

int OctopusEngine::presetIndexFromTree (const juce::ValueTree& c, int version)
{
    const int i = (int) c["idx"];
    return version >= 2 ? i : (i / 4) * kSlots + i % 4;      // ancien format : 4 presets par bank (1A-1D) -> mêmes lettres
}

void OctopusEngine::readFsColours (const juce::ValueTree& t)
{
    for (int f = 0; f < kFs; ++f)
    {
        const auto hex = t["fsColour" + juce::String (f)].toString();
        if (hex.isNotEmpty()) fsCol[(size_t) f] = (juce::uint32) hex.getHexValue64();
    }
}

void OctopusEngine::setFsColour (int fs, juce::uint32 c)
{
    fs = juce::jlimit (0, kFs - 1, fs);
    fsCol[(size_t) fs] = c;
    if (fs < kSlots)                                          // la couleur de la lettre vaut pour ce preset dans toutes les banks
        for (int i = fs; i < kPresets; i += kSlots) presets[(size_t) i].colour = 0;
    presetsChanged();
}

juce::ValueTree OctopusEngine::banksTree (bool withStates) const
{
    juce::ValueTree t ("OCTOPUS_BANKS");
    t.setProperty ("version", 2, nullptr);                    // 2 : 6 presets par bank (A-F)
    for (int i = 0; i < kPresets; ++i)
        if (presets[(size_t) i].saved || presets[(size_t) i].colour != 0) t.appendChild (presetToTree (presets[(size_t) i], i, withStates), nullptr);
    // v1.18.104 : couleurs A-F communes à tous les presets et toutes les banks (bibliothèque partagée, export)
    for (int f = 0; f < kFs; ++f) t.setProperty ("fsColour" + juce::String (f), juce::String::toHexString ((int) fsCol[(size_t) f]), nullptr);
    return t;
}

bool OctopusEngine::importBanks (const juce::ValueTree& t)
{
    if (! isBanksTree (t)) return false;
    for (auto& p : presets) p = Preset();
    const int ver = (int) t.getProperty ("version", 1);
    for (auto c : t)
        if (c.hasType ("PRESET"))
        {
            const int i = presetIndexFromTree (c, ver);
            if (juce::isPositiveAndBelow (i, kPresets)) presets[(size_t) i] = presetFromTree (c);
        }
    readFsColours (t);
    cur = -1; sigLoaded = {};
    say ("Banks imported");
    presetsChanged();
    return true;
}

// v1.18.102 : presets et banks communs à tous les Octopus (fichier de l'utilisateur) : le preset en cours est gardé
void OctopusEngine::replacePresets (const juce::ValueTree& t)
{
    if (! t.hasType ("OCTOPUS_BANKS")) return;
    for (auto& p : presets) p = Preset();
    refreshed.clear();                                   // v1.18.114 : états à relire une fois
    const int ver = (int) t.getProperty ("version", 1);
    for (auto c : t)
        if (c.hasType ("PRESET"))
        {
            const int i = presetIndexFromTree (c, ver);
            if (juce::isPositiveAndBelow (i, kPresets)) presets[(size_t) i] = presetFromTree (c);
        }
    readFsColours (t);
    changed();
}

juce::ValueTree OctopusEngine::toTree() const
{
    // v1.18.112 : l'état des plugins (cache pour changer de preset sans recharger) reste dans la bibliothèque partagée ;
    // le projet n'en garde pas de copie (état d'Octopus deux fois plus léger : REAPER le relit avec la piste)
    auto t = banksTree (false);
    juce::ValueTree root ("OCTOPUS");
    root.setProperty ("version", 2, nullptr);
    root.setProperty ("mode", (int) md, nullptr);
    root.setProperty ("bank", viewBank, nullptr);
    // v1.18.122 : le choix STUDIO est toujours écrit ; sans lui (état d'une autre version, état par défaut de REAPER...),
    // Octopus démarre en presets pré-chargés
    root.setProperty ("studio", ! preload, nullptr);
    if (preload) { root.setProperty ("preload", true, nullptr); root.setProperty ("slotBank", slotBank, nullptr); }   // v1.18.118
    root.setProperty ("current", cur, nullptr);
    root.setProperty ("sig", sigLoaded, nullptr);
    root.setProperty ("pc", programChange, nullptr);
    juce::StringArray c, l, ch;
    for (int i = 0; i < numTargets; ++i) { c.add (juce::String (cc[(size_t) i])); l.add (latch[(size_t) i] ? "1" : "0"); ch.add (juce::String (ccCh[(size_t) i])); }
    root.setProperty ("cc", c.joinIntoString (","), nullptr);
    root.setProperty ("ccch", ch.joinIntoString (","), nullptr);
    root.setProperty ("latch", l.joinIntoString (","), nullptr);
    for (int f = 0; f < kKeys; ++f) root.setProperty ("stompGuids" + juce::String (f), stompGuids[f].joinIntoString (";"), nullptr);
    root.setProperty ("folded", folded.joinIntoString (";"), nullptr);
    for (int f = 0; f < kFs; ++f) root.setProperty ("fsColour" + juce::String (f), juce::String::toHexString ((int) fsCol[(size_t) f]), nullptr);
    for (int k = 0; k < kCombos; ++k)
    {
        root.setProperty ("combo" + juce::String (k), comboAct[(size_t) k], nullptr);
        root.setProperty ("comboCc" + juce::String (k), comboCcNum[(size_t) k], nullptr);
    }
    for (auto& bp : bypassPrefs)
    {
        juce::ValueTree b ("BYPASS");
        b.setProperty ("plugin", bp.first, nullptr);
        b.setProperty ("mode", bp.second, nullptr);
        root.appendChild (b, nullptr);
    }
    while (t.getNumChildren() > 0) { auto ch = t.getChild (0); t.removeChild (0, nullptr); root.appendChild (ch, nullptr); }
    return root;
}

void OctopusEngine::fromTree (const juce::ValueTree& root)
{
    if (! root.hasType ("OCTOPUS")) return;
    for (auto& p : presets) p = Preset();
    refreshed.clear();
    const int ver = (int) root.getProperty ("version", 1);
    for (auto c : root)
        if (c.hasType ("PRESET"))
        {
            const int i = presetIndexFromTree (c, ver);
            if (juce::isPositiveAndBelow (i, kPresets)) presets[(size_t) i] = presetFromTree (c);
        }
    md = (int) root["mode"] == 1 ? stompMode : presetMode;
    viewBank = juce::jlimit (0, kBanks - 1, (int) root["bank"]);
    preload = root.hasProperty ("studio") ? ! (bool) root["studio"] : true;   // v1.18.122 : pré-chargés sauf STUDIO choisi
    slotBank = preload ? juce::jlimit (-1, kBanks - 1, (int) root.getProperty ("slotBank", -1)) : -1;
    preloadInit = false; preloadWait = 0; preloadTries = 0;
    {
        const int c0 = (int) root.getProperty ("current", -1);
        cur = juce::jlimit (-1, kPresets - 1, c0 < 0 || ver >= 2 ? c0 : (c0 / 4) * kSlots + c0 % 4);
    }
    sigLoaded = root["sig"].toString();
    programChange = (bool) root.getProperty ("pc", true);
    auto c = juce::StringArray::fromTokens (root["cc"].toString(), ",", "");
    auto l = juce::StringArray::fromTokens (root["latch"].toString(), ",", "");
    auto chs = juce::StringArray::fromTokens (root["ccch"].toString(), ",", "");
    for (int i = 0; i < numTargets; ++i)
    {
        cc[(size_t) i] = i < c.size() && c[i].isNotEmpty() ? c[i].getIntValue() : -1;
        ccCh[(size_t) i] = i < chs.size() && chs[i].isNotEmpty() ? juce::jlimit (0, 16, chs[i].getIntValue()) : 0;
        latch[(size_t) i] = i < l.size() && l[i] == "1";
    }
    // v1.7.0 : un CC appris sur E / F a pu être pris à A (ou C) : il lui est rendu, E / F n'ont plus de CC à eux
    for (int t : { (int) fsE, (int) fsF })
    {
        const int owner = t == fsE ? fsA : fsC;
        if (cc[(size_t) t] >= 0 && cc[(size_t) owner] < 0) { cc[(size_t) owner] = cc[(size_t) t]; ccCh[(size_t) owner] = ccCh[(size_t) t]; }
        cc[(size_t) t] = -1; ccCh[(size_t) t] = 0;
    }
    // idem pour l'accordeur appris en faisant B+C : son CC avait été pris à B
    if (cc[(size_t) tunerToggle] >= 0 && cc[(size_t) fsB] < 0) { cc[(size_t) fsB] = cc[(size_t) tunerToggle]; ccCh[(size_t) fsB] = ccCh[(size_t) tunerToggle]; cc[(size_t) tunerToggle] = -1; ccCh[(size_t) tunerToggle] = 0; }
    for (int f = 0; f < kKeys; ++f)
        stompGuids[f] = juce::StringArray::fromTokens (root["stompGuids" + juce::String (f)].toString(), ";", "");
    for (auto& s : stompGuids) s.removeEmptyStrings();
    folded = juce::StringArray::fromTokens (root["folded"].toString(), ";", ""); folded.removeEmptyStrings();
    for (int f = 0; f < kFs; ++f)
    {
        const auto hex = root["fsColour" + juce::String (f)].toString();
        if (f == 0)
        {
            for (int k = 0; k < kCombos; ++k)
            {
                if (root.hasProperty ("combo" + juce::String (k))) comboAct[(size_t) k] = juce::jlimit (0, numComboActions - 1, (int) root["combo" + juce::String (k)]);
                if (k == 1) comboAct[1] = comboNone;          // B+C n'ouvre plus l'accordeur : il se commande par MIDI learn
                if (root.hasProperty ("comboCc" + juce::String (k))) comboCcNum[(size_t) k] = juce::jlimit (0, 127, (int) root["comboCc" + juce::String (k)]);
            }
            bypassPrefs.clear();
            for (auto c : root)
                if (c.hasType ("BYPASS")) bypassPrefs[c["plugin"].toString()] = juce::jlimit (0, 2, (int) c["mode"]);
        }
        fsCol[(size_t) f] = hex.isNotEmpty() ? (juce::uint32) hex.getHexValue64() : kDefaultFsColour;
    }
    ++gen;
}


// ------------------------------------------------------------------ v1.18.108 : changement de preset le plus rapide possible
// Ce qui coûte dans un changement de preset : relire la piste (REAPER demande son état à chaque plugin, captures NAM
// comprises) et charger des plugins. Donc :
//   - la piste n'est pas relue quand elle a encore la chaîne du preset en cours (on compare les presets enregistrés) ;
//   - un plugin déjà chargé est gardé tel quel si ses réglages sont les mêmes ;
//   - un plugin du même type mais réglé autrement reçoit l'état du nouveau preset (vst_chunk), sans être rechargé ;
//   - seuls les plugins absents de la chaîne actuelle sont chargés.
// L'état de chaque plugin est gardé avec le preset (à l'enregistrement, ou lu juste après un rappel, une fois le calme revenu).
bool OctopusEngine::trustCurrent() const
{
    if (cur < 0) return false;
    const auto& a = presets[(size_t) cur];
    const int n = a.entries.size();
    if (! a.saved || fx.size() != n + 1) return false;
    const int self = juce::jlimit (0, n, a.selfPos);
    if (! fx.getReference (self).isSelf) return false;
    for (int i = 0; i < n; ++i)
        if (! fxMatches (fx.getReference (i < self ? i : i + 1), a.entries[i])) return false;
    return true;
}

juce::String OctopusEngine::readState (int chainIndex)
{
    juce::String key, data;
    if (! host.getFxState (chainIndex, key, data) || key == "params" || data.isEmpty()) return {};   // JS : pas d'état exact
    return key + "\n" + data;
}

bool OctopusEngine::applyState (int chainIndex, const Preset& p, int i)
{
    if (! hasState (p, i)) return false;
    quiet();                                                     // v1.18.113
    const auto& s = p.states[i];
    const int nl = s.indexOfChar ('\n');
    bool ok = false;
    { Prof pf (prof[pfState]); ok = host.setFxState (chainIndex, s.substring (0, nl), s.substring (nl + 1)); }
    if (juce::isPositiveAndBelow (chainIndex, fx.size()))
    {
        int m = 0; const auto core = ok ? coreOf (s, m) : juce::String();
        if (core.isNotEmpty()) knownCore[fx.getReference (chainIndex).guid] = core; else knownCore.erase (fx.getReference (chainIndex).guid);
    }
    if (ok) loadRetuned.add (ChainChunk::displayName (p.entries[i]));
    return ok;
}

void OctopusEngine::fillStates (int idx)
{
    if (idx != cur || ! juce::isPositiveAndBelow (idx, kPresets)) return;
    refreshNow();
    if (! trustCurrent()) return;                                 // la piste n'a plus la chaîne du preset
    auto& p = presets[(size_t) idx];
    while (p.states.size() < p.entries.size()) p.states.add ({});
    while (p.params.size() < p.entries.size()) p.params.add ({});
    const bool refresh = refreshed.count (idx) == 0;
    refreshed.insert (idx);
    bool any = false;
    const int self = juce::jlimit (0, p.entries.size(), p.selfPos);
    for (int i = 0; i < p.entries.size(); ++i)
    {
        const int c = i < self ? i : i + 1;
        if (Routing::roleOf (fx.getReference (c)) != Routing::none || ChainChunk::typeLine (p.entries[i]).startsWith ("<JS")) continue;
        const bool knownS = hasState (p, i), knownP = p.params[i].isNotEmpty();
        if (knownS && knownP)
        {
            // v1.18.114 : potards toujours ceux du preset -> l'état relu remplace l'ancien (plugin mis à jour depuis,
            // attributs ajoutés...) : sinon il ne ressemblerait plus jamais à l'état réel et tout serait rechargé
            if (! refresh) continue;
            const auto vals = juce::StringArray::fromTokens (p.params[i], ",", "");
            bool same = vals.size() <= host.numParams (c);
            const int vst = usesPedalBypass (c) ? bypassCache[fx.getReference (c).guid].vst : -1;       // remis à zéro par Octopus (v1.18.143)
            for (int k = 0; same && k < vals.size(); ++k) same = k == vst || std::abs (host.getParam (c, k) - vals[k].getDoubleValue()) < 1e-5;
            if (! same) continue;                                 // réglé à la main depuis : on ne garde rien
            const auto st = readState (c);
            { int m = 0; const auto core = st.isNotEmpty() ? coreOf (st, m) : juce::String(); if (core.isNotEmpty()) knownCore[fx.getReference (c).guid] = core; }
            if (st.isNotEmpty() && st != p.states[i]) { p.states.set (i, st); any = true; }
            continue;
        }
        // potards pas encore connus (preset enregistré avant la 1.18.114) : état relu aussi, le plugin vient de le recevoir
        // (l'état enregistré peut venir d'une ancienne version du plugin : il ne ressemblerait plus à l'état réel)
        const auto st = readState (c);
        if (st.isEmpty()) continue;
        { int m = 0; const auto core = coreOf (st, m); if (core.isNotEmpty()) knownCore[fx.getReference (c).guid] = core; }
        if (st != p.states[i]) { p.states.set (i, st); any = true; }
        const auto pr = readParams (c, st);
        if (pr.isNotEmpty()) { p.params.set (i, pr); any = true; }
    }
    if (any) presetsChanged();                                            // gardé dans la bibliothèque des presets
}


// v1.18.110 : dernière passe d'un rappel de preset : chaque bloc reçoit son état ON / OFF du preset, interrupteur de la
// pédale ET case REAPER (setOn règle les deux). Rapide (des valeurs de paramètres, aucun rechargement) et sûr : quel que
// soit le chemin suivi (effets gardés, réglés, rechargés), ce qu'on entend correspond au preset.
void OctopusEngine::finishOnStates (const Preset& p)
{
    refreshNow();
    const int n = p.entries.size();
    if (fx.size() != n + 1) return;
    const int self = juce::jlimit (0, n, p.selfPos);
    if (! fx.getReference (self).isSelf) return;
    bool touched = false;
    for (int i = 0; i < n; ++i)
    {
        const int c = i < self ? i : i + 1;
        if (roleAt (c) != Routing::none) continue;
        const bool on = p.onStates.size() == n ? p.onStates[i] == "1" : ! bypOf (p.entries[i]);
        // v1.18.112 : seulement ce qui n'est pas déjà dans le bon état (aucun appel à REAPER ni au plugin sinon)
        bool inv = false;
        const int sp = pedalBypassParam (c, inv);
        const bool en = host.info (c).enabled;
        const bool wantEn = sp >= 0 && usesPedalBypass (c) ? true : on;
        const int vst = usesPedalBypass (c) ? bypassCache[fx.getReference (c).guid].vst : -1;
        const bool swOk = (sp < 0 || ((host.getParam (c, sp) >= 0.5) != inv) == on) && (vst < 0 || host.getParam (c, vst) < 0.5);
        if (en == wantEn && swOk) continue;
        if (sp >= 0) setOn (c, on);
        else host.setEnabled (c, on);
        touched = true;
    }
    if (touched) refreshNow();
}


// ------------------------------------------------------------------ retrait d'un effet par un changement de preset
void OctopusEngine::removeFx (int c)
{
    Prof pf (prof[pfRemove]);
    quiet();                                                     // v1.18.113
    host.remove (c);
}


// ------------------------------------------------------------------ v1.18.114 : potards plutôt que rechargement
// État d'un plugin JUCE (vst_chunk) : en-tête binaire, document XML, données privées de JUCE (bypass de l'hôte...).
// Le « cœur » est le document XML sans les valeurs des paramètres (<PARAM id=".." value=".."/>) ni le numéro de version
// du plugin : deux états de même cœur ne diffèrent que par leurs potards (même capture NAM, même IR, même mode...).
// Vide si l'état n'a pas ce format (autre fabricant) : on ne prend alors aucun risque, l'état complet est appliqué.
juce::String OctopusEngine::stateCore (const juce::String& state, int& numParams)
{
    numParams = 0;
    const int nl = state.indexOfChar ('\n');
    if (nl < 0 || ! state.startsWith ("vst_chunk")) return {};
    juce::MemoryOutputStream mo;
    if (! juce::Base64::convertFromBase64 (mo, state.substring (nl + 1).removeCharacters (" \r\n\t"))) return {};
    const auto* d = static_cast<const char*> (mo.getData());
    const size_t n = mo.getDataSize();
    std::string raw (d, n);
    const auto x0 = raw.find ("<?xml");
    if (x0 == std::string::npos || raw.find ("<?xml", x0 + 5) != std::string::npos) return {};
    const auto r0 = raw.find ('<', raw.find ("?>", x0) + 2);
    if (r0 == std::string::npos) return {};
    auto r1 = r0 + 1;
    while (r1 < n && (std::isalnum ((unsigned char) raw[r1]) || raw[r1] == '_' || raw[r1] == '-')) ++r1;
    const auto root = raw.substr (r0 + 1, r1 - r0 - 1);
    if (root.empty()) return {};
    const auto e0 = raw.rfind ("</" + root + ">");
    if (e0 == std::string::npos || e0 < r0) return {};
    std::string xml = raw.substr (r0, e0 - r0);
    // numéro de version du plugin dans la balise racine
    const auto tagEnd = xml.find ('>');
    const auto v = xml.find (" version=\"");
    if (v != std::string::npos && v < tagEnd) { const auto q = xml.find ('"', v + 10); if (q != std::string::npos) xml.erase (v, q + 1 - v); }
    // valeurs des paramètres
    std::string out; out.reserve (xml.size());
    size_t pos = 0;
    for (;;)
    {
        const auto t = xml.find ("<PARAM ", pos);
        if (t == std::string::npos) { out.append (xml, pos, std::string::npos); break; }
        const auto te = xml.find ('>', t);
        if (te == std::string::npos) return {};
        out.append (xml, pos, t - pos);
        std::string tag = xml.substr (t, te + 1 - t);
        const auto va = tag.find (" value=\"");
        if (va != std::string::npos) { const auto q = tag.find ('"', va + 8); if (q != std::string::npos) tag.erase (va, q + 1 - va); }
        out += tag;
        ++numParams;
        pos = te + 1;
    }
    if (numParams == 0) return {};
    return juce::String::fromUTF8 (out.data(), (int) out.size());
}

juce::String OctopusEngine::readParams (int chainIndex, const juce::String& state)
{
    int m = 0;
    if (coreOf (state, m).isEmpty()) return {};
    m = juce::jmin (m, host.numParams (chainIndex));             // les paramètres du plugin viennent en premier chez JUCE
    juce::StringArray v;
    for (int k = 0; k < m; ++k) v.add (juce::String (host.getParam (chainIndex, k), 8));
    return v.joinIntoString (",");
}

bool OctopusEngine::retune (int chainIndex, const Preset& p, int i)
{
    if (! hasState (p, i)) return false;
    if (juce::isPositiveAndBelow (i, p.params.size()) && p.params[i].isNotEmpty() && juce::isPositiveAndBelow (chainIndex, fx.size()))
    {
        int mWant = 0, mLive = 0;
        const auto want = coreOf (p.states[i], mWant);
        const auto guid = fx.getReference (chainIndex).guid;
        juce::String liveCore;
        if (want.isNotEmpty())
        {
            auto it = knownCore.find (guid);
            if (it != knownCore.end()) liveCore = it->second;          // v1.18.115 : déjà connu, aucune lecture
            else
            {
                Prof pf (prof[pfRead]);
                const auto live = readState (chainIndex);
                liveCore = live.isNotEmpty() ? coreOf (live, mLive) : juce::String();
            }
        }
        if (want.isNotEmpty() && liveCore == want)
        {
            Prof pf (prof[pfKnobs]);
            const auto vals = juce::StringArray::fromTokens (p.params[i], ",", "");
            bool inv = false;
            const int sw = pedalBypassParam (chainIndex, inv);  // interrupteur de la pédale : posé ensuite (finishOnStates)
            const int vst = usesPedalBypass (chainIndex) ? bypassCache[guid].vst : -1;       // et le bypass VST3 à côté : jamais rallumé
            bool ok = ! vals.isEmpty() && vals.size() <= host.numParams (chainIndex);
            for (int k = 0; ok && k < vals.size(); ++k)
            {
                if (k == sw || k == vst) continue;
                const double v = vals[k].getDoubleValue();
                if (std::abs (host.getParam (chainIndex, k) - v) > 1e-7) host.setParam (chainIndex, k, v);
            }
            for (int k = 0; ok && k < vals.size(); ++k)
                if (k != sw && k != vst) ok = std::abs (host.getParam (chainIndex, k) - vals[k].getDoubleValue()) < 1e-4;
            if (ok) { knownCore[guid] = want; return true; }
        }
        knownCore.erase (guid);
    }
    return applyState (chainIndex, p, i);
}

juce::String OctopusEngine::coreOf (const juce::String& state, int& numParams)
{
    // v1.18.117 : retrouvé par l'adresse du texte (gardé dans le cache : elle ne peut désigner qu'un seul contenu),
    // plus d'empreinte de 180 Ko calculée à chaque comparaison
    const void* k = state.getCharPointer().getAddress();
    auto it = coreCache.find (k);
    if (it != coreCache.end()) { numParams = it->second.params; return it->second.core; }
    if (coreCache.size() > 512) coreCache.clear();
    auto& e = coreCache[k];
    e.keep = state;
    e.core = stateCore (state, numParams);
    e.params = numParams;
    return e.core;
}

bool OctopusEngine::needsFill (int idx)
{
    const auto& p = presets[(size_t) juce::jlimit (0, kPresets - 1, idx)];
    if (! p.saved) return false;
    if (refreshed.count (idx) == 0) return true;
    for (int i = 0; i < p.entries.size(); ++i)
    {
        if (ChainChunk::typeLine (p.entries[i]).startsWith ("<JS")) continue;
        if (! hasState (p, i)) return true;
        if (! juce::isPositiveAndBelow (i, p.params.size()) || p.params[i].isEmpty())
        {
            int m = 0;
            if (coreOf (p.states[i], m).isNotEmpty()) return true;   // potards mémorisables, pas encore lus
        }
    }
    return false;
}


OctopusEngine::Memo OctopusEngine::memoOf (const juce::String& entry)
{
    const void* k = entry.getCharPointer().getAddress();
    auto it = memo.find (k);
    if (it != memo.end()) return it->second;          // v1.18.117 : adresse seule (length() parcourt tout le texte)
    if (memoBytes > (32u << 20) || memo.size() > 4096) { memo.clear(); memoBytes = 0; }
    memoBytes += entry.getNumBytesAsUTF8();
    auto& m = memo[k];
    m = { entry, FxCat::canonVendor (ChainChunk::typeLine (entry)), ChainChunk::settings (entry), ChainChunk::bypassed (entry), ChainChunk::offline (entry), entry.hashCode64() };   // v1.18.128
    return m;
}


// v1.18.116 : même suite de plugins, mais un bloc devrait recevoir une autre capture / IR alors qu'un autre exemplaire du
// même plugin l'a déjà : mieux vaut déplacer les exemplaires (chemin général) que régler chacun à sa place.
bool OctopusEngine::crossBetter (const juce::StringArray& now, int nowSelf, const Preset* nowPreset, const Preset& p)
{
    auto coreAt = [&] (int j) -> juce::String
    {
        const int c = j < nowSelf ? j : j + 1;
        if (juce::isPositiveAndBelow (c, fx.size())) { auto it = knownCore.find (fx.getReference (c).guid); if (it != knownCore.end()) return it->second; }
        int m = 0;
        return nowPreset != nullptr && hasState (*nowPreset, j) ? coreOf (nowPreset->states[j], m) : juce::String();
    };
    for (int i = 0; i < p.entries.size() && i < now.size(); ++i)
    {
        if (! hasState (p, i) || setOf (now[i]) == setOf (p.entries[i])) continue;
        int m = 0;
        const auto want = coreOf (p.states[i], m);
        if (want.isEmpty()) continue;
        if (typeOf (now[i]) == typeOf (p.entries[i]) && coreAt (i) == want) continue;   // potards seulement, sur place
        for (int j = 0; j < now.size(); ++j)
            if (j != i && typeOf (now[j]) == typeOf (p.entries[i]) && coreAt (j) == want) return true;
    }
    return false;
}


// ------------------------------------------------------------------ v1.18.118 : presets pré-chargés
void OctopusEngine::mapStomps (const Preset& p)
{
    // footswitchs du mode STOMP : positions du preset -> blocs réellement présents
    for (int f = 0; f < kKeys; ++f)
    {
        stompGuids[f].clear();
        for (auto b : p.stomp[f])
        {
            const bool ab = b >= 10000;
            const int bb = ab ? b - 10000 : b;
            if (juce::isPositiveAndBelow (bb, blk.size())) stompGuids[f].add ((ab ? "ab:" : "") + fx.getReference (blk[bb]).guid);
        }
    }
}

// contenu d'un preset (chaîne et place d'Octopus) : la piste cachée est à reconstruire quand il change
juce::String OctopusEngine::presetSig (int idx)
{
    const auto& p = presets[(size_t) juce::jlimit (0, kPresets - 1, idx)];
    if (! p.saved) return "empty";
    juce::String s;
    s << p.selfPos << "|";
    for (auto& e : p.entries) s << juce::String::toHexString (memoOf (e).hash) << ",";
    return s;
}

bool OctopusEngine::buildSlot (int k, int idx, juce::String& err)
{
    const auto& p = presets[(size_t) juce::jlimit (0, kPresets - 1, idx)];
    if (! routingChecked) routingChecked = installRouting();
    const bool ok = host.slotBuild (k, label (idx), p.saved ? p.entries : juce::StringArray(), p.saved ? p.selfPos : 0, err);
    slotSig[k] = presetSig (idx);                                // même en cas d'erreur (plugin absent) : pas de boucle
    slotLeft[k] = 0.0;
    return ok;
}

bool OctopusEngine::loadPreloaded (int idx)
{
    const double t0 = juce::Time::getMillisecondCounterHiRes();
    idx = juce::jlimit (0, kPresets - 1, idx);
    const auto& p = presets[(size_t) idx];
    const int bank = idx / kSlots, k = idx % kSlots;
    struct UndoMute { ChainHost& h; UndoMute (ChainHost& x) : h (x) { h.muteUndo (true); } ~UndoMute() { h.muteUndo (false); } } undoMute (host);
    struct Loading { bool& b; Loading (bool& x) : b (x) { b = true; } ~Loading() { b = false; } } loadingFlag (inLoad);
    if (bank != slotBank) { for (auto& sg : slotSig) sg.clear(); slotBank = bank; }   // autre bank : ses presets se chargent
    juce::String err;
    const bool fresh = (host.slotsPresent() & (1 << k)) == 0 || slotSig[k] != presetSig (idx);
    if (fresh && ! buildSlot (k, idx, err) && (host.slotsPresent() & (1 << k)) == 0) { say (label (idx) + " : " + err, 5000.0); return false; }
    const int prev = host.slotActive();
    if (! host.slotActivate (k)) { say (label (idx) + " : preloaded preset not found", 4000.0); return false; }
    if (prev >= 0 && prev != k) slotLeft[prev] = juce::Time::getMillisecondCounterHiRes();   // ses queues continuent
    slotLeft[k] = 0.0;
    refreshNow();
    cur = idx;
    viewBank = bank;
    mapStomps (p);
    if (fresh && p.saved) finishOnStates (p);
    swSeen.clear();
    sigLoaded = signature();
    sigPending = true;
    fillIdx = -1;                                                // v1.18.120 : pas de relecture des réglages (inutile ici)
    if (p.semi >= 0 && semiApply) semiApply (p.semi);
    const int ms = (int) std::lround (juce::Time::getMillisecondCounterHiRes() - t0);
    if (err.isNotEmpty()) say (label (idx) + " : " + err, 5000.0);
    else say (label (idx) + "  " + juce::String (ms) + " ms  preloaded" + (fresh ? "  (track built)" : ""), 4000.0);
    changed();
    return true;
}

void OctopusEngine::preloadTick()
{
    if (! ready) return;
    if (! legacyCacheChecked) { legacyCacheChecked = true; host.dropLegacyCache(); }   // v1.18.120 : ancienne réserve
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (! preloadInit)
    {
        if (++preloadWait < 15) return;                          // l'état du projet a le temps d'arriver (0,5 s)
        preloadInit = true;
        const int present = host.slotsPresent();
        if (present == 0)
        {
            if (! preload) return;
            // v1.18.135 : piste sans effet (nouvelle instance, Octopus remis sur sa piste) : le preset en cours, ou le
            // premier de la bank, est chargé depuis la bibliothèque. Avant, la chaîne vide de la piste partait sur la piste
            // cachée de ce preset et passait pour lui : le preset restait vide, même rappelé depuis BANKS.
            int autoLoad = -1;
            {
                bool empty = true;
                for (int i = 0, n = host.count(); i < n && empty; ++i) empty = host.info (i).isSelf;
                const int want = cur >= 0 ? cur : viewBank * kSlots;
                if (empty && juce::isPositiveAndBelow (want, kPresets) && presets[(size_t) want].saved) { autoLoad = want; cur = -1; }
            }
            preload = false;
            if (setPreload (true)) { if (autoLoad >= 0) loadPreloaded (autoLoad); return; }
            // v1.18.122 : mise en place impossible pour l'instant (piste pas prête...) : nouvel essai dans 2 s, STUDIO reste
            // éteint ; après 3 échecs, le changement classique est gardé (STUDIO allumé, la ligne d'état dit pourquoi)
            if (++preloadTries < 3) { preload = true; preloadInit = false; preloadWait = -45; }
            return;
        }
        // pistes cachées retrouvées avec le projet : reprises telles quelles
        preload = true;
        const int idx = cur >= 0 ? cur : (slotBank >= 0 ? slotBank : viewBank) * kSlots;
        if (slotBank < 0) slotBank = idx / kSlots;
        for (int k = 0; k < kSlots; ++k) slotSig[k] = (present & (1 << k)) != 0 ? presetSig (slotBank * kSlots + k) : juce::String();
        if (idx / kSlots == slotBank && (present & (1 << (idx % kSlots))) != 0 && host.slotActivate (idx % kSlots))
        {
            refreshNow(); cur = idx; mapStomps (presets[(size_t) idx]); sigLoaded = signature(); changed();
        }
        else loadPreloaded (idx);
        return;
    }
    if (! preload) return;
    const int act = host.slotActive();
    if (buildTick % 3 == 0) host.slotSyncMix();                              // v1.18.119 : fader / pan / mute de la piste d'Octopus
    // queues de l'ancien preset finies : plus aucun calcul pour lui
    for (int k = 0; k < kSlots; ++k)
        if (k != act && slotLeft[k] > 0.0 && now - slotLeft[k] > kSpillMs) { host.slotProcessing (k, false); slotLeft[k] = 0.0; }
    if (slotBank < 0) return;
    // preset en cours remplacé (coller, effacer, importer...) : sa piste est reconstruite
    if (act >= 0 && cur >= 0 && cur / kSlots == slotBank && cur % kSlots == act && slotSig[act].isNotEmpty() && slotSig[act] != presetSig (cur))
    {
        slotSig[act].clear();
        loadPreloaded (cur);
        return;
    }
    // les autres presets de la bank : une piste construite à la fois, en arrière-plan
    if (++buildTick % 10 != 0) return;
    const int present = host.slotsPresent();
    for (int k = 0; k < kSlots; ++k)
    {
        if (k == act) continue;
        const int idx = slotBank * kSlots + k;
        if ((present & (1 << k)) != 0 && slotSig[k] == presetSig (idx)) continue;
        host.muteUndo (true);
        juce::String err;
        buildSlot (k, idx, err);
        host.muteUndo (false);
        refreshNow();
        int n = 0; for (int j = 0; j < kSlots; ++j) n += slotSig[j].isNotEmpty() ? 1 : 0;
        say ("Bank " + juce::String (slotBank + 1) + " : presets loaded " + juce::String (n) + " / " + juce::String (kSlots)
             + (err.isNotEmpty() ? "  (" + label (idx) + " : " + err + ")" : ""), 2500.0);
        return;
    }
}

bool OctopusEngine::setPreload (bool on)
{
    // v1.18.121 : avant sa mise en place (premières 0,5 s d'une instance), seulement le choix : rien n'est encore construit
    if (! preloadInit) { preload = on; if (! on) preloadInit = true; return true; }
    if (on == preload) return true;
    juce::String err;
    struct UndoMute { ChainHost& h; UndoMute (ChainHost& x) : h (x) { h.muteUndo (true); } ~UndoMute() { h.muteUndo (false); } } undoMute (host);
    if (on)
    {
        if (! host.slotsAvailable()) { say ("Pre-loaded presets : not available here (REAPER track FX only)", 5000.0); return false; }
        if (! routingChecked) routingChecked = installRouting();
        juce::StringArray live; int liveSelf = 0;
        if (! host.capture (live, liveSelf, err)) { say ("Pre-loaded presets : " + err, 5000.0); return false; }
        const bool hadCur = cur >= 0;                            // v1.18.121 : aucun preset en cours (nouvelle instance)
        const int idx = cur >= 0 ? cur : viewBank * kSlots;
        const int k = idx % kSlots;
        for (auto& sg : slotSig) sg.clear();
        slotBank = idx / kSlots;
        // le preset en cours part de la chaîne telle qu'elle est (réglages non enregistrés compris)
        if (! host.slotBuild (k, label (idx), live, liveSelf, err)) { host.slotsDrop(); slotBank = -1; say ("Pre-loaded presets : " + err, 5000.0); return false; }
        slotSig[k] = presetSig (idx);
        for (int i = host.count(); --i >= 0;) if (! host.info (i).isSelf) host.remove (i);     // la piste d'Octopus se vide
        preload = true; preloadInit = true;
        if (! host.slotActivate (k)) { say ("Pre-loaded presets : preset track not found", 5000.0); return false; }
        refreshNow();
        viewBank = slotBank;
        if (hadCur) { cur = idx; mapStomps (presets[(size_t) idx]); }
        else slotSig[k].clear();                                 // la chaîne jouée n'est aucun preset : rechargée si on l'appelle
        sigLoaded = signature();
        say ("Pre-loaded presets ON : bank " + juce::String (slotBank + 1) + " loading", 4000.0);
        changed();
        return true;
    }
    // retour au mode normal : la chaîne jouée revient sur la piste d'Octopus
    juce::StringArray live; int liveSelf = 0;
    const bool got = host.capture (live, liveSelf, err);
    host.slotsDrop();
    preload = false; slotBank = -1;
    for (auto& sg : slotSig) sg.clear();
    refreshNow();
    if (got && ! live.isEmpty())
    {
        juce::Array<EntryInsert> ins;
        for (int i = 0; i < live.size(); ++i) ins.add ({ live[i], i < liveSelf ? i : i + 1 });
        host.insertEntries (ins, err);
    }
    refreshNow();
    sigLoaded = signature();
    say (err.isEmpty() ? juce::String ("Pre-loaded presets OFF") : "Pre-loaded presets OFF : " + err, 4000.0);
    changed();
    return true;
}
