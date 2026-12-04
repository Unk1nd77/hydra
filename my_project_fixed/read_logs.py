#!/usr/bin/env python3
"""Чтение журнала прибора с последовательного порта.

Использование: read_logs.py [ПОРТ] [СКОРОСТЬ]
По умолчанию /dev/ttyUSB0 и 115200 — скорость журнала прошивки (CONFIG_CONSOLE_UART_BAUDRATE).
Первые строки загрузчика ESP8266 идут на 74880 и на 115200 выглядят мусором — это нормально.
"""
import sys
import time

import serial

port = sys.argv[1] if len(sys.argv) > 1 else "/dev/ttyUSB0"
baud = int(sys.argv[2]) if len(sys.argv) > 2 else 115200

try:
    ser = serial.Serial(port, baud, timeout=1)
except Exception as e:
    print(f"Не открыть {port}: {e}")
    sys.exit(1)

print(f"Журнал с {port} на {baud} бод, выход — Ctrl+C")
try:
    while True:
        if ser.in_waiting > 0:
            print(ser.read(ser.in_waiting).decode("utf-8", errors="replace"), end="", flush=True)
        time.sleep(0.01)
except KeyboardInterrupt:
    print("\nВыход")
finally:
    ser.close()
