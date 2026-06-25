# LoRa 30km Voice Communicator

This project provides a robust framework for transmitting and receiving real-time voice over long distances using LoRa. It uses the ESP32 microcontroller, I2S audio peripherals, and the Codec2 audio compression library.

## Hardware Requirements
- **ESP32 Development Board** (NodeMCU-32S, ESP32-WROOM, etc.)
- **LoRa Module:** Ebyte E22-400M30S (1 Watt / 30dBm for 433MHz) or similar SX1262-based module.
- **Microphone:** INMP441 (I2S omnidirectional mic).
- **Speaker DAC:** MAX98357A (I2S Class D Amplifier) + Speaker.
- **Antenna:** High-gain Yagi or Fiberglass antenna for maximum range.

## Wiring Guide

### 1. LoRa Module (SPI to ESP32)
*   **VCC** -> 3.3V (Note: 1W modules often need a dedicated 5V power supply for the PA, check your module's datasheet!)
*   **GND** -> GND
*   **NSS** -> GPIO 5
*   **DIO1** -> GPIO 2
*   **NRST** -> GPIO 15
*   **BUSY** -> GPIO 4
*   **MISO** -> GPIO 19
*   **MOSI** -> GPIO 23
*   **SCK**  -> GPIO 18

### 2. INMP441 Microphone (I2S Input)
*   **VDD** -> 3.3V
*   **GND** -> GND
*   **L/R** -> GND (Selects Left channel)
*   **WS**  -> GPIO 25
*   **SCK** -> GPIO 26
*   **SD**  -> GPIO 33

### 3. MAX98357A Amplifier (I2S Output)
*   **VIN** -> 5V (or 3.3V)
*   **GND** -> GND
*   **LRC/WS** -> GPIO 27
*   **BCLK** -> GPIO 14
*   **DIN** -> GPIO 32

### 4. Push-To-Talk (PTT) Button
*   One leg of the button to **GPIO 0**
*   Other leg of the button to **GND**
*(GPIO 0 is normally the BOOT button on the ESP32 board, meaning you can just press the BOOT button to talk if you don't want to wire an external switch!)*

## Installation & Flashing

This project uses **PlatformIO**. 

1. Install Visual Studio Code and the PlatformIO extension.
2. Open the `LoRa_Voice_Comm` folder in PlatformIO.
3. The `platformio.ini` file will automatically download the necessary libraries (`RadioLib` and `ESP32_Codec2`).
4. Connect your ESP32 via USB.
5. Click **Build** and then **Upload**.

## Usage
1. Flash this code to **two** identical ESP32 setups.
2. Ensure both have their antennas connected securely before powering on (transmitting without an antenna will destroy the 1W LoRa module).
3. Hold the BOOT button (or your wired PTT button) to talk.
4. Release the button to listen.
