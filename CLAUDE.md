# Lockstep: передача проекта в новый чат

Состояние на 06.12.2026. Версия в коде **v2.5.13**, она собрана, но **в прод не залита**. В проде сейчас 2.5.12.

## Что это
Lockstep (бывший Arc Sync) — оверлей-таймер 0–59 для ARC Raiders с аккаунтами, друзьями, профилями и определением «в рейде / в Сперанце».
- Студия: Cadenta Studio, cadentastudio.com
- API (прод): https://api.cadentastudio.com (Cloudflare Worker + D1)
- Релизы: GitHub `horr1zzon/lockstep_prod_releases` (до 06.12.2026 назывался arcsync-releases; старые версии ≤2.5.12 ходят по старому адресу через редирект GitHub)
  - `releases/Lockstep-Setup_vX.exe`
  - `latest.json` (по нему программа проверяет обновления)
  - README со ссылкой на последнюю версию

## Файлы
- `src/arc_sync.cpp` — основное приложение: Win32 + GDI+, настройки, внешний вид (ELEM/E_*), стили ARCSYNC1, «Мои стили».
- `src/friends.inc` — аккаунт, друзья, профиль, оверлей друзей (`panelPaint`, `stripTick`), детектор рейда (`raidThread`: OCR кода, компас, таймер, хранилище, кнопка ИГРАТЬ, полоса здоровья для нока).
- `src/lang_en.inc`, `src/lang_de.inc` — переводы. Формат: `{L"рус", L"перевод"},`.
- `src/arcsync.rc`, `src/app.manifest`, `src/installer.nsi` — ресурсы, манифест, установщик NSIS.
- `worker_prod.js` — воркер для прода. Деплоит сам пользователь вручную в Cloudflare. `worker_test.js` — тестовый.

## Сборка (Linux, mingw + NSIS)
```
cd src
x86_64-w64-mingw32-windres arcsync.rc -O coff -o arcsync_res.o
x86_64-w64-mingw32-g++ -O2 -std=c++17 -municode -mwindows -DUNICODE -D_UNICODE arc_sync.cpp arcsync_res.o -o /tmp/rel_sym.exe -static -lgdiplus -lcomctl32 -lwinhttp -lws2_32 -lshlwapi -lole32 -lwinmm -ldwmapi -luxtheme -lcomdlg32 -lshell32 -luser32 -lgdi32 -lbcrypt -lcrypt32 -ladvapi32 -lmsimg32
x86_64-w64-mingw32-strip -o <nsis-dir>/Lockstep.exe /tmp/rel_sym.exe
cd <nsis-dir> && makensis -V2 installer.nsi   # -> Lockstep-Setup.exe
```
`installer.nsi` ожидает `Lockstep.exe` и ресурсы рядом с собой. Это файлы из `src`: license, ico, welcome.bmp.

## Новая версия: поднять номер в 4 файлах
- `arcsync.rc`: FILEVERSION, PRODUCTVERSION, FileVersion, ProductVersion
- `arc_sync.cpp`: `APP_VERSION`
- `app.manifest`: version
- `installer.nsi`: VERSION и VIProductVersion

## Публикация (только после слова пользователя «заливай»)
1. Скопировать установщик в `lockstep_prod_releases/releases/Lockstep-Setup_vX.exe`, сделать commit и push.
2. Проверить загрузку: скачать файл (curl с `?t=$RANDOM`) и сверить sha256 с локальным.
3. Только после этого обновить `latest.json` (версию и ссылку) и ссылку в README, затем commit и push.
4. GitHub CDN отдаёт обновление с задержкой около 3–5 минут, даже с cache-bust. Программа подхватит новую версию не сразу.

## Что сделано в 2.5.13 (оверлей друзей)
- **Друг в одном рейде.** Фон строки «Золотое стекло» и один широкий блик за 5 с (как «Двойной блик», но один проход).
- **Нок друга (только если он в твоём рейде).**
  - Переход золото → красный за 0,7 с и красный блик.
  - Сердце «выпрыгивает».
  - Затем «Кардиограмма»: по строке бежит линия ЭКГ, сердце и рамка бьются на пике.
  - Текст статуса и точка плавно становятся белыми.
- **Подъём дефибом.** Красный уходит обратно в золото, золотой блик.
- **Рамка «В ТВОЁМ РЕЙДЕ · N» сверху списка.**
  - Появление «Две кометы» с головой «Световой импульс»: две белые вспышки света бегут по контуру и встречаются внизу.
  - Друг влетает в рамку анимацией «Магнит», рамка пружинит.
  - Рамка растёт с числом друзей и гаснет, когда никого нет.
- **Свой нок в своей строке.** Показывается ВРЕМЕННО, для теста распознавания.
- **Код эффектов** (всё в `friends.inc`): `RowFx` / `rowFxUpdate` / `rowFxDraw`, `fxGlint`, `fxGoldGlass`, `RowLay` / `grpLayoutUpdate` / `grpFrameDraw`. Высота панели считается в `g_pnRowsU`.
- **Перерисовка.** Пока идёт анимация, примерно 30 кадров в секунду. В остальное время как раньше.

## Открытые задачи
- Пользователь тестирует 2.5.13, потом решает, выпускать ли её.
- Убрать нок из своей строки, когда тест закончится.
- Пользователь должен задеплоить `worker_prod.js` (поля contact, st_loc, keepRaid, loc 3 «полигон», down). Без этого нок и «учебный полигон» у друзей не будут видны.
- Предложения, по которым пользователь ещё не ответил:
  - переключатель «не попадать в захват экрана» для окон оверлея;
  - эндпоинт `/latest` на сервере, чтобы обновления приходили быстрее.

## Правила работы
- Отвечать по-русски, прямо и по делу, цены в KZT.
- Не пушить в `lockstep_prod_releases` без явного «заливай» для этой версии.
- Секреты (Discord Client Secret, Steam API key, ADMIN_KEY, ссылка на экспорт D1) не просить в чат и не выводить.
- Предпросмотр анимаций делать на canvas без `roundRect` (в превью он не работает) и со `setInterval`.
- Исходники держать в приватном репозитории `horr1zzon/lockstep` и пушить после каждого изменения.
