#pragma once
#include <Arduino.h>

namespace Board {
// LCDWIKI E32R40T / Diymore 4.0-inch ESP32-32E.
constexpr int LcdDc = 2, LcdCs = 15, LcdClock = 14, LcdMosi = 13, LcdMiso = 12;
constexpr int LcdReset = -1, LcdBacklight = 27;
constexpr uint8_t LcdRotation = 3;
constexpr bool LcdInverted = false;
constexpr int TouchCs = 33, TouchIrq = 36;
constexpr int SdClock = 18, SdMiso = 19, SdMosi = 23, SdCs = 5;
constexpr int Sda = 32, Scl = 25;
constexpr int AudioEnable = 4; // Active low. Internal DAC channel 2 is GPIO26.
enum class Expander { Tca9554, Pcf8574, Mcp23008, Mcp23017 };
constexpr Expander KeyboardChip = Expander::Tca9554; // Also PCA9554/PCA9534.
constexpr uint8_t KeyboardAddress = 0x20; // A0-A2 grounded; 0x38 for PCA/PCF A variants.
constexpr bool AudioEnabled = true;
constexpr uint32_t ScreenOffDelayMs = 60 * 1000;
constexpr uint32_t SuspendDelayMs = 3 * 60 * 1000;
constexpr uint64_t SuspendPollUs = 20 * 1000;
static_assert(SuspendDelayMs > ScreenOffDelayMs, "Suspend must follow screen off");
}
