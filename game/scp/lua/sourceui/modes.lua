-- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
-- Six visible slots; scrolling and keyboard navigation address all registered modes.
ui.ReplaceHTML("modes","ui/modes.html",function(doc)
    local modes,current,ru=ui.GetModes(),ui.GetMode(),ui.IsRussian()
    local cursor,first=1,1
    for i,mode in ipairs(modes) do if mode.id==current then cursor=i end end
    local function el(id) return assert(doc:GetElementById(id),id) end
    doc:SetData({
        heading=ru and "Режим игры" or "Game mode",
        back=ru and "Назад" or "Back",
        keys=ru and "ENTER    Выбрать        ESC    Назад" or "ENTER    Select        ESC    Back"
    })
    local capacity=math.min(6,#modes)
    for slot=1,capacity do
        local row=assert(doc:CreateElement("button","row"..slot,"#list"))
        row:AddClass("row")
        for _,part in ipairs({"index","name","badge"}) do
            row:AppendChild("span",part..slot):AddClass(part)
        end
    end
    local function draw()
        first=math.max(1,math.min(first,cursor),cursor-5)
        for slot=1,capacity do
            local i=first+slot-1
            local m=modes[i]
            local row=el("row"..slot)
            row:SetStyle("display",m and "flex" or "none")
            if m then
                row:ToggleClass("highlight",i==cursor)
                row:ToggleClass("selected",m.id==current)
                el("index"..slot):SetText(string.format("%02d",i))
                el("name"..slot):SetText(m.name)
                el("badge"..slot):SetText(m.id==current and (ru and "ВЫБРАН" or "ACTIVE") or "")
            end
        end
        el("counter"):SetText(string.format("%02d    /    %02d",math.min(cursor,#modes),#modes))
        el("description"):SetText(modes[cursor] and modes[cursor].description or "")
    end
    local function choose(i)
        if modes[i] and ui.SelectMode(modes[i].id) then doc:Close() end
    end
    for slot=1,capacity do
        el("row"..slot):On("mouseenter",function() cursor=first+slot-1 draw() end)
        el("row"..slot):On("click",function() choose(first+slot-1) end)
    end
    el("back"):On("click",function() doc:Close() end)
    function doc:OnMouseWheeled(delta)
        cursor=math.max(1,math.min(#modes,cursor-delta))
        draw()
        return false
    end
    function doc:OnKeyCodePressed(code)
        local key=ui.Key(code)
        if key=="back" then self:Close()
        elseif key=="up" then self:OnMouseWheeled(1)
        elseif key=="down" then self:OnMouseWheeled(-1)
        elseif key=="accept" then choose(cursor) end
        return false
    end
    draw()
    print("[SourceUI] HTML modes",#modes,current,ui.Scale())
end)
-- ---> Chest-Software
