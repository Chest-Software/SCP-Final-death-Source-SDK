-- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
include("shared.lua")
Drill={state="ready",wave=0,alive=0,time=4,hp=100}
function GM:ServerMessage(channel,data)
    if channel~=self.Radio then return end
    local state,wave,n,t,hp=data:match("^(%a+) (%d+) (%d+) (%d+) (%d+)$")
    if not state then return end
    Drill={state=state,wave=tonumber(wave),alive=tonumber(n),time=tonumber(t),hp=tonumber(hp)}
end
-- ---> Chest-Software
