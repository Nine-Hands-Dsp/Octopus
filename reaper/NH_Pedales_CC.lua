-- NINE HANDS | DSP - Pédales (CC) - installé par Octopus
-- Bouton de la fenêtre MIDI de REAPER : affiche seulement les lignes CC des appuis enregistrés du pédalier, en grand ;
-- nouveau clic : les lignes se ferment. Aucune extension de REAPER n'est nécessaire (ni SWS, ni js_ReaScriptAPI).
-- Les noms des lignes sont écrits par Octopus (clic droit > MIDI > CC names).
-- Lancé depuis la fenêtre principale : ouvre d'abord la piste « Octopus MIDI ».

local r = reaper
local TITLE = "Pédales (CC)"
local MIN = 24                                   -- en dessous, une ligne est considérée comme fermée

-- piste Octopus MIDI -----------------------------------------------------
local function isOctopusMidi(tr)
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
local function split(s)
  local t = {}
  for line in (s:gsub("\r", "") .. "\n"):gmatch("(.-)\n") do t[#t + 1] = line end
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

local function content(l, a, b)
  local set, list, notes, depth = {}, {}, false, 0
  for i = a + 1, b - 1 do
    if l[i]:match("^%s*<") then depth = depth + 1
    elseif l[i]:match("^%s*>%s*$") then depth = depth - 1
    elseif depth == 0 then
      local k = words(l[i])
      if #k >= 5 and (k[1] == "E" or k[1] == "e" or k[1] == "Em" or k[1] == "em") then
        local st, d1, d2 = tonumber(k[3], 16), tonumber(k[4], 16), tonumber(k[5], 16)
        if st and d1 and d2 then
          st = st & 0xF0
          if st == 0xB0 and d1 < 120 and not set[d1] then set[d1] = true; list[#list + 1] = d1 end
          if st == 0x90 and d2 > 0 then notes = true end
        end
      end
    end
  end
  table.sort(list)
  return set, list, notes
end

local function shown(l, a, b)                     -- lignes ouvertes, et vrai si ce sont exactement les CC de l'objet
  local set, list = content(l, a, b)
  local n, good = 0, true
  for i = a, b do
    local k = words(l[i])
    if k[1] == "VELLANE" then
      n = n + 1
      if not set[tonumber(k[2])] or (tonumber(k[3]) or 0) < MIN then good = false end
    end
  end
  return good and n == #list and n > 0
end

local function viewHeight(ed, l, a, b)
  if r.JS_Window_GetClientRect then               -- plus précis si l'extension est là, jamais obligatoire
    local ok, _, top, _, bottom = r.JS_Window_GetClientRect(ed)
    if ok then return math.abs(bottom - top) end
  end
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
  local out, done = {}, false
  local function put() if not done then for _, v in ipairs(lanes) do out[#out + 1] = v end done = true end end
  local hasOld = false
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

-- bouton -------------------------------------------------------------------
local _, _, section, cmdId = r.get_action_context()
local function setButton(on)
  if not cmdId or cmdId <= 0 then return end
  r.SetToggleCommandState(section, cmdId, on and 1 or 0)
  r.RefreshToolbar2(section, cmdId)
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
  editor = openOctopusMidi(); opened = true
  take = editor and r.MIDIEditor_GetTake(editor)
  if not valid(take) then return end
end

local item = r.GetMediaItemTake_Item(take)
local ok, chunk = r.GetItemStateChunk(item, "", false)
if not ok then return end
local l = split(chunk)
local src = sources(l)

local allShown, any = true, false
for _, s in ipairs(src) do
  local _, list = content(l, s[1], s[2])
  if #list > 0 then any = true; if not shown(l, s[1], s[2]) then allShown = false end end
end
if not any then
  setButton(false)
  r.MB("Cet objet MIDI ne contient aucun appui de pédale (CC).", TITLE, 0)
  return
end

local close = allShown and not opened
readable()
for n = #src, 1, -1 do
  local a, b = src[n][1], src[n][2]
  local _, list, notes = content(l, a, b)
  if #list > 0 then
    local lanes = {}
    if close then lanes[1] = "VELLANE -1 0 0 0 1"
    elseif not shown(l, a, b) then
      local room = viewHeight(editor, l, a, b) - 150
      if notes then room = room // 2 end
      local h = math.max(40, math.floor(room / #list))
      for _, cc in ipairs(list) do lanes[#lanes + 1] = ("VELLANE %d %d 0 0 1"):format(cc, h) end
    end
    if #lanes > 0 then l = setLanes(l, a, b, lanes) end
  end
end
r.SetItemStateChunk(item, table.concat(l, "\n") .. "\n", false)
if not close then r.MIDIEditor_OnCommand(editor, 40466) end   -- View: Zoom to content
r.UpdateArrange()
setButton(not close)
