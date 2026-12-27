# SCP: Final Death · Руководство разработчика

SourceUI, Lua 5.1 и Mallet для Windows x64

Начните с первой главы, если делаете интерфейс одной карты. Для замены меню нужны главы 3 и 4. Для отдельного режима с собственным оружием и NPC используйте главы 7–10. В главе 11 показано, как подключить библиотеку к C++.

В примерах пути к игровым файлам отсчитываются от `scpfd/scp/`, пути к исходникам — от корня SDK. В SDK игровые файлы лежат в `game/scp/`. Когда проверяете изменение, убедитесь, что его видит именно запущенная копия игры. Сохраняйте текст в UTF-8 без BOM.

## 01. Первый HUD в Mallet

**Результат.** При запуске своей карты вы увидите её имя и текущее здоровье игрока внизу слева. Пример целиком заменяет штатный блок статуса, поэтому полосы энергии, брони и патронов временно исчезнут. На остальных картах останется их обычный интерфейс.

Откройте VMF с точкой появления игрока. Для примера используем `lab.vmf`. В разделе Lua заполните три клиентские вкладки. Содержимое серверной вкладки оставьте без изменений.

### HTML · lab.html

~~~html
<body>
  <section id="card">
    <span id="mapName"></span>
    <span id="health">HP —</span>
  </section>
</body>
~~~

### CSS · lab.css

~~~css
:root { --ink: #edf5f4; --alert: #ff907a; }
#card {
    position: absolute;
    left: 28dp;
    bottom: 36dp;
    width: clamp(180dp, 25vw, 360dp);
    height: 92dp;
    padding: 12dp 18dp;
    background: #111819ed;
    color: var(--ink);
}
#mapName { height: 24dp; font-size: 16dp; }
#health { height: 44dp; font-size: 32dp; font-weight: 700; }
#health.low { color: var(--alert); }
~~~

### Клиент Lua · lab.client.lua

~~~lua
local map = ...
ui.ReplaceHTML("hud.CHudSCPStatus", map.html, function(doc)
    doc:SetData({mapName = map.name})
    local hp = assert(doc:GetElementById("health"), "Missing #health")
    local previous
    function doc:Think()
        local player = _R.CBasePlayer.GetLocalPlayer()
        if not player or tostring(player) == "NULL" then return end
        local value = player:GetHealth()
        if value == previous then return end
        previous = value
        hp:SetText("HP " .. value)
        hp:ToggleClass("low", value <= 25)
    end
end)
~~~

Нажмите **Ctrl+S**, затем **F5** и подтвердите публикацию своей карты. Mallet сам подключит непустую вкладку CSS. Проверьте название карты и число HP. При 25 HP и ниже текст станет красным. Если нужна только дополнительная надпись поверх штатных шкал, создайте отдельный документ через `ui.LoadHTML` вместо замены `hud.CHudSCPStatus`.

**Как вернуть штатный HUD.** Если использовали только этот пример, очистите три клиентские вкладки и повторно опубликуйте карту. Если в них уже есть свой код, удалите только регистрацию `ui.ReplaceHTML` и относящиеся к ней элементы. В текущем сеансе из клиентского Lua можно вызвать `ui.Restore("hud.CHudSCPStatus")`.

## 02. Где запускается код

У сервера, клиента уровня и главного меню отдельные состояния Lua. Глобальная таблица, созданная в одном состоянии, сама не появится в другом. В частности, сервер управляет здоровьем и выдачей предметов, а клиент рисует данные. Передавайте состояние между ними явно, как показано в главе 8.

| Задача | Файл | Когда работает |
|---|---|---|
| Главное меню и диалоги | `lua/menu/*.lua` | В состоянии меню, в том числе до загрузки карты |
| Меню выбранного режима | `gamemodes/<id>/content/lua/menu/*.lua` | При выборе режима |
| Общий клиентский код | `lua/game/client/*.lua` | При создании клиента уровня |
| Панели уровня | `lua/vgui/*.lua` | На клиенте после общих модулей |
| Интерфейс конкретного режима | `gamemodes/<id>/content/lua/vgui/*.lua` | У клиента этого режима |
| Серверная логика карты | `<карта>.lua` рядом с VMF | Через загрузчик Mallet при LevelInit |
| Клиентская логика карты | `<карта>.client.lua` рядом с VMF | Через загрузчик Mallet при LevelInitPreEntity |
| Общие классы NPC | `lua/npcs/*.lua` | В серверном реестре NPC |
| Данные меню и HUD | `ui/` или `gamemodes/<id>/content/ui/` | При открытии документа |

При смене режима SourceUI закрывает окна с заменами режима и сбрасывает эти замены. Состояние меню продолжает работать. Используйте локальные переменные и уникальные имена классов и хуков. Для повторной проверки меню после правки Lua перезапустите игру, для клиентского сценария уровня перезагрузите карту. После правки CSS заново создайте документ. Нативный слой может жить до перезапуска игры.

### Что устанавливает Mallet

| Исходник рядом с lab.vmf | Путь в игре |
|---|---|
| `lab.lua` | `maps/lab.lua` |
| `lab.client.lua` | `lua/mallet/lab.client.lua` |
| `lab.html` | `ui/maps/lab/index.html` |
| `lab.css` | `ui/maps/lab/style.css` |

**F9** при обычной сборке с интерфейсом публикует клиентскую часть в выбранную локальную игру. **F5** при полной сборке также устанавливает BSP, серверный сценарий и запускает игру. Быстрое обновление геометрии и проверку герметичности не используйте для проверки публикации. Для запуска только участка действуют отдельные настройки сборки.

Mallet сам создаёт `lua/game/server/mallet_lab.lua` и, если есть клиентский код, `lua/game/client/mallet_lab.lua`. Сценарии сверяются с опубликованными копиями в `lua/mallet/`. Правьте исходники рядом с VMF. Изменённый вручную опубликованный Lua будет пропущен до следующей публикации. Серверный загрузчик пропускает фоновую карту и восстановление сохранения.

Только клиентский сценарий Mallet получает через `local map = ...` таблицу с полями `name`, `dir`, `html` и `css`. Для примера выше `map.dir` равен `ui/maps/lab/`. Один HTML-файл сам окно не откроет. В клиентской вкладке вызовите `ui.LoadHTML` или `ui.ReplaceHTML`.

Для имени карты используйте латинские буквы, цифры, подчёркивание и дефис, до 63 символов. Первый символ не может быть дефисом. Каждый Lua-файл может занимать до 2 МиБ, HTML и CSS — до 256 КиБ каждый. Изображения разместите отдельно в каталоге документа. Mallet устанавливает файлы локально. Распространение среди удалённых игроков организуется отдельно. Публикуйте только проверенный Lua, он получает права соответствующего игрового состояния.

## 03. Окна и стандартные замены

В нужном состоянии Lua выполните `for _, id in ipairs(ui.GetInterfaces()) do print(id) end`. На клиенте уровня в список попадут также зарегистрированные элементы HUD. `ui.GetHUDElements()` возвращает их имена без префикса `hud.`.

| Назначение | Идентификаторы |
|---|---|
| Корневые панели | `main` — главное меню, `pause` — пауза |
| Начало игры | `session` — создание сессии, `modes` — выбор режима |
| Настройки | `options` — настройки, `language` — язык |
| Игра | `save` — сохранение, `load` — загрузка сохранения, `admin` — админка |
| Дополнения | `achievements` — достижения, `bonusmaps` — дополнительные карты |
| Подтверждения | `quit` — выход, `return` — возврат в главное меню |
| Рисуемые области | `loading` — экран загрузки уровня, `news` — новости |
| HUD | `hud.CHudSCPStatus` и остальные имена из реестра |

`load` и `loading` обслуживают разные экраны. Для загрузки уровня регистрируйте замену в меню. Во время смены карты клиент уровня может быть выгружен. Проверка прав на открытие админки остаётся в игре.

| Вызов | Действие |
|---|---|
| `ui.Replace(id, factory)` | Регистрирует фабрику панели или имя класса. Открытая предыдущая панель закрывается |
| `ui.ReplaceHTML(id, path, init)` | Загружает документ при открытии и вызывает `init(doc)` для нового экземпляра |
| `ui.GetWindow(id)` | Возвращает существующую панель, если она жива |
| `ui.Close(id)` | Убирает экземпляр, сохраняя регистрацию |
| `ui.Restore(id)` | Снимает текущую замену. Следующее открытие использует оставшуюся реализацию |
| `ui.Show(id, fallback)` | Показывает собственное окно. Повторный вызов возвращает уже созданную панель |
| `ui.Open(id)` | Запрашивает игровую команду. Доступны `modes`, `session`, `language`, `options`, `quit`, `save`, `load`, `admin`, `achievements`, `bonusmaps`, `return` и `resume` |

`ui.Open("resume")` продолжает игру. Для `main` и `pause` движок сам выбирает активный корень и подгоняет его под родителя. Для `loading` и `news` можно передать в `ui.Replace` функцию рисования с аргументами `w, h`. Возврат `false` оставляет штатную отрисовку. Через `ui.ReplaceHTML` эти области получают документ без ввода. HUD также отключает ввод. Для интерактивной панели используйте отдельное окно.

### Пример замены выбора режимов

Создайте `lua/menu/lab_modes.lua`. Код использует существующий список режимов и закрывает окно только после успешного выбора. Фабрика создаётся один раз на открытие. Для удаления примера уберите этот файл и перезапустите игру.

~~~lua
ui.Replace("modes", function()
    local frame = vgui.Create("DFrame")
    frame:SetSize(ui.Dp(500), ui.Dp(420))
    frame:Center()
    frame:SetTitle("Выбор режима")
    local list = frame:Add("DScrollPanel")
    list:Dock(FILL)
    for _, mode in ipairs(ui.GetModes()) do
        local id = mode.id
        local row = list:Add("DButton")
        row:SetSize(ui.Dp(440), ui.Dp(44))
        row:SetText(mode.name)
        row.DoClick = function()
            if ui.SelectMode(id) then frame:Close() end
        end
    end
    return frame
end)
~~~

`ui.GetMode()` даёт текущий идентификатор. Запись списка содержит `id`, `name`, `description`. Выбирайте режим в главном меню вне активного уровня. Полная реализация с шестью видимыми строками, колесом, клавиатурой и геймпадом находится в `lua/sourceui/modes.lua` и `ui/modes.html`.

## 04. HTML и события Lua

Документ SourceUI — локальная панель VGUI. Разметка задаёт узлы, CSS отвечает за вид, а Lua обрабатывает события и обновляет данные. Встроенного браузера, JavaScript и сетевых загрузок нет. Структура ниже подходит для самостоятельного диалога.

### Интерактивная карточка

Создайте `ui/lab/card.html`. Используйте строчные имена тегов, кавычки у атрибутов и один `body`. Давайте интерактивным элементам уникальные `id` из латинских букв, цифр, дефисов и подчёркиваний.

~~~html
<link rel="stylesheet" href="card.css">
<body>
  <main>
    <input id="name" value="D-9341">
    <button id="apply">Подтвердить</button>
    <span id="result">Введите позывной</span>
    <button id="back">Закрыть</button>
  </main>
</body>
~~~

В `ui/lab/card.css` задайте размеры контейнера и кнопок.

~~~css
body { display:flex; justify-content:center; align-items:center; }
main { width:420dp; height:300dp; padding:20dp; gap:12dp; background:#111819; }
input, button, span { height:52dp; font-size:20dp; color:#ffffff; }
input, button { padding:0 12dp; background:#283436; }
button:hover, button:focus { background:#3c5255; }
~~~

Поместите код в `lua/menu/lab_card.lua`. Пример временно занимает команду настроек. Откройте настройки, измените позывной и нажмите Enter или кнопку. Чтобы убрать пример, вынесите файл из `lua/menu/` и перезапустите игру.

~~~lua
ui.ReplaceHTML("options", "ui/lab/card.html", function(doc)
    local input = assert(doc:GetElementById("name"))
    local function apply()
        doc:SetData({result = "Позывной " .. input:GetValue()})
    end
    input:On("submit", apply)
    doc:On("#apply", "click", apply)
    doc:On("#back", "click", function() doc:Close() end)
    input:Focus()
end)
~~~

Для отдельного окна вызовите `local doc, err = ui.LoadHTML("ui/lab/card.html", parent)`. Проверьте `doc` перед обращением к нему. Без родителя документ занимает экран, с родителем повторяет его размер. Для ручной раскладки задайте `doc.autoSize = false`, затем `doc:SetBounds(x, y, w, h)`. Для самостоятельного диалога используйте `doc:MakePopup(false)` и `doc:RequestFocus()`.

### Справочник документа

| Операция | Методы |
|---|---|
| Поиск | `doc:QuerySelector("#name")`, `doc:GetElementById("name")`. Возвращается первое совпадение или nil |
| Обновление нескольких узлов | `doc:SetData({hp=75, timer="00:16"})`. Ключ — id без решётки. Неизвестные id пропускаются |
| Дерево | `doc:CreateElement("button","row1","#list")`, `node:AppendChild("span","label1")`, `node:Remove()` |
| Текст и поля | `SetText`, `GetText`, `SetValue`, `GetValue`. Текст не интерпретируется как HTML |
| Оформление | `node:SetStyle("width","70%")`, `GetStyle`. Пустая строка снимает локальный стиль |
| Классы и атрибуты | `AddClass`, `RemoveClass`, `ToggleClass(name, on)`, `SetAttribute`, `GetAttribute`. Для снятия disabled передайте пустую строку |
| Фокус и нажатия | `node:Focus()`, `node:Click()`, `node:On(event, fn)`, `node:AddEventListener(event, fn)` |
| Размеры и прокрутка | `node:GetMetric(key)` для `width`, `height`, `top`, `left`, `lines`, `scrollTop`, `scrollMax`. `node:SetScrollTop(px)` ограничивает позицию доступным диапазоном |

Обработчик получает `function(node, event)`. Доступны `event.type`, `event.target`, `event.value`. События мыши — `mouseenter`, `mouseleave`, `mousedown`, `mouseup`, `click`. События поля — `focus`, `blur`, `input`, `submit`. Для списка используйте `scroll`. Поле ввода однострочное, с добавлением символов в конец и Backspace.

Обрабатывайте изменение данных в `doc:Think()`. Метод `OnThink` самой библиотеки обслуживает очередь событий и автоматический размер. Храните ссылки на часто используемые узлы и меняйте только изменившиеся значения. После удаления узла его дочерние элементы также удаляются.

## 05. CSS и масштабирование

### Единицы и раскладка

`px` — физические пиксели. `dp` умножается на меньший из коэффициентов ширины панели к 1280 и высоты панели к 720. Диапазон масштаба ограничен значениями от 0,45 до 4. Например, в полноэкранной панели 1920×1080 размер 20dp равен 30px. Для Lua доступны `ui.Scale()` и `ui.Dp(20)`. Прямые пиксельные координаты старой VGUI-панели сохраняют свои значения.

| Возможность | Что использовать |
|---|---|
| Размеры | `width`, `height`, `min-width`, `max-width`, `min-height`, `max-height`, `%`, `vw`, `vh`, `calc()`, `min()`, `max()`, `clamp()` |
| Поток | По умолчанию колонка. `display:flex` задаёт строку. Доступны `flex-direction:column`, `flex`, `flex-grow`, `align-items`, `align-self`, `justify-content`, `gap` и `padding` |
| Сетка | `display:grid`, `grid-template-columns`, `grid-template-rows`, `fr`, `repeat()`, `row-gap`, `column-gap`. Элементы располагаются по порядку |
| Закрепление | `position:absolute` и `left`, `right`, `top`, `bottom`. Размеры включают границы и внутренние отступы |
| Видимость | `display:none`, `opacity`, `pointer-events:none` для декоративных дочерних узлов |
| Текст | `color`, `font-size`, `font-weight`, `text-align`, `line-height`, `white-space:nowrap`. Шрифт по умолчанию Segoe UI, также доступен `font-family:Arial` |
| Длинный текст | Задайте ограниченную высоту и `overflow-y:auto` или `scroll`. Для обрезки — `overflow:hidden` |
| Цвет и контур | `#RGB`, `#RGBA`, `#RRGGBB`, `#RRGGBBAA`, `rgb()`, `rgba()`, `background`, `border`, `border-radius` |
| Эффекты | `linear-gradient()`, `radial-gradient()`, `box-shadow:0 4dp 8dp #00000060`, `text-shadow:1px 2px #000000`, `backdrop-filter:blur(8dp)` |
| Темы | `:root`, `--accent`, `var(--accent, #ffffff)`, класс темы на контейнере. Из Lua можно менять переменную через `SetStyle` |
| Адаптация | `@media` с min/max для ширины или высоты панели, `orientation:portrait` и `orientation:landscape` |

### Сетка и анимация

В примере четыре дочерних узла `#stats` образуют две колонки. На узкой панели они идут друг за другом. Класс `warning` меняет прозрачность только у отмеченной строки.

~~~css
:root { --gap: 10dp; }
#stats {
    display: grid;
    width: min(90vw, 620dp);
    height: 160dp;
    grid-template-columns: repeat(2,1fr);
    grid-template-rows: repeat(2,1fr);
    gap: var(--gap);
}
@media (max-width: 800px) {
    #stats { height: 320dp; grid-template-columns: 1fr; grid-template-rows: repeat(4,1fr); }
}
@keyframes pulse {
    0% { opacity: 0.55; }
    100% { opacity: 1; }
}
.warning { animation: pulse 800ms linear infinite alternate; }
~~~

`transition:all 160ms ease-out` плавно меняет цвет текста, фона и границы, радиус, прозрачность и смещение `translateX` или `translateY`. Для появления доступен `animation:fade-in 180ms`. Не рассчитывайте на браузерную поддержку произвольных свойств в ключевых кадрах. Ширину шкалы обновляйте через `SetStyle("width", value)`.

### Изображения и ограничения

Используйте `<img src="badge.svg" style="width:48dp;height:48dp;object-fit:contain">`. Путь считается от папки HTML. На Windows поддерживаются локальные PNG, JPEG, BMP и SVG. У SVG задайте `viewBox`. Формат SVG ограничен возможностями системного декодера. Не полагайтесь на внешние ссылки, встроенные сценарии или браузерные фильтры.

Документы доступны из `ui/` и `gamemodes/<id>/content/ui/` внутри GAME. Используйте прямые слеши и простые латинские имена. Переходы через `..` запрещены. На документ предусмотрены до 1024 узлов и 512 правил, на изображение — до 8 МиБ. В кэше документа до 128 изображений и градиентов. Размытие считывает уменьшенную область кадра, поэтому избегайте множества больших размытых панелей.

## 06. Панели Lua и ввод

`vgui.Register(name, definition, base)` создаёт класс, `vgui.Create(name, parent)` — экземпляр. Базовый `Init` вызывается автоматически. Не вызывайте его повторно. Для ребёнка используйте `parent:Add("DButton")`. Стиль вызовов похож на GMod, доступен API этой сборки.

| Класс | Основные операции |
|---|---|
| `Panel`, `DPanel` | `SetBounds`, `SetSize`, `Center`, `Paint(w,h)`, `Think`, `MoveTo(x,y,seconds,done)` |
| `DFrame` | `SetTitle`, `MakePopup(false)`, `RequestFocus`, `Close` |
| `DLabel`, `DButton` | `SetText`, `SetFont`, `SetTextColor`, у кнопки `DoClick` |
| `DCheckBox` | `SetChecked`, `GetChecked`, `OnChange(value)` |
| `DProgress` | `SetFraction(value)` в диапазоне от 0 до 1 |
| `DNumSlider` | `SetMinMax(min,max)`, `GetValue`, `SetValue`, `OnValueChanged(value)` |
| `DScrollPanel` | Укладывает видимые дочерние панели вертикально с учётом их высоты |
| `DDocument` | Панель HTML, создаваемая через `ui.LoadHTML` |

Сначала добавляйте элементы `Dock(TOP)`, `BOTTOM`, `LEFT` или `RIGHT`, затем `Dock(FILL)` для оставшегося места. `DockPadding(l,t,r,b)` задаёт отступы контейнера, `DockMargin(l,t,r,b)` — поля ребёнка.

В `Paint` доступны `ui.Rect(x,y,w,h,color)`, `ui.RoundedBox(radius,x,y,w,h,color)`, `ui.Font(size,weight)` и `ui.Text(text,font,x,y,color,ax,ay)`. Цвет задаётся таблицей `{r,g,b,a}`. Для центрирования текста задайте `ax=0.5` и `ay=0.5`. `ui.Time()` продолжает идти во время паузы.

`ui.Key(code)` переводит Esc и B в `back`, Enter, пробел и A в `accept`, стрелки и крестовину в `up` и `down`, Tab в `down`, левую кнопку мыши в `leftclick`. Для собственной навигации обрабатывайте `OnKeyCodePressed` и `OnMouseWheeled`. После обработанного действия возвращайте `false`, чтобы не запускать стандартную обработку второй раз.

## 07. Собственный режим

Удобный образец — `gamemodes/drill/`. Для своего режима создайте каталог `gamemodes/lab_survival/`. В примере ниже сервер и клиент наследуют кампанию. Общий идентификатор сообщений нужен следующей главе. Ресурсы родителя автоматически не копируются в режим.

~~~text
gamemodes/lab_survival/
  gamemode/
    config.lua
    shared.lua
    init.lua
    cl_init.lua
  content/
    lua/
      menu/
      vgui/
      autorun/
        client/
        server/
      entities/npc_lab_guard/init.lua
      weapons/weapon_lab/shared.lua
    ui/
    materials/
    models/
    sound/
~~~

### gamemode/config.lua

Верните обычную таблицу. Имена карт задаются без расширения BSP. Для проверки выберите карту, которая уже установлена в игре.

~~~lua
return {
    name = "Laboratory", name_ru = "Лаборатория",
    description = "Training area", description_ru = "Тренировочная зона",
    order = 12, coop = false,
    min_players = 1, default_players = 1, max_players = 1,
    all_maps = false,
    maps = {{map = "mallet_lab", title = "Lab", title_ru = "Лаборатория"}},
    news = {enabled = false}
}
~~~

### gamemode/shared.lua

~~~lua
DeriveGamemode("campaign")
GM.Name = "Лаборатория"
GM.Radio = "lab_survival_status"
~~~

### gamemode/init.lua и gamemode/cl_init.lua

Начните оба файла с одной и той же строки. Затем добавляйте логику соответствующей стороны.

~~~lua
include("shared.lua")
~~~

Перезапустите игру, откройте выбор режимов, выберите «Лаборатория» и создайте сессию. Убедитесь, что список содержит `mallet_lab`. Если список пуст, проверьте `maps/mallet_lab.bsp` и поле `all_maps`. Для всех доступных карт поставьте `all_maps = true`.

В `content/lua/menu/` храните оформление меню выбранного режима. В `content/lua/vgui/` размещайте панели уровня. Для общего класса NPC в режиме предусмотрена также папка `content/lua/npcs/`. Уникальные имена классов, окон, каналов и хуков уменьшают риск конфликтов при переключении режимов.

## 08. Передача данных из режима в HUD

В игре можно посмотреть полный цикл в `gamemodes/drill/gamemode/init.lua`, `cl_init.lua` и `content/lua/vgui/drill.lua`. Сервер рассчитывает состояние волны, клиент принимает сообщение и обновляет документ. Для простого HP из главы 1 отправлять своё сообщение не нужно. Здесь передадим число целей, которое знает сервер.

### Сервер · дополнение к init.lua

Вызовите `self:SendLabCount(player, count)` после изменения количества целей и при подключении игрока, которому нужно показать текущее значение. В многопользовательском режиме вызовите функцию для каждого нужного получателя.

~~~lua
local session = require("session")
function GM:SendLabCount(player, count)
    if not session.valid(player) then return end
    local value = math.max(0, math.floor(count))
    UTIL.SendLuaMessage(player, self.Radio, tostring(value))
end
~~~

### Клиент · дополнение к cl_init.lua

~~~lua
LabStatus = {count = 0}
function GM:ServerMessage(channel, payload)
    if channel ~= self.Radio then return end
    local count = tonumber(payload:match("^%d+$"))
    if count then LabStatus.count = count end
end
~~~

Если в режиме уже есть `GM:ServerMessage`, добавьте ветку для канала в действующий обработчик. Повторное определение метода заменит старое.

### Отрисовка · content/lua/vgui/lab.lua

Этот вариант оставляет штатный HUD видимым. Вызов `ui.Text` рисует строку поверх него.

~~~lua
hook.Add("HUDPaint", "LabSurvival.Count", function()
    if not LabStatus or enginevgui.IsGameUIVisible() then return end
    ui.Text("Целей " .. LabStatus.count, ui.Font(ui.Dp(22), 600),
        ui.Dp(24), ui.Dp(28), {240, 245, 245, 255})
end)
~~~

Для HTML используйте `doc:SetData({count = LabStatus.count})` при изменении числа и элемент `<span id="count"></span>`. Управление волнами и проверку победы оставляйте на сервере.

## 09. NPC и сценарии карты

В `lua/npcs/scp_infected.lua` определены `npc_scp_infected`, варианты `npc_scp_infected_classd` и `npc_scp_infected_staff`, два их варианта с суффиксом `_masked` и `npc_scp049`. Lua задаёт параметры и принимает решения. Навигацию, физические проверки, проигрывание анимаций и исполнение задач обеспечивает Source. У обычных NPC Half-Life 2 остаётся их исходный ИИ.

### Регистрация в режиме

Создайте `content/lua/entities/npc_lab_guard/init.lua` внутри режима. Загрузчик передаёт таблицу `ENT` и использует имя каталога как идентификатор класса.

~~~lua
ENT.Type = "ai"
ENT.Base = "npc_scp_infected_staff"
ENT.PrintName = "Охранник лаборатории"
ENT.StartHealth = 175
ENT.Damage = 16
ENT.RunSpeed = 225
ENT.MeleeRange = 80

function ENT:Initialize()
    self:SetName("lab_guard")
end

function ENT:OnTakeDamage(info)
    return info:GetDamage() * 0.8
end
~~~

### Регистрация из обычного серверного файла

Для общего класса поместите альтернативный пример в `lua/npcs/lab_staff.lua`. Можно использовать `scripted_ents.Register` или `npc.Register`. Не регистрируйте одно имя обоими способами.

~~~lua
local ENT = {
    Type = "ai", Base = "npc_scp_infected_staff_masked",
    PrintName = "Сотрудник", StartHealth = 130,
    WalkSpeed = 100, RunSpeed = 210,
    Recovery = 0.55, HitFraction = 0.42
}
scripted_ents.Register(ENT, "npc_lab_staff")
~~~

### Появление у точки из Mallet

Поставьте `info_target` с `targetname` равным `entry` на свободном месте. В серверную вкладку карты поместите код ниже. Он создаёт встроенного заражённого. Для использования первого примера замените имя класса на `npc_lab_guard` и запустите карту с режимом, в котором он зарегистрирован.

~~~lua
local session = require("session")
local id = "Lab.SpawnGuard"
local attempts = 0
hook.Add("Think", id, function()
    attempts = attempts + 1
    local point = gEntList.FindEntityByName(nil, "entry")
    if not session.valid(point) then
        if attempts >= 300 then
            hook.Remove("Think", id)
            print("[Lab] Missing info_target entry")
        end
        return
    end
    hook.Remove("Think", id)
    local guard = npc.Create("npc_scp_infected_staff",
        point:GetAbsOrigin(), QAngle(0, 90, 0))
    if not session.valid(guard) then print("[Lab] Spawn failed") end
end)
~~~

Хук снимается до создания, чтобы не порождать NPC каждый кадр. Предел 300 вызовов выбран только для этого примера. Если класс должен существовать уже при чтении объектов BSP, зарегистрируйте его заранее в каталоге NPC. Для проверки используйте `npc.Get(id)` и `npc.GetList()`.

### Настройка поведения

| Параметр или обработчик | Назначение |
|---|---|
| `Model`, `StartHealth` | Модель и начальное здоровье. Проверьте наличие анимаций у своей модели |
| `WalkSpeed`, `RunSpeed`, `MeleeRange` | Скорости в единицах Source за секунду и дальность начала атаки |
| `Damage`, `Recovery`, `HitFraction` | Урон, пауза в секундах и доля цикла анимации для проверки попадания |
| `Initialize`, `Think(time)`, `OnKilled(info)`, `OnRemove` | Создание, периодическое поведение, смерть и удаление |
| `OnTakeDamage(info)` | Верните число, чтобы изменить урон. Ноль отменяет урон |
| `SelectSchedule` | Выбор расписания. nil оставляет штатное решение |
| `ChooseTactic` | Тактики `npc.Tactic` включают Follow, Pursue, Search, Hold, Retreat, Patrol, Home |
| `PlanMovement` | Решение о движении. Поля плана включают `goal`, `run`, `tolerance` и `plan` |
| `PlanSquad` | Управление группой SCP-049. Приказы перечислены в `npc.Order` |

Последние три обработчика относятся к системе заражённых SCP. Для собственной логики начните с наследования близкого класса и измените один метод. Проверяйте её на карте с доступным маршрутом до цели.

## 10. Оружие режима

Создайте `gamemodes/lab_survival/content/lua/weapons/weapon_lab/shared.lua`. Пример использует модели, звуки и названия анимаций из установленного `weapon_drill`. При переносе на другую модель проверьте её последовательности.

~~~lua
SWEP.PrintName = "Lab P-19"
SWEP.Category = "Laboratory"
SWEP.ViewModel = "models/weapons/v_glock19.mdl"
SWEP.WorldModel = "models/weapons/tfa_ins2/w_glock19.mdl"
SWEP.HoldType = "pistol"
SWEP.ViewModelFOV = 54
SWEP.Slot = 1
SWEP.Primary = {
    Ammo = "Pistol", ClipSize = 16, ReserveAmmo = 64,
    Damage = 37, RPM = 420, Automatic = false,
    Recoil = 0.5, Spread = 0.008,
    Sound = "scp/imported/a98724bd039c8389.wav",
    EmptySound = "scp/imported/3132061a911cb5bd.wav"
}
SWEP.Animations = {
    Idle = "base_idle", Draw = "base_draw", Fire = "base_fire",
    Reload = "base_reload", FireLast = "base_firelast",
    ReloadEmpty = "base_reloadempty"
}
weapon.swep(SWEP)
~~~

В серверном `gamemode/init.lua` можно использовать следующий вариант для тренировочного режима. **Он заменяет инвентарь игрока** при появлении. Добавляйте вызовы в уже имеющиеся обработчики, если хотите сохранить другую логику появления.

~~~lua
local session = require("session")
function GM:LevelInit(map)
    UTIL.PrecacheOther("weapon_lab")
end
function GM:PlayerSpawnFinished(player)
    session.loadout(player, {"weapon_lab", "weapon_crowbar"}, {Pistol = 64})
    player:SelectItem("weapon_lab")
end
~~~

Проверьте выдачу, расход патронов, последний выстрел и перезарядку пустого магазина. Валидацию полей выполняет `lua/includes/modules/weapon_swep.lua`. Похожий на GMod синтаксис не гарантирует совместимость стороннего аддона с этой сборкой.

## 11. SourceUI в C++

### Выбор механизма

| Цель | Точка входа |
|---|---|
| Добавить отступы, навигацию и раскладку существующему классу | `SourceUI::Control<Base>`, `SourceUI::Widget`, `SourceUI::Rect` из `src/public/sourceui/window.h` |
| Создать интерактивный HTML-документ | `vgui::DocumentPanel` из `src/public/vgui_controls/DocumentPanel.h` |
| Нарисовать документ в существующем Paint | `SourceUI::Skin` из `src/public/sourceui/skin.h` |
| Подключить оформление к существующему экземпляру | `SourceUI::Attach(host, path, variant, replace)` и `SourceUI::Detach(host)` |
| Передать стандартную команду в Lua | `SourceUI::Open(id)`, `SourceUI::Paint(id, host)`, `SourceUI::Dispatch(kind, id, host)` |

### Интерактивная панель

Фрагмент создаёт документ из главы 4. Вызывайте его при создании окна. Передайте родителя и файловую систему игры. Сохраните указатель на время жизни панели.

~~~cpp
#include <vgui_controls/DocumentPanel.h>

vgui::DocumentPanel *CreateLabCard(vgui::Panel *parent, IFileSystem *fs)
{
    auto *doc = new vgui::DocumentPanel(parent, "LabCard");
    doc->SetBounds(0, 0, parent->GetWide(), parent->GetTall());
    if (!doc->LoadDocument(fs, "ui/lab/card.html")) {
        doc->MarkForDeletion();
        return nullptr;
    }
    doc->SetElement("#result", "text", "", "Ready");
    return doc;
}
~~~

В `OnThink` владельца обрабатывайте `doc->PollEvent(type, id, value)` до возврата false. Каждая переменная — `const char *`. Скопируйте нужные строки до следующего чтения. Обновляйте размер дочерней панели при изменении родителя. Для удаления из обработчика используйте `MarkForDeletion()` и прекратите чтение событий этой панели.

### Нативная отрисовка

Объявите `SourceUI::Skin skin;` полем класса. Вызывайте `skin.Load("ui/native/button.html", GetName())` перед рисованием. При успехе заполните CSS-переменные через `skin.Tint("--fill", color)`, `skin.Pixels("--edge-size", 2)` или `skin.Number("--alpha", 0.5f)` и вызовите `skin.Draw(this)`. Переменная влияет на оформление, только если её читает CSS. Слой не создаёт отдельный VPANEL. Оставляйте обработку ввода у владельца.

`Attach` с `replace=false` добавляет слой перед обычным `Paint`. При `replace=true` слой заменяет этот проход рисования. Дочерние панели и фоновый проход VGUI остаются отдельными. В HUD при регистрации элемента проверяется `ui/hud/<имя>.html`. Если документа нет, подключается `ui/native/hud.html` и сохраняется штатная отрисовка. Lua-замена `hud.<имя>` управляет видимостью всей исходной панели.

### Где менять штатное оформление

| Файлы в игре | Назначение |
|---|---|
| `ui/native/menu.css`, `news.css` | Фон главного меню и область новостей |
| `ui/native/frame.css`, `button.css` | Общие переходы и кнопки окон |
| `ui/native/loading.css` | Штатный серый фон `#1c1c1c`. Режим может установить собственный экран |
| `ui/native/gauge.css`, `hud.css` | Шкалы статуса и общий слой HUD |
| `ui/modes.html`, `ui/modes.css` | Выбор режима |
| `gamemodes/breach/content/ui/overlay.css` | Ожидание игроков и объявление роли |
| `gamemodes/coop/content/ui/ticks.html` | Демонстрационная шкала кооператива |
| `gamemodes/drill/content/ui/hud.html`, `hud.css` | Боевой HUD учебного режима |

SourceUI работает поверх VGUI и активного MaterialSystem. В этой сборке используется DX11. Библиотека сохраняет нативные контроллеры, локализацию, команды и специальные операции рисования. Для изменения одного режима используйте его каталог, чтобы остальные режимы сохранили штатный вид.

### Сборка SDK

1. Для изменения движка документа соберите `src/vgui2/vgui_controls/vgui_controls_win64.vcxproj` в Release x64.
2. Перелинкуйте `src/game/client/client_win64_hl2.vcxproj` и `src/game/gamepadui/gamepadui_win64_hl2.vcxproj`. Обе DLL используют статическую библиотеку контролов.
3. При закрытой игре установите согласованные `client.dll` и `gamepadui.dll` в `scp/bin/x64/` относительно каталога игры. Синхронизируйте изменённые файлы `game/scp/` SDK с каталогом мода. Для изменения одного CSS пересборка DLL не нужна.
4. Для изменений редактора соберите `src/mallet/mallet_win64.vcxproj`. В каталоге `bin/` рядом с редактором должны находиться `Mallet.exe` и `mallet.vpk` одной сборки.

Реализация разметки и отрисовки расположена в `src/vgui2/vgui_controls/Document*.inl` и `DocumentImages.cpp`. Связь DLL и Lua проходит через `src/game/client/scripted_controls/source_windows.inl`, `lua/includes/extensions/windows.lua` и `document.lua`. При переносе в другой мод проверьте интерфейсы `SourceWindows001` и `SourceMenu001`. Компоненты редактора находятся в `src/mallet/mapui.inl` и `publish.inl`.

## 12. Если что-то не работает

| Симптом | Что проверить |
|---|---|
| Открывается штатный диалог | Проверьте id и состояние Lua. Найдите в консоли `[SourceUI]`. При ошибке создания игра может вернуться к штатному окну |
| Замена перестала действовать | Проверьте смену режима и другие вызовы `ui.Replace` с тем же id. Последняя регистрация на том же уровне приоритета заменяет предыдущую |
| HUD не виден | Выведите `ui.GetHUDElements()` на клиенте. Замена получает видимость исходного элемента. Проверьте `HUDShouldDraw`, `cl_scp_statushud` и состояние игрока |
| Панель видна, клика нет | Проверьте ввод родителя, перекрывающие узлы и `pointer-events:none` на декоративных подписях. У HUD, loading и news ввод отключён |
| `Cannot load UI document` | Проверьте каталог, регистр имён, ссылку на CSS, размер файла, закрытие тегов и уникальность id |
| Значение поля не меняется | Для `input` используйте `SetValue` и `GetValue`. Для подписи — `SetText` |
| Текст не прокручивается | Ограничьте высоту, задайте `overflow-y:auto`, сравните `lines` и `scrollMax`. При нулевом максимуме прокрутка не нужна |
| HTML появился без картинки | Проверьте файл относительно HTML, размер, расширение и `viewBox` у SVG. Mallet не переносит произвольные изображения вместе с тремя вкладками |
| `[Mallet] Client script changed or missing` | Откройте исходник рядом с VMF и опубликуйте его заново. Не редактируйте файл подтверждения вручную |
| Mallet не проверяет Lua | Убедитесь, что в каталоге мода есть `bin/x64/lua51.dll` и редактор открыл нужную игру |
| NPC не появился | Проверьте серверную регистрацию, `targetname`, место для корпуса и журнал. При отсутствии движения проверьте маршрут и граф навигации |
| Режим есть, но оружие не выдаётся | Сверьте имя папки класса с `PrecacheOther` и выдачей. Проверьте вызов `weapon.swep(SWEP)` и события появления игрока |

### Короткая проверка перед выпуском карты

1. Запустите карту через F5. Проверьте консоль клиента и сервера по отдельности.
2. Проверьте окно мышью, клавиатурой и геймпадом. Откройте его повторно после закрытия.
3. Проверьте интерфейс в 1024×640 и 1920×1080, длинные русские строки, паузу и смену разрешения.
4. Перейдите на другую карту. Убедитесь, что замена карты не осталась активной.
5. Если режим сетевой, проверьте подключение отдельного клиента с установленными ресурсами. Одиночный запуск не проверяет доставку файлов.

В SDK есть локальная проверка публикации `Mallet.exe --check-ui "<каталог результатов>"`. Она создаёт тестовый проект внутри указанного каталога и записывает `check.txt`. Используйте отдельную папку. Проверка охватывает редакторы, загрузку файлов, подключение CSS, повторную публикацию, удаление устаревших ресурсов, пути и ошибки входных данных. Отрисовку игрового кадра проверяйте в самой игре.
