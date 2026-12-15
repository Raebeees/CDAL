-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Shot completion owns the audiovisual burst. Gameplay is a separate, opt-in
-- request against the actors that are still eligible at this endpoint.
local M = {}
local effect, pending, voices, preferred = nil, {}, {}, {}

-- Finite one-shot events named in the game sound catalog. Banks vary by
-- location and equipment. Keep the first event Wwise actually accepts.
local sounds = {
    launch = {"sfx_mon_myurdin_proj_fly_electric_shot", "sfx_obj_thunder_cast"},
    -- The weather event delays playback by 300 ms. The two layers of the
    -- thunder explosion play together, with no delay on the event or layers.
    impact = {"sfx_expl_thunder", "sfx_mon_taitan_boss_phase3_powerthunder_impact",
              "sfx_boss_wpn_spear_skill_impact_thunder"}
}

-- All of these banks contain their own media.
local banks = {
    sfx_mon_myurdin_proj_fly_electric_shot = "sfx_mon_myurdin_proj_fly_electric_shot",
    sfx_obj_thunder_cast = "sfx_marni_transmission_tower",
    sfx_expl_thunder = "sfx_expl_thunder",
    sfx_mon_taitan_boss_phase3_powerthunder_impact = "sfx_mon_taitan_boss_phase3",
    sfx_boss_wpn_spear_skill_impact_thunder = "sfx_wpn_spear_skill"
}

function M.sound(phase, cfg)
    if not cfg.GameSound or not game.audio or not game.audio.post then return end
    local choices, first, why = sounds[phase], preferred[phase] or 1, {}
    for n=0,#choices-1 do
        local i = (first-1+n) % #choices+1
        local name = choices[i]
        local bank, id, reason = banks[name]
        if bank and game.audio.post_banked then
            id, reason = game.audio.post_banked(name, bank)
        else
            local event = game.audio.event_id and game.audio.event_id(name)
            id, reason = game.audio.post(event or name)
        end
        if id and id > 0 then
            preferred[phase] = i
            -- Replace only our own previous impact after a successful post.
            if phase == "impact" and game.audio.stop then
                for j=#voices,1,-1 do
                    if voices[j].phase == phase then
                        game.audio.stop(voices[j].id)
                        table.remove(voices, j)
                    end
                end
            end
            voices[#voices+1] = {id=id, phase=phase, until_time=os.clock()+4}
            bsx.log("Game sound "..phase.." "..name.." playing_id="..id.." "..(reason or "resident"))
            return
        end
        if bank then why[#why+1] = bank.." "..tostring(reason) end
    end
    bsx.log("No game sound for "..phase.." ("..table.concat(why, " / ")..")")
end

local function stop_effect()
    if effect then effect:stop(); effect = nil end
end

function M.clear()
    stop_effect()
    if game.audio and game.audio.stop then
        for _, v in ipairs(voices) do game.audio.stop(v.id) end
    end
    pending, voices, preferred = {}, {}, {}
end

local function explode(p, cfg)
    stop_effect()
    M.sound("impact", cfg)
    local primary, alternate = "ludvig_lightning_b__exp2", "lightning_exp_d__exp5"
    if cfg.AlternateFX then primary, alternate = alternate, primary end
    local last
    for _, filter in ipairs({primary, alternate, "lightning_exp_", "lightning_spark", "lightning_arc"}) do
        local entries = game.vfx.catalog(filter, 4)
        if entries and entries[1] then
            local path = entries[1].path
            effect, last = game.vfx.spawn(path, {x=p.x,y=p.y,z=p.z,duration=3.5})
            if effect then bsx.log("Native burst "..path); return end
        end
    end
    bsx.log("No native burst ("..tostring(last or "no loaded lightning effect")..")")
end

-- Recoil starts on contact. A queued actor impulse alone doesn't activate
-- Havok bodies. Target the torso once the short upper-body preset is ready.
local function recoil(item, strength)
    if game.physics and game.physics.trigger_ragdoll and game.physics.apply_bone_impulse then
        local ok, why = game.physics.trigger_ragdoll("upper_additive_pulse", item.key, 0.30)
        if ok then
            local force = math.min(strength*4, 6+strength*2)
            ok, why = game.physics.apply_bone_impulse(item.key, "chest", item.dx, 0.08, item.dz, force)
            if ok then item.recoil = force; return true end
        end
        bsx.log("Recoil unavailable ("..tostring(why)..")")
    end
    local ok, why = game.actors.apply_impulse({key=item.key},item.dx,0.16,item.dz,strength)
    if not ok then bsx.log("Impulse refused ("..tostring(why)..")") end
    return ok == true
end

-- The status pass may run much later. Keep the impact direction, but check
-- both actor identities again before asking for a finite client-side fall.
local function finishing_push(item, rows)
    local physics = game.physics
    if not physics or not physics.trigger_ragdoll or not physics.apply_bone_impulse then
        return nil, "ragdoll controls unavailable"
    end
    if not rows or not rows.age_ms or rows.age_ms > 200 then return nil, "stale snapshot" end
    local player = rows[1]
    if not player or not player.controlled or player.dead ~= false or player.key ~= item.source
        or not item.caster or item.caster ~= player.actor then return nil, "caster changed" end
    local target
    for _, a in ipairs(rows) do
        if a.key == item.key then target = a; break end
    end
    if not target or target.controlled or not item.actor or item.actor ~= target.actor
        or target.kind ~= item.kind then return nil, "target changed" end
    if game.in_cutscene and game.in_cutscene() then return nil, "cutscene" end
    if target.dead or item.death then
        local tuning = physics.ragdoll_tuning and physics.ragdoll_tuning()
        if tuning and tuning.frame0_death_ragdoll then return nil, "Havok already handles death" end
    end
    -- Zero HP can precede the death notification by several seconds. Never
    -- change death flags, issue a second damage request or set global tuning.
    local ok, why = physics.trigger_ragdoll("dynamic", item.key, 6)
    if not ok then return nil, why end
    -- Reserve room for the contact recoil under the combined cap of 100.
    local force = math.min(item.push, 100 - (item.recoil or 0))
    ok, why = physics.apply_bone_impulse(item.key, "chest", item.dx, 0.20, item.dz, force)
    if not ok then return nil, "fall requested, shove refused ("..tostring(why)..")" end
    return true, string.format("chest %.1f", force)
end

-- The death event is for observation only. It never repeats a shove.
function M.death(e)
    for i=#pending,1,-1 do
        local item = pending[i]
        if item.key == e.actor_key and not item.death then
            item.death = true
            bsx.log(string.format("Death event actor %d source=%s at %.2fs", item.key,
                tostring(e.source_key), os.clock()-item.start))
            return
        end
    end
end

function M.poll()
    local now = os.clock()
    local rows
    for i=#voices,1,-1 do
        if now >= voices[i].until_time then table.remove(voices, i) end
    end
    for i=#pending,1,-1 do
        local item = pending[i]
        local age = now-item.start
        if not item.done and age >= 0 and now >= item.check then
            -- Pick up a fast receipt on the first frame it is available.
            item.check = age < 0.1 and now or now+0.016
            local r, why = game.combat.damage_result(item.ticket)
            if not r or r.state ~= "pending" or age >= 2 then
                item.done = true
                bsx.log(string.format("Server %s actor %d state=%s before=%s after=%s dead_flag=%s at %.2fs",
                    item.direct and "direct" or "splash", item.key, r and r.state or tostring(why),
                    tostring(r and r.before_hp), tostring(r and r.after_hp), tostring(r and r.dead_flag), age)
                    ..(r and r.fault_stage and " stage="..r.fault_stage or "")
                    ..(r and r.pass and " pass="..r.pass.." wait_ms="..tostring(r.wait_ms) or ""))
                if r and r.state == "applied" and r.actor_key == item.key
                    and r.before_hp and r.before_hp > 0 and r.after_hp == 0 then
                    item.depleted = true
                    if age < 2 and item.push > 0 and item.dx then
                        rows = rows or game.actors(256)
                        local ok, detail = finishing_push(item, rows)
                        bsx.log(string.format("Finishing push actor %d %s at %.2fs (%s)", item.key,
                            ok and "requested" or "skipped", age, tostring(detail)))
                    end
                end
            end
        end
        if item.direct and item.hp and age >= item.observe then
            local hp = game.actors.stat(item.key, 0)
            bsx.log(string.format("Observed HP on actor %d before %.1f after %s at %.2fs", item.key,
                item.hp/1000, hp and string.format("%.1f", hp.current/1000) or "unavailable", age))
            item.observe = item.observe < 1 and 1.0 or math.huge
        end
        if age < 0 or age >= (item.depleted and not item.death and 8 or 2) then
            table.remove(pending, i)
        end
    end
end

local function distance(p, a)
    local x,y,z = a.x-p.x, a.y+1-p.y, a.z-p.z
    return math.sqrt(x*x+y*y+z*z)
end

local function apply(p, source, cfg)
    if game.in_cutscene and game.in_cutscene() then return nil, "cutscene" end
    local rows, why = game.actors(256)
    if not rows or not rows.age_ms or rows.age_ms > 200 then return nil, why or "stale snapshot" end
    local player = rows[1]
    if not player or not player.controlled or player.dead ~= false or player.key ~= source
        or not player.x or not player.z then
        return nil, "caster changed"
    end
    local direct, nearby, seen = p.actor_key or 0, {}, {[source]=true}
    for _, a in ipairs(rows) do
        if a.key and a.key > 0 and not seen[a.key] and not a.controlled and a.dead == false
            and (a.kind == "normal" or a.kind == "child") and a.x and a.y and a.z then
            local d = distance(p,a)
            local first = a.key == direct
            if (first and d <= cfg.HitRadius+0.75) or
               (not first and cfg.SplashDamage > 0 and cfg.SplashRadius > 0 and d <= cfg.SplashRadius) then
                nearby[#nearby+1] = {key=a.key, actor=a.actor, kind=a.kind, distance=d, direct=first}
                seen[a.key] = true
            end
        end
    end
    table.sort(nearby, function(a,b)
        if a.direct ~= b.direct then return a.direct end
        if a.distance == b.distance then return a.key < b.key end
        return a.distance < b.distance
    end)
    local count, splash, pushed = 0, 0, false
    for i=1,math.min(16,#nearby) do
        if splash >= 8 then break end
        local item = nearby[i]
        -- Recheck the key, hostility, fresh pose, distance and line of sight.
        local a = game.targeting.acquire{actor_key=item.key, use_aggro=true,
            max_age_ms=200, max_distance=cfg.Range+cfg.SplashRadius+2}
        if a and a.source_key == source then
            local d = distance(p,a)
            local valid = d <= (item.direct and cfg.HitRadius+0.75 or cfg.SplashRadius)
            if valid and not item.direct and d > 0.0001 then
                local wall = game.world.raycast_segment(p.x,p.y,p.z,a.x,a.y+1,a.z)
                valid = wall and (wall.hit == false or (wall.hit == true and wall.actor_key == a.key))
            end
            local before = valid and item.direct and game.actors.stat(a.key, 0)
            if valid and (not before or before.current > 0) then
                local origin = item.direct and player or p
                local dx, dz = a.x-origin.x, a.z-origin.z
                local len = math.sqrt(dx*dx+dz*dz)
                if len > 0.001 then item.dx, item.dz = dx/len, dz/len end
                local hp = math.floor((item.direct and cfg.Damage or cfg.SplashDamage)+0.5)
                if hp > 0 then
                    if not game.combat.damage_actor or not game.combat.damage_result then
                        return nil, "update the API 10 host for ability damage", count
                    end
                    local ticket, err = game.combat.damage_actor(a.key, hp, source)
                    if not ticket then return nil, err or "damage request refused", count end
                    count = count+1
                    if not item.direct then splash = splash+1 end
                    item.source, item.caster, item.ticket = source, player.actor, ticket
                    item.hp, item.start, item.observe = before and before.current, os.clock(), 0.22
                    item.check = item.start
                    item.push = cfg.FinishingPush * (item.direct and 1 or 0.55)
                    pending[#pending+1] = item
                end
                if item.direct and cfg.Knockback > 0 and item.dx then
                    pushed = recoil(item, cfg.Knockback)
                end
            end
        end
    end
    return count, string.format("direct=%d splash=%d knockback=%s", count-splash,splash,tostring(pushed))
end

function M.finish(state, p, source, cfg)
    if not p or not p.x or not p.y or not p.z then
        bsx.log("No impact point available")
        return
    end
    explode(p,cfg)
    local label = state == "miss" and "range limit" or state.." actor "..tostring(p.actor_key)
    if cfg.CombatEnabled ~= true then bsx.log("Visual burst at "..label); return end
    local count, msg, partial = apply(p, source, cfg)
    if not count then
        bsx.log("Impact refused after "..(partial or 0).." queued ("..tostring(msg)..")")
        if bsx.ui and bsx.ui.toast then
            pcall(bsx.ui.toast, tostring(msg):sub(1,150), {title="Arc Beacon",level="warn"})
        end
        return
    end
    bsx.log("Burst at "..label.." queued "..msg)
end

return M
