-- <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
-- This lives only in the persistent menu VM while Drill is selected.
local white,mint={232,239,240},{113,223,194}
ui.Replace("loading",function(w,h)
    local ru=ui.IsRussian()
    ui.Rect(0,0,w,h,{12,18,22})
    ui.Text(ru and "Учебная тревога" or "Containment drill",ui.Font(h*0.055,600),w*0.1,h*0.42,white)
    ui.Text(ru and "ПОЛИГОН   /   3 ВОЛНЫ" or "TRAINING ROOM   /   3 WAVES",ui.Font(h*0.024,600),w*0.1,h*0.51,mint)
    local size=w*0.8
    ui.Rect(w*0.1,h*0.86,size,3,{40,59,63})
    ui.Rect(w*0.1+size*0.85*(0.5-0.5*math.cos(ui.Time()*3)),h*0.86,size*0.15,3,mint)
end)
-- ---> Chest-Software
