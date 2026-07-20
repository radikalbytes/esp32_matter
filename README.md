# ESP32-S3 Mini + GC9A01 + Matter (2 salidas para Alexa)

Proyecto preparado para PlatformIO con framework Arduino para:
- ESP32-S3 Mini
- Pantalla LCD redonda GC9A01 240x240 por SPI
- 2 salidas digitales controladas por Matter
- Portal cautivo de provisionamiento WiFi y configuracion de salidas
- Integracion con Alexa (hub Matter requerido)

## Estructura del proyecto

- `platformio.ini`
- `src/main.cpp`
- `esp32s3_matter_2salidas_gc9a01.ino` como referencia del sketch original

## Conexion de la pantalla GC9A01

Usando los pines que indicaste:

- MOSI -> GPIO11
- SCLK -> GPIO12
- CS -> GPIO10
- DC -> GPIO9
- RST -> GPIO14

## Salidas Matter

En el ejemplo se usan:

- Salida 1 -> GPIO5
- Salida 2 -> GPIO6

Desde el portal cautivo tambien puedes cambiar los GPIO de ambas salidas.

## Requisitos de software

1. PlatformIO
2. Core ESP32 de Espressif con soporte Matter
3. Librerias declaradas en `platformio.ini`:
   - Adafruit GFX Library
   - Adafruit GC9A01A

## Archivo principal

- `src/main.cpp`

## Configuracion WiFi

Al arrancar por primera vez, o si no puede conectar a la red guardada, el equipo crea una red AP llamada `ESP32_Matter` con IP `192.168.4.1`.

Desde cualquier navegador puedes abrir el portal cautivo y configurar:

- SSID y password de la WiFi
- GPIO de cada salida
- Tipo de salida por canal: `NO` o `NC`
- Estado al arrancar: mantener el estado anterior, forzar `1` o forzar `0`

Al guardar, el ESP32 reinicia y arranca como dispositivo normal con la nueva configuracion.

## Configuracion de PlatformIO

El entorno incluido usa por defecto:

- `platform = espressif32`
- `board = esp32-s3-devkitc-1`
- `framework = arduino`

Si tu modulo ESP32-S3 Mini usa otra definicion de placa, cambia el valor de `board` en `platformio.ini`.

## Compilacion y carga

1. Abre la carpeta del proyecto en VS Code.
2. Ejecuta `PlatformIO: Build`.
3. Ejecuta `PlatformIO: Upload`.
4. Abre el monitor serie a 115200.

### Compilar en Codespaces (sin USB)

Este proyecto ya esta configurado para compilar con Matter usando el entorno por defecto `esp32s3_pioarduino` en `platformio.ini`.

Comandos:

```bash
cd /workspaces/codespaces-blank/esp32s3_matter_2salidas_gc9a01
export PATH="$HOME/.local/bin:$PATH"
pio run
```

### Subir firmware en tu maquina local (con ESP32 por USB)

En tu equipo local, con el ESP32 conectado:

```bash
cd esp32s3_matter_2salidas_gc9a01
pio run -t upload
```

Si tu modulo es de 4MB flash (error de particiones al arrancar), usa el entorno dedicado:

```bash
pio run -e esp32s3_pioarduino_4mb -t upload
```

Si necesitas forzar puerto:

```bash
pio run -t upload --upload-port /dev/ttyACM0
```

Monitor serie:

```bash
pio device monitor -b 115200
```

Ayuda para detectar puerto en Linux/macOS:

```bash
pio device list
```

## Vinculacion con Alexa (Matter)

1. Asegura que tienes un hub Alexa compatible con Matter (por ejemplo Echo compatible) en la misma red.
2. En la app Alexa: Dispositivos -> "+" -> Agregar dispositivo -> Matter.
3. Usa el codigo manual que imprime el monitor serie. Si el dispositivo aun no esta comisionado, tambien se muestra en la pantalla.
4. El dispositivo aparecera como 2 accesorios On/Off (dos salidas).

## Notas electricas importantes

- No conectes cargas directamente al GPIO.
- Usa rele, MOSFET o driver adecuado para cada salida.
- Comparte GND entre ESP32 y etapa de potencia.
- Si usas rele mecanico, agrega proteccion (diodo flyback si aplica).

## Comportamiento del programa

- La GC9A01 muestra estado ON/OFF de Salida 1 y Salida 2.
- Los estados se guardan en NVS (`Preferences`) y se restauran al reinicio segun la opcion elegida.
- Matter expone dos endpoints `MatterOnOffLight` para control desde Alexa.
- Si no hay WiFi configurada, el ESP32 entra en portal cautivo en vez de arrancar directamente en modo normal.

## Nota sobre validacion

Se valido compilacion real en este contenedor con `pio run` usando el entorno `esp32s3_pioarduino` (Arduino-ESP32 3.3.9 con Matter). La carga por USB debe hacerse desde tu maquina local con el ESP32 conectado fisicamente.

Tambien se valido `pio run -e esp32s3_pioarduino_4mb` con tabla de particiones para flash 4MB (`partitions_4mb_matter.csv`) para evitar el error de boot: `partition ... exceeds flash chip size`.
