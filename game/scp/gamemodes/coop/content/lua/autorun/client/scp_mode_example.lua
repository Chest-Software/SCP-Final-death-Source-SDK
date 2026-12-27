-- Demonstrates a mode-local interface; hidden until scp_mode_example_hud is used.
local panel
-- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
hook.Add("CreateDefaultPanels", "SCPModeExample.Panel", function()
    panel = vgui.Create("SCPModeExamplePanel",nil,"SCPModeExample")
-- ---> Chest-Software
end)
concommand.Create("scp_mode_example_hud", function()
    if panel then panel:SetVisible(not panel:IsVisible()) end
end, "Toggle the mode-local example HUD")
