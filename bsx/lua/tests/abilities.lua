-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
local root = assert(arg[1])
local time, world, pause = 0, 1, 0
local function clock()
    if world then return world, pause, time end
end
local actor = {controlled=true, key=1, x=0, y=0, z=0, dead=false, faction=7}
local friend = {key=2, x=2, y=0, z=0, dead=false, faction=7, kind="normal"}
local enemy = {key=3, x=10, y=0, z=0, dead=false, faction=8, kind="normal"}
local rows = {actor, friend, enemy, sequence=456, age_ms=100}
local lock = {actor_key=3, age_ms=125}
local relation, angry, sample, onframe = 1, false
local ray, calls, moves, stops = {hit=false}, 0, 0, 0
local info = {prepared=true, cpu_active=true}
local socket = {x=0, y=1, z=0, matched=true, valid=true}
local fx = {
    info=function() return info end,
    stop=function() stops = stops+1; return true end,
    set_pos=function(_, x, y, z) moves = moves+1; return true end
}
bsx = {on=function(event, cb)
    assert(event == "frame")
    onframe = cb
    return {off=function() onframe = nil end}
end}
game = {
    actors=setmetatable({has_aggro=function() return angry end}, {__call=function() return rows end}),
    factions={agreement=function() return relation end},
    combat={action=function() return sample end},
    world={target=function() return lock end, raycast_segment=function(...)
        calls = calls+1
        return ray, "ray refused"
    end},
    vfx={socket_transform=function() return socket end, spawn=function() return fx, "spawn refused" end}
}
assert(loadfile(root.."/abilities.lua"))(clock)
local get = game.targeting.acquire
assert(get().key == 3 and get().sequence == 456 and get().actor == nil)
assert(get{hostile=false}.key == 2)
assert(not get{actor_key=1} and not get{actor_key=2} and not get{actor_key=4})
assert(not get{actor_key=3, max_distance=9} and not get{max_distance=0/0})
assert(not get{max_distnace=1} and not get{max_age_ms=99})
assert(not get{require_lock=true, max_age_ms=120})
assert(get{require_lock=true, max_age_ms=125}.key == 3)
lock.actor_key = 2
assert(not get{require_lock=true} and not get{require_lock=true, actor_key=3})
lock.actor_key = 3
enemy.x = 100
assert(not get{require_lock=true, max_distance=35})
enemy.x, enemy.y = 10, nil
assert(not get{require_lock=true})
enemy.y, enemy.dead = 0, true
assert(not get())
enemy.dead = nil
assert(not get())
enemy.dead, enemy.faction = false, nil
assert(not get())
enemy.kind = "child"
assert(not get())
angry = true
assert(get().key == 3)
enemy.kind, enemy.faction = "normal", 8
for _, r in ipairs{3, 4, 5, -1} do relation = r; assert(not get()) end
relation, ray = 0, {hit=true, actor_key=0}
assert(not get() and get{line_of_sight=false}.key == 3)
ray.actor_key = 3
assert(get().key == 3)
ray = nil
local result, why = get()
assert(not result and why == "ray refused")
ray = {hit=false}
-- Friendly crowds do not hide an eligible actor beyond the first 16 rows.
for i = 1, 16 do
    rows[#rows+1] = {key=i+10, x=1, y=0, z=0, dead=false, faction=7, kind="normal"}
end
assert(get().key == 3)
-- The live game can fill all 16 slots with faction 65535.
for i = 4, #rows do rows[i].faction = 65535 end
assert(get().key == 3)
assert(get{hostile=false}.key == 11)
for i = #rows, 4, -1 do rows[i] = nil end
relation = 4
result, why = get()
assert(not result and why:find("non-hostile 1", 1, true) and why:find("same faction 1", 1, true))
relation = nil
result, why = get()
assert(not result and why:find("unknown 1", 1, true))
relation = 1

local phases = {}
local watcher = assert(game.combat.watch_actions(0, function(phase, s)
    phases[#phases+1] = phase
    s.attack = false
end))
local function frame(attack, recovery, elapsed, k)
    sample = {attack=attack, recovery=recovery, elapsed=elapsed, actor_key=k or 1}
    onframe()
end
frame(false,false,0)
frame(true,false,0.2)
frame(true,true,0.7)
frame(true,true,0.8)
frame(true,false,0.1)
frame(false,false,0.2)
sample = nil
onframe()
frame(true,false,0.3)
frame(false,false,0,2)
world = world+1
frame(true,false,0,2)
pause = pause+1
frame(false,false,0,2)
assert(table.concat(phases,",") == "enter,recovery,restart,exit")
watcher:off()
assert(not onframe and not game.combat.watch_actions(2, function() end))

local new = game.abilities.new
assert(not new{charge_time=1, max_duration=1} and not new{channel_interval=0})
local cast = assert(new{cooldown=2, charge_time=1})
assert(cast:begin() and not cast:begin())
local count = 0
local function accept()
    count = count+1
    assert(not cast:release(accept) and not cast:cancel())
    return true
end
assert(cast:release(accept) == false and count == 0)
time = 1
assert(cast:release(accept) and count == 1 and not cast:begin())
time = 3
assert(cast:begin())
time = 4
result, why = cast:release(function() return nil, "queue full" end)
assert(result == nil and why == "queue full" and cast:begin())
time = 5
assert(not cast:release(function() error("failure") end) and cast:begin())
world = world+1
time = 6
assert(not cast:release(accept) and count == 1 and cast:begin())
pause = pause+1
time = 7
assert(not cast:release(accept))
cast = assert(new{channel_interval=0.25, max_duration=2})
local channel = cast
assert(channel:begin() and channel:tick(accept))
time = 8.5
assert(channel:tick(accept) and channel:tick(accept) == false and count == 3)
time = 9
assert(not channel:tick(accept) and channel:begin() and channel:cancel())
assert(not channel:tick(accept))

local function launch()
    return game.projectiles.launch_vfx{actor_key=3, path="sample.effect", socket="hand", speed=20}
end
socket.matched = false
assert(not launch())
socket.matched = true
local saved = fx
fx = nil
result, why = launch()
assert(not result and why == "spawn refused")
fx = saved
local shot = assert(launch())
local before = calls
info.pending = true
assert(shot:step() == "pending" and calls == before)
info.pending = false
assert(shot:step() == "flying")
time = time+0.125
assert(shot:step() == "flying" and moves == 1)
time = time+0.125
ray = {hit=true, actor_key=0, x=3, y=1, z=0}
local state, hit = shot:step()
assert(state == "contact" and hit == ray and stops == 1)
assert(not shot:step() and shot:cancel() and stops == 1)
ray = {hit=false}
shot = assert(launch())
assert(shot:step() == "flying")
time = time+0.25
assert(shot:step() == "flying")
time = time+0.25
assert(shot:step() == "miss" and stops == 2)
shot = assert(launch())
world = world+1
assert(not shot:step() and stops == 3)
shot = assert(launch())
time = time+1
assert(not shot:step() and stops == 4)
shot = assert(launch())
assert(shot:step())
info.cpu_active = false
assert(not shot:step() and stops == 5)
info.cpu_active = true
shot = assert(launch())
assert(shot:step())
time, ray = time+0.125, nil
assert(not shot:step() and stops == 6)
ray = {hit=false}
shot = assert(launch())
assert(shot:step())
fx.set_pos = function() return nil, "move refused" end
time = time+0.125
assert(not shot:step() and stops == 7)
-- Run the real example with a controlled clock, key presses and a partial flight.
package.path = root.."/examples/arc_beacon/?.lua;"..package.path
os.clock = function() return time end
game.camera = {pose=function() return {valid=true,fwd_x=1,fwd_y=0,fwd_z=0} end}
local events, binding, log, unbound = {}, nil, {}, false
bsx.on = function(name, fn) events[name] = fn end
local override
bsx.config = {string=function(section, key, fallback)
    assert(section == "ArcBeacon" and key == "Hotkey" and fallback == "o")
    return override or fallback
end}
bsx.hotkey = function(chord, fn)
    assert(chord == (override or "o"))
    binding = fn
    return {off=function() unbound = true end}
end
bsx.log = function(msg) log[#log+1] = msg end
game.vfx.sockets = function() return {"Bip01_R_Hand"} end
game.vfx.active = function() return {} end
game.vfx.catalog = function(filter)
    if filter ~= "spark" then return {} end
    return {{path="sample.effect"}}
end
fx.set_pos = function() moves = moves+1; return true end
assert(loadfile(root.."/examples/arc_beacon/main.lua"))()
binding()
time = time+0.125
events.frame()
local previous_moves = moves
time = time+0.125
events.frame()
time = time+0.125
events.frame()
assert(moves == previous_moves+1)
ray = {hit=true, actor_key=2, x=2, y=1, z=0}
time = time+0.125
events.frame()
assert(log[#log] == "Visual burst at contact actor 2" and stops == 8)
binding()
assert(log[#log] == "cooldown")
time = time+2
binding()
events.save_load()
time = time+0.5
events.frame()
assert(stops == 8)
on_unload()
assert(unbound)
for _, button in ipairs{"mouse4", "mouse5", "mouse3"} do
    override, binding, unbound = button, nil, false
    assert(loadfile(root.."/examples/arc_beacon/main.lua"))()
    assert(binding and log[#log]:find(button, 1, true))
    binding()
    binding()
    assert(stops == 8)
    on_unload()
    assert(unbound)
end
-- Reproduce the playtest with plain O and no nearby enemy. The flight must
-- move from the hand, never from a guessed target or the player's origin.
local camera = {valid=true, fwd_x=0, fwd_y=-0.611, fwd_z=0.5}
game.camera = {pose=function() return camera end, world_to_screen=function() return {on_screen=true} end}
local toast, pos, spawned = nil, nil, 0
local spheres, lines, cleared = 0, 0, 0
bsx.draw = {
    clear=function() cleared = cleared+1 end,
    world_sphere=function(x,y,z,r)
        assert(y == socket.y and x == 0 and z == (pos and pos[3] or 0) and r >= 0.02)
        spheres = spheres+1
        return true
    end,
    world_line=function() lines = lines+1; return true end
}
bsx.ui = {toast=function(msg) toast = msg end}
local projectile = "fx_ludvig_lightning_b__projectile2.action.effect"
game.vfx.catalog = function(filter)
    if filter ~= "ludvig_lightning_b__projectile2" then return {} end
    return {{path=projectile}}
end
game.vfx.spawn = function(path, opts)
    assert(opts.x == socket.x and opts.y == socket.y and opts.z == socket.z)
    pos = {opts.x,opts.y,opts.z}
    spawned = spawned + 1
    return fx
end
game.vfx.active = function()
    return {{path=projectile, local_x=pos[1],local_y=pos[2],local_z=pos[3],
        x=pos[1],y=pos[2],z=pos[3],world_valid=true,emitter_count=2,gpu_emitter_count=1}}
end
fx.set_pos = function(_, x, y, z) pos = {x, y, z}; return true end
override, unbound, ray, enemy.x = "o", false, {hit=false}, 50
assert(loadfile(root.."/examples/arc_beacon/main.lua"))()
binding()
time = time+0.125
events.frame()
assert(spheres == 0 and spawned == 0)
time = time+0.125
events.frame()
assert(spawned == 1 and spheres == 0 and log[#log]:find("out of range 1", 1, true))
time = time+0.125
events.frame()
assert(pos[1] == 0 and pos[2] == 1 and pos[3] == 2.25)
assert(spheres == 0 and lines == 0 and cleared == 0 and log[#log]:find("Native flight sample",1,true))
ray = {hit=true, actor_key=0, x=0, y=1, z=3}
time = time+0.125
events.frame()
assert(log[#log] == "Visual burst at contact actor 0" and stops == 9 and cleared == 0)
time = time+2
enemy.x, ray = 10, {hit=false}
camera.fwd_x, camera.fwd_z = 1, 0
binding()
time = time+0.25
events.frame()
assert(spawned == 2 and log[#log]:find("actor 3",1,true))
binding()
assert(toast == "Cancelled" and stops == 10 and cleared == 0)
time = time+2
rows.age_ms = 501
binding()
time = time+0.25
events.frame()
assert(spawned == 2 and toast:find("stale actor snapshot", 1, true))
rows.age_ms = 100
on_unload()
assert(unbound)

local opts = {path="sample.effect", socket="hand", max_distance=24, speed=12}
local function fire() return game.projectiles.launch_vfx(opts) end
ray = {hit=true, actor_key=actor.key}
result, why = fire()
assert(not result and why:find("blocked 1 incl. self 1", 1, true))
opts.fallback_forward = true
shot = assert(fire())
assert(shot.target_key == 0 and shot.fallback_reason:find("blocked 1", 1, true))
assert(shot:step() == "flying")
time = time+0.125
assert(shot:step() == "contact")
opts.actor_key = 3
assert(not fire())
opts.actor_key, opts.require_lock = nil, true
assert(not fire())
opts.require_lock, ray = false, nil
assert(not fire())
ray = {}
assert(not fire())
ray, relation = {hit=false}, 4
camera.fwd_x = 0
camera.fwd_z = 0/0
assert(not fire())
actor.yaw_deg = 90
shot = assert(fire())
assert(shot.target_key == 0 and shot:step() == "flying")
time = time+0.125
assert(shot:step() == "flying" and pos[1] == 1.5 and math.abs(pos[3]) < 1e-6)
pause = pause+1
assert(not shot:step())
actor.dead = true
assert(not fire() and spawned == 4)

-- Guided, player-hostile contacts. A nearby friend and a candidate behind
-- the camera must never pull the shot off the player-facing enemy.
actor.dead, camera.fwd_x, camera.fwd_y, camera.fwd_z = false, 1, 0, 0
enemy.faction, enemy.x, enemy.z = 65535, 7, 0
local rear = {key=4,kind="normal",dead=false,faction=9,x=-2,y=0,z=0}
rows[4], relation = rear, 1
local aggro = {}
game.actors.has_aggro = function(k, pk) assert(pk == actor.key); return aggro[k] == true end
assert(not get{aim_angle=45,use_aggro=true})
aggro[3] = true
assert(get{aim_angle=45,use_aggro=true}.key == 3)
assert(not get{aim_angle=45} and not get{aim_angle=0,use_aggro=true})
assert(not get{aim_angle=-1} and not get{aim_angle=91})
enemy.faction, relation = 8, 3
assert(not get{actor_key=3,use_aggro=true})
relation = 4
assert(get{actor_key=3,use_aggro=true}.key == 3)
enemy.faction = 65535
local guided = {path="visual.effect",socket="hand",speed=40,max_distance=24,
                homing=true,aim_angle=50,use_aggro=true,hit_radius=0.8,fallback_forward=true}
local function fly()
    local s = assert(game.projectiles.launch_vfx(guided))
    assert(s.target_key == 3 and s.source_key == 1 and s:step() == "flying")
    return s
end
shot = fly()
enemy.z = 2
time = time+0.125
assert(shot:step() == "flying" and pos[3] > 1)
time = time+0.125
state, hit = shot:step()
assert(state == "proximity" and hit.actor_key == 3 and hit.x < enemy.x and hit.z > 1)
assert(not shot:step())
enemy.z = 0
shot = fly()
ray = {hit=true,actor_key=0,x=1,y=1,z=0}
time = time+0.25
state,hit = shot:step()
assert(state=="contact" and hit==ray)
ray = {hit=false}
shot = fly()
aggro[3] = false
time = time+0.125
assert(not shot:step())
aggro[3] = true
shot = fly()
rows.age_ms = 480
time = time+0.125
assert(not shot:step())
rows.age_ms = 10
shot = fly()
actor.key = 100
time = time+0.125
assert(not shot:step())
actor.key = 1
guided.hit_radius = -1
assert(not game.projectiles.launch_vfx(guided))
guided.hit_radius, guided.aim_angle = 0.8, 0
shot = assert(game.projectiles.launch_vfx(guided))
assert(shot.target_key == 0 and shot:step() == "flying")
time = time+0.25
state,hit = shot:step()
assert(state=="proximity" and hit.actor_key == 3 and math.abs(hit.x-6.2) < 1e-6)

-- Play the real example through one O press and inspect the exact requests.
local controls, requests, voices, impulses, blasts = {}, {}, {}, {}, {}
bsx.draw = nil
bsx.ui.mcm = function(meta, schema)
    assert(meta.section == "ArcBeacon")
    for _,item in ipairs(schema) do
        if item.key then controls[item.key] = item.default end
    end
    return {get=function(k) return controls[k] end}
end
bsx.audio = {play=function() error("no synthesized sound") end}
local refused, stopped = 0, {}
game.audio = {post=function() error("duplicate or unnecessary post") end, post_banked=function(name,bank)
    assert(bank == ({
        sfx_mon_myurdin_proj_fly_electric_shot="sfx_mon_myurdin_proj_fly_electric_shot",
        sfx_expl_thunder="sfx_expl_thunder",
        sfx_mon_taitan_boss_phase3_powerthunder_impact="sfx_mon_taitan_boss_phase3"
    })[name])
    if name == "sfx_expl_thunder" and #voices>2 then
        refused = refused+1
        return nil,"bank not loaded"
    end
    voices[#voices+1] = name
    return 40+#voices, "simulated bank"
end,stop=function(id)
    assert(id and id>40)
    stopped[#stopped+1]=id
end}
game.actors.stat = function(k,id) assert(id==0); return {current=5000} end
game.combat.damage_actor = function(k,hp,source)
    assert(source==actor.key and k~=actor.key and k~=friend.key)
    requests[#requests+1] = {k,hp}
    return #requests
end
game.combat.damage_result = function(ticket)
    local r = assert(requests[ticket])
    return {state="applied",actor_key=r[1],before_hp=5,after_hp=0,dead_flag=true}
end
game.actors.apply_impulse = function(a,x,y,z,power)
    assert(a.key == 3 and x > 0 and power==3)
    impulses[#impulses+1] = a.key
    return true
end
game.vfx.catalog = function(filter)
    if filter == "lightning_cast_a__cast1." then return {} end
    if filter == "ludvig_lightning_b__exp2" then return {{path="burst.effect"}} end
    return {{path=projectile}}
end
local spawn = game.vfx.spawn
game.vfx.spawn = function(path,params)
    if path == "burst.effect" then
        blasts[#blasts+1] = params
        return {stop=function() return true end}
    end
    return spawn(path,params)
end
actor.actor, enemy.actor = 101, 103
local other = {key=5,actor=105,kind="normal",dead=false,faction=65535,x=7,y=0,z=1.5}
local blocked = {key=6,kind="normal",dead=false,faction=65535,x=7,y=0,z=-1.5}
rows[5],rows[6],rows[7],aggro[5],aggro[6] = other,other,blocked,true,true
friend.x = 6
game.world.raycast_segment=function(x,y,z,ex,ey,ez)
    if x > 5 and ez < -1 then return {hit=true, actor_key=0} end
    return {hit=false}
end
assert(loadfile(root.."/examples/arc_beacon/main.lua"))()
assert(not controls.CombatEnabled and controls.Damage == 25)
controls.CombatEnabled, controls.Damage, controls.SplashDamage = true, 31, 7
local function advance(dt) time=time+dt; events.frame() end
binding()
advance(0.25)
advance(0.2)
advance(0.2)
assert(#requests == 2 and requests[1][1]==3 and requests[1][2]==31)
assert(requests[2][1]==5 and requests[2][2]==7 and #impulses==1)
assert(#voices == 2 and voices[1]=="sfx_mon_myurdin_proj_fly_electric_shot")
assert(voices[2]=="sfx_expl_thunder" and refused==0 and #stopped==0)
assert(#blasts==1 and math.abs(blasts[1].x-6.1)<0.001)
advance(0.25)
assert(#requests==2 and log[#log]:find("Observed HP",1,true))
assert(log[#log-2]:find("Server direct actor 3 state=applied before=5 after=0 dead_flag=true",1,true))
assert(log[#log-1]:find("ragdoll controls unavailable",1,true))
events.death{actor_key=3,source_key=1}
assert(log[#log]:find("Death event actor 3 source=1",1,true))
-- A manual miss bursts at the real range endpoint, with no health changes.
controls.AimAngle,controls.Range,controls.GameSound = 0,5,false
aggro[3],aggro[5],aggro[6] = false,false,false
advance(2)
binding()
advance(0.25)
advance(0.2)
advance(0.2)
assert(#requests==2 and #voices==2 and #blasts==2 and math.abs(blasts[2].x-5)<0.0001)
-- Refusal must not be reported as acceptance. No impulse follows a failed request.
aggro[3], controls.Range, controls.AimAngle = true,24,50
controls.GameSound = true
local queue_damage = game.combat.damage_actor
game.combat.damage_actor=function() return nil, "queue full" end
advance(2)
binding()
advance(0.25)
advance(0.2)
advance(0.2)
assert(#impulses==1 and log[#log]:find("refused after 0 queued",1,true))
assert(#voices==4 and voices[4]=="sfx_mon_taitan_boss_phase3_powerthunder_impact" and refused==1)
assert(#stopped==0) -- The previous short impact has already expired.

-- Reproduce the final direct hit: the server took 625 ms to report 5 -> 0
-- with a clear dead flag. Only the matching receipt may trigger a fall.
local presets, shoves, results = {}, {}, {}
game.physics = {
    trigger_ragdoll=function(preset,k,duration)
        assert(k==enemy.key or k==other.key)
        presets[#presets+1]={preset,k,duration}
        return true
    end,
    apply_bone_impulse=function(k,bone,x,y,z,force)
        assert(bone=="chest" and y>0 and y<=0.2 and force>0 and force<=100)
        shoves[#shoves+1]={key=k,x=x,z=z,force=force}
        return true
    end
}
game.combat.damage_actor = queue_damage
game.combat.damage_result=function(ticket)
    return results[ticket] or {state="pending",actor_key=requests[ticket][1]}
end
local function depleted(key)
    return {state="applied",actor_key=key,before_hp=5,after_hp=0,dead_flag=false}
end
local impact = require("impact")
local function burst()
    impact.finish("proximity",{x=6.1,y=1,z=0,actor_key=3},actor.key,controls)
    return #requests
end
aggro[5] = true
assert(controls.FinishingPush==65)
local t = burst()
assert(#stopped==1 and stopped[1]==44)
assert(#presets==1 and presets[1][1]=="upper_additive_pulse" and presets[1][3]==0.30)
assert(#shoves==1 and shoves[1].key==3 and shoves[1].force==12)
advance(0.25)
assert(#presets==1 and #shoves==1)
results[t-1],results[t]=depleted(3),depleted(5)
controls.FinishingPush = 90 -- this change applies only to the next cast
advance(0.375)
assert(#presets==3 and #shoves==3 and #requests==t)
assert(presets[3][1]=="dynamic" and presets[3][2]==3 and presets[3][3]==6)
assert(shoves[3].x>0.99 and shoves[3].z==0 and shoves[3].force==65)
assert(shoves[2].key==5 and shoves[2].z>shoves[2].x and shoves[2].force==65*0.55)
advance(4.375)
events.death{actor_key=3,source_key=1}
assert(log[#log]:find("Death event actor 3 source=1 at 5.00s",1,true))
advance(0.1)
assert(#presets==3 and #shoves==3 and #requests==t)

-- A death flag or HP observation by itself, stale worlds and recycled keys
-- cannot prove this ticket emptied this actor's HP.
controls.GameSound,controls.SplashRadius,controls.Knockback = false,0,0
for _, bad in ipairs{
    {state="applied",actor_key=3,before_hp=63,after_hp=38},
    {state="applied",actor_key=3,before_hp=0,after_hp=0,dead_flag=true},
    {state="fault",actor_key=3,before_hp=5,after_hp=0},
    {state="no_scope",actor_key=3}, depleted(5)
} do
    results[burst()]=bad
    advance(0.02)
end
results[burst()]=depleted(3)
enemy.actor=203
advance(0.02)
enemy.actor=103
results[burst()]=depleted(3)
actor.actor=201
advance(0.02)
actor.actor=101
results[burst()]=depleted(3)
rows.age_ms=201
advance(0.02)
rows.age_ms=10
results[burst()]=depleted(3)
events.save_load()
advance(0.02)
results[burst()]=depleted(3)
advance(2.1)
controls.FinishingPush=0
results[burst()]=depleted(3)
advance(0.02)
controls.FinishingPush=90
results[burst()]=depleted(3)
enemy.dead=true
game.physics.ragdoll_tuning=function() return {frame0_death_ragdoll=true} end
advance(0.02)
enemy.dead=false
assert(#presets==3 and #shoves==3)
controls.Knockback,controls.FinishingPush=12,100
results[burst()]=depleted(3)
advance(0.02)
assert(#shoves==5 and shoves[4].force+shoves[5].force==100)
controls.Knockback=0
game.physics.trigger_ragdoll=function() return nil,"declined" end
results[burst()]=depleted(3)
advance(0.02)
assert(#shoves==5 and log[#log]:find("skipped",1,true))
-- High refresh rates can deliver confirmation before the 16 ms poll interval.
local fast = burst()
advance(0.004)
results[fast]=depleted(3)
results[fast].pass,results[fast].wait_ms="requested",4
advance(0.004)
assert(log[#log-1]:find("pass=requested wait_ms=4",1,true))
on_unload()
print("API 10 ability checks passed")
