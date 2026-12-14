local melee = {}

function melee.define(definition, model, skin)
    definition.viewmodel = model
    definition.playermodel = ""
    definition.anim_prefix = "melee"
    definition.bucket = 0
    definition.bucket_position = 1
    definition.weight = 1
    definition.primary_ammo = "None"
    definition.clip_size = -1
    definition.default_clip = -1
    definition.MeleeWeapon = 1

    function definition:Deploy()
        if not _CLIENT then
            if not self:DeployModel() then return false end
            local view = self:GetOwner():GetViewModel()
            if view and tostring(view) ~= "NULL" then view.m_nSkin = skin or 0 end
            self.meleeIdleAt = nil
            self:PlaySequence("fists_idle_01", nil, 1, true)
            return true
        end
    end

    function definition:Holster()
        if not _CLIENT then
            local owner = self:GetOwner()
            if owner and tostring(owner) ~= "NULL" then
                local view = owner:GetViewModel()
                if view and tostring(view) ~= "NULL" then view.m_nSkin = 0 end
            end
        end
        return true
    end

    function definition:ItemPostFrame()
        if not _CLIENT and self.meleeIdleAt and gpGlobals.curtime() >= self.meleeIdleAt then
            self.meleeIdleAt = nil
            self:PlaySequence("fists_idle_01", nil, 1, true)
        end
    end

    function definition:Reload() return false end
end

function melee.animate(weapon, sequence)
    weapon.meleeIdleAt = gpGlobals.curtime() + weapon:PlaySequence(sequence)
    weapon:PlayPlayerAnimation("fire")
end

return melee
