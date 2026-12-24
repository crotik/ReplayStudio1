# Replay Studio

## Сборка на GitHub
Загрузите все файлы в репозиторий. В .github/workflows/build.yml нужны:
`modules: qtmultimedia`, шаг с ffmpeg и шаг установщика.
Результат: Actions → запуск → ReplayStudio-Setup.

## Первая проверка
1. Home показывает «Идёт запись», счётчик секунд растёт.
2. Через минуту Ctrl+Alt+S: клип появился в «Видео\ReplayStudio».
3. Звук есть и совпадает с изображением.
4. Ctrl+Alt+P: скриншот.
5. Library → Плеер, метки, «Обрезать».

Если что-то не работает: кнопка «Открыть журнал ошибок» на Home,
файл %APPDATA%\ReplayStudio\replaystudio.log.
