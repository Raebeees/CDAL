-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Read only. An animation transition and a hit are independent observations.
local function transition(phase, action)
    bsx.log(string.format("Layer %d %s at %.0f%% (actor %d)",
        action.layer, phase, 100*action.progress, action.actor_key))
end
for layer = 0, 1 do
    assert(game.combat.watch_actions(layer, transition))
end

bsx.on("world_ready", function()
    for layer = 0, 1 do
        local sample, reason = game.combat.action(layer)
        if not sample then
            bsx.log("Layer "..layer.." unavailable on entry ("..tostring(reason)..")")
        end
    end
end)

local subscribed, why = pcall(bsx.on, "hit", function(event)
    if not event.attacker_key or not event.skill_key or event.skill_key == 0 then return end
    local actors = game.actors(1)
    if not actors or actors.age_ms > 250 then return end
    local player = actors[1]
    if player and player.controlled and player.key == event.attacker_key then
        bsx.log(string.format("Observed hit from skill %d on actor %d", event.skill_key, event.target_key))
    end
end)
if not subscribed then bsx.log("Hit observations unavailable ("..tostring(why)..")") end
