#pragma once

#include "core/secrets.h"

// =====================================================================
// Red
// =====================================================================

// El marco expone su API local en HTTP plano, sin autenticacion, en el
// puerto 9000. Nunca exponer este puerto a internet.
#define FRAME_PORT 9000
#define FRAME_PATH "/divoom_api"

// WLED responde en el puerto 80.
#define WLED_PORT 80
#define WLED_STATE_PATH "/json/state"

// Segmento de WLED que representa "el color del cuarto".
//
// VERIFICADO el 2026-12-19 contra 192.168.0.248: la topologia de 3
// segmentos del diseno YA EXISTE en el dispositivo (seg 0: 0->60 lateral
// izq, seg 1: 60->180 las 3 centrales, seg 2: 180->240 lateral der). Esto
// deja OBSOLETO el desajuste D3 de ../cob-rgbw-led-strip/CLAUDE.md, que
// decia que solo habia un segmento.
//
// Se lee el 1 (central) y no el 0: los laterales siguen reactivos al audio
// y su color cambia solo con la musica, mientras que el central es el que
// lleva color intencional y el que toma el Pomodoro. Un dashboard que
// espeje los laterales estaria mostrando el beat, no el estado del cuarto.
#define WLED_MAIN_SEGMENT 1

// Efecto de WLED que significa "modo Musica": 132 = Gravimeter, VERIFICADO
// el 2026-12-29 contra /json/effects. Se detecta por efecto y no por preset
// porque Alexa lo activa sin preset (WLED reporta ps: -1).
#define WLED_MUSIC_FX 132

// Timeout por request HTTP. MEDIDO el 2026-12-19: WLED responde en 90-140ms,
// pero el marco tiene ping de ~2000ms con 50% de perdida de paquetes (no es
// un aparato rapido en red). 8s deja margen para un reintento interno suyo
// sin que el ESP32 se rinda antes de tiempo.
#define HTTP_TIMEOUT_MS 8000

// Reintentos por request antes de darse por vencido en este ciclo.
#define HTTP_MAX_RETRIES 2
#define HTTP_RETRY_BACKOFF_MS 400

// =====================================================================
// Cadencias
// =====================================================================

// Cada cuanto se consulta el estado de WLED.
#define WLED_POLL_INTERVAL_MS 2000

// Cada cuanto se REINSTALA el layout aunque nada haya cambiado. Es una red
// de seguridad por si el marco pierde el modo custom sin que nos enteremos.
//
// Era 60000 y estaba mal: reinstalar se VE (el marco parpadea ~0.5s y
// vuelve a aparecer exactamente lo mismo), asi que un minuto significaba un
// parpadeo por minuto sin que nada hubiera cambiado. Reportado por el
// usuario el 2026-12-20.
//
// Se subio a 30 min porque el caso que justificaba el refresco corto ya
// tiene deteccion propia: main.cpp reinstala cuando el marco vuelve de
// estar incomunicado (frame_came_back), y lo de "alguien cambio el dial" se
// maneja cediendo el control, no reimponiendo el layout. Lo unico que este
// respaldo cubre es un marco que se reinicie tan rapido que el sondeo de
// CLOCK_CHECK_INTERVAL_MS no lo vea caer.
#define FRAME_FULL_REFRESH_MS (30UL * 60UL * 1000UL)

// --- Override manual del dial ---
//
// El keepalive de arriba pelea con el usuario: si alguien elige otro reloj
// desde la app del celular, la placa se lo arrebataria al siguiente
// refresco. Para evitarlo, se vigila el ClockId que reporta
// Channel/GetClockInfo. Si cambia sin que esta placa lo haya pedido, se
// asume que fue una persona y se cede el control por un rato.
//
// VERIFICADO el 2026-12-19: Device/EnterCustomControlMode NO modifica el
// ClockId (se quedo en 92 antes y despues de instalar el layout). Por eso
// el ClockId sirve como senal limpia de "intervencion humana": solo cambia
// cuando alguien elige otro dial.
#define MANUAL_OVERRIDE_MS (30UL * 60UL * 1000UL)

// Cada cuanto se consulta el ClockId. Aparte del ciclo de WLED a proposito:
// el marco tiene ping de ~2000ms, y meterle un tercer request cada 2s seria
// castigarlo sin necesidad. Un dial lo cambia una persona, no un script.
#define CLOCK_CHECK_INTERVAL_MS 10000

// Minimo entre dos reinstalaciones de layout (EnterCustomControlMode). El
// cambio de escena es caro comparado con un parche de texto, asi que se
// limita para que un parpadeo de las luces no provoque una rafaga.
#define SCENE_CHANGE_COOLDOWN_MS 5000

// --- Flota: las otras placas que se vigilan ---
// 192.168.0.133 expone un JSON de estado en "/". Es la unica vigilable hoy:
// el ESP32 de WLED corre firmware de fabrica y el de ../wake-up-system
// todavia no tiene endpoint.
#define PEER_PC_HOST "192.168.0.133"

// El sondeo es lento a proposito: son eventos de otra placa, no telemetria
// en vivo, y cada request compite con los del marco.
#define PEER_POLL_INTERVAL_MS 15000

// Cada cuanto cambia el saludo del slot principal.
#define GREETING_ROTATE_MS (10UL * 60UL * 1000UL)

// Cuantos presets de WLED se cachean por nombre. Hoy hay 4 ("Two Dots",
// "Breathe", "Aurora", "Colorwaves"), los mismos que estan atados a Alexa.
#define WLED_MAX_PRESETS 16
#define WLED_PRESET_NAME_LEN 24

// =====================================================================
// Escenas (imagenes pre-horneadas en el almacenamiento del marco)
// =====================================================================

// Las imagenes NO se pueden parchear en vivo ni servir desde la LAN: las
// URLs de los elementos Image las resuelve la nube de Divoom, y solo
// f.divoom-gz.com esta en whitelist de forma confiable. El rodeo es dejar
// los JPG en el propio aparato (64 GB) y referenciarlos con
// BackgroudImageLocalFlag = 1.
//
// Se empujan UNA sola vez, por USB, desde una PC con adb:
//     adb push cuarto_rojo.jpg /userdata/rd_cuarto_rojo.jpg
//
// Despues de eso la PC sale del circuito para siempre. Prefijo "rd_" para
// no mezclarlas con los presets de fabrica de Divoom.
#define SCENE_PATH_OFF    "/userdata/rd_apagado.jpg"
#define SCENE_PATH_WARM   "/userdata/rd_calido.jpg"
#define SCENE_PATH_COOL   "/userdata/rd_frio.jpg"
#define SCENE_PATH_RED    "/userdata/rd_rojo.jpg"
#define SCENE_PATH_FOCUS  "/userdata/rd_focus.jpg"

// Mientras no existan los JPG en el aparato, arrancar sin fondo evita que
// el marco se quede en negro por una ruta invalida.
#define SCENE_ASSETS_READY 0

// =====================================================================
// Layout del marco
// =====================================================================

// Lienzo en vertical. El panel es de 1280x800; montado en retrato, el
// modo de control custom espera fondos de exactamente 800x1280.
#define FRAME_CANVAS_W 800
#define FRAME_CANVAS_H 1280

// Topes por layout impuestos por el firmware del marco.
#define FRAME_MAX_TEXT_SLOTS 6
#define FRAME_MAX_IMAGE_SLOTS 10
#define FRAME_MAX_NETDATA_SLOTS 6

// Fuente base. 52 = "OPPO Sans-Blod". Se usa para los elementos sin
// personalidad propia (rellenos, campos de fuente de los Image).
#define FRAME_FONT_ID 52

// Fuente de la hora y el saludo. 414 = "Orbitron-Black", geometrica y
// sci-fi. ELEGIDA el 2026-12-20 probando seis candidatas en el aparato con
// el layout completo y el pixel art puesto: Zpix, Silkscreen, Orbitron,
// Bebas Neue, DS-Digital y ProggyClean.
//
// La lista completa de ~200 fuentes sale de Device/GetLocalFontList (OJO:
// Channel/GetFontList y Device/GetFontList NO existen en el Frame).
#define UI_FONT_ID 414

// --- Cola de logs: estilo "matrix" con decaimiento de fosforo ---
//
// ELEGIDO el 2026-12-19 tras probar cuatro estilos en vivo sobre el marco.
// Se descartaron: ambar CRT (el color no convencio), semaforo por nivel
// (verde/ambar/rojo) y bloque con fondo verde -- este ultimo gustaba, pero
// se prefirio conservar el desvanecido.
//
// El decaimiento y el color por severidad son EXCLUYENTES: los dos usan
// FontColor. Se eligio que el color diga que tan RECIENTE es la linea.
#define COLOR_LOG_NEW "#00FF41"   // el mas reciente, brillante
#define COLOR_LOG_MID "#00B82E"
#define COLOR_LOG_OLD "#00701C"   // el mas viejo, casi apagado

// 276 = "ProggyClean Regular", monoespaciada de programador. Salio de
// Device/GetLocalFontList (OJO: Channel/GetFontList y Device/GetFontList NO
// existen en el Frame; solo esa).
#define LOG_FONT_ID 276
#define LOG_FONT_SIZE 26

// Separacion vertical entre renglones de log. Tiene que ser mayor que
// LOG_FONT_SIZE + 12 (la altura del elemento) o se enciman.
#define LOG_LINE_SPACING 40
#define LOG_FIRST_Y 1110

// =====================================================================
// Presupuesto de elementos del layout
// =====================================================================
//
// VERIFICADO el 2026-12-20 instalando 1 Time + 8 Text numerados: se dibujan
// EXACTAMENTE 6 Text y el 7 y el 8 no aparecen. El elemento Time NO cuenta
// contra ese tope.
//
// Antes se habia concluido lo contrario, por un error de conteo: en la
// prueba anterior se etiqueto como "SEPTIMO" un elemento que era el SEXTO,
// porque se conto el reloj dentro de la secuencia. El sintoma fue que el
// firmware instalaba 8 Text y solo se veian 2 de los 4 renglones de log.
//
// Reparto actual de los 6:
//   1  saludo
//   2  Luces + cuadro de color (fundidos: un Text tiene un solo FontColor)
//   3-6  cuatro renglones de log
//   (el Pomodoro entra solo cuando hay sesion activa, sacrificando el log
//    mas viejo)
//
// Los Image tienen su propio tope de 10, aparte.
#define FRAME_MAX_TEXT_VERIFIED 6

// --- Hora local (NTP) ---
//
// La placa no sabia la hora. Hace falta para elegir entre el pixel art de
// dia y el de noche cuando las luces estan apagadas.
//
// Mexico no observa horario de verano desde 2022, asi que CST6 fijo es
// correcto y no hace falta cargar la base de zonas horarias.
#define NTP_SERVER "pool.ntp.org"
#define TZ_STRING "CST6"

// Franja considerada "de dia" para elegir variante del pixel art.
#define DAY_START_HOUR 7
#define DAY_END_HOUR 19

// --- Pixel art del cuarto ---
//
// Se sirve desde GitHub. VERIFICADO el 2026-12-20: los elementos Image SI
// cargan URLs de terceros en este firmware (raw.githubusercontent.com
// funciono), pese a que la documentacion de la comunidad dice que solo
// f.divoom-gz.com esta en whitelist. upload.wikimedia.org NO cargo, asi que
// el filtro existe pero no es tan estricto; probar antes de confiar en un
// host nuevo.
//
// Ventaja sobre adb: cambiar el arte es un git push, no un cable.
// OJO con la carpeta /v3: ahi viven las imagenes con los canales R y B
// PRE-INVERTIDOS. El decodificador del marco los intercambia al dibujar
// (verificado el 2026-12-20: la madera salia azul, la pared azul salia
// cafe, el cubo Rubik azulado), asi que invertirlos en el archivo cancela
// el error y en pantalla se ven bien.
//
// /v3 = las mismas de /v2 reescaladas a 780x780 (Lanczos) al quitarse el
// reloj del layout. NO se recorto ni se recompuso nada: el encuadre es
// identico en las seis, porque si una variante cambiara de encuadre el
// cuarto "saltaria" de sitio al cambiar de color.
//
// La carpeta nueva ademas sirve de rompe-cache: el marco cachea el bitmap
// por posicion-en-DispList y jamas vuelve a pedir la misma URL. Si hay que
// corregir el arte otra vez, crear /v4 en vez de sobrescribir /v3.
//
// OJO: las imagenes las baja el marco de GitHub, no de la LAN. Un ART_BASE
// nuevo NO sirve hasta que los PNG esten EN EL REMOTO (git push) y haya
// pasado el cache de raw.githubusercontent (unos minutos). Flashear antes
// de eso deja el marco sin arte y parece un bug del firmware.
#define ART_BASE "https://raw.githubusercontent.com/AlfonsoZen/room-dashboard/main/assets/v3"
// ART_SIZE tiene que coincidir EXACTO con las dimensiones del PNG en
// assets/. VERIFICADO el 2026-12-20 tras seis rondas de pruebas: el marco
// NO escala las imagenes. Un elemento Image solo dibuja si la imagen viene
// a su Width/Height declarados.
//
// No era el formato (JPEG vs PNG), ni el peso (un JPEG de 64 KB fallaba y
// un PNG de 78 KB funcionaba), ni un techo de 300 px: era la coincidencia.
// Si se cambia este numero, hay que regenerar los PNG al mismo tamano.
//
// 680 -> 780 el 2026-12-20, al quitar el reloj: su banda (y 60..210) se le
// dio al arte. 780 y no 800 (el ancho del lienzo) a proposito: deja 10 px
// de margen por lado en vez de apostar a que el marco acepte un elemento
// exactamente a ras del borde. Si no dibuja, el sintoma es que no hay
// imagen -- no vale la pena arriesgar eso por 20 px.
#define ART_SIZE 780
#define ART_X ((FRAME_CANVAS_W - ART_SIZE) / 2)

// Arranca debajo del saludo (y 70..130) y de la linea de Pomodoro, que
// aparece y desaparece en y 150..196. Termina en 1020, 90 px antes de que
// empiece la cola de logs en LOG_FIRST_Y.
#define ART_Y 240

// Cuantas variantes de arte hay en assets/v3/. Todas se declaran en cada
// layout; ver el comentario largo en layout.cpp.
#define ART_VARIANT_COUNT 6

// --- Cuadro de color del cuarto ---
//
// Caracteres de bloque VERIFICADOS en el marco el 2026-12-20: U+2588 (lleno)
// y U+2586 se dibujan bien; U+25A0 y U+25CF salen como "XX". Tambien sirven
// "#" y "*".
//
// Va en un elemento Text aparte y no dentro de la linea de Luces porque un
// Text tiene un solo FontColor: asi la etiqueta se queda legible en blanco y
// el cuadro lleva el color real, escalado por el brillo.
// U+2586 (bloque bajo): mas bajito que U+2588, que se veia grande.
#define SWATCH_BLOCKS "\u2586\u2586"
#define SWATCH_X 580
#define SWATCH_SIZE 34

// Gris de "apagadas". No negro: el negro sobre fondo negro desaparece y no
// comunica "apagado", comunica "roto".
#define COLOR_OFF "#5a5a5a"

// Paleta (gruvbox dark, combina con las tiras en calido).
#define COLOR_FG   "#ebdbb2"
#define COLOR_BG   "#1d2021"
#define COLOR_DIM  "#928374"
#define COLOR_WARN "#fabd2f"
#define COLOR_BAD  "#fb4934"
#define COLOR_OK   "#b8bb26"

// =====================================================================
// Espejo de los LEDs del marco
// =====================================================================

// Los 26 LEDs RGB del marco se tinen del mismo color que el segmento
// central de WLED. Es la parte mas visible del proyecto: el color se
// percibe de reojo, sin tener que leer la pantalla.

// Brillo minimo cuando las luces estan encendidas. WLED puede reportar un
// bri muy bajo y el mapeo directo dejaria los LEDs practicamente apagados,
// lo que se ve como una falla en vez de como un reflejo.
#define AMBIENT_MIN_BRIGHTNESS 15

// Efecto de la barra de LEDs. VERIFICADO visualmente el 2026-12-19,
// manteniendo todo lo demas identico y alternando solo este campo:
//
//   0 -> enciende SOLO el principio de la barra, quieto  <-- NO usar
//   1 -> enciende TODA la barra, animado
//
// No fue el brillo: con Brightness 100 y efecto 0 la barra seguia parcial
// (confirmado leyendo de vuelta: bri=100, fx=0, y aun asi parcial).
//
// Quedan sin explorar los efectos 2-11. Si algun dia molesta que el 1
// anime, ahi habria que buscar uno que llene la barra y se quede quieto.
#define AMBIENT_EFFECT 1

// Efecto en modo Musica (EqOnOff = 1). VERIFICADO visualmente el 2026-12-30:
// con 0 los LEDs reaccionan a la musica; con 1 el marco acepta y guarda
// EqOnOff = 1 pero NO reaccionan.
#define AMBIENT_EFFECT_MUSIC 0

// Cambio minimo por canal para volver a mandar el color. Evita gastarle
// requests al marco (que responde lento) por variaciones imperceptibles.
#define AMBIENT_COLOR_DEADBAND 6

// =====================================================================
// Brillo
// =====================================================================

// El marco acepta 0-100. De noche baja solo para no gritar a medianoche.
#define FRAME_BRIGHTNESS_DAY 70
#define FRAME_BRIGHTNESS_NIGHT 15
#define NIGHT_START_HOUR 23
#define NIGHT_END_HOUR 7

// =====================================================================
// Servicios de red propios de esta placa
// =====================================================================

// Nombre con el que se anuncia por mDNS. Permite subir firmware a
// "room-dashboard.local" en vez de a una IP que el DHCP puede cambiar.
// OJO: mDNS NO resuelve desde WSL2 (probado en ../cob-rgbw-led-strip, D1),
// asi que para subir desde WSL hay que usar la IP de todos modos.
#define NET_HOSTNAME "room-dashboard"

// Servidor HTTP de estado. Existe porque leer el serial por usbip en WSL es
// fragil: el enlace se degrada bajo carga (vhci_hcd: urb->status -104) y el
// puerto devuelve basura constante a cualquier baud, lo que PARECE un boot
// loop sin serlo. Un GET a / dice lo mismo y no depende del USB.
#define STATUS_PORT 80

// Cada cuanto se bombean ArduinoOTA y el servidor HTTP. Tiene que ser
// agresivo: durante una subida OTA, handle() es quien escribe la flash.
#define NET_PUMP_INTERVAL_MS 50

// =====================================================================
// Diagnostico
// =====================================================================

// LED integrado de la placa. Parpadea mientras no hay Wi-Fi.
#define STATUS_LED_PIN 2
