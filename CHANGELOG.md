# Octopus — changelog

## 1.20.4 (25 déc. 2026)
- Une taille de fenêtre changée à la main (menu Plugin Size ou coin tiré à la souris) vaut tant que la session est ouverte, même si la fenêtre est fermée puis rouverte. Elle n'est plus enregistrée : à la réouverture du projet, la fenêtre est à la taille par défaut.
- Un preset ne retient plus la taille des fenêtres de ses plugins NINE HANDS | DSP : elles s'ouvrent à leur taille par défaut.

## 1.20.3 (25 déc. 2026)
- Coin de la fenêtre tiré à la souris : la fenêtre suit exactement la souris. Elle rapetissait toute seule pendant le geste quand un script habille les fenêtres de REAPER.

## 1.20.2 (25 déc. 2026)
- Coin de la fenêtre tiré à la souris : Octopus garde ses proportions, sans bande noire autour. À la réouverture du projet, la fenêtre a exactement la taille laissée (tirée surtout en largeur, elle se rouvrait plus grande).

## 1.20.1 (25 déc. 2026)
- Fenêtre MIDI de REAPER : les lignes CC en grand ne s'ouvrent d'elles-mêmes que pour la piste « Octopus MIDI ». Les autres objets MIDI (batterie, clavier…) s'ouvrent sur leurs notes, en piano roll ou en batterie. Un objet déjà enregistré avec les lignes du pédalier est réparé à son ouverture, ses notes et ses propres lignes CC sont gardées.
- Fenêtre MIDI de REAPER : trois boutons installés par Octopus, dont un seul est allumé à la fois. Batterie : notes nommées. Piano : piano roll. CC : lignes CC de l'objet en plein écran ; un nouveau clic revient aux notes, avec les lignes d'avant.
- Des actions personnelles équivalentes déjà présentes dans la barre d'outils sont remplacées à leur place. REAPER est à relancer une fois pour voir les boutons.

## 1.20.0 (25 déc. 2026)
- La fenêtre s'ouvre tout de suite à la bonne taille : la taille par défaut choisie, jamais une autre avant.
- Une taille changée dans une fenêtre (menu Plugin Size ou coin tiré à la souris) est gardée, à la taille exacte, et enregistrée avec le projet.
- Default Size : une taille par défaut pour ce plugin (This Plugin) ou pour tous les plugins NINE HANDS | DSP (All My Plugins). Le dernier choix gagne : il s'applique à toutes les fenêtres, dans tous les projets.
- Un preset rappelé ou une annulation ne change jamais la taille d'une fenêtre.
- Sur un écran trop petit, la fenêtre s'adapte sans perdre la taille choisie : elle la reprend sur un écran plus grand.

## 1.19.1 (25 déc. 2026)
- BANKS : les petits carrés de chaque bank montrent comment chaque preset a été enregistré : bleu en PRESET, orange en STOMP, vert en SCENE.

## 1.19.0 (25 déc. 2026)
- SCENE : nouveau mode à côté de PRESET et STOMP. Un preset peut avoir jusqu'à 6 scènes (A à F) : blocs allumés ou éteints, réglages différents, niveau. On passe de l'une à l'autre au footswitch, sans rien recharger. La scène A est le son du preset ; un réglage corrigé dans A suit dans les autres scènes, sauf là où elles sont différentes.
- SCENE : clic droit sur un footswitch pour enregistrer le son du moment dans une scène, la renommer, partir d'une autre scène, régler son niveau ou l'effacer. SAVE enregistre la scène en cours.
- Niveau de sortie par preset, réglable dans BANKS (- / + ou molette, clic sur la valeur pour revenir à 0).
- MATCH LEVELS dans BANKS : on joue quelques secondes, Octopus met tous les presets de la bank au même volume que celui en cours.
- EDITED apparaît aussi quand un réglage a été tourné, dans Octopus ou dans la fenêtre du plugin, et disparaît si on le remet à sa valeur. Un changement de preset prévient quand des réglages n'étaient pas enregistrés.
- STUDIO : un réglage tourné sans SAVE ne passe plus dans le preset suivant.
- BANKS : UNDO et REDO (SAVE, PASTE, CLEAR, renommer, déplacer, IMPORT, MATCH LEVELS, scènes).
- BANKS : les presets se déplacent à la souris, sur un autre preset (échange) ou sur une autre bank (première place libre).
- BANKS : chaque bank peut avoir un nom. Le nombre de scènes de chaque preset est affiché.
- BANKS : un double-clic sur un preset à partir de la bank 2 chargeait un autre preset.
- Pédale d'expression : clic droit sur un réglage du panneau, on bouge la pédale, puis on choisit le minimum et le maximum. Gardé avec le preset.
- Pédale d'expression : son sens (normal ou inversé) se choisit une fois, pour toutes les sessions et toutes les pédales.
- Tap tempo au footswitch (clic droit > STOMP : tap tempo, ou MIDI Learn) : règle le tempo de REAPER. Sans effet pendant un enregistrement.
- Program Change : 65 à 96 rappellent les presets E et F (1 à 64 : A à D, comme avant).
- BANKS et panneau des réglages : boutons sans cadre.

## 1.18.145 (25 déc. 2026)
- Presets : un preset effacé (CLEAR) le reste. Il revenait à la session suivante.
- Presets : annuler dans REAPER (Ctrl+Z) ne fait plus perdre les presets enregistrés depuis.
- Presets : un preset enregistré juste avant de fermer REAPER est toujours gardé.
- Presets : une bibliothèque momentanément illisible n'est plus remplacée ; vraiment abîmée, elle est mise de côté. Une copie par jour dans le dossier Backups (les 10 dernières).
- STOMP : les blocs attribués à un footswitch sont gardés tout de suite dans le preset en cours. Avant, ils étaient perdus au changement de preset sans SAVE.
- BANKS : CLEAR, et PASTE sur un preset déjà enregistré, demandent une confirmation comme SAVE. IMPORT garde d'abord une copie de tes presets dans Backups.
- Un effet momentanément hors ligne retrouve son propre interrupteur quand il revient.
- Fenêtre : ouverture immédiate dès la deuxième fois, et environ 30 Mo de mémoire en moins par fenêtre d'Octopus ouverte.
- Accordeur : mêmes mesures, quatre fois moins de calcul ; l'écran ne redessine que ce qui bouge (rien quand on ne joue pas).
- Panneau des réglages : tourner un potard ne redessine que sa case, et l'affichage suit à chaque image.
- Piste REAPER : moitié moins de demandes à REAPER au repos avec une chaîne simple, quatre à cinq fois moins avec les presets pré-chargés, et plus aucune écriture au repos.
- Fenêtre réduite ou onglet caché : l'accordeur et les animations s'arrêtent.
- Affichage net quand Windows agrandit l'écran (125 %, 150 %...) ; les messages longs de la ligne d'état rétrécissent avant d'être coupés.

## 1.18.144 (25 déc. 2026)
- Réglages communs à toutes les fenêtres (taille par défaut, couleurs, favoris) : ils ne peuvent plus se perdre.

## 1.18.143 (25 déc. 2026)
- Freeze Shimmer : Octopus le coupe et le rallume avec son propre interrupteur (Engage). La reverb s'éteint naturellement au lieu de s'arrêter net.
- Delays, reverbs et freeze : si le bypass du format VST3 était resté allumé dans un ancien projet ou preset, le bloc s'affiche éteint, et le rallumer rend bien le son.
- Changement de preset : un delay, une reverb ou un freeze éteint dans un preset et allumé dans l'autre reprend toujours les potards du preset, même si un seul a légèrement changé.

## 1.18.142 (25 déc. 2026)
- Panneau des réglages : majuscule à chaque mot dans les noms des réglages et de leurs positions (Bypass - BOW Footswitch, Bypass - Plug-in (VST3), True Bypass, 1/8 Triplet...). Les noms tout en capitales (REAPER, BOW, LFO) et les unités (ms, dB, Hz) ne changent pas.

## 1.18.141 (25 déc. 2026)
- Panneau des réglages d'un effet (curseurs) refait et trié.
- Retiré du panneau : les 2 080 « MIDI CC » que le format VST3 ajoute à chaque plugin (260 pages derrière le bouton MIDI), « Program » (la liste de presets, déjà dans PRESETS), « Delta » de REAPER (montré seulement s'il est resté allumé), les étalonnages internes, les réglages d'affichage, et ceux qui n'ont aucun effet dans l'état actuel (baffles de Darkbass éteints, bandes inutilisées de QMix, réglages absents d'une capture d'Ampire...) : ils apparaissent dès qu'ils servent.
- Chaque réglage a un nom clair et une ligne qui dit ce qu'il fait ; les deux bouts de la course sont écrits sous le potard.
- Chaque bypass dit lequel il est : Bypass · pedal footswitch, Bypass · plug-in (VST3), Bypass · REAPER (et preamp / fuzz footswitch sur Peachy, front-panel switch sur Grinder). Tous se lisent pareil (Active à gauche, Bypassed à droite), rangés à la fin avec Wet · REAPER ; celui dont Octopus se sert est signalé.
- Interrupteurs et sélecteurs : une case par position, avec son nom dedans, et pas un cran de plus. Une position éteinte (Off, Bypassed) est grise, une position active prend la couleur de l'effet. Bypass de REAPER, vrai / faux et réglages en nombres entiers de certains plugins : avant, un curseur continu. Listes de plus de 64 choix : chaque choix peut maintenant être atteint.
- Potards : pas logiques dans l'unité affichée : 1 %, 0.1 sur 0 - 10, 0.5 dB, 1 demi-ton ; 1, 5 puis 50 ms ou Hz quand la valeur grandit. Boutons - et + de chaque côté pour avancer d'un pas (maintenus : les pas s'enchaînent). Réglages autour d'un centre : la barre part du zéro.
- Boutons à appuyer (Tap, Twist, Learn, Reset...) : actifs tant qu'on appuie, relâchés au lever du doigt.
- Un clic sur le nom ou la valeur ne change plus le réglage : seule la commande réagit.
- Valeurs plus lisibles : unités toujours écrites, 60 % au lieu de 0.6000000, unités en double et décimales inutiles retirées. Bouton MIDI grisé quand le plugin n'a aucun réglage MIDI.

## 1.18.140 (24 déc. 2026)
- Nouvelle tuile de Noize : le N de son logo, coupé en tranches décalées (à la place de l'onde en morceaux) ; quatre tranches en grand, trois en petit (listes, fenêtre réduite) pour rester lisible. Même couleur (famille Pitch).

## 1.18.139 (24 déc. 2026)
- Fenêtre MIDI de REAPER : un objet de la piste « Octopus MIDI » s'ouvre directement sur les seules lignes CC du pédalier, en grand, cadrées sur les appuis (double-clic sur l'objet). Fait par Octopus lui-même : ni script, ni extension (SWS, js_ReaScriptAPI) nécessaires. Les hauteurs réglées à la main sont gardées, les objets des autres pistes et les prises en cours ne sont jamais touchés.
- Noms des lignes CC écrits par Octopus : fonction apprise (Footswitch B, Bank up...), sinon footswitch lu dans les profils CubeSuite (« A short », « C held »...). Nouveau menu MIDI > « CC names in REAPER's MIDI editor » pour taper son propre nom (ex. C tenu · NOIZE), commun à tous les projets ; vide = nom automatique. Un nom tapé dans REAPER n'est pas remplacé. Noms éclaircis quand le thème les écrit en foncé sur foncé.
- Bouton « Pédales » de la fenêtre MIDI installé par Octopus au premier lancement (script et icône compris, sans extension), à la fin de la barre d'outils ; il apparaît après un redémarrage de REAPER. Les boutons en place sont gardés (copie : reaper-menu.ini.before-octopus). Un bouton retiré n'est pas remis.
- Premier lancement : si un seul pédalier connu (Chocolate) est branché et que rien n'a été choisi dans MIDI > MIDI controller, il est pris d'office.

## 1.18.138 (24 déc. 2026)
- Dossier de la piste « Octopus MIDI » réparé automatiquement. Un clic sur le bouton dossier de REAPER (« Toggle track folder ») pouvait retirer la fin du dossier : toutes les pistes suivantes passaient dans le dossier d'Octopus, dont la sortie Master est coupée en mode presets pré-chargés, et plus aucune piste ne s'entendait. Octopus remet sa piste MIDI comme seule enfant et referme le dossier en moins d'une demi-seconde (aussi quand la piste d'Octopus n'est plus un dossier, et quand la piste MIDI est gardée sans contrôleur pour ses appuis). Pour montrer ou cacher la piste MIDI, utiliser le petit bouton de repli du dossier, pas le bouton « dossier ».

## 1.18.137 (24 déc. 2026)
- Piste « Octopus MIDI » (contrôleur choisi dans MIDI > MIDI controller) : elle devient la piste enfant de la piste d'Octopus, juste sous elle, dans un dossier replié à sa création (masquée par défaut, il suffit de déplier le dossier pour la voir). Elle reste armée en permanence pour piloter Octopus en direct.
- Quand la piste d'Octopus est armée, cette piste enregistre aussi les appuis du pédalier (CC du Chocolate, changements de preset) pendant la prise. À la relecture, ils sont renvoyés à Octopus aux mêmes instants : les effets tenus au pied (ex. Noize) et les changements de preset s'entendent comme pendant le jeu. Les appuis se retouchent dans l'éditeur MIDI de REAPER (lignes de CC). Piste d'Octopus non armée : écoute seule, rien n'est enregistré.
- Presets pré-chargés possibles avec ce dossier : leurs pistes cachées restent après lui (leur son ne passe pas par la piste d'Octopus). La piste MIDI d'une version précédente (cachée, après les presets) est refaite à sa place si elle ne contient rien ; aucun contrôleur choisi : la piste est gardée (désarmée) si elle contient des appuis enregistrés, sinon supprimée et le dossier défait.

## 1.18.136 (23 déc. 2026)
- Effet enregistré dans un preset avec sa fenêtre ouverte (ex. Eight Echo) : sa fenêtre ne s'ouvre plus toute seule quand le preset est construit (lancement d'Octopus, presets pré-chargés, rappel). REAPER notait « FLOAT » (fenêtre ouverte) dans l'effet ; il arrive maintenant fenêtre fermée, à la même position.
- Pistes cachées d'Octopus (presets, Octopus MIDI) ré-affichées à la main (Track Manager) : de nouveau masquées dans les 2 secondes, et la liste des pistes de REAPER est redessinée.

## 1.18.135 (23 déc. 2026)
- Octopus relancé sur une piste sans effet avec un preset en cours (ex. 1A) : ce preset est chargé depuis la bibliothèque. Avant, la chaîne vide de la piste était rangée sur la piste cachée du preset et passait pour lui : le preset restait vide, même rappelé depuis BANKS. Nouvelle instance sur une piste vide : le premier preset de la bank est chargé.
- Octopus retiré d'une piste (ou supprimé avec elle) : ses pistes cachées (presets pré-chargés, piste MIDI) sont supprimées par tout autre Octopus du projet, y compris celui remis sur la même piste ; les envois vers elles disparaissent et la piste ressort normalement. Avant, elles restaient et l'ancien preset continuait de jouer en plus du nouveau.

## 1.18.134 (23 déc. 2026)
- Menu MIDI > « MIDI controller » : choix du contrôleur MIDI (pédalier) parmi les entrées MIDI de REAPER, enregistré pour tous les Octopus. À chaque ouverture, Octopus crée une piste cachée « Octopus MIDI » (absente de l'arrangement et du mixer) qui écoute ce contrôleur, armée en mode « aucun enregistrement », et n'envoie que son MIDI à la piste d'Octopus. La piste d'Octopus garde l'entrée de la guitare. « None » supprime la piste cachée.
- Si une autre piste envoie déjà le même contrôleur à Octopus (piste MIDI faite à la main), la ligne d'état le signale : chaque appui arriverait deux fois. Contrôleur débranché ou désactivé dans REAPER : signalé, la piste est gardée.
- Pistes cachées des presets pré-chargés : nom court « Octopus preset 1 » (sans l'identifiant {…}) dans la fenêtre de routage de REAPER ; elles sont reconnues par une donnée de piste. Les pistes des projets précédents sont renommées à l'ouverture.

## 1.18.133 (21 déc. 2026)
- Fenêtre ADD AN EFFECT : Noize rangé dans la famille Pitch, avec sa propre icône (onde coupée en tranches décalées) et sa description au survol.

## 1.18.132 (21 déc. 2026)
- Menu MIDI > « Chocolate pedal : CubeSuite profiles » : charge dans le pédalier M-VAVE Chocolate Plus un profil exporté par CubeSuite (.fcp), sans ouvrir CubeSuite. Octopus envoie le fichier comme le bouton « Import » de CubeSuite (mêmes messages SysEx, par blocs de 1024 octets) ; l'avancement puis « loaded » s'affichent sur la ligne d'état.
- Les profils sont rangés dans le dossier d'Octopus (Nine Hands DSP\Octopus\Chocolate) : « Add a CubeSuite file (.fcp)... » en ajoute un, « Open the profiles folder » ouvre le dossier ; le dernier profil chargé est coché.
- « MIDI port of the pedal » : port MIDI du pédalier trouvé automatiquement (nom contenant FootCtrl, Chocolate, M-VAVE, Cuvave...) ou choisi dans la liste. Le port de sortie du pédalier ne doit pas être ouvert en sortie par REAPER ; si REAPER garde son entrée, les blocs partent à intervalle fixe au lieu d'attendre la confirmation du pédalier.

## 1.18.131 (21 déc. 2026)
- Menu MIDI : « Clear one MIDI assignment » efface une seule assignation (footswitch A-D, bank down / up, mode PRESET / STOMP, accordeur) sans toucher aux autres. Le CC libéré repart vers les effets de la chaîne.
- Menu MIDI : « MIDI monitor » affiche sur la ligne d'état chaque CC / Program Change reçu (numéro, valeur, canal) et ce qu'il commande : une fonction d'Octopus, ou « to the effects » s'il continue vers les plugins. Permet de voir ce que le pédalier envoie à l'appui et au relâchement.
- Presets pré-chargés : l'envoi vers les pistes cachées des presets transmet toujours le MIDI (tous les canaux), quels que soient les réglages d'envoi par défaut de REAPER ; les pistes déjà créées sont corrigées à l'activation du preset.

## 1.18.130 (21 déc. 2026)
- Fenêtre ADD AN EFFECT : Glued est rangé dans la famille Dynamics (il tombait dans « Other »), avec sa propre icône (deux blocs collés et une goutte de colle) et sa description au survol.

## 1.18.129 (21 déc. 2026)
- Fenêtre ADD AN EFFECT : défilement fluide. La liste (filtre, tri par type, lignes, compteurs des onglets, nom, type et fabricant de chaque plugin, favoris) est calculée une fois et gardée tant que rien ne change ; avant, chaque image du défilement refaisait tout pour le millier de plugins de REAPER.
- Le glissement de la liste est animé à la fréquence de l'écran (60 Hz ou plus) au lieu de 30 Hz, avec un amorti doux ; seule la zone de la liste est redessinée pendant le glissement.
- Molette : 3 lignes par cran ; pavé tactile et molettes fines : défilement proportionnel au geste. Le survol revient sous la souris dès que la liste s'arrête.

## 1.18.128 (20 déc. 2026)
- Nom de fabricant « Nine Hands DSP » (au lieu de « NINE HANDS | DSP », que REAPER coupait au « | » et rangeait dans un dossier « NINE HANDS »).
- Octopus reconnaît les plugins de la marque sous l'ancien et le nouveau nom (« NINE HANDS | DSP », « Studio Wiga », « Nine Hands DSP ») : presets et banks existants, changement de preset rapide, presets pré-chargés, favoris et filtre de la fenêtre d'ajout fonctionnent pendant et après le passage des plugins au nouveau nom.

## 1.18.127 (20 déc. 2026)
- Fenêtres des effets chargés dans Octopus : le titre ne montre plus que le nom de l'effet (par ex. « VST3: Ampire (NINE HANDS | DSP) »). Les informations ajoutées par REAPER (numéro et nom de piste, dont la piste cachée « Octopus preset N {GUID} » des presets pré-chargés, et la position [5/15]) disparaissent. Vaut pour les effets des presets pré-chargés et pour ceux de la piste d'Octopus en mode STUDIO ; la fenêtre d'Octopus lui-même garde son titre.

## 1.18.126 (19 déc. 2026)
- Halos des lettres A-D, des marquages E / F / accordeur et des anneaux des footswitchs deux fois moins larges (7 unités autour des lettres et marquages au lieu de 14, 5 de part et d'autre des anneaux au lieu de 10).
- Fondu des halos beaucoup plus doux : plat près du tracé puis extinction progressive sans marche, pente nulle au bord (traits emboîtés fins dont les opacités suivent une courbe en S).

## 1.18.125 (19 déc. 2026)
- Nouveau boîtier d'après le rendu livré (3310 x 2476, lumière à 45° en haut à gauche) : façade texturée, biseaux, découpe noire de 3 px et écran à coins vifs, logos OCTOPUS et NINE HANDS | DSP, footswitchs inox avec leurs ombres. Le fond est intégré en pleine résolution (2,65 pixels par unité au lieu de 2) et réduit par moitiés successives : net jusqu'à 100 % sur écran HiDPI.
- L'interface est posée exactement dans la zone d'écran du boîtier (coins vifs, plus de liseré dessiné).
- Lettres A-D et marquages E, F et accordeur : contours vectoriels relevés au dixième de pixel sur la sérigraphie livrée, même encre (plus claire vers la lumière). Ils s'allument toujours dans la couleur de l'effet.
- Footswitchs à leur place exacte du rendu ; anneau lumineux recalé dans la gorge noire du nouveau footswitch, reflet de la lettre sur l'écrou refait à partir du nouveau footswitch.
- Fichiers livrés gardés dans design/handoff_v1 ; tools/make_chassis.py refait background.png, fs_off.png, fs_on.png et ChassisMarks.h.

## 1.18.124 (19 déc. 2026)
- Nuancier : le code couleur (#RRGGBB) est modifiable. Clic sur la case de l'aperçu, saisie ou collage d'un code (avec ou sans #, 6 chiffres ou forme courte #F80), appliqué en direct dès 6 chiffres ; Entrée ou clic ailleurs valide, Échap annule. Un code invalide est ignoré et le code de la couleur en cours revient.
- Le code tapé est appliqué exactement (plus d'écart d'arrondi en passant par teinte / saturation / luminosité).

## 1.18.123 (19 déc. 2026)
- En-tête : le bord de l'anneau du mini accordeur est à la même distance du séparateur de la bank que PRESET de l'autre côté (même écart que tous les éléments de l'en-tête). Les flèches d'accordage (note trop haute / trop basse) passent à gauche de l'anneau.

## 1.18.122 (19 déc. 2026)
- En-tête : STUDIO entre deux séparateurs, comme sur la maquette : [accordeur] | < BANK 01 > | PRESET  STOMP | STUDIO | SAVE  BANKS. Écarts recalculés (le même partout).
- STUDIO éteint sur toute nouvelle instance (presets pré-chargés). Le choix STUDIO est maintenant toujours écrit dans l'état du projet ; un état qui ne le contient pas (autre version d'Octopus, état par défaut donné par REAPER...) démarre en presets pré-chargés au lieu du changement classique.
- Si la mise en place des presets pré-chargés échoue au démarrage (piste pas encore prête...), Octopus réessaie (3 fois, toutes les 2 s) au lieu de passer tout de suite en changement classique ; STUDIO ne s'allume que si c'est définitivement impossible (la ligne d'état dit pourquoi).
- Tests : simulateur REAPER (choix STUDIO écrit avec le projet, état sans choix = pré-chargés), outil de rendu (nouvelle instance : STUDIO éteint, en-tête rendu).

## 1.18.121 (19 déc. 2026)
- Presets pré-chargés : mode par défaut de toute nouvelle instance d'Octopus. La chaîne déjà en place reste jouée (sur sa piste cachée), sans preset en cours. Les projets existants gardent leur mode.
- Nouveau bouton STUDIO dans l'en-tête, entre STOMP et SAVE : allumé (bleu, comme les autres boutons actifs), Octopus utilise le changement de preset classique (la chaîne du preset rechargée sur la piste) ; éteint par défaut (presets pré-chargés). Le sous-menu « Preset switching » du clic droit sur le boîtier est retiré.
- En-tête réorganisé : [accordeur] | < BANK 01 > | PRESET  STOMP  STUDIO | SAVE  BANKS. < BANK 01 > au milieu de l'écran, BANKS à sa place au bord droit, le même écart entre tous les éléments visibles (calculé sur la largeur réelle des textes), et le même écart à gauche jusqu'au séparateur puis jusqu'au mini accordeur. Police, taille et espacement des lettres inchangés ; bloc du preset à gauche inchangé.
- SEMITONES retiré d'Octopus : plus de bouton ni de tambour dans l'en-tête, plus de transposition du son (le son traverse Octopus tel quel) ; le mini accordeur affiche la note jouée.
- Corrigé : avant la mise en place des presets pré-chargés (première demi-seconde d'une instance), un rappel ou un enregistrement de preset passe par le chemin classique, et un clic sur STUDIO ne fait qu'enregistrer le choix.
- Tests : simulateur REAPER (nouvelle instance en pré-chargé, STUDIO), outil de rendu (Semitones retiré : son inchangé), rendu de l'en-tête vérifié.

## 1.18.120 (19 déc. 2026)
- Réserve de plugins (1.18.112, « Keep removed plug-ins loaded ») supprimée : les presets pré-chargés la remplacent (changement instantané sans déplacer de plugins entre pistes, cause du son étrange de la 1.18.112). Menu Preset switching simplifié. La piste cachée « Octopus cache » qu'un projet aurait gardée de cette réserve est supprimée à l'ouverture (seulement celle de cet Octopus).
- Presets pré-chargés : plus de relecture des réglages des plugins 1,5 s après chaque changement de preset (inutile dans ce mode : chaque preset a déjà sa piste).
- Mode normal inchangé (toujours utilisé sans pré-chargement, pour activer / désactiver l'option, dans les effets d'entrée ou quand la piste d'Octopus est un dossier).
- Tests du simulateur REAPER : tests de la réserve retirés ; ajoutés : aucun réglage relu en mode pré-chargé, piste de l'ancienne réserve supprimée (celle d'un autre Octopus gardée).

## 1.18.119 (19 déc. 2026)
- Presets pré-chargés : même niveau de sortie qu'avant. L'envoi vers la piste du preset partait après le fader de la piste d'Octopus : le fader (et le pan) agissaient avant la chaîne, sur l'entrée d'Ampire (un fader au-dessus de 0 dB poussait l'ampli, plus de gain en sortie), et le pan était appliqué deux fois. L'envoi part maintenant avant le fader, et le volume, le pan, la largeur et le mute de la piste d'Octopus sont recopiés en continu sur les pistes des presets : ils agissent après la chaîne, une seule fois, comme sans pré-chargement. Les pistes créées par la 1.18.118 sont corrigées d'elles-mêmes.
- Tests du simulateur REAPER : envoi avant le fader, fader / pan recopiés sur la piste du preset joué.

## 1.18.118 (19 déc. 2026)
- Presets pré-chargés (nouveau, au choix, désactivé par défaut : clic droit > Preset switching > Pre-loaded presets). Chaque preset de la bank en cours est chargé une fois pour toutes sur sa propre piste cachée, juste sous la piste d'Octopus (dans le même dossier), qui lui envoie le son. Changer de preset ne charge ni ne règle plus aucun plugin : Octopus ouvre le son du nouveau preset et ferme celui de l'ancien. Changement instantané, quelles que soient les deux chaînes (autres pédales, autres captures).
- Pas de clic : un petit effet JS « Nine Hands Slot » tient la place d'Octopus dans chaque preset et ouvre / ferme le son en 4 ms. Les queues (delay, reverb) de l'ancien preset continuent de sonner ; 6 s plus tard, REAPER cesse de le calculer (aucun calcul pour les presets qui ne jouent pas).
- Octopus affiche et pilote la chaîne du preset joué (ajout, déplacement, voies parallèles, STOMP, MIDI...). Un preset modifié sans être enregistré garde ses réglages tant que la bank reste chargée. Enregistrer à sa place ne recharge rien ; enregistrer ailleurs donne une piste au nouveau preset et rend à l'ancien son réglage enregistré.
- Changement de bank : le preset demandé est chargé tout de suite, les 5 autres en arrière-plan (ligne d'état « presets loaded n / 6 »).
- Projet rouvert : les pistes cachées sont reprises telles quelles, rien n'est rechargé. Désactiver l'option remet la chaîne jouée sur la piste d'Octopus et supprime les pistes cachées.
- La réserve de plugins n'est pas utilisée avec les presets pré-chargés.
- Tests du simulateur REAPER (18 nouveaux) : activation, chargement de la bank en arrière-plan, changement sans aucun plugin chargé ni réglé, queues puis arrêt du calcul après 6 s, édition et enregistrement, preset vide, changement de bank avec voies parallèles, bibliothèque relue sans reconstruction, projet rouvert, fin de dossier, retour au mode normal.

## 1.18.117 (19 déc. 2026)
- Changement de preset : le temps restant passé dans Octopus (« octo » sur la ligne d'état, ~95 ms sur une chaîne avec deux Ampire) venait des textes géants des gros plugins. Le cache de la 1.18.116 mesurait la longueur de ces textes (~240 Ko parcourus) à chaque consultation, et la vérification de capture calculait une empreinte de tout l'état d'Ampire (~180 Ko) à chaque comparaison. Les deux sont maintenant retrouvés directement, sans relire le texte. Simulateur, blocs de 240 Ko : 1A ↔ 1B en ~3 ms (10,8 ms avant).
- Fichiers des effets JS de routage (Split / Path / Merge) vérifiés une fois par session, plus relus sur le disque à chaque changement de preset.
- Ligne d'état : le temps, les plugins rechargés (« reloaded ») et ceux qui reçoivent un réglage complet (« state ») viennent en premier, le détail entre crochets ensuite (la ligne était coupée avant les noms).
- Test du simulateur REAPER : changement 1A ↔ 1B avec des blocs de la taille d'Ampire, en moins de 25 ms.

## 1.18.116 (19 déc. 2026)
- Changement de preset : le type, les réglages et l'état ON / OFF de chaque bloc enregistré sont calculés une seule fois puis gardés. Avant, Octopus redécoupait à chaque comparaison le texte des gros plugins (Ampire : ~240 Ko), environ 70 ms rien que pour apparier les blocs de 1A et 1B, plusieurs fois par changement.
- Même plugin en plusieurs exemplaires (ex. un Ampire par voie) : Octopus prend d'abord l'exemplaire qui a déjà la bonne capture / IR et le déplace (d'une voie à l'autre si besoin), puis tourne seulement ses potards. Avant, chaque voie gardait son exemplaire et recevait l'autre capture (réglage complet, fondu de sortie). Vaut aussi pour deux presets de chaîne identique.
- Ligne d'état : « octo » = temps passé dans Octopus lui-même (comparaisons), en plus des autres étapes.
- Tests du simulateur REAPER : captures échangées entre les voies (chaînes différentes et chaîne identique) sans aucun réglage complet.

## 1.18.115 (19 déc. 2026)
- Changement de preset plus rapide : Octopus retient la capture / l'IR / le mode de chaque plugin de la piste et ne relit plus son état (Ampire : environ 180 Ko) avant de tourner ses potards. Dès que la fenêtre du plugin est ouverte ou qu'un preset du plugin est chargé, l'état est relu au prochain changement (on a pu y changer de capture).
- États des presets décodés une seule fois (plus à chaque changement).
- Ligne d'état : détail du temps d'un changement de preset entre crochets (read = lecture d'état, knobs = potards, state = réglage complet, remove = retrait, load = chargement, move = déplacement, scan = relecture de la chaîne, on/off, fade = fondu, track = relecture de la piste), affichée 8 s.
- Tests du simulateur REAPER : aucun état relu entre 1A et 1B une fois la capture connue, état relu après ouverture de la fenêtre du plugin.

## 1.18.114 (18 déc. 2026)
- Presets avec voies parallèles (Split / Path / Merge) : Octopus ne reconnaissait jamais ses propres blocs de routage sur la piste (REAPER les nomme par leur description, « JS: Nine Hands Split », le preset par leur fichier). Conséquences corrigées : la piste était relue en entière à chaque changement de preset, le passage rapide entre presets de même chaîne ne s'appliquait pas, et les réglages des plugins n'étaient jamais mémorisés (bibliothèque des presets plus mise à jour).
- Photo des réglages : chaque preset mémorise la position des potards de chaque plugin. Même plugin, même capture NAM / IR / mode, potards différents : Octopus tourne les potards (comme un contrôleur MIDI) au lieu de recharger le plugin. Ampire, Anode et les autres ne sont plus rechargés entre deux presets qui ne diffèrent que par leurs réglages. Si la capture ou l'IR change, le plugin reçoit son réglage complet comme avant.
- Réglages enregistrés avec une ancienne version d'un plugin : relus automatiquement au premier passage sur chaque preset (une fois par session), pour rester comparables à l'état réel du plugin.
- Ligne d'état : en plus des plugins rechargés, les plugins qui ont reçu un réglage complet (« state : … »).
- Fondu de sortie (1.18.113) : plus utilisé quand seuls des potards tournent.
- Tests du simulateur REAPER : JS nommés comme dans REAPER, 1A ↔ 1B avec voies et une pédale en plus sans aucun rechargement ni relecture de piste, autre capture réglée par l'état complet, ancienne bibliothèque mise à jour au premier passage.

## 1.18.113 (18 déc. 2026)
- Changement de preset sans bruit de transition : quand un changement touche aux plugins (plugin rechargé, réglé ou déplacé), Octopus baisse le son à sa sortie le temps du changement (fondu de 4 ms, silence, puis retour en 30 ms). Un simple ON / OFF de blocs (mode STOMP, presets qui ne diffèrent que par les blocs allumés) n'est jamais coupé.
- Réserve de plugins désormais au choix, désactivée par défaut (clic droit > Preset switching > Keep removed plug-ins loaded) : avec elle, des plugins changeaient de piste pendant la lecture, ce qui pouvait ralentir le changement et faire un son étrange.
- Réserve : les delays, reverbs et effets à queue n'y vont plus jamais (ils revenaient avec la fin de leur ancienne queue).
- Tests du simulateur REAPER : son baissé seulement quand un plugin est réglé ou chargé, reverb jamais mise en réserve.

## 1.18.112 (18 déc. 2026)
- Réserve de plugins (nouveau, active par défaut) : un plugin retiré par un changement de preset n'est plus détruit. Il part, coupé (aucun calcul), sur une piste cachée propre à cet Octopus (« Octopus cache … », masquée, muette, sans envoi au master) et revient instantanément, sans rechargement, quand un preset le redemande. Jusqu'à 12 plugins, le plus ancien est libéré au-delà. Clic droit > Preset switching : activer / désactiver, vider la réserve.
- Plugins lourds (prise de réglage de plus de 40 ms, ex. Ampire qui recharge sa capture NAM) : au lieu de recharger le même exemplaire à chaque changement, Octopus garde un exemplaire par réglage dans la réserve ; les allers-retours entre deux presets deviennent instantanés.
- Ampire et les autres plugins à gros état (captures, IR) : leur état n'était jamais gardé avec le preset (lecture arrêtée à 64 Ko), d'où un rechargement complet à chaque changement. Corrigé : l'état est lu en entier, quelle que soit sa taille.
- Footswitch MIDI : l'action part dès l'arrivée du message (avant : jusqu'à 33 ms d'attente du minuteur d'Octopus).
- Fin de rappel de preset : seuls les blocs qui ne sont pas déjà dans le bon état ON / OFF sont touchés.
- Bibliothèque des presets : réécrite seulement quand un preset change (avant : à chaque footswitch), comparée en binaire, compressée et écrite hors du thread de l'interface (plus d'à-coup).
- Projet REAPER plus léger : l'état des plugins (cache de changement rapide) reste dans la bibliothèque partagée et n'est plus copié dans le projet ; REAPER relit donc moins de données avec la piste.
- Bypass : choix confirmé. Delays, reverbs et effets à queue gardent l'interrupteur de la pédale (queues naturelles) ; tous les autres sont coupés par REAPER (zéro calcul), interrupteur de la pédale synchronisé.
- Tests du simulateur REAPER : état de 600 Ko lu en entier, réserve (plugins repris sans rechargement, piste cachée), échange de deux exemplaires d'un plugin lourd sans aucune prise de réglage, 300 rappels au hasard entre 4 chaînes différentes sans écart.

## 1.18.111 (18 déc. 2026)
- Fusion des versions GitHub et NAS.
- MIDI : un CC appris ne répond plus que sur le canal MIDI où il a été appris (avant : le même numéro de CC sur n'importe quel canal déclenchait la commande). Les assignations des projets enregistrés avant gardent « tous les canaux ».
- Tests de compilation (simulateur REAPER) mis à jour au comportement des presets depuis la 1.18.108 : un plugin déjà chargé mais réglé autrement est gardé et reçoit son réglage (il n'est plus rechargé) ; le test du plugin désinstallé retire maintenant ce plugin de la piste. Les deux tests échouaient depuis le retour de la version du NAS et bloquaient la publication.

## 1.18.110 (9 déc. 2026)
- Effets entendus sans être activés (pitch, delay) : le MIDI qui commande Octopus (Program Change des presets, CC appris par les footswitches) continuait vers les pédales de la piste. Un Program Change du Chocolate faisait charger un preset d'usine à Wharry (qui se rallume tout seul) et à Eight Echo. Ce MIDI s'arrête maintenant dans Octopus ; le reste (notes, CC d'expression appris directement par une pédale, CC envoyés par un double appui) continue.
- 1.18.109 aggravait le cas : Wharry qui se rallumait tout seul était pris pour un clic sur son bouton, et sa case REAPER se recochait.
- Rappel de preset : dernière passe qui donne à chaque bloc son état ON / OFF exact (interrupteur de la pédale et case REAPER). Corrige des blocs qui pouvaient rester éteints alors que le preset les voulait allumés (test : 3000 actions au hasard, 0 écart contre 385 en 1.18.109 et 71 en 1.18.108).

## 1.18.109 (9 déc. 2026)
- Le bouton (footswitch) dans la fenêtre d'une pédale retrouve sa fonction : il coupe ET rallume la pédale. Depuis 1.18.106, Octopus remettait l'interrupteur sur ON à chaque coupure et coupait le bloc dans REAPER à la place : le bouton de la pédale ne pouvait plus la rallumer (ex. Strong Pickle).
- Bypass REAPER (blocs sans queue) : interrupteur de la pédale et case REAPER vont maintenant ensemble. OFF = pédale éteinte (le bouton l'affiche) ET plus aucun calcul. Bouton de la pédale coupé -> case décochée ; rallumé -> case recochée ; case recochée dans REAPER -> pédale rallumée ; case décochée -> pédale affichée OFF.
- Pendant un rappel de preset, Octopus ne touche pas aux interrupteurs (pas de confusion avec un clic dans une pédale).
- Testé sur la chaîne de démonstration (clic dans la pédale, footswitch Octopus, case REAPER, dans tous les ordres).

## 1.18.108 (5 déc. 2026)
- Changement de preset le plus rapide possible, même entre deux chaînes très différentes :
  - la piste n'est plus relue quand elle a encore la chaîne du preset en cours (avant : REAPER demandait son état à chaque plugin, captures NAM comprises) ;
  - un plugin déjà chargé et réglé pareil est gardé tel quel (comme avant) ;
  - nouveau : un plugin du même type mais réglé autrement (ex. Ampire avec une autre capture) est gardé et reçoit l'état du nouveau preset, sans être rechargé ;
  - seuls les plugins absents de la chaîne actuelle sont chargés.
- L'état de chaque plugin est maintenant gardé avec le preset (à l'enregistrement, ou lu 1,5 s après le premier rappel d'un ancien preset) : le passage suivant est direct.
- Testé sur la chaîne de démonstration : 0 relecture de piste, seuls les plugins nouveaux chargés, chaîne finale identique au preset.

## 1.18.107 (5 déc. 2026)
- Changement de preset quasi instantané quand deux presets ne diffèrent que par les réglages du split (mute, niveau, pan, phase des voies dans Merge, ex. 1A voie A / 1B voie B) : les curseurs du Merge sont réglés directement au lieu de recharger l'effet. Avant, recharger le Merge faisait relire toute la piste par REAPER, Ampire et ses captures NAM compris (~1 s).
- Même chose au rappel d'un preset de même forme hors chemin rapide (après ouverture du projet).

## 1.18.106 (30 nov. 2026)
- Bypass automatique : un bloc éteint est maintenant vraiment coupé par REAPER (case décochée, plus aucun calcul), sauf les delays, reverbs et effets de type freeze (Eight Echo, Holyverb, Lascaux, Timeless, Space Sonar, Echoflex, Backdraft, Freeze Shimmer, Textural…) qui gardent l'interrupteur de la pédale pour que les queues s'éteignent naturellement. Le plugin reste chargé : rallumage au footswitch aussi rapide qu'avant. Corrige les craquements dus à Ampire éteint qui continuait de calculer sa capture NAM.
- Un interrupteur de pédale resté coupé (anciens projets et presets, clic dans la pédale) est remis sur ON et le bloc est coupé par REAPER à la place.
- Le choix manuel (clic droit > Bypass mode) reste prioritaire.
- Fenêtre d'ajout d'un effet : s'ouvre directement sur l'onglet NINE HANDS | DSP (au lieu de All).

## 1.18.105 (30 nov. 2026)
- Taille de la fenetre : a chaque ouverture d'un projet, d'une chaine ou d'un preset, la fenetre s'ouvre a la taille par defaut choisie (clic droit > Plugin size > Default size). Une taille choisie pour une seule fenetre reste valable jusqu'a la fermeture de REAPER.

Tenu à chaque modification (NINE HANDS | DSP). Le plus récent en haut.

## 1.18.104 — 30 nov. 2026
- Couleurs A B C D E F (BANKS > Colours and glow) communes à tous les presets et toutes les banks : choisir la couleur d'une lettre l'applique au preset de cette lettre dans les 16 banks (couleur propre retirée).
- Ces couleurs sont enregistrées dans la bibliothèque partagée (tous les Octopus) et dans l'export des banks.

## 1.18.103 — 30 nov. 2026
- Split : le Merge recevait +8 dB sur chaque voie au lieu de 0 dB (valeur normalisée de REAPER mal convertie pour les curseurs JS) → gain en trop en split. Niveau et pan du Merge désormais écrits et lus en valeurs réelles (dB, -100..100). Les splits existants à +8,0 dB sur les trois voies sont remis à 0 dB automatiquement.
- Renommage du preset dans l'en-tête : plus de cadre ni de fond, même police et même position que le nom affiché (le texte ne se décale plus).

## 1.18.102 — 30 nov. 2026
- Presets et banks communs à tous les Octopus : bibliothèque `banks.octobank` dans `%APPDATA%\Nine Hands DSP\Octopus\`, écrite dès qu'un preset change (enregistrement, nom, couleur, import) et relue quand un autre Octopus la modifie.
- À la première ouverture, si la bibliothèque existe, elle remplace les presets du projet ; ceux-ci sont d'abord copiés dans `Octopus\Backups\`. Sans bibliothèque, elle est créée à partir des presets du projet.
- REAPER marque le projet comme modifié quand un preset change (avant, fermer sans enregistrer pouvait perdre les presets).

## 1.18.101 — 23 nov. 2026
- Changement entre deux presets de la même chaîne sans lecture de la piste : comparaison des presets enregistrés, ON/OFF direct, seuls les blocs aux réglages différents rechargés.
- Ligne d'état : temps du changement et blocs rechargés.

## 1.18.100 — 23 nov. 2026
- État d'Octopus mis en cache (plus recompressé à chaque demande de REAPER).
- Rappel de preset sans point d'annulation ; lecture de la piste en une passe.

## 1.18.99 — 23 nov. 2026
- Tuiles de Breath (EQ, air), Hush (dynamique), Patina (drive, grain) ; descriptions au survol manquantes ajoutées.

## 1.18.98 — 23 nov. 2026
- Changement de preset : effets identiques gardés et déplacés, seuls les autres rechargés.

## 1.18.97 — 21 nov. 2026
- Agrandissement sans zoom ni rognage (plus de proportions imposées à la fenêtre, garde-fou).

## 1.18.96 — 20 nov. 2026
- Icônes et familles pour 509, Backdraft, Grinder, Lascaux, LMix, LoudMix, MasterMix, PreMix, QMix, Spindeck, Timeless, Tolana.

## 1.18.95 — 20 nov. 2026
- Le coin bas droit agrandit Octopus jusqu'à la taille de l'écran ; centrage seulement en plein écran.
