-- VI-Stance phone app (vise-stance): replaces VI-Stance's F6 panel with an app on the in-game phone.
--
-- This file is installed as VI-Stance's UI template (plugins/vi-stance/ui/vi_stance.luau). The
-- VI-Stance plugin copies it to scripts/vi_stance.luau at startup and fills in the two values
-- below: the address of its read-only status block and its session. The app itself is
-- scripts/lib/vise_stance_app.luau; the plugin is not changed.
--
-- Commands go to the plugin the way its own panel sends them: through this script's store
-- (vise.storage, scripts/.data/vi_stance.json), key "commands" only. Nothing else may be stored
-- here: the plugin refuses the whole file when it holds another key.

local ADDRESS = "@STANCE_ADDRESS@"
local SESSION = "@STANCE_SESSION@"

local ok, App = pcall(require, "vise_stance_app")
if not ok or type(App) ~= "table" then
    vise.log("vise_stance: scripts/lib/vise_stance_app.luau is missing or broken: " .. tostring(App))
    return
end

local app = App.new({
    address = ADDRESS,
    session = SESSION,
    read = function(address: string, size: number): buffer?
        local okr, b = pcall(vise.memory.read, address, size)
        return if okr then b else nil
    end,
    load = function(): any
        local okg, v = pcall(vise.storage.get, "commands")
        return if okg then v else nil
    end,
    send = function(list: any): boolean
        local oks, r = pcall(vise.storage.set, "commands", list)
        return oks and r ~= false
    end,
})

vise.on_tick(function(dt: number)
    app.tick(dt)
end)

vise.on_unload(function(reason: string)
    app.unload(reason)
end)
