-- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
-- The engine owns the hull, movement, hit traces and animation tasks.
local infected={Type="ai",Base="npc_scp_infected",PrintName="Infected",StartHealth=100}
function infected:Setup()
    local def=npc.Get(self:GetClass())
    local path=def.Model
    if def.Faces and not path then
        local face=def.Faces[math.random(#def.Faces)]
        path="models/scp/infected/"..def.Uniform.."_"..face..(def.Masked and "_masked" or "")..".mdl"
    end
    return path,def.Commander,def.StartHealth,def.WalkSpeed,def.RunSpeed,def.MeleeRange
end
local FOLLOW_TARGET,PURSUE,SEARCH,HOLD,RETREAT,PATROL,HOME=1,2,3,4,5,6,7
npc.Tactic={Follow=FOLLOW_TARGET,Pursue=PURSUE,Search=SEARCH,Hold=HOLD,Retreat=RETREAT,Patrol=PATROL,Home=HOME}
function infected:ChooseTactic(known,age,chase,following)
    if following then return FOLLOW_TARGET end
    if not known then return HOME end
    return age<=chase and PURSUE or SEARCH
end
function infected:MeleeDamage(default)
    return npc.Get(self:GetClass()).Damage or default
end
npc.Register(infected,"npc_scp_infected")
local staff={"01","02","04","07","08","09"}
local classD={"art","erdim","eric","joe","mike","sandro","ted","vance"}
for _,masked in ipairs({false,true}) do
    local suffix=masked and "_masked" or ""
    npc.Register({Base="npc_scp_infected",PrintName="Infected Class D",Masked=masked,
        Faces=classD,Uniform="class_d"},"npc_scp_infected_classd"..suffix)
    npc.Register({Base="npc_scp_infected",PrintName="Infected Staff",Masked=masked,
        Faces=staff,Uniform="staff"},"npc_scp_infected_staff"..suffix)
end

local ENT={Type="ai",Base="npc_scp_infected",PrintName="SCP-049",Commander=true,
    Model="models/scp/049/doctor.mdl",StartHealth=600}
function ENT:ChooseTactic(known,age,chase,following,followers)
    if not known then return PATROL end
    return followers>0 and HOLD or RETREAT
end
function ENT:GuardCount(count)
    if count<=1 then return 0 end
    return count>=5 and 2 or 1
end
local GUARD,ASSAULT,RETURN,FOLLOW,DEFEND=1,2,3,4,5
function ENT:CommandFollower(forced,recall,known,guard,defending,threat,range,distance,old)
    if forced then
        if recall and known and threat<range+240 and defending and
            (distance<220 or old==DEFEND) then return DEFEND end
        return RETURN
    end
    if not known then return FOLLOW end
    if guard then return defending and DEFEND or GUARD end
    return ASSAULT
end
npc.Order={Free=0,Guard=GUARD,Assault=ASSAULT,Return=RETURN,Follow=FOLLOW,Defend=DEFEND}
-- Keep a local sighting over a radio report or an imprecise noise.
function infected:AcceptReport(seeing,other,age)
    return not (seeing and age<0.75 or other and age<2)
end
function infected:AcceptSound(age) return age>0.75 end
function infected:HasMelee() return not npc.Get(self:GetClass()).Commander end
function infected:MayFight(assigned,order)
    if npc.Get(self:GetClass()).Commander then return false end
    return not assigned or order==ASSAULT or order==DEFEND
end
function infected:AttackPause(default) return npc.Get(self:GetClass()).Recovery or default end
function infected:HitCycle() return npc.Get(self:GetClass()).HitFraction or 0.42 end
function infected:LookAround(age,distance)
    if age<=0.45 then return 0 end
    local width=distance<192 and 140 or 75
    local step=math.floor((age-0.45)/3)%3
    return step==0 and width or step==1 and -width or 0
end
function ENT:RecruitRadius() return 1500 end
function ENT:RecallTime() return 8 end
function ENT:PlanSquad(team)
    local def=npc.Get(self:GetClass())
    local guards=math.max(0,math.min(#team,math.floor(def.GuardCount(self,#team))))
    local used={}
    -- A survivor keeps its formation slot even if Source reorders the AI list.
    for _,member in ipairs(team) do
        if member.slot<0 or used[member.slot] then member.slot=-1
        else used[member.slot]=true end
        if member.guard and guards>0 then guards=guards-1 else member.guard=false end
    end
    local free=0
    for _,member in ipairs(team) do
        if member.slot<0 then
            while used[free] do free=free+1 end
            member.slot=free
            used[free]=true
        end
    end
    for i=1,guards do
        local best
        for _,member in ipairs(team) do
            if not member.guard and (not best or member.distance3D<best.distance3D) then best=member end
        end
        best.guard=true
    end
    if not team.known or team.threat<1800 then team.outOfRange=false
    elseif team.threat>2400 then team.outOfRange=true end
    for _,m in ipairs(team) do
        if m.distance>2400 then m.returning=true elseif m.distance<600 then m.returning=false end
        local far=team.outOfRange or m.returning
        if not team.known or not (m.guard or m.recall) then m.defending=false
        elseif team.threat<team.range then m.defending=true m.remaining=3
        elseif m.remaining<=0 and team.threat>team.range+240 then m.defending=false end
        m.order=def.CommandFollower(self,far or m.recall,m.recall and not far,
            team.known,m.guard,m.defending,team.threat,team.range,m.distance,m.order)
    end
    return team
end

local function offset(pos,angle,distance)
    local rad=math.rad(angle)
    return pos+Vector(math.cos(rad)*distance,math.sin(rad)*distance,0)
end
local function arrived(pos,goal,radius)
    return (goal-pos):Length2D()<=radius and math.abs(goal.z-pos.z)<=24
end
function infected:FormationGoal(s)
    return offset(s.leader,s.slot%6*60+90,96+math.floor(s.slot/6)*64)
end
function infected:Patrol(s)
    if s.previous~=PATROL then
        s.home=s.origin
        s.patrol=nil
        s.patrolDelay=3
    end
    if s.patrol and (arrived(s.origin,s.patrol,48) or s.patrolDelay<=0) then
        s.patrol=nil
        s.patrolDelay=3
        s.reset=true
    end
    if not s.patrol and s.patrolDelay<=0 then
        s.patrolDelay=5
        for i=1,4 do
            s.patrolIndex=(s.patrolIndex+1)%4
            local point=s.probe(self,offset(s.home,s.patrolIndex*90,128),1)
            if point and (point-s.origin):Length2D()>=64 then
                s.patrol=point
                s.patrolDelay=8
                break
            end
        end
    end
    return s.patrol or s.origin
end
local samples={{320,0},{224,256},{224,-256},{64,320},{64,-320},{0,256},{0,-256}}
function infected:CoverGoal(s)
    local away=s.origin-s.contact
    away.z=0
    if away:NormalizeInPlace()<0.01 then away=Vector(1,0,0) end
    local side=Vector(-away.y,away.x,0)
    local best,score=s.origin,-math.huge
    for _,sample in ipairs(samples) do
        local point,hidden=s.probe(self,s.origin+away*sample[1]+side*sample[2],2)
        if point then
            local value=(point-s.contact):Length2D()+(hidden and 800 or 0)
            if value>score then best,score=point,value end
        end
    end
    return best
end
function infected:SearchGoal(s)
    local step=math.min(2,math.max(0,math.floor((s.age-s.chase)/2)))
    if step~=s.searchStep then
        s.searchStep=step
        s.search=s.probe(self,offset(s.contact,s.index%4*90+step*120,128),0) or s.contact
    end
    return s.search or s.contact
end
-- The snapshot only contains last known contact, never a hidden target's live position.
function infected:PlanMovement(s)
    local def=npc.Get(self:GetClass())
    local plan=def.ChooseTactic(self,s.known,s.age,s.chase,s.following,s.followers)
    if plan==FOLLOW_TARGET and not s.leader then plan=HOME end
    if (plan==PURSUE or plan==SEARCH or plan==RETREAT) and not s.contact then plan=HOME end
    s.plan,s.goal=plan,s.origin
    if plan==RETREAT then
        local danger=(s.contact-s.origin):Length2D()<520
        if s.coverDelay<=0 and (not s.cover or (danger and arrived(s.origin,s.cover,56))) then
            s.cover=def.CoverGoal(self,s)
            s.coverDelay=3
        end
        s.goal,s.run=s.cover or s.origin,true
    elseif plan==PATROL then
        s.cover=nil
        s.goal=def.Patrol(self,s)
    elseif plan==FOLLOW_TARGET then
        s.goal=def.FormationGoal(self,s)
        local distance=(s.goal-s.origin):Length2D()
        if distance>360 then s.catchup=true elseif distance<200 then s.catchup=false end
        s.run=s.catchup
    elseif plan==PURSUE then s.goal,s.run,s.tolerance=s.contact,true,56
    elseif plan==SEARCH then s.goal=def.SearchGoal(self,s)
    elseif plan==HOME then s.goal=s.home end
    s.hasCover=s.cover~=nil
    s.hasPatrol=s.patrol~=nil
    return s
end
scripted_ents.Register(ENT,"npc_scp049")
-- ---> Chest-Software
