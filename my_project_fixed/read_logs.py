#!/usr/bin/env python3
import serial
import time
import sys

try:
    # Открываем последовательный порт с правильной скоростью
    ser = serial.Serial('/dev/ttyACM0', 74880, timeout=1)
    print("Читаем логи с ESP8266 на скорости 74880 baud...")
    print("Нажмите Ctrl+C для выхода")
    
    while True:
        if ser.in_waiting > 0:
            data = ser.read(ser.in_waiting)
            try:
                # Пытаемся декодировать как UTF-8
                text = data.decode('utf-8', errors='ignore')
                print(text, end='')
            except:
                # Если не получается декодировать, выводим как есть
                print(data, end='')
        time.sleep(0.01)
        
except KeyboardInterrupt:
    print("\nВыход...")
    ser.close()
except Exception as e:
    print(f"Ошибка: {e}")
    sys.exit(1)
