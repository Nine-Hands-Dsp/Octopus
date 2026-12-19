# Octopus – design statique du VST (livraison)

Rendu statique 3310 × 2476 px (RGBA, sRGB), lumière à 45° depuis le haut gauche, fond transparent
uniquement dans les 4 coins arrondis.

## Contenu
- `Octopus_Chassis_FINAL_3310x2476.png` : rendu final complet (tout fusionné).
- `layers/` : mêmes dimensions, à empiler dans cet ordre (mode normal, alpha non prémultiplié) :
  1. `01_chassis_screen.png` : boîtier texturé, bevels, découpe noire de 3 px, écran noir 000000
  2. `02_silkscreen.png` : sérigraphie blanche (logos, graphismes du bas, lettres A–D)
  3. `03_footswitches_with_shadows.png` : footswitchs + ombre portée + occlusion
- `footswitch_button_sprite.png` : bouton seul (sans ombre), à l'échelle exacte du rendu, pour les états/animations.
- `manifest.json` : coordonnées (écran, découpe, bevels, centres et sprites des 4 footswitchs, lettres, calques).

## Zone écran (où dessiner l'interface)
x = 95, y = 177,87, largeur = 3120, hauteur = 1910 (coins vifs, noir pur).
Le bevel interne et l'anneau noir de 3 px l'entourent : l'UI doit rester dans ce rectangle.

## Footswitchs
Centres hexagones : A (530 ; 2301,45), B (1280 ; 2301,45), C (2030 ; 2301,45), D (2780 ; 2301,45).
Coordonnées exactes du coin haut gauche du sprite dans `manifest.json`.

## Remarques
- Les mockups SVG ont un viewBox de hauteur 2486,68 ; le boîtier et ce rendu font 2476 px.
- Les textes sont déjà « cuits » en sérigraphie : aucune police n'est nécessaire à l'intégration.
- Texture du boîtier : `Octopus_Sombre_v002.png` (recadrage 1:1 à partir de (0,0)).
