# Materials list

[Español](MATERIALES.md) · English · [Project README](README.en.md)

Toy cash register for the 4-inch Diymore E32R40T. References correspond to the assembly documented in the README.

## Main components

| Quantity | Component | Reference and specifications |
|---:|---|---|
| 1 | Touchscreen board | Diymore E32R40T, ESP32-32E, 4-inch resistive LCD, microSD slot and integrated amplifier |
| 1 | I2C I/O expander | Gerui CJMCU-2317, MCP23017, 3.3 V supply |
| 15 | Push buttons | Normally open momentary switches. The existing toy keypad switches can be reused |
| 15 | Diodes | 1N4148 signal diode, axial DO-35 package, one per switch |
| 4 | Resistors | 10 kΩ, 1/4 W, one per keypad column |
| 1 | Speaker | 4 Ω, 3 W, with a connector compatible with the board's SPEAKER socket |
| 1 | microSD card | FAT32. Required for custom catalog photos and sounds. Recommended for 32 kHz PCM audio |
| 1 | I2C cable | Four conductors for P4, with a compatible 1.25 mm pitch connector and connections to the expander |
| 1 | USB-C cable | Data cable for programming and USB power |
| As needed | Wiring and insulation | Flexible wire, solder, heat shrink and perfboard if needed |

## Purchase links

| Component | Link |
|---|---|
| Speaker | [Amazon ES · B0GVJL8PCC](https://www.amazon.es/dp/B0GVJL8PCC) |
| Gerui MCP23017 I2C expander | [Amazon ES · B0F43T79F6](https://www.amazon.es/dp/B0F43T79F6) |
| Keypad switches | [Amazon ES · B0H6Q6D7XD](https://www.amazon.es/dp/B0H6Q6D7XD) |
| 1N4148 diodes | [Amazon ES · B0CKRMK45V](https://www.amazon.es/dp/B0CKRMK45V) |
| 10 kΩ resistors | [Amazon ES · B0CL9KXXZB](https://www.amazon.es/dp/B0CL9KXXZB) |
| Batteries | [Amazon ES · B0F99KLK2Y](https://www.amazon.es/dp/B0F99KLK2Y) |

Check the speaker's 4 Ω, 3 W variant and connector before ordering. Check that the switches are normally open and momentary, the diodes are 1N4148 and the resistors are 10 kΩ. For batteries, verify voltage, dimensions and connector polarity.

## Keypad wiring

### Board and expander

| Diymore P4 | MCP23017 CJMCU-2317 |
|---|---|
| 1 · 3.3 V | VCC |
| 2 · SDA / GPIO32 | SDA |
| 3 · SCL / GPIO25 | SCL |
| 4 · GND | GND |

Check the pin numbers and orientation on your board before plugging it in. RESET must be at 3.3 V if the module does not connect it internally. INT may remain unconnected. Check the module's A0–A2 address resistors.

### Switch, diode and resistor

![Full 15-key MCP23017 wiring diagram](referencias/Teclado-conexion.en.svg)

Connect each column to 3.3 V through a 10 kΩ resistor. Each switch connects its column to its row through a 1N4148 diode. The diode band faces the row. Repeat the switch and diode for each occupied position.

### Keypad matrix

| Row | C1 · GPA4 | C2 · GPA5 | C3 · GPA6 | C4 · GPA7 |
|---|---|---|---|---|
| F1 · GPA0 | Cereal | 3 | 2 | 1 |
| F2 · GPA1 | Fruit | 6 | 5 | 4 |
| F3 · GPA2 | Bakery | 9 | 8 | 7 |
| F4 · GPA3 | Milk | TOTAL | Unused | 0 |

The columns follow this project's wiring order. The program activates one row at a time and reads the four columns. Use port A of the MCP23017.

To check the wiring, open the serial monitor at 115200 baud and press each key. For example, key 1 should report `TeclaFisica F1 C4 = 1`.

## Optional portable power

| Quantity | Component | Reference and specifications |
|---:|---|---|
| 1 | Protected lithium battery | Single-cell LiPo, 3.7 V nominal and 4.2 V maximum charge. The assembly uses 3000 mAh |
| 1 | Battery cable | Compatible 1.25 mm pitch BAT connector. Verify polarity against the board markings |
| 1 | USB power supply | Regulated 5 V with sufficient current for the board and charging |

## Manufacturer references

- [Diymore / LCDWIKI E32R40T](https://www.lcdwiki.com/4.0inch_ESP32-32E_Display)
- [Board schematic](https://www.lcdwiki.com/res/E32R40T/4.0inch_ESP32-32E_E32R40T_E32N40T_Schematic.pdf)
- [Microchip MCP23017](https://www.microchip.com/en-us/product/MCP23017)
- [Nexperia 1N4148](https://www.nexperia.com/product/1N4148)

## Assembly notes

- Power the expander at 3.3 V. See the [wiring section](README.en.md#diymore-connections) for row, column and diode orientation.
- Check RESET and address inputs against the module revision.
- Connect both speaker wires to SPEAKER. Neither should connect to GND.
- The board includes the amplifier and battery charging circuit. The current assembly needs no DFPlayer Mini.
- Secure the protected battery inside the enclosure. Insulate solder joints and keep small parts out of a child's reach.
