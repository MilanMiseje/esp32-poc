# ESP Proof of Concepts

## Purpose

This repository contains standalone proof-of-concept projects for the ESP32.

## Development Board

See [doc/hardware.md](doc/hardware.md) for detailed hardware documentation.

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
