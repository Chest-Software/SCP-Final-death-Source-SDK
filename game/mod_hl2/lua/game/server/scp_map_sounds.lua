local doorOpen = "scp/sfx/door/dooropen1.wav"
local doorClose = "scp/sfx/door/doorclose1.wav"
local hingedOpen = "scp/sfx/door/woodendooropen.wav"
local hingedClose = "scp/sfx/door/woodendoorclose.wav"
local buttonPress = "scp/sfx/interact/button.wav"

hook.add("LevelInit", "SCPMapInteractionSounds", function(_, _, _, _, _, background)
    if background then return end

    for _, sound in ipairs({ doorOpen, doorClose, hingedOpen, hingedClose, buttonPress }) do
        _R.CBaseEntity.PrecacheSound(sound)
    end

    local entity = gEntList.FirstEnt()
    while entity and tostring(entity) ~= "NULL" do
        local class = entity:GetClassname()
        if class == "func_door" or class == "func_door_rotating" then
            entity:KeyValue("noise1", doorOpen)
            entity:KeyValue("noise2", "")
            entity:KeyValue("startclosesound", doorClose)
            entity:KeyValue("closesound", "")
            entity:KeyValue("loopmovesound", 0)
        elseif class == "prop_door_rotating" then
            entity:KeyValue("soundmoveoverride", "DoorSound.Null")
            entity:KeyValue("soundopenoverride", hingedOpen)
            entity:KeyValue("soundcloseoverride", hingedClose)
        elseif class == "func_button" or class == "func_rot_button" then
            entity:KeyValue("presssound", buttonPress)
        elseif class == "func_movelinear" then
            local name = (entity:GetEntityName() or ""):lower()
            if name:find("door", 1, true) or name:find("gate", 1, true) then
                entity:KeyValue("StartSound", doorOpen)
                entity:KeyValue("StopSound", "")
            end
        end
        entity = gEntList.NextEnt(entity)
    end
end)
