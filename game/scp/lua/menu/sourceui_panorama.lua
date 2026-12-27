-- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
local enableP2CE = false
if not enableP2CE then return end

-- Route page requests emitted by the original P2:CE JavaScript to SCP dialogs.
local routes={
    ["page:main-menu/play/singleplayer/content-selector-sp"]="session",
    ["confirm:quit"]="quit", ["confirm:return"]="return",
    resume="resume",save="save",load="load"
}
local tabs={["settings:InputSettings"]=1,["settings:AudioSettings"]=3,["settings:VideoSettings"]=4}
local function bindPage(doc)
    local logo=doc:GetElementById("GameFullLogo")
    if logo then
        logo:SetAttribute("src","")
        logo:SetText("SCP: Final Death")
        logo:SetStyle("font-size","38dp")
        logo:SetStyle("font-weight","700")
    end
    if doc:GetElementById("AddonContainer") then
        doc.modes=ui.GetModes()
        for i,mode in ipairs(doc.modes) do
            local suffix=tostring(i-1)
            local entry=doc:GetElementById("Mode"..suffix)
            if entry then
                doc:GetElementById("AddonTitle"..suffix):SetText(mode.name)
                doc:GetElementById("AddonDesc"..suffix):SetText(mode.description or "")
                doc:GetElementById("AddonSource"..suffix):SetText(mode.id==ui.GetMode() and "Active" or "Local")
                if doc._root=="pause" then entry:SetAttribute("enabled","false") end
            end
        end
    end
end
local function initialize(doc)
    assert(doc:QuerySelector("#MenuNav Button"),"Panorama created no navigation buttons")
    doc.OnPanoramaLayout=bindPage
    bindPage(doc)
    function doc:OnKeyCodePressed(code)
        if ui.Key(code)=="back" then
            local back=self:QuerySelector("#PageActions Button") or self:GetElementById("Button2")
            if back then back:Click()
            elseif self._root=="pause" then ui.Open("resume") end
            return false
        end
    end
    function doc:OnPanoramaAction(request)
        local tab=tabs[request]
        if tab then
            engine.ClientCmd_Unrestricted("gamepadui_last_options_tab "..tab.."\n")
            ui.Open("options")
            return
        end
        local idx=tonumber(request:match("^mode:(%d+)$"))
        if idx and self._root=="main" and self.modes and self.modes[idx+1] then
            if ui.SelectMode(self.modes[idx+1].id) and not self._closed then bindPage(self) end
            return
        end
        local dialog=routes[request]
        if dialog then ui.Open(dialog) end
    end
end
ui.ReplacePanorama("main","panorama/layout/pages/main-menu/main-menu.xml",initialize)
ui.ReplacePanorama("pause","panorama/layout/pages/main-menu/pause-menu.xml",initialize)
-- ---> Chest-Software
