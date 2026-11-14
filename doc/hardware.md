# Hardware documentation

## NodeMCU ESP32S

The board uses an ESP-WROOM-32 module. Its GPIO pins use 3.3 V logic.

![NodeMCU ESP32S pinout, with USB at the bottom](../pinouts/nodemcu-esp32s.svg)

GPIO34–GPIO39 are input-only. GPIO6–GPIO11 are used by the module's SPI flash. Strapping pins can affect boot behavior.
