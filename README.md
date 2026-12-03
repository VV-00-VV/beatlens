# BeatLens — VST3 для FL Studio

**YouTube-ссылка → WAV + BPM + тональность.**

BeatLens — это аудио-эффект VST3 для Windows / FL Studio. Он **не меняет звук
дорожки**: вы вставляете ссылку на YouTube, плагин скачивает лучший доступный
аудиопоток, декодирует его в **WAV 24-bit PCM**, оценивает **BPM** и
**тональность**, после чего WAV можно **перетащить в плейлист FL Studio**.

> Важно: это исходный проект + сборочный конвейер. Готовый `.exe`-установщик
> собирается на Windows через GitHub Actions или локально (см. ниже).
> В этой среде Linux я проверил headless-ядро (анализ + URL-тесты), но не
> запускал саму FL Studio.

---

## Возможности

- Поле для YouTube-ссылки: `watch`, `youtu.be`, `shorts`, `live` (запись), `music.youtube.com`.
- Загрузка лучшего доступного аудио через **yt-dlp** + **Deno** (JavaScript-движок для YouTube).
- Конвертация в **WAV 24-bit PCM** через **FFmpeg** с сохранением частоты дискретизации и числа каналов источника.
- Оценка **BPM** (спектральный flux + автокорреляция) и **тональности** (chroma + профили Krumhansl-Schmuckler).
- Альтернативные кандидаты темпа и эвристическая «уверенность» (это **не вероятность**).
- Перетаскивание WAV прямо в плейлист FL Studio.
- Анализ локального WAV/AIFF/FLAC/OGG без YouTube.
- Прогресс, отмена, выбор папки вывода, открытие папки загрузок.

## Ограничения (честно)

- **Качество:** сохраняется лучшее, что отдаёт YouTube. Конвертация в WAV не «восстанавливает» потерянное сжатием качество.
- **Длина:** принимаются видео от 1 секунды до 20 минут. Прямые эфиры не поддерживаются.
- **Доступность:** приватные, age-restricted, region-blocked видео или видео, требующие входа, могут не скачаться. Плагин не обходит авторизацию и не использует cookies браузера.
- **BPM / тональность:** это эвристика. На сложных битах возможны ошибки, половинный/двойной темп, путаница мажор/минор или параллельных тональностей. Смотрите кандидатов темпа и проверяйте на слух.
- **VST3 не умеет** сам положить аудио на дорожку FL Studio. Поэтому используется drag-and-drop файла или папка загрузок.
- Только **Windows 10/11 x64**.

---

## Установка готового установщика

1. Соберите установщик одним из способов ниже.
2. Запустите `BeatLens-Setup-0.1.0.exe` **от имени администратора**.
3. Установщик кладёт:
   - VST3: `C:\Program Files\Common Files\VST3\BeatLens.vst3`
   - инструменты: `C:\Program Files\BeatLens\tools` (`yt-dlp.exe`, `ffmpeg.exe`, `deno.exe`)
4. В FL Studio: **Options → Manage plugins → Scan plugins** (при необходимости добавьте путь `C:\Program Files\Common Files\VST3`).
5. Найдите **BeatLens** в списке эффектов и добавьте на любой Mixer-трек.

### Как получить установщик через GitHub Actions (без Visual Studio у вас)

1. Создайте репозиторий на GitHub и загрузите туда содержимое папки `beatlens`.
2. Откройте вкладку **Actions** → **Build Windows installer** → **Run workflow**.
3. Дождитесь завершения и скачайте артефакт **BeatLens-Windows-Installer**.
4. Внутри будет `BeatLens-Setup-0.1.0.exe`.

Либо локально на Windows:

```powershell
# Требования: Visual Studio 2022 Build Tools (C++), CMake, Python 3, Inno Setup 6
powershell -ExecutionPolicy Bypass -File scripts\build_windows.ps1
```

Результат: `installer\Output\BeatLens-Setup-0.1.0.exe`.

---

## Использование

1. Добавьте BeatLens на Mixer-трек (звук он не меняет).
2. Вставьте ссылку, например `https://www.youtube.com/watch?v=...`.
3. Нажмите **Download + analyse**.
4. Дождитесь статуса **Done**.
5. Перетащите зелёную панель **Drag WAV into FL Studio playlist** в плейлист.
   - Если drag-and-drop не сработал в вашей версии FL Studio: нажмите **Open downloads** и перетащите WAV из Проводника.
6. Файлы сохраняются в `Документы\BeatLens` (папку можно изменить кнопкой **Output folder...**).

Кнопка **Analyse local WAV...** анализирует уже скачанный бит без YouTube.

---

## Обновление yt-dlp

YouTube периодически меняется. Если загрузка перестала работать:

- переустановите более свежую сборку BeatLens, **или**
- обновите yt-dlp вручную (PowerShell/CMD **от администратора**):

```bat
"C:\Program Files\BeatLens\tools\yt-dlp.exe" -U
```

Deno и FFmpeg обновляются вместе с установщиком.

---

## Сборка из исходников

```bash
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DBEATLENS_BUILD_TESTS=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
python scripts/fetch_deps.py --out vendor
# затем Inno Setup:
ISCC installer\BeatLens.iss
```

Headless-тесты (анализ + URL) можно собрать и на Linux:

```bash
cmake -S . -B build -DBEATLENS_BUILD_PLUGIN=OFF -DBEATLENS_BUILD_TESTS=ON
cmake --build build --target beatlens_tests
ctest --test-dir build --output-on-failure
```

### Структура

```
Source/
  PluginProcessor.cpp/.h   — прозрачный VST3-эффект
  PluginEditor.cpp/.h      — интерфейс, drag-and-drop
  DownloadService.cpp/.h   — yt-dlp → FFmpeg → анализ
  ProcessRunner.cpp/.h     — запуск процессов без shell, отмена, прогресс
  AudioAnalysis.cpp/.h     — BPM + key
  UrlValidation.cpp/.h     — проверка YouTube-ссылок
Tests/
  AnalysisTests.cpp        — синтетические тесты темпа/тональности/URL
installer/BeatLens.iss     — Inno Setup
scripts/fetch_deps.py      — pinned yt-dlp + Deno + FFmpeg
.github/workflows/         — CI Windows installer
```

---

## Приватность и безопасность

- Ссылки проверяются: принимаются только домены YouTube и 11-символьные video ID.
- Процессы запускаются **без shell**, аргументы передаются массивом/экранированной командной строкой.
- Cookies браузера не читаются, обхода авторизации нет.
- Временные файлы jobs удаляются после успешной конвертации.
- Сетевые запросы делают только yt-dlp/Deno к YouTube/GitHub (challenge scripts).

## Лицензии

- BeatLens: **AGPL-3.0-or-later** (из-за JUCE AGPL). См. `LICENSE`.
- Установщик включает сторонние инструменты под их лицензиями. См. `THIRD_PARTY.md`.
- Используйте плагин только для контента, на который у вас есть права, или в рамках разрешённого использования.
