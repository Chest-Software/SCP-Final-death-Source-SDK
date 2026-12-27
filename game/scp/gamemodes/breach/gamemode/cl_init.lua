include("shared.lua")

local announcement, lastRound, lastRole, lobby
-- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
local overlay
-- ---> Chest-Software
local heading,body,lastHeight
-- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
local function updateFonts(height)
    if height==lastHeight then return end
-- ---> Chest-Software
    lastHeight=height
    local scale=math.max(0.65, math.min(1.55, height/1080))
    heading=heading or surface.CreateFont()
    body=body or surface.CreateFont()
    surface.SetFontGlyphSet(heading,"Arial",math.floor(58*scale),700,0,0,16)
    surface.SetFontGlyphSet(body,"Arial",math.floor(24*scale),500,0,0,16)
end
local startPanel
local duration, fadeTime = 4, 0.65

-- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
local russian=ui.IsRussian
-- ---> Chest-Software

function GM:ServerMessage(channel, payload)
    if channel ~= Breach.channel then return end
    local count, capacity, canStart = payload:match("^lobby (%d+) (%d+) (%d)$")
    if count then
        lobby = { count = count, capacity = tonumber(capacity), canStart = canStart == "1" }
        announcement = nil
        return
    end
    lobby = nil
    if payload == "clear" then
        announcement = nil
        return
    end
    local roundId, roleId = payload:match("^(%d+) (%w[%w_]*)$")
    local role = Breach.roles[roleId]
    if not role or (roundId == lastRound and roleId == lastRole) then return end
    lastRound, lastRole = roundId, roleId
    announcement = { role = role, started = gpGlobals.curtime() }
end

function GM:LevelShutdown()
    -- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    ui.Close("breach.overlay")
    overlay=nil
    -- ---> Chest-Software
    if startPanel then
        -- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        ui.Close("breach.start")
        -- ---> Chest-Software
        startPanel = nil
    end
    announcement, lastRound, lastRole, lobby = nil, nil, nil, nil
end

-- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
local function updateOverlay()
    local visible = (lobby or announcement) and not engine.IsLevelMainMenuBackground() and not enginevgui.IsGameUIVisible()
    if not visible then
        if ui.GetWindow("breach.overlay") then overlay:SetVisible(false) end
-- ---> Chest-Software
        return
    -- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    end
    overlay=ui.Show("breach.overlay",function()
        local doc=ui.LoadHTML("gamemodes/breach/content/ui/overlay.html")
        if not doc then return end
        doc:SetMouseInputEnabled(false)
        doc:SetKeyBoardInputEnabled(false)
        return doc
    end)
    if not overlay then return end
    -- ---> Chest-Software
    local ru=russian()
    -- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    local page=overlay:GetElementById("page")
    local title=overlay:GetElementById("title")
    local height=ScrH()
    if overlay.layoutHeight~=height then
        updateFonts(height)
        overlay.layoutHeight=height
    -- ---> Chest-Software
        local scale=math.max(0.65, math.min(1.55, height/1080))
        -- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        page:SetStyle("--heading-y",math.floor(height/2-43*scale).."px")
        page:SetStyle("--body-y",math.floor(height/2+26*scale).."px")
        page:SetStyle("--heading-size",math.floor(58*scale).."px")
        page:SetStyle("--body-size",math.floor(24*scale).."px")
        page:SetStyle("--heading-height",surface.GetFontTall(heading).."px")
        page:SetStyle("--body-height",surface.GetFontTall(body).."px")
    end
    page:ToggleClass("lobby",lobby~=nil)
        -- ---> Chest-Software
    if lobby then
        local count=lobby.capacity>0 and lobby.count.." / "..lobby.capacity or lobby.count
        -- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        overlay:SetData({title=ru and "Ожидание игроков" or "Waiting for players",
            description=(ru and "Игроки  " or "Players  ")..count})
        title:SetStyle("color","#f0f2f5")
        page:SetStyle("opacity","1")
    else
        local remaining=duration-(gpGlobals.curtime()-announcement.started)
        if remaining<=0 then announcement=nil overlay:SetVisible(false) return end
        -- ---> Chest-Software
        local role=announcement.role
        -- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        overlay:SetData({title=ru and role.title_ru or role.title,description=ru and role.description_ru or role.description})
        title:SetStyle("color",string.format("#%02x%02x%02x",unpack(role.color)))
        page:SetStyle("opacity",math.min(1,remaining/fadeTime))
    end
        -- ---> Chest-Software
end

local StartPanel = {}

function StartPanel:Init()
    self:SetPaintBackgroundEnabled(false)
    self:SetPaintBorderEnabled(false)
    self:MakePopup(false)
    self:SetKeyBoardInputEnabled(false)
end

-- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
function StartPanel:DoClick()
    if lobby and lobby.canStart then engine.ServerCmd("breach_start",true) end
-- ---> Chest-Software
end

function StartPanel:Paint()
    -- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    local w,h=self:GetSize()
    ui.Rect(0,0,w,h,{190,198,209,self:IsHovered() and 115 or 40})
    ui.Rect(0,0,3,h,{240,242,245})
    updateFonts(ScrH())
    local label=russian() and "Начать игру" or "Start game"
    local y=math.floor((h-surface.GetFontTall(body))/2)
    ui.Text(label,body,w/2+1,y+2,{0,0,0,255},.5)
    ui.Text(label,body,w/2,y,{240,242,245,255},.5)
    -- ---> Chest-Software
end

-- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
vgui.Register("BreachStartPanel",StartPanel,"DButton")
-- ---> Chest-Software

function GM:Think()
    -- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    updateOverlay()
    -- ---> Chest-Software
    local visible = lobby and lobby.canStart and not enginevgui.IsGameUIVisible()
    if visible then
        -- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        startPanel=ui.Show("breach.start",function()
            return vgui.Create("BreachStartPanel",VGui_GetINGamePanel(),"BreachStartRound")
        end)
        if not startPanel then return end
        -- ---> Chest-Software
        local width, height = surface.GetScreenSize()
        local scale = math.max(0.65, math.min(1.55, height / 1080))
        local buttonWidth, buttonHeight = math.floor(300 * scale), math.floor(64 * scale)
        startPanel:SetBounds(math.floor((width - buttonWidth) / 2), math.floor(height / 2 + 74 * scale),
            buttonWidth, buttonHeight)
    end
    -- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    if not visible and ui.GetWindow("breach.start") then startPanel:SetVisible(false) end
    -- ---> Chest-Software
end
