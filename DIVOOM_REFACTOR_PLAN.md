# Plan de refactor — HUD ambiental orientado a eventos

> Documento de **propuesta**. Nada de esto está implementado todavía.
> Convención heredada de `CLAUDE.md`: ✅ verificado contra hardware o contra
> el binario, 🎯 intención de diseño sin probar, ❓ ingeniería inversa sin
> verificar en esta unidad.

## 0. Decisión de arquitectura que origina el refactor

El Echo Spot vive al lado del marco. Se reparte así, y el reparto es la
restricción de diseño, no una preferencia:

| | Alexa (fuera de alcance) | Divoom Times Frame (este repo) |
|---|---|---|
| Qué lleva | hora, alarmas, timers, clima, voz | estado del cuarto, trabajo, eventos push |
| Por qué | ya lo hace, con voz y mejor | Alexa no sabe nada de WLED, de la flota ni de Claude Code |

Consecuencia directa: **el reloj grande sale del marco.** Y con él, cualquier
tentación de meter clima o timers.

El marco queda con tres capas:

- **Capa 0 — base / ambiente.** Pixel art del cuarto + los 26 LEDs espejando
  WLED + saludo + cola de logs. Es lo que se ve el 95% del tiempo.
- **Capa 1 — trabajo.** Pomodoro, estado de agentes/Claude Code, telemetría de
  la PC. Ocupa slots propios y solo aparece cuando hay datos.
- **Capa 2 — push.** Interrupciones puntuales desde la LAN que pisan la línea
  principal unos segundos y se van solas.

---

## 1. Inventario: dónde vive hoy cada cosa

### 1.1 La hora

| Qué | Dónde | Se va o se queda |
|---|---|---|
| Elemento `Time` del layout (ID 1, `StartY` 60, `FontSize` 120) | `src/frame/layout.cpp:174-186` | **se va** |
| `configTzTime(TZ_STRING, NTP_SERVER)` | `src/main.cpp:112` | **se queda** |
| `getLocalTime()` para elegir arte de día/noche | `src/frame/layout.cpp:100` | **se queda** |
| `NTP_SERVER`, `TZ_STRING`, `DAY_START_HOUR`, `DAY_END_HOUR` | `config.h` | **se quedan** |
| `FRAME_BRIGHTNESS_NIGHT`, `NIGHT_START_HOUR`, `NIGHT_END_HOUR` | `config.h` | **se quedan y por fin se usan** (hoy nadie las lee) |

⚠️ **Trampa de expectativa.** Quitar el reloj **no libera ningún slot de
texto**: ✅ está verificado (`config.h:185-193`) que el elemento `Time` **no
cuenta** contra el tope de 6 `Text`. Lo que libera son **~210 px de banda
vertical arriba** (`y` 60 → 210), que es bastante, pero el presupuesto de
slots no cambia por este motivo.

⚠️ La placa **sigue necesitando NTP** después de quitar el reloj: la elección
entre `cuarto-dia.png` y `cuarto-noche.png` depende de la hora local, y el
modo nocturno de brillo también. Borrar `configTzTime` "porque ya no hay
reloj" rompe el arte de día/noche de forma silenciosa (cae a noche siempre,
que es el fallback de `art_index()`).

### 1.2 Los slots de texto

Declarados en `src/frame/layout.h:26-35`, dibujados en `layout_build()` y
parcheados en `layout_text_patch()`:

| ID | Nombre | ¿Se dibuja hoy? | Nota |
|---|---|---|---|
| 10 | `SLOT_GREETING` | sí | saludo aleatorio, rota cada 10 min |
| 11 | `SLOT_LOG4` | **no** | residuo de cuando la cola tenía 5 líneas |
| 12 | `SLOT_POMO` | solo si `pomodoro_active` | hoy nadie lo activa (ver §5 de `CLAUDE.md`) |
| 13 | `SLOT_LOG0` | sí | log más reciente |
| 14 | `SLOT_LOG1` | sí | |
| 15 | `SLOT_LOG2` | sí | log más viejo |
| 16 | *(reservado)* | — | lo usaba el cuadro de color, ya retirado |
| 17 | `SLOT_LOG3` | **no** | residuo; `LOG_TAIL_LINES` es 3 |

**Ocupación real: 4 de 6** (5 cuando hay Pomodoro). O sea que hay **2 slots
libres** antes de tocar nada, y esa es la capacidad real disponible — no 6.

### 1.3 Los "modos de pantalla"

No existe una máquina de estados. Lo que hay son condicionales sueltos en
`task_dashboard()` (`src/main.cpp:160-300`):

- `ota_in_progress()` → se salta el ciclo entero.
- `override_active` → no se le escribe nada al marco por 30 min.
- `scene_is_new && cooldown_ok` **o** `needs_refresh` → `frame_install_layout()`.
- siempre → `frame_patch_text()`.
- deadband de color → `frame_set_ambient_light()`.

`Scene` (`state_types.h:9-16`) parece un modo de pantalla pero **no lo es**:
solo elige una imagen de fondo que hoy no existe (`SCENE_ASSETS_READY 0`) y
sirve de disparador de reinstalación. El "modo" visual real lo decide
`art_index()` a partir de `color_name()` + hora.

### 1.4 Trabajo sin commitear que hay que resolver ANTES

`git status` tiene modificados `config.h`, `layout.cpp` y `layout.h`: es el
intento de **declarar las 6 variantes de `Image` siempre, en posición fija**,
mandando las inactivas fuera de pantalla. No está flasheado ni verificado, y
`CLAUDE.md` §3.5(c) todavía dice "SIN RESOLVER".

🎯 Ese cambio es **conceptualmente la misma lección** que este refactor va a
aplicar a los `Text` (ver §3.1): alinearse con el caché por posición en vez de
pelearse con él. Conviene **cerrarlo primero** (verificar en el aparato y
commitear, o descartarlo) para no mezclar dos cambios de layout en el mismo
flasheo y quedarse sin saber cuál rompió qué.

Detalle menor del mismo diff: en `config.h` quedó un comentario huérfano
("Espera tras `ExitCustomControlMode`…") describiendo una constante que ya no
existe, pegado encima de `ART_VARIANT_COUNT`. Limpiarlo de paso.

---

## 2. Limpieza

### 2.1 Se elimina

| Qué | Dónde | Por qué |
|---|---|---|
| Elemento `Time` completo | `layout.cpp:174-186` | Alexa lleva la hora |
| `scene_label()` | `layout.cpp:16-25` | ✅ sin referencias; murió con la línea de Luces |
| `art_variant()` (decl. + def.) | `layout.h:16`, `layout.cpp:129-141` | ✅ sin referencias y **miente**: devuelve `.jpg` que no existen en `assets/v2/` (son `.png`). La reemplazó `art_index()` |
| `SWATCH_BLOCKS`, `SWATCH_X`, `SWATCH_SIZE` | `config.h:265-267` | ✅ sin referencias desde que el cuadro de color salió del layout |
| `FRAME_MAX_TEXT_SLOTS` | `config.h:131` | duplica a `FRAME_MAX_TEXT_VERIFIED`; se conserva la verificada |
| Comentario huérfano sobre el `Exit` | `config.h` (diff sin commitear) | describe una constante inexistente |

### 2.2 Se conserva (aunque parezca muerto)

- `COLOR_OFF` → lo usa `status_server.cpp:70`.
- `frame_exit_custom()` → se llama una vez en el arranque
  (`main.cpp:133`) y es **obligatorio** ahí: sin él, un firmware nuevo con
  otra geometría reinstala un layout del mismo largo y el marco reutiliza la
  vieja. No tocar.
- `frame_set_brightness()` / `frame_screen()` → hoy sin uso, pero son
  justamente el gancho del modo noche (§4.4). Pasan de muertos a usados.
- `Scene`, `scene_from_rgb()`, `layout_scene_asset()`, `SCENE_PATH_*` →
  dormidos detrás de `#if SCENE_ASSETS_READY`, bloqueados por D3 (`adb`). Se
  quedan como están; `Scene` además sigue alimentando el disparador de
  reinstalación.
- `SLOT_LOG3` (17) y `SLOT_LOG4` (11) → **no se borran, se reasignan** (§3).
  Los IDs son el contrato del patch; reciclar un número ya conocido por el
  marco es más barato que inventar otro.

### 2.3 Documentación a actualizar en el mismo commit

- `CLAUDE.md` §0: el reloj deja de ser parte de la base v1 aprobada; anotar
  que el usuario pidió quitarlo el 2026-12-20 y por qué (Echo Spot al lado).
- `CLAUDE.md` §1: los tamaños de payload citados (1452–1455 bytes) quedan
  obsoletos al cambiar el `DispList`.
- `layout.h`: la "historia de los slots" crece con el reloj y con los slots
  nuevos.
- `IDEAS.md`: el corolario "hay 6 slots y ya están los 6 ocupados" es
  **falso** hoy (son 4). Corregirlo o el próximo que lo lea se autocensura
  ideas sin motivo.

---

## 3. Presupuesto de slots (máx. 6 `Text`)

### 3.1 Regla nueva: posición fija, ocultar con cadena vacía

Hoy `SLOT_POMO` **se agrega o no** al `DispList` según haya sesión
(`layout.cpp:198-200`). Eso mueve de posición a todo lo que viene después, y
✅ el marco cachea la geometría por `(Type, posición-en-DispList)`, no por
`ID`. Con tres capas apareciendo y desapareciendo, un `Text` puede quedar
dibujado con la geometría del que ocupaba esa posición antes.

🎯 **Los 6 `Text` se declaran SIEMPRE, en orden fijo.** Ocultar = mandar
`TextMessage` vacío (✅ ya es como se oculta el Pomodoro en el patch). Esto
compra tres cosas:

1. La geometría cacheada de cada posición es correcta por construcción.
2. Un evento push es **solo un patch de texto** (~200 B, barato, sin
   parpadeo), nunca una reinstalación. Es lo que hace viable que la capa 2
   responda en menos de 2 s.
3. Es la misma estrategia que el diff sin commitear aplica a los `Image`
   (§1.4): un criterio, no dos.

El precio: un slot reservado que no se usa no se puede prestar a otro. A
cambio, el push es instantáneo y no arriesga el caché del pixel art.

### 3.2 Reparto propuesto

| Pos | ID | Nombre | Capa | Contenido | Vacío cuando |
|---|---|---|---|---|---|
| 0 | 10 | `SLOT_HEADLINE` (ex-`GREETING`) | 0 / **2** | saludo rotatorio; **lo pisa el evento push** | nunca |
| 1 | 12 | `SLOT_WORK` (ex-`POMO`) | 1 | `Pomodoro 17:42`, o estado del agente si no hay Pomodoro | sin Pomodoro y sin agente |
| 2 | 11 | `SLOT_TELEMETRY` (ex-`LOG4`) | 1 | `CPU 42%  GPU 71%  68C` en una línea | la PC no publica |
| 3 | 13 | `SLOT_LOG0` | 0 | log más reciente | — |
| 4 | 14 | `SLOT_LOG1` | 0 | | — |
| 5 | 15 | `SLOT_LOG2` | 0 | log más viejo | — |

Total: **6 de 6**. El ID 17 (`SLOT_LOG3`) queda **declarado como reserva pero
sin dibujarse**: un séptimo `Text` ✅ simplemente no aparece, así que meterlo
exige decidir qué sale. El 16 se deja quieto (lo ensució el cuadro de color).

Por qué el push pisa la headline en vez de tener slot propio:

- Un slot dedicado a eventos estaría **vacío casi siempre**, y §8 de
  `IDEAS.md` es explícito: un campo muerto entrena a no mirar la pantalla.
- La headline es la línea de mayor peso visual y la que menos se pierde:
  el saludo es agradable pero **desechable**, es justo lo que debe ceder.
- El evento además entra a la cola de logs, así que cuando expira no se
  pierde: baja a la posición 3 y se desvanece como todo lo demás.

### 3.3 Geometría tras liberar la banda del reloj

**APLICADO el 2026-12-20** (fase B hecha; la columna "propuesto" original se
reemplazó por lo que de verdad quedó en el código):

| Elemento | `StartY` antes | `StartY` ahora | `FontSize` |
|---|---|---|---|
| reloj | 60 | — (eliminado) | — |
| headline / saludo | 270 | **70** | 48 (sin cambio) |
| work (Pomodoro) | 340 (condicional) | **150** | 34 |
| telemetry | — | pendiente (fase D) | — |
| pixel art | `ART_Y` 400, `ART_SIZE` 680 | **`ART_Y` 240, `ART_SIZE` 780** | — (termina en 1020) |
| logs | 1110 | 1110 (sin cambio) | 26 |

El saludo **se queda y conserva su `FontSize` 48**: el usuario lo pidió
explícitamente. Sube a la banda del reloj en vez de crecer.

⚠️ Cambiar `ART_SIZE` **obliga** a regenerar los seis PNG: ✅ el marco no
escala, la imagen tiene que llegar exactamente a 780×780 o no se dibuja
(§3.5a de `CLAUDE.md`). Por eso existe `assets/v3/` — y la ruta nueva sirve
además de rompe-caché (§3.5c/d). 780 y no 800 (el ancho del lienzo) para
dejar 10 px de margen por lado en vez de apostar a que el marco acepte un
elemento a ras del borde: si no lo acepta, el síntoma es que **no hay
imagen**.

---

## 4. Máquina de estados y prioridades

### 4.1 Los estados

```
                ┌──────────────┐
                │   BOOT       │ ping + exit_custom + NTP + presets
                └──────┬───────┘
                       v
   ┌──────────────► BASE ◄──────────────┐   capa 0: arte + LEDs + saludo + logs
   │                 │  ^               │
   │        evento   │  │ TTL vencido   │ fin de sesión / sin datos
   │        push     v  │               │
   │              EVENT │               │   capa 2: headline pisada, TTL corto
   │                 (vuelve a la que estuviera debajo)
   │                       │
   │                       v
   └───────────────────  WORK  ──────────┘  capa 1: no es un estado exclusivo,
                                             son slots que se llenan
        OVERRIDE  (30 min, el marco es de la persona)
        OTA       (no se le habla al marco)
        NIGHT     (modificador de BASE, no estado aparte)
```

**Aclaración importante:** las capas 0 y 1 **no compiten**, coexisten — por
eso la capa 1 son slots que se llenan y no un estado que reemplaza. El único
que *interrumpe* es el push, y solo sobre un slot.

### 4.2 Tabla de prioridades

| Prio | Condición | Qué pasa |
|---|---|---|
| 0 | `ota_in_progress()` | no se toca el marco; los eventos se encolan (o se tiran, ver 4.3) |
| 1 | `override_active` | no se toca el marco 30 min; **los eventos NO se muestran**, solo entran al log |
| 2 | evento push `ALERT` | pisa la headline + tiñe los LEDs + 🎯 `Device/PlayBuzzer` opcional |
| 3 | evento push `WARN` / `INFO` | pisa la headline; no toca LEDs |
| 4 | capa 1 (work) | llena sus slots si hay datos |
| 5 | capa 0 (base) | siempre |

El push **no desactiva** el espejo de WLED salvo en `ALERT`. Es el principio
de `IDEAS.md`: el rojo se guarda para lo que de verdad amerita voltear, o
deja de significar algo.

⚠️ Interacción fea a respetar: `override_active` gana sobre el push. Si
alguien está usando el marco desde la app, una alerta que le arrebate la
pantalla es peor que una alerta perdida. El evento entra a la cola de logs y
se ve cuando el marco vuelva.

### 4.3 Cola de eventos

🎯 Propuesta mínima, sin asignación dinámica (consistente con `RoomState`
como POD):

```c
#define EVENT_TTL_DEFAULT_MS 15000   // "unos segundos" y vuelve a la base
#define EVENT_TTL_MAX_MS     60000   // techo, para que nadie clave la headline
#define EVENT_QUEUE_DEPTH    4
#define EVENT_TEXT_LEN       48      // mismo ancho util que LOG_TAIL_LEN
```

- Buffer circular de 4, estático. Más profundidad no sirve: si llegan cinco
  eventos en quince segundos, el quinto ya no es un evento, es un log.
- **Mismo nivel** → el nuevo reemplaza al vigente y **reinicia el TTL** (un
  build que reporta 3 veces no encola 3 pantallas).
- **Nivel mayor** → interrumpe al de menor nivel, que se descarta (ya está
  en los logs).
- **Nivel menor** mientras hay uno mayor vigente → va directo al log, no
  espera turno.
- TTL vencido → la headline vuelve al saludo vigente. El fallback **nunca**
  es cadena vacía: un hueco se lee como "se rompió".
- Todo evento se empuja además a `log_tail` con prefijo de origen, igual que
  hace `peers.cpp`.
- ⚠️ Toda la aritmética con **restas de unsigned** (`now - inicio >= ttl`).
  Es la regla de la casa por el rollover de `millis()` a los ~49 días.

### 4.4 Modo día/noche (el tercer modificador)

Hoy `FRAME_BRIGHTNESS_NIGHT`, `NIGHT_START_HOUR` y `NIGHT_END_HOUR` existen y
**nadie las lee**. Al quedarse el marco sin reloj, el modo noche pasa a ser la
única diferencia nocturna visible, así que vale la pena cerrarlo:

- `NIGHT` → `frame_set_brightness(FRAME_BRIGHTNESS_NIGHT)` una sola vez al
  cruzar el umbral (no en cada ciclo: el marco es lento en red).
- `NIGHT` → eventos `INFO` **no** despiertan la pantalla; `WARN`/`ALERT` sí.
- Ya funciona hoy: `art_index()` elige `cuarto-noche.png` con luces apagadas.
- ⚠️ Antes de que NTP sincronice, `getLocalTime()` falla y se asume noche
  (`layout.cpp:100`). Aplicar brillo nocturno con esa suposición dejaría el
  marco a 15 en pleno día tras un reinicio: **el brillo solo se aplica con
  hora confirmada**, no con el fallback.

### 4.5 De dónde salen los datos de cada capa

| Capa | Fuente | Estado |
|---|---|---|
| 0 ambiente | `wled_source.cpp` → WLED en `.248` | ✅ funciona |
| 1 pomodoro | `peers.cpp` → `.133` publica `pomodoro_active` | ✅ el consumidor existe; ❓ el productor no corre |
| 1 telemetría PC | **no existe** | bloqueado por I-1 de `IDEAS.md`: alguien en la PC tiene que publicar CPU/GPU |
| 1 agente / Claude Code | **no existe** | se resuelve con la capa 2: un hook que haga `POST /event` |
| 2 push | `status_server.cpp` ← LAN | hay que escribirlo (§5) |

🎯 Lo barato de este diseño: **la capa 2 resuelve la capa 1 de Claude Code sin
código nuevo del lado de la PC más allá de un `curl`**. Un hook de Claude Code
que haga `POST /event` ya alimenta el HUD.

---

## 5. Transporte de la capa push

Se extiende `status_server.cpp`, que ya tiene el patrón
(`/greeting?text=…`, `g_server.on(...)`, `g_server.arg(...)`):

```
POST /event   {"text":"build ok","level":"info","ttl_s":15}
GET  /event?text=build+ok&level=warn        <- para curl de una línea
GET  /                                      <- ya existe; añadir el evento vigente
```

- `level` ∈ `info` | `warn` | `alert`; default `info`.
- `ttl_s` se recorta a `EVENT_TTL_MAX_MS`.
- Responde **409** si hay `override_active` y el evento solo fue al log: el
  emisor merece saber que no se mostró. ✅ Regla B1 del repo: nada de
  devolver éxito sin haberlo cumplido.
- ⚠️ Sin autenticación, igual que el resto del endpoint, y **solo LAN**
  (§6 de `CLAUDE.md`: nada de TLS, nada expuesto a internet). `POST /update`
  sí pide credenciales porque escribe flash; un evento de texto no.
- `EVENT_TEXT_LEN` se trunca en el servidor, no en el layout: ✅ el marco
  **recorta** el texto que no cabe en el `Height` del elemento y la segunda
  línea asoma cortada (nota en `layout.h`).

---

## 6. Checklist de implementación

Pasos atómicos. Cada uno compila (`pio run`) y es flasheable por sí solo. El
orden existe para no romper la sincronía con WLED ni el caché del marco.

### Fase A — cerrar lo abierto

- [ ] **A1.** Resolver el diff sin commitear de los `Image` (§1.4): flashear,
      verificar los seis colores en el aparato, y commitear o descartar.
      *Sin esto, cualquier bug posterior tiene dos sospechosos.*
- [ ] **A2.** Limpiar el comentario huérfano de `config.h`.
- [ ] **A3.** `pio run -t clean && pio run` como línea base, y anotar el
      tamaño del payload del layout (el log dice `instalando layout (N bytes)`).

### Fase B — quitar el reloj y extender el arte ✅ CÓDIGO LISTO

- [x] **B1.** Borrado el bloque del elemento `Time` de `layout.cpp`.
- [x] **B2.** Saludo a `y=70` (conserva `FontSize` 48) y Pomodoro a `y=150`.
- [x] **B3.** `assets/v3/`: las seis variantes reescaladas 680→780 (Lanczos,
      PNG RGB truecolor, R/B ya pre-invertidos porque vienen de `/v2`). Mismo
      encuadre en las seis: recortar el margen negro habría movido el cuarto
      de sitio al cambiar de color, porque el halo del neón se derrama hasta
      el borde en rojo/morado/noche y no en azul/cian.
- [x] **B4.** `config.h`: `ART_BASE`→`/v3`, `ART_SIZE` 780, `ART_Y` 240.
      Compila: `pio run` SUCCESS, Flash 79.3 %, RAM 15.9 %.
- [x] **B5.** `git push` de `assets/v3/` a **`main`** (el `ART_BASE` fija esa
      rama, así que una rama aparte no habría servido). ✅ Las seis URLs
      validadas contra el repo local: HTTP 200, `image/png`, sha256 idéntico,
      IHDR 780×780 colortype 2.
      > **No hubo que esperar caché.** El caché de §3.5d muerde al
      > **sobrescribir** una URL existente; `/v3` son rutas nuevas y
      > resolvieron al instante. Es justo para lo que sirve la convención de
      > crear carpeta nueva en vez de pisar la anterior.
- [x] **B6.** Flasheado por OTA (`POST /update`, 1,046,076 B en 7.7 s).
      ✅ Verificado tras el reinicio: `firmware` pasó de `Dec 20 2026
      01:52:16` a `20:10:21`, `uptime_s` 11, marco `reachable`, sin override,
      y el log reporta `instalando layout (2682 bytes)` — ~140 B menos que
      los 2819/2672 de antes, que es justo lo que pesaba el elemento `Time`.
- [x] **B7.** Commits `0dc52d6` (código + arte) y `b8452bf` (docs).
- [ ] **B8.** **Confirmación visual del usuario**: es lo único que la placa no
      puede reportar. El firmware sabe que *mandó* el layout; que el marco
      haya *dibujado* el PNG de 780 solo se ve mirándolo.

### Fase C — limpieza muerta (sin efecto visible)

- [ ] **C1.** Eliminar `scene_label()`, `art_variant()`, `SWATCH_*`,
      `FRAME_MAX_TEXT_SLOTS` (§2.1).
- [ ] **C2.** Compilar y **comparar el tamaño del binario** con A3: debe bajar
      un poco y no debe cambiar nada en pantalla.
- [ ] **C3.** Commit aparte del de la fase B, para que un `git revert` de
      cualquiera de los dos sea limpio.

### Fase D — slots con posición fija

- [ ] **D1.** Renombrar en `layout.h`: `SLOT_GREETING`→`SLOT_HEADLINE`,
      `SLOT_POMO`→`SLOT_WORK`, `SLOT_LOG4`→`SLOT_TELEMETRY`. **Los números no
      cambian** (10, 12, 11): el ID es el contrato con el marco.
- [ ] **D2.** En `layout_build()`, declarar los 6 `Text` **siempre**, en orden
      fijo (§3.1). El Pomodoro deja de ser condicional y pasa a mandar cadena
      vacía.
- [ ] **D3.** Verificar que el relleno `Year` que alterna el largo
      (`layout.cpp:269`) **sigue alternando**: con el `Time` fuera y los slots
      fijos, el largo del `DispList` ya no varía por otra vía, así que ese
      relleno pasa a ser el **único** mecanismo que refresca geometría y
      `FontColor`. ⚠️ No borrarlo; ahora importa más que antes.
- [ ] **D4.** Flashear y confirmar: con y sin Pomodoro simulado, nada se
      encima ni se mueve de sitio.
- [ ] **D5.** Commit.

### Fase E — la capa push

- [ ] **E1.** `src/core/events.{h,cpp}`: cola circular estática, niveles, TTL,
      `event_push()` / `event_current()` / `event_tick()`. Sin red, sin layout.
- [ ] **E2.** `status_server.cpp`: `POST/GET /event` (§5), y exponer el evento
      vigente en `GET /`. Probar con `curl` **antes** de tocar el layout.
- [ ] **E3.** `layout_text_patch()`: la headline sale de `event_current()` y
      cae al saludo cuando no hay evento. Un solo punto de decisión.
- [ ] **E4.** `task_dashboard`: llamar `event_tick()` cada ciclo y respetar
      las prioridades de §4.2 (`ota` y `override` ganan).
- [ ] **E5.** Flashear y probar la cadena completa:
      `curl -X POST .../event -d '{"text":"hola","level":"info"}'` → aparece
      en ≤2 s → se va a los 15 s → el saludo vuelve.
- [ ] **E6.** Probar el caso feo: disparar un evento **durante** un override
      (cambiando el dial a mano) y confirmar el **409** y que el texto sí
      quedó en los logs.
- [ ] **E7.** Commit.

### Fase F — modo noche (opcional, cierra un to-do viejo)

- [ ] **F1.** Aplicar `frame_set_brightness()` al cruzar `NIGHT_START_HOUR` /
      `NIGHT_END_HOUR`, **solo con hora NTP confirmada** (§4.4).
- [ ] **F2.** Suprimir eventos `INFO` de noche.
- [ ] **F3.** Commit y marcar el to-do "brillo nocturno" de `CLAUDE.md` §7.

### Fase G — documentación

- [ ] **G1.** Actualizar `CLAUDE.md` §0, §1 y §2 (tres capas, no "poll →
      clasifica → empuja").
- [ ] **G2.** Corregir el corolario de `IDEAS.md` sobre los 6 slots ocupados.
- [ ] **G3.** Reescribir la "historia de los slots" de `layout.h`.

### Invariantes que ninguna fase puede romper

1. `WLED_MAIN_SEGMENT`, el deadband de color y el espejo de los 26 LEDs:
   **intactos**. Es la parte que el usuario aprobó como v1 y la más visible.
2. El `Year` de 1×1 que alterna el largo del `DispList`: no se borra.
3. Los typos `BackgroudImageAddr` / `BackgroudImageLocalFlag`: no se corrigen.
4. `ART_SIZE` = tamaño exacto de los PNG de `assets/v2/`.
5. `frame_exit_custom()` en el arranque: se queda.
6. Aritmética de tiempo con restas de unsigned.
7. Nada reporta éxito sin haber visto un 2xx.

---

## 7. Lo que este plan deja fuera a propósito

- **Telemetría real de CPU/GPU** (`SLOT_TELEMETRY` nace vacío): necesita un
  productor en la PC. El slot queda reservado y en blanco hasta entonces —
  ⚠️ y si eso se va a tardar, mejor no reservarlo todavía: un slot en blanco
  permanente es exactamente el campo muerto que se quitó de la línea de la PC.
  **Decisión del usuario.**
- **Claude Code**: no se integra nada del lado de la PC; la capa 2 solo abre
  la puerta (`POST /event`) para que un hook la use.
- **El Worker público, `NetData` y el pre-horneado por `adb`** (I-0, I-2):
  siguen en `IDEAS.md`, fuera de alcance.
- **Buzzer en `ALERT`**: ❓ `Device/PlayBuzzer` existe en la API pero no se ha
  probado en esta unidad. Queda como gancho opcional, no como requisito.
