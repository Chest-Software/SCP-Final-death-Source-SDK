include("shared.lua")
local session = require("session")
require("concommand")
require("random")
include("maps.lua")

local roles = Breach.roles
local infectedClass = Breach.infectedClass
local lobbyTime, resultTime = 10, 9
local fixedObserver, roaming = 3, 7
local hideAllHUD, hideHealthHUD = 2^2, 2^3
local humanRoles = { "class_d", "guard", "scientist" }
local soloRoleIndex
local round, layout, background
local nextUpdate, nextMessage = 0, 0
local maps = Breach.maps
local maxPlayers = cvar.FindVar("breach_max_players")

local function canStartRound(player)
    if engine.IsDedicatedServer() or not session.valid(player) then return false end
    local host = UTIL.GetListenServerHost()
    return session.valid(host) and player:GetUserID() == host:GetUserID()
end

function GM:ClientConnect(connectedPlayers)
    local limit = maxPlayers:GetInt()
    if limit > 0 and connectedPlayers >= limit then
        return "The NUS server has reached its player limit."
    end
end

local function position(point)
    return Vector(point[1], point[2], point[3])
end

local function changePhase(phase, duration)
    round.phase = phase
    round.deadline = gpGlobals.curtime() + duration
    nextMessage = 0
end

local function removeNPCs()
    local unwanted = {}
    local entity = gEntList.FirstEnt()
    while session.valid(entity) do
        if entity:GetClassname():match("^npc_") then unwanted[#unwanted + 1] = entity end
        entity = gEntList.NextEnt(entity)
    end
    for _, npc in ipairs(unwanted) do UTIL.Remove(npc) end
end

local function removeRoundNPCs()
    if session.valid(round.infected) then UTIL.Remove(round.infected) end
    round.infected = nil
end

local function setHUDFlag(player, flag, hidden)
    local mask = player:GetPlayerLocalData().m_iHideHUD
    local hasFlag = math.floor(mask / flag) % 2 == 1
    if hasFlag ~= hidden then
        player:SetPlayerLocalData("m_iHideHUD", mask + (hidden and flag or -flag))
    end
end

local function observer(player)
    player:RemoveAllItems(true)
    if not player:IsObserver() then player:StartObserverMode(roaming) end
end

local function waitOutsideRound(player)
    player:RemoveAllItems(true)
    -- A fixed observer cannot roam or interact with the arena during the lobby.
    player:StartObserverMode(fixedObserver)
    setHUDFlag(player, hideAllHUD, true)
end

local function nextSoloRole()
    -- Level reloads reset the round number and Lua state. Keep solo rotation in the game directory.
    local path = engine.GetGameDir() .. "/cfg/breach_next_solo_role.txt"
    if not soloRoleIndex then
        soloRoleIndex = 1
        local saved = io.open(path, "r")
        if saved then
            local nextRole = saved:read("*l")
            saved:close()
            for index, role in ipairs(humanRoles) do
                if role == nextRole then
                    soloRoleIndex = index
                    break
                end
            end
        end
    end

    local role = humanRoles[soloRoleIndex]
    soloRoleIndex = soloRoleIndex % #humanRoles + 1
    local updated = io.open(path, "w")
    if updated then
        updated:write(humanRoles[soloRoleIndex], "\n")
        updated:close()
    end
    return role
end

local function beginRound(players)
    removeRoundNPCs()
    removeNPCs()
    round.members = {}
    round.number = round.number + 1
    local shuffled = session.shuffled(players)
    local multiplayer = #shuffled > 1
    if multiplayer and not round.humanRoleOffset then
        round.humanRoleOffset = random.RandomInt(0, #humanRoles - 1)
    end
    changePhase("live", layout.duration)
    for index, player in ipairs(shuffled) do
        local role
        if not multiplayer then
            role = nextSoloRole()
        elseif index == 1 then
            role = "doctor"
        else
            role = humanRoles[(index - 2 + round.number - 1 + round.humanRoleOffset) % #humanRoles + 1]
        end
        local id = player:GetUserID()
        round.members[id] = { role = role, state = "alive" }
        player:ForceRespawn()
    end
    if not multiplayer then
        local spawn = layout.spawn.infected
        round.infected = _R.CBaseEntity.Create(infectedClass, position(spawn), QAngle(0, spawn[4], 0))
    end
    print(string.format("[Breach] round %d started: %d players, NPC infected: %s",
        round.number, #players, tostring(session.valid(round.infected))))
end

concommand.Create("breach_start", function(player)
    if background or not layout or not round or round.phase ~= "lobby" then return end
    if UTIL.GetCommandClientIndex() ~= 0 and not canStartRound(player) then return end
    round.deadline = gpGlobals.curtime()
end, "Starts the NUS round immediately during the lobby.")

local function endRound(result)
    changePhase("result", resultTime)
    removeRoundNPCs()
    print("[Breach] round result: " .. result)
end

function GM:LevelInit(map, _, _, _, _, isBackground)
    background = isBackground
    layout = maps[map]
    round = { members = {}, phase = "waiting", deadline = 0, number = 0 }
    nextUpdate, nextMessage = 0, 0
    if background or not layout then return end
    for _, role in pairs(roles) do
        _R.CBaseEntity.PrecacheModel(role.model)
        for _, weapon in ipairs(role.weapons or {}) do UTIL.PrecacheOther(weapon) end
    end
    UTIL.PrecacheOther(infectedClass)
    print("[Breach] loaded map " .. map)
end

function GM:PlayerSpawnFinished(player)
    if background or not layout or not round then return end
    local member = round.members[player:GetUserID()]
    if round.phase ~= "live" or not member or member.state ~= "alive" then
        if round.phase == "live" then observer(player) else waitOutsideRound(player) end
        return
    end
    local role = roles[member.role]
    player:SetModel(role.model)
    player:SetMaxHealth(role.health)
    player:SetHealth(role.health)
    session.loadout(player, role.weapons, role.ammo)
    if roles[member.role].team == "infected" then player:SelectItem(role.weapons[1]) end
    -- Leaving observer mode does not reset the health HUD flag in Source.
    setHUDFlag(player, hideHealthHUD, false)
    setHUDFlag(player, hideAllHUD, false)
    local spawn = member.spawn or layout.spawn[member.role]
    member.spawn = nil
    session.teleport(player, position(spawn), spawn[4])
end

function GM:PlayerCanRespawn()
    if layout and not background then return false end
end

function GM:PlayerCanAcquireWeapon(player, weapon)
    if not round or not layout or background then return end
    local member = round.members[player:GetUserID()]
    if round.phase ~= "live" or not member or member.state ~= "alive" then return false end
    if roles[member.role].team == "infected" then
        return weapon:GetClassname() == roles[member.role].weapons[1]
    end
end

local function convertVictim(doctor, target, victim)
    local spawn = target:GetAbsOrigin()
    local yaw = target:EyeAngles().y
    local damage = CTakeDamageInfo(doctor, doctor, 10000, 128) -- DMG_CLUB
    damage:SetDamagePosition(target:WorldSpaceCenter())
    damage:SetDamageForce(Vector(0, 0, 50))
    target:TakeDamage(damage)
    if not target:IsAlive() then
        victim.state = "converting"
        victim.convertAt = gpGlobals.curtime() + Breach.conversionDelay
        victim.spawn = { spawn.x, spawn.y, spawn.z, yaw }
        nextMessage = 0
    end
end

function Breach.doctorAttack(doctor, range, aimed)
    if not round or round.phase ~= "live" or not session.valid(doctor) or not doctor:IsAlive() then return end
    local member = round.members[doctor:GetUserID()]
    if not member or member.role ~= "doctor" or member.state ~= "alive" then return end
    local origin = doctor:WorldSpaceCenter()
    local forward = aimed and doctor:GetAutoaimVector(0)
    local selected, closest
    for _, target in ipairs(session.players()) do
        local victim = round.members[target:GetUserID()]
        if victim and victim.state == "alive" and roles[victim.role].team == "human" and target:IsAlive() then
            local delta = target:WorldSpaceCenter() - origin
            local distance = delta:Length()
            local facing = not aimed or distance < 1
                or (forward.x * delta.x + forward.y * delta.y + forward.z * delta.z) / distance >= 0.35
            if distance <= range and facing and (not aimed or not closest or distance < closest)
                and doctor:FVisible(target:EyePosition(), _E.MASK.PLAYERSOLID_BRUSHONLY) then
                if aimed then
                    selected, closest = target, distance
                else
                    convertVictim(doctor, target, victim)
                end
            end
        end
    end
    if selected then convertVictim(doctor, selected, round.members[selected:GetUserID()]) end
end

function GM:PlayerCanTakeDamage(player, attacker)
    if not round or not layout or background then return end
    local target = round.members[player:GetUserID()]
    if round.phase ~= "live" or not target or target.state ~= "alive" then return false end
    if session.valid(attacker) and attacker:IsPlayer() then
        local attackerId = ToBasePlayer(attacker):GetUserID()
        if attackerId == player:GetUserID() then return end
        local other = round.members[attackerId]
        if not other or other.state ~= "alive" or roles[other.role].team == roles[target.role].team then
            return false
        end
        return true
    end
end

local function updateRound(players)
    local humans, evacCandidates, escaped = 0, 0, 0
    local infected = session.valid(round.infected) and round.infected:IsAlive()
    local present = {}
    local exit = position(layout.exit)
    local doctor
    for _, player in ipairs(players) do
        local member = round.members[player:GetUserID()]
        if member and member.role == "doctor" and member.state == "alive" and player:IsAlive() then
            doctor = player
            break
        end
    end
    if doctor then Breach.doctorAttack(doctor, Breach.touchRange, false) end
    for _, player in ipairs(players) do
        local id = player:GetUserID()
        present[id] = true
        local member = round.members[id]
        if member and member.state == "converting" then
            infected = true
            if gpGlobals.curtime() >= member.convertAt then
                member.role, member.state, member.convertAt = "infected", "alive", nil
                player:ForceRespawn()
                nextMessage = 0
            end
        end
        if member and member.state == "alive" then
            local role = roles[member.role]
            if not player:IsAlive() or player:IsObserver() then
                member.state = "dead"
            elseif role.team == "infected" then
                infected = true
            else
                local delta = player:GetAbsOrigin() - exit
                if math.abs(delta.z) < 72 and delta:Length2D() <= layout.radius then
                    member.state = "escaped"
                    observer(player)
                else
                    humans = humans + 1
                    if member.role ~= "guard" then evacCandidates = evacCandidates + 1 end
                end
            end
        end
    end
    for id, member in pairs(round.members) do
        if not present[id] and (member.state == "alive" or member.state == "converting") then member.state = "dead" end
        if member.state == "escaped" then escaped = escaped + 1 end
    end
    local converting = false
    for _, member in pairs(round.members) do converting = converting or member.state == "converting" end
    if humans == 0 and not converting then endRound(escaped > 0 and "escaped" or "infected")
    elseif evacCandidates == 0 and escaped > 0 then endRound("escaped")
    elseif not infected then endRound("contained")
    elseif gpGlobals.curtime() >= round.deadline then endRound(escaped > 0 and "escaped" or "timeout") end
end

local function sendRoundState(players)
    local waiting = round.phase == "waiting" or round.phase == "lobby"
    local count = #players
    local limit = maxPlayers:GetInt()
    local capacity = limit > 0 and math.min(limit, gpGlobals.maxClients()) or 0
    for _, player in ipairs(players) do
        local member = round.members[player:GetUserID()]
        local payload
        if waiting then
            payload = string.format("lobby %d %d %d", count, capacity, canStartRound(player) and 1 or 0)
        elseif round.phase == "live" and member and member.state == "alive" then
            payload = string.format("%d %s", round.number, member.role)
        else
            payload = "clear"
        end
        UTIL.SendLuaMessage(player, Breach.channel, payload)
    end
end

function GM:Think()
    if background or not layout or not round then return end
    local now = gpGlobals.curtime()
    if now < nextUpdate then return end
    nextUpdate = now + 0.15
    local players = session.players()
    if #players == 0 then
        if round.phase ~= "waiting" then
            removeRoundNPCs()
            round.members = {}
            changePhase("waiting", 0)
        end
        return
    end
    if round.phase == "waiting" then
        for _, player in ipairs(players) do waitOutsideRound(player) end
        changePhase("lobby", lobbyTime)
    elseif round.phase == "lobby" and now >= round.deadline then
        beginRound(players)
    elseif round.phase == "live" then
        updateRound(players)
    elseif round.phase == "result" and now >= round.deadline then
        round.members = {}
        for _, player in ipairs(players) do waitOutsideRound(player) end
        changePhase("lobby", lobbyTime)
    end
    if now >= nextMessage then
        nextMessage = now + 0.5
        sendRoundState(players)
    end
end

