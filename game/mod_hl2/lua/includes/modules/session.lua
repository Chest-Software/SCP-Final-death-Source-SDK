-- Shared helpers for Lua game modes. This module does not register game hooks.
local session = {}

function session.shuffled(values, random)
    local result = {}
    for index, value in ipairs(values) do result[index] = value end
    random = random or math.random
    for index = #result, 2, -1 do
        local other = random(index)
        result[index], result[other] = result[other], result[index]
    end
    return result
end

function session.assignRoles(players, order, fallback, random)
    local assignments = {}
    for index, player in ipairs(session.shuffled(players, random)) do
        assignments[player] = order[index] or fallback
    end
    return assignments
end

function session.remaining(deadline, now)
    return math.max(0, math.ceil(deadline - now))
end

function session.valid(entity)
    -- The SDK uses different userdata metatables for players and entities.
    return entity ~= nil and tostring(entity) ~= "NULL"
end

if _GAME then
    function session.players(includeBots)
        local result = {}
        for index = 1, gpGlobals.maxClients() do
            local player = UTIL.PlayerByIndex(index)
            if session.valid(player) and player:GetUserID() > 0 and (includeBots or not player:IsFakeClient()) then
                result[#result + 1] = player
            end
        end
        return result
    end

    function session.loadout(player, weapons, ammo)
        player:RemoveAllItems(true)
        player:EquipSuit()
        for _, classname in ipairs(weapons or {}) do player:GiveNamedItem(classname) end
        for name, count in pairs(ammo or {}) do player:GiveAmmo(count, name) end
    end

    function session.teleport(player, position, yaw)
        local angles = QAngle(0, yaw or 0, 0)
        player:Teleport(position, angles, Vector(0, 0, 0))
        player:SnapEyeAngles(angles)
    end
end

return session

