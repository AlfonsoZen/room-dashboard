#include <Arduino.h>
#include <WiFi.h>
#include <esp_log.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "core/config.h"
#include "core/state_types.h"
#include "frame/divoom_client.h"
#include "sources/wled_source.h"

namespace {

const char *TAG = "main";

RoomState g_state = room_state_init();
SemaphoreHandle_t g_state_mutex = nullptr;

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
            ESP_LOGI(TAG, "conectando a %s", WIFI_SSID);
            WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

            uint32_t waited = 0;
            while (WiFi.status() != WL_CONNECTED && waited < 15000) {
                vTaskDelay(pdMS_TO_TICKS(250));
                waited += 250;
            }

            if (WiFi.status() == WL_CONNECTED) {
                ESP_LOGI(TAG, "Wi-Fi ok, IP: %s", WiFi.localIP().toString().c_str());
                digitalWrite(STATUS_LED_PIN, LOW);
                backoff_ms = 1000;
            } else {
                ESP_LOGW(TAG, "sin Wi-Fi, reintento en %lums", (unsigned long)backoff_ms);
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

    if (frame_ping()) {
        ESP_LOGI(TAG, "marco responde en %s:%d", FRAME_HOST, FRAME_PORT);
    } else {
        ESP_LOGW(TAG, "el marco NO responde; revisar FRAME_HOST en secrets.h");
    }

    Scene last_scene = Scene::UNKNOWN;
    uint32_t last_scene_change_ms = 0;
    uint32_t last_full_refresh_ms = 0;
    bool layout_installed = false;

    // Override manual: ver MANUAL_OVERRIDE_MS en config.h. expected_clock_id
    // arranca en -1 ("todavia no se cual es") para que la primera lectura
    // solo establezca la linea base y no se interprete como intervencion.
    int32_t expected_clock_id = -1;
    uint32_t last_clock_check_ms = 0;
    bool override_active = false;
    uint32_t override_started_ms = 0;

    for (;;) {
        RoomState local;
        xSemaphoreTake(g_state_mutex, portMAX_DELAY);
        local = g_state;
        xSemaphoreGive(g_state_mutex);

        wled_poll(&local);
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
            ESP_LOGI(TAG, "override vencido, retomando el control del marco");
        }

        if ((now - last_clock_check_ms) >= CLOCK_CHECK_INTERVAL_MS) {
            last_clock_check_ms = now;
            int32_t clock_id = frame_get_clock_id();

            if (clock_id >= 0) {
                if (expected_clock_id >= 0 && clock_id != expected_clock_id && !override_active) {
                    override_active = true;
                    override_started_ms = now;
                    ESP_LOGI(TAG, "el dial cambio (%ld -> %ld): alguien esta usando la app, "
                                  "cediendo el control %lu min",
                             (long)expected_clock_id, (long)clock_id,
                             (unsigned long)(MANUAL_OVERRIDE_MS / 60000UL));
                }
                expected_clock_id = clock_id;
            }
        }

        if (override_active) {
            // Nada de escribirle al marco mientras el usuario manda. No se
            // llama ExitCustomControlMode: al elegir otro dial el marco ya
            // salio del modo custom, y Exit restauraria el dial ANTERIOR,
            // que es justo pelearse con la persona.
            vTaskDelay(pdMS_TO_TICKS(WLED_POLL_INTERVAL_MS));
            continue;
        }
        // --------------------------------------------------------------

        const bool scene_is_new = (local.scene != last_scene);
        const bool cooldown_ok = (now - last_scene_change_ms) >= SCENE_CHANGE_COOLDOWN_MS;
        const bool needs_refresh = (now - last_full_refresh_ms) >= FRAME_FULL_REFRESH_MS;

        if (!layout_installed || needs_refresh || (scene_is_new && cooldown_ok)) {
            if (frame_install_layout(local)) {
                layout_installed = true;
                last_scene = local.scene;
                last_scene_change_ms = now;
                last_full_refresh_ms = now;
            }
        }

        // El parche de texto es barato (~200B): se manda en cada ciclo.
        frame_patch_text(local);

        vTaskDelay(pdMS_TO_TICKS(WLED_POLL_INTERVAL_MS));
    }
}

} // namespace

void setup() {
    Serial.begin(115200);

    pinMode(STATUS_LED_PIN, OUTPUT);
    digitalWrite(STATUS_LED_PIN, HIGH);

    g_state_mutex = xSemaphoreCreateMutex();

    // Ambas en Core 0. Core 1 queda libre a proposito: si algun dia esta
    // placa absorbe audio o ML (como la de ../wake-up-system), ahi va.
    xTaskCreatePinnedToCore(task_wifi, "wifi", 4096, nullptr, 2, nullptr, 0);
    xTaskCreatePinnedToCore(task_dashboard, "dashboard", 8192, nullptr, 1, nullptr, 0);
}

void loop() {
    vTaskDelay(pdMS_TO_TICKS(1000));
}
