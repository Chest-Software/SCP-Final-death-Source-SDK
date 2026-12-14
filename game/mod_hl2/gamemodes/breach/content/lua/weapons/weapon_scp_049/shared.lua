local melee = require("scp_melee")

SWEP.printname = "SCP-049"
melee.define(SWEP, "models/vinrax/weapons/c_arms_scp049.mdl")

function SWEP:PrimaryAttack()
    if _CLIENT or not Breach then return end
    self.m_flNextPrimaryAttack = gpGlobals.curtime() + 0.75
    melee.animate(self, "fists_right")
    Breach.doctorAttack(self:GetOwner(), Breach.attackRange, true)
end

function SWEP:SecondaryAttack()
    if _CLIENT or not Breach then return end
    local owner = self:GetOwner()
    if not owner or tostring(owner) == "NULL" or not owner:IsAlive() then return end
    self.m_flNextSecondaryAttack = gpGlobals.curtime() + Breach.dashCooldown
    self.m_flNextPrimaryAttack = gpGlobals.curtime()
    local yaw = math.rad(owner:EyeAngles().y)
    owner:ApplyAbsVelocityImpulse(Vector(math.cos(yaw) * Breach.dashSpeed,
        math.sin(yaw) * Breach.dashSpeed, 150))
    melee.animate(self, "fists_left")
    Breach.doctorAttack(owner, Breach.attackRange, true)
end
