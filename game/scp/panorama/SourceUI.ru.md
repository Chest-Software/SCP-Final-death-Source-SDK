# Где редактировать меню SCP

Игра читает **JavaScript с диска** при создании `main` и `pause`. Для быстрой правки откройте нужный `.js` в этой папке, сохраните в UTF-8 и перезапустите игру. DLL и Node.js для этого пересобирать или устанавливать не нужно.

| Файл | Назначение |
| --- | --- |
| `scripts/sourceui/menu.txt` | Порядок подключений, путь от `panorama/`, один JS на строку |
| `scripts/pages/main-menu/base-menu.js` | Пункты главного меню |
| `scripts/pages/main-menu/pause-menu.js` | Пункты паузы |
| `scripts/pages/main-menu/play/play-menu.js` | Действия на странице Play |
| `scripts/pages/main-menu/menu-manager.js` | Загрузка страниц и Back |
| `scripts/common/dev.js` | Создание кнопок и подписей |
| `styles/sourceui.css` | Стили, которые читает игра |
| `scripts/sourceui/layouts.js` | Подготовленные XML-шаблоны и словарь |
| `../lua/menu/sourceui_panorama.lua` | Переходы к диалогам SCP, данные режимов |

Пример проверки: в `base-menu.js` замените значение `headline: '#MainMenu_Navigation_Play'` на `headline: 'Играть'`. После перезапуска изменится первая подпись. Для возврата восстановите токен.

Постоянные правки вносите в `.ts`, `layout/*.xml` и `.scss`: повторная сборка ресурсов перезапишет производные JS и CSS. Команды описаны в `src/public/sourceui/Panorama.ru.md` SDK. Используйте только доверенный код. При синтаксической ошибке проверьте `console.log` и верните последнюю рабочую версию файла.
