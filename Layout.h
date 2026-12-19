#pragma once
#include <juce_graphics/juce_graphics.h>
#include "ChassisMarks.h"

// Repère de la pédale OCTOPUS : 1249 x 934 unités (plan du cadre fourni le 07/11/2026, tools/make_frame.py),
// images en 2x. Le boîtier, la lunette et les logos sont dans background.png ; le plugin y dessine l'écran, les footswitchs inox,
// le logo OCTOPUS, les lettres A-D et les anneaux lumineux.
namespace OctoLayout
{
    constexpr int kW = 1249, kH = 934;
    // tailles de fenêtre (largeur en pixels) : 50 %, 60 % (taille standard), 75 %, 100 % ;
    // la taille par défaut se choisit dans le menu (réglage commun à toutes les instances, 60 % au départ)
    constexpr int kNumSizes = 4;
    const int kWidths[kNumSizes] = { 828, 993, 1241, 1655 };
    const char* const kSizeNames[kNumSizes] = { "50 %", "60 %", "75 %", "100 %" };
    constexpr int kStandardSize = 1, kMinW = 993, kMaxW = 1700;

    // écran : repère local de 1064 x 651 unités, affiché dans la vitre du cadre (1177 x 720, plan du 07/11/2026) avec le facteur kG
    constexpr float kScreenH = 651.0f;
    // v1.18.125 : écran du boîtier livré le 19/12/2026 (design/handoff_v1, tools/make_chassis.py) : coins vifs
    constexpr float kG = ChassisMarks::kGlassW / 1064.0f;
    const juce::Rectangle<float> glass { ChassisMarks::kGlassX, ChassisMarks::kGlassY, ChassisMarks::kGlassW, ChassisMarks::kGlassH };
    constexpr float glassRadius = 0.0f;
    constexpr float kAssetPx = 3310.0f / 1249.0f;              // background.png et footswitchs : pixels par unité du rendu livré

    // footswitchs inox vus de dessus (sprite fs_off.png de make_art.py, écrou de 80 entre plats, un plat en haut),
    // posés à la place de ceux de la photo (effacés par make_frame.py)
    constexpr float fsY = ChassisMarks::kFsY;
    const float fsX[4] = { ChassisMarks::kFsX[0], ChassisMarks::kFsX[1], ChassisMarks::kFsX[2], ChassisMarks::kFsX[3] };
    const float capX[4] = { fsX[0], fsX[1], fsX[2], fsX[3] };  // bouton qui s'enfonce (centré sur l'écrou)
    const float capY[4] = { fsY, fsY, fsY, fsY };
    constexpr float capR = 31.4f;                               // bouton + son liseré, jusqu'à la gorge (rendu livré : 83 px)
    inline juce::Rectangle<float> fsSpriteRect (int f) { return { ChassisMarks::kFsSprX0[f], ChassisMarks::kFsSprY0, ChassisMarks::kFsSprW, ChassisMarks::kFsSprH }; }
    constexpr bool drawFsSprite = true;
    constexpr float fsSprite = 125.0f;                          // côté du sprite footswitch (ombre comprise, zone à redessiner)
    constexpr float fsRadius = 44.0f;                           // zone cliquable (cercle)
    // lettres A-D (à la place de celles gravées sur la photo) : centre et hauteur de police
    // v1.18.125 : centres de l'encre des lettres du boîtier livré (ChassisMarks::kLetter)
    const float ledXs[4] = { 199.814f, 483.010f, 765.744f, 1049.052f };
    constexpr float ledY = 811.95f, ledDx = 0.0f, letterFont = 20.0f;   // à mi-chemin entre la lèvre de la lunette (799) et le haut de l'écrou (827)
    constexpr float ledR = 9.0f;
    // logos OCTOPUS et NINE HANDS | DSP : dans background.png (make_frame.py) ; l'ancien logo dessiné par le plugin n'est plus affiché
    constexpr bool drawLogo = false;
    // ancien logo OCTOPUS (dessiné par le plugin, net à toutes les tailles) : à la place de celui de la photo, bord droit à 1200
    // (comme sur le visuel), 62 de haut, centré à 53 ; dessin 1704 x 446 dans une image 1768 x 510
    constexpr float logoH = 62.0f, logoW = logoH * 1704.0f / 446.0f, logoRight = 1191.0f, logoCy = 53.0f;
    constexpr float logoPad = logoH * 32.0f / 446.0f;
    // anneau lumineux dans le footswitch, dans la gorge autour du bouton qui s'enfonce (comme la Phase 90),
    // même rayon que le diffuseur gris du sprite (make_art.py : RING_R0, RING_R1 = 27.4, 29.5)
    // gorge sombre de l'écrou photographié : rayon 33,2
    // v1.18.125 : gorge noire du footswitch livré entre 85 et 89 px du centre (rayon 32,8 unités)
    const float ringCx[4] = { fsX[0], fsX[1], fsX[2], fsX[3] };
    const float ringCy[4] = { fsY, fsY, fsY, fsY };
    const float ringRx[4] = { 32.8f, 32.8f, 32.8f, 32.8f };
    const float ringRy[4] = { 32.8f, 32.8f, 32.8f, 32.8f };
    constexpr float ringW = 1.9f;
}
