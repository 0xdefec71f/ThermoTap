# ThermoTap

![PlatformIO](https://img.shields.io/badge/PlatformIO-E36F25?logo=platformio\&logoColor=white)
![ESP8266](https://img.shields.io/badge/ESP8266-1769AA)
![ESP32](https://img.shields.io/badge/ESP32-1769AA)
![MQTT](https://img.shields.io/badge/MQTT-660066?logo=mqtt\&logoColor=white)
![Firmware 1.2.0](https://img.shields.io/badge/Firmware-1.2.0-27834A)
[![License CC BY-NC-SA 4.0](https://img.shields.io/badge/License-CC%20BY--NC--SA%204.0-B54732)](LICENSE)

This project was born after Volkswagen decided to shut down the API that allowed users to retrieve vehicle data and send control commands. What you see here is the ridiculous effort that a VW user has to take to control their auxiliary heater via home automation. In my case ioBroker via MQTT.

Remember: **Next time you buy a car, vote with your wallet!**

<p align="center">
  <a href="./images/front.jpg"><img src="./images/front.jpg" width="400"></a>
</p>


ThermoTap uses a Wemos D1 Mini (ESP8266) and a servo motor to press two buttons in sequence when it receives an MQTT command. The servo signal pin is D2. The built-in LED indicates Wi-Fi and MQTT activity.

## Demo

<p align="center">
  <img src="./images/demo.gif" width="400"><br>
  <strong>Hey Alexa... Audi heater on!</strong>
</p>

## Hardware

<p align="center">
  <a href="./images/3d_case.png"><img src="./images/3d_case.png" width="45%"></a>
  <a href="./images/3d_case2.png"><img src="./images/3d_case2.png" width="50%"></a>
</p>

You can download 3D printable data here for the matching remote case: <a href="https://makerworld.com/de/models/3856213-thermotap-audi-remote-auxiliary-heater-trigger"><https://makerworld.com/de/models/3856213-thermotap-audi-remote-auxiliary-heater-trigger></a>

It is designed to hold a Webasto remote from Audi. I recommend to glue some soft rubber at the back of the remote hole to give the remote some grip and hold it tight.

<p align="center">
  <a href="./images/wiring.jpg"><img src="./images/wiring.jpg" width="400"></a>
</p>

Case and code are setup for an ESP8266. You could also use a ESP32-C3 SuperMini and port the settings. I used a MG90S servo motor in the 180° version. The Signal is generated via pwm on pin D2. Do not use D4 (LED) or D3 (boot).

<p align="center">
  <a href="./images/servo.jpg"><img src="./images/servo.jpg" width="50%"></a>
  <a href="./images/top.jpg"><img src="./images/top.jpg" width="40%"></a>
</p>

<p align="center">
  <a href="./images/back1.jpg"><img src="./images/back1.jpg" width="50%"></a>
  <a href="./images/back2.jpg"><img src="./images/back2.jpg" width="40%"></a>
</p>

## Setup

1. Open the project in PlatformIO.
2. In `src/main.cpp`, enter your Wi-Fi network name and password, along with the MQTT broker address, port, and credentials.
3. If necessary, adjust the servo positions and timing in `src/main.cpp` to suit your hardware. The servo runs a short movement test at powerup.
4. Upload the firmware using the `d1_mini` PlatformIO environment. If you want to read the debug output on comport, set the serial monitor to 115200 baud.

## Web interface

The web interface is enabled by default. Anyone who can reach the device on port 80 can view its status and trigger the servo without signing in. Use a trusted local network and keep port 80 off the public internet.

Open `http://<device-ip>/` address in a browser on the same network.

<p align="center">
  <a href="./images/webinterface.png"><img src="./images/webinterface.png" width="40%"></a>
</p>

To disable the dashboard and both HTTP endpoints, set `#define ENABLE_WEB_INTERFACE false` at the top of `src/main.cpp`, then rebuild and upload the firmware. MQTT remains available.

The dashboard refreshes every two seconds. **Trigger heater** runs the same button sequence as MQTT, even when the broker is offline. The device rejects additional triggers during the boot test and while a sequence is running. The web button does not wait for the MQTT connection guard.

## MQTT

Publish `true`, `on`, or `1` to `thermotap/trigger` to start the sequence. Commands are case-insensitive. ThermoTap ignores commands for the first five seconds after connecting to the MQTT broker and while the servo is moving. Retained messages received when subscribing do not trigger movement.

Subscribe to `thermotap/status/+` to receive all seven status values. ThermoTap publishes all values, including the trigger reset, with QoS 0 and retain enabled. Send trigger commands without retain.

The 20-second MQTT keepalive runs independently of the five-minute status updates. If the broker detects an unexpected disconnect, it publishes ThermoTap's retained Last Will (`false`). The `alive` value describes the MQTT connection only. It cannot confirm whether the heater is running.

<br />

| Topic | Direction | Example payload | When |
| --- | --- | --- | --- |
| `thermotap/trigger` | To device | `true`, `on`, or `1` | Start the button sequence |
| `thermotap/trigger` | From device | `false` | On MQTT connection if idle and after each button sequence |
| `thermotap/status/alive` | Device or broker | `true` / `false` | Device sends `true` on connection and every five minutes. Broker sends `false` on unexpected disconnect. |
| `thermotap/status/ip` | From device | `192.168.178.42` | On MQTT connect |
| `thermotap/status/mac` | From device | `02:AB:00:23:56:42` | On MQTT connect |
| `thermotap/status/restart_reason` | From device | `Power On` | On MQTT connect |
| `thermotap/status/fw_version` | From device | `1.2.0` | On MQTT connect |
| `thermotap/status/rssi` | From device | `-62` (dBm) | On MQTT connection and every five minutes |
| `thermotap/status/uptime` | From device | `70T06:45:52` (days`T`HH:MM:SS) | On MQTT connection and every five minutes |

## LED status

| Built-in LED | Meaning |
| --- | --- |
| Blinks (300 ms on, 300 ms off) | The D1 Mini is waiting for Wi-Fi or trying to reconnect. |
| Stays on for 3 seconds | Wi-Fi has connected. |
| Flashes briefly (80 ms) | ThermoTap received an MQTT message or queued one for sending. |
| Off | Wi-Fi is connected and no activity is being displayed. The MQTT broker may still be offline. |

## Disclaimer

ThermoTap is an independent DIY project. It is not affiliated with or endorsed by Volkswagen, Audi, or Webasto.

ThermoTap presses buttons on the remote. It cannot verify whether the vehicle received the command or whether the heater is running. A trigger reset to `false` does not confirm the heater's state. Check the vehicle and heater manuals before enabling remote operation. You are responsible for the installation and use of your device.

## License

The original ThermoTap firmware, 3D models, and documentation are licensed under [Creative Commons Attribution-NonCommercial-ShareAlike 4.0 International (CC BY-NC-SA 4.0)](https://creativecommons.org/licenses/by-nc-sa/4.0/).

You may share and adapt these materials for noncommercial purposes. Give credit, link to the license, and indicate any changes. If you share an adaptation, use the same license or a compatible license permitted by CC BY-NC-SA 4.0. See [LICENSE](LICENSE) for details.
