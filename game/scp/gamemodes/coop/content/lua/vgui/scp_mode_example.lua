-- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
-- A mode-local VGUI class. Created through the SourceUI registry.
-- ---> Chest-Software
local Panel = {}
function Panel:Init()
    self:SetBounds(24, 24, 240, 36)
    self:SetMouseInputEnabled(false)
    self:SetKeyBoardInputEnabled(false)
    self:SetPaintBackgroundEnabled(false)
    self:SetVisible(false)
end
-- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
function Panel:Think()
    if not self:IsVisible() then return end
    if not self.doc then
        self.doc=ui.LoadHTML("gamemodes/coop/content/ui/ticks.html",self)
        if not self.doc then return end
        self.doc:SetMouseInputEnabled(false)
        self.doc:SetKeyBoardInputEnabled(false)
        self.fill=self.doc:GetElementById("fill")
-- ---> Chest-Software
    end
    -- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    self.fill:SetStyle("width",math.floor((self:GetWide()-12)*((SCPModeExample.ticks%240)/240)).."px")
end
vgui.Register("SCPModeExamplePanel",Panel,"Panel")
    -- ---> Chest-Software
