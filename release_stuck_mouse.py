#!/usr/bin/env python3
"""Отпускает кнопки мыши, "залипшие" в нажатом состоянии в сессии xrdp.
Признак: клавиатура работает, клики по панели и окнам - нет.
Запуск: DISPLAY=:10.0 python3 /root/xrdp-clipfix/release_stuck_mouse.py
"""
import ctypes as C, re, subprocess
def sh(*a): return subprocess.run(a, capture_output=True, text=True).stdout
ids = [int(m) for m in re.findall(r'xrdpMouse\s+id=(\d+)', sh('xinput', 'list'))]
X, Xi, Xt = C.CDLL('libX11.so.6'), C.CDLL('libXi.so.6'), C.CDLL('libXtst.so.6')
X.XOpenDisplay.restype = C.c_void_p
Xi.XOpenDevice.restype = C.c_void_p
d = C.c_void_p(X.XOpenDisplay(None))
if not d.value: raise SystemExit('нет доступа к DISPLAY')
for i in ids:
    down = [int(b) for b in re.findall(r'button\[(\d+)\]=down', sh('xinput', 'query-state', str(i)))]
    print(f'xrdpMouse id={i}: нажаты кнопки {down or "нет"}')
    if not down: continue
    dev = C.c_void_p(Xi.XOpenDevice(d, C.c_ulong(i)))
    for b in down:
        Xt.XTestFakeDeviceButtonEvent(d, dev, C.c_uint(b), 0, None, 0, C.c_ulong(0))
    X.XSync(d, 0)
    Xi.XCloseDevice(d, dev)
    left = re.findall(r'button\[(\d+)\]=down', sh('xinput', 'query-state', str(i)))
    print('  после отпускания:', left or 'все отпущены')
X.XCloseDisplay(d)
