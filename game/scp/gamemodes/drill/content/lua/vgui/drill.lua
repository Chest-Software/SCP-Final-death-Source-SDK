-- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
local ru={ready="ПОДГОТОВКА",fight="ВОЛНА",complete="ПОЛИГОН ЗАЧИЩЕН",failed="ВРЕМЯ ВЫШЛО"}
local en={ready="GET READY",fight="WAVE",complete="DRILL COMPLETE",failed="DRILL FAILED"}
ui.ReplaceHTML("hud.CHudSCPStatus","gamemodes/drill/content/ui/hud.html",function(doc)
    local russian=ui.IsRussian()
    local labels=russian and ru or en
    local bar=assert(doc:QuerySelector("#health"))
    local timer=assert(doc:QuerySelector("#timer"))
    local ammo=assert(doc:QuerySelector("#ammo"))
    local last,clip
    function doc:Think()
        local s=Drill
        if s and s~=last then
            last=s
            local title=labels[s.state] or s.state
            if s.state=="fight" then title=title.."   "..s.wave.." / 3" end
            self:SetData({
                wave=title, count=(russian and "ЦЕЛЕЙ   " or "TARGETS   ")..s.alive,
                timer=string.format("%02d:%02d",math.floor(s.time/60),s.time%60),hp=s.hp
            })
            bar:SetStyle("width",math.max(0,math.min(100,s.hp)).."%")
            bar:ToggleClass("low",s.hp<=25)
            timer:ToggleClass("low",s.time<=10 and s.state=="fight")
        end
        local player=_R.CBasePlayer.GetLocalPlayer()
        local gun=player and tostring(player)~="NULL" and player:GetActiveWeapon()
        local value=gun and tostring(gun)~="NULL" and gun:Clip1() or -1
        if value~=clip then
            ammo:SetStyle("display",value>=0 and "flex" or "none")
            self:GetElementById("clip"):SetText(value)
            clip=value
        end
    end
    print("[Drill] HTML HUD ready",ui.Scale())
end)
-- ---> Chest-Software
