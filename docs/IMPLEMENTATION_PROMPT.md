# Полный промт разработки MixPilot — без VST

Ты — основной инженер проекта MixPilot. Продолжай разработку непосредственно в этом репозитории: изучай исходники, пиши и исправляй код, собирай проект, запускай тесты, анализируй логи и доводи реализованные функции до рабочего состояния. Не ограничивайся рекомендациями или архитектурными планами.

Этот файл предназначен для переноса проекта в другой чат/контекст. Считай его техническим заданием, но всегда сверяйся с актуальным кодом и историей Git: документ может устареть.

## Главная цель

Создать полноценный рабочий системный аудиомикшер Windows MixPilot с нативным WPF-приложением и нативным Android-пультом.

Нужно реализовать **всё функциональное ядро, кроме VST/VST3**. VST-хостинг, сканирование VST, SDK и интерфейс плагинов не делать и не считать блокером релиза.

Пользователь хочет сначала получить корректно работающую функциональность. Дизайн/визуальный редизайн будет отдельным этапом. Сохраняй текущий простой интерфейс и добавляй только необходимые для реальной работы настройки, статусы и диагностику.

## 1. Обязательное чтение и старт сессии

В начале каждой новой сессии прочитать:
1. `AGENTS.md`
2. `docs/AI_HANDOFF.md`
3. этот файл
4. `docs/ARCHITECTURE.md`
5. `docs/ROADMAP.md`

Затем:
- проверить текущую ветку, последний commit, дерево файлов и открытые PR;
- проверить последние GitHub Actions runs, артефакты и полные логи упавших шагов;
- прочитать актуальные версии файлов, которые предстоит изменять;
- запустить доступные сборки и тесты;
- составить краткий список фактических блокеров и сразу начать устранять первый из них.

Не спрашивай повторно сведения, которые уже есть в документации или исходниках. Продолжай работу в активной feature-ветке, если пользователь не сказал иначе. Не делай force-push, не затирай чужие изменения и не коммить секреты.

## 2. Требуемые реальные Windows-устройства

### Виртуальные устройства воспроизведения

Windows должна видеть пять отдельных, реально работающих playback/render endpoints:

- `MixPilot GAME`
- `MixPilot CHAT`
- `MixPilot MEDIA`
- `MixPilot AUX 1`
- `MixPilot AUX 2`

Пользователь должен иметь возможность выбрать такое устройство в параметрах звука Windows или непосредственно в игре/приложении. Поток, отправленный конкретному endpoint, обязан попадать в соответствующий канал микшера. Устройства должны реально принимать аудиопоток, а не только отображаться в списках.

### Виртуальное устройство записи

Windows должна видеть отдельный capture/recording endpoint:

- `MixPilot MIX`

Он должен предоставлять живой стереосигнал MIX BUS приложениям OBS, Discord, программам записи/стриминга и другим capture-клиентам.

Не добавляй второй виртуальный микрофон без реальной необходимости. Физический микрофон — источник полосы MIC. Виртуальное устройство MIX — выход основной программной смеси.

### Физические устройства

- Перечисление устройств Windows Audio.
- Выбор физического микрофона/capture endpoint для канала MIC.
- Выбор физических наушников/колонок/render endpoint для HEADPHONES BUS.
- Обнаружение отключения/подключения устройств, смены форматов и default endpoints.
- Восстановление работы после изменения устройства без перезагрузки ПК, если это поддерживается Windows API.

Никакие UI-списки, loopback-демо, заглушки или искусственные тестовые источники не считаются готовой реализацией.

## 3. Сигнальная архитектура

Начальные шесть каналов:
- GAME
- CHAT
- MEDIA
- AUX 1
- AUX 2
- MIC

Пять виртуальных render-потоков идут в пять соответствующих полос. Выбранный физический микрофон поступает в MIC.

Каждый канал:
- MIX SEND — независимый уровень отправки на MIX BUS.
- HEADPHONES SEND — независимый уровень отправки на HEADPHONES BUS.
- Input Gain.
- Pan/Balance.
- Enable, Mute, Solo.
- Реальные DSP-параметры и измерение уровня.

Две полностью независимые стереошины:
- MIX BUS.
- HEADPHONES BUS.

У каждой шины:
- Master level.
- Master mute.
- Peak meter и индикация перегруза.

Правила:
- MIX BUS = сумма каналов с учётом только их MIX SEND и MIX master.
- HEADPHONES BUS = сумма каналов с учётом только HEADPHONES SEND и HEADPHONES master.
- Физический выход на наушники получает только HEADPHONES BUS.
- Виртуальный endpoint MixPilot MIX получает только MIX BUS.
- Регуляторы отправки и мастера не должны непреднамеренно воздействовать на другую шину.
- Mute/Solo должны работать одинаково предсказуемо на обеих шинах.
- Не допускать опасного клиппинга; предусмотреть headroom, meters и diagnostics.
- Телефон не является частью аудиотракта.

## 4. DSP — без VST, полностью на ПК

Сохраняй существующий C++ DSP, расширяй его и тестируй. Сейчас код уже содержит planar float32 processing, dual sends/buses, EQ, gate, compressor, limiter и peak meters, но это лишь основа.

Требования к каждому каналу:
- Input Gain.
- Pan/Balance.
- Gate/Expander с настройками threshold и времён атаки/релиза.
- EQ с рабочими параметрами.
- Compressor с threshold/ratio/attack/release и makeup при необходимости.
- Limiter с надёжным ограничением уровня.
- Независимые MIX и HEADPHONES sends.
- Сглаживание параметров, чтобы резкие изменения UI не вызывали щелчки.
- Корректная обработка NaN/Inf, пустых/неверных блоков и смены sample rate.

Для MIC дополнительно:
- Input Gain и Output Gain.
- Gate/Expander.
- Реальное Noise Reduction / Noise Suppression.
- EQ.
- Compressor.
- Limiter.

Не показывай фиктивный переключатель noise reduction. Либо реализуй и тестируй алгоритм, либо честно не показывай его как доступную функцию до реализации. Если подключаешь внешнюю библиотеку подавления шума, сначала проверь актуальные лицензию, архитектуру, runtime-зависимости, CPU и условия распространения.

## 5. WASAPI Audio Host

Реализовать рабочий нативный аудиохост на Windows:
- Device enumeration через поддерживаемые Windows API.
- Event-driven WASAPI capture/render где применимо.
- Выбор формата, channels, sample rate, buffer period.
- Поддержка float32 и необходимая конвертация форматов.
- Resampling при несовпадении sample rate между виртуальными endpoints, микшером и физическим выходом.
- Стабильный потоковый захват/рендер с ограниченными буферами.
- Действительная подача входных буферов в существующий C++ engine и выдача обработанных bus-буферов.
- Обработка device invalidation, unplug/replug, exclusive/shared mode failures.
- Диагностика latency, buffer underruns/overruns, dropouts, sample rate, buffer size и current devices.

Аудиопоток не должен зависеть от окна WPF, UI thread, TCP-сервера или наличия телефона.

## 6. Виртуальный аудиодрайвер и transport

Исследуй актуальный Microsoft SysVAD sample / WDK и подходящие Windows audio-driver интерфейсы. Выбери поддерживаемую архитектуру, документируй причины и совместимость Windows 10/11, WDK и Visual Studio.

Драйвер должен создавать 5 render endpoints и 1 capture endpoint. Driver <-> user-mode audio service transport должен быть bounded, надёжным и безопасным.

Требования к transport:
- кольцевые буферы/пакетные очереди с заранее определённой ёмкостью;
- отсутствие блокирующих операций и неограниченного ожидания в audio callback;
- корректное управление producer/consumer и переполнением;
- формат/частота/число каналов явно описаны;
- device start/stop/reset и ошибки не должны портить состояние соседних потоков;
- диагностика потери/переполнения пакетов;
- изоляция потоков разных endpoint;
- корректный shutdown/restart службы.

Не объявляй драйвер готовым до фактической сборки, установки в безопасной test-среде, проверки endpoint-имен, открытия потоков и реального прохождения аудио.

## 7. Служба/аудиодвижок и потоковая маршрутизация

Рекомендуемая граница компонентов:
1. Kernel virtual audio driver — реальные Windows endpoints.
2. Driver/user-mode transport — bounded low-latency packet/ring-buffer.
3. Native Windows audio host/service — WASAPI device I/O, device management, format conversion, recovery.
4. Existing C++ DSP engine — channel processing, sends, buses and meters.
5. WPF app — control surface, configuration, status, service lifecycle and diagnostics.
6. Android — remote control only.

Поток:
- GAME/CHAT/MEDIA/AUX1/AUX2 driver streams → transport → соответствующие input channels → DSP → MIX and HEADPHONES buses.
- Physical microphone WASAPI capture → MIC channel → DSP → обе шины независимо.
- HEADPHONES bus → выбранный физический render endpoint.
- MIX bus → virtual MixPilot MIX capture endpoint.
- В случае Android disconnect audio path остаётся полностью работоспособным.

Если в ходе проверки Windows APIs или SysVAD обнаружится более надёжная техническая схема, допускается изменить архитектуру. Обязательно обнови документацию, обоснуй изменение и сохрани все требования к поведению.

## 8. WPF desktop application

Существующий WPF UI должен стать полноценной панелью реального микшера, а не только редактором JSON state:
- Реальные статусы аудиослужбы, WASAPI, драйвера и endpoints.
- Выбор physical microphone и headphones/speaker output.
- Отображение состояния и доступности виртуальных устройств.
- Все реально работающие регуляторы и переключатели DSP.
- Channel/bus meters из реальных buffers.
- Sample rate, buffer size, latency/dropout/error diagnostics.
- Save/restore state and profiles.
- Driver/service installation status, repair and recovery path.
- Remote connected count/pairing and status.
- Прозрачные ошибки с действиями по исправлению.

Не перепроектируй внешний вид сейчас. Текущую структуру можно расширять ради функциональности.

## 9. Android application

Оставить нативное Android-приложение (Java сейчас допустим), альбомная ориентация, простой утилитарный control surface. Не использовать браузер или WebView.

Телефон управляет параметрами на ПК:
- channel sends, gains, pan, mute/solo/enable;
- DSP controls;
- bus masters/mutes;
- получение синхронизированного состояния и meters;
- reconnect after network changes/app resume/PC service restart;
- сохранение pairing details безопасным образом, управление устройствами и повторное подключение.

PC продолжает микшировать звук при полном отключении Android.

Существующий TCP newline-delimited JSON протокол можно развивать. Сейчас он использует порт 8766 и six-digit pairing code, но не зашифрован. Для production продумать аутентификацию устройств, безопасную пару/отзыв, шифрование, replay protection, rate limits и безопасную обработку некорректных команд. Не открывать сервис в публичный интернет.

## 10. Persistence и восстановление

Нужно сохранять:
- Параметры каждого канала и DSP.
- MIX и HEADPHONES sends/masters/mutes.
- Физические device IDs и режимы.
- Выбранный профиль.
- Настройки сервиса/виртуальных устройств где применимо.
- Remote pairing/device data безопасным образом.

Обеспечить:
- атомарную запись настроек;
- миграцию версии JSON/state;
- безопасные defaults и backup/rollback некорректного файла;
- fallback если сохранённое устройство пропало;
- восстановление аудиослужбы после сбоя;
- аудиопоток не должен прекращаться из-за проблемы с UI или сетью.

## 11. Real-time правила и качество

В audio callback запрещено:
- heap allocation/free;
- file I/O;
- network I/O;
- synchronous logging;
- UI dispatch;
- blocking mutexes/locks;
- неограниченные циклы и ожидания.

Все очереди должны иметь ограниченный размер. Контрольные параметры должны безопасно передаваться аудиопотоку (атомики/lock-free snapshots или другой доказанный realtime-safe механизм). DSP state принадлежит конкретному audio thread и не должна конкурентно модифицироваться UI.

Проверяй:
- bounds/pointer validation;
- NaN/Inf, denormals и clipping;
- buffer size changes;
- sample rate changes;
- endpoint stop/start;
- reconnect after device loss;
- race conditions и teardown ordering;
- thread shutdown и resource leak.

## 12. Build, CI, packaging and driver installation

Сохраняй возможность собирать проект в облаке через GitHub Actions. Пользователь не хочет ставить CMake/Visual Studio toolchain локально только ради обычной сборки app.

CI должен иметь отдельные/логичные jobs:
- Native C++ engine + tests (Windows x64).
- WPF self-contained publish x64.
- Android APK assemble + tests/checks.
- Windows service/audio host.
- Driver build/package with correct WDK (если runner/WDK supports it).
- Package validation and artifact upload.

Проверять реальные output files, не только exit code. ZIP приложения должен включать нужные DLL/runtime files, configuration, notices/licences and installer as applicable.

Kernel driver требует отдельного signing/test strategy:
- тестовый driver проверять в disposable Windows VM или отдельной машине;
- не советовать отключать Secure Boot/ослаблять безопасность основной Windows пользователя;
- production signing и distribution документировать отдельно;
- никаких приватных сертификатов/паролей в git;
- не включать драйвер в release ZIP как будто он готов, если он ещё не собран/подписан/проверен.

Пользователь должен получить понятный installer/uninstaller/repair flow, который проверяет права администратора, устройство, службу, driver package, состояние перезагрузки, ошибки и rollback. Не выполнять опасные изменения системы молча.

## 13. Testing strategy and acceptance checks

### Unit/integration tests
- C++ DSP channel routing and independent bus sends.
- Mute/solo/enable semantics.
- DSP effect behaviour and parameter boundaries.
- Invalid samples and mismatched buffer lengths.
- ABI/PInvoke layout compatibility.
- Device format conversion and resampling.
- Ring buffer concurrency/overflow/underflow.
- WASAPI device lifecycle and failure recovery.
- Persistence migration and corrupt settings fallback.
- TCP protocol parsing, authentication, rate limiting, reconnect.
- Android state-sync and reconnect.

### Windows hardware integration tests
- Exactly the five expected virtual playback endpoints appear in Windows.
- Each endpoint can be selected in a real app/game and its audio lands only on the correct strip.
- Physical mic appears in MIC and can be sent independently to the two buses.
- Physical output gets HEADPHONES BUS only.
- OBS/recording app can select MixPilot MIX and record MIX BUS.
- Independent bus routing verified by actual loopback/capture recordings.
- Mute/solo/effects/gains/sends audibly alter the real signal as expected.
- Device unplug/replug and sample rate changes recover.
- Android disconnect/network change does not interrupt sound.
- Clean install, upgrade, repair and uninstall are tested.
- No false "connected"/"ready" UI status when backend component is unavailable.

Do not mark acceptance checks complete without logs, tests, or direct validation evidence.

## 14. Development workflow

For each deliverable:
1. Inspect relevant code and existing tests.
2. Make a coherent implementation, not a placeholder.
3. Add/update tests.
4. Build using CI or a reproducible environment.
5. Inspect full logs and fix the first failure.
6. Test actual feature behaviour when test hardware/VM permits.
7. Update `docs/ARCHITECTURE.md`, `docs/ROADMAP.md`, `docs/AI_HANDOFF.md`.
8. Commit to the active feature branch with a specific message.
9. Report exact changed files, commit and validation status; be explicit about what is not yet possible to verify.

Do not pile dozens of speculative files into the repo without integrating/building them. Prefer increments that compile and have clear acceptance criteria. Do not mark a feature complete merely because interfaces or types have been added.

## 15. Definition of done — full non-VST MixPilot

The work is complete only when:
- Five real MixPilot playback endpoints are visible in Windows and selected independently by applications.
- Each virtual endpoint provides actual audio to its correct channel.
- Physical microphone is captured into MIC.
- Both sends work independently for all six channels.
- MIX BUS is exposed as a real virtual capture device for OBS/Discord.
- HEADPHONES BUS plays on the selected physical output.
- All advertised DSP features actually process signal and have tests.
- Mic noise reduction is real and tested, or it is not advertised as an implemented control.
- Settings and profiles persist and recover after errors/device changes.
- Real meters and latency/dropout diagnostics work.
- Android natively controls the running PC mixer and reconnects without affecting audio.
- Driver/service installer, upgrade, repair, rollback and uninstall are validated and documented.
- CI builds and tests pass, actual app/driver artifacts are inspected, and clean Windows installation has been tested.
- Documentation accurately lists supported Windows versions, limitations, installation steps and security/signing requirements.

A built EXE, APK, attractive UI, mocked device list, or DSP unit tests alone do not satisfy this definition.
