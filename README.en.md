# My grocery store — 4-inch Diymore

[Español](README.md) · English

Standalone version for the **E32R40T / ESP32-32E 4-inch board**, with an ST7796S LCD, XPT2046 resistive touch and built-in audio amplifier. Built with Arduino C++ and PlatformIO in VS Code.

See the [materials and references](MATERIALS.en.md) to assemble the till.

## Credits and contributions

The original toy cash register design is by [Mike.stl on MakerWorld](https://makerworld.com/es/@mike.stl).

The electronics, redesign of part of the enclosure to fit the 4-inch screen, and system programming are Carmelo Rodrigo's contributions to this adaptation.

## Features

- Toy cash register with integer prices up to five digits, animated products and a six-digit total.
- Fifteen physical buttons or a touchscreen keypad, demo mode, three games and hidden settings. Swipe up or left from the till to open Options, and down or right to return. You can also tap the bottom hint.
- Spanish, Catalan and English. TOTAL announces the exact amount and the end of the purchase.
- Internal audio with 240 IMA ADPCM tracks at 16 kHz, balanced voice levels and DAC playback in a dedicated task. A microSD is optional for built-in voices.
- Backlight timeout and light sleep after inactivity. Touch or press a key to wake the till. Sleep uses periodic polling, so the first key may need to be pressed again if the serial monitor is in use.

## Getting started

1. Open this folder in VS Code and connect the Diymore board over USB-C.
2. Run **Diymore: compilar** and **Diymore: cargar por USB**.
3. On first boot, touch the three calibration crosses and release after each one. Calibration is stored in NVS.
4. To repeat calibration, send `R` from the serial monitor at 115200 baud.

VS Code tasks use the local `.venv` if available. On the original development computer they can reuse the tools in the sibling `CajaRegistradora` folder. The source, configuration, assets and build are independent. You can also use PlatformIO's global environment. To install the tools locally on Windows

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install platformio imageio-ffmpeg pillow
```

The Diymore build uses `max_app_4MB.csv` with no OTA partition to accommodate the internal audio. The interface is scaled by 1.5 while preserving proportions. Artwork is composed at 144 × 144 physical pixels, with soft shadows and banded transfers to limit RAM use. The mascot and antialiased DejaVu Sans Bold text also render at native resolution. Regenerate the font with `python tools/generate_ui_fonts.py`.

## Shopping with the keypad

Press a category key to see up to nine numbered products with their pictures and prices. Press a number from 1 to 9 or tap a card to add it to the receipt. If there are more products, press the same category again or use the on-screen arrows. Press 0 to return to the receipt. **TOTAL** completes the purchase and announces the amount. When there are more than three lines, use the arrows to scroll through the receipt.

## Local catalog from a phone

1. Touch both bottom corners to open Settings, then press **WEB**.
2. Connect your phone to the **CajaRegistradora** Wi-Fi using the password shown on the till.
3. Open `http://192.168.4.1` in the browser. Stay connected if the phone warns that the network has no internet.
4. Save integer euro prices or add products with a name and category. The catalog holds 32 products including the 14 built-in ones. Under **Imagen**, select a drawing or upload a JPG/PNG. Adjust the crop in the preview and save. Photos are stored on the microSD in `/caja-img`. The original drawing or mascot is used if a photo is missing.
5. Press **Volver a la caja** on the website or **CAJA** on the screen. New products appear first in their category. The network closes after 15 minutes of inactivity on the home network or five minutes without devices connected to the till's access point. The catalog persists after power off, and recorded sales retain their amounts.

To use your home network, open **Opciones → Ajustes → WEB → REDES** on the screen. Select a 2.4 GHz Wi-Fi network and enter the password using the touchscreen keyboard. The till saves the network after connecting. Open the address shown on the screen from any device on the same network. The username is `caja` and the password is the till's PIN. If the home network fails, the Diymore offers its own Wi-Fi again. The catalog website also provides **Configurar Wi-Fi**.

For custom products you can edit names in each language and attach an MP3 or WAV recording of up to 3 seconds per language. If a translation is missing, the primary name is displayed. If a recording is missing for the active language, playback is skipped. **Eliminar producto** asks for confirmation and removes the custom record, photo and audio files.

## Diymore connections

According to the E32R40T schematic, I2C uses the four-pin, 1.25 mm pitch P4 connector. Identify pins by function and number and check the orientation of your actual connector before connecting it.

| Diymore P4 | Signal | I2C expander |
|---|---|---|
| 1 | VCC3V3 | VCC / VDD (3.3 V) |
| 2 | SDA, GPIO32 | SDA |
| 3 | SCL, GPIO25 | SCL |
| 4 | GND | GND |

**Configured expander** is the Gerui MCP23017 CJMCU-2317. Power the module at 3.3 V to match ESP32 logic levels. `KeyboardAddress = 0` automatically searches for one device between `0x20` and `0x27`. On CJMCU-2317 boards with built-in address resistors, leave A0, A1 and A2 unconnected (usually `0x20`). If your revision lacks these resistors, set the levels according to its schematic. If multiple devices are in that range, configure the address explicitly. The serial monitor reports the detected address.

Select `KeyboardChip` and `KeyboardAddress` in `include/board.h`.

| Expander | Configuration | Address with A0–A2 grounded |
|---|---|---|
| TCA9554, PCA9554, PCA9534 | `Expander::Tca9554` | `0x20` |
| PCA9554A / PCA9534A | `Expander::Tca9554` | `0x38` |
| PCF8574 | `Expander::Pcf8574` | `0x20` |
| PCF8574A | `Expander::Pcf8574` | `0x38` |
| MCP23008 | `Expander::Mcp23008` | `0x20` |
| MCP23017 | `Expander::Mcp23017` (use port A, GPA0–GPA7) | `0x20` |

For MCP23008 and MCP23017, connect RESET to 3.3 V if the module does not do so internally. INT can remain unconnected. The project uses eight I/O pins, on port A for the MCP23017.

The keypad follows the actual Diymore wiring with reversed columns.

| | C1 (P4/GPA4) | C2 (P5/GPA5) | C3 (P6/GPA6) | C4 (P7/GPA7) |
|---|---|---|---|---|
| F1 (P0/GPA0) | Cereal | 3 | 2 | 1 |
| F2 (P1/GPA1) | Fruit | 6 | 5 | 4 |
| F3 (P2/GPA2) | Bakery | 9 | 8 | 7 |
| F4 (P3/GPA3) | Milk | TOTAL | Unused | 0 |

Each column has a 10 kΩ pull-up to 3.3 V. Each of the fifteen switches has a 1N4148 diode in series, with the cathode band toward the row. The MCP23017 also enables internal pull-ups on the columns. The serial monitor accepts `M` to switch between the till and Options and logs each press as `TeclaFisica F1 C4 = 1`.

The audio uses the integrated amplifier (GPIO4 active-low enable, GPIO26 DAC). Connect the 4 Ω, 3 W speaker directly to the two-pin SPEAKER connector. Neither speaker output should be connected to GND. The amplifier delivers up to approximately 2 W at 4 Ω with 5 V power. The battery uses the 1.25 mm BAT connector, 3.7 V nominal and 4.2 V charging voltage. Verify polarity before connecting. USB-C accepts regulated 5 V and charges the battery via the onboard TP4054.

## High-quality audio on microSD

1. Use a FAT32-formatted microSD card.
2. Copy `audio/SD/caja32.pcm` to the card's root (8.5 MB).
3. Turn off the Diymore, insert the card and turn it on again.
4. The serial monitor reports `Audio microSD: PCM 32000 Hz listo` when the card is ready. If it is absent or invalid, the built-in voices are used.

The card stores the Spanish, Catalan and English tracks. Its independent SPI uses SCK 18, MISO 19, MOSI 23 and CS 5. After changing MP3s, regenerate the card file with `python tools/prepare_sd_audio.py`.

## Audio and artwork

The original MP3s are in `audio/MP3`. ES and EN voices are generated by `audio/generar.ps1` on Windows. The Catalan voice uses Piper and the `ca_ES-upc_ona-medium.onnx` model with its JSON file in `.venv/voice-models`. The amount vocabulary is in `audio/cobro.json`. After editing voices, run `python tools/prepare_audio.py` with `imageio-ffmpeg` installed and rebuild. Illustrations are in `src/product_icons.cpp` and can be regenerated with `python tools/generate_icons.py` and Pillow.

## Sources

- [E32R40T specification](https://www.lcdwiki.com/4.0inch_ESP32-32E_Display)
- [Official electrical schematic](https://www.lcdwiki.com/res/E32R40T/4.0inch_ESP32-32E_E32R40T_E32N40T_Schematic.pdf)
- [TCA9554](https://www.ti.com/product/TCA9554), [PCA9554](https://www.nxp.com/products/interfaces/ic-spi-i3c-interface-devices/general-purpose-i-o-gpio/8-bit-ic-bus-and-smbus-i-o-port-with-interrupt%3APCA9554_PCA9554A), [PCF8574](https://www.nxp.com/products/PCF8574_74A), [MCP23008](https://www.microchip.com/en-us/product/mcp23008), [MCP23017](https://www.microchip.com/en-us/product/MCP23017)

## 3D-printable enclosure

[Download the enclosure STL assembly for the 4-inch screen](modelos-3d/Conjunto_caja_4pulgadas.stl).

[View the screen enclosure assembly breakdown PDF](modelos-3d/cajaregistradora.pdf).
