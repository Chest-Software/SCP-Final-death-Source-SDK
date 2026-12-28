-- Navigation uses Source's SCP pathfinder. Only Lua chooses victims and deals damage.
local ENT = {Type="ai", Base="npc_scp_infected", PrintName="SCP-096",
    Model="models/scp/096/shy.mdl", StartHealth=2500, RunSpeed=355, Damage=500}
function ENT:Setup() return ENT.Model,false,ENT.StartHealth,80,ENT.RunSpeed,78 end
function ENT:MayFight() return false end
function ENT:HasMelee() return false end
function ENT:AcceptReport() return false end
function ENT:AcceptSound() return false end
function ENT:LookAround() return 0 end

local cries={
    panic="scp/096/panic.wav",
    run="scp/096/chase.wav",
    swipe="scp/096/strike.wav"
}
hook.add("LevelInit","SCP096Sounds",function()
    for _,path in pairs(cries) do _R.CBaseEntity.PrecacheSound(path) end
end)

-- Emit from the NPC so distance and position follow Source's sound system.
local function vocalize(e,s,now)
    local phase=s.phase
    if phase=="panic" and s.lastCryPhase~="panic" then
        e:EmitSound(cries.panic)
        s.nextHowl=now+3.4
    elseif phase=="run" and now>=(s.nextHowl or 0) then
        e:EmitSound(cries.run)
        s.nextHowl=now+3.1
    elseif phase=="swipe" and s.lastCryPhase~="swipe" then
        e:EmitSound(cries.swipe)
        s.nextHowl=math.max(s.nextHowl or 0,now+1.2)
    end
    s.lastCryPhase=phase
end

local MASK_SIGHT=16395 -- solid, window, grate and movable objects
local phases={panic=1,swipe=2,recover=3}
local durations={3.5,0.7,2}
local function state(e)
    if not e.shy then
        local anim=e:GetBaseAnimating()
        e.shy={phase="cry",marked={},gaze={},head=anim:LookupBone("ValveBiped.Bip01_Head1")}
    end
    return e.shy
end
local function enter(s,name,now)
    s.phase,s.since,s.hit=name,now,false
end
local function mark(s,id,now)
    s.marked[id]=true
    if s.phase=="cry" or s.phase=="recover" then enter(s,"panic",now) end
end
function ENT:OnTakeDamage(info)
    local a=info:GetAttacker()
    if a and tostring(a)~="NULL" and a:IsPlayer() and info:GetDamage()>0 then
        local p=UTIL.PlayerByIndex(a:entindex())
        if p and tostring(p)~="NULL" then mark(state(self),p:GetUserID(),gpGlobals.curtime()) end
    end
    return info:GetDamage()
end
local function forward(ang)
    local y,p=math.rad(ang.y),math.rad(ang.x)
    return Vector(math.cos(y)*math.cos(p),math.sin(y)*math.cos(p),-math.sin(p))
end
local function dot(a,b) return a.x*b.x+a.y*b.y+a.z*b.z end
local function seesFace(e,p,face,front)
    local dir=face-p:EyePosition()
    local distance=dir:NormalizeInPlace()
    if distance<1 or distance>2400 or dot(dir,front)>-0.2 then return false end
    local cone=math.min(0.30,0.05+5/distance)
    return dot(dir,forward(p:EyeAngles()))>=math.cos(cone) and p:FVisible(face,MASK_SIGHT)
end
local function scan(e,s,now)
    local front=forward(e:GetAbsAngles())
    local face=s.head>=0 and e:GetBaseAnimating():GetBonePosition(s.head) or e:GetPos()+Vector(0,0,65)
    face=face+front*3+Vector(0,0,2)
    local alive,best,nearest={},nil,math.huge
    for slot=1,gpGlobals.maxClients() do
        local p=UTIL.PlayerByIndex(slot)
        if p and tostring(p)~="NULL" and p:IsAlive() then
            local id=p:GetUserID()
            alive[id]=true
            if not s.marked[id] then
                if seesFace(e,p,face,front) then
                    s.gaze[id]=s.gaze[id] or now
                    if now-s.gaze[id]>=0.16 then mark(s,id,now) end
                else s.gaze[id]=nil end
            end
            if s.marked[id] then
                local dist=(p:GetAbsOrigin()-e:GetPos()):Length()
                if id==s.target then best,nearest=p,-1
                elseif dist<nearest then best,nearest=p,dist end
            end
        end
    end
    for id in pairs(s.marked) do if not alive[id] then s.marked[id]=nil end end
    for id in pairs(s.gaze) do if not alive[id] then s.gaze[id]=nil end end
    s.target=best and best:GetUserID()
    s.goal=best and best:GetAbsOrigin()
    return best
end
function ENT:PlanMovement(m)
    local s=state(self)
    local chase=s.phase=="run" and s.goal~=nil
    m.plan=chase and npc.Tactic.Pursue or npc.Tactic.Hold
    m.goal,m.run,m.tolerance=chase and s.goal or m.origin,chase,38
    return m
end
function ENT:Think(now)
    if not self:IsAlive() then return end
    local s=state(self)
    local p=scan(self,s,now)
    local dt=now-(s.since or now)
    if not p and s.phase~="cry" and s.phase~="recover" then
        enter(s,"recover",now)
    elseif s.phase=="recover" and dt>=2 then
        enter(s,"cry",now)
    elseif s.phase=="panic" and dt>=3.5 then
        enter(s,"run",now)
    elseif p and (s.phase=="run" or s.phase=="swipe") then
        local delta=p:WorldSpaceCenter()-self:WorldSpaceCenter()
        local distance=delta:NormalizeInPlace()
        if s.phase=="run" and distance<=78 and self:FVisible(p:WorldSpaceCenter(),MASK_SIGHT) then
            self:SetAbsAngles(QAngle(0,math.deg(math.atan2(delta.y,delta.x)),0))
            enter(s,"swipe",now)
            s.victim=s.target
        elseif s.phase=="swipe" then
            if not s.hit and dt>=0.29 then
                s.hit=true
                if dt<0.7 and s.target==s.victim and distance<=84 and
                    dot(delta,forward(self:GetAbsAngles()))>0.45 and self:FVisible(p:WorldSpaceCenter(),MASK_SIGHT) then
                    local damage=CTakeDamageInfo(self,self,ENT.Damage,4)
                    damage:SetDamagePosition(p:WorldSpaceCenter())
                    damage:SetDamageForce(delta*2800)
                    p:TakeDamage(damage)
                end
            end
            if dt>=0.7 then enter(s,"run",now) end
        end
    end
    vocalize(self,s,now)
    local anim=self:GetBaseAnimating()
    local pose=anim:LookupPoseParameter("shy_phase")
    if pose>=0 then
        local phase=phases[s.phase] or 0
        anim:SetPoseParameter(pose,phase)
        if phase>0 then
            local duration=durations[phase]
            anim:SetCycle(math.min(0.96,(now-s.since)/duration))
        end
    end
end
npc.Register(ENT,"npc_scp096")
