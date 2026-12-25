-- NINE HANDS | DSP - vues de la fenêtre MIDI (installé par Octopus)
-- Partagé par les trois boutons de la barre d'outils : Batterie, Piano roll, CC.
--   CC       : lignes CC de l'objet en plein écran ; nouveau clic = retour aux notes
--   Piano    : piano roll, toutes les notes ; quitte la vue CC
--   Batterie : notes nommées en losanges, lignes utilisées ; quitte la vue CC
-- Aucune extension de REAPER n'est nécessaire (ni SWS, ni js_ReaScriptAPI).
-- La vue CC s'ouvre d'elle-même seulement sur la piste « Octopus MIDI » (géré par Octopus) ; les noms des lignes sont
-- écrits par Octopus (clic droit > MIDI > CC names).

local want = NH_VUE or "cc"
local r = reaper
local TITLE = "Vue MIDI"
local MIN = 24                                   -- en dessous, une ligne est considérée comme fermée
local NORMAL = "VELLANE -1 100 0 0 1"            -- vue notes : une ligne de vélocité en bas
local MODES = { drum = { 40450, 40043, 40454 }, piano = { 40449, 40042, 40452 } }

-- piste Octopus MIDI -----------------------------------------------------
local function isOctopusMidi(tr)
  if not tr then return false end
  local ok, v = r.GetSetMediaTrackInfo_String(tr, "P_EXT:nh_octopus_midi", "", false)
  return ok and v ~= ""
end

local function findOctopusMidi()
  local sel = r.GetSelectedTrack(0, 0)
  if sel then
    if isOctopusMidi(sel) then return sel end
    local nxt = r.GetTrack(0, math.floor(r.GetMediaTrackInfo_Value(sel, "IP_TRACKNUMBER")))
    if nxt and isOctopusMidi(nxt) then return nxt end
  end
  for i = 0, r.CountTracks(0) - 1 do
    local t = r.GetTrack(0, i)
    if isOctopusMidi(t) then return t end
  end
end

local function openOctopusMidi()
  local tr = findOctopusMidi()
  if not tr then r.MB("Aucune piste « Octopus MIDI » dans ce projet.", TITLE, 0); return end
  local n = r.CountTrackMediaItems(tr)
  if n == 0 then
    r.MB("La piste « Octopus MIDI » n'a encore rien enregistré.\n\nArme la piste d'Octopus et enregistre : les appuis du pédalier y seront rangés.", TITLE, 0)
    return
  end
  local parent = r.GetParentTrack(tr)
  if parent and r.GetMediaTrackInfo_Value(parent, "I_FOLDERCOMPACT") > 0 then
    r.SetMediaTrackInfo_Value(parent, "I_FOLDERCOMPACT", 0)
    r.TrackList_AdjustWindows(false)
  end
  r.SelectAllMediaItems(0, false)
  for i = 0, n - 1 do r.SetMediaItemSelected(r.GetTrackMediaItem(tr, i), true) end
  r.UpdateArrange()
  r.Main_OnCommand(40153, 0)                     -- Item: Open in built-in MIDI editor
  return r.MIDIEditor_GetActive()
end

-- état texte de l'objet MIDI ----------------------------------------------
local function split(s, sep)
  local t = {}
  for line in (s:gsub("\r", "") .. sep):gmatch("(.-)%" .. sep) do t[#t + 1] = line end
  while #t > 0 and t[#t] == "" do t[#t] = nil end
  return t
end

local function words(s) local t = {} for w in s:gmatch("%S+") do t[#t + 1] = w end return t end

-- blocs <SOURCE MIDI : première et dernière ligne
local function sources(l)
  local out, i = {}, 1
  while i <= #l do
    if l[i]:match("^%s*<SOURCE MIDI") then
      local depth, j = 0, i
      while j <= #l do
        if l[j]:match("^%s*<") then depth = depth + 1
        elseif l[j]:match("^%s*>%s*$") then depth = depth - 1; if depth == 0 then break end end
        j = j + 1
      end
      if l[j] then out[#out + 1] = { i, j }; i = j end
    end
    i = i + 1
  end
  return out
end

local function content(l, a, b)                   -- CC de l'objet (120-127 : messages de service)
  local set, list, depth = {}, {}, 0
  for i = a + 1, b - 1 do
    if l[i]:match("^%s*<") then depth = depth + 1
    elseif l[i]:match("^%s*>%s*$") then depth = depth - 1
    elseif depth == 0 then
      local k = words(l[i])
      if #k >= 5 and (k[1] == "E" or k[1] == "e" or k[1] == "Em" or k[1] == "em") then
        local st, d1 = tonumber(k[3], 16), tonumber(k[4], 16)
        if st and d1 and (st & 0xF0) == 0xB0 and d1 < 120 and not set[d1] then set[d1] = true; list[#list + 1] = d1 end
      end
    end
  end
  table.sort(list)
  return set, list
end

local function lanesOf(l, a, b)                   -- lignes ouvertes : texte, numéro, hauteur
  local t = {}
  for i = a, b do
    local k = words(l[i])
    if k[1] == "VELLANE" then t[#t + 1] = { text = table.concat(k, " "), lane = tonumber(k[2]) or -1, h = tonumber(k[3]) or 0 } end
  end
  return t
end

local function viewHeight(ed, l, a, b)
  if r.JS_Window_GetClientRect then               -- plus précis si l'extension est là, jamais obligatoire
    local ok, _, top, _, bottom = r.JS_Window_GetClientRect(ed)
    if ok then return math.abs(bottom - top) end
  end
  local v = tonumber(r.GetExtState("NH_Octopus", "view"))         -- mesurée par Octopus (fenêtre agrandie comprise)
  if v and v >= 200 then return math.floor(v) end
  for i = a, b do
    local k = words(l[i])
    if k[1] == "CFGEDIT" and tonumber(k[17]) and tonumber(k[15]) then
      local h = math.abs(tonumber(k[17]) - tonumber(k[15]))
      if h >= 200 and h <= 4000 then return h end
    end
  end
  return 700
end

local function setLanes(l, a, b, lanes)           -- remplace les lignes affichées, renvoie le nouveau tableau
  local out, done, hasOld = {}, false, false
  local function put() if not done then for _, v in ipairs(lanes) do out[#out + 1] = v end done = true end end
  for i = a, b do if l[i]:match("^%s*VELLANE ") then hasOld = true end end
  for i = 1, #l do
    if i > a and i <= b then
      if l[i]:match("^%s*VELLANE ") then put()
      else
        if not hasOld and (l[i]:match("^%s*CFGEDIT") or i == b) then put() end
        out[#out + 1] = l[i]
      end
    else out[#out + 1] = l[i] end
  end
  return out
end

-- boutons ------------------------------------------------------------------
local _, _, section, cmdId = r.get_action_context()
local names = split(r.GetExtState("NH_Octopus", "cmds"), "|")          -- CC | batterie | piano, écrits par Octopus
local function command(i, mine)
  if want == mine and section == 32060 and cmdId and cmdId > 0 then return cmdId end
  return names[i] and r.NamedCommandLookup(names[i]) or 0
end
local function setButton(cmd, on)
  if not cmd or cmd <= 0 then return end
  r.SetToggleCommandState(32060, cmd, on and 1 or 0)
  r.RefreshToolbar2(32060, cmd)
end
local function buttons(cc)
  local drum = r.GetToggleCommandStateEx(32060, 40043) == 1
  local piano = r.GetToggleCommandStateEx(32060, 40042) == 1
  setButton(command(1, "cc"), cc)
  setButton(command(2, "drum"), drum and not cc)
  setButton(command(3, "piano"), piano and not cc)
end

-- noms des lignes illisibles avec certains thèmes (gris foncé sur gris foncé) : éclaircis, en mémoire seulement
local function readable()
  if not (r.GetThemeColor and r.SetThemeColor) then return end
  local function luma(key) local a, b, c = r.ColorFromNative(r.GetThemeColor(key, 0)) return 0.3 * a + 0.59 * b + 0.11 * c end
  if math.abs(luma("midi_ccbut_text") - luma("midi_ccbut")) < 60 and luma("midi_ccbut") < 128 then
    r.SetThemeColor("midi_ccbut_text", r.ColorToNative(236, 238, 242), 0)
    r.SetThemeColor("midi_ccbut_arrow", r.ColorToNative(236, 238, 242), 0)
  end
end

-- principal --------------------------------------------------------------
local function valid(t) return t and r.ValidatePtr(t, "MediaItem_Take*") end
local editor, opened = r.MIDIEditor_GetActive(), false
local take = editor and r.MIDIEditor_GetTake(editor)
if not valid(take) or section == 0 then
  if want ~= "cc" then return end
  editor = openOctopusMidi(); opened = true
  take = editor and r.MIDIEditor_GetTake(editor)
  if not valid(take) then return end
end

local item = r.GetMediaItemTake_Item(take)
local octo = isOctopusMidi(r.GetMediaItem_Track(item))
local ok, chunk = r.GetItemStateChunk(item, "", false)
if not ok then return end
local l = split(chunk, "\n")
local src = sources(l)

local function ext(key, v)
  if v then r.GetSetMediaItemInfo_String(item, "P_EXT:" .. key, v, true); return v end
  local _, s = r.GetSetMediaItemInfo_String(item, "P_EXT:" .. key, "", false)
  return s or ""
end

-- où en est l'objet : vue CC (bouton ou Octopus), lignes d'un autre objet restées ouvertes
local any, full, foreign = false, true, false
for _, s in ipairs(src) do
  local set, list = content(l, s[1], s[2])
  local lanes, sum, stray = lanesOf(l, s[1], s[2]), 0, false
  for _, v in ipairs(lanes) do
    sum = sum + v.h
    if v.lane >= 0 and v.lane < 120 and not set[v.lane] then stray = true end
    if not set[v.lane] or v.h < MIN then full = false end
  end
  if #list > 0 then any = true end
  if #lanes ~= #list or #list == 0 then full = false end
  if stray and sum > (viewHeight(editor, l, s[1], s[2]) - 150) * 0.6 then foreign = true end
end
local mark = ext("nh_cc_view")
local isCc = mark == "1" or (mark == "" and full)

local function write(lanesFor)
  for n = #src, 1, -1 do
    local lanes = lanesFor(src[n][1], src[n][2])
    if #lanes > 0 then l = setLanes(l, src[n][1], src[n][2], lanes) end
  end
  r.SetItemStateChunk(item, table.concat(l, "\n") .. "\n", false)
end

local function showNotes()
  local keep = split(ext("nh_lanes"), "|")
  if #keep == 0 then keep = { NORMAL } end
  write(function() return keep end)
  ext("nh_cc_view", "0")
end

local function showCc()
  if not octo and not isCc and not foreign and src[1] then      -- lignes à retrouver en revenant aux notes
    local t = {}
    for _, v in ipairs(lanesOf(l, src[1][1], src[1][2])) do t[#t + 1] = v.text end
    ext("nh_lanes", table.concat(t, "|"))
  end
  readable()
  write(function(a, b)
    local _, list = content(l, a, b)
    local lanes = {}
    local h = #list > 0 and math.max(40, (viewHeight(editor, l, a, b) - 150) // #list) or 0
    for _, cc in ipairs(list) do lanes[#lanes + 1] = ("VELLANE %d %d 0 0 1"):format(cc, h) end
    return lanes
  end)
  ext("nh_cc_view", "1")
  if octo then r.MIDIEditor_OnCommand(editor, 40466) end         -- View: Zoom to content
end

local cc = false
if want == "cc" then
  if isCc and not opened then showNotes()
  elseif any then showCc(); cc = true
  else
    if foreign then showNotes() end
    r.MB("Cet objet MIDI ne contient aucun CC : il n'y a que ses notes à afficher.", TITLE, 0)
  end
else
  if isCc or foreign then showNotes() end
  for _, c in ipairs(MODES[want]) do r.MIDIEditor_OnCommand(editor, c) end
  if foreign then r.MIDIEditor_OnCommand(editor, 40466) end
end
r.UpdateArrange()
buttons(cc)
