-- NINE HANDS | DSP - bouton de la fenêtre MIDI (CC : lignes CC en plein écran, nouveau clic = notes) - installé par Octopus
NH_VUE = "cc"
dofile(debug.getinfo(1, "S").source:match("^@?(.*[/\\])") .. "NH_Midi_Vue.lua")
