# Lista de materiales

Español · [English](MATERIALS.en.md)

Caja registradora de juguete para Diymore E32R40T de 4 pulgadas. Las referencias identifican componentes compatibles con el montaje documentado en el README.

## Material principal

| Cantidad | Componente | Referencia y características |
|---:|---|---|
| 1 | Placa con pantalla táctil | Diymore E32R40T, ESP32-32E, LCD resistiva de 4 pulgadas, ranura microSD y amplificador integrado |
| 1 | Expansor de entradas y salidas I2C | Gerui CJMCU-2317, MCP23017, alimentación a 3,3 V |
| 15 | Pulsadores | Pulsadores momentáneos normalmente abiertos. Se pueden reutilizar los del teclado de la caja |
| 15 | Diodos | 1N4148 de señal, encapsulado axial DO-35, uno por pulsador |
| 4 | Resistencias | 10 kΩ, 1/4 W, una por columna del teclado |
| 1 | Altavoz | 4 Ω, 3 W, con conector compatible con SPEAKER de la placa |
| 1 | Tarjeta microSD | FAT32. Necesaria para fotos y sonidos personalizados del catálogo. Recomendada también para audio PCM de 32 kHz |
| 1 | Cable I2C | Cuatro conductores para P4, con conector de paso 1,25 mm compatible con la placa y conexiones al expansor |
| 1 | Cable USB-C | Cable de datos para programar la placa y alimentar por USB |
| Según montaje | Cableado y aislamiento | Cable flexible, soldadura, tubo termorretráctil y placa perforada si se necesita |

## Enlaces de compra facilitados

| Componente | Enlace |
|---|---|
| Altavoz | [Amazon ES · B0GVJL8PCC](https://www.amazon.es/dp/B0GVJL8PCC) |
| Expansor I2C Gerui MCP23017 | [Amazon ES · B0F43T79F6](https://www.amazon.es/dp/B0F43T79F6) |
| Teclas del teclado | [Amazon ES · B0H6Q6D7XD](https://www.amazon.es/dp/B0H6Q6D7XD) |
| Diodos 1N4148 | [Amazon ES · B0CKRMK45V](https://www.amazon.es/dp/B0CKRMK45V) |
| Resistencias de 10 kΩ | [Amazon ES · B0CL9KXXZB](https://www.amazon.es/dp/B0CL9KXXZB) |
| Baterías | [Amazon ES · B0F99KLK2Y](https://www.amazon.es/dp/B0F99KLK2Y) |

En el altavoz, comprueba la variante de 4 Ω y 3 W y el conector antes de comprar. Para las teclas, comprueba que los pulsadores sean momentáneos normalmente abiertos. Comprueba también la referencia 1N4148 y el valor de 10 kΩ de las resistencias. Para las baterías, verifica tensión, dimensiones y polaridad del conector.

## Esquema de conexión del teclado

### Placa y expansor

| P4 de la Diymore | MCP23017 CJMCU-2317 |
|---|---|
| 1 · 3,3 V | VCC |
| 2 · SDA / GPIO32 | SDA |
| 3 · SCL / GPIO25 | SCL |
| 4 · GND | GND |

Comprueba la numeración y orientación del conector de tu placa antes de enchufarlo. RESET debe estar a 3,3 V si el módulo no lo conecta internamente. INT puede quedar libre. Comprueba las resistencias de dirección A0–A2 del módulo.

### Pulsador, diodo y resistencia

![Esquema completo de las 15 teclas con el MCP23017](referencias/Teclado-conexion.svg)

Conecta cada columna a 3,3 V mediante una resistencia de 10 kΩ. Cada pulsador une su columna con su fila a través de un diodo 1N4148. La banda del diodo queda hacia la fila. Repite el conjunto pulsador y diodo en cada posición ocupada.

### Matriz del teclado

| Fila | C1 · GPA4 | C2 · GPA5 | C3 · GPA6 | C4 · GPA7 |
|---|---|---|---|---|
| F1 · GPA0 | Cereales | 3 | 2 | 1 |
| F2 · GPA1 | Fruta | 6 | 5 | 4 |
| F3 · GPA2 | Panadería | 9 | 8 | 7 |
| F4 · GPA3 | Leche | TOTAL | Libre | 0 |

Las columnas siguen el orden del cableado de este proyecto. El programa activa una fila cada vez y lee las cuatro columnas. Usa el puerto A del MCP23017.

Para comprobar el montaje, abre el monitor serie a 115200 baudios y pulsa cada tecla. Por ejemplo, la tecla 1 debe mostrar `TeclaFisica F1 C4 = 1`.

## Alimentación portátil opcional

| Cantidad | Componente | Referencia y características |
|---:|---|---|
| 1 | Batería de litio protegida | LiPo de una celda, 3,7 V nominales y 4,2 V de carga máxima. En el montaje se utiliza una de 3000 mAh |
| 1 | Cable de batería | Conector BAT de paso 1,25 mm compatible. Verificar polaridad con la serigrafía antes de conectar |
| 1 | Fuente USB | 5 V regulados, con capacidad de corriente suficiente para la placa y la carga |

## Referencias de fabricante

- [Diymore / LCDWIKI E32R40T](https://www.lcdwiki.com/4.0inch_ESP32-32E_Display)
- [Esquema de la placa](https://www.lcdwiki.com/res/E32R40T/4.0inch_ESP32-32E_E32R40T_E32N40T_Schematic.pdf)
- [Microchip MCP23017](https://www.microchip.com/en-us/product/MCP23017)
- [Nexperia 1N4148](https://www.nexperia.com/product/1N4148)

## Notas de montaje

- Alimenta el expansor a 3,3 V. Consulta el [esquema de conexiones](README.md#conexiones-de-la-diymore) para el orden de filas, columnas y diodos.
- Comprueba que RESET y las entradas de dirección del módulo tienen los niveles definidos según su revisión.
- Conecta los dos cables del altavoz a SPEAKER. Ninguno debe conectarse a GND.
- La placa incorpora el amplificador y el circuito de carga de batería. El montaje actual no necesita DFPlayer Mini.
- Mantén la batería protegida y fijada dentro de la carcasa. Aísla las soldaduras y evita que una niña pueda acceder a piezas pequeñas.