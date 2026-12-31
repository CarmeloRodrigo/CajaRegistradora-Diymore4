# Mi supermercado — diymore 4 pulgadas

Español · [English](README.en.md)

Versión independiente para **E32R40T / ESP32-32E de 4 pulgadas**, con LCD ST7796S, táctil resistivo XPT2046 y amplificador de audio integrado. Utiliza Arduino C++ y PlatformIO en VS Code.

Consulta la [lista de materiales y referencias](MATERIALES.md) para montar la caja.

## Créditos y contribuciones

El diseño original de la caja registradora es obra de [Mike.stl en MakerWorld](https://makerworld.com/es/@mike.stl).

La electrónica, el rediseño de parte de la caja para incorporar la pantalla de 4 pulgadas y la programación del sistema son aportaciones de Carmelo Rodrigo a esta adaptación.

## Funciones

- Caja registradora con precios enteros de hasta cinco cifras, productos animados y total de seis cifras.
- Quince botones físicos o teclado táctil, modo DEMO, tres juegos y ajustes ocultos. Desliza desde la caja hacia arriba o hacia la izquierda para abrir Opciones; desliza hacia abajo o hacia la derecha para regresar. También puedes tocar la indicación inferior.
- Español, catalán e inglés. TOTAL anuncia el importe exacto y la compra terminada.
- Audio desde la memoria interna, con 240 pistas IMA ADPCM a 16 kHz, con nivel de voz equilibrado y reproducción DAC en una tarea dedicada. No requiere microSD.
- Apagado de la luz y suspensión ligera por inactividad, con reactivación mediante toque o tecla. La suspensión usa sondeo periódico; si se usa el monitor serie durante el reposo, puede ser necesario repetir la primera tecla.

## Puesta en marcha

1. Abre esta carpeta en VS Code y conecta la diymore por USB-C.
2. Ejecuta **Diymore: compilar** y **Diymore: cargar por USB**.
3. En el primer inicio, toca las tres cruces de calibración del panel táctil y suelta después de cada una. Se guardará en la memoria NVS.
4. Para repetir la calibración, envía `R` desde el monitor serie a 115200 baudios.

Las tareas de VS Code utilizan el entorno local `.venv` si existe. En este ordenador pueden reutilizar el entorno de herramientas de la carpeta hermana `CajaRegistradora`; el código, la configuración, los recursos y la compilación son independientes. También funciona desde la extensión PlatformIO con su entorno global. En otro ordenador, puedes instalar las herramientas localmente:

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install platformio imageio-ffmpeg pillow
```

La versión de diymore utiliza `max_app_4MB.csv`, sin partición OTA, con espacio para el audio integrado. La interfaz se escala 1,5 veces manteniendo sus proporciones. Las ilustraciones se componen a resolución física de 144 × 144 píxeles, con sombras suaves y transferencia por franjas para limitar la RAM. La mascota y los textos DejaVu Sans Bold con antialias se componen también a resolución nativa; la tipografía puede regenerarse con `python tools/generate_ui_fonts.py`.

## Comprar con el teclado

Pulsa la tecla de una categoría para ver hasta nueve productos numerados con su dibujo y precio. Elige un número del 1 al 9 o toca su tarjeta para que se añada al ticket. Si hay más productos, pulsa otra vez la misma categoría o usa las flechas de la pantalla. Pulsa 0 para volver al ticket. **TOTAL** cierra la compra y anuncia el importe. Cuando hay más de tres líneas, puedes recorrer el ticket tocando sus flechas.

## Catálogo local desde el móvil

1. Toca las dos esquinas inferiores de la pantalla para abrir Ajustes y pulsa **WEB**.
2. Conecta el móvil a la Wi-Fi **CajaRegistradora** con la clave de la caja que aparece en la pantalla.
3. Abre `http://192.168.4.1` en el navegador. Si el móvil avisa de que la red carece de Internet, mantén la conexión.
4. Guarda los precios en euros enteros o añade productos con nombre y categoría. El catálogo admite 32 productos incluidos los 14 de fábrica. En **Imagen**, elige un dibujo o selecciona una foto JPG/PNG. Ajusta el recorte en la vista previa y guarda. La caja almacena las fotos en la microSD, en `/caja-img`, y utiliza el dibujo original o la mascota si falta la foto.
5. Pulsa **Volver a la caja** en la web o **CAJA** en la pantalla. Los productos que añadas aparecen primero en su categoría al volver a jugar. La red también se cierra tras quince minutos de inactividad en la red local o cinco minutos sin dispositivos conectados a la red de la caja. El catálogo se conserva al apagar y las ventas ya registradas conservan su importe.

Para usar tu red habitual sin pasar por el punto de acceso, abre **Opciones → Ajustes → WEB → REDES** en la pantalla de la caja. Selecciona tu Wi-Fi de 2,4 GHz y escribe la clave con el teclado táctil. La caja guarda la red tras conectarse. Abre la dirección de la pantalla desde cualquier equipo de tu red. El usuario es `caja` y la clave es el PIN de la caja. Si tu red habitual falla, la diymore ofrece de nuevo su propia Wi-Fi. El catálogo también conserva **Configurar Wi-Fi** en la página web.

En los productos personalizados puedes cambiar el nombre en cada idioma y adjuntar una grabación MP3 o WAV de hasta 3 segundos por idioma. Si falta una traducción, la pantalla muestra el nombre principal. Si falta la grabación para el idioma activo, la caja omite la locución. La opción **Eliminar producto** pide confirmación y borra el registro personalizado junto con su foto y sus audios.

## Conexiones de la diymore

Según el esquema E32R40T, el conector I2C es P4, de cuatro pines y paso 1,25 mm. Identifica los pines por su función y numeración; confirma la orientación del conector real antes de conectar.

| P4 diymore | Señal | Expansor I2C |
|---|---|---|
| 1 | VCC3V3 | VCC / VDD (3,3 V) |
| 2 | SDA, GPIO32 | SDA |
| 3 | SCL, GPIO25 | SCL |
| 4 | GND | GND |

**Expansor configurado:** MCP23017 CJMCU-2317 (Gerui). El módulo I2C debe estar alimentado a 3,3 V para mantener los niveles del ESP32. La configuración `KeyboardAddress = 0` busca automáticamente una única dirección entre `0x20` y `0x27`. En el CJMCU-2317 con resistencias de dirección incorporadas, deja A0, A1 y A2 sin conectar (habitualmente `0x20`). Si tu revisión no tiene esas resistencias, fija los niveles de A0-A2 de acuerdo con su esquema. Si hay varios dispositivos en ese rango, configura su dirección explícita. El monitor serie indica la dirección detectada.

En `include/board.h` puedes seleccionar `KeyboardChip` y `KeyboardAddress`:

| Expansor | Configuración | Dirección con A0–A2 a GND |
|---|---|---|
| TCA9554, PCA9554, PCA9534 | `Expander::Tca9554` | `0x20` |
| PCA9554A / PCA9534A | `Expander::Tca9554` | `0x38` |
| PCF8574 | `Expander::Pcf8574` | `0x20` |
| PCF8574A | `Expander::Pcf8574` | `0x38` |
| MCP23008 | `Expander::Mcp23008` | `0x20` |
| MCP23017 | `Expander::Mcp23017` (usar puerto A, GPA0–GPA7) | `0x20` |

En MCP23008 y MCP23017, conecta RESET a 3,3 V si el módulo no lo hace. INT puede quedar sin cable. Usamos ocho E/S del expansor; en los MCP23017 se utiliza solo GPA0–GPA7.

La matriz utiliza el orden real de cableado de la diymore, con las columnas invertidas:

| | C1 (P4/GPA4) | C2 (P5/GPA5) | C3 (P6/GPA6) | C4 (P7/GPA7) |
|---|---|---|---|---|
| F1 (P0/GPA0) | Cereales | 3 | 2 | 1 |
| F2 (P1/GPA1) | Fruta | 6 | 5 | 4 |
| F3 (P2/GPA2) | Panadería | 9 | 8 | 7 |
| F4 (P3/GPA3) | Leche | TOTAL | Libre | 0 |

P0–P7 son las E/S del expansor. Cada columna lleva una resistencia de 10 kΩ a 3,3 V. Cada uno de los quince pulsadores se conecta en serie con un diodo 1N4148, con la banda del cátodo hacia la fila. F4 C1 es la posición de Leche; comprueba el contacto de esa tecla. En el MCP23017 también se activan las resistencias internas de las columnas. El monitor serie admite `M` para alternar la caja y Opciones y registra cada pulsación como `TeclaFisica F1 C4 = 1`.

El audio usa el amplificador integrado (GPIO4 habilitación activa baja, DAC GPIO26). Conecta el altavoz de 4 Ω y 3 W directamente al conector SPEAKER de dos pines, sin unir ninguna salida del altavoz a GND. El amplificador entrega como máximo aproximadamente 2 W a 4 Ω con 5 V de alimentación. La batería usa el conector BAT de 1,25 mm, 3,7 V nominal y 4,2 V de carga. Confirma la polaridad antes de conectar. El conector USB-C admite alimentación regulada de 5 V y carga la batería mediante el TP4054 de la placa.

## Audio de alta calidad en microSD

1. Usa una tarjeta microSD con sistema de archivos FAT32.
2. Copia el archivo `audio/SD/caja32.pcm` a la raíz de la tarjeta (8,5 MB).
3. Apaga la diymore, introduce la tarjeta en su ranura y vuelve a encenderla.
4. El monitor serie indica `Audio microSD: PCM 32000 Hz listo` si la tarjeta está preparada. Si falta o no es válida, se usan las voces integradas.

La tarjeta conserva las 240 pistas de español, catalán e inglés. La ranura utiliza SPI independiente (SCK 18, MISO 19, MOSI 23, CS 5). Para regenerar el archivo de la tarjeta tras modificar los MP3, ejecuta `python tools/prepare_sd_audio.py`.

## Audio e ilustraciones

Los MP3 originales están en `audio/MP3`. Las voces ES y EN se generan con `audio/generar.ps1` (Windows). La voz catalana usa Piper y el modelo `ca_ES-upc_ona-medium.onnx` con su archivo JSON en `.venv/voice-models`. El vocabulario de importes está en `audio/cobro.json`. Tras modificar las voces, ejecuta `python tools/prepare_audio.py` con `imageio-ffmpeg` instalado y recompila. Las ilustraciones están en `src/product_icons.cpp`; se regeneran con `python tools/generate_icons.py` y Pillow.

## Fuentes

- [Especificación E32R40T](https://www.lcdwiki.com/4.0inch_ESP32-32E_Display)
- [Esquema eléctrico oficial](https://www.lcdwiki.com/res/E32R40T/4.0inch_ESP32-32E_E32R40T_E32N40T_Schematic.pdf)
- [TCA9554](https://www.ti.com/product/TCA9554), [PCA9554](https://www.nxp.com/products/interfaces/ic-spi-i3c-interface-devices/general-purpose-i-o-gpio/8-bit-ic-bus-and-smbus-i-o-port-with-interrupt%3APCA9554_PCA9554A), [PCF8574](https://www.nxp.com/products/PCF8574_74A), [MCP23008](https://www.microchip.com/en-us/product/mcp23008)

## Caja para impresión 3D

[Descargar el conjunto STL de la caja para la pantalla de 4 pulgadas](modelos-3d/Conjunto_caja_4pulgadas.stl).

[Ver el PDF del despiece de la caja de la pantalla](modelos-3d/cajaregistradora.pdf).
