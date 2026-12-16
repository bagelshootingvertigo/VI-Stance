--!nonstrict
-- vise_stance_settings.luau: the Stance phone app's switches in the game's Settings, tab "Mod settings" (VI-Stance, MIT).
--
-- Offers a section "Stance phone app" to the Mod settings tab of the game's Settings (vise-apps 0.2.0: the
-- plugin vise-mod-settings.asi) with one switch per part of the phone app
-- (height, camber, track, wheel size, wheel width, automatic, sequence, profile). A part switched off
-- is not offered on the phone; F6 keeps every part. Camber and wheel width are off at first, as they
-- are usually set with F6.
--
-- The choice is kept in this script's own store (scripts/.data/vise_stance_settings.json) and sent to
-- the app (which runs in ui/vi_stance.luau) on VISE's event bus as "vise_stance.parts", a table of
-- part = boolean: when this script loads, when a switch changes and when the app asks with
-- "vise_stance.parts?". The panel script's store is not used: the plugin reads it and accepts only
-- its commands there.
--
-- The tab and this script talk on the event bus ("vise-mod-settings:ask" / "offer" / "set" / "gone"), so
-- nothing of vise-apps is required: without it the parts chosen last stay (camber and wheel width off).
--
-- Needs scripts/lib/vise_stance_app.luau (the part names and their words in the game's languages).

local App = require("vise_stance_app")

local PARTS: { string } = App.PARTS
local DEFAULT: { [string]: boolean } = App.PART_DEFAULT
local LABEL: { [string]: string } = App.PART_LABEL
local tr = App.tr

local function log(msg: string)
    vise.log("vise_stance_settings: " .. msg)
end

-- what was chosen last, else the defaults
local offered: { [string]: boolean } = {}
do
    local ok, saved = pcall(vise.storage.get, "parts")
    for _, p in PARTS do
        local v = if ok and type(saved) == "table" then saved[p] else nil
        offered[p] = if type(v) == "boolean" then v else DEFAULT[p]
    end
end

local function publish()
    pcall(vise.events.emit, "vise_stance.parts", table.clone(offered))
end

pcall(vise.events.on, "vise_stance.parts?", function()
    publish()
end)
publish()

-- ---------------------------------------------------------- the Mod settings tab

local ID = "vise_stance"

local function offer()
    local rows = {}
    for _, p in PARTS do
        table.insert(rows, { key = p, label = tr(LABEL[p]), on = offered[p] })
    end
    pcall(vise.events.emit, "vise-mod-settings:offer", { id = ID, title = tr("set_section"), rows = rows })
end

pcall(vise.events.on, "vise-mod-settings:ask", function()
    offer()
end)

pcall(vise.events.on, "vise-mod-settings:set", function(p: any)
    if type(p) ~= "table" or p.id ~= ID or type(p.key) ~= "string" or DEFAULT[p.key] == nil or type(p.on) ~= "boolean" then
        return
    end
    if offered[p.key] ~= p.on then
        offered[p.key] = p.on
        pcall(vise.storage.set, "parts", table.clone(offered))
        log(string.format("the phone %s %s", if p.on then "offers" else "no longer offers", p.key))
        publish()
    end
    offer()
end)

local lang_raw: any = false
local lang_timer = 0.0

-- The words follow the game's language: offered again when it changes.
local function language_step(dt: number)
    lang_timer -= dt
    if lang_timer > 0 then
        return
    end
    lang_timer = 5
    local ok, n = pcall(vise.native.call, App.HASH["LOCALIZATION::GET_CURRENT_LANGUAGE"], "->i32")
    if not ok then
        n = nil
    end
    if n ~= lang_raw then
        lang_raw = n
        App.set_language(App.language_from_game(n))
        offer()
    end
end

local on: { string } = {}
for _, p in PARTS do
    table.insert(on, p .. (if offered[p] then " on" else " off"))
end
log(App.VERSION .. ": the phone's parts for the Settings' Mod settings tab: " .. table.concat(on, ", "))
offer()

vise.on_tick(function(dt: number)
    if type(dt) ~= "number" or dt ~= dt or dt < 0 then
        return
    end
    if not vise.native.available() then
        return
    end
    language_step(math.min(dt, 1))
end)

vise.on_unload(function(reason: string)
    if reason ~= "shutdown" then
        pcall(vise.events.emit, "vise-mod-settings:gone", { id = ID })
    end
end)
