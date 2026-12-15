-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Embedded in the host, executed once inside each API 10 script's sandbox.
local session = ...
local function bounds(n, lo, hi)
    return type(n) == "number" and n >= lo and n <= hi
end
local function key(n)
    return bounds(n, 1, 4294967295) and n == math.floor(n)
end
local function position(p)
    return p and bounds(p.x, -1e8, 1e8) and bounds(p.y, -1e8, 1e8) and bounds(p.z, -1e8, 1e8)
end
local function options(opts, allowed)
    if opts == nil then return {} end
    if type(opts) ~= "table" then return nil, "expected options table" end
    local copy = {}
    for name, value in pairs(opts) do
        if not allowed[name] or type(value) ~= allowed[name] then
            return nil, "unknown or invalid option " .. tostring(name)
        end
        copy[name] = value
    end
    return copy
end
local function current(w, p)
    local world, pause = session()
    return world and world == w and pause == p
end

-- Keep private scalar history so a callback can safely edit its copy.
function game.combat.watch_actions(layer, fn)
    if (layer ~= 0 and layer ~= 1) or type(fn) ~= "function" then
        return nil, "expected layer 0 or 1 and a callback"
    end
    local world, pause, actor, attack, recovery, elapsed
    return bsx.on("frame", function()
        local w, p = session()
        local sample = w and game.combat.action(layer)
        if not sample then actor = nil; return end
        local phase
        if w == world and p == pause and actor == sample.actor_key then
            if sample.attack ~= attack then phase = sample.attack and "enter" or "exit"
            elseif attack and sample.elapsed < elapsed then phase = "restart"
            elseif attack and sample.recovery and not recovery then phase = "recovery" end
        end
        world, pause, actor = w, p, sample.actor_key
        attack, recovery, elapsed = sample.attack, sample.recovery, sample.elapsed
        if phase then fn(phase, sample) end
    end)
end

-- Keep unknown allegiance separate from a negative answer in diagnostics.
local function hostile(player, a, use_aggro)
    if bounds(player.faction, 0, 65534) and player.faction == a.faction then return false end
    if a.kind == "child" then return game.actors.has_aggro(a.key, player.key) end
    local relation
    if bounds(player.faction, 0, 65534) and bounds(a.faction, 0, 65534) then
        relation = game.factions.agreement(player.faction, a.faction)
        if relation == 0 or relation == 1 or relation == 2 then return true end
        if relation == 3 then return false end
    end
    -- Neutral and unknown factions are never sufficient evidence by themselves.
    if use_aggro and game.actors.has_aggro(a.key, player.key) == true then return true end
    if relation == 4 then return false end
end

local function candidate(player, a)
    return not a.controlled and a.key ~= player.key and key(a.key) and a.dead == false
        and (a.kind == "normal" or a.kind == "child") and position(a)
end

local function forward(player)
    local cam = game.camera.pose()
    if cam and cam.valid and bounds(cam.fwd_x, -2, 2) and bounds(cam.fwd_y, -2, 2) and bounds(cam.fwd_z, -2, 2) then
        -- Level downward pitch when casting from hand height.
        local x, y, z = cam.fwd_x, math.max(0, cam.fwd_y), cam.fwd_z
        local len = math.sqrt(x*x+y*y+z*z)
        if len > 0.0001 then return x/len, y/len, z/len end
    end
    if bounds(player.yaw_deg, -360, 360) then
        local yaw = math.rad(player.yaw_deg)
        return math.sin(yaw), 0, math.cos(yaw)
    end
end

local selection = {actor_key="number", require_lock="boolean", hostile="boolean",
                   line_of_sight="boolean", max_distance="number", max_age_ms="number",
                   use_aggro="boolean", aim_angle="number"}
-- Return the checked player privately only for a completed, empty search.
-- A failed read or invalid request cannot authorize a forward shot.
local function select_target(opts)
    local o, err = options(opts, selection)
    if not o then return nil, err end
    local limit, age, wanted = o.max_distance or 35, o.max_age_ms or 250, o.actor_key
    if not bounds(limit, 0.01, 500) or not bounds(age, 0, 500) or (wanted and not key(wanted)) then
        return nil, "invalid target limits or actor key"
    end
    if o.aim_angle and not bounds(o.aim_angle, 0, 90) then return nil, "invalid aim angle" end
    local w, p = session()
    if not w then return nil, "world unavailable" end
    if o.require_lock then
        local lock, why = game.world.target()
        if not lock or not key(lock.actor_key) or not bounds(lock.age_ms, 0, age) then
            return nil, why or "no recent target observation"
        end
        if wanted and wanted ~= lock.actor_key then return nil, "target changed" end
        wanted = lock.actor_key
    end
    local actors, why = game.actors(256)
    if not actors or not bounds(actors.age_ms, 0, age) then return nil, why or "stale actor snapshot" end
    local player
    for _, a in ipairs(actors) do
        if a.controlled then player = a; break end
    end
    if not position(player) or not key(player.key) or player.dead ~= false then
        return nil, "controlled actor unavailable"
    end
    local ax, ay, az, threshold
    if o.aim_angle then
        ax, ay, az = forward(player)
        if not ax then return nil, "aim direction unavailable" end
        threshold = math.cos(math.rad(o.aim_angle))
    end
    local candidates, same, distant, unknown, outside = {}, 0, 0, 0, 0
    for _, a in ipairs(actors) do
        if candidate(player, a) and (not wanted or wanted == a.key) then
            local dx, dy, dz = a.x-player.x, a.y-player.y, a.z-player.z
            local d = math.sqrt(dx*dx + dy*dy + dz*dz)
            local dot = ax and d > 0.0001 and (ax*dx + ay*dy + az*dz)/d or 0
            if d > limit then
                distant = distant + 1
            elseif threshold and (o.aim_angle == 0 or dot < threshold) then
                outside = outside + 1
            elseif o.hostile ~= false and not o.use_aggro and a.kind == "normal" and
                   (not bounds(player.faction, 0, 65534) or not bounds(a.faction, 0, 65534)) then
                -- Normal actors with the unknown faction sentinel can fill an
                -- entire nearby snapshot. Child actors can still prove aggro.
                unknown = unknown + 1
            elseif o.hostile ~= false and bounds(player.faction, 0, 65534) and a.faction == player.faction then
                -- Nearby allies must not consume the bounded native query budget.
                same = same + 1
            elseif d > 0.0001 then
                candidates[#candidates+1] = {actor=a, distance=d, alignment=dot}
            end
        end
    end
    table.sort(candidates, function(l, r)
        if l.alignment ~= r.alignment then return l.alignment > r.alignment end
        if l.distance == r.distance then return l.actor.key < r.actor.key end
        return l.distance < r.distance
    end)
    -- Avoid hundreds of native raycasts in a crowded scene.
    local checked = math.min(16, #candidates)
    local peaceful, blocked, self_hit = 0, 0, 0
    for i = 1, checked do
        local a = candidates[i].actor
        local allowed = o.hostile == false or hostile(player, a, o.use_aggro)
        if allowed == nil then
            unknown = unknown + 1
        elseif allowed ~= true then
            peaceful = peaceful + 1
        else
            local clear = true
            if o.line_of_sight ~= false then
                local hit, reason = game.world.raycast_segment(player.x, player.y+1, player.z, a.x, a.y+1, a.z)
                if not hit or type(hit.hit) ~= "boolean" then return nil, reason or "visibility unavailable" end
                clear = hit.hit == false or (hit.hit == true and hit.actor_key == a.key)
                if not clear then
                    blocked = blocked + 1
                    if hit.actor_key == player.key then self_hit = self_hit + 1 end
                end
            end
            if not current(w, p) then return nil, "world changed" end
            if clear then
                return {key=a.key, x=a.x, y=a.y, z=a.z, distance=candidates[i].distance,
                        sequence=actors.sequence, age_ms=actors.age_ms, source_key=player.key}
            end
        end
    end
    if not current(w, p) then return nil, "world changed" end
    local reason = string.format("no eligible target (checked %d/%d, same faction %d, non-hostile %d, unknown %d, blocked %d incl. self %d, out of range %d)",
        checked, #candidates, same, peaceful, unknown, blocked, self_hit, distant)
    if outside > 0 then reason = reason.." outside aim "..outside end
    return nil, reason, player
end

game.targeting = {}
function game.targeting.acquire(opts)
    local target, reason = select_target(opts)
    return target, reason
end

game.abilities = {}
local timing = {cooldown="number", charge_time="number", channel_interval="number", max_duration="number"}
function game.abilities.new(opts)
    local o, err = options(opts, timing)
    if not o then return nil, err end
    local cd, delay, interval, duration = o.cooldown or 0, o.charge_time or 0, o.channel_interval, o.max_duration or 30
    if not bounds(cd, 0, 3600) or not bounds(duration, 0.01, 300) or not bounds(delay, 0, duration)
        or delay == duration or (interval and not bounds(interval, 0.016, duration)) then
        return nil, "invalid ability timing"
    end
    local world, pause, start, next_tick, busy
    local ready, cast = 0, {}
    local function sync()
        local w, p, t = session()
        if w ~= world or p ~= pause then
            start = nil
            if w ~= world then ready = 0 end
            world, pause = w, p
        end
        if start and t and t-start >= duration then start = nil end
        return t
    end
    function cast:begin()
        local t = sync()
        if not t then return nil, "world unavailable" end
        if busy or start then return nil, "already casting" end
        if t < ready then return nil, "cooldown" end
        start, next_tick = t, t+delay
        return true
    end
    function cast:cancel()
        if busy then return nil, "request in progress" end
        start = nil
        return true
    end
    local function request(tick, callback)
        local t = sync()
        if busy or not start then return nil, "no active cast" end
        if tick ~= (interval ~= nil) or type(callback) ~= "function" then
            return nil, "expected the configured cast mode and a request callback"
        end
        if t < next_tick then return false, "waiting" end
        busy = true
        local ok, accepted, reason = pcall(callback, t-start)
        busy = false
        if not ok or accepted ~= true then
            start = nil
            if not ok then return nil, tostring(accepted) end
            return nil, reason or "request refused"
        end
        ready = t+cd
        if tick then next_tick = t+interval else start = nil end
        return true
    end
    function cast:release(callback) return request(false, callback) end
    function cast:tick(callback) return request(true, callback) end
    return cast
end

-- No server projectile or implied damage. Only advance a live, owned visual
-- after testing the whole travelled segment. Arrival without contact is a miss.
if not game.vfx.spawn then return end
game.projectiles = {}
local launch = {path="string", socket="string", actor_key="number", speed="number", max_distance="number",
                max_age_ms="number", require_lock="boolean", fallback_forward="boolean",
                use_aggro="boolean", aim_angle="number", homing="boolean", hit_radius="number"}

-- A swept sphere is an estimate, never a native collision report. Test the
-- entire segment so a fast visual cannot step over a stationary actor.
local function intercept(rows, player, o, x, y, z, nx, ny, nz)
    local dx, dy, dz = nx-x, ny-y, nz-z
    local len2 = dx*dx+dy*dy+dz*dz
    if len2 <= 1e-8 then return end
    local hits = {}
    for _, a in ipairs(rows) do
        if candidate(player, a) then
            local rx, ry, rz = a.x-x, a.y+1-y, a.z-z
            local b = rx*dx+ry*dy+rz*dz
            local c = rx*rx+ry*ry+rz*rz-o.hit_radius*o.hit_radius
            local disc = b*b-len2*c
            if disc >= 0 and (c <= 0 or b > 0) then
                local f = math.max(0, (b-math.sqrt(disc))/len2)
                if f <= 1 then hits[#hits+1] = {actor=a, fraction=f} end
            end
        end
    end
    table.sort(hits, function(l, r)
        if l.fraction == r.fraction then return l.actor.key < r.actor.key end
        return l.fraction < r.fraction
    end)
    for i=1,math.min(16,#hits) do
        local a, f = hits[i].actor, hits[i].fraction
        if hostile(player, a, o.use_aggro) == true then
            return {actor_key=a.key, x=x+dx*f, y=y+dy*f, z=z+dz*f}
        end
    end
end

function game.projectiles.launch_vfx(opts)
    local o, err = options(opts, launch)
    if not o then return nil, err end
    local speed, limit = o.speed or 30, o.max_distance or 35
    if not o.path or o.path == "" or not o.socket or o.socket == "" or not bounds(speed, 1, 250) then
        return nil, "expected effect path, socket name and speed 1..250"
    end
    local w, p, start = session()
    if not w then return nil, "world unavailable" end
    if o.fallback_forward and (o.actor_key or o.require_lock) then
        return nil, "forward fallback cannot override a required target"
    end
    if o.homing and not o.hit_radius then o.hit_radius = 0.8 end
    if o.hit_radius and not bounds(o.hit_radius, 0.05, 2) then return nil, "invalid actor hit radius" end
    local target, why, player = select_target{actor_key=o.actor_key, require_lock=o.require_lock,
                                             aim_angle=o.aim_angle, use_aggro=o.use_aggro,
                                             max_distance=limit, max_age_ms=o.max_age_ms}
    if not target and not (o.fallback_forward and player) then return nil, why end
    local origin, reason = game.vfx.socket_transform(o.socket)
    if not position(origin) or not origin.valid or not origin.matched then
        return nil, reason or "socket unavailable"
    end
    local dx, dy, dz, distance
    if target then
        dx, dy, dz = target.x-origin.x, target.y+1-origin.y, target.z-origin.z
        distance = math.sqrt(dx*dx + dy*dy + dz*dz)
    else
        local x, y, z = forward(player)
        if not x then return nil, "forward direction unavailable" end
        dx, dy, dz, distance = x*limit, y*limit, z*limit, limit
    end
    local guided = target and o.homing
    local travel = guided and limit or distance
    local lifetime = travel/speed
    if distance <= 0.0001 or distance > limit or lifetime > 10 or not current(w, p) then
        return nil, "shot outside travel limits"
    end
    local x, y, z = origin.x, origin.y, origin.z
    local fx, refusal = game.vfx.spawn(o.path, {x=x, y=y, z=z, duration=lifetime+0.5})
    if not fx then return nil, refusal or "effect unavailable" end
    local source = target and target.source_key or player.key
    local shot = {target_key=target and target.key or 0, source_key=source, fallback_reason=why}
    local last, launched = start, false
    local rows, shooter, sampled
    local ux, uy, uz = dx/distance, dy/distance, dz/distance
    local function stop()
        if fx then
            local effect = fx
            fx = nil
            return effect:stop()
        end
        return true
    end
    function shot:cancel() return stop() end
    function shot:step()
        if not fx then return nil, "shot closed" end
        local world, pause, t = session()
        if world ~= w or pause ~= p or t-last > 0.25 then
            stop()
            return nil, "shot interrupted"
        end
        -- alive() includes queued spawns. Wait for native preparation before
        -- advancing, then stop on loss of the active instance.
        local info = fx:info()
        if not info or info.pending or not info.prepared or not (info.cpu_active or info.gpu_active) then
            if info and not launched and t-start < 0.25 then return "pending" end
            stop()
            return nil, "effect inactive"
        end
        if not launched then
            launched, start, last = true, t, t
            return "flying"
        end
        local f = math.min(1, (t-start)/lifetime)
        if travel * (1-f) <= 0.0001 then f = 1 end
        if f < 1 and (t-last)*speed <= 0.0001 then return "flying" end
        -- Bound snapshot reads during flight. Never chase a replacement key.
        local age = o.max_age_ms or 250
        if (guided or o.hit_radius) and (not sampled or t-sampled >= 0.04 or rows.age_ms+(t-sampled)*1000 > age) then
            local reason
            rows, reason = game.actors(256)
            if not rows or not bounds(rows.age_ms, 0, age) or not current(w,p) then
                stop()
                return nil, reason or "stale flight snapshot"
            end
            shooter, sampled = nil, t
            local tracked
            for _, a in ipairs(rows) do
                if a.controlled then shooter = a end
                if guided and a.key == target.key then tracked = a end
            end
            if not position(shooter) or shooter.key ~= source or shooter.dead ~= false then
                stop()
                return nil, "caster changed"
            end
            if guided then
                if not tracked or not candidate(shooter, tracked) or hostile(shooter, tracked, o.use_aggro) ~= true then
                    stop()
                    return nil, "target lost"
                end
                local tx, ty, tz = tracked.x-x, tracked.y+1-y, tracked.z-z
                local len = math.sqrt(tx*tx+ty*ty+tz*tz)
                if len > 0.0001 then ux, uy, uz = tx/len, ty/len, tz/len end
            end
        end
        local step = math.min((t-last)*speed, travel-(last-start)*speed)
        local nx, ny, nz = x+ux*step, y+uy*step, z+uz*step
        local hit, error = game.world.raycast_segment(x, y, z, nx, ny, nz)
        if not hit or type(hit.hit) ~= "boolean" or not current(w, p) then
            stop()
            return nil, error or "collision unavailable"
        end
        if hit.hit then stop(); return "contact", hit end
        if o.hit_radius then
            local near = intercept(rows, shooter, o, x,y,z,nx,ny,nz)
            if not current(w,p) then stop(); return nil, "shot interrupted" end
            if near then stop(); return "proximity", near end
        end
        if f >= 1 then stop(); return "miss", {x=nx, y=ny, z=nz, actor_key=0} end
        local moved, failure = fx:set_pos(nx, ny, nz)
        if not moved then stop(); return nil, failure or "move refused" end
        x, y, z, last = nx, ny, nz, t
        return "flying"
    end
    return shot
end
