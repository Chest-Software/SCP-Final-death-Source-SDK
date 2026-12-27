-- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
if not _CLIENT or not ui or ui.Replace then return end
-- The same module runs in the menu and level VMs. No references cross DLLs.
local classes,defaults,overrides,opened,fonts={},{},{},{},{}
local active=defaults
local documents=setmetatable({},{__mode="k"})
local floor, max, min=math.floor,math.max,math.min
local function valid(p) return type(p)=="panel" and p~=INVALID_PANEL and not p._closed end
local function area() return surface.GetScreenSize() end
function ScrW() local w=area() return w end
function ScrH() local _,h=area() return h end
function ui.Rect(x,y,w,h,c)
    surface.DrawSetTexture(-1)
    surface.DrawSetColor(c[1],c[2],c[3],c[4] or 255)
    surface.DrawFilledRect(x,y,x+w,y+h)
end
function ui.Font(height,weight)
    height=max(9,min(128,floor(height)))
    local id=height*10000+(weight or 500)
    if not fonts[id] then
        local f=surface.CreateFont()
        surface.SetFontGlyphSet(f,"Segoe UI",height,weight or 500,0,0,16)
        fonts[id]=f
    end
    return fonts[id]
end
function ui.Text(text,font,x,y,c,ax,ay)
    local w,h=surface.GetTextSize(font,text)
    surface.DrawSetTextFont(font)
    surface.DrawSetTextPos(floor(x-(ax or 0)*w),floor(y-(ay or 0)*h))
    surface.DrawSetTextColor(c[1],c[2],c[3],c[4] or 255)
    surface.DrawPrintUTF8(text)
    return w,h
end
local white,muted,accent={241,245,245},{168,183,188},{109,223,193}
local panel={}
function panel:Center()
    local w,h=area()
    if valid(self._parent) then w,h=self._parent:GetSize() end
    self:SetPos((w-self:GetWide())/2,(h-self:GetTall())/2)
end
function panel:SetText(t) self._text=tostring(t) end
function panel:GetText() return self._text or "" end
function panel:SetTitle(t) self:SetText(t) end
function panel:SetTextColor(c) self._color=c end
function panel:SetFont(f) self._font=f end
function panel:IsHovered() return self:IsCursorOver() end
function panel:IsValid() return not self._closed end
function panel:SetKeyboardInputEnabled(v) self:SetKeyBoardInputEnabled(v) end
function panel:Remove()
    if self._closed then return end
    self._closed=true
    self:SetVisible(false)
    if self.OnRemove then self:OnRemove() end
    if valid(self._parent) and self._parent._items then
        for i,v in ipairs(self._parent._items) do
            if v==self then table.remove(self._parent._items,i) self._parent:InvalidateLayout() break end
        end
    end
    self:MarkForDeletion()
end
function panel:Close()
    if self.OnClose and self:OnClose()==false then return end
    self:Remove()
end
function panel:OnKeyCodePressed(code)
    if ui.Key(code)=="back" and not self._parent then
        if self._root=="pause" then ui.Open("resume")
        elseif not self._root then self:Close() end
        return false
    end
end
function panel:OnThink()
    if self.Think then self:Think() end
    if self._tween then
        local t=self._tween
        local f=min(1,(ui.Time()-t.time)/t.duration)
        local k=f*f*(3-2*f)
        self:SetPos(t.x+(t.tx-t.x)*k,t.y+(t.ty-t.y)*k)
        if f>=1 then self._tween=nil if t.done then t.done(self) end end
    end
end
function panel:MoveTo(x,y,duration,done)
    local a,b=self:GetPos()
    self._tween={x=a,y=b,tx=x,ty=y,time=ui.Time(),duration=max(0.001,duration),done=done}
end
function panel:Add(id) return vgui.Create(id,self) end
function panel:Dock(side)
    self._dock=side
    if valid(self._parent) then self._parent:InvalidateLayout() end
end
function panel:DockMargin(l,t,r,b)
    self._margin={l,t,r,b}
    if valid(self._parent) then self._parent:InvalidateLayout() end
end
function panel:DockPadding(l,t,r,b)
    self._pad={l,t,r,b}
    self:InvalidateLayout()
end
FILL,LEFT,RIGHT,TOP,BOTTOM=1,2,3,4,5
local zero={0,0,0,0}
function panel:PerformLayout()
    local p=self._pad or zero
    local x,y,r,b=p[1],p[2],self:GetWide()-p[3],self:GetTall()-p[4]
    for _,child in ipairs(self._items) do
        if valid(child) and child._dock and child:IsVisible() then
            local m=child._margin or zero
            local l,t,rr,bb=x+m[1],y+m[2],r-m[3],b-m[4]
            local d=child._dock
            if d==TOP then bb=t+child:GetTall() y=bb+m[4]
            elseif d==BOTTOM then t=bb-child:GetTall() b=t-m[2]
            elseif d==LEFT then rr=l+child:GetWide() x=rr+m[3]
            elseif d==RIGHT then l=rr-child:GetWide() r=l-m[1] end
            child:SetBounds(l,t,max(0,rr-l),max(0,bb-t))
        end
    end
end
classes.Panel=panel
function vgui.Register(name,def,base)
    base=base or "Panel"
    assert(name~=base and name~="Panel","Invalid panel inheritance")
    local parent=assert(classes[base],"Unknown UI base "..base)
    def.BaseClass=parent
    classes[name]=setmetatable(def,{__index=parent})
    if not vgui[name] then vgui[name]=function(p,n) return vgui.Create(name,p,n) end end
end
function vgui.GetControlTable(id) return classes[id] end
function vgui.Create(id,parent,name)
    local def=classes[id]
    if not def then return assert(vgui[id],"Unknown UI class "..id)(parent,name or id) end
    local p=ui._Create(parent,name or id)
    local ref=p:GetRefTable()
    ref._items,ref._parent={},parent
    setmetatable(ref,{__index=def})
    if parent and parent._items then table.insert(parent._items,p) end
    if p.Init then
        local ok,err=pcall(function()
            local function init(c)
                if c.BaseClass then init(c.BaseClass) end
                if rawget(c,"Init") then c.Init(p,parent,name or id) end
            end
            init(def)
        end)
        if not ok then p:SetVisible(false) p:MarkForDeletion() error(err,0) end
    end
    return p
end
-- Keep the historical register(table,name,base) API for native dialog classes.
local legacy=vgui.register
function vgui.register(def,name,base)
    if classes[base or "Panel"] then return vgui.Register(name,def,base) end
    return legacy(def,name,base)
end
vgui.Register("DPanel",{Paint=function(self,w,h) ui.Rect(0,0,w,h,self.Background or {26,32,37,247}) end})
vgui.Register("DLabel",{
    Init=function(self) self:SetMouseInputEnabled(false) self:SetKeyBoardInputEnabled(false) end,
    Paint=function(self,w,h) ui.Text(self:GetText(),self._font or ui.Font(ui.Dp(18)),4,h/2,self._color or white,0,0.5) end
})
local button={}
function button:Init() self:SetSize(ui.Dp(128),ui.Dp(36)) end
function button:OnMousePressed(key) if ui.Key(key)=="leftclick" then self._down=true end end
function button:OnMouseReleased(key)
    if ui.Key(key)~="leftclick" then return end
    local click=self._down and self:IsHovered()
    self._down=false
    if click and self:IsEnabled() and self.DoClick then self:DoClick() end
end
function button:OnCursorExited() self._down=false end
function button:OnKeyCodePressed(key)
    if ui.Key(key)=="accept" and self.DoClick and self:IsEnabled() then self:DoClick() return false end
end
function button:Paint(w,h)
    local hot=self:IsHovered() or self:HasFocus()
    ui.RoundedBox(ui.Dp(7),0,0,w,h,self._down and {49,89,81} or hot and {47,61,66} or {35,43,49})
    ui.Text(self:GetText(),self._font or ui.Font(ui.Dp(18)),w/2,h/2,self._color or (hot and accent or white),0.5,0.5)
end
vgui.Register("DButton",button)
vgui.Register("DFrame",{
    Init=function(self)
        self:SetSize(420,280)
        self:DockPadding(12,44,12,12)
        local close=self:Add("DButton")
        close:SetText("×") close:SetSize(36,30)
        close.DoClick=function() self:Close() end
        self._close=close
    end,
    PerformLayout=function(self)
        panel.PerformLayout(self)
        if self._close then self._close:SetPos(self:GetWide()-42,6) end
    end,
    Paint=function(self,w,h)
        ui.RoundedBox(ui.Dp(12),0,0,w,h,{18,23,27,250})
        ui.Rect(0,0,w,2,accent)
        ui.Text(self:GetText(),ui.Font(20,600),14,22,white,0,0.5)
    end
})
vgui.Register("DCheckBox",{
    SetChecked=function(self,v) self.checked=not not v end,
    GetChecked=function(self) return not not self.checked end,
    DoClick=function(self) self.checked=not self.checked if self.OnChange then self:OnChange(self.checked) end end,
    Paint=function(self,w,h)
        button.Paint(self,w,h)
        ui.Rect(6,h/2-5,10,10,self.checked and accent or muted)
    end
},"DButton")
vgui.Register("DProgress",{
    SetFraction=function(self,v) self.value=max(0,min(1,v)) end,
    Paint=function(self,w,h) ui.Rect(0,0,w,h,{28,35,38}) ui.Rect(0,0,w*(self.value or 0),h,accent) end
})
vgui.Register("DScrollPanel",{
    Init=function(self) self._scroll=0 end,
    PerformLayout=function(self)
        local h=0
        for _,p in ipairs(self._items) do
            if valid(p) and p:IsVisible() then h=h+p:GetTall()+4 end
        end
        self._limit=max(0,h-self:GetTall())
        self._scroll=min(self._scroll,self._limit)
        local y=-self._scroll
        for _,p in ipairs(self._items) do
            if valid(p) and p:IsVisible() then
                p:SetBounds(0,y,self:GetWide()-8,p:GetTall()) y=y+p:GetTall()+4
            end
        end
    end,
    OnMouseWheeled=function(self,delta)
        self._scroll=max(0,self._scroll-delta*36)
        self:InvalidateLayout(true) return false
    end,
    Paint=function(self,w,h)
        if self._limit and self._limit>0 then
            local s=h/(h+self._limit)
            ui.Rect(w-3,self._scroll*s,3,h*s,accent)
        end
    end
})
vgui.Register("DNumSlider",{
    Init=function(self) self:SetSize(180,32) self.low=0 self.high=1 self.value=0 end,
    SetMinMax=function(self,a,b) assert(a<b) self.low=a self.high=b self:SetValue(self.value) end,
    GetValue=function(self) return self.value end,
    SetValue=function(self,v)
        v=max(self.low,min(v,self.high))
        if v~=self.value then self.value=v if self.OnValueChanged then self:OnValueChanged(v) end end
    end,
    OnCursorMoved=function(self,x)
        self._x=x
        if self._drag then self:SetValue(self.low+(self.high-self.low)*x/max(1,self:GetWide())) end
    end,
    OnMousePressed=function(self,key)
        if ui.Key(key)=="leftclick" then self._drag=true self:OnCursorMoved(self._x or 0) end
    end,
    OnMouseReleased=function(self) self._drag=false end,
    OnCursorExited=function(self) self._drag=false end,
    OnMouseWheeled=function(self,d) self:SetValue(self.value+d*(self.high-self.low)/20) return false end,
    Paint=function(self,w,h)
        local x=w*(self.value-self.low)/(self.high-self.low)
        ui.Rect(0,h/2-2,w,4,muted) ui.Rect(0,h/2-2,x,4,accent) ui.Rect(x-3,h/2-8,6,16,white)
    end
})
local function discard(id)
    local p=opened[id]
    opened[id]=nil
    if valid(p) then p:Remove() end
end
function ui.Replace(id,factory,isDocument)
    assert(type(id)=="string" and (type(factory)=="function" or type(factory)=="string"))
    discard(id)
    if isDocument then documents[factory]=true end
    active[id]=factory
end
function ui.Restore(id)
    discard(id)
    if overrides[id] then overrides[id]=nil else defaults[id]=nil end
end
function ui.GetInterfaces()
    local ids={"main","pause","session","modes","language","quit","admin","save","load",
        "return","options","achievements","bonusmaps","loading","news"}
    if not _GAMEUI then
        for _,v in ipairs(ui.GetHUDElements()) do ids[#ids+1]="hud."..v end
    end
    return ids
end
function ui.GetWindow(id) if valid(opened[id]) then return opened[id] end end
function ui.Close(id) discard(id) end
-- Named mode-specific windows use the same registry as engine windows.
function ui.Show(id,fallback)
    local p=ui.GetWindow(id)
    if not p then
        local fn=overrides[id] or defaults[id] or fallback
        assert(fn,"Unknown window "..id)
        p=type(fn)=="string" and vgui.Create(fn) or fn(id)
        if not valid(p) then return nil end
        opened[id]=p
    end
    p:SetVisible(true)
    return p
end
local commands={["return"]="gamepadui_openreturndialog",modes="gamepadui_openmodedialog",session="gamepadui_opennewgamedialog",
    language="gamepadui_openlanguagedialog",options="gamepadui_openoptionsdialog",
    quit="gamepadui_openquitgamedialog",save="gamepadui_opensavegamedialog",
    load="gamepadui_openloadgamedialog",admin="scp_adminmenu",achievements="gamepadui_openachievementsdialog",
    bonusmaps="gamepadui_openbonusmapsdialog",resume="gamemenucommand resumegame"}
function ui.Open(id) engine.ClientCmd_Unrestricted(assert(commands[id],"Unknown dialog").."\n") end
local root
local function route(kind,id,w,h)
    if kind=="mode" then
        for k in pairs(overrides) do discard(k) end
        overrides={} active=overrides
        return false
    end
    if kind=="covered" then
        if root then discard(root) root=nil end
        return false
    end
    if kind=="root" then
        if root and root~=id then discard(root) end
        root=id
    elseif kind=="hud" then
        if (hook.gethooks("HUDShouldDraw") or (_GAMEMODE and _GAMEMODE.HUDShouldDraw))
            and hook.Run("HUDShouldDraw",id)==false then
            local current=ui.GetWindow("hud."..id)
            if current then current:SetVisible(false) end
            return true
        end
        id="hud."..id
    end
    local fn=overrides[id] or defaults[id]
    if not fn then return false end
    if kind=="paint" and not documents[fn] then return fn(w,h)~=false end
    local p=ui.GetWindow(id)
    if kind=="hud" and w==0 then if p then p:SetVisible(false) end return false end
    if not p then
        p=ui.Show(id)
        if not p then return false end
        if kind=="hud" or kind=="paint" then p:SetMouseInputEnabled(false) p:SetKeyBoardInputEnabled(false) end
        if kind=="open" then p:MakePopup(false) end
    end
    if kind=="root" then p._root=id end
    if kind=="paint" or kind=="root" then p.autoSize=false end
    if (kind=="root" or kind=="paint") and (p:GetWide()~=w or p:GetTall()~=h) then p:SetBounds(0,0,w,h) end
    if not p:IsVisible() then p:SetVisible(true) end
    if kind=="open" then p:MoveToFront() p:RequestFocus() end
    return true
end
function _SourceWindowEvent(kind,id,w,h)
    local ok,result=pcall(route,kind,id,w,h)
    if ok then return result end
    print("[SourceUI]",kind,id,result)
    local key=kind=="hud" and "hud."..id or id
    if overrides[key] then overrides[key]=nil else defaults[key]=nil end
    discard(key)
    return false
end

include("document.lua")
-- ---> Chest-Software
