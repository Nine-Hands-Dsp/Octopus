// Captures de la notice (tools/manual.py) : écrans réels d'Octopus sur une chaîne simulée.
// Usage : OctopusNotice <dossier de sortie>
#include <juce_audio_utils/juce_audio_utils.h>
#include "ChainHost.h"
#include "OctoSettings.h"
#include "Routing.h"
#include <array>
#include <map>
#include <set>
#define private public              // le mode « presets pré-chargés » n'existe pas hors de REAPER : STUDIO est montré éteint, comme chez l'utilisateur
#include "OctopusEngine.h"
#undef private
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ColourPicker.h"
using namespace juce;

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    const File out (File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "."));
    out.createDirectory();
    OctopusProcessor proc;
    proc.setPlayConfigDetails (2, 2, 48000.0, 256); proc.prepareToPlay (48000.0, 256);
    auto& e = proc.getEngine();
    e.refreshNow();
    std::unique_ptr<AudioProcessorEditor> edp (proc.createEditor());
    auto* ed = static_cast<OctopusEditor*> (edp.get());
    ed->sizeKeeper.handle (NineHandsSize::idSize + 2);                                              // 100 % : 1655 x 1238, capturé en 2x
    auto pump = [] (int n) { for (int i = 0; i < n; ++i) MessageManager::getInstance()->runDispatchLoopUntil (33); };
    auto png = [&] (const Image& im, const String& n) { auto f = out.getChildFile (n + ".png"); f.deleteFile(); FileOutputStream os (f); PNGImageFormat().writeImageToStream (im, os); std::printf ("%s %d x %d\n", n.toRawUTF8(), im.getWidth(), im.getHeight()); };
    auto shot = [&] (const String& n, bool keepMessage = false)
    {
        pump (14);
        if (! keepMessage) e.say ({}, 0.0);
        const bool was = e.preload; e.preload = true;
        ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        auto im = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        e.preload = was;
        png (im, n);
    };
    auto idx = [&] (const char* n) { for (int c : e.blocks()) if (e.chain().getReference (c).name.contains (n)) return c; return -1; };
    pump (40);

    const char* names[] = { "Clean Ambient", "Crunch", "Lead", "Doom Drop G", "Wah Funk" };
    e.setEnabled (idx ("Crycat"), false);
    for (int i = 0; i < 5; ++i) { e.save (i); e.rename (i, names[i]); }
    for (int i : { 6, 7, 8, 12, 13, 14, 15 }) { e.setMode (i == 7 || i == 13 || i == 14 ? OctopusEngine::stompMode : OctopusEngine::presetMode); e.save (i); }
    for (int i : { 1, 3 }) { e.setMode (OctopusEngine::stompMode); e.load (i); e.save (i); }
    e.setMode (OctopusEngine::presetMode);
    e.setBankName (0, "Concert"); e.setBankName (1, "Studio"); e.setBankName (2, CharPointer_UTF8 ("R\xc3\xa9p\xc3\xa9tition"));
    e.setLevel (1, -3.5); e.setLevel (2, 2.0); e.setLevel (4, 1.5);
    e.load (0);
    shot ("preset");

    // STOMP
    for (int f = 0; f < 6; ++f) e.clearAssign (f);
    e.toggleAssign (0, e.chain().getReference (idx ("Doorn")).guid);
    e.toggleAssign (1, e.chain().getReference (idx ("Wharry")).guid); e.toggleAssign (1, e.chain().getReference (idx ("Small Tone")).guid);
    e.toggleAssign (2, e.chain().getReference (idx ("Echoflex")).guid); e.toggleAssign (2, e.chain().getReference (idx ("Holyverb")).guid);
    e.toggleAssign (3, "tap");
    e.toggleAssign (4, e.chain().getReference (idx ("Crycat")).guid);
    e.setMode (OctopusEngine::stompMode); e.save (0);
    shot ("stomp");
    png (ed->menuPreview (2), "menu_stomp");

    // SCENE
    e.setMode (OctopusEngine::sceneMode); e.renameScene (0, "Couplet");
    e.setEnabled (idx ("Small Tone"), true); e.setParamByHand (idx ("Echoflex"), 3, 0.6); e.saveScene (1); e.renameScene (1, "Refrain");
    e.setEnabled (idx ("Crycat"), true); e.setEnabled (idx ("Holyverb"), true); e.setParamByHand (idx ("Doorn"), 1, 0.8); e.saveScene (2); e.renameScene (2, "Solo"); e.setSceneLevel (2, 3.0);
    e.saveScene (3); e.renameScene (3, "Pont"); e.press (2);
    shot ("scene");
    png (ed->menuPreview (2), "menu_scene");
    e.press (0);

    // BANKS
    e.setMode (OctopusEngine::presetMode);
    ed->showScreen (3); shot ("banks"); ed->showScreen (0);

    // réglages d'un effet, pédale d'expression
    {
        const int i = idx ("Echoflex");
        ed->showScreen (2, i);
        e.setExpInverted (false);
        e.learnExp (i, 3); for (int v : { 5, 20, 60, 90, 110, 118 }) e.midiCc (1, 11, v);
        e.setExpRange (e.chain().getReference (i).guid, 3, 0.2f, 0.75f);
        e.midiCc (1, 11, 70);
        shot ("params");
        png (ed->menuPreview (403), "menu_param");
        e.clearExp (e.chain().getReference (i).guid, 3); e.setExpInverted (true);
        ed->showScreen (4, i); shot ("plugin_presets"); ed->showScreen (0);
    }
    e.load (0, true);
    png (ed->menuPreview (100 + e.blockOf (e.chain().getReference (idx ("Ampire")).guid)), "menu_block");
    png (ed->menuPreview (301), "menu_midi");
    png (ed->menuPreview (302), "menu_size");

    // ajout d'effets
    ed->showScreen (1, 5); ed->screenSearch ({}, 2);
    ed->screenFavourite (0); ed->screenFavourite (5);
    ed->screenPick (5); ed->screenPick (1); ed->screenPick (9);
    shot ("add"); ed->showScreen (0);
    OctoSettings::setFavourites ({});

    // nuancier d'un footswitch
    ed->showScreen (6, 2); pump (8); shot ("colour");
    for (auto* c : ed->getChildren()) if (auto* l = dynamic_cast<OctoPickerLayer*> (c)) l->dismiss();
    pump (8);

    // voies parallèles
    ed->showScreen (0); e.setBank (0);
    {
        e.load (6); e.rename (6, "Deux Amplis");
        const int amp = idx ("Ampire");
        if (e.split (amp))
        {
            e.addFx ({ "VST3: Anode (Nine Hands DSP)", "" }, e.laneEndBlock (0, 1));
            e.setMix (0, 1, Routing::mixLevel, -4.5); e.setMix (0, 0, Routing::mixPan, -30.0); e.setMix (0, 1, Routing::mixPan, 30.0); e.setMix (0, 1, Routing::mixPhase, 1.0);
            e.save (6);
            shot ("split");
            ed->showScreen (15, 0); shot ("mixer"); ed->showScreen (15, -1);
        }
        e.load (0);
    }

    // accordeur intégré
    {
        double ph = 0;
        auto play = [&] (double hz, double secs, bool chord)
        {
            AudioBuffer<float> b (2, 256); MidiBuffer m;
            static double p6[6] {};
            const double f6[6] = { 82.41, 110.0 * 1.0035, 146.83, 196.0 * 0.9975, 246.94, 329.63 };
            for (int blk = 0; blk < (int) (secs * 48000 / 256); ++blk)
            {
                for (int i = 0; i < 256; ++i)
                {
                    double v = 0.0;
                    if (! chord) { v = 0.3 * std::sin (ph) + 0.15 * std::sin (2 * ph) + 0.08 * std::sin (3 * ph); ph += MathConstants<double>::twoPi * hz / 48000.0; }
                    else for (int s = 0; s < 6; ++s) { v += 0.07 * std::sin (p6[s]) + 0.03 * std::sin (2 * p6[s]); p6[s] += MathConstants<double>::twoPi * f6[s] / 48000.0; }
                    b.setSample (0, i, (float) v); b.setSample (1, i, (float) v);
                }
                proc.processBlock (b, m);
                if (blk % 8 == 0) MessageManager::getInstance()->runDispatchLoopUntil (5);
            }
        };
        proc.toggleInternalTuner(); pump (10);
        play (82.41 * std::pow (2.0, 5.0 / 1200.0), 2.0, false);
        {   // sans pause : la note tient à l'écran
            const bool was = e.preload; e.preload = true; png (ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f), "tuner_mono"); e.preload = was;
        }
        for (int k = 0; k < 3 && proc.chroma().mode != 1; ++k) proc.chromaNextMode();
        pump (10); play (0, 2.5, true);
        png (ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f), "tuner_poly");
        proc.toggleInternalTuner(); pump (5);
    }
    edp.reset();
    return 0;
}
