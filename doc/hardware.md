# Hardware documentation

## NodeMCU ESP32S

The board uses an ESP-WROOM-32 module and the original ESP32 chip. It provides 2.4 GHz Wi-Fi, and its GPIO pins use 3.3 V logic.

![NodeMCU ESP32S pinout, with USB at the bottom](../pinouts/nodemcu-esp32s.svg)

The diagram is shown with the USB connector at the bottom. The pin labels are the board pin labels; GPIO numbers are shown for GPIO pins.

- GPIO34–GPIO39 are input-only.
- GPIO6–GPIO11 are used by the module's SPI flash and should not be used for other purposes.
- Strapping pins can affect boot behavior; use them with care.

## LED

Connect the external LED between GPIO23 and GND in series with a resistor (for example, 220 Ω).

## Push button

Connect a momentary push button between GPIO27 and GND. The firmware enables the ESP32's internal pull-up, so no external pull-up resistor is needed. Each press toggles the LED, and the input is debounced in software.

## Wi-Fi scanning

The ESP32 scans for nearby Wi-Fi networks at startup and about every 30 seconds. The serial monitor reports the number of networks found and lists up to 20, including each network's SSID, signal strength (RSSI), channel, and whether it is open or secured.

## Wi-Fi connection and LED control

Configure the Wi-Fi SSID and password under **ESP32 POC Wi-Fi** in the SDK Configuration Editor or `menuconfig`. The settings are stored in the local `sdkconfig`; do not commit credentials.

The ESP32 connects in station mode and starts an HTTP server advertised through mDNS as `esp32.local`. From a device on the same network, open `http://esp32.local/` to switch the LED on or off. The serial monitor also prints the device's IP address as a fallback if mDNS name resolution is unavailable. The server has no authentication, so use it only on a trusted local network.

The web page also has a brightness slider from 0% to 100%; changes are sent over WebSocket without reloading the page. The physical button continues to toggle the LED. The page source is `main/index.html` and is embedded into the firmware at build time. WebSocket support for the brightness and frequency sliders is enabled automatically by the project configuration.

The LED turns on after the components are initialized. Since Wi-Fi connects asynchronously, this does not indicate that the network connection is ready.

## AD9850 sine-wave generator

Connect the AD9850 module as follows:

| AD9850 module | ESP32 |
| --- | --- |
| RESET | GPIO32 |
| DATA (D7) | GPIO33 |
| FQ_UD | GPIO25 |
| W_CLK | GPIO26 |
| GND | GND |

![Typical AD9850 module pinout, with oscillator at the bottom](../pinouts/ad9850.svg)

Use the module's sine-wave output. The firmware assumes a 125 MHz reference oscillator. The generator starts at 16,000 Hz, and the web page adjusts it from 16,000 to 20,000 Hz in 1 Hz steps. The setting is not persisted across restarts. Actual output accuracy depends on the reference oscillator.

## X9C103S volume control

The X9C103S is a 10 kΩ digital potentiometer used to control the signal level. Its digital control pins connect to the ESP32 as follows:

| X9C103S module | ESP32 |
| --- | --- |
| CS | GPIO17 |
| INC | GPIO16 |
| U/D | GPIO4 |
| GND | GND |

Power the module at its specified supply voltage. The module pinout also shows its analog terminals, VL, VW, and VH.

![X9C103S module pinout](../pinouts/x9c103s.svg)

The web page's volume slider sets a target level from 0% to 100%. The target starts at 0% after boot and is not saved across restarts. Changes to the target are smoothed over 400 ms. The signal level follows a repeating two-second envelope: a one-second on phase with a 200 ms attack, 600 ms sustain, and 200 ms release, followed by one second off. The envelope is updated every 10 ms.

![Volume envelope and target-level transition](volume-envelope.svg)
