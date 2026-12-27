-- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
include("shared.lua")
local session=require("session")
local stage,deadline,wave,nextUpdate="idle",0,0,0
local targets={}
local function clear()
    for _,e in ipairs(targets) do if session.valid(e) then UTIL.Remove(e) end end
    targets={}
end
local function phase(name,duration)
    stage,deadline=name,gpGlobals.curtime()+duration
    print("[Drill]",stage,wave)
end
function GM:LevelInit(map)
    if map~="infected_test" then return end
    UTIL.PrecacheOther("weapon_drill")
    stage="ready"
end
function GM:GiveDefaultItems() end
local function reset(p)
    clear()
    local e=gEntList.FirstEnt()
    while session.valid(e) do
        local nextEnt=gEntList.NextEnt(e)
        if e:GetClassname():match("^npc_scp") then UTIL.Remove(e) end
        e=nextEnt
    end
    session.teleport(p,Vector(0,-320,8),90)
    session.loadout(p,{"weapon_drill","weapon_crowbar"},{Pistol=100})
    p:SelectItem("weapon_drill")
    p:SetHealth(100)
    wave=0
    phase("ready",4)
end
function GM:PlayerSpawnFinished(p)
    if stage~="idle" then reset(p) end
end
local function spawnWave(count)
    clear()
    for i=1,count do
        local x=(i-(count+1)/2)*96
        local ent=npc.Create("npc_drill_runner",Vector(x,275,8),QAngle(0,270,0))
        if ent then targets[#targets+1]=ent end
    end
    phase("fight",60)
end
function GM:Think()
    local now=gpGlobals.curtime()
    if stage=="idle" or now<nextUpdate then return end
    nextUpdate=now+0.2
    local p=UTIL.GetLocalPlayer()
    if not session.valid(p) then return end
    if not p:IsAlive() then
        if stage~="failed" then clear() phase("failed",5) end
        return
    end
    if deadline==0 then reset(p) end
    local alive=0
    for _,e in ipairs(targets) do
        if session.valid(e) and e:IsAlive() then alive=alive+1 end
    end
    if stage=="fight" and alive==0 then
        if wave==#self.Waves then phase("complete",9)
        else phase("ready",4) p:GiveAmmo(20,"Pistol") end
    elseif now>=deadline then
        if stage=="ready" then
            wave=wave+1
            spawnWave(self.Waves[wave])
            alive=#targets
        elseif stage=="fight" then clear() phase("failed",5)
        else reset(p) end
    end
    UTIL.SendLuaMessage(p,self.Radio,string.format("%s %d %d %d %d",stage,wave,alive,
        session.remaining(deadline,now),p:GetHealth()))
end
-- ---> Chest-Software
