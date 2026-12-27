-- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
-- Shared spelling for gamemodes, SWEPs and scripted NPCs.
hook.Add, hook.Call, hook.GetTable = hook.add, hook.call, hook.gethooks
function hook.Remove(event,key)
    if hook.gethooks(event) then hook.remove(event,key) end
end
function hook.Run(event, ...) return hook.call(event, _GAMEMODE, ...) end
function DeriveGamemode(name)
    assert(GM and type(name)=="string" and name:match("^[%w_-]+$"),"Expected a base mode folder")
    GM.__base=name
end
local meta = _R.CBaseEntity
meta.GetPos, meta.SetPos = meta.GetAbsOrigin, meta.SetAbsOrigin
meta.GetClass, meta.Health = meta.GetClassname, meta.GetHealth
if CLIENT then
    LocalPlayer=_R.CBasePlayer.GetLocalPlayer
    return
end

local definitions, native = {}, {}
npc = {}
for _, id in ipairs(_NPCNativeClasses()) do
    definitions[id] = {ClassName=id, Base=id, Type="ai", PrintName=id}
    native[id] = true
end
function npc.Get(id) return definitions[id] end
function npc.GetList() return definitions end
function npc.Register(def, id)
    assert(type(def)=="table" and type(id)=="string", "npc.Register(ENT, classname)")
    local base = def.Base or (native[id] and id) or "npc_citizen"
    if base=="base_ai" then base=def.NativeBase or "npc_citizen" end
    local parent = assert(definitions[base], "Unknown NPC base " .. tostring(base))
    def.Base,def.ClassName,def.Type=base,id,"ai"
    if base~=id then
        local cursor=parent
        while cursor do
            assert(cursor.ClassName~=id,"cycle in NPC inheritance")
            cursor=cursor.BaseClass
        end
        def.BaseClass=parent
        setmetatable(def,{__index=parent})
    end
    _NPCFactory(id,base)
    definitions[id]=def
end
scripted_ents = scripted_ents or {}
local registerOther=scripted_ents.Register
function scripted_ents.Register(def,id,...)
    if def.Type=="ai" or def.Type=="npc" then return npc.Register(def,id) end
    if registerOther then return registerOther(def,id,...) end
    return entity.register(def,id,...)
end
-- Also accept gamemodes/<id>/content/lua/entities/npc_*/init.lua.
local registerEntity=entity.register
function entity.register(def,id,...)
    if def.Type=="ai" or def.Type=="npc" then
        def.__factory=nil
        return npc.Register(def,id)
    end
    return registerEntity(def,id,...)
end
function scripted_ents.Get(id) return definitions[id] or entity.get(id) end
ents=ents or {}
ents.Create=CreateEntityByName
function npc.Create(id,pos,angles)
    assert(definitions[id],"Unknown NPC " .. tostring(id))
    local ent=ents.Create(id)
    if not ent or ent==NULL then return nil end
    if pos then ent:SetPos(pos) end
    if angles then ent:SetAbsAngles(angles) end
    if not _SpawnNPC(ent) then return nil end
    ent:Activate()
    return ent
end
-- Per-entity state lives in the existing CBaseEntity reference table.
function _DispatchNPC(id,event,self,...)
    local def=definitions[id]
    if not def then return end
    if event=="Initialize" then
        if native[id] and not def.Initialize and not def.StartHealth and not def.Model and not def.Think and not def.SelectSchedule then return end
        self.ClassName=id
        local fields=self:GetTable()
        if fields then setmetatable(fields,{__index=def}) end
        if def.StartHealth then
            self:SetMaxHealth(def.StartHealth)
            self:SetHealth(def.StartHealth)
        end
        if def.Model and not def.Setup then
            meta.PrecacheModel(def.Model)
            self:SetModel(def.Model)
        end
    end
    local fn=def[event]
    if fn then return fn(self,...) end
end
-- ---> Chest-Software
