# Proyecto: room-dashboard (ESP32 → Divoom Times Frame)

## Contexto del Proyecto

Firmware para un **tercer ESP32** cuyo único trabajo es leer el estado del
cuarto por LAN y publicarlo en un **Divoom Times Frame**. Existe para sacar la
laptop del circuito: el puente de `../cob-rgbw-led-strip` corre en Node.js en
la PC, así que con la PC apagada no hay dashboard.

> **Convención de este documento** (heredada de `../cob-rgbw-led-strip`):
> ✅ = verificado contra hardware o contra el binario real.
> 🎯 = intención de diseño, todavía no probada.
> ❓ = obtenido de ingeniería inversa de la comunidad, **sin verificar en este
> aparato**.
> Los desajustes viven en la sección 7 como to-dos.

---

## 0. v1 — la base aprobada

**El 2026-12-19 el usuario aprobo el estado actual como version 1**: *"ahorita
esta excelente"*, *"como base, me encanta"*. Esta etiquetado como `v1.0` en
git.

Lo que v1 hace:

- Espeja el color del segmento central de WLED en los 26 LEDs del marco.
- Saludo aleatorio (100 variantes: saludos, preceptos estoicos y citas de
  autores -- estas en ingles, que es el original de sus libros) rotando
  cada 10 min.
- Linea de Luces: apagadas / nombre del preset de Alexa / escena + brillo.
- Linea de Pomodoro, visible solo cuando hay sesion activa.
- Cola de 3 logs estilo terminal (verde fosforo con decaimiento, ProggyClean)
  que mezcla los eventos de esta placa con los de 192.168.0.133.
- Cede el control del marco 30 min si alguien cambia el dial desde la app.
- Endpoint HTTP de estado y actualizacion de firmware por Wi-Fi.

**De aqui en adelante se construye ENCIMA de esta base.** Antes de cambiar
algo de lo de arriba, confirmar: al usuario le gusta como esta. Lo que venga
son features nuevas, no rediseno.

### Cambio a la base, aprobado el 2026-12-20: fuera el reloj

El marco tenia un elemento `Time` grande arriba (y 60..210). **Se quito a
peticion del usuario**: hay un Echo Spot justo al lado y la hora, las
alarmas, los timers y el clima se quedan con Alexa. El marco se dedica a lo
que Alexa no puede saber (WLED, la flota, el trabajo).

Esa banda se le dio al pixel art: `ART_SIZE` 680 -> 780. El saludo **se
queda** y sube al lugar que ocupaba el reloj.

Dos cosas que suenan a corolario y son falsas:

- Quitar el reloj **no libero ningun slot de `Text`**: el elemento `Time` no
  contaba contra el tope de 6 (ver seccion 4.4). Libero pixeles.
- La placa **sigue necesitando NTP**. La hora elige entre `cuarto-dia.png` y
  `cuarto-noche.png` en `art_index()`. Borrar `configTzTime()` de
  `main.cpp` "porque ya no hay reloj" deja arte nocturno a mediodia.

## 1. Estado real, hoy

- ✅ **Compila limpio.** `pio run` → SUCCESS. Arduino core 2.0.17,
  ArduinoJson 7.4.3, sin SinricPro ni WebSockets.
- ✅ **Huella medida** (2026-12-18):
  ```
  RAM:   14.3%  (46,804 / 327,680 B)
  Flash: 71.7%  (940,417 / 1,310,720 B, esquema default.csv)
  ```
  Dato útil: `../wake-up-system` pesa 970,417 B **con** audio I2S + DSP de
  aplauso + SinricPro (WebSockets + TLS). La diferencia con este firmware es de
  solo ~30 KB, porque el core de Arduino + el stack de Wi-Fi dominan el binario.
  Es decir: el costo incremental de agregar un cliente HTTP a un ESP32 que ya
  tiene Wi-Fi es casi nada.
- ✅ **Flasheado y corriendo** (2026-12-19). Log real de arranque:
  ```
  [ 128] conectando a <tu-ssid>
  [ 397] Wi-Fi ok, IP: 192.168.0.44
  [ 608] marco responde en 192.168.0.148:9000
  [ 858] instalando layout (1455 bytes)
  ```
- ✅ **Cadena completa verificada.** Cambiar el color del segmento central de
  WLED dispara reinstalación del layout en 1–3 s. Las cuatro escenas
  (RED/COOL/WARM/OFF) se clasifican bien: el tamaño del payload varía con la
  longitud de la etiqueta (Rojo/Frio=1452, Calido=1454, Apagado=1455).
- ❓ **NO verificado: que el marco dibuje algo.** Ver sección 3.
- ❌ Sin tests.
- ✅ `secrets.h` lleno con las tres IPs reales.

**Leer serial con `cat /dev/ttyUSB0` NO sirve** (devuelve basura constante a
cualquier baud, ~230 KB/s, físicamente imposible a 115200). Usar pyserial:
`~/.platformio/penv/bin/python` con `serial.Serial('/dev/ttyUSB0', 115200)`,
o `pio device monitor`.

---

## 2. Arquitectura del firmware

Dos tareas de FreeRTOS, ambas en **Core 0**. Core 1 queda libre a propósito,
por si esta placa algún día absorbe audio o ML como la de `../wake-up-system`.

| Tarea | Core | Prio | Stack | Qué hace |
|---|---|---|---|---|
| `task_wifi` | 0 | 2 | 4096 | Conecta y mantiene Wi-Fi, con backoff exponencial hasta 60 s |
| `task_net` | 0 | 3 | 8192 | Bombea ArduinoOTA + servidor HTTP cada 50 ms |
| `task_dashboard` | 0 | 1 | 8192 | Poll de WLED → clasifica color → empuja al marco |

`task_net` va a prioridad **3** (la más alta de las tres) a propósito: durante
una subida de firmware, es su `handle()` quien escribe la flash. Si se atrasa,
la subida se cae. Y `task_dashboard` se pausa sola mientras
`ota_in_progress()`, porque cada request al marco puede tardar 8 s y le
robaría tiempo de red a la actualización.

`loop()` está vacío. El estado compartido es un `RoomState` (POD) protegido por
mutex: se copia bajo lock y se trabaja sobre la copia, para no sostener el
mutex durante I/O de red.

### Override manual del dial (✅ verificado end-to-end)

Vigila el `ClockId` cada 10 s. Si cambia sin que la placa lo haya pedido, cede
el control del marco 30 min. Log real de la prueba (con ventana de 45 s):

```
[   831] instalando layout (1455 bytes)                    <- toma el control
>>> persona cambia el dial a 92
[ 18129] el dial cambio (61 -> 92): cediendo el control
[ ~63s]  override vencido, retomando el control del marco
[ 64012] instalando layout (1455 bytes)                    <- lo retoma
```

Dos detalles a no romper:
- Toda la aritmetica de tiempo usa **restas de unsigned** (`now - inicio >=
  ventana`), no deadlines precalculados: es lo unico seguro cuando `millis()`
  da la vuelta a los ~49 dias.
- `expected_clock_id` arranca en `-1` para que la primera lectura solo
  establezca la linea base y no se lea como intervencion humana.

### Flujo del ciclo (cada `WLED_POLL_INTERVAL_MS` = 2 s)

1. `wled_poll()` → `GET /json/state`, parsea `on`, `bri`, `seg[0].col[0]`.
2. `scene_from_rgb()` clasifica el RGB en `Scene::{OFF,WARM,COOL,RED,FOCUS}`.
3. Si el layout va a quedar **de verdad distinto** (con cooldown de 5 s) →
   `frame_install_layout()` (caro, y **se ve**: el marco parpadea ~0.5 s).
4. Siempre → `frame_patch_text()` (barato, ~200 B, invisible).

### Qué cuenta como "de verdad distinto" (corregido el 2026-12-20)

Reinstalar parpadea, así que la regla es reinstalar **solo** cuando el
`DispList` va a cambiar. Después de quitar el cuadro de color y la línea de
Luces, **todos los `FontColor` del layout son constantes**, así que el color
del cuarto ya no justifica reinstalar nada por sí mismo. Los disparadores son:

| Disparador | Por qué |
|---|---|
| `art_index()` cambió | es *cuál* de las siete imágenes está en pantalla |
| `pomodoro_active` cambió | ese elemento se agrega o no al `DispList` |
| el marco volvió de estar incomunicado | pudo reiniciarse, y arranca en su dial |
| respaldo cada 30 min | por si pierde el modo custom sin que nos enteremos |
| la escena, **solo** si `SCENE_ASSETS_READY` | hoy la escena no pinta nada |

⚠️ **El bug que esto arregló:** el keepalive era de 60 s y reinstalaba *a
ciegas*. Resultado: un parpadeo por minuto que volvía a dibujar exactamente
lo mismo. Además el disparador de color comparaba el brillo **sin deadband**,
así que cualquier roce del dial de WLED reinstalaba para nada.

⚠️ **No volver a meter el color como disparador** sin antes comprobar que
algún `FontColor` del layout dependa de él. Si algún día se recupera el
cuadro de color, ahí sí hace falta — y con deadband también en el brillo.

✅ Usar `art_index()` y no el color cubre gratis un caso que antes solo
atrapaba el refresco ciego: con las luces **apagadas**, el arte cambia de
`cuarto-dia.png` a `cuarto-noche.png` por la hora, sin que el color se mueva.

---

## 3. La API del marco — grados de confianza

Divoom **no publicó API oficial** para el Times Frame. Fuente principal:
[`dragonpaw/divoom`](https://github.com/dragonpaw/divoom), `docs/api.md`.

### ✅ Verificado CONTRA ESTA UNIDAD (2026-12-19)

- `Channel/GetClockInfo` → devuelve `Brightness` y `ClockId`. Sirve de ping.
- `Channel/GetOnOffScreen` → devuelve `OnOff`.
- `Channel/SetBrightness` → **funciona de verdad**: cambia el brillo y se lee
  de vuelta. Responde `ReturnMessage: "OK"`.
- `Channel/SetClockSelectId` con `ClockId` → **funciona de verdad**, tambien
  responde `"OK"`. Se uso para simular a una persona cambiando el dial y
  probar el override.
- Patron util: los comandos que de verdad hacen algo han respondido
  `ReturnMessage: "OK"`; los que no hacen nada responden `""`. NO es regla
  confiable (GetClockInfo responde `""` y si funciona), pero es una pista.
- `Channel/GetAllConf` y `Device/GetDeviceTime` → responden `ReturnCode: 0`
  con **payload vacio**. Es decir: estan aceptados pero no implementados.
  Consecuencia grave: **`ReturnCode: 0` NO prueba que el comando hizo algo.**
  Por eso `GetAllConf` no sirve para descubrir la estructura de `SetRGBInfo`
  (era el plan del D2) y hay que resolverlo a ciegas.
- `Device/EnterCustomControlMode` y `Device/UpdateDisplayItems` → aceptados
  con `ReturnCode: 0` y `ReturnMessage` vacio. **Sin confirmacion visual
  todavia.**

### ✅ Verificado (transporte)

- Endpoint: `GET http://<ip>:9000/divoom_api` con **body JSON**. Sí, GET con
  body. Sin autenticación de ningún tipo.
- `HTTPClient::sendRequest(const char *type, String payload)` existe en el core
  instalado (verificado en `HTTPClient.h:220`) y es la forma de mandar un GET
  con cuerpo. **No usar `http.GET()`**, que no manda body.

### ❓ Comunidad, alta confianza (múltiples fuentes coinciden)

`Channel/GetClockInfo`, `Channel/SetBrightness`, `Channel/OnOffScreen`,
`Device/EnterCustomControlMode`, `Device/UpdateDisplayItems`,
`Device/ExitCustomControlMode`.

### ✅ Los LEDs: resuelto (2026-12-19)

`Channel/SetRGBInfo` **NO EXISTE** en el Times Frame. El comando real es
`Channel/SetAmbientLight`, con estos campos (los mismos que reporta
`Channel/GetAmbientLight`):

```json
{"Color":"#rrggbb","Brightness":0-100,"EqOnOff":0|1,"ColorCycle":0|1,"SelectEffect":0}
```

`EqOnOff: 1` = los LEDs reaccionan a la musica, **pero solo con
`SelectEffect: 0`** (✅ visto el 2026-12-30; con `SelectEffect: 1` el marco
guarda el `EqOnOff: 1` y no reacciona). El firmware lo prende cuando el
segmento central de WLED corre Gravimeter (`WLED_MUSIC_FX`, el modo Musica de
`../cob-rgbw-led-strip`); fuera de ahi manda `EqOnOff: 0` con
`SelectEffect: 1`, para que sigan el color del cuarto.

**Mandar los cinco campos siempre:** omitir alguno deja el valor anterior, asi
que el resultado dependeria de lo ultimo que haya tocado la app.

#### El metodo de descubrimiento (reusar, no adivinar)

El marco distingue tres casos y eso lo vuelve su propio oraculo:

| Caso | Respuesta |
|---|---|
| Comando desconocido | `{"ReturnCode":1,"ReturnMessage":"Only accept JSON parameters"}` **sin eco** |
| Comando valido | con eco de `Command`/`DeviceId`/`DeviceType`, `ReturnCode: 0` |
| Comando que actuo | ademas `ReturnMessage: "OK"` o campos de datos |

El mensaje de error es enganoso (no habla de JSON malformado, es "no
existe"); campos basura en un comando valido NO estorban. El script del
barrido quedo en el scratchpad de la sesion, pero son 15 lineas: mandar
`{"Command": X}` y clasificar por si viene el eco.

Asi aparecio `Channel/GetAmbientLight`. **No gastar tiempo adivinando payloads
contra un comando que quiza ni existe: primero verificar que exista.**

### ❓ Comunidad, BAJA confianza

`Channel/SetRGBInfo` — los parámetros (`SelectLightIndex` 1=borde / 2=trasero,
`LightList` de 3 enteros) están documentados para el Times **Gate**, no para el
Frame. Cómo aplicar un color RGB arbitrario en vez de un índice de efecto **no
está documentado en ningún lado**. El nombre de campo `RGBColor` en
`divoom_client.cpp` está **adivinado** y marcado como tal.

Este comando importa: es el que haría que el marco se tiña del mismo color que
las tiras FCOB, que es la mejor parte de la idea original. **Plan para
resolverlo:** configurar el color a mano desde la app de Divoom y leer
`Channel/GetAllConf` para ver qué estructura devuelve el aparato.

---

## 3.5 Las cuatro trampas de los elementos Image

Encontradas el 2026-12-20 a lo largo de una sesion larga. Todas estan
codificadas; **no "arreglar" ninguna sin releer esto**.

### a) La imagen debe venir al tamano EXACTO del elemento
El marco **no escala**. Un `Image` de `Width/Height` 780 solo dibuja si el
archivo mide 780x780. No era el formato, ni el peso (un JPEG de 64 KB
fallaba y un PNG de 78 KB funcionaba), ni un techo de 300 px: era la
coincidencia. `ART_SIZE` y las dimensiones de `assets/v3/*.png` **tienen que
moverse juntos**.

> Fue 680 hasta el 2026-12-20, cuando se quito el reloj y su banda se le dio
> al arte. Subir el tamano **obliga** a regenerar todas las imagenes y, por el
> punto (c), a publicarlas en una ruta nueva (`/v2` -> `/v3`).

### b) El decodificador intercambia los canales R y B
Siempre, no solo en PNG de paleta. Se detecto mirando la escena y no las
tiras: la madera salia azul, la pared azul cafe, el cubo Rubik azulado. Por
eso `assets/v3/` tiene las imagenes con **R y B ya intercambiados**: el
error del marco las deja bien en pantalla.

> Corolario: un color simetrico en R/B (como el morado #FF00FF) se ve
> IGUAL con o sin el bug. Durante horas parecio que "la imagen no
> cambiaba", cuando en realidad cambiaba y solo el morado se veia bien.

### c) El cache de bitmaps indexa por (Type, indice-entre-elementos-del-mismo-tipo)
**No** por posicion absoluta en el `DispList`. Con un solo elemento `Image`
siempre es el "Image #0" y el aparato devuelve eternamente el primer bitmap
que bajo, ignorando cualquier `Url` nuevo.

**Estado: SIN RESOLVER.** Se intento dar a cada variante su propio indice de
`Image` (rojo 0, azul 1, ... precedidos de placeholders de 1x1 fuera de
pantalla). Arreglaba el cruce azul/cian, pero introdujo algo peor: **a veces
no se dibujaba ninguna imagen**. Se revirtio el 2026-12-20 por decision del
usuario, sin depurarlo.

El sintoma vigente es que un color puede mostrar el arte de otro. Es molesto
pero estable, y se prefiere a que la imagen desaparezca.

Lo que **NO** funciona, ya probado:
- placeholders de `Image` de 1x1 para correr el indice: arregla el cruce
  pero la imagen desaparece de forma intermitente (revertido)
- contador en la query de la URL (`?v=12`): el marco ni vuelve a pedirla
- alternar el largo del `DispList`: refresca `FontColor` y geometria, pero
  no el bitmap de los `Image`
- rellenos de otro tipo (`Year`) antes del `Image`: irrelevantes
- `ExitCustomControlMode` antes de cada install: **si** funciona, pero
  restaura el dial anterior ~1.5s y se ve como si el marco "regresara al
  modo celular" en cada cambio de color

### d) raw.githubusercontent.com cachea unos minutos
Cambiar un PNG en el repo **no** se refleja de inmediato. Hay que esperar y
verificar por tamano antes de flashear, o se depura un fantasma. Si hay que
corregir arte, **crear `/v4`** en vez de sobrescribir `/v3`: una ruta nueva
evita de paso el cache del punto (c).

> Y el marco baja el arte de GitHub, no de la LAN: un `ART_BASE` nuevo no
> sirve de nada hasta que los PNG esten **empujados al remoto**. Flashear
> antes del `git push` deja el marco sin imagen y parece un bug del
> firmware.

## 4. Trampas del firmware del marco (ya codificadas, no "arreglar")

1. **Los typos son parte del protocolo.** `BackgroudImageAddr` y
   `BackgroudImageLocalFlag` van **sin la "n"**. Corregir la ortografía hace que
   el comando falle *en silencio*. Están así en `layout.cpp` a propósito.
2. **El caché indexa por `(Type, posición-en-DispList)`, no por `ID`.**
   Reinstalar un layout del mismo largo reutiliza la geometría vieja y solo
   cambia `TextMessage`. Por eso `layout_build()` agrega un elemento `Year` de
   1×1 fuera de pantalla al final: cambia el largo de la lista y fuerza el
   reset. **No borrarlo pensando que es basura.**
3. **Las URLs de `Image` y `NetData` las resuelve la nube de Divoom**, no el
   aparato. Una URL de la LAN falla en silencio. Solo `f.divoom-gz.com` está en
   whitelist confiable. Por eso las imágenes se pre-hornean y se empujan por
   `adb` al `/userdata/` del marco.
4. **Topes por layout:** 6 `Text`, 10 `Image`, 6 `NetData`. Solo `Text` se
   puede parchear en vivo. Los 6 slots ya están asignados en `layout.h`
   (`TextSlot`); agregar un séptimo requiere quitar otro.

---

## 5. Dependencias externas (estado real, de sus propios repos)

### `../cob-rgbw-led-strip` → ESP32 con WLED

✅ Leído de su `CLAUDE.md` (verificado contra el dispositivo el 2026-10-10):

- WLED 16.0.1 "Niji", IP **192.168.0.248** (DHCP sin reserva — ver D1).
- 240 px, GPIO 4, orden RGB, **sin canal blanco** (`rgbw: false`).
- ⚠️ **Un solo segmento** (id 0, 0→240). La topología de 3 segmentos que asume
  el puente Node.js **no existe en el dispositivo**. Por eso `wled_source.cpp`
  lee `seg[0]` y no `seg[1]`.
- El Pomodoro vive en el puente Node.js, no en el ESP32 → este firmware **no
  puede saber si hay Pomodoro activo**. De ahí el placeholder en `SLOT_POMO`.

### `../wake-up-system` → ESP32 del botón de encendido

✅ Leído del código (`main.cpp`, `config.h`, binario compilado):

- Corre 4 tareas: `audio_i2s` + `audio_process` (Core 1), `wifi_alexa`
  (Core 0), `relay_ctrl`. **El proyecto no fue removido**; SinricPro se le
  agregó encima.
- El ML está apagado (`EI_CLASSIFIER_ENABLED 0`, `lib/` vacío → el clasificador
  es un stub), pero el pipeline de audio y el DSP de aplauso siguen activos.
- **No publica su estado a nadie.** Para llenar `SLOT_PC` habría que agregarle
  un endpoint HTTP o que empuje a esta placa. Ver idea abierta I-1.

---

## 6. Convenciones de este repo

- **Credenciales fuera del control de versiones.** `secrets.h` está
  gitignored; solo se versiona `secrets.example.h`. Esto es deliberado:
  `../wake-up-system` tiene la contraseña de Wi-Fi y el app secret de SinricPro
  **en claro en un `config.h` committeado a un remoto público**. No repetirlo.
- **Nada de TLS.** Todo el tráfico es HTTP plano dentro de la LAN. Es lo que
  hace que este firmware sea barato en RAM comparado con el de
  `../wake-up-system`, que sostiene un WebSocket sobre TLS hacia SinricPro.
- **Marcar la confianza en los comentarios.** Si un payload viene de
  ingeniería inversa, el comentario lo dice. Si un nombre de campo está
  adivinado, el comentario dice "ADIVINADO".
- **No devolver `true` sin confirmar.** Lección B1 heredada de
  `../wake-up-system`: ninguna función reporta éxito sin haber visto un 2xx.
- Comentarios en español, sin acentos en el código fuente (consistente con
  `../wake-up-system`). Los documentos .md sí llevan acentos.

---

## 7. Desajustes pendientes (to-dos)

### D0 — ArduinoOTA (espota) no sirve desde WSL2
- [x] ~~Diagnosticado~~ el 2026-12-19: la autenticación pasa
      (`Authenticating...OK`) y luego muere en `No response from device`.
      Causa: espota le pide al ESP32 que abra una conexión **hacia el host**,
      y el Firewall de Windows la bloquea (activo en Domain/Private/Public,
      sin regla para python).
- [x] ~~Resuelto~~ con `POST /update` en `status_server.cpp`, que invierte la
      dirección. Verificado: 1,030,332 bytes en 13.5 s, `401` sin
      credenciales, y el timestamp del firmware cambió de 22:23:24 a 22:25:23
      tras una compilación limpia.
- [ ] El entorno `[env:ota]` se dejó en `platformio.ini` por si algún día se
      sube desde Windows o Linux nativo. **No funciona desde WSL** — no
      perder tiempo depurándolo ahí otra vez.

### Nota de tooling: `touch` no fuerza recompilación
SCons decide por **hash de contenido**, no por mtime. `touch src/*.cpp` no
recompila nada (se nota: el build tarda ~1.6 s). Para forzar un binario nuevo
—por ejemplo para verificar que una subida OTA de verdad reemplazó el
firmware— hay que usar `pio run -t clean` primero.

### D6 — Los presets de WLED colapsan la topología de 3 segmentos
**VERIFICADO el 2026-12-19 leyendo `/presets.json`:** los 4 presets guardados
("Two Dots", "Breathe", "Aurora", "Colorwaves") definen **un solo segmento
(0→240)**. Aplicar cualquiera destruye los 3 segmentos del dispositivo.

- [x] ~~Este firmware ya lo tolera~~: `wled_source.cpp` cae a `seg[0]` cuando
      `seg[WLED_MAIN_SEGMENT]` no existe. Sin eso se quedaba mostrando el
      último color conocido — no crasheaba, pero mentía.
- [ ] **Afecta al Pomodoro de `../cob-rgbw-led-strip`, que no lo tolera.** Ese
      diseño toma el segmento central (id 1) y deja los laterales reactivos al
      audio. En cuanto Alexa aplique un preset, el id 1 deja de existir y el
      Pomodoro escribe al vacío. Es el mismo D3 de aquel repo, que se creía
      cerrado porque la topología ya existe en el dispositivo: existe, pero
      cualquier preset la borra.
- [ ] Arreglo real: regrabar los 4 presets con los 3 segmentos. Es trabajo en
      la UI de WLED, no en código.

### D1 — Las dos IPs son dinámicas
- [ ] `WLED_HOST` y `FRAME_HOST` son DHCP sin reserva en el router. El firmware
      se rompe solo cuando cambien. Es el mismo D1 abierto en
      `../cob-rgbw-led-strip`.
- [ ] Opciones: reserva DHCP (lo más simple), IP estática, o descubrimiento por
      mDNS. **Nota:** mDNS sí funciona desde el ESP32 (a diferencia de WSL2,
      donde ya se probó que no resuelve).

### D2 — `Channel/SetRGBInfo` sin verificar
- [ ] Ver sección 3. Es el to-do de mayor valor: desbloquea el color continuo.

### D3 — No existen los JPG de las escenas
- [ ] `SCENE_ASSETS_READY` está en `0`. Hay que rindir 5 imágenes 800×1280 y
      empujarlas por `adb push` al `/userdata/` del marco, una sola vez.
- [ ] Verificar que el Times Frame acepta `adb` por USB. `dragonpaw` lo
      documenta ("el aparato calladamente acepta USB debugging", con
      `adb shell` bloqueado por BusyBox pero `push`/`pull` funcionando), pero
      **no está verificado en esta unidad**.

### D4 — Dos slots en placeholder
- [ ] `SLOT_PC` y `SLOT_POMO` mandan texto fijo porque sus fuentes no publican
      estado (ver sección 5). Decidir si se resuelven o si esos dos slots se
      reasignan a otra cosa.

### D5 — `scene_from_rgb()` es burda a propósito
- [ ] Clasificación por comparación directa de canales, sin conversión a HSV.
      Ajustar viendo el resultado real antes de complicarla.

### Menores
- [ ] El brillo nocturno (`FRAME_BRIGHTNESS_NIGHT`, `NIGHT_START_HOUR`) está en
      `config.h` pero **no hay nada que lo aplique**: falta NTP y la lógica de
      horario. Decidir si vale la pena o si el marco ya lo hace solo.
- [ ] `frame_exit_custom()` existe pero nadie lo llama. Debería invocarse en un
      shutdown ordenado para no dejar el marco clavado en modo custom.
- [ ] No hay watchdog. Si `task_dashboard` se cuelga en un request, nadie la
      revive.

---

## 8. Ideas abiertas

Se mudaron a **[`IDEAS.md`](IDEAS.md)** para que este documento se quede con
lo verificado y aquel con lo especulativo. Ahi vive el banco completo:
habilitadores (Worker publico, endpoints de los peers, pre-horneado),
ideas por rol (dev / estudiante / deportista), las capacidades del aparato
que descubrimos y no usamos, las variantes de diseno descartadas pero
retomables, y el principio de diseno a respetar.

**No implementar nada de ahi sin que lo pidan explicitamente.**

## 9. Referencias

- [`dragonpaw/divoom`](https://github.com/dragonpaw/divoom) — `docs/api.md` es
  la mejor documentación del modo custom que existe. Daemon en Go.
- [`DivoomDevelop/divoom-wifi-python`](https://github.com/DivoomDevelop/divoom-wifi-python)
  — SDK oficial-ish. 138 operaciones, hardware ID 510/511/512. CLI interactivo:
  lo más rápido para explorar qué responde una unidad concreta.
- [`UltraQA/divoom-times-frame`](https://github.com/UltraQA/divoom-times-frame)
  — editor local con preview y backup/restore de configs.
- [`codezninja/ha-divoom-local`](https://github.com/codezninja/ha-divoom-local),
  [`Adi2wavy/divoom-timesframe-plus`](https://github.com/Adi2wavy/divoom-timesframe-plus)
  — integraciones de Home Assistant, útiles como referencia de comandos.
