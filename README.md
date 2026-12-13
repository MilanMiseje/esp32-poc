# ESP Proof of Concepts

## Purpose

This repository contains small, standalone proof-of-concept projects for the ESP32. The goal is to explore the board's hardware and features step by step. We start by controlling an external LED, then add a simple HTTP server to control it.

## Development Board

The board is a **NodeMCU ESP32S** with an **ESP-WROOM-32** module and the original ESP32 chip. It provides 2.4 GHz Wi-Fi and GPIO pins with 3.3 V logic levels.

The external LED will be connected to **GPIO23** in series with a resistor (for example, 220 Ω), then to GND.

Connect a momentary push button between **GPIO27** and GND. The firmware enables the ESP32's internal pull-up for the button input, so no external pull-up resistor is needed. Each press toggles the LED; the input is debounced in software.

The LED turns on when the components have initialized. Wi-Fi connects asynchronously, so this does not indicate that the network connection is ready.

**Wi-Fi and HTTP LED control**

Before building, open **SDK Configuration Editor** or run **menuconfig**. Under **ESP32 POC Wi-Fi**, set the Wi-Fi SSID and password. These settings are kept in the local, git-ignored `sdkconfig`; do not commit credentials.

The ESP32 connects in station mode and advertises its HTTP server with mDNS as `esp32.local`. Once connected, open `http://esp32.local/` from a device on the same network to turn the LED on or off and adjust its brightness without reloading the page. The serial monitor also prints the device IP address as a fallback if the hotspot or client does not resolve mDNS names. The brightness slider sends updates over a WebSocket connection. The button continues to work as well. The server has no authentication, so use it only on a trusted local network.

The control page source is in `main/index.html` and is embedded into the firmware at build time. WebSocket support for the brightness and frequency sliders is enabled automatically by the project configuration.

**AD9850 sine-wave generator**

Connect an AD9850 module as follows:

| AD9850 module | ESP32 |
| --- | --- |
| RESET | GPIO32 |
| DATA (D7) | GPIO33 |
| FQ_UD | GPIO25 |
| W_CLK | GPIO26 |
| GND | GND |

![Typical AD9850 module pinout, with oscillator at the bottom](pinouts/ad9850.svg)

Use the module's sine-wave output. The code assumes a 125 MHz reference oscillator. The generator starts at 16,000 Hz and the web page adjusts it from 16,000 to
20,000 Hz in 1 Hz steps. The setting is not persisted across restarts. Actual
output accuracy depends on the reference oscillator.

### Pinout

The diagram is shown with the USB connector at the bottom. The pin labels are the board pin labels; GPIO numbers are shown for GPIO pins.

![NodeMCU ESP32S pinout, with USB at the bottom](pinouts/nodemcu-esp32s.svg)
_Note_:
  - GPIO34–GPIO39 are input-only,
  - GPIO6–GPIO11 are used by the module's SPI flash and should not be used for other purposes,
  - Strapping pins can affect boot behavior; use them with care.

## Development Environment

- Windows
- Visual Studio Code with the Espressif ESP-IDF extension
- ESP-IDF 6.1
- CMake and Ninja, used by ESP-IDF

The project is built, flashed, and monitored using the ESP-IDF tools in VS Code.

## Create an ESP-IDF Project

1. Close any open folders.
2. In **ESP-IDF Explorer**, select **New Project Wizard** under **Advanced**.
3. Select the `sample_project` template from the list and complete the wizard form.
4. Open the project folder.
5. Connect the ESP32 board via USB.
6. In **ESP-IDF Explorer**, select **Select Port to Use** and choose the board's COM port.
7. Select **Build Project**. After a successful build, select **Flash Device** to upload the project, and then select **Monitor Device** to view the serial output. Alternatively, use **Build, Flash and Monitor** to run all steps together.
