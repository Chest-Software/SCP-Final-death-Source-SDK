# Интерфейс Mallet

Запусти `Designer.cmd` для главного окна. Другие формы открывай через Ctrl+O или перетащи файл .ui на Designer.cmd. В Designer нажми Ctrl+R для предпросмотра и Ctrl+S для сохранения. Закрой Mallet и собери `src\mallet.sln` в Visual Studio (Release | win64). Обновится `game\bin\Mallet.exe`.

| Файл | Что редактировать |
| --- | --- |
| MainWindow.ui | Панели, кнопки, дерево файлов, список объектов, инспектор, журнал, области видов и Lua |
| CompilerDialog.ui | Настройки компилятора, профили, команды |
| MaterialBrowser.ui | Поиск, сетка текстур и страницы |
| ModelBrowser.ui | Список моделей, область предпросмотра и ползунки |
| StairsDialog.ui | Параметры лестницы |
| OpeningDialog.ui | Параметры двери и окна |

В MainWindow.ui находи панели по имени в инспекторе объектов. Вверху находится header с вкладками, слева sidebar, справа inspector, снизу quick и toolStrip. Область pinnedPrefabs с компоновкой pinnedLayout заполняется закреплёнными префабами при запуске. Переключай страницы viewControls для обычной панели, UV и прогулки. В stack находятся проекции, перспектива, Lua и игра.

Можно менять текст, отступы и порядок кнопок в компоновке. Сохраняй имена objectName, типы используемых элементов, порядок страниц и вариантов списков. Оставь компоновки xyLayout, xzLayout, yzLayout, perspectiveLayout, luaEditorLayout, gameClientLayout и viewportLayout. Их заполняет C++ при запуске. Иконки, тема, меню, строка состояния, динамические значения и обработчики задаются в коде. Для новых действий потребуется обработчик.

В mallet.vpc для файлов .ui задан шаг сборки Qt UIC. Укажи QTDIR для Qt 6.8.3 с bin\uic.exe и bin\designer.exe. Также поддерживаются локальные инструменты в %LOCALAPPDATA%\Mallet\QtTools-6.8.3\PySide6 и PATH. Файлы obj\Release\ui\ui_*.h создаются автоматически, редактируй исходные .ui.