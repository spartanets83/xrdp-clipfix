# xrdp: падение xrdp-chansrv при копировании файлов с длинными именами

**Проблема.** В xrdp 0.9.24 (это же есть в 0.9.27) `clipboard_get_file()` копирует путь из
`text/uri-list` в буферы по 256 байт до декодирования `%XX`. Кириллица кодируется
в 3 раза длиннее (`%D0%98`), поэтому имя из ~43+ русских символов переполняет буфер.
glibc FORTIFY завершает `xrdp-chansrv` через SIGABRT, и в этой сессии перестают
работать буфер обмена, диски и звук. Пример: 2026-10-08 03:01 MDT, файл
«Компания 2025 23.1 Непрерывность деятельности (доп. РД).xlsx».
В upstream это исправлено только в 0.10 (`decode_rfc3986`).

**Исправление.** `clipboard-long-filenames.patch`. Установлен пакет `xrdp 0.9.24-4ubuntu0.1+clipfix1`.
Тест: `test/run.sh` собирает исходный и исправленный `clipboard_file.c` с
`_FORTIFY_SOURCE=3`. Исходный падает с `buffer overflow detected`, исправленный проходит все случаи.

## Если Ubuntu выпустит новую версию xrdp
После `apt upgrade` патч пропадёт. Пересобрать в контейнере:
```
docker run -d --name xrdp-build -v /root/xrdp-clipfix:/work ubuntu:24.04 sleep infinity
docker exec xrdp-build bash -c 'sed -i "s/^Types: deb$/Types: deb deb-src/" /etc/apt/sources.list.d/ubuntu.sources &&
  apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y dpkg-dev devscripts quilt build-essential fakeroot &&
  cd /work/src && apt-get source xrdp && DEBIAN_FRONTEND=noninteractive apt-get build-dep -y ./xrdp-0.9.24 &&
  cd xrdp-0.9.24 && cp /work/clipboard-long-filenames.patch debian/patches/ && echo clipboard-long-filenames.patch >> debian/patches/series &&
  dch -l +clipfix "chansrv: fix crash on long URL-encoded file names" && dpkg-buildpackage -b -uc -us'
docker rm -f xrdp-build
```
Ставить без перезапуска служб, иначе оборвётся текущее RDP-подключение:
```
printf '#!/bin/sh\nexit 101\n' > /usr/sbin/policy-rc.d; chmod +x /usr/sbin/policy-rc.d
dpkg -i --force-confold /root/xrdp-clipfix/src/xrdp_*clipfix*_amd64.deb; rm -f /usr/sbin/policy-rc.d
```

## Поднять упавший chansrv, не выходя из сессии
Признак: `ps -ef | grep chansrv` показывает `[xrdp-chansrv] <defunct>`.
```
D=10                                   # номер дисплея сессии
WM=$(pgrep -f xfce4-session -n)        # любой процесс этой сессии
fusermount -u -z /root/thinclient_drives
cd /root && mapfile -d '' E < /proc/$WM/environ && env -i "${E[@]}" setsid -f /usr/sbin/xrdp-chansrv
```
Затем отключиться от RDP (просто закрыть окно, не «Выход») и подключиться снова.
xrdp подключается к chansrv только в момент подключения клиента.

## 2026-10-10: обрывы при входе и слетающая русская раскладка
- **Обрывы.** unattended-upgrades → needrestart каждое утро перезапускал xrdp.
  При этом systemd удаляет /run/xrdp/sockdir (RuntimeDirectory), а новый sesman
  не знает о старой сессии. Следующий вход создаёт вторую сессию root (:11),
  xfce4-session в ней сразу завершается, и клиента выкидывает.
  Исправлено: `/etc/needrestart/conf.d/xrdp.conf` (override_rc ^xrdp → 0) и `apt-mark hold xrdp`.
  xrdp вручную не перезапускать, пока есть сессия. Если всё же пришлось, старую сессию
  остаётся только закрыть (`xfce4-session-logout --logout` с DISPLAY=:N).
- **Раскладка.** xorgxrdp при каждом подключении ставит XKB из `xrdp_keyboard.ini`.
  Раньше там был просто `us` без опций. Добавлена секция `[rdp_keyboard_us_ru]`
  (us,ru + grp:ctrl_shift_toggle), она должна оставаться последней в файле.
  Оригинал файла: `xrdp_keyboard.ini.orig-20261010`.
  Индикатор раскладки XFCE переключён с «на приложение» на глобальный
  (`xfce4-panel /plugins/plugin-99/group-policy = 0`).
- Проверка без логина: `python3 -I rdp_kbd_probe.py 127.0.0.1 0x419 4 0`, затем
  `journalctl -u xrdp | grep xrdp_load_keyboard_layout`.

## 2026-12-19: не вставляется текст с ноутбука (эмодзи) — clipfix2
В логе chansrv: `Received malformed Unicode paste text from client`. Windows присылает текст
в UTF-16, а xrdp 0.9 кладёт каждую 16-битную единицу в отдельный wchar_t. Символы вне BMP
(эмодзи, часть типографики) приходят суррогатной парой 0xD800–0xDFFF, glibc `wcstombs()`
на ней возвращает −1, и вставка отклоняется целиком. Локаль ни при чём: chansrv сам
ставит C.UTF-8 в `g_init()`.
Исправление: `clipboard-utf16-surrogates.patch` (пара → один символ, одиночный суррогат → U+FFFD).
Пакет `xrdp 0.9.24-4ubuntu0.1+clipfix2` содержит оба патча и собран из локального
`src/xrdp_0.9.24-4ubuntu0.1.dsc` (`dpkg-source -x`, `dch -v ...+clipfix2`, лог `build2.log`).
Тест: `test/test_utf16.c` (запуск описан в его комментарии; нужен исходник с применённым патчем).
Обратное направление (эмодзи с сервера на ноутбук) не исправлено: `clipboard_out_unicode`
обрезает символ до 16 бит.

## 2026-12-21: клики не работают, клавиатура работает

Симптом: после переподключения RDP в терминал можно печатать, но панель, Applications и Chrome не реагируют на мышь.
Причина: xorgxrdp не получил отпускание кнопки, `xinput query-state <id xrdpMouse>` показывает `button[3]=down`,
из-за этого указатель захвачен (XGrabPointer -> AlreadyGrabbed).
Решение без перезапуска сессии: `DISPLAY=:10.0 python3 /root/xrdp-clipfix/release_stuck_mouse.py`
