# DocumentPanel для Source VGUI

Нативная панель на C++ подключена к vgui_controls.lib и клиенту SCP: Final Death. Разметка, раскладка, переходы и ввод реализованы в SDK. Новых внешних библиотек нет. Вызовы ISurface проходят через существующий MaterialSystem и активный рендер игры. В этой сборке работает DX11. Интерфейсы vgui2.dll, vguimatsurface.dll и стандартный класс Panel сохранены.

[Полное руководство и примеры для Mallet](Guide.ru.md)

## Что редактировать

Пути отсчитываются от scpfd/scp. Сохраните файлы в UTF-8. Для проверки изменений вновь откройте окно. При изменении Lua перезапустите соответствующее меню или карту.

| Экран | HTML и CSS | Поведение |
| --- | --- | --- |
| Пример замены выбора режима (по умолчанию окно на C++) | `ui/modes.html`, `ui/modes.css` | `lua/sourceui/modes.lua` |
| Учебная тревога | `gamemodes/drill/content/ui/hud.html`, `hud.css` в той же папке | `gamemodes/drill/content/lua/vgui/drill.lua` |

Документ загружается при создании панели. Изменения данных приходят от Lua, повторное чтение файлов на каждом кадре не требуется. Окна меню и HUD используют собственные состояния Lua. Для меню положите скрипт в `lua/menu/`, для HUD в `lua/vgui/` или соответствующую папку режима.

## Пример замены меню выбора режима

Сохраните разметку в `ui/example.html`.

~~~html
<!DOCTYPE html>
<html>
<head><link rel="stylesheet" href="example.css"></head>
<body>
    <main>
        <div id="title">Режим</div>
        <button id="start">Учебная тревога</button>
        <button id="back">Назад</button>
    </main>
</body>
</html>
~~~

Стили для `ui/example.css`

~~~css
body { display: flex; align-items: center; justify-content: center; background: #0c1216fa; }
main { width: 440dp; height: 228dp; gap: 14dp; padding: 16dp; animation: fade-in 180ms; }
#title { height: 52dp; font-size: 26dp; font-weight: 600; }
button {
    height: 54dp;
    background: #1e2d32;
    border-radius: 12dp;
    transition: all 160ms ease-out;
}
button:hover, button:focus { background: #344e4d; color: #80e5c8; transform: translateY(-2dp); }
~~~

Поведение для `lua/menu/example.lua`

~~~lua
ui.ReplaceHTML("modes", "ui/example.html", function(doc)
    doc:QuerySelector("#title"):SetText("Сейчас выбран " .. ui.GetMode())
    doc:On("#start", "click", function(button, event)
        if ui.SelectMode("drill") then doc:Close() end
    end)
    doc:GetElementById("back"):AddEventListener("click", function()
        doc:Close()
    end)
end)
~~~

Это самостоятельный пример. Для возврата штатного меню уберите пример и перезапустите игру. `ui.Restore("modes")` удаляет текущую замену. При нескольких заменах в одной области последняя перезаписывает предыдущую.

## HUD и данные

Для собственной панели в HUD создайте `ui/vitals.html` с узлом `<span id="hp"></span>` внутри body и добавьте клиентский скрипт. В примере значение хранится в Lua и рисуется только после изменения.

~~~lua
local health = 100
function SetExampleHealth(value)
    health = value
end

ui.ReplaceHTML("hud.CHudSCPStatus", "ui/vitals.html", function(doc)
    local hp = assert(doc:GetElementById("hp"))
    local previous
    function doc:Think()
        if previous == health then return end
        previous = health
        hp:SetText("HP " .. health)
        hp:ToggleClass("low", health <= 25)
    end
end)
~~~

Вызывайте `SetExampleHealth` из собственного обработчика данных на клиенте. В режиме drill значения обновляются через GM:ServerMessage, патроны читаются у активного оружия. `doc:SetData({hp=75, timer="00:16"})` передаёт текст сразу нескольким узлам по id. Текст остаётся текстом, вложенная разметка при этом не исполняется.

## Интерфейс Lua

* `ui.LoadHTML(path, parent)` возвращает DDocument либо nil и строку ошибки. Без родителя панель занимает экран. Для встроенной панели можно установить `doc.autoSize=false` и задать SetBounds вручную. Для отдельного диалога вызовите MakePopup(false) и RequestFocus.
* `ui.ReplaceHTML(id, path, init)` создаёт документ через реестр окон. Для HUD используйте имена из `ui.GetHUDElements()`. Для loading и news поддерживаются и HTML без ввода, и функции рисования.
* `doc:QuerySelector(selector)`, `doc:GetElementById(id)` возвращают первый совпавший элемент. Для обработчиков и долговременных ссылок задайте уникальный id. Используйте латинские буквы, цифры, дефисы и подчёркивания.
* `doc:CreateElement("button","row1","#list")`, `node:AppendChild("span","caption")`, `node:Remove()` меняют дерево. Удаление узла удаляет потомков.
* `SetText/GetText`, `SetValue/GetValue`, `SetStyle/GetStyle`, `SetAttribute/GetAttribute`, `AddClass/RemoveClass/ToggleClass`, `Focus`, `Click`. Пустое значение SetStyle снимает индивидуальное переопределение. Чтобы снять disabled, передайте пустую строку.
* `node:On(event,fn)` и `node:AddEventListener(event,fn)` принимают функцию с аргументами node и event. Доступны click, mouseenter, mouseleave, mousedown, mouseup, focus, blur, input, submit, scroll. В event есть type, target, value. События поступают в очередном OnThink. В своём документе переопределяйте Think, чтобы сохранить обработку очереди.
* Для обычного Lua Paint доступны `ui.Scale()`, `ui.Dp(20)` и `ui.RoundedBox(radius,x,y,w,h,{r,g,b,a})`.

## Поддерживаемая разметка

Реализовано подмножество HTML и CSS для игровых интерфейсов. Пишите теги и свойства строчными буквами, атрибуты в кавычках. Используйте отдельные узлы для текста. Работают body, контейнеры, button и однострочный input с вводом в конец строки и Backspace. Доступны локальный link rel="stylesheet", style в head и атрибут style. Поддерживаются только пути ui/… и gamemodes/имя/content/ui/… внутри GAME. Файлы до 256 КиБ, до 1024 узлов и 512 правил. Скрипты в разметке и сетевые загрузки отсутствуют.

* Масштаб dp равен меньшему из ширины панели / 1280 и высоты / 720 в пределах 0,45–4. px остаются физическими пикселями. Поддерживаются %, vw, vh. Учитывается изменение размеров панели. Старые пиксельные координаты произвольных окон VGUI автоматически не пересчитываются.
* Селекторы по тегу, id, классу, потомку, через запятую и состояния :hover, :active, :focus, :disabled. Если над кнопкой находится дочерняя надпись с id, используйте для надписи pointer-events: none.
* Контейнеры располагают детей колонкой. display: flex задаёт строку, flex-direction: column возвращает колонку. Поддержаны gap, padding, flex и flex-grow, align-items, align-self, justify-content, display: none, position: absolute с left/top/right/bottom. Размеры включают отступы и границы. Задавайте высоту секций явно. Длинные строки переносятся. Для отключения используйте white-space: nowrap. Для прокрутки ограничьте высоту и задайте overflow-y: auto. Через GetMetric доступны width, height, left, top, lines, scrollTop и scrollMax. SetScrollTop принимает пиксели.
* Цвета в #RGB, #RGBA, #RRGGBB, #RRGGBBAA, rgb(), rgba(). Поддержаны color, background-color, background для сплошного цвета, font-size, font-weight, text-align, border, border-color, border-width, border-radius, opacity. Мягкая тень box-shadow задаётся четырьмя значениями, например 0 4dp 8dp #00000060. По умолчанию используется Segoe UI, доступен font-family: Arial.
* transition: all 160ms ease-out анимирует цвет фона, границы и текста, радиус, прозрачность и transform: translateY(...). Доступны linear, ease, ease-in и ease-out. Для появления используйте animation: fade-in 180ms. Для анимаций также доступны translateX и @keyframes с ограниченным набором свойств.
* Поддерживаются CSS-переменные, var(), calc(), min(), max(), clamp(), @media, display: grid, fr и repeat(). Градиенты задаются через linear-gradient() и radial-gradient(). Для фонового размытия доступен backdrop-filter: blur(8dp).
* В Windows доступны локальные PNG, JPEG, BMP и SVG до 8 МиБ. Путь src считается от HTML. Для сохранения пропорций задайте object-fit: contain. Примеры и ограничения приведены в главе 5 руководства.

## Подключение из C++

~~~cpp
#include <vgui_controls/DocumentPanel.h>
auto *doc = new vgui::DocumentPanel(parent, "Inventory");
doc->SetBounds(0, 0, width, height);
if (doc->LoadDocument(filesystem, "ui/example.html"))
    doc->SetElement("#title", "text", "", "Inventory");
~~~

Для нативных обработчиков читайте PollEvent(type,id,value) в OnThink до возврата false. Строки действительны до следующего чтения. Отрисовка углов доступна через vgui::DocumentPanel::RoundedBox. Реализация включена из vgui2/vgui_controls/Panel.cpp, публичное объявление в public/vgui_controls/DocumentPanel.h. Собирайте vgui_controls_win64.vcxproj перед client_win64_hl2.vcxproj и gamepadui_win64_hl2.vcxproj в Release x64. Проверены существующие проекты VS 2026 с отключённой проверкой CRC VPC. Перегенерация VPC и другие платформы не проверены.
