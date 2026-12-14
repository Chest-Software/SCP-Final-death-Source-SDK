local melee = require("scp_melee")

SWEP.printname = "SCP-049-2 fists"
melee.define(SWEP, "models/weapons/c_arms_citizen.mdl", 1)

function SWEP:PrimaryAttack()
    if _CLIENT then return end
    self.m_flNextPrimaryAttack = gpGlobals.curtime() + 0.7
    melee.animate(self, "fists_right")
    self:MeleeAttack(30, 68)
end

function SWEP:SecondaryAttack()
    self.m_flNextSecondaryAttack = gpGlobals.curtime() + 0.5
end
