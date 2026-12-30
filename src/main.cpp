#include <Arduino.h>
#include <WiFi.h>
#include <esp_log.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "core/config.h"
#include "core/log_tail.h"
#include "core/state_types.h"
#include "frame/divoom_client.h"
#include "frame/greetings.h"
#include "frame/layout.h"
#include "net/ota.h"
#include "net/status_server.h"
#include "sources/peers.h"
#include "sources/wled_source.h"

namespace {

const char *TAG = "main";

RoomState g_state = room_state_init();
SemaphoreHandle_t g_state_mutex = nullptr;

// Copia del estado bajo mutex. Se le inyecta al servidor de estado para que
// no tenga que conocer el mutex ni la variable global.
RoomState snapshot_state() {
    RoomState copy;
    xSemaphoreTake(g_state_mutex, portMAX_DELAY);
    copy = g_state;
    xSemaphoreGive(g_state_mutex);
    return copy;
}

// CORE 0: bombea OTA y el servidor de estado. Tarea propia y de prioridad
// alta porque durante una subida OTA es ArduinoOTA.handle() quien escribe
// la flash: si se atrasa, la subida se cae.
void task_net(void *pv) {
    (void)pv;

    while (WiFi.status() != WL_CONNECTED) {
        vTaskDelay(pdMS_TO_TICKS(250));
    }

    ota_begin();
    status_server_begin(snapshot_state);

    for (;;) {
        ota_handle();
        status_server_handle();
        vTaskDelay(pdMS_TO_TICKS(NET_PUMP_INTERVAL_MS));
    }
}

// CORE 0: mantiene el Wi-Fi arriba. Separada de la tarea del dashboard
// para que una caida de red no congele la logica de pantalla.
// Leccion B2 heredada de ../wake-up-system: nada de bucles de reconexion
// que bloqueen para siempre.
void task_wifi(void *pv) {
    (void)pv;

    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    WiFi.setAutoReconnect(true);

    uint32_t backoff_ms = 1000;

    for (;;) {
        if (WiFi.status() != WL_CONNECTED) {
            digitalWrite(STATUS_LED_PIN, HIGH);
            RD_LOGI(TAG, "conectando a %s", WIFI_SSID);
            WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

            uint32_t waited = 0;
            while (WiFi.status() != WL_CONNECTED && waited < 15000) {
                vTaskDelay(pdMS_TO_TICKS(250));
                waited += 250;
            }

            if (WiFi.status() == WL_CONNECTED) {
                RD_LOGI(TAG, "Wi-Fi ok, IP: %s", WiFi.localIP().toString().c_str());
                digitalWrite(STATUS_LED_PIN, LOW);
                backoff_ms = 1000;
            } else {
                RD_LOGW(TAG, "sin Wi-Fi, reintento en %lums", (unsigned long)backoff_ms);
                vTaskDelay(pdMS_TO_TICKS(backoff_ms));
                backoff_ms = min(backoff_ms * 2, (uint32_t)60000);
            }
            continue;
        }

        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}

// CORE 0: el bucle principal. Lee WLED, decide la escena, y empuja al
// marco. Prioridad baja: nada de esto es urgente.
void task_dashboard(void *pv) {
    (void)pv;

    // Espera a tener red antes del primer contacto con el marco.
    while (WiFi.status() != WL_CONNECTED) {
        vTaskDelay(pdMS_TO_TICKS(500));
    }

    greeting_init();

    // Hora local, para elegir el pixel art de dia o de noche. No bloquea:
    // si NTP tarda, art_index() asume noche hasta que sincronice.
    configTzTime(TZ_STRING, NTP_SERVER);
    struct tm t;
    if (getLocalTime(&t, 4000)) {
        RD_LOGI(TAG, "hora NTP: %02d:%02d", t.tm_hour, t.tm_min);
    } else {
        RD_LOGW(TAG, "NTP no respondio todavia");
    }

    // Los nombres de los presets se leen una sola vez: casi nunca cambian y
    // /presets.json es grande comparado con /json/state.
    const int presets = wled_fetch_preset_names();
    RD_LOGI(TAG, "%d presets de WLED en cache", presets);

    if (frame_ping()) {
        RD_LOGI(TAG, "marco responde en %s:%d", FRAME_HOST, FRAME_PORT);
        // Obligatorio antes del primer layout: el marco cachea las
        // propiedades de cada elemento por (Type, posicion-en-DispList), no
        // por ID. Sin este Exit, un firmware nuevo que cambie FontColor,
        // FontSize o FontID reinstala un layout del mismo largo y el
        // aparato REUSA la geometria vieja -- los colores nuevos se
        // ignorarian en silencio.
        frame_exit_custom();
    } else {
        RD_LOGW(TAG, "el marco NO responde; revisar FRAME_HOST en secrets.h");
    }

#if SCENE_ASSETS_READY
    Scene last_scene = Scene::UNKNOWN;
#endif
    uint32_t last_scene_change_ms = 0;
    uint32_t last_full_refresh_ms = 0;
    bool layout_installed = false;

    // Estado con el que se construyo el layout vigente. Son los UNICOS tres
    // datos del cuarto que cambian el DispList; ver el comentario largo en
    // el bucle. -2 en el indice de arte porque -1 ya significa "sin arte".
    int last_art_idx = -2;
    bool last_pomo_active = false;
    bool last_frame_reachable = false;

    // Override manual: ver MANUAL_OVERRIDE_MS en config.h. expected_clock_id
    // arranca en -1 ("todavia no se cual es") para que la primera lectura
    // solo establezca la linea base y no se interprete como intervencion.
    // Ultimo color empujado a los LEDs del marco. -1 = todavia ninguno.
    uint32_t last_greeting_ms = 0;

    int16_t last_amb_r = -1, last_amb_g = -1, last_amb_b = -1;
    bool last_amb_on = false;
    bool last_amb_music = false;

    int32_t expected_clock_id = -1;
    uint32_t last_clock_check_ms = 0;
    bool override_active = false;
    uint32_t override_started_ms = 0;

    for (;;) {
        // Durante una subida OTA no se le habla al marco: cada request
        // tarda hasta 8s y le robaria tiempo de red a la actualizacion.
        if (ota_in_progress()) {
            vTaskDelay(pdMS_TO_TICKS(200));
            continue;
        }

        RoomState local;
        xSemaphoreTake(g_state_mutex, portMAX_DELAY);
        local = g_state;
        xSemaphoreGive(g_state_mutex);

        wled_poll(&local);
        peers_poll(&local);
        local.wifi_rssi = WiFi.RSSI();
        local.uptime_s = millis() / 1000;
        local.free_heap = ESP.getFreeHeap();

        xSemaphoreTake(g_state_mutex, portMAX_DELAY);
        g_state = local;
        xSemaphoreGive(g_state_mutex);

        const uint32_t now = millis();

        // --- Override manual del dial ---------------------------------
        // Toda la aritmetica de tiempo usa restas de unsigned a proposito:
        // es segura cuando millis() da la vuelta a los ~49 dias, mientras
        // que comparar contra un "deadline" precalculado no lo es.
        if (override_active && (now - override_started_ms) >= MANUAL_OVERRIDE_MS) {
            override_active = false;
            layout_installed = false; // fuerza reinstalacion al retomar
            RD_LOGI(TAG, "override vencido, retomo el marco");
        }

        if ((now - last_clock_check_ms) >= CLOCK_CHECK_INTERVAL_MS) {
            last_clock_check_ms = now;
            int32_t clock_id = frame_get_clock_id();

            local.frame_reachable = (clock_id >= 0);
            local.frame_clock_id = clock_id;

            if (clock_id >= 0) {
                if (expected_clock_id >= 0 && clock_id != expected_clock_id && !override_active) {
                    override_active = true;
                    override_started_ms = now;
                    RD_LOGI(TAG, "dial %ld->%ld: es una persona, cedo %lu min",
                             (long)expected_clock_id, (long)clock_id,
                             (unsigned long)(MANUAL_OVERRIDE_MS / 60000UL));
                }
                expected_clock_id = clock_id;
            }
        }

        local.override_active = override_active;
        local.override_left_s = override_active
            ? (MANUAL_OVERRIDE_MS - (now - override_started_ms)) / 1000UL
            : 0UL;

        // Republica el estado ya con los campos del marco resueltos, para
        // que el servidor de estado no muestre datos de hace un ciclo.
        xSemaphoreTake(g_state_mutex, portMAX_DELAY);
        g_state = local;
        xSemaphoreGive(g_state_mutex);

        if (override_active) {
            // Nada de escribirle al marco mientras el usuario manda. No se
            // llama ExitCustomControlMode: al elegir otro dial el marco ya
            // salio del modo custom, y Exit restauraria el dial ANTERIOR,
            // que es justo pelearse con la persona.
            vTaskDelay(pdMS_TO_TICKS(WLED_POLL_INTERVAL_MS));
            continue;
        }
        // --------------------------------------------------------------

        // Rota el saludo. No fuerza reinstalacion del layout: el parche de
        // texto del final del ciclo ya lo lleva.
        if ((now - last_greeting_ms) >= GREETING_ROTATE_MS) {
            last_greeting_ms = now;
            // Un saludo puesto a mano desde /greeting?text=... no se pisa.
            if (!greeting_is_custom()) {
                RD_LOGI(TAG, "saludo -> \"%s\"", greeting_pick());
            }
        }

        // --- Cuando REINSTALAR el layout -----------------------------
        //
        // Reinstalar se VE: el marco parpadea ~0.5s. Asi que la regla es
        // reinstalar solo si el DispList de verdad va a quedar distinto, y
        // dejar todo lo demas al parche de texto, que es invisible.
        //
        // Antes se reinstalaba por cambio de COLOR, con deadband de 6 por
        // canal y comparacion EXACTA de brillo. Eso tenia sentido cuando el
        // layout llevaba el cuadro de color y la linea de Luces, cuyo
        // FontColor no es parcheable. Ya no existe ninguno de los dos: hoy
        // todos los FontColor del layout son constantes.
        //
        // Lo unico que el estado del cuarto decide es CUAL de las seis
        // imagenes esta en pantalla. Dos morados distintos dan el mismo
        // art_index() y no justifican reinstalar nada.
        //
        // De paso, art_index() cubre gratis el cambio de dia a noche con las
        // luces apagadas: ahi el color no se mueve y antes solo lo atrapaba
        // el refresco ciego de 60s.
        const int art_idx = art_index(local);

        const bool art_is_new = (art_idx != last_art_idx);
        // El elemento del Pomodoro se AGREGA O NO al DispList, asi que su
        // aparicion si cambia el layout.
        const bool pomo_is_new = (local.pomodoro_active != last_pomo_active);
        // El marco volvio de estar incomunicado: pudo haberse reiniciado, y
        // al arrancar vuelve a su dial de fabrica. Hay que reimponerselo.
        const bool frame_came_back = local.frame_reachable && !last_frame_reachable;
#if SCENE_ASSETS_READY
        // La escena solo elige la imagen de FONDO. Mientras no existan los
        // JPG en el aparato no cambia nada en pantalla, y scene_from_rgb()
        // es burda a proposito (D5): dejarla disparar reinstalaciones seria
        // parpadear por un cambio invisible.
        const bool scene_is_new = (local.scene != last_scene);
#else
        const bool scene_is_new = false;
#endif

        const bool layout_is_new = art_is_new || pomo_is_new || scene_is_new;
        const bool cooldown_ok = (now - last_scene_change_ms) >= SCENE_CHANGE_COOLDOWN_MS;
        const bool needs_refresh = (now - last_full_refresh_ms) >= FRAME_FULL_REFRESH_MS;

        if (!layout_installed || frame_came_back || needs_refresh ||
            (layout_is_new && cooldown_ok)) {
            if (frame_install_layout(local)) {
                layout_installed = true;
                last_art_idx = art_idx;
                last_pomo_active = local.pomodoro_active;
#if SCENE_ASSETS_READY
                last_scene = local.scene;
#endif
                last_scene_change_ms = now;
                last_full_refresh_ms = now;
            } else {
                // Si fallo, que lo reintente el ciclo siguiente por la via
                // de !layout_installed. Sin esto, una reinstalacion fallida
                // justo cuando el marco vuelve se quedaria sin reintento
                // hasta el refresco de respaldo, media hora despues.
                layout_installed = false;
            }
        }

        // Fuera del if a proposito: la transicion se consume siempre. Si la
        // reinstalacion fallo, el reintento ya lo cubre layout_installed.
        last_frame_reachable = local.frame_reachable;

        // El parche de texto es barato (~200B): se manda en cada ciclo.
        frame_patch_text(local);

        // --- Espejo de los LEDs ---------------------------------------
        // Solo se manda cuando el color cambio de verdad: el marco es lento
        // y no vale la pena gastarle un request por ruido imperceptible.
        // El modo Musica cuenta como cambio aunque el color sea el mismo:
        // pasar de azul fijo a Musica en azul tiene que encender EqOnOff.
        const bool amb_state_changed = (local.lights_on != last_amb_on) ||
                                       (local.music_mode != last_amb_music);
        const bool amb_color_changed =
            (last_amb_r < 0) ||
            (abs((int)local.r - last_amb_r) >= AMBIENT_COLOR_DEADBAND) ||
            (abs((int)local.g - last_amb_g) >= AMBIENT_COLOR_DEADBAND) ||
            (abs((int)local.b - last_amb_b) >= AMBIENT_COLOR_DEADBAND);

        if (amb_state_changed || (local.lights_on && amb_color_changed)) {
            bool ok;
            if (local.lights_on) {
                uint8_t pct = (uint8_t)((local.brightness * 100U) / 255U);
                if (pct < AMBIENT_MIN_BRIGHTNESS) {
                    pct = AMBIENT_MIN_BRIGHTNESS;
                }
                ok = frame_set_ambient_light(local.r, local.g, local.b, pct,
                                             local.music_mode);
                if (ok) {
                    RD_LOGI(TAG, "LEDs #%02X%02X%02X al %u%%%s",
                             local.r, local.g, local.b, (unsigned)pct,
                             local.music_mode ? " (musica)" : "");
                }
            } else {
                ok = frame_ambient_off();
                if (ok) {
                    RD_LOGI(TAG, "LEDs apagados (cuarto apagado)");
                }
            }

            if (ok) {
                last_amb_r = local.r;
                last_amb_g = local.g;
                last_amb_b = local.b;
                last_amb_on = local.lights_on;
                last_amb_music = local.music_mode;
            }
        }
        // --------------------------------------------------------------

        vTaskDelay(pdMS_TO_TICKS(WLED_POLL_INTERVAL_MS));
    }
}

} // namespace

void setup() {
    Serial.begin(115200);

    // Antes que cualquier otra cosa que loguee: asi el primer arranque ya
    // queda capturado en la cola que se pinta en el marco.
    log_tail_begin();

    pinMode(STATUS_LED_PIN, OUTPUT);
    digitalWrite(STATUS_LED_PIN, HIGH);

    g_state_mutex = xSemaphoreCreateMutex();

    // Ambas en Core 0. Core 1 queda libre a proposito: si algun dia esta
    // placa absorbe audio o ML (como la de ../wake-up-system), ahi va.
    xTaskCreatePinnedToCore(task_wifi, "wifi", 4096, nullptr, 2, nullptr, 0);
    xTaskCreatePinnedToCore(task_net, "net", 8192, nullptr, 3, nullptr, 0);
    xTaskCreatePinnedToCore(task_dashboard, "dashboard", 8192, nullptr, 1, nullptr, 0);
}

void loop() {
    vTaskDelay(pdMS_TO_TICKS(1000));
}
