-- NINE HANDS | DSP - bouton de la fenêtre MIDI (Piano roll : toutes les notes) - installé par Octopus
NH_VUE = "piano"
dofile(debug.getinfo(1, "S").source:match("^@?(.*[/\\])") .. "NH_Midi_Vue.lua")
