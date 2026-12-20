#include "net/ota.h"

#include <ArduinoOTA.h>
#include <esp_log.h>

#include "core/config.h"
#include "core/log_tail.h"

namespace {
const char *TAG = "ota";
volatile bool g_in_progress = false;
}

void ota_begin() {
    ArduinoOTA.setHostname(NET_HOSTNAME);
    ArduinoOTA.setPassword(OTA_PASSWORD);

    ArduinoOTA.onStart([]() {
        g_in_progress = true;
        RD_LOGW(TAG, "OTA iniciada, dashboard en pausa");
    });

    ArduinoOTA.onEnd([]() {
        RD_LOGW(TAG, "OTA completa, reiniciando");
        // No se limpia g_in_progress: el aparato reinicia enseguida, y
        // dejarlo en true evita que el dashboard mande un ultimo request
        // durante el reinicio.
    });

    ArduinoOTA.onError([](ota_error_t error) {
        g_in_progress = false; // fallo: hay que volver a operar normal
        RD_LOGE(TAG, "error de OTA (%u)", (unsigned)error);
    });

    ArduinoOTA.begin();
    RD_LOGI(TAG, "OTA lista como '%s'", NET_HOSTNAME);
}

void ota_handle() {
    ArduinoOTA.handle();
}

void ota_set_in_progress(bool v) {
    g_in_progress = v;
}

bool ota_in_progress() {
    return g_in_progress;
}
