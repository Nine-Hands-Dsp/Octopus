# Textes de la notice d'Octopus (lu par tools/manual.py). Conformes au code livré : PluginEditor.cpp, OctopusEngine.cpp, PluginProcessor.cpp.
COVER_SUB = "Contrôleur de chaîne d'effets"

# repères de la vue d'ensemble (1249 x 934)
MARKS = [(1, 74, 130), (2, 190, 130), (3, 518, 130), (4, 624, 130), (5, 814, 130), (6, 973, 130), (7, 1112, 130), (8, 277, 209), (9, 75, 274),
         (10, 625, 363), (11, 229, 709), (12, 138, 868), (13, 330, 822), (14, 624, 822), (15, 1204, 902)]

def story():
    f = []; add = f.append
    # ------------------------------------------------------------------ 1
    add(H1("1. Présentation"))
    add(P("<b>Octopus</b> n'est pas un effet : c'est l'<b>écran de commande de votre chaîne d'effets dans REAPER</b>. Insérez-le sur la piste guitare : chaque effet de la piste devient un bloc coloré, de IN à OUT, comme sur l'écran d'un multi-effet au sol."))
    add(P("Tout ce que vous faites sur l'écran se fait au même moment dans la chaîne d'effets de la piste, et ce que vous changez dans REAPER apparaît aussitôt sur l'écran. Le son, lui, traverse Octopus sans être modifié et sans latence."))
    add(H2("Ce qu'il apporte"))
    f.extend(ul("<b>96 presets</b> (16 banks de 6) qui gardent chacun une chaîne complète, avec un changement instantané au pied.",
        "<b>6 scènes par preset</b> : couplet, refrain, solo... dans un même preset.",
        "<b>6 footswitchs</b> à la souris ou depuis un pédalier MIDI, en mode PRESET, STOMP ou SCENE.",
        "<b>Les réglages de tous vos plugins à l'écran</b>, avec leur nom, leur rôle et leur valeur, et une pédale d'expression sur celui que vous voulez.",
        "<b>Des voies parallèles</b> pour empiler deux ou trois amplis, avec leur mixeur.",
        "<b>Un accordeur intégré</b>, monophonique, polyphonique ou stroboscopique.",
        "<b>Des presets au même volume</b> : un niveau par preset, et une égalisation automatique."))
    add(note("Octopus fonctionne <b>uniquement dans REAPER</b>, qui laisse un plugin piloter la chaîne d'effets de sa piste. Dans un autre logiciel, son écran l'indique simplement."))
    # ------------------------------------------------------------------ 2
    add(H1("2. Installation"))
    add(table([["Système", "Où copier Octopus.vst3 (le dossier entier)"],
        ["Windows", "C:\\Program Files\\Common Files\\VST3"],
        ["macOS", "/Library/Audio/Plug-Ins/VST3 ou ~/Library/Audio/Plug-Ins/VST3<br/>Si macOS le bloque : Réglages Système &gt; Confidentialité et sécurité &gt; Autoriser."]], [32 * mm, W - 32 * mm]))
    add(Spacer(1, 3 * mm))
    add(P("Dans REAPER : <b>Options &gt; Preferences &gt; Plug-ins &gt; VST &gt; Re-scan</b>. Octopus apparaît sous le nom <b>VST3: Octopus (Nine Hands DSP)</b>. Insérez-le <b>en premier</b> sur la piste guitare : son accordeur entend ainsi la guitare avant tout effet."))
    # ------------------------------------------------------------------ 3
    add(H1("3. Votre premier preset"))
    f.extend(ol("Insérez Octopus sur la piste guitare. Les effets déjà présents s'affichent sous forme de blocs.",
        "Cliquez sur <b>+</b>, choisissez vos effets dans l'ordre de la chaîne, puis <b>ADD</b>.",
        "Réglez-les : <b>double-clic</b> sur un bloc pour ouvrir le plugin, ou clic droit &gt; <b>Parameters on screen</b> pour ses réglages dans Octopus.",
        "Cliquez sur <b>SAVE</b> &gt; <b>Save as...</b> &gt; <b>Bank 1</b> &gt; <b>1A</b>.",
        "Allumez ou coupez quelques blocs, changez un réglage, puis enregistrez en <b>1B</b>. Les footswitchs A et B passent maintenant de l'un à l'autre."))
    add(PageBreak())
    # ------------------------------------------------------------------ 4
    add(H1("4. Vue d'ensemble"))
    add(img(annotated(), W * 0.80)); add(Spacer(1, 3 * mm))
    add(table([["N°", "Élément", "Rôle"],
        ["1", "Preset", "Preset chargé (1A à 16F), dans sa couleur. Clic : choisir sa couleur."],
        ["2", "Nom et ligne d'état", "Clic sur le nom : le renommer. <b>EDITED</b> s'affiche quand le son n'est plus celui du preset. En dessous : la piste, la scène ou la dernière action."],
        ["3", "Mini accordeur", "La note jouée, en vert quand elle est juste. Clic : ouvrir l'accordeur."],
        ["4", "BANK", "Bank des footswitchs. Flèches : précédente ou suivante."],
        ["5", "PRESET, STOMP, SCENE", "Ce que font les footswitchs (chapitres 8 à 10)."],
        ["6", "STUDIO", "Autre façon de charger les presets (chapitre 8)."],
        ["7", "SAVE, BANKS", "Enregistrer ; ouvrir le panneau des banks."],
        ["8", "Bloc", "Un effet, coloré selon sa famille, gris quand il est coupé."],
        ["9", "IN / OUT", "Trajet du signal. Un <b>REC</b> rouge apparaît sous IN quand la piste est armée et clignote pendant l'enregistrement."],
        ["10", "Add", "Ajouter un effet."],
        ["11", "Cases A à F", "Ce que commande chaque footswitch. Un clic agit comme le pied ; clic droit : son menu."],
        ["12", "Footswitchs A à D", "Allumés dans la couleur du preset, des blocs ou de la scène."],
        ["13", "Marquages E et F", "A + B appuyés ensemble = E, C + D = F."],
        ["14", "Accordeur", "Clic : ouvrir ou fermer l'accordeur."],
        ["15", "Coin", "À tirer pour agrandir la fenêtre."]], [11 * mm, 46 * mm, W - 57 * mm]))
    add(PageBreak())
    # ------------------------------------------------------------------ 5
    add(H1("5. Les blocs"))
    add(side([H2("À la souris"),
        *ul("<b>Clic</b> : allumer ou couper l'effet.", "<b>Double-clic</b> : ouvrir la fenêtre du plugin.", "<b>Glisser</b> : déplacer l'effet. Une barre bleue montre où il ira.",
            "<b>Clic droit</b> : son menu.", "<b>Suppr</b> : retirer l'effet qui est sous la souris."),
        H2("Son menu"),
        P("Il ouvre les réglages à l'écran ou la fenêtre du plugin, attribue le bloc à un footswitch en mode STOMP, crée une voie parallèle, déplace, insère un effet avant ou après, ou retire le bloc."),
        H2("Longues chaînes"),
        P("Octopus montre 7 blocs par rangée et 3 rangées. Au-delà, la molette fait défiler l'écran.")], menu("menu_block"), 0.47, "Clic droit sur un bloc."))
    add(H2("Couper un effet sans couper sa queue"))
    add(P("Un delay, une reverb ou un freeze est coupé avec <b>son propre interrupteur</b> : les répétitions et la queue s'éteignent naturellement. Les autres effets sont coupés par REAPER et ne consomment plus rien. Pour changer ce choix sur un plugin : clic droit &gt; <b>Bypass mode</b>."))
    add(H1("6. Ajouter des effets"))
    add(side([P("Cliquez sur <b>+</b>, ou clic droit sur un bloc &gt; <b>Insert an effect before / after</b>."),
        *ul("<b>Cliquez les plugins l'un après l'autre</b> : ils sont numérotés dans l'ordre de vos clics. <b>ADD</b> ou Entrée les insère tous. Un double-clic en ajoute un tout de suite.",
            "Le bouton à côté du titre choisit <b>l'endroit</b> : au début, avant un bloc ou à la fin.",
            "<b>L'étoile</b> range un plugin dans <b>Favorites</b>.",
            "<b>A - Z | TYPE</b> : par ordre alphabétique ou par famille.",
            "<b>La flèche ronde</b> relit la liste après l'installation d'un plugin.")], screen("add"), 0.5, "Trois effets choisis, prêts à être ajoutés avant Small Tone."))
    # ------------------------------------------------------------------ 7
    add(CondPageBreak(130 * mm))
    add(H1("7. Régler un effet"))
    add(P("Clic droit sur un bloc &gt; <b>Parameters on screen</b>. Chaque réglage a son nom, une ligne qui dit ce qu'il fait, sa valeur et les deux bouts de sa course."))
    add(fig(screen("params"), "Réglages d'Echoflex. Mix est commandé par une pédale d'expression, de 20 à 75 %.", 0.66))
    f.extend(ul("<b>Tirez la barre</b>, ou avancez pas à pas avec <b>-</b> et <b>+</b> (maintenus : les pas s'enchaînent).",
        "Un sélecteur montre <b>une case par position</b>.",
        "La <b>molette</b> et les flèches changent de page. <b>WINDOW</b> ouvre le plugin, <b>BYPASS</b> le coupe, <b>MIDI</b> montre ses réglages MIDI.",
        "Seuls les réglages qui servent s'affichent : ceux d'une bande éteinte ou d'un module inactif apparaissent quand vous l'allumez."))
    add(H2("Presets du plugin"))
    add(P("<b>PRESETS</b> liste les presets d'usine et les vôtres. <b>SAVE USER</b> enregistre les réglages actuels sous le nom de votre choix : ce preset est ensuite proposé dans tous vos projets. Clic droit sur l'un de vos presets : le remplacer, le renommer ou l'effacer."))
    add(CondPageBreak(84 * mm))
    add(H2("Pédale d'expression"))
    add(side([*ol("Clic droit sur un réglage &gt; <b>Learn the expression pedal</b>.", "Bougez la pédale d'un bout à l'autre.", "Tirez les deux triangles bleus pour choisir le <b>minimum</b> et le <b>maximum</b>."),
        P("Le menu permet aussi de prendre la valeur en cours comme minimum ou maximum, d'échanger les deux, ou de retirer la pédale. L'attribution est gardée avec le preset quand vous l'enregistrez."),
        P("<b>Sens de la pédale</b> : s'il est à l'envers, <b>Invert the expression pedal</b> (ou <b>EXPRESSION PEDAL</b> en bas de BANKS). Ce choix vaut pour toutes les sessions et pour toutes les pédales NINE HANDS | DSP pilotées par Octopus.")],
        menu("menu_param"), 0.42))
    # ------------------------------------------------------------------ 8
    add(PageBreak())
    add(H1("8. Presets et banks"))
    add(P("Un preset garde <b>toute la chaîne</b> : les plugins, leur ordre, leurs réglages, les blocs allumés, les voies parallèles, les scènes, les attributions des footswitchs, la pédale d'expression et le niveau. Vos presets sont <b>communs à tous vos projets</b> et à tous les Octopus."))
    f.extend(ul("<b>Rappeler</b> : footswitch A à F en mode PRESET, clic sur une case, <b>LOAD</b> dans BANKS, ou Program Change.",
        "<b>Enregistrer</b> : <b>SAVE</b>. Un preset existant n'est jamais remplacé sans confirmation.",
        "<b>EDITED</b> : le son n'est plus celui du preset (bloc allumé, effet ajouté, potard tourné). Il disparaît si vous remettez le réglage à sa valeur. Pour revenir au son enregistré : <b>LOAD</b> dans BANKS.",
        "<b>Preset vide</b> : le rappeler donne un écran vide, prêt à recevoir une nouvelle chaîne."))
    add(H2("Changement instantané, ou STUDIO"))
    add(P("En usage normal, les 6 presets de la bank sont chargés d'avance : passer de l'un à l'autre prend quelques millisecondes, et les queues de delay et de reverb continuent pendant 6 secondes. Quand vous changez de bank, le preset demandé arrive d'abord, les cinq autres suivent en arrière-plan."))
    add(P("Avec <b>STUDIO</b> allumé, la chaîne reste visible sur la piste elle-même et chaque preset y est rechargé. C'est plus lent, mais pratique pour travailler la chaîne dans REAPER, ou sur un ordinateur qui a peu de mémoire."))
    add(H2("Le panneau BANKS"))
    add(fig(screen("banks"), "Bank 1, nommée « Concert » : cinq presets, dont un avec 4 scènes.", 0.76))
    add(table([["Commande", "Ce qu'elle fait"],
        ["-  0.0 dB  +", "Niveau du preset, de -24 à +24 dB. Molette sur la valeur : pas à pas. Clic sur la valeur : retour à 0."],
        ["MATCH LEVELS", "Met tous les presets de la bank au même volume que celui en cours. Jouez quelques secondes : Octopus rejoue votre guitare dans chaque preset et règle leurs niveaux."],
        ["UNDO, REDO", "Annule ou refait un SAVE, PASTE, CLEAR, RENAME, un déplacement, IMPORT, MATCH LEVELS, ou une scène enregistrée, renommée ou effacée."],
        ["Glisser une carte", "Sur un autre preset : les deux s'échangent. Sur une bank : le preset va à la première place libre."],
        ["Nom de la bank", "Clic sur le nom, à côté de « BANK 01 », pour le changer. Il s'affiche aussi dans la case de la bank."],
        ["Carrés d'une bank", "Un par preset enregistré, de A à F, dans la couleur du mode allumé au moment du SAVE : bleu PRESET, orange STOMP, vert SCENE."],
        ["COLOURS AND GLOW", "Couleur et halo de chaque footswitch en mode PRESET, et de l'accordeur."],
        ["EXPORT, IMPORT", "Écrit tous les presets dans un fichier .octobank, ou les remplace par ceux d'un fichier. Vos presets d'avant sont gardés dans le dossier Backups."],
        ["PROGRAM CHANGE", "Allume ou coupe le rappel des presets par Program Change."]], [40 * mm, W - 40 * mm]))
    add(note("<b>Vos presets sont protégés.</b> Octopus en garde une copie par jour (les 10 dernières) dans le dossier <b>Backups</b>, à côté de sa bibliothèque : sous Windows, %APPDATA%\\Nine Hands DSP\\Octopus."))
    # ------------------------------------------------------------------ 9
    add(H1("9. Scènes"))
    add(P("Une scène est une <b>variante du même preset</b> : d'autres blocs allumés, quelques réglages différents, un autre niveau. Un preset en a jusqu'à six. On passe de l'une à l'autre au pied sans rien recharger."))
    add(fig(screen("scene"), "Mode SCENE : le preset Clean Ambient sur sa scène C, « Solo ».", 0.80))
    add(CondPageBreak(110 * mm))
    add(side([H2("Créer une scène"),
        *ol("Cliquez sur <b>SCENE</b>. La scène <b>A</b> est le son du preset.", "Allumez ou coupez des blocs, tournez des réglages.", "Clic droit sur <b>B</b> &gt; <b>Save the current sound in scene B</b>.", "Donnez-lui un nom avec <b>Rename the scene</b>."),
        H2("À savoir"),
        *ul("Dans une scène, <b>SAVE</b> enregistre la scène, pas le preset.",
            "Un réglage corrigé dans A puis enregistré <b>suit dans toutes les scènes</b>, sauf celles où vous l'aviez changé.",
            "Une scène rappelée est toujours celle qui a été enregistrée. Si des réglages n'étaient pas enregistrés, la ligne d'état le dit.",
            "<b>Level of the scene</b> ajoute quelques dB, par exemple pour un solo.")], menu("menu_scene"), 0.40, "Clic droit sur un footswitch en mode SCENE."))
    add(note("Les scènes d'un preset partagent les mêmes plugins, les mêmes captures et les mêmes IR. Pour changer d'ampli d'une scène à l'autre, mettez les deux amplis dans la chaîne et allumez l'un ou l'autre."))
    # ------------------------------------------------------------------ 10
    add(H1("10. Mode STOMP"))
    add(P("Chaque footswitch allume ou coupe un ou plusieurs blocs. S'il en a plusieurs, un appui les coupe tous si l'un d'eux est allumé, sinon il les allume tous. Sa case montre leurs noms et prend leur couleur."))
    add(fig(screen("stomp"), "Mode STOMP : A pour Doorn, B pour Wharry et Small Tone, C pour les ambiances, D pour le tap tempo.", 0.80))
    add(CondPageBreak(85 * mm))
    add(side([H2("Attribuer des blocs"), P("Clic droit sur un footswitch &gt; <b>STOMP : blocks switched by...</b> : cochez les blocs, le menu reste ouvert. Ou clic droit sur un bloc &gt; <b>Assign to footswitch</b>. Les attributions sont gardées avec le preset."),
        H2("Tap tempo"), P("Clic droit &gt; <b>STOMP : tap tempo</b>. Appuyez en rythme : Octopus règle le <b>tempo de REAPER</b>, et tous les effets synchronisés suivent. Le tap tempo ne fait rien pendant un enregistrement, pour ne pas décaler la prise."),
        H2("Footswitchs E et F"), P("Appuyez <b>A et B ensemble</b> pour E, <b>C et D ensemble</b> pour F, à moins d'un quart de seconde. Ils marchent comme les autres dans les trois modes.")], menu("menu_stomp"), 0.52, "Les blocs commandés par le footswitch C."))
    # ------------------------------------------------------------------ 11
    add(H1("11. Voies parallèles"))
    add(P("Séparez la chaîne en deux ou trois voies pour empiler deux amplis, ou mélanger un son saturé et un son clair. Un groupe commence au point <b>Y</b> et finit au point <b>M</b>."))
    add(pair(screen("split"), screen("mixer"), "À gauche, Ampire et Anode en parallèle. À droite, leur mixeur, ouvert d'un clic sur M."))
    f.extend(ul("<b>Créer</b> : clic droit sur un bloc &gt; <b>Split here</b>, ou glissez un bloc juste sous un autre. Glissez-en un sous la dernière voie pour en ajouter une troisième.",
        "<b>Mixer</b> : clic sur <b>M</b>. Niveau, pan, phase (Ø) et mute de chaque voie ; double-clic sur un curseur : 0 dB ou centre. Si deux amplis ensemble perdent leurs graves, inversez la phase de l'un.",
        "<b>Écouter une seule voie</b> : clic sur sa lettre A, B ou C.",
        "<b>Passer d'une voie à l'autre au pied</b> : clic droit sur Y ou M &gt; <b>Switch path A / B with footswitch</b>.",
        "<b>Replier</b> le groupe en un seul bloc : clic sur <b>Y</b>."))
    # ------------------------------------------------------------------ 12
    add(H1("12. Accordeur"))
    add(P("Cliquez sur le symbole de l'accordeur, entre B et C, ou sur le mini accordeur de l'en-tête. Au pied : clic droit sur ce symbole &gt; <b>MIDI Learn</b>. Pendant l'accordage, n'importe quel footswitch le ferme, et votre preset ne change pas."))
    add(pair(screen("tuner_mono"), screen("tuner_poly"), "Accordeur en MONO, et en POLY : toutes les cordes à la fois."))
    f.extend(ul("<b>Mode</b> (premier mot en haut) : MONO, POLY ou STROBE.", "<b>Accordage</b> : 6, 7 et 8 cordes, basse, accordages bas et les vôtres créés dans CHROMA.",
        "<b>A 440</b> : La de référence, de 430 à 450 Hz.", "<b>MUTE</b> : coupe le son pendant l'accordage."))
    # ------------------------------------------------------------------ 13
    add(H1("13. Pédalier MIDI"))
    add(H2("Brancher le pédalier"))
    add(P("Clic droit &gt; <b>MIDI</b> &gt; <b>MIDI controller</b> &gt; votre pédalier. Octopus le reçoit alors directement, dans tous vos projets : la piste garde l'entrée de la guitare. Il doit être activé dans REAPER (Preferences &gt; MIDI Devices)."))
    add(H2("Attribuer une commande"))
    add(P("Clic droit sur un footswitch &gt; <b>MIDI Learn</b>, puis appuyez sur le commutateur du pédalier. Les autres commandes sont dans le menu <b>MIDI</b>."))
    add(table([["Commande", "Comment la piloter"],
        ["Footswitchs A à D", "MIDI Learn sur chacun."], ["Footswitchs E et F", "Rien à apprendre : A et B reçus ensemble, C et D reçus ensemble."],
        ["Bank précédente, suivante", "MIDI &gt; Learn : Bank down, Bank up."], ["Modes", "MIDI &gt; Learn : PRESET / STOMP mode, SCENE mode."],
        ["Accordeur, tap tempo", "MIDI &gt; Learn : Tuner on / off, Tap tempo."], ["Presets A à D de chaque bank", "Program Change 1 à 64 : 1 à 4 = 1A à 1D, 5 à 8 = 2A à 2D..."],
        ["Presets E et F de chaque bank", "Program Change 65 à 96 : 65 et 66 = 1E et 1F, 67 et 68 = 2E et 2F..."]], [56 * mm, W - 56 * mm]))
    add(Spacer(1, 2 * mm))
    f.extend(ul("<b>Commutateurs qui alternent 127 et 0</b> : cochez <b>MIDI footswitch latching</b>, sinon un appui sur deux est ignoré.",
        "<b>MIDI monitor</b> affiche sur la ligne d'état tout ce que le pédalier envoie : pratique pour comprendre pourquoi une commande ne répond pas.",
        "<b>Clear one MIDI assignment</b> efface une seule attribution, sans toucher aux autres.",
        "<b>Chocolate pedal : CubeSuite profiles</b> charge un profil .fcp dans un pédalier M-VAVE Chocolate Plus, sans ouvrir CubeSuite."))
    add(H2("Enregistrer les appuis avec la prise"))
    add(P("Quand la piste est armée, la piste <b>Octopus MIDI</b> (cachée dans le dossier de la piste guitare) enregistre vos appuis. À la relecture, les changements de preset et les effets tenus au pied reviennent au même moment. Vous pouvez les retoucher dans la fenêtre MIDI de REAPER, où chaque ligne porte le nom de sa commande."))
    add(H2("Fenêtre MIDI de REAPER"))
    add(P("Octopus ajoute trois boutons à la fin de la barre d'outils de cette fenêtre. Relancez REAPER une fois après l'installation pour les voir."))
    f.extend(ul("<b>Batterie</b> : notes nommées, seulement les lignes utilisées. <b>Piano</b> : piano roll complet.",
        "<b>CC</b> : les lignes CC de l'objet en plein écran. Un nouveau clic revient aux notes.",
        "La piste Octopus MIDI s'ouvre directement sur ses lignes CC, les autres pistes sur leurs notes."))
    # ------------------------------------------------------------------ 14
    add(H1("14. Couleurs et fenêtre"))
    add(side([H2("Couleurs et halo"), P("Clic droit sur un footswitch &gt; <b>Color &amp; Glow</b> : couleurs rapides, vos propres couleurs, teinte, saturation, luminosité, et <b>GLOW</b> pour la force du halo. Un clic sur le code permet de taper une couleur exacte."),
        P("La couleur d'un footswitch vaut pour toutes les banks. Pour donner une couleur à un seul preset, cliquez sur son étiquette en haut à gauche.")], crop("colour", 503, 209, 888, 586), 0.40))
    add(H2("Taille de la fenêtre"))
    add(P("Clic droit hors de l'écran &gt; <b>Plugin Size</b> : <b>60 %</b>, <b>75 %</b> ou <b>100 %</b>. Le coin en bas à droite agrandit librement la fenêtre ; elle ne descend pas sous 60 %. La taille choisie est enregistrée avec le projet."))
    add(P("<b>Default Size</b> choisit la taille par défaut d'Octopus (<b>This Plugin</b>) ou de tous les plugins NINE HANDS | DSP (<b>All My Plugins</b>). <b>Glow Intensity</b> règle la lumière des footswitchs : 25, 50, 75 ou 100 %."))
    # ------------------------------------------------------------------ 15
    add(PageBreak())
    add(H1("15. Conseils"))
    f.extend(ul("<b>Sur scène</b> : une bank par morceau, ou un preset par morceau avec une scène par partie.",
        "<b>Avant un concert</b> : MATCH LEVELS sur chaque bank, puis EXPORT pour garder une copie de vos presets.",
        "<b>Guitare 7 cordes et accordages bas</b> : placez le noise gate avant la saturation, et choisissez l'accordage dans l'accordeur pour que le mode POLY suive vos cordes.",
        "<b>Voies parallèles</b> : préférez des amplis et des IR sans latence. REAPER ne recale pas une voie en retard sur l'autre.",
        "<b>Mode STUDIO</b> : si vous voyez <b>Nine Hands Level</b> au bout de la chaîne, laissez-le. C'est lui qui applique le niveau du preset.",
        "<b>Un effet manque</b> : la ligne d'état nomme le plugin absent ; le reste du preset est chargé normalement."))
    # ------------------------------------------------------------------ 16
    add(KeepTogether([H1("16. Caractéristiques techniques"), table([
        ["Format", "VST3, Windows 64 bits et macOS (Apple Silicon et Intel)"], ["Version", VERSION], ["Logiciel hôte", "REAPER 7 conseillé (6.37 au minimum, sans la liste des plugins installés)"],
        ["Son", "Mono ou stéréo, transmis sans modification, latence nulle"], ["Presets", "16 banks de 6 presets, 6 scènes par preset, fichiers .octobank"],
        ["Niveau par preset", "-24 à +24 dB ; égalisation selon la mesure ITU-R BS.1770"], ["Voies parallèles", "3 voies au maximum par groupe ; niveau de -60 à +12 dB, pan, phase, mute"],
        ["Accordeur", "MONO, POLY, STROBE ; La de référence de 430 à 450 Hz"], ["MIDI", "MIDI Learn sur toutes les commandes, Program Change 1 à 96, momentané ou à accrochage"],
        ["Fenêtre", "60, 75, 100 %, ou libre jusqu'à la taille de l'écran"]], [42 * mm, W - 42 * mm], header=False)]))
    return f
