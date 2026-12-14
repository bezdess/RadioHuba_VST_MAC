# Radio Huba 1.1.4 — Glinki Audio

VST3-плагин интернет-радио для DAW (REAPER и другие хосты с поддержкой VST3).
Подключается к открытой мировой базе [Radio Browser](https://www.radio-browser.info/)
(~53 500 станций, 226 стран), позволяет выбрать станцию по жанру, стране
или поиску, либо взять случайную станцию кнопкой RANDOM, и воспроизводит её прямо на дорожке в проекте.

Окно по умолчанию: **1040×780** (в 1,3 раза больше исходного макета 800×600).
Окно **свободно тянется по ширине и высоте независимо** (от 800×600 до 3840×2160,
без фиксированных пропорций): лишняя высота даёт больше строк списка станций,
лишняя ширина — шире список и колонку плеера и больше жанров в полосе;
масштаб шрифтов и контролов растёт мягко. Размер сохраняется в проекте хоста. Один параметр автоматизации: **Volume** (−60…+6 дБ).

## Установка (Windows x64)

1. Скопируйте папку `Radio Huba (Glinki Audio).vst3` целиком в:

       C:\Program Files\Common Files\VST3\

   Либо в каталог VST3, указанный в настройках REAPER
   (`Options → Preferences → Plug-ins → VST`).

   Если раньше стоял `FM Radio.vst3`, удалите его: идентификатор плагина
   (FUID) тот же, а имя бандла новое — два файла в папке VST3 дадут дубликат
   в списке.

2. В REAPER нажмите *Clear cache / re-scan* (или перезапустите REAPER).
3. Найдите плагин: **Radio Huba (Glinki Audio)** / производитель **Glinki Audio**.
4. Добавьте его на **пустую дорожку** как FX (эффект) или как инструмент
   (это генератор/инструмент, который сам выдаёт стерео). Отдельный
   аудиовход не нужен — просто поставьте трек на Play, и радио зазвучит.

Системные библиотеки вроде `vcruntime140.dll` не требуются: рантайм
скомпилирован статически. Нужен только 64-битный Windows и доступ в интернет.

## Как пользоваться

- **Жанры** в верхней полосе (All, Jazz, Pop, Rock, Electronic, Ambient,
  Classical, Hip-Hop, Metal, Folk, World, Reggae, Latin, Blues, Soul,
  Country, News, Talk, Fav). У каждого свой оттенок шапки/футера Neon Ink.
  Жанр собирается объединением многих тегов Radio Browser (у Electronic —
  SomaFM, ambient, IDM и соседние), результаты склеиваются по uuid и кэшируются.
  Жанры стоят в одной строке со стрелками ‹ › и горизонтальным скроллом.
  **ALL** — популярные станции без фильтра
  тега, **FAV** — избранное.
- **RANDOM** на оси тюнера берёт полностью случайную станцию из всей базы
  (`order=random`, `lastcheckok=1`), без учёта текущего жанра, страны и поиска.
- **Поиск** фильтрует по названию (запрос уходит в Radio Browser).
- **COUNTRY** открывает большое меню: слева точечная карта мира (можно кликать
  по точкам стран), справа прокручиваемый список. Наведение на строку
  подсвечивает точку на карте, и наоборот. **ALL COUNTRIES** сбрасывает фильтр.
  Подпись New Zealand стоит слева от точки, в Тасмановом море, и не заходит
  в список стран.
- **SORT** — сортировка (по умолчанию по голосам, `votes`).
- Клик по названию станции — сразу играет. Звёздочка слева добавляет
  станцию в избранное (сохраняется в состоянии проекта).
- **Play/Stop**, ручка **VOLUME**, тюнер, волна и индикаторы L/R показывают
  текущий эфир. Солнце/луна в шапке переключает тёмную и светлую тему.

Под описанием станции показывается **текущий трек** (ICY / метаданные потока).
Если станция его не передаёт, там стоят три точки (…).
Стрелка тюнера, волна и индикаторы L/R (пик и RMS) обновляются в реальном времени (~60 кадров/с).

Состояние (станция, громкость, тема, жанр, страна, поиск, избранное,
размер окна) записывается в пресет/проект хоста.

## Архитектура

- **JUCE 8**, формат VST3, код производителя `Glka`, код плагина `FmRd`,
  bundle id `com.glinkiaudio.fmradio`.
- **Radio Browser API.** Поиск серверов через DNS `all.api.radio-browser.info`
  (reverse DNS), иначе запасные зеркала `de1` / `nl1` / `at1` / `de2` / `fi1`.
  User-Agent: `glinki-audio-FM-Radio/1.0`. Запросы с `hidebroken=true`.
  При старте воспроизведения вызывается `/json/url/{uuid}` (click + актуальный URL).
  Счётчики стран берутся из `/json/countrycodes`.
- **Поток сети/декодера** работает в фоне. Перед началом воспроизведения
  набирается буфер ~1,5 с; декодер приостанавливается у верхней границы
  ~3,5 с, аудио не выбрасывается. PCM лежит в lock-free кольцевом буфере.
  В `processBlock` выборка идёт только после preroll, остаток ресемплера
  хранится в FIFO (чтобы не сливать буфер), при нехватке данных эфир
  замолкает и заново наполняет буфер, а не рвётся короткими паузами.
- **Декодирование (одинаковый путь на Linux и Windows):** статически
  слинкованный **FFmpeg 7.1.1** (LGPL 2.1) — MP3, AAC, AAC+ / HE-AAC и HLS
  (HTTPS через SChannel на Windows и TLS на Linux). Запасные пути:
  **minimp3** для MP3 и, только на Windows, Media Foundation.
  На Windows дополнительные DLL FFmpeg не нужны: всё внутри `Radio Huba (Glinki Audio).vst3`.
- **Текущий трек.** Для Icecast/Shoutcast запрашивается `Icy-MetaData`;
  у FFmpeg также читаются `StreamTitle` / `icy-title` / `title`.
- **Автовозобновление.** Если в момент сохранения проекта станция играла,
  при следующей загрузке она снова запустится. Это можно выключить подписью
  **AUTO** / **MANUAL** в правом нижнем углу (по умолчанию AUTO).
- HTTP на Windows идёт через WinINet, на Linux — через libcurl (`JUCE_USE_CURL=1`).

## Сборка

Исходники — CMake, C++17, JUCE 8. Не включайте в дерево каталоги сборки
(`cmake-linux`, `cmake-win` и т.п.).

### Linux (тестовая сборка VST3 + standalone)

Нужны: CMake, Ninja, g++, dev-пакеты X11/ALSA/freetype/fontconfig/curl и
FFmpeg (`libavformat-dev`, `libavcodec-dev`, `libavutil-dev`, `libswresample-dev`).
Переменная `JUCE_DIR` указывает на корень JUCE 8.

    cd plugin
    ./scripts/build-linux.sh /path/to/JUCE

Готовые файлы: `cmake-linux/FMRadio_artefacts/Release/VST3/` и `Standalone/`.
Тесты пайплайна и непрерывного воспроизведения:

    cmake-linux/FMRadioHeadless       # диспетчер декодеров + короткий живой декод
    cmake-linux/FMRadioContinuity     # 18 с MP3 низкого битрейта, 0 underrun
    cmake-linux/FMRadioLiveCodecs     # 12 с MP3 / AAC / HE-AAC / HLS, 0 underrun

Снимок интерфейса standalone (нужен X-дисплей или Xvfb):

    FMRADIO_SCREENSHOT=/tmp/ui.png FMRADIO_SCREENSHOT_SIZE=1040x780 \
        ./cmake-linux/FMRadio_artefacts/Release/Standalone/Radio\ Huba\ \(Glinki\ Audio\)
    # увеличенное окно и меню стран:
    FMRADIO_SCREENSHOT_SIZE=1400x1050 FMRADIO_SCREENSHOT=/tmp/ui-resized.png ...
    FMRADIO_SCREENSHOT_COUNTRY=1 FMRADIO_SCREENSHOT=/tmp/countries.png ...

### Windows x64, кросс-сборка с Linux (clang-cl + MSVC SDK)

JUCE 8 **не поддерживает MinGW** (`#error "MinGW is not supported"`).
Рабочий путь — `clang-cl` + `lld-link` и распакованный Windows SDK / MSVC CRT
(как набор [xwin](https://github.com/Jake-Shadle/xwin)). Скрипт
`plugin/cmake/clang-cl-x86_64.cmake` рассчитан на SDK в `/workspace/xwin-sdk`
и LLVM в `/workspace/toolchains/glytc/bin`; поправьте пути под свою машину.

    cd plugin
    ./scripts/build-windows-cross.sh /path/to/JUCE

Для AAC/HLS на Windows нужна предварительная сборка FFmpeg 7.1.1 под
`clang-cl` в префикс `/workspace/deps/ffmpeg-win` (см. скрипт в дереве deps
при сборке у нас) либо свой `FMRADIO_FFMPEG_WIN_PREFIX`.

Результат: `cmake-win/FMRadio_artefacts/Release/VST3/Radio Huba (Glinki Audio).vst3`
(PE32+ x86-64, статический CRT и статический FFmpeg). Генерация
`moduleinfo.json` при кросс-сборке отключена (хелпер — Windows-EXE);
готовый файл лежит в `Contents/Resources/`.

### Windows, сборка на месте (Visual Studio 2022)

Откройте `x64 Native Tools Command Prompt for VS 2022`, затем:

    cd plugin
    scripts\build-windows.bat C:\path\to\JUCE

Либо в CMake GUI: генератор *Visual Studio 17 2022*, платформа x64,
`JUCE_DIR` = корень JUCE 8, конфигурация Release.

## Известные ограничения

- Часть HLS-станций отдаёт короткие или «битые» сегменты: такая станция
  может замолчать или не запуститься. Соседняя HLS-станция из базы обычно
  играет ровно. Нужен доступ к HTTPS.
- Некоторые HTTPS-потоки могут не открываться из-за TLS/прокси/сертификата
  на стороне станции. Плагин перебирает декодеры (FFmpeg, minimp3, на
  Windows ещё MF). Попробуйте другую станцию.
- Если автовозобновление выключено (MANUAL), при загрузке проекта станция
  восстанавливается, но не стартует, пока не нажмёте Play.
- Счётчики стран и список станций требуют сети; без интернета меню пустое.
- Windows-VST3 собран кросс-компиляцией на Linux и проверен по типу
  файла и импортам (PE32+ x86-64, только системные DLL, без vcruntime
  и без отдельных DLL FFmpeg). Живой эфир MP3/AAC/HE-AAC/HLS без underrun
  прогнан в Linux-сборке с тем же кодом FFmpeg. Внутри REAPER на Windows
  эта сборка 1.0.2 ещё не запускалась.
- Плагин специально простой: нет банка снапшотов и лишних ручек, только
  громкость как параметр хоста.

## Лицензии стороннего кода

- JUCE 8 — по лицензии JUCE / GPL.
- FFmpeg 7.1.1 — LGPL 2.1 или новее, слинкован статически в Windows-VST3
  (см. `docs/FFmpeg-COPYING.LGPLv2.1`). Исходники FFmpeg: https://ffmpeg.org/
- minimp3 (lieff) — CC0 / общественное достояние.
- Шрифты Liberation Sans и Cascadia Code — по своим открытым лицензиям
  (вложены в бинарник как BinaryData).
- Данные карты: Natural Earth 110m (общественное достояние) + live-счётчики
  Radio Browser.
