# SourceUI и Lua в SCP: Final Death

**[Меню Panorama XML](Panorama.ru.md)** · загрузка, события, пример главного меню и ограничения.

**[Руководство разработчика](Guide.ru.md)** · 12 глав с примерами HUD, CSS, Mallet, режимов, оружия, NPC и C++. Подробности работы документа приведены в [DocumentPanel](DocumentPanel.md).

## Где смотреть

Пути к Lua и UI отсчитываются от каталога мода с gameinfo.txt. В SDK игровые ресурсы лежат в game/scp, исходный код — в src.

Для проверки откройте **Режим игры → Учебная тревога**, создайте сессию и выберите **Полигон**. В одиночном режиме на карте `infected_test` выдаётся P-19. Нужно отбить три волны по 2, 3 и 5 целей. На каждую волну отводится 60 секунд. После победы начинается новая тренировка. Чтобы вернуться к прежней игре, выберите «Сюжетный».

## Окна

`lua/menu/*.lua` загружается в постоянное состояние меню. Файлы `gamemodes/<id>/content/lua/menu/*.lua` загружаются при выборе режима. При смене режима снимаются зарегистрированные в нём замены окон. Используйте уникальные названия классов и локальные переменные, так как само состояние меню продолжает жить. На карте доступны `lua/vgui/*.lua` и `gamemodes/<id>/content/lua/vgui/*.lua`. Состояния меню и клиента карты независимы.

Пример для `lua/menu/my_modes.lua`. По умолчанию открывается GamepadUIModePanel. Необязательный пример замены с прокруткой, клавиатурой и геймпадом находится в `lua/sourceui/modes.lua`.

~~~lua
ui.Replace("modes", function()
    local window = vgui.Create("DFrame")
    window:SetSize(480, 400)
    window:Center()
    window:SetTitle("Выберите режим")
    local list = window:Add("DScrollPanel")
    list:Dock(FILL)
    for _, mode in ipairs(ui.GetModes()) do
        local row = list:Add("DButton")
        row:SetText(mode.name)
        row.DoClick = function()
            if ui.SelectMode(mode.id) then window:Close() end
        end
    end
    return window
end)
~~~

* `ui.Replace(id, classOrFactory)` ставит замену. Фабрика возвращает панель. `ui.Restore(id)` снимает замену, `ui.Close(id)` закрывает текущее окно, `ui.GetWindow(id)` возвращает открытую панель. `ui.Show(id, fallback)` обслуживает собственные окна режима, например `breach.start`.
* `ui.GetInterfaces()` перечисляет стандартные идентификаторы, а `ui.GetHUDElements()` на клиенте возвращает зарегистрированные имена HUD. Список зависит от сборки.
* Корневые окна `main` и `pause` автоматически занимают область родителя. Для диалогов действуют `modes`, `session`, `options`, `language`, `save`, `load`, `admin`, `achievements`, `bonusmaps`, `quit`, `return`. Проверка прав администратора остаётся в игре. `ui.Open("options")` вызывает зарегистрированную команду. `ui.Open("resume")` возвращает в игру.
* Для `loading` и `news` используйте ui.ReplaceHTML или передавайте в ui.Replace функцию рисования `function(w,h) ... end`. Возврат `false` оставляет исходный рисунок. Пример есть в `gamemodes/drill/content/lua/menu/drill_loading.lua`.
* `ui.GetModes()` возвращает массив с полями `id`, `name`, `description`. `ui.SelectMode(id)` проверяет имя и сохраняет выбор вне активного уровня. `ui.GetMode()` возвращает текущий идентификатор.
* Компоненты включают `Panel`, `DPanel`, `DFrame`, `DLabel`, `DButton`, `DCheckBox`, `DProgress`, `DNumSlider`, `DScrollPanel`. Доступны `Dock`, `DockPadding`, `DockMargin`, `Center`, `MoveTo`, `Paint(w,h)`, `Think`, `DoClick`, `OnKeyCodePressed`, `OnMouseWheeled`. Базовый Init вызывается автоматически. Дочерние панели, занимающие остаток через FILL, добавляйте последними.
* Для рисования используйте `ui.Rect(x,y,w,h,{r,g,b,a})`, `ui.Font(size,weight)`, `ui.Text(text,font,x,y,color,ax,ay)`. Выравнивание от 0 до 1. `ui.Key(code)` переводит кнопки в действия back, accept, up, down, leftclick. `ui.Time()` работает при паузе.
* При отсутствии замены или ошибке создания стандартный диалог остаётся доступен. Ошибки внутри Paint и Think уже открытых панелей проверяйте по журналу.

## HUD

Пример для клиентского файла режима. Эта короткая замена покажет только здоровье. Полный вариант с таймером и патронами есть в `gamemodes/drill/content/lua/vgui/drill.lua`.

~~~lua
local PANEL = {}
function PANEL:Init()
    self:SetBounds(28, ScrH() - 78, 210, 48)
end
function PANEL:Paint(w, h)
    ui.Rect(0, 0, w, h, {15, 21, 25, 215})
    ui.Text("HP  " .. LocalPlayer():GetHealth(), ui.Font(22, 600),
            16, h/2, {237, 245, 244}, 0, 0.5)
end
vgui.Register("MyStatus", PANEL, "Panel")
ui.Replace("hud.CHudSCPStatus", "MyStatus")
~~~

Замена наследует видимость оригинала. В частности, выключенный штатный элемент сам по себе не появится. Для дополнительной отрисовки используйте `hook.Add("HUDPaint", "MyOverlay", function() ... end)`. Для скрытия элемента верните false из `HUDShouldDraw(name)`. Доступны `hook.Add`, `hook.Remove`, `hook.GetTable`, `hook.Run`, прежние имена в нижнем регистре сохранены.

## NPC на сервере

Поместите файл в `gamemodes/<id>/content/lua/entities/npc_my_guard/init.lua`. Система создаёт ENT и регистрирует его с именем каталога.

~~~lua
ENT.Type = "ai"
ENT.Base = "npc_scp_infected_staff"
ENT.PrintName = "Охранник"
ENT.StartHealth = 180
ENT.Damage = 16

function ENT:Initialize()
    self:SetName("guard")
end

function ENT:OnTakeDamage(info)
    return info:GetDamage() * 0.8
end

function ENT:OnKilled(info)
    print(self:GetClass(), "погиб")
end
~~~

В `lua/npcs/*.lua` или `content/lua/npcs/*.lua` можно вместо этого объявить локальную таблицу и вызвать `scripted_ents.Register(ENT, "npc_my_guard")` либо `npc.Register(ENT, "npc_my_guard")`. Доступны `npc.Get`, `npc.GetList`, `npc.Create(id, Vector(...), QAngle(...))`, `ents.Create`. Для вызова npc.Create выбирайте классы на основе CAI_BaseNPC. Список имён npc_* также может содержать вспомогательные фабрики движка.

События включают `Initialize`, `Think(time)`, `SelectSchedule`, `OnTakeDamage(info)`, `OnKilled(info)`, `OnRemove`. Событие урона получает копию данных. Чтобы менять урон, верните число, 0 его отменяет. `SelectSchedule` может вернуть, например, `SCHED_CHASE_ENEMY` или nil для штатной логики. У NPC есть `SetEnemy`, `SetSchedule`, `GetPos`, `SetPos`, `Health`, `GetClass` и `GetTable`.

В `lua/npcs/scp_infected.lua` определены шесть классов SCP. Скрипт выбирает модель, здоровье, тактику, урон, состав охраны и приказы. Движение, навигация, анимация, проверка удара и низкоуровневые задачи исполняются в C++. У штатных классов Half-Life 2 сохранён их собственный C++ ИИ. Обработчики доступны через общие точки входа CAI_BaseNPC. Классы, пропускающие вызов базового метода, могут пропускать соответствующее событие. Это частичная совместимость с синтаксисом GMod.

## Режим как пакет

Скопируйте структуру `gamemodes/drill` под новым именем и поменяйте идентификаторы своего оружия, NPC и панелей. В `gamemode/config.lua` задаются название, карты, лимиты и оформление. `gamemode/init.lua` загружается сервером, `cl_init.lua` — клиентом, `shared.lua` подключается через include. `DeriveGamemode("campaign")` наследует правила кампании без прямого подключения файлов соседнего режима. Зацикливание запрещено, глубина до 16 уровней. Ресурсы родителя автоматически не монтируются. После смены базового режима перезагрузите карту.

В `content/lua` можно положить `weapons/<id>/shared.lua` с `SWEP.Primary` и `weapon.swep(SWEP)`, `entities/<id>/init.lua`, `npcs`, `vgui`, `menu`, `autorun`, `autorun/client`, `autorun/server`. Остальные ресурсы размещаются в `content/materials`, `content/models`, `content/sound`. Используйте доверенные локальные скрипты. Автоматическая доставка полного пакета произвольному сетевому клиенту не проверялась.

## C++ и установка

`src/public/sourceui/window.h` содержит заголовочную библиотеку для Source VGUI. `SourceUI::Control<Base>` добавляет размещение и навигацию, `SourceUI::Rect` делит рабочую область, `SourceUI::Open` и `SourceUI::Paint` передают запросы через CreateInterface. Оконный код клиента находится в `src/game/client/scripted_controls/source_windows.inl`. Для переноса в другой мод понадобятся VGUI, клиентская реализация SourceWindows001 и адаптер меню SourceMenu001. Проверялась только Windows x64.
