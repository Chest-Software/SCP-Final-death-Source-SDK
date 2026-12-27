# Главное меню Panorama в SourceUI

`vgui::DocumentPanel::LoadDocument` выбирает режим по расширению `.xml`. В Lua доступны `ui.LoadPanorama(path, parent)` и `ui.ReplacePanorama(id, path, init)`. Оба используют обычный DDocument. Работают `GetElementById`, `SetText`, `SetStyle`, `ToggleClass`, `On` и другие методы из [DocumentPanel](DocumentPanel.md).

## Меню P2:CE в SourceUI

`lua/menu/sourceui_panorama.lua` включает замены `main` и `pause`. Уберите этот файл из `lua/menu` и перезапустите игру, чтобы вернуть стандартное меню. В каталоге `panorama/` рядом с `gameinfo.txt` находятся открытые [исходники Strata Source](https://github.com/StrataSource/p2ce-panorama-ui/tree/76ca3708a5211cc5ce60d93f2f31c9843901c3ab) с лицензией. Шрифты, изображения, звук и видео P2:CE не поставляются.

### Где менять код в установленной игре

Пути относительно `scpfd/scp/panorama`. В `scripts/sourceui/menu.txt` указан порядок загрузки JS. Например, `scripts/pages/main-menu/base-menu.js` создаёт кнопки, `menu-manager.js` ведёт стек страниц, `pause-menu.js` управляет паузой, `play/play-menu.js` — выбором игры. Изменения JS и `styles/sourceui.css` действуют при следующем создании документа, в том числе после перезапуска игры. Пересборка DLL для них не нужна. Файлы `scripts/sourceui/layouts.js` и `start.js` содержат подготовленные шаблоны, тексты и запуск. Скрипты берутся из `MOD`, пути с `..`, сетевые URL и произвольные расширения запрещены. Устанавливайте только доверенные скрипты.

При создании документа SourceUI открывает контекст Windows JsRT (Chakra). `MenuManager.onLoaded()` выбирает вложенную разметку, `BaseMenu.onLoad()` или `PauseMenu.onLoad()` отправляет события `MainMenuAddButton`, `constructMenuButton()` строит панели. DocumentPanel получает дерево, рассчитывает стили и рисует его. При изменении страницы или диалога дерево обновляется, контекст сохраняется. `doc:OnPanoramaLayout()` вызывается после смены дерева. Получайте ссылки на элементы и регистрируйте обработчики текущей страницы заново. При ошибке инициализации остаётся штатное меню.

`doc:OnPanoramaAction(request,node)` связывает запросы с окнами SCP. Play открывает `play-menu.xml`, а Singleplayer — создание сессии. Multiplayer отключён в исходном XML. На странице Addons шаблон `AddonEntrySnippet` показывает локальные режимы; во время паузы выбор отключён. Settings открывает категории Input, Audio и Video, которые ведут на соответствующие вкладки SCP. В паузе есть возврат в игру, сохранение/загрузка и окно выбора выхода. Сами операции сохранения, загрузки и подтверждения выхода остаются в штатных окнах SCP. Для настроек, дополнений и сохранений используется XML с адаптерами SCP в `pages.ts`, без оригинальных игровых API. Возврат со страницы — кнопка Back или Esc, когда документ имеет фокус.

Нет полной реализации Steam, Workshop, кампаний, таймеров, анимаций, видео и звука. Вместо видео используется `ui/panorama/corridor.jpg` из скриншота SCP. Заголовок задаёт Lua. Оригинальная локализация меню английская.

### Пересборка главного меню

Для изменений исходных TS, XML и SCSS в каталоге SDK `src/public/sourceui/panorama/` выполните `npm ci --ignore-scripts`, `npm test`, `npm run build` (Node 22). По умолчанию источники и результат находятся в `game/scp/panorama/` SDK. Для сборки прямо в каталоге установленной игры укажите свой путь к папке `panorama`. Пример команды для установки на диске D — `npm run build -- "D:\Games\scpfd\scp\panorama"`. Команда перезаписывает подготовленные JS и CSS. Переносите постоянные изменения в TS и SCSS перед повторной сборкой. Node не нужен при запуске игры.

В `DocumentP2CE.generated.inl` попадает только реализация API из `runtime.ts` и `pages.ts`. После правок этой части пересоберите `vgui_controls`, затем `client` и `gamepadui` в Release x64 и обновите DLL в `scpfd/scp/bin/x64`.

## Отдельный пример с Frame

Сначала отключите `sourceui_panorama.lua`. В каталоге `scpfd/scp` скопируйте `lua/sourceui/panorama.lua` в `lua/menu/panorama.lua` и перезапустите игру. Для возврата штатного меню удалите копию и перезапустите игру. Пример заменяет только `main`, меню паузы остаётся прежним. В SDK те же ресурсы находятся в `game/scp`.

* `ui/panorama/layout/mainmenu.xml` — корневая панель и подключение CSS.
* `ui/panorama/layout/actions.xml` — вложенный `Frame` с четырьмя действиями.
* `ui/panorama/styles/mainmenu.css` — оформление.

Проверка: при наведении меняются цвет фона и текста. Нажатие на надпись «Играть» открывает создание сессии. Остальные кнопки открывают выбор режима, настройки и подтверждение выхода.

## Свои действия

Вместо регистрации из примера можно установить собственный обработчик:

```lua
ui.ReplacePanorama("main", "ui/panorama/layout/mainmenu.xml", function(doc)
    function doc:OnPanoramaEvent(node, kind, source)
        if kind == "click" and node.id == "Play" then
            ui.Open("modes")
            return true
        end
    end
end)
```

Обработчик вызывается для `onactivate`, `onmouseover`, `onmouseout` с событиями `click`, `mouseenter`, `mouseleave`. `source` — строка атрибута после декодирования XML. Возврат `true` отменяет встроенное действие. Обычные `doc:On` продолжают вызываться. Для кнопок без атрибутов действий используйте `doc:On("#Play","click",fn)`.

Для `onactivate` распознаётся первая команда до `;`: `MainMenu.OnPlayButtonPressed()` → `session`, `MainMenu.OnQuitButtonPressed()` → `quit`, `MainMenu.OnSettingsButtonPressed()` или `MainMenu.NavigateToTab('JsSettings', …)` → `options`, `MainMenu.OnModesButtonPressed()` → `modes`, `$.DispatchEvent('CSGOMainMenuResumeGame')` → `resume`. Остальные команды игнорируются. JavaScript и TypeScript не исполняются.

## Формат обычных XML без предварительной сборки

Ориентиры: восстановленные [XML](https://github.com/SteamDatabase/GameTracking-CS2/blob/master/game/csgo/pak01_dir/panorama/layout/mainmenu.xml) и [CSS](https://github.com/SteamDatabase/GameTracking-CS2/blob/master/game/csgo/pak01_dir/panorama/styles/mainmenu.css) меню CS2.

* UTF-8, `<root>`, `<styles><include src="…"/></styles>`, `Panel`, `Label text`, `Image src`, `Button`, `TextButton`, `RadioButton group`, `ToggleButton`, `Frame src`. Неизвестные панели работают как контейнеры. Для радио и переключателей есть `:selected` и `:checked`. Поддержаны `visible`, `enabled`, `hittest`, `hittestchildren` со значением `false`. Используйте уникальные id: при повторении исходный id в Lua указывает на первый узел.
* Пути относительно XML или через `file://{resources}/` и `s2r://panorama/`. Корень ресурсов — папка над `layout/` или каталог главного документа. `.vxml`, `.vcss`, `.vsvg`, `.vpng` в ссылках заменяются на `.xml`, `.css`, `.svg`, `.png`. Нужны обычные исходные файлы в разрешённых папках `ui/` или `gamemodes/<режим>/content/ui/`. Отсутствующий обязательный CSS или Frame прерывает загрузку.
* По умолчанию панели накладываются. Есть `flow-children: down` и `right`, `fill-parent(1)` вдоль потока, `horizontal-align`, `vertical-align`, `position: x y z` (учитываются x и y), `visibility: collapse`, простые `@define` для целого значения, `transition-duration` и `transition-timing-function`. Размеры блоков лучше указывать явно. В SourceUI `px` — пиксели экрана, `dp` масштабируются. Вложенные документы используют общие стили и id.
* Лимиты: 256 КиБ на текстовый файл, суммарно 512 КиБ разметки и 512 КиБ CSS, 1024 узла, 512 селекторов, восемь уровней Frame. Применяются ограничения CSS и изображений DocumentPanel.
* `scripts` и `snippets` пропускаются. Нет чтения VPK и бинарных ресурсов, автоматической локализации `#токенов`, игровых API CS2, сцен, частиц и полного набора стилей Panorama. Для переноса большого меню потребуется адаптировать ресурсы, размеры и поведение. Пример показывает поддерживаемое подмножество.
