-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Optional gameplay changes require approval, ServerCommands and CombatEnabled.
if not game.projectiles then
    bsx.log("Arc Beacon needs Changes approval to bind its shortcut.")
    return
end

local cast = assert(game.abilities.new{charge_time=0.25, cooldown=1.5, max_duration=1})
local charging, shot, hand, charge, effect_path, sampled
local impact = require("impact")
local chord = bsx.config.string("ArcBeacon", "Hotkey", "o")
local panel
local schema = {
    {type="text", label="Cast or cancel with "..chord..". Changes apply on the next cast."},
    {type="section", label="Impact", open=true},
    {type="checkbox", key="CombatEnabled", label="Damage and knockback", default=false},
    {type="slider", key="Damage", label="Direct damage (HP)", min=0, max=200, default=25},
    {type="slider", key="SplashDamage", label="Splash damage (HP)", min=0, max=100, default=8},
    {type="slider", key="SplashRadius", label="Splash radius (m)", min=0, max=8, default=3},
    {type="slider", key="Knockback", label="Direct hit recoil", min=0, max=12, default=3},
    {type="slider", key="FinishingPush", label="Finishing push (0 = off)", min=0, max=100, default=65},
    {type="checkbox", key="GameSound", label="Game sound effects", default=true},
    {type="checkbox", key="AlternateFX", label="Alternate lightning effects", default=false},
    {type="section", label="Flight", open=true},
    {type="slider", key="AimAngle", label="Aim assist (degrees, 0 for manual)", min=0, max=90, default=50},
    {type="checkbox", key="Homing", label="Follow moving targets", default=true},
    {type="slider", key="HitRadius", label="Actor contact radius (m)", min=0.2, max=2, default=0.9},
    {type="slider", key="Range", label="Range (m)", min=5, max=50, default=24},
    {type="slider", key="Speed", label="Speed (m/s)", min=8, max=50, default=18},
}
if bsx.ui and bsx.ui.mcm then
    panel = bsx.ui.mcm({title="Arc Beacon", section="ArcBeacon"}, schema)
end
local function settings()
    local options = {}
    for _, item in ipairs(schema) do
        if item.key then
            local v
            if panel then v = panel.get(item.key)
            elseif item.type == "checkbox" and bsx.config.bool then
                v = bsx.config.bool("ArcBeacon", item.key, item.default)
            elseif item.type == "slider" and bsx.config.float then
                v = bsx.config.float("ArcBeacon", item.key, item.default)
            end
            if v == nil then v = item.default end
            if item.type == "slider" then v = math.min(item.max, math.max(item.min, v)) end
            options[item.key] = v
        end
    end
    return options
end
local options, sounded

local function notice(message, level)
    if bsx.ui and bsx.ui.toast then
        pcall(bsx.ui.toast, message:sub(1, 150), {title="Arc Beacon", level=level or "info", duration_ms=1600})
    end
end

-- Only game effects are rendered. A prepared emitter alone does not prove
-- visibility, so record the actual resource and first moving scene sample.
local function trace()
    if sampled then return end
    for _, fx in ipairs(game.vfx.active() or {}) do
        if fx.path == effect_path and not fx.pending and not fx.attached then
            sampled = true
            local screen = game.camera.world_to_screen(fx.local_x, fx.local_y, fx.local_z)
            bsx.log(string.format("Native flight sample: emitters=%d GPU=%d on screen=%s",
                fx.emitter_count, fx.gpu_emitter_count, tostring(screen and screen.on_screen)))
            return
        end
    end
end

local function stop_charge()
    if charge then charge:stop(); charge = nil end
end

local function clear()
    charging = false
    stop_charge()
    impact.clear()
    hand, effect_path = nil, nil
    cast:cancel()
    if shot then shot:cancel(); shot = nil end
end

local function right_hand()
    local sockets, why = game.vfx.sockets()
    if not sockets then return nil, why end
    for _, name in ipairs(sockets) do
        local normalized = name:lower():gsub("[ _]", "")
        if normalized == "bip01rhand" then return name end
    end
    return nil, "right hand socket unavailable"
end

local function launch()
    stop_charge()
    options, sounded = settings(), false
    local primary, alternate = "ludvig_lightning_b__projectile2", "lightning_projectile_a__projectile1"
    if options.AlternateFX then primary, alternate = alternate, primary end
    local path, reason
    for _, filter in ipairs({primary, alternate, "ludvig_lightning_b__projectile4",
                             "object_projectile_c__electric_wait1", "lightning_arc", "lightning_spark", "spark"}) do
        local entries, err = game.vfx.catalog(filter, 8)
        if not entries then return nil, err end
        if entries[1] then path = entries[1].path; break end
    end
    if not path then return nil, "no loaded lightning or spark effect" end
    shot, reason = game.projectiles.launch_vfx{
        path=path, socket=hand, max_distance=options.Range, speed=options.Speed, fallback_forward=true,
        use_aggro=true, aim_angle=options.AimAngle, homing=options.Homing, hit_radius=options.HitRadius
    }
    if not shot then return nil, reason end
    effect_path, sampled = path, false
    local aim = shot.fallback_reason and ("forward, "..shot.fallback_reason) or ("actor "..shot.target_key)
    bsx.log("Visual requested ("..aim..") using "..path)
    return true
end

local ok, binding = pcall(bsx.hotkey, chord, function()
    if shot or charging then clear(); notice("Cancelled"); return end
    local started, reason = cast:begin()
    if started then charging = true
    else bsx.log(tostring(reason)); notice(tostring(reason), "warn") end
end)
if not ok or not binding then
    bsx.log("Arc Beacon shortcut unavailable ("..tostring(binding)..")")
    return
end

bsx.log("Arc Beacon cast and cancel bound to "..chord)

bsx.on("frame", function()
    impact.poll()
    if charging then
        if not hand then
            local reason
            hand, reason = right_hand()
            if not hand then
                clear()
                bsx.log("Cast refused ("..tostring(reason)..")")
                notice(tostring(reason), "warn")
                return
            end
            local rows = game.actors(1)
            local a = rows and rows[1]
            if a and a.controlled and a.actor and rows.age_ms and rows.age_ms <= 200 then
                local entries = game.vfx.catalog("lightning_cast_a__cast1.", 1)
                if entries and entries[1] then
                    charge, reason = game.vfx.spawn(entries[1].path, {attach_actor=a.actor, socket=hand, duration=0.3})
                    if not charge then bsx.log("Hand effect unavailable ("..tostring(reason)..")") end
                end
            end
        end
        local accepted, reason = cast:release(launch)
        if accepted == false then return end
        stop_charge()
        charging, hand = false, nil
        if not accepted then
            bsx.log("Cast refused ("..tostring(reason)..")")
            notice("Cast refused ("..tostring(reason)..")", "warn")
        end
    end
    if not shot then return end
    local state, result = shot:step()
    if state == "pending" then return end
    if state == "flying" then
        if not sounded then
            sounded = true
            impact.sound("launch", options)
        else
            trace()
        end
        return
    end
    local source = shot.source_key
    shot, effect_path = nil, nil
    if state == "contact" or state == "proximity" or state == "miss" then
        impact.finish(state, result, source, options)
    else
        bsx.log("Flight stopped ("..tostring(result)..")")
        notice("Flight stopped ("..tostring(result)..")", "warn")
    end
end)
bsx.on("death", impact.death)
bsx.on("save_load", clear)
bsx.on("title_screen", clear)
bsx.on("load_request", clear)
function on_unload()
    binding:off()
    clear()
end
