-- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
-- Shared by menu and client VMs. All document state lives in vgui::DocumentPanel.
if not _CLIENT or not ui or not ui.Replace or ui.LoadHTML then return end
function ui.Dp(n) return math.floor(n*ui.Scale()+0.5) end
function ui.RoundedBox(radius,x,y,w,h,c)
    ui._Rounded(radius,x,y,w,h,c[1],c[2],c[3],c[4] or 255)
end
local element={}
local function change(node,op,key,value)
    local panel=node.document
    if panel._closed then return false end
    return ui._SetDOM(panel,node.selector,op,key,tostring(value))
end
function element:GetMetric(property)
    return tonumber(ui._GetDOM(self.document,self.selector,"metrics",property))
end
function element:SetScrollTop(pixels) return change(self,"scroll","",pixels) end
function element:SetText(text) return change(self,"text","",text) end
function element:GetText() return ui._GetDOM(self.document,self.selector,"text") end
function element:SetStyle(key,value) return change(self,"style",key,value or "") end
function element:GetStyle(key) return ui._GetDOM(self.document,self.selector,"style",key) end
function element:SetAttribute(key,value) return change(self,"attr",key,value or "") end
function element:GetAttribute(key) return ui._GetDOM(self.document,self.selector,"attr",key) end
function element:SetValue(value) return self:SetAttribute("value",value) end
function element:GetValue() return self:GetAttribute("value") end
function element:ToggleClass(name,on)
    if on==nil then
        on=not (" "..self:GetAttribute("class").." "):find(" "..name.." ",1,true)
    end
    return change(self,"class",name,on and 1 or 0)
end
function element:AddClass(name) return self:ToggleClass(name,true) end
function element:RemoveClass(name) return self:ToggleClass(name,false) end
function element:Focus() return change(self,"focus","","") end
function element:Click() return change(self,"click","","") end
function element:AppendChild(tag,id)
    if change(self,"append",tag,id) then return self.document:GetElementById(id) end
end
function element:Remove()
    if not change(self,"remove","","") then return false end
    local doc=self.document
    for key,node in pairs(doc.elements) do
        if not ui._GetDOM(doc,key,"id") then
            doc.elements[key]=nil
            for event in pairs(doc.listeners) do
                if event:match("#(.+)$")==node.id then doc.listeners[event]=nil end
            end
            node.selector=""
        end
    end
    return true
end
function element:On(event,fn)
    assert(self.id~="","Event handlers require an id")
    local listeners=self.document.listeners
    local key=event.."#"..self.id
    listeners[key]=listeners[key] or {}
    table.insert(listeners[key],fn)
    return self
end
element.AddEventListener=element.On
local mt={__index=element}
local doc={}
function doc:Init() self.listeners={} self.elements={} end
function doc:QuerySelector(selector)
    local id=ui._GetDOM(self,selector,"id")
    if not id then return end
    local query=id~="" and "#"..id or selector
    local obj=self.elements[query]
    if not obj then
        obj=setmetatable({id=id,document=self,selector=query},mt)
        self.elements[query]=obj
    end
    return obj
end
function doc:GetElementById(id) return self:QuerySelector("#"..id) end
function doc:CreateElement(tag,id,parent)
    local node=type(parent)=="table" and parent or self:QuerySelector(parent or "body")
    if node then return node:AppendChild(tag,id) end
end
function doc:On(selector,event,fn)
    return assert(self:QuerySelector(selector),"Missing element "..selector):On(event,fn)
end
function doc:SetData(data)
    for k,v in pairs(data) do
        local node=self:GetElementById(k)
        if node then node:SetText(v) end
    end
end
-- XML handlers are data. Never evaluate script text or forward it to the console.
local attributes={click="onactivate",mouseenter="onmouseover",mouseleave="onmouseout"}
local menuActions={
    ["MainMenu.OnPlayButtonPressed"]="session",
    ["MainMenu.OnQuitButtonPressed"]="quit",
    ["MainMenu.OnSettingsButtonPressed"]="options",
    ["MainMenu.OnModesButtonPressed"]="modes"
}
local function panoramaEvent(panel,node,kind)
    local source=node:GetAttribute(attributes[kind])
    if not source or source=="" then return end
    if panel.OnPanoramaEvent and panel:OnPanoramaEvent(node,kind,source) then return end
    if kind~="click" then return end
    local first=source:match("^%s*([^;]+)") or ""
    local name=first:match("^([%w_.]+)%s*%(%s*%)%s*$")
    local action=menuActions[name]
    if first:match("^MainMenu%.NavigateToTab%s*%(%s*['\"]JsSettings['\"]%s*,") then action="options" end
    if first:match("^%$%.DispatchEvent%s*%(%s*['\"]CSGOMainMenuResumeGame['\"]%s*%)%s*$") then action="resume" end
    if action then ui.Open(action) end
end
function doc:OnThink()
    if self.autoSize then
        local w,h=ScrW(),ScrH()
        if self._parent then w,h=self._parent:GetSize() end
        if w~=self:GetWide() or h~=self:GetTall() then self:SetSize(w,h) end
    end
    -- Limit recursion when a handler generates another event or closes a window.
    for i=1,64 do
        local kind,id,value=ui._PollDOM(self)
        if not kind then break end
        if kind=="panoramalayout" then
            for _,node in pairs(self.elements) do node.selector="" end
            self.elements={}
            self.listeners={}
            if self.OnPanoramaLayout then
                local ok,err=pcall(self.OnPanoramaLayout,self)
                if not ok then print("[SourceUI] Panorama layout",err) end
                if self._closed then return end
            end
        end
        local list=self.listeners[kind.."#"..id]
        if self.panorama and kind=="click" and self.OnPanoramaAction and value and value~="" then
            local ok,err=pcall(self.OnPanoramaAction,self,value,self:GetElementById(id))
            if not ok then print("[SourceUI] Panorama action #"..id,err) end
            if self._closed then return end
        end
        if self.panorama and attributes[kind] and id~="" then
            local node=self:GetElementById(id)
            if node then
                local ok,err=pcall(panoramaEvent,self,node,kind)
                if not ok then print("[SourceUI] Panorama #"..id,err) end
                if self._closed then return end
            end
        end
        if list then
            local target=self:GetElementById(id)
            for j=1,#list do
                local ok,err=pcall(list[j],target,{type=kind,target=target,value=value})
                if not ok then print("[SourceUI] "..kind.." #"..id,err) end
                if self._closed then return end
            end
        end
    end
    vgui.GetControlTable("Panel").OnThink(self)
end
vgui.Register("DDocument",doc)
function ui.LoadHTML(path,parent)
    local panel=vgui.Create("DDocument",parent)
    if not ui._LoadHTML(panel,path) then
        panel:Remove()
        return nil,"Cannot load UI document "..path
    end
    panel.autoSize=true
    panel.panorama=path:sub(-4)==".xml"
    if parent then panel:SetSize(parent:GetSize()) else panel:SetSize(ScrW(),ScrH()) end
    return panel
end
function ui.LoadPanorama(path,parent)
    if path:sub(-4)~=".xml" then return nil,"Expected Panorama XML" end
    return ui.LoadHTML(path,parent)
end
function ui.ReplacePanorama(id,path,init)
    assert(path:sub(-4)==".xml","Expected Panorama XML")
    return ui.ReplaceHTML(id,path,init)
end
function ui.ReplaceHTML(id,path,init)
    ui.Replace(id,function()
        local panel,err=ui.LoadHTML(path)
        if not panel then error(err) end
        if init then
            local ok,why=pcall(init,panel)
            if not ok then panel:Remove() error(why) end
        end
        return panel
    end,true)
end
-- ---> Chest-Software
