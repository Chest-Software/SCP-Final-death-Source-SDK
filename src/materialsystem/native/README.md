# Стенд MaterialSystem для DX11

Рабочий каталог для команд — корень `dx11-test`. Нужны MSVC x64, CMake, Python 3 и собранная `native-runtime/bin/x64/shaderapidx11.dll`. В PowerShell с CMake в PATH выполнить

```powershell
cmake -S SDK/src/materialsystem/native -B native-build/stage2 -G "Visual Studio 18 2026" -A x64
cmake --build native-build/stage2 --config Release
ctest --test-dir native-build/stage2 -C Release -V
```

Стенд загружает собственную DLL из каталога рядом с `material_probe.exe`. Установки в игру нет. Нереализованные методы печатают имя и останавливают процесс. Вызовы пока рассчитаны на один поток и одно окно.

## Проверенный путь

1. Через CreateInterface получаем VMaterialSystem082. Проверяем обе формы Init, включая подключение через IAppSystem и отказ при неизвестном имени рендера.
2. Запрашиваем ShaderDeviceMgr001, ShaderDevice001, ShaderApi030 и MaterialSystemHardwareConfig012 из shaderapidx11. Создаём скрытое окно и аппаратный IMatRenderContext.
3. Меняем viewport, очищаем буфер, читаем пиксель через ReadPixels и вызываем Present. Проверяем RGB (31, 79, 181) в 320×240 и (197, 79, 181) в 480×320.
4. Читаем `console/startup_loading` и `brick/brickwall026f` через KeyValues, передаём базовые VTF в TexImageFromVTF. Проверяем создание ресурса, флаг прозрачности, размеры, поиск по имени, перечисление и кэш после изменения размера окна. Проверка IsTextureResident подтверждает наличие ресурса. Содержимое загруженных mip-уровней ещё предстоит проверить при отрисовке.
5. Закрываем сессию, освобождаем текстуры до остановки устройства и повторяем полный цикл. Проверяем отсутствие загруженной shaderapidx9.dll.

## Материалы dm_lockdown

Второй тест `materialsystem_lockdown` читает список материалов граней из BSP v20 через `map_probe.py`. В Python разбираются только имена и число граней. Сам стенд загружает `filesystem_stdio.dll`, монтирует пакеты HL2 и BSP и передаёт интерфейс файловой системы в MaterialSystem. Для чтения через IFileSystem используются Open, Size, Read и Close. Буфер выделяет и освобождает одна DLL. Вариант с передачей CUtlBuffer в ReadFile завершился с 0xC0000374.

В этой сборке 322 материала на 6 559 гранях. У 283 материалов из BSP тип Patch. Вложенные include разворачиваются с проверкой цикла и предельной глубиной 32. Для каждой поверхности создаётся отдельное дерево параметров. Тест сравнивает параметр окружения у tilefloor001b из VPK и у его варианта в BSP. Проверены базовые текстуры, не вся цепочка отрисовки.

## Ограничения

`interfaces.py` генерирует диагностические реализации по публичным заголовкам SDK в каталоге сборки. Порядок методов определяет компилятор. Для каждого нового метода нужен override с проверкой на стенде. Native DX11 получает явный render snapshot при Bind/BindLightmap; этот режим не вызывает закрытый DrawMesh stock-материала. Проверка повторных draw ranges сохраняет snapshot между диапазонами.

Поддержаны распакованные файлы и чтение через IFileSystem на стенде. Сама игра ещё не подключена. Загружается одна статическая двумерная базовая текстура на материал. Для меню и карты нужны привязка параметров, прокси, стандартные текстуры, шрифты, lightmap, проходы шейдеров и синхронизация очереди. Наличие имени PBR в тесте означает только чтение VMT.

## Сборка чистого Windows checkout без заранее собранных tier1/mathlib

Нужны Visual Studio с C++ x64, Windows SDK с FXC, CMake и Python 3. Для
генератора Visual Studio 18 2026 нужен CMake 4.2 или новее. Используется
конфигурация Release с /MT; не смешивайте её с Debug-библиотеками.

Положите совместимые официальные Windows x64 библиотеки Valve
tier0.lib, vstdlib.lib, vtf.lib и bitmap.lib в отдельную папку.
Семейство этих заголовков и библиотек соответствует Valve Source SDK 2013,
коммит b2705ba55b3b802b86ef2b2dbf97939c9d4fb685. CMake собирает tier1 и
mathlib из исходников этого checkout, если в папке не указаны совместимые
готовые архивы. Исходная установка игры и её системные DLL не заменяются.

Из корня SDK в PowerShell (укажите реальные пути):

~~~powershell
$build = 'C:\path\to\dx11-build'
$runtime = 'C:\path\to\scpfd'
$libs = 'C:\path\to\valve-sdk-x64-libs'
$python = 'C:\path\to\python.exe'
cmake -S src/materialsystem/native -B $build -G "Visual Studio 18 2026" -A x64 -DSCP_SDK_LIBRARY_DIR="$libs" -DPython3_EXECUTABLE="$python" -DDX11_RUNTIME="$runtime/bin/x64"
cmake --build $build --config Release
ctest --test-dir $build -C Release --output-on-failure
~~~

Проверка двух диапазонов после одной привязки материала работает в том же
material_probe: она требует, чтобы оба раздельных участка отрисовались, а
промежуток сохранил цвет очистки.

## Проверка запуска игры

~~~powershell
& $python src/materialsystem/native/engine_probe.py --runtime $runtime --build-dir $build --map dm_lockdown --timeout 90
~~~

Для сравнения с установленным бэкендом добавьте --baseline. Флаг
--prepare-only только создаёт копию; он не открывает игру. Пробник не
запускает второй экземпляр при открытом окне Source-игры, не меняет
обычную установку, складывает report.json, консоль и трассу в отдельную
папку запуска. В отчёте указаны фактически загруженные пути DLL и их
SHA-256. Остановка по таймеру или успешный стенд сами по себе не
доказывают загрузку карты или работающий ввод. Проверяйте отдельно
видимый игровой кадр, движение, обзор и выстрел.

Схема крупных этапов и точная проверка готовности игры: [DX11_GAMEPLAY_READINESS.md](DX11_GAMEPLAY_READINESS.md).

### Choose the ShaderAPI source when building the pair

The sibling renderer is the portable default. To build MaterialSystem with another explicitly selected ShaderAPI checkout, add the following argument to the same configure command:

~~~powershell
-DSCP_DX11_SHADERAPI_SOURCE_DIR="C:/path/to/source/src/materialsystem/shaderapidx11"
~~~

The supported layout includes the selected renderer's sdk_windows.cmake and matching public interfaces at ../../public. CMake prints the selected path and refuses to pair mismatching checked headers. The regression probe uses the generated sibling ShaderAPI DLL, then checks the production loader and public interface forwarding before its rendering tests. Keep the two matching DLLs together in isolated testing; this build switch is not gameplay certification.

### Isolation from standard releases

The experimental native MaterialSystem and its paired build are CMake-only. Standard VPC projects still build the standalone ShaderAPI, without depending on the experimental MaterialSystem. See [build streams](../../devtools/SCP_BUILD_LAYOUT.md).
