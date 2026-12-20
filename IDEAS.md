# Banco de ideas — room-dashboard

Todo lo que podría hacer este marco, recogido de la lluvia de ideas del
**2026-12-19** más lo que fue apareciendo al explorar la API real.

**Nada de esto está decidido.** Se irá adoptando o descartando con el tiempo.
No implementar nada de aquí sin pedirlo explícitamente.

> **Estado base:** la [v1](#la-base-que-ya-existe-v1) ya está corriendo y
> aprobada. Lo de aquí es lo que viene encima.

---

## La base que ya existe (v1)

Lo que el marco hace hoy, para no proponerlo otra vez:

- Espeja el color del segmento central de WLED en los 26 LEDs del marco.
- Saludo aleatorio (28 variantes), rotando cada 10 min.
- Línea de Luces: `apagadas` / nombre del preset de Alexa / escena + brillo.
- Línea de Pomodoro, visible solo cuando hay sesión activa.
- Cola de 3 logs estilo terminal, verde fósforo con decaimiento, que mezcla
  los eventos de esta placa con los de `192.168.0.133`.
- Cede el control del marco 30 min si alguien cambia el dial desde la app.
- Endpoint HTTP de estado y actualización de firmware por Wi-Fi.

---

## Lo que habilita casi todo lo demás

Estas tres no son features, son infraestructura. Varias ideas de abajo
dependen de ellas.

### I-0 · El shim público (Cloudflare Worker)
El límite real no es la pantalla: es que `NetData` necesita una **URL
pública** y solo extrae **un escalar** por slot (máximo 6). Un Worker gratis
recibe cualquier API del mundo y la reduce a `{"v": "..."}`, que el marco jala
con `RuleInfo: "s:v"`. Seis slots, seis workers, y **nada tuyo tiene que estar
encendido** — ni la laptop ni la ESP32.

Complementa a la placa: ella lleva lo local (WLED, flota), el Worker lo de
internet.

### I-1 · Que las otras placas publiquen su estado
`192.168.0.133` ya expone un JSON en `/` y la v1 lo consume. Falta
`../wake-up-system`, que no expone nada. Un endpoint ahí desbloquea la línea
de la PC y mete sus eventos (aplausos, disparos del relevador, Alexa) a la
cola de logs.

Es el prerequisito de varias ideas de abajo. Conviene hacerlo junto con la
rotación de credenciales y la identificación de `.133`: las tres son la misma
placa y el mismo reflasheo.

### I-2 · Pre-horneado a granel
El marco tiene **64 GB**. Cualquier cosa rasterizable de antemano cabe por
cientos. El repo `dragonpaw/divoom` metió ~300 JPGs indexados de cocteles y
~121 de NASA para no tocar la red en tiempo de display.

Bloqueado por: hay que verificar que esta unidad acepte `adb` por USB. Es el
único pendiente que puede resultar imposible.

---

## Dev

- **Semáforo de CI ambiental.** Un Worker reduce el último run de GitHub
  Actions a `pass`/`fail`/`running` y los 26 LEDs se tiñen. No es un dashboard
  que lees: es una pared que sabes de reojo. Rojo en tu periferia mientras
  cocinas.
  > Chocaría con el espejo de WLED, que ya usa los LEDs. Habría que decidir
  > quién gana, o reservar el rojo para alarmas y el resto para el cuarto.
- **Estado de sesiones de agente / builds largos.** Ya existe precedente para
  el Times Gate: [`MightY86/mightys-times-gate`](https://github.com/MightY86/mightys-times-gate).
  Cuando lanzas algo largo y te vas, el marco te dice si sigue corriendo.
- **Cola de revisión.** PRs esperándote, issues asignados, comentarios sin
  responder. El punto no es el dato: es no abrir GitHub.
- **Salud de la flota.** Parcialmente hecho en v1 (la cola de logs ya reporta
  caídas y reinicios de `.133`). Falta `wake-up-system` — ver I-1.
- **Latido del último deploy.** Un slot que diga cuándo fue el último deploy
  exitoso. Las cosas que llevan dos semanas sin tocarse se vuelven invisibles
  hasta que fallan.

## Estudiante

- **Siguiente clase + cuenta regresiva.** `"Cálculo · en 42 min"`, desde un
  iCal vía Worker. Es la información que más veces al día buscas en el celular
  y la que más fácil se delega a una pantalla que ya está ahí.
- **Flashcards pre-horneadas.** La mejor de todas, en mi opinión. 300 tarjetas
  como JPGs 800×1280, rotando cada pocos minutos → **repetición espaciada
  pasiva**: no te sientas a estudiar, solo vives en el cuarto. Para
  vocabulario, fórmulas o definiciones es brutalmente efectivo, y es
  exactamente el patrón que el aparato hace bien: imagen estática, cambio poco
  frecuente, cero red. Depende de I-2.
- **Cuenta regresiva a exámenes y entregas.** Los deadlines lejanos no se
  sienten reales hasta que los ves todos los días.
- **Modo estudio integrado.** El Pomodoro ya controla el segmento central.
  Súmale que el marco cambie a escena de concentración (reloj grande, cero
  distracciones, LEDs ámbar) y vuelva a normal en el descanso. Una sola
  acción, tres superficies.

## Deportista

- **Racha de días entrenados.** Un número gordo. Es el único widget de fitness
  que de verdad cambia comportamiento; lo demás son gráficas que nadie vuelve
  a ver.
- **Recuperación del wearable.** Garmin/Whoop/Strava → un Worker reduce HRV o
  readiness a un escalar y los LEDs van de verde a rojo. Te dice si hoy toca
  fuerte **antes** de que lo decidas con ego.
- **Qué toca hoy.** `"Jueves · Empuje · 5×5"`. Texto plano, nada de apps.
- **Clima para correr.** Esta es gratis: los widgets `Weather` y `Temperature`
  son **nativos del marco y autoactualizables**. Cero código, cero Worker.
- **Temporizador de descanso con la perilla.** El marco trae perilla rotatoria
  y micrófono. **No encontré documentación de que el knob sea legible por
  API** — tratar como experimento. Si no se puede, el doble aplauso ya lo
  detecta `wake-up-system`.

## Transversales

- **Modo según presencia.** PC encendida → modo trabajo. PC apagada después de
  las 11 → reloj tenue y nada más. El marco no debería gritarte a medianoche.
  Depende de I-1, y de meterle NTP a la placa (hoy no sabe la hora).
- **Briefing de mañana.** Una escena que solo existe de 7 a 9 a.m.: clima,
  primera clase, qué entrenamiento toca, si algo se rompió en la noche.
  Después se va sola.
- **Fotos y contador de aniversario.** El aparato es literalmente un marco de
  fotos y fue un regalo de la novia. La app lo hace sin código. Vale la pena
  dejarlo en la rotación entre tanto dashboard.

---

## Capacidades del aparato que descubrimos y no usamos

Salieron al mapear el espacio de nombres de la API. **Todas verificadas como
existentes en esta unidad**, ninguna probada a fondo:

| Comando | Para qué podría servir |
|---|---|
| `Draw/SendHttpText` | mandar texto sin instalar un layout completo |
| `Draw/SendHttpGif` + `Draw/ResetHttpGifId` | animaciones propias cuadro por cuadro |
| `Device/PlayBuzzer` | **alarma audible** — Pomodoro, CI roto, temporizador del gym |
| `Tools/SetTimer` | temporizador nativo, sin reimplementarlo |
| `Tools/SetStopWatch` | cronómetro nativo (¿series del gym?) |
| `Tools/SetScoreBoard` | marcador nativo (¿racha? ¿partidas?) |
| `Tools/SetNoiseStatus` | medidor de ruido con el micrófono del marco |
| `Device/SetScreenRotationAngle` | girar el lienzo sin desmontar nada |
| `Device/SetMirrorMode` | espejo |
| `Device/PlayTFGif` | reproducir GIFs del almacenamiento interno |
| `Device/GetLocalFontList` | ~200 fuentes disponibles |
| `Channel/SetEqPosition` | el visualizador de audio del marco |
| `Channel/CloudIndex` | canales de la nube de Divoom |

`Device/PlayBuzzer` es la que más me llama: convierte cualquier alerta visual
en una que no puedes ignorar.

---

## Variantes de diseño que quedaron en la banca

Probadas en vivo el 2026-12-19 y **descartadas, no desechadas** — se pueden
retomar:

- **Bloque con fondo verde oscuro** detrás de la cola de logs, estilo ventana
  de terminal incrustada. Gustó, pero se prefirió conservar el desvanecido.
- **Ámbar CRT (VT220)** para la cola. El color no convenció.
- **Semáforo por nivel** (verde `I>` / ámbar `W>` / rojo `E>`). Descartado.
  > **Híbrido no probado:** decaimiento verde para `I>`, pero que un `E>`
  > rompa el patrón y salga en rojo. Lo mejor de ambos, a costa de más lógica.
- **Fuentes sin probar:** `144 Silkscreen`, `426 Zpix`, `66 Square pixel 12`,
  `370 Oxanium`, `414 Orbitron-Black`, `272 ArcadeClassic`, `98 8-bit Arcade`,
  `24 DS Digital`. La infraestructura de pruebas ya existe: disparar el
  override para abrir una ventana limpia de 30 min y alternar variantes.
- **Acentos.** Se escribió `Frío Cálido ñ ¿á é í ó ú?` en el marco pero nunca
  se confirmó si la fuente los renderiza. Hoy todas las etiquetas van sin
  acentos por precaución.

---

## El principio de diseño a respetar

El repo `dragonpaw/divoom` rota **28 escenas cada 3 minutos**. Suena increíble
y probablemente es un error: **cuando todo rota, nada se lee** — el cerebro
aprende a ignorar la pantalla igual que ignora los banners.

Lo que funciona es **una cosa glanceable y permanente** más **color como canal
de alarma** en los LEDs. El color se percibe sin mirar; el texto exige
atención. Guardar el rojo para lo que de verdad amerita voltear (CI roto,
ESP32 caída) y dejar el resto en texto quieto.

Corolario práctico: **hay 6 slots de texto y ya están los 6 ocupados.** Toda
idea nueva compite por un slot, no se suma. Antes de agregar algo, decidir qué
sale.
