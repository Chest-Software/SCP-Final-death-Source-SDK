-- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
-- Server smoke test on infected_ai_review_nodes. Run in an isolated game.
local player=UTIL.GetLocalPlayer()
player:ForceRespawn()
player:RemoveFlag(32768)
player:SetHealth(5000)
player:SetPos(Vector(0,-600,4))
local ENT={Type="ai",Base="npc_scp_infected_staff",PrintName="Test runner",
    StartHealth=215,Model="models/scp/infected/class_d_art.mdl",WalkSpeed=110,
    RunSpeed=248,MeleeRange=88,HitFraction=0.39,Recovery=0.45,Damage=17}
local moved,hit,allowed=0,0,false
function ENT:Initialize()
    assert(self:Health()==215)
    assert(self:GetModelName()==self.Model)
    print("[SCPQA] init",self:GetClass(),self:Health(),self:GetModelName())
end
function ENT:MayFight() return allowed end
function ENT:PlanMovement(s)
    local result=ENT.BaseClass.PlanMovement(self,s)
    moved=moved+1
    return result
end
function ENT:MeleeDamage(default)
    hit=hit+1
    return ENT.BaseClass.MeleeDamage(self,default)
end
scripted_ents.Register(ENT,"npc_qa_runner")
local runner=assert(npc.Create("npc_qa_runner",Vector(-500,-600,4),QAngle(0,0,0)))
local t0=gpGlobals.curtime()
local step=0
hook.Add("Think","SCPQARunner",function()
    local t=gpGlobals.curtime()-t0
    if t<10 then player:SetPos(Vector(0,-600,4)) end
    if step==0 and t>1.5 then
        print("[SCPQA] runner",runner:GetPos(),moved)
        runner:AcceptInput("ReportState",player,player,0)
        step=1
    elseif step==1 and t>4 then
        assert(moved>0 and hit==0 and player:Health()==5000)
        print("[SCPQA] melee disabled ok",moved)
        allowed=true
        step=2
    elseif step==2 and t>9 then
        print("[SCPQA] melee",hit,player:Health(),moved)
        hook.Remove("Think","SCPQARunner")
        assert(hit>0 and player:Health()<5000)
        UTIL.Remove(runner)
        print("[SCPQA] passed")
    end
end)
-- ---> Chest-Software
