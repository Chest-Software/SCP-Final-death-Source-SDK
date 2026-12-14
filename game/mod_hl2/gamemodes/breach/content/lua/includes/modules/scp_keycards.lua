local keycards = {}

keycards.levels = { "1", "2", "3", "4", "5", "omni" }

function keycards.class(level)
    return "weapon_scp_keycard_" .. level
end

function keycards.hasAccess(player, accepted)
    for _, level in ipairs(accepted) do
        local weapon = player:Weapon_OwnsThisType(keycards.class(level))
        if weapon and tostring(weapon) ~= "NULL" then return true end
    end
    return false
end

function keycards.define(definition, level, slot)
    local name = "keycard_" .. level .. ".mdl"
    definition.printname = level == "omni" and "Omni keycard" or "Level " .. level .. " keycard"
    definition.viewmodel = "models/scp/keycards/v_" .. name
    definition.playermodel = "models/scp/keycards/w_" .. name
    definition.bucket = 4
    definition.bucket_position = slot
    definition.weight = 0
    definition.autoswitchto = 0
    definition.primary_ammo = "None"
    definition.clip_size = -1
    definition.default_clip = -1
    definition.access_level = level

    function definition:Deploy()
        if not _CLIENT then
            if not self:DeployModel() then return false end
            self:PlaySequence("idle", nil, 1, true)
            return true
        end
    end

    function definition:PrimaryAttack()
        self.m_flNextPrimaryAttack = gpGlobals.curtime() + 0.4
    end

    function definition:SecondaryAttack()
        self.m_flNextSecondaryAttack = gpGlobals.curtime() + 0.4
    end

    function definition:Reload() return false end
end

return keycards
