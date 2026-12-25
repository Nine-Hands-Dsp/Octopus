#include "PluginProcessor.h"
#include "OctoSettings.h"
#include "PluginEditor.h"
#include "NineHandsFolder.h"
#include "BinaryData.h"
#if ! OCTOPUS_DEMO_ONLY
 #include "ReaperBridge.h"
#endif

const char* const OctopusProcessor::kTargetIds[OctopusEngine::numTargets] = { "fsA", "fsB", "fsC", "fsD", "bankDown", "bankUp", "mode", "tuner", "fsE", "fsF", "tapTempo", "sceneMode" };

juce::AudioProcessorValueTreeState::ParameterLayout OctopusProcessor::layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    // paramètre 0 : jeton de CETTE instance (sert à se retrouver dans la chaîne de REAPER), non automatisable
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { kTokenId, 1 }, "Octopus ID",
                                                        juce::NormalisableRange<float> (0.0f, 1.0f), 0.5f,
                                                        juce::AudioParameterFloatAttributes().withAutomatable (false)));
    // commandes : à assigner avec le MIDI learn de REAPER ou à automatiser (comme les footswitchs MIDI d'Octopus)
    for (int t = 0; t < OctopusEngine::numTargets; ++t)
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { kTargetIds[t], 1 }, OctopusEngine::targetName (t), false));
    return l;
}

OctopusProcessor::OctopusProcessor (bool demoChain)
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", layout())
{
    tokenParam = apvts.getRawParameterValue (kTokenId);
    for (int t = 0; t < OctopusEngine::numTargets; ++t) targetParam[t] = apvts.getRawParameterValue (kTargetIds[t]);
    newToken();

   #if OCTOPUS_DEMO_ONLY
    juce::ignoreUnused (demoChain);
    host = testHost != nullptr ? testHost() : std::make_unique<DemoChainHost>();
   #else
    if (demoChain) host = std::make_unique<DemoChainHost>();
    else
    {
        auto b = std::make_unique<ReaperBridge> ([this] { return (double) tokenParam->load(); });
        bridge = b.get();
        host = std::move (b);
    }
   #endif
    tunerBuf.assign ((size_t) tunerFifo.getTotalSize(), 0.0f);
    tuner.prepare (sampleRate);
    engine = std::make_unique<OctopusEngine> (*host);
    // v1.18.113 : son coupé (fondu de 4 ms) le temps d'un changement de preset qui touche aux plugins, puis rétabli
    // (20 ms de silence pour laisser les plugins se poser, fondu de 30 ms)
    engine->onQuiet = [this] (bool on)
    {
        quietWant.store (on);
        if (! on) return;
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        if (t0 - lastBlockMs.load() > 100.0) return;              // pas d'audio en cours : rien à attendre
        while (quietGain.load() > 0.01f && juce::Time::getMillisecondCounterHiRes() - t0 < 25.0) juce::Thread::sleep (1);
    };
    // v1.18.112 : la bibliothèque (presets de tous les Octopus) n'est réécrite que quand les presets changent, plus à
    // chaque footswitch : sa conversion en texte (plusieurs Mo avec l'état des plugins) bloquait l'interface un instant
    engine->onStateChanged = [this] { storeEngineState(); if (engine->presetsRevision() != libRev) { libRev = engine->presetsRevision(); banksDirty = true; } };
    engine->onTokenClash = [this] { newToken(); };
    engine->onInternalTuner = [this] { toggleInternalTuner(); };
    engine->isInternalTunerOn = [this] { return innerOn.load(); };
    engine->semiNow = [this] { return semiIdx.load(); };
    engine->onSendCc = [this] (int cc)
    {
        const auto w = outFifo.write (1);
        if (w.blockSize1 > 0) outCc[(size_t) w.startIndex1] = (juce::uint8) juce::jlimit (0, 127, cc);
        else if (w.blockSize2 > 0) outCc[(size_t) w.startIndex2] = (juce::uint8) juce::jlimit (0, 127, cc);
    };
    // v1.19.0 : égalisation des presets : la guitare est enregistrée quelques secondes, puis rejouée dans chaque preset
    engine->onDi = [this] (int mode)
    {
        if (mode == 2) { diRestart = true; diMode = 2; return; }
        diMode = 0;
        while (diBusy.load()) juce::Thread::sleep (1);              // le thread audio a fini de s'en servir
        if (mode == 0) return;
        diBuf.setSize (2, (int) (sampleRate * OctopusEngine::kMatchSeconds), false, true, true);
        diLen = 0; diArmed = false; diMode = 1;
    };
    engine->diSeconds = [this] { return (double) diLen.load() / sampleRate; };
    storeEngineState();
    startTimerHz (30);
}

// son de la guitare enregistré (mode 1, dès qu'on joue), ou remplacé par cet enregistrement en boucle (mode 2)
void OctopusProcessor::processDi (juce::AudioBuffer<float>& b)
{
    diBusy = true;
    const int mode = diMode.load(), n = b.getNumSamples(), nch = juce::jmin (2, b.getNumChannels()), size = diBuf.getNumSamples();
    if (mode == 1 && nch > 0)
    {
        if (! diArmed && b.getMagnitude (0, n) > 0.004f) diArmed = true;            // -48 dB : on a commencé à jouer
        const int at = diLen.load(), k = juce::jmin (n, size - at);
        if (diArmed && k > 0)
        {
            for (int c = 0; c < 2; ++c) diBuf.copyFrom (c, at, b, juce::jmin (c, nch - 1), 0, k);
            diLen = at + k;
        }
    }
    else if (mode == 2 && nch > 0)
    {
        if (diRestart.exchange (false)) diPos = 0;
        const int len = diLen.load();
        const float edge = 1.0f / (0.005f * (float) sampleRate);
        for (int i = 0; i < n && len > 0; ++i)
        {
            const float g = juce::jmin (1.0f, (float) diPos * edge, (float) (len - 1 - diPos) * edge);
            for (int c = 0; c < nch; ++c) b.setSample (c, i, diBuf.getSample (c, diPos) * g);
            if (++diPos >= len) diPos = 0;
        }
        diBack = (int) (0.020 * sampleRate);
    }
    else if (diBack > 0)                                                             // retour au son de la guitare, en douceur
    {
        const int whole = (int) (0.020 * sampleRate);
        for (int i = 0; i < n && diBack > 0; ++i, --diBack)
            for (int c = 0; c < nch; ++c) b.getWritePointer (c)[i] *= 1.0f - (float) diBack / (float) whole;
    }
    diBusy = false;
}

static juce::MemoryBlock binOf (const juce::ValueTree&);
static bool writeBin (const juce::File&, const juce::MemoryBlock&);

OctopusProcessor::~OctopusProcessor()
{
    stopTimer();
    cancelPendingUpdate();
    *libAlive = false;
    libPool.removeAllJobs (false, 10000);                // écriture de la bibliothèque en cours : on la laisse finir
    if (libInit && banksDirty)                           // v1.18.145 : preset enregistré juste avant de fermer REAPER
        if (const auto mb = binOf (engine->banksTree()); mb != libBin) writeBin (libraryFile(), mb);
    analysis.stopThread (2000);
}

void OctopusProcessor::prepareToPlay (double sr, int block)
{
    const bool running = analysis.isThreadRunning();
    analysis.stopThread (2000);
    sampleRate = sr > 0 ? sr : 48000.0;
    passMidi.ensureSize (8192);                         // v1.18.110 : pas d'allocation dans le thread audio
    juce::ignoreUnused (block);
    tuner.prepare (sampleRate);
    tuner.setReference ((double) chromaState.ref);
    if (! chromaState.notes.empty()) tuner.setTuning (chromaState.notes);
    tunerFifo.reset();
    if (running || tunerOn.load()) analysis.startThread (juce::Thread::Priority::low);
}

void OctopusProcessor::releaseResources()
{
    analysis.stopThread (2000);
}

void OctopusProcessor::AnalysisThread::run()
{
    std::vector<float> tmp (8192);
    while (! threadShouldExit())
    {
        int ready = owner.tunerFifo.getNumReady();
        if (ready < 256) { wait (15); continue; }           // v1.18.145 : ~60 réveils par seconde au lieu de 200 (une analyse toutes les 20 ms)
        while (ready > 0 && ! threadShouldExit())
        {
            const int n = juce::jmin (ready, (int) tmp.size());
            const auto r = owner.tunerFifo.read (n);
            if (r.blockSize1 > 0) std::copy_n (owner.tunerBuf.data() + r.startIndex1, r.blockSize1, tmp.data());
            if (r.blockSize2 > 0) std::copy_n (owner.tunerBuf.data() + r.startIndex2, r.blockSize2, tmp.data() + r.blockSize1);
            owner.tuner.push (tmp.data(), n);
            ready -= n;
        }
    }
}

// ------------------------------------------------------------------ CHROMA : Octopus devient l'accordeur
namespace
{
    // texte de l'état d'un plugin dans REAPER (lignes base64 du bloc <VST ...>) -> octets décodés
    std::string decodedState (const juce::String& entry)
    {
        juce::StringArray l; l.addLines (entry);
        juce::String b64; bool in = false;
        for (auto& raw : l)
        {
            const auto t = raw.trim();
            if (! in) { if (t.startsWith ("<VST") || t.startsWith ("<CLAP")) in = true; continue; }
            if (t == ">") break;
            b64 << t;
        }
        juce::MemoryOutputStream mo;
        if (! juce::Base64::convertFromBase64 (mo, b64))
        {
            juce::MemoryOutputStream m2;                         // lignes encodées séparément
            in = false;
            for (auto& raw : l)
            {
                const auto t = raw.trim();
                if (! in) { if (t.startsWith ("<VST") || t.startsWith ("<CLAP")) in = true; continue; }
                if (t == ">") break;
                juce::Base64::convertFromBase64 (m2, t);
            }
            return std::string ((const char*) m2.getData(), m2.getDataSize());
        }
        return std::string ((const char*) mo.getData(), mo.getDataSize());
    }

    juce::String xmlAttr (const std::string& data, const char* name)
    {
        const std::string key = std::string (" ") + name + "=\"";
        const auto p = data.find (key);
        if (p == std::string::npos) return {};
        const auto e = data.find ('"', p + key.size());
        if (e == std::string::npos) return {};
        auto v = juce::String (juce::CharPointer_UTF8 (data.c_str() + p + key.size()), e - p - key.size());
        return v.replace ("&amp;", "&").replace ("&quot;", "\"").replace ("&apos;", "'").replace ("&lt;", "<").replace ("&gt;", ">");
    }
}

void OctopusProcessor::refreshChroma (bool readTuning)
{
    auto& h = *host;
    auto& c = chromaState;
    if (c.index < 0) return;
    if (c.muteParam < 0 || c.modeParam < 0 || c.refParam < 0)
    {
        const int np = juce::jmin (64, h.numParams (c.index));
        for (int p = 0; p < np; ++p)
        {
            const auto n = h.paramName (c.index, p);
            if (n == "Mute") c.muteParam = p;
            else if (n == "Mode") c.modeParam = p;
            else if (n.startsWith ("Reference")) c.refParam = p;
        }
    }
    if (c.muteParam >= 0) c.muted = h.getParam (c.index, c.muteParam) > 0.5;
    if (c.modeParam >= 0) c.mode = juce::jlimit (0, 2, (int) std::lround (h.getParam (c.index, c.modeParam) * 2.0));
    if (c.refParam >= 0)  c.ref = 430 + (int) std::lround (h.getParam (c.index, c.refParam) * 20.0);
    tuner.setReference ((double) c.ref);
    if (readTuning)
    {
        const auto data = decodedState (h.fxChunk (c.index));
        const auto notes = xmlAttr (data, "tuningNotes");
        const auto key = xmlAttr (data, "tuningKey");
        if (notes.isNotEmpty())
        {
            c.notes = tuna::parseNotes (notes.toStdString());
            c.tuningName = xmlAttr (data, "tuningName");
            c.tuningKey = key;
        }
        // accordage changé dans CHROMA lui-même : il redevient la référence
        if (key.isNotEmpty() && key != lastChromaKey)
        {
            if (lastChromaKey.isNotEmpty()) { const juce::ScopedLock sl (stateLock); overrideKey = {}; overrideNotes.clear(); overrideName = {}; }
            lastChromaKey = key;
        }
        if (overrideKey.isNotEmpty() && ! overrideNotes.empty())
        {
            c.notes = overrideNotes; c.tuningName = overrideName; c.tuningKey = overrideKey;
        }
        if (c.notes.empty()) { c.notes = { 40, 45, 50, 55, 59, 64 }; c.tuningName = "E standard"; c.tuningKey = "factory|GUITARE 6|E"; }
        tuner.setTuning (c.notes);
    }
}

void OctopusProcessor::setSemitonesPreset (int i)
{
    i = 0;                                                               // v1.18.121 : Semitones retiré d'Octopus
    if (i == semiIdx.load()) return;
    semiIdx = i;
    const auto& p = semi::get (i);
    engine->say ("Semitones : " + juce::String (p.name) + "  (" + (p.semis > 0 ? "+" : "") + juce::String (p.semis) + ")");
    storeEngineState();
}

// l'accordeur écoute quand un écran d'accordeur est affiché ou qu'une fenêtre est ouverte (mini CHROMA de l'en-tête)
void OctopusProcessor::syncTunerThread()
{
    const bool want = miniTunerUsers.load() > 0;                // v1.18.145 : aucune fenêtre visible : rien à montrer, rien à calculer
    tuner.setDetail (tunerDetail());
    if (want == tunerOn.load()) return;
    if (want) { tunerFifo.reset(); tunerOn = true; analysis.startThread (juce::Thread::Priority::low); }
    else { tunerOn = false; analysis.stopThread (500); }
}

// ce que l'écran montre décide de ce qui est calculé : note seule pour le petit accordeur de l'en-tête, note précise pour
// MONO / STROBE, une mesure par corde seulement en POLY
int OctopusProcessor::tunerDetail() const { return ! chromaState.on ? 0 : (chromaState.mode == 1 ? 2 : 1); }

void OctopusProcessor::toggleInternalTuner()
{
    innerOn = ! innerOn.load();
    if (! innerOn) innerMute = false;
    engine->say (innerOn ? "Tuner (B+C to exit)" : "Tuner off");
    updateChroma();
}

void OctopusProcessor::chromaSetReference (int hz)
{
    hz = juce::jlimit (430, 450, hz);
    auto& c = chromaState;
    if (c.internal) { innerRef = hz; c.ref = hz; tuner.setReference ((double) hz); return; }
    if (c.index >= 0 && c.refParam >= 0) host->setParam (c.index, c.refParam, (hz - 430) / 20.0);
    c.ref = hz;
    tuner.setReference ((double) hz);
}

void OctopusProcessor::updateChroma()
{
    auto& c = chromaState;
    const int idx = engine->chromaIndex();
    if (idx >= 0 && innerOn) { innerOn = false; innerMute = false; }      // un bloc CHROMA allumé prend la main
    const bool internal = idx < 0 && innerOn.load();
    const bool on = idx >= 0 || internal;
    const auto guid = idx >= 0 ? engine->chain().getReference (idx).guid : juce::String (internal ? "internal" : "");
    if (on != c.on || guid != chromaGuid)
    {
        const bool was = c.on;
        if (guid != chromaGuid && guid.isNotEmpty()) lastChromaKey = {};       // autre bloc CHROMA : on relit son accordage
        c = ChromaState();
        c.on = on; c.index = idx; c.internal = internal; chromaGuid = guid;
        if (internal)
        {
            c.mode = innerMode; c.ref = innerRef; c.muted = innerMute;
            if (overrideKey.isNotEmpty() && ! overrideNotes.empty()) { c.notes = overrideNotes; c.tuningName = overrideName; c.tuningKey = overrideKey; }
            else { c.notes = { 40, 45, 50, 55, 59, 64 }; c.tuningName = "E standard"; c.tuningKey = "factory|GUITARE 6|E"; }
            tuner.setReference ((double) c.ref);
            tuner.setTuning (c.notes);
        }
        juce::ignoreUnused (was);
        if (on && ! internal) refreshChroma (true);
        syncTunerThread();
        chromaTick = 0;
        return;
    }
    if (! on || internal) return;
    c.index = idx;
    ++chromaTick;
    if (chromaTick % 6 == 0) refreshChroma (chromaTick % 60 == 0);   // réglages 5 fois / s, accordage toutes les 2 s
}

void OctopusProcessor::chromaSelectTuning (int i)
{
    if (i < 0)                                        // revenir à l'accordage choisi dans CHROMA
    {
        { const juce::ScopedLock sl (stateLock); overrideKey = {}; overrideNotes.clear(); overrideName = {}; }
        if (chromaState.internal)
        {
            chromaState.notes = { 40, 45, 50, 55, 59, 64 }; chromaState.tuningName = "E standard"; chromaState.tuningKey = "factory|GUITARE 6|E";
            tuner.setTuning (chromaState.notes);
        }
        else if (chromaState.on) refreshChroma (true);
        return;
    }
    if (! juce::isPositiveAndBelow (i, library.size())) return;
    const auto& t = library.get (i);
    {
        const juce::ScopedLock sl (stateLock);       // lu par getStateInformation
        overrideKey = TuningLibrary::keyOf (t);
        overrideNotes = t.notes;
        overrideName = juce::String::fromUTF8 (tuna::displayName (t, false).c_str());
    }
    chromaState.notes = overrideNotes;
    chromaState.tuningName = overrideName;
    chromaState.tuningKey = overrideKey;
    tuner.setTuning (overrideNotes);
}

void OctopusProcessor::chromaSetMute (bool mute)
{
    if (chromaState.internal) { innerMute = mute; chromaState.muted = mute; return; }
    if (chromaState.index < 0 || chromaState.muteParam < 0) return;
    host->setParam (chromaState.index, chromaState.muteParam, mute ? 1.0 : 0.0);
    chromaState.muted = mute;
}

void OctopusProcessor::chromaNextMode()
{
    if (chromaState.internal) { innerMode = (innerMode + 1) % 3; chromaState.mode = innerMode; return; }
    if (chromaState.index < 0 || chromaState.modeParam < 0) return;
    chromaState.mode = (chromaState.mode + 1) % 3;
    host->setParam (chromaState.index, chromaState.modeParam, chromaState.mode / 2.0);
}

void OctopusProcessor::chromaExit()
{
    if (chromaState.internal) { innerOn = false; innerMute = false; updateChroma(); return; }
    if (chromaState.index >= 0) engine->setEnabled (chromaState.index, false);
}

void OctopusProcessor::newToken()
{
    // valeur exacte en virgule flottante (multiple de 1/65536), loin des extrémités
    auto& r = juce::Random::getSystemRandom();
    const float v = 0.05f + (float) (r.nextInt (58982)) / 65536.0f;
    if (auto* p = apvts.getParameter (kTokenId))
    {
        if (juce::MessageManager::existsAndIsCurrentThread()) p->setValueNotifyingHost (v);
        else p->setValue (v);
    }
}

void OctopusProcessor::setIHostApplication (Steinberg::FUnknown* h)
{
   #if ! OCTOPUS_DEMO_ONLY
    if (bridge != nullptr) bridge->attach (h);
   #else
    juce::ignoreUnused (h);
   #endif
}

bool OctopusProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return in == out;
}

// Le son passe tel quel, sauf transposition de Semitones. Le MIDI est lu (CC appris, Program Change) et laissé dans le tampon pour les effets suivants.
void OctopusProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c) buffer.clear (c, 0, buffer.getNumSamples());

    // accordeur : copie mono dans la file (sans verrou ni allocation), seulement si un bloc CHROMA est allumé
    if (tunerOn.load (std::memory_order_relaxed) && getTotalNumInputChannels() > 0)
    {
        const int n = buffer.getNumSamples(), nch = juce::jmin (2, getTotalNumInputChannels());
        const auto w = tunerFifo.write (n);
        auto put = [&] (int start, int count, int offset)
        {
            for (int i = 0; i < count; ++i)
            {
                float v = 0.0f;
                for (int c = 0; c < nch; ++c) v += buffer.getReadPointer (c)[offset + i];
                tunerBuf[(size_t) (start + i)] = v / (float) nch;
            }
        };
        if (w.blockSize1 > 0) put (w.startIndex1, w.blockSize1, 0);
        if (w.blockSize2 > 0) put (w.startIndex2, w.blockSize2, w.blockSize1);
    }

    // v1.18.121 : Semitones retiré d'Octopus : le son passe tel quel (entrée mono recopiée sur les deux sorties)
    {
        const int nOut = juce::jmin (2, getTotalNumOutputChannels()), nIn = getTotalNumInputChannels();
        if (nIn == 1 && nOut == 2) buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());
    }

    if (diMode.load (std::memory_order_relaxed) != 0 || diBack > 0) processDi (buffer);       // v1.19.0

    // accordeur intégré en mode MUTE : silence en sortie (la guitare reste lue par l'accordeur juste au-dessus)
    if (innerOn.load (std::memory_order_relaxed) && innerMute.load (std::memory_order_relaxed)) buffer.clear();

    // v1.18.113 : changement de preset en cours (plugins rechargés / réglés) : fondu en sortie, silence, puis retour
    lastBlockMs.store (juce::Time::getMillisecondCounterHiRes(), std::memory_order_relaxed);
    {
        const bool want = quietWant.load (std::memory_order_relaxed);
        float g = quietGainSm;
        if (want || g < 1.0f || quietHold > 0)
        {
            const float down = 1.0f / (0.004f * (float) sampleRate), up = 1.0f / (0.030f * (float) sampleRate);
            if (want) quietHold = (int) (0.020 * sampleRate);
            const int n = buffer.getNumSamples(), nch = buffer.getNumChannels();
            for (int i = 0; i < n; ++i)
            {
                if (want) g = juce::jmax (0.0f, g - down);
                else if (quietHold > 0) --quietHold;
                else g = juce::jmin (1.0f, g + up);
                for (int c = 0; c < nch; ++c) buffer.getWritePointer (c)[i] *= g;
            }
            quietGainSm = g;
            quietGain.store (g, std::memory_order_relaxed);
        }
    }

    // heure d'arrivée de chaque message (les doubles appuis se mesurent à l'arrivée, pas quand le timer les lit)
    const double blockMs = midi.isEmpty() ? 0.0 : juce::Time::getMillisecondCounterHiRes();
    bool queued = false;
    // v1.18.145 : octets lus directement (un message SysEx copié en MidiMessage demandait de la mémoire en plein calcul audio)
    for (const auto m : midi)
    {
        const int st = m.numBytes > 0 ? m.data[0] & 0xf0 : 0;
        const auto ch = (juce::uint8) (m.numBytes > 0 ? (m.data[0] & 0x0f) + 1 : 0);
        const double at = blockMs + 1000.0 * (double) m.samplePosition / sampleRate;
        MidiEv ev {};
        if (st == 0xb0 && m.numBytes >= 3)      ev = { 0, ch, (juce::uint8) (m.data[1] & 127), (juce::uint8) (m.data[2] & 127), at };
        else if (st == 0xc0 && m.numBytes >= 2) ev = { 1, ch, (juce::uint8) (m.data[1] & 127), 0, at };
        else continue;
        const auto w = midiFifo.write (1);                 // sans verrou ni allocation
        if (w.blockSize1 > 0) midiBuf[(size_t) w.startIndex1] = ev;
        else if (w.blockSize2 > 0) midiBuf[(size_t) w.startIndex2] = ev;
        queued = true;
    }
    if (queued) triggerAsyncUpdate();                     // v1.18.112 : réveil immédiat du thread de messages
    // v1.18.110 : ce qui commande Octopus ne va pas plus loin (le reste - notes, CC d'expression appris par une
    // pédale... - continue vers les effets suivants)
    if (! midi.isEmpty())
    {
        passMidi.clear();
        bool eaten = false;
        for (const auto m : midi)
        {
            const int st = m.numBytes > 0 ? m.data[0] & 0xf0 : 0;
            const bool eat = (st == 0xc0 && eatPc.load (std::memory_order_relaxed))
                          || (st == 0xb0 && m.numBytes >= 3 && (eatAllCc.load (std::memory_order_relaxed)
                                                                || eatCc[(size_t) (m.data[1] & 127)].load (std::memory_order_relaxed)));
            if (eat) eaten = true; else passMidi.addEvent (m.data, m.numBytes, m.samplePosition);
        }
        if (eaten) midi.swapWith (passMidi);
    }

    // doubles appuis réglés sur « Send a MIDI CC » : CC 127 puis 0 (comme un commutateur momentané), canal 1,
    // ajoutés au MIDI qui continue vers les effets suivants
    for (int n = outFifo.getNumReady(); n > 0; --n)
    {
        const auto r = outFifo.read (1);
        const int cc = r.blockSize1 > 0 ? outCc[(size_t) r.startIndex1] : outCc[(size_t) r.startIndex2];
        midi.addEvent (juce::MidiMessage::controllerEvent (1, cc, 127), 0);
        midi.addEvent (juce::MidiMessage::controllerEvent (1, cc, 0), juce::jmax (0, buffer.getNumSamples() - 1));
    }
}

// v1.18.112 : footswitch MIDI -> action sans attendre le prochain tour du timer (jusqu'à 33 ms gagnées) : le thread audio
// réveille le thread de messages dès qu'un message de commande arrive
void OctopusProcessor::readMidi()
{
    int n = midiFifo.getNumReady();
    while (n-- > 0)
    {
        MidiEv ev {};
        {
            const auto r = midiFifo.read (1);
            if (r.blockSize1 > 0) ev = midiBuf[(size_t) r.startIndex1];
            else if (r.blockSize2 > 0) ev = midiBuf[(size_t) r.startIndex2];
            else break;
        }
        engine->eventMs = ev.atMs;                         // un appui lu après le chargement d'un preset garde son heure réelle
        if (ev.type == 0) engine->midiCc (ev.channel, ev.number, ev.value);
        else engine->midiProgram (ev.channel, ev.number);
        engine->eventMs = -1.0;
    }
}

// thread de messages : MIDI en file, paramètres de commande, image de la chaîne
void OctopusProcessor::timerCallback()
{
    {
        juce::ValueTree pending;
        {
            const juce::ScopedLock sl (stateLock);
            std::swap (pending, pendingEngineState);
        }
        if (pending.isValid()) takeState (pending);
    }

    readMidi();

    for (int t = 0; t < OctopusEngine::numTargets; ++t)
        engine->paramInput (t, targetParam[t]->load (std::memory_order_relaxed));
    // v1.18.110 : MIDI qui s'arrête dans Octopus (voir processBlock)
    {
        std::array<bool, 128> used {};
        for (int t = 0; t < OctopusEngine::numTargets; ++t) { const int c = engine->ccOf (t); if (juce::isPositiveAndBelow (c, 128)) used[(size_t) c] = true; }
        for (int c = 0; c < 128; ++c) eatCc[(size_t) c].store (used[(size_t) c], std::memory_order_relaxed);
        eatAllCc.store (engine->learnTarget >= 0, std::memory_order_relaxed);
        eatPc.store (engine->programChange, std::memory_order_relaxed);
    }

    engine->tick();
    updateChroma();
    syncTunerThread();
   #if ! OCTOPUS_DEMO_ONLY
    // v1.18.139 : bouton « Pédales » de la fenêtre MIDI de REAPER, installé au premier lancement (~3 s après l'ouverture)
    if (! midiButtonDone && bridge != nullptr && ++midiButtonTick > 90 && bridge->ready())
    {
        midiButtonDone = true;
        ChainHost::MidiButton b;
        b.script = juce::String (juce::CharPointer_UTF8 (BinaryData::NH_Pedales_CC_lua), (size_t) BinaryData::NH_Pedales_CC_luaSize);
        b.icon100.append (BinaryData::nh_pedales_cc_png, (size_t) BinaryData::nh_pedales_cc_pngSize);
        b.icon150.append (BinaryData::nh_pedales_cc_150_png, (size_t) BinaryData::nh_pedales_cc_150_pngSize);
        b.icon200.append (BinaryData::nh_pedales_cc_200_png, (size_t) BinaryData::nh_pedales_cc_200_pngSize);
        if (const auto m = bridge->installMidiButton (b); m.isNotEmpty()) engine->say (m, 12000.0);
    }
   #endif
    if (++libTick % 15 == 0) syncLibrary();                 // 2 fois par seconde
}

juce::File OctopusProcessor::libraryFile()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile (nhd::folderName()).getChildFile ("Octopus").getChildFile ("banks.octobank");
}

static juce::ValueTree readBanks (const juce::File& f)
{
    juce::MemoryBlock mb;
    if (! f.loadFileAsData (mb) || mb.getSize() < 8) return {};
    juce::MemoryInputStream mi (mb, false);
    juce::GZIPDecompressorInputStream gz (mi);
    auto t = juce::ValueTree::readFromStream (gz);
    return t.hasType ("OCTOPUS_BANKS") ? t : juce::ValueTree();
}

static juce::MemoryBlock binOf (const juce::ValueTree& t)              // v1.18.112 : forme binaire (rapide), sert aussi à comparer
{
    juce::MemoryBlock mb;
    { juce::MemoryOutputStream mo (mb, false); t.writeToStream (mo); }
    return mb;
}

static bool writeBin (const juce::File& f, const juce::MemoryBlock& bin)
{
    juce::MemoryBlock mb;
    {
        juce::MemoryOutputStream mo (mb, false);
        juce::GZIPCompressorOutputStream gz (mo, 6);
        gz.write (bin.getData(), bin.getSize());
    }
    f.getParentDirectory().createDirectory();
    juce::TemporaryFile tmp (f);                                     // écriture complète puis remplacement : jamais de fichier à moitié écrit
    return tmp.getFile().replaceWithData (mb.getData(), mb.getSize()) && tmp.overwriteTargetFileWithTemporary();
}

static bool writeBanks (const juce::File& f, const juce::ValueTree& t) { return writeBin (f, binOf (t)); }

// v1.18.145 : état rendu par REAPER. À l'ouverture d'un projet, la bibliothèque commune est relue juste après
// (syncLibrary). En cours de session (Ctrl+Z dans REAPER...), l'état date d'avant : ses presets aussi. Les presets
// enregistrés depuis en étaient perdus, puis effacés de la bibliothèque au prochain SAVE. La bibliothèque fait foi.
void OctopusProcessor::takeState (const juce::ValueTree& t)
{
    juce::MemoryBlock keep;
    if (libInit) keep = banksDirty ? binOf (engine->banksTree()) : libBin;
    engine->fromTree (t);
    if (keep.getSize() > 0)
        if (const auto lib = juce::ValueTree::readFromData (keep.getData(), keep.getSize()); lib.hasType ("OCTOPUS_BANKS"))
            engine->replacePresets (lib);
    storeEngineState();
}

// copie datée des presets actuels dans Backups (avant un import qui les remplace tous)
bool OctopusProcessor::backupBanks (const juce::String& why)
{
    const auto dir = libraryFile().getParentDirectory().getChildFile ("Backups");
    dir.createDirectory();
    return writeBanks (dir.getChildFile (juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + " " + why + ".octobank"), engine->banksTree());
}

// écriture hors du thread de l'interface ; une copie par jour de l'ancienne bibliothèque (Backups, les 10 dernières)
void OctopusProcessor::saveLibrary (const juce::File& f, juce::MemoryBlock bin)
{
    const auto day = juce::Time::getCurrentTime().formatted ("%Y-%m-%d");
    const bool backup = day != libBackupDay;
    libBackupDay = day;
    libWriting = true;
    auto alive = libAlive;
    libPool.addJob ([this, f, bin = std::move (bin), alive, backup, day]
    {
        if (backup && f.existsAsFile())
        {
            const auto dir = f.getParentDirectory().getChildFile ("Backups");
            const auto dst = dir.getChildFile (day + " banks.octobank");
            if (! dst.existsAsFile()) { dir.createDirectory(); f.copyFileTo (dst); }
            auto old = dir.findChildFiles (juce::File::findFiles, false, "????-??-?? banks.octobank");
            old.sort();
            for (int i = 0; i < old.size() - 10; ++i) old.getReference (i).deleteFile();
        }
        writeBin (f, bin);
        const auto t = f.getLastModificationTime();
        juce::MessageManager::callAsync ([this, t, alive] { if (*alive) { libSeen = t; libWriting = false; } });
    });
}

void OctopusProcessor::syncLibrary()
{
    const auto f = libraryFile();
    if (libWriting.load()) return;                                   // v1.18.112 : écriture en cours (thread à part)
    if (! libInit)
    {
        const auto mine = engine->banksTree();
        if (f.existsAsFile())
        {
            const auto lib = readBanks (f);
            // v1.18.145 : fichier présent mais illisible (occupé par un autre programme, copie en cours) : nouvel essai deux fois
            // par seconde pendant 10 s. Vraiment abîmé : mis de côté dans Backups. Avant, il était tout de suite remplacé par
            // les presets du projet ouvert.
            if (! lib.isValid())
            {
                if (++libUnreadable < 20) return;
                const auto dir = f.getParentDirectory().getChildFile ("Backups");
                dir.createDirectory();
                const auto dst = dir.getChildFile (juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + " unreadable.octobank");
                if (! f.moveFileTo (dst)) { libUnreadable = 0; return; }
                engine->say ("Presets library unreadable : kept in Backups, presets taken from this project", 9000.0);
            }
            libInit = true;
            if (lib.isValid())
            {
                // v1.18.112 : le projet ne garde plus l'état des plugins (seule la bibliothèque l'a) : on compare sans lui
                auto noStates = [] (juce::ValueTree t)
                {
                    t = t.createCopy();
                    for (auto pr : t) for (auto fxT : pr) { fxT.removeProperty ("state", nullptr); fxT.removeProperty ("params", nullptr); }
                    return binOf (t);
                };
                const bool differ = noStates (mine) != noStates (lib);
                if (differ && mine.getNumChildren() > 0)            // presets de ce projet gardés en copie avant d'être remplacés
                    writeBanks (f.getParentDirectory().getChildFile ("Backups")
                                 .getChildFile (juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + " project.octobank"), mine);
                engine->replacePresets (lib);                        // même quand seuls les états diffèrent : on les reprend
                libBin = binOf (lib); libSeen = f.getLastModificationTime();
                banksDirty = ! lib.hasProperty ("fsColour0");            // v1.18.104 : couleurs A-F ajoutées à une ancienne bibliothèque
                return;
            }
        }
        libInit = true;
        libBin = binOf (mine);
        writeBin (f, libBin);                                    // première fois : la bibliothèque part des presets de ce projet
        libSeen = f.getLastModificationTime(); banksDirty = false;
        return;
    }
    // un autre Octopus a modifié la bibliothèque : on la relit
    if (f.existsAsFile() && f.getLastModificationTime() != libSeen)
    {
        libSeen = f.getLastModificationTime();
        const auto lib = readBanks (f);
        if (lib.isValid())
        {
            auto lb = binOf (lib);
            if (lb != libBin) { libBin = std::move (lb); engine->replacePresets (lib); banksDirty = false; return; }
        }
    }
    if (! banksDirty) return;
    banksDirty = false;
    auto mb = binOf (engine->banksTree());                       // rapide (binaire) ; compression et écriture à part
    if (mb == libBin) return;
    libBin = mb;
    if (host != nullptr) host->markDirty();                      // REAPER proposera d'enregistrer le projet
    // v1.18.112 : compression (plusieurs Mo avec l'état des plugins) et écriture sur le disque hors du thread de
    // l'interface : plus d'à-coup à l'écran ni sur les footswitchs quand un preset est enregistré
    saveLibrary (f, std::move (mb));
}

void OctopusProcessor::storeEngineState()
{
    auto t = engine->toTree();
    const juce::ScopedLock sl (stateLock);
    engineState = t;
    ++engineGen;
}

juce::AudioProcessorEditor* OctopusProcessor::createEditor()
{
    return new OctopusEditor (*this);
}

// état : paramètres (dont le jeton) + banks / presets / footswitchs / MIDI, compressé
void OctopusProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    // clé de tout ce qui entre dans l'état (petit) ; les presets, eux, sont représentés par leur numéro de génération
    juce::String key;
    {
        const juce::ScopedLock sl (stateLock);
        key << engineGen << "|" << uiScaleIdx.load() << "|" << uiWidth.load() << "|" << overrideKey << "|" << overrideName << "|"
            << juce::String (tuna::notesToString (overrideNotes)) << "|" << innerMode << "|" << innerRef << "|" << semiIdx.load() << "|"
            << apvts.copyState().toXmlString();
        if (key == stateKey && stateBlob.getSize() > 0) { dest = stateBlob; return; }
    }
    juce::ValueTree root ("OctopusState");
    root.setProperty ("version", 1, nullptr);
    root.setProperty ("uiSize", uiScaleIdx.load(), nullptr);
    root.setProperty ("uiWidth", uiWidth.load(), nullptr);
    {
        const juce::ScopedLock sl (stateLock);
        root.setProperty ("tuningKey", overrideKey, nullptr);
        root.setProperty ("tuningName", overrideName, nullptr);
        root.setProperty ("tuningNotes", juce::String (tuna::notesToString (overrideNotes)), nullptr);
        root.setProperty ("tunerMode", innerMode, nullptr);
        root.setProperty ("tunerRef", innerRef, nullptr);
    }
    root.setProperty ("semiPreset", semiIdx.load(), nullptr);
    root.appendChild (apvts.copyState(), nullptr);
    {
        const juce::ScopedLock sl (stateLock);
        if (engineState.isValid()) root.appendChild (engineState.createCopy(), nullptr);
    }
    {
        juce::MemoryOutputStream out (dest, false);
        out.writeInt (0x3154434f);                                   // "OCT1"
        juce::GZIPCompressorOutputStream gz (out, 6);
        root.writeToStream (gz);
    }
    const juce::ScopedLock sl (stateLock);
    stateBlob = dest; stateKey = key;
}

void OctopusProcessor::setStateInformation (const void* data, int size)
{
    if (data == nullptr || size < 8) return;
    juce::MemoryInputStream in (data, (size_t) size, false);
    if (in.readInt() != 0x3154434f) return;
    juce::GZIPDecompressorInputStream gz (in);
    const auto root = juce::ValueTree::readFromStream (gz);
    if (! root.hasType ("OctopusState")) return;
    uiWidth = juce::jlimit (0, 16384, (int) root.getProperty ("uiWidth", 0));
    if (root.hasProperty ("uiSize")) uiScaleIdx = juce::jlimit (-1, 3, (int) root.getProperty ("uiSize", -1));
    else { const int old = (int) root.getProperty ("uiScale", -1); uiScaleIdx = old == 1 ? 2 : old == 2 ? 3 : -1; }   // états 1.1.x
    uiWidth = 0; uiScaleIdx = -1;   // NINEHANDS_SIZE_SESSION : la fenetre rouvre a la taille par defaut d'Octopus (taille de l'instance gardee pendant la session seulement)
    {
        const juce::ScopedLock sl (stateLock);
        overrideKey = root["tuningKey"].toString();
        overrideName = root["tuningName"].toString();
        overrideNotes = tuna::parseNotes (root["tuningNotes"].toString().toStdString());
        if (overrideNotes.empty()) overrideKey = {};
        innerMode = juce::jlimit (0, 2, (int) root.getProperty ("tunerMode", 0));
        innerRef = juce::jlimit (430, 450, (int) root.getProperty ("tunerRef", 440));
    }
    semiIdx = 0;                                                         // v1.18.121 : Semitones retiré (aucune transposition)
    const auto params = root.getChildWithName (apvts.state.getType());
    if (params.isValid()) apvts.replaceState (params);
    const auto eng = root.getChildWithName ("OCTOPUS");
    if (! eng.isValid()) return;
    if (juce::MessageManager::existsAndIsCurrentThread()) takeState (eng);
    else
    {
        const juce::ScopedLock sl (stateLock);
        pendingEngineState = eng.createCopy();
        engineState = eng.createCopy();
        ++engineGen;
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new OctopusProcessor();
}
