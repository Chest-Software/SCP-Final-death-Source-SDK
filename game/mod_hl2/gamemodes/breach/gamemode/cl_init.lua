include("shared.lua")

local announcement, lastRound, lastRole, lobby
local heading, body, lastHeight
local startPanel
local duration, fadeTime = 4, 0.65

local function russian()
    local preference = cvar.FindVar("cc_lang")
    local language = preference and preference:GetString()
    return language == "russian" or language == "ru" or language == "RU"
end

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
    if startPanel then
        startPanel:DeletePanel()
        startPanel = nil
    end
    announcement, lastRound, lastRole, lobby = nil, nil, nil, nil
end

local function drawCentered(font, value, centerX, y, color, alpha)
    local width = surface.GetTextSize(font, value)
    local x = math.floor(centerX - width / 2)
    surface.DrawSetTextFont(font)
    surface.DrawSetTextPos(x + 1, y + 2)
    surface.DrawSetTextColor(0, 0, 0, alpha)
    surface.DrawPrintUTF8(value)
    surface.DrawSetTextPos(x, y)
    surface.DrawSetTextColor(color[1], color[2], color[3], alpha)
    surface.DrawPrintUTF8(value)
end

local foreground = { 240, 242, 245 }
local StartPanel = {}

function StartPanel:Init()
    self:SetPaintBackgroundEnabled(false)
    self:SetPaintBorderEnabled(false)
    self.button = vgui.Button(self, "StartRound", "", self, "start_round")
    self.button:SetPaintEnabled(false)
    self.button:SetPaintBorderEnabled(false)
    self.button:SetPaintBackgroundEnabled(false)
    self:MakePopup(false)
    self:SetKeyBoardInputEnabled(false)
end

function StartPanel:OnCommand(command)
    if command == "start_round" and lobby and lobby.canStart then
        engine.ServerCmd("breach_start", true)
        return true
    end
end

function StartPanel:Paint()
    if not body then return end
    local width, height = self:GetSize()
    surface.DrawSetTexture(-1)
    surface.DrawSetColor(190, 198, 209, self.button:IsArmed() and 115 or 40)
    surface.DrawFilledRect(0, 0, width, height)
    surface.DrawSetColor(240, 242, 245, 255)
    surface.DrawFilledRect(0, 0, 3, height)
    drawCentered(body, russian() and "Начать игру" or "Start game", width / 2,
        math.floor((height - surface.GetFontTall(body)) / 2), foreground, 255)
end

vgui.register(StartPanel, "BreachStartPanel", "Panel")

function GM:Think()
    local visible = lobby and lobby.canStart and not enginevgui.IsGameUIVisible()
    if visible then
        if not startPanel then startPanel = vgui.BreachStartPanel(VGui_GetINGamePanel(), "BreachStartRound") end
        local width, height = surface.GetScreenSize()
        local scale = math.max(0.65, math.min(1.55, height / 1080))
        local buttonWidth, buttonHeight = math.floor(300 * scale), math.floor(64 * scale)
        startPanel:SetBounds(math.floor((width - buttonWidth) / 2), math.floor(height / 2 + 74 * scale),
            buttonWidth, buttonHeight)
        startPanel.button:SetBounds(0, 0, buttonWidth, buttonHeight)
    end
    if startPanel then startPanel:SetVisible(not not visible) end
end

function GM:HudViewportPaint()
    if (not lobby and not announcement) or engine.IsLevelMainMenuBackground() or enginevgui.IsGameUIVisible() then return end
    local width, height = surface.GetScreenSize()
    local scale = math.max(0.65, math.min(1.55, height / 1080))
    if lastHeight ~= height then
        lastHeight = height
        heading = heading or surface.CreateFont()
        body = body or surface.CreateFont()
        surface.SetFontGlyphSet(heading, "Arial", math.floor(58 * scale), 700, 0, 0, 16)
        surface.SetFontGlyphSet(body, "Arial", math.floor(24 * scale), 500, 0, 0, 16)
    end

    local ru = russian()
    if lobby then
        surface.DrawSetTexture(-1)
        surface.DrawSetColor(0, 0, 0, 255)
        surface.DrawFilledRect(0, 0, width, height)
        drawCentered(heading, ru and "Ожидание игроков" or "Waiting for players", width / 2,
            math.floor(height / 2 - 43 * scale), foreground, 255)
        local count = lobby.capacity > 0 and lobby.count .. " / " .. lobby.capacity or lobby.count
        drawCentered(body, (ru and "Игроки  " or "Players  ") .. count,
            width / 2, math.floor(height / 2 + 26 * scale), foreground, 255)
        return
    end
    local elapsed = gpGlobals.curtime() - announcement.started
    if elapsed >= duration then
        announcement = nil
        return
    end
    local role = announcement.role
    local opacity = math.min(1, (duration - elapsed) / fadeTime)
    local alpha = math.floor(255 * opacity)
    drawCentered(heading, ru and role.title_ru or role.title, width / 2,
        math.floor(height / 2 - 43 * scale), role.color, alpha)
    drawCentered(body, ru and role.description_ru or role.description, width / 2,
        math.floor(height / 2 + 26 * scale), { 240, 242, 245 }, alpha)
end

