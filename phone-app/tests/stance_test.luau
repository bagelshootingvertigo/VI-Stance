-- Runs ui/vi_stance.luau (with scripts/lib/vise_stance_app.luau) against a fake VISE and a fake
-- VI-Stance plugin that reads the commands file and writes the status block the way VI-Stance
-- 0.8.1-alpha.1 does (src/ui_transport.cpp, src/plugin.cpp, src/airfit_runtime.inl: read, not copied).
-- What it can't show: the phone, the game's drawing and the real plugin in game.
-- Run from the vise-stance folder: luau_runner tests\stance_test.luau scripts\lib <vise lib dir>

local passed, failed = 0, 0
local function check(cond: any, what: string)
    if cond then
        passed += 1
    else
        failed += 1
        print("  FAIL: " .. what)
    end
end

local function joaat(s: string): number
    local h = 0
    for i = 1, #s do
        h = bit32.band(h + string.byte(string.lower(s), i), 0xFFFFFFFF)
        h = bit32.band(h + bit32.lshift(h, 10), 0xFFFFFFFF)
        h = bit32.bxor(h, bit32.rshift(h, 6))
    end
    h = bit32.band(h + bit32.lshift(h, 3), 0xFFFFFFFF)
    h = bit32.bxor(h, bit32.rshift(h, 11))
    return bit32.band(h + bit32.lshift(h, 15), 0xFFFFFFFF)
end

local function deep_copy(v: any): any
    if type(v) ~= "table" then
        return v
    end
    local t = {}
    for k, x in v do
        t[k] = deep_copy(x)
    end
    return t
end

local ADDRESS = "@STANCE_ADDRESS@" -- the template is loaded as it is: the fake plugin answers to these
local SESSION = "@STANCE_SESSION@"
local NO_HANDLE = string.rep("\0", 16)
local PED, PHONE = "PLAYER-PED-00001", "PHONE-ENTITY-001"

local W: any = {}

-- ------------------------------------------------------------------ the fake VI-Stance plugin

local P: any = {}
local function plugin_reset()
    P = {
        online = true, selected = true, loaded = true, applied = true,
        ack = 0, rev = 0, gen = 0x1122334455, plate = "VI 4711",
        v = { front_height = 0, front_camber = 0, front_width = 0, rear_height = 0, rear_camber = 0, rear_width = 0,
            front_diameter = 100, front_wheel_width = 100, rear_diameter = 100, rear_wheel_width = 100 },
        saved = nil :: any,
        feedback = "Ready. F6 opens VI-Stance.",
        air = { automatic = false, order = 0, duration = 2000, moving = 0, stopped = 0, parked = -1, selected = -1,
            transition = 0, presets = { {}, {}, {} } },
        refused = {} :: { string }, -- why a commands file was refused
        done = {} :: { string }, -- commands carried out
    }
end
plugin_reset()

local SIX = { "front_height", "front_camber", "front_width", "rear_height", "rear_camber", "rear_width" }
local LIMITS = {
    front_height = { 5, -200, 200, 0 }, rear_height = { 5, -200, 200, 0 },
    front_width = { 5, -200, 200, 0 }, rear_width = { 5, -200, 200, 0 },
    front_camber = { 1, -150, 150, 0 }, rear_camber = { 1, -150, 150, 0 },
    front_diameter = { 1, 75, 120, 100 }, rear_diameter = { 1, 75, 120, 100 },
    front_wheel_width = { 1, 75, 150, 100 }, rear_wheel_width = { 1, 75, 150, 100 },
}

local function word_ok(s: any): boolean
    return type(s) == "string" and #s <= 64 and string.find(s, "^[A-Za-z0-9_]+$") ~= nil
end

-- As the plugin's parser takes the store: key "commands" only, entries of exactly id (a whole
-- number > 0, rising), generation and session (16 hex digits) and command (a word).
local function parse_store(store: any): ({ any }?, string?)
    if store == nil then
        return {}, nil
    end
    for k in store do
        if k ~= "commands" then
            return nil, "unknown store field " .. tostring(k)
        end
    end
    local list = store.commands
    if list == nil then
        return {}, nil
    end
    if type(list) ~= "table" or #list > 32 then
        return nil, "bad list"
    end
    local last = 0
    for _, r in list do
        local n = 0
        for k in r do
            n += 1
            if k ~= "id" and k ~= "generation" and k ~= "session" and k ~= "command" then
                return nil, "unknown command field " .. tostring(k)
            end
        end
        if n ~= 4 then
            return nil, "incomplete command"
        end
        if type(r.id) ~= "number" or r.id ~= math.floor(r.id) or r.id <= last then
            return nil, "bad or unordered id"
        end
        last = r.id
        if not (word_ok(r.generation) and #r.generation == 16 and string.find(r.generation, "^%x+$")) then
            return nil, "bad generation"
        end
        if not (word_ok(r.session) or r.session == SESSION) or #r.session ~= 16 then
            return nil, "bad session"
        end
        if not word_ok(r.command) then
            return nil, "bad command " .. tostring(r.command)
        end
    end
    return list, nil
end

local function gen_text(): string
    return string.format("%016x", P.gen)
end

local function execute(c: string)
    table.insert(P.done, c)
    local name, op = string.match(c, "^(.-)_(%a+)$")
    local lim = name and LIMITS[name]
    if lim and (op == "up" or op == "down" or op == "reset") then
        if op == "reset" then
            P.v[name] = lim[4]
        else
            P.v[name] = math.clamp(P.v[name] + (if op == "up" then lim[1] else -lim[1]), lim[2], lim[3])
        end
        P.air.transition = 0
        P.feedback = "Setting updated."
        return
    end
    local A = P.air
    if c == "save" then
        P.saved = deep_copy(P.v)
        P.feedback = "Profile saved."
    elseif c == "load" then
        if P.saved then
            P.v = deep_copy(P.saved)
            P.feedback = "Profile reloaded."
        else
            P.feedback = "No saved profile for this vehicle."
        end
    elseif c == "reset" then
        for k, l in LIMITS do
            P.v[k] = l[4]
        end
        P.feedback = "All ten settings reset."
    elseif c == "erase" then
        P.saved = nil
        for k, l in LIMITS do
            P.v[k] = l[4]
        end
        A.presets = { {}, {}, {} }
        P.feedback = "Profile deleted; settings reset."
    elseif string.match(c, "^air_save_%d$") then
        local i = tonumber(string.sub(c, -1)) :: number
        local p = { saved = true }
        for j, k in SIX do
            p[j] = P.v[k]
        end
        A.presets[i] = p
        P.feedback = "Airfit preset " .. i .. " saved."
    elseif string.match(c, "^air_apply_%d$") then
        local i = tonumber(string.sub(c, -1)) :: number
        if not A.presets[i].saved then
            P.feedback = "Save this Airfit preset first"
            return
        end
        for j, k in SIX do
            P.v[k] = A.presets[i][j]
        end
        A.selected = i - 1
        A.transition = 3
        P.feedback = "Moving to Airfit preset " .. i .. "."
    elseif c == "air_auto" then
        local nxt = not A.automatic
        if nxt and (not A.presets[A.moving + 1].saved or not A.presets[A.stopped + 1].saved) then
            P.feedback = "Save the selected moving, stopped and Parked presets first"
            return
        end
        A.automatic = nxt
        P.feedback = "Airfit settings saved."
    elseif c == "air_moving" then
        A.moving = (A.moving + 1) % 3
        P.feedback = "Airfit settings saved."
    elseif c == "air_stopped" then
        A.stopped = (A.stopped + 1) % 3
        P.feedback = "Airfit settings saved."
    elseif c == "air_parked" then
        A.parked = (A.parked + 2) % 4 - 1
        P.feedback = "Airfit settings saved."
    elseif c == "air_order_all" or c == "air_order_front" or c == "air_order_rear" then
        A.order = if c == "air_order_all" then 0 elseif c == "air_order_front" then 1 else 2
        P.feedback = "Airfit settings saved."
    elseif c == "air_slower" or c == "air_faster" then
        A.duration = math.clamp(A.duration + (if c == "air_slower" then 250 else -250), 250, 10000)
        P.feedback = "Airfit settings saved."
    else
        P.feedback = "Unknown UI command ignored."
    end
end

local function publish()
    local b = buffer.create(512)
    P.rev += 2
    buffer.writeu32(b, 0, P.rev)
    buffer.writeu32(b, 4, 0x56535436)
    buffer.writeu32(b, 8, 4)
    buffer.writeu32(b, 12, (if P.online then 1 else 0) + (if P.selected then 2 else 0) + (if P.loaded then 4 else 0)
        + (if P.applied then 8 else 0))
    buffer.writeu32(b, 16, P.ack)
    for i, k in SIX do
        buffer.writei32(b, 20 + (i - 1) * 4, P.v[k])
    end
    buffer.writeu32(b, 44, P.gen % 4294967296)
    buffer.writeu32(b, 48, math.floor(P.gen / 4294967296))
    buffer.writestring(b, 52, SESSION)
    buffer.writestring(b, 68, P.plate)
    buffer.writestring(b, 96, string.sub(P.feedback, 1, 127))
    buffer.writei32(b, 224, P.v.front_diameter)
    buffer.writei32(b, 228, P.v.front_wheel_width)
    buffer.writei32(b, 232, P.v.rear_diameter)
    buffer.writei32(b, 236, P.v.rear_wheel_width)
    local A = P.air
    buffer.writeu32(b, 256, (if A.automatic then 1 else 0) + (if A.transition > 0 then 4 else 0))
    buffer.writei32(b, 260, A.order)
    buffer.writei32(b, 264, A.duration)
    buffer.writei32(b, 268, A.moving + 1)
    buffer.writei32(b, 272, A.stopped + 1)
    buffer.writei32(b, 276, A.selected + 1)
    local mask = 0
    for i = 1, 3 do
        if A.presets[i].saved then
            mask += bit32.lshift(1, i - 1)
            for j = 1, 6 do
                buffer.writei32(b, 296 + (i - 1) * 24 + (j - 1) * 4, A.presets[i][j])
            end
        end
    end
    buffer.writeu32(b, 280, mask)
    buffer.writei32(b, 288, if A.transition > 0 then 1000 - A.transition * 250 else 0)
    buffer.writei32(b, 432, A.parked + 1)
    buffer.writei32(b, 436, 1)
    P.block = b
end

-- One plugin tick: the commands file read (every tick here; 20 ms in game), then the block written.
local last_text = nil
local function plugin_tick()
    if W.plugin_gone then
        P.block = nil
        return
    end
    local list, why = parse_store(W.disk.vi_stance)
    if list == nil then
        table.insert(P.refused, why :: string)
    else
        for _, r in list do
            if r.session == SESSION and r.id > P.ack then
                if r.command == "ui_open" or r.command == "ui_close" then
                    table.insert(P.done, r.command)
                elseif r.generation ~= gen_text() then
                    P.feedback = "Vehicle changed; previous action ignored."
                elseif P.selected then
                    execute(r.command)
                end
                P.ack = r.id
            end
        end
    end
    if P.air.transition > 0 then
        P.air.transition -= 1
        if P.air.transition == 0 then
            P.feedback = "Airfit preset reached."
        end
    end
    publish()
end

-- ------------------------------------------------------------------ fake game

local N: { [string]: (...any) -> ...any } = {}
N["PLAYER::PLAYER_PED_ID"] = function()
    return PED
end
N["MOBILE::_GET_MOBILE_PHONE_MODEL_FOR_PED"] = function()
    return 0x1234
end
N["ENTITY::_GET_ENTITY_ATTACHED_TO_PED_RIGHT_HAND"] = function()
    return if W.phone_open then PHONE else NO_HANDLE
end
N["ENTITY::_GET_ENTITY_ATTACHED_TO_PED_LEFT_HAND"] = function()
    return NO_HANDLE
end
N["ENTITY::GET_ENTITY_MODEL"] = function(h)
    return if h == PHONE then 0x1234 elseif h == "CAR-ENTITY-00001" then (W.car_model or "0x4c4f57") else 0 -- the car: 64 bits, as text (the app pads it)
end
N["ENTITY::DOES_ENTITY_EXIST"] = function(h)
    return (h == PHONE and W.phone_open) or (h == "CAR-ENTITY-00001" and (W.in_car or W.parked))
end
N["GRAPHICS::_ALLOCATE_RENDER_TARGET"] = function()
    W.rts += 1
    return 5
end
N["GRAPHICS::_DEALLOCATE_RENDER_TARGET"] = function()
    W.rts -= 1
end
N["GRAPHICS::_UPDATE_RENDER_TARGET_ON_ENTITY"] = function(e, slot, rt)
    W.rt_on = rt
    return 0
end
N["HUD::_GET_ENTITY_RENDER_TARGET_ID"] = function()
    return 3
end
N["HUD::GET_DEFAULT_SCRIPT_RENDERTARGET_RENDER_ID"] = function()
    return 0
end
N["HUD::SET_TEXT_RENDER_ID"] = function(id)
    W.render_id = id
end
N["GRAPHICS::GET_ACTUAL_SCREEN_RESOLUTION"] = function(bw, bh)
    buffer.writei32(bw, 0, 1920)
    buffer.writei32(bh, 0, 1080)
end
N["GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD"] = function(x, y, z, bx, by)
    if not W.project then
        return false
    end
    -- 0.3.15: the phone's face, as seen on a screen held up: about 10 cm make a fifth of the screen
    buffer.writef32(bx, 0, 0.6 + x * 2.5)
    buffer.writef32(by, 0, 0.45 - z * 2.5)
    return true
end
N["ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS"] = function(h, x, y, z)
    if h == "CAR-ENTITY-00001" or W.project then
        return x, y, z
    end
    return 0, 0, 0
end
N["LOCALIZATION::GET_CURRENT_LANGUAGE"] = function()
    return W.lang
end
N["PAD::IS_CONTROL_PRESSED"] = function(_pad, h)
    return W.controls[h] == true and not W.disabled[h]
end
N["PAD::DISABLE_CONTROL_ACTION"] = function(_pad, h)
    W.disabled[h] = true
    W.blocked += 1
end
N["MISC::GET_FRAME_COUNT"] = function()
    return W.frame_no
end
N["GRAPHICS::_IS_TEXTURE_IN_DICT"] = function()
    return true
end
N["GRAPHICS::SET_SCRIPT_GFX_DRAW_ORDER"] = function() end
N["GRAPHICS::_DRAW_SCRIPT_SPRITE_WITH_UV"] = function(key, hash, x, y, w, h, rot, r, g, b, a, u1, v1, u2, v2)
    assert(type(key) == "string" and w >= 0 and h >= 0, "sprite arguments")
    if DUMP and W.render_id == 5 then
        table.insert(W.spr, string.format("%.5f %.5f %.5f %.5f %.4f %d %d %d %d %.6f %.6f %.6f %.6f", x, y, w, h, rot or 0, r, g, b, a, u1, v1, u2, v2))
    end
    W.sprites[W.render_id] = (W.sprites[W.render_id] or 0) + 1
    if key == "0x00000000ABCDCA45" then
        W.car_pic = { x = x, y = y, w = w, h = h, u1 = u1, v1 = v1, u2 = u2, v2 = v2 }
    end
    if key == "0x00000000ABCDA1A1" then
        W.rim_pics = (W.rim_pics or 0) + 1
        W.rim_pic = { x = x, y = y, w = w, h = h, u1 = u1, v1 = v1, u2 = u2, v2 = v2 }
    end
end


-- 0.2.0: the car you sit in. Its frame is the world's (it stands at the origin, front to +y). A low
-- coupe 4.5 m long; its wheels' hubs move in its frame as the fake plugin's heights change (lowered:
-- the ground comes up), their radius with the diameter.
local CAR = "CAR-ENTITY-00001"
local function wheel_of(front: boolean): (number, number, number)
    local h = if front then P.v.front_height else P.v.rear_height
    local d = if front then P.v.front_diameter else P.v.rear_diameter
    local r = 0.33 * d / 100
    return (if front then 1.4 else -1.35), -0.17 - h / 1000, r
end
local function car_top(y: number): number?
    if y < -2.25 or y > 2.25 then
        return nil
    end
    local t = (y + 2.25) / 4.5
    local z = 0.25
    if t > 0.84 then
        z -= (t - 0.84) / 0.16 * 0.2 -- the bonnet down to the nose
    elseif t < 0.06 then
        z -= (0.06 - t) / 0.06 * 0.08
    end
    if t > 0.28 and t < 0.76 then -- the cabin
        local u = (t - 0.28) / 0.48
        local rise = if u < 0.35 then u / 0.35 elseif u > 0.6 then 1 - (u - 0.6) / 0.4 else 1
        z = math.max(z, 0.25 + 0.55 * rise)
    end
    return z
end
local function car_bot(y: number): number?
    if y < -2.25 or y > 2.25 then
        return nil
    end
    for _, front in { true, false } do
        local wy, wz, r = wheel_of(front)
        local d = y - wy
        if math.abs(d) < r then
            return math.min(-0.3, wz - math.sqrt(r * r - d * d)) -- the tyre
        end
    end
    return -0.3 + (if y > 1.9 or y < -2.0 then 0.08 else 0)
end
local rays: { [number]: any } = {}
local next_ray = 1
N["PED::GET_VEHICLE_PED_IS_USING"] = function()
    return if W.in_car then CAR else NO_HANDLE
end
N["PLAYER::GET_PLAYERS_LAST_VEHICLE"] = function()
    return if W.parked then CAR else NO_HANDLE
end
-- 0.3.3: the rims; W.rim is the item fitted
N["VEHICLE::_IS_MOD_INSTALLED_ON_VEHICLE"] = function(v, item)
    W.rim_asks = (W.rim_asks or 0) + 1
    return if item == W.rim then 0x7FF600000001 else 0x7FF600000000 -- as VISE gives it: only the low byte is the answer
end
N["VEHICLE::_GET_VEHICLE_MOD_ITEM_SLOT"] = function()
    return 0x5FBD8E4D
end
N["VEHICLE::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE"] = function(v, slot)
    W.rim_asks = (W.rim_asks or 0) + 1
    return if slot == 0x5FBD8E4D then (W.rim or 0) else 0
end
N["MISC::GET_MODEL_DIMENSIONS"] = function(model, bmin, bmax)
    assert(model == (W.car_model or "0x00000000004C4F57"), "the car's model, 64 bits: " .. tostring(model))
    buffer.writef32(bmin, 0, -0.95)
    buffer.writef32(bmin, 4, -2.4)
    buffer.writef32(bmin, 8, -0.55)
    buffer.writef32(bmax, 0, 0.95)
    buffer.writef32(bmax, 4, 2.4)
    buffer.writef32(bmax, 8, 0.85)
end
N["VEHICLE::GET_DISPLAY_NAME_FROM_VEHICLE_MODEL"] = function(model)
    return if model == "0x00000000004C4F57" then 0x7E57 else 0
end
N["VISE::_GET_TEXT_LABEL"] = function(label, out, size)
    if label ~= 0x7E57 then
        return 0
    end
    local s = "Testwagen GT"
    buffer.writestring(out, 0, s)
    return #s
end
N["ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS"] = function(h, x, y, z)
    return x, y, z
end
N["ENTITY::GET_ENTITY_BONE_INDEX_BY_NAME"] = function(h, name)
    if W.no_wheel_bones then
        return -1
    end
    return if name == joaat("wheel_lf") then 11 elseif name == joaat("wheel_lr") then 12 else -1
end
N["ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE"] = function(h, i)
    local y, z = wheel_of(i == 11)
    return 0, y, z
end
N["MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD"] = function(x, y, z, bz, bn)
    local _, wz, r = wheel_of(y > 0)
    buffer.writef32(bz, 0, wz - r)
    buffer.writef32(bn, 8, 1)
    return true
end
N["SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE"] = function(x1, y1, z1, x2, y2, z2, flags, ignore)
    assert(ignore == PED, "the rays pass through you")
    W.rays += 1
    local hit = nil
    if W.in_car and not W.rays_blind and math.abs(x1) < 0.95 then
        local z = if z1 > z2 then car_top(y1) else car_bot(y1)
        if z and z >= math.min(z1, z2) and z <= math.max(z1, z2) then
            hit = z
        end
    end
    local id = next_ray
    next_ray += 1
    rays[id] = { x = x1, y = y1, z = hit }
    return id
end
N["SHAPETEST::GET_SHAPE_TEST_RESULT"] = function(id, bhit, bpos, bnrm, bent)
    local r = rays[id]
    rays[id] = nil
    buffer.writei32(bhit, 0, if r.z then 1 else 0)
    if r.z then
        buffer.writef32(bpos, 0, r.x)
        buffer.writef32(bpos, 4, r.y)
        buffer.writef32(bpos, 8, r.z)
        buffer.writestring(bent, 0, CAR)
    end
    return 2
end
local BY_HASH: { [string]: string } = {
    ["0x9F47B86CD5A28148"] = "GRAPHICS::_DRAW_SCRIPT_SPRITE_WITH_UV",
    ["0x42128CC45D5AE796"] = "GRAPHICS::_IS_TEXTURE_IN_DICT",
    ["0xE374C7EB303387C6"] = "GRAPHICS::SET_SCRIPT_GFX_DRAW_ORDER",
    ["0x030EFF3E882056A7"] = "MISC::GET_FRAME_COUNT",
    ["0x6A8DA5B50C5DE432"] = "PAD::IS_CONTROL_PRESSED",
    ["0xF863094301664992"] = "PAD::DISABLE_CONTROL_ACTION",
    ["0x6471F11FF69D8A77"] = "PLAYER::PLAYER_PED_ID",
    ["0xD72A98A81AAF321E"] = "HUD::SET_TEXT_RENDER_ID",
    ["0x92C93F43E72CA7D7"] = "HUD::GET_DEFAULT_SCRIPT_RENDERTARGET_RENDER_ID",
    ["0x1C97BB4B57671734"] = "GRAPHICS::_ALLOCATE_RENDER_TARGET",
    ["0xB349B42239365CDF"] = "GRAPHICS::_DEALLOCATE_RENDER_TARGET",
    ["0x8322B5196D98C143"] = "GRAPHICS::_UPDATE_RENDER_TARGET_ON_ENTITY",
    ["0x05DB53CE80F94EE6"] = "HUD::_GET_ENTITY_RENDER_TARGET_ID",
    ["0x3374F13934AF2850"] = "GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD",
    ["0xB7AE79EB148BBA50"] = "GRAPHICS::GET_ACTUAL_SCREEN_RESOLUTION",
    ["0x4F1ED7B7E7660CD7"] = "ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS",
    ["0x397CA033246E825A"] = "LOCALIZATION::GET_CURRENT_LANGUAGE",
    ["0xF4F4E615D069188D"] = "PLAYER::GET_PLAYERS_LAST_VEHICLE",
    ["0x2A3EF9B7C56C783A"] = "VEHICLE::_IS_MOD_INSTALLED_ON_VEHICLE",
    ["0xAC7E989CA0303B7A"] = "VEHICLE::_GET_VEHICLE_MOD_ITEM_SLOT",
    ["0x5F92584040AFFA8B"] = "VEHICLE::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE",
}

local function native_call(name: string, sig: string, ...: any): ...any
    assert(type(sig) == "string" and string.find(sig, "->", 1, true), "signature for " .. name)
    name = BY_HASH[name] or name
    local f = N[name]
    if f == nil then
        table.insert(W.unknown, name)
        error("unknown native " .. name)
    end
    return f(...)
end

local function world_reset()
    W = {
        disk = {} :: { [string]: any }, -- scripts/.data/<script>.json
        phone_open = false, launches = 0, app_adds = 0, app_removed = 0,
        pad = {} :: { [string]: boolean }, keys = {} :: { [number]: boolean }, controls = {} :: { [number]: boolean },
        disabled = {} :: { [number]: boolean }, axis = {} :: { [string]: number }, pad_connected = true,
        blocked = 0, rts = 0, rt_on = 0, render_id = 0, sprites = {} :: { [number]: number }, frame_no = 100,
        unknown = {} :: { string }, logs = {} :: { string }, frame = {} :: { string }, counts = {} :: { number },
        lang = joaat("de"), plugin_gone = false, memory_reads = 0, spr = {} :: { string },
        f6_just = {} :: { [string]: boolean }, hud = {} :: { any },
        in_car = true, rays = 0, bus = {} :: { [string]: { any } }, bus_sent = {} :: { any },
        -- 0.5.0: the settings script is not loaded in most scenarios; the app is answered with every part on
        parts_answer = { air = true, camber = true, track = true, size = true, rim = true, auto = true, flow = true, profile = true },
        live_bus = false,
    }
end
world_reset()

local function make_vise(store_name: string?): any
    local store_key = store_name or "vi_stance"
    local v: any = { ticks = {}, unloads = {} }
    v.log = function(msg)
        table.insert(W.logs, msg)
    end
    v.joaat = joaat
    v.test = {
        text = function(s)
            table.insert(W.frame, s)
        end,
        count = function(n)
            table.insert(W.counts, n)
        end,
    }
    W.test_hooks = v.test
    v.on_tick = function(f)
        table.insert(v.ticks, f)
    end
    v.on_unload = function(f)
        table.insert(v.unloads, f)
    end
    v.native = {
        available = function()
            return true
        end,
        handle_valid = function(h)
            return type(h) == "string" and #h == 16 and h ~= NO_HANDLE
        end,
        call = native_call,
    }
    -- VISE's event bus: what the app sends goes to W.bus_sent; tests deliver with bus_send
    v.events = {
        on = function(name, f)
            W.bus[name] = W.bus[name] or {}
            table.insert(W.bus[name], f)
            return #W.bus[name]
        end,
        emit = function(name, payload)
            table.insert(W.bus_sent, { name = name, payload = deep_copy(payload) })
            local n = 0
            if name == "vise_stance.parts?" and W.parts_answer then
                for _, f in W.bus["vise_stance.parts"] or {} do
                    f(deep_copy(W.parts_answer))
                    n += 1
                end
            elseif W.live_bus then
                for _, f in W.bus[name] or {} do
                    f(deep_copy(payload))
                    n += 1
                end
            end
            return n
        end,
    }
    v.memory = {
        read = function(address, size)
            W.memory_reads += 1
            assert(address == ADDRESS, "the address the plugin filled in")
            if P.block == nil then
                return nil, "unreadable"
            end
            local b = buffer.create(size)
            buffer.copy(b, 0, P.block, 0, size)
            return b
        end,
    }
    -- the script's own store, scripts/.data/vi_stance.json (all keys of this script live in it)
    v.storage = {
        get = function(k)
            local store = W.disk[store_key]
            return if store then deep_copy(store[k]) else nil
        end,
        set = function(k, val)
            W.disk[store_key] = W.disk[store_key] or {}
            W.disk[store_key][k] = deep_copy(val)
            return true
        end,
    }
    v.input = {
        is_key_down = function(k)
            return W.keys[k] == true
        end,
        -- 0.4.0: what VI-Stance's F6 panel reads (keys by name, one tick)
        just_pressed = function(name)
            return W.f6_just[name] == true
        end,
        is_down = function(name)
            return W.f6_just[name] == true
        end,
        pad_just_pressed = function(_b)
            return false
        end,
        pad_is_down = function(b)
            return W.pad[b] == true
        end,
        pad_axis = function(name)
            return W.axis[name] or 0
        end,
        pad_connected = function()
            return W.pad_connected
        end,
    }
    v.ui = {
        available = function()
            return true
        end,
        on_hud = function() end,
        viewport_size = function()
            return 1920, 1080
        end,
        measure_text = function(s)
            return #s * 7, 14
        end,
        draw_rect = function() end,
        draw_text = function() end,
    }
    v.gameui = {
        available = function()
            return true
        end,
        status = function()
            return "ok"
        end,
        picture_load = function(path, name)
            if name == "vise_stance_icon" and path == "lib/vise_stance_icon.png" and not W.no_icon_picture then
                return "0x00000000ABCD5678"
            end
            if name == "vise_stance_cars_2" and path == "lib/vise_stance_cars_2.png" and not W.no_car_picture then
                return "0x00000000ABCDCA45"
            end
            if name == "vise_stance_scan" and path == "lib/vise_stance_scan.png" then
                return "0x00000000ABCD5CA9"
            end
            if name == "vise_stance_rims_1" and path == "lib/vise_stance_rims_1.png" then
                return "0x00000000ABCDA1A1"
            end
            if name == "vise_ui_kit_atlas" then
                return "0x00000000ABCD1234" -- the kit's atlas: drawn with the game's sprite call, as in game
            end
            return nil, "no picture in the test"
        end,
        game_atlas = function()
            return nil, "building"
        end,
        texture_set = function()
            return true
        end,
        phone = {
            app_add = function(id, label, icon)
                if type(icon) ~= "string" then
                    return false, "invalid_arg" -- as VISE 0.5.0 answers an app without an icon picture
                end
                W.app_adds += 1
                W.app_label = label
                return 0x5354414E
            end,
            app_remove = function()
                W.app_removed += 1
                return true
            end,
            app_poll = function(id)
                local n = W.launches
                W.launches = 0
                return n
            end,
            is_open = function()
                return W.phone_open
            end,
        },
    }
    return v
end

-- 0.3.0: a table of car pictures as tools/carpics writes it (the test car 0x4C4F57 is not in it)
local CARS_FIXTURE = { cell_w = 512, cell_h = 192, size = 2048, atlases = 3,
    cars = { ["0x0000000050494354"] = { 2, 1, 3, 0.05, 0.22, 118.0 }, ["0x0000000050494355"] = { 3, 0, 0, 0, 0.2, 100.0 } } }
local RIMPICS_FIXTURE = { cell = 128, size = 2048, atlases = 1, rims = { rim_street_001 = { 1, 3, 2 } } }
-- the app, then VISE's UI kit: tests\lib (a copy of VISE's scripts\lib) or Trailer Hoes' copy beside this folder
local LIB_DIRS = { "scripts\\lib\\", "tests\\lib\\", "..\\vise-trailer\\tests\\lib\\" }
local vm: any
local svm: any = nil -- 0.5.0: scripts/vise_stance_settings.luau, when a scenario loads it

local function load_vm(script: string?, store_name: string?)
    local v = make_vise(store_name)
    -- as in VISE: no utf8 library
    local env = setmetatable({ vise = v }, { __index = function(_, k)
        if k == "utf8" then
            return nil
        end
        return (_G :: any)[k]
    end })
    local modules = {}
    env.require = function(name: string)
        if name == "vise_stance_cars" then
            return CARS_FIXTURE
        end
        if name == "vise_stance_rimpics" then
            return RIMPICS_FIXTURE
        end
        if modules[name] == nil then
            local chunk = nil
            for _, dir in LIB_DIRS do
                local ok, c = pcall(__load_script, dir .. name .. ".luau", env)
                if ok then
                    chunk = c
                    break
                end
            end
            assert(chunk, "module not found: " .. name)
            modules[name] = chunk()
        end
        return modules[name]
    end
    __load_script(script or "..\\ui\\vi_stance.luau", env)()
    if script then
        svm = v
    else
        vm = v
    end
end

local function load_settings_vm()
    load_vm("scripts\\vise_stance_settings.luau", "vise_stance_settings")
end

local function tick(n: number?, dt: number?)
    for _ = 1, n or 1 do
        plugin_tick()
        W.frame = {}
        W.disabled = {}
        W.sprites = {}
        W.spr = {}
        W.frame_no += 1
        for _, f in vm.ticks do
            f(dt or 0.05)
        end
        if svm then
            for _, f in svm.ticks do
                f(dt or 0.05)
            end
        end
        W.f6_just = {}
    end
end

local function dump(name: string)
    if DUMP then
        print("PAGE " .. name)
        for _, l in W.spr do
            print("SPR " .. l)
        end
    end
end

local function shown(s: string): boolean
    for _, t in W.frame do
        if string.find(t, s, 1, true) then
            return true
        end
    end
    return false
end

-- 0.3.8: a text in an LCD window: whole, or the part of it running through the window now
local function shown_lcd(s: string): boolean
    for _, t in W.frame do
        if t == s or (#t >= 5 and string.find(s, t, 1, true)) then
            return true
        end
    end
    return false
end

local function press(field: string, key: any, n: number?)
    W[field][key] = true
    tick(n or 1)
    W[field][key] = false
    tick(2)
end
local function pad(b: string, n: number?)
    press("pad", b, n)
end

local function store_ok(): boolean
    local list, why = parse_store(W.disk.vi_stance)
    if list == nil then
        print("    store refused: " .. tostring(why))
    end
    return list ~= nil
end

local function done_has(c: string): boolean
    for _, d in P.done do
        if d == c then
            return true
        end
    end
    return false
end

local function count(c: string): number
    local n = 0
    for _, d in P.done do
        if d == c then
            n += 1
        end
    end
    return n
end

local function max_count(): number
    local m = 0
    for _, n in W.counts do
        m = math.max(m, n)
    end
    return m
end

local function open_app()
    W.phone_open = true
    tick(2)
    W.launches = 1
    tick(1)
    tick(24) -- past the start screen (1 s)
end

-- ------------------------------------------------------------------ scenarios

local function bus_send(name: string, payload: any)
    for _, f in W.bus[name] or {} do
        f(deep_copy(payload))
    end
end
local function logged(s: string): boolean
    for _, l in W.logs do
        if string.find(l, s, 1, true) then
            return true
        end
    end
    return false
end

print("== 0 no icon picture: no app, tried again")
W.no_icon_picture = true
load_vm()
tick(130)
check(W.app_adds == 0, "without its picture the app is not offered to the phone")
W.no_icon_picture = false
tick(120)
check(W.app_adds == 1, "once the picture loads, the icon is added")
for _, f in vm.unloads do
    f("reload")
end
world_reset()
plugin_reset()

print("== 1 load, icon, opening")
load_vm()
tick(3)
check(W.app_adds == 1, "0.3.17: its own icon at once")
tick(130)
check(W.app_adds == 1, "one icon")
check(W.app_label == "Stance", "the icon is called Stance")
local hello = false
for _, m in W.bus_sent do
    hello = hello or (m.name == "vise-apps:hello" and m.payload.app == "stance")
end
check(not hello, "0.3.17: no hello on the bus (the folder needs none)")
local only_panel = true
for _, r in (if W.disk.vi_stance then W.disk.vi_stance.commands else nil) or {} do
    only_panel = only_panel and (r.command == "ui_open" or r.command == "ui_close")
end
check(only_panel, "0.4.0: the app sends nothing before anything is chosen (the F6 panel reports itself closed)")
check(W.rays == 0, "0.2.0: the car is not measured while the app is closed")
W.phone_open = true
tick(2)
W.launches = 1
tick(2)
check(shown("STANCE"), "the start screen shows")
dump("splash")
check(max_count() > 0, "the start screen is drawn")
tick(24)
check(W.rt_on == 5, "after a few warm frames the app is on the phone's display (our render target)")
check(shown("Bereit"), "German: the status reads Bereit")
dump("home")
check(shown("Testwagen GT") and shown("VI 4711"), "0.2.0: the screen names the car you sit in, and its plate")
check(shown("VORNE") and shown("HINTEN") and shown("Luft"), "0.2.0: the keys' axles; the badge names the part")
check(W.rays > 0 and W.rays <= 36 * 5, "0.2.0: the car's side measured with rays (" .. W.rays .. ")")
check(logged("the car: Testwagen GT") and logged("of 36 places found"), "0.2.0: the log says which car and what was found")
check(not logged("size is not known") and logged("model 0x00000000004C4F57"), "0.3.1: the model read with its 64 bits, its size known")
local rays1 = W.rays
tick(20)
check(W.rays == rays1, "0.2.0: measured once, not every frame")
check(W.blocked > 0, "the phone's own buttons are switched off while the app is open")

print("== 2 ride height with the keys")
pad("DPAD_DOWN") -- the front's up key
pad("A")
check(done_has("front_height_up") and P.v.front_height == 5, "A on the front's up key raises the front 5 mm")
check(store_ok(), "the store is one the plugin takes")
check(shown("+5 mm"), "the height next to the keys")
tick(3)
local store = W.disk.vi_stance
check(store == nil or store.commands == nil or #store.commands == 0, "taken commands leave the store")
W.pad.A = true
tick(20) -- 1 s held: one at once, then after 0.4 s every 0.12 s
W.pad.A = false
tick(3)
check(P.v.front_height >= 25 and P.v.front_height <= 45, "A held on a key keeps going (" .. P.v.front_height .. " mm)")
check(store_ok(), "the store stays one the plugin takes while held")
pad("DPAD_LEFT")
check(P.v.front_height >= 20 and count("front_height_down") == 1, "left on a key lowers too")
local fh = P.v.front_height
pad("DPAD_DOWN") -- the front's down key
pad("A", 1)
check(P.v.front_height == fh - 5, "A on the front's down key lowers the front")
for _ = 1, 2 do
    pad("DPAD_DOWN") -- the badge, then the rear's up key
end
pad("DPAD_LEFT")
pad("DPAD_LEFT")
check(P.v.rear_height == -10, "left on the rear's key lowers the rear")
check(shown("H -10"), "the rear's figure under its wheel")
dump("lowered_rear")
check(W.rays == rays1, "the heights change, the car is not measured again: its wheels are read live")
check(#P.refused == 0, "the plugin never refused the store: " .. table.concat(P.refused, ", "))

print("== 3 presets")
for _ = 1, 4 do
    pad("DPAD_UP") -- up to the presets on the screen
end
check(shown("leer"), "empty presets say leer")
check(shown("Tippen: fahren"), "the hint tells tap and hold")
W.pad.A = true
tick(20) -- 1 s held
W.pad.A = false
tick(3)
check(done_has("air_save_1") and not done_has("air_apply_1"), "holding A on preset 1 saves it and does not apply it")
check(shown("Preset 1 gespeichert"), "the plugin's answer in German")
pad("DPAD_RIGHT")
pad("A")
check(done_has("air_apply_2"), "tapping preset 2 asks for it")
check(shown("Speichere dieses Preset zuerst"), "an empty preset: the plugin's refusal in German")
pad("DPAD_LEFT")
pad("A")
check(done_has("air_apply_1"), "tapping preset 1 applies it")
tick(1)
check(shown("Fährt") or shown("Preset 1"), "the move shows")
dump("presets")
tick(6)
check(shown("Preset erreicht"), "reached")
check(max_count() < 360, "a frame stays under the draw kit's 360 pieces (" .. max_count() .. ")")

do -- a lowered car on big wheels for the preview
    local keep = deep_copy(P.v)
    P.v.front_height, P.v.rear_height, P.v.front_diameter, P.v.rear_diameter = -70, -95, 110, 112
    tick(4)
    dump("lowered")
    check(max_count() < 360, "lowered: under 360 pieces (" .. max_count() .. ")")
    P.v = keep
    tick(4)
end

print("== 4 the badge switches the lower part: every part has the controller's keys")
for _ = 1, 3 do
    pad("DPAD_DOWN") -- the badge
end
check(shown("Luft") and shown("1/8"), "the badge shows the part: Luft, 1 of 8")
pad("A")
check(shown("Sturz") and shown("2/8") and shown("VORNE") and shown("HINTEN"), "A on the badge: camber, on the same keys")
check(shown("Testwagen GT"), "the car stays on the screen")
pad("DPAD_UP")
pad("DPAD_UP") -- camber front, its up key
pad("A")
check(P.v.front_camber == 1 and shown("+0.1°"), "A on the up key: camber front +0.1°")
dump("part_camber")
pad("DPAD_LEFT")
check(P.v.front_camber == 0, "left on the key steps it back")
pad("DPAD_DOWN")
pad("DPAD_DOWN") -- the badge
pad("DPAD_RIGHT")
check(shown("Spur") and shown("3/8"), "right on the badge: track")
pad("DPAD_LEFT")
check(shown("2/8"), "left on the badge goes back a part")
pad("DPAD_RIGHT")

-- 0.4.2: on a motorbike (VI-Stance 0.8.2 reports the plate BIKE) the badge offers only tire size, width and profile
P.plate = "BIKE"
tick(4)
check(shown("3/3") and not shown("Spur") and not shown("3/8"), "0.4.2: a motorbike: three parts, no track")
pad("A")
check(shown("Radgröße") and shown("1/3"), "0.4.2: a motorbike: its first part is the tire size")
pad("A")
check(shown("Radbreite") and shown("2/3"), "0.4.2: a motorbike: then the tire width")
pad("DPAD_UP")
pad("DPAD_UP") -- tire width front, its up key
pad("A")
check(P.v.front_wheel_width == 101, "0.4.2: a motorbike: the front tire gets wider")
pad("DPAD_LEFT")
check(P.v.front_wheel_width == 100, "0.4.2: and back")
pad("DPAD_DOWN")
pad("DPAD_DOWN") -- the badge
pad("A")
check(shown("3/3"), "0.4.2: a motorbike: the profile last")
P.plate = "VI 4711"
tick(4)
check(shown("3/8") and shown("Spur"), "0.4.2: back in the car, all eight parts again")

print("== 5 wheel parts")
pad("A")
check(shown("Radgröße") and shown("4/8") and shown("100%"), "the wheel size part")
pad("DPAD_UP") -- wheel size front, its down key
pad("A")
check(P.v.front_diameter == 99 and shown("99%"), "A on the down key: wheel size front -1%")
dump("part_size")
pad("DPAD_DOWN") -- the badge
pad("A")
check(shown("Radbreite") and shown("5/8"), "the wheel width part")
pad("A")

print("== 6 automatic and sequence")
check(shown("6/8") and shown("AUTO") and shown("An/Aus") and shown("Fahren") and shown("Parken"), "the automatic part: word keys")
pad("DPAD_UP")
pad("DPAD_UP") -- on/off
pad("A")
check(done_has("air_auto"), "A on On/Off toggles automatic")
check(shown("steht"), "the automatic's state on the screen")
pad("DPAD_DOWN") -- driving
pad("A")
check(P.air.moving == 1 and shown_lcd("Preset 2"), "driving cycles to preset 2")
pad("DPAD_DOWN")
pad("DPAD_DOWN")
pad("DPAD_DOWN") -- parked, the last key
pad("A")
check(P.air.parked == 0, "parked cycles to preset 1")
dump("part_auto")
pad("DPAD_UP")
pad("DPAD_UP") -- the badge
pad("A")
check(shown("Ablauf") and shown_lcd("REIHENFOLGE") and shown_lcd("Alle vier") and shown_lcd("DAUER"), "the sequence part")
pad("DPAD_UP")
pad("DPAD_UP") -- the order, its up key
pad("A")
check(P.air.order == 1 and shown_lcd("Vorne zuerst"), "the up key: front first")
pad("DPAD_DOWN")
pad("DPAD_DOWN")
pad("DPAD_DOWN") -- the time, its up key
pad("A")
check(P.air.duration == 2250 and shown("2.25 s"), "the time's up key makes the move slower (2.25 s)")
dump("part_flow")
do -- 0.3.8: a long text runs through its LCD window a character at a time
    local seen = {}
    for _ = 1, 40 do
        tick(1)
        for _, t in W.frame do
            if #t >= 5 and string.find("Vorne zuerst", t, 1, true) then
                seen[t] = true
            end
        end
    end
    local n = 0
    for _ in seen do
        n += 1
    end
    check(n >= 2, "0.3.8: a text too long for its window runs through it (" .. n .. " views)")
end
check(max_count() < 360, "under 360 pieces (" .. max_count() .. ")")
pad("DPAD_UP") -- the badge

print("== 7 profile part")
pad("A")
check(shown("8/8") and shown("Speichern") and shown("Löschen"), "the profile part")
pad("DPAD_UP")
pad("DPAD_UP") -- save
pad("A")
check(done_has("save") and shown("Profil gespeichert"), "save profile")
pad("DPAD_DOWN")
pad("DPAD_DOWN")
pad("DPAD_DOWN")
pad("DPAD_DOWN") -- delete, the last key
pad("A")
check(not done_has("erase"), "delete needs a second press")
check(shown("Sicher?"), "it asks again")
dump("part_profile")
pad("A")
check(done_has("erase") and shown("Profil gelöscht"), "the second press deletes")
pad("DPAD_UP")
pad("DPAD_UP") -- the badge
pad("A")
check(shown("VORNE") and shown("1/8"), "after the last part the air keys again")

print("== 8 no car, VI-Stance gone")
P.selected = false
tick(2)
check(shown("Steig in ein Auto"), "on foot: get in a car")
local before = #P.done
pad("DPAD_DOWN") -- the rear's up key
pad("A")
pad("DPAD_UP")
check(#P.done == before, "nothing is sent without a car")
check(shown("Steig zuerst in ein passendes Auto"), "a note says why")
P.selected = true
W.plugin_gone = true
tick(40)
check(shown("VI-Stance läuft nicht"), "no status block: VI-Stance is not running")
W.plugin_gone = false
tick(2)
check(shown("Bereit"), "back when it is there again")
W.in_car = false
W.parked = true
P.selected = false -- the original VI-Stance: the selection ends on exit
tick(3)
check(not shown("Testwagen GT") and shown("Steig in ein Auto"), "0.2.0: out of the car, no car on the screen")
P.selected = true -- VI-Stance with on-foot selection: the car just left stays selected nearby
tick(3)
check(shown("Testwagen GT") and shown("Bereit"), "0.3.17: on foot beside the car VI-Stance keeps: the car and its controls")
P.selected = false -- walked away
tick(3)
check(not shown("Testwagen GT"), "0.3.17: walked away: no car")
W.parked = false
W.in_car = true
P.selected = true
tick(3)
check(shown("Testwagen GT"), "in it again: the car is back")

print("== 9 DualSense: the game's menu buttons when VISE has no pad")
W.pad_connected = false
local downs = joaat("INPUT_GAME_MENU_DOWN")
local rights = joaat("INPUT_GAME_MENU_RIGHT")
local rh9 = P.v.rear_height
press("controls", downs) -- from the badge to the rear's up key
press("controls", rights)
check(P.v.rear_height == rh9 + 5, "the game's menu down and right raise the rear")
W.pad_connected = true
-- 0.4.1: VISE reports a pad (another or a virtual one) but not the DualSense in the hand: the game's buttons
-- still count, from any of the three families
rh9 = P.v.rear_height
press("controls", 0x82A9B758) -- script pad right
check(P.v.rear_height == rh9 + 5, "0.4.1: with a pad VISE reports, the game's script pad right still raises the rear")
press("controls", 0xDEB34313) -- frontend right
check(P.v.rear_height == rh9 + 10, "0.4.1: and the frontend family too")
-- a button VISE and the game both see, the game a tick longer: one press
W.pad.DPAD_RIGHT, W.controls[rights] = true, true
tick()
W.pad.DPAD_RIGHT = false
tick()
W.controls[rights] = false
tick(2)
check(P.v.rear_height == rh9 + 15, "0.4.1: seen by VISE and the game, one step (" .. tostring(P.v.rear_height - rh9) .. ")")

print("== 10 closing")
pad("B")
check(not shown("VORNE"), "B on the controller closes the app")
check(W.rts == 0, "our render target is given back")
open_app()
W.phone_open = false
tick(2)
check(W.rts == 0 and not shown("VORNE"), "putting the phone away closes the app")

print("== 11 reload with commands not yet taken")
W.phone_open = true
W.disk.vi_stance = { commands = {
    { id = P.ack + 1, session = SESSION, generation = gen_text(), command = "rear_height_up" },
    { id = P.ack + 2, session = "00000000deadbeef", generation = gen_text(), command = "front_height_up" },
} }
local rh = P.v.rear_height
load_vm()
tick(3)
check(P.v.rear_height == rh + 5, "this session's command is still carried out")
check(#P.refused == 0, "the plugin never refused the store: " .. table.concat(P.refused, ", "))

print("== 12 languages")
W.lang = joaat("en")
open_app()
tick(110) -- the language is read every 5 s
tick(25) -- opened once its icon was there (6 s after the load), past its start screen
check(shown("Ready") and shown("FRONT") and shown("Air"), "English when the game is English")
-- 0.3.2: every language through all eight parts of the controller
for _ = 1, 3 do
    pad("DPAD_DOWN") -- the badge
end
local PART_WORDS = {
    en = { "Air", "Camber", "Track", "Wheel size", "Wheel width", "Automatic", "Sequence", "Profile" },
    de = { "Luft", "Sturz", "Spur", "Radgröße", "Radbreite", "Automatik", "Ablauf", "Profil" },
    fr = { "Air", "Carrossage", "Voie", "Taille roue", "Largeur roue", "Automatique", "Déroulement", "Profil" },
    es = { "Aire", "Caída", "Vía", "Tamaño rueda", "Ancho rueda", "Automático", "Secuencia", "Perfil" },
    it = { "Aria", "Campanatura", "Carreggiata", "Misura ruota", "Larghezza ruota", "Automatico", "Sequenza", "Profilo" },
    pt = { "Ar", "Cambagem", "Bitola", "Tamanho roda", "Largura roda", "Automático", "Sequência", "Perfil" },
    pl = { "Powietrze", "Pochylenie", "Rozstaw", "Rozmiar koła", "Szerokość koła", "Automatyka", "Przebieg", "Profil" },
}
for _, l in { "en", "de", "fr", "es", "it", "pt", "pl" } do
    W.lang = joaat(l)
    tick(110) -- the language is read every 5 s
    local all = true
    for p = 1, 8 do
        if not (shown(p .. "/8") and shown(PART_WORDS[l][p])) then
            all = false
            print("  " .. l .. " part " .. p .. " not shown as " .. PART_WORDS[l][p])
        end
        if (l == "pl" or l == "it" or l == "fr") and p >= 6 then
            dump(l .. "_" .. p)
        end
        pad("A") -- the next part
    end
    check(all, "0.3.2: " .. l .. ": all eight parts drawn in its words")
end
check(not logged("drawing the app failed"), "0.3.2: no language breaks the drawing")
W.lang = joaat("en")
tick(110)

for _, f in vm.unloads do
    f("reload")
end

print("== 13 an app of its own (0.3.17)")
world_reset()
plugin_reset()
load_vm()
tick(20)
check(W.app_adds == 1, "its own icon at once, as any app (the phone folder, if installed, takes it in)")
bus_send("vise-apps:hello", { app = "trailer", version = "0.4.5" })
tick(130)
check(W.app_removed == 0 and W.app_adds == 1, "a hello of Trailer Hoes 0.4.5/0.4.6 changes nothing now")
local others = 0
for _, m in W.bus_sent do
    if m.name ~= "vise_stance.parts?" then
        others += 1
    end
end
check(others == 0, "and it sends nothing on the bus (0.5.0: but the question for its parts)")

print("== 14 a car the rays and bones don't find")
W.no_wheel_bones = true
W.rays_blind = true
W.phone_open = true
tick(2)
W.launches = 1 -- its icon chosen
tick(26)
check(logged("drawn as its box") and logged("wheel's bone is not there"), "the log says what is missing")
check(shown("VORNE"), "the controller still shows")
dump("box")
check(#W.unknown == 0, "every native the app calls is known: " .. table.concat(W.unknown, ", "))

print("== 15 a car of the game: its picture, no rays")
W.no_wheel_bones = false
W.rays_blind = false
W.in_car = false
tick(3)
W.rim = 0x1B6E74BF -- rim_street_001
W.rim_asks = 0
W.car_model = "0x0000000050494354"
W.in_car = true
W.car_pic = nil
local rays15 = W.rays
tick(6)
check(logged("the car's picture: atlas 2, place 1/3"), "0.3.0: the log says which picture")
check(W.rays == rays15, "0.3.0: a car with a picture is not measured with rays")
local p = W.car_pic
check(p ~= nil, "0.3.0: the car's picture is drawn")
if p then
    check(math.abs(p.u1 - 0.25) < 1e-6 and math.abs(p.v1 - 3 * 192 / 2048) < 1e-6 and math.abs(p.u2 - 0.5) < 1e-6,
        "0.3.0: from its own place in the atlas")
    check(p.w > p.h * 2, "0.3.0: drawn wide, as the side of a car")
end
dump("picture")
tick(30)
check(logged("rim of model 0x0000000050494354: 0x1B6E74BF rim_street_001"),
    "0.3.3: the log says which rim is fitted")
check((W.rim_asks or 0) == 1, "0.3.6: the wheel slot asked once per car")
W.rim_pics = 0
tick(2)
print("  rim pictures in 2 ticks: " .. tostring(W.rim_pics))
check(W.rim_pics > 0 and W.rim_pics % 2 == 0, "0.3.7: the fitted rim's picture is drawn in both wheels")
local rp = W.rim_pic
if rp then
    check(math.abs(rp.u1 - 3 * 128 / 2048) < 1e-6 and math.abs(rp.v1 - 2 * 128 / 2048) < 1e-6 and math.abs(rp.u2 - 4 * 128 / 2048) < 1e-6,
        "0.3.7: from its own place in the rim atlas")
    check(math.abs(rp.w - rp.h) < 0.05, "0.3.7: round")
end
dump("rim")
W.in_car = false
tick(3)
W.car_model = "0x0000000050494355"
W.in_car = true
tick(30)
check(logged("vise_stance_cars_3.png could not be loaded: the car is scanned") and W.rays > rays15, "0.3.0: an atlas that does not load: the car is scanned")
W.car_model = nil

print("== 15 beside VI-Stance's F6 panel (0.4.0)")
local f6_before = count("front_height_up")
W.f6_just.F6 = true -- VI-Stance's own panel opens
tick()
check(#W.frame == 0, "integration: phone navigation/drawing yields to the open F6 panel")
W.f6_just.RIGHT = true -- its first row: front ride height up
tick(3)
check(count("front_height_up") == f6_before + 1, "0.4.0: F6 still opens VI-Stance's panel and its keys still work")
check(#W.frame == 0, "integration: F6 input did not also drive the phone UI")
W.f6_just.F6 = true -- and closes it
tick(3)
check(not logged("commands could not be written"), "0.4.0: nothing left unsent (every app command above went through the panel's queue)")

W.car_model = nil

for _, f in vm.unloads do
    f("reload")
end

check(not logged("drawing the app failed"), "0.3.2: drawing never failed (as in VISE, without utf8)")

check(logged("in a car: true; VI-Stance: online true, selected true") and logged("in a car: false; VI-Stance: online true"),
    "0.3.13: what VI-Stance reports in a car and on foot is logged")
print("== 16 the Settings' Mod settings tab: which parts the phone offers (0.5.0)")
for _, f in vm.unloads do
    f("reload")
end
world_reset()
plugin_reset()
W.parts_answer = nil -- the real settings script answers
W.live_bus = true
load_vm()
tick(3)
load_settings_vm() -- loaded after the app: it tells the app when it starts
tick(3)
-- the Settings' Mod settings tab, as vise-apps' plugin sees it: the latest offer
local function page_offer(): any
    local last = nil
    for _, m in W.bus_sent do
        if m.name == "vise-mod-settings:offer" then
            last = m.payload
        end
    end
    return last
end
local function row(label: string): any
    local o = page_offer()
    for _, r in (o and o.rows) or {} do
        if r.label == label then
            return r
        end
    end
    return nil
end
local function flip(r: any, on: boolean)
    bus_send("vise-mod-settings:set", { id = "vise_stance", key = r.key, on = on })
end
local o = page_offer()
check(o and o.id == "vise_stance" and o.title == "Stance-Handy-App" and #o.rows == 8,
    "offered to the Mod settings tab: a section, a switch per part (German)")
local hoehe, sturz, breite = row("Höhe"), row("Sturz"), row("Radbreite")
check(hoehe and hoehe.on and row("Spur") and row("Spur").on and row("Radgröße") and row("Radgröße").on
    and row("Automatik") and row("Ablauf") and row("Profil"), "height, track, wheel size, automatic, sequence, profile: on")
check(sturz and sturz.on == false and breite and breite.on == false, "camber and wheel width: off at first")
check(logged("parts from Mod settings: off: camber, rim"), "the app heard which parts are on")
open_app()
check(shown("1/6") and not shown("1/8"), "the phone offers six parts")
local offers = 0
for _, m in W.bus_sent do
    offers += if m.name == "vise-mod-settings:offer" then 1 else 0
end
flip(sturz, true)
tick(2)
check(shown("1/7"), "camber switched on in Mod settings: offered at once")
check(row("Sturz").on == true, "offered again to the page, camber on")
check(W.disk.vise_stance_settings and W.disk.vise_stance_settings.parts and W.disk.vise_stance_settings.parts.camber == true,
    "kept in the settings script's own store")
check(store_ok() and (W.disk.vi_stance == nil or W.disk.vi_stance.phone_parts == nil),
    "the panel's store keeps only VI-Stance's commands (the plugin refuses any other field)")
flip(hoehe, false)
tick(2)
check(shown("1/6"), "height switched off: gone from the phone")
bus_send("vise-mod-settings:set", { id = "other_mod", key = "air", on = true })
bus_send("vise-mod-settings:set", { id = "vise_stance", key = "nonsense", on = true })
bus_send("vise-mod-settings:set", { id = "vise_stance", key = "air", on = "yes" })
tick(2)
check(shown("1/6") and row("Höhe").on == false, "another mod's switch or a broken one changes nothing")
local asked_before = 0
for _, m in W.bus_sent do
    asked_before += if m.name == "vise-mod-settings:offer" then 1 else 0
end
bus_send("vise-mod-settings:ask", {})
local asked_after = 0
for _, m in W.bus_sent do
    asked_after += if m.name == "vise-mod-settings:offer" then 1 else 0
end
check(asked_after == asked_before + 1 and asked_before > offers, "the plugin asks: offered again")
for _, f in svm.unloads do
    f("reload")
end
local gone = nil
for _, m in W.bus_sent do
    if m.name == "vise-mod-settings:gone" then
        gone = m.payload
    end
end
check(gone and gone.id == "vise_stance", "a reload of the settings script takes its section away")
load_settings_vm()
tick(3)
check(row("Sturz") and row("Sturz").on == true and row("Höhe") and row("Höhe").on == false,
    "loaded again: the switches as chosen")
W.lang = joaat("en")
tick(110)
check(row("Camber") and row("Wheel width") and not row("Sturz") and #page_offer().rows == 8,
    "the game's language changed: the same switches in English")
check(page_offer().title == "Stance phone app", "the section too")

print("== 17 without the settings script")
for _, f in vm.unloads do
    f("reload")
end
for _, f in svm.unloads do
    f("reload")
end
svm = nil
world_reset()
plugin_reset()
W.parts_answer = nil
W.live_bus = true
load_vm()
tick(450)
check(logged("vise_stance_settings.luau did not answer"), "asked ten times, then said once in the log")
open_app()
check(shown("1/6"), "camber and wheel width stay off")
for _, f in vm.unloads do
    f("reload")
end

print("max pieces in a frame: " .. max_count())
print(string.format("\n%d passed, %d failed", passed, failed))
if failed > 0 then
    error("tests failed")
end
