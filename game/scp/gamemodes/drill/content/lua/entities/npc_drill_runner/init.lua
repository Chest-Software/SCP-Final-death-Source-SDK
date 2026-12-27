-- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
ENT.Type="ai"
ENT.Base="npc_scp_infected_classd_masked"
ENT.PrintName="Training target"
ENT.StartHealth=65
ENT.Damage=12
function ENT:Initialize()
    self:SetName("drill_target")
end
function ENT:OnTakeDamage(info)
    return info:GetDamage()
end
-- ---> Chest-Software
