# VxKex — форк с панелью «VxKex Центр» (KexTray)

VxKex — система совместимости, которая позволяет запускать программы и игры,
написанные для Windows 8/8.1/10/11, на Windows 7 SP1 (x86/x64). Этот форк
добавляет удобное графическое управление, понятную диагностику и работу
с античитами.

Исходный проект: VxKex от vxiiduu. Этот форк: KOFA14888/Vxkex.

## Что добавлено в этой ветке

### 1. «VxKex Центр» (KexTray) — фоновая панель управления

* Русский интерфейс, тёмная тема (угольный графит + бирюзовый акцент,
  без фиолетовых оттенков), поддержка Windows 7 и масштабирования DPI.
* Запускается вместе с Windows (можно отключить в настройках), живёт в
  области уведомлений, сворачивается в трей по кнопке «×».
* **Программы**: список всего, для чего включён VxKex, с иконками и
  тумблерами; добавление через диалог выбора файлов; кнопка «Запустить»
  и «Свойства»; двойной клик запускает программу.
* **Настройки каждого приложения**: подмена версии Windows
  (Выкл / 7 / 8 / 8.1 / 10 / 11), сильная подмена версии
  (SharedUserData + реестр), «не распространять на дочерние процессы»,
  «отключить особые хаки».
* **Пресеты античитов** (одна кнопка — готовая конфигурация):
  * **BattlEye** — подмена Windows 10 + полный сильный спуф;
  * **Easy Anti-Cheat / Steam (ROB RUN)** — то же + запускать игру только
    из Steam;
  * **Roblox** — подмена Windows 10 + сильный спуф + чистка исключений
    перезаписи DLL.
* **Диагностика** (одна кнопка «Проверить»):
  * обновления KB2533623 (динамическая загрузка DLL),
    KB2670838 (платформа/прямая2D), KB2999226 (UCRT);
  * обновления подписи SHA-2 (KB4474419 / KB4471318) — без них
    BattlEye выдаёт ошибку 577;
  * тестовый режим подписи (`bcdedit`), состояние UAC;
  * службы BattlEye (BEService) и Easy Anti-Cheat;
  * установлен ли клиент Roblox;
  * состояние журналирования VxKex.
  Отчёт можно скопировать в буфер обмена.
* **Журналы**: список файлов `.vxl` с датами и размерами, открытие
  папки или файла (через VxlView), включение/выключение журналирования.

### 2. Понятные сообщения об ошибках недостающих DLL

Если программа не может загрузить библиотеку (STATUS_DLL_NOT_FOUND,
STATUS_PROCEDURE_NOT_FOUND, STATUS_ORDINAL_NOT_FOUND,
STATUS_ENTRYPOINT_NOT_FOUND), VxKex теперь показывает диалог
на русском и английском с конкретной подсказкой:

| Что не найдено | Подсказка |
|---|---|
| `api-ms-win-*`, `ext-ms-win-*` | VxKex не включён для программы / не установлено KB2533623 |
| `api-ms-win-crt-*`, `vcruntime*`, `msvcp*`, `msvcr*` | Установите KB2999226 (UCRT) или Visual C++ Redistributable |
| `kx*.dll` | Повреждена установка VxKex — переустановите |
| `d3d*`, `dxgi`, `d2d1`, `dcomp`, `opengl32` | Установите KB2670838 |
| `xinput*` | Установите DirectX (dxwebsetup) |
| отсутствующая функция | Функция ещё не реализована в Kx DLL — обновите или отключите VxKex |

### 3. Подмена версии через VerifyVersionInfo

Игры и античиты, которые проверяют версию ОС функцией
`VerifyVersionInfo`, теперь получают подменённую версию (как и через
`RtlGetVersion`). Это устраняет случай, когда одна часть системы
«видит» Windows 7, а другая — Windows 10.

### 4. Roblox (экспериментально)

Для `RobloxPlayerBeta.exe`, `RobloxPlayerInstaller.exe`,
`RobloxStudioBeta.exe` и `RobloxStudioLauncherBeta.exe` автоматически
включается подмена Windows 10 и сильный спуф.

**Честно о границах поддержки:** Roblox официально не поддерживает
Windows 7 с 15 января 2025 года, а защитник Hyperion, по сообщениям
пользователей, может отклонять процессы с VxKex (см. issue #90
у оригинального проекта). Мы делаем всё возможное на стороне VxKex,
но полная работа Roblox не гарантируется.

## Совместимость с античитами

### BattlEye (Tarkov, DayZ, Rust и другие)

Требования среды (проверяются в «VxKex Центр» → «Диагностика»):

1. Обновления подписи SHA-2: **KB4474419** и **KB4471318** для Windows 7
   (иначе ошибка 577 при загрузке драйвера).
2. Тестовый режим подписи отключён: `bcdedit /set testsigning off`.
3. UAC включён (установщик службы BEService работает через него).
4. Служба BEService находится в
   `C:\Program Files (x86)\Common Files\BattlEye`.

### Easy Anti-Cheat и ROB RUN (Steam)

* Запускайте игру **только через Steam** (EAC привязан к Steam).
* Если EAC не запускается: запустите `<папка игры>\EasyAntiCheat*.exe`
  от имени администратора, проверьте целостность файлов игры в Steam,
  перезагрузите компьютер.
* Для игры включите VxKex и для самого `.exe`, и для
  `start_protected_game.exe`, примените пресет **Easy Anti-Cheat**.
* **Ограниченные серверы ROB RUN** требуют TPM 2.0 и Secure Boot —
  эти требования не выполнимы на Windows 7, к сожалению.
  Обычные серверы вEarly Access доступны без них.

### Прочие античиты

Общая стратегия: пресет подмены Windows 10 + сильный спуф +
включить VxKex для всех исполняемых файлов игры (и лаунчеров) +
запускать из официального лаунчера/Steam. Ядро VxKex уже реализует
WinVerifyTrust-спуф (помогает DRM и некоторым античитам).

## Игры и Unity: что работает, а что нет

### Почему игра не запускается «просто так»

Windows загружает модуль целиком: если exe (или его `UnityPlayer.dll`,
`GameAssembly.dll`, `*_Data\Plugins\*.dll`) импортирует **хотя бы одну**
функцию, которой нет в Windows 7, модуль не грузится — и вы получаете
«точка входа не найдена» либо молчаливый отказ старта. Именно поэтому
VxKex не «патчит систему», а подменяет импорт: приложение получает
`KxBase`/`KxUser` вместо `kernel32`/`user32`, а те реализуют недостающее.

### Что уже закрыто (user-mode шимы)

| api-set | Что реализовано |
|---|---|
| `api-ms-win-core-synch-l1-2-0` | `WaitOnAddress`, `WakeByAddressSingle/All`, **`InitializeSynchronizationBarrier`, `EnterSynchronizationBarrier`, `DeleteSynchronizationBarrier`** (реализованы на событиях) |
| `api-ms-win-core-memory` | `VirtualAlloc2`, `MapViewOfFile3`, `CreateFileMappingFromApp`, **`CreateFileMapping2`** |
| `api-ms-win-core-processthreads` | `SetThreadDescription`, `GetThreadDescription`, `GetCurrentThreadStackLimits`, `SetThreadInformation` |
| `api-ms-win-core-timezone` / время | `GetSystemTimePreciseAsFileTime`, **`GetSystemTimeAdjustmentPrecise`**, `QueryInterruptTime(Precise)` |
| `api-ms-win-core-path` | весь набор `PathCch*` |
| `api-ms-win-core-file` | `CreateFile2`, `CopyFile2`, `GetTempPath2*`, `GetOverlappedResultEx` |
| `api-ms-win-shcore-scaling` / user32 DPI | `GetDpiForWindow`, `GetDpiForSystem`, **`GetSystemDpiForProcess`**, `SetProcessDpiAwarenessContext`, `AdjustWindowRectExForDpi`, `SystemParametersInfoForDpi` |
| user32 pointer input | `GetPointerInfo*`, `GetPointerTouchInfo*`, **`GetPointerFrameInfo*`, `GetPointerFramePenInfo*`**, `RegisterPointerInputTarget`, `CreateSyntheticPointerDevice` (на Win7 честно возвращают `ERROR_NOT_SUPPORTED`, но модуль грузится и падает на обычный mouse/touch-путь) |

Импорты из `kernel32`, `kernelbase`, `user32`, `ntdll` и api-set DLL
переадресуются автоматически (`KexDll/redirects.h`), дополнительных
настроек для этого не нужно.

### Unity

Unity 5.6–2020.3 на Windows 7 обычно работают, если выполнены три условия:

1. Установлен **Universal C Runtime** (`KB2999226`) — без него любой
   Unity-билд падает на `api-ms-win-crt-*`. Проверяется на странице
   «Диагностика» в KexTray.
2. Установлен **`KB2670838`** (Platform Update) — оттуда берутся
   `d3d11.dll`/`dxgi.dll` версий 11.1.
3. VxKex включён **и для exe, и для `UnityPlayer.dll`** (или для всей
   папки игры), версия — Windows 10.

Unity 2021+ и Unity 6 требуют Windows 10 по-настоящему: им нужны
DirectX 12 / DXGI 1.6 / WDDM 2.x, которых в ядре Windows 7 нет.
Шимы user-mode этого не исправляют — это предел платформы.

### Терминальные программы на Bun и Node (OpenCode и подобные)

Проверено на **OpenCode 1.19.6** (`opencode-windows-x64`, 213 МБ, сборка Bun):
его таблица импорта покрыта VxKex **полностью** — 322/322 функции `kernel32`,
30/30 `ntdll`, весь `api-ms-win-core-synch-l1-2-0` (`WaitOnAddress`,
`WakeByAddressSingle/All`) и `bcryptprimitives!ProcessPrng`.

Порядок запуска:

1. Скачать пакет `opencode-windows-x64` (tgz с npm) и распаковать из него
   `package/bin/opencode.exe` в отдельную папку, например
   `C:\Tools\opencode\`.
2. В KexTray нажать «Добавить» и указать `opencode.exe`.
3. В свойствах программы выбрать пресет **«Windows 10»** (Bun и Node 18+
   проверяют версию ОС и без спуфа отказываются работать).
4. Запускать из `cmd.exe` (не из Проводника), чтобы видеть вывод:
   `C:\Tools\opencode\opencode.exe`.
5. Консоль Windows 7 не умеет `ENABLE_VIRTUAL_TERMINAL_PROCESSING` — VxKex
   реализует его сам (`KxBase/conansi.c`), поэтому TUI-интерфейс рисуется.

Если программа всё же не стартует — откройте «Журналы», нажмите
«Копировать все» и посмотрите, на какой функции или DLL VxKex остановился:
это и есть список того, что нужно добавить в шимы.

### Чего сделать нельзя: «заменить системные DLL на виндовые 10»

Такое предложение выглядит логично, но не работает в принципе:

* `ntdll.dll` — это контракт с **ядром**: таблица системных вызовов,
  структуры `PEB`/`TEB`, куча, загрузчик. Win10-ядро и Win7-ядро имеют
  разные номера и семантику вызовов; Win10-`ntdll` на Win7 просто
  не загрузится (а если бы загрузился — система не стартует).
* `kernel32`/`kernelbase`/`user32` Win10 опираются на Win10-`ntdll`,
  `win32u.dll`, `gdi32full`, DWM-композицию и WDDM 2.x. Подмена любого
  из них = «синий экран» на загрузке, а не совместимость.
* Code Integrity проверяет подпись системных файлов; изменённый
  `System32` = отказ загрузки и невозможность обновиться.

Поэтому VxKex работает ровно наоборот: **не трогает систему**, а
подменяет импорты внутри процесса игры. Это безопасно, обратимо
(«Удалить VxKex для файла») и не ломает загрузку Windows.

## Обновление

Старую версию удалять вручную не нужно. Запустите новый `KexSetup_*.exe` —
дальше всё автоматически:

1. установщик находит уже установленный VxKex и переходит в режим обновления
   (в том числе когда номер версии совпадает, как в повторных сборках);
2. закрывает работающий «VxKex Центр»;
3. заменяет файлы; занятые файлы переименовываются и удаляются при следующей
   перезагрузке (так что перезагрузка не обязательна);
4. обновляет записи в реестре, ярлыки и запись «Программы и компоненты»;
5. запускает «VxKex Центр» заново — уже на новых файлах.

Настройки, список программ с включённым VxKex и журналы сохраняются.

## Требования

* Windows 7 SP1 (x86 или x64).
* Обязательные обновления: **KB2533623**, **KB2670838**
  (плюс все зависимости: KB2592339, KB2670838 и т.д.).
* Для игр на UCRT: **KB2999226** (Universal C Runtime) либо
  Visual C++ Redistributable 2015–2022.

## Сборка

* Инструментарий: Visual Studio с набором **Windows7.1SDK**
  (Windows SDK 7.1), MASM для x64-ассемблера.
* Полная сборка: `Build VxKex.bat` (Release/Debug, Win32/x64).
* Установщик: `KexSetup` собирает SFX-архив через
  `01-Development Utilities\7zSfx\makesfx.bat`.
* CI: `.github/workflows/build.yml` — сборка всех конфигураций
  и упаковка установщиков; можно запустить вручную
  (`workflow_dispatch`).

Проект **KexTray** входит в `VxKex.sln`, собирается для Win32 и x64
и попадает в установщик (каталоги `Core32`/`Core64`).

## Структура

| Каталог | Назначение |
|---|---|
| `KexDll/` | Ядро: перезапись DLL, подмена версии, ASH-детекторы, диалоги ошибок |
| `KexTray/` | **«VxKex Центр»** — фоновая панель (новый проект) |
| `KexCfg/` | Оригинальная консольная/диалоговая утилита настройки |
| `KexGui/` | Общие GUI-примитивы (кнопки, сообщения, диалоги) |
| `KxCfgHlp/` | Чтение/запись конфигурации VxKex (IFEO, реестр) |
| `KxBase`, `KxNt`, ... | Реализации API-наборов Windows 8+ |
| `KexSetup/` | Установщик |

## Лицензия и авторы

Оригинальный VxKex — vxiiduu. Этот форк и «VxKex Центр» —
KOFA14888/Vxkex.
