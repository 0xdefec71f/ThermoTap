# ThermoTap

ThermoTap steuert mit einem D1 Mini (ESP8266) und einem Servo zwei Tasten über MQTT. Das Servosignal liegt auf D2. Die eingebaute LED zeigt WLAN- und MQTT-Aktivität an.

## Einrichtung

1. Öffne das Projekt in PlatformIO.
2. Trage in `src/main.cpp` WLAN und MQTT-Broker einschließlich Port und Zugangsdaten ein. Entferne persönliche Werte vor der Veröffentlichung.
3. Passe die Servopositionen und Zeiten in `src/main.cpp` an deine Mechanik an. Beim Start führt der Servo einen Bewegungstest aus.
4. Lade die Firmware mit dem PlatformIO-Profil `d1_mini` hoch. Der serielle Monitor läuft mit 115200 Baud.

## MQTT

Sende `true`, `on` oder `1` an `thermotap/trigger`. Die Großschreibung spielt keine Rolle. In den ersten fünf Sekunden nach dem MQTT-Verbindungsaufbau und während einer Bewegung ignoriert ThermoTap Befehle. Gespeicherte Nachrichten lösen beim Abonnieren keine Bewegung aus.

ThermoTap setzt den Trigger im Ruhezustand beim Verbinden und nach der Tastensequenz auf `false` zurück. Unter `thermotap/status/+` meldet das Gerät IP, MAC, Neustartgrund und Firmwareversion sowie alle fünf Minuten RSSI und Laufzeit.
