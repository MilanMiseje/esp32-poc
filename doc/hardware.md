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
