#include "PluginProcessor.h"
#include "OctoSettings.h"
#include "PluginEditor.h"
#include "NineHandsFolder.h"
#if ! OCTOPUS_DEMO_ONLY
 #include "ReaperBridge.h"
#endif

const char* const OctopusProcessor::kTargetIds[OctopusEngine::numTargets] = { "fsA", "fsB", "fsC", "fsD", "bankDown", "bankUp", "mode", "tuner", "fsE", "fsF" };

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
    host = std::make_unique<DemoChainHost>();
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
    engine->reserveOn = OctoSettings::pluginReserve();        // v1.18.112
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
    engine->semiApply = [this] (int i) { setSemitonesPreset (i); };
    engine->onSendCc = [this] (int cc)
    {
        const auto w = outFifo.write (1);
        if (w.blockSize1 > 0) outCc[(size_t) w.startIndex1] = (juce::uint8) juce::jlimit (0, 127, cc);
        else if (w.blockSize2 > 0) outCc[(size_t) w.startIndex2] = (juce::uint8) juce::jlimit (0, 127, cc);
    };
    storeEngineState();
    startTimerHz (30);
}

OctopusProcessor::~OctopusProcessor()
{
    stopTimer();
    cancelPendingUpdate();
    *libAlive = false;
    libPool.removeAllJobs (false, 10000);                // écriture de la bibliothèque en cours : on la laisse finir
    analysis.stopThread (2000);
}

void OctopusProcessor::prepareToPlay (double sr, int block)
{
    const bool running = analysis.isThreadRunning();
    analysis.stopThread (2000);
    sampleRate = sr > 0 ? sr : 48000.0;
    passMidi.ensureSize (8192);                         // v1.18.110 : pas d'allocation dans le thread audio
    // Semitones : pas de latence annoncée (comme la pédale, le son transposé s'entend en direct)
    const int nch = juce::jlimit (1, 2, getTotalNumOutputChannels());
    shifter.prepare (sampleRate, nch);
    const int maxBlock = juce::jmax (256, block);
    semiDry.setSize (2, maxBlock, false, true, false);
    semiWet.setSize (2, maxBlock, false, true, false);
    semiLast = 9999;
    const auto& sp = semi::get (semiIdx.load());
    gPass = sp.semis == 0 ? 1.0f : 0.0f;
    gMixOn = sp.mixOn ? 1.0f : 0.0f;
    mixSm = sp.mix * 0.01f;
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
        if (ready == 0) { wait (5); continue; }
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
    i = juce::jlimit (0, semi::kCount - 1, i);
    if (i == semiIdx.load()) return;
    semiIdx = i;
    const auto& p = semi::get (i);
    engine->say ("Semitones : " + juce::String (p.name) + "  (" + (p.semis > 0 ? "+" : "") + juce::String (p.semis) + ")");
    storeEngineState();
}

// l'accordeur écoute quand un écran d'accordeur est affiché ou qu'une fenêtre est ouverte (mini CHROMA de l'en-tête)
void OctopusProcessor::syncTunerThread()
{
    const bool want = chromaState.on || miniTunerUsers.load() > 0;
    if (want == tunerOn.load()) return;
    if (want) { tunerFifo.reset(); tunerOn = true; analysis.startThread (juce::Thread::Priority::low); }
    else { tunerOn = false; analysis.stopThread (500); }
}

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

    // Semitones : transposition en entrée (après la lecture de l'accordeur, qui mesure la guitare telle qu'elle est jouée)
    {
        const int nOut = juce::jmin (2, getTotalNumOutputChannels()), nIn = getTotalNumInputChannels();
        if (nIn == 1 && nOut == 2) buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());
        const auto& sp = semi::get (semiIdx.load (std::memory_order_relaxed));
        if (sp.semis != semiLast) { shifter.setRatio (std::pow (2.0, sp.semis / 12.0)); semiLast = sp.semis; }
        const float tPass = sp.semis == 0 ? 1.0f : 0.0f, tMixOn = sp.mixOn ? 1.0f : 0.0f, tMix = sp.mix * 0.01f;
        const float kSm = 1.0f - std::exp (-1.0f / (0.012f * (float) sampleRate));
        const int ch = juce::jmax (1, nOut);
        for (int start = 0, total = buffer.getNumSamples(); start < total;)
        {
            const int m = juce::jmin (total - start, semiDry.getNumSamples());
            for (int c = 0; c < ch; ++c) { semiDry.copyFrom (c, 0, buffer, c, start, m); semiWet.copyFrom (c, 0, buffer, c, start, m); }
            float* wp[2] = { semiWet.getWritePointer (0), semiWet.getWritePointer (ch > 1 ? 1 : 0) };
            shifter.process (wp, ch, m);
            for (int i = 0; i < m; ++i)
            {
                gPass += (tPass - gPass) * kSm;
                gMixOn += (tMixOn - gMixOn) * kSm;
                mixSm += (tMix - mixSm) * kSm;
                const float mm = juce::jlimit (0.0f, 1.0f, mixSm) * 1.5707963f;
                const float dryG = gMixOn * std::cos (mm), wetG = (1.0f - gMixOn) + gMixOn * std::sin (mm);
                for (int c = 0; c < ch; ++c)
                {
                    const float d = semiDry.getSample (c, i);
                    const float w = gPass * d + (1.0f - gPass) * semiWet.getSample (c, i);
                    buffer.setSample (c, start + i, dryG * d + wetG * w);
                }
            }
            start += m;
        }
    }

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
    for (const auto m : midi)
    {
        const auto msg = m.getMessage();
        const double at = blockMs + 1000.0 * (double) m.samplePosition / sampleRate;
        MidiEv ev {};
        if (msg.isController())         ev = { 0, (juce::uint8) msg.getChannel(), (juce::uint8) msg.getControllerNumber(), (juce::uint8) msg.getControllerValue(), at };
        else if (msg.isProgramChange()) ev = { 1, (juce::uint8) msg.getChannel(), (juce::uint8) msg.getProgramChangeNumber(), 0, at };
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
            const auto msg = m.getMessage();
            const bool eat = (msg.isProgramChange() && eatPc.load (std::memory_order_relaxed))
                          || (msg.isController() && (eatAllCc.load (std::memory_order_relaxed)
                                                     || eatCc[(size_t) (msg.getControllerNumber() & 127)].load (std::memory_order_relaxed)));
            if (eat) eaten = true; else passMidi.addEvent (msg, m.samplePosition);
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
        if (pending.isValid()) { engine->fromTree (pending); storeEngineState(); }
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

void OctopusProcessor::syncLibrary()
{
    const auto f = libraryFile();
    if (libWriting.load()) return;                                   // v1.18.112 : écriture en cours (thread à part)
    if (! libInit)
    {
        libInit = true;
        const auto mine = engine->banksTree();
        if (f.existsAsFile())
        {
            const auto lib = readBanks (f);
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
    libWriting = true;
    auto alive = libAlive;
    libPool.addJob ([this, f, mb = std::move (mb), alive]
    {
        writeBin (f, mb);
        const auto t = f.getLastModificationTime();
        juce::MessageManager::callAsync ([this, t, alive] { if (*alive) { libSeen = t; libWriting = false; } });
    });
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
    semiIdx = juce::jlimit (0, semi::kCount - 1, (int) root.getProperty ("semiPreset", 0));
    const auto params = root.getChildWithName (apvts.state.getType());
    if (params.isValid()) apvts.replaceState (params);
    const auto eng = root.getChildWithName ("OCTOPUS");
    if (! eng.isValid()) return;
    if (juce::MessageManager::existsAndIsCurrentThread())
    {
        engine->fromTree (eng);
        storeEngineState();
    }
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
