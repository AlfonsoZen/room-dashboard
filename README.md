# room-dashboard

**El estado real de mi cuarto, en una pantalla de vidrio.**

Un ESP32 lee lo que están haciendo mis luces (y, con el tiempo, mi PC, mi
Pomodoro y lo que se acumule) y lo publica en un **Divoom Times Frame** por la
red local. Sin laptop encendida, sin nube propia, sin app.

[![Platform](https://img.shields.io/badge/platform-ESP32-blue)](https://www.espressif.com/en/products/socs/esp32)
[![Framework](https://img.shields.io/badge/framework-Arduino%20%2F%20PlatformIO-orange)](https://platformio.org/)
[![Estado](https://img.shields.io/badge/estado-corriendo%20en%20hardware-brightgreen)]()

> **Estado (2026-12-19):** flasheado y **corriendo en hardware real**. La
> cadena WLED → ESP32 → marco funciona de punta a punta: un cambio de color en
> WLED dispara la reinstalación del layout en 1–3 s, y el marco acepta todos
> los comandos con `ReturnCode: 0`.
>
> **Lo que falta confirmar:** que el marco *realmente dibuje* el layout. Su API
> devuelve `ReturnCode: 0` incluso para comandos que no implementa, así que la
> aceptación no prueba nada — hace falta verificación visual. Ver
> [Qué falta](#qué-falta).

---

## Por qué existe

El puente de [`../cob-rgbw-led-strip`](../cob-rgbw-led-strip) corre en Node.js
**en mi PC**. Mientras la PC esté apagada, no hay dashboard. Este firmware
saca la computadora del circuito: una placa de ~5 dólares que vive conectada y
habla con todo por LAN.

No está en el ESP32 del `wake-up-system` a propósito: esa placa tiene un
relevador soldado en paralelo al `PWR_SW` de la motherboard. Reflashear a cada
rato el aparato que puede prender la PC sola es mala idea, y lo único que lo
contiene es un `RELAY_COOLDOWN_MS` de 8 segundos.

## Arquitectura

```
                    LAN (todo HTTP plano, sin TLS, sin nube)
 ┌──────────────────┐
 │ ESP32 + WLED     │  GET /json/state
 │ 192.168.0.248    │◀─────────────────┐
 │ 240 px, 1 seg.   │                  │
 └──────────────────┘                  │
                                       │
 ┌──────────────────┐          ┌───────┴──────────────┐
 │ Divoom Times     │          │  ESP32 room-dashboard│
 │ Frame .148       │◀─────────│  .44  (esta placa)   │
 │ :9000/divoom_api │  GET con │                      │
 │ 800x1280         │  body    │  Core 0: task_wifi   │
 │ 26 LEDs RGB      │  JSON    │  Core 0: task_dash   │
 └──────────────────┘          │  Core 1: libre       │
                               └──────────────────────┘
```

El ciclo es simple: cada 2 s lee `/json/state` de WLED, clasifica el color en
una **escena**, y empuja al marco. Los textos se parchean en cada ciclo porque
son baratos (~200 B); el layout completo solo se reinstala cuando cambia la
escena o cada 60 s como keepalive.

### Lo que se ve

```
                 01:47                  hora (Orbitron Black)

            Hola Alfonso                saludo aleatorio

      ┌──────────────────────┐
      │                      │
      │   pixel art del      │          680×680, variante segun
      │       cuarto         │          el color real de WLED
      │                      │
      └──────────────────────┘

  I> marco responde en 192.168.0.148     cola de logs, verde
  W> [pc] WLED no responde               con decaimiento
  I> LEDs #FF00FF al 92%
```

Con las luces apagadas el arte cambia a la variante de día o de noche,
según la hora (NTP, `CST6`).

### Las seis líneas

| Slot | Contenido |
|---|---|
| 10 | **Saludo** aleatorio, 28 variantes, rota cada 10 min |
| 12 | **Pomodoro**: solo cuando hay sesión activa |
| 13–15 | **Cola de logs**, abajo del todo, estilo terminal |

El tope de **6 elementos `Text`** es real y está verificado (se instalaron
1 `Time` + 8 `Text` numerados: se dibujan exactamente 6, y el `Time` no
cuenta). Los `Image` tienen su propio tope de 10.

### Cambiar el saludo sin esperar

```sh
curl "http://192.168.0.44/greeting"                      # otro al azar
curl "http://192.168.0.44/greeting?text=Feliz navidad"   # uno fijo
curl "http://192.168.0.44/greeting"                      # reanuda la rotación
```

Un saludo fijo **no** lo pisa la rotación de 10 minutos. Acepta `GET` para
poder tocarlo desde el navegador del celular.

Las líneas de `PC`, `net` (RSSI) y `flota` (WLED ok / heap) se quitaron: la
primera porque su proyecto está pausado, la segunda porque era diagnóstico
que no dice nada en el día a día, y la tercera porque la cola de logs la
absorbe con más contexto — cuando WLED se cae, el log lo dice y se queda
visible, en vez de ser un campo que hay que interpretar.

Un slot vacío se "oculta" mandándole `""`: el firmware del marco no permite
quitar elementos de un layout ya instalado, solo parchear su texto.

### La cola de logs

`core/log_tail.*` guarda los últimos 3 renglones y los pinta abajo.

> **Trampa de Arduino-ESP32:** `esp32-hal-log.h` **redefine `ESP_LOGI`** como
> `log_i` → `log_printf`, que es `printf` pelón y **no pasa por
> `esp_log_set_vprintf`** (línea 211 del header instalado). Enganchar
> `esp_log` NO captura los logs propios — el primer intento salió con la cola
> vacía por esto. Por eso hay dos caminos: el hook de `esp_log` (atrapa lo que
> venga del stack de IDF/Wi-Fi) y las macros **`RD_LOGI/W/E`**, que empujan a
> la cola y reenvían a `ESP_LOGx` para que el serial se vea igual.

Los mensajes se escriben cortos a propósito: caben 48 caracteres y más allá
se corta a media palabra.

**Estilo: fósforo verde con decaimiento.** Elegido el 2026-12-19 tras probar
cuatro variantes en vivo sobre el marco:

| | Estilo | Veredicto |
|---|---|---|
| 1 | Verde Matrix con decaimiento | **elegido** |
| 2 | Bloque con fondo verde oscuro | gustaba, pero se prefirió conservar el desvanecido |
| 3 | Ámbar CRT (VT220) | el color no convenció |
| 4 | Semáforo por nivel (verde/ámbar/rojo) | descartado |

El decaimiento y el color por severidad son **excluyentes** —ambos usan
`FontColor`—, y se eligió que el color diga qué tan *reciente* es la línea:
`#00FF41` el más nuevo (abajo), `#00B82E`, `#00701C` el más viejo (arriba).
Fuente **276 "ProggyClean Regular"**, monoespaciada, a tamaño 26.

> **Al cambiar colores, tamaños o fuentes hay que romper el caché.** El marco
> indexa las propiedades por `(Type, posición-en-DispList)`, no por `ID`: un
> firmware nuevo que reinstale un layout del **mismo largo** hace que el
> aparato **reutilice la geometría vieja** y los colores nuevos se ignoran en
> silencio. Por eso `task_dashboard` llama `frame_exit_custom()` una vez antes
> del primer layout tras arrancar. Durante las pruebas manuales hay que
> llamarlo entre cada variante.

### El override manual del dial

Ese keepalive pelearía con el usuario: si eliges otro reloj desde la app del
celular, la placa te lo arrebataría al minuto. Para evitarlo vigila el
`ClockId` cada 10 s. Si cambió sin que ella lo pidiera, asume que fue una
persona y **cede el control 30 minutos** — ni reinstala layout ni parchea
texto. Al vencer, retoma.

Funciona porque `Device/EnterCustomControlMode` **no** modifica el `ClockId`
(verificado: se quedó en 92 antes y después de instalar el layout), así que un
cambio de `ClockId` solo puede venir de alguien eligiendo otro dial.

Durante el override **no** se llama `ExitCustomControlMode`: al elegir otro
dial el marco ya salió del modo custom, y `Exit` restauraría el dial
*anterior* — justo pelearse con la persona.

## Hardware

| | |
|---|---|
| Cerebro | ESP32-D0WD-V3 rev v3.1, 4 MB flash, MAC `20:9b:a9:74:74:bc`, IP `192.168.0.44` |
| Pantalla | Divoom Times Frame, 10.1" IPS semitransparente, 1280×800 |
| | `192.168.0.148` · DeviceId 300470313 · Hardware 511 · MAC `4c:2f:7b:c8:cf:ef` |
| | Linux (Allwinner/TinaLinux), 64 GB, Wi-Fi 6, 26 LEDs RGB, perilla |
| Lee de | ESP32 con WLED 16.0.1 "Niji", 240 px, un solo segmento |

## La API local del marco

Divoom **no publicó API oficial** para el Times Frame. Todo lo de abajo viene
de la comunidad — principalmente de
[`dragonpaw/divoom`](https://github.com/dragonpaw/divoom) (`docs/api.md`), que
es la mejor referencia que existe.

El transporte es raro pero real: **GET con body JSON**.

```sh
curl -X GET -H 'Content-Type: application/json' \
  --data '{"Command":"Channel/GetClockInfo"}' \
  "http://$FRAME_IP:9000/divoom_api"
```

### Comandos que usa este firmware

| Comando | Confianza | Para qué |
|---|---|---|
| `Channel/GetClockInfo` | alta | ping / verificar IP |
| `Channel/SetBrightness` | alta | 0–100 |
| `Channel/OnOffScreen` | alta | apagar de noche |
| `Device/EnterCustomControlMode` | alta | instalar el layout |
| `Device/UpdateDisplayItems` | alta | **parchear texto en vivo** |
| `Device/ExitCustomControlMode` | alta | devolver el dial normal |
| `Channel/SetClockSelectId` | alta | cambiar de dial (se usó para probar el override) |
| `Channel/GetAmbientLight` | alta | lee los 26 LEDs (color, brillo, EQ, efecto) |
| `Channel/SetAmbientLight` | alta | **tiñe los 26 LEDs** — verificado por lectura de vuelta |

#### `SelectEffect` decide si se enciende toda la barra

Verificado visualmente alternando **solo** ese campo, con color, brillo,
`EqOnOff` y `ColorCycle` idénticos:

| Valor | Resultado |
|---|---|
| `0` | enciende **solo el principio** de la barra, quieto |
| `1` | enciende **toda la barra**, animado |

No era el brillo: con `Brightness: 100` y efecto `0` la barra seguía parcial
(confirmado leyendo de vuelta `bri=100, fx=0`). El firmware usa `1`
(`AMBIENT_EFFECT` en `config.h`). Los efectos 2–11 quedan sin explorar.

### Cómo se encontró el comando de los LEDs

`Channel/SetRGBInfo` —lo que documenta la comunidad para el Times **Gate**—
**no existe** en el Frame. El comando real es `Channel/SetAmbientLight`, y
apareció explotando una diferencia en los errores del aparato:

| Caso | Respuesta |
|---|---|
| Comando **desconocido** | `{"ReturnCode":1,"ReturnMessage":"Only accept JSON parameters"}` — sin eco del `Command` |
| Comando **válido** | `{"Command":"...","DeviceId":...,"ReturnCode":0,...}` — con eco |
| Comando **que actuó** | además `"ReturnMessage":"OK"` o campos de datos |

Ese mensaje de error es engañoso: no habla de JSON malformado, es el
"comando no existe". Un comando válido con campos basura funciona igual. Esa
asimetría convierte al aparato en su propio oráculo, y barriendo el espacio
de nombres salió:

```json
Channel/GetAmbientLight
  → {"Brightness":100,"ColorCycle":0,"EqOnOff":1,"Color":"#4131d6","SelectEffect":0}
```

De ahí el setter fue directo. **Si necesitas descubrir más comandos, usa este
método** — no adivines payloads contra un comando que quizá ni existe.

### Tres trampas que ya están documentadas en el código

1. **Los typos son parte del protocolo.** `BackgroudImageAddr` y
   `BackgroudImageLocalFlag` van sin la "n". Escribirlos bien falla *en
   silencio*.
2. **El caché indexa por `(Type, posición-en-DispList)`, no por `ID`.**
   Reinstalar un layout del mismo largo reutiliza la geometría vieja. El
   workaround es el elemento relleno al final de `layout_build()`.
3. **Las URLs de `Image` y `NetData` las resuelve la nube de Divoom**, no el
   aparato. Una URL de tu LAN falla en silencio; solo `f.divoom-gz.com` está
   en whitelist confiable.

### Topes del firmware del marco

6 elementos `Text`, 10 `Image`, 6 `NetData`. Solo los `Text` se pueden
parchear en vivo.

## Las escenas

Las imágenes **no** se pueden parchear en vivo, así que el pixel art del cuarto
se pre-hornea: un JPG por escena, empujado **una sola vez** por USB al
almacenamiento del marco.

```sh
adb push cuarto_rojo.jpg /userdata/rd_cuarto_rojo.jpg
```

Después de eso la PC sale del circuito para siempre: cambiar de escena es solo
un `EnterCustomControlMode` con otra ruta local. El aparato tiene 64 GB, así
que caben cientos.

`SCENE_ASSETS_READY` en `config.h` está en `0` mientras no existan los JPG, para
que el marco no se quede en negro por una ruta inválida.

## Observarla y actualizarla sin cable

Después del primer flasheo por USB, el cable deja de hacer falta.

**Estado** — un GET a `/` devuelve todo lo que sabe la placa:

```sh
curl -s http://192.168.0.44/ | jq
```
```json
{
  "firmware": "Dec 19 2026 22:25:23", "hostname": "room-dashboard",
  "ip": "192.168.0.44", "uptime_s": 22, "wifi_rssi": -59, "free_heap": 208852,
  "wled":  { "host": "192.168.0.248", "segment": 1, "reachable": true,
             "failures": 0, "lights_on": false, "brightness": 255,
             "color": [160, 33, 239] },
  "frame": { "host": "192.168.0.148", "reachable": true, "clock_id": 92,
             "override_active": false, "override_left_s": 0 },
  "scene": "OFF"
}
```

**Firmware nuevo** — POST del binario a `/update`, con autenticación básica:

```sh
pio run
curl -u ota:$OTA_PASSWORD -F "firmware=@.pio/build/esp32dev/firmware.bin" \
     http://192.168.0.44/update
# {"ok":true,"reiniciando":true}
```

Tarda ~15–20 s y la placa reinicia sola. Sin credenciales devuelve `401`.

> **¿Por qué POST y no `pio run -e ota -t upload`?** El entorno `ota`
> (ArduinoOTA/espota) existe y la autenticación pasa, pero **falla desde
> WSL2**: el protocolo le pide al ESP32 que se conecte *de vuelta* al host, y
> esa conexión entrante choca con el Firewall de Windows (verificado: activo
> en los tres perfiles, sin regla para python → `Authenticating...OK` seguido
> de `No response from device`). El POST invierte la dirección —el ESP32 es el
> servidor— así que funciona desde WSL, desde Windows y hasta desde el
> celular. El entorno `ota` se dejó para máquinas que no sean WSL.

## Instalación

> **Leer el serial en WSL es frágil.** El enlace usbip se degrada bajo carga
> (`vhci_hcd: urb->status -104`, que es `ECONNRESET`) y entonces el puerto
> devuelve basura constante a *cualquier* baud — parece boot loop sin serlo.
> Si pasa: `usbipd detach --busid 5-2 && usbipd attach --wsl --busid 5-2`.
> Para saber si la placa vive sin depender del USB: `ping 192.168.0.44`.
> Y usa pyserial, no `cat /dev/ttyUSB0`.

```sh
cp src/core/secrets.example.h src/core/secrets.h
$EDITOR src/core/secrets.h          # SSID, password, IP de WLED, IP del marco
pio run                             # compilar
pio run -t upload && pio device monitor
```

`secrets.h` está en `.gitignore`. **Nunca** committear credenciales a este
repo.

## Estructura

```
src/
├── main.cpp              bootstrap + las dos tareas de FreeRTOS
├── core/
│   ├── config.h          pinout, cadencias, paleta, rutas de escenas
│   ├── secrets.example.h plantilla (secrets.h real va gitignored)
│   └── state_types.h     RoomState + enum Scene
├── net/
│   └── http_json.*       cliente HTTP (incluye el GET-con-body)
├── sources/
│   └── wled_source.*     poll de /json/state -> RoomState
└── frame/
    ├── divoom_client.*   comandos del marco
    └── layout.*          construcción del DispList y del patch de texto
```

## Qué falta

- [x] ~~Probarlo contra hardware real.~~ Hecho el 2026-12-19: la placa arranca,
      conecta a Wi-Fi en 397 ms, alcanza el marco y reacciona a los cambios de
      color de WLED en 1–3 s.
- [ ] **Confirmar visualmente que el marco dibuja el layout.** Su API acepta
      todo con `ReturnCode: 0`, incluidos comandos que no implementa
      (`Channel/GetAllConf` y `Device/GetDeviceTime` contestan "ok" con payload
      vacío), así que la respuesta del aparato NO es evidencia. Hay que mirar
      la pantalla.
- [x] ~~Verificar el comando de los LEDs.~~ Resuelto el 2026-12-19: era
      `Channel/SetAmbientLight`, no `SetRGBInfo`. Sincronización exacta
      verificada contra WLED (`255,20,20` → `#ff1414`, etc.), incluido el
      brillo y el apagado.
- [ ] **El firmware se queda con los LEDs.** Al tomarlos fuerza `EqOnOff: 0`,
      así que pierdes la reactividad al micrófono que traía el marco. El
      override del dial lo cubre (cambia de dial y deja de tocarlos 30 min),
      pero si solo cambias el modo de luz desde la app, el firmware lo
      sobrescribe al siguiente cambio de color. Se podría vigilar
      `EqOnOff` igual que se vigila el `ClockId`.
- [ ] **Reservar las IPs en el router.** `WLED_HOST` (.248), `FRAME_HOST`
      (.148) y la propia placa (.44) son DHCP sin reserva. El firmware se rompe
      solo cuando cambien.
- [ ] **Rindir los JPG de las escenas** y empujarlos por adb.
- [ ] **Publicar el estado de `wake-up-system`** para llenar los slots `PC` y
      `Pomodoro`, hoy en placeholder.
- [ ] Ajustar `scene_from_rgb()` viendo el resultado real. La clasificación
      actual es deliberadamente burda.

## Ideas abiertas

El banco completo vive en **[`IDEAS.md`](IDEAS.md)**: habilitadores, ideas por
rol (dev / estudiante / deportista), capacidades del aparato que descubrimos y
no usamos, variantes de diseño descartadas pero retomables, y el principio de
diseño a respetar.

Nada de ahí está decidido.

## Referencias

- [`dragonpaw/divoom`](https://github.com/dragonpaw/divoom) — la mejor
  documentación del modo custom. `docs/api.md` es de donde sale casi todo.
- [`DivoomDevelop/divoom-wifi-python`](https://github.com/DivoomDevelop/divoom-wifi-python)
  — SDK oficial-ish, 138 operaciones, hardware ID 510/511/512.
- [`UltraQA/divoom-times-frame`](https://github.com/UltraQA/divoom-times-frame)
  — editor local con preview y backup/restore.
- [`codezninja/ha-divoom-local`](https://github.com/codezninja/ha-divoom-local)
  — integración de Home Assistant, útil como referencia de comandos.

## Proyectos hermanos

- [`../wake-up-system`](../wake-up-system) — ESP32 que prende la PC con voz,
  aplausos o Alexa.
- [`../cob-rgbw-led-strip`](../cob-rgbw-led-strip) — WLED + SinricPro +
  Pomodoro sobre 5 tiras FCOB.
