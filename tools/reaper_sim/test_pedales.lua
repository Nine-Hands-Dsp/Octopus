-- Essai du script « Pédales » avec une API REAPER simulée, SANS SWS ni js_ReaScriptAPI : toute fonction absente fait échouer
local path = arg[1]
local fails = 0
local function check(ok, what) print((ok and "  OK   " or "  FAIL ") .. what); if not ok then fails = fails + 1 end end
local EV = "        E 1680 b0 1e 7f\n        E 2031 b0 1e 00\n        E 1917 b0 1f 7f\n        e 1979 b0 1f 00\n        E 11184 b0 7b 00\n"
local CFG = "        CFGEDITVIEW 0 0.024272 56 12 0 -1 0 0 0 0.5\n        KEYSNAP 0\n        TRACKSEL 189\n        CFGEDIT 1 1 0 1 0 0 1 1 1 1 1 0.25 2266 142 3692 949 0 0 0 0 0 0 0 1 0 0.5 0 0 1 64\n"
local function item(mid) return "<ITEM\n  POSITION 0\n  <SOURCE MIDI\n        HASDATA 1 960 QN\n" .. mid .. "  >\n>\n" end
local st
local function run(section)
  local R = {
    get_action_context = function() return true, path, section or 32060, 66211 end,
    MIDIEditor_GetActive = function() return st.editor end, MIDIEditor_GetTake = function() return st.editor and "take" end,
    ValidatePtr = function(p) return p == "take" end, GetMediaItemTake_Item = function() return "item" end,
    GetItemStateChunk = function() return true, st.chunk end, SetItemStateChunk = function(_, s) st.chunk = s; st.sets = st.sets + 1; return true end,
    SetToggleCommandState = function(_, _, v) st.on = v end, RefreshToolbar2 = function() end, MIDIEditor_OnCommand = function(_, c) st.cmd = c end,
    UpdateArrange = function() end, MB = function(t) st.mb = t end, ColorFromNative = function(c) return c & 255, (c >> 8) & 255, (c >> 16) & 255 end,
    ColorToNative = function(a, b, c) return a | b << 8 | c << 16 end, GetThemeColor = function(k) return st.theme[k] end, SetThemeColor = function(k, v) st.theme[k] = v end,
    GetSelectedTrack = function() end, CountTracks = function() return 1 end, GetTrack = function() return "tr" end,
    GetSetMediaTrackInfo_String = function() return true, "{X}" end, CountTrackMediaItems = function() return 1 end, GetParentTrack = function() return "home" end,
    GetMediaTrackInfo_Value = function() return 2 end, SetMediaTrackInfo_Value = function() st.unfold = true end, TrackList_AdjustWindows = function() end,
    SelectAllMediaItems = function() end, SetMediaItemSelected = function() end, GetTrackMediaItem = function() return "item" end,
    Main_OnCommand = function(c) if c == 40153 then st.editor = "ed" end end,
  }
  setmetatable(R, { __index = function(_, k) if k == "JS_Window_GetClientRect" then return nil end error("fonction absente : " .. k) end })
  reaper = R; dofile(path)
end
local function lanes() local t = {} for a in st.chunk:gmatch("VELLANE [^\n]*") do t[#t + 1] = a end return table.concat(t, "|") end
local function new(mid, ed) st = { chunk = item(mid), editor = ed ~= false and "ed" or nil, sets = 0, theme = { midi_ccbut = 4801859, midi_ccbut_text = 3223085, midi_ccbut_arrow = 0 } } end

new(EV .. "        VELLANE -1 9 0 0 1\n" .. CFG); run()
check(lanes() == "VELLANE 30 328 0 0 1|VELLANE 31 328 0 0 1" and st.on == 1 and st.cmd == 40466, "allumé : " .. lanes())
check(st.chunk:find(CFG, 1, true) and st.chunk:find(EV, 1, true), "événements et réglages de l'objet intacts")
check(st.theme.midi_ccbut_text == (236 | 238 << 8 | 242 << 16), "noms éclaircis avec le thème Studio Console")
run(); check(lanes() == "VELLANE -1 0 0 0 1" and st.on == 0, "nouveau clic : lignes fermées")
run(); check(lanes():find("VELLANE 30 328", 1, true) == 1 and st.on == 1, "encore un clic : rouvertes")
new(EV); run(); check(lanes() == "VELLANE 30 275 0 0 1|VELLANE 31 275 0 0 1" and st.chunk:match("0 0 1\n  >\n>\n$"), "objet jamais ouvert")
new("        E 0 90 3c 60\n" .. EV .. CFG); run(); check(lanes():find("VELLANE 30 164", 1, true) == 1, "avec des notes : moitié de la hauteur : " .. lanes())
new("        E 0 90 3c 60\n"); run(); check(st.sets == 0 and st.mb and st.on == 0, "aucun CC : message, objet intact")
new(EV .. CFG, false); run(0); check(st.unfold and st.on == 1 and lanes():find("VELLANE 30", 1, true) == 1, "depuis la fenêtre principale : dossier déplié, fenêtre MIDI ouverte sur les CC")
new(EV .. "        VELLANE 30 300 0 0 1\n        VELLANE 31 300 0 0 1\n" .. CFG, false); run(0); check(lanes():find("VELLANE 30 300", 1, true) == 1 and st.on == 1, "déjà affichées et ouvertes par le script : pas refermées")
print(fails == 0 and "SCRIPT OK" or (fails .. " ECHEC(S)")); os.exit(fails == 0)
