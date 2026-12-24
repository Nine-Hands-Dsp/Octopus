#pragma once
#include "PluginProcessor.h"
#include "WindowMinSize.h"

class PedalView;

class OctopusEditor : public juce::AudioProcessorEditor
{
public:
    explicit OctopusEditor (OctopusProcessor&);
    ~OctopusEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void parentHierarchyChanged() override;
    void visibilityChanged() override;
    int  getScaleIndex() const;          // 0..3 = 50 / 60 / 75 / 100 % (-1 = taille libre)
    void setScaleIndex (int idx);        // -1 = taille par défaut (réglage commun, 60 % au départ)
    OctopusProcessor& getProc() noexcept { return proc; }

    // outil de rendu / tests : ouvre une fenêtre de l'écran (0 = aucune, 1 = ajout d'effet, 2 = paramètres, 3 = banks, 4 = presets du plugin)
    juce::Rectangle<int> pedalArea() const;   // zone d'Octopus dans la fenêtre (taille choisie, centrée en plein écran)
    int chosenWidth() const;                  // largeur de la taille choisie (Plugin size)
    void showScreen (int which, int arg = 0);
    void screenSearch (const juce::String& text, int chip);
    void screenPick (int visibleIndex);
    void screenFavourite (int visibleIndex);   // étoile des favoris d'une ligne du navigateur
    void screenParamsMidi();
    juce::String screenParamName (int cell);
    double screenParam (int op, int cell, float at = 0.0f);       // tests du panneau des réglages : page, appui, pas, relâchement
    bool testBlockClicks (int slot, const juce::Array<double>& downUpMs, double waitMs);
    void screenHover (juce::Point<float> screenUnits);
    int screenScrollbarDrag (float fromY, float toY, bool release);   // tests : glisser la barre de défilement (renvoie la 1re ligne visible)
    // presets utilisateur du plugin affiché (0 = saisie du nom, 1 = enregistrer sous ce nom, 2 = charger le n-ième, 3 = tout effacer) ; renvoie leur nombre
    int  screenUserPreset (int op, const juce::String& arg);
    void screenTuningMenu();             // ouvre le menu des accordages de CHROMA
    juce::Image menuPreview (int footswitch);   // menu clic droit du footswitch, ouvert sur STOMP (grille des blocs)

private:
    friend class PedalView;              // son timer surveille le moteur de rendu (anti-gel v2)
    void useSoftwareRenderer();
    void checkRenderer();
    void resetRenderer();
    void* lastPeer = nullptr;
    double lastRendererCheckMs = 0.0;
    bool fillTried = false;              // une seule demande de place par agrandissement (pas de boucle avec l'hôte)
    bool fillingHost = false;            // la fenêtre du DAW est agrandie : Octopus en remplit toute la place libre
    juce::Point<int> preFillSize, lastClamp;        // taille d'avant le plein écran, reprise au retour
    int maxW = 16384, maxH = 16384;      // taille maximale : l'écran où se trouve Octopus
    void updateScreenLimits();
    void setFreeSize (int w);            // largeur libre, proportions gardées, entre 60 % et l'écran
    wiga::WindowMinSize hostLock;        // fenetre du DAW : jamais sous 60 %, jamais au-dela de la taille maximale
    void trackHostWindow();
    OctopusProcessor& proc;
    std::unique_ptr<PedalView> view;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OctopusEditor)
};
